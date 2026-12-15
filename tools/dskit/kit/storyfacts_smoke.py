#!/usr/bin/env python3
"""B5/B6 acceptance: the story fact mirror's exact set, the mission-context probe, and the mission step stream.

Two group-play copies on one loopback openstrand-server (friends rules, the `cargo` fact rule on), the same story save.
`story_facts` is on in both; the writes (`story_facts_apply`) are OFF in s0 (the sender) and ON in s1 (the receiver), and
`story_steps` is on in both. The smoke reads the allow-list from `data/story/mirror-facts.txt` (the same list the mod's
generated table comes from) and never guesses a fact's class.

Stages (each depends on the one before; a missing proof is a documented skip, never a pass):
  facts  both logs say `STORYFACTS on`; `puppet.storyview facts 1` (lab, read-only) is run in both and must report its
         read-only diagnosis and how many of the 158 facts each copy resolves; the diagnosis must name the mission
         context available (the static order table read), with its verified/classified counts recorded. The describe
         lines (each fact's group and local value) are kept. No fact is written in this stage.
  set    one exact fact: from the F-class facts both copies resolve at 0, the smoke calls the lab setter
         (`puppet.storyview "set NAME 1"`, the game's own boolean setter and readback) on s0, one candidate after the
         other (bounded) until one reads back 1. The FactDatabase holds only facts that were ever set; the mod reads
         an absent rising fact as 0 and raises it through a fact object of its own, so any story point has candidates.
         A fact that does not read back fails with the mod's own `failed` line and the next candidate is tried. The chosen fact must then be said to the server,
         set ONCE by s1 through its own native setter (`STORYFACTS set NAME 0 -> 1`), read back 1 in s1's FactDatabase
         after a bounded settle, still be 1 after the stability wait, and s0 (writes off) must never set it. A play fact
         (`ldfp_00270_progress_nuclear_event`) must be refused by name: play facts are never mirrored.
  steps  the B6 stream: `STEPS on`, then the game's own order start request for the validated standard order 0x372d7 on
         s0, and a bounded wait for the mod's `STEPS handler runs .. said .. heard ..` counters; the other copy's
         `STEPS player ...` lines are counted. Several said nodes and at least one heard node pass; a quiet stream is a
         skip that names the exact counters (the recipe that fires several remains open), never a pass.
         `STORYFACTS_STAGES=facts,set` leaves this stage out; the report then lists it as skipped. Order 0x372d7 ran no step
         handler in the runs so far, so the facts alone are judged that way.
  reload (opt-in: `STORYFACTS_STAGES=facts,set,reload` or `facts,set,steps,reload`) the save risk of the writes: s1 makes a
         checkpoint (`puppet.story save 1`, repeated up to STORYFACTS_SAVE_TRIES times until the newest checkpoint the
         mod's `STORY` lines name changes: the save manager can decline a request) after the set, is stopped and started again from it with `story_facts_apply`
         OFF (the mirror still reads, nothing is written), and must reach the world, read the chosen fact 1 from the saved
         game (`puppet.storyview facts 1`) and log no `STORYFACTS set` line. The ending checks the crash records of both
         launches.

Usage: storyfacts_smoke.py TAG [--dry|--plan] (`dskit smoke storyfacts TAG`).
"""
import json
import os
import re
import sys
import time
import traceback
from pathlib import Path

from feature_smoke import entry

NAME = 'storyfacts'
PORT = 48093
DEFAULT_SAVE = 'ep3-28h'
DEFAULT_ORDER = 0x372d7          # validated in orderhide_smoke.py: a standard order available on ep3-28h
APPLY_SLOT = 1                   # the receiver: its own native setters follow the server
PLAY_FACT = 'ldfp_00270_progress_nuclear_event'   # a play fact: deliberately absent from the allow-list
BASELINE_RE = re.compile(r'[A-Za-z0-9][A-Za-z0-9_.-]{0,63}')

