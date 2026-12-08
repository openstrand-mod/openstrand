#!/usr/bin/env python3
"""Two real copies started from the group configuration the real launcher writes. Usage: launchergroup_smoke.py TAG
The mod checkout's launcher runs once per copy with --dev-direct --dev-start --prepare-only: s0 with --group-host
(the group's key from --dev-session), s1 with --group-join 127.0.0.1:P (the host's port, the same key), each in the
copy's own isolation environment; it writes each copy's mod.json exactly as for a player and exits. The test starts
the checkout's openstrand-server.exe first (a joiner's launcher reads the server's rules before it writes a config) with the command line the launcher uses for a group host, bound to loopback
(the launcher binds all interfaces for other PCs; a test run stays on loopback), adds only auto_continue and
virtual_pad, and launches both copies through the test gates.
Checks: the launcher wrote group configs (no peer, server 127.0.0.1, relay at the server's port, the group key,
two different player ids, others, partner_tag, online_server on the same server); both reach the world; both come
online on the relay, each is told the other is near and shows him with his name; both sign in to the shared world
as two players; both alive; no fault record; saves unchanged; both slots verify. Restores each copy's mod.json."""
import json, os, re, shutil, subprocess, sys, time
from pathlib import Path
import kitenv
N = kitenv.N; DS = kitenv.DS; TOOLS = Path(kitenv.TOOLS); W = Path(kitenv.W)
sys.path.insert(0, DS)
LAB = kitenv.LAB; EV = Path(N + '-live')
LAUNCHER = W / 'launcher/build/openstrand.exe'
tag = sys.argv[1]; report = {'tag': tag}; t0 = time.time()
RUN = kitenv.run_dir(f'lgroup-{tag}')
PORT = 49100   # the launcher's server port for slot 0 (49100 + slot)
win = lambda p: subprocess.check_output(['wslpath', '-w', str(p)], text=True).strip()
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
ok = True
def check(name, value):
    global ok
    report[name] = value; ok = ok and (bool(value) or name == 'saves_unchanged')   # real saves: a warning, never a failure
    if name == 'saves_unchanged' and not value: report.setdefault('warnings', []).append('the real saves changed or could not be compared (not a failure)')
def run(slot): return json.loads((EV / (f'run-{tag}.json' if slot == 0 else f'run-{tag}-s1.json')).read_text())
def modlog(slot):
    logs = sorted((LAB / f's{slot}/redirect-data/mod').glob('mod-*.log'), key=lambda p: p.stat().st_mtime)
    return logs[-1].read_text(errors='replace') if logs else ''
