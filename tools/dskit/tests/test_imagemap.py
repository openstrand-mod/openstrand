"""imagemap: the kit's readers add Steam RVAs to a base that, on the Epic copy, moves them through the build map."""
import pathlib
import sys
import tempfile
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / 'kit'))
import imagemap  # noqa: E402

HEADER = ('inline constexpr Run EpicRuns[]={\n    {0x0,0x0,0x1000},{0x2000,0x2400,0x100},\n'
          '    {0x5000,0x4000,0x80},\n};\ninline constexpr Map EpicMap{"epic",EpicSha256,EpicRuns,3};\n')
LOAD = 0x7ff600000000


class ImageMap(unittest.TestCase):
    def setUp(self):
        self.map = imagemap.Map(imagemap.runs(HEADER))
        self.base = imagemap.MappedBase(LOAD, self.map)

    def test_runs_of_a_header(self):
        self.assertEqual(imagemap.runs(HEADER), [(0, 0, 0x1000), (0x2000, 0x2400, 0x100), (0x5000, 0x4000, 0x80)])

    def test_base_plus_rva_is_the_place_in_the_build(self):
        self.assertEqual(self.base + 0x2010, LOAD + 0x2410)
        self.assertEqual(0x5004 + self.base, LOAD + 0x4004)
        self.assertEqual(self.base + 0x10, LOAD + 0x10)
        self.assertIs(type(self.base + 0x2010), int)   # an address, not another base

    def test_address_minus_base_is_the_pinned_rva(self):
        self.assertEqual((LOAD + 0x2410) - self.base, 0x2010)
        self.assertEqual((LOAD + 0x4010) - self.base, 0x5010)

    def test_unmapped_is_never_a_game_pointer(self):
        for rva in (0x1800, 0x2100, 0x5080, 0x10000000):
            at = self.base + rva
            self.assertTrue(at & imagemap.UNMAPPED and at >= 0x800000000000, hex(rva))
        self.assertTrue(((LOAD + 0x3000) - self.base) & imagemap.UNMAPPED)

    def test_comparisons_use_the_load_address(self):
        self.assertTrue(self.base <= LOAD + 0x2410 < LOAD + 0x10000000)
        self.assertEqual(int(self.base), LOAD)
        self.assertEqual(self.base - 0x10, LOAD - 0x10)

    def test_steam_executable_keeps_plain_arithmetic(self):
        base = imagemap.for_image(r'C:\copies\s0\ds.exe', LOAD)
        self.assertIs(type(base), int)
        self.assertEqual(base + 0x2010, LOAD + 0x2010)

    def test_epic_executable_gets_the_map(self):
        with tempfile.TemporaryDirectory() as tmp:
            header = pathlib.Path(tmp) / 'buildmap_epic.h'; header.write_text(HEADER)
            base = imagemap.for_image(r'C:\Games\Epic copy\DeathStranding.exe', LOAD, header)
            self.assertIsInstance(base, imagemap.MappedBase)
            self.assertEqual(base + 0x2010, LOAD + 0x2410)

    def test_xbox_executable_gets_its_map(self):
        with tempfile.TemporaryDirectory() as tmp:
            header = pathlib.Path(tmp) / 'buildmap_xbox.h'; header.write_text(HEADER)
            for image in (r'C:\Program Files\WindowsApps\KOJIMAPRODUCTIONSCo.Ltd.DSDC_1.4.1961.0_x64__98qq2hk7wynyj\ds.exe',
                          r'C:\XboxGames\DSDC\Content\ds.exe'):
                base = imagemap.for_image(image, LOAD, header)
                self.assertIsInstance(base, imagemap.MappedBase, image)
                self.assertEqual(base + 0x2010, LOAD + 0x2410)
        self.assertIs(type(imagemap.for_image(r'C:\copies\s0\ds.exe', LOAD)), int)
        self.assertFalse(imagemap.is_xbox(r'C:\Program Files\WindowsApps\KOJIMAPRODUCTIONSCo.Ltd.DSDC_1.4.1961.0_x64__98qq2hk7wynyj\gamelaunchhelper.exe'))

    def test_checked_in_xbox_map_places_a_pinned_function(self):
        real = imagemap.xbox_map()
        self.assertEqual(real.to_build(0x2f5a590), 0x3492190)   # the vehicle drive controller's Attach
        self.assertEqual(real.to_pinned(0x3492190), 0x2f5a590)

    def test_checked_in_map_places_the_rescue_and_construction_code(self):
        # docs/design/epic.md, Mapped later: what the Epic rescue/construction smokes read in the Epic copy.
        real = imagemap.epic_map()
        self.assertEqual(real.to_build(0x287f250), 0x2881fc0)   # drag routine (pullfree's eligible check)
        self.assertEqual(real.to_build(0x2ccf1d0), 0x2cd1f40)   # type -> id kind
        for rva in (0x7bc7568, 0x3d7de48, 0x3d6f488, 0x3d82348, 0x3d841f8,   # porter, vitals and the drag state
                    0x7bf4960,                                             # construction manager (world_records)
                    0x7bebec0, 0x7bee060, 0x7becbd0, 0x7bbb8c0, 0x3da58a8):  # bt.py's managers and gazer units
            self.assertIsNotNone(real.to_build(rva), hex(rva))
            self.assertEqual(real.to_pinned(real.to_build(rva)), rva)

    def test_class_pair_of_a_construction_record(self):
        pair = imagemap.class_pair
        self.assertTrue(pair(LOAD, LOAD + 0x3ddd290, LOAD + 0x3ddd2a0))        # the pinned build: 0x10 apart, nothing else
        self.assertFalse(pair(LOAD, LOAD + 0x3ddd290, LOAD + 0x3ddd2c0))
        self.assertFalse(pair(LOAD, 0, 0x10))
        self.assertTrue(pair(self.base, LOAD + 0x2410, LOAD + 0x2420))         # through a map
        self.assertFalse(pair(self.base, LOAD + 0x2410, LOAD + 0x2430))
        self.assertFalse(pair(self.base, LOAD + 0x3000, LOAD + 0x3010))        # a place the map does not hold
        xbox = imagemap.MappedBase(LOAD, imagemap.xbox_map())                  # live 2026-12-19: -0x380 to +0x378
        self.assertTrue(pair(xbox, LOAD + 0x44c5960, LOAD + 0x44c55e0))
        self.assertTrue(pair(xbox, LOAD + 0x44c9cc0, LOAD + 0x44ca038))
        for second in (0, LOAD + 0x44c5960, LOAD + 0x44c55e4, LOAD + 0x10000000):
            self.assertFalse(pair(xbox, LOAD + 0x44c5960, second), hex(second))


if __name__ == '__main__':
    unittest.main()
