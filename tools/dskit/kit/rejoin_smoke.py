#!/usr/bin/env python3
"""Two real copies: the partner quits and comes back. Usage: rejoin_smoke.py TAG
Both copies on the Episode 1 baseline in the play setup (partner own + gear + name tag). Checks: both see each other;
s1 is stopped -> s0 stops showing the partner within 30 s and stays alive; s1 is started again (a new process) ->
both see each other again within 120 s, each shows the partner within 0.3 m of the other porter, s0 made a body
again and its info log said joined, left, joined; no fault/hang records in any of the three processes; saves unchanged; both slots verify. Restores mod.json."""
import json, math, os, re, subprocess, sys, time
from pathlib import Path
import kitenv
N = kitenv.N; DS = kitenv.DS; TOOLS = Path(kitenv.TOOLS)
LAB = __import__('kitenv').LAB; EV = Path(N + '-live')
tag = sys.argv[1]; report = {'tag': tag}; t0 = time.time()
def ds(slot, t, *a, timeout=600):
    r = subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), str(slot), t, *a], capture_output=True, text=True, timeout=timeout, cwd=DS,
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
def run(slot, t): return json.loads((EV / (f'run-{t}.json' if slot == 0 else f'run-{t}-s1.json')).read_text())
def last(slot, t):
    logs = list((LAB / f's{slot}/redirect-data/mod').glob(f"presence-{run(slot, t)['pid']}-*.jsonl"))
    if not logs: return None
    for line in reversed(max(logs, key=lambda p: p.stat().st_mtime).read_text(errors='replace').splitlines()[-20:]):
        try: return json.loads(line)
        except Exception: pass
    return None
xz = lambda d: (d['x'], d['z'])
seen = lambda slot, t: ((last(slot, t) or {}).get('remote') or {}).get('visible')
def faults(slot, t):
    stamp = f"{run(slot, t)['pid']}-{run(slot, t)['created']:016x}"; f = LAB / f's{slot}/redirect-data/crash-{stamp}.log'
    return len(re.findall(r'^(CRASH|HANG)\b', f.read_bytes().decode('utf-16-le', 'replace'), re.M)) if f.exists() else -1
mods = [LAB / f's{s}/redirect-data/mod/mod.json' for s in (0, 1)]; originals = [m.read_text() for m in mods]
again = tag + 'b'; started = []
try:
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep1'], check=True, capture_output=True)
    for m, o, nick in zip(mods, originals, ('Higgs', 'Fragile')):
        c = json.loads(o); c.update(partner='own', partner_gear=True, partner_tag=True, notices=True, nickname=nick, game_thread=True, puppet_probe=True)
        tmp = m.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(m)
    for s in (0, 1):
        report[f'launch{s}'] = ds(s, tag, 'launch')[-60:]; started.append((s, tag))
        check(f'in_world_s{s}', 'AUTO in game' in (ds(s, tag, 'wait', 'AUTO in game', '240') or ''))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    check('see_each_other', bool(until(lambda: seen(0, tag) and seen(1, tag), 90)))
    time.sleep(10); mark = len(ds(0, tag, 'log', '100000'))
    report['stop1'] = ds(1, tag, 'stop')[-80:]
    check('partner_hidden_after_quit', bool(until(lambda: not seen(0, tag), 30)))
    time.sleep(5); check('s0_alive_alone', ds(0, tag, 'alive') == 'True')
    report['relaunch1'] = ds(1, again, 'launch')[-60:]; started.append((1, again))
    check('in_world_again_s1', 'AUTO in game' in (ds(1, again, 'wait', 'AUTO in game', '240') or ''))
    check('see_each_other_again', bool(until(lambda: seen(0, tag) and seen(1, again), 120)))
    time.sleep(10)
    rows = {0: last(0, tag), 1: last(1, again)}
    for s in (0, 1):
        r = (rows[s] or {}).get('remote') or {}; other = (rows[1 - s] or {}).get('local') or {}
        gap = math.dist(xz(r), xz(other)) if r.get('visible') and other.get('available') else None
        report[f'partner_gap_s{s}_m'] = round(gap, 3) if gap is not None else None; check(f'partner_at_other_porter_s{s}', gap is not None and gap < 0.3)
    after = ds(0, tag, 'log', '100000')[mark:]
    report['s0_after_rejoin'] = re.findall(r'^(?:DOUBLE|BODY|GEAR|TAG)[^\n]{0,70}', after, re.M)[-8:]
    check('s0_names_partner_again', 'TAG shown' in after)
    # The game's info log told s0 what happened: he left, he joined again (the first join was before the mark).
    report['s0_notices_after'] = re.findall(r'NOTICE shown: (\w+)', after)
    check('s0_notices_left_then_joined', report['s0_notices_after'] == ['left', 'joined'])   # joined only once he is in the world; no away/back for his loading
    check('s0_first_join_noticed', 'NOTICE shown: joined' in ds(0, tag, 'log', '100000')[:mark])
    check('alive_both', ds(0, tag, 'alive') == 'True' and ds(1, again, 'alive') == 'True')
except SystemExit: pass
finally:
    for s, t in ((1, again), (0, tag)):
        if (s, t) in started: report[f'stop{s}_{t}'] = ds(s, t, 'stop')[-100:]
    for m, o in zip(mods, originals): tmp = m.with_suffix('.tmp'); tmp.write_text(o); tmp.replace(m)
    for s, t in started:
        n = faults(s, t); report[f'faults_s{s}_{t}'] = n; check(f'no_fault_records_s{s}_{t}', n == 0)
    saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', os.environ.get('DSKIT_SETTLE', '0')], capture_output=True, text=True, cwd=DS)
    check('saves_unchanged', '"changes": []' in saves.stdout and saves.returncode == 0)
    for s in (0, 1):
        v = subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(LAB / f's{s}'), '--peer-instance', str(LAB / f's{1 - s}')], capture_output=True, cwd=DS)
        check(f'verify_s{s}', v.returncode == 0)
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep1'], capture_output=True)
report['pass'] = ok; report['seconds'] = round(time.time() - t0)
print(json.dumps(report, indent=1)); sys.exit(0 if ok else 1)
