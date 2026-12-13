#!/usr/bin/env python3
"""A watches B through the mod's own camera pushed on A's camera stack (mod spectate2: route 'stack').
The pushed camera follows 4.5 m behind B; Esc during the watch pops exactly it; a second watch ends when B
leaves range and pops it again. The stack (Player+0xe8, top entry - 0x20) is read from memory before and after.
Or, the mod's final behaviour (e573b95: no safe camera exists to push in play), the clean refusal: the watch ends at
once, input free, nothing pushed or written, camera_overridden set for the roster's map marker, the stack and the porter's
camera unchanged (outcome `refused (map marker fallback)`, a PASS; the Esc and range steps are then skipped).
SPECTATE_PROBE=1: research only, no watch. Once both copies show each other, read s0's porter camera (components with
their vtables and classes, type-id table, parent), the Player's camera at +0x180, the camera resources reachable from
the porter and the system assets, and the stack (report camera_probe), then the same with s0's pause menu open
(camera_probe_menu), and stop.
SPECTATE_PROBE=photo: the same read, then with Photo Mode open on s0 (F8, SPECTATE_PHOTO_OPEN_PAD/CLOSE_PAD override:
camera_probe_photo, with the UI page), and again after it closed (camera_probe_after_photo): is the system assets'
camera resource the same pointer, still loaded, and does Photo Mode push a camera of its own.
Between the Esc and range steps, B drawn on A as a character (lab command puppet.character, SPECTATE_CHARACTER=KEY,
default fragile_suit; 0 skips): a watch on B as Sam follows the character body when it appears, a new watch starts on the
character body, and the watch follows B back to Sam (a player shown as a character hides their Sam body: the watch must
take the character body, not refuse or end).
Usage: [SPECTATE_PROBE=1|photo] [SPECTATE_CHARACTER=KEY|0] dskit smoke spectate TAG [--dry|--plan].
"""
import math
import os
import re
import sys
import time
import traceback
from feature_smoke import entry
entry('spectate', __doc__, __file__)
from group_play_smoke import GroupRun, until
from group_play_read import follow_gap

g = GroupRun('spectate', sys.argv[1], 47973)
runtime, mods, originals = g.runtime, g.mods, g.originals
check, ds, report = g.check, g.ds, g.report
LOSS = ('target no longer visible', 'target body about to be removed', 'target body removed', 'target body changed')


def configure(c, slot):
    c.update(spectate=True)


def spectate():
    return g.status(0)['spectate']


def stopped():
    s = spectate()
    return s if not s['active'] and not s['input_held'] and not s['pushed'] else None


REFUSED = 'SPECTATE refused: camera push refused (no plain camera to copy); the game keeps its own camera'


class Refused(Exception):
    """The mod refused the watch cleanly (no camera to push): checked in refused(), the rest is skipped."""


def watch(name):
    """Start watching 202; the status once the route is chosen. A clean refusal raises Refused with the log mark; any
    other non-stack outcome is reported with the stack's entries (vtable, mode) instead of failing on camera geometry."""
    mark = len(g.log(0)); ds(0, 'cmd', 'puppet.spectate', 'spectate', '202')
    answer = until(lambda: (lambda t: 'watching' if 'SPECTATE watching 202' in t else
                            'refused' if 'SPECTATE refused: camera push refused' in t else None)(g.log(0)[mark:]), 15, .1)
    g.require(name + '_answered', answer)
    if answer == 'refused': raise Refused(mark)
    s = until(lambda: (lambda s: s if s['active'] and s['route'] else None)(spectate()), 5, .1) or spectate()
    report[name + '_status'] = s
    if s['route'] != 'stack' or s['push_refusal']:
        report['route'] = f"free fallback: {s['push_refusal'] or 'no refusal given'} (route {s['route']!r})"
        report['stack_at_refusal'] = g.read(0, 'stack')
        g.require(name + '_stack_route', False)
    return s


def stack_back(before, original):
    after = g.read(0, 'stack')
    return after, after['depth'] == before['depth'], after['top'] == int(original['entity'], 16)


def refused(mark, before, original):
    """The clean refusal (mod e573b95): every field as the mod leaves it, the stack and the porter's camera untouched."""
    time.sleep(1)   # a few game-thread ticks: nothing may have been pushed or written meanwhile
    s = spectate(); report['refused_status'] = s
    check('refused_status', not s['active'] and not s['input_held'] and s['route'] == '' and s['pushes'] == 0 and
          s['pops'] == 0 and s['writes'] == 0 and not s['pushed'] and s['push_refusal'] == 'no plain camera to copy' and
          s['camera_overridden'] and s['last_reason'] == 'no camera to push: no plain camera to copy')
    check('refused_log_line', REFUSED in g.log(0)[mark:] and 'SPECTATE watching' not in g.log(0)[mark:])
    after = g.read(0, 'stack'); report['stack_after_refusal'] = after
    check('refused_stack_unchanged', after['depth'] == before['depth'] and after['top'] == before['top'])
    camera = g.read(0, 'camera'); report['camera_after_refusal'] = camera
    check('refused_porter_camera_unchanged', camera['entity'] == original['entity'] and math.dist(camera['pos'], original['pos']) < 1.5)
    report['outcome'] = 'refused (map marker fallback)'
    for step in ('esc_result', 'range_watch_result'): report[step] = 'skipped: refused'
    report['roster_marker'] = 'skipped: not established (the roster watch needs group_roster and O held; no status field read yet)'
    check('alive', all(ds(slot, 'alive') == 'True' for slot in (0, 1)))


