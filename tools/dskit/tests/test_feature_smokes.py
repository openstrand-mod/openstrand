"""Offline coverage for group smoke plans, state readers and failure handling."""
# The kit reads its settings once, at import: give it a throw-away config (state in a temp folder) before anything imports it.
import atexit, json as _json, os as _os, shutil as _shutil, tempfile as _tempfile
_CFG = _tempfile.mkdtemp(prefix='dskit-test-'); atexit.register(_shutil.rmtree, _CFG, True)
with open(_os.path.join(_CFG, 'dskit.json'), 'w') as _f: _json.dump(dict(state=_os.path.join(_CFG, 'state')), _f)
for _k in ('DSKIT_STATE', 'DSKIT_SESSION', 'DSKIT_LIVE_LOCK'): _os.environ.pop(_k, None)
_os.environ['DSKIT_CONFIG'] = _os.path.join(_CFG, 'dskit.json')
import ast
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import feature_smoke as smoke
import groupstate as state


def offline_env():
    return {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'LAB_', 'DS_')) and k not in ('W', 'T', 'EV')}


class Plans(unittest.TestCase):
    def test_help_and_plans_need_no_session_or_mod_and_write_nothing(self):
        with tempfile.TemporaryDirectory() as folder:
            for name in smoke.FEATURES:
                for args in (['--help'], ['example', '--dry'], ['--plan']):
                    with self.subTest(name=name, args=args):
                        r = subprocess.run([sys.executable, '-B', str(KIT / (name + '_smoke.py')), *args],
                            env=offline_env(), cwd=folder, capture_output=True, text=True, timeout=10)
                        self.assertEqual(r.returncode, 0, r.stderr)
                        if args == ['--help']:
                            self.assertIn('--dry', r.stdout)
                        else:
                            plan = json.loads(r.stdout)
                            self.assertEqual(plan['feature'], name)
                            self.assertEqual(plan['baseline'], smoke.BASELINES.get(name, 'ep3-28h'))
                            self.assertTrue(plan['assertions'])
                            self.assertTrue(plan['commands'])
                            self.assertIn(smoke.FEATURES[name][0], plan['config_keys'])
                            self.assertFalse(plan['live_verified'])
            self.assertEqual(list(Path(folder).iterdir()), [])

    def test_dskit_routes_help_and_dry_before_environment_or_live_setup(self):
        with tempfile.TemporaryDirectory() as folder:
            for name in smoke.FEATURES:
                for args in (['--help'], ['example', '--dry'], ['--plan']):
                    with self.subTest(name=name, args=args):
                        r = subprocess.run([str(KIT / 'dskit'), 'smoke', name, *args], env=offline_env(),
                                           cwd=folder, capture_output=True, text=True, timeout=10)
                        self.assertEqual(r.returncode, 0, r.stderr)
                        if args != ['--help']:
                            self.assertEqual(json.loads(r.stdout)['feature'], name)
            self.assertEqual(list(Path(folder).iterdir()), [])

    def test_bad_tags_and_unknown_options_refused_offline(self):
        for args in (['bad/tag', '--dry'], ["bad'quote", '--plan'], ['--no-such-option']):
            r = subprocess.run([sys.executable, '-B', str(KIT / 'signs_smoke.py'), *args], env=offline_env(), capture_output=True, text=True)
            self.assertEqual(r.returncode, 2, r.stderr)

    def test_registrations_have_distinct_new_prefixes_and_no_missing_helpers(self):
        table = (KIT / 'dskit').read_text()
        specs = dict(re.findall(r'\[(\w+)\]="(\S+\.py \w+)[^"]*"', table))
        prefixes = [specs[n].split()[1] for n in smoke.FEATURES]
        self.assertEqual(len(set(prefixes)), len(prefixes))
        for name in smoke.FEATURES:
            filename, prefix = specs[name].split()
            self.assertEqual(filename, name + '_smoke.py')
            self.assertEqual(sum(s.split()[1] == prefix for s in specs.values()), 1)
            source = (KIT / filename).read_text()
            tree = ast.parse(source)
            if name in smoke.RECORD_SHOTS:
                # A picture for the record only: no check may read it.
                for node in ast.walk(tree):
                    if isinstance(node, ast.Call) and isinstance(node.func, ast.Name) and node.func.id in ('check', 'judge'):
                        self.assertNotIn('shot', ast.unparse(node))
            else:
                self.assertNotRegex(source, r"ds\([^\n]*['\"]shot['\"]")
            self.assertIn('runtime.cleanup(mods, originals, check)', source)
            for node in ast.walk(tree):
                if isinstance(node, ast.Assign) and isinstance(node.value, ast.Constant) and any(isinstance(n, ast.Name) and n.id in ('READER', 'ONLINE') for n in node.targets):
                    compile(node.value.value, filename + ':embedded', 'exec')
        for name in ('feature_smoke.py', 'groupstate.py', 'lockers_read.py', 'zipline_records.py', 'vehicles2_read.py'):
            compile((KIT / name).read_text(), name, 'exec')
        self.assertIsInstance(json.loads((KIT / 'signkinds.json').read_text()), list)

    def test_hostile_is_registered_with_its_parts_and_the_second_slice_checks(self):
        self.assertIn('hostile', smoke.RECORD_SHOTS)
        self.assertIn(' hostile ', re.search(r'FEATURE_SMOKES="([^"]*)"', (KIT / 'dskit').read_text()).group(1))
        self.assertIn('HOSTILE_PARTS', smoke.FEATURES['hostile'][1])
        plan = smoke.plan('hostile', (KIT / 'hostile_smoke.py').read_text())
        for assertion in ('shove_landed_on_s1', 'second_shove_refused', 'job_published_with_pvp_rules', 'both_fetched_by_token',
                          'battery_landed_on_s1', 'battery_dropped_40pct_of_max_floor_20pct', 'stamina_unchanged_by_battery',
                          'battery_in_immunity_refused', 'score_attacker_landed_all_taken_0', 'score_victim_landed_0_taken_all',
                          'board_rows_carry_score', 'board_score_ms_is_row_ms', 'mod_board_score_logged'):
            self.assertIn(repr(assertion), plan['assertions'])
        self.assertTrue({'hostile', 'jobs', 'job_token', 'online_server', 'relay_mode', 'others'} <= set(plan['config_keys']))
        r = subprocess.run([str(KIT / 'dskit'), 'smoke', 'hostile', 'x', '--dry'], env=dict(offline_env(), HOSTILE_PARTS='shove'),
                           capture_output=True, text=True, timeout=10)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual((json.loads(r.stdout)['parts'], json.loads(r.stdout)['pvp']), (['shove'], None))

    def test_cpp_parser_keys_are_read_from_guard_not_comments(self):
        source = '// group_wrong\nstd::set<std::string>{"group_materials", "game_thread"}.count(kv.first)'
        self.assertEqual(smoke.config_keys(source), {'group_materials', 'game_thread'})
        with self.assertRaises(ValueError): smoke.config_keys('// unsupported parser')


class Vehicles2Plan(unittest.TestCase):
    def test_plan_names_the_three_switches_each_step_and_the_optional_push(self):
        r = subprocess.run([sys.executable, '-B', str(KIT / 'vehicles2_smoke.py'), 'example', '--dry'], env=offline_env(),
                           capture_output=True, text=True, timeout=10)
        self.assertEqual(r.returncode, 0, r.stderr)
        plan = json.loads(r.stdout)
        self.assertTrue({'others_vehicles', 'rider_pose', 'vehicle_push'} <= set(plan['config_keys']))
        joined = ' '.join(plan['assertions'])
        for name in ('keepout_logged', 'keepout_inside_at_most_a_tick', 'keepout_ends_outside', 'seated_mover_held',
                     'seated_is_vehicle_bit', 'seated_vehicle_type_truck', 'seated_at_cab_seat', 'carried_on_seat',
                     'height_back_logged', 'height_back_in_time', 'released_is_vehicle_clear', 'released_mover_free',
                     'set_down_on_ground', 'released_height_near_truck', 'released_not_falling'):
            self.assertIn(repr(name), joined)
        self.assertTrue(all(a.startswith("'push_") for a in plan['optional_assertions']))
        self.assertIn("'push_inside_at_most_a_tick'", plan['optional_assertions'])
        self.assertTrue(any("'shot'" in c for c in plan['commands']))

    def test_push_option_is_not_read_for_a_plan(self):
        env = dict(offline_env(), VEHICLES2_PUSH='maybe')
        r = subprocess.run([sys.executable, '-B', str(KIT / 'vehicles2_smoke.py'), 'example', '--dry'], env=env,
                           capture_output=True, text=True, timeout=10)
        self.assertEqual(r.returncode, 0, r.stderr)

    def test_native_prompt_plan_boards_the_local_follower_with_f(self):
        r = subprocess.run([sys.executable, '-B', str(KIT / 'vehicles2_smoke.py'), 'example', '--dry'],
                           env=dict(offline_env(), VEHICLES2_NATIVE_PROMPT='1'), capture_output=True, text=True, timeout=10)
        self.assertEqual(r.returncode, 0, r.stderr)
        plan = json.loads(r.stdout)
        self.assertTrue({'vehicle_drive', 'vehicle_drive_apply', 'parked_vehicles'} <= set(plan['config_keys']))
        self.assertTrue(any('vehicle_drive_apply=True' in configuration for configuration in plan['configuration']))
        joined = ' '.join(plan['assertions'])
        for name in ('native_follower_attached', 'native_drive_slot_active', 'native_follower_copy',
                     'native_follower_ydrive_host', 'native_follower_local_actor', 'native_follower_native_backing',
                     'native_follower_pose', 'native_target_published', 'native_target_proximity',
                     'native_target_kind_truck', 'native_offer_seen', 'native_board_pressed',
                     'boarded_through_use_vehicle', 'on_truck'):
            self.assertIn(repr(name), joined)
        self.assertTrue(any(c == "ds(1, 'pad', f'key {BOARD_KEY} 300', 'wait 500')" for c in plan['commands']))

    def guard_plan(self, **env):
        r = subprocess.run([sys.executable, '-B', str(KIT / 'vehicles2_smoke.py'), 'example', '--dry'],
                           env=dict(offline_env(), **env), capture_output=True, text=True, timeout=10)
        self.assertEqual(r.returncode, 0, r.stderr)
        return json.loads(r.stdout)

    def test_camera_guard_plan_opts_in_the_visitor_only_and_names_the_established_save_path(self):
        plan = self.guard_plan(VEHICLES2_CAMERA_GUARD='1')
        guard = plan['camera_guard']
        self.assertTrue(guard['on']); self.assertFalse(guard['native_prompt'])
        self.assertEqual(guard['config'], dict(ride_camera=True, save_guard=True))
        self.assertEqual(guard['apply_slots'], [1])
        self.assertEqual(guard['save_path'], 'puppet.story save 1')
        self.assertTrue(guard['save_established'])
        # Apply off: the native follower is not promoted; the guard acceptance rides the unchanged J fallback.
        self.assertEqual(plan['apply']['vehicle_drive_apply'], [])
        self.assertTrue(any(c == "ds(1, 'pad', f'key {BOARD_KEY} 150', 'wait 300')" for c in plan['commands']))
        self.assertTrue({'ride_camera', 'save_guard'} <= set(plan['config_keys']))
        joined = ' '.join(plan['assertions'])
        for name in ('ride_camera_ready', 'save_guard_ready', 'camera_guard_visitor_only', 'ride_camera_on',
                     'ride_camera_active', 'ride_camera_parameter_truck', 'ride_camera_vehicle_identity',
                     'ride_camera_feeds', 'ride_camera_no_write_failures', 'save_guard_on', 'ride_camera_stopped',
                     'ride_camera_no_feeds_after_stop', 'save_guard_released_ride', 'save_guard_before_save_job',
                     'save_guard_ride_ends'):
            self.assertIn(repr(name), joined)
        self.assertIn("ds(1, 'cmd', 'puppet.story', 'state', '0')", plan['commands'])
        self.assertIn("ds(1, 'cmd', 'puppet.story', 'save', '1')", plan['commands'])
        # The config keys are applied under `CAMERA_GUARD and i == 1` (the visitor only), and the save is asked only in
        # the guard case: the default J fallback's commands are unchanged.
        tree = ast.parse((KIT / 'vehicles2_smoke.py').read_text())
        branch = next(n for n in ast.walk(tree) if isinstance(n, ast.If)
                      and 'CAMERA_GUARD' in ast.unparse(n.test) and 'i == 1' in ast.unparse(n.test))
        self.assertIn('c.update(ride_camera=True, save_guard=True)', ast.unparse(branch))
        save_branch = next(n for n in ast.walk(tree) if isinstance(n, ast.If) and ast.unparse(n.test) == 'CAMERA_GUARD'
                           and any(isinstance(c, ast.Call) and isinstance(c.func, ast.Name) and c.func.id == 'ds'
                                   and 'puppet.story' in ast.unparse(c) and 'save' in ast.unparse(c) for c in ast.walk(n)))
        self.assertTrue(any(isinstance(c, ast.Call) and isinstance(c.func, ast.Name) and c.func.id == 'ds'
                            and "ds(1, 'cmd', 'puppet.story', 'save', '1')" == ast.unparse(c) for c in ast.walk(save_branch)))

    def test_bike_plan_names_the_debug_bike_staging_and_its_seat(self):
        plan = self.guard_plan(VEHICLES2_KIND='bike')
        self.assertEqual((plan['kind']['name'], plan['kind']['ride']), ('bike', 1))
        joined = ' '.join(plan['assertions'])
        for name in ('host_goto_bike', 'visitor_goto_bike', 'host_vehicle_spawned', 'host_vehicle_pose',
                     'seated_vehicle_type_bike', 'seated_at_bike_seat', 'native_target_kind_bike'):
            self.assertIn(repr(name), joined)
        self.assertIn('debug_menu', plan['config_keys'])

    def test_save_flow_plan_names_the_established_pause_save_and_the_reload(self):
        plan = self.guard_plan(VEHICLES2_CAMERA_GUARD='1', VEHICLES2_SAVE_FLOW='1')
        self.assertTrue(plan['save_flow']['on'])
        self.assertIn('storyplay.save', plan['save_flow']['pause_menu'])
        joined = ' '.join(plan['assertions'])
        for name in ('pause_reboarded', 'pause_save_completed', 'pause_save_released_ride', 'pause_save_set_down',
                     'pause_save_ride_ends', 'pause_save_camera_stopped', 'pause_save_checkpoint_readable',
                     'reload_launched', 'reload_auto_load_asked', 'reload_in_world', 'reload_position_restored',
                     'reload_not_in_vehicle'):
            self.assertIn(repr(name), joined)
        self.assertIn('auto_load', plan['config_keys'])

    def test_camera_guard_off_keeps_the_defaults_and_the_j_fallback(self):
        plan = self.guard_plan()
        self.assertFalse(plan['camera_guard']['on'])
        self.assertEqual(plan['camera_guard']['config'], {})
        self.assertEqual(plan['camera_guard']['apply_slots'], [])
        self.assertEqual(plan['apply']['vehicle_drive_apply'], [])
        # No native staging (apply off): boarding stays the unchanged J path.
        self.assertTrue(any(c == "ds(1, 'pad', f'key {BOARD_KEY} 150', 'wait 300')" for c in plan['commands']))
        native = self.guard_plan(VEHICLES2_NATIVE_PROMPT='1')
        self.assertFalse(native['camera_guard']['on'])
        self.assertEqual(native['camera_guard']['config'], {})
        self.assertEqual(native['apply']['vehicle_drive_apply'], [1])
        self.assertIn('native_follower_attached', ' '.join(native['assertions']))

    def test_camera_guard_with_the_native_staging_keeps_both_visitor_opt_ins(self):
        plan = self.guard_plan(VEHICLES2_CAMERA_GUARD='1', VEHICLES2_NATIVE_PROMPT='1')
        guard = plan['camera_guard']
        self.assertTrue(guard['on'] and guard['native_prompt'])
        self.assertEqual(guard['apply_slots'], [1])
        self.assertEqual(plan['apply']['vehicle_drive_apply'], [1])
        self.assertTrue({'vehicle_drive', 'vehicle_drive_apply', 'parked_vehicles', 'ride_camera', 'save_guard'}
                        <= set(plan['config_keys']))
        self.assertTrue(any('vehicle_drive_apply=True' in configuration for configuration in plan['configuration']))
        self.assertTrue(any(c == "ds(1, 'pad', f'key {BOARD_KEY} 300', 'wait 500')" for c in plan['commands']))
        self.assertIn("ds(1, 'cmd', 'puppet.story', 'save', '1')", plan['commands'])


class LockersDiscovery(unittest.TestCase):
    def dry(self, **env):
        return subprocess.run([sys.executable, '-B', str(KIT / 'lockers_smoke.py'), 'example', '--dry'], env=dict(offline_env(), **env),
                              capture_output=True, text=True, timeout=10)

    def test_plain_plan_has_no_discovery(self):
        r = self.dry()
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertNotIn('discovery', json.loads(r.stdout))

    def test_default_sequence_first_page_then_share_locker(self):
        r = self.dry(LOCKER_DISCOVER='1')
        self.assertEqual(r.returncode, 0, r.stderr)
        d = json.loads(r.stdout)['discovery']
        self.assertEqual(d['entries'], ['share:5'])   # 4 DOWNs from Take on Orders land on Entrust Cargo; Share Locker is 5
        self.assertEqual(d['downs'], 8)
        self.assertEqual(d['tabs'], ['tap E', 'tap Q', 'press RB 150', 'press LB 150'])
        steps = d['steps']
        self.assertEqual(steps[0], dict(shot='disc-top-00-first', keys=[], what=steps[0]['what']))
        names = [s['shot'] for s in steps]
        self.assertEqual(len(set(names)), len(names))
        for entry, downs in (('share', 5),):
            mine = [s for s in steps if s['shot'].startswith(f'disc-{entry}-')]
            self.assertEqual(len(mine), 3 + 8 + 4 + 1)
            self.assertEqual([s['shot'] for s in mine], sorted(s['shot'] for s in mine))   # NN keeps the order
            for s in mine: self.assertRegex(s['shot'], rf'^disc-{entry}-\d\d-\w+$')
            self.assertEqual(mine[0]['keys'], [])   # no UPs by default: the list wraps
            self.assertEqual(mine[1]['keys'], ['tap DOWN', 'wait 700'] * downs)
            self.assertEqual(mine[2]['keys'], ['tap ENTER', 'wait 2500'])
            self.assertTrue(all(s['keys'] == ['tap DOWN', 'wait 700'] for s in mine[3:11]))
            self.assertEqual([s['keys'][0] for s in mine[11:15]], d['tabs'])
            self.assertEqual([s['shot'][-5:] for s in mine[11:15]], ['-tabE', '-tabQ', 'tabRB', 'tabLB'])
            self.assertEqual(mine[-1]['keys'], ['tap ESC', 'wait 1500'])
            self.assertTrue(mine[-1]['back'])
            self.assertEqual(sum(bool(s.get('back')) for s in mine), 1)

    def test_entries_downs_and_tabs_are_configurable(self):
        r = self.dry(LOCKER_DISCOVER='1', LOCKER_DISCOVER_ENTRIES='Shared:3', LOCKER_DISCOVER_DOWNS='2', LOCKER_DISCOVER_TABS='tap Z; press LB')
        self.assertEqual(r.returncode, 0, r.stderr)
        steps = json.loads(r.stdout)['discovery']['steps']
        self.assertEqual([s['shot'] for s in steps], ['disc-top-00-first', 'disc-shared-00-top', 'disc-shared-01-pick', 'disc-shared-02-enter',
                                                      'disc-shared-03-down1', 'disc-shared-04-down2', 'disc-shared-05-tabZ', 'disc-shared-06-tabLB',
                                                      'disc-shared-07-back'])
        self.assertEqual(steps[2]['keys'], ['tap DOWN', 'wait 700'] * 3)

    def test_menu_put_steps(self):
        put = json.loads(self.dry().stdout)['put']   # Share Locker, Donate, the crate row, ENTER (COMMAND), ENTER (placed), Confirm candidates
        self.assertEqual([x['shot'] for x in put['steps']], ['disc-00-share', 'disc-01-donate', 'disc-02-row', 'disc-03-command', 'disc-04-place'])
        self.assertEqual(put['steps'][0]['keys'], ['wait 2000'] + ['tap DOWN', 'wait 700'] * 5 + ['tap ENTER', 'wait 2500'])
        self.assertEqual(put['steps'][2]['keys'], ['tap DOWN', 'wait 700'] * 9)
        self.assertEqual([put['steps'][i]['keys'] for i in (3, 4)], [['tap ENTER', 'wait 1500'], ['tap ENTER', 'wait 2000']])
        self.assertEqual(put['moves'], [])
        # click Confirm, LEFT to OK on 'You will not be able to reclaim any cargo...', ENTER.
        self.assertEqual([x['keys'][0] for x in put['confirms']], ['point 0.234 0.80 1500 LMB', 'tap LEFT', 'tap ENTER'])
        self.assertEqual([x['shot'] for x in put['confirms']], [f'disc-04-confirm-{i}' for i in range(3)])
        # Leaving asks 'Changes will be undone'; OK discards. Cancel is highlighted: ENTER keeps the change.
        self.assertEqual([x['keys'][0] for x in put['cancel']], ['tap ESC', 'tap ENTER'])
        self.assertEqual(json.loads(self.dry(LOCKER_PUT_ROW='3').stdout)['put']['steps'][2]['keys'], ['tap DOWN', 'wait 700'] * 3)
        moved = json.loads(self.dry(LOCKER_PUT_MOVE='click L; press Y 150').stdout)['put']
        self.assertEqual([x['keys'][0] for x in moved['moves']], ['click L', 'press Y 150'])
        self.assertEqual([x['shot'] for x in moved['steps']], ['disc-00-share', 'disc-01-donate', 'disc-02-row'])
        confirms = json.loads(self.dry(LOCKER_PUT_CONFIRM='tap X').stdout)['put']['confirms']
        self.assertEqual([x['keys'] for x in confirms], [['tap X', 'wait 2500']])
        for env in (dict(LOCKER_PUT_ROW='nine'), dict(LOCKER_PUT_MOVE='key LMB'), dict(LOCKER_PUT_CONFIRM='mouse 1 2 3'), dict(LOCKER_PUT_CONFIRM=';')):
            with self.subTest(env=env):
                r = self.dry(**env); self.assertNotEqual(r.returncode, 0); self.assertNotIn('Traceback', r.stderr)

    def test_menu_take_steps(self):
        take = json.loads(self.dry().stdout)['take']   # the visitor: Share Locker, Claim Cargo, a row, ENTER, ENTER, the put's confirms
        self.assertEqual([x['shot'] for x in take['steps']], ['disc-00-share', 'disc-01-claim', 'disc-02-row', 'disc-03-command', 'disc-04-take'])
        self.assertEqual(take['steps'][1]['keys'], ['tap DOWN', 'wait 700', 'tap ENTER', 'wait 2500'])
        self.assertEqual(take['steps'][2]['keys'], ['tap DOWN', 'wait 700'])   # default row 1: the host's case below the stand-in's
        self.assertEqual([x['keys'][0] for x in take['confirms']], ['point 0.234 0.80 1500 LMB', 'tap LEFT', 'tap ENTER'])
        self.assertEqual(json.loads(self.dry(LOCKER_TAKE_ROW='2').stdout)['take']['steps'][2]['keys'], ['tap DOWN', 'wait 700'] * 2)
        r = self.dry(LOCKER_TAKE_ROW='x'); self.assertNotEqual(r.returncode, 0); self.assertNotIn('Traceback', r.stderr)

    def test_a_page_further_in(self):
        r = self.dry(LOCKER_DISCOVER='1', LOCKER_DISCOVER_ENTRIES='share:5>1', LOCKER_DISCOVER_DOWNS='2', LOCKER_DISCOVER_TABS='tap E')
        self.assertEqual(r.returncode, 0, r.stderr)
        d = json.loads(r.stdout)['discovery']
        self.assertEqual(d['entries'], ['share:5>1'])
        steps = d['steps']
        self.assertEqual([s['shot'] for s in steps], ['disc-top-00-first', 'disc-sharex1-00-top', 'disc-sharex1-01-pick', 'disc-sharex1-02-enter',
                                                      'disc-sharex1-03-pick1', 'disc-sharex1-04-enter1', 'disc-sharex1-05-down1', 'disc-sharex1-06-down2',
                                                      'disc-sharex1-07-tabE', 'disc-sharex1-08-right', 'disc-sharex1-09-left', 'disc-sharex1-10-pressY',
                                                      'disc-sharex1-11-pressX', 'disc-sharex1-12-back'])
        self.assertEqual(steps[2]['keys'], ['tap DOWN', 'wait 700'] * 5)
        self.assertEqual(steps[4]['keys'], ['tap DOWN', 'wait 700'])
        self.assertEqual(steps[5]['keys'], ['tap ENTER', 'wait 2500'])
        self.assertEqual([steps[i]['keys'][0] for i in range(9, 13)], ['tap RIGHT', 'tap LEFT', 'press Y 150', 'press X 150'])
        self.assertEqual((steps[-1]['back'], steps[-1]['tries']), (True, 4))   # one more ESC per level further in
        for bad in ('share:5>', 'share:>1', 'share:5>1>1>1>1', 'share:5>x'):
            with self.subTest(bad=bad):
                r = self.dry(LOCKER_DISCOVER='1', LOCKER_DISCOVER_ENTRIES=bad)
                self.assertNotEqual(r.returncode, 0); self.assertNotIn('Traceback', r.stderr)

    def test_bad_settings_refused_without_a_traceback(self):
        for env in (dict(LOCKER_DISCOVER_ENTRIES='private'), dict(LOCKER_DISCOVER_ENTRIES='a/b:2'), dict(LOCKER_DISCOVER_ENTRIES=','),
                    dict(LOCKER_DISCOVER_DOWNS='many'), dict(LOCKER_DISCOVER_TABS='key E 100')):
            with self.subTest(env=env):
                r = self.dry(LOCKER_DISCOVER='1', **env)
                self.assertNotEqual(r.returncode, 0)
                self.assertIn('LOCKER_DISCOVER_', r.stderr)
                self.assertNotIn('Traceback', r.stderr)

    def test_shots_only_in_discovery_and_it_replaces_the_put(self):
        source = (KIT / 'lockers_smoke.py').read_text()
        tree = ast.parse(source)
        functions = {n.name: n for n in ast.walk(tree) if isinstance(n, ast.FunctionDef)}
        def shots(node):
            return [c for c in ast.walk(node) if isinstance(c, ast.Call) and isinstance(c.func, ast.Name) and c.func.id == 'ds'
                    and len(c.args) > 1 and isinstance(c.args[1], ast.Constant) and c.args[1].value == 'shot']
        self.assertEqual(len(shots(tree)), len(shots(functions['discover'])))
        self.assertTrue(shots(functions['discover']))
        # discover is called only under `if DISCOVER:`, which ends in Discovered before the put's pad script.
        branch = next(n for n in ast.walk(tree) if isinstance(n, ast.If) and isinstance(n.test, ast.Name) and n.test.id == 'DISCOVER')
        self.assertIn("discover(0, 'disc')", ast.unparse(branch))
        self.assertIsInstance(branch.body[-1], ast.Raise)
        self.assertLess(branch.lineno, source[:source.index('pad(0, PUT)')].count('\n') + 1)
        calls = [n for n in ast.walk(tree) if isinstance(n, ast.Call) and isinstance(n.func, ast.Name) and n.func.id == 'discover']
        explore = [c for c in calls if len(c.args) == 2]
        self.assertEqual(len(explore), 2)   # the host, and the visitor with LOCKER_DISCOVER_SLOTS=0,1
        self.assertTrue(all(any(c is x for x in ast.walk(branch)) for c in explore))
        # The host's menu put runs its own steps through the same recorded runner, after the discovery branch.
        put = [c for c in calls if len(c.args) == 3]
        self.assertEqual([ast.unparse(c.args[1]) for c in put].count("'put'"), 4)   # steps, each Move To candidate, each Confirm candidate, the Cancel leave
        self.assertEqual([ast.unparse(c.args[1]) for c in put].count("'take'"), 3)  # the visitor's take: steps, each Confirm candidate, the Cancel leave
        self.assertEqual({ast.unparse(c.args[1]) for c in put}, {"'put'", "'take'"})
        self.assertTrue(all(c.lineno > branch.end_lineno for c in put))


