"""The fake-world tree: the one library the game-free tests of the mod share (fake.so: fake game memory, the real mod).

Every fake-world test imports from here instead of copying a Game, a Server, an oracle or a pump:

  oracle_for('label')       a checker that raises AssertionError('label oracle: ...'); the label is what a mutant check
                            greps for in stderr ('fights oracle' in r.stderr), so every test keeps its own
  broadcast_oracle, testmode_oracle   the checkers of the others-broadcast and test-mode tests, for tests that use their games
  free_port(kind)           a race-free port (tools/testports.py)
  wait_ready(process)       the server's 'listening' line, with a timeout (tools/servertest.py)
  Game                      one mod copy in a broadcast-mode group config, the test being its relay socket
  FightGame, BossGame       Game with the fake BTs (fights) or the fake story boss (storyboss) bound
  OnlineGame                one mod copy with online_server (the real server's sign-in), pump(seconds, until)
  SoloGame                  one mod copy alone (no relay, no server), pump(seconds, until)
  Server                    the real openstrand-server with its world in a file and a trace of its calls
  run(games, seconds, until), others, labels, near, press, walk, logs, verify_chain, gauges, KEY, PIN, PREFIX, ROOT

Tests that are run as scripts find this file next to them (sys.path[0] is the script's folder).
"""
import ctypes as c
import json
from pathlib import Path
import re
import shutil
import socket
import subprocess
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / 'tools'))
import servertest  # noqa: E402

ROOT = Path(__file__).resolve().parent
PIN = '9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b'
KEY = 'test'
PREFIX = 'w46'
RESINS, ORDER, LADDER, KIT = 0x782598d, 0x1234, 0x5a5a, 0x6b6b   # item and order ids the handover, carry and vehicle-load tests use
free_port = servertest.free_port
wait_ready = servertest.wait_ready
stop = servertest.terminate     # a started process: terminate, kill after 10 s


class Context(c.Structure):
    _fields_ = [('size', c.c_uint32), ('version', c.c_uint32), ('thread_id', c.c_uint32), ('depth', c.c_uint32),
                ('caller_rva', c.c_uint64), ('network_enforced', c.c_uint32), ('reserved', c.c_uint32)]


oracle_for = servertest.oracle_for


oracle = oracle_for('fake-world')
broadcast_oracle = oracle_for('others-broadcast')
testmode_oracle = oracle_for('test-mode')


def relay_server(world, port, relay, *more, env=None):
    """The real server with its relay on `relay` (key KEY); the 'listening' line is read by wait_ready()."""
    return subprocess.Popen([world, '--port', str(port), '--relay-port', str(relay), '--relay-key', KEY, *more],
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, env=env)


class GameBase:
    """One copy of the mod in a folder of its own (a library file of its own, so each copy has its own globals)."""
    label = 'fake-world'

    def __init__(self, root, library, config, check=None):
        self.check = check or oracle_for(self.label)
        self.root = Path(root)
        self.root.mkdir()
        shutil.copyfile(library, self.root / 'mod.so')
        lib = self.lib = c.CDLL(str(self.root / 'mod.so'))
        lib.mod_init.argtypes = [c.c_char_p]
        lib.mod_game_thread_tick.argtypes = [c.POINTER(Context)]
        lib.mod_status.argtypes = [c.c_void_p, c.c_uint]
        lib.mod_last_error.restype = c.c_char_p
        lib.mod_test_thread_id.restype = c.c_uint32
        lib.mod_test_frame_caller.restype = c.c_uint64
        lib.mod_test_run_stamp.restype = c.c_char_p
        lib.mod_test_set_pose.argtypes = [c.POINTER(c.c_double), c.POINTER(c.c_float), c.c_int]
        self.bind(lib)
        (self.root / 'mod.json').write_text(json.dumps(config))
        self.check(lib.mod_init(str(self.root / 'mod.json').encode()) == 1, lib.mod_last_error())
        self.ctx = Context(c.sizeof(Context), 1, lib.mod_test_thread_id(), 1, lib.mod_test_frame_caller(), 1, 0)

    def bind(self, lib):
        """Argument and result types of the test entry points this kind of game uses (subclasses add theirs)."""

    def set_pose(self, position):
        """The player at `position` (x, y, z in the fake memory's axes), facing +y."""
        self.lib.mod_test_set_pose((c.c_double * 3)(*position), (c.c_float * 9)(1, 0, 0, 0, 1, 0, 0, 0, 1), 0)

    def tick(self):
        result = self.lib.mod_game_thread_tick(c.byref(self.ctx))
        self.check(result == 1, ('a tick failed', result, self.lib.mod_last_error()))

    def status(self):
        cap = self.lib.mod_status(None, 0)
        for _ in range(8):
            out = c.create_string_buffer(cap)
            required = self.lib.mod_status(out, cap)
            if required <= cap:
                return json.loads(out.value)
            cap = required * 2
        raise AssertionError('status kept growing')

    def script(self, text):
        """The next pad script (virtual_pad): stamped with this run's stamp."""
        (self.root / 'pad.script').write_text('pad %s\n%s' % (self.lib.mod_test_run_stamp().decode(), text))

    def log(self):
        return next(self.root.glob('mod-*.log')).read_text()

    def lines(self, start):
        return [l for l in self.log().splitlines() if start in l]

    def close(self):
        self.lib.mod_shutdown()


