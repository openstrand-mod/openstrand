#!/usr/bin/env python3
"""Game-free tests for buildmap.py's pin resolution (--check): a pin whose RVA is a named constant (plain, namespace- or
struct-qualified, through a namespace alias, enum, #define, arithmetic, defined in an included header) gets its value;
what cannot be resolved (unknown, ambiguous) is None, never silently dropped; and every pin of the real mod/ resolves,
except the one whose RVA is a runtime value (a struct member)."""
import re
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT/'tools'))
sys.path.insert(0, str(ROOT/'mod'))
import buildmap  # noqa: E402
from layout_audit import strip  # noqa: E402

H = '''#pragma once
namespace mod::a {
constexpr uint64_t Fn=0x100,Other=Fn+0x10,Dup=0x1;
namespace Sub {constexpr uint64_t Deep=0x200;}
struct S {static constexpr uint64_t Slot=0x300;};
enum E {Alpha=0x40,Beta};
}
namespace mod::b {constexpr uint64_t Dup=0x2;}
#define MACRO_RVA 0x500
'''
C = '''#include "h.h"
namespace A=mod::a::Sub;
namespace mod::a {
namespace {constexpr uint64_t Local=0x600,Fn2=Fn*2;}
const codepins::Table t={{"x",Fn,{0x48,-1}},{"y",Sub::Deep,{0x1}},{"z",Fn+5,{0x2}},{"w",A::Deep,{0x3}},{"v",Missing,{0x4}},{"u",Dup,{0x5}}};
}
'''


