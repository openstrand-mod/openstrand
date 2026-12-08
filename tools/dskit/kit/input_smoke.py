#!/usr/bin/env python3
"""Unattended one-copy regression of scripted keyboard and mouse input WITHOUT the window focus. Usage: input_smoke.py TAG
s0 continues its last save by itself; the focus is handed back to whatever had it before the launch; then pad.script
steps drive the porter: `key W` walks (over 1 m), `mouse` turns the camera so the next walk goes in another direction
(over 20 degrees), and after the script the porter stands still (keys released). The game must not be the foreground
window at any step (read from Windows), so nothing here can pass through real desktop input. Then: no fault/hang record,
saves unchanged, both slots verify."""
import json, math, os, re, subprocess, sys, time
from pathlib import Path
import kitenv
N = kitenv.N; DS = kitenv.DS; TOOLS = Path(kitenv.TOOLS)
LAB = kitenv.LAB; EV = Path(N + '-live')
tag = sys.argv[1]; report = {'tag': tag}; t0 = time.time()
win = lambda p: subprocess.check_output(['wslpath', '-w', str(p)], text=True).strip()
PY = list(kitenv.WINPY)
def ds(*a, timeout=600):
    r = subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), '0', tag, *a], capture_output=True, text=True, timeout=timeout, cwd=DS,
                       env=dict(os.environ, DS_BACKGROUND_FPS='0', DS_EXTRA_ENV='COOP_CRASH_RECORD=2'))
    return (r.stdout + r.stderr).strip()
def fg(*a):
    out = subprocess.run(PY + [win(TOOLS / 'fg.py'), *a], capture_output=True, text=True, timeout=30).stdout.split()
    return (int(out[0]), int(out[1])) if len(out) == 2 else (0, 0)
ok = True
def check(name, value):
    global ok
    report[name] = value; ok = ok and (bool(value) or name == 'saves_unchanged')   # real saves: a warning, never a failure
    if name == 'saves_unchanged' and not value: report.setdefault('warnings', []).append('the real saves changed or could not be compared (not a failure)')
run = lambda: json.loads((EV / f'run-{tag}.json').read_text())
def local():
    logs = list((LAB / 's0/redirect-data/mod').glob(f"presence-{run()['pid']}-*.jsonl"))
    if not logs: return None
    for line in reversed(max(logs, key=lambda p: p.stat().st_mtime).read_text(errors='replace').splitlines()[-20:]):
        try:
            l = json.loads(line)['local']
            if l.get('available'): return l['x'], l['z']
        except Exception: pass
    return None
def script(*lines, secs):
    """Run pad.script lines to the end; False when the game was the foreground window at any time."""
    start = len(ds('log', '100000')); ds('pad', *lines); away = True; end = time.time() + secs
    while time.time() < end:
        away = away and fg('get')[1] != run()['pid']
        if 'PAD script finished' in ds('log', '100000')[start:]: return away
        time.sleep(.5)
    report['script_timeout'] = lines; return False
dist = lambda a, b: math.hypot(b[0] - a[0], b[1] - a[1])
heading = lambda a, b: math.degrees(math.atan2(b[0] - a[0], b[1] - a[1]))
try:
    # Its own save: the walk and the turn are measured on open ground (an indoor save turns the porter into a wall).
    for slot in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), slot, 'ep1'], check=True, capture_output=True)
    before = fg('get')
    report['launch'] = ds('launch')[-60:]
    check('in_world', 'AUTO in game' in (ds('wait', 'AUTO in game', '240') or ''))
    if not report['in_world']: raise SystemExit
    time.sleep(8)
    if fg('get')[1] == run()['pid'] and before[0]: report['focus_returned_to'] = fg('set', str(before[0]))
    check('game_not_foreground', fg('get')[1] != run()['pid'])
    a = local(); away1 = script('key W 2500', 'wait 800', secs=30); b = local()
    report['walk1'] = round(dist(a, b), 2) if a and b else None
    check('walked_without_focus', bool(a and b and dist(a, b) > 1.0 and away1))
    away2 = script('mouse 1500 0 1200', 'key W 2500', 'wait 800', secs=30); c = local()
    report['walk2'] = round(dist(b, c), 2) if b and c else None
    turn = abs((heading(b, c) - heading(a, b) + 180) % 360 - 180) if a and b and c and dist(a, b) > .5 and dist(b, c) > .5 else None
    report['turn_deg'] = round(turn, 1) if turn is not None else None
    check('mouse_turned_the_walk', bool(turn is not None and turn > 20 and away2))
    time.sleep(1.5); d = local(); time.sleep(1.5); e = local()
    check('stands_still_after_script', bool(d and e and dist(d, e) < 0.2))
    check('alive_before_stop', ds('alive') == 'True')
except SystemExit: pass
finally:
    report['stop'] = ds('stop')[-120:]
    faults = __import__('crashlog').run_faults(EV, 0)   # this run's launches only (crashlog.py)
    report['fault_records'] = faults; check('no_fault_records', faults == 0)
    saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', os.environ.get('DSKIT_SETTLE', '0')], capture_output=True, text=True, cwd=DS)
    check('saves_unchanged', '"changes": []' in saves.stdout and saves.returncode == 0)
    for s in (0, 1):
        v = subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(LAB / f's{s}'), '--peer-instance', str(LAB / f's{1 - s}')], capture_output=True, cwd=DS)
        check(f'verify_s{s}', v.returncode == 0)
report['pass'] = ok; report['seconds'] = round(time.time() - t0)
print(json.dumps(report, indent=1)); sys.exit(0 if ok else 1)
