#!/usr/bin/env python3
"""One copy: the mod's ray and spotcheck lines against a real rock, and an obstacle-aware walk into it.
Usage: obstacles_smoke.py TAG [--dry|--plan]  (dskit smoke obstacles TAG)

s0 on the Episode 3 baseline (ep3-28h) with game_thread and puppet_probe, put at OBSTACLES_AT (default 668,252,175: the
rescue and pullfree smokes' start by the BT area, where a blind walk to the gazers went into a rock).
  1. Find a rock: waist-high rays (`ray`, mod/groundz.h) in a fan for the report, then the ground's profile along five
     lines toward OBSTACLES_TOWARD (default 631,258, the gazers; 0, +-15, +-30 deg, 2..45 m every 0.5 m, each point a
     vertical ray from 4 m over the ground found last), then all round; with no rock there the next place of OBSTACLES_AT
     (default `668,252,175;1145,295,165`, the second open ground by Lake Knot City, its lines from the porter's heading). A rock is where the profile rises ROCK_TALL_M within 1 m and comes back down
     within ROCK_SPAN_M (rock_in_profile); the nearest is taken.
  2. A waist ray from 4 m before the rock's face, with each layer of LAYERS: which ones stop at it (`layers`), and the
     rock's hit layer and kind; `ray_stops_at_rock`: the walking layer's ray (no layer given) stops within 1 m of the face.
  3. `spotcheck` of three points: inside the rock (its middle along the ray, at the ground's height), 1.5 m under the
     porter's feet, and the porter's own feet. Inside: verdict inside or underground, nudged to a clear point within 4 m
     that is outside the rock's span along the ray; under: verdict underground, nudged to within 0.5 m of the feet's
     height; the feet: clear, not moved.
  4. The porter is put 6 m before the rock's face and walks (walkto.py, obstacle_walk.py) to the point 4 m beyond its far
     face: `walk_result` arrived (the presence log puts him within 2 m of the target) or stuck with evidence (positions
     and headings tried); never a W held into the rock until a timeout.
Pass: in the world, a rock found, the ray stops at it, the three spotchecks, the walk resolved, alive, no fault record,
both slots verify. Nothing is written to the game but the porter's place (puppet.ride) and his keys."""
import argparse, json, math, os, re, subprocess, sys, time
import smokelib
from pathlib import Path

BASELINE = 'ep3-28h'
CONFIG = dict(game_thread=True, puppet_probe=True)
# Places tried in turn until one has a rock: the rescue start by the BT area, then open ground by Lake Knot City.
PLACES = [tuple(float(v) for v in p.split(',')) for p in os.environ.get('OBSTACLES_AT', '668,252,175;1145,295,165').split(';') if p.strip()]
AT = PLACES[0]
TOWARD = tuple(float(v) for v in os.environ.get('OBSTACLES_TOWARD', '631,258').split(','))
FAN_M = float(os.environ.get('OBSTACLES_FAN_M', '30'))
FAN = tuple(range(-60, 61, 10))
LAYERS = (8, 0x4f, 0x2f, 9, 0x0e, 0x22)
WAIST = 1.0
COLUMN_UP, COLUMN_DOWN = 4.0, 6.0
ROCK_TALL_M = 1.3
ROCK_SPAN_M = 8.0
PROFILE_DEG = (0, -15, 15, -30, 30)
ROUND_DEG = tuple(range(45, 360, 30))   # then all round (every 30 deg off the bearing, those not done)
PROFILE_FROM, PROFILE_TO, PROFILE_STEP = 2.0, 45.0, 0.5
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


def rock_in_profile(dists, heights):
    """A rock on a ground profile (heights at DISTS along a line; None: no ground there): the first place the ground rises
    ROCK_TALL_M or more within 1 m and comes back down to within 0.6 m of the height before it within ROCK_SPAN_M (a bump,
    not a terrace or a hill). dict(face, before, top, back) in metres along the line, or None."""
    for i in range(1, len(dists)):
        j0 = max((k for k in range(i) if dists[i] - dists[k] >= 0.99), default=None)
        if j0 is None or heights[i] is None or heights[j0] is None: continue
        before = heights[j0]
        if heights[i] - before < ROCK_TALL_M: continue
        top = heights[i]
        for k in range(i + 1, len(dists)):
            if dists[k] - dists[i] > ROCK_SPAN_M: break
            if heights[k] is None: continue
            top = max(top, heights[k])
            if heights[k] <= before + 0.6:
                return dict(face=round((dists[i - 1] + dists[i]) / 2, 2), before=before, top=top, back=dists[k])
    return None


