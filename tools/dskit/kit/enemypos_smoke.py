#!/usr/bin/env python3
"""Two real copies: the host's game says where the MULEs are (a test tool). Usage: enemypos_smoke.py TAG
Both continue the Episode 3 baseline with `share_enemies` and `share_enemy_positions`, s0 as host and s1 as guest, and
stand about 60 m from the same camp, 8 m apart. Checks: the host sends samples and moves nothing itself; the guest
gets the first sample; then, every 3 s for 36 s, each MULE both games list as standing (and further than 3 m from the
guest's porter) is read in both: the largest gap of a round stays under 6 m in most rounds (the two reads are about a
second apart, the rule moves from 4 m). The numbers of every round are kept. Both alive, no fault records, real saves
unchanged, both slots verify.
A MULE that rides in either game (a truck patrol: `muleat` says `rides`), or that the guest reports as not moved by
the teleport, is left out of the comparison.
ENEMYPOS_GOAL=1 (the `enemygoal` regression) adds `enemy_position_goal`: the guest must then send MULEs walking with
the game's forced destination; its counts (writes, refusals by reason, teleports) are kept."""
import json, math, os, re, subprocess, sys, time
from pathlib import Path
import kitenv
N = kitenv.N; DS = kitenv.DS; TOOLS = Path(kitenv.TOOLS); W = Path(kitenv.W)
LAB = kitenv.LAB; EV = Path(N + '-live')
tag = sys.argv[1]; report = {'tag': tag}; t0 = time.time(); GOAL = bool(os.environ.get('ENEMYPOS_GOAL'))
win = lambda p: subprocess.check_output(['wslpath', '-w', str(p)], text=True).strip()
PY = list(kitenv.WINPY)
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
    report[name] = value; ok = ok and (bool(value) or name == 'saves_unchanged')   # real saves: a warning, never a failure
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
                                    share_enemies=True, share_enemy_positions=True)
        if GOAL: c.update(enemy_position_goal=True)
        c.update(json.loads(os.environ.get('ENEMYPOS_EXTRA', '{}')))
        tmp = m.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(m)
    for s in (0, 1):
        report[f'launch{s}'] = ds(s, 'launch')[-60:]
        check(f'in_world_s{s}', 'AUTO in game' in (ds(s, 'wait', 'AUTO in game', '240') or ''))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    log = lambda s: ds(s, 'log', '300000')
    seen = lambda s: (last(s) or {}).get('remote', {}).get('visible')
    check('see_each_other', bool(until(lambda: seen(0) and seen(1), 90)))
    ROW = re.compile(r'MULEPOS test: key (\w+) id \w+ lod (\d+) state (\d+) at ([-\d.]+),([-\d.]+),([-\d.]+) heading [-\d.e]+ ([\d.]+) m( rides)?')
    def muleat(s):
        mark = len(log(s)); ds(s, 'cmd', 'puppet.cargo', 'muleat', '12')
        until(lambda: 'MULEPOS test:' in log(s)[mark:], 10); time.sleep(0.4)
        return {m.group(1): dict(lod=int(m.group(2)), state=int(m.group(3)), at=tuple(map(float, m.groups()[3:6])), metres=float(m.group(7)), rides=bool(m.group(8))) for m in ROW.finditer(log(s)[mark:])}
    time.sleep(6)
    for s, at in ((0, ('1385.8', '247.3', '150')), (1, ('1390.0', '254.1', '150'))):
        ds(s, 'cmd', 'puppet.ride', 'on'); time.sleep(3); ds(s, 'cmd', 'puppet.ride', 'goto', *at)
    check('both_near_the_camp', bool(until(lambda: 'RIDE goto done' in log(0) and 'RIDE goto done' in log(1), 60)))
    check('guest_moves_a_mule', bool(until(lambda: re.search(r'ENEMYPOS guest: MULE \w+ teleported', log(1)), 60)))   # the host's own line is logged every 300 samples only
    check('guest_got_the_first_sample', bool(until(lambda: "ENEMYPOS guest: the host's first sample" in log(1), 30)))
    rounds = []; raw = []
    for i in range(12):
        time.sleep(3); raw.append((muleat(0), muleat(1)))
    riders = set(re.findall(r'ENEMYPOS guest: MULE (\w+) stayed where it was', log(1))); report['not_moved_by_teleport'] = sorted(riders)
    riding = {k for a, b in raw for side in (a, b) for k, v in side.items() if v['rides']}; report['riders'] = sorted(riding); riders |= riding   # a truck patrol is each game's own
    for a, b in raw:
        gaps = {k: round(math.dist(a[k]['at'][:2], b[k]['at'][:2]), 2) for k in a if k in b and k not in riders and a[k]['state'] not in (3, 4, 5) and b[k]['state'] not in (3, 4, 5) and b[k]['metres'] > 3 and a[k]['metres'] <= 70}   # the host sends those within 80 m of a player: the ones well inside
        rounds.append({'compared': len(gaps), 'largest_m': max(gaps.values()) if gaps else None, 'gaps': gaps})
    report['rounds'] = rounds
    largest = [r['largest_m'] for r in rounds if r['largest_m'] is not None]; report['largest_per_round'] = largest
    check('something_compared', len(largest) >= 6)
    check('within_6_m_in_most_rounds', len(largest) >= 6 and sum(g <= 6 for g in largest) >= len(largest) - 2)
    report['guest_moves'] = len(re.findall(r'ENEMYPOS guest: MULE \w+ teleported', log(1)))
    report['guest_lines'] = re.findall(r'^ENEMYPOS .*', log(1), re.M)[-8:]; report['host_lines'] = re.findall(r'^ENEMYPOS .*', log(0), re.M)[-3:]
    check('host_moves_nothing', 'ENEMYPOS guest' not in log(0) and 'sent walking' not in log(0))
    goal = re.findall(r'ENEMYGOAL guest: writes (\d+) refused (\d+) walking now (\d+) teleports (\d+)(.*)', log(1))
    if goal: report['goal'] = dict(writes=int(goal[-1][0]), refused=int(goal[-1][1]), teleports=int(goal[-1][3]), reasons=goal[-1][4].strip('; '))
    if GOAL: check('guest_sends_mules_walking', bool(goal) and int(goal[-1][0]) > 0)
    else: check('no_forced_destination_without_the_key', not goal and 'sent walking' not in log(1))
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
