#!/usr/bin/env python3
"""C1 acceptance: an order's cargo delivered through the terminal's own chain, with no terminal.

The lab verb `deliver ID` (`puppet.cargo`, mod/delivery.h) runs the chain the delivery terminal runs:
request builder -> evaluation -> post -> request reset -> the result screen's order success -> the leave's
resets -> the leave's deletion of the pieces taken. Its pins refuse the whole chain when any game function
differs. This harness is the smallest live acceptance for it: two disposable copies on one loopback
openstrand-server, the ledger's arrived copies in the target copy, then the lab verb and the checks below.

Setup (existing dskit helpers only, cold run):
  s0  save `story-20-order14-split` (mission 120 = display order 14 under way, all four unit rows open,
      units 0+3 on the porter, at Capital Knot City)
  s1  save `story-20-order14-split-s1`
  server the `story-22-order14-friends-done` server world: units 0+3 on the host's porter, units 1+2
      delivered by the other accounts
  both copies `case_ledger`, `group_orders`, `share_story_cases`; server rule `cargo=on`
The harness reads the story-order key for display 14 from missions.py (the category 0/1 row: native mission
instances carry the same display number but no goal), places s0 at the order's established destination (the
`port-kc` stance in the kit's story-stances.json, where the ledger makes arrived copies within 60 m), then reads
`puppet.cargo goal 120` as the safety check: the game must name a loaded goal point there. It waits until the case
ledger has made the arrived copies of units 1+2: four pieces in this world, all four rows open. Then it writes
`puppet.cargo deliver 120` and judges:

  chain_done          the newest final `DELIVERY done` line, after `DELIVERY done: ... counts 0 0 0 0 0 0 (saves open)`
  order_done          missions.py: order 120 is completed (result mask 4)
  cargo_deleted       missions.py: no cargo record of order 120 is left; the log has the leave's deletion line
  lists_reset         missions.py: the six save-gate list counts at mission system +0x814f0..+0x81540 are 0
                      (read-only; this harness never writes those fields or any other game memory)
  ledger_all_delivered the server's cases for u120.0..3 all end `delivered` (the ledger followed the deletion)
  save_job_observed   after the six save-gate lists read zero, the game's own normal checkpoint/autosave: the newest
                      save must change and its save job clear, seen through `puppet.story state 0` then
                      `puppet.story watch` (bounded by DELIVER_SAVE_S, default 60 s), with no stimulus by default
  save_job_completed  the observing line's save request and pending type are clear (the job finished, not just started)
  order_done_after_save / cargo_deleted_after_save / lists_reset_after_save
                      missions.py reread after the save job: order 120 still completed, no cargo record of it, the six
                      lists still zero
  original_saves_isolated  the standard ending's real-save comparison and both copies' redirect checks pass

The only writes are the lab verbs (`puppet.ride place`, `puppet.cargo goal|deliver`, and only with the opt-in
DELIVER_SAVE_STIMULUS=1 the pinned native checkpoint `puppet.story save 1`) through ds.py. The stimulus is a
fallback for a run where the game's own automatic save is not seen; the report marks it as limited evidence (it
proves the save path and the post-save reread, not that the game saves by itself after a delivery).
Usage: deliver_smoke.py TAG [--dry|--plan]   (dskit smoke deliver TAG; cold only)
"""
import json
import math
import os
import re
import subprocess
import sys
import time
from pathlib import Path

from feature_smoke import entry

DISPLAY_ORDER = 14
MISSION_DEFAULT = 120           # 0x78: display order 14 in the test save
BASELINE_DEFAULT = 'story-20-order14-split'
WORLD_DEFAULT = 'story-22-order14-friends-done'
PORT = 48082
AREA_DEFAULT = 100
DEST_DEFAULT = 'port-kc'        # story-stances.json: order 14's Port KC terminal (storyplay stance/travel)

ORDER_ROW = re.compile(r'^ \+(?P<off>[0-9a-f]+) id (?P<id>[0-9a-f]+) state (?P<state>\S+) mask (?P<mask>[0-9a-f]+) '
                       r'flags (?P<flags>[0-9a-f]+) instance (?P<instance>yes|no) no (?P<no>-?\d+) detail (?P<detail>-?\d+)$', re.M)
