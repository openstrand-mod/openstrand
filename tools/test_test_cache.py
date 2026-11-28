#!/usr/bin/env python3
"""Unit test for test_cache.py: a throwaway git repository, a throwaway cache folder, no real suites."""
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_cache as tc  # noqa: E402


def git(root, *args):
    subprocess.run(['git', '-C', str(root), '-c', 'user.name=t', '-c', 'user.email=t@t', *args], check=True, capture_output=True)


class CacheTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.root = Path(self.dir.name) / 'repo'
        (self.root / 'src').mkdir(parents=True)
        (self.root / 'other').mkdir()
        (self.root / 'src/a.cpp').write_text('int a;\n')
        (self.root / 'other/b.cpp').write_text('int b;\n')
        (self.root / '.gitignore').write_text('build/\n')
        subprocess.run(['git', 'init', '-q', str(self.root)], check=True)
        git(self.root, 'add', '-A')
        git(self.root, 'commit', '-qm', 'one')
        self.saved = (dict(tc.SUITES), tc.tool_version, {k: os.environ.pop(k, None) for k in (*tc.SETTINGS, 'FORCE', 'OPENSTRAND_TESTCACHE')})
        os.environ['OPENSTRAND_TESTCACHE'] = str(Path(self.dir.name) / 'cache')
        tc.SUITES.clear()
        tc.SUITES['t'] = dict(paths=['src'], tools=['g++'])
        self.version = 'g++ 1'
        tc.tool_version = lambda name: self.version

    def tearDown(self):
        tc.SUITES.clear()
        tc.SUITES.update(self.saved[0])
        tc.tool_version = self.saved[1]
        for k, v in self.saved[2].items():
            os.environ.pop(k, None)
            if v is not None:
                os.environ[k] = v
        self.dir.cleanup()

    def key(self):
        return tc.suite_key('t', self.root)[0]

    def run_of(self):
        return tc.plan(['t'], root=self.root)['t'][0]

    def test_unrecorded_runs_then_skips_after_a_pass(self):
        self.assertTrue(self.run_of())
        tc.record('t', self.key())
        self.assertFalse(self.run_of())

    def test_uncommitted_edit_and_new_file_change_the_key(self):
        before = self.key()
        (self.root / 'src/a.cpp').write_text('int a2;\n')
        edited = self.key()
        self.assertNotEqual(before, edited)
        (self.root / 'src/new.cpp').write_text('')
        self.assertNotEqual(edited, self.key())

    def test_committing_the_same_content_keeps_the_key(self):
        (self.root / 'src/a.cpp').write_text('int a3;\n')
        edited = self.key()
        git(self.root, 'commit', '-qam', 'two')
        self.assertEqual(edited, self.key())

    def test_files_outside_the_paths_and_ignored_files_do_not_count(self):
        before = self.key()
        (self.root / 'other/b.cpp').write_text('int b2;\n')
        (self.root / 'src/build').mkdir()
        (self.root / 'src/build/x.o').write_text('junk')
        self.assertEqual(before, self.key())

    def test_deleting_a_file_changes_the_key(self):
        before = self.key()
        (self.root / 'src/a.cpp').unlink()
        self.assertNotEqual(before, self.key())

    def test_compiler_version_changes_the_key(self):
        before = self.key()
        self.version = 'g++ 2'
        self.assertNotEqual(before, self.key())

    def test_force_runs_a_recorded_suite(self):
        tc.record('t', self.key())
        self.assertTrue(tc.plan(['t'], force=True, root=self.root)['t'][0])
        os.environ['FORCE'] = '1'
        self.assertTrue(self.run_of())

    def test_a_sampled_pass_never_covers_a_full_run_but_a_full_pass_covers_a_sampled_one(self):
        os.environ['MUTANT_SAMPLE'] = '0.2'
        tc.record('t', self.key())
        self.assertFalse(self.run_of())
        del os.environ['MUTANT_SAMPLE']
        self.assertTrue(self.run_of())
        tc.record('t', self.key())
        os.environ['MUTANT_SAMPLE'] = '0.5'
        self.assertFalse(self.run_of())


if __name__ == '__main__':
    unittest.main()
