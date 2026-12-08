"""Game-free checks of how the kit asks Windows about a game process (a flake once read as "both copies dead,
WinError 31"). A stop or liveness question about a process that already exited is a clean answer, a failed WSL
interop call is retried and never read as "gone", a refusal is not retried, and a really dead game stays dead."""
import ctypes
import ctypes.wintypes as w
import json
import subprocess
import sys
import types
import unittest
from pathlib import Path
from unittest import mock

import testenv  # noqa: F401  (first: the settings the tests run under)
HERE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(HERE)); sys.path.insert(0, str(HERE.parents[1] / 'redirect')); sys.path.insert(0, str(HERE / 'live'))
import dsconfig
import windows_runner as wr
import redirect_support as support
import winproc
import detectors

ERROR_GEN_FAILURE = 31


class FakeKernel:
    """kernel32 as windows_runner uses it, over a table pid -> process. Like Windows: an exited process whose object
    is still held open opens and has its creation time, but QueryFullProcessImageNameW fails with ERROR_GEN_FAILURE;
    a pid with no object fails OpenProcess with ERROR_INVALID_PARAMETER."""
    def __init__(self, **procs):
        self.procs = {int(pid[1:]): dict(p) for pid, p in procs.items()}; self.error = 0; self.terminated = []

    def _fail(self, code): self.error = code; return 0

    def OpenProcess(self, access, inherit, pid):
        return pid if pid in self.procs else self._fail(wr.ERROR_INVALID_PARAMETER)

    def CloseHandle(self, h): return 1

    def GetProcessTimes(self, h, created, ended, system, user):
        t = self.procs[h]['created']; created._obj.dwHighDateTime, created._obj.dwLowDateTime = t >> 32, t & 0xffffffff
        return 1

    def QueryFullProcessImageNameW(self, h, flags, image, size):
        if self.procs[h].get('exited'): return self._fail(ERROR_GEN_FAILURE)
        image.value = self.procs[h]['image']; return 1

    def WaitForSingleObject(self, h, ms):
        if not self.procs[h].get('exited') and self.procs[h].get('dies_on_terminate') and h in self.terminated: self.procs[h]['exited'] = True
        return wr.WAIT_OBJECT_0 if self.procs[h].get('exited') else 0x102

    def TerminateProcess(self, h, code):
        self.terminated.append(h); self.procs[h].setdefault('dies_on_terminate', True); return 1

    def GetExitCodeProcess(self, h, code):
        code._obj.value = self.procs[h].get('code', 259); return 1


GAME = {'created': 0x01dd78aa97823c5e, 'image': dsconfig.COPIES_WIN + '\\s0\\ds.exe'}


class FakeWinError(OSError):
    def __init__(self, code=None): super().__init__(f'[WinError {code}]'); self.winerror = code


def windows(k):
    """ctypes on Linux has no WinError or get_last_error: give the helper the fake kernel's."""
    return mock.patch.multiple(ctypes, create=True, get_last_error=lambda: k.error, WinError=FakeWinError)


@unittest.skipUnless(hasattr(wr, 'status'), 'redirect/windows_runner.py predates the idempotent stop/status helper (needed by redirect_support.Bridge)')
class Helper(unittest.TestCase):
    def ask(self, mode, k, pid=59912, **change):
        with windows(k): return (wr.stop if mode == 'stop' else wr.status)(k, dict(GAME, pid=pid, **change))

    def test_running_game_is_terminated_and_then_reported_exited(self):
        k = FakeKernel(p59912=GAME)
        self.assertEqual(self.ask('status', k), {'ok': True, 'alive': True, 'state': 'running'})
        self.assertEqual(self.ask('stop', k), {'ok': True, 'stopped': 'terminated'}); self.assertEqual(k.terminated, [59912])
        self.assertEqual(self.ask('status', k)['state'], 'exited')

    def test_exited_process_still_held_open_is_already_exited_not_winerror_31(self):
        k = FakeKernel(p59912=dict(GAME, exited=True, code=0))
        self.assertEqual(self.ask('stop', k), {'ok': True, 'stopped': 'already exited', 'exit_code': 0})
        self.assertEqual(self.ask('status', k), {'ok': True, 'alive': False, 'state': 'exited', 'exit_code': 0})
        self.assertEqual(k.terminated, [])

    def test_mutant_without_the_exit_check_raises_the_old_winerror_31(self):
        k = FakeKernel(p59912=dict(GAME, exited=True))
        with mock.patch.object(wr, 'exited', return_value=False):
            with self.assertRaises(OSError) as e: self.ask('stop', k)
        self.assertEqual(e.exception.winerror, ERROR_GEN_FAILURE)

    def test_pid_gone_or_reused_is_never_killed(self):
        k = FakeKernel(p59912=dict(GAME, created=GAME['created'] + 1))   # another process now has the pid
        self.assertEqual(self.ask('stop', k)['stopped'], 'already exited (pid reused by another process)')
        self.assertEqual(self.ask('stop', FakeKernel(), pid=4242)['stopped'], 'already exited (pid not found)')
        self.assertFalse(self.ask('status', k)['alive']); self.assertEqual(k.terminated, [])

    def test_same_creation_time_other_image_is_refused(self):
        k = FakeKernel(p59912=dict(GAME, image='C:\\other.exe'))
        with self.assertRaisesRegex(wr.Refused, 'identity mismatch'): self.ask('stop', k)
        self.assertEqual(k.terminated, [])

    def test_a_game_that_does_not_exit_is_refused(self):
        k = FakeKernel(p59912=dict(GAME, dies_on_terminate=False))
        with self.assertRaisesRegex(wr.Refused, 'did not exit'): self.ask('stop', k)


