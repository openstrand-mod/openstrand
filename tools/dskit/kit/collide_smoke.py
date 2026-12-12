#!/usr/bin/env python3
"""Other players' bodies stop the porter: the keeper height and no Climb, and no capsule left behind (others_collision).

Usage: collide_smoke.py TAG [--dry|--plan].

Two group-play copies (ep3-28h) with `others_collision` on the standard group setup. They are put face to face on the
open ground the handover smoke uses (1058,410,143.63 and 2 m west of it, `puppet.ride place`), where the mod attaches a
capsule to the other player's body.

PASS:
 1. Both games draw the other and report `collision.on`, one capsule `in_world`, and a `COLLIDE player N on: the body
    blocks the porter` row. The status reports the mover resource the capsule was configured with: `standing_m` at least
    3.2 m (the partner's measured hop-only height, so the game offers no Climb) and a real `radius_m`. The log's copy line
    names the same height.
 2. No Climb: s0 walks into s1 with a pad.script W leg and a jump (`key W+SPACE`). The porter's height (the entity pose,
    +0xc8 z) never rises more than 1.4 m above where he started (the jump's own apex stays below it; a 1.65 m body would
    be climbed and a 2.6 m top jump-grabbed), he settles back within 0.5 m, and he never comes nearer than 0.6 m across
    the ground (if the capsule were missing he would pass through him).
 3. No pillar: s1 is moved 13 m away (`puppet.ride place`). s0's status says no capsule `in_world` and the log says
    `off: the body is not near`; s0 then walks across the old place (walkto.py, a pad.script W with mouse turns) and
    reaches within 0.8 m of a point 2 m past it.

 4. Cold run only: reattach the nearby capsule, stop the tracked guest, then check the host removes the capsule
    before the body goes and can walk across the old position. A warm run leaves both copies running.

Opt-in vehicle entry (`COLLIDE_VEHICLE=1`): before the body leaves, s0 spawns a debug-menu truck
(`puppet.menu run vehicles.truck 8 0 1`, the vehdrive/vehfollow recipe), s1 stands 2 m outside the left door so its
capsule is in the world beside the truck, and s0 is placed at the door and boards with the game's own F. It proves
the truck has a body, the partner capsule is still `in_world`, s0 reaches `RIDE local kind=2`, and s1 is still shown,
then dismounts so the later stages run unchanged. Ladder use is not covered: `ep3-28h` carries no ladder and the
ladder checkpoints (story-09b) are in the Eastern Region, outside this group-play area; a same-region checkpoint with
ladders in the pack (or a validated `construct` ladder plus a climb pad) is needed.
"""
from feature_smoke import entry
entry('collide', __doc__, __file__)
import json
import math
import os
import re
import subprocess
import sys
import time
import traceback
from group_live import Live, until
from kitinput import scripted

live = Live('collide', sys.argv[1], 48024)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log

BASE = (1058.0, 410.0, 143.63)   # handover_smoke's face-to-face place on open ground
BODY = (1056.0, 410.0, 143.63)
APPROACH = (1057.5, 410.0, 143.63)
FAR = (1069.0, 410.0, 143.63)
CROSS = (1054.0, 410.0, 143.63)
VEHICLE = os.environ.get('COLLIDE_VEHICLE', '0').strip().lower() not in ('', '0', 'off', 'false', 'no')
VEHICLE_WAIT_S = 35


class VehicleOnly(Exception):
    """The truck stage is done and nothing after it is judged in this run."""


VEHICLE_AT = (1145.0, 295.0, 165.0)   # vehdrive_smoke's open ground, where the debug-menu truck is known to board
VEHICLE_AWAY = (1185.0, 295.0, 165.0)   # the partner out of the truck's way for the control


def configure(c, slot):
    c.update(others_collision=True)
    if VEHICLE and slot == 0:
        # The debug-menu truck recipe (vehdrive/vehfollow): s0 spawns and boards; s1 is the body next to it.
        c.update(debug_menu=True)


def status(slot):
    r = runtime.run(slot)
    return runtime.reader(slot, 'group_play_read.py', 'status', f"{r['created']:x}")['status']


