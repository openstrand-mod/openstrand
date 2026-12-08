#!/usr/bin/env python3
"""Static dump of the Decima RTTI (reflection) type system in the pinned ds.exe. No game is started.

Usage: rtti_dump.py [--exe PATH] [--out PATH] [--quiet]
Writes rtti.json (every type: name, kind, size, alignment, descriptor RVA, bases, members, flattened members,
enum values, message handlers, script methods, constructor/destructor and vtable RVAs), the Type_Exported* functions
and a stats block.
Default output: <dsconfig state>/re/rtti.json ($DSKIT_RE_DIR overrides the folder). The dump is derived from the game
executable (default: $DS_EXE, else the s0 test copy's ds.exe): build it from your own copy; it is never shipped.
Then run codedb.py and names.py (the static code database and the RTTI names in it).

Layout (Death Stranding Director's Cut, build 13300582; read from the binary, offsets in hex):
  every descriptor  +0 u32 id (-1 until the engine registers it), +4 u8 kind
  kind 0 atom       +6 u16 size, +8 u8 align, +9 u8 simple, +10 name, +18 base atom, +20.. conversion functions
  kind 1 pointer    +8 item type, +10 pointer data (+0 name e.g. cptr/Ref/UUIDRef, +8 u32 size, +c u32 align)
  kind 2 container  +8 item type, +10 container data (+0 name e.g. Array, +8 u16 size, +a u8 align)
  kind 3/5 enum     +6 u8 size, +8 u16 value count, +a u8 align, +10 name, +18 values (0x28 each: +0 value,
                    +8 name, +10/+18/+20 aliases); kind 5 is the flags variant
  kind 4 compound   +6 u8 bases, +7 u8 members, +8 u8 script methods, +9 u8 message handlers,
                    +a u8 message order entries, +e u16 version (unverified meaning), +14 u32 size, +18 u16 align,
                    +1a u16 flags, +20 constructor(type, obj), +28 destructor(type, obj), +30 from-string,
                    +38 to-string, +40 name, +60 bases (0x10 each: type, u32 offset), +68 members (0x38 each:
                    +0 type or null for a category heading, +8 u16 offset, +a u16 flags, +10 name, +18 getter,
                    +20 setter, +28 min, +30 max), +70 script methods (0x20 each: +0 u8 return code, +8 name, +10 argument
                    signature, +18 function), +78 message handlers (0x10: message type, handler), +80 message order
                    (0x18: u8 before, +8 message type, +10 compound), +88 exported-symbols function; 0xc0 bytes
  vtables           slot 0 of an RTTIObject vtable is GetRTTI: `lea rax,[rip+descriptor]; ret`
  exports           script/graph exports are registered by code in each symbol group (the compound's +88 returns
                    the group type, e.g. SpawnpointSymbols): `lea rax,<function>` ... `lea r8,"Type_ExportedName"`;
                    the dump pairs every such name string with the closest preceding lea of a .text address
"""
# This folder holds re.py, which would shadow the standard library's `re` for any script run from here: drop the
# folder from the import path before importing anything (keep kit/re/ without an __init__.py for the same reason).
import os as _os
import sys as _sys
_HERE = _os.path.dirname(_os.path.abspath(__file__))
_sys.path[:] = [p for p in _sys.path if _os.path.abspath(p or _os.curdir) != _HERE]
import argparse
import hashlib
import json
import os
import re
import struct
import subprocess
import sys
import time
from pathlib import Path
_sys.path.insert(0, _os.path.abspath(_os.path.join(_HERE, '..', '..')))   # tools/dskit: dsconfig (this folder itself stays off sys.path)
import dsconfig

DEFAULT_EXE = os.environ.get('DS_EXE') or str(dsconfig.slot(0) / 'ds.exe')
KINDS = {0: 'atom', 1: 'pointer', 2: 'container', 3: 'enum', 4: 'compound', 5: 'enum_flags', 6: 'pod', 7: 'enum_bitset'}
NAME_OK = re.compile(rb'[\x20-\x7e]{1,300}\x00')


