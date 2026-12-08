#!/usr/bin/env python3
"""The guest starts from the host's save. Usage: handoff_smoke.py TAG
s0 (host) is on the Episode 3 baseline, s1 (guest) on Episode 1. The real launcher prepares each copy as in the
launcher regression; for s1 it also runs --dev-take-save with s0's newest checkpoint, the same install the lobby does
after fetching the host's save (the fetch itself is the game-free net-fixture). Checks: s1's Episode 1 saves moved to
its backups folder (same bytes), its only save is the host's; both copies load by themselves, both read the host's
episode, see each other, and each shows the partner at the other porter (same save, same place). Restores the copies."""
import json, math, os, re, subprocess, sys, time
from pathlib import Path
import kitenv
N = kitenv.N; DS = kitenv.DS; TOOLS = Path(kitenv.TOOLS); W = Path(kitenv.W)
sys.path.insert(0, DS)
LAB = kitenv.LAB; EV = Path(N + '-live')
LAUNCHER = W / 'launcher/build/openstrand.exe'
tag = sys.argv[1]; report = {'tag': tag}; t0 = time.time()
# DS_LAUNCHER_WORLD=1 (world_smoke.py): the launcher is run with --shared-world; its configs must name the session's
# server, the server is started here with the command line the launcher uses for a host (launcher/core.h
# worldArguments; --prepare-only stops before the launcher starts it), and both games must sign in as two players.
WORLD = os.environ.get('DS_LAUNCHER_WORLD') == '1'
WRUN = kitenv.run_dir(f'world-{tag}') 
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
def last(slot):
    logs = list((LAB / f's{slot}/redirect-data/mod').glob(f"presence-{run(slot)['pid']}-*.jsonl"))
    if not logs: return None
    for line in reversed(max(logs, key=lambda p: p.stat().st_mtime).read_text(errors='replace').splitlines()[-20:]):
        try: return json.loads(line)
        except Exception: pass
    return None