RESOLVED = re.compile(r'^STORYFACTS resolved (\d+) of (\d+) here, heard (\d+) from others; (\S+): (.*)$', re.M)
DIAGNOSE = re.compile(r'^STORYFACTS diagnose (\S+): (.*)$', re.M)
DESCRIBE = re.compile(r'^STORYFACTS (\d+) (\S+): group (\S+), here (not resolved|-?\d+)(.*)$', re.M)
LABSET = re.compile(r'^STORYFACTS lab set (\S+) (\S+) -> (-?\d+), reads (\S+)(.*)$', re.M)
LABREFUSED = re.compile(r'^STORYFACTS lab set refused: (.*)$', re.M)
SETLINE = re.compile(r'^STORYFACTS set (\S+) (-?\d+) -> (-?\d+)( \(failed\))?$', re.M)
REFUSED_READY = re.compile(r'^STORYFACTS unavailable: ?(.*)$', re.M)
ON_READY = re.compile(r'^STORYFACTS on: ?(.*)$', re.M)
STEP_ON = re.compile(r'^STEPS on:', re.M)
STEP_COUNT = re.compile(r'^STEPS handler runs (\d+), said (\d+), heard (\d+), dropped (\d+), unresolved (\d+)$', re.M)
STEP_PLAYER = re.compile(r'^STEPS player (.+?) ran mission (\d+) message (\d+)$', re.M)
STORYVIEW_REFUSED = re.compile(r'^STORYSTATE command refused', re.M)
EVENT_FACT = re.compile(r'^STORYFACTS story fact (\S+) ')


def parse_baseline(text):
    """savebase.py arguments for one baseline: NAME, or NAME --only SAVE. Anything else is refused before a launch."""
    parts = str(text or '').split()
    if len(parts) == 1 and BASELINE_RE.fullmatch(parts[0]):
        return [parts[0]]
    if len(parts) == 3 and parts[1] == '--only' and BASELINE_RE.fullmatch(parts[0]) and BASELINE_RE.fullmatch(parts[2]):
        return [parts[0], parts[1], parts[2]]
    raise ValueError('STORYFACTS_SAVE: NAME, or NAME --only SAVE (letters, digits, underscore, dot or dash)')


def allowlist_path():
    """The allow-list beside the checkout's data folder (tools/dskit/kit -> the repository root)."""
    return Path(__file__).resolve().parents[3] / 'data' / 'story' / 'mirror-facts.txt'


def load_allowlist(path=None):
    """{name: {cls, rising, is_int, guid}} from data/story/mirror-facts.txt; a missing file is empty (reported)."""
    out = {}
    try:
        text = Path(path or allowlist_path()).read_text()
    except OSError:
        return out
    for line in text.splitlines():
        if not line or line.startswith('#') or '\t' not in line:
            continue
        cols = line.split('\t')
        if len(cols) < 6:
            continue
        guid, name, kind, cls, rising, persistent = cols[0], cols[1], cols[2], cols[3], cols[4], cols[5]
        out[name] = dict(guid=guid, cls=cls, rising=rising, is_int=(kind == 'int'), persistent=(persistent == '1'))
    return out


def settings(env=os.environ):
    """The scenario's inputs and waits; invalid values are refused before any live action."""
    baseline = parse_baseline(env.get('STORYFACTS_SAVE', DEFAULT_SAVE))
    try:
        read_wait = float(env.get('STORYFACTS_READ_WAIT_S', '45'))
        set_wait = float(env.get('STORYFACTS_SET_WAIT_S', '20'))
        settle = float(env.get('STORYFACTS_SETTLE_S', '8'))
        stable = float(env.get('STORYFACTS_STABLE_S', '65'))
        steps_wait = float(env.get('STORYFACTS_STEPS_WAIT_S', '70'))
        max_candidates = int(env.get('STORYFACTS_MAX_CANDIDATES', '8'))
    except (TypeError, ValueError):
        raise ValueError('STORYFACTS waits and MAX_CANDIDATES must be numbers')
    for name, value, low, high in (('READ_WAIT_S', read_wait, 5, 180), ('SET_WAIT_S', set_wait, 3, 120),
                                   ('SETTLE_S', settle, 1, 120), ('STABLE_S', stable, 0, 300),
                                   ('STEPS_WAIT_S', steps_wait, 5, 300), ('MAX_CANDIDATES', max_candidates, 1, 32)):
        if not low <= value <= high:
            raise ValueError(f'STORYFACTS_{name} must be {low}..{high}')
    stages = env.get('STORYFACTS_STAGES', 'facts,set,steps')
    if stages not in ('facts,set,steps', 'facts,set', 'facts,set,reload', 'facts,set,steps,reload'):
        raise ValueError('STORYFACTS_STAGES: facts,set,steps, facts,set, facts,set,reload or facts,set,steps,reload')
    try:
        save_settle = float(env.get('STORYFACTS_SAVE_SETTLE_S', '20'))
    except (TypeError, ValueError):
        raise ValueError('STORYFACTS_SAVE_SETTLE_S must be a number')
    if not 3 <= save_settle <= 120:
        raise ValueError('STORYFACTS_SAVE_SETTLE_S must be 3..120')
    save_tries = env.get('STORYFACTS_SAVE_TRIES', '4')
    if not save_tries.isdigit() or not 1 <= int(save_tries) <= 8:
        raise ValueError('STORYFACTS_SAVE_TRIES must be 1..8')
    allow = load_allowlist()
    if PLAY_FACT in allow:
        raise ValueError(f'the allow-list unexpectedly holds the play fact {PLAY_FACT}')
    return dict(baseline=baseline, apply_slot=APPLY_SLOT, read_wait_s=read_wait, set_wait_s=set_wait,
                settle_s=settle, stable_s=stable, steps_wait_s=steps_wait, max_candidates=max_candidates,
                allowlist=len(allow), play_fact=PLAY_FACT, stages=stages.split(','), save_settle_s=save_settle,
                save_tries=int(save_tries))


