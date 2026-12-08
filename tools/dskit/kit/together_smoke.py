#!/usr/bin/env python3
"""Both copies stand at one DSR1 challenge start. K on A starts both countdowns,
then route.together clocks agree within 300 ms. Rankings are optional, reported
as skipped unless a native putRankingRecords trace was actually observed; the
shared server runs with rankings=off (group_live.server_policy), so the game,
signed in here, gets no season and does not ask for its ranking records.
Usage: dskit smoke together TAG [--dry|--plan].
"""
import sys
import traceback
from feature_smoke import entry
entry('together', __doc__, __file__)
from group_play_smoke import GroupRun, until
from group_play_read import clock_gap
from group_play_route import challenge

g = GroupRun('together', sys.argv[1], 47977)
runtime, mods, originals = g.runtime, g.mods, g.originals
check, ds, report = g.check, g.ds, g.report
ROUTE = challenge('Kit together', [(1145, 165, 295), (1175, 165, 295), (1205, 165, 295)])


def configure(c, slot):
    c.update(route=ROUTE, route_together=True, route_record_key=75,
             online_server=f'http://127.0.0.1:{g.port}/{g.key}/k/porter{slot}/auth/ds')


def pair_state(state):
    pair = g.pair()
    report['latest_pair'] = pair
    return pair if all(p['status']['route']['state'] == state for p in pair) else None


try:
    g.setup(configure, trace=True); g.together()
    g.require('both_ready_at_same_start', until(lambda: pair_state('ready'), 60, 1))
    marks = [len(g.log(s)) for s in (0, 1)]
    ds(0, 'pad', 'key K 200', 'wait 200')
    g.require('both_count_down', until(lambda: all('ROUTE countdown:' in g.log(s)[marks[s]:] for s in (0, 1)), 8, .2))
    pair = until(lambda: pair_state('running'), 10, .2)
    g.require('both_running', pair)
    report['running_pair'] = pair
    check('route_together_true', all(p['status']['route']['together'] for p in pair))
    report['clock_gap_bound_ms'] = clock_gap(pair)
    check('elapsed_within_300ms', report['clock_gap_bound_ms'] <= 300)
    check('both_countdowns_complete', all(all(token in g.log(s)[marks[s]:] for token in
          ('together in 5 s.', 'ROUTE countdown: 4.', 'ROUTE countdown: 3.', 'ROUTE countdown: 2.',
           'ROUTE countdown: 1.', 'ROUTE countdown: Go!', 'started together.')) for s in (0, 1)))
    report['route_lines'] = [[line for line in g.log(s)[marks[s]:].splitlines() if line.startswith('ROUTE')] for s in (0, 1)]
    # This main path ends at the shared start. Native DC rankings require a native
    # race/firing-range result; a custom route's board is a different service.
    trace = (g.folder / 'calls.log').read_text(errors='replace') if (g.folder / 'calls.log').exists() else ''
    # Never retain raw account-bearing trace lines in the report; only the call
    # name and non-identifying score/category fields if one happened naturally.
    import re
    matches = re.findall(r'.*putRankingRecords.*', trace)
    report['rankings'] = dict(result='observed' if matches else 'skipped: rankings=off on the smoke server and no native DC race finished in the main path',
                              putRankingRecords_calls=len(matches),
                              score_category_fields=[re.findall(r'"[cs]"\s*:\s*-?\d+(?:\.\d+)?', line) for line in matches])
    check('alive', all(ds(s, 'alive') == 'True' for s in (0, 1)))
except BaseException:
    g.ok = False; report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    sys.exit(g.finish())
