#!/usr/bin/env python3
"""Unattended one-copy regression of the partner's vehicle (lab tool). Usage: ride_smoke.py TAG
s0 in the play config with partner_vehicle -> the mod continues the last save -> the stand-in follows, rides a
motorbike, gets off, leaves; a second stand-in rides a truck and leaves -> checks -> stop -> saves -> verify.
Checks read from the game's memory: the vehicle the mod made is the right class and stands within 1 m of the
partner; the partner's body has Is_Vehicle set (a valid control) while he rides and clear after; the vehicle stays
where he got off; it is removed when he leaves; no fault/hang record; saves unchanged; both slots verify."""
import json, math, os, re, subprocess, sys, time
from pathlib import Path
N = __import__('kitenv').N+''
DS = __import__('kitenv').DS+''
LAB = __import__('kitenv').LAB; EV = Path(N + '-live'); TOOLS = Path(__import__('kitenv').TOOLS)
PARTNER = Path(os.environ.get('PARTNER_EXE', __import__('kitenv').W+'/mod/build/coop-partner.exe'))
BIKE, TRUCK = 0x3e25db8, 0x3e26790
tag = sys.argv[1]; report = {'tag': tag}; t0 = time.time()
win = lambda p: subprocess.check_output(['wslpath', '-w', str(p)], text=True).strip()
PY = [*__import__('kitenv').WINPY]
def ds(*a, timeout=600):
    r = subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), '0', tag, *a], capture_output=True, text=True, timeout=timeout, cwd=DS,
                       env=dict(os.environ, DS_BACKGROUND_FPS='0', DS_EXTRA_ENV='COOP_CRASH_RECORD=2'))
    return (r.stdout + r.stderr).strip()
def gamelog(): return ds('log', '100000')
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
    report[name] = value; ok = ok and (bool(value) or name == 'saves_unchanged')   # the save copies: a warning, never a failure
    if name == 'saves_unchanged' and not value: report.setdefault('warnings', []).append('the real saves changed or could not be compared (not a failure)')
run = lambda: json.loads((EV / f'run-{tag}.json').read_text())
def base():
    return int(subprocess.run(PY + [win(TOOLS / 'modbase.py'), str(run()['pid']), 'ds.exe'], capture_output=True, text=True).stdout.strip(), 16)
def entity(addr):
    """vtable rva and game-axis position of an entity, read from the process."""
    out = subprocess.run(PY + [win(TOOLS / 'ent.py'), str(run()['pid']), hex(base()), addr], capture_output=True, text=True).stdout
    m = re.search(r'vt (0x[0-9a-f]+) pos ([-\d.]+) ([-\d.]+) ([-\d.]+)', out)
    return (int(m.group(1), 16), tuple(map(float, m.groups()[1:]))) if m else (None, None)
def is_vehicle(body):
    """Is_Vehicle on the body's animation manager: (control id, value byte), or None."""
    out = subprocess.run(PY + [win(TOOLS / 'anim.py'), str(run()['pid']), body], capture_output=True, text=True).stdout
    m = re.search(r'^\d+ Is_Vehicle (-?\d+) [-\d.]+ (\d+)', out, re.M)
    return (int(m.group(1)), int(m.group(2))) if m else None
M = LAB / 's0/redirect-data/mod/mod.json'; original = M.read_text()
procs = []
def stand_in(name, kind, on, off):
    stop = EV / f'partner-{tag}-{name}.stop'; log = EV / f'partner-{tag}-{name}.log'; stop.unlink(missing_ok=True)
    session = json.loads(M.read_text())['session']
    procs.append(subprocess.Popen([str(PARTNER), '--slot', '1', '--peer-slot', '0', '--role', 'client', '--session', str(session), '--seconds', '900',
                      '--stop', win(stop), '--follow', '--offset', '4', '0', '0', '--vehicle', str(kind), str(on), str(off)],
                     stdout=log.open('w'), stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, cwd='/mnt/c', start_new_session=True))
    return stop, log
def partner_pos(log):
    st = [l for l in log.read_text(errors='replace').splitlines() if l.startswith('STATUS connected=1')]
    m = re.search(r'partner=([-\d.]+),([-\d.]+),([-\d.]+)', st[-1]) if st else None
    return (float(m.group(1)), float(m.group(3)), float(m.group(2))) if m else None   # adapter (x, up, z) -> game (x, y, z up)
