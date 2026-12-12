"""Game-free tests for the D7 throw-props acceptance: its dry plan, exact held/wheel reuse, the five exact receiver
throwables, the cumulative receipt parsers, the bounded placement/cleanup evidence, the Fabricate catalog walk and its
guarded Private Locker alternative source.

The live run is not made here. These tests prove that the smoke asks for the right two-copy settings (sender and
receiver on, apply on the receiver only), that a supported native throwable is required with the existing exact
HELD readback and weapon-wheel recipe, that unknown setup is a skip and never a substitute, and that a fresh sender
receipt plus a bounded receiver placement/cleanup snapshot are required. The catalog fixtures are the real UI lines the
D7 run read (the four tabs' first rows) and the live scrolled rows (#0 Blood Bag, #1 Bridges Boots (Lv. 1), #2 Hematic
Grenade (Lv. 1)); the locker fixtures are the real Private Locker list and `Attach to Suit` / `Carry by Hand` / `Offload`
popup lines. No game, slot, Windows tool or kit session is touched.
"""
import atexit, json as _json, os as _os, shutil as _shutil, tempfile as _tempfile
_CFG = _tempfile.mkdtemp(prefix='dskit-test-'); atexit.register(_shutil.rmtree, _CFG, True)
with open(_os.path.join(_CFG, 'dskit.json'), 'w') as _f: _json.dump(dict(state=_os.path.join(_CFG, 'state')), _f)
for _k in ('DSKIT_STATE', 'DSKIT_SESSION', 'DSKIT_LIVE_LOCK'): _os.environ.pop(_k, None)
_os.environ['DSKIT_CONFIG'] = _os.path.join(_CFG, 'dskit.json')
import importlib.util
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import types
import unittest

ROOT = Path(__file__).resolve().parents[3]
KIT = ROOT / 'tools' / 'dskit' / 'kit'
TESTS = ROOT / 'tools' / 'dskit' / 'tests'
sys.path.insert(0, str(KIT))


def offline_env():
    return {k: v for k, v in os.environ.items()
            if not k.startswith(('COOP_', 'LAB_', 'DS_')) and k not in ('W', 'T', 'EV')}


def load_smoke():
    """Import the smoke's pure functions without entry()/group_live (its module top parses argv for the live command)."""
    fake_entry = types.ModuleType('feature_smoke')
    fake_entry.entry = lambda *a, **k: None
    fake_live = types.ModuleType('group_live')
    fake_live.Live = object
    fake_live.in_world = lambda state: bool(state and state.startswith('UI state: gameplay'))
    fake_live.until = lambda *a, **k: None
    saved = {name: sys.modules.get(name) for name in ('feature_smoke', 'group_live')}
    sys.modules['feature_smoke'], sys.modules['group_live'] = fake_entry, fake_live
    try:
        spec = importlib.util.spec_from_file_location('throwprops_smoke_under_test', KIT / 'throwprops_smoke.py')
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        return module
    finally:
        for name, old in saved.items():
            if old is None:
                sys.modules.pop(name, None)
            else:
                sys.modules[name] = old


def load_held_smoke():
    fake_entry = types.ModuleType('feature_smoke')
    fake_entry.entry = lambda *a, **k: None
    fake_live = types.ModuleType('group_live')
    fake_live.Live = object
    fake_live.until = lambda *a, **k: None
    saved = {name: sys.modules.get(name) for name in ('feature_smoke', 'group_live')}
    sys.modules['feature_smoke'], sys.modules['group_live'] = fake_entry, fake_live
    try:
        spec = importlib.util.spec_from_file_location('held_smoke_under_test', KIT / 'held_smoke.py')
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        return module
    finally:
        for name, old in saved.items():
            if old is None:
                sys.modules.pop(name, None)
            else:
                sys.modules[name] = old


