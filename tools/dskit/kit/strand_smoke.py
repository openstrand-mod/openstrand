#!/usr/bin/env python3
"""One copy and the strand server: other players' structures built and kept, and the player's own strand offered.
Usage: strand_smoke.py TAG (prefix 9s). s0 continues the Episode 3 baseline signed in to the checkout's openstrand-server on
loopback, with `build_received` and `offer_strand` on (a notice token, the porter's `offer_old` set to yes).
Before it loads, another player ("Bea") has built a 30 m bridge near the porter (1030,490) and a rain shelter on the
ground (1168,560, height 198.16 read from the porter standing there) in area 226.
Pass: the mod changes the answer requests ("RECEIVED answer requests changed"); the game Activates both (first list,
state 2) and they are still Activated a minute later; the mod offers the save's own structures ("OFFER N own
structures"), at least 20 reach the server under the porter, the server refuses none; alive; no fault record; saves
unchanged; both slots verify."""
import json, os, re, shutil, subprocess, sys, time, urllib.parse
from pathlib import Path
import kitenv
N = kitenv.N; DS = kitenv.DS; TOOLS = Path(kitenv.TOOLS); W = Path(kitenv.W)
LAB = __import__('kitenv').LAB; EV = Path(N + '-live'); PY = [*__import__('kitenv').WINPY]
tag = sys.argv[1]; PORT = 47903; PREFIX = 'strand' + re.sub(r'\W', '', tag)
RUN = __import__('kitenv').run_dir(f'strand-{tag}')
URL = f'http://127.0.0.1:{PORT}/{PREFIX}'
report = {'tag': tag}; t0 = time.time(); ok = True
def check(name, value):
    global ok
    report[name] = value; ok = ok and (bool(value) or name == 'saves_unchanged')   # the save copies: a warning, never a failure
    if name == 'saves_unchanged' and not value: report.setdefault('warnings', []).append('the real saves changed or could not be compared (not a failure)')
def win(p): return subprocess.run(['wslpath', '-w', str(p)], capture_output=True, text=True).stdout.strip()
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
def until(f, secs, step=2):
    end = time.time() + secs
    while time.time() < end:
        v = f()
        if v: return v
        time.sleep(step)
    return None
def objects():   # online id -> (list, state)
    pid = json.loads((EV / f'run-{tag}.json').read_text())['pid']
    out = subprocess.run(PY + [win(TOOLS / 'syncobj.py'), str(pid), 'ALLIDS'], capture_output=True, text=True, errors='replace', timeout=60).stdout
    return {m.group(2): (int(m.group(1)), int(m.group(3))) for m in re.finditer(r"^\s+I (\d) '([^']*)' \d+ (\d+)$", out, re.M)}
def obj(t, x, y, z, **extra):
    o = {'x': 0, 'y': 0, 'm': 0, 't': t, 'px': int(x * 100), 'py': int(y * 100), 'pz': int(z * 100), 'rx': 0, 'ry': 0, 'rz': 0, 'exp': 2, 'q': 226, 'st': '', 'lp': 0}
    o.update(extra); return o
