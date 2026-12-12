"""Offline coverage for the E1 accessory-colour smoke (`looks_smoke.py`): plan/switches, zero-mutation guard,
log parsers, read-only premise/blocker decisions, receiver-value comparison (including local-colour overwrite
detection and dither exclusion), mocked two-copy end-to-end runs, and kit registration."""
import io
import json
import os
import subprocess
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path
from unittest import mock

import smoketestenv  # noqa: F401  (temporary DSKIT_CONFIG before any kit import)

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import feature_smoke  # noqa: E402
import looks_smoke as smoke  # noqa: E402

SMOKE = KIT / 'looks_smoke.py'
MOD_CONFIG = Path(__file__).resolve().parents[3] / 'mod' / 'config.cpp'


def run_cli(*args, **extra):
    env = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_', 'LOOKS_')) and k not in ('W', 'T', 'EV')}
    env.update(extra)
    return subprocess.run([sys.executable, '-B', str(SMOKE), *args], env=env, capture_output=True, text=True, timeout=20)


def head_row(role='cap', tag='cap00', visible=True, helper='HLP_Head', child='0x2000', shader_vars=None, variations=None):
    roles = [role] if role else []
    return dict(
        child=child, helper=helper, flags='0x2' if visible else '0x0', visible=visible,
        components=1,
        component_rows=[dict(name=tag, tag=tag, role=role, hash='0x6322d3ac', cache='0xffffffff', computed=True)],
        tags=['0x6322d3ac'], roles=roles,
        art='0x4000', holder='0x4200',
        shader_vars=shader_vars if shader_vars is not None else [],
        variations=variations if variations is not None else [],
    )


def sv(hash_, floats, part=0x1ff):
    return dict(key=hex(int(hash_, 16) | (part << 50)), hash=hash_, part=part, count=len(floats), floats=list(floats))


def snap(cap=0, lens0=0xff, frame0=0xff, lens1=0xff, frame1=0xff, suit=0, porter_heads=None, body_heads=None):
    return dict(
        porter=dict(porter='0x1000', inventory='0x1100', exos=0xff, variant=0,
                    lens0=lens0, lens1=lens1, frame0=frame0, frame1=frame1, cap=cap, suit=suit),
        porter_heads=porter_heads if porter_heads is not None else [],
        body=dict(body='0x9000', colour_entries=[]) if body_heads is not None else None,
        body_heads=body_heads if body_heads is not None else [],
    )


