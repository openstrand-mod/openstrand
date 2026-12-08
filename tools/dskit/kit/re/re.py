#!/usr/bin/env python3
"""Query the Decima RTTI dump of ds.exe (made by rtti_dump.py). Static, no game.

Usage:
  re.py type NAME [--decl]       full layout, flattened (bases included), offsets in hex; --decl keeps declaration order
  re.py field-at TYPE 0xOFF      which member covers that offset, recursing into embedded compounds
  re.py find SUBSTRING           type names and Type.member names containing it (case-insensitive)
  re.py enum NAME [VALUE]        enum values (or the name of one value)
  re.py derived NAME             every compound that has NAME as a (transitive) base, with the base's offset
  re.py desc RVA                 what an RVA is: descriptor, vtable (slot), GetRTTI, ctor/dtor, handler, getter, ...
                                 (with code.sqlite beside the dump: an address in a vtable RTTI does not know is "unknown vtable")
Options: --json (machine output for type/field-at/enum), --db PATH (default <dsconfig state>/re/rtti.json,
or $DSKIT_RE_DIR/rtti.json; made from your own copy of the game by rtti_dump.py, never shipped). The first run builds rtti.idx.pickle beside the dump; it is rebuilt when the dump changes.
"""
# This folder holds re.py, which would shadow the standard library's `re` for any script run from here: drop the
# folder from the import path before importing anything (keep kit/re/ without an __init__.py for the same reason).
import os as _os
import sys as _sys
_HERE = _os.path.dirname(_os.path.abspath(__file__))
_sys.path[:] = [p for p in _sys.path if _os.path.abspath(p or _os.curdir) != _HERE]
import json
import os
import pickle
import sys
from bisect import bisect_right
from pathlib import Path



def _load_dumper():
    import importlib.util
    spec = importlib.util.spec_from_file_location('rtti_dump', _os.path.join(_HERE, 'rtti_dump.py'))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


default_out_dir = _load_dumper().default_out_dir

IDX_VERSION = 3