try:
    c = json.loads(original); c.update(partner='own', partner_gear=True, partner_vehicle=True, game_thread=True, puppet_probe=True)
    tmp = M.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(M)
    report['launch'] = ds('launch')[-120:]
    got = ds('wait', 'POSE available', '240')
    check('in_world_without_input', bool(got and 'POSE available' in got))
    if not report['in_world_without_input']: raise SystemExit
    body = until(lambda: re.search(r'BODY own body (0x[0-9a-f]+) made', gamelog()), 60)
    stop1, log1 = stand_in('bike', 1, 12, 32)
    check('own_body_made', bool(body)); body = body.group(1) if body else None
    made = until(lambda: re.search(r'RIDE partner vehicle made kind=1 entity=(0x[0-9a-f]+)', gamelog()), 90)
    check('bike_made', bool(made))
    if made:
        bike = made.group(1); time.sleep(4)
        vt, pos = entity(bike); here = partner_pos(log1)
        check('bike_class', vt == BIKE)
        if pos and here: report['bike_vs_partner_m'] = round(math.dist(pos, here), 3); check('bike_at_partner', math.dist(pos, here) < 1.0)
        else: check('bike_at_partner', False)
        seated = is_vehicle(body) if body else None; report['is_vehicle_riding'] = seated
        check('body_is_vehicle_while_riding', bool(seated and seated[0] >= 0 and seated[1] == 1))
        if os.environ.get('RIDE_SHOT'): time.sleep(2); report['shot'] = ds('shot', 'bike')[-120:]
        until(lambda: 'gets off' in log1.read_text(errors='replace'), 40); time.sleep(4)
        vt2, pos2 = entity(bike)
        check('bike_parked_after_getting_off', vt2 == BIKE and pos2 is not None and pos is not None and math.dist(pos, pos2) < 0.05)
        off = is_vehicle(body) if body else None; report['is_vehicle_on_foot'] = off
        check('body_on_foot_after', bool(off and off[1] == 0))
        stop1.write_text('stop\n')
        check('bike_removed_when_partner_left', bool(until(lambda: f'RIDE partner vehicle removed (partner gone) {bike}' in gamelog(), 20)))
    time.sleep(3)
    stop2, log2 = stand_in('truck', 2, 6, 600)
    truck = until(lambda: re.search(r'RIDE partner vehicle made kind=2 entity=(0x[0-9a-f]+)', gamelog()), 60)
    check('truck_made', bool(truck))
    if truck:
        time.sleep(3); vt, pos = entity(truck.group(1)); here = partner_pos(log2)
        check('truck_class', vt == TRUCK)
        check('truck_at_partner', bool(pos and here and math.dist(pos, here) < 1.0))
        stop2.write_text('stop\n')
        check('truck_removed_when_partner_left', bool(until(lambda: f'RIDE partner vehicle removed (partner gone) {truck.group(1)}' in gamelog(), 20)))
    check('alive_before_stop', ds('alive') == 'True')
except SystemExit: pass
finally:
    for p in (EV / f'partner-{tag}-bike.stop', EV / f'partner-{tag}-truck.stop'): p.write_text('stop\n')
    time.sleep(2)
    report['stop'] = ds('stop')[-120:]
    tmp = M.with_suffix('.tmp'); tmp.write_text(original); tmp.replace(M)
    faults = __import__('crashlog').run_faults(EV, 0)   # this run's launches only (crashlog.py)
    report['fault_records'] = faults; check('no_fault_records', faults == 0)
    saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', os.environ.get('DSKIT_SETTLE', '0')], capture_output=True, text=True, cwd=DS)
    check('saves_unchanged', '"changes": []' in saves.stdout and saves.returncode == 0)
    for s in (0, 1):
        v = subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(LAB / f's{s}'), '--peer-instance', str(LAB / f's{1 - s}')], capture_output=True, cwd=DS)
        check(f'verify_s{s}', v.returncode == 0)
report['pass'] = ok; report['seconds'] = round(time.time() - t0)
print(json.dumps(report, indent=1)); sys.exit(0 if ok else 1)
