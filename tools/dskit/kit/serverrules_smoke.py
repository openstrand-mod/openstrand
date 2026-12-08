#!/usr/bin/env python3
"""Public rules under owner review: B's ladder reaches the host's game only after the owner accepts it, B's withdrawal
leaves a remnant that stays, and removing all of B's builds takes it out of the host's game.

Two group-play copies on openstrand-server with the Public preset's two review rules, `accept_offers=review` and
`withdrawal=stay`, and an owner key made for this run (openstrand-server keygen, `--owner PUBLIC_KEY`; the secret stays in a
private folder removed at the end, SERVERRULES_OWNER_DIR overrides where). ep3-28h in both copies.
  1. B (s1, account visitsam) uploads a ladder through its own gateway session. The server holds it for the owner
     (`/coop/mine`: waiting, waiting_for owner; the owner's review list names it), B's game logs a `STRAND told` line,
     the server serves it to nobody (`/coop/built` with the host's notice token) and the host's game (s0) has no
     construction record for it.
  2. The owner accepts it (`owner/review {"accept":ID}`): it is served to the host, the host's game gets the record, B's
     game logs a second `STRAND told` line (shared now).
  3. B withdraws it (`/coop/withdraw`): `remnants` 1, `removed` 0, state `remnant`, and the ladder stays in the host's game.
  4. B uploads a second ladder (waiting for review); the owner removes all of B (`owner/remove-player`): both objects
     counted, B has nothing left on the server and the host's game no longer has the first ladder.
Documented assumptions, none proven by this script (a live run settles them):
  * The upload is B's gateway `createObject` (what the game sends for a build), not a build made in B's game menu.
  * The game makes a record for a served ladder as it does for a served shelter or zipline (livebuild_smoke, zipline_smoke):
    the host's record is found by its online id in `world_records.py` (owner 2 = another porter's, state 1 or 2).
  * The games ask the server about built objects every few seconds (`wait_ms` 3000); a 15 s window is taken as long
    enough to say the ladder is not shown before the review.
  * `strand_notices` makes the mod log `STRAND told N line(s)` once per change of state of B's objects (5 s poll).
Not proven (live.skip): the launcher's Server owner window (Accept selected, Withdraw selected, Remove all of player) is not
driven: the same owner calls go through `openstrand-server call` with the owner's key; and the Public preset as a whole
(identity keys, `world=server`, members only) is not used, because the games sign in by `/k/NAME` which identity keys
refuse.
Usage: dskit smoke serverrules TAG [--dry|--plan].
"""
from feature_smoke import entry
entry('serverrules', __doc__, __file__)
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import time
import traceback
from group_live import Live, until, ACCOUNTS

live = Live('serverrules', sys.argv[1], 48010)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log
EXE = live.mod / 'world/build/openstrand-server.exe'
OWNER_DIR = Path(os.environ.get('SERVERRULES_OWNER_DIR') or live.run.with_name(live.run.name + '-owner'))
HERE = (1168.0, 560.0, 198.16)   # where the host stands in the Episode 3 save (zipline_smoke, livebuild_smoke)


def configure(c, slot):
    c.update(online_server=f'http://127.0.0.1:{live.port}/{live.key}/k/{ACCOUNTS[slot]}/auth/ds', build_received=True)


def keygen():
    """The owner's key pair for this run: the secret in OWNER_DIR (read by the Windows server tool), the public key returned."""
    OWNER_DIR.mkdir(parents=True, exist_ok=True)
    made = subprocess.run([str(EXE), 'keygen', '--out', 'owner.key'], cwd=OWNER_DIR, capture_output=True, text=True, timeout=60)
    if made.returncode or not re.fullmatch(r'[0-9a-f]{64}', made.stdout.strip()):
        raise RuntimeError('keygen: ' + (made.stderr or made.stdout)[-200:])
    return made.stdout.strip()


def owner(method, call, body=None):
    """One signed owner call (openstrand-server call, the tool the launcher's Server owner window stands in for)."""
    args = [str(EXE), 'call', '--key', 'owner.key', '--port', str(live.port), '--prefix', live.key, method, call]
    if body is not None:
        args.append(json.dumps(body))
    done = subprocess.run(args, cwd=OWNER_DIR, capture_output=True, text=True, timeout=60)
    if done.returncode:
        raise RuntimeError(f'owner {call}: exit {done.returncode}: ' + (done.stdout + done.stderr)[-300:])
    return json.loads(done.stdout)


def ladder_body(dx):
    return dict(x=0, y=0, m=0, t='l', px=int((HERE[0] + dx) * 100), py=int(HERE[1] * 100), pz=int(HERE[2] * 100),
                rx=0, ry=0, rz=0, exp=2, q=226, st='', lp=0)


