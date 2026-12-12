"""Offline coverage for the shelfmoves smoke (C2): its game-free head (pads, status/post readers, the --dry
preflight), its registration, and the no-save promise. The live scenario itself is not run here: game clients are
not allowed; `dskit smoke shelfmoves TAG` runs it later on the disposable copies."""
import ast
import copy
import json
import os
from pathlib import Path
import subprocess
import struct
import sys
import tempfile
import types
import unittest

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
# The kit reads its settings once, at import: a throw-away config, as the other kit tests do.
import atexit as _atexit, json as _json, shutil as _shutil, tempfile as _tf  # noqa: E402
_HOME = _tf.mkdtemp(prefix='dskit-test-')
_atexit.register(_shutil.rmtree, _HOME, True)
CFG = os.path.join(_HOME, 'dskit.json')
open(CFG, 'w').write(_json.dumps(dict(state=os.path.join(_HOME, 'state'))))
os.environ['DSKIT_CONFIG'] = CFG

import feature_smoke  # noqa: E402
import shelfmoves_read as native_reader  # noqa: E402

SMOKE = KIT / 'shelfmoves_smoke.py'
SOURCE = SMOKE.read_text()


def helpers(source=SOURCE):
    """The smoke's game-free head (everything before its entry() call), run on its own."""
    tree = ast.parse(source)
    stop = next(i for i, n in enumerate(tree.body) if isinstance(n, ast.Expr) and isinstance(n.value, ast.Call)
                and getattr(n.value.func, 'id', '') == 'entry')
    scope = {'__name__': 'shelfmoves_head'}
    exec(compile(ast.Module(tree.body[1:stop], []), str(SMOKE), 'exec'), scope)
    return types.SimpleNamespace(**{k: v for k, v in scope.items() if not k.startswith('__')})


H = helpers()


def offline_env(**extra):
    env = {k: v for k, v in os.environ.items()
           if not k.startswith(('COOP_', 'LAB_', 'DS_')) and k not in ('W', 'T', 'EV')}
    env.update(DSKIT_CONFIG=CFG, **extra)
    return env


def run(*args, **extra):
    cwd = extra.pop('cwd', None)
    return subprocess.run([sys.executable, '-B', str(SMOKE), *args], env=offline_env(**extra), cwd=cwd,
                          capture_output=True, text=True, timeout=30)


class Pads(unittest.TestCase):
    def test_the_locker_pad_is_the_verified_live_sequence(self):
        pad = H.pad_script('SHELFMOVES_LOCKER_PAD', {})
        self.assertEqual(pad.count('tap DOWN'), 6 + 20 + 2)   # terminal page, locker/back list, command row
        self.assertIn(H.CONFIRM, pad)
        self.assertNotIn('key F', ';'.join(pad))              # F opens the terminal separately (never inside the pad)
        self.assertEqual(H.pad_script('SHELFMOVES_POST_PAD', {}), [])   # opt-in: no unverified post stance is assumed

    def test_focus_targets_only_the_requested_locker_cargo_and_action(self):
        menu = 'UI state: menu flags=TerminalOperation page=0:ui_device_menu_view '
        self.assertTrue(H.locker_menu(*H.locker_focus(menu +
            'focus=itm_delivery_first_menu#7 text="Place items into, or remove them from, a private locker.|Privat"')))
        self.assertTrue(H.resin_item(*H.locker_focus(menu +
            'focus=itm_baggage_menu_list_item#14 text="Resins (40)|Resins (40)"')))
        self.assertTrue(H.locker_action(*H.locker_focus(menu +
            'focus=itm_baggage_menu_action_list_item#2 text="Place in Private Locker|61.7"')))
        for row, label in (('itm_baggage_menu_list_item', 'Resins (80)'),
                           ('itm_baggage_menu_action_list_item', 'Attach to Suit')):
            focus = H.locker_focus(menu + f'focus={row}#2 text="{label}"')
            self.assertFalse(H.resin_item(*focus))
            self.assertFalse(H.locker_action(*focus))

    def test_the_environment_overrides_and_empty_disables_a_pad(self):
        self.assertEqual(H.pad_script('SHELFMOVES_LOCKER_PAD', {'SHELFMOVES_LOCKER_PAD': 'tap ESC;wait 100'}),
                         ['tap ESC', 'wait 100'])
        self.assertEqual(H.pad_script('SHELFMOVES_LOCKER_PAD', {'SHELFMOVES_LOCKER_PAD': ''}), [])
        extra = H.plan_extra({'SHELFMOVES_LOCKER_PAD': '', 'SHELFMOVES_POST_PAD': 'tap ENTER'})
        self.assertEqual(extra['prerequisites']['pads'], {'SHELFMOVES_LOCKER_PAD': False, 'SHELFMOVES_POST_PAD': True})

    def test_an_invalid_pad_line_is_refused(self):
        for bad in ('rm -rf /', 'key', 'point 2 0.5 100', 'tap ENTER;rm'):
            with self.subTest(bad=bad), self.assertRaises(SystemExit):
                H.pad_script('SHELFMOVES_LOCKER_PAD', {'SHELFMOVES_LOCKER_PAD': bad})


