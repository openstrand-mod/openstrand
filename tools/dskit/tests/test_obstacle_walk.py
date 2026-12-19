"""Game-free tests of kit/obstacle_walk.py: the ray lines, the blocked rule, heading choice, the stuck detector and the
Walker, in a fake 2D world (rocks and walls, a ray caster answering RAY lines, a porter that moves while W is held)."""
# The kit reads its settings once, at import: give it a throw-away config (state in a temp folder) before anything imports it.
import atexit, json as _json, os as _os, shutil as _shutil, tempfile as _tempfile
_CFG = _tempfile.mkdtemp(prefix='dskit-test-'); atexit.register(_shutil.rmtree, _CFG, True)
with open(_os.path.join(_CFG, 'dskit.json'), 'w') as _f: _json.dump(dict(state=_os.path.join(_CFG, 'state')), _f)
for _k in ('DSKIT_STATE', 'DSKIT_SESSION', 'DSKIT_LIVE_LOCK'): _os.environ.pop(_k, None)
_os.environ['DSKIT_CONFIG'] = _os.path.join(_CFG, 'dskit.json')
import json
import math
import sys
import unittest
from pathlib import Path
from unittest.mock import patch

DS = Path(__file__).resolve().parents[1]
KIT = DS / 'kit'
sys.path.insert(0, str(KIT))
import obstacle_walk as ow


def expect_mutant_caught(test, body):
    with test.assertRaises(AssertionError):
        body()


# ---------------------------------------------------------------- the fake world

class Box:
    """A wall piece (x0, y0, x1, y1) between heights `bottom` and `top`; hidden ones are invisible to rays."""
    def __init__(self, x0, y0, x1, y1, bottom=0.0, top=3.0, hidden=False):
        self.x0, self.y0, self.x1, self.y1, self.bottom, self.top, self.hidden = x0, y0, x1, y1, bottom, top, hidden

    def contains(self, x, y, pad):
        return self.x0 - pad < x < self.x1 + pad and self.y0 - pad < y < self.y1 + pad

    def hit(self, p, q):
        """Fraction of the segment p -> q where it enters the box (slab method), or None."""
        lo, hi = 0.0, 1.0
        for a, b, mn, mx in ((p[0], q[0], self.x0, self.x1), (p[1], q[1], self.y0, self.y1)):
            d = b - a
            if abs(d) < 1e-9:
                if not mn <= a <= mx: return None
                continue
            t1, t2 = sorted(((mn - a) / d, (mx - a) / d)); lo, hi = max(lo, t1), min(hi, t2)
            if lo > hi: return None
        return lo


class Rock(Box):
    """A round rock: a circle (cx, cy, r)."""
    def __init__(self, cx, cy, r, **kw):
        super().__init__(cx - r, cy - r, cx + r, cy + r, **kw); self.cx, self.cy, self.r = cx, cy, r

    def contains(self, x, y, pad):
        return math.hypot(x - self.cx, y - self.cy) < self.r + pad

    def hit(self, p, q):
        dx, dy = q[0] - p[0], q[1] - p[1]; fx, fy = p[0] - self.cx, p[1] - self.cy
        a = dx * dx + dy * dy; b = 2 * (fx * dx + fy * dy); c = fx * fx + fy * fy - self.r ** 2
        if c <= 0: return 0.0
        disc = b * b - 4 * a * c
        if disc < 0 or a == 0: return None
        t = (-b - math.sqrt(disc)) / (2 * a)
        return t if 0 <= t <= 1 else None