class Game(GameBase):
    """One copy of the mod in a group config (no partner) with the relay in broadcast mode. The test is its relay socket:
    what the client sends goes out of `sock`, what arrives there is handed back by pump()."""
    label = 'others-broadcast'
    session = 46

    def __init__(self, folder, library, name, position, player, slot, relay, extra=None):
        self.name, self.player, self.closed = name, player, False
        config = dict(slot=slot, server='127.0.0.1', nickname=name, provider='game', session=self.session, required=True, game_thread=True,
                      puppet_probe=True, discovery_sha256=PIN, partner_tag=True, others=8, relay='127.0.0.1:%d' % relay, relay_key=KEY,
                      player_id=player, relay_mode='broadcast')
        config.update(self.defaults())
        config.update(extra or {})
        GameBase.__init__(self, Path(folder) / name, library, config)
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.connect(('127.0.0.1', relay))
        self.sock.setblocking(False)
        self.start(position)

    def defaults(self):
        return {}

    def start(self, position):
        self.place(position)

    def bind(self, lib):
        lib.mod_test_relay_deliver.argtypes = [c.c_char_p, c.c_uint]
        lib.mod_test_relay_drain.argtypes = [c.c_void_p, c.c_uint]
        lib.mod_test_relay_drain.restype = c.c_uint
        lib.mod_test_set_gear.argtypes = [c.c_uint]
        lib.mod_test_set_carry.argtypes = [c.c_char_p]

    def place(self, position):
        self.position = position
        self.set_pose(position)

    def core(self):
        return (self.position[0], self.position[2], self.position[1])   # the wire's axes: x, y up, z

    def pump(self):
        if self.closed:
            return
        self.tick()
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

    def wear(self, shown):
        self.lib.mod_test_set_gear(shown)                    # bit 0: the backpack, bit 1: the wrist cuff

    def carry(self, spec):
        self.check(self.lib.mod_test_set_carry(spec.encode()) == 1, ('carry spec', spec))

    def close(self):
        if not self.closed:
            self.closed = True
            self.lib.mod_shutdown()
            self.sock.close()


class PlainGame(Game.__mro__[1]):
    """One copy of the mod for the tests that need no relay socket of their own (`relay=False`: no relay at all): its
    folder holds a library file of its own, tick() runs it on the game thread."""

    def __init__(self, folder, library, name, position, player=0, slot=0, others=4, relay=True, extra=None):
        self.name, self.player = name, player
        config = dict(slot=slot, nickname=name, provider='game', session=46, required=True, game_thread=True, puppet_probe=True,
                      discovery_sha256=PIN)
        if others:
            config.update(others=others, relay='127.0.0.1:8090', relay_key='test', player_id=player) if relay else config.update(others=others)
        config.update(extra or {})
        GameBase.__init__(self, Path(folder) / name, library, config)
        self.place(position)

    def bind(self, lib):
        lib.mod_test_set_gear.argtypes = [c.c_uint]
        lib.mod_test_set_carry.argtypes = [c.c_char_p]

    def place(self, position):
        self.position = position
        self.set_pose(position)

    def wear(self, shown):
        self.lib.mod_test_set_gear(shown)                    # bit 0: the backpack, bit 1: the wrist cuff

    def carry(self, spec):
        self.check(self.lib.mod_test_set_carry(spec.encode()) == 1, ('carry spec', spec))


class World:
    """Ticks every game, about 100 times a second."""

    def __init__(self, games):
        self.games = games

    def step(self):
        for g in self.games:
            g.tick()
        time.sleep(.01)

    def run(self, seconds, until=None):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            self.step()
            if until and until():
                return True
        return until is None


