#!/usr/bin/env python3
"""Research for the strand design doc (items 1-3). Usage: strand_probe.py TAG [COUNT]
One copy (s0, Episode 3 baseline) signed in to the checkout's openstrand-server on loopback. A builder named
"Bea · North" (a name with the server in it) builds COUNT cairns in area 226 on a grid by (1003,480) (SPACING metres apart, default 4); s0 loads. LADDER=1 serves a game-made ladder instead of cairns (area 226 does not ask for ladders);
GOTO="X Y HEADING" and STEPS=N place the porter and walk him N short steps with a picture after each. Records: how many of them the game lists and Activates (objects per area), screenshots of the
porter standing by the first cairn before and after a scan (what the game shows about a builder), then the builder
deletes the first cairn and the game's list is watched for 90 s (removal). Then stop, saves unchanged, verify."""
import json, os, re, shutil, subprocess, sys, time, urllib.parse
from pathlib import Path
import kitenv
N = kitenv.N; DS = kitenv.DS; TOOLS = Path(kitenv.TOOLS); W = Path(kitenv.W)
LAB = __import__('kitenv').LAB; EV = Path(N + '-live')
tag = sys.argv[1]; COUNT = int(sys.argv[2]) if len(sys.argv) > 2 else 40
report = {'tag': tag, 'count': COUNT}; t0 = time.time(); PORT = 47893; PREFIX = 'strand' + re.sub(r'\W', '', tag)
RUN = __import__('kitenv').run_dir(f'strand-{tag}')
URL = f'http://127.0.0.1:{PORT}/{PREFIX}'
win = lambda p: subprocess.check_output(['wslpath', '-w', str(p)], text=True).strip()
def ds(*a, timeout=600):
    r = subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), '0', tag, *a], capture_output=True, text=True, timeout=timeout, cwd=DS,
                       env=dict(os.environ, DS_BACKGROUND_FPS='0', DS_EXTRA_ENV='COOP_CRASH_RECORD=2'))
    return (r.stdout + r.stderr).strip()
def http(path, body=None, token=None):
    cmd = ['curl.exe', '-s', '-m', '10', URL + path]
    if token: cmd += ['-H', 'Authorization: Bearer ' + token]
    if body is not None: cmd += ['-X', 'POST', '--data-binary', json.dumps(body)]
    out = subprocess.run(cmd, capture_output=True, text=True, timeout=30).stdout
    try: return json.loads(out)
    except ValueError: return {'raw': out[:200]}
def until(f, secs):
    end = time.time() + secs
    while time.time() < end:
        v = f()
        if v: return v
        time.sleep(1)
    return None
def objects():
    pid = json.loads((EV / f'run-{tag}.json').read_text())['pid']
    out = subprocess.run([*__import__('kitenv').WINPY, win(TOOLS / 'syncobj.py'), str(pid), 'ALLIDS'], capture_output=True, text=True, errors='replace', timeout=60).stdout
    return {m.group(2): (int(m.group(1)), int(m.group(3))) for m in re.finditer(r"^\s+I (\d) '([^']*)' \d+ (\d+)$", out, re.M)}
def cairn(area, x, y, z):
    return {'x': 0, 'y': 0, 'm': 0, 't': 'e', 'px': int(x * 100), 'py': int(y * 100), 'pz': int(z * 100), 'rx': 0, 'ry': 0, 'rz': 0, 'exp': 2, 'q': area, 'st': '', 'lp': 0, 'si': {'r': 1}}
def shot(name):
    ds('shot', f'strand-{tag}-{name}'); time.sleep(1)
