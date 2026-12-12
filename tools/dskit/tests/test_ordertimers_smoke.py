"""Offline coverage for the B7 order-timer acceptance smoke and its read-only reader: the plan and switches, the
TIMERS line parsers, the premise/refusal decisions, the paired-timer verdicts, the server admission, the reader's
timer/order decode on fake process memory, and registration in dskit."""
import json
import math
import os
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

import smoketestenv  # noqa: F401  (a temporary DSKIT_CONFIG, before any kit module)

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import feature_smoke  # noqa: E402
import ordertimers_smoke as smoke  # noqa: E402
import ordertimers_read as reader  # noqa: E402
import ordertimers_native as native  # noqa: E402

SMOKE = KIT / 'ordertimers_smoke.py'
MOD_CONFIG = Path(__file__).resolve().parents[3] / 'mod' / 'config.cpp'
MOD_TIMERS = Path(__file__).resolve().parents[3] / 'mod' / 'ordertimers.h'
MOD_LAYOUT = Path(__file__).resolve().parents[3] / 'mod' / 'gamelayout.h'
MOD_ORDERS = Path(__file__).resolve().parents[3] / 'mod' / 'orders.cpp'
MOD_OFFSETS = Path(__file__).resolve().parents[3] / 'mod' / 'game_offsets.md'
PLACES = Path(__file__).resolve().parents[3] / 'data' / 'story' / 'places.txt'
BASE = 0x140000000


def run(*args, **extra):
    env = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_', 'ORDERTIMERS_')) and k not in ('W', 'T', 'EV')}
    env.update(extra)
    return subprocess.run([sys.executable, '-B', str(SMOKE), *args], env=env, capture_output=True, text=True, timeout=20)


class Plan(unittest.TestCase):
    def test_plan_needs_no_session_and_writes_nothing(self):
        with tempfile.TemporaryDirectory() as folder:
            out = run('example', '--dry')
            self.assertEqual(out.returncode, 0, out.stderr)
            plan = json.loads(out.stdout)
            self.assertEqual(plan['feature'], 'ordertimers')
            self.assertEqual(plan['baseline'], 'ep3-28h')
            self.assertEqual(plan['copies'], 2)
            self.assertTrue(plan['writes_game'] and not plan['live_verified'])
            for key in ('group_orders', 'share_story_cases', 'case_ledger', 'story_timers'):
                self.assertIn(key, plan['config_keys'])
            self.assertEqual(plan['order']['mission'], 0x10e)
            self.assertEqual(plan['order']['display'], 38)
            self.assertEqual(plan['order']['mission_hex'], '10E')
            self.assertEqual(plan['settings']['order']['key'], 'order-38')
            for name in ('timers_within_1s', 'no_premature_end', 'timers_running_both', 'server_timer_admitted_s0',
                         'follower_set_observed', 'order_progress_both_final'):
                self.assertIn("'%s'" % name, plan['assertions'])
            self.assertTrue(any("'puppet.cargo', 'order'" in command for command in plan['commands']))
            self.assertTrue(any("'puppet.cargo', 'goal'" in command for command in plan['commands']))
            self.assertTrue(any('read-only census' in step for step in plan['steps']))
            self.assertTrue(any('missing-stage' in step for step in plan['steps']))
            self.assertTrue(any('skipped' in step for step in plan['steps']))
            self.assertTrue(any('missing native stage' in finding for finding in plan['findings']))
            self.assertEqual(list(Path(folder).iterdir()), [])

    def test_switches(self):
        out = run('example', '--dry', ORDERTIMERS_SAVE='full --only autosave6', ORDERTIMERS_STAGGER_S='5',
                  ORDERTIMERS_OBSERVE_S='20', ORDERTIMERS_TOLERANCE_S='0.75', ORDERTIMERS_STEP_S='0.5')
        self.assertEqual(out.returncode, 0, out.stderr)
        plan = json.loads(out.stdout)
        self.assertEqual(plan['baseline'], 'full --only autosave6')
        settings = plan['settings']
        self.assertEqual(settings['baseline'], ['full', '--only', 'autosave6'])
        self.assertEqual((settings['stagger_s'], settings['observe_s'], settings['tolerance_s'], settings['step_s']),
                         (5.0, 20.0, 0.75, 0.5))
        for bad in (dict(ORDERTIMERS_ORDER='order-13'), dict(ORDERTIMERS_SAVE='../secret'),
                    dict(ORDERTIMERS_SAVE='full --only'), dict(ORDERTIMERS_STAGGER_S='11'),
                    dict(ORDERTIMERS_OBSERVE_S='4'), dict(ORDERTIMERS_TOLERANCE_S='0'),
                    dict(ORDERTIMERS_TOLERANCE_S='3'), dict(ORDERTIMERS_STEP_S='0'),
                    dict(ORDERTIMERS_START_WAIT_S='1'), dict(ORDERTIMERS_START_TIMER='native')):
            with self.subTest(bad=bad):
                self.assertNotEqual(run('example', '--dry', **bad).returncode, 0)

    def test_a_live_run_needs_a_valid_tag(self):
        self.assertNotEqual(run().returncode, 0)
        self.assertNotEqual(run('bad tag!').returncode, 0)

    @unittest.skipUnless(MOD_CONFIG.exists(), 'the mod checkout is not here')
    def test_config_keys_are_in_the_mods_guard(self):
        plan = json.loads(run('example', '--dry').stdout)
        guard = feature_smoke.config_keys(MOD_CONFIG.read_text())
        self.assertFalse(set(plan['config_keys']) - guard, set(plan['config_keys']) - guard)

    def test_default_commands_never_write_a_timer_or_other_game_state(self):
        plan = json.loads(run('example', '--dry').stdout)
        # The opt-in lab start is listed in the plan's static commands, but the default run's setting keeps it off.
        self.assertEqual(plan['settings']['start_timer'], '')
        commands = ' '.join(plan['commands'])
        self.assertIn("'puppet.cargo', 'order'", commands)
        for unsafe in ('unitlose', 'puppet.cargo unit', 'puppet.cargo finish', 'puppet.cargo deliver',
                       'memwrite', 'setElapsed', 'WriteProcessMemory', 'SetCurTime'):
            self.assertNotIn(unsafe, commands)
        source = SMOKE.read_text()
        self.assertNotIn('WriteProcessMemory', source)
        self.assertNotIn('setElapsed', source)

    def test_lab_timer_start_is_opt_in(self):
        default = json.loads(run('example', '--dry').stdout)
        self.assertEqual(default['settings']['start_timer'], '')
        self.assertFalse(any('timerstart' in step for step in default['steps']))
        self.assertFalse(default['native']['writes_timers'])
        lab = json.loads(run('example', '--dry', ORDERTIMERS_START_TIMER='lab').stdout)
        self.assertEqual(lab['settings']['start_timer'], 'lab')
        self.assertTrue(lab['native']['writes_timers'])
        self.assertTrue(any('timerstart' in step for step in lab['steps']))
        self.assertIn("'puppet.cargo', 'timerstart'", ' '.join(lab['commands']))
        for bad in (dict(ORDERTIMERS_START_TIMER='native'), dict(ORDERTIMERS_START_TIMER='1')):
            with self.subTest(bad=bad):
                self.assertNotEqual(run('example', '--dry', **bad).returncode, 0)

    def test_lab_start_decision(self):
        standby = dict(id=1, state=2)
        running = dict(id=1, state=0)
        self.assertEqual(smoke.lab_start_decision(standby, dict(id=1, state=2)), ('start', ''))
        self.assertEqual(smoke.lab_start_decision(running, dict(id=1, state=0))[0], 'already')
        self.assertEqual(smoke.lab_start_decision(standby, dict(id=2, state=2))[0], 'skip')
        self.assertEqual(smoke.lab_start_decision(standby, running)[0], 'skip')
        self.assertEqual(smoke.lab_start_decision(None, standby)[0], 'skip')

    def test_native_start_is_opt_in_and_guarded(self):
        lab = json.loads(run('example', '--dry').stdout)
        self.assertEqual(lab['start_mode'], 'lab')
        self.assertFalse(lab['native']['enabled'])
        self.assertIn("'puppet.cargo', 'order'", ' '.join(lab['commands']))
        native_plan = json.loads(run('example', '--dry', ORDERTIMERS_START='native').stdout)
        self.assertEqual(native_plan['start_mode'], 'native')
        info = native_plan['native']
        self.assertTrue(info['enabled'])
        self.assertFalse(info['writes_timers'])
        self.assertEqual(info['order'], dict(display=38, mission=0x10e, title=native.ORDER_TITLE,
                                            name='[URGENT] Emergency Provisions Delivery: South Knot City'))
        self.assertEqual(info['sender_terminal']['name'], 'Lake Knot City')
        self.assertEqual(info['sender_terminal']['key'], 'lake-knot')
        self.assertEqual(info['sender_terminal']['goal'], [2587.29, 2013.84, 208.63])
        self.assertEqual(info['sender_terminal']['stance'], [2587.29, 2011.64, 208.63, 90.0])
        self.assertEqual(info['checkpoint']['save'], 'ep3-28h')
        self.assertIn('exact Order No. 38 + full title', info['guards'])
        self.assertEqual(info['page_keys'], list(native.TAB_KEYS))
        self.assertEqual(info['page_keys'], ['RB', 'LB'])
        self.assertTrue(any('press RB' in command for command in info['commands']))
        self.assertTrue(any('Accept Order(s)' in command for command in info['commands']))
        self.assertTrue(any('orders for Sam' in step or 'Orders for Sam' in step for step in info['steps']))
        self.assertTrue(any('Lake Knot City' in step and 'walk-in search' in step for step in info['steps']))
        self.assertTrue(any('native UI start' in step for step in native_plan['steps']))
        self.assertTrue(any('Lake Knot City' in step and 'walk-in search' in step for step in native_plan['steps']))
        self.assertFalse(any("'puppet.cargo', 'order'" in command for command in info['commands']))
        for unsafe in ('setElapsed', 'WriteProcessMemory', 'SetCurTime', 'TIMERS set', 'TIMERS hold'):
            self.assertNotIn(unsafe, ' '.join(info['commands']))
            self.assertNotIn(unsafe, (KIT / 'ordertimers_native.py').read_text())

    def test_native_start_refuses_a_bad_mode_or_unconfirmed_checkpoint(self):
        for bad in (dict(ORDERTIMERS_START='ui'),
                    dict(ORDERTIMERS_START='native', ORDERTIMERS_SAVE='full'),
                    dict(ORDERTIMERS_START='native', ORDERTIMERS_SAVE='ep3-28h --only autosave6')):
            with self.subTest(bad=bad):
                self.assertNotEqual(run('example', '--dry', **bad).returncode, 0)


