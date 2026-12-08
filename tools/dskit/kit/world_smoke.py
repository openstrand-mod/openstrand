#!/usr/bin/env python3
"""The launcher regression with the shared world on (see launcher_smoke.py, DS_LAUNCHER_WORLD). Usage: world_smoke.py TAG"""
import os, sys
from pathlib import Path
os.environ['DS_LAUNCHER_WORLD'] = '1'
os.execv(sys.executable, [sys.executable, '-B', str(Path(__file__).with_name('launcher_smoke.py')), *sys.argv[1:]])
