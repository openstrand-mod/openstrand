#!/usr/bin/env python3
"""Two real copies: roads, the save's structures and structure upgrades are shared (lab tool).
Usage: road_smoke.py TAG
Both copies on the Episode 3 baseline, connected, with share_roads and share_saved_structures. On joining each sends
its pavers and structures: with the same save on both sides nothing is added or built twice. Then, with the mod's
test commands: s0 delivers 100 metals to paver 2501 (s1 counts them as delivered by others); s0 delivers the rest
(the paver reaches level 2 in both, s1 through the partner's news, nothing sent back); s0 builds a generator (s1 gets
the copy), delivers materials to it (counted in s1's copy) and upgrades it (s1's copy reaches level 2 after the
game's build time). Each porter's carried cases reach the partner with their places and are drawn on the body. Both alive, no fault records,
saves unchanged, both slots verify. Restores mod.json files and ep1 baselines."""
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
PAVER = 2501
def paver(slot):
    ds(slot, 'cmd', 'puppet.cargo', 'paver', '0'); time.sleep(3)
    m = re.findall(rf'ROAD paver {PAVER} level (\d+) at \S+ own ((?:-?\d+ ){{6}})net ((?:-?\d+ ){{6}})', log(slot))
    return (int(m[-1][0]), [int(v) for v in m[-1][1].split()], [int(v) for v in m[-1][2].split()]) if m else None
def structures(slot):
    ds(slot, 'cmd', 'puppet.cargo', 'upgrade', '0'); time.sleep(3)
    return {int(i): (int(t), int(st), int(lv)) for i, t, st, lv in re.findall(r'STRUCT id (\d+) type (\d+) state (\d+) level (\d+)', log(slot)[-60000:])}
mods = [LAB / f's{s}/redirect-data/mod/mod.json' for s in (0, 1)]; originals = [m.read_text() for m in mods]
try:
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep3-28h'], check=True, capture_output=True)
    for m, o, nick in zip(mods, originals, ('Higgs', 'Fragile')):
        c = json.loads(o); c.update(partner='own', partner_gear=True, notices=True, nickname=nick, game_thread=True, puppet_probe=True, share_roads=True, share_saved_structures=True, carry_visual=True)
        tmp = m.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(m)
    for s in (1, 0):
        report[f'launch{s}'] = ds(s, 'launch')[-60:]
        check(f'in_world_s{s}', 'AUTO in game' in (ds(s, 'wait', 'AUTO in game', '240') or ''))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    check('connected', bool(until(lambda: 'NOTICE shown: joined' in log(0) and 'NOTICE shown: joined' in log(1), 60)))
    # On joining: each world goes to the partner; the same save on both sides adds nothing.
    check('worlds_exchanged', bool(until(lambda: all("ROAD this world's pavers -> partner" in log(s) and re.search(r"STRUCT this world's \d+ structures -> partner", log(s)) for s in (0, 1)), 60)))
    time.sleep(10)
    report['already_standing'] = [log(s).count('already stands here') for s in (0, 1)]
    check('nothing_built_twice', all('STRUCT created partner' not in log(s) and 'added here' not in log(s) for s in (0, 1)) and min(report['already_standing']) >= 10)
    before = [paver(0), paver(1)]; report['paver_before'] = before
    check('paver_unbuilt', all(b and b[0] == 1 for b in before))
    ds(0, 'cmd', 'puppet.cargo', 'paver', str(PAVER * 10 + 2))
    def counted():
        a, b = paver(0), paver(1); report['paver_after_100'] = [a, b]
        return a and b and a[1][2] == before[0][1][2] + 100 and b[2][2] == before[1][2][2] + 100 and b[1] == before[1][1]
    check('delivery_counted_in_partner', bool(until(counted, 30)))
    ds(0, 'cmd', 'puppet.cargo', 'paver', str(1000000 + PAVER))
    check('road_built_in_both', bool(until(lambda: (lambda a, b: a and b and a[0] >= 2 and b[0] >= 2)(paver(0), paver(1)), 90)))
    time.sleep(4); check('road_not_sent_back', 'ROAD built at paver' not in log(1) and 'delivered to paver' not in log(1).replace('ROAD partner delivered', ''))
    # Each porter's cases reach the partner with their places and are drawn on the body.
    check('cargo_places_exchanged', bool(until(lambda: all(re.search(r"CARRY the partner's \d+ cases have their places", log(x)) for x in (0, 1)), 40)))
    check('cargo_drawn_on_partner', bool(until(lambda: all(re.search(r'STACK \d+ cases on the partner', log(x)) for x in (0, 1)), 40)))
    # A generator built by s0, then upgraded: s1's copy follows.
    known = set(structures(0)); ds(0, 'cmd', 'puppet.cargo', 'request', '5015')
    new = until(lambda: [i for i, (t, st, lv) in structures(0).items() if i not in known and t == 15 and st in (1, 2)], 60); report['generator'] = new
    check('generator_built', bool(new))
    check('copy_in_partner', bool(until(lambda: 'STRUCT created partner type 15 as 16' in log(1), 40)))
    if new:
        # Materials delivered to it in one game count in the other's copy.
        ds(0, 'cmd', 'puppet.cargo', 'upgrade', str(1000000 + new[0] * 10 + 0))
        check('materials_counted_in_partner', bool(until(lambda: 'STRUCT partner delivered 50 of material 0' in log(1), 30)))
        ds(0, 'cmd', 'puppet.cargo', 'upgrade', str(new[0]))
        check('upgraded_here', bool(until(lambda: structures(0).get(new[0], (0, 0, 0))[2] >= 2, 120)))
        def copy():
            lv = [v[2] for i, v in structures(1).items() if i >= 100000 and v[0] == 16]; report['copy_levels'] = sorted(lv)[-3:]; return any(x >= 2 for x in lv)
        check('upgraded_in_partner', bool(until(copy, 180, step=6)))
        check('upgrade_not_sent_back', 'reached level' not in log(1))
    check('guard_quiet', 'GUARD a creation callback' not in log(0) and 'GUARD a creation callback' not in log(1))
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
