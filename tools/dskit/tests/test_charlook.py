"""Game-free checks of kit/charlook.py (a character body's hands against its chest): which joints count as hands and as
the chest, and the distances it reports."""
import sys
import unittest
from pathlib import Path

import testenv  # noqa: F401

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'kit'))
import charlook  # noqa: E402


def j(name, x, y, z): return dict(index=0, name=name, at=[x, y, z])


class Hands(unittest.TestCase):
    def test_hands_against_the_highest_spine_joint(self):
        found = [j('JNT_C_B_002_Spine', 0, 0, 1.0), j('JNT_C_B_005_Spine', 0.01, 0.02, 1.22), j('MTP_Spine_a', 5, 5, 9),
                 j('JNT_R_B_003_Hand', 0.31, -0.10, 0.95), j('JNT_L_B_003_Hand', -0.29, 0.22, 0.90),
                 j('JNT_R_H_001_Index', 0.4, 0, 0.9), j('MTP_R_Hand_a', 0.3, 0, 0.9)]
        h = charlook.hands(found)
        self.assertEqual(sorted(h), ['JNT_L_B_003_Hand', 'JNT_R_B_003_Hand'])   # not the fingers, not the MTP_ helpers
        r = h['JNT_R_B_003_Hand']
        self.assertEqual((r['height'], r['side'], r['forward']), (0.95, 0.3, -0.12))
        self.assertAlmostEqual(r['from_chest'], (0.3 ** 2 + 0.12 ** 2) ** .5, places=3)
        self.assertEqual(h['JNT_L_B_003_Hand']['side'], -0.3)

    def test_no_spine_no_answer(self):
        self.assertEqual(charlook.hands([j('JNT_R_B_003_Hand', 0, 0, 1)]), {})


if __name__ == '__main__':
    unittest.main()
