"""Game-free checks of the live wiring of the native-garage recipe: the smoke's --dry plan and registration, and a fake
UI/live object driving the smoke's own run_recipe through discovery -> documented skip, store/retrieve -> pass, and the
failing store and retrieve receipts."""
import copy
import json
import os
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import garage_native as gn  # noqa: E402
import garage_read  # noqa: E402
import garagenative_smoke as smoke  # noqa: E402

MODULE = KIT / 'garagenative_smoke.py'
DSKIT = KIT / 'dskit'


def run(*args, extra=None):
    env = {k: v for k, v in os.environ.items()
           if not k.startswith(('COOP_', 'LAB_', 'DS_', 'GARAGE_NATIVE_')) and k not in ('W', 'T', 'EV')}
    env.update(extra or {})
    return subprocess.run([sys.executable, '-B', str(MODULE), *args], env=env, capture_output=True, text=True,
                          timeout=60)


class Plan(unittest.TestCase):
    def test_dry_is_game_free_writes_nothing_and_names_the_recipe(self):
        with tempfile.TemporaryDirectory() as folder:
            out = subprocess.run([sys.executable, '-B', str(MODULE), 'example', '--dry'], cwd=folder,
                                 env={k: v for k, v in os.environ.items()
                                      if not k.startswith(('COOP_', 'LAB_', 'DS_', 'GARAGE_NATIVE_'))},
                                 capture_output=True, text=True, timeout=60)
            self.assertEqual(out.returncode, 0, out.stderr)
            self.assertEqual(list(Path(folder).iterdir()), [])
        plan = json.loads(out.stdout)
        self.assertEqual(plan['feature'], 'garagenative')
        self.assertEqual((plan['baseline'], plan['copies'], plan['cold']), ('ep3-28h', 1, True))
        self.assertEqual(plan['stages'], ['discover', 'store', 'retrieve'])
        self.assertEqual(plan['slots'], {'store': 0, 'retrieve': 0})
        self.assertEqual(plan['actions']['store'], dict(label=None, confirm=None, pinned=False))
        self.assertEqual(plan['actions']['retrieve'], dict(label=None, confirm=None, pinned=False))
        self.assertIn('read only', plan['discovery'])
        self.assertIn('store and retrieve both pass', plan['pass_requires'])
        self.assertIn('garage_accept.py', plan['native_garage']['receipt'])
        self.assertEqual(plan['native_garage']['terminal'], 'Lake Knot City Distribution Center')
        self.assertTrue(plan['assertions'])
        self.assertTrue(plan['commands'])
        self.assertTrue(plan['skips'])
        for name in ("'store_pass'", "'retrieve_pass'", "'acceptance_pass'"):
            self.assertIn(name, plan['assertions'])
        self.assertTrue({'game_thread', 'puppet_probe', 'virtual_pad'} <= set(plan['config_keys']))

    def test_the_plan_reflects_the_labels_in_the_environment(self):
        out = run('example', '--dry', extra=dict(GARAGE_NATIVE_STORE_LABEL='Store', GARAGE_NATIVE_STORE_CONFIRM='ok',
                                                 GARAGE_NATIVE_RETRIEVE_LABEL='Retrieve'))
        self.assertEqual(out.returncode, 0, out.stderr)
        plan = json.loads(out.stdout)
        self.assertEqual(plan['actions']['store'], dict(label='Store', confirm='ok', pinned=True))
        self.assertEqual(plan['actions']['retrieve'], dict(label='Retrieve', confirm=None, pinned=True))
        self.assertIsNone(plan['label_error'])

    def test_a_bad_label_is_reported_in_the_plan_without_a_traceback(self):
        out = run('example', '--dry', extra=dict(GARAGE_NATIVE_STORE_LABEL='Store|Retrieve'))
        self.assertEqual(out.returncode, 0, out.stderr)
        plan = json.loads(out.stdout)
        self.assertIsNone(plan['actions'])
        self.assertIn('GARAGE_NATIVE_STORE_LABEL', plan['label_error'])

    def test_help_and_unknown_options(self):
        self.assertEqual(run('--help').returncode, 0)
        self.assertIn('--dry', run('--help').stdout)
        self.assertEqual(run('--dry', '--no-such-option').returncode, 2)


