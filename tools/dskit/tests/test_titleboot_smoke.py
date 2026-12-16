"""Game-free tests and mutants for B9/B10 titleboot acceptance (titleboot_smoke.py).

Covers:
  - Offline --help / --dry / --plan without Windows, session or disk writes
  - Registration in dskit, feature_smoke, smoke-areas.txt, and config-key guard against mod/config.cpp
  - Independence from synchronized New Game and titleflow_smoke.py (title_flow* and auto_continue off; no titleflow/titleload)
  - Pure parsers/judges (ESaveGameType pinned spec, place verification, logo-skip apply-on vs apply-off comparison,
    roomexit_state parsing, fail-closed room_wake_gate, post-wake transition evidence, disposable checkpoint integrity)
  - Full fake two-copy scenarios and mutants via bsmoke_fake.run_smoke (every protection must fail its mutant)
"""
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest

import smoketestenv  # noqa: F401  (temporary DSKIT_CONFIG before any kit import)

TESTS = Path(__file__).resolve().parent
KIT = TESTS.parent / 'kit'
sys.path.insert(0, str(TESTS))
sys.path.insert(0, str(KIT))

from bsmoke_fake import World, run_smoke
import backlog
import feature_smoke
import modref
import smokeselect
import titleboot_smoke as tb

MOD_CONFIG = modref.mod_checkout() / 'mod/config.cpp'

SPLASH_UI = 'UI state: frontend flags=- next=- page=9:SplashScreenMenu phase=1 layers=1/0 world=0 item=unknown'
TITLE_UI = 'UI state: frontend flags=- next=- page=8:ui_title_menu_view phase=2 layers=5/0 world=0 item=unknown'
LOADING_UI = 'UI state: loading flags=Loading page=7:ui_loading_screen_menu_view phase=2 layers=4/4 world=0 item=unknown'
WORLD_UI = 'UI state: gameplay flags=AllowPathRecord page=none phase=0 layers=0/0 world=1 item=unknown'
TERMINAL_UI = 'UI state: menu flags=TerminalOperation+Cutscene page=0:DeviceMenuPage phase=2 layers=2/0 world=1 item=unknown'
ROOM_CUTSCENE_UI = 'UI state: cutscene flags=PrivateRoom+Cutscene page=none phase=0 layers=0/0 world=1 item=unknown'
ROOM_SETTLED_UI = 'UI state: busy flags=PrivateRoom+StayPrivateRoom page=none phase=0 layers=0/0 world=1 item=unknown'
ROOM_WAKE_FLOW_UI = 'UI state: cutscene flags=PrivateRoom+Cutscene page=none phase=0 layers=0/0 world=1 item=unknown'

PLACE_MANUAL0 = (1052.25, 410.97, 143.63)
PLACE_AUTO6 = (-439.58, 264.16, 136.52)


def roomexit_state_lines(*, bit25=True, listener_state=1, listener_pending=0, exit_flags=0,
                         fac_id=0x4d, fac_found=True, fac_recorded=True, ui_text='busy flags=PrivateRoom+StayPrivateRoom',
                         wake_bit=False, mode1_active=None, record_found=None, record=True):
    modes = (1 << 25) if bit25 else 0
    id_hex = hex(fac_id) if fac_recorded else '0xffffffff'
    if mode1_active is None:
        mode1_active = bit25
    if record_found is None:
        record_found = fac_found
    if not fac_recorded:
        fac_tail = ', none recorded (roomexit needs X Y Z)'
    elif fac_found:
        fac_tail = ', object 0x7ff01234 type 2 area 112 at -439.6,264.2,136.5 (roomexit\'s destination without X Y Z)'
    else:
        fac_tail = ', NOT in the construction list (roomexit needs X Y Z)'
    lines = [
        f'ROOMEXIT state: {ui_text}',
        (f'ROOMEXIT state flow 0x7ff00010: modes (GF+0x58) {hex(modes)} (bit 25 room, bit 0 terminal), '
         f'latches 0x0/0x0, blackboard 0x0; room listener 0x7ff00020 active 0x1, state {hex(listener_state)}, '
         f'pending {hex(listener_pending)}, step 0x0, exit flags {hex(exit_flags)}'),
        f'ROOMEXIT state room facility: id (P+0xfeb0) {id_hex}, actor handle (P+0xfeb4) 0x100{fac_tail}',
    ]
    if record:
        if not fac_recorded:
            rec = ('ROOMEXIT state room record: id (P+0xfeb0) 0xffffffff, lookup none, object none, '
                   'flags (+0xa8) ?, wake bit ?, private-room mode (GF+0x10[1]) ?, active ?, state (+0x70) ?')
        elif not record_found:
            rec = (f'ROOMEXIT state room record: id (P+0xfeb0) {id_hex}, lookup array, object none, '
                   'flags (+0xa8) ?, wake bit ?, private-room mode (GF+0x10[1]) ?, active ?, state (+0x70) ?')
        else:
            rec = (f'ROOMEXIT state room record: id (P+0xfeb0) {id_hex}, lookup hash, object 0x7ff05678 (id {id_hex}), '
                   f'flags (+0xa8) {hex(2 if wake_bit else 0)}, wake bit {1 if wake_bit else 0}, '
                   f'private-room mode (GF+0x10[1]) 0x7ff00030, active {hex(1 if mode1_active else 0)}, '
                   'state (+0x70) 0x0')
        lines.append(rec)
    return lines


def offline_env(extra=None):
    env = {k: v for k, v in os.environ.items()
           if not k.startswith(('COOP_', 'LAB_', 'DS_', 'TITLEBOOT_')) and k not in ('W', 'T', 'EV')}
    if extra:
        env.update(extra)
    return env


