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


def real_in_world(state):
    """group_live.in_world's exact test, copied so a mutant can import the smoke without the live kit."""
    return bool(state) and state.startswith(('UI state: gameplay', 'UI state: busy')) and not any(
        flag in state for flag in ('Cutscene', 'TerminalOperation', 'PauseMenu', 'Loading'))


def load_smoke():
    """Import the smoke's pure functions without entry()/group_live (its module top parses argv for the live command)."""
    fake_entry = types.ModuleType('feature_smoke')
    fake_entry.entry = lambda *a, **k: None
    fake_live = types.ModuleType('group_live')
    fake_live.Live = object
    fake_live.in_world = real_in_world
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


def load_smoke_source(source):
    """Execute a deliberately broken copy of throwprops_smoke.py with the same fake imports (a mutant)."""
    fake_entry = types.ModuleType('feature_smoke')
    fake_entry.entry = lambda *a, **k: None
    fake_live = types.ModuleType('group_live')
    fake_live.Live = object
    fake_live.in_world = real_in_world
    fake_live.until = lambda *a, **k: None
    saved = {name: sys.modules.get(name) for name in ('feature_smoke', 'group_live')}
    sys.modules['feature_smoke'], sys.modules['group_live'] = fake_entry, fake_live
    try:
        module = types.ModuleType('throwprops_smoke_mutant')
        module.__file__ = str(KIT / 'throwprops_smoke.py')
        exec(compile(source, module.__file__, 'exec'), module.__dict__)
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
        # storyplay's four live-proven catcher pushes stay in the smoke's eight-direction ring; the ring moves with cargo.
        self.assertTrue(set(storyplay.CATCHER_WHEEL_DIRS) <= set(smoke.WHEEL_DIRS))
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


# The real UI and HELD lines the 2026-12-12 d7 runs wrote. d7-locker-source (the grenade carried by hand) opened the
# wheel on every attempt: `UI state: menu flags=WeaponSelector+AllowPathRecord ...` while key 1 was held, then
# `gameplay`, then the item the push+LMB equipped. d7-goto-reason (the grenade in the pouch, after the terminal and the
# goto) opened no wheel at all: each `PAD script started steps=5` was followed straight by `PAD script finished`, and
# immediately before the attempts the copy's log said `REST this porter sits down to rest` and `VITALS known=1 dead=0
# caught=0 crouch=1`.
WHEEL_UI = ('UI state: menu flags=WeaponSelector+AllowPathRecord page=unknown world=1 item=unknown menu=unknown '
            'focus=unknown dialog=unknown')
WHEEL_GAMEPLAY = ('UI state: gameplay flags=AllowPathRecord page=unknown world=1 item=unknown menu=unknown '
                  'focus=unknown dialog=unknown')
HELD_EMPTY = 'HELD this porter holds right - left -'
HELD_BUILDER = 'HELD this porter holds right builder (tool) left -'
HELD_BLOOD = 'HELD this porter holds right blood_grenade (grenade) left -'
REST_SITS = 'REST this porter sits down to rest'
# storyplay.CATCHER_WHEEL_DIRS, the four pushes that found four slots of the moving ring before this run.
OLD_WHEEL_DIRS = ((-1500, -3000), (-1500, 3000), (1500, 3000), (-3000, 0))


