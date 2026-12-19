"""The Xbox app's copy as one of the kit's copies (docs/design/xbox.md), as epiccopy.py does it for the Epic copy.

DS_XBOX_SLOT=0 or 1 puts the Xbox app's copy in that copy's place in a two-copy smoke: ds.py launches, stops and reads
it, the smokes find its mod folder and logs through epiccopy.folder(), and the memory readers move their RVAs through
the Xbox build map (imagemap.py). The other copy stays a kit copy. Settings, as xboxgroup_smoke.py's:
  DS_XBOX_GAME   the Xbox copy's folder (Windows path, ...\\XboxGames\\DSDC\\Content); launch puts the checkout's release
                 proxy (avrt.dll) beside its ds.exe and stop takes it away again when launch put it there
  DS_XBOX_DATA   a scratch data folder for that copy (Windows path): its isolated saves, its mod and mod.json, its logs
The Xbox app starts its copy itself, so nothing in the kit's environment reaches the game: launch writes the proxy's
start ticket (the launcher's file, single use, two minutes) with a kit copy's isolation for the data folder and starts
the package through the shell, as the launcher does. A ticket carries only the player's settings, so this copy has no
virtual pad and no kit timing switches: it loads its save by itself (auto_continue) and is driven by the mod's lab
lines (ds.py cmd). Scripted input (pad.script) needs the kit's test proxy, redirect/build/testpad-avrt.dll
(make -C redirect build/testpad-avrt.dll; never released), which launch puts beside ds.exe in place of the release
proxy when the copy's mod.json sets virtual_pad (proxy_dll). `xboxcopy.py init` gives its mod.json the other copy's
kit settings once.
The Xbox copy is not a kit copy: no source verification, no slot gates; its account's real saves (the package's
SystemAppData and the Xbox GameSave folders) are hashed before a launch and compared at its stop."""
import base64, glob, hashlib, json, os, re, shutil, subprocess, sys, time
from pathlib import Path

FAMILY = 'KOJIMAPRODUCTIONSCo.Ltd.DSDC_98qq2hk7wynyj'
START = 'shell:AppsFolder\\' + FAMILY + '!SubmissionMaster'
IMAGE = 'ds.exe'
SAVES = 'redirect-data/local/packages/' + FAMILY.lower() + '/systemappdata/xgs'   # in the data folder (the proxy's LocalAppData)
KIT = Path(__file__).resolve().parent


def slot():
    """The copy the Xbox copy stands in for (DS_XBOX_SLOT), or None."""
    value = os.environ.get('DS_XBOX_SLOT', '').strip()
    if not value: return None
    if value not in ('0', '1'): raise SystemExit('DS_XBOX_SLOT must be 0 or 1, not ' + repr(value))
    if os.environ.get('DS_EPIC_SLOT', '').strip(): raise SystemExit('DS_XBOX_SLOT and DS_EPIC_SLOT: one store copy at a time')
    return int(value)


def is_xbox(n):
    return n is not None and slot() == int(n)


def settings():
    missing = [k for k in ('DS_XBOX_GAME', 'DS_XBOX_DATA') if not os.environ.get(k)]
    if missing: raise SystemExit('the Xbox copy: set ' + ', '.join(missing) + ' (xboxcopy.py)')
    return os.environ['DS_XBOX_GAME'].rstrip('\\'), os.environ['DS_XBOX_DATA'].rstrip('\\')


def lin(p): return Path(subprocess.run(['wslpath', '-u', p], capture_output=True, text=True, check=True).stdout.strip())
def game(): return lin(settings()[0])
def data(): return lin(settings()[1])
def ps(cmd): return subprocess.run(['powershell.exe', '-NoProfile', '-Command', cmd], capture_output=True, text=True, timeout=60, cwd='/mnt/c').stdout
def local_app_data(): return lin(ps('[Environment]::GetFolderPath("LocalApplicationData")').strip())
def ticket(): return local_app_data() / 'OpenStrand' / 'launcher-session.ini'