def host_record(oid):
    """The host's game's construction record of another porter's served object with this online id, or []."""
    return [r for r in live.records(0) if r[4] == oid and r[3] in (1, 2) and r[2] == 2]


def served_to_host():
    return [o['id'] for o in live.http('GET', '/coop/built', token=live.tokens[0], header='X-Coop-Token')['objects']]


def mine():
    return {o['id']: o for o in live.http('GET', '/coop/mine?player=visitsam')['objects']}


def told(slot, mark):
    return len(re.findall(r'^STRAND told [1-9]', log(slot)[mark:], re.M))


try:
    pub = keygen()
    live.setup(configure, server_args=['--owner', pub, '--policy-set', 'accept_offers=review', '--policy-set', 'withdrawal=stay'])
    settings = {s['key']: s['value'] for s in live.http('GET', '/coop/policy')['settings']}
    check('rules_review_and_stay', settings.get('accept_offers') == 'review' and settings.get('withdrawal') == 'stay')
    live.require('owner_key_accepted', owner('GET', 'owner/players').get('players') is not None)
    try:
        live.http('GET', '/coop/owner/players')
        unsigned = False
    except RuntimeError as error:
        unsigned = 'HTTP' in str(error)
    check('owner_calls_need_the_key', unsigned)
    # -- 1. B builds a ladder: it waits for the owner ------------------------------------------------------------------
    mark = len(log(1))
    oid = live.gateway(1, 'createObject', ladder_body(6)).get('id')
    live.require('ladder_uploaded', oid)
    item = mine().get(oid, {})
    check('ladder_waits_for_owner', item.get('state') == 'waiting' and item.get('waiting_for') == 'owner' and item.get('kind') == 'ladder')
    waiting = {w['id']: w for w in owner('GET', 'owner/review')['waiting']}
    check('review_list_names_it', waiting.get(oid, {}).get('waiting_for') == 'owner' and waiting.get(oid, {}).get('kind') == 'ladder')
    check('builder_told_it_waits', until(lambda: told(1, mark) >= 1, 30))
    check('server_serves_it_to_nobody_yet', oid not in served_to_host())
    check('host_game_does_not_show_it_before_accept', not until(lambda: host_record(oid), 15))
    # -- 2. the owner accepts it ---------------------------------------------------------------------------------------
    accepted = owner('POST', 'owner/review', {'accept': oid})
    check('owner_accepted_it', accepted.get('accepted') == 1 and oid not in [w['id'] for w in accepted.get('waiting', [])])
    check('shared_state_after_accept', mine().get(oid, {}).get('state') == 'shared')
    check('server_serves_it_to_host_after_accept', until(lambda: oid in served_to_host(), 15))
    check('host_game_shows_it_after_accept', until(lambda: host_record(oid), 90, 4))
    check('builder_told_it_is_shared', until(lambda: told(1, mark) >= 2, 30))
    # -- 3. B withdraws it: a remnant that stays -----------------------------------------------------------------------
    withdrawn = live.http('POST', '/coop/withdraw', {'player': 'visitsam', 'object': oid})
    check('withdraw_makes_a_remnant', withdrawn.get('remnants') == 1 and withdrawn.get('removed') == 0)
    check('state_is_remnant', mine().get(oid, {}).get('state') == 'remnant')
    time.sleep(10)
    check('remnant_stays_in_host_game', host_record(oid) and oid in served_to_host())
    # -- 4. the owner removes all of B's builds ------------------------------------------------------------------------
    second = live.gateway(1, 'createObject', ladder_body(-6)).get('id')
    live.require('second_ladder_uploaded', second and second != oid)
    pid = live.http('GET', '/coop/me?player=visitsam')['player']
    removed = owner('POST', 'owner/remove-player', {'player': pid})
    check('remove_player_took_both', removed.get('removed') == 2)
    check('nothing_left_of_B_on_server', not mine())
    row = next((p for p in owner('GET', 'owner/players')['players'] if p['id'] == pid), {})
    check('owner_list_shows_no_builds', row.get('shared') == 0 and row.get('waiting') == 0 and row.get('remnants') == 0)
    check('ladder_gone_from_host_game', until(lambda: not host_record(oid), 90, 4))
    check('server_serves_it_no_more', oid not in served_to_host())
    live.skip('server_owner_window', "the launcher's Server owner window is not driven; the same owner calls are made with openstrand-server call")
    live.skip('whole_public_preset', 'identity keys, world=server and members-only builds are not used: the games sign in by /k/NAME')
    check('alive', live.alive())
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    shutil.rmtree(OWNER_DIR, ignore_errors=True)   # the owner's secret key
    runtime.cleanup(mods, originals, check)
    live.finish()
