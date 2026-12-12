"""Game-free coverage of the D4 tracer-alignment reader (kit/shots_align.py): the SHOTCAP/SHOTR line format the mod writes,
shotrules::fromYawFrame, and the verdict that must fail for a replay that did not start on the drawn body. The live smoke's
protection is `shots_tracer_aligned`; these tests are its offline half (the pair, a yaw-rotated anchor, a misaligned replay)."""
import math
from pathlib import Path
import sys
import unittest

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import shots_align as A  # noqa: E402


def cap(id_=7, origin=(1.0, 2.0, 3.0), dir_=(1.0, 0.0, 0.0), anchor=(0.4, -0.2, 1.2), yaw=0.0, flags=3):
    return (f"SHOTCAP id {id_} attack 0x47 weapon 12 mag 3 origin {origin[0]} {origin[1]} {origin[2]} "
            f"dir {dir_[0]} {dir_[1]} {dir_[2]} speed 900.00 anchor {anchor[0]} {anchor[1]} {anchor[2]} yaw {yaw} flags {flags}\n")


def rep(id_=7, origin=(1.0, 2.0, 3.0), dir_=(1.0, 0.0, 0.0), body=(0.6, 2.2, 1.8), bodyyaw=0.0,
        anchor=(0.4, -0.2, 1.2), have='yes', source=202):
    return (f"SHOTR from {source} id {id_} attack 0x47 origin {origin[0]} {origin[1]} {origin[2]} "
            f"dir {dir_[0]} {dir_[1]} {dir_[2]} body {body[0]} {body[1]} {body[2]} bodyyaw {bodyyaw} "
            f"anchor {anchor[0]} {anchor[1]} {anchor[2]} have_body {have}\n")


class Align(unittest.TestCase):
    def test_a_pair_is_aligned(self):
        a = A.align(cap(), rep())
        self.assertTrue(a['ok'])
        self.assertEqual(len(a['pairs']), 1)
        self.assertLess(a['pairs'][0]['origin_err_m'], 1e-6)

    def test_the_anchor_is_rotated_by_the_body_yaw(self):
        # body (0.6,2.2,1.8), anchor (0.4,-0.2,1.2) at 90 degrees: x'=0.2, y'=0.4 -> (0.8,2.6,3.0)
        a = A.align(cap(), rep(origin=(0.8, 2.6, 3.0), bodyyaw=math.pi / 2))
        self.assertTrue(a['ok'], a)
        self.assertLess(a['pairs'][0]['origin_err_m'], 1e-6)

    def test_a_replay_that_started_at_the_real_root_fails(self):
        # A replay that used the sent origin when the drawn body stands elsewhere: >1.5 m from body + anchor.
        a = A.align(cap(), rep(origin=(3.0, 2.0, 3.0)))   # 2 m off the drawn-body anchor: beyond the 1.5 m cap
        self.assertFalse(a['ok'])
        self.assertEqual(a['why'], 'the replay origin is not the drawn body + anchor')
        a = A.align(cap(), rep(origin=(4.0, 2.0, 3.0)))   # the sender's real root 3 m from where the body draws it
        self.assertFalse(a['ok'])
        self.assertGreater(a['pairs'][0]['origin_err_m'], A.MAX_ORIGIN_ERR_M)

    def test_direction_is_compared(self):
        a = A.align(cap(), rep(dir_=(0.0, 1.0, 0.0)))
        self.assertFalse(a['ok'])
        self.assertGreater(a['pairs'][0]['dir_deg'], A.MAX_DIR_DEG)

    def test_no_body_and_no_anchor_are_not_judged(self):
        a = A.align(cap(), rep(have='no'))
        self.assertEqual((a['pairs'], a['ok']), ([], False))
        self.assertIn('did not show the shooter body', a['unmatched'][0]['why'])
        a = A.align(cap(flags=1), rep())
        self.assertIn('not anchored', a['unmatched'][0]['why'])
        a = A.align('', rep())
        self.assertIn('no SHOTCAP', a['unmatched'][0]['why'])
        self.assertFalse(a['ok'])

    def test_from_yaw_frame(self):
        self.assertEqual(A.from_yaw_frame([1, 0, 2], 0.0, [5, 5, 5]), [6, 5, 7])
        x, y, z = A.from_yaw_frame([1, 0, 2], math.pi / 2, [0, 0, 0])
        self.assertAlmostEqual(x, 0.0, places=9); self.assertAlmostEqual(y, 1.0, places=9); self.assertEqual(z, 2)


if __name__ == '__main__':
    unittest.main()
