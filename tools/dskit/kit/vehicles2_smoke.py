#!/usr/bin/env python3
"""A seated rider, kept out of and pushed out of another player's vehicle (rider_pose, vehicle_push).

Two group-play copies on openstrand-server, ep3-28h, others_vehicles, rider_pose and vehicle_push on both. The host drives
the garage truck out and sits in it; in the visitor's game (s1), judged from memory read beside the mod's lines:
 1 keep-out: placed inside the shown truck, he is out of its 7.6 x 3 m box within a tick (entity +0xc8);
 2 seated: J within 4.5 m; mover held (+0xb0 -> +0x720 = 2), Is_Vehicle bit 4 set, Vehicle_Type 1.0, at the cab seat
   (0.43 right, 0.82 ahead, 1.94 up) within 0.2 m; a picture for the record only;
   His pack is hidden in the cab (`pack_flags` bits 0 and 1) and shown again after the release; a picture of each game;
 3 carried: the host drives 30 m, the rider stays within 0.3 m of the seat;
 4 height: placed 6 m above the seat, back on it within about a second;
 5 release: J again (with VEHICLES2_CAMERA_GUARD=1, the normal save asked while riding ends the ride first);
   Is_Vehicle clear, mover free, set down on the ground beside the truck, not falling;
 6 push: the visitor drives his own garage truck (no bike is established for him in ep3-28h) into the host's parked
   truck; never inside its box for more than a tick, his truck pushed out and upright. Optional: VEHICLES2_PUSH=try
   (default: run and reported, not counted), required (counted), skip.
Authored game-free; live run pending. Usage: vehicles2_smoke.py TAG [--dry|--plan].
Environment: VEHICLES2_TICK_S (0.25) longest time inside a box, VEHICLES2_HEIGHT_S (1.5) back on the seat,
VEHICLES2_DRIVE_M (30) the host's drive, VEHICLES2_ATTACH_S (60) for the follower and its RIDEPROMPT line,
VEHICLES2_OFFER_S (20) for the game's own ride icon at each door.
VEHICLES2_NATIVE_PROMPT=1 boards with the game's Use Vehicle input (F) instead of the passenger key J. The visitor's
copy then runs vehicle_drive_apply (with vehicle_drive, others_vehicles and parked_vehicles), so vehicle_drive promotes
the host's driven truck to the local actor-backed follower ydrive-201. Before F, the smoke observes the exact DriveSlot
(VEHICLE-DRIVE attached/following for ydrive-201), the follower's own local GameActor id and entity, its proximity and
the game's native offer (the RIDEPROMPT icon match); it tries the current spot and the follower's doors, presses F
through pad.script, and keeps the seat, capsule and release checks. A missing offer, press or board is reported with its
exact RIDEPROMPT and VEHICLE-DRIVE reason, and the default J path is unchanged when the switch is off.
VEHICLES2_CAMERA_GUARD=1 adds the scoped passenger camera/save guard acceptance on the visitor only (the host keeps the
mod's defaults): the visitor's config gets ride_camera and save_guard, and the smoke reads the mod's own status through
the kit's read-only status reader: ride_camera.on/active, the truck's parameter 0x2B, the published vehicle entity equal
to the vehicle it just verified and boarded, feeds and write_failures, and after release active false, vehicle 0,
parameter 0 with no further feed. The save guard is judged only through an established normal save path; the kit's is
`puppet.story save 1` (the game's DSCreateSaveGame automatic save through the DS save manager, used by the ledger and
debug-menu lab verbs): while riding it must log `PASSENGER off: the game is saving` before the STORY watch shows the
save job finished, and save_guard.ride_ends must rise. If that path reports unavailable, the exact readiness/counters
are recorded and a missing UI recipe is named instead of guessing. It works on the native F staging (with
VEHICLES2_NATIVE_PROMPT=1) and on the unchanged J fallback, and is off by default.
VEHICLES2_SAVE_FLOW=1 (needs VEHICLES2_CAMERA_GUARD=1) adds the game's own pause-menu Save, through the story driver's
established map > System > Save recipe (`storyplay.save`), while the visitor rides: he must be set down before
the save completes (opening the map ends the ride: a game event; else the guard does and `save_guard.ride_ends` rises)
and the camera must reset. When the game opens no map for the
seated visitor (`pause_menu_seated`), he gets out first, the map must then open on foot, and the save is made there. It then loads the exact checkpoint the
pause save wrote through the mod's `auto_load` at the next launch and requires the porter back within 1 m across the
ground (2 m up) of the set-down place the save captured, not at the cab seat. A natural autosave is not staged: ep3-28h
has no established game event that autosaves the seated copy's own game.
VEHICLES2_KIND=bike runs the F3 bike staging: the host spawns and mounts a debug-menu bike (the F1 bike run's recipe)
instead of driving the garage truck out; the seat is passenger.h's motorbike seat, Vehicle_Type is 0.0 and the Use
Vehicle target kind is 1. It needs the native F staging for the boarding check and leaves the push out.
VEHICLES2_GARAGE=1 (truck) stays inside the garage: the host only rolls a little, and the visitor gets out under its roof, where
the game may lift a porter onto it after the placement.
"""
import json, math, os, re, shutil, subprocess, sys, time
from pathlib import Path
from story_save_read import save_job_observed, story_activity, story_newest
from feature_smoke import entry, Runtime
import storyplay
from titleboot_smoke import pinned_save_spec

SAVE_GUARD_PATH = 'puppet.story save 1'   # the kit's established normal save: the game's own automatic save (story::nativeSave)

def guard_plan(env=os.environ):
    """The game-free plan of VEHICLES2_CAMERA_GUARD, VEHICLES2_SAVE_FLOW and VEHICLES2_KIND (never reads a slot, the
    checkout or the game)."""
    on = env.get('VEHICLES2_CAMERA_GUARD') == '1'
    native = env.get('VEHICLES2_NATIVE_PROMPT') == '1'
    flow = env.get('VEHICLES2_SAVE_FLOW') == '1'
    kind = env.get('VEHICLES2_KIND', 'truck').strip() or 'truck'
    return dict(camera_guard=dict(on=on, native_prompt=native, apply_slots=[1] if on else [],
                                  config=dict(ride_camera=True, save_guard=True) if on else {},
                                  save_path=SAVE_GUARD_PATH, save_established=True),
                save_flow=dict(on=flow, need=('VEHICLES2_CAMERA_GUARD=1', 'the visitor\'s save_guard'),
                               pause_menu='storyplay.save (the established map > System > Save recipe)',
                               reload='the pause save\'s own checkpoint through the mod auto_load at the next launch'),
                kind=dict(name=kind, ride=1 if kind == 'bike' else 2,
                          host='a debug-menu bike spawned and mounted' if kind == 'bike' else 'the garage truck driven out'),
                apply=dict(vehicle_drive_apply=[1] if native else []))
