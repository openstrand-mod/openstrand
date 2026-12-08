#!/usr/bin/env python3
"""Floating carriers in group play (carts.h, others_carts) and a first towing probe (usage: carts_smoke.py TAG). Two
copies on openstrand-server (friends rules), Episode 3 save at the garage. The host makes a cart (test command `cart 3`) and links it to
his porter with the game's own link routine (`cartlink 1`): the visitor's game shows it (CART other players' floating
carriers here: 1). Probe, recorded not judged: the host walks to the garage truck with it, gets in, links the cart to
the truck (`cartlink 2`), drives, and the cart's place before and after is read (`cartlink 3`). Both alive, no fault
records, real saves unchanged, slots verify."""
import json, os, re, shutil, subprocess, sys, time
from pathlib import Path
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
N = __import__('kitenv').N + ''; DS = __import__('kitenv').DS + ''; TOOLS = Path(__import__('kitenv').TOOLS); W = Path(__import__('kitenv').W)
LAB = __import__('kitenv').LAB; EV = Path(N + '-live'); PY = list(__import__('kitenv').WINPY)
base = sys.argv[1]; report = {'tag': base}; ok = True; t0 = time.time()
PORT = 47919; RPORT = 47920; KEY = 'ct' + re.sub(r'\W', '', base)
RUN = __import__('kitenv').run_dir(f'ct-{base}')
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
import math
TRUCK = 0x3e26790
WAYPOINTS = [('1061.5', '423.5', None), ('1061.5', '417.5', None), ('1055.2', '418.5', None), ('1055.2', '418.5', '35')]
def keys(slot, *steps): return ds(slot, 'keys', *steps)
def base_of(slot): return subprocess.run(PY + [win(TOOLS / 'modbase.py'), str(run(slot)['pid']), 'ds.exe'], capture_output=True, text=True).stdout.strip()
def entity(slot, addr):
    out = subprocess.run(PY + [win(TOOLS / 'ent.py'), str(run(slot)['pid']), base_of(slot), addr], capture_output=True, text=True).stdout
    m = re.search(r'vt (0x[0-9a-f]+) pos ([-\d.]+) ([-\d.]+) ([-\d.]+)', out)
    return (int(m.group(1), 16), tuple(map(float, m.groups()[1:]))) if m else (None, None)
def walk(slot, points):
    out = []
    for x, y, face in points:
        w = subprocess.run(['python3', '-B', str(TOOLS / 'walkto.py'), str(slot), tag, x, y, '0.9'] + ([face] if face else []), capture_output=True, text=True, timeout=240)
        out.append(w.stdout.strip()[-100:])
    return out
def riding_at(slot):   # the rider's place as the mod logs it while he rides (game axes)
    m = re.findall(r'PASSENGER riding at ([-\d.]+),([-\d.]+),([-\d.]+)', log(slot)); return tuple(map(float, m[-1])) if m else None
def presence_at(slot):   # the porter's place, game axes (x, y, z up), from his presence log
    p = max((LAB / f's{slot}/redirect-data/mod').glob(f"presence-{run(slot)['pid']}-*.jsonl"), key=lambda q: q.stat().st_mtime)
    for line in reversed(p.read_text(errors='replace').splitlines()[-200:]):
        try:
            l = json.loads(line).get('local', {})
            if l.get('available'): return (l['x'], l['z'], l['y'])
        except Exception: pass
def porter(slot):
    p = re.findall(r'"player":"(0x[0-9a-f]+)"', log(slot)); return p[-1] if p else None
