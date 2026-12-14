#!/usr/bin/env python3
"""A ledger case carried through a voidout (mod config `case_ledger`, server `GET /coop/cases`) between two real games.

Usage: dskit smoke voidoutcargo TAG [--dry|--plan].

Mod `feature caseledger` (docs/reference/features/lost-cargo.md, "With case_ledger on"): a carried ledger case whose record the game
frees within 60 s of a NEW crater of this game's own porter, with their last place inside the crater's radius plus 25 m, is told to the
ledger as `lose` (the server says `lost`), never `gone`; the mod logs `CASES a carried case was lost in a voidout: ID`. The crater table
is read whether or not `group_voidouts` is on (it is NOT turned on here: the detection must not need it). Craters the mod queued for
another player never count (that is game-free tested only).

A real voidout needs a Catcher; this smoke makes the two halves itself and is honest about it: the crater is the lab's own-crater
command (`puppet.cargo voidout 1075`: a 75 m crater 70 m ahead of the porter, added to the game's queue as this game's own, the way a
real one is; the porter is inside it), and the porter's loss of the case is deathphoto's fatal fall (the ledgerdeath recipe: placed 80 m
up). Both signals then hold at once (the porter is down AND a crater is new), which the mod answers with one `lose`, the voidout named.
A crater alone must change nothing (checked first, while the case is still on their back). What a REAL voidout does to a carried case is
what this smoke cannot make: an earlier real run (a porter caught by gazers) dropped the crate to the ground instead of freeing it.

Two group-play copies (group_live.Live, ep3-28h, case_ledger on in both, server rule `cargo=on`). Stages:
 crate   as ledgerdeath: s0 makes a Resins crate and picks it up with E. Hard: the server lists exactly one new case of it, `porter`,
         holder s0's account; s1's game shows no copy of it within 40 s.
 voidout `voidout 0` lists the crater table (recorded), `voidout 1075` adds the crater (hard: it is added and then listed, one more),
         a control wait of 8 s with the case still on their back (hard: the server still says `porter`, no `lost in a voidout` line),
         then the fatal fall (hard: they died, they respawned: the revive pad as ledgerdeath). Observed at their death and after the
         respawn: s0's CASES lines, the server's cases, both games' Resins records, the table again.
 after   once the server's answer has stopped changing (at most 60 s). Hard: at most one live case; neither game has two records;
         when the game freed the record (s0 has no Resins record beyond its start and carries none) the server says `lost`, once, and
         the log has exactly one `lost in a voidout` line; when the game kept the case (a record is still there) that is recorded
         (observations.game_kept_it) and only the duplicate checks apply; s1 has at most one copy within 40 s; both games alive, no
         fault record, no CASES refusal. Recorded, never judged: whether the game itself sent a LostObject mission to the server
         (the server's calls.log: every `addMissions` and the ones naming LostObject, as lostcargo_smoke's trace_calls reads it).
Not known before the first run: whether the fall frees the record at all (ledgerdeath's own result says gone), whether the porter's
vitals say dead before or after the crater, where the server puts a lost case (the porter's last place), and whether the game sends
`addMissions` for it.
"""
from feature_smoke import entry
import json
import math
import os
import re
import sys
import time
import traceback
from group_live import Live, until, in_world

entry('voidoutcargo', __doc__, __file__, lambda: dict(
    stages=['crate', 'voidout', 'after'], baseline='ep3-28h', policy_set='cargo=on',
    unverified='the crater is the lab command and the death a fatal fall, not a real catch; whether the fall frees the record, and whether the game sends a LostObject mission, are observations; the revive pad is deathphoto\'s assumption'))

