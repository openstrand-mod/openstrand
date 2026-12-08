#!/usr/bin/env python3
"""A served sign appears once with its kind and phrases, gets likes and is removed.

Two group-play copies on openstrand-server, ep3-28h. State assertions use memory readers,
server responses and game-thread state reads. Authored game-free; live run pending.
Usage: signs_smoke.py TAG [--dry|--plan].
"""
import json, os, re, shutil, subprocess, sys, time
from pathlib import Path
from feature_smoke import entry, Runtime
entry('signs', __doc__, __file__)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
N = __import__('kitenv').N + ''; DS = __import__('kitenv').DS + ''; TOOLS = Path(__import__('kitenv').TOOLS); W = Path(__import__('kitenv').W)
LAB = __import__('kitenv').LAB; EV = Path(N + '-live'); PY = [*__import__('kitenv').WINPY]
base = sys.argv[1]; report = {'tag': base}; ok = True; t0 = time.time()
PORT = 47941; RPORT = 47942; KEY = 'sg' + re.sub(r'\W', '', base)
RUN = __import__('kitenv').run_dir(f'sg-{base}')
tag = base + 'a'
# The sign manager, read-only (game_offsets.md, "Signs at once"): every sign with its id, owner, kind, place and comments.
READER = r'''
import ctypes, json, struct, sys
k = ctypes.WinDLL('kernel32'); psapi = ctypes.WinDLL('psapi'); k.OpenProcess.restype = ctypes.c_void_p
h = k.OpenProcess(0x0410, False, int(sys.argv[1]))
def rd(a, n):
    b = ctypes.create_string_buffer(n); g = ctypes.c_size_t()
    return b.raw[:g.value] if a and k.ReadProcessMemory(ctypes.c_void_p(h), ctypes.c_void_p(a), b, n, ctypes.byref(g)) else b''
def q(a):
    r = rd(a, 8); return struct.unpack('<Q', r)[0] if len(r) == 8 else 0
def u(a):
    r = rd(a, 4); return struct.unpack('<I', r)[0] if len(r) == 4 else 0
def w(a):
    r = rd(a, 2); return struct.unpack('<H', r)[0] if len(r) == 2 else -1
mods = (ctypes.c_void_p * 1)(); n = ctypes.c_ulong(); psapi.EnumProcessModules(ctypes.c_void_p(h), mods, 8, ctypes.byref(n)); B = mods[0]
M = q(B + 0x7c12f10); out = []
if M:
    count = u(M + 0x28); L = q(M + 0x30)
    for i in range(min(count, 1024)):
        s = q(L + 8 * i); raw = rd(s, 0x88)
        if len(raw) < 0x88: continue
        p = struct.unpack_from('<Q', raw, 0x50)[0]; size = u(p - 8) if p else 0
        oid = rd(p, size).decode('ascii', 'replace') if 0 < size <= 64 else ''
        comments = []; cn = struct.unpack_from('<I', raw, 0x58)[0]; cp = struct.unpack_from('<Q', raw, 0x60)[0]
        for j in range(min(cn, 8)):
            e = rd(cp + 0x38 * j, 0x38)
            if len(e) < 0x38: continue
            base_ref = struct.unpack_from('<Q', e, 8)[0]; phrases = [w(base_ref + 0x40)] if base_ref else []
            on, op = struct.unpack_from('<I', e, 0x10)[0], struct.unpack_from('<Q', e, 0x18)[0]
            for x in range(min(on, 16)): phrases.append(w(q(op + 8 * x) + 0x2a))
            comments.append({'phrases': phrases, 'user': struct.unpack_from('<I', e, 0)[0], 'like_key': struct.unpack_from('<I', e, 0x30)[0], 'parent': e[0x34], 'flags': e[0x35]})
        out.append({'index': i, 'id': oid, 'owner': struct.unpack_from('<I', raw, 0x74)[0], 'kind': raw[0x80], 'user': struct.unpack_from('<I', raw, 0x48)[0],
                    'area': struct.unpack_from('<I', raw, 0x4c)[0], 'place': list(struct.unpack_from('<3d', raw, 8)), 'flags': [raw[0x84], raw[0x85]], 'comments': comments})
    print(json.dumps({'own': u(M + 0x38), 'net': u(M + 0x3c), 'signs': out}))
else: print(json.dumps({'own': -1, 'net': -1, 'signs': []}))
'''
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
def signs(slot):
    r = subprocess.run(PY + [win(RUN / 'signs_read.py'), str(run(slot)['pid'])], capture_output=True, text=True, timeout=60)
    return json.loads(r.stdout) if r.stdout.strip() else {'own': -1, 'net': -1, 'signs': []}
