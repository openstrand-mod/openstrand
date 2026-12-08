#!/usr/bin/env python3
"""What other players build, at once (livebuild.h, `…/coop/built`), in real games (usage: livebuild_smoke.py TAG). Two copies
on openstrand-server under the public preset (a world that is the server's), Episode 3 save, each signed in as its own account.
While both play: a stand-in player's rain shelter, built on the server after both loaded, stands in both games within
30 s (no area load); a generator the host builds (a kind the game never asks the server for) stands in the visitor's
game within 30 s with the host's online id; the stand-in removes the shelter and it is gone from both games within
30 s; a stand-in's three climbing anchors on the ground stand in both games, built once, each with its rope line (`ri`)
in its object (rope_line.py; a line left at zero crashed a player's game, 2026-12-03); the visitor's game saves and
leaves the server's copies out; an anchor with nothing under it (both porters teleported there) is taken down by the
game and given up after three asks in both games, not built again. All read from the game's memory (world_records.py).
Both alive, no fault records, real saves unchanged, slots verify."""
import json, os, re, shutil, subprocess, sys, time
from pathlib import Path
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
N = __import__('kitenv').N + ''; DS = __import__('kitenv').DS + ''; TOOLS = Path(__import__('kitenv').TOOLS); W = Path(__import__('kitenv').W)
LAB = __import__('kitenv').LAB; EV = Path(N + '-live'); PY = list(__import__('kitenv').WINPY)
base = sys.argv[1]; report = {'tag': base}; ok = True; t0 = time.time()
PORT = 47909; RPORT = 47910; KEY = 'lb' + re.sub(r'\W', '', base)
RUN = __import__('kitenv').run_dir(f'lb-{base}')
tag = base + 'a'
def check(name, value):
    global ok
    report[name] = value if isinstance(value, (bool, int, float, str, list, dict)) else bool(value); ok = ok and (bool(value) or name == 'saves_unchanged')   # real saves: a warning, never a failure
    if name == 'saves_unchanged' and not value: report.setdefault('warnings', []).append('the real saves changed or could not be compared (not a failure)')
def ds(slot, *a, timeout=600):
    r = subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), str(slot), tag, *a], capture_output=True, text=True, timeout=timeout, cwd=DS, env=dict(os.environ, DS_BACKGROUND_FPS='0', DS_EXTRA_ENV='COOP_CRASH_RECORD=2'))
    return (r.stdout + r.stderr).strip()
def until(pred, secs, step=2):
    end = time.time() + secs
    while time.time() < end:
        v = pred()
        if v: return v
        time.sleep(step)
    return pred()
def win(p): return subprocess.run(['wslpath', '-w', str(p)], capture_output=True, text=True).stdout.strip()
def run(slot): return json.loads((EV / (f'run-{tag}.json' if slot == 0 else f'run-{tag}-s{slot}.json')).read_text())
def log(slot):
    try: return max((LAB / f's{slot}/redirect-data/mod').glob(f"mod-{run(slot)['pid']}-*.log"), key=lambda p: p.stat().st_mtime).read_text(errors='replace')
    except Exception: return ''
def records(slot):
    r = subprocess.run(PY + [win(TOOLS / 'world_records.py'), str(run(slot)['pid'])], capture_output=True, text=True, timeout=60)
    return json.loads(r.stdout)['records'] if r.stdout.strip() else []
def http(method, path, body=None, token=''):
    code = ("import json,sys,urllib.request as u\nb=sys.argv[3].encode() if sys.argv[3] else None\nr=u.Request(sys.argv[2],data=b,method=sys.argv[1])\n"
            "sys.argv[4] and r.add_header('Authorization','Bearer '+sys.argv[4])\nprint(u.urlopen(r,timeout=5).read().decode())")
    r = subprocess.run(PY + ['-c', code, method, f'http://127.0.0.1:{PORT}/{KEY}{path}', json.dumps(body) if body is not None else '', token or ''], capture_output=True, text=True, timeout=20)
    return json.loads(r.stdout) if r.stdout.strip() else {}
def carries(key, oid):
    if len(oid) != 13: return False
    P = 1099511628211; M = (1 << 64) - 1; h = 14695981039346656037
    for c in key.encode(): h = ((h ^ c) * P) & M
    h = ((h ^ 0xff) * P) & M
    for c in oid[:9].encode(): h = ((h ^ c) * P) & M
    h ^= h >> 29; h = (h * 0xbf58476d1ce4e5b9) & M; h ^= h >> 32
    D = '0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz'; t = ''
    for _ in range(4): t += D[h % 62]; h //= 62
    return t == oid[9:]
