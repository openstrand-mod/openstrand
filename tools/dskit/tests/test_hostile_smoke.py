"""Offline coverage for the hostile smoke (hostile mode live: the shove, the battery drain, the result's score, a job's
own rules): its parts, its plan, the readers of the mod's JOB lines and the judgements of gauges, scores and the board."""
import ast
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import types
import unittest
import smoketestenv  # noqa: F401  (a temporary DSKIT_CONFIG, before any kit module)
from unittest.mock import patch

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import feature_smoke  # noqa: E402

SMOKE = KIT / 'hostile_smoke.py'
SOURCE = SMOKE.read_text()


def helpers():
    """The smoke's game-free head (everything before its entry() call), run on its own: importing the script would
    start the live scenario."""
    tree = ast.parse(SOURCE)
    stop = next(i for i, n in enumerate(tree.body) if isinstance(n, ast.Expr) and isinstance(n.value, ast.Call)
                and getattr(n.value.func, 'id', '') == 'entry')
    scope = {'__name__': 'hostile_head'}
    exec(compile(ast.Module(tree.body[1:stop], []), str(SMOKE), 'exec'), scope)
    return type('Head', (), {k: staticmethod(v) if callable(v) else v for k, v in scope.items() if not k.startswith('__')})


H = helpers()


def run(*args, **extra):
    env = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_', 'HOSTILE_')) and k not in ('W', 'T', 'EV')}
    env.update(extra)
    return subprocess.run([sys.executable, '-B', str(SMOKE), *args], env=env, capture_output=True, text=True, timeout=10)


class Parts(unittest.TestCase):
    def test_default_is_every_part_and_the_shove_always_runs(self):
        self.assertEqual(H.parts({}), ('shove', 'battery', 'score', 'rules'))
        self.assertEqual(H.parts({'HOSTILE_PARTS': 'all'}), H.PARTS)
        self.assertEqual(H.parts({'HOSTILE_PARTS': 'shove'}), ('shove',))
        self.assertEqual(H.parts({'HOSTILE_PARTS': 'score,battery'}), ('shove', 'battery', 'score'))
        self.assertEqual(H.parts({'HOSTILE_PARTS': 'rules'}), ('shove', 'rules'))
        with self.assertRaisesRegex(ValueError, 'unknown part drain'):
            H.parts({'HOSTILE_PARTS': 'shove drain'})

    def test_the_server_job_and_the_hits_follow_the_parts(self):
        self.assertFalse(H.served(('shove',)))
        self.assertFalse(H.served(('shove', 'rules')))
        self.assertTrue(H.served(('shove', 'battery')) and H.served(('shove', 'score')))
        self.assertEqual((H.hits(('shove',)), H.hits(('shove', 'score')), H.hits(H.PARTS)), (1, 1, 2))
        self.assertEqual(H.PVP, {'actions': ['shove', 'battery'], 'friendly_fire': False})

    def test_plan_names_the_parts_and_shove_alone_is_the_file_job(self):
        plan = json.loads(run('x', '--dry').stdout)
        self.assertEqual((plan['parts'], plan['hits_expected'], plan['pvp']), (list(H.PARTS), 2, H.PVP))
        self.assertIn('published by s0', plan['job'])
        alone = json.loads(run('x', '--dry', HOSTILE_PARTS='shove').stdout)
        self.assertEqual((alone['parts'], alone['hits_expected'], alone['pvp'], alone['job']), (['shove'], 1, None, 'a file in both copies'))
        self.assertIn('unknown part nope', json.loads(run('x', '--dry', HOSTILE_PARTS='nope').stdout)['parts_error'])

    def test_plan_has_every_new_check_the_job_token_keys_and_the_standard_ending(self):
        plan = feature_smoke.plan('hostile', SOURCE)
        for name in ('both_loaded_hostile', 'running_together', 'shove_landed_on_s1', 'stamina_drained_to_floor_at_most', 'shover_told',
                     'second_shove_refused', 'alive',
                     'server_policy_read_both', 'job_published_with_pvp_rules', 'both_fetched_by_token',
                     'battery_asked', 'battery_sent_at_s1', 'battery_landed_on_s1', 'battery_dropped_40pct_of_max_floor_20pct',
                     'stamina_unchanged_by_battery', 'battery_in_immunity_refused', 'battery_unchanged_by_refused',
                     'walked_to_finish', 'both_finished', 'score_logged_both', 'score_attacker_landed_all_taken_0',
                     'score_victim_landed_0_taken_all', 'score_ms_present_both', 'attacker_told_result_hits',
                     'board_rows_carry_score', 'board_score_ms_is_row_ms', 'mod_board_score_logged'):
            self.assertIn(repr(name), plan['assertions'])
        self.assertTrue({'hostile', 'jobs', 'job_actions', 'job_token', 'online_server', 'relay_mode'} <= set(plan['config_keys']))
        self.assertEqual(sum("'puppet.job', 'battery'" in c for c in plan['commands']), 3)   # lands, refused, not sent
        self.assertIn('restore ep1', plan['ending'])
        self.assertIn('stop recorded games', plan['ending'])

    def test_new_parts_are_gated_and_a_failed_run_keeps_the_last_lines_before_the_ending(self):
        tree = ast.parse(SOURCE)
        scenario = [n for n in tree.body if isinstance(n, ast.Try)][-1]
        gates = [ast.unparse(n.test) for n in ast.walk(scenario) if isinstance(n, ast.If)]
        for gate in ("'battery' in PART", "'score' in PART", "'rules' in PART", 'SERVED'):
            self.assertIn(gate, gates)
        # Everything a part adds sits under its gate: the top level of the scenario sends no battery drain and no board.
        top = '\n'.join(ast.unparse(n) for n in scenario.body if not isinstance(n, ast.If))
        for word in ("'battery'", "'board'", "'publish'", "'fetch'", 'job-board'):
            self.assertNotIn(word, top)
        final = [ast.unparse(n) for n in scenario.finalbody]
        self.assertIn('last_lines', final[0]); self.assertIn('not g.ok', final[0])
        self.assertIn('runtime.cleanup(mods, originals, check)', final[1])
        self.assertIn('g.finish()', final[2])
        # The token is asked only for a server job, and the old switches are still cleared first.
        configure = next(n for n in tree.body if isinstance(n, ast.FunctionDef) and n.name == 'configure')
        self.assertEqual(ast.unparse(configure.body[-1].test), 'SERVED')
        self.assertIn("'/coop/job-token'", ast.unparse(configure.body[-1]))


