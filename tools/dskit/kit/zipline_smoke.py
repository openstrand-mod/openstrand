#!/usr/bin/env python3
"""Own and two other builders' ziplines link both ways; deletion removes stale links.

Two group-play copies on openstrand-server, ep3-28h. State assertions use memory readers,
server responses and game-thread state reads. Authored game-free; live run pending.
Usage: zipline_smoke.py TAG [--dry|--plan].
"""
import json, os, re, shutil, subprocess, sys, time
from pathlib import Path
from feature_smoke import entry, Runtime
entry('zipline', __doc__, __file__)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
N = __import__('kitenv').N + ''; DS = __import__('kitenv').DS + ''; TOOLS = Path(__import__('kitenv').TOOLS); W = Path(__import__('kitenv').W)
LAB = __import__('kitenv').LAB; EV = Path(N + '-live'); PY = [*__import__('kitenv').WINPY]
base = sys.argv[1]; report = {'tag': base}; ok = True; t0 = time.time()
PORT = 47949; RPORT = 47950; KEY = 'zl' + re.sub(r'\W', '', base)
RUN = __import__('kitenv').run_dir(f'zl-{base}')
tag = base + 'a'
HERE = (1168.0, 560.0, 198.16)   # where the host stands in the Episode 3 save (livebuild_smoke's shelter spot)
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
ID, TYPE, OWNER, STATE, ONLINE, WORLD, AT, LEVEL, LINKS = range(9)
def ziplines(slot):
    r = subprocess.run(PY + [win(Path(__file__).with_name('zipline_records.py')), str(run(slot)['pid'])], capture_output=True, text=True, timeout=60)
    return json.loads(r.stdout)['ziplines'] if r.stdout.strip() else []
def http(method, path, body=None, token=''):
    code = ("import json,sys,urllib.request as u\nb=sys.argv[3].encode() if sys.argv[3] else None\nr=u.Request(sys.argv[2],data=b,method=sys.argv[1])\n"
            "sys.argv[4] and r.add_header('Authorization','Bearer '+sys.argv[4])\nprint(u.urlopen(r,timeout=5).read().decode())")
    r = subprocess.run(PY + ['-c', code, method, f'http://127.0.0.1:{PORT}/{KEY}{path}', json.dumps(body) if body is not None else '', token or ''], capture_output=True, text=True, timeout=20)
    return json.loads(r.stdout) if r.stdout.strip() else {}
runtime = Runtime('zipline', base, N, DS, TOOLS, W, LAB, RUN)
mods = [LAB / f's{s}/redirect-data/mod/mod.json' for s in (0, 1)]; originals = [m.read_text() for m in mods]
tokens = [None, None]; session = 0
ACCOUNTS = ('hostsam', 'visitsam')
def configure(i):
    global session
    c = runtime.config(originals[i]); session = session or c['session']
    c.update(server='127.0.0.1', session=session, game_thread=True, puppet_probe=True, partner_tag=True, others=32, relay=f'127.0.0.1:{RPORT}', relay_key=KEY, relay_mode='broadcast', player_id=201 + i,
             nickname=('Host Sam', 'Visiting Sam')[i], online_server=f'http://127.0.0.1:{PORT}/{KEY}/k/{ACCOUNTS[i]}/auth/ds', virtual_pad=True, player_map=True, strand_token=tokens[i],
             build_received=True, group_ziplines=True, group_enemies=True, strand_notices=True)
    t = mods[i].with_suffix('.tmp'); t.write_text(json.dumps(c)); t.replace(mods[i])
def launch(slot):
    report[f'launch{slot}-{tag}'] = ds(slot, 'launch')[-60:]
    return 'AUTO in game' in (ds(slot, 'wait', 'AUTO in game', '240') or '')
def obj(x, y, z):
    return {'x': 0, 'y': 0, 'm': 0, 't': 'z', 'px': int(x * 100), 'py': int(y * 100), 'pz': int(z * 100), 'rx': 0, 'ry': 0, 'rz': 0, 'exp': 2, 'q': 226, 'st': '', 'lp': 0}
def named(slot, oid): return [z for z in ziplines(slot) if z[ONLINE] == oid and z[STATE] == 2]
def linked(slot, a, b):   # both ways, in that game
    zs = {z[ONLINE]: z for z in ziplines(slot) if z[ONLINE]}
    return a in zs and b in zs and zs[a][STATE] == 2 and zs[b][STATE] == 2 and b in zs[a][LINKS] and a in zs[b][LINKS]
def checkline(slot):
    lines = re.findall(r'^ZIPLINES \d+ here [^\n]*', log(slot), re.M); return lines[-1] if lines else ''
