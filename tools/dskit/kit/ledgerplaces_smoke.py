#!/usr/bin/env python3
"""A ledger case on a cart, in the private room and donated to the share locker between two real games.

The pad scripts below were verified live on 2026-12-03 (ep3-28h, group play, two games); this version of the smoke itself has not run since.
Usage: dskit smoke ledgerplaces TAG [--dry|--plan]. Always cold (the donation consumes the crate).

The sequel of ledgerstorage (same setup, same helpers, same crate): mod `feature caseledger` (mod/caseledger.cpp placeOf/storageOf) reports a case
in more of the porter's places. Record +0x21 location 2 with carrier +0x80: 2 floating carrier (cart), 7 or 14 terminal storage, 17 private
room; +0x84 the carrier id. The server then lists `where` cart (carrier = the cart's actor id as a string). Two group-play copies (group_live.Live,
ep3-28h, case_ledger on in both, server rule `cargo=on`). Stages, each a marked skip (live.skip with its reason) when its pad variable is empty
or its precondition fails; in this order because the share donation consumes the crate:
 crate  as ledgerstorage: s0 makes a Resins crate and picks it up. Hard: one new case, `porter`, s0's account; s1 shows no copy.
 cart   `puppet.cargo cart 2` makes a real Floating Carrier as a cargo record the game deploys itself (log `CART test: carrier record set down at
        X,Y,Z`; the mod change is separate); ~8 s later `puppet.cargo cartlink 1` (log `CART link 1 cart <ID> at N m: ...` names the cart id; `cartlink 3`'s
        list is the fallback), then the test verb `puppet.cargo tocart 1` (log `CARGO tocart: 1 cases moved`, then `CASES put cN -> status 200`; the
        server's case where=cart, carrier = that id). Observed: s0's record (loc 2, carrier 2, holder84 = the cart's id). The crate goes back onto s0
        with LEDGERPLACES_CART_PAD (seen live): beside the ATTACHED cart the prompts are E Carry on Back, F Detach Carrier, hold F Open Cargo Menu,
        Space Ride Carrier; a short F DETACHES the cart, so the pad never taps F. Expect server where=porter afterwards. The cart is deleted
        (`cartdel`) only once the crate is back.
 room   the crate stays on s0's back into the private room (seen live): at the terminal, DOWN x9, ENTER (submenu Rest in Private Room / Go to
        Firing Range), ENTER (Rest in Private Room), ENTER (OK on "Enter private room?") is LEDGERPLACES_ROOM_PAD; the entry cutscene runs first
        (~30-40 s in all), then the UI state shows PrivateRoom without Cutscene. Verified: the crate stays carried (record carrier 1) and the ledger
        sends nothing: no new `CASES put|take|make` line, the server's case unchanged (porter). Putting a crate into the room's own storage was
        NOT tested. Leaving (seen live): the number keys act on what the room camera faces: the door shows "1 Leave Private Room", the
        shower "1 Take a Shower" (2 Fragile Jump, 3 Examine Table, 4 Examine Figures on other objects). The camera turns only with REAL mouse moves
        (`ds keys look:300:0`, not the pad's `look`, which does nothing in the room) and is not linear in the mouse, so leave_room loops: look,
        pad `tap 1`, poll the UI (a shower or other Cutscene is waited out), up to 30 tries. `puppet.cargo roomexit` is the fallback only if the loop
        fails (a soft observation: it lands Sam ~10 m off on the surface in room clothes).
 share  last: the donation consumes the crate. s0 at the Lake Knot terminal (walked, never placed there: a place killed s0 twice in group play).
        Online terminal first page: Take on Orders, Make Delivery, Claim Materials, Recycle, Entrust Cargo for Delivery, Share Locker (DOWN x5),
        Private Locker, Garage, Fabricate Equipment, Private Room (DOWN x9). LEDGERPLACES_SHARE_PAD (seen live): Share Locker, Donate, DOWN x9 to the
        crate in the back's list on this baseline, ENTER, Place in Share Locker, Confirm, LEFT, ENTER (OK on the warning that donated cargo cannot
        be reclaimed). Verified: the ledger marks the case gone (server `where` gone, or no longer porter) and the server stores a share-locker
        mission (addMissions). The other game only receives it at its next game start (findMissions), so the claim is NOT part of this smoke. A
        claimed crate is untracked by the ledger (mission cargo): known, not checked.
 clean  both alive, no crash/fault record, no CASES refusal, failure or `not applied` line.
Hard in every stage: at most one live new case in the ledger and none in s1's game. Place and record fields are observations.
Still unknown: the room's own storage, the share locker's carrier type (the donated record is gone, so not recorded), and the row of the crate in the
back's list on any other baseline (the donation pad counts DOWN x9 on ep3-28h's load).
"""
from feature_smoke import entry
import os
import re


