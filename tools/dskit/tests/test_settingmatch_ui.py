"""Offline coverage of B10's guarded UI difficulty staging (settingmatch_ui.py and settingmatch_smoke.py).

Two parts, both game-free:

* the pure UI-state parser, positive label matchers, difficulty decoder and dialog classifier, exercised on the mod's
  real ``UI state:`` line format (pipe-separated texts, ``focus=NAME#IDX text="..."``, ``dialog=...``);
* the whole guarded staging path run through bsmoke_fake's fake games, with a pad-driven menu state machine: the happy
  walk on the Cuff Links and Pause routes (with and without a difficulty/apply dialog), and mutants that must fail
  closed as a documented skip naming the exact missing path, or fail the fresh-peer-event check.

The staging plan and switches are also read from the smoke's ``--dry`` plan, which starts no game.

No Windows, no slot, no sleeping: run_smoke replaces group_live.Live and time.sleep.
"""
import contextlib
import json
import os
import subprocess
import sys
import unittest
from pathlib import Path
from unittest import mock

import smoketestenv  # noqa: F401  (a temporary DSKIT_CONFIG, before any kit module)

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import settingmatch_smoke as smoke  # noqa: E402
import settingmatch_ui as sui  # noqa: E402
import titleflow_ui  # noqa: E402

sys.path.insert(0, str(Path(__file__).resolve().parent))
from bsmoke_fake import World, run_smoke  # noqa: E402

SMOKE = KIT / 'settingmatch_smoke.py'

# The mod's real UI state format (mod/ui.h describe()): kind flags=... page=ID:NAME ... world=N item=unknown
# menu=SUBPAGE focus=NAME#IDX text="A|B" dialog=NAME dialogtext="...". Pipe-separated texts are the game's own.
GAMEPLAY = ('UI state: gameplay flags=- next=- page=none phase=0 layers=0/0 world=1 item=unknown '
            'menu=- focus=none dialog=none')
CUFF = ('UI state: menu flags=HandcuffDevice page=0:ui_device_menu_view phase=2 layers=1/0 world=1 item=unknown '
        'menu=Top focus=lst_itm_top_menu#0 text="System|System" dialog=none')
SYSTEM = ('UI state: menu flags=HandcuffDevice page=0:ui_device_menu_view phase=2 layers=1/0 world=1 item=unknown '
          'menu=System focus=lst_item#0 text="Options|Options" dialog=none')
CONFIG = ('UI state: menu flags=HandcuffDevice page=0:ui_device_menu_view phase=2 layers=1/0 world=1 item=unknown '
          'menu=Config focus=lst_item#0 text="Game Settings|Game Settings" dialog=none')
DIFFICULTY = ('UI state: menu flags=HandcuffDevice page=0:ui_device_menu_view phase=2 layers=1/0 world=1 item=unknown '
              'menu=Config focus=lst_item#3 text="Game Difficulty|Normal" dialog=none')
HARD_ROW = ('UI state: menu flags=HandcuffDevice page=0:ui_device_menu_view phase=2 layers=1/0 world=1 item=unknown '
            'menu=Config focus=lst_item#3 text="Game Difficulty|Hard" dialog=none')
VERY_HARD_CHOICE = ('UI state: menu flags=HandcuffDevice page=0:ui_device_menu_view phase=2 layers=2/0 world=1 '
                    'item=unknown menu=Config focus=lst_item#4 text="Very Hard" dialog=none')
OK_DIALOG = ('UI state: menu flags=HandcuffDevice page=0:ui_device_menu_view phase=2 layers=3/4 world=1 item=unknown '
             'menu=Config focus=lst_item_difficulty_ok#0 text="OK" dialog=dlg_difficulty '
             'dialogtext="Apply the difficulty change?|OK|Cancel"')
CANCEL_DIALOG = OK_DIALOG.replace('lst_item_difficulty_ok#0 text="OK"',
                                  'lst_item_difficulty_cancel#1 text="Cancel"')
REFUSAL_DIALOG = OK_DIALOG.replace('Apply the difficulty change?',
                                   'You cannot change difficulty on this checkpoint.')
DESTRUCTIVE_DIALOG = OK_DIALOG.replace('Apply the difficulty change?',
                                       'Return to title and discard changes?')
UNKNOWN_DIALOG = OK_DIALOG.replace('Apply the difficulty change?', 'Proceed?')
PAUSE = ('UI state: paused flags=PauseMenu page=3:ui_in_game_pause_menu_view phase=2 layers=1/0 world=1 '
         'item=unknown menu=- focus=lst_item#0 text="System|System" dialog=none')
TITLE = ('UI state: frontend flags=- next=- page=8:ui_title_menu_view phase=2 layers=0/0 world=0 item=unknown '
         'menu=- focus=itm_continue#0 text="Continue|Continue" dialog=none')
LOADING = ('UI state: loading flags=Loading page=7:ui_loading_screen_menu_view phase=2 layers=4/0 world=0 '
           'item=unknown menu=- focus=none dialog=none')
SAVE_ROW = ('UI state: menu flags=HandcuffDevice page=0:ui_device_menu_view phase=2 layers=1/0 world=1 item=unknown '
            'menu=System focus=lst_item#7 text="Load|Load" dialog=none')
WORLD_SHOWN = 'OTHERS near 1 connected 1 bodies made 1 shown 1'

LABELS = {0: 'Very Easy', 1: 'Easy', 2: 'Normal', 3: 'Hard', 4: 'Very Hard'}


def parse(line):
    return sui.parse_ui(line)


def difficulty_line(value):
    return ('UI state: menu flags=HandcuffDevice page=0:ui_device_menu_view phase=2 layers=1/0 world=1 item=unknown '
            f'menu=Config focus=lst_item#3 text="Game Difficulty|{LABELS[value]}" dialog=none')


