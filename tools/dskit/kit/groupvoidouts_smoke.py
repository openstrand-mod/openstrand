#!/usr/bin/env python3
"""A voidout crater made in one game appears once at the same place in the other, the player named, nothing echoed.

Usage: groupvoidouts_smoke.py TAG [--dry|--plan].
Two copies on the loopback openstrand-server (rule `enemies=on`), ep3-28h, `group_voidouts` on in both. Host Sam
adds a 30 m crater 70 m ahead with the test command `puppet.cargo voidout 1030` (the mod treats it as this game's own
voidout: the game's crater table gets it through the same checked writer a real voidout's crater is read from). Then:
the sender logs `VOIDOUTSRV a crater appeared here -> server`; a third stand-in account (Watch Sam) reads the event from
the server (`GET .../coop/events`: kind voidout, named Host Sam, radius 30, the crater's place); Visiting Sam logs
`VOIDOUTSRV 1 other players' craters queued here` and its crater table (`puppet.cargo voidout 0`, read from the game's
own list) gains exactly one crater of radius 30 at the sender's place and area; the game's info log (read from memory)
says "Host Sam voided out nearby."; nothing grows in the sender's table, nothing is sent from the visitor, the server
still holds one voidout event ten seconds on.
Assumptions (not confirmable from code): `voidout 1030` makes a crater whose table entry the mod sends exactly as a
real voidout's; the craters of a listing are matched by place (whole metres of the listing, 2 m tolerance), radius and
area, not by id (ids differ per game); the event's `place` is the position the listing prints; both games stand in the
same area at the start of the baseline, so the receiver's area matches (the area is compared as listed).
Left unproven: a real BT voidout (a catcher fight lost; needs minutes of walking into gazers, see the rescue and
capture smokes), the crater's terrain and collision, a save reload bringing a healed crater back, a restarted server
handing the crater to a fresh game, and the rule `enemies=off` writing nothing.
"""
from feature_smoke import entry
entry('groupvoidouts', __doc__, __file__)
import math
import re
import time
import traceback
from group_live import Live, until
live = Live('groupvoidouts', __import__('sys').argv[1], 47994)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log

def configure(c, slot):
    c.update(group_voidouts=True)

CRATER = r'^VOIDOUT crater \d+ at (-?\d+),(-?\d+),(-?\d+) r (\S+) area (\d+)'

def listing(slot):
    """The game's own crater list through the test command: [(x, y, z, radius, area)] as the mod logs it."""
    mark = len(log(slot))
    ds(slot, 'cmd', 'puppet.cargo', 'voidout', '0')
    live.require(f'crater_list_read_s{slot}', until(lambda: re.search(r'^VOIDOUT test: ', log(slot)[mark:], re.M), 20))
    return [(int(x), int(y), int(z), float(r), int(a)) for x, y, z, r, a in re.findall(CRATER, log(slot)[mark:], re.M)]

def gained(before, after):
    """The craters of AFTER that BEFORE does not have (a list counted as a multiset)."""
    rest = list(before)
    out = []
    for c in after:
        if c in rest:
            rest.remove(c)
        else:
            out.append(c)
    return out

try:
    live.setup(configure, ('--policy-set', 'enemies=on'))
    live.require('voidouts_on_both', until(lambda: all('VOIDOUTSRV on' in log(s) for s in (0, 1)), 60))
    live.http('GET', '/k/watchsam/auth/ds?provider=steam&display_name=Watch%20Sam&code=00')
    watcher = live.http('POST', '/coop/notice-token', {'player': 'watchsam'}).get('token', '')
    before = [listing(0), listing(1)]
    report['craters_before'] = before
    marks = [len(log(s)) for s in (0, 1)]
    ds(0, 'cmd', 'puppet.cargo', 'voidout', '1030')
    live.require('crater_added_in_a', until(lambda: re.search(r'VOIDOUT test: crater [1-9]\d* added as this game\'s own', log(0)[marks[0]:]), 20))
    check('crater_sent_to_server_by_a', until(lambda: re.search(r'VOIDOUTSRV a crater appeared here -> server, key \d+', log(0)[marks[0]:]), 30))
    new_a = gained(before[0], listing(0))
    report['new_in_a'] = new_a
    live.require('one_new_crater_of_30_in_a', len(new_a) == 1 and new_a[0][3] == 30)
    x, y, z, radius, area = new_a[0]
    def event():
        got = live.http('GET', '/coop/events', token=watcher, header='X-Coop-Token')
        return [e for e in got.get('events', []) if e.get('kind') == 'voidout']
    held = until(event, 20)
    report['server_events'] = held
    check('server_holds_one_voidout_named_host_sam', len(held) == 1 and held[0].get('name') == 'Host Sam' and
          held[0]['data'][0] == 30 and math.dist(held[0]['place'], (x, y, z)) < 2)
    check('crater_queued_in_b', until(lambda: re.search(r"VOIDOUTSRV 1 other players' craters queued here", log(1)[marks[1]:]), 60))
    new_b = until(lambda: gained(before[1], listing(1)), 30)
    report['new_in_b'] = new_b
    check('exactly_one_new_crater_in_b', len(new_b) == 1)
    check('crater_in_b_at_the_senders_place_radius_area', len(new_b) == 1 and new_b[0][3] == radius and new_b[0][4] == area and
          math.dist(new_b[0][:3], (x, y, z)) < 2)
    expected = 'Host Sam voided out nearby.'
    check('info_log_names_the_player', until(lambda: expected in runtime.reader(1, 'groupstate.py', 'info'), 20))
    check('sender_not_told_of_its_own_crater', expected not in runtime.reader(0, 'groupstate.py', 'info'))
    time.sleep(10)
    check('no_growth_in_a', gained(before[0], listing(0)) == new_a)
    check('b_sent_nothing', 'VOIDOUTSRV a crater appeared here' not in log(1)[marks[1]:])
    check('server_still_holds_one', len(event()) == 1)
    check('b_has_no_second_crater', gained(before[1], listing(1)) == new_b)
    live.skip('real_bt_voidout', 'a catcher fight lost on purpose is not driven; the test crater is the same table entry')
    live.skip('crater_terrain_and_reload', 'terrain, collision, healing after a save reload and a restarted server are read by hand')
    check('alive', live.alive())
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