def _downs(n, ms):
    return ';'.join(['tap DOWN;wait %d' % ms] * n)


# Seen live 2026-12-03 (ep3-28h, group play; the pads below are the verified sequences). Known live (ledgerstorage): F held ~1.6 s beside a
# vehicle opens cargo management; ENTER on an item opens its command list; T closes. The online terminal's first page rows (DOWN count from the
# top): Take on Orders 0, Make Delivery 1, Claim Materials 2, Recycle 3, Entrust Cargo for Delivery 4, Share Locker 5, Private Locker 6, Garage 7,
# Fabricate Equipment 8, Private Room 9.
CONFIRM = 'point 0.234 0.80 1500 LMB'
DEFAULT_PADS = {
    # seen live 2026-12-03: beside the ATTACHED cart the prompts are E Carry on Back, F Detach Carrier, hold F Open Cargo Menu, Space Ride
    # Carrier. E takes the crate back onto the back; never tap F here (a short F detaches the cart).
    'LEDGERPLACES_CART_PAD': 'tap E 200;wait 4000',
    # seen live 2026-12-03: from the terminal's first page: Private Room (DOWN x9), ENTER (submenu Rest in Private Room / Go to Firing Range),
    # ENTER (Rest in Private Room), ENTER (OK on "Enter private room?"). The entry cutscene follows (the stage waits for PrivateRoom, no Cutscene).
    'LEDGERPLACES_ROOM_PAD': _downs(9, 300) + ';tap ENTER;wait 2000;tap ENTER;wait 2000;tap ENTER;wait 2000',
    # seen live 2026-12-03: Share Locker (DOWN x5), ENTER, Donate, DOWN x9 (the crate in the back's list on this baseline), ENTER, ENTER (Place
    # in Share Locker), Confirm, LEFT, ENTER (OK on the warning that donated cargo cannot be reclaimed).
    'LEDGERPLACES_SHARE_PAD': _downs(5, 300) + ';tap ENTER;wait 3000;tap ENTER;wait 2500;' + _downs(9, 300) + ';tap ENTER;wait 2000;tap ENTER;wait 2500;' + CONFIRM + ';wait 2500;tap LEFT;wait 800;tap ENTER;wait 3000',
    # No SHARE_TAKE pad: a donation cannot be reclaimed, and the other game only receives the mission at its next game start (findMissions).
}
PAD_NAMES = ('LEDGERPLACES_CART_PAD', 'LEDGERPLACES_ROOM_PAD', 'LEDGERPLACES_SHARE_PAD')


def pad_script(name, env=os.environ):
    """A `;`-separated pad script from the environment, else the verified default above (DEFAULT_PADS); an empty variable turns it off."""
    lines = [m.strip() for m in env.get(name, DEFAULT_PADS.get(name, '')).split(';') if m.strip()]
    for m in lines:
        if not re.fullmatch(r'(tap|key|press) [A-Z0-9+]+( \d{1,4})?|click [LRM]( \d{1,4})?|wait \d{1,5}|point (0(\.\d+)?|1(\.0+)?) (0(\.\d+)?|1(\.0+)?) \d{1,5}( [A-Z0-9+]+)?', m):
            raise SystemExit(f'{name}: {m!r} is not a tap, key, press, click, point or wait line')
    return lines


entry('ledgerplaces', __doc__, __file__, lambda: dict(
    stages=['crate', 'cart', 'room', 'share', 'clean'], baseline='ep3-28h', policy_set='cargo=on',
    pads={n: pad_script(n) for n in PAD_NAMES},
    unknown='the room storage, the share locker carrier type; the record fields and places are observations'))