def follows_body(body, secs=15):
    """The watch is active on a body other than `body` (the remade one), or None."""
    return until(lambda: (lambda s: s if s['active'] and s['target_body'] and s['target_body'] != body else None)(spectate()), secs, .2)


def escape(name):
    g.require('active_before_' + name, spectate()['active'])
    ds(0, 'keys', 'tap:ESC', 'wait:300')
    g.require(name + '_releases_input', until(stopped, 10))


def character(key, before, original):
    """B drawn as character KEY on A: the watch follows the character body, starts on it, and follows B back to Sam."""
    mark = len(g.log(0))
    s = watch('char_watch'); sam_body = s['target_body']
    ds(0, 'cmd', 'puppet.character', 'character', 'all', key)
    g.require('char_spawned', until(lambda: f'CHARACTER validation {key} for player 202: ok' in g.log(0)[mark:], 60, .5))
    s = follows_body(sam_body); report['char_follow_status'] = s or spectate()
    check('char_watch_follows_character', bool(s) and 'SPECTATE body of 202 remade' in g.log(0)[mark:])
    check('char_watch_not_ended', 'SPECTATE stopped' not in g.log(0)[mark:])
    char_body = (s or {}).get('target_body')
    if s:
        rows = []
        for _ in range(10):
            cur = spectate()
            if not cur['active']: break
            rows.append(follow_gap(g.read(0, 'entity', hex(cur['camera'])), g.read(0, 'entity', hex(cur['target_body']))))   # a character body is not Sam's class
            time.sleep(.2)
        report['char_watch_geometry'] = rows
        check('char_camera_follows', sum(abs(r['distance'] - 4.5) <= .6 and r['behind'] < -3 for r in rows) >= max(1, len(rows) // 2))
    escape('char_esc')
    s = watch('char_watch_new'); report['char_watch_new_status'] = s
    check('char_watch_starts_on_character', s['active'] and s['target_body'] not in (0, sam_body))
    mark2 = len(g.log(0))
    ds(0, 'cmd', 'puppet.character', 'character', 'all', 'sam')
    g.require('char_removed', until(lambda: f'CHARACTER removed {key} for player 202' in g.log(0)[mark2:], 30, .5))
    s = follows_body(s['target_body']); report['char_back_status'] = s or spectate()
    check('char_watch_follows_back_to_sam', bool(s) and 'SPECTATE stopped' not in g.log(0)[mark2:])
    escape('char_back_esc')
    after, depth, top = stack_back(before, original); report['char_stack'] = after
    check('char_stack_depth_restored', depth); check('char_stack_top_restored', top)
    check('char_alive', all(ds(slot, 'alive') == 'True' for slot in (0, 1)))


class ProbeDone(Exception):
    """SPECTATE_PROBE=1 ends the run after the reads, without a watch."""


def probe():
    """SPECTATE_PROBE=1: memory reads only, before any watch; the pause menu is closed again before the run ends."""
    report['camera_probe'] = g.read(0, 'cameraprobe')
    check('camera_probe_read', bool(report['camera_probe'].get('porter_camera', {}).get('components') is not None))
    if os.environ.get('SPECTATE_PROBE') == 'photo':
        mark = len(g.log(0))
        ds(0, 'pad', *os.environ.get('SPECTATE_PHOTO_OPEN_PAD', 'key F8 200;wait 2000').split(';'))
        ds(0, 'cmd', 'puppet.ui', 'state')
        try: report['camera_probe_photo'] = g.read(0, 'cameraprobe')
        except Exception as error: report['camera_probe_photo'] = dict(error=str(error))
        report['photo_ui'] = re.findall(r'^UI state:.*$', g.log(0)[mark:], re.M)
        ds(0, 'pad', *os.environ.get('SPECTATE_PHOTO_CLOSE_PAD', 'key F8 200;wait 2000').split(';'))
        try: report['camera_probe_after_photo'] = g.read(0, 'cameraprobe')
        except Exception as error: report['camera_probe_after_photo'] = dict(error=str(error))
        resource = lambda key: (report.get(key) or {}).get('system_assets_camera_resource', {})
        report['system_camera_resource_same'] = resource('camera_probe').get('resource') is not None and \
            resource('camera_probe').get('resource') == resource('camera_probe_after_photo').get('resource')
    else:
        ds(0, 'keys', 'tap:ESC', 'wait:1500')
        try: report['camera_probe_menu'] = g.read(0, 'cameraprobe')
        except Exception as error: report['camera_probe_menu'] = dict(error=str(error))
        ds(0, 'keys', 'tap:ESC', 'wait:1500')
    check('alive', all(ds(slot, 'alive') == 'True' for slot in (0, 1)))


try:
    g.setup(configure); g.together()
    g.require('spectate_ready', until(lambda: spectate()['ready'], 60))
    s = spectate(); report['status_before'] = s
    if os.environ.get('SPECTATE_PROBE') in ('1', 'photo'):
        report['mode'] = 'probe'; probe(); raise ProbeDone()
    g.require('stack_ready', s['stack_ready'])
    original = g.read(0, 'camera'); report['camera_before'] = original
    before = g.read(0, 'stack'); report['stack_before'] = before
    check('porter_camera_on_top_before', before['top'] == int(original['entity'], 16))

    try: s = watch('watch')
    except Refused as r:
        refused(r.args[0], before, original); raise   # the refusal path ends here; its checks decide the verdict
    report['outcome'] = 'stack route'
    check('watch_active_input_held', s['active'] and s['input_held'] and s['target'] == 202)
    check('watch_pushed', s['route'] == 'stack' and s['pushed'] and s['push_refusal'] == '' and s['pushes'] >= 1)
    camera = s['camera']
    check('pushed_camera_differs', camera and camera != int(original['entity'], 16))
    check('status_top_is_pushed', s['stack_top'] == camera)
    during = g.read(0, 'stack'); report['stack_during'] = during
    check('stack_one_deeper', during['depth'] == before['depth'] + 1)
    check('memory_top_is_pushed', during['top'] == camera)
    observations = []
    end = time.monotonic() + 4
    while time.monotonic() < end:
        s = spectate(); row = dict(status=s)
        if not s['active']: observations.append(row); break
        row['camera'] = g.read(0, 'entity', hex(s['camera']))
        row['target'] = g.read(0, 'body', hex(s['target_body']))
        row['geometry'] = follow_gap(row['camera'], row['target'])
        observations.append(row)
        time.sleep(.1)
    report['watch_samples'] = observations
    follow = [r for r in observations if 'geometry' in r and abs(r['geometry']['distance'] - 4.5) <= .6 and r['geometry']['behind'] < -3]
    check('pushed_camera_follows', len(follow) >= max(1, len(observations) // 2))
    check('camera_not_overridden', not any(r['status']['camera_overridden'] for r in observations))
    # An Esc after the watch had already stopped opened the pause menu. Press it only while the watch is active.
    g.require('active_before_esc', spectate()['active'])
    ds(0, 'keys', 'tap:ESC', 'wait:300')
    s = until(stopped, 10); g.require('esc_releases_input', s)
    report['esc_stop'] = s
    check('esc_reason', s['last_reason'] == 'esc')
    check('esc_popped_once', s['pops'] == 1 and s['pop_skipped'] == 0)
    report['esc_stack'], depth, top = stack_back(before, original)
    check('esc_stack_depth_restored', depth); check('esc_stack_top_restored', top)
    after = g.read(0, 'camera'); report['camera_after_esc'] = after
    check('esc_restores_camera', after['entity'] == original['entity'] and math.dist(after['pos'], original['pos']) < 1.5)

    key = os.environ.get('SPECTATE_CHARACTER', 'fragile_suit')
    if key != '0': character(key, before, original)
    else: report['char_result'] = 'skipped: SPECTATE_CHARACTER=0'
    pops_before = spectate()['pops']
    # The porter's camera again: A may have sat down idle since the first read (the character stage takes a minute or two),
    # which lowers the camera by about 2 m; the range step must give back the camera as it was when that step began.
    original = g.read(0, 'camera'); report['camera_before_range'] = original
    before = g.read(0, 'stack')

    # Watch again, then send B beyond the relay's 200 m leave radius. A refusal now, after a pushed first watch, fails.
    try: s = watch('range_watch')
    except Refused: g.require('range_watch_stack_route', False)
    check('range_watch_pushed', s['pushed'] and s['stack_top'] == s['camera'])
    q = g.place(1); g.require('b_position_known', q is not None)
    ds(1, 'cmd', 'puppet.ride', 'goto', str(q[0] + 300), str(q[1]), str(q[2]))
    g.require('b_out_of_range', until(lambda: g.place(1) and g.place(0) and math.dist(g.place(1), g.place(0)) > 200, 45, 1))
    s = until(stopped, 15); g.require('range_releases_input', s)
    report['range_stop'] = s
    check('range_stopped_on_target_loss', s['last_reason'] in LOSS and not s['camera_overridden'])
    check('range_popped', s['pops'] == pops_before + 1 and s['pop_skipped'] == 0)
    report['range_stack'], depth, top = stack_back(before, original)
    check('range_stack_depth_restored', depth); check('range_stack_top_restored', top)
    restored = g.read(0, 'camera'); report['camera_after_range'] = restored
    check('range_restores_camera', restored['entity'] == original['entity'] and math.dist(restored['pos'], original['pos']) < 1.5)
    check('alive', all(ds(slot, 'alive') == 'True' for slot in (0, 1)))
except (ProbeDone, Refused):
    pass
except BaseException:
    g.ok = False; report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    sys.exit(g.finish())