class Parsers(unittest.TestCase):
    CENSUS = 'TIMERS census: 4 timer object(s) in the manager, 1 not a supported timer object, 2 started here, 1 shared here, 3 heard'

    def test_census_takes_the_newest(self):
        row = smoke.census(self.CENSUS)
        self.assertEqual((row['N'], row['U'], row['T'], row['S'], row['H']), (4, 1, 2, 1, 3))
        newer = smoke.census(self.CENSUS + '\n' + self.CENSUS.replace('4 timer', '5 timer').replace('1 shared', '2 shared'))
        self.assertEqual((newer['N'], newer['S']), (5, 2))
        self.assertIsNone(smoke.census('no census here'))

    def test_readiness(self):
        self.assertEqual(smoke.readiness('TIMERS on: the mission event timers')['kind'], 'on')
        self.assertEqual(smoke.readiness('TIMERS unavailable: the timer vtable\'s SetCurTime is not the pinned one')['kind'],
                         'unavailable')
        self.assertEqual(smoke.readiness('TIMERS idle: no strand token')['detail'], 'no strand token')
        self.assertIsNone(smoke.readiness('nothing'))

    def test_timer_write(self):
        wrote = smoke.timer_write('TIMERS set mission 270 timer 3 to player 99\'s time: 1.000000 s -> 4.000000 s of '
                                  '1200.000000 (SetCurTime called)')
        self.assertEqual((wrote['act'], wrote['mission'], wrote['id'], wrote['player'], wrote['wrote']), ('set', 270, 3, 99, True))
        refused = smoke.timer_write('TIMERS hold mission 270 timer 3 to player 99\'s time: 1199.000000 s -> 1197.000000 s of '
                                    '1200.000000 (SetCurTime not called: off Windows or the timer object changed)')
        self.assertEqual((refused['act'], refused['wrote']), ('hold', False))
        self.assertIsNone(smoke.timer_write('TIMERS on'))

    def test_stage_lines_goals_under_way_and_story_events(self):
        text = '\n'.join([
            'noise before',
            'TIMERS on: verified',
            'TIMERS census: 1 timer object(s) in the manager, 0 not a supported timer object, 1 started here, 0 shared here, 0 heard',
            'ORDER goal id 10e no 38 state 4 result 2 at 1.00,2.00,3.00 points 1',
            'ORDER goal id 14 no 2 state 4 result 2 none: no point',
            'CASES orders under way: 270(2 delivered, destination known)',
            'STORYCASES order 270 no longer under way: completed',
            'noise after'])
        rows = smoke.stage_lines(text)
        self.assertEqual(rows[0], 'TIMERS on: verified')
        self.assertNotIn('noise', ' '.join(rows))
        one = smoke.goal_rows(text, 0x10e)
        self.assertEqual((one[0]['id'], one[0]['points'], one[0]['found']), (0x10e, 1, True))
        none = smoke.goal_rows(text, 0x14)
        self.assertEqual((none[0]['points'], none[0]['found']), (None, False))
        self.assertEqual(smoke.goal_rows(text, 0x99), [])
        self.assertTrue(smoke.under_way(text, 270))
        self.assertFalse(smoke.under_way('CASES orders under way: none', 270))
        self.assertIsNone(smoke.under_way('nothing here', 270))
        view = dict(events=[dict(kind='caseready', key=0x10e, value=1, party=2, own=False, age=200, stamp=5),
                            dict(kind='caseready', key=0x10e, value=2, party=2, own=False, age=10, stamp=9),
                            dict(kind='caseready', key=0x10e, value=1, party=3, own=True, age=100, stamp=7),
                            dict(kind='caseready', key=0x10f, value=1, party=2, own=False, age=100, stamp=8),
                            dict(kind='timer', key=253, value=1, party=2, own=False, age=100)])
        ready = smoke.story_events(view, 0x10e)
        self.assertEqual([(r['party'], r['own'], r['value'], r['stamp']) for r in ready],
                         [(2, False, 2, 9), (3, True, 1, 7)])

    def test_parse_baseline(self):
        self.assertEqual(smoke.parse_baseline('ep3-28h'), ['ep3-28h'])
        self.assertEqual(smoke.parse_baseline('full --only autosave6'), ['full', '--only', 'autosave6'])
        for bad in ('', '../x', 'full --only', 'full --per-slot x', 'a b c d'):
            with self.subTest(bad=bad):
                with self.assertRaises(ValueError):
                    smoke.parse_baseline(bad)

    def test_settings_defaults_and_refusals(self):
        with mock.patch.dict(os.environ, {}, clear=False):
            for key in list(os.environ):
                if key.startswith('ORDERTIMERS_'):
                    del os.environ[key]
            s = smoke.settings()
            self.assertEqual(s['mission'], 0x10e)
            self.assertEqual(s['baseline'], ['ep3-28h'])
            self.assertEqual(s['tolerance_s'], 1.0)
            self.assertEqual(s['start_timer'], '')
        with mock.patch.dict(os.environ, {'ORDERTIMERS_ORDER': 'order-38', 'ORDERTIMERS_SAVE': 'x'}, clear=False):
            self.assertEqual(smoke.settings()['order']['display'], 38)
        with mock.patch.dict(os.environ, {'ORDERTIMERS_ORDER': 'order-99'}, clear=False):
            with self.assertRaises(ValueError):
                smoke.settings()

    def test_walk_settings_and_carried_at(self):
        with mock.patch.dict(os.environ, {'ORDERTIMERS_START': 'native', 'ORDERTIMERS_WALK_S': '90'}, clear=False):
            self.assertEqual(smoke.settings()['walk_s'], 90.0)
            self.assertEqual(smoke.settings()['walk_key'], 'S')
        with mock.patch.dict(os.environ, {'ORDERTIMERS_START': 'native', 'ORDERTIMERS_WALK_KEY': 'q'}, clear=False):
            with self.assertRaises(ValueError):
                smoke.settings()
        for env in ({'ORDERTIMERS_START': 'native', 'ORDERTIMERS_WALK_S': '300'},
                    {'ORDERTIMERS_START': 'lab', 'ORDERTIMERS_WALK_S': '30'}):
            with self.subTest(env=env), mock.patch.dict(os.environ, env, clear=False):
                with self.assertRaises(ValueError):
                    smoke.settings()
        data = dict(cargo=dict(entries=[dict(mission=5, at=[1, 2, 3]), dict(mission=0x10e, at=[2586.96, 1864.04, 219.26])]))
        self.assertEqual(smoke.carried_at(data, 0x10e), [2587.0, 1864.0, 219.3])
        self.assertIsNone(smoke.carried_at(data, 7))
        self.assertIsNone(smoke.carried_at({}, 0x10e))

    def test_goto_point_and_its_settings(self):
        self.assertIsNone(smoke.parse_point(''))
        self.assertEqual(smoke.parse_point('1437.8,-1230.6,142.4'), [1437.8, -1230.6, 142.4])
        for bad in ('1,2', '1,2,3,4', 'a,b,c', '1,2,nan', '1,2,20000'):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                smoke.parse_point(bad)
        env = {'ORDERTIMERS_START': 'native', 'ORDERTIMERS_GOTO': '1437.8,-1230.6,142.4'}
        with mock.patch.dict(os.environ, env, clear=False):
            s = smoke.settings()
            self.assertEqual((s['goto'], s['arrive_wait_s']), ([1437.8, -1230.6, 142.4], 90.0))
        for extra in ({'ORDERTIMERS_START': 'lab'}, {'ORDERTIMERS_DEPART_M': '150'}, {'ORDERTIMERS_ARRIVE_WAIT_S': '400'}):
            with self.subTest(extra=extra), mock.patch.dict(os.environ, {**env, **extra}, clear=False):
                with self.assertRaises(ValueError):
                    smoke.settings()

    def test_bare_control_settings(self):
        with mock.patch.dict(os.environ, {'ORDERTIMERS_START': 'native', 'ORDERTIMERS_BARE': '1'}, clear=False):
            self.assertTrue(smoke.settings()['bare'])
        with mock.patch.dict(os.environ, {'ORDERTIMERS_START': 'lab', 'ORDERTIMERS_BARE': '1'}, clear=False):
            with self.assertRaises(ValueError):
                smoke.settings()
        config = Path(smoke.__file__).resolve().parents[3] / 'mod' / 'config.cpp'
        if config.exists():
            text = config.read_text()
            for key in smoke.BARE_OFF:
                self.assertIn(f'"{key}"', text, key)
        self.assertNotIn('story_timers', smoke.BARE_OFF)
        self.assertNotIn('group_orders', smoke.BARE_OFF)

    def test_mission_start_probe_setting(self):
        """ORDERTIMERS_PROBE=1 sets the lab probe key on both copies and copies its MSTART lines into the report."""
        with mock.patch.dict(os.environ, {}, clear=False):
            for key in list(os.environ):
                if key.startswith('ORDERTIMERS_'):
                    del os.environ[key]
            self.assertFalse(smoke.settings()['probe'])
        with mock.patch.dict(os.environ, {'ORDERTIMERS_PROBE': '1'}, clear=False):
            self.assertTrue(smoke.settings()['probe'])
        config = {}
        smoke.configure(config, 0, dict(probe=True))
        self.assertTrue(config.get('lab_mission_start_probe'))
        config = {}
        smoke.configure(config, 0, dict(probe=False))
        self.assertNotIn('lab_mission_start_probe', config)
        self.assertEqual(smoke.mstart_lines('noise\nMSTART transition mission=270\nMSTART counters detail=1\n'),
                         ['MSTART transition mission=270', 'MSTART counters detail=1'])
        self.assertEqual(smoke.mstart_lines(''), [])
        plan = json.loads(run('example', '--dry', ORDERTIMERS_PROBE='1').stdout)
        self.assertIn('lab_mission_start_probe', plan['config_keys'])
        self.assertTrue(plan['settings']['probe'])

    def test_depart_point_and_its_settings(self):
        self.assertEqual(smoke.depart_point(native.LAKE_KNOT_CITY, 150), [2587.29, 1863.84, 228.63])
        with mock.patch.dict(os.environ, {'ORDERTIMERS_START': 'native', 'ORDERTIMERS_DEPART_M': '150'}, clear=False):
            self.assertEqual(smoke.settings()['depart_m'], 150.0)
        for env in ({'ORDERTIMERS_START': 'native', 'ORDERTIMERS_DEPART_M': '500'},
                    {'ORDERTIMERS_START': 'lab', 'ORDERTIMERS_DEPART_M': '150'}):
            with self.subTest(env=env), mock.patch.dict(os.environ, env, clear=False):
                with self.assertRaises(ValueError):
                    smoke.settings()


def doc(mission=0x10e, state=1, result=1, display=38, category=0, extra=None):
    entries = {format(mission, 'X'): dict(id=mission, id_hex=format(mission, 'X'), state=state, state_name='Available',
                                          result=result, flags=0, display=display, category=category)}
    entries.update(extra or {})
    return dict(timers=dict(ok=True, count=0, unsupported=0, timers=[]),
                orders=dict(ok=True, total=2, entries=entries))


def started(mission=0x10e, timer_id=3, state=0, limit=1200.0, elapsed=5.0, ask=0):
    return dict(id=timer_id, mission=mission, state=state, state_name='Running', limit=limit, elapsed=elapsed,
                ask=ask, display=1, vtable='0x3eb8520', supported=True, wire_key=(mission << 20) | timer_id)


