"""Offline coverage for the vehfollow acceptance smoke and its paired reader: the plan and switches, the VEHICLE-DRIVE
line readers, the tracking measurements, the reader's online-vehicle/GameActor decode on a fake process memory, and
registration in dskit."""
import io
import json
import math
import os
import re
import struct
import subprocess
import sys
import tempfile
import threading
import unittest
from contextlib import redirect_stdout
from pathlib import Path
from unittest import mock

import smoketestenv  # noqa: F401  (a temporary DSKIT_CONFIG, before any kit module)

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import feature_smoke  # noqa: E402
import vehfollow_smoke as smoke  # noqa: E402
import vehfollow_read as reader  # noqa: E402

SMOKE = KIT / 'vehfollow_smoke.py'
MOD_CONFIG = Path(__file__).resolve().parents[3] / 'mod' / 'config.cpp'
GAMELAYOUT = Path(__file__).resolve().parents[3] / 'mod' / 'gamelayout.h'
DRIVENATIVE = Path(__file__).resolve().parents[3] / 'mod' / 'drivenative.h'
BASE = 0x140000000


def run(*args, **extra):
    env = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_', 'VEHFOLLOW_')) and k not in ('W', 'T', 'EV')}
    env.update(extra)
    return subprocess.run([sys.executable, '-B', str(SMOKE), *args], env=env, capture_output=True, text=True, timeout=20)


class Plan(unittest.TestCase):
    def test_plan_needs_no_session_and_writes_nothing(self):
        with tempfile.TemporaryDirectory() as folder:
            out = run('example', '--dry')
            self.assertEqual(out.returncode, 0, out.stderr)
            plan = json.loads(out.stdout)
            self.assertEqual(plan['feature'], 'vehfollow')
            self.assertEqual(plan['baseline'], 'ep3-28h')
            self.assertTrue(plan['copies'] == 2 and plan['writes_game'] and not plan['live_verified'])
            self.assertIn('vehicle_drive', plan['config_keys'])
            self.assertIn('vehicle_drive_apply', plan['config_keys'])
            self.assertIn('parked_vehicles', plan['config_keys'])
            self.assertTrue(plan['assertions'] and plan['commands'])
            for name in ("'host_drive_pad'", "'stop_window_observed'", "'host_stopped'", "'follower_stopped'"):
                self.assertIn(name, plan['assertions'])
            self.assertEqual(plan['settings']['kind'], 'truck')
            self.assertGreater(smoke.capture_seconds(plan['settings']),
                               plan['settings']['drive_ms'] / 1000 + plan['settings']['brake_ms'] / 1000
                               + plan['settings']['stop_wait_s'])
            self.assertTrue(plan['steps'])
            self.assertEqual(list(Path(folder).iterdir()), [])

    def test_switches(self):
        out = run('example', '--dry', VEHFOLLOW_KIND='bike', VEHFOLLOW_DRIVE_MS='5000',
                  VEHFOLLOW_BRAKE_MS='1500', VEHFOLLOW_HOLD_S='4', VEHFOLLOW_STOP_WAIT_S='12',
                  VEHFOLLOW_HOST_STOP_M='0.8', VEHFOLLOW_TAIL_S='3',
                  VEHFOLLOW_AT='10,20,30', VEHFOLLOW_VISITOR_AT='11,22,33')
        self.assertEqual(out.returncode, 0, out.stderr)
        settings = json.loads(out.stdout)['settings']
        self.assertEqual((settings['kind'], settings['drive_ms'], settings['brake_ms'], settings['hold_s'],
                          settings['stop_wait_s'], settings['host_stop_m'], settings['tail_s'],
                          settings['at'], settings['visitor_at']),
                         ('bike', 5000, 1500, 4.0, 12.0, 0.8, 3.0, [10.0, 20.0, 30.0], [11.0, 22.0, 33.0]))
        for bad in (dict(VEHFOLLOW_KIND='boat'), dict(VEHFOLLOW_DRIVE_MS='10'), dict(VEHFOLLOW_BRAKE_MS='100'),
                    dict(VEHFOLLOW_AT='nowhere'), dict(VEHFOLLOW_MIN_M='0'), dict(VEHFOLLOW_INTERVAL='0'),
                    dict(VEHFOLLOW_STOP_M='0'), dict(VEHFOLLOW_HOST_STOP_M='5'),
                    dict(VEHFOLLOW_HOLD_S='2'), dict(VEHFOLLOW_STOP_WAIT_S='3')):
            with self.subTest(bad=bad):
                self.assertNotEqual(run('example', '--dry', **bad).returncode, 0)

    def test_a_live_run_needs_a_tag(self):
        self.assertNotEqual(run().returncode, 0)
        self.assertNotEqual(run('bad tag!').returncode, 0)

    @unittest.skipUnless(MOD_CONFIG.exists(), 'the mod checkout is not here')
    def test_config_keys_are_in_the_mods_guard(self):
        plan = json.loads(run('example', '--dry').stdout)
        guard = feature_smoke.config_keys(MOD_CONFIG.read_text())
        self.assertFalse(set(plan['config_keys']) - guard, set(plan['config_keys']) - guard)

    def test_opt_in_scenarios_dry_plans_and_switches(self):
        straight = json.loads(run('example', '--dry').stdout)
        self.assertEqual(straight['scenario'], 'straight')
        self.assertEqual(straight['drive_script'], ['key W 12000', 'wait 500', 'key S 2000', 'wait 500'])
        self.assertFalse(any('handover:' in step for step in straight['steps']))

        for turn_dir, want_key in (('left', 'key W+A 3500'), ('right', 'key W+D 3500'), ('both', 'key W+D 3500')):
            with self.subTest(turn_dir=turn_dir):
                out = run('example', '--dry', VEHFOLLOW_SCENARIO='turn', VEHFOLLOW_TURN_DIR=turn_dir)
                self.assertEqual(out.returncode, 0, out.stderr)
                plan = json.loads(out.stdout)
                self.assertEqual(plan['scenario'], 'turn')
                self.assertIn(want_key, plan['drive_script'])
                if turn_dir == 'both':
                    self.assertIn('key W+A 3500', plan['drive_script'])
                self.assertGreater(smoke.capture_seconds(plan['settings']),
                                   smoke.drive_script_ms(plan['settings']) / 1000 + plan['settings']['stop_wait_s'])
                for opt in ("'host_steer_read'", "'follower_steer_read'", "'steer_sign_aligned'",
                            "'host_turned'", "'follower_turned'", "'yaw_followed'"):
                    self.assertIn(opt, plan['optional_assertions'])

        for scen in ('handover', 'turn_handover'):
            with self.subTest(scenario=scen):
                out = run('example', '--dry', VEHFOLLOW_SCENARIO=scen, VEHFOLLOW_KIND='bike',
                          VEHFOLLOW_HANDOVER_WAIT_S='30', VEHFOLLOW_HANDOVER_HOLD_S='5',
                          VEHFOLLOW_HANDOVER_TAIL_S='3', VEHFOLLOW_HANDOVER_POS_M='4',
                          VEHFOLLOW_HANDOVER_YAW_DEG='20')
                self.assertEqual(out.returncode, 0, out.stderr)
                plan = json.loads(out.stdout)
                self.assertEqual(plan['scenario'], scen)
                self.assertTrue(any(step.startswith('handover:') for step in plan['steps']))
                self.assertGreater(smoke.handover_capture_seconds(plan['settings']),
                                   plan['settings']['handover_wait_s'] + plan['settings']['handover_hold_s'])
                for opt in ("'host_dismounted'", "'follower_detached'", "'parked_told_server'",
                            "'parked_copy_present'", "'parked_local_actor_valid'", "'handover_no_duplicate_copy'",
                            "'parked_unoccupied'", "'handover_window_observed'", "'parked_stopped'",
                            "'parked_pose_matches'", "'host_world_has_no_copy'"):
                    self.assertIn(opt, plan['optional_assertions'])

        for bad in (dict(VEHFOLLOW_SCENARIO='drift'), dict(VEHFOLLOW_TURN_DIR='up'),
                    dict(VEHFOLLOW_LEAD_MS='200'), dict(VEHFOLLOW_TURN_MS='200'), dict(VEHFOLLOW_EXIT_MS='100'),
                    dict(VEHFOLLOW_MIN_TURN_DEG='0'), dict(VEHFOLLOW_MAX_YAW_ERROR_DEG='0'),
                    dict(VEHFOLLOW_MIN_STEER='0'), dict(VEHFOLLOW_MIN_STEER='1.5'),
                    dict(VEHFOLLOW_HANDOVER_WAIT_S='5'), dict(VEHFOLLOW_HANDOVER_TAIL_S='0'),
                    dict(VEHFOLLOW_HANDOVER_HOLD_S='1'), dict(VEHFOLLOW_HANDOVER_POS_M='0'),
                    dict(VEHFOLLOW_HANDOVER_YAW_DEG='0')):
            with self.subTest(bad=bad):
                self.assertNotEqual(run('example', '--dry', **bad).returncode, 0)

    def test_smokeselect_distinguishes_scenarios(self):
        import smokeselect as ss
        closure = ss.script_closure('vehfollow_smoke.py', KIT)
        env_keys = ss.env_names(closure, KIT)
        self.assertIn('VEHFOLLOW_SCENARIO', env_keys)
        self.assertIn('VEHFOLLOW_TURN_DIR', env_keys)
        with tempfile.TemporaryDirectory() as td:
            mod_root = Path(td)
            dll = mod_root / 'mod/build/mod.dll'
            dll.parent.mkdir(parents=True)
            dll.write_bytes(b'fake-mod')
            s_straight = ss.make_stamp('vehfollow', 0, 'vehfollow_smoke.py 9vf', [], mod_root,
                                       deployed=[dll, dll], environ={}, kit=KIT)
            s_turn = ss.make_stamp('vehfollow', 0, 'vehfollow_smoke.py 9vf', [], mod_root,
                                   deployed=[dll, dll], environ={'VEHFOLLOW_SCENARIO': 'turn'}, kit=KIT)
            s_handover = ss.make_stamp('vehfollow', 0, 'vehfollow_smoke.py 9vf', [], mod_root,
                                       deployed=[dll, dll], environ={'VEHFOLLOW_SCENARIO': 'handover'}, kit=KIT)
            self.assertTrue(ss.reusable(s_straight, s_straight))
            self.assertFalse(ss.reusable(s_straight, s_turn))
            self.assertFalse(ss.reusable(s_straight, s_handover))
            self.assertFalse(ss.reusable(s_turn, s_handover))


