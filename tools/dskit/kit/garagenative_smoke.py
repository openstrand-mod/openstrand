#!/usr/bin/env python3
"""The game's own native garage store/retrieve on one cold, disposable ep3-28h copy.

The terminal's `Garage` row opens the `Vehicle` sub-page, whose row labels are not pinned. This smoke is the live entry
point of the bounded recipe in garage_native.py: it owns the launch, the configuration and the standard ending, and
runs the recipe's store/retrieve stages against the copy. Each before/after capture is read-only, in the copy's native
Windows Python through garage_read.py (garage_accept's parking-manager and census reads).

Usage: dskit smoke garagenative TAG [--dry|--plan].

Stages:
  discover  no GARAGE_NATIVE_STORE_LABEL: walk the terminal to the `Vehicle` sub-page and read its rows only, with no
            selection. The rows it saw are recorded in `discovery.vehicle_rows` and the run ends as a documented skip,
            so the labels can be chosen from them and the run repeated.
  store     with GARAGE_NATIVE_STORE_LABEL (and optional GARAGE_NATIVE_STORE_CONFIRM): select the exact row, close the
            terminal and require the lift -> declared-storing receipt for the same truck.
  retrieve  with GARAGE_NATIVE_RETRIEVE_LABEL (and optional GARAGE_NATIVE_RETRIEVE_CONFIRM): the same guarded walk back,
            requiring the storing -> lift receipt. The run passes only when both exact receipts pass.

The run is cold and disposable (never a warm session) and uses one copy, s0, on baseline ep3-28h. The recipe never calls
the native store export 0x2d6eea0 and never writes game memory. The ending is the kit's standard one: stop by identity,
restore the config, compare the real saves (a warning only), verify the copy and put it back on ep1.

Game-free: `--dry` prints the plan. Tests: tools/dskit/tests/test_garagenative_smoke.py.
"""
import json
import sys
import time
import traceback

import garage_native as gn

NAME = 'garagenative'
PORT = 48086
STAGES = ('discover', 'store', 'retrieve')
END = ['stop s0 by identity', 'restore its mod.json', 'compare the real saves (a warning only)',
       'verify s0', 'put s0 back on ep1']


def configure(c, slot=0):
    """s0's config for one native copy: the game thread and the lab commands, and nothing that needs a server.
    The copy's own session and nickname are kept; every group and online key is left out, not turned off, so no
    leftover launcher key can make the mod refuse the run."""
    session = c.get('session') or 305419896
    nickname = c.get('nickname') or 'Sam'
    # The executable pin and the discovery settings stay: the mod refuses a config without discovery_sha256
    # (MOD_CONFIG_REFUSED, the game exits at once; the first live run did exactly that).
    kept = {k: v for k, v in c.items() if k == 'discovery' or k.startswith('discovery_')}
    c.clear()
    c.update(kept)
    c.update(slot=slot, provider='game', session=session, nickname=nickname, logging=True, required=True,
             game_thread=True, puppet_probe=True, virtual_pad=True, auto_continue=True)   # unattended load of the save


def plan_extra():
    """The labels and the discovery rule from the environment: --dry is game-free and names what a run will do."""
    try:
        settings = gn.recipe_settings()
        actions = {stage: dict(label=settings[stage + '_label'], confirm=settings[stage + '_confirm'],
                               pinned=gn.labels_pinned(settings, stage)) for stage in ('store', 'retrieve')}
        label_error = None
    except ValueError as error:
        actions, label_error = None, str(error)
    return dict(
        copies=gn.COPIES, cold=gn.COLD, baseline=gn.BASELINE, slots=dict(gn.SLOTS), stages=list(STAGES),
        actions=actions, label_error=label_error,
        env=dict(store_label='GARAGE_NATIVE_STORE_LABEL', store_confirm='GARAGE_NATIVE_STORE_CONFIRM',
                 retrieve_label='GARAGE_NATIVE_RETRIEVE_LABEL', retrieve_confirm='GARAGE_NATIVE_RETRIEVE_CONFIRM'),
        discovery=('with no GARAGE_NATIVE_STORE_LABEL the Vehicle sub-page is read only: every focused row is recorded '
                   'in discovery.vehicle_rows and the run ends as a documented skip'),
        pass_requires='store and retrieve both pass the exact garage_accept receipts',
        native_garage=dict(recipe='garage_native.py', receipt='garage_accept.py', baseline=gn.BASELINE,
                           terminal=gn.TERMINAL['name'], garage_row=gn.GARAGE_ROW['label'],
                           vehicle_menu=gn.VEHICLE_MENU['menu']),
        ending=list(END))


