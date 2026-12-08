"""Settings for the game-free tests: import this BEFORE anything that imports dsconfig.

Writes a throwaway DSKIT_CONFIG (Windows-style paths that are never touched, a temp state folder, a fake Steam account) and
points the environment at it, so no test depends on, or reads, this PC's real settings or asks Windows anything."""
import atexit
import json
import os
import shutil
import tempfile
from pathlib import Path

_dir = Path(tempfile.mkdtemp(prefix='dskit-test-'))
atexit.register(shutil.rmtree, _dir, ignore_errors=True)
CONFIG = _dir / 'dskit.json'
CONFIG.write_text(json.dumps({
    'copies': 'C:\\dskit-test\\copies', 'run_root': 'C:\\dskit-test\\run', 'steam_root': 'C:\\dskit-test\\Steam',
    'steam_account': '1000001', 'local_appdata': 'C:\\dskit-test\\AppData\\Local', 'windows_python': 'C:\\dskit-test\\python.exe',
    'state': str(_dir / 'state')}))
os.environ['DSKIT_CONFIG'] = str(CONFIG)
os.environ.pop('DSKIT_SESSION', None)
os.environ.pop('DS_MOD', None)
