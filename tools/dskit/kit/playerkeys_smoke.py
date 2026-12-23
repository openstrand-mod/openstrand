#!/usr/bin/env python3
"""On player keys (identity=keys) the games sign in with launcher tickets, a structure still reaches them after the ticket is spent.

Two group-play copies on an openstrand-server with identity=keys (`--policy-set identity=keys`, builds from everyone), ep3-28h.
This smoke is the launcher: it makes an Ed25519 key per player (`openstrand-server keygen`), takes each one's sign-in ticket,
relay token and notice token with signed calls (`openstrand-server call`, as deploy/vps/test_vps.py does), and writes the
copies' configs with `online_server` .../t/TICKET/auth/ds, `relay_key` the relay token, `player_id` its relay id and
`strand_token`. It never signs in with a ticket itself, so each ticket's first use is the game's.
  1. Both games sign in with their tickets (the server's trace has two `/t/<ticket>/auth/ds`, none under `/k/`), meet through
     the relay with their tokens (both_shown), and a name sign-in is refused. The server lists both by name.
  2. A stand-in (a third key, its own ticket and session) builds a rain shelter near them: both games stand it up.
  3. The tickets are used: the smoke waits on the server's own clock until 125 s have passed since the last sign-in (the server's
     grace after first use is 120 s, world.h TicketGraceSeconds). Then the stand-in's is refused: no game of hers is in touch. A
     player's own still lets their game in again while it is (TicketTouchSeconds). The server page still lists both.
  4. The stand-in builds a second structure, long after the sign-ins: both games stand it up, and
     every game's session is the one it had (the trace shows no further sign-in; recorded, not judged: whether a game
     asks again is the open question of the feature).
The "short ticket lifetime" is the server's real one (30 min unused, 120 s after use, or as long as the player's game is in touch): the server has no option to shorten it.
Shared ending (crash records, saves unchanged, slots verify) from runtime.cleanup.

Authored game-free; first live run pending. Usage: playerkeys_smoke.py TAG [--dry|--plan]. Config: online_server, relay_key,
player_id, strand_token, build_received, player_map. NOT warm-able: the smoke replaces the server start (live.start_server) to sign in by
tickets, so a warm session's `/k/` server and configs do not fit.

Documented assumptions (not confirmed by running the game):
  - The game accepts `/t/TICKET/auth/ds` as its sign-in address (config.cpp, "The account: /k/NAME or /t/TICKET"); no game has
    yet signed in with a ticket (docs/VERIFICATION.md, Player identity).
  - The trace writes a ticket sign-in as `/t/<ticket>/auth/ds` (world/main.cpp redacts the ticket) and the calls.log lines carry the path.
  - `GET /coop/policy` lists the connected players' names (its `online` part), and a launcher's `name` of the ticket call is the name.
  - Received structures reach the games as in livebuild_smoke: world_records.py rows (id, type, owner, state, online id).
  - The stand-in's shelter at 1168,560,198.16 is in the area ep3-28h loads (livebuild_smoke's place).
  - Not proven: a game's own re-sign-in (this smoke cannot make it ask: its address never changes and its session survives);
    that the P page shows the player (the server's list only); an hour-long session; a real launcher.
"""
from feature_smoke import entry
entry('playerkeys', __doc__, __file__)
import json
import sys
import traceback
from group_live import Live, until

live = Live('playerkeys', sys.argv[1], 48016)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log
GRACE = 120          # world.h TicketGraceSeconds
ID, TYPE, OWNER, STATE, ONLINE = range(5)
NAMES = ('Host Sam', 'Visiting Sam')


def configure(c, slot):
    live.keys_configure(c, slot)
    c.update(build_received=True)


def trace_signins():
    text = live.trace()
    return text.count('/t/<ticket>/auth/ds'), text.count('/k/')


def server_time():
    return live.http('GET', '/coop/policy')['time']


def standing(slot, oid):
    return [r for r in live.records(slot) if r[ONLINE] == oid and r[STATE] != 0]


def shelter(x, y, z):
    return {'x': 0, 'y': 0, 'm': 0, 't': 'n', 'px': int(x * 100), 'py': int(y * 100), 'pz': int(z * 100), 'rx': 0, 'ry': 0, 'rz': 0,
            'exp': 2, 'q': 226, 'st': '', 'lp': 0}


try:
    live.start_server = lambda args=(), rankings=False: live.start_keys_server(args, rankings, standins=('bea',))
    live.setup(configure, server_args=['--policy-set', 'identity=keys', '--policy-set', 'build=everyone', '--policy-set', 'accept_offers=auto'])
    # 1. Ticket sign-ins, tokens at the relay, no name sign-in.
    live.require('both_signed_in_with_tickets', until(lambda: trace_signins()[0] >= 2, 120))
    signed_at = server_time()
    check('no_sign_in_by_name', trace_signins()[1] == 0)
    try:
        live.http('GET', '/k/hostsam/auth/ds?provider=steam&display_name=Host%20Sam&code=00')
        refused = False
    except RuntimeError:
        refused = True
    check('name_sign_in_refused', refused)
    check('relay_taken_with_tokens', all('RELAY online (broadcast)' in log(s) for s in (0, 1)))
    page = json.dumps(live.http('GET', '/coop/policy'))
    check('server_lists_both_players', all(name in page for name in NAMES))
    # 2. A stand-in builds while the tickets are fresh.
    bea = live.http('GET', f'/t/{live.passes[2]["ticket"]}/auth/ds?provider=steam&display_name=Bea&code=00')['session']['token']
    signed_at = max(signed_at, server_time())
    first = live.http('POST', '/gate/e/createObject', shelter(1168.0, 560.0, 198.16), bea).get('id', '')
    report['first_structure'] = first
    live.require('first_structure_made', bool(first))
    for slot in (0, 1):
        check(f'first_structure_stands_s{slot}', until(lambda slot=slot: len(standing(slot, first)) == 1, 45, 2))
    # 3. The tickets are spent: past the server's grace, on the server's clock.
    def grace_over():
        return server_time() >= signed_at + GRACE + 5
    live.require('grace_elapsed', until(grace_over, GRACE + 60, 5))
    def lets_in(slot, name):
        try: live.http('GET', f'/t/{live.passes[slot]["ticket"]}/auth/ds?provider=steam&display_name={name}&code=00'); return True
        except RuntimeError: return False
    check('spent_ticket_refused', not lets_in(2, 'Bea'))                       # no game of hers is in touch
    check('ticket_good_while_its_game_is_in_touch', lets_in(0, 'Host%20Sam'))   # a game that signs in again (world.h TicketTouchSeconds)
    page = json.dumps(live.http('GET', '/coop/policy'))
    check('server_still_lists_both_players', all(name in page for name in NAMES))
    before = trace_signins()[0]
    # 4. A structure after that: both games still receive it.
    second = live.http('POST', '/gate/e/createObject', shelter(1170.0, 562.0, 198.16), bea).get('id', '')
    report['second_structure'] = second
    live.require('second_structure_made', bool(second))
    for slot in (0, 1):
        check(f'second_structure_stands_after_ticket_expired_s{slot}', until(lambda slot=slot: len(standing(slot, second)) == 1, 60, 2))
    report['ticket_sign_ins_before_and_after'] = [before, trace_signins()[0]]
    report['ONLINE_lines'] = [[l for l in log(s).splitlines() if l.startswith('ONLINE')][-6:] for s in (0, 1)]
    live.skip('game_signs_in_again', 'the games keep their session and their address never changes: nothing here makes a game ask again; the trace count is recorded')
    check('alive', live.alive())
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
