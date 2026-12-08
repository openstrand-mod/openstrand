"""The camera of a running copy: position, the three rotation rows and each row's heading in degrees (the second is the
view's). Usage: camyaw.py PID   (reads group_play_read.py PID camera through the Windows Python)"""
import subprocess, json, math, sys
import kitenv, smokelib
GP = smokelib.win(kitenv.KIT / 'group_play_read.py')
def cam(pid):
    import time
    for _ in range(5):
        out = subprocess.run([*kitenv.WINPY, GP, str(pid), 'camera'], capture_output=True, text=True, timeout=60).stdout
        if out.strip(): break
        time.sleep(3)
    d = json.loads(out.strip().splitlines()[-1]); r = d['rot']
    rows = [r[0:3], r[3:6], r[6:9]]
    return d['pos'], rows, [round(math.degrees(math.atan2(v[0], v[1])) % 360, 1) for v in rows]
if __name__ == '__main__':
    if len(sys.argv) != 2 or sys.argv[1] in ('-h', '--help'): print(__doc__); sys.exit(0 if sys.argv[1:] in (['--help'], ['-h']) else 2)
    print(cam(sys.argv[1]))