class Parser(unittest.TestCase):
    def test_only_ui_state_lines_parse(self):
        self.assertIsNone(parse(''))
        self.assertIsNone(parse('SUBRELAY on: x'))
        ui = parse(GAMEPLAY)
        self.assertTrue(ui.in_gameplay)
        self.assertEqual((ui.kind, ui.page_id, ui.world), ('gameplay', None, True))

    def test_menu_pages_are_identified_by_id_name_and_flag(self):
        self.assertTrue(parse(CUFF).device_menu)
        self.assertTrue(parse(SYSTEM).device_menu)
        self.assertTrue(parse(CONFIG).device_menu)
        self.assertFalse(parse(CUFF).pause_menu)
        self.assertTrue(parse(PAUSE).pause_menu)
        self.assertFalse(parse(PAUSE).device_menu)
        self.assertTrue(parse(TITLE).on_title)
        self.assertTrue(parse(LOADING).loading)
        self.assertFalse(parse(GAMEPLAY).in_settings_shell)

    def test_focus_text_is_split_on_the_games_pipe(self):
        ui = parse(DIFFICULTY)
        self.assertEqual(ui.focus_segments, ('game difficulty', 'normal'))
        self.assertEqual((ui.focus_name, ui.focus_index, ui.menu), ('lst_item', 3, 'Config'))

    def test_positive_label_matchers(self):
        self.assertTrue(sui.is_system_row(parse(CUFF)))
        self.assertFalse(sui.is_system_row(parse(SYSTEM)))       # already inside System
        self.assertTrue(sui.is_options_row(parse(SYSTEM)))
        self.assertFalse(sui.is_options_row(parse(CONFIG)))
        self.assertTrue(sui.is_game_settings_row(parse(CONFIG)))
        self.assertTrue(sui.is_difficulty_row(parse(DIFFICULTY)))
        self.assertTrue(sui.is_difficulty_row(parse(HARD_ROW)))    # the same setting row, displaying Hard
        self.assertFalse(sui.is_difficulty_row(parse(VERY_HARD_CHOICE)))  # a value row in a sub-list
        self.assertFalse(sui.is_system_row(parse(SAVE_ROW)))      # a forbidden row is never a match

    def test_forbidden_rows_are_never_activated(self):
        for line in (SAVE_ROW,
                     SAVE_ROW.replace('Load|Load', 'Return to Title|Return to Title'),
                     SAVE_ROW.replace('Load|Load', 'Quit|Quit')):
            with self.subTest(line=line):
                self.assertTrue(sui.is_forbidden(parse(line)))
                self.assertFalse(sui.is_system_row(parse(line)))
                self.assertFalse(sui.is_options_row(parse(line)))
                self.assertFalse(sui.is_difficulty_row(parse(line)))
        self.assertFalse(sui.is_forbidden(parse(DIFFICULTY)))

    def test_displayed_difficulty_uses_exact_segments(self):
        self.assertEqual(sui.displayed_difficulty(parse(DIFFICULTY)), 2)
        self.assertEqual(sui.displayed_difficulty(parse(HARD_ROW)), 3)
        self.assertEqual(sui.displayed_difficulty(parse(VERY_HARD_CHOICE)), 4)
        self.assertIsNone(sui.displayed_difficulty(parse(GAMEPLAY)))
        # "Very Hard" must not be read as "Hard" (no substring match), and two distinct levels are ambiguous.
        self.assertNotEqual(sui.displayed_difficulty(parse(
            HARD_ROW.replace('Game Difficulty|Hard', 'Game Difficulty|Very Hard'))), 3)
        self.assertIsNone(sui.displayed_difficulty(parse(
            HARD_ROW.replace('Game Difficulty|Hard', 'Game Difficulty|Hard|Very Hard'))))

    def test_difficulty_choice_rows_in_a_sub_list(self):
        self.assertTrue(sui.is_difficulty_choice_row(parse(VERY_HARD_CHOICE)))
        self.assertTrue(sui.is_difficulty_choice_row(parse(VERY_HARD_CHOICE), target=4))
        self.assertFalse(sui.is_difficulty_choice_row(parse(VERY_HARD_CHOICE), target=3))
        self.assertFalse(sui.is_difficulty_choice_row(parse(DIFFICULTY)))   # the setting row is not a choice row

    def test_dialog_classification(self):
        self.assertEqual(sui.dialog_intent(parse(OK_DIALOG)), 'confirm_difficulty')
        self.assertEqual(sui.dialog_intent(parse(REFUSAL_DIALOG)), 'refusal')
        self.assertEqual(sui.dialog_intent(parse(DESTRUCTIVE_DIALOG)), 'destructive')
        self.assertEqual(sui.dialog_intent(parse(UNKNOWN_DIALOG)), 'unknown')
        self.assertEqual(sui.dialog_intent(parse(GAMEPLAY)), 'unknown')

    def test_dialog_button_kind_never_guesses(self):
        self.assertEqual(sui.dialog_button_kind(parse(OK_DIALOG)), 'ok')
        self.assertEqual(sui.dialog_button_kind(parse(CANCEL_DIALOG)), 'cancel')
        ambiguous = OK_DIALOG.replace('text="OK"', 'text="OK Cancel"')
        self.assertEqual(sui.dialog_button_kind(parse(ambiguous)), 'ambiguous')
        message_only = OK_DIALOG.replace('lst_item_difficulty_ok#0 text="OK"',
                                         'lst_item_message#0 text="Apply the difficulty change?"')
        self.assertEqual(sui.dialog_button_kind(parse(message_only)), 'unknown')
        self.assertEqual(sui.dialog_button_kind(parse(GAMEPLAY)), 'unknown')

    def test_default_target_is_adjacent_and_never_the_peer(self):
        self.assertEqual(sui.default_target(2, 2), 3)
        self.assertEqual(sui.default_target(2, 3), 1)
        self.assertEqual(sui.default_target(0, 0), 1)
        self.assertEqual(sui.default_target(4, 4), 3)
        for current in range(5):
            for peer in range(5):
                with self.subTest(current=current, peer=peer):
                    target = sui.default_target(current, peer)
                    self.assertTrue(0 <= target <= 4)
                    self.assertNotEqual(target, current)
                    self.assertNotEqual(target, peer)

    def test_stage_plan_is_label_gated_and_ordered(self):
        plan = sui.stage_plan(0, 'pause', 4)
        self.assertEqual([step['stage'] for step in plan],
                         ['precheck', 'open_menu', 'find_system', 'find_options', 'find_difficulty',
                          'change_difficulty', 'exit_menu', 'verify_native'])
        self.assertIn('PauseMenu', plan[1]['expect'])
        self.assertIn('4 (Very Hard)', plan[5]['expect'])
        cuff = sui.stage_plan(1, 'cuff', None)
        self.assertIn('Cuff Links', cuff[1]['expect'])
        self.assertIn('adjacent valid difficulty', cuff[5]['expect'])