class Lines(unittest.TestCase):
    ATTACKER = ('JOB hostile battery asked\nJOB hostile battery 1234562 at Visiting Sam\nJOB hostile shove 1234561 at Visiting Sam\n'
                'JOB published 0a1b2c3d4e5f v1 digest 00112233445566778899aabbccddeeff\n'
                'JOB result finished 41200 ms\n'
                'JOB hostile score {"hits_landed":2,"hits_taken":0,"boss_damage_milli":0,"boss_total_milli":0,"boss_share_bp":null,"ms":41200}\r\n'
                'JOB board 1: "Host Sam" 41200 ms track-only hostile\n'
                'JOB board score {"boss_damage_milli":0,"boss_share_bp":null,"boss_total_milli":0,"hits_landed":2,"hits_taken":0,"ms":41200}\n')
    VICTIM = ('JOB hostile shove from Host Sam landed: stamina 100 -> 60\nJOB hostile shove from Host Sam refused: shoved a moment ago\n'
              'JOB hostile battery from Host Sam landed: battery 1000 -> 600\n'
              'JOB hostile battery from Host Sam refused: shoved a moment ago\n')

    def test_the_attackers_lines(self):
        self.assertEqual(H.battery_sent(self.ATTACKER, 'Visiting Sam'), 1234562)
        self.assertIsNone(H.battery_sent(self.ATTACKER, 'Visiting'))          # the whole name
        self.assertIsNone(H.battery_sent('JOB hostile shove 7 at Visiting Sam\n', 'Visiting Sam'))
        self.assertEqual(H.published(self.ATTACKER), dict(id='0a1b2c3d4e5f', version=1, digest='00112233445566778899aabbccddeeff'))
        self.assertIsNone(H.published('JOB server publish asked\n'))
        self.assertEqual(H.result(self.ATTACKER), dict(state='finished', ms=41200))
        self.assertIsNone(H.result('JOB state running -> finished\n'))

    def test_the_victims_lines_keep_the_actions_apart(self):
        self.assertEqual(H.battery_landed(self.VICTIM, 'Host Sam'), [1000, 600])
        self.assertIsNone(H.battery_landed('JOB hostile shove from Host Sam landed: stamina 100 -> 60\n', 'Host Sam'))
        self.assertIsNone(H.battery_landed(self.VICTIM, 'Visiting Sam'))
        self.assertEqual(H.refusal(self.VICTIM, 'battery', 'Host Sam'), 'shoved a moment ago')
        self.assertIsNone(H.refusal('JOB hostile shove from Host Sam refused: shoved a moment ago\n', 'battery', 'Host Sam'))
        self.assertIsNone(H.refusal('JOB hostile battery from Host Sam not applied: no gauge\n', 'battery', 'Host Sam'))

    def test_scores_are_read_as_json_from_each_line(self):
        s = H.score(self.ATTACKER)
        self.assertEqual((s['hits_landed'], s['hits_taken'], s['ms'], s['boss_share_bp']), (2, 0, 41200, None))
        self.assertEqual(H.score(self.ATTACKER, 'JOB board score ')['ms'], 41200)
        self.assertIsNone(H.score(self.VICTIM))
        self.assertIsNone(H.score('JOB hostile score {broken}\n'))
        self.assertTrue(H.score_ok(s, 2, 0) and H.has_ms(s))
        self.assertFalse(H.score_ok(s, 1, 0) or H.score_ok(s, 2, 1) or H.score_ok(None, 2, 0))
        for bad in (None, {}, {'ms': 0}, {'ms': '41200'}, {'ms': True}, {'ms': 1.5}):
            self.assertFalse(H.has_ms(bad), bad)

    def test_last_lines_are_the_job_and_hostile_lines_only(self):
        text = '\n'.join(['OTHERS near 1', *[f'JOB line {i}' for i in range(70)], 'HOSTILE x', 'RIDE goto done'])
        kept = H.last_lines(text)
        self.assertEqual((len(kept), kept[0], kept[-1]), (60, 'JOB line 11', 'HOSTILE x'))
        self.assertEqual(H.last_lines(''), [])


