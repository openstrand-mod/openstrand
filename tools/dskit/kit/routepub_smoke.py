#!/usr/bin/env python3
"""Route challenges end to end through a real server: K records a line in s0, the recorded line and a generated one are
published, s1 runs the generated one in a corridor and the server counts the run on that challenge's board.

Two group-play copies on openstrand-server (friends rules: `challenges` is open to everyone), ep3-28h.
  1. s0 presses K (virtual pad), moves 60 m along a line and presses K again: the log holds `ROUTE recorded N points, L m:
     DSR1-...` and the recording file line. The string is published as a challenge for s0's account (HTTP
     `/coop/challenge-publish`) and listed with its author, its length and an empty board; a second publish of the same
     line is refused (the server keeps one challenge per route).
  2. A generated line (group_play_route.challenge) is published for s1's account; s1 was started with it in `route`
     (what the launcher's "Run this challenge" writes), logs `ROUTE challenge "Kit board"`, is ready at the start, runs the
     line and logs `ROUTE result finished MS ms ... track=DST1-...`.
  3. The track from that log line is sent to `/coop/challenge-result` (what the launcher's "Send to server" sends): place 1
     on the normal board (not test mode), the board's time within 3 s of the game's, one run counted, the other challenge's
     board still empty, and a track with one changed character refused.

Documented assumptions, none of them proven by this script (a live run settles them):
  * The porter is moved by `puppet.ride goto` hops (a native teleport) of 10 to 12 m every 1.5 s or more, never by walking:
    the checker sees positions only (jump limit 25 m in under 0.5 s, 60 m/s over a second), so hops of this size pass it.
  * `puppet.ride on` leaves the porter without a vehicle flag (the generated challenge allows vehicles anyway).
  * Game axes of goto (x, y north, z up) are the route's (x, z, up): the start (1145, 295, 165) is the together smoke's.
  * The server's replay accepts the game's own track within its tolerance of 3 s on the claimed time.
Not proven (live.skip): the launcher's Challenges tab on a screen (name, publish, choose, Run this challenge, start the
game from it, Send to server) is not driven; the smoke publishes and sends over HTTP with the same calls, and the chosen
challenge reaches s1 through its start-up config.
Usage: dskit smoke routepub TAG [--dry|--plan].
"""
from feature_smoke import entry
entry('routepub', __doc__, __file__)
import re
import sys
import time
import traceback
from group_live import Live, until
from group_play_route import challenge

live = Live('routepub', sys.argv[1], 48008)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log
# The generated line: core axes (x, up, z); the same start as the together smoke. s0's recording is made 20 m to the south.
ROUTE = challenge('Kit board', [(1145, 165, 295), (1175, 165, 295), (1205, 165, 295)])
HOPS = (1157, 1167, 1177, 1187, 1197, 1205)    # game x of each hop along the line (10 to 12 m)


def configure(c, slot):
    c.update(route_record_key=75)   # K: the recorder in s0
    if slot == 1:
        c.update(route=ROUTE)       # what "Run this challenge" in the launcher writes


def goto(slot, x, y, z):
    """puppet.ride goto once the game accepts it (it is refused during a game event); True when the log says done."""
    for _ in range(6):
        mark = len(log(slot))
        ds(slot, 'cmd', 'puppet.ride', 'goto', str(x), str(y), str(z))
        answer = until(lambda: re.search(r'^RIDE goto (done|refused)', log(slot)[mark:], re.M), 10)
        if answer and answer.group(1) == 'done':
            return True
        time.sleep(5)
    return False


def challenges():
    return {c['id']: c for c in live.http('GET', '/coop/challenges')['challenges']}


def refused(method, path, body):
    try:
        live.http(method, path, body)
    except RuntimeError as error:
        return 'HTTP' in str(error)
    return False


