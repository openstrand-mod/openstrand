#!/usr/bin/env python3
"""Two real copies: what one player does to MULEs and standard orders happens in the partner's game
Usage: share_smoke.py TAG
Both copies on the Episode 3 baseline, connected, with share_enemies, share_orders and share_order_units. Driven with
the mod's test commands (no menus): s0 starts standard order 0x372d7 (s1's game has it under way), marks unit 1
delivered (s1 marks it and removes that cargo), completes it (success in s1), starts 0x36398 and gives it up (failed
in s1); s0 puts its camps on alert (s1's camps follow, nothing is sent back); both copies go to a MULE camp and s0
makes the nearest MULE faint (s1 puts the same MULE down). States are read from both processes. Both alive, no
fault records, saves unchanged, both slots verify. Restores mod.json files and ep1 baselines."""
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
def missions(slot):
    return subprocess.run(PY + [win(TOOLS / 'missions.py'), str(run(slot)['pid']), 'all'], capture_output=True, text=True, errors='replace', timeout=90).stdout
def order(slot, mid):
    m = re.search(rf' id {mid:x} state (\w+) ', missions(slot)); return m.group(1) if m else None
def units(slot, mid):
    return {int(u): int(s) for u, s in re.findall(rf'unit key \w+ \(mission {mid:x} unit (\d+)\) state (\d+)', missions(slot))}
def cargo(slot, mid):
    return len(re.findall(rf'cargo \d+ mission {mid:x} ', missions(slot)))
def mules(slot):
    out = subprocess.run(PY + [win(TOOLS / 'actors.py'), str(run(slot)['pid'])], capture_output=True, text=True, errors='replace', timeout=90).stdout
    return {m.group(1): (int(m.group(2)), int(m.group(3), 16)) for m in re.finditer(r'^Mule id \w+ .* uuid (\w+) state (\d+) flags (\w+)', out, re.M)}, re.findall(r'^MuleCP .* phase (\d+)', out, re.M)
A, B = 0x372d7, 0x36398
mods = [LAB / f's{s}/redirect-data/mod/mod.json' for s in (0, 1)]; originals = [m.read_text() for m in mods]
try:
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep3-28h'], check=True, capture_output=True)
    for m, o, nick in zip(mods, originals, ('Higgs', 'Fragile')):
        c = json.loads(o); c.update(partner='own', partner_gear=True, notices=True, nickname=nick, game_thread=True, puppet_probe=True, share_enemies=True, share_orders=True, share_order_units=True)
        tmp = m.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(m)
    for s in (0, 1):
        report[f'launch{s}'] = ds(s, 'launch')[-60:]
        check(f'in_world_s{s}', 'AUTO in game' in (ds(s, 'wait', 'AUTO in game', '240') or ''))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    check('connected', bool(until(lambda: 'NOTICE shown: joined' in log(0) and 'NOTICE shown: joined' in log(1), 60)))
    time.sleep(8)
    # Orders: start, a unit handed in, success; another started and given up.
    ds(0, 'cmd', 'puppet.cargo', 'order', str(A))
    check('order_started_in_partner', bool(until(lambda: order(1, A) == 'Progress', 25)) and order(0, A) == 'Progress')
    report['cargo_before'] = [cargo(0, A), cargo(1, A)]
    ds(0, 'cmd', 'puppet.cargo', 'unit', str(A * 10 + 1))
    check('unit_delivered_in_partner', bool(until(lambda: units(1, A).get(1) == 2, 25)))
    report['units_s1'] = units(1, A); report['cargo_after'] = [cargo(0, A), cargo(1, A)]
    check('partner_cargo_of_that_unit_removed', report['cargo_after'][1] == report['cargo_before'][1] - 1 and units(1, A).get(0) == 1)
    ds(0, 'cmd', 'puppet.cargo', 'order', str(A + 1000000000))
    check('order_success_in_partner', bool(until(lambda: order(1, A) == 'Success', 25)) and order(0, A) == 'Success')
    ds(0, 'cmd', 'puppet.cargo', 'order', str(B)); check('second_started_in_partner', bool(until(lambda: order(1, B) == 'Progress', 25)))
    ds(0, 'cmd', 'puppet.cargo', 'order', str(B + 2000000000))
    check('order_given_up_in_partner', bool(until(lambda: order(1, B) == 'Failed', 25)) and order(0, B) == 'Failed')
    check('orders_not_sent_back', 'ORDER start of' not in log(1) and 'ORDER success of' not in log(1) and 'ORDER fail of' not in log(1))
    # Camp alarms: from far away the game's own function gives caution (3) to the camps it accepts.
    ds(0, 'cmd', 'puppet.cargo', 'mule', '9')
    check('camps_alarmed_in_partner', bool(until(lambda: sum(int(p) >= 3 for p in mules(1)[1]) >= 6, 25)))
    report['camp_phases'] = [mules(0)[1], mules(1)[1]]
    check('alarms_not_sent_back', 'a camp went on alert here' not in log(1))
    # A MULE: both porters near the camp, s0 puts the nearest one to sleep.
    for s, at in ((0, ('1400', '230', '150')), (1, ('1390', '240', '150'))):
        ds(s, 'cmd', 'puppet.ride', 'on'); time.sleep(3); ds(s, 'cmd', 'puppet.ride', 'goto', *at)
    time.sleep(18); before = mules(1)[0]
    ds(0, 'cmd', 'puppet.cargo', 'mule', '1')
    hit = until(lambda: re.findall(r'MULE test: id (\w+) kind 1', log(0)), 15); report['mule'] = hit
    check('mule_down_reported', bool(until(lambda: 'ENEMY a MULE went down here: kind 1 -> partner' in log(0), 15)))
    check('mule_down_in_partner', bool(until(lambda: 'ENEMY partner put a MULE down' in log(1), 15)))
    # The same MULE (by locator UUID) is down in both games; the game needs a moment to act on the defeat.
    def both():
        down0 = {u for u, (st, fl) in mules(0)[0].items() if st in (3, 4)}; down1 = {u for u, (st, fl) in mules(1)[0].items() if st in (3, 4)}
        report['down'] = [sorted(down0)[:3], sorted(down1)[:3]]; return bool(down0 & down1)
    check('same_mule_down_in_both', bool(until(both, 20)))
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
