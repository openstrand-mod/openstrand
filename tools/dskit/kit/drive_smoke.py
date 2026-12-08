#!/usr/bin/env python3
"""Two real copies, one drives (a test tool; keyboard input to s0 only). Usage: drive_smoke.py TAG
Both copies start from the Episode 3 baseline (garage) with partner_vehicle. s0 walks to the garage truck by feedback
(walkto.py), gets in, drives, steers, brakes and gets out. Checks, read from both processes: s1 makes the partner's
truck at s0's truck and the partner's body at s0's porter (within 0.3 m) with Is_Vehicle set; while s0 drives, the
partner's truck follows (moves over 3 m, ends within 2 m of s0's); steering reaches the body (Turn_Heading over 90 on
both); after s0 gets out the body has Is_Vehicle clear and the partner's truck stays where it stopped; no fault/hang
records; saves unchanged; both slots verify. Restores both mod.json files; leaves both copies on the ep1 baseline."""
import json, math, os, re, subprocess, sys, time
from pathlib import Path
N = __import__('kitenv').N+''
DS = __import__('kitenv').DS+''
LAB = __import__('kitenv').LAB; EV = Path(N + '-live'); TOOLS = Path(__import__('kitenv').TOOLS)
TRUCK = 0x3e26790
WAYPOINTS = [('1061.5', '423.5', None), ('1061.5', '417.5', None), ('1055.2', '418.5', None), ('1055.2', '418.5', '35')]
tag = sys.argv[1]; report = {'tag': tag}; t0 = time.time()
win = lambda p: subprocess.check_output(['wslpath', '-w', str(p)], text=True).strip()
PY = list(__import__('kitenv').WINPY)
def ds(slot, *a, timeout=600):
    r = subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), str(slot), tag, *a], capture_output=True, text=True, timeout=timeout, cwd=DS,
                       env=dict(os.environ, DS_BACKGROUND_FPS='0', DS_EXTRA_ENV='COOP_CRASH_RECORD=2'))
    return (r.stdout + r.stderr).strip()
def log(slot): return ds(slot, 'log', '100000')
def until(pred, secs, step=1.0):
    end = time.time() + secs
    while time.time() < end:
        v = pred()
        if v: return v
        time.sleep(step)
    return None
ok = True
def check(name, value):
    global ok
    report[name] = value; ok = ok and (bool(value) or name == 'saves_unchanged')   # real saves: a warning, never a failure
    if name == 'saves_unchanged' and not value: report.setdefault('warnings', []).append('the real saves changed or could not be compared (not a failure)')
def run(slot): return json.loads((EV / (f'run-{tag}.json' if slot == 0 else f'run-{tag}-s1.json')).read_text())
def base(slot): return subprocess.run(PY + [win(TOOLS / 'modbase.py'), str(run(slot)['pid']), 'ds.exe'], capture_output=True, text=True).stdout.strip()
def entity(slot, addr):
    out = subprocess.run(PY + [win(TOOLS / 'ent.py'), str(run(slot)['pid']), base(slot), addr], capture_output=True, text=True).stdout
    m = re.search(r'vt (0x[0-9a-f]+) pos ([-\d.]+) ([-\d.]+) ([-\d.]+)', out)
    return (int(m.group(1), 16), tuple(map(float, m.groups()[1:]))) if m else (None, None)
def control(slot, ent, name):
    out = subprocess.run(PY + [win(TOOLS / 'anim.py'), str(run(slot)['pid']), ent], capture_output=True, text=True).stdout
    m = re.search(rf'^\d+ {name} (-?\d+) ([-\d.]+) (\d+)', out, re.M)
    return (int(m.group(1)), float(m.group(2)), int(m.group(3))) if m else None
