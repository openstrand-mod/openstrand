#!/usr/bin/env python3
"""Deliveries made together (group_together; the server's rule together): the server credits the helper once, his game tells him.

Usage: grouptogether_smoke.py TAG [--dry|--plan].

Two group-play copies (s0 Host Sam the porter, s1 Visiting Sam the helper), ep3-28h, the friends rules (together on,
identity none). Both stand within 30 m (s1 is moved beside s0 when they are not). The delivery itself is said to the server
through the porter's own notice token, with the body the porter's game would send (mod together.cpp `body`: order, number,
cases, premium, place, helpers), because no kit step completes a real order with a hand-in at a terminal. Everything after
that is the real thing: the server's own record of the relay's places decides who was near, the helper's game reads its
credits and tells him once, the like reaches his like history.

PASS: the rule is on and the helper has no credit before; a delivery said with an unseen helper credits nobody (`not near`);
the delivery said with the helper credits exactly him with 3 likes (cases 3, not premium) and refuses nobody; the same
delivery said again credits nobody (`already credited`); the helper's game logs `TOGETHER credited: delivered with
Host Sam, order 36330, 3 cases, 3 likes` exactly once; the porter's game logs no credit; the helper's like history on the
server holds one `together` entry of 3 points; both games alive. Optional: the players near in the last minute in the porter's
mod_status (`group_together.near`, only counted while the game has an order list to look at).

Documented assumptions (nothing here was confirmed in a running game):
 1. Under the friends rules the server's identity is none: the ids and the porter's place are taken from the
    server's own `GET .../coop/map`, which lists every player, the caller too (others_map skips his own name; each has `id`, `x`, `y`, `z` in
    game metres, Z up; the rule `map` is on in friends), never guessed from the config's player_id.
 2. The server's places (relay spots) and `/coop/map` use the same axes as the `x`,`y`,`z` of a said delivery (together.cpp
    sends the porter's place in "the game's axes, as the server keeps places").
 3. The helper's game polls its credits every 5 s (togetherWaitMs) and the first read tells credits of the last five minutes.
 4. The info-log text is the mod's note line (`TOGETHER credited: ...`), the order printed in hex.
 5. `puppet.ride goto` (after `puppet.ride on`) puts a porter at the given x y z (the camp smokes do the same).

Not proven here (the backlog's `missing`): a real hand-in at a terminal (the order record's state 16 or result 4 read, the
porter's own `TOGETHER order ... completed here` line and `TOGETHER the server credited` line, the info-log credit line in
the game's own text), and what the helper's game does with the like-history entry after his next sign-in.
"""
from feature_smoke import entry
entry('grouptogether', __doc__, __file__)
import math
import re
import time
import traceback
from group_live import Live, until, NAMES

live = Live('grouptogether', __import__('sys').argv[1], 47996)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log

ORDER, NUMBER, CASES = 0x36330, 414, 3
CREDIT = r'TOGETHER credited: delivered with (.+?), order ' + format(ORDER, 'x') + r', (\d+) cases, (\d+) likes'

def configure(c, slot):
    c.update(group_together=True, strand_notices=True)

def others_map(slot):
    """The other player as the server's map lists him for SLOT's notice token: the relay id and the place."""
    answer = live.http('GET', '/coop/map', token=live.tokens[slot], header='X-Coop-Token')
    # Under identity none the map lists the caller too (world/map_test.cpp): take the player who is not SLOT's own.
    return next((p for p in answer.get('players', []) if p.get('name') != NAMES[slot]), None) if answer.get('on') else None

def distance(a, b):
    return math.dist((a['x'], a['y'], a['z']), (b['x'], b['y'], b['z']))

def say(helpers, order, place):
    body = {'order': order, 'number': NUMBER, 'cases': CASES, 'premium': False, 'x': place['x'], 'y': place['y'], 'z': place['z'],
            'helpers': helpers, 'me': 201}
    return live.http('POST', '/coop/together', body, token=live.tokens[0], header='X-Coop-Token')

