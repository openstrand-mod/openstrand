"""Offline coverage for the B7 order-timer acceptance smoke and its read-only reader: the plan and switches, the
TIMERS line parsers, the premise/refusal decisions, the paired-timer verdicts, the server admission, the reader's
timer/order decode on fake process memory, and registration in dskit."""
import json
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

SMOKE = KIT / 'ordertimers_smoke.py'
MOD_CONFIG = Path(__file__).resolve().parents[3] / 'mod' / 'config.cpp'
MOD_TIMERS = Path(__file__).resolve().parents[3] / 'mod' / 'ordertimers.h'
MOD_LAYOUT = Path(__file__).resolve().parents[3] / 'mod' / 'gamelayout.h'
MOD_ORDERS = Path(__file__).resolve().parents[3] / 'mod' / 'orders.cpp'
MOD_OFFSETS = Path(__file__).resolve().parents[3] / 'mod' / 'game_offsets.md'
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
                    dict(ORDERTIMERS_START_WAIT_S='1')):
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

    def test_commands_never_write_a_timer_or_other_game_state(self):
        plan = json.loads(run('example', '--dry').stdout)
        commands = ' '.join(plan['commands'])
        self.assertIn("'puppet.cargo', 'order'", commands)
        for unsafe in ('unitlose', 'puppet.cargo unit', 'puppet.cargo finish', 'puppet.cargo deliver',
                       'memwrite', 'setElapsed', 'WriteProcessMemory', 'SetCurTime'):
            self.assertNotIn(unsafe, commands)
        source = SMOKE.read_text()
        self.assertNotIn('WriteProcessMemory', source)
        self.assertNotIn('setElapsed', source)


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
        with mock.patch.dict(os.environ, {'ORDERTIMERS_ORDER': 'order-38', 'ORDERTIMERS_SAVE': 'x'}, clear=False):
            self.assertEqual(smoke.settings()['order']['display'], 38)
        with mock.patch.dict(os.environ, {'ORDERTIMERS_ORDER': 'order-99'}, clear=False):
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


if __name__ == '__main__':
    unittest.main()
