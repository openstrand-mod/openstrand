"""ui_game.py's reading of the game's counted UI strings (the script itself is native Windows: its functions are taken from the source)."""
import struct, unittest
from pathlib import Path

SOURCE = (Path(__file__).resolve().parent.parent / 'kit/ui_game.py').read_text()


def functions(memory):
    scope = {'struct': struct, 'rd': lambda at, n: memory[at:at + n]}
    start = SOURCE.index('def counted('); exec(SOURCE[start:SOURCE.index('\nif len(sys.argv)', start)], scope)
    return scope


def string(text, after=''):
    return struct.pack('<IIII', 1, 7, len(text), 0) + (text + '\0' + after).encode('utf-16-le')


class CountedStrings(unittest.TestCase):
    def test_a_short_label_is_not_lost_to_the_text_left_behind_it(self):
        self.assertEqual(functions(string('Go', 'an older and longer label\0'))['text'](0), 'Go')

    def test_a_body_of_several_lines(self):
        self.assertEqual(functions(string('Online now: 2\nHost Sam'))['text'](0), 'Online now: 2\nHost Sam')

    def test_bytes_that_are_no_counted_string(self):
        counted = functions(b'')['counted']
        for raw in (b'', b'\0' * 64, b'\xff' * 64, string('Go')[:-2], struct.pack('<IIII', 1, 7, 3, 0) + 'Go\0\0'.encode('utf-16-le') + b'x\0'):
            self.assertIsNone(counted(raw), raw)

    def test_the_search_still_reads_a_string_without_a_good_count(self):
        self.assertEqual(functions(b'\0' * 16 + 'Close\0'.encode('utf-16-le'))['text'](0), 'Close')


if __name__ == '__main__': unittest.main()
