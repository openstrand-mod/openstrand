"""Offline coverage for kit/enemypose.py (pose comparison of one enemy between two copies' mod logs): synthetic logs for
identical poses, a delayed copy, unrelated poses, MTP_ joints, the window and the line prefix, and mutants each must catch."""
import json
import math
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import enemypose as ep  # noqa: E402

NAMES = ['JNT_Root', 'JNT_Arm', 'MTP_Face', 'JNT_Still']
KEY = 0x8000e6c4d8000


def quat(theta):
    return f'0.000 0.000 {math.sin(theta / 2):.3f} {math.cos(theta / 2):.3f}'


def pose(t_ms, phase=0.0, mtp_off=0.0, key=KEY, role='mine', prefix=''):
    s = t_ms / 1000.0
    th = lambda j: 0.8 * math.sin(2 * math.pi * s / 2.4 + j + phase)
    qs = [quat(th(0)), quat(th(1)), quat(th(2) + mtp_off), quat(0.0)]
    return f'{prefix}ENEMYPOSE key 0x{key:x} {role} t {t_ms} joints 4 q ' + ' '.join(qs)


def bind(role, key=KEY):
    return f'ENEMYBIND key 0x{key:x} {role} entity 0x1000 joints 4: ' + ' '.join(f'{i}={n}' for i, n in enumerate(NAMES)) + ' | components 1: image+10'


def logs(delay=0, step=100, end=6000, puppet_phase=0.0, mtp_off=0.0, puppet_key=KEY, prefix=False):
    a, p = [bind('mine')], [bind('puppet', puppet_key)]
    for t in range(1000, end, step):
        pre = f'{t} {t + 5000} abcd ' if prefix else ''
        a.append(pose(t, role='mine', prefix=pre))
        p.append(pose(t - delay, phase=puppet_phase, mtp_off=mtp_off, key=puppet_key, role='puppet', prefix=pre).replace(f' t {t - delay} ', f' t {t} '))
    return '\n'.join(a) + '\n', '\n'.join(p) + '\n'


def member(result, key=KEY):
    return result['members'][hex(ep.member_key(key))]