def done(stdout='', returncode=0, stderr=''): return types.SimpleNamespace(stdout=stdout, returncode=returncode, stderr=stderr)


class BridgeRetries(unittest.TestCase):
    def setUp(self):
        self.bridge = support.Bridge(); self.bridge.retry_delays = (0, 0, 0)
        p = mock.patch.object(support, 'win', side_effect=lambda path: 'c:\\fixture\\' + Path(path).name); p.start(); self.addCleanup(p.stop)

    def test_interop_failures_are_retried_until_the_helper_answers(self):
        answers = [OSError(5, 'Input/output error'), done('', 1, '<3>WSL ERROR: UtilAcceptVsock'), subprocess.TimeoutExpired('x', 30),
                   done('{"ok": true, "stopped": "already exited", "exit_code": 0}\n')]
        with mock.patch.object(support.subprocess, 'run', side_effect=answers) as run:
            self.assertEqual(self.bridge.stop('run.json')['stopped'], 'already exited')
        self.assertEqual(run.call_count, 4)

    def test_a_refusal_is_not_retried(self):
        with mock.patch.object(support.subprocess, 'run', return_value=done('{"ok": false, "refused": "PID identity mismatch; refusing kill"}', 2)) as run:
            with self.assertRaisesRegex(ValueError, 'stop refused: PID identity mismatch'): self.bridge.stop('run.json')
        self.assertEqual(run.call_count, 1)

    def test_a_helper_that_never_runs_fails_the_stop_and_leaves_liveness_unknown(self):
        with mock.patch.object(support.subprocess, 'run', side_effect=OSError(5, 'Input/output error')) as run:
            with self.assertRaisesRegex(ValueError, 'stop refused: .*Input/output error'): self.bridge.stop('run.json')
            self.assertIsNone(self.bridge.status('run.json'))
        self.assertEqual(run.call_count, 8)

    def test_status_reports_the_helper_answer(self):
        with mock.patch.object(support.subprocess, 'run', return_value=done(json.dumps({'ok': True, 'alive': False, 'state': 'exited'}))):
            self.assertEqual(self.bridge.status('run.json')['state'], 'exited')


class Tasklist(unittest.TestCase):
    ROW = '"ds.exe","59912","Console","1","3,456,789 K"\n'
    NONE = 'INFO: No tasks are running which match the specified criteria.\n'

    def running(self, *answers):
        run = mock.Mock(side_effect=list(answers)); sleep = mock.Mock()
        return winproc.running(59912, run=run, sleep=sleep), run.call_count

    def test_answers_from_windows(self):
        self.assertEqual(self.running(done(self.ROW)), (True, 1))
        self.assertEqual(self.running(done(self.NONE)), (False, 1))
        self.assertEqual(self.running(done('"ds.exe","599120","Console","1","1 K"\n')), (False, 1))
        self.assertEqual(self.running(done('"notepad.exe","59912","Console","1","1 K"\n')), (False, 1))

    def test_failed_interop_is_retried_and_never_reads_as_gone(self):
        self.assertEqual(self.running(OSError(5, 'Input/output error'), done('', 1), done(''), done(self.ROW)), (True, 4))
        self.assertEqual(self.running(*[done('', 1)] * 5), (None, 5))

    def test_mutant_reading_a_failed_tasklist_as_empty_says_dead(self):
        # The old ds.py alive(): 'ds.exe' in stdout. A failed interop call printed nothing, so the game read as dead.
        old = lambda r: 'ds.exe' in r.stdout
        self.assertFalse(old(done('', 1)))
        self.assertIsNone(self.running(*[done('', 1)] * 5)[0])


class LiveDetector(unittest.TestCase):
    LISTED = 'Image Name:   ds.exe\nPID:          7\nStatus:       Running\n'
    HUNG = 'Image Name:   ds.exe\nPID:          7\nStatus:       Not Responding\n'
    NONE = 'INFO: No tasks are running which match the specified criteria.\n'

    def test_unknown_tasklist_is_no_finding_but_gone_and_hung_still_are(self):
        d = detectors.Detector(0)
        self.assertIsNone(d.poll(None, 7, '', ''))
        self.assertEqual(d.poll(self.NONE, 7, '', '')['kind'], 'exit')
        d = detectors.Detector(0, hang_polls=2)
        self.assertIsNone(d.poll(self.HUNG, 7, '', '')); self.assertIsNone(d.poll(None, 7, '', ''))
        self.assertEqual(d.poll(self.HUNG, 7, '', '')['kind'], 'hang')
        self.assertIsNone(detectors.Detector(0).poll(self.LISTED, 7, '', ''))


