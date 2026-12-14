#!/usr/bin/env python3
"""Which real player actions make the game itself report lost cargo (a `LostObject` mission POSTed to the server)? Exploratory.

Usage: dskit smoke lostsource TAG [--dry|--plan]. Two group-play copies (LOSTSOURCE_COPIES=1 for one) on ep3-28h, signed in to a
local openstrand-server (`online_server`, rule `cargo=on`, call tracing in calls.log), `case_ledger` OFF (LOSTSOURCE_LEDGER=1
turns it on in both as a control), so only the game's own lost-cargo path is in play. Background: docs/reference/features/lost-cargo.md,
game_offsets.md "Lost cargo (missions)". The game sends what its porter loses as `addMissions` (mt LostObject, omt Private, the item
hash `nm`, the place in centimetres, the pot `qid`) from the porter's state routine; it asks for the others' per pot with
`findMissions` (every 600 s and at arrival in an area) and delivers with `setMissionProgress`. The kit's `lostcargo` smoke SEEDS a
mission through the server; this one finds out which actions make the game send one itself. NOT KNOWN before the first run: every
row below. Nothing is judged except the setup (both signed in), both games alive and no fault record; the report has, per action,
`posted` (yes/no) with the bodies, the crate's records in s0's game, and s1's view.

Every action starts the same way: s0 is put back at Lake Knot (1058,410, s1 beside at 1050,410), a Resins crate is made with the
kit's `puppet.cargo create` and picked up with E (ledgerdeath's recipe), the server's trace length and s0's Resins records are
noted. Then the action; then a watch window (LOSTSOURCE_WINDOW_S, default 300: the game's own cadence may be slow) in which the
server's trace is polled every 5 s for the game's mission and baggage calls (addMissions, setMissionProgress, deleteMissions,
putWastedBaggages, deleteWastedBaggages; all other call names are counted). At half the window a nudge (LOSTSOURCE_NUDGE, default
`save`: the game's own save through `puppet.story save 1`; `none` turns it off) asks the game to sync sooner; the report says whether
a post came before or after it. The kit has no other way to make the game flush: fast.py's `lostcargo` speed-up is for the MOD's poll
of GET /coop/lost only, the game's findMissions stays at 600 s. When something was posted, s1 leaves and comes back (a findMissions at
arrival, as lockers_smoke does) and the ids of the missions s1's game then holds are read (`handed`).
 A    the crate stays on the ground at the start (a created crate: nothing was "set down"; LOSTSOURCE_SETDOWN_PAD, a pad script, makes
      the game's own set-down from the back instead), s0 goes 1.4 km away (`puppet.ride goto`, LOSTSOURCE_FAR x,y,z), window.
 B    the same crate, then s0 saves, returns to the title screen, continues far from it (reload_smoke's keys), window after the load.
 C    deep river water: needs a water place (LOSTSOURCE_WATER=x,y,z; none is known for ep3-28h: without it a recorded skip). s0
      carries the crate there (goto, then W held 5 s); LOSTSOURCE_WATER_MODE=lying makes the crate in the water instead.
 D1   a lower fall while carrying (LOSTSOURCE_FALL_LOW_M, default 30 m): placed that high, observed until dead or 40 s.
 D2   the 80 m fall of deathphoto/ledgerdeath while carrying (LOSTSOURCE_FALL_HIGH_M). The ledgerdeath smoke found the crate `gone`.
 D3   the 80 m fall with the crate SET DOWN (created, not picked up) beside s0 at the fall place.
 E    voidout while carrying: the test crater (`puppet.cargo voidout 60`, 70 m ahead, listed with `voidout 0` before and after; a TEST
      crater the mod adds without the voidout's blast, see docs/reference/features/voidouts.md) and s0 is taken into its middle; a real
      BT voidout is not driven (no recipe). What is observed is the game's reaction to the crater table and the porter inside it.
 F    optional, LOSTSOURCE_ACTIONS must name it: the crate loaded onto s0's truck (ledgerstorage's garage walk and load pad script,
      unverified here), s0 on foot 1.4 km away from the parked truck.
LOSTSOURCE_ACTIONS=A,B,D (default A,B,C,D,E; `D` is D1,D2,D3; F only when named; an unknown name is refused). Idle control first
(LOSTSOURCE_IDLE_S, default 60): the calls the games make with nothing done. Deaths use DEATHPHOTO_REVIVE_PAD as ledgerdeath does.
About 5 min per action with the default window: A B C D1 D2 D3 E is about 45 min with the setup. LOSTSOURCE_CLEAN is not offered:
leftover crates stay, each action counts only the Resins records new since its own start.
"""
from feature_smoke import entry
import json
import os
import re
import subprocess
import sys
import time
import traceback