class Plan(unittest.TestCase):
    def test_plan_needs_no_session_and_writes_nothing(self):
        with tempfile.TemporaryDirectory() as folder:
            out = run_cli('example', '--dry')
            self.assertEqual(out.returncode, 0, out.stderr)
            plan = json.loads(out.stdout)
            self.assertEqual(plan['feature'], 'looks')
            self.assertEqual(plan['baseline'], 'ep3-28h')
            self.assertEqual(plan['copies'], 2)
            self.assertFalse(plan['writes_game'])
            self.assertFalse(plan['live_verified'])
            for key in ('others_gear', 'others_looks', 'provider', 'relay_mode'):
                self.assertIn(key, plan['config_keys'])
            for name in ('looks_gate_on', 'receiver_head_copies_found', 'receiver_values_present',
                         'receiver_values_changed', 'no_local_colour_overwrite', 'receiver_matches_sender',
                         'receiver_values_held', 'alive'):
                self.assertIn(repr(name), plan['assertions'])
            self.assertTrue(any("'puppet.cargo', 'gear', '9'" in c for c in plan['commands']))
            self.assertTrue(any('skipped' in step for step in plan['steps']))
            self.assertEqual(list(Path(folder).iterdir()), [])

    def test_switches_and_refusals(self):
        out = run_cli('example', '--dry',
                      LOOKS_SAVE='looks-e1 --per-slot',
                      LOOKS_ACCESSORY='both',
                      LOOKS_EXPECT_CAP='3,7',
                      LOOKS_EXPECT_GLASSES_A='1:2,4:5',
                      LOOKS_HOLD_S='20', LOOKS_WAIT_S='60', LOOKS_STEP_S='2')
        self.assertEqual(out.returncode, 0, out.stderr)
        plan = json.loads(out.stdout)
        self.assertEqual(plan['baseline'], 'looks-e1 --per-slot')
        self.assertEqual(plan['baseline_s0'], 'looks-e1')
        self.assertEqual(plan['baseline_s1'], 'looks-e1-s1')
        s = plan['settings']
        self.assertEqual(s['accessory'], 'both')
        self.assertEqual(s['expect_cap'], [3, 7])
        self.assertEqual(s['expect_glasses_a'], [[1, 2], [4, 5]])
        self.assertEqual((s['hold_s'], s['wait_s'], s['step_s']), (20.0, 60.0, 2.0))

        explicit = run_cli('example', '--dry',
                           LOOKS_SAVE_S0='cap-a --only manualsave0',
                           LOOKS_SAVE_S1='cap-b --only manualsave1')
        self.assertEqual(explicit.returncode, 0, explicit.stderr)
        p2 = json.loads(explicit.stdout)
        self.assertEqual(p2['baseline_s0'], 'cap-a --only manualsave0')
        self.assertEqual(p2['baseline_s1'], 'cap-b --only manualsave1')
        self.assertTrue(p2['settings']['per_slot_explicit'])

        for bad in (
            dict(LOOKS_SAVE='../secret'),
            dict(LOOKS_SAVE='a --only'),
            dict(LOOKS_SAVE_S0='a --per-slot'),
            dict(LOOKS_ACCESSORY='suit'),
            dict(LOOKS_EXPECT_CAP='3,3'),
            dict(LOOKS_EXPECT_CAP='0,3'),
            dict(LOOKS_EXPECT_CAP='23,3'),
            dict(LOOKS_EXPECT_CAP='3,24'),
            dict(LOOKS_EXPECT_GLASSES_A='1:2,1:2'),
            dict(LOOKS_EXPECT_GLASSES_A='23:2,4:5'),
            dict(LOOKS_EXPECT_GLASSES_B='1:255,4:5'),
            dict(LOOKS_WAIT_S='5'),
            dict(LOOKS_HOLD_S='1'),
            dict(LOOKS_STEP_S='0'),
        ):
            with self.subTest(bad=bad):
                self.assertNotEqual(run_cli('example', '--dry', **bad).returncode, 0)

    def test_zero_mutation_contract(self):
        source = SMOKE.read_text()
        # The only lab memory write is the opt-in sender prep, called from prep_accessories; the default plan writes nothing.
        self.assertNotIn('WriteProcessMemory', source)
        self.assertIn("runtime.reader(slot, 'looks_read.py', 'set', *args)", source)
        self.assertIn('def prep_accessories', source)
        plan = json.loads(run_cli('example', '--dry').stdout)
        self.assertFalse(plan['writes_game'])
        commands = ' '.join(plan['commands'])
        self.assertIn("'puppet.cargo', 'gear', '9'", commands)
        for forbidden in ('memwrite', 'WriteProcessMemory', "'set'"):
            self.assertNotIn(forbidden, commands)

    def test_prep_plan_is_opt_in_sender_set(self):
        plan = json.loads(run_cli('example', '--dry', LOOKS_PREP='1').stdout)
        self.assertTrue(plan['writes_game'])
        self.assertTrue(any('LOOKS_PREP=1' in step and 'looks_read.py set' in step for step in plan['steps']))
        self.assertTrue(any('prep (LOOKS_PREP=1 only' in finding for finding in plan['findings']))
        # Values are settable and reuse the expectation parser.
        s = json.loads(run_cli('example', '--dry', LOOKS_PREP='1',
                               LOOKS_PREP_CAP='2,12', LOOKS_PREP_GLASSES_A='0:3,5:6').stdout)['settings']
        self.assertEqual(s['prep_cap'], [2, 12])
        self.assertEqual(s['prep_glasses_a'], [[0, 3], [5, 6]])
        for bad in (
            dict(LOOKS_PREP='maybe'),
            dict(LOOKS_PREP_CAP='3,7'),                      # without LOOKS_PREP
            dict(LOOKS_PREP='1', LOOKS_PREP_CAP='3,3'),
            dict(LOOKS_PREP='1', LOOKS_PREP_CAP='0,7'),
            dict(LOOKS_PREP='1', LOOKS_PREP_GLASSES_A='1:2,1:2'),
            dict(LOOKS_PREP='1', LOOKS_PREP_GLASSES_B='1:255,4:5'),
        ):
            with self.subTest(bad=bad):
                self.assertNotEqual(run_cli('example', '--dry', **bad).returncode, 0)

    @unittest.skipUnless(MOD_CONFIG.exists(), 'the mod checkout is not here')
    def test_config_keys_are_in_mods_guard(self):
        plan = json.loads(run_cli('example', '--dry').stdout)
        guard = feature_smoke.config_keys(MOD_CONFIG.read_text())
        self.assertFalse(set(plan['config_keys']) - guard, set(plan['config_keys']) - guard)