class Memory:
    def __init__(self): self.data = {}
    def put(self, address, raw):
        self.data.update({address + i: b for i, b in enumerate(raw)})
    def pack(self, address, fmt, *values): self.put(address, struct.pack(fmt, *values))
    def read(self, address, size):
        try: return bytes(self.data[address + i] for i in range(size))
        except KeyError: raise OSError('unreadable')
    def pointer(self, address, value): self.pack(address, '<Q', value)
    def local(self):
        self.pointer(0x7bc7568, 0x1000)
        self.pack(0x1038, '<i', 1); self.pointer(0x1040, 0x2000); self.pointer(0x2000, 0x3000)
        self.pack(0x3088, '<I', 0); self.pointer(0x3070, 0x4000)


class Readers(unittest.TestCase):
    def test_short_read_and_corrupt_count_are_unknown(self):
        with self.assertRaises(ValueError): state.unpack(lambda a, n: b'', 1, '<Q')
        with self.assertRaises(ValueError): state.count(lambda a, n: struct.pack('<i', 5000), 1, 50)
        with self.assertRaises(OSError): state.pins(Memory().read, 0)

    def test_carrier_counts_only_cargo_held_by_the_local_carrier(self):
        m = Memory(); m.local()
        m.pointer(0x4000 + 0x54d0, 0x5000); m.pointer(0x5000, 0x3dd9750); m.pointer(0x5050, 0x6000)
        m.pack(0x6010, '<i', 2); m.pointer(0x6018, 0x7000)
        m.pointer(0x7000, 0x8000); m.pointer(0x7008, 0x9000)
        m.pack(0x8001, '<B', 1); m.pack(0x9001, '<B', 10)  # gear slot never walked
        m.pack(0x8018, '<i', 1); m.pointer(0x8020, 0xa000); m.pointer(0xa000, 0xb000)
        m.pack(0xb010, '<i', 3); m.pointer(0xb018, 0xc000)
        for i in range(3):
            record = 0xd000 + i * 0x1000
            m.pointer(0xc000 + i * 8, record)
            m.pointer(record + 0x90, 0x8000 if i != 2 else 0xf100)
            m.pack(record + 0xc8, '<I', 123)
        m.pointer(0x8028, 0x6000); m.pointer(0xf128, 0x6666)
        self.assertEqual(state.carried(m.read, 0), {123: 2})
        m.pointer(0x5000, 1234)
        with self.assertRaisesRegex(ValueError, 'class differs'): state.carried(m.read, 0)

    def test_pins_keep_group_point_coordinates_and_reject_wrong_layout(self):
        m = Memory(); m.pointer(0x7bfd940, 0x1000)
        raw = bytearray(50 * 0x50)
        struct.pack_into('<3f', raw, 0x10, 1, 2, 3); struct.pack_into('<Q', raw, 0x20, 99)
        raw[0x2c] = 1; raw[0x2d] = 6; raw[0x4c] = 1; raw[0x4d] = 2
        m.put(0x6ef8, raw)
        self.assertEqual(state.pins(m.read, 0), [dict(id=99, group=1, point=2, at=(1, 2, 3))])
        raw[0x4d] = 10; m.put(0x6ef8, raw)
        with self.assertRaises(ValueError): state.pins(m.read, 0)

    def test_blood_and_caught_are_actual_state_and_invalid_gauges_fail(self):
        m = Memory(); m.local(); m.pointer(0x4000 + 0x54e0, 0x10000)
        m.pack(0x100c0, '<2f', 500, 1000)
        self.assertEqual(state.blood(m.read, 0)['rate'], .5)
        m.pack(0x4088, '<Q', 0)
        for index, value in ((0xc, 0), (0x12, 0x14), (0x25, 0)):
            m.pack(0x4000 + 0x4dc8 + index * 12, '<B', value)
        self.assertEqual(state.vitals(m.read, 0), dict(dead=False, caught=True))
        m.pack(0x100c0, '<2f', 1001, 1000)
        with self.assertRaises(ValueError): state.blood(m.read, 0)

    def test_supply_preserves_ownership_materials_and_repairs_separately(self):
        m = Memory(); m.pointer(0x7bf4960, 0x1000)
        m.pack(0x1000 + 0x56a258, '<i', 1); m.pointer(0x1000 + 0x56a260, 0x2000); m.pointer(0x2000, 0x3000)
        for off, fmt, values in ((0x30, '<I', [7]), (0x34, '<B', [6]), (0xb2, '<B', [2]), (0x84, '<I', [1]), (0xd8, '<f', [400])):
            m.pack(0x3000 + off, fmt, *values)
        m.pointer(0x3090, 0x4000); m.pack(0x4098, '<I', 3)
        m.pack(0x3210, '<6i', 0, 0, 50, 0, 0, 0)
        m.pack(0x3248, '<6i', 0, 0, 30, 0, 0, 0)
        m.pack(0x3260, '<6i', 0, 0, 10, 0, 0, 0)
        m.pack(0x3228, '<i', 1); m.pointer(0x3230, 0x5000); m.pack(0x5010, '<6i', 1, 2, 3, 4, 5, 6)
        got = state.supply(m.read, 0, 7)
        self.assertEqual([got[k][2] for k in ('own', 'net', 'repair', 'listed')], [50, 30, 10, 3])
        self.assertEqual(got['owner'], 2); self.assertEqual(got['durability'], 400)
        with self.assertRaises(ValueError): state.supply(m.read, 0, 8)


class Vehicles2Reader(unittest.TestCase):
    TRUCK = dict(pos=[100.0, 200.0, 50.0], rot=[0, -1, 0, 1, 0, 0, 0, 0, 1])   # heading 0: forward +x, right -y

    def rider_memory(self, raw=0x14, vtype=1.0, state=2):
        import vehicles2_read as v2
        m = Memory(); porter, mover, truck = 0x10000, 0x20000, 0x30000
        m.pack(porter + 0xc8, '<3d', 1.5, 2.5, 3.5); m.pack(porter + 0xe0, '<9f', 1, 0, 0, 0, 1, 0, 0, 0, 1)
        m.pointer(porter + 0xb0, mover); m.pointer(mover, v2.MOVER_CLASS); m.pack(mover + 0x720, '<B', state)
        m.pack(porter + 0x4dc8 + 12 * 0x19, '<B', raw); m.pack(porter + 0x470c + 12 * 0x1b, '<f', vtype)
        m.pointer(truck, 0x3e26790); m.pack(truck + 0xc8, '<3d', *self.TRUCK['pos']); m.pack(truck + 0xe0, '<9f', *self.TRUCK['rot'])
        return v2, m, porter

    def test_rider_reads_mover_is_vehicle_vehicle_type_and_entity_class(self):
        v2, m, porter = self.rider_memory()
        out = v2.rider(m.read, 0, porter, ['0x30000', '0x40000'])
        self.assertEqual(out['mover_state'], 2); self.assertTrue(out['mover_is_player_mover'])
        self.assertTrue(out['is_vehicle_bit']); self.assertTrue(out['is_vehicle']); self.assertEqual(out['vehicle_type'], 1.0)
        self.assertEqual(out['pos'], [1.5, 2.5, 3.5])
        self.assertEqual(out['entities']['0x30000']['vt'], 0x3e26790)
        self.assertIn('error', out['entities']['0x40000'])   # a vehicle gone is not a failed porter

    def test_is_vehicle_is_bit_4_and_the_games_predicate_is_reported_beside_it(self):
        v2, m, porter = self.rider_memory(raw=0x04)
        out = v2.rider(m.read, 0, porter)
        self.assertFalse(out['is_vehicle_bit']); self.assertFalse(out['is_vehicle'])
        self.assertTrue(v2.predicate(0x02)); self.assertTrue(v2.predicate(0x08)); self.assertFalse(v2.predicate(0x0c))

    def test_unreadable_porter_is_an_error_not_a_free_state(self):
        import vehicles2_read as v2
        with self.assertRaises(OSError): v2.rider(Memory().read, 0, 0x10000)

    def test_keep_out_box_is_the_mods(self):
        import vehicles2_read as v2
        t = self.TRUCK
        self.assertTrue(v2.in_box(t, v2.point(t, 0.3, 1.0, 1.0)))
        self.assertFalse(v2.in_box(t, v2.point(t, 1.65, 1.0, 1.0)))      # put out through the right side by the margin
        self.assertFalse(v2.in_box(t, v2.point(t, 0, 3.9, 1.0)))
        self.assertFalse(v2.in_box(t, v2.point(t, 0, 0, 3.4)))           # above the roof
        self.assertTrue(v2.in_box(t, v2.point(t, 0, 0, -0.4)))
        self.assertEqual([round(x, 6) for x in v2.local(t, v2.point(t, 0.43, 0.82, 1.94))], [0.43, 0.82, 1.94])
        self.assertAlmostEqual(v2.heading(t), 0.0)
        self.assertAlmostEqual(v2.heading(dict(pos=[0, 0, 0], rot=[1, 0, 0, 0, 1, 0, 0, 0, 1])), 90.0)

    def test_overlap_is_separating_axes_across_the_ground(self):
        import vehicles2_read as v2
        t = self.TRUCK
        behind = dict(pos=[100.0 - 7.0, 200.0, 50.0], rot=t['rot'])      # 7.6 m long each: 0.6 m into it
        self.assertAlmostEqual(v2.overlap(behind, v2.TRUCK_BOX, t, v2.TRUCK_BOX), 0.6)
        apart = dict(pos=[100.0 - 7.7, 200.0, 50.0], rot=t['rot'])
        self.assertEqual(v2.overlap(apart, v2.TRUCK_BOX, t, v2.TRUCK_BOX), 0.0)
        above = dict(pos=[100.0, 200.0, 54.0], rot=t['rot'])
        self.assertEqual(v2.overlap(above, v2.TRUCK_BOX, t, v2.TRUCK_BOX), 0.0)
        flat = [100.0 - 7.0, 200.0, 50.0] + t['rot']                      # a watch sample's flat form
        self.assertAlmostEqual(v2.overlap(flat, v2.TRUCK_BOX, t, v2.TRUCK_BOX), 0.6)
        self.assertEqual(v2.upright(t), 1)

    def test_longest_run_times_each_stretch_to_the_first_sample_out(self):
        import vehicles2_read as v2
        self.assertEqual(v2.longest_run([0, .01, .02, .05, .06], [False, True, True, False, False]), (.05 - .01, 1, True))
        longest, runs, ended = v2.longest_run([0, .1, .2], [False, False, True])
        self.assertEqual((runs, ended), (1, False))
        self.assertEqual(v2.longest_run([0, 1], [False, False]), (0.0, 0, True))

    def test_reload_rule_accepts_the_set_down_place_and_the_seat_mutant_fails(self):
        import vehicles2_read as v2
        expected = [1052.0, 410.0, 143.0]
        self.assertTrue(v2.reload_verdict([1052.4, 410.2, 143.1], expected)['ok'])
        # The mutant: the save captured the cab seat instead, about 2 m from the set-down place. The check must fail.
        seat = [1050.6, 410.9, 144.2]
        verdict = v2.reload_verdict(seat, expected)
        self.assertFalse(verdict['ok'])
        self.assertGreater(verdict['flat_m'], 1.0)
        self.assertFalse(v2.reload_verdict(None, expected)['ok'])

    def test_kind_of_reads_the_bike_and_truck_vtables(self):
        import vehicles2_read as v2
        self.assertEqual(v2.kind_of(dict(vt=0x3e25db8)), 'bike')
        self.assertEqual(v2.kind_of(dict(vt=0x3e26790)), 'truck')
        self.assertIsNone(v2.kind_of(dict(vt=0x1234)))
        self.assertEqual(v2.BIKE_SEAT, (0.0, -1.17, 0.1))


class NativeScripts(unittest.TestCase):
    def test_readers_find_groupstate_when_run_isolated_from_another_folder(self):
        # The smokes run them with the Windows Python and -I, which leaves the script's folder off sys.path.
        with tempfile.TemporaryDirectory() as folder:
            for name in ('lockers_read.py', 'zipline_records.py', 'vehicles2_read.py', 'group_features_read.py'):
                with self.subTest(name=name):
                    r = subprocess.run([sys.executable, '-I', str(KIT / name)], cwd=folder, capture_output=True, text=True, timeout=20)
                    self.assertNotIn('ModuleNotFoundError', r.stderr)

    def test_lockers_reader_signed_in_is_the_login_step_and_missions_are_listed(self):
        import lockers_read
        m = Memory()
        m.pointer(0x7c16740, 0x1000); m.pack(0x1008, '<I', 3); m.pack(0x1038, '<B', 7)
        m.pointer(0x7c0aff8, 0x2000); m.pointer(0x2058, 0x2100); m.pointer(0x2100, 0x3000)
        m.pack(0x3000, '<i', 0); m.pointer(0x3008, 0)
        m.pack(0x3050, '<i', 1); m.pointer(0x3058, 0x4000); m.pointer(0x4000, 0x5000)
        m.put(0x3448, bytes(0x30)); m.pack(0x3448, '<i', 9000); m.pack(0x3450, '<i', 1000); m.pack(0x346c, '<B', 0)
        entry = bytearray(0x98)
        struct.pack_into('<QHBBHHiBxxxiiii', entry, 0, 5, 2, 2, 0, 1, 22123, 226, 2, 77, -1, -1, 0)
        struct.pack_into('<Q', entry, 0x38, 0x6000); m.put(0x5000, bytes(entry)); m.put(0x6000, b'abc\0' + bytes(92))
        m.pointer(0x7bf4960, 0x7000); m.pack(0x7000 + 0x56a258, '<I', 1); m.pointer(0x7000 + 0x56a260, 0x8000); m.pointer(0x8000, 0x9000)
        m.pack(0x9370, '<i', 226); m.pack(0x9030, '<I', 77); m.pack(0x9034, '<B', 8); m.pack(0x9040, '<3d', 1, 2, 3)
        out = lockers_read.missions(m.read, 0, 226)
        self.assertIs(out['signed_in'], True); self.assertEqual(out['m46c'], 0); self.assertEqual(out['find_in_ms'], 8000)
        self.assertEqual(out['handed_count'], 1)
        self.assertEqual({k: out['handed'][0][k] for k in ('id', 'mt', 'omt', 'area', 'qid', 'sid')},
                         dict(id='abc', mt='LostObject', omt='Private', area=22123, qid=226, sid=77))
        self.assertEqual(out['facilities'], [dict(construction=77, type=8, at=[1.0, 2.0, 3.0])])
        m.pack(0x1038, '<B', 5)
        self.assertIs(lockers_read.missions(m.read, 0)['signed_in'], False)

    def test_supply_key_is_the_mods_level_key(self):
        # The mod keyed structure cxnh5KeW9QT2V as 706550595696324 (groupevents::levelKey).
        tree = ast.parse((KIT / 'supply_smoke.py').read_text())
        function = next(n for n in tree.body if isinstance(n, ast.FunctionDef) and n.name == 'level_key')
        scope = {}; exec(compile(ast.Module([function], []), 'supply_smoke.py', 'exec'), scope)
        self.assertEqual(scope['level_key']('cxnh5KeW9QT2V'), 706550595696324)