class FightGame(Game):
    """Game with the fake BTs (bts_*): two gazers in every world."""
    label = 'fights'

    def bind(self, lib):
        Game.bind(self, lib)
        lib.mod_test_bts_start.argtypes = [c.c_uint]
        lib.mod_test_bts_hit.argtypes = [c.c_uint, c.c_float]
        lib.mod_test_bts_end.argtypes = [c.c_int]
        lib.mod_test_bts_gazer.argtypes = [c.c_uint64, c.c_float]
        lib.mod_test_bts_kill.argtypes = [c.c_uint64]
        lib.mod_test_bts_gazer_life.argtypes = [c.c_uint64]
        lib.mod_test_bts_gazer_life.restype = c.c_float

    def start(self, position):
        self.set_pose(position)
        for k in (0x501, 0x502):
            self.lib.mod_test_bts_gazer(k, 300)   # the same gazers in every world

    def fights(self):
        return self.status()['fights']

    def bts(self):
        return self.status()['fake_bts']

    def life(self):
        l = self.bts()['lives']
        return l[0] if l else None


class BossGame(Game):
    """Game with the fake story boss (boss_*); the position is in game axes (x, y, z up), session 77."""
    label = 'storyboss-group'
    session = 77

    def bind(self, lib):
        Game.bind(self, lib)
        lib.mod_test_boss_start.argtypes = [c.c_uint, c.c_uint, c.c_int]
        lib.mod_test_boss_start_unknown.argtypes = [c.c_char_p]
        lib.mod_test_boss_hit.argtypes = [c.c_uint, c.c_float]
        lib.mod_test_boss_stagger.argtypes = [c.c_uint, c.c_float]
        lib.mod_test_boss_end.argtypes = [c.c_int]
        lib.mod_test_boss_pos.argtypes = [c.c_double, c.c_double, c.c_double]
        lib.mod_test_boss_dead.argtypes = [c.c_int]
        lib.mod_test_boss_replay.argtypes = [c.c_int]

    def start(self, position):
        self.set_pose(position)

    def set_pose(self, position):
        # pose in game axes (x, y, z-up); core axes are (x, z-up, y).
        Game.set_pose(self, (position[0], position[2], position[1]))

    def boss(self):
        return self.status()['group_bosses']

    def fake(self):
        return self.status()['fake_boss']

    def life(self):
        l = self.fake()['lives']
        return l[0] if l else None


class OnlineGame(GameBase):
    """One copy of the mod in its own folder, in a group config with the server's address as online_server (the real
    server's sign-in): no relay, the test pumps it with pump(seconds, until)."""
    label = 'strand-notices'

    def __init__(self, folder, library, name, port, extra, session=46, prefix=PREFIX, check=None):
        config = dict(slot=0, server='127.0.0.1', nickname=name, provider='game', session=session, required=True, game_thread=True,
                      discovery_sha256=PIN, online_server='http://127.0.0.1:%d/%s/k/%s/auth/ds' % (port, prefix, name.lower()))
        config.update(extra)
        GameBase.__init__(self, Path(folder) / name, library, config, check)
        self.set_pose((10, 20, 30))   # in the world

    def pump(self, seconds, until=None):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            self.tick()
            if until and until():
                return True
            time.sleep(.02)
        return until is None

    def shown(self):
        return self.status()['notices_shown']


class SoloGame(GameBase):
    """One copy of the mod alone in its own folder 'game' (a group config, no partner, no relay), in the world at
    (10, 20, 30) facing +y."""
    label = 'test-mode'

    def __init__(self, folder, library, extra=None, check=None):
        config = dict(slot=0, server='127.0.0.1', nickname='Ann', provider='game', session=46, required=True, game_thread=True,
                      puppet_probe=True, virtual_pad=True, discovery_sha256=PIN)
        config.update(extra or {})
        GameBase.__init__(self, Path(folder) / 'game', library, config, check)
        # Facing +y: row 0..2 of the rotation are right, forward, up (the transform's forward is rotation[3], [4]).
        self.set_pose((10, 20, 30))

    def bind(self, lib):
        lib.mod_test_set_gauges.argtypes = [c.c_float] * 4
        lib.mod_test_gauges.argtypes = [c.POINTER(c.c_float)]
        lib.mod_test_dialog_answer.argtypes = [c.c_uint]
        lib.mod_test_dialog_body.argtypes = [c.c_char_p, c.c_uint]
        lib.mod_test_dialog_body.restype = c.c_uint
        lib.mod_test_set_vitals.argtypes = [c.c_int, c.c_int]
        lib.mod_test_set_event.argtypes = [c.c_int]
        lib.mod_test_fault_feature.argtypes = [c.c_char_p]

    def pump(self, seconds, until=None):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            self.tick()
            if until and until():
                return True
            time.sleep(.02)
        return until is None

    def gauges(self):
        return gauges(self)

    def low(self):
        self.lib.mod_test_set_gauges(40, 100, 30, 90)


