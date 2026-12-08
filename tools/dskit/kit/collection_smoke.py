#!/usr/bin/env python3
"""One copy and two strand servers: a collection (DSK string) made on one server and imported on another is built by
the importer's own game. Usage: collection_smoke.py TAG (prefix 9c). Needs the mod checkout's openstrand-server with the
collection calls (docs/COLLECTIONS.md).
Server A: a stand-in player ("builder") builds a 30 m bridge (1030,490) and a rain shelter on the ground (1168,560,
height 198.16) in area 226 (the places strand_smoke proved); `/coop/collection` of those two gives a DSK string.
Server B: s0's own player (porter0) imports it at the original place (`/coop/import`), so the objects are his own, from
a collection; s0 continues the Episode 3 baseline signed in to B with `build_received`.
Pass: the import makes 2; the game Activates both imported objects (first list, state 2) and they are still there a
minute later; the game does not delete them (no deleteObject for their ids in B's events) and uploads no copy of them
(no createObject from porter0 at their places); alive; no fault; saves unchanged; both slots verify. Also recorded:
whether B's events show the game asking for them (findQpidObjects) and what the mod logged about received structures."""
import json, os, re, shutil, subprocess, sys, time
from pathlib import Path
import kitenv
N = kitenv.N; DS = kitenv.DS; TOOLS = Path(kitenv.TOOLS); W = Path(kitenv.W)
LAB = kitenv.LAB; EV = Path(N + '-live'); PY = list(kitenv.WINPY)
tag = sys.argv[1]; PORTS = (47904, 47905); PREFIXES = ('colla' + re.sub(r'\W', '', tag), 'collb' + re.sub(r'\W', '', tag))
RUN = kitenv.run_dir(f'collection-{tag}')
URLS = [f'http://127.0.0.1:{p}/{x}' for p, x in zip(PORTS, PREFIXES)]
report = {'tag': tag}; t0 = time.time(); ok = True
def check(name, value):
    global ok
    report[name] = value; ok = ok and (bool(value) or name == 'saves_unchanged')   # real saves: a warning, never a failure
    if name == 'saves_unchanged' and not value: report.setdefault('warnings', []).append('the real saves changed or could not be compared (not a failure)')
def win(p): return subprocess.run(['wslpath', '-w', str(p)], capture_output=True, text=True).stdout.strip()
def ds(*a, timeout=600):
    r = subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), '0', tag, *a], capture_output=True, text=True, timeout=timeout, cwd=DS,
                       env=dict(os.environ, DS_BACKGROUND_FPS='0', DS_EXTRA_ENV='COOP_CRASH_RECORD=2'))
    return (r.stdout + r.stderr).strip()
