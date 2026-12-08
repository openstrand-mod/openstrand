#!/usr/bin/env python3
"""Loading a carried case onto another player's truck (group_load, H), made once on a real carrier.

Two group-play copies (group_live.Live, ep3-28h, signed in; group_load, group_handover, others_vehicles on both).
Recipes that ran live: the visitor (s1) gets an ordinary crate as the handover smoke's host does (the kit's create of a
Resins record 2 m behind him at 1058,410, then the game's own E pick-up); the host (s0) walks into the Lake Knot garage,
gets into the truck and drives it out (as the vehicles smoke does). Then:
 1 s1 shows the host's truck (`RIDE partner vehicle made kind=2 entity=E`, read still from s1's memory);
 2 s1 goes beside it (2.8 m to its right: within the 1.5 m LOAD reach of its 3 m wide outline) and presses H;
 3 s1 logs `LOAD offer REF item HASH (record N) onto 201's vehicle`, then `LOAD ...: removed, released`;
 4 s0 logs `LOAD accept ...`, `LOAD ID: made as record N, received` once and `LOAD ID: record N is on carrier C`
   (the record read back on the carrier: README "Loading cargo onto another player's vehicle");
 5 memory: s1 carries one Resins case fewer; status group_load: s1 offered and handed 1, s0 loaded 1, beside 0.
Usage: dskit smoke groupload TAG [--dry|--plan].
"""
from feature_smoke import entry
entry('groupload', __doc__, __file__)
import math
import re
import subprocess
import time
import traceback
from group_live import Live, until
import vehicles2_read as geo

live = Live('groupload', __import__('sys').argv[1], 47993)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log
RESINS = 0x0782598d
TRUCK = 0x3e26790   # the truck class (vehicles2)
GARAGE = [('1061.5', '423.5', None), ('1061.5', '417.5', None), ('1055.2', '418.5', None), ('1055.2', '418.5', '35')]


def configure(c, slot):
    c.update(group_load=True, group_handover=True, others_vehicles=True)


def carried(slot):
    try: return {int(k): v for k, v in runtime.reader(slot, 'groupstate.py', 'carry').items()}
    except Exception: return {}


def status(slot):
    r = runtime.run(slot)
    return runtime.reader(slot, 'group_play_read.py', 'status', f"{r['created']:x}")['status']


def walk(slot, points):
    out = []
    for x, y, face in points:
        w = subprocess.run(['python3', '-B', str(live.tools / 'walkto.py'), str(slot), runtime.active[slot], x, y, '0.9'] + ([face] if face else []),
                           capture_output=True, text=True, timeout=240)
        out.append(w.stdout.strip()[-100:])
    return out


def rides(slot): return re.findall(r'RIDE local kind=(\d) vehicle=(0x[0-9a-f]+)', log(slot))


def still(slot, entity, secs=15):
    last = [None]
    def same():
        p = runtime.reader(slot, 'vehicles2_read.py', 'rider', entity)['entities'].get(entity)
        p = p if p and 'pos' in p else None; prev = last[0]; last[0] = p
        return p if p and prev and math.dist(p['pos'], prev['pos']) < 0.05 else None
    return until(same, secs, 1) or last[0]


