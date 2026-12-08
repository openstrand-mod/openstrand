#!/usr/bin/env python3
"""Other players on the game's map (player_map): the server's list, the game's map taking it, the crowd, the moves.

Two group-play copies on the loopback openstrand-server (friends rules: `map` on), ep3-28h, plus stand-in players
(coop-swarm, broadcast, ids 5001..) that make the crowd. Asserted from state: the server's `GET /coop/map` answer (who
is listed, nearest first, at the porter's own place read from game memory), the mod's `MAP open:` line and its
mod_status `player_map` counters (the game's map list took exactly the listed others, none refused), the place following
a real move, a stand-in walking, and a harmless Enter on the map. Usage: playermap_smoke.py TAG [--dry|--plan].
Environment: PLAYERMAP_CROWD (default 6) stand-ins; 130 or more also proves the server's nearest-128 cap.

Authored game-free; first live run pending. Documented assumptions (not confirmable from code alone):
 - mod_status `player_map` has `on`, `reads`, `shown`, `updates`, `taken`, `refused` (mod/mod.cpp) and the log line
   `MAP open: updates U taken T refused R map area A mode M porter area P server on K players N` (mod_runtime_events.cpp).
 - Tab opens the game's map from play (mappins_smoke does the same); Enter on an icon and Esc close it harmlessly.
 - A coop-swarm player appears in the server's map list under its relay id (5001..) in the area given with --area, and its
   core-axes centre (x, y up, z) is listed in game axes (x, y, z up) like a real porter's; its name ("Sam N") is only
   recorded, not judged (optional check).
 - vehicles2_read.py `rider` reports the porter's place in the same game axes the server list uses.
 - A friends-rules server (identity none) lists the asking player too; the mod drops its own id, so the game's `shown`
   is the list less its own entry.
Not proven here: the label under the map cursor (game text, no reader), three or more real games, `map` off (server tests).
"""
from feature_smoke import entry
entry('playermap', __doc__, __file__)
import math
import os
import re
import shutil
import subprocess
import time
import traceback
from pathlib import Path
from group_live import Live, until, in_world
live = Live('playermap', __import__('sys').argv[1], 48002)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log
CROWD = int(os.environ.get('PLAYERMAP_CROWD', '6'))
FIRST_ID, LIST_MAX = 5001, 128
OPEN = r'^MAP open: updates (\d+) taken (\d+) refused (\d+) map area (\d+) mode \d+ porter area (\d+) server on (\d) players (\d+)$'

def configure(c, slot):
    c.update(player_map=True)

def winpath(path):
    __import__('kitenv')   # puts dsconfig on the path
    return __import__('dsconfig').win(path)

def pos(slot):
    return runtime.reader(slot, 'vehicles2_read.py', 'rider')['pos']

def status(slot):
    return runtime.reader(slot, 'group_play_read.py', 'status', f"{runtime.run(slot)['created']:x}")['status']['player_map']

def listing(slot, at, area):
    return live.http('GET', f'/coop/map?x={at[0]:.1f}&y={at[1]:.1f}&area={area}', token=live.tokens[slot], header='X-Coop-Token')

def opened(slot):
    found = re.findall(OPEN, log(slot), re.M)
    return [int(v) for v in found[-1]] if found else None

def open_map(slot, before):
    ds(slot, 'pad', 'key TAB 300', 'wait 300')
    return until(lambda: (lambda v: v if v and (not before or v[0] > before[0]) else None)(opened(slot)), 25)

def close_map(slot):
    ds(slot, 'pad', 'key ESC 120', 'wait 300', 'key ESC 120', 'wait 300')

