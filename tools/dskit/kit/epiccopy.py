"""The Epic Games Store copy as one of the kit's copies (docs/design/epic.md).

DS_EPIC_SLOT=0 or 1 puts the Epic copy in that copy's place in a two-copy smoke (pullfree, livebuild, ...): ds.py
launches, stops and drives it, savebase.py seeds its saves, the smokes find its mod folder, logs and presence through
folder(), and the memory readers move their RVAs through the build map (imagemap.py). The other copy stays a kit copy.
Settings, as epicgroup_smoke.py's:
  DS_EPIC_GAME   the Epic copy's folder (Windows path); launch puts the checkout's release proxy (avrt.dll) beside its
                 executable and stop takes it away again when launch put it there
  DS_EPIC_DATA   a scratch data folder for that copy (Windows path): its isolated saves, its mod and mod.json, its logs
  DS_EPIC_START  a program that starts the Epic copy with the player's Epic sign-in and ownership token, run as
                 `PROGRAM launch <app>` (Legendary)
The Epic copy's account folder must already hold a profile (one earlier start to the title screen makes it).
`epiccopy.py init` gives its mod.json the other copy's kit settings once (epicgroup_smoke writes a launcher config
there and puts it back afterwards). The Epic copy is not a kit copy: no source verification, no slot gates; it runs
with a kit copy's isolation environment (enforced network, loopback only, Epic's sign-in hosts by the proxy's list)."""
import glob, json, os, re, shutil, subprocess, sys, time
from pathlib import Path

APP = 'c38f51843fdf4db0b24fc907b8d78221'
IMAGE = 'DeathStranding.exe'
SAVES = 'redirect-data/locallow/kojimaproductions/deathstrandingdc'
SAVE = re.compile(r'^(auto|manual|quick)save\d+$')
KIT = Path(__file__).resolve().parent


def slot():
    """The copy the Epic copy stands in for (DS_EPIC_SLOT), or None."""
    value = os.environ.get('DS_EPIC_SLOT', '').strip()
    if not value: return None
    if value not in ('0', '1'): raise SystemExit('DS_EPIC_SLOT must be 0 or 1, not ' + repr(value))
    return int(value)


def is_epic(n):
    return n is not None and slot() == int(n)


def is_store_copy(n):
    """Copy N is a store's own copy (Epic or Xbox app) standing in for a kit copy: no kit gates, no source verification."""
    sys.path.insert(0, str(KIT)); import xboxcopy
    return is_epic(n) or xboxcopy.is_xbox(n)


def settings():
    missing = [k for k in ('DS_EPIC_GAME', 'DS_EPIC_DATA', 'DS_EPIC_START') if not os.environ.get(k)]
    if missing: raise SystemExit('the Epic copy: set ' + ', '.join(missing) + ' (epiccopy.py)')
    return os.environ['DS_EPIC_GAME'], os.environ['DS_EPIC_DATA'], os.environ['DS_EPIC_START']


def lin(p): return Path(subprocess.run(['wslpath', '-u', p], capture_output=True, text=True, check=True).stdout.strip())
def start_program():
    """DS_EPIC_START as WSL starts it: a Windows path by its /mnt form."""
    start = settings()[2]
    return str(lin(start)) if re.match(r'[A-Za-z]:\\', start) else start
def game(): return lin(settings()[0])
def data(): return lin(settings()[1])


def folder(n):
    """The folder of copy N: the Epic data folder when N is DS_EPIC_SLOT, the Xbox one when it is DS_XBOX_SLOT
    (xboxcopy.py), else the kit copy sN."""
    if is_epic(n): return data()
    sys.path.insert(0, str(KIT)); import xboxcopy
    if xboxcopy.is_xbox(n): return xboxcopy.data()
    sys.path.insert(0, str(KIT)); import kitenv
    return kitenv.LAB / f's{int(n)}'


def wsl(env): return dict(os.environ, **env, WSLENV=':'.join(filter(None, [os.environ.get('WSLENV', '')] + list(env))))
def ps(cmd): return subprocess.run(['powershell.exe', '-NoProfile', '-Command', cmd], capture_output=True, text=True, timeout=60).stdout


def pids():
    """Processes of the Epic copy's executable in DS_EPIC_GAME (never another copy)."""
    out = ps(f"Get-Process {IMAGE[:-4]} -ErrorAction SilentlyContinue | ForEach-Object {{ \"$($_.Id)|$($_.Path)\" }}")
    want = (settings()[0].rstrip('\\') + '\\' + IMAGE).lower()
    return [int(l.split('|')[0]) for l in out.splitlines() if '|' in l and l.split('|', 1)[1].strip().lower() == want]


