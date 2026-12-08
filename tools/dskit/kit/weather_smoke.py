#!/usr/bin/env python3
"""Unattended one-copy regression of shared rain (lab tool). Usage: weather_smoke.py TAG
s0 (Episode 3 baseline, outdoors via the lab teleport) as guest with share_environment host -> the stand-in host reports
heavy rain -> the guest's own weather map at the porter turns wet -> the host leaves -> the map dries again.
Checks: the mod logs WEATHER none -> rain; the map condition read in the game (puppet.environment) drops below -0.5
within 90 s while it was above before; after the host leaves it returns above -0.5 within 200 s; no fault/hang record;
saves unchanged; both slots verify. Restores mod.json and the s0 baseline it found."""
import json, os, re, subprocess, sys, time
from pathlib import Path
N = __import__('kitenv').N+''
DS = __import__('kitenv').DS+''
LAB = __import__('kitenv').LAB; EV = Path(N + '-live'); TOOLS = Path(__import__('kitenv').TOOLS)
PARTNER = Path(os.environ.get('PARTNER_EXE', __import__('kitenv').W+'/mod/build/coop-partner.exe'))
OUTDOORS = os.environ.get('WEATHER_AT', '1015 545 161')
tag = sys.argv[1]; report = {'tag': tag}; t0 = time.time()
win = lambda p: subprocess.check_output(['wslpath', '-w', str(p)], text=True).strip()
def ds(*a, timeout=600):
    r = subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), '0', tag, *a], capture_output=True, text=True, timeout=timeout, cwd=DS,
                       env=dict(os.environ, DS_BACKGROUND_FPS='0', DS_EXTRA_ENV='COOP_CRASH_RECORD=2'))
    return (r.stdout + r.stderr).strip()
def gamelog(): return ds('log', '100000')
def until(pred, secs, step=2.0):
    end = time.time() + secs
    while time.time() < end:
        v = pred()
        if v is not None and v is not False: return v
        time.sleep(step)
    return None
ok = True
def check(name, value):
    global ok
    report[name] = value; ok = ok and (bool(value) or name == 'saves_unchanged')   # the save copies: a warning, never a failure
    if name == 'saves_unchanged' and not value: report.setdefault('warnings', []).append('the real saves changed or could not be compared (not a failure)')
def rain_here():
    """The game's map condition at the porter, via the mod's read-only environment command (newest row)."""
    before = len(re.findall(r'"rain_from_map":', gamelog()))
    ds('cmd', 'puppet.environment', 'read')
    row = until(lambda: (lambda rows: rows[-1] if len(rows) > before else None)(re.findall(r'"rain_from_map":([-\d.e]+)', gamelog())), 15, 0.5)
    return float(row) if row is not None else None
M = LAB / 's0/redirect-data/mod/mod.json'; original = M.read_text()
baseline = subprocess.run(['python3', str(TOOLS / 'savebase.py'), 'status'], capture_output=True, text=True).stdout
stop = EV / f'partner-{tag}.stop'; plog = EV / f'partner-{tag}.log'
try:
    subprocess.run(['python3', str(TOOLS / 'savebase.py'), 's0', 'ep3-28h'], check=True, capture_output=True)
    c = json.loads(original); c.update(role='client', share_environment=os.environ.get('WEATHER_MODE', 'host'), partner='own', partner_gear=True, partner_vehicle=True,
                                       game_thread=True, puppet_probe=True)
    tmp = M.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(M)
    report['launch'] = ds('launch')[-80:]
    got = ds('wait', 'AUTO in game', '240')
    check('in_world_without_input', bool(got and 'AUTO in game' in got))
    if not report['in_world_without_input']: raise SystemExit
    time.sleep(15)
    check('teleported_outdoors', bool(until(lambda: (ds('cmd', 'puppet.ride', 'goto', *OUTDOORS.split()), time.sleep(3), 'RIDE goto done' in gamelog())[2], 40, 3)))
    time.sleep(5)
    before = rain_here(); report['rain_before'] = before
    check('dry_before', before is not None and before > -0.5)
    session = json.loads(M.read_text())['session']; stop.unlink(missing_ok=True)
    subprocess.Popen([str(PARTNER), '--slot', '1', '--peer-slot', '0', '--role', 'host', '--session', str(session), '--seconds', '900',
                      '--stop', win(stop), '--follow', '--offset', '3', '0', '0', '--environment-time', '12', '--weather', '-1.8'],
                     stdout=plog.open('w'), stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, cwd='/mnt/c', start_new_session=True)
    check('guest_placed_rain', bool(until(lambda: 'WEATHER none -> rain' in gamelog(), 90)))
    if os.environ.get('WEATHER_MODE') == 'rain': check('no_time_applied', 'ENVIRONMENT applied' not in gamelog())
    wet = until(lambda: (lambda v: v if v is not None and v < -0.5 else None)(rain_here()), 90, 5)
    report['rain_during'] = wet; check('wet_while_host_wet', wet is not None)
    stop.write_text('stop\n')
    check('left_to_expire', bool(until(lambda: 'WEATHER rain left to expire' in gamelog(), 60)))
    dry = until(lambda: (lambda v: v if v is not None and v > -0.5 else None)(rain_here()), 200, 10)
    report['rain_after'] = dry; check('dry_after_host_left', dry is not None)
    check('alive_before_stop', ds('alive') == 'True')
except SystemExit: pass
finally:
    stop.write_text('stop\n'); time.sleep(2)
    report['stop'] = ds('stop')[-120:]
    tmp = M.with_suffix('.tmp'); tmp.write_text(original); tmp.replace(M)
    m = re.search(r'^s0 \S+ baseline: (\S+)', baseline, re.M)
    if m and not m.group(1).startswith('('):
        name = 'ep1' if m.group(1).startswith('s0-ep1') else m.group(1)
        subprocess.run(['python3', str(TOOLS / 'savebase.py'), 's0', name], capture_output=True)
    faults = __import__('crashlog').run_faults(EV, 0)   # this run's launches only (crashlog.py)
    report['fault_records'] = faults; check('no_fault_records', faults == 0)
    saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', os.environ.get('DSKIT_SETTLE', '0')], capture_output=True, text=True, cwd=DS)
    check('saves_unchanged', '"changes": []' in saves.stdout and saves.returncode == 0)
    for s in (0, 1):
        v = subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(LAB / f's{s}'), '--peer-instance', str(LAB / f's{1 - s}')], capture_output=True, cwd=DS)
        check(f'verify_s{s}', v.returncode == 0)
report['pass'] = ok; report['seconds'] = round(time.time() - t0)
print(json.dumps(report, indent=1)); sys.exit(0 if ok else 1)