class Pins(unittest.TestCase):
    def setUp(self):
        self.t = tempfile.TemporaryDirectory()
        r = Path(self.t.name)
        (r/'h.h').write_text(H)
        (r/'c.cpp').write_text(C)
        self.c = buildmap.constants(r, strip)

    def tearDown(self):
        self.t.cleanup()

    def val(self, ex, f='c.cpp'):
        return buildmap.resolve(ex, f, *self.c)

    def test_forms(self):
        for ex, v in [('0x10', 0x10), ('Fn', 0x100), ('Other', 0x110), ('Fn+5', 0x105), ('Sub::Deep', 0x200), ('mod::a::Sub::Deep', 0x200),
                      ('S::Slot', 0x300), ('Alpha', 0x40), ('Beta', None), ('MACRO_RVA', 0x500), ('A::Deep', 0x200), ('Local', 0x600),
                      ('Fn2', 0x200), ('(Fn+0x10)*2', 0x220), ('Fn|1', 0x101), ('Fn<<4', 0x1000), ('0x10ULL', 0x10)]:
            self.assertEqual(self.val(ex), v, ex)

    def test_unresolved(self):
        for ex in ('Missing', 'Fn+Missing', 'Fn-0x1000', 'foo()', 'Fn+', 'Sub::Nope'):
            self.assertIsNone(self.val(ex), ex)

    def test_ambiguous_name_is_settled_by_scope_or_left_unresolved(self):
        self.assertEqual(self.val('Dup'), 0x1)         # c.cpp opens mod::a only
        self.assertIsNone(self.val('Dup', 'h.h'))      # h.h opens mod::a and mod::b

    def test_pin_regex_takes_names_not_tables_of_other_things(self):
        got = [m.group(2) for m in buildmap._PIN.finditer(C)]
        self.assertEqual(got, ['Fn', 'Sub::Deep', 'Fn+5', 'A::Deep', 'Missing', 'Dup'])
        self.assertEqual(buildmap._PIN.findall('{"s1",false,{}} {"a",0x10,{0x1,-1}}')[0][1], '0x10')
        self.assertEqual(len(buildmap._PIN.findall('{"s1",false,{}} {"a",0x10,{0x1,-1}}')), 1)

    def test_pin_with_other_builds_bytes(self):
        text = ('{"a",0x10,{0x1,-1}}, {"b",Fn,{0x48,0x85},{{"xbox",{0x40,-1,0x53}},{"epic",{0x2}}}},'
                ' {"c",0x20,{0x3},{{"xbox",{0x4}}}}')
        ms = list(buildmap._PIN.finditer(text))
        self.assertEqual([m.group(1) for m in ms], ['a', 'b', 'c'])
        self.assertEqual(buildmap.pin_bytes(ms[1].group(3)), [0x48, 0x85])
        self.assertEqual(buildmap.pin_builds(ms[0]), {})
        self.assertEqual(buildmap.pin_builds(ms[1]), {'xbox': [0x40, -1, 0x53], 'epic': [2]})
        self.assertEqual(buildmap.pin_builds(ms[2]), {'xbox': [4]})

    def test_absent_by_design(self):
        m = next(buildmap._PIN.finditer('{"steam stats",0x30,{0x48,0x8b},{{"xbox",{}}}}'))
        self.assertEqual((m.group(1), buildmap.pin_builds(m)), ('steam stats', {'xbox': []}))

    def test_build_names_survive_the_stripping(self):
        from layout_audit import strip
        text = ('// {"xbox",0x1111111}\nconstexpr image::BuildOnly Hook{"xbox",0x2222222},Slot={"xbox",0x3333333};\n'
                'const codepins::OnlyPin a{"hook",Hook,{0x48,-1}},b{"call",image::BuildOnly{"xbox",0x4444444},{0xe8}};\n'
                'static const std::vector<codepins::OnlyPin> v={{"row",{"xbox",0x5555555},{0x90,0x91}}};')
        code = buildmap.keep_build_names(text, strip(text))
        self.assertEqual(len(code), len(text))
        self.assertNotIn('0x1111111', code)
        places = []
        self.assertEqual(buildmap.address_literals(code, 0x8000000, places), [])
        self.assertEqual(sorted(v for _, v in places), [0x2222222, 0x3333333, 0x4444444, 0x5555555])
        named = buildmap.only_constants(code)
        self.assertEqual(named, {'Hook': ('xbox', 0x2222222), 'Slot': ('xbox', 0x3333333)})
        self.assertEqual(buildmap.only_pins(text, named), [('hook', 'xbox', 0x2222222, [0x48, -1]),
                         ('call', 'xbox', 0x4444444, [0xe8]), ('row', 'xbox', 0x5555555, [0x90, 0x91])])

    def test_build_only_places_are_not_literals(self):
        code = ('constexpr uint64_t Hook=0x2c00000; constexpr image::BuildOnly XblHook{"xbox",0x26a363f},Svc{ "xbox" , 0x3B7FF70 };\n'
                'const codepins::OnlyPin p{"hook",image::BuildOnly{"epic",0x1234},{0xe8}}; auto a=0x2b00000+1;')
        places = []
        self.assertEqual(buildmap.address_literals(code, 0x8000000, places), [0x2c00000, 0x2b00000])
        self.assertEqual(places, [('xbox', 0x26a363f), ('xbox', 0x3b7ff70), ('epic', 0x1234)])

    def test_raw_byte_checks_are_found_named_and_counted(self):
        d = Path(self.t.name)/'raw'
        d.mkdir()
        (d/'a.cpp').write_text(
            'bool f(S& s){\n'
            '    if(!codepins::differs(s,"alpha",0x100,{0x48,0x89}).empty())return false;\n'
            '    static const uint8_t want[2]={1,2};\n'
            '    if(!mod::codepins::differs(s,"beta, with comma",Fn+4,want,2).empty())return false;\n'
            '    if(!codepins::differs(s,somePin).empty())return false;\n'                      # the Pin form: not raw
            '    // codepins::differs(s,"gone",1,{1})\n'                                           # a comment
            '#ifdef MUTANT_X\n'
            '    codepins::differs(s,"mutant only",0x1,{0x1});\n'
            '#else\n'
            '    codepins::differs(s,"gamma",0x1,std::vector<int16_t>{0x1,-1});\n'
            '#endif\n'
            '#ifndef MUTANT_Y\n'
            '    codepins::differs(s,"delta",0x1,want,2);\n'
            '#else\n'
            '    codepins::differs(s,"mutant else",0x1,want,2);\n'
            '#endif\n}\n')
        (d/'a_test.cpp').write_text('codepins::differs(s,"test",1,{1});\n')
        (d/'codepins.h').write_text('inline std::string differs(s,"x",1,{1}){}\ncodepins::differs(s,"decl",1,{1});')
        got = buildmap.raw_byte_checks(d)
        self.assertEqual([(f, n, kind) for f, line, n, kind in got],
                         [('a.cpp', '"alpha"', 'literal bytes'), ('a.cpp', '"beta, with comma"', 'byte array want'),
                          ('a.cpp', '"gamma"', 'literal bytes'), ('a.cpp', '"delta"', 'byte array want')])
        self.assertEqual([line for f, line, n, kind in got], [2, 4, 10, 13])

    def test_real_mod_raw_byte_checks_are_reported(self):
        raw = buildmap.raw_byte_checks()
        self.assertTrue(all(name.startswith('"') or name for _, _, name, _ in raw))
        self.assertEqual(len(raw), len(set((f, line, name) for f, line, name, _ in raw)))
        for f, line, name, kind in raw:
            self.assertNotIn('_test', f)

    def test_real_mod_pins_all_resolve(self):
        root = ROOT/'mod'
        c = buildmap.constants(root, strip)
        n, bad = 0, []
        for f in sorted(root.glob('*.[ch]*')):
            if '_test' in f.name or f.name.startswith('buildmap_') or f.suffix == '.py':
                continue
            for m in buildmap._PIN.finditer(f.read_text(errors='replace')):
                n += 1
                if buildmap.resolve(m.group(2), f.name, *c) is None:
                    bad.append(m.group(2))
        self.assertEqual(bad, ['sites.framePattern'])
        self.assertGreater(n, 400)
        self.assertEqual(buildmap.resolve('BossCalls::Teleport', 'bossmirror.cpp', *c), 0x22f8d90)
        self.assertEqual(buildmap.resolve('G::FadeOut', 'movefade.cpp', *c), 0x30549a0)
        self.assertEqual(buildmap.resolve('SuccessOther+5', 'delivery.cpp', *c), 0x33b8c80 + 5)


if __name__ == '__main__':
    unittest.main()