class Readers(unittest.TestCase):
    def test_shelfmove_status_counts_and_boxes(self):
        c = H.shelf_counts('SHELFMOVE hooked: 3 moves, 2 touched a box, 1 vetoed, 0 unread, private locker 2')
        self.assertTrue(c['hooked'])
        self.assertEqual((c['moves'], c['touched'], c['vetoed'], c['unread']), (3, 2, 1, 0))
        self.assertEqual(c['boxes'], {'private locker': 2})
        c = H.shelf_counts('SHELFMOVE not hooked: 0 moves, 0 touched a box, 0 vetoed, 0 unread')
        self.assertFalse(c['hooked'])
        self.assertEqual((c['moves'], c['touched'], c['vetoed'], c['unread'], c['boxes']), (0, 0, 0, 0, {}))

    def test_post_rows_and_the_end_row(self):
        text = ('WCARGO row=post i=223 construction=4242 slot=20 cid=0x123 handle=0x456 hash=0x7aa35677 family=g cat=7 '
                'loc=2 guid=00000000000000000000000000000000 at=1.2345,-105.741,222.555 d=3.0\n'
                'WCARGO row=post i=224 construction=? slot=? cid=0x124 handle=0x457 hash=0x7aa35677 family=g cat=7 '
                'loc=2 guid=00000000000000000000000000000000 at=-624.0,-105.0,222.0 d=4.0\n'
                'WCARGO row=end posts=2 shown=2 named=1 truncated=0 construction_manager=read radius=800 centre=-622.0,-105.0,222.0\n')
        rows, facts = H.parse_posts(text)
        self.assertEqual(len(rows), 2)
        self.assertEqual((rows[0]['construction'], rows[0]['slot'], rows[0]['hash'], rows[0]['family']), ('4242', '20', '7aa35677', 'g'))
        self.assertEqual(rows[0]['at'], (1.23, -105.74, 222.56))
        self.assertEqual((facts['posts'], facts['shown'], facts['named'], facts['truncated']), (2, 2, 1, 0))
        self.assertEqual(facts['construction_manager'], 'read')

    def test_post_rows_are_projectable_for_the_two_copy_check(self):
        a = ('WCARGO row=post i=1 construction=4242 slot=20 cid=0x1 handle=0x2 hash=0xaa family=g cat=7 loc=2 guid=0 at=1.0,2.0,3.0\n'
             'WCARGO row=end posts=1 shown=1 named=1 truncated=0 construction_manager=read radius=800 centre=0,0,0\n')
        b = a.replace(' i=1 ', ' i=9 ')
        key = lambda r: (r['construction'], r['slot'], r['family'], r['hash'], r['at'])
        self.assertEqual([key(r) for r in H.parse_posts(a)[0]], [key(r) for r in H.parse_posts(b)[0]])
        self.assertNotEqual(H.parse_posts(a)[1]['named'], 2)


class FakeLockerMenu:
    """In-memory fake of the native terminal first page + Private Locker (`menu=Baggage`) UI and pad runner."""
    FIRST_MENU = (
        ('Take on Orders', 1),
        ('Make Delivery', 2),
        ('Claim Materials', 3),
        ('Recycle', 4),
        ('Entrust Cargo for Delivery', 5),
        ('Share Locker', 6),
        ('Place items into, or remove them from, a private locker.|Privat', 7),
        ('Garage', 8),
    )

    def __init__(self, items, *, list_end='confirm', popup_wrap=True, after_select='list',
                 has_locker_menu=True, recycle_index_cap=None, dialog='none', first_menu_dialog='none'):
        # items: list of dicts {label, index, actions, row (default itm_baggage_menu_list_item)}
        self.items = [dict(row='itm_baggage_menu_list_item', **it) for it in items]
        self.list_end = list_end          # 'confirm' | 'wrap' | 'stuck'
        self.popup_wrap = popup_wrap
        self.after_select = after_select  # 'list' | 'confirm' | 'dialog'
        self.first_menu = list(self.FIRST_MENU if has_locker_menu else self.FIRST_MENU[:6])
        self.recycle_index_cap = recycle_index_cap
        self.dialog = dialog
        self.first_menu_dialog = first_menu_dialog
        self.screen = 'first'             # 'first' | 'baggage' | 'popup' | 'confirm'
        self.pos = 0
        self.popup_pos = 0
        self.pad_calls = []
        self.executed = []                # (item_pos, item_index, item_label, action_label)
        self.confirmed = False

    def _item_index(self, pos):
        idx = self.items[pos].get('index', pos)
        if self.recycle_index_cap is not None and idx > self.recycle_index_cap:
            return self.recycle_index_cap
        return idx

    def read_ui(self):
        base = 'UI state: menu flags=TerminalOperation page=0:ui_device_menu_view phase=0 layers=3/0 world=1 item=unknown '
        if self.screen == 'first':
            text, idx = self.first_menu[self.pos]
            return base + f'menu=Delivery focus=itm_delivery_first_menu#{idx} text="{text}" dialog={self.first_menu_dialog}'
        if self.screen == 'confirm':
            return base + f'menu=Baggage focus=item_baggage_menu_list_selector_ok#0 text="Confirm" dialog={self.dialog}'
        if self.screen == 'popup':
            actions = self.items[self.pos]['actions']
            act = actions[self.popup_pos]
            index = self.items[self.pos].get('action_indices', list(range(len(actions))))[self.popup_pos]
            return base + f'menu=Baggage focus=itm_baggage_menu_action_list_item#{index} text="{act}|61.7" dialog={self.dialog}'
        it = self.items[self.pos]
        idx = self._item_index(self.pos)
        label = it['label']
        return base + f'menu=Baggage focus={it["row"]}#{idx} text="{label}|{label}" dialog={self.dialog}'

    def read_baggage(self):
        rows = [dict(index=i, kind=it.get('kind', 2), flags=5, key=it.get('key', '01130000'),
                     page=it.get('page', 1), target=it.get('target', False) and it.get('kind', 2) == 2)
                for i, it in enumerate(self.items)]
        matches = [dict(r, kind=2, target=True) for r, it in zip(rows, self.items) if it.get('target')]
        action = None
        if self.screen == 'popup':
            label = self.items[self.pos]['actions'][self.popup_pos]
            action = dict(code=0x73 if label == 'Place in Private Locker' else 5,
                          disabled=0, index=self.items[self.pos].get('action_indices', list(range(len(self.items[self.pos]['actions']))))[self.popup_pos])
        return dict(target=dict(TRACKED_ON_BACK), focused=self.pos, rows=rows, matches=matches,
                    filters=6, phase=1 if self.screen == 'baggage' else 2,
                    selected=[True] if self.screen == 'popup' else [], action=action)

    def send_pad(self, lines, timeout=10):
        self.pad_calls.append(list(lines))
        for line in lines:
            if line.startswith('wait '):
                continue
            if line == H.CONFIRM:
                if self.screen == 'baggage':
                    self.confirmed = True
                continue
            if line == 'tap X' and self.screen == 'baggage':
                self.items[self.pos].update(kind=2, label='Resins (40)')
            if line == 'tap DOWN':
                if self.screen == 'first':
                    self.pos = (self.pos + 1) % len(self.first_menu)
                elif self.screen == 'baggage':
                    if self.pos + 1 < len(self.items):
                        self.pos += 1
                    elif self.list_end == 'confirm':
                        self.screen = 'confirm'
                    elif self.list_end == 'wrap':
                        self.pos = 0
                elif self.screen == 'popup':
                    actions = self.items[self.pos]['actions']
                    if self.popup_pos + 1 < len(actions):
                        self.popup_pos += 1
                    elif self.popup_wrap:
                        self.popup_pos = 0
            elif line == 'tap UP':
                if self.screen == 'confirm':
                    self.screen = 'baggage'
                    self.pos = len(self.items) - 1
                elif self.screen == 'baggage':
                    if self.pos > 0:
                        self.pos -= 1
                    elif self.list_end == 'wrap':
                        self.pos = len(self.items) - 1
                elif self.screen == 'popup':
                    if self.popup_pos > 0:
                        self.popup_pos -= 1
            elif line == 'tap ENTER':
                if self.screen == 'first':
                    if 'private locker' in self.first_menu[self.pos][0].lower():
                        self.screen = 'baggage'
                        self.pos = 0
                elif self.screen == 'baggage':
                    self.screen = 'popup'
                    self.popup_pos = 0
                elif self.screen == 'popup':
                    it = self.items[self.pos]
                    act = it['actions'][self.popup_pos]
                    self.executed.append((self.pos, self._item_index(self.pos), it['label'], act))
                    if self.after_select == 'confirm':
                        self.screen = 'confirm'
                    elif self.after_select == 'dialog':
                        self.screen = 'baggage'
                        self.dialog = 'dlg_error'
                    else:
                        self.screen = 'baggage'
                elif self.screen == 'confirm':
                    self.confirmed = True
            elif line == 'tap ESC':
                if self.screen == 'popup':
                    self.screen = 'baggage'
        return 'PAD script finished (ok)'