class World:
    SPEED = 1.5   # m/s
    BODY = 0.4

    def __init__(self, obstacles, start=(0.0, 0.0), yaw=0.0, rays_work=True):
        self.obstacles, self.x, self.y, self.yaw = obstacles, start[0], start[1], yaw
        self.t = 0.0; self.rays_work = rays_work
        self.pushes = 0       # W legs (or steps back) in which a move was refused by an obstacle
        self.ray_calls = 0; self.held_ms = 0; self.turned = []

    # clock
    def clock(self): return self.t
    def sleep(self, s): self.t += s

    # the porter
    def position(self): return (self.x, self.y, 0.0, self.yaw)
    def turn_to(self, yaw): self.yaw = yaw % 360.0; self.turned.append(round(yaw)); self.t += 0.8

    def _move(self, ms, sign):
        dx, dy = ow.unit(self.yaw); steps = max(1, int(ms / 100)); blocked = False
        for _ in range(steps):
            nx, ny = self.x + sign * dx * self.SPEED * 0.1, self.y + sign * dy * self.SPEED * 0.1
            if any(o.contains(nx, ny, self.BODY) for o in self.obstacles): blocked = True; continue
            self.x, self.y = nx, ny
        self.pushes += blocked; self.t += ms / 1000 + 0.3
    def hold_w(self, ms): self.held_ms += ms; self._move(ms, 1)
    def back(self, ms): self._move(ms, -1)

    # the ray verb, as the mod's log lines
    def ray_lines(self, rays):
        lines = []
        for i, (x1, y1, z1, x2, y2, z2) in enumerate(rays):
            best = None
            for o in self.obstacles:
                if o.hidden or not o.bottom <= z1 <= o.top: continue
                f = o.hit((x1, y1), (x2, y2))
                if f is not None and (best is None or f < best): best = f
            length = math.hypot(x2 - x1, y2 - y1)
            if best is None: lines.append(f'RAY {i} layer 0x1 hits 0 clear')
            else:
                lines.append(f'RAY {i} layer 0x1 hits 1 first {x1 + (x2 - x1) * best:.2f} {y1 + (y2 - y1) * best:.2f} {z1:.2f} '
                             f'dist {best * length:.2f} hitlayer 0x1 kind 0x10')
        return lines + [f'RAY end {len(rays)}']

    def rays(self, batch):
        self.ray_calls += 1; self.t += 0.3
        if not self.rays_work: return None
        return ow.ray_results(ow.parse_ray_lines('\n'.join(self.ray_lines(batch))), len(batch))

    def walker(self, **kw):
        return ow.Walker(self.position, self.rays, self.turn_to, self.hold_w, self.back, self.clock, self.sleep, **kw)


def u_wall():
    """A U of walls open to the south: sides x -6..-5 and 5..6, base y 10..11, wide enough to walk into."""
    return [Box(-6, 0, -5, 11), Box(5, 0, 6, 11), Box(-6, 10, 6, 11)]


def hit(dist): return dict(status='hit', dist=dist)
CLEAR = dict(status='clear')


# ---------------------------------------------------------------- tests

class RayLines(unittest.TestCase):
    def test_hit_clear_failed_refused_and_end(self):
        text = '\n'.join(['12:00 RAY 0 layer 0x1 hits 2 first 1.50 2.50 3.25 dist 2.75 hitlayer 0x20 kind 0x7F',
                          'RAY 1 layer 0x1 hits 0 clear', 'RAY 2 failed bad layer', 'RAY end 3'])
        p = ow.parse_ray_lines(text)
        self.assertEqual(p['end'], 3); self.assertIsNone(p['refused'])
        r = p['results']
        self.assertEqual((r[0]['status'], r[0]['dist'], r[0]['first'], r[0]['hitlayer'], r[0]['kind'], r[0]['hits']),
                         ('hit', 2.75, [1.5, 2.5, 3.25], '0x20', '0x7F', 2))
        self.assertEqual(r[1]['status'], 'clear')
        self.assertEqual((r[2]['status'], r[2]['why']), ('failed', 'bad layer'))
        self.assertEqual(ow.parse_ray_lines('RAY refused: no walking layer')['refused'], 'no walking layer')

    def test_extra_trailing_fields_and_garbage_are_tolerated(self):
        text = 'RAY 0 layer 1 hits 1 first 1 2 3 dist 4.5 hitlayer 2 kind 0x3 extra 9 more\nnot a ray line\nRAY 1 layer 1 hits 0 clear and more\nRAY end 2 done'
        p = ow.parse_ray_lines(text)
        self.assertEqual((p['results'][0]['dist'], p['results'][1]['status'], p['end']), (4.5, 'clear', 2))
        self.assertEqual(ow.parse_ray_lines('RAY 0 layer 1 hits 1 first x y z dist q')['results'][0]['status'], 'failed')

    def test_missing_answers_are_failed_in_ray_order(self):
        res = ow.ray_results(ow.parse_ray_lines('RAY 1 layer 1 hits 0 clear\nRAY end 3'), 3)
        self.assertEqual([r['status'] for r in res], ['failed', 'clear', 'failed'])

    def test_a_refusal_or_silence_is_unavailable(self):
        t = [0.0]; log = ['']
        def run(answer):
            log[0] = ''
            def send(text):
                log[0] += answer
            return ow.ask_rays([(0, 0, 1, 0, 3, 1)], send, lambda: log[0], lambda s: t.__setitem__(0, t[0] + s), lambda: t[0])
        self.assertIsNone(run('RAY refused: not now\n'))
        self.assertIsNone(run(''))
        self.assertEqual(run('RAY 0 layer 1 hits 0 clear\nRAY end 1\n')[0]['status'], 'clear')

    def test_the_ray_text(self):
        self.assertEqual(ow.format_rays([(1, 2, 3, 4, 5, 6), (0, 0, 0.5, 0, 3, 0.5)], layer='0x10'),
                         '1.00 2.00 3.00 4.00 5.00 6.00 0x10;0.00 0.00 0.50 0.00 3.00 0.50 0x10')
        with self.assertRaises(ValueError): ow.format_rays([(0,) * 6] * 65)
        rays = ow.forward_rays((10, 20, 5), 90)   # east
        self.assertEqual([round(r[2], 2) for r in rays], [5.5, 6.0, 6.7, 6.0, 6.0])
        self.assertEqual([round(v, 2) for v in rays[0][3:]], [13.0, 20.0, 5.5])
        self.assertEqual([round(r[1], 2) for r in rays[3:]], [20.4, 19.6])   # left (north of an eastward heading), then right


