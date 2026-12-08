#!/usr/bin/env python3
"""Played gestures reach the visitor body with matching animation controls and end.

Two group-play copies on openstrand-server, ep3-28h. State assertions use memory readers,
server responses and game-thread state reads. Usage: gestures_smoke.py TAG [--dry|--plan].
"""
import json, os, re, shutil, subprocess, sys, time
from pathlib import Path
from feature_smoke import entry, Runtime
entry('gestures', __doc__, __file__)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
N = __import__('kitenv').N + ''; DS = __import__('kitenv').DS + ''; TOOLS = Path(__import__('kitenv').TOOLS); W = Path(__import__('kitenv').W)
LAB = __import__('kitenv').LAB; EV = Path(N + '-live'); PY = list(__import__('kitenv').WINPY)
base = sys.argv[1]; report = {'tag': base}; ok = True; t0 = time.time()
PORT = 47941; RPORT = 47942; KEY = 'gs' + re.sub(r'\W', '', base)
RUN = __import__('kitenv').run_dir(f'gs-{base}')
tag = base + 'a'
def check(name, value):
    global ok
    report[name] = value if isinstance(value, (bool, int, float, str, list, dict)) else bool(value); ok = ok and bool(value)
def ds(slot, *a, timeout=600):
    return runtime.ds(slot, tag, *a, timeout=timeout)
def until(pred, secs, step=1):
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
            "sys.argv[4] and r.add_header('Authorization','Bearer '+sys.argv[4])\nprint(u.urlopen(r,timeout=5).read().decode())")
    r = subprocess.run(PY + ['-c', code, method, f'http://127.0.0.1:{PORT}/{KEY}{path}', json.dumps(body) if body is not None else '', token or ''], capture_output=True, text=True, timeout=20)
    return json.loads(r.stdout) if r.stdout.strip() else {}
def controls(slot, entity):
    return runtime.reader(slot, 'groupstate.py', 'animation', entity)
runtime = Runtime('gestures', base, N, DS, TOOLS, W, LAB, RUN)
mods = [LAB / f's{s}/redirect-data/mod/mod.json' for s in (0, 1)]; originals = [m.read_text() for m in mods]
tokens = [None, None]; session = 0
ACCOUNTS = ('hostsam', 'visitsam')
def configure(i):
    global session
    c = runtime.config(originals[i]); session = session or c['session']
    c.update(server='127.0.0.1', session=session, game_thread=True, puppet_probe=True, partner_tag=True, others=32, relay=f'127.0.0.1:{RPORT}', relay_key=KEY, relay_mode='broadcast', player_id=201 + i,
             nickname=('Host Sam', 'Visiting Sam')[i], online_server=f'http://127.0.0.1:{PORT}/{KEY}/k/{ACCOUNTS[i]}/auth/ds', virtual_pad=True,
             partner_animation=True, gestures=True)   # no strand_token: gestures go over the relay, and the mod refuses a token no feature uses
    t = mods[i].with_suffix('.tmp'); t.write_text(json.dumps(c)); t.replace(mods[i])
def launch(slot):
    report[f'launch{slot}-{tag}'] = ds(slot, 'launch')[-60:]
    return 'AUTO in game' in (ds(slot, 'wait', 'AUTO in game', '240') or '')