import subprocess
import sys
import time
import traceback
from group_live import Live, NOT_TICKING, until

live = Live('ledgerplaces', sys.argv[1], 48078)
if live.warm:
    raise SystemExit('ledgerplaces: run it cold: the room and the donation leave a warm session changed (Sam in room clothes, the crate gone)')
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log
RESINS = 0x0782598d   # 125983117
SPOT = (1060.0, 410.0)   # where the crate lands from a porter at 1058,410 facing west
Z = '143.63'
PICKUP = ['tap C', 'wait 1500', 'tap C', 'wait 2500', 'tap E 200', 'wait 3000']
GARAGE = [('1061.5', '423.5', None), ('1061.5', '417.5', None), ('1055.2', '418.5', None), ('1055.2', '418.5', '35')]
# Lake Knot's terminal as lockers_smoke opens it: F opens it only from here (a hold; the mod logs TerminalOperation).
TERMINAL = ('1052.25', '410.97', Z, '291.1')
TO_TERMINAL = [('1030', '418', None), ('1052.25', '410.97', None)]   # from the truck's plaza (walked live on 2026-12-03)
TERMINAL_TRIES = ((TERMINAL, ''), (TERMINAL, 'key W 250;wait 800'), (('1052.25', '410.97', Z, '324.5'), ''), (('1052.25', '410.97', Z, '324.5'), 'key W 250;wait 800'))
REFUSAL = re.compile(r'^CASES [^\n]*(?:status [45]\d\d|not applied|refused|no record of|unavailable|could not be read)[^\n]*', re.M)
CART_PAD, ROOM_PAD, SHARE_PAD = (pad_script(n) for n in PAD_NAMES)
OBS = report.setdefault('observations', {})   # facts recorded, never judged
base = dict(ids=set(), records={0: set(), 1: set()}, carried={0: 0, 1: 0})
state = dict(index=None, account='')


def configure(c, slot):
    c.update(case_ledger=True)


def observe(name, value):
    OBS[name] = value


def lines(slot, pattern, start=0):
    return re.findall(pattern, log(slot)[start:], re.M)


def area():
    m = re.search(r'^MAP area (\d+)', log(0), re.M)
    return int(m[1]) if m else int(os.environ.get('LEDGERPLACES_AREA', '200'))


def server_cases(slot):
    """The server's cases of the crate's item the baseline did not have, as one slot sees them (the wire's axes: y up, north z)."""
    try:
        feed = live.http('GET', '/coop/cases?area=%d&r=3000&x=%g&z=%g' % (area(), SPOT[0], SPOT[1]), token=live.tokens[slot], header='X-Coop-Token')
    except Exception as error:
        report['feed_error_s%d' % slot] = str(error)[-160:]
        return []
    return [c for c in feed.get('cases', []) if c.get('hash') == RESINS and c.get('id') not in base['ids']]


def server_says(where, secs=30, slot=1):
    """The crate's case once the server lists it `where` (all of the new ones when none does)."""
    found = until(lambda: [c for c in server_cases(slot) if c.get('where') == where] or None, secs, 2)
    return (found or [None])[0]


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
    """One record's fields as the game's `puppet.cargo rec` prints them (loc, carrier, holder84, slot90, flags204, item)."""
    if index is None:
        return {}
    mark = len(log(slot)); ds(slot, 'cmd', 'puppet.cargo', 'rec', str(index))
    line = until(lambda: re.search(r'^CARGO rec %d [^\n]*' % index, log(slot)[mark:], re.M), secs, .5)
    if not line:
        return {}
    text = line.group(0)
    out = {'line': text[:300]}
    for key, pattern in (('loc', r' loc=(\d+)'), ('carrier', r' carrier=0x([0-9a-f]+)'), ('holder84', r' holder84=0x([0-9a-f]+)'), ('slot90', r' slot90=0x([0-9a-f]+)'),
                         ('flags204', r' flags=0x([0-9a-f]+)'), ('item', r' hash=0x([0-9a-f]+)')):
        m = re.search(pattern, text)
        out[key] = (int(m[1]) if key == 'loc' else int(m[1], 16)) if m else None
    return out


