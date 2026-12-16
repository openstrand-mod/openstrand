#!/usr/bin/env python3
"""Walk a copy's porter to a game-axis point by feedback (test tool, keyboard input to that copy's window).
Usage: walkto.py SLOT TAG X Y [TOLERANCE_M] [FACE_DEG]
Reads the porter's position and heading from the copy's presence log, turns the camera toward the target (mouse look),
walks in short bursts, repeats; then optionally turns to face FACE_DEG (game yaw: 0 north (+y), 90 east (+x)).
Prints the final position and distance. The copy's window is focused once."""
import json, math, subprocess, sys, time
from pathlib import Path
slot, tag, tx, ty = int(sys.argv[1]), sys.argv[2], float(sys.argv[3]), float(sys.argv[4])
tol = float(sys.argv[5]) if len(sys.argv) > 5 else 1.2
face = float(sys.argv[6]) if len(sys.argv) > 6 else None
TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS)); import kitenv
import epiccopy; LAB = epiccopy.folder(slot) / 'redirect-data' / 'mod'   # DS_EPIC_SLOT: the Epic copy's mod folder
def keys(*steps):
    subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), str(slot), tag, 'keys', *steps], capture_output=True, text=True, timeout=60)
def presence_file():
    # This run's own presence log, named by the run's pid and creation time. The newest of the folder by mtime was
    # looked up on every read before: the slot's folder holds thousands of logs, and on /mnt/c that took 8 s a read,
    # so a walk made one step in a minute and a BT walk never got near the gazers. The glob is the fallback.
    try:
        run_file = Path(kitenv.N + '-live') / (f'run-{tag}.json' if slot == 0 else f'run-{tag}-s{slot}.json')
        r = json.loads(run_file.read_text()); p = LAB / f"presence-{r['pid']}-{r['created']:016x}.jsonl"
        if p.exists(): return p
    except (SystemExit, Exception): pass
    return max(LAB.glob('presence-*.jsonl'), key=lambda p: p.stat().st_mtime)
PRESENCE = presence_file()
def local():
    # Only the end of the log: the last lines that have a local pose (an animation row has none).
    try:
        with open(PRESENCE, 'rb') as f:
            size = f.seek(0, 2); f.seek(max(0, size - 65536)); tail = f.read().decode("utf-8", "replace").splitlines()[1 if size > 65536 else 0:]
    except OSError: return None
    for line in reversed(tail):
        try:
            l = json.loads(line)['local']
            if l.get('available'): return l['x'], l['z'], l['yaw_deg']
        except Exception: pass
    return None
wrap = lambda a: (a + 180) % 360 - 180
keys('focus', 'wait:1200'); keys('tap:7C', 'wait:200')
gain = 10.0   # mouse units per degree, refined from each observed turn
for step in range(60):
    time.sleep(0.4)
    here = local()
    if not here: continue
    x, y, yaw = here; d = math.hypot(tx - x, ty - y)
    if d < tol: break
    bearing = math.degrees(math.atan2(tx - x, ty - y)); err = wrap(bearing - yaw)
    if abs(err) > 15:
        keys(f'look:{int(max(-2500, min(2500, gain * err)))}:0', 'wait:250')
    keys(f'hold:W:{int(min(900, max(250, d * 220)))}', 'wait:150')
    after = local()
    if after and abs(err) > 15:
        turned = wrap(after[2] - yaw)
        if abs(turned) > 5 and (turned > 0) == (err > 0): gain = max(4.0, min(25.0, gain * err / turned))
if face is not None:
    for _ in range(6):
        time.sleep(0.4); here = local()
        if not here: break
        err = wrap(face - here[2])
        if abs(err) < 10: break
        keys(f'look:{int(max(-2500, min(2500, gain * err)))}:0', 'wait:200', 'hold:W:120', 'wait:300')
end = local()
print(json.dumps({'at': end and [round(end[0], 2), round(end[1], 2)], 'yaw': end and round(end[2], 1),
                  'distance': end and round(math.hypot(tx - end[0], ty - end[1]), 2), 'gain': round(gain, 1)}))
