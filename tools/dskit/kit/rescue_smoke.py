#!/usr/bin/env python3
"""A caught porter gains blood, the donor pays, and a second transfusion is refused.

Two group-play copies on openstrand-server, ep3-28h. State assertions use memory readers,
server responses and game-thread state reads. Authored game-free; live run pending.
Usage: rescue_smoke.py TAG [--dry|--plan].
"""
import json, os, re, shutil, subprocess, sys, time
from pathlib import Path
from feature_smoke import entry, Runtime
entry('rescue', __doc__, __file__)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
N = __import__('kitenv').N + ''; DS = __import__('kitenv').DS + ''; TOOLS = Path(__import__('kitenv').TOOLS); W = Path(__import__('kitenv').W)
LAB = __import__('kitenv').LAB; EV = Path(N + '-live'); PY = [*__import__('kitenv').WINPY]
base = sys.argv[1]; report = {'tag': base}; ok = True; t0 = time.time()
PORT = 47941; RPORT = 47942; KEY = 'rs' + re.sub(r'\W', '', base)
RUN = __import__('kitenv').run_dir(f'rs-{base}')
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
def place(slot):
    """The porter's own place from the mod's presence file: (x, z, y) in puppet.ride goto's order, or None."""
    try:
        r = run(slot); f = LAB / f's{slot}/redirect-data/mod' / f"presence-{r['pid']}-{r['created']:016x}.jsonl"
        with open(f, 'rb') as h:
            h.seek(0, 2); h.seek(max(0, h.tell() - 4096)); last = h.read().decode(errors='replace').strip().splitlines()[-1]
        l = json.loads(last)['local']
        return (l['x'], l['z'], l['y']) if l.get('available') else None
    except Exception: return None


def shadow():
    """s1 stands 2 m beside s0 (the catch lasted less than s1's trip to him; with s1 beside him N is at once)."""
    q = place(0)
    if q: ds(1, 'cmd', 'puppet.ride', 'goto', f'{q[0] + 2:.2f}', f'{q[1]:.2f}', f'{q[2]:.2f}')
    return q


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
def bt(slot):
    return subprocess.run(PY + [win(TOOLS / 'bt.py'), str(run(slot)['pid'])], capture_output=True, text=True, errors='replace', timeout=90).stdout
runtime = Runtime('rescue', base, N, DS, TOOLS, W, LAB, RUN)
mods = [LAB / f's{s}/redirect-data/mod/mod.json' for s in (0, 1)]; originals = [m.read_text() for m in mods]
tokens = [None, None]; session = 0
ACCOUNTS = ('hostsam', 'visitsam')
def configure(i):
    global session
    c = runtime.config(originals[i]); session = session or c['session']
    c.update(server='127.0.0.1', session=session, game_thread=True, puppet_probe=True, partner_tag=True, others=32, relay=f'127.0.0.1:{RPORT}', relay_key=KEY, relay_mode='broadcast', player_id=201 + i,
             nickname=('Host Sam', 'Visiting Sam')[i], online_server=f'http://127.0.0.1:{PORT}/{KEY}/k/{ACCOUNTS[i]}/auth/ds', virtual_pad=True, strand_token=tokens[i],
             group_rescue=True, strand_notices=True)
    t = mods[i].with_suffix('.tmp'); t.write_text(json.dumps(c)); t.replace(mods[i])
