"""Offline coverage for the C1 acceptance smoke (`deliver`): its plan and switches, the missions.py/DELIVERY
parsers and verdicts, the exact seed-save check, and registration in dskit."""
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import smoketestenv  # noqa: F401  (a temporary DSKIT_CONFIG, before any kit module)

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import feature_smoke  # noqa: E402
import deliver_smoke as smoke  # noqa: E402

SMOKE = KIT / 'deliver_smoke.py'
MOD_CONFIG = Path(__file__).resolve().parents[3] / 'mod' / 'config.cpp'


def run(*args, **extra):
    env = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_', 'DELIVER_')) and k not in ('W', 'T', 'EV')}
    env.update(extra)
    return subprocess.run([sys.executable, '-B', str(SMOKE), *args], env=env, capture_output=True, text=True, timeout=20)


def sample(order_state='Progress', mask='2', units=(1, 1, 1, 1), include_cargo=True):
    rows = ['mission system 1234',
            # Native mission instances share display number 14 but are category detail 9: the first live C1 run
            # picked 0x3d30d9 (4010201) and the game answered "no goal delivery point".
            ' +108 id 3d30d9 state Available mask 1 flags 0 instance no no 14 detail 9',
            ' +108 id 3eb779 state Available mask 1 flags 0 instance no no 14 detail 9',
            ' +108 id 78 state %s mask %s flags 0 instance no no 14 detail 0' % (order_state, mask),
            "array +108: 6 entries, states {'Progress': 4}",
            'cargo manager 5678 records %d' % (4 if include_cargo else 0)]
    if include_cargo:
        rows += [' cargo 0 mission 78 flags204 0 point 0 live 2 kind 7 unit 0 at 0.0,0.0,0.0',
                 ' cargo 1 mission 78 flags204 0 point 0 live 2 kind 7 unit 3 at 0.0,0.0,0.0',
                 ' cargo 2 mission 78 flags204 0 point 0 live 1 kind 7 unit 1 at -1986.3,-477.5,138.6',
                 ' cargo 3 mission 78 flags204 0 point 0 live 1 kind 7 unit 2 at -1986.3,-477.5,138.6']
    rows.append('unit table 9abc: capacity 100, rows in use 4')
    rows += [' unit key %x (mission 78 unit %d) state %d raw 00' % (120 | (u << 48), u, state) for u, state in enumerate(units)]
    rows.append('save gate counts 0 0 0 0 0 0')
    return '\n'.join(rows) + '\n'


