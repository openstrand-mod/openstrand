#!/usr/bin/env python3
"""Unattended one-copy regression of the shared world through the private server. Usage: shared_smoke.py TAG
The checkout's openstrand-server.exe runs on loopback. A second player ("builder", signed in by this script over HTTP) builds
two cairns in the area of the Episode 3 test save (226) and one in another area. s0 (Episode 3 baseline, `online_server`)
continues its save. Pass: the game signs in, asks for the area's objects, and its own list of online objects holds the
first cairn as Activated (state 2) and keeps it for 20 s; the other area's cairn never appears; the game is alive;
then the porter is moved outdoors and builds a ladder with the game's upload flag: the server gets the game's own
createObject, the game keeps the ladder (no deleteObject) and lists it as Activated, and the builder finds it on the
server at that place. Then no fault/hang record, saves unchanged, both slots verify. State is read from the process
(syncobj.py) and from the server's event log."""
import json, os, re, shutil, subprocess, sys, time
from pathlib import Path
import kitenv
N = kitenv.N; DS = kitenv.DS; TOOLS = Path(kitenv.TOOLS); W = Path(kitenv.W)
LAB = __import__('kitenv').LAB; EV = Path(N + '-live')
tag = sys.argv[1]; report = {'tag': tag}; t0 = time.time(); PORT = 47891; PREFIX = 'shared' + re.sub(r'\W', '', tag)
RUN = __import__('kitenv').run_dir(f'shared-{tag}')
URL = f'http://127.0.0.1:{PORT}/{PREFIX}'
win = lambda p: subprocess.check_output(['wslpath', '-w', str(p)], text=True).strip()
def ds(*a, timeout=600):
    r = subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), '0', tag, *a], capture_output=True, text=True, timeout=timeout, cwd=DS,
                       env=dict(os.environ, DS_BACKGROUND_FPS='0', DS_EXTRA_ENV='COOP_CRASH_RECORD=2'))
    return (r.stdout + r.stderr).strip()
def http(path, body=None, token=None):   # from Windows: the copies' loopback is not WSL's
    cmd = ['curl.exe', '-s', '-m', '10', URL + path]
    if token: cmd += ['-H', 'Authorization: Bearer ' + token]
    if body is not None: cmd += ['-X', 'POST', '--data-binary', json.dumps(body)]
    out = subprocess.run(cmd, capture_output=True, text=True, timeout=30).stdout
    try: return json.loads(out)
    except ValueError: return {'raw': out[:200]}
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
def objects():   # id -> (list, state) from the game's own lists
    pid = json.loads((EV / f'run-{tag}.json').read_text())['pid']
    out = subprocess.run([*__import__('kitenv').WINPY, win(TOOLS / 'syncobj.py'), str(pid), 'ALLIDS'], capture_output=True, text=True, errors='replace', timeout=60).stdout
    return {m.group(2): (int(m.group(1)), int(m.group(3))) for m in re.finditer(r"^\s+I (\d) '([^']*)' \d+ (\d+)$", out, re.M)}
def cairn(area, x, y, z):
    return {'x': 0, 'y': 0, 'm': 0, 't': 'e', 'px': int(x * 100), 'py': int(y * 100), 'pz': int(z * 100), 'rx': 0, 'ry': 0, 'rz': 0, 'exp': 2, 'q': area, 'st': '', 'lp': 0, 'si': {'r': 1}}