class Plan(unittest.TestCase):
    def test_fabrication_plan_uses_the_exact_native_item_on_both_copies(self):
        with tempfile.TemporaryDirectory() as folder:
            result = subprocess.run([sys.executable, '-B', str(KIT / 'throwprops_smoke.py'), 'example', '--dry'],
                                    env=dict(offline_env(), THROWPROPS_FABRICATE='1'), cwd=folder,
                                    capture_output=True, text=True, check=True, timeout=20)
            plan = json.loads(result.stdout)['fabrication']
            self.assertEqual(plan['item'], 'Hematic Grenade (Lv. 1)')
            self.assertEqual(plan['copies'], [0, 1])
            self.assertEqual(plan['count_per_copy'], 1)
            self.assertEqual(list(Path(folder).iterdir()), [])

    def test_locker_switch_forces_the_private_locker_source_and_the_default_is_off(self):
        with tempfile.TemporaryDirectory() as folder:
            r = subprocess.run([sys.executable, '-B', str(KIT / 'throwprops_smoke.py'), 'example', '--dry'],
                               env=dict(offline_env(), THROWPROPS_LOCKER='1'), cwd=folder,
                               capture_output=True, text=True, check=True, timeout=20)
            plan = json.loads(r.stdout)['fabrication']
            self.assertEqual(plan['source'], 'private_locker')
            self.assertEqual(plan['item'], 'Hematic Grenade (Lv. 1)')
            default = subprocess.run([sys.executable, '-B', str(KIT / 'throwprops_smoke.py'), 'example', '--dry'],
                                     env=offline_env(), cwd=folder, capture_output=True, text=True, check=True,
                                     timeout=20)
            self.assertNotIn('fabrication', json.loads(default.stdout))

    def test_plan_enables_the_sender_and_applies_props_on_the_receiver_only(self):
        with tempfile.TemporaryDirectory() as folder:
            r = subprocess.run([sys.executable, '-B', str(KIT / 'throwprops_smoke.py'), 'example', '--dry'],
                               env=offline_env(), cwd=folder, capture_output=True, text=True, timeout=20)
            self.assertEqual(r.returncode, 0, r.stderr)
            plan = json.loads(r.stdout)
            self.assertEqual(plan['feature'], 'throwprops')
            self.assertEqual(plan['baseline'], 'ep3-28h')
            self.assertTrue({'shot_sync', 'throw_send', 'throw_props_apply', 'others_gear', 'others_held'}
                            <= set(plan['config_keys']))
            self.assertTrue(any('throw_props_apply=slot == RECEIVER' in c for c in plan['configuration']))
            self.assertTrue(any('throw_send=True' in c and 'shot_sync=True' in c for c in plan['configuration']))
            self.assertEqual(sorted(plan['stages']), sorted(['equip', 's0_throw', 's1_throw', 'clean']))
            for name in ('supported_throwable_readback', 'sender_transport_readback', 'sender_receipt',
                         'receiver_wire_receipt', 'receiver_prop_placement', 'receiver_prop_bounded',
                         'receiver_prop_cleanup', 'no_ownership_transfer', 'receiver_control_wire_receipt',
                         'apply_off_control_no_prop', 'alive', 'no_crash_records'):
                self.assertIn(repr(name), plan['assertions'])
            self.assertTrue(any("'supported_throwable'" in s for s in plan['skips']))
            self.assertTrue(any("'supported_throwable_eject'" in s for s in plan['skips']))
            self.assertFalse(plan['live_verified'])
            self.assertEqual(list(Path(folder).iterdir()), [])

    def test_dskit_routes_the_smoke_help_and_dry_before_any_live_setup(self):
        with tempfile.TemporaryDirectory() as folder:
            for args in (['--help'], ['example', '--dry'], ['--plan']):
                r = subprocess.run([str(KIT / 'dskit'), 'smoke', 'throwprops', *args], env=offline_env(), cwd=folder,
                                   capture_output=True, text=True, timeout=20)
                self.assertEqual(r.returncode, 0, r.stderr)
                if args != ['--help']:
                    self.assertEqual(json.loads(r.stdout)['feature'], 'throwprops')
            self.assertEqual(list(Path(folder).iterdir()), [])

    def test_registered_in_the_kit_and_the_area_map(self):
        table = (KIT / 'dskit').read_text()
        self.assertIn('[throwprops]="throwprops_smoke.py 9tp"', table)
        self.assertIn(' throwprops ', re.search(r'FEATURE_SMOKES="([^"]*)"', table).group(1))
        import feature_smoke
        self.assertIn('throwprops', feature_smoke.GROUP_BATCH)
        self.assertEqual(feature_smoke.FEATURES['throwprops'][0], 'throw_props_apply')
        areas = (KIT / 'smoke-areas.txt').read_text()
        self.assertIn('smoke throwprops     covers: throw-sync bodies groups', areas)
        self.assertIn('area throw-sync', areas)
        self.assertIn('mod/throwsend.*', areas)