class BlockedRule(unittest.TestCase):
    def test_waist_or_head_hit_within_the_probe_blocks(self):
        self.assertEqual(ow.heading_state(CLEAR, hit(2.0), CLEAR), 'blocked')
        self.assertEqual(ow.heading_state(CLEAR, CLEAR, hit(2.9)), 'blocked')
        self.assertEqual(ow.heading_state(CLEAR, CLEAR, CLEAR), 'clear')

    def test_a_gentle_slope_is_not_blocked_by_the_knee_ray_alone(self):
        self.assertEqual(ow.heading_state(hit(2.4), CLEAR, CLEAR), 'clear')
        self.assertEqual(ow.heading_state(hit(2.9), CLEAR, CLEAR), 'clear')
        self.assertEqual(ow.heading_state(hit(0.8), CLEAR, CLEAR), 'blocked')   # a step in front is

    def test_failed_rays_are_unknown_not_blocked(self):
        failed = dict(status='failed', why='x')
        self.assertEqual(ow.heading_state(failed, failed, failed), 'unknown')
        self.assertEqual(ow.heading_state(failed, CLEAR, failed), 'clear')

    def test_mutant_head_ray_ignored_is_caught(self):
        real = ow.heading_state
        with patch.object(ow, 'heading_state', lambda knee, waist, head, *sides, **kw: real(knee, waist, CLEAR, *sides, **kw)):
            expect_mutant_caught(self, self.test_waist_or_head_hit_within_the_probe_blocks)

    def test_mutant_knee_blocks_at_any_distance_is_caught(self):
        real = ow.heading_state
        with patch.object(ow, 'heading_state', lambda k, w, h, *sides, length=3.0, knee_near=3.0: real(k, w, h, *sides, length=length, knee_near=3.0)):
            expect_mutant_caught(self, self.test_a_gentle_slope_is_not_blocked_by_the_knee_ray_alone)


class Headings(unittest.TestCase):
    def test_order_straight_then_by_deviation_then_the_preferred_side(self):
        self.assertEqual(ow.candidate_headings(0, 1), [0, 30, 330, 60, 300, 90, 270])
        self.assertEqual(ow.candidate_headings(0, -1), [0, 330, 30, 300, 60, 270, 90])
        self.assertEqual(ow.candidate_headings(350, 1)[:3], [350, 20, 320])

    def test_choice_takes_the_first_not_blocked_and_none_when_all_are(self):
        c = ow.candidate_headings(0, 1)
        self.assertEqual(ow.choose_heading(c, ['clear'] * 7), 0)
        self.assertEqual(ow.choose_heading(c, ['blocked', 'blocked', 'clear'] + ['blocked'] * 4), 330)
        self.assertEqual(ow.choose_heading(c, ['blocked', 'unknown'] + ['clear'] * 5), 30)
        self.assertIsNone(ow.choose_heading(c, ['blocked'] * 7))
        self.assertEqual(ow.choose_heading(c, ['clear'] * 7, avoid=[0, 30]), 330)   # near a stuck heading: skipped

    def test_mutant_only_straight_is_caught(self):
        with patch.object(ow, 'candidate_headings', lambda bearing, prefer=1, offsets=ow.OFFSETS: [bearing % 360.0]):
            expect_mutant_caught(self, self.test_order_straight_then_by_deviation_then_the_preferred_side)
            expect_mutant_caught(self, WalkerTests('test_a_walk_around_a_rock_arrives_without_pushing').run_it)

    def test_mutant_side_preference_ignored_is_caught(self):
        real = ow.candidate_headings
        with patch.object(ow, 'candidate_headings', lambda bearing, prefer=1, offsets=ow.OFFSETS: real(bearing, 1, offsets)):
            expect_mutant_caught(self, self.test_order_straight_then_by_deviation_then_the_preferred_side)