UNIT_ROW = re.compile(r'^ unit key (?P<key>[0-9a-f]+) \(mission (?P<mission>[0-9a-f]+) unit (?P<unit>\d+)\) state (?P<state>\d+)', re.M)
CARGO_ROW = re.compile(r'^ cargo (?P<index>\d+) mission (?P<mission>[0-9a-f]+) flags204 (?P<flags>[0-9a-f]+) point (?P<point>-?\d+) '
                       r'live (?P<live>\d+) kind (?P<kind>\d+) unit (?P<unit>\d+) at (?P<x>[^,\s]+),(?P<y>[^,\s]+),(?P<z>[^,\s]+)', re.M)
GATE_ROW = re.compile(r'^save gate counts (?P<counts>-?\d+(?: -?\d+){5})$', re.M)
GOAL_ROW = re.compile(r'^ORDER goal id (?P<id>[0-9a-f]+) no (?P<no>-?\d+) state (?P<state>-?\d+) result (?P<result>-?\d+)(?P<rest>.*)$')
DONE_ROW = re.compile(r'^DELIVERY done: the order is completed and counts (?P<counts>-?\d+(?: -?\d+){5}) \(saves open\)$', re.M)
FINAL_ROW = re.compile(r'^DELIVERY (done|failed: .*)$')
# The mod's own save state (mod_runtime_events.cpp storyState): `... readable=1 in_game=1 requests=0 pending_type=255
# module_state=3 newest=<folder> size=<bytes> time=<stamp>` (the newest part is absent while no save folder is readable).
STORY_STATE = re.compile(r'\breadable=(?P<readable>[01]) in_game=(?P<in_game>[01]) requests=(?P<requests>[01]) '
                         r'pending_type=(?P<pending>\d+)')
STORY_NEWEST = re.compile(r'\bnewest=(?P<folder>\S+) size=(?P<size>\d+) time=(?P<time>\d+)')


def settings(env=os.environ):
    """The scenario's inputs and waits from the environment (invalid values are refused before any live action)."""
    stimulus = env.get('DELIVER_SAVE_STIMULUS', '').strip().lower()
    if stimulus not in ('', '0', '1', 'false', 'true', 'off', 'on', 'no', 'yes'):
        raise ValueError('DELIVER_SAVE_STIMULUS must be off or on')
    value = dict(display=int(env.get('DELIVER_ORDER', DISPLAY_ORDER)), mission=int(env.get('DELIVER_MISSION', MISSION_DEFAULT)),
                 mission_set='DELIVER_MISSION' in env, baseline=env.get('DELIVER_BASELINE', BASELINE_DEFAULT),
                 world=env.get('DELIVER_WORLD', WORLD_DEFAULT), area=int(env.get('DELIVER_AREA', AREA_DEFAULT)),
                 destination=env.get('DELIVER_DEST', DEST_DEFAULT), travel_s=int(env.get('DELIVER_TRAVEL_S', '30')),
                 arrive_s=int(env.get('DELIVER_ARRIVE_S', '90')), run_s=int(env.get('DELIVER_RUN_S', '120')),
                 save_s=int(env.get('DELIVER_SAVE_S', '60')), stimulus=stimulus in ('1', 'true', 'on', 'yes'))
    if not 1 <= value['display'] <= 9999:
        raise ValueError('DELIVER_ORDER must be 1..9999')
    if value['mission'] < 1:
        raise ValueError('DELIVER_MISSION must be above 0')
    if not 1 <= value['area'] <= 65535:
        raise ValueError('DELIVER_AREA must be 1..65535')
    if not 5 <= value['travel_s'] <= 120:
        raise ValueError('DELIVER_TRAVEL_S must be 5..120')
    if not 20 <= value['arrive_s'] <= 600:
        raise ValueError('DELIVER_ARRIVE_S must be 20..600')
    if not 20 <= value['run_s'] <= 600:
        raise ValueError('DELIVER_RUN_S must be 20..600')
    if not 5 <= value['save_s'] <= 600:   # the mod's watch bound is 5..600 s
        raise ValueError('DELIVER_SAVE_S must be 5..600')
    for key in ('baseline', 'world'):
        if not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9_.-]{0,60}', value[key]):
            raise ValueError(f'DELIVER_{key.upper()} must be a test save name')
    if not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9_.-]{0,60}', value['destination']):
        raise ValueError('DELIVER_DEST must be a story-stances.json stance name')
    return value


