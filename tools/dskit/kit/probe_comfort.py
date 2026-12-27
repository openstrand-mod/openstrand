#!/usr/bin/env python3
"""comfort.dll in the game (docs/design/comfort-mode.md) on one test copy: beside a mod whose own comfort switches are all off, under the enforced
network and with the copy's saves, so every switch that acts is comfort.dll's.

Steps:
 handin   order 1 of the story handed in with every switch on: after the confirm no key is pressed; the same is left behind as by hand
          (probe veteran, step byhand, run once before). On the save ep1 --only autosave1.
 labels   a truck filled with packages he has carried: no name, box or strand over them. On the save ep3-28h: PROBE_BASELINE=ep3-28h.
Usage: probe_comfort.py TAG [--steps handin|labels] [--dry] | --list. COMFORT_DLL: the file (default mod/build/comfort.dll of this checkout)."""
import json, os, re, shutil, sys
from pathlib import Path
import smokelib
from kitenv import LAB
from probekit import Probe
import probe_labels, probe_veteran

DATA = Path(LAB) / 's0/redirect-data'
ON = dict(skip_bt_camera=True, hide_tips=True, skip_results=True, skip_loading_wait=True, skip_scenes='all', cargo_labels='none')


def said(p):
    """What comfort.dll wrote: its own log, the newest one."""
    logs = sorted((DATA.parent / 'logs').glob('*_comfort_p*.log'), key=lambda f: f.stat().st_mtime)
    return [re.sub(r'^\S+ \S+ \S+ ', '', l) for l in logs[-1].read_text(errors='replace').splitlines()] if logs else []


def told(p, what, wanted):
    if p.dry: return p.record(what, None, [], 'dry')
    lines = said(p); missing = [w for w in wanted if not any(w in l for l in lines)]
    p.record(what, None, lines[-60:], 'unexpected' if missing or any('COMFORT off' in l for l in lines) else 'ok', missing=missing)


def handin(p):
    probe_veteran.byitself(p, own=False)
    told(p, "comfort.dll's own log", ['COMFORT running on the game thread', 'FLOW results: the last page confirmed', 'skipped by itself'])


def labels(p):
    probe_labels.fill(p); p.sleep(3); p.shot('comfort-labels'); told(p, "comfort.dll's own log", ['COMFORT running on the game thread', 'COMFORT labels: on'])


STEPS = [('handin', 'native', 'order 1 handed in, comfort.dll alone goes through what follows', handin), ('labels', 'native', 'a full truck, no label over it', labels)]
def config(selected):
    if '--dry' not in sys.argv:   # beside the mod, for this start
        (DATA / 'comfort').mkdir(exist_ok=True); shutil.copy2(os.environ.get('COMFORT_DLL', Path(__file__).resolve().parents[3] / 'mod/build/comfort.dll'), DATA / 'comfort/comfort.dll')
        (DATA / 'comfort/comfort.json').write_text(json.dumps(ON))
    return dict(puppet_probe=True, virtual_pad=True, jobs=True, strandbox=True, job_actions='boss')
smokelib.DS_ENV['DS_EXTRA_ENV'] += ',COOP_COMFORT=1'
PROBE = Probe('comfort', __doc__, STEPS, os.environ.get('PROBE_BASELINE', 'ep1 --only autosave1'), config)
if __name__ == '__main__': raise SystemExit(PROBE.main())
