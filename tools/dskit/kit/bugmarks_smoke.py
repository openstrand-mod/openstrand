#!/usr/bin/env python3
"""F2 in two group-play games leaves marks in each diagnostics log, and diag_report.py --align lines the logs up.

Two group-play copies (hostsam, visitsam, ep3-28h) on their own openstrand-server, broadcast relay, side by side.
  1. s0 presses F2 twice 0.85 s apart (virtual pad `key F2`): both marks are `BUGMARK <n>` in s0's diagnostics log
     (own, no name) with a flight file each; only the first is sent (the second logs `BUGMARK <n> not sent to the server:
     at most one every 2 s and 30 an hour`); s1 logs `BUGMARK <first> from Host Sam` and writes a flight file, never the
     second; the server's log has one `bugmark <first> from <id> (Host Sam) at <UTC ms>` line and none for the second.
  2. s1 presses F2 once: its own `BUGMARK`, `BUGMARK <n> from Visiting Sam` in s0, one server line naming Visiting Sam.
  3. Both games' diagnostics logs and flight files are copied into two folders and tools/diag_report.py (the mod
     checkout's) reads them with --align --json --timeline: every chain verifies, no crash, each game's report lists its
     marks and flight files, the two numbers each game both pressed and received are the unique shared ones, an offset is
     estimated (no "no unique shared BUGMARK" warning) and, both games running on this PC's one clock, small (<= 2 s: the
     press-to-receipt delay), the aligned mark times of both games within 2 s.
Both games alive; the shared ending (crash records, saves unchanged, both slots verify) comes from runtime.cleanup.

Usage: bugmarks_smoke.py TAG [--dry|--plan]. Config: online_server (the
standard group value, kept), no other change. setup(configure) only, so --warm can attach to a warm session.

Documented assumptions (not confirmed by running the game):
  - The diagnostics log of a test copy is LAB/sN/logs/<stamp>_game_p<PID>.log (the proxy gives the game COOP_MODULE_INSTANCE =
    the copy's folder, common/diag_log.h DefaultLogsDir; seen in the copies' folders), lines `N UTC-ms FNV text`, flight files
    `<stem>.flight-<n>.txt` beside it; the mod's own mod-PID-CREATED.log (live.log) does not carry BUGMARK.
  - The server writes its `bugmark ...` line into --log events.log (or its console file server.out): both are read.
  - The virtual pad presses a function key as `key F2 250` (pad.h: keys A-Z 0-9 F1-F12); the mod then reads it through modKey.
  - Not proven here: the launcher's diagnostics zip export (diag_report reads the same files as folders), three or more
    games, games on two PCs (a real clock offset), the 30-an-hour cap.
"""
from feature_smoke import entry
entry('bugmarks', __doc__, __file__)
import json
import re
import shutil
import subprocess
import sys
import traceback
from group_live import Live, until

live = Live('bugmarks', sys.argv[1], 48014)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log
CHAIN = re.compile(r'^(\d+) (\d+) [0-9a-f]{8} (.*)$')
ALIGN_MS = 2000


def configure(c, slot):
    c.update(online_server=c.get('online_server', ''))   # group play on the server, the standard value; nothing else is needed


def diag_log(slot):
    """This copy's diagnostics log of the running game (LAB/sN/logs/*_game_pPID.log), or None."""
    pid = runtime.run(slot)['pid']
    found = sorted((live.lab / f's{slot}' / 'logs').glob(f'*_game_p{pid}.log'))
    return found[-1] if found else None


def diag_lines(slot):
    path = diag_log(slot)
    if path is None:
        return []
    return [(int(m[2]), m[3]) for m in map(CHAIN.match, path.read_text(errors='replace').splitlines()) if m]


def marks(slot):
    """[(UTC ms, number, sender or None)]: every `BUGMARK n` and `BUGMARK n from NAME` line of the game's diagnostics log."""
    found = [(utc, re.fullmatch(r'BUGMARK (\d+)(?: from (.+))?', text)) for utc, text in diag_lines(slot)]
    return [(utc, int(m[1]), m[2]) for utc, m in found if m]


def not_sent(slot):
    return [int(m[1]) for _, text in diag_lines(slot) if (m := re.match(r'BUGMARK (\d+) not sent to the server: at most one every 2 s', text))]


def flights(slot):
    path = diag_log(slot)
    if path is None:
        return set()
    return {int(m[1]) for p in path.parent.glob(path.stem + '.flight-*.txt') if (m := re.search(r'\.flight-(\d+)\.txt$', p.name))}


def own(slot):
    return [number for _, number, sender in marks(slot) if sender is None]


def heard(slot, name):
    return [number for _, number, sender in marks(slot) if sender == name]


def server_marks():
    """[(number, player name)] from the server's `bugmark N from ID (NAME) at UTC` lines."""
    text = ''
    for name in ('events.log', 'server.out'):
        path = live.run / name
        if path.exists():   # the server writes each line to both files: read one (counted every mark twice)
            text = path.read_text(errors='replace'); break
    return [(int(n), who) for n, who in re.findall(r'bugmark (\d+) from \w+ \((.*?)\) at \d+', text)]