def owns(path_text):
    """A process image path of the Xbox copy: its ds.exe in DS_XBOX_GAME or in its package's WindowsApps junction."""
    p = path_text.strip().lower()
    return p == (settings()[0] + '\\' + IMAGE).lower() or (('\\windowsapps\\' + FAMILY.split('_')[0].lower() + '_') in p and p.endswith('\\' + IMAGE))


def pids():
    """Processes of the Xbox copy's ds.exe (never a kit copy's)."""
    out = ps("Get-Process ds -ErrorAction SilentlyContinue | ForEach-Object { \"$($_.Id)|$($_.Path)\" }")
    return [int(l.split('|')[0]) for l in out.splitlines() if '|' in l and owns(l.split('|', 1)[1])]


def account_saves():
    """The Xbox account's real saves: the package's cloud save folders and the Xbox app's GameSave folder."""
    return [local_app_data() / 'Packages' / FAMILY / 'SystemAppData' / d for d in ('wgs', 'xgs')] + [game().parent.parent / 'GameSave']


def tree_hash(roots):
    """Every file below the folders, by path and bytes."""
    h = hashlib.sha256(); n = 0
    for r in roots:
        for f in sorted(Path(r).rglob('*')) if Path(r).exists() else []:
            if f.is_file():
                try: b = f.read_bytes()
                except OSError: b = b'<unreadable>'
                h.update(str(f).encode() + b'\0' + hashlib.sha256(b).digest()); n += 1
    return h.hexdigest(), n


def isolation(kit_slot, peers='127.0.0.1'):
    """What the start ticket carries: a kit copy's isolation environment (redirect_support.redirect_env of copy
    KIT_SLOT) pointed at the Xbox data folder, the release proxy's ticket keys only."""
    sys.path.insert(0, str(KIT.parent)); sys.path.insert(0, str(KIT)); import kitenv
    from common import load_profile
    from redirect_support import redirect_env
    game_win, data_win = settings()
    env = dict(redirect_env(load_profile(), kitenv.LAB / f's{int(kit_slot)}'))
    env.update(COOP_MODULE_INSTANCE=data_win, COOP_REDIRECT_INSTANCE=data_win + '\\redirect-data', COOP_NETWORK_PEERS=peers,
               COOP_REDIRECT_STEAM=game_win, COOP_MODULE_POLICY='allowlist', COOP_NETWORK_POLICY='enforce')
    return env


TICKET_KEYS = ('COOP_MODULE_INSTANCE', 'COOP_REDIRECT_INSTANCE', 'COOP_REDIRECT_STEAM', 'COOP_REAL_LOCAL', 'COOP_REAL_ROAMING',
               'COOP_REAL_DOCUMENTS', 'COOP_REAL_SAVEDGAMES', 'COOP_MODULE_POLICY', 'COOP_NETWORK_POLICY', 'COOP_NETWORK_PEERS')


def ticket_why(text):
    """"" when the release proxy would take this ticket (redirect/startup_policy.h parse and valid: every key once, none
    empty, no control character, the redirect folder below the data folder, no real folder inside it), else why not.
    The proxy stands down for a ticket it refuses and the game then runs unprotected, on the account's real saves."""
    lines = text.split('\n')
    if lines.pop() != '' or len(text.encode()) > 16384: return 'no line end after the last line, or longer than 16 KiB'
    values = {}
    for line in lines:
        key, eq, value = line.partition('=')
        if not eq or not key or not value: return 'an empty line or value: ' + repr(line)
        if any(ord(c) < 32 or ord(c) == 127 for c in line): return 'a control character: ' + repr(line)
        if key not in TICKET_KEYS + ('target', 'expires') or key in values: return 'an unknown or repeated key: ' + key
        values[key] = value
    missing = [k for k in TICKET_KEYS + ('target', 'expires') if k not in values]
    if missing: return 'without ' + ', '.join(missing)
    if not re.fullmatch(r'[0-9]{1,12}', values['expires']): return 'expires is no time'
    if values['COOP_NETWORK_POLICY'] != 'enforce' or values['COOP_MODULE_POLICY'] != 'allowlist': return 'a policy the release proxy refuses'
    def path(k): return values[k].replace('/', '\\').rstrip('\\').lower()
    root = path('COOP_MODULE_INSTANCE')
    if path('COOP_REDIRECT_INSTANCE') != root + '\\redirect-data': return 'COOP_REDIRECT_INSTANCE is not the data folder\'s redirect-data'
    for k in ('COOP_REAL_LOCAL', 'COOP_REAL_ROAMING', 'COOP_REAL_DOCUMENTS', 'COOP_REAL_SAVEDGAMES', 'COOP_REDIRECT_STEAM'):
        if not re.match(r'[a-z]:\\.', path(k)) or (path(k) + '\\').startswith(root + '\\'): return k + ' is no folder outside the data folder'
    return ''


