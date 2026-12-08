"""Imported first by the tests: a temporary DSKIT_CONFIG (state in a temp folder) so no test depends on, or writes to, this PC's settings."""
import atexit
import json
import os
import shutil
import tempfile

_dir = tempfile.mkdtemp(prefix='dskit-test-')
atexit.register(shutil.rmtree, _dir, True)
_cfg = os.path.join(_dir, 'dskit.json')
with open(_cfg, 'w') as f:
    json.dump({'state': os.path.join(_dir, 'state')}, f)
os.environ['DSKIT_CONFIG'] = _cfg
os.environ['DSKIT_SESSION'] = 'test'