def crate_record(slot):
    """The crate's record in s0's game: the remembered index while its item still reads Resins, else the one Resins record the baseline lacked."""
    if state['index'] is not None and rec(slot, state['index']).get('item') == RESINS:
        return rec(slot, state['index'])
    now = resins(slot) or {}
    new = sorted(set(now) - base['records'][slot])
    for index in new:
        r = rec(slot, index)
        if r.get('item') == RESINS:
            state['index'] = index
            return r
    return {}


def s1_copies(secs=0):
    """Resins records s1's game has beyond its baseline (any place); with secs the highest count seen over that time."""
    end, worst = time.monotonic() + secs, 0
    while True:
        now = resins(1)
        worst = max(worst, len(set(now or {}) - base['records'][1]))
        if time.monotonic() >= end:
            return worst
        time.sleep(3)


def carried(slot):
    try:
        return {int(k): v for k, v in runtime.reader(slot, 'groupstate.py', 'carry').items()}
    except Exception:
        return {}


def status(slot):
    r = runtime.run(slot)
    return runtime.reader(slot, 'group_play_read.py', 'status', f"{r['created']:x}")['status'].get('group_cases', {})


def place(slot, x, y, heading, z=Z):
    ds(slot, 'cmd', 'puppet.ride', 'place', str(x) if isinstance(x, str) else '%.2f' % x, str(y) if isinstance(y, str) else '%.2f' % y, z, str(heading))


def one_case_and_no_copy(name):
    """The hard facts of every observation: at most one new live case in the ledger, no copy of it in s1's game."""
    cases = server_cases(1)
    observe(name + '_ledger_cases', len(cases))
    check(name + '_at_most_one_ledger_case', len(cases) <= 1)
    check(name + '_s1_shows_no_copy', s1_copies(9) == 0)
    return cases


def snapshot(name, mark):
    """What the game, the log and the server say about the crate now, recorded as observations."""
    r = crate_record(0)
    cases = server_cases(1)
    observe(name, dict(record={k: (hex(v) if isinstance(v, int) and k != 'loc' else v) for k, v in r.items() if k != 'line'}, record_line=r.get('line'),
                       cases_lines=lines(0, r'^CASES (?:put|take|add|make)[^\n]*', mark)[:6],
                       server=[{k: c.get(k) for k in ('id', 'where', 'holder', 'carrier', 'lease')} for c in cases]))
    return r, cases


def walk_yaw(heading):
    """walkto's face (0 north +y, 90 east +x) for a `puppet.ride place` heading: 90 minus it (live: place 291.1 = walkto 158.9 at the terminal)."""
    return '%.1f' % ((90 - float(heading)) % 360)


def walk(slot, points, tol='0.9'):
    out = []
    for x, y, face in points:
        w = subprocess.run(['python3', '-B', str(live.tools / 'walkto.py'), str(slot), runtime.active[slot], x, y, tol] + ([face] if face else []),
                           capture_output=True, text=True, timeout=240)
        out.append(w.stdout.strip()[-100:])
    return out


def rides(slot):
    return re.findall(r'RIDE local kind=(\d) vehicle=(0x[0-9a-f]+)', log(slot))


def open_terminal(slot):
    for i, (where, nudge) in enumerate(TERMINAL_TRIES):
        # Walked and turned, never placed: in group play a place here killed s0 twice (`RIDE place done`, then PlayerDied),
        # though the same place opened it in a lone copy.
        report.setdefault('terminal_walks', []).extend(walk(slot, [(where[0], where[1], walk_yaw(where[3]))], tol='0.4')); time.sleep(2); mark = len(log(slot))
        live.pad_done(slot, [l for l in ('tap C;wait 800;tap C;wait 800;' + (nudge + ';' if nudge else '') + 'key F 2000;wait 3500').split(';') if l])
        # The UI state names TerminalOperation only when asked (`live.ui`); the log alone never says it.
        if until(lambda: 'TerminalOperation' in live.ui(slot), 8, 1):
            report['terminal_try'] = i
            return True
        leave_terminal(slot)
    report['terminal_try'] = -1
    return False


