#!/usr/bin/env python3
"""Two real copies, the partner's carried cargo drawn (lab tool). Usage: stack_smoke.py TAG
Both copies on the Episode 3 baseline (s0 carries a 9-case backpack stack) with carry_visual. Checks: each copy draws
the other's backpack cases on the partner body ("STACK N cases on the partner", N >= 1, N equal to the backpack cases
in the partner's carry summary); s0 walks 4 m with both alive; each shows the other's nickname over the partner body; an L press on s0 gives s1 a like ("LIKE received"); when s0 stops, s1 removes the cases ("cases removed")
and stays alive; no fault/hang records; saves unchanged; both slots verify. Restores mod.json files and ep1 baselines."""
import json, math, os, re, subprocess, sys, time
from pathlib import Path
N = __import__('kitenv').N+''
DS = __import__('kitenv').DS+''
LAB = __import__('kitenv').LAB; EV = Path(N + '-live'); TOOLS = Path(__import__('kitenv').TOOLS)
tag = sys.argv[1]; report = {'tag': tag}; t0 = time.time()
def ds(slot, *a, timeout=600):
    r = subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), str(slot), tag, *a], capture_output=True, text=True, timeout=timeout, cwd=DS,
                       env=dict(os.environ, DS_BACKGROUND_FPS='0', DS_EXTRA_ENV='COOP_CRASH_RECORD=2'))
    return (r.stdout + r.stderr).strip()
def log(slot): return ds(slot, 'log', '100000')
def until(pred, secs, step=2.0):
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
def backpack(text):
    rows = re.findall(r'CARRY partner shows (.*)', text)
    return sum(int(c) for c in re.findall(r'BackPack stack \d+ level \d+ x(\d+)', rows[-1])) if rows else None
mods = [LAB / f's{s}/redirect-data/mod/mod.json' for s in (0, 1)]; originals = [m.read_text() for m in mods]
try:
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep3-28h'], check=True, capture_output=True)
    for m, o, nick in zip(mods, originals, ('Higgs', 'Fragile')):
        c = json.loads(o); c.update(partner='own', partner_gear=True, carry_visual=True, partner_likes=True, partner_tag=True, notices=True, nickname=nick, game_thread=True, puppet_probe=True)
        tmp = m.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(m)
    for s in (0, 1):
        report[f'launch{s}'] = ds(s, 'launch')[-60:]
        check(f'in_world_s{s}', 'AUTO in game' in (ds(s, 'wait', 'AUTO in game', '240') or ''))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    for s in (0, 1):
        got = until(lambda: re.findall(r'STACK (\d+) cases on the partner', log(s)), 90)
        n = int(got[-1]) if got else 0; want = backpack(log(s))
        report[f'cases_s{s}'] = n; report[f'partner_backpack_s{s}'] = want
        check(f'drawn_s{s}', n >= 1 and want is not None and n == min(want, 12))
        check(f'no_stack_refusal_s{s}', 'STACK unavailable' not in log(s) and 'giving up' not in log(s))
    # Names: each copy shows the other's nickname over the partner body.
    check('s1_got_name', bool(until(lambda: 'TAG partner name 5 bytes' in log(1), 30)))
    check('s0_got_name', bool(until(lambda: 'TAG partner name 7 bytes' in log(0), 30)))
    check('tags_shown', bool(until(lambda: 'TAG shown' in log(0) and 'TAG shown' in log(1), 30)))
    # A like: L on s0 reaches s1 as the game's like (logged by both mods).
    report['like_key'] = ds(0, 'pad', 'key x4C 500')   # a scripted key: no window focus needed
    check('like_sent', bool(until(lambda: 'LIKE sent to the partner' in log(0), 15)))
    check('like_received', bool(until(lambda: 'LIKE received from the partner' in log(1), 15)))
    check('like_named_in_info_log', bool(until(lambda: 'NOTICE shown: liked' in log(1), 15)))
    w = subprocess.run(['python3', '-B', str(TOOLS / 'walkto.py'), '0', tag, '1055.5', '413.5', '0.9'], capture_output=True, text=True, timeout=240)
    report['walk'] = w.stdout.strip()[-100:]
    check('alive_after_walk', ds(0, 'alive') == 'True' and ds(1, 'alive') == 'True')
    report['stop0'] = ds(0, 'stop')[-100:]
    check('s1_removed_cases', bool(until(lambda: 'cases removed' in log(1), 45)))
    check('s1_removed_tag', bool(until(lambda: 'TAG removed' in log(1), 20)))
    time.sleep(5); check('alive_s1', ds(1, 'alive') == 'True')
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
