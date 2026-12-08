#!/usr/bin/env python3
"""The rescue smoke's capture recipe, with bounded native struggle progress instead of blood.
One N within 3 m assists once; a second inside 10 s adds nothing. Native release
(Is_Drag clear, invalid drag handle, no voidout) is observed, never required.
Usage: dskit smoke pullfree TAG [--dry|--plan].
PULLFREE_PROBE=1: no assist at all; the same capture recipe, then a read-only 0.2 s probe of every derived struggle
chain (group_play_read.py watchprobe) through each catch, with s0's input held idle so the catch runs its course.
"""
import json
import math
import os
import re
import sys
import time
import traceback
from feature_smoke import entry
PROBE = os.environ.get('PULLFREE_PROBE') == '1'
PROBE_SECONDS = float(os.environ.get('PULLFREE_PROBE_SECONDS', '150'))  # past the drag's 120 s native timeout
PROBE_CATCHES = int(os.environ.get('PULLFREE_PROBE_CATCHES', '2'))
PROBE_PERIOD = float(os.environ.get('PULLFREE_PROBE_PERIOD', '0.2'))


def probe_plan():
    return dict(probe_mode=dict(enabled=PROBE, env='PULLFREE_PROBE=1', seconds_per_catch=PROBE_SECONDS,
                                catches=PROBE_CATCHES, period_s=PROBE_PERIOD, watch='group_play_read.py watchprobe',
                                config='group_pull_free and group_rescue off; no N pressed, s0 idle after the catch'))


entry('pullfree', __doc__, __file__, extra=probe_plan)
from group_play_smoke import GroupRun, until

g = GroupRun('pullfree', sys.argv[1], 47975)
runtime, mods, originals = g.runtime, g.mods, g.originals
check, ds, report = g.check, g.ds, g.report
PROGRESS = re.compile(r'PULL progress from Visiting Sam: ([\d.eE+-]+) -> ([\d.eE+-]+) of ([\d.eE+-]+)')


def configure(c, slot):
    # No fallback transfusion: this main-path smoke tests the assist itself. The probe writes nothing to the game.
    c.update(group_pull_free=not PROBE, group_rescue=False)


def rows(path):
    # Writer flushes a line at a time; an in-progress final line is not a sample.
    return [json.loads(line) for line in path.read_text().split('\n')[1:-1] if line]


