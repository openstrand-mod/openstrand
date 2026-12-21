"""Offline coverage for the smoothness smoke: its plan and registration, the reader's counting on made-up runs, and the judge on those runs and
on what the two builds really gave (2026-12-21: the bodies moved by the tick alone, and in every frame). No game."""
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
import smooth_rules as rules  # noqa: E402
import smooth_read as reader  # noqa: E402
import feature_smoke  # noqa: E402

SMOKE = KIT / 'smooth_smoke.py'
NAMES = ['sam', 'body', 'own_pack', 'pack_copy', 'case_0', 'other', 'other_pack', 'other_case_0']


def samples(fps=60, seconds=4, speed=4., tick=False, own_shown=False, case_stuck=False, other_tick=False, inside=0.):
    """Rows as smooth_read takes them: 10 looks a frame; TICK: the body goes where Sam is only every 3rd frame (the old build)."""
    rows, held, other_held = [], 0., 0.
    for f in range(int(fps * seconds)):
        x = f * speed / fps
        if not tick or f % 3 == 0: held = x
        if not other_tick or f % 3 == 0: other_held = x
        for look in range(10):
            body = held if look >= 3 else (held if tick else max(0., x - speed / fps))   # moved a little after Sam, within the frame
            low = 60. if f < inside * fps * seconds else 0.
            places = dict(sam=(x, 0., 0.), body=(body, 0., -low), own_pack=(x, 0., 1.1), pack_copy=(body, 0., 1.1), case_0=(0. if case_stuck else body, 0., 1.4),
                          other=(other_held, 9., 0.), other_pack=(other_held, 9., 1.1), other_case_0=(other_held, 9., 1.4),
                          sam_pose=(f,), body_pose=(held,), other_pose=(other_held,))
            rows.append((places, look < 3 or (own_shown and f % 3 != 0)))
    return rows


def answer(**kw):
    return reader.summary(samples(**kw), NAMES, kw.get('seconds', 4))


class Judge(unittest.TestCase):
    def test_every_frame_passes(self):
        for fps in (45, 60, 144):
            s = answer(fps=fps)
            self.assertEqual((rules.judge(s), rules.judge_other(s)), ([], []), fps)

    def test_tick_only_fails(self):
        wrong = rules.judge(answer(tick=True))
        for name in ('body', 'pack_copy', 'case_0', 'body_pose'):
            self.assertTrue(any(w.startswith(name + ' moves') and 'jerks' in w for w in wrong), (name, wrong))
        self.assertEqual(rules.judge_other(answer(tick=True)), [])

    def test_the_other_player_is_judged_alone(self):
        s = answer(other_tick=True)
        self.assertEqual(rules.judge(s), [])
        self.assertEqual(sum('jerks' in w for w in rules.judge_other(s)), 4)

    def test_a_second_backpack_fails(self):
        self.assertTrue(any("own backpack" in w for w in rules.judge(answer(own_shown=True))))

    def test_a_fallen_sam_is_not_judged(self):
        # live 2026-12-21 (sm9): s1's Sam stumbled under his load: his own backpack 0.43 m from him (p10 0.32, p90 1.13) in his game, and
        # 0.39 m from his body on the other screen, where the body moved in fewer frames. Neither jerk nor pass: one more sample.
        s = answer()
        s['away']['own_pack'] = dict(median=.4261, p90=1.1277, p10=.3235)
        self.assertTrue(any(w.startswith('he fell or stumbled') for w in rules.judge(s)))
        o = answer(other_tick=True)
        o['other']['away']['other_pack'] = dict(median=.389, p90=1.1434, p10=.3337)
        self.assertEqual([w for w in rules.judge_other(o) if 'jerks' in w], [])
        self.assertTrue(any(w.startswith('the other player fell or stumbled') for w in rules.judge_other(o)))
        upright = answer()
        self.assertFalse(rules.fell(upright['away'], 'own_pack') or rules.fell(upright['other']['away'], 'other_pack'))

    def test_a_short_stumble_is_not_judged(self):
        # live 2026-12-22 (rel044b): plain Sam stumbled for part of the run: his own backpack p10 0.39 m (median 1.08) in his own game,
        # and 0.52 m on the other screen, where every part still moved in every frame but swung 0.67 m. One more sample, not a fail.
        s = answer()
        s['away']['own_pack'] = dict(median=1.0848, p90=1.1827, p10=.3909)
        self.assertTrue(rules.fell(s['away'], 'own_pack'))
        o = answer()
        o['other']['away']['other_pack'] = dict(median=1.1037, p90=1.198, p10=.5245)
        self.assertTrue(any(w.startswith('the other player fell or stumbled') for w in rules.judge_other(o)))
        o['other']['away']['other_pack'] = dict(median=1.1037, p90=1.198, p10=.9735)
        self.assertFalse(rules.fell(o['other']['away'], 'other_pack'))

    def test_a_case_left_behind_fails(self):
        self.assertTrue(any(w.startswith('case_0') for w in rules.judge(answer(case_stuck=True))))

    def test_an_unreadable_or_fought_over_place_fails(self):
        bad = answer()
        bad['away']['case_0'] = dict(median=float('nan'), p90=float('nan'), p10=1.7)
        self.assertTrue(any('no readable place' in w for w in rules.judge(bad)))
        bad = answer()
        bad['moves']['case_0'] = 2993.2
        self.assertTrue(any('to and fro' in w for w in rules.judge(bad)))

    def test_a_case_let_go_is_left_out_and_only_that(self):
        s = answer()
        s['away']['case_0'] = dict(median=float('nan'), p90=float('nan'), p10=1.7)
        self.assertEqual(rules.let_go(s, ['10'], ['10']), [])
        self.assertTrue(rules.judge(s))
        self.assertEqual(rules.let_go(s, ['10'], []), ['case_0'])
        self.assertEqual(rules.judge(s), [])

    def test_what_cannot_tell_never_passes(self):
        slow, still = answer(fps=20, tick=True), answer(speed=0.)
        for judge in (rules.judge, rules.judge_other):
            self.assertTrue(any('too slow to tell' in w for w in judge(slow)))
            self.assertTrue(judge(still))
        self.assertTrue(any('stood in' in w for w in rules.judge(answer(inside=.9))))
        self.assertEqual(rules.judge(answer(inside=.3)), [])   # the camera inside the body for a while: judged on the rest
        self.assertTrue(rules.judge_other({'moves': {}}))

    def test_a_part_that_is_missing_fails(self):
        rows = [({k: v for k, v in p.items() if k not in ('pack_copy', 'other_pack')}, shown) for p, shown in samples()]
        s = reader.summary(rows, [n for n in NAMES if n not in ('pack_copy', 'other_pack')], 4)
        self.assertTrue(any('no backpack' in w for w in rules.judge(s)))
        self.assertTrue(any('no backpack' in w for w in rules.judge_other(s)))
        rows = [({k: v for k, v in p.items() if not k.endswith('_pose')}, shown) for p, shown in samples()]
        s = reader.summary(rows, NAMES, 4)
        self.assertTrue(any('pose was not read' in w for w in rules.judge(s)))
        self.assertTrue(any('pose was not read' in w for w in rules.judge_other(s)))

    def test_the_two_builds_as_measured(self):
        """Live numbers, 2026-12-21: the build the testers had, and the one with the bodies moved in every frame."""
        def live(sam, body, pack, own, pose, sam_pose):
            away = dict(body=dict(median=0., p90=.06, p10=0.), pack_copy=dict(median=1.13, p90=1.2, p10=1.05), sam=dict(median=0., p90=0., p10=0.))
            return dict(moves=dict(sam=sam, body=body, own_pack=sam, pack_copy=pack, sam_pose=sam_pose, body_pose=pose), away=away, speed=3.4, step=.057,
                        standing=1., own_pack_frames=own)
        # the whole character: its place and its limbs (the pose) moved with the tick alone
        for before in (live(83.8, 16.0, 16.0, .64, 18.5, 165.), live(65.5, 15.8, 15.8, .58, 27.5, 130.)):
            self.assertEqual(sum('jerks' in w for w in rules.judge(before)), 3)
        for after in (live(91., 91., 91., 0., 96., 180.), live(63., 63., 63., 0., 67., 126.)):
            self.assertEqual(rules.judge(after), [])