class Compare(unittest.TestCase):
    def test_identical_poses_are_near_zero(self):
        m = member(ep.compare(*logs()))
        self.assertLess(m['mean'], 0.5); self.assertLess(m['p90'], 0.5); self.assertEqual(m['best_lag_ms'], 0)
        self.assertEqual(m['joints_compared'], 2)

    def test_a_puppet_copying_100_ms_late_has_best_lag_100(self):
        for step in (100, 200):   # 200 ms lines are interpolated, so a finer lag still shows
            with self.subTest(step=step):
                m = member(ep.compare(*logs(delay=100, step=step)))
                self.assertEqual(m['best_lag_ms'], 100)
                self.assertLess(m['median'], 2.0)
                self.assertGreater(m['mean_by_lag']['0'], 5 * m['median'] + 1)

    def test_unrelated_poses_are_large(self):
        m = member(ep.compare(*logs(puppet_phase=2.0)))
        self.assertGreater(m['median'], 15)
        self.assertEqual(len(m['worst_joints']), 2)
        self.assertEqual({w['joint'] for w in m['worst_joints']}, {'JNT_Root', 'JNT_Arm'})

    def test_mtp_joints_and_still_joints_are_left_out(self):
        m = member(ep.compare(*logs(mtp_off=2.5)))       # the MTP_ joint is far off, nothing else is
        self.assertLess(m['mean'], 0.5)
        self.assertNotIn('MTP_Face', {w['joint'] for w in m['worst_joints']})
        self.assertNotIn('JNT_Still', {w['joint'] for w in m['worst_joints']})

    def test_the_epoch_bits_of_the_key_are_cleared(self):
        m = ep.compare(*logs(puppet_key=KEY | (3 << 40)))
        self.assertEqual(list(m['members']), [hex(KEY)]); self.assertLess(m['members'][hex(KEY)]['mean'], 0.5)

    def test_the_window_bounds_the_puppet_samples(self):
        a, p = logs()
        full = member(ep.compare(a, p))['samples']
        part = member(ep.compare(a, p, 2000, 3000))
        self.assertEqual(part['samples'], 11); self.assertGreater(full, 40)
        self.assertEqual(ep.compare(a, p, 9000, 9500)['members'], {})

    def test_the_lab_line_prefix_is_stripped_and_wall_clock_can_be_used(self):
        a, p = logs(prefix=True)
        self.assertLess(member(ep.compare(a, p))['mean'], 0.5)
        w = member(ep.compare(a, p, 7000, 8000, clock='wall'))        # wall = t + 5000
        self.assertEqual(w['samples'], 11)

    def test_bad_quaternions_are_skipped(self):
        a, p = logs()
        p = p.replace('0.000 0.000 0.000 1.000', '0.000 0.000 0.000 5.000')   # the still joint (not compared anyway)
        self.assertLess(member(ep.compare(a, p))['mean'], 0.5)
        self.assertIsNone(ep.unit([0, 0, 0, 5.0])); self.assertIsNone(ep.unit([0, 0, 0, 0.1])); self.assertIsNotNone(ep.unit([0, 0, 0, 1.4]))
        self.assertAlmostEqual(ep.angle([0, 0, 0, 1], [0, 0, 1, 0]), 180.0, 3)
        self.assertAlmostEqual(ep.angle([0, 0, 0, 1], [0, 0, 0, -1]), 0.0, 3)

    def test_cli_prints_json(self):
        a, p = logs(delay=100)
        with tempfile.TemporaryDirectory() as d:
            Path(d, 'a.log').write_text(a); Path(d, 'p.log').write_text(p)
            r = subprocess.run([sys.executable, '-I', str(KIT / 'enemypose.py'), str(Path(d, 'a.log')), str(Path(d, 'p.log')), '--from', '1500', '--to', '5000',
                                '--lag-max', '300'], capture_output=True, text=True, timeout=30)
        self.assertEqual(r.returncode, 0, r.stderr)
        out = json.loads(r.stdout)
        self.assertEqual(out['lag_max_ms'], 300); self.assertEqual(out['window'], [1500, 5000])
        self.assertEqual(next(iter(out['members'].values()))['best_lag_ms'], 100)


def kept_all_joints(lines, names):
    return list(range(max((len(q) for _, q in lines), default=0)))


def no_window(auth, puppet, t_from=None, t_to=None, lag_max=ep.LAG_MAX, clock='t', _real=ep.compare):
    return _real(auth, puppet, None, None, lag_max, clock)


class Mutants(unittest.TestCase):
    """Each broken tool must fail the check it stands for."""
    def test_every_joint_compared_is_caught(self):          # the MTP_ and still joints count: identical-but-MTP-off no longer near 0
        with mock.patch.object(ep, 'moving_joints', kept_all_joints):
            self.assertGreater(member(ep.compare(*logs(mtp_off=2.5)))['mean'], 5)

    def test_no_interpolation_is_caught(self):
        real = ep.bracket
        nearest_only = lambda times, want: (lambda r: (r[0] if r[2] < .5 else r[1],) * 2 + (0.0,) if r else None)(real(times, want))
        with mock.patch.object(ep, 'bracket', nearest_only):
            m = member(ep.compare(*logs(delay=100, step=200)))
            self.assertGreater(m['median'], 5)

    def test_ignoring_the_window_is_caught(self):
        a, p = logs()
        with mock.patch.object(ep, 'compare', no_window):
            self.assertNotEqual(member(ep.compare(a, p, 2000, 3000))['samples'], 11)

    def test_an_angle_without_abs_is_caught(self):
        with mock.patch.object(ep, 'angle', lambda a, b: math.degrees(2 * math.acos(max(-1.0, min(1.0, sum(x * y for x, y in zip(a, b))))))):
            self.assertGreater(ep.angle([0, 0, 0, 1], [0, 0, 0, -1]), 90)

    def test_the_epoch_kept_in_the_key_is_caught(self):
        with mock.patch.object(ep, 'member_key', lambda k: k):
            self.assertEqual(ep.compare(*logs(puppet_key=KEY | (3 << 40)))['members'], {})


if __name__ == '__main__':
    unittest.main()