try:
    live.setup(configure)
    check('load_on', bool(until(lambda: all('LOAD on' in log(s) for s in (0, 1)), 60)))
    # 1. The visitor's crate (the handover smoke's recipe, on s1); the host stands off the crate's spot.
    ds(0, 'cmd', 'puppet.ride', 'place', '1052.25', '410.97', '143.63', '291.1')
    ds(1, 'cmd', 'puppet.ride', 'place', '1058', '410', '143.63', '180'); time.sleep(10)
    ds(1, 'cmd', 'puppet.cargo', 'create', str(RESINS))
    check('visitor_crate_made', bool(until(lambda: 'CARGO create id=' in log(1), 20))); time.sleep(4)
    got = False
    for x, y, h in (('1059.10', '410', '0'), ('1060.90', '410', '180'), ('1060', '409.10', '90'), ('1060', '410.90', '270')):
        ds(1, 'cmd', 'puppet.ride', 'place', x, y, '143.63', h); time.sleep(3)
        ds(1, 'pad', 'tap C', 'wait 1500', 'tap C', 'wait 2500', 'tap E 200', 'wait 3000')
        if until(lambda: RESINS in carried(1), 8, 2): got = True; break
    live.require('visitor_carries_crate', got)
    before = carried(1); report['visitor_carried_before'] = {hex(k): v for k, v in before.items()}
    # 2. The host drives the garage truck out (vehicles2).
    for attempt in range(3):
        report.setdefault('walk0', []).extend(walk(0, GARAGE))
        ds(0, 'keys', 'tap:7C', 'wait:300', 'tap:F:250', 'wait:3000')
        if until(lambda: (lambda r: r and r[-1][0] == '2')(rides(0)), 12): break
    live.require('host_in_truck', (lambda r: bool(r) and r[-1][0] == '2')(rides(0)))
    ds(0, 'keys', 'tap:7C', 'wait:300', 'hold:W:6000', 'wait:4000')
    made = until(lambda: re.search(r'RIDE partner vehicle made kind=2 entity=(0x[0-9a-f]+)', log(1)), 30)
    live.require('visitor_shows_truck', made)
    truck = still(1, made.group(1)); live.require('shown_truck_read', truck)
    report['truck_at'] = truck['pos']; check('shown_truck_class', truck.get('vt') == TRUCK)
    # 3. Beside its right side, then H.
    ds(1, 'cmd', 'puppet.ride', 'on'); time.sleep(3)
    # after a fixed 5 s the visitor was not within LOAD reach (H fell through to the hand-over: 'nobody within
    # reach'). Wait for the goto to finish and try closer to the side each time.
    marks = [len(log(s)) for s in (0, 1)]
    offered = None; report['load_tries'] = []
    for side in (2.8, 2.3, 1.9):
        beside = geo.point(truck, side, 0, 1)
        goto_mark = len(log(1))
        # goto snaps to the ground found above the truck (14 m up: the truck was still in the garage ramp) and LOAD
        # reaches 2.5 m in height; place is exact (1 m up, dropping onto the ramp), facing the truck.
        r = geo.as_pose(truck)['rot']; heading = math.degrees(math.atan2(-r[1], -r[0]))
        ds(1, 'cmd', 'puppet.ride', 'place', *[f'{v:.2f}' for v in beside], f'{heading:.1f}')
        arrived = bool(until(lambda: 'RIDE place done' in log(1)[goto_mark:], 25, .5)); time.sleep(3)
        me = runtime.reader(1, 'vehicles2_read.py', 'rider')
        height_gap = abs(me['pos'][2] - truck['pos'][2]) if me and 'pos' in me else None
        check('visitor_at_truck_height', height_gap is not None and height_gap < 2.0)
        ds(1, 'pad', 'key H 250', 'wait 500')
        offered = until(lambda: re.search(r"LOAD offer \S+ item (\d+) \(record (\d+)\) onto (?:201|0*c9)'s vehicle", log(1)[marks[1]:]), 8, .5)
        report['load_tries'].append({'side_m': side, 'arrived': arrived, 'height_gap_m': height_gap, 'offered': bool(offered),
                                     'handover_fallthrough': 'HANDOVER nothing offered' in log(1)[goto_mark:]})
        if offered: break
    live.require('load_offered', offered)
    check('offer_is_resins', int(offered.group(1)) == RESINS)
    loaded = until(lambda: re.search(r'LOAD (\S+): record (\d+) is on carrier (\d+)', log(0)[marks[0]:]), 60, 1)
    report['load_lines'] = [[l for l in log(s)[marks[s]:].splitlines() if l.startswith('LOAD')][-12:] for s in (0, 1)]
    check('accepted_by_owner', re.search(r'LOAD accept \S+ from Visiting Sam onto vehicle', log(0)[marks[0]:]))
    check('released_by_giver', re.search(r'LOAD \S+: removed, released', log(1)[marks[1]:]))
    live.require('loaded_on_owner_carrier', loaded)
    time.sleep(5)
    check('made_once', len(re.findall(rf'LOAD {re.escape(loaded.group(1))}: made as record \d+, received', log(0)[marks[0]:])) == 1)
    after = carried(1); report['visitor_carried_after'] = {hex(k): v for k, v in after.items()}
    check('visitor_lost_one', after.get(RESINS, 0) == before.get(RESINS, 0) - 1)
    states = [status(s).get('group_load', {}) for s in (0, 1)]; report['group_load'] = states
    check('status_counts', states[1].get('offered') == 1 and states[1].get('handed') == 1 and
          states[0].get('loaded') == 1 and states[0].get('beside') == 0)
    check('alive', live.alive())
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