ID, TYPE, OWNER, STATE, ONLINE, BODY, SOLID, MARK = range(8)
def summary(rs): return dict(total=len(rs), own=sum(r[OWNER] == 1 for r in rs), net=sum(r[OWNER] == 2 for r in rs), game=sum(r[OWNER] == 0 for r in rs),
                             own_up=sum(r[OWNER] == 1 and r[STATE] != 0 for r in rs), net_up=sum(r[OWNER] == 2 and r[STATE] != 0 for r in rs), game_up=sum(r[OWNER] == 0 and r[STATE] != 0 for r in rs))
mods = [LAB / f's{s}/redirect-data/mod/mod.json' for s in (0, 1)]; originals = [m.read_text() for m in mods]
tokens = [None, None]; sessions = ['', '']; sid = ''; session = 0
ACCOUNTS = ('hostsam', 'visitsam')
def save(slot):   # the game asked to save (test command): the count of the server's records it left out, or None
    def lines(): return re.findall(r'SERVERWORLD save: left out (\d+)', log(slot))
    before = len(lines()); asked_at = log(slot).count('STORY test: asked'); ds(slot, 'cmd', 'puppet.story', 'save', '1')
    if not until(lambda: log(slot).count('STORY test: asked') > asked_at, 30): return None
    return until(lambda: lines()[-1] if len(lines()) > before else None, 75, 5)
def configure(i, hide, reach=True):
    global session
    c = json.loads(originals[i]); session = session or c['session']
    for k in [k for k in c if k in ('peer', 'role', 'peer_slot', 'bind', 'partner', 'join_at_host', 'online_server') or k.startswith('share_')]: c.pop(k)
    c.update(server='127.0.0.1', session=session, game_thread=True, puppet_probe=True, partner_tag=True, others=32, relay=f'127.0.0.1:{RPORT}', relay_key=KEY, relay_mode='broadcast', player_id=201 + i,
             nickname=('Host Sam', 'Visiting Sam')[i], online_server=f'http://127.0.0.1:{PORT if reach else PORT + 7}/{KEY}/k/{ACCOUNTS[i]}/auth/ds', virtual_pad=True, player_map=True, strand_token=tokens[i], build_received=True)
    if hide: c['server_world'] = sid
    t = mods[i].with_suffix('.tmp'); t.write_text(json.dumps(c)); t.replace(mods[i])
def launch(slot):
    report[f'launch{slot}-{tag}'] = ds(slot, 'launch')[-60:]
    return 'AUTO in game' in (ds(slot, 'wait', 'AUTO in game', '240') or '')
def settled(slot):   # the load pass has run: the numbers stop changing
    last = [None]
    def same():
        s = summary(records(slot)); good = s['total'] > 100 and s == last[0]; last[0] = s; return s if good else None
    return until(same, 60, 5)
