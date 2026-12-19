#!/usr/bin/env python3
"""Game-free tests of tools/structmap.py: two small fake compiles of one program (code databases in the RE kit's
schema, no executable), in which the build has other function addresses, another order and other code, and the
matcher must pair functions only from structure: RTTI names, unique strings, calls outward from a pair, callers
inward; refuse a pair two candidates claim; and place an instruction whose registers changed but not one whose
displacement changed."""
import os
import sqlite3
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import structmap as S  # noqa: E402

SCHEMA = '''
CREATE TABLE meta(key TEXT PRIMARY KEY, val TEXT);
CREATE TABLE functions(start INTEGER PRIMARY KEY, end INTEGER, unwind INTEGER, flags INTEGER, prolog INTEGER, frame INTEGER,
  handler INTEGER, parent INTEGER, kind INTEGER, ninsn INTEGER, stub INTEGER);
CREATE TABLE calls(from_insn INTEGER, from_func INTEGER, "to" INTEGER, to_func INTEGER, kind INTEGER);
CREATE TABLE refs(from_insn INTEGER, from_func INTEGER, target INTEGER, kind INTEGER, size INTEGER, w INTEGER);
CREATE TABLE strings(rva INTEGER PRIMARY KEY, enc INTEGER, nbytes INTEGER, text TEXT);
CREATE TABLE strrefs(string_rva INTEGER, from_insn INTEGER, from_func INTEGER);
CREATE TABLE vtables(rva INTEGER PRIMARY KEY, nslots INTEGER);
'''


def db(path, funcs, calls=(), refs=(), strings=(), strrefs=()):
    """funcs {start: ninsn} (each 0x100 long); calls [(from, to)] in call order; refs [(from, target, size)];
    strings {rva: text}; strrefs [(string, from)]. Text ends at 0x100000."""
    c = sqlite3.connect(path)
    c.executescript(SCHEMA)
    c.execute("insert into meta values('text_end','100000')")
    for s, n in funcs.items():
        c.execute('insert into functions values(?,?,0,0,0,0,0,?,0,?,0)', (s, s + 0x100, s, n))
    for k, (f, t) in enumerate(calls):
        c.execute('insert into calls values(?,?,?,?,0)', (f + 0x10 + k, f, t, t))
    for k, (f, t, sz) in enumerate(refs):
        c.execute('insert into refs values(?,?,?,1,?,0)', (f + 0x80 + k, f, t, sz))
    for r, t in strings.items():
        c.execute('insert into strings values(?,0,?,?)', (r, len(t), t))
    for k, (s, f) in enumerate(strrefs):
        c.execute('insert into strrefs values(?,?,?)', (s, f + 0xc0 + k, f))
    c.commit()
    c.close()


