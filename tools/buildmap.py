#!/usr/bin/env python3
"""Generate the address map from the pinned Steam ds.exe to another build of the same game (docs/design/epic.md).

The Epic Games Store's DeathStranding.exe is the same game build (4027081.179) as the Steam ds.exe the mod pins, linked
differently: the same functions and data in the same order, moved by a few thousand constant shifts, plus the code each
store has alone (Steam's sign-in and stats, Epic's EOS). This tool proves where every function and every referenced
data item of the pinned build is in the other one, and writes the runs as mod/buildmap_<name>.h (image.h reads it).

  python3 tools/buildmap.py --name epic --pinned ds.exe --pinned-db pinned.sqlite \\
                            --build DeathStranding.exe --build-db build.sqlite [--out mod/buildmap_epic.h] [--report R]

The two .sqlite files are static code databases of the two executables (functions, rip-relative references and direct
calls; the lab's RE atlas builder makes them: its `codedb` with Capstone). Nothing here runs the game; the executables
are read only and never copied into the repository: the header holds addresses and sizes.

What is mapped, and the evidence for each:
  code   Functions are aligned as two sequences of (length, instruction count). A pair counts only when its bytes are
         equal apart from runs of at most four bytes (a moved rel32 displacement), and no call or reference from an
         already proven function contradicts it (a function only a contradiction points at, or one from an aligned
         block shorter than three functions with no confirming reference, is left out). A function the alignment
         missed between two proven neighbours, one in each build, is aligned instruction by instruction (objdump, rip
         targets removed): each run of equal instructions is a run of the map. Code left between two runs of the same
         shift, as long in both builds, is taken whole at that shift when every byte that differs is a displacement
         reaching the same place through the map (a rel32, or a jump table's image-relative constant) and no proven
         reference into it disagrees.
  data  Every rip-relative reference of a proven function pair names one item in each build; items named the same
         way every time are points, and points with the same shift form a run. A run then grows past its last point
         while the bytes of both builds agree (an 8-byte value pointing into the image compared through the code map),
         never into the next point and never over a stretch of zeros alone (zeros prove nothing). Vtables are paired
         by their mapped slots. In uninitialised data a run ends 8 bytes after its last point.
  headers The first 0x1000 bytes (the PE headers) map to themselves.
An address in nothing of this is unmapped: image.h makes it an address that is never readable (the feature using it
stays off, its code pins fail with the reason).
"""
import argparse
import bisect
import collections
import hashlib
import re
import sqlite3
import struct
import subprocess
import sys
import time
from difflib import SequenceMatcher


class PE:
    def __init__(self, path):
        self.path = path
        self.d = open(path, 'rb').read()
        d = self.d
        o = struct.unpack_from('<I', d, 0x3c)[0] + 4
        nsec, optsize = struct.unpack_from('<H', d, o + 2)[0], struct.unpack_from('<H', d, o + 16)[0]
        opt = o + 20
        self.imagebase = struct.unpack_from('<Q', d, opt + 24)[0]
        self.sizeimage = struct.unpack_from('<I', d, opt + 56)[0]
        self.secs = []
        so = opt + optsize
        for i in range(nsec):
            name = d[so + 40 * i:so + 40 * i + 8].rstrip(b'\0').decode('latin1')
            vsize, va, rawsize, rawptr = struct.unpack_from('<IIII', d, so + 40 * i + 8)
            ch = struct.unpack_from('<I', d, so + 40 * i + 36)[0]
            self.secs.append(dict(name=name, vsize=vsize, va=va, rawsize=rawsize, rawptr=rawptr, code=bool(ch & 0x20000000)))
        self.sha256 = hashlib.sha256(d).hexdigest()

    def code_sha256(self):
        """The identity of an executable the mod cannot hash as a file (mod/codehash.h, docs/design/xbox.md): SHA-256 over
        each executable section's VirtualSize bytes, in the order of the section table (bytes the file lacks are zeros,
        as the loader leaves them)."""
        h = hashlib.sha256()
        for s in self.secs:
            if s['code']:
                n = min(s['rawsize'], s['vsize'])
                h.update(self.d[s['rawptr']:s['rawptr'] + n] + b'\0' * (s['vsize'] - n))
        return h.hexdigest()

    def section(self, rva):
        for s in self.secs:
            if s['va'] <= rva < s['va'] + max(s['vsize'], s['rawsize']):
                return s
        return None

    def raw(self, rva, n):
        """n bytes at rva, or None where the file has none (uninitialised data, outside the image)."""
        s = self.section(rva)
        if not s or rva - s['va'] + n > s['rawsize']:
            return None
        o = s['rawptr'] + rva - s['va']
        return self.d[o:o + n]

    def text(self):
        return next(s for s in self.secs if s['name'] == '.text')


def functions(db):
    c = sqlite3.connect('file:%s?mode=ro' % db, uri=True)
    return [r for r in c.execute('select start,end,ninsn from functions order by start')]


def references(db):
    """from_func -> [(offset in function, kind, target)] for rip-relative references ('r') and direct calls ('c')."""
    c = sqlite3.connect('file:%s?mode=ro' % db, uri=True)
    d = collections.defaultdict(list)
    for fi, ff, t in c.execute('select from_insn,from_func,target from refs'):
        d[ff].append((fi - ff, 'r', t))
    for fi, ff, t in c.execute('select from_insn,from_func,"to" from calls'):
        d[ff].append((fi - ff, 'c', t))
    for v in d.values():
        v.sort()
    return d


def vtables(db):
    c = sqlite3.connect('file:%s?mode=ro' % db, uri=True)
    v = collections.defaultdict(list)
    for vt, slot, f in c.execute('select vtable,slot,func from vslots order by vtable,slot'):
        v[vt].append(f)
    return v


def displaced_only(x, y):
    """True when x and y (equal length) differ only in runs of at most four bytes."""
    i, n = 0, len(x)
    while i < n:
        if x[i] != y[i]:
            j = i
            while j < n and x[j] != y[j]:
                j += 1
            if j - i > 4:
                return False
            i = j
        else:
            i += 1
    return True


# rip-relative and absolute targets, comments, symbols, and image-relative constants (jump tables index the image by RVA)
_RIP = re.compile(r'0x[0-9a-f]+\(%rip\)|0x1[0-9a-f]{8}\b|-?0x[0-9a-f]{6,7}\b|# 0x[0-9a-f]+.*$|<[^>]*>')