def collision(slot):
    return status(slot).get('collision', {})


def where(slot):
    return runtime.reader(slot, 'vehicles2_read.py', 'rider')['pos']


def place(slot, at, heading):
    ds(slot, 'cmd', 'puppet.ride', 'place', *(f'{v:.2f}' for v in at), f'{heading:g}')
    time.sleep(2)


def travel(slot, at):
    """puppet.ride goto, asked again while the game refuses it (a game event); True when the log says done."""
    for _ in range(6):
        mark = len(log(slot))
        ds(slot, 'cmd', 'puppet.ride', 'goto', *(f'{v:.2f}' for v in at))
        answer = until(lambda: re.search(r'^RIDE goto (done|refused)', log(slot)[mark:], re.M), 10, 0.5)
        if answer and answer.group(1) == 'done':
            return True
        time.sleep(5)
    return False


def walk(slot, at, tolerance=0.5, face=None):
    """walkto.py: turns the camera with mouse steps and walks with a pad.script W leg; returns its JSON line."""
    args = [sys.executable, '-B', str(live.tools / 'walkto.py'), str(slot), runtime.active[slot],
            f'{at[0]:.2f}', f'{at[1]:.2f}', str(tolerance)] + ([str(face)] if face is not None else [])
    r = subprocess.run(args, capture_output=True, text=True, timeout=240)
    try:
        return json.loads(r.stdout.strip().splitlines()[-1])
    except (ValueError, IndexError):
        return dict(distance=None, stdout=r.stdout[-300:], stderr=r.stderr[-300:])


def face_body(slot, target, gain):
    """Align the camera's forward row. Holding W follows the camera, even when the porter faces the body."""
    here = where(slot)
    desired = math.degrees(math.atan2(target[0] - here[0], target[1] - here[1]))

    def error():
        rows = runtime.reader(slot, 'group_play_read.py', 'camera')['rot']
        heading = math.degrees(math.atan2(rows[3], rows[4]))
        return (desired - heading + 180) % 360 - 180

    remaining = error()
    for _ in range(6):
        if abs(remaining) <= 12:
            break
        moved = remaining * gain
        live.pad_done(slot, scripted([f'look:{round(moved)}:0', 'wait:300']))
        next_error = error()
        turned = (remaining - next_error + 180) % 360 - 180
        if abs(turned) > 5:
            gain = max(4, min(25, abs(moved / turned))) * (1 if moved * turned > 0 else -1)
        remaining = next_error
    return remaining


