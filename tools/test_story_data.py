#!/usr/bin/env python3
"""Game-free test of tools/check_story_data.py: the real data passes, and every mutant (a copy of data/story with one
deliberate defect) must fail with the message of the check that owns it. Each mutant is signed again in manifest.txt, so only
the check under test can reject it; one more mutant changes a file without signing it."""
import hashlib
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(ROOT / 'mod'))
import check_story_data as csd  # noqa: E402
from mutants import parallel  # noqa: E402

DATA = ROOT / 'data' / 'story'


def line(text, prefix):
    """The first line that starts with prefix, as (start, end) offsets."""
    start = text.index(prefix)
    return start, text.index('\n', start)


def replace_line(text, prefix, fn):
    a, b = line(text, prefix)
    return text[:a] + fn(text[a:b]) + text[b:]


def cols(fn_cols):
    return lambda s: '\t'.join(fn_cols(s.split('\t')))


def set_col(i, v):
    def f(c):
        c[i] = v
        return c
    return cols(f)


def swap_lines(text, p1, p2):
    a, b = line(text, p1)
    c, d = line(text, p2)
    l1, l2 = text[a:b], text[c:d]
    return text.replace(l1, '\0', 1).replace(l2, l1, 1).replace('\0', l2, 1)


GUID_B = 'b3b1f2a0-0000-4000-8000-000000000001'

# name: (file, mutation of its text, expected part of an error message)
MUTANTS = {
    'guid-bad-char': ('cutscenes.txt', lambda t: replace_line(t, 'cs00_s00110\t', set_col(1, '97b32a84-c490-6f49-b4b8-95e3b57ebc4g')),
                      'bad GUID'),
    'guid-upper-case': ('cutscenes.txt', lambda t: replace_line(t, 'cs00_s00110\t', set_col(1, '97B32A84-C490-6F49-B4B8-95E3B57EBC40')),
                        'bad GUID'),
    'guid-short': ('movies.txt', lambda t: replace_line(t, 'sq_cs04_s01100\t', set_col(1, '376d3803-4680-7748-b917')), 'bad GUID'),
    'cut-guid-twice': ('cutscenes.txt', lambda t: replace_line(t, 'cs00_s00200\t', set_col(1, '97b32a84-c490-6f49-b4b8-95e3b57ebc40')),
                       'duplicate GUID'),
    'cut-row-missing': ('cutscenes.txt', lambda t: replace_line(t, 'cs00_s00220\t', lambda s: '# gone'), 'rows, expected 611'),
    'cut-bad-orders': ('cutscenes.txt', lambda t: replace_line(t, 'cs00_s00200\t', set_col(2, 'one')), 'bad orders or episode'),
    'demo-short-row': ('demo-scenes.txt', lambda t: replace_line(t, 'cs00_s00100\t', lambda s: s.rsplit('\t', 1)[0]), 'columns, expected 20'),
    'demo-bad-trig': ('demo-scenes.txt', lambda t: replace_line(t, 'cs00_s00100\t', set_col(11, 'teleport')), 'unknown class, trig or setter'),
    'demo-bad-flag': ('demo-scenes.txt', lambda t: replace_line(t, 'cs00_s00100\t', set_col(12, '2')), 'not 0 or 1'),
    'demo-name-twice': ('demo-scenes.txt', lambda t: replace_line(t, 'cs00_s00200\t', set_col(0, 'cs00_s00100')), 'duplicate row name'),
    'demo-fact-name-split': ('demo-scenes.txt', lambda t: replace_line(t, 'cs00_s00200\t', set_col(6, '73f50004-48f8-284f-8531-58c3f7b86199')),
                             'two names'),
    'roots-unsorted': ('cut-roots.txt', lambda t: swap_lines(t, '463d1300-', '6c4c2a00-'), 'not sorted'),
    'roots-demo-row-range': ('cut-roots.txt', lambda t: replace_line(t, '463d1300-', set_col(5, '5000')), 'out of range'),
    'roots-bad-class': ('cut-roots.txt', lambda t: replace_line(t, '463d1300-', set_col(3, 'cutscene')), 'bad row'),
    'mirror-owner-row-range': ('mirror-facts.txt', lambda t: replace_line(t, 'ab55a33f-', set_col(6, '9999')), 'is not a demo row'),
    'mirror-bad-class': ('mirror-facts.txt', lambda t: replace_line(t, 'ab55a33f-', set_col(3, 'Z')), 'bad kind, class or flag'),
    'mirror-has-play-fact': ('mirror-facts.txt', lambda t: replace_line(t, 'ab55a33f-', set_col(0, '73f50004-48f8-284f-8531-58c3f7b86199')),
                             'also a mirror fact'),
    'review-unknown-key': ('demo-review.txt', lambda t: replace_line(t, 'cca2f852-', set_col(0, GUID_B)), 'neither a play fact'),
    'review-bad-verdict': ('demo-review.txt', lambda t: replace_line(t, 'cca2f852-', set_col(2, 'maybe')), 'unknown verdict'),
    'place-bad-name': ('places.txt', lambda t: t.replace('\nmknot ', '\nMKnot ', 1), 'bad place line'),
    'place-twice': ('places.txt', lambda t: t.replace('\nlake-knot ', '\nmknot ', 1), 'duplicate place name'),
    'area-undeclared': ('test-areas.txt', lambda t: t.replace('\ndocs/*                                 none', '\ndocs/* nowhere', 1),
                        'not declared'),
    'inc-byte': ('native/story_catalogue.inc', lambda t: t.replace('ST_CUT("cs00_s00110", "", "0", 0x84,', 'ST_CUT("cs00_s00110", "", "0", 0x85,', 1),
                 'ST_CUT row 0'),
    'inc-demo-flag': ('native/story_catalogue.inc', lambda t: t.replace('ST_DEMO("cs00_s00100", 1, "0", 0, "ldf_00010_Cs00S00100_play", 0, 0, 10, 3,',
                                                                    'ST_DEMO("cs00_s00100", 1, "0", 0, "ldf_00010_Cs00S00100_play", 0, 0, 10, 2,', 1),
                      'ST_DEMO row 0'),
    'inc-crc': ('native/story_catalogue.inc', lambda t: t.replace('ST_MFCRC(0x9e75c079u)', 'ST_MFCRC(0x9e75c07au)'), 'crc'),
    'inc-row-dropped': ('native/story_catalogue.inc', lambda t: replace_line(t, 'ST_MOVIE("sq_cs04_s01100"', lambda s: '// gone'),
                        'ST_MOVIE: 53 rows'),
    'header-missing': ('movies.txt', lambda t: t.split('\n', 1)[1], 'provenance header'),
    'header-wrong-commit': ('movies.txt', lambda t: t.replace('@937adbe', '@0000000', 1), 'provenance header'),
}


