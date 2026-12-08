"""kit dllstore: one stored copy per content hash, a .ref record per deploy, a safe migration with a manifest."""
import json, os, sys, tempfile, time, unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import dllstore

def old(path, data, age=3600):
    path.parent.mkdir(parents=True, exist_ok=True); path.write_bytes(data)
    t = time.time() - age; os.utime(path, (t, t))

class Store(unittest.TestCase):
    def setUp(self):
        self.d = Path(tempfile.mkdtemp()); self.root = self.d / 'state' / 'death-stranding' / 'dll-store'
    def test_archive_stores_once_and_resolves(self):
        src = self.d / 'mod.dll'; src.write_bytes(b'A' * 1000)
        a = dllstore.archive(src, self.d / 'ev1', 's0-mod-before-t.dll', self.root)
        b = dllstore.archive(src, self.d / 'ev2', 's1-mod-before-t.dll', self.root)
        self.assertEqual(len(list(self.root.glob('*.dll'))), 1)
        self.assertEqual(dllstore.resolve(a, self.root).read_bytes(), b'A' * 1000)
        self.assertEqual(json.loads(b.read_text())['sha256'], dllstore.sha256_of(src))
        src.write_bytes(b'B' * 1000)
        dllstore.archive(src, self.d / 'ev1', 's0-mod-before-u.dll', self.root)
        self.assertEqual(len(list(self.root.glob('*.dll'))), 2)
    def test_refuses_to_overwrite_a_record_and_detects_damage(self):
        src = self.d / 'm.dll'; src.write_bytes(b'C' * 10)
        ref = dllstore.archive(src, self.d / 'ev', 'x.dll', self.root)
        with self.assertRaises(FileExistsError): dllstore.archive(src, self.d / 'ev', 'x.dll', self.root)
        (self.root / json.loads(ref.read_text())['store']).write_bytes(b'damaged')
        with self.assertRaises(RuntimeError): dllstore.resolve(ref, self.root)
        with self.assertRaises(RuntimeError): dllstore.put(src, self.root)   # a name that holds other bytes is never trusted

class Migrate(unittest.TestCase):
    def test_migration(self):
        d = Path(tempfile.mkdtemp()); notes = d / 'state' / 'notes'; root = d / 'state' / 'death-stranding' / 'dll-store'
        files = {notes / 's1-live' / 's0-mod-before-a.dll': b'X' * 500, notes / 's1-live' / 's1-mod-before-a.dll': b'X' * 500,
                 notes / 's2-live' / 's0-mod-before.dll': b'X' * 500, notes / 's2-live' / 's0-proxy-before.dll': b'Y' * 700,
                 notes / 's2-live' / 's0-before-d3dcompiler_47.dll': b'Y' * 700}
        for p, b in files.items(): old(p, b)
        keep = notes / 's2-live' / 'mod.dll'; old(keep, b'Z')                   # not an archived replaced DLL
        fresh = notes / 's3-live' / 's0-mod-before-new.dll'; old(fresh, b'W', age=5)   # maybe still being written
        dry = dllstore.migrate(notes, root, log=lambda *_: None)
        self.assertEqual((dry['files'], dry['distinct'], dry['freed']), (5, 2, 500 * 2 + 700))
        self.assertTrue(all(p.exists() for p in files) and not root.exists() or not list(root.glob('*')))   # a dry run changes nothing
        done = dllstore.migrate(notes, root, apply=True, log=lambda *_: None)
        self.assertEqual(done['replaced'], 5)
        self.assertEqual(sorted(p.name for p in root.glob('*.dll')).__len__(), 2)
        manifest = json.loads(next(root.glob('manifest-*.json')).read_text())
        self.assertEqual({e['path'] for e in manifest['entries']}, {str(p) for p in files})   # every old path is in the manifest
        self.assertTrue(all(Path(e['path']).is_absolute() for e in manifest['entries']))
        for p, b in files.items():
            self.assertFalse(p.exists()); self.assertEqual(dllstore.resolve(p, root).read_bytes(), b)
        self.assertTrue(keep.exists() and fresh.exists())
        again = dllstore.migrate(notes, root, apply=True, log=lambda *_: None)    # idempotent: nothing left to fold
        self.assertEqual(again['files'], 0)

if __name__ == '__main__': unittest.main()