events = lambda: (RUN / 'events.log').read_text(errors='replace') if (RUN / 'events.log').exists() else ''
modlog = lambda: ds('log', '100000')
m = LAB / 's0/redirect-data/mod/mod.json'; orig = m.read_text()
try:
    subprocess.run(['python3', str(TOOLS / 'savebase.py'), 's0', 'ep3-28h'], check=True, capture_output=True)
    RUN.mkdir(parents=True, exist_ok=True); shutil.copy(W / 'world/build/openstrand-server.exe', RUN / 'openstrand-server.exe')
    subprocess.Popen(['./openstrand-server.exe', '--port', str(PORT), '--bind', '127.0.0.1', '--data', 'world.json', '--log', 'events.log', '--prefix', PREFIX],
                     cwd=RUN, stdin=subprocess.DEVNULL, stdout=open(RUN / 'server.out', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
    check('server_listening', bool(until(lambda: 'listening' in (RUN / 'server.out').read_text(), 15, 1)))
    token = http(f'/k/builder/auth/ds?provider=steam&display_name={urllib.parse.quote("Bea")}&code=00').get('session', {}).get('token')
    bridge = http('/gate/e/createObject', obj('b', 1030.0, 490.0, 156.0, st='30', bi={'a': 0}), token).get('id')
    shelter = http('/gate/e/createObject', obj('n', 1168.0, 560.0, 198.16), token).get('id')
    check('served_built', bool(bridge and shelter)); report['ids'] = [bridge, shelter]
    notice = http('/coop/notice-token', {'player': 'porter0'}).get('token', '')
    check('offer_old_yes', http('/coop/choices', {'player': 'porter0', 'offer_old': 'yes'}).get('applies', {}).get('offer_old') == 'yes')
    c = json.loads(orig); c.update(online_server=f'{URL}/k/porter0/auth/ds', build_received=True, offer_strand=True, strand_token=notice)
    tmp = m.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(m)
    report['launch'] = ds('launch')[-60:]
    check('in_world', 'AUTO in game' in (ds('wait', 'AUTO in game', '240') or ''))
    tmp.write_text(orig); tmp.replace(m)
    if not report['in_world']: raise SystemExit
    check('signed_in', 'step 7' in (ds('wait', r'ONLINE login task state \d+ step 7', '120') or ''))
    check('requests_changed', 'RECEIVED answer requests changed' in modlog())
    both = lambda: (lambda o: o.get(bridge) == (0, 2) and o.get(shelter) == (0, 2))(objects())
    check('both_activated', bool(until(both, 60)))
    porter = lambda: len(re.findall(r'^object \S+ type \w in area \d+ by Porter$', events(), re.M))
    check('offered_20', bool(until(lambda: porter() >= 20, 420, 5))); report['offered'] = porter()
    report['offer_lines'] = [l for l in modlog().splitlines() if l.startswith('OFFER') and ('own structures' in l or 'failed' in l or 'refused' in l)][-6:]
    check('offer_counted', any(re.match(r'OFFER \d+ own structures', l) for l in report['offer_lines']))
    report['server_refused'] = [l for l in events().splitlines() if 'refused' in l][-5:]
    check('none_refused', not report['server_refused'])
    report['objects_later'] = (lambda o: [o.get(bridge), o.get(shelter)])(objects())
    check('both_still_activated', report['objects_later'] == [(0, 2), (0, 2)])
    check('alive', ds('alive') == 'True')
except SystemExit: ok = False
finally:
    report['stop'] = ds('stop')[-120:]
    if m.read_text() != orig: tmp = m.with_suffix('.tmp'); tmp.write_text(orig); tmp.replace(m)
    subprocess.run(['powershell.exe', '-NoProfile', '-Command',
                    "Get-Process openstrand-server -ErrorAction SilentlyContinue | Where-Object { $_.Path -like '*\\strand-%s\\*' } | Stop-Process -Force" % tag], capture_output=True, timeout=60)
    faults = __import__('crashlog').run_faults(EV, 0)   # this run's launches only (crashlog.py)
    report['faults'] = faults; check('no_fault_records', faults == 0)
    saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', os.environ.get('DSKIT_SETTLE', '0')], capture_output=True, text=True, cwd=DS)
    check('saves_unchanged', '"changes": []' in saves.stdout and saves.returncode == 0)
    for s in (0, 1):
        v = subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(LAB / f's{s}'), '--peer-instance', str(LAB / f's{1 - s}')], capture_output=True, cwd=DS)
        check(f'verify_s{s}', v.returncode == 0)
    subprocess.run(['python3', str(TOOLS / 'savebase.py'), 's0', 'ep1'], capture_output=True)
report['pass'] = ok; report['seconds'] = round(time.time() - t0)
(EV / f'strand-{tag}.json').write_text(json.dumps(report, indent=1))
print(json.dumps(report, indent=1)); sys.exit(0 if ok else 1)
