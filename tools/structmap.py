#!/usr/bin/env python3
"""Match the functions and data of two compiles of the game by structure, not bytes (docs/design/xbox.md).

The Xbox app's ds.exe is another compile of the game than the pinned Steam ds.exe: the same sources two years later,
with other code generation (register allocation, frame registers, inlining), so the byte-level aligner of buildmap.py
pairs only the functions that compiled to the same bytes. This tool pairs the rest from what a recompile keeps:

  bytes    the pairs buildmap.py proves (equal bytes apart from moved displacements), when given
  rtti     the game's own reflection data (the Decima RTTI dump of each build, rtti_dump.py's JSON): per type name its
           constructor, destructor, GetRTTI function, script methods and message handlers by name, its exported
           functions by name, its descriptor and its vtables; then every vtable slot by slot
  string   a function that is the only one in its build referencing a string that occurs once in each build
  import   a function that is the only one referencing an import (dll!name) in each build
  calls    outward from every pair: the ordered calls and rip-relative references of the two functions are aligned on
           what is already paired; between two agreeing neighbours, a stretch of the same length pairs up position by
           position (a call with a call, a read of 8 bytes with a read of 8 bytes)
  callers  inward: a function whose callers are paired, called from the same place in each of them

Each pair keeps its evidence (the sources that voted for it, and how many) and a confidence: `high` for bytes, rtti,
string and import, and for a pair at least two independent neighbours agree on; `medium` for one neighbour's position
with a matching shape (instruction count, calls, references); nothing else is taken. A candidate another function
also claims, or that claims another, is left out (conflicts are listed, not guessed).

  python3 tools/structmap.py match --pinned ds.exe --pinned-db p.sqlite --pinned-rtti p.json \\
          --build xbox.exe --build-db b.sqlite --build-rtti b.json [--seed] --out map.json

The executables and databases stay outside the repository; the JSON holds RVAs and evidence only.
"""
import argparse
import bisect
import collections
import json
import sqlite3
import struct
import sys
import time
from difflib import SequenceMatcher


# ------------------------------------------------------------------ inputs
class Code:
    """One build's static code database (the RE kit's codedb: functions, direct calls, rip-relative references,
    strings, vtables), as plain Python structures."""

    def __init__(self, path):
        c = sqlite3.connect('file:%s?mode=ro' % path, uri=True)
        meta = dict(c.execute('select key,val from meta'))
        self.text_end = int(meta.get('text_end', '0'), 16) if meta.get('text_end') else 0
        self.funcs = {}             # start -> (end, ninsn)
        self.parent = {}            # chunk start -> its root function
        self.gap = set()                # leaf functions codedb found between unwind entries (they may hold several)
        for s, e, n, k, p in c.execute('select start,end,ninsn,kind,parent from functions'):
            self.funcs[s] = (e, n or 0)
            if k == 1 and p and p != s:
                self.parent[s] = p
            if k == 2:
                self.gap.add(s)
        self.starts = sorted(self.funcs)
        self.chunks = collections.defaultdict(list)     # root -> its pieces [(start, end)], the root's own first
        for st in self.starts:
            r = self.parent.get(st, st)
            self.chunks[r].append((st, self.funcs[st][0]))
        self.total = {r: sum(self.funcs[x][1] for x, _ in v) for r, v in self.chunks.items()}
        ev = collections.defaultdict(list)          # root function -> [(insn, class, target)]
        pending = []                                # code addresses loaded inside a merged leaf function
        for fi, ff, to in c.execute('select from_insn,from_func,"to" from calls'):
            if to in self.funcs and to not in self.parent:
                ev[ff].append((fi, 'c', to))
        for fi, ff, t, k, sz in c.execute('select from_insn,from_func,target,kind,size from refs'):
            if k in (3, 4):
                continue                            # call/jmp through a rip slot: an import or a pointer, kept as data
            if self.text_end and t < self.text_end:
                if t in self.funcs and t not in self.parent:
                    ev[ff].append((fi, 'f', t))     # the address of a function (a callback, a vtable-less table)
                elif t not in self.funcs:
                    pending.append((fi, t))
            else:
                ev[ff].append((fi, 'd%d' % (sz or 0), t))
        for fi, ff, t, k, sz in c.execute('select from_insn,from_func,target,kind,size from refs where kind in (3,4)'):
            ev[ff].append((fi, 'i', t))             # call [rip+slot]: an import slot
        for v in ev.values():
            v.sort()
        self.events = dict(ev)
        self.callers = collections.defaultdict(set)
        for f, v in self.events.items():
            for _, k, t in v:
                if k == 'c':
                    self.callers[t].add(f)
        # A call into the middle of a leaf function codedb merged with its neighbour starts a function there.
        inside = set()
        for fi, ff, to in c.execute('select from_insn,from_func,"to" from calls'):
            if to not in self.funcs:
                inside.add(to)
        self.splits = 0
        for fi, t in pending:
            if self.split_at(t) or t in self.funcs and t not in self.parent:
                f = self.root(fi)
                if f is not None:
                    self.events.setdefault(f, []).append((fi, 'f', t))
                    self.events[f].sort()
        for t in sorted(inside):
            if self.split_at(t):
                for fi, ff, to in c.execute('select from_insn,from_func,"to" from calls where "to"=?', (t,)):
                    f = self.root(fi)
                    if f is not None:
                        self.events.setdefault(f, []).append((fi, 'c', t))
                        self.events[f].sort()
                        self.callers[t].add(f)
        self.strings = {}
        for rva, text in c.execute('select rva,text from strings'):
            self.strings[rva] = text
        self.strrefs = collections.defaultdict(set)
        self.strref_at = collections.defaultdict(list)
        for s, fi, ff in c.execute('select string_rva,from_insn,from_func from strrefs'):
            self.strrefs[s].add(ff)
            self.strref_at[s].append((fi, ff))
        self.vtables = set(r for r, in c.execute('select rva from vtables'))
        self.dusers = collections.defaultdict(set)  # data item -> the functions referencing it
        for f, v in self.events.items():
            for _, k, t in v:
                if k[0] in 'di':
                    self.dusers[t].add(f)
        self.data_starts = sorted(self.dusers)      # every referenced data item: where a vtable read stops
        self.db = c

    def features(self, f, _cache={}):
        """Large immediates and member displacements (not frame slots) of a root function, as multisets: what a
        recompile keeps of a function's body however it allocates registers."""
        key = (id(self), f)
        if key not in _cache:
            k = collections.Counter(v for v, in self.db.execute('select imm from consts where from_func=?', (f,)))
            m = collections.Counter(v for v, in self.db.execute('select disp from mem where from_func=? and frame=0 and disp!=0', (f,)))
            _cache[key] = (k, m)
        return _cache[key]

    def next_data(self, rva):
        i = bisect.bisect_right(self.data_starts, rva)
        return self.data_starts[i] if i < len(self.data_starts) else None

    def split_at(self, t):
        """Start a function at t inside a leaf function (kind 2) that holds it: its events from t on move to the new
        one. False when t is no such place."""
        if t in self.funcs:
            return False
        i = bisect.bisect_right(self.starts, t) - 1
        if i < 0:
            return False
        s = self.starts[i]
        e, n = self.funcs[s]
        if s not in self.gap or not s < t < e:
            return False
        k = max(1, round(n * (t - s) / (e - s)))
        self.funcs[s], self.funcs[t] = (t, k), (e, max(1, n - k))
        self.starts.insert(i + 1, t)
        self.gap.add(t)
        self.chunks[s] = [(s, t)]
        self.chunks[t] = [(t, e)]
        self.total[s], self.total[t] = k, max(1, n - k)
        ev = self.events.get(s, [])
        mine = [x for x in ev if x[0] < t]
        moved = [x for x in ev if x[0] >= t]
        if moved:
            self.events[s], self.events[t] = mine, moved
            for _, kd, x in moved:
                if kd == 'c':
                    self.callers[x].add(t)
                    if not any(y == x and k2 == 'c' for _, k2, y in mine):
                        self.callers[x].discard(s)
                elif kd[0] in 'di' and hasattr(self, 'dusers'):
                    self.dusers[x].add(t)
                    if not any(y == x for _, _, y in mine):
                        self.dusers[x].discard(s)
        self.splits += 1
        return True

    def root(self, rva):
        """The root function holding rva (a chunk's parent), or None."""
        i = bisect.bisect_right(self.starts, rva) - 1
        if i < 0 or rva >= self.funcs[self.starts[i]][0]:
            return None
        s = self.starts[i]
        return self.parent.get(s, s)

    def ninsn(self, f):
        """Instructions of a root function and all its pieces (a function the compiler split keeps its body in
        chunks with their own unwind entries)."""
        return self.total.get(f, 0)


