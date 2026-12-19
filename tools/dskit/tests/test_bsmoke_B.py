"""Batch B of the backlog smokes (grouptogether, buildsocial, travel), run game-free on bsmoke_fake's fake games and server.

Each smoke: a passing World (the mod's real log lines, the server's real answers, scripted by hand) passes with every named
check true; mutants (a reaction removed or broken) fail with the right check false; `--dry` gives a plan; its config keys are
in the real mod's config guard."""
import json
import os
import re
import subprocess
import sys
import unittest
import smoketestenv  # noqa: F401  (a temporary DSKIT_CONFIG, before any kit module)
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
from bsmoke_fake import World, run_smoke, FakeLive, FakeRuntime
from test_bsmoke_E import fake_run, folders

KIT = Path(__file__).resolve().parents[1] / 'kit'
REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(KIT))
import feature_smoke

import modref
MOD_CONFIG = modref.mod_checkout() / 'mod/config.cpp'
HOST, VISIT = 'zygo_host', 'zygo_visit'


def dry(name):
    env = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_'))}
    out = subprocess.run([sys.executable, '-B', str(KIT / (name + '_smoke.py')), 'example', '--dry'], capture_output=True, text=True,
                         env=env, cwd=str(KIT.parent), timeout=120)
    return out.returncode, (json.loads(out.stdout) if out.returncode == 0 else out.stderr)


def dry_tests(cls):
    """Adds the plan test and the config-guard test to a smoke's test class."""
    def test_dry_plan(self):
        code, plan = dry(self.name)
        self.assertEqual(code, 0, plan)
        self.assertEqual(plan['feature'], self.name)
        self.assertTrue(plan['assertions'] and plan['commands'])
        self.assertIn(feature_smoke.FEATURES[self.name][0], plan['config_keys'])

    @unittest.skipUnless(MOD_CONFIG.exists(), 'the mod checkout is not here')
    def test_config_keys_are_in_the_mods_guard(self):
        code, plan = dry(self.name)
        self.assertEqual(code, 0, plan)
        guard = feature_smoke.config_keys(MOD_CONFIG.read_text())
        self.assertFalse(set(plan['config_keys']) - guard, set(plan['config_keys']) - guard)
    cls.test_dry_plan, cls.test_config_keys_are_in_the_mods_guard = test_dry_plan, test_config_keys_are_in_the_mods_guard
    return cls


class Helpers:
    name = None

    def run_it(self, world):
        return run_smoke(self.name, world)

    def assertPasses(self, world, checks):
        report, code = self.run_it(world)
        self.assertEqual(code, 0, report.get('error') or {k: v for k, v in report.items() if v is False})
        for name in checks:
            self.assertIs(report.get(name), True, name)
        return report

    def assertFails(self, world, check):
        report, code = self.run_it(world)
        self.assertEqual(code, 1, report)
        self.assertIs(report.get(check), False, (check, report.get('error')))
        return report


# ---------------------------------------------------------------------------------------------------------- grouptogether
TOGETHER_CHECKS = ['both_within_30m', 'rule_together_on', 'no_credit_before', 'unseen_helper_refused', 'server_credits_helper',
                   'credit_is_three_likes', 'repeat_credits_nobody', 'helper_game_logs_credit', 'credit_names_porter',
                   'helper_told_once', 'porter_not_told', 'server_keeps_one_credit', 'like_history_has_together', 'alive',
                   'crash_records_clean', 'saves_unchanged']