def plan_extra():
    s = settings()
    return dict(copies=2, writes_game=True, live_verified=False, baseline=s['baseline'] + ' --per-slot',
                seed_baselines=[s['baseline'], s['baseline'] + '-s1', s['world'] + '/server-world.json'],
                server=dict(port=PORT, policy='cargo=on'),
                order=dict(display=s['display'], mission=s['mission'], key='read from missions.py when DELIVER_MISSION is unset'),
                destination=dict(stance=s['destination'], source='story-stances.json (storyplay travel: repeated puppet.ride place)',
                                 goal='read with puppet.cargo goal <mission> once the destination has streamed in'),
                save=dict(bound_s=s['save_s'],
                          automatic='after the six save-gate lists read zero: puppet.story state 0 before the chain, then '
                                    'puppet.story watch; the game\'s own automatic save must change the newest save and its '
                                    'save job must clear (readable/in_game, requests=false, pending_type=255)',
                          stimulus=('puppet.story save 1 (opt-in; limited evidence: it proves the pinned save path and the '
                                    'reread after the job, not that the game saves by itself after a delivery)'
                                    if s['stimulus'] else
                                    'off (set DELIVER_SAVE_STIMULUS=1 to fall back to the pinned native checkpoint when no '
                                    'automatic save is seen)'),
                          after='missions.py reread: order completed, no cargo record, six lists still zero'),
                steps=['both copies: savebase ' + s['baseline'] + ' --per-slot; one loopback openstrand-server seeded with ' +
                       s['world'] + '/server-world.json',
                       'both: case_ledger, group_orders, share_story_cases; server --policy-set cargo=on',
                       'launch both and wait for the world and each body shown',
                       's0: read the story-order key for display %d in missions.py (category 0/1 row, never a native instance)' % s['display'],
                       's0: storyplay travel to the established destination stance %r (repeated puppet.ride place; loads the order point)' % s['destination'],
                       's0: puppet.cargo goal <mission> must name a loaded goal point; puppet.ride place at it',
                       's0: wait for four pieces of the order and all four unit rows open (the ledger made the arrived copies)',
                       's0: remember the newest save (puppet.story state 0), then puppet.cargo deliver <mission>; wait for the final DELIVERY line',
                       'read missions.py (order, units, cargo, save-gate counts) and GET /coop/cases',
                       's0: bounded observation (DELIVER_SAVE_S=%d s) of the game\'s own autosave through puppet.story watch: the '
                       'newest save changes and the save job clears; only with DELIVER_SAVE_STIMULUS=1 fall back to '
                       'puppet.story save 1 and mark that evidence limited' % s['save_s'],
                       'reread missions.py after the save job: order still completed, no cargo record, six lists still zero',
                       'ending: stop, configs restored, fault records, real saves compared, both slots verified, ep1 restored'],
                findings=['delivery (final line, counts, deletion, completion)',
                          'missions (order, unit rows, cargo records)',
                          'save gate (six list counts, read-only)',
                          'autosave/save job (newest save, requests and pending type) and the mission/cargo reread after it',
                          'server cases (u<mission>.0..3)',
                          'original saves and the copies\' redirects'])


def number(text):
    try:
        return float(text)
    except (TypeError, ValueError):
        return float('nan')


