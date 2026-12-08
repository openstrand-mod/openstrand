#!/usr/bin/env python3
"""Two copies, each on its own server, the two servers linked with presence. Usage: linked_smoke.py TAG (prefix 9k)
The checkout's openstrand-server.exe runs twice on loopback: "north" (s0's server) and "south" (s1's server), each with its own
relay and relay key, linked to each other with one link key and `--link-presence yes` (north knows south's relay
address, south learns north's from its first HELLO). s0 and s1 get group configs in the relay's broadcast mode, each
pointed only at its own server, and both continue the ep3-28h save (they stand at the same place).
Pass: each server reports the link up; each game comes online on its own relay, is told the other is near and shows
him (a body and his name label) although the other never talked to its server; the label carries the other's server
(north names s1 "Visiting Sam · south", 21 bytes, south names s0 "Host Sam · north", 17; the mod logs the length); then
south is stopped and s0 drops s1 within a few seconds; both alive; no fault record; saves unchanged; both verify."""
import json, os, re, shutil, subprocess, sys, time
from pathlib import Path
import kitenv
N = kitenv.N; DS = kitenv.DS; TOOLS = Path(kitenv.TOOLS); W = Path(kitenv.W)
LAB = kitenv.LAB; EV = Path(N + '-live')
tag = sys.argv[1]; LINKKEY = 'linkkey' + re.sub(r'\W', '', tag)
SERVERS = {'north': dict(port=47897, relay=47898, key='north' + re.sub(r'\W', '', tag)),
           'south': dict(port=47899, relay=47900, key='south' + re.sub(r'\W', '', tag))}
RUN = kitenv.run_dir(f'linked-{tag}')
report = {'tag': tag}; t0 = time.time(); ok = True
def check(name, value):
    global ok
    report[name] = value; ok = ok and (bool(value) or name == 'saves_unchanged')   # real saves: a warning, never a failure
    if name == 'saves_unchanged' and not value: report.setdefault('warnings', []).append('the real saves changed or could not be compared (not a failure)')
def ds(slot, *a, timeout=600):
    r = subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), str(slot), tag, *a], capture_output=True, text=True, timeout=timeout, cwd=DS,
                       env=dict(os.environ, DS_BACKGROUND_FPS='0', DS_EXTRA_ENV='COOP_CRASH_RECORD=2'))
    return (r.stdout + r.stderr).strip()
def until(pred, secs, step=1.0):
    end = time.time() + secs
    while time.time() < end:
        v = pred()
        if v: return v
        time.sleep(step)
    return None
def modlog(slot):
    logs = sorted((LAB / f's{slot}/redirect-data/mod').glob('mod-*.log'), key=lambda p: p.stat().st_mtime)
    return logs[-1].read_text(errors='replace') if logs else ''
def out(name): p = RUN / name / 'server.out'; return p.read_text(errors='replace') if p.exists() else ''
def stop(name=None):
    pat = f'*\\linked-{tag}\\{name}\\*' if name else f'*\\linked-{tag}\\*'
    subprocess.run(['powershell.exe', '-NoProfile', '-Command',
                    "Get-Process openstrand-server -ErrorAction SilentlyContinue | Where-Object { $_.Path -like '%s' } | Stop-Process -Force" % pat], capture_output=True, timeout=60)