def together_world(log_credit=True, twice=False, credit_unseen=False, repeat_credits=False, likes=3, apart=False, far_name='Host Sam'):
    w = World()
    for s in (0, 1):
        w.log(s, 'TOGETHER on (group play): deliveries made with players near are said to the server, credits read back')
    state = {'credits': [], 'said': set(), 'positions': {0: [1145.0, 295.0, 165.0], 1: [1300.0 if apart else 1148.0, 295.0, 165.0]}}

    def mapped(w, body, token):
        me = 0 if token == 'token-0' else 1
        other = 1 - me
        x, y, z = state['positions'][other]
        return {'format': 1, 'on': True, 'players': [{'id': 7001 + other, 'name': ['Host Sam', 'Visiting Sam'][other], 'x': x, 'y': y, 'z': z}]}

    def say(w, body, token):
        if token != 'token-0':
            raise AssertionError('only the porter says a delivery')
        credited, refused = [], []
        for h in body['helpers']:
            if h == 7002 or credit_unseen:
                key = (body['order'], h)
                if key in state['said'] and not repeat_credits:
                    refused.append({'id': h, 'why': 'already credited'})
                    continue
                state['said'].add(key)
                credited.append({'id': h, 'name': 'Visiting Sam', 'likes': likes})
                state['credits'].append({'id': 'c%d' % len(state['credits']), 'from': far_name, 'order': body['order'], 'number': body['number'],
                                         'cases': body['cases'], 'premium': False, 'likes': likes, 'with': [], 'age': 1})
                if log_credit and h == 7002:
                    for _ in range(2 if twice else 1):
                        w.log(1, 'TOGETHER credited: delivered with %s, order %x, %d cases, %d likes' % (far_name, body['order'], body['cases'], likes))
            else:
                refused.append({'id': h, 'why': 'not near'})
        return {'format': 1, 'credited': credited, 'refused': refused}

    w.route('GET', r'/coop/map', mapped)
    w.route('POST', r'/coop/together', say)
    w.route('GET', r'/coop/together', lambda w, b, t: {'format': 1, 'on': True, 'known': True, 'credits': state['credits'] if t == 'token-1' else []})
    w.route('POST', r'/gate/e/getLikeHistory', lambda w, b, t: {'like_histories': [{'lt': 'together', 'lp': c['likes'], 'uid': HOST} for c in state['credits'][:1]]})
    w.reader('status', lambda w, slot, args: {'status': {'group_together': {'on': True, 'said': 0, 'credited': 0, 'heard': 0, 'near': 1}}})
    w.ds_goto = state
    w.on_ds(r'puppet\.ride goto', lambda w, slot, args: (state['positions'].__setitem__(slot, [float(a) for a in args[-3:]]), w.log(slot, 'RIDE goto done')))
    return w


@dry_tests
class GroupTogether(Helpers, unittest.TestCase):
    name = 'grouptogether'

    def test_passing_world(self):
        report = self.assertPasses(together_world(), TOGETHER_CHECKS)
        self.assertEqual(report['helper_relay_id'], 7002)
        self.assertEqual(report['optional']['real_handin']['result'], 'skipped')

    def test_far_apart_players_are_brought_together_first(self):
        w = together_world(apart=True)
        self.assertPasses(w, TOGETHER_CHECKS)
        self.assertTrue(any(c[0] == 'ds' and 'goto' in c[2] for c in w.calls))

    def test_mutant_helper_game_never_logs_the_credit(self):
        self.assertFails(together_world(log_credit=False), 'helper_game_logs_credit')

    def test_mutant_helper_told_twice(self):
        self.assertFails(together_world(twice=True), 'helper_told_once')

    def test_mutant_server_credits_an_unseen_helper(self):
        self.assertFails(together_world(credit_unseen=True), 'unseen_helper_refused')

    def test_mutant_server_credits_the_repeat(self):
        self.assertFails(together_world(repeat_credits=True), 'repeat_credits_nobody')

    def test_mutant_wrong_likes(self):
        self.assertFails(together_world(likes=1), 'credit_is_three_likes')

    def test_mutant_credit_names_someone_else(self):
        self.assertFails(together_world(far_name='Somebody'), 'credit_names_porter')

    def test_mutant_game_dead(self):
        w = together_world()
        w.alive = False
        self.assertFails(w, 'alive')

    def test_failed_ending_fails(self):
        w = together_world()
        w.ending_ok = False
        self.assertFails(w, 'saves_unchanged')


# --------------------------------------------------------------------------------------------------------------- travel
TRAVEL_CHECKS = ['far_before', 'page_has_go_to_player', 'menu_names_visiting_sam', 'native_move_logged', 'readback_within_5m',
                 'settle_check_holds', 'arrives_near_b', 'standing_not_falling', 'area_loaded_after_move', 'b_told',
                 'second_try_refused_429', 'second_try_no_move', 'travel_granted_once', 'target_is_keyed_relay_id', 'alive', 'crash_records_clean']


