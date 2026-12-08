#!/usr/bin/env python3
"""One copy: a truck and a bike from the debug menu (`vehicles.truck 8 0 1`, `vehicles.bike 8 0 1`; the mod repository's
docs/debug-menu.md), got into, driven with the pad and got out of. Needs a mod whose debug vehicles have a body (body created, LOD 2, entity linked). Usage: vehdrive_smoke.py TAG [--dry|--plan]
(dskit smoke vehdrive TAG)

s0 on ep3-28h with game_thread, puppet_probe, virtual_pad and debug_menu. Every step is soft: recorded in `steps` (and
`soft_failed`), the run goes on. Each step takes a picture (`<runtag>-NN-name.png`) and keeps the mod's `DEBUGMENU`,
`DEBUGACTION`, `VEHICLEBODY` and `RIDE` lines it added. For each of VEHDRIVE_KINDS (truck,bike), in order:

ground    goto VEHDRIVE_OPEN_AT (1145,295,165: open ground at Lake Knot, as the jobs smoke); the porter's place and
          facing read from the process (vehicles2_read rider). VEHDRIVE_HEADING (degrees, 0 = +x, 90 = +y) places him
          facing that way there (`puppet.ride place`); for the second vehicle he is placed facing away from the first
          when it stands within 30 m (the bike would be made inside the truck).
spawn     `puppet.menu run vehicles.KIND 8 0 1` (VEHDRIVE_AHEAD, VEHDRIVE_UP): the menu's posted line (the asked X Y Z),
          `DEBUGACTION queued: UNVERIFIED actor-backed vehicle ydebug-..`, `observed: actor and entity .. (actor 0x..)`;
          the actor manager (bossprobe_read actors) has that actor (else the vehicle unit's actor nearest the asked
          spot) with a body (entity, LOD 2); its pose read (vehicles2_read rider ENTITY).
approach  face it (`puppet.ride place` where he stands, turned to it) and walk to it: pad W in legs of VEHDRIVE_LEG_MS
          (700) while he gets nearer, at most VEHDRIVE_LEGS (6) legs, until within VEHDRIVE_REACH_M (truck 3.5, bike 2.0)
          of its origin (the truck lies along his line of sight, so the walk ends at its back). The metres left recorded.
mount     placed at a door (truck: left of the cab, then right; bike: left, then right), facing the seat; pad F; the mod's
          `RIDE local kind=2` (truck) / `kind=1` (bike) waited for 12 s before the next try (a second F gets out again).
          A try that did not mount records the `UI state:` line. Then read from the process: Is_Vehicle on the porter,
          Vehicle_Type (1 truck, 0 bike), and the RIDE vehicle is the spawned body.
drive     pad W for VEHDRIVE_DRIVE_MS (10000; a picture half-way): the RIDE vehicle's place before and after (the
          process), moved more than VEHDRIVE_MIN_M (10) m on the ground; the porter moved with it.
dismount  pad S 1500 (brake), then pad F up to 3 times until `RIDE local kind=0`; Is_Vehicle clear; the vehicle stays
          (moved under 1 m in 3 s).

s0's saves are put back to ep1 at the end (the debug vehicles "may be saved") and the real saves compared as
always. Pass: in the world, the deployed mod has the debug menu (`DEBUGMENU panel on: F7`), alive, no fault record, saves
unchanged, both slots verify. The findings are the steps; `vehicles` sums each kind up (spawned, mounted, metres driven,
got out) and `drove` lists the kinds that did all four."""
import argparse, json, math, os, re, subprocess, sys, time
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from spawnprobe_smoke import places as parse_places
from vehicles2_read import point