def default_out_dir():
    """<dsconfig state>/re, or $DSKIT_RE_DIR."""
    return Path(os.environ.get('DSKIT_RE_DIR') or Path(dsconfig.STATE) / 're')


class Image:
    """The PE file in memory, with RVA/file-offset helpers."""

    def __init__(self, path):
        self.path = str(path)
        self.d = Path(path).read_bytes()
        d = self.d
        pe = struct.unpack_from('<I', d, 0x3c)[0]
        ns = struct.unpack_from('<H', d, pe + 6)[0]
        so = struct.unpack_from('<H', d, pe + 20)[0]
        self.base = struct.unpack_from('<Q', d, pe + 24 + 24)[0]
        self.secs = []
        for i in range(ns):
            o = pe + 24 + so + 40 * i
            vs, va, rs, rp = struct.unpack_from('<IIII', d, o + 8)
            self.secs.append((va, vs, rs, rp, d[o:o + 8].rstrip(b'\0').decode()))
        self.sec = {s[4]: s for s in self.secs}
        self.size_of_image = max(va + vs for va, vs, rs, rp, n in self.secs)

    def off(self, rva):
        for va, vs, rs, rp, n in self.secs:
            if va <= rva < va + min(rs, max(vs, rs)):
                return rp + rva - va
        return None

    def where(self, rva):
        """Section name of an RVA, with '(bss)' when it lies beyond the raw data (filled at run time)."""
        for va, vs, rs, rp, n in self.secs:
            if va <= rva < va + max(vs, rs):
                return n + ('(bss)' if rva >= va + rs else '')
        return None

    def u8(self, rva):
        return self.d[self.off(rva)]

    def u16(self, rva):
        return struct.unpack_from('<H', self.d, self.off(rva))[0]

    def u32(self, rva):
        return struct.unpack_from('<I', self.d, self.off(rva))[0]

    def q(self, rva):
        return struct.unpack_from('<Q', self.d, self.off(rva))[0]

    def rva_of(self, va):
        """VA -> RVA when it is inside the image, else None."""
        if va and self.base <= va < self.base + self.size_of_image:
            return va - self.base
        return None

    def name(self, va, limit=300):
        """A printable NUL-terminated ASCII string at VA, else None."""
        r = self.rva_of(va)
        if r is None:
            return None
        o = self.off(r)
        if o is None:
            return None
        m = NAME_OK.match(self.d, o, o + limit + 1)
        return m.group()[:-1].decode('ascii') if m else None


def ptr_or_none(img, va):
    return img.rva_of(va) if va else None


def hexs(v):
    return None if v is None else '0x%x' % v