class Switches(unittest.TestCase):
    BASE = {'SETTINGMATCH_MODE': 'different'}

    def test_stage_defaults_off_and_parses_values(self):
        default = smoke.settings(dict(self.BASE))
        self.assertEqual((default['stage'], default['stage_slot'], default['stage_target'], default['stage_route']),
                         ('off', 1, None, 'cuff'))
        staged = smoke.settings({**self.BASE, 'SETTINGMATCH_STAGE': 'ui', 'SETTINGMATCH_STAGE_SLOT': '0',
                                 'SETTINGMATCH_STAGE_TARGET': '4', 'SETTINGMATCH_STAGE_ROUTE': 'pause',
                                 'SETTINGMATCH_STAGE_STEP_S': '8', 'SETTINGMATCH_STAGE_SCAN_MAX': '6'})
        self.assertEqual((staged['stage'], staged['stage_slot'], staged['stage_target'], staged['stage_route']),
                         ('ui', 0, 4, 'pause'))
        self.assertEqual((staged['stage_step_s'], staged['stage_scan_max']), (8.0, 6))

    def test_invalid_stage_switches_are_refused_before_any_action(self):
        for bad in ({'SETTINGMATCH_STAGE': 'on'},
                    {'SETTINGMATCH_STAGE': 'ui', 'SETTINGMATCH_MODE': 'same'},
                    {'SETTINGMATCH_STAGE': 'ui', 'SETTINGMATCH_STAGE_SLOT': '2'},
                    {'SETTINGMATCH_STAGE': 'ui', 'SETTINGMATCH_STAGE_SLOT': 'x'},
                    {'SETTINGMATCH_STAGE': 'ui', 'SETTINGMATCH_STAGE_TARGET': '5'},
                    {'SETTINGMATCH_STAGE': 'ui', 'SETTINGMATCH_STAGE_TARGET': 'normal'},
                    {'SETTINGMATCH_STAGE': 'ui', 'SETTINGMATCH_STAGE_ROUTE': 'blind'},
                    {'SETTINGMATCH_STAGE': 'ui', 'SETTINGMATCH_STAGE_STEP_S': '1'},
                    {'SETTINGMATCH_STAGE': 'ui', 'SETTINGMATCH_STAGE_SCAN_MAX': '2'}):
            with self.subTest(bad=bad):
                with self.assertRaises(ValueError):
                    smoke.settings({**self.BASE, **bad})

    def test_newer_peer_stamp_is_required_after_staging(self):
        view = dict(you=1, events=[dict(kind='setting', key=1, value=3, party=2, name='Visiting Sam',
                                        age=1, own=False, stamp=10)])
        self.assertTrue(smoke.event_admission(view, 'Visiting Sam', 3, 5)['ok'])
        self.assertTrue(smoke.event_admission(view, 'Visiting Sam', 3, 5, min_stamp=9)['ok'])
        for stamp in (10, 11):
            with self.subTest(stamp=stamp):
                row = smoke.event_admission(view, 'Visiting Sam', 3, 5, min_stamp=stamp)
                self.assertFalse(row['ok'])
                self.assertIn('newer', row['why'])
        not_int = dict(view['events'][0], stamp='10')
        self.assertFalse(smoke.event_admission(dict(view, events=[not_int]), 'Visiting Sam', 3, 5, min_stamp=1)['ok'])


def offline_env():
    return {k: v for k, v in os.environ.items()
            if not k.startswith(('COOP_', 'DS_', 'SETTINGMATCH_')) and k not in ('W', 'T', 'EV')}


def dry(**extra):
    env = offline_env(); env.update(extra)
    out = subprocess.run([sys.executable, '-B', str(SMOKE), 'example', '--dry'],
                         env=env, cwd=str(KIT.parent), capture_output=True, text=True, timeout=60)
    return out.returncode, (json.loads(out.stdout) if out.returncode == 0 else out.stderr)


class DryPlan(unittest.TestCase):
    def test_equal_mode_default_drives_no_ui(self):
        code, plan = dry()
        self.assertEqual(code, 0, plan)
        self.assertEqual((plan['mode'], plan['staging']['enabled'], plan['staging']['mode']),
                         ('auto', False, 'off'))
        for step in plan['steps']:
            self.assertNotIn('stage (s', step)
        self.assertFalse(any('UI staging' in finding for finding in plan['findings']))

    def test_staged_plan_is_cold_read_only_and_game_free(self):
        code, plan = dry(SETTINGMATCH_STAGE='ui', SETTINGMATCH_MODE='different', SETTINGMATCH_STAGE_SLOT='0',
                         SETTINGMATCH_STAGE_TARGET='3', SETTINGMATCH_STAGE_ROUTE='pause')
        self.assertEqual(code, 0, plan)
        staging = plan['staging']
        self.assertTrue(staging['enabled'])
        self.assertEqual((staging['mode'], staging['slot'], staging['route'], staging['target']),
                         ('ui', 's0', 'pause', 3))
        self.assertEqual(staging['target_label'], 'Hard')
        self.assertTrue(staging['cold_only'])
        self.assertFalse(staging['raw_writes'])
        self.assertFalse(staging['synthetic_events'])
        self.assertEqual([step['stage'] for step in staging['stages']],
                         ['precheck', 'open_menu', 'find_system', 'find_options', 'find_difficulty',
                          'change_difficulty', 'exit_menu', 'verify_native'])
        self.assertTrue(any(step.startswith('stage (s0, pause, cold only)') for step in plan['steps']))
        self.assertTrue(any('UI staging trace' in finding for finding in plan['findings']))
        dumped = json.dumps(plan)
        for unsafe in ('WriteProcessMemory', 'memwrite', 'nativeSet', '0x2dcf930', 'profile.set', 'synthetic event:'):
            self.assertNotIn(unsafe, dumped)


@contextlib.contextmanager
def clean_settingmatch_env():
    """A test process may inherit SETTINGMATCH_* from a developer shell: remove them while the smoke reads os.environ."""
    saved = {key: os.environ.pop(key) for key in list(os.environ) if key.startswith('SETTINGMATCH_')}
    try:
        yield
    finally:
        os.environ.update(saved)


def run_stage(world, **switches):
    env = {'SETTINGMATCH_STAGE': 'ui', 'SETTINGMATCH_MODE': 'different', 'SETTINGMATCH_SUBTITLE': 'off'}
    env.update(switches)
    with clean_settingmatch_env():
        report, code = run_smoke('settingmatch', world, env=env)
    return report, code