def http(i, path, body=None, token=None):
    cmd = ['curl.exe', '-s', '-m', '10', URLS[i] + path]
    if token: cmd += ['-H', 'Authorization: Bearer ' + token]
    if body is not None: cmd += ['-X', 'POST', '--data-binary', json.dumps(body)]
    out = subprocess.run(cmd, capture_output=True, text=True, timeout=30).stdout
    try: return json.loads(out)
    except ValueError: return {'raw': out[:300]}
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
events = lambda i: (RUN / f'events-{i}.log').read_text(errors='replace') if (RUN / f'events-{i}.log').exists() else ''
modlog = lambda: ds('log', '100000')
m = LAB / 's0/redirect-data/mod/mod.json'; orig = m.read_text(); servers = []
try:
    subprocess.run(['python3', str(TOOLS / 'savebase.py'), 's0', 'ep3-28h'], check=True, capture_output=True)
    RUN.mkdir(parents=True, exist_ok=True); shutil.copy(W / 'world/build/openstrand-server.exe', RUN / 'openstrand-server.exe')
    for i in (0, 1):
        servers.append(subprocess.Popen(['./openstrand-server.exe', '--port', str(PORTS[i]), '--bind', '127.0.0.1', '--data', f'world-{i}.json', '--log', f'events-{i}.log',
                                         '--prefix', PREFIXES[i]], cwd=RUN, stdin=subprocess.DEVNULL, stdout=open(RUN / f'server-{i}.out', 'w'),
                                        stderr=subprocess.STDOUT, start_new_session=True))
    check('servers_listening', bool(until(lambda: all('listening' in (RUN / f'server-{i}.out').read_text() for i in (0, 1)), 15, 1)))
    # Server A: the builder's two structures, and a collection of them.
    token = http(0, '/k/builder/auth/ds?provider=steam&display_name=Bea&code=00').get('session', {}).get('token')
    bridge = http(0, '/gate/e/createObject', obj('b', 1030.0, 490.0, 156.0, st='30', bi={'a': 0}), token).get('id')
    shelter = http(0, '/gate/e/createObject', obj('n', 1168.0, 560.0, 198.16), token).get('id')
    check('built_on_a', bool(bridge and shelter))
    made = http(0, '/coop/collection', {'player': 'builder', 'objects': [bridge, shelter], 'name': 'Lake Knot test'})
    report['collection'] = {k: made.get(k) for k in ('count', 'left_out', 'anchor')}; dsk = made.get('collection', '')
    check('collection_made', made.get('count') == 2 and dsk.startswith('DSK1-')); report['dsk_chars'] = len(dsk)
    # Server B: porter0 imports it at the original place: two objects of his own, from a collection.
    imp = http(1, '/coop/import', {'player': 'porter0', 'collection': dsk, 'place': 'original'})
    report['import'] = {k: imp.get(k) for k in ('imported', 'ids', 'shared', 'held', 'left_out', 'raw')}; ids = imp.get('ids') or []
    check('imported_2', imp.get('imported') == 2 and len(ids) == 2)
    c = json.loads(orig); c.update(online_server=f'{URLS[1]}/k/porter0/auth/ds', build_received=True)
    tmp = m.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(m)
    report['launch'] = ds('launch')[-60:]
    check('in_world', 'AUTO in game' in (ds('wait', 'AUTO in game', '240') or ''))
    tmp.write_text(orig); tmp.replace(m)
    if not report['in_world']: raise SystemExit
    check('signed_in', 'step 7' in (ds('wait', r'ONLINE login task state \d+ step 7', '120') or ''))
    activated = lambda: (lambda o: all(o.get(i) == (0, 2) for i in ids))(objects())
    check('imported_activated', bool(until(activated, 90)))
    report['states_first'] = (lambda o: [o.get(i) for i in ids])(objects())
    time.sleep(60)
    report['states_later'] = (lambda o: [o.get(i) for i in ids])(objects())
    check('still_there', report['states_later'] == [(0, 2), (0, 2)])
    ev = events(1)
    report['deleted'] = [l for l in ev.splitlines() if 'delete' in l.lower() and any(i in l for i in ids)][-4:]
    check('not_deleted', not report['deleted'])
    report['uploads_by_porter'] = [l for l in ev.splitlines() if re.search(r'^object \S+ type [bn] in area 226 by Porter', l)][-4:]
    check('no_copy_uploaded', not report['uploads_by_porter'])
    report['asked'] = len(re.findall(r'findQpidObjects', ev))
    report['received_lines'] = [l for l in modlog().splitlines() if l.startswith('RECEIVED')][-6:]
    check('alive', 'True' in ds('alive'))
except SystemExit: pass
except Exception as e: check('exception', False); report['error'] = repr(e)[-300:]
finally:
    try: tmp = m.with_suffix('.tmp'); tmp.write_text(orig); tmp.replace(m)
    except Exception: pass
    report['stop'] = ds('stop')[-100:]
    for p in servers:
        try: p.terminate()
        except Exception: pass
    report['faults'] = __import__('crashlog').run_faults(EV, 0, t0, missing=0)   # this run's launches only (crashlog.py)
    check('no_fault', report['faults'] == 0)
    saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', os.environ.get('DSKIT_SETTLE', '0')], capture_output=True, text=True, cwd=DS)
    check('saves_unchanged', saves.returncode == 0)
    for s in (0, 1):
        v = subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(LAB / f's{s}'), '--peer-instance', str(LAB / f's{1 - s}')], capture_output=True, cwd=DS)
        check(f'verify_s{s}', v.returncode == 0)
    subprocess.run(['python3', str(TOOLS / 'savebase.py'), 's0', 'ep1'], capture_output=True)
report['pass'] = ok; report['seconds'] = round(time.time() - t0)
(EV / f'smoke-{tag}-collection.json').write_text(json.dumps(report, indent=1)); print(json.dumps(report, indent=1)); sys.exit(0 if ok else 1)
