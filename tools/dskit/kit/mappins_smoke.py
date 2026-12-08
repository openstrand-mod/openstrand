#!/usr/bin/env python3
"""Three pins and route removal reach the other map without writing its user pins.

Two group-play copies on openstrand-server, ep3-28h. State assertions use memory readers,
server responses and game-thread state reads. Authored game-free; live run pending.
Usage: mappins_smoke.py TAG [--dry|--plan].
"""
import json, os, re, shutil, subprocess, sys, time
from pathlib import Path
from feature_smoke import entry, Runtime
entry('mappins', __doc__, __file__)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kitenv
N = kitenv.N; DS = kitenv.DS; TOOLS = Path(os.path.dirname(os.path.abspath(__file__))); W = Path(kitenv.W)
LAB = __import__('kitenv').LAB; EV = Path(N + '-live'); tag = sys.argv[1]
PORT = 47951; RPORT = 47952; KEY = 'mp' + re.sub(r'\W', '', tag)
RUN = __import__('kitenv').run_dir(f'mp-{tag}')
report = {'tag': tag}; ok = True; PY = [*__import__('kitenv').WINPY]; t0 = time.time()
def check(name, value):
    global ok
    report[name] = value if isinstance(value, (bool, int, float, str, list, dict)) else bool(value); ok = ok and bool(value)
def ds(slot, *a, timeout=600):
    return runtime.ds(slot, tag, *a, timeout=timeout)
def until(pred, secs, step=.5):
    end = time.time() + secs
    while time.time() < end:
        v = pred()
        if v: return v
        time.sleep(step)
    return pred()
def run(slot): return runtime.run(slot)
def log(slot):
    try:
        r = run(slot)
        return (LAB / f's{slot}/redirect-data/mod' / f"mod-{r['pid']}-{r['created']:016x}.log").read_text(errors='replace')
    except (OSError, KeyError): return ''
def keys(slot, *names):
    lines = []
    for n in names: lines += [f'key {n} 120', 'wait 300']
    ds(slot, 'pad', *lines)
def position(slot):   # the porter's place from the presence log (core axes: x, y up, z)
    p = max((LAB / f's{slot}/redirect-data/mod').glob(f"presence-{run(slot)['pid']}-*.jsonl"), key=lambda q: q.stat().st_mtime)
    for line in reversed(p.read_text(errors='replace').splitlines()[-100:]):
        try:
            d = json.loads(line)
            if 'local' in d: return d['local']
        except Exception: pass
def http(method, path, body=None, token=''):
    code = ("import json,sys,urllib.request as u\nb=sys.argv[3].encode() if sys.argv[3] else None\nr=u.Request(sys.argv[2],data=b,method=sys.argv[1])\n"
            "sys.argv[4] and r.add_header('X-Coop-Token',sys.argv[4])\nprint(u.urlopen(r,timeout=5).read().decode())")
    r = subprocess.run(PY + ['-c', code, method, f'http://127.0.0.1:{PORT}/{KEY}{path}', json.dumps(body) if body is not None else '', token or ''], capture_output=True, text=True, timeout=20)
    return json.loads(r.stdout) if r.stdout.strip() else {}
def last(slot, pattern):
    m = re.findall(pattern, log(slot), re.M); return m[-1] if m else None
def shown(slot):   # "PINS shown: N of P players ..." -> (N, P)
    m = last(slot, r'^PINS shown: (\d+) of (\d+) players'); return (int(m[0]), int(m[1])) if m else None
def map_open(slot):   # "PINS map open: updates U pins taken T refused R map area A porter area B"
    m = last(slot, r'^PINS map open: updates (\d+) pins taken (\d+) refused (\d+) map area (\d+) porter area (\d+)'); return [int(v) for v in m] if m else None