def parse_missions(text):
    """One missions.py answer: orders {id: [rows]}, units {mission: {unit: state}}, cargo [records], save gate counts."""
    text = (text or '').replace('\r', '')
    orders, units, cargo = {}, {}, []
    for m in ORDER_ROW.finditer(text):
        oid = int(m['id'], 16)
        orders.setdefault(oid, []).append(dict(state=m['state'], mask=int(m['mask'], 16), flags=int(m['flags'], 16),
                                                no=int(m['no']), detail=int(m['detail'])))
    for m in UNIT_ROW.finditer(text):
        units.setdefault(int(m['mission'], 16), {})[int(m['unit'])] = int(m['state'])
    for m in CARGO_ROW.finditer(text):
        cargo.append(dict(index=int(m['index']), mission=int(m['mission'], 16), flags=int(m['flags'], 16),
                          point=int(m['point']), live=int(m['live']), kind=int(m['kind']), unit=int(m['unit']),
                          at=tuple(number(m[k]) for k in 'xyz')))
    gate = GATE_ROW.search(text)
    return dict(readable=all(p in text for p in ('mission system', 'cargo manager', 'unit table')),
                orders=orders, units=units, cargo=cargo,
                gate=[int(v) for v in gate['counts'].split()] if gate else None)


def stored(snapshot, record):
    """A handed-in story case keeps a record of its row's delivered state at 0,0,0: it is not a piece in the world."""
    return snapshot['units'].get(record['mission'], {}).get(record['unit']) == 2 and record['at'] == (0.0, 0.0, 0.0)


def pieces(snapshot, mission):
    """The units of MISSION that have a piece in this world (in the world or carried, not a stored hand-in)."""
    return sorted({r['unit'] for r in snapshot['cargo'] if r['mission'] == mission and r['live'] in (1, 2)
                   and not stored(snapshot, r)})


def target(snapshot, mission):
    """What the delivery needs, read from one game: the order under way, its rows open and every unit a piece here."""
    rows = snapshot['units'].get(mission, {})
    return dict(readable=snapshot['readable'], mission=mission,
                under_way=any(o['state'] == 'Progress' and o['mask'] != 4 for o in snapshot['orders'].get(mission, [])),
                completed=any(o['mask'] == 4 for o in snapshot['orders'].get(mission, [])),
                rows=sorted(rows), open=sorted(u for u, s in rows.items() if s == 1),
                delivered=sorted(u for u, s in rows.items() if s == 2), pieces=pieces(snapshot, mission))


def find_display(snapshot, display):
    """The static story-order key whose row carries display number DISPLAY (None when no story order has it).

    The mission system also holds native mission instances whose resources carry the same display number but a
    category detail other than a main or sub order (a live dump: 0x3d30d9 and 0x3eb779, detail 9, beside mission
    120 = 0x78, detail 0). Only a detail 0/1 row is a story order (mod/orders.h `story`), and its id is the ledger
    order key the server world's u<key>.<unit> cases use. The first live C1 run took a detail 9 instance (4010201)
    and the game answered "no goal delivery point"; a main order (detail 0) wins if a number were ever shared."""
    for oid, rows in snapshot['orders'].items():
        if any(r['no'] == display and r['detail'] == 0 for r in rows):
            return oid
    story = [oid for oid, rows in snapshot['orders'].items()
             if any(r['no'] == display and r['detail'] in (0, 1) for r in rows)]
    return min(story) if story else None


def destination(state, name):
    """The established destination stance NAME from the kit's story-stances.json (storyplay.py writes it).

    An entry holds `stance` [x,y,z[,heading]] (where the porter stands) and `goal` [x,y,z] (read there). None when
    the file, the entry or a finite stance is absent: the caller names the missing data instead of guessing."""
    if not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9_.-]{0,60}', name or ''):
        return None
    path = Path(state) / 'story-stances.json'
    try:
        data = json.loads(path.read_text())
    except (OSError, ValueError):
        return None
    row = data.get(name) if isinstance(data, dict) else None
    if not isinstance(row, dict):
        return None
    stance = row.get('stance')
    if not isinstance(stance, list) or not 3 <= len(stance) <= 4:
        return None
    try:
        stance = [float(v) for v in stance]
    except (TypeError, ValueError):
        return None
    if not all(math.isfinite(v) for v in stance):
        return None
    return dict(name=name, stance=stance, goal=row.get('goal'), note=row.get('note'))