try:
    live.setup(configure)
    live.require('together_on_s0', until(lambda: 'TOGETHER on (group play)' in log(0), 60))
    live.require('together_on_s1', until(lambda: 'TOGETHER on (group play)' in log(1), 60))
    # Both within 30 m, as the server sees them (relay spots, one a second).
    def seen():
        helper, porter = others_map(0), others_map(1)
        return (helper, porter) if helper and porter else None
    live.require('server_lists_both', until(seen, 60, 2))
    helper, porter = seen()
    report['places'] = {'helper': helper, 'porter': porter}
    if distance(helper, porter) > 20:
        ds(0, 'cmd', 'puppet.ride', 'on'); time.sleep(3)
        ds(1, 'cmd', 'puppet.ride', 'on'); time.sleep(3)
        ds(1, 'cmd', 'puppet.ride', 'goto', *(str(round(v, 1)) for v in (porter['x'] + 4, porter['y'], porter['z'])))
        until(lambda: 'RIDE goto done' in log(1), 30)
        def together():
            h, p = seen() or (None, None)
            return (h, p) if h and p and distance(h, p) <= 20 else None
        live.require('both_within_20m', until(together, 40, 2))
        helper, porter = together()
    check('both_within_30m', distance(helper, porter) <= 30)
    helper_id = int(helper['id'])
    report['helper_relay_id'] = helper_id
    # The relay ids the games name in their own logs: the same numbers (information, the server's list is the judge).
    report['ids_in_s0_log'] = sorted(set(re.findall(r'OTHERS player (\d+) is near', log(0))))
    credits = live.http('GET', '/coop/together?me=202', token=live.tokens[1], header='X-Coop-Token')
    check('rule_together_on', bool(credits.get('on')) and bool(credits.get('known')))
    check('no_credit_before', not credits.get('credits'))
    mark0, mark1 = len(log(0)), len(log(1))
    # A delivery said with a helper the relay never saw: nobody credited.
    far = say([helper_id + 999], ORDER + 1, porter)
    report['said_unseen_helper'] = far
    check('unseen_helper_refused', not far.get('credited') and [r.get('why') for r in far.get('refused', [])] == ['not near'])
    # The delivery with the helper near: credited once.
    first = say([helper_id], ORDER, porter)
    report['said_first'] = first
    check('server_credits_helper', [c['id'] for c in first.get('credited', [])] == [helper_id] and not first.get('refused'))
    check('credit_is_three_likes', [c.get('likes') for c in first.get('credited', [])] == [min(max(CASES, 1), 10)])
    again = say([helper_id], ORDER, porter)
    report['said_again'] = again
    check('repeat_credits_nobody', not again.get('credited') and [r.get('why') for r in again.get('refused', [])] == ['already credited'])
    # The helper's game reads its credits and tells him, once.
    told = until(lambda: re.search(CREDIT, log(1)[mark1:]), 45, 1)
    check('helper_game_logs_credit', bool(told))
    if told:
        check('credit_names_porter', told.group(1) == NAMES[0] and told.group(3) == '3')
    time.sleep(12)
    check('helper_told_once', len(re.findall(CREDIT, log(1)[mark1:])) == 1)
    check('porter_not_told', 'TOGETHER credited:' not in log(0)[mark0:])
    after = live.http('GET', '/coop/together?me=202', token=live.tokens[1], header='X-Coop-Token')
    report['helper_credits'] = after.get('credits')
    check('server_keeps_one_credit', len(after.get('credits', [])) == 1 and after['credits'][0].get('likes') == 3)
    history = live.gateway(1, 'getLikeHistory', {'uid': '', 'since': 0})
    rows = history.get('like_histories', [])
    report['like_history'] = rows
    check('like_history_has_together', len(rows) == 1 and rows[0].get('lt') == 'together' and rows[0].get('lp') == 3)
    # The porter's own view of who was near (only while the game reads an order list: see the docstring).
    state = [runtime.reader(s, 'group_play_read.py', 'status', f"{runtime.run(s)['created']:x}")['status']['group_together'] for s in (0, 1)]
    report['group_together_state'] = state
    live.optional('near_counted_both', state[0].get('on') and state[1].get('on') and state[0].get('near') == 1 and state[1].get('near') == 1)
    live.skip('real_handin', 'no established kit step completes a standard order at a terminal; the porter\'s own TOGETHER order line is not checked here')
    check('alive', live.alive())
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
