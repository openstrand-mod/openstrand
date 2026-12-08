#!/usr/bin/env python3
"""One copy: which of the two status pairs is stamina and which is blood (lab tool). Usage: vitals_smoke.py TAG
The porter is taken to open ground. The two pairs are read once a second: standing for 5 s, sprinting for 12 s
(W+SHIFT), resting for 8 s, then after a drop from 12 m (`puppet.ride place` above the ground: the fall hurts).
Recorded: every row. Checks: the reader answers throughout; one pair falls in the sprint (stamina); a pair falls at the
drop (blood). Which is which is the result, in `sprint_fell` and `drop_fell`. No fault record; saves unchanged."""
import json, os, re, subprocess, sys, time
from pathlib import Path
import kitenv
N = kitenv.N; DS = kitenv.DS; TOOLS = Path(kitenv.TOOLS); W = Path(kitenv.W)
LAB = __import__('kitenv').LAB; EV = Path(N + '-live')
PARTNER = Path(os.environ.get('PARTNER_EXE', str(W / 'mod/build/coop-partner.exe')))
tag = sys.argv[1]; report = {'tag': tag}; t0 = time.time()
win = lambda p: subprocess.check_output(['wslpath', '-w', str(p)], text=True).strip()
PY = [*__import__('kitenv').WINPY]
def ds(*a, timeout=600):
    r = subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), '0', tag, *a], capture_output=True, text=True, timeout=timeout, cwd=DS,
                       env=dict(os.environ, DS_BACKGROUND_FPS='0', DS_EXTRA_ENV='COOP_CRASH_RECORD=2'))
    return (r.stdout + r.stderr).strip()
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
run = lambda: json.loads((EV / f'run-{tag}.json').read_text())
M = LAB / 's0/redirect-data/mod/mod.json'; original = M.read_text()
ROW = re.compile(r'SIGNAL test: scan count \S+, first pair ([\d.]+|unknown), second pair ([\d.]+|unknown)')
POS = re.compile(r'MULEPOS test: \d+ MULEs, porter at ([-\d.]+),([-\d.]+),([-\d.]+)')
log = lambda: ds('log', '300000')
def pairs():
    mark = len(log()); ds('cmd', 'puppet.ride', 'vitals')
    m = until(lambda: ROW.search(log()[mark:]), 6, 0.3)
    return tuple(None if g == 'unknown' else float(g) for g in m.groups()) if m else (None, None)
def sample(name, seconds):
    rows = []
    end = time.time() + seconds
    while time.time() < end: rows.append(pairs()); time.sleep(0.6)
    report[name] = rows; return rows
try:
    subprocess.run(['python3', str(TOOLS / 'savebase.py'), 's0', 'ep3-28h'], check=True, capture_output=True)
    c = json.loads(original); c.update(game_thread=True, puppet_probe=True, partner_vitals=True, partner_shout=True, partner_scan='notice', share_enemies=True, share_enemy_positions=True, role='host')
    tmp = M.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(M)
    report['launch'] = ds('launch')[-60:]
    check('in_world', 'AUTO in game' in (ds('wait', 'AUTO in game', '240') or ''))
    if not report['in_world']: raise SystemExit
    time.sleep(8); ds('cmd', 'puppet.ride', 'on'); time.sleep(3); ds('cmd', 'puppet.ride', 'goto', '1145', '295', '165')
    check('in_the_open', bool(until(lambda: 'RIDE goto done' in log(), 60))); time.sleep(5)
    still = sample('standing', 5)
    check('reader_answers', bool(still) and all(a is not None and b is not None for a, b in still))
    ds('pad', 'key W+SHIFT 12000', 'wait 300'); time.sleep(1.5)
    sprint = sample('sprinting', 11); rest = sample('resting', 8)
    low = lambda rows, i: min((r[i] for r in rows if r[i] is not None), default=None)
    base = still[-1] if still else (None, None)
    fell = [i for i in (0, 1) if base[i] is not None and low(sprint, i) is not None and base[i] - low(sprint, i) > 0.03]
    report['sprint_fell'] = ['first', 'second'][fell[0]] if len(fell) == 1 else ('both' if fell else 'neither')
    check('one_pair_falls_in_the_sprint', len(fell) == 1)
    # The drop: where the porter stands now, 12 m up.
    mark = len(log()); ds('cmd', 'puppet.cargo', 'muleat', '1'); m = until(lambda: POS.search(log()[mark:]), 10, 0.3)
    before = pairs(); report['before_drop'] = before
    if m:
        x, y, z = map(float, m.groups()); report['dropped_from'] = [x, y, z + 12]
        ds('cmd', 'puppet.ride', 'place', f'{x:.2f}', f'{y:.2f}', f'{z + 12:.2f}', '0'); time.sleep(5)
    after = sample('after_drop', 6)
    hurt = [i for i in (0, 1) if before[i] is not None and low(after, i) is not None and before[i] - low(after, i) > 0.03]
    report['drop_fell'] = ['first', 'second'][hurt[0]] if len(hurt) == 1 else ('both' if hurt else 'neither')
    check('a_pair_falls_at_the_drop', bool(hurt))
    check('alive', ds('alive') == 'True')
except SystemExit: pass
finally:
    report['stop'] = ds('stop')[-100:]
    tmp = M.with_suffix('.tmp'); tmp.write_text(original); tmp.replace(M)
    faults = __import__('crashlog').run_faults(EV, 0)   # this run's launches only (crashlog.py)
    report['fault_records'] = faults; check('no_fault_records', faults == 0)
    saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', os.environ.get('DSKIT_SETTLE', '0')], capture_output=True, text=True, cwd=DS)
    check('saves_unchanged', '"changes": []' in saves.stdout and saves.returncode == 0)
    subprocess.run(['python3', str(TOOLS / 'savebase.py'), 's0', 'ep1'], capture_output=True)
report['pass'] = ok; report['seconds'] = round(time.time() - t0)
print(json.dumps(report, indent=1)); sys.exit(0 if ok else 1)