def copy_data(target):
    shutil.copytree(DATA, target)


def sign(folder, name):
    """Write the sha256 of the (changed) body of `name` into manifest.txt."""
    raw = (folder / name).read_text(encoding='ascii')
    digest = hashlib.sha256('\n'.join(csd.body_lines(raw)).encode('ascii')).hexdigest()
    manifest = folder / 'manifest.txt'
    lines = manifest.read_text(encoding='ascii').split('\n')
    for i, ln in enumerate(lines):
        if ln.startswith(name + '\t'):
            f = ln.split('\t')
            lines[i] = '\t'.join([f[0], f[1], digest])
    manifest.write_text('\n'.join(lines), encoding='ascii')


def run_mutant(name):
    path, mutate, expect = MUTANTS[name]
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp) / 'story'
        copy_data(folder)
        before = (folder / path).read_text(encoding='ascii')
        after = mutate(before)
        assert after != before, f'mutant {name} did not change {path}'
        (folder / path).write_text(after, encoding='ascii')
        if not name.startswith('header-'):
            sign(folder, path)
        errors = csd.check(folder)
    assert errors, f'story data mutant survived: {name}'
    assert any(expect in e for e in errors), f'mutant {name} failed for another reason: {errors[:3]} (wanted {expect!r})'
    return name


class StoryData(unittest.TestCase):
    def test_real_data_passes(self):
        self.assertEqual(csd.check(DATA), [])

    def test_counts_are_pinned(self):
        self.assertEqual(csd.COUNTS['cutscenes.txt'], 611)
        self.assertEqual(csd.COUNTS['mirror-facts.txt'], 158)

    def test_guid_bytes(self):
        # the first three groups are little-endian (the game's own layout; the lists print Windows text)
        self.assertEqual(csd.guid_bytes('97b32a84-c490-6f49-b4b8-95e3b57ebc40').hex(), '842ab397 90c4 496f b4b895e3b57ebc40'.replace(' ', ''))

    def test_changed_file_without_signature_fails(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp) / 'story'
            copy_data(folder)
            p = folder / 'cutscenes.txt'
            p.write_text(p.read_text(encoding='ascii').replace('cs00_s00110', 'cs00_s00111', 1), encoding='ascii')
            self.assertTrue(any('sha256' in e for e in csd.check(folder)))

    def test_unlisted_file_fails(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp) / 'story'
            copy_data(folder)
            (folder / 'extra.txt').write_text('x\n', encoding='ascii')
            self.assertTrue(any('differ from the folder' in e for e in csd.check(folder)))

    def test_mutants(self):
        names = list(MUTANTS)
        self.assertEqual(list(parallel(run_mutant, names)), names)


if __name__ == '__main__':
    unittest.main(verbosity=1)