def isolation(kit_slot, peers='', extra=None):
    """A kit copy's isolation environment (redirect_support.redirect_env of copy KIT_SLOT: its module policy, object
    names and enforced network), pointed at the Epic data folder."""
    sys.path.insert(0, str(KIT.parent)); sys.path.insert(0, str(KIT)); import kitenv
    from common import load_profile
    from redirect_support import redirect_env, quiet_env
    data_win = settings()[1]
    env = dict(redirect_env(load_profile(), kitenv.LAB / f's{int(kit_slot)}'))
    env.update(COOP_MODULE_INSTANCE=data_win, COOP_REDIRECT_INSTANCE=data_win + '\\redirect-data', COOP_NETWORK_PEERS=peers,
               COOP_THREAD_TRACE='1', COOP_VIRTUAL_PAD='1', COOP_BACKGROUND_FPS=os.environ.get('DS_BACKGROUND_FPS', '2'), **quiet_env(), **(extra or {}))
    return env


def account():
    """The Epic copy's account folder (32 hex digits, the one with a profile) and the save user its profile names."""
    sys.path.insert(0, str(KIT)); import dsresign
    for prof in sorted(glob.glob(str(data() / SAVES / '*/profile/profile.dat')), key=os.path.getmtime, reverse=True):
        if not re.fullmatch(r'[0-9a-f]{32}', Path(prof).parent.parent.name): continue
        raw = Path(prof).read_bytes(); head, plain = dsresign.split(raw); plain = bytearray(plain); dsresign.xor(plain)
        return Path(prof).parent.parent, dsresign.user_id(plain)
    return None, None


def copy_signed(src, to, user):
    """Every file of src into to, a save block re-signed for user (a file that is not one, a picture or a .cfg, as it is)."""
    sys.path.insert(0, str(KIT)); import dsresign
    to.mkdir(parents=True, exist_ok=True)
    for f in src.iterdir():
        if f.is_file():
            raw = f.read_bytes()
            try: raw = dsresign.resign(raw, user)
            except Exception: pass
            (to / f.name).write_bytes(raw)


def steam_profile(n):
    """The newest profile folder of kit copy N."""
    sys.path.insert(0, str(KIT)); import kitenv
    saves = kitenv.LAB / f's{int(n)}/redirect-data/local/kojimaproductions/deathstrandingdc'
    profiles = [f for f in saves.glob('*/profile') if (f / 'profile.dat').is_file()]
    return max(profiles, key=lambda f: (f / 'profile.dat').stat().st_mtime) if profiles else None


def seed(source, only=None, profile_from=None):
    """The checkpoint folders of baseline folder SOURCE (savebase.py's) as the Epic account's only saves, each re-signed
    for it, and the kit copy PROFILE_FROM's profile re-signed (the same settings and choices, no first-start dialogs)."""
    if pids(): raise SystemExit('the Epic copy is running: stop it first')
    account_dir, user = account()
    if not (account_dir and user == 'epic_' + account_dir.name):
        raise SystemExit('the Epic copy has no account profile yet: start it once to the title screen')
    if profile_from is not None and steam_profile(profile_from): copy_signed(steam_profile(profile_from), account_dir / 'profile', user)
    for f in account_dir.iterdir():
        if SAVE.match(f.name): shutil.rmtree(f)
    names = [n for n in sorted(os.listdir(source)) if SAVE.match(n) and (only is None or n in only.split(','))]
    for n in names: copy_signed(Path(source) / n, account_dir / n, user)
    return names


def init(other):
    """The Epic copy's mod.json from kit copy OTHER's (the smokes' starting settings), its own slot number."""
    sys.path.insert(0, str(KIT)); import kitenv
    c = json.loads((kitenv.LAB / f's{int(other)}/redirect-data/mod/mod.json').read_text())
    c['slot'] = 1 - int(other)
    target = data() / 'redirect-data/mod/mod.json'; target.parent.mkdir(parents=True, exist_ok=True)
    tmp = target.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(target)
    return target


