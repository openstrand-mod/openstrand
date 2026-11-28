"""Game-free test of the mutant selection (mutants.select): the sample is deterministic, MUTANT_SAMPLE unset runs
everything, and mutants of changed code, and families whose test file changed, are never skipped.

    cd mod && python3 -B -m unittest -q test_mutants_select"""
from pathlib import Path
import tempfile
import unittest
import mutants

NAMES = [f'M{i}' for i in range(200)]


class Select(unittest.TestCase):
    def setUp(self):
        self.dir = Path(tempfile.mkdtemp())

    def file(self, name, text):
        path = self.dir / name
        path.write_text(text)
        return path.resolve()

    def pick(self, names=NAMES, sources=(), changed=(), **env):
        return mutants.select(names, sources, env=env, changed=set(changed), report=False)

    def test_unset_runs_all(self):
        self.assertEqual(self.pick(), NAMES)
        self.assertEqual(self.pick(MUTANT_SAMPLE=''), NAMES)
        self.assertEqual(self.pick(MUTANT_SAMPLE='1'), NAMES)

    def test_sample_is_deterministic_and_about_the_fraction(self):
        a = self.pick(MUTANT_SAMPLE='0.2', MUTANT_SEED='7')
        self.assertEqual(a, self.pick(MUTANT_SAMPLE='0.2', MUTANT_SEED='7'))
        self.assertTrue(20 <= len(a) <= 60, len(a))
        self.assertEqual(a, [n for n in NAMES if n in a])             # order kept
        self.assertNotEqual(a, self.pick(MUTANT_SAMPLE='0.2', MUTANT_SEED='8'))

    def test_sample_does_not_move_when_names_are_added(self):
        a = self.pick(NAMES[:100], MUTANT_SAMPLE='0.3')
        b = self.pick(NAMES, MUTANT_SAMPLE='0.3')
        self.assertEqual(a, [n for n in b if n in NAMES[:100]])

    def test_zero_runs_only_changed(self):
        self.assertEqual(self.pick(MUTANT_SAMPLE='0'), [])

    def test_mutants_in_changed_files_always_run(self):
        code = self.file('x.cpp', 'int f(){\n#ifdef MUTANT_M5\n return 1;\n#endif\n#ifdef MOD_MUTANT_M9\n#endif\n}\n')
        other = self.file('y.cpp', 'int g(){\n#ifdef MUTANT_M6\n#endif\n}\n')
        got = self.pick(MUTANT_SAMPLE='0', changed=[code])
        self.assertEqual(got, ['M5', 'M9'])
        self.assertNotIn('M6', got)
        for seed in range(5):
            self.assertIn('M5', self.pick(MUTANT_SAMPLE='0.05', MUTANT_SEED=str(seed), changed=[code, other]))

    def test_prefix_is_not_a_match(self):
        code = self.file('x.cpp', '#ifdef MUTANT_M50\n#endif\n')
        self.assertEqual(self.pick(MUTANT_SAMPLE='0', changed=[code]), ['M50'])   # M5 is not named in it

    def test_changed_header_counts(self):
        header = self.file('x.h', '#ifdef MUTANT_M3\n#endif\n')
        self.assertEqual(self.pick(MUTANT_SAMPLE='0', changed=[header]), ['M3'])

    def test_changed_test_file_runs_its_whole_family(self):
        test, code = self.file('foo_test.cpp', 'int main(){}'), self.file('foo.cpp', 'int f(){}')
        self.assertEqual(self.pick(MUTANT_SAMPLE='0', sources=[test, code], changed=[test]), NAMES)
        self.assertEqual(self.pick(MUTANT_SAMPLE='0', sources=[test, code], changed=[code]), [])   # only by macro mention
        self.assertEqual(self.pick(MUTANT_SAMPLE='0', sources=[test, code], changed=[self.file('z_test.cpp', '')]), [])

    def test_unknown_changes_run_everything(self):
        self.assertIsNone(mutants.changed_files('no-such-ref-for-this-test'))
        self.assertEqual(mutants.select(NAMES, env={'MUTANT_SAMPLE': '0.1', 'MUTANT_BASE': 'no-such-ref-for-this-test'}, report=False), NAMES)

    def test_opt_is_in_the_mutant_compile_flags(self):
        self.assertIn(mutants.OPT, mutants.FLAGS)


if __name__ == '__main__':
    unittest.main()
