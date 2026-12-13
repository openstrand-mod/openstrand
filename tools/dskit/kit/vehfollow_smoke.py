#!/usr/bin/env python3
"""F1 acceptance: a remote driver's real vehicle is followed by a real vehicle in the other game.

Two group-play copies on openstrand-server, ep3-28h. Both run `vehicle_drive` and `vehicle_drive_apply` (plus
`others_vehicles` and `parked_vehicles`), so the visitor makes the mod's real follower vehicle `ydrive-<player>` for
the host, attaches the game's NPC drive controller to it and feeds it the host's DRIVE stream. The host spawns a
debug-menu truck (or bike), mounts it with pad.script only and drives it; the visitor is never driven. Usage:
vehfollow_smoke.py TAG [--dry|--plan]  (dskit smoke vehfollow TAG)

Scenarios (VEHFOLLOW_SCENARIO, default `straight`):
  straight       Preserved baseline: drive straight (W), brake (S), hold for a measured post-brake stationary host
                 window; judge tracking error (whole-run and pre-hold) and follower stop.
  turn           Opt-in steering/yaw acceptance: lead-in W, steering turn leg(s) (W+A / W+D per VEHFOLLOW_TURN_DIR),
                 exit W, brake S, measured stationary hold; reads and judges host and follower steering input
                 ([entity+0x528]+0x0c) and yaw tracking/direction in addition to position tracking and stop.
  handover       Opt-in driver dismount + parked-owner handover: straight drive, brake and measured stationary stop,
                 then host dismounts (pad F until RIDE local kind=0) while vehfollow_read.py --all-online records
                 host/follower/online vehicles over the transition and a measured post-handover stationary window.
                 Judges follower detach, server parked ownership (pid=201), visitor parked copy with exact local
                 GameActor id (+0x8 == +0x314, backref +0x8a8), unoccupied seat, no duplicate copy, pose/yaw match,
                 and no duplicate parked copy in the host's world.
  turn_handover  Opt-in combined turn drive + driver dismount and parked-owner handover in one run.

Stages:
  setup     both copies in the world, `VEHICLES on` and each shows the other.
  spawn     host goto VEHFOLLOW_AT (1145,295,165), `puppet.menu run vehicles.KIND 8 0 1`; the actor and its body
            entity are read with bossprobe_read.py (the vehdrive smoke's rules).
  mount     host placed at a door (vehdrive's door_spots), pad F until `RIDE local kind=2` (truck) or 1 (bike); the
            RIDE vehicle is the spawned entity.
  attach    visitor's log: `VEHICLE-DRIVE attached a follower to ydrive-<player>`, then its counters show `heard`,
            `attached` and `velocity sets` above zero. The host's counters show `said` above zero.
  drive     pad drive script (straight W or turn lead/steer/exit), then pad S for VEHFOLLOW_BRAKE_MS (2000), then hold
            until the host vehicle is observed stationary for VEHFOLLOW_HOLD_S (5 s, up to VEHFOLLOW_STOP_WAIT_S 20 s)
            while vehfollow_read.py samples host and follower poses, steering/yaw and local actor identity at
            VEHFOLLOW_INTERVAL (0.1 s) until stopped on stdin.
  handover  (handover / turn_handover only) start vehfollow_read.py --all-online, host dismounts with pad F until
            `RIDE local kind=0`, wait for `VEHICLE-DRIVE` detach, server `PARKED` id (owned by host pid 201) and
            visitor parked copy promotion, then hold for a measured stationary window (VEHFOLLOW_HANDOVER_HOLD_S).

Pass: all straight checks (both worlds and vehicles on, host mounted, host said, visitor heard/attached/velocity sets,
follower entity exists, drive/brake pad finished, host and follower moved over VEHFOLLOW_MIN_M, whole-run and pre-hold
mean error under VEHFOLLOW_MAX_ERROR_M, observed post-brake stationary host window and follower tail under
VEHFOLLOW_STOP_M), plus the opt-in turn and/or handover checks when selected, and the standard ending. In `straight`,
GameActor validity is reported in `f3_actor` as evidence only (never used for native boarding).
"""
import json
import math
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

import smokelib
from feature_smoke import entry, Runtime

BASELINE = 'ep3-28h'
PORT, RPORT = 48030, 48031
ACCOUNTS = ('hostsam', 'visitsam')
NICKNAMES = ('Host Sam', 'Visiting Sam')
HOST_PLAYER_ID = 201
KINDS = dict(truck=dict(ride=2), bike=dict(ride=1))
SCENARIOS = ('straight', 'turn', 'handover', 'turn_handover')
TURN_DIRS = ('left', 'right', 'both')
NO_ACTOR_HEX = '0x1fffff'
COUNTER_KEYS = ('said', 'unread', 'heard', 'refused', 'followers', 'would_attach',
                'attached', 'detached', 'velocity_sets', 'teleports')


def places(text):
    """X,Y,Z or name=X,Y,Z -> [x, y, z]."""
    text = text.rsplit('=', 1)[-1]
    try:
        values = [float(v) for v in text.split(',')]
    except ValueError:
        raise ValueError('a place is X,Y,Z')
    if len(values) != 3 or not all(math.isfinite(v) for v in values):
        raise ValueError('a place is X,Y,Z')
    return values