class Lifecycle(unittest.TestCase):
    def runtime(self, folder):
        runtime = smoke.Runtime.__new__(smoke.Runtime)
        runtime.name = 'handover'; runtime.base = 'test'; runtime.notes = str(folder / 'notes')
        runtime.ev = folder / 'evidence'; runtime.ev.mkdir()
        runtime.cwd = folder; runtime.lab = folder / 'slots'; runtime.tools = KIT
        runtime.active = {}; runtime.started = []; runtime.helpers = []; runtime.ending = {}
        return runtime

    def test_group_config_drops_old_feature_and_partner_switches(self):
        original = dict(session=8, provider='real', peer='x', server_world='old', group_rescue=True,
                        group_markers=True, handover_key=71, share_orders=True, test_mode={'blood': True})
        self.assertEqual(smoke.Runtime.config(json.dumps(original)), dict(session=8, provider='real'))

    def test_preflight_refuses_missing_feature_keys_before_any_subprocess(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder); (root / 'mod').mkdir()
            (root / 'mod/config.cpp').write_text('std::set<std::string>{"session"}.count(kv.first)')
            with patch.object(smoke.subprocess, 'run') as run:
                with self.assertRaisesRegex(RuntimeError, 'group_markers'):
                    smoke.Runtime('mappins', 'fresh', str(root / 'notes'), root, KIT, root,
                                  root / 'slots', root / 'helper')
                run.assert_not_called()
            self.assertFalse((root / 'slots').exists())

    def test_helper_directory_cannot_be_adopted_or_overwritten(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder); helper = root / 'helper'; helper.mkdir()
            with self.assertRaisesRegex(RuntimeError, 'directory used before'):
                smoke.Runtime('handover', 'fresh', str(root / 'notes'), root, KIT, root,
                              root / 'slots', helper)

    def test_failed_launch_is_not_treated_as_a_successful_wait(self):
        with tempfile.TemporaryDirectory() as folder:
            runtime = self.runtime(Path(folder))
            with patch.object(smoke.subprocess, 'run', return_value=subprocess.CompletedProcess([], 2, '', 'tag used before')):
                with self.assertRaisesRegex(RuntimeError, 'launch failed'): runtime.ds(0, 'testb', 'launch')
            self.assertEqual(runtime.started, [(0, 'testb')])

    def test_restart_uses_new_tag_without_changing_other_slots_identity(self):
        with tempfile.TemporaryDirectory() as folder:
            runtime = self.runtime(Path(folder))
            with patch.object(smoke.subprocess, 'run', return_value=subprocess.CompletedProcess([], 0, 'ok', '')) as run:
                runtime.ds(0, 'testb', 'launch'); runtime.ds(1, 'testb', 'launch')
                runtime.ds(1, 'testc', 'launch'); runtime.ds(0, 'testc', 'alive')
                self.assertEqual(run.call_args.args[0][4:6], ['testb', 'alive'])
            runtime.runfile(1, 'testc').write_text('{}')
            with self.assertRaisesRegex(RuntimeError, 'tag used before'): runtime.ds(1, 'testc', 'launch')

    def test_a_crash_keeps_the_servers_call_log(self):
        from types import SimpleNamespace
        for good in (True, False):
            with self.subTest(good=good), tempfile.TemporaryDirectory() as folder:
                folder = Path(folder); runtime = self.runtime(folder)
                trace = folder / 'calls.log'; trace.write_text('1 GET /x  -> 200 {}')
                runtime.slots = (0,); runtime.warm = None
                runtime.helpers = [(SimpleNamespace(poll=lambda: 0), folder / 'openstrand-server.exe')]
                mod = folder / 'm0'; mod.write_text('now'); checks = {}
                with patch.object(runtime, 'no_faults', return_value=good), \
                     patch.object(smoke.subprocess, 'run', return_value=subprocess.CompletedProcess([], 0, '{"ok": true}', '')):
                    runtime.cleanup([mod], ['original'], checks.__setitem__)
                self.assertIs(checks['no_fault_records_s0'], good)
                self.assertTrue(checks['trace_deleted'])
                self.assertNotIn('trace_kept', checks)
                self.assertFalse(trace.exists())
                self.assertEqual((folder / 'calls-crash.log').exists(), not good)
                self.assertEqual('trace_kept' in runtime.ending, not good)

    def test_cleanup_continues_after_stop_failure_and_rejects_old_crash_log(self):
        with tempfile.TemporaryDirectory() as folder:
            folder = Path(folder); runtime = self.runtime(folder)
            runtime.active = {0: 'testb'}; runtime.started = [(0, 'testb')]
            runtime.runfile(0, 'testb').write_text(json.dumps(dict(pid=111, created=222)))
            old = runtime.lab / 's0/redirect-data'; old.mkdir(parents=True)
            (old / 'crash-old.log').write_text('no fault')
            mod = folder / 'mod.json'; mod.write_text('changed')
            checks = {}
            def run(command, **kwargs):
                if 'snapshot_saves.py' in command: return subprocess.CompletedProcess(command, 0, '{"changes": []}', '')
                if 'stop' in command: raise OSError('stop failed')
                return subprocess.CompletedProcess(command, 0, '', '')
            with patch.object(smoke.subprocess, 'run', side_effect=run):
                runtime.cleanup([mod], ['original'], checks.__setitem__)
            self.assertFalse(checks['stop_s0_testb'])
            self.assertFalse(checks['no_fault_records_s0'])
            self.assertEqual(mod.read_text(), 'original')
            self.assertTrue(checks['saves_unchanged'])
            self.assertTrue(checks['verify_s1']); self.assertTrue(checks['ep1_restored_s1'])




class GroupPlayPlans(unittest.TestCase):
    NAMES = ('deathphoto', 'spectate', 'pullfree', 'together')

    def test_four_registered_main_paths_have_their_critical_assertions(self):
        expected = dict(
            deathphoto=('photo_held_15s', 'photo_no_body_removes', 'photo_no_leave', 'collapse_body_flags',
                        'lying_body_flags', 'alive_body_flags', 'death_stages_in_order', 'death_pose_counters'),
            spectate=('camera_probe_read', 'stack_ready', 'watch_pushed', 'stack_one_deeper', 'memory_top_is_pushed', 'pushed_camera_follows',
                      'camera_not_overridden', 'active_before_esc', 'esc_releases_input', 'esc_popped_once',
                      'esc_stack_top_restored', 'esc_restores_camera', 'range_popped', 'range_releases_input',
                      'range_restores_camera'),
            pullfree=('caught_eligible_in_memory', 'helper_within_3m', 'progress_float_up_bounded',
                      'progress_in_process_memory', 'progress_at_most_native_cap', 'receiver_no_blood_change',
                      'second_press_inside_10s', 'second_adds_no_assist', 'helper_no_blood_change'),
            together=('both_ready_at_same_start', 'both_count_down', 'both_running', 'route_together_true',
                      'elapsed_within_300ms', 'both_countdowns_complete'))
        for name in self.NAMES:
            with self.subTest(name=name):
                plan = smoke.plan(name, (KIT / (name + '_smoke.py')).read_text())
                joined = ' '.join(plan['assertions'])
                for assertion in expected[name]: self.assertIn(repr(assertion), joined)
                self.assertTrue({'provider', 'required', 'game_thread', 'puppet_probe', 'others', 'relay', 'relay_mode'} <= set(plan['config_keys']))
                self.assertIn('restore ep1', plan['ending'])
                self.assertIn('stop recorded games', plan['ending'])
        together = ast.parse((KIT / 'together_smoke.py').read_text())
        value = next(kw.value for node in ast.walk(together) if isinstance(node, ast.Call)
                     for kw in node.keywords if kw.arg == 'route_record_key')
        self.assertEqual(ast.literal_eval(value), 75)  # C++ config requires a numeric VK, not "K".

    def test_new_helpers_compile_and_windows_isolation_finds_sibling_modules(self):
        for name in ('group_play_read.py', 'group_play_smoke.py', 'group_play_route.py'):
            source = (KIT / name).read_text(); compile(source, name, 'exec')
        source = (KIT / 'group_play_read.py').read_text()
        self.assertLess(source.index('sys.path.insert'), source.index('from groupstate import'))
        # Importing helpers may never import kitenv or touch a game.
        r = subprocess.run([sys.executable, '-I', '-B', '-c',
                            "import sys; sys.path.insert(0, sys.argv[1]); import group_play_read, group_play_smoke, group_play_route, bossprobe_read; assert 'kitenv' not in sys.modules", str(KIT)],
                           env=offline_env(), capture_output=True, text=True, timeout=10)
        self.assertEqual(r.returncode, 0, r.stderr)


class BossProbeReader(unittest.TestCase):
    """bossprobe_read.py against synthetic memory (image base 0): the actor manager walk, the health candidate, the
    ranking and the memory scan."""
    def arena(self):
        m = Memory(); m.local()   # porter 0x4000
        m.pack(0x4000 + 0xc8, '<3d', 1000., 2000., 50.); m.pointer(0x4000 + 0xc0, 0)
        def cls(vt, name):   # a vtable whose slot 0 is `lea rax,[rip+record]; ret`, the record naming the class at +0x40
            getter, record, text = vt + 0x1000, vt + 0x2000, vt + 0x3000
            m.pointer(vt, getter); m.put(getter, b'\x48\x8d\x05' + struct.pack('<i', record - (getter + 7)) + b'\xc3')
            m.pointer(record + 0x40, text); m.put(text, name.encode().ljust(96, b'\0'))
        cls(0x100000, 'HumanoidEntity'); cls(0x110000, 'SoldierEntity'); cls(0x120000, 'Destructibility')
        def entity(at, vt, pos, full=None, damage=0., bonus=0.):
            m.pointer(at, vt); m.pack(at + 0xc8, '<3d', *pos); m.pack(at + 0x90, '<I', 0)
            for off in (0x70, 0x88, 0x178): m.pointer(at + off, 0)
            m.pointer(at + 0x58, 0)
            if full is None: m.pointer(at + 0xc0, 0); return
            d, res = at + 0x800, at + 0x900
            m.pointer(at + 0xc0, d); m.pointer(d, 0x120000); m.pointer(d + 0x30, res); m.pointer(res, 0)
            m.pack(d + 0x5c, '<f', 0.); m.pack(d + 0x68, '<ff', damage, bonus); m.pack(res + 0x24, '<f', full)
        m.pointer(0x7bbb8c0, 0x20000000); m.pack(0x20000000 + 0x440, '<i', 3); m.pointer(0x20000000 + 0x448, 0x20001000)
        units = {0: (0x3db71b8, [(0x21000000, 0x110000, (1010., 2000., 50.), 100.)] * 1 + [(0x21100000, 0x110000, (1020., 2000., 50.), 100.)]),
                 1: (0x3e00000, [(0x22000000, 0x100000, (1100., 2000., 55.), 4000.)]),
                 2: (0x3daf530, [(0x23000000, 0x110000, (1200., 2000., 50.), 5000.)])}   # a known kind, alone, stronger
        for i, (uvt, bodies) in units.items():
            unit = 0x20010000 + 0x10000 * i; m.pointer(0x20001000 + 8 * i, unit); m.pointer(unit, uvt)
            m.pack(unit + 0x30, '<I', 0); m.pack(unit + 0x40, '<I', len(bodies) + 1); m.pointer(unit + 0x48, unit + 0x100)
            for j, (ent, vt, pos, full) in enumerate(bodies):
                actor = unit + 0x1000 * (j + 1); m.pointer(unit + 0x100 + 8 * j, actor); m.pointer(actor, 0x130000)
                m.pack(actor + 0x20, '<B', 1); m.pack(actor + 0x24, '<I', 2); m.pack(actor + 0x28, '<3d', *pos); m.pointer(actor + 0x68, ent + 0x20)
                entity(ent, vt, pos, full, damage=1000. if full == 4000. else 0.)
            m.pointer(unit + 0x100 + 8 * len(bodies), 0)   # an empty slot
        return m, entity

    def test_actors_list_every_live_actor_with_health_and_rank_the_lone_unknown_one_first(self):
        import bossprobe_read as probe
        m, _ = self.arena()
        out = probe.actors(m.read, 0)
        self.assertEqual(out['porter_at'], [1000., 2000., 50.])
        self.assertIn('error', out['state']); self.assertIn('error', out['catchers'])   # missing managers are named, not fatal
        self.assertEqual([(u['known'], u['live'], u['bodies']) for u in out['units']], [('Mule', 2, 2), (None, 1, 1), ('Catcher', 1, 1)])
        boss = next(a for a in out['actors'] if a['unit'] == 1)
        self.assertEqual((boss['id'], boss['lod'], boss['body']['cls'], boss['body']['distance']), (hex(1 << 13), 2, 'HumanoidEntity', 100.12))
        self.assertEqual({k: boss['body']['health'][k] for k in ('full', 'damage', 'bonus', 'current', 'percent', 'd_cls')},
                         dict(full=4000., damage=1000., bonus=0., current=3000., percent=75., d_cls='Destructibility'))
        self.assertEqual([c['id'] for c in out['boss_candidates']], ['0x2000', '0x4000', '0x0', '0x1'])
        self.assertEqual(out['boss_candidates'][0]['why'], ['unit of an unknown kind', 'alone in its unit', 'full health 4000.0'])
        near = probe.actors(m.read, 0, near=50)   # beyond NEAR: the body's class and place only
        self.assertNotIn('health', next(a for a in near['actors'] if a['unit'] == 1)['body'])
        m.pack(0x20000000 + 0x440, '<i', 999)
        with self.assertRaisesRegex(ValueError, 'invalid count'): probe.actors(m.read, 0)

    def test_scan_finds_entities_near_the_porter_and_marks_those_outside_the_actor_manager(self):
        import bossprobe_read as probe
        m, entity = self.arena()
        region = 0x30000000; m.put(region, bytes(0x2000))
        entity(region + 0x100, 0x100000, (1050., 1990., 60.), full=9000.)    # a golden giant no list holds
        entity(region + 0x900, 0x110000, (1500., 2000., 50.))                # beyond the radius
        m.pointer(region + 0x1100, 0x22000000 + 0xc8)                        # noise: a pointer, not a position
        for a in range(0x22000000, 0x22001000): m.data.setdefault(a, 0)   # the actor-held body's page, readable whole
        regions = [(region, 0x2000), (0x22000000, 0x1000)]
        out = probe.scan(m.read, 0, regions, radius=150., chunk=0x1000)
        self.assertEqual([r['entity'] for r in out['entities']], [hex(region + 0x100), '0x22000000'])
        self.assertEqual(out['outside_actor_manager'], [hex(region + 0x100)])
        self.assertEqual(out['entities'][1]['in_actor_manager'], '0x2000')
        self.assertEqual(out['entities'][0]['health']['full'], 9000.)
        self.assertEqual(out['truncated'], None)
        self.assertEqual(probe.scan(m.read, 0, regions, radius=150., chunk=0x1000, most=1)['truncated'], 'most')
        self.assertIn(struct.pack('<d', 1000.)[6:8], probe.axis_keys(1000., 150.))
        self.assertIn(struct.pack('<d', -40.)[6:8], probe.axis_keys(100., 150.))   # a range across zero keeps both signs


    def test_boss_health_reads_the_titan_state_block_higgs_actor_and_dumps_the_damage_components(self):
        import bossprobe_read as probe
        m, entity = self.arena()
        body, comps, titan, state, hdmg, actor = 0x40000000, 0x40001000, 0x40002000, 0x40003000, 0x40004000, 0x40005000
        entity(body, 0x110000, (1010., 2000., 50.))
        m.pack(body + 0x90, '<I', 2); m.pointer(body + 0x98, comps); m.pointer(comps, titan); m.pointer(comps + 8, hdmg)
        m.put(titan, bytes(probe.DUMP)); m.pointer(titan, 0x3dac080); m.pointer(titan + 0x48, body); m.pointer(titan + 0x880, state)
        m.put(state, bytes(probe.DUMP)); m.pack(state + 0x50, '<2f', 750., 1000.); m.pack(state + 0x5c, '<2f', 40., 50.)
        m.put(hdmg, bytes(probe.DUMP)); m.pointer(hdmg, 0x3e291f0); m.pack(hdmg + 0xb0, '<i', 2); m.pack(hdmg + 0x1b0, '<i', 4)
        m.put(actor, bytes(0x200)); m.pointer(actor, 0x3e2b738); m.pack(actor + 0x154, '<b', 2); m.pack(actor + 0x158, '<f', 1000.)
        m.pack(actor + 0x160, '<3f', 6000., 6000., 4000.); m.pointer(0x7be7980, 0x41000000); m.pack(0x41000000 + 0x204b8, '<f', .25)
        row = probe.entity_row(m.read, 0, body, [1000., 2000., 50.], probe.Names(m.read, 0), actor=actor)['boss_health']
        t = row['titan'][0]
        self.assertEqual((t['owner_ok'], t['life'], t['full'], t['percent'], t['parts'][0]), (True, 750., 1000., 75., [40., 50.]))
        self.assertEqual(len(bytes.fromhex(t['dump'])), 0x200); self.assertEqual(len(bytes.fromhex(t['state_dump'])), 0x200)
        self.assertEqual((row['higgs_damage'][0]['queued'], row['higgs_damage'][0]['state']), (2, 4))
        h = row['higgs']
        self.assertEqual((h['phase'], h['life'], h['full'], h['percent'], h['game_ratio']), (2, 1000., 4000., 25., .25))
        m.pointer(titan + 0x48, 0x9000)
        self.assertFalse(probe.titan_health(m.read, titan, body)['owner_ok'])