class Log(unittest.TestCase):
    def test_rows(self):
        log = ('SELFVIEW CHARACTER spawned fragile for player 0 in 812 ms (entity 0xaa1)\nCHARACTER spawned deadman for player 202 in 900 ms (entity 0xbb2)\n'
               'SELFVIEW CHARACTER spawned fragile for player 0 in 3 ms (entity 0xaa3)\nSTACK player 18446744073709551615 meshes 10 20\nSTACK player 202 meshes 30\n')
        self.assertEqual(rules.cases(log + 'STACK player 202 meshes\n', 202), [])
        self.assertEqual((rules.body(log), rules.other(log, 202), rules.other(log, 201)), ('aa3', 'bb2', None))
        self.assertEqual((rules.cases(log), rules.cases(log, 202), rules.cases(log, 201)), (['10', '20'], ['30'], []))

    def test_the_mod_writes_them(self):
        mod = KIT.parents[2] / 'mod'
        self.assertIn('"STACK meshes"', (mod / 'cargo_stack.cpp').read_text())
        self.assertIn('SelfGearKey=~uint64_t(0)', re.sub(r'\s', '', (mod / 'chargear.h').read_text()).replace('constexpruint64_t', ''))


class Plan(unittest.TestCase):
    def test_plan(self):
        env = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_'))}
        out = subprocess.run([sys.executable, '-B', str(SMOKE), 'example', '--dry'], env=env, capture_output=True, text=True, timeout=20)
        self.assertEqual(out.returncode, 0, out.stderr)
        plan = json.loads(out.stdout)
        self.assertEqual(plan['feature'], 'smooth')
        for key in ('self_character', 'my_character', 'others_carry'):
            self.assertIn(key, plan['config_keys'])

    def test_registered_and_run_before_every_push(self):
        table = (KIT / 'dskit').read_text()
        self.assertIn('[smooth]="smooth_smoke.py 9sm"', table)
        self.assertIn(' smooth ', re.search(r'FEATURE_SMOKES="([^"]*)"', table).group(1))
        self.assertRegex(table, r'names=\([^)]*\bsmooth\b[^)]*\)')
        self.assertEqual(feature_smoke.FEATURES['smooth'][0], 'self_character')


if __name__ == '__main__':
    unittest.main()