class Dumper:
    def __init__(self, img):
        self.img = img
        self.types = {}       # rva -> dict
        self.bad = set()
        self.unresolved = {}  # rva -> {'where':..., 'refs': n, 'example_from': name}

    # ---------- descriptor parsers ----------
    def parse(self, r):
        """Parse a descriptor at RVA r; returns dict or None (validated per kind)."""
        if r in self.types:
            return self.types[r]
        if r in self.bad:
            return None
        img = self.img
        o = img.off(r)
        if o is None or o + 0xc0 > len(img.d) or img.d[o:o + 4] != b'\xff\xff\xff\xff':
            self.bad.add(r)
            return None
        kind = img.d[o + 4]
        fn = {0: self._atom, 1: self._ref, 2: self._ref, 3: self._enum, 4: self._compound, 5: self._enum}.get(kind)
        t = None
        try:
            t = fn(r, kind) if fn else None
        except (struct.error, TypeError):
            t = None
        if t is None:
            self.bad.add(r)
            return None
        t['rva'] = r
        t['kind'] = KINDS[kind]
        self.types[r] = t
        return t

    def _atom(self, r, kind):
        img = self.img
        size, align, simple = img.u16(r + 6), img.u8(r + 8), img.u8(r + 9)
        name = img.name(img.q(r + 0x10))
        basev = img.q(r + 0x18)
        if not name or not (0 < size <= 0x1000) or align not in (0, 1, 2, 4, 8, 16, 32, 64) or simple > 1:
            return None
        if img.d[img.off(r) + 5] != 0:
            return None
        base = ptr_or_none(img, basev)
        if basev and base is None:
            return None
        return {'name': name, 'size': size, 'align': align, 'simple': bool(simple),
                '_base': base, 'from_string': self._code(r + 0x20), 'to_string': self._code(r + 0x28)}

    def _ref(self, r, kind):
        img = self.img
        if img.d[img.off(r) + 5:img.off(r) + 8] != b'\0\0\0':
            return None
        item = ptr_or_none(img, img.q(r + 8))
        data = ptr_or_none(img, img.q(r + 0x10))
        if item is None or data is None or img.off(data) is None:
            return None
        cname = img.name(img.q(data))
        if not cname:
            return None
        if kind == 1:
            size, align = img.u32(data + 8), img.u32(data + 0xc)
        else:
            size, align = img.u16(data + 8), img.u8(data + 0xa)
        if not (0 < size <= 0x10000) or align not in (1, 2, 4, 8, 16, 32, 64):
            return None
        return {'container': cname, 'size': size, 'align': align, '_item': item, 'data_rva': data}

    def _enum(self, r, kind):
        img = self.img
        o = img.off(r)
        size, count, align = img.u8(r + 6), img.u16(r + 8), img.u8(r + 0xa)
        name = img.name(img.q(r + 0x10))
        if not name or size not in (1, 2, 4, 8) or img.d[o + 5] != 0:
            return None
        vals = []
        if count:
            vr = ptr_or_none(img, img.q(r + 0x18))
            if vr is None or img.off(vr) is None:
                return None
            for i in range(count):
                e = vr + 0x28 * i
                raw = img.q(e)
                v = raw & ((1 << (8 * size)) - 1)
                if size < 8 and v >= 1 << (8 * size - 1) and raw >> (8 * size) in (0, (1 << (64 - 8 * size)) - 1):
                    v -= 1 << (8 * size)    # negative values (sign-extended or truncated)
                aliases = [a for a in (img.name(img.q(e + k)) for k in (0x10, 0x18, 0x20)) if a]
                vals.append({'value': v, 'name': img.name(img.q(e + 8)), 'aliases': aliases})
        return {'name': name, 'size': size, 'align': align, 'values': vals}

    def _code(self, rva):
        v = self.img.q(rva)
        r = self.img.rva_of(v)
        return r if r is not None and self.img.where(r) == '.text' else None

    def _compound(self, r, kind):
        img = self.img
        o = img.off(r)
        hd = img.d[o:o + 0x20]
        nb, nm, nf, nh, no = hd[6], hd[7], hd[8], hd[9], hd[10]
        name = img.name(img.q(r + 0x40))
        if not name or hd[5] != 0:
            return None
        size, align, flags = img.u32(r + 0x14), img.u16(r + 0x18), img.u16(r + 0x1a)
        if size > 0x1000000 or align > 0x1000:
            return None
        tabs = {}
        for key, n, at in (('b', nb, 0x60), ('m', nm, 0x68), ('f', nf, 0x70), ('h', nh, 0x78), ('o', no, 0x80)):
            p = ptr_or_none(img, img.q(r + at))
            if n and (p is None or img.off(p) is None):
                return None
            tabs[key] = p
        t = {'name': name, 'size': size, 'align': align, 'flags': flags, 'version': img.u16(r + 0xe),
             'unk_10': img.u32(r + 0x10),
             'ctor': self._code(r + 0x20), 'dtor': self._code(r + 0x28),
             'from_string': self._code(r + 0x30), 'to_string': self._code(r + 0x38),
             'exported_symbols': self._code(r + 0x88)}
        bases = []
        for i in range(nb):
            e = tabs['b'] + 0x10 * i
            bt = ptr_or_none(img, img.q(e))
            if bt is None:
                return None
            bases.append({'_type': bt, 'offset': img.u32(e + 8)})
        members = []
        category = None
        for i in range(nm):
            e = tabs['m'] + 0x38 * i
            tv = img.q(e)
            mname = img.name(img.q(e + 0x10))
            if not tv:
                category = mname
                members.append({'category': mname, 'heading': True})
                continue
            mt = ptr_or_none(img, tv)
            if mt is None:
                return None
            m = {'name': mname, '_type': mt, 'offset': img.u16(e + 8), 'flags': img.u16(e + 0xa),
                 'category': category}
            g, s = self._code(e + 0x18), self._code(e + 0x20)
            if g or s:
                m['getter'], m['setter'] = g, s
            mn, mx = img.name(img.q(e + 0x28)), img.name(img.q(e + 0x30))
            if mn is not None or mx is not None:
                m['min'], m['max'] = mn, mx
            members.append(m)
        funcs = []
        for i in range(nf):
            e = tabs['f'] + 0x20 * i
            rc = img.u8(e)
            funcs.append({'name': img.name(img.q(e + 8)), 'args': img.name(img.q(e + 0x10)),
                          'ret': chr(rc) if 32 < rc < 127 else rc, 'fn': self._code(e + 0x18)})
        handlers = []
        for i in range(nh):
            e = tabs['h'] + 0x10 * i
            handlers.append({'_type': ptr_or_none(img, img.q(e)), 'fn': self._code(e + 8)})
        order = []
        for i in range(no):
            e = tabs['o'] + 0x18 * i
            order.append({'before': bool(img.u8(e)), '_msg': ptr_or_none(img, img.q(e + 8)),
                          '_type': ptr_or_none(img, img.q(e + 0x10))})
        t.update(bases=bases, members=members, functions=funcs, handlers=handlers, order=order)
        return t

    # ---------- discovery ----------
    def scan(self):
        img = self.img
        n = 0
        for sname in ('.rdata', '.data'):
            va, vs, rs, rp, _ = img.sec[sname]
            for m in re.finditer(rb'\xff\xff\xff\xff[\x00-\x05]', img.d[rp:rp + rs]):
                if m.start() & 7:
                    continue
                n += 1
                self.parse(va + m.start())
        return n

    def follow(self):
        """Parse every descriptor referenced by a parsed one; record references that cannot be parsed statically."""
        refs = {}
        changed = True
        while changed:
            changed = False
            for r, t in list(self.types.items()):
                for tr in self._refs(t):
                    if tr is None or tr in self.types:
                        continue
                    if self.parse(tr) is not None:
                        changed = True
                    else:
                        refs.setdefault(tr, []).append(r)
        for tr, frm in refs.items():
            if tr in self.types:
                continue
            self.unresolved[tr] = {'where': self.img.where(tr), 'refs': len(frm),
                                   'example_from': self.types[frm[0]].get('name') or hexs(frm[0])}

    @staticmethod
    def _refs(t):
        if '_item' in t:
            yield t['_item']
        if t.get('_base') is not None and t['_base'] != t['rva']:
            yield t['_base']
        for b in t.get('bases', ()):
            yield b['_type']
        for m in t.get('members', ()):
            if '_type' in m:
                yield m['_type']
        for h in t.get('handlers', ()):
            yield h['_type']
        for e in t.get('order', ()):
            yield e['_msg']
            yield e['_type']

    # ---------- names ----------
    def tname(self, r, depth=0):
        if r is None:
            return None
        t = self.types.get(r)
        if t is None:
            u = self.unresolved.get(r)
            return '<runtime@0x%x>' % r if u and u['where'] and 'bss' in u['where'] else '<?@0x%x>' % r
        if 'name' in t and t['kind'] not in ('pointer', 'container'):
            return t['name']
        if 'name' in t:
            return t['name']
        if depth > 12:
            return '%s<...>' % t['container']
        t['name'] = '%s<%s>' % (t['container'], self.tname(t['_item'], depth + 1))
        return t['name']

    # ---------- vtables ----------
    def vtables(self):
        """GetRTTI functions (lea rax,[rip+desc]; ret, 16-aligned) and the .rdata vtables whose slot 0 is one,
        kept when code loads the vtable address (lea r64,[rip+vtable])."""
        img = self.img
        tva, tvs, trs, trp, _ = img.sec['.text']
        text = img.d[trp:trp + trs]
        getrtti = {}
        for m in re.finditer(rb'\x48\x8d\x05(....)\xc3', text, re.S):
            fr = tva + m.start()
            if fr & 15:
                continue
            target = fr + 7 + struct.unpack('<i', m.group(1))[0]
            if target in self.types and self.types[target]['kind'] == 'compound':
                getrtti[fr] = target
        for fr, target in getrtti.items():
            self.types[target].setdefault('get_rtti', []).append(fr)
        want = {img.base + fr: tr for fr, tr in getrtti.items()}
        rva_, rvs, rrs, rrp, _ = img.sec['.rdata']
        cands = {}
        for i, (v,) in enumerate(struct.iter_unpack('<Q', img.d[rrp:rrp + (rrs & ~7)])):
            if v in want:
                cands[rva_ + 8 * i] = want[v]
        loaded = set()
        for m in re.finditer(rb'[\x48\x4c]\x8d[\x05\x0d\x15\x1d\x25\x2d\x35\x3d](....)', text, re.S):
            target = tva + m.start() + 7 + struct.unpack('<i', m.group(1))[0]
            if target in cands:
                loaded.add(target)
        nv = 0
        for vt, tr in sorted(cands.items()):
            key = 'vtables' if vt in loaded else 'vtable_candidates'
            self.types[tr].setdefault(key, []).append(vt)
            nv += key == 'vtables'
        return len(getrtti), nv, len(cands) - nv

    def exports(self):
        """Names like Spawnpoint_ExportedSpawn / DSPlayerSystem_sExportedDoesHaveBaggage, each with the function the
        registering code loads just before the name (within 0x40 bytes)."""
        img = self.img
        rva_, rvs, rrs, rrp, _ = img.sec['.rdata']
        names = {}
        for m in re.finditer(rb'(?<=\0)([A-Za-z0-9]+_[A-Za-z0-9_]*Exported[A-Za-z0-9_]*)\0', img.d[rrp:rrp + rrs]):
            names[rva_ + m.start()] = m.group(1).decode()
        tva, tvs, trs, trp, _ = img.sec['.text']
        text = img.d[trp:trp + trs]
        last_fn = []   # (at, fn) of recent `lea rax,[rip+.text]`
        found, missing = {}, set(names.values())
        for m in re.finditer(rb'[\x48\x4c]\x8d[\x05\x0d\x15\x1d\x25\x2d\x35\x3d](....)', text, re.S):
            at = tva + m.start()
            target = at + 7 + struct.unpack('<i', m.group(1))[0]
            if m.group(0)[:3] == b'\x48\x8d\x05' and tva <= target < tva + tvs:
                last_fn = (at, target)
            elif target in names and last_fn and at - last_fn[0] <= 0x40:
                found.setdefault(names[target], set()).add(last_fn[1])
        out = []
        compounds = {t['name'] for t in self.types.values() if t['kind'] == 'compound'}
        for n in sorted(found):
            owner = re.split(r'_s?Exported', n)[0]
            owner_t = owner if owner in compounds else None
            for fn in sorted(found[n]):
                out.append({'name': n, 'fn': fn, 'owner': owner_t})
        missing -= set(found)
        return out, sorted(missing)

    def ctor_impl(self, fn):
        """Follow the RTTI constructor thunk (`test rdx,rdx; je; mov rcx,rdx; jmp X` or `mov rcx,rdx; jmp X`)."""
        if fn is None:
            return None
        img = self.img
        o = img.off(fn)
        b = img.d[o:o + 24]
        i = b.find(b'\x48\x8b\xca\xe9')
        if 0 <= i <= 8:
            return fn + i + 8 + struct.unpack_from('<i', b, i + 4)[0]
        return None

    # ---------- output ----------
    def size_of(self, r):
        t = self.types.get(r)
        return t.get('size') if t else None

    def flatten(self, r, memo, stack=()):
        if r in memo:
            return memo[r]
        t = self.types.get(r)
        if t is None or t['kind'] != 'compound' or r in stack:
            return []
        out = []
        for b in t['bases']:
            for row in self.flatten(b['_type'], memo, stack + (r,)):
                out.append([row[0] + b['offset']] + row[1:])
        for m in t['members']:
            if m.get('heading'):
                continue
            prop = 'getter' in m
            out.append([m['offset'], m['name'], self.tname(m['_type']), t['name'], m['flags']] + (['property'] if prop else []))
        memo[r] = out
        return out

    def export(self):
        memo = {}
        out = []
        for r in sorted(self.types):
            t = self.types[r]
            self.tname(r)
        for r in sorted(self.types):
            t = self.types[r]
            e = {'name': t['name'], 'kind': t['kind'], 'rva': hexs(r), 'size': t.get('size'), 'align': t.get('align')}
            k = t['kind']
            if k == 'atom':
                e.update(simple=t['simple'], base=self.tname(t['_base']) if t['_base'] not in (None, r) else None)
            elif k in ('pointer', 'container'):
                e.update(container=t['container'], item=self.tname(t['_item']), item_rva=hexs(t['_item']))
            elif k in ('enum', 'enum_flags'):
                e['values'] = t['values']
            elif k == 'compound':
                e.update(flags=t['flags'], version=t['version'], unk_10=t['unk_10'],
                         ctor=hexs(t['ctor']), ctor_impl=hexs(self.ctor_impl(t['ctor'])), dtor=hexs(t['dtor']),
                         dtor_impl=hexs(self.ctor_impl(t['dtor'])),
                         from_string=hexs(t['from_string']), to_string=hexs(t['to_string']),
                         exported_symbols=hexs(t['exported_symbols']),
                         get_rtti=[hexs(x) for x in t.get('get_rtti', [])],
                         vtables=[hexs(x) for x in t.get('vtables', [])],
                         vtable_candidates=[hexs(x) for x in t.get('vtable_candidates', [])],
                         bases=[{'type': self.tname(b['_type']), 'offset': b['offset']} for b in t['bases']],
                         members=[{'category': m['category'], 'heading': True} if m.get('heading') else
                                  {k2: (self.tname(v) if k2 == '_type' else hexs(v) if k2 in ('getter', 'setter') else v)
                                   for k2, v in m.items()} for m in t['members']],
                         functions=[dict(f, fn=hexs(f['fn'])) for f in t['functions']],
                         message_handlers=[{'message': self.tname(h['_type']), 'fn': hexs(h['fn'])} for h in t['handlers']],
                         message_order=[{'before': x['before'], 'message': self.tname(x['_msg']),
                                         'type': self.tname(x['_type'])} for x in t['order']],
                         flat=self.flatten(r, memo))
                for m in e['members']:
                    if '_type' in m:
                        m['type'] = m.pop('_type')
            out.append(e)
        return out