try:
    live.setup(configure)
    mark0 = len(log(0))
    for slot, at, heading in ((0, BASE, 180), (1, BODY, 0)):
        place(slot, at, heading)
    time.sleep(3)
    states = {s: status(s) for s in (0, 1)}
    report['status_after_place'] = {str(s): {'others': st.get('others'), 'collision': st.get('collision')} for s, st in states.items()}
    check('both_show_the_other', all((st.get('others') or {}).get('shown') == 1 for st in states.values()))
    check('collision_on_both', all(collision(s).get('on') for s in (0, 1)))
    check('capsule_in_world_both', all(collision(s).get('in_world', 0) >= 1 for s in (0, 1)))
    height = collision(0).get('standing_m', 0)
    radius = collision(0).get('radius_m', 0)
    report['keeper'] = dict(standing_m=height, radius_m=radius)
    check('keeper_height_above_climb', 3.2 <= height <= 4.05)
    check('keeper_radius_real', 0.1 <= radius <= 1.0)
    copy = re.search(r'^COLLIDE a copy of the porter\'s mover resource with standing height ([\d.]+) m', log(0), re.M)
    report['copy_line'] = copy.group(0) if copy else None
    check('copy_line_height_matches', bool(copy) and abs(float(copy.group(1)) - height) <= 0.06)
    check('block_row_logged', bool(re.search(r'^COLLIDE player \d+ on: the body blocks the porter', log(0)[mark0:], re.M)))

    # No Climb: face the body and hold W into it.
    report['approach'] = walk(0, APPROACH)
    time.sleep(1)
    before, target = where(0), where(1)
    heading_error = face_body(0, target, report['approach'].get('gain', 10))
    check('camera_faces_body', abs(heading_error) <= 12)
    mark_pad = len(log(0))
    ds(0, 'pad', 'key W 2500', 'key W+SPACE 250', 'wait 600', 'key W 2000', 'wait 800')
    samples = []
    deadline = time.monotonic() + 12
    while time.monotonic() < deadline and 'PAD script finished' not in log(0)[mark_pad:]:
        samples.append(where(0)); time.sleep(0.25)
    check('climb_input_finished', 'PAD script finished' in log(0)[mark_pad:])
    samples.append(where(0))
    peak = max([before] + samples, key=lambda p: p[2])
    closest = min(math.hypot(p[0] - target[0], p[1] - target[1]) for p in [before] + samples)
    report['climb_probe'] = dict(before=before, target=target, after=samples[-1], peak_z=peak[2], closest_m=closest,
                                camera_error_deg=round(heading_error, 1), samples=len(samples))
    check('not_climbed', peak[2] - before[2] <= 1.4)
    check('settled_back_down', samples[-1][2] - before[2] <= 0.5)
    check('body_still_blocks', closest >= 0.6)
    check('walked_toward_body', math.hypot(before[0] - target[0], before[1] - target[1]) - closest >= 0.15)

    # Opt-in: vehicle entry with the partner body's capsule in the world beside the truck (the E2 open point).
    if VEHICLE:
        try:
            from vehdrive_smoke import asked_spot, observed, find_vehicle, door_spots, riding, on_foot
            from vehicles2_read import point
            check('vehicle_ground_reached', travel(0, VEHICLE_AT) and travel(1, VEHICLE_AWAY))
            time.sleep(12)   # the ground streams in, as vehdrive_smoke waits
            mark = len(log(0))
            ds(0, 'cmd', 'puppet.menu', 'run', 'vehicles.truck', '8', '0', '1')
            seen = until(lambda: observed(log(0)[mark:]), VEHICLE_WAIT_S, 1)
            check('vehicle_observed', bool(seen) and 'refused' not in (seen or {}))
            probe = runtime.reader(0, 'bossprobe_read.py', 'actors', '1')
            target = asked_spot(log(0)[mark:], 'truck')
            found = find_vehicle(probe, 'truck', (seen or {}).get('actor'), target) if 'error' not in probe else None
            check('vehicle_body_spawned', bool(found) and bool(found.get('entity')) and found.get('lod') == 2)
            pose = None
            if found and found.get('entity'):
                read = runtime.reader(0, 'vehicles2_read.py', 'rider', found['entity'])
                pose = (read.get('entities') or {}).get(found['entity'])
            check('vehicle_pose_read', bool(pose) and 'pos' in pose and 'rot' in pose)
            if pose and found:
                doors = door_spots(pose, 'truck')     # (name, [x,y,z], heading): the same spots vehdrive_smoke boards from
                def beside(name):
                    """2 m outside door NAME, on its far side."""
                    at = point(pose, -4.4 if name == 'left' else 4.4, 0.8, 0); at[2] = pose['pos'][2] + 0.5
                    return at

                def board(partner):
                    """F at each door spot in turn, as vehdrive_smoke does, PARTNER: the other player outside that same door;
                    (the vehicle he rides or None, the tries)."""
                    tries = []
                    for name, at, heading in doors:
                        if partner:
                            place(1, beside(name), 0)
                        place(0, at, heading)
                        if partner:
                            until(lambda: collision(0).get('in_world', 0) >= 1, 12, 0.5)
                        capsules = collision(0).get('in_world')   # before F: what stands at the door when he boards
                        mark_f = len(log(0))
                        ds(0, 'pad', 'key F 300', 'wait 500')
                        got = until(lambda: riding(log(0)[mark_f:], 2), 8, 0.5)
                        tries.append(dict(door=name, at=at, ride=got, partner_capsule=capsules))
                        if got:
                            return got, tries
                    return None, tries

                def leave():
                    mark_off = len(log(0))
                    ds(0, 'pad', 'key F 300', 'wait 500')
                    until(lambda: on_foot(log(0)[mark_off:]), 12, 0.5)

                got, tries = board(True)
                check('partner_capsule_beside_vehicle', bool(tries) and (tries[-1]['partner_capsule'] or 0) >= 1)
                report['vehicle_entry'] = dict(
                    partner_shown=(status(0).get('others') or {}).get('shown'), ride=got, tries=tries,
                    lines=[l for l in log(0).splitlines() if l.startswith('RIDE')][-5:])
                if got:
                    leave()
                    check('vehicle_entry_next_to_body', True)
                else:
                    # The control says whose fault it is: with nobody near, the same spots board (the body blocks the
                    # door, a real failure) or they do not either (the recipe does not fit here, nothing is proven).
                    travel(1, VEHICLE_AWAY)
                    until(lambda: collision(0).get('in_world', 1) == 0, 30, 0.5)
                    alone, alone_tries = board(False)
                    report['vehicle_entry_control'] = dict(ride=alone, tries=alone_tries)
                    if alone:
                        leave()
                        check('vehicle_entry_next_to_body', False)
                    else:
                        live.skip('vehicle_entry_next_to_body', 'the truck was not boarded with nobody near either')
        except Exception as exc:   # a spawned-truck mismatch must not abort the proven collision checks
            check('vehicle_entry_stage', False)
            report['vehicle_entry_error'] = f'{type(exc).__name__}: {exc}'[-400:]

    if VEHICLE:   # the walks below are judged by the run without a truck: the long trip there and back leaves other ground
        live.skip('later_stages', 'COLLIDE_VEHICLE=1 ends after the truck; the pillar and disconnect stages are the plain run\'s')
        raise VehicleOnly

    # No pillar: the body leaves; its capsule must be out of the world, and the old place must be walkable across.
    old = where(1)
    mark_gone = len(log(0))
    place(1, FAR, 0)
    gone = until(lambda: collision(0).get('in_world', 1) == 0, 30, 0.5)
    check('capsule_gone_when_body_out_of_range', bool(gone))
    check('off_row_logged', bool(re.search(r'^COLLIDE player \d+ off: the body is not near', log(0)[mark_gone:], re.M)))
    crossed = walk(0, CROSS, 0.6, 270)
    report['cross'] = crossed
    check('crossed_old_place', crossed.get('distance') is not None and crossed['distance'] <= 0.8)
    check('capsule_still_gone', collision(0).get('in_world', 1) == 0)
    live.skip('pillar_after_vehicle', 'boarding a vehicle needs the debug-menu truck recipe of vehicles2; this probe reads the capsule out of the world when the body moves out of range')
    check('alive_before_disconnect', live.alive())
    if live.warm:
        live.skip('pillar_after_leaving_game', 'a warm run keeps both copies running')
    else:
        place(0, BASE, 180)
        place(1, BODY, 0)
        check('capsule_reattached', until(lambda: collision(0).get('in_world') == 1, 30, 0.5))
        disables_before = collision(0)['disables']
        mark_disconnect = len(log(0))
        check('guest_stopped', runtime.stop(1, live.tag) and ds(1, 'alive') == 'False')
        def capsule_disabled():
            state = collision(0)
            return state.get('in_world') == 0 and state.get('disables', 0) > disables_before
        check('capsule_gone_after_disconnect', until(capsule_disabled, 45, 0.5))
        reason = re.search(r'COLLIDE player \d+ (off: the body is hidden|body going: the capsule is out of the world first)',
                           log(0)[mark_disconnect:])
        report['disconnect_capsule_reason'] = reason.group(1) if reason else None
        check('disconnect_capsule_disabled_by_body_removal', bool(reason))
        check('guest_body_removed_after_disconnect', until(
            lambda: status(0).get('others', {}).get('bodies') == 0, 45, 0.5))
        crossed = walk(0, CROSS, 0.6, 270)
        report['cross_after_disconnect'] = crossed
        check('crossed_old_place_after_disconnect', crossed.get('distance') is not None and crossed['distance'] <= 0.8)
        check('host_alive_after_disconnect', live.alive((0,)))
except VehicleOnly:
    pass
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
