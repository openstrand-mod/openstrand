"""Game-free tests of the live harness (live/): verdict logic, the four detectors against fixture dialog texts and fake
process tables, the foreground gate, argument and path handling, a whole run against a fake host, and mutants that
blind one piece each (every mutant must make its assertion fail)."""
import contextlib
import json
import re
import sys
import tempfile
import types
import unittest
from pathlib import Path
from unittest import mock

import testenv  # noqa: F401  (first: the settings the tests run under)
HERE = Path(__file__).resolve().parents[1]
LIVE = HERE / 'live'
sys.path.insert(0, str(HERE)); sys.path.insert(0, str(LIVE))
import cli
import common
import detectors
import foreground
import instance
import liveenv
import runner
import scenarios
import verdict

FIXTURE = (Path(__file__).parent / 'fixtures' / 'crash-dialog.txt').read_text()
MODMAP = 'ds.exe 0x7ff7327e0000 0x8000000\nD3DCOMPILER_47.dll 0x7ffb8b1a0000 0x300000\nntdll.dll 0x7ffbc0000000 0x200000\n'
RUNNING = 'Image Name:   ds.exe\nPID:          4242\nStatus:       {status}\nWindow Title: DEATH STRANDING\n'
GONE = 'INFO: No tasks are running which match the specified criteria.\n'
NOTICE = "DIALOG 'Notice'\n  [Button] OK\n  [Static] You are offline.\n"


# --------------------------------------------------------------------------------------------------- fakes
class FakeHost:
    def __init__(self):
        self.t = 1000.0; self.status = 'Running'; self.alive = True; self.dialog = ''; self.hook = None
        self.fg = {'pid': 4242, 'image': 'ds.exe', 'title': 'DEATH STRANDING'}; self.cancelled = []; self.cancel_works = True
        self.leftover = {'ok': True, 'running': []}; self.calls = []
    def now(self): return self.t
    def sleep(self, s):
        self.t += s
        if self.hook: self.hook(self)
    def win_path(self, p): return 'C:\\fake\\' + Path(p).name
    def tasklist(self, pid): return RUNNING.format(status=self.status) if self.alive else GONE
    def game_processes(self): return ''
    def winpy(self, script, *args, timeout=60):
        self.calls.append((script, args))
        if script == 'dialog.py': return 0, self.dialog, ''
        if script == 'modmap.py': return 0, MODMAP, ''
        if script == 'stacks.py': return 0, 'tid 1 rip D3DCOMPILER_47.dll+a51e\n', ''
        return 0, 'ok', ''
    def foreground(self): return dict(self.fg)
    def cancel_firewall(self, images):
        self.cancelled.append(images)
        if self.cancel_works: self.fg = {'pid': 4242, 'image': 'ds.exe', 'title': ''}
        return {'cancelled': self.cancel_works, 'how': 'fake'}
    def leftover_copies(self): return dict(self.leftover)


class FakeCopy(instance.Copy):
    """The real Copy (log, tasklist, dialog, presence code) with only launch/stop replaced."""
    def launch(self):
        self.mod_dir.mkdir(parents=True, exist_ok=True)
        self.run_file.write_text(json.dumps({'pid': 4242, 'created': 7}))
        self.record = None
        (self.mod_dir / f'mod-{self.stamp()}.log').write_text('boot\nPOSE available x=1\n')
        return {'pid': 4242}
    def stop(self):
        self.detector.expected_exit = True; return {'ok': True}
    def append_log(self, line):
        p = self.modlog_path(); p.write_text(p.read_text() + line + '\n')


class FakeServices:
    def __init__(self, saves_ok=True, verify=(True, True)):
        self.saves_ok, self.verify = saves_ok, verify
    def snapshot(self, profile, path): Path(path).write_text('{}')
    def compare_saves(self, profile, baseline, settle):
        return {'ok': self.saves_ok, 'changes': [] if self.saves_ok else [{'root': 'x'}], 'settled_changes': []}
    def verify_slot(self, profile, env, slot): return self.verify[slot]


def make_args(**kw):
    a = dict(slots=[0], watch_s=10, mod=None, proxy=None, settle_s=0, allow_focus=False, env_map={}, mode='peer', partner=None, replay=None, steps=None)
    a.update(kw); return types.SimpleNamespace(**a)