class Reuse(unittest.TestCase):
    def test_wheel_recipe_is_storyplays_exact_recipe(self):
        smoke = load_smoke()
        import storyplay
        captured = []
        storyplay.pad_done = lambda tag, slot, lines, timeout=60: captured.append(list(lines)) or 'PAD script finished'
        storyplay.equip('t', 0, -1500, -3000, 1)
        self.assertEqual(smoke.WHEEL_DIRS, storyplay.CATCHER_WHEEL_DIRS)
        self.assertEqual(captured[0], smoke.wheel_recipe(-1500, -3000, 1))
        self.assertEqual(smoke.wheel_recipe(-1500, -3000, 0)[:2], ['key 1 1000', 'key 1 2000 mouse -1500 -3000'])
        source = (KIT / 'storyplay.py').read_text()
        self.assertIn("', '".join(smoke.THROW_PAD), source)

    def test_supported_items_are_the_five_exact_descriptors_in_the_mod_tables(self):
        smoke = load_smoke()
        held = load_held_smoke()
        held_source = (ROOT / 'mod' / 'held.cpp').read_text()
        props = dict(re.findall(r'\{"(w_[a-z_0-9]+)","(ds/entities/cinematics/[^"]+)"', held_source))
        cores = {m[0]: m for m in re.findall(r'\{"([a-z_0-9]+)",Class::(\w+),(Prop\w+),(true|false)\}', held_source)}
        for item, expected in smoke.SUPPORTED.items():
            core = cores.get(item)
            self.assertIsNotNone(core, item)
            self.assertEqual(core[3], 'true', item)
            self.assertNotEqual(core[2], 'PropNone', item)
            self.assertEqual(props[expected['prop']], expected['path'], item)
            self.assertEqual(held.EXACT_PROPS[item], expected['path'], item)
        rules = (ROOT / 'mod' / 'throwrules.cpp').read_text()
        exact = dict(re.findall(r'case Kind::(\w+):key="([^"]+)";break;', rules))
        for expected in smoke.SUPPORTED.values():
            self.assertEqual(exact[expected['kind']], expected['prop'])
        # A tool with no receiver prop is never a substitute.
        self.assertNotIn('ladder', smoke.SUPPORTED)
        self.assertEqual(cores['ladder'][2], 'PropNone')

    def test_held_empty_hand_and_supported_readback(self):
        smoke = load_smoke()
        self.assertEqual(smoke.parse_held('HELD this porter holds right - left -\n'),
                         ('this porter holds', '-', ''))
        self.assertEqual(smoke.parse_held_source(
            'HELD this porter holds right hand_gun (handgun) left -\n'
            'HELD sending right grenade (grenade) left -\n', 'sending'), ('sending', 'grenade', 'grenade'))
        self.assertEqual(smoke.supported_item('HELD this porter holds right grenade (grenade) left -\n'), 'grenade')
        self.assertIsNone(smoke.supported_item('HELD this porter holds right hand_gun (handgun) left -\n'))
        self.assertIsNone(smoke.supported_item('HELD this porter holds right - left -\n'))