def http(method, path, body=None, token=''):
    code = ("import json,sys,urllib.request as u\nb=sys.argv[3].encode() if sys.argv[3] else None\nr=u.Request(sys.argv[2],data=b,method=sys.argv[1])\n"
            "sys.argv[4] and r.add_header('Authorization','Bearer '+sys.argv[4])\nprint(u.urlopen(r,timeout=5).read().decode())")
    r = subprocess.run(PY + ['-c', code, method, f'http://127.0.0.1:{PORT}/{KEY}{path}', json.dumps(body) if body is not None else '', token or ''], capture_output=True, text=True, timeout=20)
    return json.loads(r.stdout) if r.stdout.strip() else {}
runtime = Runtime('signs', base, N, DS, TOOLS, W, LAB, RUN)
mods = [LAB / f's{s}/redirect-data/mod/mod.json' for s in (0, 1)]; originals = [m.read_text() for m in mods]
tokens = [None, None]; session = 0
ACCOUNTS = ('hostsam', 'visitsam')
def configure(i):
    global session
    c = runtime.config(originals[i]); session = session or c['session']
    c.update(server='127.0.0.1', session=session, game_thread=True, puppet_probe=True, partner_tag=True, others=32, relay=f'127.0.0.1:{RPORT}', relay_key=KEY, relay_mode='broadcast', player_id=211 + i,
             nickname=('Host Sam', 'Visiting Sam')[i], online_server=f'http://127.0.0.1:{PORT}/{KEY}/k/{ACCOUNTS[i]}/auth/ds', virtual_pad=True, strand_token=tokens[i],
             strand_notices=True, group_signs=True)
    t = mods[i].with_suffix('.tmp'); t.write_text(json.dumps(c)); t.replace(mods[i])
def launch(slot):
    report[f'launch{slot}-{tag}'] = ds(slot, 'launch')[-60:]
    return 'AUTO in game' in (ds(slot, 'wait', 'AUTO in game', '240') or '')
def kind_name(value):
    # EDSSignboardType names by value (descriptor 0x4c478e8, 112 entries of 0x28 bytes at 0x3de18c0; 106 unused), read from
    # the executable into signkinds.json beside this script when the draft was written.
    names = json.loads((Path(__file__).resolve().parent / 'signkinds.json').read_text()) if (Path(__file__).resolve().parent / 'signkinds.json').exists() else []
    return next((n for v, n in names if v == value), None)