def dry(extra=None):
    r = subprocess.run(
        [sys.executable, '-B', str(KIT / 'titleboot_smoke.py'), 'example', '--dry'],
        env=offline_env(extra), capture_output=True, text=True, timeout=15,
    )
    return r.returncode, (json.loads(r.stdout) if r.returncode == 0 else r.stderr)


def titleboot_world(
    *,
    s0_spec=(1, 0),
    s1_spec=(4, 6),
    s0_asked=True,
    s1_asked=True,
    s0_ignored=False,
    s0_place=PLACE_MANUAL0,
    s1_place=PLACE_AUTO6,
    skip_installed_s0=True,
    skip_installed_s1=False,
    splash_ui_s0=False,
    splash_action_s0='skipped',
    splash_state_s0=1,     # 0 page-on; 1 the observed same pre-logo step one update later
    splash_next_s0=1,
    splash_ui_s1=True,
    terminal_opens=True,
    room_settles=True,
    fac_id=0x4d,
    fac_found=True,
    fac_recorded=True,
    wake_bit_initial=False,
    mode1_active_initial=None,
    record_line=True,
    roomwake_result='world',   # 'world', 'flow', 'bit', 'noop', 'differs', 'refused'
    ending_ok=True,
    title_flow_on_s1=False,    # mutant: the default config turned the shared title flow on
):
    """Fake two-copy world for titleboot_smoke.py. Toggle one keyword to build a mutant."""
    w = World()
    w.ending_ok = ending_ok
    w.ui_states[0] = WORLD_UI
    w.ui_states[1] = WORLD_UI
    room_state = {'in_room': False, 'woke': False, 'cutscene_left': 1, 'wake_bit': wake_bit_initial}

    def launch(w, slot, args):
        if slot == 1 and title_flow_on_s1:
            w.log(1, 'TITLEFLOW on: shared-story title flow (session 1, apply on)', 'TITLEFLOW Continue/Load gate detour installed')
        if slot == 0:
            if skip_installed_s0:
                w.log(0, 'TITLE boot-logo skip installed')
                if splash_action_s0:
                    w.log(0, f'TITLE boot-logo skip result {splash_action_s0} state={splash_state_s0} '
                             f'next={splash_next_s0} dialog=0 tag=1 menu=1')
            else:
                w.log(0, 'TITLE boot-logo skip not installed: the splash page\'s vtable differs')
            if splash_ui_s0:
                w.log(0, SPLASH_UI)
            w.log(0, TITLE_UI)
            if s0_ignored:
                w.log(0, 'TITLE auto_load ignored: expected "TYPE INDEX" (type 0..15, index 0..999)')
            elif s0_spec is not None:
                w.log(0, f'TITLE auto_load: save slot type {s0_spec[0]} index {s0_spec[1]}')
            if s0_asked:
                w.log(0, 'TITLE auto_load: asked the game to load the save')
            w.log(0, LOADING_UI, WORLD_UI)
        else:
            if skip_installed_s1:
                w.log(1, 'TITLE boot-logo skip installed')
            if splash_ui_s1:
                w.log(1, SPLASH_UI)
            w.log(1, TITLE_UI)
            if s1_spec is not None:
                w.log(1, f'TITLE auto_load: save slot type {s1_spec[0]} index {s1_spec[1]}')
            if s1_asked:
                w.log(1, 'TITLE auto_load: asked the game to load the save')
            w.log(1, LOADING_UI, WORLD_UI)
        return ''

    def muleat(w, slot, args):
        p = s0_place if slot == 0 else s1_place
        if p is not None:
            w.log(slot, f'MULEPOS test: 0 MULEs, porter at {p[0]},{p[1]},{p[2]}')
        return ''

    def pad(w, slot, args):
        text = ' '.join(args)
        if slot != 1:
            return ''
        if 'key F 2000' in text:
            w.ui_states[1] = TERMINAL_UI if terminal_opens else WORLD_UI
        elif 'waitui loading|cutscene' in text or ('tap ENTER' in text and w.ui_states[1] == TERMINAL_UI):
            if 'loading|cutscene' in text or 'wait 3000' in text:
                if room_settles:
                    room_state['in_room'] = True
                    w.ui_states[1] = ROOM_CUTSCENE_UI
                else:
                    w.ui_states[1] = ROOM_CUTSCENE_UI
        elif 'point 0.855 0.845' in text:
            if room_settles:
                room_state['cutscene_left'] = max(0, room_state['cutscene_left'] - 1)
                if room_state['cutscene_left'] == 0:
                    w.ui_states[1] = ROOM_SETTLED_UI
        return ''

    def roomexit_state(w, slot, args):
        mode1_active = True if mode1_active_initial is None else mode1_active_initial
        if room_state['woke'] and roomwake_result == 'world':
            lines = roomexit_state_lines(bit25=False, listener_state=2, listener_pending=0, exit_flags=1,
                                         fac_id=fac_id, fac_found=fac_found, fac_recorded=fac_recorded,
                                         wake_bit=room_state['wake_bit'], mode1_active=False,
                                         record=record_line, ui_text='gameplay flags=AllowPathRecord')
        elif room_state['woke'] and roomwake_result == 'flow':
            lines = roomexit_state_lines(bit25=True, listener_state=2, listener_pending=2, exit_flags=1,
                                         fac_id=fac_id, fac_found=fac_found, fac_recorded=fac_recorded,
                                         wake_bit=room_state['wake_bit'], mode1_active=mode1_active,
                                         record=record_line, ui_text='cutscene flags=PrivateRoom+Cutscene')
        else:
            lines = roomexit_state_lines(bit25=True, listener_state=1, listener_pending=0, exit_flags=0,
                                         fac_id=fac_id, fac_found=fac_found, fac_recorded=fac_recorded,
                                         wake_bit=room_state['wake_bit'], mode1_active=mode1_active,
                                         record=record_line)
        w.log(slot, *lines)
        return ''

    def roomwake(w, slot, args):
        rid = args[-1]
        if roomwake_result == 'differs':
            w.log(slot, "ROOM roomwake: the game's function differs")
            return ''
        if roomwake_result == 'refused':
            w.log(slot, 'ROOM roomwake refused: expected a room id')
            return ''
        w.log(slot, f'ROOM roomwake {rid}: called (from the open world this does not load the room)')
        room_state['woke'] = True
        if roomwake_result == 'world':
            room_state['wake_bit'] = True
            w.ui_states[slot] = WORLD_UI
        elif roomwake_result == 'flow':
            room_state['wake_bit'] = True
            w.ui_states[slot] = ROOM_WAKE_FLOW_UI
        elif roomwake_result == 'bit':
            room_state['wake_bit'] = True
            # UI and listener stay settled: only the exact record's +0xa8 bit 0 -> 1 is observed.
        # 'noop': stays ROOM_SETTLED_UI with an unchanged wake bit and roomexit_state
        return ''

    w.on_ds(r'^launch$', launch)
    w.on_ds(r'cmd puppet\.cargo muleat 1', muleat)
    w.on_ds(r'^pad ', pad)
    w.on_ds(r'cmd puppet\.cargo roomexit_state', roomexit_state)
    w.on_ds(r'cmd puppet\.cargo roomwake ', roomwake)
    return w