class Plan(unittest.TestCase):
    def test_plan_needs_no_session_and_writes_nothing(self):
        with tempfile.TemporaryDirectory() as folder:
            out = run('example', '--dry')
            self.assertEqual(out.returncode, 0, out.stderr)
            plan = json.loads(out.stdout)
            self.assertEqual(plan['feature'], 'deliver')
            self.assertEqual(plan['baseline'], 'story-20-order14-split --per-slot')
            self.assertEqual(plan['copies'], 2)
            self.assertTrue(plan['writes_game'] and not plan['live_verified'])
            for key in ('case_ledger', 'group_orders', 'share_story_cases'):
                self.assertIn(key, plan['config_keys'])
            self.assertTrue(any('deliver' in command for command in plan['commands']))
            for name in ('chain_done', 'order_done', 'cargo_deleted', 'lists_reset_process', 'ledger_all_delivered',
                         'save_job_observed', 'save_job_completed', 'order_done_after_save',
                         'cargo_deleted_after_save', 'lists_reset_after_save', 'original_saves_isolated'):
                self.assertIn("'%s'" % name, plan['assertions'])
            self.assertEqual(plan['seed_baselines'], ['story-20-order14-split', 'story-20-order14-split-s1',
                                                      'story-22-order14-friends-done/server-world.json'])
            self.assertEqual(plan['order']['display'], 14)
            self.assertEqual(plan['destination']['stance'], 'port-kc')
            self.assertEqual(plan['stages'], ['setup', 'arrive', 'deliver', 'verify', 'save'])
            self.assertEqual(plan['save']['bound_s'], 60)
            self.assertTrue(plan['save']['stimulus'].startswith('off'))
            self.assertTrue(any('destination stance' in step and 'port-kc' in step for step in plan['steps']))
            self.assertTrue(any('story-order key' in step for step in plan['steps']))
            self.assertTrue(any('puppet.story watch' in step and 'autosave' in step for step in plan['steps']))
            self.assertTrue(any('reread missions.py after the save job' in step for step in plan['steps']))
            self.assertTrue(plan['steps'])
            self.assertEqual(list(Path(folder).iterdir()), [])

    def test_commands_never_write_game_state(self):
        plan = json.loads(run('example', '--dry').stdout)
        commands = ' '.join(plan['commands'])
        self.assertIn("'puppet.cargo', 'deliver'", commands)
        for unsafe in ('unitlose', 'wcargo', 'puppet.story load', 'memwrite', 'killgroup', 'puppet.cargo unit'):
            self.assertNotIn(unsafe, commands)
        source = SMOKE.read_text()
        self.assertNotIn('WriteProcessMemory', source)
        self.assertNotIn('def put(', source)
        # The save verbs go through the mod's own redirected save tree (slot isolation), never a real save folder.
        self.assertIn('DELIVER_SAVE_STIMULUS', source)
        for real in ('KojimaProductions', 'AppData', 'snapshot_saves', 'save-before.json'):
            self.assertNotIn(real, source)

    def test_switches(self):
        out = run('example', '--dry', DELIVER_ORDER='10', DELIVER_MISSION='77', DELIVER_ARRIVE_S='30', DELIVER_RUN_S='40',
                  DELIVER_BASELINE='my-save', DELIVER_WORLD='my-world', DELIVER_DEST='wind-farm', DELIVER_TRAVEL_S='10',
                  DELIVER_SAVE_S='30', DELIVER_SAVE_STIMULUS='1')
        self.assertEqual(out.returncode, 0, out.stderr)
        plan = json.loads(out.stdout)
        self.assertEqual(plan['order']['mission'], 77)
        self.assertEqual(plan['baseline'], 'my-save --per-slot')
        self.assertEqual(plan['destination']['stance'], 'wind-farm')
        self.assertEqual(plan['seed_baselines'], ['my-save', 'my-save-s1', 'my-world/server-world.json'])
        self.assertEqual(plan['save']['bound_s'], 30)
        self.assertIn('limited evidence', plan['save']['stimulus'])
        for bad in (dict(DELIVER_ORDER='0'), dict(DELIVER_MISSION='0'), dict(DELIVER_ARRIVE_S='1'),
                    dict(DELIVER_RUN_S='9999'), dict(DELIVER_BASELINE='bad/name'), dict(DELIVER_AREA='70000'),
                    dict(DELIVER_DEST='bad/name'), dict(DELIVER_TRAVEL_S='1'), dict(DELIVER_TRAVEL_S='999'),
                    dict(DELIVER_SAVE_S='1'), dict(DELIVER_SAVE_S='601'), dict(DELIVER_SAVE_STIMULUS='maybe')):
            with self.subTest(bad=bad):
                self.assertNotEqual(run('example', '--dry', **bad).returncode, 0)

    def test_save_observation_is_bounded_and_the_stimulus_is_opt_in(self):
        # Default: the game's own automatic save, bounded, with no stimulus; the scenario's old defaults stay.
        default = smoke.settings({})
        self.assertEqual(default['save_s'], 60)
        self.assertFalse(default['stimulus'])
        self.assertEqual((default['display'], default['mission'], default['baseline'], default['world'],
                          default['destination']),
                         (14, 120, 'story-20-order14-split', 'story-22-order14-friends-done', 'port-kc'))
        plan = json.loads(run('example', '--dry').stdout)
        self.assertTrue(plan['save']['automatic'].startswith('after the six save-gate lists read zero'))
        self.assertIn('DELIVER_SAVE_STIMULUS=1', plan['save']['stimulus'])
        # Opt-in only: the pinned native checkpoint as the fallback, and the plan says its evidence is limited.
        self.assertTrue(smoke.settings({'DELIVER_SAVE_STIMULUS': '1'})['stimulus'])
        fallback = json.loads(run('example', '--dry', DELIVER_SAVE_STIMULUS='1').stdout)
        self.assertIn('puppet.story save 1', fallback['save']['stimulus'])
        self.assertIn('limited evidence', fallback['save']['stimulus'])
        self.assertIn("'puppet.story', 'save', '1'", SMOKE.read_text())

    def test_a_live_run_needs_a_valid_tag(self):
        self.assertNotEqual(run().returncode, 0)
        self.assertNotEqual(run('bad tag!').returncode, 0)

    @unittest.skipUnless(MOD_CONFIG.exists(), 'the mod checkout is not here')
    def test_config_keys_are_in_the_mods_guard(self):
        plan = json.loads(run('example', '--dry').stdout)
        guard = feature_smoke.config_keys(MOD_CONFIG.read_text())
        self.assertFalse(set(plan['config_keys']) - guard, set(plan['config_keys']) - guard)