class Decisions(unittest.TestCase):
    def test_newly_progress_names_only_other_orders_that_changed(self):
        before = dict(entries={'10E': dict(id=0x10e, state=1), '14': dict(id=0x14, state=4),
                               '82': dict(id=0x82, state=1)})
        after = dict(entries={'10E': dict(id=0x10e, state=4), '14': dict(id=0x14, state=4),
                              '82': dict(id=0x82, state=4), '96': dict(id=0x96, state=4)})
        rows = smoke.newly_progress(before, after, 0x10e)
        self.assertEqual([row['id'] for row in rows], [0x82, 0x96])
        self.assertEqual(smoke.newly_progress(before, before, 0x10e), [])
        self.assertEqual(smoke.newly_progress({'entries': {'10E': dict(id=0x10e, state=1)}},
                                              {'entries': {'10E': dict(id=0x10e, state=4)}}, 0x10e), [])

    def test_start_decision(self):
        self.assertEqual(smoke.start_decision(doc(), doc(), 0x10e), dict(action='start', start0=True, start1=True))
        both = smoke.start_decision(doc(state=4, result=2), doc(state=4, result=2), 0x10e)
        self.assertEqual(both['action'], 'already')
        one = smoke.start_decision(doc(state=4, result=2), doc(), 0x10e)
        self.assertEqual(one, dict(action='start', start0=False, start1=True))
        absent = smoke.start_decision(doc(), dict(orders=dict(ok=True, total=0, entries={})), 0x10e)
        self.assertEqual((absent['action'], absent['kind']), ('skip', 'starting_order_absent'))
        completed = smoke.start_decision(doc(state=16, result=4), doc(state=16, result=4), 0x10e)
        self.assertEqual((completed['action'], completed['kind']), ('skip', 'starting_state_absent'))

    def test_diagnose_timers(self):
        on = dict(kind='on', detail='verified', line='TIMERS on: verified')
        unavailable = dict(kind='unavailable', detail='the timer vtable is not the pinned one', line='')
        idle = dict(kind='idle', detail='no strand token', line='')
        self.assertEqual(smoke.diagnose_timers(dict(timers=dict(ok=False, why='no timer manager')), 0x10e, on, None)['kind'],
                         'missing_timer_manager')
        with self.assertRaises(RuntimeError):
            smoke.diagnose_timers(dict(timers=dict(ok=False, why='timer list unreadable')), 0x10e, on, None)
        self.assertEqual(smoke.diagnose_timers(doc(), 0x10e, unavailable, None)['kind'], 'gate_refused')
        self.assertEqual(smoke.diagnose_timers(doc(), 0x10e, idle, None)['kind'], 'unsupported_context')
        good = dict(doc(), timers=dict(ok=True, count=1, unsupported=0, timers=[started()]))
        self.assertTrue(smoke.diagnose_timers(good, 0x10e, on, None)['ok'])
        unsupported = dict(doc(), timers=dict(ok=True, count=1, unsupported=1, timers=[dict(started(), supported=False)]))
        self.assertEqual(smoke.diagnose_timers(unsupported, 0x10e, on, None)['kind'], 'unsupported_timer_object')
        self.assertEqual(smoke.diagnose_timers(doc(), 0x10e, on, dict(N=3, U=1, T=0, S=0, H=0))['kind'],
                         'unsupported_timer_object')
        self.assertEqual(smoke.diagnose_timers(doc(), 0x10e, on, dict(N=0, U=0, T=0, S=0, H=0))['kind'], 'missing_timer')
        self.assertEqual(smoke.diagnose_timers(doc(), 0x10e, on, dict(N=3, U=0, T=0, S=0, H=0))['kind'], 'no_started_timer')
        self.assertEqual(smoke.diagnose_timers(doc(), 0x10e, on, None)['kind'], 'no_timer_for_mission')

    def test_timer_stage_names_the_missing_native_start(self):
        standby = dict(started(state=2, elapsed=0.0), state_name='StandBy')
        data = {0: dict(doc(), timers=dict(ok=True, count=1, unsupported=0, timers=[standby])),
                1: dict(doc(), timers=dict(ok=True, count=1, unsupported=0, timers=[standby]))}
        stage = smoke.timer_stage(data, 0x10e)
        self.assertFalse(stage['s0']['running'])
        self.assertEqual(stage['s0']['states'], ['StandBy'])
        why = smoke.native_stage_why(stage)
        self.assertIn('StandBy', why)
        self.assertIn('StartMissionEventTimer', why)
        self.assertIn('0x33c9780', why)
        running = dict(started(state=0, elapsed=5.0), state_name='Running')
        good = {0: dict(doc(), timers=dict(ok=True, count=1, unsupported=0, timers=[running])),
                1: dict(doc(), timers=dict(ok=True, count=1, unsupported=0, timers=[running]))}
        self.assertEqual(smoke.native_stage_why(smoke.timer_stage(good, 0x10e)), '')
        self.assertIn('no timer row', smoke.native_stage_why(smoke.timer_stage({0: doc(), 1: doc()}, 0x10e)))
        self.assertIsNone(smoke.stage_verdict(smoke.timer_stage(good, 0x10e)))
        kind, why = smoke.stage_verdict(stage, {'share_story_cases': {'missing': ['s0: no caseready']}})
        self.assertEqual(kind, 'timer_not_started')
        self.assertIn('share_story_cases is also not satisfied', why)
        self.assertIn('no caseready', why)

    def test_share_prerequisites(self):
        def rows(count):
            return dict(doc(), units=dict(ok=True, why='', entries=[dict(mission=0x10e, unit=i, state=1)
                                                                    for i in range(count)]),
                        cargo=dict(ok=True, why='', entries=[dict(mission=0x10e, unit=i) for i in range(count)]))
        texts = {0: 'ORDER goal id 10e no 38 state 4 result 2 at 1,2,3 points 1\n'
                    'CASES orders under way: 270(2 delivered, destination known)',
                 1: 'ORDER goal id 10e no 38 state 4 result 2 at 1,2,3 points 1\n'
                    'CASES orders under way: 270(2 delivered, destination known)'}
        views = {0: dict(events=[dict(kind='caseready', key=0x10e, value=1, party=2, own=False, age=100)]),
                 1: dict(events=[dict(kind='caseready', key=0x10e, value=1, party=1, own=False, age=100)])}
        good = smoke.share_prerequisites({0: rows(2), 1: rows(2)}, views, texts, 0x10e)
        self.assertEqual(good['missing'], [])
        self.assertEqual(good['slots']['s0']['peers'], [2])
        few = smoke.share_prerequisites({0: rows(1), 1: rows(1)},
                                        {0: dict(events=[]), 1: dict(events=[])}, texts, 0x10e)
        self.assertTrue(any('at least two' in m for m in few['missing']), few)
        self.assertTrue(any('caseready' in m for m in few['missing']), few)
        off = smoke.share_prerequisites({0: rows(2), 1: rows(2)}, views, texts, 0x10e, rules={'story_cases': 'off'})
        self.assertIn('the server rule story_cases is off', off['missing'])
        repeated = {slot: text + '\n' + text for slot, text in texts.items()}
        self.assertEqual(smoke.share_prerequisites({0: rows(2), 1: rows(2)}, views, repeated, 0x10e)['missing'], [])
        multi = {slot: 'ORDER goal id 10e no 38 state 4 result 2 at 1,2,3 points 3' for slot in (0, 1)}
        more = smoke.share_prerequisites({0: rows(2), 1: rows(2)}, views, multi, 0x10e)
        self.assertTrue(any('more than one goal point' in m for m in more['missing']), more)
        broken = smoke.share_prerequisites({0: dict(doc(), units=dict(ok=False, why='unit table unreadable')),
                                            1: rows(2)}, views, texts, 0x10e)
        self.assertTrue(any('unit table is unreadable' in m for m in broken['missing']), broken)

    def test_elapsed_and_would_end(self):
        timer = started(state=0, limit=1200.0, elapsed=1199.5)
        self.assertAlmostEqual(smoke.elapsed_now(timer, 1.0), 1200.5)
        self.assertTrue(smoke.would_end(timer, 1.0))
        self.assertFalse(smoke.would_end(dict(timer, ask=0x20), 1.0))
        self.assertFalse(smoke.would_end(dict(timer, state=1), 1.0))
        self.assertEqual(smoke.timer_left(timer, 0.0), 0.5)

    def test_judge_pair(self):
        a, b = started(elapsed=10.0), started(elapsed=9.5)
        ok = smoke.judge_pair(a, b, 0.0, 0.0, 1.0)
        self.assertTrue(ok['ok'], ok)
        self.assertAlmostEqual(ok['difference'], -0.5)
        ahead = smoke.judge_pair(started(elapsed=10.0), started(elapsed=11.5), 0.0, 0.0, 1.0)
        self.assertFalse(ahead['ok'])
        self.assertIn('ahead', ahead['why'])
        behind = smoke.judge_pair(started(elapsed=10.0), started(elapsed=8.0), 0.0, 0.0, 1.0)
        self.assertFalse(behind['ok'])
        self.assertIn('behind', behind['why'])
        self.assertFalse(smoke.judge_pair(started(), started(limit=900.0), 0.0, 0.0, 1.0)['ok'])
        self.assertFalse(smoke.judge_pair(started(), started(state=1), 0.0, 0.0, 1.0)['ok'])
        end = smoke.judge_pair(started(elapsed=1200.0), started(elapsed=1200.0), 0.0, 0.0, 1.0)
        self.assertTrue(end['premature_end'])
        self.assertFalse(end['ok'])

    def test_admission(self):
        timer = started()
        event = dict(kind='timer', key=(0x10e << 20) | 3, value=1, party=77, age=500,
                     data=[3.0, 1200.0, 6.0, 1.0], stamp=9)
        view = dict(on=True, orders=True, events=[event])
        got = smoke.admission(view, 0x10e, timer)
        self.assertTrue(got['ok'], got)
        self.assertEqual((got['party'], got['age']), (77, 500))
        self.assertIsNotNone(smoke.timer_event(dict(on=False, orders=True, events=[event]), 0x10e, 3))
        self.assertIsNone(smoke.timer_event(dict(on=True, orders=False, events=[event]), 0x10e, 3))
        stale = smoke.admission(dict(view, events=[dict(event, age=2500)]), 0x10e, timer)
        self.assertFalse(stale['ok'])
        wrong = smoke.admission(dict(view, events=[dict(event, data=[3.0, 900.0, 6.0, 1.0])]), 0x10e, timer)
        self.assertFalse(wrong['ok'])
        self.assertIsNone(smoke.timer_event(dict(view, events=[dict(event, key=1)]), 0x10e, 3))


def native_line(menu='Mission', focus='', text='', dialog='none', dialogtext='', layers='14/0',
                flags='TerminalOperation+Cutscene'):
    line = (f'UI state: menu flags={flags} page=0:ui_device_menu_view phase=2 layers={layers} world=1 item=unknown '
            f'menu={menu} focus={focus} text="{text}" dialog={dialog}')
    if dialogtext:
        line += f' dialogtext="{dialogtext}"'
    return line


def _offset_direction(goal, stance):
    """The compass direction from GOAL to STANCE, as the kit's `puppet.ride place` headings use it."""
    return round(math.degrees(math.atan2(stance[1] - goal[1], stance[0] - goal[0])) % 360, 1)


ORDER = dict(key='order-38', mission=0x10e, display=38, name='[URGENT] Emergency Provisions Delivery: South Knot City',
             title='Emergency Provisions Delivery: South Knot City')
STARTING = native_line(menu='unknown', focus='', text='', flags='Loading')
FIRST = native_line(menu='Delivery', focus='itm_delivery_first_menu#0',
                     text='Take on delivery requests.|Take on Orders|Take on Orders')
SECOND = native_line(menu='Delivery', focus='itm_delivery_second_menu#0', text='Orders for Sam|Orders for Sam')
LIST_38 = native_line(menu='Mission', focus='lst_item_mission_list#0',
                      text='Order for Sam / Main|[Order No. 38] Emergency Provisions Delivery: South Knot City|20 min')
SUMMARY_38 = native_line(menu='Mission', focus='pnl_mission_summary#1',
                         text='Order for Sam / Main|Delivery Volume|[Order No. 38] Emergency Provisions Delivery: South Knot City')
SELECTED_38 = native_line(menu='Mission', focus='lst_item_mission_list#0',
                          text='Order for Sam / Main|[Order No. 38] Emergency Provisions Delivery: South Knot City|Selected')