class RegistrationAndPlan(unittest.TestCase):
    def test_registered_in_dskit_feature_smoke_and_areas(self):
        table = backlog.smoke_table()
        self.assertEqual(table.get('titleboot'), 'titleboot_smoke.py 9tb')
        dskit_text = (KIT / 'dskit').read_text()
        self.assertIn(' titleboot ', re.search(r'FEATURE_SMOKES="([^"]*)"', dskit_text).group(1))
        self.assertIn('titleboot', feature_smoke.FEATURES)
        self.assertEqual(feature_smoke.FEATURES['titleboot'][0], 'auto_load')
        self.assertEqual(feature_smoke.BASELINES.get('titleboot'), 'full --only autosave6,manualsave0')
        m = smokeselect.parse_map(smokeselect.AREAS_FILE.read_text())
        self.assertEqual(m['errors'], [])
        self.assertIn('titleboot', m['smokes'])

    def test_dry_plan_and_help_are_offline_and_independent_of_newgame(self):
        with tempfile.TemporaryDirectory() as folder:
            for args in (['--help'], ['example', '--dry'], ['--plan']):
                r = subprocess.run(
                    [str(KIT / 'dskit'), 'smoke', 'titleboot', *args],
                    env=offline_env(), cwd=folder, capture_output=True, text=True, timeout=15,
                )
                self.assertEqual(r.returncode, 0, r.stderr)
                if args != ['--help']:
                    plan = json.loads(r.stdout)
                    self.assertEqual(plan['feature'], 'titleboot')
                    self.assertEqual(plan['baseline'], 'full --only autosave6,manualsave0')
                    self.assertFalse(plan['live_verified'])
                    self.assertTrue(plan['independent_of_newgame'])
                    self.assertTrue(plan['title_flow_disabled'])
                    self.assertFalse(plan['room_wake']['writes_allowed'])
                    self.assertIsNone(plan['room_wake']['pinned_room_id'])
                    self.assertEqual(plan['named_save']['s0']['auto_load'], '1 0')
                    self.assertEqual(plan['named_save']['s1']['auto_load'], '4 6')
            self.assertEqual(list(Path(folder).iterdir()), [])

    def test_plan_with_pinned_room_id_and_config_keys_guard(self):
        code, plan = dry({'TITLEBOOT_ROOM_ID': '0x4d'})
        self.assertEqual(code, 0, plan)
        self.assertEqual(plan['room_wake']['pinned_room_id'], 0x4d)
        self.assertTrue(plan['room_wake']['writes_allowed'])
        guard = feature_smoke.config_keys(MOD_CONFIG.read_text())
        self.assertFalse(set(plan['config_keys']) - guard, set(plan['config_keys']) - guard)
        # Independent of synchronized New Game & titleflow_smoke.py: never uses titleflow, titleload, privateroom, roomexit, or shot.
        cmds = ' | '.join(plan['commands'])
        for forbidden in ('titleflow', 'titleload', 'privateroom', "'roomexit'", "'shot'"):
            self.assertNotIn(forbidden, cmds)
        cfg = ' '.join(plan['configuration'])
        self.assertNotIn('title_flow=', cfg)       # the mod's default: off without story_shared
        self.assertNotIn('story_shared=', cfg)
        self.assertIn('auto_continue=False', cfg)

    def test_invalid_settings_fail_closed_before_live(self):
        for bad_env in (
            {'TITLEBOOT_PARTS': 'bogus'},
            {'TITLEBOOT_PARTS': ''},
            {'TITLEBOOT_SAVE_S0': 'quicksave0'},                  # not a known pinned checkpoint
            {'TITLEBOOT_SAVE_S0': 'autosave6', 'TITLEBOOT_SAVE_S1': 'autosave6'},   # not distinct
            {'TITLEBOOT_SAVE_S1': 'manualsave0', 'TITLEBOOT_PARTS': 'room_wake'},   # no proven terminal room entry
            {'TITLEBOOT_BASELINE': 'full --only autosave6'},      # missing manualsave0
            {'TITLEBOOT_BASELINE': 'full --only manualsave99'},   # slot > 22
            {'TITLEBOOT_ROOM_ID': '-1'},
            {'TITLEBOOT_ROOM_ID': '0x1000000'},
            {'TITLEBOOT_ROOM_ID': 'notanumber'},
            {'TITLEBOOT_ROOM_ENTRY': 'left'},
            {'TITLEBOOT_ROOM_SUB': '9'},
            {'TITLEBOOT_WAKE_SECONDS': '1'},
        ):
            with self.subTest(bad_env=bad_env):
                with self.assertRaises(ValueError):
                    tb.settings(offline_env(bad_env))


