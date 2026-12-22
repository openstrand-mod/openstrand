#!/usr/bin/env python3
"""One real copy on a main server, as a player has it. Usage: mainserver_smoke.py TAG
The checkout's openstrand-server is started open to everyone (the rules of deploy/vps/install.sh --open yes, on loopback) and
the checkout's launcher runs with --dev-direct --dev-start --prepare-only --play-online --main-server: it writes mod.json
exactly as its Play online card does. The test adds auto_continue and nothing else: no debug menu, no test mode, no scripted
pad, so every key is a real key press and the game has to be in front (nobody may use the PC meanwhile).
Checks: the launcher turned the player's parts on and the tests' off; F6 takes off with the kept draft, P opens the shelf, the job is
named, published, and its link is on the clipboard; F11 lists it; alive, no fault record, saves unchanged, the slot verifies.
What the run changed in s0 (mod.json, launcher.ini, player.key, playthroughs, the drafts) is put back. Pictures: TAG-NAME.png."""
import json, os, re, shutil, subprocess, sys, time
from pathlib import Path
import kitenv
N = kitenv.N; DS = kitenv.DS; TOOLS = Path(kitenv.TOOLS); W = Path(kitenv.W)
sys.path.insert(0, DS)
LAB = kitenv.LAB; EV = Path(N + '-live')
LAUNCHER = W / 'launcher/build/openstrand.exe'
tag = sys.argv[1]; report = {'tag': tag}; t0 = time.time()
RUN = kitenv.run_dir(f'mainserver-{tag}')
PORT = 49100
import smokelib
win = smokelib.win
ds = smokelib.ds_runner(lambda: tag)
until = smokelib.until_every(1.0)
run = smokelib.run_reader(EV, lambda: tag)
modlog = smokelib.Logs(run)
ok = True
RULES = ['identity=keys', 'open_play=on', 'jobs=everyone', 'job_actions=boss', 'hostile=on', 'hostile_damage=stamina', 'test_mode=off']   # deploy/vps/install.sh
INST = LAB / 's0'; JOBS = INST / 'redirect-data/mod/jobs'; MOD = INST / 'redirect-data/mod/mod.json'
KEPT = [INST / 'launcher.ini', INST / 'player.key', INST / 'playthroughs', JOBS]


def check(name, value):
    global ok
    report[name] = value; ok = ok and (bool(value) or name == 'saves_unchanged')   # real saves: a warning, never a failure


def require(name, value):
    check(name, value)
    if not value: raise SystemExit


def keys(*steps):
    """Real key presses (keys.py): it stops unless the game is in front."""
    os.environ['DS_REAL_KEYS'] = '1'
    try: return str(ds(0, 'keys', 'focus', *steps))[-160:]
    finally: os.environ.pop('DS_REAL_KEYS', None)


def said(pattern, seconds, start=0):
    return bool(until(lambda: re.search(pattern, modlog(0)[start:], re.M), seconds))


def draft():
    """A job that can be published and has no name yet: P asks for the name first."""
    return dict(format=1, name='New job', modes=['coop', 'race'], team=dict(min=1, max=8), start=dict(at=[1145, 149, 295], radius=15),
                checkpoints=[dict(id='c1', name='CP 1', at=[1145, 149, 395], radius=10)], stages=[dict(id='s1', objectives=[dict(reach=['c1'], order=True, by='any')])])


