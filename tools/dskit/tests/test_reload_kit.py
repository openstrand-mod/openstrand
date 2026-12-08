"""Game-free checks of `dskit reload` (kit/reload.py): the mod's answer lines, staged names, incremental log reads,
0.1 s polling, direct puppet.cargo writes, source-hash build skipping, single end alive/fault check, refusals/failures,
and mutants that each protection must kill."""
# The kit reads its settings once, at import: give it a throw-away config (state in a temp folder) before anything imports it.
import atexit, json as _json, os as _os, shutil as _shutil, tempfile as _tempfile
_CFG = _tempfile.mkdtemp(prefix='dskit-test-'); atexit.register(_shutil.rmtree, _CFG, True)
with open(_os.path.join(_CFG, 'dskit.json'), 'w') as _f: _json.dump(dict(state=_os.path.join(_CFG, 'state'), local_appdata='C:\\dskit-test\\AppData\\Local'), _f)
for _k in ('DSKIT_STATE', 'DSKIT_SESSION', 'DSKIT_LIVE_LOCK'): _os.environ.pop(_k, None)
_os.environ['DSKIT_CONFIG'] = _os.path.join(_CFG, 'dskit.json')
import builtins
import io
import json
import os
import subprocess
import sys
import tempfile
import types
import unittest
from datetime import datetime
from pathlib import Path
from unittest.mock import patch

DS = Path(__file__).resolve().parents[1]
KIT = DS / 'kit'
sys.path.insert(0, str(KIT))
sys.path.insert(0, str(DS))
import reload as rk


def expect_mutant_caught(test, body):
    """A mutant (a protection broken on purpose) must make the test body fail."""
    with test.assertRaises(AssertionError):
        body()


class Answer(unittest.TestCase):
    OK = ('FEAT reloaded generation 3 modfeat-5120-01dc5f0e1a2b3c4d-3.dll (labfeat build k20261125-210000) in 41 ms; '
          'patches put back 0, parked 2, left unclaimed 0\n')

    def test_the_new_build_loaded(self):
        v, line = rk.answer('FEAT labfeat detached\n' + self.OK, 'k20261125-210000')
        self.assertEqual(v, 'ok'); self.assertIn('generation 3', line)
        self.assertEqual(rk.answer(self.OK.replace('reloaded', 'loaded'), 'k20261125-210000')[0], 'ok')

    def test_another_build_is_a_failure(self):
        v, line = rk.answer(self.OK, 'k20261125-210001')
        self.assertEqual(v, 'failed'); self.assertIn('expected build k20261125-210001', line)

    def test_any_build_without_one_asked(self):
        self.assertEqual(rk.answer(self.OK, None)[0], 'ok')

    def test_refusals(self):
        for line in ('FEAT reload failed: stage-failed: modfeat-x.dll has another ABI (module 99, resident 1) (phase running)\n',
                     'FEAT reload failed: restore-conflict: patch 3 was overwritten since (phase failed)\n',
                     'FEAT refused: the feature module needs puppet_probe (the lab\'s command files)\n'):
            self.assertEqual(rk.answer(line, 'k1')[0], 'failed', line)

    def test_a_refusal_before_an_older_answer_counts(self):
        self.assertEqual(rk.answer('FEAT reload failed: busy: x (phase running)\n' + self.OK, 'k20261125-210000')[0], 'failed')

    def test_nothing_yet(self):
        self.assertEqual(rk.answer('SPAWNREG 1 titan\nFEAT ver build k1 generation 2: hello\n', 'k1'), (None, None))


class Names(unittest.TestCase):
    def test_build_text_and_source_name(self):
        b = rk.build_text(datetime(2026, 11, 25, 21, 7, 9))
        self.assertEqual(b, 'k20261125-210709')
        self.assertEqual(rk.source_name(b), 'modfeat-k20261125-210709.dll')

    def test_run_files_as_ds_py_names_them(self):
        self.assertEqual(rk.run_file('/ev', 0, 'hr1').name, 'run-hr1.json')
        self.assertEqual(rk.run_file('/ev', 1, 'hr1').name, 'run-hr1-s1.json')


class Refusals(unittest.TestCase):
    def run_kit(self, *args):
        env = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'LAB_', 'DS_'))}
        return subprocess.run([sys.executable, '-B', str(KIT / 'reload.py'), *args], capture_output=True, text=True, env=env, timeout=60)

    def test_usage(self):
        for args in ((), ('x', 'tag'), ('0',), ('0', 'tag', '--nope')):
            r = self.run_kit(*args)
            self.assertEqual(r.returncode, 2, args); self.assertIn('Usage: dskit reload', r.stderr)