def leave_terminal(slot, tries=5):
    for _ in range(tries):
        if live.ui(slot).startswith('UI state: gameplay'):
            return True
        live.pad_done(slot, ['tap ESC', 'wait 1500'], timeout=15)
    return live.ui(slot).startswith('UI state: gameplay')



def on_back():
    r = crate_record(0)
    return r.get('loc') == 2 and r.get('carrier') == 1, r


def skip_unless_on_back(*names):
    """True when the crate is on s0's back; else every named check is a marked skip with the record that was seen."""
    ok, r = on_back()
    if not ok:
        for n in names:
            live.skip(n, 'the crate is not on s0\'s back (record %s): the stage starts from there' % {k: r.get(k) for k in ('loc', 'carrier')})
    return ok


def at_terminal(names):
    """s0 walked to the Lake Knot terminal and it is open (TerminalOperation); else every named check is a marked skip."""
    report['walk_to_terminal_%s' % names[0]] = walk(0, TO_TERMINAL)   # a place there killed s0: walk
    opened = open_terminal(0)
    live.require('terminal_open_' + names[0], opened, essential=False)
    if not opened:
        for n in names:
            live.skip(n, 'the terminal did not open')
    return opened


# -- stages -----------------------------------------------------------------------------------------------------------
def stage_crate():
    check('ledger_on', bool(until(lambda: all('CASES on:' in log(s) for s in (0, 1)), 90)))
    check('hello_answered', bool(until(lambda: all('CASES hello answered: status 200' in log(s) for s in (0, 1)), 60)))
    check('both_see_each_other', bool(until(lambda: all(re.search(r'OTHERS near 1 connected 1 bodies made 1 shown 1', log(s)) for s in (0, 1)), 60)))
    st = status(0)
    state['account'] = st.get('account', '')
    base['ids'] = {c['id'] for c in server_cases(0)}
    base['records'] = {s: set(resins(s) or {}) for s in (0, 1)}
    base['carried'] = {s: carried(s).get(RESINS, 0) for s in (0, 1)}
    report['baseline'] = dict(ids=sorted(base['ids']), records={f's{s}': sorted(v) for s, v in base['records'].items()}, carried=base['carried'], account_s0=state['account'])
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
        if until(lambda: carried(0).get(RESINS, 0) > base['carried'][0], 8, 2):
            got = True
            break
    live.require('s0_carries_it', got)
    held = server_says('porter', 30, 0)
    check('server_porter_is_s0', bool(held) and bool(state['account']) and held.get('holder') == state['account'] and held['id'] == report['case_id'])
    check('s1_copy_gone_in_40s', bool(until(lambda: s1_copies() == 0, 40, 3)))
    one_case_and_no_copy('crate')
    snapshot('on_the_back', mark)


def cart_list(secs=10):
    """`cartlink 3`'s list: [(actor id, attached)] of the carts s0's game knows."""
    mark = len(log(0)); ds(0, 'cmd', 'puppet.cargo', 'cartlink', '3')
    line = until(lambda: re.search(r'^CART list \d+ carts[^\n]*', log(0)[mark:], re.M), secs, .5)
    return [(int(m[1]), m[2] == '1') for m in re.finditer(r'\| id (\d+) at [-\d]+,[-\d]+,[-\d]+ attached (\d)', line.group(0))] if line else []


def wake(slot):
    """Idle Sams sit down and sleep: C twice (as open_terminal does) before the pad scripts that walk or pick up."""
    live.pad_done(slot, ['tap C', 'wait 800', 'tap C', 'wait 800'], timeout=20)