def parse_goal(line):
    """`ORDER goal id <hex> no <n> state <n> result <n> at X,Y,Z ...` -> {id, no, at}, or None."""
    m = GOAL_ROW.match(line or '')
    if not m:
        return None
    at = re.search(r'\bat (-?[0-9.]+),(-?[0-9.]+),(-?[0-9.]+)', m['rest'])
    return dict(id=int(m['id'], 16), no=int(m['no']), state=int(m['state']), result=int(m['result']),
                at=tuple(float(at[i]) for i in (1, 2, 3)) if at else None,
                text=line.strip())


def story_newest(line):
    """The newest save a mod STORY state/watch line printed: (folder, size, time), or None."""
    m = STORY_NEWEST.search(line or '')
    return (m['folder'], int(m['size']), int(m['time'])) if m else None


def story_activity(line):
    """A mod STORY state/watch line's save state, or None for another line.

    readable/in_game/requests are the mod's SaveState; pending says the DS save manager holds a save type other
    than 0xff (the game is still writing)."""
    m = STORY_STATE.search(line or '')
    if not m:
        return None
    return dict(readable=m['readable'] == '1', in_game=m['in_game'] == '1',
                requests=m['requests'] == '1', pending=int(m['pending']) != 255)


def save_job_finished(lines, baseline):
    """Where the game's save job finished, told only from the mod's STORY state/watch lines.

    BASELINE: the newest save (folder, size, time) read before the job, or None when no save folder was readable.
    A finished job is a line whose save request and pending type are clear and whose newest save differs from
    BASELINE (the game wrote it). With no readable save folder before, a request that cleared while `newest=none`
    is the only evidence the mod can give. None until it can be told.

    The caller starts `puppet.story watch` (the mod watches twice a second) before the bound; the first watch
    line already sees a save that finished while the delivery chain or the mission reread ran."""
    pending = False
    for index, line in enumerate(lines):
        state = story_activity(line)
        if state is None:
            continue
        if state['requests'] or state['pending']:
            pending = True
            continue
        newest = story_newest(line)
        if baseline is not None and newest and newest != baseline:
            return dict(index=index, clear=True, newest=newest,
                        why='the newest save changed: ' + newest[0])
        if baseline is None and newest is not None:
            return dict(index=index, clear=True, newest=newest,
                        why='a save folder appeared: ' + newest[0])
        if baseline is None and pending and 'newest=none' in line:
            return dict(index=index, clear=True, newest=None,
                        why='the save request cleared (no save folder was readable)')
    return None


def delivery_verdict(lines):
    """Judge the DELIVERY lines of one run: the final state, the counts line, the deletion and the completion."""
    text = '\n'.join(lines)
    final = None
    for line in lines:
        m = FINAL_ROW.match(line)
        if m:
            final = 'done' if m.group(1) == 'done' else 'failed'
    done = DONE_ROW.findall(text)
    counts = [int(v) for v in done[-1].split()] if done else None
    return dict(started='DELIVERY started' in text, final=final, counts=counts, counts_reset=counts == [0] * 6,
                completed_line='DELIVERY the order is completed in this game' in text,
                deletion_line="DELIVERY the pieces taken are deleted (the terminal's leave)" in text,
                refused=[line for line in lines if 'DELIVERY refused' in line],
                failures=[line for line in lines if line.startswith('DELIVERY failed:')],
                lines=[line for line in lines if line.startswith('DELIVERY')][-30:])


def missing_seeds(state, baseline, world):
    """The exact test saves this run needs, absent from the kit's save-baseline folder (empty when all are there)."""
    base = Path(state) / 'save-baselines'
    needed = [base / baseline, base / (baseline + '-s1'), base / world / 'server-world.json']
    return [str(path) for path in needed if not path.exists()]


# ---- the live run (the kit is imported only after entry() has handled --dry) ---------------------------------------------


def configure(c, slot):
    c.update(case_ledger=True, group_orders=True, share_story_cases=True)