class GroupPlayReader(unittest.TestCase):
    def test_follow_requires_camera_behind_target_and_distance_to_raised_focus(self):
        import group_play_read as reader
        target = dict(pos=[10, 20, 30], rot=[1, 0, 0, 0, 1, 0, 0, 0, 1])
        gap = reader.follow_gap(dict(pos=[10, 15.5, 31.45]), target)
        self.assertAlmostEqual(gap['distance'], 4.5); self.assertAlmostEqual(gap['behind'], -4.5)
        wrong = reader.follow_gap(dict(pos=[10, 24.5, 31.45]), target)
        self.assertGreater(wrong['behind'], 0)  # same distance in front is not follow.

    def test_camera_probe_entity_dump_reads_class_components_and_type_ids(self):
        import struct as st
        import group_play_read as reader
        base = 0x10000000; mem = bytearray(0x10000)
        def put(at, fmt, *v): st.pack_into(fmt, mem, at - base, *v)
        def read(at, n):
            if not base <= at < base + len(mem): raise OSError('unmapped')
            return bytes(mem[at - base:at - base + n])
        getter, record, name = base + 0x200, base + 0x300, base + 0x400
        mem[0x200:0x208] = b'\x48\x8d\x05' + st.pack('<i', record - (getter + 7)) + b'\xc3'
        put(record + 0x40, '<Q', name); mem[0x400:0x40d] = b'CameraEntity\0'
        put(base + 0x100, '<Q', getter); put(base + 0x180, '<Q', base + 0x600)   # second vtable: getter of another shape
        entity, component = base + 0x1000, base + 0x2000
        put(entity, '<Q', base + 0x100); put(entity + 0x70, '<Q', base + 0x5000); mem[entity + 0x39c - base] = 2
        put(entity + 0x90, '<I', 1); put(entity + 0x98, '<Q', base + 0x3000); put(base + 0x3000, '<Q', component)
        put(entity + 0xa0, '<i', 2); put(entity + 0xa8, '<Q', base + 0x3100); put(base + 0x3100, '<HH', 7, 0x42)
        put(component, '<Q', base + 0x180); put(component + 0x48, '<Q', entity); mem[component + 0x211 - base] = 1
        row = reader.entity_dump(read, base, entity)
        self.assertEqual((row['cls'], row['vtable'], row['parent'], row['mode']), ('CameraEntity', '0x100', hex(base + 0x5000), 2))
        self.assertEqual(row['component_count'], 1)
        self.assertEqual(row['components'][0], dict(at=hex(component), vtable='0x180', cls=None, owner=hex(entity), byte_211=1))
        self.assertEqual((row['type_id_count'], row['type_ids']), (2, [7, 0x42]))
        put(entity + 0xa8, '<Q', 0)   # an unreadable id table is reported, not fatal
        self.assertIn('type_ids_error', reader.entity_dump(read, base, entity))
        # Resource behind +0x58 (loaded bit 59) and its component-resource list.
        block, obj, resource = base + 0x4000, base + 0x4100, base + 0x4200
        put(entity + 0x58, '<Q', block); put(block, '<Q', obj); put(block + 8, '<Q', 1 << 59); put(obj + 0x20, '<Q', resource)
        self.assertEqual(reader.entity_resource(read, base, entity), resource)
        put(block + 8, '<Q', 0); self.assertEqual(reader.entity_resource(read, base, entity), 0)
        put(resource, '<Q', base + 0x100); put(resource + 0x90, '<i', 1); put(resource + 0x98, '<Q', base + 0x4300); put(base + 0x4300, '<Q', component)
        dumped = reader.resource_dump(read, base, resource)
        self.assertEqual((dumped['cls'], dumped['count'], dumped['components'][0]['vtable']), ('CameraEntity', 1, '0x180'))

    def test_route_clocks_compensate_read_time_and_include_uncertainty(self):
        import group_play_read as reader
        def row(elapsed, at, uncertainty=1):
            return dict(status=dict(route=dict(elapsed_ms=elapsed)), sampled_ms=at, uncertainty_ms=uncertainty)
        self.assertEqual(reader.clock_gap([row(1000, 2000), row(1200, 2200)]), 2)
        self.assertEqual(reader.clock_gap([row(1400, 2000), row(1200, 2200)]), 402)
        self.assertGreater(reader.clock_gap([row(1000, 2000, 200), row(1000, 2000, 200)]), 300)

    def test_status_thunk_passes_two_args_and_preserves_windows_stack(self):
        import group_play_read as reader
        code = reader.status_thunk(0x123456789, 0xabcdef012, 65536)
        self.assertTrue(code.startswith(b'\x48\x83\xec\x28\x48\xb9'))
        self.assertIn(struct.pack('<Q', 0xabcdef012), code)
        self.assertIn(b'\xba' + struct.pack('<I', 65536), code)
        self.assertIn(struct.pack('<Q', 0x123456789), code)
        self.assertTrue(code.endswith(b'\xff\xd0\x48\x83\xc4\x28\xc3'))

    def test_export_reader_resolves_named_pe32_export_and_rejects_forwarder(self):
        import group_play_read as reader
        m = Memory(); m.put(0x1000, b'MZ'); m.pack(0x103c, '<I', 0x80)
        m.put(0x1080, b'PE\0\0'); m.pack(0x1098, '<H', 0x20b)
        m.pack(0x1108, '<II', 0x200, 0x100)
        m.pack(0x1214, '<IIIII', 1, 1, 0x400, 0x500, 0x600)
        m.pack(0x1500, '<I', 0x700); m.put(0x1700, b'mod_status\0')
        m.pack(0x1600, '<H', 0); m.pack(0x1400, '<I', 0x800)
        self.assertEqual(reader.export_address(m.read, 0x1000, 'mod_status'), 0x1800)
        m.pack(0x1400, '<I', 0x250)
        with self.assertRaisesRegex(ValueError, 'forwarded'): reader.export_address(m.read, 0x1000, 'mod_status')
        m.put(0x1000, b'NO')
        with self.assertRaisesRegex(ValueError, 'PE'): reader.export_address(m.read, 0x1000, 'mod_status')

    def test_camera_stack_reads_weak_entries_bottom_to_top(self):
        import group_play_read as reader
        m = Memory(); m.local()  # player 0x3000 (+0x88 0, +0x70 porter 0x4000)
        m.pack(0x3000 + 0xe8, '<i', 2); m.pointer(0x3000 + 0xf0, 0x9000)
        m.pointer(0x9000, 0xa020); m.pointer(0x9018, 0xb020)   # weak targets are camera + 0x20
        m.pointer(0xa000, 0x3d198e8); m.pack(0xa39c, '<B', 2); m.pointer(0xb000, 0x3d198e8); m.pack(0xb39c, '<B', 0)
        stack = reader.camera_stack(m.read, 0)
        self.assertEqual((stack['depth'], stack['top']), (2, 0xb000))
        self.assertEqual([(c['entity'], c['vtable'], c['mode']) for c in stack['cameras']], [(0xa000, '0x3d198e8', 2), (0xb000, '0x3d198e8', 0)])
        m.pointer(0x9018, 0)   # a destroyed camera's weak entry reads 0
        self.assertEqual(reader.camera_stack(m.read, 0)['top'], 0)
        m.pack(0x3000 + 0xe8, '<i', 33)
        with self.assertRaises(ValueError): reader.camera_stack(m.read, 0)

    def test_camera_requires_unique_camera_child_and_correct_parent(self):
        import group_play_read as reader
        m = Memory(); m.local()
        m.pointer(0x4078, 0x8000); m.pointer(0x8070, 0x4000)
        m.pointer(0x8000, 0x3d198e8); m.pointer(0x8080, 0)
        m.pack(0x80c8, '<3d', 1, 2, 3); m.pack(0x80e0, '<9f', 1, 0, 0, 0, 1, 0, 0, 0, 1)
        self.assertEqual(reader.camera(m.read, 0)['entity'], '0x8000')
        m.pointer(0x8070, 0x1234)
        with self.assertRaisesRegex(ValueError, 'parent'): reader.camera(m.read, 0)
        m.pointer(0x8070, 0x4000); m.pointer(0x8080, 0x8000)
        with self.assertRaisesRegex(ValueError, 'child list'): reader.camera(m.read, 0)

    def struggle_memory(self):
        import group_play_read as reader
        m = Memory(); m.local()
        me, player, native, params = 0x4000, 0x10000, 0x20000, 0x30000
        controller = 0x70000   # the corrected chain: porter -> controller -> player state -> drag state
        m.pointer(me + 0x5460, controller); m.pointer(controller, 0x3d6f488); m.pointer(controller + 0x54a0, player)
        m.pointer(player, 0x3d82348); m.pointer(player + 0x30, me); m.pointer(player + 0x418, controller)
        m.pointer(player + 0x8a0, native); m.pointer(me + 0x54c0, params)
        m.pointer(native, 0x3d841f8); m.pointer(native + 0x28, controller); m.pointer(native + 0x30, me); m.pointer(native + 0x38, params)
        m.pack(native + 8, '<B', 1); m.pack(native + 0x108, '<B', 4)
        m.pack(native + 0x10a, '<BB', 4, 0); m.pack(native + 0x140, '<B', 3)
        m.pointer(native + 0x130, 0x287f250)
        m.pack(native + 0x3c8, '<f', 10); m.pack(params + 0x1144, '<f', 100)
        m.pack(params + 0x1160, '<f', 30); m.pack(native + 0x2c8, '<f', 1)
        m.pointer(native + 0xd8, 0x40000); m.pack(0x404ac, '<I', 123); m.pointer(0x404b8, 0x50000)
        m.pointer(me + 0x88, 0); m.pointer(me + 0x54e0, 0x60000); m.pack(0x600c0, '<2f', 1000, 1000)
        for index, value in ((0xc, 0), (0x12, 0x14), (0x25, 0)):
            m.pack(me + 0x4dc8 + 12 * index, '<B', value)
        return reader, m, native, params

    def test_struggle_guards_phase_owner_and_finite_floats_without_calling_release(self):
        reader, m, native, params = self.struggle_memory()
        result = reader.struggle(m.read, 0)
        self.assertTrue(result['eligible']); self.assertTrue(result['vitals']['caught'])
        self.assertEqual(result['progress'], 10); self.assertEqual(result['threshold'], 100)
        self.assertEqual(result['handle'], 123)
        m.pack(native + 0x140, '<B', 12)
        self.assertFalse(reader.struggle(m.read, 0)['eligible'])
        m.pack(params + 0x1144, '<f', float('nan'))
        with self.assertRaisesRegex(ValueError, 'floats'): reader.struggle(m.read, 0)
        m.pointer(native + 0x28, 0x1234)
        with self.assertRaisesRegex(ValueError, 'identity'): reader.struggle(m.read, 0)
        # Before and after a catch the drag state is null: a named error, re-resolved on the next call.
        m.pointer(0x10000 + 0x8a0, 0)
        with self.assertRaisesRegex(ValueError, 'no drag state'): reader.struggle(m.read, 0)
        m.pointer(0x10000 + 0x8a0, native); m.pointer(native + 0x28, 0x70000); m.pack(params + 0x1144, '<f', 100)
        self.assertTrue(reader.struggle(m.read, 0)['eligible'] is False)  # phase 12 still set above
        m.pack(native + 0x140, '<B', 3)
        self.assertTrue(reader.struggle(m.read, 0)['eligible'])

    def probe_memory(self):
        import group_play_read as reader
        m = Memory(); m.local()
        me, inventory, controller, state, drag, params, context = 0x4000, 0x10000, 0x40000, 0x60000, 0x80000, 0x30000, 0x90000
        m.pointer(me, 0x3d7d0d8); m.pointer(me + 0x88, 0)
        for index in reader.PROBE_CONTROLS.values(): m.pack(me + 0x4dc8 + 12 * index, '<B', 0)
        m.pack(me + 0x4dc8 + 12 * 0x25, '<B', 0x14)  # Int_Is_GazerCatch requested true: caught
        m.pointer(me + 0x54c0, params); m.pointer(me + 0x54c8, inventory); m.pointer(me + 0x5460, controller)
        m.pointer(me + 0x520, 0)
        m.pointer(inventory, 0x3d81400)
        for offset in range(0x800, 0x900, 8): m.pointer(inventory + offset, 0)
        m.pointer(inventory + 0x8a0, 0)  # null all through the catch
        m.pointer(inventory + 0x830, 0x70000); m.pointer(0x70000, 0x3d00000)
        m.pointer(controller, 0x3d6f488); m.pointer(controller + 0x54a0, state); m.pointer(controller + 0x5370, state + 0x820)
        m.pointer(state, 0x3d82348); m.pointer(state + 0x30, me); m.pointer(state + 0x418, controller); m.pointer(state + 0x428, params)
        for index in range(0x25): m.pointer(state + 0x820 + 8 * index, 0)
        m.pointer(state + 0x8a0, drag)
        m.pointer(drag, 0x3d841f8); m.pointer(drag + 0x28, controller); m.pointer(drag + 0x30, me); m.pointer(drag + 0x38, params)
        m.pack(drag + 8, '<B', 1); m.pack(drag + 0x108, '<B', 1); m.pack(drag + 0x10a, '<BB', 1, 0)
        m.pointer(drag + 0x130, 0x287ecb0); m.pack(drag + 0x140, '<B', 0); m.pack(drag + 0x138, '<f', 2.5)
        m.pack(drag + 0x3c8, '<f', 0); m.pack(drag + 0x2c8, '<f', 1); m.pack(drag + 0x2d0, '<B', 0); m.pack(drag + 0x480, '<B', 0)
        m.pack(params + 0x1144, '<f', 100); m.pack(params + 0x1160, '<f', 30)
        m.pointer(drag + 0xd8, context); m.pack(context + 0x4ac, '<I', 77); m.pack(context + 0x514, '<B', 2)
        return reader, m, dict(me=me, inventory=inventory, controller=controller, state=state, drag=drag, params=params)

    def test_probe_reads_the_derived_chain_and_names_the_inventory_component(self):
        reader, m, a = self.probe_memory()
        m.pointer(a['state'] + 0x820 + 8 * 16, a['drag'])  # the drag state's own slot (P+0x8a0 is index 16)
        sample = reader.probe(m.read, 0)
        self.assertEqual(sample['errors'], {})
        self.assertEqual(sample['inventory_vt'], '0x3d81400')
        self.assertEqual(sample['inventory_800_900'], [['0x830', '0x70000', '0x3d00000']])
        self.assertEqual(sample['controller_vt'], '0x3d6f488')
        self.assertEqual(sample['states']['via_controller'], dict(at='0x60000', vt='0x3d82348', owner_is_entity=True,
                                                                  controller_back=True, params_back=True, array_back=True))
        self.assertIsNone(sample['states']['via_entity_520'])
        self.assertEqual(sample['active_slots'], [[16, '0x3d841f8', 1, 1, 1]])
        t = sample['t']
        self.assertTrue(t['vt_ok'] and t['t28_is_controller'] and t['t30_is_entity'] and t['t38_is_params'])
        self.assertEqual((t['current'], t['requested'], t['phase'], t['routine']), (1, 1, 0, '0x287ecb0'))
        self.assertEqual((t['threshold'], t['kick'], t['handle'], t['context_bits'], t['elapsed']), (100, 30, 77, 2, 2.5))
        self.assertTrue(reader.probe_hot(sample)); self.assertTrue(sample['vitals']['caught'])

    def test_probe_keeps_reading_past_a_broken_link_and_is_cold_when_free(self):
        reader, m, a = self.probe_memory()
        m.pack(a['me'] + 0x4dc8 + 12 * 0x25, '<B', 0); m.pack(a['drag'] + 8, '<B', 0)
        m.pack(a['drag'] + 0x108, '<B', 0); m.pack(a['drag'] + 0x10a, '<B', 0)
        sample = reader.probe(m.read, 0)
        self.assertFalse(reader.probe_hot(sample)); self.assertEqual(sample['active_slots'], [])
        m.pointer(a['state'] + 0x418, 0x1234)
        self.assertFalse(reader.probe(m.read, 0)['states']['via_controller']['controller_back'])
        m.pointer(a['controller'] + 0x54a0, 0x5555000)  # unreadable: named, and the entity candidate is still tried
        m.pointer(a['me'] + 0x520, a['state'])
        sample = reader.probe(m.read, 0)
        self.assertIn('via_controller_vt', sample['errors'])
        self.assertEqual(sample['states']['via_entity_520']['vt'], '0x3d82348'); self.assertEqual(sample['state'], '0x60000')
        m.pointer(a['state'] + 0x8a0, 0)
        sample = reader.probe(m.read, 0)
        self.assertEqual(sample['drag'], '0x0'); self.assertNotIn('t', sample)
        m.pointer(a['me'] + 0x5460, 0); m.pointer(a['me'] + 0x520, 0)
        sample = reader.probe(m.read, 0)
        self.assertNotIn('state', sample); self.assertIsNotNone(sample['inventory_800_900'])

    def test_challenge_encoder_crc_and_axes(self):
        from group_play_route import challenge, ALPHABET
        import zlib
        encoded = challenge('Together', [(10, 20, 30), (40, 25, 35)])
        chars = encoded[5:].replace('-', '')
        bits = ''.join(f'{ALPHABET.index(c):05b}' for c in chars)
        raw = bytes(int(bits[i:i+8], 2) for i in range(0, len(bits) - 7, 8))
        self.assertEqual(zlib.crc32(raw[:-4]), int.from_bytes(raw[-4:], 'little'))
        origin = 11 + len('Together')
        self.assertEqual(struct.unpack_from('<3i', raw, origin), (100, 200, 300))
        self.assertEqual(struct.unpack_from('<H', raw, origin + 12)[0], 2)
        self.assertEqual(raw[origin + 14:-4], bytes([0xf0, 1, 40, 20]))  # dx .25, dz .25, dy .5