class Judged(unittest.TestCase):
    def test_drain_is_40_percent_of_the_maximum_with_a_floor_of_20(self):
        self.assertEqual((H.drain(1000, 1000), H.drain(500, 1000), H.drain(300, 1000)), (600, 200, 200))
        self.assertEqual((H.IMMUNE_S, H.SHOVE_EVERY_S, H.DRAIN_SHARE, H.FLOOR_SHARE), (10, 1.5, .4, .2))

    def test_battery_judged_from_the_line_and_the_games_gauge(self):
        self.assertTrue(H.battery_ok([1000, 600], [1000.0, 1000.0], [601.5, 1000.0]))
        self.assertTrue(H.battery_ok([500, 200], [500.0, 1000.0], [200.0, 1000.0]))          # the floor
        self.assertFalse(H.battery_ok([1000, 800], [1000.0, 1000.0], [800.0, 1000.0]))       # 20 % is not the drain
        self.assertFalse(H.battery_ok([1000, 0], [1000.0, 1000.0], [0.0, 1000.0]))           # under the floor
        self.assertFalse(H.battery_ok([1000, 600], [1000.0, 1000.0], [1000.0, 1000.0]))      # logged, the gauge not written
        self.assertFalse(H.battery_ok([600, 600], [600.0, 1000.0], [600.0, 1000.0]))
        self.assertFalse(H.battery_ok(None, [1000.0, 1000.0], [600.0, 1000.0]))
        self.assertTrue(H.battery_ok([1000, 600], None, None))                               # no reader: the line's drop
        self.assertFalse(H.battery_ok([600, 1000], None, None))
        self.assertTrue(H.battery_ok([1000, 600], None, [600.0, 1000.0]))                    # the maximum from either read

    def test_a_gauge_is_not_lower_within_one_percent(self):
        self.assertTrue(H.not_lower([60.0, 100.0], [60.0, 100.0]) and H.not_lower([60.0, 100.0], [72.0, 100.0]))
        self.assertTrue(H.not_lower([60.0, 100.0], [59.2, 100.0]))
        self.assertFalse(H.not_lower([60.0, 100.0], [20.0, 100.0]))                          # the drain took stamina
        self.assertFalse(H.not_lower(None, [60.0, 100.0]) or H.not_lower([60.0, 100.0], None) or H.not_lower([None, None], [60.0, 100.0]))

    def test_hops_are_no_teleport_and_pass_the_checkpoint_and_end_at_the_finish(self):
        for start in (8, 10):
            path = [start, *H.hops(start, 80)]
            self.assertEqual(path[-1], 80)
            self.assertTrue(all(0 < b - a <= H.HOP_M for a, b in zip(path, path[1:])), path)
            self.assertTrue(any(abs(m - 40) <= 4 for m in path), path)   # Ridge: radius 6, the second copy 2 m to the side
        self.assertLess(H.HOP_M, 25)                                      # route.h JumpMetres
        self.assertEqual(H.hops(8, 10), [10])

    def test_caption_is_the_line_that_ends_with_the_hits(self):
        self.assertEqual(H.caption_tail(2, 0), '| hits 2 landed / 0 taken | boss unknown')
        third = 'Hostile race - place 1 of 2 | hits 2 landed / 0 taken | boss unknown'
        self.assertTrue(H.caption_ok([dict(ending=False, text='Kit hostile - 0:41.20', lines=['Kit hostile - 0:41.20', 'Finished: track-only', third])], 2, 0))
        self.assertTrue(H.caption_ok([dict(ending=False, text='Kit hostile\nFinished\n' + third)], 2, 0))
        self.assertFalse(H.caption_ok([dict(ending=False, text='Kit hostile - 0:41.20', lines=['Kit hostile - 0:41.20'])], 2, 0))
        self.assertFalse(H.caption_ok([dict(text=third)], 1, 0) or H.caption_ok([], 2, 0) or H.caption_ok(['x'], 2, 0))
        self.assertFalse(H.caption_ok([dict(text=third + ' and more')], 2, 0))

    def test_board_rows_carry_each_copys_score_with_the_rows_time(self):
        row = lambda landed, taken, ms, score_ms=None: dict(place=1, name='x', ms=ms, verdict='track-only', mode='hostile',
            score=dict(hits_landed=landed, hits_taken=taken, boss_share_bp=None, ms=ms if score_ms is None else score_ms))
        self.assertEqual(H.board_ok([row(2, 0, 41200), row(0, 2, 43900)], 2), dict(carry=True, ms=True, scores=True))
        self.assertEqual(H.board_ok([row(0, 2, 43900), row(2, 0, 41200)], 2)['scores'], True)
        self.assertEqual(H.board_ok([row(2, 0, 41200, 41000), row(0, 2, 43900)], 2), dict(carry=True, ms=False, scores=True))
        self.assertEqual(H.board_ok([row(2, 0, 41200), row(0, 1, 43900)], 2)['scores'], False)
        self.assertEqual(H.board_ok([row(1, 0, 41200), row(0, 1, 43900)], 1), dict(carry=True, ms=True, scores=True))
        bare = dict(place=2, name='y', ms=43900, verdict='track-only', mode='hostile', score=None)
        self.assertEqual(H.board_ok([row(2, 0, 41200), bare], 2), dict(carry=False, ms=False, scores=False))
        self.assertEqual(H.board_ok([row(2, 0, 41200)], 2)['carry'], False)
        for nothing in (None, [], 'x'):
            self.assertEqual(H.board_ok(nothing, 2), dict(carry=False, ms=False, scores=False))