def live(tag):
    import kitenv
    import smokelib
    import group_live
    import traceback
    until = group_live.until
    s = settings()
    missing = missing_seeds(kitenv.STATE, s['baseline'], s['world'])
    if missing:
        print(json.dumps({'missing_inputs': missing,
                          'needed': 'DELIVER_BASELINE (s0) and its -s1 test save, and DELIVER_WORLD/server-world.json'},
                         indent=1))
        return 2
    live = group_live.Live('deliver', tag, PORT)
    if live.warm:
        raise SystemExit('deliver: run it cold: it completes the order, so it must not leave a warm session changed')
    report, ok, started = live.report, True, time.time()
    runtime, mods, originals, check = live.runtime, live.mods, live.originals, live.check

    def read(slot, mission=None):
        args = [str(live.runtime.run(slot)['pid']), 'all'] + ([f'units={mission:x}'] if mission else [])
        answer = subprocess.run([*group_live.PY, smokelib.win(live.tools / 'missions.py'), *args],
                                capture_output=True, text=True, errors='replace', timeout=90, cwd='/mnt/c')
        if answer.returncode:
            raise RuntimeError('missions.py: ' + (answer.stderr or answer.stdout)[-400:])
        return parse_missions(answer.stdout)

    def goal(mission):
        mark = len(live.log(0))
        live.ds(0, 'cmd', 'puppet.cargo', 'goal', str(mission))
        line = until(lambda: next((l for l in live.log(0)[mark:].splitlines() if l.startswith('ORDER goal id ')), None), 20)
        return parse_goal(line)

    def server_units(mission, at):
        area = s['area']
        found = re.search(r'^MAP area (\d+)', live.log(0), re.M)
        if found:
            area = int(found.group(1))
        data = live.http('GET', '/coop/cases?area=%d&r=3000&x=%g&z=%g' % (area, at[0], at[1]),
                         token=live.tokens[0], header='X-Coop-Token')
        return {c['id']: c for c in data.get('cases', []) if str(c.get('id', '')).startswith('u%d.' % mission)}

    def story_state():
        """The copy's newest save now (`puppet.story state 0`, the pinned read-only lab verb): the STORY line, or None."""
        mark = len(live.log(0))
        live.ds(0, 'cmd', 'puppet.story', 'state', '0')
        return until(lambda: next((l for l in live.log(0)[mark:].splitlines()
                                   if l.startswith('STORY test: state ')), None), 10)

    def story_lines(mark):
        return [l for l in live.log(0)[mark:].splitlines() if l.startswith(('STORY watch:', 'STORY test:'))]

    def observe_save(baseline, baseline_known):
        """Observe the game's own save job, bounded; the opt-in stimulus only when no automatic save is seen.

        The watch reads the newest save folder and the game's save request/pending state twice a second. An
        automatic save that finished while the delivery chain or the verify stage ran is already on the first
        watch line. With DELIVER_SAVE_STIMULUS=1 and no automatic save, ask the pinned native checkpoint
        (`puppet.story save 1`, the game's DSCreateSaveGame(Automatic)) and judge that job; the record says the
        evidence is limited. BASELINE_KNOWN: the pre-chain STORY line carried a `newest=` field (a save or an
        explicit `none`); without it a changed save cannot be told and the run records that instead of guessing."""
        mark = len(live.log(0))
        live.ds(0, 'cmd', 'puppet.story', 'watch', str(min(s['save_s'], 600)))
        automatic = until(lambda: save_job_finished(story_lines(mark), baseline), s['save_s'], 1) \
            if baseline_known else None
        record = dict(baseline=baseline, baseline_known=baseline_known, bound_s=s['save_s'],
                      automatic=bool(automatic))
        if not baseline_known:
            record['baseline_missing'] = ('no STORY test: state line with a newest= field before the chain: '
                                          'a save cannot be told from the log')
        if automatic:
            record['finished'] = automatic
        elif s['stimulus']:
            ask = len(live.log(0))
            live.ds(0, 'cmd', 'puppet.story', 'save', '1')
            asked = until(lambda: re.search(r'^STORY test: (?:asking for a checkpoint|save not asked)[^\n]*',
                                            live.log(0)[ask:], re.M), 20, .5)
            record['stimulus'] = 'puppet.story save 1'
            record['asked'] = asked.group(0) if asked else None
            record['limited'] = ('the native lab checkpoint stimulus proves the pinned save path and the mission/cargo '
                                 'reread after the job, not that the game saves by itself after a delivery (run without '
                                 'DELIVER_SAVE_STIMULUS for that)')
            if asked and asked.group(0).startswith('STORY test: asking for a checkpoint') and baseline_known:
                record['finished'] = until(lambda: save_job_finished(story_lines(ask), baseline), s['save_s'], 1)
        record['lines'] = story_lines(mark)[-12:]
        return record

    try:
        with live.stage('setup'):
            live.world_seed = Path(kitenv.STATE) / 'save-baselines' / s['world'] / 'server-world.json'
            live.setup(configure, ('--policy-set', 'cargo=on'), baseline=(s['baseline'], '--per-slot'))

        with live.stage('arrive'):
            first = read(0)
            mission = s['mission'] if s['mission_set'] else (find_display(first, s['display']) or s['mission'])
            report['mission'] = mission
            stance = destination(kitenv.STATE, s['destination'])
            report['destination'] = stance or {'name': s['destination'],
                                               'missing': str(Path(kitenv.STATE) / 'story-stances.json')}
            if not stance:
                raise RuntimeError('no established destination stance %r in %s: record it with `storyplay.py TAG stance SLOT X Y Z NAME` '
                                   'or set DELIVER_DEST' % (s['destination'], Path(kitenv.STATE) / 'story-stances.json'))
            # Known loaded-order step: the order's goal point streams in near its destination, and the ledger makes the
            # arrived copies only within 60 m of it. storyplay travel holds Sam on the stance while the ground streams;
            # a drop from 20-40 m spills the cargo off his back, and a guessed goal coordinate is never used.
            end = time.time() + s['travel_s']
            while time.time() < end:
                live.ds(0, 'cmd', 'puppet.ride', 'place', *stance['stance'])
                time.sleep(0.4)
            time.sleep(3)
            found = goal(mission)
            report['goal'] = found
            if not (found and found.get('id') == mission and found.get('at')
                    and all(math.isfinite(v) for v in found['at'])):
                raise RuntimeError('no usable goal for order %d after the %r destination: %s' %
                                   (mission, s['destination'], found or 'no ORDER goal line'))
            at = found['at']
            mark = len(live.log(0))
            live.ds(0, 'cmd', 'puppet.ride', 'place', '%.2f' % at[0], '%.2f' % at[1], '%.2f' % (at[2] + 1), '0')
            live.require('place', bool(until(lambda: re.search(r'^RIDE place (done|refused|unavailable)', live.log(0)[mark:], re.M), 20)))
            time.sleep(2)

            def arrived():
                snapshot = read(0, mission)
                state = target(snapshot, mission)
                return state if len(state['pieces']) == 4 and not state['delivered'] and len(state['open']) == 4 else None
            state = until(arrived, s['arrive_s'], 3)
            report['before'] = state or target(read(0, mission), mission)
            check('order_under_way', bool(state and state['under_way']))
            check('all_unit_rows_open', bool(state and len(state['open']) == 4 and not state['delivered']))
            check('four_arrived_pieces', bool(state and len(state['pieces']) == 4))
            if not state:
                raise RuntimeError('the arrived copies did not appear: ' + json.dumps(report['before'])[:600])

        with live.stage('deliver'):
            # The newest save before the chain: after it, any changed newest save is the game's own autosave
            # (this smoke asks no save by default). Read-only lab verb; it writes nothing to the game.
            before_save = story_state()
            baseline = story_newest(before_save)
            baseline_known = bool(before_save and 'newest=' in before_save)
            report['save'] = dict(baseline=baseline, baseline_known=baseline_known, before=before_save)
            mark = len(live.log(0))
            live.ds(0, 'cmd', 'puppet.cargo', 'deliver', str(mission))
            live.require('delivery_started', bool(until(
                lambda: 'DELIVERY started' in live.log(0)[mark:] or 'DELIVERY refused' in live.log(0)[mark:], 20)))
            live.require('delivery_finished', bool(until(
                lambda: re.search(r'^DELIVERY (done|failed: [^\n]*)$', live.log(0)[mark:], re.M), s['run_s'], 1)))
            verdict = delivery_verdict([l for l in live.log(0)[mark:].splitlines() if l.startswith('DELIVERY')])
            report['delivery'] = verdict
            check('chain_done', verdict['final'] == 'done')
            check('order_completed_line', verdict['completed_line'])
            check('counts_reset', verdict['counts_reset'])
            check('cargo_delete_line', verdict['deletion_line'])
            check('no_refusal', not verdict['refused'])

        with live.stage('verify'):
            def settled():
                snapshot = read(0, mission)
                state = target(snapshot, mission)
                clean = not [r for r in snapshot['cargo'] if r['mission'] == mission]
                return (snapshot, state) if state['completed'] and clean else None
            got = until(settled, 30, 2)
            snapshot, state = got if got else (read(0, mission), target(read(0, mission), mission))
            report['after'] = state
            report['gate'] = snapshot['gate']
            check('order_done', bool(state['completed']))
            check('cargo_deleted', not [r for r in snapshot['cargo'] if r['mission'] == mission])
            check('lists_reset_process', snapshot['gate'] == [0] * 6)
            check('save_gate_readable', snapshot['gate'] is not None)
            try:
                def all_delivered():
                    units = server_units(mission, at)
                    return units if len(units) == 4 and all(c.get('where') == 'delivered' for c in units.values()) else None
                got = until(all_delivered, 60, 3)
                report['server_cases'] = {k: c.get('where') for k, c in sorted((got or server_units(mission, at)).items())}
                check('ledger_all_delivered', bool(got))
            except Exception as error:
                report['server_cases_error'] = repr(error)[-400:]
                check('ledger_all_delivered', False)

        with live.stage('save'):
            # The acceptance gap: the game's own normal checkpoint/autosave after the terminal chain, once all six
            # save-gate lists read zero. The watch is bounded; the fallback stimulus is opt-in and its evidence is
            # marked limited. Then reread the mission/cargo the save had to carry, after the job finished.
            record = observe_save(baseline, baseline_known)
            report['save'].update(record)
            report['save']['evidence'] = ('automatic' if record.get('automatic') else
                                          'limited native checkpoint stimulus' if record.get('stimulus') else 'none')
            check('save_job_observed', bool(record.get('finished')))
            check('save_job_completed', bool((record.get('finished') or {}).get('clear')))
            if record.get('limited'):
                report.setdefault('warnings', []).append(record['limited'])
            snapshot = read(0, mission)
            state = target(snapshot, mission)
            report['save_after'] = state
            report['save_gate'] = snapshot['gate']
            check('save_gate_readable_after_save', snapshot['gate'] is not None)
            check('order_done_after_save', bool(state['completed']))
            check('cargo_deleted_after_save', not [r for r in snapshot['cargo'] if r['mission'] == mission])
            check('lists_reset_after_save', snapshot['gate'] == [0] * 6)
    except SystemExit:
        ok = False
    except Exception:
        ok = False
        report['error'] = traceback.format_exc()[-1200:]
    finally:
        runtime.cleanup(mods, originals, check)
        check('original_saves_isolated', live.report.get('saves_unchanged') is True)
        report['pass'] = bool(ok and live.ok)
        report['seconds'] = round(time.time() - started)
        # A stimulus-only save is recorded evidence, not the automatic save acceptance: do not call it live verified.
        report['live_verified'] = bool(report['pass'] and not (report.get('save') or {}).get('limited'))
        print(json.dumps(report, indent=1, ensure_ascii=False))
        sys.exit(0 if report['pass'] else 1)


if __name__ == '__main__':
    entry('deliver', __doc__, __file__, plan_extra)   # --dry/--plan exits here, before the kit is imported
    sys.exit(live(sys.argv[1]))
