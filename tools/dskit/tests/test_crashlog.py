"""Game-free tests of kit/crashlog.py: CRASH/HANG records of this run's launches, read by name (no folder scan)."""
# The kit reads its settings once, at import: give it a throw-away config (state in a temp folder) before anything imports it.
import atexit, json as _json, os as _os, shutil as _shutil, tempfile as _tempfile
_CFG = _tempfile.mkdtemp(prefix='dskit-test-'); atexit.register(_shutil.rmtree, _CFG, True)
with open(_os.path.join(_CFG, 'dskit.json'), 'w') as _f: _json.dump(dict(state=_os.path.join(_CFG, 'state')), _f)
for _k in ('DSKIT_STATE', 'DSKIT_SESSION', 'DSKIT_LIVE_LOCK'): _os.environ.pop(_k, None)
_os.environ['DSKIT_CONFIG'] = _os.path.join(_CFG, 'dskit.json')
import json
import os
import re
import sys
import tempfile
import time
import unittest
from pathlib import Path
from unittest.mock import patch

DS = Path(__file__).resolve().parents[1]
KIT = DS / 'kit'
sys.path.insert(0, str(KIT))
import crashlog as cl


def expect_mutant_caught(test, body):
    with test.assertRaises(AssertionError):
        body()


class Fake:
    """An evidence folder and two copies; launch() writes a run file like ds.py and the log the proxy opens."""
    def __init__(self, root):
        self.root = Path(root); self.ev = self.root / 'notes-live'; self.ev.mkdir()
        self.lab = self.root / 'lab'
        for s in (0, 1): (self.lab / f's{s}' / 'redirect-data').mkdir(parents=True)
        self.pid = 1000

    def log(self, slot, pid, created):
        return self.lab / f's{slot}' / 'redirect-data' / f'crash-{pid}-{created:016x}.log'

    def launch(self, slot, tag, text='CRASH_RECORD v1\n', log=True, mtime=None):
        self.pid += 1; created = 0x01dc5f0e00000000 + self.pid
        rf = self.ev / (f'run-{tag}.json' if slot == 0 else f'run-{tag}-s{slot}.json')
        rf.write_text(json.dumps({'pid': self.pid, 'created': created, 'instance': str(self.lab / f's{slot}')}))
        if mtime is not None: os.utime(rf, (mtime, mtime))
        if log: self.log(slot, self.pid, created).write_bytes(text.encode('utf-16-le'))
        return self.log(slot, self.pid, created)

    def old_log(self, slot, n, text='CRASH access violation\n'):
        p = self.lab / f's{slot}' / 'redirect-data' / f'crash-{9000 + n}-01d0000000000000.log'
        p.write_bytes(text.encode('utf-16-le')); return p


