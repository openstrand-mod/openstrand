#!/usr/bin/env python3
"""Story units in the case ledger between two real games: the four cases of main order 10, one holder, one set down, taken, split hand-in.

Authored game-free; the live run is pending. Usage: dskit smoke storyledger TAG [--dry|--plan]. Always cold (it completes order 10 in
both games, so it never leaves a warm session as it found it: no --warm).

Two group-play copies (group_live.Live) on the Episode 1 save `ep1 --only autosave1`, where main order 10 is under way and both
porters stand at its terminal carrying its four cases (units 0..3). Mod config (both copies): `case_ledger` (the ledger),
`group_orders` and `share_story_cases` (the mod hands the ledger the orders under way: `caseMissions` is filled only with
case_ledger on and the story sharing on, mod/mod_runtime_replay.cpp); the server's rule `cargo=on`. The units are the ledger's cases
`u10.0`..`u10.3` (docs/design/case-ledger.md "Story units in the ledger"). Judged from process state: missions.py's order rows (state,
result mask), unit rows (state 2 = delivered) and cargo records (`live` 2 on the porter, 1 in the world) in BOTH games, the server's own
`GET /coop/cases` (the case's `where`, `holder`) and the UI state line; the CASES log lines are extra evidence only.

Stages (each depends on the one before: a failed essential check stops the run cleanly, the report says where):
 on        both log `CASES on:` and a hello answer; both carry the four units at the start (read before the ledger acts; if it already
           answered, that check is skipped, not failed).
 one_holder within 40 s exactly one game carries all four units and the other carries none (no record of any unit); the server lists
           u10.0..u10.3 on a porter, holder that game's account. report.holder_slot says which slot.
 down      the holder sets one unit down with the game's own controls (the kit's recipe, orderput_smoke: hold the grip `key LMB+RMB
           5000`, 3 s later the lab verb `puppet.cargo hand 7` puts the top case of his back into the right hand, which drops when the
           grip ends; there is no cargo-menu recipe in the kit). The unit that goes down is the top of his back: normally unit 0, read
           from the game (report.down_unit), never assumed. The other game shows it lying within 20 s (a record of mission 10 and that
           unit in the world) and the server says ground. The holder then stands 20 m away (his lease on the crate runs out).
 take      the other porter picks it up (placed 0.9 m from it facing it, `tap C` twice and `tap E`, then a step): he carries it, the
           holder has no record of it, the server says porter, holder his account.
 deliver   the holder hands in his three units as a partial delivery at the terminal: his rows for them turn delivered, the server says
           delivered for them; in the other game those rows stay open and an arrived copy of each lies within the destination's tolerance
           (8 m of the terminal; he waits 4.5 m off it), log `CASES arrive` (counted, not required).
 complete  the other hands in his unit and the three arrived copies with Complete Order: result mask 4, order 20 under way. Then the
           first holder: the unit was delivered by the other, so an arrived copy of it lies at his destination; he completes the same way.
 clean     both alive, no crash/fault record, no CASES refusal or `not applied` line.

Not known before the first run: the map area of the Episode 1 save (read from the log's `MAP area N`; the feed refuses a read without
it), where the porters can stand 20 m from the terminal (STORYLEDGER_AWAY="X,Y", default 20 m west of the waiting spot), whether the
two porters 4.5 m apart on the plaza push each other, and the arrived copies' exact height (judged by distance in the plane and 8 m).
"""
from feature_smoke import entry
entry('storyledger', __doc__, __file__, lambda: dict(
    stages=['on', 'one_holder', 'down', 'take', 'deliver', 'complete', 'clean'], baseline='ep1 --only autosave1', policy_set='cargo=on',
    unverified='the put-down unit (top of the back), the away spot, the map area and the arrived copies are first read in the live run'))
import os
import re
import subprocess
import sys
import time
import traceback
import storydrive
from group_live import Live, PY, in_world, shown_pattern, until