class Receipts(unittest.TestCase):
    SENDER = 'THROWSEND ejects 2 sent 5 samples 5 ended 1 | not ours 0 no sam 0 no kind 0 unsupported 0 far 0 full 0 queue full 0 refused 0 tracked 0 lost 0\n'
    THROWS = 'THROWS sent 0 heard 5 (started 1, ended 1, dupes 0, stale 0) live 0 sources 1 bad payloads 0\n'
    PROPS = ('THROWPROPS active 1 ready 0 begun 1 realized 0 placed 0 ended 0 unsupported 0 bad_owner 0 far 0 expired 0 '
             'cap_full 0 failed 0 lost 0\n'
             'THROWPROPS active 0 ready 0 begun 1 realized 1 placed 3 ended 1 unsupported 0 bad_owner 0 far 0 expired 0 '
             'cap_full 0 failed 0 lost 0\n')

    def test_cumulative_snapshots_are_parsed_and_the_latest_wins(self):
        smoke = load_smoke()
        sender = smoke.parse_sender(self.SENDER)
        self.assertEqual((sender['ejects'], sender['sent'], sender['samples']), (2, 5, 5))
        wire = smoke.parse_throws(self.THROWS)
        self.assertEqual((wire['heard'], wire['started'], wire['bad_payloads']), (5, 1, 0))
        rows = smoke.props_rows(self.PROPS)
        self.assertEqual([row['active'] for row in rows], [1, 0])
        self.assertEqual(smoke.parse_props(self.PROPS)['placed'], 3)
        self.assertIsNone(smoke.parse_sender('nothing'))
        self.assertIsNone(smoke.parse_throws('THROWS sent 0 heard 0\n'))
        self.assertIsNone(smoke.parse_props('THROWPROPS active 1\n'))

    def test_fresh_sender_and_receiver_receipts_need_movement(self):
        smoke = load_smoke()
        base_sender = smoke.zeros(smoke.SENDER_KEYS)
        sender = smoke.parse_sender(self.SENDER)
        self.assertTrue(smoke.sender_evidence(base_sender, sender)['ok'])
        self.assertFalse(smoke.sender_evidence(sender, sender)['ok'])
        self.assertIsNone(smoke.delta(sender, base_sender, smoke.SENDER_KEYS))
        base_wire = smoke.zeros(smoke.THROWS_KEYS)
        self.assertTrue(smoke.wire_evidence(base_wire, smoke.parse_throws(self.THROWS))['ok'])
        self.assertFalse(smoke.wire_evidence(base_wire, dict(smoke.parse_throws(self.THROWS), bad_payloads=1))['ok'])
        self.assertFalse(smoke.wire_evidence(base_wire, smoke.zeros(smoke.THROWS_KEYS))['ok'])


class Evidence(unittest.TestCase):
    FIRST = dict(active=1, ready=0, begun=1, realized=0, placed=0, ended=0, unsupported=0, bad_owner=0, far=0,
                 expired=0, cap_full=0, failed=0, lost=0)
    CLEAN = dict(active=0, ready=0, begun=1, realized=1, placed=3, ended=1, unsupported=0, bad_owner=0, far=0,
                 expired=0, cap_full=0, failed=0, lost=0)

    def evidence(self, **overrides):
        smoke = load_smoke()
        before = smoke.zeros(smoke.PROPS_KEYS)
        first = dict(self.FIRST)
        clean = dict(self.CLEAN)
        first.update(overrides.pop('first', {}))
        clean.update(overrides.pop('clean', {}))
        return smoke, smoke.props_evidence(before, first, clean)

    def test_one_exact_prop_places_within_the_cap_and_cleans_up(self):
        smoke, out = self.evidence()
        self.assertTrue(out['placement'] and out['bounded'] and out['cleanup'] and out['no_ownership'])
        self.assertEqual(out['cleanup_delta']['placed'], 3)

    def test_a_failed_cleanup_or_a_second_concurrent_prop_is_not_bounded(self):
        smoke, out = self.evidence(clean=dict(active=1, ready=1))
        self.assertFalse(out['cleanup'])
        smoke, out = self.evidence(first=dict(active=9))
        self.assertFalse(out['bounded'])

    def test_unsupported_owner_failure_or_cap_is_not_no_ownership(self):
        for key in ('unsupported', 'bad_owner', 'failed', 'lost', 'cap_full'):
            with self.subTest(key=key):
                smoke, out = self.evidence(clean={key: 1})
                self.assertFalse(out['no_ownership'])
                self.assertFalse(smoke.no_ownership_transfer(out, [{'count': 0}, {'count': 0}]))

    def test_an_attached_body_prop_or_an_unreadable_body_is_reported(self):
        smoke, out = self.evidence()
        self.assertTrue(smoke.no_ownership_transfer(out, [{'count': 0, 'props': []}, {'count': 0, 'props': []}]))
        self.assertFalse(smoke.no_ownership_transfer(out, [{'count': 0}, {'count': 1, 'props': [{'path': 'x'}]}]))
        self.assertTrue(smoke.no_ownership_transfer(out, None))   # the body read is an explicit skip, not a pass of an attach