class Lines(unittest.TestCase):
    COUNTER = ('VEHICLE-DRIVE said 12 (unread 1), heard 0 (refused 0), followers 1, would attach 1, attached 0, '
               'detached 0, velocity sets 0, teleports 0')
    ATTACH = 'VEHICLE-DRIVE attached a follower to ydrive-7002'

    def test_counters(self):
        self.assertEqual(smoke.counter(self.COUNTER)['said'], 12)
        self.assertEqual(smoke.counter('\n'.join([self.COUNTER, self.COUNTER.replace('said 12', 'said 40')]))['said'], 40)
        self.assertIsNone(smoke.counter('VEHICLE-DRIVE attached a follower to ydrive-1'))

    def test_attach_and_unavailable(self):
        self.assertEqual(smoke.attached_id(self.ATTACH), 'ydrive-7002')
        self.assertEqual(smoke.attached_id('\n'.join([self.ATTACH, 'VEHICLE-DRIVE attached a follower to ydrive-9'])), 'ydrive-9')
        self.assertIsNone(smoke.attached_id('VEHICLE-DRIVE said 0'))
        self.assertTrue(smoke.unavailable('VEHICLE-DRIVE unavailable: the game differs'))
        self.assertFalse(smoke.unavailable(self.COUNTER))

    def test_parked_and_server_line_parsers(self):
        host_log = (
            'PARKED this porter left their vehicle: told to the server\n'
            'PARKED left vehicle 12345 is y7a on the server\n'
            'PARKED left vehicle 99999 is ydrive-201 on the server\n'
            'PARKED left vehicle 67890 is y8b on the server\n'
        )
        self.assertEqual(smoke.parked_left_ids(host_log), ['y7a', 'y8b'])
        self.assertTrue(smoke.parked_display_hidden('VEHICLES player 201: their parked vehicle stands here for real, the display goes'))
        self.assertFalse(smoke.parked_display_hidden('VEHICLES on'))
        self.assertTrue(smoke.server_parked_event('vehicle y8b left by Host Sam\n', 'y8b'))
        self.assertFalse(smoke.server_parked_event('vehicle y8b left by Host Sam\n', 'y7a'))
        self.assertFalse(smoke.server_parked_event('', None))


def rows(host_x, follower_x, seconds=5.0, step=0.5):
    out = []
    t = 0.0
    while t <= seconds + 1e-9:
        out.append(dict(t=round(t, 2), host=dict(pos=[host_x(t), 0.0, 0.0]), follower=dict(pos=[follower_x(t), 0.0, 0.0])))
        t += step
    return out


