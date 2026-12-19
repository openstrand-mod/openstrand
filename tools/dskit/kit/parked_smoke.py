#!/usr/bin/env python3
"""A parked truck is made, withdrawn, then taken and driven in the other game.

Two group-play copies on openstrand-server, ep3-28h. State assertions use memory readers,
server responses and game-thread state reads. Authored game-free; live run pending.
Usage: parked_smoke.py TAG [--dry|--plan].
"""
import json, math, os, re, shutil, subprocess, sys, time
from pathlib import Path
from feature_smoke import entry, Runtime
entry('parked', __doc__, __file__)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
N = __import__('kitenv').N + ''; DS = __import__('kitenv').DS + ''; TOOLS = Path(__import__('kitenv').TOOLS); W = Path(__import__('kitenv').W)
LAB = __import__('kitenv').LAB; EV = Path(N + '-live'); PY = [*__import__('kitenv').WINPY]
base = sys.argv[1]; report = {'tag': base}; ok = True; t0 = time.time()
PORT = 47951; RPORT = 47952; KEY = 'pk' + re.sub(r'\W', '', base)
RUN = __import__('kitenv').run_dir(f'pk-{base}')
tag = base + 'a'
TRUCK = 0x3e26790
WAYPOINTS = [('1061.5', '423.5', None), ('1061.5', '417.5', None), ('1055.2', '418.5', None), ('1055.2', '418.5', '35')]
DOOR = ('1055.2', '418.5', '143.7', '35')   # beside the garage truck's door, on the garage floor
# Where a porter stands to get in, in the truck's frame (metres ahead of its middle and to its left): the host gets in at the
# garage from 1 m ahead, 2.5 m to the left. The last is the other side.
DOORS = ((1.0, 2.5), (1.0, 2.1), (0.5, 2.3), (1.5, 2.3), (1.0, -2.5))
def door_spot(start, end, at, ahead, left):
    """(x, y, heading) beside a truck at AT, facing it, AHEAD and LEFT of its middle. It faces the way it drove, straight from START to END."""
    d = math.hypot(end[0] - start[0], end[1] - start[1]); fx, fy = (end[0] - start[0]) / d, (end[1] - start[1]) / d
    dx, dy = fx * ahead - fy * left, fy * ahead + fx * left
    return at[0] + dx, at[1] + dy, math.degrees(math.atan2(-dx, -dy)) % 360
def check(name, value):
    global ok
    report[name] = value if isinstance(value, (bool, int, float, str, list, dict)) else bool(value); ok = ok and bool(value)
import smokelib
ds = smokelib.ds_runner(lambda: tag, runtime=lambda: runtime)
until = smokelib.until_every(2)
win = smokelib.win
run = lambda slot: runtime.run(slot)
log = smokelib.Logs(run)
def http(method, path, body=None, token=''):
    code = ("import json,sys,urllib.request as u\nb=sys.argv[3].encode() if sys.argv[3] else None\nr=u.Request(sys.argv[2],data=b,method=sys.argv[1])\n"
            "sys.argv[4] and r.add_header('Authorization','Bearer '+sys.argv[4])\nprint(u.urlopen(r,timeout=5).read().decode())")
    r = subprocess.run(PY + ['-c', code, method, f'http://127.0.0.1:{PORT}/{KEY}{path}', json.dumps(body) if body is not None else '', token or ''], capture_output=True, text=True, timeout=20)
    return json.loads(r.stdout) if r.stdout.strip() else {}
def keys(slot, *steps): return ds(slot, 'keys', *steps)
def base_of(slot): return subprocess.run(PY + [win(TOOLS / 'modbase.py'), str(run(slot)['pid']), 'ds.exe'], capture_output=True, text=True).stdout.strip()
def entity(slot, addr):
    out = subprocess.run(PY + [win(TOOLS / 'ent.py'), str(run(slot)['pid']), base_of(slot), addr], capture_output=True, text=True).stdout
    m = re.search(r'vt (0x[0-9a-f]+) pos ([-\d.]+) ([-\d.]+) ([-\d.]+)', out)
    return (int(m.group(1), 16), tuple(map(float, m.groups()[1:]))) if m else (None, None)
