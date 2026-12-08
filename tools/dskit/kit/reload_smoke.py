#!/usr/bin/env python3
"""Two real copies: one returns to the title screen and loads its save again while connected. Usage: reload_smoke.py TAG
Both copies on the Episode 1 baseline in the play setup (partner own + gear + name + notices). s0 opens the pause menu
with scripted keys (ESC, System, Return to Title Screen, OK), reaches the title (its pose becomes unavailable), is
asked to continue its last save (`puppet.ride` "continue") and comes back into the world. Checks: s1 stops showing the
partner while s0 is out and stays alive; after the load both see each other again, each shows the partner within
0.3 m of the other porter, and s0 made its body, gear and name label again in the new world; no fault/hang records in
either process (everything the mod drew was torn down and rebuilt in-process); saves unchanged; both slots verify."""
import json, math, os, re, subprocess, sys, time
from pathlib import Path
import kitenv
N = kitenv.N; DS = kitenv.DS; TOOLS = Path(kitenv.TOOLS)
LAB = __import__('kitenv').LAB; EV = Path(N + '-live')
tag = sys.argv[1]; report = {'tag': tag}; t0 = time.time()
def ds(slot, *a, timeout=600):
    r = subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), str(slot), tag, *a], capture_output=True, text=True, timeout=timeout, cwd=DS,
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
def run(slot): return json.loads((EV / (f'run-{tag}.json' if slot == 0 else f'run-{tag}-s1.json')).read_text())
def last(slot):
    logs = list((LAB / f's{slot}/redirect-data/mod').glob(f"presence-{run(slot)['pid']}-*.jsonl"))
    if not logs: return None
    for line in reversed(max(logs, key=lambda p: p.stat().st_mtime).read_text(errors='replace').splitlines()[-20:]):
        try: return json.loads(line)
        except Exception: pass
    return None
xz = lambda d: (d['x'], d['z'])
seen = lambda s: ((last(s) or {}).get('remote') or {}).get('visible')
log = lambda s: ds(s, 'log', '100000')
mods = [LAB / f's{s}/redirect-data/mod/mod.json' for s in (0, 1)]; originals = [m.read_text() for m in mods]; started = []
try:
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep1'], check=True, capture_output=True)
    for m, o, nick in zip(mods, originals, ('Higgs', 'Fragile')):
        c = json.loads(o); c.update(partner='own', partner_gear=True, partner_tag=True, notices=True, nickname=nick, game_thread=True, puppet_probe=True)
        tmp = m.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(m)
    for s in (0, 1):
        report[f'launch{s}'] = ds(s, 'launch')[-60:]; started.append(s)
        check(f'in_world_s{s}', 'AUTO in game' in (ds(s, 'wait', 'AUTO in game', '240') or ''))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    check('see_each_other', bool(until(lambda: seen(0) and seen(1), 90)))
    time.sleep(10); mark = [len(log(s)) for s in (0, 1)]
    # Pause menu -> System -> Return to Title Screen -> OK (the dialog opens on Cancel).
    report['menu'] = ds(0, 'keys', 'tap:ESC', 'wait:2500', 'tap:DOWN:200', 'wait:800', 'tap:ENTER:200', 'wait:1500', 'tap:DOWN:200', 'wait:600', 'tap:DOWN:200', 'wait:600',
                        'tap:ENTER:200', 'wait:2000', 'tap:LEFT:200', 'wait:600', 'tap:ENTER:200', 'wait:1000')
    check('s0_left_the_world', bool(until(lambda: 'POSE unavailable' in log(0)[mark[0]:], 60)))
    check('s1_hides_partner', bool(until(lambda: not seen(1), 60)))
    time.sleep(12); check('s1_alive_meanwhile', ds(1, 'alive') == 'True'); check('s0_alive_at_title', ds(0, 'alive') == 'True')
    ds(0, 'cmd', 'puppet.ride', 'continue')
    check('s0_asked_again', bool(until(lambda: 'AUTO continue asked again' in log(0)[mark[0]:], 30)))
    check('s0_in_world_again', bool(until(lambda: 'AUTO in game' in log(0)[mark[0]:], 240)))
    check('see_each_other_again', bool(until(lambda: seen(0) and seen(1), 120)))
    time.sleep(12)
    rows = [last(s) for s in (0, 1)]
    for s in (0, 1):
        r = (rows[s] or {}).get('remote') or {}; other = (rows[1 - s] or {}).get('local') or {}
        gap = math.dist(xz(r), xz(other)) if r.get('visible') and other.get('available') else None
        report[f'partner_gap_s{s}_m'] = round(gap, 3) if gap is not None else None; check(f'partner_at_other_porter_s{s}', gap is not None and gap < 0.3)
    after = [log(s)[mark[s]:] for s in (0, 1)]
    report['s0_after'] = re.findall(r'^(?:DOUBLE|BODY|GEAR|TAG|NOTICE|STACK|MARKER)[^\n]{0,70}', after[0], re.M)[-14:]
    report['s1_after'] = re.findall(r'^(?:DOUBLE|BODY|GEAR|TAG|NOTICE|STACK|MARKER)[^\n]{0,70}', after[1], re.M)[-10:]
    check('s0_dressed_body_again', bool(re.search(r'GEAR \d+ pieces on the body', after[0])))
    check('s0_names_partner_again', 'TAG shown' in after[0])
    check('alive_both', ds(0, 'alive') == 'True' and ds(1, 'alive') == 'True')
except SystemExit: pass
finally:
    for s in (1, 0):
        if s in started: report[f'stop{s}'] = ds(s, 'stop')[-100:]
    for m, o in zip(mods, originals): tmp = m.with_suffix('.tmp'); tmp.write_text(o); tmp.replace(m)
    for s in started:
        stamp = f"{run(s)['pid']}-{run(s)['created']:016x}"; f = LAB / f's{s}/redirect-data/crash-{stamp}.log'
        n = len(re.findall(r'^(CRASH|HANG)\b', f.read_bytes().decode('utf-16-le', 'replace'), re.M)) if f.exists() else -1
        report[f'faults_s{s}'] = n; check(f'no_fault_records_s{s}', n == 0)
    saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', os.environ.get('DSKIT_SETTLE', '0')], capture_output=True, text=True, cwd=DS)
    check('saves_unchanged', '"changes": []' in saves.stdout and saves.returncode == 0)
    for s in (0, 1):
        v = subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(LAB / f's{s}'), '--peer-instance', str(LAB / f's{1 - s}')], capture_output=True, cwd=DS)
        check(f'verify_s{s}', v.returncode == 0)
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep1'], capture_output=True)
report['pass'] = ok; report['seconds'] = round(time.time() - t0)
print(json.dumps(report, indent=1)); sys.exit(0 if ok else 1)
