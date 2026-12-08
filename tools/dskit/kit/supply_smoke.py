#!/usr/bin/env python3
"""Materials and repairs reach both construction records once, with correct ownership.

Two group-play copies on openstrand-server, ep3-28h. State assertions use memory readers,
server responses and game-thread state reads. Authored game-free; live run pending.
Usage: supply_smoke.py TAG [--dry|--plan].
"""
import json, os, re, shutil, subprocess, sys, time
from pathlib import Path
from feature_smoke import entry, Runtime
entry('supply', __doc__, __file__)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
N = __import__('kitenv').N + ''; DS = __import__('kitenv').DS + ''; TOOLS = Path(__import__('kitenv').TOOLS); W = Path(__import__('kitenv').W)
LAB = __import__('kitenv').LAB; EV = Path(N + '-live'); PY = [*__import__('kitenv').WINPY]
base = sys.argv[1]; report = {'tag': base}; ok = True; t0 = time.time()
PORT = 47973; RPORT = 47974; KEY = 'su' + re.sub(r'\W', '', base)
RUN = __import__('kitenv').run_dir(f'su-{base}')
tag = base + 'a'
def check(name, value):
    global ok
    report[name] = value if isinstance(value, (bool, int, float, str, list, dict)) else bool(value); ok = ok and bool(value)
def ds(slot, *a, timeout=600):
    return runtime.ds(slot, tag, *a, timeout=timeout)
def until(pred, secs, step=2):
    end = time.time() + secs
    while time.time() < end:
        v = pred()
        if v: return v
        time.sleep(step)
    return pred()
def win(p): return subprocess.run(['wslpath', '-w', str(p)], capture_output=True, text=True).stdout.strip()
def run(slot): return runtime.run(slot)
def log(slot):
    try:
        r = run(slot)
        return (LAB / f's{slot}/redirect-data/mod' / f"mod-{r['pid']}-{r['created']:016x}.log").read_text(errors='replace')
    except (OSError, KeyError): return ''
def records(slot):
    r = subprocess.run(PY + [win(TOOLS / 'world_records.py'), str(run(slot)['pid'])], capture_output=True, text=True, timeout=60)
    return json.loads(r.stdout)['records'] if r.stdout.strip() else []
def http(method, path, body=None, token=''):
    code = ("import json,sys,urllib.request as u\nb=sys.argv[3].encode() if sys.argv[3] else None\nr=u.Request(sys.argv[2],data=b,method=sys.argv[1])\n"
            "sys.argv[4] and r.add_header('Authorization','Bearer '+sys.argv[4])\nprint(u.urlopen(r,timeout=5).read().decode())")
    r = subprocess.run(PY + ['-c', code, method, f'http://127.0.0.1:{PORT}/{KEY}{path}', json.dumps(body) if body is not None else '', token or ''], capture_output=True, text=True, timeout=20)
    return json.loads(r.stdout) if r.stdout.strip() else {}
ID, TYPE, OWNER, STATE, ONLINE, BODY, SOLID, MARK = range(8)
def summary(rs): return dict(total=len(rs), own=sum(r[OWNER] == 1 for r in rs), net=sum(r[OWNER] == 2 for r in rs), game=sum(r[OWNER] == 0 for r in rs),
                             own_up=sum(r[OWNER] == 1 and r[STATE] != 0 for r in rs), net_up=sum(r[OWNER] == 2 and r[STATE] != 0 for r in rs), game_up=sum(r[OWNER] == 0 and r[STATE] != 0 for r in rs))
runtime = Runtime('supply', base, N, DS, TOOLS, W, LAB, RUN)
mods = [LAB / f's{s}/redirect-data/mod/mod.json' for s in (0, 1)]; originals = [m.read_text() for m in mods]
tokens = [None, None]; sessions = ['', '']; sid = ''; session = 0
ACCOUNTS = ('hostsam', 'visitsam')
def configure(i):
    global session
    c = runtime.config(originals[i]); session = session or c['session']
    c.update(server='127.0.0.1', session=session, game_thread=True, puppet_probe=True, partner_tag=True, others=32, relay=f'127.0.0.1:{RPORT}', relay_key=KEY, relay_mode='broadcast', player_id=201 + i,
             nickname=('Host Sam', 'Visiting Sam')[i], online_server=f'http://127.0.0.1:{PORT}/{KEY}/k/{ACCOUNTS[i]}/auth/ds', virtual_pad=True, player_map=True, strand_token=tokens[i], build_received=True)
    t = mods[i].with_suffix('.tmp'); t.write_text(json.dumps(c)); t.replace(mods[i])
def launch(slot):
    report[f'launch{slot}-{tag}'] = ds(slot, 'launch')[-60:]
    return 'AUTO in game' in (ds(slot, 'wait', 'AUTO in game', '240') or '')
def settled(slot):   # the load pass has run: the numbers stop changing
    last = [None]
    def same():
        s = summary(records(slot)); good = s['total'] > 100 and s == last[0]; last[0] = s; return s if good else None
    return until(same, 60, 5)