class Missions(unittest.TestCase):
    def test_precondition_snapshot(self):
        snapshot = smoke.parse_missions(sample())
        self.assertTrue(snapshot['readable'])
        self.assertEqual(smoke.find_display(snapshot, 14), 120)
        target = smoke.target(snapshot, 120)
        self.assertTrue(target['under_way'])
        self.assertEqual(target['open'], [0, 1, 2, 3])
        self.assertEqual(target['pieces'], [0, 1, 2, 3])
        self.assertEqual(snapshot['gate'], [0] * 6)

    def test_a_delivered_row_is_not_a_piece_and_fails_the_target(self):
        snapshot = smoke.parse_missions(sample(units=(1, 2, 1, 1)))
        target = smoke.target(snapshot, 120)
        self.assertEqual(target['pieces'], [0, 1, 2, 3])   # the carried/stored rule needs the row and place
        self.assertEqual(target['delivered'], [1])
        self.assertEqual(target['open'], [0, 2, 3])

    def test_no_rows_or_cargo(self):
        text = 'mission system 0\ncargo manager 0 records 0\nunit table 0: capacity 0, rows in use 0\nsave gate unreadable\n'
        snapshot = smoke.parse_missions(text)
        self.assertIsNone(smoke.find_display(snapshot, 14))
        self.assertIsNone(snapshot['gate'])
        self.assertEqual(smoke.pieces(snapshot, 120), [])

    def test_native_mission_instances_are_not_the_story_order(self):
        # A native mission instance (detail 9) carries the display number but has no goal: it is never the order key.
        snapshot = smoke.parse_missions(sample())
        self.assertEqual(smoke.find_display(snapshot, 14), 120)   # 0x78, not 0x3d30d9 / 0x3eb779
        instances_only = smoke.parse_missions('\n'.join([
            'mission system 1234',
            ' +108 id 3d30d9 state Available mask 1 flags 0 instance no no 14 detail 9',
            'cargo manager 5678 records 0',
            'unit table 9abc: capacity 100, rows in use 0',
            'save gate counts 0 0 0 0 0 0']) + '\n')
        self.assertIsNone(smoke.find_display(instances_only, 14))
        # A sub order (detail 1) is still a story order if no main order has the number.
        sub = smoke.parse_missions('\n'.join([
            'mission system 1234',
            ' +108 id 90 state Progress mask 2 flags 0 instance no no 20 detail 1',
            'cargo manager 5678 records 0',
            'unit table 9abc: capacity 100, rows in use 0',
            'save gate counts 0 0 0 0 0 0']) + '\n')
        self.assertEqual(smoke.find_display(sub, 20), 0x90)

    def test_goal_line(self):
        goal = smoke.parse_goal('ORDER goal id 78 no 14 state 4 result 2 at -1986.31,-477.48,138.63 points 0')
        self.assertEqual((goal['id'], goal['no'], goal['at']), (120, 14, (-1986.31, -477.48, 138.63)))
        self.assertIsNone(smoke.parse_goal('ORDER goal done 1'))
        missing = smoke.parse_goal('ORDER goal id 78 no 14 state 4 result 2 none: no resource')
        self.assertIsNone(missing['at'])


