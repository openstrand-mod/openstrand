"""Every literal `ds ... cmd FILE VERB` in the kit names a dotted command file the mod reads (puppet.cargo, puppet.ui ...).

A bare verb as the file (shelfmoves wrote `cmd wcargo posts ...`) is a file the mod never reads: the next command to it
waits ten seconds and fails 'still pending; mod not ticking?'."""
import re
import unittest
from pathlib import Path

KIT = Path(__file__).resolve().parent.parent / 'kit'
CMD = re.compile(r"""['"]cmd['"],\s*['"]([^'"]+)['"]""")


class CommandFiles(unittest.TestCase):
    def test_every_literal_cmd_file_is_a_dotted_command_file(self):
        bad = []
        for path in sorted(KIT.glob('*.py')):
            for n, line in enumerate(path.read_text().splitlines(), 1):
                for name in CMD.findall(line):
                    if '.' not in name:
                        bad.append(f'{path.name}:{n}: {name}')
        self.assertEqual(bad, [])

    def test_the_guard_sees_the_old_shelfmoves_line(self):
        self.assertEqual(CMD.findall("ds(slot, 'cmd', 'wcargo', 'posts', 'near', str(radius))"), ['wcargo'])


if __name__ == '__main__':
    unittest.main()
