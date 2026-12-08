#!/usr/bin/env python3
"""The live web dashboard against two real games: an owner's browser token opens its JSON, and its players, positions,
structures, events and health match the games and the server.

Two group-play copies on openstrand-server (friends rules, `dashboard=owner`) with an owner key made for this run
(openstrand-server keygen, `--owner PUBLIC_KEY`; the secret stays in a private folder removed at the end,
DASHBOARD_OWNER_DIR overrides where). ep3-28h in both copies.
  1. The page `/dashboard` and its script are served (status 200, no-store, a Content-Security-Policy, no world data in
     them); the data call is refused without a token, with a game's notice token and with a made-up token.
  2. The owner mints a browser token (`dashboard-token`, signed with the owner's key) and reads `/coop/dashboard`.
  3. Players: the relay's online names are exactly the two games'; their positions follow `puppet.ride goto` to known places
     (within 8 m, in the game's axes). Health: the relay snapshot counts two players.
  4. Structures: a stand-in builder (Ann) builds a ladder on the server; both games get a construction record for its online
     id, and the dashboard lists it with kind ladder, builder Ann, its place, its likes (the server's) and, after a `level`
     event for it, its level.
  5. Events: a `mule` world event posted by the stand-in is listed with its key, value and poster.
  6. Rules: `dashboard=players` lets a game's notice token read the dashboard (and it still lists the ladder, which is
     served to that player); `dashboard=off` refuses the owner's browser token.
Documented assumptions, none proven by this script (a live run settles them):
  * The dashboard's player positions are the games' presence in metres in the game's own axes (x east, y north, z up),
    refreshed by the relay every second or so (`positions` are at most 5 s old); the goto targets are taken as the truth.
  * A stand-in's `mule` event with an arbitrary key is accepted by the server (rule `enemies` is on under friends) and
    listed whatever the games do.
  * As serverrules: the game makes a record for a served ladder; the upload is a gateway `createObject`.
Not proven (live.skip): the page's rendering in a browser (Connect, the map, the tables) is not looked at: only the
served files, headers and the JSON the page polls; and the launcher's own Server owner window button for the token.
Usage: dskit smoke dashboard TAG [--dry|--plan].
"""
from feature_smoke import entry
entry('dashboard', __doc__, __file__)
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import time
import traceback
from group_live import Live, until, ACCOUNTS, NAMES, PY, level_key

live = Live('dashboard', sys.argv[1], 48012)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log
EXE = live.mod / 'world/build/openstrand-server.exe'
OWNER_DIR = Path(os.environ.get('DASHBOARD_OWNER_DIR') or live.run.with_name(live.run.name + '-owner'))
HERE = (1168.0, 560.0, 198.16)   # where the host stands in the Episode 3 save (zipline_smoke, livebuild_smoke)
PLACES = ((1168.0, 560.0, 198.16), (1190.0, 575.0, 198.16))   # where each game is put, 27 m apart


def configure(c, slot):
    c.update(online_server=f'http://127.0.0.1:{live.port}/{live.key}/k/{ACCOUNTS[slot]}/auth/ds', build_received=True)


def keygen():
    OWNER_DIR.mkdir(parents=True, exist_ok=True)
    made = subprocess.run([str(EXE), 'keygen', '--out', 'owner.key'], cwd=OWNER_DIR, capture_output=True, text=True, timeout=60)
    if made.returncode or not re.fullmatch(r'[0-9a-f]{64}', made.stdout.strip()):
        raise RuntimeError('keygen: ' + (made.stderr or made.stdout)[-200:])
    return made.stdout.strip()


def owner(method, call, body=None):
    args = [str(EXE), 'call', '--key', 'owner.key', '--port', str(live.port), '--prefix', live.key, method, call]
    if body is not None:
        args.append(json.dumps(body))
    done = subprocess.run(args, cwd=OWNER_DIR, capture_output=True, text=True, timeout=60)
    if done.returncode:
        raise RuntimeError(f'owner {call}: exit {done.returncode}: ' + (done.stdout + done.stderr)[-300:])
    return json.loads(done.stdout)


def page(path):
    """A served file of the dashboard (not JSON, so not live.http): status, lower-cased headers and text."""
    code = ("import json,sys,urllib.request as u\nr=u.urlopen(u.Request(sys.argv[1]),timeout=8)\n"
            "print(json.dumps(dict(status=r.status,headers={k.lower():v for k,v in r.headers.items()},body=r.read().decode())))")
    done = subprocess.run(PY + ['-c', code, f'http://127.0.0.1:{live.port}/{live.key}{path}'], capture_output=True, text=True, timeout=25)
    if done.returncode:
        raise RuntimeError('HTTP ' + path + ': ' + done.stderr[-300:])
    return json.loads(done.stdout)


def dash(token):
    return live.http('GET', '/coop/dashboard', token=token, header='X-Coop-Token')


def refused(token):
    try:
        dash(token)
    except RuntimeError as error:
        return '403' in str(error) or '401' in str(error)
    return False


def near(a, b, metres=8.0):
    return abs(a[0] - b[0]) <= metres and abs(a[1] - b[1]) <= metres


def goto(slot, x, y, z):
    for _ in range(6):
        mark = len(log(slot))
        ds(slot, 'cmd', 'puppet.ride', 'goto', str(x), str(y), str(z))
        answer = until(lambda: re.search(r'^RIDE goto (done|refused)', log(slot)[mark:], re.M), 10)
        if answer and answer.group(1) == 'done':
            return True
        time.sleep(5)
    return False


