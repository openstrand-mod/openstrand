"""Offline coverage for the vehdrive smoke (a debug-menu truck and bike got into, driven and got out of): its plan and
switches, the readers of the mod's DEBUGMENU, DEBUGACTION and RIDE lines, finding the spawned vehicle in an actor read,
the door spots, the summary, its registration."""
import json
import math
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
import vehdrive_smoke as smoke  # noqa: E402

SMOKE = KIT / 'vehdrive_smoke.py'


def run(*args, cwd=None, **extra):
    env = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_', 'VEHDRIVE_')) and k not in ('W', 'T', 'EV')}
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
                        self.assertEqual((plan['feature'], plan['copies'], plan['baseline']), ('vehdrive', 1, 'ep3-28h'))
                        self.assertTrue(plan['config']['debug_menu'] and plan['config']['virtual_pad'] and plan['config']['puppet_probe'])
                        self.assertTrue(plan['writes_game'] and plan['soft_steps'] and not plan['live_verified'])
                        self.assertIn('mod_has_debug_menu', plan['pass_requires'])
            self.assertEqual(list(Path(folder).iterdir()), [])

    def test_steps_in_order_for_each_kind(self):
        plan = json.loads(run('--dry').stdout)
        self.assertEqual(plan['settings']['open_at'], [1145.0, 295.0, 165.0])
        for kind, code in (('truck', 2), ('bike', 1)):
            mine = [s for s in plan['steps'] if s.startswith(kind + ':')]
            order = ['goto [1145.0, 295.0, 165.0]', f'puppet.menu run vehicles.{kind} 8 0 1', 'pad F', 'pad W 10000', 'RIDE local kind=0']
            at = [next(i for i, s in enumerate(mine) if o in s) for o in order]
            self.assertEqual(at, sorted(at), kind)
            self.assertTrue(any(f'RIDE local kind={code}' in s for s in mine))
        self.assertTrue(plan['steps'].index(next(s for s in plan['steps'] if s.startswith('truck:')))
                        < plan['steps'].index(next(s for s in plan['steps'] if s.startswith('bike:'))))

    def test_switches(self):
        plan = json.loads(run('--dry', VEHDRIVE_KINDS='bike', VEHDRIVE_MOVE='place', VEHDRIVE_HEADING='90', VEHDRIVE_OPEN_AT='10,20,30').stdout)
        self.assertEqual(plan['settings']['kinds'], ['bike'])
        self.assertFalse(any(s.startswith('truck:') for s in plan['steps']))
        self.assertFalse(any('pad W 700' in s for s in plan['steps']))
        self.assertEqual((plan['settings']['heading'], plan['settings']['open_at']), (90.0, [10.0, 20.0, 30.0]))
        self.assertEqual(json.loads(run('--dry', VEHDRIVE_REACH_M='5').stdout)['settings']['reach'], dict(truck=5.0, bike=5.0))
        for bad in (dict(VEHDRIVE_KINDS='boat'), dict(VEHDRIVE_KINDS='truck,truck'), dict(VEHDRIVE_MOVE='fly'),
                    dict(VEHDRIVE_OPEN_AT='nowhere'), dict(VEHDRIVE_AHEAD='2'), dict(VEHDRIVE_DRIVE_MS='10')):
            with self.subTest(bad=bad):
                self.assertNotEqual(run('--dry', **bad).returncode, 0)

    def test_a_live_run_needs_a_tag(self):
        self.assertNotEqual(run().returncode, 0)
        self.assertNotEqual(run('bad tag!').returncode, 0)


class Readers(unittest.TestCase):
    LOG = '\n'.join([
        'DEBUGMENU panel on: F7 (pad: both sticks)',
        'DEBUGMENU -> puppet.debug vehicles.truck 1153.2 301.5 166.1',
        'DEBUGACTION queued: UNVERIFIED actor-backed vehicle ydebug-123-1; may be saved; prompt/driving not established',
        'VEHICLEBODY made',
        'DEBUGACTION observed: actor and entity for ydebug-123-1 0.42 m from the asked spot (actor 0x1a2b3c40, source bits 0x3, id \'x\', not named by id); check Use Vehicle and driving live',
        'RIDE local kind=0 vehicle=0x0',
        'RIDE local kind=2 vehicle=0x5e6f7000',
    ])

    def test_spawn_lines(self):
        self.assertEqual(smoke.asked_spot(self.LOG, 'truck'), [1153.2, 301.5, 166.1])
        self.assertIsNone(smoke.asked_spot(self.LOG, 'bike'))
        self.assertEqual(smoke.queued(self.LOG), 'ydebug-123-1')
        self.assertEqual(smoke.observed(self.LOG), dict(id='ydebug-123-1', metres=0.42, actor='0x1a2b3c40'))
        self.assertEqual(smoke.observed('DEBUGACTION observed: actor and entity for ydebug-9-2 (by id only; not found new at the asked spot)'),
                         dict(id='ydebug-9-2', metres=None, actor=None))
        self.assertIn('refused', smoke.observed('DEBUGACTION refused: vehicle request timed out without actor and entity: ydebug-9-2'))
        self.assertIsNone(smoke.observed('DEBUGACTION queued: UNVERIFIED actor-backed vehicle ydebug-9-2; may be saved'))

    def test_ride_lines(self):
        self.assertEqual(smoke.rides(self.LOG), [(0, '0x0'), (2, '0x5e6f7000')])
        self.assertEqual(smoke.riding(self.LOG, 2), '0x5e6f7000')
        self.assertIsNone(smoke.riding(self.LOG, 1))   # a truck is not the bike
        self.assertFalse(smoke.on_foot(self.LOG))
        self.assertTrue(smoke.on_foot(self.LOG + '\nRIDE local kind=0 vehicle=0x0'))
        self.assertFalse(smoke.on_foot(''))            # no line: unknown, not on foot
        self.assertTrue(smoke.same_entity('0x5E6F7000', '0x5e6f7000'))
        self.assertFalse(smoke.same_entity(None, '0x1'))