try:
    live.setup(configure)
    live.require('diag_logs_found', until(lambda: all(diag_log(s) for s in (0, 1)), 30))
    # 1. Host Sam: two presses 0.85 s apart.
    ds(0, 'pad', 'key F2 250', 'wait 600', 'key F2 250', 'wait 800')
    live.require('host_marks_logged', until(lambda: len(own(0)) >= 2, 20))
    mine = own(0)
    first, second = mine[0], mine[1]
    report['host_marks'] = mine
    check('host_marks_distinct', len(mine) == 2 and first != second)
    check('second_press_not_sent', until(lambda: second in not_sent(0), 10) and first not in not_sent(0))
    check('visitor_got_first_mark', bool(until(lambda: first in heard(1, 'Host Sam'), 20)) and heard(1, 'Host Sam').count(first) == 1)
    check('visitor_never_got_second_mark', second not in [n for _, n, _ in marks(1)])
    check('host_flight_files', {first, second} <= flights(0))
    check('visitor_flight_file_for_first', first in flights(1) and second not in flights(1))
    check('server_logged_first_once_with_name', until(lambda: server_marks().count((first, 'Host Sam')) == 1, 15))
    check('server_never_logged_second', second not in [n for n, _ in server_marks()])
    # 2. Visiting Sam: one press, which reaches the host.
    ds(1, 'pad', 'key F2 250', 'wait 800')
    live.require('visitor_mark_logged', until(lambda: len(own(1)) >= 1, 20))
    theirs = own(1)[0]
    report['visitor_mark'] = theirs
    check('host_got_visitor_mark', bool(until(lambda: theirs in heard(0, 'Visiting Sam'), 20)))
    check('server_logged_visitor_mark_once', until(lambda: server_marks().count((theirs, 'Visiting Sam')) == 1, 15))
    check('marks_all_distinct', len({first, second, theirs}) == 3)
    # 3. diag_report.py --align over both games' logs and flight files.
    folders = []
    for slot, name in ((0, 'host_sam'), (1, 'visit_sam')):
        folder = live.run / 'diag' / name
        folder.mkdir(parents=True, exist_ok=True)
        path = diag_log(slot)
        for source in [path, *path.parent.glob(path.stem + '.flight-*.txt')]:
            shutil.copy(source, folder / source.name)
        folders.append(folder)
    timeline = live.run / 'diag' / 'merged.txt'
    result = subprocess.run(['python3', '-B', str(live.mod / 'tools' / 'diag_report.py'), str(folders[0]), str(folders[1]),
                             '--timeline', str(timeline), '--align', '--json'], capture_output=True, text=True, timeout=120)
    report['diag_report_exit'] = result.returncode
    reports = json.loads(result.stdout) if result.returncode in (0, 1) and result.stdout.strip() else []
    check('diag_report_ran_and_clean', result.returncode == 0 and len(reports) == 2 and not any(r['problems'] or r['crashes'] for r in reports))
    check('diag_chains_verify', len(reports) == 2 and all(s['chain']['status'] == 'ok' for r in reports for s in r['sessions']) and all(r['sessions'] for r in reports))
    if len(reports) == 2:
        by_number = [{} for _ in reports]
        for table, r in zip(by_number, reports):
            for m in r['marks']:
                table.setdefault(m['number'], []).append(m['utc_ms'])
        unique = [{n: t[0] for n, t in table.items() if len(t) == 1} for table in by_number]
        shared = sorted(set(unique[0]) & set(unique[1]))
        report['shared_marks'] = shared
        check('report_lists_each_games_marks', {first, second, theirs} <= set(by_number[0]) and {first, theirs} <= set(by_number[1]) and second not in by_number[1])
        check('report_lists_flight_files', len(reports[0]['flight']) >= 3 and len(reports[1]['flight']) >= 2)
        check('shared_marks_are_the_received_ones', shared == sorted({first, theirs}))
        text = timeline.read_text(errors='replace') if timeline.exists() else ''
        offsets = re.search(r'^# offsets ms: (\{.*\})$', text, re.M)
        offset = json.loads(offsets[1]).get('visit_sam') if offsets else None
        report['offset_ms'] = offset
        check('align_estimated_an_offset', offset is not None and 'no unique shared BUGMARK' not in text)
        check('offset_small_on_one_clock', offset is not None and abs(offset) <= ALIGN_MS)
        check('aligned_marks_within_2s', offset is not None and all(abs(unique[0][n] - (unique[1][n] + offset)) <= ALIGN_MS for n in shared) and bool(shared))
        check('timeline_has_both_games', 'host_sam' in text and 'visit_sam' in text and text.count(f'BUGMARK {first}') >= 2)
    check('alive', live.alive())
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