class Stuck(unittest.TestCase):
    def feed(self, d, points, held=True):
        for t, x, y in points: d.add(t, x, y, held)

    def test_moving_is_not_stuck(self):
        d = ow.StuckDetector(); self.feed(d, [(0, 0, 0), (1, 1.5, 0), (2, 3, 0), (3, 4.5, 0)])
        self.assertFalse(d.stuck())

    def test_pushing_without_progress_is_stuck_after_the_window(self):
        d = ow.StuckDetector(); self.feed(d, [(0, 5, 5), (1, 5.05, 5), (1.9, 5.1, 5.02)])
        self.assertFalse(d.stuck())   # under 2 s of samples
        d.add(2.1, 5.1, 5.0); self.assertTrue(d.stuck())
        self.feed(d, [(3, 8, 5)]); self.assertFalse(d.stuck())   # then it moves

    def test_standing_still_without_w_is_not_stuck(self):
        d = ow.StuckDetector(); self.feed(d, [(t, 5, 5) for t in range(10)], held=False)
        self.assertFalse(d.stuck())
        self.feed(d, [(10, 5, 5)]); self.feed(d, [(t, 5, 5) for t in range(11, 14)], held=False); self.assertFalse(d.stuck())

    def test_mutant_never_fires_is_caught(self):
        with patch.object(ow.StuckDetector, 'stuck', lambda self: False):
            expect_mutant_caught(self, self.test_pushing_without_progress_is_stuck_after_the_window)

    def test_mutant_ignores_that_w_is_not_held_is_caught(self):
        real = ow.StuckDetector.add
        with patch.object(ow.StuckDetector, 'add', lambda self, t, x, y, held=True: real(self, t, x, y, True)):
            expect_mutant_caught(self, self.test_standing_still_without_w_is_not_stuck)


