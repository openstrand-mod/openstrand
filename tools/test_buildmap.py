#!/usr/bin/env python3
"""Game-free tests of tools/buildmap.py's gap rule (Builder.bracketed): code between two runs of one shift is taken
whole only when every byte that differs is a displacement reaching the same place through the map. Fake images, no
executable: a gap holding a moved rip-relative load, a jump table's image-relative constant and an image-base lea."""
import os
import struct
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from buildmap import PE, Builder, to_build, matching_blocks  # noqa: E402
import hashlib  # noqa: E402
import tempfile  # noqa: E402


class Image:
    """A PE stand-in: raw(rva, n) over one flat image."""
    def __init__(self, size):
        self.d, self.sizeimage = bytearray(size), size

    def raw(self, rva, n):
        return bytes(self.d[rva:rva + n]) if 0 <= rva and rva + n <= len(self.d) else None

    def put(self, rva, b):
        self.d[rva:rva + len(b)] = b


SHIFT, DATA_SHIFT = 0x20, 0x100
CODE_A, GAP, CODE_C, DATA = (0x1000, 0x100), (0x1100, 0x100), (0x1200, 0x100), (0x8000, 0x100)


def rip(at, length, target):
    return struct.pack('<i', target - (at + length))


def images(load_off=0, header=True):
    """Both builds: two code runs and a data run around one gap; the gap holds a rip-relative load of the data run
    (moved by the data run's other shift), an image-base lea and a jump table entry naming an RVA in the gap."""
    P, B = Image(0x10000), Image(0x10000)
    for img, s, d in ((P, 0, 0), (B, SHIFT, DATA_SHIFT)):
        for lo, n in (CODE_A, GAP, CODE_C):
            img.put(lo + s, bytes((lo + i) & 0x7f for i in range(n)))      # the same filler in both builds
        img.put(DATA[0] + d, b'data' * 0x40)
        at = GAP[0] + 0x10 + s
        img.put(at, b'\x48\x8b\x05' + rip(at, 7, 0x8010 + d + (load_off if s else 0)))   # mov rax,[rip+d]
        at = GAP[0] + 0x20 + s
        img.put(at, b'\x48\x8d\x15' + rip(at, 7, 0))                         # lea rdx,[image base]
        img.put(GAP[0] + 0x30 + s, b'\x8b\x8c\x82' + struct.pack('<I', GAP[0] + 0x80 + s))   # mov ecx,[rdx+rax*4+tbl]
    runs = [[CODE_A[0], CODE_A[0] + SHIFT, CODE_A[1]], [CODE_C[0], CODE_C[0] + SHIFT, CODE_C[1]],
            [DATA[0], DATA[0] + DATA_SHIFT, DATA[1]]]
    if header:
        runs.append([0, 0, 0x1000])
    return P, B, runs


def builder(P, B, refs=None):
    b = Builder.__new__(Builder)
    b.P, b.B, b.report, b.text_end = P, B, [], 0x4000
    b.pairs, b.rp, b.rb = {}, {}, {}
    if refs:                                        # a proven function at 0x1040 referencing `refs` (pinned, build)
        b.pairs[0x1040] = (0x1050, 0x1040 + SHIFT)
        b.rp[0x1040] = [(4, 'c', refs[0])]
        b.rb[0x1040 + SHIFT] = [(4, 'c', refs[1])]
    return b


def mapped(b, runs, rva):
    out = sorted(Builder.disjoint(runs + b.bracketed(Builder.disjoint(runs)[0]))[0])
    return to_build(out, [r[0] for r in out], rva)


def pe_file(sections):
    """A PE32+ file: sections as (name, rva, vsize, raw bytes, executable), raw data one after another from 0x400."""
    d = bytearray(0x400)
    d[0:2] = b'MZ'; struct.pack_into('<I', d, 0x3c, 0x80); struct.pack_into('<I', d, 0x80, 0x4550)
    struct.pack_into('<HH', d, 0x84, 0x8664, len(sections)); struct.pack_into('<H', d, 0x94, 0xf0)
    struct.pack_into('<H', d, 0x98, 0x20b); struct.pack_into('<Q', d, 0x98 + 24, 0x140000000); struct.pack_into('<I', d, 0x98 + 56, 0x10000)
    at = 0x400
    for i, (name, rva, vsize, raw, code) in enumerate(sections):
        o = 0x98 + 0xf0 + 40 * i
        d[o:o + len(name)] = name
        struct.pack_into('<IIII', d, o + 8, vsize, rva, len(raw), at)
        struct.pack_into('<I', d, o + 36, 0x60000020 if code else 0xc0000040)
        d += raw; at += len(raw)
    f = tempfile.NamedTemporaryFile(delete=False, suffix='.exe'); f.write(d); f.close()
    return f.name


