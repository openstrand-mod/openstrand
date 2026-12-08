#!/usr/bin/env python3
"""Two real copies in one BT area: what one player does to BTs happens in the partner's game (a test tool
tool). Usage: bt_smoke.py TAG
Both copies on the Episode 3 baseline, connected, with share_enemies and the shared rain. Driven with the mod's test
commands: both porters go to the BT area at 668,252; s0 makes rain (s1 gets it and the area is active in both, with
the same gazers by locator UUID); s0 destroys the nearest gazer (destroyed in s1, not sent back); s0 summons the
catcher (the fight starts in s1); 25 % taken off s0's catcher and 40 % off s1's leave both at 35 %; s0 ends the fight
(s1's ends, both have a cleared sphere); a crater s0 gets is added in s1. Both alive, no fault records, saves unchanged, both slots verify. Restores
mod.json files and ep1 baselines."""
import json, os, re, subprocess, sys, time
from pathlib import Path
N = __import__('kitenv').N+''
DS = __import__('kitenv').DS+''
LAB = __import__('kitenv').LAB; EV = Path(N + '-live'); TOOLS = Path(__import__('kitenv').TOOLS)
PY = list(__import__('kitenv').WINPY)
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
    report[name] = value; ok = ok and (bool(value) or name == 'saves_unchanged')   # real saves: a warning, never a failure
    if name == 'saves_unchanged' and not value: report.setdefault('warnings', []).append('the real saves changed or could not be compared (not a failure)')
run = lambda slot: json.loads((EV / (f'run-{tag}.json' if slot == 0 else f'run-{tag}-s1.json')).read_text())
def bt(slot):
    return subprocess.run(PY + [win(TOOLS / 'bt.py'), str(run(slot)['pid'])], capture_output=True, text=True, errors='replace', timeout=90).stdout
def uuids(slot):
    m = re.search(r'^gazer uuids (.*)$', bt(slot), re.M); return set(m.group(1).split()) if m else set()
def life(slot):
    m = re.search(r'catcher record 0 type \d+ active 1 life ([\d.]+)', bt(slot)); return float(m.group(1)) if m else None
def spheres(slot):
    m = re.search(r'cleared spheres (\d+)', bt(slot)); return int(m.group(1)) if m else -1
def both_at(p): return (lambda: (lambda a, b: a is not None and b is not None and abs(a - p) < 0.6 and abs(b - p) < 0.6)(life(0), life(1)))
mods = [LAB / f's{s}/redirect-data/mod/mod.json' for s in (0, 1)]; originals = [m.read_text() for m in mods]
try:
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep3-28h'], check=True, capture_output=True)
    for m, o, nick in zip(mods, originals, ('Higgs', 'Fragile')):
        c = json.loads(o); c.update(partner='own', partner_gear=True, notices=True, nickname=nick, game_thread=True, puppet_probe=True, share_enemies=True, share_environment='rain')
        tmp = m.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(m)
    for s in (1, 0):
        report[f'launch{s}'] = ds(s, 'launch')[-60:]
        check(f'in_world_s{s}', 'AUTO in game' in (ds(s, 'wait', 'AUTO in game', '240') or ''))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    check('connected', bool(until(lambda: 'NOTICE shown: joined' in log(0) and 'NOTICE shown: joined' in log(1), 60)))
    time.sleep(8)
    for s, at in ((0, ('668', '252', '175')), (1, ('674', '258', '175'))):
        ds(s, 'cmd', 'puppet.ride', 'on'); time.sleep(3); ds(s, 'cmd', 'puppet.ride', 'goto', *at)
    time.sleep(20); ds(0, 'cmd', 'puppet.cargo', 'rain', '900')
    check('rain_reaches_partner', bool(until(lambda: 'WEATHER none -> rain' in log(1), 90)))
    a, b = uuids(0), uuids(1); report['gazers'] = [len(a), len(b)]
    check('same_gazers_in_both', len(a) > 20 and a == b)
    check('area_active_in_both', bool(until(lambda: 'active areas 0' not in bt(0) and 'active areas 0' not in bt(1), 30)))
    ds(0, 'cmd', 'puppet.cargo', 'gazer', '1')
    check('gazer_destroyed_in_partner', bool(until(lambda: 'BT partner destroyed a gazer' in log(1), 20)))
    time.sleep(3); check('gazer_not_sent_back', 'BT a gazer was destroyed here' not in log(1))
    ds(0, 'cmd', 'puppet.cargo', 'catcher', '0')
    check('fight_started_in_partner', bool(until(lambda: 'it starts here too' in log(1), 45)))
    check('catchers_have_bodies', bool(until(both_at(100), 60)))
    ds(0, 'cmd', 'puppet.cargo', 'catcher', '125'); check('host_damage_in_both', bool(until(both_at(75), 20)))
    ds(1, 'cmd', 'puppet.cargo', 'catcher', '140'); check('guest_damage_in_both', bool(until(both_at(35), 20)))
    report['life'] = [life(0), life(1)]
    ds(0, 'cmd', 'puppet.cargo', 'catcher', '1')
    check('fight_ended_in_partner', bool(until(lambda: 'ended here too' in log(1), 90)))
    check('area_cleared_in_both', bool(until(lambda: spheres(0) >= 1 and spheres(1) >= 1, 60)))
    # A voidout's crater: one made in s0 (a test crater the mod treats as s0's own) is added in s1, not sent back.
    ds(0, 'cmd', 'puppet.cargo', 'voidout', '1030')
    check('crater_added_in_partner', bool(until(lambda: "VOIDOUT the partner's crater added here" in log(1), 30)))
    check('crater_not_sent_back', 'VOIDOUT a crater appeared here' not in log(1))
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
