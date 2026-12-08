#!/usr/bin/env python3
"""Seeded wasted cargo crosses the server; both games keep shared structure timefall durability in step.

Authored game-free; first live run pending. Usage: wasted_smoke.py TAG [--dry|--plan].
See README's group feature batch for PASS conditions and first-run assumptions.
"""
from feature_smoke import entry
entry('wasted', __doc__, __file__)
import re
import time
import traceback
from group_live import Live, until, level_key

live = Live('wasted', __import__('sys').argv[1], 47987)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log

def configure(c, slot):
    c.update(group_wear=True, build_received=True)

try:
    # The game action that uploads waste is unknown. Seed its reflected gateway
    # message before the games' first fetch. The native B fetch must actually
    # receive it in --trace before any scripted get is sent.
    report['wasted_scope'] = 'seeded waste served to a native game request plus gateway take; native upload/realization/pickup unverified'
    case = dict(h=0x0782598d, b=1, x=105800, y=41000, z=14363)
    # The place the game asks for. A seeded 102 (an ask seen on another save) and no answer carried the
    # case: on the ep3-28h spawn (1052,411, area 200) the game asks for qid 226 about 10-25 s after its first gateway
    # call (it asks 226 again about 2 min later, then 201).
    qid = 226
    def seed():
        live.gateway(0, 'putWastedBaggages', {'qid': qid, 'wbs': [case]})
    live.setup(configure, before_launch=seed)
    def native_fetch():
        return any('/getWastedBaggages' in line and ' -> 200 ' in line and '"bid":"w' in line
            and str(case['h']) in line for line in live.trace().splitlines())
    fetched = until(native_fetch, 60)
    report['asked_qids'] = sorted(set(re.findall(r'getWastedBaggages .*?\\?"id\\?":\s*(\d+)', live.trace())))
    live.require('native_game_received_wasted_answer', fetched)
    query = {'qpids': [{'id': qid, 'lgd': 0}]}
    own = live.gateway(0, 'getWastedBaggages', query)
    other = live.gateway(1, 'getWastedBaggages', query)
    cases = [r for r in other['ws'] if r['uid'] == live.ids[0] and r['wb'] == case]
    live.require('wasted_other_once', len(cases) == 1)
    check('wasted_not_own', not own['ws'])
    live.gateway(1, 'deleteWastedBaggages', {'reqs': [{'uid': cases[0]['uid'], 'bid': cases[0]['bid']}]})
    check('wasted_taken', not live.gateway(1, 'getWastedBaggages', query)['ws'])
    live.skip('native_wasted_actions', 'README: upload trigger, coordinate units and game realization are still unknown')
    # A third builder supplies one online generator to both games (supply smoke's fixture).
    auth = live.http('GET', '/k/builder/auth/ds?provider=steam&display_name=Builder&code=00')
    oid = live.http('POST', '/gate/e/createObject', dict(x=0, y=0, m=0, t='c', px=105800, py=41000,
        pz=14363, rx=0, ry=0, rz=0, exp=2, q=226, st='', lp=0), auth['session']['token'])['id']
    rid = []
    for slot in (0, 1):
        match = until(lambda: [r for r in live.records(slot) if r[4] == oid and r[3] in (1, 2) and r[2] == 2], 90, 4)
        live.require('served_generator_s' + str(slot), match)
        rid.append(match[0][0])
    time.sleep(15)  # group_wear's 10-second load grace
    before = [live.reader(s, 'structure', rid[s]) for s in (0, 1)]
    report['before'] = before
    check('wear_ready_both', all('WEAR on:' in log(s) for s in (0, 1)))
    key = level_key(oid)
    # s0 has the lower server player number and is near: it is followed while
    # the builder is absent. Halve only s0; s1 must change through WEAR, not a lab write.
    mark = len(log(1))
    ds(0, 'cmd', 'puppet.cargo', 'supply', str(3000000 + rid[0]))
    live.require('wear_applied_in_visitor', until(lambda: re.search(rf'WEAR {key} durability .* -> ', log(1)[mark:]), 100))
    after = [live.reader(s, 'structure', rid[s]) for s in (0, 1)]
    report['after'] = after
    tolerance = max(1, before[0]['maximum'] * .02)
    check('wear_shared_in_memory', after[0]['durability'] < before[0]['durability'] * .75 and
        after[1]['durability'] < before[1]['durability'] * .75 and
        abs(after[0]['durability'] - after[1]['durability']) <= tolerance and
        all(1 <= r['durability'] <= r['maximum'] for r in after))
    report['wear_scope'] = 'controlled durability loss follows the timefall path; natural rain rate is not measured'
    check('alive', live.alive())
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
