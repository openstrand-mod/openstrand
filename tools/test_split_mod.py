#!/usr/bin/env python3
"""Game-free checks for the mechanical Runtime extraction prototype."""
import tempfile
import unittest
from pathlib import Path

from split_mod import GROUPS, split


def fixture():
    methods = ''.join('    void ' + name + '() { /* { } */ }\n' for _, name in GROUPS)
    return '''#include <string>
namespace {
const diag::Host* diagnosticHost=nullptr;
std::string error;
std::mutex lifecycle;
struct PadShared {int value=0;};
PadShared padShared;
struct Cache {int value=0;};
struct Runtime final:ds::Transport {
    struct LifeMember {int value=0;};
    static constexpr unsigned Limit=3;
''' + methods + '''    bool defaults(const char* text="stopped",bool yes=true,int count=0) const {return yes&&count&&text;}
    void braces(const std::string& name={}) {auto local=[] {return "}";};(void)name;(void)local;}
    std::vector<LifeMember> members(){return {};}
    static int& localStatic(){static int value=0;return value;}
    template<class T>
    T identity(T value){return value;}
#ifdef MOD_FAKE_NETWORK
    void fakeOnly(){static int value=0;(void)value;}
#endif
    void mutant(){
#ifdef MOD_MUTANT_EXAMPLE
        changed();
#else
        original();
#endif
    }
    ~Runtime() {cleanup();}
};
Runtime* runtime=nullptr;
}
extern "C" {
MOD_API int example(){return 1;}
}
'''


class SplitTest(unittest.TestCase):
    def generate(self, text):
        with tempfile.TemporaryDirectory() as tmp:
            return split(text, Path(tmp))[0]

    def test_bodies_defaults_types_and_lifetime(self):
        files = self.generate(fixture())
        header = files['runtime.h']
        body = files['mod_runtime_tick.cpp']
        self.assertIn('text="stopped",bool yes=true,int count=0', header)
        self.assertIn('Runtime::defaults(const char* text,bool yes,int count) const', body)
        self.assertIn('Runtime::braces(const std::string& name) {auto local=[] {return "}";};', body)
        self.assertIn('std::vector<Runtime::LifeMember> Runtime::members()', body)
        self.assertIn('Runtime::~Runtime() {cleanup();}', body)
        self.assertIn('int& Runtime::localStatic(){static int value=0;return value;}', body)
        self.assertIn('T identity(T value){return value;}', header)
        self.assertIn('void fakeOnly(){static int value=0;(void)value;}', header)
        self.assertNotIn('MOD_MUTANT_EXAMPLE', header)
        self.assertIn('#ifdef MOD_MUTANT_EXAMPLE\n        changed();\n#else\n        original();\n#endif', body)
        self.assertEqual(''.join(files.values()).count('static int value=0;'), 2)
        self.assertNotIn('\n    Runtime();', header)  # preserve implicit value initialization
        self.assertIn('MOD_API int example(){return 1;}', files['mod.cpp'])
        self.assertLess(files['mod.cpp'].index('PadShared padShared'), files['mod.cpp'].index('Runtime* runtime'))

    def test_reapply_a_branch_edit_changes_only_owning_part(self):
        original = fixture()
        edited = original.replace('void noteHandshake() { /* { } */ }',
                                  'void noteHandshake() { /* branch edit */ changed(); }')
        before, after = self.generate(original), self.generate(edited)
        self.assertEqual([name for name in before if before[name] != after[name]], ['mod_runtime_spawn.cpp'])

    def test_missing_boundary_refuses(self):
        with self.assertRaisesRegex(ValueError, 'missing or ambiguous feature boundary'):
            self.generate(fixture().replace('void tickOnce()', 'void renamedTick()'))

    def test_included_class_fragment_keeps_one_copy_of_body(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            fragment = '    int field=0;\n    void fragmentMethod(){\n#ifdef MUTANT_FRAGMENT\n        changed();\n#endif\n    }\n'
            (root/'example_glue.inc').write_text(fragment)
            source = fixture().replace('    ~Runtime()', '#include "example_glue.inc"\n    ~Runtime()')
            files, _, _ = split(source, root)
            self.assertIn('#include "example_glue.inc"', files['runtime.h'])
            self.assertEqual(files['example_glue.inc'], '    int field=0;\n    void fragmentMethod();\n')
            self.assertIn('void Runtime::fragmentMethod(){\n#ifdef MUTANT_FRAGMENT\n        changed();\n#endif\n    }', files['mod_runtime_tick.cpp'])
            self.assertEqual(''.join(files.values()).count('#ifdef MUTANT_FRAGMENT'), 1)


if __name__ == '__main__':
    unittest.main()
