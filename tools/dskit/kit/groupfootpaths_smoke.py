#!/usr/bin/env python3
"""Footpaths walked by another player reach both games through the server, and the mod makes each game ask for them.

Usage: groupfootpaths_smoke.py TAG [--dry|--plan].
Two copies on the loopback openstrand-server (rule `footpaths=everyone`), ep3-28h, `group_footpaths` on in both. The
walker is a stand-in player (a third account, Walker Sam) who uploads three walks of one route with the game's own
call (`createRoad` through the gateway), at the area and location the games themselves ask about (learnt from the
server's trace of their first `findQpidObjects` with a road part `ro`, so the walks touch what a game asks for). Once
both mods have logged their first read (`FOOTPATH the server lists N walks`, which makes the next new walk news), the
server must list the three walks to each game and none to the walker (`GET .../coop/footpaths`), each mod must log
`FOOTPATH the server has new walks of others: the game asks for the walks near its porter` (the road manager's ask-again
byte written after the byte-for-byte code check; a refusal is `FOOTPATH unavailable|not asked` and fails the check), and
the server's own log (`events.log`, "footpaths for NAME: K of N near area Q") must show each game then asking for roads
near its porter and being handed some: that line only exists when that game's findQpidObjects with `ro` came.
Assumptions (not confirmable from code): the games send `findQpidObjects` with an `ro` object (area `q`, location `rlid`,
`ver`) once after the load, readable in the server's trace; the two location ids of the stand-in's walk (the asked
`rlid` and the next number) may not be the game's own locations, in which case the game takes no walk (the fetch,
`getRoadData`, is only recorded as information in the report, never judged); nothing is walked by a real porter.
Left unproven: that a real porter's own walk is uploaded and handed on, and that a received walk is drawn on the ground or
the map (the game's use of it is unknown).
"""
from feature_smoke import entry
entry('groupfootpaths', __doc__, __file__)
import re
import time
import traceback
from group_live import Live, until
live = Live('groupfootpaths', __import__('sys').argv[1], 47992)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log

def configure(c, slot):
    c.update(group_footpaths=True)

PATH = 'QUJDREVGR0hJSktMTU5PUFFSU1RVVldYWVo0NTY3ODk='   # a base64 text of 24..262144 characters (the server keeps it as sent)
NAMES = ('Host Sam', 'Visiting Sam')
ASKED = r'FOOTPATH the server has new walks of others: the game asks for the walks near its porter \((\d+)\)'

def server_log():
    path = live.run / 'events.log'
    return path.read_text(errors='replace') if path.exists() else ''

def game_ask():
    """(area, location, version) of the newest road ask a game made, from the server's trace, or None."""
    for row in reversed(live.trace().splitlines()):
        if '/gate/e/findQpidObjects' not in row:
            continue
        ro = re.search(r'\\?"ro\\?":', row)
        area = re.search(r'\\?"q\\?":\s*(\d+)', row)
        if not ro or not area:
            continue
        place = re.search(r'\\?"rlid\\?":\s*(\d+)', row[ro.start():])
        version = re.search(r'\\?"ver\\?":\s*(\d+)', row[ro.start():])
        return int(area[1]), int(place[1]) if place else 0, int(version[1]) if version else 4
    return None

def listed(token):
    return live.http('GET', '/coop/footpaths', token=token, header='X-Coop-Token')

try:
    live.setup(configure, ('--policy-set', 'footpaths=everyone'))
    live.require('footpath_on_both', until(lambda: all('FOOTPATH on:' in log(s) for s in (0, 1)), 60))
    live.require('first_read_in_both', until(lambda: all('FOOTPATH the server lists' in log(s) for s in (0, 1)), 40))
    ask = until(game_ask, 90)
    live.require('game_asked_for_roads', ask)
    area, here, ver = ask
    report['games_ask'] = dict(area=area, location=here, ver=ver)
    session = live.http('GET', '/k/walkersam/auth/ds?provider=steam&display_name=Walker%20Sam&code=00').get('session', {}).get('token', '')
    walker = live.http('POST', '/coop/notice-token', {'player': 'walkersam'}).get('token', '')
    start = here if here > 0 else 226
    marks, served = [len(log(s)) for s in (0, 1)], len(server_log())
    ids = []
    for _ in range(3):
        made = live.http('POST', '/gate/e/createRoad', dict(sid=start, eid=start + 1, aid=area, ver=ver, len=1200, hdif=30,
                         sq=area, eq=area, vq=[area], data=PATH), token=session)
        ids.append(made.get('id'))
    live.require('walker_walks_stored', all(ids) and len(set(ids)) == 3)
    report['walks'] = ids
    for slot in (0, 1):
        got = listed(live.tokens[slot])
        report[f'server_read_s{slot}'] = got
        check(f'server_lists_walks_to_s{slot}', got['on'] and got['count'] >= 3 and area in got['areas'])
    own = listed(walker)
    check('walkers_own_walks_not_handed_back', own['on'] and own['count'] == 0)
    for slot in (0, 1):
        check(f'mod_asks_game_again_s{slot}', until(lambda: re.search(ASKED, log(slot)[marks[slot]:]), 75))
        report[f'refusals_s{slot}'] = re.findall(r'FOOTPATH (?:unavailable|not asked): [^\n]*', log(slot)[marks[slot]:])[:3]
    for slot in (0, 1):
        asked = until(lambda: re.search(rf'footpaths for {NAMES[slot]}: (\d+) of (\d+) near area (\d+)', server_log()[served:]), 90)
        check(f'server_handed_walks_to_game_s{slot}', asked and int(asked[2]) >= 3 and int(asked[1]) >= 1)
        report[f'server_answer_s{slot}'] = asked.group(0) if asked else None
    report['games_fetched_walk'] = [i for i in ids if i and '/gate/e/getRoadData' in live.trace() and i in live.trace()]   # information only
    report['games_uploaded_own'] = re.findall(r'footpath \w+ walked by (Host Sam|Visiting Sam)', server_log())
    live.skip('walk_drawn', 'whether the game draws a received walk (worn path, map) has no read path; look at it by hand')
    live.skip('real_porter_walk', 'a porter walking between two facilities and the game uploading it is not driven here')
    check('alive', live.alive())
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
