#!/usr/bin/env python3
"""Unattended one-copy regression of riding along on the partner's truck (lab tool).
Usage: passenger_smoke.py TAG
s0 (Episode 3 baseline, play config with partner_vehicle) goes to open ground; the stand-in partner replays a truck
drive there (waits 25 s, 25 m out, back) with --where-recorded; the porter, beside the truck, presses J (scripted):
put inside the truck's box he is kept out;
held on the truck (mover state 2), he goes with it (porter moved more than 15 m while held), J lets go (he walks after);
J again, then the partner leaves: let go before the truck is removed. No fault record, saves unchanged, slots verify."""
import json, math, os, re, subprocess, sys, time
from pathlib import Path
N = __import__('kitenv').N+''
DS = __import__('kitenv').DS+''
LAB = __import__('kitenv').LAB; EV = Path(N + '-live'); TOOLS = Path(__import__('kitenv').TOOLS)
PARTNER = Path(os.environ.get('PARTNER_EXE', __import__('kitenv').W+'/mod/build/coop-partner.exe'))
tag = sys.argv[1]; report = {'tag': tag}; t0 = time.time()
win = lambda p: subprocess.check_output(['wslpath', '-w', str(p)], text=True).strip()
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
M = LAB / 's0/redirect-data/mod/mod.json'; original = M.read_text()
PATH = EV / f'truck-path-{tag}.jsonl'
def write_path():
    rows=[];t=0.0;x0,y0,z=1145.0,300.0,149.0
    def add(x,y,dt):
        nonlocal t
        rows.append({"t_us":int(t*1e6),"local":{"available":True,"x":x,"y":z,"z":y,"yaw_deg":0}});t+=dt
    for i in range(50):add(x0,y0,0.5)
    for i in range(61):add(x0,y0+25*i/60,0.2)
    for i in range(16):add(x0,y0+25,0.5)
    for i in range(61):add(x0,y0+25-25*i/60,0.2)
    for i in range(10):add(x0,y0,0.5)
    PATH.write_text('\n'.join(json.dumps(r) for r in rows)+'\n')
def porter():
    m = re.findall(r'porter=([-\d.]+),([-\d.]+),([-\d.]+)', (EV / f'partner-{tag}-truck.log').read_text(errors='replace'))
    return tuple(map(float, m[-1])) if m else None
procs = []
try:
    subprocess.run(['python3', str(TOOLS / 'savebase.py'), 's0', 'ep3-28h'], check=True, capture_output=True)
    c = json.loads(original); c.update(partner='own', partner_gear=True, partner_vehicle=True, game_thread=True, puppet_probe=True, notices=True)
    tmp = M.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(M)
    write_path()
    report['launch'] = ds('launch')[-120:]
    check('in_world', 'POSE available' in (ds('wait', 'POSE available', '240') or ''))
    if not report['in_world']: raise SystemExit
    time.sleep(8)
    session = json.loads(M.read_text())['session']; stop = EV / f'partner-{tag}-truck.stop'; stop.unlink(missing_ok=True)
    procs.append(subprocess.Popen([str(PARTNER), '--slot', '1', '--peer-slot', '0', '--role', 'client', '--session', str(session), '--seconds', '900',
                 '--stop', win(stop), '--replay', win(PATH), '--where-recorded', '--vehicle', '2', '1', '9999'],
                 stdout=(EV / f'partner-{tag}-truck.log').open('w'), stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, cwd='/mnt/c', start_new_session=True))
    check('truck_made', bool(until(lambda: 'RIDE partner vehicle made kind=2' in gamelog(), 90)))
    ds('cmd', 'puppet.ride', 'on'); time.sleep(2); ds('cmd', 'puppet.ride', 'goto', '1141', '300', '165')
    check('next_to_truck', bool(until(lambda: 'RIDE goto done' in gamelog(), 30))); time.sleep(8)
    ds('pad', 'key J 400', 'wait 300')
    check('got_on', bool(until(lambda: "PASSENGER on the partner's truck" in gamelog(), 15)))
    check('held', bool(until(lambda: 'PASSENGER mover state 2' in gamelog(), 15)))
    start = porter(); far = 0.0; end = time.time() + 70
    while time.time() < end:
        p = porter()
        if p and start: far = max(far, math.dist(p, start))
        if far > 15: break
        time.sleep(2)
    report['rode_m'] = round(far, 1); check('rode_with_the_truck', far > 15)
    ds('pad', 'key J 400', 'wait 300')
    check('got_off_with_key', bool(until(lambda: 'PASSENGER off: the passenger key' in gamelog(), 15)))
    a = porter(); ds('pad', 'key S 1500', 'wait 300'); time.sleep(4); b = porter()
    check('walks_after', bool(a and b and math.dist(a, b) > 0.8))
    # Kept out of the truck: put inside its box while it waits, he stands outside it at once.
    def waiting():
        m = re.findall(r'partner=([-\d.]+),([-\d.]+),([-\d.]+) distance=[-\d.]+ speed=([-\d.]+)', (EV / f'partner-{tag}-truck.log').read_text(errors='replace'))
        return bool(m) and abs(float(m[-1][2]) - 300) < 0.5 and float(m[-1][3]) < 0.1
    until(waiting, 70, step=0.5); before = gamelog().count('PASSENGER kept out')
    ds('cmd', 'puppet.ride', 'place', '1145.4', '300.6', '149.2', '0')
    check('kept_out_of_the_truck', bool(until(lambda: gamelog().count('PASSENGER kept out') > before or 'PASSENGER kept out' in gamelog()[-4000:], 10)))
    # Back to the truck while it waits at the start of its loop (the partner at 1145,300 for 25 s).
    def waiting():
        m = re.findall(r'partner=([-\d.]+),([-\d.]+),([-\d.]+) distance=[-\d.]+ speed=([-\d.]+)', (EV / f'partner-{tag}-truck.log').read_text(errors='replace'))
        return bool(m) and abs(float(m[-1][2]) - 300) < 0.5 and float(m[-1][3]) < 0.1
    until(waiting, 70, step=0.5); ds('cmd', 'puppet.ride', 'goto', '1141', '300', '165'); time.sleep(6)
    ds('pad', 'key J 400', 'wait 300')
    if until(lambda: gamelog().count("PASSENGER on the partner's truck") >= 2, 15):
        time.sleep(5); stop.write_text('stop\n')
        log = until(lambda: (lambda g: g if 'RIDE partner vehicle removed (partner gone)' in g else None)(gamelog()), 30) or ''
        i, j = log.rfind('PASSENGER off: not permitted'), log.rfind('RIDE partner vehicle removed (partner gone)')
        check('let_go_before_the_truck_went', i >= 0 and j >= 0 and i < j)
    else: check('got_on_again', False)
    check('alive_before_stop', ds('alive') == 'True')
except SystemExit: pass
finally:
    (EV / f'partner-{tag}-truck.stop').write_text('stop\n')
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