class FakeWheel:
    """In-memory weapon wheel with the two live pages and the game's resting state.

    It writes the same lines the mod log holds: the WeaponSelector UI change while key 1 is held, the return to
    gameplay, and a `HELD this porter holds` line only when a push+LMB changes the held item. The wheel opens on the
    equipped item's page; one `wheel 1 300 N` turn switches pages. With RESTING the held key is ignored (the game's
    Is_TakeABreak) until stand_up, modelling the d7-goto-reason copy. PAGE1's four items are the live d7-locker-source
    readbacks; PAGE2 puts a blood grenade at 3 o'clock, the live order-15 fact."""

    PAGE1 = {(-1500, -3000): ('builder', 'tool'), (-1500, 3000): ('ladder', 'tool'),
             (1500, 3000): ('hand_gun', 'handgun'), (-3000, 0): ('pile', 'tool')}
    PAGE2 = {(3000, 0): ('blood_grenade', 'grenade')}

    def __init__(self, *, resting=False, opens=True, open_page=1):
        self.resting, self.opens, self.open_page = resting, opens, open_page
        self.pages = {1: dict(self.PAGE1), 2: dict(self.PAGE2)}
        self.stand_ups, self.pads, self.scan_pages = 0, [], []
        self.log = HELD_EMPTY + '\n'

    def read_log(self):
        return self.log

    def held(self):
        rows = re.findall(r'^HELD (this porter holds|sending) right (\S+)(?: \(([\w ]+)\))? left ',
                          self.log, re.M)
        rows = [row for row in rows if row[0] == 'this porter holds']
        return rows[-1] if rows else None

    def read_ui(self):
        return WHEEL_GAMEPLAY

    def resting_now(self):
        return self.resting

    def stand_up(self):
        self.stand_ups += 1
        self.resting = False
        self.log += 'REST this porter is up again\n'
        return True

    def send_pad(self, lines, timeout=10):
        lines = list(lines)
        self.pads.append(lines)
        self.log += 'PAD script started steps=%d\n' % len(lines)
        if not self.opens or self.resting:   # the pad ran; the game ignored the held key: the failing run's lines
            self.log += 'PAD script finished\n'
            return 'PAD script finished'
        self.log += WHEEL_UI + '\n'
        if any(line.startswith('key 1+LMB') for line in lines):   # a scan: push + LMB equips the hovered slot
            turns, direction = 0, None
            for line in lines:
                words = line.split()
                if words and words[0] == 'wheel':
                    turns += int(words[1])
                if words and words[0] == 'key' and 'mouse' in words:
                    direction = (int(words[4]), int(words[5]))
            page = (1 if self.open_page == 2 else 2) if turns else self.open_page
            self.scan_pages.append(page)
            item = self.pages.get(page, {}).get(direction)
            self.log += WHEEL_GAMEPLAY + '\n'
            known = {('builder', 'tool'): HELD_BUILDER, ('blood_grenade', 'grenade'): HELD_BLOOD}
            self.log += ((known.get(item) + '\n') if item in known else
                         ('HELD this porter holds right %s (%s) left -\n' % item if item else HELD_EMPTY + '\n'))
            if item:
                self.open_page = page   # the wheel opens on the equipped item's page
        else:   # the probe opens the wheel and releases it again
            self.log += WHEEL_GAMEPLAY + '\n'
        self.log += 'PAD script finished\n'
        return 'PAD script finished'


