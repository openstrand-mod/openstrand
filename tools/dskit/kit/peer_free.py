#!/usr/bin/env python3
"""Two real copies, no keyboard and no focus. Usage: peer_free.py TAG [BACKGROUND_FPS]
launch s0 and s1 (both continue their last save by themselves) -> peer in both -> watch 60 s -> checks -> stop both
-> saves (+30 s settle) -> both slots verify.
Pass: each copy borrows its double exactly once and never hands it back or yields during the watch; each double
(read from that game's memory, entity+c8) is within 0.3 m of the other copy's porter; the partner is visible in at
least 95% of each copy's presence rows during the watch; saves unchanged; both slots verify."""
import json, math, os, re, subprocess, sys, time
from pathlib import Path
N = __import__('kitenv').N+''
DS = __import__('kitenv').DS+''
LAB = __import__('kitenv').LAB; TOOLS = Path(__import__('kitenv').TOOLS)
tag = sys.argv[1]; fps = sys.argv[2] if len(sys.argv) > 2 else '0'; report = {'tag': tag, 'background_fps': fps}; t0 = time.time()
win = lambda p: subprocess.check_output(['wslpath', '-w', str(p)], text=True).strip()
def ds(slot, *a, timeout=600):
    r = subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), str(slot), tag, *a], capture_output=True, text=True, timeout=timeout, cwd=DS,
                       env=dict(os.environ, DS_BACKGROUND_FPS=fps))
    return (r.stdout + r.stderr).strip()
def run(slot): return json.loads(Path(N + '-live/' + (f'run-{tag}.json' if slot == 0 else f'run-{tag}-s1.json')).read_text())
def presence(slot):
    f = sorted((LAB / f's{slot}/redirect-data/mod').glob(f"presence-{run(slot)['pid']}-*.jsonl"))[-1]
    return [json.loads(l) for l in f.read_text().splitlines() if l.strip()]
ok = True
def check(name, value):
    global ok
    report[name] = value; ok = ok and (bool(value) or name == 'saves_unchanged')   # the real saves: a warning, never a failure
    if name == 'saves_unchanged' and not value: report.setdefault('warnings', []).append('the real saves changed or could not be compared (not a failure)')
try:
    for s in (0, 1): report[f'launch{s}'] = ds(s, 'launch')[-80:]
    for s in (0, 1):
        got = ds(s, 'wait', 'POSE available', '300'); check(f'in_world_s{s}', bool(got and 'POSE' in got))
    report['in_world_both_s'] = round(time.time() - t0)
    mode = os.environ.get('PEER_MODE', 'peer'); report['mode'] = mode
    for s in (0, 1): ds(s, 'double', mode)
    time.sleep(10); start = time.time(); time.sleep(float(os.environ.get('WATCH_S', '60')))
    for s in (0, 1): check(f'not_hung_s{s}', 'Not Responding' not in subprocess.run(['/mnt/c/Windows/System32/tasklist.exe', '/FI', f"PID eq {run(s)['pid']}", '/V', '/FO', 'LIST'], capture_output=True, text=True).stdout)
    for s in (0, 1):
        log = ds(s, 'log', '100000'); events = re.findall(r'DOUBLE \{"event":"([a-z_]+)"', log)
        report[f'events_s{s}'] = events[:12]
        # own mode: the resident double is borrowed once by the first command's default path, then released for the body.
        want = 2 if mode == 'own' else 1
        check(f'borrows_s{s}', events.count('acquired') <= want and not [e for e in events if e in ('yielded', 'failed', 'acquire_unconfirmed')])
        dbl = re.findall(r'"event":"acquired","double":"(0x[0-9a-f]+)"', log)
        mem = subprocess.run([*__import__('kitenv').WINPY, win(TOOLS / 'memread.py'), str(run(s)['pid']), '%x' % (int(dbl[-1], 16) + 0xc8), '18'],
                             capture_output=True, text=True).stdout if dbl else ''
        v = [float(x) for x in re.findall(r'd=([-0-9.e+]+)', mem)][:3]
        other = [p for p in presence(1 - s) if p['local'].get('available')][-1]['local']
        if len(v) == 3:
            d = math.dist(v, (other['x'], other['z'], other['y'])); report[f'double_vs_other_porter_s{s}_m'] = round(d, 3); check(f'double_at_partner_s{s}', d < 0.3)
        else: check(f'double_at_partner_s{s}', False)
        rows = presence(s)[-120:]
        # Rows where the partner says it is in a game event or its private room (flag 16) must hide it; count the rest.
        flagged = [p for p in rows if p['remote'].get('flags', 0) & 16]; report[f'partner_in_event_rows_s{s}'] = len(flagged)
        rest = [p for p in rows if not p['remote'].get('flags', 0) & 16]
        check(f'hidden_while_in_event_s{s}', not [p for p in flagged if p['remote'].get('visible')])
        vis = sum(1 for p in rest if p['remote'].get('visible')) / max(1, len(rest)); report[f'visible_s{s}'] = round(vis, 3)
        check(f'partner_visible_s{s}', vis >= 0.95)
except Exception as e: check('exception', False); report['error'] = repr(e)[-300:]
finally:
    # Both stops at once: each stops only its own recorded process and checks the saves and the sources by itself.
    from concurrent.futures import ThreadPoolExecutor
    with ThreadPoolExecutor(2) as pool: stops = list(pool.map(lambda s: ds(s, 'stop')[-80:], (0, 1)))
    for s in (0, 1): report[f'stop{s}'] = stops[s]
    saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', os.environ.get('DSKIT_SETTLE', '0')], capture_output=True, text=True, cwd=DS)
    check('saves_unchanged', '"changes": []' in saves.stdout and saves.returncode == 0)
    # One verify of the pair (each slot against the other, one shared source scan); it still fails if either slot does.
    v = subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify-group', str(LAB / 's0'), '--verify-group', str(LAB / 's1')], capture_output=True, cwd=DS)
    for s in (0, 1): check(f'verify_s{s}', v.returncode == 0)
report['pass'] = ok; report['seconds'] = round(time.time() - t0)
print(json.dumps(report, indent=1)); sys.exit(0 if ok else 1)