def staging_world(*, route='cuff', open_menu=True, system=True, options=True, game_settings=True, labels=True,
                  dialog=None, native_change=True, refresh_peer=True, source='profile'):
    """A fake two-copy run with a pad-driven Cuff Links/Pause settings walk.

    Mutants switch one reaction off or break it; the smoke must then skip with the named kind (or fail the fresh
    peer-event check). The native difficulty and source are read by settingmatch_read.py, never written.
    """
    w = World()
    w.ui_state = GAMEPLAY
    w.ui_states[0] = GAMEPLAY
    w.ui_states[1] = GAMEPLAY
    state = {'difficulty': {0: 2, 1: 2}, 'staged': False, 'warned': False}

    def launch(w, slot, args):
        w.log(slot, WORLD_SHOWN)
        return ''

    def wait(w, slot, args):
        return 'AUTO in game'

    def read(w, slot, args):
        return dict(difficulty=state['difficulty'][slot], source=source, why='',
                    forced=dict(on=1 if source == 'forced' else 0,
                                value=state['difficulty'][slot] if source == 'forced' else None),
                    profile=dict(byte=state['difficulty'][slot]))

    def apply(w, value):
        state['difficulty'][1] = value
        if not state['staged']:
            state['staged'] = True
            w.log(0, f'SETTINGS setting 1 differs in the group (here 2): Visiting Sam={value} '
                     '(a warning only: nobody is refused)')
            w.log(1, f'SETTINGS setting 1 differs in the group (here {value}): Host Sam=2 '
                     '(a warning only: nobody is refused)')

    def pad(w, slot, args):
        text, cur = ' '.join(args), w.ui_states[1]
        if slot != 1:
            return ''
        if 'key TAB' in text and route == 'cuff':
            if open_menu:
                w.ui_states[1] = CUFF
        elif 'tap ESC' in text:
            if route == 'pause' and cur == GAMEPLAY:
                if open_menu:
                    w.ui_states[1] = PAUSE
            elif cur in (CUFF, SYSTEM, CONFIG, DIFFICULTY, HARD_ROW):
                w.ui_states[1] = GAMEPLAY
        elif 'tap ENTER' in text:
            if cur in (CUFF, PAUSE):
                if system:
                    w.ui_states[1] = SYSTEM
            elif cur == SYSTEM:
                if options:
                    w.ui_states[1] = CONFIG
            elif cur == CONFIG:
                if game_settings:
                    w.ui_states[1] = DIFFICULTY if labels else CONFIG.replace('Game Settings|Game Settings',
                                                                              'Audio|Audio')
            elif cur in (OK_DIALOG, CANCEL_DIALOG):
                apply(w, state['difficulty'][1] + 1)
                w.ui_states[1] = GAMEPLAY
        elif any(key in text for key in ('tap RIGHT', 'tap LEFT', 'press RIGHT', 'press LEFT')):
            if cur == DIFFICULTY:
                if dialog == 'ok':
                    w.ui_states[1] = OK_DIALOG
                elif dialog == 'cancel':
                    w.ui_states[1] = CANCEL_DIALOG
                elif dialog == 'refusal':
                    w.ui_states[1] = REFUSAL_DIALOG
                elif dialog == 'destructive':
                    w.ui_states[1] = DESTRUCTIVE_DIALOG
                elif dialog == 'unknown':
                    w.ui_states[1] = UNKNOWN_DIALOG
                else:
                    moved = state['difficulty'][1] + (1 if 'RIGHT' in text else -1)
                    w.ui_states[1] = difficulty_line(min(4, max(0, moved)))
                    if native_change:
                        apply(w, min(4, max(0, moved)))
            elif cur == HARD_ROW:
                moved = state['difficulty'][1] + (1 if 'RIGHT' in text else -1)
                w.ui_states[1] = difficulty_line(min(4, max(0, moved)))
                if native_change:
                    apply(w, min(4, max(0, moved)))
            elif cur == CANCEL_DIALOG and 'LEFT' in text:
                w.ui_states[1] = OK_DIALOG
        return ''

    def view(w, body, token):
        slot = 0 if str(token).endswith('0') else 1
        other = 1 - slot
        # The staged copy says a new setting after the change; the peer's announcement must be newer than pre-stage.
        stamp = 11 if (slot == 0 and state['staged'] and refresh_peer) else 10
        event = dict(kind='setting', key=1, value=state['difficulty'][other], party=other + 1,
                     name=('Host Sam', 'Visiting Sam')[other], age=1, own=False, stamp=stamp)
        return {'events': [event], 'on': True, 'orders': True, 'you': slot + 1}

    w.on_ds(r'^launch$', launch)
    w.on_ds(r'^wait AUTO in game', wait)
    w.on_ds(r'^pad ', pad)
    w.reader('settingmatch_read.py', read)
    w.route('GET', r'/coop/events', view)
    return w