def settings():
    scenario = os.environ.get('VEHFOLLOW_SCENARIO', 'straight').strip()
    if scenario not in SCENARIOS:
        raise ValueError('VEHFOLLOW_SCENARIO: ' + ', '.join(SCENARIOS))
    kind = os.environ.get('VEHFOLLOW_KIND', 'truck').strip()
    if kind not in KINDS:
        raise ValueError('VEHFOLLOW_KIND: truck or bike')
    turn_dir = os.environ.get('VEHFOLLOW_TURN_DIR', 'left').strip()
    if turn_dir not in TURN_DIRS:
        raise ValueError('VEHFOLLOW_TURN_DIR: ' + ', '.join(TURN_DIRS))
    drive_ms = int(os.environ.get('VEHFOLLOW_DRIVE_MS', '12000'))
    brake_ms = int(os.environ.get('VEHFOLLOW_BRAKE_MS', '2000'))
    lead_ms = int(os.environ.get('VEHFOLLOW_LEAD_MS', '3000'))
    turn_ms = int(os.environ.get('VEHFOLLOW_TURN_MS', '3500'))
    exit_ms = int(os.environ.get('VEHFOLLOW_EXIT_MS', '2000'))
    min_m = float(os.environ.get('VEHFOLLOW_MIN_M', '8'))
    max_error_m = float(os.environ.get('VEHFOLLOW_MAX_ERROR_M', '10'))
    stop_m = float(os.environ.get('VEHFOLLOW_STOP_M', '3'))
    host_stop_m = float(os.environ.get('VEHFOLLOW_HOST_STOP_M', '1'))
    tail_s = float(os.environ.get('VEHFOLLOW_TAIL_S', '3'))
    hold_s = float(os.environ.get('VEHFOLLOW_HOLD_S', '5'))
    stop_wait_s = float(os.environ.get('VEHFOLLOW_STOP_WAIT_S', '20'))
    attach_s = int(os.environ.get('VEHFOLLOW_ATTACH_S', '90'))
    interval = float(os.environ.get('VEHFOLLOW_INTERVAL', '0.1'))
    min_turn_deg = float(os.environ.get('VEHFOLLOW_MIN_TURN_DEG', '20'))
    max_yaw_error_deg = float(os.environ.get('VEHFOLLOW_MAX_YAW_ERROR_DEG', '25'))
    min_steer = float(os.environ.get('VEHFOLLOW_MIN_STEER', '0.15'))
    handover_wait_s = int(os.environ.get('VEHFOLLOW_HANDOVER_WAIT_S', '45'))
    handover_tail_s = float(os.environ.get('VEHFOLLOW_HANDOVER_TAIL_S', '2.5'))
    handover_hold_s = float(os.environ.get('VEHFOLLOW_HANDOVER_HOLD_S', '4'))
    handover_pos_m = float(os.environ.get('VEHFOLLOW_HANDOVER_POS_M', '5'))
    handover_yaw_deg = float(os.environ.get('VEHFOLLOW_HANDOVER_YAW_DEG', '25'))
    if (drive_ms < 3000 or brake_ms < 500 or lead_ms < 1000 or turn_ms < 1000 or exit_ms < 500
            or min_m <= 0 or max_error_m <= 0 or stop_m <= 0
            or host_stop_m <= 0 or host_stop_m > stop_m or tail_s <= 0 or hold_s < tail_s
            or stop_wait_s < hold_s or attach_s < 10 or interval <= 0
            or min_turn_deg <= 0 or max_yaw_error_deg <= 0 or not (0 < min_steer <= 1.0)
            or handover_wait_s < 10 or handover_tail_s <= 0 or handover_hold_s < handover_tail_s
            or handover_pos_m <= 0 or handover_yaw_deg <= 0):
        raise ValueError('VEHFOLLOW_DRIVE_MS>=3000, BRAKE_MS>=500, LEAD_MS/TURN_MS>=1000, EXIT_MS>=500, '
                         'MIN_M/MAX_ERROR_M/STOP_M/TAIL_S/INTERVAL/MIN_TURN_DEG/MAX_YAW_ERROR_DEG/'
                         'HANDOVER_TAIL_S/HANDOVER_POS_M/HANDOVER_YAW_DEG>0, 0<MIN_STEER<=1, '
                         '0<HOST_STOP_M<=STOP_M, TAIL_S<=HOLD_S<=STOP_WAIT_S, '
                         'HANDOVER_TAIL_S<=HANDOVER_HOLD_S, ATTACH_S/HANDOVER_WAIT_S>=10')
    return dict(scenario=scenario, kind=kind, turn_dir=turn_dir,
                at=places(os.environ.get('VEHFOLLOW_AT', '1145,295,165')),
                visitor_at=places(os.environ.get('VEHFOLLOW_VISITOR_AT', '1151,295,165')),
                ahead=float(os.environ.get('VEHFOLLOW_AHEAD', '8')), up=float(os.environ.get('VEHFOLLOW_UP', '1')),
                drive_ms=drive_ms, brake_ms=brake_ms, lead_ms=lead_ms, turn_ms=turn_ms, exit_ms=exit_ms,
                min_m=min_m, max_error_m=max_error_m, attach_s=attach_s,
                interval=interval, stop_m=stop_m, host_stop_m=host_stop_m, tail_s=tail_s, hold_s=hold_s,
                stop_wait_s=stop_wait_s, settle_s=int(os.environ.get('VEHFOLLOW_SETTLE', '8')),
                min_turn_deg=min_turn_deg, max_yaw_error_deg=max_yaw_error_deg, min_steer=min_steer,
                handover_wait_s=handover_wait_s, handover_tail_s=handover_tail_s, handover_hold_s=handover_hold_s,
                handover_pos_m=handover_pos_m, handover_yaw_deg=handover_yaw_deg)


def has_turn(s):
    return s['scenario'] in ('turn', 'turn_handover')


def has_handover(s):
    return s['scenario'] in ('handover', 'turn_handover')


def drive_script(s):
    """Pad script lines for the drive-and-brake stage of scenario S."""
    if not has_turn(s):
        return [f'key W {s["drive_ms"]}', 'wait 500', f'key S {s["brake_ms"]}', 'wait 500']
    legs = [f'key W {s["lead_ms"]}']
    if s['turn_dir'] == 'left':
        legs.append(f'key W+A {s["turn_ms"]}')
    elif s['turn_dir'] == 'right':
        legs.append(f'key W+D {s["turn_ms"]}')
    else:
        legs.extend([f'key W+A {s["turn_ms"]}', f'key W+D {s["turn_ms"]}'])
    legs.extend([f'key W {s["exit_ms"]}', 'wait 500', f'key S {s["brake_ms"]}', 'wait 500'])
    return legs


def drive_script_ms(s):
    return sum(int(w) for line in drive_script(s) for w in re.findall(r'^(?:key \S+|wait|tap \S+) (\d+)$', line))


def capture_seconds(s):
    """Safety ceiling (seconds) for vehfollow_read.py: covers drive script, brake, pad overhead, and full stationary wait."""
    return round(drive_script_ms(s) / 1000.0 + s['stop_wait_s'] + 25.0, 2)


def handover_capture_seconds(s):
    """Safety ceiling (seconds) for the dismount + parked-owner handover capture (dismount pad, wait, and hold)."""
    return round(s['handover_wait_s'] + s['handover_hold_s'] + 45.0, 2)


def plan_extra():
    s = settings()
    script_text = ', '.join(drive_script(s))
    steps = [
        'both: launch on one loopback server with vehicle_drive, vehicle_drive_apply, others_vehicles and parked_vehicles',
        f'host: goto {s["at"]}; visitor: goto {s["visitor_at"]}',
        f'host: puppet.menu run vehicles.{s["kind"]} {s["ahead"]:g} 0 {s["up"]:g}; read the actor and body (bossprobe_read.py)',
        'host: place at each door and pad F until RIDE local kind=%d' % KINDS[s['kind']]['ride'],
        'visitor log: VEHICLE-DRIVE attached a follower to ydrive-<player>; heard and velocity sets above zero',
        (f'host ({s["scenario"]}): pad [{script_text}], then hold until host is stationary '
         f'for {s["hold_s"]:g} s (max {s["stop_wait_s"]:g} s); vehfollow_read.py samples poses, steering/yaw '
         f'and local actor identity every {s["interval"]:g} s until stopped on stdin'),
    ]
    findings = [
        'tracking (samples, host/follower moved, speeds, mean/drive_mean/max/end error, observed stationary host and follower tail)',
        'steering_yaw (host/follower steer reads, same-sign ratio, unwrapped yaw span/travel, whole-run/pre-hold/max/end yaw error)',
        'host_stop_wait (observed, waited_s, still_s, reads)',
        'f3_actor (id, kind, actor, entity, vt, game_actor_id, game_actor_valid: evidence only)',
        'counters_s0, counters_s1, lines_s0, lines_s1',
    ]
    if has_handover(s):
        steps.append(
            f'handover: vehfollow_read.py --all-online over transition; host dismounts (pad F until RIDE local kind=0); '
            f'wait up to {s["handover_wait_s"]} s for VEHICLE-DRIVE detach, server parked id (pid={HOST_PLAYER_ID}) '
            f'and visitor parked copy with exact local GameActor id (+0x8 == +0x314, backref +0x8a8); '
            f'hold {s["handover_hold_s"]:g} s for measured stationary post-handover tail ({s["handover_tail_s"]:g} s)'
        )
        findings.append(
            'handover (follower_before, parked_id, server_entry, parked_end, exact local actor ids, '
            'duplicate check, post-handover stationary tail, pose/yaw error, host_world_has_no_copy)'
        )
    steps.append('report: positions, whole-run and pre-hold error, observed stationary host and follower tail, steering/yaw, local actor identity')
    steps.append('ending: stop, configs restored, fault records, saves, both slots verified, ep1 restored')
    return dict(scenario=s['scenario'], settings=s, drive_script=drive_script(s), writes_game=True, live_verified=False,
                copies=2, baseline=BASELINE, steps=steps, findings=findings)


