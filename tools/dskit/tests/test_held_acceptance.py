"""Game-free tests for the E5 held film-prop acceptance: its plan, its exact prop table and the read-only reader.

The live run is not made here. These tests prove that the smoke asks for the right settings (apply on the receiver
only), that its expected film-prop paths agree with mod/held.cpp, that a tool with no film prop is reported instead of
substituted, and that held_read.py's pure classification/summary and its memory walk report per-hand identity.
"""
import importlib.util
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import types
import unittest

ROOT = Path(__file__).resolve().parents[3]
KIT = ROOT / 'tools' / 'dskit' / 'kit'
TESTS = ROOT / 'tools' / 'dskit' / 'tests'


def offline_env():
    return {k: v for k, v in os.environ.items()
            if not k.startswith(('COOP_', 'LAB_', 'DS_')) and k not in ('W', 'T', 'EV')}


def load_held_smoke():
    """Import the smoke's pure functions without entry()/group_live (its module top parses argv for the live command)."""
    fake_entry = types.ModuleType('feature_smoke')
    fake_entry.entry = lambda *a, **k: None
    fake_live = types.ModuleType('group_live')
    fake_live.Live = object
    fake_live.until = lambda *a, **k: None
    saved = {name: sys.modules.get(name) for name in ('feature_smoke', 'group_live')}
    sys.modules['feature_smoke'], sys.modules['group_live'] = fake_entry, fake_live
    try:
        spec = importlib.util.spec_from_file_location('held_smoke_under_test', KIT / 'held_smoke.py')
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        return module
    finally:
        for name, old in saved.items():
            if old is None:
                sys.modules.pop(name, None)
            else:
                sys.modules[name] = old


def load_held_read():
    spec = importlib.util.spec_from_file_location('held_read_under_test', KIT / 'held_read.py')
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class Plan(unittest.TestCase):
    def test_plan_applies_the_setting_on_the_receiver_only(self):
        with tempfile.TemporaryDirectory() as folder:
            r = subprocess.run([sys.executable, '-B', str(KIT / 'held_smoke.py'), 'example', '--dry'],
                               env=offline_env(), cwd=folder, capture_output=True, text=True, timeout=20)
            self.assertEqual(r.returncode, 0, r.stderr)
            plan = json.loads(r.stdout)
            self.assertEqual(plan['feature'], 'held')
            self.assertEqual(plan['baseline'], 'ep3-28h')
            self.assertIn('others_held_apply', plan['config_keys'])
            self.assertIn('others_held', plan['config_keys'])
            self.assertTrue(any('others_held_apply=slot == receiver' in c for c in plan['configuration']))
            stages = plan['stages']
            self.assertEqual(sorted(stages), sorted(['draw', 'target', 'identity', 'cleanup', 'clean']))
            for name in ('sender_transport_readback', 'receiver_made_prop', 'receiver_hung_prop',
                         'prop_right_hand_exact', 'prop_helper_is_hand', 'prop_visible',
                         'prop_near_verified_joint', 'apply_off_control_no_prop', 'apply_off_control_logged',
                         'cleanup_body_gone', 'cleanup_prop_removed'):
                self.assertIn(repr(name), plan['assertions'])
            # The optional shot stage (HELD_SHOTS=1) is a mode, not a check: no report field of it is asserted.
            self.assertFalse(any('shots_requested' in assertion for assertion in plan['assertions']))
            self.assertFalse(plan['live_verified'])

    def test_default_sender_pad_is_the_documented_handgun_wheel_recipe(self):
        smoke = load_held_smoke()
        self.assertEqual(smoke.sender_pad({}), ['key 1 1000', 'key 1 2000 mouse 3000 2400',
                                                'key 1+LMB 300 mouse 3000 2400', 'key 1 300 mouse 3000 2400',
                                                'wait 1500'])
        self.assertEqual(smoke.sender_pad({'HELD_SENDER_PAD': 'key 2 1000 | wait 500'}), ['key 2 1000', 'wait 500'])