class Staging(unittest.TestCase):
    def assert_passed(self, report, code):
        self.assertEqual(code, 0, report.get('error') or {k: v for k, v in report.items() if v is False})
        self.assertEqual(report['outcome'], 'passed')
        self.assertTrue(report['pass'])
        self.assertTrue(report['live_verified'])
        self.assertEqual(report['difficulty'], {0: 2, 1: 3})
        self.assertEqual((report['staging']['changed'], report['staging']['final']), (True, {0: 2, 1: 3}))

    def assert_skipped(self, report, code, kind):
        self.assertEqual(code, 0, report.get('error'))
        self.assertEqual(report['outcome'], 'skipped')
        self.assertFalse(report['live_verified'])
        self.assertTrue(report['pass'])
        self.assertEqual(report['skipped']['kind'], kind)
        self.assertEqual(report['optional']['acceptance_premise']['result'], 'skipped')
        self.assertEqual(report['staging'].get('skip_kind'), kind)

    def test_cuff_walk_changes_one_native_difficulty_and_warns(self):
        report, code = run_stage(staging_world())
        self.assert_passed(report, code)
        self.assertEqual({f's{slot}': report['native_initial'][f's{slot}']['difficulty'] for slot in (0, 1)},
                         {'s0': 2, 's1': 2})
        self.assertEqual(report['setting_warnings']['s0']['here'], 2)
        self.assertEqual(report['setting_warnings']['s1']['here'], 3)
        self.assertIn('Visiting Sam=3', report['setting_warnings']['s0']['line'])
        self.assertIn('Host Sam=2', report['setting_warnings']['s1']['line'])
        self.assertIs(report['server_event_current_s0'], True)
        self.assertEqual(report['server_admission_s0']['event']['value'], 3)
        steps = {step['step']: step for step in report['staging']['steps']}
        self.assertEqual(steps['difficulty_moved_1']['displayed'], 3)
        self.assertIn('returned_to_gameplay', steps)

    def test_pause_walk_reaches_the_same_native_change(self):
        report, code = run_stage(staging_world(route='pause'), SETTINGMATCH_STAGE_ROUTE='pause')
        self.assert_passed(report, code)

    def test_pause_can_use_the_virtual_dpad_on_the_exact_difficulty_row(self):
        report, code = run_stage(staging_world(route='pause'), SETTINGMATCH_STAGE_ROUTE='pause',
                                 SETTINGMATCH_STAGE_HORIZONTAL='dpad')
        self.assert_passed(report, code)
        first_move = next(step for step in report['staging']['steps'] if step['step'] == 'difficulty_right_1_pad')
        self.assertIn('press RIGHT 150', first_move['pad'])

    def test_difficulty_dialog_is_confirmed_only_when_safe(self):
        report, code = run_stage(staging_world(dialog='ok'))
        self.assert_passed(report, code)
        self.assertIn('difficulty_dialog_1_ok_pad', [step['step'] for step in report['staging']['steps']])
        report, code = run_stage(staging_world(dialog='cancel'))
        self.assert_passed(report, code)
        steps = [step['step'] for step in report['staging']['steps']]
        self.assertIn('difficulty_dialog_1_left_1_pad', steps)
        self.assertIn('difficulty_dialog_1_ok_pad', steps)

    def test_ambiguous_or_unexpected_dialogs_fail_closed(self):
        for dialog, kind in (('refusal', 'stage_difficulty_locked'),
                             ('destructive', 'stage_unexpected_dialog'),
                             ('unknown', 'stage_unexpected_dialog')):
            with self.subTest(dialog=dialog):
                self.assert_skipped(*run_stage(staging_world(dialog=dialog)), kind)

    def test_a_missing_menu_label_is_a_documented_skip(self):
        for route, flags, kind in (('cuff', dict(open_menu=False), 'stage_cuff_unavailable'),
                                   ('pause', dict(open_menu=False), 'stage_pause_unavailable'),
                                   ('cuff', dict(system=False), 'stage_system_enter_failed'),
                                   ('cuff', dict(options=False), 'stage_options_enter_failed'),
                                   ('cuff', dict(game_settings=False), 'stage_game_settings_enter_failed'),
                                   ('cuff', dict(labels=False), 'stage_difficulty_label_missing')):
            with self.subTest(route=route, flags=flags):
                env = {'SETTINGMATCH_STAGE_ROUTE': route} if route != 'cuff' else {}
                self.assert_skipped(*run_stage(staging_world(route=route, **flags), **env), kind)

    def test_an_unpersisted_ui_change_is_a_skip_not_a_pass(self):
        self.assert_skipped(*run_stage(staging_world(native_change=False)), 'stage_difficulty_unchanged')

    def test_forced_override_fails_closed_before_input(self):
        report, code = run_stage(staging_world(source='forced'))
        self.assert_skipped(report, code, 'stage_forced_override')

    def test_a_peer_announcement_must_be_newer_than_before_staging(self):
        report, code = run_stage(staging_world(refresh_peer=False))
        self.assertEqual(code, 1)
        self.assertIs(report['server_event_current_s0'], False)
        self.assertIs(report['server_relay_s0'], False)

    def test_equal_mode_default_drives_no_pad_input(self):
        world = staging_world(dialog='ok')
        with clean_settingmatch_env():
            report, code = run_smoke('settingmatch', world,
                                     env={'SETTINGMATCH_MODE': 'same', 'SETTINGMATCH_SUBTITLE': 'off'})
        self.assertEqual(code, 0, report.get('error'))
        self.assertEqual(report['mode'], 'same')
        self.assertNotIn('staging', report)
        # The default (stage off) never opens a menu: the only pad line would come from staging.
        self.assertTrue(world.calls)
        self.assertFalse([call for call in world.calls if call[0] == 'pad'])


# ---------------------------------------------------------------------------------------------------------------
# Opt-in native New Game staging: SETTINGMATCH_STAGE=newgame starts a new game at an exact observed difficulty.
# The fake below follows titleflow_ui's title panel order; a mutant removes or breaks one panel/answer.

TITLE_CONTINUE = ('UI state: unknown flags=unknown page=8:ui_title_menu_view phase=2 layers=5/0 world=0 '
                  'item=unknown menu=- focus=itm_continue#0 text="Continue|Continue" dialog=none')
TITLE_NEWGAME = ('UI state: unknown flags=unknown page=8:ui_title_menu_view phase=2 layers=5/0 world=0 '
                 'item=unknown menu=- focus=itm_new_game#1 text="New Game|New Game" dialog=none')
START_DIALOG_CANCEL = ('UI state: unknown flags=unknown page=8:ui_title_menu_view phase=2 layers=5/0 world=0 '
                       'item=unknown menu=- focus=itm_title_dialog_cancel#1 text="Cancel" '
                       'dialog=dlg_start_new_game dialogtext="Start a new game?|OK|Cancel"')
START_DIALOG_OK = ('UI state: unknown flags=unknown page=8:ui_title_menu_view phase=2 layers=5/0 world=0 '
                   'item=unknown menu=- focus=itm_title_dialog_ok#0 text="OK" '
                   'dialog=dlg_start_new_game dialogtext="Start a new game?|OK|Cancel"')
START_DIALOG_MESSAGE = ('UI state: unknown flags=unknown page=8:ui_title_menu_view phase=2 layers=5/0 world=0 '
                        'item=unknown menu=- focus=itm_title_dialog_message#0 text="Start a new game?" '
                        'dialog=dlg_start_new_game dialogtext="Start a new game?|OK|Cancel"')
NEWGAME_FONT_SIZE = ('UI state: unknown flags=unknown page=8:ui_title_menu_view phase=2 layers=5/0 world=0 '
                     'item=unknown menu=- focus=itm_font_size_normal#0 text="Normal" dialog=none')
START_DIALOG_OTHER = ('UI state: unknown flags=unknown page=8:ui_title_menu_view phase=2 layers=5/0 world=0 '
                      'item=unknown menu=- focus=itm_other_dialog_ok#0 text="OK" '
                      'dialog=dlg_other dialogtext="Proceed?|OK|Cancel"')
CONFIRM_DIALOG_OTHER = ('UI state: unknown flags=unknown page=8:ui_title_menu_view phase=2 layers=5/0 world=0 '
                        'item=unknown menu=- focus=itm_difficulty_dialog_ok#0 text="OK" '
                        'dialog=dlg_other dialogtext="Proceed?|OK|Cancel"')


