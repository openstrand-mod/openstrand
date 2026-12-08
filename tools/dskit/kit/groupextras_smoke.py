#!/usr/bin/env python3
"""Optional group substeps: quick chat, aimed ping, carry, board, colour roster and loading a vehicle.

Usage: groupextras_smoke.py TAG [--dry|--plan].
See README's group feature batch for PASS conditions and first-run assumptions.
"""
from feature_smoke import entry
entry('groupextras', __doc__, __file__)
import re
import time
import traceback
from group_live import Live, until, level_key
import math
import vehicles2_read as geometry
live = Live('groupextras', __import__('sys').argv[1], 47989)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log

def configure(c, slot):
    c.update(chat=True, quick_chat=True, group_pings=True, group_carry=True, group_board=True,
        player_colours=True, group_handover=True, group_load=True, others_vehicles=True, others_carts=True)

try:
    live.setup(configure)
    # Every optional action has a measured precondition. Once exercised a failed
    # assertion is a failure, never converted into a skip.
    if until(lambda: 'QUICKCHAT on:' in log(0), 30):
        mark = len(log(1))
        ds(0, 'pad', 'tap C', 'wait 500', 'tap C', 'key X 600', 'key X+1 200', 'wait 1000')
        got = until(lambda: 'QUICKCHAT from Host Sam: Ready' in log(1)[mark:], 20, .5)
        # The receiver shows the line on the sender's name tag for 5 s (quickchat.h BubbleMs), never in the game's info
        # log: sent and received `Ready` but failed on an info-log line. Read both copies' mod_status counters.
        state = [runtime.reader(s, 'group_play_read.py', 'status', f"{runtime.run(s)['created']:x}")['status']['quick_chat']
                 for s in (0, 1)]
        report['quick_chat_state'] = state
        live.optional('quick_chat', bool(got) and 'QUICKCHAT sent: Ready' in log(0) and
            state[0]['signals_sent'] >= 1 and state[1]['signals_shown'] >= 1)
    else: live.skip('quick_chat', 'QUICKCHAT ready line absent')
    if 'PINGS on' in log(0):
        mark0, mark1 = len(log(0)), len(log(1))
        ds(0, 'pad', 'key B 700', 'wait 1000')
        sent = until(lambda: re.search(r'PING sent at ([-\d.]+),([-\d.]+),([-\d.]+) \(aimed: camera row', log(0)[mark0:]), 15)
        got = until(lambda: re.search(r'PING from Host Sam at ([-\d.]+),([-\d.]+),([-\d.]+)', log(1)[mark1:]), 15)
        info = runtime.reader(1, 'groupstate.py', 'info')
        live.optional('aimed_ping', bool(sent) and bool(got) and
            all(abs(float(a) - float(b)) < .2 for a, b in zip(sent.groups(), got.groups())) and
            any('Host Sam pinged' in s for s in info))
        report['aimed_sent'] = [line for line in log(0)[mark0:].splitlines() if line.startswith('PING sent')]
    else: live.skip('aimed_ping', 'PINGS ready line absent')
    # No forced death/capture: this optional step runs only when the baseline
    # actually leaves a porter down/caught. Read the game's own vitals first.
    vitals = runtime.reader(1, 'groupstate.py', 'vitals')
    if (vitals['dead'] or vitals['caught']) and 'CARRY hold ready' in log(1):
        carrier = runtime.reader(0, 'vehicles2_read.py', 'rider')
        place = geometry.point(carrier, 0, -0.35, 0.25)
        ds(1, 'cmd', 'puppet.ride', 'place', *map(str, geometry.point(carrier, 1.5, 0, 0)), '0')
        mark0, mark1 = len(log(0)), len(log(1))
        ds(0, 'pad', 'key H 250', 'wait 500')
        carrying = until(lambda: 'CARRY carrying 202' in log(0)[mark0:] and 'CARRY carried by 201' in log(1)[mark1:], 15)
        rider = until(lambda: (lambda r: r if r['mover_state'] == 2 else None)(runtime.reader(1, 'vehicles2_read.py', 'rider')), 10)
        live.optional('carry_player', bool(carrying) and bool(rider) and math.dist(rider['pos'], place) < .6)
        ds(0, 'pad', 'key H 250', 'wait 1500')
        live.optional('carry_released', until(lambda: runtime.reader(1, 'vehicles2_read.py', 'rider')['mover_state'] == 0, 15))
    else: live.skip('carry_player', 'no down/caught porter here: the groupcarry smoke catches one (GroupRun.catch) and carries him')
    # Delivery board: ep3-28h has no order in progress, so a stand-in player posts one through the server's board API
    # with his own notice token, exactly as a game's board worker POSTs (world README "Delivery board"). Each game's
    # board GET (every 10 s, its notice token) must be answered with it: the trace keeps each answer, whose `self` is
    # the asking player. The stand-in's GETs keep his row alive (60 s without one removes it).
    live.http('GET', '/k/boardsam/auth/ds?provider=steam&display_name=Board%20Sam&code=00')
    btoken = live.http('POST', '/coop/notice-token', {'player': 'boardsam'}).get('token', '')
    order = {'id': 'b0a4d', 'number': 4242, 'destination': 'terminal 226', 'cargo': 2, 'weight': 'M', 'premium': False, 'grade': 'unknown'}
    report['board_post'] = live.http('POST', '/coop/board', {'orders': [order]}, token=btoken, header='X-Coop-Token')
    def board_answers():
        seen = set()
        for line in live.trace().splitlines():
            if ' GET ' in line and '/coop/board' in line and ' -> 200 ' in line and '"b0a4d"' in line:
                seen.update(i for i in (0, 1) if re.search(r'"self":\s*"?' + re.escape(str(live.ids[i])) + r'\b', line))
        live.http('GET', '/coop/board', token=btoken, header='X-Coop-Token')   # keeps the stand-in's row alive
        return seen if seen == {0, 1} else None
    games = until(board_answers, 35, 5)
    other = live.http('GET', '/coop/board', token=live.tokens[1], header='X-Coop-Token')
    report['board_seen_by_s1'] = [p for p in other.get('players', []) if p.get('orders')]
    live.optional('delivery_board', other.get('on') and any(o.get('id') == 'b0a4d' and o.get('number') == 4242
                  for p in other.get('players', []) for o in p.get('orders', [])) and bool(games))
    report['board_fetched_by_games'] = sorted(games or [])
    def rosters():
        rows = [re.findall(r'^COLOURS 2 players: (.*)$', log(s), re.M) for s in (0, 1)]
        return rows if all(rows) else None
    rows = until(rosters, 25)
    if rows:
        live.optional('player_colours', rows[0][-1] == rows[1][-1] and
            all(str(i) + '=' in rows[0][-1] for i in (201, 202)))
        report['colour_roster'] = rows[0][-1]  # native tint rendering remains unimplemented
    else: live.skip('player_colours', 'no two-player COLOURS roster received')
    # With a real vehicle and ordinary carried crate already available, H routes
    # to LOAD. Do not fabricate a vehicle or force a multi-menu preparation here.
    vehicle = re.findall(r'RIDE partner vehicle made kind=([12]) entity=(0x[0-9a-f]+)', log(0))
    cargo = runtime.reader(0, 'groupstate.py', 'carry')
    resins = str(0x0782598d)
    if vehicle and cargo.get(resins, 0) and 'LOAD on:' in log(0):
        kind, entity = vehicle[-1]
        snapshot = runtime.reader(0, 'vehicles2_read.py', 'rider', entity)
        pose = snapshot['entities'][entity]
        if 'error' in pose:
            live.skip('load_vehicle', 'last shown vehicle no longer has a readable entity')
        else:
            # Stand beside its outline, within LOAD's 1.5 m reach and outside
            # the cab. The display's transform is process state, not a guessed map point.
            side = 1.8 if kind == '2' else .8
            ds(0, 'cmd', 'puppet.ride', 'place', *map(str, geometry.point(pose, side, 0, .2)), '0')
            time.sleep(2)
            mark0, mark1 = len(log(0)), len(log(1))
            ds(0, 'pad', 'key H 250', 'wait 500')
            offered = until(lambda: re.search(r'LOAD offer \w+ item (\d+) \(record (\d+)\)', log(0)[mark0:]), 15)
            loaded = until(lambda: re.search(r'LOAD (h\w+): record (\d+) is on carrier (\d+)', log(1)[mark1:]), 30)
            live.optional('load_vehicle', bool(offered) and bool(loaded))
            report['load_readback'] = loaded.group(0) if loaded else None
            if loaded and offered:
                time.sleep(5)
                made = re.findall(rf'LOAD {loaded[1]}: made as record (\d+), received', log(1)[mark1:])
                remaining = runtime.reader(0, 'groupstate.py', 'carry')
                live.optional('load_once', len(made) == 1 and remaining.get(offered[1], 0) == cargo.get(offered[1], 0) - 1)
    else: live.skip('load_vehicle', 'no shown other-player vehicle plus carried crate here: the groupload smoke prepares both')
    check('alive', live.alive())
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
