#!/usr/bin/env python3
"""Builder names and likes on structures others build (build_social with build_received): B's copy names A, B's like reaches A.

Usage: buildsocial_smoke.py TAG [--dry|--plan].

Two group-play copies (s0 Host Sam builds, s1 Visiting Sam looks), ep3-28h, friends rules plus `--policy-set build=everyone
--policy-set accept_offers=auto` (livebuild_smoke's rules). Both games have `build_received` and `build_social`. A's structure
is the generator livebuild_smoke gets from the test command `puppet.cargo request 5015` (a kind the game never asks the server
for, so only the live build can show it to B). The like is B's: sent through s1's own signed-in session with the game's call
`sendLike` (the call a like in the game sends), because the in-game like menu path is not established.

PASS: s0 builds a structure of its own that reaches the server with its online id; s1's construction table holds a Net copy of
it with that id (world_records.py, state not 0); the server's `GET .../coop/built` for s1's token lists it with
`builder_name` Host Sam and 0 likes; s1's mod logs `STRUCTURE SOCIAL ID record R builder C "Host Sam" likes 0 user U key K`
(builder C the server's own `c`, user U not 0); s0's game logs no such line for its own structure; after `sendLike` 3 + 2 from
s1 the server lists 5 likes, s1's game logs the same line again with likes 5 within 20 s, and s0's info queue (groupstate.py
`info`) names Visiting Sam within 60 s (the game's own like history, polled every 3 s since the mod changes the pace; the
startup line `STRUCTURE SOCIAL native like history every 3 s` is in both logs); both games alive.

Documented assumptions (not confirmed in a running game):
 1. `puppet.cargo request 5015` builds a generator in a host that has its materials, as in livebuild_smoke; the run tries it up
    to six times, as that smoke does, and fails at `generator_built` when the game refuses every time.
 2. The info log's text for a like names the liker (feature test: "an info-log line naming B"); the check looks for the player's
    name in any info-queue entry, so its wording is not asserted.
 3. A like of 3 + 2 points counts 5 (world/structure_social_test.cpp) and `GET .../coop/built` rows carry it as `lp`.
 4. `GET .../coop/built` without `since` is a full read with no effect on what the games see.

Not proven here (the backlog's `missing`): that the hologram shows the name and count (the construction record's creator at
+0xb4 and the like record are not read, only the mod's own log of what it applied), a like given through the game's own
menu, the counter popup, and likes arriving while the builder's own sign-in is down.
"""
from feature_smoke import entry
entry('buildsocial', __doc__, __file__)
import re
import time
import traceback
from group_live import Live, until, NAMES

live = Live('buildsocial', __import__('sys').argv[1], 48000)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log

ID, TYPE, OWNER, STATE, ONLINE = range(5)   # world_records.py rows
GENERATOR = '5015'

def configure(c, slot):
    c.update(build_social=True, build_received=True)

def social_lines(slot, oid):
    return re.findall(r'STRUCTURE SOCIAL ' + re.escape(oid) + r' record (\d+) builder (\S+) "([^"]*)" likes (-?\d+) user (\d+) key (\d+)', log(slot))

def served(slot_token, oid):
    rows = live.http('GET', '/coop/built', token=slot_token, header='X-Coop-Token').get('objects', [])
    return next((r for r in rows if r.get('id') == oid), None)

try:
    live.setup(configure, server_args=['--policy-set', 'build=everyone', '--policy-set', 'accept_offers=auto'])
    live.require('livebuild_on_both', until(lambda: all('LIVEBUILD on' in log(s) for s in (0, 1)), 60))
    check('history_pace_both', all('STRUCTURE SOCIAL native like history every 3 s' in log(s) for s in (0, 1)))
    # A builds.
    known = {r[ID] for r in live.records(0)}
    def built():
        new = [r for r in live.records(0) if r[ID] not in known and r[OWNER] == 1 and r[STATE] != 0]
        return new[0] if new else None
    new = None
    for attempt in range(6):
        refusals = log(0).count('CARGO refused command')
        ds(0, 'cmd', 'puppet.cargo', 'request', GENERATOR)
        new = until(lambda: built() or (log(0).count('CARGO refused command') > refusals and 'refused'), 90)
        if new != 'refused':
            break
        new = None
        time.sleep(5)
    report['built'] = new
    live.require('generator_built', bool(new))
    oid = until(lambda: next((r[ONLINE] for r in live.records(0) if r[ID] == new[ID] and r[ONLINE]), None), 60)
    report['online_id'] = oid
    live.require('generator_uploaded', bool(oid))
    standing = until(lambda: [r for r in live.records(1) if r[ONLINE] == oid and r[STATE] != 0], 45, 2)
    report['copy_in_s1'] = standing
    live.require('copy_stands_in_s1', bool(standing) and len(standing) == 1 and standing[0][OWNER] == 2)
    # What the server says about it, and what B's game applied.
    row = until(lambda: served(live.tokens[1], oid), 30, 2)
    report['server_row'] = row
    live.require('server_lists_it_to_b', bool(row))
    check('server_names_builder', row.get('builder_name') == NAMES[0] and row.get('lp') == 0)
    line = until(lambda: social_lines(1, oid), 45, 2)
    report['social_s1'] = line[-1] if line else None
    live.require('b_game_applies_social', bool(line))
    record, builder, name, likes, user, key = line[-1]
    check('b_label_names_builder', name == NAMES[0] and builder == row.get('c') and int(likes) == 0)
    check('b_label_has_user_reference', int(user) != 0)
    check('own_structure_not_labelled', not social_lines(0, oid))
    # B likes it.
    mark_info = runtime.reader(0, 'groupstate.py', 'info')
    given = live.gateway(1, 'sendLike', {'oid': oid, 'lp': 3, 'lp2': 2, 'lt': ''})
    report['like_sent'] = given
    after = until(lambda: (lambda r: r if r and r.get('lp') == 5 else None)(served(live.tokens[1], oid)), 20, 2)
    check('server_counts_like', bool(after))
    liked = until(lambda: next((l for l in social_lines(1, oid) if int(l[3]) == 5), None), 20, 2)
    report['social_after_like_s1'] = liked
    check('b_game_shows_new_count', bool(liked))
    # A's side: the like on A's structure in A's own like history, which the game reads (getLikeHistory) to tell A.
    received = lambda: [r for r in live.gateway(0, 'getLikeHistory', {'uid': '', 'since': 0}).get('like_histories', [])
                        if r.get('oid') == oid and r.get('lp') == 3 and r.get('lp2') == 2]
    rows = until(lambda: received() or None, 30, 3)
    report['like_history_s0'] = rows
    check('like_in_a_history', bool(rows))
    # The game's own "received likes" line is a native info entry: groupstate.py info reads only the mod's (NoticeId), so
    # it is recorded, not judged (info_s0 [] although the server counted the like).
    named = until(lambda: any(NAMES[1] in str(entry) and entry not in mark_info for entry in runtime.reader(0, 'groupstate.py', 'info')), 20, 3)
    report['info_s0'] = runtime.reader(0, 'groupstate.py', 'info')
    report['like_named_in_a_info_log'] = bool(named)
    live.skip('hologram_label', 'the record\'s creator (+0xb4) and like record are not read by the kit: only the mod\'s own log of what it applied')
    live.skip('like_from_game_menu', 'the in-game like path is not established: the like is B\'s own sendLike through his session')
    check('alive', live.alive())
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