MOV_LOAD = re.compile(r'mov\s+(e?[a-z0-9]+),(?:Q|D)WORD PTR \[rip\+0x[0-9a-f]+\]\s+# 0x([0-9a-f]+)')
MOV_STORE = re.compile(r'mov\s+(Q|D)WORD PTR \[rip\+0x[0-9a-f]+\],(\w+)\s+# 0x([0-9a-f]+)')
XOR_ZERO = re.compile(r'xor\s+(e?[a-z0-9]+),\s*(e?[a-z0-9]+)$')


def _reg(x):
    return 'r' + x[1:] if len(x) == 3 and x[0] == 'e' else x


def emulate_init(lines, base, read_q):
    """Replay a straight-line static initializer given as objdump lines ("addr:<TAB>mov rax,QWORD PTR [rip+0x..] # 0x..")
    and return {address (RVA): (size, value)} of its stores. Understands `mov reg,[rip+X]` (read from the image through
    read_q), `xor reg,reg`, `mov [rip+X],reg` and `mov [rip+X],imm`; anything else is ignored (it is not a store to
    the image). Used for enums the game builds at start up (EPhysicsCollisionLayerGame)."""
    regs, out = {}, {}
    for ln in lines:
        parts = ln.split('\t', 1)
        if len(parts) < 2:
            continue
        t = parts[1].split(';')[0].strip()
        m = XOR_ZERO.match(t)
        if m and _reg(m.group(1)) == _reg(m.group(2)):
            regs[_reg(m.group(1))] = 0
            continue
        m = MOV_STORE.match(t)
        if m:
            src = m.group(2)
            v = int(src, 16) if src.startswith('0x') else regs.get(_reg(src))
            if v is not None:
                out[int(m.group(3), 16) - base] = (8 if m.group(1) == 'Q' else 4, v)
            continue
        m = MOV_LOAD.match(t)
        if m:
            regs[_reg(m.group(1))] = read_q(int(m.group(2), 16) - base)
    return out