def counter(text):
    """The newest `VEHICLE-DRIVE said .. heard .. attached .. velocity sets ..` counters, or None."""
    pattern = (r'^VEHICLE-DRIVE said (\d+) \(unread (\d+)\), heard (\d+) \(refused (\d+)\), followers (\d+), '
               r'would attach (\d+), attached (\d+), detached (\d+), velocity sets (\d+), teleports (\d+)')
    rows = re.findall(pattern, text, re.M)
    return dict(zip(COUNTER_KEYS, map(int, rows[-1]))) if rows else None


def attached_id(text):
    """The id in the newest `VEHICLE-DRIVE attached a follower to ydrive-<player>` line, or None."""
    rows = re.findall(r'^VEHICLE-DRIVE attached a follower to (ydrive-\d+)', text, re.M)
    return rows[-1] if rows else None


def unavailable(text):
    return 'VEHICLE-DRIVE unavailable' in text


def parked_left_ids(text):
    """Server-assigned parked vehicle ids logged by the host (`PARKED left vehicle N is y... on the server`)."""
    return re.findall(r'^PARKED left vehicle \d+ is (y\w+) on the server', text, re.M)


def parked_display_hidden(text):
    return 'their parked vehicle stands here for real' in text


def server_parked_event(text, vid):
    return bool(vid) and f'vehicle {vid} left by' in text


def follower_row(vehicles, wanted=None):
    """The follower in a vehfollow_read.py vehicle list: WANTED first, else the first ydrive- id with an entity."""
    exact = [v for v in vehicles or [] if wanted and v.get('id') == wanted]
    if exact:
        return exact[0]
    return next((v for v in vehicles or [] if (v.get('id') or '').startswith('ydrive-') and v.get('entity')), None)


def distance(a, b):
    return math.dist(a[:3], b[:3])


def angle_diff_deg(a, b):
    """Shortest signed difference (a - b) in degrees, in [-180, 180]."""
    d = (a - b + 180.0) % 360.0 - 180.0
    return 180.0 if d == -180.0 and (a - b) > 0 else d


def unwrap_deg(angles):
    """Unwrap a sequence of degree headings across the +/-180 seam."""
    if not angles:
        return []
    out = [float(angles[0])]
    for ang in angles[1:]:
        step = angle_diff_deg(float(ang), out[-1])
        out.append(out[-1] + step)
    return out


def row_yaw_deg(row):
    """Yaw in degrees from ROW['yaw_deg'], else computed from ROW['rot'] forward row, else None."""
    if not isinstance(row, dict):
        return None
    val = row.get('yaw_deg')
    if isinstance(val, (int, float)) and not isinstance(val, bool) and math.isfinite(val):
        return float(val)
    rot = row.get('rot')
    if rot and len(rot) >= 6:
        fx, fy = rot[3], rot[4]
        if math.isfinite(fx) and math.isfinite(fy) and (fx != 0.0 or fy != 0.0):
            return math.degrees(math.atan2(fy, fx))
    return None


def wait_host_stationary(read_pose, hold_s, max_wait_s, host_stop_m, interval=0.5,
                         clock=time.monotonic, sleeper=time.sleep):
    """Wait until READ_POSE stays within half of HOST_STOP_M for a continuous HOLD_S window, or MAX_WAIT_S."""
    start = clock()
    still_since = None
    still_pos = None
    still_span = 0.0
    reads = 0
    radius = host_stop_m * 0.5
    while True:
        now = clock()
        elapsed = now - start
        pose = read_pose()
        pos = pose.get('pos') if isinstance(pose, dict) else None
        if pos is not None:
            reads += 1
            if still_pos is None or distance(still_pos, pos) >= radius:
                still_since = now
                still_pos = pos
                still_span = 0.0
            else:
                still_span = now - still_since
                if still_span >= hold_s:
                    return dict(observed=True, waited_s=round(elapsed, 2), still_s=round(still_span, 2), reads=reads)
        else:
            still_since = None
            still_pos = None
            still_span = 0.0
        if elapsed >= max_wait_s:
            return dict(observed=False, waited_s=round(elapsed, 2), still_s=round(still_span, 2), reads=reads)
        sleeper(min(interval, max(0.0, max_wait_s - elapsed)))


def _tail_window(rows, tail_s, after_t=None):
    """Check whether ROWS covers a continuous TAIL_S window at the end, after AFTER_T when given."""
    if not rows:
        return [], 0.0, tail_s, False
    end_t = rows[-1]['t']
    tail_start = end_t - tail_s
    tail = [s for s in rows if s['t'] >= tail_start - 1e-9]
    tail_span = (tail[-1]['t'] - tail[0]['t']) if len(tail) >= 2 else 0.0
    tail_max_gap = max((b['t'] - a['t'] for a, b in zip(tail, tail[1:])), default=tail_s)
    min_span = max(0.0, tail_s - min(0.5, tail_s / 3.0))
    after_ok = after_t is None or (bool(tail) and tail[0]['t'] >= after_t - 1e-9)
    observed = (len(tail) >= 2 and rows[0]['t'] <= tail_start + 1e-9
                and tail_span >= min_span - 1e-9 and tail_max_gap <= 1.0 + 1e-9 and after_ok)
    return tail, tail_span, tail_max_gap, observed


