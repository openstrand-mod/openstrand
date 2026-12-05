#!/usr/bin/env python3
"""Game-free tests for featuretext.py: mod/featuretext.h is in step with the launcher's option table (a changed title,
description, group or key in launcher/options_text.cpp, or a hand edit of the header, must fail the check), the first
sentence is cut right, and every launcher.ini key of the table is in the header."""
import re
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT/'tools'))
import featuretext  # noqa: E402


def stale(source_edit=None, header_edit=None):
    """True when the check would fail for an edited table or an edited header."""
    source = featuretext.SOURCE.read_text(encoding='utf-8')
    header = featuretext.TARGET.read_text(encoding='utf-8')
    if source_edit:
        old, new = source_edit
        assert old in source, old
        source = source.replace(old, new, 1)
    if header_edit:
        old, new = header_edit
        assert old in header, old
        header = header.replace(old, new, 1)
    with tempfile.TemporaryDirectory() as d:
        path = Path(d)/'options_text.cpp'
        path.write_text(source, encoding='utf-8')
        return featuretext.render(featuretext.entries(path)) != header


class FeatureText(unittest.TestCase):
    def test_header_is_current(self):
        self.assertFalse(stale(), 'run python3 tools/featuretext.py')

    def test_every_ini_key_is_in_the_header(self):
        header = featuretext.TARGET.read_text(encoding='utf-8')
        keys = set(re.findall(r'^\s*\{"[^"]*","([^"]+)",', featuretext.SOURCE.read_text(encoding='utf-8'), re.M))
        self.assertGreater(len(keys), 50)
        for key in keys:
            self.assertIn(f'{{"{key}",', header)

    def test_first_sentence(self):
        f = featuretext.first_sentence
        self.assertEqual(f('One. Two.'), 'One.')
        self.assertEqual(f('Only one sentence.'), 'Only one sentence.')
        self.assertEqual(f('No stop'), 'No stop')
        self.assertEqual(f('Press F4. Then'), 'Press F4.')

    def test_changed_table_fails(self):
        self.assertTrue(stale(('"Your name"', '"Your nickname"')))                       # a title
        self.assertTrue(stale(('"The name the other players see with your character."', '"Another."')))   # a description
        self.assertTrue(stale(('"name","Your name"', '"name2","Your name"')))            # a key
        self.assertTrue(stale(('// ---- Play\n', '// ---- Start\n')))                     # a group

    def test_hand_edited_header_fails(self):
        self.assertTrue(stale(header_edit=('"Your name"', '"Your nickname"')))
        self.assertTrue(stale(header_edit=('{"name",', '{"nom",')))

    def test_second_sentence_changes_nothing(self):
        self.assertFalse(stale(('everyone plays the same story. A friend who joins',
                                'everyone plays the same story. Any friend who joins')))


if __name__ == '__main__':
    unittest.main()