class Tracking(unittest.TestCase):
    def test_a_follower_that_tracks(self):
        track = smoke.tracking(rows(lambda t: t * 2, lambda t: t * 2 + 0.5))
        self.assertEqual(track['paired'], len(rows(lambda t: t, lambda t: t)))
        self.assertAlmostEqual(track['host_moved_m'], 10.0, places=2)
        self.assertAlmostEqual(track['follower_moved_m'], 10.0, places=2)
        self.assertAlmostEqual(track['mean_error_m'], 0.5, places=2)
        self.assertAlmostEqual(track['max_error_m'], 0.5, places=2)
        self.assertEqual(track['end_error_m'], 0.5)
        self.assertEqual(track['tail_m'], 6.0)      # it was still moving through the last 3 s of this sample

    def test_a_stuck_follower(self):
        track = smoke.tracking(rows(lambda t: t * 2, lambda t: 1.0))
        self.assertLess(track['follower_moved_m'], 0.01)
        self.assertGreater(track['end_error_m'], 8)
        self.assertEqual(track['tail_m'], 0.0)

    def test_no_pair_is_none(self):
        self.assertIsNone(smoke.tracking([]))
        self.assertIsNone(smoke.tracking([dict(t=0, host=dict(pos=[0, 0, 0]), follower=None),
                                          dict(t=1, host=dict(pos=[1, 0, 0]), follower=None)]))

    def test_follower_row_prefers_the_attached_id(self):
        vehicles = [dict(id='ydrive-1', entity='0x1'), dict(id='ydrive-2', entity='0x2')]
        self.assertEqual(smoke.follower_row(vehicles, 'ydrive-2')['id'], 'ydrive-2')
        self.assertEqual(smoke.follower_row(vehicles)['id'], 'ydrive-1')
        self.assertIsNone(smoke.follower_row([dict(id='ydebug-1', entity='0x1')]))

    def test_full_drive_brake_and_stationary_hold_passes(self):
        s = smoke.settings()
        def host_x(t):
            if t <= 12.0:
                return t * 10.0
            if t <= 14.5:
                return 120.0 + (t - 12.0) * 4.0
            return 130.0
        def follower_x(t):
            if t <= 12.0:
                return max(0.0, t * 10.0 - 4.0)
            if t <= 15.5:
                return 116.0 + (t - 12.0) * 3.7
            return 128.95
        track = smoke.tracking(rows(host_x, follower_x, seconds=20.0, step=0.2),
                               tail_s=s['tail_s'], after_t=14.5, host_stop_m=s['host_stop_m'])
        verdicts = smoke.judge_tracking(track, s)
        self.assertTrue(track['stop_window_observed'])
        self.assertTrue(track['host_stopped'])
        self.assertEqual(track['host_tail_m'], 0.0)
        self.assertEqual(track['tail_m'], 0.0)
        self.assertTrue(all(verdicts.values()), verdicts)

    def test_mutant_truncated_capture_while_still_braking_fails(self):
        # Exact live failure shape: capture stopped at ~15.8 s while both vehicles were still moving ~8 m/s.
        s = smoke.settings()
        sample_rows = rows(lambda t: t * 8.2, lambda t: max(0.0, t * 8.2 - 1.9), seconds=15.8, step=0.2)
        track = smoke.tracking(sample_rows, tail_s=s['tail_s'], after_t=15.5, host_stop_m=s['host_stop_m'])
        verdicts = smoke.judge_tracking(track, s)
        self.assertFalse(track['stop_window_observed'])
        self.assertFalse(verdicts['stop_window_observed'])
        self.assertFalse(verdicts['host_stopped'])
        self.assertFalse(verdicts['follower_stopped'])

    def test_mutant_follower_keeps_moving_on_stationary_host_fails(self):
        # Real follower braking defect: host stops cleanly for 5 s, follower keeps drifting >= stop_m (3 m).
        s = smoke.settings()
        host_x = lambda t: min(130.0, t * 10.0)
        follower_x = lambda t: t * 10.0 if t <= 13.0 else 130.0 + (t - 13.0) * 1.2
        track = smoke.tracking(rows(host_x, follower_x, seconds=19.0, step=0.2),
                               tail_s=s['tail_s'], after_t=13.5, host_stop_m=s['host_stop_m'])
        verdicts = smoke.judge_tracking(track, s)
        self.assertTrue(verdicts['stop_window_observed'])
        self.assertTrue(verdicts['host_stopped'])
        self.assertGreaterEqual(track['tail_m'], s['stop_m'])
        self.assertFalse(verdicts['follower_stopped'])

    def test_mutant_stuck_follower_cannot_pass_stopped_while_host_moves(self):
        s = smoke.settings()
        sample_rows = rows(lambda t: t * 8.0, lambda t: 0.0, seconds=18.0, step=0.2)
        track = smoke.tracking(sample_rows, tail_s=s['tail_s'], after_t=12.0, host_stop_m=s['host_stop_m'])
        verdicts = smoke.judge_tracking(track, s)
        # A naive judge that only checks tail_m < stop_m would falsely pass follower_stopped here.
        self.assertTrue(track['tail_m'] < s['stop_m'])
        self.assertFalse(verdicts['host_stopped'])
        self.assertFalse(verdicts['follower_stopped'])

    def test_mutant_gapped_tail_window_fails_stop_window(self):
        s = smoke.settings()
        sample_rows = rows(lambda t: min(100.0, t * 10.0), lambda t: min(100.0, t * 10.0), seconds=15.0, step=0.5)
        # Drop samples between 15.0 and 18.0 so the last 3 s has a single 3 s gap.
        sample_rows.append(dict(t=18.0, host=dict(pos=[100.0, 0.0, 0.0]), follower=dict(pos=[100.0, 0.0, 0.0])))
        track = smoke.tracking(sample_rows, tail_s=s['tail_s'], after_t=12.0, host_stop_m=s['host_stop_m'])
        verdicts = smoke.judge_tracking(track, s)
        self.assertFalse(verdicts['stop_window_observed'])
        self.assertFalse(verdicts['host_stopped'])
        self.assertFalse(verdicts['follower_stopped'])

    def test_mutant_stationary_hold_cannot_dilute_drive_error(self):
        # 12 m error during 12 s drive, snapped to 0 m for 8 s hold: whole-run mean is 7.2 m < 10 m, drive mean is 12 m.
        s = smoke.settings()
        host_x = lambda t: min(120.0, t * 10.0)
        follower_x = lambda t: (t * 10.0 - 12.0) if t <= 12.0 else 120.0
        track = smoke.tracking(rows(host_x, follower_x, seconds=20.0, step=0.2),
                               tail_s=s['tail_s'], after_t=12.0, host_stop_m=s['host_stop_m'])
        verdicts = smoke.judge_tracking(track, s)
        self.assertLess(track['mean_error_m'], s['max_error_m'])
        self.assertGreaterEqual(track['drive_mean_error_m'], s['max_error_m'])
        self.assertFalse(verdicts['follower_followed'])

    def test_wait_host_stationary_waits_past_braking_until_full_hold(self):
        now = [0.0]
        def clock():
            return now[0]
        def sleeper(dt):
            now[0] += dt
        def read_pose():
            # Moves for the first 2 s, then stands still at x=130.
            x = min(130.0, 120.0 + now[0] * 5.0)
            return dict(pos=[x, 0.0, 0.0])
        res = smoke.wait_host_stationary(read_pose, hold_s=5.0, max_wait_s=15.0, host_stop_m=1.0,
                                         interval=0.5, clock=clock, sleeper=sleeper)
        self.assertTrue(res['observed'])
        self.assertGreaterEqual(res['still_s'], 5.0)
        self.assertGreaterEqual(res['waited_s'], 7.0)

    def test_wait_host_stationary_fails_when_moving_or_unreadable(self):
        now = [0.0]
        def clock():
            return now[0]
        def sleeper(dt):
            now[0] += dt
        moving = smoke.wait_host_stationary(lambda: dict(pos=[now[0] * 2.0, 0.0, 0.0]),
                                            hold_s=5.0, max_wait_s=8.0, host_stop_m=1.0,
                                            interval=0.5, clock=clock, sleeper=sleeper)
        self.assertFalse(moving['observed'])
        now[0] = 0.0
        # Unreadable pose midway resets the hold so missing reads never falsely count as stationary.
        unreadable = smoke.wait_host_stationary(lambda: None if 2.0 <= now[0] <= 2.5 else dict(pos=[10.0, 0.0, 0.0]),
                                                hold_s=5.0, max_wait_s=6.0, host_stop_m=1.0,
                                                interval=0.5, clock=clock, sleeper=sleeper)
        self.assertFalse(unreadable['observed'])


def _rot_yaw(deg):
    rad = math.radians(deg)
    c, s = math.cos(rad), math.sin(rad)
    # Rows: right (sin, -cos, 0), forward (cos, sin, 0), up (0, 0, 1) -> yawOf = atan2(rot[4], rot[3]) = deg.
    return [s, -c, 0.0, c, s, 0.0, 0.0, 0.0, 1.0]


def _turn_samples(host_yaw_fn, fol_yaw_fn, host_steer_fn, fol_steer_fn, seconds=16.0, step=0.2):
    out = []
    t = 0.0
    while t <= seconds + 1e-9:
        hy = host_yaw_fn(t)
        fy = fol_yaw_fn(t)
        hs = host_steer_fn(t)
        fs = fol_steer_fn(t)
        out.append(dict(
            t=round(t, 2),
            host=dict(pos=[t * 5.0, 0.0, 0.0], rot=_rot_yaw(hy), yaw_deg=round(((hy + 180) % 360) - 180, 3), steer=hs),
            follower=dict(pos=[t * 5.0, 0.0, 0.0], rot=_rot_yaw(fy), yaw_deg=round(((fy + 180) % 360) - 180, 3), steer=fs),
        ))
        t += step
    return out


