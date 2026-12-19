#!/usr/bin/env python3
"""Travel to another player (travel; the server's rule travel=everyone): P, Go to player, arrival, B's notice, the cooldown.

Authored game-free; first live run pending. Usage: travel_smoke.py TAG [--dry|--plan]. NOT warm-able: the server runs on
player keys, which a warm session's `/k/` server is not.

Two group-play copies (s0 Host Sam travels, s1 Visiting Sam is the destination), ep3-28h, on an openstrand-server with
`--policy-set identity=keys --policy-set travel=everyone --policy-set travel_cases=1000` (Sam carries cases in that save; the
rule's default is none): the server answers travel only under identity keys (server-api.md;
world/travel.cpp: any other identity gives `on:false`, an empty list and 403 on POST), and travel starts at nobody in every
preset. A name sign-in does not work there, so this smoke is the launcher as in playerkeys_smoke (group_live.start_keys_server):
a key, ticket, relay token and notice token per player; the copies sign in at `/t/TICKET/auth/ds` and meet at the relay with
their tokens, and the relay id of each is the keyed one (not 201/202). `travel` and `server_info` are on in both (and
`player_map`, which uses the notice token: the mod refuses one no feature uses). s1 is put at the
documented open ground HOME and s0 about 190 m east of it (build_smoke's HOME; convoytraps' far point, `puppet.ride goto`).
s0 then opens the server page with P, picks `Go to player`, and `Go` on `Travel to Visiting Sam?` with the game's own dialogue
keys (rows are chosen as in ui_smoke: RIGHT to the row, ENTER; the row is found from the dialogue's own rows, ui_game.py),
and tries again at once.

PASS: both games report the travel feature on with the server on and one player listed (mod_status `travel`); P opens a page
with the row `Go to player`; the second dialogue names Visiting Sam; the mod logs the native move (`TRAVEL JOIN native move
called`, `JOIN moved local porter: readback R m from the target` with R <= 5) and the settle check three seconds later
(`TRAVEL JOIN settle check: porter holding`, never `failed`); s0's position read from the game's memory (vehicles2_read.py
`rider`) is within 6 m horizontally of s1's and within 4 m of his height, and two reads 2 s apart agree within 0.5 m (standing,
not falling); s1's info queue (groupstate.py `info`) holds `Host Sam is travelling to you`; the server's trace has one approved
request (status 200) naming s1's keyed relay id, then a second answered 429; the second try leaves s0's log with `TRAVEL request
refused: HTTP 429`, no second native move and s0 where it stood; both games alive.

Documented assumptions (not confirmed in a running game):
 1. The clear spot nearest HOME (1145,295,165; structure_places.py) and the point 190 m east of it are open ground where `goto` leaves a porter standing.
 2. The server page's rows are `Next page`, `Close`, `Go to player` (serverinfo.cpp) and the travel dialogue's `Next player`,
    `Go`, `Close` (travel.cpp), read by ui_game.py as the dialogue's first three rows; a key reaches the dialogue about
    2 s after it opens.
 3. The trace line of a POST carries its body (`"target":"ID"`) and ` -> STATUS` (world/main.cpp --trace).
 4. Both games sign in with tickets and the relay accepts the keyed tokens (as playerkeys_smoke shows live); the trace's
    `"target"` of the travel POST is the destination's keyed relay id, as the server's relay lists it.
 5. The info-log notice is the server's private notice text `Host Sam is travelling to you` (server-api.md), shown through the
    game's info queue as the other notices are.

Not proven here (the backlog's `missing`): that the destination's ground is streamed in at arrival (only the porter's height
holding for three seconds and not falling is read), arbitrary terrain and structure clearance, the refusals of the docs'
live list (vehicle, cargo over the limit, a disconnected target, another region, event rooms, `travel=friends`), and a
distant move.
"""
from feature_smoke import entry
entry('travel', __doc__, __file__)
import math
import re
import time
import traceback
import structure_places
from group_live import Live, until, NAMES

live = Live('travel', __import__('sys').argv[1], 47998)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log

HOME = (1145.0, 295.0, 165.0)
EAST_M = 190.0

def configure(c, slot):
    live.keys_configure(c, slot)
    c.update(travel=True, server_info=True)

def status(slot):
    return runtime.reader(slot, 'group_play_read.py', 'status', f"{runtime.run(slot)['created']:x}")['status']['travel']

def where(slot):
    return runtime.reader(slot, 'vehicles2_read.py', 'rider')['pos']

def flat(a, b):
    return math.dist(a[:2], b[:2])

def goto(slot, at):
    mark = log(slot).count('RIDE goto done')
    ds(slot, 'cmd', 'puppet.ride', 'goto', *(str(v) for v in at))
    return until(lambda: log(slot).count('RIDE goto done') > mark, 30)

def dialogue(slot, wanted, seconds):
    """The game's common dialogue once it shows WANTED among its rows or body, after the two seconds it takes no input."""
    def shows():
        g = runtime.reader(slot, 'ui_game.py')
        return g if g.get('up') and (wanted in g.get('rows', []) or wanted in g.get('body', '')) else None
    g = until(shows, seconds, 1)
    if g:
        time.sleep(2.6)
    return g

def focused(text):
    """The row of the common dialogue that has the focus, by the mod's last UI state line; None before one."""
    said = re.findall(r'^UI state: .*focus=lst_item_common_dialogue#(\d+)', text, re.M)
    return int(said[-1]) if said else None

