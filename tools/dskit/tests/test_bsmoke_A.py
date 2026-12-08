"""Batch A of the backlog smokes (groupscan, groupfootpaths, groupvoidouts) against the fake game and server.

Each smoke runs exactly as dskit would run it, with bsmoke_fake's World answering: a passing world (the mod's real log
lines, the server's routes, the memory readers) must pass with every named check true; each mutant is the same world
with one reaction missing or wrong and must fail with the right check false."""
import contextlib
import json
import os
import re
import subprocess
import sys
import tempfile
import unittest
import smoketestenv  # noqa: F401  (a temporary DSKIT_CONFIG, before any kit module)
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bsmoke_fake
from bsmoke_fake import World, run_smoke, FakeLive
import feature_smoke as smoke

KIT = Path(__file__).resolve().parents[1] / 'kit'
REPO = Path(__file__).resolve().parents[3]
MOD_CONFIG = REPO / 'mod/config.cpp'


def offline_env():
    return {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_')) and k not in ('W', 'T', 'EV')}


@contextlib.contextmanager
def server_folder():
    """The fake server's run folder, so a smoke that reads events.log finds what the world's reactions write there."""
    with tempfile.TemporaryDirectory() as folder:
        real = FakeLive.__init__
        def init(self, *args, **kw):
            real(self, *args, **kw)
            self.run = Path(folder)
        with mock.patch.object(FakeLive, '__init__', init):
            yield Path(folder)


def run(name, world, folder=None):
    if folder is None:
        return run_smoke(name, world)
    return run_smoke(name, world)


class Smokes(unittest.TestCase):
    def verdict(self, name, world, failing=None, folder=None):
        """A passing world: exit 0 and every named check true. A mutant (failing=NAME): exit 1 and that check false."""
        report, code = run(name, world)
        if failing is None:
            self.assertEqual(code, 0, report)
            self.assertTrue(report['pass'])
            for check in self.CHECKS[name]:
                self.assertIs(report.get(check), True, (check, report))
        else:
            self.assertEqual(code, 1, report)
            self.assertIs(report.get(failing), False, (failing, report))
        return report

    CHECKS = {}


# ---------------------------------------------------------------------------------------------------------------- groupscan
SCAN_CHECKS = ['scan_on_both', 'bt_area_active_both', 'hud_markers_on_both', 'gazers_near_a', 'scan_sent_by_a', 'scan_counts_near_gazers', 'sender_status_matches_its_log',
               'scan_told_in_log_of_b', 'counts_and_range_equal_the_senders', 'place_is_the_scanners', 'distance_is_the_walked_apart_one',
               'told_once', 'receiver_status_told_and_shown', 'hud_marks_are_all_the_scans_marks',
               'info_log_names_the_scanner_with_the_counts', 'sender_not_told_its_own_scan', 'marks_leave_the_hud_after_20_s', 'alive',
               'crash_records_clean', 'saves_unchanged']


def scan_world(first_empty=False, bts=2, cargo=3, **flaws):
    """Both games in the BT area; Q in game 0 makes the scan. flaws: b_silent, b_bts, b_marks, no_info, a_told, no_expiry,
    no_sender_status, b_far, dead, no_gazers (none spawned), far_gazers (all 400 m away), no_pulse (Q never gives a pulse)."""
    w = World()
    state = {'presses': 0, 'sent': 0}
    for s in (0, 1):
        w.log(s, 'SCAN on (group play): this porter\'s Odradek scans go to the players near, theirs are told and shown', 'HUD markers on')
    w.readers['bt_areas'] = lambda w, slot, args: 3
    def gazers(w, slot, args):
        if flaws.get('no_gazers'):
            return dict(count=0, sampled=[668.0, 252.0, 175.0], places=[], unreadable=0)
        d = 400 if flaws.get('far_gazers') else 40
        return dict(count=3, sampled=[668.0, 252.0, 175.0], places=[[668 + d, 252, 175], [668, 252 + d + 30, 175], [668 - d - 60, 252, 175]], unreadable=0)
    w.readers['gazers'] = gazers
    def status(w, slot, args):
        mine = dict(on=True, sent=state['sent'], told=0, shown=0, hud_marks=0, last_sent=dict(bts=bts, cargo=cargo, range=100))
        if slot == 0 and flaws.get('no_sender_status'):
            mine['last_sent'] = dict(bts=0, cargo=0, range=100)
        if slot == 1 and state['sent']:
            mine.update(told=1, shown=1, hud_marks=bts + cargo)
        if slot == 0 and flaws.get('a_told'):
            mine['told'] = 1
        return dict(status=dict(group_scan=mine))
    w.readers['status'] = status
    def info(w, slot, args):
        if slot == 1 and state['sent'] and not flaws.get('no_info'):
            return ['Host Sam scanned: ' + ', '.join([f'{bts} BT' + ('' if bts == 1 else 's'), f'{cargo} cargo']) + ' near you.']
        return []
    w.readers['info'] = info
    def press(w, slot, args):
        state['presses'] += 1
        if flaws.get('no_pulse'):
            return
        if first_empty and state['presses'] == 1:
            w.log(0, 'SCAN sent: 0 BTs, 0 cargo, range 100 m, pulse 6')
            w.log(1, 'SCAN from Host Sam at 668.2,175,252.1: 0 BTs, 0 cargo, range 100 m (9 m away)')
            return
        state['sent'] += 1
        a_bts = 0 if flaws.get('a_blind') else bts
        w.log(0, f'SCAN sent: {a_bts} BTs, {cargo} cargo, range 100 m, pulse 7')
        if flaws.get('a_told'):
            w.log(0, 'SCAN from Host Sam at 668.2,175,252.1: 2 BTs, 3 cargo, range 100 m (0 m away)')
        if flaws.get('b_silent'):
            return
        seen = flaws.get('b_bts', bts)
        away = 'unknown' if flaws.get('b_far') else '9 m'
        w.log(1, f'SCAN from Host Sam at 668.2,175,252.1: {seen} BTs, {cargo} cargo, range 100 m ({away} away)',
              f'HUD scan marks: {flaws.get("b_marks", bts + cargo)}')
        if not flaws.get('no_expiry'):
            w.log(1, 'HUD scan marks: 0')
    w.on_ds(r'^pad tap Q', press, slot=0)
    w.alive = not flaws.get('dead')
    return w


class GroupScan(Smokes):
    CHECKS = {'groupscan': SCAN_CHECKS}

    def test_a_scan_told_and_shown_passes(self):
        report = self.verdict('groupscan', scan_world())
        self.assertEqual(report['scan_sent'], dict(bts=2, cargo=3, range=100, pulse=7, attempts=1))
        self.assertEqual(report['gazers_a']['near'], 3)
        self.assertEqual(report['gazers_a']['nearest_m'], 40.0)
        self.assertEqual(report['scan_lines_a'], ['SCAN sent: 2 BTs, 3 cargo, range 100 m, pulse 7'])
        self.assertIn('hud_marks_unjudged', report)
        self.assertEqual(sorted(report['optional']), ['bt_mark_at_the_other_games_bt', 'game_reveal_of_the_scan'])

    def test_a_first_scan_that_finds_nothing_is_tried_again(self):
        report = self.verdict('groupscan', scan_world(first_empty=True))
        self.assertEqual(report['scan_sent']['attempts'], 2)
        self.assertEqual(len(report['scan_lines_a']), 2)

    def test_the_scan_is_made_with_q_in_game_zero_only(self):
        w = scan_world(); run('groupscan', w)
        presses = [c for c in w.calls if c[0] == 'ds' and c[2][:2] == ('pad', 'tap Q')]
        self.assertTrue(presses and all(c[1] == 0 for c in presses))

    def test_mutant_the_senders_scan_never_has_bts(self):
        self.verdict('groupscan', scan_world(a_blind=True), 'scan_counts_near_gazers')

    def test_a_scan_of_zero_bts_with_gazers_near_reports_every_pulse(self):
        w = scan_world(a_blind=True)
        report = self.verdict('groupscan', w, 'scan_counts_near_gazers')
        self.assertEqual(len(report['scan_lines_a']), 4)
        self.assertEqual(report['gazers_after_scans']['near'], 3)
        self.assertNotIn('scan_told_in_log_of_b', report)

    def test_mutant_no_gazers_near_fails_before_any_scan(self):
        w = scan_world(no_gazers=True)
        report = self.verdict('groupscan', w, 'gazers_near_a')
        self.assertEqual(report['gazers_a']['count'], 0)
        self.assertNotIn('scan_counts_near_gazers', report)
        self.assertFalse([c for c in w.calls if c[0] == 'ds' and c[2][:2] == ('pad', 'tap Q')])

    def test_mutant_gazers_only_far_away_fail_the_gazer_check(self):
        report = self.verdict('groupscan', scan_world(far_gazers=True), 'gazers_near_a')
        self.assertEqual(report['gazers_a']['near'], 0)
        self.assertEqual(report['gazers_a']['nearest_m'], 400.0)

    def test_mutant_q_never_gives_a_pulse(self):
        self.verdict('groupscan', scan_world(no_pulse=True), 'scan_sent_by_a')

    def test_mutant_the_other_game_never_logs_the_scan(self):
        self.verdict('groupscan', scan_world(b_silent=True), 'scan_told_in_log_of_b')

    def test_mutant_the_other_game_counts_other_bts(self):
        self.verdict('groupscan', scan_world(b_bts=1), 'counts_and_range_equal_the_senders')

    def test_mutant_the_distance_is_unknown(self):
        self.verdict('groupscan', scan_world(b_far=True), 'distance_is_the_walked_apart_one')

    def test_mutant_the_hud_holds_a_wrong_number_of_marks(self):
        self.verdict('groupscan', scan_world(b_marks=4), 'hud_marks_are_all_the_scans_marks')

    def test_mutant_the_info_log_does_not_name_the_scanner(self):
        self.verdict('groupscan', scan_world(no_info=True), 'info_log_names_the_scanner_with_the_counts')

    def test_mutant_the_sender_is_told_its_own_scan(self):
        self.verdict('groupscan', scan_world(a_told=True), 'sender_not_told_its_own_scan')

    def test_mutant_the_marks_never_leave_the_hud(self):
        self.verdict('groupscan', scan_world(no_expiry=True), 'marks_leave_the_hud_after_20_s')

    def test_mutant_the_senders_status_disagrees_with_its_log(self):
        self.verdict('groupscan', scan_world(no_sender_status=True), 'sender_status_matches_its_log')

    def test_mutant_a_game_is_dead(self):
        self.verdict('groupscan', scan_world(dead=True), 'alive')

    def test_a_failed_shared_ending_fails_it(self):
        w = scan_world(); w.ending_ok = False
        self.assertEqual(run('groupscan', w)[1], 1)

    def test_it_sets_up_with_the_scan_key_and_the_standard_baseline(self):
        w = scan_world(); run('groupscan', w)
        self.assertIn(('setup', (), ('ep3-28h',), False), w.calls)


# ----------------------------------------------------------------------------------------------------------- groupfootpaths
PATH_CHECKS = ['footpath_on_both', 'first_read_in_both', 'game_asked_for_roads', 'walker_walks_stored', 'server_lists_walks_to_s0',
               'server_lists_walks_to_s1', 'walkers_own_walks_not_handed_back', 'mod_asks_game_again_s0', 'mod_asks_game_again_s1',
               'server_handed_walks_to_game_s0', 'server_handed_walks_to_game_s1', 'alive', 'crash_records_clean', 'saves_unchanged']
ASK_ROW = '1800000000 POST /k/gate/e/findQpidObjects {"q":22123,"aid":22123,"ro":{"qe":[22124],"rlid":226,"plid":0,"ver":4,"ct":10}} -> 200 {}\n'
ASK_ESCAPED = '1800000000 POST /k/gate/e/findQpidObjects {"data":"{\\"q\\":22123,\\"ro\\":{\\"rlid\\":226,\\"ver\\":4,\\"ct\\":10}}"} -> 200 {}\n'


def path_world(folder, ask=ASK_ROW, **flaws):
    """flaws: no_first_read, no_ask_row, count, own_count, b_refused, b_silent, no_answer_b, only_two, dead, no_on_s1."""
    w = World()
    walks = []
    log = folder / 'events.log'
    log.write_text('server listening\n')
    for s in (0, 1):
        if not (s == 1 and flaws.get('no_on_s1')):
            w.log(s, 'FOOTPATH on: other players\' walked paths are asked for as soon as the server has new ones')
        if not flaws.get('no_first_read'):
            w.log(s, 'FOOTPATH the server lists 0 walks of other players')
    w.logs['trace'] = '' if flaws.get('no_ask_row') else ask
    w.route('GET', r'/k/walkersam/auth', lambda w, b, t: {'session': {'token': 'walker-session'}, 'user': {'id': 'zygo_walker'}})
    w.route('POST', r'/coop/notice-token', lambda w, b, t: {'token': 'walker-token'})
    def create(w, body, token):
        assert token == 'walker-session' and body['sq'] == 22123 and body['sid'] == 226 and body['ver'] == 4, body
        walks.append(f'o{len(walks):02d}')
        with log.open('a') as f:
            f.write(f'footpath {walks[-1]} walked by Walker Sam from {body["sid"]} to {body["eid"]} (1200 m)\n')
        if len(walks) == 3:
            for s in (0, 1):
                if not (s == 1 and flaws.get('b_silent')):
                    w.log(s, 'FOOTPATH the server has new walks of others: the game asks for the walks near its porter (1)')
                if s == 1 and flaws.get('b_refused'):
                    w.logs[1] = w.logs[1].replace('the server has new walks of others: the game asks for the walks near its porter (1)',
                                                  'not asked: the road manager is busy')
            with log.open('a') as f:
                f.write('footpaths for Host Sam: 2 of 3 near area 22123\n')
                if not flaws.get('no_answer_b'):
                    f.write('footpaths for Visiting Sam: 2 of 3 near area 22123\n')
        return {'id': walks[-1]}
    w.route('POST', r'/gate/e/createRoad', create)
    def listing(w, body, token):
        if token == 'walker-token':
            return {'on': True, 'count': flaws.get('own_count', 0), 'areas': []}
        return {'on': True, 'count': flaws.get('count', len(walks)), 'areas': [22123, 22124], 'full': True}
    w.route('GET', r'/coop/footpaths', listing)
    w.alive = not flaws.get('dead')
    return w


class GroupFootpaths(Smokes):
    CHECKS = {'groupfootpaths': PATH_CHECKS}

    def run_world(self, failing=None, ask=ASK_ROW, **flaws):
        with server_folder() as folder:
            w = path_world(folder, ask, **flaws)
            return self.verdict('groupfootpaths', w, failing), w

    def test_walks_listed_and_asked_for_pass(self):
        report, w = self.run_world()
        self.assertEqual(report['games_ask'], dict(area=22123, location=226, ver=4))
        self.assertEqual(len(report['walks']), 3)
        self.assertEqual(sorted(report['optional']), ['real_porter_walk', 'walk_drawn'])
        self.assertIn(('setup', ('--policy-set', 'footpaths=everyone'), ('ep3-28h',), False), w.calls)
        creates = [c for c in w.calls if c[0] == 'http' and 'createRoad' in c[2]]
        self.assertEqual(len(creates), 3)
        self.assertTrue(all(c[3]['data'] and c[3]['vq'] == [22123] for c in creates))

    def test_an_ask_with_escaped_quotes_is_read_too(self):
        report, w = self.run_world(ask=ASK_ESCAPED)
        self.assertEqual(report['games_ask']['area'], 22123)

    def test_mutant_a_game_never_asks_for_roads(self):
        self.run_world('game_asked_for_roads', no_ask_row=True)

    def test_mutant_no_game_logs_its_first_read(self):
        self.run_world('first_read_in_both', no_first_read=True)

    def test_mutant_a_mod_is_not_on(self):
        self.run_world('footpath_on_both', no_on_s1=True)

    def test_mutant_the_server_lists_too_few_walks(self):
        self.run_world('server_lists_walks_to_s0', count=2)

    def test_mutant_the_server_hands_the_walkers_walks_back_to_him(self):
        self.run_world('walkers_own_walks_not_handed_back', own_count=3)

    def test_mutant_a_mod_never_asks_its_game_again(self):
        self.run_world('mod_asks_game_again_s1', b_silent=True)

    def test_mutant_a_mod_is_refused_by_the_code_check(self):
        report, _ = self.run_world('mod_asks_game_again_s1', b_refused=True)
        self.assertTrue(report['refusals_s1'])

    def test_mutant_the_server_never_hears_the_second_game_ask(self):
        self.run_world('server_handed_walks_to_game_s1', no_answer_b=True)

    def test_mutant_a_game_is_dead(self):
        self.run_world('alive', dead=True)


# ------------------------------------------------------------------------------------------------------------ groupvoidouts
VOID_CHECKS = ['voidouts_on_both', 'crater_list_read_s0', 'crater_list_read_s1', 'crater_added_in_a', 'crater_sent_to_server_by_a',
               'one_new_crater_of_30_in_a', 'server_holds_one_voidout_named_host_sam', 'crater_queued_in_b', 'exactly_one_new_crater_in_b',
               'crater_in_b_at_the_senders_place_radius_area', 'info_log_names_the_player', 'sender_not_told_of_its_own_crater',
               'no_growth_in_a', 'b_sent_nothing', 'server_still_holds_one', 'b_has_no_second_crater', 'alive',
               'crash_records_clean', 'saves_unchanged']
OLD = [(100, 200, 30, 75.0, 5)]


def void_world(**flaws):
    """flaws: b_silent, b_place, b_radius, b_area, no_event, event_name, b_sends, a_grows, no_info, a_told, b_double, dead, no_list."""
    w = World()
    craters = {0: list(OLD), 1: list(OLD)}
    events = []
    for s in (0, 1):
        w.log(s, 'VOIDOUTSRV on: new craters are shared through the server')
    def listing(w, slot, args):
        if flaws.get('no_list'):
            return
        w.log(slot, f'VOIDOUT test: {len(craters[slot])} craters, counter {len(craters[slot])}')
        w.log(slot, *[f'VOIDOUT crater {i + 1} at {c[0]},{c[1]},{c[2]} r {c[3]:g} area {c[4]}' + (' active' if i else '') for i, c in enumerate(craters[slot])])
    w.on_ds(r'^cmd puppet.cargo voidout 0$', listing)
    def add(w, slot, args):
        w.log(0, 'VOIDOUT test: area 5', 'VOIDOUT test: crater 9 added as this game\'s own')
        craters[0].append((700, 300, 170, 30.0, 5))
        w.log(0, 'VOIDOUTSRV a crater appeared here -> server, key 123456')
        if not flaws.get('no_event'):
            events.append(dict(kind='voidout', key=123456, value=1, name=flaws.get('event_name', 'Host Sam'), age=1,
                               place=[700.4, 300.2, 170.1], data=[30, 0.7, 5]))
        if flaws.get('a_grows'):
            craters[0].append((701, 300, 170, 30.0, 5))
        if flaws.get('a_told'):
            w.info[0].append('Host Sam voided out nearby.')
        if flaws.get('b_silent'):
            return
        at = flaws.get('b_place', (700, 300, 170))
        craters[1].append((*at, flaws.get('b_radius', 30.0), flaws.get('b_area', 5)))
        if flaws.get('b_double'):
            craters[1].append((*at, 30.0, 5))
        w.log(1, "VOIDOUTSRV 1 other players' craters queued here")
        if flaws.get('b_sends'):
            w.log(1, 'VOIDOUTSRV a crater appeared here -> server, key 99')
        if not flaws.get('no_info'):
            w.info[1].append('Host Sam voided out nearby.')
    w.info = {0: [], 1: []}
    w.on_ds(r'^cmd puppet.cargo voidout 1030$', add, slot=0)
    w.readers['info'] = lambda w, slot, args: list(w.info[slot])
    w.route('GET', r'/k/watchsam/auth', lambda w, b, t: {'session': {'token': 'w'}, 'user': {'id': 'zygo_watch'}})
    w.route('POST', r'/coop/notice-token', lambda w, b, t: {'token': 'watch-token'})
    w.route('GET', r'/coop/events', lambda w, b, t: {'format': 1, 'on': True, 'events': list(events)})
    w.alive = not flaws.get('dead')
    return w


class GroupVoidouts(Smokes):
    CHECKS = {'groupvoidouts': VOID_CHECKS}

    def test_a_crater_made_in_one_game_appears_in_the_other_passes(self):
        w = void_world()
        report = self.verdict('groupvoidouts', w)
        self.assertEqual(report['new_in_a'], [(700, 300, 170, 30.0, 5)])
        self.assertEqual(report['new_in_b'], [(700, 300, 170, 30.0, 5)])
        self.assertEqual(sorted(report['optional']), ['crater_terrain_and_reload', 'real_bt_voidout'])
        self.assertIn(('setup', ('--policy-set', 'enemies=on'), ('ep3-28h',), False), w.calls)
        self.assertEqual([c[1] for c in w.calls if c[0] == 'ds' and c[2][-2:] == ('voidout', '1030')], [0])

    def test_mutant_the_crater_never_reaches_the_other_game(self):
        self.verdict('groupvoidouts', void_world(b_silent=True), 'crater_queued_in_b')

    def test_mutant_the_crater_is_at_another_place(self):
        self.verdict('groupvoidouts', void_world(b_place=(760, 300, 170)), 'crater_in_b_at_the_senders_place_radius_area')

    def test_mutant_the_crater_has_another_radius(self):
        self.verdict('groupvoidouts', void_world(b_radius=75.0), 'crater_in_b_at_the_senders_place_radius_area')

    def test_mutant_the_crater_is_in_another_area(self):
        self.verdict('groupvoidouts', void_world(b_area=6), 'crater_in_b_at_the_senders_place_radius_area')

    def test_mutant_the_crater_is_made_twice(self):
        self.verdict('groupvoidouts', void_world(b_double=True), 'exactly_one_new_crater_in_b')

    def test_mutant_the_server_never_gets_the_event(self):
        self.verdict('groupvoidouts', void_world(no_event=True), 'server_holds_one_voidout_named_host_sam')

    def test_mutant_the_server_names_another_player(self):
        self.verdict('groupvoidouts', void_world(event_name='Visiting Sam'), 'server_holds_one_voidout_named_host_sam')

    def test_mutant_the_receiver_sends_the_crater_back(self):
        self.verdict('groupvoidouts', void_world(b_sends=True), 'b_sent_nothing')

    def test_mutant_the_senders_table_grows(self):
        self.verdict('groupvoidouts', void_world(a_grows=True), 'one_new_crater_of_30_in_a')

    def test_mutant_the_info_log_does_not_name_the_player(self):
        self.verdict('groupvoidouts', void_world(no_info=True), 'info_log_names_the_player')

    def test_mutant_the_sender_is_told_of_its_own_crater(self):
        self.verdict('groupvoidouts', void_world(a_told=True), 'sender_not_told_of_its_own_crater')

    def test_mutant_the_crater_list_is_never_logged(self):
        self.verdict('groupvoidouts', void_world(no_list=True), 'crater_list_read_s0')

    def test_mutant_a_game_is_dead(self):
        self.verdict('groupvoidouts', void_world(dead=True), 'alive')

    def test_a_failed_shared_ending_fails_it(self):
        w = void_world(); w.ending_ok = False
        self.assertEqual(run('groupvoidouts', w)[1], 1)


# --------------------------------------------------------------------------------------------------------- plans and config
NAMES = ('groupscan', 'groupfootpaths', 'groupvoidouts')


class Plans(unittest.TestCase):
    def test_dry_plans_are_game_free_and_complete(self):
        with tempfile.TemporaryDirectory() as folder:
            for name in NAMES:
                with self.subTest(name=name):
                    r = subprocess.run([sys.executable, '-B', str(KIT / (name + '_smoke.py')), 'example', '--dry'],
                                       env=offline_env(), cwd=folder, capture_output=True, text=True, timeout=30)
                    self.assertEqual(r.returncode, 0, r.stderr)
                    plan = json.loads(r.stdout)
                    self.assertEqual(plan['feature'], name)
                    self.assertTrue(plan['assertions'] and plan['commands'])
                    self.assertIn(smoke.FEATURES[name][0], plan['config_keys'])
                    self.assertTrue(plan['skips'])
                    self.assertFalse(plan['live_verified'])
            self.assertEqual(list(Path(folder).iterdir()), [])

    def test_the_smokes_are_registered_on_their_ports_and_use_the_shared_setup(self):
        for index, name in ((0, 'groupscan'), (1, 'groupfootpaths'), (2, 'groupvoidouts')):
            source = (KIT / (name + '_smoke.py')).read_text()
            self.assertIn(f"Live('{name}', __import__('sys').argv[1], {47990 + 2 * index})", source)
            self.assertTrue(source.index("entry('") < source.index('from group_live import'))
            self.assertIn('runtime.cleanup(mods, originals, check)', source)
            self.assertIn(name, smoke.BACKLOG_SMOKES)

    @unittest.skipUnless(MOD_CONFIG.exists(), 'the mod checkout is not here')
    def test_every_config_key_is_in_the_real_mods_guard(self):
        guard = smoke.config_keys(MOD_CONFIG.read_text())
        for name in NAMES:
            plan = smoke.plan(name, (KIT / (name + '_smoke.py')).read_text())
            self.assertEqual(sorted(set(plan['config_keys']) - guard), [], name)

    def test_each_smoke_names_what_it_leaves_unproven(self):
        for name in NAMES:
            source = (KIT / (name + '_smoke.py')).read_text()
            self.assertIn('Left unproven', source)
            self.assertIn('Assumptions', source)


if __name__ == '__main__':
    unittest.main()
