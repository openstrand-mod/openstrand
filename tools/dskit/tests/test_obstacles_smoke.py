"""Game-free tests of kit/obstacles_smoke.py: the mod's RAY and SPOTCHECK lines read back, the rock choice, the inside check."""
# The kit reads its settings once, at import: give it a throw-away config (state in a temp folder) before anything imports it.
import atexit, json as _json, os as _os, shutil as _shutil, tempfile as _tempfile
_CFG = _tempfile.mkdtemp(prefix='dskit-test-'); atexit.register(_shutil.rmtree, _CFG, True)
with open(_os.path.join(_CFG, 'dskit.json'), 'w') as _f: _json.dump(dict(state=_os.path.join(_CFG, 'state')), _f)
for _k in ('DSKIT_STATE', 'DSKIT_SESSION', 'DSKIT_LIVE_LOCK'): _os.environ.pop(_k, None)
_os.environ['DSKIT_CONFIG'] = _os.path.join(_CFG, 'dskit.json')
import sys
import unittest
from pathlib import Path
from unittest.mock import patch

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import obstacles_smoke as ob

# The mod's own lines (groundz.cpp rayRow, spotcheck.cpp row), as its unit tests print them.
RAYS = ('RAY 0 layer 8 hits 3 first 2.00 0.00 1.00 dist 2.00 hitlayer 1 kind 0x3bddcc0\n'
        'RAY 1 layer 8 hits 0 clear\n'
        'RAY 2 failed the ground query did not run\n'
        'RAY 3 layer 79 hits 1 first 5.00 1.00 101.00 dist 5.10 hitlayer ? kind ?\n'
        'RAY end 4\n')
SPOT = ('SPOTCHECK 0.00 0.00 100.00 verdict inside above 1.50 support 1 closed 0/0 roof -1.00 nudged 0.00 0.75 100.00 moved 0.75 '
        'after clear tried 8 why inside a body whose top is 1.50 m over the point\nSPOTCHECK end 1\n')


def expect_mutant_caught(test, body):
    with test.assertRaises(AssertionError):
        body()


class Lines(unittest.TestCase):
    def test_rays(self):
        r = ob.parse_rays(RAYS)
        self.assertEqual(r[0]['dist'], 2.0); self.assertEqual(r[0]['hitlayer'], '1'); self.assertEqual(r[0]['kind'], '0x3bddcc0')
        self.assertEqual(r[1], dict(layer=8, hits=0)); self.assertNotIn(2, r)
        self.assertEqual(r[3]['hitlayer'], '?'); self.assertEqual(r[3]['first'], [5.0, 1.0, 101.0])

    def test_spots(self):
        (s,) = ob.parse_spots(SPOT)
        self.assertEqual((s['verdict'], s['after'], s['moved'], s['nudged']), ('inside', 'clear', 0.75, [0.0, 0.75, 100.0]))
        self.assertTrue(s['support']); self.assertTrue(s['why'].startswith('inside a body'))

    def test_rays_text_layer(self):
        self.assertEqual(ob.rays_text([(1, 2, 3, 4, 5, 6), (1, 2, 3, 4, 5, 6, 79)]), '1.00 2.00 3.00 4.00 5.00 6.00;1.00 2.00 3.00 4.00 5.00 6.00 79')


class Obstacle(unittest.TestCase):
    def test_the_nearest_hit_far_enough(self):
        fan = [(0.0, 'r0', dict(first=[0, 9, 101], dist=9.0)), (10.0, 'r1', dict(first=[1, 5, 101], dist=5.0)),
               (20.0, 'r2', dict(first=[2, 2, 101], dist=2.0)), (30.0, 'r3', dict(layer=8, hits=0))]
        self.assertEqual(ob.obstacle_from(fan)[:2], (10.0, 'r1'))   # 2 m: too near to walk at
        self.assertIsNone(ob.obstacle_from([(30.0, 'r3', dict(layer=8, hits=0))]))


class Inside(unittest.TestCase):
    def spot(self, verdict='inside', after='clear', moved=1.0, z=100.0):
        return dict(verdict=verdict, after=after, moved=moved, nudged=[1.0, 2.0, z])

    def test_nudged_to_a_place_our_rays_confirm(self):
        good = dict(ground=100.1, head_hit=False)
        self.assertTrue(ob.inside_ok(self.spot(), good))
        self.assertTrue(ob.inside_ok(self.spot(verdict='underground'), good))
        self.assertFalse(ob.inside_ok(self.spot(verdict='clear'), good))
        self.assertFalse(ob.inside_ok(self.spot(after='inside'), good))
        self.assertFalse(ob.inside_ok(self.spot(moved=0), good))
        self.assertFalse(ob.inside_ok(self.spot(moved=5.0), good))
        self.assertFalse(ob.inside_ok(self.spot(), dict(ground=101.0, head_hit=False)))   # floating or sunk
        self.assertFalse(ob.inside_ok(self.spot(), dict(ground=100.0, head_hit=True)))    # a roof over the head
        self.assertFalse(ob.inside_ok(self.spot(), None))

    def test_mutant_the_mods_word_alone(self):
        with patch.object(ob, 'inside_ok', lambda spot, stand: bool(spot) and spot['after'] == 'clear' and spot['moved'] > 0):
            expect_mutant_caught(self, self.test_nudged_to_a_place_our_rays_confirm)


class OffLine(unittest.TestCase):
    def test_left_right_and_on(self):
        self.assertAlmostEqual(ob.off_line((0, 0), (10, 0), (5, 2)), 2.0)
        self.assertAlmostEqual(ob.off_line((0, 0), (10, 0), (5, -3)), -3.0)
        self.assertAlmostEqual(ob.off_line((0, 0), (10, 0), (7, 0)), 0.0)


class Plan(unittest.TestCase):
    def test_dry_plan_names_every_check(self):
        p = ob.plan()
        for k in ('obstacle_found', 'ray_stops_at_obstacle', 'spot_inside', 'spot_under', 'spot_feet', 'walk_resolved'):
            self.assertIn(k, p['pass_requires'])
        self.assertIn('smoke obstacles', (KIT / 'smoke-areas.txt').read_text())


if __name__ == '__main__':
    unittest.main()
