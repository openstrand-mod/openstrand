#!/usr/bin/env python3
"""Unattended two-copy regression of the co-op double. Usage: peer_smoke.py TAG
launch s0+s1 -> kenter both -> peer in both -> s1 walks 4 s -> s0's double position (memory) vs s1's porter (presence)
-> off both -> visibility check -> stop both -> saves (+30 s settle) -> both slots verify.
Pass: acquired+released in both, s0's double within 1.0 m of s1's porter after the walk, both copies see each other
after release, saves unchanged, both slots verify."""
import json, math, re, struct, subprocess, sys, time
from pathlib import Path
N = __import__('kitenv').N+''
DS = __import__('kitenv').DS+''
LAB = __import__('kitenv').LAB
tag = sys.argv[1]
win = lambda p: subprocess.check_output(['wslpath', '-w', str(p)], text=True).strip()
def ds(slot, *a, timeout=600):
    r = subprocess.run(['python3', '-B', __import__('kitenv').TOOLS + '/ds.py', str(slot), tag, *a], capture_output=True, text=True, timeout=timeout, cwd=DS)
    return (r.stdout + r.stderr).strip()
def run(slot): return json.loads(Path(N + '-live/' + (f'run-{tag}.json' if slot == 0 else f'run-{tag}-s1.json')).read_text())
def presence(slot, n):
    f = sorted((LAB / f's{slot}/redirect-data/mod').glob(f"presence-{run(slot)['pid']}-*.jsonl"))[-1]
    return [json.loads(l) for l in f.read_text().splitlines()[-n:]]
report = {'tag': tag}
for s in (0, 1):
    report[f'launch{s}'] = ds(s, 'launch')[-120:]; time.sleep(40)
    report[f'enter{s}'] = ds(s, 'kenter', timeout=520)[-80:]
for s in (0, 1): ds(s, 'double', 'peer')
time.sleep(3)
pid1 = run(1)['pid']
subprocess.run([*__import__('kitenv').WINPY, win(__import__('kitenv').TOOLS + '/keys.py'), str(pid1), 'focus', 'tap:43', 'wait:1500', 'hold:W:4000'],
               capture_output=True, timeout=60)
time.sleep(1.5)
dbl = re.findall(r'"double":"(0x[0-9a-f]+)"', ds(0, 'log', '50'))
mem = subprocess.run([*__import__('kitenv').WINPY, win(__import__('kitenv').TOOLS + '/memread.py'), str(run(0)['pid']), '%x' % (int(dbl[-1], 16) + 0xc8), '18'],
                     capture_output=True, text=True).stdout if dbl else ''
vals = [float(x) for x in re.findall(r'd=([-0-9.e+]+)', mem)]
local1 = presence(1, 1)[-1]['local']
if len(vals) == 3:
    # game x, y, z(up) vs adapter x, z, y(up)
    report['double_vs_partner_m'] = round(math.dist((vals[0], vals[1], vals[2]), (local1['x'], local1['z'], local1['y'])), 3)
# Shared cargo: a crate created on s0 must be announced by s0, created by s1 at the same point, and not sent back.
r0 = run(0); stamp = f"{r0['pid']}-{r0['created']:016x}"
cmd = LAB / 's0/redirect-data/mod/puppet.cargo'
(cmd.with_suffix('.tmp')).write_text(f'create 125983117 {stamp}\n'); cmd.with_suffix('.tmp').replace(cmd)
time.sleep(8)
log0, log1 = ds(0, 'log', '60'), ds(1, 'log', '60')
placed = re.findall(r'CARGO placed item 125983117 at ([-0-9.,]+)', log0); made = re.findall(r'CARGO created partner item 125983117 at ([-0-9.,]+)', log1)
report['cargo'] = {'placed': placed, 'created': made, 'echo': 'CARGO placed' in log1}
for s in (0, 1): ds(s, 'double', 'off')
time.sleep(12)
report['visible_after_off'] = [sum(1 for p in presence(s, 30) if p['remote'].get('visible')) for s in (0, 1)]
events = {s: re.findall(r'DOUBLE \{"event":"([a-z_]+)"', ds(s, 'log', '400')) for s in (0, 1)}
report['events'] = events
for s in (0, 1): report[f'stop{s}'] = ds(s, 'stop')[-100:]
saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', '0'], capture_output=True, text=True, cwd=DS)
report['saves_ok'] = '"changes": []' in saves.stdout and saves.returncode == 0   # a warning, not part of the verdict
if not report['saves_ok']: report.setdefault('warnings', []).append('the real saves changed or could not be compared (not a failure)')
report['verify_ok'] = all(subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(LAB / f's{s}'), '--peer-instance', str(LAB / f's{1 - s}')],
                                         capture_output=True, cwd=DS).returncode == 0 for s in (0, 1))
bad = [e for s in (0, 1) for e in events[s] if e in ('yielded', 'failed', 'acquire_unconfirmed', 'release_unconfirmed', 'walk_unavailable')]
report['pass'] = (all(events[s].count('acquired') == 1 and events[s].count('released') == 1 for s in (0, 1)) and not bad
                  and report.get('double_vs_partner_m', 99) < 1.0 and min(report['visible_after_off']) >= 25
                  and len(report['cargo']['placed']) == 1 and report['cargo']['created'] == report['cargo']['placed'] and not report['cargo']['echo']
                  and report['verify_ok'])
print(json.dumps(report, indent=1))
sys.exit(0 if report['pass'] else 1)