def fix_runtime_enums(img, types, db_path, exe, objdump='x86_64-w64-mingw32-objdump'):
    """Enums whose value table is zero in the file are filled by a start-up initializer (their names are all None in
    the first parse). With the code database beside the dump (writes into the table, found through its `refs`) the
    initializer is replayed and the values and names are recovered. Marks every such enum `runtime_filled`, and
    `runtime_init` (the initializer RVA) when it was recovered. Returns (found, recovered)."""
    todo = [e for e in types if e['kind'] in ('enum', 'enum_flags') and e['values'] and all(v['name'] is None for v in e['values'])]
    for e in todo:
        e['runtime_filled'] = True
    if not todo or not db_path or not os.path.exists(db_path):
        return len(todo), 0
    import sqlite3
    db = sqlite3.connect('file:%s?mode=ro' % db_path, uri=True)
    done = 0
    for e in todo:
        r = int(e['rva'], 16)
        n, size = len(e['values']), e['size']
        vr = img.rva_of(img.q(r + 0x18))
        row = db.execute('SELECT from_func FROM refs WHERE w=1 AND target>=? AND target<? LIMIT 1', (vr, vr + 0x28 * n)).fetchone()
        if row is None:
            continue
        f = db.execute('SELECT start,end FROM functions WHERE start=?', (row[0],)).fetchone()
        if f is None:
            continue
        text = subprocess.run([objdump, '-d', '-M', 'intel', '--no-show-raw-insn', '--start-address=%#x' % (img.base + f[0]),
                               '--stop-address=%#x' % (img.base + f[1]), exe], capture_output=True, text=True).stdout.splitlines()
        stores = emulate_init(text, img.base, img.q)
        vals = []
        for i in range(n):
            ent = vr + 0x28 * i
            raw = stores.get(ent, (0, img.q(ent)))[1]
            v = raw & ((1 << (8 * size)) - 1)
            if size < 8 and v >= 1 << (8 * size - 1):
                v -= 1 << (8 * size)
            names = [(stores[ent + k][1] if ent + k in stores else img.q(ent + k)) for k in (8, 0x10, 0x18, 0x20)]
            nm = [img.name(x) for x in names]
            vals.append({'value': v, 'name': nm[0], 'aliases': [x for x in nm[1:] if x]})
        if any(v['name'] for v in vals):
            e['values'] = vals
            e['runtime_init'] = hexs(f[0])
            done += 1
    return len(todo), done