runtime = Runtime('mappins', tag, N, DS, TOOLS, W, LAB, RUN)
mods = [LAB / f's{s}/redirect-data/mod/mod.json' for s in (0, 1)]; originals = [m.read_text() for m in mods]
ACCOUNTS = ('hostsam', 'visitsam'); tokens = [None, None]
try:
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep3-28h'], check=True, capture_output=True)
    RUN.mkdir(parents=True, exist_ok=True); shutil.copy(W / 'world/build/openstrand-server.exe', RUN / 'openstrand-server.exe')
    runtime.spawn(['./openstrand-server.exe', '--port', str(PORT), '--data', 'world.json', '--log', 'events.log', '--prefix', KEY, '--relay-port', str(RPORT), '--relay-key', KEY, '--name', 'Pins', '--policy', 'friends'],
                     cwd=RUN, stdin=subprocess.DEVNULL, stdout=open(RUN / 'server.out', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
    check('server_listening', bool(until(lambda: 'listening' in (RUN / 'server.out').read_text(), 15)))
    for i, (who, name) in enumerate(zip(ACCOUNTS, ('Host%20Sam', 'Visiting%20Sam'))):
        http('GET', f'/k/{who}/auth/ds?provider=steam&display_name={name}&code=00'); tokens[i] = http('POST', '/coop/notice-token', {'player': who}).get('token')
    check('tokens', all(tokens))
    session = 0
    for i, (m, o) in enumerate(zip(mods, originals)):
        c = runtime.config(o); session = session or c['session']
        c.update(server='127.0.0.1', session=session, game_thread=True, puppet_probe=True, partner_tag=True, others=32, relay=f'127.0.0.1:{RPORT}', relay_key=KEY, relay_mode='broadcast',
                 player_id=201 + i, nickname=('Host Sam', 'Visiting Sam')[i], online_server=f'http://127.0.0.1:{PORT}/{KEY}/k/{ACCOUNTS[i]}/auth/ds', virtual_pad=True,
                 strand_token=tokens[i], player_map=True, group_markers=True)
        tmp = m.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(m)
    for s in (1, 0):
        report[f'launch{s}'] = ds(s, 'launch')[-60:]
        check(f'in_world_s{s}', 'AUTO in game' in (ds(s, 'wait', 'AUTO in game', '240') or ''))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    check('pins_on', bool(until(lambda: all('PINS on' in log(s) for s in (0, 1)), 60)))
    check('no_pins_yet', all(runtime.reader(s, 'groupstate.py', 'pins') == [] for s in (0, 1)))   # the saves hold no user markers (else: note what they hold)
    time.sleep(5)
    here = position(0); report['host_at'] = here
    gx, gy, gz = here['x'], here['z'], here['y']   # game axes: x, y on the ground, z up
    for g, p, dx, dy in ((0, 0, 30, 0), (1, 0, -40, 25), (1, 1, -60, 45)):
        ds(0, 'cmd', 'puppet.pins', 'place', f'{gx + dx:.2f}', f'{gy + dy:.2f}', f'{gz:.2f}', str(g), str(p))
    check('placed', bool(until(lambda: log(0).count('PINS lab: placed') == 3, 30)))
    check('host_memory_three', bool(until(lambda: len(runtime.reader(0, 'groupstate.py', 'pins')) == 3, 15)))
    check('host_reads_three', bool(until(lambda: last(0, r'^PINS own: (\d+)') == '3', 15)))
    listed = until(lambda: (lambda d: d if sum(len(p.get('pins', [])) for p in d.get('players', [])) == 3 else None)(http('GET', '/coop/pins', token=tokens[1])), 20, 1)
    report['server_lists'] = listed
    check('server_lists_three', bool(listed) and [p['name'] for p in listed['players']] == ['Host Sam'])
    check('server_not_to_host', http('GET', '/coop/pins', token=tokens[0]).get('players') == [])
    if listed:
        got = sorted((q['group'], q['point'], round(q['x'] - gx), round(q['y'] - gy)) for q in listed['players'][0]['pins'])
        check('places', got == [(0, 0, 30, 0), (1, 0, -40, 25), (1, 1, -60, 45)])
    check('visitor_shows_three', bool(until(lambda: shown(1) == (3, 1), 20)))
    # The visitor's map: the game's own list takes the pins (Tab opens the map, as ui_smoke does).
    before = map_open(1); ds(1, 'pad', 'key TAB 300', 'wait 300')
    seen = until(lambda: (lambda v: v if v and (not before or v[0] > before[0]) and v[1] > (before[1] if before else 0) else None)(map_open(1)), 25)
    report['map_open'] = seen or map_open(1)
    check('map_takes_pins', bool(seen) and seen[2] == 0 and seen[3] == seen[4])
    time.sleep(2)
    keys(1, 'ENTER'); time.sleep(2)   # the cursor's item, if a pin: nothing should happen
    keys(1, 'ESC', 'ESC'); time.sleep(3)
    check('visitor_block_untouched', runtime.reader(1, 'groupstate.py', 'pins') == [])
    # The host removes his route with the game's own remove: only the single pin stays on the visitor's map.
    ds(0, 'cmd', 'puppet.pins', 'remove', '1')
    check('route_removed', bool(until(lambda: re.search(r'^PINS lab: removed 2 of group 1', log(0), re.M), 15)))
    check('host_memory_one', bool(until(lambda: len(runtime.reader(0, 'groupstate.py', 'pins')) == 1, 15)))
    check('server_route_removed', bool(until(lambda: sum(len(p.get('pins', [])) for p in http('GET', '/coop/pins', token=tokens[1]).get('players', [])) == 1, 25)))
    check('host_reads_one', bool(until(lambda: last(0, r'^PINS own: (\d+)') == '1', 15)))
    check('visitor_shows_one', bool(until(lambda: shown(1) == (1, 1), 25)))
    report['lines_s0'] = [l for l in log(0).splitlines() if l.startswith('PINS')][-10:]
    report['lines_s1'] = [l for l in log(1).splitlines() if l.startswith('PINS')][-10:]
    report['alive'] = [ds(0, 'alive'), ds(1, 'alive')]; check('both_alive', report['alive'] == ['True', 'True'])
except SystemExit: ok = False
except Exception:
    import traceback; ok = False; report['error'] = traceback.format_exc()[-600:]
finally:
    runtime.cleanup(mods, originals, check)
    report['pass'] = ok; report['seconds'] = round(time.time() - t0)
    print(json.dumps(report, indent=1, ensure_ascii=False)); sys.exit(0 if ok else 1)