class TestCopyGames(unittest.TestCase):
    """Only a ds.exe inside the copies' folder blocks a deploy; the real game does not."""
    REAL = r'C:\Program Files (x86)\Steam\steamapps\common\DEATH STRANDING DIRECTORS CUT\ds.exe'
    S0 = dsconfig.COPIES_WIN + '\\s0\\ds.exe'

    def ask(self, out, code=0):
        return lambda argv, **kw: types.SimpleNamespace(returncode=code, stdout=out, stderr='')

    def test_the_path_filter(self):
        self.assertTrue(winproc.in_lab(self.S0)); self.assertTrue(winproc.in_lab(self.S0.lower().replace('\\', '/')))
        self.assertFalse(winproc.in_lab(self.REAL))
        self.assertFalse(winproc.in_lab(dsconfig.COPIES_WIN + '-old\\ds.exe'))   # a sibling folder is not the copies' folder
        self.assertFalse(winproc.in_lab('D:' + self.S0[2:]))
        self.assertTrue(winproc.in_lab(''))   # a path Windows would not give: unknown never passes
        self.assertTrue(winproc.in_lab(r'D:\x\s1\ds.exe', roots=(r'D:\x',)))

    def test_counts_only_test_copies(self):
        rows = f'4100|{self.REAL}\n4200|{self.S0}\n4300|\n'
        self.assertEqual(winproc.lab_ds_count(run=self.ask(rows)), 2)
        self.assertEqual(winproc.lab_ds_count(run=self.ask(f'4100|{self.REAL}\n')), 0)   # the real game alone: nothing blocks
        self.assertEqual(winproc.lab_ds_count(run=self.ask('')), 0)

    def test_a_failed_query_is_unknown_never_zero(self):
        self.assertIsNone(winproc.lab_ds_count(run=self.ask('', code=1), sleep=lambda s: None))
        self.assertIsNone(winproc.lab_ds_count(run=self.ask('garbage\n'), sleep=lambda s: None))
        def broken(argv, **kw): raise OSError('interop')
        self.assertIsNone(winproc.lab_ds_count(run=broken, sleep=lambda s: None))

    def test_mutant_counting_every_ds_exe_blocks_on_the_real_game(self):
        rows = f'4100|{self.REAL}\n'
        with mock.patch.object(winproc, 'in_lab', lambda path, roots=(): True):
            self.assertEqual(winproc.lab_ds_count(run=self.ask(rows)), 1)   # the old rule: refused by the real game
        self.assertEqual(winproc.lab_ds_count(run=self.ask(rows)), 0)

    def test_deploy_refuses_a_test_copy_but_not_the_real_game(self):
        import deploy
        host = types.SimpleNamespace(game_processes=lambda: [(4100, self.REAL)])
        deploy.refuse_if_running(host)
        host = types.SimpleNamespace(game_processes=lambda: [(4100, self.REAL), (4200, self.S0)])
        with self.assertRaisesRegex(RuntimeError, 'test copy'): deploy.refuse_if_running(host)
        with self.assertRaisesRegex(RuntimeError, 'cannot ask'): deploy.refuse_if_running(types.SimpleNamespace(game_processes=lambda: None))

    @unittest.skipUnless((HERE / 'kit' / 'dskit').is_file(), 'kit/dskit is ported separately')
    def test_dskit_asks_winproc_for_the_test_copy_count(self):
        text = (HERE / 'kit' / 'dskit').read_text()
        self.assertIn('winproc.py" labcount', text); self.assertNotIn("tasklist.exe /FI 'IMAGENAME eq ds.exe'", text)


@unittest.skipUnless((HERE / 'kit' / 'dskit').is_file(), 'kit/dskit is ported separately')
class DskitTags(unittest.TestCase):
    def test_a_used_tag_is_refused(self):
        import tempfile
        fn = subprocess.run(['sed', '-n', '/^used_tag()/,/^}/p', str(HERE / 'kit' / 'dskit')], capture_output=True, text=True).stdout
        self.assertIn('used_tag()', fn)
        with tempfile.TemporaryDirectory() as d:
            new = subprocess.run(['bash', '-c', fn + f'\nused_tag {d}/smoke-g1-x.json {d}/run-cg1.json'], capture_output=True, text=True)
            self.assertEqual(new.returncode, 0, new.stderr)
            Path(d, 'run-cg1.json').write_text('{}')
            used = subprocess.run(['bash', '-c', fn + f'\nused_tag {d}/smoke-g1-x.json {d}/run-cg1.json'], capture_output=True, text=True)
            self.assertEqual(used.returncode, 1); self.assertIn('pick a new tag', used.stderr)


if __name__ == '__main__':
    unittest.main()