def newgame_difficulty(value, exact=True):
    label = LABELS[value]
    name = 'itm_difficulty_' + label.lower().replace(' ', '_')
    return ('UI state: unknown flags=unknown page=8:ui_title_menu_view phase=2 layers=5/0 world=0 '
            f'item=unknown menu=- focus={name}#{value} text="{label if exact else "Item " + str(value + 1)}" '
            'dialog=none')


def newgame_confirm(ok, label='Normal'):
    focus = ('itm_difficulty_dialog_ok#0 text="OK"' if ok
             else 'itm_difficulty_dialog_cancel#1 text="Cancel"')
    return ('UI state: unknown flags=unknown page=8:ui_title_menu_view phase=2 layers=5/0 world=0 '
            f'item=unknown menu=- focus={focus} dialog=dlg_difficulty_confirm '
            f'dialogtext="Start on {label}?|OK|Cancel"')


NEWGAME_CHECKS = [
    'title_ui_s0', 'title_ui_s1', 'in_world_s0', 'in_world_s1', 'world_ui_s0', 'world_ui_s1',
    'stage_newgame_pad_ok', 'stage_newgame_world_s0', 'stage_newgame_world_s1',
    'stage_newgame_difficulty_s0', 'stage_newgame_difficulty_s1',
    'stage_newgame_profile_source_s0', 'stage_newgame_profile_source_s1',
    'difficulty_values_differ', 'warnings_both_ways',
    'warning_s0_names_peer', 'warning_s1_names_peer', 'warning_s0_here_is_own', 'warning_s1_here_is_own',
    'warning_s0_exact_suffix', 'warning_s1_exact_suffix',
    'warning_s0_does_not_name_self', 'warning_s1_does_not_name_self',
    'server_relay_s0', 'server_relay_s1', 'server_token_authenticated_s0', 'server_token_authenticated_s1',
    'server_peer_not_own_s0', 'server_peer_not_own_s1', 'server_event_fresh_s0', 'server_event_fresh_s1',
    'difficulty_unchanged_s0', 'difficulty_unchanged_s1',
    'difficulty_source_unchanged_s0', 'difficulty_source_unchanged_s1',
    'no_feature_refusal_s0', 'no_feature_refusal_s1', 'alive',
]


def newgame_world(*, exact=True, move='ok', applied=True, world=True, start_dialog=True,
                  dialog_focus='cancel', font_size=True, source='profile', warn=True, relay=True,
                  title_slots=(0, 1), wrap=False, axis='vertical', start_dialog_kind='new',
                  confirm_dialog_kind='difficulty'):
    """A fake two-copy title/New Game walk. The difficulty is written by the fake native accept, never by the smoke."""
    w = World()
    stage = {slot: 'title' for slot in (0, 1)}
    option = {0: 2, 1: 2}
    accepted = {0: False, 1: False}
    difficulty = {0: 2, 1: 2}
    warned = {'done': False}

    def put(slot):
        state = stage[slot]
        if state == 'title':
            w.ui_states[slot] = TITLE_CONTINUE
        elif state == 'row':
            w.ui_states[slot] = TITLE_NEWGAME
        elif state == 'start_cancel':
            if start_dialog_kind == 'other':
                w.ui_states[slot] = START_DIALOG_OTHER
            else:
                w.ui_states[slot] = START_DIALOG_MESSAGE if dialog_focus == 'unknown' else START_DIALOG_CANCEL
        elif state == 'start_ok':
            w.ui_states[slot] = START_DIALOG_OK if start_dialog_kind == 'new' else START_DIALOG_OTHER
        elif state == 'difficulty':
            w.ui_states[slot] = newgame_difficulty(option[slot], exact)
        elif state == 'confirm_cancel':
            w.ui_states[slot] = (CONFIRM_DIALOG_OTHER if confirm_dialog_kind != 'difficulty'
                                 else newgame_confirm(False, LABELS[option[slot]]))
        elif state == 'confirm_ok':
            w.ui_states[slot] = (CONFIRM_DIALOG_OTHER if confirm_dialog_kind != 'difficulty'
                                 else newgame_confirm(True, LABELS[option[slot]]))
        elif state == 'fontsize':
            w.ui_states[slot] = NEWGAME_FONT_SIZE
        elif state == 'loading':
            w.ui_states[slot] = LOADING
        elif state == 'world':
            w.ui_states[slot] = GAMEPLAY

    for slot in (0, 1):
        if slot not in title_slots:
            stage[slot] = 'world'
            w.ui_states[slot] = GAMEPLAY
        else:
            put(slot)

    def settle():
        if warned['done'] or not all(accepted.values()) or not all(stage[s] == 'world' for s in (0, 1)):
            return
        warned['done'] = True
        if warn and difficulty[0] != difficulty[1]:
            for slot in (0, 1):
                other = 1 - slot
                w.log(slot, f'SETTINGS setting 1 differs in the group (here {difficulty[slot]}): '
                            f'{("Host Sam", "Visiting Sam")[other]}={difficulty[other]} '
                            '(a warning only: nobody is refused)')

    def pad(w, slot, args):
        if slot not in title_slots:
            return ''
        text, state = ' '.join(args), stage[slot]
        if 'tap DOWN' in text:
            if state == 'title':
                stage[slot] = 'row'; put(slot)
            elif state == 'difficulty' and move == 'ok' and axis == 'vertical':
                nxt = option[slot] + 1
                if wrap and nxt > 3:
                    nxt = 2
                option[slot] = min(4, nxt); put(slot)
        elif 'tap UP' in text:
            if state == 'difficulty' and move == 'ok' and axis == 'vertical':
                option[slot] = max(0, option[slot] - 1); put(slot)
        elif 'tap RIGHT' in text:
            if state == 'difficulty' and move == 'ok' and axis == 'horizontal':
                nxt = option[slot] + 1
                if wrap and nxt > 3:
                    nxt = 2
                option[slot] = min(4, nxt); put(slot)
        elif 'tap ENTER' in text:
            if state == 'row':
                stage[slot] = 'start_cancel' if start_dialog else 'difficulty'; put(slot)
            elif state == 'start_cancel':
                if dialog_focus == 'ok':
                    stage[slot] = 'difficulty'; put(slot)
                elif dialog_focus != 'unknown':      # ENTER on a focused Cancel closes the dialog
                    stage[slot] = 'row'; put(slot)
            elif state == 'start_ok':
                stage[slot] = 'difficulty'; put(slot)
            elif state == 'difficulty':
                stage[slot] = 'confirm_ok' if dialog_focus == 'ok' else 'confirm_cancel'; put(slot)
            elif state == 'confirm_ok':
                stage[slot] = 'fontsize' if font_size else 'world'
                if stage[slot] == 'world':
                    accepted[slot] = True
                    if applied:
                        difficulty[slot] = option[slot]
                put(slot); settle()
            elif state == 'fontsize':
                accepted[slot] = True
                if applied:
                    difficulty[slot] = option[slot]
                stage[slot] = 'world' if world else 'loading'; put(slot); settle()
        elif 'tap LEFT' in text:
            if state == 'difficulty' and move == 'ok' and axis == 'horizontal':
                option[slot] = max(0, option[slot] - 1); put(slot)
            elif state == 'start_cancel' and dialog_focus != 'unknown':
                stage[slot] = 'start_ok'; put(slot)
            elif state == 'confirm_cancel':
                stage[slot] = 'confirm_ok'; put(slot)
        return ''

    def read(w, slot, args):
        value = difficulty[slot]
        return dict(difficulty=value, source=source, why='',
                    forced=dict(on=1 if source == 'forced' else 0,
                                value=value if source == 'forced' else None),
                    profile=dict(byte=value))

    def view(w, body, token):
        slot = 0 if str(token).endswith('0') else 1
        other = 1 - slot
        events = []
        if relay:
            events.append(dict(kind='setting', key=1, value=difficulty[other], party=other + 1,
                               name=('Host Sam', 'Visiting Sam')[other], age=1, own=False, stamp=10 + slot))
        return {'events': events, 'on': True, 'orders': True, 'you': slot + 1}

    w.on_ds(r'^launch$', lambda w, slot, args: '')
    w.on_ds(r'^pad ', pad)
    w.reader('settingmatch_read.py', read)
    w.route('GET', r'/coop/events', view)
    return w