class Helpers(unittest.TestCase):
    def test_gearbody_and_zero_counters(self):
        smoke = load_smoke()
        self.assertEqual(smoke.parse_gearbody('GEARBODY player 201 body 1234\nGEARBODY player 202 body 0\n', 201), 1234)
        self.assertEqual(smoke.parse_gearbody('nothing', 201), 0)
        self.assertEqual(smoke.zeros(('a', 'b')), {'a': 0, 'b': 0})


# The exact UI line the D7 run wrote for every catalog tab it reached; the run read only #0 of each.
WISH = ('UI state: menu flags=TerminalOperation+Cutscene page=0:ui_device_menu_view phase=2 layers=15/0 world=1 '
        'item=unknown menu=Wish focus=grd_cel_wish_menu_catalog_list_item#%d text="%s" dialog=none')
D7_TAB_FIRST_ROWS = ['Ladder|20|20|x0', 'Bridges Boots (Lv. 1)|8|8|x0', 'Bola Gun (Lv. 1)|32|32|80',
                     'Floating Carrier (Lv. 1)|96|96|120']
# The same catalog widget scrolled live (cuff-link Fabricate Equipment, 2026-12-12): DOWN moved #0 -> #1 -> #2.
SCROLLED_ROWS = ['Blood Bag|6|6|6', 'Bridges Boots (Lv. 1)|8|8|x0', 'Hematic Grenade (Lv. 1)|4|4|4']


class FakeCatalog:
    """In-memory Fabricate catalog: one focused row per tab, DOWN wraps the tab's rows, E wraps the tabs."""

    def __init__(self, tabs):
        self.tabs, self.tab, self.pos, self.pad_calls = tabs, 0, 0, []

    def read_ui(self):
        return WISH % (self.pos, self.tabs[self.tab][self.pos])

    def send_pad(self, lines, timeout=10):
        self.pad_calls.append(list(lines))
        for line in lines:
            if line.startswith('wait '):
                continue
            if line.startswith('tap DOWN'):
                self.pos = (self.pos + 1) % len(self.tabs[self.tab])
            elif line == 'tap E':
                self.tab, self.pos = (self.tab + 1) % len(self.tabs), 0
            elif line.startswith('tap ENTER'):
                pass   # no tutorial page in this fixture
        return 'PAD script finished (ok)'