class Config(unittest.TestCase):
    """The solo config keeps the executable pin: without discovery_sha256 the mod refuses the config and the game exits
    (the first live run, MOD_CONFIG_REFUSED)."""

    def original(self):
        return {'discovery': True, 'discovery_sha256': 'ab' * 32, 'discovery_hz': 30, 'session': 7, 'nickname': 'N',
                'server': '127.0.0.1', 'relay': '127.0.0.1:1', 'online_server': 'http://x', 'group_bosses': True}

    def test_pin_and_discovery_settings_survive(self):
        c = self.original(); smoke.configure(c, 0)
        self.assertEqual(c['discovery_sha256'], 'ab' * 32)
        self.assertEqual((c['discovery'], c['discovery_hz']), (True, 30))
        self.assertEqual((c['session'], c['nickname'], c['slot']), (7, 'N', 0))
        self.assertTrue(c['auto_continue'])   # without it the copy sat on the title's Continue (second live run)

    def test_group_and_online_keys_are_left_out(self):
        c = self.original(); smoke.configure(c, 0)
        for key in ('server', 'relay', 'online_server', 'group_bosses'):
            self.assertNotIn(key, c)

    def test_a_configure_that_drops_the_pin_is_caught(self):
        def mutant(c, slot=0):
            c.clear(); c.update(slot=slot, provider='game')
        with mock.patch.object(smoke, 'configure', mutant):
            c = self.original(); smoke.configure(c, 0)
            self.assertNotIn('discovery_sha256', c)   # what test_pin_and_discovery_settings_survive rejects


class Registration(unittest.TestCase):
    def test_the_smoke_is_in_the_dskit_table_and_the_feature_smokes(self):
        text = DSKIT.read_text()
        self.assertIn('[garagenative]="garagenative_smoke.py 9gn"', text)
        feature_smokes = re.search(r'FEATURE_SMOKES="([^"]*)"', text).group(1).split()
        self.assertIn('garagenative', feature_smokes)
        specs = dict(re.findall(r'\[(\w+)\]="(\S+\.py \w+)"', text))
        self.assertEqual(specs['garagenative'].split()[1], '9gn')
        self.assertEqual(sum(s.split()[1] == '9gn' for s in specs.values()), 1)

    def test_the_smoke_is_a_feature_smoke_and_is_in_the_area_map_and_backlog(self):
        import feature_smoke
        self.assertIn('garagenative', feature_smoke.FEATURES)
        self.assertEqual(feature_smoke.FEATURES['garagenative'][0], 'puppet_probe')
        self.assertIn('smoke garagenative   covers: vehicles', (KIT / 'smoke-areas.txt').read_text())
        bmap = json.loads((KIT / 'backlog.json').read_text())
        self.assertEqual(bmap['units']['garagenative']['smoke'], 'garagenative')

    def test_the_smoke_uses_the_standard_ending(self):
        text = MODULE.read_text()
        self.assertIn('runtime.cleanup(mods, originals, check)', text)
        self.assertIn("live.savebase(('ep3-28h',))", text)
        self.assertNotRegex(text, r"ds\([^\n]*['\"]shot['\"]")
        # Cold only: a warm session is refused before anything is launched.
        self.assertIn('if live.warm:', text)

    def test_the_capture_runs_in_the_windows_python_and_reads_read_only(self):
        # The WSL smoke cannot call ctypes.WinDLL: the capture is the native Windows reader (garage_read.py).
        text = MODULE.read_text()
        self.assertIn("runtime.reader(slot, 'garage_read.py')", text)
        self.assertNotIn('gn.win_capture', text)
        self.assertEqual(garage_read.main(['--help']), 0)
        self.assertEqual(garage_read.main([]), 2)
        self.assertEqual(garage_read.main(['not-a-pid']), 2)


GAMEPLAY = 'UI state: gameplay flags=- page=none world=1 menu=- focus=none dialog=none'
STORE_UI = ('UI state: menu flags=TerminalOperation+Cutscene page=0:ui_device_menu_view phase=0 layers=1/0 '
            'world=1 item=unknown menu=Vehicle focus=lst_item_vehicle#0 '
            'text="Your vehicles.|Truck|Store" dialog=none')
STORE_LINES = [gn.TERMINAL_UI, gn.TERMINAL_UI, gn.GARAGE_UI, STORE_UI, GAMEPLAY]
RETRIEVE_LINES = [gn.TERMINAL_UI, gn.TERMINAL_UI, gn.GARAGE_UI, gn.VEHICLE_UI, gn.RETRIEVE_DIALOG,
                  gn.VEHICLE_UI, GAMEPLAY]


class FakeLive:
    """The ui/wait_ui/pad_done/ds calls garage_native makes, one scripted UI line per pad script, plus check/skip."""

    mode = 'cold'

    def __init__(self, lines):
        self.lines, self.at = list(lines), 0
        self.pads, self.ds_calls = [], []
        self.report, self.ok = {}, True
        self.checks, self.skips = {}, {}

    def ui(self, slot):
        return self.lines[min(self.at, len(self.lines) - 1)]

    def wait_ui(self, slot, predicate, timeout, step=.25):
        while self.at < len(self.lines):
            if predicate(self.lines[self.at]):
                return self.lines[self.at]
            self.at += 1
        return None

    def pad_done(self, slot, lines, timeout=60):
        self.pads.append(list(lines))
        self.at += 1
        return 'PAD script finished'

    def ds(self, slot, *args, timeout=600):
        self.ds_calls.append((slot, args))
        return ''

    def check(self, name, value):
        self.checks[name] = bool(value)
        self.ok = self.ok and bool(value)
        return bool(value)

    def skip(self, name, why):
        self.skips[name] = why