ALL_ACTIONS = ('A', 'B', 'C', 'D1', 'D2', 'D3', 'E', 'F')
DEFAULT_ACTIONS = ('A', 'B', 'C', 'D1', 'D2', 'D3', 'E')


def selected_actions(env=os.environ):
    """LOSTSOURCE_ACTIONS as the actions in run order; `D` stands for D1,D2,D3. SystemExit naming an unknown action."""
    raw = env.get('LOSTSOURCE_ACTIONS', '').replace(' ', '')
    if not raw:
        return list(DEFAULT_ACTIONS)
    names = []
    for part in raw.split(','):
        part = part.upper()
        names += ['D1', 'D2', 'D3'] if part == 'D' else [part]
    unknown = [n for n in names if n not in ALL_ACTIONS]
    if unknown or not names:
        raise SystemExit('LOSTSOURCE_ACTIONS: %s is not one of %s (D = D1,D2,D3)' % (unknown or 'nothing', ', '.join(ALL_ACTIONS)))
    return [n for n in ALL_ACTIONS if n in names]


def _triple(name, env=os.environ):
    raw = env.get(name, '').strip()
    if not raw:
        return None
    parts = raw.split(',')
    if len(parts) != 3 or not all(re.fullmatch(r'-?\d+(\.\d+)?', p.strip()) for p in parts):
        raise SystemExit('%s: x,y,z numbers expected, got %r' % (name, raw))
    return tuple(p.strip() for p in parts)


WINDOW_S = int(os.environ.get('LOSTSOURCE_WINDOW_S', '300'))
IDLE_S = int(os.environ.get('LOSTSOURCE_IDLE_S', '60'))
NUDGES = [n for n in os.environ.get('LOSTSOURCE_NUDGE', 'save').split(',') if n and n != 'none']
COPIES = 1 if os.environ.get('LOSTSOURCE_COPIES', '2') == '1' else 2
LEDGER = os.environ.get('LOSTSOURCE_LEDGER') == '1'
FAR = _triple('LOSTSOURCE_FAR') or ('2185', '1189', '180')   # lockers_smoke's FAR: 1.4 km from Lake Knot
WATER = _triple('LOSTSOURCE_WATER')
FALL_LOW_M = float(os.environ.get('LOSTSOURCE_FALL_LOW_M', '30'))
FALL_HIGH_M = float(os.environ.get('LOSTSOURCE_FALL_HIGH_M', '80'))
ACTIONS = selected_actions()

entry('lostsource', __doc__, __file__, lambda: dict(
    stages=['setup', 'idle', 'A', 'B', 'C', 'D1', 'D2', 'D3', 'E', 'F', 'clean'], baseline='ep3-28h', policy_set='cargo=on', actions=ACTIONS,
    window_s=WINDOW_S, idle_s=IDLE_S, nudge=NUDGES, copies=COPIES, case_ledger=LEDGER, far=FAR, water=WATER,
    estimate_minutes=round((6 + (IDLE_S + len(ACTIONS) * (WINDOW_S + 120)) / 60)),
    unverified='every row: which action makes the game post a LostObject, when, and where the crate goes; no water place is known'))
from group_live import Live, until, in_world