class Gunfire(unittest.TestCase):
    AIM = ("SHOTAIM re-aimed at 202 (the camera ray passes it at 2.60 m; the game's round met it at 14.65 m, 0.00 m apart): "
           "turned 6.3 deg onto the body\n"
           "SHOTAIM not along the camera at 202 (the camera ray passes it at 2.60 m; the game's round met it at 9.00 m, 1.20 m apart)\n"
           "SHOTAIM the game aimed nearer at 202 (the camera ray passes it at 6.00 m; the game's round met it at 3.00 m, 0.10 m apart)\n")

    def test_gunfire_is_opt_in_and_never_part_of_all(self):
        self.assertNotIn('gunfire', H.parts({}))
        self.assertNotIn('gunfire', H.parts({'HOSTILE_PARTS': 'all'}))
        self.assertEqual(H.parts({'HOSTILE_PARTS': 'gunfire'}), ('shove', 'gunfire'))
        self.assertEqual(H.parts({'HOSTILE_PARTS': 'score gunfire'}), ('shove', 'score', 'gunfire'))
        self.assertTrue(H.served(('shove', 'gunfire')))   # the mod's level is the server's rule, read from its policy (needs online_server)

    def test_the_aim_lines_are_read(self):
        rows = H.aim_lines(self.AIM)
        self.assertEqual([r['verdict'] for r in rows], ['re-aimed', 'not along the camera', 'the game aimed nearer'])
        self.assertEqual((rows[0]['target'], rows[0]['along'], rows[0]['meet'], rows[0]['gap'], rows[0]['degrees']), (202, 2.6, 14.65, 0.0, 6.3))
        self.assertIsNone(rows[1]['degrees'])
        seen = H.reaimed(self.AIM)
        self.assertEqual((len(seen['fixed']), len(seen['left'])), (1, 2))
        self.assertEqual(H.aim_lines('SHOTAIM garbage at x\n'), [])

    def test_a_too_big_line_carries_the_measured_turn(self):
        text = ("SHOTAIM too big a change at 202 (the camera ray passes it at 4.00 m; the game's round met it at 30.00 m, 0.10 m apart): "
                "the turn would be 31.2 deg, the limit 20.0 deg (hostile_aim_degrees)\n"
                "SHOTAIM too big a change at 202 (the camera ray passes it at 4.00 m; the game's round met it at 30.00 m, 0.10 m apart): the muzzle is at the body\n")
        rows = H.aim_lines(text)
        self.assertEqual([(r['verdict'], r['would_turn'], r['limit']) for r in rows], [('too big a change', 31.2, 20.0), ('too big a change', None, None)])

    def test_the_aim_state_is_the_last_line(self):
        self.assertIsNone(H.aim_state('nothing'))
        self.assertEqual(H.aim_state('SHOTAIM on: our rounds are aimed at the bodies of 1 rival(s) the camera ray passes within 0.3 m of\n'), 'on')
        self.assertEqual(H.aim_state('SHOTAIM on, but no camera read yet (the HUD\'s camera call)\n'), 'on, no camera')
        self.assertEqual(H.aim_state('SHOTAIM on: x\nSHOTAIM off\n'), 'off')

    def test_the_counters_and_the_victims_drop_count(self):
        line = ('SHOTS sent 4 heard 0 replayed 0 refused 0 dupes 0 rate-dropped 0; hits dropped 0, BT reactions 0, on our Sam dropped 3; '
                'aim re-aimed 2 not at a body 1 nearer 0 not along camera 4 too big 0 stale 5 no camera 6\n')
        self.assertEqual(H.aim_counts(line), dict(re_aimed=2, not_at_body=1, nearer=0, not_along_camera=4, too_big=0, stale=5, no_camera=6))
        self.assertEqual(H.SAM_DROPPED.findall(line), ['3'])
        self.assertIsNone(H.aim_counts('SHOTS sent 1 heard 0\n'))

    def test_round_blood_switch(self):
        # HOSTILE_ROUND_BLOOD: off when empty or 0, the rule's value 1..1000, anything else stops the run
        self.assertIsNone(H.round_blood_env(''))
        self.assertIsNone(H.round_blood_env('0'))
        self.assertEqual(H.round_blood_env(' 30 '), 30)
        self.assertEqual(H.round_blood_env('1000'), 1000)
        for bad in ('1001', '-5', 'x', '3.5'):
            with self.assertRaises(SystemExit): H.round_blood_env(bad)
        self.assertTrue(H.ROUND_BLOOD_LINE.search('HOSTILE round blood: 1000.0 -> 970.0 (rounds took 1)'))
        # the rule reaches the server only in a gunfire run with the switch, and then both blood checks are hard
        self.assertIn("f'hostile_round_blood={ROUND_BLOOD}'", SOURCE)
        self.assertIn("check('round_blood_line_s1'", SOURCE)
        self.assertIn("check('round_blood_lowered_s1'", SOURCE)

    def test_round_blood_held(self):
        lines = ['HOSTILE round blood: 1000.0 -> 970.0 (rounds took 30.0)', 'HOSTILE round blood: 880.0 -> 850.0 (rounds took 30.0)']
        self.assertTrue(H.round_blood_held(lines, 850.0))     # the live run: read 850 before and after
        self.assertFalse(H.round_blood_held(lines, 1000.0))   # the game set it back
        self.assertFalse(H.round_blood_held(lines, None))
        self.assertFalse(H.round_blood_held([], 850.0))
        self.assertFalse(H.round_blood_held(['HOSTILE round blood: 850.0 -> 850.0 (rounds took 0.0)'], 850.0))

    def test_round_blood_bad_value_stops_the_run(self):
        r = run('t', HOSTILE_PARTS='gunfire', HOSTILE_ROUND_BLOOD='2000')
        self.assertNotEqual(r.returncode, 0)
        self.assertIn('HOSTILE_ROUND_BLOOD must be 0..1000', r.stdout + r.stderr)

    def test_blood_is_read_and_compared(self):
        self.assertEqual(H.blood_of({'porter_blood': {'value': 4000}}), 4000.0)
        self.assertIsNone(H.blood_of({'porter_blood': {'value': True}}))
        self.assertIsNone(H.blood_of({}))
        self.assertTrue(H.blood_lowered(4000., 3950.))
        self.assertFalse(H.blood_lowered(4000., 4000.))
        self.assertFalse(H.blood_lowered(4000., 4100.))
        self.assertIsNone(H.blood_lowered(None, 3.))

    def test_the_target_is_on_the_line_of_fire(self):
        self.assertEqual(H.line_of_fire({'origin': [10., 20., 5.], 'dir': [0., 1., 0.]}), [10.0, 22.5, 5.0])
        with self.assertRaises(ValueError): H.line_of_fire({'origin': [0, 0, 0], 'dir': [0., 0., 1.]})

    def test_the_camera_line_and_the_body_on_its_ray(self):
        text = 'SHOTAIM camera none (x)\nSHOTAIM camera at 10.000 20.000 31.500 fwd 0.0000 1.0000 0.0000 frame 77\n'
        cam = H.aimcam(text)
        self.assertEqual(cam, dict(at=[10.0, 20.0, 31.5], fwd=[0.0, 1.0, 0.0], frame=77))
        self.assertIsNone(H.aimcam('SHOTAIM on, but no camera read yet\n'))
        self.assertEqual(H.on_camera_ray(cam, 4), [10.0, 24.0, 30.5])
        self.assertGreaterEqual(H.GUN_RAY_M, 7)   # the aiming camera is ~4 m behind the muzzle: a body 4 m along the ray stood at the muzzle (run 8)
        self.assertEqual(H.on_camera_ray(dict(at=[0, 0, 10], fwd=[0.6, 0.0, -0.8], frame=1), 5, up=0), [3.0, 0.0, 6.0])

    def test_the_first_burst_holds_aim_across_the_placement(self):
        pad = H.gun_aim_pad()
        self.assertEqual(pad[:3], ['key R 500', 'wait 2500', f'key RMB {H.GUN_HOLD_MS}'])
        self.assertEqual(pad[3], 'key RMB+LMB 1500')          # fires with RMB still held
        self.assertTrue(all('mouse' not in line for line in pad))   # the camera does not move
        self.assertEqual(H.gun_aim_pad(5000)[2], 'key RMB 5000')
        # the hold outlasts the camera read (up to 8 tries of 6 s is the worst case, a first read is ~1 s), the placement and the wait
        self.assertTrue(H.aim_pad_ok(H.GUN_HOLD_MS, 1000, 10000, 6000))
        self.assertFalse(H.aim_pad_ok(H.GUN_HOLD_MS, 1000, 25000, 6000))
        self.assertTrue(7 <= H.GUN_RAY_M <= 15)   # ~4 m behind the muzzle to the camera, then ~4 m beyond it
        cam = dict(at=[0.0, 0.0, 10.0], fwd=[0.0, 1.0, 0.0], frame=1)
        self.assertEqual(H.on_camera_ray(cam), [0.0, H.GUN_RAY_M, 10.0 - H.GUN_BODY_UP_M])
        # the ray passes the middle of an axis rooted there (root + 0.1 to root + 1.75 m)
        root = H.on_camera_ray(cam)
        self.assertTrue(root[2] + .1 <= 10.0 <= root[2] + 1.75)

    def test_the_start_zone_and_the_state_line(self):
        start = [100.0, 200.0, 50.0]
        out = H.out_of_zone(start, 4)
        self.assertEqual(out, [112.0, 200.0, 50.0])
        self.assertFalse(H.in_zone(out, start, 4))
        self.assertTrue(H.in_zone([103.0, 200.0, 50.0], start, 4))
        self.assertTrue(H.in_zone([104.0, 200.0, 99.0], start, 4))   # flat: the height does not count
        line = ('HOSTILE state: level full, opted in yes, hostile run yes, running yes, in world yes, down no, safe zone yes; '
                'aim off: inside the start or finish zone\nHOSTILE state: level full, opted in yes, hostile run yes, running yes, in world yes, '
                'down no, safe zone no; aim on\n')
        s = H.hostile_state(line)
        self.assertEqual((s['safe_zone'], s['aim'], s['why'], s['level']), (False, 'on', '', 'full'))
        self.assertEqual(H.hostile_state(line.splitlines()[0])['why'], 'inside the start or finish zone')
        self.assertIsNone(H.hostile_state('nothing'))

    def test_facing_east_and_the_target_outside_the_zone(self):
        east = H.facing(H.GUN_EAST_HEADING)
        self.assertEqual(east, [1.0, 0.0])
        self.assertEqual(H.facing(0), [0.0, 1.0])   # heading 0 is north, as collide_smoke reads the forward row
        start = [100.0, 200.0, 50.0]
        ok, why = H.target_clear([120.0, 200.0, 50.0], start, 4)
        self.assertTrue(ok and why == '')
        ok, why = H.target_clear([104.5, 200.0, 50.0], start, 4)   # outside the radius but inside the margin
        self.assertFalse(ok)
        self.assertIn('inside the start zone', why)
        self.assertIn('radius 4', why)
        self.assertFalse(H.target_clear([100.0, 203.0, 99.0], start, 4)[0])
        # s0 out of the zone and facing east: 4 m along the camera ray lands farther east, still clear
        out = H.out_of_zone(start, 4)
        cam = dict(at=[out[0], out[1], out[2] + 1.9], fwd=east + [0.0], frame=1)
        self.assertTrue(H.target_clear(H.on_camera_ray(cam), start, 4)[0])
        facing_west = dict(at=cam['at'], fwd=[-1.0, 0.0, 0.0], frame=1)   # the risk the heading removes
        self.assertFalse(H.target_clear(H.on_camera_ray(facing_west, 12), start, 4)[0])

    def test_a_stamina_fall_is_a_hit_and_a_recharge_is_not(self):
        self.assertEqual(H.stamina_hit([[180, 1000], [200, 1000], [272, 1000]]), 0.0)
        self.assertEqual(H.stamina_hit([[180, 1000], [200, 1000], [168, 1000], [190, 1000]]), 32.0)
        self.assertEqual(H.stamina_hit([[180, 1000], [177, 1000]]), 0.0)   # under the 4 of a read's noise
        self.assertEqual(H.stamina_hit([None, [1, 2], 'x', []]), 0.0)

    def test_the_near_miss_lines(self):
        text = ("SHOTAIM not at a body: the nearest is 202, its axis 1.25 m from the camera ray (the ray's nearest point to it is 4.10 m along; a body counts within 0.30 m)\n"
                "SHOTAIM not at a body: no body in the view (no rival drawn, or none between 1.00 and 120.00 m along the ray)\n")
        self.assertEqual(H.near_misses(text), [dict(target=202, miss=1.25, along=4.1)])
        self.assertEqual(H.aim_lines(text), [])   # not a verdict line of the others

    def test_the_plan_names_the_part(self):
        plan = json.loads(run('x', '--dry', HOSTILE_PARTS='gunfire').stdout)
        self.assertEqual(plan['parts'], ['shove', 'gunfire'])
        self.assertEqual(plan['pvp'], H.PVP)