class CatalogWalk(unittest.TestCase):
    def test_the_walk_reads_every_row_and_takes_the_exact_item_below_the_first(self):
        import storyplay
        fake = FakeCatalog([['Ladder|20|20|x0'], ['Bridges Boots (Lv. 1)|8|8|x0'], list(SCROLLED_ROWS),
                            ['Floating Carrier (Lv. 1)|96|96|120']])
        result = storyplay.catalog_select(fake.read_ui, fake.send_pad, 'Hematic Grenade (Lv. 1)', exact_item=True)
        self.assertTrue(result['ok'], result)
        self.assertEqual((result['tab'], result['index'], result['row']), (2, 2, 'Hematic Grenade (Lv. 1)'))
        self.assertEqual([tab['first'] for tab in result['tabs']], ['Ladder', 'Bridges Boots (Lv. 1)', 'Blood Bag'])
        self.assertEqual(result['tabs'][2]['rows'], ['Blood Bag', 'Bridges Boots (Lv. 1)', 'Hematic Grenade (Lv. 1)'])
        self.assertTrue(any(any('tap DOWN' in line for line in pad) for pad in fake.pad_calls))
        self.assertFalse(any(any('tap ENTER' in line for line in pad) for pad in fake.pad_calls))  # nothing selected yet

    def test_mutant_a_first_row_only_walk_misses_the_item_below_the_first(self):
        import storyplay
        fake = FakeCatalog([['Ladder|20|20|x0'], ['Bridges Boots (Lv. 1)|8|8|x0'], list(SCROLLED_ROWS),
                            ['Floating Carrier (Lv. 1)|96|96|120']])
        result = storyplay.catalog_select(fake.read_ui, fake.send_pad, 'Hematic Grenade (Lv. 1)', exact_item=True,
                                          max_rows=1)
        self.assertFalse(result['ok'])
        self.assertIn('no catalog tab names', result['why'])

    def test_mutant_a_nearer_grenade_name_is_not_the_exact_item(self):
        import storyplay
        fake = FakeCatalog([['Custom Hematic Grenade|4|4|4', 'Hematic Grenade (Lv. 1)|4|4|4']])
        result = storyplay.catalog_select(fake.read_ui, fake.send_pad, 'Hematic Grenade (Lv. 1)', exact_item=True)
        self.assertTrue(result['ok'], result)
        self.assertEqual((result['index'], result['row']), (1, 'Hematic Grenade (Lv. 1)'))
        absent = FakeCatalog([['Custom Hematic Grenade|4|4|4']])
        result = storyplay.catalog_select(absent.read_ui, absent.send_pad, 'Hematic Grenade (Lv. 1)', exact_item=True)
        self.assertFalse(result['ok'])

    def test_the_d7_tabs_are_recorded_when_the_item_is_not_in_any_of_them(self):
        import storyplay
        fake = FakeCatalog([[row] for row in D7_TAB_FIRST_ROWS])
        result = storyplay.catalog_select(fake.read_ui, fake.send_pad, 'Hematic Grenade (Lv. 1)', exact_item=True)
        self.assertFalse(result['ok'])
        self.assertEqual([tab['first'] for tab in result['tabs']],
                         ['Ladder', 'Bridges Boots (Lv. 1)', 'Bola Gun (Lv. 1)', 'Floating Carrier (Lv. 1)'])

    def test_catalog_row_parses_the_real_focus_line(self):
        import storyplay
        self.assertEqual(storyplay.catalog_row(WISH % (2, 'Hematic Grenade (Lv. 1)|4|4|4')),
                         (2, 'Hematic Grenade (Lv. 1)|4|4|4'))
        self.assertIsNone(storyplay.catalog_row('UI state: gameplay'))

    def test_fabricate_uses_the_row_walk_and_records_the_tabs_it_read(self):
        import storyplay
        saved = storyplay.ui, storyplay.pad_done, storyplay.catalog_select
        tabs = [dict(first='Bola Gun (Lv. 1)', rows=['Bola Gun (Lv. 1)', 'Hematic Grenade (Lv. 1)'])]
        seen = {}
        # One line satisfies both prefilters: the Fabricate row's `Use chiral printing` text and the catalog focus.
        line = ('UI state: menu=Wish focus=grd_cel_wish_menu_catalog_list_item#0 '
                'text="Use chiral printing|Bola Gun (Lv. 1)" dialog=none')
        storyplay.ui = lambda tag, slot, timeout=8: line
        storyplay.pad_done = lambda tag, slot, lines, timeout=60: 'PAD script finished'

        def fake_select(read_ui, send_pad, item, **kwargs):
            seen.update(item=item, kwargs=kwargs)
            return dict(ok=False, why='no catalog tab names ' + item, ui=line, tabs=tabs)

        storyplay.catalog_select = fake_select
        try:
            out = storyplay.fabricate('t', 0, '', 'Hematic Grenade (Lv. 1)', terminal_menu='menu', exact_item=True)
        finally:
            storyplay.ui, storyplay.pad_done, storyplay.catalog_select = saved
        self.assertEqual(seen['item'], 'Hematic Grenade (Lv. 1)')
        self.assertTrue(seen['kwargs']['exact_item'])
        self.assertFalse(out['ok'])
        self.assertEqual(out['catalog']['tabs'], tabs)   # the next live fabrication names the tabs and rows it read
        self.assertIn('no catalog tab names', out['why'])


TERM = ('UI state: menu flags=TerminalOperation+Cutscene page=0:ui_device_menu_view phase=2 layers=%d/0 world=1 '
        'item=unknown menu=%s focus=%s text="%s" dialog=none')
PRIVATE_LOCKER_ROW = ('Place items into, or remove them from, a private locker.|Place items into, or remove them from, '
                      'a private locker.|Privat')