class Autosave(unittest.TestCase):
    """The pinned story state/watch parsing: an automatic save after delivery is a changed newest save with a clear
    save job; an unchanged or still-pending job is not."""
    BASE = ('autosave0', 100, 1000)

    @staticmethod
    def line(requests=0, pending=255, newest=('autosave0', 100, 1000), prefix='STORY watch: porter=1 event=0 '):
        state = 'readable=1 in_game=1 requests=%d pending_type=%d module_state=3' % (requests, pending)
        if newest is None:
            return prefix + state + ' newest=none'
        return prefix + state + ' newest=%s size=%d time=%d' % newest

    def test_state_and_newest_parsing(self):
        state = smoke.story_activity(self.line(requests=1, pending=4))
        self.assertEqual(state, dict(readable=True, in_game=True, requests=True, pending=True))
        self.assertEqual(smoke.story_activity('STORY test: state readable=1 in_game=1 requests=0 pending_type=255 '
                                              'module_state=3 newest=none'),
                         dict(readable=True, in_game=True, requests=False, pending=False))
        self.assertIsNone(smoke.story_activity('DELIVERY done'))
        self.assertEqual(smoke.story_newest(self.line(newest=('autosave1', 200, -4640687173000000000))),
                         ('autosave1', 200, -4640687173000000000))
        self.assertIsNone(smoke.story_newest(self.line(newest=None)))

    def test_save_request_only_counts_when_the_game_admits_it(self):
        from story_save_read import save_job_observed
        self.assertFalse(save_job_observed([self.line(), self.line()], self.BASE))
        self.assertTrue(save_job_observed([self.line(pending=4)], self.BASE))
        self.assertTrue(save_job_observed([self.line(newest=('autosave1', 200, -9))], self.BASE))

    def test_automatic_save_after_delivery(self):
        lines = [self.line(),                                     # the baseline (unchanged)
                 self.line(requests=1, pending=4),                # the game is writing it
                 self.line(newest=('autosave1', 200, -4640687173000000000))]      # finished: new save, job clear
        got = smoke.save_job_finished(lines, self.BASE)
        self.assertEqual(got['index'], 2)
        self.assertEqual(got['newest'], ('autosave1', 200, -4640687173000000000))
        self.assertTrue(got['clear'])
        self.assertIn('newest save changed', got['why'])

    def test_unchanged_newest_is_not_a_save(self):
        self.assertIsNone(smoke.save_job_finished([self.line(), self.line()], self.BASE))
        # A changed newest is still not finished while the save request or pending type says writing.
        self.assertIsNone(smoke.save_job_finished([self.line(requests=1, newest=('autosave1', 200, -4640687173000000000))], self.BASE))
        self.assertIsNone(smoke.save_job_finished([self.line(pending=4, newest=('autosave1', 200, -4640687173000000000))], self.BASE))

    def test_no_readable_save_folder(self):
        # The pre-state had no readable save folder: only a request seen and cleared is the mod's own evidence.
        lines = [self.line(newest=None), self.line(requests=1, pending=4, newest=None), self.line(newest=None)]
        got = smoke.save_job_finished(lines, None)
        self.assertIsNone(got['newest'])
        self.assertIn('save request cleared', got['why'])
        self.assertIsNone(smoke.save_job_finished([self.line(newest=None)], None))

    def test_a_save_folder_appearing_from_none_is_a_save(self):
        got = smoke.save_job_finished([self.line(newest=None),
                                       self.line(newest=('autosave0', 100, 1000))], None)
        self.assertEqual(got['newest'], ('autosave0', 100, 1000))
        self.assertIn('save folder appeared', got['why'])