class Props(unittest.TestCase):
    def test_exact_paths_agree_with_the_mod_table_and_tools_stay_unsupported(self):
        smoke = load_held_smoke()
        source = (ROOT / 'mod' / 'held.cpp').read_text()
        props = dict(re.findall(r'\{"w_([a-z_0-9]+)","(ds/entities/cinematics/[^"]+)"', source))
        cores = re.findall(r'\{"([a-z_0-9]+)",Class::(\w+),(Prop\w+),(true|false)\}', source)
        self.assertGreaterEqual(len(props), 8)
        self.assertGreaterEqual(len(cores), 20)
        for item, path in smoke.EXACT_PROPS.items():
            core = next((c for c in cores if c[0] == item), None)
            self.assertIsNotNone(core, item)
            self.assertNotEqual(core[2], 'PropNone', item)
            self.assertIn(path, props.values(), item)
        # A tool without an exact prop: the mod's table says PropNone and the smoke reports it, never substitutes.
        tool = next(c for c in cores if c[0] == 'ladder')
        self.assertEqual(tool[2], 'PropNone')
        self.assertIsNone(smoke.expected_prop('ladder', 'tool'))
        # The documented class fallback still gives a gun for an unlisted gun and a grenade for an unlisted grenade.
        self.assertEqual(smoke.expected_prop('cliff_rifle', 'long gun'), smoke.EXACT_PROPS['assault_rifle'])
        self.assertEqual(smoke.expected_prop('some_grenade', 'grenade'), smoke.EXACT_PROPS['grenade'])

    def test_transport_and_gearbody_lines(self):
        smoke = load_held_smoke()
        log = 'HELD sending right hand_gun (handgun) left - \nHELD sending right ladder (tool) left - \n'
        self.assertEqual(smoke.parse_sending(log), ('ladder', 'tool'))
        self.assertEqual(smoke.parse_sending('nothing'), None)
        rows = 'GEARBODY player 201 body 123456\nGEARBODY player 202 body 0\n'
        self.assertEqual(smoke.parse_garment(rows, 201), 123456)
        self.assertEqual(smoke.parse_garment(rows, 202), 0)
        self.assertEqual(smoke.parse_garment(rows, 203), 0)

    def test_shot_receipts_require_fresh_matched_replay_and_detect_echo(self):
        smoke = load_held_smoke()
        baseline = smoke.shot_counters('SHOTS sent 0 heard 0 replayed 0 refused 0; hits dropped 0\n')
        sender = smoke.shot_counters('SHOTS sent 1 heard 0 replayed 0 refused 0 dupes 0\n')
        receiver = smoke.shot_counters('SHOTS sent 0 heard 1 replayed 1 refused 0 dupes 0\n')
        self.assertIsNone(smoke.shot_transfer([baseline, baseline], [sender, None]))
        self.assertFalse(smoke.shot_transfer([baseline, baseline], [baseline, baseline])['matched'])
        self.assertFalse(smoke.shot_transfer([baseline, baseline], [sender, dict(receiver, replayed=0)])['matched'])
        good = smoke.shot_transfer([baseline, baseline], [sender, receiver])
        self.assertTrue(good['matched'] and good['no_echo'] and good['no_refusal'])
        self.assertFalse(smoke.shot_transfer([baseline, baseline], [sender, dict(receiver, sent=1)])['no_echo'])
        self.assertFalse(smoke.shot_transfer([baseline, baseline], [sender, dict(receiver, refused=1)])['no_refusal'])
        self.assertIsNone(smoke.shot_transfer([sender, receiver], [baseline, baseline]))


class Target(unittest.TestCase):
    def test_place_on_the_line_of_fire(self):
        smoke = load_held_smoke()
        at = [float(v) for v in smoke.in_line_of_fire(dict(origin=[10, 20, 5], dir=[-.6, -.8, .1]), 2.5)]
        self.assertEqual(at, [8.5, 18.0, 5.0])
        self.assertRaises(ValueError, smoke.in_line_of_fire, dict(origin=[0, 0, 0], dir=[.1, .1, .99]))

    def test_the_last_census_says_whether_the_body_is_shown(self):
        smoke = load_held_smoke()
        on, off = ('OTHERS near 1 connected 1 bodies made 1 shown %d\n' % n for n in (1, 0))
        self.assertTrue(smoke.body_shown(off + on + 'RIDE goto done\n'))
        self.assertFalse(smoke.body_shown(on + off))
        self.assertFalse(smoke.body_shown(''))

    def test_dropped_hits_come_from_the_sam_counter(self):
        smoke = load_held_smoke()
        row = 'SHOTS sent 0 heard 5 replayed 5 refused 0 dupes 0 rate-dropped 0; hits dropped 9, BT reactions 0, on our Sam dropped %d\n'
        self.assertIsNone(smoke.sam_dropped('hits dropped 9\n'))
        self.assertEqual(smoke.sam_dropped(row % 0 + row % 4), 4)

    def test_hurt_by_health_or_blood_and_never_guessed(self):
        smoke = load_held_smoke()
        one = dict(porter_health=dict(damage=3.), porter_blood=dict(value=100.))
        self.assertTrue(smoke.unhurt(one, one))
        self.assertFalse(smoke.unhurt(one, dict(one, porter_health=dict(damage=4.))))
        self.assertFalse(smoke.unhurt(one, dict(one, porter_blood=dict(value=90.))))
        porter = dict(porter_health=dict(d='0x0'), porter_blood=dict(value=1000.))   # as read live: no destructible part
        self.assertTrue(smoke.unhurt(porter, porter))
        self.assertFalse(smoke.unhurt(porter, dict(porter, porter_blood=dict(value=999.))))
        for bad in (None, {}, dict(one, porter_health={}), dict(one, porter_blood=dict(error='x'))):
            self.assertIsNone(smoke.unhurt(one, bad))


