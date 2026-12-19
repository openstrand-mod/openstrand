"""Tests of layout_audit.py: it must count a raw address and an address offset, skip comments, strings and code-pin
rows, count a layout global written again in a module header, and fail a count that rose above the baseline."""
import tempfile
import unittest
from pathlib import Path

import layout_audit as audit

LAYOUT = 'namespace mod::game { namespace GameActorManager { constexpr uint64_t Slot=0x7bbb8c0,UnitCount=0x440; } }\n'


class AuditTest(unittest.TestCase):
    def tree(self, files):
        d = tempfile.TemporaryDirectory()
        for name, text in files.items(): (Path(d.name) / name).write_text(text)
        return d

    def test_counts_addresses_and_offsets(self):
        lits = audit.literals('auto m=read(base+0x7bbb8c0);auto n=read(m+0x440);uint8_t b=0xff;\n')
        self.assertEqual(sum(1 for _, a, _ in lits if a), 1)
        self.assertEqual(sum(1 for _, _, o in lits if o), 1)   # +0x7bbb8c0 is an address, +0x440 an offset, 0xff neither

    def test_offset_is_after_plus_or_minus_only(self):
        lits = audit.literals('x=y-0x20; z=0x20; w=v+ 0x88ull;')
        self.assertEqual([v for v, _, o in lits if o], [0x20, 0x88])

    def test_comments_strings_and_pins_do_not_count(self):
        text = ('// read *(image+0x7bbb8c0)+0x440\n/* 0x7c00128 */ const char* s="0x7bf4960+0x10";\n'
                'static const Table pins={{"lookup",0x23c60b0,{0x48,0x8b}},{0x22fa980,{0x40}}};\n')
        self.assertEqual([x for x in audit.literals(text) if x[1] or x[2]], [])

    def test_a_place_of_another_build_does_not_count(self):
        own = 'constexpr image::BuildOnly A{"xbox",0x45fce30},B={ "xbox" , 0x54a4dc8 };static const OnlyPin p{"step",{"epic",0x3a68a70},{0xe8}};\n'
        self.assertEqual([x for x in audit.literals(own) if x[1]], [])
        for raw in ('f("xbox",0x45fce30);', 'Pair p{"sort",0x45fce30};', 'g({"xbox",0x45fce30,1});', '{"xbox",base+0x45fce30}'):
            self.assertEqual(sum(1 for _, a, _ in audit.literals(raw) if a), 1, raw)

    def test_copies_of_a_layout_global(self):
        with self.tree({'gamelayout.h': LAYOUT, 'a.h': 'constexpr uint64_t Mine=0x7bbb8c0;\n', 'b.cpp': 'f(base+0x7bbb8c0);\n',
                        'b_test.cpp': 'f(0x7bbb8c0);\n', 'codepins.h': '{"x",0x7bbb8c0,{1}}\n'}) as d:
            values = audit.layout_values(d)
            self.assertEqual(values, {0x7bbb8c0: 'gamelayout.h'})
            self.assertEqual(audit.value_counts(values, d), {0x7bbb8c0: 2})

    def test_rise_fails_and_fall_passes(self):
        baseline = {'files': {'a.cpp': [2, 5]}, 'values': {'0x7bbb8c0': 3}}
        self.assertEqual(audit.compare({'a.cpp': [2, 5]}, {0x7bbb8c0: 3}, baseline), [])
        self.assertEqual(audit.compare({'a.cpp': [1, 0]}, {0x7bbb8c0: 0}, baseline), [])
        self.assertEqual(len(audit.compare({'a.cpp': [3, 5]}, {0x7bbb8c0: 3}, baseline)), 1)
        self.assertEqual(len(audit.compare({'a.cpp': [2, 6]}, {0x7bbb8c0: 4}, baseline)), 2)
        self.assertEqual(len(audit.compare({'new.cpp': [0, 1]}, {}, baseline)), 1)   # a new file starts at 0

    def test_file_counts_skip_tests(self):
        with self.tree({'a.cpp': 'g(p+0x10, base+0x2000000);\n', 'a_test.cpp': 'g(p+0x10);\n'}) as d:
            self.assertEqual(audit.file_counts(d), {'a.cpp': [1, 1]})


if __name__ == '__main__':
    unittest.main()