class CodeIdentity(unittest.TestCase):
    """--identity code: the hash mod/codehash.h takes of the loaded image, from the image written in memory layout."""
    def test_code_sections_only_with_their_virtual_size(self):
        text, data, text2 = bytes(range(256)) * 16, b'data' * 64, b'\x90' * 0x80
        path = pe_file([(b'.text', 0x1000, 0x1800, text, True), (b'.data', 0x3000, 0x100, data, False),
                        (b'.text2', 0x4000, 0x60, text2, True)])
        try:
            got = PE(path).code_sha256()
        finally:
            os.unlink(path)
        # .text: 0x1000 bytes in the file, 0x1800 loaded (the rest zeros); .text2: its first 0x60 bytes; .data never.
        want = hashlib.sha256(text + b'\0' * 0x800 + text2[:0x60]).hexdigest()
        self.assertEqual(got, want)

    def test_data_does_not_change_it(self):
        a = pe_file([(b'.text', 0x1000, 0x10, b'\xcc' * 0x10, True), (b'.data', 0x2000, 0x10, b'a' * 0x10, False)])
        b = pe_file([(b'.text', 0x1000, 0x10, b'\xcc' * 0x10, True), (b'.data', 0x2000, 0x10, b'b' * 0x10, False)])
        c = pe_file([(b'.text', 0x1000, 0x10, b'\xcd' * 0x10, True), (b'.data', 0x2000, 0x10, b'a' * 0x10, False)])
        try:
            self.assertEqual(PE(a).code_sha256(), PE(b).code_sha256())
            self.assertNotEqual(PE(a).code_sha256(), PE(c).code_sha256())
        finally:
            for p in (a, b, c):
                os.unlink(p)


class GapRule(unittest.TestCase):
    def test_moved_displacements_take_the_gap(self):
        P, B, runs = images()
        b = builder(P, B)
        self.assertEqual(mapped(b, runs, 0x1110), 0x1110 + SHIFT)
        self.assertIn('taken whole: 1 ', b.report[-1])

    def test_a_displacement_reaching_elsewhere_refuses_it(self):
        P, B, runs = images(load_off=8)
        b = builder(P, B)
        self.assertIsNone(mapped(b, runs, 0x1110))
        self.assertIn('1 unexplained', b.report[-1])

    def test_the_image_base_needs_the_header_run(self):
        P, B, runs = images(header=False)           # the lea to the image base reaches nothing the map holds
        self.assertIsNone(mapped(builder(P, B), runs, 0x1110))

    def test_a_contradicting_reference_refuses_it(self):
        P, B, runs = images()
        b = builder(P, B, refs=(0x1150, 0x1150 + SHIFT + 4))
        self.assertIsNone(mapped(b, runs, 0x1110))
        self.assertIn('1 contradicted', b.report[-1])

    def test_an_agreeing_reference_keeps_it(self):
        P, B, runs = images()
        self.assertEqual(mapped(builder(P, B, refs=(0x1150, 0x1150 + SHIFT)), runs, 0x1150), 0x1150 + SHIFT)

    def test_another_shift_after_the_gap_is_no_candidate(self):
        P, B, runs = images()
        runs[1] = [CODE_C[0], CODE_C[0] + SHIFT + 0x10, CODE_C[1]]
        b = builder(P, B)
        self.assertIsNone(mapped(b, runs, 0x1110))
        self.assertIn('taken whole: 0 ', b.report[-1])


class Alignment(unittest.TestCase):
    """matching_blocks: anchors unique on both sides, gaps solved the same way, SequenceMatcher for a small gap."""
    def test_small_lists_are_sequencematcher(self):
        from difflib import SequenceMatcher
        x, y = list('abcxdefgh'), list('abcdeyfgh')
        want = [(m.a, m.b, m.size) for m in SequenceMatcher(None, x, y, autojunk=False).get_matching_blocks() if m.size]
        self.assertEqual([tuple(b) for b in matching_blocks(x, y)], want)

    def test_large_lists_align_through_anchors(self):
        import random
        rnd = random.Random(7)
        x = [(rnd.randrange(8), rnd.randrange(3)) if i % 5 else (1000 + i, 0) for i in range(3000)]
        y = list(x)
        del y[1200:1210]                      # functions gone
        y[2000:2000] = [(9, 9)] * 7           # functions added
        y[500] = (77, 77)                     # one changed
        blocks = matching_blocks(x, y, small=1000)
        pairs = {b.a + k: b.b + k for b in blocks for k in range(b.size)}
        self.assertEqual(pairs[0], 0)
        self.assertNotIn(500, pairs)
        self.assertEqual(pairs[1199], 1199)
        self.assertEqual(pairs[1210], 1200)
        self.assertEqual(pairs[2999], 2996)
        self.assertGreater(len(pairs), 2980)
        for b in blocks:                       # every pair is a real match, in order on both sides
            for k in range(b.size):
                self.assertEqual(x[b.a + k], y[b.b + k])
        self.assertEqual(sorted(pairs.values()), [pairs[i] for i in sorted(pairs)])


if __name__ == '__main__':
    unittest.main()