class IncrementalLog(unittest.TestCase):
    """read_new and wait_answer: seek to offset (never re-read prefix), advance offset, poll every 0.1 s."""
    def _count_reads(self, fn):
        real_open = builtins.open
        bytes_read = [0]
        seeks = []
        class CountingFile:
            def __init__(self, f): self._f = f
            def seek(self, pos, *a): seeks.append(pos); return self._f.seek(pos, *a)
            def read(self, *a):
                data = self._f.read(*a)
                bytes_read[0] += len(data)
                return data
            def __enter__(self): return self
            def __exit__(self, *a): return self._f.__exit__(*a)
        def tracked_open(path, mode='r', *a, **kw):
            f = real_open(path, mode, *a, **kw)
            return CountingFile(f) if 'b' in mode and 'r' in mode else f
        with patch.object(builtins, 'open', tracked_open):
            out = fn()
        return out, bytes_read[0], seeks

    def _check_incremental_reads(self):
        with tempfile.TemporaryDirectory() as d:
            log = Path(d) / 'mod.log'
            # Missing log returns empty without error.
            self.assertEqual(rk.read_new(log, 0), (b'', 0))
            prefix = (b'OLD LINE\n' * 10000) + Answer.OK.encode('utf-8')
            log.write_bytes(prefix)
            offset = log.stat().st_size
            # No new bytes yet: 0 bytes read, offset stays.
            (chunk, offset), n0, seeks0 = self._count_reads(lambda: rk.read_new(log, offset))
            self.assertEqual(chunk, b'')
            self.assertEqual(n0, 0)
            self.assertEqual(seeks0, [len(prefix)])
            # Append two chunks across two polls: each poll reads only its own newly appended bytes.
            part1 = b'FEAT labfeat detached\n'
            part2 = b'FEAT reloaded generation 4 modfeat-1-2-4.dll (labfeat build k20261126-130000) in 62 ms\n'
            with open(log, 'ab') as f: f.write(part1)
            (c1, offset), n1, _ = self._count_reads(lambda: rk.read_new(log, offset))
            with open(log, 'ab') as f: f.write(part2)
            (c2, offset), n2, _ = self._count_reads(lambda: rk.read_new(log, offset))
            self.assertEqual(c1, part1); self.assertEqual(n1, len(part1))
            self.assertEqual(c2, part2); self.assertEqual(n2, len(part2))
            self.assertEqual(offset, len(prefix) + len(part1) + len(part2))

    def test_read_new_reads_only_new_bytes_and_advances_offset(self):
        self._check_incremental_reads()

    def test_mutant_rereading_whole_log_is_caught(self):
        def whole_read(log, offset):
            try:
                with open(log, 'rb') as f: data = f.read()[offset:]
            except FileNotFoundError: return b'', offset
            return data, offset + len(data)
        with patch.object(rk, 'read_new', whole_read):
            expect_mutant_caught(self, self._check_incremental_reads)

    def test_mutant_forgetting_to_advance_offset_is_caught(self):
        real = rk.read_new
        def stuck_offset(log, offset):
            data, _ = real(log, offset)
            return data, offset
        with patch.object(rk, 'read_new', stuck_offset):
            expect_mutant_caught(self, self._check_incremental_reads)

    def _check_poll_cadence(self):
        self.assertAlmostEqual(rk.POLL, 0.1)
        with tempfile.TemporaryDirectory() as d:
            log = Path(d) / 'mod.log'
            log.write_bytes(b'BEFORE\n' * 100)
            offset = log.stat().st_size
            t = [0.0]; sleeps = []
            def fake_sleep(s):
                sleeps.append(s); t[0] += s
                if len(sleeps) == 1:
                    with open(log, 'ab') as f: f.write(b'FEAT labfeat detached\n')
                elif len(sleeps) == 2:
                    with open(log, 'ab') as f:
                        f.write(b'FEAT reloaded generation 5 m.dll (labfeat build k9) in 55 ms\n')
            v, line, new_off, new_n, alive_seen = rk.wait_answer(
                log, offset, 'k9', timeout=5.0, poll=rk.POLL, sleep=fake_sleep, clock=lambda: t[0])
            self.assertEqual(v, 'ok'); self.assertIn('generation 5', line)
            self.assertEqual(sleeps, [0.1, 0.1])
            self.assertIsNone(alive_seen)
            self.assertGreater(new_n, 0); self.assertEqual(new_off, log.stat().st_size)

    def test_wait_answer_polls_every_0_1_s(self):
        self._check_poll_cadence()

    def test_mutant_old_0_3_s_poll_is_caught(self):
        with patch.object(rk, 'POLL', 0.3):
            expect_mutant_caught(self, self._check_poll_cadence)