class FakeGames:
    """The two copies, the mod's hostile glue and the server as the smoke sees them (GroupRun's surface): lines appear
    in each copy's log at once, the clock moves only when the smoke sleeps. MUTANT breaks one behaviour."""
    DIGEST = '00112233445566778899aabbccddeeff'; ID = '0a1b2c3d4e5f'

    def __init__(self, folder, mutant=''):
        self.mutant, self.now = mutant, 1000.0
        self.name, self.tag, self.port, self.key = 'hostile', 'fake', 47997, 'hostilefake'
        self.mods = [Path(folder) / f's{s}/mod/mod.json' for s in (0, 1)]
        for m in self.mods: m.parent.mkdir(parents=True)
        self.originals = ['{}', '{}']; self.report = dict(tag='fake'); self.ok = True
        self.logs = ['JOBS on\n', 'JOBS on\n']; self.configs = [None, None]; self.calls = []; self.http_calls = []
        self.places = [[1145.0, 295.0, 165.0], [1148.0, 295.0, 165.0]]
        self.jobs = [dict(on=False, state='idle'), dict(on=False, state='idle')]
        self.stamina, self.battery, self.immune = [100.0, 100.0], [1000.0, 1000.0], 0.0
        self.landed, self.taken, self.refused, self.board = 0, 0, 0, []
        self.runtime = types.SimpleNamespace(reader=self.reader, cleanup=lambda mods, originals, check: self.calls.append('cleanup'))

    def check(self, name, value):
        self.report[name] = bool(value); self.ok = self.ok and bool(value); return bool(value)

    def require(self, name, value):
        if not self.check(name, value): raise AssertionError(name)
        return value

    def say(self, slot, *lines): self.logs[slot] += ''.join(l + '\n' for l in lines)
    def log(self, slot): return self.logs[slot]
    def place(self, slot): return list(self.places[slot])
    def together(self): pass
    def status(self, slot): return dict(job=self.job(slot), others=dict(shown=1))

    def setup(self, configure, policy_sets=(), baseline=("ep3-28h",)):
        self.policy_sets = policy_sets
        for slot in (0, 1):
            c = {'job_token': 'stale'}; configure(c, slot); self.configs[slot] = c
            if 'job_token' in c: self.say(slot, 'JOBS server policy: publish everyone, actions up to boss, saves off, fallback off')

    def job(self, slot):
        j = dict(self.jobs[slot])
        if j.get('on'):
            mine, theirs = (self.landed, 0) if slot == 0 else (0, self.taken)
            j.update(field=2, place=1 + slot, score=dict(hits_landed=mine, hits_taken=theirs, ms=41200),
                     hostile=dict(landed_out=self.landed if slot == 0 else 0, hits_landed=self.taken if slot == 1 else 0,
                                  hits_refused=self.refused if slot == 1 else 0))
        return j

    def doc(self, slot, name):
        return json.loads((self.mods[slot].parent / 'jobs' / (name + '.dsjob.json')).read_text())

    def reader(self, slot, script, *args):
        if args == ('telop',):
            if self.jobs[slot].get('state') != 'finished': return [dict(ending=False, text='Kit hostile - 12 s', lines=['Kit hostile - 12 s'])]
            hits = f'{self.landed} landed / 0 taken' if slot == 0 else f'0 landed / {self.taken} taken'
            first = 'Kit hostile - 0:41.20'
            return [dict(ending=False, text=first, lines=[first, 'Finished: track-only', f'Hostile race - place {1 + slot} of 2 | hits {hits} | boss unknown'])]
        return dict(stamina=[self.stamina[slot], 100.0], blood=[100.0, 100.0], battery=[self.battery[slot], 1000.0])

    def goto(self, slot, x, y, z):
        self.places[slot] = [x, y, z]
        if self.jobs[slot].get('state') == 'running' and x >= self.start_x + 80 - 6:
            self.jobs[slot]['state'] = 'finished'; ms = 41200 + 2700 * slot
            mine, theirs = (self.landed, 0) if slot == 0 else (0, self.taken)
            score = dict(hits_landed=mine, hits_taken=theirs, boss_damage_milli=0, boss_total_milli=0, boss_share_bp=None, ms=ms)
            self.say(slot, f'JOB result finished {ms} ms', 'JOB hostile score ' + json.dumps(score, separators=(',', ':')),
                     'JOB state running -> finished', f'NOTICE Hostile result: {mine} hits landed, {theirs} taken.',
                     'JOB report: result sent', 'JOB verdict track-only place %d likes 0' % (1 + slot))
            if self.jobs[slot].get('id'):
                board_score = dict(score, ms=ms - 1) if self.mutant == 'board_ms' else score
                self.board.append(dict(place=1 + slot, name='x', ms=ms, verdict='track-only', mode='hostile', score=None if self.mutant == 'board_bare' else board_score))
        return True

    def hit(self, battery):
        action, gauge = ('battery', self.battery) if battery else ('shove', self.stamina)
        if battery and not (self.jobs[0].get('pvp') or {}).get('actions', []).count('battery'):
            return self.say(0, 'JOB hostile battery not sent: action disabled by this job')
        self.say(0, f'JOB hostile {action} asked', f'JOB hostile {action} {1792 + self.landed + self.refused} at Visiting Sam')
        if self.now < self.immune and self.mutant != 'stunlock':
            self.refused += 1
            return self.say(1, f'JOB hostile {action} from Host Sam refused: shoved a moment ago')
        if battery and self.mutant == 'battery_stamina': gauge = self.stamina
        before = gauge[1]; gauge[1] = max(.2 * (1000 if gauge is self.battery else 100), before - .4 * (1000 if gauge is self.battery else 100))
        shown = (before, gauge[1]) if self.mutant != 'battery_stamina' or not battery else (1000, 600)
        self.immune = self.now + 10; self.landed += 1; self.taken += 1
        self.say(1, f"JOB hostile {action} from Host Sam landed: {'battery' if battery else 'stamina'} {shown[0]:.0f} -> {shown[1]:.0f}")
        self.say(0, f"NOTICE Your {'battery drain' if battery else 'shove'} landed on Visiting Sam")

    def ds(self, slot, *args):
        self.calls.append((slot, *args))
        if args[0] == 'shot': return 'picture ' + args[1]
        if args[0] == 'alive': return 'True'
        if args[:2] != ('cmd', 'puppet.job'): raise AssertionError(args)
        words = args[2:]
        if words[0] == 'publish':
            self.published = self.doc(slot, words[1])
            self.say(slot, 'JOB server publish asked', f'JOB published {self.ID} v1 digest {self.DIGEST}')
        elif words[0] in ('fetch', 'load'):
            if words[0] == 'fetch':
                if words[1] != self.ID: return self.say(slot, 'JOB server fetch not asked: not a server job id')
                doc = self.published; self.say(slot, f'JOB fetched {self.ID} digest {self.DIGEST}')
            else: doc = self.doc(slot, words[1])
            self.start_x = doc['start']['at'][0]
            self.jobs[slot] = dict(on=True, state='ready', mode=words[2], team=0, pvp=doc.get('pvp'), id=self.ID if words[0] == 'fetch' else '')
            self.say(slot, f"JOB loaded {doc['name']} (hostile race, 1 stage)", 'JOB state loaded -> ready')
        elif words[0] == 'go':
            for s in (0, 1):
                self.jobs[s].update(state='running', team=77); self.say(s, 'JOB state ready -> held', 'JOB state held -> running')
        elif words[0] in ('shove', 'battery'): self.hit(words[0] == 'battery')
        elif words[0] == 'board':
            for i, row in enumerate(self.board):
                self.say(slot, f'JOB board {i + 1}: "x" {row["ms"]} ms track-only hostile')
                if row['score']: self.say(slot, 'JOB board score ' + json.dumps(row['score']))
        elif words[0] == 'abandon': pass
        elif words[0] == 'unload': self.jobs[slot] = dict(on=False, state='idle')
        else: raise AssertionError(words)
        return ''

    def http(self, method, path, body=None, token='', header='Authorization'):
        self.http_calls.append((method, path, body, token, header))
        if path == '/coop/job-token': return dict(token='token-' + body['player'])
        if path.startswith('/coop/job?id='): return dict(job=self.published, digest=self.DIGEST)
        if path == f'/coop/job-board?id={self.ID}&digest={self.DIGEST}': return dict(id=self.ID, digest=self.DIGEST, on=True, board=self.board)
        raise AssertionError(path)

    def finish(self):
        self.report['pass'] = self.ok; self.calls.append('finish'); return 0 if self.ok else 1