class WalkerTests(unittest.TestCase):
    def run_it(self): getattr(self, 'test_a_walk_around_a_rock_arrives_without_pushing')()

    def test_a_clear_walk_arrives(self):
        w = World([]); r = w.walker().walk((0, 12))
        self.assertEqual((r['result'], r['probes']), ('arrived', 'ok'))
        self.assertLess(r['distance'], 1.2); self.assertEqual(w.pushes, 0)

    def test_a_walk_around_a_rock_arrives_without_pushing(self):
        w = World([Rock(0, 10, 2.0)]); r = w.walker().walk((0, 22))
        self.assertEqual(r['result'], 'arrived', r)
        self.assertEqual(w.pushes, 0)                      # the probes steered round it: W never met the rock
        self.assertTrue(any(abs(ow.wrap(h)) > 1 for h in w.turned))
        self.assertEqual(r['evidence']['stuck_events'], 0)

    def test_the_side_the_target_is_on_is_tried_first(self):
        for yaw, first in ((-20.0, 30), (20.0, 330)):   # facing left of north the target is on the right: +30 first
            w = World([Rock(0, 5, 2.0)], yaw=yaw)
            w.walker().walk((0, 20), budget_s=6)
            self.assertEqual(w.turned[0] % 360 > 180, first > 180)

    def test_a_wall_probes_cannot_see_is_left_by_the_stuck_check(self):
        w = World([Box(-1, 8, 1, 9, hidden=True)]); r = w.walker().walk((0, 20))
        self.assertEqual(r['result'], 'arrived', r)
        self.assertGreaterEqual(r['evidence']['stuck_events'], 1)
        self.assertLess(w.held_ms, 40000)

    def test_a_head_high_beam_is_seen_by_the_head_ray(self):
        w = World([Box(-1, 8, 1, 9, bottom=1.4, top=2.5)], start=(0, 6.0)); w.walker().walk((0, 20), max_legs=1)
        self.assertGreater(abs(ow.wrap(w.turned[0])), 1)   # the first leg already turns away: only the head ray sees it
        self.assertEqual(w.pushes, 0)

    def test_a_dead_end_reports_stuck_with_evidence_before_the_budget(self):
        w = World(u_wall(), start=(0, -3)); r = w.walker().walk((0, 20), budget_s=300)
        self.assertEqual(r['result'], 'stuck', r)
        self.assertLess(w.t, 300)
        ev = r['evidence']
        self.assertTrue(ev['positions'] and ev['headings'] and ev['probes'])
        self.assertLess(r['at'][1], 10)                      # never through the base

    def test_without_rays_the_stuck_check_alone_walks_round_a_rock(self):
        w = World([Rock(0, 10, 2.0)], rays_work=False); r = w.walker().walk((0, 22))
        self.assertEqual((r['result'], r['probes']), ('arrived', 'unavailable'), r)
        self.assertGreaterEqual(r['evidence']['stuck_events'], 1)

    def test_a_ray_error_is_the_same_as_unavailable(self):
        w = World([]); w.rays = lambda batch: (_ for _ in ()).throw(RuntimeError('ds.py failed'))
        r = w.walker().walk((0, 8))
        self.assertEqual((r['result'], r['probes']), ('arrived', 'unavailable'))

    def test_no_position_and_timeout(self):
        w = World([]); w.position = lambda: None
        self.assertEqual(w.walker().walk((0, 10))['result'], 'no_position')
        w = World([]); self.assertEqual(w.walker().walk((0, 100), budget_s=5)['result'], 'timeout')

    def test_a_walker_that_cannot_turn_stops_at_a_rock(self):
        w = World([Rock(0, 10, 2.0)]); k = ow.Walker(w.position, w.rays, None, w.hold_w, w.back, w.clock, w.sleep)
        r = k.walk((0, 22), budget_s=200)
        self.assertEqual((r['result'], w.pushes), ('stuck', 0), r)

    def test_line_walks_probes_and_stops_on_stuck(self):
        w = World([Rock(0, 8, 1.5)]); k = ow.Walker(w.position, w.rays, None, w.hold_w, w.back, w.clock, w.sleep)
        r = k.line(0, 9000, leg_ms=1500)
        self.assertEqual((r['result'], w.pushes), ('blocked', 0)); self.assertTrue(r['legs'])
        w = World([Rock(0, 8, 1.5, hidden=True)]); k = ow.Walker(w.position, w.rays, None, w.hold_w, w.back, w.clock, w.sleep)
        self.assertEqual(k.line(0, 20000, leg_ms=1500)['result'], 'stuck')
        w = World([]); k = ow.Walker(w.position, w.rays, None, w.hold_w, w.back, w.clock, w.sleep)
        self.assertEqual(k.line(0, 3000, leg_ms=1500)['result'], 'done')

    def test_mutant_a_walker_that_keeps_pushing_w_is_caught(self):
        class Never(ow.StuckDetector):
            def stuck(self): return False
        with patch.object(ow, 'StuckDetector', Never), patch.object(ow, 'MAX_BOXED', 10 ** 9), patch.object(ow, 'NO_GAIN_LEGS', 10 ** 9):
            expect_mutant_caught(self, self.test_a_dead_end_reports_stuck_with_evidence_before_the_budget)
            expect_mutant_caught(self, self.test_a_wall_probes_cannot_see_is_left_by_the_stuck_check)

    def test_mutant_a_stuck_leg_is_not_avoided_is_caught(self):
        with patch.object(ow, 'AVOID_DEG', 0.0):
            expect_mutant_caught(self, self.test_a_wall_probes_cannot_see_is_left_by_the_stuck_check)

    def test_mutant_head_ray_ignored_in_the_walk_is_caught(self):
        real = ow.heading_state
        with patch.object(ow, 'heading_state', lambda k, w, h, *sides, **kw: real(k, w, CLEAR, *sides, **kw)):
            expect_mutant_caught(self, self.test_a_head_high_beam_is_seen_by_the_head_ray)


class CameraWorld(World):
    """As the game: a look turns the camera only; the body (what position() shows) comes round to it over 0.6 s of W, and
    a step back faces it away from the camera. TRUE_GAIN mouse units turn the camera one degree."""
    TRUE_GAIN = 18.0

    def __init__(self, *a, **kw):
        super().__init__(*a, **kw); self.camera = self.yaw; self.looks = []

    def look(self, units): self.camera = (self.camera + units / self.TRUE_GAIN) % 360.0; self.looks.append(units); self.t += 0.5

    def hold_w(self, ms):
        left = ms
        while left > 0:
            step = min(100, left); err = ow.wrap(self.camera - self.yaw)
            self.yaw = (self.yaw + err * min(1.0, step / max(step, 600 - (ms - left)))) % 360.0
            self._move(step, 1); self.t -= 0.3; left -= step
        self.t += 0.3; self.held_ms += ms

    def back(self, ms):
        self.yaw = (self.camera + 180.0) % 360.0; self._move(ms, 1)

    def walker(self, turner=None, **kw):
        t = self.turner = (turner or ow.Turner)(self.position, self.look, self.hold_w, self.back)
        return ow.Walker(self.position, self.rays, t.turn_to, t.hold_w, t.back, self.clock, self.sleep, **kw)