class Match(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        d = self.tmp.name
        # pinned: root R calls A, B, C in that order; A calls D; B references data X; E is a lone function referencing a
        # unique string; F and G are two callers of E... (F is unique: it calls E then D).
        P = dict(R=0x1000, A=0x2000, B=0x3000, C=0x4000, D=0x5000, E=0x6000, F=0x7000, Q=0x8000)
        # the build: other places, another order (C before A), same structure; Q has no counterpart
        B = dict(R=0x11000, A=0x15000, B=0x13000, C=0x12000, D=0x14000, E=0x16000, F=0x17000)
        self.Pn, self.Bn = P, B
        db(d + '/p.sqlite', {v: 20 for v in P.values()},
           calls=[(P['R'], P['A']), (P['R'], P['B']), (P['R'], P['C']), (P['A'], P['D']), (P['F'], P['E']), (P['F'], P['D'])],
           refs=[(P['B'], 0x200000, 8)], strings={0x300000: 'only here once'}, strrefs=[(0x300000, P['E'])])
        db(d + '/b.sqlite', {v: 24 for v in B.values()},
           calls=[(B['R'], B['A']), (B['R'], B['B']), (B['R'], B['C']), (B['A'], B['D']), (B['F'], B['E']), (B['F'], B['D'])],
           refs=[(B['B'], 0x280000, 8)], strings={0x380000: 'only here once'}, strrefs=[(0x380000, B['E'])])
        self.P, self.B = S.Code(d + '/p.sqlite'), S.Code(d + '/b.sqlite')

    def tearDown(self):
        self.tmp.cleanup()

    def rtti(self, ctor_p, ctor_b):
        return ({'Thing': {'name': 'Thing', 'kind': 'compound', 'ctor': hex(ctor_p)}},
                {'Thing': {'name': 'Thing', 'kind': 'compound', 'ctor': hex(ctor_b)}})

    def test_outward_from_rtti_and_strings(self):
        m = S.Matcher(self.P, self.B)
        rp, rb = self.rtti(self.Pn['R'], self.Bn['R'])
        m.rtti_anchors(rp, rb)
        m.string_anchors()
        m.run()
        for k in ('R', 'A', 'B', 'C', 'D', 'E', 'F'):
            self.assertEqual(m.f.get(self.Pn[k]), self.Bn[k], k)
        self.assertNotIn(self.Pn['Q'], m.f)
        self.assertEqual(m.d.get(0x200000), 0x280000)          # data through B's aligned reference
        self.assertEqual(m.confidence(self.Pn['R']), 'high')
        self.assertIn('rtti', m.why[self.Pn['R']])
        self.assertIn('string', m.why[self.Pn['E']])

    def test_nothing_without_anchors(self):
        m = S.Matcher(self.P, self.B)
        m.run()
        self.assertEqual(m.f, {})

    def test_conflict_is_left_out(self):
        m = S.Matcher(self.P, self.B)
        m.vote(self.Pn['A'], self.Bn['A'], 'calls')
        m.vote(self.Pn['A'], self.Bn['C'], 'calls')
        m.accept()
        self.assertNotIn(self.Pn['A'], m.f)
        self.assertIn(self.Pn['A'], m.conflicts)

    def test_two_strong_claims_conflict(self):
        m = S.Matcher(self.P, self.B)
        m.vote(self.Pn['A'], self.Bn['A'], 'rtti')
        m.vote(self.Pn['A'], self.Bn['C'], 'rtti')
        m.accept(strong_only=True)
        self.assertNotIn(self.Pn['A'], m.f)

    def test_shape_refuses_a_positional_pair(self):
        m = S.Matcher(self.P, self.B)
        self.P.total[self.Pn['A']] = 400
        m.vote(self.Pn['A'], self.Bn['A'], 'calls')
        m.accept()
        self.assertNotIn(self.Pn['A'], m.f)                    # 400 instructions against 24: not one function

    def test_many_neighbours_outvote_the_shape(self):
        m = S.Matcher(self.P, self.B)
        self.P.total[self.Pn['A']] = 400
        m.vote(self.Pn['A'], self.Bn['A'], 'calls', 9)         # nine paired callers call it from the same place
        m.accept()
        self.assertEqual(m.f.get(self.Pn['A']), self.Bn['A'])
        self.assertEqual(m.confidence(self.Pn['A']), 'medium')
        self.assertIn('shape differs', m.why[self.Pn['A']])

    def test_inlined_neighbour_leaves_one_unpaired_call(self):
        # The build inlined one of two calls in a stretch: two calls against one, and only one of each unpaired.
        m = S.Matcher(self.P, self.B)
        m.pair(self.Pn['D'], self.Bn['D'], {'hand': 1})
        before = m._gap([(1, 'c', self.Pn['D']), (2, 'c', self.Pn['A'])], [(1, 'c', self.Bn['A'])], 'calls', 1)
        self.assertEqual(before, 1)
        self.assertEqual(m.votes[self.Pn['A']].most_common(1)[0][0], self.Bn['A'])
        # two unpaired on one side: which one the build kept is not known, so no vote
        m2 = S.Matcher(self.P, self.B)
        self.assertEqual(m2._gap([(1, 'c', self.Pn['C']), (2, 'c', self.Pn['A'])], [(1, 'c', self.Bn['A'])], 'calls', 1), 0)

    def test_inlined_callee_explains_the_size(self):
        # pinned A (20 insns) calls D (20); the build's A is 50 instructions and calls nothing: D inlined
        self.P.total[self.Pn['A']] = 4
        self.B.total[self.Bn['A']] = 40
        self.B.events[self.Bn['A']] = []
        m = S.Matcher(self.P, self.B)
        m.pair(self.Pn['D'], self.Bn['D'], {'hand': 1})
        self.assertFalse(m.shape_ok(self.Pn['A'], self.Bn['A']))
        self.assertTrue(m.inlined_ok(self.Pn['A'], self.Bn['A']))
        # still calling D: not inlined
        self.B.events[self.Bn['A']] = [(1, 'c', self.Bn['D'])]
        self.assertFalse(m.inlined_ok(self.Pn['A'], self.Bn['A']))

    def test_chunks_count_with_their_root(self):
        self.P.parent[0x9000] = self.Pn['A']
        self.P.funcs[0x9000] = (0x9100, 30)
        self.P.starts = sorted(self.P.funcs)
        self.P.chunks[self.Pn['A']].append((0x9000, 0x9100))
        self.P.total[self.Pn['A']] += 30
        self.assertEqual(self.P.ninsn(self.Pn['A']), 50)
        self.assertEqual(self.P.root(0x9010), self.Pn['A'])


class Header(unittest.TestCase):
    def test_first_bytes_win(self):
        # an instruction run puts the build function's first byte (paired with pinned 0x100) at pinned 0x10a: cut there
        self.assertEqual(S.first_bytes_win([[0x105, 0x1fb, 0x10]], {0x200: 0x100}), [[0x105, 0x1fb, 5], [0x10b, 0x201, 0xa]])
        # the same place: kept whole
        self.assertEqual(S.first_bytes_win([[0x100, 0x200, 0x10]], {0x200: 0x100}), [[0x100, 0x200, 0x10]])
        self.assertEqual(S.first_bytes_win([[0x10a, 0x200, 5]], {0x200: 0x100}), [[0x10b, 0x201, 4]])

    def test_entry_pins_sit_at_the_function_pair(self):
        self.assertEqual(S.entry_site({'func': 0x100, 'bfunc': 0x200, 'site': 0x208}, 0x100)['site'], 0x200)
        self.assertEqual(S.entry_site({'func': 0x100, 'bfunc': 0x200, 'site': 0x208}, 0x104)['site'], 0x208)
        self.assertEqual(S.entry_site({'func': 0x100, 'site': 0x208}, 0x100)['site'], 0x208)

    def test_hand_sites_win(self):
        sites = [(0x105, 0x305, 2, 'read by hand')]
        # a run over the site's pinned bytes keeps its other bytes; one over its build bytes too; the site is added
        self.assertEqual(S.with_hand_sites([[0x100, 0x200, 0x10]], sites), [[0x100, 0x200, 5], [0x107, 0x207, 9], [0x105, 0x305, 2]])
        self.assertEqual(S.with_hand_sites([[0x400, 0x300, 0x10]], sites), [[0x400, 0x300, 5], [0x407, 0x307, 9], [0x105, 0x305, 2]])
        # a run elsewhere is kept whole; a run inside the site goes
        self.assertEqual(S.with_hand_sites([[0x500, 0x600, 4], [0x105, 0x205, 1]], sites), [[0x500, 0x600, 4], [0x105, 0x305, 2]])
        self.assertEqual(S.disjoint(S.with_hand_sites([[0x100, 0x200, 0x10]], sites))[1], 0)
        with tempfile.NamedTemporaryFile('w', suffix='.json', delete=False) as h:
            h.write('{"pairs": [], "sites": [{"pinned": "0x105", "build": "0x305", "size": 2, "why": "w"}, '
                    '{"pinned": "0x10", "build": "0x20", "why": "one byte"}]}')
        try:
            self.assertEqual(S.hand_sites(h.name), [(0x105, 0x305, 2, 'w'), (0x10, 0x20, 1, 'one byte')])
        finally:
            os.unlink(h.name)
        self.assertEqual(S.hand_sites(None), [])


class Instructions(unittest.TestCase):
    def ins(self, text, rva=0):
        return S.Insn(rva, 4, b'', text)

    def test_registers_and_frames_do_not_count(self):
        place = lambda t: 'X'
        a = S.shape(self.ins('mov rax,QWORD PTR [rbx+0x678]'), 0, place)
        b = S.shape(self.ins('mov rdi,QWORD PTR [rsi+0x678]'), 0, place)
        self.assertEqual(a, b)
        a = S.shape(self.ins('mov DWORD PTR [rsp+0x20],eax'), 0, place)
        b = S.shape(self.ins('mov DWORD PTR [rbp-0x30],ecx'), 0, place)
        self.assertEqual(a, b)

    def test_displacement_and_size_count(self):
        place = lambda t: 'X'
        self.assertNotEqual(S.shape(self.ins('mov rax,QWORD PTR [rbx+0x678]'), 0, place),
                            S.shape(self.ins('mov rax,QWORD PTR [rbx+0x680]'), 0, place))
        self.assertNotEqual(S.shape(self.ins('mov eax,DWORD PTR [rbx+0x678]'), 0, place),
                            S.shape(self.ins('mov rax,QWORD PTR [rbx+0x678]'), 0, place))

    def test_targets_compare_through_the_map(self):
        base = 0x140000000
        a = self.ins('call 0x140002000')
        b = self.ins('call 0x140005000')
        pmap = lambda t: 'F%x' % {0x2000: 0x5000}.get(t, 0)
        bmap = lambda t: 'F%x' % t
        self.assertEqual(S.shape(a, base, pmap), S.shape(b, base, bmap))
        self.assertNotEqual(S.shape(a, base, pmap), S.shape(self.ins('call 0x140006000'), base, bmap))
        a = self.ins('lea rcx,[rip+0x10] # 0x140300010')
        self.assertEqual(S.target_of(a, base), 0x300010)

    def test_alignment_places_a_renamed_instruction(self):
        xa = ['push q', 'sub q,0x40', 'mov q,QWORD PTR [q+0x10]', 'call T F10', 'ret']
        xb = ['push q', 'sub q,0x48', 'mov q,QWORD PTR [q+0x10]', 'call T F10', 'ret']
        al = S.align_insns(xa, xb)
        self.assertEqual(al[2], (2, 'shape'))
        self.assertEqual(al[1], (1, 'mnemonic'))                # another immediate: placed by its mnemonic only


if __name__ == '__main__':
    unittest.main()
