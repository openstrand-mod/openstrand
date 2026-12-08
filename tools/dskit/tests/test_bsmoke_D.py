"""Batch D of the backlog smokes (routepub, serverrules, dashboard) against the fake game and server.

Each smoke runs exactly as dskit would run it, with bsmoke_fake's World answering: a passing world (the mod's real log
lines, the server's routes, the memory readers, the Windows server tool `openstrand-server keygen/call` and the page
fetch, both answered by a patched subprocess.run) must pass with every named check true; each mutant is the same world
with one reaction missing or wrong and must fail with the right check false."""
import contextlib
import json
import os
import re
import subprocess
import sys
import tempfile
import types
import unittest
import smoketestenv  # noqa: F401  (a temporary DSKIT_CONFIG, before any kit module)
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
from bsmoke_fake import World, run_smoke
import feature_smoke as smoke
from group_play_route import challenge

KIT = Path(__file__).resolve().parents[1] / 'kit'
REPO = Path(__file__).resolve().parents[3]
MOD_CONFIG = REPO / 'mod/config.cpp'
ROUTE = challenge('Kit board', [(1145, 165, 295), (1175, 165, 295), (1205, 165, 295)])
RECORDED = 'DSR1-RECOR-DED00-TEST0'
GOOD_TRACK = 'DST1-GOOD0-TRACK-00000'