try:
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep3-28h'], check=True, capture_output=True)
    RUN.mkdir(parents=True, exist_ok=True); shutil.copy(W / 'world/build/openstrand-server.exe', RUN / 'openstrand-server.exe')
    runtime.spawn(['./openstrand-server.exe', '--port', str(PORT), '--data', 'world.json', '--log', 'events.log', '--prefix', KEY, '--relay-port', str(RPORT), '--relay-key', KEY, '--name', 'Lines', '--policy', 'friends'],
                     cwd=RUN, stdin=subprocess.DEVNULL, stdout=open(RUN / 'server.out', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
    check('server_listening', bool(until(lambda: 'listening' in (RUN / 'server.out').read_text(), 15, .4)))
    sid = http('GET', '/coop/policy').get('server', '')
    for i, (who, shown) in enumerate(zip(ACCOUNTS, ('Host%20Sam', 'Visiting%20Sam'))):
        http('GET', f'/k/{who}/auth/ds?provider=steam&display_name={shown}&code=00'); tokens[i] = http('POST', '/coop/notice-token', {'player': who}).get('token')
    ann = http('GET', '/k/annsam/auth/ds?provider=steam&display_name=Ann&code=00').get('session', {}).get('token', '')
    bob = http('GET', '/k/bobsam/auth/ds?provider=steam&display_name=Bob&code=00').get('session', {}).get('token', '')
    check('tokens', all(tokens) and bool(ann) and bool(bob))
    tag = base + 'b'; configure(0); configure(1)
    for s in (1, 0): check(f'in_world_s{s}', launch(s))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    check('ziplines_on', bool(until(lambda: all('ZIPLINES on: links between' in log(s) for s in (0, 1)), 90)))
    time.sleep(20)   # the load pass settles
    # Two other players' ziplines, 24 m apart, built on the server while both play.
    za = http('POST', '/gate/e/createObject', obj(HERE[0] + 12, HERE[1], HERE[2]), ann).get('id', '')
    zb = http('POST', '/gate/e/createObject', obj(HERE[0] - 12, HERE[1], HERE[2]), bob).get('id', '')
    report['ann_zipline'], report['bob_zipline'] = za, zb
    check('two_server_ziplines', bool(za) and bool(zb) and za != zb)
    if not za or not zb or za == zb: raise SystemExit
    for s in (0, 1):
        for name, oid in (('ann', za), ('bob', zb)):
            got = until(lambda: named(s, oid), 40, 2); report[f'{name}_s{s}'] = got
            check(f'{name}_stands_s{s}', bool(got) and len(got) == 1 and got[0][OWNER] == 2)
        check(f'others_linked_s{s}', bool(until(lambda: linked(s, za, zb), 20, 2)))
    # The host's own zipline: built at once, uploaded, standing in the visitor's game, linked to both in BOTH games.
    before = {z[ID] for z in ziplines(0)}
    def mine():
        n = [z for z in ziplines(0) if z[ID] not in before and z[OWNER] == 1 and z[STATE] == 2]; return n[0] if n else None
    own = None
    for request in ('5022', '6022'):
        ds(0, 'cmd', 'puppet.cargo', 'request', request); own = until(mine, 60)
        if own: report['request'] = request; break
    report['own'] = own; check('own_built', bool(own))
    if own:
        oid = until(lambda: (lambda n: n[0][ONLINE] if n else None)([z for z in ziplines(0) if z[ID] == own[ID] and z[ONLINE]]), 90); report['own_online'] = oid
        check('own_uploaded', bool(oid))
        if oid:
            got = until(lambda: named(1, oid), 40, 2); report['own_s1'] = got; check('own_reaches_s1', bool(got) and len(got) == 1 and got[0][OWNER] == 2)
            for s in (0, 1):
                check(f'own_linked_ann_s{s}', bool(until(lambda: linked(s, oid, za), 30, 2)))
                check(f'own_linked_bob_s{s}', bool(until(lambda: linked(s, oid, zb), 30, 2)))
    # The mod's check agrees (after the repair it may have made): nothing missing, nothing linked to what does not stand.
    for s in (0, 1):
        line = until(lambda: (lambda l: l if re.search(r'\), 0 missing, 0 to ziplines not standing$', l) else None)(checkline(s)), 30, 3); report[f'check_s{s}'] = checkline(s)
        check(f'check_clean_s{s}', bool(line))
        ds(s, 'cmd', 'puppet.zipline', 'links')
    time.sleep(6)
    for s in (0, 1): report[f'dump_s{s}'] = [l for l in log(s).splitlines() if l.startswith(('ZIPLINE ', 'ZIPLINES'))][-12:]
    # Ann takes hers down: gone from both games, out of every list; the host's and Bob's stay linked.
    if za:
        http('POST', '/gate/e/deleteObject', {'id': za}, ann)
        for s in (0, 1):
            check(f'ann_gone_s{s}', bool(until(lambda: not named(s, za), 40, 2)))
            check(f'ann_unlisted_s{s}', bool(until(lambda: not any(za in z[LINKS] for z in ziplines(s)), 20, 2)))
            if report.get('own_online'): check(f'own_bob_still_linked_s{s}', linked(s, report['own_online'], zb))
    report['manual'] = 'riding across: stand at the host zipline in s1 (visitor), aim at Bob\'s and ride; then the reverse in s0'
    report['repairs'] = {s: re.findall(r'^ZIPLINES repaired[^\n]*', log(s), re.M)[-4:] for s in (0, 1)}
    check('alive', ds(0, 'alive') == 'True' and ds(1, 'alive') == 'True')
except SystemExit: ok = False
except Exception as error:
    import traceback; ok = False; report['error'] = traceback.format_exc()[-600:]
finally:
    runtime.cleanup(mods, originals, check)
    report['pass'] = ok; report['seconds'] = round(time.time() - t0)
    print(json.dumps(report, indent=1, ensure_ascii=False)); sys.exit(0 if ok else 1)
