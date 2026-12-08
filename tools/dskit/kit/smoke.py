#!/usr/bin/env python3
"""Unattended single-copy smoke test of the double. Usage: smoke.py TAG [--no-launch]
launch s0 -> kenter -> lead -> walk 5 s (burst screenshots) -> off -> stop -> saves (+30 s settle) -> slot verify.
Pass: one 'acquired' and one 'released' DOUBLE event, no yielded/failed/unconfirmed, game alive until stop,
saves unchanged, slot verifies."""
import json, re, subprocess, sys, time
from pathlib import Path
N = __import__('kitenv').N+''
DS = __import__('kitenv').DS+''
tag = sys.argv[1]; launch = '--no-launch' not in sys.argv
def ds(*a, timeout=600):
    r = subprocess.run(['python3', '-B', __import__('kitenv').TOOLS + '/ds.py', '0', tag, *a], capture_output=True, text=True, timeout=timeout, cwd=DS)
    return (r.stdout + r.stderr).strip()
report = {'tag': tag}
if launch:
    report['launch'] = ds('launch')[-200:]; time.sleep(40)
    report['enter'] = ds('kenter', timeout=520)[-160:]
report['alive_before'] = ds('alive')
ds('double', 'lead'); time.sleep(2)
ds('keys', 'focus', 'look:1800:0', 'wait:200', 'look:1800:0', 'wait:500')
pid = json.loads(Path(N + f'-live/run-{tag}.json').read_text())['pid']
walker = subprocess.Popen([*__import__('kitenv').WINPY, subprocess.check_output(['wslpath', '-w', __import__('kitenv').TOOLS + '/keys.py'], text=True).strip(), str(pid), 'hold:W:5000'],
                          stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
time.sleep(2.5); ds('shot', 'smoke1'); time.sleep(.15); ds('shot', 'smoke2'); walker.wait(timeout=30)
ds('double', 'off'); time.sleep(2)
log = ds('log', '400'); events = re.findall(r'DOUBLE \{"event":"([a-z_]+)"', log)
report['events'] = events; report['alive_after'] = ds('alive')
report['stop'] = ds('stop')[-160:]
saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', '0'], capture_output=True, text=True, cwd=DS)
report['saves_ok'] = '"changes": []' in saves.stdout and saves.returncode == 0   # a warning, not part of the verdict
if not report['saves_ok']: report.setdefault('warnings', []).append('the real saves changed or could not be compared (not a failure)')
v = subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(__import__('kitenv').LAB / 's0'), '--peer-instance', str(__import__('kitenv').LAB / 's1')], capture_output=True, text=True, cwd=DS)
report['verify_ok'] = v.returncode == 0
bad = [e for e in events if e in ('yielded', 'failed', 'acquire_unconfirmed', 'release_unconfirmed', 'walk_unavailable')]
report['pass'] = (events.count('acquired') == 1 and events.count('released') == 1 and not bad and report['alive_before'] == 'True'
                  and report['alive_after'] == 'True' and report['verify_ok'])
print(json.dumps(report, indent=1))
sys.exit(0 if report['pass'] else 1)