class PureParsersAndJudges(unittest.TestCase):
    def test_pinned_save_spec_uses_rtti_enum_and_rejects_continue(self):
        self.assertEqual(tb.pinned_save_spec('manualsave0')['auto_load'], '1 0')
        self.assertEqual(tb.pinned_save_spec('quicksave2')['auto_load'], '2 2')
        self.assertEqual(tb.pinned_save_spec('autosave6')['auto_load'], '4 6')
        for bad in ('', 'continue', '15 255', 'autosave23', 'manualsave-1', 'save0'):
            with self.assertRaises(ValueError):
                tb.pinned_save_spec(bad)

    def test_place_judge_verifies_pinned_place_and_distinguishes_other_save(self):
        ok = tb.judge_place((1052.5, 411.0, 144.0), PLACE_MANUAL0, other=PLACE_AUTO6)
        self.assertTrue(ok['ok'] and ok['near'] and ok['level'] and ok['distinguished'])
        # Mutant: Continue loaded autosave6 instead of manualsave0
        wrong = tb.judge_place(PLACE_AUTO6, PLACE_MANUAL0, other=PLACE_AUTO6)
        self.assertFalse(wrong['ok'])
        self.assertFalse(wrong['near'])
        self.assertFalse(wrong['distinguished'])
        # Mutant: hanging 80 m above ground
        lifted = tb.judge_place((1052.25, 410.97, 223.63), PLACE_MANUAL0, other=PLACE_AUTO6)
        self.assertFalse(lifted['ok'])
        self.assertFalse(lifted['level'])

    def test_logo_skip_judge_compares_when_observable_and_skips_when_not(self):
        # state=1 is the observed first receipt when the game's first update ran before the slot was patched; state=0 is
        # the page-on receipt when it was patched in time. Both are the same pre-logo step (next 1).
        on_ok = (f'TITLE boot-logo skip installed\n{SPLASH_UI}\n'
                 f'TITLE boot-logo skip result skipped state=1 next=1 dialog=0 tag=1 menu=1\n{TITLE_UI}\n{WORLD_UI}\n')
        on_page_on = (f'TITLE boot-logo skip installed\n{SPLASH_UI}\n'
                      f'TITLE boot-logo skip result skipped state=0 next=1 dialog=0 tag=1 menu=1\n'
                      f'{TITLE_UI}\n{WORLD_UI}\n')
        off_obs = f'{SPLASH_UI}\n{TITLE_UI}\n{WORLD_UI}\n'
        off_no_obs = f'{TITLE_UI}\n{WORLD_UI}\n'

        passed = tb.judge_logo_skip(on_ok, off_obs)
        self.assertEqual(passed['verdict'], 'passed')
        self.assertTrue(passed['ui_observable'] and passed['ui_compared'] and passed['native_skip_applied'])
        self.assertEqual(tb.judge_logo_skip(on_page_on, off_obs)['verdict'], 'passed')

        # Focused guards: a dialog state, a non-page-on next, an open dialog, or an uninitialized finish widget can never
        # be the skip receipt, even when the action says skipped.
        for label, receipt in (
            ('dialog_state', 'skipped state=2 next=1 dialog=0 tag=1 menu=1'),
            ('logo_state', 'skipped state=3 next=1 dialog=0 tag=1 menu=1'),
            ('non_page_on_next', 'skipped state=1 next=2 dialog=0 tag=1 menu=1'),
            ('dialog_open', 'skipped state=1 next=1 dialog=1 tag=1 menu=1'),
            ('no_tag', 'skipped state=1 next=1 dialog=0 tag=0 menu=1'),
            ('no_menu', 'skipped state=1 next=1 dialog=0 tag=1 menu=0'),
        ):
            with self.subTest(guard=label):
                judged = tb.judge_logo_skip(
                    f'TITLE boot-logo skip installed\nTITLE boot-logo skip result {receipt}\n', off_obs)
                self.assertFalse(judged['native_skip_applied'], label)
                self.assertEqual(judged['verdict'], 'failed', label)

        # An installed hook without a completion receipt cannot prove a skip.
        failed = tb.judge_logo_skip(f'TITLE boot-logo skip installed\n{SPLASH_UI}\n{TITLE_UI}\n', off_obs)
        self.assertEqual(failed['verdict'], 'failed')
        self.assertFalse(failed['native_skip_applied'])

        # Apply-off did not observe SplashScreenMenu page=9: skip UI comparison, never guess
        skipped = tb.judge_logo_skip(on_ok, off_no_obs)
        self.assertEqual(skipped['verdict'], 'skipped')
        self.assertFalse(skipped['ui_observable'])
        self.assertFalse(skipped['ui_compared'])
        self.assertIn('SplashScreenMenu', skipped['skip_reason'])

    def test_roomexit_state_parser_and_fail_closed_room_wake_gate(self):
        good = tb.parse_roomexit_state('\n'.join(roomexit_state_lines(fac_id=0x4d, fac_found=True)))
        self.assertTrue(good['readable'])
        self.assertTrue(good['flow']['bit25_room'])
        self.assertEqual(good['facility']['id'], 0x4d)
        self.assertTrue(good['facility']['recorded'] and good['facility']['found'])
        self.assertEqual(good['facility']['area'], 112)
        self.assertIsNotNone(good['room_record'])
        self.assertTrue(good['room_record']['found'])
        self.assertFalse(good['room_record']['wake_bit'])
        self.assertTrue(good['room_record']['mode1_active'])
        self.assertTrue(good['room_record']['id_matches'])
        self.assertEqual(good['room_record']['object_id'], 0x4d)

        # Unset pinned room ID: stops before writes and names the observed facility id
        allowed, code, why = tb.room_wake_gate(None, True, True, good)
        self.assertFalse(allowed)
        self.assertEqual(code, 'missing_pinned_room_id')
        self.assertIn('TITLEBOOT_ROOM_ID=77', why)

        # Mismatched pinned room ID: stops before writes
        allowed, code, _ = tb.room_wake_gate(999, True, True, good)
        self.assertFalse(allowed)
        self.assertEqual(code, 'pinned_room_id_mismatch')

        # Facility not in construction list: stops before writes
        not_found = tb.parse_roomexit_state('\n'.join(roomexit_state_lines(fac_id=0x4d, fac_found=False)))
        allowed, code, _ = tb.room_wake_gate(0x4d, True, True, not_found)
        self.assertFalse(allowed)
        self.assertEqual(code, 'facility_not_in_constructions')

        # Facility not recorded (0xffffffff): stops before writes
        no_rec = tb.parse_roomexit_state('\n'.join(roomexit_state_lines(fac_recorded=False)))
        allowed, code, _ = tb.room_wake_gate(0x4d, True, True, no_rec)
        self.assertFalse(allowed)
        self.assertEqual(code, 'no_room_facility_recorded')

        # Not settled twice: stops before writes
        allowed, code, _ = tb.room_wake_gate(0x4d, True, False, good)
        self.assertFalse(allowed)
        self.assertEqual(code, 'room_not_settled')

        # The exact wake record is required: no observer line, or the exact 0x2c57350 lookup missed.
        no_record = tb.parse_roomexit_state('\n'.join(roomexit_state_lines(record=False)))
        allowed, code, _ = tb.room_wake_gate(0x4d, True, True, no_record)
        self.assertFalse(allowed)
        self.assertEqual(code, 'room_record_unreadable')
        record_missing = tb.parse_roomexit_state('\n'.join(roomexit_state_lines(fac_id=0x4d, record_found=False)))
        allowed, code, _ = tb.room_wake_gate(0x4d, True, True, record_missing)
        self.assertFalse(allowed)
        self.assertEqual(code, 'room_record_not_found')
        wrong_object = '\n'.join(roomexit_state_lines()).replace('(id 0x4d)', '(id 0x4e)')
        allowed, code, _ = tb.room_wake_gate(0x4d, True, True, tb.parse_roomexit_state(wrong_object))
        self.assertFalse(allowed)
        self.assertEqual(code, 'room_record_id_mismatch')
        unreadable_object = wrong_object.replace(' (id 0x4e)', '')
        allowed, code, _ = tb.room_wake_gate(0x4d, True, True, tb.parse_roomexit_state(unreadable_object))
        self.assertFalse(allowed)
        self.assertEqual(code, 'room_object_id_unreadable')
        unwakeable = '\n'.join(roomexit_state_lines()).replace('wake bit 0', 'wake bit ?')
        allowed, code, _ = tb.room_wake_gate(0x4d, True, True, tb.parse_roomexit_state(unwakeable))
        self.assertFalse(allowed)
        self.assertEqual(code, 'room_record_wake_unreadable')

        # Already awake AND already in the active room mode: 0x33ca730/0x3411c30 would be idempotent, never a wake.
        already = tb.parse_roomexit_state('\n'.join(roomexit_state_lines(wake_bit=True, mode1_active=True)))
        allowed, code, why = tb.room_wake_gate(0x4d, True, True, already)
        self.assertFalse(allowed)
        self.assertEqual(code, 'already_awake_and_active')
        self.assertIn('Correct prerequisite', why)
        self.assertIn('idempotent', why)
        unknown_mode = dict(already, room_record=dict(already['room_record'], mode1_active=None))
        allowed, code, _ = tb.room_wake_gate(0x4d, True, True, unknown_mode)
        self.assertFalse(allowed)
        self.assertEqual(code, 'room_mode_unreadable')
        # The two real prerequisites: a clear wake bit with the room active, and an inactive mode with the bit set.
        clear_bit = tb.parse_roomexit_state('\n'.join(roomexit_state_lines(wake_bit=False, mode1_active=True)))
        self.assertEqual(tb.room_wake_gate(0x4d, True, True, clear_bit), (True, 'ready', ''))
        mode_inactive = tb.parse_roomexit_state('\n'.join(roomexit_state_lines(wake_bit=True, mode1_active=False)))
        self.assertEqual(tb.room_wake_gate(0x4d, True, True, mode_inactive), (True, 'ready', ''))

        # All prerequisites satisfied: allowed
        allowed, code, _ = tb.room_wake_gate(0x4d, True, True, good)
        self.assertTrue(allowed)
        self.assertEqual(code, 'ready')

    def test_room_wake_evidence_rejects_noop_and_accepts_world_or_flow_transition(self):
        before = tb.parse_roomexit_state('\n'.join(roomexit_state_lines(bit25=True, listener_state=1)))
        after_world = tb.parse_roomexit_state('\n'.join(roomexit_state_lines(bit25=False, listener_state=2, wake_bit=True)))
        after_flow = tb.parse_roomexit_state('\n'.join(roomexit_state_lines(bit25=True, listener_state=2, listener_pending=2,
                                                                         wake_bit=True)))
        receipt = tb.parse_roomwake_receipt('ROOM roomwake 77: called (from the open world this does not load the room)', 77)

        ev_world = tb.judge_room_wake_evidence(ROOM_SETTLED_UI, WORLD_UI, before, after_world, receipt)
        self.assertTrue(ev_world['ok'] and ev_world['reached_world'] and ev_world['room_bit_cleared'])
        self.assertTrue(ev_world['wake_bit_set'] and ev_world['wake_side_effect'])

        ev_flow = tb.judge_room_wake_evidence(ROOM_SETTLED_UI, ROOM_WAKE_FLOW_UI, before, after_flow, receipt)
        self.assertTrue(ev_flow['ok'] and ev_flow['left_settled_room'] and ev_flow['listener_changed'])

        # The exact wake bit 0 -> 1 is a real side effect even while the UI still shows the settled room.
        after_bit = tb.parse_roomexit_state('\n'.join(roomexit_state_lines(wake_bit=True, mode1_active=True)))
        ev_bit = tb.judge_room_wake_evidence(ROOM_SETTLED_UI, ROOM_SETTLED_UI, before, after_bit, receipt)
        self.assertTrue(ev_bit['ok'] and ev_bit['wake_bit_set'] and ev_bit['wake_side_effect'])
        self.assertFalse(ev_bit['left_settled_room'])

        # Mode 1 inactive -> active is the other real side effect (the flow start 0x3411c30 ran).
        before_idle = tb.parse_roomexit_state('\n'.join(roomexit_state_lines(wake_bit=True, mode1_active=False)))
        after_started = tb.parse_roomexit_state('\n'.join(roomexit_state_lines(wake_bit=True, mode1_active=True)))
        ev_mode = tb.judge_room_wake_evidence(ROOM_SETTLED_UI, ROOM_SETTLED_UI, before_idle, after_started, receipt)
        self.assertTrue(ev_mode['ok'] and ev_mode['mode_started'] and ev_mode['wake_side_effect'])

        unrelated = dict(after_world, room_record=dict(after_world['room_record'], object=0x123456))
        self.assertFalse(tb.judge_room_wake_evidence(ROOM_SETTLED_UI, WORLD_UI, before, unrelated, receipt)['ok'])
        replaced_mode = dict(after_started, room_record=dict(after_started['room_record'], mode=0x123456))
        self.assertFalse(tb.judge_room_wake_evidence(ROOM_SETTLED_UI, ROOM_SETTLED_UI, before_idle, replaced_mode, receipt)['ok'])
        unrelated_flow = dict(after_world, room_record=before['room_record'])
        self.assertFalse(tb.judge_room_wake_evidence(ROOM_SETTLED_UI, WORLD_UI, before, unrelated_flow, receipt)['ok'])

        # Mutant: no-op call leaves settled room, wake bit and flow unchanged -> MUST FAIL, and is idempotent.
        ev_noop = tb.judge_room_wake_evidence(ROOM_SETTLED_UI, ROOM_SETTLED_UI, before, before, receipt)
        self.assertFalse(ev_noop['ok'])
        self.assertFalse(ev_noop['wake_evidence'])
        self.assertFalse(ev_noop['wake_side_effect'])
        already = tb.parse_roomexit_state('\n'.join(roomexit_state_lines(wake_bit=True, mode1_active=True)))
        ev_already = tb.judge_room_wake_evidence(ROOM_SETTLED_UI, ROOM_SETTLED_UI, already, already, receipt)
        self.assertFalse(ev_already['ok'])
        self.assertTrue(ev_already['idempotent_already_awake'])

    def test_disposable_checkpoint_integrity_preflight(self):
        import dsresign
        import struct

        def write_cp(folder, when, damage=0):
            uid = 'steam_76561190000000000'
            plain = bytearray(
                struct.pack('<II', dsresign.MAGIC, 0x1234abcd)
                + struct.pack('<I', len(uid)) + uid.encode()
                + bytes.fromhex('0c0607ffff00') * 200
            )[:12 + len(uid) + 1002]
            for i in range(damage):
                plain[-1 - i] ^= 0x5a
            dsresign.xor(plain)
            meta = f'[Slot]\r\nTitle = x\r\nModificationTime = {when}\r\n'.encode()
            Path(folder).mkdir(parents=True)
            (Path(folder) / 'checkpoint.dat').write_bytes(
                dsresign.join((meta, [len(meta), 0, len(plain)]), plain)
            )

        with tempfile.TemporaryDirectory() as tmp:
            write_cp(Path(tmp) / 'manualsave0', 100, damage=0)
            write_cp(Path(tmp) / 'autosave6', 200, damage=6)
            res = tb.check_disposable_checkpoints(tmp, ('manualsave0', 'autosave6'))
            self.assertTrue(res['manualsave0']['loadable'])
            self.assertFalse(res['autosave6']['loadable'])
            # Preflight inside run_smoke refuses the corrupted checkpoint BEFORE launching any copy
            w = titleboot_world()
            report, code = run_smoke('titleboot', w, env={'TITLEBOOT_SAVE_CHECK': '1', 'TITLEBOOT_BASELINE_DIR': tmp})
            self.assertEqual(code, 1)
            self.assertIs(report.get('checkpoint_loadable_autosave6'), False)
            self.assertEqual([c for c in w.calls if c[0] == 'ds' and c[2] == ('launch',)], [])


