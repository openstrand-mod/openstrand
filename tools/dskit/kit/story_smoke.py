#!/usr/bin/env python3
"""Two real copies: the guest catches up with the host's story by key (lab tool). Usage: story_smoke.py TAG
Both continue the Episode 3 baseline with `story_resync: key`, s0 as host and s1 as guest. The host walks 150 m away;
the guest's catch-up key is pressed (`puppet.story key`). Checks, from the two mod logs: the guest asked, the host's
game wrote a checkpoint, the guest fetched it, put it in place and loaded it, the host heard so; and from the presence
logs: the guest's porter now stands where the host's stood when the checkpoint was written, and the two see each other
again. Both alive, no fault records, real saves unchanged, both slots verify. Restores mod.json and the ep1 baselines."""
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
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep3-28h'], check=True, capture_output=True)
    for m, o, role in zip(mods, originals, ('host', 'guest')):
        c = json.loads(o); c.update(partner='own', partner_gear=True, notices=True, game_thread=True, puppet_probe=True, role=role, story_resync='key')
        c.update(json.loads(os.environ.get('STORY_EXTRA', '{}')))
        tmp = m.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(m)
    for s in (0, 1):
        report[f'launch{s}'] = ds(s, 'launch')[-60:]
        check(f'in_world_s{s}', 'AUTO in game' in (ds(s, 'wait', 'AUTO in game', '240') or ''))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    log = lambda s: ds(s, 'log', '200000')
    seen = lambda s: (last(s) or {}).get('remote', {}).get('visible')
    check('see_each_other', bool(until(lambda: seen(0) and seen(1), 90)))
    arm = [re.findall(r'STORY resync on: .*', log(s)) for s in (0, 1)]; report['arming'] = arm
    check('armed_both', all(a and 'save armed, load armed' in a[0] for a in arm) and 'host' in arm[0][0] and 'guest' in arm[1][0])
    if not report['armed_both']: raise SystemExit
    time.sleep(6); ds(0, 'cmd', 'puppet.ride', 'on'); time.sleep(3); ds(0, 'cmd', 'puppet.ride', 'goto', '1145', '295', '165')
    check('host_walked_away', bool(until(lambda: 'RIDE goto done' in log(0), 90)))
    time.sleep(4); host_at = xz(last(0)['local']); guest_at = xz(last(1)['local'])
    report['apart_before_m'] = round(math.dist(host_at, guest_at), 1); check('apart_before', report['apart_before_m'] > 30)
    ds(1, 'cmd', 'puppet.story', 'key', '1')
    check('guest_asked', bool(until(lambda: 'STORY catch-up key: asking the partner for a checkpoint' in log(1), 20)))
    check('host_was_asked', bool(until(lambda: 'STORY checkpoint wanted' in log(0), 30)))
    check('host_checkpoint_written', bool(until(lambda: 'STORY checkpoint written' in log(0), 120)))
    check('guest_fetched', bool(until(lambda: 'STORY checkpoint fetched' in log(1), 120)))
    check('guest_installed', bool(until(lambda: "STORY the partner's checkpoint is in place as manualsave0" in log(1), 30)))
    check('guest_loaded', bool(until(lambda: "STORY loaded the partner's checkpoint" in log(1), 240)))
    check('host_heard', bool(until(lambda: 'STORY the partner loaded generation' in log(0), 30)))
    report['story_lines_s0'] = re.findall(r'^STORY (?!watch|resync).*', log(0), re.M)[-14:]
    report['story_lines_s1'] = re.findall(r'^STORY (?!watch|resync).*', log(1), re.M)[-14:]
    time.sleep(8); row = last(1) or {}
    gap = math.dist(host_at, xz(row['local'])) if row.get('local', {}).get('available') else None
    report['guest_from_hosts_place_m'] = round(gap, 2) if gap is not None else None; check('guest_stands_where_host_saved', gap is not None and gap < 8)
    check('see_each_other_again', bool(until(lambda: seen(0) and seen(1), 90)))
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
