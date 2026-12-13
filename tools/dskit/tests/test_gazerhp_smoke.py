"""Offline coverage for the gazer health smoke: its plan and the rules that judge the rows read out of two games (no game)."""
import json
import os
import subprocess
import sys
import unittest
from pathlib import Path

import smoketestenv  # noqa: F401  (temporary DSKIT_CONFIG, before any kit import)

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import gazerhp_rules as rules  # noqa: E402

SMOKE = KIT / 'gazerhp_smoke.py'


def row(key, life, full, lod=2, m=10.0):
    return f'GAZERHP row key {key} life {life:.1f} full {full:.1f} permille {int(life / full * 1000)} lod {lod} m {m:.1f}\n'


def answer(*rows):
    return ''.join(rows) + 'GAZERHP row=end\n'


class Plan(unittest.TestCase):
    def test_plan(self):
        env = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_', 'GAZERHP_'))}
        out = subprocess.run([sys.executable, '-B', str(SMOKE), 'example', '--dry'], env=env, capture_output=True, text=True, timeout=20)
        self.assertEqual(out.returncode, 0, out.stderr)
        plan = json.loads(out.stdout)
        self.assertEqual(plan['feature'], 'gazerhp')
        self.assertIn('group_gazer_health', plan['config_keys'])
        for stage in ('setup', 'share', 'control', 'authority', 'clean'):
            self.assertIn(stage, plan['stages'])
        for name in ("'share_not_counted_twice'", "'control_s1_stays'", "'authority_not_counted_twice'", "'share_never_raised_s1'"):
            self.assertIn(name, plan['assertions'])
        self.assertIn('gazerhp hurt', SMOKE.read_text())


class Rows(unittest.TestCase):
    def test_rows_take_the_last_reading_only(self):
        text = answer(row('0xaa', 1000, 1000)) + 'noise\n' + answer(row('0xAB', 700, 1000, m=3.0), row('0xcc', 500, 1000, lod=1, m=9.0))
        r = rules.rows(text)
        self.assertEqual(sorted(r), ['0xab', '0xcc'])
        self.assertEqual((r['0xab']['permille'], r['0xab']['lod']), (700, 2))
        self.assertEqual(rules.rows(''), {})
        self.assertEqual(rules.rows('GAZERHP row key 0x1 life 1.0 full 1.0 permille 1000 lod 2 m 1.0\n'), {})   # no closing line: not a reading

    def test_hurt_and_counters(self):
        self.assertEqual(rules.hurt('GAZERHP hurt key 0xAB life 1000.0 -> 700.0 12 m\n'), ('0xab', 1000.0, 700.0))
        self.assertIsNone(rules.hurt('GAZERHP hurt none\n'))
        self.assertEqual(rules.counters('GAZERHP said 3 heard 0 written 0 pending 1 held 0\n'), dict(said=3, heard=0, written=0, pending=1, held=0, off=False))
        self.assertTrue(rules.counters('GAZERHP said 0 heard 0 written 0 pending 0 held 0 (option off)\n')['off'])

    def test_pick_is_the_nearest_bodied_gazer_both_games_list(self):
        a = rules.rows(answer(row('0x1', 900, 1000, lod=1, m=2.0), row('0x2', 900, 1000, lod=2, m=5.0), row('0x3', 900, 1000, lod=2, m=8.0)))
        b = rules.rows(answer(row('0x3', 900, 1000), row('0x1', 900, 1000)))
        self.assertEqual(rules.pick(a, b), '0x3')          # 0x1 has no body, 0x2 is not listed in the other game
        self.assertIsNone(rules.pick(a, {}))


class Verdicts(unittest.TestCase):
    def test_the_other_game_follows_by_the_share(self):
        self.assertTrue(rules.share_ok(300, 290))
        self.assertTrue(rules.share_ok(300, 330))
        self.assertFalse(rules.share_ok(300, 0))           # the other game stayed
        self.assertFalse(rules.share_ok(300, 600))         # twice
        self.assertFalse(rules.share_ok(None, 300))
        self.assertFalse(rules.share_ok(0, 0))

    def test_not_twice(self):
        self.assertTrue(rules.not_twice(300, 300))
        self.assertTrue(rules.not_twice(300, 0))
        self.assertFalse(rules.not_twice(300, 550))
        self.assertFalse(rules.not_twice(300, None))

    def test_never_raised_and_stayed(self):
        self.assertTrue(rules.never_raised([1000, 700, 700, 695, None, 690]))
        self.assertFalse(rules.never_raised([1000, 700, 1000]))            # back to full
        self.assertFalse(rules.never_raised([1000, 700, 600, 700]))        # up from the lowest by more than 2 %
        self.assertTrue(rules.never_raised([1000, 700, 710]))
        self.assertTrue(rules.stayed(1000, 990))
        self.assertFalse(rules.stayed(1000, 700))
        self.assertFalse(rules.stayed(None, 700))

    def test_permille_and_drop(self):
        t = rules.rows(answer(row('0x1', 700, 1000)))
        self.assertEqual(rules.permille_of(t, '0x1'), 700)
        self.assertIsNone(rules.permille_of(t, '0x2'))
        self.assertIsNone(rules.permille_of({'0x1': dict(permille=-1)}, '0x1'))   # full unknown
        self.assertEqual(rules.dropped(1000, 700), 300)
        self.assertIsNone(rules.dropped(None, 700))


if __name__ == '__main__':
    unittest.main()