try:
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep3-28h'], check=True, capture_output=True)
    RUN.mkdir(parents=True, exist_ok=True); shutil.copy(W / 'world/build/openstrand-server.exe', RUN / 'openstrand-server.exe'); (RUN / 'signs_read.py').write_text(READER)
    runtime.spawn(['./openstrand-server.exe', '--port', str(PORT), '--data', 'world.json', '--log', 'events.log', '--trace', 'calls.log', '--prefix', KEY, '--relay-port', str(RPORT), '--relay-key', KEY,
                      '--name', 'Signs', '--policy', 'friends'], cwd=RUN, stdin=subprocess.DEVNULL, stdout=open(RUN / 'server.out', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
    check('server_listening', bool(until(lambda: 'listening' in (RUN / 'server.out').read_text(), 15, .4)))
    for i, (who, shown) in enumerate(zip(ACCOUNTS, ('Host%20Sam', 'Visiting%20Sam'))):
        http('GET', f'/k/{who}/auth/ds?provider=steam&display_name={shown}&code=00'); tokens[i] = http('POST', '/coop/notice-token', {'player': who}).get('token')
    bea = http('GET', '/k/builder/auth/ds?provider=steam&display_name=Bea&code=00').get('session', {}).get('token', '')
    cal = http('GET', '/k/liker/auth/ds?provider=steam&display_name=Cal&code=00').get('session', {}).get('token', '')
    check('tokens', all(tokens) and bool(bea) and bool(cal))
    tag = base + 'b'; configure(0); configure(1)
    for s in (1, 0): check(f'in_world_s{s}', launch(s))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    check('signs_on', bool(until(lambda: all('SIGNS on' in log(s) for s in (0, 1)), 60)))
    time.sleep(20)
    before = [signs(s) for s in (0, 1)]
    report['before'] = [dict(own=b['own'], net=b['net'], count=len(b['signs'])) for b in before]
    # Kind and phrases of a sign the save already has, so the game's tables know them.
    model = next((x for x in before[0]['signs'] if x['comments'] and x['comments'][0]['phrases'] and min(x['comments'][0]['phrases']) >= 0), None)
    report['model'] = model and dict(kind=model['kind'], phrases=model['comments'][0]['phrases'])
    kind = kind_name(model['kind']) if model else 'Type1001'; phrases = model['comments'][0]['phrases'] if model else []
    check('kind_named', bool(kind) and model is not None); report['kind'] = kind
    if not kind or model is None: raise SystemExit
    def sign_body(x, y, z, yaw):
        o = {'x': 9, 'y': 7, 'm': 22123, 't': 't', 'px': int(x * 100), 'py': int(y * 100), 'pz': int(z * 100), 'rx': 0, 'ry': 0, 'rz': int(yaw * 1e5), 'exp': 2, 'q': 226,
             'st': kind, 'p': 0, 'lp': 0}
        if phrases: o['c'] = {'p': phrases, 'r': '', 'pi': -1, 'd': False, 'wr': ''}
        return o
    # A stand-in's sign, put up while both play, near the spot livebuild_smoke uses (Episode 3 save).
    t1 = time.time(); sid_ = http('POST', '/gate/e/createObject', sign_body(1172.0, 566.0, 198.3, 90), bea).get('id', ''); report['sign'] = sid_
    check('sign_created', bool(sid_))
    if not sid_: raise SystemExit
    def held(slot, oid): return [x for x in signs(slot)['signs'] if x['id'] == oid]
    for s in (0, 1):
        got = until(lambda: held(s, sid_), 30, 2); report[f'sign_s{s}'] = got
        check(f'sign_stands_s{s}', bool(got) and len(got) == 1 and got[0]['owner'] == 1 and (model is None or got[0]['kind'] == model['kind']))
        if got: check(f'sign_place_s{s}', all(abs(a - b) < 0.05 for a, b in zip(got[0]['place'], (1172.0, 566.0, 198.3))))
        if got and phrases: check(f'sign_phrases_s{s}', got[0]['comments'] and got[0]['comments'][0]['phrases'] == phrases)
        check(f'put_up_logged_s{s}', f'SIGNS put up {sid_}' in log(s))
    report['sign_seconds'] = round(time.time() - t1, 1)

    # A like from Cal: the games show the new count (the server lists the sign again).
    http('POST', '/gate/e/sendLike', {'oid': sid_, 'ot': 't', 'lp': 3, 'lp2': 0, 'idx': 0, 'u': ''}, cal)
    for s in (0, 1): check(f'likes_shown_s{s}', bool(until(lambda: re.search(r'SIGNS likes %s: 3\b' % re.escape(sid_), log(s)), 20)))
    # The stand-in takes it down: gone from both games' lists.
    http('POST', '/gate/e/deleteObject', {'id': sid_}, bea)
    for s in (0, 1):
        check(f'sign_gone_s{s}', bool(until(lambda: not held(s, sid_), 30, 2)))
        check(f'taken_down_logged_s{s}', f'SIGNS taken down {sid_}' in log(s))
    after = [signs(s) for s in (0, 1)]
    report['after'] = [dict(own=a['own'], net=a['net'], count=len(a['signs'])) for a in after]
    check('own_signs_untouched', all(a['own'] == b['own'] for a, b in zip(after, before)))
    report['lines_s0'] = [l for l in log(0).splitlines() if l.startswith('SIGNS')][-12:]
    report['lines_s1'] = [l for l in log(1).splitlines() if l.startswith('SIGNS')][-12:]
    check('no_refusals', not any('SIGNS refused' in log(s) or 'SIGNS unavailable' in log(s) for s in (0, 1)))
    check('alive', ds(0, 'alive') == 'True' and ds(1, 'alive') == 'True')
except SystemExit: ok = False
except Exception as error:
    import traceback; ok = False; report['error'] = traceback.format_exc()[-600:]
finally:
    runtime.cleanup(mods, originals, check)
    report['pass'] = ok; report['seconds'] = round(time.time() - t0)
    print(json.dumps(report, indent=1, ensure_ascii=False)); sys.exit(0 if ok else 1)