class Server(servertest.Server):
    """The real openstrand-server on loopback, its world in a file: the test is the players' games and their launchers.
    Arguments: `rules` go after the name (and the relay's); relay/relay_key put its relay on a datagram port; name=None
    leaves the server unnamed; save_delay=False leaves out --save-delay-ms 0; prefix is the route prefix (OnlineGame's
    must name the same); label is the oracle's."""

    def __init__(self, world, folder, port, *rules, relay=None, relay_key=None, name='North', save_delay=True, label='strand-notices', prefix=PREFIX):
        self.world, self.folder = world, Path(folder)
        self.data, self.trace = self.folder / 'world.json', self.folder / 'calls.log'
        servertest.Server.__init__(self, world, port, '--prefix', prefix, '--data', str(self.data), *(['--save-delay-ms', '0'] if save_delay else []),
                                   '--trace', str(self.trace), prefix=prefix, timeout=5, check=oracle_for(label))
        self.start(*(['--name', name] if name else []), *(['--relay-port', str(relay), '--relay-key', relay_key or KEY] if relay else []), *rules)

    def command(self, *args):
        """An offline command on this server's world file."""
        r = subprocess.run([self.world, *args, '--data', str(self.data)], capture_output=True, text=True, timeout=30)
        self.check(r.returncode == 0, (args, r.stdout, r.stderr))

    def notice_token(self, name):
        status, given = self.call('POST', '/coop/notice-token', {'player': name})
        self.check(status == 200, given)
        return given['token']

    def upload(self, session, kind, x):
        return self.gate(session, 'createObject', {'t': kind, 'q': 226, 'px': x, 'py': 2, 'pz': 3})['id']

    def reads(self, route='/coop/notices'):
        """How many calls the trace holds for a route."""
        return sum(route in row for row in self.trace.read_text().splitlines()) if self.trace.exists() else 0


def run(games, seconds, until=None):
    """Pumps every game about 100 times a second for `seconds` or until `until()`; True when it held (or no `until`)."""
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        for g in games:
            g.pump()
        if until and until():
            return True
        time.sleep(.01)
    return until is None


def pump_all(games, seconds, until=lambda: False, step=.025, timed=False):
    """Pumps SoloGame/OnlineGame copies `step` seconds each, round after round (seconds/.05 rounds; timed=True: until
    `seconds` of the clock have passed), until `until()` holds; True when it did."""
    if timed:
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            for g in games:
                g.pump(step)
            if until():
                return True
        return until()
    for _ in range(int(seconds / .05)):
        for g in games:
            g.pump(step)
        if until():
            return True
    return until()


def labels(s):
    return sorted(s['label_names'])


def others(s):
    return s['others']


def near(a, b):
    return a is not None and abs(a - b) <= .06


def press(g, script):
    """The next pad script of a game (virtual_pad), after its stamp."""
    g.script(script)


def gauges(g):
    four = (c.c_float * 4)()
    g.lib.mod_test_gauges(four)
    return tuple(round(v, 3) for v in four)


def logs(folder, component):
    return sorted((folder / 'OpenStrand' / 'logs').glob('*_%s_p*.log' % component))


def verify_chain(path, check=oracle):
    """Every line of a log carries the FNV chain of the lines before it."""
    chain = 2166136261
    for expected, line in enumerate(path.read_text(encoding='utf-8').splitlines()):
        number, utc, recorded, text = line.split(' ', 3)
        check(int(number) == expected and re.fullmatch('[0-9a-f]{8}', recorded), ('chain line format', path.name))
        for byte in f'{number} {utc} {text}'.encode():
            chain = ((chain ^ byte) * 16777619) & 0xffffffff
        check(chain == int(recorded, 16), ('continued FNV chain', path.name))


def walk(games, paths, speed):
    """Moves each game's porter along its path (game axes, z up) at `speed` m/s in real time, all at once."""
    began = time.monotonic()
    longest = max(sum(((b[0] - a[0]) ** 2 + (b[1] - a[1]) ** 2) ** .5 for a, b in zip(p, p[1:])) for p in paths)
    while True:
        travelled = (time.monotonic() - began) * speed
        for g, p in zip(games, paths):
            left = travelled
            for a, b in zip(p, p[1:]):
                d = ((b[0] - a[0]) ** 2 + (b[1] - a[1]) ** 2) ** .5
                if left <= d:
                    f = left / d if d else 1
                    g.place(tuple(a[i] + (b[i] - a[i]) * f for i in range(3)))
                    break
                left -= d
            else:
                g.place(p[-1])
        run(games, 0.02)
        if travelled >= longest:
            return
