"""Game-free tests for tools/dskit/kit/looks_read.py: the game's CRC32C name hash, the head-item tags and the
depth-one head scan that separates a fresh copy (cache -1) from a cached one."""
import os
import struct
import sys
import unittest

KIT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'kit')
sys.path.insert(0, KIT)
import looks_read as lr  # noqa: E402


class FakeProc:
    """The Proc methods heads_state uses, over a flat bytearray."""

    def __init__(self, size=0x20000):
        self.mem = bytearray(size)

    def put(self, address, data):
        self.mem[address:address + len(data)] = data

    def putq(self, address, value):
        self.put(address, struct.pack('<Q', value))

    def put32(self, address, value):
        self.put(address, struct.pack('<I', value))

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


if __name__ == '__main__':
    unittest.main()