def plan_extra():
    s = settings()
    return dict(copies=2, baseline=' '.join(s['baseline']), apply_slot=s['apply_slot'],
                allowlist_facts=s['allowlist'], play_fact=s['play_fact'],
                stages=s['stages'], live_verified=False,
                proves='one allow-listed fact set through the game\'s own setter on one copy reaches the other copy\'s '
                       'FactDatabase through the server, once; the mission-context probe; the mission step stream',
                env=dict(save='STORYFACTS_SAVE', read_wait='STORYFACTS_READ_WAIT_S', set_wait='STORYFACTS_SET_WAIT_S',
                         settle='STORYFACTS_SETTLE_S', stable='STORYFACTS_STABLE_S', steps_wait='STORYFACTS_STEPS_WAIT_S',
                         candidates='STORYFACTS_MAX_CANDIDATES', stages='STORYFACTS_STAGES',
                         save_settle='STORYFACTS_SAVE_SETTLE_S', save_tries='STORYFACTS_SAVE_TRIES'),
                skips=['no fact mirror (STORYFACTS unavailable)', 'the mission context is unavailable (the static order '
                       'table was not read)', 'no F-class fact reads 0 to try', 'no candidate read back 1 after the native setter',
                       'no allow-listed fact changed: nothing was said or set', 'the order start fired no mission handler'])


def readiness(text):
    """The newest readiness line of a copy: on with its detail, unavailable with the reason, or None."""
    on = ON_READY.findall(text or '')
    bad = REFUSED_READY.findall(text or '')
    if not on and not bad:
        return None
    if on and (not bad or (text or '').rfind(on[-1]) > (text or '').rfind(bad[-1])):
        return dict(kind='on', detail=on[-1].strip(), line=f'STORYFACTS on: {on[-1].strip()}')
    return dict(kind='unavailable', detail=bad[-1].strip(), line=f'STORYFACTS unavailable: {bad[-1].strip()}')


def parse_diagnose(text):
    rows = DIAGNOSE.findall(text or '')
    if not rows:
        return None
    category, detail = rows[-1]
    mission = re.search(r'; mission context (available|unavailable)(?: \((.*?)\))?', detail)
    return dict(category=category, detail=detail,
                mission_context=mission.group(1) if mission else None,
                mission_detail=mission.group(2) if mission else None)


def parse_resolved(text):
    rows = RESOLVED.findall(text or '')
    if not rows:
        return None
    resolved, total, heard, category, detail = rows[-1]
    return dict(resolved=int(resolved), total=int(total), heard=int(heard), category=category, detail=detail)


def parse_describe(text):
    """{idx, name, group, here, note} from the `STORYFACTS <idx> <name>: group .., here ..` decision lines."""
    out = []
    for row in DESCRIBE.findall(text or ''):
        idx, name, group, here, note = row
        out.append(dict(idx=int(idx), name=name, group=group, here=here, note=note.strip()))
    return out


def lab_set_line(text, name):
    """The newest lab-set receipt for NAME: {'before','value','reads','failed','line'} or None."""
    rows = [r for r in LABSET.findall(text or '') if r[0] == name]
    if not rows:
        return None
    name, before, value, reads, rest = rows[-1]
    return dict(before=before, value=int(value), reads=reads, failed='failed' in rest, line=rest.strip())


