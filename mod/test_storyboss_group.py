"""Story bosses fought together (config `group_bosses`, storyboss.h) in the fake world through the real openstrand-server:
copies of the real mod (fake.so: fake game memory, fake story boss sandbox, mod_test_boss_*) in broadcast group play
over real UDP loopback sockets to the real openstrand-server binary.

Asserts:
- Ann, Bob and Cy enter the same BT Whale story boss (kind 111), see each other's bodies, and elect the nearest player
  (Ann, 5 m from boss) as authoritative owner while Bob (20 m) and Cy (40 m) join as participants.
- Damage dealt by any player (visitor Bob, owner Ann, visitor Cy) counts against one health bar and mirrors to all
  three without healing, without echo runaway, and never writing 0 (unkillable == 0).
- Dan in a DIFFERENT story boss (Titan, kind 112) never mixes with Whale (writes == 0).
- Eve in an UNKNOWN story boss refuses safely, logs the refusal, shows a notice, and writes 0.
- Fay (bystander, not in a boss fight) never joins and writes 0.
- Gus (group_bosses off) never joins or hosts and writes 0.
- When Ann leaves (close), the nearer surviving player (Bob) takes over at the synced health, Cy joins Bob, and
  subsequent hits continue to sync cleanly.
- Every game log passes chain verification.
- Mutant builds (`fake-storyboss-settings.so`, `fake-storyboss-unknown.so`, `fake-storyboss-echo.so`) fail the oracle.

  python3 test_storyboss_group.py WORLD                     the test, then its mutant builds
  python3 test_storyboss_group.py WORLD LIBRARY PROPERTY    one property (shared) against another build
"""
import ctypes as c
import json
import os
from pathlib import Path
import shutil
import socket
import subprocess
import sys
import tempfile
import time

from test_bugmark_group import logs, verify_chain

ROOT = Path(__file__).resolve().parent
PIN = '9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b'
KEY = 'test'
WHALE = 111
TITAN = 112


class Context(c.Structure):
    _fields_ = [('size', c.c_uint32), ('version', c.c_uint32), ('thread_id', c.c_uint32), ('depth', c.c_uint32),
                ('caller_rva', c.c_uint64), ('network_enforced', c.c_uint32), ('reserved', c.c_uint32)]


def oracle(ok, what):
    if not ok:
        raise AssertionError('storyboss-group oracle: ' + str(what))


import os as _os,sys as _sys;_sys.path.insert(0,_os.path.join(_os.path.dirname(_os.path.abspath(__file__)),'..','tools'));import testports as _testports  # race-free ports (tools/testports.py)
def free_port(kind=socket.SOCK_STREAM): return _testports.free_port(kind)


class Game:
    def __init__(self, folder, library, name, position, player, slot, relay, extra=None):
        self.name, self.player, self.root, self.closed = name, player, Path(folder) / name, False
        self.root.mkdir()
        shutil.copyfile(library, self.root / 'mod.so')
        lib = self.lib = c.CDLL(str(self.root / 'mod.so'))
        lib.mod_init.argtypes = [c.c_char_p]
        lib.mod_game_thread_tick.argtypes = [c.POINTER(Context)]
        lib.mod_status.argtypes = [c.c_void_p, c.c_uint]
        lib.mod_last_error.restype = c.c_char_p
        lib.mod_test_thread_id.restype = c.c_uint32
        lib.mod_test_frame_caller.restype = c.c_uint64
        lib.mod_test_set_pose.argtypes = [c.POINTER(c.c_double), c.POINTER(c.c_float), c.c_int]
        lib.mod_test_relay_deliver.argtypes = [c.c_char_p, c.c_uint]
        lib.mod_test_relay_drain.argtypes = [c.c_void_p, c.c_uint]
        lib.mod_test_relay_drain.restype = c.c_uint
        lib.mod_test_boss_start.argtypes = [c.c_uint, c.c_uint, c.c_int]
        lib.mod_test_boss_start_unknown.argtypes = [c.c_char_p]
        lib.mod_test_boss_hit.argtypes = [c.c_uint, c.c_float]
        lib.mod_test_boss_stagger.argtypes = [c.c_uint, c.c_float]
        lib.mod_test_boss_end.argtypes = [c.c_int]
        lib.mod_test_boss_pos.argtypes = [c.c_double, c.c_double, c.c_double]
        lib.mod_test_boss_dead.argtypes = [c.c_int]
        lib.mod_test_boss_replay.argtypes = [c.c_int]
        config = dict(slot=slot, server='127.0.0.1', nickname=name, provider='game', session=77, required=True,
                      game_thread=True, puppet_probe=True, discovery_sha256=PIN, others=8,
                      relay='127.0.0.1:%d' % relay, relay_key=KEY, player_id=player, relay_mode='broadcast')
        config.update(extra or {})
        (self.root / 'mod.json').write_text(json.dumps(config))
        oracle(lib.mod_init(str(self.root / 'mod.json').encode()) == 1, lib.mod_last_error())
        self.ctx = Context(c.sizeof(Context), 1, lib.mod_test_thread_id(), 1, lib.mod_test_frame_caller(), 1, 0)
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.connect(('127.0.0.1', relay))
        self.sock.setblocking(False)
        self.set_pose(position)

    def set_pose(self, position):
        # pose in game axes (x, y, z-up); core axes are (x, z-up, y).
        self.lib.mod_test_set_pose((c.c_double * 3)(position[0], position[2], position[1]),
                                   (c.c_float * 9)(1, 0, 0, 0, 1, 0, 0, 0, 1), 0)

    def pump(self):
        if self.closed:
            return
        oracle(self.lib.mod_game_thread_tick(c.byref(self.ctx)) == 1, self.lib.mod_last_error())
        raw = c.create_string_buffer(2048)
        while True:
            n = self.lib.mod_test_relay_drain(raw, 2048)
            if not n:
                break
            self.sock.send(raw.raw[:n])
        while True:
            try:
                d = self.sock.recv(2048)
            except BlockingIOError:
                break
            self.lib.mod_test_relay_deliver(d, len(d))

    def status(self):
        cap = self.lib.mod_status(None, 0)
        for _ in range(8):
            out = c.create_string_buffer(cap)
            required = self.lib.mod_status(out, cap)
            if required <= cap:
                return json.loads(out.value)
            cap = required * 2
        raise AssertionError('status kept growing')

    def boss(self):
        return self.status()['group_bosses']

    def fake(self):
        return self.status()['fake_boss']

    def life(self):
        l = self.fake()['lives']
        return l[0] if l else None

    def close(self):
        if not self.closed:
            self.closed = True
            self.lib.mod_shutdown()
            self.sock.close()


