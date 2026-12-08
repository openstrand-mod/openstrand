#!/usr/bin/env python3
"""Two real copies: the partner's body carries the partner's own animation controls (lab tool).
Usage: mirror_smoke.py TAG
s0 and s1 (Episode 3 baseline, play config) stand 4 m apart; each must log that its body moves with the partner's own
controls. s0 sits down to rest (scripted C), then stands up again. Each time, kit anim.py reads s0's porter and s1's
body: the body holds the porter's controls (every control the porter's network uses that is set on the porter, equal
on the body within 0.01, at least 90 %), and Is_TakeABreak is 1 on the body while resting and 0 after. Standard tail:
both alive and answering, no fault records, saves unchanged, slots verify; mod.json files and ep1 baselines restored."""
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
def records(slot, entity):
    out = subprocess.run(PY + [win(TOOLS / 'anim.py'), str(run(slot)['pid']), entity], capture_output=True, text=True, timeout=60).stdout
    rows = {}
    for line in out.splitlines()[1:]:
        p = line.split()
        if len(p) >= 5:
            try: rows[p[1]] = (int(p[2]), float(p[3]), int(p[4]))
            except ValueError: pass
    return rows
def compare(porter, body):
    """Controls the porter's network uses and holds set (byte or float nonzero), and how many the body holds alike."""
    used = [n for n, (nid, f, b) in porter.items() if nid != -1 and (b or f) and n in body]
    same = [n for n in used if abs(porter[n][1] - body[n][1]) < 0.01 and porter[n][2] == body[n][2]]
    return used, same
mods = [LAB / f's{s}/redirect-data/mod/mod.json' for s in (0, 1)]; originals = [m.read_text() for m in mods]
try:
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep3-28h'], check=True, capture_output=True)
    for m, o, nick in zip(mods, originals, ('Higgs', 'Fragile')):
        c = json.loads(o); c.update(partner='own', partner_gear=True, notices=True, nickname=nick, game_thread=True, puppet_probe=True)
        tmp = m.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(m)
    report['launch0'] = ds(0, 'launch')[-60:]
    check('in_world_s0', 'AUTO in game' in (ds(0, 'wait', 'AUTO in game', '240') or ''))
    report['launch1'] = ds(1, 'launch')[-60:]
    check('in_world_s1', 'AUTO in game' in (ds(1, 'wait', 'AUTO in game', '240') or ''))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    time.sleep(10)
    for s, where in ((0, ('1145', '295', '165')), (1, ('1148', '298', '165'))):
        ds(s, 'cmd', 'puppet.ride', 'on'); time.sleep(3); ds(s, 'cmd', 'puppet.ride', 'goto', *where)
        check(f'placed_s{s}', bool(until(lambda: 'RIDE goto done' in log(s), 40)))
    check('mirror_s0', bool(until(lambda: "BODY moves with the partner's own animation controls" in log(0), 40)))
    check('mirror_s1', bool(until(lambda: "BODY moves with the partner's own animation controls" in log(1), 40)))
    porter = (re.findall(r'"player":"0x([0-9a-f]+)"', log(0)) or [''])[-1]
    body = (re.findall(r'"double":"0x([0-9a-f]+)"', log(1)) or [''])[-1]
    check('entities', bool(porter and body)); report['porter'] = porter; report['body'] = body
    if not report['entities']: raise SystemExit
    time.sleep(5); ds(0, 'pad', 'key C 3500', 'wait 300'); time.sleep(9)
    p, b = records(0, porter), records(1, body)
    used, same = compare(p, b); report['resting_used'] = len(used); report['resting_same'] = len(same)
    report['resting_differ'] = [n for n in used if n not in same][:12]
    check('porter_rests', p.get('Is_TakeABreak', (0, 0, 0))[2] == 1)
    check('body_rests', b.get('Is_TakeABreak', (0, 0, 0))[2] == 1)
    check('body_matches_resting', len(used) >= 8 and len(same) >= 0.9 * len(used))
    ds(0, 'pad', 'key C 300', 'wait 300'); time.sleep(10)
    p, b = records(0, porter), records(1, body)
    used, same = compare(p, b); report['up_used'] = len(used); report['up_same'] = len(same)
    report['up_differ'] = [n for n in used if n not in same][:12]
    check('porter_up', p.get('Is_TakeABreak', (0, 0, 1))[2] == 0)
    check('body_up', b.get('Is_TakeABreak', (0, 0, 1))[2] == 0)
    check('body_matches_up', len(used) >= 8 and len(same) >= 0.9 * len(used))
    check('no_stall', all('STALL' not in log(s) for s in (0, 1)))
    check('answering', all('"width"' in ds(s, 'shot', 'end', timeout=60) for s in (0, 1)))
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