xz = lambda d: (d['x'], d['z'])
def prepare(slot, session):
    """The launcher writes this copy's config and exits (no game). Its own error dialog would block: time-limited."""
    from common import load_profile
    from redirect_support import redirect_env
    inst = LAB / f's{slot}'; env = redirect_env(load_profile(), inst)
    args = [str(LAUNCHER), '--dev-direct', '--game-dir', win(inst), '--data-dir', win(inst), '--port', '49000', '--dev-start', '--prepare-only',
            '--dev-peer', '127.0.0.1', '--dev-session', str(session)] + (['--dev-client', '--dev-take-save', win(HOST_SAVE)] if slot else []) + (['--shared-world'] if WORLD else [])
    full = dict(os.environ, **env, WSLENV=':'.join(filter(None, [os.environ.get('WSLENV', '')] + list(env))))
    p = subprocess.Popen(args, env=full, cwd='/mnt/c', stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try: return p.wait(timeout=60)
    except subprocess.TimeoutExpired:
        p.kill(); return 'timeout (an error dialog?)'
mods = [LAB / f's{s}/redirect-data/mod/mod.json' for s in (0, 1)]; originals = [m.read_text() for m in mods]
started = []
try:
    import hashlib, shutil
    for s, b in (('s0', 'ep3-28h'), ('s1', 'ep1')): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, b], check=True, capture_output=True)
    SAVE = re.compile(r'^(auto|manual|quick)save\d+$')
    acct = lambda s: next(p for p in (LAB / f's{s}/redirect-data/local/kojimaproductions/deathstrandingdc').iterdir() if p.name.isdigit())
    saves = lambda d: {p.name: hashlib.sha256((p / 'checkpoint.dat').read_bytes()).hexdigest() for p in sorted(d.iterdir()) if SAVE.match(p.name) and (p / 'checkpoint.dat').is_file()}
    host_saves, guest_before = saves(acct(0)), saves(acct(1))
    HOST_SAVE = max((p / 'checkpoint.dat' for p in acct(0).iterdir() if SAVE.match(p.name)), key=lambda p: p.stat().st_mtime)
    old_backups = set(p.name for p in (LAB / 's1/backups').glob('before-join-*'))
    session = 100000 + int(time.time()) % 800000
    for s in (0, 1):
        before = mods[s].stat().st_mtime_ns
        report[f'launcher_exit_s{s}'] = prepare(s, session)
        if s == 1:
            new = [p for p in (LAB / 's1/backups').glob('before-join-*') if p.name not in old_backups]
            report['guest_saves_after'] = sorted(saves(acct(1))); report['backup_folders'] = [p.name for p in new]
            check('guest_has_only_the_host_save', list(saves(acct(1)).values()) == [hashlib.sha256(HOST_SAVE.read_bytes()).hexdigest()] and list(saves(acct(1))) == ['manualsave0'])
            check('guest_saves_kept_aside', len(new) == 1 and saves(new[0]) == guest_before and len(guest_before) > 0)
            check('host_saves_untouched', saves(acct(0)) == host_saves)
        written = json.loads(mods[s].read_text()) if mods[s].stat().st_mtime_ns != before else {}
        report[f'launcher_config_s{s}'] = {k: written.get(k) for k in ('role', 'slot', 'peer_slot', 'peer', 'session', 'partner', 'partner_gear', 'partner_marker',
                                                                         'partner_vehicle', 'carry_visual', 'partner_tag', 'notices', 'share_environment', 'game_thread', 'required')}
        want = dict(role='client' if s else 'host', slot=s, peer_slot=1 - s, peer='127.0.0.1', session=session, partner='own', partner_gear=True, partner_marker=True,
                    partner_vehicle=True, carry_visual=True, partner_tag=True, notices=True, share_environment='rain', game_thread=True, required=True)
        check(f'launcher_wrote_play_setup_s{s}', report[f'launcher_exit_s{s}'] == 0 and report[f'launcher_config_s{s}'] == want)
        check(f'launcher_left_tests_off_s{s}', not written.get('auto_continue') and not written.get('virtual_pad'))
        if not report[f'launcher_wrote_play_setup_s{s}']: raise SystemExit
        report[f'online_server_s{s}'] = written.get('online_server')
        check(f'online_server_s{s}', written.get('online_server') == (f"http://127.0.0.1:49100/w{session}/k/{'guest' if s else 'host'}/auth/ds" if WORLD else None))
        written.update(auto_continue=True, virtual_pad=True)          # the only additions: unattended load of the save
        tmp = mods[s].with_suffix('.tmp'); tmp.write_text(json.dumps(written)); tmp.replace(mods[s])
    if WORLD:
        import shutil
        WRUN.mkdir(parents=True, exist_ok=True); shutil.copy(W / 'world/build/openstrand-server.exe', WRUN / 'openstrand-server.exe')
        subprocess.Popen(['./openstrand-server.exe', '--port', '49100', '--bind', '127.0.0.1', '--prefix', f'w{session}', '--data', 'world.json', '--idle-exit', '21600', '--log', 'events.log'],
                         cwd=WRUN, stdin=subprocess.DEVNULL, stdout=open(WRUN / 'server.out', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
        check('server_listening', bool(until(lambda: 'listening' in (WRUN / 'server.out').read_text(), 15)))
    for s in (0, 1):
        report[f'launch{s}'] = ds(s, 'launch')[-100:]; started.append(s)
        check(f'in_world_s{s}', 'AUTO in game' in (ds(s, 'wait', 'AUTO in game', '240') or ''))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    episode = lambda s: (re.findall(r'PROGRESS episode=(\w+)', ds(s, 'log', '100000')) or [None])[-1]
    until(lambda: episode(0) not in (None, 'unknown') and episode(1) not in (None, 'unknown'), 60)
    report['episode_s0'], report['episode_s1'] = episode(0), episode(1)
    check('guest_is_in_the_host_episode', report['episode_s0'] == report['episode_s1'] and report['episode_s0'] not in (None, 'unknown', '0', '1'))
    seen = lambda s: ((last(s) or {}).get('remote') or {}).get('visible')
    check('see_each_other', bool(until(lambda: seen(0) and seen(1), 120)))
    time.sleep(15)
    rows = [last(s) for s in (0, 1)]
    for s in (0, 1):
        r = (rows[s] or {}).get('remote') or {}; other = (rows[1 - s] or {}).get('local') or {}
        gap = math.dist(xz(r), xz(other)) if r.get('visible') and other.get('available') else None
        report[f'partner_gap_s{s}_m'] = round(gap, 3) if gap is not None else None; check(f'partner_at_other_porter_s{s}', gap is not None and gap < 1.0)
        log = ds(s, 'log', '100000')
        for name, pattern in (('own_body', r'DOUBLE start mode own \(config\)'), ('gear_on_body', r'GEAR \d+ pieces on the body'), ('name_shown', r'TAG shown'),
                              ('map_pin', r'MARKER on \(config\)'), ('vehicle_armed', r'RIDE partner vehicle on \(config\)'), ('carry_summary', r'CARRY partner shows'),
                              ('join_notice', r'NOTICE shown: joined')):
            check(f'{name}_s{s}', bool(until(lambda: re.search(pattern, ds(s, 'log', '100000')), 60, 5)))
        refusals = re.findall(r'^(?:STACK|GEAR|TAG|MARKER|RIDE|LIKE|WEATHER|BODY|CARRY|NOTICE)[^\n]*(?:unavailable|refused|giving up)[^\n]*', log, re.M)
        report[f'refusals_s{s}'] = refusals[:6]; check(f'no_feature_refused_s{s}', not refusals)
    if WORLD:
        for s in (0, 1): check(f'signed_in_s{s}', bool(until(lambda: 'step 7' in ds(s, 'log', '100000'), 90)))
        world = json.loads((WRUN / 'world.json').read_text()) if (WRUN / 'world.json').exists() else {}
        report['world_players'] = sorted(p.get('key') for p in world.get('players', [])); check('two_players', report['world_players'] == ['guest', 'host'])
    check('alive_both', ds(0, 'alive') == 'True' and ds(1, 'alive') == 'True')
except SystemExit: pass
finally:
    for s in (1, 0):
        if s in started: report[f'stop{s}'] = ds(s, 'stop')[-100:]
    if WORLD: subprocess.run(['powershell.exe', '-NoProfile', '-Command', "Get-Process openstrand-server -ErrorAction SilentlyContinue | Where-Object { $_.Path -like '*\\world-%s\\*' } | Stop-Process -Force" % tag], capture_output=True, timeout=60)
    for m, o in zip(mods, originals): tmp = m.with_suffix('.tmp'); tmp.write_text(o); tmp.replace(m)
    try:
        for p in (LAB / 's1/backups').glob('before-join-*'):
            if p.name not in old_backups: shutil.rmtree(p)
        if (LAB / 's1/backups').is_dir() and not any((LAB / 's1/backups').iterdir()): (LAB / 's1/backups').rmdir()
    except Exception as e: report['cleanup'] = repr(e)
    for s in started:
        stamp = f"{run(s)['pid']}-{run(s)['created']:016x}"; f = LAB / f's{s}/redirect-data/crash-{stamp}.log'
        n = len(re.findall(r'^(CRASH|HANG)\b', f.read_bytes().decode('utf-16-le', 'replace'), re.M)) if f.exists() else -1
        report[f'faults_s{s}'] = n; check(f'no_fault_records_s{s}', n == 0)
    saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', os.environ.get('DSKIT_SETTLE', '0')], capture_output=True, text=True, cwd=DS)
    check('saves_unchanged', '"changes": []' in saves.stdout and saves.returncode == 0)
    for s in (0, 1):
        v = subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(LAB / f's{s}'), '--peer-instance', str(LAB / f's{1 - s}')], capture_output=True, cwd=DS)
        check(f'verify_s{s}', v.returncode == 0)
report['pass'] = ok; report['seconds'] = round(time.time() - t0)
print(json.dumps(report, indent=1)); sys.exit(0 if ok else 1)
