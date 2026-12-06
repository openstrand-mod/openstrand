"""Tests of mutant_audit.py: it must catch a guard nothing runs, a name stranded after `&& echo`, a name a Makefile
mentions but `make test` does not reach, a stale known-gap line, and still accept a family runner built from parts."""
import tempfile
import unittest
from pathlib import Path

import mutant_audit as audit

SOURCES = {'MUTANT_CONFIG_A': 'a.cpp', 'MUTANT_CONFIG_B': 'a.cpp', 'MOD_MUTANT_NET_C': 'b.cpp', 'MUTANT_GEAR_BACKPACK_D': 'c.cpp'}
RUN = 'python3 -B mutants.py --sources "a.cpp" --prefix build/m- CONFIG_A CONFIG_B && echo KILLED the config mutants\n' \
      'g++ -DMOD_MUTANT_NET_C x.cpp\n'


class AuditTest(unittest.TestCase):
    def check(self, sources, expansion, makefile='', known=(), scripts=None):
        with tempfile.TemporaryDirectory() as d:
            for name, text in (scripts or {}).items(): (Path(d) / name).write_text(text)
            return audit.audit(sources, audit.clean(expansion), makefile, known, d)

    def test_all_run(self):
        self.assertEqual(self.check({k: v for k, v in SOURCES.items() if 'GEAR' not in k}, RUN), ([], [], []))

    def test_unlisted_mutant_is_found(self):
        sources = dict(SOURCES, MUTANT_CONFIG_NEW='a.cpp')
        unrun, unreachable, stale = self.check({k: v for k, v in sources.items() if 'GEAR' not in k}, RUN)
        self.assertEqual((unrun, unreachable, stale), (['MUTANT_CONFIG_NEW'], [], []))

    def test_name_after_echo_is_not_run(self):
        text = RUN.replace('CONFIG_B && echo KILLED the config mutants', '&& echo KILLED the config mutants CONFIG_B')
        unrun, _, _ = self.check({'MUTANT_CONFIG_B': 'a.cpp'}, text)
        self.assertEqual(unrun, ['MUTANT_CONFIG_B'])

    def test_named_in_a_makefile_but_not_reached(self):
        unrun, unreachable, _ = self.check({'MUTANT_CARGO_Z': 'c.cpp'}, RUN, makefile='cargo-test:\n\tmutants.py CARGO_Z\n')
        self.assertEqual((unrun, unreachable), ([], ['MUTANT_CARGO_Z']))

    def test_family_runner_built_from_parts(self):
        script = {'test_x.py': "families=[('gear',['backpack_d'])]; macro='MUTANT_'+family.upper()"}
        unrun, _, _ = self.check({'MUTANT_GEAR_BACKPACK_D': 'c.cpp'}, 'python3 -B test_x.py\n', scripts=script)
        self.assertEqual(unrun, [])
        unrun, _, _ = self.check({'MUTANT_GEAR_BACKPACK_E': 'c.cpp'}, 'python3 -B test_x.py\n', scripts=script)
        self.assertEqual(unrun, ['MUTANT_GEAR_BACKPACK_E'])

    def test_stale_known_gap(self):
        _, _, stale = self.check({'MUTANT_CONFIG_A': 'a.cpp'}, RUN, known={'MUTANT_CONFIG_A'})
        self.assertEqual(stale, ['MUTANT_CONFIG_A'])

    def test_defined_reads_sources_and_headers(self):
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / 'a.cpp').write_text('#ifndef MUTANT_ONE\n#endif\n#ifdef MOD_MUTANT_TWO\n#endif\n')
            (Path(d) / 'a.h').write_text('#ifdef MUTANT_THREE\n#endif // MUTANT_\n')
            (Path(d) / 'notes.txt').write_text('MUTANT_FOUR')
            self.assertEqual(sorted(audit.defined([d])), ['MOD_MUTANT_TWO', 'MUTANT_ONE', 'MUTANT_THREE'])


if __name__ == '__main__':
    unittest.main()
