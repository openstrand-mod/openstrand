"""The prepush skip decision (kit/testskip.py): skip only when every suite has a recorded pass for the exact tree."""
import os, subprocess, sys, tempfile, unittest
from pathlib import Path
KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import testskip

ALL_SKIP = 'SKIP base: unchanged since it passed at x on y; 3 files\nSKIP mod: unchanged since it passed at x on y; 9 files\n'

class Decide(unittest.TestCase):
    def test_all_skip_skips(self): self.assertTrue(testskip.decide(ALL_SKIP)[0])
    def test_one_run_reruns(self): self.assertFalse(testskip.decide(ALL_SKIP + 'RUN  world: no recorded pass for these 5 files\n')[0])
    def test_empty_or_garbage_reruns(self):
        self.assertFalse(testskip.decide('')[0]); self.assertFalse(testskip.decide('traceback\n')[0])
    def test_force_and_missing_tool_rerun(self):
        self.assertFalse(testskip.decide(ALL_SKIP, force=True)[0]); self.assertFalse(testskip.decide(ALL_SKIP, have_tool=False)[0])

class Real(unittest.TestCase):
    """A fake checkout with a cache tool: no pass recorded reruns, a recorded pass skips, an edit reruns again."""
    def test_roundtrip(self):
        # A suite run with FORCE=1 (a forced full test run) must not make the skip half of this check fail.
        saved = os.environ.pop('FORCE', None)
        if saved is not None: self.addCleanup(os.environ.__setitem__, 'FORCE', saved)
        with tempfile.TemporaryDirectory() as d:
            mod = Path(d) / 'mod'; (mod / 'tools').mkdir(parents=True)
            (mod / 'tools' / 'test_cache.py').write_text(
                'import sys,hashlib,pathlib\nroot=pathlib.Path(__file__).resolve().parent.parent\n'
                'key=hashlib.sha256(b"".join(p.read_bytes() for p in sorted(root.glob("src/*")))).hexdigest()\n'
                'rec=root/"passed"\nprint(("SKIP" if rec.is_file() and rec.read_text()==key else "RUN ")+" base: x")\n'
                'if sys.argv[1]=="record": rec.write_text(key)\n')
            (mod / 'src').mkdir(); (mod / 'src' / 'a').write_text('1')
            run = lambda: testskip.main([str(mod)])
            self.assertEqual(run(), 1)
            (mod / 'passed').write_text(__import__('hashlib').sha256(b'1').hexdigest())
            self.assertEqual(run(), 0)
            (mod / 'src' / 'a').write_text('2')   # a dirty tree
            self.assertEqual(run(), 1)

if __name__ == '__main__': unittest.main()
