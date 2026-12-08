#!/usr/bin/env python3
"""Stand-in players around two real games: every one drawn with its name, no game stops, group features used at once.

Two group-play copies (ep3-28h, own openstrand-server, broadcast relay) and CROWD_COUNT (default 12) coop-swarm stand-ins
("Sam 1001" ...) walking a 5 m circle around Host Sam, ids 1001 up. The stand-ins stay CROWD_SECONDS (default 400) or until
the smoke stops them.
  1. Drawn: each copy's `OTHERS near N+1 connected N+1 bodies made N+1 shown N+1` (the other real game and all N stand-ins).
  2. Named: the test switch `puppet.ride tag all` ("TAG test: a label for every shown body (no limit)": by default only the
     nearest few get a label, nametag.h LabelsAtOnce) gives every copy `labels_shown` >= N+1 in mod_status and one
     `TAG player ID shown` line for every stand-in; the stand-ins, reading the name state as the mod does (`--names`),
     report every real player's and every stand-in's name at the end (`SWARM name id=ID "NAME"`: Host Sam, Visiting Sam,
     Sam 1001 ...), which is the name transport in both directions as far as a stand-in can see.
  3. Group features at once, with the crowd near: a quick chat line (`QUICKCHAT from Host Sam: Ready` in the other game) and
     an aimed ping from Host Sam (`PING from Host Sam at ...`), a ping from Visiting Sam reaching Host Sam; recorded: which
     stand-ins heard a ping (`SWARM signal`).
  4. No game stops: both alive through a CROWD_SOAK (default 60 s) of polling, the relay's 10-second lines keep coming with
     `near N+1` and `malformed 0` in both, and the games' logs grow.
  5. The stand-ins stop (stop file): both copies fall back to `OTHERS near 1 connected 1`, still alive.
Shared ending (crash records, saves unchanged, slots verify) from runtime.cleanup.

Usage: crowd_smoke.py TAG [--dry|--plan]. Config: others (32), others_gear,
chat, quick_chat, group_pings. Environment: CROWD_COUNT (2-30; the server's near cap must allow it: the default of 12 is the
one group_smoke showed), CROWD_SECONDS, CROWD_SOAK. setup(configure) only: --warm can attach (the stand-ins are this smoke's own).

Documented assumptions (not confirmed by running the game):
  - The first live line of step 1 is the same `OTHERS near ...` line group_smoke proved with 12 stand-ins.
  - The label lines of `tag all` are `TAG player <relay id> shown` (nametag.cpp: log lines of any key but 0 read "TAG player
    KEY ..."), KEY being the player's relay id; `labels_shown` is a top-level mod_status field (mod/mod.cpp).
  - The ride command takes `tag all` (debugmenu.cpp players.tagall); the mod logs the test line when it does.
  - Quick chat and ping use the virtual pad exactly as groupextras does (X wheel with C taps; B held 0.7 s).
  - The swarm prints a SWARM signal line for every ping it is told of, whether or not it sends pings itself.
  - Not proven: the label's text (only that a label exists per body and the name state the mod reads), frame rate or smoothness
    (no measurement), the 10-minute walk of the feature text, three real PCs, players behind other routers.
"""
from feature_smoke import entry
entry('crowd', __doc__, __file__)
import os
import re
import shutil
import subprocess
import sys
import time
import traceback
from group_live import Live, until
import json

live = Live('crowd', sys.argv[1], 48018)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log
COUNT = max(2, min(30, int(os.environ.get('CROWD_COUNT', '12'))))
SECONDS = int(os.environ.get('CROWD_SECONDS', '400'))
SOAK = int(os.environ.get('CROWD_SOAK', '60'))
FIRST = 1001
standin_ids = list(range(FIRST, FIRST + COUNT))


def configure(c, slot):
    c.update(others=32, others_gear=True, chat=True, quick_chat=True, group_pings=True)


def win(path):
    return subprocess.run(['wslpath', '-w', str(path)], capture_output=True, text=True).stdout.strip()


def place(slot):
    """Where the porter stands, in the core's axes (coop-swarm --centre), from his presence log; None until there is one."""
    r = runtime.run(slot)
    path = live.lab / f's{slot}/redirect-data/mod' / f"presence-{r['pid']}-{r['created']:016x}.jsonl"
    if not path.exists():
        return None
    for line in reversed(path.read_text(errors='replace').splitlines()[-200:]):
        try:
            local = json.loads(line).get('local', {})
        except ValueError:
            continue
        if local.get('available'):
            return [local['x'], local['y'], local['z']]
    return None


def others_lines(slot, mark):
    return [tuple(map(int, m)) for m in re.findall(r'OTHERS near (\d+) connected (\d+) bodies made (\d+) shown (\d+)', log(slot)[mark:])]


def status(slot):
    return runtime.reader(slot, 'group_play_read.py', 'status', f"{runtime.run(slot)['created']:x}")['status']


def relay_lines(slot, mark=0):
    return re.findall(r'RELAY broadcast online near (\d+) .*? malformed (\d+) ', log(slot)[mark:])


