"""Offline coverage for the own-look smoke: its plan, the remembered-look maker and judges, the memory reader's parser and the registration (no game)."""
import json
import os
import re
import subprocess
import sys
import unittest
from pathlib import Path

import smoketestenv  # noqa: F401  (temporary DSKIT_CONFIG, before any kit import)

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import ownlook_rules as rules  # noqa: E402
import feature_smoke  # noqa: E402

SMOKE = KIT / 'ownlook_smoke.py'
SAVE = ([5, 5, 3, 3, 7, 2], 0b1110, 0b0100)   # glasses B, cap and the Santa cap listed; the cap worn


def run(*args, **extra):
    env = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_', 'OWNLOOK_'))}
    env.update(extra)
    return subprocess.run([sys.executable, '-B', str(SMOKE), *args], env=env, capture_output=True, text=True, timeout=20)


class Plan(unittest.TestCase):
    def test_plan(self):
        out = run('example', '--dry')
        self.assertEqual(out.returncode, 0, out.stderr)
        plan = json.loads(out.stdout)
        self.assertEqual(plan['feature'], 'ownlook')
        self.assertIn('keep_own_look', plan['config_keys'])
        self.assertIn('look_player', plan['config_keys'])
        for stage in ('own', 'restore', 'control', 'pictures', 'clean'):
            self.assertIn(stage, plan['stages'])
        for name in ("'look_in_memory_is_the_remembered_one'", "'control_leaves_the_save_look'", "'own_file_holds_the_save_look'",
                     "'control_file_untouched'"):
            self.assertIn(name, plan['assertions'])

    def test_registered(self):
        table = (KIT / 'dskit').read_text()
        self.assertIn('[ownlook]="ownlook_smoke.py 9ol"', table)
        self.assertIn(' ownlook ', re.search(r'FEATURE_SMOKES="([^"]*)"', table).group(1))
        self.assertEqual(feature_smoke.FEATURES['ownlook'][0], 'keep_own_look')

    def test_the_keys_and_lines_are_the_mods(self):
        root = KIT.parents[2] / 'mod'
        config, own = (root / 'config.cpp').read_text(), (root / 'ownlook.cpp').read_text()
        for key in ('keep_own_look', 'look_player', 'look_from_other'):
            self.assertIn(f'"{key}"', config)
        for needle in ('your look restored', 'your look is back', 'your look is NOT restored', 'remembered look: ', 'ownlook v1', 'own-look-'):
            self.assertIn(needle, own)
        self.assertIn('OWNLOOK on: ', (root / 'mod_runtime_ownlook.cpp').read_text())