TRACKED_ON_BACK = dict(index=35, handle=0x12345678, item=H.RESINS, loc=2, carrier=1)
LOCKER_ACTIONS_NO_PLACE = ['Attach to Suit', 'Carry by Hand', 'Load onto Truck', 'Offload']
CARRIED_BACK_ACTIONS = ['Attach to Suit', 'Carry by Hand', 'Load onto Truck', 'Place in Private Locker', 'Offload']
TRUCK_ACTIONS = ['Carry on Back', 'Attach to Suit', 'Carry by Hand', 'Place in Private Locker', 'Offload']


def item(label='Resins (40)', *, target=False, index=14, actions=None, **extra):
    return dict(label=label, target=target, index=index, actions=actions or CARRIED_BACK_ACTIONS, **extra)


def stage(fake, helper=H, record=None, count=1, read_baggage=None, **kwargs):
    return helper.stage_private_locker_store(fake.read_ui, fake.send_pad,
        TRACKED_ON_BACK if record is None else record, count,
        read_baggage=read_baggage or fake.read_baggage, **kwargs)


class Staging(unittest.TestCase):
    def test_real_ui_popup_under_veto_does_not_classify_exact_record_as_locker(self):
        # Captured UI: PCC #13 -> Resins #14 -> Ladder #15. Under veto the #14 popup wraps
        # Attach to Suit #0 -> Carry by Hand #1 -> Offload #3 -> Attach to Suit #0. Native linkage is
        # supplied by the fake; those captured UI lines alone cannot establish which record #14 holds.
        fake = FakeLockerMenu([item('PCC (Lv. 2)', index=13),
                               item(target=True, actions=['Attach to Suit', 'Carry by Hand', 'Offload'], action_indices=[0, 1, 3]),
                               item('Ladder', index=15)])
        candidates = []
        result = stage(fake, expect_refusal=True, candidates=candidates)
        self.assertEqual(result, 'SHELFMOVE menu veto observed for exact record')
        self.assertEqual(candidates[0]['record'], TRACKED_ON_BACK['index'])
        self.assertEqual(candidates[0]['actions'], ['attach to suit', 'carry by hand', 'offload'])
        self.assertEqual(fake.executed, [])
        self.assertFalse(fake.confirmed)

    def test_apply_off_stores_the_same_native_row_after_veto_removed(self):
        for wrap in (True, False):
            for after in ('list', 'confirm'):
                with self.subTest(wrap=wrap, after=after):
                    fake = FakeLockerMenu([item(index=14), item(target=True, index=20)],
                                          popup_wrap=wrap, after_select=after)
                    result = stage(fake)
                    self.assertTrue(result.startswith('PAD script finished'), result)
                    self.assertEqual(fake.executed, [(1, 20, 'Resins (40)', 'Place in Private Locker')])
                    self.assertTrue(fake.confirmed)

    def test_same_text_and_actions_never_substitute_for_record_identity(self):
        fake = FakeLockerMenu([item(index=14), item(target=True, index=14)], recycle_index_cap=14)
        result = stage(fake)
        self.assertTrue(result.startswith('PAD script finished'), result)
        self.assertEqual(fake.executed[0][0], 1)

    def test_popup_wrap_ignores_changing_live_weight(self):
        fake = FakeLockerMenu([item(target=True)])
        original = fake.read_ui
        def read_ui():
            return original().replace('|61.7', f'|{len(fake.pad_calls)}.2')
        fake.read_ui = read_ui
        self.assertTrue(stage(fake).startswith('PAD script finished'))

    def test_exact_page_expands_before_record_popup_and_preserves_other_sections(self):
        fake = FakeLockerMenu([item('Locker cargo', index=1),
                               item('', index=36, kind=4, target=True, page=2)])
        result = stage(fake, expand_pad=['tap X'])
        self.assertTrue(result.startswith('PAD script finished'), result)
        self.assertIn(['tap X', 'wait 550'], fake.pad_calls)
        self.assertEqual(fake.executed[0][0], 1)

    def test_missing_expand_binding_fails_before_any_item_move(self):
        fake = FakeLockerMenu([item('', kind=4, target=True, page=2)])
        result = stage(fake)
        self.assertIn('collapsed page', result)
        self.assertEqual(fake.executed, [])
        self.assertFalse(fake.confirmed)

    def test_wrong_section_cannot_be_expanded(self):
        fake = FakeLockerMenu([item('', kind=4, target=True, page=2)])
        def wrong_page():
            data = fake.read_baggage()
            data['matches'][0]['key'] = 'different-slot'
            return data
        self.assertIn('section/page is missing', stage(fake, read_baggage=wrong_page, expand_pad=['tap X']))
        self.assertNotIn(['tap X', 'wait 550'], fake.pad_calls)
        self.assertEqual(fake.executed, [])

    def test_missing_or_reused_native_identity_never_moves_same_text(self):
        for field in ('index', 'handle', 'item', 'loc', 'carrier'):
            with self.subTest(field=field):
                fake = FakeLockerMenu([item(target=True)])
                def reused():
                    data = fake.read_baggage()
                    data['target'][field] += 1
                    return data
                self.assertIn('unreadable', stage(fake, read_baggage=reused))
                self.assertEqual(fake.executed, [])
                self.assertFalse(fake.confirmed)
        fake = FakeLockerMenu([item()])
        self.assertIn('missing or ambiguous', stage(fake))
        self.assertEqual(fake.executed, [])

    def test_popup_selection_and_native_action_must_still_be_exact(self):
        for mutation in ('focus', 'selected', 'code', 'disabled'):
            with self.subTest(mutation=mutation):
                fake = FakeLockerMenu([item(target=True), item('Ladder')])
                def changed():
                    data = fake.read_baggage()
                    if fake.screen == 'popup':
                        if mutation == 'focus':
                            data['focused'] = 1
                        elif mutation == 'selected':
                            data['selected'] = [True, False]
                        else:
                            data['action'][mutation] = 1
                    return data
                result = stage(fake, read_baggage=changed)
                self.assertFalse(result.startswith('PAD script finished'), result)
                self.assertEqual(fake.executed, [])
                self.assertFalse(fake.confirmed)

    def test_absent_action_is_not_a_store_and_present_action_is_not_a_veto(self):
        fake = FakeLockerMenu([item(target=True, actions=LOCKER_ACTIONS_NO_PLACE)])
        self.assertIn('did not offer', stage(fake))
        self.assertFalse(fake.confirmed)
        fake = FakeLockerMenu([item(target=True)])
        self.assertIn('remained available under veto', stage(fake, expect_refusal=True))
        self.assertEqual(fake.executed, [])

    def test_prerequisites_fail_without_pad_input(self):
        for record, count in (({}, 1), (TRACKED_ON_BACK, 2),
                              (dict(TRACKED_ON_BACK, handle=0), 1),
                              (dict(TRACKED_ON_BACK, carrier=7), 1)):
            fake = FakeLockerMenu([item(target=True)])
            result = stage(fake, record=record, count=count)
            self.assertFalse(result.startswith('PAD script finished'))
            self.assertEqual(fake.pad_calls, [])
        fake = FakeLockerMenu([item(target=True)])
        self.assertIn('reader is required', H.stage_private_locker_store(fake.read_ui, fake.send_pad, TRACKED_ON_BACK, 1))
        self.assertEqual(fake.pad_calls, [])

    def test_bounds_dialogs_missing_menu_and_no_progress_fail_closed(self):
        for fake, kwargs in (
            (FakeLockerMenu([item(target=True)], has_locker_menu=False), {}),
            (FakeLockerMenu([item(target=True)], dialog='dlg_notice'), {}),
            (FakeLockerMenu([item('Ladder'), item(target=True)]), dict(max_cargo=0)),
            (FakeLockerMenu([item(target=True)], after_select='dialog'), {}),
        ):
            result = stage(fake, **kwargs)
            self.assertFalse(result.startswith('PAD script finished'), result)
            self.assertFalse(fake.confirmed)
        fake = FakeLockerMenu([item('Ladder'), item(target=True)])
        original = fake.send_pad
        def stuck(lines, timeout=10):
            return original([l for l in lines if l != 'tap DOWN' or fake.screen == 'first'], timeout)
        fake.send_pad = stuck
        self.assertIn('repeated', stage(fake))
        self.assertEqual(fake.executed, [])

    def test_identity_and_action_mutants_are_killed(self):
        # Execute deliberately broken helpers against the rejection scenarios above. Each mutant must make
        # its oracle fail; these are source mutations, not mocks that merely repeat the implementation.
        mutants = {
            'MUTANT_SHELF_HANDLE': ("('index', 'handle', 'item', 'loc', 'carrier')", "('index', 'item', 'loc', 'carrier')", 'handle'),
            'MUTANT_SHELF_POPUP_FOCUS': ("return data['rows'][data['focused']].get('target', False)", 'return True', 'focus'),
            'MUTANT_SHELF_ACTION': ('code=0x73, disabled=0', 'code=1, disabled=0', 'code'),
            'MUTANT_SHELF_DISABLED': ('code=0x73, disabled=0', 'code=0x73, disabled=1', 'disabled'),
            'MUTANT_SHELF_SELECTED': ("data.get('selected') == [True]", "True", 'selected'),
        }
        for name, (old, new, field) in mutants.items():
            with self.subTest(mutant=name):
                self.assertIn(old, SOURCE)
                mutant = helpers(SOURCE.replace(old, new))
                fake = FakeLockerMenu([item(target=True), item('Ladder')])
                def corrupt():
                    data = fake.read_baggage()
                    if field == 'handle':
                        data['target']['handle'] += 1
                    elif fake.screen == 'popup':
                        if field == 'focus':
                            data['focused'] = 1
                        elif field == 'selected':
                            # Only change at the final Store action; popup admission has its own guard.
                            if data['action']['code'] == 0x73:
                                data['selected'] = [True, False]
                        else:
                            data['action'][field] = 1
                    return data
                with self.assertRaises(AssertionError):
                    result = stage(fake, helper=mutant, read_baggage=corrupt)
                    self.assertEqual(fake.executed, [], result)