def latest_set(text, name):
    rows = [r for r in SETLINE.findall(text or '') if r[0] == name]
    return None if not rows else dict(from_=int(rows[-1][1]), to=int(rows[-1][2]), failed=bool(rows[-1][3]))


def step_counters(text):
    rows = STEP_COUNT.findall(text or '')
    if not rows:
        return None
    runs, said, heard, dropped, unresolved = rows[-1]
    return dict(runs=int(runs), said=int(said), heard=int(heard), dropped=int(dropped), unresolved=int(unresolved))


def step_players(text):
    return [dict(name=n, mission=int(m), message=int(h)) for n, m, h in STEP_PLAYER.findall(text or '')]


def choose_candidates(describe, allow, limit):
    """F-class allow-list facts the sender reads at 0 and the group does not hold raised (0, or `?`: never said), in a
    stable order: the persistent ones (kept in a save, the reload stage's proof) first."""
    out = []
    for row in describe:
        info = allow.get(row['name'])
        if not info or info['cls'] != 'F' or info['is_int']:
            continue
        if row['here'] != '0' or row['group'] not in ('0', '?'):
            continue
        if row['name'] not in out:
            out.append(row['name'])
    return sorted(out, key=lambda name: (not allow[name].get('persistent', True), name))[:limit]


NEWEST = re.compile(r'^STORY (?:test: state|test: asked; after:|watch:) .*?newest=(\S+)(?: size=(\d+) time=(-?\d+))?', re.M)


def newest_save(text):
    """The newest checkpoint the mod's STORY lines name: (folder, size, time), or None (no line, or `none`)."""
    rows = [r for r in NEWEST.findall(text or '') if r[0] != 'none']
    return tuple(rows[-1]) if rows else None


def set_config(path, **keys):
    """mod.json at PATH with KEYS set, replaced in one step (the ending restores the original)."""
    c = json.loads(Path(path).read_text())
    c.update(keys)
    temp = Path(path).with_suffix('.tmp')
    temp.write_text(json.dumps(c))
    temp.replace(path)


def fact_events(view):
    """The `fact` show events in one GET /coop/events answer, with the peer's value and freshness left to the caller."""
    return [e for e in (view.get('events') or []) if e.get('kind') == 'fact' and e.get('value', 0) > 0]


