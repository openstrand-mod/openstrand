"""kit/modref.py: the mod checkout the game-free tools read by default is DS_MOD or the checkout under test, never a guess."""
import sys, tempfile, unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'kit'))
import modref

def checkout(d, name):
    p = Path(d) / name; (p / 'mod').mkdir(parents=True); (p / 'mod' / 'config.cpp').write_text('//'); return p

class Resolve(unittest.TestCase):
    def test_named_checkout_wins_and_must_be_a_checkout(self):
        with tempfile.TemporaryDirectory() as d:
            p = checkout(d, 'w')
            self.assertEqual(modref.mod_checkout({'DS_MOD': str(p)}), p.resolve())
            with self.assertRaises(SystemExit) as e: modref.mod_checkout({'DS_MOD': d})
            self.assertIn('not a mod checkout', str(e.exception))
    def test_nothing_named_is_the_checkout_the_kit_is_in(self):
        import kitenv
        self.assertEqual(modref.mod_checkout({}), Path(kitenv.mod_checkout()))
        self.assertTrue(modref.is_mod_checkout(modref.mod_checkout({})))

if __name__ == '__main__': unittest.main()