MISSION, NEXT = 10, 20
UNITS = (0, 1, 2, 3)
DELIVERED = 2
GOAL = (-128.13, -330.06, 131.2)   # the order's destination (the terminal stance)
GOAL_TOL = 8.0
STANCE = ('-128.13', '-330.06', '131.2', '266')
WAIT_AT = ('-128.1', '-325.5', '131.2', '0')   # 4.5 m off the stance: where a porter waits while the other uses the terminal
SECOND_AT = ('-123.1', '-325.5', '131.2', '0')   # the other porter's place while the first sets a case down (5 m from it)
AWAY_DEFAULT = (-148.1, -325.5)
WAKE = ['tap C', 'wait 1500', 'tap C', 'wait 2000']
OPEN_MORE = ['tap ENTER', 'wait 1800', 'tap ENTER']
CONFIRM = ['key ENTER 1500', 'wait 3500'] * 3
PICKUP = ['tap C', 'wait 1500', 'tap C', 'wait 2500', 'tap E 200', 'wait 3000']
GRIP = ['wait 1300', 'key LMB+RMB 5000', 'wait 500']
RESULTS = ['key LMB 300', 'wait 1500', 'key ENTER 1500', 'wait 1500']
RESULT_FLAG = re.compile(r'flags=\S*\bResult\b')
PICK_SIDES = ((-0.9, 0.0, '0'), (0.9, 0.0, '180'), (0.0, -0.9, '90'), (0.0, 0.9, '270'))   # (dx, dy, heading): each faces the case
UNIT_ROW = re.compile(r'^ unit key (?P<key>[0-9a-f]+) \(mission (?P<mission>[0-9a-f]+) unit (?P<unit>\d+)\) state (?P<state>\d+)', re.M)
CARGO_ROW = re.compile(r'^ cargo (?P<index>\d+) mission (?P<mission>[0-9a-f]+) flags204 (?P<flags>[0-9a-f]+) point (?P<point>-?\d+) '
                       r'live (?P<live>\d+) kind (?P<kind>\d+) unit (?P<unit>\d+) at (?P<x>[-\w.]+),(?P<y>[-\w.]+),(?P<z>[-\w.]+)', re.M)
REFUSAL = re.compile(r'^CASES [^\n]*(?:status [45]\d\d|not applied|refused|no record of|unavailable|could not be read)[^\n]*', re.M)
PLACE_WAIT = 1.5
FOLLOW = os.environ.get('STORYLEDGER_FOLLOW') == '1'
COMPLETE_SKIP_S = 600
SKIP_S, STUCK_S, CALM_S = 300.0, 90.0, 5.0
ENV = os.environ


def number(text):
    try:
        return float(text)
    except ValueError:
        return float('nan')


def parse_snapshot(text):
    """One game's missions.py text: ok, orders {id: [rows]}, units {mission: {unit: state}}, cargo {mission: [records]} (ids decimal)."""
    text = (text or '').replace('\r', '')
    orders, units, cargo = {}, {}, {}
    for row in storydrive.parse_orders(text):
        orders.setdefault(row['id_dec'], []).append(row)
    for m in UNIT_ROW.finditer(text):
        units.setdefault(int(m['mission'], 16), {})[int(m['unit'])] = int(m['state'])
    for m in CARGO_ROW.finditer(text):
        cargo.setdefault(int(m['mission'], 16), []).append(dict(unit=int(m['unit']), live=int(m['live']), kind=int(m['kind']),
                                                                at=(number(m['x']), number(m['y']), number(m['z']))))
    return dict(ok=all(p in text for p in ('mission system', 'cargo manager', 'unit table')), orders=orders, units=units, cargo=cargo)


def rows(snap):
    return dict(snap['units'].get(MISSION, {}))


def delivered(snap):
    return sorted(u for u, s in rows(snap).items() if s == DELIVERED)


def open_rows(snap):
    return sorted(u for u, s in rows(snap).items() if s != DELIVERED)


def stored(snap, r):
    """A handed-in case keeps a record of its row's state 2 in the terminal's storage at 0,0,0: no case."""
    return r['unit'] in delivered(snap) and tuple(r['at']) == (0.0, 0.0, 0.0)


def carried(snap):
    return sorted({r['unit'] for r in snap['cargo'].get(MISSION, []) if r['live'] == 2 and not stored(snap, r)})


def cases(snap):
    """Every unit with a case on the porter or in the world."""
    return sorted({r['unit'] for r in snap['cargo'].get(MISSION, []) if not stored(snap, r)})


def near_goal(at):
    return all(c == c for c in at) and (at[0] - GOAL[0]) ** 2 + (at[1] - GOAL[1]) ** 2 <= GOAL_TOL ** 2


def at_destination(snap):
    """Units whose case lies in the world within GOAL_TOL of the destination (a friend's hand-in's arrived copies)."""
    return sorted({r['unit'] for r in snap['cargo'].get(MISSION, []) if r['live'] == 1 and near_goal(r['at']) and not stored(snap, r)})