entry('vehicles2', __doc__, __file__, guard_plan)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import vehicles2_read as geo
N = __import__('kitenv').N + ''; DS = __import__('kitenv').DS + ''; TOOLS = Path(__import__('kitenv').TOOLS); W = Path(__import__('kitenv').W)
LAB = __import__('kitenv').LAB; EV = Path(N + '-live'); PY = [*__import__('kitenv').WINPY]
base = sys.argv[1]; report = {'tag': base}; ok = True; t0 = time.time()
PORT = 47981; RPORT = 47982; KEY = 'v2' + re.sub(r'\W', '', base)
RUN = __import__('kitenv').run_dir(f'v2-{base}')
tag = base + 'a'
TICK = float(os.environ.get('VEHICLES2_TICK_S', '0.25'))   # one run inside for 0.197 s, one mod tick at the copies' rate
HEIGHT_S = float(os.environ.get('VEHICLES2_HEIGHT_S', '1.5'))
DRIVE_M = float(os.environ.get('VEHICLES2_DRIVE_M') or ('1' if os.environ.get('VEHICLES2_GARAGE') == '1' else '30'))
HOLD_MS = 600 if os.environ.get('VEHICLES2_GARAGE') == '1' else 3000   # one press of the drive
PUSH = os.environ.get('VEHICLES2_PUSH', 'try')
KIND = (os.environ.get('VEHICLES2_KIND') or 'truck').strip()
NATIVE_PROMPT = os.environ.get('VEHICLES2_NATIVE_PROMPT') == '1'
CAMERA_GUARD = os.environ.get('VEHICLES2_CAMERA_GUARD') == '1'
SAVE_FLOW = os.environ.get('VEHICLES2_SAVE_FLOW') == '1'
BOARD_KEY = 'F' if NATIVE_PROMPT else 'J'
ATTACH_S = float(os.environ.get('VEHICLES2_ATTACH_S', '60'))
OFFER_S = float(os.environ.get('VEHICLES2_OFFER_S', '20'))
REACH = 4.5                 # mod::passenger::Reach, the Use Vehicle prompt's ground reach
NO_ACTOR = 0x1fffff         # mod::rideprompt::NoActor, the pooled display body's sentinel
TRUCK = 0x3e26790
if PUSH not in ('try', 'required', 'skip'): raise SystemExit('VEHICLES2_PUSH must be try, required or skip')
if KIND not in ('truck', 'bike'): raise SystemExit('VEHICLES2_KIND must be truck or bike')
GARAGE = os.environ.get('VEHICLES2_GARAGE') == '1'
BIKE = KIND == 'bike'
RIDE_KIND = 1 if BIKE else 2                       # core.h VehicleKind: 2 truck, 1 bike
VEHICLE_TYPE = 0.0 if BIKE else 1.0                # the porter's Vehicle_Type: 0 bike, 1 truck
SEAT = geo.BIKE_SEAT if BIKE else geo.CAB_SEAT      # passenger.h seat(kind, seated)
BOX = geo.BIKE_BOX if BIKE else geo.TRUCK_BOX
# vehdrive's door spots: metres right and forward of the vehicle's origin.
DOORS = (('left', -1.1, 0.0), ('right', 1.1, 0.0)) if BIKE else (('left', -2.4, 0.8), ('right', 2.4, 0.8))
SPAWN_AT = [float(v) for v in (os.environ.get('VEHICLES2_SPAWN_AT') or '1145,295,165').split(',')]
VISITOR_AT = [float(v) for v in (os.environ.get('VEHICLES2_VISITOR_AT') or '1151,295,165').split(',')]
if len(SPAWN_AT) != 3 or len(VISITOR_AT) != 3: raise SystemExit('VEHICLES2_SPAWN_AT/VEHICLES2_VISITOR_AT are X,Y,Z')
if SAVE_FLOW and not CAMERA_GUARD: raise SystemExit('VEHICLES2_SAVE_FLOW needs VEHICLES2_CAMERA_GUARD=1 (the visitor\'s save_guard)')
if BIKE and CAMERA_GUARD: raise SystemExit('VEHICLES2_CAMERA_GUARD is the truck camera acceptance; a bike has no parameter 0x2B')
WAYPOINTS = [('1061.5', '423.5', None), ('1061.5', '417.5', None), ('1055.2', '418.5', None), ('1055.2', '418.5', '35')]
def check(name, value):
    global ok
    report[name] = value if isinstance(value, (bool, int, float, str, list, dict)) else bool(value); ok = ok and bool(value)
def note(name, value):   # step 6 under VEHICLES2_PUSH=try: reported, not counted
    report[name] = value if isinstance(value, (bool, int, float, str, list, dict)) else bool(value)
import smokelib
ds = smokelib.ds_runner(lambda: tag, runtime=lambda: runtime)
until = smokelib.until_every(2)
win = smokelib.win
run = lambda slot: runtime.run(slot)
log = smokelib.Logs(run)
def place(slot):
    """The porter's own place from the mod's presence file: (x, z, y) in puppet.ride goto's order, or None."""
    try:
        r = run(slot); f = LAB / f's{slot}/redirect-data/mod' / f"presence-{r['pid']}-{r['created']:016x}.jsonl"
        with open(f, 'rb') as h:
            h.seek(0, 2); h.seek(max(0, h.tell() - 8192)); lines = h.read().decode(errors='replace').strip().splitlines()
        for line in reversed(lines):
            try: l = json.loads(line).get('local', {})
            except ValueError: continue
            if l.get('available'): return (l['x'], l['z'], l['y'])
    except Exception: return None
def http(method, path, body=None, token=''):
    code = ("import json,sys,urllib.request as u\nb=sys.argv[3].encode() if sys.argv[3] else None\nr=u.Request(sys.argv[2],data=b,method=sys.argv[1])\n"
            "sys.argv[4] and r.add_header('Authorization','Bearer '+sys.argv[4])\nprint(u.urlopen(r,timeout=5).read().decode())")
    r = subprocess.run(PY + ['-c', code, method, f'http://127.0.0.1:{PORT}/{KEY}{path}', json.dumps(body) if body is not None else '', token or ''], capture_output=True, text=True, timeout=20)
    return json.loads(r.stdout) if r.stdout.strip() else {}
def keys(slot, *steps): return ds(slot, 'keys', *steps)
def pad(slot, *script):
    """A pad script through the mod and its `PAD script finished` receipt (vehfollow's rule)."""
    mark = len(log(slot))
    ds(slot, 'pad', *script)
    ms = sum(int(w) for line in script for w in re.findall(r'^(?:key \S+|wait|tap \S+) (\d+)$', line))
    done = until(lambda: re.search(r'^PAD script (finished|FAILED)', log(slot)[mark:], re.M), ms / 1000 + 15, 0.5)
    return bool(done) and done.group(1) == 'finished'
def goto_at(slot, pos, settle=2):
    """`puppet.ride goto` one copy; the mod answers `RIDE goto done`, or refuses while the game is still in its arrival event."""
    done = False; end = time.time() + 60
    while not done and time.time() < end:
        mark = len(log(slot))
        ds(slot, 'cmd', 'puppet.ride', 'goto', *(f'{v:g}' for v in pos))
        until(lambda: re.search(r'RIDE goto (done|refused)', log(slot)[mark:]), max(1, end - time.time()))
        done = 'RIDE goto done' in log(slot)[mark:]
        if not done: time.sleep(3)
    time.sleep(settle)
    return done
def place_at(slot, pos, heading, settle=2):
    """`puppet.ride place` one copy at POS facing HEADING (the vehfollow door staging)."""
    mark = len(log(slot))
    ds(slot, 'cmd', 'puppet.ride', 'place', *(f'{v:.2f}' for v in pos), f'{heading:.1f}')
    done = until(lambda: re.search(r'^RIDE place (done|refused|unavailable)', log(slot)[mark:], re.M), 15)
    time.sleep(settle)
    return bool(done) and 'RIDE place done' in log(slot)[mark:]
def walk(slot, points):
    out = []
    for x, y, face in points:
        w = subprocess.run(['python3', '-B', str(TOOLS / 'walkto.py'), str(slot), tag, x, y, '0.9'] + ([face] if face else []), capture_output=True, text=True, timeout=240)
        out.append(w.stdout.strip()[-100:])
    return out
def rides(slot): return re.findall(r'RIDE local kind=(\d) vehicle=(0x[0-9a-f]+)', log(slot))
def read(slot, *entities):
    try:
        return runtime.reader(slot, 'vehicles2_read.py', 'rider', *entities)
    except RuntimeError as error:
        if 'UtilAcceptVsock:281: accept4 failed 110' not in str(error):
            raise
        # WSL failed to connect to Windows before the read began. Retry this read once.
        return runtime.reader(slot, 'vehicles2_read.py', 'rider', *entities)
def truck_of(slot, entity):
    """The entity's pose, or None when it cannot be read."""
    p = read(slot, entity)['entities'].get(entity)
    return p if p and 'pos' in p else None
def joints(slot, entity):
    """The hips' and knees' model-space heights of a body (charjoints.py): standing the hips are near 1 m."""
    found = runtime.reader(slot, 'charjoints.py', entity, 'B_001_Hips', 'B_101_Leg')['found']
    return {j['name']: j['at'] for j in found}
def sits(slot, entity):
    """The riding pose: the knees ahead of the hips and no higher (standing: under them; resting on the ground: above)."""
    j = joints(slot, entity); hips = j['JNT_C_B_001_Hips']; knees = [j['JNT_R_B_101_Leg'], j['JNT_L_B_101_Leg']]
    return dict(hips=hips, knees=knees, ok=all(k[1] - hips[1] > 0.3 and -0.3 < k[2] - hips[2] < 0.05 for k in knees))
def stands(j):
    """Both knees well under the hips (sitting, kneeling or crouched at least one is not); rough ground lowers them together."""
    return all(j['JNT_C_B_001_Hips'][2] - j[k][2] > 0.35 for k in ('JNT_R_B_101_Leg', 'JNT_L_B_101_Leg'))
def still(slot, entity, secs=15):
    """The entity's pose once two reads 1 s apart agree within 5 cm (the shown truck lags while it is driven)."""
    last = [None]
    def same():
        p = truck_of(slot, entity); prev = last[0]; last[0] = p
        return p if p and prev and math.dist(p['pos'], prev['pos']) < 0.05 else None
    return until(same, secs, 1) or last[0]