live = Live('lostsource', sys.argv[1], 48100, slots=(0,) if COPIES == 1 else (0, 1))
live.wait_shown = COPIES == 2
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log
RESINS = 0x0782598d   # 125983117
SPOT = (1060.0, 410.0)   # where the crate lands from a porter at 1058,410 facing west
START = (1058.0, 410.0, '143.63')
START_S1 = (1050.0, 410.0)
Z = START[2]
AWAY = ('1145', '295', '165')   # lockers_smoke's: outdoors at Lake Knot, the other way from FAR
PICKUP = ['tap C', 'wait 1500', 'tap C', 'wait 2500', 'tap E 200', 'wait 3000']
REVIVE_PAD = [l.strip() for l in os.environ.get('DEATHPHOTO_REVIVE_PAD', 'key LMB 5000;wait 1000').split(';') if l.strip()]
PAUSE_TO_TITLE = ['tap:ESC', 'wait:2500', 'tap:DOWN:200', 'wait:800', 'tap:ENTER:200', 'wait:1500', 'tap:DOWN:200', 'wait:600', 'tap:DOWN:200', 'wait:600',
                  'tap:ENTER:200', 'wait:2000', 'tap:LEFT:200', 'wait:600', 'tap:ENTER:200', 'wait:1000']   # reload_smoke's: Return to Title Screen, OK
SETDOWN_PAD = [l.strip() for l in os.environ.get('LOSTSOURCE_SETDOWN_PAD', '').split(';') if l.strip()]
CONFIRM = 'point 0.234 0.80 1500 LMB'
LOAD_PAD = [l for l in os.environ.get('LOSTSOURCE_LOAD_PAD', 'key F 1600;wait 2500;' + ';'.join(['tap DOWN;wait 250'] * 9) +
            ';tap ENTER;wait 1500;tap DOWN;wait 300;tap DOWN;wait 400;tap ENTER;wait 2500;' + CONFIRM + ';wait 2500').split(';') if l.strip()]   # ledgerstorage's
GARAGE = [('1061.5', '423.5', None), ('1061.5', '417.5', None), ('1055.2', '418.5', None), ('1055.2', '418.5', '35')]   # groupload_smoke's
WATCHED = ('addMissions', 'setMissionProgress', 'deleteMissions', 'putWastedBaggages', 'deleteWastedBaggages')   # the game's mission and baggage uploads
LOST_LINE = re.compile(r'\bmission (\S+) \((\w+)(?: (\w+))?, (\d+) cases, pot (-?\d+)\) from ([^\n(]+?)(?: \(shared as cargo set down\))?$', re.M)
OBS = report.setdefault('actions', {})   # facts recorded, never judged
state = dict(handed=set(), start_records=set())


def configure(c, slot):
    c.update(lost_cargo_notices=True, case_ledger=LEDGER)


def lines(slot, pattern, start=0):
    return re.findall(pattern, log(slot)[start:], re.M)


# -- the server's trace ----------------------------------------------------------------------------------------------
def parsed_trace():
    """Every traced call in order: (index, call name, body parsed when it can be, status)."""
    out = []
    for i, line in enumerate(live.trace().splitlines()):
        m = re.match(r'^\d+ \S+ (\S+) (.*) -> (\d+) ', line)
        if not m:
            continue
        body = m.group(2)
        if body.startswith('{"data":"') and body.endswith('"}'):
            body = body[9:-2]
        try:
            body = json.loads(body)
        except ValueError:
            body = body[:400]
        out.append((i, m.group(1).rsplit('/', 1)[-1], body, int(m.group(3))))
    return out


def trace_lines():
    return len(live.trace().splitlines())


def summarize(name, body):
    """The part of one watched call a reader needs: for addMissions each mission's type, item hashes, place (metres) and pot."""
    if not isinstance(body, dict):
        return str(body)[:200]
    if name == 'addMissions':
        out = []
        for m in body.get('ms') or []:
            cases = [dict(item=hex(c.get('nm', 0)) if isinstance(c.get('nm'), int) and c.get('nm') >= 0 else c.get('nm'),
                          at_m=[round(c.get(k, 0) / 100.0, 1) for k in ('x', 'y', 'z')], a=c.get('a')) for c in m.get('b') or []]
            out.append(dict(mt=m.get('mt'), omt=m.get('omt'), area=m.get('aid'), pot=m.get('qid'), order=m.get('mid'), cases=cases))
        return out
    return {k: body[k] for k in list(body)[:8]}