def tracking(samples, tail_s=3.0, after_t=None, host_stop_m=1.0):
    """What a vehfollow_read.py sample list measured.

    Samples pair one host pose and one follower row at one instant. Returns None without two paired samples; else the
    host and follower displacement from their first pose (`*_moved_m`), their path length over `duration_s`
    (`*_speed_mps`), the follower's distance from the host at each sample (`error_m`, mean/max/end plus
    `drive_mean_error_m` before AFTER_T when given) and the post-brake stationary tail window (`tail_m`, `host_tail_m`,
    `stop_window_observed`, `host_stopped`)."""
    pairs = [s for s in samples if s.get('host') and s['host'].get('pos')
             and s.get('follower') and s['follower'].get('pos') and 't' in s]
    if len(pairs) < 2 or pairs[-1]['t'] <= pairs[0]['t']:
        return None
    host0, follow0 = pairs[0]['host']['pos'], pairs[0]['follower']['pos']
    errors = [distance(s['host']['pos'], s['follower']['pos']) for s in pairs]
    def path(rows, key):
        points = [s[key]['pos'] for s in rows]
        return sum(distance(a, b) for a, b in zip(points, points[1:]))
    duration = pairs[-1]['t'] - pairs[0]['t']
    end_t = pairs[-1]['t']
    tail, tail_span, tail_max_gap, stop_window_observed = _tail_window(pairs, tail_s, after_t=after_t)
    tail_m = max(distance(tail[0]['follower']['pos'], s['follower']['pos']) for s in tail)
    host_tail_m = max(distance(tail[0]['host']['pos'], s['host']['pos']) for s in tail)
    host_stopped = bool(stop_window_observed and host_tail_m < host_stop_m)
    drive_errors = [distance(s['host']['pos'], s['follower']['pos']) for s in pairs if s['t'] <= after_t + 1e-9] if after_t is not None else []
    drive_mean_error = round(sum(drive_errors) / len(drive_errors), 2) if drive_errors else None
    return dict(samples=len(samples), paired=len(pairs), duration_s=round(duration, 2),
                host_moved_m=round(max(distance(host0, s['host']['pos']) for s in pairs), 2),
                follower_moved_m=round(max(distance(follow0, s['follower']['pos']) for s in pairs), 2),
                host_path_m=round(path(pairs, 'host'), 2), follower_path_m=round(path(pairs, 'follower'), 2),
                host_speed_mps=round(path(pairs, 'host') / duration, 2),
                follower_speed_mps=round(path(pairs, 'follower') / duration, 2),
                error_m=[round(v, 2) for v in errors],
                mean_error_m=round(sum(errors) / len(errors), 2), max_error_m=round(max(errors), 2),
                end_error_m=round(errors[-1], 2),
                drive_mean_error_m=drive_mean_error,
                tail_s=round(tail_s, 2), tail_samples=len(tail), tail_span_s=round(tail_span, 2),
                tail_max_gap_s=round(tail_max_gap, 2),
                post_brake_s=round(end_t - after_t, 2) if after_t is not None else None,
                stop_window_observed=stop_window_observed,
                host_tail_m=round(host_tail_m, 2), host_tail_path_m=round(path(tail, 'host'), 2),
                host_stopped=host_stopped,
                tail_m=round(tail_m, 2), tail_path_m=round(path(tail, 'follower'), 2))


def judge_tracking(track, s):
    """The F1 tracking checks from TRACK and settings S.

    Requires an observed full post-brake stationary host window before judging the follower tail, and checks both
    whole-run and pre-hold driving error so a stationary hold cannot dilute driving drift."""
    if not track:
        return dict(tracking_samples=False)
    drive_err = track.get('drive_mean_error_m')
    followed = track['mean_error_m'] < s['max_error_m'] and (drive_err is None or drive_err < s['max_error_m'])
    host_stopped = bool(track.get('host_stopped'))
    return dict(tracking_samples=track['paired'] >= 10,
                host_moved=track['host_moved_m'] > s['min_m'],
                follower_moved=track['follower_moved_m'] > s['min_m'],
                follower_followed=followed,
                stop_window_observed=bool(track.get('stop_window_observed')),
                host_stopped=host_stopped,
                follower_stopped=host_stopped and track['tail_m'] < s['stop_m'])


def steering_yaw(samples, after_t=None, min_steer=0.15):
    """Steering-input and yaw tracking measurements over paired samples (whole-run and pre-hold before AFTER_T)."""
    yaw_pairs = []
    for row in samples or []:
        if 't' not in row:
            continue
        hy = row_yaw_deg(row.get('host'))
        fy = row_yaw_deg(row.get('follower'))
        if hy is not None and fy is not None:
            yaw_pairs.append((row['t'], hy, fy, row.get('host') or {}, row.get('follower') or {}))
    if len(yaw_pairs) < 2:
        return None
    host_u = unwrap_deg([p[1] for p in yaw_pairs])
    fol_u = unwrap_deg([p[2] for p in yaw_pairs])
    yaw_errs = [abs(angle_diff_deg(p[1], p[2])) for p in yaw_pairs]
    drive_idx = [i for i, p in enumerate(yaw_pairs) if after_t is None or p[0] <= after_t + 1e-9]
    drive_errs = [yaw_errs[i] for i in drive_idx] if after_t is not None else []
    drive_mean_yaw_err = round(sum(drive_errs) / len(drive_errs), 2) if drive_errs else None
    eval_idx = drive_idx if len(drive_idx) >= 2 else list(range(len(yaw_pairs)))
    h_rel = [host_u[i] - host_u[eval_idx[0]] for i in eval_idx]
    f_rel = [fol_u[i] - fol_u[eval_idx[0]] for i in eval_idx]
    peak_i = max(range(len(h_rel)), key=lambda i: abs(h_rel[i]))
    peak_host = h_rel[peak_i]
    peak_fol = f_rel[peak_i]
    dot_yaw = sum(a * b for a, b in zip(h_rel, f_rel))
    yaw_direction_matches = bool(abs(peak_host) >= 1.0 and peak_host * peak_fol > 0 and dot_yaw > 0)

    def steer_of(d):
        v = d.get('steer')
        return float(v) if isinstance(v, (int, float)) and not isinstance(v, bool) and math.isfinite(v) else None

    steer_window = [p for p in yaw_pairs if after_t is None or p[0] <= after_t + 1e-9]
    host_steers = [v for p in steer_window if (v := steer_of(p[3])) is not None]
    fol_steers = [v for p in steer_window if (v := steer_of(p[4])) is not None]
    paired_steers = [(hv, fv) for p in steer_window if (hv := steer_of(p[3])) is not None and (fv := steer_of(p[4])) is not None]
    active_steers = [(hv, fv) for hv, fv in paired_steers if abs(hv) >= min_steer]
    same_sign = sum(1 for hv, fv in active_steers if hv * fv > 0 and abs(fv) >= min_steer * 0.5)
    same_sign_ratio = round(same_sign / len(active_steers), 3) if active_steers else None
    steer_mean_diff = round(sum(abs(hv - fv) for hv, fv in paired_steers) / len(paired_steers), 3) if paired_steers else None

    def travel(vals):
        return sum(abs(b - a) for a, b in zip(vals, vals[1:]))

    return dict(
        paired_yaw=len(yaw_pairs),
        host_yaw_start_deg=round(host_u[0], 2), host_yaw_end_deg=round(host_u[-1], 2),
        host_yaw_net_deg=round(host_u[-1] - host_u[0], 2),
        host_yaw_span_deg=round(max(host_u) - min(host_u), 2),
        host_yaw_travel_deg=round(travel(host_u), 2),
        follower_yaw_start_deg=round(fol_u[0], 2), follower_yaw_end_deg=round(fol_u[-1], 2),
        follower_yaw_net_deg=round(fol_u[-1] - fol_u[0], 2),
        follower_yaw_span_deg=round(max(fol_u) - min(fol_u), 2),
        follower_yaw_travel_deg=round(travel(fol_u), 2),
        peak_host_delta_deg=round(peak_host, 2), peak_follower_delta_deg=round(peak_fol, 2),
        yaw_direction_matches=yaw_direction_matches,
        mean_yaw_error_deg=round(sum(yaw_errs) / len(yaw_errs), 2),
        drive_mean_yaw_error_deg=drive_mean_yaw_err,
        max_yaw_error_deg=round(max(yaw_errs), 2),
        end_yaw_error_deg=round(yaw_errs[-1], 2),
        host_steer_samples=len(host_steers), follower_steer_samples=len(fol_steers),
        host_steer_max_abs=round(max(abs(v) for v in host_steers), 4) if host_steers else None,
        follower_steer_max_abs=round(max(abs(v) for v in fol_steers), 4) if fol_steers else None,
        host_steer_range=[round(min(host_steers), 4), round(max(host_steers), 4)] if host_steers else None,
        follower_steer_range=[round(min(fol_steers), 4), round(max(fol_steers), 4)] if fol_steers else None,
        steer_paired_active=len(active_steers),
        steer_same_sign_ratio=same_sign_ratio,
        steer_mean_abs_diff=steer_mean_diff,
    )