class Cleanup(unittest.TestCase):
    def test_body_gone_reads_the_census_whatever_the_presence_count(self):
        smoke = load_held_smoke()
        # The cleanup line of the run whose sender was moved away: the moved game's presence had already dropped
        # (connected 0) while its body was gone. This is a body-gone read; requiring connected 1 timed the stage out.
        self.assertTrue(smoke.bodies_gone('OTHERS near 0 connected 0 bodies made 0 shown 0\n'))
        self.assertTrue(smoke.bodies_gone('OTHERS near 0 connected 1 bodies made 0 shown 0\n'))
        # The same census while the sender is still near is not a cleanup read.
        self.assertFalse(smoke.bodies_gone('OTHERS near 1 connected 1 bodies made 0 shown 0\n'))

    def test_body_gone_mutants_a_remaining_or_unread_body_is_never_gone(self):
        smoke = load_held_smoke()
        # Mutant: near 0 but the body is still made: the held prop may still be in the world.
        self.assertFalse(smoke.bodies_gone('OTHERS near 0 connected 1 bodies made 1 shown 0\n'))
        # Mutants: the body count is missing or the line is garbled, so "body gone" cannot be positively read.
        self.assertFalse(smoke.bodies_gone('OTHERS near 0 connected 1\n'))
        self.assertFalse(smoke.bodies_gone('OTHERS near 0 connected 0 bodies made 1\n'))
        self.assertFalse(smoke.bodies_gone('OTHERS near 0 bodies made 0\n'))
        self.assertFalse(smoke.bodies_gone(''))

    def test_shots_is_an_optional_mode_marker_not_a_check(self):
        smoke = load_held_smoke()
        # A run without HELD_SHOTS writes no shots flag, so a failed run's `: false` summary never lists the
        # unrequested stage as a failure; a requested one records the mode.
        self.assertEqual(smoke.shots_report(False), {})
        self.assertEqual(smoke.shots_report(True), {'shots_requested': True})

    def test_prop_cleared_reads_the_mod_teardown_receipt(self):
        smoke = load_held_smoke()
        self.assertTrue(smoke.prop_cleared('HELD player 201 right: w_hand_gun is in the hand\n'
                                           'HELD native entity left the world\n'))
        self.assertTrue(smoke.prop_cleared('HELD native entity removal requested\n'))
        self.assertFalse(smoke.prop_cleared('HELD player 201 right: w_hand_gun is in the hand\n'))


