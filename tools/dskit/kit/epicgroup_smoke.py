#!/usr/bin/env python3
"""The Epic Games Store copy in group play with a Steam copy (docs/design/epic.md). Usage: epicgroup_smoke.py TAG
Needs an Epic copy of the game on this PC, outside the kit's copies, and three settings in the environment:
  DS_EPIC_GAME   the Epic copy's folder (Windows path); the smoke puts only the release proxy (avrt.dll) beside its
                 executable and takes it away again at the end
  DS_EPIC_DATA   a scratch data folder for that copy (Windows path): its isolated saves, its mod and mod.json, its logs
  DS_EPIC_START  a program that starts the Epic copy with the player's Epic sign-in and ownership token, run as
                 `PROGRAM launch <app>` (Legendary); the Epic launcher's own start would not pass the environment
The Epic copy's account folder must already hold a profile (one earlier start to the title screen makes it, under
LocalLow: redirect-data\locallow\kojimaproductions\deathstrandingdc\<Epic account id>). The smoke re-signs the Steam
copy's profile files and baseline checkpoint for that account and puts them there, so the Epic copy starts with the
same settings and choices (no first-start consent dialog) and both can load the same place.
As launchergroup: the checkout's openstrand-server.exe on loopback, then the checkout's launcher writes both configs
(s0 --group-host, the Epic copy --group-join), auto_continue and virtual_pad added. s0 starts through the kit's gates;
the Epic copy through DS_EPIC_START with the same isolation environment as a kit copy (enforced network, loopback only).
Checks: the Epic copy's mod names its build (GAME build epic); its Steam login guard stands down and its achievements
guard holds the EOS imports; both reach the world;
both come online on the relay and each shows the other; both sign in to the shared world as two players; pictures of
both. Restores s0's mod.json; the Epic folder is left as it was found."""
import glob, json, os, re, shutil, subprocess, sys, time
from pathlib import Path
import kitenv
N = kitenv.N; DS = kitenv.DS; TOOLS = Path(kitenv.TOOLS); W = Path(kitenv.W)
sys.path.insert(0, DS)
LAB = kitenv.LAB; EV = Path(N + '-live')
LAUNCHER = W / 'launcher/build/openstrand.exe'
EPIC_APP = 'c38f51843fdf4db0b24fc907b8d78221'
PORT = 49100
import smokelib
win = smokelib.win
def lin(p): return Path(subprocess.run(['wslpath', '-u', p], capture_output=True, text=True, check=True).stdout.strip())
missing = [k for k in ('DS_EPIC_GAME', 'DS_EPIC_DATA', 'DS_EPIC_START') if not os.environ.get(k)]
if missing: sys.exit('epicgroup: set ' + ', '.join(missing) + ' (see the usage)')
EPIC_WIN, DATA_WIN, START = os.environ['DS_EPIC_GAME'], os.environ['DS_EPIC_DATA'], os.environ['DS_EPIC_START']
EPIC, DATA = lin(EPIC_WIN), lin(DATA_WIN)
tag = sys.argv[1]; report = {'tag': tag}; t0 = time.time()
RUN = kitenv.run_dir(f'epic-{tag}')
ds = smokelib.ds_runner(lambda: tag)
until = smokelib.until_every(1.0)
ok = True
def check(name, value):
    global ok
    report[name] = value; ok = ok and bool(value)
run = smokelib.run_reader(EV, lambda: tag)
modlog = smokelib.Logs(run)

def isolation(peers=''):
    """A kit copy's isolation environment (redirect_support.redirect_env), for the scratch data folder."""
    from common import load_profile
    from redirect_support import redirect_env, quiet_env
    env = dict(redirect_env(load_profile(), LAB / 's0'))
    env.update(COOP_MODULE_INSTANCE=DATA_WIN, COOP_REDIRECT_INSTANCE=DATA_WIN + '\\redirect-data', COOP_NETWORK_PEERS=peers,
               COOP_THREAD_TRACE='1', COOP_VIRTUAL_PAD='1', COOP_BACKGROUND_FPS=os.environ.get('DS_BACKGROUND_FPS', '2'), **quiet_env())
    return env