def judge_turn(sy, s):
    """Turn steering/yaw acceptance checks (used only when VEHFOLLOW_SCENARIO includes turn)."""
    if not sy:
        return dict(host_steer_read=False, follower_steer_read=False, steer_sign_aligned=False,
                    host_turned=False, follower_turned=False, yaw_followed=False)
    drive_yaw = sy.get('drive_mean_yaw_error_deg')
    host_steer_ok = sy['host_steer_samples'] >= 3 and (sy.get('host_steer_max_abs') or 0.0) >= s['min_steer']
    fol_steer_ok = sy['follower_steer_samples'] >= 3 and (sy.get('follower_steer_max_abs') or 0.0) >= s['min_steer']
    ratio = sy.get('steer_same_sign_ratio')
    steer_aligned = bool(host_steer_ok and fol_steer_ok and sy.get('steer_paired_active', 0) >= 3
                         and ratio is not None and ratio >= 0.6)
    host_turned = sy['host_yaw_span_deg'] >= s['min_turn_deg']
    fol_turned = sy['follower_yaw_span_deg'] >= s['min_turn_deg'] * 0.5 and bool(sy.get('yaw_direction_matches'))
    yaw_followed = (sy['mean_yaw_error_deg'] < s['max_yaw_error_deg']
                    and (drive_yaw is None or drive_yaw < s['max_yaw_error_deg'])
                    and sy['end_yaw_error_deg'] < s['max_yaw_error_deg'])
    return dict(host_steer_read=host_steer_ok, follower_steer_read=fol_steer_ok, steer_sign_aligned=steer_aligned,
                host_turned=host_turned, follower_turned=fol_turned, yaw_followed=yaw_followed)


def identity_of(row):
    """Compact identity/driver snapshot for one host, follower, or parked vehicle row."""
    if not isinstance(row, dict):
        return None
    keys = ('id', 'kind', 'vt', 'actor', 'entity', 'flags', 'used', 'actor_id', 'game_actor_id',
            'actor_id_valid', 'game_actor_valid', 'actor_id_matches', 'backref_matches',
            'entity_actor_ptr', 'has_driver', 'ride_state', 'driver_id', 'driver_id_valid',
            'pos', 'yaw_deg')
    return {k: row.get(k) for k in keys if k in row}


def exact_local_actor_ok(row, expected_kind=None):
    """True only when ROW holds a live entity whose 21-bit GameActor id (+0x8) matches Entity::ActorId (+0x314)
    and VehicleEntity::Actor (+0x8a8) points back to that actor, with expected kind when given."""
    if not isinstance(row, dict) or not row.get('entity'):
        return False
    if expected_kind and row.get('kind') != expected_kind:
        return False
    return (row.get('actor_id_valid') is True and row.get('game_actor_valid') is True
            and row.get('actor_id_matches') is True and row.get('backref_matches') is True)


def _seat_free(row):
    return (isinstance(row, dict) and row.get('has_driver') == 0
            and row.get('driver_id') == NO_ACTOR_HEX and row.get('driver_id_valid') is False)


def handover_transition(samples, follower_id, parked_id, kind, pre_follower=None,
                        tail_s=2.5, host_stop_m=1.0, stop_m=3.0):
    """Analyze driver dismount -> follower detach -> parked-owner copy transition over paired --all-online samples."""
    timed = [r for r in (samples or []) if isinstance(r, dict) and 't' in r]
    before_id = identity_of(pre_follower) if pre_follower else None
    seen_gone = False
    follower_reappeared = False
    parked_seen_t = None

    def parked_rows(row):
        if not parked_id:
            return []
        return [v for v in (row.get('online') or []) if isinstance(v, dict) and v.get('id') == parked_id]

    for r in timed:
        f = r.get('follower')
        if before_id is None and f:
            before_id = identity_of(f)
        if f is None:
            seen_gone = True
        elif seen_gone:
            follower_reappeared = True
        if parked_seen_t is None:
            pr = [v for v in parked_rows(r) if v.get('entity') and v.get('pos')]
            if pr:
                parked_seen_t = r['t']

    tail, tail_span, tail_max_gap, window_ok = _tail_window(timed, tail_s, after_t=parked_seen_t)
    tail_pairs = []
    duplicate_in_tail = False
    follower_detached_in_memory = bool(tail)
    host_dismount_seen = bool(tail)
    parked_unoccupied = bool(tail)
    parked_id_valid_name = bool(parked_id) and not parked_id.startswith(('ydrive-', 'ydebug-'))
    parked_identities = set()
    parked_all_exact = bool(tail) and parked_id_valid_name

    for r in tail:
        h = r.get('host')
        f = r.get('follower')
        prs = parked_rows(r)
        if f is not None and not _seat_free(f):
            follower_detached_in_memory = False
        if len(prs) > 1 or (f is not None and bool(prs)):
            duplicate_in_tail = True
        if not _seat_free(h):
            host_dismount_seen = False
        p = prs[0] if len(prs) == 1 else None
        if not (p and exact_local_actor_ok(p, expected_kind=kind)):
            parked_all_exact = False
        else:
            parked_identities.add((p.get('id'), p.get('actor'), p.get('entity'),
                                   p.get('actor_id'), p.get('game_actor_id')))
        if not (p and _seat_free(p) and p.get('used') is False):
            parked_unoccupied = False
        if h and h.get('pos') and p and p.get('pos'):
            tail_pairs.append((h, p))

    all_tail_paired = bool(tail) and len(tail_pairs) == len(tail)
    handover_window_observed = bool(window_ok and all_tail_paired)
    host_tail_m = max((distance(tail_pairs[0][0]['pos'], h['pos']) for h, _ in tail_pairs), default=None) if tail_pairs else None
    parked_tail_m = max((distance(tail_pairs[0][1]['pos'], p['pos']) for _, p in tail_pairs), default=None) if tail_pairs else None
    host_still = bool(handover_window_observed and host_tail_m is not None and host_tail_m < host_stop_m)
    parked_still = bool(handover_window_observed and parked_tail_m is not None and parked_tail_m < stop_m)
    host_end = timed[-1].get('host') if timed else None
    parked_end = None
    if timed and parked_id:
        end_prs = parked_rows(timed[-1])
        parked_end = end_prs[0] if end_prs else None
    pos_err = distance(host_end['pos'], parked_end['pos']) if (host_end and host_end.get('pos') and parked_end and parked_end.get('pos')) else None
    hy, py = row_yaw_deg(host_end), row_yaw_deg(parked_end)
    yaw_err = abs(angle_diff_deg(hy, py)) if (hy is not None and py is not None) else None
    duration = (timed[-1]['t'] - timed[0]['t']) if len(timed) >= 2 else 0.0
    parked_identity_stable = bool(handover_window_observed and parked_all_exact and len(parked_identities) == 1)
    return dict(
        samples=len(timed),
        duration_s=round(duration, 2),
        follower_id=follower_id,
        parked_id=parked_id,
        follower_before=before_id,
        host_end=identity_of(host_end),
        parked_end=identity_of(parked_end),
        follower_present_end=bool(timed and timed[-1].get('follower') is not None),
        follower_detached_in_memory=bool(tail) and follower_detached_in_memory,
        follower_reappeared=follower_reappeared,
        parked_seen_t=round(parked_seen_t, 3) if parked_seen_t is not None else None,
        tail_s=round(tail_s, 2), tail_samples=len(tail), tail_span_s=round(tail_span, 2),
        tail_max_gap_s=round(tail_max_gap, 2),
        handover_window_observed=handover_window_observed,
        host_dismount_seen=bool(tail) and host_dismount_seen,
        host_tail_m=round(host_tail_m, 2) if host_tail_m is not None else None,
        parked_tail_m=round(parked_tail_m, 2) if parked_tail_m is not None else None,
        host_still_after_dismount=host_still,
        parked_still=parked_still,
        parked_identity_stable=parked_identity_stable,
        duplicate_copies_in_tail=duplicate_in_tail,
        parked_unoccupied=bool(tail) and parked_unoccupied,
        parked_pos_error_m=round(pos_err, 2) if pos_err is not None else None,
        parked_yaw_error_deg=round(yaw_err, 2) if yaw_err is not None else None,
    )