class DirectCommand(unittest.TestCase):
    """send_command writes puppet.cargo atomically via .tmp, waits on pending, detects dead copies."""
    def _check_pending_waits(self):
        with tempfile.TemporaryDirectory() as d:
            folder = Path(d)
            cmd = folder / 'puppet.cargo'
            cmd.write_text('old cmd\n')
            t = [0.0]; sleeps = []
            def fake_sleep(s):
                sleeps.append(s); t[0] += s
                if len(sleeps) == 2: cmd.unlink()
            out = rk.send_command(folder, 'puppet.cargo', 'reload modfeat-k1.dll 7-0001\n',
                                  wait=2.0, poll=0.1, sleep=fake_sleep, clock=lambda: t[0])
            self.assertEqual(out, cmd)
            self.assertEqual(len(sleeps), 2)
            self.assertEqual(cmd.read_text(), 'reload modfeat-k1.dll 7-0001\n')
            self.assertFalse((folder / 'puppet.tmp').exists())

    def test_writes_directly_and_waits_for_pending(self):
        self._check_pending_waits()

    def test_mutant_overwriting_pending_without_waiting_is_caught(self):
        def overwrite(folder, name, body, **kw):
            p = Path(folder) / name; p.write_text(body); return p
        with patch.object(rk, 'send_command', overwrite):
            expect_mutant_caught(self, self._check_pending_waits)

    def test_pending_timeout_and_dead_copy_shortcut(self):
        with tempfile.TemporaryDirectory() as d:
            folder = Path(d); cmd = folder / 'puppet.cargo'; cmd.write_text('stuck\n')
            t = [0.0]
            def tick(s): t[0] += s
            with self.assertRaisesRegex(RuntimeError, 'puppet.cargo still pending; mod not ticking\\?'):
                rk.send_command(folder, 'puppet.cargo', 'new\n', wait=0.3, poll=0.1,
                                alive=lambda: True, sleep=tick, clock=lambda: t[0])
            # Dead copy: raises NotRunning immediately without sleeping.
            sleeps = []
            with self.assertRaises(rk.NotRunning):
                rk.send_command(folder, 'puppet.cargo', 'new\n', wait=10.0, poll=0.1,
                                alive=lambda: False, sleep=sleeps.append, clock=lambda: 0.0)
            self.assertEqual(sleeps, [])