def ticket_text(env, target, now=None):
    """The launcher's start ticket for TARGET (the Xbox ds.exe, Windows path): the release proxy's keys, two minutes.
    Refused here, before anything starts, when the proxy would not take it."""
    values = {k: env[k] for k in TICKET_KEYS}
    values.update(target=target, expires=str(int(now if now is not None else time.time()) + 120))
    text = ''.join(f'{k}={v}\n' for k, v in values.items())
    if why := ticket_why(text): raise SystemExit('the Xbox copy is not started: its start ticket holds ' + why)
    return text


# One Windows process starts the package and watches it: a start whose ticket is still there TAKE_MS after the game's process
# began runs without the proxy, on the account's real saves, and is stopped at once. (A start takes its ticket within about
# 0.7 s; the game first writes the account's saves about 5 s in, both seen live.)
TAKE_MS = 2500
WATCH = r"""
$ticket='%(ticket)s'; $t0=(Get-Date).AddSeconds(-1); $end=(Get-Date).AddSeconds(120)
if(-not (Test-Path -LiteralPath $ticket)){ 'none|no ticket'; exit }
Start-Process explorer.exe '%(start)s'
while((Get-Date) -lt $end){
  foreach($p in @(Get-Process ds -ErrorAction SilentlyContinue)){
    $path=$p.Path; if(-not $path){ continue }
    if($p.StartTime -lt $t0){ continue }
    if(-not (($path -like '*\WindowsApps\%(family)s_*\ds.exe') -or ($path -eq '%(game)s\ds.exe'))){ continue }
    while((Test-Path -LiteralPath $ticket) -and ((Get-Date)-$p.StartTime).TotalMilliseconds -lt %(take)d){ Start-Sleep -Milliseconds 50 }
    if(Test-Path -LiteralPath $ticket){ Stop-Process -Id $p.Id -Force; "$($p.Id)|stopped"; exit }
    "$($p.Id)|taken"; exit
  }
  Start-Sleep -Milliseconds 100
}
'none|not started'
"""


def start(ticket_path):
    """Start the package through the shell with the start ticket at TICKET_PATH in place: the game's process id. A game that
    does not take the ticket is stopped within about two seconds and the start fails; the ticket never outlives this call."""
    game_win = settings()[0]
    windows = subprocess.run(['wslpath', '-w', str(ticket_path)], capture_output=True, text=True, check=True).stdout.strip()
    if any("'" in x for x in (windows, game_win)): raise SystemExit('the Xbox copy: a folder name with an apostrophe')
    if pids(): raise SystemExit('the Xbox copy already runs')
    if why := ticket_why(Path(ticket_path).read_bytes().decode()): raise SystemExit('the Xbox copy is not started: its start ticket holds ' + why)
    script = WATCH % dict(ticket=windows, start=START, family=FAMILY.split('_')[0], game=game_win, take=TAKE_MS)
    try:
        out = subprocess.run(['powershell.exe', '-NoProfile', '-EncodedCommand', base64.b64encode(script.encode('utf-16-le')).decode()],
                             capture_output=True, text=True, timeout=180, cwd='/mnt/c').stdout.strip()
        pid, _, what = out.rpartition('\n')[2].strip().partition('|')
        if what == 'taken' and pid.isdigit(): return int(pid)
        if what == 'stopped': raise SystemExit(f'the Xbox copy did not take its start ticket: stopped (pid {pid}); it ran without the proxy for about {TAKE_MS / 1000:g} s')
        raise SystemExit('the Xbox copy did not start (signed in to the Xbox app?): ' + (out[-200:] or 'no answer'))
    finally:
        Path(ticket_path).unlink(missing_ok=True)