def stage_cart():
    if not CART_PAD:
        live.skip('cart_take_back', 'LEDGERPLACES_CART_PAD is set empty (the put by the test verb still runs)')
    if not skip_unless_on_back('cart_put', 'cart_take_back'):
        return
    before = {i for i, _ in cart_list()}
    mark = len(log(0))
    ds(0, 'cmd', 'puppet.cargo', 'cart', '2')   # a real Floating Carrier as a cargo record the game deploys itself
    report['cart_set_down'] = bool(until(lambda: re.search(r'CART test: carrier record set down at', log(0)[mark:]), 20, .5))
    time.sleep(8)
    mark = len(log(0))
    ds(0, 'cmd', 'puppet.cargo', 'cartlink', '1'); time.sleep(3)   # linked to the porter: `tocart` takes the nearest attached cart
    link = until(lambda: re.search(r'CART link 1 cart (\d+) at [^\n]*', log(0)[mark:]), 10, .5)
    carts = cart_list()
    new = [i for i, attached in carts if i not in before]
    report['carts'] = carts
    cart = int(link[1]) if link else (new[0] if len(new) == 1 else None)
    if cart is None or not any(a for i, a in carts if i == cart):
        live.skip('cart_put', 'no new attached cart (link line %s, list %s, new %s): the test verb cannot put a crate on it' % (bool(link), carts, new))
        live.skip('cart_take_back', 'no cart')
        return
    report['cart_id'] = cart
    mark = len(log(0))
    ds(0, 'cmd', 'puppet.cargo', 'tocart', '1')
    live.require('tocart_moved_one', bool(until(lambda: re.search(r'CARGO tocart: 1 cases moved', log(0)[mark:]), 20)), essential=False)
    until(lambda: crate_record(0).get('loc') == 2 and crate_record(0).get('carrier') == 2, 30, 3)
    r, cases = snapshot('on_the_cart', mark)   # expect loc 2, carrier 2, holder84 = the cart's id
    observe('record_holder84_is_cart_id', r.get('holder84') == cart)
    observe('server_says_cart', any(c.get('where') == 'cart' for c in cases))
    observe('server_carrier_is_cart_id', any(c.get('where') == 'cart' and str(c.get('carrier')) in (str(cart), str(r.get('holder84'))) for c in cases))
    one_case_and_no_copy('cart')
    if not CART_PAD:
        return
    mark = len(log(0))
    wake(0)
    report['cart_take_pad_result'] = live.pad_done(0, CART_PAD, timeout=90)
    until(lambda: on_back()[0], 30, 3)
    _, cases = snapshot('back_from_the_cart', mark)
    observe('server_says_porter', any(c.get('where') == 'porter' for c in cases))   # verified live: porter again
    one_case_and_no_copy('cart_back')
    if on_back()[0]:
        # Only with the crate back: deleting the cart's record drops anything still on it to the ground (verified live).
        ds(0, 'cmd', 'puppet.cargo', 'cartdel', str(cart))
    else:
        live.skip('cart_removed', 'the crate is still on the cart')


def room_left(state):
    return bool(state) and state != NOT_TICKING and 'PrivateRoom' not in state


def leave_room(slot, tries=30):
    """Out of the private room by the number keys (they act on what the room camera faces). The camera turns only with real mouse moves
    (ds keys look, never the pad's look), drifts on for about a second after a move, and shows the door's `1 Leave Private Room` only in
    a narrow window. Seen live 2026-12-03 from the entry view (Examine Figures): turning LEFT passes the terminal (~-1200) and the table
    (~-1500), then the door; turning right meets the shower (`1 Take a Shower`, ~+1800) first and every shower costs a cutscene. So: turn
    -1400, then step -100 at a time and press 1 after each settled step (only the door and the shower answer 1). A Cutscene is waited
    out. Returns the number of the try that left, 0 when none did."""
    ds(slot, 'keys', 'focus', 'look:-1400:0', 'wait:1500')
    for n in range(1, tries + 1):
        ds(slot, 'keys', 'focus', 'look:-100:0', 'wait:1500')
        live.pad_done(slot, ['tap 1 200', 'wait 2500'], timeout=20)
        start, scene = time.monotonic(), False
        while time.monotonic() - start < 60:
            state = live.ui(slot)
            if room_left(state):
                return n
            if 'Cutscene' in state:
                scene = True
            elif scene or time.monotonic() - start > 3:
                break   # the scene is over (still in the room) or nothing started: the next step
            time.sleep(1)
    return 0