HEAVY = native_line(menu='Mission', focus='lst_item_mission_menu_confirmation_dialog_ok#0',
                    dialog='pnl_mission_menu_confirmation_dialog')
BAGGAGE = native_line(menu='Baggage', focus='lst_item_baggage_menu_top#0')
ACTION = native_line(menu='Baggage', focus='itm_baggage_menu_action_list_item#0')
HEAD_OUT = native_line(menu='Preparation', focus='pnl_dvc_prep_accept_confirm_ok#0',
                       dialog='pnl_dvc_prep_accept_confirm')
IN_WORLD = 'UI state: gameplay flags=AllowPathRecord page=unknown world=1 item=unknown menu=unknown focus=unknown dialog=unknown'

# The native lines a live run records at Lake Knot City Distribution Center (2026-12-12, save ep3-28h). The Orders for
# Sam submenu names only its description at row 0. The Mission page's rows are itm_mission_menu_list_item#N; at the
# time the evidence was recorded the screen reader showed text="" for them because the row's decorative panels and
# cursor variants come before its text panel and exceeded its 64-node budget. The row's own Select dialog is the
# small page that names the order.
REAL_ORDERS_FOR_SAM_DESCRIPTION = native_line(
    menu='Delivery', focus='itm_delivery_second_menu#0',
    text="Take on orders for which Sam's services in particular have been requested.|"
         "Take on orders for which Sam's services in pa")
REAL_MISSION_ROW_1 = native_line(menu='Mission', focus='itm_mission_menu_list_item#1', text='', layers='11/0')
REAL_MISSION_ROW_2 = native_line(menu='Mission', focus='itm_mission_menu_list_item#2', text='', layers='11/0')
REAL_SELECT_38 = native_line(menu='Mission', focus='itm_mission_menu_select1', text='Select',
                             dialog='pnl_mission_menu_select',
                             dialogtext='Select|Cancel|Order No. 38|Emergency Provisions Delivery: South Knot City')
REAL_SELECT_39 = native_line(menu='Mission', focus='itm_mission_menu_select1', text='Select',
                             dialog='pnl_mission_menu_select',
                             dialogtext='Select|Cancel|Order No. 39|Escape the Battlefield')
REAL_SELECT_UNNAMED = native_line(menu='Mission', focus='itm_mission_menu_select1', text='Select',
                                  dialog='pnl_mission_menu_select', dialogtext='Select|Cancel')
# With the reader's node budget covering the row's decorative children, the same live row shows its own number field
# and name. Its Select dialog may still repeat only Select/Cancel, so the row text is the identity that was verified.
REAL_LIST_38 = native_line(menu='Mission', focus='itm_mission_menu_list_item#1', layers='11/0',
                           text='38|Emergency Provisions Delivery: South Knot City|20 min')
# The real two-row Orders-for-Sam list from the live evidence (2026-12-12, ep3-28h at the Distribution Centre South of
# Lake Knot City). DOWN at itm_mission_menu_list_item#2 wraps back to #1 on the next press, so a naive scan bounces
# between 36 and 37 until its timeout.
REAL_LIST_36 = native_line(menu='Mission', focus='itm_mission_menu_list_item#1', layers='11/0',
                           text='36|Retrieval: Sticky Guns|Retrieval: Sticky Guns|≈901')
REAL_LIST_37 = native_line(menu='Mission', focus='itm_mission_menu_list_item#2', layers='11/0',
                           text='37|Sewing Kit Delivery: Cosplayer|Sewing Kit Delivery: Cosplayer|≈29')
# The same row after a tab/page key that did not move the list; only the read counters differ.
REAL_LIST_36_AGAIN = native_line(menu='Mission', focus='itm_mission_menu_list_item#1', layers='12/0',
                                 text='36|Retrieval: Sticky Guns|Retrieval: Sticky Guns|≈901')
# A later tab of the same Mission page whose list holds the exact order (a page fixture; the live run has not shown
# this tab yet).
REAL_LIST_38_ON_NEXT_TAB = native_line(menu='Mission', focus='itm_mission_menu_list_item#1', layers='12/0',
                                       text='38|Emergency Provisions Delivery: South Knot City|'
                                            'Emergency Provisions Delivery: South Knot City|20 min')
REAL_SELECTED_38_ON_NEXT_TAB = native_line(menu='Mission', focus='itm_mission_menu_list_item#1', layers='12/0',
                                           text='38|Emergency Provisions Delivery: South Knot City|'
                                                'Emergency Provisions Delivery: South Knot City|Selected')
REAL_SELECT_38_UNNAMED = native_line(menu='Mission', focus='itm_mission_menu_select1', text='Select',
                                     dialog='pnl_mission_menu_select', dialogtext='Select|Cancel')


def through_summary(flow):
    for line in (FIRST, SECOND, LIST_38):
        flow.step(line)
    return flow.step(SUMMARY_38)


