#!/usr/bin/env python3
"""Cheaper bodies (usage: bodyperf_probe.py TAG [link]): one copy in group play on openstrand-server (friends rules, no near
cap), Episode 3 save, 32 stand-in players (coop-swarm, broadcast) within 12 m drawn as full bodies. The mod's test switches
(puppet.cargo perfrate / perfshadow / perfhide) are set one at a time and the game's frames in the last minute are read
after each: the bodies' update rate at 15 Hz and 10 Hz, shadows off, both, all 32 hidden (what kept bodies cost), and
full again. `nolink` as the second argument launches with body_update_link=false (the bodies not joined to this porter's
update group), to compare. A measurement: `ok` only says the game lived through it."""
import json, os, re, shutil, subprocess, sys, time
from pathlib import Path
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
N = __import__('kitenv').N + ''; DS = __import__('kitenv').DS + ''; TOOLS = Path(__import__('kitenv').TOOLS); W = Path(__import__('kitenv').W)
LAB = __import__('kitenv').LAB; EV = Path(N + '-live'); PY = list(__import__('kitenv').WINPY)
base = sys.argv[1]; report = {'tag': base}; ok = True; t0 = time.time()
PORT = 47931; RPORT = 47932; KEY = 'bp' + re.sub(r'\W', '', base)
RUN = __import__('kitenv').run_dir(f'bp-{base}')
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
SWARM = W / 'mod/build/coop-swarm.exe'
def server_log(): return (RUN / 'events.log').read_text(errors='replace') if (RUN / 'events.log').exists() else ''
def batch(path, bodies, token, header='Authorization', prefix='Bearer '):
    code = ("import json,sys,urllib.request as u\nurl,tok,hdr,pre=sys.argv[1:5]\nok=0\nfor line in sys.stdin:\n r=u.Request(url,data=line.strip().encode(),method='POST')\n r.add_header(hdr,pre+tok)\n"
            " try:\n  u.urlopen(r,timeout=5);ok+=1\n except Exception as e: pass\nprint(ok)")
    r = subprocess.run(PY + ['-c', code, f'http://127.0.0.1:{PORT}/{KEY}{path}', token, header, prefix], input='\n'.join(json.dumps(b) for b in bodies) + '\n', capture_output=True, text=True, timeout=900)
    return int(r.stdout.strip() or 0)
def frames(slot):   # frames per second, one per FRAMES line (the mod logs every 15 s; older builds every minute)
    out = []
    for n, span in re.findall(r'FRAMES (\d+) game frames in the last (minute|15 s)', log(slot)): out.append(int(n) / (60 if span == 'minute' else 15))
    return out
def stages(slot): return re.findall(r'TICK slow stages over 60 s: (.*)', log(slot))
def position0():
    p = max((LAB / 's0/redirect-data/mod').glob(f"presence-{run(0)['pid']}-*.jsonl"), key=lambda q: q.stat().st_mtime)
    for line in reversed(p.read_text(errors='replace').splitlines()[-200:]):
        try:
            d = json.loads(line)
            l = d.get('local', {})
            if l.get('available'): return [l['x'], l['z'], l['y']]   # game axes: x, y, z up (the log's y is up)
        except Exception: pass
def measure(name, extra=None):
    n = len(frames(0)); until(lambda: len(frames(0)) >= n + 3, 240, 2)   # the first window may straddle the step: the next two
    f = frames(0)[n + 1:n + 3] or frames(0)[-1:]; s = stages(0); rs = records(0)
    row = dict(step=name, fps=round(sum(f) / len(f), 1) if f else None, windows=[round(x, 1) for x in f], slow=(s[-1][:220] if s else ''),
               structures_standing=sum(1 for r in rs if r[STATE] != 0), alive=ds(0, 'alive') == 'True')
    if extra: row.update(extra)
    report.setdefault('steps', []).append(row); print(json.dumps(row), flush=True); return row
