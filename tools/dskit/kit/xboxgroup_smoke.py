#!/usr/bin/env python3
"""The Xbox app copy in group play with a Steam copy (docs/design/xbox.md). Usage: xboxgroup_smoke.py TAG
Needs the Xbox app copy of the game installed on this PC (signed in to the Xbox app) and two settings:
  DS_XBOX_GAME  the Xbox copy's folder (Windows path, ...\\XboxGames\\DSDC\\Content); the smoke puts only the release
                proxy (avrt.dll) beside its ds.exe and takes it away again at the end
  DS_XBOX_DATA  a scratch data folder for that copy (Windows path): its isolated saves, its mod and mod.json, its logs
The Xbox app starts its copy itself with its own environment, so the kit's isolation cannot be handed over the way a kit
copy gets it: the checkout's launcher writes the copy's config and the proxy's start ticket (as for a player, but for the
scratch data folder) and the smoke starts the package through the shell, exactly as the launcher does. A ticket admits
only the player's settings (enforced network, the module allowlist), so the copy has no virtual pad: auto_continue loads
its save.
As epicgroup: the checkout's openstrand-server.exe on loopback, the launcher writes both configs (s0 --group-host, the
Xbox copy --group-join); s0 starts through the kit's gates and reaches the world first. The Xbox copy's save folder is
seeded with s0's newest checkpoint and profile, re-signed for the Xbox account (xboxcopy.seed; its first start ever has none), so both load the
same place.
Checks: the Xbox copy's mod names its build (GAME build xbox); its Steam login guard stands down and its achievements
guard is on; both reach the world; both come online on the relay and each shows the other; both sign in to the shared
world as two players; pictures of both; the Xbox account's real cloud saves (the package's wgs folder and the Xbox
GameSave folders) are byte-for-byte as before. Restores s0's mod.json; the Xbox folder is left as it was found.
DS_XBOX_SOLO=1: the Xbox copy alone with the proxy beside it and a valid start ticket (no server, no s0, no launcher,
which does not offer the Xbox copy until its features are verified): the ticket and config written here, the package
started through the shell. Checks the ticket is taken, the proxy runs, the mod names the build (GAME build xbox: its
code hash and the six start-up signatures passed), the game still runs DS_XBOX_STAY_S (90) seconds after its save began to load (DS_XBOX_SOLO_S at most to get there), and the Xbox saves
are unchanged; reports whether it reached the world and what the mod turned off or refused (the first things to port);
stops the game and the package's launch helper this run started, and closes the Xbox app's crash dialog of this start."""
import glob, hashlib, json, os, re, shutil, subprocess, sys, time
from pathlib import Path
import kitenv
N = kitenv.N; DS = kitenv.DS; TOOLS = Path(kitenv.TOOLS); W = Path(kitenv.W)
sys.path.insert(0, DS)
LAB = kitenv.LAB; EV = Path(N + '-live')
LAUNCHER = W / 'launcher/build/openstrand.exe'
FAMILY = 'KOJIMAPRODUCTIONSCo.Ltd.DSDC_98qq2hk7wynyj'
START = 'shell:AppsFolder\\' + FAMILY + '!SubmissionMaster'
PORT = 49100
import smokelib
win = smokelib.win
def lin(p): return Path(subprocess.run(['wslpath', '-u', p], capture_output=True, text=True, check=True).stdout.strip())
missing = [k for k in ('DS_XBOX_GAME', 'DS_XBOX_DATA') if not os.environ.get(k)]
if missing: sys.exit('xboxgroup: set ' + ', '.join(missing) + ' (see the usage)')
XBOX_WIN, DATA_WIN = os.environ['DS_XBOX_GAME'].rstrip('\\'), os.environ['DS_XBOX_DATA'].rstrip('\\')
XBOX, DATA = lin(XBOX_WIN), lin(DATA_WIN)
tag = sys.argv[1]; report = {'tag': tag}; t0 = time.time()
RUN = kitenv.run_dir(f'xbox-{tag}')
ds = smokelib.ds_runner(lambda: tag)
until = smokelib.until_every(1.0)
ok = True
def check(name, value):
    global ok
    report[name] = value; ok = ok and bool(value)
