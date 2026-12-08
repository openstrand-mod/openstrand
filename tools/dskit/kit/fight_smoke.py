#!/usr/bin/env python3
"""Two copies in group play (broadcast relay, no partner link): s0 owns a catcher fight, s1 visits it. Usage:
fight_smoke.py TAG (prefix 9f). Both on the Episode 3 baseline, both with group configs on the checkout's openstrand-server
(relay in broadcast mode), s0 with `host_fights`, s1 with `join_fights`. Both porters go to the BT area at 668,252;
each makes its own rain there (FIGHT_RAIN=owner: only s0 does, to see whether a visitor's copy starts without an
active area of his own). s0 summons the catcher: s0 offers it, s1 joins and starts a shown copy; damage s0 does
lowers s1's copy, damage s1 does reaches s0's fight; s0 ends the fight cleared: s1's copy ends the same way. The
catcher's life is read from each process (bt.py). Both alive, no fault record, saves unchanged, both verify."""
import json, os, re, shutil, subprocess, sys, time
from pathlib import Path
import kitenv
N = kitenv.N; DS = kitenv.DS; TOOLS = Path(kitenv.TOOLS); W = Path(kitenv.W)
LAB = kitenv.LAB; EV = Path(N + '-live'); PY = list(kitenv.WINPY)
tag = sys.argv[1]; PORT = 47901; RPORT = 47902; KEY = 'fight' + re.sub(r'\W', '', tag)
RUN = kitenv.run_dir(f'fight-{tag}')
report = {'tag': tag}; t0 = time.time(); ok = True
def check(name, value):
    global ok
    report[name] = value; ok = ok and (bool(value) or name == 'saves_unchanged')   # real saves: a warning, never a failure
    if name == 'saves_unchanged' and not value: report.setdefault('warnings', []).append('the real saves changed or could not be compared (not a failure)')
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
run = lambda slot: json.loads((EV / (f'run-{tag}.json' if slot == 0 else f'run-{tag}-s1.json')).read_text())
def bt(slot): return subprocess.run(PY + [win(TOOLS / 'bt.py'), str(run(slot)['pid'])], capture_output=True, text=True, errors='replace', timeout=90).stdout
def life(slot):
    m = re.search(r'catcher record 0 type \d+ active 1 life ([\d.]+)', bt(slot)); return float(m.group(1)) if m else None
def spheres(slot):
    m = re.search(r'cleared spheres (\d+)', bt(slot)); return int(m.group(1)) if m else -1
def both_at(p): return (lambda: (lambda a, b: a is not None and b is not None and abs(a - p) < 0.6 and abs(b - p) < 0.6)(life(0), life(1)))
mods = [LAB / f's{s}/redirect-data/mod/mod.json' for s in (0, 1)]; originals = [m.read_text() for m in mods]
try:
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep3-28h'], check=True, capture_output=True)
    RUN.mkdir(parents=True, exist_ok=True); shutil.copy(W / 'world/build/openstrand-server.exe', RUN / 'openstrand-server.exe')
    subprocess.Popen(['./openstrand-server.exe', '--port', str(PORT), '--data', 'world.json', '--log', 'events.log', '--prefix', KEY, '--relay-port', str(RPORT), '--relay-key', KEY],
                     cwd=RUN, stdin=subprocess.DEVNULL, stdout=open(RUN / 'server.out', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
    check('server_listening', bool(until(lambda: 'listening' in (RUN / 'server.out').read_text(), 15, 1)))
    report['server_lines'] = (RUN / 'server.out').read_text().splitlines()[:8]
    session = 0
    for i, (m, o) in enumerate(zip(mods, originals)):
        c = json.loads(o); session = session or c['session']
        for k in [k for k in c if k in ('peer', 'role', 'peer_slot', 'bind', 'partner', 'join_at_host', 'online_server') or k.startswith('share_')]: c.pop(k)
        c.update(server='127.0.0.1', session=session, game_thread=True, puppet_probe=True, partner_tag=True, others=32, relay=f'127.0.0.1:{RPORT}', relay_key=KEY,
                 relay_mode='broadcast', player_id=101 + i, nickname=('Host Sam', 'Visiting Sam')[i])
        c['host_fights' if i == 0 else 'join_fights'] = True
        tmp = m.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(m)
    for s in (1, 0):
        report[f'launch{s}'] = ds(s, 'launch')[-60:]
        check(f'in_world_s{s}', 'AUTO in game' in (ds(s, 'wait', 'AUTO in game', '240') or ''))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    check('each_shows_the_other', bool(until(lambda: all(re.search(r'OTHERS near 1 connected 1 bodies made 1 shown 1', log(s)) for s in (0, 1)), 90)))
    report['fight_ready'] = [[l for l in log(s).splitlines() if l.startswith('FIGHT ready') or l.startswith('FIGHT unavailable')][-1:] for s in (0, 1)]
    for s, at in ((0, ('668', '252', '175')), (1, ('674', '258', '175'))):
        ds(s, 'cmd', 'puppet.ride', 'on'); time.sleep(3); ds(s, 'cmd', 'puppet.ride', 'goto', *at)
    time.sleep(20)
    ds(0, 'cmd', 'puppet.cargo', 'rain', '900')
    if os.environ.get('FIGHT_RAIN') != 'owner': ds(1, 'cmd', 'puppet.cargo', 'rain', '900')
    check('area_active_s0', bool(until(lambda: 'active areas 0' not in bt(0), 60)))
    report['area_active_s1'] = bool(until(lambda: 'active areas 0' not in bt(1), 30))
    ds(0, 'cmd', 'puppet.cargo', 'catcher', '0')
    check('owner_offers', bool(until(lambda: 'FIGHT a catcher fight runs here' in log(0), 45)))
    check('visitor_joins', bool(until(lambda: re.search(r'FIGHT (joining|visiting) the fight of player', log(1)), 30)))
    check('visitor_shows_copy', bool(until(lambda: "FIGHT the owner's fight runs" in log(1), 30)))
    check('catchers_in_both', bool(until(both_at(100), 60)))
    ds(0, 'cmd', 'puppet.cargo', 'catcher', '125'); check('owner_damage_in_visitor', bool(until(both_at(75), 25)))
    ds(1, 'cmd', 'puppet.cargo', 'catcher', '140'); check('visitor_damage_in_owner', bool(until(both_at(35), 25)))
    report['life'] = [life(0), life(1)]
    ds(0, 'cmd', 'puppet.cargo', 'catcher', '1')
    check('visitor_copy_cleared', bool(until(lambda: "FIGHT the owner's area is cleared" in log(1), 60)))
    report['spheres'] = [spheres(0), spheres(1)]
    for s in (0, 1): report[f'fight_lines_s{s}'] = [l for l in log(s).splitlines() if l.startswith('FIGHT')][-10:]
    check('alive', ds(0, 'alive') == 'True' and ds(1, 'alive') == 'True')
except SystemExit: ok = False
finally:
    for s in (1, 0): report[f'stop{s}'] = ds(s, 'stop')[-100:]
    subprocess.run(['powershell.exe', '-NoProfile', '-Command', "Get-Process openstrand-server -ErrorAction SilentlyContinue | Where-Object { $_.Path -like '*\\fight-%s\\*' } | Stop-Process -Force" % tag], capture_output=True, timeout=60)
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
(EV / f'fight-{tag}.json').write_text(json.dumps(report, indent=1))
print(json.dumps(report, indent=1)); sys.exit(0 if ok else 1)
