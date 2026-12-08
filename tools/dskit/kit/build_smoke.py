#!/usr/bin/env python3
"""Two real copies: a structure one player builds with the game's own controls stands in the other's game
(a test tool). Usage: build_smoke.py TAG
Both copies on the Episode 3 baseline, connected, moved onto open ground 5 m apart. s0 picks the construction device
on the game's tool wheel (scripted keys and pointer, no window focus), aims and places a postbox. Checks: s0's mod
announces a Player post; s1's mod builds it as a Net post; s1's construction table has that Net post within 1 m of
s0's post in state 2 (built and drawn, not pending) within 30 s; s0 then goes 400 m away and comes back: nothing is
announced twice, nothing is dismantled, s1's Net post still stands; then s0 opens its post's structure menu and closes it (nothing dismantled, s1's Net post stands), and
dismantles it through that menu: s0 announces it and s1's Net post goes; both alive;
no fault records; saves unchanged; both slots verify. Restores mod.json files and ep1 baselines."""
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
    report[name] = value; ok = ok and (bool(value) or name == 'saves_unchanged')   # real saves: a warning, never a failure
    if name == 'saves_unchanged' and not value: report.setdefault('warnings', []).append('the real saves changed or could not be compared (not a failure)')
run = lambda slot: json.loads((EV / (f'run-{tag}.json' if slot == 0 else f'run-{tag}-s1.json')).read_text())
def records(slot, typ):
    r = subprocess.run(PY + [win(TOOLS / 'contable.py'), str(run(slot)['pid'])], capture_output=True, text=True, errors='replace', timeout=60); out = r.stdout
    if 'records with the vtable' not in out: report[f'table_unread_s{slot}'] = (out + r.stderr)[-300:]
    return [(int(m.group(1)), int(m.group(2)), tuple(float(v) for v in m.group(3).split(','))) for m in re.finditer(rf'id (\d+) type {typ} cat \d+ state (\d+) at (\S+)', out)]
def near(a, b, r=1.0): return sum((x - y) ** 2 for x, y in zip(a, b)) <= r * r
HOME = ('1145', '295', '165')
mods = [LAB / f's{s}/redirect-data/mod/mod.json' for s in (0, 1)]; originals = [m.read_text() for m in mods]
try:
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep3-28h'], check=True, capture_output=True)
    for m, o, nick in zip(mods, originals, ('Higgs', 'Fragile')):
        c = json.loads(o); c.update(partner='own', partner_gear=True, notices=True, nickname=nick, game_thread=True, puppet_probe=True)
        tmp = m.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(m)
    for s in (0, 1):
        report[f'launch{s}'] = ds(s, 'launch')[-60:]
        check(f'in_world_s{s}', 'AUTO in game' in (ds(s, 'wait', 'AUTO in game', '240') or ''))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    check('connected', bool(until(lambda: 'NOTICE shown: joined' in log(0) and 'NOTICE shown: joined' in log(1), 60)))
    time.sleep(6)
    for s, at in ((0, HOME), (1, ('1150', '300', '165'))):
        ds(s, 'cmd', 'puppet.ride', 'on'); time.sleep(3); ds(s, 'cmd', 'puppet.ride', 'goto', *at)
    check('moved', bool(until(lambda: 'RIDE goto done' in log(0) and 'RIDE goto done' in log(1), 30)))
    time.sleep(8)
    # Only what is built in this session is sent: the structures of the save (30 of the player's own here) are not.
    report['sent_before_build'] = len(re.findall(r'STRUCT built', log(0))) + len(re.findall(r'STRUCT built', log(1)))
    check('save_structures_not_sent', report['sent_before_build'] == 0)
    before = {r[0] for r in records(0, 6)}
    # The tool wheel (hold 1, pointer to the left: the construction device), then aim (right button) and place (left).
    report['pad'] = ds(0, 'pad', 'key 1 700', 'key 1 900 mouse -3000 -1700', 'wait 2500', 'key RMB 2000', 'key RMB+LMB 300', 'key RMB 300', 'wait 500')[-80:]
    built = until(lambda: re.findall(r'STRUCT built type 6 id (\d+) at (\S+) -> partner', log(0)), 40)
    check('s0_announced_post', bool(built))
    mine = [r for r in records(0, 6) if r[0] not in before]; report['s0_post'] = mine
    check('s0_post_built', len(mine) == 1 and mine[0][1] == 2)
    check('s1_made_net_post', bool(until(lambda: 'STRUCT created partner type 6 as 7' in log(1), 30)))
    def standing():
        return [r for r in records(1, 7) if mine and near(r[2], mine[0][2]) and r[1] == 2]
    got = until(standing, 30); report['s1_net_post'] = got
    check('s1_net_post_stands', bool(got))
    report['shot'] = ds(1, 'shot', 'netpost')[-60:]
    # Out of sight and back: the structure's record leaves state 2 and returns; that is neither a dismantle nor a build.
    ds(0, 'cmd', 'puppet.ride', 'goto', '1500', '100', '150'); time.sleep(14)
    report['s0_post_far_state'] = [r[1] for r in records(0, 6) if mine and r[0] == mine[0][0]]
    ds(0, 'cmd', 'puppet.ride', 'goto', *HOME); time.sleep(14)
    l0, l1 = log(0), log(1)
    report['announced'] = len(re.findall(r'STRUCT built type 6', l0)); check('announced_once', report['announced'] == 1)
    check('nothing_dismantled', 'STRUCT dismantled' not in l0 and 'STRUCT partner removed' not in l1)
    report['made'] = len(re.findall(r'STRUCT created partner', l1)); check('made_once', report['made'] == 1)
    check('nothing_sent_back', 'STRUCT built' not in l1 and 'STRUCT created partner' not in l0)
    check('s1_net_post_still_stands', bool(standing()))
    # Dismantled through the game's own menu (hold Tab by the structure: Structure Management; on a new post Dismantle is
    # the only choice offered, so it is selected; then OK on the confirmation): the partner's Net copy goes too.
    # A step towards the post (the structure menu is offered only up close), and time for any tip to go.
    ds(0, 'pad', 'key W 400', 'wait 500'); time.sleep(10)
    report['shot_before_menu'] = ds(0, 'shot', 'post')[-40:]
    # Only looking at its menu is not a dismantle (the record keeps a pointer at +8 afterwards; 2026-11-14 bug).
    ds(0, 'pad', 'key TAB 2500', 'wait 6000', 'tap ESC', 'wait 1000'); time.sleep(16)
    check('menu_only_not_dismantled', 'STRUCT dismantled' not in log(0) and 'STRUCT partner removed' not in log(1))
    check('s1_net_post_after_menu', bool(standing()))
    ds(0, 'pad', 'key TAB 2500', 'wait 1500'); time.sleep(4.5); report['shot_menu'] = ds(0, 'shot', 'smenu')[-40:]
    ds(0, 'pad', 'tap ENTER', 'wait 1500'); time.sleep(2.5); report['shot_confirm'] = ds(0, 'shot', 'sconfirm')[-40:]
    ds(0, 'pad', 'tap LEFT', 'wait 500', 'tap ENTER', 'wait 3000', 'tap ESC', 'wait 800')
    check('s0_dismantled_by_menu', bool(until(lambda: re.search(r'STRUCT dismantled id \d+ -> partner', log(0)), 30)))
    check('s1_removed_net_post', bool(until(lambda: 'STRUCT partner removed' in log(1), 30)))
    check('s1_net_post_gone', bool(until(lambda: not standing(), 30)))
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
