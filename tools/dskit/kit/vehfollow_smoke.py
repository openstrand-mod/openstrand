#!/usr/bin/env python3
"""F1 acceptance: a remote driver's real vehicle is followed by a real vehicle in the other game.

Two group-play copies on openstrand-server, ep3-28h. Both run `vehicle_drive` and `vehicle_drive_apply` (plus
`others_vehicles` and `parked_vehicles`), so the visitor makes the mod's real follower vehicle `ydrive-<player>` for
the host, attaches the game's NPC drive controller to it and feeds it the host's DRIVE stream. The host spawns a
debug-menu truck (or bike), mounts it with pad.script only and drives it; the visitor is never driven. Usage:
vehfollow_smoke.py TAG [--dry|--plan]  (dskit smoke vehfollow TAG)

Stages:
  setup     both copies in the world, `VEHICLES on` and each shows the other.
  spawn     host goto VEHFOLLOW_AT (1145,295,165), `puppet.menu run vehicles.KIND 8 0 1`; the actor and its body
            entity are read with bossprobe_read.py (the vehdrive smoke's rules).
  mount     host placed at a door (vehdrive's door_spots), pad F until `RIDE local kind=2` (truck) or 1 (bike); the
            RIDE vehicle is the spawned entity.
  attach    visitor's log: `VEHICLE-DRIVE attached a follower to ydrive-<player>`, then its counters show `heard`,
            `attached` and `velocity sets` above zero. The host's counters show `said` above zero.
  drive     pad W for VEHFOLLOW_DRIVE_MS (12000), then pad S for VEHFOLLOW_BRAKE_MS (2000), then hold until the
            host vehicle is observed stationary for VEHFOLLOW_HOLD_S (5 s, up to VEHFOLLOW_STOP_WAIT_S 20 s) while
            vehfollow_read.py samples the host entity and the visitor's follower entity together at
            VEHFOLLOW_INTERVAL (0.1 s) until stopped on stdin: both places, the follower's GameActor id +0x314
            (0x1fffff = invalid; the F3 display-vehicle blocker) and the position error. The report keeps the
            samples, host/follower path and speed, whole-run and pre-hold mean/max/end error, and the observed
            post-brake stationary host and follower tail movement.

Pass: both worlds and both vehicles on, host mounted, host said, visitor heard and attached, velocity sets, the
follower entity exists, the drive/brake pad finished, host and follower each moved over VEHFOLLOW_MIN_M (8 m), the
whole-run and pre-hold mean position error are under VEHFOLLOW_MAX_ERROR_M (10 m), a full post-brake stationary host
window (VEHFOLLOW_TAIL_S 3 s, host under VEHFOLLOW_HOST_STOP_M 1 m) was observed, the follower moved under
VEHFOLLOW_STOP_M (3 m) during that stationary window, and the standard ending passes. GameActor validity is reported
as evidence and never judged: this harness does not use the follower for native boarding.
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
KINDS = dict(truck=dict(ride=2), bike=dict(ride=1))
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
    kind = os.environ.get('VEHFOLLOW_KIND', 'truck').strip()
    if kind not in KINDS:
        raise ValueError('VEHFOLLOW_KIND: truck or bike')
    drive_ms = int(os.environ.get('VEHFOLLOW_DRIVE_MS', '12000'))
    brake_ms = int(os.environ.get('VEHFOLLOW_BRAKE_MS', '2000'))
    min_m = float(os.environ.get('VEHFOLLOW_MIN_M', '8'))
    max_error_m = float(os.environ.get('VEHFOLLOW_MAX_ERROR_M', '10'))
    stop_m = float(os.environ.get('VEHFOLLOW_STOP_M', '3'))
    host_stop_m = float(os.environ.get('VEHFOLLOW_HOST_STOP_M', '1'))
    tail_s = float(os.environ.get('VEHFOLLOW_TAIL_S', '3'))
    hold_s = float(os.environ.get('VEHFOLLOW_HOLD_S', '5'))
    stop_wait_s = float(os.environ.get('VEHFOLLOW_STOP_WAIT_S', '20'))
    attach_s = int(os.environ.get('VEHFOLLOW_ATTACH_S', '90'))
    interval = float(os.environ.get('VEHFOLLOW_INTERVAL', '0.1'))
    if (drive_ms < 3000 or brake_ms < 500 or min_m <= 0 or max_error_m <= 0 or stop_m <= 0
            or host_stop_m <= 0 or host_stop_m > stop_m or tail_s <= 0 or hold_s < tail_s
            or stop_wait_s < hold_s or attach_s < 10 or interval <= 0):
        raise ValueError('VEHFOLLOW_DRIVE_MS>=3000, BRAKE_MS>=500, MIN_M/MAX_ERROR_M/STOP_M/TAIL_S/INTERVAL>0, '
                         '0<HOST_STOP_M<=STOP_M, TAIL_S<=HOLD_S<=STOP_WAIT_S, ATTACH_S>=10')
    return dict(kind=kind, at=places(os.environ.get('VEHFOLLOW_AT', '1145,295,165')),
                visitor_at=places(os.environ.get('VEHFOLLOW_VISITOR_AT', '1151,295,165')),
                ahead=float(os.environ.get('VEHFOLLOW_AHEAD', '8')), up=float(os.environ.get('VEHFOLLOW_UP', '1')),
                drive_ms=drive_ms, brake_ms=brake_ms, min_m=min_m, max_error_m=max_error_m, attach_s=attach_s,
                interval=interval, stop_m=stop_m, host_stop_m=host_stop_m, tail_s=tail_s, hold_s=hold_s,
                stop_wait_s=stop_wait_s, settle_s=int(os.environ.get('VEHFOLLOW_SETTLE', '8')))


def capture_seconds(s):
    """Safety ceiling (seconds) for vehfollow_read.py: covers drive, brake, pad overhead, and full stationary wait."""
    return round(s['drive_ms'] / 1000.0 + s['brake_ms'] / 1000.0 + s['stop_wait_s'] + 25.0, 2)


def plan_extra():
    s = settings()
    return dict(settings=s, writes_game=True, live_verified=False, copies=2, baseline=BASELINE,
                steps=[f'both: launch on one loopback server with vehicle_drive, vehicle_drive_apply, others_vehicles and parked_vehicles',
                       f'host: goto {s["at"]}; visitor: goto {s["visitor_at"]}',
                       f'host: puppet.menu run vehicles.{s["kind"]} {s["ahead"]:g} 0 {s["up"]:g}; read the actor and body (bossprobe_read.py)',
                       'host: place at each door and pad F until RIDE local kind=%d' % KINDS[s['kind']]['ride'],
                       'visitor log: VEHICLE-DRIVE attached a follower to ydrive-<player>; heard and velocity sets above zero',
                       (f'host: pad W {s["drive_ms"]} ms, brake S {s["brake_ms"]} ms, then hold until host is stationary '
                        f'for {s["hold_s"]:g} s (max {s["stop_wait_s"]:g} s); vehfollow_read.py samples both poses '
                        f'every {s["interval"]:g} s until stopped on stdin'),
                       'report: positions, whole-run and pre-hold error, observed stationary host and follower tail, GameActor id +0x314 (F3 evidence only)',
                       'ending: stop, configs restored, fault records, saves, both slots verified, ep1 restored'],
                findings=['tracking (samples, host/follower moved, speeds, mean/drive_mean/max/end error, observed stationary host and follower tail)',
                          'host_stop_wait (observed, waited_s, still_s, reads)',
                          'f3_actor (id, kind, actor, entity, vt, game_actor_id, game_actor_valid: evidence only)',
                          'counters_s0, counters_s1, lines_s0, lines_s1'])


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


def follower_row(vehicles, wanted=None):
    """The follower in a vehfollow_read.py vehicle list: WANTED first, else the first ydrive- id with an entity."""
    exact = [v for v in vehicles or [] if wanted and v.get('id') == wanted]
    if exact:
        return exact[0]
    return next((v for v in vehicles or [] if (v.get('id') or '').startswith('ydrive-') and v.get('entity')), None)


def distance(a, b):
    return math.dist(a[:3], b[:3])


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
    tail_start = end_t - tail_s
    tail = [s for s in pairs if s['t'] >= tail_start - 1e-9]
    tail_span = (tail[-1]['t'] - tail[0]['t']) if len(tail) >= 2 else 0.0
    tail_max_gap = max((b['t'] - a['t'] for a, b in zip(tail, tail[1:])), default=tail_s)
    min_span = max(0.0, tail_s - min(0.5, tail_s / 3.0))
    after_ok = after_t is None or (bool(tail) and tail[0]['t'] >= after_t - 1e-9)
    stop_window_observed = (len(tail) >= 2 and pairs[0]['t'] <= tail_start + 1e-9
                            and tail_span >= min_span - 1e-9 and tail_max_gap <= 1.0 + 1e-9 and after_ok)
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


def live(tag):
    import kitenv
    N, DS = kitenv.N, kitenv.DS
    TOOLS, W, LAB = Path(kitenv.TOOLS), Path(kitenv.W), kitenv.LAB
    EV, PY = Path(N + '-live'), [*kitenv.WINPY]
    WIN = lambda path: smokelib.win(TOOLS / path)
    key = 'vf' + re.sub(r'\W', '', tag)
    run = kitenv.run_dir(f'vf-{tag}')
    s = settings()
    report = {'tag': tag, 'settings': s, 'live_verified': False}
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

    def run_http(method, path, body=None, token=''):
        code = ("import json,sys,urllib.request as u\nb=sys.argv[3].encode() if sys.argv[3] else None\n"
                "r=u.Request(sys.argv[2],data=b,method=sys.argv[1])\n"
                "sys.argv[4] and r.add_header('Authorization','Bearer '+sys.argv[4])\n"
                "print(u.urlopen(r,timeout=5).read().decode())")
        result = subprocess.run(PY + ['-c', code, method, f'http://127.0.0.1:{PORT}/{key}{path}',
                                      json.dumps(body) if body is not None else '', token or ''],
                                capture_output=True, text=True, timeout=20)
        return json.loads(result.stdout) if result.stdout.strip() else {}

    def configure(slot, tokens):
        c = runtime.config(originals[slot])
        c.update(server='127.0.0.1', session=json.loads(originals[0])['session'], provider='game', required=True,
                 self_tick=False, discovery=False, game_thread=True, puppet_probe=True, virtual_pad=True, partner_tag=True,
                 others=32, relay=f'127.0.0.1:{RPORT}', relay_key=key, relay_mode='broadcast', player_id=201 + slot,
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
        from vehdrive_smoke import asked_spot, door_spots, find_vehicle, observed, queued, riding, same_entity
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
        watch_ready = [None]
        watch_t0 = None
        process = None
        try:
            target_reader = WIN(Path('vehfollow_read.py'))
            process = subprocess.Popen([*PY, target_reader, str(runtime.run(0)['pid']), entity, str(runtime.run(1)['pid']),
                                        '--follower', follower, '--seconds', str(capture_seconds(s)),
                                        '--interval', str(s['interval']), '--stop-on-stdin'],
                                       stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
            import select
            ready, _, _ = select.select([process.stdout], [], [], 15)
            watch_ready[0] = process.stdout.readline().strip() if ready else ''
            if watch_ready[0] == 'ready':
                watch_t0 = time.perf_counter()
        except Exception as error:
            report['watch_start_error'] = repr(error)[-300:]
        check('watch_ready', watch_ready[0] == 'ready')
        drive_pad_ok = pad(0, f'key W {s["drive_ms"]}', 'wait 500', f'key S {s["brake_ms"]}', 'wait 500')
        check('host_drive_pad', drive_pad_ok)
        brake_done_t = round(time.perf_counter() - watch_t0, 3) if watch_t0 is not None else None
        host_wait = wait_host_stationary(lambda: pose_of(0, entity), s['hold_s'], s['stop_wait_s'], s['host_stop_m'])
        report['brake_done_t'] = brake_done_t
        report['host_stop_wait'] = host_wait
        time.sleep(max(s['interval'] * 2, 0.2))
        samples = []
        if process is not None:
            try:
                out, err = process.communicate(input='stop\n', timeout=30)
                lines = [line for line in out.splitlines() if line.strip() and line.strip() != 'ready']
                samples = json.loads(lines[-1])['samples'] if lines else []
                report['watch_error'] = err[-400:]
            except Exception as error:
                report['watch_error'] = repr(error)[-400:]
                process.kill()
        track = tracking(samples, tail_s=s['tail_s'], after_t=brake_done_t, host_stop_m=s['host_stop_m'])
        report['tracking'] = track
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
        report['counters_s0'] = counter(log(0))
        report['counters_s1'] = counter(log(1))
        report['lines_s0'] = [line for line in log(0).splitlines() if line.startswith(('VEHICLE-DRIVE', 'VEHICLES', 'RIDE', 'DEBUGACTION'))][-20:]
        report['lines_s1'] = [line for line in log(1).splitlines() if line.startswith(('VEHICLE-DRIVE', 'VEHICLES', 'PARKED'))][-20:]
        check('alive', ds(0, 'alive') == 'True' and ds(1, 'alive') == 'True')
    except SystemExit:
        ok = False
    except Exception as error:
        import traceback
        ok = False
        report['error'] = traceback.format_exc()[-800:]
    finally:
        runtime.cleanup(mods, originals, check)
        report['pass'] = ok
        report['live_verified'] = ok
        report['seconds'] = round(time.time() - started)
        print(json.dumps(report, indent=1, ensure_ascii=False))
        sys.exit(0 if report['pass'] else 1)


if __name__ == '__main__':
    entry('vehfollow', __doc__, __file__, extra=plan_extra)
    sys.exit(live(sys.argv[1]))