class BuildSkipHash(unittest.TestCase):
    """module_sources_hash and cached_build skip make when sources + DLL match, rebuild on any relevant change."""
    def make_mod(self, root):
        mod = Path(root) / 'mod'; core = Path(root) / 'core'
        mod.mkdir(parents=True); core.mkdir(parents=True)
        (mod / 'Makefile').write_text(
            'HOTLOAD_SPAWN_SRC = spawners.cpp \\\n  spawnreg.cpp\n'
            'BOSSFRONT_SRC := bossapi.cpp\n'
            'MODFEAT_SRC = modfeat.cpp $(HOTLOAD_SPAWN_SRC)\n'
            'MODFEAT_SRC += $(BOSSFRONT_SRC)\n'
        )
        (core / 'shared.h').write_text('#define SHARED_VER 1\n')
        (mod / 'spawners.h').write_text('#pragma once\n')
        (mod / 'modfeat.cpp').write_text('#include "../core/shared.h"\n#include "spawners.h"\n')
        (mod / 'spawners.cpp').write_text('int spawners() { return 1; }\n')
        (mod / 'spawnreg.cpp').write_text('int spawnreg() { return 1; }\n')
        (mod / 'bossapi.cpp').write_text('int bossapi() { return 1; }\n')
        (mod / 'mod.cpp').write_text('int resident() { return 1; }\n')
        (mod / 'spawners_test.cpp').write_text('int main() { return 0; }\n')
        return mod, core

    def _check_hash_sensitivity(self):
        with tempfile.TemporaryDirectory() as d:
            mod, core = self.make_mod(d)
            base = rk.module_sources_hash(mod)
            # Unrelated resident/test .cpp edits do NOT invalidate modfeat.dll.
            (mod / 'mod.cpp').write_text('int resident() { return 99; }\n')
            (mod / 'spawners_test.cpp').write_text('int main() { return 99; }\n')
            self.assertEqual(rk.module_sources_hash(mod), base)
            # Every relevant file DOES invalidate modfeat.dll.
            for target, new_text in (
                (mod / 'modfeat.cpp', '#include "../core/shared.h"\nint v = 2;\n'),
                (mod / 'spawners.cpp', 'int spawners() { return 2; }\n'),
                (mod / 'bossapi.cpp', 'int bossapi() { return 2; }\n'),
                (mod / 'spawners.h', '#pragma once\n// edited\n'),
                (core / 'shared.h', '#define SHARED_VER 2\n'),
                (mod / 'Makefile', (mod / 'Makefile').read_text() + '\n# flag change\n'),
            ):
                orig = target.read_text()
                try:
                    target.write_text(new_text)
                    self.assertNotEqual(rk.module_sources_hash(mod), base, target.name)
                finally:
                    target.write_text(orig)
                self.assertEqual(rk.module_sources_hash(mod), base)

    def test_hash_tracks_modfeat_sources_headers_includes_and_makefile(self):
        self._check_hash_sensitivity()

    def test_fallback_when_makefile_uses_dynamic_expressions(self):
        with tempfile.TemporaryDirectory() as d:
            mod, _ = self.make_mod(d)
            (mod / 'Makefile').write_text('MODFEAT_SRC = $(wildcard *.cpp)\n')
            h1 = rk.module_sources_hash(mod)
            (mod / 'mod.cpp').write_text('int resident() { return 7; }\n')
            self.assertNotEqual(rk.module_sources_hash(mod), h1)

    def test_mutant_ignoring_headers_is_caught(self):
        real = rk.module_sources
        def no_headers(mod_src):
            files, missing = real(mod_src)
            return [p for p in files if p.suffix.lower() not in {'.h', '.hpp'}], missing
        with patch.object(rk, 'module_sources', no_headers):
            expect_mutant_caught(self, self._check_hash_sensitivity)

    def _check_cache_rules(self):
        with tempfile.TemporaryDirectory() as d:
            mod, _ = self.make_mod(d)
            dll = mod / 'build' / 'modfeat.dll'
            dll.parent.mkdir(parents=True)
            dll.write_bytes(b'MZ-v1')
            h1 = rk.module_sources_hash(mod)
            self.assertIsNone(rk.cached_build(mod, dll, h1))
            rk.save_build_stamp(mod, h1, rk.file_sha256(dll), 'k20261126-130000')
            self.assertEqual(rk.cached_build(mod, dll, h1), 'k20261126-130000')
            # Source edit invalidates cache.
            (mod / 'spawners.cpp').write_text('int spawners() { return 2; }\n')
            self.assertIsNone(rk.cached_build(mod, dll, rk.module_sources_hash(mod)))
            (mod / 'spawners.cpp').write_text('int spawners() { return 1; }\n')
            self.assertEqual(rk.cached_build(mod, dll, h1), 'k20261126-130000')
            # External DLL modification invalidates cache.
            dll.write_bytes(b'MZ-external')
            self.assertIsNone(rk.cached_build(mod, dll, h1))
            dll.write_bytes(b'MZ-v1')
            # DSKIT_REBUILD=1 forces rebuild.
            with patch.dict(os.environ, {'DSKIT_REBUILD': '1'}):
                self.assertIsNone(rk.cached_build(mod, dll, h1))
            # Missing DLL invalidates cache.
            dll.unlink()
            self.assertIsNone(rk.cached_build(mod, dll, h1))

    def test_cached_build_rules(self):
        self._check_cache_rules()

    def test_mutant_ignoring_source_hash_is_caught(self):
        def bad_cache(mod_src, dll, src_hash):
            st = rk.load_build_stamp(mod_src)
            return st['build'] if st and Path(dll).is_file() else None
        with patch.object(rk, 'cached_build', bad_cache):
            expect_mutant_caught(self, self._check_cache_rules)

    def test_mutant_ignoring_dll_hash_is_caught(self):
        def bad_cache(mod_src, dll, src_hash):
            if os.environ.get('DSKIT_REBUILD') == '1' or not Path(dll).is_file(): return None
            st = rk.load_build_stamp(mod_src)
            return st['build'] if st and st.get('sources_sha256') == src_hash else None
        with patch.object(rk, 'cached_build', bad_cache):
            expect_mutant_caught(self, self._check_cache_rules)


class StampBuild(unittest.TestCase):
    PH = rk.PLACEHOLDER.encode()

    def test_every_whole_copy_is_replaced_same_length(self):
        data = b'MZ\0\0' + self.PH + b'\0ver build ' + self.PH + b'\0tail'
        out = rk.stamp_build(data, 'k20261126-230501')
        self.assertEqual(len(out), len(data)); self.assertNotIn(self.PH, out); self.assertEqual(out.count(b'k20261126-230501'), 2)
        self.assertEqual(len(rk.PLACEHOLDER), len(rk.build_text()))

    def test_unsafe_dlls_are_not_stamped(self):
        self.assertIsNone(rk.stamp_build(b'MZ dev build', 'k20261126-230501'))                       # no placeholder
        self.assertIsNone(rk.stamp_build(b'MZ' + self.PH + b'..' + self.PH[4:8] + b'..', 'k20261126-230501'))   # a piece elsewhere
        self.assertIsNone(rk.stamp_build(b'MZ' + self.PH, 'k1'))                                       # another length

    def test_faults_read_from_the_offset_of_this_runs_log(self):
        with tempfile.TemporaryDirectory() as d:
            log = rk.crash_log(d, '5-01')
            self.assertEqual((rk.crash_size(d, '5-01'), rk.faults(d, '5-01')), (0, 0))   # no log yet
            log.write_bytes('CRASH_RECORD v1\nHANG 15 s\n'.encode('utf-16-le'))
            off = rk.crash_size(d, '5-01')
            self.assertEqual(rk.faults(d, '5-01'), 1); self.assertEqual(rk.faults(d, '5-01', off), 0)
            with open(log, 'ab') as f: f.write('CRASH access\nCRASH_MODULE x\n'.encode('utf-16-le'))
            self.assertEqual(rk.faults(d, '5-01', off), 1)
            self.assertEqual(rk.faults(d, '5-01', off + 1), 1)   # an odd offset is taken back to a character
            log.write_bytes('CRASH again\n'.encode('utf-16-le'))
            self.assertEqual(rk.faults(d, '5-01', 10 ** 6), 1)   # a log that shrank is read whole