def calls_since(mark):
    """(watched calls with bodies, counts of every other call name) of the trace after line MARK."""
    watched, others = [], {}
    for i, name, body, status in parsed_trace():
        if i < mark:
            continue
        if name in WATCHED:
            watched.append(dict(call=name, status=status, body=summarize(name, body)))
        else:
            others[name] = others.get(name, 0) + 1
    return watched, others


def server_lost_lines(start=0):
    """The server's own notes of missions it was given, with their owner: (id, type, kind, cases, pot, player)."""
    try:
        text = (live.run / 'events.log').read_text(errors='replace')
    except OSError:
        return []
    return [dict(id=m[0], mt=m[1], omt=m[2], cases=int(m[3]), pot=int(m[4]), player=m[5].strip()) for m in LOST_LINE.findall(text[start:])]


def events_size():
    try:
        return (live.run / 'events.log').stat().st_size
    except OSError:
        return 0


# -- the games ---------------------------------------------------------------------------------------------------------
def position(slot):
    """Where the porter stands in the game's axes (x, y on the ground, z up) from his presence log; None until there is one (ledgerdeath's)."""
    r = runtime.run(slot)
    path = live.lab / f's{slot}/redirect-data/mod' / f"presence-{r['pid']}-{r['created']:016x}.jsonl"
    try:
        with path.open('rb') as f:
            f.seek(0, 2); f.seek(max(0, f.tell() - 16384)); text = f.read().decode(errors='replace').splitlines()
    except OSError:
        return None
    for line in reversed(text):
        try:
            local = json.loads(line)['local']
        except (ValueError, KeyError):
            continue
        if local.get('available'):
            return [local['x'], local['z'], local['y']]
    return None


def place(slot, x, y, heading, z=Z):
    ds(slot, 'cmd', 'puppet.ride', 'place', '%.2f' % float(x), '%.2f' % float(y), str(z), '%g' % heading)


def goto(slot, at, tries=3):
    """`puppet.ride goto X Y Z` (the game's teleport, snapped to the ground) until the mod says done; (done, answers)."""
    answers = []
    for attempt in range(tries):
        if attempt:
            time.sleep(10)
        mark = len(log(slot)); ds(slot, 'cmd', 'puppet.ride', 'goto', *[str(v) for v in at])
        m = until(lambda: re.search(r'^RIDE goto (done|refused|unavailable[^\n]*)', log(slot)[mark:], re.M), 30, 1)
        answers.append(m.group(1) if m else 'no answer')
        if m and m.group(1) == 'done':
            time.sleep(12)   # the ground streams in
            return True, answers
    return False, answers


def vitals(slot):
    try:
        return runtime.reader(slot, 'groupstate.py', 'vitals')
    except Exception:
        return {}


def carried(slot):
    try:
        return {int(k): v for k, v in runtime.reader(slot, 'groupstate.py', 'carry').items()}.get(RESINS, 0)
    except Exception:
        return None


def resins(slot, secs=15):
    """Every Resins record the game lists (`puppet.cargo list 0`): {index: (state, (x, y, z))}; None when no list came."""
    mark = len(log(slot)); ds(slot, 'cmd', 'puppet.cargo', 'list', '0')
    line = until(lambda: re.search(r'^CARGO list \d+ records[^\n]*', log(slot)[mark:], re.M), secs, .5)
    if not line:
        return None
    out = {}
    for m in re.finditer(r'i=(\d+) slot=\w+ h=0x\w+ s=0x(\w+) item=0x(\w+) at=([-\d.e+]+),([-\d.e+]+),([-\d.e+]+)', line.group(0)):
        if int(m[3], 16) == RESINS:
            out[int(m[1])] = (int(m[2], 16), tuple(float(m[k]) for k in (4, 5, 6)))
    return out


def rec(slot, index, secs=10):
    mark = len(log(slot)); ds(slot, 'cmd', 'puppet.cargo', 'rec', str(index))
    line = until(lambda: re.search(r'^CARGO rec %d [^\n]*' % index, log(slot)[mark:], re.M), secs, .5)
    return line.group(0)[:300] if line else ''