class TurnSteeringYaw(unittest.TestCase):
    def _turn_settings(self, **extra):
        with mock.patch.dict(os.environ, {'VEHFOLLOW_SCENARIO': 'turn', **extra}, clear=False):
            return smoke.settings()

    def test_clean_left_and_right_turns_pass(self):
        for direction, sign in (('left', 1.0), ('right', -1.0)):
            with self.subTest(direction=direction):
                s = self._turn_settings(VEHFOLLOW_TURN_DIR=direction)
                def hy(t):
                    if t < 3.0: return 0.0
                    if t < 6.5: return sign * ((t - 3.0) / 3.5) * 45.0
                    return sign * 45.0
                def fy(t):
                    if t < 3.2: return 0.0
                    if t < 6.7: return sign * ((t - 3.2) / 3.5) * 44.0
                    return sign * 44.0
                hs = lambda t: (sign * 0.85) if 3.0 <= t <= 6.5 else 0.0
                fs = lambda t: (sign * 0.78) if 3.1 <= t <= 6.6 else 0.0
                sy = smoke.steering_yaw(_turn_samples(hy, fy, hs, fs, seconds=15.0), after_t=10.0, min_steer=s['min_steer'])
                verdicts = smoke.judge_turn(sy, s)
                self.assertTrue(all(verdicts.values()), (sy, verdicts))
                self.assertGreaterEqual(sy['host_yaw_span_deg'], 40.0)
                self.assertLess(sy['drive_mean_yaw_error_deg'], 5.0)
                self.assertGreaterEqual(sy['steer_same_sign_ratio'], 0.9)

    def test_s_turn_both_directions_passes(self):
        s = self._turn_settings(VEHFOLLOW_TURN_DIR='both')
        def hy(t):
            if t < 3.0: return 0.0
            if t < 6.5: return ((t - 3.0) / 3.5) * 40.0
            if t < 10.0: return 40.0 - ((t - 6.5) / 3.5) * 40.0
            return 0.0
        def fy(t):
            return hy(max(0.0, t - 0.2))
        def hs(t):
            if 3.0 <= t < 6.5: return 0.9
            if 6.5 <= t < 10.0: return -0.9
            return 0.0
        def fs(t):
            return hs(max(0.0, t - 0.1)) * 0.9
        sy = smoke.steering_yaw(_turn_samples(hy, fy, hs, fs, seconds=16.0), after_t=12.0, min_steer=s['min_steer'])
        verdicts = smoke.judge_turn(sy, s)
        self.assertTrue(all(verdicts.values()), (sy, verdicts))
        self.assertAlmostEqual(sy['host_yaw_net_deg'], 0.0, places=1)
        self.assertGreaterEqual(sy['host_yaw_span_deg'], 38.0)

    def test_yaw_crossing_180_seam_unwraps_cleanly(self):
        s = self._turn_settings()
        # Starts at +165 deg and turns +40 deg across +180/-180 to -155 deg.
        hy = lambda t: 165.0 + min(40.0, max(0.0, (t - 2.0) * 10.0))
        fy = lambda t: 164.0 + min(39.0, max(0.0, (t - 2.2) * 10.0))
        hs = lambda t: 0.8 if 2.0 <= t <= 6.0 else 0.0
        fs = lambda t: 0.75 if 2.1 <= t <= 6.1 else 0.0
        sy = smoke.steering_yaw(_turn_samples(hy, fy, hs, fs, seconds=12.0), after_t=8.0, min_steer=s['min_steer'])
        verdicts = smoke.judge_turn(sy, s)
        self.assertTrue(all(verdicts.values()), (sy, verdicts))
        self.assertAlmostEqual(sy['host_yaw_net_deg'], 40.0, places=1)
        self.assertLess(sy['max_yaw_error_deg'], 5.0)

    def test_mutant_host_did_not_turn_fails(self):
        s = self._turn_settings()
        sy = smoke.steering_yaw(_turn_samples(lambda t: 0.0, lambda t: 0.0, lambda t: 0.8 if 3 <= t <= 6 else 0.0,
                                              lambda t: 0.8 if 3 <= t <= 6 else 0.0), after_t=10.0)
        verdicts = smoke.judge_turn(sy, s)
        self.assertFalse(verdicts['host_turned'])
        self.assertFalse(verdicts['follower_turned'])

    def test_mutant_follower_stuck_straight_fails(self):
        s = self._turn_settings()
        hy = lambda t: min(45.0, max(0.0, (t - 3.0) * 12.0))
        sy = smoke.steering_yaw(_turn_samples(hy, lambda t: 0.0, lambda t: 0.9 if 3 <= t <= 6.5 else 0.0,
                                              lambda t: 0.8 if 3 <= t <= 6.5 else 0.0), after_t=10.0)
        verdicts = smoke.judge_turn(sy, s)
        self.assertTrue(verdicts['host_turned'])
        self.assertFalse(verdicts['follower_turned'])
        self.assertFalse(verdicts['yaw_followed'])

    def test_mutant_inverted_steering_and_yaw_sign_fails(self):
        s = self._turn_settings()
        hy = lambda t: min(45.0, max(0.0, (t - 3.0) * 12.0))
        fy = lambda t: -hy(t)
        hs = lambda t: 0.9 if 3.0 <= t <= 6.5 else 0.0
        fs = lambda t: -0.9 if 3.0 <= t <= 6.5 else 0.0
        sy = smoke.steering_yaw(_turn_samples(hy, fy, hs, fs), after_t=10.0)
        verdicts = smoke.judge_turn(sy, s)
        self.assertFalse(verdicts['steer_sign_aligned'])
        self.assertFalse(verdicts['follower_turned'])
        self.assertFalse(verdicts['yaw_followed'])

    def test_mutant_missing_or_zero_follower_steer_fails(self):
        s = self._turn_settings()
        hy = lambda t: min(45.0, max(0.0, (t - 3.0) * 12.0))
        for fol_s in (None, 0.0):
            with self.subTest(fol_steer=fol_s):
                sy = smoke.steering_yaw(_turn_samples(hy, hy, lambda t: 0.9 if 3 <= t <= 6.5 else 0.0,
                                                      lambda t, v=fol_s: v), after_t=10.0)
                verdicts = smoke.judge_turn(sy, s)
                self.assertTrue(verdicts['host_steer_read'])
                self.assertFalse(verdicts['follower_steer_read'])
                self.assertFalse(verdicts['steer_sign_aligned'])

    def test_mutant_stationary_hold_cannot_dilute_turn_yaw_error(self):
        # 35 deg yaw error during drive (0..8s), snapped to 0 deg during long stationary hold (8..20s):
        # whole-run mean is ~14 deg < 25 deg, but pre-hold drive_mean_yaw_error_deg is 35 deg >= 25 deg.
        s = self._turn_settings()
        hy = lambda t: 35.0 if t <= 8.0 else 35.0
        fy = lambda t: 0.0 if t <= 8.0 else 35.0
        sy = smoke.steering_yaw(_turn_samples(hy, fy, lambda t: 0.8 if t <= 4 else 0.0,
                                              lambda t: 0.8 if t <= 4 else 0.0, seconds=20.0), after_t=8.0)
        verdicts = smoke.judge_turn(sy, s)
        self.assertLess(sy['mean_yaw_error_deg'], s['max_yaw_error_deg'])
        self.assertGreaterEqual(sy['drive_mean_yaw_error_deg'], s['max_yaw_error_deg'])
        self.assertFalse(verdicts['yaw_followed'])


