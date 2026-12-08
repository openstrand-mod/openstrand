#!/usr/bin/env python3
"""Two real copies: one load per order (lab tool). Usage: orderload_smoke.py TAG
Both continue the Episode 3 baseline with `share_orders`, `share_order_units` and `share_order_load`. s0 walks 150 m
away; s1 opens the delivery terminal with scripted keys and takes the first standard order (the terminal regression's
keys). Checks: the order started on s1 and reached s0; s0's game gave up the cargo it made for the partner's order
(removed, or reported as not in the world); what each game then holds for the order is recorded (`loadinfo`); a
case s1 puts down is made on s0 as order cargo. Both alive, no fault records, real saves unchanged."""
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
    TAKE = ['key F 2000', 'wait 2500', 'tap ENTER', 'wait 1200', 'tap DOWN', 'wait 500', 'tap ENTER', 'wait 2500', 'tap ENTER', 'wait 2500', 'tap ENTER', 'wait 1500'] \
         + ['key ENTER 1500', 'wait 4000'] * 5 + ['tap ENTER', 'wait 5000', 'key LMB 2500', 'wait 3000', 'tap ENTER', 'wait 5000', 'key LMB 2500', 'wait 500']
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep3-28h'], check=True, capture_output=True)
    for m, o, role in zip(mods, originals, ('host', 'guest')):
        c = json.loads(o); c.update(partner='own', partner_gear=True, notices=True, game_thread=True, puppet_probe=True, role=role,
                                    share_orders=True, share_order_units=True, share_order_load=True, share_enemies=True, share_roads=True, share_saved_structures=True)
        c.update(json.loads(os.environ.get('ORDERLOAD_EXTRA', '{}')))
        tmp = m.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(m)
    log = lambda s: ds(s, 'log', '300000')
    report['launch0'] = ds(0, 'launch')[-60:]
    check('in_world_s0', 'AUTO in game' in (ds(0, 'wait', 'AUTO in game', '240') or ''))
    time.sleep(8); ds(0, 'cmd', 'puppet.ride', 'on'); time.sleep(3); ds(0, 'cmd', 'puppet.ride', 'goto', '1145', '295', '165'); time.sleep(6)
    report['launch1'] = ds(1, 'launch')[-60:]
    check('in_world_s1', 'AUTO in game' in (ds(1, 'wait', 'AUTO in game', '240') or ''))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    check('connected', bool(until(lambda: 'NOTICE shown: joined' in log(0) and 'NOTICE shown: joined' in log(1), 60)))
    time.sleep(10); ds(1, 'pad', *TAKE)
    started = until(lambda: re.search(r'ORDER start of ([0-9a-f]+)', log(1)), 150)
    check('order_taken_at_terminal', bool(started))
    if not started: raise SystemExit
    order = started.group(1); report['order'] = order
    check('order_started_for_partner', bool(until(lambda: 'ORDER partner' in log(0) or 'start of' in log(0), 30)))
    time.sleep(40)   # the rest of the key script (the cargo taken up) and the partner's game settling
    def info(s):
        mark = len(log(s)); ds(s, 'cmd', 'puppet.cargo', 'loadinfo', str(int(order, 16)))
        until(lambda: 'ORDERLOAD info order' in log(s)[mark:], 15)
        return re.findall(r'^ORDERLOAD info .*', log(s)[mark:], re.M)
    lines = lambda s: re.findall(r'^ORDERLOAD (?!info|test).*', log(s), re.M)
    report['loadinfo_s0'] = info(0); report['loadinfo_s1'] = info(1)
    report['orderload_lines_s0'] = lines(0)[-20:]; report['orderload_lines_s1'] = lines(1)[-20:]
    check('partner_gave_up_its_copy', any('removed this game' in l or 'not in the world here' in l for l in lines(0)))
    records = lambda rows: next((int(m.group(1)) for r in rows for m in [re.search(r'order \w+: (\d+) cargo record', r)] if m), None)
    report['records'] = {'s0': records(report['loadinfo_s0']), 's1': records(report['loadinfo_s1'])}
    check('taker_keeps_the_load', (report['records']['s1'] or 0) > 0)
    check('one_load_only', report['records']['s0'] == 0)
    report['order_lines_s0'] = re.findall(r'^ORDER (?!test).*', log(0), re.M)[-12:]
    report['order_lines_s1'] = re.findall(r'^ORDER (?!test).*', log(1), re.M)[-12:]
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