def crate_view(slot=0):
    """The Resins records of the game that are new since this action began (state byte 1 = on the ground, as ledgerdeath reads it),
    where they lie, what the game says of them and how many Resins s0 carries; `none_new` when the record is gone."""
    now = resins(slot)
    if now is None:
        return dict(error='no list came')
    here = position(slot)
    new = sorted(set(now) - state['start_records'])
    out = []
    for index in new:
        st, pos = now[index]
        out.append(dict(index=index, state=hex(st), loc=st >> 8 & 0xff, at=[round(p, 1) for p in pos], rec=rec(slot, index)))
    return dict(new_records=out, none_new=not out, carried=carried(slot), porter_at=[round(p, 1) for p in here] if here else None,
                vitals={k: v for k, v in vitals(slot).items() if k in ('dead', 'caught', 'known')})


def make_crate(carry=True):
    """A Resins crate at the start (create + E pickup, ledgerdeath's recipe); returns what happened. Records the records known before."""
    now = resins(0) or {}
    state['start_records'] = set(now)
    before = carried(0) or 0
    mark = len(log(0))
    ds(0, 'cmd', 'puppet.cargo', 'create', str(RESINS))
    made = until(lambda: re.search(r'CARGO create id=(\d+)', log(0)[mark:]), 20)
    out = dict(made=bool(made), create_id=made.group(1) if made else None)
    if not made:
        return out
    time.sleep(5)
    if not carry:
        out['carried'] = False
        return out
    got = False
    for _ in range(3):   # the porter 0.9 m west of the crate, facing it, then the game's own E
        place(0, SPOT[0] - 0.9, SPOT[1], 0); time.sleep(3)
        ds(0, 'pad', *PICKUP)
        if until(lambda: (carried(0) or 0) > before, 8, 2):
            got = True
            break
    out['carried'] = got
    return out


def back_to_start():
    """s0 (and s1) at Lake Knot, alive, in the world; a dead s0 is revived first."""
    if vitals(0).get('dead'):
        ds(0, 'pad', *REVIVE_PAD)
        until(lambda: not vitals(0).get('dead') and in_world(live.ui(0)), 180, 3)
    if not in_world(live.ui(0)):
        live.reset_to_world([0])
    if COPIES == 2:
        place(1, START_S1[0], START_S1[1], 0)
    place(0, START[0], START[1], 180); time.sleep(10)


def s1_handed():
    if COPIES < 2:
        return []
    try:
        return [m['id'] for m in runtime.reader(1, 'lockers_read.py').get('handed', [])]
    except Exception as error:
        return ['error: ' + str(error)[-80:]]


def s1_asks():
    """s1 leaves and comes back (the game asks findMissions at arrival), then what its game holds is read."""
    if COPIES < 2:
        return dict(skipped='one copy')
    mark = len(log(1)); asks = len([1 for _, n, _, _ in parsed_trace() if n == 'findMissions'])
    ok1, _ = goto(1, AWAY); place(1, START_S1[0], START_S1[1], 0); time.sleep(20)
    after = s1_handed()
    return dict(left=ok1, find_missions_after=len([1 for _, n, _, _ in parsed_trace() if n == 'findMissions']) - asks,
                handed=after, handed_new=[i for i in after if i not in state['handed'] and not str(i).startswith('error')])


def watch(secs, mark):
    """Poll the trace for SECS s: the watched calls with the second each first appeared, a nudge at half time."""
    t0, seen, events, nudged = time.monotonic(), 0, [], None
    while True:
        elapsed = time.monotonic() - t0
        watched, _ = calls_since(mark)
        for w in watched[seen:]:
            events.append(dict(at_s=round(elapsed), before_nudge=nudged is None, **w))
        seen = len(watched)
        if nudged is None and NUDGES and elapsed >= secs / 2 and 'save' in NUDGES and not vitals(0).get('dead'):
            asked = log(0).count('STORY test: asked'); ds(0, 'cmd', 'puppet.story', 'save', '1')
            nudged = dict(what='save', at_s=round(elapsed), answered=bool(until(lambda: log(0).count('STORY test: asked') > asked, 30, 2)))
        if elapsed >= secs:
            return events, nudged
        time.sleep(5)


