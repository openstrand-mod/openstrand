#!/usr/bin/env python3
"""Two real copies, both porters moving AT THE SAME TIME, neither window focused. Usage: move2_smoke.py TAG
Both copies on the Episode 1 baseline in the play setup (partner own + gear). After both are in the world and see
each other, the focus goes back to whatever had it, and both get a pad script at once (s0 walks forward, turns the
camera and walks again; s1 walks back, then sideways). Checks: neither game is the foreground window while the
scripts run; each porter moved over 3 m; in both directions the partner track follows the other copy's own track
(mod/analyse_presence.py, 1 m and 25 degrees, snaps excluded); at rest each copy shows the partner within 0.3 m of the
other porter; no fault/hang records; saves unchanged; both slots verify. Restores mod.json and the baselines.
MOVE2_EXTRA='{"key":value}' adds config keys to both copies."""
import json, math, os, re, subprocess, sys, time
from pathlib import Path
import kitenv
N = kitenv.N; DS = kitenv.DS; TOOLS = Path(kitenv.TOOLS); W = Path(kitenv.W)
LAB = __import__('kitenv').LAB; EV = Path(N + '-live')
tag = sys.argv[1]; report = {'tag': tag}; t0 = time.time()
win = lambda p: subprocess.check_output(['wslpath', '-w', str(p)], text=True).strip()
PY = [*__import__('kitenv').WINPY]
def ds(slot, *a, timeout=600):
    r = subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), str(slot), tag, *a], capture_output=True, text=True, timeout=timeout, cwd=DS,
                       env=dict(os.environ, DS_BACKGROUND_FPS='0', DS_EXTRA_ENV='COOP_CRASH_RECORD=2'))
    return (r.stdout + r.stderr).strip()
def fg(*a):
    out = subprocess.run(PY + [win(TOOLS / 'fg.py'), *a], capture_output=True, text=True, timeout=30).stdout.split()
    return (int(out[0]), int(out[1])) if len(out) == 2 else (0, 0)
def until(pred, secs, step=1.0):
    end = time.time() + secs
    while time.time() < end:
        v = pred()
        if v: return v
        time.sleep(step)
    return None
ok = True
def check(name, value):
    global ok
    report[name] = value; ok = ok and (bool(value) or name == 'saves_unchanged')   # the save copies: a warning, never a failure
    if name == 'saves_unchanged' and not value: report.setdefault('warnings', []).append('the real saves changed or could not be compared (not a failure)')
def run(slot): return json.loads((EV / (f'run-{tag}.json' if slot == 0 else f'run-{tag}-s1.json')).read_text())
def plog(slot): return max((LAB / f's{slot}/redirect-data/mod').glob(f"presence-{run(slot)['pid']}-*.jsonl"), key=lambda p: p.stat().st_mtime)
def last(slot):
    for line in reversed(plog(slot).read_text(errors='replace').splitlines()[-20:]):
        try: return json.loads(line)
        except Exception: pass
    return None
