"""Tests of codepatch_audit.py: a call in a feature file fails, the backend, the tests, comments and strings do not."""
import tempfile
import unittest
from pathlib import Path

import codepatch_audit as audit


class AuditTest(unittest.TestCase):
    def tree(self, files):
        d = tempfile.TemporaryDirectory()
        for name, text in files.items(): (Path(d.name) / name).write_text(text)
        return d

    def test_feature_call_counts(self):
        with self.tree({'a.cpp': 'void f(){DWORD o;VirtualProtect(p,4,PAGE_EXECUTE_READWRITE,&o);}\n',
                        'b.h': 'inline void g(){FlushInstructionCache(h,p,4);}\nvoid* q=VirtualAlloc(0,1,0,0);\n'}) as d:
            self.assertEqual(audit.uses(d), [('a.cpp', 1, 'VirtualProtect'), ('b.h', 1, 'FlushInstructionCache'), ('b.h', 2, 'VirtualAlloc')])

    def test_backend_tests_comments_and_strings_do_not(self):
        with self.tree({'codepatch.cpp': 'VirtualProtect(p,4,0,&o);\n', 'x_test.cpp': 'VirtualAlloc(0,1,0,0);\n',
                        'c.cpp': '// VirtualProtect here\nconst char* s="VirtualFree";\n/* FlushInstructionCache */\n'}) as d:
            self.assertEqual(audit.uses(d), [])

    def test_allowed_uses_are_counted(self):
        found = [('safecopy.inc', 79, 'VirtualProtect'), ('safecopy.inc', 90, 'VirtualProtect'), ('x.cpp', 1, 'VirtualAlloc')]
        self.assertEqual(audit.unexplained(found), [('safecopy.inc', 90, 'VirtualProtect'), ('x.cpp', 1, 'VirtualAlloc')])


if __name__ == '__main__':
    unittest.main()