def instructions(exe, start, end, imagebase):
    """[(rva, normalised text)] of [start, end) by objdump, rip and absolute targets removed."""
    out = subprocess.run(['x86_64-w64-mingw32-objdump', '-d', '--no-show-raw-insn', '--start-address=%#x' % (imagebase + start),
                          '--stop-address=%#x' % (imagebase + end), exe], capture_output=True, text=True, check=True).stdout
    rows = []
    for line in out.splitlines():
        m = re.match(r'\s*([0-9a-f]+):\s+(.*)$', line)
        if m:
            rows.append((int(m.group(1), 16) - imagebase, _RIP.sub('T', m.group(2)).strip()))
    return rows


Block = collections.namedtuple('Block', 'a b size')


def lis(pairs):
    """The longest run of (i, j) pairs, in i order, whose j rise too."""
    tails, at, back = [], [], [None] * len(pairs)
    for k, (_, j) in enumerate(pairs):
        n = bisect.bisect_left(tails, j)
        if n == len(tails):
            tails.append(j); at.append(k)
        else:
            tails[n] = j; at[n] = k
        back[k] = at[n - 1] if n else None
    out, k = [], at[-1] if at else None
    while k is not None:
        out.append(pairs[k]); k = back[k]
    return out[::-1]


def matching_blocks(x, y, small=250000, most=4000000):
    """SequenceMatcher's matching blocks of two function lists, made fast for two builds that differ a lot (the Xbox app's
    ds.exe against Steam's, docs/design/xbox.md): the entries unique on both sides are anchors (their longest rising run),
    and the gaps between anchors are solved the same way, down to SequenceMatcher for a small gap. Two lists that differ
    little give SequenceMatcher's own answer."""
    found = []

    def plain(a0, a1, b0, b1):
        if (a1 - a0) * (b1 - b0) > most:
            return
        for m in SequenceMatcher(None, x[a0:a1], y[b0:b1], autojunk=False).get_matching_blocks():
            found.extend((a0 + m.a + k, b0 + m.b + k) for k in range(m.size))

    def solve(a0, a1, b0, b1):
        if a0 >= a1 or b0 >= b1:
            return
        if (a1 - a0) * (b1 - b0) <= small:
            return plain(a0, a1, b0, b1)
        cx, cy = collections.Counter(x[a0:a1]), collections.Counter(y[b0:b1])
        where = {y[j]: j for j in range(b0, b1) if cy[y[j]] == 1}
        run = lis([(i, where[x[i]]) for i in range(a0, a1) if cx[x[i]] == 1 and x[i] in where])
        if not run:
            return plain(a0, a1, b0, b1)
        pa, pb = a0, b0
        for i, j in run:
            solve(pa, i, pb, j)
            found.append((i, j)); pa, pb = i + 1, j + 1
        solve(pa, a1, pb, b1)

    solve(0, len(x), 0, len(y))
    found.sort()
    blocks = []
    for i, j in found:
        if blocks and blocks[-1].a + blocks[-1].size == i and blocks[-1].b + blocks[-1].size == j:
            blocks[-1] = blocks[-1]._replace(size=blocks[-1].size + 1)
        else:
            blocks.append(Block(i, j, 1))
    return blocks