class AliveCheck(unittest.TestCase):
    def test_prefers_winproc_and_falls_back_to_bridge(self):
        import winproc, redirect_support
        with patch.object(winproc, 'running', return_value=True) as wp, \
                patch.object(redirect_support.Bridge, 'status') as br:
            self.assertTrue(rk.check_alive(Path('/r.json'), 123))
            wp.assert_called_once_with(123); br.assert_not_called()
        with patch.object(winproc, 'running', return_value=False), \
                patch.object(redirect_support.Bridge, 'status') as br:
            self.assertFalse(rk.check_alive(Path('/r.json'), 123))
            br.assert_not_called()
        with patch.object(winproc, 'running', return_value=None), \
                patch.object(redirect_support.Bridge, 'status', return_value={'ok': True, 'alive': True}) as br:
            self.assertTrue(rk.check_alive(Path('/r.json'), 123))
            br.assert_called_once_with(Path('/r.json'))
        with patch.object(winproc, 'running', return_value=None), \
                patch.object(redirect_support.Bridge, 'status', return_value=None):
            self.assertFalse(rk.check_alive(Path('/r.json'), 123))


class EndToEnd(unittest.TestCase):
    """Full reload.main() against a fake running/dead/crashing copy: zero ds.py launches, 1 alive check at end,
    build skipped on unchanged sources, every refusal and failure message preserved."""
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.lab = self.root / 'lab'
        self.mod_folder = self.lab / 's0' / 'redirect-data' / 'mod'
        self.mod_folder.mkdir(parents=True)
        self.notes = self.root / 'notes'
        self.ev = Path(str(self.notes) + '-live'); self.ev.mkdir(parents=True)
        self.work = self.root / 'work'
        self.mod_src = self.work / 'mod'; self.mod_src.mkdir(parents=True)
        (self.mod_src / 'Makefile').write_text('MODFEAT_SRC = modfeat.cpp spawners.cpp\n')
        (self.mod_src / 'modfeat.cpp').write_text('int feat() { return 1; }\n')
        (self.mod_src / 'spawners.cpp').write_text('int spawn() { return 1; }\n')
        self.pid, self.created = 5120, 0x01dc5f0e1a2b3c4d
        self.stamp = f'{self.pid}-{self.created:016x}'
        self.rf = self.ev / 'run-t1.json'
        self.rf.write_text(json.dumps({'pid': self.pid, 'created': self.created}))
        self.log = self.mod_folder / f'mod-{self.stamp}.log'
        self.log.write_bytes(b'BOOT line\n' * 500)
        self.kitenv = types.SimpleNamespace(N=str(self.notes), DS=str(DS), TOOLS=str(KIT), W=str(self.work))
        self.builds = []
        self.alive_calls = 0
        self.is_up = True
        self.gen = 0
        self.next_build_id = 0
        self.written_cmds = []
        self.mod_behavior = 'ok'   # 'ok' | 'refuse' | 'silent' | 'die_after_consume' | 'die_after_ok' | 'crash_after_ok'
        self.make_fail = False

    def tearDown(self):
        self.tmp.cleanup()

    def _fake_make(self, mod_src, build):
        self.builds.append(build)
        if self.make_fail:
            return subprocess.CompletedProcess(['make'], 2, '', 'error: syntax error in spawners.cpp')
        dll = Path(mod_src) / 'build' / 'modfeat.dll'
        dll.parent.mkdir(parents=True, exist_ok=True)
        dll.write_bytes(f'MZ-DLL-{build}'.encode('utf-8'))
        return subprocess.CompletedProcess(['make'], 0, 'built\n', '')

    def _fake_alive(self, rf, pid):
        self.alive_calls += 1
        return self.is_up

    def _fake_build_text(self, now=None):
        self.next_build_id += 1
        return f'k20261126-13000{self.next_build_id}'

    def _service_game(self, cmd_path):
        """Simulate the game consuming puppet.cargo and logging its answer."""
        if not self.is_up or self.mod_behavior == 'silent' or not cmd_path.exists():
            return
        body = cmd_path.read_text()
        self.written_cmds.append(body)
        parts = body.strip().split()
        # Extract build from staged DLL bytes (just as the real mod reads MODFEAT_BUILD from the DLL).
        dll_path = self.mod_folder / parts[1]
        raw = dll_path.read_bytes().decode('utf-8', 'replace') if dll_path.exists() else ''
        embedded_build = raw.split('MZ-DLL-', 1)[1] if 'MZ-DLL-' in raw else 'unknown'
        cmd_path.unlink()
        if self.mod_behavior == 'die_after_consume':
            self.is_up = False
            return
        if self.mod_behavior == 'refuse':
            with open(self.log, 'ab') as f:
                f.write(b'FEAT reload failed: stage-failed: bad ABI (phase running)\n')
            return
        self.gen += 1
        with open(self.log, 'ab') as f:
            f.write(f'FEAT reloaded generation {self.gen} {parts[1]} (labfeat build {embedded_build}) in 64 ms\n'.encode('utf-8'))
        if self.mod_behavior == 'die_after_ok':
            self.is_up = False
        elif self.mod_behavior == 'crash_after_ok':
            crash_log = self.lab / 's0' / 'redirect-data' / f'crash-{self.stamp}.log'
            crash_log.write_bytes('CRASH access violation\n'.encode('utf-16-le'))
        elif self.mod_behavior == 'crash_after_ok_append':
            with open(self.lab / 's0' / 'redirect-data' / f'crash-{self.stamp}.log', 'ab') as f:
                f.write('CRASH access violation\n'.encode('utf-16-le'))

    def run_main(self, argv):
        real_send = rk.send_command
        def hooked_send(*a, **kw):
            p = real_send(*a, **kw)
            self._service_game(p)
            return p
        def forbid_subprocess(*a, **kw):
            raise AssertionError(f'unexpected subprocess.run: {a[0]}')
        out, err = io.StringIO(), io.StringIO()
        with patch.dict(sys.modules, kitenv=self.kitenv), \
                patch.object(rk, 'LAB', self.lab), \
                patch.object(rk, 'run_make', self._fake_make), \
                patch.object(rk, 'check_alive', self._fake_alive), \
                patch.object(rk, 'build_text', self._fake_build_text), \
                patch.object(rk, 'send_command', hooked_send), \
                patch.object(rk, 'DEAD_CHECK', 0.05), \
                patch.object(rk, 'POLL', 0.01), \
                patch.object(rk.subprocess, 'run', forbid_subprocess), \
                patch('sys.stdout', out), patch('sys.stderr', err):
            code = rk.main(argv)
        return code, out.getvalue(), err.getvalue()

    def check_happy_path(self):
        PH = rk.PLACEHOLDER
        # 1st reload: builds with the fixed placeholder text, the staged copy carries a fresh one; 1 alive check at end.
        code, out, err = self.run_main(['0', 't1'])
        self.assertEqual(code, 0, err)
        self.assertIn('RELOADED FEAT reloaded generation 1', out)
        self.assertEqual(self.builds, [PH])
        self.assertEqual(self.alive_calls, 1)
        self.assertEqual(self.written_cmds[-1], f'reload modfeat-k20261126-130001.dll {self.stamp}\n')
        self.assertIn('(labfeat build k20261126-130001)', out)
        self.assertFalse((self.mod_folder / 'modfeat-k20261126-130001.dll').exists())   # cleaned up
        self.assertEqual((self.mod_src / 'build' / 'modfeat.dll').read_bytes(), f'MZ-DLL-{PH}'.encode())   # the checkout's DLL keeps it

        # 2nd reload with unchanged sources: build SKIPPED, yet a fresh build text is stamped and verified.
        self.alive_calls = 0
        code, out, err = self.run_main(['0', 't1'])
        self.assertEqual(code, 0, err)
        self.assertIn('(unchanged)', out); self.assertIn('build k20261126-130002', out)
        self.assertEqual(self.builds, [PH])   # no new make!
        self.assertEqual(self.alive_calls, 1)

        # 3rd reload after editing a module source: make again, with the SAME flag (the object cache keeps the rest).
        (self.mod_src / 'spawners.cpp').write_text('int spawn() { return 2; }\n')
        self.alive_calls = 0
        code, out, err = self.run_main(['0', 't1'])
        self.assertEqual(code, 0, err)
        self.assertEqual(self.builds, [PH, PH]); self.assertIn('build k20261126-130003', out)
        self.assertEqual(self.alive_calls, 1)

        records = [json.loads(l) for l in (self.ev / 'reload-t1-s0.jsonl').read_text().splitlines()]
        self.assertEqual([r['build_skipped'] for r in records], [False, True, False])
        self.assertEqual([r['build'] for r in records], ['k20261126-130001', 'k20261126-130002', 'k20261126-130003'])
        self.assertTrue(all(r['verdict'] == 'ok' and r['alive'] and r['faults'] == 0 for r in records))
        for r in records:   # per-step timings for the next live run
            self.assertTrue({'start', 'hash', 'stage', 'send', 'answer', 'alive', 'faults', 'total'} <= set(r['steps']), r['steps'])
        self.assertIn('make', records[0]['steps']); self.assertNotIn('make', records[1]['steps'])
        self.assertIn('answer ', out)

    def test_happy_path_skips_unchanged_build_uses_no_ds_py_and_one_alive_check(self):
        self.check_happy_path()

    def test_mutant_fresh_text_in_the_flag_is_caught(self):
        real = self._fake_make   # mutant: every make gets a fresh text in its flag (every object misses the cache)
        self._fake_make = lambda mod_src, build: real(mod_src, rk.build_text() if build == rk.PLACEHOLDER else build)
        expect_mutant_caught(self, self.check_happy_path)

    def test_a_module_that_loses_the_placeholder_builds_the_old_way(self):
        def make_without_placeholder(mod_src, build):   # a Makefile that ignores MODFEAT_BUILD
            self.builds.append(build)
            dll = Path(mod_src) / 'build' / 'modfeat.dll'; dll.parent.mkdir(parents=True, exist_ok=True)
            dll.write_bytes(b'MZ-DLL-' + (b'dev' if build == rk.PLACEHOLDER else build.encode()))
            return subprocess.CompletedProcess(['make'], 0, '', '')
        self._fake_make = make_without_placeholder
        code, out, err = self.run_main(['0', 't1'])
        self.assertEqual(code, 0, err)
        self.assertEqual(self.builds, [rk.PLACEHOLDER, 'k20261126-130001'])
        rec = json.loads((self.ev / 'reload-t1-s0.jsonl').read_text().splitlines()[-1])
        self.assertTrue(rec['steps'].get('placeholder_refused')); self.assertEqual(rec['build'], 'k20261126-130001')

    def test_no_build_stamps_a_placeholder_dll(self):
        dll = self.mod_src / 'build' / 'modfeat.dll'; dll.parent.mkdir(parents=True)
        dll.write_bytes(f'MZ-DLL-{rk.PLACEHOLDER}'.encode())
        code, out, err = self.run_main(['0', 't1', '--no-build'])
        self.assertEqual(code, 0, err); self.assertEqual(self.builds, [])
        self.assertIn('build k20261126-130001', out)

    def test_old_and_other_crash_records_do_not_count(self):
        data = self.lab / 's0' / 'redirect-data'
        (data / f'crash-{self.stamp}.log').write_bytes('CRASH_RECORD v1\nHANG main thread 15 s\n'.encode('utf-16-le'))
        (data / 'crash-999-01dc000000000000.log').write_bytes('CRASH access violation\n'.encode('utf-16-le'))   # another run, just written
        code, out, err = self.run_main(['0', 't1'])
        self.assertEqual(code, 0, err)
        self.mod_behavior = 'crash_after_ok_append'
        code, out, err = self.run_main(['0', 't1'])
        self.assertEqual(code, 1); self.assertIn('1 new CRASH/HANG record(s)', err)

    def test_mutant_scanning_every_crash_log_is_caught(self):
        def every_log(mod_data, stamp, offset=0):   # the old scan: every crash log written lately, whole
            return sum(len(rk.FAULT.findall(p.read_bytes().decode('utf-16-le', 'replace'))) for p in Path(mod_data).glob('crash-*.log'))
        with patch.object(rk, 'faults', every_log):
            expect_mutant_caught(self, self.test_old_and_other_crash_records_do_not_count)

    def test_refusal_missing_run_file(self):
        code, _, err = self.run_main(['0', 'nosuch'])
        self.assertEqual(code, 2)
        self.assertIn('reload: no run-nosuch.json: no copy launched as slot 0 tag nosuch', err)
        self.assertEqual(self.alive_calls, 0)

    def test_refusal_dead_copy_cleans_up_and_checks_alive_once(self):
        self.is_up = False
        code, _, err = self.run_main(['0', 't1', '--timeout', '1'])
        self.assertEqual(code, 2)
        self.assertIn('reload: the copy of run-t1.json is not running', err)
        self.assertEqual(self.alive_calls, 1)
        self.assertFalse((self.mod_folder / 'puppet.cargo').exists())
        self.assertEqual(list(self.mod_folder.glob('modfeat-*.dll')), [])

    def test_refusal_dead_copy_with_stale_pending_command(self):
        self.is_up = False
        (self.mod_folder / 'puppet.cargo').write_text('stale\n')
        code, _, err = self.run_main(['0', 't1'])
        self.assertEqual(code, 2)
        self.assertIn('reload: the copy of run-t1.json is not running', err)
        self.assertEqual(self.alive_calls, 1)
        self.assertEqual(list(self.mod_folder.glob('modfeat-*.dll')), [])

    def test_refusal_no_build_without_dll(self):
        code, _, err = self.run_main(['0', 't1', '--no-build'])
        self.assertEqual(code, 2)
        self.assertIn('reload: no ', err)

    def test_failure_build_failed_clears_stamp(self):
        code, _, _ = self.run_main(['0', 't1'])
        self.assertEqual(code, 0)
        self.assertTrue(rk.stamp_path(self.mod_src).exists())
        (self.mod_src / 'spawners.cpp').write_text('broken\n')
        self.make_fail = True
        code, _, err = self.run_main(['0', 't1'])
        self.assertEqual(code, 1)
        self.assertIn('reload: build failed', err)
        self.assertIn('syntax error', err)
        self.assertFalse(rk.stamp_path(self.mod_src).exists())

    def test_failure_pending_command_on_running_copy(self):
        (self.mod_folder / 'puppet.cargo').write_text('stuck\n')
        with patch.object(rk, 'CMD_WAIT', 0.02):
            real_send = rk.send_command
            def fast_send(folder, name, body, **kw):
                kw['wait'] = 0.02; kw['poll'] = 0.01
                return real_send(folder, name, body, **kw)
            with patch.object(rk, 'send_command', fast_send):
                out, err = io.StringIO(), io.StringIO()
                with patch.dict(sys.modules, kitenv=self.kitenv), \
                        patch.object(rk, 'LAB', self.lab), \
                        patch.object(rk, 'run_make', self._fake_make), \
                        patch.object(rk, 'check_alive', self._fake_alive), \
                        patch.object(rk, 'build_text', self._fake_build_text), \
                        patch('sys.stdout', out), patch('sys.stderr', err):
                    code = rk.main(['0', 't1'])
        self.assertEqual(code, 1)
        self.assertIn('reload: command not sent: puppet.cargo still pending; mod not ticking?', err.getvalue())
        self.assertEqual(list(self.mod_folder.glob('modfeat-*.dll')), [])

    def test_failure_mod_refusal_timeout_death_and_crash(self):
        self.mod_behavior = 'refuse'
        code, _, err = self.run_main(['0', 't1'])
        self.assertEqual(code, 1); self.assertIn('RELOAD FAILED: FEAT reload failed: stage-failed', err)
        self.assertEqual(self.alive_calls, 1)

        self.mod_behavior = 'silent'; self.alive_calls = 0
        code, _, err = self.run_main(['0', 't1', '--timeout', '0.03'])
        self.assertEqual(code, 1); self.assertIn('no FEAT answer within 0.03 s', err)
        (self.mod_folder / 'puppet.cargo').unlink(missing_ok=True)

        self.mod_behavior = 'die_after_consume'; self.is_up = True; self.alive_calls = 0
        code, _, err = self.run_main(['0', 't1', '--timeout', '0.03'])
        self.assertEqual(code, 1); self.assertIn('the game is not running any more', err)
        self.assertEqual(self.alive_calls, 1)

        self.mod_behavior = 'die_after_ok'; self.is_up = True; self.alive_calls = 0
        code, _, err = self.run_main(['0', 't1'])
        self.assertEqual(code, 1); self.assertIn('the game is not running any more', err)
        self.assertEqual(self.alive_calls, 1)

        self.mod_behavior = 'crash_after_ok'; self.is_up = True; self.alive_calls = 0
        code, _, err = self.run_main(['0', 't1'])
        self.assertEqual(code, 1); self.assertIn('1 new CRASH/HANG record(s)', err)
        self.assertEqual(self.alive_calls, 1)

    def test_mutant_skipping_end_alive_check_is_caught(self):
        def check():
            self.mod_behavior = 'die_after_ok'; self.is_up = True; self.alive_calls = 0
            code, _, err = self.run_main(['0', 't1'])
            self.assertEqual(code, 1); self.assertIn('the game is not running any more', err)
        with patch.object(self, '_fake_alive', lambda rf, pid: True):
            expect_mutant_caught(self, check)

    def test_mutant_skipping_fault_check_is_caught(self):
        def check():
            self.mod_behavior = 'crash_after_ok'; self.is_up = True; self.alive_calls = 0
            code, _, err = self.run_main(['0', 't1'])
            self.assertEqual(code, 1); self.assertIn('new CRASH/HANG record(s)', err)
        with patch.object(rk, 'faults', lambda *a, **kw: 0):
            expect_mutant_caught(self, check)

    def test_mutant_extra_alive_check_before_reload_is_caught(self):
        def check():
            self.alive_calls = 0
            code, _, err = self.run_main(['0', 't1'])
            self.assertEqual(code, 0, err)
            self.assertEqual(self.alive_calls, 1)
        real_send = rk.send_command
        def precheck_send(*a, **kw):
            self._fake_alive(self.rf, self.pid)   # mutant: an extra alive check before sending
            return real_send(*a, **kw)
        with patch.object(rk, 'send_command', precheck_send):
            expect_mutant_caught(self, check)


if __name__ == '__main__':
    unittest.main()