LOCKER_ACTIONS = ['Attach to Suit', 'Carry by Hand', 'Offload']
CARRIED_ACTIONS = ['Attach to Suit', 'Carry by Hand', 'Place in Private Locker', 'Offload']


class FakeLockerTerminal:
    """In-memory native terminal first menu + Private Locker list + per-row command popup.

    The lines are the formats the C2 run wrote: the seventh first-menu row is the Private Locker, the cargo list rows
    are `itm_baggage_menu_list_item#N text="ITEM|ITEM|..."`, and a locker item's popup is `Attach to Suit|<TS>kg`,
    `Carry by Hand|<TS>kg`, `Offload|...` (a carried-on-back row adds `Place in Private Locker`)."""

    FIRST_MENU = [('Take on delivery requests.|Take on delivery requests.|Take on Orders|Take on Orders', 0),
                  ('Place items into, or remove them from, a share locker.|Share Lock', 6),
                  (PRIVATE_LOCKER_ROW, 7)]
    CONFIRM_ROW = 'Confirm'

    def __init__(self, items, *, has_locker_row=True, wrong_label_on_reopen=False, after_take='list'):
        self.items = [dict(row='itm_baggage_menu_list_item', **item) for item in items]
        self.first_menu = list(self.FIRST_MENU if has_locker_row else self.FIRST_MENU[:2])
        self.wrong_label_on_reopen, self.after_take = wrong_label_on_reopen, after_take
        self.screen, self.pos, self.popup_pos = 'first', 0, 0
        self.popup_opens = 0
        self.pad_calls, self.executed, self.confirmed = [], [], False

    def _row_text(self, item):
        return '|'.join([item['label']] * 4)

    def read_ui(self):
        if self.screen == 'first':
            text, index = self.first_menu[self.pos]
            return TERM % (14, 'Delivery', f'itm_delivery_first_menu#{index}', text)
        if self.screen == 'confirm':
            return TERM % (11, 'Baggage', 'item_baggage_menu_list_selector_ok#0', self.CONFIRM_ROW)
        if self.screen == 'popup':
            item = self.items[self.pos]
            label = item['actions'][self.popup_pos]
            # A mutant popup that keeps showing the first label on the reopen: the exact-label guard must refuse.
            if self.wrong_label_on_reopen and self.popup_opens > 1:
                label = item['actions'][0]
            return TERM % (10, 'Baggage', f'itm_baggage_menu_action_list_item#{self.popup_pos}', f'{label}|<TS>kg')
        item = self.items[self.pos]
        return TERM % (11, 'Baggage', f'{item["row"]}#{item.get("index", self.pos)}', self._row_text(item))

    def send_pad(self, lines, timeout=10):
        self.pad_calls.append(list(lines))
        for line in lines:
            if line.startswith('wait '):
                continue
            if line.startswith('tap DOWN'):
                if self.screen == 'first':
                    self.pos = (self.pos + 1) % len(self.first_menu)
                elif self.screen == 'baggage':
                    self.pos = (self.pos + 1) % len(self.items)
                elif self.screen == 'popup':
                    self.popup_pos = (self.popup_pos + 1) % len(self.items[self.pos]['actions'])
            elif line.startswith('tap ENTER'):
                if self.screen == 'first':
                    if 'private locker' in self.first_menu[self.pos][0].lower():
                        self.screen, self.pos = 'baggage', 0
                elif self.screen == 'baggage':
                    self.screen, self.popup_pos = 'popup', 0
                    self.popup_opens += 1
                elif self.screen == 'popup':
                    item = self.items[self.pos]
                    self.executed.append((self.pos, item['label'], item['actions'][self.popup_pos]))
                    self.screen = 'confirm' if self.after_take == 'confirm' else 'baggage'
                elif self.screen == 'confirm':
                    self.confirmed, self.screen = True, 'baggage'
            elif line.startswith('tap ESC') and self.screen == 'popup':
                self.screen = 'baggage'
        return 'PAD script finished (ok)'


def locker(items, **kwargs):
    smoke = load_smoke()
    fake = FakeLockerTerminal(items, **kwargs)
    result = smoke.take_from_private_locker(fake.read_ui, fake.send_pad)
    return result, fake


