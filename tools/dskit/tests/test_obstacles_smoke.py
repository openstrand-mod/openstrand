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


class Rock(unittest.TestCase):
    D = [2 + 0.5 * i for i in range(30)]

    def profile(self, bumps):
        h = [100.0 + 0.05 * d for d in self.D]   # a gentle rise
        for lo, hi, up in bumps:
            h = [v + up if lo <= d < hi else v for d, v in zip(self.D, h)]
        return h

    def test_a_rock_on_a_slope(self):
        r = ob.rock_in_profile(self.D, self.profile([(6.0, 8.0, 1.8)]))
        self.assertIsNotNone(r); self.assertAlmostEqual(r['face'], 5.75, 1); self.assertGreaterEqual(r['top'] - r['before'], 1.3)

    def test_a_terrace_or_a_low_bump_is_no_rock(self):
        self.assertIsNone(ob.rock_in_profile(self.D, self.profile([(6.0, 99.0, 2.0)])))   # up and never down: a terrace
        self.assertIsNone(ob.rock_in_profile(self.D, self.profile([(6.0, 8.0, 0.8)])))    # knee high
        self.assertIsNone(ob.rock_in_profile(self.D, [None] * len(self.D)))

    def test_mutant_terraces_count(self):
        def no_way_down(dists, heights):
            for i in range(2, len(dists)):
                if None not in (heights[i], heights[i - 2]) and heights[i] - heights[i - 2] >= ob.ROCK_TALL_M:
                    return dict(face=dists[i], before=heights[i - 2], top=heights[i], back=dists[i])
            return None
        with patch.object(ob, 'rock_in_profile', no_way_down):
            expect_mutant_caught(self, self.test_a_terrace_or_a_low_bump_is_no_rock)


class Inside(unittest.TestCase):
    def spot(self, nudged, verdict='inside', after='clear', moved=1.0):
        return dict(verdict=verdict, after=after, moved=moved, nudged=nudged)

    def test_nudged_out_of_the_rock(self):
        # the rock spans 5..7 m along heading 0 (north) from the start
        self.assertTrue(ob.inside_ok(self.spot([1.0, 6.0, 100]), 5, 7, (0, 0), 0))     # beside it
        self.assertTrue(ob.inside_ok(self.spot([0.0, 4.5, 100]), 5, 7, (0, 0), 0))     # in front of it
        self.assertFalse(ob.inside_ok(self.spot([0.0, 6.0, 100]), 5, 7, (0, 0), 0))    # still in it
        self.assertFalse(ob.inside_ok(self.spot([1.0, 6.0, 100], verdict='clear'), 5, 7, (0, 0), 0))
        self.assertFalse(ob.inside_ok(self.spot([1.0, 6.0, 100], after='inside'), 5, 7, (0, 0), 0))
        self.assertFalse(ob.inside_ok(self.spot([5.0, 6.0, 100], moved=5.0), 5, 7, (0, 0), 0))

    def test_mutant_any_nudge_passes(self):
        with patch.object(ob, 'inside_ok', lambda spot, *a: bool(spot) and spot['moved'] > 0):
            expect_mutant_caught(self, self.test_nudged_out_of_the_rock)


class Plan(unittest.TestCase):
    def test_dry_plan_names_every_check(self):
        p = ob.plan()
        for k in ('rock_found', 'ray_stops_at_rock', 'spot_inside', 'spot_under', 'spot_feet', 'walk_resolved'):
            self.assertIn(k, p['pass_requires'])
        self.assertIn('smoke obstacles', (KIT / 'smoke-areas.txt').read_text())


if __name__ == '__main__':
    unittest.main()