def play(parts=None, mutant=''):
    """The whole smoke against FakeGames (no game, no Windows, no session): the fake and the exit code."""
    with tempfile.TemporaryDirectory() as folder:
        games = FakeGames(folder, mutant)
        def sleep(seconds): games.now += max(0, seconds)
        modules = {'group_play_smoke': types.SimpleNamespace(GroupRun=lambda name, tag, port: games, until=lambda pred, seconds, step=.5: pred()),
                   'group_live': types.SimpleNamespace(Live=types.SimpleNamespace(http=lambda g, *a: g.http(*a)))}
        env = {k: v for k, v in os.environ.items() if k != 'HOSTILE_PARTS'}
        if parts is not None: env['HOSTILE_PARTS'] = parts
        with patch.dict(sys.modules, modules), patch.dict(os.environ, env, clear=True), patch.object(feature_smoke, 'entry', lambda *a, **k: None), \
             patch.object(sys, 'argv', ['hostile_smoke.py', 'fake']), patch('time.sleep', sleep), patch('time.monotonic', lambda: games.now):
            try: exec(compile(SOURCE, str(SMOKE), 'exec'), {'__name__': 'hostile_fake', '__file__': str(SMOKE)})
            except SystemExit as e: games.code = e.code
        games.files = sorted(str(f.relative_to(folder)) for f in Path(folder).rglob('*.dsjob.json'))
        return games