class Rules(unittest.TestCase):
    def test_types_match_the_mod(self):
        header = (KIT.parents[2] / 'mod' / 'ownlook.h').read_text()
        found = re.search(r'TypeId\[Types\]=\{([^}]*)\}', header)[1]
        self.assertEqual(tuple(int(x, 16) for x in found.split(',')), rules.TYPES)
        self.assertEqual(tuple(int(x) for x in re.search(r'ByteMax\[Bytes\]=\{([^}]*)\}', header)[1].split(',')), rules.BYTE_MAX)
        self.assertIn('AccessoryList=0x37f9,AccessoryStride=0x40,AccessoryWorn=0x1d', header)
        reader = (KIT / 'looks_read.py').read_text()
        self.assertIn('ACC_LIST, ACC_STRIDE, ACC_WORN, ACC_COUNT = 0x37f9, 0x40, 0x1d, 64', reader)

    def test_snapshot_from_the_reader(self):
        state = {'lens0': 5, 'lens1': 5, 'frame0': 3, 'frame1': 3, 'cap': 7, 'suit': 2,
                 'accessories': [{'index': 0, 'type': 0x0e, 'worn': 0}, {'index': 3, 'type': 0x0f, 'worn': 1}, {'index': 9, 'type': 0x24, 'worn': 0}]}
        self.assertEqual(rules.snapshot(state), SAVE)
        self.assertIsNone(rules.snapshot({}) or rules.snapshot({'lens0': 1}))
        sys.path.insert(0, str(KIT))
        import looks_read
        raw = bytearray(64 * 0x40)
        raw[0 * 0x40] = 0x0e; raw[3 * 0x40] = 0x0f; raw[3 * 0x40 + 0x1d] = 1; raw[5 * 0x40] = 0x02; raw[5 * 0x40 + 0x1d] = 1   # type 2 is not a cosmetic
        self.assertEqual(looks_read.accessory_rows(bytes(raw)), [{'index': 0, 'type': 0x0e, 'name': 'glasses_b', 'worn': 0}, {'index': 3, 'type': 0x0f, 'name': 'cap', 'worn': 1}])

    def test_remembered_look_differs_and_round_trips(self):
        R = rules.remembered_from(SAVE)
        self.assertTrue(all(R[0][i] != SAVE[0][i] for i in range(6)))
        self.assertTrue(all(R[0][i] <= rules.BYTE_MAX[i] for i in range(6)))
        self.assertEqual(R[1], SAVE[1])
        self.assertEqual(R[2], 0)                       # the cap, the one flipped type the save lists, is turned off; the others stay
        self.assertEqual(rules.parse_file(rules.file_text(R)), R)
        self.assertTrue(rules.file_text(R).endswith(f' {rules.ALL_KNOWN}\n'))
        self.assertIn('type_0x0f', rules.differs(SAVE, R))
        flat = rules.remembered_from(([6] * 6, 0b101, 0b001))   # every byte alike: the neighbour inside the limit
        self.assertTrue(all(v != 6 for v in flat[0]))
        self.assertEqual(flat[2], 0b100)                 # glasses A turned off, the cap (listed, not worn) turned on
        top = rules.remembered_from(([63, 63, 63, 63, 24, 16], 0, 0))
        self.assertTrue(all(top[0][i] != v and top[0][i] <= rules.BYTE_MAX[i] for i, v in enumerate([63, 63, 63, 63, 24, 16])))
        self.assertEqual(rules.remembered_from(([0xff] * 6, 0, 0))[0], [0xff] * 6)

    def test_judges(self):
        R = rules.remembered_from(SAVE)
        self.assertEqual(rules.judge_restore(R, R), (True, []))
        self.assertEqual(rules.judge_restore(R, SAVE)[0], False)
        bad = (list(R[0]), R[1], R[2] | 0b100)
        self.assertEqual(rules.judge_restore(R, bad), (False, ['type_0x0f']))
        # an accessory the save does not list is not judged, whatever the remembered look wants
        self.assertEqual(rules.judge_restore((R[0], 0b1111, 0b1000), (R[0], 0b0111, 0b0000)), (True, []))
        self.assertEqual(rules.judge_kept(SAVE, SAVE), (True, []))
        self.assertFalse(rules.judge_kept(SAVE, R)[0])

    def test_log_lines(self):
        a = 'OWNLOOK your look restored (round 1): cap 7 -> 5: 5 of 5 written, read back after 1.5 s\n'
        b = 'OWNLOOK after the restore (round 2): your look is back: x\n'
        self.assertEqual(rules.restored_round(a), 1)
        self.assertEqual(rules.restored_round(b), 2)
        self.assertIsNone(rules.restored_round('OWNLOOK your look is NOT restored: x\n'))
        self.assertTrue(rules.NOT_RESTORED.search('OWNLOOK your look is NOT restored: x'))
        self.assertTrue(rules.REMEMBERED.search('OWNLOOK remembered look: x'))
        self.assertEqual(rules.file_name(4242), 'own-look-4242.txt')
        self.assertIn('identical', rules.picture_note(b'a', b'a'))
        self.assertIn('different', rules.picture_note(b'a', b'b'))
        self.assertEqual(rules.picture_note(None, b'b'), 'no picture')


if __name__ == '__main__':
    unittest.main()
