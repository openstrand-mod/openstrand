"""Offline coverage for shelfpreflight.py: the pin table it reads from the checkout, the PE-independent pin check, the
source wiring checks and the CLI's source-only/JSON/mismatch behaviour. No game, no Windows, no writes."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

KIT = Path(__file__).resolve().parents[1] / 'kit'
TOOL = KIT / 'shelfpreflight.py'
MOD = KIT.parents[2]
sys.path.insert(0, str(KIT))
import shelfpreflight as pre  # noqa: E402


class Table(unittest.TestCase):
    def test_the_case_reads_three_pins_from_the_hook_sources(self):
        pins = pre.pins_from_source(MOD)
        self.assertEqual([p[0] for p in pins], ['cargo menu move', 'add to a construction point (thunk)',
                                                'add to a construction point (body)'])
        self.assertEqual([p[1] for p in pins], [0x2d1a590, 0x2cd1350, 0x2cd6270])
        self.assertTrue(all(p[2] for p in pins))
        # The move's wildcards are its rip-relative displacement bytes; the post thunk is an exact 5-byte jmp.
        self.assertGreater(sum(1 for b in pins[0][2] if b < 0), 0)
        self.assertEqual(pins[1][2], [0xe9, 0x1b, 0x4f, 0x00, 0x00])

    def test_the_source_wiring_is_all_present(self):
        checks = pre.source_checks(MOD)
        self.assertTrue(checks)
        self.assertEqual(set(checks), {'move_hook', 'post_add', 'lab_verb', 'lab_handler', 'verify_read_only',
                                       'ledger_observer', 'ledger_menu_reports', 'observer_shutdown',
                                       'ledger_post_shelf', 'ledger_post_carrier', 'post_carrier_type', 'post_slots',
                                       'baggage_fields', 'modfeat_abi', 'locker_pad', 'post_pad'})

    def test_observer_wiring_mutants_are_killed(self):
        read = Path.read_text
        mutations = (
            ('ledger_observer', 'mod/mod_runtime_cases.cpp', 'mod::shelfmove::observe(*sampler)', '(void)0'),
            ('ledger_menu_reports', 'mod/mod_runtime_cases.cpp', 'caseCore->storageMoves(storage)', 'std::vector<Request>{}'),
            ('observer_shutdown', 'mod/mod_runtime_tick.cpp', 'mod::shelfmove::uninstall()', '(void)0'),
        )
        for check, filename, old, new in mutations:
            with self.subTest(check=check):
                def changed(path, *args, **kwargs):
                    source = read(path, *args, **kwargs)
                    return source.replace(old, new) if path == MOD / filename else source
                with mock.patch.object(Path, 'read_text', changed):
                    self.assertFalse(pre.source_checks(MOD)[check])


class Pins(unittest.TestCase):
    class Fake:
        def __init__(self, data):
            self.data = data

        def read(self, rva, n):
            return self.data.get(rva) if rva in self.data else None

    def test_good_bytes_pass_and_a_changed_byte_fails(self):
        pins = [('one', 0x100, [0x48, 0x89, 0x5c, 0x24]), ('two', 0x200, [0xe9, -1, 0x00])]
        image = self.Fake({0x100: bytes([0x48, 0x89, 0x5c, 0x24]), 0x200: bytes([0xe9, 0xaa, 0x00])})
        self.assertTrue(all(p['ok'] for p in pre.check_pins(pins, image)))
        bad = self.Fake({0x100: bytes([0x48, 0x89, 0x5d, 0x24]), 0x200: bytes([0xe9, 0xaa, 0x00])})
        result = pre.check_pins(pins, bad)
        self.assertFalse(result[0]['ok'])
        self.assertIn('+2', result[0]['detail'])
        self.assertTrue(result[1]['ok'])   # a wildcard is not compared

    def test_an_unreadable_rva_is_requested_before_it_is_accepted(self):
        result = pre.check_pins([('gone', 0x300, [0x90])], self.Fake({}))
        self.assertFalse(result[0]['ok'])
        self.assertIn('not in an image section', result[0]['detail'])

    def test_a_non_pe_is_refused_with_its_reason(self):
        with tempfile.NamedTemporaryFile(suffix='.exe', delete=False) as f:
            f.write(b'not a PE')
            name = f.name
        try:
            with self.assertRaises(Exception) as caught:
                pre.load_image(name)
            self.assertIn('MZ', str(caught.exception))
        finally:
            os.unlink(name)


class Cli(unittest.TestCase):
    def cli(self, *args, env=None):
        full = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_'))}
        full.pop('DS_LAB', None)
        full.update(env or {})
        return subprocess.run([sys.executable, '-B', str(TOOL), *args], env=full, capture_output=True, text=True, timeout=30)

    def test_source_only_passes_and_says_why_an_image_is_missing(self):
        r = self.cli('--mod', str(MOD), '--json')
        self.assertEqual(r.returncode, 0, r.stderr)
        body = json.loads(r.stdout)
        self.assertTrue(body['ok'])
        self.assertIn('no --exe or DS_LAB', body['exe']['reason'])
        self.assertTrue(all(body['checks'].values()))

    def test_a_missing_image_given_explicitly_fails(self):
        r = self.cli('--mod', str(MOD), '--exe', str(MOD / 'no-such-ds.exe'))
        self.assertEqual(r.returncode, 1)
        self.assertIn('shelfpreflight: FAIL', r.stdout.replace('\n', ' '))

    def test_an_unreadable_checkout_fails_with_its_reason(self):
        with tempfile.TemporaryDirectory() as folder:
            r = self.cli('--mod', folder, '--json')
            self.assertEqual(r.returncode, 1)
            self.assertIn('shelfpreflight:', r.stderr)
            self.assertEqual(r.stdout, '')

    def test_ds_lab_names_the_default_image(self):
        # A missing default image is an explicit failure, not a silent source-only pass: DS_LAB was given.
        r = self.cli('--mod', str(MOD), env={'DS_LAB': '/nonexistent/lab-root'})
        self.assertEqual(r.returncode, 1)
        self.assertIn('/nonexistent/lab-root', r.stdout)


if __name__ == '__main__':
    unittest.main()