class LooksAgainStanding(ow.Turner):
    """The old way: up to three looks, each measured on the body of a standing porter."""
    def turn_to(self, heading):
        for _ in range(3):
            err = ow.wrap(heading - self.position()[3])
            if abs(err) <= self.NEAR_DEG: return
            self.look(int(10.0 * err))


class TrustsTheBodyAfterABackStep(ow.Turner):
    def back(self, ms):
        self._back(ms); self.leg = None; self.camera = self.position()[3]


class TurnerTests(unittest.TestCase):
    WALKS = [((0, 0), 0.0, (9, 3)), ((0, 0), 180.0, (0, 12)), ((0, 0), 90.0, (-8, -6))]

    def arrive(self, turner=None):
        for start, yaw, to in self.WALKS:
            w = CameraWorld([], start=start, yaw=yaw); r = w.walker(turner).walk(to, 0.9, budget_s=60)
            self.assertEqual(r['result'], 'arrived', (to, r)); self.assertLessEqual(r['legs'], 11)
            self.assertLessEqual(len(w.looks), r['legs'])   # each look is a slow round trip to a real copy: the old way took 21 to 30 a walk

    def test_walks_with_turns_arrive(self): self.arrive()

    def test_mutant_looking_again_while_standing_is_caught(self):
        expect_mutant_caught(self, lambda: self.arrive(LooksAgainStanding))

    def test_one_look_a_leg_and_the_gain_is_learned(self):
        w = CameraWorld([], yaw=180.0); r = w.walker().walk((6, 14), 0.9, budget_s=60)
        self.assertEqual(r['result'], 'arrived', r); self.assertLessEqual(len(w.looks), r['legs'])
        self.assertLess(abs(w.turner.gain - w.TRUE_GAIN), 1.5)

    def after_a_back_step(self, turner=None):
        w = CameraWorld([], yaw=0.0); w.walker(turner); t = w.turner
        t.turn_to(0.0); t.hold_w(900); t.back(700); t.turn_to(0.0)   # the camera still looks north: nothing to turn
        self.assertEqual(w.looks, [])

    def test_a_back_step_does_not_move_the_camera(self): self.after_a_back_step()

    def test_mutant_the_body_trusted_after_a_back_step_is_caught(self):
        expect_mutant_caught(self, lambda: self.after_a_back_step(TrustsTheBodyAfterABackStep))

    def test_a_short_or_blocked_leg_teaches_nothing(self):
        w = CameraWorld([], yaw=0.0); w.walker(); t = w.turner
        t.turn_to(90.0); t.hold_w(250); gain = t.gain; t.turn_to(90.0)
        self.assertEqual((t.gain, len(w.looks)), (gain, 1))
        w = CameraWorld([Box(-9, 0.5, 9, 3), Box(0.5, -9, 3, 9)], yaw=0.0); w.walker(); t = w.turner
        t.turn_to(90.0); t.hold_w(900); gain = t.gain; t.turn_to(90.0)
        self.assertEqual((t.gain, len(w.looks)), (gain, 1))

    def test_round_an_unseen_wall_with_the_camera_apart_from_the_body(self):
        w = CameraWorld([Box(-1, 8, 1, 9, hidden=True)], yaw=0.0); r = w.walker().walk((0, 20), budget_s=120)
        self.assertEqual(r['result'], 'arrived', r)


class Poses(unittest.TestCase):
    def test_the_newest_local_pose_in_game_axes(self):
        lines = [json.dumps(dict(local=dict(available=True, x=1.0, y=7.0, z=2.0, yaw_deg=90.0))),
                 json.dumps(dict(anim='x')), 'not json', json.dumps(dict(local=dict(available=False)))]
        self.assertEqual(ow.pose_from_lines(lines), (1.0, 2.0, 7.0, 90.0))   # x, y := z, height := y
        self.assertIsNone(ow.pose_from_lines(['{}']))


if __name__ == '__main__':
    unittest.main()
