"""kit/smokelib.py: the one shared helper library of the live smokes, and the ratchet that keeps it that way.
Game-free: logs are temp files, ds.py calls are a patched subprocess.run."""
import ast, json, os, sys, tempfile, time, unittest
from pathlib import Path
from unittest import mock
KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import smokelib


class Tail(unittest.TestCase):
    def setUp(self):
        self.d = tempfile.TemporaryDirectory(); self.p = Path(self.d.name) / 'mod.log'

    def tearDown(self):
        self.d.cleanup()

    def append(self, data):
        with open(self.p, 'ab') as f: f.write(data)

    def test_append_reads_only_the_new_bytes_and_equals_read_text(self):
        self.append(b'a' * 50000 + b'\n'); t = smokelib.LogTail(self.p, 'utf-8'); t.read()
        self.append(b'NEW\n')
        sizes = []; real = open
        class Spy:
            def __init__(s, f): s.f = f
            def __enter__(s): return s
            def __exit__(s, *a): s.f.close()
            def __getattr__(s, n): return getattr(s.f, n)
            def read(s, *a): b = s.f.read(*a); sizes.append(len(b)); return b
        with mock.patch('builtins.open', lambda *a, **k: Spy(real(*a, **k))):
            text = t.read()
        self.assertEqual(sizes, [4])                                                  # not the 50 KB again
        self.assertEqual(text, self.p.read_text(encoding='utf-8', errors='replace'))

    def test_truncation_is_read_again_from_the_start(self):
        self.append(b'one\ntwo\nthree\n'); t = smokelib.LogTail(self.p, 'utf-8'); t.read()
        self.p.write_bytes(b'9\n')                                                    # shrank in place
        self.assertEqual(t.read(), '9\n')

    def test_a_replaced_log_even_a_longer_one_is_read_again(self):
        self.append(b'one\ntwo\n'); t = smokelib.LogTail(self.p, 'utf-8'); t.read()
        other = self.p.with_name('new.log'); other.write_bytes(b'x\nyyyyyyyy\nzzzz\n'); other.replace(self.p)   # rotation: another inode
        self.assertEqual(t.read(), 'x\nyyyyyyyy\nzzzz\n')

    def test_a_partial_last_line_is_shown_then_completed(self):
        self.append(b'MOD one\nMOD tw'); t = smokelib.LogTail(self.p, 'utf-8')
        self.assertEqual(t.read(), 'MOD one\nMOD tw')                                 # as a whole-file read would show it
        self.append(b'o\nMOD three\n')
        self.assertEqual(t.read(), 'MOD one\nMOD two\nMOD three\n')

    def test_a_character_and_a_crlf_cut_by_a_read_are_joined(self):
        data = 'row\r\n\u00e9t\u00e9\r\nend\n'.encode('utf-8'); t = smokelib.LogTail(self.p, 'utf-8')
        for cut in range(1, len(data) + 1):
            self.p.write_bytes(data[:cut]); t.read()
        self.assertEqual(t.read(), self.p.read_text(encoding='utf-8', errors='replace'))

    def test_changed_says_whether_a_scan_can_be_skipped(self):
        self.append(b'a\n'); t = smokelib.LogTail(self.p, 'utf-8')
        t.take(); t.read(); self.assertFalse(t.changed)
        self.append(b'b\n'); t.read(); self.assertTrue(t.changed)

    def test_a_missing_log_raises_oserror(self):
        with self.assertRaises(OSError): smokelib.LogTail(self.p).read()