BASELINE = 'ep3-28h'
CONFIG = dict(game_thread=True, puppet_probe=True, virtual_pad=True, debug_menu=True)
MOVES = ('walk', 'place')
# Per kind: the RIDE local kind (core.h VehicleKind), Vehicle_Type on the porter (vehicles2_read), how near the walk
# goes, and the door spots (name, right, forward of the vehicle's origin; vehicles2_read TRUCK_BOX 1.5 x 3.8 half sizes,
# BIKE_BOX 0.45 x 1.25; passenger.h CabSeat is right +0.43, forward +0.82: the passenger's, so the driver's is on the left).
KINDS = {
    'truck': dict(ride=2, vehicle_type=1.0, reach=3.5, doors=(('left', -2.4, 0.8), ('right', 2.4, 0.8))),
    'bike': dict(ride=1, vehicle_type=0.0, reach=2.0, doors=(('left', -1.1, 0.0), ('right', 1.1, 0.0))),
}
MOUNT_WAIT_S = 12   # the mount takes a few seconds; never press F again before (drive_smoke)
AWAY_M = 30         # an earlier vehicle this near the open ground: the next one is made facing away from it


def settings():
    kinds = [k.strip() for k in os.environ.get('VEHDRIVE_KINDS', 'truck,bike').split(',') if k.strip()]
    if not kinds or any(k not in KINDS for k in kinds) or len(set(kinds)) != len(kinds):
        raise ValueError('VEHDRIVE_KINDS: truck, bike or both (each once)')
    move = os.environ.get('VEHDRIVE_MOVE', 'walk')
    if move not in MOVES:
        raise ValueError('VEHDRIVE_MOVE: walk or place')
    heading = os.environ.get('VEHDRIVE_HEADING')
    s = dict(kinds=kinds, move=move, open_at=list(parse_places('p=' + os.environ.get('VEHDRIVE_OPEN_AT', '1145,295,165'))[0][1:]),
             heading=float(heading) if heading not in (None, '') else None,
             ahead=float(os.environ.get('VEHDRIVE_AHEAD', '8')), up=float(os.environ.get('VEHDRIVE_UP', '1')),
             drive_ms=int(os.environ.get('VEHDRIVE_DRIVE_MS', '10000')), min_m=float(os.environ.get('VEHDRIVE_MIN_M', '10')),
             leg_ms=int(os.environ.get('VEHDRIVE_LEG_MS', '700')), legs=int(os.environ.get('VEHDRIVE_LEGS', '6')),
             settle_s=int(os.environ.get('VEHDRIVE_SETTLE', '8')))
    reach = os.environ.get('VEHDRIVE_REACH_M')
    s['reach'] = {k: float(reach) if reach else KINDS[k]['reach'] for k in kinds}
    if s['ahead'] < 4 or s['drive_ms'] < 1000 or s['min_m'] <= 0 or s['legs'] < 0:
        raise ValueError('VEHDRIVE_AHEAD at least 4, VEHDRIVE_DRIVE_MS at least 1000, VEHDRIVE_MIN_M above 0, VEHDRIVE_LEGS 0 or more')
    return s


# -- game-free helpers (tests) ------------------------------------------------------------------------------------------
def asked_spot(text, kind):
    """The X Y Z the menu turned `vehicles.KIND AHEAD RIGHT UP` into (its posted line), or None."""
    m = re.findall(rf'^DEBUGMENU -> puppet\.debug vehicles\.{kind} ([-\d.e]+) ([-\d.e]+) ([-\d.e]+)', text, re.M)
    return [float(v) for v in m[-1]] if m else None


def queued(text):
    """The id of the newest `DEBUGACTION queued: UNVERIFIED actor-backed vehicle ID;` line, or None."""
    m = re.findall(r'^DEBUGACTION queued: UNVERIFIED actor-backed vehicle (ydebug-[\w-]+);', text, re.M)
    return m[-1] if m else None


def observed(text):
    """The mod's answer once the vehicle stands: dict(id, metres, actor) ('by id only': metres and actor None);
    dict(refused=line) when it timed out; None while neither came."""
    m = re.search(r'^DEBUGACTION observed: actor and entity for (ydebug-[\w-]+) (?:([\d.]+) m from the asked spot \(actor (0x[0-9a-f]+)'
                  r'|\(by id only)', text, re.M)
    if m:
        return dict(id=m.group(1), metres=float(m.group(2)) if m.group(2) else None, actor=m.group(3))
    m = re.search(r'^DEBUGACTION refused: vehicle request timed out[^\n]*', text, re.M)
    return dict(refused=m.group(0)) if m else None