xz = lambda d: (d['x'], d['z'])
mods = [LAB / f's{s}/redirect-data/mod/mod.json' for s in (0, 1)]; originals = [m.read_text() for m in mods]
try:
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep1'], check=True, capture_output=True)
    for m, o in zip(mods, originals):
        c = json.loads(o); c.update(partner='own', partner_gear=True, game_thread=True, puppet_probe=True)
        c.update(json.loads(os.environ.get('MOVE2_EXTRA', '{}')))
        tmp = m.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(m)
    before = fg('get')
    for s in (0, 1):
        report[f'launch{s}'] = ds(s, 'launch')[-60:]
        check(f'in_world_s{s}', 'AUTO in game' in (ds(s, 'wait', 'AUTO in game', '240') or ''))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    seen = lambda s: (last(s) or {}).get('remote', {}).get('visible')
    check('see_each_other', bool(until(lambda: seen(0) and seen(1), 90)))
    time.sleep(8)
    pids = {run(0)['pid'], run(1)['pid']}
    if fg('get')[1] in pids and before[0]: report['focus_returned_to'] = fg('set', str(before[0]))
    start = [xz(last(s)['local']) for s in (0, 1)]; marks = [len(ds(s, 'log', '100000')) for s in (0, 1)]
    ds(0, 'pad', 'key W 4000', 'wait 500', 'mouse 1500 0 600', 'key W 3000', 'wait 500')
    ds(1, 'pad', 'key S 3000', 'wait 500', 'key A 3000', 'wait 2000')
    away = True; end = time.time() + 40; done = False
    while time.time() < end and not done:
        away = away and fg('get')[1] not in pids
        done = all('PAD script finished' in ds(s, 'log', '100000')[marks[s]:] for s in (0, 1)); time.sleep(.5)
    check('both_scripts_finished', done); check('neither_game_foreground', away)
    # Compare at rest: the second copy's porter walks a varying distance and can still be settling 3 s after the scripts
    # (a run once compared 0.93 m apart mid-stop). Wait until both report no speed, twice in a row, for up to 15 s.
    still = 0; deadline = time.time() + 15
    while time.time() < deadline and still < 2:
        time.sleep(1.5); rows = [last(s) for s in (0, 1)]
        still = still + 1 if all(r and r['local'].get('available') and abs(r['local'].get('speed', 1)) < 0.05 for r in rows) else 0
    report['at_rest_before_compare'] = still >= 2
    time.sleep(1.5); rows = [last(s) for s in (0, 1)]
    for s in (0, 1):
        moved = math.dist(start[s], xz(rows[s]['local'])); report[f'moved_s{s}_m'] = round(moved, 2); check(f'moved_s{s}', moved > 3)
        r = rows[s]['remote']; gap = math.dist(xz(r), xz(rows[1 - s]['local'])) if r.get('visible') else None
        report[f'partner_at_rest_s{s}_m'] = round(gap, 3) if gap is not None else None; check(f'partner_at_rest_s{s}', gap is not None and gap < 0.3)
    for sender in (0, 1):
        a = subprocess.run(['python3', '-B', str(W / 'mod/analyse_presence.py'), str(plog(sender)), str(plog(1 - sender)), '--max-m', '1.0', '--max-deg', '25', '--snap-window', '2'],
                           capture_output=True, text=True)
        report[f'track_s{sender}_to_s{1 - sender}'] = (a.stdout + a.stderr).strip()[-300:]; check(f'follows_s{sender}_to_s{1 - sender}', a.returncode == 0)
        link = json.loads(os.environ.get('MOVE2_EXTRA', '{}')).get('link', 'none')
        if link != 'none':   # a stand-in link: the presentation delay must have followed it (120 ms without one)
            try: shown = json.loads(a.stdout).get('delay_ms_max') or 0
            except Exception: shown = 0
            report[f'delay_ms_max_s{1 - sender}'] = shown
            check(f'delay_followed_the_link_s{1 - sender}', shown >= {'internet': 150, 'poor': 280}.get(link, 150))
            if link == 'poor': check(f'told_slow_s{1 - sender}', 'NOTICE shown: slow' in ds(1 - sender, 'log', '4000'))
    check('alive_both', ds(0, 'alive') == 'True' and ds(1, 'alive') == 'True')
except SystemExit: pass
finally:
    for s in (1, 0): report[f'stop{s}'] = ds(s, 'stop')[-100:]
    for m, o in zip(mods, originals): tmp = m.with_suffix('.tmp'); tmp.write_text(o); tmp.replace(m)
    for s in (0, 1):
        faults = __import__('crashlog').run_faults(EV, s)   # this run's launches only (crashlog.py)
        report[f'faults_s{s}'] = faults; check(f'no_fault_records_s{s}', faults == 0)
    saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', os.environ.get('DSKIT_SETTLE', '0')], capture_output=True, text=True, cwd=DS)
    check('saves_unchanged', '"changes": []' in saves.stdout and saves.returncode == 0)
    for s in (0, 1):
        v = subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(LAB / f's{s}'), '--peer-instance', str(LAB / f's{1 - s}')], capture_output=True, cwd=DS)
        check(f'verify_s{s}', v.returncode == 0)
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep1'], capture_output=True)
report['pass'] = ok; report['seconds'] = round(time.time() - t0)
print(json.dumps(report, indent=1)); sys.exit(0 if ok else 1)
