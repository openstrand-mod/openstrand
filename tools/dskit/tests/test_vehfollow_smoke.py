"""Offline coverage for the vehfollow acceptance smoke and its paired reader: the plan and switches, the VEHICLE-DRIVE
line readers, the tracking measurements, the reader's online-vehicle/GameActor decode on a fake process memory, and
registration in dskit."""
import json
import os
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import smoketestenv  # noqa: F401  (a temporary DSKIT_CONFIG, before any kit module)

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import feature_smoke  # noqa: E402
import vehfollow_smoke as smoke  # noqa: E402
import vehfollow_read as reader  # noqa: E402

SMOKE = KIT / 'vehfollow_smoke.py'
MOD_CONFIG = Path(__file__).resolve().parents[3] / 'mod' / 'config.cpp'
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
            self.assertEqual(plan['settings']['kind'], 'truck')
            self.assertTrue(plan['steps'])
            self.assertEqual(list(Path(folder).iterdir()), [])

    def test_switches(self):
        out = run('example', '--dry', VEHFOLLOW_KIND='bike', VEHFOLLOW_DRIVE_MS='5000',
                  VEHFOLLOW_AT='10,20,30', VEHFOLLOW_VISITOR_AT='11,22,33')
        self.assertEqual(out.returncode, 0, out.stderr)
        settings = json.loads(out.stdout)['settings']
        self.assertEqual((settings['kind'], settings['drive_ms'], settings['at'], settings['visitor_at']),
                         ('bike', 5000, [10.0, 20.0, 30.0], [11.0, 22.0, 33.0]))
        for bad in (dict(VEHFOLLOW_KIND='boat'), dict(VEHFOLLOW_DRIVE_MS='10'), dict(VEHFOLLOW_AT='nowhere'),
                    dict(VEHFOLLOW_MIN_M='0'), dict(VEHFOLLOW_INTERVAL='0')):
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


def world(actor_id=0x1234, flags=0x1000, live=1, follower_id='ydrive-201', count=1):
    """A fake process memory with one online truck actor and its entity."""
    m = FakeMemory()
    manager, unit, actors, actor, entity, string = 0x1000, 0x2000, 0x3000, 0x4000, 0x5000, 0x6000
    m.put_u64(BASE + reader.VEHICLE_MANAGER, manager)
    m.put_u64(manager + reader.VEHICLE_UNITS + 8 * 3, unit)
    m.put_u32(unit + reader.UNIT_ACTOR_COUNT, count)
    m.put_u64(unit + reader.UNIT_ACTORS, actors)
    m.put_u64(actors, actor)
    m.put(actor + reader.ACTOR_LIVE, bytes([live]))
    m.put_u32(actor + reader.ACTOR_FLAGS, flags)
    m.put_u64(actor + reader.ACTOR_ID, string)
    m.put_u32(string - 8, len(follower_id))
    m.put(string, follower_id.encode())
    m.put_u64(actor + reader.ACTOR_ENTITY, entity + reader.WEAK_BIAS)
    m.put_u64(entity, BASE + 0x3e26790)          # DSTruckEntity vtable (only the RVA is reported)
    m.put(entity + reader.ENTITY_POSITION, struct.pack('<3d', 10.0, 20.0, 30.0))
    m.put(entity + reader.ENTITY_ROTATION, struct.pack('<9f', *([1.0] * 9)))
    m.put_u32(entity + reader.ENTITY_ACTOR_ID, actor_id)
    return m


class Reader(unittest.TestCase):
    def test_online_vehicle_and_valid_game_actor(self):
        read = world().read
        vehicles = reader.online_vehicles(read, BASE)
        self.assertEqual(len(vehicles), 1)
        vehicle = vehicles[0]
        self.assertEqual((vehicle['id'], vehicle['kind'], vehicle['entity'], vehicle['flags']),
                         ('ydrive-201', 'truck', '0x5000', '0x1000'))
        self.assertEqual(vehicle['pos'], [10.0, 20.0, 30.0])
        self.assertEqual(vehicle['game_actor_id'], '0x1234')
        self.assertTrue(vehicle['game_actor_valid'])
        self.assertEqual(reader.follower_of(vehicles, 'ydrive-201')['id'], 'ydrive-201')

    def test_no_actor_is_the_f3_blocker_evidence(self):
        vehicle = reader.online_vehicles(world(actor_id=reader.NO_ACTOR).read, BASE)[0]
        self.assertEqual(vehicle['game_actor_id'], '0x1fffff')
        self.assertFalse(vehicle['game_actor_valid'])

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
        self.assertNotIn('errors', row)


class Registration(unittest.TestCase):
    def test_dskit_registers_it(self):
        self.assertIn('[vehfollow]="vehfollow_smoke.py 9vf"', (KIT / 'dskit').read_text())
        self.assertIn(' vehfollow ', (KIT / 'dskit').read_text())
        readme = ''.join(p.read_text() for p in [KIT.parent / 'README.md', *sorted((KIT.parent / 'docs').glob('*.md'))])
        self.assertIn('`vehfollow`', readme)
        self.assertIn('vehfollow', (KIT / 'smoke-areas.txt').read_text())


if __name__ == '__main__':
    unittest.main()