def lying(snap, unit):
    return [r for r in snap['cargo'].get(MISSION, []) if r['unit'] == unit and r['live'] == 1 and not stored(snap, r) and tuple(r['at']) != (0.0, 0.0, 0.0)]


def order_view(snap, oid):
    rs = snap['orders'].get(oid, [])
    return dict(known=bool(rs), progress=any(r['state'] == 'Progress' for r in rs), result4=any(r['mask'] == 4 for r in rs), under_way=any(r['under_way'] for r in rs))


def still_progress(snap):
    a, b = order_view(snap, MISSION), order_view(snap, NEXT)
    return a['known'] and a['progress'] and not a['result4'] and not b['under_way']


def completed(snap):
    return snap['ok'] and order_view(snap, MISSION)['result4'] and order_view(snap, NEXT)['under_way']


def layer_count(line):
    m = re.search(r'\blayers=(\d+)/(\d+)', line or '')
    return int(m[2]) if m else None


def summary(snap):
    return dict(readable=snap['ok'], rows=rows(snap), carried=carried(snap), cases=cases(snap), at_destination=at_destination(snap),
                progress=still_progress(snap), completed=completed(snap))


def decide_pre_partial(snap, mine):
    """Before the partial's confirm: he carries exactly MINE, no row delivered, something stays open, the order Progress."""
    if not snap['ok']:
        return False, 'missions.py did not print all of its parts'
    if carried(snap) != sorted(mine):
        return False, 'carries %s, expected exactly %s' % (carried(snap), sorted(mine))
    if delivered(snap):
        return False, 'rows %s already delivered' % delivered(snap)
    if not set(open_rows(snap)) - set(mine) - set(at_destination(snap)):
        return False, 'nothing would stay open: this is not a partial'
    if not still_progress(snap):
        return False, 'order %d is not plainly under way' % MISSION
    return True, 'carries %s, open %s' % (carried(snap), open_rows(snap))


def decide_pre_complete(snap, mine):
    """Before Complete Order's confirm: he carries exactly MINE and every open row is carried or lies at his destination."""
    if not snap['ok']:
        return False, 'missions.py did not print all of its parts'
    if carried(snap) != sorted(mine):
        return False, 'carries %s, expected exactly %s' % (carried(snap), sorted(mine))
    left = open_rows(snap)
    if not left:
        return False, 'no row open'
    missing = sorted(set(left) - set(carried(snap)) - set(at_destination(snap)))
    if missing:
        return False, 'open rows %s: %s neither carried nor at the destination (%s)' % (left, missing, at_destination(snap))
    if not still_progress(snap):
        return False, 'order %d is not plainly under way' % MISSION
    return True, 'open %s carried %s at the destination %s' % (left, carried(snap), at_destination(snap))


def away_spot(env=ENV):
    text = env.get('STORYLEDGER_AWAY', '')
    if not text:
        return AWAY_DEFAULT
    m = re.fullmatch(r'\s*(-?\d+(?:\.\d+)?)\s*,\s*(-?\d+(?:\.\d+)?)\s*', text)
    if not m:
        raise SystemExit('storyledger: STORYLEDGER_AWAY is "X,Y" (game axes, north is y)')
    return float(m[1]), float(m[2])


live = Live('storyledger', sys.argv[1], 48050)
if live.warm:
    raise SystemExit('storyledger: run it cold: it completes order 10 in both games, so it never leaves a warm session as it found it')
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log
AWAY = away_spot()
V = report.setdefault('values', {})
slots = {}   # 'holder' / 'other': the slot numbers, known after stage one_holder
state = {}   # down_unit and the account of each slot


def configure(c, slot):
    # No cutscene following: the order's end starts a story cutscene, and the first holder would be taken into it (seven
    # minutes) instead of standing at his terminal for the last stage.
    c.update(case_ledger=True, group_orders=True, share_story_cases=True, cutscene_follow=False)
    # STORYLEDGER_FACTS=0: the group's story facts are read but not set here (a control run for the last stage: a fact of the
    # next order's cutscenes, set in a game that still has the order to finish, makes its story skip them).
    if os.environ.get('STORYLEDGER_FACTS') == '0': c['story_facts_apply'] = False
    # STORYLEDGER_FOLLOW=1: the players' default. The first holder still has the order open, so the cutscenes behind the other's
    # hand-in must not start in his game (they left him without controls, live 2026-12-20); he gets them at his own hand-in.
    if FOLLOW: c['cutscene_follow'] = True


