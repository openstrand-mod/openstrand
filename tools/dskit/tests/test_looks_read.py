"""Game-free tests for tools/dskit/kit/looks_read.py: the game's CRC32C name hash, the head-item tags and the
depth-one head scan that separates a fresh copy (cache -1) from a cached one."""
import os
from pathlib import Path
import struct
import sys
import unittest

KIT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'kit')
sys.path.insert(0, KIT)
import looks_read as lr  # noqa: E402

MOD_LOOKS = Path(__file__).resolve().parents[3] / 'mod' / 'looks.h'
MOD_GEARLOOK = Path(__file__).resolve().parents[3] / 'mod' / 'gearlook.h'
BASE = 0x140000000


class FakeProc:
    """The Proc methods looks_read uses, over a flat bytearray."""

    def __init__(self, size=0x20000, base=0):
        self.mem = bytearray(size)
        self.base = base

    def put(self, address, data):
        self.mem[address:address + len(data)] = data

    def putq(self, address, value):
        self.put(address, struct.pack('<Q', value))

    def put32(self, address, value):
        self.put(address, struct.pack('<I', value))

    def puti32(self, address, value):
        self.put(address, struct.pack('<i', value))

    def rd(self, address, size):
        if not address or size <= 0 or address + size > len(self.mem):
            return b''
        return bytes(self.mem[address:address + size])

    def q(self, address):
        raw = self.rd(address, 8)
        return struct.unpack('<Q', raw)[0] if len(raw) == 8 else 0

    def u32(self, address):
        raw = self.rd(address, 4)
        return struct.unpack('<I', raw)[0] if len(raw) == 4 else 0

    def i32(self, address):
        raw = self.rd(address, 4)
        return struct.unpack('<i', raw)[0] if len(raw) == 4 else 0


class Hash(unittest.TestCase):
    def test_crc32c_is_the_games_instruction_chain(self):
        # The standard CRC-32C check value pins the table (inverted init/final here; the game uses no inversion).
        self.assertEqual(lr.crc32c(b'123456789', 0xffffffff) ^ 0xffffffff, 0xE3069283)

    def test_the_head_item_tags_are_the_resource_name_hashes(self):
        expected = {'cap00': 0x6322d3ac, 'cap01': 0x114950af, 'cap02': 0x0219a35b,
                    'glasses_a': 0x619bd36c, 'glasses_b': 0x72cb2098,
                    'glasses_c': 0x00a0a39b, 'glasses_d': 0x546ac770}
        for name, tag in expected.items():
            self.assertEqual(lr.crc32c(name.encode()) & 0x7fffffff, tag, name)
            self.assertEqual(lr.name_hash(0xffffffff, name.encode()), tag, name)
            self.assertEqual(lr.tag_name(tag), name)

    def test_the_game_colours_only_the_standard_cap_and_glasses(self):
        self.assertEqual(lr.tag_role(0x6322d3ac), 'cap')
        self.assertEqual(lr.tag_role(0x619bd36c), 'glasses_a')
        self.assertEqual(lr.tag_role(0x72cb2098), 'glasses_b')
        for tag in (0x114950af, 0x0219a35b, 0x00a0a39b, 0x546ac770):
            self.assertIsNone(lr.tag_role(tag))

    def test_a_cached_hash_is_taken_as_it_is(self):
        self.assertEqual(lr.name_hash(0x12345678, b'cap00'), 0x12345678)
        self.assertEqual(lr.name_hash(0, b'cap00'), 0)      # the game skips a zero hash
        self.assertEqual(lr.name_hash(0xffffffff, b''), 0)  # unreadable text


