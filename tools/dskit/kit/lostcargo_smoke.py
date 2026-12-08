#!/usr/bin/env python3
"""Seeded lost missions reach game memory; delivery produces one owner notice.

Two group-play copies on openstrand-server, ep3-28h. State assertions use memory readers,
server responses and game-thread state reads. Authored game-free; live run pending.
Usage: lostcargo_smoke.py TAG [--dry|--plan].
"""
import json, os, re, shutil, subprocess, sys, time
from pathlib import Path
from feature_smoke import entry, Runtime
entry('lostcargo', __doc__, __file__)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
N = __import__('kitenv').N + ''; DS = __import__('kitenv').DS + ''; TOOLS = Path(__import__('kitenv').TOOLS); W = Path(__import__('kitenv').W)
LAB = __import__('kitenv').LAB; EV = Path(N + '-live'); PY = [*__import__('kitenv').WINPY]
base = sys.argv[1]; report = {'tag': base}; ok = True; t0 = time.time()
PORT = 47951; RPORT = 47952; KEY = 'lc' + re.sub(r'\W', '', base)
RUN = __import__('kitenv').run_dir(f'lc-{base}')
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
def http(method, path, body=None, token=''):
    code = ("import json,sys,urllib.request as u\nb=sys.argv[3].encode() if sys.argv[3] else None\nr=u.Request(sys.argv[2],data=b,method=sys.argv[1])\n"
            "sys.argv[4] and r.add_header('Authorization','Bearer '+sys.argv[4])\n"
            "try: print(u.urlopen(r,timeout=5).read().decode())\n"
            "except u.HTTPError as e: print(json.dumps({'http_status':e.code,'http_body':e.read().decode(errors='replace')[:400]}))")
    r = subprocess.run(PY + ['-c', code, method, f'http://127.0.0.1:{PORT}/{KEY}{path}', json.dumps(body) if body is not None else '', token or ''], capture_output=True, text=True, timeout=20)
    return json.loads(r.stdout) if r.stdout.strip() else {}
def trace_calls(name):   # every call of that name in the server's trace, in order: its request body (unwrapped and parsed when it can be)
    try: text = (RUN / 'calls.log').read_text(errors='replace')
    except Exception: return []
    out = []
    for line in text.splitlines():
        m = re.match(r'^\d+ \S+ (\S+) (.*) -> (\d+) ', line)
        if not m or not m.group(1).endswith('/' + name): continue
        body = m.group(2)
        if body.startswith('{"data":"') and body.endswith('"}'): body = body[9:-2]   # plain bodies: the inner quotes are not escaped
        try: out.append(json.loads(body))
        except Exception: out.append(body[:400])
    return out
# Read-only, native Windows: the mission manager's found list and online missions, and the cargo records of one item.
READER = r'''
import ctypes, ctypes.wintypes as w, struct, sys, json
k=ctypes.WinDLL('kernel32');k.OpenProcess.restype=ctypes.c_void_p;k.ReadProcessMemory.argtypes=[ctypes.c_void_p,ctypes.c_void_p,ctypes.c_void_p,ctypes.c_size_t,ctypes.POINTER(ctypes.c_size_t)];ps=ctypes.WinDLL('psapi');ps.EnumProcessModulesEx.argtypes=[ctypes.c_void_p,ctypes.c_void_p,ctypes.c_ulong,ctypes.c_void_p,ctypes.c_ulong];pid=int(sys.argv[1]);item=int(sys.argv[2]);h=k.OpenProcess(0x0410,False,pid)
def rd(a,n):
    b=ctypes.create_string_buffer(n);g=ctypes.c_size_t()
    return b.raw[:g.value] if a and a<0x800000000000 and k.ReadProcessMemory(h,ctypes.c_void_p(a),b,n,ctypes.byref(g)) else b''
def q(a):
    b=rd(a,8);return struct.unpack('<Q',b)[0] if len(b)==8 else 0
def i32(a):
    b=rd(a,4);return struct.unpack('<i',b)[0] if len(b)==4 else -1
mods=(ctypes.c_void_p*1024)();need=w.DWORD();ps.EnumProcessModulesEx(h,mods,ctypes.sizeof(mods),ctypes.byref(need),3);base=mods[0]
S=q(base+0x7c0aff8);holder=q(S+0x58) if S else 0;M=q(holder) if holder else 0
T=q(base+0x7c16740);step=(rd(T+0x38,1) or b'\xff')[0] if T else -1
out={'S':hex(S),'M':hex(M),'found':i32(M+0x50) if M else -1,'queued':i32(M) if M else -1,'signed_in':step==7,'login_step':step,'m46c':(rd(M+0x46c,1) or b'\xff')[0] if M else -1}
for off in (0x108,0x110,0x118):
    A=q(S+off) if S else 0;out['missions+%x'%off]=i32(A) if A else -1
# Found missions: id (WString at +0x38 of each entry is the game's string object; only the count and kinds are read).
kinds=[]
if M:
    n=i32(M+0x50);p=q(M+0x58)
    for i in range(max(0,min(n,64))):
        e=q(p+8*i)
        if e:kinds.append([struct.unpack('<H',rd(e+8,2) or b'\0\0')[0],(rd(e+0xa,1) or b'\0')[0],struct.unpack('<H',rd(e+0xc,2) or b'\0\0')[0],i32(e+0x10)])
out['found_kinds']=kinds
C=q(base+0x7bf4968);recs=[];mine=[]
if C:
    blob=rd(C+0x20,0x1e98*0x240)
    for i in range(len(blob)//0x240):
        r=blob[i*0x240:(i+1)*0x240]
        if not struct.unpack_from('<Q',r,0x28)[0]:continue
        h8=struct.unpack_from('<I',r,0xc8)[0];x,y,z=struct.unpack_from('<3d',r,0x38);loc=r[0x21];mission=struct.unpack_from('<Q',r,0xb0)[0]
        if mission==0 and loc in (1,) and len(mine)<200:mine.append([h8,round(x,2),round(y,2),round(z,2)])
        if h8==item:recs.append([i,loc,round(x,2),round(y,2),round(z,2),hex(mission)])
out['item_records']=recs;out['world_records']=mine
print(json.dumps(out))
'''
def memory(slot, item=0):
    (RUN / 'lostread.py').write_text(READER)
    r = subprocess.run(PY + [win(RUN / 'lostread.py'), str(run(slot)['pid']), str(item)], capture_output=True, text=True, timeout=120)
    try: return json.loads(r.stdout)
    except Exception: return {'error': (r.stdout + r.stderr)[-300:]}