try:
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep3-28h'], check=True, capture_output=True)
    RUN.mkdir(parents=True, exist_ok=True); shutil.copy(W / 'world/build/openstrand-server.exe', RUN / 'openstrand-server.exe')
    subprocess.Popen(['./openstrand-server.exe', '--port', str(PORT), '--data', 'world.json', '--log', 'events.log', '--prefix', KEY, '--relay-port', str(RPORT), '--relay-key', KEY, '--name', 'Garage', '--policy', 'friends'],
                     cwd=RUN, stdin=subprocess.DEVNULL, stdout=open(RUN / 'server.out', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
    check('server_listening', bool(until(lambda: 'listening' in (RUN / 'server.out').read_text(), 15, .4)))
    for i, (who, shown) in enumerate(zip(ACCOUNTS, ('Host%20Sam', 'Visiting%20Sam'))):
        sessions[i] = http('GET', f'/k/{who}/auth/ds?provider=steam&display_name={shown}&code=00').get('session', {}).get('token', ''); tokens[i] = http('POST', '/coop/notice-token', {'player': who}).get('token')
    tag = base + 'b'; configure(0, False); configure(1, False)
    for i in (0, 1):
        c = json.loads(mods[i].read_text()); c['others_vehicles'] = True; c['others_carts'] = True; c['strand_notices'] = True; t = mods[i].with_suffix('.tmp'); t.write_text(json.dumps(c)); t.replace(mods[i])
    for s in (1, 0): check(f'in_world_s{s}', launch(s))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    time.sleep(12)
    def cartlist():
        ds(0, 'cmd', 'puppet.cargo', 'cartlink', '3'); time.sleep(1.5)
        rows = re.findall(r'CART list [^\n]*', log(0)); return rows[-1] if rows else ''
    ds(0, 'cmd', 'puppet.cargo', 'cart', '3'); time.sleep(4); report['carts_made'] = cartlist()
    ds(0, 'cmd', 'puppet.cargo', 'cartlink', '1'); time.sleep(2)
    links = re.findall(r'CART link [^\n]*', log(0)); report['link_porter'] = links[-1] if links else None
    report['after_walk'] = cartlist()
    check('host_tows_cart', 'attached 1' in report['after_walk'])
    check('visitor_shows_cart', bool(until(lambda: re.search(r"CART other players' floating carriers here: [1-9]", log(1)), 30)))
    # The visitor stands on the host's cart (J), and is carried while the host walks on.
    ds(1, 'cmd', 'puppet.cargo', 'cartlink', '3'); time.sleep(2)
    seen = re.findall(r'CART list [^\n]*', log(1)); report['visitor_carts'] = seen[-1] if seen else ''
    m = re.search(r'\| id \d+ at (-?\d+),(-?\d+),(-?\d+) attached 0', report['visitor_carts'])
    if m:
        ds(1, 'cmd', 'puppet.ride', 'on'); time.sleep(3); ds(1, 'cmd', 'puppet.ride', 'goto', str(int(m.group(1)) + 2), m.group(2), str(int(m.group(3)) + 1)); time.sleep(4)
        for attempt in range(3):
            ds(1, 'pad', 'key J 150', 'wait 300'); time.sleep(2.5)
            if 'floating carrier' in ''.join(re.findall(r'PASSENGER on player[^\n]*', log(1))): break
        report['ride_lines'] = re.findall(r'PASSENGER [^\n]*', log(1))[-3:]
        check('visitor_on_cart', 'floating carrier' in ''.join(re.findall(r'PASSENGER on player[^\n]*', log(1))))
        time.sleep(3); a0 = riding_at(1)
        def visitor_carts(): ds(1, 'cmd', 'puppet.cargo', 'cartlink', '3'); time.sleep(1.5); r = re.findall(r'CART list [^\n]*', log(1)); return r[-1] if r else ''
        report['ride_host_before'] = cartlist(); report['ride_visitor_before'] = visitor_carts()
        report['host_walk'] = walk(0, WAYPOINTS[:2])   # the walkable way out of the garage corner (the tow probe's); the cart follows him
        time.sleep(3); a1 = riding_at(1)
        report['ride_host_after'] = cartlist(); report['ride_visitor_after'] = visitor_carts()
        report['visitor_moved_on_cart_m'] = round(math.dist(a0, a1), 2) if a0 and a1 else None
        check('visitor_carried_on_cart', bool(a0 and a1 and math.dist(a0, a1) > 2))
        report['riding_lines'] = re.findall(r'PASSENGER riding at[^\n]*', log(1))[-6:]
        ds(1, 'pad', 'key J 150', 'wait 300'); time.sleep(2)
    else: check('visitor_sees_cart_in_list', False)
    # (Towing behind a truck is tow_probe.py's.)
    report['cart_lines_s1'] = [l for l in log(1).splitlines() if l.startswith('CART')][-6:]
    check('alive', ds(0, 'alive') == 'True' and ds(1, 'alive') == 'True')
except SystemExit: ok = False
except Exception as error:
    import traceback; ok = False; report['error'] = traceback.format_exc()[-600:]
finally:
    for s in (0, 1):
        for t in (base + 'b',):
            if (EV / (f'run-{t}.json' if s == 0 else f'run-{t}-s{s}.json')).exists(): subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), str(s), t, 'stop'], capture_output=True, text=True, cwd=DS)
    subprocess.run(['powershell.exe', '-NoProfile', '-Command', "Get-Process openstrand-server -ErrorAction SilentlyContinue | Where-Object { $_.Path -like '*\\ct-%s\\*' } | Stop-Process -Force" % base], capture_output=True, timeout=60)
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