class Scenario(unittest.TestCase):
    NEW = ('server_policy_read_both', 'job_published_with_pvp_rules', 'both_fetched_by_token', 'battery_asked', 'battery_sent_at_s1',
           'battery_landed_on_s1', 'battery_dropped_40pct_of_max_floor_20pct', 'stamina_unchanged_by_battery',
           'battery_in_immunity_refused', 'battery_unchanged_by_refused', 'walked_to_finish', 'both_finished', 'score_logged_both',
           'score_attacker_landed_all_taken_0', 'score_victim_landed_0_taken_all', 'score_ms_present_both',
           'attacker_told_result_hits', 'board_rows_carry_score', 'board_score_ms_is_row_ms', 'mod_board_score_logged')

    def commands(self, games, slot=0):
        return [c[3] for c in games.calls if isinstance(c, tuple) and c[0] == slot and c[1:3] == ('cmd', 'puppet.job')]

    def test_every_part_passes_against_a_mod_that_behaves(self):
        g = play()
        self.assertEqual((g.code, g.report.get('error'), g.report['soft_failed']), (0, None, []))
        for name in self.NEW + ('shove_landed_on_s1', 'second_shove_refused', 'alive'):
            self.assertIs(g.report[name], True, name)
        self.assertEqual(g.report['parts'], ['shove', 'battery', 'score', 'rules'])
        self.assertEqual([s['step'] for s in g.report['steps']],
                         ['together', 'publish', 'load', 'go', 'apart', 'shove', 'once', 'battery', 'battery-immune', 'result', 'board', 'end', 'rules'])
        self.assertEqual(self.commands(g), ['publish', 'fetch', 'go', 'shove', 'shove', 'battery', 'battery', 'board', 'abandon', 'unload',
                                            'load', 'battery', 'unload'])
        self.assertEqual(self.commands(g, 1), ['fetch', 'abandon', 'unload'])
        self.assertEqual(g.policy_sets, ('hostile=on',))
        # The job is the server's: written to s0 alone with the rules, each copy with its own token and address.
        self.assertEqual(g.files, ['s0/mod/jobs/hostile.dsjob.json', 's0/mod/jobs/norules.dsjob.json'])
        self.assertEqual(g.report['job']['pvp'], H.PVP)
        self.assertEqual([c['job_token'] for c in g.configs], ['token-hostsam', 'token-visitsam'])
        self.assertEqual(g.configs[1]['online_server'], 'http://127.0.0.1:47997/hostilefake/k/visitsam/auth/ds')
        self.assertEqual(g.http_calls[0], ('POST', '/coop/job-token', {'player': 'hostsam', 'publish': True}, '', 'X-Coop-Job-Token'))
        steps = {s['step']: s for s in g.report['steps']}
        self.assertEqual((steps['battery']['line'], steps['battery']['battery_after'], steps['battery']['stamina_after']), ([1000, 600], [600.0, 1000.0], [60.0, 100.0]))
        self.assertEqual(steps['battery-immune']['refused'], 'shoved a moment ago')
        self.assertEqual([(x['hits_landed'], x['hits_taken']) for x in g.report['scores']], [(2, 0), (0, 2)])
        self.assertTrue(steps['result']['ok_caption'] and steps['rules']['ok_not_sent'])
        self.assertEqual(len(steps['board']['board']['board']), 2)
        self.assertNotIn('last_lines', g.report)
        self.assertEqual(g.calls[-2:], ['cleanup', 'finish'])

    def test_shove_alone_is_the_first_run_with_a_file_in_both_copies_and_no_server_call(self):
        g = play('shove')
        self.assertEqual((g.code, g.report.get('error'), g.report['soft_failed']), (0, None, []))
        self.assertEqual([s['step'] for s in g.report['steps']], ['together', 'load', 'go', 'apart', 'shove', 'once', 'end'])
        self.assertEqual(self.commands(g), ['load', 'go', 'shove', 'shove', 'abandon', 'unload'])
        self.assertEqual(self.commands(g, 1), ['load', 'abandon', 'unload'])
        self.assertEqual(g.files, ['s0/mod/jobs/hostile.dsjob.json', 's1/mod/jobs/hostile.dsjob.json'])
        self.assertNotIn('pvp', g.report['job'])
        self.assertEqual(g.http_calls, [])
        for c in g.configs:
            self.assertEqual(c, dict(jobs=True, job_actions='message', hostile=True))
        self.assertFalse(set(self.NEW) & set(g.report))

    def test_score_without_the_battery_expects_one_hit(self):
        g = play('score')
        self.assertEqual((g.code, g.report.get('error'), g.report['soft_failed']), (0, None, []))
        self.assertEqual([(x['hits_landed'], x['hits_taken']) for x in g.report['scores']], [(1, 0), (0, 1)])
        self.assertNotIn('battery_asked', g.report)
        self.assertEqual(self.commands(g), ['publish', 'fetch', 'go', 'shove', 'shove', 'board', 'abandon', 'unload'])

    def test_mods_that_misbehave_fail_their_checks_and_keep_the_last_lines(self):
        for mutant, failed in (('battery_stamina', {'battery_dropped_40pct_of_max_floor_20pct', 'stamina_unchanged_by_battery'}),
                               ('stunlock', {'second_shove_refused', 'battery_in_immunity_refused', 'battery_unchanged_by_refused',
                                             'battery_landed_on_s1', 'score_attacker_landed_all_taken_0', 'score_victim_landed_0_taken_all',
                                             'attacker_told_result_hits', 'board_rows_carry_score'}),
                               ('board_ms', {'board_score_ms_is_row_ms'}),
                               ('board_bare', {'board_rows_carry_score', 'board_score_ms_is_row_ms', 'mod_board_score_logged'})):
            with self.subTest(mutant=mutant):
                g = play(mutant=mutant)
                self.assertEqual(g.code, 1)
                self.assertEqual({k for k, v in g.report.items() if v is False and k != 'pass'}, failed)
                self.assertEqual(len(g.report['last_lines']), 2)
                self.assertTrue(all(l.startswith('JOB') for lines in g.report['last_lines'] for l in lines))
                self.assertEqual(g.calls[-2:], ['cleanup', 'finish'])

    def test_an_unknown_part_stops_before_any_game_is_touched(self):
        g = play('shove,drain')
        self.assertIn('unknown part drain', g.code)
        self.assertEqual((g.calls, g.http_calls), ([], []))


if __name__ == '__main__':
    unittest.main()