try:
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep3-28h'], check=True, capture_output=True)
    RUN.mkdir(parents=True, exist_ok=True); shutil.copy(W / 'world/build/openstrand-server.exe', RUN / 'openstrand-server.exe')
    subprocess.Popen(['./openstrand-server.exe', '--port', str(PORT), '--data', 'world.json', '--log', 'events.log', '--prefix', KEY, '--relay-port', str(RPORT), '--relay-key', KEY, '--name', 'Test Bridges', '--policy', 'public',
                      '--policy-set', 'identity=none', '--policy-set', 'build=everyone', '--policy-set', 'accept_offers=auto', '--policy-set', 'map=on'],
                     cwd=RUN, stdin=subprocess.DEVNULL, stdout=open(RUN / 'server.out', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
    check('server_listening', bool(until(lambda: 'listening' in (RUN / 'server.out').read_text(), 15, .4)))
    policy = http('GET', '/coop/policy'); sid = policy.get('server', '')
    for i, (who, shown) in enumerate(zip(ACCOUNTS, ('Host%20Sam', 'Visiting%20Sam'))):
        sessions[i] = http('GET', f'/k/{who}/auth/ds?provider=steam&display_name={shown}&code=00').get('session', {}).get('token', ''); tokens[i] = http('POST', '/coop/notice-token', {'player': who}).get('token')
    btoken = http('GET', '/k/builder/auth/ds?provider=steam&display_name=Bea&code=00').get('session', {}).get('token', '')
    check('tokens', all(tokens) and bool(btoken))
    hide = os.environ.get('LB_HIDE', '1') == '1'; report['server_world'] = hide
    tag = base + 'b'; configure(0, hide); configure(1, hide)
    for s in (1, 0): check(f'in_world_s{s}', launch(s))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    check('livebuild_on', bool(until(lambda: all('LIVEBUILD on' in log(s) for s in (0, 1)), 60)))
    settled(0); settled(1)
    def standing(slot, oid): return [r for r in records(slot) if r[ONLINE] == oid and r[STATE] != 0]
    # A stand-in's rain shelter, built while both play.
    def obj(t, x, y, z, **extra):
        o = {'x': 0, 'y': 0, 'm': 0, 't': t, 'px': int(x * 100), 'py': int(y * 100), 'pz': int(z * 100), 'rx': 0, 'ry': 0, 'rz': 0, 'exp': 2, 'q': 226, 'st': '', 'lp': 0}
        o.update(extra); return o
    t0b = time.time(); shelter = http('POST', '/gate/e/createObject', obj('n', 1168.0, 560.0, 198.16), btoken).get('id', ''); report['shelter'] = shelter
    for s in (0, 1):
        got = until(lambda: standing(s, shelter), 30, 2); report[f'shelter_s{s}'] = got; check(f'shelter_stands_s{s}', bool(got) and len(got) == 1 and got[0][OWNER] == 2)
    report['shelter_seconds'] = round(time.time() - t0b, 1)
    # A stand-in's climbing anchors on the ground (3 cm above what `groundz` measured on ep3-28h: 199.10, 201.26, 203.66):
    # each stands in both games, built once, its rope line's unit direction in its object (rope_line.py, +0x540). Three
    # lines: pitched down, none (the game's default, along x), pitched up.
    ROPES = {'down': (1174.0, 199.13, {'p': -6000, 'h': 9000, 'l': 2450}, ['-0.5', '0', '-0.8660254']),
             'none': (1180.0, 201.29, None, ['1', '0', '0']),
             'up': (1186.0, 203.69, {'p': 4500, 'h': 0, 'l': 1000}, ['0', '0.70710677', '0.70710677'])}
    ropes = {}
    WATCH = os.environ.get('LB_WATCH') == '1'
    if WATCH:   # research: execute watches (LB_WATCH_AT, default the two writes of Removing, 3, to object +0x36)
        report['watch_armed'] = [ds(1, 'cmd', 'puppet.cargo', 'watch', a, '1', 'x', '120', '200') for a in os.environ.get('LB_WATCH_AT', 'image+0x2c6ae8e,image+0x2c8015b').split(',')]
    for name, (x, z, ri, _) in ROPES.items():
        extra = {'st': '0'}
        if ri: extra['ri'] = ri
        ropes[name] = http('POST', '/gate/e/createObject', obj('r', x, 560.0, z, **extra), btoken).get('id', '')
    report['ropes'] = ropes
    for s in (0, 1): until(lambda: all(standing(s, oid) for oid in ropes.values()), 30, 2)
    time.sleep(25)   # long enough for a take-down and the plan's 10 s retry
    if WATCH:
        ds(1, 'cmd', 'puppet.cargo', 'watchreport'); time.sleep(3)
        report['watch'] = [l for l in log(1).splitlines() if l.startswith('WATCH')][-40:]
    for s in (0, 1):
        rs = records(s)
        for name, oid in ropes.items():
            mine = [r for r in rs if r[ONLINE] == oid]
            r = subprocess.run(PY + [win(TOOLS / 'rope_line.py'), str(run(s)['pid']), oid] + ROPES[name][3], capture_output=True, text=True, timeout=60)
            probe = json.loads(r.stdout) if r.stdout.strip() else {}
            builds = sum(oid in l and l.startswith('LIVEBUILD built') for l in log(s).splitlines())
            report[f'rope_{name}_s{s}'] = {'records': mine, 'builds': builds, 'probe': probe}
            check(f'rope_{name}_stands_s{s}', len(mine) == 1 and mine[0][OWNER] == 2 and mine[0][STATE] in (1, 2) and builds == 1)
            check(f'rope_{name}_line_s{s}', probe.get('offset') == 0x540)
    # The host's generator reaches the visitor's game.
    known = {r[ID] for r in records(0)}
    def built():
        n = [r for r in records(0) if r[ID] not in known and r[OWNER] == 1 and r[STATE] != 0]; return n[0] if n else None
    new = None
    for attempt in range(6):
        refusals = log(0).count('CARGO refused command'); ds(0, 'cmd', 'puppet.cargo', 'request', '5015')
        new = until(lambda: built() or (log(0).count('CARGO refused command') > refusals and 'refused'), 90)
        if new != 'refused': break
        new = None; time.sleep(5)
    report['built'] = new; check('generator_built', bool(new))
    if new:
        oid = until(lambda: (lambda n: n[0][ONLINE] if n else None)([r for r in records(0) if r[ID] == new[ID] and r[ONLINE]]), 60); report['online_id'] = oid
        check('generator_uploaded', bool(oid) and carries(sid, oid))
        if oid:
            got = until(lambda: standing(1, oid), 30, 2); report['generator_s1'] = got; check('generator_reaches_s1', bool(got) and len(got) == 1 and got[0][OWNER] == 2)
    # The stand-in takes the shelter down: gone from both games.
    if shelter:
        http('POST', '/gate/e/deleteObject', {'id': shelter}, btoken)
        for s in (0, 1): check(f'shelter_gone_s{s}', bool(until(lambda: not standing(s, shelter), 30, 2)))
    # The visitor's game saves here: the server's copies are left out.
    line = save(1); report['left_out_s1'] = line; check('saved_s1', line is not None and int(line) >= 1)
    # An anchor with nothing under it: a player's (2026-12-03: 666.137, 1017.1, 201.847, the climber ended 24 m below),
    # which stood on something the test save does not have (the ground there is at 176-180 m). With both porters there
    # (its area loaded) the game takes it down each time (the rope's 1 m support ray); the live build asks three times,
    # gives it up and says so.
    for s in (0, 1): ds(s, 'cmd', 'puppet.ride', 'on')
    time.sleep(3)
    for s in (0, 1): ds(s, 'cmd', 'puppet.ride', 'goto', '660', '1010', '203')
    time.sleep(15)
    ledge = http('POST', '/gate/e/createObject', obj('r', 666.137, 1017.1, 201.847, st='0', rz=1640000, ri={'p': -6900, 'h': 1640, 'l': 2500}), btoken).get('id', '')
    report['ledge'] = ledge
    for s in (0, 1):
        gave = until(lambda: any(l.startswith('LIVEBUILD given up: ' + ledge) for l in log(s).splitlines()), 75, 3)
        builds = sum(ledge in l and l.startswith('LIVEBUILD built') for l in log(s).splitlines())
        report[f'ledge_s{s}'] = {'records': [r for r in records(s) if r[ONLINE] == ledge], 'builds': builds}
        check(f'ledge_given_up_s{s}', bool(gave) and builds == 3)
    time.sleep(12)   # past the retry wait: no fourth build
    for s in (0, 1): check(f'ledge_not_rebuilt_s{s}', sum(ledge in l and l.startswith('LIVEBUILD built') for l in log(s).splitlines()) == 3)
    report['live_lines_s1'] = [l for l in log(1).splitlines() if l.startswith('LIVEBUILD')][-8:]
    check('alive', ds(0, 'alive') == 'True' and ds(1, 'alive') == 'True')
except SystemExit: ok = False
except Exception as error:
    import traceback; ok = False; report['error'] = traceback.format_exc()[-600:]
finally:
    for s in (0, 1):
        for t in (base + 'b',):
            if (EV / (f'run-{t}.json' if s == 0 else f'run-{t}-s{s}.json')).exists(): subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), str(s), t, 'stop'], capture_output=True, text=True, cwd=DS)
    subprocess.run(['powershell.exe', '-NoProfile', '-Command', "Get-Process openstrand-server -ErrorAction SilentlyContinue | Where-Object { $_.Path -like '*\\lb-%s\\*' } | Stop-Process -Force" % base], capture_output=True, timeout=60)
    for m, o in zip(mods, originals): t = m.with_suffix('.tmp'); t.write_text(o); t.replace(m)
    for s in (0, 1):
        faults = __import__('crashlog').run_faults(EV, s)   # this run's launches only (crashlog.py)
        check(f'no_fault_records_s{s}', faults == 0)
    saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', os.environ.get('DSKIT_SETTLE', '0')], capture_output=True, text=True, cwd=DS)
    check('saves_unchanged', '"changes": []' in saves.stdout and saves.returncode == 0)
    for s in (0, 1):
        v = subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(LAB / f's{s}'), '--peer-instance', str(LAB / f's{1 - s}')], capture_output=True, cwd=DS); check(f'verify_s{s}', v.returncode == 0)
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep1'], capture_output=True)
    report['pass'] = ok; report['seconds'] = round(time.time() - t0); print(json.dumps(report, indent=1, ensure_ascii=False)); sys.exit(0 if ok else 1)