class WheelEquip(unittest.TestCase):
    def equip(self, fake, smoke=None, **kwargs):
        smoke = smoke or load_smoke()
        return smoke.equip_supported(fake.read_ui, fake.send_pad, fake.read_log, fake.held,
                                     resting=fake.resting_now, stand_up=fake.stand_up, sleep=lambda s: None,
                                     **kwargs)

    def test_the_eight_directions_cover_the_whole_ring_including_the_grenades_at_three_oclock(self):
        smoke = load_smoke()
        self.assertEqual(len(smoke.WHEEL_DIRS), 8)
        self.assertEqual(len(set(smoke.WHEEL_DIRS)), 8)
        self.assertIn((3000, 0), smoke.WHEEL_DIRS)   # 3 o'clock, where the order-15 playbook put the grenades
        self.assertTrue(set(OLD_WHEEL_DIRS) <= set(smoke.WHEEL_DIRS))
        for dx, dy in smoke.WHEEL_DIRS:
            self.assertIn(abs(dx), (0, 1500, 3000))
            self.assertIn(abs(dy), (0, 1500, 3000))
            self.assertNotEqual((dx, dy), (0, 0))

    def test_the_one_turn_page_that_holds_the_grenades_is_tried_first(self):
        smoke = load_smoke()
        self.assertEqual(smoke.WHEEL_PAGES[0], 1)   # one `wheel 1 300 1` turn reaches page 2
        fake = FakeWheel()
        out, why = self.equip(fake)
        self.assertTrue(out and out['item'] == 'blood_grenade', (out, why))
        self.assertEqual(out['page'], 1)
        self.assertIn('wheel 1 300 1', fake.pads[1])   # pads[0] is the positive-read probe
        self.assertEqual(fake.pads[1][-1], 'wait 1500')

    def test_a_resting_porter_is_stood_up_and_the_wheel_then_opens(self):
        fake = FakeWheel(resting=True)
        out, why = self.equip(fake)
        self.assertTrue(out and out['item'] == 'blood_grenade', (out, why))
        self.assertEqual(fake.stand_ups, 1)
        self.assertTrue(out['wheel_opened'])
        self.assertFalse(out['initial'])

    def test_the_real_failing_lines_never_scan_a_closed_wheel(self):
        fake = FakeWheel(opens=False)
        fake.log += REST_SITS + '\nVITALS known=1 dead=0 caught=0 crouch=1\n'
        out, why = self.equip(fake)
        self.assertIsNone(out)
        self.assertIn('the weapon wheel did not open', why)
        self.assertEqual(len(fake.pads), load_smoke().WHEEL_OPEN_TRIES)   # probes only; no direction was sent
        self.assertFalse(any(line.startswith('key 1+LMB') for pad in fake.pads for line in pad))
        self.assertIn('PAD script finished', fake.log)   # the pad did run; only the game ignored it

    def test_wheel_opened_reads_the_real_selector_line_only(self):
        smoke = load_smoke()
        self.assertTrue(smoke.wheel_opened(WHEEL_UI))
        self.assertTrue(smoke.wheel_opened('PAD script started steps=5\n' + WHEEL_UI + '\nPAD script finished\n'))
        self.assertFalse(smoke.wheel_opened(WHEEL_GAMEPLAY))
        self.assertFalse(smoke.wheel_opened('PAD script started steps=5\nPAD script finished\n'))

    def test_mutant_a_closed_wheel_is_never_scanned(self):
        fake = FakeWheel(opens=False)
        out, why = self.equip(fake)
        self.assertIsNone(out)
        self.assertEqual(len(fake.pads), load_smoke().WHEEL_OPEN_TRIES)
        source = (KIT / 'throwprops_smoke.py').read_text()
        guard = "    if not opened['ok']:\n"
        self.assertIn(guard, source)
        mutant = load_smoke_source(source.replace(guard, '    if False:\n', 1))
        f2 = FakeWheel(opens=False)
        out2, why2 = self.equip(f2, smoke=mutant)
        self.assertIsNone(out2)
        self.assertGreater(len(f2.pads), len(fake.pads))   # the mutant scanned a wheel that never opened

    def test_mutant_a_porter_left_resting_never_equips(self):
        source = (KIT / 'throwprops_smoke.py').read_text()
        guard = '    up = stand_resting_porter(resting, stand_up, sleep=sleep)\n'
        self.assertIn(guard, source)
        mutant = load_smoke_source(source.replace(guard, '    up = dict(ok=True, resting=False)\n', 1))
        fake = FakeWheel(resting=True)
        out, why = self.equip(fake, smoke=mutant)
        self.assertIsNone(out)
        self.assertEqual(fake.stand_ups, 0)
        self.assertIn('the weapon wheel did not open', why)

    def test_mutant_four_directions_miss_the_grenade_at_three_oclock(self):
        source = (KIT / 'throwprops_smoke.py').read_text()
        line = ('WHEEL_DIRS = ((3000, 0), (1500, -3000), (0, -3000), (-1500, -3000), (-3000, 0), (-1500, 3000), '
                '(0, 3000), (1500, 3000))\n')
        self.assertIn(line, source)
        old = 'WHEEL_DIRS = ((-1500, -3000), (-1500, 3000), (1500, 3000), (-3000, 0))\n'
        mutant = load_smoke_source(source.replace(line, old, 1))
        fake = FakeWheel()
        out, why = self.equip(fake, smoke=mutant)
        self.assertIsNone(out)
        self.assertIn('no supported throwable equipped', why)
        self.assertNotIn((3000, 0), mutant.WHEEL_DIRS)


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

    def test_the_eject_tick_note_is_not_the_receipt_the_next_note_with_samples_is(self):
        # d7-wheel8: the note printed in the eject's own tick read samples 0 (tracked 1); the flight came 30 s later.
        smoke = load_smoke()
        tail = ' | not ours 0 no sam 0 no kind 0 unsupported 0 far 0 full 0 queue full 0 refused 0 tracked {t} lost 0\n'
        eject = 'THROWSEND ejects 1 sent 1 samples 0 ended 0' + tail.format(t=1)
        flight = 'THROWSEND ejects 1 sent 14 samples 12 ended 1' + tail.format(t=0)
        base = smoke.zeros(smoke.SENDER_KEYS)
        self.assertIsNotNone(smoke.parse_sender(eject))
        row, ok = smoke.sender_receipt(eject, base)
        self.assertFalse(ok)
        self.assertEqual(row['samples'], 0)
        row, ok = smoke.sender_receipt(eject + flight, base)
        self.assertTrue(ok)
        self.assertEqual((row['samples'], row['ended']), (12, 1))
        self.assertEqual(smoke.sender_receipt('nothing', base), (None, False))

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


