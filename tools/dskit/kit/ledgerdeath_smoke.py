#!/usr/bin/env python3
"""A ledger case through its porter's death (mod config `case_ledger`, server `GET /coop/cases`) between two real games.

Usage: dskit smoke ledgerdeath TAG [--dry|--plan].

Mod `feature caseledger` (docs/design/case-ledger.md "Absence, death, voidout and reload"): when a porter dies the game drops or
loses his cases; the mod reports each case it saw leave his back as `put` (it lies in the world) or `lose` (the game made it
lost cargo, H6: the mod logs `CASES a carried case was made lost cargo by the game` while his game says dead and for 30 s after),
and a carried case that simply vanishes is `gone`; the others see it where it fell. The mod's log lines are `CASES put|lose|gone
ID -> status N`. Which of the three a real fatal fall gives, where the server puts the case and what the other game shows is
NOT KNOWN: all of it is recorded, none of it is judged.

Two group-play copies (group_live.Live, ep3-28h, case_ledger on in both, server rule `cargo=on`). Stages:
 crate   s0 makes a Resins crate (the kit's `puppet.cargo create`, 2 m behind him at 1058,410 facing west) and picks it up with E
         (caseledger_smoke's recipe). Hard: the server lists exactly one new case of it, `porter`, holder s0's account; s1's game
         shows no copy of it within 40 s (it made one while the crate lay on the ground, and the take deletes it).
 die     s0 dies by deathphoto's fatal fall while carrying it: placed 80 m above where he stands (`puppet.ride place`, no Down
         flag injected) until his game says dead, then the Seam's revive key (DEATHPHOTO_REVIVE_PAD, default `key LMB 5000;wait
         1000`, as deathphoto and groupcarry) until he is alive in the world again. Hard: he died, he respawned. Observed at his
         death and after the respawn (observations.died / observations.respawned): s0's CASES lines (put / lose / gone / the lost
         cargo line), the crate's cases on the server (where, holder, carrier, place, lease), s0's and s1's Resins records (state,
         loc, place, metres from the fall place and from the respawn place) and what s0 carries.
 after   once the server's answer has stopped changing (observations.settled, at most 60 s). Observed, never judged: the above, s1's
         records over 40 s. Hard: the ledger has at most one live case (not `gone`/`delivered`) of the crate; neither game has two
         records of it (the game's list beyond its start, and carried plus on the ground); when the server lists it on the ground or
         lost, s1's game has at most one copy of it within 40 s; both games alive, no fault record, no CASES refusal, failure or
         `not applied` line in either log.
Not known before the first run: whether the fall gives `put`, `lose` or `gone` (or two of them), where the server places the case
(ground at the fall place, lost, or still porter), whether the respawn's hello keeps, removes or adopts it, whether `puppet.cargo
list 0` lists a record that is carried (the duplicate checks therefore also read the carried count and the ground records), whether
the crate survives in s0's game at all, what s1 shows and where (near the fall, near the respawn, or nowhere), whether the revive
pad is enough on a cold run (deathphoto's assumption: if the game needs more, `s0_respawned` fails), and whether a fall of 80 m
with a carried crate kills at all (deathphoto's recipe killed a porter without one).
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

entry('ledgerdeath', __doc__, __file__, lambda: dict(
    stages=['crate', 'die', 'after'], baseline='ep3-28h', policy_set='cargo=on',
    unverified='the case of a dead porter: put, lose or gone, its place on the server and in the other game, are observations; the revive pad is deathphoto\'s assumption'))

live = Live('ledgerdeath', sys.argv[1], 48074)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log
RESINS = 0x0782598d   # 125983117
SPOT = (1060.0, 410.0)   # where the crate lands from a porter at 1058,410 facing west
Z = '143.63'
PICKUP = ['tap C', 'wait 1500', 'tap C', 'wait 2500', 'tap E 200', 'wait 3000']
REVIVE_PAD = [l.strip() for l in os.environ.get('DEATHPHOTO_REVIVE_PAD', 'key LMB 5000;wait 1000').split(';') if l.strip()]
REFUSAL = re.compile(r'^CASES [^\n]*(?:status [45]\d\d|not applied|refused|no record of|unavailable|could not be read)[^\n]*', re.M)
DEATH_LINES = r'^CASES (?:put|lose|gone|a carried case was made lost cargo)[^\n]*'
LIVE_WHERE = ('ground', 'porter', 'vehicle', 'cart', 'shelf', 'lost')   # every `where` but gone and delivered
OBS = report.setdefault('observations', {})   # facts recorded, never judged
base = dict(ids=set(), count={0: 0, 1: 0}, ground={0: 0, 1: 0}, carried={0: 0, 1: 0})
state = dict(account='', fall=None, respawn=None)


def configure(c, slot):
    c.update(case_ledger=True)


def lines(slot, pattern, start=0):
    return re.findall(pattern, log(slot)[start:], re.M)


def area():
    m = re.search(r'^MAP area (\d+)', log(0), re.M)
    return int(m[1]) if m else int(os.environ.get('LEDGERDEATH_AREA', '200'))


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


def look(name, mark):
    """What s0's log, the server and both games say about the crate now, as one observation."""
    now = dict(
        cases_lines_s0=lines(0, DEATH_LINES, mark[0])[:12],
        cases_lines_s1=lines(1, r'^CASES (?:create|delete|put|lose|gone|take|add|arrive)[^\n]*', mark[1])[:12],
        server=server_view(server_cases(1)),
        carried_s0=carried(0), carried_s1=carried(1),
        records_s0=records_view(0, resins(0)), records_s1=records_view(1, resins(1)),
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


def stage_die():
    mark = (len(log(0)), len(log(1)))
    here = until(lambda: position(0), 15, 1)
    live.require('s0_position_known', here is not None)
    state['fall'] = here
    OBS['fall_place'] = [round(p, 1) for p in here]
    died_at = time.monotonic()
    # deathphoto's fatal fall: placed 80 m up, no Down flag injected; the carried crate is on his back.
    ds(0, 'cmd', 'puppet.ride', 'place', str(here[0]), str(here[1]), str(here[2] + 80), '0')
    live.require('s0_died', until(lambda: vitals(0).get('dead'), 90, 1))
    OBS['seconds_to_death'] = round(time.monotonic() - died_at, 1)
    time.sleep(10)   # the mod's lost-cargo watch and the report's answer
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
    live.run_stages([('crate', stage_crate), ('die', stage_die), ('after', stage_after)])
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
