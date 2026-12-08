#!/usr/bin/env python3
"""The group regression in the relay's broadcast mode. Usage: broadcast_smoke.py TAG (prefix 9b)
Runs group_smoke.py with GROUP_MODE=broadcast: both copies get `relay_mode` "broadcast", the stand-ins run
`coop-swarm --mode broadcast` (they then hear every player near, not only s0), and both games' last `RELAY broadcast`
line must count nothing malformed. The pass conditions of group_smoke.py apply unchanged."""
import os, runpy, sys
from pathlib import Path
os.environ['GROUP_MODE'] = 'broadcast'
runpy.run_path(str(Path(__file__).with_name('group_smoke.py')), run_name='__main__')