# The real UI lines the d7-locker-pouch run wrote (2026-12-12) at the refused goto: copy 0 and 1 were both still on
# the Private Locker's baggage list, with the pending-change dialog one ESC away. The gameplay line is the run's own
# returned state; the confirm row is the row under the list (seen live in other locker runs).
GAMEPLAY = ('UI state: gameplay flags=AllowPathRecord page=unknown world=1 item=unknown menu=unknown '
            'focus=unknown dialog=unknown')
LIST_ROW = ('UI state: menu flags=TerminalOperation+BaggageSelect+Subspace+StaySubspace page=0:ui_device_menu_view '
            'phase=2 layers=11/0 world=1 item=unknown menu=Baggage focus=itm_baggage_menu_list_item#9 '
            'text="Blood Bag|Blood Bag|Blood Bag|Blood Bag" dialog=none')
CONFIRM_ROW = ('UI state: menu flags=TerminalOperation+BaggageSelect+Subspace+StaySubspace page=0:ui_device_menu_view '
               'phase=2 layers=12/0 world=1 item=unknown menu=Baggage focus=item_baggage_menu_list_selector_ok#0 '
               'text="Confirm" dialog=none')
PENDING_CHANGE = ('UI state: menu flags=TerminalOperation+BaggageSelect+Subspace+StaySubspace page=0:ui_device_menu_view '
                  'phase=2 layers=11/4 world=1 item=unknown menu=Baggage '
                  'focus=itm_baggage_menu_cancel_close_dialog_ng#1 text="Cancel" '
                  'dialog=pnl_baggage_menu_cancel_close_dialog '
                  'dialogtext="Changes will be undone. Are you sure?|OK|Cancel"')
DONE = 'RIDE goto done'
REFUSED_EVENT = 'RIDE goto refused: in event'
REFUSED_PORTER = 'RIDE goto refused: porter unreadable'