def choose(slot, rows, row):
    """Moves the focus to ROW, one key at a time, and takes it: at a low frame rate a key can move it twice or not at all."""
    want = rows.index(row)
    for _ in range(4 * len(rows)):
        if focused(log(slot)) == want:
            break
        live.pad_done(slot, ['key RIGHT 90', 'wait 400'])
        time.sleep(.8)   # the mod writes the new focus on its next UI read
    else:
        return False
    return live.pad_done(slot, ['key ENTER 120', 'wait 600'])

def try_travel(slot):
    """P, Go to player, Go. Returns what the two dialogues showed."""
    live.pad_done(slot, ['key P 120', 'wait 300'])
    page = dialogue(slot, 'Go to player', 25)
    if not page:
        return dict(page=None)
    choose(slot, page['rows'], 'Go to player')
    menu = dialogue(slot, 'Travel to', 15)
    if not menu or NAMES[1] not in menu.get('body', ''):
        return dict(page=page, menu=menu)
    choose(slot, menu['rows'], 'Go')
    return dict(page=page, menu=menu)

try:
    live.start_server = live.start_keys_server
    live.setup(configure, server_args=['--policy-set', 'identity=keys', '--policy-set', 'travel=everyone', '--policy-set', 'travel_cases=1000'])
    report['relay_ids'] = [live.passes[s]['relay_id'] for s in (0, 1)]
    live.require('server_page_ready', until(lambda: all('SERVERINFO on: P' in log(s) for s in (0, 1)), 60))
    def on_both():   # what each game's travel status said when last read is kept
        got = report['travel_status_last'] = [status(s) for s in (0, 1)]
        return all(g['on'] and g['server_on'] and g['players'] == 1 for g in got)
    live.require('travel_server_on_both', until(on_both, 90, 3))
    report['travel_state'] = [status(0), status(1)]
    for s in (0, 1):
        ds(s, 'cmd', 'puppet.ride', 'on')
    time.sleep(3)
    # The mod refuses a landing within 60 m of a structure: s1 stands at the spot nearest HOME that is clear of them in s0's world.
    home = structure_places.clear_spot(HOME, runtime.reader(0, 'structure_places.py')['places']); report['home'] = home
    live.require('clear_spot_found', bool(home))
    live.require('s1_at_home', goto(1, home))
    live.require('s0_east_of_s1', goto(0, (home[0] + EAST_M, home[1], home[2])))
    time.sleep(6)   # the server's state and relay places are at most 3 s old when asked
    start0, there = where(0), where(1)
    report['start_s0'], report['destination_s1'] = start0, there
    check('far_before', flat(start0, there) > 100)
    live.require('travel_state_both', until(lambda: all(status(s)['on'] and status(s)['server_on'] for s in (0, 1)), 30, 3))
    mark0, mark1, calls = len(log(0)), len(log(1)), len(live.trace())
    first = try_travel(0)
    report['dialogues'] = first
    check('page_has_go_to_player', bool(first.get('page')))
    check('menu_names_visiting_sam', bool(first.get('menu')) and NAMES[1] in first['menu'].get('body', ''))
    moved = until(lambda: re.search(r'^JOIN moved local porter: readback ([\d.]+) m from the target', log(0)[mark0:], re.M), 40, 1)
    check('native_move_logged', bool(until(lambda: 'TRAVEL JOIN native move called' in log(0)[mark0:], 5)) and bool(moved))
    check('readback_within_5m', bool(moved) and float(moved.group(1)) <= 5.0)
    settled = until(lambda: re.search(r'TRAVEL JOIN settle check: (porter holding|failed)[^\n]*', log(0)[mark0:]), 15, 1)
    report['settle'] = settled.group(0) if settled else None
    check('settle_check_holds', bool(settled) and settled.group(1) == 'porter holding' and 'settle check failed' not in log(0)[mark0:])
    landed = where(0)
    there = where(1)
    time.sleep(2)
    later = where(0)
    report['landed_s0'], report['landed_later_s0'] = landed, later
    check('arrives_near_b', flat(landed, there) <= 6.0 and abs(landed[2] - there[2]) <= 4.0)
    check('standing_not_falling', math.dist(landed, later) <= 0.5)
    check('area_loaded_after_move', bool(live.wait_ui(0, lambda s: bool(s) and 'Loading' not in s and not s.startswith('UI state: loading'), 20)))
    # B's private notice, in his game's info queue.
    check('b_told', bool(until(lambda: any('Host Sam is travelling to you' in str(line) for line in runtime.reader(1, 'groupstate.py', 'info')), 30, 2)))
    # The second try, at once: the server's cooldown refuses it.
    mark0 = len(log(0))
    second = try_travel(0)
    report['second_dialogues'] = second
    refused = until(lambda: 'TRAVEL request refused: HTTP 429' in log(0)[mark0:], 30, 1)
    check('second_try_refused_429', bool(refused))
    check('second_try_no_move', 'TRAVEL JOIN native move called' not in log(0)[mark0:] and math.dist(where(0), later) <= 1.0)
    posts = []
    for line in live.trace()[calls:].splitlines():
        m = re.search(r'POST \S*/coop/travel\S* .*"target"\s*:\s*"?(\d+)"?.* -> (\d+) ', line)
        if m:
            posts.append((int(m.group(1)), int(m.group(2))))
    report['travel_requests'] = posts
    check('travel_granted_once', [p[1] for p in posts] == [200, 429] and posts[0][0] == posts[1][0])
    check('target_is_keyed_relay_id', bool(posts) and posts[0][0] == int(live.passes[1]['relay_id']))
    live.skip('streaming_and_clearance', 'only the porter holding its height for three seconds is read; collision streaming and clearance on arbitrary terrain need a supervised run')
    live.pad_done(0, ['tap ESC', 'wait 600'])
    check('alive', live.alive())
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