def run_newgame(world, **switches):
    env = {'SETTINGMATCH_STAGE': 'newgame', 'SETTINGMATCH_MODE': 'different', 'SETTINGMATCH_SUBTITLE': 'off'}
    env.update(switches)
    with clean_settingmatch_env():
        return run_smoke('settingmatch', world, env=env)


class NewGameSwitches(unittest.TestCase):
    def test_newgame_targets_default_to_normal_and_hard(self):
        s = smoke.settings({'SETTINGMATCH_STAGE': 'newgame'})
        self.assertEqual(s['newgame_targets'], {0: 2, 1: 3})
        self.assertEqual(s['baseline'], ['ep1'])
        s = smoke.settings({'SETTINGMATCH_STAGE': 'newgame', 'SETTINGMATCH_NEWGAME_TARGET_S0': '1',
                            'SETTINGMATCH_NEWGAME_TARGET_S1': '4'})
        self.assertEqual(s['newgame_targets'], {0: 1, 1: 4})

    def test_invalid_newgame_targets_are_refused_before_any_action(self):
        for bad in ({'SETTINGMATCH_NEWGAME_TARGET_S0': '3'},
                    {'SETTINGMATCH_NEWGAME_TARGET_S0': '5'},
                    {'SETTINGMATCH_NEWGAME_TARGET_S1': 'x'},
                    {'SETTINGMATCH_MODE': 'same'}):
            with self.subTest(bad=bad):
                with self.assertRaises(ValueError):
                    smoke.settings({'SETTINGMATCH_STAGE': 'newgame', **bad})

    def test_the_two_difficulty_label_tables_agree(self):
        self.assertEqual(titleflow_ui.DIFFICULTY_LABELS, sui.DIFFICULTY_LABELS)


class NewGamePlan(unittest.TestCase):
    def test_newgame_dry_plan_names_the_exact_choices_and_guards(self):
        code, plan = dry(SETTINGMATCH_STAGE='newgame', SETTINGMATCH_MODE='different',
                         SETTINGMATCH_SUBTITLE='off')
        self.assertEqual(code, 0, plan)
        self.assertEqual(plan['baseline'], 'ep1')
        staging = plan['staging']
        self.assertTrue(staging['enabled'])
        self.assertEqual(staging['mode'], 'newgame')
        self.assertEqual(staging['targets'], {'s0': 2, 's1': 3})
        self.assertEqual(staging['target_labels'], {'s0': 'Normal', 's1': 'Hard'})
        self.assertTrue(staging['cold_only'])
        self.assertFalse(staging['raw_writes'])
        self.assertFalse(staging['synthetic_events'])
        self.assertIn('exactly the target label', staging['guard'])
        self.assertEqual(staging['stages'],
                         ['title_continue', 'title_row', 'start_dialog', 'difficulty_choose',
                          'difficulty_confirm', 'text_size', 'native_accept', 'first_run_setup', 'native_read'])
        self.assertTrue(any('own New Game panels' in step for step in plan['steps']))
        self.assertTrue(any('profile difficulty' in step for step in plan['steps']))
        self.assertTrue(any('native New Game trace' in finding for finding in plan['findings']))
        dumped = json.dumps(plan)
        for unsafe in ('WriteProcessMemory', 'memwrite', 'nativeSet', '0x2dcf930', 'profile.set', 'synthetic event:'):
            self.assertNotIn(unsafe, dumped)


