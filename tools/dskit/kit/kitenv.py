"""Paths for the Death Stranding live kit, from dsconfig (the PC's settings) and the mod checkout under test.

N = the session's evidence base (N-live = evidence, N-save-before.json = the save baseline), DS = tools/dskit,
TOOLS = this folder, W = the mod checkout under test (DS_MOD, else the git checkout of the current directory, else the
checkout this kit is in), LAB = the copies' root (s0 s1 s2), RUN_ROOT = per-run Windows-side files, WINPY = a native
Windows Python, SESSION = the run's name (DSKIT_SESSION, default local)."""
import os, subprocess, sys
from pathlib import Path
KIT = Path(__file__).resolve().parent
TOOLS = str(KIT); DS = str(KIT.parent)
sys.path.insert(0, DS)
import dsconfig  # noqa: E402
if os.environ.get('DSKIT_FAST') == '1':   # fast timers (fast.py): every openstrand-server this run starts gets the test flag
    sys.path.insert(0, str(KIT)); __import__('fast').install()
SESSION = dsconfig.SESSION
N = str(dsconfig.NOTES)
LAB = dsconfig.COPIES
LAB_WIN = dsconfig.COPIES_WIN
RUN_ROOT = dsconfig.RUN_ROOT
WINPY = list(dsconfig.WINPY)
STATE = dsconfig.STATE
LIVE_LOCK = dsconfig.LIVE_LOCK
Path(N).parent.mkdir(parents=True, exist_ok=True)


def run_dir(name):
    """This session's Windows-side folder for one run (pids, shots), as a Linux path."""
    return dsconfig.run_dir(name)


def mod_checkout():
    w = os.environ.get('DS_MOD') or os.environ.get('W')          # given: it must be a mod checkout
    if not w:
        r = subprocess.run(['git', 'rev-parse', '--show-toplevel'], capture_output=True, text=True)
        w = r.stdout.strip() if r.returncode == 0 else ''
        if not w or not (Path(w) / 'mod' / 'config.cpp').is_file():
            w = str(KIT.parents[2])                               # else the checkout this kit is part of
    if not (Path(w) / 'mod' / 'config.cpp').is_file():
        sys.exit('dskit: no mod checkout: set DS_MOD to the OpenStrand checkout under test (or run from inside it)')
    return str(Path(w).resolve())


def __getattr__(name):
    if name == 'W': return mod_checkout()
    raise AttributeError(name)