def inside_ok(spot, near, far, start, heading):
    """A point inside the rock: judged inside/underground, and nudged to a clear point within 4 m outside the rock's span
    [NEAR, FAR] (metres along HEADING from START)."""
    if not spot or spot['verdict'] not in ('inside', 'underground') or spot['after'] != 'clear' or spot['moved'] <= 0 or spot['moved'] > 4.01:
        return False
    dx, dy = unit(heading); along = (spot['nudged'][0] - start[0]) * dx + (spot['nudged'][1] - start[1]) * dy
    off = abs(-(spot['nudged'][0] - start[0]) * dy + (spot['nudged'][1] - start[1]) * dx)
    return not (near - 0.1 < along < far + 0.1 and off < 0.4)


def plan():
    return dict(feature='obstacles', copies=1, slot=0, baseline=BASELINE, config=CONFIG, at=PLACES, toward=TOWARD, fan_deg=FAN, fan_m=FAN_M,
                layers=LAYERS, steps=['until UI state: gameplay', f'goto {AT}', f'{SETTLE} s', 'ray fan (waist) -> groundz before/inside each hit -> rock',
                                      'ray toward the rock with each layer', 'spotcheck inside / under / feet', 'goto 6 m before the face',
                                      'walkto.py to 4 m past the far face'],
                writes_game=False, live_verified=False,
                pass_requires=['in_world', 'rock_found', 'ray_stops_at_rock', 'spot_inside', 'spot_under', 'spot_feet', 'walk_resolved',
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
    def column(points, z):
        """The highest surface under each point between COLUMN_UP over the last height found (Z at first) and COLUMN_DOWN
        under it, ten points per `ray` line so the window follows a hill (a ray that starts under the ground does not see
        it: ob2); a tree's crown or a bridge higher up is not taken. None where nothing was hit."""
        out = []; ref = z
        for k in range(0, len(points), 10):
            batch = points[k:k + 10]
            r = parse_rays(ask('ray', rays_text([(x, y, ref + COLUMN_UP, x, y, ref - COLUMN_DOWN) for x, y in batch]), r'^RAY end'))
            got = [r.get(i, {}).get('first', [None, None, None])[2] for i in range(len(batch))]
            out += got; ref = next((v for v in reversed(got) if v is not None), ref)
        return out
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
        dists = [PROFILE_FROM + PROFILE_STEP * i for i in range(int((PROFILE_TO - PROFILE_FROM) / PROFILE_STEP) + 1)]
        for at in PLACES:
            place = dict(asked=at); report['places'].append(place)
            done, place['goto_answers'] = goto(ds, log, at); time.sleep(SETTLE)
            f = feet(); place['feet'] = f
            if not f: continue
            x0, y0, z0 = f[0], f[1], f[2]; b = bearing((x0, y0), TOWARD) if at == PLACES[0] else f[3]; place['bearing'] = round(b, 1)
            # 1. the fan (evidence: what waist rays meet around), then the ground's profile along lines from the porter
            fan_rays = []
            for d in FAN:
                dx, dy = unit(b + d); fan_rays.append((x0, y0, z0 + WAIST, x0 + dx * FAN_M, y0 + dy * FAN_M, z0 + WAIST))
            res = parse_rays(ask('ray', rays_text(fan_rays), r'^RAY end'))
            place['fan'] = [dict(heading=round((b + d) % 360, 1), dist=res.get(i, {}).get('dist'), hitlayer=res.get(i, {}).get('hitlayer'),
                                 kind=res.get(i, {}).get('kind')) for i, d in enumerate(FAN)]
            place['feet_ground'] = ground([(x0, y0, z0 + 2)])[0]
            place['profiles'] = {}
            for d in PROFILE_DEG + ROUND_DEG:
                h = (b + d) % 360; dx, dy = unit(h)
                heights = column([(x0 + dx * t, y0 + dy * t) for t in dists], z0)
                place['profiles'][f'{h:.0f}'] = [None if v is None else round(v, 2) for v in heights]
                r = rock_in_profile(dists, heights)
                if r: found.append((r['face'], h, r))
                if found and d in PROFILE_DEG[-1:]: break   # a rock on the lines toward the gazers: no need to look all round
            if found: break
        report['feet'] = f
        check('rock_found', bool(found))
        if not found: raise SystemExit
        face, heading, prof = min(found); dx, dy = unit(heading); ground_z = prof['before']
        # the face by a waist ray from 4 m before it, the far face by a ray back from 12 m beyond
        s0 = face - 4; S = (x0 + dx * s0, y0 + dy * s0, ground_z + WAIST)
        one = (*S, x0 + dx * (face + 4), y0 + dy * (face + 4), ground_z + WAIST)
        lr = parse_rays(ask('ray', rays_text([one] + [one + (L,) for L in LAYERS]), r'^RAY end'))
        report['layers'] = {('default' if i == 0 else f'0x{LAYERS[i - 1]:x}'): dict(dist=r.get('dist'), hitlayer=r.get('hitlayer'), kind=r.get('kind'))
                            for i, r in sorted(lr.items())}
        hit = lr.get(0, {})
        check('ray_stops_at_rock', hit.get('dist') is not None and abs(s0 + hit['dist'] - face) < 1.0)
        near = s0 + hit['dist'] if hit.get('dist') is not None else face
        back = parse_rays(ask('ray', rays_text([(x0 + dx * (near + 12), y0 + dy * (near + 12), ground_z + WAIST, *S)]), r'^RAY end'))
        far = near + 12 - back[0]['dist'] if back.get(0, {}).get('dist') is not None else prof['back']
        report['rock'] = dict(heading=round(heading, 1), profile=prof, near_m=round(near, 2), far_m=round(far, 2), hit=hit.get('first'),
                              hitlayer=hit.get('hitlayer'), kind=hit.get('kind'), ground=ground_z)
        # 3. spotchecks
        mid = (near + far) / 2
        inside = (x0 + dx * mid, y0 + dy * mid, ground_z)
        under = (x0, y0, z0 - 1.5)
        spots = parse_spots(ask('spotcheck', ';'.join(f'{x:.2f} {y:.2f} {z:.2f}' for x, y, z in (inside, under, (x0, y0, z0))), r'^SPOTCHECK end', 20))
        report['spots'] = spots
        sp = spots + [None] * (3 - len(spots))
        check('spot_inside', inside_ok(sp[0], near, far, (x0, y0), heading))
        check('spot_under', bool(sp[1]) and sp[1]['verdict'] == 'underground' and sp[1]['after'] == 'clear' and abs(sp[1]['nudged'][2] - z0) < 0.5)
        check('spot_feet', bool(sp[2]) and sp[2]['verdict'] == 'clear' and sp[2]['moved'] == 0)
        # 4. the walk into the rock
        start = (x0 + dx * (near - 6), y0 + dy * (near - 6)); target = (x0 + dx * (far + 4), y0 + dy * (far + 4))
        sz = ground([(start[0], start[1], z0 + 2)])[0] or z0
        report['walk_from'] = [round(v, 2) for v in start]; report['walk_to'] = [round(v, 2) for v in target]
        ds('cmd', 'puppet.ride', 'place', f'{start[0]:.2f}', f'{start[1]:.2f}', f'{sz + 0.2:.2f}', f'{(90 - heading) % 360:.1f}'); time.sleep(4)   # place: 0 = +x
        w = subprocess.run(['python3', '-B', str(TOOLS / 'walkto.py'), '0', tag, f'{target[0]:.2f}', f'{target[1]:.2f}', '1.5'],
                           capture_output=True, text=True, timeout=200, env=dict(os.environ, WALKTO_BUDGET_S='90'))
        (EV / f'{tag}-walk-evidence.txt').write_text(w.stderr[-20000:])
        try: walk = json.loads(w.stdout.strip().splitlines()[-1])
        except (ValueError, IndexError): walk = dict(result='unreadable', out=w.stdout[-300:])
        report['walk'] = walk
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
    for k in ('in_world', 'rock_found', 'ray_stops_at_rock', 'spot_inside', 'spot_under', 'spot_feet', 'walk_resolved'):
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