def run_idle(host, services=None, args=None, tmp=None):
    tmp = Path(tmp or tempfile.mkdtemp())
    env = liveenv.Env('t1', 'sess', tmp / 'state', tmp / 'copies')
    return runner.execute(args or make_args(), env, host, common.load_profile(), scenarios.build()['idle'], services or FakeServices(), FakeCopy), env


# --------------------------------------------------------------------------------------------------- assertions reused by mutants
def assert_error_dialog_detected():
    c = detectors.crash_info(FIXTURE)
    assert len(c) == 1 and c[0]['address'] == 0x7FFB8B1CA51E, c
    assert detectors.crash_info(NOTICE) == []
    d = detectors.Detector(0)
    f = d.poll(RUNNING.format(status='Running'), 4242, FIXTURE, '')
    assert f and f['kind'] == 'crash', f

def assert_hang_detected():
    d = detectors.Detector(0)
    t = RUNNING.format(status='Not Responding')
    assert d.poll(t, 4242, '', '') is None          # one flash is tolerated
    f = d.poll(t, 4242, '', '')
    assert f and f['kind'] == 'hang', f

def assert_stall_detected():
    f = detectors.Detector(0).poll(RUNNING.format(status='Running'), 4242, '', "ok\nSTALL the game thread has held the mod for over 5 s in 'body'; the mod has stopped\n")
    assert f and f['kind'] == 'stall' and "'body'" in f['detail'], f

def assert_exit_detected():
    f = detectors.Detector(0).poll(GONE, 4242, '', '')
    assert f and f['kind'] == 'exit', f

def assert_verdict_blocks_failures():
    v = verdict.Verdict('s', 't'); v.check('a', True); v.saves_unchanged = True; v.slots_verify = {'s0': True, 's1': True}
    assert v.ok
    for kind in ('crash', 'hang', 'stall', 'exit'):
        w = verdict.Verdict('s', 't'); w.check('a', True); w.saves_unchanged = True; w.slots_verify = {'s0': True}
        w.finding({'kind': kind, 'slot': 0, 'detail': 'x'}); assert not w.ok, kind
    w = verdict.Verdict('s', 't'); w.check('a', True); w.slots_verify = {'s0': True}; w.saves_unchanged = False; assert w.ok   # the real saves only warn
    assert w.result()['warnings'] and w.result()['saves_unchanged'] is False
    w.saves_unchanged = True; w.slots_verify = {'s0': False}; assert not w.ok
    w = verdict.Verdict('s', 't', required=['need']); w.check('a', True); w.saves_unchanged = True; w.slots_verify = {'s0': True}; assert not w.ok

def assert_gate_blocks_foreign_foreground():
    h = FakeHost(); h.fg = {'pid': 99, 'image': 'chrome.exe', 'title': 'x'}
    try: foreground.gate(h, [4242], ['tap:E'], False, lambda e: None)
    except foreground.InputRefused: return
    raise AssertionError('input to a foreign foreground was allowed')

def assert_env_guard():
    for bad in ('COOP_NETWORK_POLICY=off', 'COOP_REDIRECT_INSTANCE=x', 'COOP_MODULE_POLICY=y'):
        try: cli.parse_env([bad])
        except ValueError: continue
        raise AssertionError(bad + ' accepted')

def assert_e2e_crash_ends_run():
    host = FakeHost()
    def hook(h):
        if h.t > 1004: h.dialog = FIXTURE
    host.hook = hook
    v, env = run_idle(host)
    r = v.result()
    assert r['crash'] and r['crash']['detail']['resolved'].startswith('D3DCOMPILER_47.dll+0x'), r['crash']
    assert not r['pass']
    assert (env.evidence / 'dialog-s0.txt').exists() and (env.evidence / 'modmap-s0.txt').exists() and (env.evidence / 'stacks-s0.txt').exists()