runtime = Runtime('lostcargo', base, N, DS, TOOLS, W, LAB, RUN)
mods = [LAB / f's{s}/redirect-data/mod/mod.json' for s in (0, 1)]; originals = [m.read_text() for m in mods]
tokens = [None, None]; ids = ['', '']; session = 0
def game_session(i):
    # The session the game itself holds now. The server keeps one session per player and a game's sign-in ends the one
    # this smoke got before launch (seed refused 401 no-session). The server saves world.json after every
    # request, sessions as {token: player id}; read it fresh before each use (a relaunch signs in again).
    try: w = json.loads((RUN / 'world.json').read_text())
    except Exception: return ''
    return next((t for t, who in (w.get('sessions') or {}).items() if who == ids[i]), '')
ACCOUNTS = ('hostsam', 'visitsam')
def configure(i, extra):
    global session
    c = runtime.config(originals[i]); session = session or c['session']
    c.update(server='127.0.0.1', session=session, game_thread=True, puppet_probe=True, partner_tag=True, others=32, relay=f'127.0.0.1:{RPORT}', relay_key=KEY, relay_mode='broadcast', player_id=201 + i,
             nickname=('Host Sam', 'Visiting Sam')[i], online_server=f'http://127.0.0.1:{PORT}/{KEY}/k/{ACCOUNTS[i]}/auth/ds', virtual_pad=True, strand_token=tokens[i], strand_notices=True)
    c.update(extra)
    t = mods[i].with_suffix('.tmp'); t.write_text(json.dumps(c)); t.replace(mods[i])
def launch(slot):
    report[f'launch{slot}-{tag}'] = ds(slot, 'launch')[-60:]
    return 'AUTO in game' in (ds(slot, 'wait', 'AUTO in game', '240') or '')
def events():
    try: return (RUN / 'events.log').read_text(errors='replace')
    except Exception: return ''