def help_caught(watch):
    eligible = until(lambda: next((r for r in reversed(rows(watch)) if r.get('eligible') and
                                  r['vitals']['caught'] and not r['vitals']['dead']), None), 8, .1)
    history = rows(watch)
    # The mod's mod_status has only counters for this (group_pull_free: asked, received, helped), no struggle state, so
    # the memory watch is the one source. Rows of the caught window are kept either way.
    report['struggle_caught_rows'] = [r for r in history if r.get('vitals', {}).get('caught')][-12:]
    report['struggle_error_kinds'] = sorted({r['error'] for r in history if 'error' in r})
    g.require('caught_eligible_in_memory', eligible)
    report['struggle_before'] = eligible
    a, b = g.place(0), g.place(1)
    g.require('positions_known', a is not None and b is not None)
    if math.dist(a, b) >= 3:
        ds(1, 'cmd', 'puppet.ride', 'goto', str(a[0] + 1.5), str(a[1]), str(a[2]))
        g.require('helper_arrived', until(lambda: g.place(0) and g.place(1) and math.dist(g.place(0), g.place(1)) < 3, 5, .2))
    report['help_distance_m'] = math.dist(g.place(0), g.place(1))
    g.require('helper_within_3m', report['help_distance_m'] < 3)
    marks = [len(g.log(s)) for s in (0, 1)]
    first_at = time.monotonic()
    ds(1, 'pad', 'key N 150', 'wait 200')
    match = until(lambda: PROGRESS.search(g.log(0)[marks[0]:]), 4, .1)
    g.require('progress_from_helper_logged', match)
    start, finish, threshold = map(float, match.groups())
    report['progress_line'] = match.group(0)
    check('progress_float_up_bounded', 0 <= start < finish <= threshold and finish - start <= threshold * .25 + .001)
    # Native kicks can also raise progress later. Match the immediate write in
    # the fast memory watch, and compare blood only around that write.
    def write_seen():
        history = rows(watch)
        for i, row in enumerate(history[1:], 1):
            previous = history[i - 1]
            if 'progress' not in previous or 'progress' not in row: continue
            if abs(previous['progress'] - start) < .002 and abs(row['progress'] - finish) < .002:
                return previous, row
        return None
    observed = until(write_seen, 2, .1)
    g.require('progress_in_process_memory', observed)
    before, after = observed; report['struggle_write_samples'] = observed
    cap = min(before['kick'] * before['scale'], before['threshold'] * .25)
    check('progress_at_most_native_cap', finish - start <= cap + .002 and abs(threshold - before['threshold']) < .002)
    check('receiver_no_blood_change', abs(after['blood']['value'] - before['blood']['value']) < .01)
    # Past the helper's 3 s key cooldown, inside the receiver's 10 s window.
    time.sleep(max(0, 4 - (time.monotonic() - first_at)))
    second_at = time.monotonic()
    g.require('second_press_inside_10s', 3 <= second_at - first_at < 9)
    second_mark = len(g.log(0))
    ds(1, 'pad', 'key N 150', 'wait 200')
    # The second press may be refused by the receiver (logged on s0) or held back by the helper's own side
    # (s1 sent only one offer, s0 logged nothing): either way it must add no assist.
    time.sleep(4)
    refused = re.search(r'PULL from Visiting Sam refused: (one transfusion every 10 s|no active struggle)', g.log(0)[second_mark:])
    offers = len(re.findall(r'^PULL offered to ', g.log(1)[marks[1]:], re.M))
    report['second_press_result'] = 'refused by the receiver' if refused else f'not sent by the helper ({offers} offer(s) in all)' if offers == 1 else 'sent again'
    check('second_press_refused', bool(refused) or offers == 1)
    check('second_adds_no_assist', len(PROGRESS.findall(g.log(0)[marks[0]:])) == 1)
    check('no_blood_transfer', all('RESCUE blood from ' not in g.log(s)[marks[s]:] and
                                 'RESCUE blood given to ' not in g.log(s)[marks[s]:] for s in (0, 1)))
    # Normal release may not happen from one bounded kick. Never force a flag,
    # phase, drag attachment or catcher outcome just to make this green.
    native = until(lambda: next((r for r in reversed(rows(watch)) if 'vitals' in r and
                                not r['vitals']['caught'] and not r['vitals']['dead'] and
                                r.get('handle') == 0x1fffff), None), 120, 1)
    report['release_result'] = 'observed: Is_Drag/Caught clear and native handle invalid' if native else 'skipped: native release not observed within 120 s; one assist proves progress only'
    report['release_sample'] = native
    history = rows(watch); report['struggle_samples'] = history
    report['release_phases_seen'] = sorted({r['phase'] for r in history if 'phase' in r})
    report['voidout_observed'] = bool(re.search(r'VOIDOUT .*crater|voidout.*detected|VITALS known=1 dead=1', g.log(0)[marks[0]:], re.I))
    if native and report['voidout_observed']:
        report['release_result'] = 'skipped: death/voidout observed; not evidence of a clean native release'
    report['optional_far_press'] = 'skipped: main path only'


def probe_summary(rows):
    """What a catch's probe rows settle: which chain links held, the drag state's sub-states, phases and progress."""
    hot = [r for r in rows if r.get('hot') and 'error' not in r]
    caught = [r for r in hot if (r.get('vitals') or {}).get('caught')]
    t = [r['t'] for r in hot if r.get('t')]
    states = [s for r in hot for s in (r.get('states') or {}).values() if s]
    return dict(
        rows=len(rows), hot_rows=len(hot), caught_rows=len(caught),
        caught_seconds=round((caught[-1]['observed_ms'] - caught[0]['observed_ms']) / 1000, 1) if caught else 0,
        controls_seen=sorted({json.dumps(r['controls'], sort_keys=True) for r in hot if r.get('controls')})[:12],
        entity_vt=sorted({str(r.get('entity_vt')) for r in hot}), controller_vt=sorted({str(r.get('controller_vt')) for r in hot}),
        inventory_vt=sorted({str(r.get('inventory_vt')) for r in hot}),
        inventory_800_900_vts=sorted({str(e[2]) for r in hot for e in r.get('inventory_800_900') or []})[:20],
        state_candidates=sorted({json.dumps(s, sort_keys=True) for s in states})[:8],
        active_slots=sorted({json.dumps(r['active_slots']) for r in hot if r.get('active_slots') is not None})[:16],
        drag_links=sorted({(x.get('vt_ok'), x.get('t28_is_controller'), x.get('t30_is_entity'), x.get('t38_is_params')) for x in t}),
        substates=sorted({(x['flags'], x['current'], x['requested'], x['phase'], x['routine']) for x in t}),
        progress=[min((x['progress'] for x in t), default=None), max((x['progress'] for x in t), default=None)],
        threshold=sorted({x['threshold'] for x in t if x.get('threshold') is not None})[:4],
        elapsed_max=max((x['elapsed'] for x in t), default=None),
        handles=sorted({x['handle'] for x in t if x.get('handle') is not None})[:6],
        errors=sorted({k for r in rows for k in (r.get('errors') or {})} | {r['error'] for r in rows if 'error' in r}))