class Parsers(unittest.TestCase):
    def test_log_parsers(self):
        text = '\n'.join([
            'LOOKS native calls checked',
            'LOOKS sending suit 2 cap 3 exos 255 (porter suit)',
            'GEARBODY player 202 body 0',
            'GEARBODY player 202 body 4398046511104',
            'LOOKS player 202 suit colour 5 set',
            'LOOKS player 202 cap colour 7 set',
            'LOOKS player 202 glasses A lens 1 frame 2 set',
            'LOOKS player 202 glasses B lens 4 frame 6 set',
        ])
        self.assertEqual(smoke.readiness(text)['kind'], 'on')
        self.assertFalse(smoke.outfit_unread(text))
        self.assertEqual(smoke.sending_lines(text)[0]['cap'], 3)
        self.assertTrue(smoke.sending_lines(text)[0]['porter_suit'])
        self.assertEqual(smoke.gearbody_address(text, 202), 4398046511104)
        self.assertEqual(smoke.suit_set_events(text, 202), [5])
        self.assertEqual(smoke.cap_set_events(text, 202), [7])
        self.assertEqual(smoke.glasses_set_events(text, 202, 'A'), [(1, 2)])
        self.assertEqual(smoke.glasses_set_events(text, 202, 'B'), [(4, 6)])

        unavail = "LOOKS unavailable: looks functions differ\nLOOKS this porter's outfit cannot be read (x)\n"
        self.assertEqual(smoke.readiness(unavail)['kind'], 'unavailable')
        self.assertTrue(smoke.outfit_unread(unavail))

    def test_value_validators(self):
        self.assertTrue(smoke.valid_cap_value(1)[0])
        self.assertTrue(smoke.valid_cap_value(14)[0])
        self.assertEqual(smoke.valid_cap_value(0)[1], 'no_cap_colour')
        self.assertEqual(smoke.valid_cap_value(0xff)[1], 'no_cap_colour')
        self.assertEqual(smoke.valid_cap_value(0x17)[1], 'special_mesh_value')
        self.assertEqual(smoke.valid_cap_value(0x18)[1], 'special_mesh_value')
        self.assertEqual(smoke.valid_cap_value(15)[1], 'out_of_range_cap_colour')

        self.assertTrue(smoke.valid_glasses_value(0, 4, 'glasses_a')[0])
        self.assertEqual(smoke.valid_glasses_value(0xff, 4, 'glasses_a')[1], 'no_glasses_colour')
        self.assertEqual(smoke.valid_glasses_value(1, 0x17, 'glasses_a')[1], 'special_mesh_value')
        self.assertEqual(smoke.valid_glasses_value(0x18, 2, 'glasses_b')[1], 'special_mesh_value')