class PreviewLockerMenu(FakeLockerMenu):
    """Reduced native reads: 37 rows, cargo #14 -> popup #0 -> locker action #3.

    Record index, flags, phase, selection and action values follow the captured reads. Handles, slot
    addresses and group keys are synthetic. Focusing #3 changes carrier/slot before ENTER, with the
    same record, row count and selection. The veto popup omits #3 and leaves the piece on the back.
    """
    tracked = dict(index=122, handle=0x12345678, item=H.RESINS, loc=2, carrier=1,
                   slot90=0x1000, slot_carrier=1, slot_type=1)

    def __init__(self, refuse=False):
        rows = [item('Other cargo', index=i) for i in range(37)]
        rows[14] = item(target=True, actions=LOCKER_ACTIONS_NO_PLACE if refuse else CARRIED_BACK_ACTIONS)
        super().__init__(rows)
        self.snapshots = []

    def send_pad(self, lines, timeout=10):
        previous = self.screen
        result = super().send_pad(lines, timeout)
        if previous == 'first' and self.screen == 'baggage':
            self.pos = 13
        return result

    def read_baggage(self):
        data = super().read_baggage()
        target = dict(self.tracked)
        if data['action'] and self.popup_pos == 0:
            data['action']['code'] = 0x54
        if data['action'] and data['action']['code'] == 0x73:
            target.update(carrier=7, slot90=0x2000, slot_carrier=7, slot_type=0x13)
        flags = 63 if self.screen == 'popup' else 31 if self.pos == 14 else 15
        data.update(mode=0, filters=10, target=target)
        data['rows'][14].update(flags=flags, record=target)
        data['matches'][0].update(flags=flags, record=target)
        self.snapshots.append(copy.deepcopy(data))
        return data