class Delivery(unittest.TestCase):
    DONE = ['DELIVERY started',
            'DELIVERY order 78 at point 123: 1 entry, 0 of another order taken out, 4 piece(s), 4 selected here',
            "DELIVERY the order's success queued (result screen)",
            "DELIVERY the pieces taken are deleted (the terminal's leave)",
            'DELIVERY the order is completed in this game',
            'DELIVERY done: the order is completed and counts 0 0 0 0 0 0 (saves open)',
            'DELIVERY done']

    def test_done(self):
        verdict = smoke.delivery_verdict(self.DONE)
        self.assertEqual(verdict['final'], 'done')
        self.assertEqual(verdict['counts'], [0] * 6)
        self.assertTrue(verdict['counts_reset'] and verdict['deletion_line'] and verdict['completed_line'])
        self.assertFalse(verdict['refused'])

    def test_failed_and_counts_held(self):
        failed = smoke.delivery_verdict(['DELIVERY started', 'DELIVERY failed: the order did not complete'])
        self.assertEqual(failed['final'], 'failed')
        self.assertFalse(failed['counts_reset'])
        held = smoke.delivery_verdict(['DELIVERY started',
                                       'DELIVERY the lists did not empty: counts 0 0 0 1 0 0 (autosaves stay blocked until they do)',
                                       'DELIVERY failed: the mission system\'s lists did not empty (autosaves would stay blocked)'])
        self.assertEqual(held['final'], 'failed')
        self.assertFalse(held['counts_reset'])

    def test_refusal(self):
        verdict = smoke.delivery_verdict(['DELIVERY refused: the game holds another delivery open (a terminal)'])
        self.assertEqual(verdict['final'], None)
        self.assertTrue(verdict['refused'])
        self.assertFalse(verdict['started'])


class Seeds(unittest.TestCase):
    def test_missing_seeds_names_exactly_what_is_absent(self):
        with tempfile.TemporaryDirectory() as folder:
            base = Path(folder) / 'save-baselines'
            for name in ('my-save', 'my-save-s1', 'world'):
                (base / name).mkdir(parents=True)
            (base / 'world' / 'server-world.json').write_text('{}')
            self.assertEqual(smoke.missing_seeds(folder, 'my-save', 'world'), [])
            (base / 'my-save-s1').rmdir()
            self.assertEqual(smoke.missing_seeds(folder, 'my-save', 'world'), [str(base / 'my-save-s1')])


class Destination(unittest.TestCase):
    @staticmethod
    def write(state, data):
        (Path(state) / 'story-stances.json').write_text(json.dumps(data))

    def test_reads_the_established_stance(self):
        with tempfile.TemporaryDirectory() as state:
            self.write(state, {'port-kc': {'stance': [-1984.46, -476.38, 139.23, 90],
                                           'goal': [-1985.96, -476.38, 138.63], 'note': 'order 14 goal'}})
            got = smoke.destination(state, 'port-kc')
            self.assertEqual(got['stance'], [-1984.46, -476.38, 139.23, 90.0])
            self.assertEqual(got['goal'], [-1985.96, -476.38, 138.63])
            self.assertEqual(got['name'], 'port-kc')

    def test_missing_file_entry_and_bad_stance_are_none(self):
        with tempfile.TemporaryDirectory() as state:
            self.assertIsNone(smoke.destination(state, 'port-kc'))        # no file
            self.write(state, {'port-kc': {'goal': [0, 0, 0]}})          # no stance
            self.assertIsNone(smoke.destination(state, 'port-kc'))
            self.write(state, {'port-kc': {'stance': ['a', 1, 2]}})       # not finite
            self.assertIsNone(smoke.destination(state, 'port-kc'))
            self.write(state, {'port-kc': {'stance': [0, 1]}})            # too short
            self.assertIsNone(smoke.destination(state, 'port-kc'))
            self.assertIsNone(smoke.destination(state, 'bad name!'))
            self.assertIsNone(smoke.destination(state, 'missing'))


class Registration(unittest.TestCase):
    def test_dskit_registers_it(self):
        self.assertIn('[deliver]="deliver_smoke.py 9rd"', (KIT / 'dskit').read_text())
        self.assertIn(' deliver ', (KIT / 'dskit').read_text())
        areas = (KIT / 'smoke-areas.txt').read_text()
        self.assertIn('smoke deliver        covers: story orders cargo-server', areas)
        self.assertIn('mod/delivery.*                           orders story', areas)
        readme = ''.join(p.read_text() for p in [KIT.parent / 'README.md', *sorted((KIT.parent / 'docs').glob('*.md'))])
        self.assertIn('`deliver`', readme)


if __name__ == '__main__':
    unittest.main()
