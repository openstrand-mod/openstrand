#!/usr/bin/env python3
"""Player statistics (player_stats): what the server counts matches what was done, and the P Players pages show it.

Two group-play copies on the loopback openstrand-server (friends rules, `stats` everyone), ep3-28h. Host Sam really builds
a generator in his game; a stand-in player (Bea, a second sign-in) builds two objects and takes, completes and replays an
order, a unit hand-in and a MULE through the server's own calls; Visiting Sam does nothing. Asserted from state: the
server's `GET /coop/stats` totals per player (exact deltas, replays counted once, the idle player unchanged, the leaders and
own rows), and both games' P server page walked to its Players pages (text read from the game's dialogue memory, ui_game.py)
against the server's leaderboard. Usage: playerstats_smoke.py TAG [--dry|--plan].

Authored game-free; first live run pending. Documented assumptions (not confirmable from code alone):
 - A signed-in game uploads a structure it builds (`createObject`) to this server with friends rules; one generator built
   by `puppet.cargo request 5015` (livebuild_smoke's recipe, up to six tries) adds exactly one to `structures_built`.
 - The P page is opened by P (ui_smoke), its rows are Next page, Close; Enter on the first row turns to the next page and
   Right then Enter closes. The Players pages follow the rules pages (serverinfo.cpp pages()); the dialogue's text is read
   as ui_smoke does, and each page is `Players K of N`, the label, `1. Name: value` lines (own line marked `(you)`) and
   `You: value (rank R)` (playerstats.cpp pages()). A press on the last page may wrap, close or do nothing: the walk stops
   at the first repeated or unchanged page.
 - Event bodies (`kind`, `key`, `party`, `value`) are as world/api.cpp eventSay takes them; the stand-in's notice token is
   sent as X-Coop-Token, its sign-in session as the gateway's bearer token.
Not proven here: distance walked and driven and time played (counted only on a server with player keys, which a name
sign-in smoke server is not), the `stats=own` pages, a real delivery, and how many lines the dialogue shows before it cuts a
page (needs a picture; the text is read from memory, so a line cut on screen would not show).
"""
from feature_smoke import entry
entry('playerstats', __doc__, __file__)
import re
import time
import traceback
from group_live import Live, until, in_world
live = Live('playerstats', __import__('sys').argv[1], 48006)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log
STAND_IN = 'bea' + re.sub(r'[^a-z0-9]', '', live.tag.lower())[:10]
TRY_MOST = 6

def configure(c, slot):
    c.update(player_stats=True, server_info=True)

def stats(token):
    return live.http('GET', '/coop/stats', token=token, header='X-Coop-Token')

def totals(token):
    return {b['stat']: b.get('me', {}).get('value', 0) for b in stats(token)['boards']}

def dialogue(slot):
    return runtime.reader(slot, 'ui_game.py')

def event(token, **body):
    return live.http('POST', '/coop/events', body, token=token, header='X-Coop-Token')

def players_pages(slot, wanted):
    """P, then Enter page by page; the `Players K of N` pages by their header. Closed again at the end."""
    ds(slot, 'pad', 'key P 120', 'wait 300')
    opened = until(lambda: (lambda d: d['up'] and bool(d['body']))(dialogue(slot)), 20)
    pages, last, seen = {}, None, set()
    for _ in range(wanted + 40):
        body = dialogue(slot)['body'] if opened else ''
        if body in seen:    # unchanged after Enter, or turned round to a page seen
            break
        seen.add(body)
        m = re.match(r'Players (\d+) of (\d+)\n', body)
        if m:
            pages[int(m[1])] = body
            if len(pages) >= int(m[2]):
                break
        last = body
        time.sleep(2.6)    # the game takes input about two seconds after a page opens
        ds(slot, 'pad', 'key ENTER 120', 'wait 300')
        until(lambda: dialogue(slot)['body'] != last, 6)
    ds(slot, 'pad', 'key RIGHT 120', 'wait 300', 'key ENTER 120', 'wait 300')
    closed = until(lambda: not dialogue(slot)['up'], 10)
    return dict(opened=bool(opened), pages=pages, closed=bool(closed))