class Reader(unittest.TestCase):
    def test_hand_and_prop_classification(self):
        reader = load_held_read()
        for helper, hand in (('MTP_R_Hand_a', 'right'), ('MTP_R_Hand_c', 'right'), ('MTP_L_Hand_b', 'left'),
                             ('MTP_L_Hand_d', 'none'), ('HLP_WeaponAsr2', 'none'), ('MTP_R_Hand_', 'none'), ('', 'none')):
            self.assertEqual(reader.hand_of(helper), hand, helper)
        self.assertTrue(reader.is_film_prop('ds/entities/cinematics/demo_hag2_main_def'))
        self.assertFalse(reader.is_film_prop('ds/entities/weapons/hand_gun'))
        self.assertFalse(reader.is_film_prop(''))

    def test_summary_reports_each_hand_and_no_unhanded_substitute(self):
        reader = load_held_read()
        rows = [
            dict(entity='0x10', hand='right', helper='MTP_R_Hand_a', visible=True,
                 path='ds/entities/cinematics/demo_hag2_main_def', offset_m=0.0, dist_m=1.0),
            dict(entity='0x20', hand='left', helper='MTP_L_Hand_a', visible=True,
                 path='ds/entities/cinematics/demo_grfl_main_def', offset_m=0.1, dist_m=1.1),
            dict(entity='0x30', hand='none', helper='HLP_WeaponAsr2', visible=True,
                 path='ds/entities/cinematics/demo_apv_asr2_main_def_v04_def', offset_m=None, dist_m=1.0),
            dict(entity='0x40', hand='right', helper='MTP_R_Hand_a', visible=False,
                 path='ds/entities/weapons/hand_gun', offset_m=None, dist_m=1.0),
        ]
        out = reader.summarise(rows)
        self.assertEqual(out['count'], 3)
        self.assertEqual(out['right']['entity'], '0x10')
        self.assertEqual(out['left']['entity'], '0x20')
        self.assertEqual(out['unhanded'], 1)
        self.assertEqual([r['entity'] for r in out['props']], ['0x10', '0x20', '0x30'])

    def test_memory_walk_reads_resource_helper_flags_and_offset(self):
        reader = load_held_read()
        # A fake flat memory: body 0x1000 with two children; a film prop 0x2000 on MTP_R_Hand_a and a weapon 0x2100.
        mem, base = {}, 0x1000
        def put(at, raw):
            mem[at] = raw
        def u64(at, value):
            put(at, value.to_bytes(8, 'little'))
        import struct
        def cstr(at, text):
            put(at, text.encode() + b'\0')
        u64(0x1000 + reader.ENTITY_FIRST_CHILD, 0x2000)
        u64(0x2000 + reader.ENTITY_NEXT_SIBLING, 0x2100)
        u64(0x2100 + reader.ENTITY_NEXT_SIBLING, 0)
        # Body position (0,0,0); prop at (0.2, 0.3, 1.2); the weapon further out (4, 0, 0).
        put(0x1000 + reader.ENTITY_POSITION, struct.pack('<3d', 0.0, 0.0, 0.0))
        put(0x2000 + reader.ENTITY_POSITION, struct.pack('<3d', 0.2, 0.3, 1.2))
        put(0x2100 + reader.ENTITY_POSITION, struct.pack('<3d', 4.0, 0.0, 0.0))
        # The prop: visible, a hand helper mover with its local matrix 0.05 m out, and a cinematic resource path.
        u64(0x2000 + reader.ENTITY_FLAGS, 2)
        u64(0x2000 + reader.ENTITY_MOVER, 0x3000)
        u64(0x3000 + reader.HELPER_NAME, 0x3010); cstr(0x3010, 'MTP_R_Hand_a')
        matrix = [1.0, 0, 0, 0, 0, 1.0, 0, 0, 0, 0, 1.0, 0, 0.03, 0.04, 0.0, 1.0]
        put(0x3000 + reader.LOCAL_MATRIX, struct.pack('<16f', *matrix))
        u64(0x2000 + reader.RESOURCE_REF, 0x3100); u64(0x3100, 0x3200); u64(0x3200, 0x3300)
        cstr(0x3300, 'ds/entities/cinematics/demo_hag2_main_def')
        # The weapon child: not a film prop, no hand helper, and its resource path is not cinematics.
        u64(0x2100 + reader.ENTITY_FLAGS, 2)
        u64(0x2100 + reader.RESOURCE_REF, 0x3400); u64(0x3400, 0x3500); u64(0x3500, 0x3600)
        cstr(0x3600, 'ds/entities/weapons/hand_gun')

        class Fake(reader.Proc):
            def __init__(self): pass
            def read(self, address, size):
                raw = mem.get(address)
                return raw[:size].ljust(size, b'\0') if raw is not None else None
            def u64(self, address):
                raw = self.read(address, 8)
                return None if raw is None else int.from_bytes(raw, 'little')
            def cstr(self, address, limit):
                raw = mem.get(address)
                if raw is None: return ''
                end = raw.find(b'\0')
                text = raw if end < 0 else raw[:end]
                return text.decode('ascii') if text and all(32 <= c < 127 for c in text) else ''
            def doubles(self, address, n):
                raw = self.read(address, 8 * n)
                return None if raw is None else list(struct.unpack('<' + 'd' * n, raw))
            def floats(self, address, n):
                raw = self.read(address, 4 * n)
                return None if raw is None else list(struct.unpack('<' + 'f' * n, raw))

        out = reader.props(Fake(), 0x1000)
        self.assertEqual(out['count'], 1)
        right = out['right']
        self.assertEqual(right['helper'], 'MTP_R_Hand_a')
        self.assertEqual(right['hand'], 'right')
        self.assertTrue(right['visible'])
        self.assertEqual(right['path'], 'ds/entities/cinematics/demo_hag2_main_def')
        self.assertAlmostEqual(right['offset_m'], 0.05, places=4)
        self.assertAlmostEqual(right['dist_m'], 1.253, places=3)


class Registration(unittest.TestCase):
    def test_registered_in_the_kit(self):
        dskit = (KIT / 'dskit').read_text()
        self.assertIn('[held]="held_smoke.py 9hl"', dskit)
        self.assertIn(' held ', re.search(r'FEATURE_SMOKES="([^"]*)"', dskit).group(1))
        source = (KIT / 'held_smoke.py').read_text()
        self.assertIn('runtime.cleanup(mods, originals, check)', source)
        self.assertNotRegex(source, r"ds\([^\n]*['\"]shot['\"]")


if __name__ == '__main__':
    unittest.main()