# --------------------------------------------------------------------------------------------------- tests
class DetectorTests(unittest.TestCase):
    def test_fixture_dialog(self):
        c = detectors.crash_info(FIXTURE)[0]
        self.assertEqual(c['title'], 'ERROR'); self.assertEqual(c['address'], 0x7FFB8B1CA51E)
        self.assertIn('Access Violation', c['summary']); self.assertEqual(len(c['frames']), 19)
        self.assertEqual(c['frames'][1]['module'], 'D3DCOMPILER_47.dll')

    def test_modmap_resolution(self):
        mods = detectors.parse_modmap(MODMAP)
        self.assertEqual(detectors.resolve_address(0x7FFB8B1CA51E, mods), 'D3DCOMPILER_47.dll+0x2a51e')
        self.assertIsNone(detectors.resolve_address(0x10, mods))

    def test_other_dialog_is_not_a_crash(self):
        self.assertEqual(detectors.crash_info(NOTICE), [])
        self.assertEqual(len(detectors.other_dialogs(NOTICE)), 1)
        self.assertEqual(detectors.crash_info(''), [])

    def test_exception_text_without_error_title(self):
        t = "DIALOG 'Program'\n  [Static] An unhandled exception has occurred\n"
        self.assertEqual(len(detectors.crash_info(t)), 1)

    def test_tasklist_tables(self):
        self.assertEqual(detectors.parse_tasklist(RUNNING.format(status='Running'), 4242), {'present': True, 'image': 'ds.exe', 'status': 'Running'})
        self.assertEqual(detectors.parse_tasklist(RUNNING.format(status='Not Responding'), 4242)['status'], 'Not Responding')
        self.assertFalse(detectors.parse_tasklist(GONE, 4242)['present'])
        self.assertFalse(detectors.parse_tasklist(RUNNING.format(status='Running').replace('ds.exe', 'notepad.exe'), 4242)['present'])
        self.assertFalse(detectors.parse_tasklist(RUNNING.format(status='Running'), 1)['present'])   # another pid

    def test_each_detector(self):
        assert_error_dialog_detected(); assert_hang_detected(); assert_stall_detected(); assert_exit_detected()

    def test_hang_recovers(self):
        d = detectors.Detector(0)
        self.assertIsNone(d.poll(RUNNING.format(status='Not Responding'), 4242, '', ''))
        self.assertIsNone(d.poll(RUNNING.format(status='Running'), 4242, '', ''))
        self.assertIsNone(d.poll(RUNNING.format(status='Not Responding'), 4242, '', ''))

    def test_expected_exit_is_quiet(self):
        d = detectors.Detector(0); d.expected_exit = True
        self.assertIsNone(d.poll(GONE, 4242, '', ''))

    def test_crash_wins_over_exit(self):
        f = detectors.Detector(0).poll(GONE, 4242, FIXTURE, '')
        self.assertEqual(f['kind'], 'crash')


class VerdictTests(unittest.TestCase):
    def test_logic(self): assert_verdict_blocks_failures()

    def test_json_shape(self):
        v = verdict.Verdict('solo_smoke', 'a', required=['x']); v.check('x', True); v.saves_unchanged = True; v.slots_verify = {'s0': True, 's1': True}
        r = json.loads(v.dumps())
        for k in verdict.FIELDS: self.assertIn(k, r)
        self.assertTrue(r['pass']); self.assertIs(r['crash'], False)

    def test_empty_run_cannot_pass(self):
        v = verdict.Verdict('s', 't'); v.saves_unchanged = True; v.slots_verify = {'s0': True}
        self.assertFalse(v.ok)

    def test_error_fails(self):
        v = verdict.Verdict('s', 't'); v.check('a', True); v.saves_unchanged = True; v.slots_verify = {'s0': True}; v.error = 'boom'
        self.assertFalse(v.ok)