def rides(text):
    """The mod's `RIDE local kind=K vehicle=0x..` lines in order: [(kind, vehicle hex)]."""
    return [(int(k), v) for k, v in re.findall(r'^RIDE local kind=(\d) vehicle=(0x[0-9a-f]+)', text, re.M)]


def riding(text, kind):
    """The vehicle he rides now when the newest RIDE line says KIND (2 truck, 1 bike), else None."""
    r = rides(text)
    return r[-1][1] if r and r[-1][0] == kind else None


def on_foot(text):
    r = rides(text)
    return bool(r) and r[-1][0] == 0


def same_entity(a, b):
    try: return a is not None and b is not None and int(str(a), 16) == int(str(b), 16)
    except ValueError: return False


def ground(a, b):
    return math.dist(a[:2], b[:2])


def heading_to(a, b):
    """The heading (degrees; 0 = +x, 90 = +y, as `puppet.ride place` takes it) from A to B on the ground."""
    return round(math.degrees(math.atan2(b[1] - a[1], b[0] - a[0])), 1)


def facing(rot):
    """The heading of a pose's forward row (rows right, forward, up), or None."""
    return round(math.degrees(math.atan2(rot[4], rot[3])), 1) if rot and len(rot) >= 6 and (rot[3] or rot[4]) else None


def away_heading(here, others, metres=AWAY_M):
    """Facing away from the nearest of OTHERS within METRES of HERE (None: none so near)."""
    near = sorted((ground(here, o), o) for o in others if o and ground(here, o) < metres)
    return heading_to(near[0][1], here) if near else None


def vehicle_units(probe):
    """Live actors per vehicle unit class of an actor manager read (bossprobe_read actors), and those units' actors."""
    classes = {u['index']: u.get('cls') or '' for u in probe.get('units', [])}
    units = {}
    for u in probe.get('units', []):
        if 'Vehicle' in classes[u['index']]: units[classes[u['index']]] = units.get(classes[u['index']], 0) + u.get('live', 0)
    actors = [dict(a, unit_cls=classes.get(a.get('unit'), '')) for a in probe.get('actors', []) if 'Vehicle' in classes.get(a.get('unit'), '')]
    return units, actors


def mine(kind, cls):
    """The debugmenu smoke's rule: a truck unit's class names Truck; anything else of a vehicle unit is the bike's."""
    return ('Truck' in (cls or '')) == (kind == 'truck')


def find_vehicle(probe, kind, actor=None, target=None, within=4.0):
    """The spawned vehicle in an actor manager read: the actor the mod named, else the KIND unit's actor nearest TARGET
    (within WITHIN m). dict(actor, entity, at, lod, cls, unit_cls, how) or None."""
    _, actors = vehicle_units(probe)
    row, how = None, None
    if actor:
        row = next((a for a in actors if same_entity(a.get('actor'), actor)), None); how = 'named'
    if row is None and target:
        near = sorted(((math.dist(a['actor_at'], target), i) for i, a in enumerate(actors) if 'actor_at' in a and mine(kind, a['unit_cls'])))
        if near and near[0][0] < within: row, how = actors[near[0][1]], 'nearest'
    if row is None:
        return None
    body = row.get('body') or {}
    return dict(actor=row.get('actor'), entity=body.get('entity'), at=body.get('at') or row.get('actor_at'), lod=row.get('lod'),
                cls=row.get('actor_cls'), unit_cls=row['unit_cls'], body_cls=body.get('cls'), how=how)


def door_spots(vehicle, kind):
    """Where he stands to get in: [(name, [x, y, z], heading)] beside VEHICLE's seat (dict pos, rot), facing the seat,
    half a metre above its origin (`puppet.ride place` does not put him on the ground)."""
    out = []
    for name, right, forward in KINDS[kind]['doors']:
        at = point(vehicle, right, forward, 0); seat = point(vehicle, 0, forward, 0)
        out.append((name, [round(at[0], 2), round(at[1], 2), round(vehicle['pos'][2] + 0.5, 2)], heading_to(at, seat)))
    return out