# Read-only, in the game's process: every online vehicle actor (source bits 0x1000) of the bike and truck units, with its
# id, flags (bit 31: driven by this porter), entity, the entity's vtable (an RVA) and position (game_offsets.md,
# "Vehicles left by other players").
ONLINE = r'''
import ctypes,struct,sys,json
k=ctypes.WinDLL('kernel32');k.OpenProcess.restype=ctypes.c_void_p;k.ReadProcessMemory.argtypes=[ctypes.c_void_p,ctypes.c_void_p,ctypes.c_void_p,ctypes.c_size_t,ctypes.POINTER(ctypes.c_size_t)];h=k.OpenProcess(0x0410,False,int(sys.argv[1]));sys.path.insert(0,sys.argv[3]);import imagemap;B=imagemap.loaded(int(sys.argv[1]),int(sys.argv[2],16))
def rd(a,n):
    b=ctypes.create_string_buffer(n);g=ctypes.c_size_t()
    if not a or not k.ReadProcessMemory(h,ctypes.c_void_p(a),b,n,ctypes.byref(g)) or g.value!=n:raise RuntimeError('vehicle memory unreadable')
    return b.raw
def q(a):d=rd(a,8);return struct.unpack('<Q',d)[0] if len(d)==8 else 0
def u(a):d=rd(a,4);return struct.unpack('<I',d)[0] if len(d)==4 else 0
out=[];m=q(B+0x7bfecc0)
if not m:raise RuntimeError('vehicle manager unavailable')
for t in (2,3):
    un=q(m+0x28+8*t) if m else 0;n=u(un+0x40) if un else 0;arr=q(un+0x48) if un else 0
    for i in range(min(n,512)):
        a=q(arr+8*i)
        if not a or not rd(a+0x20,1) or rd(a+0x20,1)==b'\0':continue
        f=u(a+0x198)
        if f&0x1800!=0x1000:continue
        p=q(a+0x1b8);ln=u(p-8) if p else 0;name=rd(p,ln).decode('latin1') if 0<ln<=64 else ''
        ref=q(a+0x68);e=ref-0x20 if ref else 0;vt=q(e)-B if e else 0;pos=struct.unpack('<3d',rd(e+0xc8,24)) if e and len(rd(e+0xc8,24))==24 else None
        out.append(dict(unit=t,actor=hex(a),flags=hex(f),id=name,entity=hex(e) if e else None,vt=hex(vt) if e else None,pos=pos))
print(json.dumps(out))
'''
def online(slot):
    r = subprocess.run(PY + ['-c', ONLINE, str(run(slot)['pid']), base_of(slot), win(TOOLS)], capture_output=True, text=True, timeout=60)
    try: return json.loads(r.stdout)
    except Exception as error: raise RuntimeError('online vehicle reader failed: ' + (r.stdout + r.stderr)[-300:]) from error
def copy_of(slot, vid): return next((v for v in online(slot) if v['id'] == vid), None)
runtime = Runtime('parked', base, N, DS, TOOLS, W, LAB, RUN)
import epiccopy   # DS_EPIC_SLOT, DS_XBOX_SLOT: a store copy's data folder in that copy's place
mods = [epiccopy.folder(s) / 'redirect-data/mod/mod.json' for s in (0, 1)]; originals = [m.read_text() for m in mods]
tokens = [None, None]; session = 0
ACCOUNTS = ('hostsam', 'visitsam')
def configure(i):
    global session
    c = runtime.config(originals[i]); session = session or c['session']
    c.update(server='127.0.0.1', session=session, game_thread=True, puppet_probe=True, partner_tag=True, others=32, relay=f'127.0.0.1:{RPORT}', relay_key=KEY, relay_mode='broadcast', player_id=201 + i,
             nickname=('Host Sam', 'Visiting Sam')[i], online_server=f'http://127.0.0.1:{PORT}/{KEY}/k/{ACCOUNTS[i]}/auth/ds', virtual_pad=True, strand_token=tokens[i], strand_notices=True,
             others_vehicles=True, parked_vehicles=True)
    t = mods[i].with_suffix('.tmp'); t.write_text(json.dumps(c)); t.replace(mods[i])
def launch(slot):
    report[f'launch{slot}-{tag}'] = ds(slot, 'launch')[-60:]
    return 'AUTO in game' in (ds(slot, 'wait', 'AUTO in game', '240') or '')
def walk(slot, points):
    out = []
    for x, y, face in points:
        w = subprocess.run(['python3', '-B', str(TOOLS / 'walkto.py'), str(slot), tag, x, y, '0.9'] + ([face] if face else []), capture_output=True, text=True, timeout=240)
        out.append(w.stdout.strip()[-100:])
    return out