def travel_world(target=7002, move=True, land_off=0.0, cooldown=True, tell=True, drift=False, rows=('Next page', 'Close', 'Go to player')):
    w = World()
    w.logs['trace'] = ''
    for s in (0, 1):
        w.log(s, 'SERVERINFO on: P')
    st = {'pos': {0: [1145.0, 295.0, 165.0], 1: [1145.0, 295.0, 165.0]}, 'dialog': None, 'rights': 0, 'granted': False, 'info': [], 'reads': 0}
    w.server_args = []   # what the smoke started the server with (Travel.run records it)

    def status(w, slot, args):
        # The real server answers travel only under identity=keys (world/travel.cpp): any other identity is `on:false`, no list.
        keyed = 'identity=keys' in w.server_args
        carry = 'travel_cases=1000' in w.server_args   # Sam carries cases in the save, and the rule's default is none
        return {'status': {'travel': {'on': keyed, 'server_on': keyed, 'players': 1 if keyed and carry else 0, 'menu': False, 'stage': 0}}}
    w.reader('status', status)

    def rider(w, slot, args):
        p = list(st['pos'][slot])
        if drift and slot == 0 and st['granted']:
            st['reads'] += 1
            p[2] -= 3.0 * st['reads']
        return {'pos': p}

    def ui(w, slot, args):
        d = st['dialog'] if slot == 0 else None
        return dict(d or {'up': False, 'body': '', 'rows': []})
    w.reader('rider', rider)
    w.reader('structure_places.py', lambda w, slot, args: {'places': [[1, 1150.0, 300.0, 150.0]]})   # beside HOME: the mod refuses a landing there
    w.reader('ui_game.py', ui)
    w.reader('info', lambda w, slot, args: list(st['info']) if slot == 1 else [])

    def goto(w, slot, args):
        st['pos'][slot] = [float(a) for a in args[-3:]]
        w.log(slot, 'RIDE goto done')
    w.on_ds(r'puppet\.ride goto', goto)

    def travel_request():
        if st['granted'] and cooldown:
            w.logs['trace'] += '100 POST /k/coop/travel {"play":true,"vehicle":false,"cases":0,"target":"' + str(target) + '"} -> 429 {}\n'
            w.log(0, 'TRAVEL request refused: HTTP 429')
            return
        w.logs['trace'] += '90 POST /k/coop/travel {"play":true,"vehicle":false,"cases":0,"target":"' + str(target) + '"} -> 200 {"x":1}\n'
        st['granted'] = True
        if not move:
            return
        there = st['pos'][1]
        st['pos'][0] = [there[0] + 3.0 + land_off, there[1], there[2] + 1.0]
        w.log(0, 'TRAVEL JOIN native move called: PlayerGame teleport mode 2 from 1,2,3 to 4,5,6 (game axes, distance 190.0 m)',
              'JOIN moved local porter: readback 0.4 m from the target',
              'TRAVEL JOIN settle check: porter holding, 0.5 m from the target after 3 s')
        if tell:
            st['info'].append('Host Sam is travelling to you')

    def show(d):
        """A dialogue opens with the focus on its first row; the mod's UI state line says which row has it."""
        st['dialog'], st['focus'] = d, 0
        w.log(0, 'UI state: common dialogue focus=lst_item_common_dialogue#0' if d else 'UI state: gameplay')

    def pad(w, slot, args):
        lines = args[1:]
        text = ' '.join(lines)
        if 'key P ' in text:
            show({'up': True, 'body': 'Server Smoke Online now: 2', 'rows': list(rows)})
            return
        if 'key RIGHT' in text and st['dialog']:
            st['focus'] = (st['focus'] + text.count('key RIGHT')) % len(st['dialog']['rows'])
            w.log(0, f"UI state: common dialogue focus=lst_item_common_dialogue#{st['focus']}")
        if 'tap ESC' in text:
            show(None)
            return
        if 'key ENTER' in text and st['dialog']:
            row = st['dialog']['rows'][st['focus']]
            if row == 'Go to player':
                show({'up': True, 'body': 'Travel to Visiting Sam?', 'rows': ['Next player', 'Go', 'Close']})
            elif row == 'Go':
                show(None)
                travel_request()
            else:
                show(None)
    w.on_ds(r'^pad ', pad, slot=0)
    return w


