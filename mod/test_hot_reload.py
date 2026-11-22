"""Real C ABI shutdown/unload/reinit over fake memory; no game or server required."""
import _ctypes
import ctypes as c
import json
import os
from pathlib import Path
import shutil
import tempfile
import threading
import time
import unittest

from test_game_thread_api import Context, PIN

ROOT = Path(__file__).resolve().parent


def status(lib):
    out = c.create_string_buffer(200000)
    required = lib.mod_status(out, len(out))
    assert required <= len(out)
    return json.loads(out.value)


def open_version(root, generation):
    path = root / f'mod-{generation}.so'
    shutil.copyfile(ROOT / 'build/fake-hot-reload.so', path)
    lib = c.CDLL(str(path))
    lib.mod_init.argtypes = [c.c_char_p]
    lib.mod_reload_probe.argtypes = [c.c_char_p]
    lib.mod_reload_generation.argtypes = [c.c_uint64]
    lib.mod_game_thread_tick.argtypes = [c.POINTER(Context)]
    lib.mod_status.argtypes = [c.c_void_p, c.c_uint]
    lib.mod_test_thread_id.restype = c.c_uint32
    lib.mod_test_frame_caller.restype = c.c_uint64
    lib.mod_test_run_stamp.restype = c.c_char_p
    lib.mod_test_set_pose.argtypes = [c.POINTER(c.c_double), c.POINTER(c.c_float), c.c_int]
    return lib


class ReloadTests(unittest.TestCase):
    def test_real_shutdown_twice_and_new_instance(self):
        previous = os.environ.get('COOP_MOD_HOT_RELOAD')
        os.environ['COOP_MOD_HOT_RELOAD'] = '1'
        try:
            with tempfile.TemporaryDirectory() as directory:
                root = Path(directory)
                config = root / 'mod.json'
                config.write_text(json.dumps(dict(role='host', peer='127.0.0.1', slot=0, peer_slot=1,
                    nickname='reload', provider='game', session=45, required=True, game_thread=True,
                    puppet_probe=True, partner='own', virtual_pad=True, discovery_sha256=PIN)))
                # Count actual OS threads/FDs as well as the fake world's owned objects.
                baseline_threads = len(list(Path('/proc/self/task').iterdir()))
                baseline_fds = len(list(Path('/proc/self/fd').iterdir()))
                stamps = set()
                for generation in (1, 2, 3):
                    lib = open_version(root, generation)
                    self.assertEqual(lib.mod_reload_probe(str(config).encode()), 1)
                    self.assertEqual(lib.mod_reload_generation(generation), 1)
                    self.assertEqual(lib.mod_init(str(config).encode()), 1)
                    self.assertEqual(lib.mod_reload_generation(generation + 1), 0)
                    ctx = Context(c.sizeof(Context), 1, lib.mod_test_thread_id(), 1,
                                  lib.mod_test_frame_caller(), 1, 0)
                    self.assertEqual(lib.mod_reload_ready(), 0)  # no accepted game-thread tick yet
                    lib.mod_test_set_pose((c.c_double * 3)(10, 20, 30),
                        (c.c_float * 9)(1, 0, 0, 0, 1, 0, 0, 0, 1), 0)
                    for _ in range(3):
                        self.assertEqual(lib.mod_game_thread_tick(c.byref(ctx)), 1)
                    self.assertGreater(lib.mod_test_reload_world_count(), 0)  # a fake-world Sam exists
                    stamp = lib.mod_test_run_stamp().decode()
                    self.assertNotIn(stamp, stamps)
                    stamps.add(stamp)
                    self.assertTrue(stamp.endswith(f'-r{generation}'))
                    wrong_thread = []
                    t = threading.Thread(target=lambda: wrong_thread.append(lib.mod_reload_ready()))
                    t.start(); t.join()
                    self.assertEqual(wrong_thread, [0])
                    self.assertEqual(lib.mod_reload_ready(), 1)
                    self.assertEqual(lib.mod_reload_stop(), 1)
                    self.assertEqual(lib.mod_test_reload_remaining(), 0)
                    self.assertEqual(status(lib), {})
                    self.assertEqual(lib.mod_reload_stop(), 0)
                    lib.mod_shutdown()  # idempotent ordinary shutdown after the explicit reload stop
                    _ctypes.dlclose(lib._handle)
                    del lib
                    self.assertNotIn(str(root / f'mod-{generation}.so'), Path('/proc/self/maps').read_text())
                    deadline = time.monotonic() + 2
                    while len(list(Path('/proc/self/task').iterdir())) > baseline_threads and time.monotonic() < deadline:
                        time.sleep(.01)
                    self.assertEqual(len(list(Path('/proc/self/task').iterdir())), baseline_threads)
                    self.assertEqual(len(list(Path('/proc/self/fd').iterdir())), baseline_fds)
                self.assertEqual(len(list(root.glob('mod-*.log'))), 3)
                self.assertEqual(len(list(root.glob('presence-*.jsonl'))), 3)
        finally:
            if previous is None:
                os.environ.pop('COOP_MOD_HOT_RELOAD', None)
            else:
                os.environ['COOP_MOD_HOT_RELOAD'] = previous

    def test_probe_is_default_off(self):
        previous = os.environ.pop('COOP_MOD_HOT_RELOAD', None)
        try:
            with tempfile.TemporaryDirectory() as directory:
                root = Path(directory)
                lib = open_version(root, 1)
                config = root / 'mod.json'
                config.write_text(json.dumps(dict(role='host', peer='127.0.0.1', slot=0, peer_slot=1,
                    nickname='gate', provider='game', session=45, required=True, game_thread=True,
                    discovery_sha256=PIN)))
                self.assertEqual(lib.mod_reload_probe(str(config).encode()), 0)
                os.environ['COOP_MOD_HOT_RELOAD'] = '0'
                self.assertEqual(lib.mod_reload_probe(str(config).encode()), 0)
                os.environ['COOP_MOD_HOT_RELOAD'] = '1'
                self.assertEqual(lib.mod_reload_probe(str(config).encode()), 1)
                self.assertEqual(lib.mod_reload_ready(), 0)
                _ctypes.dlclose(lib._handle)
        finally:
            if previous is not None:
                os.environ['COOP_MOD_HOT_RELOAD'] = previous
            else:
                os.environ.pop('COOP_MOD_HOT_RELOAD', None)


if __name__ == '__main__':
    unittest.main()