def rides(slot): return re.findall(r'RIDE local kind=(\d) vehicle=(0x[0-9a-f]+)', log(slot))
def host_out():
    for _ in range(3):
        keys(0, 'tap:7C', 'wait:300', 'tap:F:300', 'wait:6000')
        r = rides(0)
        if r and r[-1][0] == '0': return True
    return False
def host_in(real):
    for _ in range(3):
        keys(0, 'tap:7C', 'wait:300', 'tap:F:300', 'wait:4000')
        r = rides(0)
        if r and r[-1][0] == '2' and r[-1][1] == real: return True
    return False
def resting(text):
    """Whether the porter of this log sits: one left alone sits down to rest, and then only gets up for a step."""
    said = re.findall(r'REST this porter (sits down|is up)', text)
    return bool(said) and said[-1] == 'sits down'
def stand_up(slot):
    # Sitting, a step gets them up; asleep (later), only C does (group_features_read.py porter_action).
    for key in ('key W 700', 'tap C', 'key W 700', 'tap C'):
        if not resting(log(slot)): return True
        ds(slot, 'pad', key, 'wait 1200'); until(lambda: not resting(log(slot)), 10, 1)
    return not resting(log(slot))
def left_ids(): return re.findall(r'PARKED left vehicle \d+ is (y\w+) on the server', log(0))
SERVER_LOG = lambda: (RUN / 'events.log').read_text(errors='replace') if (RUN / 'events.log').exists() else ''
try:
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep3-28h'], check=True, capture_output=True)
    RUN.mkdir(parents=True, exist_ok=True); shutil.copy(W / 'world/build/openstrand-server.exe', RUN / 'openstrand-server.exe')
    runtime.spawn(['./openstrand-server.exe', '--port', str(PORT), '--data', 'world.json', '--log', 'events.log', '--prefix', KEY, '--relay-port', str(RPORT), '--relay-key', KEY, '--name', 'Garage', '--policy', 'friends'],
                     cwd=RUN, stdin=subprocess.DEVNULL, stdout=open(RUN / 'server.out', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
    check('server_listening', bool(until(lambda: 'listening' in (RUN / 'server.out').read_text(), 15, .4)))
    for i, (who, shown) in enumerate(zip(ACCOUNTS, ('Host%20Sam', 'Visiting%20Sam'))):
        http('GET', f'/k/{who}/auth/ds?provider=steam&display_name={shown}&code=00'); tokens[i] = http('POST', '/coop/notice-token', {'player': who}).get('token')
    tag = base + 'b'; configure(0); configure(1)
    for s in (1, 0): check(f'in_world_s{s}', launch(s))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    check('parked_on', bool(until(lambda: all('PARKED on' in log(s) for s in (0, 1)), 60)))
    check('parked_code_matches', all('PARKED unavailable' not in log(s) for s in (0, 1)))
    time.sleep(12)
    # 1. The host gets into the garage truck, drives it out and gets out.
    for attempt in range(3):
        if attempt == 0: report['walk0'] = walk(0, WAYPOINTS)
        else: ds(0, 'cmd', 'puppet.ride', 'place', *DOOR); report['host_placed'] = attempt; time.sleep(5)   # the walk is not what is tested
        keys(0, 'tap:7C', 'wait:300', 'tap:F:250', 'wait:3000')
        if until(lambda: (lambda r: r and r[-1][0] == '2')(rides(0)), 12): break
    r = rides(0); check('host_in_truck', bool(r) and r[-1][0] == '2'); real = r[-1][1] if r else None
    if not report['host_in_truck']: raise SystemExit
    _, garage_at = entity(0, real)
    keys(0, 'tap:7C', 'wait:300', 'hold:W:6000', 'wait:4000')
    check('host_got_out', host_out())
    _, truck_at = entity(0, real); report['host_truck_at'] = truck_at
    got = until(lambda: left_ids(), 20)
    check('told_to_server', bool(got)); vid = got[-1] if got else None
    if not vid: raise SystemExit
    check('server_names_it', bool(until(lambda: f'vehicle {vid} left by' in SERVER_LOG(), 10)))
    copy = until(lambda: (lambda c: c if c and c['entity'] else None)(copy_of(1, vid)), 40, 3)
    report['copy'] = copy
    check('copy_in_visitor_game', bool(copy) and copy['vt'] == hex(TRUCK))
    check('copy_at_truck', bool(copy and copy['pos'] and truck_at) and math.dist(copy['pos'], truck_at) < 3)
    check('display_hidden', bool(until(lambda: 'their parked vehicle stands here for real' in log(1), 15)))
    check('host_world_has_no_copy', not any(v['id'] == vid for v in online(0)))

    # 2. The host gets in again: the copy goes from the visitor's world.
    check('host_in_again', host_in(real))
    check('back_told', bool(until(lambda: f'drives their vehicle {vid} again' in log(0), 10)))
    check('copy_released', bool(until(lambda: copy_of(1, vid) is None, 20, 3)) and f'removed the copy of {vid}' in log(1))
    # 3. Out again; the visitor gets in the new copy (virtual pad), drives it: his.
    check('host_out_again', host_out())
    got = until(lambda: (lambda ids: ids[-1] if ids and ids[-1] != vid else None)(left_ids()), 20); vid2 = got
    copy = until(lambda: (lambda c: c if c and c['entity'] else None)(copy_of(1, vid2)), 40, 3) if vid2 else None
    check('second_copy', bool(copy)); report['copy2'] = copy
    if not copy: raise SystemExit
    p = copy['pos']; ds(1, 'cmd', 'puppet.ride', 'on'); time.sleep(3)
    if not stand_up(1):   # the long teleport puts a porter down on their feet
        x, y, _ = door_spot(garage_at, truck_at, p, 1.0, 5.0); ds(1, 'cmd', 'puppet.ride', 'goto', f'{x:.1f}', f'{y:.1f}', f'{p[2] + .6:.1f}')
        until(lambda: not resting(log(1)), 20, 1)
    check('visitor_stands', not resting(log(1)))   # a porter at rest takes the key for getting up, not for the truck
    for ahead, left in DOORS:
        x, y, heading = door_spot(garage_at, truck_at, p, ahead, left)
        ds(1, 'cmd', 'puppet.ride', 'place', f'{x:.2f}', f'{y:.2f}', f'{p[2] + .6:.2f}', f'{heading:.1f}'); time.sleep(4)
        ds(1, 'pad', 'key F 300', 'wait 500'); time.sleep(4)
        r1 = rides(1); report.setdefault('visitor_tries', []).append([ahead, left, r1[-1] if r1 else None])
        if r1 and r1[-1][0] == '2' and r1[-1][1] == copy['entity']: break
    r1 = rides(1); check('visitor_in_copy', bool(r1) and r1[-1][0] == '2' and r1[-1][1] == copy['entity'])
    check('take_told', bool(until(lambda: f'took the vehicle {vid2}' in log(1), 10)))
    check('server_names_taker', bool(until(lambda: re.search(rf'vehicle {vid2} taken by (?!Host Sam)\S', SERVER_LOG()), 10)))   # this server has no player keys: it knows a store copy's player by the account's name
    time.sleep(8)   # getting seated: a key pressed at once is partly lost
    for _ in range(3):
        ds(1, 'pad', 'key W 3000', 'wait 2000'); time.sleep(6)
        after = copy_of(1, vid2); report['copy2_after'] = after
        moved = math.dist(after['pos'], copy['pos']) if after and after['pos'] else 0.0
        report.setdefault('copy2_moved', []).append(round(moved, 2))
        if moved > 3: break
    check('copy_driven', moved > 3)
    check('copy_marked_driven', bool(after) and int(after['flags'], 16) & 0x80000000 != 0)
    check('host_back_lost', host_in(real) and bool(until(lambda: f'back of {vid2}: someone was first' in log(0), 15)))

    report['lines_s0'] = [l for l in log(0).splitlines() if l.startswith('PARKED')][-12:]
    report['lines_s1'] = [l for l in log(1).splitlines() if l.startswith(('PARKED', 'VEHICLES player'))][-12:]
    check('alive', ds(0, 'alive') == 'True' and ds(1, 'alive') == 'True')
except SystemExit: ok = False
except Exception as error:
    import traceback; ok = False; report['error'] = traceback.format_exc()[-600:]
finally:
    runtime.cleanup(mods, originals, check)
    report['pass'] = ok; report['seconds'] = round(time.time() - t0)
    print(json.dumps(report, indent=1, ensure_ascii=False)); sys.exit(0 if ok else 1)