def events(token, body):   # POST …/coop/events with the notice token
    code = ("import json,sys,urllib.request as u\nr=u.Request(sys.argv[1],data=sys.argv[2].encode(),method='POST')\nr.add_header('X-Coop-Token',sys.argv[3])\n"
            "try:print(u.urlopen(r,timeout=5).status)\nexcept Exception as e:print(getattr(e,'code',0))")
    r = subprocess.run(PY + ['-c', code, f'http://127.0.0.1:{PORT}/{KEY}/coop/events', json.dumps(body), token], capture_output=True, text=True, timeout=20)
    return r.stdout.strip()
def level_key(oid):   # groupevents::levelKey: 52 bits of FNV-1a over the online id
    # The mod's basis is 1469598103934665603 (mod/groupevents.cpp:36, one digit short of FNV's 14695981039346656037),
    # the same in every game, so its keys agree with each other but not with textbook FNV-1a. The host said
    # "SUPPLY 706550595696324 this porter put in 0 0 50" for cxnh5KeW9QT2V while this smoke looked for 3722640295213818.
    h = 1469598103934665603
    for ch in oid.encode(): h = ((h ^ ch) * 1099511628211) & ((1 << 64) - 1)
    return h & ((1 << 52) - 1)
def supply(slot, rid):
    result = runtime.reader(slot, 'groupstate.py', 'supply', rid)
    match = [r for r in records(slot) if r[ID] == rid]
    result['key'] = level_key(match[0][ONLINE]) if match else None
    return result
