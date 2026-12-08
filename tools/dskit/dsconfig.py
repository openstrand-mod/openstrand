"""Where this PC keeps the Death Stranding test copies, Steam and the kit's state: the one place the kit reads them.

The kit runs under WSL on the Windows PC that has the game. Every path the kit uses comes from here; no tool names a
folder of a particular PC. The settings are a JSON file, `$DSKIT_CONFIG`, else `~/.config/openstrand-dskit/dskit.json`
(copy `dskit.example.json`). Every key is optional:

    copies          Windows folder that holds the disposable copies s0, s1, s2 (default C:\\OpenStrandTest\\deathstranding)
    run_root        Windows folder for per-run files (pids, screenshots, tools); default `run` beside `copies`
    steam_root      Windows folder of Steam (default C:\\Program Files (x86)\\Steam)
    steam_account   this PC's Steam userdata folder name (digits), for the save snapshot's Steam Cloud root; optional
    local_appdata   Windows %LOCALAPPDATA% (default: asked from Windows once and kept in the state folder)
    windows_python  a Windows python.exe, for the tools that run natively (default C:\\Python311\\python.exe)
    state           Linux folder for baselines, evidence and locks (default ~/.local/state/openstrand-dskit)
    live_lock       Linux path of the live lock (one live run on the copies at a time); default `live.lock` in `state`.
                    Point every tool that drives these copies at the same file.
    evidence        Linux folder for each run's evidence (`<session>-live/`) and save baseline (`<session>-save-before.json`);
                    default `runs` in `state`. A real folder: the kit writes no file through a symbolic link.

`DSKIT_SESSION` names the evidence folder of a run (default `local`): runs with different names keep apart evidence.
"""
import json
import os
import re
import subprocess
from pathlib import Path, PureWindowsPath

HERE = Path(__file__).resolve().parent
DEFAULTS = {
    'copies': 'C:\\OpenStrandTest\\deathstranding',
    'run_root': '',
    'steam_root': 'C:\\Program Files (x86)\\Steam',
    'steam_account': '',
    'local_appdata': '',
    'windows_python': 'C:\\Python311\\python.exe',
    'state': '~/.local/state/openstrand-dskit',
    'live_lock': '',
    'evidence': '',
}
SESSION_NAME = re.compile(r'^[A-Za-z0-9][A-Za-z0-9_.-]{0,63}$')


def config_path(environ=os.environ):
    return Path(environ.get('DSKIT_CONFIG') or Path.home() / '.config/openstrand-dskit/dskit.json')


def load(environ=os.environ):
    """The settings: the defaults with the config file's keys over them. An unknown key or a wrong type is an error."""
    c = dict(DEFAULTS)
    p = config_path(environ)
    if p.is_file():
        data = json.loads(p.read_text(encoding='utf-8'))
        if not isinstance(data, dict): raise ValueError(f'{p}: not a JSON object')
        for k, v in data.items():
            if k.startswith('_'): continue                        # comments
            if k not in DEFAULTS: raise ValueError(f'{p}: unknown key {k!r} (known: {", ".join(DEFAULTS)})')
            if not isinstance(v, str): raise ValueError(f'{p}: {k} must be a string')
            c[k] = v
    if c['steam_account'] and not c['steam_account'].isdigit(): raise ValueError('steam_account must be digits')
    return c


def wsl(win):
    """C:\\a\\b -> /mnt/c/a/b (a path that is already a Linux path is returned as it is)."""
    s = str(win)
    if s.startswith('/'): return Path(s)
    p = PureWindowsPath(s)
    if not p.drive or len(p.drive) != 2: raise ValueError(f'not a Windows drive path: {s}')
    return Path('/mnt') / p.drive[0].lower() / Path(*p.parts[1:])


def win(path):
    """/mnt/c/a/b -> C:\\a\\b (a Windows path is returned as it is)."""
    s = str(path)
    m = re.match(r'^/mnt/([a-zA-Z])(/.*)?$', s)
    if not m: return s
    return f'{m.group(1).upper()}:' + (m.group(2) or '/').replace('/', '\\')


C = load()
COPIES_WIN = str(PureWindowsPath(C['copies']))
COPIES = wsl(COPIES_WIN)                                           # the copies' root, s0 s1 s2 inside
RUN_ROOT_WIN = str(PureWindowsPath(C['run_root'])) if C['run_root'] else str(PureWindowsPath(COPIES_WIN).parent / 'run')
RUN_ROOT = wsl(RUN_ROOT_WIN)
STEAM_ROOT = wsl(C['steam_root'])
STEAM_ACCOUNT = C['steam_account']
WINPY = [str(wsl(C['windows_python'])), '-I']                     # a native Windows Python, isolated mode
STATE = Path(os.path.expanduser(C['state'])).resolve()
SESSION = os.environ.get('DSKIT_SESSION') or 'local'
if not SESSION_NAME.match(SESSION): raise ValueError('DSKIT_SESSION: 1-64 letters, digits, . _ -')
LIVE_LOCK = Path(os.path.expanduser(C['live_lock'])).resolve() if C['live_lock'] else STATE / 'live.lock'
LIVE_HOLDER = LIVE_LOCK.with_name(LIVE_LOCK.stem + '.holder')     # who holds it, one line
EVIDENCE = Path(os.path.expanduser(C['evidence'])).resolve() if C['evidence'] else STATE / 'runs'
NOTES = EVIDENCE / SESSION                                   # N: N-live is the evidence, N-save-before.json the save baseline


def local_appdata():
    """Windows %LOCALAPPDATA% of this user, as a Linux path: from the config, else asked from Windows once and kept."""
    if C['local_appdata']: return wsl(C['local_appdata'])
    cache = STATE / 'local_appdata.txt'
    if cache.is_file(): return wsl(cache.read_text().strip())
    r = subprocess.run(['cmd.exe', '/c', 'echo %LOCALAPPDATA%'], capture_output=True, text=True, timeout=30, cwd='/mnt/c')
    v = r.stdout.strip().splitlines()[-1].strip() if r.returncode == 0 and r.stdout.strip() else ''
    if not v or '%' in v: raise RuntimeError('cannot ask Windows for %LOCALAPPDATA%: set local_appdata in ' + str(config_path()))
    STATE.mkdir(parents=True, exist_ok=True); cache.write_text(v + '\n')
    return wsl(v)


def slot(n):
    """The Linux path of copy n (s0, s1, s2)."""
    return COPIES / f's{int(n)}'


def run_dir(name):
    """The per-run Windows-side folder of this session (pids, screenshots), as a Linux path."""
    return RUN_ROOT / SESSION / name


if __name__ == '__main__':   # `python3 dsconfig.py`: what this PC's kit uses
    for k in ('COPIES', 'COPIES_WIN', 'RUN_ROOT', 'STEAM_ROOT', 'STEAM_ACCOUNT', 'WINPY', 'STATE', 'LIVE_LOCK', 'EVIDENCE', 'SESSION', 'NOTES'):
        print(f'{k:14} {globals()[k]}')
    print(f'{"config":14} {config_path()} ({"present" if config_path().is_file() else "absent: defaults"})')