def summary(steps, kinds, min_m):
    """Per kind: spawned (a body), mounted, metres driven, got out; and the kinds that did all four."""
    by = {r['step']: r for r in steps}
    out = {}
    for k in kinds:
        spawn, mount, drive, off = (by.get(f'{k}-{n}', {}) for n in ('spawn', 'mount', 'drive', 'dismount'))
        out[k] = dict(spawned=bool(spawn.get('ok_has_body')), mounted=bool(mount.get('ok_riding')),
                      driven_m=drive.get('moved_m'), got_out=bool(off.get('ok_on_foot')))
    drove = [k for k, v in out.items() if v['spawned'] and v['mounted'] and (v['driven_m'] or 0) > min_m and v['got_out']]
    return out, drove


def plan():
    s = settings()
    steps = ['DEBUGMENU panel on: F7 in the log']
    for k in s['kinds']:
        code = KINDS[k]['ride']
        steps += [f"{k}: goto {s['open_at']} (open ground){'; place facing ' + str(s['heading']) if s['heading'] is not None else ''}"
                  + ('; facing away from the earlier vehicle when within 30 m' if k != s['kinds'][0] else '') + '; where (vehicles2_read rider)',
                  f"{k}: puppet.menu run vehicles.{k} {s['ahead']:g} 0 {s['up']:g}: posted X Y Z, DEBUGACTION queued, observed actor and entity",
                  f'{k}: bossprobe_read actors: that actor with a body (entity, LOD 2); its pose (vehicles2_read rider ENTITY); picture',
                  f"{k}: face it (puppet.ride place, turned to it)" + (f"; pad W {s['leg_ms']} ms legs (at most {s['legs']}) while nearer, to {s['reach'][k]:g} m" if s['move'] == 'walk' else ''),
                  f"{k}: place at the doors ({', '.join(d[0] for d in KINDS[k]['doors'])}) facing the seat; pad F; RIDE local kind={code} within {MOUNT_WAIT_S} s",
                  f'{k}: Is_Vehicle set, Vehicle_Type {KINDS[k]["vehicle_type"]:g}, the RIDE vehicle is the spawned body; picture',
                  f"{k}: pad W {s['drive_ms']} ms (picture half-way): the vehicle moved more than {s['min_m']:g} m; the porter with it",
                  f'{k}: pad S 1500 (brake); pad F up to 3 times: RIDE local kind=0; Is_Vehicle clear; the vehicle stays; picture']
    return dict(feature='vehdrive', copies=1, slot=0, baseline=BASELINE, config=CONFIG, settings=s, steps=steps, writes_game=True,
                live_verified=False, soft_steps=True, pictures='<runtag>-NN-name.png per step',
                pass_requires=['in_world', 'mod_has_debug_menu', 'alive', 'no_fault_records', 'verify_s0', 'verify_s1'],
                findings=['steps', 'soft_failed', 'vehicles (per kind: spawned, mounted, driven_m, got_out)', 'drove'])