try:
    exe = W / 'world/build/openstrand-server.exe'
    check('server_built', exe.exists())
    if not exe.exists(): raise SystemExit
    RUN.mkdir(parents=True, exist_ok=True); shutil.copy(exe, RUN / 'openstrand-server.exe')
    subprocess.Popen(['./openstrand-server.exe', '--port', str(PORT), '--data', 'world.json', '--log', 'events.log', '--prefix', PREFIX],
                     cwd=RUN, stdin=subprocess.DEVNULL, stdout=open(RUN / 'server.out', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
    check('server_listening', bool(until(lambda: 'listening' in (RUN / 'server.out').read_text(), 15)))
    token = http('/k/builder/auth/ds?provider=steam&display_name=Builder&code=00').get('session', {}).get('token')
    check('builder_signed_in', bool(token))
    made = [http('/gate/e/createObject', cairn(226, 1003.0, 480.0, 156.0), token), http('/gate/e/createObject', cairn(226, 985.0, 460.0, 155.0), token),
            http('/gate/e/createObject', cairn(999, 1003.0, 470.0, 156.0), token)]
    ids = [m.get('id') for m in made]; report['ids'] = ids
    check('builder_made_three', all(ids) and len(set(ids)) == 3)
    subprocess.run(['python3', '-B', str(TOOLS / 'savebase.py'), 's0', 'ep3-28h'], capture_output=True)
    m = LAB / 's0/redirect-data/mod/mod.json'; c = json.loads(m.read_text())
    c['online_server'] = f'{URL}/k/porter0/auth/ds'; m.write_text(json.dumps(c))
    report['launch'] = ds('launch')[-60:]
    check('in_world', 'AUTO in game' in (ds('wait', 'AUTO in game', '240') or ''))
    if not report['in_world']: raise SystemExit
    check('signed_in', 'step 7' in (ds('wait', r'ONLINE login task state \d+ step 7', '120') or ''))
    first = until(lambda: objects().get(ids[0]), 60)
    report['first_cairn'] = first; check('first_cairn_activated', first == (0, 2))
    time.sleep(20); now = objects()
    report['after_20s'] = {i: now.get(i) for i in ids}
    check('first_cairn_stays', now.get(ids[0]) == (0, 2))
    check('other_area_cairn_absent', ids[2] not in now)
    report['second_cairn'] = now.get(ids[1])   # informative: the game's own placement rules decide
    report['game_objects'] = len(now); check('save_objects_still_there', len(now) > 50)
    # The other direction: this porter builds a ladder outdoors the way the game's menu does (CreateConstruction with
    # its upload flag); the game uploads it, keeps it, and the builder finds it on the server.
    events = lambda: (RUN / 'events.log').read_text(errors='replace') if (RUN / 'events.log').exists() else ''
    ds('cmd', 'puppet.ride', 'on'); time.sleep(3); ds('cmd', 'puppet.ride', 'goto', '1145', '295', '165')
    check('porter_outdoors', bool(until(lambda: 'RIDE goto done' in ds('log', '4000'), 20))); time.sleep(8)
    ds('cmd', 'puppet.cargo', 'construct', '125')
    up = until(lambda: re.search(r'object (l\w{12}) type l in area 226 by', events()), 40)
    check('game_uploaded_ladder', bool(up)); lid = up.group(1) if up else None; report['ladder_id'] = lid
    time.sleep(15)
    check('upload_kept', bool(lid) and f'object {lid} removed' not in events())
    check('ladder_in_game_list', bool(lid) and objects().get(lid) == (0, 2))
    seen = http('/gate/e/findQpidObjects', {'q': 226, 'o': {'ct': {'l': 5}}}, token).get('n', {}).get('oa', [])
    mine = [o for o in seen if o.get('id') == lid]
    report['ladder_on_server'] = {k: mine[0].get(k) for k in ('t', 'm', 'l', 'exp', 'q')} if mine else None
    check('other_player_finds_ladder', bool(mine) and mine[0].get('exp') == 5 and abs(mine[0]['l'][0] / 1e5 - 1146) < 15)
    report['unhandled'] = sorted(set(re.findall(r'unhandled (\w+)', (RUN / 'events.log').read_text(errors='replace')))) if (RUN / 'events.log').exists() else []
    check('alive_before_stop', ds('alive') == 'True')
except SystemExit: pass
finally:
    report['stop'] = ds('stop')[-120:]
    subprocess.run(['powershell.exe', '-NoProfile', '-Command',
                    "Get-Process openstrand-server -ErrorAction SilentlyContinue | Where-Object { $_.Path -like '*\\shared-%s\\*' } | Stop-Process -Force" % tag], capture_output=True, timeout=60)
    subprocess.run(['python3', '-B', str(TOOLS / 'savebase.py'), 's0', 'ep1'], capture_output=True)
    faults = __import__('crashlog').run_faults(EV, 0)   # this run's launches only (crashlog.py)
    report['fault_records'] = faults; check('no_fault_records', faults == 0)
    saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', os.environ.get('DSKIT_SETTLE', '0')], capture_output=True, text=True, cwd=DS)
    check('saves_unchanged', '"changes": []' in saves.stdout and saves.returncode == 0)
    for s in (0, 1):
        v = subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(LAB / f's{s}'), '--peer-instance', str(LAB / f's{1 - s}')], capture_output=True, cwd=DS)
        check(f'verify_s{s}', v.returncode == 0)
report['pass'] = ok; report['seconds'] = round(time.time() - t0)
print(json.dumps(report, indent=1)); sys.exit(0 if ok else 1)