class RunFaults(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(); self.f = Fake(self.tmp.name); self.t0 = time.time() - 1

    def tearDown(self):
        self.tmp.cleanup()

    def test_a_clean_run_is_zero_whatever_the_folder_holds(self):
        for n in range(5): self.f.old_log(0, n)            # earlier runs' crashes, even written after the launch
        self.f.launch(0, 'a'); self.f.old_log(0, 99)
        self.assertEqual(cl.run_faults(self.f.ev, 0, self.t0), 0)

    def test_a_record_of_this_run_is_caught(self):
        self.f.launch(0, 'a', 'CRASH_RECORD v1\nCRASH access violation\nHANG main thread 15 s\n')
        self.assertEqual(cl.run_faults(self.f.ev, 0, self.t0), 2)

    def test_an_earlier_launch_of_the_run_counts_too(self):
        self.f.launch(0, 'a', 'CRASH_RECORD v1\nCRASH access violation\n', mtime=self.t0 + 1); self.f.launch(0, 'ab', mtime=self.t0 + 2)   # apart by more than a coarse file clock
        self.assertEqual(cl.run_faults(self.f.ev, 0, self.t0), 1)

    def test_slots_are_apart(self):
        self.f.launch(0, 'a'); self.f.launch(1, 'a', 'CRASH x\n')
        self.assertEqual((cl.run_faults(self.f.ev, 0, self.t0), cl.run_faults(self.f.ev, 1, self.t0)), (0, 1))

    def test_launches_before_the_run_do_not_count(self):
        self.f.launch(0, 'old', 'CRASH x\n', mtime=self.t0 - 600); self.f.launch(0, 'new')
        self.assertEqual(cl.run_faults(self.f.ev, 0, self.t0), 0)

    def test_nothing_to_read(self):
        self.assertEqual(cl.run_faults(self.f.ev, 0, self.t0), -1)                 # no launch
        self.assertEqual(cl.run_faults(self.f.ev, 0, self.t0, missing=0), 0)
        self.f.launch(0, 'a', log=False)                                          # launched, no crash log
        self.assertEqual(cl.run_faults(self.f.ev, 0, self.t0), -1)

    def test_default_since_is_this_process_start(self):
        started = cl.process_started()
        self.assertIsNotNone(started); self.assertLess(abs(started - cl.process_started(os.getpid())), 0.01)
        self.assertLessEqual(started, time.time()); self.assertGreater(started, time.time() - 86400 * 30)
        self.f.launch(0, 'old', 'CRASH x\n', mtime=started - 60); self.f.launch(0, 'a')
        self.assertEqual(cl.run_faults(self.f.ev, 0), 0)

    def test_the_crash_log_folder_is_never_listed(self):
        for n in range(3): self.f.old_log(0, n)
        self.f.launch(0, 'a', 'CRASH x\n')
        listed = []
        real_scandir, real_glob, real_listdir = os.scandir, Path.glob, os.listdir
        def spy(fn):
            def w(p, *a, **k): listed.append(str(p)); return fn(p, *a, **k)
            return w
        with patch('os.scandir', spy(real_scandir)), patch.object(Path, 'glob', spy(real_glob)), patch('os.listdir', spy(real_listdir)):
            self.assertEqual(cl.run_faults(self.f.ev, 0, self.t0), 1)
        self.assertFalse([p for p in listed if 'redirect-data' in p], listed)

    def test_mutant_newest_log_only_is_caught(self):
        def newest_only(ev, slot, since=None, missing=-1, lab=None):
            found = cl.launches(ev, slot, since, lab)
            return (cl.records(found[-1][2]) or 0) if found else missing
        with patch.object(cl, 'run_faults', newest_only):
            expect_mutant_caught(self, self.test_an_earlier_launch_of_the_run_counts_too)

    def test_mutant_folder_newest_by_mtime_is_caught(self):
        def folder_scan(ev, slot, since=None, missing=-1, lab=None):   # the old scan
            logs = sorted((self.f.lab / f's{slot}' / 'redirect-data').glob('crash-*.log'), key=lambda p: p.stat().st_mtime)
            return cl.records(logs[-1]) if logs else missing
        with patch.object(cl, 'run_faults', folder_scan):
            expect_mutant_caught(self, self.test_a_clean_run_is_zero_whatever_the_folder_holds)


class Records(unittest.TestCase):
    def test_offsets(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / 'crash-1-01.log'
            self.assertIsNone(cl.records(p)); self.assertEqual(cl.size(p), 0)
            p.write_bytes('CRASH_RECORD v1\nCRASH a\n'.encode('utf-16-le')); off = cl.size(p)
            self.assertEqual((cl.records(p), cl.records(p, off)), (1, 0))
            with open(p, 'ab') as f: f.write('HANG b\n'.encode('utf-16-le'))
            self.assertEqual((cl.records(p, off), cl.records(p, off + 1), cl.records(p, 10 ** 6)), (1, 1, 2))


class NoFolderScans(unittest.TestCase):
    def test_no_kit_script_scans_the_crash_log_folder(self):
        """Every crash check reads this run's logs by name (crashlog.py); a glob of crash-*.log stats thousands of files."""
        bad = [f'{p.name}:{i}' for p in sorted(KIT.glob('*.py')) for i, line in enumerate(p.read_text(errors='replace').splitlines(), 1)
               if re.search(r"glob\(\s*['\"]crash-\*", line)]
        self.assertEqual(bad, [])


def slots_checked_unlaunched(text):
    """Slots a script checks for fault records (`for s in (...)` right before run_faults(EV, s)) that its
    `launch(N)` calls never start; empty when the script launches through anything but literal launch(N)."""
    launched = {int(n) for n in re.findall(r'\blaunch\((\d)\)', text)}
    if not launched or re.search(r'\blaunch\((?!\d\))', text.replace('def launch(', '')):
        return set()
    checked = set()
    for m in re.finditer(r'for s in \(([\d, ]+)\):[^\n]*\n\s*faults = __import__\(.crashlog.\)\.run_faults\(EV, s\)', text):
        checked |= {int(n) for n in re.findall(r'\d', m.group(1))}
    return checked - launched


class OneCopySmokes(unittest.TestCase):
    def test_a_smoke_checks_only_the_copies_it_launches(self):
        """run_faults counts a copy without a launch as missing (-1): checking s1 in a one-copy smoke fails it
        (tow, grouproads and freebuild failed no_fault_records_s1 in a backlog batch with no crash at all)."""
        bad = {p.name: sorted(s) for p in sorted(KIT.glob('*.py')) if (s := slots_checked_unlaunched(p.read_text(errors='replace')))}
        self.assertEqual(bad, {})

    def test_the_check_sees_the_old_loop(self):
        one = "def launch(slot):\n    pass\ncheck('in_world', launch(0))\n    for s in (0, 1):\n        faults = __import__('crashlog').run_faults(EV, s)\n"
        self.assertEqual(slots_checked_unlaunched(one), {1})
        self.assertEqual(slots_checked_unlaunched(one.replace('(0, 1)', '(0,)')), set())
        self.assertEqual(slots_checked_unlaunched(one + "launch(1)\n"), set())


if __name__ == '__main__':
    unittest.main()