def at(p): return [f'{v:.2f}' for v in p]
def rideprompt(text):
    """The newest bounded RIDEPROMPT line, parsed (game-free): the local actor-backed follower copy, its published
    target or the mod's exact refusal, and the game's own icon/start counters. None until the mod has a candidate."""
    lines = re.findall(r'^RIDEPROMPT [^\n]*', text, re.M)
    if not lines: return None
    line = lines[-1]
    copy = re.search(r'follower ydrive-(\d+) actor (0x[0-9a-f]+) id (0x[0-9a-f]+) \((\w+)\) entity (0x[0-9a-f]+);', line)
    target = re.search(r'follower target (0x[0-9a-f]+) entity (0x[0-9a-f]+) kind (\d+) distance ([\d.]+);', line)
    refused = re.search(r'follower target refused: ([^;]+);', line)
    icons = re.search(r'icons (\d+)/(\d+) ride (\d+) offer (0x[0-9a-f]+) last slot (-?\d+) icon (-?\d+) actor (0x[0-9a-f]+) \(([^)]*)\)', line)
    starts = re.search(r'starts (\d+)/(\d+)/(\d+) actor (0x[0-9a-f]+) \(([^)]*)\)', line)
    takes = re.search(r'takes (\d+)/(\d+)', line)
    return dict(line=line,
                copy=dict(player=int(copy.group(1)), actor=copy.group(2), id=copy.group(3), backing=copy.group(4), entity=copy.group(5)) if copy else None,
                target=dict(actor=target.group(1), entity=target.group(2), kind=int(target.group(3)), distance=float(target.group(4))) if target else None,
                refused=refused.group(1) if refused else None,
                icons=dict(icons=int(icons.group(1)), matches=int(icons.group(2)), ride=int(icons.group(3)), offer=icons.group(4),
                           slot=int(icons.group(5)), icon=int(icons.group(6)), actor=icons.group(7), mismatch=icons.group(8)) if icons else None,
                starts=dict(starts=int(starts.group(1)), accepted=int(starts.group(2)), pressed=int(starts.group(3)),
                            actor=starts.group(4), mismatch=starts.group(5)) if starts else None,
                takes=dict(takes=int(takes.group(1)), hits=int(takes.group(2))) if takes else None)
def native_target(state):
    """The RIDEPROMPT line published the follower's own local actor id for its own entity (the exact local copy)."""
    return bool(state and state.get('copy') and state.get('target')
                and state['copy']['backing'] == 'native'
                and state['target']['actor'] == state['copy']['id']
                and state['target']['entity'] == state['copy']['entity'])
def native_offer(state, actor):
    """The game's own ride icon (slot 3/6, icon 5) matched that actor now: the native Use Vehicle offer, not J."""
    i = state and state.get('icons')
    if not native_target(state) or not i: return None
    if i['matches'] < 1 or i['ride'] < 1 or i['slot'] not in (3, 6) or i['icon'] != 5: return None
    if i['mismatch'] != 'match' or i['actor'] != actor or i['offer'] != actor: return None
    return i