class PreviewStaging(unittest.TestCase):
    def replay(self, helper=H, change=None, early=False, refuse=False):
        fake = PreviewLockerMenu(refuse=refuse)
        def read():
            data = fake.read_baggage()
            if change and (early or (data['action'] and data['action']['code'] == 0x73)):
                change(data)
            return data
        result = stage(fake, helper=helper, record=fake.tracked, read_baggage=read, expect_refusal=refuse)
        return result, fake

    def test_captured_preview_transition_stores_and_confirms_exact_record(self):
        result, fake = self.replay()
        self.assertTrue(result.startswith('PAD script finished'), result)
        before, after = fake.snapshots[-2:]
        self.assertEqual((before['focused'], after['focused'], len(after['rows'])), (14, 14, 37))
        self.assertEqual((before['phase'], after['phase']), (2, 2))
        self.assertEqual(before['selected'], after['selected'])
        self.assertEqual(after['selected'], [True])
        self.assertEqual(before['action'], dict(code=0x54, disabled=0, index=0))
        self.assertEqual(after['action'], dict(code=0x73, disabled=0, index=3))
        self.assertEqual(before['target'], fake.tracked)
        self.assertEqual(after['target'], dict(fake.tracked, carrier=7, slot90=0x2000,
                                               slot_carrier=7, slot_type=0x13))
        self.assertEqual(fake.executed, [(14, 14, 'Resins (40)', 'Place in Private Locker')])
        self.assertTrue(fake.confirmed)

    def test_captured_refusal_still_does_not_execute_or_confirm(self):
        result, fake = self.replay(refuse=True)
        self.assertEqual(result, 'SHELFMOVE menu veto observed for exact record')
        self.assertEqual(fake.snapshots[-1]['target'], fake.tracked)
        self.assertEqual(fake.executed, [])
        self.assertFalse(fake.confirmed)

    def assert_rejected(self, change, helper=H, early=False):
        result, fake = self.replay(helper, change, early)
        self.assertFalse(result.startswith('PAD script finished'), result)
        self.assertEqual(fake.executed, [], result)
        self.assertFalse(fake.confirmed)

    def test_preview_still_requires_same_record_and_private_destination(self):
        for field, wrong in (('index', 123), ('handle', 1), ('item', 1), ('loc', 1),
                             ('carrier', 6), ('slot_type', 0x14), ('slot_carrier', 14), ('slot90', 0)):
            with self.subTest(field=field):
                self.assert_rejected(lambda d: d['target'].update({field: wrong}))

    def test_preview_still_requires_exact_selection_action_and_phase(self):
        for change in (lambda d: d.update(phase=1), lambda d: d.update(selected=[True, False]),
                       lambda d: d.update(focused=13), lambda d: d['action'].update(code=0x74),
                       lambda d: d['action'].update(disabled=1), lambda d: d['action'].update(index=2)):
            with self.subTest(change=change):
                self.assert_rejected(change)

    def test_private_destination_is_not_allowed_before_execution_check(self):
        self.assert_rejected(lambda d: d['target'].update(carrier=7, slot90=0x2000,
                                                          slot_carrier=7, slot_type=0x13), early=True)

    def test_preview_protection_mutants_are_killed(self):
        mutants = {
            'MUTANT_SHELF_PREVIEW_DESTINATION': ('stored_exactly(tracked_record, target)', 'True',
                lambda d: d['target'].update(slot_type=0x14), False),
            'MUTANT_SHELF_PREVIEW_SLOT': ("target.get('slot90')", 'True',
                lambda d: d['target'].update(slot90=0), False),
            'MUTANT_SHELF_PREVIEW_CARRIER': ("target.get('slot_carrier') == target.get('carrier')", 'True',
                lambda d: d['target'].update(slot_carrier=14), False),
            'MUTANT_SHELF_PREVIEW_PHASE': ("data.get('phase') == 2", 'True',
                lambda d: d.update(phase=1), False),
            'MUTANT_SHELF_PREVIEW_SCOPE': ('allow_private_preview and stored_exactly', 'stored_exactly',
                lambda d: d['target'].update(carrier=7, slot90=0x2000, slot_carrier=7, slot_type=0x13), True),
        }
        for name, (old, new, change, early) in mutants.items():
            with self.subTest(mutant=name):
                self.assertIn(old, SOURCE)
                mutant = helpers(SOURCE.replace(old, new))
                with self.assertRaises(AssertionError):
                    self.assert_rejected(change, mutant, early)
        # Restoring the original carrier comparison must break the captured successful-store oracle.
        mutant = helpers(SOURCE.replace('native(allow_private_preview=True)', 'native()'))
        result, fake = self.replay(mutant)
        self.assertIn('changed before execution', result)
        self.assertEqual(fake.executed, [])