class Decisions(unittest.TestCase):
    def _s(self, **over):
        base = dict(accessory='any', expect_cap=None, expect_glasses_a=None, expect_glasses_b=None)
        base.update(over)
        return base

    def test_distinct_equipped_cap_colours_pass_premise(self):
        s0 = snap(cap=3, porter_heads=[head_row('cap', 'cap00', shader_vars=[sv('0x11111111', [3.0])])])
        s1 = snap(cap=7, porter_heads=[head_row('cap', 'cap00', shader_vars=[sv('0x11111111', [7.0])])])
        d = smoke.premise_decision(s0, s1, self._s())
        self.assertEqual(d['action'], 'compare')
        self.assertEqual(d['comparable_roles'], ['cap'])

    def test_distinct_equipped_glasses_pass_premise(self):
        s0 = snap(lens0=1, frame0=2, porter_heads=[head_row('glasses_a', 'glasses_a')])
        s1 = snap(lens0=4, frame0=5, porter_heads=[head_row('glasses_a', 'glasses_a')])
        d = smoke.premise_decision(s0, s1, self._s(accessory='glasses_a'))
        self.assertEqual(d['action'], 'compare')
        self.assertEqual(d['comparable_roles'], ['glasses_a'])

    def test_both_mode_requires_cap_and_glasses(self):
        s0 = snap(cap=3, porter_heads=[head_row('cap', 'cap00')])
        s1 = snap(cap=7, porter_heads=[head_row('cap', 'cap00')])
        d = smoke.premise_decision(s0, s1, self._s(accessory='both'))
        self.assertEqual((d['action'], d['kind']), ('skip', 'no_glasses_colour'))

    def test_same_colour_on_both_copies_skips_without_mutation(self):
        s0 = snap(cap=3, porter_heads=[head_row('cap', 'cap00')])
        s1 = snap(cap=3, porter_heads=[head_row('cap', 'cap00')])
        d = smoke.premise_decision(s0, s1, self._s())
        self.assertEqual((d['action'], d['kind']), ('skip', 'same_accessory_colour'))
        self.assertEqual(d['same_colour_roles'], ['cap'])

    def test_special_mesh_and_uncolourable_and_hidden_and_one_copy_blockers(self):
        # Special mesh value 0x17 (the invalid 2026-12-10 run).
        d_mesh = smoke.premise_decision(
            snap(cap=23, porter_heads=[head_row('cap', 'cap00')]),
            snap(cap=7, porter_heads=[head_row('cap', 'cap00')]),
            self._s(accessory='cap'))
        self.assertEqual((d_mesh['action'], d_mesh['kind']), ('skip', 'only_one_copy_equipped'))
        self.assertIn('special_mesh_value', d_mesh['why'])

        d_both_mesh = smoke.premise_decision(
            snap(cap=23, porter_heads=[head_row('cap', 'cap00')]),
            snap(cap=24, porter_heads=[head_row('cap', 'cap00')]),
            self._s(accessory='cap'))
        self.assertEqual((d_both_mesh['action'], d_both_mesh['kind']), ('skip', 'special_mesh_value'))

        # Non-colourable head item (cap01).
        d_uncol = smoke.premise_decision(
            snap(cap=3, porter_heads=[head_row(None, 'cap01')]),
            snap(cap=7, porter_heads=[head_row(None, 'cap01')]),
            self._s(accessory='cap'))
        self.assertEqual((d_uncol['action'], d_uncol['kind']), ('skip', 'uncolourable_head_item'))

        # Hidden cap00.
        d_hid = smoke.premise_decision(
            snap(cap=3, porter_heads=[head_row('cap', 'cap00', visible=False)]),
            snap(cap=7, porter_heads=[head_row('cap', 'cap00', visible=False)]),
            self._s(accessory='cap'))
        self.assertEqual((d_hid['action'], d_hid['kind']), ('skip', 'head_item_hidden'))

        # Expected colour mismatch.
        d_exp = smoke.premise_decision(
            snap(cap=3, porter_heads=[head_row('cap', 'cap00')]),
            snap(cap=7, porter_heads=[head_row('cap', 'cap00')]),
            self._s(expect_cap=[2, 9]))
        self.assertEqual((d_exp['action'], d_exp['kind']), ('skip', 'unexpected_loadout_colour'))