class FakeScenariosAndMutants(unittest.TestCase):
    def roomwake_calls(self, world):
        return [c for c in world.calls if c[0] == 'ds' and 'roomwake' in ' '.join(str(x) for x in c[2])]

    def test_default_without_pinned_room_id_verifies_named_save_and_logo_skip_and_stops_before_roomwake_writes(self):
        w = titleboot_world()
        report, code = run_smoke('titleboot', w, env={'TITLEBOOT_SAVE_CHECK': '0'})
        self.assertEqual(code, 0, report.get('error') or {k: v for k, v in report.items() if v is False})
        self.assertTrue(report['pass'])
        self.assertEqual([c[1] for c in w.calls if c[0] == 'ds' and c[2] == ('launch',)], [1, 0])
        # Documented skip for unpinned room ID -> live_verified stays False, ZERO roomwake writes
        self.assertEqual(report['outcome'], 'skipped')
        self.assertFalse(report['live_verified'])
        self.assertFalse(report['room_wake']['writes_performed'])
        self.assertEqual(report['room_wake']['gate']['code'], 'missing_pinned_room_id')
        self.assertIn('TITLEBOOT_ROOM_ID=77', report['room_wake']['missing_prerequisite'])
        self.assertEqual(self.roomwake_calls(w), [])
        # Named save and logo skip checks all passed
        for key in ('auto_load_spec_s0', 'auto_load_asked_s0', 'auto_load_place_s0', 'auto_load_distinguished_s0',
                    'auto_load_spec_s1', 'auto_load_asked_s1', 'auto_load_place_s1', 'auto_load_distinguished_s1',
                    'skip_logos_installed_s0', 'skip_logos_absent_apply_off_s1',
                    'logo_skip_apply_off_saw_splash', 'logo_skip_native_applied',
                    'room_entry_terminal_opened', 'room_entry_settled', 'alive',
                    'title_flow_default_off_s0', 'title_flow_default_off_s1'):
            self.assertIs(report.get(key), True, key)
        # Never calls titleflow or titleload
        all_ds = ' | '.join(' '.join(str(x) for x in c[2]) for c in w.calls if c[0] == 'ds')
        self.assertNotIn('titleflow', all_ds)
        self.assertNotIn('titleload', all_ds)

    def test_mutant_title_flow_on_by_default_fails(self):
        w = titleboot_world(title_flow_on_s1=True)
        report, code = run_smoke('titleboot', w, env={'TITLEBOOT_SAVE_CHECK': '0'})
        self.assertNotEqual(code, 0)
        self.assertIs(report.get('title_flow_default_off_s1'), False)
        self.assertIs(report.get('title_flow_default_off_s0'), True)

    def test_pinned_matching_room_id_with_world_exit_evidence_passes_and_verifies(self):
        w = titleboot_world(fac_id=0x4d, roomwake_result='world')
        report, code = run_smoke('titleboot', w, env={'TITLEBOOT_SAVE_CHECK': '0', 'TITLEBOOT_ROOM_ID': '77'})
        self.assertEqual(code, 0, report.get('error') or {k: v for k, v in report.items() if v is False})
        self.assertEqual(report['outcome'], 'passed')
        self.assertTrue(report['live_verified'])
        self.assertTrue(report['room_wake']['writes_performed'])
        self.assertTrue(report['room_wake']['verified'])
        self.assertIs(report.get('roomwake_called'), True)
        self.assertIs(report.get('roomwake_actual_wake_or_exit'), True)
        self.assertEqual(len(self.roomwake_calls(w)), 1)
        self.assertEqual(self.roomwake_calls(w)[0][2], ('cmd', 'puppet.cargo', 'roomwake', '77'))

    def test_pinned_matching_room_id_with_flow_transition_passes(self):
        w = titleboot_world(fac_id=0x4d, roomwake_result='flow')
        report, code = run_smoke('titleboot', w, env={'TITLEBOOT_SAVE_CHECK': '0', 'TITLEBOOT_ROOM_ID': '0x4d'})
        self.assertEqual(code, 0, report.get('error'))
        self.assertEqual(report['outcome'], 'passed')
        self.assertTrue(report['live_verified'])
        self.assertTrue(report['room_wake']['evidence']['listener_changed'])

    def test_wake_bit_transition_alone_verifies_without_a_ui_transition(self):
        # The in-room call can only change the record's +0xa8 bit; a 0 -> 1 transition is the real side effect.
        w = titleboot_world(fac_id=0x4d, wake_bit_initial=False, roomwake_result='bit')
        report, code = run_smoke('titleboot', w, env={'TITLEBOOT_SAVE_CHECK': '0', 'TITLEBOOT_ROOM_ID': '77'})
        self.assertEqual(code, 0, report.get('error'))
        self.assertTrue(report['live_verified'])
        self.assertTrue(report['room_wake']['evidence']['wake_bit_set'])
        self.assertFalse(report['room_wake']['evidence']['left_settled_room'])

    def test_already_awake_active_room_is_idempotent_and_stops_before_any_write(self):
        w = titleboot_world(fac_id=0x4d, wake_bit_initial=True, mode1_active_initial=True, roomwake_result='noop')
        report, code = run_smoke('titleboot', w, env={'TITLEBOOT_SAVE_CHECK': '0', 'TITLEBOOT_ROOM_ID': '77'})
        self.assertEqual(code, 0, report.get('error'))
        self.assertEqual(report['outcome'], 'skipped')
        self.assertFalse(report['live_verified'])
        self.assertEqual(report['room_wake']['gate']['code'], 'already_awake_and_active')
        self.assertTrue(report['room_wake']['idempotent_already_awake'])
        self.assertIn('Correct prerequisite', report['room_wake']['missing_prerequisite'])
        self.assertEqual(self.roomwake_calls(w), [])
        self.assertFalse(report['room_wake']['writes_performed'])

    def test_unreadable_exact_room_record_stops_before_any_write(self):
        w = titleboot_world(fac_id=0x4d, record_line=False)
        report, code = run_smoke('titleboot', w, env={'TITLEBOOT_SAVE_CHECK': '0', 'TITLEBOOT_ROOM_ID': '77'})
        self.assertEqual(code, 0, report.get('error'))
        self.assertEqual(report['outcome'], 'skipped')
        self.assertFalse(report['live_verified'])
        self.assertEqual(report['room_wake']['gate']['code'], 'room_record_unreadable')
        self.assertEqual(self.roomwake_calls(w), [])
        self.assertFalse(report['room_wake']['writes_performed'])

    def test_named_save_and_logo_skip_only_with_unobservable_splash_skips_ui_compare(self):
        w = titleboot_world(splash_ui_s1=False)
        report, code = run_smoke('titleboot', w, env={'TITLEBOOT_SAVE_CHECK': '0', 'TITLEBOOT_PARTS': 'named_save,logo_skip'})
        self.assertEqual(code, 0, report.get('error'))
        self.assertEqual(report['outcome'], 'skipped')
        self.assertFalse(report['live_verified'])
        self.assertIn('logo_skip_apply_off_ui_compare', report.get('optional', {}))
        self.assertNotIn('room_wake', report)

    def test_named_save_and_logo_skip_only_with_observable_splash_verifies(self):
        w = titleboot_world(splash_ui_s1=True, splash_ui_s0=False)
        report, code = run_smoke('titleboot', w, env={'TITLEBOOT_SAVE_CHECK': '0', 'TITLEBOOT_PARTS': 'named_save,logo_skip'})
        self.assertEqual(code, 0, report.get('error'))
        self.assertEqual(report['outcome'], 'passed')
        self.assertTrue(report['live_verified'])

    def test_mutants_every_protection_fails(self):
        cases = [
            ('s0_loaded_wrong_save_place', dict(s0_place=PLACE_AUTO6), {}, 'auto_load_place_s0'),
            ('s0_not_asked', dict(s0_asked=False), {}, 'auto_load_asked_s0'),
            ('s0_ignored_spec', dict(s0_ignored=True), {}, 'auto_load_not_ignored_s0'),
            ('s0_wrong_spec_logged', dict(s0_spec=(4, 6)), {}, 'auto_load_spec_s0'),
            ('s0_skip_logos_not_installed', dict(skip_installed_s0=False), {}, 'skip_logos_installed_s0'),
            ('s1_apply_off_unexpectedly_installed', dict(skip_installed_s1=True), {}, 'skip_logos_absent_apply_off_s1'),
            ('s0_apply_on_fell_back_to_native', dict(splash_action_s0='native'), {}, 'logo_skip_native_applied'),
            ('s0_skip_receipt_missing', dict(splash_action_s0=None), {}, 'logo_skip_native_applied'),
            ('s0_apply_on_receipt_dialog_state', dict(splash_state_s0=2), {}, 'logo_skip_native_applied'),
            ('s0_apply_on_receipt_non_page_on_next', dict(splash_next_s0=2), {}, 'logo_skip_native_applied'),
            ('room_terminal_never_opened', dict(terminal_opens=False), {'TITLEBOOT_ROOM_ID': '77'}, 'room_entry_terminal_opened'),
            ('room_never_settled', dict(room_settles=False), {'TITLEBOOT_ROOM_ID': '77'}, 'room_entry_settled'),
            ('pinned_room_id_mismatches_live', dict(fac_id=0x4d), {'TITLEBOOT_ROOM_ID': '999'}, 'roomwake_pinned_id_matches_live'),
            ('roomwake_function_differs', dict(fac_id=0x4d, roomwake_result='differs'), {'TITLEBOOT_ROOM_ID': '77'}, 'roomwake_called'),
            ('roomwake_noop_no_wake_evidence', dict(fac_id=0x4d, roomwake_result='noop'), {'TITLEBOOT_ROOM_ID': '77'}, 'roomwake_actual_wake_or_exit'),
            ('ending_failed', dict(ending_ok=False), {'TITLEBOOT_ROOM_ID': '77'}, 'crash_records_clean'),
        ]
        for label, world_kw, extra_env, expected_false in cases:
            with self.subTest(mutant=label):
                w = titleboot_world(**world_kw)
                env = dict(TITLEBOOT_SAVE_CHECK='0', **extra_env)
                report, code = run_smoke('titleboot', w, env=env)
                self.assertEqual(code, 1, (label, report))
                self.assertIs(report.get(expected_false), False, (label, expected_false, report))
                if label in ('room_terminal_never_opened', 'room_never_settled', 'pinned_room_id_mismatches_live'):
                    # Must stop BEFORE any roomwake write!
                    self.assertEqual(self.roomwake_calls(w), [], label)
                    self.assertFalse(report['room_wake']['writes_performed'], label)

    def test_facility_not_in_constructions_stops_before_writes_even_with_pinned_id(self):
        w = titleboot_world(fac_id=0x4d, fac_found=False)
        report, code = run_smoke('titleboot', w, env={'TITLEBOOT_SAVE_CHECK': '0', 'TITLEBOOT_ROOM_ID': '77'})
        self.assertEqual(code, 0, report.get('error'))
        self.assertEqual(report['outcome'], 'skipped')
        self.assertFalse(report['live_verified'])
        self.assertEqual(report['room_wake']['gate']['code'], 'facility_not_in_constructions')
        self.assertEqual(self.roomwake_calls(w), [])
        self.assertFalse(report['room_wake']['writes_performed'])


if __name__ == '__main__':
    unittest.main()
