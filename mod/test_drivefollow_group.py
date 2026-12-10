"""F1 driven remote vehicle follower (vehicle_drive_apply) in the fake world through the real server:
two copies of the real mod (fake.so) and openstrand-server in broadcast mode with notice tokens (the
same config shape as vehfollow_smoke.py).

Bob drives a truck (kind 2) and sends DRIVE frames. Ann has vehicle_drive_apply, others_vehicles,
parked_vehicles and puppet_probe on, with fakeSpawnNeedsPromote enabled so spawned online vehicle
actors initially have entity=0 (LOD 0) until promoted by vehiclebody::Probe (reproducing the f1-truck
live defect), plus a pre-existing wrong-kind ydrive-2 copy (bike) to cover kind-mismatch recovery.
Ann must:
  - hear Bob's DRIVE frames, remove the mismatched ydrive-2 bike copy, spawn a truck ydrive-2,
    queue vehiclebody::Probe and promote it to entity != 0;
  - reach would_attach >= 1, attached >= 1, velocity_sets >= 1, stage="following ...";
  - when Bob switches from truck to bike (kind 1), detach, respawn and promote a bike copy, and
    re-attach (attached >= 2).

  python3 test_drivefollow_group.py WORLD                     the test, then its mutant builds
  python3 test_drivefollow_group.py WORLD LIBRARY PROPERTY    one property against another build
"""
import ctypes as c
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
from fakeworld import free_port, Game, KEY, oracle_for, PREFIX, run, Server

ROOT = Path(__file__).resolve().parent
oracle = oracle_for('drivefollow-group')


def drive(g):
    return g.status()['vehicle_drive']


def drivefollow(library, world):
    with tempfile.TemporaryDirectory() as folder:
        root = Path(folder)
        port, relay = free_port(), free_port(socket.SOCK_DGRAM)
        server = Server(world, folder, port, '--relay-port', str(relay), '--relay-key', KEY)
        games = []
        before = os.environ.get('XDG_STATE_HOME')
        try:
            for name, at, player, extra in [
                ('Ann', (16, 20, 30), 1, {
                    'others_vehicles': True,
                    'parked_vehicles': True,
                    'vehicle_drive': True,
                    'vehicle_drive_apply': True,
                    'puppet_probe': True,
                    'strand_notices': True,
                }),
                ('Bob', (10, 20, 30), 2, {
                    'others_vehicles': True,
                    'parked_vehicles': True,
                    'vehicle_drive': True,
                    'vehicle_drive_apply': True,
                    'puppet_probe': True,
                    'strand_notices': True,
                }),
            ]:
                server.sign_in(name)
                token = server.notice_token(name)
                extra['strand_token'] = token
                extra['online_server'] = 'http://127.0.0.1:%d/%s/auth/ds' % (port, PREFIX)
                os.environ['XDG_STATE_HOME'] = str(root / ('state-' + name))
                g = Game(folder, library, name, at, player, 0, relay, extra)
                g.lib.mod_test_set_ride_kind.argtypes = [c.c_int]
                g.lib.mod_test_set_spawn_needs_promote.argtypes = [c.c_int]
                g.lib.mod_test_seed_fake_copy.argtypes = [c.c_char_p, c.c_int, c.c_int]
                games.append(g)
            a, b = games
            # Reproduce f1-truck: spawned online vehicle actor starts with entity=0 (LOD 0) until promoted.
            a.lib.mod_test_set_spawn_needs_promote(1)
            # Also seed a pre-existing wrong-kind copy (bike) for player 2 before Bob drives a truck:
            # Ann must remove the mismatched copy, spawn a truck copy, promote its body, and attach.
            a.lib.mod_test_seed_fake_copy(b'ydrive-2', 1, 1)

            # Bob drives a truck: Ann hears DRIVE frames, removes the mismatched bike copy, spawns ydrive-2,
            # promotes its body, attaches and sets velocities.
            b.lib.mod_test_set_ride_kind(2)
            oracle(
                run(games, 15, lambda: (
                    drive(b)['said'] >= 1
                    and drive(a)['heard'] >= 1
                    and drive(a)['parked_ready']
                    and drive(a)['drive_ready']
                    and drive(a)['followers'] == 1
                    and drive(a)['spawns'] >= 1
                    and drive(a)['would_attach'] >= 1
                    and drive(a)['attached'] >= 1
                    and drive(a)['velocity_sets'] >= 1
                    and 'kind=2 ' in drive(a)['stage']
                    and drive(a)['stage'].startswith('following ')
                )),
                ('Ann never attached to Bob\'s truck follower', drive(a), drive(b), a.log()[-2000:]),
            )
            log_a = a.log()
            oracle('VEHICLE-DRIVE attached a follower to ydrive-2' in log_a, ('missing attach log', log_a[-1500:]))
            oracle('VEHICLE-DRIVE stage ydrive-2:' in log_a, ('missing stage log', log_a[-1500:]))
            oracle('VEHICLE-DRIVE removed mismatched follower copy ydrive-2' in log_a, ('missing mismatch removal log', log_a[-1500:]))

            # Bob switches from truck to bike: Ann detaches, respawns bike ydrive-2, promotes its body, and re-attaches.
            attaches_before = drive(a)['attached']
            b.lib.mod_test_set_ride_kind(1)
            oracle(
                run(games, 15, lambda: (
                    drive(a)['attached'] > attaches_before
                    and 'kind=1 ' in drive(a)['stage']
                    and drive(a)['stage'].startswith('following ')
                )),
                ('Ann did not recover after Bob switched truck->bike', drive(a), drive(b), a.log()[-2000:]),
            )
        finally:
            for g in games:
                g.close()
            server.stop()
            if before is None:
                os.environ.pop('XDG_STATE_HOME', None)
            else:
                os.environ['XDG_STATE_HOME'] = before


PROPERTIES = dict(drivefollow=drivefollow)
if __name__ == '__main__':
    world = str(Path(sys.argv[1]).resolve())
    if len(sys.argv) == 4:
        PROPERTIES[sys.argv[3]](Path(sys.argv[2]).resolve(), world)
    else:
        for name, check in PROPERTIES.items():
            check(ROOT / 'build/fake.so', world)
        for mutant in (
            'fake-drive-no-body-probe.so',
            'fake-drive-drop-inputs.so',
            'fake-drive-keep-mismatch.so',
            'fake-drive-vitals-debug-only.so',
        ):
            r = subprocess.run(
                [sys.executable, '-B', __file__, world, str(ROOT / 'build' / mutant), 'drivefollow'],
                capture_output=True, text=True, timeout=300,
            )
            assert r.returncode == 1 and 'oracle' in r.stderr, ('SURVIVED ' + mutant, r.returncode, r.stderr[-800:])
            print('KILLED ' + mutant)
        print('Driven remote vehicle follower (fake world): body probe promotion, valid inputs, attach, velocity sets, kind-mismatch recovery')