def lines(slot, prefix): return [l for l in log(slot).splitlines() if l.startswith(prefix)]
try:
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep3-28h'], check=True, capture_output=True)
    RUN.mkdir(parents=True, exist_ok=True); shutil.copy(W / 'world/build/openstrand-server.exe', RUN / 'openstrand-server.exe')
    runtime.spawn(['./openstrand-server.exe', '--port', str(PORT), '--data', 'world.json', '--log', 'events.log', '--prefix', KEY, '--relay-port', str(RPORT), '--relay-key', KEY, '--name', 'Camp', '--policy', 'friends'],
                     cwd=RUN, stdin=subprocess.DEVNULL, stdout=open(RUN / 'server.out', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
    check('server_listening', bool(until(lambda: 'listening' in (RUN / 'server.out').read_text(), 15, .4)))
    for i, (who, shown) in enumerate(zip(ACCOUNTS, ('Host%20Sam', 'Visiting%20Sam'))):
        http('GET', f'/k/{who}/auth/ds?provider=steam&display_name={shown}&code=00'); tokens[i] = http('POST', '/coop/notice-token', {'player': who}).get('token')
    tag = base + 'b'; configure(0); configure(1)
    for s in (1, 0): check(f'in_world_s{s}', launch(s))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    check('gestures_on', bool(until(lambda: all('GESTURES on: NumPad 1-5' in log(s) for s in (0, 1)), 60)))
    check('messages_found', bool(until(lambda: "GESTURES the game's gesture messages found" in log(0), 60)))
    report['unavailable'] = [l for l in lines(0, 'GESTURES unavailable')][-2:]
    check('bodies_shown', bool(until(lambda: re.search(r'^OTHERS near \d+ connected 1 bodies made 1 shown 1', log(1), re.M), 60, 3)))
    time.sleep(10)
    porter = runtime.reader(0, 'groupstate.py', 'porter'); report['porter'] = porter
    report['gestures'] = []
    for k in range(1, 6):
        g = {'key': k}; seen_before = len(lines(1, 'GESTURE seen from'))
        ds(0, 'pad', f'key x{0x60 + k:02x} 250', 'wait 300')
        g['asked'] = bool(until(lambda: f'GESTURE {k} asked' in log(0), 10))
        verdict = until(lambda: next((l for l in lines(0, f'GESTURE {k} ') if ' played after ' in l or ' not played ' in l), None), 10)
        g['verdict'] = verdict or ''; g['played'] = bool(verdict and ' played after ' in verdict)
        g['refused'] = [l for l in lines(0, f'GESTURE {k} refused')][-1:]
        if g['played']:
            want = re.search(r'InGameGesture_Type (-?[\d.e+-]+)', verdict).group(1)
            seen = until(lambda: lines(1, 'GESTURE seen from')[seen_before:] or None, 10)
            g['seen'] = seen[-1] if seen else ''
            g['seen_ok'] = bool(seen and 'from Host Sam' in seen[-1] and f'InGameGesture_Type {want}' in seen[-1])
            body = re.search(r'\(body 0x([0-9a-f]+)\)', g['seen'] or '')
            if body:
                rows = controls(1, body.group(1)); g['body'] = body.group(1)
                g['body_on'] = rows.get('Is_InGameGesture', (0, 0, 0))[2]; g['body_type'] = rows.get('InGameGesture_Type', (0, -1, 0))[1]
                g['body_ok'] = g['body_on'] == 1 and abs(g['body_type'] - float(want)) < 0.01
            if porter:
                rows = controls(0, porter); g['porter_on'] = rows.get('Is_InGameGesture', (0, 0, 0))[2]; g['porter_type'] = rows.get('InGameGesture_Type', (0, -1, 0))[1]

        # It ends: by itself within 16 s, or when the host walks.
        def over():
            if porter: return controls(0, porter).get('Is_InGameGesture', (0, 0, 1))[2] == 0
            return True
        ended = until(over, 16, 2)
        if not ended: ds(0, 'pad', 'key W 1500', 'wait 300'); ended = until(over, 6, 1); g['needed_walk'] = True
        g['ended'] = bool(ended)
        if g.get('body'): g['body_ended'] = bool(until(lambda: controls(1, g['body']).get('Is_InGameGesture', (0, 0, 1))[2] == 0, 8, 1))
        report['gestures'].append(g)
        time.sleep(3)
    first = report['gestures'][0]
    check('gesture1_asked', first['asked'])
    check('some_gesture_played', any(g['played'] for g in report['gestures']))
    check('played_seen_on_visitor', all(g.get('seen_ok') for g in report['gestures'] if g['played']))
    check('played_on_body', all(g.get('body_ok') for g in report['gestures'] if g['played']))
    check('every_gesture_ended', all(g['ended'] for g in report['gestures']))
    check('every_body_gesture_ended', all(g.get('body_ended', False) for g in report['gestures'] if g['played']))
    # The pace: two presses within 2 s, one asked.
    asked_before = len(lines(0, 'GESTURE 1 asked'))
    ds(0, 'pad', 'key x61 200', 'wait 1100', 'key x61 200', 'wait 300')
    time.sleep(3)
    check('paced', len(lines(0, 'GESTURE 1 asked')) - asked_before == 1 and any('refused:' in line for line in lines(0, 'GESTURE 1 ')[-3:]))
    check('visitor_pressed_nothing', not any(' asked (' in l for l in lines(1, 'GESTURE ')))
    report['lines_s0'] = lines(0, 'GESTURE')[-14:]; report['lines_s1'] = lines(1, 'GESTURE')[-8:]
    check('alive', ds(0, 'alive') == 'True' and ds(1, 'alive') == 'True')
except SystemExit: ok = False
except Exception as error:
    import traceback; ok = False; report['error'] = traceback.format_exc()[-600:]
finally:
    runtime.cleanup(mods, originals, check)
    report['pass'] = ok; report['seconds'] = round(time.time() - t0)
    print(json.dumps(report, indent=1, ensure_ascii=False)); sys.exit(0 if ok else 1)