def account():
    """The Xbox copy's save folder in its DATA folder (`xgs/<user>_<title>`, the newest with a profile) and the save user
    its profile names (`ms_` and 32 hex digits); None, None before its first start. Never the account's real folder."""
    sys.path.insert(0, str(KIT)); import dsresign
    for prof in sorted(glob.glob(str(data() / SAVES / '*/profile/profile.dat')), key=os.path.getmtime, reverse=True):
        head, plain = dsresign.split(Path(prof).read_bytes()); plain = bytearray(plain); dsresign.xor(plain)
        return Path(prof).parent.parent, dsresign.user_id(plain)
    return None, None


def seed(source, only=None, profile_from=None):
    """epiccopy.seed for the Xbox copy: the checkpoint folders of baseline folder SOURCE as its data folder's only saves,
    each re-signed for its save user, and the kit copy PROFILE_FROM's profile. The game's other (empty) slot folders are
    made again by the game."""
    sys.path.insert(0, str(KIT)); import epiccopy
    if pids(): raise SystemExit('the Xbox copy is running: stop it first')
    folder, user = account()
    if not folder or not re.fullmatch(r'ms_[0-9a-fA-F]{32}', user or ''):
        raise SystemExit('the Xbox copy has no account profile yet: start it once to the title screen')
    names = [n for n in sorted(os.listdir(source)) if epiccopy.SAVE.match(n) and (only is None or n in only.split(','))]
    if not names: raise SystemExit(f'no checkpoint folders to seed in {source}')
    if profile_from is not None and epiccopy.steam_profile(profile_from): epiccopy.copy_signed(epiccopy.steam_profile(profile_from), folder / 'profile', user)
    for f in folder.iterdir():
        if epiccopy.SAVE.match(f.name): shutil.rmtree(f)
    for n in names: epiccopy.copy_signed(Path(source) / n, folder / n, user)
    return names


def init(other):
    """The Xbox copy's mod.json from kit copy OTHER's (the smokes' starting settings): its own slot number, its save
    loaded by itself (auto_continue) and no virtual pad (a ticket cannot switch the proxy's pad on)."""
    sys.path.insert(0, str(KIT)); import kitenv
    c = json.loads((kitenv.LAB / f's{int(other)}/redirect-data/mod/mod.json').read_text())
    c.update(slot=1 - int(other), auto_continue=True, virtual_pad=False)
    target = data() / 'redirect-data/mod/mod.json'; target.parent.mkdir(parents=True, exist_ok=True)
    tmp = target.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(target)
    return target


TEST_PROXY = 'testpad-avrt.dll'


def proxy_dll(tree, config):
    """The proxy for a start with mod config CONFIG: the player build's, or with virtual_pad the kit's own build of it
    (make -C redirect build/testpad-avrt.dll), the same code with the scripted gamepad, keyboard and mouse on. A ticket
    cannot switch those on in the player build."""
    build = Path(tree) / 'redirect/build'
    return build / TEST_PROXY if config.get('virtual_pad') and (build / TEST_PROXY).is_file() else build / 'avrt.dll'