swarm = None
try:
    live.setup(configure)
    here = None
    live.require('porter_position_known', until(lambda: place(0), 60))
    here = place(0)
    report['centre'] = here
    mark = [len(log(0)), len(log(1))]
    shutil.copy(live.mod / 'mod/build/coop-swarm.exe', live.run / 'coop-swarm.exe')
    # The relay puts players near each other only in one area (world/relay.cpp): the stand-ins in the games' (the
    # swarm's default area 0 against the games' 200, so neither game drew one).
    area = (re.findall(r'^MAP area (\d+)$', log(0), re.M) or ['0'])[-1]; report['area'] = area
    swarm = subprocess.Popen(['./coop-swarm.exe', '--relay', f'127.0.0.1:{live.relay}', '--key', live.key, '--mode', 'broadcast',
                              '--count', str(COUNT), '--first-id', str(FIRST), '--centre', str(here[0]), str(here[1]), str(here[2]),
                              '--radius', '5', '--area', area, '--speed', '1', '--seconds', str(SECONDS), '--names', '--stop', win(live.run / 'swarm.stop')],
                             cwd=live.run, stdin=subprocess.DEVNULL, stdout=open(live.run / 'swarm.out', 'w'), stderr=subprocess.STDOUT,
                             start_new_session=True)
    # 1. Every stand-in and the other real game drawn in both copies.
    drawn = lambda s: any(shown >= COUNT + 1 and made >= COUNT + 1 for near, connected, made, shown in others_lines(s, mark[s]))
    for slot in (0, 1):
        check(f'crowd_drawn_s{slot}', until(lambda slot=slot: drawn(slot), 60 + COUNT * 2, 2))
        report[f'others_s{slot}'] = others_lines(slot, mark[slot])[-3:]
    # 2. Names: labels for every body, and what a stand-in reads of the names.
    by_default = [status(s)['labels_shown'] for s in (0, 1)]
    report['labels_default'] = by_default
    for slot in (0, 1):
        ds(slot, 'cmd', 'puppet.ride', 'tag', 'all')
    for slot in (0, 1):
        check(f'tag_all_taken_s{slot}', until(lambda slot=slot: 'TAG test: a label for every shown body (no limit)' in log(slot)[mark[slot]:], 15))
        check(f'labels_for_every_body_s{slot}', until(lambda slot=slot: status(slot)['labels_shown'] >= COUNT + 1, 30, 2))
        check(f'label_line_per_standin_s{slot}', until(lambda slot=slot: all(f'TAG player {i} shown' in log(slot) for i in standin_ids), 30))
    # 3. Group features with the crowd near.
    marks = [len(log(0)), len(log(1))]
    ds(0, 'pad', 'tap C', 'wait 500', 'tap C', 'key X 600', 'key X+1 200', 'wait 1000')
    check('quick_chat_reached_visitor_in_crowd', until(lambda: 'QUICKCHAT from Host Sam: Ready' in log(1)[marks[1]:], 25, .5) and 'QUICKCHAT sent: Ready' in log(0)[marks[0]:])
    ds(0, 'pad', 'key B 700', 'wait 1000')
    check('host_ping_reached_visitor_in_crowd', until(lambda: re.search(r'PING from Host Sam at ', log(1)[marks[1]:]), 20))
    ds(1, 'pad', 'key B 700', 'wait 1000')
    check('visitor_ping_reached_host_in_crowd', until(lambda: re.search(r'PING from Visiting Sam at ', log(0)[marks[0]:]), 20))
    # 4. The soak: nothing stops, the relay lines keep coming.
    relay_before = [len(relay_lines(s)) for s in (0, 1)]
    sizes = [len(log(s)) for s in (0, 1)]
    for _ in range(max(1, SOAK // 10)):
        time.sleep(10)
        live.alive()
    check('both_alive_through_soak', live.alive())
    check('logs_grew_through_soak', all(len(log(s)) > sizes[s] for s in (0, 1)))
    for slot in (0, 1):
        lines = relay_lines(slot)
        report[f'relay_s{slot}'] = lines[-2:]
        check(f'relay_lines_kept_coming_s{slot}', len(lines) >= relay_before[slot] + 2)
        check(f'relay_near_whole_crowd_s{slot}', bool(lines) and int(lines[-1][0]) == COUNT + 1)
        check(f'relay_nothing_malformed_s{slot}', bool(lines) and all(int(m) == 0 for _, m in lines[-3:]))
    # 5. The stand-ins leave.
    gone = [len(log(0)), len(log(1))]
    (live.run / 'swarm.stop').write_text('stop')
    swarm.wait(timeout=60)
    for slot in (0, 1):
        check(f'crowd_left_s{slot}', until(lambda slot=slot: any(l[0] == 1 and l[1] == 1 for l in others_lines(slot, gone[slot])), 60, 2))
    out = (live.run / 'swarm.out').read_text(errors='replace')
    names = dict((int(i), n) for i, n in re.findall(r'SWARM name id=(\d+) "(.*?)"', out))
    report['standin_view_of_names'] = {str(k): v for k, v in sorted(names.items())[:8]}
    check('standins_read_real_names', names.get(201) == 'Host Sam' and names.get(202) == 'Visiting Sam')
    check('standins_read_each_others_names', all(names.get(i) == f'Sam {i}' for i in standin_ids))
    report['standins_heard_pings'] = len(re.findall(r'SWARM signal id=\d+ from=20[12] ', out))
    check('alive', live.alive())
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    if swarm is not None and swarm.poll() is None:
        swarm.terminate()
    runtime.cleanup(mods, originals, check)
    live.finish()