def keys(*steps): return ds(0, 'keys', *steps)
mods = [LAB / f's{s}/redirect-data/mod/mod.json' for s in (0, 1)]; originals = [m.read_text() for m in mods]
try:
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep3-28h'], check=True, capture_output=True)
    for m, o in zip(mods, originals):
        c = json.loads(o); c.update(partner='own', partner_gear=True, partner_marker=True, partner_vehicle=True, game_thread=True, puppet_probe=True)
        tmp = m.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(m)
    for s in (0, 1):
        report[f'launch{s}'] = ds(s, 'launch')[-60:]
        check(f'in_world_s{s}', 'AUTO in game' in (ds(s, 'wait', 'AUTO in game', '240') or ''))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    time.sleep(12)
    report['walk'] = []
    for attempt in range(3):
        for x, y, face in WAYPOINTS:
            w = subprocess.run(['python3', '-B', str(TOOLS / 'walkto.py'), '0', tag, x, y, '0.9'] + ([face] if face else []), capture_output=True, text=True, timeout=240)
            report['walk'].append(w.stdout.strip()[-120:])
        keys('tap:7C', 'wait:300', 'tap:F:250', 'wait:3000')
        # The mount takes a few seconds; never retry (a second F would get out again) before it has had time.
        if until(lambda: (lambda r: r and r[-1][0] == '2')(re.findall(r'RIDE local kind=(\d) vehicle=(0x[0-9a-f]+)', log(0))), 12): break
        ds(0, 'shot', f'walk{attempt}')
    riding = re.findall(r'RIDE local kind=(\d) vehicle=(0x[0-9a-f]+)', log(0))
    check('s0_in_truck', bool(riding) and riding[-1][0] == '2'); real = riding[-1][1] if riding else None
    if not report['s0_in_truck']: raise SystemExit
    made = until(lambda: re.search(r'RIDE partner vehicle made kind=2 entity=(0x[0-9a-f]+)', log(1)), 20)
    check('s1_made_partner_truck', bool(made)); truck = made.group(1) if made else None
    body = re.findall(r'own body (0x[0-9a-f]+)', log(1)); body = body[-1] if body else None
    porter = re.findall(r'"player":"(0x[0-9a-f]+)"', log(0)); porter = porter[-1] if porter else None
    time.sleep(2)
    if truck and body and porter and real:
        vt, tp = entity(1, truck); _, rp = entity(0, real); _, bp = entity(1, body); _, pp = entity(0, porter)
        check('partner_truck_class', vt == TRUCK)
        report['truck_vs_real_m'] = round(math.dist(tp, rp), 3) if tp and rp else None
        report['body_vs_porter_m'] = round(math.dist(bp, pp), 3) if bp and pp else None
        check('partner_truck_at_real', bool(tp and rp and math.dist(tp, rp) < 0.3))
        check('body_at_seat', bool(bp and pp and math.dist(bp, pp) < 0.3))
        iv = control(1, body, 'Is_Vehicle'); check('body_riding_control', bool(iv and iv[0] >= 0 and iv[2] == 1))
        start = tp; time.sleep(4)   # the truck takes a moment after the porter is seated
        for _ in range(3):
            keys('tap:7C', 'wait:300', 'hold:W:3000', 'wait:300')
            _, rp2 = entity(0, real)
            if rp2 and rp and math.dist(rp, rp2) > 3: break
        time.sleep(1)
        _, tp2 = entity(1, truck); _, rp2 = entity(0, real)
        report['real_truck_moved_m'] = round(math.dist(rp, rp2), 2) if rp2 else None
        report['partner_truck_moved_m'] = round(math.dist(start, tp2), 2) if tp2 else None
        check('partner_truck_follows', bool(tp2 and rp2 and math.dist(start, tp2) > 3 and math.dist(tp2, rp2) < 2))
        subprocess.Popen(['python3', '-B', str(TOOLS / 'ds.py'), '0', tag, 'keys', 'hold:D:4000'], cwd=DS, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        time.sleep(2.5)
        th0 = control(0, porter, 'Turn_Heading'); th1 = control(1, body, 'Turn_Heading')
        report['turn_heading'] = [th0 and th0[1], th1 and th1[1]]
        check('steering_reaches_body', bool(th0 and th1 and abs(th0[1]) > 90 and abs(th1[1]) > 90 and (th0[1] > 0) == (th1[1] > 0)))
        time.sleep(2)
        keys('tap:7C', 'wait:200', 'hold:S:1500', 'wait:2000')
        for _ in range(3):
            keys('tap:7C', 'wait:300', 'tap:F:300', 'wait:6000')
            out = re.findall(r'RIDE local kind=(\d)', log(0))
            if out and out[-1] == '0': break
        check('s0_got_out', bool(out) and out[-1] == '0')
        time.sleep(3)
        iv = control(1, body, 'Is_Vehicle'); check('body_on_foot_after', bool(iv and iv[2] == 0))
        _, tp3 = entity(1, truck); time.sleep(3); vt4, tp4 = entity(1, truck)
        check('partner_truck_parked', vt4 == TRUCK and tp3 is not None and tp4 is not None and math.dist(tp3, tp4) < 0.05)
    check('alive_s0', ds(0, 'alive') == 'True'); check('alive_s1', ds(1, 'alive') == 'True')
except SystemExit: pass
finally:
    for s in (1, 0): report[f'stop{s}'] = ds(s, 'stop')[-100:]
    for m, o in zip(mods, originals): tmp = m.with_suffix('.tmp'); tmp.write_text(o); tmp.replace(m)
    for s in (0, 1):
        faults = __import__('crashlog').run_faults(EV, s)   # this run's launches only (crashlog.py)
        report[f'faults_s{s}'] = faults; check(f'no_fault_records_s{s}', faults == 0)
    saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', os.environ.get('DSKIT_SETTLE', '0')], capture_output=True, text=True, cwd=DS)
    check('saves_unchanged', '"changes": []' in saves.stdout and saves.returncode == 0)
    for s in (0, 1):
        v = subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(LAB / f's{s}'), '--peer-instance', str(LAB / f's{1 - s}')], capture_output=True, cwd=DS)
        check(f'verify_s{s}', v.returncode == 0)
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep1'], capture_output=True)
report['pass'] = ok; report['seconds'] = round(time.time() - t0)
print(json.dumps(report, indent=1)); sys.exit(0 if ok else 1)
