"""What the proxy's hooks read is never destroyed (redirect.cpp `forever`): other modules call through the hooks while the
process ends, after this module's destructors. A file-level object with a destructor in redirect.cpp must be a reference made
by forever<>()."""
from pathlib import Path
import re
import unittest

HERE = Path(__file__).parent
OWNERS = r'std::(?:vector|map|set|unordered_map|unordered_set|deque|list|string|wstring|function|unique_ptr|shared_ptr)\b'
CLASSES = r'redirect::(?:Policy|ModulePolicy|ObjectPolicy|NetPolicy|Throttle|trace::Observer|reload::\w+|frame_cap::Cap|kbm::\w+|pad::Overlay)\b'


def unsafe(source):
    """File-level definitions of objects with a destructor: at the start of a line, no reference, no parameter list."""
    found = []
    for line in source.splitlines():
        if re.match(r'(?:static )?(?:%s|%s)[^()&;=]*\s\w+(?:\s*,\s*\w+)*\s*(?:;|=|\{)' % (OWNERS, CLASSES), line):
            found.append(line)
    return found


class ExitSafe(unittest.TestCase):
    def test_no_destroyed_object(self):
        source = (HERE/'redirect.cpp').read_text(encoding='utf-8')
        self.assertEqual(unsafe(source), [])
        self.assertIn('std::vector<Entry>& entries=forever<std::vector<Entry>>();', source)

    def test_the_old_form_is_found(self):
        for old in ('std::vector<Entry> entries;', 'redirect::Policy policy;', 'std::set<std::wstring> seen_objects;', 'std::string hot_a,hot_b;'):
            self.assertEqual(unsafe('\n' + old + '\n'), [old])
        self.assertEqual(unsafe('std::wstring env(const wchar_t* key) {'), [])


if __name__ == '__main__':
    unittest.main()
