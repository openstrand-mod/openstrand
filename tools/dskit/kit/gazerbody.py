"""Order 15 (a test aid: btprobe hold pins the gazer): hold a materialised gazer (btprobe entity set), stand DIST from it, aim the camera, throw. gazerbody.py TAG SLOT PID [DIST] [LMB..]"""
import sys, re, time, math, subprocess, threading
sys.path.insert(0, __import__('os').path.dirname(__import__('os').path.abspath(__file__)))
if len(sys.argv) < 4 or sys.argv[1] in ('-h', '--help'): print(__doc__); sys.exit(0 if sys.argv[1:2] in (['--help'], ['-h']) else 2)
import storyplay as sp, camyaw, kitenv, smokelib
t, s, pid = sys.argv[1], int(sys.argv[2]), sys.argv[3]; dist = float(sys.argv[4]) if len(sys.argv) > 4 else 5
lmbs = [int(x) for x in sys.argv[5:]] or [400]
OBJ = smokelib.win(kitenv.KIT / 'objectives.py')
def facts():
    out = subprocess.run([*kitenv.WINPY, OBJ, pid], capture_output=True, text=True, timeout=90).stdout
    return {k: v for k, v in re.findall(r'(idfp_00127_\w+|m00127_todo_02_StateFact)\s+= (\d+)', out)}
def probe():
    sp.ds(t, s, 'cmd', 'puppet.cargo', 'btprobe', 'list'); time.sleep(2.2)
    log = sp._modlog(t, s).splitlines()
    i = max(j for j, l in enumerate(log) if 'BTPROBE row=end' in l)
    rows = []
    for l in reversed(log[max(0, i - 200):i]):
        if 'BTPROBE row=end' in l: break
        if 'BTPROBE row=bt' in l: rows.insert(0, dict(re.findall(r'(\w+)=(\S+)', l)))
    return rows, dict(re.findall(r'(\w+)=(\S+)', log[i]))
def answers(n=3):
    return [l[l.find('BTPROBE'):][:160] for l in sp._modlog(t, s).splitlines() if 'row=answer' in l][-n:]
rows, end = probe()
body = sorted([r for r in rows if r.get('kind') == 'gazer' and r.get('entity', '-') != '-'], key=lambda r: float(r['dist']))
if not body: print('no materialised gazer'); sys.exit(1)
g = body[0]; actor = g['actor']; print('target', g['id'], actor, g['actor_place'], 'life', g['life'], 'dist', g['dist'])
sp.ds(t, s, 'cmd', 'puppet.cargo', 'btprobe', 'hold', actor); time.sleep(1.2); print(answers(1))
gx, gy, gzz = (float(v) for v in g['actor_place'].split(',')); px, py, _ = (float(v) for v in end['porter'].split(','))
b = math.degrees(math.atan2(gx - px, gy - py))
best = None
for k in range(8):   # a hit that counted had the gazer 1.2 m above Sam's feet at ~4.7 m: pick the ring spot nearest that
    bb = b + 45 * k
    x, y = gx - dist * math.sin(math.radians(bb)), gy - dist * math.cos(math.radians(bb))
    sp.ds(t, s, 'cmd', 'puppet.ride', 'goto', x, y, gzz + 30); time.sleep(2)
    _, e = probe(); pz = float(e['porter'].split(',')[2]); score = abs((gzz - pz) - 1.2)
    print('  ring', k, 'dz %.1f' % (gzz - pz), flush=True)
    if best is None or score < best[0]: best = (score, x, y)
sp.ds(t, s, 'cmd', 'puppet.ride', 'goto', best[1], best[2], gzz + 30); time.sleep(3)
sp.stand_up(t, s)
for n, lmb in enumerate(lmbs):
    ok = False
    for _ in range(8):
        rows, end = probe(); g2 = next((r for r in rows if r.get('actor') == actor), None)
        if not g2: print('gazer gone'); break
        gx, gy, gzz = (float(v) for v in g2['actor_place'].split(',')); px, py, pz = (float(v) for v in end['porter'].split(','))
        want = math.degrees(math.atan2(gx - px, gy - py)) % 360; y = camyaw.cam(pid)[2][1]; err = (want - y + 540) % 360 - 180
        print('  cam', y, 'want', round(want, 1), 'err', round(err, 1), 'd %.1f' % math.hypot(gx - px, gy - py), 'gz-pz %.1f' % (gzz - pz), 'lod', g2.get('lod'), 'entity', g2.get('entity'), flush=True)
        if abs(err) < 3 and g2.get('entity', '-') != '-': ok = True; break
        if g2.get('entity', '-') == '-': print('  no body: skip'); break
        sp.pad_done(t, s, ['mouse %d 0 300' % int(err / 0.0209), 'wait 500'], timeout=20)
    if not ok: print('not aimed: stop'); break
    th = threading.Thread(target=lambda: sp.pad_done(t, s, ['key RMB 2200', 'key RMB+LMB %d' % lmb, 'key RMB 300', 'wait 4000'], timeout=30)); th.start()
    time.sleep(1.9); sp.ds(t, s, 'shot', 'gb%d' % n); th.join()
    f = facts(); rows3, _ = probe(); g3 = next((r for r in rows3 if r.get('actor') == actor), None)
    print('throw', n, 'lmb', lmb, 'facts', f, 'gazer after', g3 and (g3.get('lod'), g3.get('entity'), g3.get('life'), g3.get('flags')), flush=True)
    if f.get('idfp_00127_BloodGrenadeGazerKill') == '1' or f.get('m00127_todo_02_StateFact') not in (None, '0'): print('KILL COUNTED'); break
sp.ds(t, s, 'cmd', 'puppet.cargo', 'btprobe', 'off')