class NativeMemory:
    def __init__(self):
        self.base, self.hub, self.menu, self.manager = 0x140000000, 0x10000, 0x20000, 0x40000
        self.rows, self.items, self.slot = 0x30000, 0x31000, 0x32000
        self.record = self.manager + 0x20 + TRACKED_ON_BACK['index'] * 0x240
        self.bytes = {}
        for address, size in ((self.menu, 0xcb00), (self.hub, 0x200), (self.rows, 32),
                              (self.items, 0x90), (self.slot, 0x30), (self.record, 0x240)):
            self.put(address, bytes(size))
        self.pack(self.base + 0x7c00128, '<Q', self.hub)
        self.pack(self.hub, '<Q', self.base + 0x3e37280)
        self.pack(self.hub + 0x1b0, '<Q', self.menu)
        self.pack(self.menu, '<Q', self.base + 0x3e74258)
        self.pack(self.base + 0x7bf4968, '<Q', self.manager)
        self.pack(self.manager, '<Q', self.base + 0x3dd9338)
        self.pack(self.record, '<Q', self.base + 0x3dd8f60)
        self.pack(self.record + 0x18, '<Q', TRACKED_ON_BACK['handle'])
        self.pack(self.record + 0x21, '<B', 2)
        self.pack(self.record + 0x80, '<B', 1)
        self.pack(self.record + 0xc8, '<I', H.RESINS)
        self.pack(self.record + 0x90, '<Q', self.slot)
        self.pack(self.slot, '<BB', 1, 1)
        self.pack(self.menu + 0x30, '<B', 1)
        self.pack(self.menu + 0x78, '<I', 1)
        self.pack(self.menu + 0x80, '<Q', self.items)
        self.pack(self.menu + 0x9090, '<I', 1)
        self.pack(self.menu + 0x9098, '<Q', self.rows)
        self.pack(self.menu + 0xc904, '<I', 0xffffffff)
        self.pack(self.rows, '<Q', self.items)
        self.pack(self.items, '<BB', 2, 0x3f)
        self.pack(self.items + 0x30, '<Q', self.record)

    def put(self, address, data):
        self.bytes.update({address + i: b for i, b in enumerate(data)})

    def pack(self, address, fmt, *values):
        self.put(address, struct.pack(fmt, *values))

    def read(self, address, size):
        try:
            return bytes(self.bytes[address + i] for i in range(size))
        except KeyError:
            raise OSError('unreadable fixture address')

    def snapshot(self):
        return native_reader.snapshot(self.read, self.base, TRACKED_ON_BACK['index'])


class NativeReader(unittest.TestCase):
    def test_native_row_pointer_links_to_inline_record_and_handle(self):
        mem = NativeMemory()
        data = mem.snapshot()
        self.assertEqual(data['target']['handle'], TRACKED_ON_BACK['handle'])
        self.assertTrue(data['rows'][0]['target'])
        self.assertEqual(data['selected'], [True])
        # A pointer to another same-item record is not an exact match.
        mem.pack(mem.items + 0x30, '<Q', mem.record + 0x240)
        self.assertFalse(mem.snapshot()['rows'][0]['target'])
        self.assertEqual(mem.snapshot()['matches'], [])

    def test_collapsed_native_row_retains_exact_unflattened_item(self):
        mem = NativeMemory()
        placeholder = mem.items + 0x48
        mem.pack(placeholder, '<BB', 4, 7)
        mem.pack(placeholder + 0x20, '<I', 2)
        mem.pack(mem.rows, '<Q', placeholder)
        data = mem.snapshot()
        self.assertEqual((data['rows'][0]['kind'], data['rows'][0]['page']), (4, 2))
        self.assertEqual(len(data['matches']), 1)
        self.assertNotIn('target', data['rows'][0])

    def test_class_count_focus_and_short_read_protections(self):
        corruptions = (
            (lambda m: m.pack(m.hub, '<Q', 1)),
            (lambda m: m.pack(m.menu, '<Q', 1)),
            (lambda m: m.pack(m.manager, '<Q', 1)),
            (lambda m: m.pack(m.record, '<Q', 1)),
            (lambda m: m.pack(m.menu + 0x9090, '<i', -1)),
            (lambda m: m.pack(m.menu + 0x78, '<I', 0x1e99)),
            (lambda m: m.pack(m.menu + 0x90d0, '<I', 1)),
            (lambda m: m.bytes.pop(m.items + 0x47)),
        )
        for corrupt in corruptions:
            mem = NativeMemory()
            corrupt(mem)
            with self.subTest(corrupt=corrupt), self.assertRaises((OSError, ValueError)):
                mem.snapshot()
        for index in (-1, 0x1e98):
            mem = NativeMemory()
            with self.assertRaises(ValueError):
                native_reader.snapshot(mem.read, mem.base, index)

    def test_native_focus_change_during_read_is_not_a_snapshot(self):
        mem = NativeMemory()
        def read(address, size):
            result = mem.read(address, size)
            if address == mem.items:
                mem.pack(mem.menu + 0x90d0, '<I', 1)
            return result
        with self.assertRaisesRegex(ValueError, 'changed during read'):
            native_reader.snapshot(read, mem.base, TRACKED_ON_BACK['index'])

    def test_native_action_code_and_disabled_state(self):
        mem = NativeMemory()
        mem.pack(mem.menu + 0x90a0, '<I', 1)
        mem.pack(mem.menu + 0xc904, '<I', 0)
        mem.pack(mem.menu + 0x90a8, '<Q', mem.rows + 8)
        mem.pack(mem.rows + 8, '<BB', 0x73, 0)
        self.assertEqual(mem.snapshot()['action'], dict(code=0x73, disabled=0, index=0))

    def test_store_proof_requires_same_handle_and_native_private_slot(self):
        mem = NativeMemory()
        self.assertFalse(native_reader.stored_exactly(TRACKED_ON_BACK, mem.snapshot()['target']))
        mem.pack(mem.record + 0x80, '<B', 14)
        mem.pack(mem.slot, '<BB', 14, 0x13)
        stored = native_reader.record_state(mem.read, mem.base, TRACKED_ON_BACK['index'])
        self.assertTrue(native_reader.stored_exactly(TRACKED_ON_BACK, stored))
        for field, wrong in (('handle', 1), ('index', 1), ('item', 1), ('loc', 1),
                             ('carrier', 1), ('slot_carrier', 1), ('slot_type', 0x14)):
            with self.subTest(field=field):
                self.assertFalse(native_reader.stored_exactly(TRACKED_ON_BACK, dict(stored, **{field: wrong})))

    def test_native_reader_mutants_are_killed(self):
        source = Path(native_reader.__file__).read_text()
        mutants = {
            'MUTANT_SHELF_RECORD_CLASS': ("if pointer(read, record) != base + 0x3dd8f60:", 'if False:', 'class'),
            'MUTANT_SHELF_NATIVE_FOCUS': ('or focused >= n', 'or False', 'focus'),
            'MUTANT_SHELF_COHERENCE': ('before != header()', 'False', 'changed'),
            'MUTANT_SHELF_RECORD_POINTER': ('bag == record', 'True', 'pointer'),
        }
        for name, (old, new, kind) in mutants.items():
            with self.subTest(mutant=name):
                self.assertIn(old, source)
                scope = {'__name__': 'mutant'}
                exec(compile(source.replace(old, new), str(native_reader.__file__), 'exec'), scope)
                mem = NativeMemory()
                if kind == 'class':
                    mem.pack(mem.record, '<Q', 1)
                elif kind == 'focus':
                    mem.pack(mem.menu + 0x90d0, '<I', 1)
                elif kind == 'pointer':
                    mem.pack(mem.items + 0x30, '<Q', mem.record + 0x240)
                def read(address, size):
                    value = mem.read(address, size)
                    if kind == 'changed' and address == mem.items:
                        mem.pack(mem.menu + 0x90d0, '<I', 1)
                    return value
                with self.assertRaises(AssertionError):
                    if kind == 'pointer':
                        self.assertFalse(scope['snapshot'](read, mem.base, TRACKED_ON_BACK['index'])['rows'][0]['target'])
                    else:
                        with self.assertRaises((OSError, ValueError)):
                            scope['snapshot'](read, mem.base, TRACKED_ON_BACK['index'])