events = lambda: (RUN / 'events.log').read_text(errors='replace') if (RUN / 'events.log').exists() else ''
try:
    RUN.mkdir(parents=True, exist_ok=True); shutil.copy(W / 'world/build/openstrand-server.exe', RUN / 'openstrand-server.exe')
    subprocess.Popen(['./openstrand-server.exe', '--port', str(PORT), '--data', 'world.json', '--log', 'events.log', '--prefix', PREFIX],
                     cwd=RUN, stdin=subprocess.DEVNULL, stdout=open(RUN / 'server.out', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
    assert until(lambda: 'listening' in (RUN / 'server.out').read_text(), 15)
    name = urllib.parse.quote('Bea · North')
    token = http(f'/k/builder/auth/ds?provider=steam&display_name={name}&code=00').get('session', {}).get('token')
    report['builder_signed_in'] = bool(token)
    side = max(1, int(COUNT ** 0.5 + 0.999)); ids = []
    for i in range(COUNT):
        step = float(os.environ.get('SPACING', '4')); x = 1003.0 + (i % side) * step; y = 480.0 + (i // side) * step
        post = cairn(226, x, y, 156.0) if not os.environ.get('LADDER') else {"x": 9, "y": 7, "m": 22123, "t": "l", "px": 114599320, "py": 29275016, "pz": 14947198, "rx": -9538865, "ry": -685529, "rz": -16005470, "exp": 5, "q": 226, "st": "0", "p": 0, "lp": 0}
        ids.append(http('/gate/e/createObject', post, token).get('id'))
    report['made'] = sum(1 for i in ids if i)
    subprocess.run(['python3', '-B', str(TOOLS / 'savebase.py'), 's0', 'ep3-28h'], capture_output=True)
    m = LAB / 's0/redirect-data/mod/mod.json'; orig = m.read_text(); c = json.loads(orig)
    c['online_server'] = f'{URL}/k/porter0/auth/ds'; m.write_text(json.dumps(c))
    report['launch'] = ds('launch')[-60:]
    report['in_world'] = 'AUTO in game' in (ds('wait', 'AUTO in game', '240') or '')
    m.write_text(orig)
    if not report['in_world']: raise SystemExit
    report['signed_in'] = 'step 7' in (ds('wait', r'ONLINE login task state \d+ step 7', '120') or '')
    until(lambda: objects().get(ids[0]), 60); time.sleep(20)
    now = objects()
    report['listed'] = sum(1 for i in ids if i in now)
    report['activated'] = sum(1 for i in ids if now.get(i) == (0, 2))
    report['states'] = {}
    for i in ids:
        if i in now: report['states'][str(now[i])] = report['states'].get(str(now[i]), 0) + 1
    kinds = {}
    for i, st in now.items():   # what the game already holds of each kind (its save's online objects), by state
        if i in ids: continue
        k = kinds.setdefault(i[:1], {}); k[str(st)] = k.get(str(st), 0) + 1
    report['save_kinds'] = kinds
    report['find_calls'] = len(re.findall(r'findQpidObjects|find', events()))
    report['served_lines'] = [l for l in events().splitlines() if 'served' in l or 'find' in l][-5:]
    # Stand by the first cairn and look at it.
    ds('cmd', 'puppet.ride', 'on'); time.sleep(3); ds('cmd', 'puppet.ride', 'goto', *os.environ.get('GOTO', '1000 480 90').split())
    until(lambda: 'RIDE goto done' in ds('log', '4000'), 20); time.sleep(6)
    ds('cmd', 'puppet.ride', 'off'); time.sleep(2)
    shot('near'); ds('pad', 'tap Q 200'); time.sleep(2.5); shot('scan')
    [(ds('pad', 'key W 700'), time.sleep(1.5), shot(f'close{k}')) for k in range(int(os.environ.get('STEPS', '1')))]
    # Removal: the builder deletes the first cairn.
    report['delete'] = http('/gate/e/deleteObject', {'id': ids[0]}, token)
    seen = []
    for k in range(18):
        time.sleep(5); s = objects().get(ids[0]); seen.append(s)
        if s is None: break
    report['after_delete'] = seen; shot('after-delete')
    report['alive'] = ds('alive') == 'True'
    report['unhandled'] = sorted(set(re.findall(r'unhandled (\w+)', events())))
except SystemExit: pass
finally:
    report['stop'] = ds('stop')[-120:]
    subprocess.run(['powershell.exe', '-NoProfile', '-Command',
                    "Get-Process openstrand-server -ErrorAction SilentlyContinue | Where-Object { $_.Path -like '*\\strand-%s\\*' } | Stop-Process -Force" % tag], capture_output=True, timeout=60)
    subprocess.run(['python3', '-B', str(TOOLS / 'savebase.py'), 's0', 'ep1'], capture_output=True)
    report['faults'] = __import__('crashlog').run_faults(EV, 0)   # this run's launches only (crashlog.py)
    saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', os.environ.get('DSKIT_SETTLE', '0')], capture_output=True, text=True, cwd=DS)
    report['saves_unchanged'] = '"changes": []' in saves.stdout and saves.returncode == 0
    for s in (0, 1):
        v = subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(LAB / f's{s}'), '--peer-instance', str(LAB / f's{1 - s}')], capture_output=True, cwd=DS)
        report[f'verify_s{s}'] = v.returncode == 0
report['seconds'] = round(time.time() - t0)
(EV / f'strand-{tag}.json').write_text(json.dumps(report, indent=1))
print(json.dumps(report, indent=1))