# -- readers ------------------------------------------------------------------------------------------------------------
def read(slot):
    win = subprocess.run(['wslpath', '-w', str(live.tools / 'missions.py')], capture_output=True, text=True).stdout.strip()
    done = subprocess.run(PY + [win, str(runtime.run(slot)['pid']), 'all', 'units=%x,%x' % (MISSION, NEXT)], capture_output=True, text=True,
                          errors='replace', timeout=90, cwd='/mnt/c')
    return parse_snapshot(done.stdout)


def wait(pred, secs, step=3.0):
    """pred() polled until it is truthy; returns its last value."""
    end = time.monotonic() + secs
    while True:
        value = pred()
        if value or time.monotonic() >= end:
            return value
        time.sleep(step)


_AREA = []


def area():
    """The area the order's cases are in, read once at the start: completing order 10 loads the porter into another
    area (MAP area 100 after the screens), but the cases stay where they were made."""
    if not _AREA:
        m = re.search(r'^MAP area (\d+)', log(0), re.M)
        _AREA.append(int(m[1]) if m else int(ENV.get('STORYLEDGER_AREA', '0')))
    return _AREA[0]


def feed(slot):
    """The server's cases (the caller's view: every porter case of his and the ones near the terminal; the wire's north is z)."""
    a = area()
    try:
        data = live.http('GET', '/coop/cases?area=%d&r=3000&x=%g&z=%g' % (a, GOAL[0], GOAL[1]), token=live.tokens[slot], header='X-Coop-Token')
    except Exception as error:
        report['feed_error_s%d' % slot] = str(error)[-200:]
        return {}
    return {c['id']: c for c in data.get('cases', []) if str(c.get('id', '')).startswith('u%d.' % MISSION)}


def status(slot):
    r = runtime.run(slot)
    return runtime.reader(slot, 'group_play_read.py', 'status', f"{r['created']:x}")['status'].get('group_cases', {})


def server_says(slot, units, where, holder=None, secs=30):
    """Every unit of UNITS is `where` on the server (holder = that account), as slot's feed lists it."""
    def look():
        got = feed(slot)
        return all(('u%d.%d' % (MISSION, u)) in got and got['u%d.%d' % (MISSION, u)].get('where') == where
                   and (holder is None or got['u%d.%d' % (MISSION, u)].get('holder') == holder) for u in units) and got
    return wait(look, secs, 2.0) or feed(slot)


def lines(slot, pattern, mark=0):
    return re.findall(pattern, log(slot)[mark:], re.M)


def settle(slot, tries=6):
    for _ in range(tries):
        s = live.ui(slot)
        if not s or s.startswith('UI state: unknown') or in_world(s):
            break
        if ('Cutscene' in s and 'TerminalOperation' not in s) or 'Loading' in s or s.startswith(('UI state: cutscene', 'UI state: loading')):
            time.sleep(2)
        else:
            live.pad_done(slot, ['tap ESC', 'wait 1200'], timeout=15)
    time.sleep(1.5)


def place(slot, x, y, z, heading):
    ds(slot, 'cmd', 'puppet.ride', 'place', '%.2f' % float(x), '%.2f' % float(y), '%.2f' % float(z), '%g' % float(heading))


def dismiss_boxes(slot):
    seen, boxes = [], 0
    for i in range(14):
        n = layer_count(live.ui(slot)); seen.append(n)
        if n == 1:
            live.pad_done(slot, ['tap ENTER', 'wait 600']); boxes += 1
            continue
        if boxes or i >= 4:
            break
        time.sleep(1.5)
    return dict(layers=seen, boxes=boxes)


