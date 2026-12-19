"""structure_places: the records of the raw table, and the nearest spot clear of them."""
import pathlib, struct, sys, unittest
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / 'kit'))
import structure_places as sp


def record(ident, pos, first=0x1000, second=None):
    r = bytearray(sp.STRIDE); struct.pack_into('<Q', r, 0, first); struct.pack_into('<Q', r, 16, first + 0x10 if second is None else second)
    struct.pack_into('<I', r, 0x18, ident); struct.pack_into('<3d', r, 0x28, *pos); return bytes(r)


class Places(unittest.TestCase):
    def test_only_constructed_records_count(self):
        raw = record(7, (1, 2, 3)) + bytes(sp.STRIDE) + record(8, (4, 5, 6), second=5) + record(0, (9, 9, 9)) + record(9, (10, 20, 30))
        self.assertEqual(sp.places(raw), [[7, 1.0, 2.0, 3.0], [9, 10.0, 20.0, 30.0]])

    def test_the_table_is_the_mods(self):
        text = (pathlib.Path(__file__).resolve().parents[3] / 'mod/structures.h').read_text()
        self.assertIn('TableEnd=0x5699c8+0x710,Stride=0x710', text); self.assertIn('MaxRecords=640', text)

    def test_nearest_clear_spot(self):
        home = (100.0, 100.0, 50.0)
        self.assertEqual(sp.clear_spot(home, []), home)
        x, y, z = sp.clear_spot(home, [[1, 100.0, 100.0, 0.0]])
        self.assertGreaterEqual((x - 100) ** 2 + (y - 100) ** 2, 75 ** 2); self.assertLess((x - 100) ** 2 + (y - 100) ** 2, 110 ** 2); self.assertEqual(z, 50.0)
        self.assertIsNone(sp.clear_spot(home, [[1, 100.0, 100.0, 0.0]], rings=1))


if __name__ == '__main__': unittest.main()
