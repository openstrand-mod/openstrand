#!/usr/bin/env python3
"""link_smoke.py TAG: both porters walk in two copies over the mod's stand-in link (config key `link`, mod/link.h):
`poor` by default (12 % of packets lost, 100..300 ms each way, so reordered), LINK=internet for 2 % and 40..80 ms.
It is the walking regression (move2_smoke.py) with that key, plus its check that each copy's presentation delay rose
with the link and, on `poor`, that each copy's info log told its player the connection is slow. Every packet kind goes through the link, the handshake and the ordered streams included."""
import json, os, runpy, sys
from pathlib import Path
extra = json.loads(os.environ.get('MOVE2_EXTRA', '{}')); extra['link'] = os.environ.get('LINK', 'poor'); extra['notices'] = True   # poor: each copy is told the connection is slow
os.environ['MOVE2_EXTRA'] = json.dumps(extra)
runpy.run_path(str(Path(__file__).with_name('move2_smoke.py')), run_name='__main__')
