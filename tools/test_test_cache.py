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



class UnitKeyTest(unittest.TestCase):
    """Per-unit keys: a unit's key follows the files its commands build and run, not the rest of the suite."""

    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.root = Path(self.dir.name) / 'repo'
        r = self.root
        (r / 'data').mkdir(parents=True)
        (r / 'inc').mkdir()
        files = {
            'Makefile': 'test: a-test b-test c-test\n'
                        'a-test: build/a\n\t./build/a\n'
                        'build/a: a.cpp a.h\n\tmkdir -p build && g++ -Iinc a.cpp -o build/a\n'
                        'b-test:\n\tpython3 -B b_test.py\n'
                        'c-test:\n\tpython3 -B c_test.py\n',
            'a.cpp': '#include "a.h"\n#include <b.h>\nint main(){return A+B;}\n',
            'inc/b.h': '#define B 0\n',
            'a.h': '#define A 0\n',
            'b_test.py': 'import helper\nprint(open("data/x.json").read())\n',
            'helper.py': 'X = 1\n',
            'c_test.py': 'from pathlib import Path\nprint(sorted(Path(".").glob("*.cpp")))\n',
            'other.cpp': 'int other;\n',
            'data/x.json': '{}\n',
            '.gitignore': 'build/\n',
        }
        for name, text in files.items():
            (r / name).write_text(text)
        subprocess.run(['git', 'init', '-q', str(r)], check=True)
        git(r, 'add', '-A')
        git(r, 'commit', '-qm', 'one')
        self.saved = (dict(tc.SUITES), {k: os.environ.pop(k, None) for k in (*tc.SETTINGS, 'FORCE', 'OPENSTRAND_TESTCACHE')})
        os.environ['OPENSTRAND_TESTCACHE'] = str(Path(self.dir.name) / 'cache')
        tc.SUITES['u'] = dict(paths=['.'], tools=['g++'])
        self.units = [(f'u/{t}', '.', t, 'u') for t in ('a-test', 'b-test', 'c-test')]

    def tearDown(self):
        tc.SUITES.clear()
        tc.SUITES.update(self.saved[0])
        for k, v in self.saved[1].items():
            os.environ.pop(k, None)
            if v is not None:
                os.environ[k] = v
        self.dir.cleanup()

    def keys(self):
        return {n: v for n, v in tc.unit_keys(self.units, self.root, versions={'g++': 'g++ 1'}).items()}

    def changed_by(self, name, text):
        before = self.keys()
        (self.root / name).write_text(text)
        after = self.keys()
        # c-test lists code, so it follows every file of the suite (test_a_unit_that_lists_code_follows_the_whole_suite).
        return sorted(n.split('/')[1] for n in before if before[n][0] != after[n][0] and n != 'u/c-test')

    def test_a_header_reruns_only_what_includes_it(self):
        self.assertEqual(self.changed_by('a.h', '#define A 1\n'), ['a-test'])
        self.assertEqual(self.changed_by('inc/b.h', '#define B 1\n'), ['a-test'])   # <b.h> through -Iinc

    def test_an_imported_module_reruns_only_its_importer(self):
        self.assertEqual(self.changed_by('helper.py', 'X = 2\n'), ['b-test'])

    def test_data_files_count_for_every_unit(self):
        self.assertEqual(self.changed_by('data/x.json', '[]\n'), ['a-test', 'b-test'])

    def test_a_unit_that_lists_code_follows_the_whole_suite(self):
        self.assertTrue(self.keys()['u/c-test'][2])
        self.assertFalse(self.keys()['u/a-test'][2])
        before = self.keys()
        (self.root / 'other.cpp').write_text('int other2;\n')
        after = self.keys()
        self.assertEqual(sorted(n for n in before if before[n][0] != after[n][0]), ['u/c-test'])

    def test_a_changed_recipe_reruns_its_unit(self):
        text = (self.root / 'Makefile').read_text().replace('./build/a', './build/a --fast')
        self.assertEqual(self.changed_by('Makefile', text), ['a-test'])

    def test_a_recorded_unit_is_skipped_until_its_inputs_change(self):
        plan = tc.plan_units(self.units, root=self.root, keys=self.keys())
        self.assertTrue(all(run for run, _, _ in plan.values()))
        tc.record(tc.unit_record_name('u/a-test'), self.keys()['u/a-test'][0])
        plan = tc.plan_units(self.units, root=self.root, keys=self.keys())
        self.assertEqual(sorted(n for n, (run, _, _) in plan.items() if not run), ['u/a-test'])
        (self.root / 'a.cpp').write_text('#include "a.h"\nint main(){return A+0;}\n')
        self.assertTrue(tc.plan_units(self.units, root=self.root, keys=self.keys())['u/a-test'][0])
        self.assertTrue(tc.plan_units(self.units, force=True, root=self.root, keys=self.keys())['u/b-test'][0])


if __name__ == '__main__':
    unittest.main()
