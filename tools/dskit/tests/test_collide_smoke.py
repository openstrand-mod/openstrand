"""Offline coverage for the E2 collision smoke: the plan, the opt-in vehicle-entry switch, its debug-menu truck recipe
and the exact ladder blocker (no game)."""
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import smoketestenv  # noqa: F401  (temporary DSKIT_CONFIG, before any kit import)

KIT = Path(__file__).resolve().parents[1] / 'kit'
SMOKE = KIT / 'collide_smoke.py'


def run(*args, **extra):
    env = {k: v for k, v in os.environ.items()
           if not k.startswith(('COOP_', 'DS_', 'COLLIDE_')) and k not in ('W', 'T', 'EV')}
    env.update(extra)
    return subprocess.run([sys.executable, '-B', str(SMOKE), *args], env=env, capture_output=True, text=True, timeout=20)


class Plan(unittest.TestCase):
    def test_plan_is_the_proven_collision_and_the_opt_in_vehicle_recipe(self):
        with tempfile.TemporaryDirectory() as folder:
            out = run('example', '--dry')
            self.assertEqual(out.returncode, 0, out.stderr)
            plan = json.loads(out.stdout)
            self.assertEqual(plan['feature'], 'collide')
            self.assertEqual(plan['baseline'], 'ep3-28h')
            self.assertIn('others_collision', plan['config_keys'])
            self.assertIn('debug_menu', plan['config_keys'])
            commands = ' '.join(plan['commands'])
            self.assertIn("'puppet.menu', 'run', 'vehicles.truck'", commands)
            self.assertIn("'key F 300'", commands)
            # The proven checks are still in the plan.
            for name in ('not_climbed', 'settled_back_down', 'body_still_blocks',
                         'capsule_gone_when_body_out_of_range', 'crossed_old_place'):
                self.assertIn(repr(name), plan['assertions'])
            self.assertEqual(list(Path(folder).iterdir()), [])

    def test_vehicle_switch_off_values_are_accepted(self):
        for value in ('0', 'off', 'false', 'no', ''):
            with self.subTest(value=value):
                self.assertEqual(run('example', '--dry', COLLIDE_VEHICLE=value).returncode, 0)

    def test_vehicle_stage_is_guarded_and_its_checks_named(self):
        source = SMOKE.read_text()
        self.assertRegex(source, r"VEHICLE = os\.environ\.get\('COLLIDE_VEHICLE'")
        self.assertIn('if VEHICLE:', source)
        for name in ('vehicle_observed', 'vehicle_body_spawned', 'vehicle_pose_read',
                     'partner_capsule_beside_vehicle', 'vehicle_entry_next_to_body'):
            self.assertIn(name, source)
        # A spawned-truck mismatch is caught, never aborting the proven collision checks.
        self.assertIn('except Exception as exc:', source)

    def test_ladder_blocker_is_stated(self):
        source = SMOKE.read_text()
        self.assertIn('Ladder use is not covered', source)
        self.assertIn('story-09b', source)
        self.assertIn('same-region checkpoint', source)


if __name__ == '__main__':
    unittest.main()
