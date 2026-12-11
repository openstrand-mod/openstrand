"""Offline coverage for the shelfmoves smoke (C2): its game-free head (pads, status/post readers, the --dry
preflight), its registration, and the no-save promise. The live scenario itself is not run here: game clients are
not allowed; `dskit smoke shelfmoves TAG` runs it later on the disposable copies."""
import ast
import json
import os
from pathlib import Path
import subprocess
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

SMOKE = KIT / 'shelfmoves_smoke.py'
SOURCE = SMOKE.read_text()


def helpers():
    """The smoke's game-free head (everything before its entry() call), run on its own."""
    tree = ast.parse(SOURCE)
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

    def test_classify_cargo_actions_separates_carried_back_from_locker_and_other(self):
        # A locker-section Resins (40) action loop lacks Place in Private Locker -> classified locker / non-storable.
        self.assertEqual(H.classify_cargo_actions(['Attach to Suit', 'Carry by Hand', 'Load onto Truck', 'Offload']), 'locker')
        self.assertEqual(H.classify_cargo_actions(['Carry on Back', 'Attach to Suit', 'Carry by Hand', 'Load onto Truck']), 'locker')
        # Carried on back: offers Place in Private Locker and omits Carry on Back (with or without truck in range).
        self.assertEqual(H.classify_cargo_actions(['Attach to Suit', 'Carry by Hand', 'Place in Private Locker', 'Offload']), 'carried_back')
        self.assertEqual(H.classify_cargo_actions(['Attach to Suit', 'Carry by Hand', 'Load onto Truck', 'Place in Private Locker', 'Offload']), 'carried_back')
        # Truck / suit / hand cargo: offers both Carry on Back and Place in Private Locker.
        self.assertEqual(H.classify_cargo_actions(['Carry on Back', 'Attach to Suit', 'Carry by Hand', 'Place in Private Locker', 'Offload']), 'other_storable')
        self.assertEqual(H.classify_cargo_actions([]), 'unknown')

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
            return base + f'menu=Baggage focus=itm_baggage_menu_action_list_item#{self.popup_pos} text="{act}|61.7" dialog={self.dialog}'
        it = self.items[self.pos]
        idx = self._item_index(self.pos)
        label = it['label']
        return base + f'menu=Baggage focus={it["row"]}#{idx} text="{label}|{label}" dialog={self.dialog}'

    def send_pad(self, lines, timeout=10):
        self.pad_calls.append(list(lines))
        for line in lines:
            if line.startswith('wait '):
                continue
            if line == H.CONFIRM:
                if self.screen == 'baggage':
                    self.confirmed = True
                continue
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


TRACKED_ON_BACK = dict(item=H.RESINS, loc=2, carrier=1)
LOCKER_ACTIONS_NO_PLACE = ['Attach to Suit', 'Carry by Hand', 'Load onto Truck', 'Offload']
CARRIED_BACK_ACTIONS = ['Attach to Suit', 'Carry by Hand', 'Load onto Truck', 'Place in Private Locker', 'Offload']
TRUCK_ACTIONS = ['Carry on Back', 'Attach to Suit', 'Carry by Hand', 'Place in Private Locker', 'Offload']