def drive_to_calm(slot, esc_terminal=False, limit=None):
    """What follows a confirm (Results screens, cutscenes, dialogues, loads) skipped as storydrive does, until calm gameplay for CALM_S s."""
    t0 = time.monotonic(); calm_since = last = same_since = None; tries = {}; kinds = []
    limit = limit or SKIP_S
    while time.monotonic() - t0 < limit:
        line = live.ui(slot); now = time.monotonic()
        kind, info = storydrive.classify(line)
        if RESULT_FLAG.search(line or ''):
            kind = 'results'
        if not kinds or kinds[-1] != kind:
            kinds.append(kind)
        if kind in storydrive.CALM:
            calm_since = calm_since or now
            if now - calm_since >= CALM_S:
                return dict(ok=True, seconds=round(now - t0, 1), kinds=kinds[-12:])
            time.sleep(1.0); continue
        calm_since = None
        if (kind, line) != last:
            last, same_since = (kind, line), now
        if now - same_since > STUCK_S:
            return dict(ok=False, why='%s: the same UI state for %d s' % (kind, STUCK_S), ui=line, kinds=kinds[-12:])
        if kind == 'results':
            todo = list(RESULTS)
        elif esc_terminal and kind == 'unrecognised' and 'TerminalOperation' in (line or '') and now - same_since > 8:
            todo = ['tap ESC', 'wait 1200']
        else:
            todo = storydrive.action_for(kind, info, tries.get(kind, 0)) if kind not in storydrive.PASSIVE else []
        if todo:
            tries[kind] = tries.get(kind, 0) + 1
            live.pad_done(slot, todo)
        time.sleep(1.0)
    return dict(ok=False, why='no calm gameplay in %d s' % limit, ui=live.ui(slot), kinds=kinds[-12:])


def hand_in(slot, mode, mine, key):
    """The terminal recipe of the retired storycases smoke (proven 2026-11-30): F held, ENTER twice, tutorial boxes, (partial: the command popup and Partial
    Delivery), then the state is judged from the processes and only then confirmed. Never confirmed when it would not be what the stage means."""
    v = V.setdefault(key, {})
    opened = None
    for attempt in range(3):   # the other porter's body on the stance keeps F from opening it: he waits off it
        settle(slot)
        live.pad_done(slot, WAKE, timeout=30)
        for other in (s for s in live.slots if s != slot):
            place(other, *WAIT_AT[:3], WAIT_AT[3])
        place(slot, *STANCE); time.sleep(PLACE_WAIT)
        live.pad_done(slot, ['key F 2000', 'wait 800'])
        opened = live.wait_ui(slot, lambda s: 'TerminalOperation' in s, 10)
        v.setdefault('terminal_ui', []).append((opened or live.ui(slot))[:200])
        if opened:
            break
    live.require('terminal_open_' + key, opened)
    live.pad_done(slot, OPEN_MORE)
    v['boxes'] = dismiss_boxes(slot)
    if mode == 'partial':
        popup = False
        for attempt in range(3):
            live.pad_done(slot, ['tap ENTER', 'wait 600'])
            popup = live.wait_ui(slot, lambda s: layer_count(s) == 5, 8)
            if popup:
                break
            v['boxes_late_%d' % attempt] = dismiss_boxes(slot)
        live.require('command_popup_' + key, popup)
        live.pad_done(slot, ['tap ENTER', 'wait 600'])
        live.require('partial_chosen_' + key, live.wait_ui(slot, lambda s: layer_count(s) == 0, 8))
    judge = (lambda s: decide_pre_partial(s, mine)) if mode == 'partial' else (lambda s: decide_pre_complete(s, mine))
    snap = read(slot)
    ok, why = judge(snap)
    v['before_confirm'] = dict(summary(snap), judged=why)
    live.require('ready_to_confirm_' + key, ok)
    live.pad_done(slot, CONFIRM, timeout=90)
    for attempt in range(2 if mode == 'complete' else 0):   # a late tutorial box can swallow the confirm (never repeated for a partial)
        ui = live.ui(slot)
        if 'TerminalOperation' not in ui or 'Result' in ui or layer_count(ui) != 1:
            break
        v['boxes_confirm_%d' % attempt] = dismiss_boxes(slot)
        if not judge(read(slot))[0]:
            break
        live.pad_done(slot, CONFIRM, timeout=90)
    # Completing order 10 starts the next story chain: cutscenes, a load, more cutscenes (calm at 300 s).
    skipped = drive_to_calm(slot, esc_terminal=mode == 'partial', limit=None if mode == 'partial' else COMPLETE_SKIP_S)
    v['screens'] = skipped
    live.require('screens_cleared_' + key, skipped['ok'])


def finished(slot, key):
    last = {}

    def look():
        last['snap'] = read(slot)
        return completed(last['snap'])
    done = wait(look, 60)
    V.setdefault(key, {})['after'] = summary(last['snap'])
    live.require('order_completed_' + key, done)


