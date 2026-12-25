"""The generated wire identity (build_id.py): every source of mod.dll is in it, it is rewritten only when it changes, and
only the files that use mod::WireBuild include it (so a source edit recompiles them, not every runtime part)."""
import os
from pathlib import Path
import re
import tempfile
import unittest

import build_id

ROOT = Path(__file__).resolve().parent
# The only readers of build/identity.h; runtime.h must never be one (every runtime part would recompile on any edit).
READERS = {'mod/mod_runtime_presence.cpp', 'mod/swarm.cpp', 'launcher/net_win.h'}


class BuildId(unittest.TestCase):
    def test_sources_are_the_build(self):
        names = build_id.sources()
        self.assertEqual(names, sorted(set(names)))
        for name in ('mod.cpp', 'runtime.h', 'mod_runtime_presence.cpp', 'ride.cpp', 'nametag.cpp', '../core/core.cpp', '../common/http.h',
                     'scenerykinds_data.h', 'groundz.h', '../dist/sha256.h'):   # the last three through other headers only
            self.assertIn(name, names)
        self.assertFalse([n for n in names if 'build' in Path(n).parts[:-1]])
        self.assertNotIn('modfeat.cpp', names)   # the reloadable module carries nothing on the wire

    def test_follows_includes(self):
        with tempfile.TemporaryDirectory() as tmp:
            old_root, build_id.root = build_id.root, Path(tmp) / 'mod'
            try:
                for name, text in {'a.cpp': '#include <vector>\n#include "b.h"\n', 'b.h': '#  include "../common/c.h"\n#include "build/made.h"\n',
                                   '../common/c.h': '#include "d.inc"\n', '../common/d.inc': '#include "../mod/b.h"\n1\n', 'other.h': ''}.items():
                    path = build_id.root / name
                    path.parent.mkdir(parents=True, exist_ok=True)
                    path.write_text(text)
                self.assertEqual(build_id.closure(['a.cpp']), ['../common/c.h', '../common/d.inc', 'a.cpp', 'b.h'])
                (build_id.root / '../common/d.inc').unlink()
                with self.assertRaises(SystemExit):
                    build_id.closure(['a.cpp'])
            finally:
                build_id.root = old_root

    def test_identity_follows_every_source(self):
        names = build_id.sources()
        with tempfile.TemporaryDirectory() as tmp:
            old_root = build_id.root
            try:
                build_id.root = Path(tmp) / 'mod'
                for name in names:
                    path = build_id.root / name
                    path.parent.mkdir(parents=True, exist_ok=True)
                    path.write_bytes(b'x')
                first = build_id.identity(names)
                self.assertEqual(first, build_id.identity(names))
                (build_id.root / names[-1]).write_bytes(b'y')
                self.assertNotEqual(first, build_id.identity(names))
            finally:
                build_id.root = old_root

    def test_written_only_when_changed(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'build' / 'identity.h'
            text = build_id.header(bytes(range(16)))
            self.assertTrue(build_id.write_if_changed(path, text))
            os.utime(path, (1, 1))
            self.assertFalse(build_id.write_if_changed(path, text))
            self.assertEqual(path.stat().st_mtime, 1)
            self.assertTrue(build_id.write_if_changed(path, build_id.header(bytes(16))))
            self.assertIn('WireBuild = {0,0,0', path.read_text())

    def test_only_its_readers_include_it(self):
        repo = ROOT.parent
        found = set()
        for folder in ('mod', 'launcher', 'world', 'core', 'common', 'directory'):
            for path in (repo / folder).glob('*'):
                if path.suffix not in ('.h', '.cpp', '.inc'):
                    continue
                text = path.read_text(errors='replace')
                # The mod's identity under any path; world/identity.h (players' keys) is another header.
                if re.search(r'#include\s+"(\.\./mod/)?(build/)?identity\.h"', text) if folder == 'mod' else \
                        re.search(r'#include\s+"\.\./mod/(build/)?identity\.h"', text):
                    found.add(f'{folder}/{path.name}')
        self.assertEqual(found, READERS)
        self.assertFalse((ROOT / 'identity.h').exists(), 'mod/identity.h is generated into build/ now')


if __name__ == '__main__':
    unittest.main()
