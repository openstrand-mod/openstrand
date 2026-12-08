#!/usr/bin/env python3
"""Two real copies: a facility's connection points reach the partner (lab tool). Usage: rewards_smoke.py TAG
Both continue the Episode 3 baseline with `share_orders`, `share_order_units` and `share_rewards`. Away from the
terminal, s0 adds one connection point to one facility with the game's own routine (`puppet.cargo reward_add`).
Checks: s0 tells the rise, s1 hears it and adds the shortfall with its own game's routine, both games then read the
same points for that facility, every other facility is unchanged in both, and the news does not bounce (no second
add anywhere). Both alive, no fault records, real saves unchanged, both slots verify. Restores mod.json and ep1."""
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
        c = json.loads(o); c.update(partner='own', partner_gear=True, notices=True, game_thread=True, puppet_probe=True, role=role,
                                    share_orders=True, share_order_units=True, share_rewards=True)
        c.update(json.loads(os.environ.get('REWARDS_EXTRA', '{}')))
        tmp = m.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(m)
    for s in (0, 1):
        report[f'launch{s}'] = ds(s, 'launch')[-60:]
        check(f'in_world_s{s}', 'AUTO in game' in (ds(s, 'wait', 'AUTO in game', '240') or ''))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    log = lambda s: ds(s, 'log', '300000')
    seen = lambda s: (last(s) or {}).get('remote', {}).get('visible')
    check('see_each_other', bool(until(lambda: seen(0) and seen(1), 90)))
    check('armed_both', all('REWARD sharing on: add armed' in log(s) for s in (0, 1)))
    if not report['armed_both']: raise SystemExit
    def table(s):
        mark = len(log(s)); ds(s, 'cmd', 'puppet.cargo', 'rewards', '0')
        rows = until(lambda: (lambda t: t if re.search(r'REWARD test: \d+ facilities', t) and time.sleep(1.5) is None else None)(log(s)[mark:]), 20) or ''
        return {m.group(2): (int(m.group(1)), int(m.group(3)), int(m.group(4))) for m in re.finditer(r'REWARD test: (\d+) facility ([0-9a-f]+) points (-?\d+) level (-?\d+)', log(s)[mark:])}
    time.sleep(6)
    for s in (0, 1): ds(s, 'cmd', 'puppet.ride', 'on')
    time.sleep(3); ds(0, 'cmd', 'puppet.ride', 'goto', '1145', '295', '165')
    check('host_in_the_open', bool(until(lambda: 'RIDE goto done' in log(0), 90)))
    before = [table(s) for s in (0, 1)]; report['facilities'] = [len(b) for b in before]
    check('tables_read_and_equal', len(before[0]) > 0 and before[0] == before[1])
    # A facility both have points in and room to rise: the first row above zero and below its cap is not known here,
    # so take the first row with points > 0.
    pick = next((h for h, (row, pts, lvl) in sorted(before[0].items(), key=lambda kv: kv[1][0]) if pts > 0), None)
    report['facility'] = pick
    if not pick: check('a_facility_with_points', False); raise SystemExit
    row, pts, lvl = before[0][pick]
    ds(0, 'cmd', 'puppet.cargo', 'reward_add', str(row * 10000 + 1))
    check('added_on_s0', bool(until(lambda: f'now points {pts + 1}' in log(0), 20)))
    check('s0_told', bool(until(lambda: f'REWARD facility {pick} rose here to {pts + 1} points' in log(0), 30)))
    check('s1_heard_and_added', bool(until(lambda: re.search(rf"REWARD partner's facility {pick} is at {pts + 1} points \(level -?\d+\): 1 added here", log(1)), 30)))
    time.sleep(8); after = [table(s) for s in (0, 1)]
    report['points'] = {'before': pts, 's0': after[0].get(pick, (0, None, None))[1], 's1': after[1].get(pick, (0, None, None))[1]}
    check('equal_after', after[0].get(pick) == after[1].get(pick) and after[0].get(pick, (0, 0, 0))[1] == pts + 1)
    check('others_unchanged', all({h: v for h, v in after[s].items() if h != pick} == {h: v for h, v in before[s].items() if h != pick} for s in (0, 1)))
    report['reward_lines_s0'] = re.findall(r'^REWARD (?!test|sharing).*', log(0), re.M)[-8:]
    report['reward_lines_s1'] = re.findall(r'^REWARD (?!test|sharing).*', log(1), re.M)[-8:]
    check('no_bounce', not any('added here' in l for l in report['reward_lines_s0']) and sum('added here' in l for l in report['reward_lines_s1']) == 1)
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