# -- the stages ---------------------------------------------------------------------------------------------------------
def stage_on():
    v = V.setdefault('on', {})
    live.require('both_see_each_other', all(re.search(shown_pattern(2), log(s)) for s in live.slots))
    early = all('CASES hello answered' in log(s) for s in live.slots)
    snaps = {s: read(s) for s in live.slots}
    v['start'] = {'s%d' % s: summary(snaps[s]) for s in live.slots}
    if early:
        live.skip('start_both_carry_four', 'the ledger had already answered when the start was read')
    else:
        check('start_both_carry_four', all(carried(snaps[s]) == list(UNITS) and not delivered(snaps[s]) and still_progress(snaps[s]) for s in live.slots))
    live.require('ledger_on', wait(lambda: all('CASES on:' in log(s) for s in live.slots), 90))
    live.require('hello_answered', wait(lambda: all(re.search(r'CASES hello answered: status 200', log(s)) for s in live.slots), 60))
    check('feed_read', wait(lambda: all('CASES the server lists' in log(s) for s in live.slots), 60))
    v['area'] = area()   # Episode 1 logs no MAP area: the mod's area is 0 there
    check('orders_under_way_line', all(re.search(r'CASES orders under way:[^\n]*\b%d\(' % MISSION, log(s)) for s in live.slots))


def stage_one_holder():
    v = V.setdefault('one_holder', {})
    seen = {}

    def look():
        snaps = {s: read(s) for s in live.slots}; seen.update(snaps)
        full = [s for s in live.slots if carried(snaps[s]) == list(UNITS)]
        none = [s for s in live.slots if not cases(snaps[s])]
        return (full[0], none[0]) if len(full) == 1 and len(none) == 1 and full[0] != none[0] else None
    roles = wait(look, 40, 3.0)
    v['final'] = {'s%d' % s: summary(seen[s]) for s in seen}
    live.require('one_holder_in_40s', roles)
    slots['holder'], slots['other'] = roles
    report['holder_slot'] = roles[0]
    state['account'] = {s: status(s).get('account', '') for s in live.slots}
    report['accounts'] = {'s%d' % s: a for s, a in state['account'].items()}
    check('both_accounts_known', all(state['account'].values()) and state['account'][0] != state['account'][1])
    got = server_says(roles[0], UNITS, 'porter', state['account'][roles[0]], 30)
    v['server'] = {k: dict(where=c.get('where'), holder=c.get('holder')) for k, c in sorted(got.items())}
    check('server_lists_four_units', sorted(got) == ['u%d.%d' % (MISSION, u) for u in UNITS])
    check('server_porter_holder_is_holder', all(c.get('where') == 'porter' and c.get('holder') == state['account'][roles[0]] for c in got.values()) and len(got) == 4)
    v['other_delete_lines'] = lines(roles[1], r'^CASES delete[^\n]*')[:6]   # evidence only


def stage_down():
    h, o = slots['holder'], slots['other']
    v = V.setdefault('down', {})
    for s in live.slots:
        settle(s)
    live.pad_done(o, WAKE, timeout=30)
    place(o, *SECOND_AT[:3], SECOND_AT[3])
    live.pad_done(h, WAKE, timeout=30)
    place(h, *WAIT_AT[:3], WAIT_AT[3]); time.sleep(4)
    before = read(h); base = carried(before)
    put = None
    for attempt in range(3):
        mark = len(log(h))
        ds(h, 'pad', *GRIP); time.sleep(3.2)   # the grip is held 5 s; the verb puts the top case of his back in his right hand within it
        ds(h, 'cmd', 'puppet.cargo', 'hand', '7'); time.sleep(9)
        snap = read(h)
        gone = sorted(set(base) - set(carried(snap)))
        v['attempt_%d' % attempt] = dict(carried=carried(snap), gone=gone, lines=lines(h, r'^(?:CARGO|CASES|CARRY)[^\n]*', mark)[-8:])
        if len(gone) == 1 and lying(snap, gone[0]):
            put = gone[0]; break
    live.require('holder_set_one_down', put is not None)
    state['unit'] = put; report['down_unit'] = put
    report['down_unit'] = put   # observation: the game chooses which unit goes down (live sl2-sl5: unit 3, never 0)
    at = lying(snap, put)[0]['at']; state['at'] = at; v['at'] = at
    seen = {}

    def other_sees():
        seen['snap'] = read(o)
        return lying(seen['snap'], put)
    live.require('other_shows_it_lying_in_20s', wait(other_sees, 20, 3.0))
    v['other'] = summary(seen['snap'])
    check('other_carries_still_none', not carried(seen['snap']))
    check('one_record_in_other', len(lying(seen['snap'], put)) == 1 and len([r for r in seen['snap']['cargo'].get(MISSION, []) if r['unit'] == put]) == 1)
    got = server_says(o, [put], 'ground', None, 20)
    v['server'] = {k: dict(where=c.get('where'), holder=c.get('holder')) for k, c in sorted(got.items())}
    check('server_says_ground', got.get('u%d.%d' % (MISSION, put), {}).get('where') == 'ground')
    check('holder_records_three', carried(read(h)) == sorted(set(UNITS) - {put}))
    # He steps away: standing at a case he leases it, and the other's E would be vetoed (caseledger_smoke).
    place(h, AWAY[0], AWAY[1], WAIT_AT[2], 0)
    check('lease_gone', wait(lambda: not any(c.get('lease') for c in feed(o).values()), 40, 2.0))