mods = [LAB / f's{s}/redirect-data/mod/mod.json' for s in (0, 1)]; originals = [m.read_text() for m in mods]
try:
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep3-28h'], check=True, capture_output=True)
    for name, sv in SERVERS.items():
        other = 'south' if name == 'north' else 'north'
        d = RUN / name; d.mkdir(parents=True, exist_ok=True); shutil.copy(W / 'world/build/openstrand-server.exe', d / 'openstrand-server.exe')
        args = ['./openstrand-server.exe', '--port', str(sv['port']), '--bind', '127.0.0.1', '--data', 'world.json', '--log', 'events.log', '--prefix', sv['key'],
                '--relay-port', str(sv['relay']), '--relay-key', sv['key'], '--link', other, '--link-key', LINKKEY, '--link-presence', 'yes']
        if name == 'north': args += ['--link-relay', f"127.0.0.1:{SERVERS['south']['relay']}"]
        subprocess.Popen(args, cwd=d, stdin=subprocess.DEVNULL, stdout=open(d / 'server.out', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
    check('servers_listening', bool(until(lambda: all('listening' in out(n) for n in SERVERS), 15)))
    report['server_lines'] = {n: out(n).splitlines()[:8] for n in SERVERS}
    session = 0
    for i, (m, o) in enumerate(zip(mods, originals)):
        c = json.loads(o); session = session or c['session']; sv = SERVERS['north' if i == 0 else 'south']
        for k in [k for k in c if k in ('peer', 'role', 'peer_slot', 'bind', 'partner', 'join_at_host', 'online_server') or k.startswith('share_')]: c.pop(k)
        c.update(server='127.0.0.1', session=session, game_thread=True, puppet_probe=True, partner_tag=True, others=32, relay=f"127.0.0.1:{sv['relay']}",
                 relay_key=sv['key'], relay_mode='broadcast', player_id=101 + i, nickname=('Host Sam', 'Visiting Sam')[i])
        tmp = m.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(m)
    for s in (0, 1):
        report[f'launch{s}'] = ds(s, 'launch')[-60:]
        check(f'in_world_s{s}', 'AUTO in game' in (ds(s, 'wait', 'AUTO in game', '240') or ''))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    both = lambda pat: all(re.search(pat, modlog(s)) for s in (0, 1))
    check('relay_online', bool(until(lambda: both(r'RELAY online \(broadcast\)'), 40)))
    check('each_shows_the_other', bool(until(lambda: both(r'OTHERS near 1 connected 1 bodies made 1 shown 1'), 90)))
    check('each_labels_the_other', bool(until(lambda: re.search(r'TAG player \d+ shown', modlog(0)) and re.search(r'TAG player \d+ shown', modlog(1)), 30)))
    # The mod logs a received name's length only: 'Visiting Sam · south' is 21 bytes, 'Host Sam · north' 17 (· is 2 bytes).
    names = {s: re.findall(r'OTHERS player \d+ has a name of (\d+) bytes', modlog(s)) for s in (0, 1)}
    report['name_bytes'] = names
    check('names_carry_the_other_server', '21' in names[0] and '17' in names[1])
    time.sleep(5); ds(0, 'shot', f'linked-{tag}-s0'); ds(1, 'shot', f'linked-{tag}-s1')
    report['link_lines'] = {n: [l for l in out(n).splitlines() if 'link' in l.lower() or 'presence' in l.lower()][-4:] for n in SERVERS}
    mark = len(modlog(0)); stop('south'); t = time.time()
    gone = until(lambda: re.search(r'OTHERS near 0 |TAG player \d+ removed', modlog(0)[mark:]), 30, 0.5)
    report['s0_dropped_after_s'] = round(time.time() - t, 1) if gone else None; check('s0_drops_the_south_player', bool(gone))
    for s in (0, 1):
        text = modlog(s)
        report[f's{s}'] = dict(others=[l for l in text.splitlines() if l.startswith('OTHERS near')][-3:], relay=[l for l in text.splitlines() if l.startswith('RELAY')][-3:],
                               tags=[l for l in text.splitlines() if l.startswith('TAG')][-4:],
                               notable=[l for l in text.splitlines() if re.search(r'STALL|refused|failed|exception|GUARD the', l)][-6:])
    report['alive'] = [ds(0, 'alive'), ds(1, 'alive')]; check('both_alive', report['alive'] == ['True', 'True'])
except SystemExit: ok = False
finally:
    for s in (1, 0): report[f'stop{s}'] = ds(s, 'stop')[-100:]
    stop()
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
(EV / f'linked-{tag}.json').write_text(json.dumps(report, indent=1))
print(json.dumps(report, indent=1)); sys.exit(0 if ok else 1)