def stage_report(result):
    """A bounded report of one recipe stage: its receipt and flow, not the full census captures."""
    evidence = result.get('evidence') or {}
    receipt = result.get('receipt') or {}
    flow = result.get('flow') or {}
    return dict(
        stage=result.get('stage'), status=result.get('status'), kind=result.get('kind'), why=result.get('why'),
        receipt={key: receipt.get(key) for key in ('status', 'kind', 'expect', 'comparison', 'identity',
                                                   'census_match', 'why', 'reason', 'before', 'after')},
        flow={key: flow.get(key) for key in ('status', 'kind', 'why', 'selected_label', 'identity', 'scrolls',
                                             'aborted', 'rows', 'dialogs')},
        native_identity=evidence.get('native_identity'),
        garage_before=evidence.get('garage_before'), garage_timeline=(evidence.get('garage_timeline') or [])[-40:],
        garage_rows=[row.get('text') for row in (evidence.get('menu') or {}).get('rows') or []],
        vehicle_rows=(evidence.get('vehicle') or {}).get('rows') or [])


def run_recipe(live, slot, capture, settings, report, receipt_timeout=20.0):
    """Run the garage recipe on LIVE's SLOT copy: read-only discovery when no store label is pinned, else store then
    retrieve. It passes only when both exact receipts pass; no labels is a documented skip with the rows recorded."""
    if not gn.labels_pinned(settings, 'store'):
        result = gn.run_stage(live, slot, 'store', capture, settings, receipt_timeout)
        report['discovery'] = stage_report(result)
        report['mode'], report['outcome'] = 'discovery', 'skipped'
        live.skip('store', 'GARAGE_NATIVE_STORE_LABEL is not set: the Vehicle sub-page was read only and its rows are '
                           'in discovery.vehicle_rows; rerun with the labels')
        live.skip('retrieve', 'no label is pinned, so no native selection was made in the Vehicle sub-page')
        return dict(mode='discovery', status='skip', discovery=report['discovery'])
    report['mode'] = 'labels'
    store = gn.store(live, slot, capture, settings, receipt_timeout)
    report['store'] = stage_report(store)
    if not live.check('store_pass', store.get('status') == 'pass'):
        report['outcome'] = store.get('status') or 'fail'
        return dict(mode='labels', status=report['outcome'], store=report['store'])
    if not gn.labels_pinned(settings, 'retrieve'):
        report['outcome'] = 'skipped'
        live.skip('retrieve', 'GARAGE_NATIVE_RETRIEVE_LABEL is not set: the store receipt passed, but the run needs '
                              'both receipts to pass')
        return dict(mode='labels', status='skip', store=report['store'])
    retrieve = gn.retrieve(live, slot, capture, settings, receipt_timeout)
    report['retrieve'] = stage_report(retrieve)
    live.check('retrieve_pass', retrieve.get('status') == 'pass')
    accepted = store.get('status') == 'pass' and retrieve.get('status') == 'pass'
    live.check('acceptance_pass', accepted)
    report['outcome'] = 'pass' if accepted else (retrieve.get('status') or 'fail')
    return dict(mode='labels', status=report['outcome'], store=report['store'], retrieve=report['retrieve'])


def main():
    from feature_smoke import entry
    entry(NAME, __doc__, __file__, extra=plan_extra)
    from group_live import Live   # after entry() has handled --dry: this imports the kit's settings
    live = Live(NAME, sys.argv[1], PORT, slots=(0,))
    if live.warm:
        raise SystemExit(f'{NAME}: run it cold: a warm session is not accepted (the garage acceptance is cold only)')
    runtime, mods, originals = live.runtime, live.mods, live.originals
    check, report = live.check, live.report
    started = time.monotonic()
    try:
        live.savebase(('ep3-28h',))
        config = json.loads(originals[0])
        configure(config, 0)
        temp = mods[0].with_suffix('.tmp')
        temp.write_text(json.dumps(config))
        temp.replace(mods[0])
        live.ds(0, 'launch')
        check('in_world_s0', 'AUTO in game' in (live.ds(0, 'wait', 'AUTO in game', '240') or ''))
        if not report['in_world_s0']:
            raise SystemExit('s0 did not reach the world')
        settings = gn.recipe_settings()
        report['settings'] = dict(slot=0, baseline=settings['baseline'], cold=settings['cold'],
                                  store_label=settings['store_label'], store_confirm=settings['store_confirm'],
                                  retrieve_label=settings['retrieve_label'],
                                  retrieve_confirm=settings['retrieve_confirm'])

        def capture(slot):
            return runtime.reader(slot, 'garage_read.py')   # the native Windows Python reads the process, read-only

        report['result'] = run_recipe(live, 0, capture, settings, report)
        check('alive', live.ds(0, 'alive') == 'True')
    except SystemExit:
        live.ok = False
        report['error'] = 'stopped: ' + (traceback.format_exc(limit=1) or 'SystemExit')
    except (Exception, KeyboardInterrupt):
        live.ok = False
        report['error'] = traceback.format_exc()[-1200:]
    finally:
        runtime.cleanup(mods, originals, check)
        report['seconds'] = round(time.monotonic() - started, 1)
        live.finish()


if __name__ == '__main__':
    main()