def launch(slot):
    report[f'launch{slot}-{tag}'] = ds(slot, 'launch')[-60:]
    return 'AUTO in game' in (ds(slot, 'wait', 'AUTO in game', '240') or '')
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
    check('rescue_on', bool(until(lambda: all('RESCUE on' in log(s) for s in (0, 1)), 60)))
    check('setter_found', bool(until(lambda: all('RESCUE blood setter found' in log(s) for s in (0, 1)), 90)))
    # Nobody needs help yet: N is refused and sends nothing.
    ds(1, 'pad', 'key N 250', 'wait 500')
    check('nobody_yet', bool(until(lambda: 'RESCUE not offered: nobody down or caught within 3 m' in log(1), 15)))
    # Both to the BT area; s0 makes rain and walks into the gazers (capture_smoke's loop).
    for s, at in ((0, ('668', '252', '175')), (1, ('674', '258', '175'))):
        ds(s, 'cmd', 'puppet.ride', 'on'); time.sleep(3); ds(s, 'cmd', 'puppet.ride', 'goto', *at)
    time.sleep(20); ds(0, 'cmd', 'puppet.cargo', 'rain', '900')
    check('area_active_s0', bool(until(lambda: re.search(r'active areas [1-9]', bt(0)), 90, 5)))
    # capture_smoke's loop, which caught a porter in about five minutes: standing (not seated, not crouched), walk to
    # one gazer after another. Caught is watched in the mod's VITALS line (a file read: each memory read starts a
    # Windows Python, and a run spent 662 s in those and in walkto's presence lookups, 3 walks of 3 m), and the
    # memory reader's view of it is reported.
    def stand():   # C stands a seated porter up and makes a standing one crouch (README): only when needed
        rest = re.findall(r'^REST this porter (.*)$', log(0), re.M)
        if rest and 'sits down' in rest[-1]: ds(0, 'keys', 'tap:43', 'wait:1500')
        if re.findall(r'^VITALS known=1 dead=\d caught=\d crouch=(\d)', log(0), re.M)[-1:] == ['1']: ds(0, 'keys', 'tap:43', 'wait:800')
    # Full blood cannot rise: lower s0's (ui_game.py, as the signals smoke lowers stamina) so a transfusion shows.
    subprocess.run(PY + [win(TOOLS / 'ui_game.py'), str(run(0)['pid']), 'set', 'blood', '400'], capture_output=True, text=True, timeout=30)
    blood_low = runtime.reader(0, 'groupstate.py', 'blood'); report['blood_lowered_s0'] = blood_low
    stand()
    caught = lambda: re.search(r'VITALS known=1 dead=0 caught=1', log(0))
    end = time.time() + int(os.environ.get('RESCUE_CATCH_SECONDS', '600')); visited = set(); got = None; walks = []
    while time.time() < end and not got:
        g = [tuple(map(float, m.groups())) for m in re.finditer(r'gazer \w+ lod 2 at (-?[\d.]+),(-?[\d.]+),(-?[\d.]+)', bt(0))]
        g = [p for p in g if (round(p[0]), round(p[1])) not in visited]
        if not g: visited.clear(); time.sleep(5); continue
        p = g[0]; visited.add((round(p[0]), round(p[1]))); stand()
        w = subprocess.Popen(['python3', '-B', str(TOOLS / 'walkto.py'), '0', tag, str(p[0]), str(p[1]), '0.8'], stdout=subprocess.PIPE, text=True)
        stop = time.time() + 120
        last_shadow = 0
        while w.poll() is None and time.time() < stop and not got:
            got = caught()
            if not got and time.time() - last_shadow > 3: shadow(); last_shadow = time.time()
            time.sleep(0.5)
        if w.poll() is None: w.kill()
        try: walks.append([round(p[0]), round(p[1]), (w.communicate(timeout=5)[0] or '').strip()[-120:]])
        except Exception: walks.append([round(p[0]), round(p[1]), ''])
        for _ in range(4):
            if got: break
            got = caught(); time.sleep(1.5)
    report['walks'] = walks[-12:]; report['caught_after_s'] = round(time.time() - t0)
    check('caught_s0', bool(got))
    if not got: raise SystemExit
    # s1 acts at once (caught at 285 s, but the memory readers and waits before N took longer than the catch
    # lasted, s0 was free then dead and s1 12 m away): N for where he is, next to him, N again, until offered.
    caught_at = time.monotonic(); near = None; offered = False; tries = 0
    while time.monotonic() - caught_at < 25 and not offered:
        tries += 1; mark = log(1).count('RESCUE nearest down or caught')
        if tries > 1: shadow(); time.sleep(0.3)
        ds(1, 'pad', 'key N 250', 'wait 300')
        offered = 'RESCUE blood offered to Host Sam' in log(1)
        if offered: break
        got_near = until(lambda: log(1).count('RESCUE nearest down or caught') > mark and re.findall(r'RESCUE nearest down or caught: .* at (-?[\d.]+),(-?[\d.]+),(-?[\d.]+)', log(1)), 4, 0.5)
        if got_near:
            near = got_near; x, y, z = map(float, near[-1]); ds(1, 'cmd', 'puppet.ride', 'goto', str(x + 1.5), str(y), str(z)); time.sleep(0.8)
    report['n_tries'] = tries; report['n_seconds'] = round(time.monotonic() - caught_at, 1)
    check('found_him', bool(near) or offered)
    offered_at = time.monotonic()
    check('offered', offered or bool(until(lambda: 'RESCUE blood offered to Host Sam' in log(1), 5, 1)))
    report['caught_in_memory_s0'] = runtime.reader(0, 'groupstate.py', 'vitals')
    report['blood_before'] = [blood_low, None]
    check('given_in_s0', bool(until(lambda: re.search(r'RESCUE blood from Visiting Sam: \d+%', log(0)), 20, 1)))
    check('paid_in_s1', bool(until(lambda: re.search(r"RESCUE blood given to Host Sam \(\d+%\), this porter's blood", log(1)), 20, 1)))
    # Never stacking: N again 4 s later (past s1's own 3 s), within s0's 10 s.
    paid_mark = log(1).count('RESCUE blood given to Host Sam')
    time.sleep(max(0, 4 - (time.monotonic() - offered_at)))
    check('second_within_window', time.monotonic() - offered_at < 9)
    ds(1, 'pad', 'key N 250', 'wait 500')
    check('second_refused', bool(until(lambda: 'refused: one transfusion every 10 s' in log(0), 15, 1)))
    check('second_not_paid', log(1).count('RESCUE blood given to Host Sam') == paid_mark)
    # State read from each game right after its write (the mod reads S+0xc0 back on the game thread).
    g = re.search(r'RESCUE blood from Visiting Sam: \d+% \(([\d.]+) -> ([\d.]+) of ([\d.]+), read back (\d+)\)', log(0))
    p = re.search(r"RESCUE blood given to Host Sam \(\d+%\), this porter's blood ([\d.]+) -> ([\d.]+) of ([\d.]+), read back (\d+)", log(1))
    report['blood_s0'] = g.groups() if g else None; report['blood_s1'] = p.groups() if p else None
    check('s0_blood_up', bool(g) and float(g.group(4)) > float(g.group(1)) and abs(float(g.group(4)) - float(g.group(2))) < 1)
    check('s1_blood_down', bool(p) and float(p.group(4)) < float(p.group(1)) and abs(float(p.group(4)) - float(p.group(2))) < 1)
    report['blood_after'] = [runtime.reader(s, 'groupstate.py', 'blood') for s in (0, 1)]
    # Memory gauges after the fact are reported, not judged: a caught porter's blood keeps changing, and the mod's own
    # read-back right after each write (s0_blood_up, s1_blood_down) is the state check.
    report['still_caught'] = runtime.reader(0, 'groupstate.py', 'vitals')

    # What happens next to s0: recorded, not judged.
    end = until(lambda: re.search(r'VITALS known=1 dead=(\d) caught=0', log(0).split('RESCUE blood from', 1)[-1]), 180, 3)
    report['after'] = end.group(0) if end else 'still caught after 180 s'
    report['lines_s0'] = [l for l in log(0).splitlines() if l.startswith(('RESCUE', 'VITALS'))][-12:]
    report['lines_s1'] = [l for l in log(1).splitlines() if l.startswith('RESCUE')][-12:]
    check('alive', ds(0, 'alive') == 'True' and ds(1, 'alive') == 'True')
except SystemExit: ok = False
except Exception:
    import traceback; ok = False; report['error'] = traceback.format_exc()[-600:]
finally:
    runtime.cleanup(mods, originals, check); report['ending'] = runtime.ending
    report['pass'] = ok; report['seconds'] = round(time.time() - t0)
    print(json.dumps(report, indent=1, ensure_ascii=False)); sys.exit(0 if ok else 1)
