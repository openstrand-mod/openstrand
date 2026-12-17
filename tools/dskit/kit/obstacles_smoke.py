#!/usr/bin/env python3
"""One copy: the mod's ray and spotcheck lines against a real obstacle, and an obstacle-aware walk into it.
Usage: obstacles_smoke.py TAG [--dry|--plan]  (dskit smoke obstacles TAG)

s0 on the Episode 3 baseline (ep3-28h) with game_thread and puppet_probe, put at OBSTACLES_AT (default 668,252,175: the
rescue and pullfree smokes' start by the BT area, where a blind walk to the gazers went into a rock).
  1. The obstacle: waist-high rays (`ray`, mod/groundz.h) in a fan around the bearing to OBSTACLES_TOWARD (default
     631,258, the gazers), OBSTACLES_FAN_M long; the nearest hit at least OBSTACLE_MIN_M away is what a porter walking
     there meets (live, ob1-ob4: rocks of knee to waist height on a rising rocky slope, hit layer 41 or 1; no free-standing
     rock taller than 1.3 m within 45 m). With none, the next place of OBSTACLES_AT (default `668,252,175;1145,295,165`).
  2. The same ray with each layer of LAYERS (`layers`: which see it, hit layer and kind); `ray_stops_at_obstacle`: the
     walking layer's ray (no layer given) stops again within 0.3 m.
  3. `spotcheck` of three points: 0.6 m behind the obstacle's face and 0.5 m under the hit, 1.5 m under the porter's feet,
     and the feet. Behind the face: inside or underground, nudged 0..4 m to a point the mod calls clear that rays of the
     smoke's own confirm (ground within 0.5 m under it, nothing within 1.8 m over it); under: underground, nudged to
     within 0.5 m of the feet's height; the feet: clear, not moved.
  4. The porter is put 6 m before the obstacle and walks (walkto.py, obstacle_walk.py) to 4 m beyond the hit:
     `walk_result` arrived (the presence log puts him within 2 m of the target) or stuck with evidence (positions and
     headings tried); never a W held into it until a timeout.
Pass: in the world, an obstacle found, the ray stops at it, the three spotchecks, the walk resolved, alive, no fault record,
both slots verify. Nothing is written to the game but the porter's place (puppet.ride) and his keys."""
import argparse, json, math, os, re, subprocess, sys, time
import smokelib
from pathlib import Path

BASELINE = 'ep3-28h'
CONFIG = dict(game_thread=True, puppet_probe=True)
# Places tried in turn until a waist ray meets something: the rescue start by the BT area, then by Lake Knot City.
PLACES = [tuple(float(v) for v in p.split(',')) for p in os.environ.get('OBSTACLES_AT', '668,252,175;1145,295,165').split(';') if p.strip()]
AT = PLACES[0]
TOWARD = tuple(float(v) for v in os.environ.get('OBSTACLES_TOWARD', '631,258').split(','))
FAN_M = float(os.environ.get('OBSTACLES_FAN_M', '30'))
FAN = tuple(range(-60, 61, 10))
LAYERS = (8, 0x4f, 0x2f, 9, 0x0e, 0x22)
WAIST = 1.0
OBSTACLE_MIN_M = 4.0
SETTLE = int(os.environ.get('OBSTACLES_SETTLE', '20'))
RAY = re.compile(r'^RAY (\d+) layer (\d+) hits (\d+)(?: first (\S+) (\S+) (\S+) dist (\S+) hitlayer (\S+) kind (\S+))?', re.M)
GZ = re.compile(r'^GROUNDZ (\S+) (\S+) (\S+) (.*)$', re.M)
SPOT = re.compile(r'^SPOTCHECK (\S+) (\S+) (\S+) verdict (\w+) above (\S+) support (\d) closed (\d+)/(\d+) roof (\S+) '
                  r'nudged (\S+) (\S+) (\S+) moved (\S+) after (\w+) tried (\d+) why (.*)$', re.M)


def unit(yaw):
    r = math.radians(yaw); return math.sin(r), math.cos(r)


def bearing(a, b):
    return math.degrees(math.atan2(b[0] - a[0], b[1] - a[1])) % 360


def rays_text(rays):
    return ';'.join(' '.join(f'{v:.2f}' for v in r[:6]) + (f' {r[6]}' if len(r) > 6 else '') for r in rays)