live = Live('voidoutcargo', sys.argv[1], 48102)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log
RESINS = 0x0782598d   # 125983117
SPOT = (1060.0, 410.0)   # where the crate lands from a porter at 1058,410 facing west
Z = '143.63'
PICKUP = ['tap C', 'wait 1500', 'tap C', 'wait 2500', 'tap E 200', 'wait 3000']
REVIVE_PAD = [l.strip() for l in os.environ.get('DEATHPHOTO_REVIVE_PAD', 'key LMB 5000;wait 1000').split(';') if l.strip()]
REFUSAL = re.compile(r'^CASES [^\n]*(?:status [45]\d\d|not applied|refused|no record of|unavailable|could not be read)[^\n]*', re.M)
DEATH_LINES = r'^CASES (?:put|lose|gone|a carried case was (?:made lost cargo|lost in a voidout))[^\n]*'
VOIDOUT_LINE = r'^CASES a carried case was lost in a voidout[^\n]*'
CRATER_ADDED = r'^VOIDOUT test: crater (\d+) added'
CRATER_COUNT = r'^VOIDOUT test: (?:\(unreadable\) )?(\d+) craters, counter (\d+)'
LIVE_WHERE = ('ground', 'porter', 'vehicle', 'cart', 'shelf', 'lost')   # every `where` but gone and delivered
OBS = report.setdefault('observations', {})   # facts recorded, never judged
base = dict(ids=set(), count={0: 0, 1: 0}, ground={0: 0, 1: 0}, carried={0: 0, 1: 0})
state = dict(account='', fall=None, respawn=None, crater_at=None, trace_mark=0)


def configure(c, slot):
    c.update(case_ledger=True)


def lines(slot, pattern, start=0):
    return re.findall(pattern, log(slot)[start:], re.M)


def area():
    m = re.search(r'^MAP area (\d+)', log(0), re.M)
    return int(m[1]) if m else int(os.environ.get('VOIDOUTCARGO_AREA', '200'))


def position(slot):
    """Where the porter stands in the game's axes (x, y on the ground, z up) from his presence log; None until there is one."""
    r = runtime.run(slot)
    path = live.lab / f's{slot}/redirect-data/mod' / f"presence-{r['pid']}-{r['created']:016x}.jsonl"
    try:
        with path.open('rb') as f:
            f.seek(0, 2); f.seek(max(0, f.tell() - 16384)); text = f.read().decode(errors='replace').splitlines()
    except OSError:
        return None
    for line in reversed(text):
        try:
            local = json.loads(line)['local']
        except (ValueError, KeyError):
            continue
        if local.get('available'):
            return [local['x'], local['z'], local['y']]   # deathphoto's: the log's z is north, y up
    return None


def server_cases(slot):
    """The server's cases of the crate's item the baseline did not have (every `where`), as one slot sees them (the wire's axes:
    y up, north z); None when the feed could not be read."""
    try:
        feed = live.http('GET', '/coop/cases?area=%d&r=3000&x=%g&z=%g' % (area(), SPOT[0], SPOT[1]), token=live.tokens[slot], header='X-Coop-Token')
    except Exception as error:
        report['feed_error_s%d' % slot] = str(error)[-160:]
        return None
    return [c for c in feed.get('cases', []) if c.get('hash') == RESINS and c.get('id') not in base['ids']]


def live_cases(slot=1):
    return [c for c in (server_cases(slot) or []) if c.get('where') in LIVE_WHERE]


def server_view(cases):
    return [{k: c.get(k) for k in ('id', 'where', 'holder', 'owner', 'carrier', 'x', 'y', 'z', 'area', 'lease', 'mission')} for c in cases or []]


def resins(slot, secs=15):
    """Every Resins record the game lists (`puppet.cargo list 0`): {index: (state, (x, y, z))}; None when no list came."""
    mark = len(log(slot)); ds(slot, 'cmd', 'puppet.cargo', 'list', '0')
    line = until(lambda: re.search(r'^CARGO list \d+ records[^\n]*', log(slot)[mark:], re.M), secs, .5)
    if not line:
        return None
    out = {}
    for m in re.finditer(r'i=(\d+) slot=\w+ h=0x\w+ s=0x(\w+) item=0x(\w+) at=([-\d.e+]+),([-\d.e+]+),([-\d.e+]+)', line.group(0)):
        if int(m[3], 16) == RESINS:
            out[int(m[1])] = (int(m[2], 16), tuple(float(m[k]) for k in (4, 5, 6)))
    return out


def rec(slot, index, secs=10):
    mark = len(log(slot)); ds(slot, 'cmd', 'puppet.cargo', 'rec', str(index))
    line = until(lambda: re.search(r'^CARGO rec %d [^\n]*' % index, log(slot)[mark:], re.M), secs, .5)
    return line.group(0)[:300] if line else ''