def judge_handover(ho, s, server_entry=None, server_event=False, detached_delta=0,
                   host_dismounted=False, host_has_no_copy=True):
    """Driver dismount + parked-owner handover acceptance checks."""
    if not ho:
        return dict(host_dismounted=False, follower_detached=False, parked_told_server=False,
                    parked_copy_present=False, parked_local_actor_valid=False, handover_no_duplicate_copy=False,
                    parked_unoccupied=False, handover_window_observed=False, parked_stopped=False,
                    parked_pose_matches=False, host_world_has_no_copy=False)
    want_ride = KINDS[s['kind']]['ride']
    parked_id = ho.get('parked_id')
    server_ok = (bool(server_entry) and bool(parked_id) and server_entry.get('id') == parked_id
                 and server_entry.get('kind') == want_ride and server_entry.get('pid') == HOST_PLAYER_ID
                 and bool(server_event))
    pos_err = ho.get('parked_pos_error_m')
    yaw_err = ho.get('parked_yaw_error_deg')
    pose_ok = (pos_err is not None and pos_err < s['handover_pos_m']
               and (yaw_err is None or yaw_err < s['handover_yaw_deg']))
    return dict(
        host_dismounted=bool(host_dismounted) and bool(ho.get('host_dismount_seen')),
        follower_detached=detached_delta > 0 and bool(ho.get('follower_detached_in_memory')) and not bool(ho.get('follower_reappeared')),
        parked_told_server=server_ok,
        parked_copy_present=bool(ho.get('parked_end') and ho['parked_end'].get('entity')),
        parked_local_actor_valid=bool(ho.get('parked_identity_stable')),
        handover_no_duplicate_copy=not bool(ho.get('duplicate_copies_in_tail')),
        parked_unoccupied=bool(ho.get('parked_unoccupied')),
        handover_window_observed=bool(ho.get('handover_window_observed')),
        parked_stopped=bool(ho.get('handover_window_observed') and ho.get('host_still_after_dismount') and ho.get('parked_still')),
        parked_pose_matches=pose_ok,
        host_world_has_no_copy=bool(host_has_no_copy),
    )