def _veh_row(vid='y1', kind='truck', actor='0x4100', entity='0x5100', actor_id='0x2000b',
             game_actor_id='0x2000b', pos=(130.0, 295.0, 165.0), yaw=15.0, has_driver=0,
             driver_id='0x1fffff', used=False, backref_matches=True, actor_id_valid=True,
             game_actor_valid=True, actor_id_matches=True):
    return dict(
        id=vid, kind=kind, vt=hex(reader.TRUCK_VTABLE if kind == 'truck' else reader.BIKE_VTABLE),
        actor=actor, entity=entity, flags='0x80001000' if used else '0x1000', used=used,
        actor_id=actor_id, actor_id_valid=actor_id_valid,
        game_actor_id=game_actor_id, game_actor_valid=game_actor_valid,
        actor_id_matches=actor_id_matches, backref_matches=backref_matches,
        entity_actor_ptr=actor if backref_matches else '0xdead',
        has_driver=has_driver, ride_state=0 if has_driver == 0 else 2,
        driver_id=driver_id, driver_id_valid=(driver_id not in ('0x0', '0x1fffff', None)),
        pos=list(pos), rot=_rot_yaw(yaw), yaw_deg=yaw,
    )


def _handover_samples(kind='truck', parked_id='y1', follower_id='ydrive-201', seconds=8.0, step=0.25,
                      parked_at_t=3.5, detach_at_t=1.5, dismount_at_t=0.5, parked_override=None,
                      host_override=None, keep_follower=False, reappear_at_t=None, drop_tail_gap=False):
    pre_fol = _veh_row(vid=follower_id, kind=kind, actor='0x4000', entity='0x5000',
                       actor_id='0x2000a', game_actor_id='0x2000a', has_driver=1, driver_id='0x20001')
    samples = []
    t = 0.0
    while t <= seconds + 1e-9:
        if drop_tail_gap and 5.2 < t < 7.8:
            t += step
            continue
        h_has = 1 if t < dismount_at_t else 0
        h_drv = '0x20001' if h_has else '0x1fffff'
        host = _veh_row(vid='', kind=kind, actor='0x3000', entity='0x3500',
                        actor_id='0x10005', game_actor_id='0x10005',
                        pos=(130.0, 295.0, 165.0), yaw=15.0, has_driver=h_has, driver_id=h_drv)
        if host_override:
            host.update(host_override(t) if callable(host_override) else host_override)
        fol = pre_fol if (t < detach_at_t or keep_follower or (reappear_at_t is not None and t >= reappear_at_t)) else None
        online = []
        if fol is not None:
            online.append(fol)
        if t >= parked_at_t and parked_id:
            p = _veh_row(vid=parked_id, kind=kind, actor='0x4100', entity='0x5100',
                         actor_id='0x2000b', game_actor_id='0x2000b',
                         pos=(130.4, 295.2, 165.0), yaw=16.0, has_driver=0, driver_id='0x1fffff', used=False)
            if parked_override:
                p.update(parked_override(t) if callable(parked_override) else parked_override)
            online.append(p)
        samples.append(dict(t=round(t, 2), host=host, follower=fol, online=online))
        t += step
    return pre_fol, samples