def carried(slot):
    try:
        return {int(k): v for k, v in runtime.reader(slot, 'groupstate.py', 'carry').items()}.get(RESINS, 0)
    except Exception:
        return None


def ground_count(records):
    return sum(1 for s, _ in (records or {}).values() if s >> 8 & 0xff == 1)   # the state's second byte: 1 on the ground (caseledger_smoke's)


def metres(pos, at):
    return None if not at else round(math.dist((pos[0], pos[1]), (at[0], at[1])), 1)


def records_view(slot, records):
    """Each Resins record a game lists: its state, place, the metres from the fall place and from the respawn place, its `rec` line."""
    out = []
    for index, (st, pos) in sorted((records or {}).items()):
        out.append(dict(index=index, state=hex(st), loc=st >> 8 & 0xff, at=[round(p, 1) for p in pos],
                        from_fall=metres(pos, state['fall']), from_respawn=metres(pos, state['respawn']), rec=rec(slot, index)))
    return out


def copies(slot):
    """The game's own Resins records beyond its start: (listed, carried plus on the ground); None when a read failed."""
    now, held = resins(slot), carried(slot)
    if now is None or held is None:
        return None
    return len(now) - base['count'][slot], (held - base['carried'][slot]) + (ground_count(now) - base['ground'][slot])


def status(slot):
    r = runtime.run(slot)
    return runtime.reader(slot, 'group_play_read.py', 'status', f"{r['created']:x}")['status'].get('group_cases', {})


def place(slot, x, y, heading, z=Z):
    ds(slot, 'cmd', 'puppet.ride', 'place', '%.2f' % x, '%.2f' % y, z, '%g' % heading)


def vitals(slot):
    try:
        return runtime.reader(slot, 'groupstate.py', 'vitals')
    except Exception:
        return {}


def craters(slot, secs=15):
    """The game's crater table as the lab lists it (`puppet.cargo voidout 0`): (count, counter, [rows]); None when no answer came."""
    mark = len(log(slot)); ds(slot, 'cmd', 'puppet.cargo', 'voidout', '0')
    got = until(lambda: re.search(CRATER_COUNT, log(slot)[mark:], re.M), secs, .5)
    if not got:
        return None
    time.sleep(1)
    rows = re.findall(r'^VOIDOUT crater [^\n]*', log(slot)[mark:], re.M)
    return int(got[1]), int(got[2]), rows[:12]


def mission_calls():
    """The server's calls.log since the stage began: every `addMissions` call and the ones naming a LostObject (the game's own lost cargo)."""
    lines = live.trace().splitlines()[state['trace_mark']:]
    add = [l for l in lines if re.match(r'^\d+ \S+ \S*/addMissions ', l)]
    return dict(add_missions=len(add), lost_object=[l[:300] for l in add if 'LostObject' in l or '"mt":2' in l][:5], add_missions_lines=[l[:200] for l in add][:5])


def look(name, mark):
    """What s0's log, the server and both games say about the crate now, as one observation."""
    now = dict(
        cases_lines_s0=lines(0, DEATH_LINES, mark[0])[:12],
        cases_lines_s1=lines(1, r'^CASES (?:create|delete|put|lose|gone|take|add|arrive)[^\n]*', mark[1])[:12],
        server=server_view(server_cases(1)),
        carried_s0=carried(0), carried_s1=carried(1),
        records_s0=records_view(0, resins(0)), records_s1=records_view(1, resins(1)),
        voidout_lines_s0=lines(0, VOIDOUT_LINE, mark[0]), craters_s0=craters(0),
        vitals_s0={k: v for k, v in vitals(0).items() if k in ('dead', 'caught', 'known')})
    OBS[name] = now
    return now