class Builder:
    def __init__(self, a):
        self.say = (lambda *x: print(*x, file=sys.stderr)) if a.verbose else (lambda *x: None)
        self.P, self.B = PE(a.pinned), PE(a.build)
        self.pdb, self.bdb = a.pinned_db, a.build_db
        self.report = []

    # ---- code
    def align(self):
        t = time.time()
        self.fp, self.fb = functions(self.pdb), functions(self.bdb)
        self.blocks = matching_blocks([(b - a, n) for a, b, n in self.fp], [(b - a, n) for a, b, n in self.fb])
        self.pairs, self.blocksize, refused = {}, {}, 0
        for blk in self.blocks:
            for k in range(blk.size):
                a, b = self.fp[blk.a + k], self.fb[blk.b + k]
                if displaced_only(self.P.raw(a[0], a[1] - a[0]) or b'', self.B.raw(b[0], b[1] - b[0]) or b''):
                    self.pairs[a[0]] = (a[1], b[0])
                    self.blocksize[a[0]] = blk.size
                else:
                    refused += 1
        self.say('aligned %d functions of %d/%d in %.0fs, %d refused by their bytes' % (len(self.pairs), len(self.fp), len(self.fb), time.time() - t, refused))

    def function_of(self, rva):
        i = bisect.bisect_right(self.starts, rva) - 1
        if i >= 0 and rva < self.pairs[self.starts[i]][0]:
            return self.starts[i]
        return None

    def validate(self):
        self.rp, self.rb = references(self.pdb), references(self.bdb)
        self.starts = sorted(self.pairs)
        text = self.P.text()
        self.text_end = text['va'] + text['vsize']
        good, bad = collections.Counter(), collections.Counter()
        self.data_refs = collections.defaultdict(collections.Counter)
        self.code_votes = collections.defaultdict(collections.Counter)   # code no pair holds: where the callers reach it
        for a, (_, b) in self.pairs.items():
            x, y = self.rp.get(a, []), self.rb.get(b, [])
            if [(o, k) for o, k, _ in x] != [(o, k) for o, k, _ in y]:
                continue
            for (_, _, tp), (_, _, tb) in zip(x, y):
                if tp < self.text_end:
                    f = self.function_of(tp)
                    if f is not None:
                        (good if self.pairs[f][1] + (tp - f) == tb else bad)[f] += 1
                    else:
                        self.code_votes[tp][tb] += 1
                else:
                    self.data_refs[tp][tb] += 1
        dropped = [f for f in self.pairs if (bad[f] and not good[f]) or (self.blocksize[f] < 3 and not good[f])]
        for f in dropped:
            del self.pairs[f]
        self.starts = sorted(self.pairs)
        self.say('code references: %d agree, %d contradict; %d functions left out' % (sum(good.values()), sum(bad.values()), len(dropped)))
        self.report.append('functions left out (contradicted or unconfirmed small block): %d' % len(dropped))

    def code_runs(self):
        runs = []
        for a in self.starts:
            end, b = self.pairs[a]
            if runs and b - a == runs[-1][1] - runs[-1][0] and 0 <= a - (runs[-1][0] + runs[-1][2]) < 64:
                runs[-1][2] = end - runs[-1][0]          # the same shift: one run (padding between functions included)
            else:
                runs.append([a, b, end - a])
        return runs

    def fill_gaps(self):
        """Functions the alignment missed, one in each build between two proven neighbours: instruction runs."""
        sp = [a for a, _, _ in self.fp]
        bp = [a for a, _, _ in self.fb]
        bmapped = set(b for _, b in self.pairs.values())
        out, n = [], 0
        for i, (a, end, _) in enumerate(self.fp):
            if a in self.pairs:
                continue
            j, k = i - 1, i + 1
            while j >= 0 and self.fp[j][0] not in self.pairs:
                j -= 1
            while k < len(self.fp) and self.fp[k][0] not in self.pairs:
                k += 1
            if j < 0 or k >= len(self.fp) or k - j != 2:
                continue
            lo, hi = self.pairs[self.fp[j][0]][1], self.pairs[self.fp[k][0]][1]
            cands = [f for f in self.fb[bisect.bisect_right(bp, lo):bisect.bisect_left(bp, hi)] if f[0] not in bmapped]
            if len(cands) != 1:
                continue
            b, bend, _ = cands[0]
            if abs((bend - b) - (end - a)) > max(64, (end - a) // 4):
                continue
            # The same length, and every proven caller that reaches it reaches the candidate's start: the function
            # whole (an inline jump table, whose RVAs differ, disassembles as noise and defeats the instruction rule).
            votes = self.code_votes.get(a, {})
            if bend - b == end - a and votes and list(votes) == [b]:
                out.append([a, b, end - a]); n += 1
                self.say('  gap %#x (%d bytes) -> %#x: the same length, %d callers agree' % (a, end - a, b, votes[b]))
                continue
            x = instructions(self.P.path, a, end, self.P.imagebase)
            y = instructions(self.B.path, b, bend, self.B.imagebase)
            sm = SequenceMatcher(None, [t for _, t in x], [t for _, t in y], autojunk=False)
            blocks = [blk for blk in sm.get_matching_blocks() if blk.size >= 4]
            matched = sum(blk.size for blk in blocks)
            if matched < 0.8 * max(len(x), len(y)):
                self.say('  gap %#x (%d bytes) -> %#x (%d bytes): only %d of %d instructions, left out' % (a, end - a, b, bend - b, matched, len(x)))
                continue
            for blk in blocks:
                s0, t0 = x[blk.a][0], y[blk.b][0]
                s1 = x[blk.a + blk.size][0] if blk.a + blk.size < len(x) else end
                t1 = y[blk.b + blk.size][0] if blk.b + blk.size < len(y) else bend
                if s1 - s0 == t1 - t0:
                    out.append([s0, t0, s1 - s0])
            n += 1
            self.say('  gap %#x (%d bytes) -> %#x (%d bytes): %d of %d instructions' % (a, end - a, b, bend - b, matched, len(x)))
        self.report.append('functions aligned instruction by instruction: %d' % n)
        return out

    def explained(self, p, b, n, extra):
        """True when [p, p+n) and [b, b+n) differ only in 4-byte fields that reach the same place: a rel32 (counted from
        the field's end plus 0, 1, 2 or 4 immediate bytes) or an image-relative constant (a jump table's), each moved
        through the map, `extra` (runs proven in this pass) included."""
        x, y = self.P.raw(p, n), self.B.raw(b, n)
        if x is None or y is None:
            return False
        def to(rva):
            for q, c, m in extra:
                if q <= rva < q + m:
                    return c + rva - q
            i = bisect.bisect_right(self.took_starts, rva) - 1
            if i >= 0 and rva < self.took[i][0] + self.took[i][2]:
                return self.took[i][1] + rva - self.took[i][0]
            return to_build(self.runs0, self.starts0, rva)
        i = 0
        while i < n:
            if x[i] == y[i]:
                i += 1
                continue
            j = i
            while j < n and x[j] != y[j]:
                j += 1
            if j - i > 4:
                return False
            for k in range(max(0, j - 4), i + 1):
                if k + 4 > n:
                    continue
                vp, vb = struct.unpack('<i', x[k:k + 4])[0], struct.unpack('<i', y[k:k + 4])[0]
                if any(to(p + k + 4 + e + vp) == b + k + 4 + e + vb for e in (0, 1, 2, 4)) \
                        or (0 < vp < self.P.sizeimage and to(vp) == vb & 0xffffffff):
                    i = k + 4
                    break
            else:
                return False
        return True

    def bracketed(self, runs):
        """Code between two proven runs with the same shift, as long in both builds (functions the alignment and the
        gap rule left out: several in one gap, or a block too short to confirm): taken whole at that shift when every
        byte that differs is a displacement reaching the same place through the map, and no reference from a proven
        function reaches into it elsewhere. Repeated while a gap proven this way explains another."""
        code = sorted(r for r in runs if 0x1000 <= r[0] < self.text_end)
        self.runs0 = [tuple(r) for r in runs]
        self.starts0 = [r[0] for r in self.runs0]
        gaps = [(r[0] + r[2], r[1] + r[2], s[0] - r[0] - r[2]) for r, s in zip(code, code[1:])
                if s[0] > r[0] + r[2] and s[1] - s[0] == r[1] - r[0] and s[1] >= r[1] + r[2]]
        gstarts = [g[0] for g in gaps]
        against = set()
        for a, (_, b) in self.pairs.items():
            x, y = self.rp.get(a, []), self.rb.get(b, [])
            if [(o, k) for o, k, _ in x] != [(o, k) for o, k, _ in y]:
                continue
            for (_, _, tp), (_, _, tb) in zip(x, y):
                i = bisect.bisect_right(gstarts, tp) - 1
                if i >= 0 and tp < gaps[i][0] + gaps[i][2] and tb != tp + gaps[i][1] - gaps[i][0]:
                    against.add(i)
        self.took, self.took_starts = [], []
        left = [g for i, g in enumerate(gaps) if i not in against]
        while True:
            took = [g for g in left if self.explained(g[0], g[1], g[2], [g])]
            if not took:
                break
            self.took = sorted(self.took + took)
            self.took_starts = [g[0] for g in self.took]
            left = [g for g in left if g not in took]
        out = [list(g) for g in self.took]
        self.report.append('gaps between runs of one shift taken whole: %d (%d bytes; %d contradicted, %d unexplained)'
                           % (len(out), sum(g[2] for g in out), len(against), len(left)))
        return out

    # ---- data
    def build_ptr(self, v):
        """An 8-byte value of the pinned build pointing into its image, as the other build's value (None: unmapped)."""
        base = self.P.imagebase
        if not base <= v < base + self.P.sizeimage:
            return v
        r = v - base
        if r < self.text_end:
            f = self.function_of(r)
            return None if f is None else self.B.imagebase + self.pairs[f][1] + (r - f)
        d = self.points.get(r)
        return None if d is None else self.B.imagebase + d

    def same_data(self, p, b, n):
        x, y = self.P.raw(p, n), self.B.raw(b, n)
        if x is None or y is None:
            return None
        if n == 8:
            v = struct.unpack('<Q', x)[0]
            if self.P.imagebase <= v < self.P.imagebase + self.P.sizeimage:
                return self.build_ptr(v) == struct.unpack('<Q', y)[0]
        return x == y

    def qwords(self, pe):
        """value -> [rva] of every 8-aligned qword of the initialised data sections that points into the image."""
        out = collections.defaultdict(list)
        lo, hi = pe.imagebase, pe.imagebase + pe.sizeimage
        for s in pe.secs:
            if s['code'] or s['name'] in ('.pdata', '.reloc', '.rsrc'):
                continue
            raw = pe.d[s['rawptr']:s['rawptr'] + min(s['rawsize'], s['vsize'])]
            for i in range(0, len(raw) - 7, 8):
                v = struct.unpack_from('<Q', raw, i)[0]
                if lo <= v < hi:
                    out[v].append(s['va'] + i)
        return out

    def cstring(self, pe, rva):
        b = pe.raw(rva, 256)
        if not b:
            return None
        n = b.find(b'\0')
        s = b[:n] if n >= 0 else b''
        return s if len(s) >= 8 and all(32 <= c < 127 for c in s) else None

    def slot_pairs(self):
        """Data slots no code reference names: an 8-byte pointer that occurs once in each build's data, to a mapped
        function or to a string the other build holds once, byte for byte. Both the slot and the string become points."""
        qp, qb = self.qwords(self.P), self.qwords(self.B)
        added = 0
        text = {}
        for v, at in qp.items():
            if len(at) != 1 or at[0] in self.points:
                continue
            r = v - self.P.imagebase
            if r < self.text_end:
                f = self.function_of(r)
                if f is None:
                    continue
                w = self.B.imagebase + self.pairs[f][1] + (r - f)
            else:
                s = self.cstring(self.P, r)
                if s is None:
                    continue
                if not text:
                    text['blob'] = self.B.d
                hits = []
                i = self.B.d.find(s + b'\0')
                while i != -1 and len(hits) < 2:
                    hits.append(i)
                    i = self.B.d.find(s + b'\0', i + 1)
                if len(hits) != 1:
                    continue
                sec = next((x for x in self.B.secs if x['rawptr'] <= hits[0] < x['rawptr'] + x['rawsize']), None)
                if not sec or (self.B.d[hits[0] - 1] if hits[0] else 0) != (self.P.raw(r - 1, 1) or b'\0')[0] and self.B.d[hits[0] - 1] != 0:
                    continue
                w = self.B.imagebase + sec['va'] + hits[0] - sec['rawptr']
                if r not in self.points:
                    self.points[r] = w - self.B.imagebase
            bat = qb.get(w, [])
            if len(bat) == 1:
                self.points[at[0]] = bat[0]
                added += 1
        self.report.append('data slots paired by a unique pointer: %d' % added)
        return added

    def data_runs(self):
        self.points = {}
        for tp, c in self.data_refs.items():
            if len(c) == 1:
                self.points[tp] = next(iter(c))
        vp, vb = vtables(self.pdb), vtables(self.bdb)
        byslots = collections.defaultdict(list)
        for vt, slots in vb.items():
            byslots[tuple(slots)].append(vt)
        vt_pairs = 0
        for vt, slots in vp.items():
            mapped = []
            for f in slots:
                g = self.function_of(f)
                if g is None or g != f:
                    break
                mapped.append(self.pairs[f][1])
            if len(mapped) != len(slots) or len(slots) < 2:
                continue
            c = byslots.get(tuple(mapped), [])
            if len(c) == 1 and self.points.get(vt, c[0]) == c[0]:
                self.points[vt] = c[0]
                vt_pairs += 1
        slots = self.slot_pairs()
        pts = sorted(self.points.items())
        runs = []
        for p, b in pts:
            if runs and b - p == runs[-1][1] - runs[-1][0] and b > runs[-1][1]:
                runs[-1][2] = p - runs[-1][0] + 1
            else:
                runs.append([p, b, 1])
        # grow each run past its last point while both builds hold the same bytes (not zeros alone), up to the next point
        keys = [p for p, _ in pts]
        for r in runs:
            last = r[0] + r[2] - 1
            nxt = keys[bisect.bisect_right(keys, last)] if bisect.bisect_right(keys, last) < len(keys) else last + 0x10000
            at, proven = last, last + 1
            delta = r[1] - r[0]
            if self.P.raw(last, 1) is None:                  # uninitialised data: the point's own 8 bytes
                proven = min(last + 8, nxt)
            else:
                while at < nxt:
                    n = 8 if at % 8 == 0 and at + 8 <= nxt else 1
                    same = self.same_data(at, at + delta, n)
                    if not same:
                        break
                    if self.P.raw(at, n) != b'\0' * n:
                        proven = at + n                     # zeros extend nothing on their own
                    at += n
            r[2] = max(r[2], proven - r[0])
        self.say('data: %d points (%d vtables), %d runs' % (len(pts), vt_pairs, len(runs)))
        self.report.append('data points: %d (vtables paired by their slots: %d), data runs: %d' % (len(pts), vt_pairs, len(runs)))
        return runs

    @staticmethod
    def disjoint(runs):
        """The runs sorted and disjoint on both sides: a run overlapping an earlier one on either side is cut or
        dropped. Returns (runs, how many the build side dropped)."""
        out = []
        for p, b, n in sorted(runs):
            if out and p < out[-1][0] + out[-1][2]:
                cut = out[-1][0] + out[-1][2] - p
                p, b, n = p + cut, b + cut, n - cut
                if n <= 0:
                    continue
            out.append([p, b, n])
        keep = set()
        prev_end = -1
        for r in sorted(out, key=lambda r: r[1]):
            if r[1] >= prev_end:
                keep.add(tuple(r))
                prev_end = r[1] + r[2]
        return [r for r in out if tuple(r) in keep], len(out) - len(keep)

    def build(self):
        self.align()
        self.validate()
        runs = self.code_runs() + self.fill_gaps()
        runs.append([0, 0, 0x1000])
        runs += self.data_runs()
        runs += self.bracketed(self.disjoint(runs)[0])  # their targets: code, data and the image base (jump tables)
        out, dropped = self.disjoint(runs)
        self.report.append('runs dropped for overlapping on the build side: %d' % dropped)
        self.runs = out
        return out


HEADER = '''#pragma once
// GENERATED by tools/buildmap.py: do not edit. The {title} executable as a map of the pinned Steam ds.exe's RVAs
// (image.h, docs/design/epic.md). {count} runs; pinned build {pinned}.{identity}
#include "image.h"

namespace mod::image {{
constexpr const char* {ident}Sha256="{sha}";{package}
inline constexpr Run {ident}Runs[]={{
{rows}
}};
inline constexpr Map {ident}Map{{"{name}",{ident}Sha256,{ident}Runs,sizeof({ident}Runs)/sizeof({ident}Runs[0])}};
}}
'''


def load_runs(header):
    return [tuple(int(x, 16) for x in m) for m in re.findall(r'\{(0x[0-9a-f]+),(0x[0-9a-f]+),(0x[0-9a-f]+)\}', open(header).read())]


def to_pinned(runs, bstarts, rva):
    """image.h's toPinned: the run holding a build RVA (runs are sorted on both sides), or the run ending there."""
    i = bisect.bisect_right(bstarts, rva) - 1
    if i >= 0 and rva < runs[i][1] + runs[i][2]:
        return runs[i][0] + rva - runs[i][1]
    if i >= 0 and rva == runs[i][1] + runs[i][2]:
        return runs[i][0] + runs[i][2]
    return None


def to_build(runs, starts, rva):
    """image.h's toBuild: the run holding rva, or the run ending exactly there; None when unmapped."""
    i = bisect.bisect_right(starts, rva) - 1
    if i >= 0 and rva < runs[i][0] + runs[i][2]:
        return runs[i][1] + rva - runs[i][0]
    if i >= 0 and rva == runs[i][0] + runs[i][2]:
        return runs[i][1] + runs[i][2]
    return None


_BYTES = r'(\s*(?:-1|0[xX][0-9a-fA-F]+|\d+)(?:\s*,\s*(?:-1|0[xX][0-9a-fA-F]+|\d+))*\s*,?\s*)'
# {"name", rva, {bytes}} with, optionally, other builds' own bytes: , {{"build", {bytes}}, ...} (codepins.h Pin::builds)
_PIN = re.compile(r'\{\s*"([^"]+)"\s*,\s*([^{}",]+?)\s*,\s*\{' + _BYTES + r'\}'
                  r'(?:\s*,\s*\{((?:\s*\{\s*"[^"]+"\s*,\s*\{[^{}]*\}\s*\}\s*,?)+)\s*\})?\s*\}')
# a build named with no bytes ({"xbox",{}}): that build has no such code by design (codepins.h refuses the pin there)
_BUILD = re.compile(r'\{\s*"([^"]+)"\s*,\s*\{(' + _BYTES + r')?\}\s*\}')
# image.h BuildOnly{"build",0x...}: a place only that build has, an offset in its own image (not a pinned-build literal)
# (each {"build",0x...} of the statement from the word BuildOnly or OnlyPin on: constexpr image::BuildOnly A{"xbox",0x...},B{...};)
_ONLY_STATEMENT = re.compile(r'\b(?:BuildOnly|OnlyPin)\b[^;]*')
_ONLY = re.compile(r'\{\s*"([^"]+)"\s*,\s*0[xX]([0-9a-fA-F]+)\s*\}')

# a pin of such a place (codepins.h OnlyPin): "name", BuildOnly{"build",0x...} (or {"build",0x...}, or a BuildOnly constant), {bytes}
_ONLY_PIN = re.compile(r'"([^"\n]+)"\s*,\s*(?:(?:(?:\w+::)*BuildOnly\s*)?\{\s*"([^"]+)"\s*,\s*0[xX]([0-9a-fA-F]+)\s*\}|((?:\w+::)*\w+))\s*,\s*\{' + _BYTES + r'\}')
_ONLY_NAMED = re.compile(r'\b(\w+)\s*=?\s*\{\s*"([^"]+)"\s*,\s*0[xX]([0-9a-fA-F]+)\s*\}')


def keep_build_names(text, stripped):
    """STRIPPED (layout_audit.strip: comments and strings blanked, same length) with the build names of TEXT's {"build",0x...}
    back in: without them no BuildOnly place is seen, and its offset counts as a pinned-build literal."""
    out = list(stripped)
    for m in _ONLY.finditer(text):
        if stripped[m.start()] == '{':                  # not inside a comment or a string
            out[m.start():m.end()] = m.group(0)
    return ''.join(out)


def only_constants(code):
    """{name: (build, offset)} of the BuildOnly constants declared in CODE (keep_build_names)."""
    return {m.group(1): (m.group(2), int(m.group(3), 16))
            for s in _ONLY_STATEMENT.finditer(code) for m in _ONLY_NAMED.finditer(s.group(0)) if m.group(1) != 'BuildOnly'}


def only_pins(text, named):
    """[(name, build, offset, bytes)] of the OnlyPin entries of TEXT; NAMED: only_constants of the sources."""
    out = []
    for m in _ONLY_PIN.finditer(text):
        at = (m.group(2), int(m.group(3), 16)) if m.group(2) else named.get(m.group(4).split('::')[-1])
        if at:
            out.append((m.group(1), at[0], at[1], pin_bytes(m.group(5))))
    return out


def pin_bytes(text):
    """A pin's byte list as written ({0x48,-1,...}): -1 any byte."""
    return [-1 if x.strip() == '-1' else int(x.strip(), 0) for x in (text or '').split(',') if x.strip()]


def pin_builds(m):
    """{build name: bytes} of a _PIN match's other-build bytes (empty when it names none)."""
    return {b.group(1): pin_bytes(b.group(2)) for b in _BUILD.finditer(m.group(4) or '')}
_DECL = re.compile(r'\b(?:constexpr|const)\b([^;{}]*?\b[A-Za-z_]\w*\s*=[^;]*);')
_TOK = re.compile(r'\b(namespace|struct|class|enum)\b|#\s*define\s+(\w+)[ \t]+([^\n]+)|[{};]|\b(?:constexpr|const)\b')


def _top_commas(t):
    parts, d, cur = [], 0, ''
    for c in t:
        d += c in '([{'
        d -= c in ')]}'
        if c == ',' and d == 0:
            parts.append(cur); cur = ''
        else:
            cur += c
    return parts + [cur]


def constants(root, strip):
    """Every named integer constant of the sources in root: {qualified name: [(file, expression, scope)]} from
    `constexpr T A=expr,B=expr;` (any enclosing namespace/struct/class, enum constants too) and `#define A expr`;
    and each file's local includes ({file: [included files]}), namespace aliases ({file: {alias: target}}) and the scopes
    it opens ({file: {scope tuples}}), which settle an unqualified name two included headers both define."""
    consts, incs, alias, scopes = collections.defaultdict(list), {}, {}, collections.defaultdict(set)
    for f in sorted(root.glob('*.[ch]*')):
        if '_test' in f.name or f.name.startswith('buildmap_') or f.suffix == '.py':
            continue
        raw = f.read_text(errors='replace')
        incs[f.name] = re.findall(r'#\s*include\s+"([^"]+)"', raw)
        text = strip(raw)
        alias[f.name] = dict(re.findall(r'\bnamespace\s+(\w+)\s*=\s*([\w:]+)\s*;', text))
        stack, pend = [], None
        scopes[f.name].add(())
        for m in _TOK.finditer(text):
            t = m.group(0)
            if m.group(1):
                h = re.match(r'\s*(?:class\s+|struct\s+)?((?:\w+::)*\w+)?[^;{=]*([{;=])', text[m.end():])
                pend = (h.group(1) or '').split('::') if h and h.group(2) == '{' else None
                if m.group(1) == 'enum' and h and h.group(2) == '{':
                    body = text[m.end() + h.end():text.find('}', m.end() + h.end())]
                    sc = [x for e in stack for x in e]
                    for item in _top_commas(body):
                        nm, _, ex = item.partition('=')
                        nm = nm.strip()
                        if nm:
                            consts[nm].append((f.name, ex.strip() or None, tuple(sc + (pend or [] if re.match(r'\s*(class|struct)\b', text[m.end():]) else []))))
                continue
            if m.group(2):
                consts[m.group(2)].append((f.name, m.group(3).strip(), ()))
            elif t == '{':
                stack.append(pend or []); pend = None
                scopes[f.name].add(tuple(x for e in stack for x in e))
            elif t == '}':
                if stack:
                    stack.pop()
            elif t == ';':
                pend = None
            elif t in ('constexpr', 'const'):
                d = _DECL.match(text, m.start())
                if d:
                    sc = tuple(x for e in stack for x in e)
                    for item in _top_commas(d.group(1)):
                        nm, eq, ex = item.partition('=')
                        nm = re.findall(r'[A-Za-z_]\w*', nm)
                        if eq and nm and '[' not in nm[-1]:
                            consts[nm[-1]].append((f.name, ex.strip(), sc))
    return consts, incs, alias, scopes


def resolve(expr, fname, consts, incs, alias, scopes, depth=0):
    """The integer value of a pin's RVA expression as written in file fname (numbers, named constants through that file's
    includes, + - * | << >> and parentheses), or None when it is not one constant: unknown, ambiguous, or not arithmetic."""
    if depth > 8:
        return None
    seen, todo = {fname}, [fname]
    while todo:
        for i in incs.get(todo.pop(), ()):
            if i in incs and i not in seen:
                seen.add(i); todo.append(i)
    out = expr
    for name in sorted(set(re.findall(r'[A-Za-z_]\w*(?:::[A-Za-z_]\w*)*', re.sub(r'0[xX][0-9a-fA-F]+[uUlL]*', ' ', expr))), key=len, reverse=True):
        parts = name.split('::')
        parts[0] = alias.get(fname, {}).get(parts[0], parts[0]).split('::')[-1] if len(parts) > 1 else parts[0]
        cands = [c for c in consts.get(parts[-1], []) if c[0] in seen and list(c[2][len(c[2]) - (len(parts) - 1):] if len(parts) > 1 else []) == parts[:-1]]
        vals = set()
        for cf, ex, sc in cands:
            if ex is None:
                return None
            v = resolve(ex, cf, consts, incs, alias, scopes, depth + 1)
            if v is None:
                return None
            vals.add(v)
        own = {resolve(c[1], c[0], consts, incs, alias, scopes, depth + 1) for c in cands if c[0] == fname}
        if len(own) == 1 and None not in own and len(vals) > 1:
            vals = own        # a constant the file itself defines hides the same name of its includes
        if len(vals) > 1 and len(parts) == 1:     # else the one defined in a scope this file opens
            mine = {resolve(c[1], c[0], consts, incs, alias, scopes, depth + 1) for c in cands if c[2] in scopes[fname]}
            if len(mine) == 1 and None not in mine:
                vals = mine
        if len(vals) != 1:
            return None
        out = re.sub(r'(?<![\w:])' + re.escape(name) + r'(?![\w:])', str(vals.pop()), out)
    out = re.sub(r'\b(0[xX][0-9a-fA-F]+|\d+)[uUlL]+\b', r'\1', out)
    if not re.fullmatch(r'[0-9xXa-fA-F\s()+*|&<>-]+', out):
        return None
    try:
        v = eval(out, {'__builtins__': {}})
    except Exception:
        return None
    return v if isinstance(v, int) and v >= 0 else None


def mod_sources(sizeimage, builds=None, only=None, onlypins=None):
    """The code pins of mod/ ([(file, name, rva, bytes)]), its address literals ({rva: {files}}, every hex literal in the
    pinned image's range) and the pins whose RVA is not one constant ([(file, name, expression, line)]). builds: a dict
    filled with {(file, name, rva): {build name: that build's own bytes}} for the pins that name them (no bytes: absent
    in that build by design). only: a dict filled with {(build name, offset): {files}}, image.h BuildOnly places, which
    are not pinned-build literals. onlypins: a list filled with (file, name, build name, offset, bytes), their pins."""
    root = __import__('pathlib').Path(__file__).resolve().parent.parent / 'mod'
    sys.path.insert(0, str(root))
    from layout_audit import strip
    pins, literals, unresolved = [], collections.defaultdict(set), []
    consts, incs, alias, scopes = constants(root, strip)
    files = [f for f in sorted(root.glob('*.[ch]*'))
             if not ('_test' in f.name or f.name.startswith('buildmap_') or f.suffix == '.py')]
    texts = {f: f.read_text(errors='replace') for f in files}
    codes = {f: keep_build_names(t, strip(t)) for f, t in texts.items()}
    named = {}
    for c in codes.values():
        named.update(only_constants(c))
    for f in files:
        text = texts[f]
        if onlypins is not None:
            onlypins.extend((f.name,) + p for p in only_pins(text, named))
        for m in _PIN.finditer(text):
            if m.group(2).split('::')[-1] in named:
                continue                                # an OnlyPin by a constant: only_pins reads it
            b = pin_bytes(m.group(3))
            rva = resolve(m.group(2), f.name, consts, incs, alias, scopes)
            if rva is None:
                unresolved.append((f.name, m.group(1), m.group(2), text.count('\n', 0, m.start()) + 1))
            else:
                pins.append((f.name, m.group(1), rva, b))
                if builds is not None and pin_builds(m):
                    builds[(f.name, m.group(1), rva)] = pin_builds(m)
        places = []
        for v in address_literals(codes[f], sizeimage, places):
            literals[v].add(f.name)
        for b, v in places:
            if only is not None:
                only.setdefault((b, v), set()).add(f.name)
    return pins, literals, unresolved


def address_literals(code, sizeimage, places=None):
    """The hex literals of comment-free source in the pinned image's range; an image.h BuildOnly{"build",0x...} is not
    one of them, it goes to places as (build, offset)."""
    def take(s):
        for m in _ONLY.finditer(s.group(0)):
            if places is not None:
                places.append((m.group(1), int(m.group(2), 16)))
        return _ONLY.sub(' ', s.group(0))
    code = _ONLY_STATEMENT.sub(take, code)
    return [v for v in (int(m.group(1), 16) for m in re.finditer(r'(?<![\w.])0[xX]([0-9a-fA-F]+)', code)) if 0x1000000 <= v < sizeimage]

_RAW_CALL = re.compile(r'\bcodepins\s*::\s*differs\s*\(')


def _split_args(code, i):
    """The top-level comma-separated arguments of the call whose '(' is at code[i-1], and the index after its ')'."""
    depth, args, cur, j = 1, [], i, i
    while j < len(code) and depth:
        c = code[j]
        if c in '([{':
            depth += 1
        elif c in ')]}':
            depth -= 1
            if depth == 0:
                break
        elif c == ',' and depth == 1:
            args.append((cur, j)); cur = j + 1
        j += 1
    args.append((cur, j))
    return args, j + 1


def _mutant_lines(text):
    """The line numbers (1-based) inside a branch that exists only in a mutant build (#ifdef MUTANT_x, or the #else of #ifndef MUTANT_x)."""
    stack, out = [], set()
    for n, line in enumerate(text.split('\n'), 1):
        s = line.strip()
        if s.startswith('#'):
            d = re.sub(r'^#\s*', '', s)
            if re.match(r'if(def)?\s+MUTANT_|ifdef\s+MUTANT_|if\s+defined\(MUTANT_', d):
                stack.append(True)
            elif re.match(r'ifndef\s+MUTANT_', d):
                stack.append(False)
            elif re.match(r'if', d):
                stack.append(None)
            elif d.startswith('else') and stack and stack[-1] is not None:
                stack[-1] = not stack[-1]
            elif d.startswith('endif') and stack:
                stack.pop()
        if any(x for x in stack):
            out.add(n)
    return out


def raw_byte_checks(root=None):
    """Every codepins::differs(s, "name", rva, bytes) of mod/ with its own byte list (four or more arguments): bytes held
    for one build only, so a build with other code refuses them. They have no per-build form (codepins.h Pin builds), which the
    pin checks above cannot see. [(file, line, name, kind)]; the calls only a mutant build makes are left out. tests, codepins.h,
    image.h and the maps are not scanned."""
    here = __import__('pathlib').Path(__file__).resolve().parent.parent / 'mod'
    root = root or here
    sys.path.insert(0, str(here))
    from layout_audit import strip
    out = []
    for f in sorted(root.glob('*.[ch]*')):
        if '_test' in f.name or f.name.startswith('buildmap_') or f.suffix == '.py' or f.name in ('codepins.h', 'image.h'):
            continue
        text = f.read_text(errors='replace')
        code = strip(text)
        mutant = _mutant_lines(text)
        for m in _RAW_CALL.finditer(code):
            args, _ = _split_args(code, m.end())
            if len(args) < 4:
                continue                                    # differs(s, Pin): the pin form
            line = code.count('\n', 0, m.start()) + 1
            if line in mutant:
                continue
            name = text[args[1][0]:args[1][1]].strip()
            lit = code[args[3][0]:args[3][1]]
            kind = 'literal bytes' if re.search(r'0[xX][0-9a-fA-F]+|\{\s*-?\d', lit) else 'byte array ' + lit.strip()
            out.append((f.name, line, name, kind))
    return out


def check(a):
    """Every code pin of mod/ (a {"name",0xRVA,{bytes}} entry) checked in both executables, the build's through the map;
    and every address literal of mod/ that the map leaves out. Exit 1 when a pin that the map places differs."""
    P, B = PE(a.pinned), PE(a.build)
    runs = load_runs(a.check)
    starts = [r[0] for r in runs]
    byb = sorted(runs, key=lambda r: r[1])          # another compile's map is not in the pinned order on the build side
    bruns, bstarts = byb, [r[1] for r in byb]
    own, only, onlypins = {}, {}, []
    pins, literals, unresolved = mod_sources(P.sizeimage, own, only, onlypins)
    bad = 0
    counts = collections.Counter()
    for f, name, rva, want in pins:
        def same(pe, at, moved=False):
            """codepins.h: a difference is accepted only as a rel32 that reaches the same place through the map."""
            got = pe.raw(at, len(want))
            if got is None:
                return False
            i = 0
            while i < len(want):
                if want[i] < 0 or got[i] == want[i]:
                    i += 1
                    continue
                if not moved:
                    return False
                for k in range(max(0, i - 3), i + 1):
                    if any(w < 0 for w in want[k:k + 4]):
                        continue
                    if k + 4 > len(want):
                        # a pin that ends inside a displacement: the game's whole rel32, moved back through the map,
                        # must give the pinned build a rel32 with the pin's low bytes (codepins.h movedDisplacement)
                        whole = pe.raw(at + k, 4)
                        ub = struct.unpack('<i', bytes(whole))[0] if whole else None
                        hit = False
                        for e in (0, 1, 2, 4):
                            back = ub is not None and to_pinned(bruns, bstarts, at + k + 4 + e + ub)
                            if back is not None and back is not False:
                                up = (back - (rva + k + 4 + e)) & 0xffffffff
                                hit |= all((up >> (8 * j)) & 0xff == want[k + j] for j in range(len(want) - k))
                        if hit:
                            i = len(want)
                            break
                        continue
                    up = struct.unpack('<i', bytes(want[k:k + 4]))[0]
                    ub = struct.unpack('<i', bytes(got[k:k + 4]))[0]
                    if any(to_build(runs, starts, rva + k + 4 + e + up) == at + k + 4 + e + ub for e in (0, 1, 2, 4)):
                        i = k + 4
                        break
                else:
                    return False
            return True
        if not same(P, rva):
            counts['pinned build differs'] += 1
            print('PINNED DIFFERS %s %s %#x' % (f, name, rva))
            continue
        at = to_build(runs, starts, rva)
        mine = own.get((f, name, rva), {}).get(a.name)
        if mine == []:
            counts['absent in the build by design'] += 1
            print('absent    %-28s %#x %s (by design)' % (f, rva, name))
        elif at is None:
            counts['unmapped in the build'] += 1
            print('unmapped  %-28s %#x %s' % (f, rva, name))
        elif mine is not None:
            # the build's own bytes (codepins.h Pin::builds): compared as they are, no moved displacement accepted
            got = B.raw(at, len(mine))
            if got is not None and all(w < 0 or g == w for w, g in zip(mine, got)):
                counts['own bytes in the build'] += 1
            else:
                counts['DIFFERS from its own bytes'] += 1
                bad += 1
                print('OWN DIFFERS %-26s %#x -> %#x %s' % (f, rva, at, name))
        elif same(B, at, moved=True):
            counts['same bytes in both builds'] += 1
        else:
            counts['DIFFERS in the build'] += 1
            bad += 1
            print('DIFFERS   %-28s %#x -> %#x %s' % (f, rva, at, name))
    for f, name, ex, line in unresolved:
        print('UNRESOLVED %s:%d %s (%s)' % (f, line, name, ex))
    print('pins: %d; %s; unresolved RVA %d' % (len(pins), ', '.join('%s %d' % kv for kv in sorted(counts.items())), len(unresolved)))
    missing = [v for v in sorted(literals) if to_build(runs, starts, v) is None]
    print('address literals: %d, unmapped: %d' % (len(literals), len(missing)))
    for v in missing:
        print('  %#x %s' % (v, ' '.join(sorted(literals[v]))))
    mine = sorted(o for b, o in only if b == a.name)
    outside = [o for o in mine if not B.section(o)]
    print('places only this build has: %d, outside its image: %d; only other builds\' places: %d'
          % (len(mine), len(outside), sum(1 for b, o in only if b != a.name)))
    for o in outside:
        bad += 1
        print('  OUTSIDE %#x %s' % (o, ' '.join(sorted(only[(a.name, o)]))))
    checked = 0
    for f, name, build, at, want in onlypins:
        if build != a.name:
            continue
        got = B.raw(at, len(want)) or b''
        checked += 1
        if len(got) != len(want) or any(w >= 0 and w != g for w, g in zip(want, got)):
            bad += 1
            print('  DIFFERS   %-28s %#x %s (this build only)' % (f, at, name))
    print('pins of those places: %d' % checked)
    raw = raw_byte_checks()
    for f, line, name, kind in raw:
        print('  raw byte check %s:%d %s (%s)' % (f, line, name, kind))
    print('raw byte checks: %d' % len(raw))
    return 1 if bad else 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--name', required=True)
    ap.add_argument('--title', default=None)
    ap.add_argument('--pinned', required=True)
    ap.add_argument('--pinned-db')
    ap.add_argument('--build', required=True)
    ap.add_argument('--build-db')
    ap.add_argument('--out')
    ap.add_argument('--report')
    ap.add_argument('--verbose', '-v', action='store_true')
    ap.add_argument('--package', help='the store package the build ships in (KOJIMAPRODUCTIONSCo.Ltd.DSDC_1.4.1961.0): written '
                    'to the header as <Name>Package, how the launcher and Setup know a build whose executable they cannot read')
    ap.add_argument('--identity', choices=('file', 'code'), default='file',
                    help="what identifies the build in the header: its file's SHA-256 (Steam, Epic) or its code's (an "
                         "executable encrypted on disk, the Xbox app's; --build is then an image written in memory layout)")
    ap.add_argument('--check', metavar='HEADER', help='check mod/ pins and literals against HEADER instead of generating')
    a = ap.parse_args(argv)
    if a.check:
        sys.exit(check(a))
    b = Builder(a)
    runs = b.build()
    ident = a.name[0].upper() + a.name[1:]
    rows = []
    for i in range(0, len(runs), 4):
        rows.append('    ' + ''.join('{%#x,%#x,%#x},' % tuple(r) for r in runs[i:i + 4]))
    identity = ('\n// Its Sha256 is the SHA-256 of its code as loaded (mod/codehash.h): the executable is encrypted on disk.'
                if a.identity == 'code' else '')
    package = '\nconstexpr const char* %sPackage="%s";' % (ident, a.package) if a.package else ''
    text = HEADER.format(identity=identity, package=package, title=a.title or a.name, count=len(runs), pinned=b.P.sha256[:16], ident=ident,
                         sha=b.B.code_sha256() if a.identity == 'code' else b.B.sha256,
                         rows='\n'.join(rows), name=a.name)
    if a.out:
        open(a.out, 'w').write(text)
    rep = '\n'.join(b.report) + '\nruns: %d\n' % len(runs)
    if a.report:
        open(a.report, 'w').write(rep)
    print(rep, end='')


if __name__ == '__main__':
    main()