try:
    live.setup(configure)
    live.require('no_challenge_yet', not challenges())
    for slot in (0, 1):
        ds(slot, 'cmd', 'puppet.ride', 'on')
    time.sleep(3)
    # -- 1. K records a line in s0 ---------------------------------------------------------------------------------
    live.require('s1_loaded_the_challenge', until(lambda: re.search(r'ROUTE challenge "Kit board"', log(1)), 30))
    check('s0_has_no_challenge', 'ROUTE challenge' not in log(0))
    live.require('s0_at_recording_start', goto(0, 1145, 275, 165))
    mark = len(log(0))
    ds(0, 'pad', 'key K 200', 'wait 300')
    live.require('recording_started', until(lambda: 'ROUTE recording started' in log(0)[mark:], 15))
    for x in HOPS:
        goto(0, x, 275, 165)
        time.sleep(1.5)
    ds(0, 'pad', 'key K 200', 'wait 300')
    got = until(lambda: re.search(r'ROUTE recorded (\d+) points, (\d+) m: (DSR1-[0-9A-Z-]+)', log(0)[mark:]), 20)
    live.require('route_recorded_in_log', got)
    points, length, recorded = int(got.group(1)), int(got.group(2)), got.group(3)
    report['recorded'] = dict(points=points, length_m=length)
    check('recorded_about_60_m', points >= 2 and 55 <= length <= 65)
    check('recording_file_written', re.search(r'ROUTE recording file routes/recorded-[0-9-]+\.txt', log(0)[mark:]))
    # -- publish the recording, then the generated challenge ---------------------------------------------------------
    made = live.http('POST', '/coop/challenge-publish', {'player': 'hostsam', 'route': recorded, 'name': 'Host Sam'})
    live.require('recording_published', made.get('id'))
    mine = challenges().get(made.get('id'), {})
    check('recording_listed_with_author', mine.get('route') == recorded and mine.get('author') == 'Host Sam')
    check('recording_length_listed', abs(mine.get('length_m', -99) - length) <= 2)
    check('recording_board_empty', mine.get('runs') == 0 and mine.get('board') == [])
    check('duplicate_publish_refused', refused('POST', '/coop/challenge-publish', {'player': 'hostsam', 'route': recorded, 'name': 'Host Sam'}))
    made2 = live.http('POST', '/coop/challenge-publish', {'player': 'visitsam', 'route': ROUTE, 'name': 'Visiting Sam'})
    cid = made2.get('id')
    live.require('generated_published', cid and cid != made.get('id'))
    check('generated_listed_with_its_string', challenges().get(cid, {}).get('route') == ROUTE)
    # -- 2. s1 runs the line ---------------------------------------------------------------------------------------
    live.require('s1_at_start', goto(1, 1145, 295, 165))
    live.require('s1_ready_at_start', until(lambda: 'ROUTE ready:' in log(1), 30))
    mark = len(log(1))
    for x in HOPS:
        goto(1, x, 295, 165)
        time.sleep(1.5)
    done = until(lambda: re.search(r'ROUTE result (finished|failed) (\d+) ms([^\n]*) track=(DST1-[0-9A-Z-]+)', log(1)[mark:]), 30)
    live.require('s1_result_logged', done)
    check('s1_run_finished_in_game', done.group(1) == 'finished' and 'ROUTE finished:' in log(1)[mark:])
    check('s1_not_test_mode', 'test mode' not in done.group(3))
    check('s1_result_file_written', re.search(r'ROUTE result file routes/result-[0-9-]+-[0-9a-f]{8}\.json', log(1)[mark:]))
    ms, track = int(done.group(2)), done.group(4)
    report['run'] = dict(ms=ms, outcome=done.group(1))
    # -- 3. the server's board ---------------------------------------------------------------------------------------
    check('tampered_track_refused', refused('POST', '/coop/challenge-result', {
        'player': 'visitsam', 'challenge': cid, 'track': track[:-1] + ('0' if track[-1] != '0' else '1'), 'name': 'Visiting Sam'}))
    counted = live.http('POST', '/coop/challenge-result', {'player': 'visitsam', 'challenge': cid, 'track': track, 'name': 'Visiting Sam'})
    check('run_placed_first', counted.get('place') == 1 and counted.get('test_mode') is False)
    board = challenges().get(cid, {})
    report['board'] = board.get('board')
    check('board_names_the_runner', [r.get('name') for r in board.get('board', [])] == ['Visiting Sam'])
    check('board_time_matches_game', bool(board.get('board')) and abs(board['board'][0]['ms'] - ms) <= 3000)
    check('one_run_counted', board.get('runs') == 1 and board.get('test_runs') == 0 and board.get('test_board') == [])
    check('other_board_still_empty', challenges().get(made.get('id'), {}).get('runs') == 0)
    live.skip('launcher_challenges_tab', 'the launcher window is not driven here: publish, choose, Run this challenge and Send to server are HTTP calls and a start-up config')
    check('alive', live.alive())
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