# -- stages -----------------------------------------------------------------------------------------------------------
def stage_crate():
    check('ledger_on', bool(until(lambda: all('CASES on:' in log(s) for s in (0, 1)), 90)))
    check('hello_answered', bool(until(lambda: all('CASES hello answered: status 200' in log(s) for s in (0, 1)), 60)))
    check('both_see_each_other', bool(until(lambda: all(re.search(r'OTHERS near 1 connected 1 bodies made 1 shown 1', log(s)) for s in (0, 1)), 60)))
    base['ids'] = {c['id'] for c in (server_cases(0) or [])}
    for s in (0, 1):
        now = resins(s) or {}
        base['count'][s], base['ground'][s], base['carried'][s] = len(now), ground_count(now), carried(s) or 0
    report['baseline'] = dict(ids=sorted(base['ids']), count=base['count'], ground=base['ground'], carried=base['carried'])
    mark = len(log(0))
    place(1, 1050.0, 410.0, 0); place(0, 1058.0, 410.0, 180); time.sleep(12)
    ds(0, 'cmd', 'puppet.cargo', 'create', str(RESINS))
    live.require('crate_made_s0', until(lambda: 'CARGO create id=' in log(0)[mark:], 20))
    cases = until(lambda: server_cases(0) or None, 30, 2) or []
    live.require('server_has_one_new_case', len(cases) == 1)
    report['case_id'] = cases[0]['id']
    time.sleep(5)
    got = False
    for _ in range(3):   # the porter 0.9 m west of the crate, facing it, then the game's own E
        place(0, SPOT[0] - 0.9, SPOT[1], 0); time.sleep(3)
        ds(0, 'pad', *PICKUP)
        if until(lambda: (carried(0) or 0) > base['carried'][0], 8, 2):
            got = True
            break
    live.require('s0_carries_it', got)
    held = until(lambda: [c for c in (server_cases(0) or []) if c.get('where') == 'porter'] or None, 30, 2) or []
    report['server_after_pickup'] = server_view(held)
    state['account'] = status(0).get('account', '')
    report['account_s0'] = state['account']
    check('server_porter_is_s0', len(held) == 1 and held[0]['id'] == report['case_id'] and bool(state['account']) and held[0].get('holder') == state['account'])
    check('one_ledger_case', len(live_cases()) == 1)
    check('s1_shows_no_copy_in_40s', bool(until(lambda: (lambda c: c is not None and c[0] <= 0 and c[1] <= 0)(copies(1)), 40, 3)))


def stage_voidout():
    mark = (len(log(0)), len(log(1)))
    state['trace_mark'] = len(live.trace().splitlines())
    here = until(lambda: position(0), 15, 1)
    live.require('s0_position_known', here is not None)
    state['fall'] = here
    OBS['fall_place'] = [round(p, 1) for p in here]
    before = craters(0)
    OBS['craters_before'] = before
    live.require('crater_table_read', before is not None)
    # the crater: this game's own, 70 m ahead, 75 m wide (the porter stands inside it); the lab command queues it as the game does
    ds(0, 'cmd', 'puppet.cargo', 'voidout', '1075')
    added = until(lambda: re.search(CRATER_ADDED, log(0)[mark[0]:], re.M), 30, 1)
    live.require('crater_added', bool(added))
    state['crater_at'] = time.monotonic()
    time.sleep(3)
    after = craters(0)
    OBS['craters_after'] = after
    check('crater_listed', bool(after) and bool(before) and after[0] == before[0] + 1)
    # a crater alone loses nothing: the case is still on their back and the ledger says porter
    time.sleep(8)
    held = [c for c in (server_cases(0) or []) if c.get('where') == 'porter']
    OBS['server_after_crater'] = server_view(held)
    check('crater_alone_loses_nothing', len(held) == 1 and (carried(0) or 0) > base['carried'][0] and not lines(0, VOIDOUT_LINE, mark[0]))
    died_at = time.monotonic()
    # deathphoto's fatal fall: placed 80 m up, no Down flag injected; the carried crate is on his back (the same x, y: still in the crater).
    ds(0, 'cmd', 'puppet.ride', 'place', str(here[0]), str(here[1]), str(here[2] + 80), '0')
    live.require('s0_died', until(lambda: vitals(0).get('dead'), 90, 1))
    OBS['seconds_to_death'] = round(time.monotonic() - died_at, 1)
    OBS['seconds_crater_to_death'] = round(time.monotonic() - state['crater_at'], 1)
    time.sleep(10)   # the mod's watch and the report's answer
    look('died', mark)
    # the Seam's revive key, as deathphoto and groupcarry; back in the world
    ds(0, 'pad', *REVIVE_PAD)
    live.require('s0_respawned', until(lambda: not vitals(0).get('dead') and in_world(live.ui(0)), 180, 3))
    state['respawn'] = until(lambda: position(0), 15, 1)
    OBS['respawn_place'] = [round(p, 1) for p in state['respawn']] if state['respawn'] else None
    OBS['respawn_metres_from_fall'] = metres(state['fall'], state['respawn'])
    time.sleep(10)
    look('respawned', mark)
    state['mark'] = mark