def stage_take():
    h, o = slots['holder'], slots['other']
    unit, v = state['unit'], V.setdefault('take', {})
    mark_o, mark_h = len(log(o)), len(log(h))
    got = False
    for attempt in range(6):
        snap = read(o)
        spots = lying(snap, unit)
        if not spots:
            break
        x, y, z = spots[0]['at']
        dx, dy, heading = PICK_SIDES[attempt % len(PICK_SIDES)]
        place(o, x + dx, y + dy, z, heading); time.sleep(4)
        live.pad_done(o, PICKUP, timeout=30)
        live.pad_done(o, ['key S 1800', 'wait 500'], timeout=15)   # a pick-up is reported once the porter walks on
        v.setdefault('tried', []).append([dx, dy, heading])
        if wait(lambda: unit in carried(read(o)), 10, 3.0):
            got = True; break
    live.require('other_carries_it', got)
    snap_o, snap_h = read(o), read(h)
    v['other'], v['holder'] = summary(snap_o), summary(snap_h)
    check('holder_has_no_record', unit not in cases(snap_h) and carried(snap_h) == sorted(set(UNITS) - {unit}))
    check('other_has_one_record', len([r for r in snap_o['cargo'].get(MISSION, []) if r['unit'] == unit]) == 1)
    got_s = server_says(o, [unit], 'porter', state['account'][o], 30)
    v['server'] = {k: dict(where=c.get('where'), holder=c.get('holder')) for k, c in sorted(got_s.items())}
    check('server_porter_is_other', got_s.get('u%d.%d' % (MISSION, unit), {}).get('where') == 'porter' and got_s['u%d.%d' % (MISSION, unit)].get('holder') == state['account'][o])
    check('holder_copy_deleted_line', bool(lines(h, r'^CASES delete record[^\n]*', mark_h)))
    v['other_take_lines'] = lines(o, r'^CASES (?:take|add)[^\n]*', mark_o)[:4]   # evidence only


def stage_deliver():
    h, o = slots['holder'], slots['other']
    unit = state['unit']; three = sorted(set(UNITS) - {unit}); v = V.setdefault('deliver', {})
    mark_o = len(log(o))
    hand_in(h, 'partial', three, 'partial_s%d' % h)
    snap = read(h)
    v['holder'] = summary(snap)
    live.require('holder_rows_delivered', delivered(snap) == three)
    check('holder_carries_none', not carried(snap))
    check('holder_order_still_progress', still_progress(snap))
    got = server_says(h, three, 'delivered', None, 30)
    v['server'] = {k: dict(where=c.get('where'), by=c.get('by')) for k, c in sorted(got.items())}
    check('server_delivered_three', all(got.get('u%d.%d' % (MISSION, u), {}).get('where') == 'delivered' for u in three))
    check('server_delivered_by_holder', all(got.get('u%d.%d' % (MISSION, u), {}).get('by') in ('', state['account'][h], None) for u in three))
    check('server_unit_still_porter_other', got.get('u%d.%d' % (MISSION, unit), {}).get('where') == 'porter')
    # The other game: rows stay open (never written), an arrived copy of each lies at his destination.
    place(o, *WAIT_AT[:3], WAIT_AT[3])
    seen = {}

    def arrived():
        seen['snap'] = read(o)
        return set(three) <= set(at_destination(seen['snap']))
    ok = wait(arrived, 25.0 * len(three), 3.0)
    now = seen.get('snap') or read(o)
    v['other'] = summary(now)
    live.require('other_has_arrived_copies', ok)
    check('other_rows_open', not set(three) & set(delivered(now)) and set(three) <= set(open_rows(now)))
    check('other_carries_only_his_unit', carried(now) == [unit])
    check('other_order_still_progress', still_progress(now))
    check('other_one_copy_each', all(len([r for r in now['cargo'].get(MISSION, []) if r['unit'] == u]) == 1 for u in three))
    check('arrive_lines', len(lines(o, r'^CASES arrive u%d\.\d+ at [^\n]*' % MISSION, mark_o)) >= 3)
    v['arrive_lines'] = lines(o, r'^CASES arrive [^\n]*', mark_o)[:6]