run = smokelib.run_reader(EV, lambda: tag)
modlog = smokelib.Logs(run)
def ps(cmd): return subprocess.run(['powershell.exe', '-NoProfile', '-Command', cmd], capture_output=True, text=True, timeout=60, cwd='/mnt/c').stdout
def local_app_data(): return lin(ps('[Environment]::GetFolderPath("LocalApplicationData")').strip())
LOCAL = local_app_data()
TICKET = LOCAL / 'OpenStrand' / 'launcher-session.ini'

def isolation(peers=''):
    """A kit copy's isolation environment (redirect_support.redirect_env) for the scratch data folder: what the launcher
    puts in the ticket (the proxy reads nothing else on this path)."""
    from common import load_profile
    from redirect_support import redirect_env
    env = dict(redirect_env(load_profile(), LAB / 's0'))
    env.update(COOP_MODULE_INSTANCE=DATA_WIN, COOP_REDIRECT_INSTANCE=DATA_WIN + '\\redirect-data', COOP_NETWORK_PEERS=peers)
    return env
def wsl(env): return dict(os.environ, **env, WSLENV=':'.join(filter(None, [os.environ.get('WSLENV', '')] + list(env))))
def xbox_pids():
    """Processes of the Xbox copy's ds.exe (by the package folder or its WindowsApps junction; never a kit copy)."""
    out = ps("Get-Process ds -ErrorAction SilentlyContinue | ForEach-Object { \"$($_.Id)|$($_.Path)\" }")
    want = (XBOX_WIN + '\\ds.exe').lower()
    return [int(l.split('|')[0]) for l in out.splitlines() if '|' in l and
            (l.split('|', 1)[1].strip().lower() == want or ('\\windowsapps\\' + FAMILY.split('_')[0].lower()) in l.lower())]
def xbox_log():
    logs = sorted(glob.glob(str(DATA / 'redirect-data/mod/mod-*.log')), key=os.path.getmtime)
    return Path(logs[-1]).read_text(errors='replace') if logs else ''