def finish_action(aid, obs, mark, ev_mark, window):
    """The window, then everything the action leaves: posts, the crate, the server's own note of missions, s1."""
    obs['window_s'] = window
    obs['events'], obs['nudge'] = watch(window, mark)
    watched, others = calls_since(mark)
    obs['posted'] = any(w['call'] == 'addMissions' for w in watched)
    obs['posts_any_mission_or_baggage_call'] = bool(watched)
    obs['calls'] = watched[:12]
    obs['other_calls'] = others
    obs['server_missions'] = server_lost_lines(ev_mark)
    obs['crate_after'] = crate_view(0)
    if watched and COPIES == 2:
        obs['s1'] = s1_asks()
        state['handed'] |= set(obs['s1'].get('handed') or [])
    OBS[aid] = obs
    print('lostsource %s: posted=%s calls=%d' % (aid, obs['posted'], len(watched)), file=sys.stderr, flush=True)


def selected(aid):
    if aid not in ACTIONS:
        live.skip('action_' + aid, 'not in LOSTSOURCE_ACTIONS (%s)' % ','.join(ACTIONS))
        return False
    return True


def begin(aid, desc, carry=True):
    obs = dict(action=aid, what=desc)
    back_to_start()
    mark, ev_mark = trace_lines(), events_size()
    obs['crate'] = make_crate(carry)
    obs['crate_at_start'] = crate_view(0)
    return obs, mark, ev_mark


def attempt(aid, desc, do, carry=True, window=None):
    """One action, any failure inside it recorded for it and the run goes on while both games live."""
    obs = dict(action=aid, what=desc)
    try:
        obs, mark, ev_mark = begin(aid, desc, carry)
        if not obs['crate'].get('made') or (carry and not obs['crate'].get('carried')):
            obs['result'] = 'no crate to test with (created %s, carried %s)' % (obs['crate'].get('made'), obs['crate'].get('carried'))
            OBS[aid] = obs
            return
        remaining = do(obs)
        finish_action(aid, obs, mark, ev_mark, remaining if remaining else (window or WINDOW_S))
    except Exception:
        obs['error'] = traceback.format_exc()[-500:]
        OBS[aid] = obs
    live.require('alive_after_' + aid, live.alive())


# -- actions -------------------------------------------------------------------------------------------------------------
def stage_far():
    if not selected('A'):
        return
    def do(obs):
        obs['setdown'] = 'created on the ground at the start (not a player set-down)' if not SETDOWN_PAD else live.pad_done(0, SETDOWN_PAD, timeout=90)
        obs['goto_far'] = goto(0, FAR)
    attempt('A', 'crate on the ground at the start, s0 teleports 1.4 km away', do, carry=bool(SETDOWN_PAD))


def stage_reload():
    if not selected('B'):
        return
    def do(obs):
        obs['goto_far'] = goto(0, FAR)
        asked = log(0).count('STORY test: asked'); ds(0, 'cmd', 'puppet.story', 'save', '1')
        obs['saved'] = bool(until(lambda: log(0).count('STORY test: asked') > asked, 30, 2)); time.sleep(20)
        mark = len(log(0)); ds(0, 'keys', *PAUSE_TO_TITLE)
        obs['left_the_world'] = bool(until(lambda: 'POSE unavailable' in log(0)[mark:], 60))
        time.sleep(12); ds(0, 'cmd', 'puppet.ride', 'continue')
        obs['in_world_again'] = bool(until(lambda: 'AUTO in game' in log(0)[mark:], 240))
        time.sleep(10)
        # the records are renumbered by a load: what is new is judged by item and place, not by the earlier index
        state['start_records'] = set()
    attempt('B', 'crate on the ground at the start, s0 goes far, saves, returns to the title and continues', do, carry=False)


