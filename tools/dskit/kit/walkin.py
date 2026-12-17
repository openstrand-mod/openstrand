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
import obstacle_walk as ow
def cam_yaw():
    return camyaw.cam(pid)[2][1]
def position():   # the porter's feet point from the presence log (game axes); else the camera's place (its height is not the feet's)
    pose = ow.read_pose(ow.presence_file(s, t) or '')
    if pose: return pose
    pos = camyaw.cam(pid)[0]
    return (pos[0], pos[1], pos[2], None)
def rays(batch):
    return ow.ask_rays(batch, lambda text: sp.ds(t, s, 'cmd', 'puppet.cargo', 'ray', text), lambda: sp.log(t, s), time.sleep, time.monotonic)
def turn_to(heading):   # the camera's heading is the way W goes
    err = (heading - cam_yaw() + 540) % 360 - 180
    if abs(err) > 6: sp.pad_done(t, s, ['mouse %d 0 300' % int(err / 0.0209), 'wait 400'], timeout=40)
def hold_w(ms): sp.pad_done(t, s, ['key W %d' % ms, 'wait 300'], timeout=40 + ms // 1000)
def back(ms): sp.pad_done(t, s, ['key S %d' % ms, 'wait 300'], timeout=40)
legs = int(__import__("os").environ.get("WALK_LEGS", "14"))
walker = ow.Walker(position, rays, turn_to, hold_w, back, time.monotonic, time.sleep, log=lambda m: print(m, flush=True), leg_ms=3000)
done = walker.walk((X, Y), tol=max(R - 30, 1.0), budget_s=legs * 25, max_legs=legs * 3)
print('walk', done['result'], 'at', done['at'], 'distance', done['distance'], 'legs', done['legs'], 'probes', done['probes'], flush=True)
if done['result'] in ('stuck', 'timeout'):
    print('evidence', done['evidence'], flush=True)
    # last resort after the helper gave up: jump, then sidestep and push on, as before
    sp.pad_done(t, s, ['key SPACE 300', 'wait 1500', 'key A 1500', 'key W 3000'], timeout=40)
print('after', todo1(), flush=True)