try:
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep3-28h'], check=True, capture_output=True)
    RUN.mkdir(parents=True, exist_ok=True); shutil.copy(W / 'world/build/openstrand-server.exe', RUN / 'openstrand-server.exe')
    runtime.spawn(['./openstrand-server.exe', '--port', str(PORT), '--data', 'world.json', '--log', 'events.log', '--trace', 'calls.log', '--prefix', KEY, '--relay-port', str(RPORT), '--relay-key', KEY, '--name', 'Supply', '--policy', 'friends'],
                     cwd=RUN, stdin=subprocess.DEVNULL, stdout=open(RUN / 'server.out', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
    check('server_listening', bool(until(lambda: 'listening' in (RUN / 'server.out').read_text(), 15, .4)))
    for i, (who, shown) in enumerate(zip(ACCOUNTS, ('Host%20Sam', 'Visiting%20Sam'))):
        sessions[i] = http('GET', f'/k/{who}/auth/ds?provider=steam&display_name={shown}&code=00').get('session', {}).get('token', ''); tokens[i] = http('POST', '/coop/notice-token', {'player': who}).get('token')
    btok = http('GET', '/k/builder/auth/ds?provider=steam&display_name=Bea&code=00').get('session', {}).get('token', '')
    bnotice = http('POST', '/coop/notice-token', {'player': 'builder'}).get('token')
    tag = base + 'b'; configure(0); configure(1)
    for i in (0, 1):
        c = json.loads(mods[i].read_text()); c['group_enemies'] = True; c['group_materials'] = True; c['strand_notices'] = True; t = mods[i].with_suffix('.tmp'); t.write_text(json.dumps(c)); t.replace(mods[i])
    for s in (1, 0): check(f'in_world_s{s}', launch(s))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    for s in (0, 1): check(f'supply_on_s{s}', bool(until(lambda: 'SUPPLY on:' in log(s), 60)))
    report['unavailable'] = [l for s in (0, 1) for l in log(s).splitlines() if l.startswith('SUPPLY unavailable')]
    settled(0); time.sleep(10)
    gen = http('POST', '/gate/e/createObject', {'x': 0, 'y': 0, 'm': 0, 't': 'c', 'px': 105800, 'py': 41000, 'pz': 14363, 'rx': 0, 'ry': 0, 'rz': 0, 'exp': 2, 'q': 226, 'st': '', 'lp': 0}, btok).get('id', '')
    report['generator'] = gen; key = level_key(gen); report['key'] = key
    for s in (0, 1): check(f'built_s{s}', bool(until(lambda: f'LIVEBUILD built {gen}' in log(s), 60)))
    time.sleep(12)   # both porters settled (10 s) before anything is said
    rid = []
    for s in (0, 1):
        rec = [r for r in records(s) if r[ONLINE] == gen]; rid.append(rec[0][ID] if rec else None)
    report['records'] = rid
    if None in rid: raise SystemExit
    first = [supply(s, rid[s]) for s in (0, 1)]; report['first'] = first
    check('read_both', all(first))
    if not all(first): raise SystemExit
    check('same_key', first[0]['key'] == key and first[1]['key'] == key)
    # 1. A served object's materials are not this porter's own.
    check('received_own_zero', first[0]['own'] == [0] * 6 and first[1]['own'] == [0] * 6)
    # 2. The host puts 50 metals in, as this porter.
    ds(0, 'cmd', 'puppet.cargo', 'upgrade', str(1000000 + rid[0] * 10 + 2)); time.sleep(4)
    check('host_said', bool(until(lambda: re.search(rf'SUPPLY {key} this porter put in', log(0)), 30)))
    after = until(lambda: (lambda v: v if v and v['net'][2] >= first[1]['net'][2] + 50 else None)(supply(1, rid[1])), 45, 5); report['visitor_after_host'] = after
    check('visitor_counts_host_metals', bool(after) and after['net'][2] == first[1]['net'][2] + 50)
    host = supply(0, rid[0]); report['host_after'] = host
    check('host_own_50', bool(host) and host['own'][2] == first[0]['own'][2] + 50 and host['net'] == first[0]['net'])
    time.sleep(20); again = supply(1, rid[1]); report['visitor_again'] = again
    check('visitor_once', bool(again) and bool(after) and again['net'] == after['net'])
    # 3. The stand-in's 30 metals, said straight to the server.
    status = events(bnotice, {'kind': 'supply', 'key': key, 'value': 0, 'data': [0, 0, 30, 0, 0, 0, 0, 0, 0, 0, 0, 0]}); report['standin_said'] = status
    check('standin_accepted', status == '200')
    for s, before in ((0, host), (1, again)):
        got = until(lambda: (lambda v: v if v and before and v['net'][2] >= before['net'][2] + 30 else None)(supply(s, rid[s])), 45, 5); report[f'after_standin_s{s}'] = got
        check(f'standin_counted_s{s}', bool(got) and bool(before) and got['net'][2] == before['net'][2] + 30)
    # 4. Both worn to half; the visitor repairs with 50 metals; the host's copy gets the same durability, once.
    for s in (0, 1): ds(s, 'cmd', 'puppet.cargo', 'supply', str(3000000 + rid[s])); time.sleep(2)
    report['wear_lines'] = [[l for l in log(s).splitlines() if l.startswith('SUPPLY test')][-1:] for s in (0, 1)]
    worn = [supply(s, rid[s]) for s in (0, 1)]; report['worn'] = worn
    wears = all(w and w['durability'] < first[i]['durability'] for i, w in enumerate(worn)); check('generator_wears', wears)
    if wears:
        # The repair test command is "supply 2000000 + ID*10 + M" (mod.cpp:5169), but its wear command "3000000 + ID" is
        # tested first (mod.cpp:5160) and takes every code from 3000000 up: a served structure's record id is 100000 or
        # more (100397), so its repair code is a wear code of another id and the mod said "SUPPLY test: nothing".
        # Codes from 10000000 up are the repair range the mod fix gives (see the kit README "supply"); the old range is
        # used while the id fits it.
        code = 2000000 + rid[1] * 10 + 2 if rid[1] * 10 + 2 < 1000000 else 10000000 + rid[1] * 10 + 2; report['repair_code'] = code
        mark = log(1).count('SUPPLY test')
        ds(1, 'cmd', 'puppet.cargo', 'supply', str(code)); time.sleep(4)
        report['repair_said'] = [l for l in log(1).splitlines() if l.startswith('SUPPLY test')][mark:][:3]
        check('repair_command_reached', any('repaired into' in l for l in report['repair_said']))
        mine = supply(1, rid[1]); report['visitor_repaired'] = mine
        gain = (mine['durability'] - worn[1]['durability']) if mine else 0; report['gain'] = gain
        check('visitor_repair_counted', bool(mine) and mine['repair'][2] == worn[1]['repair'][2] + 50 and gain > 0)
        got = until(lambda: (lambda v: v if v and v['durability'] > worn[0]['durability'] + 0.5 else None)(supply(0, rid[0])), 45, 5); report['host_repaired'] = got
        # durability keeps wearing a few points between reads (7 over the wait), a second repair would add the whole gain again
        check('host_repaired_same', bool(got) and abs((got['durability'] - worn[0]['durability']) - gain) < max(100.0, gain * 0.02))
        check('host_repair_line', bool(re.search(rf'SUPPLY {key} the others\' repairs', log(0))))
        time.sleep(20); still = supply(0, rid[0]); report['host_again'] = still
        check('host_repaired_once', bool(still) and bool(got) and still['durability'] - got['durability'] < gain / 2)
    report['lines'] = [[l for l in log(s).splitlines() if l.startswith('SUPPLY') and not l.startswith('SUPPLY key ')][-8:] for s in (0, 1)]
    report['unhandled'] = sorted(set(re.findall(r'unhandled (\w+)', (RUN / 'events.log').read_text(errors='replace') if (RUN / 'events.log').exists() else '')))
    check('alive', ds(0, 'alive') == 'True' and ds(1, 'alive') == 'True')
except SystemExit: ok = False
except Exception as error:
    import traceback; ok = False; report['error'] = traceback.format_exc()[-600:]
finally:
    runtime.cleanup(mods, originals, check); report['ending'] = runtime.ending
    report['pass'] = ok; report['seconds'] = round(time.time() - t0)
    print(json.dumps(report, indent=1, ensure_ascii=False)); sys.exit(0 if ok else 1)