def stage_after():
    mark = state.get('mark') or (0, 0)
    # the server's answer once it stops changing (the respawn's hello, the 30 s dead window)
    last, stable = None, 0
    def settled():
        nonlocal last, stable
        now = server_view(server_cases(1))
        stable = stable + 1 if now == last else 0
        last = now
        return stable >= 2
    OBS['settled'] = bool(until(settled, 60, 5))
    final = look('final', mark)
    cases = final['server']
    report['server_final'] = cases
    live_now = [c for c in cases if c.get('where') in LIVE_WHERE]
    check('ledger_at_most_one_live_case', len(live_now) <= 1)
    told = lines(0, VOIDOUT_LINE, mark[0])
    OBS['voidout_lines_s0'] = told
    c0 = copies(0)
    freed = c0 is not None and c0[0] <= 0 and c0[1] <= 0   # no record of the crate beyond s0's start, carried or lying
    OBS['game_freed_the_record'] = freed
    OBS['game_kept_it'] = not freed
    if freed:   # the game took the case off their back for good: the ledger must call it lost cargo, once, with the voidout named
        check('freed_case_is_lost', len(live_now) == 1 and live_now[0].get('where') == 'lost')
        check('voidout_told_once', len(told) == 1)
    else:
        OBS['not_judged'] = 'the game kept the case (a record of it is still in s0): lost/voidout checks skipped'
        check('voidout_told_at_most_once', len(told) <= 1)
    OBS['game_missions'] = mission_calls()
    OBS['ledger_case_count'] = len(live_now)
    OBS['server_where'] = [c.get('where') for c in cases]
    on_floor = any(c.get('where') in ('ground', 'lost') for c in live_now)
    OBS['server_on_ground_or_lost'] = on_floor
    peak = {1: 0}
    if on_floor:   # s1's game has at most one copy, and it does not make a second one over the next 40 s
        def one_copy():
            c = copies(1)
            peak[1] = max(peak[1], c[0] if c else 0)
            return c is not None and c[0] <= 1
        check('s1_at_most_one_copy_in_40s', bool(until(one_copy, 40, 4)))
    else:
        OBS['s1_copy_wait'] = 'skipped: the server does not list the crate on the ground or lost'
        time.sleep(8)
    final_copies = {s: copies(s) for s in (0, 1)}
    OBS['copies'] = {'s%d' % s: dict(listed_beyond_start=c[0], carried_plus_ground_beyond_start=c[1]) if c else None for s, c in final_copies.items()}
    check('s0_at_most_one_record', bool(final_copies[0]) and final_copies[0][0] <= 1 and final_copies[0][1] <= 1)
    check('s1_at_most_one_record', bool(final_copies[1]) and final_copies[1][0] <= 1 and final_copies[1][1] <= 1)
    OBS['s1_peak_listed_beyond_start'] = peak[1]
    report['cases_lines'] = {'s%d' % s: lines(s, r'^CASES [^\n]*')[-20:] for s in (0, 1)}
    bad = {'s%d' % s: [l.strip()[:200] for l in REFUSAL.findall(log(s))][:8] for s in (0, 1)}
    report['refusals'] = bad
    check('no_cases_refusals', not any(bad.values()))
    report['status_end'] = {'s%d' % s: status(s) for s in (0, 1)}
    check('alive', live.alive())
    launches = runtime.started or [(s, runtime.active[s]) for s in live.slots]
    check('no_crash_records', all(runtime.no_faults(s, launches) for s in live.slots))


try:
    live.setup(configure, ('--policy-set', 'cargo=on'))
    live.run_stages([('crate', stage_crate), ('voidout', stage_voidout), ('after', stage_after)])
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