class GroupBatch(unittest.TestCase):
    def test_interrupted_smokes_fail_and_still_use_shared_cleanup(self):
        from types import SimpleNamespace
        for name in smoke.GROUP_BATCH:
            tree = ast.parse((KIT / (name + '_smoke.py')).read_text())
            scenarios = [n for n in tree.body if isinstance(n, ast.Try)]
            if not scenarios:
                # The run() style (vehfollow, ordertimers): the scenario is the top-level try of run(), whose
                # finally must make the same shared cleanup and record the verdict.
                runfn = next((n for n in tree.body if isinstance(n, ast.FunctionDef) and n.name == 'run'), None)
                self.assertIsNotNone(runfn, name)
                scenarios = [n for n in (runfn.body if runfn else []) if isinstance(n, ast.Try)]
                self.assertTrue(scenarios, name)
                tail = ast.unparse(scenarios[0].finalbody)
                self.assertIn('runtime.cleanup', tail, name)
                self.assertIn('live.ok', tail, name)
                continue
            scenario = scenarios[0]
            calls = []
            def interrupted(*args, **kwargs): raise SystemExit('interrupted')
            live = SimpleNamespace(ok=True, setup=interrupted, finish=lambda: calls.append('finish'))
            runtime = SimpleNamespace(cleanup=lambda *a: calls.append('cleanup'))
            scope = dict(live=live, runtime=runtime, configure=None, mods=[], originals=[],
                check=None, report={}, traceback=__import__('traceback'))
            exec(compile(ast.Module([scenario], []), name, 'exec'), scope)
            self.assertFalse(live.ok, name)
            self.assertEqual(calls, ['cleanup', 'finish'])

    def test_new_plans_include_shared_setup_and_real_preconditions(self):
        expected = {
            'fights2': ('fight_handoff', 'one_owner_one_visitor', 'visitor_owns', 'health_retained_no_clear'),
            'jobconvoy': ('jobs', 'both_running', 'visitor_heard_trap', 'visitor_joins', 'no_second_fight', 'visitor_copy_cleanup',
                          'visitor_mules_posted', 'mules_released_both', 'finished_both'),
            'convoytraps': ('jobs', 'all_listed_s0', 'all_listed_s1', 'trigger_none_listed_s1', 'player_listed_s1',
                            'sync_follower_within_3m', 'sync_follower_not_moved', 'life_synced_in_time', 'cleared_s1_none_alive',
                            'gone_s1_given_back'),
            'mulesam': ('jobs', 'switch_authority_in_4s', 'threat_authority_in_2s', 'hit_authority_down_in_2s', 'hit_beaten_one_both',
                        'spread_no_double_claim', 'unable_pass_in_4s', 'lost_s0_takes_all_in_5s'),
            'caseledger': ('case_ledger', 'ledger_on', 'hello_answered', 'server_has_one_ground_case', 's1_made_copy', 'no_veto_bit31', 's1_carries_it', 'server_porter_is_s1', 'ledger_one_live_case', 'no_crash_records'),
            'storyledger': ('case_ledger', 'ledger_on', 'hello_answered', 'one_holder_in_40s', 'holder_set_one_down', 'other_shows_it_lying_in_20s', 'server_says_ground', 'other_carries_it', 'server_porter_is_other', 'holder_rows_delivered', 'server_delivered_three', 'other_has_arrived_copies', 'holder_has_arrived_copy_of_unit', 'no_cases_refusals', 'no_crash_records'),
            'ledgerstorage': ('case_ledger', 'ledger_on', 'hello_answered', 'server_porter_is_s0', 's1_copy_gone_in_40s', 'hello_answered_again', 'server_unchanged_after_reload', 'no_cases_refusals', 'no_crash_records'),
            'shelfmoves': ('case_ledger', 'ledger_on', 'hello_answered', 'server_porter_is_s0', 's1_copy_gone_in_40s',
                           'shelfmove_verify_ok', 'veto_installed', 'refuse_move_seen', 'refuse_vetoed',
                           'refused_record_still_on_porter', 'refused_ledger_unchanged', 'refused_no_case_move_reported',
                           'menu_usable_after_refusal', 'hook_off', 'stored_in_locker', 'server_says_shelf',
                           'post_rows_agree_both', 'post_veto_installed', 'no_cases_refusals', 'no_crash_records',
                           'no_save_requested'),
            'handprompt': ('handover_prompt', 'prompt_on_in_both', 'no_giver_rows_apart', 'giver_row_names_s1_in_15s', 'status_showing', 'withdraw_row_s0_in_20s', 'taker_row_names_s0_in_20s', 'handed_s0', 'received_s1', 'withdraw_row_gone_s0', 'taker_row_gone_s1', 'crate_on_s1', 's0_lost_one', 'no_handprompt_refusals', 'no_hook_not_installed', 'alive', 'no_crash_records'),
            'joinercargo': ('joiner_cargo', 'ledger_on', 'hello_answered', 'joiner_asked', 'host_not_asked', 'nothing_put_aside_before_answer', 'question_closed_order', 'stash_holds_asked_count', 'stash_batch_confirmed', 'deleted_records_gone_from_game', 'host_unchanged', 'no_second_question', 'stash_unchanged_after_restart', 'restore_asked', 'given_back_notice', 'stash_emptied', 'joiner_carries_again', 'no_cases_refusals', 'alive', 'no_crash_records'),
            'ledgerdeath': ('case_ledger', 'ledger_on', 'hello_answered', 'server_porter_is_s0', 's1_shows_no_copy_in_40s', 'ledger_at_most_one_live_case', 's1_at_most_one_copy_in_40s', 's0_at_most_one_record', 's1_at_most_one_record', 'no_cases_refusals', 'no_crash_records'),
            'voidoutcargo': ('case_ledger', 'ledger_on', 'hello_answered', 'server_porter_is_s0', 's1_shows_no_copy_in_40s', 'crater_listed', 'crater_alone_loses_nothing', 'ledger_at_most_one_live_case', 's1_at_most_one_copy_in_40s', 's0_at_most_one_record', 's1_at_most_one_record', 'no_cases_refusals', 'no_crash_records'),
            'lostsource': ('lost_cargo_notices', 'signed_in', 'ledger_state_as_asked', 'alive', 'no_crash_records'),
            'mulesteal': ('case_ledger', 'ledger_on', 'hello_answered', 'server_has_one_new_case', 'record_left_the_ground_by_a_mule', 'server_says_mule', 'case_reaches_a_post', 'server_says_post', 'server_carrier_names_a_post', 's0_one_record_at_the_post', 's1_shows_the_case_at_the_post', 's1_names_the_servers_post', 's1_takes_it', 'server_says_porter', 'server_holder_is_s1', 's0_record_goes', 'no_duplicate_over_the_trail', 'no_cases_refusals', 'no_crash_records'),
            'muleapply': ('group_enemies', 'both_see_each_other', 'gate_in_both', 'gate_refused_take_s1', 'authority_take_permitted_s0', 's1_hides_it', 's1_hidden_bit_set', 'no_crash_records'),
            'ledgerplaces': ('case_ledger', 'ledger_on', 'hello_answered', 'server_porter_is_s0', 's1_copy_gone_in_40s', 'room_crate_still_carried', 'room_ledger_silent', 'room_server_case_unchanged', 'share_case_gone', 'no_cases_refusals', 'no_crash_records'),
            'cutvote': ('cutscene_skip', 'both_see_each_other', 'identity_same_in_both', 'blocked_vote_counted', 'agree_both_left_in_time', 'no_crash_records', 'no_error_lines'),
            'wasted': ('group_wear', 'native_game_received_wasted_answer', 'wasted_taken', 'wear_shared_in_memory'),
            'contracts': ('strand_notices', 'relationships_lists_B', 'contracts_lists_B', 'trace_has_calls'),
            'groupextras': ('quick_chat', 'alive'),
            'bosses': ('group_bosses', 'boss_battle_both', 'campaign_not_replay_both', 'one_owner_one_visitor',
                       'equal_initial_health', 'owner_applied_visitor_damage', 'visitor_mirrored'),
            'groupload': ('group_load', 'visitor_carries_crate', 'host_in_truck', 'load_offered', 'loaded_on_owner_carrier',
                          'made_once', 'visitor_lost_one', 'status_counts'),
            'ordertimers': ('story_timers', 'timers_read_s0', 'timers_read_s1', 'timers_same_order', 'timers_running_both',
                            'server_timer_admitted_s0', 'server_timer_admitted_s1', 'timers_within_1s', 'no_premature_end',
                            'order_progress_both_final'),
            'orderhide': ('order_hide', 'orderhide_on_both', 'observed_key_s0', 'observed_key_s1', 'hidden_false_before_both',
                          'lab_hide_called_s0', 'leader_said_hidden', 'visitor_applied_hidden', 'leader_readback_hidden',
                          'visitor_readback_hidden', 'server_handed_to_visitor', 'server_own_not_handed', 'server_party_and_age',
                          'visitor_applied_shown', 'leader_readback_shown', 'visitor_readback_shown',
                          'refusal_bad_key_400', 'refusal_bad_value_400', 'refusal_flood_429', 'alive'),
            'settingmatch': ('setting_match', 'both_shown', 'warnings_both_ways', 'difficulty_values_differ',
                             'server_relay_s0', 'subtitle_no_replay_while_off', 'alive'),
            'storyfacts': ('story_facts', 'storyfacts_on_both', 'mission_context_available_both', 'receiver_set_once',
                           'receiver_readback', 'receiver_still_set', 'play_fact_refused', 'steps_handler_ran', 'alive'),
            'held': ('others_held_apply', 'sender_transport_readback', 'receiver_made_prop', 'receiver_hung_prop', 'receiver_body_found', 'prop_right_hand_exact', 'prop_helper_is_hand', 'prop_visible', 'prop_near_verified_joint', 'apply_off_control_no_prop', 'apply_off_control_logged', 'cleanup_prop_removed', 'alive'),
            'throwprops': ('throw_props_apply', 'both_see_each_other', 'throw_send_ready', 'throw_props_ready',
                           'supported_throwable_readback', 'sender_transport_readback', 'sender_receipt',
                           'receiver_wire_receipt', 'receiver_prop_placement', 'receiver_prop_bounded',
                           'receiver_prop_cleanup', 'no_ownership_transfer', 'receiver_control_wire_receipt',
                           'apply_off_control_no_prop', 'alive', 'no_crash_records'),
            'looks': ('others_looks', 'looks_gate_on', 'receiver_head_copies_found', 'receiver_values_present',
                      'receiver_values_changed', 'no_local_colour_overwrite', 'receiver_matches_sender',
                      'receiver_values_held', 'alive'),
            'gearlooks': ('others_gearlooks', 'both_shown', 'passive_inventory_compared', 'bb_reference_read',
                          'bbwatch_sampled', 'zero_native_writes_while_apply_off', 'gearlooks_gate_on',
                          'receiver_bb_inside_light_verified', 'receiver_bb_bottom_light_untouched',
                          'receiver_values_held', 'alive'),
            'bodyrecover': ('others', 'see_each_other', 'place_gone', 'place_back', 'place_failed_said_once_with_5s', 'create_made_again',
                            'pause_wait_does_not_run', 'alive'),
            'gameservice': ('game_service', 'copy_in_the_visitors_game', 'uploaded_once', 'visitor_uploads_no_copy', 'gone_in_the_visitors_game', 'group_server_hears_no_game'),
            'gazerhp': ('group_gazer_health', 'gazers_in_both', 'share_other_follows_in_time', 'share_not_counted_twice', 'share_never_raised_s1',
                        'control_s1_stays', 'authority_not_counted_twice', 'alive'),
            'smooth': ('self_character', 'own_character_moves_in_every_frame_s0', 'other_sam_moves_in_every_frame_s0',
                       'other_character_moves_in_every_frame_s1', 'alive'),
            'jobmatch': ('jobs', 'alone_scores', 'scoreboard_drawn', 'contested_stops_both', 's0_won_by_points', 'both_delivered',
                         'visitor_knocked_out', 'visitor_scores_after_death', 'ladder_right', 'other_is_asked_by_name', 'went_back',
                         'the_mates_won', 'alive'),
            'ownlook': ('keep_own_look', 'own_file_holds_the_save_look', 'look_in_memory_is_the_remembered_one', 'control_leaves_the_save_look',
                        'control_file_untouched', 'alive'),
        }
        self.assertEqual(set(expected), smoke.GROUP_BATCH)
        for name, (key, *assertions) in expected.items():
            plan = smoke.plan(name, (KIT / (name + '_smoke.py')).read_text())
            self.assertTrue({key, 'provider', 'virtual_pad', 'relay_mode', 'strand_token'} <= set(plan['config_keys']))
            for assertion in assertions:
                self.assertIn(repr(assertion), plan['assertions'])
            self.assertIn('stop recorded games', plan['ending'])
            self.assertIn('restore ep1', plan['ending'])
        extras = smoke.plan('groupextras', (KIT / 'groupextras_smoke.py').read_text())
        for step in ('quick_chat', 'aimed_ping', 'carry_player', 'delivery_board', 'player_colours', 'load_vehicle'):
            self.assertIn(repr(step), extras['optional_assertions'])
            # The board always runs now (a stand-in's order); the others still skip without their precondition.
            self.assertEqual(any(repr(step) in s for s in extras['skips']), step != 'delivery_board')
        carry = smoke.plan('groupcarry', (KIT / 'groupcarry_smoke.py').read_text())
        for assertion in ('help_marker_logged', 'help_marker_on_s0', 'carry_asked', 'carry_agreed', 'held_by_mover',
                          'held_at_back_within_0_6m', 'set_down_let_go', 'mover_released', 'help_marker_cleared'):
            self.assertIn(repr(assertion), carry['assertions'])
        self.assertTrue({'group_carry', 'group_signals', 'relay_mode', 'others'} <= set(carry['config_keys']))
        for helper in ('group_live.py', 'group_features_read.py'):
            compile((KIT / helper).read_text(), helper, 'exec')

    def test_lostsource_actions_are_selectable_and_only_setup_is_judged(self):
        def dry(**env):
            return subprocess.run([sys.executable, '-B', str(KIT / 'lostsource_smoke.py'), '--dry'], env=dict(offline_env(), **env),
                                  capture_output=True, text=True, timeout=20)
        plan = json.loads(dry().stdout)
        self.assertEqual(plan['stages'], ['setup', 'idle', 'A', 'B', 'C', 'D1', 'D2', 'D3', 'E', 'F', 'clean'])
        self.assertEqual(plan['actions'], ['A', 'B', 'C', 'D1', 'D2', 'D3', 'E'])   # F only when named
        self.assertIs(plan['case_ledger'], False)
        self.assertEqual(json.loads(dry(LOSTSOURCE_ACTIONS='E,d,F', LOSTSOURCE_WINDOW_S='60').stdout)['actions'], ['D1', 'D2', 'D3', 'E', 'F'])
        self.assertEqual(json.loads(dry(LOSTSOURCE_ACTIONS='A', LOSTSOURCE_WINDOW_S='60').stdout)['window_s'], 60)
        self.assertNotEqual(dry(LOSTSOURCE_ACTIONS='G').returncode, 0)
        self.assertNotEqual(dry(LOSTSOURCE_WATER='1,2').returncode, 0)
        # every hard check is setup, aliveness or faults: no action's outcome is judged
        judged = set(smoke.plan('lostsource', (KIT / 'lostsource_smoke.py').read_text())['assertions'])
        self.assertFalse({'posted', "'posted'"} & judged)

    def test_handprompt_stages_hard_checks_and_picture_only_observation(self):
        plan = smoke.plan('handprompt', (KIT / 'handprompt_smoke.py').read_text())
        self.assertEqual(plan['stages'], ['apart', 'near', 'offer', 'take', 'clean'])
        self.assertTrue({'group_handover', 'handover_prompt', 'case_ledger', 'others_gear'} <= set(plan['config_keys']))
        self.assertIn('case_ledger=False', ' '.join(plan['configuration']))
        self.assertIn('handprompt', smoke.RECORD_SHOTS)
        self.assertTrue(any("'shot'" in c for c in plan['commands']))
        self.assertTrue(any("'key H 250'" in c for c in plan['commands']))
        source = (KIT / 'handprompt_smoke.py').read_text()
        for line in ('HANDPROMPT shows giver', 'HANDPROMPT shows %s', 'handover_prompt'):
            self.assertIn(line, source)

    def test_mule_comparison_fails_missing_ids_empty_sets_and_wrong_positions(self):
        import group_features_read as reader
        def line(key, x, rides=''):
            return f'MULEPOS test: key {key} id 1 lod 2 state 1 at {x},2,3 heading 0 50 m{rides}\n'
        a = reader.parse_mules(line('aa', 10) + line('bb', 20))
        b = reader.parse_mules(line('aa', 10.7) + line('bb', 20))
        self.assertTrue(reader.compare_mules(a, b)['matches'])
        self.assertFalse(reader.compare_mules(a, {'aa': b['aa']})['matches'])
        self.assertEqual(reader.compare_mules(a, {'aa': b['aa']})['missing'], ['bb'])
        b['aa']['at'][0] = 10.76
        self.assertFalse(reader.compare_mules(a, b)['matches'])
        self.assertFalse(reader.compare_mules({}, {})['matches'])
        rider = reader.parse_mules(line('aa', 300, ' rides') + line('bb', 20))
        self.assertTrue(reader.compare_mules(a, rider)['matches'])
        self.assertEqual(reader.compare_mules(a, rider)['excluded'], ['aa'])
        b['aa']['at'][0] = float('nan')
        self.assertFalse(reader.compare_mules(a, b)['matches'])

    def catcher_memory(self):
        m = Memory()
        m.pointer(0x7bee060, 0x1000)
        m.pack(0x1088, '<i', 1); m.pointer(0x1090, 0x2000); m.pack(0x10a8, '<i', 2)
        m.put(0x2000, bytes(0x110)); m.pointer(0x2000, 0x3020)
        m.pack(0x2020, '<I', 7); m.pack(0x20f4, '<f', 60)
        m.pack(0x3090, '<i', 1); m.pointer(0x3098, 0x4000); m.pointer(0x4000, 0x5000)
        m.pointer(0x5000, 0x3daf340); m.pointer(0x5048, 0x3000); m.pack(0x5058, '<I', 7)
        m.pack(0x5138, '<2f', 100, 60)
        return m

    def test_catcher_checks_component_owner_and_both_life_fields(self):
        import group_features_read as reader
        m = self.catcher_memory()
        result = reader.fights(m.read, 0)
        self.assertEqual(result['active'], 1)
        self.assertEqual(result['cleared'], 2)
        self.assertTrue(reader.at_health(result, 60))
        m.pack(0x20f4, '<f', 75)
        self.assertFalse(reader.at_health(reader.fights(m.read, 0), 60))
        m.pack(0x5058, '<I', 8)
        with self.assertRaisesRegex(ValueError, 'owner differs'):
            reader.fights(m.read, 0)
        m = self.catcher_memory(); m.pack(0x5138, '<2f', 100, float('nan'))
        with self.assertRaisesRegex(ValueError, 'invalid catcher life'):
            reader.fights(m.read, 0)
        with self.assertRaises(OSError):
            reader.fights(Memory().read, 0)
        self.assertFalse(reader.at_health(dict(active=0, catchers=[], cleared=0), 60))

    def test_porter_action_reads_the_local_porters_flag_bits(self):
        import group_features_read as reader
        m = Memory(); m.local()                                       # porter entity 0x4000
        m.pointer(0x4000 + 0x54c0, 0x9000)
        bits = (1 << 5) | (1 << 91) | (1 << 94) | (1 << 215)          # standing flags, TAKE_A_BREAK, _NAP, NO_DAMAGE
        m.put(0x9000 + 0x5b0, bits.to_bytes(reader.ACTION_BYTES, 'little'))
        a = reader.porter_action(m.read, 0)
        self.assertEqual((a['flags'], a['named'], a['resting'], a['napping'], a['striking']), ([5, 91, 94, 215], ['TAKE_A_BREAK', 'TAKE_A_BREAK_NAP'], True, True, False))
        m.put(0x9000 + 0x5b0, ((1 << 5) | (1 << 91)).to_bytes(reader.ACTION_BYTES, 'little'))                  # sitting, awake
        a = reader.porter_action(m.read, 0)
        self.assertEqual((a['resting'], a['napping']), (True, False))
        m.put(0x9000 + 0x5b0, ((1 << 5) | (1 << 23) | (1 << 24)).to_bytes(reader.ACTION_BYTES, 'little'))   # a melee combo, standing
        a = reader.porter_action(m.read, 0)
        self.assertEqual((a['resting'], a['striking'], a['named']), (False, True, ['COMBO_ATTACK_STATE', 'COMBO_STATE']))
        m.pointer(0x4000 + 0x54c0, 0)
        with self.assertRaisesRegex(ValueError, 'parameter component'): reader.porter_action(m.read, 0)
        with self.assertRaises(OSError): reader.porter_action(Memory().read, 0)

    def test_titan_life_comes_from_its_damage_component_state_block(self):
        import group_features_read as reader
        m = self.catcher_memory()
        m.pack(0x2028, '<B', 3); m.pack(0x20f4, '<f', 60)
        m.pointer(0x5000, 0x3dac080); m.pointer(0x5880, 0x6000); m.pack(0x6050, '<2f', 600., 1000.)
        result = reader.fights(m.read, 0)
        self.assertEqual(result['catchers'], [dict(id=7, kind=3, life=60., record_life=60., titan=True)])
        m.pointer(0x5048, 0x9000)
        with self.assertRaisesRegex(ValueError, 'titan component owner differs'): reader.fights(m.read, 0)
        m = self.catcher_memory(); m.pack(0x2028, '<B', 2); m.pointer(0x5000, 0x3dac080)
        with self.assertRaisesRegex(ValueError, 'not found'): reader.fights(m.read, 0)   # only a titan record reads it so
        m = self.catcher_memory(); m.pack(0x2028, '<B', 3); m.pointer(0x5000, 0x3dac080); m.pointer(0x5880, 0x6000)
        m.pack(0x6050, '<2f', 1200., 1000.)
        with self.assertRaisesRegex(ValueError, 'invalid titan life'): reader.fights(m.read, 0)

    def higgs_memory(self, phase=1, life=1500.):
        m = self.catcher_memory(); m.pack(0x1088, '<i', 0)   # no catcher fight
        m.pointer(0x7bf6e88, 0x8000); m.pack(0x8008, '<Q', 1 << 15)
        m.pointer(0x7bbb8c0, 0xa000); m.pack(0xa440, '<i', 2); m.pointer(0xa448, 0xa800)
        m.pointer(0xa800, 0xb000); m.pointer(0xa808, 0xc000)
        m.pointer(0xb000, 0x3db71b8); m.pack(0xb040, '<I', 0); m.pointer(0xb048, 0)   # a MULE unit, empty
        m.pointer(0xc000, 0x3e2b878); m.pack(0xc040, '<I', 1); m.pointer(0xc048, 0xc100); m.pointer(0xc100, 0xd000)
        m.pointer(0xd000, 0x3e2b738); m.pack(0xd020, '<B', 1); m.pack(0xd028, '<3d', 1., 2., 3.)
        m.pack(0xd154, '<b', phase); m.pack(0xd158, '<f', life); m.pack(0xd160, '<3f', 6000., 3000., 2000.)
        m.pack(0xd150, '<I', 0x20); m.pack(0xd174, '<B', 1)   # Occupied (a frozen copy), the phase-2 down latch
        return m

    def test_higgs_life_is_read_on_his_actor_for_the_phase(self):
        import group_features_read as reader
        state = reader.boss(self.higgs_memory().read, 0)
        self.assertEqual(state['catchers'], [])
        self.assertEqual({k: state['higgs'][k] for k in ('phase', 'life', 'full', 'percent', 'occupied', 'down')},
                         dict(phase=1, life=1500., full=3000., percent=50., occupied=True, down=1))
        other = dict(catchers=[], higgs=dict(percent=50.3))
        self.assertAlmostEqual(reader.first_lives_equal([state, other]), 50)
        self.assertIsNone(reader.first_lives_equal([state, dict(catchers=[], higgs=None)]))
        self.assertIsNone(reader.boss(self.higgs_memory(phase=3).read, 0)['higgs']['percent'])   # no phase after the third
        self.assertIn('invalid Higgs life', reader.boss(self.higgs_memory(life=4000.).read, 0)['higgs']['error'])
        m = self.higgs_memory(); m.pointer(0xd000, 0x3e2b000)   # another class in the unit is not Higgs
        self.assertIsNone(reader.boss(m.read, 0)['higgs'])

    def test_cliff_life_is_read_on_his_actor_out_of_max_life(self):
        import group_features_read as reader
        m = self.higgs_memory()
        m.pointer(0xc000, 0x3e2a8b0); m.pointer(0xd000, 0x3e2c958)   # the same unit and actor, Cliff's classes
        m.pointer(0xd0b8, 0xe000); m.pack(0xe020, '<f', 1000.); m.pack(0xd160, '<f', 400.); m.pack(0xd210, '<i', 1)
        m.pack(0xd1f4, '<III', 0x102, 1 << 14, 3)   # state 2 (his death ran; the low byte), Occupied, phase 3
        state = reader.boss(m.read, 0)
        self.assertIsNone(state['higgs'])
        self.assertEqual({k: state['cliff'][k] for k in ('life', 'full', 'percent', 'escapes', 'state', 'dead', 'occupied', 'cliff_phase', 'flags')},
                         dict(life=400., full=1000., percent=40., escapes=1, state=2, dead=True, occupied=True, cliff_phase=3, flags=1 << 14))
        self.assertAlmostEqual(reader.first_lives_equal([state, dict(catchers=[], cliff=dict(percent=40.2))]), 40)
        m.pack(0xd160, '<f', 1200.)
        self.assertIn('invalid Cliff life', reader.boss(m.read, 0)['cliff']['error'])

    def test_structure_wear_uses_full_durability_at_current_level(self):
        import group_features_read as reader
        m = Memory(); m.pointer(0x7bf4960, 0x1000)
        m.pack(0x1000 + 0x56a258, '<i', 1); m.pointer(0x1000 + 0x56a260, 0x2000); m.pointer(0x2000, 0x3000)
        m.put(0x3000, bytes(0x300)); m.put(0x4000, bytes(0xc0))
        m.pack(0x3030, '<I', 7); m.pack(0x30b2, '<B', 2); m.pack(0x3084, '<I', 3)
        m.pointer(0x3090, 0x4000); m.pack(0x4098, '<I', 3); m.pack(0x30d8, '<f', 400)
        m.pack(0x40a0, '<5f', 500, 700, 1000, 1200, 1500)
        result = reader.structure(m.read, 0, 7)
        self.assertEqual(result['maximum'], 1000)
        self.assertEqual(result['durability'], 400)
        m.pack(0x40a8, '<f', 0)
        with self.assertRaisesRegex(ValueError, 'does not wear'):
            reader.structure(m.read, 0, 7)
        m.pointer(0x7bebec0, 0x5000); m.pack(0x5330, '<i', 1)
        self.assertEqual(reader.bt_areas(m.read, 0), 1)
        m.pack(0x5330, '<i', -1)
        with self.assertRaises(ValueError): reader.bt_areas(m.read, 0)

    def test_gazers_reads_every_live_gazers_place_and_the_sampled_place(self):
        import group_features_read as reader
        m = Memory(); m.pointer(0x7bebec0, 0x5000); m.pack(0x5078, '<i', 2); m.pointer(0x5080, 0x5100)
        m.pack(0x5100, '<2I', 0x2001, 0x2002); m.pack(0x5118, '<3d', 668., 252., 175.)
        m.pointer(0x7bbb8c0, 0x6000); m.pack(0x6440, '<i', 1); m.pointer(0x6448, 0x6500); m.pointer(0x6500, 0x7000)
        m.pointer(0x7000, 0x3da58a8); m.pack(0x7030, '<I', 0); m.pointer(0x7048, 0x7100)
        m.pointer(0x7100 + 8, 0x8000); m.pointer(0x7100 + 16, 0x8100)
        m.pack(0x8028, '<3d', 700., 252., 170.); m.pack(0x8128, '<3d', 668., 300., 170.)
        got = reader.gazers(m.read, 0)
        self.assertEqual((got['count'], got['sampled'], got['places'], got['unreadable']),
                         (2, [668., 252., 175.], [[700., 252., 170.], [668., 300., 170.]], 0))
        m.pack(0x7100 + 16, '<Q', 0x9000)
        self.assertEqual(reader.gazers(m.read, 0)['unreadable'], 1)

    def run_fight_scenario(self, duplicate=False, reset_on_transfer=False):
        # Run the authored scenario against a small native-command oracle. The
        # production lab command means 100+N subtracts N, not sets a health target.
        import copy
        import group_features_read as reader
        from types import SimpleNamespace
        tree = ast.parse((KIT / 'fights2_smoke.py').read_text())
        scenario = next(n for n in tree.body if isinstance(n, ast.Try))
        logs = ['', '']; health = [100, 100]; checks = {}; stopped = [False]
        def ds(slot, *args):
            if args == ('stop',):
                stopped[0] = True
                logs[1] += '\nFIGHT hand-off: this game owns fight 2\n'
                if reset_on_transfer: health[1] = 100
            if args[:3] == ('cmd', 'puppet.cargo', 'catcher'):
                n = int(args[3])
                if n == 0:
                    logs[0] += 'FIGHT a catcher fight runs here: offered to the players near as fight 1\n'
                    logs[1] += "FIGHT joining the fight of player 201\nFIGHT visiting the fight of player 201\nFIGHT the owner's fight runs\n"
                else:
                    for s in ((1,) if stopped[0] else (0, 1)):
                        health[s] -= (n - 100) * (2 if duplicate else 1)
        def snapshot(slot, kind):
            if kind == 'bt_areas': return 1
            return dict(active=1, catchers=[dict(id=42, life=health[slot], record_life=health[slot])], cleared=0)
        def require(name, value):
            if not value: raise AssertionError(name)
            checks[name] = True
        live = SimpleNamespace(setup=lambda *a: None, reader=snapshot, require=require, skip=lambda *a: None,
                               alive=lambda *a: True)
        scope = dict(live=live, configure=None, ds=ds, time=SimpleNamespace(sleep=lambda _: None),
            log=lambda slot: logs[slot], until=lambda pred, *a: pred(), report={}, re=re,
            at_health=reader.at_health, check=lambda name, value: checks.update({name: bool(value)}))
        exec(compile(ast.Module(scenario.body, []), 'fights2:scenario', 'exec'), scope)
        self.assertTrue(all(checks.values()), checks)
        self.assertEqual(copy.copy(health), [60, 50])

    def test_fight_health_sequence_and_handoff(self):
        self.run_fight_scenario()
        with self.assertRaises(AssertionError): self.run_fight_scenario(duplicate=True)
        with self.assertRaises(AssertionError): self.run_fight_scenario(reset_on_transfer=True)

    def run_boss_scenario(self, duplicate=False, replay=False, refused=False, owner=1, boss_at=0, saves=('quicksave21', 'quicksave22'),
                          mode='campaign', kind=112, codes=('31', '32'), map_kinds=None, discover=False, cutscenes=0, menu_key='key F 2000', form='flag', resumes=2,
                          probe=False, probe_hit=(), probe_reader=None, shape='catcher', ignore_first=(), die=(), never=(), stall=None, lose_four=None,
                          spawnprobe=False, spawn_reader=None, spawnfar=False, spawnfar_data=False, missioncheck=False, missionstart=(), arenakeep=False, arena_force=False, arena_reply=None, arena_quit_ok=True, arena_room_stuck=False,
                          arena_route='room', arena_gameover=False, arena_quit=None, arena_data_error=False, arena_stale_reply='', roomexit_reply=None, failing=(),
                          defeat=False, copy_defeat=True, strike=False):
        lose_four = dict(lose_four or {})
        # The authored scenario (its helper functions and its try body) against a story boss oracle: two games in one
        # BossBattle, the lab command 100+N takes N off the first part and the owner mirrors it to the visitor.
        import group_features_read as reader
        from types import SimpleNamespace
        tree = ast.parse((KIT / 'bosses_smoke.py').read_text())
        body = [n for n in tree.body if isinstance(n, (ast.FunctionDef, ast.Try)) or
                isinstance(n, ast.Assign) and any(getattr(t, 'id', '') in ('ROOM_BUSY', 'ROUTE_LOG', 'ROOMEXIT_RETRY', 'BOSSSTATE_END', 'BOSSHIT_END', 'ACTOR_ID') for t in n.targets)]
        life = [70.0, 70.0]; checks = {}; fight = dict(role=['visitor', 'visitor'])
        fight['role'][owner] = 'owner'
        logs = ['STORYBOSS ready (group_bosses on; Boss Battle replays shared as story bosses)\n'] * 2
        if mode == 'campaign': logs = [line + 'REPLAY boss replay runs %d, BossBattle 1\n' % replay for line in logs]
        logs[owner] += 'STORYBOSS owning BT Titan fight 1 (nearest, distance 30 m)\n'
        logs[1 - owner] += 'STORYBOSS joined BT Titan fight of player %d\n' % (201 + owner)
        if refused: logs[0] += 'STORYBOSS refused safely: unknown\n'
        counters = dict(damage_applied=0, states_taken=0, reports=0)
        launches = []; started = {}; pads = []; room = {}; skipped = {}; resumed = {}; ignored = set(); dead = set(); sends = []
        stalls = dict(stall or {})
        far_lines = {   # BOSSES_SPAWNFAR: the mod's answers as mod/spawners.cpp writes them
            'catcherkeep': 'SPAWN catcherkeep: kept territory 25077d01fc7d (titan, 0x1000, resource 0x2000) centre -560.2,300.2,125.3 r 400, '
                           '12 m from the porter; references 1 -> 2, resource 1 -> 2\n',
            'catcherkept': 'SPAWN catcherkept: 1 kept\nSPAWN kept 25077d01fc7d (titan, 0x1000, resource 0x2000): intact, references 2/2, listed 0, unit not loaded\n',
            'muleat': 'MULEPOS test: 0 MULEs, porter at 1145.0,295.0,149.0\n',   # each read the same: settled
            'catcherfar': 'SPAWN far catcher fight started: actor id 0x6000, 1 active record(s)\n',
            'catcherat_end': 'SPAWN catcher command 1 (send it back) sent\n',
            'catcherfar_drop': 'SPAWN catcherfar_drop: territory 0x1000 centre put back to -560.2,300.2,125.3\n',
            'scenefact': 'SPAWN scenefact 0x77000: set to 1, reads 1 now\n'}
        far_sent = []; data_reads = []; arena_events = []; beaten = [False, False]
        arena = dict(held=False, released=False, restored=False, dropped=False, quit_selected=False)
        def ds(slot, *args):
            if arenakeep and args[:3] == ('cmd', 'puppet.cargo', 'roomexit'):   # mod/roomexit.cpp: only from the room, then the world
                far_sent.append(args[2:]); arena_events.append(args[2:])
                logs[slot] += 'ROOMEXIT preflight: busy flags=PrivateRoom+StayPrivateRoom, replay 0, armed 0, arena listed 0\n'
                if roomexit_reply is not None: logs[slot] += roomexit_reply
                elif room.get(slot) != 'room': logs[slot] += 'ROOMEXIT refused: PrivateRoom and StayPrivateRoom must be present now and next frame\n'
                else:
                    logs[slot] += ('ROOMEXIT listener 0x1 receiver 0x2, active 0x1, state 0x1, pending 0xffff, step 0x0, exit flags 0x0, blackboard 0, latches 0/0\n'
                                   'ROOMEXIT porter 0x3, control5 0x4, flags 0x0, model table 0x5\n'
                                   'ROOMEXIT accepted: native listener scheduled state 2; StayPrivateRoom clear requested; world arrival unknown\n'
                                   'REPLAY boss replay runs 0, BossBattle 0, AfterBeatBoss 0, GameOver 0, private room 0\n')
                    room[slot] = 'world'
            if arenakeep and args[:2] == ('cmd', 'puppet.cargo') and args[2] in ('arenakeep', 'arenadrop', 'arenarestore'):
                far_sent.append(args[2:]); arena_events.append(args[2:])
                if args[2] == 'arenakeep':
                    if arena_reply is not None: logs[slot] += arena_reply
                    elif arena_force:
                        name = 'titan' if map_kinds.get(str(started.get(slot))) == 3 else 'whale'
                        logs[slot] += (f'SPAWN arenakeep release: {name} actor id 0xe001 through 0x22fbd10, unit 0x3000\n'
                                       'SPAWN arenakeep release returned 1\n'
                                       f'SPAWN arenakeep release verified: {name} unit live 0, native ids gone, no catcher slot links; holding data only\n'
                                       'SPAWN arenakeep: scene of territory 0x4000 vtable 0x3d161d0, references 3 -> 4\n'
                                       'SPAWN arenakeep ready: actor release verified where required, arena data held; replay may end\n')
                        arena.update(held=True, released=True)
                    elif map_kinds.get(str(started.get(slot))) in (2, 3):
                        logs[slot] += 'SPAWN arenakeep refused: whale/titan release needs arenakeep 1 (lab only); do not end/unload the replay with an arena hold\n'
                    else:
                        arena['held'] = True
                        logs[slot] += 'SPAWN arenakeep ready: actor release verified where required, arena data held; replay may end\n'
                elif args[2] == 'arenarestore' and arena_route == 'roomexit' and room.get(slot) != 'world':   # world-only since feat/roomexit
                    logs[slot] += 'SPAWN arenarestore refused: arenarestore needs settled open-world gameplay after roomexit\n'
                elif args[2] == 'arenarestore':
                    arena['restored'] = True
                    logs[slot] += 'SPAWN arenarestore: territory listed 1, unit loaded, body link loaded 0x6000\n'
                else:
                    arena['held'] = False
                    logs[slot] += 'SPAWN arenadrop: its object collection 0x5000 given back\n'
            if (spawnfar or spawnfar_data or arenakeep) and args[:2] == ('cmd', 'puppet.cargo') and args[2] in far_lines:
                far_sent.append(args[2:]); arena_events.append(args[2:])
                if arenakeep and args[2] == 'catcherfar_drop': arena['dropped'] = True
                if arenakeep and args[2] == 'catcherkept':
                    logs[slot] += 'SPAWN catcherkept: 0 kept\n' if arena['dropped'] else far_lines[args[2]]
                    if not arena['dropped']:
                        loaded = room.get(slot) == 'arena' or arena['restored']
                        logs[slot] += 'SPAWN kept body link of 25077d01fc7d: ' + ('loaded, 0x6000 vtable 0x3cfbc38, references 3' if loaded else 'not loaded') + '\n'
                    if arena['held']:
                        for what in ('scene of territory', 'its object collection', 'body data of resource'):
                            logs[slot] += f'SPAWN arena held {what} 0x4000: same object, references 3\n'
                else:
                    if arena_route == 'roomexit' and args[2] == 'catcherfar':
                        arena['far'] = True; logs[slot] += 'SPAWN catcherfar recreated boss: actor id 0x6000, actor 0x7000, unit live 1\n'
                    if args[2] == 'catcherat_end': arena['far'] = False
                    logs[slot] += far_lines[args[2]]
            if (missioncheck or missionstart) and args[:3] == ('cmd', 'puppet.cargo', 'missioncheck'):
                far_sent.append(args[2:]); i, f = args[3], args[4]
                logs[slot] += f"SPAWN missioncheck {i} flag {f}: record 0x1, resource 0x2, kind 4; flags rule passes, version 1 (ok), running or queued no; the game's check says {'yes' if room.get(slot) or f == '1' else 'no'}\n"
                logs[slot] += f"SPAWN missioncheck {i} flag {f}: running list no (0 listed), queue at 0/1 (+8 1, +9 0x0), deferred list no (0 listed)\n"
            if (spawnfar or spawnfar_data or missionstart) and args[:3] == ('cmd', 'puppet.ride', 'goto'):
                far_sent.append(args[1:]); logs[slot] += 'RIDE goto done\n'
            if args[0] == 'launch':
                launches.append((slot, live.tag)); started.pop(slot, None); room.pop(slot, None); skipped.pop(slot, None)
                arena.update(held=False, released=False, restored=False, dropped=False, quit_selected=False)
                if mode == 'map': logs[slot] = 'STORYBOSS ready\n' + arena_stale_reply   # a new run writes a new log
            if args[0] == 'wait': return 'AUTO in game'
            if args[0] == 'alive': return 'True'
            if args[0] == 'pad':
                pads.append((slot, args[1:])); logs[slot] += 'PAD script finished\n'
                arena_events.append(('pad', *args[1:]))
                if arenakeep and arena['released'] and arena_quit_ok:
                    previous = room.get(slot)
                    # the replay's pause menu is Tips / System; System is Options / Log In / Return to Title Screen /
                    # Quit Game; Return to Title asks a confirm, then the title screen, whose first entry loads the latest
                    # save (here the private room).
                    if previous == 'arena' and args[1] == 'tap ESC': room[slot] = 'replay-pause'
                    elif previous == 'replay-pause' and args[1] == 'tap UP': arena['quit_selected'] = True
                    elif previous == 'replay-pause' and args[1] == 'tap ENTER' and arena['quit_selected']: room[slot] = 'system'; arena['ups'] = 0
                    elif previous == 'system' and args[1] == 'tap UP': arena['ups'] = arena.get('ups', 0) + 1
                    elif previous == 'system' and args[1] == 'tap ENTER' and arena.get('ups') == 2: room[slot] = 'quit-confirm'; arena['ok'] = False
                    elif previous == 'quit-confirm' and args[1] == 'tap LEFT': arena['ok'] = True   # Cancel is highlighted first
                    elif previous == 'quit-confirm' and args[1] == 'tap ENTER': room[slot] = 'title' if arena.get('ok') else 'system'
                    elif previous == 'title' and 'tap ENTER' in args: room[slot] = 'return-loading'
                    elif previous == 'return-loading' and args[1].startswith('point 0.51 0.866'):
                        room[slot] = 'room'
                        if arena_route == 'roomexit':   # the watcher writes every change: the replay over, the room again
                            logs[slot] += 'REPLAY boss replay runs 0, BossBattle 0, AfterBeatBoss 0, GameOver 0, private room 1\n'
                if arenakeep and arena_route == 'load':
                    if (room.get(slot) == 'dead' and args.count('tap DOWN') == 2 and 'tap ENTER' in args or
                        room.get(slot) == 'replay-pause' and args[1] == 'tap L'): room[slot] = 'load-menu'
                    elif room.get(slot) == 'load-menu' and args[1] == 'tap ENTER': room[slot] = 'load-confirm'
                    elif room.get(slot) == 'load-confirm' and args[1] == 'tap ENTER': room[slot] = 'world'
                if room.get(slot) == 'room' and args[1].startswith('point 0.855 0.845'): skipped[slot] = skipped.get(slot, 0) + 1
                if room.get(slot) == 'loading' and args[1].startswith('point 0.51 0.866'):   # Resume Game
                    resumed[slot] = resumed.get(slot, 0) + 1
                    if resumed[slot] >= resumes:
                        room[slot] = 'arena'
                        if slot in die and slot not in dead: room[slot] = 'dead'; dead.add(slot)   # alone, Game Over
                if room.get(slot) == 'dead' and args[1:3] == ('tap ENTER', 'wait 3000'): room[slot] = 'room'; resumed.pop(slot, None)
                if room.get(slot) == 'room' and menu_key in args: room[slot] = 'menu'
                if room.get(slot) == 'room' and 'tap 4' in args:   # '4 Examine Figures' opens the figures view (unless lost)
                    if lose_four.get(slot, 0) > 0: lose_four[slot] -= 1
                    else: room[slot] = 'figures'
                if room.get(slot) is None and 'key F 2000' in args: room[slot] = 'terminal'
                if room.get(slot) == 'terminal' and args[-2:] == ('tap ENTER', 'wait 3000'):
                    room[slot] = 'room'   # the mod's replay watcher logs the change
                    logs[slot] += 'REPLAY boss replay runs 0, BossBattle 0, AfterBeatBoss 0, GameOver 0, private room 1\n'
            if room.get(slot) == 'loading' and stalls.get(slot, 0) > 0 and args[0] in ('cmd', 'pad'):
                stalls[slot] -= 1   # on the whale's long load the mod takes no command file
                raise RuntimeError(f'ds s{slot} {args[0]} failed (1): puppet.ui still pending; mod not ticking?')
            if args[:3] == ('cmd', 'puppet.ui', 'state'):
                cutscene = room.get(slot) == 'room' and skipped.get(slot, 0) < cutscenes
                logs[slot] += {'terminal': 'UI state: menu flags=TerminalOperation page=x world=1\n',
                               'menu': 'UI state: menu flags=PrivateRoom page=7:ui_nightmares world=1\n',
                               'loading': 'UI state: loading flags=WaitCloseLoadingScreen page=unknown world=1\n',
                               'arena': 'UI state: gameplay flags=BossBattle page=unknown world=1\n',
                               'replay-pause': 'UI state: menu flags=BossBattle+SystemPause page=1:ui_pause_menu_view world=1\n',
                               'quit-confirm': 'UI state: paused flags=PauseMenu+BossBattle+SystemPause page=3:ui_ingame_pause_menu_view world=1\n',   # the dialog reads as the pause menu
                               'system': 'UI state: paused flags=PauseMenu+BossBattle+SystemPause page=3:ui_ingame_pause_menu_view world=1\n',
                               'title': 'UI state: menu flags=SystemPause page=8:ui_title_menu_view world=0\n',
                               'return-loading': 'UI state: loading flags=PrivateRoom+Loading+DirectIntoPrivateRoom page=unknown world=1\n',
                               'load-menu': 'UI state: menu flags=SystemPause page=4:ui_load_game_menu_view world=1\n',
                               'load-confirm': 'UI state: menu flags=SystemPause page=6:ui_common_dialogue world=1\n',
                               'dead': 'UI state: busy flags=GameOver+BossBattle+Annihilation page=unknown world=1\n',
                               'figures': 'UI state: cutscene flags=PrivateRoom+Cutscene+StayPrivateRoom page=unknown world=1\n',
                               'room': 'UI state: cutscene flags=PrivateRoom+Cutscene page=unknown world=1\n' if cutscene else
                                       ('UI state: busy flags=PrivateRoom+StayPrivateRoom+Setup page=unknown world=1\n' if arena_room_stuck and arena['released'] else
                                        'UI state: busy flags=PrivateRoom+StayPrivateRoom page=unknown world=1\n')}.get(room.get(slot), 'UI state: gameplay flags= page=unknown world=1\n')
            if args[:3] == ('cmd', 'puppet.cargo', 'missionstart'):
                sends.append((slot, 'missionstart ' + args[3]))
                logs[slot] += f"SPAWN missionstart {args[3]}: started (0x33b80a0(S, id, 0, 0)): rec+0x28 1, running or queued yes, fact 12 1\n"
                logs[slot] += 'REPLAY boss replay runs 1, BossBattle 1, AfterBeatBoss 0, GameOver 0, private room 0\n'
                kind = map_kinds.get(args[3], -1)
                if kind >= 0: logs[slot] += 'BOSSLIFE replay 1, BossBattle 1; catchers 100%% (type %d)\n' % kind
                started[slot] = int(args[3]); room[slot] = 'loading'
            if args[:3] == ('cmd', 'puppet.cargo', 'replaycode'):
                sends.append((slot, args[3]))
                if slot in ignore_first and slot not in ignored: ignored.add(slot); return ''   # s0's code did nothing
                if slot in never: return ''
                code = int(args[3]) % 256
                if (int(args[3]) >= 256) != (form == 'flag'): return ''   # only CODE+256 started a replay
                if mode == 'map' and map_kinds.get(str(code)) is None: return ''
                logs[slot] += 'REPLAY boss replay runs %d, BossBattle 1, AfterBeatBoss 0, GameOver 0, private room 0\n' % (1 if replay else 0)
                if mode == 'map' and map_kinds[str(code)] >= 0: logs[slot] += 'BOSSLIFE replay 1, BossBattle 1; catchers 100%% (type %d)\n' % map_kinds[str(code)]
                started[slot] = code; room[slot] = 'loading'
            if args[:3] == ('cmd', 'puppet.cargo', 'catcher' if shape == 'catcher' else 'storybosshit'):
                n = int(args[3]) - 100
                for s in (0, 1): life[s] = max(life[s] - n * (2 if duplicate else 1), .05)
                counters.update(damage_applied=1, states_taken=1, reports=1)
            if args[:3] == ('cmd', 'puppet.cargo', 'bossstrike') and shape not in ('higgs', 'cliff') and fight['role'][slot] == 'visitor':
                # the hematic finishing attack on the visitor's asleep copy: the game's own damage, reported and mirrored once
                logs[slot] += 'BOSSMIRROR strike: delivered 500 to the BT Titan (an asleep copy)\n'
                if shape == 'titan':
                    for s in (0, 1): logs[s] += 'BOSSMIRROR titan part 2 porter 0 amount 500.000000 delivered\n'
                    logs[owner] += 'STORYBOSS titan hit through the game for player 2\n' * (2 if duplicate else 1)
                for s in (0, 1): life[s] -= 7 * (2 if duplicate else 1)
            if args[:3] == ('cmd', 'puppet.cargo', 'bossstrike') and shape in ('higgs', 'cliff') and fight['role'][slot] == 'visitor':
                # mod/bossmirror_glue.cpp: the copy's applier catches the hit, the owner applies the pinned attack's life damage scaled for 2
                attack = 0x47 if shape == 'cliff' else 0x104
                drop = (505. if shape == 'cliff' else 1190.) * (2 / 3) / (1000. if shape == 'cliff' else 6000.) * 100
                logs[slot] += f'BOSSMIRROR strike: delivered 500 to {shape.title()}\nBOSSMIRROR hit captured on the copy: attack {attack} amount 500.000000 no point\n'
                logs[1 - slot] += f"STORYBOSS player {202 - slot}'s hit (attack {attack}) applied through the game's hit path\n"
                for s in (0, 1): life[s] = max(life[s] - drop * (2 if duplicate else 1), 0.)
                if life[0] <= 0:   # the owner's boss died on the relayed hit; the visitor's copy gets the real defeat
                    beaten[1 - slot] = True
                    if copy_defeat:
                        logs[slot] += "BOSSMIRROR the owner's boss was defeated: the copy gets the real defeat\nBOSSMIRROR the copy's defeat ran after 1 hit(s)\n"
                        beaten[slot] = True
            return ''
        def boss_reader(slot, kind):
            self.assertEqual(kind, 'boss')
            if arena_route == 'roomexit' and room.get(slot) == 'world':   # the far fight's boss, out in the world
                return dict(boss_battle=False, catchers=[dict(id=9, kind=3, life=100., record_life=100., at=[1185., 295., 149.])] if arena.get('far') else [])
            if mode != 'campaign' and room.get(slot) != 'arena':   # read during the replay's load
                raise RuntimeError('group_features_read.py failed: ValueError: active catcher has no entity')
            if mode == 'map':
                k = map_kinds.get(str(started.get(slot)))   # -1: a replay with no catcher (code 289's golden BT)
                return dict(boss_battle=k is not None, catchers=[] if k is None or k < 0 else [dict(id=9, kind=k, life=100., record_life=100., at=None)])
            if mode == 'campaign' and len(launches) // 2 <= boss_at:   # this candidate holds no boss: the beach's bits, no catcher
                return dict(boss_battle=False, states=['M650Beach'], catchers=[])
            if shape == 'higgs':   # Higgs: no catcher, his life on his actor
                return dict(boss_battle=True, catchers=[], after_beat=beaten[slot],
                            higgs=dict(phase=3 if beaten[slot] else 0, life=life[slot] * 60, full=6000., percent=None if beaten[slot] else life[slot]))
            if shape == 'cliff':
                return dict(boss_battle=True, catchers=[], higgs=None, after_beat=beaten[slot],
                            cliff=dict(life=life[slot] * 10, full=1000., percent=life[slot], dead=beaten[slot], state=2 if beaten[slot] else 0))
            return dict(boss_battle=mode == 'campaign', catchers=[dict(id=9, kind=3, life=life[slot], record_life=life[slot], at=[1., 2., 3.],
                                                                       **(dict(titan=True) if shape == 'titan' else {}))])
        def status(slot, name, *args, timeout=90):
            if name == 'bossprobe_read.py': return probe_reader(slot, *args)
            if name == 'spawners_read.py': return spawn_reader(slot, *args, timeout=timeout)
            if name == 'bossdata_read.py':
                data_reads.append(args); arena_events.append(('bossdata_read', *args))
                if arenakeep and arena_gameover and not arena['released'] and room.get(slot) == 'arena': room[slot] = 'dead'
                if arena_data_error: raise RuntimeError('body-data reader unavailable')
                return dict(resources=[dict(resource=a) for a in args if a != '--missions'],
                            territories=[dict(territory='0x1000', mission_matches={'ab' * 16: dict(offsets=['0x98'], missions=['0x77000'])})] if '--missions' in args else [])
            return {'status': {'group_bosses': dict(role=fight['role'][slot], joined=fight['role'][slot] == 'visitor',
                    owner=201 + owner, fight=1, kind=kind, replays=mode != 'campaign', **counters)}}
        def require(name, value, essential=True):
            if not value: raise AssertionError(name)
            checks[name] = True
            return value
        def run_stages(stages, fresh=()):
            stage_names.extend(n for n, _ in stages)
            for _, action in stages: action()
        stage_names = []
        live = SimpleNamespace(setup=lambda *a, **k: None, reader=boss_reader, require=require, alive=lambda *a: True,
                               skip=lambda *a: None, tools=KIT, ok=True, finish=lambda: None, tag='gn1a', run_stages=run_stages,
                               wait_ui=lambda slot, predicate, timeout: (lambda u: u if predicate(u) else None)(scope['ui'](slot)))
        logs = [line + 'OTHERS near 1 connected 1 bodies made 1 shown 1\n' for line in logs]
        runtime = SimpleNamespace(reader=status, run=lambda slot: dict(created=1), active={0: 'a', 1: 'b'},
                                  cleanup=lambda *a: None, no_faults=lambda slot, launches: True)
        scope = dict(live=live, runtime=runtime, mods=[], originals=[], ds=ds, log=lambda slot: logs[slot], report={},
            since=lambda slot: logs[slot], parallel=lambda actions: [a() for a in actions], WAITUI=True,
            re=re, time=SimpleNamespace(sleep=lambda _: None, monotonic=lambda: 0.), until=lambda pred, *a: pred(), WAIT=0, WATCH_S=0, WALK_MS=1,
            PROBE=probe, SPAWNPROBE=spawnprobe, SPAWNPROBE_PATHS=True, SPAWNFAR=spawnfar, SPAWNFAR_AT='1145,295,165', SPAWNFAR_GROUND_Z=149.0, SPAWNFAR_FORCE=False, SPAWNFAR_DATA=spawnfar_data, SPAWNFAR_SCENE=spawnfar_data, MISSIONCHECK=missioncheck, WARRIORS=False, WARWORLD=False, WARWORLD_LOAD=False,
            ARENAKEEP=arenakeep, ARENAKEEP_WAIT=1, ARENAKEEP_ROUTE=arena_route, GAMEOVER_DOWNS={}, LOAD_ROW=1, ARENAKEEP_FORCE=arena_force,
            ROOMEXIT=arena_route == 'roomexit', STORYLOAD=False, ROOMEXIT_SETTLE=[], ROOMEXIT_WAIT=1, ROOMEXIT_TRIES=3, ROOMEXIT_OBSERVE=60, ROOMEXIT_AHEAD_M=40.0,
            ARENAKEEP_QUIT=arena_quit if arena_quit is not None else 'tap ESC;wait 2500|tap UP;wait 800|tap ENTER;wait 2000|tap UP;wait 700|tap UP;wait 700|tap ENTER;wait 2500|tap LEFT;wait 800|tap ENTER;wait 4000', TITLE_ROW=0,
            MISSIONSTART=list(missionstart), MISSIONSTART_WAIT=1, MISSIONSTART_AT='668,252,175', APPLIER='', WARSHELLS=False,
            DEFEAT=defeat, DEFEAT_WAIT=1, DEFEAT_ROUNDS=3, STRIKE=strike, APPLIER_ATTACK={'cliff': 0x47, 'higgs': 0x104}, APPLIER_RAW={'cliff': 505.0, 'higgs': 1190.0},
            MISSION_BY_CODE={'33': ('20610', 'titan')},
            REPLAY_IDS=(320, 25640), SPAWNFAR_ROUTE='goto', SPAWNFAR_QUIT='', SPAWNFAR_EXIT='', PROBE_AT=(3, 10), PROBE_LATE=30, HIGGS=shape == 'higgs', CLIFF=shape == 'cliff', PROBE_SCAN='150', PROBE_HIT=list(probe_hit), ROOM_PATH='terminal', ROOM_DISCOVER=discover, ROOM_ENTRY='up', ROOM_SUB=0,
            ROOM_STEPS=[['tap 4', 'wait 3000']], RESUME='point 0.51 0.866 1500 LMB', LOAD_TRIES=40, BEGUN_S=20,
            DEATH=('GameOver', 'PlayerDied', 'Annihilation'), NOT_TICKING_TRIES=18, NOT_TICKING_MARK='mod not ticking',
            NOT_TICKING='UI state: loading flags=unknown (mod not ticking: a command is still pending)',
            DISCOVER_STEPS=[['look 1 0 400', 'wait 700']] * 2 + [['key F 2000', 'wait 1500'], ['key E 2000', 'wait 1500']],
            ROOM_MENU=[['wait 1500'], ['tap ENTER', 'wait 2500']], SKIP='point 0.855 0.845 {} LMB', SKIP_TRIES=17,
            SAVES=list(saves), MAP=mode == 'map', REPLAY='289' if mode == 'replay' else '', LETTERS='abcdefgh', CODES=list(codes),
            SHOWN=r'OTHERS near 1 connected 1 bodies made 1 shown 1',
            subprocess=SimpleNamespace(PIPE=-1, run=lambda *a, **k: SimpleNamespace(returncode=0), Popen=lambda *a, **k: SimpleNamespace(communicate=lambda timeout=None: ('{}', ''))),
            BASELINES=smoke.BASELINES, first_lives_equal=reader.first_lives_equal, traceback=__import__('traceback'),
            check=lambda name, value: checks.update({name: bool(value)}))
        exec(compile(ast.Module(body, []), 'bosses:scenario', 'exec'), scope)
        self.assertTrue(live.ok, scope['report'].get('error'))
        self.assertTrue(all(v for k, v in checks.items() if k not in failing), checks)
        report = scope['report']; report['checks'] = checks
        report['pads'] = pads; report['stage_names'] = stage_names; report['sends'] = sends; report['far_sent'] = far_sent; report['data_reads'] = data_reads; report['arena_events'] = arena_events
        if mode == 'map': return report
        if shape in ('higgs', 'cliff'):   # the visitor's hit is the pinned attack's, relayed (bossstrike), not 15 points
            if not defeat: self.assertEqual([round(v, 3) for v in life], [round(60 - (505 / 1000 if shape == 'cliff' else 1190 / 6000) * 200 / 3, 3)] * 2)
        else: self.assertEqual(life, [53.0, 53.0] if strike else [45.0, 45.0])
        if mode == 'replay': return report
        self.assertEqual(report['chosen'], saves[boss_at])
        self.assertEqual(list(report['candidates']), list(saves[:boss_at + 1]))
        self.assertEqual([t for _, t in launches], ['gn1a', 'gn1a', 'gn1b', 'gn1b', 'gn1c', 'gn1c'][:2 * (boss_at + 1)])
        if boss_at: self.assertEqual(report['candidates'][saves[0]]['trigger'], dict(forward_ms=1))

    def test_story_boss_hits_once_in_a_campaign_fight_with_either_owner(self):
        self.run_boss_scenario(owner=0)
        self.run_boss_scenario(owner=1)
        self.run_boss_scenario(boss_at=1)   # the first checkpoint holds no boss: the second is launched and fought
        self.run_boss_scenario(boss_at=2, saves=('quicksave21', 'quicksave22', 'quicksave0'))
        with self.assertRaises(AssertionError): self.run_boss_scenario(boss_at=2)   # no candidate holds a boss
        for mutant in (dict(duplicate=True), dict(replay=True), dict(refused=True)):
            with self.subTest(**mutant), self.assertRaises(AssertionError):
                self.run_boss_scenario(**mutant)

    def test_replay_presses_4_again_when_the_figures_view_did_not_open(self):
        # s0's '4 Examine Figures' was lost (UI stayed busy PrivateRoom), so its codes did nothing.
        report = self.run_boss_scenario(mode='replay', replay=True, lose_four={0: 1})
        names = [st['name'] for st in report['replay']['room_s0']['room_steps']]
        self.assertIn('06-figures-retry1', names)
        self.assertTrue(report['replay']['room_s0']['figures_open'])
        self.assertTrue(report['replay']['room_s1']['figures_open'])
        self.assertNotIn('06-figures-retry1', [st['name'] for st in report['replay']['room_s1']['room_steps']])
        self.assertEqual(report['replay']['in_play'], [True, True])
        # both presses lost: the check reports the view closed (and the run fails later at replay_began_both)
        report_closed = None
        try: report_closed = self.run_boss_scenario(mode='replay', replay=True, lose_four={0: 3})
        except AssertionError: pass

    def test_replay_resends_to_a_copy_that_did_not_begin_and_restarts_after_a_lonely_death(self):
        report = self.run_boss_scenario(mode='replay', replay=True, ignore_first=(0,))
        self.assertEqual(report['sends'], [(0, '289'), (1, '289'), (0, '289')])   # resent to s0 only (289 is already +256)
        self.assertEqual(report['replay']['began'], [{'s0': True, 's1': True}])
        self.assertEqual(report['replay']['in_play'], [True, True])
        self.assertEqual(report['replay']['send_to_play_s'], [0.0, 0.0])
        self.assertFalse(report['replay']['retried'])
        # s1 dies alone: back to the room (Return to Private Room) and both start again together, once.
        report = self.run_boss_scenario(mode='replay', replay=True, die=(1,))
        self.assertEqual(report['replay']['died_waiting'], [1])
        self.assertTrue(report['replay']['retried'])
        self.assertEqual(report['replay']['back_in_room'], {1: True})
        self.assertEqual(report['sends'], [(0, '289'), (1, '289'), (1, '289')])   # s0 is in the fight: only s1 again
        self.assertEqual(report['replay']['fight_kept'], [0])
        self.assertEqual(report['replay']['in_play'], [True, True])
        # A copy whose code never starts fails the stage instead of counting its room as play (in_play [true, true]).
        with self.assertRaises(AssertionError):
            self.run_boss_scenario(mode='replay', replay=True, never=(0,))

    def test_a_load_where_the_mod_does_not_tick_is_waited_for_not_fatal(self):
        report = self.run_boss_scenario(mode='replay', replay=True, stall={1: 6})
        self.assertTrue(report['replay']['load_s1']['load_began'])   # the first stalled read: a load began
        self.assertEqual(report['replay']['load_s1']['not_ticking_reads'], 5)   # the other five, waited through
        self.assertEqual(report['replay']['in_play'], [True, True])
        with self.assertRaises(AssertionError):   # still not ticking after three minutes: not in play, the stage fails
            self.run_boss_scenario(mode='replay', replay=True, stall={1: 99})

    def test_warm_alive_is_the_process_answer_asked_again_never_a_mod_command(self):
        runtime = smoke.Runtime.__new__(smoke.Runtime)
        runtime.active = {1: 'w1a'}; runtime.cwd = '.'
        answers = iter([RuntimeError('ds s1 alive failed'), 'unknown: Windows could not be asked', 'True'])
        def ds(slot, tag, *args, timeout=600):
            self.assertEqual(args, ('alive',))
            a = next(answers)
            if isinstance(a, Exception): raise a
            return a
        runtime.ds = ds
        with patch('feature_smoke.time.sleep'):
            self.assertTrue(runtime.process_alive(1, 'w1a'))
            runtime.ds = lambda *a, **k: 'False'
            self.assertFalse(runtime.process_alive(1, 'w1a'))
            def broken(*a, **k): raise RuntimeError('helper failed')
            runtime.ds = broken; runtime.run = lambda slot: {'pid': 42}
            from types import SimpleNamespace
            with patch('feature_smoke.subprocess.run', return_value=SimpleNamespace(stdout='True\n')) as run:
                self.assertTrue(runtime.process_alive(1, 'w1a'))   # tasklist by pid last
                self.assertIn('winproc.running(42)', run.call_args[0][0][-1])
        source = (KIT / 'feature_smoke.py').read_text()
        between = source[source.index('    def between('):source.index('    @staticmethod', source.index('    def between('))]
        self.assertIn('process_alive', between)
        self.assertNotIn("'cmd'", between)
        self.assertIn('runtime.process_alive', (KIT / 'group_live.py').read_text())

    def test_story_boss_from_a_replay_needs_fact_12_and_a_known_boss_kind(self):
        report = self.run_boss_scenario(mode='replay', replay=True)
        self.assertEqual([l for l in report['replay_lines'][0] if l[0] == '1'], [('1', '1')])
        with self.assertRaises(AssertionError): self.run_boss_scenario(mode='replay', replay=False)   # not a replay
        self.run_boss_scenario(mode='replay', replay=True, kind=110)   # a catcher replay (code 287) is a boss too
        titan = self.run_boss_scenario(mode='replay', replay=True, kind=112, shape='titan')   # no base component: the mod's writer
        self.assertEqual(titan['hit_command'], 'storybosshit')
        higgs = self.run_boss_scenario(mode='replay', replay=True, kind=113, shape='higgs')   # Higgs: read on his actor
        self.assertEqual((higgs['hit_command'], higgs['catcher_kinds']), ('storybosshit', [['higgs'], ['higgs']]))
        cliff = self.run_boss_scenario(mode='replay', replay=True, kind=114, shape='cliff')
        self.assertEqual((cliff['hit_command'], cliff['catcher_kinds']), ('storybosshit', [['cliff'], ['cliff']]))
        self.assertEqual(cliff['visitor_hit']['command'], 'bossstrike 500')   # the visitor's hit through the game's hit path
        self.assertTrue(cliff['checks']['visitor_hit_caught'] and cliff['checks']['visitor_hit_applied_once'])
        with self.assertRaises(AssertionError): self.run_boss_scenario(mode='replay', replay=True, kind=114, shape='cliff', duplicate=True)
        with self.assertRaises(AssertionError): self.run_boss_scenario(mode='replay', replay=True, kind=109)
        with self.assertRaises(AssertionError): self.run_boss_scenario(mode='replay', replay=True, duplicate=True)
        with self.assertRaises(AssertionError): self.run_boss_scenario(mode='campaign', replay=True)   # campaign needs fact 12 clear

    def test_a_giants_visitor_hit_can_be_the_games_own_hit_applied_once(self):
        report = self.run_boss_scenario(mode='replay', replay=True, kind=111, shape='catcher', strike=True)   # the whale
        self.assertEqual((report['visitor_strike']['before'], report['visitor_strike']['after']), (60.0, 53.0))
        self.assertTrue(report['checks']['visitor_strike_delivered'] and report['checks']['hit_once_s0'])
        with self.assertRaises(AssertionError):   # a hit counted twice: the lives never agree on one lower value
            self.run_boss_scenario(mode='replay', replay=True, kind=111, shape='catcher', strike=True, duplicate=True)
        # The titan needs a realized part and a porter on both sides.
        titan = self.run_boss_scenario(mode='replay', replay=True, kind=112, shape='titan', strike=True)
        self.assertTrue(titan['checks']['titan_owner_hit_once'] and titan['checks']['titan_attacker_s0'] and titan['checks']['titan_attacker_s1'])
        self.assertTrue(titan['checks']['hit_once_s0'] and titan['checks']['hit_once_s1'])

    def test_a_human_boss_is_fought_to_its_defeat_counted_in_both_games(self):
        for shape, kind in (('cliff', 114), ('higgs', 113)):
            report = self.run_boss_scenario(mode='replay', replay=True, kind=kind, shape=shape, defeat=True)
            self.assertIn('defeat', report['stage_names'])
            for name in ('defeat_last_blow_relayed', 'defeat_owner_boss', 'defeat_counted_owner', 'defeat_visitor_copy_real', 'defeat_visitor_copy_ran',
                         'defeat_counted_visitor', 'defeat_no_game_over'):
                self.assertTrue(report['checks'][name], name)
            self.assertTrue(report['defeat']['rounds'][0]['lowered'])   # the dev aid took the owner's life to the floor first
        # the visitor's copy not given its defeat: not counted in the visitor's game, the run fails
        with self.assertRaises(AssertionError):
            self.run_boss_scenario(mode='replay', replay=True, kind=114, shape='cliff', defeat=True, copy_defeat=False)

    def test_map_reports_each_code_with_its_catcher_kind_and_a_new_launch(self):
        report = self.run_boss_scenario(mode='map', replay=True, codes=('31', '32', '33'), saves=('autosave6',),
                                        map_kinds={'31': 2, '33': 3})
        self.assertEqual(report['codes'], {'31': 'whale', '32': None, '33': 'titan'})
        self.assertEqual(report['map']['31']['started_with'], '287')   # CODE+256 first
        self.assertTrue(report['map']['31']['in_play'])
        self.assertEqual(len(report['map']['31']['load_clicks']), 2)   # two Resume Game clicks, then play
        self.assertIsNone(report['map']['32']['started_with'])
        self.assertTrue(report['map']['31']['in_room'])
        self.assertEqual(report['map']['33']['bosslife_types'], ['3'])
        with self.assertRaises(AssertionError):   # nothing started at all
            self.run_boss_scenario(mode='map', replay=True, codes=('31',), saves=('autosave6',), map_kinds={})

    def test_map_probe_reads_twice_after_play_scans_and_hits_only_what_it_can(self):
        calls = []
        def reader(slot, kind, *args):
            calls.append((slot, kind) + args)
            if kind == 'scan': return dict(outside_actor_manager=['0x5000'], entities=[])
            return dict(state=dict(states=['BossBattle']), catchers=dict(catchers=[]),
                        units=[dict(vtable='0x3db71b8', known='Mule', live=4, count=9), dict(vtable='0x3e00000', known=None, cls='X', live=1, count=1)],
                        boss_candidates=[dict(id='0x2000', unit_vtable='0x3e00000', unit_live=1, cls='X', full=1000., percent=75., distance=20.)])
        report = self.run_boss_scenario(mode='map', replay=True, codes=('31', '33'), saves=('autosave6',), map_kinds={'31': 0, '33': -1},
                                        probe=True, probe_reader=reader)
        catcher, golden = report['map']['31'], report['map']['33']
        self.assertEqual(sorted(catcher['probes']), ['after_hit', 'scan', 't10', 't3', 't30'])   # a catcher: the lab hit, then a probe
        self.assertEqual(sorted(golden['probes']), ['scan', 't10', 't3', 't30'])                 # no catcher, no pad hit: three probes
        self.assertEqual((golden['kind'], golden['catcher_types']), (None, []))
        self.assertEqual(golden['probe_summary']['t3']['unknown_units'], ['0x3e00000:X:1/1'])
        self.assertEqual(golden['probe_summary']['t10']['candidates'][0]['id'], '0x2000')
        self.assertEqual(golden['probe_scan_outside_actor_manager'], ['0x5000'])
        self.assertEqual(sorted(c[1:] for c in calls), [('actors',)] * 7 + [('scan', '150')] * 2)
        self.assertTrue(all(c[0] == 0 for c in calls))
        hit = self.run_boss_scenario(mode='map', replay=True, codes=('33',), saves=('autosave6',), map_kinds={'33': -1}, probe=True,
                                     probe_reader=reader, probe_hit=('press RB 150', 'wait 1500'))
        self.assertEqual(hit['map']['33']['probes']['after_pad_hit']['hit'], 'PAD script finished')
        self.assertIn((0, ('press RB 150', 'wait 1500')), hit['pads'])
        def broken(slot, kind, *args): raise RuntimeError('bossprobe_read.py failed: OSError: ReadProcessMemory')
        failed = self.run_boss_scenario(mode='map', replay=True, codes=('31', '33'), saves=('autosave6',), map_kinds={'31': 0, '33': -1},
                                        probe=True, probe_reader=broken)
        self.assertEqual(failed['codes'], {'31': 'octopus', '33': None})   # a failed probe never ends the map
        self.assertIn('ReadProcessMemory', failed['map']['33']['probe_summary']['t3']['error'])
        quiet = self.run_boss_scenario(mode='map', replay=True, codes=('31',), saves=('autosave6',), map_kinds={'31': 0}, probe_reader=reader)
        self.assertNotIn('probes', quiet['map']['31'])   # BOSSES_PROBE off: no probe

    def test_map_spawnprobe_reads_the_arena_once_the_boss_is_up_and_survives_a_failed_read(self):
        asked = []
        def spawn_reader(slot, *args, timeout=90):
            asked.append((slot, args, timeout))
            if '--paths' in args: raise RuntimeError('spawners_read.py failed: timed out')
            return dict(units=[dict(index=3, **{'class': 'Catcher'}, pool=1, live=1, free=0, catcher_type='titan')],
                        catchers=dict(territories=[dict(uuid='ab' * 8, type='titan', centre=[1., 2., 3.], encounter_radius=300.,
                                                        unit_loaded=True, unit_free=0)], records=[dict(active=True)], cleared_spheres=[]),
                        reinforce=dict(count=0), catcher_types_spawnable_here=[])
        report = self.run_boss_scenario(mode='map', replay=True, codes=('33',), saves=('autosave6',), map_kinds={'33': 3},
                                        spawnprobe=True, spawn_reader=spawn_reader)
        seen = report['map']['33']
        self.assertEqual([(a, t) for _, a, t in asked], [(('--json',), 90), (('--json', '--paths'), 240)])
        self.assertTrue(seen['spawners_summary']['whale_or_titan_loaded'])
        self.assertEqual(seen['spawners_summary']['fight_active'], 1)
        self.assertIn('timed out', seen['spawners_paths']['error'])
        quiet = self.run_boss_scenario(mode='map', replay=True, codes=('33',), saves=('autosave6',), map_kinds={'33': 3})
        self.assertNotIn('spawners', quiet['map']['33'])   # BOSSES_SPAWNPROBE off: no read
        env = dict(offline_env(), BOSSES_MAP='1', BOSSES_SPAWNPROBE='1', BOSSES_MAP_CODES='33,42')
        plan = json.loads(subprocess.run([sys.executable, '-B', str(KIT / 'bosses_smoke.py'), 'example', '--dry'], env=env,
                                         capture_output=True, text=True, timeout=10, check=True).stdout)
        self.assertEqual((plan['codes'], len(plan['spawnprobe']['reads'])), (['33', '42'], 2))

    def test_map_spawnfar_keeps_the_arena_territory_and_fights_with_it_away(self):
        report = self.run_boss_scenario(mode='map', replay=True, codes=('33',), saves=('autosave6',), map_kinds={'33': 3}, spawnfar=True)
        far = report['map']['33']['spawnfar']
        self.assertEqual(far['type'], 3)   # the titan's catcher type, from the boss read
        self.assertEqual(far['keep']['refs'], dict(uuid='25077d01fc7d', type='titan', territory=[1, 2], resource=[1, 2]))
        self.assertEqual(far['goto']['done'], True)
        self.assertEqual(far['point'], [1185.0, 295.0, 149.0])   # 40 m east of the porter
        self.assertTrue(far['porter_on_ground'])
        self.assertEqual(far['stand_in_mode'], 1)   # S 2 only with BOSSES_SPAWNFAR_FORCE=1
        self.assertEqual(far['porter_heights'], [149.0, 149.0])   # read until two agree
        self.assertTrue(far['far']['started'])
        self.assertEqual([a[0] for a in report['far_sent']],
                         ['catcherkeep', 'catcherkept', 'puppet.ride', 'catcherkept', 'muleat', 'muleat', 'catcherfar', 'catcherfar', 'catcherat_end', 'catcherfar_drop', 'catcherkept'])
        self.assertEqual(report['far_sent'][0], ('catcherkeep', '3'))
        self.assertEqual(report['far_sent'][6][-1], '3')     # first without a stand-in (refused by the mod)
        self.assertEqual(report['far_sent'][7][-2:], ('3', '1'))   # then with one
        quiet = self.run_boss_scenario(mode='map', replay=True, codes=('33',), saves=('autosave6',), map_kinds={'33': 3})
        self.assertNotIn('spawnfar', quiet['map']['33'])   # BOSSES_SPAWNFAR off: nothing sent

    def test_map_spawnfar_data_reads_in_the_arena_after_the_keep_and_away(self):
        report = self.run_boss_scenario(mode='map', replay=True, codes=('33',), saves=('autosave6',), map_kinds={'33': 3}, spawnfar_data=True)
        far = report['map']['33']['spawnfar']
        self.assertEqual(list(far['data']), ['arena', 'kept', 'away', 'scene-on', 'scene-off'])
        self.assertEqual(report['data_reads'][:3], [(), ('--missions', '0x2000'), ('0x2000',)])   # the keep before the long scan   # the kept resource from the catcherkeep line
        self.assertEqual(far['scene']['missions'], ['0x77000'])   # the mission whose scene the arena's Scene holds
        # Alone: no far request; the scene fact read, set and cleared; the references given back.
        self.assertEqual([a[:2] if a[0] == 'scenefact' else a[0] for a in report['far_sent']],
                         ['catcherkeep', 'catcherkept', 'puppet.ride', 'catcherkept', ('scenefact', '0x77000'), ('scenefact', '0x77000'), 'catcherkept',
                          ('scenefact', '0x77000'), 'catcherfar_drop', 'catcherkept'])
        self.assertEqual([a[2] for a in report['far_sent'] if a[0] == 'scenefact'], ['2', '1', '0'])

    def test_map_missioncheck_asks_each_replay_id_in_the_world_and_in_the_room(self):
        report = self.run_boss_scenario(mode='map', replay=True, codes=('33',), saves=('autosave6',), map_kinds={'33': 3}, missioncheck=True)
        rows = report['map']['33']['missioncheck']
        self.assertEqual(list(rows), ['world', 'world-flag1', 'room', 'room-flag1'])
        self.assertTrue(rows['world-flag1']['320'].endswith("the game's check says yes"))
        self.assertEqual(list(rows['world']), ['320', '25640'])
        self.assertTrue(rows['world']['320'].endswith("the game's check says no"))
        self.assertTrue(rows['room']['320'].endswith("the game's check says yes"))
        quiet = self.run_boss_scenario(mode='map', replay=True, codes=('33',), saves=('autosave6',), map_kinds={'33': 3})
        self.assertNotIn('missioncheck', quiet['map']['33'])

    def test_missionstart_starts_each_id_from_the_world_and_names_its_boss(self):
        report = self.run_boss_scenario(mode='map', replay=True, codes=(), saves=('autosave6',), map_kinds={'20130': 3, '25640': 2},
                                        missionstart=('20130', '25640'))
        runs = report['missionstart']
        self.assertEqual(list(runs), ['20130', '25640'])
        self.assertTrue(runs['20130']['started'] and runs['20130']['replay_began'])
        self.assertEqual(report['missionstart_bosses'], {'20130': 'titan', '25640': 'whale'})
        self.assertEqual([s for _, s in report['sends']], ['missionstart 20130', 'missionstart 25640'])   # no menu code sent
        self.assertTrue(runs['20130']['goto']['done'])   # away from the room save's facility first
        self.assertTrue(any('queue at 0/1' in l for l in runs['20130']['checks_after']['5s']))

    def test_map_arenakeep_releases_quits_reads_restores_and_drops_both_bosses(self):
        report = self.run_boss_scenario(mode='map', replay=True, codes=('33', '42'), saves=('autosave6',),
                                        map_kinds={'33': 3, '42': 2}, arenakeep=True, arena_force=True)
        for code in ('33', '42'):
            held = report['map'][code]['arenakeep']
            self.assertNotIn('error', held)
            self.assertTrue(held['release_verified'] and held['hold_ready'] and held['destination_ready'])
            self.assertEqual(held['hold_command'], 'arenakeep 1')
            self.assertEqual(held['exit_method'], 'pause-quit')
            self.assertIsNone(held['game_over'])   # boss gone: fake never produces Game Over
            self.assertNotIn('gameover_downs', held)
            self.assertEqual([r['keys'][0] for r in held['quit']['room_steps']][:8],
                             ['tap ESC', 'tap UP', 'tap ENTER', 'tap UP', 'tap UP', 'tap ENTER', 'tap LEFT', 'tap ENTER'])
            self.assertEqual(held['destination'], 'room')   # the title's latest save is the room here
            self.assertTrue(all('picture' in r and 'ui' in r for r in held['quit']['room_steps']))
            self.assertEqual(list(held['data']), ['arena', 'room', 'room_late', 'restored', 'restored_late'])
            self.assertTrue(held['snapshots']['room']['objects_same'])
            self.assertEqual(held['snapshots']['room']['body_links_loaded'], {'25077d01fc7d': False})
            self.assertEqual(held['snapshots']['restored_late']['body_links_loaded'], {'25077d01fc7d': True})
            self.assertEqual(held['soft_failed'], [])
            self.assertEqual(held['steps'][-1]['step'], 'drop')
            self.assertTrue(held['alive'])
            self.assertNotIn('spawnfar', report['map'][code])
        self.assertEqual(report['far_sent'][0:2], [('catcherkeep', '3'), ('arenakeep', '1')])
        self.assertIn(('catcherkeep', '2'), report['far_sent'])
        events = report['arena_events']
        self.assertLess(events.index(('arenakeep', '1')), events.index(('pad', 'tap ESC', 'wait 2500')))
        self.assertLess(events.index(('pad', 'tap ENTER', 'wait 4000')), events.index(('arenarestore',)))

    def test_map_arenakeep_roomexit_route_leaves_the_room_restores_fights_and_drops(self):
        report = self.run_boss_scenario(mode='map', replay=True, codes=('33', '42'), saves=('autosave6',),
                                        map_kinds={'33': 3, '42': 2}, arenakeep=True, arena_force=True, arena_route='roomexit')
        stages = ['roomexit-room-settled', 'roomexit-request', 'roomexit-world', 'roomexit-fact12-zero', 'roomexit-restore',
                  'roomexit-holds', 'roomexit-catcherfar', 'roomexit-observe', 'roomexit-end', 'drop']
        for code, T in (('33', '3'), ('42', '2')):
            held = report['map'][code]['arenakeep']
            self.assertNotIn('error', held)
            self.assertEqual((held['route'], held['destination'], held['route_ok']), ('roomexit', 'room', True))
            self.assertEqual([(r['step'], r['ok']) for r in held['route_steps']], [(s, True) for s in stages])
            self.assertEqual([r['step'] for r in held['steps']], ['hold', 'arena', 'destination', 'room'] + stages)
            self.assertEqual(held['soft_failed'], [])
            self.assertNotIn('route_failed', held); self.assertNotIn('log_tail', held)
            by = {r['step']: r for r in held['steps']}
            self.assertTrue(any(l.startswith('ROOMEXIT accepted') for l in by['roomexit-request']['lines']))
            self.assertIn('world=1', by['roomexit-world']['ui'])
            self.assertEqual(by['roomexit-holds']['body_links_loaded'], {'25077d01fc7d': True})
            self.assertTrue(by['roomexit-catcherfar']['recreated'])
            self.assertEqual(by['roomexit-catcherfar']['point'], [1185.0, 295.0, 149.0])   # 40 m east of the porter
            self.assertEqual([r['at_s'] for r in held['observe']], [4, 30, 60])
            self.assertEqual(held['findings']['boss_seen'], 3)
            self.assertEqual(list(held['data']), ['arena', 'room'])   # no restore read in the room: it is refused there
            self.assertEqual(report['roomexit_route'][code]['ok'], True)
            self.assertIs(held['bossstate']['supported'], False)   # this fake mod has no `bossstate` (the command fails): the watch as before
            sent = [e for e in report['arena_events'] if e[0] != 'pad' and e[0] != 'bossdata_read']
            start = sent.index(('catcherkeep', T))
            # catcherkept (the arena), catcherkept (the room), then the route; catcherfar without S; the drops last.
            self.assertEqual(sent[start:start + 14], [('catcherkeep', T), ('arenakeep', '1'), ('catcherkept',), ('catcherkept',), ('roomexit',),
                ('arenarestore',), ('catcherkept',), ('muleat', '1'), ('catcherfar', '1185', '295', '149', T), ('catcherat_end', '101'),
                ('catcherfar_drop', '0'), ('arenadrop',), ('catcherfar_drop', '1'), ('catcherkept',)])
        self.assertTrue(report['checks']['arenakeep_roomexit'])

    def test_map_arenakeep_roomexit_refused_ends_through_the_drops(self):
        refusal = 'ROOMEXIT refused: needs puppet_probe\n'
        report = self.run_boss_scenario(mode='map', replay=True, codes=('33',), saves=('autosave6',), map_kinds={'33': 3},
                                        arenakeep=True, arena_force=True, arena_route='roomexit', roomexit_reply=refusal, failing=('arenakeep_roomexit',))
        held = report['map']['33']['arenakeep']
        self.assertEqual((held['route_failed'], held['route_ok']), ('roomexit-request', False))
        self.assertIn(refusal.strip(), held['log_tail']); self.assertLessEqual(len(held['log_tail']), 60)
        self.assertEqual(held['roomexit'][0]['refused'], 'needs puppet_probe')
        sent = [e[0] for e in report['arena_events'] if e[0] not in ('pad', 'bossdata_read')]
        self.assertEqual(sent.count('roomexit'), 1)   # a final refusal is not asked again
        self.assertEqual(sent[sent.index('roomexit'):], ['roomexit', 'arenadrop', 'catcherfar_drop', 'catcherkept'])   # no restore, no far fight
        self.assertEqual([r['step'] for r in held['route_steps']], ['roomexit-room-settled', 'roomexit-request', 'drop'])
        self.assertTrue(held['steps'][-1]['ok'] and held['alive'])   # the drops went through, the map goes on to its ending
        self.assertIs(report['checks']['arenakeep_roomexit'], False)
        self.assertEqual(report['roomexit_route']['33']['failed'], 'roomexit-request')
        self.assertTrue(report['checks']['every_code_tried'])

    def test_map_arenakeep_roomexit_never_reached_fails_the_route(self):
        # The hold is refused (plain arenakeep on a titan): the replay is never left, and the route's require is false.
        report = self.run_boss_scenario(mode='map', replay=True, codes=('33',), saves=('autosave6',), map_kinds={'33': 3},
                                        arenakeep=True, arena_route='roomexit', failing=('arenakeep_roomexit',))
        held = report['map']['33']['arenakeep']
        self.assertEqual((held['route_failed'], held['route_ok']), ('before the room exit', False))
        self.assertTrue(held['log_tail'])
        self.assertNotIn(('roomexit',), report['arena_events'])
        self.assertIs(report['checks']['arenakeep_roomexit'], False)

    def test_map_arenakeep_missing_or_refused_receipt_never_sends_exit_or_restore(self):
        ready = 'SPAWN arenakeep ready: actor release verified where required, arena data held; replay may end\n'
        release = 'SPAWN arenakeep release verified: titan unit live 0, native ids gone, no catcher slot links; holding data only\n'
        for reply in ('', ready, release, ready + release.replace('live 0', 'live 1'),
                      ready + release.replace('titan', 'whale'), ready + release + 'SPAWN arenakeep refused: incomplete hold\n',
                      'SPAWN arenakeep: scene of territory 0x4000 vtable 0x3d161d0, references 3 -> 4\n'):
            with self.subTest(reply=reply):
                report = self.run_boss_scenario(mode='map', replay=True, codes=('33',), saves=('autosave6',), map_kinds={'33': 3},
                                                arenakeep=True, arena_force=True, arena_reply=reply)
                held = report['map']['33']['arenakeep']
                self.assertFalse(held['hold_ready'])
                self.assertIn('no replay exit sent', held['blocked'])
                self.assertNotIn('quit', held)
                self.assertNotIn('data', held)
                self.assertNotIn(('arenarestore',), report['far_sent'])
                self.assertIn(('arenadrop',), report['far_sent'])
                self.assertIn('hold.ok_ready', held['soft_failed'])

    def test_map_arenakeep_old_receipts_do_not_authorize_a_new_exit(self):
        stale = ('SPAWN arenakeep release verified: titan unit live 0, native ids gone, no catcher slot links; holding data only\n'
                 'SPAWN arenakeep ready: actor release verified where required, arena data held; replay may end\n')
        report = self.run_boss_scenario(mode='map', replay=True, codes=('33',), saves=('autosave6',), map_kinds={'33': 3},
                                        arenakeep=True, arena_force=True, arena_reply='', arena_stale_reply=stale)
        held = report['map']['33']['arenakeep']
        self.assertFalse(held['hold_ready'])
        self.assertNotIn('quit', held)
        self.assertNotIn(('arenarestore',), report['far_sent'])

    def test_map_arenakeep_plain_boss_hold_is_refused_without_leaving(self):
        report = self.run_boss_scenario(mode='map', replay=True, codes=('33',), saves=('autosave6',), map_kinds={'33': 3}, arenakeep=True)
        held = report['map']['33']['arenakeep']
        self.assertFalse(held['hold_ready'])
        self.assertNotIn('exit_method', held)
        self.assertEqual(report['far_sent'][:2], [('catcherkeep', '3'), ('arenakeep',)])

    def test_map_arenakeep_quit_failure_never_reads_the_arena_as_the_room(self):
        report = self.run_boss_scenario(mode='map', replay=True, codes=('33',), saves=('autosave6',), map_kinds={'33': 3},
                                        arenakeep=True, arena_force=True, arena_quit_ok=False, arena_quit='tap ESC;wait 900|tap Q;wait 800')
        held = report['map']['33']['arenakeep']
        self.assertFalse(held['destination_ready'])
        self.assertEqual([r['keys'][0] for r in held['quit']['room_steps']], ['tap ESC', 'tap Q'])
        self.assertEqual(list(held['data']), ['arena'])
        self.assertNotIn(('arenarestore',), report['far_sent'])
        self.assertIn('destination.ok_destination_ready', held['soft_failed'])
        self.assertEqual(held['steps'][-1]['step'], 'drop')

    def test_map_arenakeep_waits_for_room_setup_and_records_reader_failures_softly(self):
        stuck = self.run_boss_scenario(mode='map', replay=True, codes=('33',), saves=('autosave6',), map_kinds={'33': 3},
                                      arenakeep=True, arena_force=True, arena_room_stuck=True)
        held = stuck['map']['33']['arenakeep']
        self.assertFalse(held['destination_ready'])
        self.assertIn('Setup', held['room_state'])
        self.assertNotIn(('arenarestore',), stuck['far_sent'])
        failed = self.run_boss_scenario(mode='map', replay=True, codes=('33',), saves=('autosave6',), map_kinds={'33': 3},
                                       arenakeep=True, arena_force=True, arena_data_error=True)
        held = failed['map']['33']['arenakeep']
        self.assertTrue(held['destination_ready'])
        self.assertIn('arena.ok_data_read', held['soft_failed'])
        self.assertIn('room.ok_data_read', held['soft_failed'])
        self.assertIn(('arenarestore',), failed['far_sent'])
        self.assertEqual(held['steps'][-1]['step'], 'drop')

    def test_map_arenakeep_quit_recipe_stops_when_the_load_starts(self):
        report = self.run_boss_scenario(mode='map', replay=True, codes=('33',), saves=('autosave6',), map_kinds={'33': 3},
                                        arenakeep=True, arena_force=True,
                                        arena_quit='tap ESC|tap UP|tap ENTER|tap UP|tap UP|tap ENTER|tap LEFT|tap ENTER|tap F;wait 700')
        held = report['map']['33']['arenakeep']
        self.assertTrue(held['destination_ready'])
        self.assertEqual(len([r for r in held['quit']['room_steps'] if '-quit-' in r['name']]), 8)   # stops at the title
        self.assertFalse(any('tap F' in lines for _, lines in report['pads']))

    def test_map_arenakeep_released_boss_can_load_with_a_pause_recipe_override(self):
        report = self.run_boss_scenario(mode='map', replay=True, codes=('42',), saves=('autosave6',), map_kinds={'42': 2},
                                        arenakeep=True, arena_force=True, arena_route='load',
                                        arena_quit='tap ESC|tap L|tap ENTER|tap ENTER')
        held = report['map']['42']['arenakeep']
        self.assertNotIn('error', held)
        self.assertTrue(held['destination_ready'] and held['in_world'])
        self.assertIsNone(held['game_over'])
        self.assertEqual(held['exit_method'], 'pause-quit')
        self.assertIn('world', held['data'])
        self.assertIn(('arenarestore',), report['far_sent'])
        self.assertTrue(held['far_started'])
        self.assertIn(('catcherat_end', '101'), report['far_sent'])
        self.assertEqual(held['steps'][-1]['step'], 'drop')

    def test_map_arenakeep_nonrelease_gameover_routes_remain_available(self):
        for route in ('room', 'load'):
            with self.subTest(route=route):
                report = self.run_boss_scenario(mode='map', replay=True, codes=('31',), saves=('autosave6',), map_kinds={'31': 1},
                                                arenakeep=True, arena_route=route, arena_gameover=True)
                held = report['map']['31']['arenakeep']
                self.assertNotIn('error', held)
                self.assertTrue(held['hold_ready'] and held['destination_ready'] and held['game_over'])
                self.assertEqual(held['exit_method'], 'gameover')
                self.assertIn(route if route == 'room' else 'world', held['data'])
                self.assertIn(('arenarestore',), report['far_sent'])
                if route == 'load': self.assertEqual(held['gameover_downs'], 2)

    def test_map_codes_take_ranges_and_reach_45(self):
        env = dict(offline_env(), BOSSES_MAP='1', BOSSES_PROBE='1', BOSSES_MAP_CODES='36-45')
        plan = json.loads(subprocess.run([sys.executable, '-B', str(KIT / 'bosses_smoke.py'), 'example', '--dry'], env=env,
                                         capture_output=True, text=True, timeout=10, check=True).stdout)
        self.assertEqual(plan['codes'], [str(c) for c in range(36, 46)])
        self.assertEqual((plan['probe']['at_s'], plan['probe']['late_s']), ([3, 10], 30))
        self.assertIn('press RB 150', plan['probe']['pad_hit'])   # a punch and a shot attempt unless BOSSES_PROBE_HIT says otherwise
        quiet = json.loads(subprocess.run([sys.executable, '-B', str(KIT / 'bosses_smoke.py'), 'example', '--dry'],
                                          env=dict(env, BOSSES_PROBE_HIT=''), capture_output=True, text=True, timeout=10, check=True).stdout)
        self.assertEqual(quiet['probe']['pad_hit'], [])
        tree = ast.parse((KIT / 'bosses_smoke.py').read_text())
        code_list = next(n for n in tree.body if isinstance(n, ast.FunctionDef) and n.name == 'code_list')
        scope = {}; exec(compile(ast.Module([code_list], []), 'code_list', 'exec'), scope)
        self.assertEqual(scope['code_list']('33,34, 40-41,33'), ['33', '34', '40', '41'])

    def test_room_is_entered_through_the_terminal_and_discovery_pictures_only_the_first_launch(self):
        report = self.run_boss_scenario(mode='map', replay=True, codes=('31', '32'), saves=('autosave6',),
                                        map_kinds={'31': 2, '32': 3}, discover=True, cutscenes=3)
        first, second = report['map']['31'], report['map']['32']
        self.assertTrue(first['terminal_open'] and first['room_entered'] and second['room_entered'])
        # The cutscene is skipped (three clicks, a held one between), discovery stops at the F hold that opened the menu.
        self.assertEqual(len(first['skips']), 3)
        self.assertEqual([lines[0] for _, lines in report['pads'] if lines[0].startswith('point 0.855')][:3],
                         ['point 0.855 0.845 1500 LMB', 'point 0.855 0.845 3000 LMB', 'point 0.855 0.845 1500 LMB'])
        self.assertEqual(first['menu_at'], 2)
        self.assertEqual([r['name'] for r in first['room_steps']],
                         ['00-terminal', '01-last-entry', '02-entered', '03-chosen', '03b-confirm', '04-room', '05-controllable',
                          '06-look', '07-look', '08-look', '8-menu-0', '8-menu-1'])
        self.assertEqual([r['name'] for r in second['room_steps']][-2:], ['05-controllable', '06-step'])   # tap 4, no discovery
        self.assertEqual(second['room_steps'][-1]['keys'], ['tap 4', 'wait 3000'])
        plain = self.run_boss_scenario(mode='map', replay=True, codes=('31',), saves=('autosave6',), map_kinds={'31': 2}, form='plain')
        self.assertEqual(plain['map']['31']['started_with'], '31')   # the plain code is the fallback
        self.assertEqual(plain['codes'], {'31': 'whale'})
        stuck = self.run_boss_scenario(mode='map', replay=True, codes=('31',), saves=('autosave6',), map_kinds={'31': 2}, resumes=99)
        self.assertFalse(stuck['map']['31']['in_play'])   # never past the loading screen: no catchers read
        self.assertIsNone(stuck['map']['31']['kind'])
        self.assertIn('busy flags=PrivateRoom+StayPrivateRoom', first['room_state'])
        stuck = self.run_boss_scenario(mode='map', replay=True, codes=('31',), saves=('autosave6',), map_kinds={'31': 2}, cutscenes=99)
        self.assertFalse(stuck['map']['31']['room_entered'])   # a room that stays in its cutscene is not entered
        self.assertEqual(len(stuck['map']['31']['skips']), 17)
        self.assertIn('flags=PrivateRoom', first['room_state'])
        scripts = [lines for _, lines in report['pads']]
        self.assertEqual(scripts[0], ('tap C', 'wait 800', 'tap C', 'wait 800', 'key F 2000', 'waitui TerminalOperation 3500'))
        self.assertEqual(scripts[1], ('wait 2000', 'tap UP', 'wait 700'))
        self.assertEqual(scripts[2:4], [('tap ENTER', 'wait 2500'), ('tap ENTER', 'wait 3000')])
        replay = self.run_boss_scenario(mode='replay', replay=True)
        self.assertEqual(replay['replay']['room_entered'], [True, True])
        self.assertEqual(replay['replay']['in_play'], [True, True])   # Resume Game clicked on both

    def test_boss_reader_reads_the_boss_battle_bit_and_the_catcher_place(self):
        import group_features_read as reader
        m = self.catcher_memory()
        m.pointer(0x7bf6e88, 0x8000); m.pack(0x8008, '<Q', 1 << 15)
        m.pack(0x3000 + 0xc8, '<3d', 10.5, 20.5, 30.5)
        state = reader.boss(m.read, 0)
        self.assertTrue(state['boss_battle']); self.assertFalse(state['after_beat'])
        self.assertEqual(state['catchers'][0]['at'], [10.5, 20.5, 30.5])
        m.pack(0x8008, '<Q', 1 << 16)
        self.assertFalse(reader.boss(m.read, 0)['boss_battle'])
        other = dict(catchers=[dict(life=60.2, record_life=60.2)])
        self.assertAlmostEqual(reader.first_lives_equal([state, other]), 60)
        self.assertIsNone(reader.first_lives_equal([state, dict(catchers=[dict(life=59, record_life=59)])]))
        self.assertIsNone(reader.first_lives_equal([state, dict(catchers=[])]))

    def test_shared_setups_start_the_server_with_rankings_off(self):
        # a signed-in copy crashed on the empty rw.ms of a ranking records answer (ds.exe+0x34598a0).
        from group_live import server_policy
        self.assertEqual(server_policy(), ['--policy', 'friends', '--policy-set', 'rankings=off'])
        self.assertEqual(server_policy(True)[-1], 'rankings=on')
        for helper in ('group_live.py', 'group_play_smoke.py'):
            tree = ast.parse((KIT / helper).read_text())
            setup = next(n for n in ast.walk(tree) if isinstance(n, ast.FunctionDef) and n.name == 'setup')
            self.assertEqual([a.arg for a in setup.args.args][-1], 'rankings')
            self.assertEqual(ast.literal_eval(setup.args.defaults[-1]), False)
            # group_live starts its server in start_server(server_args, rankings), which setup calls (and warm.py too).
            starts = next((n for n in ast.walk(tree) if isinstance(n, ast.FunctionDef) and n.name == 'start_server'), setup)
            if starts is not setup:
                self.assertIn('self.start_server(server_args, rankings)', ast.unparse(setup), helper)
                self.assertEqual([a.arg for a in starts.args.args][-1], 'rankings')
            calls = [n for n in ast.walk(starts) if isinstance(n, ast.Call) and getattr(n.func, 'id', '') == 'server_policy']
            self.assertEqual([ast.unparse(c) for c in calls], ['server_policy(rankings)'], helper)
            self.assertNotIn("'--policy'", ast.unparse(starts), helper)   # only through server_policy
        for name in ('contracts', 'fights2', 'wasted', 'groupextras', 'deathphoto', 'spectate', 'pullfree', 'together'):
            self.assertNotIn('rankings=True', (KIT / (name + '_smoke.py')).read_text(), name)

    def test_gateway_refreshes_native_login_token_and_http_failures_raise(self):
        from group_live import Live
        from types import SimpleNamespace
        live = Live.__new__(Live)
        with tempfile.TemporaryDirectory() as folder:
            live.run = Path(folder); live.ids = ['A', 'B']
            live.http = lambda *args: args
            world = live.run / 'world.json'
            world.write_text(json.dumps({'sessions': {'first': 'A'}}))
            self.assertEqual(live.gateway(0, 'setStrand', {})[-1], 'first')
            world.write_text(json.dumps({'sessions': {'native-login': 'A'}}))
            self.assertEqual(live.gateway(0, 'getRelationships', {})[-1], 'native-login')
        del live.http
        live.port, live.key = 9999, 'test'
        with patch('group_live.subprocess.run', return_value=SimpleNamespace(returncode=1, stderr='no server')):
            with self.assertRaisesRegex(RuntimeError, 'no server'):
                live.http('GET', '/coop/board')
        live.report, live.ok = {}, True
        live.skip('carry_player', 'not down')
        self.assertTrue(live.ok)
        self.assertEqual(live.report['optional']['carry_player']['result'], 'skipped')
        live.optional('aimed_ping', False)
        self.assertFalse(live.ok)
        self.assertEqual(live.report['optional']['aimed_ping']['result'], 'failed')

