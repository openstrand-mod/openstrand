#!/usr/bin/env python3
"""The case ledger (mod config `case_ledger`, server `GET/POST /coop/cases`) between two real games: one crate, one copy.

Usage: dskit smoke caseledger TAG [--dry|--plan].

Two group-play copies (group_live.Live, ep3-28h, signed in, own account each; case_ledger on in both, the server's cargo
rule on). The crate is the handover recipe's: the kit's `puppet.cargo create HASH` makes a Resins crate (125983117) 2 m behind
the porter, here standing at 1058,410 facing west (the crate lands about 1060,410). Judged from process state (the kit's
`puppet.cargo list N` and `rec INDEX` lines in each mod log, the carried load read by groupstate.py), the mods' CASES log lines,
the status JSON `group_cases` and the server's own `GET /coop/cases`:
 1 both log `CASES on:`, a hello answer and the feed (`CASES the server lists`); status group_cases.on, fed > 0, sent > 0.
 2 shared: s0 creates the crate on the ground; the server lists exactly one ground case of it; s1's game makes exactly one
   copy within 20 s (`CASES create ... item 125983117` in s1's log, one record near the place in s1's list, none extra in s0's).
 3 near: s0 stands at the crate and s1 beside its copy: nobody reserves a crate by standing at it (the take is the claim; the
   design, docs/design/case-ledger.md "Holding is a lock"): the server's case keeps `lease` empty, no `CASES veto record` line in
   s1's log, the copy's `+0x204` bit 31 stays clear.
 4 take: s1 presses E at once (the recipe's `tap C|wait 1500|tap C|wait 2500|tap E 200|wait 3000`): s1 carries it, s0's copy is
   deleted (`CASES delete record` in s0's log, no record near the place in s0's list) and the server holds the case on a
   porter, holder s1's account.
 5 the end: one record of the crate across both games (s1 carries it, none on the ground in either) and one live case in
   the ledger; both games alive, no fault records, no CASES refusal, failure or `not applied` line.
 6 undo: s1 chooses Offload for the crate in Cargo Management, then ESC and OK: back on s1's back, s0's copy gone again.
 7 menu: the same, confirmed. s0's game makes its copy while s1's menu is still open; after Confirm there is one ground case,
   one record in each game, at the same place (within the mod's 1 m), and s0 made it once.
 8 beside: the menu opened next to that case and closed with nothing chosen sends nothing about it.
Not known before the first run (stage 3 changed 2026-12: the shipped mod reserves nothing on approach, commit 10be37e4): the exact query the server's feed answers for a plain `x`/`z` read (the smoke reads without
`area` and filters by place), and whether s0's reserve shows as `CASES reserve` (a log line is chatty-limited: the lease is
read from the server's case too).
"""
from feature_smoke import entry
entry('caseledger', __doc__, __file__)
import math
import re
import sys
import time
import traceback
import storyplay
from group_live import Live, until

live = Live('caseledger', sys.argv[1], 48011)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log
RESINS = 0x0782598d   # 125983117
SPOT = (1060.0, 410.0)   # where the crate lands from a porter at 1058,410 facing west
AREA = 200   # the map's area (the mod logs MAP area 200 in the first part); the feed needs it
Z = '143.63'
PICKUP = ['tap C', 'wait 1500', 'tap C', 'wait 2500', 'tap E 200', 'wait 3000']


def configure(c, slot):
    c.update(case_ledger=True)


def cases_get(slot, query=''):
    return live.http('GET', '/coop/cases?area=%d&r=3000&x=%g&z=%g%s' % (AREA, SPOT[0], SPOT[1], query), token=live.tokens[slot], header='X-Coop-Token')


def near(c, r=8.0, north='y'):
    """Within r of the spot: a game record's north is y (z up); the server's case is on the wire's axes (y up, north z)."""
    return abs(float(c.get('x', 1e9)) - SPOT[0]) < r and abs(float(c.get(north, 1e9)) - SPOT[1]) < r


def ledger(slot):
    """The server's live cases of the crate's item near the place, as one slot sees them."""
    try:
        feed = cases_get(slot)
    except Exception as error:
        report['feed_error_s%d' % slot] = str(error)[-160:]
        return []
    return [c for c in feed.get('cases', []) if c.get('hash') == RESINS and c.get('where') in ('ground', 'porter', 'vehicle', 'cart') and (near(c, north='z') or c.get('where') != 'ground')]