def run():
    tag = sys.argv[1]
    s = settings()
    from group_live import Live, until, shown_pattern
    live = Live(NAME, tag, PORT)
    runtime, mods, originals = live.runtime, live.mods, live.originals
    check, report = live.check, live.report
    report['settings'] = {k: v for k, v in s.items() if k != 'allowlist'}
    report['allowlist_facts'] = s['allowlist']
    allow = load_allowlist()
    texts = {0: '', 1: ''}
    skipped = None

    class SkipPremise(Exception):
        def __init__(self, kind, why, evidence=None):
            self.kind, self.evidence = kind, evidence or {}
            super().__init__(why)

    def configure(c, slot):
        # Both copies run the mirror and the step stream. Only the receiver applies (its own native setters); the
        # sender only says its own changes, which is the real feature's split across a group.
        c.update(story_facts=True, story_facts_apply=(slot == s['apply_slot']), story_steps=True, strand_notices=True)

    def pump(slot):
        texts[slot] = live.log(slot)
        return texts[slot]

    def wait_log(slot, predicate, seconds, step=.5):
        def ask():
            pump(slot)
            return predicate(texts[slot])
        return until(ask, seconds, step)

    def storyview(slot, *words, wait=6.0):
        """Run a puppet.storyview verb (lab, read-only or the lab setter) and return the copy's log after it.

        The command file is taken by the mod on its next game tick; the diagnosis writes all its lines at once, so a
        bounded pause after the send is enough (the fake clock never sleeps)."""
        live.ds(slot, 'cmd', 'puppet.storyview', *words)
        time.sleep(wait)
        pump(slot)
        return texts[slot]

    def view(slot):
        try:
            return live.http('GET', '/coop/events', token=live.tokens[slot], header='X-Coop-Token')
        except Exception as error:
            return dict(error=repr(error)[-300:], events=[])

    try:
        live.setup(configure, ('--policy-set', 'cargo=on'), baseline=tuple(s['baseline']), launch=False)
        for slot in (1, 0):   # the last slot first, as the other pair smokes (a close second load can miss)
            live.ds(slot, 'launch')
            pump(slot)
            live.require(f'in_world_s{slot}', 'AUTO in game' in live.ds(slot, 'wait', 'AUTO in game', '240'))

        def shown():
            for slot in (0, 1):
                pump(slot)
            return all(re.search(shown_pattern(2), texts[slot]) for slot in (0, 1))
        live.require('both_shown', bool(until(shown, 90)))

        ready = {}
        for slot in (0, 1):
            found = wait_log(slot, lambda text: readiness(text) is not None, s['read_wait_s'])
            ready[slot] = readiness(texts[slot]) if found else None
            live.require(f'readiness_s{slot}', ready[slot] is not None)
        refused = [slot for slot in (0, 1) if ready[slot]['kind'] != 'on']
        if refused:
            raise SkipPremise('storyfacts_gate_refused', '; '.join(f's{slot}: {ready[slot]["line"]}' for slot in refused),
                              {f's{slot}': ready[slot]['line'] for slot in (0, 1)})
        live.check('storyfacts_on_both', all(ready[slot]['kind'] == 'on' for slot in (0, 1)))

        # -- facts: the read-only diagnosis and the mission-context probe in both copies -----------------------------
        probe = {}
        for slot in (0, 1):
            storyview(slot, 'facts', '1')
            diag = parse_diagnose(texts[slot])
            resolved = parse_resolved(texts[slot])
            describe = parse_describe(texts[slot])
            probe[slot] = dict(diagnose=diag, resolved=resolved, describe=describe,
                               evidence=[line for line in texts[slot].splitlines()
                                         if line.startswith(('STORYFACTS mission-evidence', 'STORYFACTS mission-story',
                                                             'STORYFACTS lab set refused'))][-40:])
            live.require(f'diagnosis_s{slot}', diag is not None)
            live.require(f'resolved_read_s{slot}', resolved is not None)
            live.check(f'resolves_facts_s{slot}', (resolved or {}).get('resolved', 0) > 0)
        report['facts'] = {f's{slot}': dict(resolved=(probe[slot]['resolved'] or {}).get('resolved'),
                                            category=(probe[slot]['diagnose'] or {}).get('category'),
                                            mission_context=(probe[slot]['diagnose'] or {}).get('mission_context'),
                                            mission_detail=(probe[slot]['diagnose'] or {}).get('mission_detail'),
                                            describe=probe[slot]['describe'][:60],
                                            evidence=probe[slot]['evidence'])
                           for slot in (0, 1)}
        context = [slot for slot in (0, 1) if (probe[slot]['diagnose'] or {}).get('mission_context') != 'available']
        if context:
            raise SkipPremise('mission_context_unavailable',
                              '; '.join(f's{slot}: {(probe[slot]["diagnose"] or {}).get("detail")}' for slot in context),
                              report['facts'])
        live.check('mission_context_available_both', all(
            (probe[slot]['diagnose'] or {}).get('mission_context') == 'available' for slot in (0, 1)))

        # -- set: one exact allow-listed fact, set on s0, reaches s1's FactDatabase --------------------------------
        candidates = choose_candidates(probe[0]['describe'], allow, s['max_candidates'])
        report['candidates'] = candidates
        if not candidates:
            raise SkipPremise('no_candidate_fact',
                              'no F-class allow-listed fact reads 0 in s0 here: nothing can be raised; check the resolved/describe lines in facts', report['facts'])
        attempts, chosen = [], None
        for name in candidates:
            mark = len(texts[0])
            storyview(0, 'set', name, '1', wait=s['set_wait_s'])
            receipt = lab_set_line(texts[0][mark:], name)
            attempts.append(dict(name=name, receipt=receipt,
                                 tail=[line for line in texts[0][mark:].splitlines()
                                       if line.startswith(('STORYFACTS lab set', 'STORYSTATE command refused'))][-4:]))
            if receipt and not receipt['failed'] and receipt['reads'] == '1':
                chosen = name
                break
        report['set_attempts'] = attempts
        if chosen is None:
            storyview(0, 'set', PLAY_FACT, '1', wait=s['set_wait_s'])   # the play-fact refusal is still checked below
            why = 'no candidate read back 1 after the native setter: see set_attempts'
            raise SkipPremise('fact_not_settable', why, attempts)
        report['chosen_fact'] = chosen
        live.check('fact_set_on_sender', True)

        # s0's own change is said (its writes are off, so it must never set the same fact itself).
        pump(0)
        live.check('sender_never_sets', latest_set(texts[0], chosen) is None)
        # s1: the receiver's own native setter, once, then the readback in its FactDatabase.
        def receiver_set():
            pump(1)
            return latest_set(texts[1], chosen)
        got = until(receiver_set, s['set_wait_s'] + s['settle_s'], .5)
        report['receiver_set'] = got
        live.require('receiver_set_once', bool(got) and not got['failed'] and got['from_'] == 0 and got['to'] == 1)
        storyview(1, 'facts', '1')
        readback = [row for row in parse_describe(texts[1]) if row['name'] == chosen]
        report['receiver_readback'] = readback[-1] if readback else None
        live.require('receiver_readback', bool(readback) and readback[-1]['here'] == '1')
        # The server holds the fact as a show event for the receiver (the mirror said it; no synthetic event was posted).
        events = fact_events(view(1))
        report['server_fact_events'] = events[-8:]
        live.check('server_holds_fact', bool(events))
        # Stability: the game's own code must not put the value back.
        until(lambda: (pump(1), True)[-1], s['stable_s'], 1)
        storyview(1, 'facts', '1')
        stable = [row for row in parse_describe(texts[1]) if row['name'] == chosen]
        report['receiver_stable'] = stable[-1] if stable else None
        live.check('receiver_still_set', bool(stable) and stable[-1]['here'] == '1')
        # Play facts are refused by name: the lab setter never maps one onto the list.
        mark = len(texts[0])
        storyview(0, 'set', PLAY_FACT, '1', wait=s['set_wait_s'])
        refused_line = LABREFUSED.findall(texts[0][mark:])
        report['play_fact_refusal'] = refused_line[-1] if refused_line else None
        live.check('play_fact_refused', bool(refused_line) and 'not on the allow-list' in refused_line[-1])

        # -- steps: the mission graph's nodes from the game's own order start ---------------------------------------
        wanted = 'steps' in s['stages']
        found = wanted and wait_log(0, lambda text: STEP_ON.search(text) is not None, s['read_wait_s'])
        if not wanted:
            live.skip('mission_steps', 'left out by STORYFACTS_STAGES: the step stream was not checked')
        elif not found:
            live.skip('mission_steps', 'no `STEPS on` line in s0: the step stream is unavailable (see the STEPS line)')
        else:
            pump(0)
            before = step_counters(texts[0]) or dict(runs=0, said=0, heard=0, dropped=0, unresolved=0)
            report['steps_before'] = before
            try:
                live.ds(0, 'cmd', 'puppet.cargo', 'order', str(DEFAULT_ORDER))
            except Exception as error:
                raise SkipPremise('order_start_failed', f'puppet.cargo order {DEFAULT_ORDER}: {error}', report.get('facts'))
            start_line = re.compile(rf'ORDER test: request 1 id {DEFAULT_ORDER:x} (accepted|refused)')
            got_start = until(lambda: (pump(0), start_line.search(texts[0]))[-1], s['set_wait_s'], .5)
            report['order_start'] = got_start.group(0) if got_start else None
            if got_start and got_start.group(1) == 'refused':
                live.skip('mission_steps_recipe', f'the game refused the order start: {got_start.group(0)}')
            else:
                def advanced():
                    pump(0)
                    now = step_counters(texts[0])
                    if now and (now['said'] > before['said'] or now['heard'] > before['heard'] or now['runs'] > before['runs']):
                        return now
                    return None
                now = until(advanced, s['steps_wait_s'], 1)
                pump(0); pump(1)
                after = step_counters(texts[0]) or before
                report['steps_after'] = after
                heard = step_players(texts[1])
                report['steps_heard'] = heard[-20:]
                live.check('steps_handler_ran', after['runs'] > before['runs'])
                said = after['said'] - before['said']
                report['steps_said'] = said
                if said >= 2:
                    live.check('steps_several_said', True)
                else:
                    live.skip('mission_steps_recipe',
                              f'this recipe said {said} new node(s) (handler runs {before["runs"]} -> {after["runs"]}); a '
                              'recipe that fires several nodes is still open, found none here')
                if heard:
                    live.check('steps_heard_other', True)
                else:
                    live.skip('steps_heard_other', 'the other copy logged no `STEPS player ...` line: no node was heard '
                              'in the bounded window')

        # -- reload: a checkpoint made after the set loads in a game whose writes are off ---------------------------
        if 'reload' in s['stages']:
            # The game's own autosave request (DSCreateSaveGame, type 4). The save manager may decline a request (its
            # waiting type stays 0xff and no checkpoint is written: seen live 2026-12-16), so the newest checkpoint is
            # read before (`puppet.story state`) and the request is repeated until a newer one is on disk.
            mark_state = len(pump(1))
            live.ds(1, 'cmd', 'puppet.story', 'state', '0')
            wait_log(1, lambda text: newest_save(text[mark_state:]) is not None, 15)
            before_save = newest_save(texts[1][mark_state:])
            report['save_before'] = before_save
            written, attempts_ = None, []
            for _ in range(s['save_tries']):
                mark_save = len(pump(1))
                asked = texts[1].count('STORY test: asked')
                live.ds(1, 'cmd', 'puppet.story', 'save', '1')
                got = wait_log(1, lambda text: text.count('STORY test: asked') > asked, 30)
                written = wait_log(1, lambda text: (newest_save(text[mark_save:]) or before_save) != before_save,
                                   s['save_settle_s'])
                after_line = re.findall(r'^STORY test: asked; after: .*$', texts[1][mark_save:], re.M)
                attempts_.append(dict(asked=bool(got), after=after_line[-1][:200] if after_line else None,
                                      newest=newest_save(texts[1][mark_save:])))
                if written:
                    break
            report['save_attempts'] = attempts_
            live.require('receiver_saved', bool(written))
            time.sleep(3)   # the checkpoint file is complete once its stamp changed; a moment more for the game
            path_before = live.log_path(1)
            stopped = runtime.stop(1, runtime.active[1], verify=False)
            set_config(mods[1], story_facts_apply=False)
            runtime.ds(1, live.tag + 'r', 'launch')
            live.check('receiver_stopped', stopped)
            live.require('reload_in_world', 'AUTO in game' in (live.ds(1, 'wait', 'AUTO in game', '240') or ''))
            mark = 0 if live.log_path(1) != path_before else len(texts[1])   # a new launch writes a new log
            found = wait_log(1, lambda text: readiness(text[mark:]) is not None, s['read_wait_s'])
            again = readiness(texts[1][mark:]) if found else None
            report['reload_readiness'] = again
            live.require('reload_writes_off', bool(again) and again['kind'] == 'on' and 'writes are off' in again['detail'])
            # The FactDatabase maps fill a few seconds after the world loads (the first read after a load saw 4 entries):
            # read the fact only once the mirror resolves facts again, and read again while it is not resolved.
            filled = wait_log(1, lambda text: (parse_resolved(text[mark:]) or {}).get('resolved', 0) > 0, s['read_wait_s'])
            report['reload_resolved'] = parse_resolved(texts[1][mark:])
            live.check('reload_maps_read', bool(filled))
            kept = []
            for _ in range(3):
                start = len(texts[1])
                storyview(1, 'facts', '1')
                kept = [row for row in parse_describe(texts[1][start:]) if row['name'] == chosen]
                if kept and kept[-1]['here'] != 'not resolved':
                    break
            report['reload_readback'] = kept[-1] if kept else None
            # A persistent fact is in the checkpoint and reads 1; a fact the list marks not persistent is not saved by
            # the game and reads 0 again (the mirror's writes stay off here).
            expect = '1' if allow.get(chosen, {}).get('persistent', True) else '0'
            report['reload_expect'] = expect
            live.check('reload_fact_kept', bool(kept) and kept[-1]['here'] == expect)
            live.check('reload_no_sets', not SETLINE.search(texts[1][mark:]))

        live.check('alive', live.alive((0, 1)))
    except SkipPremise as reason:
        skipped = reason
        live.report['skipped'] = dict(kind=reason.kind, why=str(reason), evidence=reason.evidence)
        live.report['outcome'] = 'skipped'
        live.skip('acceptance_premise', f'{reason.kind}: {reason}')
    except SystemExit:
        raise
    except Exception:
        live.ok = False
        report['error'] = traceback.format_exc()[-2000:]
    finally:
        runtime.cleanup(mods, originals, check)
        report.setdefault('outcome', 'skipped' if skipped is not None else ('passed' if live.ok else 'failed'))
        live.finish()


if __name__ == '__main__':
    entry(NAME, __doc__, __file__, extra=plan_extra)
    run()