def heading_to(a, b): return math.degrees(math.atan2(b[1] - a[1], b[0] - a[0])) % 360
class Watch:
    """vehicles2_read.py watch in the background: the porter and entities sampled every few ms (one game tick is
    16 to 33 ms) while the smoke acts; result() is the JSON."""
    def __init__(self, slot, seconds, *entities):
        self.seconds = seconds
        self.process = subprocess.Popen(PY + [win(TOOLS / 'vehicles2_read.py'), str(run(slot)['pid']), 'watch', str(seconds), *entities],
                                         stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        self.ready = self.process.stdout.readline().strip() == 'ready'
    def result(self):
        out, err = self.process.communicate(timeout=self.seconds + 90)
        if self.process.returncode: raise RuntimeError('vehicles2_read watch failed: ' + err[-400:])
        return json.loads(out)
def rows(data):   # (t, porter position, mover state, Is_Vehicle byte, entity poses) with the porter read
    return [s for s in data['samples'] if s[1] is not None]
runtime = Runtime('vehicles2', base, N, DS, TOOLS, W, LAB, RUN)
def status(slot):
    """The mod's own status through the kit's read-only status reader (mod_status; the smoke writes no game memory)."""
    r = run(slot)
    return runtime.reader(slot, 'group_play_read.py', 'status', f"{r['created']:x}")['status']
def save_job_finished(start, before):
    """Where the save asked at `start` finished, told only from the mod's own STORY lines: a changed newest save, else
    (when no save folder was readable) a request/pending that cleared after it was seen. None until it can be told."""
    text = log(1)[start:]; pending = False
    for m in re.finditer(r'^STORY (?:test: asked; after|watch): [^\n]*', text, re.M):
        line = m.group(0)
        activity = story_activity(line)
        if not activity or not activity['readable'] or not activity['in_game']:
            continue
        if activity['requests'] or activity['pending']:
            pending = True
            continue
        newest = story_newest(line)
        if newest and newest != before:
            return dict(index=start + m.start(), why='newest save changed: ' + newest[0])
        if before is None and pending:
            return dict(index=start + m.start(), why='the save request cleared (no save folder was readable)')
    return None
import epiccopy   # DS_EPIC_SLOT, DS_XBOX_SLOT: a store copy's data folder in that copy's place
mods = [epiccopy.folder(s) / 'redirect-data/mod/mod.json' for s in (0, 1)]; originals = [m.read_text() for m in mods]
tokens = [None, None]; session = 0; auto_load = None   # a relaunch's named checkpoint (VEHICLES2_SAVE_FLOW)
ACCOUNTS = ('hostsam', 'visitsam')
def configure(i):
    global session
    c = runtime.config(originals[i]); session = session or c['session']
    c.update(server='127.0.0.1', session=session, game_thread=True, puppet_probe=True, partner_tag=True, others=32, relay=f'127.0.0.1:{RPORT}', relay_key=KEY, relay_mode='broadcast', player_id=201 + i,
             nickname=('Host Sam', 'Visiting Sam')[i], online_server=f'http://127.0.0.1:{PORT}/{KEY}/k/{ACCOUNTS[i]}/auth/ds', virtual_pad=True, strand_token=tokens[i], strand_notices=True,
             others_vehicles=True, rider_pose=True, vehicle_push=True, others_gear=True, debug_menu=(BIKE and i == 0))
    # The scoped camera/save guard acceptance is visitor only: never inherit either key from a slot's base config.
    c.pop('ride_camera', None); c.pop('save_guard', None)
    if NATIVE_PROMPT and i == 1:
        # The visitor's game promotes the host's driven truck to the local actor-backed follower ydrive-201; the
        # config's own guard requires all three (mod/config.cpp: vehicle_drive_apply requires vehicle_drive,
        # others_vehicles and parked_vehicles), and the follower's local GameActor is the prompt target's only source.
        c.update(vehicle_drive=True, vehicle_drive_apply=True, parked_vehicles=True)
    if CAMERA_GUARD and i == 1:
        # Scoped acceptance: the visitor only (the host keeps the mod's defaults, so its status is the comparison).
        c.update(ride_camera=True, save_guard=True)
    if auto_load and i == 1:
        c['auto_load'] = auto_load   # the pause save's own checkpoint, loaded at the title (titleflow.h)
    t = mods[i].with_suffix('.tmp'); t.write_text(json.dumps(c)); t.replace(mods[i])
def launch(slot):
    report[f'launch{slot}-{tag}'] = ds(slot, 'launch')[-60:]
    return 'AUTO in game' in (ds(slot, 'wait', 'AUTO in game', '240') or '')
def host_out():
    for _ in range(3):
        keys(0, 'tap:7C', 'wait:300', 'tap:F:300', 'wait:6000')
        r = rides(0)
        if r and r[-1][0] == '0': return True
    return False
try:
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep3-28h'], check=True, capture_output=True)
    RUN.mkdir(parents=True, exist_ok=True); shutil.copy(W / 'world/build/openstrand-server.exe', RUN / 'openstrand-server.exe')
    runtime.spawn(['./openstrand-server.exe', '--port', str(PORT), '--data', 'world.json', '--log', 'events.log', '--prefix', KEY, '--relay-port', str(RPORT), '--relay-key', KEY, '--name', 'Garage', '--policy', 'friends'],
                  cwd=RUN, stdin=subprocess.DEVNULL, stdout=open(RUN / 'server.out', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
    check('server_listening', bool(until(lambda: 'listening' in (RUN / 'server.out').read_text(), 15, .4)))
    for i, (who, shown_name) in enumerate(zip(ACCOUNTS, ('Host%20Sam', 'Visiting%20Sam'))):
        http('GET', f'/k/{who}/auth/ds?provider=steam&display_name={shown_name}&code=00'); tokens[i] = http('POST', '/coop/notice-token', {'player': who}).get('token')
    tag = base + 'b'; configure(0); configure(1)
    for s in (1, 0): check(f'in_world_s{s}', launch(s))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    check('vehicles_on', bool(until(lambda: all('VEHICLES on' in log(s) for s in (0, 1)), 60)))
    check('passenger_ready_s1', bool(until(lambda: 'PASSENGER ready' in log(1), 30)))
    check('rider_pose_setters_match_s1', 'PASSENGER rider pose unavailable' not in log(1))
    time.sleep(12)

    # 0. The host gets a vehicle and drives it out. Truck: the garage truck (vehicles_smoke; a teleport indoors lands on
    # the roof). Bike: the debug-menu bike the F1 bike run spawned and mounted (ep3-28h has no bike established at the
    # garage for the visitor, and the host's own bike is not at a known place).
    door = None; native_actor = None
    if BIKE:
        from vehdrive_smoke import asked_spot, door_spots, find_vehicle, observed, queued, riding as vehicle_riding
        check('host_goto_bike', goto_at(0, SPAWN_AT))
        check('visitor_goto_bike', goto_at(1, VISITOR_AT))
        mark = len(log(0))
        ds(0, 'cmd', 'puppet.menu', 'run', 'vehicles.bike', '8', '0', '1')
        until(lambda: observed(log(0)[mark:]), 35, 1)
        text = log(0)[mark:]
        target, requested, seen = asked_spot(text, 'bike'), queued(text), observed(text)
        time.sleep(2)
        probe = runtime.reader(0, 'bossprobe_read.py', 'actors', '1')
        found = find_vehicle(probe, 'bike', (seen or {}).get('actor'), target)
        check('host_vehicle_spawned', bool(found) and bool(found.get('entity')) and found.get('lod') == 2)
        report['spawn'] = dict(asked=target, id=requested, observed=seen, found=found,
                               lines=[line for line in text.splitlines()
                                      if line.startswith(('DEBUGMENU', 'DEBUGACTION', 'VEHICLEBODY'))][-20:])
        if not (found and found.get('entity')): raise SystemExit
        real = found['entity']
        vehicle = truck_of(0, real)
        check('host_vehicle_pose', bool(vehicle))
        if not vehicle: raise SystemExit
        mounted = None
        for name, at_door, seat_heading in door_spots(vehicle, 'bike'):   # the spot and heading, already in the world
            place_at(0, at_door, seat_heading)
            mark = len(log(0))
            pad(0, 'key F 300', 'wait 500')
            mounted = until(lambda: vehicle_riding(log(0)[mark:], RIDE_KIND), 12, 0.5)
            report.setdefault('mount_tries', []).append(dict(door=name, riding=mounted))
            if mounted: break
        check('host_in_truck', bool(mounted))   # the historical name: the host rides the kind under test
        if not mounted: raise SystemExit
    else:
        for attempt in range(3):
            report.setdefault('walk0', []).extend(walk(0, WAYPOINTS)); door = place(0) or door   # where he stands to get in
            keys(0, 'tap:7C', 'wait:300', 'tap:F:250', 'wait:3000')
            if until(lambda: (lambda r: r and r[-1][0] == '2')(rides(0)), 12): break
        r = rides(0); check('host_in_truck', bool(r) and r[-1][0] == '2'); real = r[-1][1] if r else None
        report['door'] = door
        if not report['host_in_truck']: raise SystemExit
    # A bike runs 60 m in 6 s and ended against the rocks (f3-bike2): a short roll is enough for it to be shown moving.
    keys(0, 'tap:7C', 'wait:300', 'hold:W:1200' if BIKE else 'hold:W:300' if GARAGE else 'hold:W:6000', 'wait:4000')
    made = until(lambda: re.search(rf'RIDE partner vehicle made kind={RIDE_KIND} entity=(0x[0-9a-f]+)', log(1)), 30)
    check('visitor_shows_truck', bool(made)); shown = made.group(1) if made else None
    if not shown: raise SystemExit
    truck = still(1, shown); real_pose = still(0, real)
    report['shown_at'] = truck and truck['pos']; report['real_at'] = real_pose and real_pose['pos']
    check('shown_truck_class', bool(truck) and geo.kind_of(truck) == KIND)
    report['shown_vs_real_m'] = round(math.dist(truck['pos'], real_pose['pos']), 2) if truck and real_pose else None
    if not truck: raise SystemExit

    # 1. Keep-out: placed inside the host's shown vehicle, he is put outside its box within a tick.
    def newest_shown():   # a moment without the host's samples takes his truck away and makes it again: the one shown now
        global shown, truck
        made = re.findall(r'RIDE partner vehicle made kind=\d entity=(0x[0-9a-f]+)', log(1))
        if made and made[-1] != shown: report['shown_made_again'] = shown = made[-1]; truck = truck_of(1, shown) or truck
    ds(1, 'cmd', 'puppet.ride', 'on'); time.sleep(3)
    ds(1, 'cmd', 'puppet.ride', 'goto', *at(geo.point(truck, 4.5, 0, 1))); time.sleep(5)
    newest_shown()
    if "kept out of another player's vehicle" in log(1): time.sleep(11)   # the line is said once every 10 s
    marks = (log(1).count('RIDE place done'), log(1).count("PASSENGER kept out of another player's vehicle"))
    inside = geo.point(truck, 0.3, 1.0, 1.0)
    w = Watch(1, 6, shown); check('watch_ready_keepout', w.ready); time.sleep(0.5)
    ds(1, 'cmd', 'puppet.ride', 'place', *at(inside), f'{geo.heading(truck):.1f}')
    data = rows(w.result())
    poses = [(s[0], s[1], geo.as_pose(s[4][0]) if s[4] and s[4][0] else truck) for s in data]
    flags = [geo.in_box(v, p, BOX) for _, p, v in poses]
    longest, runs, ended = geo.longest_run([t for t, _, _ in poses], flags)
    report['keepout'] = dict(samples=len(poses), inside_runs=runs, inside_longest_s=round(longest, 4), every_run_ended=ended,
                             placed_seen=any(math.dist(p, inside) < 0.5 for _, p, _ in poses),
                             end_local=[round(v, 2) for v in geo.local(poses[-1][2], poses[-1][1])] if poses else None)
    check('keepout_place_done', log(1).count('RIDE place done') > marks[0])
    check('keepout_logged', bool(until(lambda: log(1).count("PASSENGER kept out of another player's vehicle") > marks[1], 5, .5)))
    check('keepout_inside_at_most_a_tick', bool(poses) and ended and longest <= TICK)
    check('keepout_ends_outside', bool(poses) and not flags[-1])

    # 2. Seated: board within 4.5 m on the cab seat's side.
    # Left idle for about a minute the game sits him down, and he would crouch again after the ride: up first.
    crouched = lambda: (re.findall(r'^VITALS known=1 .*crouch=(\d)', log(1), re.M) or ['0'])[-1] == '1'
    if crouched():
        for _ in range(3):   # the key toggles: each press gets time to show in the log before the next
            keys(1, 'tap:7C', 'wait:300', 'tap:C:150', 'wait:500')
            report['stood_up_first'] = bool(until(lambda: not crouched(), 12, 1))
            if report['stood_up_first']: break
    ds(1, 'cmd', 'puppet.ride', 'goto', *at(geo.point(truck, 2.8, 0, 1))); time.sleep(4)
    if NATIVE_PROMPT:
        # The local actor-backed follower vehicle_drive_apply promotes for the host (F3), not the pooled display body:
        # wait for its DriveSlot to attach and follow, and for its exact local GameActor id and entity in the bounded
        # RIDEPROMPT line. Then stand at its own door, see the game's own ride icon for that actor, and press F.
        attach = until(lambda: (re.findall(r'^VEHICLE-DRIVE attached a follower to (ydrive-\d+)\s*$', log(1), re.M) or [None])[-1], 15, 1)
        if not attach:
            # Step 0's drive out of the garage was too short for a follower: one more W burst gives vehicle_drive the
            # frames it attaches on (the F1 path drives longer); then the display's refreshed place is used below.
            keys(0, 'tap:7C', 'wait:300', 'hold:W:4000', 'wait:4000')
            truck = still(1, shown) or truck
            ds(1, 'cmd', 'puppet.ride', 'goto', *at(geo.point(truck, 2.8, 0, 1))); time.sleep(4)
            attach = until(lambda: (re.findall(r'^VEHICLE-DRIVE attached a follower to (ydrive-\d+)\s*$', log(1), re.M) or [None])[-1], ATTACH_S, 1)
        check('native_follower_attached', bool(attach))
        stage = until(lambda: (lambda rows: rows[-1] if rows and re.search(r'\bfollowing\b.*\bapply=1 parked=1 drive=1 copy=entity_live\b', rows[-1]) else None)(
            re.findall(r'^VEHICLE-DRIVE stage ydrive-\d+: [^\n]*', log(1), re.M)), ATTACH_S, 1)
        check('native_drive_slot_active', bool(stage))
        missing_stage = (re.findall(r'^VEHICLE-DRIVE stage ydrive-\d+: [^\n]*', log(1), re.M) or [None])[-1]
        report['native_drive'] = dict(id=attach, stage=stage or missing_stage,
                                      lines=re.findall(r'^VEHICLE-DRIVE [^\n]*', log(1), re.M)[-8:])
        fresh = until(lambda: (lambda s: s if native_target(s) else None)(rideprompt(log(1))), ATTACH_S, 1)
        state = fresh or rideprompt(log(1))
        report['native_rideprompt'] = state and state['line']
        check('native_follower_copy', bool(state and state.get('copy')))
        if state and state.get('copy'):
            cp = state['copy']; native_actor = cp['id']
            check('native_follower_ydrive_host', cp['player'] == 201 and bool(attach) and attach == f"ydrive-{cp['player']}")
            check('native_follower_local_actor', 0 < int(cp['id'], 16) < NO_ACTOR)
            check('native_follower_native_backing', cp['backing'] == 'native')
            check('native_follower_entity', bool(int(cp['entity'], 16)))
            shown = cp['entity']   # the exact real vehicle behind the prompt; the seat checks below read it
            pose = until(lambda: truck_of(1, shown), 15, 1)
            check('native_follower_pose', bool(pose))
            check('native_follower_class', bool(pose) and geo.kind_of(pose) == KIND)
            pose = pose or truck
            report['native_follower'] = dict(actor=cp['id'], actor_ptr=cp['actor'], backing=cp['backing'], entity=cp['entity'],
                                             pose=pose and pose['pos'], target=fresh and fresh['target'], refused=state['refused'])
            # Each try records the exact state seen before its F: whether the game offered the icon for this actor,
            # the target's distance/kind, and after the press the game's start counters and any PASSENGER reason.
            tries = []
            for spot, right, forward in (('current', None, None),) + DOORS:
                if right is None:
                    at_door, heading = None, None
                else:
                    at_door = geo.point(pose, right, forward, 0); at_door[2] = pose['pos'][2] + 0.5
                    to_seat = geo.point(pose, 0, forward, 0); heading = heading_to(at_door, to_seat)
                    ds(1, 'cmd', 'puppet.ride', 'place', *at(at_door), f'{heading:.1f}'); time.sleep(3)
                offer = until(lambda: (lambda s: s if native_offer(s, cp['id']) else None)(rideprompt(log(1))), OFFER_S, 1)
                before = len(log(1))
                ds(1, 'pad', f'key {BOARD_KEY} 300', 'wait 500')
                pressed = until(lambda: 'PASSENGER board pressed through Use Vehicle' in log(1)[before:], 8, 0.5)
                joined = until(lambda: 'PASSENGER on player' in log(1)[before:], 8, 0.5)
                after = rideprompt(log(1))
                tries.append(dict(door=spot, at=at_door and [round(v, 2) for v in at_door], heading=heading and round(heading, 1),
                                  offer=bool(offer), offer_state=offer,
                                  target=offer and offer['target'], refused=(offer and offer['refused']) or (after and after['refused']),
                                  pressed=bool(pressed), joined=bool(joined),
                                  rideprompt=after and after['line'], starts=after and after['starts'], takes=after and after['takes'],
                                  press_line=(re.findall(r'PASSENGER board pressed through Use Vehicle[^\n]*', log(1)[before:]) or [None])[-1],
                                  not_now=(re.findall(r'PASSENGER key: not now [^\n]*', log(1)[before:]) or [None])[-1]))
                if joined: break
            report['native_tries'] = tries
            targets = [t['target'] for t in tries if t['target']]
            near = (fresh and fresh['target']) or (targets[0] if targets else None)
            check('native_target_published', bool(fresh) or bool(targets))
            check('native_target_proximity', bool(near) and near['distance'] <= REACH)
            if BIKE:
                check('native_target_kind_bike', bool(near) and near['kind'] == 1)
            else:
                check('native_target_kind_truck', bool(near) and near['kind'] == 2)
            check('native_offer_seen', any(t['offer'] for t in tries))
            check('native_board_pressed', any(t['pressed'] for t in tries))
            after = rideprompt(log(1))
            report['native_after'] = dict(rideprompt=after and after['line'], starts=after and after['starts'], takes=after and after['takes'],
                                          off=re.findall(r'PASSENGER off: [^\n]*', log(1))[-3:],
                                          passenger=[l for l in log(1).splitlines() if l.startswith('PASSENGER')][-8:])
    else:
        for attempt in range(3):
            ds(1, 'pad', f'key {BOARD_KEY} 150', 'wait 300'); time.sleep(2.5)
            if 'PASSENGER on player' in log(1): break
            report.setdefault('not_now', []).extend(re.findall(r'PASSENGER key: not now [^\n]*', log(1))[-1:])
    check('on_truck', ("PASSENGER on player 201's bike" if BIKE else "PASSENGER on player 201's truck") in log(1))
    if NATIVE_PROMPT:
        check('native_prompt_ready', 'PASSENGER native Use Vehicle prompt ready' in log(1))
        check('boarded_through_use_vehicle', 'PASSENGER board pressed through Use Vehicle' in log(1))
        check('capsule_disabled', 'PASSENGER capsule disabled for the seat' in log(1))
        # The first exact reason the native path did not offer, press or board, beside the raw lines above.
        why = []
        if not report.get('native_follower_attached'): why.append('no ydrive-201 follower attach (native_drive.stage)')
        if not report.get('native_follower_copy'): why.append('no local actor-backed follower copy (native_rideprompt)')
        elif report.get('native_follower_native_backing') is False: why.append('the follower actor id is not native')
        if not report.get('native_target_published'): why.append('the follower target was not published (native_rideprompt.refused)')
        if not report.get('native_target_proximity'): why.append('the follower is not within the 4.5 m reach')
        if not report.get('native_offer_seen'): why.append('the game offered no Use Vehicle icon for the follower')
        if not report.get('native_board_pressed'): why.append('the game start did not match the offer (native_after.starts)')
        if not report.get('on_truck'): why.append('the board did not hold (native_after.off)')
        report['native_why'] = why
        report['rideprompt_diag'] = re.findall(r'RIDEPROMPT [^\n]*', log(1))[-6:]   # isolates an absent game prompt
    if not report['on_truck']: raise SystemExit
    seated_at = time.time()
    if native_actor is None: newest_shown()
    check('seated_logged', bool(until(lambda: "PASSENGER seated: the game's riding pose" in log(1), 10, 1)))
    state = until(lambda: (lambda r: r if r['mover_state'] == 2 else None)(read(1, shown)), 10, 1) or read(1, shown)
    truck = state['entities'][shown] if 'pos' in state['entities'][shown] else truck
    seat = geo.point(truck, *SEAT)
    report['seated'] = dict(mover_state=state['mover_state'], player_mover=state['mover_is_player_mover'], is_vehicle_raw=state['is_vehicle_raw'],
                            vehicle_type=state['vehicle_type'], seat_m=round(math.dist(state['pos'], seat), 3),
                            local=[round(v, 3) for v in geo.local(truck, state['pos'])])
    check('seated_mover_held', state['mover_state'] == 2)
    check('seated_is_vehicle_bit', state['is_vehicle_bit'])
    if BIKE:
        check('seated_vehicle_type_bike', state['vehicle_type'] == 0.0)
        check('seated_at_bike_seat', math.dist(state['pos'], seat) <= 0.2)
    else:
        check('seated_vehicle_type_truck', state['vehicle_type'] == 1.0)
        check('seated_at_cab_seat', math.dist(state['pos'], seat) <= 0.2)
    if not BIKE:   # the pack stands out of the cab's back: hidden with the game's own flags, and not worn by his body at the host
        check('pack_hidden_in_cab', bool(until(lambda: ((read(1, shown).get('pack_flags') or 0) & 3) == 3, 5, .5)))
        time.sleep(5)   # the gear he shows goes out once a second; the host takes it off his copy
        report['gear_sent_s1'] = re.findall(r"GEAR \d+ events of this porter's \d+ pieces[^\n]*", log(1))[-4:]
        changes = lambda: re.findall(r"GEAR player 202 the porter's gear changed: [^\n]*", log(0))   # his body at the host
        check('pack_off_his_body_at_host', bool(until(lambda: any(re.search('removed: .*HLP_Backpack', l) for l in changes()), 15, 1)))
        report['gear_at_host'] = changes()[-4:]
        try: report['seated_shot_host'] = ds(0, 'shot', 'seated-host')[-200:]
        except Exception as error: report['seated_shot_host'] = 'failed: ' + str(error)[-200:]
    if BIKE:
        try: report['seated_shot_host'] = ds(0, 'shot', 'seated-host')[-200:]
        except Exception as error: report['seated_shot_host'] = 'failed: ' + str(error)[-200:]
    try: report['seated_shot'] = ds(1, 'shot', 'seated')[-200:]   # for the record: never judged
    except Exception as error: report['seated_shot'] = 'failed: ' + str(error)[-200:]

    # The pose itself, read from his skeleton and the driver's: the flags alone once showed a standing rider (his head and
    # chest out of the cab's roof).
    seated_pose = lambda: sits(1, read(1, shown)['porter'])
    report['seated_pose_joints'] = until(lambda: (lambda p: p if p['ok'] else None)(seated_pose()), 5, .5) or seated_pose()
    check('seated_pose', report['seated_pose_joints']['ok'])
    if real:   # both hips in the vehicle's own frame: right, forward, up (a body faces as its vehicle does)
        def hips_in(slot, entity):
            r = until(lambda: (lambda v: v if 'rot' in v['entities'].get(entity, {}) else None)(read(slot, entity)), 5, .5)
            own = geo.local(r['entities'][entity], r['pos']); j = joints(slot, r['porter'])['JNT_C_B_001_Hips']
            return dict(porter=[round(v, 3) for v in own], hips=[round(a + b, 3) for a, b in zip(own, j)])
        report['hips_in_vehicle'] = dict(driver=hips_in(0, real), passenger=hips_in(1, shown))
        level = report['hips_in_vehicle']['passenger']['hips'][2] - report['hips_in_vehicle']['driver']['hips'][2]
        # His body in the driver's game must not weigh on the truck: legs through its floor once pressed it down until it hardly drove.
        rest = truck_of(0, real)
        check('rider_not_solid_at_host', 'their bodies are not solid here' in log(0))
        if rest and report.get('real_at') and not BIKE:
            report['truck_sank_m'] = round(report['real_at'][2] - rest['pos'][2], 3); check('truck_not_pressed_down', abs(report['truck_sank_m']) <= 0.1)
        check('hips_level_with_driver', abs(level - (0.06 if BIKE else 0)) <= 0.1)   # passenger.h BikeUp

    # 3. Carried: the host drives 30 m; the rider stays on the seat (the mod's own lines while moving, memory at rest).
    real_pose = truck_of(0, real); start = list(real_pose['pos']) if real_pose else None; rider_start = list(state['pos'])
    mark = len(log(1)); drove = 0.0; held_ms = 0
    gear = 'W'; report['host_gears'] = []; report['host_drove_steps'] = []
    for _ in range(10):
        keys(0, 'tap:7C', 'wait:300', f'hold:{gear}:{HOLD_MS}', 'wait:300'); held_ms += HOLD_MS; report['host_gears'].append(gear)
        now = truck_of(0, real); before = drove
        drove = math.dist(now['pos'][:2], start[:2]) if now and start else 0.0
        report['host_drove_steps'].append(round(drove, 1))
        if abs(drove - before) < min(1, DRIVE_M): gear = 'S' if gear == 'W' else 'W'   # against something: the other way
        if drove >= DRIVE_M: break
    time.sleep(5)   # rolls to a stop
    report['host_drove_m'] = round(drove, 1); report['host_w_ms'] = held_ms
    check('host_drove', drove >= DRIVE_M)
    lines = [tuple(map(float, m)) for m in re.findall(r'PASSENGER riding at ([-\d.e+]+),([-\d.e+]+),([-\d.e+]+) seat at ([-\d.e+]+),([-\d.e+]+),([-\d.e+]+) \(held there\)', log(1)[mark:])]
    gaps = [round(math.dist(l[:3], l[3:]), 3) for l in lines]
    report['carried_seat_gaps_m'] = gaps
    check('carried_lines', len(lines) >= 2)
    check('carried_on_seat', bool(gaps) and max(gaps) <= 0.3)
    truck = still(1, shown) or truck; state = read(1, shown)
    seat = geo.point(truck, *SEAT)
    report['carried_rest_seat_m'] = round(math.dist(state['pos'], seat), 3); report['rider_moved_m'] = round(math.dist(state['pos'][:2], rider_start[:2]), 1)
    check('carried_rest_on_seat', math.dist(state['pos'], seat) <= 0.3 and state['mover_state'] == 2)
    check('rider_moved_with_truck', math.dist(state['pos'][:2], rider_start[:2]) >= DRIVE_M - 5)
    time.sleep(max(0, 100 - (time.time() - seated_at)))   # left alone for over a minute, a porter sits down to rest
    report['carried_pose_joints'] = sits(1, state['porter']); check('carried_pose', report['carried_pose_joints']['ok'])

    # 4. Height: placed 6 m above the seat while riding, put back on it.
    mark = log(1).count('PASSENGER back on the seat')
    w = Watch(1, 6, shown); check('watch_ready_height', w.ready); time.sleep(0.5)
    ds(1, 'cmd', 'puppet.ride', 'place', *at([seat[0], seat[1], seat[2] + 6]), f'{geo.heading(truck):.1f}')
    data = rows(w.result())
    off = [(s[0], s[1][2] - geo.point(s[4][0] if s[4] and s[4][0] else truck, *SEAT)[2], s[2]) for s in data]
    lifted = next((i for i, (_, h, _) in enumerate(off) if h >= 3), None)
    back = next((j for j in range(lifted + 1, len(off)) if abs(off[j][1]) <= 0.3), None) if lifted is not None else None
    report['height'] = dict(samples=len(off), lifted_seen=lifted is not None, highest_m=round(max((h for _, h, _ in off), default=0), 2),
                            back_after_s=round(off[back][0] - off[lifted][0], 3) if back is not None else None,
                            end_off_m=round(off[-1][1], 3) if off else None, end_mover=off[-1][2] if off else None)
    check('height_lifted_seen', lifted is not None)
    # The hold itself may put him back before the far-off check runs (back in 0.058 s, no line): either counts.
    check('height_back_logged', bool(until(lambda: log(1).count('PASSENGER back on the seat') > mark, 3, .5)) or (report.get('height') or {}).get('back_after_s', 9) < 0.5)
    check('height_back_in_time', back is not None and off[back][0] - off[lifted][0] <= HEIGHT_S)
    check('height_on_seat_after', bool(off) and abs(off[-1][1]) <= 0.3 and off[-1][2] == 2)

    # 4b. The passenger camera and save guard, visitor only (VEHICLES2_CAMERA_GUARD=1): the mod's own status is the
    # read-only reader; the identity is the exact vehicle the staging above verified and boarded.
    if CAMERA_GUARD:
        cg = until(lambda: (lambda s: s if s.get('ride_camera', {}).get('active') else None)(status(1)), 20, 1) or status(1)
        cam, sg = cg.get('ride_camera', {}), cg.get('save_guard', {}); host = status(0)
        report['camera_guard_status'] = dict(ride_camera=cam, save_guard=sg, host_ride_camera=host.get('ride_camera'),
                                             host_save_guard=host.get('save_guard'), verified_vehicle=shown)
        report['camera_guard_lines'] = [l for l in log(1).splitlines() if l.startswith(('RIDECAM', 'SAVEGUARD'))][-6:]
        check('ride_camera_ready', 'RIDECAM ready' in log(1))
        check('save_guard_ready', 'SAVEGUARD ready' in log(1))
        check('camera_guard_visitor_only', not host.get('ride_camera', {}).get('on') and not host.get('save_guard', {}).get('on'))
        check('ride_camera_on', cam.get('on') is True)
        check('ride_camera_active', cam.get('active') is True)
        check('ride_camera_parameter_truck', cam.get('parameter') == 0x2b)
        check('ride_camera_vehicle_identity', int(cam.get('vehicle') or 0) == int(shown, 16))
        check('ride_camera_feeds', int(cam.get('feeds') or 0) >= 1)
        check('ride_camera_no_write_failures', int(cam.get('write_failures') or 0) == 0)
        check('save_guard_on', sg.get('on') is True)

    # 5. Release: with the guard on, the kit's established normal save (the game's own automatic save) asked while
    # riding must end the ride before the save job; otherwise J again. Then: standing, mover free, set down on the
    # ground beside the truck and not falling.
    mark = len(log(1)); guard_admitted = False; guard_off = guard_done = None
    w = Watch(1, 40 if CAMERA_GUARD else 10, shown); check('watch_ready_release', w.ready); time.sleep(0.5)
    if CAMERA_GUARD:
        state_mark = len(log(1))
        ds(1, 'cmd', 'puppet.story', 'state', '0')   # the newest save now, for the job-finished comparison
        state_line = until(lambda: (re.findall(r'^STORY test: state [^\n]*', log(1)[state_mark:], re.M) or [None])[-1], 10, .5)
        baseline = story_newest(state_line or '')
        report['story_state_before'] = state_line
        attempt_reports = []
        for _ in range(2):
            save_mark = len(log(1))
            ds(1, 'cmd', 'puppet.story', 'save', '1')
            after_request = until(lambda: (re.findall(r'^STORY test: asked; after: [^\n]*',
                                      log(1)[save_mark:], re.M) or [None])[-1], 8, .5)
            guard_admitted = bool(until(lambda: save_job_observed(
                [line for line in log(1)[save_mark:].splitlines()
                 if line.startswith(('STORY test: asked; after:', 'STORY watch:'))], baseline), 6, .5))
            attempt_reports.append(dict(after=after_request, admitted=guard_admitted))
            if guard_admitted:
                break
            # A native request without a pending job can be refused by the checkpoint's current state.
            # Retry only after a readable clear response with the same save and the camera still following.
            activity = story_activity(after_request)
            if (not activity or not activity['readable'] or not activity['in_game']
                    or story_newest(after_request) != baseline or not baseline
                    or status(1).get('ride_camera', {}).get('active') is not True):
                break
        report['save_guard_attempts'] = attempt_reports
        check('save_guard_native_request_admitted', guard_admitted)
        if guard_admitted:
            guard_off = bool(until(lambda: 'PASSENGER off: the game is saving' in log(1)[mark:], 20, .5))
            guard_done = until(lambda: save_job_finished(save_mark, baseline), 45, 1)
            report['save_guard_release'] = dict(off=guard_off, done=guard_done,
                lines=re.findall(r'^STORY (?:test|watch): [^\n]*', log(1)[mark:], re.M)[-8:])
        else:
            # Still exercise camera reset and dismount when the game declines to start a checkpoint.
            ds(1, 'pad', 'key J 150', 'wait 300')
    else:
        ds(1, 'pad', 'key J 150', 'wait 300')
    data = rows(w.result()); after = log(1)[mark:]
    down = re.search(r'PASSENGER set down beside the vehicle \(place (\d+) of (\d+)\) at ([-\d.]+),([-\d.]+),([-\d.]+) on the ground', after)
    report['set_down_line'] = down.group(0) if down else [l for l in after.splitlines() if l.startswith('PASSENGER')][-6:]
    check('released_logged', 'PASSENGER off' in after)
    if NATIVE_PROMPT: check('capsule_released', 'PASSENGER seat capsule released' in after)
    check('set_down_on_ground', bool(down))
    state = read(1, shown); truck = truck_of(1, shown) or truck
    rise = state['pos'][2] - truck['pos'][2]
    report['released'] = dict(mover_state=state['mover_state'], is_vehicle_raw=state['is_vehicle_raw'], height_over_truck_m=round(rise, 2))
    check('released_is_vehicle_clear', not state['is_vehicle_bit'])
    if not BIKE:
        check('pack_shown_again', state.get('pack_flags') is not None and not state['pack_flags'] & 3)
        check('pack_back_at_host', bool(until(lambda: any(re.search('to make: .*HLP_Backpack', l) for l in re.findall(r'GEAR player 202 [^\n]*', log(0))), 20, 1)))
    check('released_mover_free', state['mover_state'] == 0)
    report['released_pose'] = until(lambda: (lambda j: j if stands(j) else None)(joints(1, state['porter'])), 8, .5) or joints(1, state['porter'])
    check('released_stands', stands(report['released_pose']))
    check('released_height_near_truck', -2.5 <= rise <= 2.0)
    if GARAGE: report['lifted_line'] = (re.findall(r'PASSENGER set-down: lifted [^\n]*', log(1)[mark:]) or [None])[-1]
    free = next((i for i in range(1, len(data)) if data[i][2] == 0 and data[i - 1][2] != 0), None)
    if free is not None:
        t_sd = data[free][0] + 0.1; window = [s for s in data if t_sd <= s[0] <= t_sd + 3]
        drop = window[0][1][2] - min(s[1][2] for s in window) if window else None
        report['released']['window_s'] = round(window[-1][0] - window[0][0], 2) if window else 0; report['released']['drop_m'] = round(drop, 3) if drop is not None else None
        check('released_not_falling', bool(window) and window[-1][0] - window[0][0] >= 2.8 and drop <= 0.5)
    else:
        report['released']['window_s'] = 0; check('released_not_falling', False)

    if CAMERA_GUARD:
        # Stop/reset through the same read-only status: after the ride the camera is off, its vehicle and parameter go,
        # and no further feed is counted.
        stop = until(lambda: (lambda c: c if c.get('active') is False and int(c.get('vehicle') or 0) == 0 and
                              int(c.get('parameter') or 0) == 0 else None)(status(1).get('ride_camera', {})), 15, 1) \
               or status(1).get('ride_camera', {})
        time.sleep(2)
        settled = status(1).get('ride_camera', {})
        report['ride_camera_stop_status'] = stop
        report['ride_camera_settled'] = settled
        check('ride_camera_stopped', all(c.get('active') is False and c.get('vehicle') == 0 and c.get('parameter') == 0
                                         for c in (stop, settled)))
        check('ride_camera_no_feeds_after_stop', 'feeds' in stop and stop.get('feeds') == settled.get('feeds'))
        if guard_admitted:
            off_index = log(1).find('PASSENGER off: the game is saving', mark)
            check('save_guard_released_ride', bool(guard_off))
            check('save_guard_before_save_job', bool(guard_done) and 0 <= off_index < guard_done['index'])
            sg_end = status(1).get('save_guard', {}); report['save_guard_end'] = sg_end
            check('save_guard_ride_ends', int(sg_end.get('ride_ends') or 0) >= 1)
        else:
            note('save_guard_ride_ends', 'no native checkpoint was admitted; see save_guard_attempts')

    # 5b. The pause-menu save and the restored position (VEHICLES2_SAVE_FLOW=1): map > System > Save is the story
    # driver's established recipe (storyplay.save), so the game itself makes the save while the visitor rides. The
    # guard must set him down before the capture, and the same checkpoint loaded through the mod's auto_load must put
    # him back at that set-down place, not at the cab seat (the reason the guard exists).
    if SAVE_FLOW:
        def reboard():
            mark = len(log(1)); tried = []
            for name, right, forward in (('current', None, None),) + DOORS:
                if right is not None:
                    at_door = geo.point(truck, right, forward, 0); at_door[2] = truck['pos'][2] + 0.5
                    place_at(1, at_door, heading_to(at_door, geo.point(truck, 0, forward, 0)))
                if NATIVE_PROMPT:
                    offer = until(lambda: (lambda s: s if native_offer(s, native_actor) else None)(rideprompt(log(1))), OFFER_S, 1)
                    tried.append(dict(door=name, offer=bool(offer)))
                    if not offer: continue
                ds(1, 'pad', f'key {BOARD_KEY} 300', 'wait 500')
                if until(lambda: 'PASSENGER on player' in log(1)[mark:], 8, 0.5): return True
            report['pause_reboard_tries'] = tried
            return False
        check('pause_reboarded', reboard())
        if report.get('pause_reboarded'):
            mark = len(log(1)); sg_before = status(1).get('save_guard', {})

            def opens(keys):
                """Whether KEYS take the visitor out of plain gameplay into a menu; he is back in gameplay after it."""
                storyplay.pad_done(tag, 1, keys, timeout=30)
                line = storyplay.ui(tag, 1)
                if line.startswith('UI state: gameplay') or not line.startswith('UI state:'):
                    return dict(opened=False, ui=line[:200])
                storyplay.to_gameplay(tag, 1)
                return dict(opened=True, ui=line[:200])
            menus = report['pause_menu_seated'] = dict(map=opens(['key TAB 600', 'wait 3000']),
                                                      esc=opens(['tap ESC 150', 'wait 2500']))
            menus['still_seated'] = 'PASSENGER off' not in log(1)[mark:]
            if not menus['map']['opened']:
                # The game opens no map for a porter in its carried mode (it did once, pressed half a second after boarding).
                # He gets out, as a player would have to; the map must then open, and the save is made from the ground.
                if menus['still_seated']:
                    ds(1, 'pad', 'key J 150', 'wait 300')
                until(lambda: 'PASSENGER off' in log(1)[mark:], 15, 0.5)
                time.sleep(6)   # set down, and over any stumble: a falling porter opens no map
                menus['map_on_foot'] = opens(['key TAB 600', 'wait 3000'])
                check('pause_map_opens_on_foot', menus['map_on_foot']['opened'])
            if menus['map']['opened'] or menus['map_on_foot']['opened']:
                saved = storyplay.save(tag, 1)
                report['pause_save_result'] = saved
                check('pause_save_completed', saved is True)
                # The map is a game event, and one ends a ride before any save can be asked (f2-saveflow2); the guard itself
                # only acts when the save comes first. Either way he is on the ground before the checkpoint is written.
                off = until(lambda: re.search(r'PASSENGER off: (the game is saving|not permitted here now \(game event|the passenger key)', log(1)[mark:]), 20, 0.5)
                report['pause_save_release_reason'] = off.group(1) if off else None
                check('pause_save_released_ride', bool(off))
                down = until(lambda: re.search(r'PASSENGER set down beside the vehicle \(place (\d+) of (\d+)\) at ([-\d.]+),([-\d.]+),([-\d.]+) on the ground',
                                               log(1)[mark:]), 20, 1)
                check('pause_save_set_down', bool(down))
                sg_after = status(1).get('save_guard', {})
                report['pause_save_guard'] = dict(before=sg_before, after=sg_after)
                if off and off.group(1) == 'the game is saving':
                    check('pause_save_ride_ends', int(sg_after.get('ride_ends') or 0) > int(sg_before.get('ride_ends') or 0))
                cam = until(lambda: (lambda c: c if c.get('active') is False and int(c.get('vehicle') or 0) == 0
                                     and int(c.get('parameter') or 0) == 0 else None)(status(1).get('ride_camera', {})), 15, 1) \
                      or status(1).get('ride_camera', {})
                check('pause_save_camera_stopped', cam.get('active') is False and int(cam.get('vehicle') or 0) == 0)
                # Which checkpoint the pause save wrote, from the mod's own newest-save line and its pinned name.
                state_mark = len(log(1))
                ds(1, 'cmd', 'puppet.story', 'state', '0')
                state_line = until(lambda: (re.findall(r'^STORY test: state [^\n]*', log(1)[state_mark:], re.M) or [None])[-1], 10, .5)
                newest = story_newest(state_line or '')
                spec = None
                try: spec = pinned_save_spec(newest[0]) if newest else None
                except ValueError as error: report['pause_save_spec_error'] = str(error)[-200:]
                report['pause_save_checkpoint'] = dict(newest=newest, spec=spec, line=state_line)
                check('pause_save_checkpoint_readable', bool(spec))
                saved_position = [float(down.group(i)) for i in (3, 4, 5)] if down else None
                report['pause_save_position'] = saved_position
                if spec and saved_position:
                    auto_load = spec['auto_load']   # module level: configure() puts it in the visitor's next config
                    ds(1, 'stop', '--defer-verification'); time.sleep(3)
                    configure(1)
                    tag = base + 'c'
                    check('reload_launched', launch(1))
                    asked = ds(1, 'wait', r'TITLE auto_load: asked the game to load the save', '120')
                    check('reload_auto_load_asked', 'asked' in (asked or ''))
                    check('reload_in_world', 'AUTO in game' in (ds(1, 'wait', 'AUTO in game', '240') or ''))
                    here = until(lambda: (lambda s: s if isinstance(s, dict) and 'pos' in s else None)(read(1)), 30, 2) or {}
                    verdict = geo.reload_verdict(here.get('pos'), saved_position)
                    report['reload'] = dict(here=here.get('pos'), expected=saved_position, verdict=verdict,
                                            mover_state=here.get('mover_state'), is_vehicle=here.get('is_vehicle_bit'))
                    check('reload_position_restored', verdict['ok'])
                    check('reload_not_in_vehicle', here.get('is_vehicle_bit') is False and here.get('mover_state') == 0)
                else:
                    note('reload_position_restored', 'the pause save did not name a pinned checkpoint; see pause_save_checkpoint')

    # 6. Push: the visitor drives his own garage truck into the host's parked one.
    if PUSH == 'skip' or BIKE:
        report['push'] = 'skipped (VEHICLES2_PUSH=skip)' if PUSH == 'skip' else 'skipped (bike)'
    else:
        judge = check if PUSH == 'required' else note
        report['push'] = 'counted' if PUSH == 'required' else 'tried, reported, not counted (VEHICLES2_PUSH=try)'
        report['push_vehicle'] = 'truck: no bike is established for the visitor in ep3-28h'
        judge('push_host_out', host_out())
        parked = still(1, shown)
        judge('push_parked_shown', bool(parked)); judge('push_door_known', bool(door))
        if parked and door:
            ds(1, 'cmd', 'puppet.ride', 'place', *at(door), '35'); time.sleep(4)   # where the host stood to get in, in his own garage
            for _ in range(3):
                try: ds(1, 'pad', 'key F 300', 'wait 500')
                except RuntimeError as e:   # 'pad.script still pending' right after the place (the copy streaming)
                    if PUSH == 'required': raise
                    report.setdefault('push_pad_errors', []).append(str(e)[-160:])
                time.sleep(3)
                if (lambda r: r and r[-1][0] == '2')(rides(1)): break
            r1 = rides(1); own = r1[-1][1] if r1 and r1[-1][0] == '2' else None
            judge('push_visitor_in_truck', bool(own))
            if own:
                keys(1, 'tap:7C', 'wait:300', 'hold:W:6000', 'wait:4000')   # out of the garage as the host did
                mark = log(1).count("VEHICLES this porter's vehicle pushed out")
                w = Watch(1, 60, own, shown); judge('push_watch_ready', w.ready)
                approach = []
                for _ in range(14):
                    keys(1, 'hold:W:1500', 'wait:500')
                    p = read(1, own, shown); o, v = p['entities'].get(own, {}), p['entities'].get(shown, {})
                    if 'pos' not in o or 'pos' not in v: approach.append('unreadable'); break
                    rel = geo.local(v, o['pos']); approach.append([round(x, 1) for x in rel])
                    if log(1).count("VEHICLES this porter's vehicle pushed out") >= mark + 3 or rel[1] > 0 or abs(rel[0]) > 6: break
                report['push_approach'] = approach
                data = [s for s in rows(w.result()) if s[4] and s[4][0] and s[4][1]]
                flags = [geo.overlap(s[4][0], geo.TRUCK_BOX, s[4][1], geo.TRUCK_BOX) > 0 for s in data]
                longest, runs, ended = geo.longest_run([s[0] for s in data], flags)
                report['push_overlap'] = dict(samples=len(data), runs=runs, longest_s=round(longest, 4), every_run_ended=ended,
                                              deepest_m=round(max((geo.overlap(s[4][0], geo.TRUCK_BOX, s[4][1], geo.TRUCK_BOX) for s in data), default=0), 3),
                                              least_upright=round(min((geo.upright(s[4][0]) for s in data), default=0), 3))
                judge('push_logged', log(1).count("VEHICLES this porter's vehicle pushed out") > mark)
                judge('push_placement_available', 'VEHICLES push unavailable' not in log(1))
                judge('push_inside_at_most_a_tick', bool(data) and ended and longest <= TICK)   # unseen inside is fine: push_logged says it met
                judge('push_upright', bool(data) and min(geo.upright(s[4][0]) for s in data) >= 0.9)

    report['lines_s1'] = [l for l in log(1).splitlines() if l.startswith(('VEHICLES', 'PASSENGER', 'CAPSULE', 'RIDE partner', 'RIDEPROMPT'))][-32:]
    check('alive', ds(0, 'alive') == 'True' and ds(1, 'alive') == 'True')
except SystemExit: ok = False
except Exception:
    import traceback; ok = False; report['error'] = traceback.format_exc()[-800:]
finally:
    runtime.cleanup(mods, originals, check); report['ending'] = runtime.ending
    report['pass'] = ok; report['seconds'] = round(time.time() - t0)
    print(json.dumps(report, indent=1, ensure_ascii=False)); sys.exit(0 if ok else 1)