class GotoGate(unittest.TestCase):
    def test_refusal_reason_parses_the_named_reasons_and_the_old_prefix_still_matches(self):
        smoke = load_smoke()
        self.assertEqual(smoke.goto_refusal_reason(REFUSED_EVENT), 'in event')
        self.assertEqual(smoke.goto_refusal_reason('RIDE goto refused: no teleport, in event'), 'no teleport, in event')
        self.assertEqual(smoke.goto_refusal_reason('RIDE goto refused'), '')
        self.assertEqual(smoke.goto_refusal_reason(DONE), '')
        self.assertEqual(smoke.goto_refusal_reason('RIDE goto unavailable: no game'), '')
        self.assertIsNotNone(smoke.RIDE_DONE.search(REFUSED_EVENT + '\n'))   # the existing kit parsers keep matching

    def test_the_mod_names_every_goto_refusal_reason_after_the_old_prefix(self):
        source = (ROOT / 'mod' / 'mod_runtime_presence.cpp').read_text()
        self.assertIn('RIDE goto refused: ', source)   # the prefix the kit parsers match stays first
        for reason in ('no teleport', 'bad coordinates', 'porter unreadable', 'in event'):
            self.assertIn('add("%s")' % reason, source, reason)

    def test_a_goto_is_sent_once_from_gameplay(self):
        smoke = load_smoke()
        states = iter([LIST_ROW, GAMEPLAY])
        sent = []
        out = smoke.goto_when_playable(lambda: next(states), lambda: sent.append(1) or DONE, sleep=lambda s: None)
        self.assertTrue(out['ok'])
        self.assertEqual(len(sent), 1)
        self.assertEqual(out['states'], [GAMEPLAY])   # a menu read is waited out, never sent through
        self.assertEqual(out['attempts'], [dict(state=GAMEPLAY, line=DONE)])

    def test_mutant_a_goto_sent_while_the_ui_names_a_menu_is_killed(self):
        smoke = load_smoke()
        source = (KIT / 'throwprops_smoke.py').read_text()
        guard = '        if not in_world(state):\n'
        self.assertIn(guard, source)
        mutant = load_smoke_source(source.replace(guard, '        if False:\n', 1))
        sent = []
        out = mutant.goto_when_playable(lambda: LIST_ROW, lambda: sent.append(1) or DONE, tries=1,
                                        sleep=lambda s: None)
        self.assertTrue(out['ok'])
        self.assertEqual(len(sent), 1)   # the mutant sends a goto into a menu; the test fails such a build
        sent.clear()
        out = smoke.goto_when_playable(lambda: LIST_ROW, lambda: sent.append(1) or DONE, tries=1,
                                       sleep=lambda s: None)
        self.assertFalse(out['ok'])
        self.assertFalse(out['sent'])
        self.assertEqual(sent, [])
        self.assertIn('not in gameplay', out['why'])

    def test_an_in_event_refusal_is_retried_after_a_gameplay_ui_read(self):
        smoke = load_smoke()
        states, answers, sent = iter([GAMEPLAY, GAMEPLAY]), iter([REFUSED_EVENT, DONE]), []
        out = smoke.goto_when_playable(lambda: next(states), lambda: sent.append(1) or next(answers),
                                       sleep=lambda s: None)
        self.assertTrue(out['ok'])
        self.assertEqual(len(sent), 2)
        self.assertEqual([attempt['line'] for attempt in out['attempts']], [REFUSED_EVENT, DONE])

    def test_a_non_event_refusal_is_final(self):
        smoke = load_smoke()
        states, answers, sent = iter([GAMEPLAY, GAMEPLAY, GAMEPLAY]), iter([REFUSED_PORTER, DONE, DONE]), []
        out = smoke.goto_when_playable(lambda: next(states), lambda: sent.append(1) or next(answers),
                                       sleep=lambda s: None)
        self.assertFalse(out['ok'])
        self.assertEqual(len(sent), 1)
        self.assertEqual(out['why'], 'porter unreadable')

    def test_mutant_a_retry_on_a_non_event_refusal_is_killed(self):
        source = (KIT / 'throwprops_smoke.py').read_text()
        guard = "        if 'in event' not in refusal.casefold():\n"
        self.assertIn(guard, source)
        mutant = load_smoke_source(source.replace(guard, '        if False:\n', 1))
        states, answers, sent = iter([GAMEPLAY] * 4), iter([REFUSED_PORTER, DONE, DONE, DONE]), []
        out = mutant.goto_when_playable(lambda: next(states), lambda: sent.append(1) or next(answers),
                                        sleep=lambda s: None)
        self.assertTrue(out['ok'])
        self.assertEqual(len(sent), 2)   # the mutant retried a final refusal; the test fails such a build