class Image:
    """A PE image (a file, or an image written in memory layout): bytes at an RVA, imports by name."""

    def __init__(self, path):
        self.d = open(path, 'rb').read()
        d = self.d
        o = struct.unpack_from('<I', d, 0x3c)[0] + 4
        nsec, optsize = struct.unpack_from('<H', d, o + 2)[0], struct.unpack_from('<H', d, o + 16)[0]
        opt = o + 20
        self.imagebase = struct.unpack_from('<Q', d, opt + 24)[0]
        self.sizeimage = struct.unpack_from('<I', d, opt + 56)[0]
        self.dirs = [struct.unpack_from('<II', d, opt + 112 + 8 * i) for i in range(16)]
        self.secs = []
        so = opt + optsize
        for i in range(nsec):
            name = d[so + 40 * i:so + 40 * i + 8].rstrip(b'\0').decode('latin1')
            vsize, va, rawsize, rawptr = struct.unpack_from('<IIII', d, so + 40 * i + 8)
            ch = struct.unpack_from('<I', d, so + 40 * i + 36)[0]
            self.secs.append(dict(name=name, vsize=vsize, va=va, rawsize=rawsize, rawptr=rawptr, code=bool(ch & 0x20000000)))
        t = next(s for s in self.secs if s['name'] == '.text')
        self.text = (t['va'], t['va'] + t['vsize'])

    def raw(self, rva, n):
        for s in self.secs:
            if s['va'] <= rva and rva + n <= s['va'] + s['rawsize']:
                o = s['rawptr'] + rva - s['va']
                return self.d[o:o + n]
        return None

    def q(self, rva):
        b = self.raw(rva, 8)
        return struct.unpack('<Q', b)[0] if b else None

    def cstr(self, rva, n=256):
        b = self.raw(rva, 1)
        if b is None:
            return None
        out = bytearray()
        while len(out) < n:
            c = self.raw(rva + len(out), 1)
            if not c or c == b'\0':
                break
            out += c
        return out.decode('latin1')

    def imports(self):
        """IAT slot RVA -> 'dll!name' (or 'dll!#ordinal')."""
        out = {}
        rva, size = self.dirs[1]
        if not rva:
            return out
        i = 0
        while True:
            e = self.raw(rva + 20 * i, 20)
            if not e or e == b'\0' * 20:
                break
            ilt, _, _, name, iat = struct.unpack('<IIIII', e)
            dll = (self.cstr(name) or '?').lower()
            k = 0
            while True:
                v = self.q((ilt or iat) + 8 * k)
                if not v:
                    break
                fn = '#%d' % (v & 0xffff) if v >> 63 else (self.cstr((v & 0x7fffffff) + 2) or '?')
                out[iat + 8 * k] = dll + '!' + fn
                k += 1
            i += 1
        return out

    def vtable(self, rva, most=4096, stop=None):
        """The function pointers of a vtable at rva: consecutive slots pointing into .text, up to `stop` (the next
        item code references: vtables of a build without MSVC RTTI lie back to back)."""
        out = []
        if stop is not None:
            most = min(most, max(1, (stop - rva) // 8))
        while len(out) < most:
            v = self.q(rva + 8 * len(out))
            if v is None or not self.text[0] <= v - self.imagebase < self.text[1]:
                break
            out.append(v - self.imagebase)
        return out


def rtti(path):
    j = json.load(open(path))
    return {t['name']: t for t in j['types']}, j.get('exports', [])


def hx(v):
    return int(v, 16) if isinstance(v, str) else v


# ------------------------------------------------------------------ matching
STRONG = ('bytes', 'rtti', 'string', 'import', 'export', 'hand', 'samebytes')


class Matcher:
    """A map of pinned-build function starts (and data items) to the build's, grown from anchors by votes."""

    def __init__(self, P, B, ip=None, ib=None, say=None):
        self.P, self.B, self.ip, self.ib = P, B, ip, ib
        self.say = say or (lambda *a: None)
        self.f, self.fb = {}, {}           # functions: pinned -> build, build -> pinned
        self.d, self.db = {}, {}           # data items: pinned -> build, build -> pinned
        self.why = {}                      # pinned function -> {source: votes}
        self.dwhy = {}
        self.votes = collections.defaultdict(collections.Counter)    # pinned function -> Counter(build function)
        self.vsrc = collections.defaultdict(lambda: collections.defaultdict(collections.Counter))
        self.dvotes = collections.defaultdict(collections.Counter)
        self.dvsrc = collections.defaultdict(lambda: collections.defaultdict(collections.Counter))
        self.conflicts = {}
        self.done = set()                  # pairs whose neighbourhood has been read
        self.vdone = set()                 # vtable pairs whose slots have been read

    # votes
    def vote(self, a, b, src, w=1):
        if a is None or b is None:
            return
        a, b = self.P.parent.get(a, a), self.B.parent.get(b, b)
        if src in STRONG + ('vtable',):        # a named or slotted function starts there, whatever codedb merged
            self.P.split_at(a); self.B.split_at(b)
        if a not in self.P.funcs or b not in self.B.funcs:
            return
        self.votes[a][b] += w
        self.vsrc[a][b][src] += w

    def dvote(self, a, b, src, w=1):
        self.dvotes[a][b] += w
        self.dvsrc[a][b][src] += w

    def pair(self, a, b, why):
        self.f[a], self.fb[b] = b, a
        self.why[a] = dict(why)

    def dpair(self, a, b, why):
        self.d[a], self.db[b] = b, a
        self.dwhy[a] = dict(why)

    def shape_ok(self, a, b):
        """Two functions could be one source function: instruction counts within a factor of two (or a few
        instructions apart), and neither has calls when the other has none... within reason."""
        na, nb = self.P.ninsn(a), self.B.ninsn(b)
        if abs(na - nb) <= 6:
            return True
        if not na or not nb or not 0.5 <= na / nb <= 2.0:
            return False
        ca = sum(1 for _, k, _ in self.P.events.get(a, ()) if k == 'c')
        cb = sum(1 for _, k, _ in self.B.events.get(b, ()) if k == 'c')
        return abs(ca - cb) <= max(3, max(ca, cb) // 2)

    def inlined_ok(self, a, b):
        """The build's function is the pinned one with its callees inlined (or their fast paths): its size within a
        factor of three of the pinned function's and its callees' together, and it calls none of them."""
        callees = [t for _, k, t in self.P.events.get(a, ()) if k == 'c']
        if not callees:
            return False
        na = self.P.ninsn(a) + sum(self.P.ninsn(t) for t in callees)
        nb = self.B.ninsn(b)
        called = {t for _, k, t in self.B.events.get(b, ()) if k == 'c'}
        return bool(na and nb) and 1 / 3 <= na / nb <= 3.0 and not any(self.f.get(t) in called for t in callees)

    def accept(self, strong_only=False):
        """Take every voted pair that is unambiguous both ways. Returns how many were taken."""
        rev = collections.defaultdict(collections.Counter)
        for a, c in self.votes.items():
            if a in self.f:
                continue
            for b, w in c.items():
                if b not in self.fb:
                    rev[b][a] += w
        took = 0
        for a, c in list(self.votes.items()):
            if a in self.f:
                continue
            cand = [(w, b) for b, w in c.items() if b not in self.fb]
            if not cand:
                continue
            cand.sort(reverse=True)
            w, b = cand[0]
            w2 = cand[1][0] if len(cand) > 1 else 0
            src = self.vsrc[a][b]
            strong = any(s in STRONG for s in src)
            if strong_only and not strong:
                continue
            r = rev[b].most_common(2)
            if r[0][0] != a or (len(r) > 1 and r[1][1] * 2 > r[0][1] and not strong):
                self.conflicts[a] = sorted(((b2, w2_) for w2_, b2 in cand[:4]), key=lambda x: -x[1])
                continue
            if strong:
                if w2 and any(s in STRONG for s in self.vsrc[a][cand[1][1]]):
                    self.conflicts[a] = [(b_, w_) for w_, b_ in cand[:4]]
                    continue
            else:
                # a candidate many paired neighbours agree on is taken even when its shape differs (the compiler
                # inlined another callee into it): its evidence says so
                overwhelming = w >= 8 and w2 * 10 <= w
                if w2 * 2 > w or not (self.shape_ok(a, b) or overwhelming):
                    self.conflicts[a] = [(b_, w_) for w_, b_ in cand[:4]]
                    continue
                if not self.shape_ok(a, b):
                    src = dict(src); src['shape differs'] = 1
            self.pair(a, b, src)
            self.conflicts.pop(a, None)
            took += 1
        return took

    def accept_data(self):
        took = 0
        for a, c in self.dvotes.items():
            if a in self.d:
                continue
            (b, w), = c.most_common(1)
            others = sum(c.values()) - w
            if b in self.db or others * 3 > w:
                continue
            sp, sb = self.P_str(a), self.B_str(b)
            if (sp is not None or sb is not None) and sp != sb:
                continue                                  # a string pairs only with the same text
            self.dpair(a, b, self.dvsrc[a][b])
            took += 1
        return took

    def P_str(self, a):
        return self.P.strings.get(a)

    def B_str(self, b):
        return self.B.strings.get(b)

    # anchors
    def seed_pairs(self, pairs, src='bytes'):
        for a, b in pairs:
            self.vote(a, b, src, 4)

    def rtti_anchors(self, rp, rb, exports_p=(), exports_b=()):
        n = 0
        for name, tp in rp.items():
            tb = rb.get(name)
            if not tb or tp.get('kind') != tb.get('kind'):
                continue
            if tp.get('rva') and tb.get('rva'):
                self.dvote(hx(tp['rva']), hx(tb['rva']), 'rtti')
            if tp.get('kind') != 'compound':
                continue
            for k in ('ctor', 'ctor_impl', 'dtor', 'dtor_impl', 'from_string', 'to_string', 'exported_symbols'):
                if tp.get(k) and tb.get(k):
                    self.vote(hx(tp[k]), hx(tb[k]), 'rtti'); n += 1
            gp, gb = tp.get('get_rtti') or [], tb.get('get_rtti') or []
            if len(gp) == len(gb):
                for x, y in zip(gp, gb):
                    self.vote(hx(x), hx(y), 'rtti'); n += 1
            sm = {(m['name'], m.get('args')): m['fn'] for m in tp.get('functions') or [] if m.get('fn')}
            for m in tb.get('functions') or []:
                k = (m['name'], m.get('args'))
                if k in sm and m.get('fn'):
                    self.vote(hx(sm[k]), hx(m['fn']), 'rtti'); n += 1
            hp = collections.defaultdict(list)
            for m in tp.get('message_handlers') or []:
                hp[m['message']].append(m['fn'])
            hb = collections.defaultdict(list)
            for m in tb.get('message_handlers') or []:
                hb[m['message']].append(m['fn'])
            for msg, fs in hp.items():
                if len(fs) == 1 and len(hb.get(msg, ())) == 1:
                    self.vote(hx(fs[0]), hx(hb[msg][0]), 'rtti'); n += 1
            vp, vb = tp.get('vtables') or [], tb.get('vtables') or []
            if len(vp) == len(vb):
                for x, y in zip(vp, vb):
                    self.dvote(hx(x), hx(y), 'rtti')
                    self.P.vtables.add(hx(x)); self.B.vtables.add(hx(y))
        ep = {e['name']: e['fn'] for e in exports_p}
        for e in exports_b:
            if e['name'] in ep:
                self.vote(hx(ep[e['name']]), hx(e['fn']), 'export'); n += 1
        return n

    def export_anchors(self, exports_p):
        """The pinned build's exported functions (rtti_dump's list: name, function) found in the build by their name
        string: the function registered next to it is the nearest code address loaded before the string, in the
        function that loads the string, or, when that function only takes the address as an argument (another
        compile moved the registration into a helper), before the one call of that helper."""
        bytext = collections.defaultdict(list)
        for r, t in self.B.strings.items():
            bytext[t].append(r)
        n = 0
        for e in exports_p:
            a = hx(e['fn'])
            rs = bytext.get(e['name'], [])
            if len(rs) != 1 or len(self.B.strref_at.get(rs[0], ())) != 1:
                continue
            at, R = self.B.strref_at[rs[0]][0]
            fn = None
            before = [t for i, k, t in self.B.events.get(R, ()) if k == 'f' and i < at]
            if before:
                fn = before[-1]
            else:
                sites = [(i, f) for f in self.B.callers.get(R, ()) for i, k, t in self.B.events.get(f, ()) if k == 'c' and t == R]
                if len(sites) == 1:
                    i0, f = sites[0]
                    before = [t for i, k, t in self.B.events.get(f, ()) if k == 'f' and i < i0]
                    if before:
                        fn = before[-1]
            if fn is None:
                continue
            if fn in self.B.funcs and not self.shape_ok(a, fn):
                # the pinned export is a thunk (one jump) to its body, which the build registers directly
                ev = self.P.events.get(a, ())
                if self.P.ninsn(a) <= 2 and len(ev) == 1 and ev[0][1] == 'c' and self.shape_ok(ev[0][2], fn):
                    a = ev[0][2]
                elif not self.inlined_ok(a, fn):
                    continue
            self.vote(a, fn, 'export'); n += 1
        return n

    def vtable_slots(self):
        """Every paired vtable slot by slot: equal counts position by position, else aligned on paired slots."""
        n = 0
        for a, b in list(self.d.items()):
            if (a, b) in self.vdone or a not in self.P.vtables or b not in self.B.vtables:
                continue
            self.vdone.add((a, b))
            sa = self.ip.vtable(a, stop=self.P.next_data(a)) if self.ip else []
            sb = self.ib.vtable(b, stop=self.B.next_data(b)) if self.ib else []
            if len(sa) < 1 or len(sb) < 1:
                continue
            if len(sa) == len(sb):
                for x, y in zip(sa, sb):
                    self.vote(x, y, 'vtable'); n += 1
                continue
            n += self._align([(i, 'v', x) for i, x in enumerate(sa)], [(i, 'v', y) for i, y in enumerate(sb)], 'vtable')
        return n

    def string_anchors(self):
        bytext = collections.defaultdict(list)
        for r, t in self.B.strings.items():
            bytext[t].append(r)
        ptext = collections.defaultdict(list)
        for r, t in self.P.strings.items():
            ptext[t].append(r)
        n = 0
        for t, rs in ptext.items():
            bs = bytext.get(t)
            if len(rs) != 1 or not bs or len(bs) != 1 or len(t) < 4:
                continue
            self.dvote(rs[0], bs[0], 'string', 2)
            fa, fb = self.P.strrefs.get(rs[0], ()), self.B.strrefs.get(bs[0], ())
            if len(fa) == 1 and len(fb) == 1:
                self.vote(next(iter(fa)), next(iter(fb)), 'string'); n += 1
        return n

    def import_anchors(self):
        if not self.ip or not self.ib:
            return 0
        ia, ib = self.ip.imports(), self.ib.imports()
        bn = collections.defaultdict(list)
        for slot, nm in ib.items():
            bn[nm].append(slot)
        users_p, users_b = collections.defaultdict(set), collections.defaultdict(set)
        for f, ev in self.P.events.items():
            for _, k, t in ev:
                if t in ia:
                    users_p[t].add(f)
        for f, ev in self.B.events.items():
            for _, k, t in ev:
                if t in ib:
                    users_b[t].add(f)
        n = 0
        for slot, nm in ia.items():
            if len(bn.get(nm, ())) != 1:
                continue
            other = bn[nm][0]
            self.dvote(slot, other, 'import', 4)
            if len(users_p[slot]) == 1 and len(users_b[other]) == 1:
                self.vote(next(iter(users_p[slot])), next(iter(users_b[other])), 'import'); n += 1
        return n

    # propagation
    def _tok_p(self, k, t):
        if k in ('c', 'f', 'v'):
            return (k, self.f.get(t, ('?p', t)))
        return (k, self.d.get(t, ('?p', t)))

    def _tok_b(self, k, t):
        if k in ('c', 'f', 'v'):
            return (k, t if t in self.fb else ('?b', t))
        return (k, t if t in self.db else ('?b', t))

    def _align(self, ea, eb, src, w=1):
        """Align two ordered event lists on what is paired; vote for the unpaired events of equal stretches between
        two agreeing neighbours (and before the first and after the last when the two lists start or end there)."""
        ta = [self._tok_p(k, t) for _, k, t in ea]
        tb = [self._tok_b(k, t) for _, k, t in eb]
        blocks = SequenceMatcher(None, ta, tb, autojunk=False).get_matching_blocks()
        n, pa, pb = 0, 0, 0
        for blk in blocks:
            ga, gb = ea[pa:blk.a], eb[pb:blk.b]
            if ga and gb:
                n += self._gap(ga, gb, src, w)
            pa, pb = blk.a + blk.size, blk.b + blk.size
        return n

    def _gap(self, ga, gb, src, w):
        n = 0
        if len(ga) == len(gb) and all(x[1] == y[1] for x, y in zip(ga, gb)):
            todo = list(zip(ga, gb))
        else:                                   # the same stretch per class (calls with calls, reads with reads)
            todo = []
            for cls in set(x[1] for x in ga) | set(y[1] for y in gb):
                xa, xb = [x for x in ga if x[1] == cls], [y for y in gb if y[1] == cls]
                if len(xa) == len(xb):
                    todo += list(zip(xa, xb))
                elif cls == 'c':
                    # inlining changed the count: one unpaired call left on each side between two agreeing neighbours
                    ua = [x for x in xa if x[2] not in self.f]
                    ub = [y for y in xb if y[2] not in self.fb]
                    if len(ua) == 1 and len(ub) == 1:
                        todo.append((ua[0], ub[0]))
        for (_, k, x), (_, _, y) in todo:
            if k in ('c', 'f', 'v'):
                if x not in self.f and y not in self.fb:
                    self.vote(x, y, src, w); n += 1
            elif x not in self.d and y not in self.db and not k.startswith('i'):
                self.dvote(x, y, src, w); n += 1
            elif k == 'i' and x not in self.d and y not in self.db:
                self.dvote(x, y, src, w); n += 1
        return n

    def neighbours(self):
        """Read every new pair's calls and references; read callers of new pairs. Returns the votes cast."""
        n = 0
        for a, b in list(self.f.items()):
            if (a, b) in self.done:
                continue
            self.done.add((a, b))
            n += self._align(self.P.events.get(a, []), self.B.events.get(b, []), 'calls')
            # inward: callers of the pair that are not paired yet, matched by where they call it among their own calls
            ca = [c for c in self.P.callers.get(a, ()) if c not in self.f]
            cb = [c for c in self.B.callers.get(b, ()) if c not in self.fb]
            if len(ca) == 1 and len(cb) == 1:
                self.vote(ca[0], cb[0], 'callers'); n += 1
        return n

    # similarity: what propagation by position leaves (inlining changed the call sequences, a virtual's slot moved)
    def _slots(self):
        """pinned function -> [(build vtable slots, index)] over every paired vtable."""
        out = collections.defaultdict(list)
        if not self.ip:
            return out
        for a, b in self.d.items():
            if a not in self.P.vtables or b not in self.B.vtables:
                continue
            sa = self.ip.vtable(a, stop=self.P.next_data(a))
            sb = self.ib.vtable(b, stop=self.B.next_data(b))
            for i, x in enumerate(sa):
                out[x].append((sb, i, len(sa)))
        return out

    def candidates(self, a, slots):
        c = collections.Counter()
        for x in self.P.callers.get(a, ()):
            if x in self.f:
                for _, k, t in self.B.events.get(self.f[x], ()):
                    if k == 'c' and t not in self.fb:
                        c[t] += 1
        for _, k, t in self.P.events.get(a, ()):
            if k == 'c' and t in self.f:
                for y in self.B.callers.get(self.f[t], ()):
                    if y not in self.fb:
                        c[y] += 1
            elif k[0] in 'di' and t in self.d:
                users = self.B.dusers.get(self.d[t], ())
                if len(users) <= 40:
                    for y in users:
                        if y not in self.fb:
                            c[y] += 1
        for sb, i, n in slots.get(a, ()):
            for j in range(max(0, i - 2), min(len(sb), i + 3)):
                if sb[j] not in self.fb:
                    c[sb[j]] += 3 if j == i and len(sb) == n else 1
        for b, _ in self.conflicts.get(a, ()):
            if b not in self.fb:
                c[b] += 1
        return [b for b, _ in c.most_common(24)]

    @staticmethod
    def _dice(x, y):
        """Dice similarity of two multisets (Counters)."""
        n = sum(x.values()) + sum(y.values())
        return 2 * sum((x & y).values()) / n if n else None

    def similarity(self, a, b):
        """How alike a pinned function and a build function are, 0..1: their calls, callers and references (through
        the map; an unpaired one counts against), strings, large immediates, member displacements and length."""
        def mapped_p(events, kinds, m):
            return collections.Counter(m.get(t, ('?', t)) for _, k, t in events if k[0] in kinds)

        def plain_b(events, kinds):
            return collections.Counter(t for _, k, t in events if k[0] in kinds)
        ea, eb = self.P.events.get(a, ()), self.B.events.get(b, ())
        parts = [
            (3, self._dice(mapped_p(ea, 'cf', self.f), plain_b(eb, 'cf'))),
            (2, self._dice(collections.Counter(self.f.get(x, ('?', x)) for x in self.P.callers.get(a, ())),
                           collections.Counter(self.B.callers.get(b, ())))),
            (2, self._dice(mapped_p(ea, 'di', self.d), plain_b(eb, 'di'))),
        ]
        ka, ma = self.P.features(a)
        kb, mb = self.B.features(b)
        parts += [(2, self._dice(ka, kb)), (3, self._dice(ma, mb))]
        na, nb = self.P.ninsn(a), self.B.ninsn(b)
        parts.append((2, min(na, nb) / max(na, nb) if na and nb else None))
        w = sum(x for x, v in parts if v is not None)
        return sum(x * v for x, v in parts if v is not None) / w if w else 0.0

    def similar(self, only=None, floor=0.55, margin=0.1):
        """Pair every unpaired function (or those of `only`) whose best candidate is clearly the best, both ways."""
        slots = self._slots()
        best = {}
        todo = [a for a in (only if only is not None else self.P.funcs) if a not in self.f and a not in self.P.parent]
        for a in todo:
            cs = self.candidates(a, slots)
            if not cs:
                continue
            sc = sorted(((self.similarity(a, b), b) for b in cs), reverse=True)
            s1, b1 = sc[0]
            s2 = sc[1][0] if len(sc) > 1 else 0.0
            if s1 >= floor and s1 - s2 >= margin:
                best[a] = (s1, b1, s2)
        claim = collections.defaultdict(list)
        for a, (s, b, _) in best.items():
            claim[b].append((s, a))
        took = 0
        for b, cl in claim.items():
            cl.sort(reverse=True)
            if len(cl) > 1 and cl[0][0] - cl[1][0] < margin:
                continue
            s, a = cl[0]
            self.pair(a, b, {'similar': round(s, 2), 'runner-up': round(best[a][2], 2)})
            took += 1
        return took

    def same_bytes(self, focus, placer):
        """The functions of `focus` still unpaired whose whole code, displacements as wildcards, occurs exactly once in
        the build's code, at a function start nobody holds (the same bytes in another place: the aligner pairs only in
        order)."""
        code = placer.ib.raw(0x1000, self.B.text_end - 0x1000)
        took = 0
        for a in sorted(focus):
            if a in self.f or a in self.P.parent:
                continue
            xs = [i for i in placer._dis('p', a) if i.mnem != 'int3']
            if not xs or sum(i.size for i in xs) < 12:
                continue
            pat = [None if t == '??' else int(t, 16) for i in xs for t in wildcard(i, placer.pbase)]
            hits = find_all(code, pat)
            if len(hits) != 1:
                continue
            b = hits[0] + 0x1000
            self.B.split_at(b)
            if b in self.B.funcs and b not in self.fb:
                self.pair(a, b, {'samebytes': 1})
                took += 1
        return took

    def deep(self, focus, placer, floor=0.5, margin=0.12):
        """The pinned functions of `focus` still unpaired: a wider candidate set (references shared through the map with
        up to 200 users, vtable neighbours four slots either side, the callees of their callers' partners) scored by
        half the similarity and half the share of instructions that align by shape. Taken when clearly the best."""
        slots = self._slots()
        took = 0
        for a in sorted(focus):
            if a in self.f or a in self.P.parent:
                continue
            cs = collections.Counter({b: 1 for b in self.candidates(a, slots)})
            for _, k, t in self.P.events.get(a, ()):
                if k[0] in 'di' and t in self.d:
                    users = self.B.dusers.get(self.d[t], ())
                    if len(users) <= 200:
                        for y in users:
                            if y not in self.fb:
                                cs[y] += 1
            for sb, i, n in slots.get(a, ()):
                for j in range(max(0, i - 4), min(len(sb), i + 5)):
                    if sb[j] not in self.fb:
                        cs[sb[j]] += 1
            sc = []
            for b, _ in cs.most_common(40):
                if b in self.fb or b not in self.B.funcs:
                    continue
                sc.append((0.5 * self.similarity(a, b) + 0.5 * placer.compare(a, b), b))
            sc.sort(reverse=True)
            if not sc:
                continue
            s1, b1 = sc[0]
            s2 = sc[1][0] if len(sc) > 1 else 0.0
            if s1 >= floor and s1 - s2 >= margin:
                self.pair(a, b1, {'deep': round(s1, 2), 'runner-up': round(s2, 2)})
                took += 1
        return took

    def run(self, rounds=40):
        t = time.time()
        while self.accept(strong_only=True):
            pass
        self.accept_data()
        self.vtable_slots()
        for i in range(rounds):
            v = self.neighbours()
            took = self.accept()
            dt = self.accept_data()
            if self.ip:
                self.vtable_slots()
            self.say('round %d: %d votes, %d functions (+%d), %d data (+%d), %.0fs' % (i, v, len(self.f), took, len(self.d), dt, time.time() - t))
            if not took and not dt:
                break

    def confidence(self, a):
        w = self.why.get(a, {})
        if 'shape differs' in w:
            return 'medium'
        if 'deep' in w:
            return 'medium'
        if 'similar' in w:
            return 'high' if w['similar'] >= 0.8 and w['similar'] - w['runner-up'] >= 0.3 else 'medium'
        if any(s in STRONG for s in w):
            return 'high'
        if sum(w.values()) >= 2 or 'vtable' in w:
            return 'high'
        return 'medium'

    def dump(self):
        return {
            'functions': {'%#x' % a: {'build': '%#x' % b, 'confidence': self.confidence(a),
                                      'evidence': {k: v for k, v in sorted(self.why[a].items())}}
                          for a, b in sorted(self.f.items())},
            'data': {'%#x' % a: {'build': '%#x' % b, 'evidence': {k: v for k, v in sorted(self.dwhy[a].items())}}
                     for a, b in sorted(self.d.items())},
            'conflicts': {'%#x' % a: [['%#x' % b, w] for b, w in c] for a, c in sorted(self.conflicts.items()) if a not in self.f},
        }


# ------------------------------------------------------------------ instructions
import re  # noqa: E402
import subprocess  # noqa: E402

_LINE = re.compile(r'\s*([0-9a-f]+):\t((?:[0-9a-f]{2} )+)\s*\t?(.*)$')
_REGS = {}
for _cls, _names in (('q', 'rax rbx rcx rdx rsi rdi rbp r8 r9 r10 r11 r12 r13 r14 r15'),
                     ('d', 'eax ebx ecx edx esi edi ebp r8d r9d r10d r11d r12d r13d r14d r15d'),
                     ('w', 'ax bx cx dx si di bp r8w r9w r10w r11w r12w r13w r14w r15w'),
                     ('b', 'al bl cl dl sil dil bpl r8b r9b r10b r11b r12b r13b r14b r15b ah bh ch dh')):
    for _n in _names.split():
        _REGS[_n] = _cls
_REG = re.compile(r'\b(' + '|'.join(sorted(_REGS, key=len, reverse=True)) + r')\b')
_VREG = re.compile(r'\b([xyz]mm)\d+\b')
_FRAME = re.compile(r'\[(?:rsp|rbp)(?:[+-]0x[0-9a-f]+)?\]')
_TARGET = re.compile(r'(?:\[rip[+-]0x[0-9a-f]+\]\s*#\s*0x([0-9a-f]+).*$)|(?:^(?:call|jmp|j\w+|loop\w*)\s+0x([0-9a-f]+)\b.*$)')


class Insn(collections.namedtuple('Insn', 'rva size raw text')):
    @property
    def mnem(self):
        return self.text.split(' ', 1)[0]


def disasm(path, imagebase, start, end):
    """[Insn] of [start, end) by objdump (Intel syntax), padding int3 kept."""
    out = subprocess.run(['x86_64-w64-mingw32-objdump', '-d', '-w', '-M', 'intel', '--start-address=%#x' % (imagebase + start),
                          '--stop-address=%#x' % (imagebase + end), path], capture_output=True, text=True, check=True).stdout
    rows = []
    for line in out.splitlines():
        m = _LINE.match(line)
        if m:
            raw = bytes.fromhex(m.group(2).replace(' ', ''))
            rows.append(Insn(int(m.group(1), 16) - imagebase, len(raw), raw, ' '.join(m.group(3).split())))
    return rows


def target_of(insn, imagebase):
    """The RVA a direct branch or a rip-relative operand reaches, else None."""
    m = _TARGET.search(insn.text)
    if not m:
        return None
    return int(m.group(1) or m.group(2), 16) - imagebase


def shape(insn, imagebase, place):
    """The instruction with its registers as classes, frame slots as one token and its target through `place`
    (an RVA -> a comparable token): what a recompile keeps when only register allocation and the frame differ."""
    t = insn.text
    tgt = target_of(insn, imagebase)
    t = re.sub(r'\s*#.*$', '', t)
    if tgt is not None:
        t = re.sub(r'\[rip[+-]0x[0-9a-f]+\]', '[T]', t)
        t = re.sub(r'^((?:call|jmp|j\w+|loop\w*)\s+)0x[0-9a-f]+\b.*$', r'\1T', t)
        t += ' ' + str(place(tgt))
    t = _FRAME.sub('[F]', t)
    t = _REG.sub(lambda m: _REGS[m.group(1)], t)
    t = _VREG.sub(r'\1', t)
    return t


def exact(insn, imagebase, place):
    """The instruction with only its target through `place` (registers kept)."""
    t = re.sub(r'\s*#.*$', '', insn.text)
    tgt = target_of(insn, imagebase)
    if tgt is not None:
        t = re.sub(r'\[rip[+-]0x[0-9a-f]+\]', '[T]', t)
        t = re.sub(r'^((?:call|jmp|j\w+|loop\w*)\s+)0x[0-9a-f]+\b.*$', r'\1T', t)
        t += ' ' + str(place(tgt))
    return t


def align_insns(xa, xb):
    """Pairs (i, j) of instructions of two compiles of one function: equal shapes in order (SequenceMatcher), then in
    each gap between two agreeing stretches, instructions with the same mnemonic in order. Returns {i: (j, how)},
    how 'shape' (the same shape) or 'mnemonic'."""
    out = {}
    sm = SequenceMatcher(None, xa, xb, autojunk=False)
    pa = pb = 0
    for blk in sm.get_matching_blocks():
        ga, gb = list(range(pa, blk.a)), list(range(pb, blk.b))
        if ga and gb:
            ma = [xa[i].split(' ', 1)[0] for i in ga]
            mb = [xb[j].split(' ', 1)[0] for j in gb]
            for g in SequenceMatcher(None, ma, mb, autojunk=False).get_matching_blocks():
                for k in range(g.size):
                    out[ga[g.a + k]] = (gb[g.b + k], 'mnemonic')
        for k in range(blk.size):
            out[blk.a + k] = (blk.b + k, 'shape')
        pa, pb = blk.a + blk.size, blk.b + blk.size
    return out


class Placer:
    """Instruction-level alignment inside paired functions: where each pinned-build instruction is in the build, and
    whether it does the same thing there (the same shape: the same operation, operand kinds, displacements, immediates
    and targets through the map; registers and frame slots may differ)."""

    def __init__(self, ppath, bpath, pbase, bbase, P, B, f, d):
        self.ppath, self.bpath, self.pbase, self.bbase = ppath, bpath, pbase, bbase
        self.P, self.B, self.f, self.d = P, B, f, d
        self.fb = {v: k for k, v in f.items()}
        self.db = {v: k for k, v in d.items()}
        self.cache = {}

    def _place_p(self, pieces):
        def place(t):
            if any(lo <= t < hi for lo, hi in pieces):
                return 'L'
            if t in self.f:
                return 'F%x' % self.f[t]
            if t in self.d:
                return 'D%x' % self.d[t]
            return 'C?' if t < self.P.text_end else 'D?'
        return place

    def _place_b(self, pieces):
        def place(t):
            if any(lo <= t < hi for lo, hi in pieces):
                return 'L'
            if t in self.fb:
                return 'F%x' % t
            if t in self.db:
                return 'D%x' % t
            return 'C?' if t < self.B.text_end else 'D?'
        return place

    def _dis(self, side, f):
        key = (side, f)
        if key not in self.cache:
            C, path, base = (self.P, self.ppath, self.pbase) if side == 'p' else (self.B, self.bpath, self.bbase)
            self.cache[key] = [i for lo, hi in C.chunks.get(f, [(f, C.funcs[f][0])]) for i in disasm(path, base, lo, hi)]
        return self.cache[key]

    def compare(self, a, b):
        """The share of instructions of a pinned function and a build function that align by shape (0..1), for a pair
        not yet in the map (the map's own pairs place their targets)."""
        xa, xb = self._dis('p', a), self._dis('b', b)
        if not xa or not xb:
            return 0.0
        ra = self.P.chunks.get(a, [(a, self.P.funcs[a][0])])
        rb = self.B.chunks.get(b, [(b, self.B.funcs[b][0])])
        pa, pb = self._place_p(ra), self._place_b(rb)
        sa = [shape(i, self.pbase, pa) for i in xa if i.mnem != 'int3']
        sb = [shape(i, self.bbase, pb) for i in xb if i.mnem != 'int3']
        if not sa or not sb:
            return 0.0
        n = sum(blk.size for blk in SequenceMatcher(None, sa, sb, autojunk=False).get_matching_blocks())
        return n / max(len(sa), len(sb))

    def function(self, a):
        """(pinned insns, build insns, {i: (j, how)}, exact texts a, b) of a paired root function, cached."""
        if a in self.cache:
            return self.cache[a]
        b = self.f[a]
        xa = [i for lo, hi in self.P.chunks.get(a, [(a, self.P.funcs[a][0])]) for i in disasm(self.ppath, self.pbase, lo, hi)]
        xb = [i for lo, hi in self.B.chunks.get(b, [(b, self.B.funcs[b][0])]) for i in disasm(self.bpath, self.bbase, lo, hi)]
        ra, rb = self.P.chunks.get(a, [(a, self.P.funcs[a][0])]), self.B.chunks.get(b, [(b, self.B.funcs[b][0])])
        pa, pb = self._place_p(ra), self._place_b(rb)
        sa = [shape(i, self.pbase, pa) for i in xa]
        sb = [shape(i, self.bbase, pb) for i in xb]
        al = align_insns(sa, sb)
        r = (xa, xb, al, [exact(i, self.pbase, pa) for i in xa], [exact(i, self.bbase, pb) for i in xb], sa, sb)
        self.cache[a] = r
        return r

    def site(self, rva, n):
        """Where the n bytes at pinned RVA rva are in the build, and the verdict on them:
        same     every instruction they cover has the same shape and the same registers in the build
        entry    a function's first bytes: the function is paired, its prologue compiled otherwise
        regs     the same shapes, other registers or frame slots (a hook that reads a register must be checked)
        partial  the first instruction has the same shape, a later one does not
        differs  the first instruction is placed by its mnemonic only (another operand, displacement or immediate)
        unplaced the function is not paired, or the instruction has no counterpart."""
        a = self.P.root(rva)
        if a is None or a not in self.f:
            return dict(verdict='unplaced', why='function %s not paired' % ('%#x' % a if a else '-'))
        xa, xb, al, ea, eb, sa, sb = self.function(a)
        idx = {x.rva: i for i, x in enumerate(xa)}
        if rva not in idx:
            return dict(verdict='unplaced', why='not at an instruction start of %#x' % a, func=a, bfunc=self.f[a])
        i0 = idx[rva]
        cover = []
        i = i0
        while i < len(xa) and xa[i].rva < rva + n:
            cover.append(i)
            i += 1
        rows, kinds = [], []
        for i in cover:
            j = al.get(i)
            if j is None:
                rows.append((xa[i].text, None)); kinds.append('none')
                continue
            j, how = j
            rows.append((xa[i].text, xb[j].text))
            kinds.append('same' if how == 'shape' and ea[i] == eb[j] else 'regs' if how == 'shape' else 'mnemonic')
        first = al.get(i0)
        if first is None and rva == a:
            # a function's entry: the function is paired, so its first byte is the build function's first byte; its
            # prologue was compiled otherwise (a call needs nothing more; a detour there must be checked)
            out = dict(verdict='entry', func=a, bfunc=self.f[a], rows=rows, site=self.f[a])
            return out
        if first is None:
            v = 'unplaced'
        elif kinds[0] == 'mnemonic':
            v = 'differs'
        elif any(k in ('none', 'mnemonic') for k in kinds):
            v = 'partial'
        elif all(k == 'same' for k in kinds):
            v = 'same'
        else:
            v = 'regs'
        out = dict(verdict=v, func=a, bfunc=self.f[a], rows=rows)
        if first is not None:
            out['site'] = xb[first[0]].rva
        return out

    def runs(self, a):
        """Map runs of a paired function: its start, and each instruction placed by shape (its whole length when it is
        as long in the build, else its first byte)."""
        xa, xb, al, *_ = self.function(a)
        out = [[a, self.f[a], 1]]
        for i, (j, how) in sorted(al.items()):
            if how != 'shape':
                continue
            n = xa[i].size if xa[i].size == xb[j].size else 1
            out.append([xa[i].rva, xb[j].rva, n])
        return out


_REL = re.compile(r'^(?:call|jmp|j\w+|loop\w*|jrcxz|jecxz)\b')


def wildcard(insn, imagebase=0x140000000):
    """The instruction's bytes as a signature: its rip displacement and its branch displacement as ?? (they move)."""
    out = ['%02X' % c for c in insn.raw]
    tgt = target_of(insn, imagebase)
    if '[rip' in insn.text and tgt is not None:
        for e in (0, 1, 2, 4):            # the disp32 ends the instruction or precedes a 1, 2 or 4 byte immediate
            k = insn.size - 4 - e
            if k > 0 and insn.rva + insn.size + struct.unpack('<i', insn.raw[k:k + 4])[0] == tgt:
                for i in range(k, k + 4):
                    out[i] = '??'
                break
    elif _REL.match(insn.text):
        n = 1 if insn.size == 2 else 4
        for i in range(insn.size - n, insn.size):
            out[i] = '??'
    return out


def find_all(code, pat, limit=2):
    """Offsets of a byte pattern (None: any byte) in code, at most `limit`: found by its longest concrete stretch."""
    best, i = (0, 0), 0
    while i < len(pat):
        if pat[i] is None:
            i += 1
            continue
        j = i
        while j < len(pat) and pat[j] is not None:
            j += 1
        if j - i > best[1] - best[0]:
            best = (i, j)
        i = j
    needle = bytes(pat[best[0]:best[1]])
    if not needle:
        return []
    hits, at = [], 0
    while len(hits) < limit:
        at = code.find(needle, at)
        if at < 0:
            break
        s = at - best[0]
        if s >= 0 and s + len(pat) <= len(code) and all(v is None or code[s + k] == v for k, v in enumerate(pat)):
            hits.append(s)
        at += 1
    return hits


def port_signature(pl, image_b, pattern, refs, pinned_at, most=32):
    """A start-up signature for the build: the instructions the pinned signature covers, placed by the alignment, as the
    build's bytes with displacements as ??; its rip references at the placed instructions. Returns (pattern text, [(name,
    instruction offset, length)], the build's match RVA) or raises ValueError with the reason."""
    a = pl.P.root(pinned_at)
    if a is None or a not in pl.f:
        raise ValueError('the function of %#x is not paired' % pinned_at)
    xa, xb, al, *_ = pl.function(a)
    idx = {x.rva: i for i, x in enumerate(xa)}
    if pinned_at not in idx:
        raise ValueError('%#x is not an instruction start' % pinned_at)
    i0 = idx[pinned_at]
    if i0 not in al:
        raise ValueError('the first instruction has no place')
    j0 = al[i0][0]
    want = {}
    for name, off, length in refs:
        i = idx.get(pinned_at + off)
        if i is None or i not in al or al[i][1] != 'shape':
            raise ValueError('reference %s has no placed instruction' % name)
        want[al[i][0]] = (name, length)
    toks, out_refs, j = [], [], j0
    while j < len(xb) and len(toks) + xb[j].size <= most:
        if j in want:
            out_refs.append((want[j][0], len(toks), xb[j].size))
        toks += wildcard(xb[j])
        j += 1
    if len(out_refs) != len(refs):
        raise ValueError('a reference falls past %d bytes' % most)
    text = pl.B.text_end
    code = image_b.raw(0x1000, text - 0x1000)
    pat = [None if t == '??' else int(t, 16) for t in toks]
    keep = max([off + ln for _, off, ln in out_refs] or [0])
    while len(pat) > keep and pat[-1] is None:        # a trailing wildcard proves nothing (a reference's own stays)
        pat.pop(); toks.pop()
    hits = find_all(code, pat)
    if hits != [xb[j0].rva - 0x1000]:
        raise ValueError('the build pattern occurs %d times' % len(hits))
    return ' '.join(toks), out_refs, xb[j0].rva


def load_map(path):
    m = json.load(open(path))
    f = {int(k, 16): int(v['build'], 16) for k, v in m['functions'].items()}
    d = {int(k, 16): int(v['build'], 16) for k, v in m['data'].items()}
    return m, f, d


def disjoint(runs):
    """Runs sorted by the pinned side, cut where they overlap there; on the build side a run that overlaps a longer one
    is dropped (another compile: the build side is not in the same order). Returns (runs, dropped)."""
    out = []
    for p, b, n in sorted(runs):
        if out and p < out[-1][0] + out[-1][2]:
            if out[-1][0] == p and out[-1][1] == b:
                out[-1][2] = max(out[-1][2], n)
                continue
            cut = out[-1][0] + out[-1][2] - p
            p, b, n = p + cut, b + cut, n - cut
            if n <= 0:
                continue
        out.append([p, b, n])
    order = sorted(range(len(out)), key=lambda i: (out[i][1], -out[i][2]))
    keep, end = set(), -1
    for i in order:
        if out[i][1] >= end:
            keep.add(i)
            end = out[i][1] + out[i][2]
    return [r for i, r in enumerate(out) if i in keep], len(out) - len(keep)


def first_bytes_win(runs, starts):
    """Instruction runs cut where they would put a paired function's first byte (build side, `starts` build -> pinned)
    at another pinned place: a prologue compiled otherwise aligns its later instructions there, and the function pair
    is the stronger evidence."""
    keys = sorted(starts)
    out = []
    for p, b, n in runs:
        i = bisect.bisect_left(keys, b)
        while n > 0 and i < len(keys) and keys[i] < b + n:
            k = keys[i]
            if starts[k] != p + (k - b):
                if k > b:
                    out.append([p, b, k - b])
                cut = k - b + 1
                p, b, n = p + cut, b + cut, n - cut
            i += 1
        if n > 0:
            out.append([p, b, n])
    return out


def header_runs(pl, f, d, literals, pins, ip, ib):
    """The runs of the build's map: every paired function's first byte; every instruction placed by its shape in each
    function the mod pins or names an address inside; every paired data item the mod names (as long as the shorter of
    its two extents to the next referenced item, at most 0x1000), every paired vtable (its common slots) and RTTI
    descriptor; the PE headers."""
    runs = [[0, 0, 0x1000]]
    focus, starts = set(), set()
    pinned_at = {p[2] for p in pins}
    for v in list(literals) + list(pinned_at):
        if v < pl.P.text_end:
            r = pl.P.root(v)
            if r is not None and r in f:
                starts.add(r)
                if r != v or v in pinned_at:
                    focus.add(r)
    inner = []
    for a in sorted(focus):
        inner += pl.runs(a)
        for _, k, t in pl.P.events.get(a, ()):     # what the mod's code decodes from these functions: their callees
            if k in ('c', 'f') and t in f:
                starts.add(t)
            elif k[0] in 'di' and t in d:
                runs.append([t, d[t], 1])           # a rip operand's target: a pin's moved displacement reaches it
    for a in starts:
        runs.append([a, f[a], 1])
    runs += first_bytes_win(inner, {f[a]: a for a in starts})
    keys = sorted(d)
    named = set()
    for v in literals:
        i = bisect.bisect_right(keys, v) - 1
        if v >= pl.P.text_end and i >= 0 and v - keys[i] < 0x1000:
            named.add(keys[i])                 # the item holding the literal (a global's field, a table's entry)
    for a, b in d.items():
        if a not in named:
            continue
        np_, nb_ = pl.P.next_data(a), pl.B.next_data(b)
        n = min((np_ or a + 8) - a, (nb_ or b + 8) - b, 0x1000)
        if a in pl.P.vtables:
            # a vtable as far as its slots agree through the map (a virtual the build added moves every later slot)
            sa, sb = ip.vtable(a, stop=np_), ib.vtable(b, stop=nb_)
            k = 0
            while k < min(len(sa), len(sb)) and f.get(sa[k]) == sb[k]:
                runs.append([sa[k], sb[k], 1])
                k += 1
            n = 8 * k or 8
        runs.append([a, b, max(1, n)])
    return runs, focus


HEADER = '''#pragma once
// GENERATED by tools/structmap.py: do not edit. The {title} executable as a map of the pinned Steam ds.exe's RVAs
// (image.h, docs/design/xbox.md): another compile, matched by structure. {count} runs; pinned build {pinned}.
// Its Sha256 is the SHA-256 of its code as loaded (mod/codehash.h): the executable is encrypted on disk.
#include "image.h"

namespace mod::image {{
constexpr const char* {ident}Sha256="{sha}";{package}
inline constexpr Run {ident}Runs[]={{
{rows}
}};
inline constexpr uint32_t {ident}ByBuild[]={{
{order}
}};
inline constexpr Map {ident}Map{{"{name}",{ident}Sha256,{ident}Runs,sizeof({ident}Runs)/sizeof({ident}Runs[0]),{ident}ByBuild}};
}}
'''


def write_header(path, name, runs, sha, pinned_sha, package=None, title=None):
    ident = name[0].upper() + name[1:]
    rows = ['    ' + ''.join('{%#x,%#x,%#x},' % tuple(r) for r in runs[i:i + 4]) for i in range(0, len(runs), 4)]
    order = sorted(range(len(runs)), key=lambda i: runs[i][1])
    orows = ['    ' + ','.join(str(x) for x in order[i:i + 24]) + ',' for i in range(0, len(order), 24)]
    pkg = '\nconstexpr const char* %sPackage="%s";' % (ident, package) if package else ''
    open(path, 'w').write(HEADER.format(title=title or name, count=len(runs), pinned=pinned_sha[:16], ident=ident, sha=sha,
                                        package=pkg, rows='\n'.join(rows), order='\n'.join(orows), name=name))


def seed_from_buildmap(pinned, pinned_db, build, build_db):
    """The byte-proven function pairs of buildmap.py (aligned and validated by references)."""
    import os
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import buildmap
    a = argparse.Namespace(verbose=False, pinned=pinned, build=build, pinned_db=pinned_db, build_db=build_db)
    b = buildmap.Builder(a)
    b.align()
    b.validate()
    return [(p, v[1]) for p, v in b.pairs.items()]


def hand_sites(path):
    """The hints file's single places read by hand ({"sites": [{pinned, build, size, why}]}): an instruction the aligner
    leaves out (its shape changed), or data no reference pairs. [(pinned, build, size, why)]."""
    if not path:
        return []
    return [(hx(s['pinned']), hx(s['build']), int(s.get('size', 1)), s['why']) for s in json.load(open(path)).get('sites', [])]


def with_hand_sites(runs, sites):
    """The runs with each hand site added, and the bytes of every other run that overlap one on either side cut out
    (the rest of that run kept): what was read by hand wins over the aligner."""
    out = []
    for p, b, n in runs:
        cut = []                                   # [lo, hi) offsets of this run another site claims
        for sp, sb, sn, _ in sites:
            for start, s0 in ((p, sp), (b, sb)):
                lo, hi = max(0, s0 - start), min(n, s0 + sn - start)
                if lo < hi:
                    cut.append((lo, hi))
        at = 0
        for lo, hi in sorted(cut) + [(n, n)]:
            if lo > at:
                out.append([p + at, b + at, lo - at])
            at = max(at, hi)
    return out + [[sp, sb, sn] for sp, sb, sn, _ in sites]


def entry_site(r, rva):
    """A pin on a function's first byte is where the header puts it (the function pair), even when the aligned rows
    place the first common instruction further in (the build inlined what the pinned function calls)."""
    if r.get('func') == rva and r.get('bfunc') is not None:
        r['site'] = r['bfunc']
    return r


def pin_row(pl, ib, runs, sites, conf, mine, fname, name, rva, want):
    """A pin's report row: where the aligner places it (site) and its verdict. The build's own bytes (mine, codepins.h
    Pin::builds) are judged where the header puts the pin (header), the place the mod reads; no bytes (mine == []):
    absent in this build by design."""
    r = pl.site(rva, len(want))
    r.update(file=fname, name=name, rva=rva, n=len(want), confidence=conf.get(r.get('func')))
    entry_site(r, rva)
    for sp, sb, sn, why in sites:
        if sp <= rva < sp + sn:
            r.update(site=sb + (rva - sp), hand=why)
            if r['verdict'] in ('unplaced', 'differs'):
                r['verdict'] = 'hand'
    starts = [x[0] for x in runs]
    i = bisect.bisect_right(starts, rva) - 1
    if i >= 0 and rva < runs[i][0] + runs[i][2]:
        r['header'] = runs[i][1] + rva - runs[i][0]
    if 'site' in r:
        got = ib.raw(r['site'], len(want)) or b''
        r['same_bytes'] = all(w < 0 or w == g for w, g in zip(want, got))
    if mine == []:
        r['verdict'] = 'absent'
    elif mine is not None and 'header' in r:
        got = ib.raw(r['header'], len(mine)) or b''
        r['own_bytes'] = len(got) == len(mine) and all(w < 0 or w == g for w, g in zip(mine, got))
        if r['own_bytes'] and r['verdict'] in ('partial', 'differs', 'hand', 'entry', 'regs', 'unplaced'):
            r['verdict'] = 'own'
    elif mine is not None:
        r['own_bytes'] = False
    return r


def port(a, say):
    """Place every code pin and address literal of mod/ through a match, write the build's map header and the report."""
    import os
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import buildmap
    m, f, d = load_map(a.map)
    P, B = Code(a.pinned_db), Code(a.build_db)
    ip, ib = Image(a.pinned), Image(a.build)
    pl = Placer(a.pinned, a.build, ip.imagebase, ib.imagebase, P, B, f, d)
    own = {}
    pins, literals, unresolved = buildmap.mod_sources(ip.sizeimage, own)
    sites = hand_sites(a.hints)
    conf = {int(k, 16): v['confidence'] for k, v in m['functions'].items()}
    runs, focus = header_runs(pl, f, d, literals, pins, ip, ib)
    runs = with_hand_sites(runs, sites)
    runs, dropped = disjoint(runs)
    say('%d runs (%d dropped on the build side), %d functions aligned by instruction' % (len(runs), dropped, len(focus)))
    rows = [pin_row(pl, ib, runs, sites, conf, own.get((fname, name, rva), {}).get(a.name), fname, name, rva, want)
            for fname, name, rva, want in pins]
    sigs = []
    if a.signatures:
        sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'mod'))
        import find_signatures as fs
        code = ip.raw(0x1000, P.text_end - 0x1000)
        for c in fs.CANDIDATES:
            pat = [None if t in ('?', '??') else int(t, 16) for t in c.pattern.split()]
            hits = find_all(code, pat)
            if len(hits) != 1:
                sigs.append(dict(name=c.name, error='pinned pattern occurs %d times' % len(hits)))
                continue
            at = hits[0] + 0x1000
            # the pinned bytes may be the build's too: once in its code, each reference reaching the mapped target
            bhits = find_all(ib.raw(0x1000, B.text_end - 0x1000), pat)
            if len(bhits) == 1:
                where = bhits[0] + 0x1000
                agree = {}
                for r in c.refs:
                    end_p, end_b = at + r.instruction + r.length, where + r.instruction + r.length
                    tp = end_p + struct.unpack('<i', ip.raw(end_p - 4, 4))[0]
                    tb = end_b + struct.unpack('<i', ib.raw(end_b - 4, 4))[0]
                    agree[r.name] = dict(pinned=tp, build=tb, mapped=d.get(tp) == tb)
                if all(v['mapped'] for v in agree.values()):
                    sigs.append(dict(name=c.name, pattern=c.pattern, refs=[(r.name, r.instruction, r.length) for r in c.refs],
                                     pinned=at, build=where, targets=agree, same=True))
                    continue
            try:
                text, refs, where = port_signature(pl, ib, c.pattern, [(r.name, r.instruction, r.length) for r in c.refs], at)
                xa, xb = pl.function(P.root(at))[:2]
                ba = {x.rva: x for x in xb}
                pa = {x.rva: x for x in xa}
                agree = {}
                for (nm, off, ln), r in zip(refs, c.refs):
                    tb = target_of(ba[where + off], ib.imagebase)
                    tp = target_of(pa[at + r.instruction], ip.imagebase)
                    agree[nm] = dict(pinned=tp, build=tb, mapped=d.get(tp) == tb)
                sigs.append(dict(name=c.name, pattern=text, refs=refs, pinned=at, build=where, targets=agree))
            except ValueError as e:
                sigs.append(dict(name=c.name, error=str(e), pinned=at))
    sha = buildmap.PE(a.build).code_sha256()
    if a.header:
        write_header(a.header, a.name, runs, sha, buildmap.PE(a.pinned).sha256, a.package, a.title)
    rep = dict(pins=rows, unresolved=unresolved, signatures=sigs, runs=len(runs), dropped=dropped, code_sha256=sha,
               literals={'%#x' % v: sorted(fs_) for v, fs_ in literals.items()})
    if a.report:
        json.dump(rep, open(a.report, 'w'), indent=0, default=str)
    v = collections.Counter(r['verdict'] for r in rows)
    print('pins: %d; %s; same bytes %d; unresolved RVA %d' % (len(rows), ', '.join('%s %d' % kv for kv in sorted(v.items())),
                                                               sum(1 for r in rows if r.get('same_bytes')), len(unresolved)))
    for sg in sigs:
        print('signature %s: %s' % (sg['name'], sg.get('error') or sg['pattern']))
    return rep


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    sub = ap.add_subparsers(dest='cmd', required=True)
    m = sub.add_parser('match')
    for side in ('pinned', 'build'):
        m.add_argument('--%s' % side, required=True)
        m.add_argument('--%s-db' % side, required=True)
        m.add_argument('--%s-rtti' % side)
    m.add_argument('--seed', action='store_true', help="start from buildmap.py's byte-proven pairs")
    m.add_argument('--similar-rounds', type=int, default=6, help='rounds of the similarity stage (0: none)')
    m.add_argument('--deep', action='store_true', help='then pair the functions mod/ pins or names by instructions too')
    m.add_argument('--resume', help='start from this match JSON (its pairs taken as they are)')
    m.add_argument('--hints', help="pairs read by hand (JSON {'pairs': [{pinned, build, why}]}), taken first")
    m.add_argument('--out', required=True)
    m.add_argument('-v', '--verbose', action='store_true')
    p = sub.add_parser('port', help='place the pins and literals of mod/ through a match; write the map header')
    for side in ('pinned', 'build'):
        p.add_argument('--%s' % side, required=True)
        p.add_argument('--%s-db' % side, required=True)
    p.add_argument('--map', required=True, help="the match's JSON")
    p.add_argument('--hints', help="the hand pairs' JSON: its 'sites' (single places read by hand) become runs")
    p.add_argument('--name', default='xbox')
    p.add_argument('--title')
    p.add_argument('--package')
    p.add_argument('--header')
    p.add_argument('--report')
    p.add_argument('--signatures', action='store_true', help='port the start-up signatures (mod/find_signatures.py)')
    p.add_argument('-v', '--verbose', action='store_true')
    a = ap.parse_args(argv)
    say = (lambda *x: print(*x, file=sys.stderr)) if a.verbose else (lambda *x: None)
    if a.cmd == 'port':
        port(a, say)
        return
    t = time.time()
    P, B = Code(a.pinned_db), Code(a.build_db)
    ip, ib = Image(a.pinned), Image(a.build)
    say('databases read in %.0fs' % (time.time() - t))
    mt = Matcher(P, B, ip, ib, say)
    if a.resume:
        r = json.load(open(a.resume))
        for k, v in r['functions'].items():
            x, y = int(k, 16), int(v['build'], 16)
            P.split_at(x); B.split_at(y)
            mt.pair(x, y, v['evidence'])
        for k, v in r['data'].items():
            mt.dpair(int(k, 16), int(v['build'], 16), v['evidence'])
        say('resumed %d functions, %d data' % (len(mt.f), len(mt.d)))
    if a.hints:
        for h in json.load(open(a.hints))['pairs']:
            x, y = hx(h['pinned']), hx(h['build'])
            P.split_at(x); B.split_at(y)
            if x in mt.f:
                mt.fb.pop(mt.f[x], None)
            if y in mt.fb:
                mt.f.pop(mt.fb[y], None)
            mt.pair(x, y, {'hand': h['why']})
        say('hand pairs: %d' % len(mt.f))
    if a.seed and not a.resume:
        s = seed_from_buildmap(a.pinned, a.pinned_db, a.build, a.build_db)
        mt.seed_pairs(s)
        say('seed: %d byte-proven pairs' % len(s))
    if a.pinned_rtti and a.build_rtti:
        (rp, ep), (rb, eb) = rtti(a.pinned_rtti), rtti(a.build_rtti)
        say('rtti votes: %d' % mt.rtti_anchors(rp, rb, ep, eb))
        say('export votes by name string: %d' % mt.export_anchors(ep))
    say('string votes: %d' % mt.string_anchors())
    say('import votes: %d' % mt.import_anchors())
    mt.run()
    for i in range(a.similar_rounds):
        t1 = time.time()
        took = mt.similar()
        say('similarity %d: +%d functions in %.0fs' % (i, took, time.time() - t1))
        if not took:
            break
        mt.run()
    if a.deep:
        import os
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        import buildmap
        pins, literals, _ = buildmap.mod_sources(ip.sizeimage)
        focus = {P.root(v) for v in [p[2] for p in pins] + list(literals) if v < P.text_end} - {None}
        pl = Placer(a.pinned, a.build, ip.imagebase, ib.imagebase, P, B, mt.f, mt.d)
        pl.ib = ib
        took = mt.same_bytes(focus, pl)
        say('same bytes elsewhere: +%d' % took)
        if took:
            mt.run()
        for i in range(3):
            t1 = time.time()
            pl.fb, pl.db = mt.fb, mt.db
            took = mt.deep(focus, pl)
            say('deep %d: +%d of %d functions the mod names in %.0fs' % (i, took, sum(1 for x in focus if x not in mt.f), time.time() - t1))
            if not took:
                break
            mt.run()
    out = mt.dump()
    out['stats'] = {'functions': len(mt.f), 'of_pinned': len(P.funcs) - len(P.parent), 'of_build': len(B.funcs) - len(B.parent),
                    'data': len(mt.d), 'conflicts': len(out['conflicts']),
                    'confidence': dict(collections.Counter(mt.confidence(x) for x in mt.f))}
    json.dump(out, open(a.out, 'w'), indent=0)
    print(json.dumps(out['stats']))


if __name__ == '__main__':
    main()