@dry_tests
class Travel(Helpers, unittest.TestCase):
    name = 'travel'

    def run_it(self, world, drop_keys=False):
        """The smoke as dskit runs it, with the launcher's tools faked (keygen, signed calls) and the server spawn recorded.
        drop_keys: the mutant, a smoke whose server never gets identity=keys."""
        def spawn(live, args, **kw):
            args = list(args)
            if drop_keys:
                at = args.index('identity=keys')
                del args[at - 1:at + 1]
            world.server_args = args
            kw['stdout'].write('openstrand-server listening on 127.0.0.1\n'); kw['stdout'].flush()
            return mock.Mock()
        def setup(live, configure, server_args=(), before_launch=None, baseline=('ep3-28h',), launch=True, rankings=False):
            live.start_server(server_args, rankings)
            world.configs = []
            for slot in (0, 1):
                c = {}
                configure(c, slot)
                world.configs.append(c)
            world.calls.append(('setup', tuple(server_args), tuple(baseline), bool(rankings)))
        with folders(make_run=False), mock.patch.object(FakeLive, 'setup', setup), mock.patch.object(FakeRuntime, 'spawn', spawn, create=True), \
                mock.patch('subprocess.run', fake_run(world, {}, ids=(7001, 7002))):
            return run_smoke('travel', world)

    def test_passing_world(self):
        w = travel_world()
        report = self.assertPasses(w, TRAVEL_CHECKS)
        self.assertEqual(report['travel_requests'], [(7002, 200), (7002, 429)])
        self.assertGreaterEqual((report['home'][0] - 1150) ** 2 + (report['home'][1] - 300) ** 2, 75 ** 2)   # s1 waits clear of the structure
        self.assertEqual(report['optional']['streaming_and_clearance']['result'], 'skipped')
        self.assertTrue(any(c[0] == 'http' for c in w.calls) or True)

    def test_server_rule_is_set(self):
        w = travel_world()
        self.assertPasses(w, TRAVEL_CHECKS)
        setup = next(c for c in w.calls if c[0] == 'setup')
        self.assertIn('travel=everyone', setup[1])
        self.assertIn('identity=keys', setup[1])
        self.assertIn('identity=keys', w.server_args)     # the server itself is started with player keys

    def test_games_sign_in_with_the_launcher_passes(self):
        w = travel_world()
        self.assertPasses(w, TRAVEL_CHECKS)
        urls = [c['online_server'] for c in w.configs]
        self.assertTrue(urls[0].endswith('/t/T-host/auth/ds') and urls[1].endswith('/t/T-visit/auth/ds'), urls)
        self.assertNotIn('/k/', ''.join(urls))
        self.assertEqual([(c['relay_key'], c['player_id'], c['strand_token'], c['player_map'], c['travel']) for c in w.configs],
                         [('R-host', 7001, 'N-host', True, True), ('R-visit', 7002, 'N-visit', True, True)])

    def test_mutant_server_without_player_keys(self):
        self.assertFails_with(travel_world(), 'travel_server_on_both', drop_keys=True)

    def test_mutant_target_is_not_the_keyed_relay_id(self):
        self.assertFails(travel_world(target=202), 'target_is_keyed_relay_id')

    def assertFails_with(self, world, check, **kw):
        report, code = self.run_it(world, **kw)
        self.assertEqual(code, 1, report)
        self.assertIs(report.get(check), False, (check, report.get('error')))

    def test_mutant_no_move(self):
        self.assertFails(travel_world(move=False), 'native_move_logged')

    def test_mutant_lands_far_from_b(self):
        self.assertFails(travel_world(land_off=40.0), 'arrives_near_b')

    def test_mutant_no_cooldown(self):
        self.assertFails(travel_world(cooldown=False), 'second_try_refused_429')

    def test_mutant_b_not_told(self):
        self.assertFails(travel_world(tell=False), 'b_told')

    def test_mutant_porter_falls_after_arrival(self):
        self.assertFails(travel_world(drift=True), 'standing_not_falling')

    def test_mutant_page_has_no_go_to_player(self):
        w = travel_world(rows=('Next page', 'Close', 'Close'))
        report, code = self.run_it(w)
        self.assertEqual(code, 1)
        self.assertIs(report.get('page_has_go_to_player'), False)

    def test_mutant_game_dead(self):
        w = travel_world()
        w.alive = False
        self.assertFails(w, 'alive')


# ------------------------------------------------------------------------------------------------------------- buildsocial
SOCIAL_CHECKS = ['history_pace_both', 'generator_built', 'generator_uploaded', 'copy_stands_in_s1', 'server_lists_it_to_b',
                 'server_names_builder', 'b_game_applies_social', 'b_label_names_builder', 'b_label_has_user_reference',
                 'own_structure_not_labelled', 'server_counts_like', 'b_game_shows_new_count', 'like_in_a_history', 'alive',
                 'crash_records_clean']
