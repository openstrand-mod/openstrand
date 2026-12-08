"""walkin.py TAG SLOT PID X Y R [here|FROMX,FROMY]: put Sam outside circle (X,Y,R) to the west (or at FROMX,FROMY; `here`:
stay) and walk him in on foot. Prints order 15's objective facts (objectives.py) before and after; WALK_LEGS (14) bounds the legs."""
import sys, time, math
sys.path.insert(0, __import__('os').path.dirname(__import__('os').path.abspath(__file__)))
if len(sys.argv) < 7 or sys.argv[1] in ('-h', '--help'): print(__doc__); sys.exit(0 if sys.argv[1:2] in (['--help'], ['-h']) else 2)
import storyplay as sp, camyaw, subprocess, re, kitenv, smokelib
t, s, pid = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]); X, Y, R = map(float, sys.argv[4:7])
start = sys.argv[7] if len(sys.argv) > 7 else ''
if start != 'here':
    fx, fy = (map(float, start.split(',')) if start else (X - R - 25, Y))
    sp.ds(t, s, 'cmd', 'puppet.ride', 'goto', fx, fy, 260); time.sleep(8); sp.stand_up(t, s)
def todo1():
    o = subprocess.run([*kitenv.WINPY, smokelib.win(kitenv.KIT / 'objectives.py'), str(pid)], capture_output=True, text=True, timeout=120).stdout
    return dict(re.findall(r'(m00127_todo_0[12]_StateFact|idfp_00127_\w+)\s+= (\d)', o))  # order 15's facts only
print('before', todo1(), flush=True)
last = None
for leg in range(int(__import__("os").environ.get("WALK_LEGS", "14"))):
    pos, rows, b = camyaw.cam(pid)
    want = math.degrees(math.atan2(X - pos[0], Y - pos[1])) % 360
    err = (want - b[1] + 540) % 360 - 180
    print('leg', leg, 'pos %.0f,%.0f' % (pos[0], pos[1]), 'dist %.0f' % math.hypot(X - pos[0], Y - pos[1]), 'cam %.0f want %.0f' % (b[1], want), flush=True)
    if math.hypot(X - pos[0], Y - pos[1]) < R - 30: break
    stuck = last and math.hypot(pos[0] - last[0], pos[1] - last[1]) < 3; last = pos
    steps = ['mouse %d 0 300' % int(err / 0.0209), 'wait 400']
    steps += (['key SPACE 300', 'wait 1500', 'key A 1500', 'key W 3000'] if stuck else ['key W 5000'])
    sp.pad_done(t, s, steps, timeout=40)
print('after', todo1(), flush=True)