try:
    live.setup(configure)
    for slot in (0, 1):
        live.require(f'in_play_s{slot}', live.wait_ui(slot, in_world, 30), essential=False)
        live.require(f'server_page_on_s{slot}', until(lambda: re.search(r'^SERVERINFO on: P$', log(slot), re.M), 60))
    before = [totals(live.tokens[s]) for s in (0, 1)]
    # Bea: a second sign-in, her own tokens.
    sign = live.http('GET', f'/k/{STAND_IN}/auth/ds?provider=steam&display_name=Bea&code=00')
    session = sign['session']['token']
    notice = live.http('POST', '/coop/notice-token', {'player': STAND_IN})['token']
    bea0 = totals(notice)
    # 1. Host Sam builds a generator for real: exactly one structure counted for him.
    built = None
    for _ in range(TRY_MOST):
        refusals = log(0).count('CARGO refused command')
        ds(0, 'cmd', 'puppet.cargo', 'request', '5015')
        built = until(lambda: totals(live.tokens[0])['structures_built'] - before[0]['structures_built'] >= 1 or
                      (log(0).count('CARGO refused command') > refusals and 'refused'), 90, 3)
        if built != 'refused':
            break
        time.sleep(5)
    live.require('real_build_counted', built and built != 'refused')
    time.sleep(10)
    check('real_build_counted_once', totals(live.tokens[0])['structures_built'] - before[0]['structures_built'] == 1)
    # 2. Bea: two builds, an order started and completed (each said twice), a unit hand-in and a MULE.
    shelter = {'x': 0, 'y': 0, 'm': 0, 't': 'n', 'px': 116800, 'py': 56000, 'pz': 19816, 'rx': 0, 'ry': 0, 'rz': 0, 'exp': 2, 'q': 226, 'st': '', 'lp': 0}
    for at in (116800, 117400):
        live.http('POST', '/gate/e/createObject', dict(shelter, px=at), session)
    for value in (1, 1, 2, 2):
        event(notice, kind='order', key=4242, party=7, value=value, place=[1168.0, 560.0, 198.0])
    for _ in range(2):
        event(notice, kind='unit', key=4242, party=7, value=1)
        event(notice, kind='mule', key=9, value=1)
    after = [totals(live.tokens[s]) for s in (0, 1)]
    bea = totals(notice)
    report['bea_totals'] = {k: v for k, v in bea.items() if v}
    check('bea_builds_counted', bea['structures_built'] - bea0['structures_built'] == 2)
    check('bea_order_counted_once', bea['orders_taken'] - bea0['orders_taken'] == 1 and bea['deliveries'] - bea0['deliveries'] == 1)
    check('bea_unit_and_mule_counted_once', bea['units_delivered'] - bea0['units_delivered'] == 1 and bea['mules_downed'] - bea0['mules_downed'] == 1)
    check('host_orders_unchanged', after[0]['orders_taken'] == before[0]['orders_taken'] and after[0]['deliveries'] == before[0]['deliveries'])
    check('idle_player_unchanged', after[1] == before[1])
    # 3. The leaderboard each game would read: Bea first, Host Sam second and marked as himself.
    for slot in (0, 1):
        built_board = {b['stat']: b for b in stats(live.tokens[slot])['boards']}['structures_built']
        names = [(r['name'], r['value'], r['own']) for r in built_board['leaders']]
        report[f'structures_leaders_s{slot}'] = names
        values = [n[1] for n in names]
        check(f'leaders_rank_builders_s{slot}', values == sorted(values, reverse=True) and ('Bea', bea['structures_built'], False) in names and
              ('Host Sam', after[0]['structures_built'], slot == 0) in names)
        check(f'own_line_is_mine_s{slot}', built_board['me']['own'] and built_board['me']['value'] == after[slot]['structures_built'])
    expected = [b for b in stats(live.tokens[0])['boards'] if any(r['value'] > 0 for r in b['leaders']) or b.get('me', {}).get('value', 0) > 0]
    report['expected_pages'] = [b['label'] for b in expected]
    # 4. The games' own pages.
    for slot in (0, 1):
        got = players_pages(slot, len(expected))
        report[f'p_pages_s{slot}'] = {k: v[:200] for k, v in got['pages'].items()}
        check(f'p_opens_s{slot}', got['opened'])
        check(f'p_players_pages_match_server_s{slot}', len(got['pages']) == len(expected) and
              all(p.startswith(f'Players {k} of {len(expected)}\n{expected[k - 1]["label"]}') for k, p in got['pages'].items()))
        page = next((p for p in got['pages'].values() if '\nStructures built' in p[:80]), '')
        check(f'p_builders_page_s{slot}', f"Bea: {bea['structures_built']}" in page and f"Host Sam: {after[0]['structures_built']}" in page.replace(' (you)', '') and
              (('Host Sam (you)' in page) == (slot == 0)) and f"You: {after[slot]['structures_built']}" in page)
        orders = next((p for p in got['pages'].values() if '\nOrders taken together' in p[:80]), '')
        check(f'p_orders_page_s{slot}', f"Bea: {bea['orders_taken']}" in orders)
        check(f'p_closes_s{slot}', got['closed'])
    live.skip('walked_driven_played', 'distance and time are counted only with player keys; this name sign-in server never counts them')
    live.skip('stats_own_pages', 'the stats=own pages (solo and public presets) need a second server run; the server tests cover them')
    live.skip('dialogue_line_cut', 'how many lines the dialogue shows before it cuts a page needs a picture; the text is read from memory')
    check('alive', live.alive())
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
