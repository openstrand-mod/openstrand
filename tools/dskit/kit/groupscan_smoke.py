#!/usr/bin/env python3
"""A real Odradek scan (Q) in one game is told and shown in the other: counts, place, info-log line, HUD marks for 20 s.

Usage: groupscan_smoke.py TAG [--dry|--plan].
Two copies on the loopback openstrand-server, ep3-28h, `group_scan` on in both. Both porters go to the BT area at
668,252 (8.5 m apart) and make it active with rain (fights2's setup). Before any scan the smoke requires gazers near Host Sam (`gazers_near_a`,
the gazer manager's live gazers read from game memory, at least one within NEAR_M of the porter, waited for up to
GAZER_WAIT s after the rain) and reports their count and the nearest one's distance (`gazers_a`). Host Sam presses Q (a pad script, as probe_signals
does); the mod reads the scan 3 s after the pulse and logs `SCAN sent: B BTs, C cargo, range R m, pulse N`. Visiting Sam
must log `SCAN from Host Sam at X,Y,Z: B BTs, C cargo, range R m (D m away)` with the same counts and range, tell it in
the game's info log ("Host Sam scanned: B BTs, C cargo near you.", read from game memory), hold `hud_marks` = B + C
marks (`HUD scan marks: N`) and drop them again after about 20 s (`HUD scan marks: 0`); the sender tells and shows
nothing of its own scan. The mod's own status counters (mod_status `group_scan`) are read from both game processes.
Diagnosis built in: no gazers near -> `gazers_near_a` fails (the BT area did not spawn them, not the scan). Gazers near
but every pulse says 0 BTs -> `scan_counts_near_gazers` fails (the mod's reveal reader, groupscan.cpp readRevealed, does
not see them). No `SCAN sent:` line at all -> `scan_sent_by_a` fails (the key press or the scanner's recharge). Every
`SCAN sent:` line of Host Sam is in the report (`scan_lines_a`).
Assumptions (not confirmable from code): Q is the Odradek key in this build and baseline (probe_signals taps it); a scan
in the BT area reveals at least one BT within a few tries (the loop tries four times, 15 s apart, longer than the scanner's recharge, and requires one with BTs; a
tap that gives no pulse is simply the next try); the lost cargo count is only compared, never required to be above zero (the baseline may have none lying near);
the sender's place is compared to where the porter was put within 25 m (core axes: x, height, y). Left unproven: that a
BT mark sits at the same BT's place in the receiver's game (the marks are recorded in the report, not judged) and
the game's own reveal of a BT (the mod does not do it).
"""
from feature_smoke import entry
entry('groupscan', __doc__, __file__)
import re
import time
import traceback
import math
from group_live import Live, until
live = Live('groupscan', __import__('sys').argv[1], 47990)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log

def configure(c, slot):
    c.update(group_scan=True)

SENT = r'SCAN sent: (\d+) BTs, (\d+) cargo, range (\d+) m, pulse (\d+)'
FROM = r'SCAN from Host Sam at (-?[\d.]+),(-?[\d.]+),(-?[\d.]+): (\d+) BTs, (\d+) cargo, range (\d+) m \((?:(\d+) m|unknown) away\)'

def status(slot):
    return runtime.reader(slot, 'group_play_read.py', 'status', f"{runtime.run(slot)['created']:x}")['status']['group_scan']

NEAR_M = 100        # the smaller range the mod logged (pulse 2 and 3); a gazer within it is in every pulse's reach
GAZER_WAIT = 150    # s after the rain: the BT area spawns its gazers some time after it turns active
TARGET_A = (668.0, 252.0)

def gazers_of_a():
    """(count, near count, nearest distance in m or None, from where) from the gazer manager; distances are horizontal
    (x, y as the reader prints them) from the porter's place the manager last sampled, else from where he was sent."""
    try:
        read = live.reader(0, 'gazers')
    except Exception as error:
        return dict(count=0, near=0, nearest_m=None, error=str(error)[-200:])
    sampled = read.get('sampled') or []
    here = tuple(sampled[:2]) if len(sampled) >= 2 and all(math.isfinite(v) for v in sampled[:2]) and any(sampled[:2]) else TARGET_A
    away = sorted(math.hypot(p[0] - here[0], p[1] - here[1]) for p in read.get('places', []))
    return dict(count=read.get('count', 0), near=sum(1 for d in away if d <= NEAR_M), nearest_m=round(away[0], 1) if away else None,
                from_xy=[round(here[0], 1), round(here[1], 1)], unreadable=read.get('unreadable', 0))

def line_for(bts, cargo):
    what = []
    if bts: what.append(f"{bts} BT" + ('' if bts == 1 else 's'))
    if cargo: what.append(f'{cargo} cargo')
    return 'Host Sam scanned: ' + ', '.join(what) + ' near you.'