class ForegroundTests(unittest.TestCase):
    def test_own_window_ok(self):
        self.assertEqual(foreground.gate(FakeHost(), [4242], ['tap:E'], False, lambda e: None), 'ok')

    def test_foreign_refused(self): assert_gate_blocks_foreign_foreground()

    def test_firewall_prompt_cancelled_and_recorded(self):
        h = FakeHost(); h.fg = {'pid': 5, 'image': 'PickerHost.exe', 'title': 'Windows Security Alert'}
        log = []
        self.assertEqual(foreground.gate(h, [4242], ['tap:E'], False, log.append), 'ok')
        self.assertEqual(len(log), 1); self.assertEqual(log[0]['foreground']['image'], 'PickerHost.exe'); self.assertEqual(len(h.cancelled), 1)

    def test_firewall_cancel_failing_refuses(self):
        h = FakeHost(); h.fg = {'pid': 5, 'image': 'FirewallNotificationDialogServer.exe', 'title': ''}; h.cancel_works = False
        with self.assertRaises(foreground.InputRefused): foreground.gate(h, [4242], ['tap:E'], False, lambda e: None)

    def test_focus_step_needs_the_flag(self):
        h = FakeHost(); h.fg = {'pid': 99, 'image': 'WindowsTerminal.exe', 'title': ''}
        with self.assertRaises(foreground.InputRefused): foreground.gate(h, [4242], ['focus', 'tap:E'], False, lambda e: None)
        self.assertEqual(foreground.gate(h, [4242], ['focus', 'tap:E'], True, lambda e: None), 'focus')
        with self.assertRaises(foreground.InputRefused): foreground.gate(h, [4242], ['tap:E'], True, lambda e: None)


class CliAndPathTests(unittest.TestCase):
    def setUp(self):
        self.table = scenarios.build(); self.tmp = Path(tempfile.mkdtemp()); (self.tmp / 'partner.exe').write_text('x')

    def parse(self, *argv): return cli.parse(list(argv), self.table)

    def test_defaults_and_slots(self):
        a = self.parse('idle', '--tag', 'a1'); self.assertEqual(a.slots, [0])
        a = self.parse('peer_free', '--tag', 'a1'); self.assertEqual(a.slots, [0, 1])
        a = self.parse('idle', '--tag', 'a1', '--slots', '1,0'); self.assertEqual(a.slots, [1, 0])
        for bad in ('2', '0,0', 'x', ''):
            with self.assertRaises(ValueError): cli.parse_slots(bad)
        with self.assertRaises(ValueError): self.parse('solo_smoke', '--tag', 'a1', '--slots', '1', '--partner', str(self.tmp / 'partner.exe'))

    def test_env_pairs(self):
        a = self.parse('idle', '--tag', 'a1', '--env', 'A=1', 'B=x=y', '--env', 'C=')
        self.assertEqual(a.env_map, {'A': '1', 'B': 'x=y', 'C': ''})
        with self.assertRaises(ValueError): cli.parse_env(['lower=1'])
        with self.assertRaises(ValueError): cli.parse_env(['NOEQUALS'])

    def test_env_isolation_guard(self): assert_env_guard()

    def test_needs_partner_and_files(self):
        with mock.patch.dict('os.environ', {}, clear=False):
            import os; os.environ.pop('PARTNER_EXE', None)
            with self.assertRaises(ValueError): self.parse('solo_smoke', '--tag', 'a1')
        self.parse('solo_smoke', '--tag', 'a1', '--partner', str(self.tmp / 'partner.exe'))
        with self.assertRaises(ValueError): self.parse('keys', '--tag', 'a1')
        with self.assertRaises(ValueError): self.parse('idle', '--tag', 'a1', '--mod', str(self.tmp / 'nope.dll'))
        with self.assertRaises(ValueError): self.parse('own_ab', '--tag', 'a1', '--partner', str(self.tmp / 'partner.exe'))

    def test_tag_and_identity(self):
        for bad in ('', '../x', 'a b', '-x', 'a' * 41):
            with self.assertRaises(ValueError): liveenv.Env(bad, 's', '/tmp', '/tmp')
        with self.assertRaises(ValueError): liveenv.Env.load('../x')
        env = liveenv.Env.load('t')   # identity, state and copies come from dsconfig (the test settings)
        self.assertEqual(env.session, 'local'); self.assertEqual(env.copies, liveenv.dsconfig.COPIES)
        self.assertEqual(env.evidence, liveenv.dsconfig.STATE / 'runs' / 'local-live' / 't')
        self.assertEqual(env.evidence, Path(str(liveenv.dsconfig.NOTES) + '-live') / 't')
        self.assertEqual(env.run_file(0).name, 'run-t.json'); self.assertEqual(env.run_file(1).name, 'run-t-s1.json')
        self.assertEqual(env.slot_dir(1), liveenv.dsconfig.COPIES / 's1')

    def test_no_hardcoded_session_paths(self):
        bad = [r'[0-9a-f]{32}', r'/home/[a-z]+', r'/mnt/c/Users', r'state/notes/']
        for f in sorted(LIVE.rglob('*')):
            if not f.is_file() or f.suffix not in ('.py', '.sh', '.ps1'): continue
            text = f.read_text()
            for pat in bad:
                self.assertIsNone(re.search(pat, text), f'{f.relative_to(HERE)} matches {pat}')

    def test_refused_before_launch_exit_code(self):
        import run as runmod
        out = tempfile.mkdtemp()
        with contextlib.redirect_stdout(__import__('io').StringIO()) as buf:
            rc = runmod.main(['idle', '--tag', '../b1'])   # a bad tag is refused before anything starts
        self.assertEqual(rc, 2); self.assertFalse(json.loads(buf.getvalue())['pass'])