def probe(*rows):
    units = [dict(index=0, cls='DSVehicleTruckUnit', live=1), dict(index=1, cls='DSVehicleMotorbikeUnit', live=1), dict(index=2, cls='DSMuleUnit', live=1)]
    return dict(units=units, actors=list(rows))


class Finding(unittest.TestCase):
    TRUCK = dict(unit=0, actor='0x1a2b3c40', lod=2, actor_cls='T', actor_at=[10, 0, 0], body=dict(entity='0x5e6f7000', at=[10, 0, 0.5]))
    OLD = dict(unit=0, actor='0x99', lod=2, actor_at=[50, 0, 0], body=dict(entity='0x77', at=[50, 0, 0]))
    BIKE = dict(unit=1, actor='0x55', lod=2, actor_at=[11, 0, 0], body=dict(entity='0x66', at=[11, 0, 0]))
    MULE = dict(unit=2, actor='0x44', lod=2, actor_at=[10, 0, 0])

    def test_the_named_actor_then_the_nearest_of_its_kind(self):
        read = probe(self.OLD, self.TRUCK, self.BIKE, self.MULE)
        found = smoke.find_vehicle(read, 'truck', '0x1A2B3C40', None)
        self.assertEqual((found['entity'], found['at'], found['how']), ('0x5e6f7000', [10, 0, 0.5], 'named'))
        found = smoke.find_vehicle(read, 'truck', None, [10.5, 0, 0])
        self.assertEqual((found['actor'], found['how']), ('0x1a2b3c40', 'nearest'))
        self.assertEqual(smoke.find_vehicle(read, 'bike', None, [10.5, 0, 0])['actor'], '0x55')   # the truck is nearer: not a bike
        self.assertIsNone(smoke.find_vehicle(read, 'truck', None, [30, 0, 0]))                    # nothing within 4 m
        self.assertIsNone(smoke.find_vehicle(probe(self.MULE), 'truck', None, [10, 0, 0]))
        self.assertEqual(smoke.vehicle_units(read)[0], {'DSVehicleTruckUnit': 1, 'DSVehicleMotorbikeUnit': 1})


class Geometry(unittest.TestCase):
    NORTH = dict(pos=[100.0, 200.0, 50.0], rot=[1, 0, 0, 0, 1, 0, 0, 0, 1])   # facing +y: right is +x

    def test_headings(self):
        self.assertEqual(smoke.heading_to([0, 0], [1, 0]), 0)
        self.assertEqual(smoke.heading_to([0, 0], [0, 1]), 90)
        self.assertEqual(smoke.facing(self.NORTH['rot']), 90)
        self.assertIsNone(smoke.facing(None))

    def test_doors_beside_the_seat_facing_it(self):
        spots = smoke.door_spots(self.NORTH, 'truck')
        self.assertEqual([s[0] for s in spots], ['left', 'right'])
        (_, left, lh), (_, right, rh) = spots
        self.assertEqual(left, [97.6, 200.8, 50.5]); self.assertEqual(lh, 0)        # left of the cab, facing +x
        self.assertEqual(right, [102.4, 200.8, 50.5]); self.assertEqual(abs(rh), 180)
        for _, at, _ in spots:   # outside the truck's box (1.5 m half width), within reach of the door
            self.assertGreater(abs(at[0] - 100), 1.5 + 0.5); self.assertLess(math.dist(at[:2], [100, 200.8]), 3)
        bike = smoke.door_spots(self.NORTH, 'bike')
        self.assertEqual([s[1][:2] for s in bike], [[98.9, 200.0], [101.1, 200.0]])

    def test_the_second_vehicle_faces_away_from_the_first(self):
        self.assertEqual(smoke.away_heading([0, 0, 0], [[10, 0, 0]]), 180)
        self.assertEqual(smoke.away_heading([0, 0, 0], [[0, -5, 0], [40, 0, 0]]), 90)
        self.assertIsNone(smoke.away_heading([0, 0, 0], [[40, 0, 0], None]))


class Summary(unittest.TestCase):
    def steps(self, moved, got_out=True, kind='truck'):
        return [dict(step=f'{kind}-spawn', ok_has_body=True), dict(step=f'{kind}-mount', ok_riding=True),
                dict(step=f'{kind}-drive', moved_m=moved), dict(step=f'{kind}-dismount', ok_on_foot=got_out)]

    def test_drove_needs_all_four(self):
        out, drove = smoke.summary(self.steps(25.0) + self.steps(4.0, kind='bike'), ['truck', 'bike'], 10)
        self.assertEqual(drove, ['truck'])
        self.assertEqual(out['bike'], dict(spawned=True, mounted=True, driven_m=4.0, got_out=True))
        self.assertEqual(smoke.summary(self.steps(25.0, got_out=False), ['truck'], 10)[1], [])
        self.assertEqual(smoke.summary([], ['truck'], 10)[0]['truck'], dict(spawned=False, mounted=False, driven_m=None, got_out=False))


class Registration(unittest.TestCase):
    def test_dskit_registers_it(self):
        self.assertIn('[vehdrive]="vehdrive_smoke.py 9vd"', (KIT / 'dskit').read_text())
        readme = ''.join(p.read_text() for p in [KIT.parent / 'README.md', *sorted((KIT.parent / 'docs').glob('*.md'))])
        self.assertIn('`vehdrive`', readme)


if __name__ == '__main__':
    unittest.main()