class HandoverTransition(unittest.TestCase):
    def _ho_settings(self, **extra):
        with mock.patch.dict(os.environ, {'VEHFOLLOW_SCENARIO': 'handover', **extra}, clear=False):
            return smoke.settings()

    def test_clean_dismount_and_parked_owner_handover_passes(self):
        for kind, ride in (('truck', 2), ('bike', 1)):
            with self.subTest(kind=kind):
                s = self._ho_settings(VEHFOLLOW_KIND=kind)
                pre_fol, samples = _handover_samples(kind=kind, parked_id='y7a')
                ho = smoke.handover_transition(samples, 'ydrive-201', 'y7a', kind, pre_follower=pre_fol,
                                               tail_s=s['handover_tail_s'], host_stop_m=s['host_stop_m'], stop_m=s['stop_m'])
                srv = dict(id='y7a', kind=ride, pid=smoke.HOST_PLAYER_ID)
                verdicts = smoke.judge_handover(ho, s, server_entry=srv, server_event=True, detached_delta=1,
                                                host_dismounted=True, host_has_no_copy=True)
                self.assertTrue(all(verdicts.values()), (ho, verdicts))
                self.assertEqual(ho['follower_before']['actor_id'], '0x2000a')
                self.assertEqual(ho['parked_end']['actor_id'], '0x2000b')
                self.assertFalse(ho['follower_present_end'])

    def test_mutant_host_not_dismounted_fails(self):
        s = self._ho_settings()
        pre_fol, samples = _handover_samples(host_override=dict(has_driver=1, driver_id='0x20001', driver_id_valid=True))
        ho = smoke.handover_transition(samples, 'ydrive-201', 'y1', 'truck', pre_follower=pre_fol)
        v = smoke.judge_handover(ho, s, server_entry=dict(id='y1', kind=2, pid=201), server_event=True,
                                 detached_delta=1, host_dismounted=True, host_has_no_copy=True)
        self.assertFalse(v['host_dismounted'])

    def test_mutant_follower_never_detached_or_reappeared_fails(self):
        s = self._ho_settings()
        pre_fol, samples = _handover_samples()
        ho = smoke.handover_transition(samples, 'ydrive-201', 'y1', 'truck', pre_follower=pre_fol)
        v0 = smoke.judge_handover(ho, s, server_entry=dict(id='y1', kind=2, pid=201), server_event=True,
                                  detached_delta=0, host_dismounted=True)
        self.assertFalse(v0['follower_detached'])

        pre_fol2, samples2 = _handover_samples(reappear_at_t=6.5)
        ho2 = smoke.handover_transition(samples2, 'ydrive-201', 'y1', 'truck', pre_follower=pre_fol2)
        v2 = smoke.judge_handover(ho2, s, server_entry=dict(id='y1', kind=2, pid=201), server_event=True,
                                  detached_delta=1, host_dismounted=True)
        self.assertTrue(ho2['follower_reappeared'])
        self.assertFalse(v2['follower_detached'])
        self.assertFalse(v2['handover_no_duplicate_copy'])

    def test_mutant_duplicate_live_copy_in_tail_fails(self):
        s = self._ho_settings()
        pre_fol, samples = _handover_samples(keep_follower=True)
        ho = smoke.handover_transition(samples, 'ydrive-201', 'y1', 'truck', pre_follower=pre_fol)
        v = smoke.judge_handover(ho, s, server_entry=dict(id='y1', kind=2, pid=201), server_event=True,
                                 detached_delta=1, host_dismounted=True)
        self.assertTrue(ho['duplicate_copies_in_tail'])
        self.assertFalse(v['handover_no_duplicate_copy'])

    def test_mutant_wrong_server_owner_kind_or_missing_event_fails(self):
        s = self._ho_settings()
        pre_fol, samples = _handover_samples()
        ho = smoke.handover_transition(samples, 'ydrive-201', 'y1', 'truck', pre_follower=pre_fol)
        for srv, ev in (
            (dict(id='y1', kind=2, pid=202), True),     # wrong owner pid
            (dict(id='y1', kind=1, pid=201), True),     # wrong vehicle kind
            (dict(id='y2', kind=2, pid=201), True),     # wrong id
            (dict(id='y1', kind=2, pid=201), False),    # missing events.log line
            (None, True),
        ):
            with self.subTest(srv=srv, ev=ev):
                v = smoke.judge_handover(ho, s, server_entry=srv, server_event=ev, detached_delta=1, host_dismounted=True)
                self.assertFalse(v['parked_told_server'])

    def test_mutant_parked_sentinel_mismatch_or_bad_backref_fails(self):
        s = self._ho_settings()
        for bad in (
            dict(game_actor_id='0x1fffff', game_actor_valid=False, actor_id_matches=False),
            dict(actor_id='0x2000c', actor_id_matches=False),
            dict(backref_matches=False),
            dict(kind='bike'),
        ):
            with self.subTest(bad=bad):
                pre_fol, samples = _handover_samples(parked_override=bad)
                ho = smoke.handover_transition(samples, 'ydrive-201', 'y1', 'truck', pre_follower=pre_fol)
                v = smoke.judge_handover(ho, s, server_entry=dict(id='y1', kind=2, pid=201), server_event=True,
                                         detached_delta=1, host_dismounted=True)
                self.assertFalse(v['parked_local_actor_valid'])

    def test_mutant_parked_identity_churn_in_tail_fails(self):
        s = self._ho_settings()
        pre_fol, samples = _handover_samples(
            parked_override=lambda t: dict(actor='0x4200', entity='0x5200', actor_id='0x2000c', game_actor_id='0x2000c') if t >= 6.5 else {}
        )
        ho = smoke.handover_transition(samples, 'ydrive-201', 'y1', 'truck', pre_follower=pre_fol)
        v = smoke.judge_handover(ho, s, server_entry=dict(id='y1', kind=2, pid=201), server_event=True,
                                 detached_delta=1, host_dismounted=True)
        self.assertFalse(v['parked_local_actor_valid'])

    def test_mutant_parked_occupied_or_used_fails(self):
        s = self._ho_settings()
        for bad in (dict(has_driver=1, driver_id='0x20001', driver_id_valid=True), dict(used=True)):
            with self.subTest(bad=bad):
                pre_fol, samples = _handover_samples(parked_override=bad)
                ho = smoke.handover_transition(samples, 'ydrive-201', 'y1', 'truck', pre_follower=pre_fol)
                v = smoke.judge_handover(ho, s, server_entry=dict(id='y1', kind=2, pid=201), server_event=True,
                                         detached_delta=1, host_dismounted=True)
                self.assertFalse(v['parked_unoccupied'])

    def test_mutant_truncated_or_gapped_handover_window_fails(self):
        s = self._ho_settings()
        # Parked copy appears too late (< tail_s before capture ends).
        pre_fol, late = _handover_samples(seconds=5.0, parked_at_t=4.2)
        ho_late = smoke.handover_transition(late, 'ydrive-201', 'y1', 'truck', pre_follower=pre_fol, tail_s=2.5)
        v_late = smoke.judge_handover(ho_late, s, server_entry=dict(id='y1', kind=2, pid=201), server_event=True,
                                      detached_delta=1, host_dismounted=True)
        self.assertFalse(v_late['handover_window_observed'])
        self.assertFalse(v_late['parked_stopped'])
        # Gapped tail (> 1s gap).
        pre_fol2, gapped = _handover_samples(drop_tail_gap=True)
        ho_gap = smoke.handover_transition(gapped, 'ydrive-201', 'y1', 'truck', pre_follower=pre_fol2, tail_s=2.5)
        v_gap = smoke.judge_handover(ho_gap, s, server_entry=dict(id='y1', kind=2, pid=201), server_event=True,
                                     detached_delta=1, host_dismounted=True)
        self.assertFalse(v_gap['handover_window_observed'])
        self.assertFalse(v_gap['parked_stopped'])

    def test_mutant_parked_or_host_drifting_in_tail_fails(self):
        s = self._ho_settings()
        pre_fol, drift = _handover_samples(parked_override=lambda t: dict(pos=[130.0 + max(0.0, t - 5.0) * 2.0, 295.0, 165.0]))
        ho = smoke.handover_transition(drift, 'ydrive-201', 'y1', 'truck', pre_follower=pre_fol)
        v = smoke.judge_handover(ho, s, server_entry=dict(id='y1', kind=2, pid=201), server_event=True,
                                 detached_delta=1, host_dismounted=True)
        self.assertTrue(v['handover_window_observed'])
        self.assertFalse(v['parked_stopped'])

    def test_mutant_parked_pose_or_yaw_mismatch_fails(self):
        s = self._ho_settings()
        for bad in (dict(pos=[140.0, 295.0, 165.0]), dict(yaw_deg=60.0, rot=_rot_yaw(60.0))):
            with self.subTest(bad=bad):
                pre_fol, samples = _handover_samples(parked_override=bad)
                ho = smoke.handover_transition(samples, 'ydrive-201', 'y1', 'truck', pre_follower=pre_fol)
                v = smoke.judge_handover(ho, s, server_entry=dict(id='y1', kind=2, pid=201), server_event=True,
                                         detached_delta=1, host_dismounted=True)
                self.assertFalse(v['parked_pose_matches'])

    def test_mutant_host_world_duplicate_copy_fails(self):
        s = self._ho_settings()
        pre_fol, samples = _handover_samples()
        ho = smoke.handover_transition(samples, 'ydrive-201', 'y1', 'truck', pre_follower=pre_fol)
        v = smoke.judge_handover(ho, s, server_entry=dict(id='y1', kind=2, pid=201), server_event=True,
                                 detached_delta=1, host_dismounted=True, host_has_no_copy=False)
        self.assertFalse(v['host_world_has_no_copy'])


class FakeMemory:
    def __init__(self):
        self.data = {}

    def put(self, address, raw):
        for i, byte in enumerate(raw):
            self.data[address + i] = byte

    def put_u32(self, address, value):
        self.put(address, struct.pack('<I', value))

    def put_u64(self, address, value):
        self.put(address, struct.pack('<Q', value))

    def read(self, address, size):
        try:
            return bytes(self.data[address + i] for i in range(size))
        except KeyError:
            raise OSError(f'unreadable {address:#x}+{size}')


def world(actor_id=0x2000a, flags=0x1000, live=1, follower_id='ydrive-201', count=1,
          unit_index=2, vtable=reader.TRUCK_VTABLE):
    """A fake process memory with one online vehicle actor (default: truck in EVehicleType unit 2) and its entity."""
    m = FakeMemory()
    manager, unit, actors, actor, entity, string = 0x1000, 0x2000, 0x3000, 0x4000, 0x5000, 0x6000
    m.put_u64(BASE + reader.VEHICLE_MANAGER, manager)
    m.put_u64(manager + reader.VEHICLE_UNITS + 8 * unit_index, unit)
    m.put_u32(unit + reader.UNIT_ACTOR_COUNT, count)
    m.put_u64(unit + reader.UNIT_ACTORS, actors)
    m.put_u64(actors, actor)
    m.put(actor + reader.ACTOR_LIVE, bytes([live]))
    m.put_u32(actor + reader.ACTOR_FLAGS, flags)
    m.put_u64(actor + reader.ACTOR_ID, string)
    m.put_u32(string - 8, len(follower_id))
    m.put(string, follower_id.encode())
    m.put_u64(actor + reader.ACTOR_ENTITY, entity + reader.WEAK_BIAS)
    m.put_u64(entity, BASE + vtable)
    m.put(entity + reader.ENTITY_POSITION, struct.pack('<3d', 10.0, 20.0, 30.0))
    m.put(entity + reader.ENTITY_ROTATION, struct.pack('<9f', *([1.0] * 9)))
    m.put_u32(entity + reader.ENTITY_ACTOR_ID, actor_id)
    return m