class Prep(unittest.TestCase):
    def _s(self, **over):
        base = dict(accessory='cap', prep=True, prep_cap=[3, 7], prep_glasses_a=None, prep_glasses_b=None,
                    expect_cap=None, expect_glasses_a=None, expect_glasses_b=None)
        base.update(over)
        return base

    def test_writes_two_distinct_colours_when_both_have_the_head_item(self):
        writes = []
        def write(slot, *args):
            writes.append((slot, args))
            return dict(written={k: True for k in args})
        def read(slot):
            return snap(cap=3 if slot == 0 else 7,
                        porter_heads=[head_row('cap', 'cap00')])
        first = {0: snap(cap=5, porter_heads=[head_row('cap', 'cap00')]),
                 1: snap(cap=5, porter_heads=[head_row('cap', 'cap00')])}
        out = smoke.prep_accessories(first, self._s(), write, read, settle_s=0)
        self.assertEqual(writes, [(0, ('cap=3',)), (1, ('cap=7',))])
        self.assertEqual(out['roles']['cap']['s0'], 3)
        self.assertEqual(out['roles']['cap']['s1'], 7)
        self.assertTrue(smoke.premise_decision(out['snapshots'][0], out['snapshots'][1], self._s())['action'] == 'compare')

    def test_no_write_without_a_colourable_head_item(self):
        writes = []
        first = {0: snap(cap=0), 1: snap(cap=0)}   # no HLP_Head cap00 child
        out = smoke.prep_accessories(first, self._s(), lambda *a: writes.append(a), lambda slot: first[slot], settle_s=0)
        self.assertFalse(out['wrote'])
        self.assertIn('no colourable cap00 head item', out['roles']['cap']['why'])

    def test_prep_args_and_values(self):
        self.assertEqual(smoke.prep_args('cap', 5), ['cap=5'])
        self.assertEqual(smoke.prep_args('glasses_a', [1, 2]), ['lens0=1', 'frame0=2'])
        self.assertEqual(smoke.prep_args('glasses_b', [6, 7]), ['lens1=6', 'frame1=7'])
        vals = smoke.prep_values(dict(prep_cap=None, prep_glasses_a=None, prep_glasses_b=None,
                                      expect_cap=[9, 10], expect_glasses_a=None, expect_glasses_b=[[1, 1], [2, 2]]))
        self.assertEqual(vals['cap'], [9, 10])
        self.assertEqual(vals['glasses_a'], [[1, 2], [4, 5]])
        self.assertEqual(vals['glasses_b'], [[1, 1], [2, 2]])


class Comparison(unittest.TestCase):
    def test_distinct_receiver_values_matching_senders_pass(self):
        p0 = head_row('cap', 'cap00', shader_vars=[sv('0x22222222', [3.0]), sv(smoke.HASH_DITHER, [0.9])])
        p1 = head_row('cap', 'cap00', shader_vars=[sv('0x22222222', [7.0]), sv(smoke.HASH_DITHER, [0.1])])
        rx1 = head_row('cap', 'cap00', shader_vars=[sv('0x22222222', [3.0])])
        rx0 = head_row('cap', 'cap00', shader_vars=[sv('0x22222222', [7.0])])
        res = smoke.compare_receivers('cap', 3, 7, p0, p1, rx1, rx0)
        self.assertTrue(res['ok'], res)
        self.assertTrue(res['receiver_values_changed'])
        self.assertFalse(res['local_overwrite_detected'])
        self.assertTrue(res['rx1_matches_sender'] and res['rx0_matches_sender'])
        self.assertEqual(res['diff']['shader_var_keys'], ['0x22222222:511'])

    def test_dither_only_difference_does_not_count_as_changed(self):
        p0 = head_row('cap', 'cap00', shader_vars=[sv('0x22222222', [3.0])])
        p1 = head_row('cap', 'cap00', shader_vars=[sv('0x22222222', [7.0])])
        rx1 = head_row('cap', 'cap00', shader_vars=[sv('0x22222222', [3.0]), sv(smoke.HASH_DITHER, [1.0])])
        rx0 = head_row('cap', 'cap00', shader_vars=[sv('0x22222222', [3.0]), sv(smoke.HASH_DITHER, [0.2])])
        res = smoke.compare_receivers('cap', 3, 7, p0, p1, rx1, rx0)
        self.assertFalse(res['ok'])
        self.assertFalse(res['receiver_values_changed'])

    def test_swapped_local_overwrite_is_caught_even_when_receivers_differ(self):
        # 0x284CEB0 wrote local colour onto each partner copy: rx1 got s1's 7.0, rx0 got s0's 3.0!
        p0 = head_row('cap', 'cap00', shader_vars=[sv('0x22222222', [3.0])])
        p1 = head_row('cap', 'cap00', shader_vars=[sv('0x22222222', [7.0])])
        rx1 = head_row('cap', 'cap00', shader_vars=[sv('0x22222222', [7.0])])   # local colour of s1!
        rx0 = head_row('cap', 'cap00', shader_vars=[sv('0x22222222', [3.0])])   # local colour of s0!
        res = smoke.compare_receivers('cap', 3, 7, p0, p1, rx1, rx0)
        self.assertFalse(res['ok'])
        self.assertTrue(res['local_overwrite_detected'])
        self.assertIn('0x284CEB0 overwrite', res['why'])

    def test_empty_or_missing_receiver_fails(self):
        p0 = head_row('cap', 'cap00', shader_vars=[sv('0x22222222', [3.0])])
        p1 = head_row('cap', 'cap00', shader_vars=[sv('0x22222222', [7.0])])
        empty = smoke.compare_receivers('cap', 3, 7, p0, p1, head_row('cap', 'cap00'), head_row('cap', 'cap00'))
        self.assertFalse(empty['ok'] or empty['both_have_values'])
        missing = smoke.compare_receivers('cap', 3, 7, p0, p1, None, head_row('cap', 'cap00'))
        self.assertFalse(missing['ok'] or missing['both_copies_found'])

    def test_variation_only_difference_passes(self):
        v_a = [dict(component='0x6000', resource='0x6200', guid='00' * 16, guid_id='0xaaaa')]
        v_b = [dict(component='0x6000', resource='0x6300', guid='11' * 16, guid_id='0xbbbb')]
        res = smoke.compare_receivers(
            'cap', 3, 7,
            head_row('cap', 'cap00', variations=v_a), head_row('cap', 'cap00', variations=v_b),
            head_row('cap', 'cap00', variations=v_a), head_row('cap', 'cap00', variations=v_b))
        self.assertTrue(res['ok'], res)
        self.assertTrue(res['receiver_values_changed'])
        self.assertTrue(res['diff']['variations_differ'])


