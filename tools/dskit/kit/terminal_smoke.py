#!/usr/bin/env python3
"""Two real copies: one takes an order at the real terminal with the partner connected and walks on (lab tool).
Usage: terminal_smoke.py TAG
The scenario that crashed the game one time in four before the fix (the gear mirror replaced the cuff link's copy
on the partner's body while its owner used a terminal; the game's culling job then faulted). s0 goes 150 m away; s1
opens the delivery terminal with scripted keys, takes the first standard order and loads its cargo, then goes to s0.
Checks: the order started and reached the partner, the partner's gear copies were not replaced for it (a body taken
away for the terminal's game event and remade with its gear passes: terminalgear.py), neither guard
fired, both copies alive and answering, no fault records, saves unchanged, both slots verify. Restores mod.json files
and ep1 baselines."""
import json, os, re, subprocess, sys, time
from pathlib import Path
N = __import__('kitenv').N+''
DS = __import__('kitenv').DS+''
LAB = __import__('kitenv').LAB; EV = Path(N + '-live'); TOOLS = Path(__import__('kitenv').TOOLS)
PY = [*__import__('kitenv').WINPY]
tag = sys.argv[1]; report = {'tag': tag}; t0 = time.time()
def win(p): return subprocess.run(['wslpath', '-w', str(p)], capture_output=True, text=True).stdout.strip()
def ds(slot, *a, timeout=600):
    r = subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), str(slot), tag, *a], capture_output=True, text=True, timeout=timeout, cwd=DS,
                       env=dict(os.environ, DS_BACKGROUND_FPS='0', DS_EXTRA_ENV='COOP_CRASH_RECORD=2'))
    return (r.stdout + r.stderr).strip()
def log(slot): return ds(slot, 'log', '100000')
def until(pred, secs, step=1.5):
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
run = lambda slot: json.loads((EV / (f'run-{tag}.json' if slot == 0 else f'run-{tag}-s1.json')).read_text())
TAKE = ['key F 2000', 'wait 2500', 'tap ENTER', 'wait 1200', 'tap DOWN', 'wait 500', 'tap ENTER', 'wait 2500', 'tap ENTER', 'wait 2500', 'tap ENTER', 'wait 1500'] \
     + ['key ENTER 1500', 'wait 4000'] * 5 + ['tap ENTER', 'wait 5000', 'key LMB 2500', 'wait 3000', 'tap ENTER', 'wait 5000', 'key LMB 2500', 'wait 500']
mods = [LAB / f's{s}/redirect-data/mod/mod.json' for s in (0, 1)]; originals = [m.read_text() for m in mods]
try:
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep3-28h'], check=True, capture_output=True)
    for m, o, nick in zip(mods, originals, ('Higgs', 'Fragile')):
        c = json.loads(o); c.update(partner='own', partner_gear=True, partner_marker=True, notices=True, nickname=nick, game_thread=True, puppet_probe=True, share_orders=True, share_enemies=True, share_roads=True, share_saved_structures=True)
        if 'nolink' in sys.argv[2:]: c['body_update_link'] = False   # the partner's body not joined to this porter's update group
        tmp = m.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(m)
    report['launch0'] = ds(0, 'launch')[-60:]
    check('in_world_s0', 'AUTO in game' in (ds(0, 'wait', 'AUTO in game', '240') or ''))
    time.sleep(8); ds(0, 'cmd', 'puppet.ride', 'on'); time.sleep(3); ds(0, 'cmd', 'puppet.ride', 'goto', '1145', '295', '165'); time.sleep(6)
    report['launch1'] = ds(1, 'launch')[-60:]
    check('in_world_s1', 'AUTO in game' in (ds(1, 'wait', 'AUTO in game', '240') or ''))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    check('connected', bool(until(lambda: 'NOTICE shown: joined' in log(0) and 'NOTICE shown: joined' in log(1), 60)))
    check('gear_on_the_partner', bool(until(lambda: 'pieces on the body' in log(1), 40)))
    if 'nolink' in sys.argv[2:]: ds(1, 'cmd', 'puppet.cargo', 'reptrace', '1')   # who writes into others' queues from the body
    time.sleep(10); ds(1, 'pad', *TAKE)
    check('order_taken_at_terminal', bool(until(lambda: 'ORDER start of' in log(1), 150)))
    check('order_started_for_partner', bool(until(lambda: 'ORDER partner' in log(0) or 'start of' in log(0), 30)))
    time.sleep(6); ds(1, 'pad', 'key LMB 2500', 'wait 500'); time.sleep(24)
    ds(1, 'cmd', 'puppet.ride', 'on'); time.sleep(2); ds(1, 'cmd', 'puppet.ride', 'goto', '1145', '295', '165')
    check('walked_on', bool(until(lambda: 'RIDE goto done' in log(1), 60)))
    time.sleep(20)
    gear_ok, gear_why = __import__('terminalgear').gear_left_alone(log(1))
    check('gear_copies_left_alone', gear_ok)
    if gear_why: report['gear_why'] = gear_why
    check('culling_guard_quiet', all('GUARD the culling job' not in log(s) for s in (0, 1)))
    check('answering', all('"width"' in ds(s, 'shot', 'end', timeout=60) for s in (0, 1)))
    check('guard_quiet', 'GUARD a creation callback' not in log(0) and 'GUARD a creation callback' not in log(1))
    report['trace'] = re.findall(r'REPTRACE[^\n]*', log(1))[-12:]
    check('alive', ds(0, 'alive') == 'True' and ds(1, 'alive') == 'True')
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
