#!/usr/bin/env python3
"""Two real copies: Photo Mode holds bodies for 15 s; B's fatal fall collapses,
lies, hides and respawns on A. Game-free authoring; live assumptions in README.
Usage: dskit smoke deathphoto TAG [--dry|--plan].
"""
import json
import math
import os
import re
import sys
import time
import traceback
from feature_smoke import entry
entry('deathphoto', __doc__, __file__)
from group_play_smoke import GroupRun, until

g = GroupRun('deathphoto', sys.argv[1], 47971)
runtime, mods, originals = g.runtime, g.mods, g.originals
check, ds, report = g.check, g.ds, g.report


def configure(c, slot):
    c.update(others_death_pose=True, partner_poses=True, others_gear=True, others_carry=4)


def body_entity():
    bodies = re.findall(r'OTHERS BODY own body (0x[0-9a-f]+) made and parked', g.log(0))
    if not bodies: raise AssertionError('no shown visitor body address')
    return bodies[-1]  # only one other player in this fresh server


def samples(path):
    return [json.loads(line) for line in path.read_text().split('\n')[1:-1] if line.strip()]


try:
    g.setup(configure); g.together()
    entity = body_entity()
    report['body_before_photo'] = g.read(0, 'body', entity)
    before = g.status(0)
    base_removes = before['others']['removes']   # a load screen during setup may remove and remake the body once
    report['removes_before_photo'] = base_removes
    marks = [len(g.log(s)) for s in (0, 1)]
    # Default PC Photo Mode shortcut is F8; override only the actual input recipe.
    ds(0, 'pad', *os.environ.get('DEATHPHOTO_OPEN_PAD', 'key F8 200;wait 1000').split(';'))
    g.require('photo_freezing_logged', until(lambda: re.search(r'PHOTO mode on: freezing [1-9]\d* other bodies', g.log(0)[marks[0]:]), 15))
    photo_start = time.monotonic(); ds(0, 'cmd', 'puppet.ui', 'state')
    paused = g.status(0); report['photo_enter'] = paused
    g.require('photo_paused', paused['photo_mode']['paused'] and paused['photo_mode']['frozen'] >= 1)
    held = []
    while time.monotonic() - photo_start < 15:
        held.append(dict(status=g.status(0), body=g.read(0, 'body', entity)))
        time.sleep(1)
    report['photo_held_seconds'] = time.monotonic() - photo_start
    report['photo_samples'] = held
    g.require('photo_held_15s', report['photo_held_seconds'] >= 15 and bool(held))
    g.require('photo_kept_visible', all(row['body']['flags'] & 2 and row['status']['photo_mode']['paused']
                                    and row['status']['others']['shown'] == 1 and row['status']['others']['removes'] == base_removes for row in held))
    g.require('photo_body_stays_posed', all(math.dist(row['body']['pos'], held[0]['body']['pos']) < .1 for row in held))
    ds(0, 'pad', *os.environ.get('DEATHPHOTO_CLOSE_PAD', 'key F8 200;wait 500').split(';'))
    g.require('photo_resuming_logged', until(lambda: 'PHOTO mode off: resuming other bodies' in g.log(0)[marks[0]:], 15))
    g.require('photo_resumed', until(lambda: not g.status(0)['photo_mode']['paused'] and not g.status(0)['photo_mode']['grace'], 15))
    after = g.status(0); report['photo_exit'] = after
    check('photo_counter_advanced', after['photo_mode']['pauses'] > before['photo_mode']['pauses'])
    check('photo_no_body_removes', after['others']['removes'] == base_removes)
    check('photo_no_leave', all(not re.search(r'OTHERS player \d+ left|relay went away|\bLEAVE\b', g.log(s)[marks[s]:]) for s in (0, 1)))
    ds(0, 'cmd', 'puppet.ui', 'state')
    report['photo_ui'] = re.findall(r'^UI state:.*$', g.log(0)[marks[0]:], re.M)
    check('photo_page_16_read', any('page=16:' in line for line in report['photo_ui']))
    report['photo_event_during'] = paused['event']
    # Keep A close on level ground; B takes a real fatal fall. No Down flag is injected.
    # This recipe needs its first live confirmation; no synthetic death counts as success.
    death_mark = len(g.log(0)); baseline = g.status(0)['death_pose']
    q = g.place(1); g.require('b_position_known', q is not None)
    with g.watch(0, 'watchbody', 240, entity) as watch:
        ds(1, 'cmd', 'puppet.ride', 'place', str(q[0]), str(q[1]), str(q[2] + 80), '0')
        g.require('death_lying_logged', until(lambda: re.search(r'DEATH player 202 lying', g.log(0)[death_mark:]), 90, .2))
        report['b_dead'] = runtime.reader(1, 'groupstate.py', 'vitals')
        check('b_dead_in_process', report['b_dead']['dead'])
        # Seam recovery is ordinary game input; fail if it does not return to play.
        ds(1, 'pad', *os.environ.get('DEATHPHOTO_REVIVE_PAD', 'key LMB 5000;wait 1000').split(';'))
        g.require('death_alive_logged', until(lambda: 'DEATH player 202 alive' in g.log(0)[death_mark:], 120, .5))
        observed = samples(watch)
        report['death_body_samples'] = observed
        check('collapse_body_flags', any(row['flags'] & 2 and row['Is_Dead'] and not row['Temporary_Bool0'] for row in observed))
        check('lying_body_flags', any(row['flags'] & 2 and row['Is_Dead'] and row['Temporary_Bool0'] for row in observed))
        check('respawn_body_hidden', any(not row['flags'] & 2 for row in observed[1:]))
    final = g.read(0, 'body', entity); report['body_after_respawn'] = final
    check('alive_body_flags', bool(final['flags'] & 2) and not final['Is_Dead'] and not final['Temporary_Bool0'])
    text = g.log(0)[death_mark:]; stages = ['collapsing', 'lying', 'respawning', 'alive']
    order = [text.find('DEATH player 202 ' + stage) for stage in stages]
    report['death_lines'] = re.findall(r'^DEATH.*$', text, re.M)
    check('death_stages_in_order', min(order) >= 0 and order == sorted(order))
    final_status = g.status(0)['death_pose']; report['death_pose'] = final_status
    check('death_pose_counters', final_status['on'] and final_status['collapses'] > baseline['collapses'] and final_status['respawns'] > baseline['respawns'])
    check('alive', all(ds(s, 'alive') == 'True' for s in (0, 1)))
except BaseException:
    g.ok = False; report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    sys.exit(g.finish())