crowd, stop = None, None
try:
    live.setup(configure)
    for slot in (0, 1):
        live.require(f'in_play_s{slot}', live.wait_ui(slot, in_world, 30), essential=False)
        live.require(f'map_on_s{slot}', until(lambda: re.search(r'^MAP on$', log(slot), re.M), 90))
        ds(slot, 'cmd', 'puppet.ride', 'on')
    area = (re.findall(r'^MAP area (\d+)$', log(0), re.M) or ['0'])[-1]
    live.require('map_area_known', area != '0', essential=False)
    report['area'] = area
    here, there = pos(0), pos(1)
    report['porters'] = dict(s0=here, s1=there)
    # The crowd: stand-ins 150 m east of s0, walking a circle of 30 m (core axes for the swarm: x, y up, z).
    exe, stop = live.run / 'coop-swarm.exe', live.run / 'crowd.stop'
    shutil.copy(live.mod / 'mod/build/coop-swarm.exe', exe)
    crowd = subprocess.Popen(['./coop-swarm.exe', '--relay', f'127.0.0.1:{live.relay}', '--key', live.key, '--mode', 'broadcast', '--count', str(CROWD),
        '--centre', f'{here[0] + 150:.1f}', f'{here[2]:.1f}', f'{here[1]:.1f}', '--radius', '30', '--speed', '2', '--area', area,
        '--first-id', str(FIRST_ID), '--seconds', '1500', '--stop', winpath(stop)], cwd=live.run, stdin=subprocess.DEVNULL,
        stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT, start_new_session=True)
    ids = {str(FIRST_ID + i) for i in range(CROWD)}
    def everyone():
        got = listing(0, here, area)
        names = {p['id'] for p in got.get('players', [])}
        everybody = ids <= names or len(names) == LIST_MAX   # beyond the cap only the nearest 128 are listed
        return got if got.get('on') and '202' in names and everybody else None
    seen = live.require('crowd_listed_by_server', until(everyone, 60, 2))
    players = seen['players']
    report['server_list'] = [dict(id=p['id'], name=p.get('name'), at=[p['x'], p['y'], p['z']]) for p in players[:12]]
    listed = {p['id']: p for p in players}
    check('map_lists_other_porter', listed['202'].get('name') == 'Visiting Sam')
    check('map_place_matches_porter', math.hypot(listed['202']['x'] - there[0], listed['202']['y'] - there[1]) <= 6)
    gaps = [math.hypot(p['x'] - here[0], p['y'] - here[1]) for p in players]
    check('map_nearest_first', gaps == sorted(gaps))
    check('map_nearest_other_is_porter', [p['id'] for p in players if p['id'] != '201'][0] == '202')
    if 2 + CROWD > LIST_MAX:
        check('map_list_capped_at_128', len(players) == LIST_MAX)
    else:
        live.skip('map_list_capped_at_128', f'the crowd is {CROWD}; PLAYERMAP_CROWD=130 or more shows the nearest-128 cap')
    live.optional('crowd_names_recorded', all(str(listed[i].get('name', '')).startswith('Sam ') for i in ids if i in listed))
    # The game's own map takes the list: all others, none refused, on the porter's own area.
    others = len([i for i in listed if i != '201'])
    before = [opened(s) for s in (0, 1)]
    for slot in (0, 1):
        got = open_map(slot, before[slot])
        report[f'map_open_s{slot}'] = got
        check(f'map_open_logged_s{slot}', bool(got))
        check(f'map_takes_icons_s{slot}', bool(got) and got[1] > 0 and got[2] == 0 and got[5] == 1)
        check(f'map_area_matches_porter_s{slot}', bool(got) and got[3] == got[4])
        state = status(slot)
        report[f'player_map_s{slot}'] = state
        check(f'game_shows_listed_others_s{slot}', state['on'] and state['reads'] > 0 and state['shown'] == min(LIST_MAX, others) and state['refused'] == 0)
    # Enter on whatever the cursor is on must not move the porter or break the map.
    stood = pos(0)
    ds(0, 'pad', 'key ENTER 120', 'wait 1500')
    close_map(0)
    close_map(1)   # an open map is a game event: s1's goto below is refused while it is open (RIDE goto refused)
    time.sleep(2)
    check('select_icon_harmless', math.dist(stood, pos(0)) < 3 and 'MAP unavailable' not in log(0) and live.alive((0,)))
    # A real move: s1 walks 60 m; the server's place, then the game's reads, follow.
    reads = status(0)['reads']
    target = (there[0] + 60, there[1], there[2])
    ds(1, 'cmd', 'puppet.ride', 'goto', f'{target[0]:.1f}', f'{target[1]:.1f}', f'{target[2]:.1f}')
    def moved():
        got = {p['id']: p for p in listing(0, here, area).get('players', [])}.get('202')
        return got if got and math.hypot(got['x'] - target[0], got['y'] - target[1]) <= 10 else None
    now = live.require('map_place_follows_move', until(moved, 60, 2))
    report['moved_to'] = [now['x'], now['y'], now['z']]
    check('map_place_follows_real_position', math.hypot(now['x'] - pos(1)[0], now['y'] - pos(1)[1]) <= 10)
    check('map_reads_continue', until(lambda: status(0)['reads'] > reads, 20, 2))
    # A stand-in keeps walking: its listed place changes.
    first = {p['id']: (p['x'], p['y']) for p in listing(0, here, area)['players']}
    time.sleep(10)
    second = {p['id']: (p['x'], p['y']) for p in listing(0, here, area)['players']}
    check('crowd_places_follow', any(math.dist(first[i], second[i]) >= 5 for i in ids if i in first and i in second))
    live.skip('map_label_is_player_name', 'the text under the map cursor is game memory with no reader here')
    live.skip('three_real_games', 'only two real games run here; the crowd is stand-ins')
    live.skip('map_off_hides_players', 'needs a second server run with --policy-set map=off; the server tests cover it')
    check('alive', live.alive())
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    if stop:
        try: stop.write_text('stop')
        except OSError: pass
    runtime.cleanup(mods, originals, check)
    live.finish()
