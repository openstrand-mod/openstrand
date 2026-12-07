"""The mod's API and threads in one fake-memory game (fake.so): the presence log, the strict config, menu startup,
gating, the 20 Hz self tick and the pose read. Group play's own transport (the relay) has tests of its own.

No socket permission required. The Windows loader remains a separate verifier check, not proved by this test.
"""
import ctypes as c
import json
import math
import os
from pathlib import Path
import re
import shutil
import tempfile
import time
root = Path(__file__).resolve().parent


PINNED = re.search(r'PinnedHash="([0-9a-f]{64})"', (root/'discovery_options.h').read_text()).group(1)


def load(directory, slot, **extra):
    """One fake-memory game-provider instance (test build: process memory is a fake PE in the live layout)."""
    directory.mkdir()
    path = directory/'mod.so'
    shutil.copyfile(root/'build'/'fake.so', path)
    lib = c.CDLL(str(path))
    lib.mod_init.argtypes = [c.c_char_p]
    lib.mod_tick.argtypes = [c.c_double]
    lib.mod_status.argtypes = [c.c_void_p, c.c_uint]
    lib.mod_last_error.restype = c.c_char_p
    lib.mod_test_set_pose.argtypes = [c.POINTER(c.c_double), c.POINTER(c.c_float), c.c_int]
    config = dict(slot=slot, session=777, nickname='pose', provider='game', logging=True, self_tick=True, discovery_sha256=PINNED,
                  presence_log_max_mib=1)
    config.update(extra)
    (directory/'config.json').write_text(json.dumps(config))
    return lib, directory/'config.json'


def status(lib):
    # Counters can grow between the size query and the copy (the mod ticks itself): retry with headroom.
    cap = lib.mod_status(None, 0)
    for _ in range(8):
        data = c.create_string_buffer(cap)
        need = lib.mod_status(data, len(data))
        if need <= cap:
            return json.loads(data.value)
        cap = need * 2
    raise AssertionError('status kept growing beyond retry budget')


def set_pose(lib, x, y, z, heading_deg, menu=False):
    """Forward = row m10..m12 = (cos h, sin h, 0), h = map heading atan2(dy, dx); the right vector is row 0."""
    h = math.radians(heading_deg)
    rot = (c.c_float*9)(math.sin(h), -math.cos(h), 0, math.cos(h), math.sin(h), 0, 0, 0, 1)
    lib.mod_test_set_pose((c.c_double*3)(x, y, z), rot, 1 if menu else 0)


