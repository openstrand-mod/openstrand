#!/usr/bin/env python3
"""Game-free tests of tools/buildmap.py's gap rule (Builder.bracketed): code between two runs of one shift is taken
whole only when every byte that differs is a displacement reaching the same place through the map. Fake images, no
executable: a gap holding a moved rip-relative load, a jump table's image-relative constant and an image-base lea."""
import os
import struct
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from buildmap import Builder, to_build  # noqa: E402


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


if __name__ == '__main__':
    unittest.main()
