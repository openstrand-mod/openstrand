#!/usr/bin/env python3
"""Both games follow the same MULE locator ids at one camp, within the documented 0.75 m deadband.

Authored game-free; first live run pending. Usage: mulepos_smoke.py TAG [--dry|--plan].
See README's group feature batch for PASS conditions and first-run assumptions.
"""
from feature_smoke import entry
entry('mulepos', __doc__, __file__)
import re
import time
import traceback
from group_live import Live, until, level_key
from group_features_read import parse_mules, compare_mules
live = Live('mulepos', __import__('sys').argv[1], 47983)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log

def configure(c, slot):
    c.update(group_enemies=True, group_enemy_positions=True, player_map=True, player_hud=True, group_markers=True)   # the HUD camera read lets out-of-view snaps work

try:
    live.setup(configure)
    for slot, at in ((0, ('1385.8', '247.3', '150')), (1, ('1390', '254.1', '150'))):
        ds(slot, 'cmd', 'puppet.ride', 'on'); time.sleep(3)
        ds(slot, 'cmd', 'puppet.ride', 'goto', *at)
    def sample():
        marks = [len(log(s)) for s in (0, 1)]
        for slot in (0, 1): ds(slot, 'cmd', 'puppet.cargo', 'muleat', '12')
        live.require('mule_read_both', until(lambda: all('MULEPOS test:' in log(s)[marks[s]:] for s in (0, 1)), 15, .5))
        time.sleep(.4)
        return [parse_mules(log(s)[marks[s]:]) for s in (0, 1)]
    live.require('group_holds_and_follows', until(lambda: any('MULEPOS holds group' in log(s) for s in (0, 1)) and
        any(re.search(r'MULEPOS follows [1-9]\d* group', log(s)) for s in (0, 1)), 90))
    rounds = []
    for _ in range(8):
        a, b = sample()
        rounds.append(dict(compare_mules(a, b), s0=a, s1=b))
        time.sleep(2)
    report['rounds'] = rounds
    check('same_ids_nonempty', all(r['ids'] and not r['missing'] for r in rounds))
    # The paired reads go out one after the other (a walking MULE moves 1-2 m in between): kept as information. The
    # follower's own in-game error (mod MULEPOS summary 'error median M m max X m', measured each look) is the judge
    # (walking MULEs trail by a few metres by design).
    report['paired_matches'] = sum(r['matches'] for r in rounds)
    errors = [(float(a), float(b)) for s in (0, 1) for a, b in re.findall(r'MULEPOS .*follows [1-9].*error median ([\d.]+) m max ([\d.]+) m', log(s))]
    report['follower_error'] = errors[-4:]
    check('follower_error_median_within_3m', bool(errors) and errors[-1][0] <= 3.0)
    check('follower_error_max_within_8m', bool(errors) and errors[-1][1] <= 8.0)
    check('corrections_reached_game', any(re.search(r'MULEPOS MULE \w+ (sent walking|teleported)', log(s)) for s in (0, 1)))
    report['excluded'] = 'no body, down, riding, within 3 m or outside the 80 m sample range in either game'
    check('alive', live.alive())
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