class Heads(unittest.TestCase):
    BODY, CHILD1, CHILD2 = 0x1000, 0x2000, 0x3000

    def setUp(self):
        p = FakeProc()
        # Two direct children; the first's cap00 name is not cached yet (-1), the second's glasses_b is.
        p.putq(self.BODY + 0x78, self.CHILD1)
        p.putq(self.CHILD1 + 0x80, self.CHILD2)
        p.putq(self.CHILD2 + 0x80, 0)
        self._child(p, self.CHILD1, 'cap00', 0xffffffff, 0xa000, 0x4000, 0x5000, 0x6000, 0xb000, 0xb100, b'HLP_Head', 0x2)
        self._child(p, self.CHILD2, 'glasses_b', 0x72cb2098, 0xc000, 0x7000, 0x8000, 0x9000, 0xd000, 0xd100, b'HLP_Head', 0x0)
        self.p = p

    @staticmethod
    def _child(p, child, name, cache, array, comp, res, text, mover, nameptr, helper, flags):
        p.put32(child + 0x90, 1)
        p.putq(child + 0x98, array)
        p.putq(array, comp)
        p.putq(comp + 0x30, res)
        p.putq(comp + 0x48, child)
        p.putq(res + 0x20, text)
        p.put32(text - 0xc, cache)
        p.put32(text - 8, len(name))
        p.put(text, name.encode())
        p.putq(child + 0x88, flags)
        p.putq(child + 0xb0, mover)
        p.putq(mover + 0xb0, nameptr)
        p.put(nameptr, helper + b'\0')

    def test_a_fresh_copy_reports_the_computed_cap_tag(self):
        rows = lr.heads_state(self.p, self.BODY)
        self.assertEqual(len(rows), 2)
        cap = rows[0]
        self.assertEqual(cap['helper'], 'HLP_Head')
        self.assertTrue(cap['visible'])
        c = cap['component_rows'][0]
        self.assertEqual((c['name'], c['cache'], c['computed']), ('cap00', '0xffffffff', True))
        self.assertEqual((c['hash'], c['tag'], c['role']), ('0x6322d3ac', 'cap00', 'cap'))
        self.assertEqual(cap['roles'], ['cap'])

    def test_a_cached_copy_is_not_reported_as_fresh(self):
        rows = lr.heads_state(self.p, self.BODY)
        c = rows[1]['component_rows'][0]
        self.assertEqual((c['name'], c['computed']), ('glasses_b', False))
        self.assertEqual((c['tag'], c['role']), ('glasses_b', 'glasses_b'))
        self.assertFalse(rows[1]['visible'])

    def test_an_unknown_head_item_has_no_role(self):
        p = FakeProc()
        p.putq(self.BODY + 0x78, self.CHILD1)
        p.putq(self.CHILD1 + 0x80, 0)
        self._child(p, self.CHILD1, 'hat_x', 0xffffffff, 0xa000, 0x4000, 0x5000, 0x6000, 0xb000, 0xb100, b'HLP_Head', 0x2)
        c = lr.heads_state(p, self.BODY)[0]['component_rows'][0]
        self.assertIsNone(c['tag'])
        self.assertIsNone(c['role'])
        self.assertIsNotNone(c['hash'])