class Captures:
    """The read-only capture callable: one document per call, in order (before, after per stage)."""

    def __init__(self, *documents):
        self.documents, self.calls = list(documents), 0

    def __call__(self, slot):
        document = self.documents[min(self.calls, len(self.documents) - 1)]
        self.calls += 1
        return document


class Recipe(unittest.TestCase):
    def setUp(self):
        self.fixtures = gn.receipt_fixtures()
        self.lift, self.stored = self.fixtures['lift'], self.fixtures['stored']
        self.settings = gn.recipe_settings({})
        self.settings.update(store_label='Store', store_confirm=None,
                             retrieve_label='Retrieve', retrieve_confirm='pnl_garage_retrieve')

    def test_no_labels_is_read_only_discovery_and_a_documented_skip(self):
        live = FakeLive([gn.TERMINAL_UI, gn.TERMINAL_UI, gn.GARAGE_UI, gn.VEHICLE_UI, gn.VEHICLE_UI])
        report = live.report
        result = smoke.run_recipe(live, 0, Captures(self.lift), gn.recipe_settings({}), report)
        self.assertEqual((result['mode'], result['status']), ('discovery', 'skip'))
        self.assertEqual(report['outcome'], 'skipped')
        discovery = report['discovery']
        self.assertEqual(discovery['kind'], 'labels_unpinned')
        self.assertTrue(discovery['vehicle_rows'], discovery)
        self.assertTrue(all('text' in row for row in discovery['vehicle_rows']))
        self.assertTrue(discovery['garage_rows'])
        self.assertEqual(set(live.skips), {'store', 'retrieve'})
        self.assertTrue(live.ok)
        # No ENTER in the Vehicle sub-page: the only ENTER opens the exact Garage row.
        enters = [i for i, pad in enumerate(live.pads) if 'tap ENTER' in pad]
        self.assertEqual(len(enters), 1)
        self.assertTrue(live.pads[enters[0] - 1][0].startswith('tap DOWN'))

    def test_store_then_retrieve_pass_only_with_both_exact_receipts(self):
        live = FakeLive(STORE_LINES + RETRIEVE_LINES)
        report = live.report
        result = smoke.run_recipe(live, 0, Captures(self.lift, self.stored, self.stored, self.lift),
                                  self.settings, report)
        self.assertEqual((result['mode'], result['status']), ('labels', 'pass'))
        self.assertEqual(report['outcome'], 'pass')
        self.assertEqual(report['store']['flow']['selected_label'], 'Store')
        self.assertEqual(report['store']['receipt']['comparison'], 'same')
        self.assertEqual(report['retrieve']['flow']['selected_label'], 'Retrieve')
        self.assertEqual(report['retrieve']['receipt']['expect'], 'retrieved')
        self.assertEqual(report['retrieve']['receipt']['comparison'], 'same')
        self.assertTrue(live.checks['store_pass'] and live.checks['retrieve_pass'] and live.checks['acceptance_pass'])
        self.assertTrue(live.ok)
        self.assertFalse(live.skips)

    def test_a_different_vehicle_on_store_fails_and_stops_before_retrieve(self):
        other = copy.deepcopy(self.stored)
        other['garage']['storing']['guid'] = [7] * 16
        live = FakeLive(STORE_LINES)
        report = live.report
        result = smoke.run_recipe(live, 0, Captures(self.lift, other), self.settings, report, receipt_timeout=0.3)
        self.assertEqual(result['status'], 'fail')
        self.assertEqual(report['store']['receipt']['status'], 'fail')
        self.assertNotIn('retrieve', report)
        self.assertFalse(live.checks['store_pass'])
        self.assertFalse(live.ok)

    def test_a_different_vehicle_on_retrieve_fails_the_acceptance(self):
        other = copy.deepcopy(self.lift)
        other['garage']['lift']['guid'] = [9] * 16
        live = FakeLive(STORE_LINES + RETRIEVE_LINES)
        report = live.report
        result = smoke.run_recipe(live, 0, Captures(self.lift, self.stored, self.stored, other),
                                  self.settings, report, receipt_timeout=0.3)
        self.assertEqual(result['status'], 'fail')
        self.assertEqual(report['retrieve']['receipt']['status'], 'fail')
        self.assertTrue(live.checks['store_pass'])
        self.assertFalse(live.checks['retrieve_pass'])
        self.assertFalse(live.checks['acceptance_pass'])
        self.assertFalse(live.ok)

    def test_a_store_still_settling_is_polled_until_it_passes_and_the_timeline_is_kept(self):
        settling = copy.deepcopy(self.stored)
        settling['garage']['storingDeclared'] = False   # the lift still moving: not declared yet
        settings = dict(self.settings, retrieve_label=None, retrieve_confirm=None)
        live = FakeLive(STORE_LINES)
        report = live.report
        with mock.patch.object(gn.time, 'sleep', lambda _s: None):
            smoke.run_recipe(live, 0, Captures(self.lift, settling, settling, self.stored), settings, report,
                             receipt_timeout=30.0)
        store = report['store']
        self.assertEqual(store['receipt']['status'], 'pass')
        self.assertEqual([p['verdict'] for p in store['garage_timeline']], ['fail', 'fail', 'pass'])
        self.assertEqual([p['declared'] for p in store['garage_timeline']], [False, False, True])
        self.assertTrue(store['garage_before']['lift'])
        self.assertTrue(live.checks['store_pass'])

    def test_a_store_pass_without_a_retrieve_label_is_a_documented_skip(self):
        live = FakeLive(STORE_LINES)
        settings = gn.recipe_settings({})
        settings.update(store_label='Store', store_confirm=None)
        report = live.report
        result = smoke.run_recipe(live, 0, Captures(self.lift, self.stored), settings, report)
        self.assertEqual(result['status'], 'skip')
        self.assertEqual(report['outcome'], 'skipped')
        self.assertTrue(live.checks['store_pass'])
        self.assertIn('retrieve', live.skips)
        self.assertNotIn('retrieve', report)
        self.assertTrue(live.ok)

    # Mutants: the broken wiring (or receipt) each protection must reject. `expect_mutant_caught` is the kit's pattern.
    def test_mutant_a_discovery_run_that_pretends_a_pass_is_caught(self):
        # A smoke that took the labeled branch with no label would no longer be a read-only discovery and a skip.
        with mock.patch.object(gn, 'labels_pinned', lambda settings, stage: True):
            with self.assertRaises(AssertionError):
                self.test_no_labels_is_read_only_discovery_and_a_documented_skip()

    def test_mutant_a_failed_store_reported_as_a_pass_is_caught(self):
        pass_result = dict(status='pass', stage='store', kind='mutant', receipt=dict(status='pass'),
                           flow=dict(status='pass', selected_label='Store'), evidence={})
        with mock.patch.object(gn, 'store', lambda *args, **kwargs: pass_result), \
                mock.patch.object(gn, 'retrieve', lambda *args, **kwargs: dict(pass_result, stage='retrieve')):
            with self.assertRaises(AssertionError):
                self.test_a_different_vehicle_on_store_fails_and_stops_before_retrieve()

    def test_mutant_a_retrieve_receipt_that_always_passes_is_caught(self):
        # A comparison that reports every capture as the same exact vehicle must not let the acceptance pass.
        with mock.patch.object(gn, 'receipt_verdict',
                               lambda before, after, stage: dict(status='pass', kind='mutant', comparison='same')):
            with self.assertRaises(AssertionError):
                self.test_a_different_vehicle_on_retrieve_fails_the_acceptance()