def prepare(slot, session):
    """The launcher writes this copy's config and exits (no game). Its own error dialog would block: time-limited."""
    from common import load_profile
    from redirect_support import redirect_env
    inst = LAB / f's{slot}'; env = redirect_env(load_profile(), inst)
    group = ['--group-host'] if slot == 0 else ['--group-join', f'127.0.0.1:{PORT}']
    args = [str(LAUNCHER), '--dev-direct', '--game-dir', win(inst), '--data-dir', win(inst), '--dev-start', '--prepare-only', '--dev-session', str(session)] + group
    full = dict(os.environ, **env, WSLENV=':'.join(filter(None, [os.environ.get('WSLENV', '')] + list(env))))
    p = subprocess.Popen(args, env=full, cwd='/mnt/c', stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try: return p.wait(timeout=60)
    except subprocess.TimeoutExpired:
        p.kill(); return 'timeout (an error dialog?)'
mods = [LAB / f's{s}/redirect-data/mod/mod.json' for s in (0, 1)]; originals = [m.read_text() for m in mods]
started = []
try:
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep3-28h'], check=True, capture_output=True)
    session = 100000 + int(time.time()) % 800000; key = f'w{session}'
    RUN.mkdir(parents=True, exist_ok=True); shutil.copy(W / 'world/build/openstrand-server.exe', RUN / 'openstrand-server.exe')
    # The server runs before the launchers: a joiner's launcher reads the server's rules before it writes anything,
    # and refuses (exit 3) a server it cannot reach. launcher/core.cpp worldArguments for a group host, but bound to loopback.
    subprocess.Popen(['./openstrand-server.exe', '--port', str(PORT), '--bind', '127.0.0.1', '--prefix', key, '--data', 'world.json', '--idle-exit', '21600',
                      '--relay-port', str(PORT), '--relay-key', key, '--log', 'events.log'],
                     cwd=RUN, stdin=subprocess.DEVNULL, stdout=open(RUN / 'server.out', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
    check('server_listening', bool(until(lambda: 'listening' in (RUN / 'server.out').read_text(), 15)))
    written = []
    for s in (0, 1):
        before = mods[s].stat().st_mtime_ns
        report[f'launcher_exit_s{s}'] = prepare(s, session)
        c = json.loads(mods[s].read_text()) if mods[s].stat().st_mtime_ns != before else {}
        written.append(c)
        report[f'launcher_config_s{s}'] = {k: c.get(k) for k in ('peer', 'role', 'server', 'session', 'relay', 'relay_key', 'player_id', 'others', 'partner_tag', 'online_server', 'game_thread', 'puppet_probe')}
        check(f'launcher_wrote_group_setup_s{s}', report[f'launcher_exit_s{s}'] == 0 and 'peer' not in c and c.get('server') == '127.0.0.1'
              and c.get('session') == session and c.get('relay') == f'127.0.0.1:{PORT}' and c.get('relay_key') == key and bool(c.get('player_id'))
              and (c.get('others') or 0) > 0 and c.get('partner_tag') is True and str(c.get('online_server', '')).startswith(f'http://127.0.0.1:{PORT}/{key}/'))
        check(f'launcher_left_tests_off_s{s}', not c.get('auto_continue') and not c.get('virtual_pad'))
        if not report[f'launcher_wrote_group_setup_s{s}']: raise SystemExit
    check('two_player_ids', written[0]['player_id'] != written[1]['player_id'])
    for s, c in enumerate(written):
        c.update(auto_continue=True, virtual_pad=True)          # the only additions: unattended load of the save
        tmp = mods[s].with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(mods[s])
    for s in (0, 1):
        report[f'launch{s}'] = ds(s, 'launch')[-100:]; started.append(s)
        check(f'in_world_s{s}', 'AUTO in game' in (ds(s, 'wait', 'AUTO in game', '240') or ''))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    both = lambda pat: all(re.search(pat, modlog(s)) for s in (0, 1))
    check('relay_online', bool(until(lambda: both('RELAY online'), 60)))
    check('each_shows_the_other', bool(until(lambda: both(r'OTHERS near 1 connected 1 bodies made 1 shown 1'), 120)))
    ids = [written[0]['player_id'], written[1]['player_id']]
    check('each_labels_the_other', bool(until(lambda: re.search(rf'TAG player {ids[1]} shown', modlog(0)) and re.search(rf'TAG player {ids[0]} shown', modlog(1)), 30)))
    for s in (0, 1): check(f'signed_in_s{s}', bool(until(lambda: re.search(r'ONLINE login task state \d+ step 7', modlog(s)), 90)))
    time.sleep(3)
    world = json.loads((RUN / 'world.json').read_text()) if (RUN / 'world.json').exists() else {}
    report['world_players'] = sorted(p.get('key') for p in world.get('players', [])); check('two_players_in_the_world', len(report['world_players']) == 2)
    ds(0, 'shot', f'lgroup-{tag}')
    for s in (0, 1):
        text = modlog(s)
        report[f'notable_s{s}'] = [l for l in text.splitlines() if re.search(r'STALL|refused|unavailable|failed|exception', l)][-6:]
    check('alive_both', ds(0, 'alive') == 'True' and ds(1, 'alive') == 'True')
except SystemExit: ok = False
finally:
    for s in (1, 0):
        if s in started: report[f'stop{s}'] = ds(s, 'stop')[-100:]
    subprocess.run(['powershell.exe', '-NoProfile', '-Command', "Get-Process openstrand-server -ErrorAction SilentlyContinue | Where-Object { $_.Path -like '*\\lgroup-%s\\*' } | Stop-Process -Force" % tag], capture_output=True, timeout=60)
    for m, o in zip(mods, originals): tmp = m.with_suffix('.tmp'); tmp.write_text(o); tmp.replace(m)
    for s in started:
        n = __import__('crashlog').run_faults(EV, s)   # this run's launches only (crashlog.py)
        report[f'faults_s{s}'] = n; check(f'no_fault_records_s{s}', n == 0)
    saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', os.environ.get('DSKIT_SETTLE', '0')], capture_output=True, text=True, cwd=DS)
    check('saves_unchanged', '"changes": []' in saves.stdout and saves.returncode == 0)
    for s in (0, 1):
        v = subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(LAB / f's{s}'), '--peer-instance', str(LAB / f's{1 - s}')], capture_output=True, cwd=DS)
        check(f'verify_s{s}', v.returncode == 0)
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep1'], capture_output=True)
report['pass'] = ok; report['seconds'] = round(time.time() - t0)
(EV / f'launchergroup-{tag}.json').write_text(json.dumps(report, indent=1))
print(json.dumps(report, indent=1)); sys.exit(0 if ok else 1)
