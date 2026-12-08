#!/usr/bin/env python3
"""One catcher fight, each hit once, then the visitor inherits its health on owner exit.

Usage: fights2_smoke.py TAG [--dry|--plan].
See README's group feature batch for PASS conditions and first-run assumptions.
"""
from feature_smoke import entry
entry('fights2', __doc__, __file__)
import re
import time
import traceback
from group_live import Live, until, level_key
from group_features_read import at_health
live = Live('fights2', __import__('sys').argv[1], 47981)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log

def configure(c, slot):
    c.update(host_fights=True, join_fights=True, fight_handoff=True)

try:
    live.setup(configure, ('--fight-visitors', '8'))
    for slot, at in ((0, ('668', '252', '175')), (1, ('674', '258', '175'))):
        ds(slot, 'cmd', 'puppet.ride', 'on'); time.sleep(3)
        ds(slot, 'cmd', 'puppet.ride', 'goto', *at)
    time.sleep(20)
    for slot in (0, 1): ds(slot, 'cmd', 'puppet.cargo', 'rain', '900')
    live.require('bt_area_active_both', until(lambda: all(live.reader(s, 'bt_areas') > 0 for s in (0, 1)), 90))
    ds(0, 'cmd', 'puppet.cargo', 'catcher', '0')
    live.require('owner_offers', until(lambda: 'FIGHT a catcher fight runs here' in log(0), 30))
    # The relay offers a fight only within its map area, once a second; an offered visitor joins within seconds.
    # An older mod: no offer reached s1 8 m away (fights.cpp leaves FightInfo::area 0 while each porter reports MAP area
    # 200), and the catcher took s0's porter (Annihilation) after about 75 s of waiting. Fail fast instead.
    report['map_areas'] = [re.findall(r'^MAP area (\d+)', log(s), re.M)[-1:] for s in (0, 1)]
    live.require('visitor_joins', until(lambda: 'FIGHT joining the fight of player' in log(1), 20))
    live.require('one_owner_one_visitor', until(lambda: 'FIGHT a catcher fight runs here' in log(0) and
        'FIGHT visiting the fight of player' in log(1) and "FIGHT the owner's fight runs" in log(1) and
        'FIGHT a catcher fight runs here' not in log(1), 30))
    live.require('owner_alive', not re.search(r'^VITALS known=1 dead=1', log(0), re.M))
    def equal(expected):
        snapshots = [live.reader(s, 'fights') for s in (0, 1)]
        report['latest_health'] = snapshots
        return all(at_health(v, expected) for v in snapshots)
    live.require('equal_initial_health', until(lambda: equal(100), 60))
    for slot, command, expected in ((0, '125', 75), (1, '115', 60)):
        ds(slot, 'cmd', 'puppet.cargo', 'catcher', command)
        live.require('hit_converged_s' + str(slot), until(lambda: equal(expected), 30))
        time.sleep(5)  # repeated cumulative reports must not apply the hit again
        check('hit_once_s' + str(slot), equal(expected))
    before = live.reader(1, 'fights'); report['before_handoff'] = before
    old_id = re.findall(r'offered to the players near as fight (\d+)', log(0))[-1]
    ds(0, 'stop')  # recorded identity only; keep the coordinating server alive
    live.require('visitor_owns', until(lambda: re.search(r'FIGHT hand-off: this game owns fight (\d+)', log(1)), 30))
    new_id = re.findall(r'FIGHT hand-off: this game owns fight (\d+)', log(1))[-1]
    check('new_fight_id', new_id != old_id)
    after = live.reader(1, 'fights'); report['after_handoff'] = after
    check('health_retained_no_clear', at_health(after, 60) and after['cleared'] == before['cleared'] and
        [c['id'] for c in after['catchers']] == [c['id'] for c in before['catchers']])
    ds(1, 'cmd', 'puppet.cargo', 'catcher', '110')
    live.require('successor_hit_works', until(lambda: at_health(live.reader(1, 'fights'), 50), 25))
    time.sleep(5)
    check('successor_hit_once', at_health(live.reader(1, 'fights'), 50))
    live.skip('linked_servers', 'single coordinating server smoke; direct-link variant needs a separate run')
    check('visitor_alive', live.alive((1,)))
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