class Unbound(unittest.TestCase):
    """A name a function assigns further down and reads above it ends the smoke before a game starts (jobs, bl70: a line of check() outside of it)."""
    def test_no_smoke_reads_a_local_name_before_it_exists(self):
        import ast
        wrong = []
        for path in sorted((Path(__file__).resolve().parents[1] / 'kit').glob('*.py')):
            for f in (n for n in ast.walk(ast.parse(path.read_text(encoding='utf-8'))) if isinstance(n, ast.FunctionDef)):
                stored, given = {}, {a.arg for a in (*f.args.args, *f.args.kwonlyargs, *f.args.posonlyargs)} | {a.arg for a in (f.args.vararg, f.args.kwarg) if a}
                own = [n for s in f.body for n in walk_own(s)]
                freed = {x for n in own if isinstance(n, (ast.Global, ast.Nonlocal)) for x in n.names}
                for n in own:
                    if isinstance(n, ast.Name) and isinstance(n.ctx, ast.Store): stored[n.id] = min(stored.get(n.id, n.lineno), n.lineno)
                for s in f.body:   # only what surely runs: straight in the body, no loop, no nested function
                    if isinstance(s, (ast.For, ast.While, ast.FunctionDef, ast.Try, ast.With)): continue
                    test = s.test if isinstance(s, ast.If) else s
                    for n in walk_own(test):
                        if isinstance(n, ast.Name) and isinstance(n.ctx, ast.Load) and n.id in stored and n.id not in given | freed and n.lineno < stored[n.id]: wrong.append(f'{path.name}:{n.lineno} {n.id}')
        self.assertEqual(wrong, [])


def walk_own(node):
    """The nodes of a statement without those of functions, lambdas and comprehensions in it: they have names of their own."""
    import ast
    yield node
    if isinstance(node, (ast.FunctionDef, ast.Lambda, ast.ListComp, ast.SetComp, ast.DictComp, ast.GeneratorExp, ast.ClassDef)): return
    for child in ast.iter_child_nodes(node): yield from walk_own(child)


if __name__ == '__main__': unittest.main()