class TrackedRecord(unittest.TestCase):
    def functions(self, source=SOURCE):
        tree = ast.parse(source)
        functions = [n for n in tree.body if isinstance(n, ast.FunctionDef) and n.name in ('rec', 'crate_record')]
        scope = dict(re=H.re, RESINS=H.RESINS, state=dict(index=None, handle=None), base=dict(records={0: set()}))
        exec(compile(ast.Module(functions, []), str(SMOKE), 'exec'), scope)
        return scope

    def test_native_record_line_preserves_full_handle_and_index(self):
        scope = self.functions()
        line = ('CARGO rec 35 handle=0x12345678 state=0x207 loc=2 kind=7 item=0x10000 '
                'hash=0x782598d carrier=0x1 holder84=0x8 slot90=0x23456 flags=0x0\n')
        captured = []
        scope.update(log=lambda _: ''.join(captured),
                     ds=lambda *args: captured.append(line), until=lambda fn, *args: fn())
        record = scope['rec'](0, 35)
        self.assertEqual({k: record[k] for k in TRACKED_ON_BACK}, TRACKED_ON_BACK)

    def assert_latched(self, scope):
        current = dict(TRACKED_ON_BACK)
        scope.update(resins=lambda _: {35: None}, rec=lambda *args: dict(current))
        self.assertEqual(scope['crate_record'](0), current)
        current['handle'] += 1
        self.assertEqual(scope['crate_record'](0), {})

    def test_index_reuse_cannot_replace_tracked_case_with_same_hash(self):
        self.assert_latched(self.functions())

    def test_multiple_new_records_are_not_guessed(self):
        scope = self.functions()
        scope.update(resins=lambda _: {35: None, 36: None}, rec=lambda *args: dict(TRACKED_ON_BACK))
        self.assertEqual(scope['crate_record'](0), {})

    def test_latched_handle_mutant_is_killed(self):
        # MUTANT_SHELF_LATCHED_HANDLE
        mutant = SOURCE.replace("r.get('handle') == state['handle']", 'True')
        self.assertNotEqual(mutant, SOURCE)
        with self.assertRaises(AssertionError):
            self.assert_latched(self.functions(mutant))


class StoreStage(unittest.TestCase):
    def run_stage(self, *, source=SOURCE, hooked=True, touched=3, vetoed=5):
        tree = ast.parse(source)
        stage = next(n for n in tree.body if isinstance(n, ast.FunctionDef) and n.name == 'stage_store')
        report, checks = {'case_id': 'c1'}, {}
        record = dict(index=122, handle=0xfffffe0000000112, item=H.RESINS, loc=2, carrier=1)
        statuses = iter(('SHELFMOVE hooked: 8 moves, 2 touched a box, 5 vetoed, 0 unread',
                         f'SHELFMOVE {"hooked" if hooked else "not hooked"}: 16 moves, {touched} touched a box, {vetoed} vetoed, 0 unread'))
        def require(name, ok, **kwargs):
            checks[name] = bool(ok)
            report[name] = bool(ok)
            if not ok:
                raise AssertionError(name)
        def shelfmove(slot, command):
            return 'SHELFMOVE observing (veto off)' if command == 'off' else next(statuses)
        scope = dict(state=dict(verified=True, account='me'), LOCKER_PAD=True, report=report,
                     shelfmove=shelfmove, shelf_counts=H.shelf_counts, RESINS=H.RESINS,
                     live=types.SimpleNamespace(require=require, skip=lambda *args: self.fail(str(args))),
                     crate_record=lambda slot: dict(record), carried=lambda slot: {H.RESINS: 1},
                     carried_resins_identity_error=H.carried_resins_identity_error,
                     observe=lambda *args: None, open_terminal=lambda slot: True, log=lambda slot: '',
                     store_locker=lambda *args: 'PAD script finished', os=types.SimpleNamespace(environ={}),
                     runtime=types.SimpleNamespace(reader=lambda *args: dict(record, carrier=7, slot_carrier=7, slot_type=0x13)),
                     stored_exactly=native_reader.stored_exactly, until=lambda fn, *args: fn(),
                     server_cases=lambda slot: [dict(id='c1', where='shelf', holder='me', carrier='locker')],
                     check=lambda name, ok: checks.update({name: bool(ok)}),
                     lines=lambda *args: ['CASES put c1 -> status 200'], one_case_and_no_copy=lambda *args: None)
        exec(compile(ast.Module([stage], []), str(SMOKE), 'exec'), scope)
        scope['stage_store']()
        return checks

    def test_store_keeps_observing_without_any_new_veto(self):
        checks = self.run_stage()
        self.assertTrue(all(checks.values()), checks)
        self.assertTrue(checks['store_hook_installed'] and checks['store_observed_without_veto'])

    def test_store_rejects_hook_removal_no_observation_and_a_veto(self):
        for changes in (dict(hooked=False), dict(touched=2), dict(vetoed=6)):
            with self.subTest(changes=changes):
                self.assertFalse(self.run_stage(**changes)['store_observed_without_veto'])

    def test_store_counter_protection_mutants_are_killed(self):
        mutations = (
            ("after['hooked'] and after['touched']", "True and after['touched']", dict(hooked=False)),
            ("after['touched'] > before['touched']", "after['touched'] >= before['touched']", dict(touched=2)),
            ("after['vetoed'] == before['vetoed']", "after['vetoed'] >= before['vetoed']", dict(vetoed=6)),
        )
        for old, new, changes in mutations:
            with self.subTest(old=old):
                self.assertIn(old, SOURCE)
                self.assertTrue(self.run_stage(source=SOURCE.replace(old, new), **changes)['store_observed_without_veto'])