class HeadAppearance(unittest.TestCase):
    BODY, CHILD = 0x1000, 0x2000
    APD, SV, ENTRIES = 0x4000, 0x4200, 0x4400

    @staticmethod
    def _entry(p, at, hash_, part, floats, count=None, removed=0):
        key = hash_ | ((part & 0x1ff) << 50)
        vals = list(floats) + [0.0] * (4 - len(floats))
        p.put(at, struct.pack('<QI4f', key, hash_, *vals[:4]))
        p.put(at + 0x1c, bytes([len(floats) if count is None else count, 0, 0, 0, removed]))

    def _setup_art(self, p, child, rows, bad_owner=False, bad_back=False):
        p.putq(child + lr.ENTITY_APD, self.APD)
        p.putq(self.APD, BASE + lr.APD_VTABLE)
        p.putq(self.APD + lr.APD_OWNER, child + (8 if bad_owner else 0))
        p.putq(self.APD + lr.APD_SV, self.SV)
        p.putq(self.SV, BASE + lr.SV_VTABLE)
        p.putq(self.SV + lr.SV_APD, self.APD + (8 if bad_back else 0))
        p.puti32(self.SV + lr.SV_COUNT, len(rows))
        p.putq(self.SV + lr.SV_ENTRIES, self.ENTRIES)
        for i, row in enumerate(rows):
            self._entry(p, self.ENTRIES + i * lr.SV_ENTRY_SIZE, *row)

    def test_heads_read_live_shader_vars_and_applied_variations(self):
        p = FakeProc(base=BASE)
        p.putq(self.BODY + 0x78, self.CHILD)
        Heads._child(p, self.CHILD, 'cap00', 0xffffffff, 0xa000, 0x5000, 0x5200, 0x5400, 0xb000, 0xb100, b'HLP_Head', 0x2)
        # Add two variation components: one applied, one unapplied (must be ignored).
        p.put32(self.CHILD + 0x90, 3)
        for idx, (comp, res, applied, guid) in enumerate((
            (0x6000, 0x6200, 1, bytes(range(16))),
            (0x6100, 0x6300, 0, bytes(range(16, 32))),
        ), start=1):
            p.putq(0xa000 + 8 * idx, comp)
            p.putq(comp, BASE + lr.VARIATION_VTABLE)
            p.putq(comp + 0x48, self.CHILD)
            p.putq(comp + 0x30, res)
            p.put(comp + lr.VARIATION_APPLIED, bytes([applied]))
            p.putq(res, BASE + lr.VARIATION_RESOURCE_VTABLE)
            p.put(res + lr.RESOURCE_GUID, guid)
        # Live shader vars: one live, one removed, one duplicate key updated, one non-finite skipped.
        self._setup_art(p, self.CHILD, [
            (0x11223344, 0x1ff, [1.0], 1, 0),
            (0x55667788, 0x1ff, [9.0], 1, 1),          # removed
            (0x11223344, 0x1ff, [3.0], 1, 0),          # updates same (hash, part)
            (0x99aabbcc, 2, [0.25, 0.5, 0.75], 3, 0),
            (0xdeadbeef, 0x1ff, [float('nan')], 1, 0),  # non-finite skipped
        ])
        rows = lr.heads_state(p, self.BODY)
        self.assertEqual(len(rows), 1)
        row = rows[0]
        self.assertEqual(row['roles'], ['cap'])
        self.assertEqual(row['art'], hex(self.APD))
        self.assertEqual(row['holder'], hex(self.SV))
        self.assertEqual([(v['hash'], v['part'], v['floats']) for v in row['shader_vars']], [
            ('0x11223344', 0x1ff, [3.0]),
            ('0x99aabbcc', 2, [0.25, 0.5, 0.75]),
        ])
        self.assertEqual(len(row['variations']), 1)
        self.assertEqual(row['variations'][0]['guid'], bytes(range(16)).hex())
        self.assertEqual(row['variations'][0]['guid_id'], hex(lr.fnv1a64(bytes(range(16)))))

    def test_bad_apd_owner_or_sv_backlink_yields_no_shader_vars(self):
        for kwargs in (dict(bad_owner=True), dict(bad_back=True)):
            with self.subTest(**kwargs):
                p = FakeProc(base=BASE)
                self._setup_art(p, self.CHILD, [(0x11223344, 0x1ff, [3.0], 1, 0)], **kwargs)
                _, _, svs = lr.shader_vars_state(p, self.CHILD)
                self.assertEqual(svs, [])

    @unittest.skipUnless(MOD_LOOKS.exists() and MOD_GEARLOOK.exists(), 'the mod checkout is not here')
    def test_reader_constants_match_mod_headers(self):
        looks = MOD_LOOKS.read_text()
        gearlook = MOD_GEARLOOK.read_text()
        self.assertIn(f'PorterInventory={lr.INV:#x}', looks)
        self.assertIn(f'PorterStreaming={lr.STREAM:#x}', looks)
        self.assertIn(f'InventoryOutfit={lr.OUTFIT:#x}', looks)
        self.assertIn(f'ApdVtable={lr.APD_VTABLE:#x}', gearlook)
        self.assertIn(f'VariationVtable={lr.VARIATION_VTABLE:#x}', gearlook)
        self.assertIn(f'VariationResourceVtable={lr.VARIATION_RESOURCE_VTABLE:#x}', gearlook)
        self.assertIn(f'SvVtable={lr.SV_VTABLE:#x}', gearlook)
        self.assertIn(f'HashDither={lr.HASH_DITHER:#x}', gearlook)


if __name__ == '__main__':
    unittest.main()