def prepare(args, env):
    p = subprocess.Popen([str(LAUNCHER), '--dev-direct', '--dev-start', '--prepare-only'] + args, env=wsl(env), cwd='/mnt/c',
                         stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try: return p.wait(timeout=60)
    except subprocess.TimeoutExpired:
        p.kill()   # only the WSL side: the launcher's own window (this start's session is in its arguments) is closed too
        ps("Get-CimInstance Win32_Process -Filter \"Name='openstrand.exe'\" | Where-Object { $_.CommandLine -like '*--dev-session %s *' } | ForEach-Object { Stop-Process -Id $_.ProcessId }" % args[args.index('--dev-session') + 1])
        return 'timeout (an error dialog?)'
def tree_hash(roots):
    """Every file below the folders, by path and bytes: the Xbox account's real saves."""
    h = hashlib.sha256(); n = 0
    for r in roots:
        for f in sorted(Path(r).rglob('*')) if Path(r).exists() else []:
            if f.is_file():
                try: b = f.read_bytes()
                except OSError: b = b'<unreadable>'
                h.update(str(f).encode() + b'\0' + hashlib.sha256(b).digest()); n += 1
    return h.hexdigest(), n
XBOX_SAVES = [LOCAL / 'Packages' / FAMILY / 'SystemAppData' / d for d in ('wgs', 'xgs')] + [XBOX.parent.parent / 'GameSave']
SOLO = os.environ.get('DS_XBOX_SOLO') == '1'
def proxy_log():
    logs = sorted(glob.glob(str(DATA / 'redirect-data/redirect-*.log')), key=os.path.getmtime)
    return Path(logs[-1]).read_bytes().decode('utf-16-le', 'replace') if logs else ''   # the proxy writes UTF-16

def seed_xbox():
    """The baseline's saves and s0's profile for the Xbox copy, re-signed for its save user (xboxcopy.seed). Its first start
    ever has no profile to name the user yet: no saves then (said in the report), the next run has them."""
    sys.path.insert(0, str(TOOLS)); import savebase, xboxcopy
    os.environ.setdefault('DS_XBOX_GAME', XBOX_WIN); os.environ.setdefault('DS_XBOX_DATA', DATA_WIN)
    if not xboxcopy.account()[0]: report['xbox_saves_seeded'] = 'none: the Xbox copy has no profile yet'; return
    name = os.environ.get('DS_XBOX_BASELINE', 'ep3-28h')
    report['xbox_saves_seeded'] = xboxcopy.seed(savebase.ep1_source('s0') if name == 'ep1' else f'{savebase.BASE}/{name}', profile_from=0)

mod0 = LAB / 's0/redirect-data/mod/mod.json'; original0 = mod0.read_text()
t_start = None   # when the shell was asked to start the package (Windows local time)
xbox_pid = None; started = []; proxy = XBOX / 'avrt.dll'; had_proxy = proxy.exists(); had_ticket = TICKET.exists()
saves_before = tree_hash(XBOX_SAVES); report['xbox_saves_files'] = saves_before[1]
try:
    if xbox_pids(): raise SystemExit('the Xbox copy already runs')
    if not SOLO: subprocess.run(['python3', str(TOOLS / 'savebase.py'), 's0', os.environ.get('DS_XBOX_BASELINE', 'ep3-28h')], check=True, capture_output=True)
    seed_xbox()
    for d in ('local', 'locallow', 'roaming', 'documents', 'savedgames', 'profile', 'mod'): (DATA / 'redirect-data' / d).mkdir(parents=True, exist_ok=True)
    shutil.copy(W / 'mod/build/mod.dll', DATA / 'redirect-data/mod/mod.dll')
    if not had_proxy: shutil.copy(W / 'redirect/build/avrt.dll', proxy)
    report['proxy_placed'] = proxy.exists()
    session = 100000 + int(time.time()) % 800000; key = f'w{session}'
    if SOLO: raise StopIteration
    RUN.mkdir(parents=True, exist_ok=True); shutil.copy(W / 'world/build/openstrand-server.exe', RUN / 'openstrand-server.exe')
    subprocess.Popen(['./openstrand-server.exe', '--port', str(PORT), '--bind', '127.0.0.1', '--prefix', key, '--data', 'world.json', '--idle-exit', '21600',
                      '--relay-port', str(PORT), '--relay-key', key, '--log', 'events.log'],
                     cwd=RUN, stdin=subprocess.DEVNULL, stdout=open(RUN / 'server.out', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
    check('server_listening', bool(until(lambda: 'listening' in (RUN / 'server.out').read_text(), 15)))
    from common import load_profile
    from redirect_support import redirect_env
    env0 = redirect_env(load_profile(), LAB / 's0')
    report['launcher_exit_s0'] = prepare(['--game-dir', win(LAB / 's0'), '--data-dir', win(LAB / 's0'), '--dev-session', str(session), '--group-host'], env0)
    c0 = json.loads(mod0.read_text()); c0.update(auto_continue=True, virtual_pad=True)
    tmp = mod0.with_suffix('.tmp'); tmp.write_text(json.dumps(c0)); tmp.replace(mod0)
    report['launch_s0'] = ds(0, 'launch')[-100:]; started.append(0)
    check('in_world_s0', 'AUTO in game' in (ds(0, 'wait', 'AUTO in game', '240') or ''))
    if not ok: raise SystemExit
    # The Xbox copy: config and ticket from the launcher, then the package started at once (the ticket lasts two minutes).
    report['launcher_exit_xbox'] = prepare(['--game-dir', XBOX_WIN, '--data-dir', DATA_WIN, '--dev-session', str(session), '--group-join', f'127.0.0.1:{PORT}'], isolation())
    modX = DATA / 'redirect-data/mod/mod.json'
    cX = json.loads(modX.read_text()) if modX.exists() else {}
    for name, c in (('s0', c0), ('xbox', cX)):
        report[f'config_{name}'] = {k: c.get(k) for k in ('server', 'session', 'relay', 'player_id', 'online_server')}
        check(f'launcher_wrote_group_setup_{name}', report[f'launcher_exit_{name}'] == 0 and c.get('server') == '127.0.0.1' and c.get('session') == session
              and c.get('relay') == f'127.0.0.1:{PORT}' and str(c.get('online_server', '')).startswith(f'http://127.0.0.1:{PORT}/{key}/'))
    check('launcher_wrote_ticket', TICKET.exists())
    if not ok: raise SystemExit
    cX.update(auto_continue=True); tmp = modX.with_suffix('.tmp'); tmp.write_text(json.dumps(cX)); tmp.replace(modX)
    t_start = ps('Get-Date -Format o').strip(); subprocess.run(['explorer.exe', START], cwd='/mnt/c', capture_output=True, timeout=60)
    xbox_pid = until(lambda: (xbox_pids() or [None])[0], 120)
    check('xbox_started', bool(xbox_pid))
    if not xbox_pid: raise SystemExit
    check('ticket_taken', bool(until(lambda: not TICKET.exists(), 60)))
    check('xbox_build_recognised', bool(until(lambda: 'GAME build xbox' in xbox_log(), 120)))
    check('xbox_login_guard_stands_down', 'LOGIN Steam ticket guard off: the xbox copy' in xbox_log())
    check('xbox_achievements_guard_on', bool(until(lambda: 'ACHIEVEMENTS guard ON (Xbox)' in xbox_log(), 60)))
    check('in_world_xbox', bool(until(lambda: 'AUTO in game' in xbox_log(), 300)))
    if not (report['in_world_s0'] and report['in_world_xbox']): raise SystemExit
    ids = [c0['player_id'], cX['player_id']]
    check('relay_online', bool(until(lambda: re.search('RELAY online', modlog(0)) and re.search('RELAY online', xbox_log()), 60)))
    check('each_shows_the_other', bool(until(lambda: re.search(r'OTHERS near 1 connected 1 bodies made 1 shown 1', modlog(0)) and re.search(r'OTHERS near 1 connected 1 bodies made 1 shown 1', xbox_log()), 180)))
    check('each_labels_the_other', bool(until(lambda: re.search(rf'TAG player {ids[1]} shown', modlog(0)) and re.search(rf'TAG player {ids[0]} shown', xbox_log()), 60)))
    for name, text in (('s0', lambda: modlog(0)), ('xbox', xbox_log)):
        check(f'signed_in_{name}', bool(until(lambda: re.search(r'ONLINE login task state \d+ step 7', text()), 120)))
    time.sleep(3)
    world = json.loads((RUN / 'world.json').read_text()) if (RUN / 'world.json').exists() else {}
    report['world_players'] = len(world.get('players', [])); check('two_players_in_the_world', report['world_players'] == 2)
    ds(0, 'shot', f'xbox-{tag}-steam')
    shot = EV / f'{tag}-xbox-{tag}-xbox.png'
    r = subprocess.run([*kitenv.WINPY, win(TOOLS / 'shot.py'), str(xbox_pid), win(shot), '2'], capture_output=True, text=True, timeout=60,
                       env=dict(os.environ, SHOT_PRINTWINDOW='1', WSLENV='SHOT_PRINTWINDOW'))
    report['xbox_shot'] = shot.name if shot.exists() else r.stderr[-200:]
    report['notable_xbox'] = [l for l in xbox_log().splitlines() if re.search(r'GAME build|guard|has no place|refused|unavailable|failed|FAILED|exception', l)][-12:]
    check('alive_both', ds(0, 'alive') == 'True' and xbox_pid in xbox_pids())
except StopIteration:
    # The proxy in the packaged game, without the launcher (which refuses the Xbox build while no map is made for it):
    # the config and the start ticket written here as the launcher writes them, the mod set to stop at its build check.
    try:
        modX = DATA / 'redirect-data/mod/mod.json'
        cX = {k: v for k, v in json.loads(original0).items() if k not in ('server', 'relay', 'relay_key', 'online_server', 'player_id', 'role', 'peer', 'peer_slot')}
        cX.update(auto_continue=True, virtual_pad=False, session=cX.get('session') or 1); modX.write_text(json.dumps(cX))
        env = isolation('127.0.0.1')
        values = {k: env[k] for k in ('COOP_MODULE_INSTANCE', 'COOP_REDIRECT_INSTANCE', 'COOP_REAL_LOCAL', 'COOP_REAL_ROAMING',
                                       'COOP_REAL_DOCUMENTS', 'COOP_REAL_SAVEDGAMES', 'COOP_NETWORK_PEERS')}
        values.update(COOP_REDIRECT_STEAM=XBOX_WIN, COOP_MODULE_POLICY='allowlist', COOP_NETWORK_POLICY='enforce',
                      target=XBOX_WIN + '\\ds.exe', expires=str(int(time.time()) + 120))
        TICKET.parent.mkdir(parents=True, exist_ok=True)
        TICKET.write_bytes(''.join(f'{k}={v}\n' for k, v in values.items()).encode())
        report['ticket_keys'] = len(values)
        t_start = ps('Get-Date -Format o').strip(); subprocess.run(['explorer.exe', START], cwd='/mnt/c', capture_output=True, timeout=60)
        xbox_pid = until(lambda: (xbox_pids() or [None])[0], 120)
        check('xbox_started', bool(xbox_pid))
        if not xbox_pid: raise SystemExit
        check('ticket_taken', bool(until(lambda: not TICKET.exists(), 60)))
        # The mod runs in this build (buildmap_xbox.h): it names the build once its code hash and start-up signatures pass.
        check('xbox_build_recognised', bool(until(lambda: 'GAME build xbox' in xbox_log() or xbox_pid not in xbox_pids(), 120)) and 'GAME build xbox' in xbox_log())
        report['in_world_xbox'] = bool(until(lambda: 'AUTO in game' in xbox_log() or xbox_pid not in xbox_pids(), int(os.environ.get('DS_XBOX_SOLO_S', '90'))) and 'AUTO in game' in xbox_log())
        # `AUTO in game` is the start of the load: stay, so the world loads and the features tick, with a picture on the way.
        stay = int(os.environ.get('DS_XBOX_STAY_S', '90'))
        if report['in_world_xbox']:
            report['stayed_s'] = stay
            gone = until(lambda: xbox_pid not in xbox_pids(), stay)
            check('alive_after_stay', not gone)
        report['proxy_log'] = bool(glob.glob(str(DATA / 'redirect-data/redirect-*.log')))
        check('proxy_ran', report['proxy_log'])
        log = xbox_log().splitlines()
        report['refusal'] = [l[:240] for l in log if 'REFUSED' in l or 'STOPPED' in l][:6]
        report['features_off'] = [l[:240] for l in log if re.search(r'has no place|differs from the pinned build|unavailable|refused|failed|FAILED|exception|deferred', l)][:60]
        report['features_off_count'] = len([l for l in log if re.search(r'has no place|differs from the pinned build', l)])
        text = proxy_log()
        report['mod_init_failed'] = [l[:400] for l in text.splitlines() if 'MOD_INIT_FAILED' in l][:2]
        report['package'] = [l for l in text.splitlines() if 'PACKAGE' in l][:6]
        report['refused_modules'] = sorted({l for l in text.splitlines() if 'MODULE_REFUSE' in l})[:20]
        report['network'] = sorted({re.sub(r'tid=\d+', '', l)[:200] for l in text.splitlines() if re.search(r'NET', l)})[:30]
        report['denied'] = sorted({l[:200] for l in text.splitlines() if 'DENY' in l})[:30]
        report['redirected_saves'] = sorted({l[:220] for l in text.splitlines() if 'REDIRECT' in l and re.search(r'(?i)packages', l)})[:20]
        report['mod_log'] = xbox_log().splitlines()[-25:]
        shot = EV / f'{tag}-xbox-{tag}-solo.png'
        subprocess.run([*kitenv.WINPY, win(TOOLS / 'shot.py'), str(xbox_pid), win(shot), '2'], capture_output=True, text=True, timeout=60,
                       env=dict(os.environ, SHOT_PRINTWINDOW='1', WSLENV='SHOT_PRINTWINDOW'))
        report['xbox_shot'] = shot.name if shot.exists() else None
        check('alive_xbox', xbox_pid in xbox_pids())
    except SystemExit as e:
        ok = False
        if str(e): report['stopped'] = str(e)
except SystemExit as e:
    ok = False
    if str(e): report['stopped'] = str(e)
finally:
    if xbox_pid: ps(f'Stop-Process -Id {xbox_pid} -ErrorAction SilentlyContinue'); report['stop_xbox'] = bool(until(lambda: xbox_pid not in xbox_pids(), 30))
    if t_start:   # the Xbox app's "The game has crashed" dialog for a start of ours stays open until closed
        report['crash_dialogs_closed'] = ps("Get-Process GamingServicesUI -ErrorAction SilentlyContinue | Where-Object { $_.StartTime -ge [DateTime]::Parse('%s') -and $_.MainWindowTitle -like '*DEATH STRANDING*' } | ForEach-Object { [void]$_.CloseMainWindow(); $_.Id }" % t_start).split()
    if t_start:   # the package's launch helper the shell started for us (it outlives a game that ended early)
        report['helpers_stopped'] = ps("Get-Process GameLaunchHelper -ErrorAction SilentlyContinue | Where-Object { $_.Path -like '*\\%s_*' -and $_.StartTime -ge [DateTime]::Parse('%s') } | ForEach-Object { Stop-Process -Id $_.Id; $_.Id }" % (FAMILY.split('_')[0], t_start)).split()
    if 0 in started: report['stop_s0'] = ds(0, 'stop')[-100:]
    subprocess.run(['powershell.exe', '-NoProfile', '-Command', "Get-Process openstrand-server -ErrorAction SilentlyContinue | Where-Object { $_.Path -like '*\\xbox-%s\\*' } | Stop-Process -Force" % tag], capture_output=True, timeout=60)
    tmp = mod0.with_suffix('.tmp'); tmp.write_text(original0); tmp.replace(mod0)
    if not had_ticket and TICKET.exists():
        try: TICKET.unlink(); report['ticket_left'] = 'removed'
        except OSError as e: report['ticket_left'] = str(e)
    if not had_proxy and proxy.exists() and not xbox_pids():
        try: proxy.unlink()
        except OSError as e: report['proxy_left'] = str(e)
    (EV / f'{tag}-xbox-mod.log').write_text(xbox_log()); (EV / f'{tag}-xbox-proxy.log').write_text(proxy_log())
    saves_after = tree_hash(XBOX_SAVES); report['xbox_saves_files_after'] = saves_after[1]
    check('xbox_cloud_saves_unchanged', saves_after == saves_before)
    if 0 in started:
        n = __import__('crashlog').run_faults(EV, 0); report['faults_s0'] = n; check('no_fault_records_s0', n == 0)
    if not SOLO:
        v = subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(LAB / 's0'), '--peer-instance', str(LAB / 's1')], capture_output=True, cwd=DS)
        check('verify_s0', v.returncode == 0)
        subprocess.run(['python3', str(TOOLS / 'savebase.py'), 's0', 'ep1'], capture_output=True)
report['pass'] = ok; report['seconds'] = round(time.time() - t0)
(EV / f'xboxgroup-{tag}.json').write_text(json.dumps(report, indent=1))
print(json.dumps(report, indent=1)); sys.exit(0 if ok else 1)