def wsl(env): return dict(os.environ, **env, WSLENV=':'.join(filter(None, [os.environ.get('WSLENV', '')] + list(env))))
def ps(cmd): return subprocess.run(['powershell.exe', '-NoProfile', '-Command', cmd], capture_output=True, text=True, timeout=60).stdout
def epic_pids():
    """Processes of the Epic copy's executable in DS_EPIC_GAME (never another copy)."""
    out = ps("Get-Process DeathStranding -ErrorAction SilentlyContinue | ForEach-Object { \"$($_.Id)|$($_.Path)\" }")
    want = (EPIC_WIN.rstrip('\\') + '\\DeathStranding.exe').lower()
    return [int(l.split('|')[0]) for l in out.splitlines() if '|' in l and l.split('|', 1)[1].strip().lower() == want]
def epic_log():
    logs = sorted(glob.glob(str(DATA / 'redirect-data/mod/mod-*.log')), key=os.path.getmtime)
    return Path(logs[-1]).read_text(errors='replace') if logs else ''
def prepare(args, env):
    p = subprocess.Popen([str(LAUNCHER), '--dev-direct', '--dev-start', '--prepare-only'] + args, env=wsl(env), cwd='/mnt/c',
                         stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try: return p.wait(timeout=60)
    except subprocess.TimeoutExpired:
        p.kill(); return 'timeout (an error dialog?)'
EPIC_SAVES = 'redirect-data/locallow/kojimaproductions/deathstrandingdc'
def epic_account():
    """The Epic copy's account folder (32 hex digits, the one with a profile) and the save user its profile names."""
    sys.path.insert(0, str(TOOLS)); import dsresign
    for prof in sorted(glob.glob(str(DATA / EPIC_SAVES / '*/profile/profile.dat')), key=os.path.getmtime, reverse=True):
        if not re.fullmatch(r'[0-9a-f]{32}', Path(prof).parent.parent.name): continue
        raw = Path(prof).read_bytes(); head, data = dsresign.split(raw); data = bytearray(data); dsresign.xor(data)
        return Path(prof).parent.parent, dsresign.user_id(data)
    return None, None
def copy_signed(src, to, user):
    """Every file of src into to, a save block re-signed for user (a file that is not one, a picture or a .cfg, as it is)."""
    sys.path.insert(0, str(TOOLS)); import dsresign
    to.mkdir(parents=True, exist_ok=True)
    for f in src.iterdir():
        if f.is_file():
            raw = f.read_bytes()
            try: raw = dsresign.resign(raw, user)
            except Exception: pass
            (to / f.name).write_bytes(raw)
def seed(account, user):
    """s0's profile files and newest checkpoint re-signed for the Epic account: its profile and manualsave0."""
    saves = LAB / 's0/redirect-data/local/kojimaproductions/deathstrandingdc'
    profiles = [f for f in saves.glob('*/profile') if (f / 'profile.dat').is_file()]
    if profiles: copy_signed(max(profiles, key=lambda f: (f / 'profile.dat').stat().st_mtime), account / 'profile', user)
    folders = [f for f in saves.glob('*/*save*') if (f / 'checkpoint.dat').is_file()]
    newest = max(folders, key=lambda f: (f / 'checkpoint.dat').stat().st_mtime)
    to = account / 'manualsave0'
    if to.exists(): shutil.rmtree(to)
    copy_signed(newest, to, user)
    return newest.name

mod0 = LAB / 's0/redirect-data/mod/mod.json'; original0 = mod0.read_text()
epic_pid = None; started = []; proxy = EPIC / 'avrt.dll'; had_proxy = proxy.exists()
try:
    account, user = epic_account()
    check('epic_account_known', bool(account and user and user == 'epic_' + account.name)); report['epic_user_prefix'] = (user or '')[:5]
    if not report['epic_account_known']: raise SystemExit
    subprocess.run(['python3', str(TOOLS / 'savebase.py'), 's0', os.environ.get('DS_EPIC_BASELINE', 'ep3-28h')], check=True, capture_output=True)
    report['seeded_from'] = seed(account, user)
    for d in ('local', 'roaming', 'documents', 'savedgames', 'profile', 'mod'): (DATA / 'redirect-data' / d).mkdir(parents=True, exist_ok=True)
    shutil.copy(W / 'mod/build/mod.dll', DATA / 'redirect-data/mod/mod.dll')
    shutil.copy(W / 'redirect/build/avrt.dll', proxy)
    session = 100000 + int(time.time()) % 800000; key = f'w{session}'
    RUN.mkdir(parents=True, exist_ok=True); shutil.copy(W / 'world/build/openstrand-server.exe', RUN / 'openstrand-server.exe')
    subprocess.Popen(['./openstrand-server.exe', '--port', str(PORT), '--bind', '127.0.0.1', '--prefix', key, '--data', 'world.json', '--idle-exit', '21600',
                      '--relay-port', str(PORT), '--relay-key', key, '--log', 'events.log'],
                     cwd=RUN, stdin=subprocess.DEVNULL, stdout=open(RUN / 'server.out', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
    check('server_listening', bool(until(lambda: 'listening' in (RUN / 'server.out').read_text(), 15)))
    from common import load_profile
    from redirect_support import redirect_env
    env0 = redirect_env(load_profile(), LAB / 's0')
    report['launcher_exit_s0'] = prepare(['--game-dir', win(LAB / 's0'), '--data-dir', win(LAB / 's0'), '--dev-session', str(session), '--group-host'], env0)
    report['launcher_exit_epic'] = prepare(['--game-dir', EPIC_WIN, '--data-dir', DATA_WIN, '--dev-session', str(session), '--group-join', f'127.0.0.1:{PORT}'], isolation())
    modE = DATA / 'redirect-data/mod/mod.json'
    configs = [json.loads(mod0.read_text()), json.loads(modE.read_text()) if modE.exists() else {}]
    for name, c in zip(('s0', 'epic'), configs):
        report[f'config_{name}'] = {k: c.get(k) for k in ('server', 'session', 'relay', 'player_id', 'online_server')}
        check(f'launcher_wrote_group_setup_{name}', report[f'launcher_exit_{name}'] == 0 and c.get('server') == '127.0.0.1' and c.get('session') == session
              and c.get('relay') == f'127.0.0.1:{PORT}' and str(c.get('online_server', '')).startswith(f'http://127.0.0.1:{PORT}/{key}/'))
    if not ok: raise SystemExit
    for path, c in ((mod0, configs[0]), (modE, configs[1])):
        c.update(auto_continue=True, virtual_pad=True); tmp = path.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(path)
    report['launch_s0'] = ds(0, 'launch')[-100:]; started.append(0)
    check('in_world_s0', 'AUTO in game' in (ds(0, 'wait', 'AUTO in game', '240') or ''))
    if epic_pids(): raise SystemExit('the Epic copy already runs')
    subprocess.Popen([START, 'launch', EPIC_APP, '--skip-version-check'], env=wsl(isolation()), cwd='/mnt/c', stdin=subprocess.DEVNULL,
                     stdout=open(RUN / 'epic-start.out', 'w'), stderr=subprocess.STDOUT)
    epic_pid = until(lambda: (epic_pids() or [None])[0], 120)
    check('epic_started', bool(epic_pid))
    if not epic_pid: raise SystemExit
    check('epic_build_recognised', bool(until(lambda: 'GAME build epic' in epic_log(), 120)))
    check('epic_login_guard_stands_down', 'LOGIN Steam ticket guard off: the epic copy' in epic_log())
    check('epic_achievements_guard_on', bool(until(lambda: 'ACHIEVEMENTS guard ON (Epic)' in epic_log(), 60)))
    check('in_world_epic', bool(until(lambda: 'AUTO in game' in epic_log(), 300)))
    if not (report['in_world_s0'] and report['in_world_epic']): raise SystemExit
    ids = [configs[0]['player_id'], configs[1]['player_id']]
    check('relay_online', bool(until(lambda: re.search('RELAY online', modlog(0)) and re.search('RELAY online', epic_log()), 60)))
    check('each_shows_the_other', bool(until(lambda: re.search(r'OTHERS near 1 connected 1 bodies made 1 shown 1', modlog(0)) and re.search(r'OTHERS near 1 connected 1 bodies made 1 shown 1', epic_log()), 180)))
    check('each_labels_the_other', bool(until(lambda: re.search(rf'TAG player {ids[1]} shown', modlog(0)) and re.search(rf'TAG player {ids[0]} shown', epic_log()), 60)))
    for name, text in (('s0', lambda: modlog(0)), ('epic', epic_log)):
        check(f'signed_in_{name}', bool(until(lambda: re.search(r'ONLINE login task state \d+ step 7', text()), 120)))
    time.sleep(3)
    world = json.loads((RUN / 'world.json').read_text()) if (RUN / 'world.json').exists() else {}
    report['world_players'] = len(world.get('players', [])); check('two_players_in_the_world', report['world_players'] == 2)
    ds(0, 'shot', f'epic-{tag}-steam')
    shot = EV / f'{tag}-epic-{tag}-epic.png'
    r = subprocess.run([*kitenv.WINPY, win(TOOLS / 'shot.py'), str(epic_pid), win(shot), '2'], capture_output=True, text=True, timeout=60,
                       env=dict(os.environ, SHOT_PRINTWINDOW='1', WSLENV='SHOT_PRINTWINDOW'))
    report['epic_shot'] = shot.name if shot.exists() else r.stderr[-200:]
    report['notable_epic'] = [l for l in epic_log().splitlines() if re.search(r'GAME build|guard|has no place|refused|unavailable|failed|FAILED|exception', l)][-12:]
    check('alive_both', ds(0, 'alive') == 'True' and epic_pid in epic_pids())
except SystemExit as e:
    ok = False
    if str(e): report['stopped'] = str(e)
finally:
    if epic_pid: ps(f'Stop-Process -Id {epic_pid} -ErrorAction SilentlyContinue'); report['stop_epic'] = bool(until(lambda: epic_pid not in epic_pids(), 30))
    if 0 in started: report['stop_s0'] = ds(0, 'stop')[-100:]
    subprocess.run(['powershell.exe', '-NoProfile', '-Command', "Get-Process openstrand-server -ErrorAction SilentlyContinue | Where-Object { $_.Path -like '*\\epic-%s\\*' } | Stop-Process -Force" % tag], capture_output=True, timeout=60)
    tmp = mod0.with_suffix('.tmp'); tmp.write_text(original0); tmp.replace(mod0)
    if not had_proxy and proxy.exists() and not epic_pids():
        try: proxy.unlink()
        except OSError as e: report['proxy_left'] = str(e)
    (EV / f'{tag}-epic-mod.log').write_text(epic_log())
    if 0 in started:
        n = __import__('crashlog').run_faults(EV, 0); report['faults_s0'] = n; check('no_fault_records_s0', n == 0)
    v = subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(LAB / 's0'), '--peer-instance', str(LAB / 's1')], capture_output=True, cwd=DS)
    check('verify_s0', v.returncode == 0)
    subprocess.run(['python3', str(TOOLS / 'savebase.py'), 's0', 'ep1'], capture_output=True)
report['pass'] = ok; report['seconds'] = round(time.time() - t0)
(EV / f'epicgroup-{tag}.json').write_text(json.dumps(report, indent=1))
print(json.dumps(report, indent=1)); sys.exit(0 if ok else 1)