class LeavingMenus(unittest.TestCase):
    """The d7-locker-pouch copies sat on the baggage list where ESC opens `Changes will be undone` and the next ESC
    cancels it again, so a plain ESC loop never leaves. The list's Confirm row commits the take and gameplay follows."""

    def fake_terminal(self, start, *, esc_toggles=False):
        state = {'line': start}
        pads = []

        def read():
            return state['line']

        def send(lines, timeout=15):
            pads.append(list(lines))
            key = lines[0]
            if key == 'tap DOWN' and state['line'] in (LIST_ROW, CONFIRM_ROW):
                state['line'] = CONFIRM_ROW
            elif key == 'tap ENTER' and state['line'] == CONFIRM_ROW:
                state['line'] = GAMEPLAY
            elif key == 'tap ENTER' and state['line'] == PENDING_CHANGE:
                state['line'] = CONFIRM_ROW   # the highlighted Cancel keeps the change
            elif esc_toggles and key.startswith('tap ESC') and state['line'] == LIST_ROW:
                state['line'] = PENDING_CHANGE
            elif esc_toggles and key.startswith('tap ESC') and state['line'] == PENDING_CHANGE:
                state['line'] = LIST_ROW
            return 'PAD script finished'

        return read, send, pads, state

    def test_the_baggage_list_is_walked_to_confirm_and_gameplay_waited_for(self):
        smoke = load_smoke()
        read, send, pads, _ = self.fake_terminal(LIST_ROW)
        out = smoke.leave_menus(read, send)
        self.assertTrue(out['ok'])
        self.assertEqual(pads, [['tap DOWN', 'wait 250'], ['tap ENTER', 'wait 1200']])
        self.assertEqual(out['states'], [LIST_ROW, CONFIRM_ROW, GAMEPLAY])

    def test_the_walk_crosses_the_locker_rows_before_the_confirm_row(self):
        smoke = load_smoke()
        state, pads = {'left': 5, 'line': LIST_ROW}, []

        def read():
            return state['line']

        def send(lines, timeout=15):
            pads.append(list(lines))
            if lines[0] == 'tap DOWN':
                state['left'] -= 1
                state['line'] = CONFIRM_ROW if state['left'] == 0 else LIST_ROW
            elif lines[0] == 'tap ENTER' and state['line'] == CONFIRM_ROW:
                state['line'] = GAMEPLAY
            return 'PAD script finished'

        out = smoke.leave_menus(read, send)
        self.assertTrue(out['ok'])
        self.assertEqual(sum(1 for pad in pads if pad[0] == 'tap DOWN'), 5)
        self.assertEqual(pads[-1], ['tap ENTER', 'wait 1200'])

    def test_the_pending_change_dialog_is_cancelled_with_its_highlighted_cancel_never_ok(self):
        smoke = load_smoke()
        read, send, pads, _ = self.fake_terminal(PENDING_CHANGE)
        out = smoke.leave_menus(read, send)
        self.assertTrue(out['ok'])
        self.assertEqual(pads[0], ['tap ENTER', 'wait 700'])   # ENTER on Cancel keeps the change
        self.assertFalse(any('LEFT' in line for pad in pads for line in pad))   # never selects OK (which discards)

    def test_mutant_an_esc_only_leave_loops_on_the_real_list_and_dialog(self):
        smoke = load_smoke()
        read, send, _, state = self.fake_terminal(LIST_ROW, esc_toggles=True)
        # The live log's ESC loop: list -> dialog -> list; a leave that only presses ESC never reaches gameplay.
        for _ in range(4):
            send(['tap ESC 150', 'wait 1500'])
        self.assertEqual(state['line'], LIST_ROW)
        self.assertFalse(smoke.in_world(state['line']))
        self.assertFalse(smoke.in_world(PENDING_CHANGE))
        self.assertTrue(smoke.in_world(GAMEPLAY))


if __name__ == '__main__':
    unittest.main()