def record(slot, oid):
    return [r for r in live.records(slot) if r[4] == oid and r[3] in (1, 2) and r[2] == 2]


try:
    pub = keygen()
    live.setup(configure, server_args=['--owner', pub])
    # -- 1. the page and the closed door -----------------------------------------------------------------------------
    shell, script = page('/dashboard'), page('/dashboard.js')
    check('page_served', shell['status'] == 200 and 'live dashboard' in shell['body'] and script['status'] == 200)
    check('page_headers_hold', shell['headers'].get('cache-control') == 'no-store' and 'content-security-policy' in shell['headers'])
    check('page_holds_no_world_data', not any(n in shell['body'] + script['body'] for n in NAMES) and 'https://' not in shell['body'])
    check('refused_without_token', refused(''))
    check('refused_for_a_game_token_under_owner_rule', refused(live.tokens[0]))
    check('refused_for_a_made_up_token', refused('not-a-token'))
    # -- 2. the owner's browser token --------------------------------------------------------------------------------
    token = owner('POST', 'dashboard-token').get('token')
    live.require('browser_token_minted', token)
    first = dash(token)
    live.require('dashboard_reads_with_token', first.get('format') == 1)
    # -- 3. players, positions, health ---------------------------------------------------------------------------------
    for slot in (0, 1):
        live.require(f'goto_done_s{slot}', goto(slot, PLACES[slot][0], PLACES[slot][1], PLACES[slot][2]))
    def positions():
        d = dash(token)
        by = {p['name']: p for p in d['positions']}
        if all(n in by for n in NAMES) and all(near((by[n]['x'], by[n]['y']), PLACES[i]) for i, n in enumerate(NAMES)):
            return by
        return None
    seen = until(positions, 60, 3)
    d = dash(token)
    report['players'], report['positions'] = d['players'], d['positions']
    check('players_are_the_two_games', sorted(p['name'] for p in d['players']) == sorted(NAMES))
    check('positions_follow_the_games', seen)
    check('health_counts_both_games', until(lambda: dash(token)['health']['relay']['players'] == 2, 20) and dash(token)['health']['connections'] >= 1)
    # -- 4. a structure: a stand-in builds a ladder ------------------------------------------------------------------
    ann = live.http('GET', '/k/annsam/auth/ds?provider=steam&display_name=Ann&code=00')
    body = dict(x=0, y=0, m=0, t='l', px=int(HERE[0] * 100), py=int(HERE[1] * 100), pz=int(HERE[2] * 100), rx=0, ry=0, rz=0, exp=2, q=226, st='', lp=0)
    oid = live.http('POST', '/gate/e/createObject', body, ann['session']['token']).get('id')
    live.require('ladder_built_by_ann', oid)
    for slot in (0, 1):
        live.require(f'ladder_in_game_s{slot}', until(lambda: record(slot, oid), 90, 4))
    notice = live.http('POST', '/coop/notice-token', {'player': 'annsam'}).get('token')
    live.require('stand_in_notice_token', notice)
    posted = live.http('POST', '/coop/events', {'kind': 'level', 'key': level_key(oid), 'value': 2}, token=notice, header='X-Coop-Token')
    report['level_event'] = posted
    structures = lambda: [s for s in dash(token)['structures'] if s['kind'] == 'ladder' and s['builder'] == 'Ann']
    row = until(lambda: next(iter(structures()), None), 30)
    report['structure'] = row
    check('structure_listed_with_builder', bool(row) and len(structures()) == 1)
    check('structure_at_its_place', bool(row) and abs(row.get('x', -1e9) - HERE[0]) <= 1 and abs(row.get('y', -1e9) - HERE[1]) <= 1)
    check('structure_likes_match_server', bool(row) and row.get('likes') == live.http('GET', '/coop/mine?player=annsam')['objects'][0]['likes'])
    check('structure_level_from_event', until(lambda: (next(iter(structures()), None) or {}).get('level') == 2, 20))
    # -- 5. an event ---------------------------------------------------------------------------------------------------
    live.http('POST', '/coop/events', {'kind': 'mule', 'key': 777, 'value': 1}, token=notice, header='X-Coop-Token')
    mule = lambda: [e for e in dash(token)['events'] if e['kind'] == 'mule' and e['key'] == 777]
    got = until(mule, 20)
    check('event_listed_with_poster', len(got) == 1 and got[0]['value'] == 1 and got[0]['by'] == 'Ann')
    # -- 6. the rule -----------------------------------------------------------------------------------------------------
    owner('POST', 'owner/policy', {'set': ['dashboard=players']})
    as_player = dash(live.tokens[0])
    check('players_rule_opens_it_to_a_game_token', as_player.get('format') == 1 and any(s['builder'] == 'Ann' and s['kind'] == 'ladder' for s in as_player['structures']))
    owner('POST', 'owner/policy', {'set': ['dashboard=off']})
    check('off_refuses_the_browser_token', refused(token))
    live.skip('browser_rendering', 'the page is fetched and its JSON read, not drawn in a browser: Connect, the map and the tables are not looked at')
    check('alive', live.alive())
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    shutil.rmtree(OWNER_DIR, ignore_errors=True)   # the owner's secret key
    runtime.cleanup(mods, originals, check)
    live.finish()