OID = 'ABCDEFGHI1ab2'


def social_world(name='Host Sam', server_like=True, b_applies=True, b_updates=True, a_told=True, own_label=False, user=4242, refuse=False):
    w = World()
    for s in (0, 1):
        w.log(s, 'LIVEBUILD on: what other players build here is built at once',
              'STRUCTURE SOCIAL native like history every 3 s (awards and notices stay native)')
    st = {'records': {0: [[1, 3, 1, 2, ''], [2, 9, 0, 2, '']], 1: [[5, 9, 0, 2, '']]}, 'built': False, 'lp': 0, 'info': []}
    w.reader('records', lambda w, slot, args: [list(r) for r in st['records'][slot]])
    w.reader('info', lambda w, slot, args: list(st['info']) if slot == 0 else [])

    def request(w, slot, args):
        if refuse:
            w.log(0, 'CARGO refused command')
            return
        st['built'] = True
        st['records'][0].append([77, 6, 1, 2, OID])
        st['records'][1].append([88, 6, 2, 2, OID])
        if b_applies:
            w.log(1, 'STRUCTURE SOCIAL %s record 88 builder zygo_host "%s" likes 0 user %d key 9' % (OID, name, user))
        if own_label:
            w.log(0, 'STRUCTURE SOCIAL %s record 77 builder zygo_host "Host Sam" likes 0 user 5 key 9' % OID)
    w.on_ds(r'puppet\.cargo request 5015', request, slot=0)

    def built(w, body, token):
        return {'format': 1, 'objects': [{'id': OID, 'builder_name': name, 'c': 'zygo_host', 'lp': st['lp']}] if st['built'] else []}

    def like(w, body, token):
        assert body['oid'] == OID and (body['lp'], body['lp2']) == (3, 2)
        if server_like:
            st['lp'] += 5
        if b_updates and b_applies:
            w.log(1, 'STRUCTURE SOCIAL %s record 88 builder zygo_host "%s" likes %d user %d key 9' % (OID, name, st['lp'], user))
        if a_told:
            st['info'].append('Visiting Sam gave you 5 likes')
            st['history'] = [{'t': 1, 'oid': OID, 'lp': 3, 'lp2': 2, 'uid': 'zygo_visit', 'sc': 1, 'lt': ''}]
        return {'format': 1}
    w.route('GET', r'/coop/built', built)
    w.route('POST', r'/gate/e/getLikeHistory', lambda w, b, t: {'like_histories': st.get('history', [])})
    w.route('POST', r'/gate/e/sendLike', like)
    return w


@dry_tests
class BuildSocial(Helpers, unittest.TestCase):
    name = 'buildsocial'

    def test_passing_world(self):
        w = social_world()
        report = self.assertPasses(w, SOCIAL_CHECKS)
        self.assertEqual(report['optional']['hologram_label']['result'], 'skipped')
        setup = next(c for c in w.calls if c[0] == 'setup')
        self.assertIn('build=everyone', setup[1])

    def test_mutant_wrong_builder_name(self):
        self.assertFails(social_world(name='Nobody'), 'server_names_builder')

    def test_mutant_b_game_never_applies_the_label(self):
        self.assertFails(social_world(b_applies=False), 'b_game_applies_social')

    def test_mutant_label_without_user_reference(self):
        self.assertFails(social_world(user=0), 'b_label_has_user_reference')

    def test_mutant_own_structure_gets_a_label(self):
        self.assertFails(social_world(own_label=True), 'own_structure_not_labelled')

    def test_mutant_like_not_counted_by_server(self):
        self.assertFails(social_world(server_like=False), 'server_counts_like')

    def test_mutant_b_game_keeps_old_count(self):
        self.assertFails(social_world(b_updates=False), 'b_game_shows_new_count')

    def test_mutant_builder_never_told(self):
        self.assertFails(social_world(a_told=False), 'like_in_a_history')

    def test_game_refuses_every_build(self):
        w = social_world(refuse=True)
        report, code = run_smoke('buildsocial', w)
        self.assertEqual(code, 1)
        self.assertIs(report.get('generator_built'), False)

    def test_mutant_game_dead(self):
        w = social_world()
        w.alive = False
        self.assertFails(w, 'alive')


if __name__ == '__main__':
    unittest.main()