class RunTests(unittest.TestCase):
    def test_clean_idle_run_passes(self):
        v, env = run_idle(FakeHost())
        r = v.result()
        self.assertTrue(r['pass'], r); self.assertTrue(r['saves_unchanged']); self.assertEqual(r['slots_verify'], {'s0': True, 's1': True})
        self.assertIn('verdict.json', r['artifacts']); self.assertTrue((env.evidence / 'saves-before.json').exists())
        self.assertEqual(json.loads((env.evidence / 'verdict.json').read_text())['pass'], True)
        self.assertTrue(r['checks']['copies_stopped'])

    def test_crash_ends_run_with_evidence(self): assert_e2e_crash_ends_run()

    def test_hang_stall_exit_end_run(self):
        for kind in ('hang', 'stall', 'exit'):
            host = FakeHost()
            def hook(h, kind=kind):
                if h.t < 1004: return
                if kind == 'hang': h.status = 'Not Responding'
                elif kind == 'exit': h.alive = False
                else:
                    p = next(Path(tmpdir).rglob('mod-*.log')); 
                    if 'STALL' not in p.read_text(): p.write_text(p.read_text() + "STALL the game thread has held the mod for over 5 s in 'body'; the mod has stopped\n")
            tmpdir = tempfile.mkdtemp(); host.hook = hook
            v, env = run_idle(host, tmp=tmpdir)
            r = v.result()
            self.assertFalse(r['pass'], kind)
            self.assertTrue(r.get('exit') if kind == 'exit' else r[kind], kind)
            self.assertLess(r['durations']['total_s'], 30, 'the run ended early')

    def test_saves_changed_warns_and_does_not_fail(self):
        v, _ = run_idle(FakeHost(), FakeServices(saves_ok=False)); self.assertTrue(v.result()['pass']); self.assertFalse(v.result()['saves_unchanged'])
        self.assertIn('real saves', v.result()['warnings'][0])

    def test_slot_verify_failure_fails(self):
        v, _ = run_idle(FakeHost(), FakeServices(verify=(True, False))); r = v.result()
        self.assertFalse(r['pass']); self.assertFalse(r['slots_verify']['s1'])

    def test_copy_left_running_fails(self):
        host = FakeHost(); host.leftover = {'ok': False, 'running': [(1, 'x')]}
        v, _ = run_idle(host); self.assertFalse(v.result()['pass'])

    def test_never_in_world_fails(self):
        class Slow(FakeCopy):
            def launch(self):
                super().launch(); self.modlog_path().write_text('boot\n'); return {}
        tmp = Path(tempfile.mkdtemp()); env = liveenv.Env('t2', 's', tmp / 'st', tmp / 'copies')
        v = runner.execute(make_args(), env, FakeHost(), common.load_profile(), scenarios.build()['idle'], FakeServices(), Slow)
        self.assertFalse(v.result()['pass']); self.assertFalse(v.result()['checks']['in_world_s0'])

    def test_existing_run_folder_refused(self):
        tmp = Path(tempfile.mkdtemp()); env = liveenv.Env('t3', 's', tmp / 'st', tmp / 'copies'); env.evidence.mkdir(parents=True)
        v = runner.execute(make_args(), env, FakeHost(), common.load_profile(), scenarios.build()['idle'], FakeServices(), FakeCopy)
        self.assertFalse(v.result()['pass']); self.assertIn('error', v.result())

    def test_keyboard_refused_when_foreign_foreground(self):
        host = FakeHost(); host.fg = {'pid': 9, 'image': 'chrome.exe', 'title': ''}
        steps = Path(tempfile.mkdtemp()) / 'steps.txt'; steps.write_text('# a comment\ntap:E wait:100\n')
        args = make_args(steps=steps)
        tmp = Path(tempfile.mkdtemp()); env = liveenv.Env('t4', 's', tmp / 'st', tmp / 'copies')
        v = runner.execute(args, env, host, common.load_profile(), scenarios.build()['keys'], FakeServices(), FakeCopy)
        r = v.result()
        self.assertFalse(r['pass']); self.assertFalse(r['checks']['input_allowed'])
        self.assertFalse([c for c in host.calls if c[0] == 'keys.py'], 'no keyboard step may be sent')

    def test_keyboard_after_firewall_cancel_is_recorded(self):
        host = FakeHost(); host.fg = {'pid': 9, 'image': 'PickerHost.exe', 'title': 'Windows Security Alert'}
        steps = Path(tempfile.mkdtemp()) / 'steps.txt'; steps.write_text('tap:E wait:100\n')
        tmp = Path(tempfile.mkdtemp()); env = liveenv.Env('t5', 's', tmp / 'st', tmp / 'copies')
        v = runner.execute(make_args(steps=steps), env, host, common.load_profile(), scenarios.build()['keys'], FakeServices(), FakeCopy)
        self.assertEqual(len(host.cancelled), 1)
        self.assertTrue([c for c in host.calls if c[0] == 'keys.py'])
        self.assertTrue(v.result()['pass'], v.result())

    def test_step_file_parsing(self):
        self.assertEqual(scenarios.parse_steps('# x\n\ntap:E wait:5  # c\nfocus\n'), [['tap:E', 'wait:5'], ['focus']])


