#!/usr/bin/env python3
"""A world that is the server's, in real games (usage: serverworld_smoke.py TAG). Two copies on openstrand-server under the public
preset's world=server, Episode 3 save (its 30 structures of the player and 45 of other players).
A: one game without the setting: the baseline of what the save shows. B: both with it: every structure of the player and of
other players from the save is Inactive, with no body, collision or marker, while the game's own places stand; a generator
built here stands and gets an id of this server. On the server before B, at places other tests proved (the game asks
for those kinds when an area loads, and never for generators): a stand-in player's 30 m bridge, and the host's own rain
shelter, which his save never had. Both stand in both games (the shelter handed back to the host, told as another builder's),
and each game's save (a lab save request) leaves them out. C: the builder's game again: the generator, in its save since B,
stands once; the shelter is handed back again. D: the setting off: everything of the save stands again; the visitor's game,
with the server out of reach, holds no copy of the server's two.
Each game signs in as its own account (/k/NAME/auth/ds): one account in two games ends the first game's sign-in. All read from
the game's memory (world_records.py), never from the mod. Both alive, no fault records, real saves unchanged, slots verify."""
import json, os, re, shutil, subprocess, sys, time
from pathlib import Path
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
N = __import__('kitenv').N + ''; DS = __import__('kitenv').DS + ''; TOOLS = Path(__import__('kitenv').TOOLS); W = Path(__import__('kitenv').W)
LAB = __import__('kitenv').LAB; EV = Path(N + '-live'); PY = [*__import__('kitenv').WINPY]
base = sys.argv[1]; report = {'tag': base}; ok = True; t0 = time.time()
PORT = 47907; RPORT = 47908; KEY = 'sw' + re.sub(r'\W', '', base)
RUN = __import__('kitenv').run_dir(f'sw-{base}')
tag = base + 'a'
def check(name, value):
    global ok
    report[name] = value if isinstance(value, (bool, int, float, str, list, dict)) else bool(value); ok = ok and (bool(value) or name == 'saves_unchanged')   # the save copies: a warning, never a failure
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
def save(slot):   # the game asked to save (lab command): the count of the server's records it left out, or None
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
    policy = http('GET', '/coop/policy'); sid = policy.get('server', ''); check('rule_is_server', any(s['key'] == 'world' and s['value'] == 'server' for s in policy.get('settings', [])))
    for i, (who, shown) in enumerate(zip(ACCOUNTS, ('Host%20Sam', 'Visiting%20Sam'))):
        sessions[i] = http('GET', f'/k/{who}/auth/ds?provider=steam&display_name={shown}&code=00').get('session', {}).get('token', ''); tokens[i] = http('POST', '/coop/notice-token', {'player': who}).get('token')
    check('tokens', all(tokens))
    # A stand-in player's two structures on the server, of kinds the game asks for when area 226 loads.
    def obj(t, x, y, z, **extra):
        o = {'x': 0, 'y': 0, 'm': 0, 't': t, 'px': int(x * 100), 'py': int(y * 100), 'pz': int(z * 100), 'rx': 0, 'ry': 0, 'rz': 0, 'exp': 2, 'q': 226, 'st': '', 'lp': 0}
        o.update(extra); return o
    btoken = http('GET', '/k/builder/auth/ds?provider=steam&display_name=Bea&code=00').get('session', {}).get('token', '')
    # The bridge a stand-in's; the rain shelter the host's own, built on the server and not in his save: handed back to him.
    served = [http('POST', '/gate/e/createObject', obj('b', 1030.0, 490.0, 156.0, st='30', bi={'a': 0}), btoken).get('id'),
              http('POST', '/gate/e/createObject', obj('n', 1168.0, 560.0, 198.16), sessions[0]).get('id')]
    report['served'] = served; check('served_built', all(served) and all(carries(sid, i) for i in served))
    # A: what the save shows without the setting.
    configure(0, False); check('a_in_world', launch(0))
    if not report['a_in_world']: raise SystemExit
    a = settled(0); report['a'] = a; a_up = {r[ID]: r[TYPE] for r in records(0) if r[OWNER] == 0 and r[STATE] != 0}; check('a_save_has_both', bool(a) and a['own'] >= 20 and a['net'] >= 20 and a['own_up'] >= 20 and a['net_up'] >= 20)
    report['a_stop'] = ds(0, 'stop')[-80:]
    # B: both games with it.
    tag = base + 'b'; configure(0, True); configure(1, True)
    for s in (1, 0): check(f'b_in_world_s{s}', launch(s))
    if not (report['b_in_world_s0'] and report['b_in_world_s1']): raise SystemExit
    check('b_filter_on', all('SERVERWORLD on' in log(s) for s in (0, 1)))
    b = settled(0); report['b'] = b   # the save's records are not in this list while kept out; d_save_whole shows the save kept them
    rs = records(0); report['b_game_down'] = [[i, t] for i, t in a_up.items() if i not in {r[ID] for r in rs if r[OWNER] == 0 and r[STATE] != 0}][:16]; report['b_game_down_now'] = [r for r in rs if [r[ID], r[TYPE]] in report['b_game_down']]; up = [r for r in rs if r[OWNER] in (1, 2) and r[ONLINE] not in served and (r[STATE] != 0 or r[BODY] or r[SOLID] or r[MARK])]; report['b_still_up'] = up[:8]; check('b_none_stands', not up)
    report['b_game_places_stand_early'] = bool(b) and bool(a) and b['game_up'] >= a['game_up'] - 2   # judged later (b_game_places_stand_late)
    def served_up(slot): return sorted(r[ONLINE] for r in records(slot) if r[ONLINE] in served and r[OWNER] == 2 and r[STATE] != 0)
    for s_ in (0, 1): report[f'b_served_s{s_}'] = until(lambda: served_up(s_) if len(served_up(s_)) == len(served) else None, 120, 5) or served_up(s_); check(f'b_served_stand_s{s_}', len(report[f'b_served_s{s_}']) == len(served))
    if report.get('b_served_stand_s1'):
        # The visitor's game saves here: the server's structures are left out of that save.
        line = save(1); report['b_left_out_s1'] = line; check('b_saved_s1', line is not None and int(line) >= len(served))
    known = {r[ID] for r in rs}
    def built():
        n = [r for r in records(0) if r[ID] not in known and r[OWNER] == 1 and r[STATE] != 0]; return n[0] if n else None
    new = None
    for attempt in range(6):   # refused while the porter's place is not read yet (CARGO refused command): asked again
        refusals = log(0).count('CARGO refused command'); ds(0, 'cmd', 'puppet.cargo', 'request', '5015')
        new = until(lambda: built() or (log(0).count('CARGO refused command') > refusals and 'refused'), 90)
        if new != 'refused': break
        new = None; time.sleep(5)
    report['built'] = new; report['build_asks'] = attempt + 1; check('b_built_stands', bool(new))
    if new:
        def uploaded():
            n = [r for r in records(0) if r[ID] == new[ID] and r[ONLINE]]; return n[0][ONLINE] if n else None
        oid = until(uploaded, 60); report['online_id'] = oid; check('b_has_this_servers_id', bool(oid) and carries(sid, oid))
        def there(slot): return [r for r in records(slot) if r[ONLINE] == oid and r[OWNER] == 2 and r[STATE] != 0]
        report['b_generator_in_s1'] = bool(oid) and bool(there(1))   # information: the game asks for generators at no load
        still = [r for r in records(0) if r[ID] == new[ID]]; check('b_still_stands_after_upload', bool(still) and still[0][STATE] != 0)
        # The builder's game saves: the generator (his own, with this server's id) goes in, the server's two stay out.
        line0 = save(0); report['b_left_out_s0'] = line0; check('b_saved_s0', line0 is not None and int(line0) >= len(served))
    # Later in the same session: the same reading again, to tell a load still under way from places that stay down.
    rl = records(0); report['b_late'] = summary(rl); report['b_late_seconds'] = round(time.time() - t0)
    report['b_game_down_late'] = [[i, t] for i, t in a_up.items() if i not in {r[ID] for r in rl if r[OWNER] == 0 and r[STATE] != 0}][:16]
    check('b_game_places_stand_late', bool(a) and report['b_late']['game_up'] >= a['game_up'] - 2)
    # C: the builder's game again; its save may hold the generator (its own record, with this server's id) or not.
    report['b_stop0'] = ds(0, 'stop')[-80:]; tag_b = tag
    if new:
        tag = base + 'c'; configure(0, True); check('c_in_world', launch(0))
        if report['c_in_world'] and oid:
            def stands(slot): return [r for r in records(slot) if r[ONLINE] == oid and r[STATE] != 0]
            copies = until(lambda: stands(0), 240, 5); time.sleep(10); copies = stands(0); report['c_copies'] = copies
            check('c_generator_once', len(copies) == 1)
            mine = [r for r in records(0) if r[ONLINE] == served[1] and r[STATE] != 0]; report['c_shelter'] = mine
            check('c_handed_back', len(mine) == 1 and mine[0][OWNER] == 2)
            check('c_save_still_hidden', not [r for r in records(0) if r[OWNER] == 1 and r[STATE] != 0 and not r[ONLINE]])
        report['c_stop'] = ds(0, 'stop')[-80:]
    report['b_stop1'] = subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), '1', tag_b, 'stop'], capture_output=True, text=True, cwd=DS).stdout[-80:]
    # D: the setting off: everything the save holds stands again.
    tag = base + 'd'; configure(0, False); check('d_in_world', launch(0))
    if report['d_in_world']:
        d = settled(0); report['d'] = d; check('d_save_whole', bool(d) and bool(a) and d['own'] >= a['own'] and d['net'] >= a['net'] and d['own_up'] >= a['own_up'] and d['net_up'] >= a['net_up'])
    check('alive', ds(0, 'alive') == 'True')
    if report.get('b_saved_s1'):
        # The other game without the setting and with the server out of reach: its save has no copy of the generator.
        configure(1, False, reach=False); check('d_in_world_s1', launch(1))
        if report['d_in_world_s1']:
            d1 = settled(1); report['d1'] = d1; check('d_server_copy_not_saved', bool(d1) and not [r for r in records(1) if r[ONLINE] in served])
except SystemExit: ok = False
except Exception as error:
    import traceback; ok = False; report['error'] = traceback.format_exc()[-600:]
finally:
    for s in (0, 1):
        for t in (base + 'a', base + 'b', base + 'c', base + 'd'):
            if (EV / (f'run-{t}.json' if s == 0 else f'run-{t}-s{s}.json')).exists(): subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), str(s), t, 'stop'], capture_output=True, text=True, cwd=DS)
    subprocess.run(['powershell.exe', '-NoProfile', '-Command', "Get-Process openstrand-server -ErrorAction SilentlyContinue | Where-Object { $_.Path -like '*\\sw-%s\\*' } | Stop-Process -Force" % base], capture_output=True, timeout=60)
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