def offline_env():
    return {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_')) and k not in ('W', 'T', 'EV')}


def http_error(path, code=403):
    return RuntimeError(f'HTTP {path}: urllib.error.HTTPError: HTTP Error {code}: Forbidden')


class Smokes(unittest.TestCase):
    CHECKS = {}

    def verdict(self, name, world, failing=None, env=None, tool=None):
        """A passing world: exit 0 and every named check true. A mutant (failing=NAME): exit 1 and that check false."""
        with contextlib.ExitStack() as stack:
            if tool is not None:
                stack.enter_context(mock.patch.object(subprocess, 'run', tool))
                folder = stack.enter_context(tempfile.TemporaryDirectory())
                env = dict(env or {}, **{name.upper() + '_OWNER_DIR': folder})
            report, code = run_smoke(name, world, env=env)
        if failing is None:
            self.assertEqual(code, 0, report)
            self.assertTrue(report['pass'])
            for check in self.CHECKS[name]:
                self.assertIs(report.get(check), True, (check, report))
        else:
            self.assertEqual(code, 1, report)
            self.assertIs(report.get(failing), False, (failing, report))
        return report


# ---------------------------------------------------------------------------------------------------------------- routepub
ROUTEPUB_CHECKS = ['no_challenge_yet', 's1_loaded_the_challenge', 's0_has_no_challenge', 's0_at_recording_start', 'recording_started',
                   'route_recorded_in_log', 'recorded_about_60_m', 'recording_file_written', 'recording_published',
                   'recording_listed_with_author', 'recording_length_listed', 'recording_board_empty', 'duplicate_publish_refused',
                   'generated_published', 'generated_listed_with_its_string', 's1_at_start', 's1_ready_at_start', 's1_result_logged',
                   's1_run_finished_in_game', 's1_not_test_mode', 's1_result_file_written', 'tampered_track_refused', 'run_placed_first',
                   'board_names_the_runner', 'board_time_matches_game', 'one_run_counted', 'other_board_still_empty', 'alive',
                   'crash_records_clean', 'saves_unchanged']


def route_world(**flaws):
    """s0 records with K (two presses), s1 has the challenge from its start-up config and runs it by hops. The server keeps
    the published challenges and counts a good track. flaws: no_recorded_line, short_recording, no_finish, test_mode,
    accepts_anything, no_board, board_far, dead, listed_wrong_author, no_result_file."""
    w = World()
    s = dict(recording=False, ready=False, started=False, listing=[], serial=0, ms=54321)
    w.state = s
    w.log(1, 'ROUTE challenge "Kit board" by "": 10 m wide, 3 points, 60 m (id 1a2b3c4d)')

    def goto(w, slot, args):
        x = float(args[3])
        w.log(slot, 'RIDE goto done')
        if slot != 1:
            return
        if x == 1145:
            s['ready'] = True
            w.log(1, 'ROUTE ready: At the start of Kit board. Go when ready.')
        elif s['ready'] and x == 1205 and not flaws.get('no_finish'):
            w.log(1, 'ROUTE started: Kit board started.', 'ROUTE finished: Kit board finished in 0:54.3.',
                  f"ROUTE result finished {s['ms']} ms{', test mode' if flaws.get('test_mode') else ''} track={GOOD_TRACK}")
            if not flaws.get('no_result_file'):
                w.log(1, 'ROUTE result file routes/result-20261129-120000-1a2b3c4d.json')

    def pad(w, slot, args):
        if not s['recording']:
            s['recording'] = True
            w.log(0, 'ROUTE recording started')
        else:
            s['recording'] = False
            if flaws.get('no_recorded_line'):
                return
            n = 1 if flaws.get('short_recording') else 60
            w.log(0, f'ROUTE recorded 2 points, {n} m: {RECORDED}', 'ROUTE recording file routes/recorded-20261129-115900.txt')
    w.on_ds(r'puppet\.ride goto', goto)
    w.on_ds(r'^pad key K', pad, slot=0)

    def listing():
        return {'challenges': s['listing']}

    def publish(w, body, token):
        if any(c['route'] == body['route'] for c in s['listing']):
            raise http_error('/coop/challenge-publish')
        s['serial'] += 1
        author = 'Nobody' if flaws.get('listed_wrong_author') else body['name']
        s['listing'].append(dict(id=f"c{s['serial']}", name='x', author=author, route=body['route'], length_m=60, runs=0, board=[],
                                 test_runs=0, test_board=[]))
        return {'id': f"c{s['serial']}"}

    def result(w, body, token):
        if body['track'] != GOOD_TRACK and not flaws.get('accepts_anything'):
            raise http_error('/coop/challenge-result')
        if body['track'] != GOOD_TRACK:
            return {'place': 1, 'test_mode': False}
        c = next(c for c in s['listing'] if c['id'] == body['challenge'])
        if not flaws.get('no_board'):
            c['board'].append(dict(name=body['name'], ms=s['ms'] + (9000 if flaws.get('board_far') else 0)))
            c['runs'] += 1
        return {'place': 1, 'test_mode': bool(flaws.get('test_mode'))}
    w.route('GET', r'/coop/challenges$', lambda w, b, t: listing())
    w.route('POST', r'/coop/challenge-publish$', publish)
    w.route('POST', r'/coop/challenge-result$', result)
    w.alive = not flaws.get('dead')
    return w


class RoutePub(Smokes):
    CHECKS = {'routepub': ROUTEPUB_CHECKS}

    def test_a_good_world_passes_every_named_check(self):
        report = self.verdict('routepub', route_world())
        self.assertEqual(report['recorded'], {'points': 2, 'length_m': 60})
        self.assertEqual(report['board'][0]['name'], 'Visiting Sam')
        self.assertIn('launcher_challenges_tab', report['optional'])

    def test_the_recording_never_logged_fails(self):
        self.verdict('routepub', route_world(no_recorded_line=True), 'route_recorded_in_log')

    def test_a_one_metre_recording_fails(self):
        self.verdict('routepub', route_world(short_recording=True), 'recorded_about_60_m')

    def test_a_run_that_never_finishes_fails(self):
        self.verdict('routepub', route_world(no_finish=True), 's1_result_logged')

    def test_a_run_made_in_test_mode_fails(self):
        self.verdict('routepub', route_world(test_mode=True), 's1_not_test_mode')

    def test_a_server_that_accepts_a_changed_track_fails(self):
        self.verdict('routepub', route_world(accepts_anything=True), 'tampered_track_refused')

    def test_a_server_that_counts_no_run_fails(self):
        self.verdict('routepub', route_world(no_board=True), 'board_names_the_runner')

    def test_a_board_time_far_from_the_games_fails(self):
        self.verdict('routepub', route_world(board_far=True), 'board_time_matches_game')

    def test_a_listing_with_the_wrong_author_fails(self):
        self.verdict('routepub', route_world(listed_wrong_author=True), 'recording_listed_with_author')

    def test_a_missing_result_file_fails(self):
        self.verdict('routepub', route_world(no_result_file=True), 's1_result_file_written')

    def test_a_dead_game_fails(self):
        self.verdict('routepub', route_world(dead=True), 'alive')


# ---------------------------------------------------------------------------------------------------------------- owner tool
PUBKEY = 'ab' * 32


def owner_tool(handler, page=None):
    """A subprocess.run for what the smokes run on Windows: `openstrand-server keygen/call` (HANDLER(method, call, body) ->
    answer dict, or an Exception for a refusal) and, for the dashboard, the page fetch (PAGE(url) -> dict)."""
    real = subprocess.run

    def run(argv, *args, **kw):
        argv = [str(a) for a in argv]
        if len(argv) > 1 and argv[1] == 'keygen':
            return types.SimpleNamespace(returncode=0, stdout=PUBKEY + '\n', stderr='')
        if len(argv) > 1 and argv[1] == 'call':
            at = argv.index('--prefix') + 2
            method, call, body = argv[at], argv[at + 1], json.loads(argv[at + 2]) if len(argv) > at + 2 else None
            try:
                return types.SimpleNamespace(returncode=0, stdout=json.dumps(handler(method, call, body)), stderr='')
            except Exception as error:
                return types.SimpleNamespace(returncode=3, stdout='', stderr=str(error))
        if page is not None and '-c' in argv:
            return types.SimpleNamespace(returncode=0, stdout=json.dumps(page(argv[-1])), stderr='')
        return real(argv, *args, **kw)
    return run


# ---------------------------------------------------------------------------------------------------------------- serverrules
SERVERRULES_CHECKS = ['rules_review_and_stay', 'owner_key_accepted', 'owner_calls_need_the_key', 'ladder_uploaded', 'ladder_waits_for_owner',
                      'review_list_names_it', 'builder_told_it_waits', 'server_serves_it_to_nobody_yet',
                      'host_game_does_not_show_it_before_accept', 'owner_accepted_it', 'shared_state_after_accept',
                      'server_serves_it_to_host_after_accept', 'host_game_shows_it_after_accept', 'builder_told_it_is_shared',
                      'withdraw_makes_a_remnant', 'state_is_remnant', 'remnant_stays_in_host_game', 'second_ladder_uploaded',
                      'remove_player_took_both', 'nothing_left_of_B_on_server', 'owner_list_shows_no_builds', 'ladder_gone_from_host_game',
                      'server_serves_it_no_more', 'alive', 'crash_records_clean', 'saves_unchanged']
PID = 'zygo_visitsamfake0000000000000000'


def rules_world(**flaws):
    """The server's review, withdrawal and removal for B's ladders, and what the host's game holds. flaws: no_review (shared
    at once), accept_does_nothing, withdraw_deletes, game_keeps_removed, removes_one, owner_open, silent_builder."""
    w = World()
    objects = {}   # id -> state
    serial = [0]

    def shared(state):
        return state in ('shared', 'remnant')

    def tell():
        if not flaws.get('silent_builder'):
            w.log(1, 'STRAND told 1 line(s)')

    def create(w, body, token):
        serial[0] += 1
        oid = f'LAD{serial[0]}'
        objects[oid] = 'shared' if flaws.get('no_review') else 'waiting'
        tell()
        return {'id': oid}

    def mine(w, body, token):
        out = []
        for oid, state in objects.items():
            item = dict(id=oid, state=state, kind='ladder')
            if state == 'waiting':
                item['waiting_for'] = 'owner'
            out.append(item)
        return {'objects': out}

    def withdraw(w, body, token):
        if flaws.get('withdraw_deletes'):
            del objects[body['object']]
            return {'remnants': 0, 'removed': 1}
        objects[body['object']] = 'remnant'
        return {'remnants': 1, 'removed': 0}

    def handler(method, call, body):
        if (method, call) == ('GET', 'owner/players'):
            counts = lambda s: sum(1 for v in objects.values() if v == s)
            return {'players': [dict(id=PID, shared=counts('shared'), waiting=counts('waiting'), remnants=counts('remnant'))]}
        if (method, call) == ('GET', 'owner/review'):
            return {'waiting': [dict(id=o, kind='ladder', waiting_for='owner') for o, v in objects.items() if v == 'waiting']}
        if (method, call) == ('POST', 'owner/review'):
            if not flaws.get('accept_does_nothing'):
                objects[body['accept']] = 'shared'
                tell()
            return {'accepted': 1, 'waiting': [dict(id=o) for o, v in objects.items() if v == 'waiting']}
        if (method, call) == ('POST', 'owner/remove-player'):
            assert body == {'player': PID}, body
            count = len(objects) - (1 if flaws.get('removes_one') else 0)
            for oid in list(objects)[:count]:
                del objects[oid]
            return {'removed': count}
        raise AssertionError((method, call, body))

    def unsigned(w, body, token):
        if flaws.get('owner_open'):
            return {'players': []}
        raise http_error('/coop/owner/players', 401)
    w.route('GET', r'/coop/policy$', lambda w, b, t: {'settings': [{'key': 'accept_offers', 'value': 'review'}, {'key': 'withdrawal', 'value': 'stay'}]})
    w.route('GET', r'/coop/owner/players$', unsigned)
    w.route('POST', r'/gate/e/createObject$', create)
    w.route('GET', r'/coop/mine', mine)
    w.route('GET', r'/coop/built', lambda w, b, t: {'objects': [{'id': o} for o, v in objects.items() if shared(v)]})
    w.route('POST', r'/coop/withdraw$', withdraw)
    w.route('GET', r'/coop/me\?', lambda w, b, t: {'player': PID})

    def records(w, slot, args):
        if slot != 0:
            return []
        if flaws.get('game_keeps_removed') and w.state.get('seen'):
            return [[7, 0, 2, 1, w.state['seen'], True, True, False]]
        rows = [[7 + i, 0, 2, 1, oid, True, True, False] for i, (oid, v) in enumerate(objects.items()) if shared(v)]
        if rows:
            w.state['seen'] = rows[0][4]
        return rows
    w.state = {}
    w.reader('records', records)
    w.handler = handler
    return w


class ServerRules(Smokes):
    CHECKS = {'serverrules': SERVERRULES_CHECKS}

    def go(self, world, failing=None):
        return self.verdict('serverrules', world, failing, tool=owner_tool(world.handler))

    def test_a_good_world_passes_every_named_check(self):
        report = self.go(rules_world())
        self.assertIn('server_owner_window', report['optional'])
        self.assertIn('whole_public_preset', report['optional'])

    def test_the_owner_key_is_made_and_removed(self):
        w = rules_world()
        with tempfile.TemporaryDirectory() as folder:
            gone = Path(folder) / 'owner'
            with mock.patch.object(subprocess, 'run', owner_tool(w.handler)):
                report, code = run_smoke('serverrules', w, env={'SERVERRULES_OWNER_DIR': str(gone)})
            self.assertEqual(code, 0, report)
            self.assertFalse(gone.exists(), 'the owner folder was left behind')
        starts = [c for c in w.calls if c[0] == 'setup']
        self.assertIn('--owner', starts[0][1])
        self.assertIn(PUBKEY, starts[0][1])
        self.assertIn('accept_offers=review', starts[0][1])
        self.assertIn('withdrawal=stay', starts[0][1])

    def test_a_ladder_shared_before_the_review_fails(self):
        self.go(rules_world(no_review=True), 'ladder_waits_for_owner')

    def test_an_accept_that_shares_nothing_fails(self):
        self.go(rules_world(accept_does_nothing=True), 'server_serves_it_to_host_after_accept')

    def test_a_withdrawal_that_deletes_fails(self):
        self.go(rules_world(withdraw_deletes=True), 'withdraw_makes_a_remnant')

    def test_a_removal_that_misses_one_build_fails(self):
        self.go(rules_world(removes_one=True), 'remove_player_took_both')

    def test_a_game_that_keeps_the_removed_ladder_fails(self):
        self.go(rules_world(game_keeps_removed=True), 'ladder_gone_from_host_game')

    def test_owner_calls_open_to_anyone_fail(self):
        self.go(rules_world(owner_open=True), 'owner_calls_need_the_key')

    def test_a_builder_never_told_fails(self):
        self.go(rules_world(silent_builder=True), 'builder_told_it_waits')


# ---------------------------------------------------------------------------------------------------------------- dashboard
DASHBOARD_CHECKS = ['page_served', 'page_headers_hold', 'page_holds_no_world_data', 'refused_without_token',
                    'refused_for_a_game_token_under_owner_rule', 'refused_for_a_made_up_token', 'browser_token_minted',
                    'dashboard_reads_with_token', 'goto_done_s0', 'goto_done_s1', 'players_are_the_two_games', 'positions_follow_the_games',
                    'health_counts_both_games', 'ladder_built_by_ann', 'ladder_in_game_s0', 'ladder_in_game_s1', 'stand_in_notice_token',
                    'structure_listed_with_builder', 'structure_at_its_place', 'structure_likes_match_server', 'structure_level_from_event',
                    'event_listed_with_poster', 'players_rule_opens_it_to_a_game_token', 'off_refuses_the_browser_token', 'alive',
                    'crash_records_clean', 'saves_unchanged']
BROWSER_TOKEN = 'browser-token-1'


def dash_world(**flaws):
    """The server's dashboard JSON from what the games and the stand-in did. flaws: stale_positions, one_player, open_to_games,
    builder_unnamed, off_ignored, page_leaks, no_event, wrong_place, no_ladder_in_s1, no_level."""
    w = World()
    st = dict(policy='owner', pos={}, ladder=None, level=None, events=[])
    w.state = st

    def goto(w, slot, args):
        if not flaws.get('stale_positions'):
            st['pos'][slot] = tuple(float(a) for a in args[3:6])
        w.log(slot, 'RIDE goto done')
    w.on_ds(r'puppet\.ride goto', goto)

    def allowed(token):
        if token == BROWSER_TOKEN:
            return st['policy'] != 'off' or bool(flaws.get('off_ignored'))
        if token in ('token-0', 'token-1'):
            return st['policy'] == 'players' or bool(flaws.get('open_to_games'))
        return False

    def dashboard(w, body, token):
        if not allowed(token):
            raise http_error('/coop/dashboard')
        names = ['Host Sam'] if flaws.get('one_player') else ['Host Sam', 'Visiting Sam']
        positions = [dict(name=n, x=st['pos'].get(i, (0, 0, 0))[0], y=st['pos'].get(i, (0, 0, 0))[1], z=198.16, area=3)
                     for i, n in enumerate(['Host Sam', 'Visiting Sam']) if n in names]
        structures = []
        if st['ladder']:
            structures = [dict(kind='ladder', builder='Porter' if flaws.get('builder_unnamed') else 'Ann', area=3, likes=0,
                               x=(1190.0 if flaws.get('wrong_place') else 1168.0), y=560.0, z=198.16)]
            if st['level'] is not None and not flaws.get('no_level'):
                structures[0]['level'] = st['level']
        return dict(format=1, players=[dict(name=n) for n in names], positions=positions, structures=structures,
                    events=list(st['events']), health=dict(connections=3, relay=dict(enabled=True, players=len(names))))

    def create(w, body, token):
        st['ladder'] = 'LADDER1'
        return {'id': 'LADDER1'}

    def events(w, body, token):
        if body['kind'] == 'level':
            st['level'] = body['value']
        elif body['kind'] == 'mule' and not flaws.get('no_event'):
            st['events'].append(dict(kind='mule', key=body['key'], value=body['value'], by='Ann'))
        return {}
    w.route('GET', r'/coop/dashboard$', dashboard)
    w.route('GET', r'/k/annsam/auth/ds', lambda w, b, t: {'session': {'token': 'ann-session'}})
    w.route('POST', r'/gate/e/createObject$', create)
    w.route('POST', r'/coop/notice-token$', lambda w, b, t: {'token': 'ann-notice'})
    w.route('POST', r'/coop/events$', events)
    w.route('GET', r'/coop/mine\?player=annsam', lambda w, b, t: {'objects': [{'id': 'LADDER1', 'likes': 0}]})

    def records(w, slot, args):
        if st['ladder'] and not (flaws.get('no_ladder_in_s1') and slot == 1):
            return [[7, 0, 2, 1, 'LADDER1', True, True, False]]
        return []
    w.reader('records', records)

    def handler(method, call, body):
        if (method, call) == ('POST', 'dashboard-token'):
            return {'token': BROWSER_TOKEN, 'idle_seconds': 900}
        if (method, call) == ('POST', 'owner/policy'):
            st['policy'] = body['set'][0].split('=')[1]
            return {}
        raise AssertionError((method, call, body))

    def page(url):
        leak = ' Host Sam' if flaws.get('page_leaks') else ''
        if url.endswith('/dashboard.js'):
            return dict(status=200, headers={}, body="'use strict';el('data')" + leak)
        return dict(status=200, headers={'cache-control': 'no-store', 'content-security-policy': "default-src 'self'"},
                    body='<title>OpenStrand server live dashboard</title><script src="./dashboard.js">' + leak)
    w.tool = owner_tool(handler, page)
    return w


class Dashboard(Smokes):
    CHECKS = {'dashboard': DASHBOARD_CHECKS}

    def go(self, world, failing=None):
        return self.verdict('dashboard', world, failing, tool=world.tool)

    def test_a_good_world_passes_every_named_check(self):
        report = self.go(dash_world())
        self.assertIn('browser_rendering', report['optional'])
        self.assertEqual(sorted(p['name'] for p in report['players']), ['Host Sam', 'Visiting Sam'])

    def test_positions_that_never_follow_the_games_fail(self):
        self.go(dash_world(stale_positions=True), 'positions_follow_the_games')

    def test_a_missing_player_fails(self):
        self.go(dash_world(one_player=True), 'players_are_the_two_games')

    def test_a_game_token_that_opens_the_owner_dashboard_fails(self):
        self.go(dash_world(open_to_games=True), 'refused_for_a_game_token_under_owner_rule')

    def test_an_unnamed_builder_fails(self):
        self.go(dash_world(builder_unnamed=True), 'structure_listed_with_builder')

    def test_a_structure_in_the_wrong_place_fails(self):
        self.go(dash_world(wrong_place=True), 'structure_at_its_place')

    def test_a_structure_without_its_level_fails(self):
        self.go(dash_world(no_level=True), 'structure_level_from_event')

    def test_a_missing_event_fails(self):
        self.go(dash_world(no_event=True), 'event_listed_with_poster')

    def test_a_dashboard_that_ignores_off_fails(self):
        self.go(dash_world(off_ignored=True), 'off_refuses_the_browser_token')

    def test_a_page_with_world_data_in_it_fails(self):
        self.go(dash_world(page_leaks=True), 'page_holds_no_world_data')

    def test_a_ladder_missing_in_one_game_fails(self):
        self.go(dash_world(no_ladder_in_s1=True), 'ladder_in_game_s1')


# ---------------------------------------------------------------------------------------------------------------- plans
class Plans(unittest.TestCase):
    NAMES = ('routepub', 'serverrules', 'dashboard')

    def plan(self, name):
        done = subprocess.run([sys.executable, '-B', str(KIT / f'{name}_smoke.py'), 'example', '--dry'], capture_output=True, text=True,
                              env=offline_env(), timeout=120)
        self.assertEqual(done.returncode, 0, done.stderr)
        return json.loads(done.stdout)

    def test_each_dry_plan_lists_assertions_and_commands(self):
        for name in self.NAMES:
            plan = self.plan(name)
            self.assertEqual(plan['feature'], name)
            self.assertTrue(plan['assertions'] and plan['commands'], name)
            self.assertIn(smoke.FEATURES[name][0], plan['config_keys'], name)
            self.assertFalse(plan['live_verified'])
            self.assertTrue(plan['skips'], name)

    def test_the_plans_name_the_distinctive_commands(self):
        text = {n: ' '.join(self.plan(n)['commands']) for n in self.NAMES}
        self.assertIn('puppet.ride', text['routepub'])
        self.assertIn('/coop/challenge-result', text['routepub'])
        self.assertIn('/coop/challenge-publish', text['routepub'])
        self.assertIn('/coop/withdraw', text['serverrules'])
        self.assertIn("'createObject'", text['serverrules'])
        self.assertIn('/coop/dashboard', text['dashboard'])
        self.assertIn('/coop/events', text['dashboard'])

    def test_every_config_key_exists_in_the_mods_config_guard(self):
        if not MOD_CONFIG.exists():
            self.skipTest('the mod checkout is not here')
        guard = smoke.config_keys(MOD_CONFIG.read_text())
        for name in self.NAMES:
            self.assertFalse(set(self.plan(name)['config_keys']) - guard, name)

    def test_the_smokes_start_with_the_one_try_block_and_the_standard_ending(self):
        for name in self.NAMES:
            text = (KIT / f'{name}_smoke.py').read_text()
            self.assertTrue(text.index("entry('") < text.index('Live('), name)
            self.assertEqual(text.count('\ntry:\n'), 1, name)
            self.assertIn('except (Exception, SystemExit, KeyboardInterrupt):', text)
            self.assertLess(text.index('runtime.cleanup(mods, originals, check)'), text.index('live.finish()'), name)

    def test_the_ports_are_the_assigned_ones(self):
        for name, port in (('routepub', 48008), ('serverrules', 48010), ('dashboard', 48012)):
            self.assertIn(f"sys.argv[1], {port})", (KIT / f'{name}_smoke.py').read_text())


if __name__ == '__main__':
    unittest.main()