class Reader(unittest.TestCase):
    def test_online_vehicle_and_valid_game_actor(self):
        read = world(actor_id=0x2000a, unit_index=2, vtable=reader.TRUCK_VTABLE).read
        vehicles = reader.online_vehicles(read, BASE)
        self.assertEqual(len(vehicles), 1)
        vehicle = vehicles[0]
        self.assertEqual((vehicle['id'], vehicle['kind'], vehicle['entity'], vehicle['vt'], vehicle['flags']),
                         ('ydrive-201', 'truck', '0x5000', '0x3e26790', '0x1000'))
        self.assertEqual(vehicle['pos'], [10.0, 20.0, 30.0])
        self.assertEqual(vehicle['game_actor_id'], '0x2000a')
        self.assertTrue(vehicle['game_actor_valid'])
        self.assertEqual(reader.follower_of(vehicles, 'ydrive-201')['id'], 'ydrive-201')

    def test_bike_unit_and_vtable(self):
        vehicle = reader.online_vehicles(world(unit_index=3, vtable=reader.BIKE_VTABLE).read, BASE)[0]
        self.assertEqual((vehicle['kind'], vehicle['vt']), ('bike', '0x3e25db8'))

    def test_truck_vtable_never_mislabeled_as_bike_and_mutant_caught(self):
        # Even if read through unit 3, the actual Truck vtable 0x3e26790 is labeled truck, never bike.
        vehicle = reader.online_vehicles(world(unit_index=3, vtable=reader.TRUCK_VTABLE).read, BASE)[0]
        self.assertEqual((vehicle['kind'], vehicle['vt']), ('truck', '0x3e26790'))
        # Mutant: swapped EVehicleType unit indices without vtable resolution (the previous bug) mislabels truck as bike.
        with mock.patch.object(reader, 'KINDS', (('bike', 2), ('truck', 3))), mock.patch.object(reader, 'VTABLE_KINDS', {}):
            broken = reader.online_vehicles(world(unit_index=2, vtable=reader.TRUCK_VTABLE).read, BASE)[0]
            self.assertEqual(broken['kind'], 'bike')

    def test_no_actor_is_the_f3_blocker_evidence(self):
        vehicle = reader.online_vehicles(world(actor_id=reader.NO_ACTOR).read, BASE)[0]
        self.assertEqual(vehicle['game_actor_id'], '0x1fffff')
        self.assertFalse(vehicle['game_actor_valid'])
        zero = reader.online_vehicles(world(actor_id=0).read, BASE)[0]
        self.assertFalse(zero['game_actor_valid'])

    @unittest.skipUnless(GAMELAYOUT.exists(), 'mod/gamelayout.h is not here')
    def test_reader_constants_match_gamelayout(self):
        text = GAMELAYOUT.read_text()
        self.assertIn(f'Slot={reader.VEHICLE_MANAGER:#x}', text)
        self.assertIn(f'Units={reader.VEHICLE_UNITS:#x}', text)
        self.assertIn(f'Id={reader.ACTOR_GAME_ID:#x}', text)
        self.assertIn(f'Actor={reader.VEHICLE_ACTOR:#x}', text)
        self.assertIn(f'ActorId={reader.ENTITY_ACTOR_ID:#x}', text)
        self.assertIn(f'DSVehicleTruck {{ constexpr uint64_t Vtable={reader.TRUCK_VTABLE:#x}', text)
        self.assertIn(f'DSVehicleMotorbike {{ constexpr uint64_t Vtable={reader.BIKE_VTABLE:#x}', text)
        self.assertIn(f'DSVehicleSpeedCar {{ constexpr uint64_t Vtable={reader.CAR_VTABLE:#x}', text)
        self.assertRegex(text, r'enum class EVehicleType\s*:\s*uint32_t\s*\{\s*None=0,\s*SpeedCar=1,\s*Truck=2,\s*Motorbike=3\s*\}')
        self.assertEqual(dict(reader.KINDS), {'truck': 2, 'bike': 3})

    @unittest.skipUnless(DRIVENATIVE.exists(), 'mod/drivenative.h is not here')
    def test_reader_constants_match_drivenative(self):
        text = DRIVENATIVE.read_text()
        for name, value in (('HasDriver', reader.VEHICLE_HAS_DRIVER),
                            ('RideState', reader.VEHICLE_RIDE_STATE),
                            ('Input', reader.VEHICLE_INPUT),
                            ('DriverId', reader.VEHICLE_DRIVER_ID),
                            ('InSteer', reader.INPUT_STEER)):
            match = re.search(rf'\b{name}=(0x[0-9a-fA-F]+)\b', text)
            self.assertIsNotNone(match, f'{name} missing from mod/drivenative.h')
            self.assertEqual(int(match.group(1), 16), value, name)

    def _put_full_vehicle(self, m, actor, entity, string_addr, in_addr, vid='ydrive-201',
                          actor_id=0x2000a, entity_actor_id=0x2000a, backref=None,
                          flags=0x1000, vtable=reader.TRUCK_VTABLE, pos=(10.0, 20.0, 30.0),
                          yaw=30.0, steer=0.65, has_driver=1, ride_state=2, driver_id=0x20001):
        m.put(actor + reader.ACTOR_LIVE, bytes([1]))
        m.put_u32(actor + reader.ACTOR_GAME_ID, actor_id)
        m.put_u32(actor + reader.ACTOR_FLAGS, flags)
        m.put_u64(actor + reader.ACTOR_ID, string_addr)
        m.put_u32(string_addr - 8, len(vid))
        m.put(string_addr, vid.encode())
        m.put_u64(actor + reader.ACTOR_ENTITY, entity + reader.WEAK_BIAS)
        m.put_u64(entity, BASE + vtable)
        m.put(entity + reader.ENTITY_POSITION, struct.pack('<3d', *pos))
        m.put(entity + reader.ENTITY_ROTATION, struct.pack('<9f', *_rot_yaw(yaw)))
        m.put_u32(entity + reader.ENTITY_ACTOR_ID, entity_actor_id)
        m.put_u64(entity + reader.VEHICLE_ACTOR, actor if backref is None else backref)
        m.put(entity + reader.VEHICLE_HAS_DRIVER, struct.pack('<i', has_driver))
        m.put(entity + reader.VEHICLE_RIDE_STATE, struct.pack('<i', ride_state))
        m.put_u32(entity + reader.VEHICLE_DRIVER_ID, driver_id)
        m.put_u64(entity + reader.VEHICLE_INPUT, in_addr)
        if in_addr:
            m.put(in_addr + reader.INPUT_STEER, struct.pack('<f', steer))

    def test_reads_steering_yaw_driver_state_and_exact_local_actor_identity(self):
        m = FakeMemory()
        manager, unit, actors = 0x1000, 0x2000, 0x3000
        m.put_u64(BASE + reader.VEHICLE_MANAGER, manager)
        m.put_u64(manager + reader.VEHICLE_UNITS + 8 * 2, unit)
        m.put_u32(unit + reader.UNIT_ACTOR_COUNT, 2)
        m.put_u64(unit + reader.UNIT_ACTORS, actors)
        m.put_u64(actors, 0x4000)
        m.put_u64(actors + 8, 0x4800)
        self._put_full_vehicle(m, 0x4000, 0x5000, 0x6000, 0x7000, vid='ydrive-201',
                               actor_id=0x2000a, entity_actor_id=0x2000a, yaw=30.0, steer=0.65,
                               has_driver=1, driver_id=0x20001, flags=0x1000)
        self._put_full_vehicle(m, 0x4800, 0x5800, 0x6800, 0x7800, vid='y7a',
                               actor_id=0x2000b, entity_actor_id=0x2000b, yaw=-45.0, steer=0.0,
                               has_driver=0, driver_id=reader.NO_ACTOR, flags=0x80001000)
        row = reader.sample(m.read, BASE, 0x5000, m.read, BASE, 'ydrive-201',
                            include_online=True, include_host_online=True)
        self.assertNotIn('errors', row)
        h = row['host']
        self.assertAlmostEqual(h['yaw_deg'], 30.0, places=2)
        self.assertAlmostEqual(h['steer'], 0.65, places=3)
        self.assertEqual((h['has_driver'], h['driver_id'], h['driver_id_valid']), (1, '0x20001', True))
        self.assertTrue(h['actor_id_valid'] and h['game_actor_valid'] and h['actor_id_matches'] and h['backref_matches'])
        f = row['follower']
        self.assertEqual((f['id'], f['actor_id'], f['game_actor_id'], f['used']), ('ydrive-201', '0x2000a', '0x2000a', False))
        self.assertAlmostEqual(f['steer'], 0.65, places=3)
        self.assertTrue(f['actor_id_matches'] and f['backref_matches'])
        self.assertEqual([v['id'] for v in row['online']], ['ydrive-201', 'y7a'])
        self.assertEqual([v['id'] for v in row['host_online']], ['ydrive-201', 'y7a'])
        parked = row['online'][1]
        self.assertEqual((parked['has_driver'], parked['driver_id'], parked['used']), (0, '0x1fffff', True))
        self.assertAlmostEqual(parked['yaw_deg'], -45.0, places=2)

    def test_mutant_actor_id_sentinel_mismatch_above_21bit_and_bad_backref_rejected(self):
        cases = [
            dict(actor_id=reader.NO_ACTOR, entity_actor_id=reader.NO_ACTOR, want_match=False, want_backref=True),
            dict(actor_id=0, entity_actor_id=0, want_match=False, want_backref=True),
            dict(actor_id=0x200001, entity_actor_id=0x200001, want_match=False, want_backref=True),
            dict(actor_id=0x2000a, entity_actor_id=0x2000b, want_match=False, want_backref=True),
            dict(actor_id=0x2000a, entity_actor_id=0x4000, want_match=False, want_backref=True),   # pointer vs id
            dict(actor_id=0x2000a, entity_actor_id=0x2000a, backref=0x9999, want_match=True, want_backref=False),
            dict(actor_id=0x2000a, entity_actor_id=0x2000a, backref=0, want_match=True, want_backref=False),
        ]
        for case in cases:
            with self.subTest(case=case):
                m = FakeMemory()
                m.put_u64(BASE + reader.VEHICLE_MANAGER, 0x1000)
                m.put_u64(0x1000 + reader.VEHICLE_UNITS + 8 * 2, 0x2000)
                m.put_u32(0x2000 + reader.UNIT_ACTOR_COUNT, 1)
                m.put_u64(0x2000 + reader.UNIT_ACTORS, 0x3000)
                m.put_u64(0x3000, 0x4000)
                self._put_full_vehicle(m, 0x4000, 0x5000, 0x6000, 0x7000, vid='y1',
                                       actor_id=case['actor_id'], entity_actor_id=case['entity_actor_id'],
                                       backref=case.get('backref'))
                v = reader.online_vehicles(m.read, BASE)[0]
                self.assertEqual(v['actor_id_matches'], case['want_match'])
                self.assertEqual(v['backref_matches'], case['want_backref'])
                self.assertFalse(smoke.exact_local_actor_ok(v, expected_kind='truck'))

    def test_unreadable_or_nonfinite_steer_is_none(self):
        m = FakeMemory()
        m.put_u64(BASE + reader.VEHICLE_MANAGER, 0x1000)
        m.put_u64(0x1000 + reader.VEHICLE_UNITS + 8 * 2, 0x2000)
        m.put_u32(0x2000 + reader.UNIT_ACTOR_COUNT, 1)
        m.put_u64(0x2000 + reader.UNIT_ACTORS, 0x3000)
        m.put_u64(0x3000, 0x4000)
        self._put_full_vehicle(m, 0x4000, 0x5000, 0x6000, 0x7000, steer=float('nan'))
        v_nan = reader.online_vehicles(m.read, BASE)[0]
        self.assertIsNone(v_nan['steer'])
        self._put_full_vehicle(m, 0x4000, 0x5000, 0x6000, 0, steer=0.5)
        v_null = reader.online_vehicles(m.read, BASE)[0]
        self.assertIsNone(v_null['steer'])

    def test_main_all_online_and_host_online_flags(self):
        m = world(actor_id=0x2000a, follower_id='ydrive-201')
        class FakeProc:
            def __init__(self, pid): self.base = BASE
            def read(self, addr, size): return m.read(addr, size)
            def close(self): pass
        out = io.StringIO()
        with mock.patch.object(reader, 'Process', FakeProc), redirect_stdout(out):
            reader.main(['1', '0x5000', '2', '--follower', 'ydrive-201', '--all-online', '--host-online'])
        payload = json.loads(out.getvalue())
        self.assertEqual(payload['follower']['id'], 'ydrive-201')
        self.assertEqual([v['id'] for v in payload['online']], ['ydrive-201'])
        self.assertEqual([v['id'] for v in payload['host_online']], ['ydrive-201'])

    def test_non_online_and_dead_actors_are_ignored(self):
        self.assertEqual(reader.online_vehicles(world(flags=0x0000).read, BASE), [])
        self.assertEqual(reader.online_vehicles(world(live=0).read, BASE), [])
        self.assertEqual(reader.online_vehicles(world(follower_id='ydebug-201').read, BASE)[0]['id'], 'ydebug-201')
        self.assertIsNone(reader.follower_of(reader.online_vehicles(world(follower_id='ydebug-201').read, BASE)))

    def test_sample_records_both_sides(self):
        m = world()
        row = reader.sample(m.read, BASE, 0x5000, m.read, BASE, 'ydrive-201')
        self.assertEqual(row['host']['pos'], [10.0, 20.0, 30.0])
        self.assertEqual(row['follower']['pos'], [10.0, 20.0, 30.0])
        self.assertEqual(row['follower']['kind'], 'truck')
        self.assertNotIn('errors', row)

    def test_capture_and_main_stop_on_stdin(self):
        stop = threading.Event()
        ticks = [0.0]
        def clock():
            return ticks[0]
        def one():
            if len(seen) == 2:
                stop.set()
            seen.append(ticks[0])
            return dict(host=dict(pos=[0.0, 0.0, 0.0]), follower=dict(pos=[0.0, 0.0, 0.0]))
        seen = []
        class FakeStop:
            def is_set(self): return stop.is_set()
            def wait(self, dt):
                ticks[0] += dt
                return stop.is_set()
        samples = reader.capture(one, seconds=30.0, interval=0.1, stop_event=FakeStop(), clock=clock)
        self.assertEqual(len(samples), 3)
        self.assertLess(samples[-1]['t'], 1.0)
        # End-to-end main() with --stop-on-stdin exits cleanly once stdin provides a line.
        m = world()
        class FakeProc:
            def __init__(self, pid): self.base = BASE
            def read(self, addr, size): return m.read(addr, size)
            def close(self): pass
        out = io.StringIO()
        with mock.patch.object(reader, 'Process', FakeProc), \
                mock.patch.object(sys, 'stdin', io.StringIO('stop\n')), \
                redirect_stdout(out):
            reader.main(['1', '0x5000', '2', '--follower', 'ydrive-201', '--seconds', '20', '--interval', '0.02', '--stop-on-stdin'])
        lines = [line for line in out.getvalue().splitlines() if line.strip()]
        self.assertEqual(lines[0], 'ready')
        payload = json.loads(lines[-1])
        self.assertGreaterEqual(len(payload['samples']), 1)
        self.assertEqual(payload['samples'][0]['follower']['kind'], 'truck')


class Registration(unittest.TestCase):
    def test_dskit_registers_it(self):
        self.assertIn('[vehfollow]="vehfollow_smoke.py 9vf"', (KIT / 'dskit').read_text())
        self.assertIn(' vehfollow ', (KIT / 'dskit').read_text())
        readme = ''.join(p.read_text() for p in [KIT.parent / 'README.md', *sorted((KIT.parent / 'docs').glob('*.md'))])
        self.assertIn('`vehfollow`', readme)
        self.assertIn('vehfollow', (KIT / 'smoke-areas.txt').read_text())


if __name__ == '__main__':
    unittest.main()