class Polling(unittest.TestCase):
    def test_until_returns_the_first_truthy_value(self):
        seen = iter([0, 0, 'hit', 'later'])
        self.assertEqual(smokelib.until(lambda: next(seen), 5, 0.01), 'hit')

    def test_until_asks_once_more_at_the_deadline_and_returns_that_value(self):
        calls = []
        self.assertFalse(smokelib.until(lambda: calls.append(1) or False, 0.05, 0.02))
        self.assertGreaterEqual(len(calls), 2)
        late = iter([0, 'just in time'])                    # the deadline passes during the sleep: one last ask still counts
        self.assertEqual(smokelib.until(lambda: next(late), 0.01, 0.2), 'just in time')

    def test_until_every_keeps_the_smokes_own_cadence(self):
        slept = []
        with mock.patch('smokelib.time.sleep', slept.append):
            smokelib.until_every(1.5)(lambda: False, 3.0)
        self.assertTrue(slept and all(s <= 1.5 + 1e-9 for s in slept) and max(slept) > 1.0)


class Ds(unittest.TestCase):
    def test_the_command_and_environment_every_smoke_used(self):
        done = mock.Mock(stdout='out\n', stderr='err\n', returncode=0)
        with mock.patch('smokelib.subprocess.run', return_value=done) as run:
            out = smokelib.run_ds(1, 'tg', 'wait', 5, timeout=9, tools='/k', cwd='/c', env={'DS_PEERS': '0,1'})
        self.assertEqual(out, 'out\n' + 'err')
        argv = run.call_args[0][0]; kw = run.call_args[1]
        self.assertEqual(argv, ['python3', '-B', '/k/ds.py', '1', 'tg', 'wait', '5'])
        self.assertEqual((kw['timeout'], kw['cwd']), (9, '/c'))
        self.assertEqual((kw['env']['DS_BACKGROUND_FPS'], kw['env']['DS_EXTRA_ENV'], kw['env']['DS_PEERS']), ('0', 'COOP_CRASH_RECORD=2', '0,1'))

    def test_runner_binds_the_tag_late_and_the_slot_when_asked(self):
        calls = []
        with mock.patch('smokelib.run_ds', lambda slot, tag, *a, **k: calls.append((slot, tag, a, k)) or 'ok'):
            tag = 'a'; ds = smokelib.ds_runner(lambda: tag); one = smokelib.ds_runner(lambda: tag, slot=0)
            tag = 'b'
            ds(1, 'log', '5'); one('stop', timeout=7)
        self.assertEqual(calls, [(1, 'b', ('log', '5'), {'timeout': 600}), (0, 'b', ('stop',), {'timeout': 7})])

    def test_runner_through_a_feature_runtime(self):
        rt = mock.Mock(); rt.ds.return_value = 'r'
        self.assertEqual(smokelib.ds_runner('t', runtime=lambda: rt)(1, 'x', timeout=3), 'r')
        rt.ds.assert_called_once_with(1, 't', 'x', timeout=3)


class Logs(unittest.TestCase):
    def setUp(self):
        self.d = tempfile.TemporaryDirectory(); self.lab = Path(self.d.name) / 'lab'; self.ev = Path(self.d.name) / 'ev'
        (self.lab / 's1/redirect-data/mod').mkdir(parents=True); self.ev.mkdir()
        self.run = smokelib.run_reader(self.ev, lambda: 'T')
        self.log = smokelib.Logs(self.run, self.lab)

    def tearDown(self):
        self.d.cleanup()

    def start(self, slot, pid, created):
        (self.ev / (f'run-T.json' if slot == 0 else f'run-T-s{slot}.json')).write_text(json.dumps(dict(pid=pid, created=created)))
        return self.lab / f's{slot}/redirect-data/mod' / f'mod-{pid}-{created:016x}.log'

    def test_empty_until_the_game_has_a_run_file_and_a_log(self):
        self.assertEqual(self.log(1), '')
        path = self.start(1, 77, 0xabc); self.assertEqual(self.log(1), '')

    def test_grows_by_appends_and_follows_a_relaunch(self):
        path = self.start(1, 77, 0xabc); path.write_text('one\n'); self.assertEqual(self.log(1), 'one\n')
        with open(path, 'a') as f: f.write('two\n')
        self.assertEqual(self.log(1), 'one\ntwo\n')
        new = self.start(1, 88, 0xdef); new.write_text('fresh\n')                      # another game: its own log, not the old text
        self.assertEqual(self.log(1), 'fresh\n')

    def test_a_run_record_without_created_takes_the_newest_log_of_the_pid(self):
        folder = self.lab / 's0/redirect-data/mod'; folder.mkdir(parents=True)
        (self.ev / 'run-T.json').write_text(json.dumps(dict(pid=5)))
        old = folder / 'mod-5-1.log'; old.write_text('old\n'); os.utime(old, (1, 1))
        (folder / 'mod-5-2.log').write_text('new\n'); (folder / 'mod-6-3.log').write_text('other pid\n')
        self.assertEqual(self.log(0), 'new\n')

    def test_own_log_is_the_one_copy_form(self):
        path = self.start(0, 9, 1); path.parent.mkdir(parents=True, exist_ok=True); path.write_text('x\n')
        with mock.patch.object(smokelib, 'LAB', self.lab), mock.patch.object(smokelib.Logs.__init__, '__defaults__', (self.lab,)):
            self.assertEqual(smokelib.own_log(self.ev, 'T')(), 'x\n')