def probe_caught(watch, catch):
    """s0 is caught: hold its input idle (the walker's running pad script is replaced by a wait), press nothing on
    either copy, and keep the 0.2 s probe running until the catch has been over for 5 s or PROBE_SECONDS pass."""
    first = len(rows(watch)); ds(0, 'pad', 'wait 1000')
    started = time.monotonic(); free_since = None; dead = False
    while time.monotonic() - started < PROBE_SECONDS:
        time.sleep(1)
        last = next((r for r in reversed(rows(watch)) if r.get('vitals')), None)
        if last and last['vitals']['dead']: dead = True; break
        if last and not last['vitals']['caught']:
            free_since = free_since or time.monotonic()
            if time.monotonic() - free_since >= 5: break
        else: free_since = None
    time.sleep(1)
    window = rows(watch)[first:]
    summary = probe_summary(window); summary.update(catch=catch, dead=dead, probe_seconds=round(time.monotonic() - started, 1))
    report.setdefault('probe_catches', []).append(summary)
    report.setdefault('probe_samples', []).append([r for r in window if r.get('hot')][:20])
    return summary


def probe_run():
    catch_seconds = int(os.environ.get('PULLFREE_CATCH_SECONDS', '600'))
    with g.watch(0, 'watchprobe', min(3600, PROBE_CATCHES * (catch_seconds + PROBE_SECONDS + 60) + 300), PROBE_PERIOD) as watch:
        for catch in range(PROBE_CATCHES):
            summary = g.catch(lambda: probe_caught(watch, catch))
            if summary['dead']: break
            # The next walk starts only once the probe sees s0 free again.
            until(lambda: next((not r['vitals']['caught'] for r in reversed(rows(watch)) if r.get('vitals')), False), 30, 1)
    g.require('probe_rows_while_caught', any(c['caught_rows'] for c in report['probe_catches']))
    check('probe_state_resolved', any(json.loads(s).get('vt') == '0x3d82348' for c in report['probe_catches'] for s in c['state_candidates']))
    check('probe_drag_state_read', any(c['substates'] for c in report['probe_catches']))


def assist_run():
    g.require('pull_path_found', until(lambda: all('PULL struggle path found' in g.log(s) for s in (0, 1)), 90, 2))
    donor_before = runtime.reader(1, 'groupstate.py', 'blood')
    # The struggle watch runs through the whole catch (rescue_smoke's recipe in GroupRun.catch, up to 600 s; caught at
    # 208 s). A watch started only once VITALS said caught missed it: s0 was caught for a few seconds only (as in the rescue smoke, where the
    # memory read after the catch already said free) and the late watch saw only `invalid memory read`.
    with g.watch(0, 'watchstruggle', int(os.environ.get('PULLFREE_CATCH_SECONDS', '600')) + 300) as watch:
        g.catch(lambda: help_caught(watch))
    donor_after = runtime.reader(1, 'groupstate.py', 'blood')
    report['helper_blood'] = [donor_before, donor_after]
    check('helper_no_blood_change', abs(donor_after['value'] - donor_before['value']) < .01)
    report['pull_counters'] = [g.status(s)['group_pull_free'] for s in (0, 1)]
    check('pull_received_once', report['pull_counters'][0]['received'] == 1)
    check('helper_acknowledged', report['pull_counters'][1]['helped'] == 1)
    check('alive', all(ds(s, 'alive') == 'True' for s in (0, 1)))


try:
    g.setup(configure)
    if PROBE: probe_run()
    else: assist_run()
except BaseException:
    g.ok = False; report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    sys.exit(g.finish())