class Scenario(unittest.TestCase):
    """End-to-end mocked run() tests: full pass, zero-mutation skips, and dwell overwrite failure."""

    def _run_fake(self, snapshots_fn, logs_by_slot, env_extra=None):
        reader_calls = []
        ds_calls = []

        class FakeRuntime:
            ending = {'ok': True}
            def reader(self, slot, script, *args):
                reader_calls.append((slot, script, args))
                return snapshots_fn(slot, script, args, len(reader_calls))
            def cleanup(self, mods, originals, check):
                pass

        class FakeLive:
            def __init__(self, name, tag, port):
                self.name, self.tag, self.port = name, tag, port
                self.runtime = FakeRuntime()
                self.mods, self.originals = [], []
                self.report = {'tag': tag, 'live_verified': False}
                self.ok = True
                self.started = 0.0
                self.tools = KIT

            def setup(self, configure, baseline=('ep3-28h',), launch=True):
                c = {}
                configure(c, 0)
                self.configured = c

            def ds(self, slot, *args):
                ds_calls.append((slot, args))
                if args and args[0] == 'wait':
                    return 'AUTO in game'
                return ''

            def log(self, slot):
                return logs_by_slot[slot]

            def check(self, name, value):
                self.report[name] = bool(value)
                self.ok = self.ok and bool(value)
                return bool(value)

            def require(self, name, value, essential=True):
                if not self.check(name, value):
                    raise RuntimeError(name)
                return value

            def skip(self, name, why):
                self.report.setdefault('optional', {})[name] = {'result': 'skipped', 'reason': why}

            def alive(self):
                return True

        fake_clock = [0.0]
        def fake_mono():
            return fake_clock[0]
        def fake_sleep(dt):
            fake_clock[0] += dt

        env = {k: v for k, v in os.environ.items() if not k.startswith('LOOKS_')}
        env.update(LOOKS_HOLD_S='6', LOOKS_STEP_S='3')
        if env_extra:
            env.update(env_extra)
        fake_mod = type(sys)('group_live')
        fake_mod.Live = FakeLive
        fake_mod.shown_pattern = lambda n: 'OTHERS near 1 connected 1 bodies made 1 shown 1'
        fake_mod.until = lambda fn, timeout, step=0.5: fn()
        buf = io.StringIO()
        with mock.patch.dict(os.environ, env, clear=True), \
             mock.patch.dict(sys.modules, {'group_live': fake_mod}), \
             mock.patch.object(sys, 'argv', ['looks_smoke.py', 't1']), \
             mock.patch.object(smoke.time, 'monotonic', fake_mono), \
             mock.patch.object(smoke.time, 'sleep', fake_sleep), \
             redirect_stdout(buf):
            rc = smoke.run()
        return rc, json.loads(buf.getvalue()), reader_calls, ds_calls

    def test_passing_two_colour_run(self):
        logs = {
            0: '\n'.join([
                'OTHERS near 1 connected 1 bodies made 1 shown 1',
                'LOOKS native calls checked',
                'LOOKS sending suit 0 cap 3 exos 255 (porter suit)',
                'GEARBODY player 202 body 4096',
                'LOOKS player 202 cap colour 7 set',
            ]) + '\n',
            1: '\n'.join([
                'OTHERS near 1 connected 1 bodies made 1 shown 1',
                'LOOKS native calls checked',
                'LOOKS sending suit 0 cap 7 exos 255 (porter suit)',
                'GEARBODY player 201 body 8192',
                'LOOKS player 201 cap colour 3 set',
            ]) + '\n',
        }
        def snaps(slot, script, args, _n):
            if slot == 0:
                return snap(cap=3,
                            porter_heads=[head_row('cap', 'cap00', shader_vars=[sv('0x22222222', [3.0])])],
                            body_heads=[head_row('cap', 'cap00', shader_vars=[sv('0x22222222', [7.0])])])
            return snap(cap=7,
                        porter_heads=[head_row('cap', 'cap00', shader_vars=[sv('0x22222222', [7.0])])],
                        body_heads=[head_row('cap', 'cap00', shader_vars=[sv('0x22222222', [3.0])])])
        rc, rep, reader_calls, ds_calls = self._run_fake(snaps, logs)
        self.assertEqual(rc, 0, rep)
        self.assertEqual(rep['outcome'], 'passed')
        self.assertTrue(rep['live_verified'])
        self.assertTrue(rep['receiver_values_changed'] and rep['receiver_values_held'] and rep['no_local_colour_overwrite'])
        # Zero mutation: every looks_read.py call is read-only `snapshot`, every ds cmd is read-only `gear 9`.
        self.assertTrue(all(args[0] == 'snapshot' for _, _, args in reader_calls))
        cmds = [a for _, a in ds_calls if a and a[0] == 'cmd']
        self.assertTrue(all(c == ('cmd', 'puppet.cargo', 'gear', '9') for c in cmds))

    def test_missing_accessory_skips_with_zero_mutation(self):
        logs = {
            0: 'OTHERS near 1 connected 1 bodies made 1 shown 1\nLOOKS native calls checked\nGEARBODY player 202 body 4096\n',
            1: 'OTHERS near 1 connected 1 bodies made 1 shown 1\nLOOKS native calls checked\nGEARBODY player 201 body 8192\n',
        }
        rc, rep, reader_calls, ds_calls = self._run_fake(lambda s, *_: snap(cap=0), logs)
        self.assertEqual(rc, 0, rep)
        self.assertEqual(rep['outcome'], 'skipped')
        self.assertFalse(rep['live_verified'])
        self.assertEqual(rep['skipped']['kind'], 'no_cap_colour')
        self.assertTrue(all(args[0] == 'snapshot' for _, _, args in reader_calls))
        cmds = [a for _, a in ds_calls if a and a[0] == 'cmd']
        self.assertTrue(all(c == ('cmd', 'puppet.cargo', 'gear', '9') for c in cmds))

    def test_same_colour_skips_with_zero_mutation(self):
        logs = {
            0: 'OTHERS near 1 connected 1 bodies made 1 shown 1\nLOOKS native calls checked\n',
            1: 'OTHERS near 1 connected 1 bodies made 1 shown 1\nLOOKS native calls checked\n',
        }
        same = lambda s, *_: snap(cap=5, porter_heads=[head_row('cap', 'cap00', shader_vars=[sv('0x22222222', [5.0])])])
        rc, rep, reader_calls, _ = self._run_fake(same, logs)
        self.assertEqual(rc, 0, rep)
        self.assertEqual(rep['outcome'], 'skipped')
        self.assertFalse(rep['live_verified'])
        self.assertEqual(rep['skipped']['kind'], 'same_accessory_colour')
        self.assertTrue(all(args[0] == 'snapshot' for _, _, args in reader_calls))

    def test_prep_turns_same_colour_into_distinct_and_passes(self):
        logs = {
            0: 'OTHERS near 1 connected 1 bodies made 1 shown 1\nLOOKS native calls checked\nLOOKS sending suit 0 cap 3 exos 255 (porter suit)\nGEARBODY player 202 body 4096\nLOOKS player 202 cap colour 7 set\n',
            1: 'OTHERS near 1 connected 1 bodies made 1 shown 1\nLOOKS native calls checked\nLOOKS sending suit 0 cap 7 exos 255 (porter suit)\nGEARBODY player 201 body 8192\nLOOKS player 201 cap colour 3 set\n',
        }
        state = {0: 5, 1: 5}
        set_calls = []

        def snaps(slot, script, args, _n):
            if args and args[0] == 'set':
                set_calls.append((slot, args))
                for kv in args[1:]:
                    key, val = kv.split('=')
                    if key == 'cap':
                        state[slot] = int(val)
                return dict(written={kv.split('=')[0]: True for kv in args[1:]}, now=dict(cap=state[slot]))
            cap = state[slot]
            body_cap = 7 if slot == 0 else 3   # s0's copy of s1 is 7; s1's copy of s0 is 3
            return snap(cap=cap,
                        porter_heads=[head_row('cap', 'cap00', shader_vars=[sv('0x22222222', [float(cap)])])],
                        body_heads=[head_row('cap', 'cap00', shader_vars=[sv('0x22222222', [float(body_cap)])])])

        rc, rep, reader_calls, ds_calls = self._run_fake(snaps, logs, env_extra={'LOOKS_PREP': '1'})
        self.assertEqual(rc, 0, rep)
        self.assertEqual(rep['outcome'], 'passed')
        self.assertTrue(rep['live_verified'])
        self.assertEqual(sorted(set_calls), [(0, ('set', 'cap=3')), (1, ('set', 'cap=7'))])
        self.assertEqual(rep['premise_after_prep']['action'], 'compare')
        # The lab sender set is the only mutation; the receiver reads are still snapshots.
        self.assertTrue(all(args[0] in ('snapshot', 'set') for _, _, args in reader_calls))
        self.assertTrue(any(args[0] == 'snapshot' for _, _, args in reader_calls))

    def test_dwell_local_overwrite_fails_run(self):
        logs = {
            0: 'OTHERS near 1 connected 1 bodies made 1 shown 1\nLOOKS native calls checked\nLOOKS sending suit 0 cap 3 exos 255 (porter suit)\nGEARBODY player 202 body 4096\nLOOKS player 202 cap colour 7 set\n',
            1: 'OTHERS near 1 connected 1 bodies made 1 shown 1\nLOOKS native calls checked\nLOOKS sending suit 0 cap 7 exos 255 (porter suit)\nGEARBODY player 201 body 8192\nLOOKS player 201 cap colour 3 set\n',
        }
        def snaps(slot, script, args, call_no):
            # Initial post-set read passes (calls 3 & 4), then s1 reverts to local colour 7.0 during dwell!
            reverted = call_no >= 5 and slot == 1
            if slot == 0:
                return snap(cap=3,
                            porter_heads=[head_row('cap', 'cap00', shader_vars=[sv('0x22222222', [3.0])])],
                            body_heads=[head_row('cap', 'cap00', shader_vars=[sv('0x22222222', [7.0])])])
            return snap(cap=7,
                        porter_heads=[head_row('cap', 'cap00', shader_vars=[sv('0x22222222', [7.0])])],
                        body_heads=[head_row('cap', 'cap00', shader_vars=[sv('0x22222222', [7.0 if reverted else 3.0])])])
        rc, rep, _, _ = self._run_fake(snaps, logs)
        self.assertEqual(rc, 1)
        self.assertEqual(rep['outcome'], 'failed')
        self.assertFalse(rep['live_verified'])
        self.assertTrue(rep['receiver_values_changed'])
        self.assertFalse(rep['receiver_values_held'])


class Registration(unittest.TestCase):
    def test_dskit_registers_looks_smoke(self):
        text = (KIT / 'dskit').read_text()
        self.assertIn('[looks]="looks_smoke.py 9lo"', text)
        self.assertIn(' looks ', text)
        self.assertIn('looks', feature_smoke.FEATURES)
        self.assertIn('looks', feature_smoke.GROUP_BATCH)
        areas = (KIT / 'smoke-areas.txt').read_text()
        self.assertIn('smoke looks          covers: bodies', areas)
        self.assertIn('mod/looks.*', areas)
        docs = ''.join(p.read_text() for p in [KIT.parent / 'README.md', *sorted((KIT.parent / 'docs').glob('*.md'))])
        self.assertIn('`looks`', docs)
        self.assertIn('looks_read.py', docs)


if __name__ == '__main__':
    unittest.main()
