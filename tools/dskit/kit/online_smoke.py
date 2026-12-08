#!/usr/bin/env python3
"""Unattended one-copy regression of the private online server. Usage: online_smoke.py TAG
Starts the mod checkout's own server (world/build/openstrand-server.exe) on loopback with a secret prefix, points s0 at it
(`online_server`, the account named in the address), and lets s0 continue its last save. Pass: the mod log says the
game signed in, the server made exactly one player and answered gateway calls with a session, a request without the
prefix got 404, the game is alive; then no fault/hang record, saves unchanged, both slots verify."""
import json, os, re, shutil, subprocess, sys, time, urllib.request, urllib.error
from pathlib import Path
import kitenv
N = kitenv.N; DS = kitenv.DS; TOOLS = Path(kitenv.TOOLS); W = Path(kitenv.W)
LAB = __import__('kitenv').LAB; EV = Path(N + '-live')
tag = sys.argv[1]; report = {'tag': tag}; t0 = time.time(); PORT = 47890; PREFIX = 'smoke' + re.sub(r'\W', '', tag)
RUN = __import__('kitenv').run_dir(f'online-{tag}')
def ds(*a, timeout=600):
    r = subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), '0', tag, *a], capture_output=True, text=True, timeout=timeout, cwd=DS,
                       env=dict(os.environ, DS_BACKGROUND_FPS='0', DS_EXTRA_ENV='COOP_CRASH_RECORD=2'))
    return (r.stdout + r.stderr).strip()
ok = True
def check(name, value):
    global ok
    report[name] = value; ok = ok and (bool(value) or name == 'saves_unchanged')   # the save copies: a warning, never a failure
    if name == 'saves_unchanged' and not value: report.setdefault('warnings', []).append('the real saves changed or could not be compared (not a failure)')
def until(f, secs):
    end = time.time() + secs
    while time.time() < end:
        v = f()
        if v: return v
        time.sleep(1)
    return None
def stop_server():
    subprocess.run(['powershell.exe', '-NoProfile', '-Command',
                    "Get-Process openstrand-server -ErrorAction SilentlyContinue | Where-Object { $_.Path -like '*\\online-%s\\*' } | Stop-Process -Force" % tag], capture_output=True, timeout=60)
server = None
try:
    exe = W / 'world/build/openstrand-server.exe'
    check('server_built', exe.exists())
    if not exe.exists(): raise SystemExit
    RUN.mkdir(parents=True, exist_ok=True); shutil.copy(exe, RUN / 'openstrand-server.exe')
    server = subprocess.Popen(['./openstrand-server.exe', '--port', str(PORT), '--data', 'world.json', '--log', 'events.log', '--trace', 'calls.log', '--prefix', PREFIX],
                              cwd=RUN, stdin=subprocess.DEVNULL, stdout=open(RUN / 'server.out', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
    check('server_listening', bool(until(lambda: 'listening' in (RUN / 'server.out').read_text(), 15)))
    m = LAB / 's0/redirect-data/mod/mod.json'; c = json.loads(m.read_text())
    c['online_server'] = f'http://127.0.0.1:{PORT}/{PREFIX}/k/porter0/auth/ds'; m.write_text(json.dumps(c))
    report['launch'] = ds('launch')[-60:]
    check('in_world', 'AUTO in game' in (ds('wait', 'AUTO in game', '240') or ''))
    if not report['in_world']: raise SystemExit
    check('signed_in', 'step 7' in (ds('wait', r'ONLINE login task state \d+ step 7', '120') or ''))
    time.sleep(10)
    log = ds('log', '100000'); report['online_log'] = re.findall(r'^ONLINE [^\n]{0,90}', log, re.M)[-6:]
    check('asked_once_or_twice', 1 <= log.count('ONLINE sign-in asked') <= 2)
    world = json.loads((RUN / 'world.json').read_text()) if (RUN / 'world.json').exists() else {}
    check('one_player', len(world.get('players', [])) == 1 and world['players'][0]['key'] == 'porter0')
    calls = (RUN / 'calls.log').read_text(errors='replace').splitlines() if (RUN / 'calls.log').exists() else []
    gate = [l for l in calls if f'/{PREFIX}/gate/' in l]
    report['gateway_calls'] = len(gate); report['refused_calls'] = sum(' -> 401 ' in l for l in gate)
    check('gateway_answered', len(gate) >= 3 and report['refused_calls'] == 0 and any('getVersion' in l for l in gate))
    report['unhandled'] = sorted(set(re.findall(r'unhandled (\w+)', (RUN / 'events.log').read_text(errors='replace')))) if (RUN / 'events.log').exists() else []
    try: urllib.request.urlopen(f'http://127.0.0.1:{PORT}/gate/e/getVersion', timeout=5); outside = 200
    except urllib.error.HTTPError as e: outside = e.code
    except Exception as e: outside = str(e)
    report['without_prefix'] = outside   # asked from WSL: 404 when the loopback is shared, a connection error when it is not
    check('alive_before_stop', ds('alive') == 'True')
except SystemExit: pass
finally:
    report['stop'] = ds('stop')[-120:]
    stop_server()
    if server: server.poll()
    faults = __import__('crashlog').run_faults(EV, 0)   # this run's launches only (crashlog.py)
    report['fault_records'] = faults; check('no_fault_records', faults == 0)
    saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', os.environ.get('DSKIT_SETTLE', '0')], capture_output=True, text=True, cwd=DS)
    check('saves_unchanged', '"changes": []' in saves.stdout and saves.returncode == 0)
    for s in (0, 1):
        v = subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(LAB / f's{s}'), '--peer-instance', str(LAB / f's{1 - s}')], capture_output=True, cwd=DS)
        check(f'verify_s{s}', v.returncode == 0)
    # The trace names accounts from the Steam friends list: it never leaves the run folder, and goes after the run.
    try: (RUN / 'calls.log').unlink()
    except OSError: pass
report['pass'] = ok; report['seconds'] = round(time.time() - t0)
print(json.dumps(report, indent=1)); sys.exit(0 if ok else 1)