class MutantTests(unittest.TestCase):
    """Each mutant blinds one piece; the matching assertion must then fail (a test that cannot fail proves nothing)."""
    def killed(self, assertion, patcher):
        with patcher:
            with self.assertRaises(AssertionError): assertion()

    def test_blind_dialog_detector(self):
        self.killed(assert_error_dialog_detected, mock.patch.object(detectors, 'is_error_dialog', lambda d: False))
        self.killed(assert_e2e_crash_ends_run, mock.patch.object(detectors, 'is_error_dialog', lambda d: False))

    def test_blind_hang_detector(self):
        real = detectors.parse_tasklist
        self.killed(assert_hang_detected, mock.patch.object(detectors, 'parse_tasklist', lambda t, p: dict(real(t, p), status='Running')))

    def test_blind_stall_detector(self):
        self.killed(assert_stall_detected, mock.patch.object(detectors, 'stall_lines', lambda log: []))

    def test_blind_exit_detector(self):
        self.killed(assert_exit_detected, mock.patch.object(detectors, 'parse_tasklist', lambda t, p: {'present': True, 'image': 'ds.exe', 'status': 'Running'}))

    def test_blind_verdict(self):
        blind = property(lambda self: bool(self.checks) and all(self.checks.values()))
        self.killed(assert_verdict_blocks_failures, mock.patch.object(verdict.Verdict, 'ok', blind))

    def test_blind_foreground_gate(self):
        self.killed(assert_gate_blocks_foreign_foreground, mock.patch.object(foreground, 'decide', lambda *a, **k: 'ok'))

    def test_blind_env_guard(self):
        self.killed(assert_env_guard, mock.patch.object(cli, 'PROTECTED_ENV_PREFIXES', ('ZZZ_',)))

    def test_a_verdict_that_fails_on_changed_saves_again_is_caught(self):
        def strict(self):   # the old rule
            return bool(self.checks) and all(self.checks.values()) and not self.findings and self.saves_unchanged is True
        def saves_changed_warns():
            v, _ = run_idle(FakeHost(), FakeServices(saves_ok=False)); assert v.result()['pass'] and v.result()['warnings']
        saves_changed_warns()
        self.killed(saves_changed_warns, mock.patch.object(verdict.Verdict, 'ok', property(strict)))


if __name__ == '__main__':
    unittest.main()