def stage_room():
    if not ROOM_PAD:
        live.skip('room_enter', 'LEDGERPLACES_ROOM_PAD is set empty')
        return
    if not skip_unless_on_back('room_enter'):
        return
    if not at_terminal(['room_enter']):
        return
    _, before = snapshot('before_the_room', len(log(0)))
    before_ids = [(c.get('id'), c.get('where'), c.get('holder'), c.get('carrier')) for c in before]
    mark = len(log(0))
    report['room_pad_result'] = live.pad_done(0, ROOM_PAD, timeout=120)
    inside = until(lambda: (lambda s: 'PrivateRoom' in s and 'Cutscene' not in s)(live.ui(0)), 120, 3)   # the entry cutscene runs first
    live.require('room_entered', bool(inside), essential=False)
    if inside:
        time.sleep(5)
        r, cases = snapshot('in_the_private_room', mark)
        observe('room_record_carrier', r.get('carrier'))
        check('room_crate_still_carried', r.get('loc') == 2 and r.get('carrier') == 1)   # verified live: record carrier 1, as on the back
        check('room_ledger_silent', not lines(0, r'^CASES (?:put|take|make)[^\n]*', mark))   # verified live: nothing is sent
        check('room_server_case_unchanged', [(c.get('id'), c.get('where'), c.get('holder'), c.get('carrier')) for c in cases] == before_ids and
              all(c.get('where') == 'porter' for c in cases))
        one_case_and_no_copy('room')
    mark = len(log(0))
    tries = leave_room(0) if inside else 0
    observe('room_leave_tries', tries)
    if inside and not tries:
        ds(0, 'cmd', 'puppet.cargo', 'roomexit')   # last resort: lands Sam ~10 m off on the surface in room clothes
        observe('room_left_by_roomexit', True)
    gameplay = until(lambda: live.ui(0).startswith('UI state: gameplay'), 90, 3) if inside else False
    live.require('room_left', bool(tries) and bool(gameplay), essential=False)
    if inside:
        time.sleep(3)
        snapshot('after_the_room', mark)


def stage_share():
    if not SHARE_PAD:
        live.skip('share_donate', 'LEDGERPLACES_SHARE_PAD is set empty')
        return
    if not skip_unless_on_back('share_donate'):
        return
    place(1, 1056.84, 411.51, 180); time.sleep(3)
    if not at_terminal(['share_donate']):
        return
    mark = len(log(0))
    report['share_pad_result'] = live.pad_done(0, SHARE_PAD, timeout=150)
    report['left_terminal_share'] = leave_terminal(0)
    # The ledger marks the case gone: the feed lists it `gone` or no longer lists it (never porter, never anywhere else).
    gone = until(lambda: all(c.get('where') == 'gone' for c in server_cases(1)), 40, 3)
    _, cases = snapshot('donated_to_the_share_locker', mark)
    # The mod's own line too: an empty feed (an error answers []) must not pass on its own.
    said_gone = bool(until(lambda: re.search(r'^CASES gone c\d+ -> status 200', log(0)[mark:], re.M), 20, 2))
    report['share_said_gone'] = said_gone
    check('share_case_gone', said_gone and bool(gone) and all(c.get('where') == 'gone' for c in cases))
    observe('crate_still_on_back', on_back()[0])
    # The share-locker mission is stored by the server (addMissions); the other game gets it only at its next start (findMissions): not claimed here.
    one_case_and_no_copy('share')


def stage_clean():
    check('alive', live.alive())
    launches = runtime.started or [(s, runtime.active[s]) for s in live.slots]
    check('no_crash_records', all(runtime.no_faults(s, launches) for s in live.slots))
    bad = {'s%d' % s: [l.strip()[:200] for l in REFUSAL.findall(log(s))][:8] for s in live.slots}
    report['refusals'] = bad
    check('no_cases_refusals', not any(bad.values()))
    report['status_end'] = {'s%d' % s: status(s) for s in live.slots}
    report['cases_lines'] = {'s%d' % s: lines(s, r'^CASES [^\n]*')[-16:] for s in live.slots}


try:
    live.setup(configure, ('--policy-set', 'cargo=on'))
    live.run_stages([('crate', stage_crate), ('cart', stage_cart), ('room', stage_room), ('share', stage_share), ('clean', stage_clean)])
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