class NativeFlow(unittest.TestCase):
    def test_live_orders_for_sam_description_requires_the_matching_submenu_row(self):
        description = ("Take on orders for which Sam's services in particular have been requested.|"
                       "Take on orders for which Sam's services in pa")
        flow = native.GuardedOrderFlow(ORDER)
        flow.step(FIRST)
        self.assertEqual(flow.step(native_line(menu='Delivery', focus='itm_delivery_second_menu#1',
                                               text=description))['action'], 'up')
        self.assertEqual(flow.step(native_line(menu='Delivery', focus='itm_delivery_second_menu#0',
                                               text='Standard Orders'))['action'], 'up')
        self.assertEqual(flow.step(native_line(menu='Delivery', focus='itm_delivery_second_menu#0',
                                               text=description))['action'], 'enter')
        self.assertEqual(flow.step(LIST_38)['action'], 'enter')

    def test_ui_fields_exact_order_and_summary_marker(self):
        fields = native.ui_fields(LIST_38)
        self.assertEqual((fields['menu'], fields['focus_id'], fields['dialog']),
                         ('Mission', 'lst_item_mission_list', 'none'))
        self.assertIn('[Order No. 38]', fields['text'])
        self.assertTrue(native.exact_order('[Order No. 38] Emergency Provisions Delivery: South Knot City', ORDER))
        self.assertTrue(native.exact_order('Order No. 38 | [URGENT] Emergency Provisions Delivery: South Knot City', ORDER))
        self.assertFalse(native.exact_order('[Order No. 39] Emergency Provisions Delivery: South Knot City', ORDER))
        self.assertFalse(native.exact_order('[Order No. 38] Smart Drug Delivery', ORDER))
        self.assertFalse(native.exact_order('', ORDER))
        self.assertTrue(native.summary_marker(SUMMARY_38))
        self.assertFalse(native.summary_marker(LIST_38))

    def test_flow_reaches_accept_only_on_the_exact_order(self):
        flow = native.GuardedOrderFlow(ORDER)
        self.assertEqual(flow.step(FIRST)['action'], 'enter')
        self.assertEqual(flow.step(SECOND)['action'], 'enter')
        opened = flow.step(LIST_38)
        self.assertEqual((opened['action'], flow.phase), ('enter', 'summary_wait'))
        selected = flow.step(SUMMARY_38)
        self.assertEqual((selected['action'], flow.phase), ('enter', 'select_wait'))
        accepted = flow.step(SELECTED_38)
        self.assertEqual((accepted['action'], flow.phase), ('accept', 'accept'))
        self.assertTrue(native.exact_order(native.ui_fields(flow.selected_ui)['text'], ORDER))
        self.assertEqual(flow.evidence()['rows'][0]['focus'], 'lst_item_mission_list#0')

    def test_flow_scrolls_past_other_orders(self):
        flow = native.GuardedOrderFlow(ORDER)
        flow.step(FIRST); flow.step(SECOND)
        other = native_line(menu='Mission', focus='lst_item_mission_list#0',
                            text='Order for Sam / Main|[Order No. 39] Escape the Battlefield|unstated')
        self.assertEqual(flow.step(other)['action'], 'down')
        self.assertEqual(flow.step(LIST_38)['action'], 'enter')

    def test_flow_refuses_a_title_or_number_mismatch(self):
        wrong_number = native_line(menu='Mission', focus='lst_item_mission_list#0',
                                   text='[Order No. 39] Emergency Provisions Delivery: South Knot City')
        flow = native.GuardedOrderFlow(ORDER)
        flow.step(FIRST); flow.step(SECOND)
        with self.assertRaises(native.NativeStop) as caught:
            flow.step(wrong_number)
        self.assertEqual(caught.exception.kind, 'order_number_mismatch')
        wrong_title = native_line(menu='Mission', focus='lst_item_mission_list#0',
                                  text='[Order No. 38] Smart Drug Delivery')
        flow = native.GuardedOrderFlow(ORDER)
        flow.step(FIRST); flow.step(SECOND)
        with self.assertRaises(native.NativeStop) as caught:
            flow.step(wrong_title)
        self.assertEqual(caught.exception.kind, 'order_title_mismatch')

    def test_flow_records_a_missing_order_instead_of_accepting(self):
        flow = native.GuardedOrderFlow(ORDER, max_list_scrolls=2)
        flow.step(FIRST); flow.step(SECOND)
        other = native_line(menu='Mission', focus='lst_item_mission_list#0',
                            text='[Order No. 39] Escape the Battlefield')
        self.assertEqual(flow.step(other)['action'], 'down')
        self.assertEqual(flow.step(other)['action'], 'down')
        with self.assertRaises(native.NativeStop) as caught:
            flow.step(other)
        self.assertEqual(caught.exception.kind, 'order_not_in_list')
        self.assertEqual(caught.exception.evidence['list_scrolls'], 3)
        self.assertTrue(caught.exception.evidence['rows'])

    def test_flow_never_selects_without_the_summary_marker(self):
        flow = native.GuardedOrderFlow(ORDER, max_waits=3)
        flow.step(FIRST); flow.step(SECOND); flow.step(LIST_38)
        actions = []
        for _ in range(12):
            try:
                actions.append(flow.step(LIST_38)['action'])
            except native.NativeStop as reason:
                self.assertEqual(reason.kind, 'ui_state_not_reached')
                break
        else:
            self.fail('the flow never stopped on a summary without Delivery Volume')
        self.assertNotIn('accept', actions)
        self.assertEqual(flow.phase, 'summary_wait')

    def test_flow_refuses_the_cancel_dialog(self):
        flow = native.GuardedOrderFlow(ORDER)
        flow.step(FIRST); flow.step(SECOND); flow.step(LIST_38); flow.step(SUMMARY_38)
        cancel = native_line(menu='Mission', focus='lst_item_mission_list#0',
                             text='Cancel the selected order?')
        with self.assertRaises(native.NativeStop) as caught:
            flow.step(cancel)
        self.assertEqual(caught.exception.kind, 'cancel_dialog')

    def test_terminal_metadata_names_the_confirmed_sender_and_checkpoint(self):
        sender = native.SENDER_TERMINAL
        self.assertEqual((sender['key'], sender['name']), ('lake-knot', 'Lake Knot City'))
        self.assertEqual(sender['goal'], (2587.29, 2013.84, 208.63))
        self.assertEqual(sender['stance'], (2587.29, 2011.64, 208.63, 90.0))
        self.assertEqual(sender['front_deg'], 270.0)
        # The Distribution Center south of Lake Knot City stays a named sender, with its own proven tries.
        self.assertEqual(native.SENDERS['lake-knot-dc']['stance'], (1052.25, 410.97, 143.63, 291.1))
        self.assertEqual(native.CHECKPOINT['save'], 'ep3-28h')
        self.assertIn('2026-12-11', native.CHECKPOINT['source'])
        self.assertIn('ep3-28h', native.CHECKPOINT['source'])

    @unittest.skipUnless(PLACES.exists(), 'the data checkout is not here')
    def test_sender_goal_matches_the_places_table(self):
        line = next(row for row in PLACES.read_text().splitlines()
                    if row.split('#', 1)[0].split()[:1] == ['lake-knot'])
        fields = line.split('#', 1)[0].split()
        self.assertEqual(int(fields[1]), 200)   # the central region ep3-28h loads
        self.assertEqual(tuple(round(float(value), 2) for value in fields[2:5]),
                         native.LAKE_KNOT_CITY['goal'])

    def test_order_38_resolves_to_the_lake_knot_city_sender(self):
        self.assertIs(native.sender_for({'sender': 'lake-knot'}), native.LAKE_KNOT_CITY)
        self.assertIs(native.sender_for({}), native.SENDER_TERMINAL)
        self.assertIs(native.sender_for({'sender': 'lake-knot-dc'}), native.LAKE_KNOT_DC)
        with self.assertRaises(ValueError):
            native.sender_for({'sender': 'not-a-terminal'})

    def test_terminal_search_is_derived_from_the_delivery_point_and_bounded(self):
        sender = native.LAKE_KNOT_CITY
        tries = native.terminal_tries(sender)
        self.assertLessEqual(len(tries), native.MAX_TERMINAL_TRIES)
        # The first try is the statically derived stance: 2.2 m along the delivery point's +Col0 (270 deg).
        self.assertEqual(tries[0], (sender['stance'], ''))
        self.assertEqual(_offset_direction(sender['goal'], sender['stance']), 270.0)
        spots = {spot for spot, _ in tries}
        self.assertEqual(len(spots), 2 * 8)   # two radii, eight directions (the front one has a nudge twin)
        for spot, _ in tries:
            distance = math.hypot(spot[0] - sender['goal'][0], spot[1] - sender['goal'][1])
            self.assertIn(round(distance, 1), native.STANCE_RADII)
            want = math.degrees(math.atan2(sender['goal'][1] - spot[1], sender['goal'][0] - spot[0])) % 360
            self.assertLess(abs((spot[3] - want + 180) % 360 - 180), 0.2, spot)
        # The DC keeps its four explicitly proven tries.
        dc = native.SENDERS['lake-knot-dc']
        self.assertEqual(native.terminal_tries(dc), dc['tries'])
        self.assertEqual(len(dc['tries']), 4)

    def test_real_mission_rows_open_their_select_dialog_and_accept_only_that_order(self):
        flow = native.GuardedOrderFlow(ORDER)
        self.assertEqual(flow.step(FIRST)['action'], 'enter')
        self.assertEqual(flow.step(REAL_ORDERS_FOR_SAM_DESCRIPTION)['action'], 'enter')
        opened = flow.step(REAL_MISSION_ROW_1)
        self.assertEqual((opened['action'], flow.phase), ('enter', 'row_open'))
        self.assertEqual(flow.row_focus, 'itm_mission_menu_list_item#1')
        selected = flow.step(REAL_SELECT_38)
        self.assertEqual((selected['action'], flow.phase), ('enter', 'select_done'))
        self.assertTrue(flow.order_verified)
        self.assertEqual(flow.verified_focus, 'itm_mission_menu_list_item#1')
        accepted = flow.step(REAL_MISSION_ROW_1)
        self.assertEqual((accepted['action'], flow.phase), ('accept', 'accept'))
        flow.force_accept_guard(REAL_MISSION_ROW_1)

    def test_the_cursor_the_game_moves_after_select_still_accepts_but_no_later_move_does(self):
        # b7-title2: after Select the game moved the cursor from #1 (order 38) to #3 (order 72) by itself.
        moved = ('UI state: menu flags=TerminalOperation+Cutscene page=0:ui_device_menu_view phase=2 layers=11/0 '
                 'world=1 item=unknown menu=Mission focus=itm_mission_menu_list_item#3 '
                 'text="72|[V] Recovery: Chip Stolen by MULEs|[V] Recovery: Chip Stolen by MULEs|\u224868" dialog=none')
        elsewhere = moved.replace('itm_mission_menu_list_item#3', 'itm_mission_menu_list_item#2')
        flow = native.GuardedOrderFlow(ORDER)
        flow.step(FIRST); flow.step(REAL_ORDERS_FOR_SAM_DESCRIPTION); flow.step(REAL_MISSION_ROW_1)
        self.assertEqual(flow.step(REAL_SELECT_38)['action'], 'enter')
        accepted = flow.step(moved)
        self.assertEqual((accepted['action'], flow.phase), ('accept', 'accept'))
        self.assertEqual(flow.evidence()['focus_after_select'], 'itm_mission_menu_list_item#3')
        flow.force_accept_guard(moved)
        with self.assertRaises(native.NativeStop):
            flow.force_accept_guard(elsewhere)

    def test_real_mission_dialog_for_another_order_is_cancelled_and_scanned_past(self):
        flow = native.GuardedOrderFlow(ORDER)
        flow.step(FIRST); flow.step(REAL_ORDERS_FOR_SAM_DESCRIPTION); flow.step(REAL_MISSION_ROW_1)
        cancelled = flow.step(REAL_SELECT_39)
        self.assertEqual((cancelled['action'], flow.phase), ('escape', 'row_cancel'))
        self.assertFalse(flow.order_verified)
        scrolled = flow.step(REAL_MISSION_ROW_1)
        self.assertEqual((scrolled['action'], flow.phase), ('down', 'list'))
        self.assertIn('itm_mission_menu_list_item#1', flow.opened_rows)
        opened = flow.step(REAL_MISSION_ROW_2)
        self.assertEqual((opened['action'], flow.phase), ('enter', 'row_open'))

    def test_real_mission_dialog_without_the_order_name_is_cancelled(self):
        flow = native.GuardedOrderFlow(ORDER)
        flow.step(FIRST); flow.step(REAL_ORDERS_FOR_SAM_DESCRIPTION); flow.step(REAL_MISSION_ROW_1)
        cancelled = flow.step(REAL_SELECT_UNNAMED)
        self.assertEqual((cancelled['action'], flow.phase), ('escape', 'row_cancel'))
        self.assertFalse(flow.order_verified)

    def test_real_mission_rows_are_never_reopened(self):
        flow = native.GuardedOrderFlow(ORDER)
        flow.step(FIRST); flow.step(REAL_ORDERS_FOR_SAM_DESCRIPTION)
        flow.step(REAL_MISSION_ROW_1); flow.step(REAL_SELECT_39); flow.step(REAL_MISSION_ROW_1)
        flow.step(REAL_MISSION_ROW_2); flow.step(REAL_SELECT_39); flow.step(REAL_MISSION_ROW_2)
        # The next DOWN wraps back to #1: a positive end, never a second open of a row already rejected.
        wrapped = flow.step(REAL_MISSION_ROW_1)
        self.assertEqual((wrapped['action'], wrapped['key']), ('tab_next', 'RB'))
        # Neither tab key moves the list: the walk names the end instead of re-opening or looping.
        same = native_line(menu='Mission', focus='itm_mission_menu_list_item#1', text='', layers='12/0')
        self.assertEqual(flow.step(same)['key'], 'LB')
        with self.assertRaises(native.NativeStop) as caught:
            flow.step(native_line(menu='Mission', focus='itm_mission_menu_list_item#1', text='', layers='13/0'))
        self.assertEqual(caught.exception.kind, 'order_not_in_list')
        self.assertEqual(caught.exception.evidence['opened_rows'],
                         ['itm_mission_menu_list_item#1', 'itm_mission_menu_list_item#2'])

    def test_live_two_row_list_wrap_pages_to_the_next_tab_and_accepts_the_exact_order(self):
        flow = native.GuardedOrderFlow(ORDER)
        flow.step(FIRST); flow.step(REAL_ORDERS_FOR_SAM_DESCRIPTION)
        self.assertEqual(flow.step(REAL_LIST_36)['action'], 'down')
        self.assertEqual(flow.step(REAL_LIST_37)['action'], 'down')
        wrapped = flow.step(REAL_LIST_36)
        self.assertEqual((wrapped['action'], wrapped['key']), ('tab_next', 'RB'))
        evidence = flow.evidence()
        self.assertEqual(evidence['wraps'], 1)
        self.assertEqual(evidence['list_scrolls'], 2)
        self.assertEqual([row['focus'] for row in evidence['scopes'][0]['rows']],
                         ['itm_mission_menu_list_item#1', 'itm_mission_menu_list_item#2'])
        opened = flow.step(REAL_LIST_38_ON_NEXT_TAB)
        self.assertEqual((opened['action'], flow.phase), ('enter', 'summary_wait'))
        self.assertEqual(flow.tab_moves, 1)
        self.assertEqual(flow.evidence()['tabs_scanned'], 2)
        self.assertEqual(flow.evidence()['verified_focus'], 'itm_mission_menu_list_item#1')

    def test_live_two_row_list_bounce_ends_named_instead_of_timing_out(self):
        flow = native.GuardedOrderFlow(ORDER)
        flow.step(FIRST); flow.step(REAL_ORDERS_FOR_SAM_DESCRIPTION)
        flow.step(REAL_LIST_36); flow.step(REAL_LIST_37)
        self.assertEqual(flow.step(REAL_LIST_36)['action'], 'tab_next')
        # A tab key that leaves the same row focused tries the other key, then names the end: the old walk pressed
        # DOWN 109 times to its timeout here.
        first = flow.step(REAL_LIST_36_AGAIN)
        self.assertEqual((first['action'], first['key']), ('tab_next', 'LB'))
        with self.assertRaises(native.NativeStop) as caught:
            flow.step(REAL_LIST_36_AGAIN)
        self.assertEqual(caught.exception.kind, 'order_not_in_list')
        evidence = caught.exception.evidence
        self.assertEqual(evidence['list_scrolls'], 2)
        self.assertEqual(evidence['wraps'], 1)
        self.assertEqual(evidence['scopes'][0]['tab_keys'], ['RB', 'LB'])
        self.assertIn('36 retrieval: sticky guns', evidence['scopes'][0]['rows'][0]['text'])
        self.assertIn('37 sewing kit delivery: cosplayer', evidence['scopes'][0]['rows'][1]['text'])

    def test_exact_order_reads_the_real_number_field_and_dialog_popup(self):
        self.assertEqual(native.order_number('38|Emergency Provisions Delivery: South Knot City|20 min'), 38)
        self.assertTrue(native.exact_order('38|Emergency Provisions Delivery: South Knot City|20 min', ORDER))
        self.assertTrue(native.exact_order('Select|Cancel|Order No. 38|'
                                           'Emergency Provisions Delivery: South Knot City', ORDER))
        self.assertFalse(native.exact_order('39|Emergency Provisions Delivery: South Knot City', ORDER))
        self.assertFalse(native.exact_order('38|Another Delivery', ORDER))
        self.assertFalse(native.exact_order('57.7|155.0|Emergency Provisions Delivery: South Knot City', ORDER))
        self.assertFalse(native.exact_order('Emergency Provisions Delivery: South Knot City|0', ORDER))

    def test_readable_real_row_accepts_through_the_select_dialog(self):
        flow = native.GuardedOrderFlow(ORDER)
        flow.step(FIRST); flow.step(REAL_ORDERS_FOR_SAM_DESCRIPTION)
        opened = flow.step(REAL_LIST_38)
        self.assertEqual((opened['action'], flow.phase), ('enter', 'summary_wait'))
        self.assertTrue(flow.order_verified)
        self.assertEqual(flow.verified_focus, 'itm_mission_menu_list_item#1')
        selected = flow.step(REAL_SELECT_38_UNNAMED)
        self.assertEqual((selected['action'], flow.phase), ('enter', 'select_done'))
        accepted = flow.step(REAL_LIST_38)
        self.assertEqual((accepted['action'], flow.phase), ('accept', 'accept'))
        flow.force_accept_guard(REAL_LIST_38)

    def test_open_terminal_records_every_attempt_and_stops_bounded(self):
        live = SilentTerminalLive()
        tries = (((2587.29, 2011.64, 208.63, 90.0), ''),
                 ((2587.29, 2012.44, 208.63, 90.0), 'key W 250;wait 800'))
        with mock.patch.object(native, 'terminal_tries', lambda sender: tries), \
             mock.patch.object(native.time, 'sleep', lambda seconds: None):
            evidence = {}
            with self.assertRaises(native.NativeStop) as caught:
                native.open_terminal(live, 0, evidence)
        self.assertEqual(caught.exception.kind, 'terminal_not_open')
        attempts = caught.exception.evidence['attempts']
        self.assertEqual([a['stance'] for a in attempts], [list(spot) for spot, _ in tries])
        self.assertEqual([a['nudge'] for a in attempts], [nudge for _, nudge in tries])
        self.assertTrue(all(a['ui'] == live.LINE for a in attempts))
        self.assertIn('Lake Knot City', str(caught.exception))
        self.assertEqual(live.pads[-1], ['tap ESC', 'wait 1500'])
        self.assertEqual(len(live.ds_calls), len(tries))

    def test_open_terminal_names_the_stance_that_opened_it(self):
        live = OpeningTerminalLive()
        spot = (2587.29, 2011.64, 208.63, 90.0)
        with mock.patch.object(native, 'terminal_tries', lambda sender: ((spot, ''),)), \
             mock.patch.object(native.time, 'sleep', lambda seconds: None):
            evidence = {}
            menu = native.open_terminal(live, 0, evidence)
        self.assertEqual(menu, FIRST)
        self.assertEqual(evidence['terminal_try'], 0)
        self.assertEqual(evidence['terminal']['name'], 'Lake Knot City')
        self.assertEqual(evidence['terminal_attempts'],
                         [dict(attempt=0, stance=list(spot), nudge='', place='', ui=FIRST)])

    def test_ui_fields_reads_the_dialog_text(self):
        fields = native.ui_fields(REAL_SELECT_38)
        self.assertEqual((fields['menu'], fields['focus_id'], fields['dialog']),
                         ('Mission', 'itm_mission_menu_select1', 'pnl_mission_menu_select'))
        self.assertEqual(fields['text'], 'Select')
        self.assertIn('Order No. 38', fields['dialogtext'])
        self.assertIn('Emergency Provisions Delivery: South Knot City', fields['dialogtext'])