def parse_rays(text):
    """{i: dict(layer, hits, first, dist, hitlayer, kind)} of the RAY lines."""
    out = {}
    for m in RAY.finditer(text):
        i = int(m.group(1))
        out[i] = dict(layer=int(m.group(2)), hits=int(m.group(3)))
        if m.group(4):
            out[i].update(first=[float(m.group(k)) for k in (4, 5, 6)], dist=float(m.group(7)), hitlayer=m.group(8), kind=m.group(9))
    return out


def parse_spots(text):
    out = []
    for m in SPOT.finditer(text):
        g = m.groups()
        out.append(dict(at=[float(v) for v in g[0:3]], verdict=g[3], above=float(g[4]), support=g[5] == '1', closed=f'{g[6]}/{g[7]}',
                        roof=float(g[8]), nudged=[float(v) for v in g[9:12]], moved=float(g[12]), after=g[13], tried=int(g[14]), why=g[15]))
    return out


def obstacle_from(fan):
    """The nearest waist-ray hit of the fan at least OBSTACLE_MIN_M away: (heading, the ray, its result), or None. FAN:
    [(heading, ray, result)]."""
    hits = [(r['dist'], h, ray, r) for h, ray, r in fan if r.get('first') and r.get('dist') is not None and r['dist'] >= OBSTACLE_MIN_M]
    if not hits: return None
    _, h, ray, r = min(hits, key=lambda x: x[0])
    return h, ray, r


def inside_ok(spot, stand):
    """A point behind the obstacle's face: judged inside or underground, moved 0..4 m to a point the mod calls clear, and
    our own rays agree (STAND: the ground found under the nudged point within 0.5 m of it, nothing within 1.8 m over it)."""
    if not spot or spot['verdict'] not in ('inside', 'underground') or spot['after'] != 'clear' or not 0 < spot['moved'] <= 4.01:
        return False
    return bool(stand) and stand.get('ground') is not None and abs(stand['ground'] - spot['nudged'][2]) < 0.5 and not stand.get('head_hit')


def off_line(a, b, q):
    """Signed distance of Q from the line A -> B (m, + to the left)."""
    dx, dy = b[0] - a[0], b[1] - a[1]; n = math.hypot(dx, dy) or 1.0
    return (dx * (q[1] - a[1]) - dy * (q[0] - a[0])) / n


def plan():
    return dict(feature='obstacles', copies=1, slot=0, baseline=BASELINE, config=CONFIG, at=PLACES, toward=TOWARD, fan_deg=FAN, fan_m=FAN_M,
                layers=LAYERS, steps=['until UI state: gameplay', f'goto {AT}', f'{SETTLE} s', 'ray fan (waist) -> the nearest hit at least 4 m away',
                                      'that ray with each layer', 'spotcheck behind the face / under / feet', 'place 6 m before the hit',
                                      'walkto.py to 4 m past the hit'],
                writes_game=False, live_verified=False,
                pass_requires=['in_world', 'obstacle_found', 'ray_stops_at_obstacle', 'spot_inside', 'spot_under', 'spot_feet', 'walk_resolved',
                               'alive', 'no_fault_records', 'verify_s0', 'verify_s1'])