class RelocatedBase(unittest.TestCase):
    """The game is relocated (ASLR): a capture reads at the process's own main-module address."""

    def fake_reader(self, process):
        from contextlib import contextmanager
        seen = []

        @contextmanager
        def win_reader(pid):
            def read(addr, size):
                seen.append(addr)
                return None
            yield read, process
        return win_reader, seen

    def test_capture_uses_the_process_base_not_the_preferred_base(self):
        relocated = 0x7ff6d1530000
        win_reader, seen = self.fake_reader(dict(pid=7, created=9, base=relocated))
        with mock.patch.object(gn.ga, 'win_reader', win_reader):
            with gn.win_capture(7) as doc:
                pass
        self.assertEqual(doc['base'], relocated)
        self.assertIn(relocated + gn.ga.MANAGER_SLOT, seen)
        self.assertNotIn(gn.ga.IMAGE_BASE + gn.ga.MANAGER_SLOT, seen)

    def test_an_unknown_base_is_refused_not_read_at_the_preferred_base(self):
        win_reader, seen = self.fake_reader(dict(pid=7, created=9))
        with mock.patch.object(gn.ga, 'win_reader', win_reader):
            with self.assertRaises(gn.ga.Refused):
                with gn.win_capture(7):
                    pass
        self.assertEqual(seen, [])

    def test_an_explicit_base_is_kept(self):
        win_reader, seen = self.fake_reader(dict(pid=7, created=9, base=0x7ff600000000))
        with mock.patch.object(gn.ga, 'win_reader', win_reader):
            with gn.win_capture(7, 0x150000000) as doc:
                pass
        self.assertEqual(doc['base'], 0x150000000)


if __name__ == '__main__':
    unittest.main()