class Plan(unittest.TestCase):
    def test_dry_plan_is_game_free_and_names_the_scenario(self):
        with tempfile.TemporaryDirectory() as folder:
            r = run('example', '--dry', cwd=folder)
            self.assertEqual(r.returncode, 0, r.stderr)
            plan = json.loads(r.stdout)
            self.assertEqual(list(Path(folder).iterdir()), [])
        self.assertEqual(plan['feature'], 'shelfmoves')
        self.assertEqual(plan['baseline'], 'ep3-28h')
        self.assertEqual(plan['stages'], ['crate', 'verify', 'refuse', 'store', 'posts', 'clean'])
        self.assertIn('case_ledger', plan['config_keys'])
        self.assertFalse(plan['live_verified'])
        self.assertEqual(plan['prerequisites']['native'], 'cargo menu move 0x2d1a590; MULE post add thunk 0x2cd1350 -> body 0x2cd6270')
        self.assertIn('shelfmove verify', plan['prerequisites']['lab'])
        self.assertEqual(plan['prerequisites']['pads'], {'SHELFMOVES_LOCKER_PAD': True, 'SHELFMOVES_POST_PAD': False})
        self.assertIn('no puppet.story save', plan['prerequisites']['saves'])
        for name in ('shelfmove_verify_ok', 'veto_installed', 'refuse_vetoed', 'refused_record_still_on_porter',
                     'refused_ledger_unchanged', 'refused_no_case_move_reported', 'veto_off_observing',
                     'store_hook_installed', 'store_observed_without_veto', 'stored_in_locker',
                     'server_says_shelf', 'post_rows_agree_both', 'no_save_requested'):
            self.assertIn(repr(name), plan['assertions'])
        self.assertTrue(any("'shelfmove', *words" in c for c in plan['commands']))
        self.assertTrue(any("'shelfmove'" in c for c in plan['commands']))

    def test_dskit_routes_the_dry_plan_without_a_session(self):
        r = subprocess.run([str(KIT / 'dskit'), 'smoke', 'shelfmoves', 'example', '--dry'], env=offline_env(),
                           capture_output=True, text=True, timeout=30)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(json.loads(r.stdout)['feature'], 'shelfmoves')

    def test_bad_tags_and_options_are_refused_offline(self):
        for args in (['bad/tag', '--dry'], ['--no-such-option']):
            r = run(*args)
            self.assertEqual(r.returncode, 2, r.stderr)


class Scope(unittest.TestCase):
    def test_registered_where_the_kit_expects(self):
        self.assertIn('shelfmoves', feature_smoke.FEATURES)
        self.assertIn('shelfmoves', feature_smoke.GROUP_BATCH)
        table = (KIT / 'dskit').read_text()
        self.assertIn('[shelfmoves]="shelfmoves_smoke.py 9sh"', table)
        self.assertIn(' shelfmoves ', table)
        self.assertIn('smoke shelfmoves', (KIT / 'smoke-areas.txt').read_text())

    def test_it_never_saves_or_writes_a_save_file(self):
        # The task's bound: the scenario reads the ledger and moves cargo; it must not save or write a save. Mentions in
        # the docstring/plan are fine; an actual `ds(..., 'cmd', 'puppet.story', ...)` is not.
        tree = ast.parse(SOURCE)
        for node in ast.walk(tree):
            if isinstance(node, ast.Call) and isinstance(node.func, ast.Name) and node.func.id == 'ds':
                words = [a.value for a in node.args if isinstance(a, ast.Constant)]
                self.assertNotIn('puppet.story', words, ast.unparse(node))
        self.assertNotIn('savebase', SOURCE)
        self.assertNotIn('STORY test: save', SOURCE)
        self.assertIn('no_save_requested', SOURCE)

    def test_every_stage_is_in_the_runner(self):
        tree = ast.parse(SOURCE)
        calls = [n for n in ast.walk(tree) if isinstance(n, ast.Call) and isinstance(n.func, ast.Attribute)
                 and n.func.attr == 'run_stages']
        self.assertEqual(len(calls), 1)
        stages = [e.elts[0].value for e in calls[0].args[0].elts]
        self.assertEqual(stages, ['crate', 'verify', 'refuse', 'store', 'posts', 'clean'])
        names = {n.name for n in tree.body if isinstance(n, ast.FunctionDef)}
        for stage in stages:
            self.assertIn('stage_' + stage, names)


if __name__ == '__main__':
    unittest.main()