def stage_water():
    if not selected('C'):
        return
    if not WATER:
        live.skip('water_place', 'no deep river point of ep3-28h is known to the kit (LOSTSOURCE_WATER=x,y,z names one)')
        OBS['C'] = dict(action='C', result='skipped: no river place known; set LOSTSOURCE_WATER=x,y,z')
        return
    lying = os.environ.get('LOSTSOURCE_WATER_MODE', 'carry') == 'lying'
    def do(obs):
        obs['goto_water'] = goto(0, WATER)
        if lying:
            obs['crate_in_water'] = make_crate(False)
        ds(0, 'keys', 'hold:W:5000', 'wait:3000'); time.sleep(5)
        obs['after_wade'] = crate_view(0)
    attempt('C', 'crate %s deep water' % ('made in' if lying else 'carried into'), do, carry=not lying)


def fall(obs, metres, label):
    here = until(lambda: position(0), 15, 1)
    if here is None:
        obs['result'] = 'porter position unknown'
        return
    obs['fall_place'] = [round(p, 1) for p in here]
    ds(0, 'cmd', 'puppet.ride', 'place', str(here[0]), str(here[1]), str(here[2] + metres), '0')
    obs['%s_metres' % label] = metres
    died = until(lambda: vitals(0).get('dead'), 90 if metres >= 60 else 40, 1)
    obs['died'] = bool(died)
    time.sleep(10)   # the porter's state routine and what it uploads
    obs['at_death'] = crate_view(0)
    if died:
        ds(0, 'pad', *REVIVE_PAD)
        obs['respawned'] = bool(until(lambda: not vitals(0).get('dead') and in_world(live.ui(0)), 180, 3))
        time.sleep(10)


def stage_fall_low():
    if selected('D1'):
        attempt('D1', 'fall of %g m while carrying' % FALL_LOW_M, lambda obs: fall(obs, FALL_LOW_M, 'fall'), window=max(60, WINDOW_S - 60))


def stage_fall_high():
    if selected('D2'):
        attempt('D2', 'fall of %g m while carrying (ledgerdeath: crate gone)' % FALL_HIGH_M, lambda obs: fall(obs, FALL_HIGH_M, 'fall'), window=max(60, WINDOW_S - 60))


def stage_fall_down():
    if selected('D3'):
        attempt('D3', 'crate set down beside s0, then the %g m fall' % FALL_HIGH_M, lambda obs: fall(obs, FALL_HIGH_M, 'fall'), carry=False, window=max(60, WINDOW_S - 60))


CRATER = r'^VOIDOUT crater (\d+) at (-?\d+),(-?\d+),(-?\d+) r (\S+) area (\d+)'


def craters(slot):
    mark = len(log(slot)); ds(slot, 'cmd', 'puppet.cargo', 'voidout', '0')
    until(lambda: re.search(r'^VOIDOUT test: ', log(slot)[mark:], re.M), 20)
    return [tuple(float(v) for v in m) for m in re.findall(CRATER, log(slot)[mark:], re.M)]


def stage_voidout():
    if not selected('E'):
        return
    def do(obs):
        place(0, START[0], START[1], 0); time.sleep(5)   # facing east: the crater 70 m ahead is at x + 70
        before = craters(0)
        ds(0, 'cmd', 'puppet.cargo', 'voidout', '60'); time.sleep(5)
        after = craters(0)
        new = [c for c in after if c not in before]
        obs['craters_before'], obs['craters_after'], obs['new_crater'] = before, after, new
        if not new:
            obs['result'] = 'the test crater was not added'
            return
        cx, cy, cz = new[0][1], new[0][2], new[0][3]
        ok, answers = goto(0, (cx, cy, cz))
        obs['goto_crater'] = [ok, answers, [cx, cy, cz]]
        obs['porter_in_crater'] = position(0)
        time.sleep(5)
    attempt('E', 'test voidout crater (60 m, 70 m ahead) with the crate on the back, s0 taken into its middle', do)