def listing(slot, secs=15):
    """The Resins records near the place in a game (`puppet.cargo list 0`, the line after this call): [(index, state, (x, y, z))]."""
    mark = len(log(slot)); ds(slot, 'cmd', 'puppet.cargo', 'list', '0')
    line = until(lambda: re.search(r'^CARGO list \d+ records[^\n]*', log(slot)[mark:], re.M), secs, .5)
    out = []
    for m in re.finditer(r'i=(\d+) slot=\w+ h=0x\w+ s=0x(\w+) item=0x(\w+) at=([-\d.e+]+),([-\d.e+]+),([-\d.e+]+)', line.group(0) if line else ''):
        pos = tuple(float(m[k]) for k in (4, 5, 6))
        if int(m[3], 16) == RESINS and near({'x': pos[0], 'y': pos[1]}):
            out.append((int(m[1]), int(m[2], 16), pos))
    return out


def rec(slot, index, secs=10):
    mark = len(log(slot)); ds(slot, 'cmd', 'puppet.cargo', 'rec', str(index))
    line = until(lambda: re.search(r'^CARGO rec %d [^\n]*' % index, log(slot)[mark:], re.M), secs, .5)
    if not line: return {}
    text = line.group(0)
    loc = re.search(r' loc=(\d+)', text); flags = re.search(r'flags=0x([0-9a-f]+)', text)
    return {'loc': int(loc[1]) if loc else None, 'flags204': int(flags[1], 16) if flags else None, 'line': text[:240]}


def carried(slot):
    try: return {int(k): v for k, v in runtime.reader(slot, 'groupstate.py', 'carry').items()}
    except Exception: return {}


def status(slot):
    r = runtime.run(slot)
    return runtime.reader(slot, 'group_play_read.py', 'status', f"{r['created']:x}")['status'].get('group_cases', {})


def place(slot, x, y, heading):
    ds(slot, 'cmd', 'puppet.ride', 'place', '%.2f' % x, '%.2f' % y, Z, '%g' % heading)


def pick_up(slot, at, tries=1):
    """The game's own E on the crate: the porter 0.9 m west of it, facing it."""
    for _ in range(tries):
        place(slot, at[0] - 0.9, at[1], 0); time.sleep(3)
        ds(slot, 'pad', *PICKUP)
        if until(lambda: carried(slot).get(RESINS, 0) > base_carried[slot], 8, 2): return True
    return False


def lines(slot, pattern, start=0):
    return re.findall(pattern, log(slot)[start:], re.M)


def menu_open(slot):
    """Cargo Management from the map, as storyplay.offload opens it."""
    storyplay.stand_up(live.tag, slot)
    storyplay.pad_done(live.tag, slot, ['key TAB 600', 'wait 3500', 'click L', 'wait 3500'], timeout=40)
    return 'menu=Baggage' in storyplay.ui(live.tag, slot)


def menu_offload(slot):
    """Offload chosen for one Resins row; the menu stays open, nothing confirmed."""
    if not menu_open(slot) or not storyplay.focus_to(live.tag, slot, 'Resins'): return False
    storyplay.pad_done(live.tag, slot, ['tap ENTER', 'wait 2000'], timeout=20)
    if not storyplay.focus_to(live.tag, slot, 'Offload', limit=6): return False
    storyplay.pad_done(live.tag, slot, ['tap ENTER', 'wait 500'], timeout=20)
    return True


def lying():
    """The server's ground cases of the item, wherever they lie (the run's server starts empty)."""
    return [c for c in cases_get(1).get('cases', []) if c.get('hash') == RESINS and c.get('where') == 'ground']


def around(slot, cases, r=8.0):
    """A game's ground records of the crate's item near where the server says the cases lie."""
    mark = len(log(slot)); ds(slot, 'cmd', 'puppet.cargo', 'list', '0')
    line = until(lambda: re.search(r'^CARGO list \d+ records[^\n]*', log(slot)[mark:], re.M), 15, .5)
    out = []
    for m in re.finditer(r'i=(\d+) slot=\w+ h=0x\w+ s=0x(\w+) item=0x(\w+) at=([-\d.e+]+),([-\d.e+]+),([-\d.e+]+)', line.group(0) if line else ''):
        pos = tuple(float(m[k]) for k in (4, 5, 6))
        if int(m[3], 16) == RESINS and int(m[2], 16) >> 8 & 0xff == 1 and any(math.hypot(pos[0] - c['x'], pos[1] - c['z']) < r for c in cases):
            out.append((int(m[1]), int(m[2], 16), pos))
    return out