# -- the live run -------------------------------------------------------------------------------------------------------
def live(tag):
    import kitenv
    N = kitenv.N; DS = kitenv.DS; TOOLS = Path(kitenv.TOOLS)
    LAB = __import__('kitenv').LAB; EV = Path(N + '-live')
    PY = [*__import__('kitenv').WINPY]
    s = settings()
    report = {'tag': tag, 'settings': s, 'steps': [], 'soft_failed': []}
    t0 = time.time(); ok = True; count = [0]
    MODDIR = LAB / 's0/redirect-data/mod'
    win = lambda p: subprocess.check_output(['wslpath', '-w', str(TOOLS / p)], text=True).strip()
    def ds(*a, timeout=600):
        r = subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), '0', tag, *a], capture_output=True, text=True, timeout=timeout, cwd=DS,
                           env=dict(os.environ, DS_BACKGROUND_FPS='0', DS_EXTRA_ENV='COOP_CRASH_RECORD=2'))
        return (r.stdout + r.stderr).strip()
    def until(pred, secs, step=1.0):
        end = time.time() + secs
        while time.time() < end:
            v = pred()
            if v: return v
            time.sleep(step)
        return None
    def check(name, value):
        nonlocal ok
        report[name] = value; ok = ok and (bool(value) or name == 'saves_unchanged')   # the save copies: a warning, never a failure
    if name == 'saves_unchanged' and not value: report.setdefault('warnings', []).append('the real saves changed or could not be compared (not a failure)')
    log = lambda: ds('log', '400000')
    pid = None
    def reader(script, *args, timeout=90):
        """A read-only kit reader on s0 (Windows Python): its JSON, or dict(error=..)."""
        try:
            r = subprocess.run(PY + [win(script), str(pid), *map(str, args)], capture_output=True, text=True, timeout=timeout)
            if r.returncode: return dict(error=(r.stderr or r.stdout)[-300:])
            return json.loads(r.stdout)
        except (subprocess.TimeoutExpired, ValueError) as e:
            return dict(error=str(e)[-300:])
    def lines(text):
        return [l for l in text.splitlines() if l.startswith(('DEBUGMENU', 'DEBUGACTION', 'VEHICLEBODY', 'RIDE', 'PAD script'))][-30:]
    def step(name, **record):
        count[0] += 1; record['step'] = name
        record['picture'] = ds('shot', f'{count[0]:02d}-{name}')[-120:]
        failed = [k for k, v in record.items() if k.startswith('ok_') and not v]
        record['ok'] = not failed
        report['steps'].append(record)
        report['soft_failed'] += [f'{name}.{k}' for k in failed]
        return record
    def rider(*entities):
        r = reader('vehicles2_read.py', 'rider', *[e for e in entities if e])
        return r
    def porter():
        r = rider()
        return (r['pos'], r['rot']) if 'pos' in r else (None, None)
    def pose_of(entity):
        r = rider(entity)
        e = (r.get('entities') or {}).get(entity) or {}
        return e if 'pos' in e else None
    def pad(*script, extra=15):
        """A pad script; returns when the mod says it finished (ds.py pad only writes it)."""
        mark = len(log()); ds('pad', *script)
        ms = sum(int(w) for line in script for w in re.findall(r'^(?:key \S+|wait|tap \S+) (\d+)$', line))
        return bool(until(lambda: re.search(r'^PAD script (finished|FAILED)', log()[mark:], re.M), ms / 1000 + extra, 0.5))
    def goto(at, settle):
        mark = len(log()); ds('cmd', 'puppet.ride', 'goto', *(f'{v:g}' for v in at))
        done = bool(until(lambda: 'RIDE goto done' in log()[mark:], 60)); time.sleep(settle)
        return done
    def place(at, heading, settle=2):
        mark = len(log()); ds('cmd', 'puppet.ride', 'place', *(f'{v:.2f}' for v in at), f'{heading:.1f}')
        done = bool(until(lambda: re.search(r'^RIDE place (done|refused|unavailable)', log()[mark:], re.M), 15, 0.5))
        time.sleep(settle)
        return done and 'RIDE place done' in log()[mark:]
    def ui_state():
        mark = len(log()); ds('cmd', 'puppet.ui', 'state')
        m = until(lambda: re.search(r'^UI state: [^\n]*', log()[mark:], re.M), 8, 0.5)
        return m.group(0) if m else None
    def probe_actors():
        return reader('bossprobe_read.py', 'actors', '1')
    left_at = {}   # kind -> where its vehicle stood after the drive

    def one(kind):
        k = KINDS[kind]; code = k['ride']
        # ground
        landed = goto(s['open_at'], s['settle_s'])
        here, rot = porter()
        turn = s['heading'] if s['heading'] is not None else (away_heading(here, list(left_at.values())) if here else None)
        placed = place(here, turn, settle=3) if here and turn is not None else None
        if placed: here, rot = porter()
        step(f'{kind}-ground', asked=s['open_at'], goto_done=landed, at=here, facing=facing(rot), turned_to=turn, placed=placed,
             ok_goto_done=landed, ok_where=bool(here), ok_near_open=bool(here) and ground(here, s['open_at']) < 30)
        if not here: return
        # spawn
        probe = probe_actors(); before = vehicle_units(probe)[0] if 'error' not in probe else probe
        mark = len(log())
        ds('cmd', 'puppet.menu', 'run', f'vehicles.{kind}', f"{s['ahead']:g}", '0', f"{s['up']:g}")
        until(lambda: observed(log()[mark:]), 35, 1)
        text = log()[mark:]
        target, vid, seen = asked_spot(text, kind), queued(text), observed(text)
        time.sleep(2)
        probe = probe_actors()
        found = find_vehicle(probe, kind, (seen or {}).get('actor'), target) if 'error' not in probe else None
        after = vehicle_units(probe)[0] if 'error' not in probe else probe
        pose = pose_of(found['entity']) if found and found.get('entity') else None
        step(f'{kind}-spawn', asked=target, id=vid, observed=seen, units_before=before, units_after=after, found=found,
             vehicle=pose and dict(pos=pose['pos'], facing=facing(pose['rot'])), from_porter=round(ground(found['at'], here), 2) if found and found.get('at') else None,
             lines=lines(text), probe_error=probe.get('error'),
             ok_posted=bool(target), ok_queued=bool(vid), ok_observed=bool(seen) and 'refused' not in seen,
             ok_found=bool(found), ok_has_body=bool(found) and bool(found.get('entity')) and found.get('lod') == 2, ok_pose=bool(pose))
        if not pose: return
        entity = found['entity']
        # approach: face it, walk to it
        legs = []
        here, _ = porter()
        if here: place(here, heading_to(here, pose['pos']), settle=2)
        if s['move'] == 'walk' and here:
            gap = ground(here, pose['pos'])
            for _ in range(s['legs']):
                if gap <= s['reach'][kind]: break
                pad(f"key W {s['leg_ms']}", 'wait 400')
                now, _ = porter()
                if not now: break
                new = ground(now, pose['pos']); legs.append(dict(at=now, metres_left=round(new, 2)))
                if new > gap - 0.3: gap = new; break   # no nearer (its side, a slope): the doors are placed
                gap = new
        here, _ = porter()
        left = round(ground(here, pose['pos']), 2) if here else None
        step(f'{kind}-approach', legs=legs, metres_left=left, vehicle_at=pose['pos'], ok_near=left is not None and left <= s['reach'][kind] + 1.5)
        # mount: at a door, facing the seat, F; the next door only once this one had time
        tries = []; got = None; mark = len(log())
        for name, at, heading in door_spots(pose, kind):
            got = riding(log()[mark:], code)
            if got: break
            place(at, heading, settle=2)
            m2 = len(log()); pad('key F 300', 'wait 500')
            got = until(lambda: riding(log()[m2:], code), MOUNT_WAIT_S, 0.5)
            tries.append(dict(door=name, at=at, heading=heading, riding=got, ui=None if got else ui_state()))
            if got: break
        text = log()[mark:]
        state = rider(got or entity)
        step(f'{kind}-mount', tries=tries, rides=rides(text), vehicle=got, spawned=entity, is_vehicle=state.get('is_vehicle'),
             vehicle_type=state.get('vehicle_type'), lines=lines(text),
             ok_riding=bool(got), ok_is_vehicle=state.get('is_vehicle') is True,
             ok_vehicle_type=state.get('vehicle_type') is not None and abs(state['vehicle_type'] - k['vehicle_type']) < 0.01,
             ok_same_vehicle=same_entity(got, entity))
        if not got: return
        # drive
        start = pose_of(got); me0, _ = porter()
        mark = len(log()); ds('pad', f"key W {s['drive_ms']}", 'wait 800')
        time.sleep(s['drive_ms'] / 2000)
        mid = ds('shot', f'{count[0] + 1:02d}-{kind}-driving')[-120:]
        until(lambda: re.search(r'^PAD script (finished|FAILED)', log()[mark:], re.M), s['drive_ms'] / 1000 + 15, 0.5)
        end = pose_of(got); me1, _ = porter()
        moved = round(ground(start['pos'], end['pos']), 2) if start and end else None
        step(f'{kind}-drive', start=start and start['pos'], end=end and end['pos'], moved_m=moved, mid_picture=mid,
             porter_moved_m=round(ground(me0, me1), 2) if me0 and me1 else None, still_riding=riding(log(), code), lines=lines(log()[mark:]),
             ok_moved=moved is not None and moved > s['min_m'],
             ok_porter_with_it=bool(me1 and end) and ground(me1, end['pos']) < 4)
        # dismount: brake, F until on foot
        pad('key S 1500', 'wait 500'); time.sleep(2)
        mark = len(log()); presses = 0
        for _ in range(3):
            presses += 1; m2 = len(log()); pad('key F 300', 'wait 500')
            if until(lambda: on_foot(log()[m2:]), 8, 0.5): break
        text = log()[mark:]
        state = rider(got)
        stood = pose_of(got); time.sleep(3); still = pose_of(got)
        if still: left_at[kind] = still['pos']
        step(f'{kind}-dismount', presses=presses, rides=rides(text), is_vehicle=state.get('is_vehicle'), porter=state.get('pos'),
             vehicle_at=still and still['pos'], lines=lines(text),
             ok_on_foot=on_foot(text), ok_is_vehicle_clear=state.get('is_vehicle') is False,
             ok_vehicle_stays=bool(stood and still) and math.dist(stood['pos'], still['pos']) < 1)

    M = MODDIR / 'mod.json'; original = M.read_text()
    try:
        subprocess.run(['python3', str(TOOLS / 'savebase.py'), 's0', BASELINE], check=True, capture_output=True)
        c = json.loads(original); c.update(CONFIG)
        tmp = M.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(M)
        report['launch'] = ds('launch')[-60:]
        check('in_world', 'AUTO in game' in (ds('wait', 'AUTO in game', '240') or ''))
        if not report['in_world']: raise SystemExit
        pid = json.loads((EV / f'run-{tag}.json').read_text())['pid']
        check('mod_has_debug_menu', bool(until(lambda: 'DEBUGMENU panel on: F7' in log(), 60)))
        if not report['mod_has_debug_menu']: raise SystemExit
        time.sleep(8)
        for kind in s['kinds']:
            try:
                one(kind)
            except Exception as e:   # soft: the next kind still runs
                report['soft_failed'].append(f'{kind}.exception'); report.setdefault('step_errors', {})[kind] = repr(e)[-400:]
        report['vehicles'], report['drove'] = summary(report['steps'], s['kinds'], s['min_m'])
        check('alive', ds('alive') == 'True')
    except SystemExit: pass
    except Exception as e: check('exception', False); report['error'] = repr(e)[-300:]
    finally:
        report['stop'] = ds('stop')[-100:]
        tmp = M.with_suffix('.tmp'); tmp.write_text(original); tmp.replace(M)
        faults = __import__('crashlog').run_faults(EV, 0, t0, missing=0)   # this run's launches only (crashlog.py)
        report['fault_records'] = faults; check('no_fault_records', faults == 0)
        saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', os.environ.get('DSKIT_SETTLE', '0')],
                               capture_output=True, text=True, cwd=DS)
        check('saves_unchanged', '"changes": []' in saves.stdout and saves.returncode == 0)
        for slot in (0, 1):
            v = subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(LAB / f's{slot}'), '--peer-instance', str(LAB / f's{1 - slot}')], capture_output=True, cwd=DS)
            check(f'verify_s{slot}', v.returncode == 0)
        subprocess.run(['python3', str(TOOLS / 'savebase.py'), 's0', 'ep1'], capture_output=True)
    report['steps_ok'] = sum(1 for r in report['steps'] if r['ok']); report['steps_total'] = len(report['steps'])
    report['pass'] = ok; report['seconds'] = round(time.time() - t0)
    print(json.dumps(report, indent=1)); return 0 if ok else 1


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter,
                                epilog='--dry/--plan is game-free and needs no session.')
    p.add_argument('tag', nargs='?')
    p.add_argument('--dry', '--plan', action='store_true', dest='dry')
    a = p.parse_args(argv)
    try:
        current = plan()
    except ValueError as e:
        p.error(str(e))
    if a.dry:
        print(json.dumps(current, indent=2)); return 0
    if not a.tag or not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9_-]{0,63}', a.tag):
        p.error('TAG (letters, digits, underscore, dash) is required for a live run')
    return live(a.tag)


if __name__ == '__main__':
    sys.exit(main())
