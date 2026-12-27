"""keylessgroup.Pair.restore: what was put aside comes back, also when a restore was cut off and runs again."""
import sys, tempfile, unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent.parent / 'kit'))
import keylessgroup as kg


class Restore(unittest.TestCase):
    def test_twice(self):
        owner = next(c for c in vars(kg).values() if isinstance(c, type) and hasattr(c, 'set_aside'))
        with tempfile.TemporaryDirectory() as folder:
            pair = owner.__new__(owner)
            pair.lab, pair.kept, pair.put_aside = Path(folder) / 'lab', Path(folder) / 'kept', False
            for slot in kg.KEPT:
                (pair.lab / f's{slot}').mkdir(parents=True)
            mine, new = pair.lab / 's0/launcher.ini', pair.lab / 's1' / kg.KEPT[1][0]
            mine.write_text('mine')
            pair.set_aside()
            mine.write_text('run'); new.write_text('run')
            for _ in range(2):
                self.assertTrue(pair.restore())
                self.assertEqual(mine.read_text(), 'mine')
                self.assertFalse(new.exists())


if __name__ == '__main__':
    unittest.main()
