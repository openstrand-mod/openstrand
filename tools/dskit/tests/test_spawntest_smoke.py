"""Offline coverage for the spawntest smoke (the mod's open-world spawner commands, live): its plan and switches, the
helpers that pick its points and read the mod's SPAWN lines, actors.py and voidout rows, its registration."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import atexit as _atexit, json as _json, shutil as _shutil, tempfile as _tf  # noqa: E402
_HOME = _tf.mkdtemp(prefix='dskit-test-'); _atexit.register(_shutil.rmtree, _HOME, True)   # settings of the tests: state in a temp folder
CFG = os.path.join(_HOME, 'dskit.json'); open(CFG, 'w').write(_json.dumps(dict(state=os.path.join(_HOME, 'state'))))
os.environ['DSKIT_CONFIG'] = CFG
import spawntest_smoke as smoke  # noqa: E402

SMOKE = KIT / 'spawntest_smoke.py'


def run(*args, cwd=None, **extra):
    env = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_', 'SPAWNTEST_')) and k not in ('W', 'T', 'EV')}
    env.update(extra)
    return subprocess.run([sys.executable, '-B', str(SMOKE), *args], env=env, cwd=cwd, capture_output=True, text=True, timeout=10)


class Plan(unittest.TestCase):
    def test_plan_needs_no_session_and_writes_nothing(self):
        with tempfile.TemporaryDirectory() as folder:
            for args in (['--help'], ['example', '--dry'], ['--plan']):
                with self.subTest(args=args):
                    r = run(*args, cwd=folder)
                    self.assertEqual(r.returncode, 0, r.stderr)
                    if args != ['--help']:
                        plan = json.loads(r.stdout)
                        self.assertEqual((plan['feature'], plan['copies'], plan['baseline']), ('spawntest', 1, 'ep3-28h'))
                        self.assertEqual(plan['config'], dict(game_thread=True, puppet_probe=True, debug_menu=True))
                        self.assertTrue(plan['writes_game'] and plan['soft_steps'])
            self.assertEqual(list(Path(folder).iterdir()), [])

    def test_every_part_in_order_and_switches(self):
        steps = '\n'.join(json.loads(run('x', '--dry').stdout)['steps'])
        order = [steps.index(w) for w in ('catcherat ', 'catcherat_end 101', 'catcherat_move', 'catcherat_end 1;', 'catcherat_end 104', 'mulereinforce 2',
                                          'mulerelease 0', 'mulerelease 1')]
        self.assertEqual(order, sorted(order))
        only = json.loads(run('x', '--dry', SPAWNTEST_PARTS='mules', SPAWNTEST_CAMP='1,2,3').stdout)
        self.assertEqual(only['settings']['parts'], ['mules'])
        self.assertNotIn('catcherat', '\n'.join(only['steps']))
        self.assertIn('goto [1.0, 2.0, 3.0]', only['steps'][0])
        self.assertEqual(json.loads(run('x', '--dry', SPAWNTEST_OUTSIDE_M='30,90').stdout)['settings']['outside_m'], [30.0, 90.0])
        source = SMOKE.read_text()   # st2: placed is the mod's own read right after the teleport, not actors.py 3 s later
        self.assertIn("math.dist(v['now'][:2], v['to'][:2]) < 2", source)
        for bad in (dict(SPAWNTEST_PARTS='bt,nope'), dict(SPAWNTEST_BT='1,2')):
            r = run('x', '--dry', **bad)
            self.assertNotEqual(r.returncode, 0, bad)


class Helpers(unittest.TestCase):
    def test_catcher_point_goes_toward_the_holding_loaded_territory(self):
        read = dict(catchers=dict(territories=[
            dict(centre=[700., 252., 170.], encounter_radius=250., unit_loaded=True),
            dict(centre=[668., 252., 170.], encounter_radius=250., unit_loaded=False)]))
        self.assertEqual(smoke.catcher_point(read, [600., 252., 175.]), [660.0, 252.0, 175.0])
        self.assertEqual(smoke.catcher_point(read, [700., 252., 175.]), [760.0, 252.0, 175.0])   # at the centre: east
        self.assertIsNone(smoke.catcher_point(read, [2000., 0., 0.]))   # in no loaded territory

    def test_points_outside_the_bt_area_and_the_cleared_spheres(self):
        read = dict(catchers=dict(territories=[dict(centre=[717.3, 252.4, 155.7], encounter_radius=230., unit_loaded=True),
                                                dict(centre=[5000., 0., 0.], encounter_radius=300., unit_loaded=False)]))
        t = smoke.territory_of(read, [668., 252., 160.])
        self.assertEqual(t['centre'][0], 717.3)
        self.assertEqual(smoke.outside_point(t, True, 120, 160.), [1067.3, 252.4, 160.0])
        self.assertEqual(smoke.outside_point(t, False, 120), [367.3, 252.4, 155.7])
        self.assertIsNone(smoke.territory_of(dict(catchers=dict(territories=[])), [0, 0, 0]))
        sphere = [717.3, 252.4, 230.0, 286.0]   # x, y, radius, seconds left (st1)
        self.assertTrue(smoke.in_sphere([800., 300., 0.], [sphere]))
        self.assertFalse(smoke.in_sphere(smoke.outside_point(t, True), [sphere]))

    def test_the_mods_spawn_lines(self):
        # As mod/spawners.cpp writes them.
        text = ('SPAWN mulereinforce made 2 MULE(s): 0x2a00a 0x2a00b; reinforcement list 1 -> 3\n'
                'SPAWN MULE 0x2a00a from 1370.0,216.0,150.0 to 1402.5,216.0,151.2 moved, now 1402.4,216.1,151.0\n'
                'SPAWN MULE 0x2a00b from 1.0,-2.0,3.0 to 1397.5,216.0,151.2 NOT moved, at 1.0,-2.0,3.0\n'
                'other\nSPAWN catcher fight started: actor id 0x4001\n')
        self.assertEqual(smoke.made(text), ([0x2a00a, 0x2a00b], 1, 3))
        m = smoke.moved(text)
        self.assertEqual(m[0x2a00a], dict(to=[1402.5, 216.0, 151.2], now=[1402.4, 216.1, 151.0], moved=True))
        self.assertFalse(m[0x2a00b]['moved'])
        self.assertEqual(len(smoke.spawn_lines(text)), 4)
        self.assertIsNone(smoke.made('SPAWN mulereinforce refused: no default MULE unit loaded\n'))

    def test_actor_and_voidout_rows(self):
        actors = ('manager 1 units 2\nMule id 2a00a lod 2 at 1402.4,216.1,151.0 entity yes uuid no-locator state 1 flags 50 (copy 1 40)\n'
                  'Mule id 2a001 lod 0 at 1437.0,-216.0,150.0 entity no uuid 0011 state 1 flags 0 (copy 1 0)\nunit 5 Mule: 2 live of 40 (first 0)\n')
        rows = smoke.mule_actors(actors)
        self.assertEqual(rows[0x2a00a], dict(at=[1402.4, 216.1, 151.0], locator=False, lod=2, state=1, flags='50', a11c=1, a120='40',
                                             expiry_counts=False))   # bit 6 of +0x120 set, +0x11c not 3..5: held
        self.assertTrue(rows[0x2a001]['expiry_counts'])
        self.assertTrue(rows[0x2a001]['locator'])
        voids = 'VOIDOUT test: 2 craters, counter 5\nVOIDOUT crater 3 at 1,2,3 r 60 area 0 active\nVOIDOUT crater 4 at 4,5,6 r 60 area 0\n'
        self.assertEqual((smoke.craters(voids), len(smoke.crater_rows(voids))), (2, 2))
        self.assertEqual(smoke.craters('VOIDOUT test: (unreadable) 0 craters, counter 0\n'), 0)
        self.assertIsNone(smoke.craters('nothing'))


class Registration(unittest.TestCase):
    def test_registered(self):
        self.assertIn('[spawntest]="spawntest_smoke.py 9ot"', (KIT / 'dskit').read_text())
        source = SMOKE.read_text()
        self.assertNotIn("'1', tag", source)   # s0 only
        self.assertIn("ds('shot', f'{count[0]:02d}-{name}')", source)   # pictures carry the run tag


if __name__ == '__main__':
    unittest.main()