try:
    live.setup(configure)
    live.require('scan_on_both', until(lambda: all('SCAN on (group play)' in log(s) for s in (0, 1)), 60))
    for slot, at in ((0, ('668', '252', '175')), (1, ('674', '258', '175'))):
        ds(slot, 'cmd', 'puppet.ride', 'on'); time.sleep(3)
        ds(slot, 'cmd', 'puppet.ride', 'goto', *at)
    time.sleep(20)
    for slot in (0, 1): ds(slot, 'cmd', 'puppet.cargo', 'rain', '900')
    live.require('bt_area_active_both', until(lambda: all(live.reader(s, 'bt_areas') > 0 for s in (0, 1)), 90))
    live.require('hud_markers_on_both', until(lambda: all('HUD markers on' in log(s) for s in (0, 1)), 60), essential=False)
    gazers = {}
    def gazers_here():
        gazers.clear(); gazers.update(gazers_of_a())
        return gazers['near'] > 0
    found = until(gazers_here, GAZER_WAIT, 5)
    report['gazers_a'] = dict(gazers)
    live.require('gazers_near_a', found)
    # Host Sam scans until a scan finds BTs (a scan outside their reach sends 0 BTs: told as "nothing found").
    sent, marks = None, None
    first_mark = len(log(0))
    for attempt in range(4):
        marks = [len(log(s)) for s in (0, 1)]
        ds(0, 'pad', 'tap Q', 'wait 2500')
        sent = until(lambda: re.search(SENT, log(0)[marks[0]:]), 20)
        if sent and int(sent[1]) > 0:
            break
        sent = None
        time.sleep(15)   # the scanner's recharge (6 s was shorter: a tap gave no pulse) and the mod's 4 s gap between sent scans
    lines = [m.group(0) for m in re.finditer(SENT, log(0)[first_mark:])]
    report['scan_lines_a'] = lines
    report['gazers_after_scans'] = gazers_of_a()
    live.require('scan_sent_by_a', bool(lines))
    # Gazers were near and the pulses came: a count of 0 BTs is then the mod's reveal reader (readRevealed), not the world.
    live.require('scan_counts_near_gazers', sent)
    bts, cargo, reach, pulse = map(int, sent.groups())
    report['scan_sent'] = dict(bts=bts, cargo=cargo, range=reach, pulse=pulse, attempts=attempt + 1)
    mine = status(0)
    report['status_s0'] = mine
    check('sender_status_matches_its_log', mine['sent'] >= 1 and mine['last_sent'] == dict(bts=bts, cargo=cargo, range=reach))
    got = until(lambda: re.search(FROM, log(1)[marks[1]:]), 25)
    live.require('scan_told_in_log_of_b', got)
    report['scan_from'] = got.group(0)
    check('counts_and_range_equal_the_senders', (int(got[4]), int(got[5]), int(got[6])) == (bts, cargo, reach))
    check('place_is_the_scanners', abs(float(got[1]) - 668) < 25 and abs(float(got[3]) - 252) < 25)
    check('distance_is_the_walked_apart_one', got[7] is not None and int(got[7]) <= 30)
    check('told_once', len(re.findall('SCAN from Host Sam', log(1)[marks[1]:])) == 1)
    theirs = status(1)
    report['status_s1'] = theirs
    check('receiver_status_told_and_shown', theirs['told'] >= 1 and theirs['shown'] >= 1)
    heard = until(lambda: re.findall(r'HUD scan marks: (\d+)', log(1)[marks[1]:]), 15)
    check('hud_marks_are_all_the_scans_marks', bool(heard) and int(heard[0]) == bts + cargo)
    expected = line_for(bts, cargo)
    info = until(lambda: [t for t in runtime.reader(1, 'groupstate.py', 'info') if t == expected], 20)
    report['info_log_s1'] = runtime.reader(1, 'groupstate.py', 'info')[-4:]
    check('info_log_names_the_scanner_with_the_counts', bool(info))
    check('sender_not_told_its_own_scan', mine['told'] == 0 and 'SCAN from' not in log(0))
    check('marks_leave_the_hud_after_20_s', until(lambda: 'HUD scan marks: 0' in log(1)[marks[1]:], 45))
    report['hud_marks_unjudged'] = 'where a BT mark sits against the same BT in the receiving game is not read; compare by hand'
    live.skip('bt_mark_at_the_other_games_bt', 'the receiver game\'s BT places are not read; the marks are counted, not placed')
    live.skip('game_reveal_of_the_scan', 'the mod does not draw the game\'s own reveal of a scanned BT')
    check('alive', live.alive())
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
