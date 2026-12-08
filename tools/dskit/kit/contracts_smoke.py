#!/usr/bin/env python3
"""Server-only strand contract smoke: the static menu path is unknown; no menu claim is made.

Usage: contracts_smoke.py TAG [--dry|--plan].
See README's group feature batch for PASS conditions and first-run assumptions.
"""
from feature_smoke import entry
entry('contracts', __doc__, __file__)
import re
import time
import traceback
from group_live import Live, until, level_key

live = Live('contracts', __import__('sys').argv[1], 47985)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log

def configure(c, slot):
    c.update(strand_notices=True)

try:
    live.setup(configure)
    report['scope'] = 'server API only; game menu path skipped because it is not established statically'
    live.skip('game_menu', 'no established strand-contract menu navigation for this baseline')
    live.gateway(0, 'setStrand', {'add': [live.ids[1]], 'del': []})
    relations = live.gateway(0, 'getRelationships', {'uid': live.ids[0]})
    check('relationships_lists_B', [r['uid'] for r in relations['strand']] == [live.ids[1]])
    contracts = live.http('GET', '/coop/contracts?player=hostsam')
    check('contracts_lists_B', contracts['on'] and [r['id'] for r in contracts['contracts']] == [live.ids[1]])
    check('trace_has_calls', until(lambda: all(call in live.trace() for call in ('/setStrand', '/getRelationships')), 10))
    report['contract_count'] = len(contracts['contracts'])
    check('alive', live.alive())
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
