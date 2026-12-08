#!/usr/bin/env python3
"""Far players as HUD markers (player_hud, needs player_map): a listed player not drawn as a body gets one, until he is.

Two group-play copies on the loopback openstrand-server (friends rules: `map` on), ep3-28h. s0 stands at the Lake Knot
terminal with s1 beside him (both bodies drawn), then s1 goes to the camp at 1385.8,247.3 (about 370 m), then 60 m on, then
back beside s0. Asserted from the mod's `HUD markers:` lines (marker count, bodies drawn, the game's HUD records added),
the server's map list at the other's real place (read from game memory), and the optional far-name label. Usage:
playerhud_smoke.py TAG [--dry|--plan].

Authored game-free; first live run pending. Documented assumptions (not confirmable from code alone):
 - `HUD markers: N far players (D drawn as bodies), HUD frames F records added A kept K icon I restyled R names X` is written
   at most every 10 s while the HUD runs (mod_runtime_events.cpp tickHudMarkers); `records added` counts the records the
   game's HUD list took, so growth while a marker is held means the game keeps drawing it.
 - The relay no longer puts a player 370 m away among the bodies drawn (the body-drawn set is the relay's near set, since
   body_hide_metres is 0); if it does, `far_marker_s*` fails with the OTHERS lines in the report.
 - `puppet.ride goto X Y Z` puts the porter on the terrain near X,Y within seconds (the MULE camp is reached the same way); the
   60 m move target (1385.8,307.3) is walkable ground; `place` puts s1 back beside s0.
 - vehicles2_read.py `rider` reports the porter's place in the game axes the server's map list uses.
Not proven here: the marker's place in the HUD record list, that it is pinned to the screen edge off screen, that it is drawn
through terrain, or the placeholder icon (all need a picture or a HUD-list reader; the markers' kind 0x98 is the lab's
earlier live finding). The marker following a move is checked at its source, the server's map list.
"""
from feature_smoke import entry
entry('playerhud', __doc__, __file__)
import math
import re
import time
import traceback
from group_live import Live, until, in_world, SHOWN
live = Live('playerhud', __import__('sys').argv[1], 48004)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log
KNOT, KNOT_S1 = ('1054.34', '411.51', '143.63', '180'), ('1056.84', '411.51', '143.63', '180')
CAMP, FURTHER = ('1385.8', '247.3', '150'), ('1385.8', '307.3', '150')
HUD = r'^HUD markers: (\d+) far players \((\d+) drawn as bodies\), HUD frames (\d+) records added (\d+) kept (\d+) icon (\d+) restyled (\d+) names (\d+)$'

def configure(c, slot):
    c.update(player_hud=True, player_map=True)

def pos(slot):
    return runtime.reader(slot, 'vehicles2_read.py', 'rider')['pos']

def hud_lines(slot, mark):
    return [[int(v) for v in row] for row in re.findall(HUD, log(slot)[mark:], re.M)]

def far_line(slot, mark, far, drawn):
    """The newest HUD line after MARK with FAR far players and DRAWN bodies drawn, else None."""
    rows = [r for r in hud_lines(slot, mark) if r[0] == far and r[1] == drawn]
    return rows[-1] if rows else None

def listed(slot, area, at):
    got = live.http('GET', f'/coop/map?x={at[0]:.1f}&y={at[1]:.1f}&area={area}', token=live.tokens[slot], header='X-Coop-Token')
    return {p['id']: p for p in got.get('players', [])}

