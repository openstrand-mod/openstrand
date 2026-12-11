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