class NewGameStaging(unittest.TestCase):
    def assert_passed(self, report, code):
        self.assertEqual(code, 0, report.get('error') or {k: v for k, v in report.items() if v is False})
        self.assertEqual(report['outcome'], 'passed')
        self.assertTrue(report['pass'])
        self.assertTrue(report['live_verified'])
        self.assertEqual(report['difficulty'], {0: 2, 1: 3})
        self.assertEqual((report['staging']['changed'], report['staging']['final']), (True, {0: 2, 1: 3}))

    def assert_skipped(self, report, code, kind):
        self.assertEqual(code, 0, report.get('error'))
        self.assertEqual(report['outcome'], 'skipped')
        self.assertFalse(report['live_verified'])
        self.assertTrue(report['pass'])
        self.assertEqual(report['skipped']['kind'], kind)
        self.assertEqual(report['optional']['acceptance_premise']['result'], 'skipped')
        self.assertEqual(report['staging'].get('skip_kind'), kind)
        self.assertTrue(report['staging'].get('missing'), report['staging'])

    def test_newgame_chooses_normal_and_hard_and_reads_the_native_profile(self):
        report, code = run_newgame(newgame_world())
        self.assert_passed(report, code)
        self.assertEqual(report['staging']['started'],
                         {'s0': {'target': 2, 'label': 'Normal', 'moves': 0},
                          's1': {'target': 3, 'label': 'Hard', 'moves': 1}})
        steps = report['staging']['steps']
        self.assertEqual([r['step'] for r in steps if r['slot'] == 's1' and r['step'].startswith('difficulty_down')],
                         ['difficulty_down_1_pad', 'difficulty_down_1'])
        self.assertFalse([r for r in steps if r['slot'] == 's0' and r['step'].startswith('difficulty_down')])
        selected = {r['slot']: r for r in steps if r['step'] == 'difficulty_selected'}
        self.assertIn('text="Normal"', selected['s0']['ui'])
        self.assertIn('text="Hard"', selected['s1']['ui'])
        self.assertEqual(report['setting_warnings']['s0']['here'], 2)
        self.assertEqual(report['setting_warnings']['s1']['here'], 3)
        self.assertIn('Visiting Sam=3', report['setting_warnings']['s0']['line'])
        self.assertIn('Host Sam=2', report['setting_warnings']['s1']['line'])
        self.assertEqual(report['server_admission_s0']['event']['value'], 3)
        self.assertEqual(report['server_admission_s1']['event']['value'], 2)
        self.assertEqual(report['staging']['reads']['s0']['source'], 'profile')

    def test_a_horizontal_difficulty_list_is_discovered_by_exact_moves(self):
        report, code = run_newgame(newgame_world(axis='horizontal'))
        self.assert_passed(report, code)
        self.assertEqual(report['staging']['axis'], {'s1': 'horizontal'})
        steps = [r['step'] for r in report['staging']['steps'] if r['slot'] == 's1']
        self.assertIn('difficulty_down_1_pad', steps)       # the ordered key is tried first
        self.assertIn('difficulty_right_1_pad', steps)      # then the alternative axis, still exact-label only
        self.assertIn('difficulty_right_1', steps)

    def test_explicit_targets_are_used_and_exact(self):
        report, code = run_newgame(newgame_world(), SETTINGMATCH_NEWGAME_TARGET_S0='1',
                                   SETTINGMATCH_NEWGAME_TARGET_S1='4')
        self.assertEqual(code, 0, report.get('error'))
        self.assertEqual(report['difficulty'], {0: 1, 1: 4})
        self.assertEqual(report['staging']['started']['s0']['label'], 'Easy')
        self.assertEqual(report['staging']['started']['s1']['label'], 'Very Hard')

    def test_an_unpinned_difficulty_layout_is_a_documented_skip_with_no_accept(self):
        report, code = run_newgame(newgame_world(exact=False))
        self.assert_skipped(report, code, 'stage_newgame_difficulty_unpinned')
        self.assertIn('not one exact label', report['staging']['skip_why'])
        steps = [r['step'] for r in report['staging']['steps'] if r['slot'] == 's1']
        self.assertNotIn('difficulty_accept_pad', steps)
        self.assertNotIn('text_size_accept_pad', steps)

    def test_a_difficulty_control_that_does_not_move_is_a_skip(self):
        report, code = run_newgame(newgame_world(move='ignore'))
        self.assert_skipped(report, code, 'stage_newgame_difficulty_unmoved')
        self.assertIn('did not move', report['staging']['skip_why'])

    def test_a_wrapping_difficulty_list_is_a_skip_before_a_wrong_accept(self):
        report, code = run_newgame(newgame_world(wrap=True), SETTINGMATCH_NEWGAME_TARGET_S1='4')
        self.assert_skipped(report, code, 'stage_newgame_difficulty_wrap')
        steps = [r['step'] for r in report['staging']['steps'] if r['slot'] == 's1']
        self.assertNotIn('difficulty_accept_pad', steps)

    def test_a_native_read_that_is_not_the_selected_target_is_a_skip(self):
        report, code = run_newgame(newgame_world(applied=False))
        self.assert_skipped(report, code, 'stage_newgame_difficulty_not_applied')
        self.assertIn('native read is 2', report['staging']['skip_why'])
        self.assertEqual(report['staging']['reads']['s1']['difficulty'], 2)

    def test_a_forced_read_source_after_new_game_is_a_skip(self):
        report, code = run_newgame(newgame_world(source='forced'))
        self.assert_skipped(report, code, 'stage_newgame_forced_override')
        self.assertIn('not the profile byte', report['staging']['skip_why'])

    def test_a_new_game_that_never_reaches_the_world_is_a_skip(self):
        report, code = run_newgame(newgame_world(world=False))
        self.assert_skipped(report, code, 'stage_newgame_world_timeout')

    def test_a_copy_not_on_the_title_sends_no_new_game_input(self):
        world = newgame_world(title_slots=(0,))
        report, code = run_newgame(world)
        self.assert_skipped(report, code, 'stage_newgame_title_unavailable')
        self.assertFalse([call for call in world.calls if call[0] == 'pad'])

    def test_a_dialog_focus_that_is_not_a_button_is_a_skip(self):
        report, code = run_newgame(newgame_world(dialog_focus='unknown'))
        self.assert_skipped(report, code, 'stage_newgame_dialog_unpinned')
        steps = [r['step'] for r in report['staging']['steps'] if r['slot'] == 's0']
        self.assertNotIn('start_dialog_ok_pad', steps)

    def test_an_unrelated_start_dialog_is_a_skip(self):
        report, code = run_newgame(newgame_world(start_dialog_kind='other'))
        self.assert_skipped(report, code, 'stage_newgame_start_dialog_unpinned')
        steps = [r['step'] for r in report['staging']['steps'] if r['slot'] == 's0']
        self.assertNotIn('start_dialog_ok_pad', steps)

    def test_an_unrelated_confirm_dialog_is_a_skip_before_the_native_accept(self):
        report, code = run_newgame(newgame_world(confirm_dialog_kind='other'))
        self.assert_skipped(report, code, 'stage_newgame_confirm_dialog_unpinned')
        steps = [r['step'] for r in report['staging']['steps'] if r['slot'] == 's0']
        self.assertNotIn('difficulty_confirm_ok_pad', steps)
        self.assertNotIn('text_size_accept_pad', steps)

    def test_a_missing_text_size_panel_is_a_skip_before_the_native_accept(self):
        report, code = run_newgame(newgame_world(font_size=False))
        self.assert_skipped(report, code, 'stage_newgame_font_size_panel_missing')
        steps = [r['step'] for r in report['staging']['steps'] if r['slot'] == 's0']
        self.assertNotIn('text_size_accept_pad', steps)


if __name__ == '__main__':
    unittest.main()