def stage_complete():
    h, o = slots['holder'], slots['other']
    unit = state['unit']; three = sorted(set(UNITS) - {unit}); v = V.setdefault('complete', {})
    hand_in(o, 'complete', [unit], 'complete_s%d' % o)
    finished(o, 'complete_s%d' % o)
    got = server_says(o, [unit], 'delivered', None, 30)
    check('server_delivered_unit', got.get('u%d.%d' % (MISSION, unit), {}).get('where') == 'delivered')
    check('server_all_four_delivered', all(got.get('u%d.%d' % (MISSION, u), {}).get('where') == 'delivered' for u in UNITS) or all(
        c.get('where') == 'delivered' for c in feed(o).values()))
    if FOLLOW:
        # His own order is open, and the scene behind the other's hand-in runs on into the next ones: held (cutfollow.h runsOn).
        def held(): return re.findall(r'^CUTFOLLOW held: [^\n]*order still open here[^\n]*', log(h), re.M)[:8]
        wait(held, 30, 2.0)
        v['holder_held'] = held()
        v['holder_followed'] = re.findall(r'^CUTFOLLOW [^\n]*began here[^\n]*', log(h), re.M)[:8]
        check('holder_held_at_his_open_order', bool(v['holder_held']))
        check('holder_not_taken_into_the_cutscene', not v['holder_followed'])
        v['holder_follow_screens'] = drive_to_calm(h, limit=COMPLETE_SKIP_S)
        if not v['holder_follow_screens']['ok']:   # what he sees, and whether it passes by itself
            v['followed_pictures'] = [live.pictures('followed')]
            v['holder_later'] = []
            for _ in range(6): time.sleep(20); v['holder_later'].append(live.ui(h))
            v['followed_pictures'].append(live.pictures('followed_later'))
        live.require('holder_calm_after_following', v['holder_follow_screens']['ok'])
    # The first holder: the other delivered the unit, so its arrived copy lies at his destination.
    place(h, *WAIT_AT[:3], WAIT_AT[3])
    seen = {}

    def arrived():
        seen['snap'] = read(h)
        return unit in at_destination(seen['snap'])
    ok = wait(arrived, 40, 3.0)
    now = seen.get('snap') or read(h)
    v['holder_before'] = summary(now)
    live.require('holder_has_arrived_copy_of_unit', ok)
    check('holder_still_progress', still_progress(now))
    check('holder_open_rows_are_the_unit', open_rows(now) == [unit])
    hand_in(h, 'complete', [], 'complete_s%d' % h)
    finished(h, 'complete_s%d' % h)
    check('both_completed', all(completed(read(s)) for s in live.slots))


def stage_clean():
    v = V.setdefault('clean', {})
    check('alive', live.alive())
    launches = runtime.started or [(s, runtime.active[s]) for s in live.slots]
    check('no_crash_records', all(runtime.no_faults(s, launches) for s in live.slots))
    bad = {'s%d' % s: [l.strip()[:200] for l in REFUSAL.findall(log(s))][:8] for s in live.slots}
    v['refusals'] = bad
    check('no_cases_refusals', not any(bad.values()))
    v['status_end'] = {'s%d' % s: status(s) for s in live.slots}
    v['cases_lines'] = {'s%d' % s: lines(s, r'^CASES [^\n]*')[-16:] for s in live.slots}


try:
    live.setup(configure, ('--policy-set', 'cargo=on'), baseline=('ep1', '--only', 'autosave1'))
    live.run_stages([('on', stage_on), ('one_holder', stage_one_holder), ('down', stage_down), ('take', stage_take),
                     ('deliver', stage_deliver), ('complete', stage_complete), ('clean', stage_clean)])
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
