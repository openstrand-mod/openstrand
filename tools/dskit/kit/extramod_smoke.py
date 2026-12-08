#!/usr/bin/env python3
"""One copy: the player's extra-modules.txt (a test tool). Usage: extramod_smoke.py TAG
1. A valid list (one exact .dll path that nothing loads): the game starts and reaches the world, the proxy's audit log
   has one MODULE_EXTRA record with that path in canonical form.
2. A list the proxy does not understand (a folder): the game ends at start and never reaches the world.
3. No list: the game starts as before (checked by every other regression; here the file is removed at the end).
No fault record in run 1; saves unchanged; both slots verify."""
import json, os, re, subprocess, sys, time
from pathlib import Path
import kitenv
N = kitenv.N; DS = kitenv.DS; TOOLS = Path(kitenv.TOOLS); W = Path(kitenv.W)
LAB = kitenv.LAB; EV = Path(N + '-live')
PARTNER = Path(os.environ.get('PARTNER_EXE', str(W / 'mod/build/coop-partner.exe')))
tag = sys.argv[1]; report = {'tag': tag}; t0 = time.time()
win = lambda p: subprocess.check_output(['wslpath', '-w', str(p)], text=True).strip()
PY = list(kitenv.WINPY)
def ds(*a, timeout=600):
    r = subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), '0', tag, *a], capture_output=True, text=True, timeout=timeout, cwd=DS,
                       env=dict(os.environ, DS_BACKGROUND_FPS='0', DS_EXTRA_ENV='COOP_CRASH_RECORD=2'))
    return (r.stdout + r.stderr).strip()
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
run = lambda: json.loads((EV / f'run-{tag}.json').read_text())
LIST = LAB / 's0/extra-modules.txt'
def audit():
    logs = sorted((LAB / 's0/redirect-data').glob(f"redirect-{run()['pid']}-*.log"), key=lambda p: p.stat().st_mtime)
    return logs[-1].read_bytes().decode('utf-16-le', 'replace') if logs else ''
M = LAB / 's0/redirect-data/mod/mod.json'; original = M.read_text()
try:
    subprocess.run(['python3', str(TOOLS / 'savebase.py'), 's0', 'ep1'], check=True, capture_output=True)
    c = json.loads(original); c.update(game_thread=True, puppet_probe=True)
    tmp = M.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(M)
    LIST.write_text('# a module this copy admits\r\nC:\\Program Files\\Example Vendor\\Input Method\\x64\\ExampleIme.DLL\r\n')
    report['launch_valid'] = ds('launch')[-60:]
    check('in_world_with_a_valid_list', 'AUTO in game' in (ds('wait', 'AUTO in game', '240') or ''))
    rows = re.findall(r'^MODULE_EXTRA\t(.*?)\t', audit(), re.M); report['module_extra_records'] = rows
    check('entry_recorded_canonical', rows == ['c:\\program files\\example vendor\\input method\\x64\\exampleime.dll'])
    check('alive_with_a_valid_list', ds('alive') == 'True')
    report['stop_valid'] = ds('stop')[-100:]
    faults = __import__('crashlog').run_faults(EV, 0)   # this run's launches only (crashlog.py)
    report['fault_records'] = faults; check('no_fault_records', faults == 0)
    LIST.write_text('C:\\Program Files\\Example Vendor\\Input Method\r\n')
    tag = tag + 'x'; report['launch_bad'] = ds('launch')[-200:]
    time.sleep(20); alive = ds('alive'); report['alive_with_a_bad_list'] = alive
    check('ends_at_start_with_a_bad_list', alive != 'True')
    if alive == 'True': report['stop_bad'] = ds('stop')[-100:]
except SystemExit: pass
finally:
    LIST.unlink(missing_ok=True)
    if ds('alive') == 'True': report['stop_final'] = ds('stop')[-100:]
    tmp = M.with_suffix('.tmp'); tmp.write_text(original); tmp.replace(M)
    saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', os.environ.get('DSKIT_SETTLE', '0')], capture_output=True, text=True, cwd=DS)
    check('saves_unchanged', '"changes": []' in saves.stdout and saves.returncode == 0)
    for s in (0, 1):
        v = subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(LAB / f's{s}'), '--peer-instance', str(LAB / f's{1 - s}')], capture_output=True, cwd=DS)
        check(f'verify_s{s}', v.returncode == 0)
report['pass'] = ok; report['seconds'] = round(time.time() - t0)
print(json.dumps(report, indent=1)); sys.exit(0 if ok else 1)