try:
    live.setup(configure)
    for slot in (0, 1):
        live.require(f'in_play_s{slot}', live.wait_ui(slot, in_world, 30), essential=False)
        live.require(f'hud_on_s{slot}', until(lambda: re.search(r'^HUD markers on$', log(slot), re.M) and re.search(r'^MAP on$', log(slot), re.M), 90))
        check(f'hud_not_unavailable_s{slot}', 'HUD markers unavailable' not in log(slot))
        ds(slot, 'cmd', 'puppet.ride', 'on')
    area = (re.findall(r'^MAP area (\d+)$', log(0), re.M) or ['0'])[-1]
    report['area'] = area
    # 1. Side by side: the other is drawn as a body, so no far marker.
    marks = [len(log(0)), len(log(1))]
    ds(0, 'cmd', 'puppet.ride', 'place', *KNOT)
    ds(1, 'cmd', 'puppet.ride', 'place', *KNOT_S1)
    # The mod writes OTHERS near ... only when its state changes: read the newest line, not one after the mark (both
    # were shown before it and stayed so, and no new line came).
    live.require('bodies_shown_s0', until(lambda: (re.findall(r'^OTHERS near .*$', log(0), re.M) or [''])[-1] == SHOWN, 60))
    for slot in (0, 1):
        live.require(f'no_far_marker_when_drawn_s{slot}', until(lambda: far_line(slot, marks[slot], 0, 1), 45, 2))
    # 2. s1 goes about 370 m away: each now holds one far marker, and the game's HUD list keeps taking it.
    ds(1, 'cmd', 'puppet.ride', 'goto', *CAMP)
    check('porters_over_200m_apart', until(lambda: math.dist(pos(0), pos(1)) > 200, 60, 2))
    report['gap_m'] = round(math.dist(pos(0), pos(1)))
    report['others_lines'] = [re.findall(r'^OTHERS near .*$', log(s), re.M)[-2:] for s in (0, 1)]
    far = []
    for slot in (0, 1):
        got = until(lambda: far_line(slot, marks[slot], 1, 0), 60, 2)
        far.append(got)
        check(f'far_marker_s{slot}', bool(got) and got[3] > 0)
    live.require('far_marker_in_both', all(far))
    def grew(slot):
        rows = [r for r in hud_lines(slot, marks[slot]) if r[0] == 1 and r[1] == 0]
        return len(rows) >= 2 and rows[-1][3] > rows[0][3]
    for slot in (0, 1):
        check(f'hud_keeps_adding_records_s{slot}', bool(until(lambda: grew(slot), 45, 2)))
    other = listed(0, area, pos(0)).get('202')
    check('map_lists_far_player', bool(other) and math.hypot(other['x'] - pos(1)[0], other['y'] - pos(1)[1]) <= 10)
    # 3. The lab's name label over the nearest far player.
    ds(0, 'cmd', 'puppet.map', 'hudnames', '1')
    live.optional('far_name_label', until(lambda: re.search(r'^HUD names over 1 far players$', log(0), re.M), 15) and
                  until(lambda: [r for r in hud_lines(0, marks[0]) if r[7] == 1], 45, 2))
    # 4. s1 moves 60 m: the marker's source (the map's place) follows and the marker stays.
    mark_moved = len(log(0))
    ds(1, 'cmd', 'puppet.ride', 'goto', *FURTHER)
    def follows():
        got = listed(0, area, pos(0)).get('202')
        report['follow_last'] = dict(listed=got, s1=pos(1), target=FURTHER)   # what the server listed when it last asked (unknown)
        return got and math.hypot(got['x'] - float(FURTHER[0]), got['y'] - float(FURTHER[1])) <= 10 and math.hypot(got['x'] - pos(1)[0], got['y'] - pos(1)[1]) <= 10
    check('marker_source_follows_move', until(follows, 60, 2))
    check('marker_stays_while_moving', bool(until(lambda: far_line(0, mark_moved, 1, 0), 45, 2)))
    # 5. Back beside s0: drawn as a body again, the marker goes.
    mark_back = [len(log(0)), len(log(1))]
    ds(1, 'cmd', 'puppet.ride', 'place', *KNOT_S1)
    for slot in (0, 1):
        check(f'marker_gone_when_drawn_s{slot}', bool(until(lambda: far_line(slot, mark_back[slot], 0, 1), 60, 2)))
    live.skip('marker_pinned_to_edge', 'the HUD record list has no reader here; the earlier live run saw it in pictures')
    live.skip('marker_through_terrain', 'drawn through walls was seen live (test markers); no reader of the HUD list here')
    check('alive', live.alive())
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    report['hud_lines'] = [[l for l in log(s).splitlines() if l.startswith('HUD ')][-8:] for s in (0, 1)]
    runtime.cleanup(mods, originals, check)
    live.finish()