def live(tag):
    import kitenv
    N, DS = kitenv.N, kitenv.DS
    TOOLS, W, LAB = Path(kitenv.TOOLS), Path(kitenv.W), kitenv.LAB
    EV, PY = Path(N + '-live'), [*kitenv.WINPY]
    WIN = lambda path: smokelib.win(TOOLS / path)
    key = 'vf' + re.sub(r'\W', '', tag)
    run = kitenv.run_dir(f'vf-{tag}')
    s = settings()
    report = {'tag': tag, 'scenario': s['scenario'], 'settings': s, 'live_verified': False}
    ok = True
    started = time.time()
    runtime = Runtime('vehfollow', tag, N, DS, TOOLS, W, LAB, run)
    mods = [LAB / f's{slot}/redirect-data/mod/mod.json' for slot in (0, 1)]
    originals = [path.read_text() for path in mods]
    ds = smokelib.ds_runner(lambda: tag, runtime=lambda: runtime)
    until = smokelib.until_every(0.5)
    logs = smokelib.Logs(lambda slot: runtime.run(slot))
    log = lambda slot: logs(slot)

    def check(name, value):
        nonlocal ok
        report[name] = bool(value) if isinstance(value, bool) else value
        ok = ok and bool(value)
        return bool(value)

    def judge(name, value):
        return check(name, value)

    def pad(slot, *script, extra=15):
        mark = len(log(slot))
        ds(slot, 'pad', *script)
        ms = sum(int(w) for line in script for w in re.findall(r'^(?:key \S+|wait|tap \S+) (\d+)$', line))
        done = until(lambda: re.search(r'^PAD script (finished|FAILED)', log(slot)[mark:], re.M), ms / 1000 + extra, 0.5)
        return bool(done) and done.group(1) == 'finished'

    def place(at, heading, settle=2):
        mark = len(log(0))
        ds(0, 'cmd', 'puppet.ride', 'place', *(f'{v:.2f}' for v in at), f'{heading:.1f}')
        done = until(lambda: re.search(r'^RIDE place (done|refused|unavailable)', log(0)[mark:], re.M), 15)
        time.sleep(settle)
        return bool(done) and 'RIDE place done' in log(0)[mark:]

    def goto(slot, at, settle):
        mark = len(log(slot))
        ds(slot, 'cmd', 'puppet.ride', 'goto', *(f'{v:g}' for v in at))
        done = bool(until(lambda: 'RIDE goto done' in log(slot)[mark:], 60))
        time.sleep(settle)
        return done

    def pose_of(slot, entity):
        read = runtime.reader(slot, 'vehicles2_read.py', 'rider', entity)
        row = (read.get('entities') or {}).get(entity) or {}
        return row if 'pos' in row else None

    def read_once(entity, follower, all_online=False, host_online=False):
        cmd = [*PY, WIN(Path('vehfollow_read.py')), str(runtime.run(0)['pid']), entity, str(runtime.run(1)['pid']),
               '--follower', follower]
        if all_online:
            cmd.append('--all-online')
        if host_online:
            cmd.append('--host-online')
        res = subprocess.run(cmd, capture_output=True, text=True, timeout=30)
        return json.loads(res.stdout) if res.returncode == 0 and res.stdout.strip() else {}

    def start_watch(entity, follower, seconds, all_online=False):
        cmd = [*PY, WIN(Path('vehfollow_read.py')), str(runtime.run(0)['pid']), entity, str(runtime.run(1)['pid']),
               '--follower', follower, '--seconds', str(seconds), '--interval', str(s['interval']), '--stop-on-stdin']
        if all_online:
            cmd.append('--all-online')
        proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        import select
        ready, _, _ = select.select([proc.stdout], [], [], 15)
        line = proc.stdout.readline().strip() if ready else ''
        t0 = time.perf_counter() if line == 'ready' else None
        return proc, line == 'ready', t0

    def stop_watch(proc, error_key):
        if proc is None:
            return []
        try:
            out, err = proc.communicate(input='stop\n', timeout=30)
            lines = [line for line in out.splitlines() if line.strip() and line.strip() != 'ready']
            report[error_key] = err[-400:]
            return json.loads(lines[-1])['samples'] if lines else []
        except Exception as error:
            report[error_key] = repr(error)[-400:]
            proc.kill()
            return []

    def run_http(method, path, body=None, token=''):
        code = ("import json,sys,urllib.request as u\nb=sys.argv[3].encode() if sys.argv[3] else None\n"
                "r=u.Request(sys.argv[2],data=b,method=sys.argv[1])\n"
                "sys.argv[4] and r.add_header('X-Coop-Token',sys.argv[4])\n"
                "print(u.urlopen(r,timeout=5).read().decode())")
        result = subprocess.run(PY + ['-c', code, method, f'http://127.0.0.1:{PORT}/{key}{path}',
                                      json.dumps(body) if body is not None else '', token or ''],
                                capture_output=True, text=True, timeout=20)
        return json.loads(result.stdout) if result.stdout.strip() else {}

    def server_log():
        p = run / 'events.log'
        return p.read_text(errors='replace') if p.exists() else ''

    def configure(slot, tokens):
        c = runtime.config(originals[slot])
        c.update(server='127.0.0.1', session=json.loads(originals[0])['session'], provider='game', required=True,
                 self_tick=False, discovery=False, game_thread=True, puppet_probe=True, virtual_pad=True, partner_tag=True,
                 others=32, relay=f'127.0.0.1:{RPORT}', relay_key=key, relay_mode='broadcast', player_id=HOST_PLAYER_ID + slot,
                 nickname=NICKNAMES[slot], online_server=f'http://127.0.0.1:{PORT}/{key}/k/{ACCOUNTS[slot]}/auth/ds',
                 strand_token=tokens[slot], strand_notices=True, others_vehicles=True, parked_vehicles=True,
                 vehicle_drive=True, vehicle_drive_apply=True, debug_menu=(slot == 0))
        temporary = mods[slot].with_suffix('.tmp')
        temporary.write_text(json.dumps(c))
        temporary.replace(mods[slot])

    try:
        for slot in (0, 1):
            subprocess.run(['python3', str(TOOLS / 'savebase.py'), f's{slot}', BASELINE], check=True, capture_output=True)
        run.mkdir(parents=True, exist_ok=True)
        shutil.copy(W / 'world/build/openstrand-server.exe', run / 'openstrand-server.exe')
        runtime.spawn(['./openstrand-server.exe', '--port', str(PORT), '--data', 'world.json', '--log', 'events.log',
                       '--prefix', key, '--relay-port', str(RPORT), '--relay-key', key, '--policy', 'friends',
                       '--policy-set', 'rankings=off'],
                      cwd=run, stdin=subprocess.DEVNULL, stdout=open(run / 'server.out', 'w'), stderr=subprocess.STDOUT,
                      start_new_session=True)
        check('server_listening', until(lambda: 'listening' in (run / 'server.out').read_text(), 15))
        tokens = [None, None]
        for i, (who, shown) in enumerate(zip(ACCOUNTS, ('Host%20Sam', 'Visiting%20Sam'))):
            run_http('GET', f'/k/{who}/auth/ds?provider=steam&display_name={shown}&code=00')
            tokens[i] = run_http('POST', '/coop/notice-token', {'player': who}).get('token')
        check('tokens', all(tokens))
        if not all(tokens):
            raise SystemExit
        tag = tag + 'a'
        for slot in (0, 1):
            configure(slot, tokens)
        for slot in (1, 0):
            ds(slot, 'launch')
            check(f'in_world_s{slot}', 'AUTO in game' in (ds(slot, 'wait', 'AUTO in game', '240') or ''))
        if not (report.get('in_world_s0') and report.get('in_world_s1')):
            raise SystemExit
        check('vehicles_on_both', until(lambda: all('VEHICLES on' in log(slot) for slot in (0, 1)), 60))
        check('unavailable_none', not any(unavailable(log(slot)) for slot in (0, 1)))
        if has_handover(s):
            judge('parked_on_both', until(lambda: all('PARKED on' in log(slot) for slot in (0, 1)), 60))
            judge('parked_code_matches', all('PARKED unavailable' not in log(slot) for slot in (0, 1)))
        check('each_shows_the_other', until(
            lambda: all(re.search(r'^OTHERS near \d+ connected \d+ bodies made \d+ shown [1-9]', log(slot), re.M) for slot in (0, 1)), 90, 2))
        time.sleep(5)
        for slot in (0, 1):
            ds(slot, 'cmd', 'puppet.ride', 'on')
        check('host_goto', goto(0, s['at'], s['settle_s']))
        check('visitor_goto', goto(1, s['visitor_at'], s['settle_s']))
        kind, code = s['kind'], KINDS[s['kind']]['ride']
        mark = len(log(0))
        ds(0, 'cmd', 'puppet.menu', 'run', f'vehicles.{kind}', f"{s['ahead']:g}", '0', f"{s['up']:g}")
        from vehdrive_smoke import asked_spot, door_spots, find_vehicle, observed, on_foot, queued, riding, same_entity
        until(lambda: observed(log(0)[mark:]), 35, 1)
        text = log(0)[mark:]
        target, requested, seen = asked_spot(text, kind), queued(text), observed(text)
        time.sleep(2)
        probe = runtime.reader(0, 'bossprobe_read.py', 'actors', '1')
        found = find_vehicle(probe, kind, (seen or {}).get('actor'), target)
        check('host_truck_spawned', bool(found) and bool(found.get('entity')) and found.get('lod') == 2)
        report['spawn'] = dict(asked=target, id=requested, observed=seen, found=found,
                               lines=[line for line in text.splitlines() if line.startswith(('DEBUGMENU', 'DEBUGACTION', 'VEHICLEBODY'))][-20:])
        if not found or not found.get('entity'):
            raise SystemExit
        entity = found['entity']
        vehicle = pose_of(0, entity)
        check('host_vehicle_pose', bool(vehicle))
        if not vehicle:
            raise SystemExit
        mounted = None
        for name, at, heading in door_spots(vehicle, kind):
            place(at, heading)
            mark = len(log(0))
            pad(0, 'key F 300', 'wait 500')
            mounted = until(lambda: riding(log(0)[mark:], code), 12, 0.5)
            report.setdefault('mount_tries', []).append(dict(door=name, riding=mounted))
            if mounted:
                break
        check('host_mounted', bool(mounted))
        check('host_mounted_the_spawned_vehicle', same_entity(mounted, entity))
        if not mounted:
            raise SystemExit
        check('drive_attached', until(lambda: bool(attached_id(log(1))), s['attach_s'], 1))
        follower = attached_id(log(1))
        report['follower_id'] = follower
        check('drive_attached_id', bool(re.findall(r'^ydrive-\d+$', follower or '')))
        check('drive_counters_visitor', until(lambda: (lambda c: bool(c and c['attached'] and c['heard'] and c['velocity_sets']))(counter(log(1))), 30, 1))
        check('drive_counters_host', until(lambda: (lambda c: bool(c and c['said']))(counter(log(0))), 30, 1))
        if not follower:
            raise SystemExit
        process, ready_ok, watch_t0 = None, False, None
        try:
            process, ready_ok, watch_t0 = start_watch(entity, follower, capture_seconds(s))
        except Exception as error:
            report['watch_start_error'] = repr(error)[-300:]
        check('watch_ready', ready_ok)
        drive_pad_ok = pad(0, *drive_script(s))
        check('host_drive_pad', drive_pad_ok)
        brake_done_t = round(time.perf_counter() - watch_t0, 3) if watch_t0 is not None else None
        host_wait = wait_host_stationary(lambda: pose_of(0, entity), s['hold_s'], s['stop_wait_s'], s['host_stop_m'])
        report['brake_done_t'] = brake_done_t
        report['host_stop_wait'] = host_wait
        time.sleep(max(s['interval'] * 2, 0.2))
        samples = stop_watch(process, 'watch_error')
        track = tracking(samples, tail_s=s['tail_s'], after_t=brake_done_t, host_stop_m=s['host_stop_m'])
        sy = steering_yaw(samples, after_t=brake_done_t, min_steer=s['min_steer'])
        report['tracking'] = track
        report['steering_yaw'] = sy
        report['samples'] = samples
        verdicts = judge_tracking(track, s)
        check('tracking_samples', verdicts['tracking_samples'])
        first = follower_row([row['follower'] for row in samples if row.get('follower')], follower)
        check('follower_entity', bool(first and first.get('entity')))
        report['f3_actor'] = {k: first.get(k) for k in ('id', 'kind', 'actor', 'entity', 'vt', 'game_actor_id', 'game_actor_valid')} if first else None
        if track:
            check('host_moved', verdicts['host_moved'])
            check('follower_moved', verdicts['follower_moved'])
            check('follower_followed', verdicts['follower_followed'])
            check('stop_window_observed', verdicts['stop_window_observed'])
            check('host_stopped', verdicts['host_stopped'])
            check('follower_stopped', verdicts['follower_stopped'])
        if has_turn(s):
            tv = judge_turn(sy, s)
            judge('host_steer_read', tv['host_steer_read'])
            judge('follower_steer_read', tv['follower_steer_read'])
            judge('steer_sign_aligned', tv['steer_sign_aligned'])
            judge('host_turned', tv['host_turned'])
            judge('follower_turned', tv['follower_turned'])
            judge('yaw_followed', tv['yaw_followed'])
        if has_handover(s):
            c1_before = counter(log(1)) or {}
            detached_before = c1_before.get('detached', 0)
            mark_s0, mark_s1 = len(log(0)), len(log(1))
            known_parked = set(parked_left_ids(log(0)))
            pre_follower = next((row['follower'] for row in reversed(samples) if row.get('follower')), first)
            ho_proc, ho_ready, _ = None, False, None
            try:
                ho_proc, ho_ready, _ = start_watch(entity, follower, handover_capture_seconds(s), all_online=True)
            except Exception as error:
                report['handover_watch_start_error'] = repr(error)[-300:]
            judge('handover_watch_ready', ho_ready)
            dismounted = False
            for _ in range(3):
                m_off = len(log(0))
                pad(0, 'key F 300', 'wait 500')
                if until(lambda: on_foot(log(0)[m_off:]), 8, 0.5):
                    dismounted = True
                    break
            ho_deadline = time.monotonic() + s['handover_wait_s']
            rem = lambda: max(1.0, ho_deadline - time.monotonic())
            parked_id = until(
                lambda: next((vid for vid in reversed(parked_left_ids(log(0)[mark_s0:])) if vid not in known_parked), None),
                rem(), 0.5,
            )
            until(lambda: ((counter(log(1)) or {}).get('detached', 0) > detached_before), rem(), 0.5)
            server_entry = None
            if parked_id:
                def find_server_entry():
                    doc = run_http('GET', '/coop/vehicles', token=tokens[1])
                    return next((v for v in (doc.get('vehicles') or []) if v.get('id') == parked_id), None)
                server_entry = until(find_server_entry, min(20.0, rem()), 1.0)
                until(lambda: any(v.get('id') == parked_id and v.get('entity')
                                  for v in (read_once(entity, follower, all_online=True).get('online') or [])),
                      rem(), 1.0)
            time.sleep(s['handover_hold_s'] + max(s['interval'] * 2, 0.2))
            ho_samples = stop_watch(ho_proc, 'handover_watch_error')
            final_snap = read_once(entity, follower, all_online=True, host_online=True)
            host_has_no_copy = bool(parked_id) and not any(v.get('id') == parked_id for v in (final_snap.get('host_online') or []))
            c1_after = counter(log(1)) or {}
            detached_delta = c1_after.get('detached', 0) - detached_before
            srv_ev = server_parked_event(server_log(), parked_id)
            ho = handover_transition(ho_samples, follower, parked_id, kind, pre_follower=pre_follower,
                                     tail_s=s['handover_tail_s'], host_stop_m=s['host_stop_m'], stop_m=s['stop_m'])
            ho['detached_delta'] = detached_delta
            ho['server_entry'] = server_entry
            ho['server_event_seen'] = srv_ev
            ho['display_hidden'] = parked_display_hidden(log(1)[mark_s1:])
            ho['host_world_has_no_copy'] = host_has_no_copy
            report['handover'] = ho
            report['handover_samples'] = ho_samples
            hv = judge_handover(ho, s, server_entry=server_entry, server_event=srv_ev,
                                detached_delta=detached_delta, host_dismounted=dismounted,
                                host_has_no_copy=host_has_no_copy)
            judge('host_dismounted', hv['host_dismounted'])
            judge('follower_detached', hv['follower_detached'])
            judge('parked_told_server', hv['parked_told_server'])
            judge('parked_copy_present', hv['parked_copy_present'])
            judge('parked_local_actor_valid', hv['parked_local_actor_valid'])
            judge('handover_no_duplicate_copy', hv['handover_no_duplicate_copy'])
            judge('parked_unoccupied', hv['parked_unoccupied'])
            judge('handover_window_observed', hv['handover_window_observed'])
            judge('parked_stopped', hv['parked_stopped'])
            judge('parked_pose_matches', hv['parked_pose_matches'])
            judge('host_world_has_no_copy', hv['host_world_has_no_copy'])
        report['counters_s0'] = counter(log(0))
        report['counters_s1'] = counter(log(1))
        report['lines_s0'] = [line for line in log(0).splitlines() if line.startswith(('VEHICLE-DRIVE', 'VEHICLES', 'RIDE', 'DEBUGACTION', 'PARKED'))][-25:]
        report['lines_s1'] = [line for line in log(1).splitlines() if line.startswith(('VEHICLE-DRIVE', 'VEHICLES', 'PARKED'))][-25:]
        check('alive', ds(0, 'alive') == 'True' and ds(1, 'alive') == 'True')
    except SystemExit:
        ok = False
    except Exception as error:
        import traceback
        ok = False
        report['error'] = traceback.format_exc()[-800:]
    finally:
        runtime.cleanup(mods, originals, check)
        report['ending'] = runtime.ending
        report['pass'] = ok
        report['live_verified'] = ok
        report['seconds'] = round(time.time() - started)
        print(json.dumps(report, indent=1, ensure_ascii=False))
        sys.exit(0 if report['pass'] else 1)


if __name__ == '__main__':
    entry('vehfollow', __doc__, __file__, extra=plan_extra)
    sys.exit(live(sys.argv[1]))