class ScriptedLive:
    """The UI/pad calls prepare_after_accept makes, one scripted UI line per pad script."""

    def __init__(self, lines):
        self.lines, self.at, self.pads = list(lines), 0, []

    def ui(self, slot):
        return self.lines[min(self.at, len(self.lines) - 1)]

    def pad_done(self, slot, lines, timeout=60):
        self.pads.append(list(lines))
        self.at += 1
        return 'PAD script finished'


class SequenceLive(ScriptedLive):
    """A ScriptedLive with the ds/wait_ui calls the full native driver makes."""

    def __init__(self, lines):
        super().__init__(lines)
        self.ds_calls = []

    def ds(self, slot, *args, timeout=600):
        self.ds_calls.append((slot, args))
        return ''

    def wait_ui(self, slot, predicate, timeout, step=.25):
        while self.at < len(self.lines):
            line = self.lines[self.at]
            if predicate(line):
                return line
            self.at += 1
        return None


class SilentTerminalLive:
    """A live whose terminal never opens: every read stays a line without TerminalOperation."""
    LINE = native_line(menu='-', focus='', text='', dialog='none', flags='Cutscene')

    def __init__(self):
        self.pads, self.ds_calls = [], []

    def ds(self, slot, *args, timeout=600):
        self.ds_calls.append((slot, args))
        return ''

    def pad_done(self, slot, lines, timeout=60):
        self.pads.append(list(lines))
        return 'PAD script finished'

    def ui(self, slot):
        return self.LINE

    def wait_ui(self, slot, predicate, timeout, step=.25):
        return self.LINE if predicate(self.LINE) else None


class OpeningTerminalLive(SilentTerminalLive):
    """A live whose first terminal open already shows the main menu."""

    def wait_ui(self, slot, predicate, timeout, step=.25):
        return FIRST if predicate(FIRST) else None


class Preparation(unittest.TestCase):
    def test_preparation_reaches_head_out_through_the_known_states(self):
        live = ScriptedLive([LIST_38, HEAVY, BAGGAGE, ACTION, BAGGAGE, HEAD_OUT, IN_WORLD])
        result = native.prepare_after_accept(live, 0, ORDER)
        self.assertTrue(result['ok'], result)
        self.assertIn('head_out', result['steps'])
        self.assertIn('accept', result['steps'])
        self.assertIn('heavy_ok', result['steps'])
        self.assertIn('load_all', result['steps'])

    def test_the_garage_vehicle_page_is_skipped_then_its_vehicle_taken_and_then_reported(self):
        # b7-cursor3: Lake Knot City's preparation showed the Vehicle page after the Fabricate confirm.
        vehicle = ('UI state: menu flags=TerminalOperation+Subspace+StaySubspace page=0:ui_device_menu_view phase=2 '
                   'layers=12/0 world=1 item=unknown menu=Vehicle focus=itm_vechicle_menu_list_item#3 '
                   'text="Reverse Trike: Long Range|Reverse Trike: Long Range|Reverse Trike: Long Range|Reverse Trike: '
                   'Long Range" dialog=none')
        live = ScriptedLive([vehicle, BAGGAGE, ACTION, BAGGAGE, HEAD_OUT, IN_WORLD])
        result = native.prepare_after_accept(live, 0, ORDER)
        self.assertTrue(result['ok'], result)
        self.assertEqual(result['steps'][0], 'vehicle_skip')
        self.assertEqual(live.pads[0], ['tap ESC 150', 'wait 3000'])
        live = ScriptedLive([vehicle, vehicle, BAGGAGE, ACTION, BAGGAGE, HEAD_OUT, IN_WORLD])
        result = native.prepare_after_accept(live, 0, ORDER)
        self.assertTrue(result['ok'], result)
        self.assertEqual(result['steps'][:2], ['vehicle_skip', 'vehicle_take:Reverse Trike: Long Range'])
        live = ScriptedLive([vehicle])
        result = native.prepare_after_accept(live, 0, ORDER)
        self.assertEqual((result['ok'], result['kind']), (False, 'preparation_vehicle_page'))
        self.assertEqual(len(live.pads), 2)

    def test_the_taken_vehicle_is_retrieved_once_through_its_command_list(self):
        # b7-vehicle4: after ENTER on the trike the page showed its command list on 'Retrieve Vehicle'.
        vehicle = ('UI state: menu flags=TerminalOperation+Subspace+StaySubspace page=0:ui_device_menu_view phase=2 '
                   'layers=12/0 world=1 item=unknown menu=Vehicle focus=itm_vechicle_menu_list_item#3 '
                   'text="Reverse Trike: Long Range|Reverse Trike: Long Range" dialog=none')
        command = ('UI state: menu flags=TerminalOperation+Subspace+StaySubspace page=0:ui_device_menu_view phase=2 '
                   'layers=13/0 world=1 item=unknown menu=Vehicle focus=itm_vehicle_menu_command_list_item#0 '
                   'text="Retrieve Vehicle" dialog=none')
        confirm = ('UI state: menu flags=TerminalOperation+Subspace+StaySubspace page=0:ui_device_menu_view phase=2 '
                   'layers=10/0 world=1 item=unknown menu=Vehicle focus=pnl_vehicle_menu_accept#0 text="Confirm" '
                   'dialog=none')
        live = ScriptedLive([vehicle, vehicle, command, confirm, BAGGAGE, ACTION, BAGGAGE, HEAD_OUT, IN_WORLD])
        result = native.prepare_after_accept(live, 0, ORDER)
        self.assertTrue(result['ok'], result)
        self.assertEqual(result['steps'][:4], ['vehicle_skip', 'vehicle_take:Reverse Trike: Long Range',
                                               'vehicle_retrieve', 'vehicle_accept'])
        # The Confirm panel before any retrieve, or a second time, is reported and never pressed.
        result = native.prepare_after_accept(ScriptedLive([confirm]), 0, ORDER)
        self.assertEqual(result['kind'], 'preparation_vehicle_accept')
        # Pressed once only: the same command list again is reported, never pressed twice.
        live = ScriptedLive([command, command])
        result = native.prepare_after_accept(live, 0, ORDER)
        self.assertEqual((result['ok'], result['kind']), (False, 'preparation_vehicle_command'))
        self.assertEqual(len(live.pads), 1)
        other = command.replace('Retrieve Vehicle', 'Customize')
        result = native.prepare_after_accept(ScriptedLive([other]), 0, ORDER)
        self.assertEqual(result['kind'], 'preparation_vehicle_command')

    def test_head_out_that_returns_to_baggage_is_driven_again_and_bounded(self):
        # b7-wait7: after Head out OK (with a retrieved vehicle) the game showed Baggage again.
        live = ScriptedLive([BAGGAGE, ACTION, BAGGAGE, HEAD_OUT, BAGGAGE, ACTION, BAGGAGE, HEAD_OUT, IN_WORLD])
        result = native.prepare_after_accept(live, 0, ORDER)
        self.assertTrue(result['ok'], result)
        self.assertEqual(result['steps'].count('head_out'), 2)
        self.assertIn('head_out_returned:Baggage', result['steps'])
        live = ScriptedLive([HEAD_OUT])
        result = native.prepare_after_accept(live, 0, ORDER)
        self.assertEqual((result['ok'], result['kind']), (False, 'head_out_returned'))
        self.assertEqual(result['steps'].count('head_out'), native.MAX_HEAD_OUTS)

    def test_the_post_head_out_terminal_cutscene_is_waited_out(self):
        # b7-headout8: after Head out the terminal showed TerminalOperation+Cutscene with no menu for over 28 s.
        cut = ('UI state: menu flags=TerminalOperation+Cutscene page=unknown world=1 item=unknown menu=unknown '
               'focus=unknown dialog=unknown')
        live = ScriptedLive([BAGGAGE, ACTION, BAGGAGE, HEAD_OUT] + [cut] * 20 + [BAGGAGE, ACTION, BAGGAGE, HEAD_OUT]
                            + [cut] * 3 + [IN_WORLD])
        result = native.prepare_after_accept(live, 0, ORDER)
        self.assertTrue(result['ok'], result)
        self.assertEqual(result['steps'].count('head_out'), 2)
        self.assertEqual(result['steps'][-1], 'terminal_closed')
        live = ScriptedLive([BAGGAGE, ACTION, BAGGAGE, HEAD_OUT, cut])
        result = native.prepare_after_accept(live, 0, ORDER)
        self.assertEqual((result['ok'], result['kind']), (False, 'head_out_transition'))

    def test_preparation_refuses_a_mission_row_for_another_order(self):
        live = ScriptedLive([native_line(menu='Mission', focus='lst_item_mission_list#0',
                                         text='[Order No. 39] Escape the Battlefield')])
        result = native.prepare_after_accept(live, 0, ORDER)
        self.assertFalse(result['ok'])
        self.assertEqual(result['kind'], 'accept_order_not_focused')
        self.assertEqual(live.pads, [])