class Ratchet(unittest.TestCase):
    """No smoke or probe defines its own ds/until/log/win again: they come from smokelib. Methods of a class
    are not copies (Live.ds, Runtime.ds ...). A thin wrapper that must stay is listed here, with its reason."""
    NAMES = {'ds', 'until', 'log', 'win', 'modlog'}
    ALLOWED = {('smokelib.py', None),
               ('ds.py', 'modlog'),          # ds.py itself: the path of its own copy's log
               ('showcase_keep.py', 'ds'),   # a one-copy wrapper that refuses other slots and raises the not-ticking mark
               ('showcase_keep.py', 'log'),  # p.log() of the probe it drives
               ('group_smoke.py', 'own_log'),
               ('jobmatch_smoke.py', 'ds'),  # Live.ds, but a pad script waits for the one before it
               ('storyplay.py', 'ds'),       # the story tools' order (TAG first) over ds_process, raising on a failed command
               ('storyplay.py', 'log')}      # the whole log over smokelib.log_path, read again on ENOMEM
    COPIES = ("DS_EXTRA_ENV='COOP_CRASH_RECORD=2'",)   # the environment line of every copied ds()

    def defs(self, tree):
        """(name, line) of every def of a watched name outside a class body, any depth."""
        found = []
        def walk(node, in_class):
            for child in ast.iter_child_nodes(node):
                if isinstance(child, ast.ClassDef): walk(child, True)
                elif isinstance(child, (ast.FunctionDef, ast.AsyncFunctionDef)):
                    if child.name in self.NAMES and not in_class: found.append((child.name, child.lineno))
                    walk(child, False)
                else: walk(child, in_class)
        walk(tree, False)
        return found

    def test_no_smoke_defines_its_own_helper(self):
        bad = []
        for path in sorted(KIT.glob('*.py')):
            for name, line in self.defs(ast.parse(path.read_text())):
                if (path.name, None) in self.ALLOWED or (path.name, name) in self.ALLOWED: continue
                bad.append(f'{path.name}:{line} def {name}')
        self.assertEqual(bad, [], 'use smokelib (ds_runner, until, until_every, Logs, own_log, win) instead of a copy')

    def test_no_smoke_runs_ds_py_itself(self):
        bad = [f'{p.name}: {c}' for p in sorted(KIT.glob('*.py')) if p.name != 'smokelib.py' for c in self.COPIES if c in p.read_text()]
        self.assertEqual(bad, [], 'go through smokelib.run_ds / ds_process')

    def test_the_ratchet_sees_a_copy(self):
        tree = ast.parse("def ds(slot, *a, timeout=600):\n    pass\ndef f():\n    def until(p, s):\n        pass\nclass C:\n    def log(self): pass\n")
        self.assertEqual(self.defs(tree), [('ds', 1), ('until', 4)])


if __name__ == '__main__':
    unittest.main()