def stage_vehicle():
    if not selected('F'):
        return
    def walk(points, tol='0.9'):
        out = []
        for x, y, face in points:
            w = subprocess.run(['python3', '-B', str(live.tools / 'walkto.py'), '0', runtime.active[0], x, y, tol] + ([face] if face else []),
                               capture_output=True, text=True, timeout=240)
            out.append(w.stdout.strip()[-100:])
        return out
    def rides():
        return re.findall(r'RIDE local kind=(\d) vehicle=(0x[0-9a-f]+)', log(0))
    def do(obs):
        for _ in range(3):   # groupload_smoke's: into the garage, into the truck, out onto the plaza
            obs.setdefault('walk', []).extend(walk(GARAGE))
            ds(0, 'keys', 'tap:7C', 'wait:300', 'tap:F:250', 'wait:3000')
            if until(lambda: (lambda r: r and r[-1][0] == '2')(rides()), 12):
                break
        obs['in_truck'] = (lambda r: bool(r) and r[-1][0] == '2')(rides())
        ds(0, 'keys', 'tap:7C', 'wait:300', 'hold:W:6000', 'wait:4000')
        ds(0, 'keys', 'tap:7C', 'wait:200', 'hold:S:1500', 'wait:2000')
        for _ in range(3):
            ds(0, 'keys', 'tap:7C', 'wait:300', 'tap:F:300', 'wait:6000')
            if re.findall(r'RIDE local kind=(\d)', log(0))[-1:] == ['0']:
                break
        obs['load_pad'] = live.pad_done(0, LOAD_PAD, timeout=90)
        obs['crate_on_truck'] = crate_view(0)
        obs['goto_far'] = goto(0, FAR)
    attempt('F', 'crate loaded onto s0\'s truck, s0 on foot 1.4 km away (unverified recipe)', do)


# -- stages ------------------------------------------------------------------------------------------------------------
def stage_setup():
    live.require('signed_in', until(lambda: all(re.search(r'ONLINE login task state \d+ step 7', log(s)) for s in live.slots), 180, 3))
    live.require('ledger_state_as_asked', until(lambda: all(('CASES on:' in log(s)) == LEDGER for s in live.slots), 60) or not LEDGER)
    report['case_ledger'] = LEDGER
    report['actions_selected'] = ACTIONS
    report['window_s'], report['nudge'] = WINDOW_S, NUDGES
    report['find_missions_seen_at_start'] = len([1 for _, n, _, _ in parsed_trace() if n == 'findMissions'])
    if COPIES == 2:
        place(1, START_S1[0], START_S1[1], 0)
    place(0, START[0], START[1], 180); time.sleep(12)
    state['handed'] = set(s1_handed())
    report['handed_at_start'] = sorted(state['handed'])


def stage_idle():
    """The control: the calls the games make with nothing done (their start-up uploads, the 600 s asks)."""
    mark = trace_lines()
    time.sleep(IDLE_S)
    watched, others = calls_since(mark)
    report['idle'] = dict(seconds=IDLE_S, watched_calls=watched[:8], other_calls=others)


def stage_clean():
    check('alive', live.alive())
    launches = runtime.started or [(s, runtime.active[s]) for s in live.slots]
    check('no_crash_records', all(runtime.no_faults(s, launches) for s in live.slots))
    watched, others = calls_since(0)
    report['trace_totals'] = dict(watched={n: len([w for w in watched if w['call'] == n]) for n in WATCHED}, others=others)
    report['server_missions_all'] = server_lost_lines()
    report['verdict_table'] = {a: dict(posted=OBS.get(a, {}).get('posted'), any_mission_or_baggage_call=OBS.get(a, {}).get('posts_any_mission_or_baggage_call'),
                                       crate_records_after=(OBS.get(a, {}).get('crate_after') or {}).get('new_records'),
                                       result=OBS.get(a, {}).get('result') or OBS.get(a, {}).get('error')) for a in ALL_ACTIONS if a in OBS}
    report['posted_by_action'] = {a: bool(OBS[a].get('posted')) for a in OBS if 'posted' in OBS[a]}


try:
    live.setup(configure, ('--policy-set', 'cargo=on'))
    live.run_stages([('setup', stage_setup), ('idle', stage_idle), ('A', stage_far), ('B', stage_reload), ('C', stage_water), ('D1', stage_fall_low),
                     ('D2', stage_fall_high), ('D3', stage_fall_down), ('E', stage_voidout), ('F', stage_vehicle), ('clean', stage_clean)])
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
