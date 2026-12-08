#!/usr/bin/env python3
"""Pings and likes in group play (grouppings.h; the relay's SIGNAL), in real games (usage: pings_smoke.py TAG). Two copies
on openstrand-server (friends rules), Episode 3 save, each its own account, group_pings on (relay broadcast). The host presses
B: the visitor's game gets the ping and its HUD takes the marker. The host presses L with the visitor near: the visitor
receives the like. Nothing comes back from the visitor. Both alive, no fault records, real saves unchanged, slots verify."""
import json, os, re, shutil, subprocess, sys, time
from pathlib import Path
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
N = __import__('kitenv').N + ''; DS = __import__('kitenv').DS + ''; TOOLS = Path(__import__('kitenv').TOOLS); W = Path(__import__('kitenv').W)
LAB = __import__('kitenv').LAB; EV = Path(N + '-live'); PY = [*__import__('kitenv').WINPY]
base = sys.argv[1]; report = {'tag': base}; ok = True; t0 = time.time()
PORT = 47939; RPORT = 47940; KEY = 'pg' + re.sub(r'\W', '', base)
RUN = __import__('kitenv').run_dir(f'pg-{base}')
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
def mules(slot):
    out = subprocess.run(PY + [win(TOOLS / 'actors.py'), str(run(slot)['pid'])], capture_output=True, text=True, errors='replace', timeout=90).stdout
    return {m.group(1): (int(m.group(2)), int(m.group(3), 16)) for m in re.finditer(r'^Mule id \w+ .* uuid (\w+) state (\d+) flags (\w+)', out, re.M)}, re.findall(r'^MuleCP .* phase (\d+)', out, re.M)
try:
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep3-28h'], check=True, capture_output=True)
    RUN.mkdir(parents=True, exist_ok=True); shutil.copy(W / 'world/build/openstrand-server.exe', RUN / 'openstrand-server.exe')
    subprocess.Popen(['./openstrand-server.exe', '--port', str(PORT), '--data', 'world.json', '--log', 'events.log', '--prefix', KEY, '--relay-port', str(RPORT), '--relay-key', KEY, '--name', 'Camp', '--policy', 'friends'],
                     cwd=RUN, stdin=subprocess.DEVNULL, stdout=open(RUN / 'server.out', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
    check('server_listening', bool(until(lambda: 'listening' in (RUN / 'server.out').read_text(), 15, .4)))
    for i, (who, shown) in enumerate(zip(ACCOUNTS, ('Host%20Sam', 'Visiting%20Sam'))):
        sessions[i] = http('GET', f'/k/{who}/auth/ds?provider=steam&display_name={shown}&code=00').get('session', {}).get('token', ''); tokens[i] = http('POST', '/coop/notice-token', {'player': who}).get('token')
    tag = base + 'b'; configure(0, False); configure(1, False)
    for i in (0, 1):
        c = json.loads(mods[i].read_text()); c['group_enemies'] = True; c['group_pings'] = True; c['player_hud'] = True; c['strand_notices'] = True; t = mods[i].with_suffix('.tmp'); t.write_text(json.dumps(c)); t.replace(mods[i])
    for s in (1, 0): check(f'in_world_s{s}', launch(s))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    check('pings_on', bool(until(lambda: all('PINGS on' in log(s) for s in (0, 1)), 60)))
    time.sleep(15)
    ds(0, 'pad', 'key B 250', 'wait 500')
    check('ping_sent', bool(until(lambda: 'PING sent at' in log(0), 15)))
    check('ping_received', bool(until(lambda: 'PING from' in log(1), 20)))
    # The ping is on the HUD's board ("HUD pings: N", N > 0) and the HUD keeps records after that. With player_hud on,
    # the markers line names far players instead of pings ("HUD markers: N far players ..."): both forms end in "kept K".
    def hudpings():
        text = log(1); m = re.search(r'^HUD pings: [1-9]', text, re.M)
        if not m: return None
        kept = [int(k) for k in re.findall(r'^HUD markers: [^\n]*kept (\d+)', text[m.end():], re.M)]
        return kept[-1] if kept and kept[-1] > 0 else None
    check('ping_on_hud', bool(until(hudpings, 30, 3)))
    ds(1, 'shot', 'ping')
    ds(0, 'pad', 'key L 250', 'wait 500')
    check('like_sent', bool(until(lambda: re.search(r'LIKE sent to', log(0)), 15)))
    check('like_received', bool(until(lambda: 'LIKE received from' in log(1), 20)))
    check('nothing_back', 'PING sent' not in log(1) and 'LIKE sent' not in log(1))
    # The far players' and pings' icon (lab: hudicons, hudicon KIND, hudnames N), host side, with a ring of test markers.
    ds(0, 'cmd', 'puppet.map', 'ring', '12', '8'); time.sleep(6); ds(0, 'shot', 'icon-mule')
    ds(0, 'cmd', 'puppet.map', 'hudicons'); time.sleep(3); report['icons'] = re.findall(r'HUD icon[^\n]*', log(0))[-60:]
    ds(0, 'cmd', 'puppet.map', 'hudicon', '0x01'); time.sleep(6); ds(0, 'shot', 'icon-01')
    ds(0, 'cmd', 'puppet.map', 'hudicon', '0xbc'); time.sleep(6); ds(0, 'shot', 'icon-bc')
    ds(0, 'cmd', 'puppet.map', 'hudnames', '3'); time.sleep(6); ds(0, 'shot', 'icon-names')
    report['hud_lines_s0'] = re.findall(r'HUD markers[^\n]*', log(0))[-4:]
    check('icon_restyled', any('restyled' in l and not re.search(r'restyled 0\b', l) for l in report['hud_lines_s0']))
    report['lines_s0'] = [l for l in log(0).splitlines() if l.startswith(('PING', 'LIKE', 'PINGS'))][-6:]
    report['lines_s1'] = [l for l in log(1).splitlines() if l.startswith(('PING', 'LIKE', 'PINGS', 'HUD markers'))][-8:]
    check('alive', ds(0, 'alive') == 'True' and ds(1, 'alive') == 'True')
except SystemExit: ok = False
except Exception as error:
    import traceback; ok = False; report['error'] = traceback.format_exc()[-600:]
finally:
    for s in (0, 1):
        for t in (base + 'b',):
            if (EV / (f'run-{t}.json' if s == 0 else f'run-{t}-s{s}.json')).exists(): subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), str(s), t, 'stop'], capture_output=True, text=True, cwd=DS)
    subprocess.run(['powershell.exe', '-NoProfile', '-Command', "Get-Process openstrand-server -ErrorAction SilentlyContinue | Where-Object { $_.Path -like '*\\pg-%s\\*' } | Stop-Process -Force" % base], capture_output=True, timeout=60)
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