class NativeDriver(unittest.TestCase):
    def test_accept_order_drives_the_guarded_sequence(self):
        live = SequenceLive([STARTING, FIRST, SECOND, LIST_38, SUMMARY_38, SELECTED_38, HEAVY, BAGGAGE, ACTION,
                             BAGGAGE, HEAD_OUT, IN_WORLD])
        evidence = native.accept_order(live, 0, ORDER,
                                       read_order=lambda slot: dict(state=1, state_name='Available'),
                                       aside=[1])
        padded = [' | '.join(script) for script in live.pads]
        self.assertTrue(any('key F 2000' in script for script in padded))
        self.assertTrue(any('tap ENTER' in script for script in padded))
        self.assertTrue(any('point 0.28 0.578' in script for script in padded))
        self.assertIn('terminal_try', evidence)
        self.assertEqual(evidence['order_before']['state'], 1)
        self.assertEqual(evidence['flow']['rows'][0]['focus'], 'lst_item_mission_list#0')
        self.assertEqual(evidence['prep']['steps'][-1], 'head_out')
        self.assertTrue(any(args[:3] == ('cmd', 'puppet.ride', 'place') for slot, args in live.ds_calls))
        self.assertIn((1, ('cmd', 'puppet.ride', 'place', '2592.29', '2014.64', '208.63', '90.0')), live.ds_calls)

    def test_accept_order_presses_the_shoulder_button_to_page_a_wrapped_list(self):
        live = SequenceLive([STARTING, FIRST, REAL_ORDERS_FOR_SAM_DESCRIPTION, REAL_LIST_36, REAL_LIST_37,
                             REAL_LIST_36, REAL_LIST_38_ON_NEXT_TAB, SUMMARY_38, REAL_SELECTED_38_ON_NEXT_TAB,
                             HEAVY, BAGGAGE, ACTION, BAGGAGE, HEAD_OUT, IN_WORLD])
        evidence = native.accept_order(live, 0, ORDER,
                                       read_order=lambda slot: dict(state=1, state_name='Available'))
        padded = [' | '.join(script) for script in live.pads]
        self.assertTrue(any('press RB 150' in script for script in padded), padded)
        self.assertFalse(any('tap RB' in script for script in padded), padded)
        self.assertEqual(evidence['flow']['wraps'], 1)
        self.assertEqual(evidence['flow']['tabs_scanned'], 2)
        self.assertEqual(evidence['prep']['steps'][-1], 'head_out')

    def test_accept_order_verifies_a_real_unlabelled_row_from_its_select_dialog(self):
        live = SequenceLive([STARTING, FIRST, REAL_ORDERS_FOR_SAM_DESCRIPTION, REAL_MISSION_ROW_1, REAL_SELECT_38,
                             REAL_MISSION_ROW_1, HEAVY, BAGGAGE, ACTION, BAGGAGE, HEAD_OUT, IN_WORLD])
        evidence = native.accept_order(live, 0, ORDER,
                                       read_order=lambda slot: dict(state=1, state_name='Available'),
                                       aside=[1])
        self.assertTrue(evidence['flow']['order_verified'])
        self.assertEqual(evidence['flow']['verified_focus'], 'itm_mission_menu_list_item#1')
        self.assertEqual(evidence['flow']['opened_rows'], [])
        self.assertEqual(evidence['prep']['steps'][-1], 'head_out')
        self.assertEqual(evidence['order_before']['state'], 1)
        padded = [' | '.join(script) for script in live.pads]
        self.assertFalse(any('tap ESC' in script for script in padded))
        self.assertTrue(any('tap ENTER' in script for script in padded))
        self.assertTrue(any('point 0.28 0.578' in script for script in padded))


def wrong_dialog_problems():
    """The protection the identity mutant must break: a dialog naming another order is cancelled, not selected."""
    flow = native.GuardedOrderFlow(ORDER)
    flow.step(FIRST); flow.step(REAL_ORDERS_FOR_SAM_DESCRIPTION); flow.step(REAL_MISSION_ROW_1)
    verdict = flow.step(REAL_SELECT_39)
    return [] if (verdict['action'], flow.phase) == ('escape', 'row_cancel') else \
        [f'another order dialog became {verdict["action"]}/{flow.phase}']


def bounce_problems():
    """The protection the bounce mutant must break: the two-row list's wrap must page, never step DOWN forever."""
    flow = native.GuardedOrderFlow(ORDER)
    flow.step(FIRST); flow.step(REAL_ORDERS_FOR_SAM_DESCRIPTION)
    actions = [flow.step(REAL_LIST_36)['action'], flow.step(REAL_LIST_37)['action']]
    try:
        for line in (REAL_LIST_36, REAL_LIST_36_AGAIN, REAL_LIST_36_AGAIN):
            actions.append(flow.step(line)['action'])
    except native.NativeStop:
        pass
    return [] if 'tab_next' in actions else [f'a wrapping list never paged: {actions}']


def page_problems():
    """The protection the missed-page mutant must break: the exact order on the next tab must be reached."""
    flow = native.GuardedOrderFlow(ORDER)
    try:
        flow.step(FIRST); flow.step(REAL_ORDERS_FOR_SAM_DESCRIPTION)
        flow.step(REAL_LIST_36); flow.step(REAL_LIST_37)
        wrapped = flow.step(REAL_LIST_36)
        if wrapped['action'] != 'tab_next':
            return [f'the list wrap did not page: {wrapped["action"]}']
        verdict = flow.step(REAL_LIST_38_ON_NEXT_TAB)
    except native.NativeStop as reason:
        return [f'the next tab was never scanned: {reason.kind}']
    return [] if (verdict['action'], flow.phase) == ('enter', 'summary_wait') else \
        [f'the exact order on the next tab became {verdict["action"]}/{flow.phase}']


def sender_problems():
    """The protection the wrong-terminal mutant must break: order 38 walks to Lake Knot City's own delivery base."""
    sender = native.sender_for({'sender': native.DEFAULT_SENDER})
    want = native.LAKE_KNOT_CITY
    if all(sender.get(key) == want.get(key) for key in ('key', 'name', 'goal', 'stance', 'front_deg')):
        return []
    return [f'order 38 resolves to {sender.get("name")}']


def search_problems(sender):
    """The protection the far/unfaced stance mutants must break: every walk-in spot is close to and faces the point."""
    problems = []
    tries = native.terminal_tries(sender)
    if len(tries) > native.MAX_TERMINAL_TRIES:
        problems.append(f'{len(tries)} tries exceed {native.MAX_TERMINAL_TRIES}')
    for spot, _ in tries:
        distance = math.hypot(spot[0] - sender['goal'][0], spot[1] - sender['goal'][1])
        if not 1.0 <= distance <= native.MAX_STANCE_M:
            problems.append(f'{spot} is {distance:.1f} m from the delivery point')
        want = math.degrees(math.atan2(sender['goal'][1] - spot[1], sender['goal'][0] - spot[0])) % 360
        if abs((spot[3] - want + 180) % 360 - 180) > 0.2:
            problems.append(f'{spot} does not face the delivery point')
    return problems


class NativeMutants(unittest.TestCase):
    def test_the_dialog_identity_mutant_is_caught(self):
        self.assertEqual(wrong_dialog_problems(), [])
        with mock.patch.object(native, 'exact_order', lambda text, order: True):
            self.assertNotEqual(wrong_dialog_problems(), [], 'a mutant that ignores the dialog identity survived')

    def test_the_bounce_mutant_is_caught(self):
        self.assertEqual(bounce_problems(), [])
        with mock.patch.object(native, 'scan_progress', lambda rows, ident: 'new'):
            self.assertNotEqual(bounce_problems(), [], 'a mutant that never sees the list wrap survived')

    def test_the_missed_page_mutant_is_caught(self):
        self.assertEqual(page_problems(), [])
        with mock.patch.object(native, 'TAB_KEYS', ()):
            self.assertNotEqual(page_problems(), [], 'a mutant that never pages the list survived')

    def test_the_wrong_terminal_mutant_is_caught(self):
        self.assertEqual(sender_problems(), [])
        with mock.patch.dict(native.SENDERS, {'lake-knot': native.LAKE_KNOT_DC}):
            self.assertNotEqual(sender_problems(), [], 'a mutant that walks to the DC terminal survived')

    def test_the_far_stance_mutant_is_caught(self):
        self.assertEqual(search_problems(native.LAKE_KNOT_CITY), [])
        far = native.stance_at(native.LAKE_KNOT_CITY['goal'], 50.0, 270.0)
        with mock.patch.object(native, 'terminal_tries', lambda sender: ((far, ''),)):
            self.assertNotEqual(search_problems(native.LAKE_KNOT_CITY), [], 'a stance 50 m away survived')

    def test_the_unfaced_stance_mutant_is_caught(self):
        self.assertEqual(search_problems(native.LAKE_KNOT_CITY), [])
        away = (2587.29, 2011.64, 208.63, 270.0)   # the point is at +Y, i.e. 90 deg
        with mock.patch.object(native, 'terminal_tries', lambda sender: ((away, ''),)):
            self.assertNotEqual(search_problems(native.LAKE_KNOT_CITY), [], 'a stance facing away survived')


class FakeMemory:
    def __init__(self):
        self.data = {}

    def put(self, address, raw):
        for i, byte in enumerate(raw):
            self.data[address + i] = byte

    def put_u8(self, address, value):
        self.put(address, struct.pack('<B', value))

    def put_u32(self, address, value):
        self.put(address, struct.pack('<I', value))

    def put_i32(self, address, value):
        self.put(address, struct.pack('<i', value))

    def put_u64(self, address, value):
        self.put(address, struct.pack('<Q', value))

    def put_f32(self, address, value):
        self.put(address, struct.pack('<f', value))

    def put_f64(self, address, value):
        self.put(address, struct.pack('<d', value))

    def put_u16(self, address, value):
        self.put(address, struct.pack('<H', value))

    def read(self, address, size):
        try:
            return bytes(self.data[address + i] for i in range(size))
        except KeyError:
            raise OSError(f'unreadable {address:#x}+{size}')