try:
    subprocess.run(['python3', str(TOOLS / 'savebase.py'), 's0', 'ep3-28h'], check=True, capture_output=True)
    RUN.mkdir(parents=True, exist_ok=True); shutil.copy(W / 'world/build/openstrand-server.exe', RUN / 'openstrand-server.exe')
    subprocess.Popen(['./openstrand-server.exe', '--port', str(PORT), '--data', 'world.json', '--log', 'events.log', '--prefix', KEY, '--relay-port', str(RPORT), '--relay-key', KEY, '--name', 'Load', '--policy', 'friends', '--policy-set', 'near_cap=0'],
                     cwd=RUN, stdin=subprocess.DEVNULL, stdout=open(RUN / 'server.out', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
    check('server_listening', bool(until(lambda: 'listening' in (RUN / 'server.out').read_text(), 15, .4)))
    sessions[0] = http('GET', '/k/hostsam/auth/ds?provider=steam&display_name=Host%20Sam&code=00').get('session', {}).get('token', ''); tokens[0] = http('POST', '/coop/notice-token', {'player': 'hostsam'}).get('token')
    btok = http('GET', '/k/builder/auth/ds?provider=steam&display_name=Bea&code=00').get('session', {}).get('token', ''); bnote = http('POST', '/coop/notice-token', {'player': 'builder'}).get('token', '')
    report['tokens'] = all(tokens)   # recorded only: the builder's tokens are the load test's
    tag = base + 'b'; configure(0, False)
    c = json.loads(mods[0].read_text()); c['others'] = 32; c['group_cargo'] = True; c['player_hud'] = True; link = False if 'nolink' in sys.argv[2:] else True if 'linked' in sys.argv[2:] else None; report['link'] = 'default' if link is None else link
    if link is not None: c['body_update_link'] = link
    c['strand_notices'] = True; t = mods[0].with_suffix('.tmp'); t.write_text(json.dumps(c)); t.replace(mods[0])
    check('in_world', launch(0))
    if not report['in_world']: raise SystemExit
    settled(0); time.sleep(20)
    here = position0(); report['porter'] = here
    if not here: raise SystemExit
    x, y, z = here[0], here[1], here[2]
    measure('baseline')
    stop = RUN / 'swarm.stop'
    area = (re.findall(r'MAP area (\d+)', log(0)) or ['0'])[-1]
    sw = subprocess.Popen([str(SWARM), '--relay', f'127.0.0.1:{RPORT}', '--count', '32', '--centre', str(x), str(z), str(y), '--radius', '12', '--mode', 'broadcast', '--key', KEY, '--area', area,
                           '--first-id', '5001', '--seconds', '1500', '--stop', win(stop)], stdout=open(RUN / 'swarm.out', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
    until(lambda: re.findall(r'OTHERS near \d+ connected \d+ bodies made 32 shown 32', log(0)), 120, 3); time.sleep(10)
    def others(): l = [l for l in log(0).splitlines() if l.startswith('OTHERS near')]; return l[-1][:120] if l else ''
    def perf(): l = re.findall(r'PERF bodies[^\n]*', log(0)); return l[-1] if l else ''
    measure('32 full', {'others_line': others()})
    for name, cmds in [('shadows off', [('perfshadow', '0')]), ('cloth off', [('perfshadow', '9'), ('perfpbd', '0')]), ('shadows and cloth off', [('perfshadow', '0')]),
                       ('all hidden', [('perfshadow', '9'), ('perfpbd', '999'), ('perfhide', '5')]), ('32 full again', [('perfhide', '0')])]:
        for verb, arg in cmds: ds(0, 'cmd', 'puppet.cargo', verb, arg); time.sleep(2)
        time.sleep(12); measure(name, {'perf': perf(), 'others_line': others()})
    if 'trace' in sys.argv[2:]:
        # Who writes into other entities' queues from the bodies' updates: a few minutes standing, walking, and at rest.
        ds(0, 'cmd', 'puppet.cargo', 'reptrace', '1'); time.sleep(20)
        for _ in range(2):   # the terminal the porter starts beside: open it, wait in its menus, back out
            ds(0, 'keys', 'tap:7C', 'wait:300', 'tap:F:200', 'wait:9000', 'tap:1B:150', 'wait:1500', 'tap:1B:150', 'wait:1500', 'tap:1B:150', 'wait:3000')
        ds(0, 'shot', 'trace-terminal'); time.sleep(10)
        ds(0, 'keys', 'tap:7C', 'wait:300', 'hold:W:3000', 'wait:500', 'hold:A:1500', 'wait:500', 'hold:S:2000', 'wait:2000')
        time.sleep(60); ds(0, 'keys', 'tap:7C', 'wait:300', 'hold:D:2000', 'wait:500', 'hold:W:2000', 'wait:2000'); time.sleep(60)
        report['trace'] = re.findall(r'REPTRACE[^\n]*', log(0))[-40:]
        check('trace_on', any('REPTRACE on' in l for l in report['trace']) or 'REPTRACE on' in log(0))
    # Far players as HUD markers: a ring of test icons on the map 40 m around the porter (not drawn as bodies), each
    # kind photographed.
    ds(0, 'cmd', 'puppet.map', 'ring', '12', '8'); time.sleep(4)   # near first: each kind has a distance beyond which the HUD drops it
    ds(0, 'keys', 'tap:7C', 'wait:300', 'tap:C:150', 'wait:5000', 'hold:W:1500', 'wait:1500')   # awake and walking: the HUD shows markers
    def hud(): l = re.findall(r'HUD markers[^\n]*', log(0)); return l[-3:]
    report['hud_lines'] = hud(); ds(0, 'shot', 'hud-98')
    ds(0, 'cmd', 'puppet.map', 'hudkind', '0xbc'); ds(0, 'keys', 'tap:7C', 'wait:300', 'hold:W:1000', 'wait:2500'); ds(0, 'shot', 'hud-bc')
    time.sleep(8); report['hud_lines'] = hud()
    ds(0, 'cmd', 'puppet.map', 'ring', '40', '8'); time.sleep(14); ds(0, 'shot', 'hud-bc-40m'); report['hud_lines_40m'] = hud()
    check('hud_markers_added', any(re.search(r'HUD markers: [1-9]\d* far players.*records added [1-9]', l) for l in report['hud_lines']))
    stop.write_text('x')
    try: sw.wait(timeout=30)
    except Exception: sw.kill()
    check('alive', ds(0, 'alive') == 'True')
except SystemExit as stop: ok = ok and stop.code == 0
except Exception as error:
    import traceback; ok = False; report['error'] = traceback.format_exc()[-600:]
finally:
    for s in (0, 1):
        for t in (base + 'b',):
            if (EV / (f'run-{t}.json' if s == 0 else f'run-{t}-s{s}.json')).exists(): subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), str(s), t, 'stop'], capture_output=True, text=True, cwd=DS)
    subprocess.run(['powershell.exe', '-NoProfile', '-Command', "Get-Process openstrand-server -ErrorAction SilentlyContinue | Where-Object { $_.Path -like '*\\bp-%s\\*' } | Stop-Process -Force" % base], capture_output=True, timeout=60)
    for m, o in zip(mods, originals): t = m.with_suffix('.tmp'); t.write_text(o); t.replace(m)
    for s in (0,):   # the one copy this run launches: s1 has no run file, which run_faults counts as missing
        faults = __import__('crashlog').run_faults(EV, s)   # this run's launches only (crashlog.py)
        check(f'no_fault_records_s{s}', faults == 0)
    saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', os.environ.get('DSKIT_SETTLE', '0')], capture_output=True, text=True, cwd=DS)
    check('saves_unchanged', '"changes": []' in saves.stdout and saves.returncode == 0)
    for s in (0, 1):
        v = subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(LAB / f's{s}'), '--peer-instance', str(LAB / f's{1 - s}')], capture_output=True, cwd=DS); check(f'verify_s{s}', v.returncode == 0)
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep1'], capture_output=True)
    report['pass'] = ok; report['seconds'] = round(time.time() - t0); print(json.dumps(report, indent=1, ensure_ascii=False)); sys.exit(0 if ok else 1)