class Atlas:
    def __init__(self, db=None):
        self.db = Path(db) if db else default_out_dir() / 'rtti.json'
        if not self.db.exists():
            raise SystemExit('no dump at %s: run rtti_dump.py first' % self.db)
        cache = self.db.with_name(self.db.stem + '.idx.pickle')
        st = self.db.stat()
        key = (IDX_VERSION, st.st_size, st.st_mtime_ns)
        if cache.exists():
            try:
                with open(cache, 'rb') as f:
                    obj = pickle.load(f)
                if obj['key'] == key:
                    self.__dict__.update(obj['data'])
                    return
            except Exception:
                pass
        self._build()
        try:
            tmp = cache.with_suffix('.tmp')
            with open(tmp, 'wb') as f:
                pickle.dump({'key': key, 'data': {k: v for k, v in self.__dict__.items() if k != 'db'}}, f,
                            protocol=pickle.HIGHEST_PROTOCOL)
            os.replace(tmp, cache)
        except OSError:
            pass

    def _build(self):
        with open(self.db) as f:
            j = json.load(f)
        self.binary = j['binary']
        self.stats = j['stats']
        self.types = {t['name']: t for t in j['types']}
        self.lower = {n.lower(): n for n in self.types}
        self.derived_map = {}
        for t in j['types']:
            for b in t.get('bases', ()):
                self.derived_map.setdefault(b['type'], []).append((t['name'], b['offset']))
        # reverse map of every RVA the dump knows
        rev = {}
        ranges = []   # (start, end, label) for descriptors and vtables

        def add(r, label):
            if r:
                rev.setdefault(int(r, 16), []).append(label)
        for t in j['types']:
            n = t['name']
            r = int(t['rva'], 16)
            ranges.append((r, r + (0xc0 if t['kind'] == 'compound' else 0x20 if t['kind'] in ('enum', 'enum_flags', 'atom')
                                   else 0x18), 'descriptor of %s (%s)' % (n, t['kind'])))
            if t['kind'] != 'compound':
                continue
            for k in ('ctor', 'ctor_impl', 'dtor', 'dtor_impl', 'from_string', 'to_string', 'exported_symbols'):
                add(t.get(k), '%s of %s' % (k, n))
            for g in t['get_rtti']:
                add(g, 'GetRTTI of %s' % n)
            for v in t['vtables'] + t['vtable_candidates']:
                ranges.append((int(v, 16), None, 'vtable of %s' % n))
            for h in t['message_handlers']:
                add(h['fn'], 'handler of %s for %s' % (n, h['message']))
            for fn in t['functions']:
                add(fn['fn'], 'script method %s.%s(%s)' % (n, fn['name'], fn['args'] or ''))
            for m in t['members']:
                if m.get('heading'):
                    continue
                add(m.get('getter'), 'getter of %s.%s' % (n, m['name']))
                add(m.get('setter'), 'setter of %s.%s' % (n, m['name']))
        self.exports = j.get('exports', [])
        self.exports_by_owner = {}
        for x in self.exports:
            add(x['fn'], 'exported %s' % x['name'])
            self.exports_by_owner.setdefault(x['owner'], []).append(x)
        ranges.sort()
        # a vtable runs to the next known range start (at most 0x1000 bytes)
        fixed = []
        for i, (s, e, lbl) in enumerate(ranges):
            if e is None:
                nxt = ranges[i + 1][0] if i + 1 < len(ranges) else s + 0x1000
                e = min(nxt, s + 0x1000)
            fixed.append((s, e, lbl))
        self.rev = rev
        self.ranges = fixed
        self.range_starts = [s for s, e, lbl in fixed]

    # ---------- helpers ----------
    def get(self, name):
        t = self.types.get(name) or self.types.get(self.lower.get(name.lower(), ''))
        if t is None:
            near = [n for n in self.types if name.lower() in n.lower()][:15]
            raise SystemExit('no type %r%s' % (name, ('; similar: ' + ', '.join(near)) if near else ''))
        return t

    def size(self, tname):
        t = self.types.get(tname)
        return t.get('size') if t else None

    def flat(self, t, decl=False):
        rows = [dict(offset=r[0], name=r[1], type=r[2], owner=r[3], flags=r[4], property=len(r) > 5)
                for r in t.get('flat', [])]
        if not decl:
            rows.sort(key=lambda r: (r['property'], r['offset']))
        return rows

    def chain(self, t):
        out = []
        while t and t.get('bases'):
            b = t['bases'][0]
            out.append('%s%s' % (b['type'], '' if not b['offset'] else '@+0x%x' % b['offset']))
            t = self.types.get(b['type'])
        return out

    def thunk_note(self, rva_s):
        """'  [thunk: jmp -> 2352730]' when the function at rva_s is an E9 / FF 25 jump thunk (code database names added when
        it sits beside the dump), else ''. Reads the exe (DS_EXE, else the path the dump was made from)."""
        if not rva_s:
            return ''
        if not hasattr(self, '_thunk'):
            self._thunk = (None, None)
            try:
                import importlib.util
                spec = importlib.util.spec_from_file_location('redb_thunk', _os.path.join(_HERE, 'thunk.py'))
                m = importlib.util.module_from_spec(spec)
                spec.loader.exec_module(m)
                self._thunk = (m, m.open_exe(os.environ.get('DS_EXE') or (self.binary or {}).get('path')))
            except Exception:
                pass
        m, exe = self._thunk
        if exe is None:
            return ''
        hops = m.chain(exe, int(rva_s, 16))
        if not hops:
            return ''
        return '  [thunk: %s]' % '; then '.join(
            ('jmp -> %x' % t if slot is None else 'jmp [%x] -> %x' % (slot, t)) if t is not None
            else 'jmp [%x] (not an image address)' % slot for a, t, k, slot in hops)

    # ---------- commands ----------
    def cmd_type(self, name, decl=False, as_json=False):
        t = self.get(name)
        if as_json:
            out = dict(t)
            if t['kind'] == 'compound':
                out['flat'] = self.flat(t, decl)
            return print(json.dumps(out, indent=1))
        k = t['kind']
        print('%s  %s  size 0x%x align %s  descriptor %s' % (t['name'], k, t['size'] or 0, t['align'], t['rva']))
        if k in ('pointer', 'container'):
            print('  %s of %s (item descriptor %s)' % (t['container'], t['item'], t['item_rva']))
            return
        if k in ('enum', 'enum_flags'):
            return self.cmd_enum(name)
        if k == 'atom':
            print('  base %s, simple %s' % (t.get('base'), t.get('simple')))
            return
        if t['bases']:
            print('  bases: ' + ', '.join('%s @+0x%x' % (b['type'], b['offset']) for b in t['bases']))
            print('  chain: ' + ' : '.join([t['name']] + self.chain(t)))
        info = [('ctor', t['ctor']), ('ctor_impl', t['ctor_impl']), ('dtor', t['dtor']),
                ('vtable', ', '.join(t['vtables']) or None), ('vtable?', ', '.join(t['vtable_candidates']) or None),
                ('GetRTTI', ', '.join(t['get_rtti']) or None), ('exported_symbols', t['exported_symbols']),
                ('flags', '0x%x' % t['flags']), ('version', t['version'])]
        print('  ' + '  '.join('%s %s' % (a, b) for a, b in info if b not in (None, '')))
        for key in ('ctor', 'ctor_impl', 'dtor', 'dtor_impl'):
            if self.thunk_note(t[key]):
                print('  %s %s%s' % (key, t[key], self.thunk_note(t[key])))
        rows = self.flat(t, decl)
        w = max([len(r['name'] or '') for r in rows] + [4])
        for r in rows:
            sz = self.size(r['type'])
            end = '' if sz is None or r['property'] else '..0x%x' % (r['offset'] + sz)
            print('  +0x%-5x%-9s %-*s %-40s %s%s%s' % (
                r['offset'], end, w, r['name'], r['type'],
                '' if r['owner'] == t['name'] else '(' + r['owner'] + ')',
                ' flags 0x%x' % r['flags'] if r['flags'] else '', ' [property: getter/setter]' if r['property'] else ''))
        for h in t['message_handlers']:
            print('  handler %-40s %s%s' % (h['message'], h['fn'], self.thunk_note(h['fn'])))
        for f in t['functions']:
            print('  method %s(%s) -> %s  %s%s' % (f['name'], f['args'] or '', f['ret'], f['fn'], self.thunk_note(f['fn'])))
        for x in self.exports_by_owner.get(t['name'], ()):
            print('  export %-50s %s%s' % (x['name'], x['fn'], self.thunk_note(x['fn'])))

    def covering(self, t, off):
        """Members of compound t whose [offset, offset+size) covers off (stored members first)."""
        hits = []
        for r in self.flat(t):
            if r['property']:
                continue
            sz = self.size(r['type']) or 1
            if r['offset'] <= off < r['offset'] + sz:
                hits.append((r, sz))
        return hits

    def cmd_field_at(self, name, off, as_json=False):
        t = self.get(name)
        path = []
        cur, rem = t, off
        while cur and cur['kind'] == 'compound':
            hits = self.covering(cur, rem)
            if not hits:
                break
            r, sz = min(hits, key=lambda h: h[1])
            path.append(dict(type=cur['name'], member=r['name'], member_type=r['type'], offset=r['offset'], size=sz,
                             owner=r['owner'], inside=rem - r['offset'],
                             also=[h[0]['name'] for h in hits if h[0] is not r]))
            nxt = self.types.get(r['type'])
            if not nxt or nxt['kind'] != 'compound':
                break
            cur, rem = nxt, rem - r['offset']
        if as_json:
            return print(json.dumps(dict(type=t['name'], offset=off, path=path), indent=1))
        if not path:
            rows = [r for r in self.flat(t) if not r['property']]
            before = [r for r in rows if r['offset'] <= off]
            after = [r for r in rows if r['offset'] > off]
            print('%s+0x%x: no member covers it (size 0x%x)' % (t['name'], off, t['size']))
            if before:
                b = before[-1]
                print('  previous: +0x%x %s %s (size %s)' % (b['offset'], b['name'], b['type'],
                                                           hex(self.size(b['type'])) if self.size(b['type']) else '?'))
            if after:
                print('  next:     +0x%x %s %s' % (after[0]['offset'], after[0]['name'], after[0]['type']))
            return
        base = 0
        for p in path:
            print('%s+0x%x: %s (%s) at +0x%x size 0x%x%s, +0x%x inside%s' % (
                p['type'], off - base, p['member'], p['member_type'], p['offset'], p['size'],
                '' if p['owner'] == p['type'] else ' from ' + p['owner'], p['inside'],
                ('; same offset: ' + ', '.join(p['also'])) if p['also'] else ''))
            base += p['offset']
        print('path: %s+0x%x = %s' % (t['name'], off, '.'.join([t['name']] + [p['member'] for p in path])
                                     + ('+0x%x' % path[-1]['inside'] if path[-1]['inside'] else '')))

    def cmd_find(self, sub):
        s = sub.lower()
        tn = sorted(n for n in self.types if s in n.lower() and self.types[n]['kind'] not in ('pointer', 'container'))
        refs = sorted(n for n in self.types if s in n.lower() and self.types[n]['kind'] in ('pointer', 'container'))
        for n in tn:
            t = self.types[n]
            print('type   %-60s %-10s size 0x%x  %s' % (n, t['kind'], t['size'] or 0, t['rva']))
        if refs:
            print('refs   %d pointer/container types (%s%s)' % (len(refs), ', '.join(refs[:6]), ', ...' if len(refs) > 6 else ''))
        for x in self.exports:
            if s in x['name'].lower():
                print('export %-60s %s' % (x['name'], x['fn']))
        for n, t in sorted(self.types.items()):
            if t['kind'] == 'compound':
                for m in t['members']:
                    if not m.get('heading') and m['name'] and s in m['name'].lower():
                        print('member %s.%s  +0x%x  %s' % (n, m['name'], m['offset'], m['type']))
            elif t['kind'] in ('enum', 'enum_flags'):
                for v in t['values']:
                    if v['name'] and s in v['name'].lower():
                        print('value  %s.%s = %d' % (n, v['name'], v['value']))

    def cmd_enum(self, name, value=None, as_json=False):
        t = self.get(name)
        if t['kind'] not in ('enum', 'enum_flags'):
            raise SystemExit('%s is a %s, not an enum' % (t['name'], t['kind']))
        if as_json:
            return print(json.dumps(t, indent=1))
        vals = t['values']
        if t.get('runtime_filled') and not t.get('runtime_init'):
            print('%s: the %d value names are not in the executable file: the game fills the table at start up (a static '
                  'initializer). This dump does not have them; regenerate it with code.sqlite beside it (the initializer is replayed from the code db): python3 kit/re/rtti_dump.py'
                  % (t['name'], len(vals)))
            return
        if value is not None:
            v = int(value, 0)
            if t['kind'] == 'enum_flags':
                print(' | '.join(x['name'] for x in vals if x['value'] and v & x['value'] == x['value']) or '0')
            else:
                print(', '.join(x['name'] for x in vals if x['value'] == v) or 'no value %d' % v)
            return
        print('%s  %s  size %d  %d values  descriptor %s' % (t['name'], t['kind'], t['size'], len(vals), t['rva']))
        for x in vals:
            print('  %6d  0x%-6x %s%s' % (x['value'], x['value'] & 0xffffffffffffffff, x['name'],
                                         ('  (alias ' + ', '.join(x['aliases']) + ')') if x['aliases'] else ''))

    def cmd_derived(self, name):
        t = self.get(name)
        out = []

        def walk(n, off, depth):
            for c, o in sorted(self.derived_map.get(n, ())):
                out.append((depth, c, off + o))
                walk(c, off + o, depth + 1)
        walk(t['name'], 0, 0)
        for depth, c, o in out:
            ct = self.types[c]
            print('%s%s%s  size 0x%x%s' % ('  ' * depth, c, '' if not o else ' (base at +0x%x)' % o, ct['size'],
                                           '  vtable ' + ct['vtables'][0] if ct['vtables'] else ''))
        print('%d derived' % len(out))

    def _code_runs(self):
        """The code database's vtable runs (optional: code.sqlite beside the dump), or None."""
        if not hasattr(self, '_cdb'):
            self._cdb = None
            p = self.db.with_name('code.sqlite')
            if p.exists():
                try:
                    import sqlite3
                    c = sqlite3.connect('file:%s?mode=ro' % p, uri=True)
                    c.execute('SELECT rva FROM vtables LIMIT 1')
                    self._cdb = c
                except Exception:
                    self._cdb = None
        return self._cdb

    def vtable_label(self, r, s, lbl):
        """Label for address r inside the range [s, e) that starts at the vtable of an RTTI type (lbl = 'vtable of T').
        With the code database the vtable is bounded by its recorded slots, and an address that belongs to a vtable
        RTTI does not know (or lies past the slots) is not called a late slot of this type."""
        plain = lbl + ('' if r == s else ' +0x%x (slot %d)' % (r - s, (r - s) // 8))
        c = self._code_runs()
        if c is None or r == s:
            return plain
        row = c.execute('SELECT rva, nslots FROM vtables WHERE rva<=? ORDER BY rva DESC LIMIT 1', (r,)).fetchone()
        if row is None or r >= row[0] + 8 * row[1]:
            return '%s ends before 0x%x (not a slot of it: past the recorded slots)' % (lbl, r)
        if row[0] > s:
            known = row[0] in {x for x, _, l in self.ranges if l.startswith('vtable')}
            slot = '+0x%x (slot %d)' % (r - row[0], (r - row[0]) // 8)
            sec = None
            try:
                sec = c.execute('SELECT name FROM names WHERE rva=? AND isdata=1', (row[0],)).fetchone()
            except Exception:
                pass
            if sec and not known:
                return 'secondary vtable 0x%x %s: %s (written by a constructor)' % (row[0], slot, sec[0])
            return 'unknown vtable 0x%x %s%s (nearest RTTI vtable: %s at -0x%x)' % (
                row[0], slot, ', an RTTI vtable of another type' if known else ', not in RTTI', lbl[len('vtable of '):], row[0] - s)
        return plain

    def cmd_desc(self, rva_s):
        r = int(rva_s, 16)
        base = int(self.binary['image_base'], 16)
        if r >= base:
            r -= base
        found = list(self.rev.get(r, []))
        i = bisect_right(self.range_starts, r) - 1
        while i >= 0 and i >= bisect_right(self.range_starts, r) - 4:
            s, e, lbl = self.ranges[i]
            if s <= r < e:
                found.append(self.vtable_label(r, s, lbl) if lbl.startswith('vtable') else lbl + ('' if r == s else ' +0x%x' % (r - s)))
            i -= 1
        print('0x%x: %s' % (r, '; '.join(found) if found else 'nothing known at this RVA'))


def main(argv):
    as_json = '--json' in argv
    decl = '--decl' in argv
    db = None
    if '--db' in argv:
        i = argv.index('--db')
        db = argv[i + 1]
        del argv[i:i + 2]
    args = [a for a in argv if a not in ('--json', '--decl')]
    if not args or args[0] in ('-h', '--help', 'help'):
        print(__doc__)
        return
    a = Atlas(db)
    cmd, rest = args[0], args[1:]
    if cmd == 'type' and len(rest) == 1:
        a.cmd_type(rest[0], decl, as_json)
    elif cmd == 'field-at' and len(rest) == 2:
        a.cmd_field_at(rest[0], int(rest[1], 16), as_json)
    elif cmd == 'find' and len(rest) == 1:
        a.cmd_find(rest[0])
    elif cmd == 'enum' and len(rest) in (1, 2):
        a.cmd_enum(rest[0], rest[1] if len(rest) > 1 else None, as_json)
    elif cmd == 'derived' and len(rest) == 1:
        a.cmd_derived(rest[0])
    elif cmd == 'desc' and len(rest) == 1:
        a.cmd_desc(rest[0])
    elif cmd == 'stats':
        print(json.dumps(a.stats, indent=1))
    else:
        print(__doc__)
        raise SystemExit(2)


if __name__ == '__main__':
    try:
        main(sys.argv[1:])
        sys.stdout.flush()
    except BrokenPipeError:
        os.dup2(os.open(os.devnull, os.O_WRONLY), sys.stdout.fileno())   # `| head`: leave quietly, no traceback at exit