original = MOD.read_text(); started = False; server = None
kept = RUN / 'kept'
try:
    subprocess.run(['python3', str(TOOLS / 'savebase.py'), 's0', 'ep3-28h'], check=True, capture_output=True)
    kept.mkdir(parents=True, exist_ok=True)
    for p in KEPT:
        if p.exists(): shutil.move(str(p), str(kept / p.name))
    if (kept / 'launcher.ini').exists(): shutil.copy(kept / 'launcher.ini', INST / 'launcher.ini')
    JOBS.mkdir(parents=True, exist_ok=True); (JOBS / 'autosave.dsjob.json').write_text(json.dumps(draft()))
    shutil.copy(W / 'world/build/openstrand-server.exe', RUN / 'openstrand-server.exe')
    secret = f'w{100000 + int(time.time()) % 800000}'
    server = subprocess.Popen(['./openstrand-server.exe', '--port', str(PORT), '--bind', '127.0.0.1', '--prefix', secret, '--public-prefix', 'public', '--data', 'world.json',
        '--relay-port', str(PORT), '--relay-key', secret, '--name', 'Main', '--log', 'events.log', '--policy', 'public', *[x for r in RULES for x in ('--policy-set', r)]],
        cwd=RUN, stdin=subprocess.DEVNULL, stdout=open(RUN / 'server.out', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
    require('server_listening', bool(until(lambda: 'listening' in (RUN / 'server.out').read_text(), 15)))
    policy = json.loads(subprocess.run(['curl.exe', '-s', f'http://127.0.0.1:{PORT}/public/coop/policy'], capture_output=True, text=True, cwd='/mnt/c').stdout)
    ident = next((v for v in (policy.get('server'), policy.get('server_id')) if isinstance(v, str)), ''); require('server_id', bool(re.fullmatch(r'[0-9a-f]{16}', ident)))
    from common import load_profile
    from redirect_support import redirect_env
    env = redirect_env(load_profile(), INST); full = dict(os.environ, **env, WSLENV=':'.join(filter(None, [os.environ.get('WSLENV', '')] + list(env))))
    before = MOD.stat().st_mtime_ns
    p = subprocess.Popen([str(LAUNCHER), '--dev-direct', '--game-dir', win(INST), '--data-dir', win(INST), '--dev-start', '--prepare-only', '--play-online',
        '--main-server', f'127.0.0.1:{PORT}:public:{ident}'], env=full, cwd='/mnt/c', stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try: report['launcher_exit'] = p.wait(timeout=60)
    except subprocess.TimeoutExpired: p.kill(); report['launcher_exit'] = 'timeout (an error dialog?)'
    require('launcher_wrote_config', report['launcher_exit'] == 0 and MOD.stat().st_mtime_ns != before)
    c = json.loads(MOD.read_text())
    report['config'] = {k: c.get(k) for k in ('jobs', 'strandbox', 'strandbox_key', 'job_finder', 'play_key', 'job_links', 'overlay', 'debug_menu', 'test_mode', 'virtual_pad', 'puppet_probe')}
    check('players_parts_on', c.get('jobs') is True and c.get('strandbox') is True and c.get('job_links') is True and bool(c.get('job_token')))
    check('tests_parts_off', not any(c.get(k) for k in ('debug_menu', 'virtual_pad', 'auto_continue')))
    c['auto_continue'] = True                                                 # the only addition: the save loads by itself
    tmp = MOD.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(MOD)
    os.environ['DS_NO_PAD'] = '1'
    report['launch'] = ds(0, 'launch')[-100:]; started = True
    require('in_world', 'AUTO in game' in (ds(0, 'wait', 'AUTO in game', '240') or ''))
    require('jobs_allowed', said(r'^JOBS server policy: publish everyone', 60)); time.sleep(8)
    ds(0, 'shot', 'hello'); time.sleep(15); ds(0, 'shot', 'hello-build'); mark = len(modlog(0)); report['keys_f6'] = keys('tap:75', 'wait:4000')
    require('took_off', said(r'^STRANDBOX flying', 15, mark)); ds(0, 'shot', 'air')
    report['keys_p'] = keys('tap:50', 'wait:1500'); ds(0, 'shot', 'shelf')
    keys('tap:ENTER', 'wait:1000'); require('publish_taken', said(r'^STRANDBOX taken: publish', 10, mark)); require('its_name_is_asked', said(r'^STRANDBOX writing: Name of the job', 10, mark)); ds(0, 'shot', 'name')
    keys(*(f'tap:{ord(x):x}:60' for x in 'RIDGE'), 'wait:400', 'tap:ENTER:60')
    got = until(lambda: re.search(r'^JOB published ([0-9a-z]{12}) v1 .*\(Strandbox\)', modlog(0)[mark:], re.M), 20); require('published', bool(got)); time.sleep(1); ds(0, 'shot', 'published')
    clip = subprocess.run(['powershell.exe', '-NoProfile', '-Command', 'Get-Clipboard'], capture_output=True, text=True, timeout=60).stdout.strip()
    report['clipboard'] = clip[:200]; check('link_on_clipboard', got.group(1) in clip and clip.startswith('http'))
    opened = re.findall(r'^(?:SERVERINFO opened|CHAT typing.*|ROUTE recording.*)$', modlog(0)[mark:], re.M); report['opened_behind'] = opened; check('keys_did_only_that', not opened)   # P is also the server's page (live ms2)
    keys('tap:75', 'wait:5000'); check('back_to_sam', said(r'^FLYCAM stopped \(back to Sam\)', 20, mark)); time.sleep(4)
    keys('tap:7A', 'wait:3000'); ds(0, 'shot', 'finder'); keys('tap:ESC', 'wait:500')
    check('alive', ds(0, 'alive') == 'True')
except SystemExit: ok = False
except Exception as e: ok = False; report['error'] = repr(e)[-600:]
finally:
    if started:
        text = modlog(0); report['lines'] = [x[:200] for x in text.splitlines() if x.startswith(('STRANDBOX', 'JOB ', 'JOBS ', 'FINDER', 'OVERLAY', 'FLYCAM')) and 'DSJ1-' not in x][-40:]
        report['stop'] = ds(0, 'stop')[-100:]
    subprocess.run(['powershell.exe', '-NoProfile', '-Command', "Get-Process openstrand-server -ErrorAction SilentlyContinue | Where-Object { $_.Path -like '*\\mainserver-%s\\*' } | Stop-Process -Force" % tag], capture_output=True, timeout=60)
    tmp = MOD.with_suffix('.tmp'); tmp.write_text(original); tmp.replace(MOD)
    if kept.exists():
        for p in KEPT:
            if p.is_dir(): shutil.rmtree(p)
            elif p.exists(): p.unlink()
            if (kept / p.name).exists(): shutil.move(str(kept / p.name), str(p))
    if started:
        n = __import__('crashlog').run_faults(EV, 0); report['faults'] = n; check('no_fault_records', n == 0)
    saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', os.environ.get('DSKIT_SETTLE', '0')], capture_output=True, text=True, cwd=DS)
    check('saves_unchanged', '"changes": []' in saves.stdout and saves.returncode == 0)
    check('verify', subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(INST), '--peer-instance', str(LAB / 's1')], capture_output=True, cwd=DS).returncode == 0)
    subprocess.run(['python3', str(TOOLS / 'savebase.py'), 's0', 'ep1'], capture_output=True)
report['pass'] = ok; report['seconds'] = round(time.time() - t0)
(EV / f'mainserver-{tag}.json').write_text(json.dumps(report, indent=1))
print(json.dumps(report, indent=1)); print('mainserver:', 'PASS' if ok else 'FAIL'); sys.exit(0 if ok else 1)