base_carried = {0: 0, 1: 0}
try:
    live.setup(configure, ('--policy-set', 'cargo=on'))
    # 1. both games on the ledger
    check('ledger_on', bool(until(lambda: all('CASES on:' in log(s) for s in (0, 1)), 90)))
    check('hello_answered', bool(until(lambda: all('CASES hello answered: status 200' in log(s) for s in (0, 1)), 60)))
    check('feed_read', bool(until(lambda: all('CASES the server lists' in log(s) for s in (0, 1)), 60)))
    st = [status(s) for s in (0, 1)]; report['status_start'] = st
    check('status_on_and_fed', all(x.get('on') and x.get('sent', 0) > 0 and x.get('fed', 0) > 0 for x in st))
    check('both_see_each_other', bool(until(lambda: all(re.search(r'OTHERS near 1 connected 1 bodies made 1 shown 1', log(s)) for s in (0, 1)), 60)))
    base_carried = {s: carried(s).get(RESINS, 0) for s in (0, 1)}; report['carried_resins_at_start'] = base_carried
    marks = [len(log(s)) for s in (0, 1)]
    # 2. the crate: s0 makes it on the ground, s1's game makes one copy
    place(1, 1050.0, 410.0, 0); place(0, 1058.0, 410.0, 180); time.sleep(12)
    ds(0, 'cmd', 'puppet.cargo', 'create', str(RESINS))
    live.require('crate_made_s0', until(lambda: 'CARGO create id=' in log(0)[marks[0]:], 20))
    on_server = until(lambda: len([c for c in ledger(0) if c['where'] == 'ground']) >= 1 and ledger(0), 30, 2) or []
    report['ledger_after_create'] = on_server
    live.require('server_has_one_ground_case', len(on_server) == 1 and on_server[0]['where'] == 'ground')
    case_id = on_server[0]['id']; report['case_id'] = case_id
    check('s0_made_it', bool(until(lambda: re.search(r'^CASES make \S+ -> status 200', log(0)[marks[0]:], re.M), 20, 1)))
    made = until(lambda: re.search(r'^CASES create \S+ item %d at ' % RESINS, log(1)[marks[1]:], re.M), 20, 1)
    live.require('s1_made_copy', made)
    time.sleep(5)
    mine = listing(1); report['s1_records_near'] = mine
    check('s1_exactly_one_copy', len(mine) == 1)
    check('s1_creates_once', len(lines(1, r'^CASES create \S+ item %d at ' % RESINS, marks[1])) == 1)
    s0_near = listing(0); report['s0_records_near'] = s0_near
    check('s0_has_one_record', len(s0_near) == 1)
    live.require('copy_found', mine and s0_near)
    spot1, spot0 = mine[0][2], s0_near[0][2]
    # 3. near: s0 stands at the crate, s1 beside its copy: no lease, no veto (the shipped mod reserves nothing on approach)
    place(0, spot0[0] + 0.9, spot0[1], 180)
    time.sleep(12)   # several ledger ticks and a lease renew period: a lease would show by now
    report['ledger_standing'] = ledger(1)
    check('no_lease_by_standing', not any(c.get('lease') for c in ledger(1)) and not any(c.get('lease') for c in ledger(0)))
    place(1, spot1[0] - 0.9, spot1[1], 0); time.sleep(4)
    after = rec(1, mine[0][0]); report['s1_record_standing'] = after
    check('no_veto_bit31', not ((after.get('flags204') or 0) & 0x80000000))
    check('no_veto_line_s1', not re.search(r'^CASES veto record \d+ [^\n]*on', log(1)[marks[1]:], re.M))
    # 4. take: s1 presses E with s0 still standing at the crate
    mark0 = len(log(0)); mark1 = len(log(1))
    got = pick_up(1, spot1, tries=3)
    live.require('s1_carries_it', got)
    check('s1_take_line', bool(until(lambda: re.search(r'^CASES (take|add) ', log(1)[mark1:], re.M), 20, 1)))
    check('s0_copy_deleted_line', bool(until(lambda: 'CASES delete record' in log(0)[mark0:], 30, 1)))
    check('s0_no_record_left', bool(until(lambda: not listing(0), 30, 3)))
    held = until(lambda: [c for c in ledger(1) if c['where'] == 'porter'], 20, 2) or []
    report['ledger_after_take'] = held
    account1 = status(1).get('account', ''); report['account_s1'] = account1
    check('server_porter_is_s1', len(held) == 1 and held[0]['id'] == case_id and bool(account1) and held[0].get('holder') == account1)
    # 5. no duplicates, no faults
    time.sleep(6)
    final = [c for c in ledger(1) if c['where'] in ('ground', 'porter')]; report['ledger_final'] = final
    check('ledger_one_live_case', len(final) == 1 and final[0]['id'] == case_id)
    check('s1_carries_one_more', carried(1).get(RESINS, 0) == base_carried[1] + 1)
    check('s0_carries_none_more', carried(0).get(RESINS, 0) == base_carried[0])
    check('no_ground_record_s0', not listing(0)); check('no_ground_record_s1', not [m for m in listing(1) if m[1] >> 8 & 0xff == 1])
    # 6. chosen and then undone (ESC, OK): back on his back, and gone from s0's ground
    place(1, 1050.0, 410.0, 180); time.sleep(6); n1 = carried(1).get(RESINS, 0)
    mark0, mark1 = len(log(0)), len(log(1)); chosen = menu_offload(1); time.sleep(8)
    undo = {'chosen': chosen, 'ui': [storyplay.ui(live.tag, 1)[:200]]}
    storyplay.pad_done(live.tag, 1, ['tap ESC 150', 'wait 2500'], timeout=30); undo['ui'].append(storyplay.ui(live.tag, 1)[:300])
    for key in ('LEFT', 'UP'):   # 'Changes will be undone': the cursor starts on Cancel
        if storyplay.focus_to(live.tag, 1, 'text="OK', key=key, limit=2): break
    undo['ui'].append(storyplay.ui(live.tag, 1)[:300])
    storyplay.pad_done(live.tag, 1, ['tap ENTER', 'wait 3000'], timeout=30); undo['closed'] = storyplay.to_gameplay(live.tag, 1)
    time.sleep(12); after = lying()
    undo.update(carried=carried(1).get(RESINS, 0), ledger=after, s0=around(0, after), s1=around(1, after), lines_s1=lines(1, r'^CASES [^\n]*', mark1)[-10:], lines_s0=lines(0, r'^CASES [^\n]*', mark0)[-10:])
    report['menu_undo'] = undo
    check('menu_undo_back', chosen and undo['carried'] == n1 and not after and 'CASES delete record' in log(0)[mark0:])
    # 7. the cargo menu: s1 sets one Resins down in it; s0's game shows it while s1's menu is still open
    mark0, mark1, n1 = len(log(0)), len(log(1)), carried(1).get(RESINS, 0)
    menu = {'opened': menu_offload(1)}
    menu['record_staged'] = lines(1, r'^CASES (?:put|make) [^\n]*', mark1)[-3:]
    shown = until(lambda: re.search(r'^CASES create \S+ item %d at ' % RESINS, log(0)[mark0:], re.M), 15, 1)
    menu['ui_then'] = storyplay.ui(live.tag, 1)[:200]
    check('menu_offload_chosen', menu['opened'])
    check('menu_drop_shown_while_open', bool(shown) and 'menu=Baggage' in menu['ui_then'])
    storyplay.focus_to(live.tag, 1, 'Confirm', limit=40)
    storyplay.pad_done(live.tag, 1, ['tap ENTER', 'wait 5000'], timeout=30); menu['closed'] = storyplay.to_gameplay(live.tag, 1)
    time.sleep(10)
    down = lying(); lie1, lie0 = around(1, down), around(0, down)
    menu.update(ledger=down, s1=lie1, s0=lie0, lines_s1=lines(1, r'^CASES [^\n]*', mark1)[-10:], lines_s0=lines(0, r'^CASES [^\n]*', mark0)[-10:], carried=carried(1).get(RESINS, 0))
    report['menu_drop'] = menu
    check('menu_drop_one_case', len(down) == 1 and menu['carried'] == n1 - 1)
    check('menu_drop_one_record_each', len(lie1) == 1 and len(lie0) == 1)
    check('menu_drop_same_place', bool(lie1 and lie0) and math.dist(lie1[0][2], lie0[0][2]) <= 1.0)   # a copy follows the ledger's place only beyond Config::moveRange (1 m)
    check('menu_drop_created_once', len(lines(0, r'^CASES create \S+ item %d at ' % RESINS, mark0)) == 1)
    # 8. the menu opened beside the loose case and closed with nothing chosen: nothing is said about it
    mark1 = len(log(1)); version = [(c['id'], c.get('rev')) for c in down]
    opened = menu_open(1); time.sleep(6); storyplay.to_gameplay(live.tag, 1); time.sleep(6)
    said = lines(1, r'^CASES (?:put|make|take|add) [^\n]*', mark1); report['menu_beside'] = dict(opened=opened, said=said[:6], before=version)
    check('menu_beside_says_nothing', opened and not said)
    for s in (0, 1):
        bad = lines(s, r'^CASES [^\n]*(?:status [45]\d\d|not applied|no record of|unavailable|could not be read)[^\n]*', marks[s])
        report['refusals_s%d' % s] = bad[:6]
    check('no_cases_refusals', not any(report['refusals_s%d' % s] for s in (0, 1)))
    report['status_end'] = [status(s) for s in (0, 1)]
    check('alive', live.alive())
    launches = runtime.started or [(s, runtime.active[s]) for s in live.slots]
    check('no_crash_records', all(runtime.no_faults(s, launches) for s in live.slots))
    report['lines_s0'] = lines(0, r'^CASES [^\n]*', marks[0])[-14:]
    report['lines_s1'] = lines(1, r'^CASES [^\n]*', marks[1])[-14:]
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