def live(tag):
    import kitenv
    from spawnprobe_smoke import wait_play, goto
    N = kitenv.N; DS = kitenv.DS; TOOLS = Path(kitenv.TOOLS); LAB = kitenv.LAB; EV = Path(N + '-live')
    report = {'tag': tag}; t0 = time.time(); ok = True
    ds = smokelib.ds_runner(tag, slot=0)
    until = smokelib.until_every(0.3)
    log = smokelib.own_log(EV, lambda: tag)
    def check(name, value):
        nonlocal ok
        report[name] = value; ok = ok and (bool(value) or name == 'saves_unchanged')
        if name == 'saves_unchanged' and not value: report.setdefault('warnings', []).append('the real saves changed or could not be compared (not a failure)')
    def ask(verb, text, end, secs=10):
        mark = len(log()); ds('cmd', 'puppet.cargo', verb, text)
        until(lambda: re.search(end, log()[mark:], re.M), secs)
        return log()[mark:]
    def feet():
        import obstacle_walk as ow
        for _ in range(20):
            p = ow.read_pose(ow.presence_file(0, tag))
            if p: return p
            time.sleep(0.5)
        return None
    def ground(points):
        """groundz of each point (its Z the hint): the heights, None where nothing was hit."""
        mark = len(log()); ds('cmd', 'puppet.cargo', 'groundz', ';'.join(f'{x:.2f} {y:.2f} {z:.2f}' for x, y, z in points))
        until(lambda: len(GZ.findall(log()[mark:])) >= len(points), 10)
        rows = GZ.findall(log()[mark:])[:len(points)]
        out = []
        for r in rows:
            try: out.append(float(r[2]) if r[3].startswith('ground') else None)
            except ValueError: out.append(None)
        return out + [None] * (len(points) - len(out))
    M = LAB / 's0/redirect-data/mod/mod.json'; original = M.read_text()
    try:
        subprocess.run(['python3', str(TOOLS / 'savebase.py'), 's0', BASELINE], check=True, capture_output=True)
        c = json.loads(original); c.update(CONFIG)
        tmp = M.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(M)
        report['launch'] = ds('launch')[-60:]
        check('in_world', 'AUTO in game' in (ds('wait', 'AUTO in game', '240') or ''))
        if not report['in_world']: raise SystemExit
        report['play'] = wait_play(ds, log)
        found = []; report['places'] = []
        for at in PLACES:
            place = dict(asked=at); report['places'].append(place)
            done, place['goto_answers'] = goto(ds, log, at); time.sleep(SETTLE)
            f = feet(); place['feet'] = f
            if not f: continue
            x0, y0, z0 = f[0], f[1], f[2]; b = bearing((x0, y0), TOWARD) if at == PLACES[0] else f[3]; place['bearing'] = round(b, 1)
            # 1. the fan: waist rays toward the gazers; the nearest hit is what a porter walking there meets
            fan_rays = []
            for d in FAN:
                dx, dy = unit(b + d); fan_rays.append((x0, y0, z0 + WAIST, x0 + dx * FAN_M, y0 + dy * FAN_M, z0 + WAIST))
            res = parse_rays(ask('ray', rays_text(fan_rays), r'^RAY end'))
            fan = [((b + d) % 360, fan_rays[i], res.get(i, {})) for i, d in enumerate(FAN)]
            place['fan'] = [dict(heading=round(h, 1), dist=r.get('dist'), hitlayer=r.get('hitlayer'), kind=r.get('kind')) for h, _, r in fan]
            found = obstacle_from(fan)
            if found: break
        report['feet'] = f
        check('obstacle_found', bool(found))
        if not found: raise SystemExit
        heading, one, hit = found; dx, dy = unit(heading); near = hit['dist']; hx, hy, hz = hit['first']
        # 2. the same ray again with each layer of LAYERS
        lr = parse_rays(ask('ray', rays_text([one] + [one + (L,) for L in LAYERS]), r'^RAY end'))
        report['layers'] = {('default' if i == 0 else f'0x{LAYERS[i - 1]:x}'): dict(dist=r.get('dist'), hitlayer=r.get('hitlayer'), kind=r.get('kind'))
                            for i, r in sorted(lr.items())}
        check('ray_stops_at_obstacle', lr.get(0, {}).get('dist') is not None and abs(lr[0]['dist'] - near) < 0.3)
        report['obstacle'] = dict(heading=round(heading, 1), near_m=near, hit=hit['first'], hitlayer=hit.get('hitlayer'), kind=hit.get('kind'))
        # 3. spotchecks: behind the face (0.6 m in, half a metre under the hit), under the feet, the feet
        inside = (hx + dx * 0.6, hy + dy * 0.6, hz - 0.5)
        under = (x0, y0, z0 - 1.5)
        spots = parse_spots(ask('spotcheck', ';'.join(f'{x:.2f} {y:.2f} {z:.2f}' for x, y, z in (inside, under, (x0, y0, z0))), r'^SPOTCHECK end', 20))
        report['spots'] = spots
        sp = spots + [None] * (3 - len(spots))
        stand = None
        if sp[0] and sp[0]['moved'] > 0:   # the nudged point, judged by rays of our own: ground under it, nothing over the head
            nx, ny, nz = sp[0]['nudged']
            r = parse_rays(ask('ray', rays_text([(nx, ny, nz + 1.5, nx, ny, nz - 1.5), (nx, ny, nz + 0.1, nx, ny, nz + 1.8)]), r'^RAY end'))
            stand = dict(ground=r.get(0, {}).get('first', [None] * 3)[2], head_hit=r.get(1, {}).get('hits', 0) > 0)
        report['stand'] = stand
        check('spot_inside', inside_ok(sp[0], stand))
        check('spot_under', bool(sp[1]) and sp[1]['verdict'] == 'underground' and sp[1]['after'] == 'clear' and abs(sp[1]['nudged'][2] - z0) < 0.5)
        check('spot_feet', bool(sp[2]) and sp[2]['verdict'] == 'clear' and sp[2]['moved'] == 0)
        # 4. the walk into the obstacle
        start = (x0 + dx * max(0.0, near - 6), y0 + dy * max(0.0, near - 6)); target = (hx + dx * 4, hy + dy * 4)
        sz = ground([(start[0], start[1], z0 + 2)])[0] or z0
        report['walk_from'] = [round(v, 2) for v in start]; report['walk_to'] = [round(v, 2) for v in target]
        ds('cmd', 'puppet.ride', 'place', f'{start[0]:.2f}', f'{start[1]:.2f}', f'{sz + 0.2:.2f}', f'{(90 - heading) % 360:.1f}'); time.sleep(4)   # place: 0 = +x
        w = subprocess.run(['python3', '-B', str(TOOLS / 'walkto.py'), '0', tag, f'{target[0]:.2f}', f'{target[1]:.2f}', '1.5'],
                           capture_output=True, text=True, timeout=200, env=dict(os.environ, WALKTO_BUDGET_S='90'))
        (EV / f'{tag}-walk-evidence.txt').write_text(w.stderr[-20000:])
        try: walk = json.loads(w.stdout.strip().splitlines()[-1])
        except (ValueError, IndexError): walk = dict(result='unreadable', out=w.stdout[-300:])
        report['walk'] = walk
        try:   # off the straight line: how far the walker went round (positions from walkto's stderr)
            trace = json.loads(w.stderr.strip().splitlines()[-1])['evidence']
            report['walk_trace'] = dict(positions=trace['positions'], headings=trace['headings'])
            report['walk_off_line_m'] = round(max(abs(off_line(start, target, (q[1], q[2]))) for q in trace['positions']), 2)
        except (ValueError, IndexError, KeyError, TypeError): report['walk_off_line_m'] = None
        end = feet(); d_end = math.dist(end[:2], target) if end else None; report['walk_end_m'] = d_end and round(d_end, 2)
        resolved = (walk.get('result') == 'arrived' and d_end is not None and d_end < 2.0) or (walk.get('result') == 'stuck' and bool(walk.get('stuck')))
        report['walk_result'] = walk.get('result')
        check('walk_resolved', resolved)
        check('alive', ds('alive') == 'True')
    except SystemExit: pass
    except Exception as e: check('exception', False); report['error'] = repr(e)[-300:]
    finally:
        report['stop'] = ds('stop')[-100:]
        tmp = M.with_suffix('.tmp'); tmp.write_text(original); tmp.replace(M)
        faults = __import__('crashlog').run_faults(EV, 0, t0, missing=0)
        report['fault_records'] = faults; check('no_fault_records', faults == 0)
        saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', os.environ.get('DSKIT_SETTLE', '0')],
                               capture_output=True, text=True, cwd=DS)
        check('saves_unchanged', '"changes": []' in saves.stdout and saves.returncode == 0)
        for s in (0, 1):
            v = subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(LAB / f's{s}'), '--peer-instance', str(LAB / f's{1 - s}')], capture_output=True, cwd=DS)
            check(f'verify_s{s}', v.returncode == 0)
        subprocess.run(['python3', str(TOOLS / 'savebase.py'), 's0', 'ep1'], capture_output=True)
    for k in ('in_world', 'obstacle_found', 'ray_stops_at_obstacle', 'spot_inside', 'spot_under', 'spot_feet', 'walk_resolved'):
        if k not in report: ok = False
    report['pass'] = ok; report['seconds'] = round(time.time() - t0)
    print(json.dumps(report, indent=1)); return 0 if ok else 1


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter,
                                epilog='--dry/--plan is game-free and needs no session.')
    p.add_argument('tag', nargs='?')
    p.add_argument('--dry', '--plan', action='store_true', dest='dry')
    a = p.parse_args(argv)
    if a.dry:
        print(json.dumps(plan(), indent=2)); return 0
    if not a.tag or not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9_-]{0,63}', a.tag):
        p.error('TAG (letters, digits, underscore, dash) is required for a live run')
    return live(a.tag)


if __name__ == '__main__':
    sys.exit(main())
