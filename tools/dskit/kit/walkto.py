#!/usr/bin/env python3
"""Walk a copy's porter to a game-axis point by feedback (test tool, keyboard input to that copy's window).
Usage: walkto.py SLOT TAG X Y [TOLERANCE_M] [FACE_DEG]
       walkto.py SLOT TAG --ahead METRES [TOLERANCE_M]     (the point METRES straight ahead of the porter's heading)
Reads the porter's position and heading from the copy's presence log, then in short legs: probes rays ahead
(`puppet.cargo ray`, obstacle_walk.py), chooses a clear heading toward the target, turns the camera (mouse look), holds W,
and checks for stuck (little progress while W is held: it steps back and tries the next heading around, and gives up with
the evidence instead of pushing W). An old mod build without the ray verb walks on the stuck check alone. Then optionally
turns to face FACE_DEG (game yaw: 0 north (+y), 90 east (+x)).
Prints one JSON line: at, yaw, distance, gain, result (arrived | stuck | timeout | no_position), probes (ok | unavailable),
legs, stuck (on a stuck or timeout: the last positions and headings tried). The whole walk (positions, headings, the
last probes) always goes to stderr. WALKTO_BUDGET_S (default 100) bounds the walk. The copy's window is focused once."""
import json, math, os, subprocess, sys, time
from pathlib import Path
TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS)); import kitenv, obstacle_walk as ow, smokelib
if len(sys.argv) < 5 or sys.argv[1] in ('-h', '--help'):
    print(__doc__); sys.exit(0 if sys.argv[1:2] in (['--help'], ['-h']) else 2)
slot, tag = int(sys.argv[1]), sys.argv[2]
ahead = float(sys.argv[4]) if sys.argv[3] == '--ahead' else None
if ahead is None: tx, ty = float(sys.argv[3]), float(sys.argv[4])
tol = float(sys.argv[5]) if len(sys.argv) > 5 else 1.2
face = float(sys.argv[6]) if len(sys.argv) > 6 and ahead is None else None
def keys(*steps):
    subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), str(slot), tag, 'keys', *steps], capture_output=True, text=True, timeout=60)
# This run's own presence log, named by the run's pid and creation time (obstacle_walk.presence_file): the newest of the
# folder by mtime was looked up on every read before, and on /mnt/c that took 8 s a read.
PRESENCE = ow.presence_file(slot, tag)
def local():
    return ow.read_pose(PRESENCE) if PRESENCE else None
wrap = ow.wrap
gain = [10.0]   # mouse units per degree, refined from each observed turn
def look(err):
    keys(f'look:{int(max(-2500, min(2500, gain[0] * err)))}:0', 'wait:250')
def turn_to(heading):
    """Turns the camera to the game yaw HEADING by mouse look (up to 3 tries until within 12 degrees)."""
    for _ in range(3):
        here = local()
        if not here: return
        err = wrap(heading - here[3])
        if abs(err) <= 12: return
        look(err); time.sleep(0.3)
        after = local()
        if after:
            turned = wrap(after[3] - here[3])
            if abs(turned) > 5 and (turned > 0) == (err > 0): gain[0] = max(4.0, min(25.0, gain[0] * err / turned))
log_text = smokelib.own_log(kitenv.N + '-live', tag, slot)
def rays(batch):
    def send(text): subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), str(slot), tag, 'cmd', 'puppet.cargo', 'ray', text],
                                   capture_output=True, text=True, timeout=60)
    return ow.ask_rays(batch, send, log_text, time.sleep, time.monotonic)
def hold_w(ms): keys(f'hold:W:{ms}', 'wait:150')
def back(ms): keys(f'hold:S:{ms}', 'wait:150')
keys('focus', 'wait:1200'); keys('tap:7C', 'wait:200')
budget = float(os.environ.get('WALKTO_BUDGET_S', '100'))
if ahead is not None:
    for _ in range(15):
        here = local()
        if here: break
        time.sleep(0.4)
    if not here: print(json.dumps(dict(at=None, yaw=None, distance=None, gain=gain[0], result='no_position'))); sys.exit(0)
    dx, dy = ow.unit(here[3]); tx, ty = here[0] + dx * ahead, here[1] + dy * ahead
    budget = min(budget, ahead / 1.5 * 2 + 20)
walker = ow.Walker(local, rays, turn_to, hold_w, back, time.monotonic, time.sleep, log=lambda t: print(t, file=sys.stderr))
done = walker.walk((tx, ty), tol, budget_s=budget)
if face is not None:
    for _ in range(6):
        time.sleep(0.4); here = local()
        if not here: break
        err = wrap(face - here[3])
        if abs(err) < 10: break
        keys(f'look:{int(max(-2500, min(2500, gain[0] * err)))}:0', 'wait:200', 'hold:W:120', 'wait:300')
end = local()
out = {'at': end and [round(end[0], 2), round(end[1], 2)], 'yaw': end and round(end[3], 1),
       'distance': end and round(math.hypot(tx - end[0], ty - end[1]), 2), 'gain': round(gain[0], 1)}
if done['result'] in ('stuck', 'timeout'):   # before result: callers keep the tail of this line
    e = done['evidence']
    out['stuck'] = dict(pos=e['positions'][-2:], heads=e['headings'][-3:], n=e['stuck_events'])
print(json.dumps(done), file=sys.stderr)   # the whole walk (positions, headings, last probes) for the caller's evidence
out.update(result=done['result'], probes=done['probes'], legs=done['legs'])
print(json.dumps(out))