try:
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep3-28h'], check=True, capture_output=True)
    RUN.mkdir(parents=True, exist_ok=True); shutil.copy(W / 'world/build/openstrand-server.exe', RUN / 'openstrand-server.exe')
    runtime.spawn(['./openstrand-server.exe', '--port', str(PORT), '--data', 'world.json', '--log', 'events.log', '--trace', 'calls.log', '--prefix', KEY, '--relay-port', str(RPORT), '--relay-key', KEY, '--name', 'Camp', '--policy', 'friends'],
                     cwd=RUN, stdin=subprocess.DEVNULL, stdout=open(RUN / 'server.out', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
    check('server_listening', bool(until(lambda: 'listening' in (RUN / 'server.out').read_text(), 15, .4)))
    for i, (who, shown) in enumerate(zip(ACCOUNTS, ('Host%20Sam', 'Visiting%20Sam'))):
        ids[i] = http('GET', f'/k/{who}/auth/ds?provider=steam&display_name={shown}&code=00').get('user', {}).get('id', ''); tokens[i] = http('POST', '/coop/notice-token', {'player': who}).get('token')
    check('accounts', all(ids))
    tag = base + 'b'; configure(0, dict(lost_cargo_notices=True)); configure(1, {})
    check('in_world_s1', launch(1))
    check('s1_find_before_s0', bool(until(lambda: trace_calls('findMissions'), 120, 5)))
    check('in_world_s0', launch(0))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    check('signed_in', bool(until(lambda: all(re.search(r'ONLINE login task state \d+ step 7', log(s)) for s in (0, 1)), 120, 3)))
    # 1. s1's own ask.
    check('s1_asked', bool(until(lambda: len(trace_calls('findMissions')) >= 1, 120, 5)))   # s1 is in the world before s0 starts: the first ask is its
    asks = [b for b in trace_calls('findMissions')]; report['find_bodies'] = asks[:4]
    ask = asks[0] if asks and isinstance(asks[0], dict) else {}
    qids = (ask.get('qids') or [])[:8] if isinstance(ask, dict) else []; area = ask.get('areaId', 0) if isinstance(ask, dict) else 0
    check('s1_named_pots', bool(qids))
    before = memory(1); report['s1_before'] = {k: v for k, v in before.items() if k != 'world_records'}
    # the first read can come before the login task reaches step 7 (step 3 then, 7 after the restart): checked on the later read
    check('seed_item_known', bool(before.get('world_records')))
    if not before.get('world_records'): raise SystemExit
    # 2. Lost cargo of Host Sam in those pots: an item s1's world holds, beside one of its records.
    rec = (before.get('world_records') or [[0, 0, 0, 0]])[0]; item, x, y, z = rec
    report['seed'] = dict(item=item, at=[x + 3, y, z], area=area, qids=qids)
    ms = [dict(mid=0, qid=q, mt='LostObject', omt='Private', aid=area, sid=-1, eid=-1, b=[dict(nm=item, ui=0, x=int((x + 3) * 100), y=int(y * 100), z=int(z * 100), a=1.0, am=[], ret=0)]) for q in qids]
    host = until(lambda: game_session(0), 30, 2); check('host_game_session', bool(host))
    answer = http('POST', '/gate/e/addMissions', {'ms': ms}, host); report['seed_answer'] = str(answer)[:400]
    added = answer.get('ms', []) if isinstance(answer, dict) else []
    check('seeded', len(added) == len(ms) and len(ms) > 0)
    # 3. s1 loads again and asks again.
    ds(1, 'stop'); tag = base + 'c'; check('in_world_s1_again', launch(1))
    check('handed', bool(until(lambda: re.search(r'lost cargo for .*: [1-9]\d* missions', events()), 180, 5)))   # only s1 is handed any: they are Host Sam's
    after = until(lambda: (lambda m: m if m.get('found', 0) > 0 else None)(memory(1, item)), 90, 10) or memory(1, item)
    report['s1_after'] = {k: v for k, v in after.items() if k != 'world_records'}
    check('signed_in_read_s1', after.get('signed_in') is True)   # the login task's step 7 (M+0x46c read 0 while signed in: kept as m46c)
    held = runtime.reader(1, 'lockers_read.py').get('handed', [])
    report['handed_ids'] = [m['id'] for m in held]
    check('found_in_game', bool(added) and any(m['id'] in report['handed_ids'] for m in added))
    report['item_records_near'] = [r for r in after.get('item_records', []) if abs(r[2] - (x + 3)) < 30 and abs(r[4] - z) < 30]
    # 4. What the games sent by themselves.
    report['add_bodies'] = [b for b in trace_calls('addMissions')][:6]
    report['progress_bodies'] = [b for b in trace_calls('setMissionProgress')][:6]
    report['ordered_asks'] = len(trace_calls('getOrderedMissions'))
    # 5. Visiting Sam delivers one: Host Sam's mod tells it once.
    if added:
        m = added[0]
        for state in ('Progress', 'Success'):
            r = http('POST', '/gate/e/setMissionProgress', dict(cr=m['cr'], id=m['id'], pr=state, bgs=[], did=-1, qid=m['qid']), game_session(1)); report[f'set_{state}'] = r.get('pr') or str(r)[:200]
    check('told_s0', bool(until(lambda: 'LOST told 1 line' in log(0), 60, 3)))
    check('notice_shown_s0', bool(until(lambda: 'NOTICE shown: strand' in log(0), 30, 3)))
    report['delivery_info'] = until(lambda: [line for line in runtime.reader(0, 'groupstate.py', 'info') if 'delivered' in line and 'lost cargo' in line], 30)
    check('delivery_in_game_info', bool(report['delivery_info']))
    time.sleep(25); check('told_once_s0', log(0).count('LOST told') == 1)

    report['lines_s0'] = [l for l in log(0).splitlines() if l.startswith(('LOST', 'NOTICE'))][-8:]
    report['server_lines'] = [l for l in events().splitlines() if 'mission' in l or 'lost cargo' in l][-12:]
    check('alive', ds(0, 'alive') == 'True' and ds(1, 'alive') == 'True')
except SystemExit: ok = False
except Exception as error:
    import traceback; ok = False; report['error'] = traceback.format_exc()[-600:]
finally:
    runtime.cleanup(mods, originals, check); report['ending'] = runtime.ending
    report['pass'] = ok; report['seconds'] = round(time.time() - t0)
    print(json.dumps(report, indent=1, ensure_ascii=False)); sys.exit(0 if ok else 1)