def world(timers=(), orders=(), units=(), cargo=(), no_system=False, no_manager=False):
    """A fake process memory with the mission system, a timer manager, the static order table and the unit/cargo tables."""
    m = FakeMemory()
    if no_system:
        return m
    system, manager, list_at, array, records = 0x1000, 0x2000, 0x3000, 0x4000, 0x5000
    m.put_u64(BASE + reader.MISSION_SYSTEM, system)
    m.put_u64(system + reader.TIMERS, 0 if no_manager else manager)
    if not no_manager:
        m.put_i32(manager + reader.TIMERS_COUNT, len(timers))
        m.put_u64(manager + reader.TIMERS_LIST, list_at)
        for i, t in enumerate(timers):
            address = 0x7000 + 0x100 * i
            m.put_u64(list_at + 8 * i, address)
            m.put_u64(address, BASE + t.get('vtable', 0x3eb8520))
            m.put_i32(address + reader.T_ID, t.get('id', i + 1))
            m.put_i32(address + reader.T_STATE, t.get('state', 0))
            m.put_u64(address + reader.T_MISSION, t.get('mission', 0x10e))
            m.put_f32(address + reader.T_LIMIT, t.get('limit', 1200.0))
            m.put_f64(address + reader.T_ELAPSED, t.get('elapsed', 1.0))
            ask_ptr = 0x1b000 + 0x10 * i if t.get('ask') else 0
            m.put_u64(address + reader.T_ASK, ask_ptr)
            if ask_ptr:
                m.put_u8(ask_ptr, t['ask'])
            resource = 0x19000 + 0x10 * i
            m.put_u64(address + reader.T_RES, resource)
            m.put_u8(resource + reader.RES_DISPLAY, t.get('display', 1))
    m.put_u64(system + reader.ORDERS_TABLE, array)
    m.put_i32(array, len(orders))
    m.put_u64(array + 8, records)
    m.put(records, bytes(len(orders) * reader.ORDER_RECORD))
    for i, o in enumerate(orders):
        at = records + i * reader.ORDER_RECORD
        resource = 0xa000 + 0x10 * i
        m.put_u64(at + reader.ORDER_RESOURCE, resource)
        m.put_u8(at + reader.ORDER_RESULT, o.get('result', 1))
        m.put(at + reader.ORDER_STATE, struct.pack('<H', o.get('state', 1)))
        m.put_u32(at + reader.ORDER_FLAGS, o.get('flags', 0))
        m.put_u64(at + reader.ORDER_ID, o.get('id', 0))
        m.put_u32(resource + reader.RESOURCE_DISPLAY, o.get('display', 0))
        m.put_u8(resource + reader.RESOURCE_CATEGORY, o.get('category', 0))
    unit_table, unit_rows = 0xb000, 0xc000
    m.put_u64(system + reader.UNITS, unit_table)
    m.put_u64(unit_table + reader.UNIT_ROWS, unit_rows)
    m.put_u32(unit_table + reader.UNIT_CAPACITY, len(units))
    for i, u in enumerate(units):
        at = unit_rows + i * reader.UNIT_ROW
        m.put(at, bytes(reader.UNIT_ROW))
        m.put_u32(at + reader.UNIT_HASH, i + 1)
        m.put_u64(at + reader.UNIT_KEY, u.get('mission', 0x10e) | ((u.get('unit', i) & 0x3f) << 48))
        m.put_u16(at + reader.UNIT_STATE, u.get('state', 1))
    cargo_manager, cargo_array = 0xd000, 0xe000
    m.put_u64(BASE + reader.CARGO_MANAGER, cargo_manager)
    m.put_i32(cargo_manager + reader.CARGO_COUNT, len(cargo))
    m.put_u64(cargo_manager + reader.CARGO_ARRAY, cargo_array)
    for i, c in enumerate(cargo):
        record = 0x10000 + i * 0x300
        m.put(record, bytes(reader.CARGO_RECORD))
        m.put_u64(cargo_array + 8 * i, record)
        m.put_u64(record + reader.CARGO_MISSION, c.get('mission', 0x10e))
        m.put_u8(record + reader.CARGO_UNIT, c.get('unit', i))
        m.put_i32(record + reader.CARGO_POINT, c.get('point', 0))
        m.put_u8(record + reader.CARGO_KIND, c.get('kind', 5))
        m.put_u8(record + reader.CARGO_LIVE, 1 if c.get('live', True) else 0)
        m.put_u32(record + reader.CARGO_FLAGS, c.get('flags', 0))
        m.put(record + reader.CARGO_POS, struct.pack('<3d', *c.get('at', (1.0, 2.0, 3.0))))
    return m


class Reader(unittest.TestCase):
    def test_timers_and_unsupported_objects(self):
        m = world(timers=[
            dict(id=3, mission=0x10e, state=0, limit=1200.0, elapsed=4.5, ask=0x40, display=1),
            dict(id=4, mission=0x10e, state=1, limit=1200.0, elapsed=2.0, vtable=0x3eb85b0),
            dict(id=5, mission=7, state=0, vtable=0x3eb8490),
        ], orders=[dict(id=0x10e, state=4, result=2, display=38, category=0),
                   dict(id=0x14, state=1, result=1, display=2, category=0)])
        timers = reader.read_timers(m.read, BASE)
        self.assertTrue(timers['ok'])
        self.assertEqual((timers['count'], timers['unsupported']), (3, 1))
        first = timers['timers'][0]
        self.assertEqual((first['id'], first['mission'], first['state'], first['state_name'], first['ask'],
                          first['display'], first['kind'], first['wire_key']),
                         (3, 0x10e, 0, 'Running', 0x40, 1, 'normal', (0x10e << 20) | 3))
        self.assertEqual(timers['timers'][1]['kind'], 'control-mode-1')
        self.assertFalse(timers['timers'][2]['supported'])
        orders = reader.read_orders(m.read, BASE, [0x10e])
        self.assertTrue(orders['ok'])
        self.assertEqual(orders['total'], 2)
        self.assertEqual(list(orders['entries']), ['10E'])
        row = orders['entries']['10E']
        self.assertEqual((row['state'], row['state_name'], row['result'], row['display'], row['category']),
                         (4, 'Progress', 2, 38, 0))
        self.assertEqual(set(reader.read_orders(m.read, BASE, all_orders=True)['entries']), {'10E', '14'})

    def test_units_and_cargo_are_the_orders_case_roster(self):
        m = world(units=[dict(mission=0x10e, unit=0, state=1), dict(mission=0x10e, unit=1, state=2),
                         dict(mission=0x14, unit=0, state=1)],
                  cargo=[dict(mission=0x10e, unit=0, point=1, kind=5, live=True, flags=0x110000,
                              at=(1.5, 2.5, 3.5)),
                         dict(mission=0x14, unit=0, point=0, kind=5)])
        units = reader.read_units(m.read, BASE, 0x10e)
        self.assertTrue(units['ok'], units)
        self.assertEqual((units['capacity'], units['rows']), (3, 2))
        self.assertEqual([(u['unit'], u['state'], u['state_name']) for u in units['entries']],
                         [(0, 1, 'NotDelivered'), (1, 2, 'Delivered')])
        every = reader.read_units(m.read, BASE)
        self.assertEqual(sorted(u['mission'] for u in every['entries']), sorted([0x10e, 0x10e, 0x14]))
        cargo = reader.read_cargo(m.read, BASE, 0x10e)
        self.assertTrue(cargo['ok'], cargo)
        self.assertEqual((cargo['count'], cargo['read'], len(cargo['entries'])), (2, 2, 1))
        record = cargo['entries'][0]
        self.assertEqual((record['mission'], record['unit'], record['point'], record['kind'], record['live']),
                         (0x10e, 0, 1, 5, True))
        self.assertEqual(record['at'], [1.5, 2.5, 3.5])
        self.assertEqual(len(reader.read_cargo(m.read, BASE)['entries']), 2)

    def test_units_and_cargo_unreadable_is_not_a_success(self):
        self.assertFalse(reader.read_units(world(no_system=True).read, BASE, 0x10e)['ok'])
        self.assertFalse(reader.read_cargo(world(no_system=True).read, BASE, 0x10e)['ok'])
        incomplete = world()
        incomplete.put_u64(BASE + reader.CARGO_MANAGER, 0)
        self.assertIn('no cargo manager', reader.read_cargo(incomplete.read, BASE, 0x10e)['why'])
        no_table = FakeMemory()
        no_table.put_u64(BASE + reader.MISSION_SYSTEM, 0x1000)
        self.assertIn('unit table unreadable', reader.read_units(no_table.read, BASE, 0x10e)['why'])

    def test_unreadable_state_is_not_a_success(self):
        no_system = reader.read_timers(world(no_system=True).read, BASE)
        self.assertFalse(no_system['ok'])
        self.assertIn('mission system', no_system['why'])
        no_manager = reader.read_timers(world(no_manager=True).read, BASE)
        self.assertFalse(no_manager['ok'])
        self.assertIn('timer manager', no_manager['why'])
        self.assertFalse(reader.read_orders(world(no_system=True).read, BASE)['ok'])

    def test_timer_wire_key(self):
        self.assertEqual(reader.timer_wire_key(0x10e, 3), (0x10e << 20) | 3)
        self.assertEqual(reader.timer_wire_key(0, 0), 0)
        self.assertEqual(reader.timer_wire_key(0x10e, 0x100000), 0)
        self.assertEqual(reader.timer_wire_key(1 << 32, 1), 0)

    @unittest.skipUnless(MOD_TIMERS.exists() and MOD_LAYOUT.exists(), 'the mod checkout is not here')
    def test_reader_constants_match_the_mod(self):
        timers = MOD_TIMERS.read_text()
        layout = MOD_LAYOUT.read_text()
        self.assertIn('constexpr uint64_t Vtable=0x3eb8520,VtableMode1=0x3eb85b0', timers)
        self.assertIn('Timers=0x50,TimersCount=0,TimersList=8', timers)
        self.assertIn('TRes=0x10,TId=0x1c,TState=0x20,TMission=0x28,TLimit=0x30,TElapsed=0x38', timers)
        self.assertIn('TAsk=0x58,ResDisplay=0x24', timers)
        self.assertIn(f'Slot={reader.MISSION_SYSTEM:#x}', layout)

    @unittest.skipUnless(MOD_ORDERS.exists() and MOD_LAYOUT.exists() and MOD_OFFSETS.exists(),
                         'the mod checkout is not here')
    def test_unit_and_cargo_constants_match_the_mod(self):
        orders = MOD_ORDERS.read_text()
        self.assertIn('system+0x18', orders)
        self.assertIn('table+0x14', orders)
        self.assertIn('size_t(capacity)*0x38', orders)
        self.assertIn('0xffc0ffffffffffff', orders)
        self.assertIn('r+0x18', orders)
        self.assertIn(f'Slot={reader.CARGO_MANAGER:#x}', MOD_LAYOUT.read_text())
        offsets = MOD_OFFSETS.read_text()
        self.assertIn('manager+0x46d330', offsets)
        self.assertIn('+0x46d338', offsets)


class Registration(unittest.TestCase):
    def test_dskit_registers_it(self):
        text = (KIT / 'dskit').read_text()
        self.assertIn('[ordertimers]="ordertimers_smoke.py 9or"', text)
        self.assertIn(' ordertimers ', text)
        self.assertIn('ordertimers', feature_smoke.FEATURES)
        self.assertIn('ordertimers', feature_smoke.GROUP_BATCH)
        areas = (KIT / 'smoke-areas.txt').read_text()
        self.assertIn('smoke ordertimers    covers: orders story', areas)
        self.assertIn('mod/ordertimers.*', areas)
        backlog = json.loads((KIT / 'backlog.json').read_text())
        self.assertEqual(backlog['features']['story-timers']['smokes'], ['ordertimers'])
        docs = ''.join(p.read_text() for p in [KIT.parent / 'README.md', *sorted((KIT.parent / 'docs').glob('*.md'))])
        self.assertIn('`ordertimers`', docs)
        self.assertIn('ordertimers_read.py', docs)



class OrderChanges(unittest.TestCase):
    def test_only_changed_orders_are_listed(self):
        before = dict(entries={'10E': dict(id=270, state=1, result=1, flags=72, display=38),
                               '20': dict(id=32, state=4, result=1, flags=0, display=9)})
        after = dict(entries={'10E': dict(id=270, state=1, result=1, flags=76, display=38),
                              '20': dict(id=32, state=4, result=1, flags=0, display=9)})
        rows = smoke.order_changes(before, after)
        self.assertEqual(rows, [dict(id_hex='10E', display=38, before=dict(state=1, result=1, flags=72),
                                     after=dict(state=1, result=1, flags=76))])


if __name__ == '__main__':
    unittest.main()