class PrivateLockerSource(unittest.TestCase):
    def test_takes_exactly_one_exact_hematic_grenade_with_the_read_action(self):
        result, fake = locker([
            dict(label='Custom Hematic Grenade', index=1, actions=list(LOCKER_ACTIONS)),
            dict(label='Hematic Grenade (Lv. 1)', index=9, actions=list(LOCKER_ACTIONS)),
        ])
        self.assertTrue(result['ok'], result)
        self.assertEqual(result['row'], '|'.join(['Hematic Grenade (Lv. 1)'] * 4))
        self.assertEqual(result['action'], 'Carry by Hand|<TS>kg')
        self.assertEqual(result['actions'], ['attach to suit', 'carry by hand', 'offload'])
        self.assertEqual(fake.executed, [(1, 'Hematic Grenade (Lv. 1)', 'Carry by Hand')])   # one row, one action
        self.assertTrue(result['evidence']['taken'])

    def test_the_grenade_pouch_is_chosen_when_the_live_popup_offers_it(self):
        live = ['Carry on Back', 'Hang on Tool Rack', 'Place in Grenade Pouch', 'Attach to Suit', 'Carry by Hand',
                'Load onto Truck', 'Offload']   # the popup of the first live locker run (d7-locker-source)
        result, fake = locker([dict(label='Hematic Grenade (Lv. 1)', index=9, actions=live)])
        self.assertTrue(result['ok'], result)
        self.assertEqual(fake.executed, [(0, 'Hematic Grenade (Lv. 1)', 'Place in Grenade Pouch')])

    def test_mutant_a_carried_row_offering_place_in_private_locker_is_skipped(self):
        result, fake = locker([
            dict(label='Hematic Grenade (Lv. 1)', index=1, actions=list(CARRIED_ACTIONS)),
            dict(label='Hematic Grenade (Lv. 1)', index=9, actions=list(LOCKER_ACTIONS)),
        ])
        self.assertTrue(result['ok'], result)
        self.assertEqual(fake.executed, [(1, 'Hematic Grenade (Lv. 1)', 'Carry by Hand')])   # the locker row only
        self.assertIn('place in private locker', result['evidence']['popups'][0]['actions'])

    def test_mutant_only_carried_cargo_is_never_taken_from_the_private_locker(self):
        result, fake = locker([dict(label='Hematic Grenade (Lv. 1)', index=1, actions=list(CARRIED_ACTIONS))])
        self.assertFalse(result['ok'])
        self.assertEqual(fake.executed, [])

    def test_mutant_a_different_grenade_name_is_not_the_source(self):
        result, fake = locker([dict(label='Custom Hematic Grenade', index=1, actions=list(LOCKER_ACTIONS))])
        self.assertFalse(result['ok'])
        self.assertEqual(fake.executed, [])

    def test_mutant_a_row_with_no_take_action_presses_nothing(self):
        result, fake = locker([dict(label='Hematic Grenade (Lv. 1)', index=1, actions=['Offload'])])
        self.assertFalse(result['ok'])
        self.assertEqual(fake.executed, [])
        self.assertIn('offered no take action', result['why'])

    def test_mutant_the_exact_action_label_must_be_focused_before_enter(self):
        result, fake = locker([dict(label='Hematic Grenade (Lv. 1)', index=1, actions=list(LOCKER_ACTIONS))],
                              wrong_label_on_reopen=True)
        self.assertFalse(result['ok'])
        self.assertIn('not focused before pressing', result['why'])
        self.assertEqual(fake.executed, [])

    def test_mutant_a_terminal_without_the_private_locker_row_takes_nothing(self):
        result, fake = locker([dict(label='Hematic Grenade (Lv. 1)', index=1, actions=list(LOCKER_ACTIONS))],
                              has_locker_row=False)
        self.assertFalse(result['ok'])
        self.assertEqual(fake.executed, [])

    def test_the_take_confirmation_row_is_answered_once(self):
        result, fake = locker([dict(label='Hematic Grenade (Lv. 1)', index=1, actions=list(LOCKER_ACTIONS))],
                              after_take='confirm')
        self.assertTrue(result['ok'], result)
        self.assertTrue(fake.confirmed)
        self.assertEqual(len(fake.executed), 1)


if __name__ == '__main__':
    unittest.main()