def launch(n, run_file, peers='127.0.0.1'):
    """Start the Xbox copy in copy N's place: the checkout's mod.dll in its data folder, the release proxy beside its
    ds.exe, the start ticket, the package through the shell. The run file holds its identity (pid, creation time,
    image) and the hash of the account's real saves, so ds.py's alive and stop work as for a kit copy."""
    sys.path.insert(0, str(KIT.parent)); sys.path.insert(0, str(KIT)); import kitenv, dsconfig, epiccopy
    game_win, data_win = settings()
    run_file = Path(run_file)
    if run_file.exists(): raise SystemExit(f'run output exists: {run_file}')
    if not (game() / IMAGE).is_file() or not (game() / 'appxmanifest.xml').is_file(): raise SystemExit('DS_XBOX_GAME is not the Xbox copy')
    if pids(): raise SystemExit('the Xbox copy already runs')
    W = Path(kitenv.W); root = data() / 'redirect-data'
    for d in ('local', 'locallow', 'roaming', 'documents', 'savedgames', 'profile', 'mod'): (root / d).mkdir(parents=True, exist_ok=True)
    c = json.loads((root / 'mod/mod.json').read_text()) if (root / 'mod/mod.json').exists() else None
    if not c: raise SystemExit('the Xbox copy has no mod.json: xboxcopy.py init first')
    dll = proxy_dll(W, c)
    if c.get('virtual_pad') and dll.name != TEST_PROXY:   # no test proxy built: the player proxy has no scripted input, and refuses a config that asks for it
        c['virtual_pad'] = False
        tmp = root / 'mod/mod.json.tmp'; tmp.write_text(json.dumps(c)); tmp.replace(root / 'mod/mod.json')
    tmp = root / 'mod/mod.dll.tmp'; shutil.copy(W / 'mod/build/mod.dll', tmp); tmp.replace(root / 'mod/mod.dll')
    saves = tree_hash(account_saves())
    proxy = game() / 'avrt.dll'; added = not proxy.exists(); shutil.copy(dll, proxy)
    t = ticket(); t.parent.mkdir(parents=True, exist_ok=True)
    started = ps('Get-Date -Format o').strip()
    try:
        tmp = t.with_suffix('.tmp'); tmp.write_bytes(ticket_text(isolation(n, peers), game_win + '\\' + IMAGE).encode()); tmp.replace(t)
        pid = start(t)
    except BaseException:
        if t.exists(): t.unlink(missing_ok=True)
        if added and not pids(): proxy.unlink(missing_ok=True)   # nothing started: the Xbox folder as it was
        raise
    record = dict(epiccopy.identity(pid), pid=pid, session=dsconfig.SESSION, store='xbox', instance=str(data()), proxy_added=added,
                  started=started, account_saves=list(saves))
    tmp = run_file.with_suffix('.tmp'); tmp.write_text(json.dumps(record)); tmp.replace(run_file)
    return dict(record, run_file=str(run_file))


def stop(run_file):
    """Stop the recorded Xbox process by identity (pid, creation time, image); close the Xbox app's crash dialog and the
    package's launch helper of this start; the proxy goes when launch put it there; the account's real saves compared."""
    sys.path.insert(0, str(KIT.parent)); import dsconfig
    from redirect_support import Bridge
    r = json.loads(Path(run_file).read_text())
    if r.get('session') != dsconfig.SESSION: raise ValueError('PID belongs to another session (DSKIT_SESSION)')
    result = dict(ok=True, pid=r['pid'], stopped=(Bridge().stop(run_file) or {}).get('stopped', 'terminated'))
    for _ in range(15):
        if r['pid'] not in pids(): break
        time.sleep(1)
    since = r.get('started')
    if since:
        result['crash_dialogs_closed'] = ps("Get-Process GamingServicesUI -ErrorAction SilentlyContinue | Where-Object { $_.StartTime -ge [DateTime]::Parse('%s') -and $_.MainWindowTitle -like '*DEATH STRANDING*' } | ForEach-Object { [void]$_.CloseMainWindow(); $_.Id }" % since).split()
        result['helpers_stopped'] = ps("Get-Process GameLaunchHelper -ErrorAction SilentlyContinue | Where-Object { $_.Path -like '*\\%s_*' -and $_.StartTime -ge [DateTime]::Parse('%s') } | ForEach-Object { Stop-Process -Id $_.Id; $_.Id }" % (FAMILY.split('_')[0], since)).split()
    proxy = game() / 'avrt.dll'
    if r.get('proxy_added') and proxy.exists() and not pids():
        try: proxy.unlink(); result['proxy'] = 'removed'
        except OSError as e: result['proxy'] = 'left: ' + str(e)
    if r.get('account_saves'):
        now = list(tree_hash(account_saves()))
        result['account_saves_unchanged'] = now == r['account_saves']
        if not result['account_saves_unchanged']: result['ok'] = False
    return result


if __name__ == '__main__':
    if sys.argv[1:2] == ['init']:
        print(init(int(sys.argv[2]) if len(sys.argv) > 2 else 1 - (slot() if slot() is not None else 1)))
    else:
        print(__doc__); sys.exit(2)