def game_provider_fake(tmp):
    """One game-provider mod over fake process memory, alone (Play solo): menu startup, gating, the pose read and the
    presence log's own rows, back to the menu."""
    # The presence log is created exclusively: a pre-existing file for this pid must refuse startup.
    blocked = tmp/'gp-blocked'
    lib, config = load(blocked, 0)
    lib.mod_test_run_stamp.restype = c.c_char_p
    (blocked/('presence-%s.jsonl' % lib.mod_test_run_stamp().decode())).write_text('')
    # The stem is pid AND process start: the bare pid name an earlier process could leave behind no longer collides.
    assert lib.mod_test_run_stamp().decode().startswith('%d-' % os.getpid())
    assert not lib.mod_init(str(config).encode()) and b'presence log' in lib.mod_last_error(), 'presence log must be exclusive'
    # Provider game without self_tick is refused by the strict schema; the fake build is not a back door.
    lib, config = load(tmp/'gp-noself', 0, self_tick=False)
    assert not lib.mod_init(str(config).encode()) and b'self_tick' in lib.mod_last_error()
    # An old config with the retired two-player link's keys loads, and they do nothing.
    lib, config = load(tmp/'gp0', 0, role='host', peer='127.0.0.1', peer_slot=1, udp_port=50000, peer_udp_port=50001)
    # The main menu (no pose) is NORMAL at startup: the mod must not refuse.
    assert lib.mod_init(str(config).encode()), lib.mod_last_error()
    since = time.monotonic()

    def pump(seconds, update=None):
        end = time.monotonic()+seconds
        while time.monotonic() < end:
            if update:
                update()
            time.sleep(.005)
    try:
        # Phase 1: menu. Ticking, the pose unavailable.
        pump(1.2)
        s = status(lib)
        assert not s['failed'] and s['pose'] == {'available': False, 'reason': 'manager null'}, s
        assert s['self_tick']['enabled'] and 15 <= s['self_tick']['ticks'] <= 20*(time.monotonic()-since)+2, s
        ticks = status(lib)['self_tick']['ticks']
        assert lib.mod_tick(.01) == 1 and status(lib)['self_tick']['ticks'] <= ticks+2, 'external ticks must not add ticks'
        # Phase 2: the porter walks (heading -97.3 at 4 m/s), game axes, z up.
        t0 = time.monotonic_ns()//1000
        x0, y0, z0, h, v = 100.0, 50.0, 20.0, -97.3, 4.0

        def move():
            d = v*(time.monotonic_ns()//1000-t0)/1e6
            set_pose(lib, x0+d*math.cos(math.radians(h)), y0+d*math.sin(math.radians(h)), z0, h)
        pump(2.0, move)
        s = status(lib)
        assert s['pose']['available'] and not s['failed'], s
        assert s['self_tick']['ticks'] <= 20*(time.monotonic()-since)+3, ('self_tick must never catch up', s['self_tick'])
        # The presence log's own rows (coop-swarm --replay reads them, a few a second): this porter's facing, adapter yaw.
        lines = [json.loads(l) for l in next((tmp/'gp0').glob('presence-*.jsonl')).read_text().splitlines()]
        local = [l['local'] for l in lines if l['local']['available']]
        assert len(local) >= 5 and abs(local[-1]['yaw_deg']-((90-h+180) % 360-180)) < 1, (len(local), len(lines), local[-1:])
        # Phase 3: back to the menu: unavailable, gated.
        set_pose(lib, 0, 0, 0, 0, menu=True)
        pump(.3)
        assert status(lib)['pose'] == {'available': False, 'reason': 'manager null'}, status(lib)
        # A non-finite pose reads as unavailable with a reason, not as a crash or a fabricated pose.
        lib.mod_test_set_pose((c.c_double*3)(float('nan'), 0, 0), (c.c_float*9)(1, 0, 0, 0, 1, 0, 0, 0, 1), 0)
        pump(.3)
        assert status(lib)['pose'] == {'available': False, 'reason': 'non-finite pose'}, status(lib)
        print('game-provider-fake: menu startup, gating, 20 Hz self tick, pose read, presence rows, menu return')
    finally:
        lib.mod_shutdown()


def synthetic(tmp, name, **extra):
    """A synthetic-provider mod, alone (no server) or with the players' own server listed: it starts and ticks."""
    directory = tmp/name
    directory.mkdir()
    path = directory/'mod.so'
    shutil.copyfile(root/'build'/'fake.so', path)
    lib = c.CDLL(str(path))
    lib.mod_init.argtypes = [c.c_char_p]
    lib.mod_tick.argtypes = [c.c_double]
    lib.mod_status.argtypes = [c.c_void_p, c.c_uint]
    lib.mod_last_error.restype = c.c_char_p
    config = directory/'config.json'
    config.write_text(json.dumps(dict(slot=0, session=123, nickname='test', provider='synthetic', logging=True, **extra)))
    assert lib.mod_init(str(config).encode()), lib.mod_last_error()
    try:
        end = time.monotonic()+1.0
        while time.monotonic() < end:
            assert lib.mod_tick(.01), lib.mod_last_error()
            time.sleep(.01)
        s = status(lib)
        assert not s['failed'], s
    finally:
        lib.mod_shutdown()


with tempfile.TemporaryDirectory() as tmp:
    game_provider_fake(Path(tmp))
with tempfile.TemporaryDirectory() as tmp:
    synthetic(Path(tmp), 'solo')
    synthetic(Path(tmp), 'group', server='127.0.0.1')
    print('synthetic: alone and with a server listed, the mod runs')
print('mod API/thread checks passed')
