"""Game-free checks of kit/dsresign.py: the XOR stream through a file's trailing bytes, what the re-sign before
2026-11-24 damaged, the report that says so, and the repair. The real-file tests copy the game-written ep1 baselines of
the kit's state folder to a temp folder (skipped where there are none) and prove the originals are left byte for byte."""
import hashlib, json, os, shutil, struct, subprocess, sys, tempfile, unittest
from pathlib import Path

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import dsresign

STATE = Path(os.environ.get('DSKIT_SAVE_BASELINES') or Path.home() / '.local/state/openstrand-dskit/save-baselines')
GAME_WRITTEN = sorted(STATE.glob('s[01]-ep1-*')) if STATE.is_dir() else []   # saved by the game itself, never re-signed
STEAM, EPIC = 'steam_76561190000000000', 'epic_0123456789abcdef0123456789abcdef'   # 23 and 37 characters: 14 apart
RECORD = bytes.fromhex('0c0607ffff00')


def plain_block(uid, body, seed=0x1234abcd):
    """A decrypted block: magic, key seed, the user id, then BODY bytes ending in the 6-byte period (the phase is that of
    the body's END, as in a real file: another id length does not move it)."""
    tail = (RECORD * (body // 6 + 2))[-body:] if body else b''
    return bytearray(struct.pack('<III', dsresign.MAGIC, seed, len(uid)) + uid.encode() + tail)


def game_file(uid, body, seed=0x1234abcd):
    """A checkpoint.dat as the game writes one (the right stream to the last byte)."""
    block = plain_block(uid, body, seed); dsresign.xor(block)
    meta = b'[Slot]\r\nTitle = x\r\n'
    return dsresign.join((meta + b'PNG', [len(meta), 3, len(block)]), block)


def old_resign(raw, uid):
    """dsresign.py resign as it was before the fix."""
    head, data = dsresign.split(raw); dsresign.xor_before_fix(data)
    data = bytearray(dsresign.set_user_id(data, uid)); dsresign.xor_before_fix(data)
    return dsresign.join(head, data)


def reference_stream(block):
    """The stream written out byte by byte, independent of dsresign.xor: body byte i takes key[i % 16]."""
    key = dsresign.key_for(block[4:8])
    return bytes(block[:8]) + bytes(b ^ key[i % 16] for i, b in enumerate(block[8:]))


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


class Stream(unittest.TestCase):
    def test_the_key_repeats_through_the_trailing_bytes(self):
        for body in range(100, 133):           # every n % 8 and both halves of the key
            block = plain_block(STEAM, body); want = reference_stream(block); dsresign.xor(block)
            self.assertEqual(bytes(block), want, body)
            dsresign.xor(block); self.assertEqual(block, plain_block(STEAM, body), body)

    def test_the_old_stream_differs_only_on_a_tail_after_half_a_key(self):
        differ = set()
        for body in range(100, 133):
            new, old = plain_block(STEAM, body), plain_block(STEAM, body); dsresign.xor(new); dsresign.xor_before_fix(old)
            n = len(new) - 8; wrong = [i for i in range(len(new)) if new[i] != old[i]]
            if n % 8 and (n - n % 8) % 16 == 8:
                self.assertEqual(wrong, list(range(len(new) - n % 8, len(new))), body); differ.add(n % 8)
            else:
                self.assertEqual(wrong, [], body)
        self.assertEqual(differ, set(range(1, 8)))

    def test_short_and_empty_bodies(self):
        for body in (0, 1, 7, 8, 9, 15, 16, 17):
            block = bytearray(struct.pack('<II', dsresign.MAGIC, 7) + bytes(range(body))); want = reference_stream(block)
            dsresign.xor(block); self.assertEqual(bytes(block), want, body)


class Resign(unittest.TestCase):
    def test_a_re_sign_is_what_the_game_would_have_written(self):
        # Every trailing-byte case on both sides of an id 14 characters longer or shorter, and of one the same length.
        for body in range(200, 232):
            for a, b in ((EPIC, STEAM), (STEAM, EPIC), (STEAM, 'steam_76561199999999999')):
                new = dsresign.resign(game_file(a, body), b)
                self.assertEqual(new, game_file(b, body), (body, a, b))
                self.assertTrue(dsresign.tail_report(new)['loadable'], (body, a, b))
                self.assertEqual(dsresign.resign(new, a), game_file(a, body), (body, a, b))   # and back: the first file

    def test_the_old_re_sign_damaged_the_trailing_bytes(self):
        kinds = {}
        for body in range(200, 232):
            want = game_file(STEAM, body); got = old_resign(game_file(EPIC, body), STEAM); r = dsresign.tail_report(got)
            self.assertEqual(r['loadable'], got == want, body)
            self.assertEqual(r['repairable'], got != want, body)
            if got != want:
                self.assertLessEqual(len(got) - min(i for i in range(len(got)) if got[i] != want[i]), 7, body)
            kinds[(r['garbage'] > 0, r['misaligned'])] = kinds.get((r['garbage'] > 0, r['misaligned']), 0) + 1
        # 32 sizes: whole only when neither length puts a tail after half a key
        self.assertEqual(set(kinds), {(False, False), (True, False), (False, True), (True, True)})
        self.assertGreater(kinds[(True, True)], 0)

    def test_the_command_re_signs_and_warns_about_a_damaged_source(self):
        with tempfile.TemporaryDirectory() as tmp:
            src, out = Path(tmp) / 'in.dat', Path(tmp) / 'out.dat'
            src.write_bytes(game_file(EPIC, 205))
            run = subprocess.run([sys.executable, str(KIT / 'dsresign.py'), 'resign', str(src), str(out), STEAM], capture_output=True, text=True)
            self.assertEqual((run.returncode, run.stderr), (0, '')); self.assertEqual(out.read_bytes(), game_file(STEAM, 205))
            info = subprocess.run([sys.executable, str(KIT / 'dsresign.py'), 'info', str(out)], capture_output=True, text=True).stdout
            self.assertIn(f'checkpoint {out.stat().st_size} user {STEAM}', info)
            bad = next(old_resign(game_file(EPIC, b), STEAM) for b in range(200, 232) if dsresign.tail_report(old_resign(game_file(EPIC, b), STEAM))['garbage'])
            src.write_bytes(bad)
            run = subprocess.run([sys.executable, str(KIT / 'dsresign.py'), 'resign', str(src), str(out), STEAM], capture_output=True, text=True)
            self.assertIn('is damaged', run.stderr)


class Repair(unittest.TestCase):
    def test_every_damaged_case_is_repaired_to_the_game_s_bytes(self):
        for body in range(200, 232):
            original = game_file(EPIC, body); want = game_file(STEAM, body); bad = old_resign(original, STEAM)
            for source in (None, original):
                new, did = dsresign.repair(bad, source)
                if bad == want:
                    self.assertIsNone(new); self.assertIn('whole', did['action'])
                else:
                    self.assertEqual(new, want, (body, source is not None, did))
                    self.assertEqual(did['changed']['offsets'], [i for i in range(len(bad)) if bad[i] != want[i]])
            # a damaged file re-signed once more by the old tool for an id of the same length
            again = old_resign(bad, 'steam_76561199999999999'); new, did = dsresign.repair(again)
            self.assertEqual(new if new is not None else again, game_file('steam_76561199999999999', body), body)

    def test_damage_that_is_not_the_re_sign_s_is_not_repaired_without_the_original(self):
        original = game_file(EPIC, 205); bad = bytearray(game_file(STEAM, 205)); bad[-2] ^= 0x5a; bad = bytes(bad)
        r = dsresign.tail_report(bad)
        self.assertEqual((r['loadable'], r['repairable'], r['garbage']), (False, False, 2)); self.assertIn('not by the re-sign', r['why'])
        new, did = dsresign.repair(bad)
        self.assertIsNone(new); self.assertIn('not repaired', did['action'])
        new, did = dsresign.repair(bad, original)
        self.assertEqual(new, game_file(STEAM, 205)); self.assertIn('rebuilt from the original', did['action'])
        # An original that is itself damaged rebuilds nothing; nor does one whose re-sign disagrees with the tail repair.
        new, did = dsresign.repair(bad, bad)
        self.assertIsNone(new); self.assertIn('the original is not whole', did['action'])
        body = next(b for b in range(200, 232) if dsresign.tail_report(old_resign(game_file(EPIC, b), STEAM))['garbage'])
        other = bytearray(game_file(EPIC, body)); other[-100] ^= 1                 # another save's body, whole at its end
        new, did = dsresign.repair(old_resign(game_file(EPIC, body), STEAM), bytes(other))
        self.assertIsNone(new); self.assertIn('disagree', did['action'])

    def test_a_body_without_the_period_is_reported_unknown(self):
        block = bytearray(struct.pack('<III', dsresign.MAGIC, 5, len(STEAM)) + STEAM.encode() + bytes((i * 37 + 11) % 251 for i in range(300)))
        dsresign.xor(block); r = dsresign.tail_report(bytes(block))
        self.assertEqual((r['garbage'], r['loadable'], r['repairable']), (None, False, False)); self.assertIn('unknown layout', r['why'])
        self.assertIsNone(dsresign.repair(bytes(block))[0])

    def test_repair_writes_a_new_folder_and_nothing_else(self):
        with tempfile.TemporaryDirectory() as tmp:
            base, orig = Path(tmp) / 'set', Path(tmp) / 'orig'
            sizes = {f'quicksave{i}': 200 + i for i in range(16)}
            for name, body in sizes.items():
                (base / name).mkdir(parents=True); (base / name / 'checkpoint.dat').write_bytes(old_resign(game_file(EPIC, body), STEAM))
            (base / 'SOURCE.txt').write_text('where it came from\n')
            (base / 'quicksave3').rename(base / 'manualsave3'); sizes['manualsave3'] = sizes.pop('quicksave3')
            broken = bytearray(game_file(STEAM, 205)); broken[-3] ^= 0x5a
            (base / 'autosave1').mkdir(); (base / 'autosave1/checkpoint.dat').write_bytes(bytes(broken)); sizes['autosave1'] = 205
            (orig / 'autosave1').mkdir(parents=True); (orig / 'autosave1/checkpoint.dat').write_bytes(game_file(EPIC, 205))
            before = {str(p.relative_to(tmp)): sha(p) for p in Path(tmp).rglob('*') if p.is_file()}
            damaged = [n for n in sizes if not dsresign.tail_report((base / n / 'checkpoint.dat').read_bytes())['loadable']]
            self.assertGreater(len(damaged), 4); self.assertLess(len(damaged), len(sizes))

            # Without the originals: the one file with other damage is left out, and the command says so (exit 1).
            run = subprocess.run([sys.executable, str(KIT / 'dsresign.py'), 'repair', str(base), '--out', str(Path(tmp) / 'alone')], capture_output=True, text=True)
            self.assertEqual(run.returncode, 1, run.stderr); self.assertIn('autosave1: ', run.stdout); self.assertIn(' 1 not repaired', run.stdout)
            self.assertFalse((Path(tmp) / 'alone/autosave1').exists())

            run = subprocess.run([sys.executable, str(KIT / 'dsresign.py'), 'repair', str(base), '--originals', str(orig)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            out = Path(str(base) + '.repaired'); record = json.loads((out / 'REPAIR.json').read_text())
            self.assertEqual((record['whole'], record['repaired'], record['not_repaired']), (len(sizes) - len(damaged), len(damaged), 0))
            for name, body in sizes.items():
                self.assertEqual((out / name / 'checkpoint.dat').read_bytes(), game_file(STEAM, body), name)
                entry = record['files'][name]
                self.assertEqual(entry['sha256_after'], sha(out / name / 'checkpoint.dat'))
                self.assertEqual(entry['sha256_before'] == entry['sha256_after'], name not in damaged, name)
                self.assertEqual(any(line.startswith(name + ':') for line in run.stdout.splitlines()), name in damaged, name)   # a line per changed file
            self.assertIn('rebuilt from the original', record['files']['autosave1']['action'])
            self.assertEqual((out / 'SOURCE.txt').read_text(), 'where it came from\n')
            # Nothing that was there changed, and a second run refuses the folder it made.
            self.assertEqual({k: v for k, v in ((str(p.relative_to(tmp)), sha(p)) for p in Path(tmp).rglob('*') if p.is_file()) if k in before}, before)
            run = subprocess.run([sys.executable, str(KIT / 'dsresign.py'), 'repair', str(base), '--originals', str(orig)], capture_output=True, text=True)
            self.assertNotEqual(run.returncode, 0); self.assertIn('exists', run.stderr)


@unittest.skipUnless(GAME_WRITTEN and all(d.is_dir() for d in GAME_WRITTEN), 'no game-written baselines')
class GameWrittenFiles(unittest.TestCase):
    """The ground truth: checkpoints the game saved itself in the test copies (the ep1 baselines)."""
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory(); cls.before = {}
        for d in GAME_WRITTEN:
            for f in sorted(d.glob('*/checkpoint.dat')):
                to = Path(cls.tmp.name) / d.name / f.parent.name; to.mkdir(parents=True); shutil.copyfile(f, to / 'checkpoint.dat')
                cls.before[f] = sha(f)
        cls.files = sorted(Path(cls.tmp.name).glob('*/*/checkpoint.dat'))

    @classmethod
    def tearDownClass(cls):
        changed = [str(f) for f, h in cls.before.items() if sha(f) != h]; cls.tmp.cleanup()
        assert not changed, changed

    def test_all_end_in_the_period_under_the_fixed_stream_only(self):
        self.assertGreaterEqual(len(self.files), 30); old_wrong = 0
        for f in self.files:
            raw = f.read_bytes(); r = dsresign.tail_report(raw)
            self.assertTrue(r['loadable'], (f, r))
            head, data = dsresign.split(raw); n = len(data) - 8; dsresign.xor_before_fix(data)
            period_kept = dsresign.tail_damage(data) == (False, 0, 0)
            self.assertEqual(period_kept, not (n % 8 and (n - n % 8) % 16 == 8), f); old_wrong += not period_kept
        self.assertGreater(old_wrong, 5)   # 17 of the 39 on this PC: the old stream misread the game's own files

    def test_round_trip_and_repair_on_real_files(self):
        damaged = 0
        for f in self.files:
            raw = f.read_bytes(); head, data = dsresign.split(raw); dsresign.xor(data); uid = dsresign.user_id(data)
            away = dsresign.resign(raw, EPIC)
            self.assertTrue(dsresign.tail_report(away)['loadable'], f)
            self.assertEqual(len(away), len(raw) + len(EPIC) - len(uid))
            # There and back: the game's own bytes (but the stray bytes after a size field's digits, when the size moved).
            back = dsresign.resign(away, uid)
            self.assertEqual(back[24:], raw[24:], f); self.assertEqual(dsresign.split(back)[0][:2], dsresign.split(raw)[0][:2], f)
            self.assertEqual(dsresign.resign(raw, uid), raw, f)             # the same id: byte for byte, header included
            bad = old_resign(raw, EPIC)                                     # what the old tool made of the game's file
            if bad != away:
                damaged += 1; r = dsresign.tail_report(bad)
                self.assertEqual((r['loadable'], r['repairable']), (False, True), (f, r))
            for source in (None, raw):
                new, did = dsresign.repair(bad, source)
                self.assertEqual(new if new is not None else bad, away, (f, did))
        self.assertGreater(damaged, 10)


if __name__ == '__main__':
    unittest.main()