def run(exe, quiet=False, code_db=None):
    t0 = time.time()
    img = Image(exe)
    sha = hashlib.sha256(img.d).hexdigest()
    du = Dumper(img)
    cand = du.scan()
    t1 = time.time()
    du.follow()
    ngr, nvt, nvc = du.vtables()
    exports, exp_missing = du.exports()
    t2 = time.time()
    types = du.export()
    if code_db is None:
        code_db = default_out_dir() / 'code.sqlite'
    enums_runtime, enums_fixed = fix_runtime_enums(img, types, code_db, exe)
    by = {}
    for e in types:
        by[e['kind']] = by.get(e['kind'], 0) + 1
    comp = [e for e in types if e['kind'] == 'compound']
    unres_bss = sum(1 for u in du.unresolved.values() if u['where'] and 'bss' in u['where'])
    stats = {
        'types': len(types), 'by_kind': by,
        'members': sum(sum(1 for m in e['members'] if not m.get('heading')) for e in comp),
        'categories': sum(sum(1 for m in e['members'] if m.get('heading')) for e in comp),
        'flat_members': sum(len(e['flat']) for e in comp),
        'enums_filled_at_runtime': enums_runtime, 'enums_recovered_from_initializer': enums_fixed,
        'enum_values': sum(len(e['values']) for e in types if e['kind'] in ('enum', 'enum_flags')),
        'message_handlers': sum(len(e['message_handlers']) for e in comp),
        'script_methods': sum(len(e['functions']) for e in comp),
        'compounds_with_ctor': sum(1 for e in comp if e['ctor']),
        'get_rtti_functions': ngr, 'vtables': nvt, 'vtable_candidates_not_loaded_by_code': nvc,
        'compounds_with_vtable': sum(1 for e in comp if e['vtables']),
        'exports': len(exports), 'exports_with_owner_type': sum(1 for x in exports if x['owner']),
        'export_names_without_function': exp_missing,
        'header_candidates_scanned': cand,
        'unresolved_refs': len(du.unresolved), 'unresolved_refs_in_bss': unres_bss,
        'unresolved_sample': [{'rva': hexs(r), **u} for r, u in sorted(du.unresolved.items())[:40]],
        'duplicate_names': sum(1 for n, c in _count_names(types).items() if c > 1),
        'seconds_parse': round(t1 - t0, 2), 'seconds_total': round(time.time() - t0, 2),
    }
    if not quiet:
        print(json.dumps({k: v for k, v in stats.items() if k != 'unresolved_sample'}, indent=1), file=sys.stderr)
    return {'format': 'decima-rtti-1', 'binary': {'path': exe, 'sha256': sha, 'size': len(img.d),
                                                     'image_base': hexs(img.base)},
            'stats': stats, 'types': types,
            'exports': [dict(x, fn=hexs(x['fn'])) for x in exports]}


def _count_names(types):
    c = {}
    for e in types:
        c[e['name']] = c.get(e['name'], 0) + 1
    return c


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--exe', default=os.environ.get('DS_EXE', DEFAULT_EXE))
    ap.add_argument('--out', default=None)
    ap.add_argument('--quiet', action='store_true')
    a = ap.parse_args()
    out = Path(a.out) if a.out else default_out_dir() / 'rtti.json'
    res = run(a.exe, a.quiet)
    out.parent.mkdir(parents=True, exist_ok=True)
    tmp = out.with_suffix('.json.tmp')
    with open(tmp, 'w') as f:
        json.dump(res, f, separators=(',', ':'))
    os.replace(tmp, out)
    stale = out.with_name('rtti.idx.pickle')
    if stale.exists():
        stale.unlink()
    print('wrote %s (%d types, %.1f MB)' % (out, len(res['types']), out.stat().st_size / 1e6))


if __name__ == '__main__':
    main()