class Staging(unittest.TestCase):
    def test_popup_wrap_uses_the_action_label_and_index_despite_live_weight_text(self):
        fake = FakeLockerMenu([
            dict(label='Resins (40)', index=14, actions=LOCKER_ACTIONS_NO_PLACE),
            dict(label='Resins (40)', index=20, actions=CARRIED_BACK_ACTIONS),
        ], list_end='confirm')

        def read_ui():
            row = fake.read_ui()
            if fake.screen == 'popup':
                row = row.replace('|61.7', f'|{len(fake.pad_calls)}.2')
            return row

        candidates = []
        result = H.stage_private_locker_store(read_ui, fake.send_pad, TRACKED_ON_BACK, 1, candidates=candidates)
        self.assertTrue(result.startswith('PAD script finished'), result)
        self.assertEqual([row['kind'] for row in candidates], ['locker', 'carried_back'])
        self.assertEqual(fake.executed, [(1, 20, 'Resins (40)', 'Place in Private Locker')])

    def test_skips_locker_resins_row_14_and_stores_carried_resins_confirm_end(self):
        # Row #14 is Resins (40) with only Attach to Suit / Carry by Hand / Load onto Truck / Offload,
        # while the carried-on-back Resins (40) crate sits later in the carried section with Place in Private Locker.
        items = [dict(label=f'Locker Item {i}', index=i, actions=LOCKER_ACTIONS_NO_PLACE) for i in range(14)]
        items.append(dict(label='Resins (40)', index=14, actions=LOCKER_ACTIONS_NO_PLACE))
        items.extend(dict(label=f'Carried Item {i}', index=15 + i, actions=CARRIED_BACK_ACTIONS) for i in range(5))
        items.append(dict(label='Resins (40)', index=20, actions=CARRIED_BACK_ACTIONS))
        fake = FakeLockerMenu(items, list_end='confirm', popup_wrap=True, after_select='list')
        candidates, trace = [], []
        res = H.stage_private_locker_store(fake.read_ui, fake.send_pad, TRACKED_ON_BACK, 1, trace=trace, candidates=candidates)
        self.assertTrue(res.startswith('PAD script finished'), res)
        self.assertEqual([(c['index'], c['kind']) for c in candidates], [(14, 'locker'), (20, 'carried_back')])
        self.assertEqual(fake.executed, [(20, 20, 'Resins (40)', 'Place in Private Locker')])
        self.assertTrue(fake.confirmed)

    def test_wrapping_list_and_non_wrapping_popup_selects_carried_resins(self):
        items = [
            dict(label='Resins (40)', index=2, actions=LOCKER_ACTIONS_NO_PLACE),
            dict(label='Ladder', index=3, actions=CARRIED_BACK_ACTIONS),
            dict(label='Resins (40)', index=4, actions=['Attach to Suit', 'Carry by Hand', 'Place in Private Locker', 'Offload']),
        ]
        fake = FakeLockerMenu(items, list_end='wrap', popup_wrap=False, after_select='confirm')
        candidates = []
        res = H.stage_private_locker_store(fake.read_ui, fake.send_pad, TRACKED_ON_BACK, 1, candidates=candidates)
        self.assertTrue(res.startswith('PAD script finished'), res)
        self.assertEqual([c['kind'] for c in candidates], ['locker', 'carried_back'])
        self.assertEqual(fake.executed, [(2, 4, 'Resins (40)', 'Place in Private Locker')])
        self.assertTrue(fake.confirmed)

    def test_stuck_bottom_recycled_index_14_does_not_double_count_last_row(self):
        items = [dict(label=f'Item {i}', index=i, actions=LOCKER_ACTIONS_NO_PLACE) for i in range(18)]
        items.append(dict(label='Resins (40)', index=18, actions=CARRIED_BACK_ACTIONS))
        fake = FakeLockerMenu(items, list_end='stuck', recycle_index_cap=14)
        candidates = []
        res = H.stage_private_locker_store(fake.read_ui, fake.send_pad, TRACKED_ON_BACK, 1, candidates=candidates)
        self.assertTrue(res.startswith('PAD script finished'), res)
        self.assertEqual(len(candidates), 1)
        self.assertEqual(candidates[0]['kind'], 'carried_back')
        self.assertEqual(fake.executed, [(18, 14, 'Resins (40)', 'Place in Private Locker')])
        self.assertTrue(fake.confirmed)

    def test_ignores_truck_or_suit_resins_and_fails_closed_when_only_other_storable_exists(self):
        # Truck/suit Resins (40) offers Carry on Back + Place in Private Locker -> classified other_storable, not carried_back.
        items_both = [
            dict(label='Resins (40)', index=5, actions=TRUCK_ACTIONS),
            dict(label='Resins (40)', index=12, actions=CARRIED_BACK_ACTIONS),
        ]
        fake_both = FakeLockerMenu(items_both, list_end='confirm')
        candidates = []
        res = H.stage_private_locker_store(fake_both.read_ui, fake_both.send_pad, TRACKED_ON_BACK, 1, candidates=candidates)
        self.assertTrue(res.startswith('PAD script finished'), res)
        self.assertEqual([c['kind'] for c in candidates], ['other_storable', 'carried_back'])
        self.assertEqual(fake_both.executed, [(1, 12, 'Resins (40)', 'Place in Private Locker')])
        self.assertTrue(fake_both.confirmed)

        # Without any carried_back row, other_storable alone fails closed with zero actions and zero confirm.
        fake_only = FakeLockerMenu([dict(label='Resins (40)', index=5, actions=TRUCK_ACTIONS)], list_end='confirm')
        res = H.stage_private_locker_store(fake_only.read_ui, fake_only.send_pad, TRACKED_ON_BACK, 1)
        self.assertFalse(res.startswith('PAD script finished'))
        self.assertIn('other_storable', res)
        self.assertEqual(fake_only.executed, [])
        self.assertFalse(fake_only.confirmed)

    def test_fails_closed_when_only_locker_resins_exists_no_move_or_confirm(self):
        items = [
            dict(label='Metals (50)', index=0, actions=LOCKER_ACTIONS_NO_PLACE),
            dict(label='Resins (40)', index=14, actions=LOCKER_ACTIONS_NO_PLACE),
        ]
        fake = FakeLockerMenu(items, list_end='confirm')
        res = H.stage_private_locker_store(fake.read_ui, fake.send_pad, TRACKED_ON_BACK, 1)
        self.assertFalse(res.startswith('PAD script finished'))
        self.assertIn('no carried Resins (40)', res)
        self.assertIn('#14:locker', res)
        self.assertEqual(fake.executed, [])
        self.assertFalse(fake.confirmed)

    def test_fails_closed_when_multiple_carried_resins_rows_are_ambiguous(self):
        items = [
            dict(label='Resins (40)', index=14, actions=CARRIED_BACK_ACTIONS),
            dict(label='Resins (40)', index=20, actions=CARRIED_BACK_ACTIONS),
        ]
        fake = FakeLockerMenu(items, list_end='confirm')
        res = H.stage_private_locker_store(fake.read_ui, fake.send_pad, TRACKED_ON_BACK, 1)
        self.assertFalse(res.startswith('PAD script finished'))
        self.assertIn('ambiguous', res)
        self.assertEqual(fake.executed, [])
        self.assertFalse(fake.confirmed)

    def test_fails_closed_with_zero_pad_input_when_carried_count_or_record_ambiguous(self):
        cases = (
            (TRACKED_ON_BACK, 2, 'ambiguous carried Resins (40) count'),
            (TRACKED_ON_BACK, 0, 'ambiguous carried Resins (40) count'),
            (dict(item=H.RESINS, loc=2, carrier=7), 1, 'not on s0\'s back'),
            (dict(item=0x1234, loc=2, carrier=1), 1, 'missing or unreadable'),
            ({}, 1, 'missing or unreadable'),
        )
        for rec, count, expected in cases:
            with self.subTest(rec=rec, count=count):
                fake = FakeLockerMenu([dict(label='Resins (40)', index=20, actions=CARRIED_BACK_ACTIONS)])
                res = H.stage_private_locker_store(fake.read_ui, fake.send_pad, rec, count)
                self.assertIn(expected, res)
                self.assertEqual(fake.pad_calls, [])
                self.assertEqual(fake.executed, [])
                self.assertFalse(fake.confirmed)

    def test_fails_closed_on_dialog_bound_overflow_missing_menu_or_bad_post_select(self):
        # Missing Private Locker row on terminal first page: no ENTER into baggage, no move/confirm.
        no_menu = FakeLockerMenu([dict(label='Resins (40)', index=20, actions=CARRIED_BACK_ACTIONS)], has_locker_menu=False)
        res = H.stage_private_locker_store(no_menu.read_ui, no_menu.send_pad, TRACKED_ON_BACK, 1)
        self.assertIn('private locker option was not observed', res)
        self.assertEqual(no_menu.executed, [])
        self.assertFalse(no_menu.confirmed)

        # Open dialog blocks scanning immediately.
        dlg = FakeLockerMenu([dict(label='Resins (40)', index=20, actions=CARRIED_BACK_ACTIONS)], dialog='dlg_notice')
        res = H.stage_private_locker_store(dlg.read_ui, dlg.send_pad, TRACKED_ON_BACK, 1)
        self.assertIn('did not open', res)
        self.assertEqual(dlg.executed, [])
        self.assertFalse(dlg.confirmed)

        # Cargo list exceeding max_cargo bound fails closed without storing.
        many = [dict(label=f'Item {i}', index=i, actions=LOCKER_ACTIONS_NO_PLACE) for i in range(10)]
        many.append(dict(label='Resins (40)', index=10, actions=CARRIED_BACK_ACTIONS))
        bounded = FakeLockerMenu(many, list_end='confirm')
        res = H.stage_private_locker_store(bounded.read_ui, bounded.send_pad, TRACKED_ON_BACK, 1, max_cargo=5)
        self.assertIn('exceeded 5-row scan bound', res)
        self.assertEqual(bounded.executed, [])
        self.assertFalse(bounded.confirmed)

        # Dialog opening after selecting Place in Private Locker refuses to click Confirm.
        bad_after = FakeLockerMenu([dict(label='Resins (40)', index=20, actions=CARRIED_BACK_ACTIONS)], after_select='dialog')
        res = H.stage_private_locker_store(bad_after.read_ui, bad_after.send_pad, TRACKED_ON_BACK, 1)
        self.assertIn('did not return', res)
        self.assertFalse(bad_after.confirmed)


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
                     'refused_ledger_unchanged', 'refused_no_case_move_reported', 'hook_off', 'stored_in_locker',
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