def identity(pid):
    """{'created', 'image'} of a running process (windows_runner's identity), from the native Windows Python."""
    sys.path.insert(0, str(KIT)); import kitenv
    code = ("import ctypes as c,json,sys\nk=c.WinDLL('kernel32',use_last_error=True);k.OpenProcess.restype=c.c_void_p\n"
            "k.GetProcessTimes.argtypes=[c.c_void_p]+[c.c_void_p]*4;k.QueryFullProcessImageNameW.argtypes=[c.c_void_p,c.c_ulong,c.c_wchar_p,c.POINTER(c.c_ulong)]\n"
            "h=k.OpenProcess(0x1000,False,int(sys.argv[1]));t=[c.c_uint64() for _ in range(4)];n=c.c_ulong(32768);b=c.create_unicode_buffer(n.value)\n"
            "assert h and k.GetProcessTimes(h,*[c.byref(x) for x in t]) and k.QueryFullProcessImageNameW(h,0,b,c.byref(n))\n"
            "print(json.dumps({'created':t[0].value,'image':b.value}))")
    r = subprocess.run([*kitenv.WINPY, '-c', code, str(pid)], capture_output=True, text=True, timeout=60)
    return json.loads(r.stdout.strip().splitlines()[-1])


def launch(n, run_file, extra_env=None):
    """Start the Epic copy in copy N's place: the checkout's mod.dll in its data folder, the release proxy beside its
    executable, Legendary with the isolation environment. The run file holds its identity (pid, creation time, image),
    so ds.py's alive and stop work as for a kit copy."""
    sys.path.insert(0, str(KIT.parent)); sys.path.insert(0, str(KIT)); import kitenv, dsconfig
    game_win, data_win, _ = settings(); start = start_program()
    run_file = Path(run_file)
    if run_file.exists(): raise SystemExit(f'run output exists: {run_file}')
    if not (game() / IMAGE).is_file(): raise SystemExit(f'no {IMAGE} in DS_EPIC_GAME')
    if pids(): raise SystemExit('the Epic copy already runs')
    W = Path(kitenv.W); root = data() / 'redirect-data'
    for d in ('local', 'roaming', 'documents', 'savedgames', 'profile', 'mod'): (root / d).mkdir(parents=True, exist_ok=True)
    tmp = root / 'mod/mod.dll.tmp'; shutil.copy(W / 'mod/build/mod.dll', tmp); tmp.replace(root / 'mod/mod.dll')
    proxy = game() / 'avrt.dll'; added = not proxy.exists(); shutil.copy(W / 'redirect/build/avrt.dll', proxy)
    out = run_file.with_suffix('.start.out')
    try:
        subprocess.Popen([start, 'launch', APP, '--skip-version-check'], env=wsl(isolation(n, extra=extra_env)), cwd='/mnt/c',
                         stdin=subprocess.DEVNULL, stdout=out.open('w'), stderr=subprocess.STDOUT, start_new_session=True)
        deadline = time.time() + 180; pid = None
        while time.time() < deadline and not pid:
            found = pids(); pid = found[0] if found else None
            if not pid: time.sleep(2)
        if not pid: raise SystemExit('the Epic copy did not start within 180 s (Epic sign-in expired? ' + out.read_text(errors='replace')[-300:] + ')')
    except BaseException:
        if added and not pids(): proxy.unlink(missing_ok=True)   # nothing started: the Epic folder as it was
        raise
    record = dict(identity(pid), pid=pid, session=dsconfig.SESSION, store='epic', instance=str(data()), proxy_added=added)
    tmp = run_file.with_suffix('.tmp'); tmp.write_text(json.dumps(record)); tmp.replace(run_file)
    return dict(record, run_file=str(run_file))


def stop(run_file):
    """Stop the recorded Epic process by identity (pid, creation time, image); the proxy goes when launch put it there."""
    sys.path.insert(0, str(KIT.parent)); import dsconfig
    from redirect_support import Bridge
    r = json.loads(Path(run_file).read_text())
    if r.get('session') != dsconfig.SESSION: raise ValueError('PID belongs to another session (DSKIT_SESSION)')
    result = dict(ok=True, pid=r['pid'], stopped=(Bridge().stop(run_file) or {}).get('stopped', 'terminated'))
    proxy = game() / 'avrt.dll'
    if r.get('proxy_added') and proxy.exists():
        for _ in range(10):
            if not pids(): break
            time.sleep(1)
        try: proxy.unlink(); result['proxy'] = 'removed'
        except OSError as e: result['proxy'] = 'left: ' + str(e)
    return result


if __name__ == '__main__':
    if sys.argv[1:2] == ['init']:
        print(init(int(sys.argv[2]) if len(sys.argv) > 2 else 1 - (slot() if slot() is not None else 1)))
    else:
        print(__doc__); sys.exit(2)