def run(games, seconds, until=None):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        for g in games:
            g.pump()
        if until and until():
            return True
        time.sleep(.01)
    return until is None


def near(a, b, tol=.35):
    return a is not None and abs(a - b) <= tol


def shared(library, world):
    with tempfile.TemporaryDirectory() as folder:
        root = Path(folder)
        port, relay = free_port(), free_port(socket.SOCK_DGRAM)
        env = dict(os.environ, XDG_STATE_HOME=str(root / 'state-world'))
        server = subprocess.Popen([world, '--port', str(port), '--relay-port', str(relay), '--relay-key', KEY],
                                  stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, env=env)
        games = []
        before = os.environ.get('XDG_STATE_HOME')
        states = {}
        try:
            oracle('listening' in server.stdout.readline(), 'openstrand-server did not start')
            on = dict(group_bosses=True)
            specs = [
                ('Ann', (5, 0, 0), 1, 0, on),     # 5 m from boss -> nearest!
                ('Bob', (20, 0, 0), 2, 1, on),    # 20 m from boss
                ('Cy', (40, 0, 0), 3, 2, on),     # 40 m from boss
                ('Dan', (8, 0, 0), 4, 3, on),     # different boss (Titan)
                ('Eve', (9, 0, 0), 5, 4, on),     # unknown boss type
                ('Fay', (6, 0, 0), 6, 5, on),     # bystander (no boss)
                ('Gus', (7, 0, 0), 7, 6, {}),     # group_bosses off!
            ]
            for name, pos, pid, slot, extra in specs:
                states[name] = root / ('state-' + name)
                os.environ['XDG_STATE_HOME'] = str(states[name])
                games.append(Game(folder, library, name, pos, pid, slot, relay, extra))
            ann, bob, cy, dan, eve, fay, gus = games

            oracle(run(games, 15, lambda: all(g.status()['others']['bodies'] == 6 for g in games)),
                   ('players never saw each other', [g.status()['others'] for g in games]))
            oracle(all(g.boss()['on'] for g in (ann, bob, cy, dan, eve, fay)) and not gus.boss()['on'],
                   ('group_bosses setting gate', [g.boss() for g in games]))

            # Start bosses: Ann/Bob/Cy/Gus in Whale, Dan in Titan, Eve in unknown boss, Fay not in a boss.
            for g in (ann, bob, cy, gus):
                g.lib.mod_test_boss_pos(0, 0, 0)
                g.lib.mod_test_boss_start(WHALE, 1, 0)
            dan.lib.mod_test_boss_pos(0, 0, 0)
            dan.lib.mod_test_boss_start(TITAN, 1, 0)
            eve.lib.mod_test_boss_start_unknown(b'Higgs story boss: human boss reader unverified')

            # Ann (nearest at 5 m) owns Whale; Bob and Cy join Ann; Dan owns Titan alone; Eve refuses; Fay & Gus idle.
            oracle(run(games, 12, lambda: ann.boss()['role'] == 'owner' and bob.boss()['joined']
                       and cy.boss()['joined'] and bob.boss()['owner'] == 1 and cy.boss()['owner'] == 1),
                   ('whale election/join failed', [g.boss() for g in (ann, bob, cy)]))
            oracle(dan.boss()['role'] == 'owner' and dan.boss()['kind'] == TITAN, ('dan isolated', dan.boss()))
            oracle(eve.boss()['role'] == 'none' and eve.boss()['refused_unknown'] == 1 and eve.fake()['writes'] == 0,
                   ('eve unknown boss must be refused safely', eve.boss(), eve.fake()))
            oracle(fay.boss()['role'] == 'none' and fay.fake()['writes'] == 0, ('fay bystander', fay.boss()))
            oracle(gus.boss()['role'] == 'none' and gus.fake()['writes'] == 0, ('gus opt-out', gus.boss()))

            # Hits from visitor Bob (15%), owner Ann (20%), visitor Cy (10%) -> all three at 55% (no echo!).
            bob.lib.mod_test_boss_hit(0, 15.0)
            oracle(run(games, 10, lambda: all(near(g.life(), 85.0) for g in (ann, bob, cy))),
                   ('bob hit not synced', [g.fake() for g in (ann, bob, cy)], [g.boss() for g in (ann, bob, cy)]))
            ann.lib.mod_test_boss_hit(0, 20.0)
            oracle(run(games, 10, lambda: all(near(g.life(), 65.0) for g in (ann, bob, cy))),
                   ('ann hit not synced', [g.fake() for g in (ann, bob, cy)]))
            cy.lib.mod_test_boss_hit(0, 10.0)
            oracle(run(games, 10, lambda: all(near(g.life(), 55.0) for g in (ann, bob, cy))),
                   ('cy hit not synced', [g.fake() for g in (ann, bob, cy)]))
            # Let a couple of seconds pass to prove there is no echo feedback loop!
            run(games, 2.0)
            oracle(all(near(g.life(), 55.0) for g in (ann, bob, cy)),
                   ('echo or drift after hits', [g.fake() for g in (ann, bob, cy)]))
            # Dan (Titan), Eve (unknown), Fay (bystander), Gus (off) completely untouched!
            oracle(near(dan.life(), 100.0) and dan.fake()['writes'] == 0, ('dan untouched', dan.fake()))
            oracle(near(gus.life(), 100.0) and gus.fake()['writes'] == 0, ('gus untouched', gus.fake()))
            for g in (ann, bob, cy):
                oracle(g.fake()['heals'] == 0 and g.fake()['unkillable'] == 0, ('no heal/zero', g.name, g.fake()))

            # Owner Ann leaves: nearer surviving participant Bob (20 m vs Cy 40 m) takes over at 55%, Cy joins Bob!
            eve_notices = eve.status()['notices_shown']
            ann.close()
            live_games = [bob, cy, dan, eve, fay, gus]
            oracle(run(live_games, 12, lambda: bob.boss()['role'] == 'owner' and cy.boss()['joined']
                       and cy.boss()['owner'] == 2),
                   ('takeover after owner left failed', bob.boss(), cy.boss()))
            oracle(near(bob.life(), 55.0) and near(cy.life(), 55.0), ('health kept across takeover', bob.fake(), cy.fake()))
            cy.lib.mod_test_boss_hit(0, 10.0)
            oracle(run(live_games, 10, lambda: near(bob.life(), 45.0) and near(cy.life(), 45.0)),
                   ('post-takeover hit not synced', bob.fake(), cy.fake()))
            oracle('This story boss is not supported for co-op yet; fighting alone.' in eve_notices,
                   ('eve refusal notice missing', eve_notices))
        finally:
            for g in games:
                g.close()
            server.terminate()
            try:
                server.wait(timeout=10)
            except subprocess.TimeoutExpired:
                server.kill()
                server.wait()
            if before is None:
                os.environ.pop('XDG_STATE_HOME', None)
            else:
                os.environ['XDG_STATE_HOME'] = before
        # Verify log chains and refusal log text.
        for name, state in states.items():
            files = logs(state, 'game')
            oracle(len(files) == 1, ('one game log', name, files))
            verify_chain(files[0])
            if name == 'Eve':
                text = files[0].read_text(encoding='utf-8')
                oracle('STORYBOSS refused safely:' in text, ('eve refusal log missing', text[-1200:]))


PROPERTIES = dict(shared=shared)
MUTANTS = ['fake-storyboss-settings.so', 'fake-storyboss-unknown.so', 'fake-storyboss-echo.so']

if __name__ == '__main__':
    world = str(Path(sys.argv[1]).resolve())
    if len(sys.argv) == 4:
        PROPERTIES[sys.argv[3]](Path(sys.argv[2]).resolve(), world)
    else:
        for name, check in PROPERTIES.items():
            check(ROOT / 'build/fake.so', world)
        for m in MUTANTS:
            r = subprocess.run([sys.executable, '-B', __file__, world, str(ROOT / 'build' / m), 'shared'],
                               capture_output=True, text=True, timeout=300)
            assert r.returncode == 1 and 'storyboss-group oracle' in r.stderr, (
                'SURVIVED ' + m, r.returncode, r.stderr[-800:])
            print('KILLED ' + m)
        print('story bosses together (fake world through openstrand-server): nearest owner, shared health, takeover, isolation, safe unknown refusal passed')
