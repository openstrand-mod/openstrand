"""Offline coverage for the muleapply smoke: its game-free head (the log parsers and the settings) and its --dry plan. The live
scenario runs as `dskit smoke muleapply TAG` on the disposable copies."""
import ast
import atexit
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import shutil
import types
import unittest

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
_HOME = tempfile.mkdtemp(prefix='dskit-test-')
atexit.register(shutil.rmtree, _HOME, True)
CFG = os.path.join(_HOME, 'dskit.json')
open(CFG, 'w').write(json.dumps(dict(state=os.path.join(_HOME, 'state'))))
os.environ['DSKIT_CONFIG'] = CFG

SMOKE = KIT / 'muleapply_smoke.py'
SOURCE = SMOKE.read_text()


def helpers():
    tree = ast.parse(SOURCE)
    stop = next(i for i, n in enumerate(tree.body) if isinstance(n, ast.Expr) and isinstance(n.value, ast.Call)
                and getattr(n.value.func, 'id', '') == 'entry')
    scope = {'__name__': 'muleapply_head'}
    exec(compile(ast.Module(tree.body[1:stop], []), str(SMOKE), 'exec'), scope)
    return types.SimpleNamespace(**{k: v for k, v in scope.items() if not k.startswith('__')})


H = helpers()


class Parsers(unittest.TestCase):
    def test_gather_outcomes(self):
        base = 'WCARGO row=gather i=7 uuid=00 after: handle=0x1 loc=1 carrier=0 mule_flags=0x0 mule_carrier=0x5 native=%s result=%s'
        self.assertEqual(H.gather_result(base % ('true', 'on the MULE (location 2, carrier 8)')), 'taken')
        self.assertEqual(H.gather_result(base % ('false', 'not taken')), 'refused')
        self.assertEqual(H.gather_result(base % ('true', 'native said true but the record is not on a MULE carrier')), 'other')
        self.assertEqual(H.gather_result('WCARGO row=gather i=7 uuid=00 refused: no live MULE has that locator UUID'), 'unavailable')
        self.assertIsNone(H.gather_result('nothing'))

    def test_baggage_line_newest_wins(self):
        text = '1 2 ab BAGGAGE checks 3 refused 0 unread 0 puppets no\nBAGGAGE checks 9 refused 2 unread 1 puppets yes (carriers 2, runs yes, own MULE moves 4)\n'
        self.assertEqual(H.baggage(text), dict(checks=9, refused=2, unread=1, puppets=True))
        self.assertIsNone(H.baggage('BAGGAGE the can-move check is gated'))

    def test_mulepos_rows(self):
        text = ('MULEPOS test: 2 MULEs, porter at 1,2,3\n'
                'MULEPOS test: key 1a2b id 7f lod 2 state 3 at 1370,216,150 heading 90 4.2 m rides hidden no\n'
                'MULEPOS test: key 3c id 80 lod 2 state 3 at 1371,216,150 heading 0 5.0 m hidden yes\n'
                'MULEPOS test: key 4d id 81 lod 1 state 0 at 1372,216,150 heading 0 6.5 m\n')
        rows = H.mulepos(text)
        self.assertEqual(rows['1a2b']['state'], 3); self.assertTrue(rows['1a2b']['rides']); self.assertIs(rows['1a2b']['hidden'], False)
        self.assertFalse(rows['3c']['rides']); self.assertIs(rows['3c']['hidden'], True)
        self.assertIsNone(rows['4d']['hidden']); self.assertEqual(rows['4d']['at'], [1372.0, 216.0, 150.0])

    def test_corpse_lines_by_key(self):
        text = 'CORPSE carried elsewhere: hide key 1a2b\nCORPSE carried elsewhere: hide key 1a2bc\nCORPSE gone here: key 3c -> server\n'
        self.assertEqual(H.corpse_lines(text, '1a2b'), ['CORPSE carried elsewhere: hide key 1a2b'])
        self.assertEqual(len(H.corpse_lines(text)), 3)

    def test_role_of_one_mule(self):
        rows = ['WORLDMULE key 0x4 uuid aa actor 0x1 player 201 native no epoch 1 mine yes puppet no asleep no',
                'WORLDMULE key 0x5 uuid bb actor 0x2 player 202 native no epoch 1 mine no puppet yes asleep no',
                'WORLDMULE key 0x6 uuid cc actor 0x3 player - native yes epoch 0 mine no puppet no asleep no']
        self.assertEqual(H.role(rows, 'aa'), 'mine')
        self.assertEqual(H.role(rows, 'bb'), 'puppet')
        self.assertIsNone(H.role(rows, 'cc'))
        self.assertIsNone(H.role(rows, 'dd'))
        self.assertIsNone(H.role(rows, 'a'))

    def test_made_here_tells_the_copy_apart(self):
        new = [dict(handle=1, at=[1298.7, 218.4, 140.1]), dict(handle=2, at=[1407.0, 216.9, 135.1])]
        self.assertEqual(H.made_here(new, [1411.9, 215.1, 135.9])['handle'], 2)
        self.assertEqual(H.made_here(new, [1300, 216, 150])['handle'], 1)
        self.assertIsNone(H.made_here(new, [1350, 216, 150]))
        self.assertIsNone(H.made_here([dict(handle=1, at=[0, 0, 0]), dict(handle=2, at=[1, 0, 0])], [0, 0, 0]))

    def test_post_rows_and_answers(self):
        text = ('1 2 ab WCARGO row=post i=40 construction=7 slot=3 cid=0x1 handle=0x2 hash=0x3 family=- cat=7 loc=2 guid=0 at=1.000,2.000,3.000 d=90.0\n'
                'WCARGO row=post i=41 construction=? slot=? cid=0x1 handle=0x2 hash=0x3 family=- cat=7 loc=1 guid=0 at=1,2,3 d=5.0\n'
                'WCARGO row=post i=42 construction=7 slot=3 cid=0x1 handle=0x2 hash=0x3 family=- cat=7 loc=2 guid=0 at=4,5,6 d=12.5\n')
        self.assertEqual([r['i'] for r in H.post_rows(text)], [42, 40])   # the ground record (loc 1) left out, nearest first
        ok = ('WCARGO row=postcheck i=42 slot=0x10 slot_carrier=9 slot_type=20 gated=yes posts_held=yes answer=0 reason=3 '
              'gate_refused=4->5 result=refused by the gate (the game\'s reason 3)\n')
        a = H.postcheck(ok)
        self.assertEqual((a['answer'], a['reason'], a['before'], a['after'], a['held'], a['gated'], a['refused']), (0, 3, 4, 5, True, True, True))
        b = H.postcheck(ok + 'WCARGO row=postcheck i=42 slot=0x10 slot_carrier=9 slot_type=20 gated=yes posts_held=no answer=1 reason=0 '
                        'gate_refused=5->5 result=allowed (the game\'s own answer for an empty list)\n')
        self.assertEqual((b['answer'], b['held'], b['refused'], b['after']), (1, False, False, 5))   # the newest wins
        self.assertFalse(H.postcheck('WCARGO row=postcheck i=1 slot=0x1 slot_carrier=9 slot_type=2 gated=no posts_held=no answer=0 reason=2 '
                                     'gate_refused=0->0 result=refused (not by the gate)\n')['refused'])
        self.assertTrue(H.postcheck('WCARGO row=postcheck i=1 refused: the record is not in use\n').startswith('refused: the record'))
        self.assertEqual(H.postcheck('WCARGO row=postcheck i=1 slot=0x1 slot_carrier=9 slot_type=2 gated=yes posts_held=yes result=unavailable\n'), 'unavailable')
        self.assertIsNone(H.postcheck('nothing'))

    def test_geometry(self):
        self.assertEqual(H.toward([0, 0, 5], [10, 0], 2), [2.0, 0.0, 5])
        self.assertEqual(H.heading_deg([0, 0], [0, 1]), 90.0)

    def test_settings(self):
        s = H.settings({})
        self.assertEqual(s['stages'], ['setup', 'gate', 'post', 'corpse', 'end']); self.assertEqual(s['post'], 150.0); self.assertEqual((s['gate'], s['corpse']), ('on', 'on'))
        self.assertEqual(H.settings({'MULEAPPLY_GATE': 'off', 'MULEAPPLY_STAGES': 'gate'})['gate'], 'off')
        with self.assertRaises(SystemExit):
            H.settings({'MULEAPPLY_STAGES': 'nope'})
        with self.assertRaises(SystemExit):
            H.settings({'MULEAPPLY_CORPSE': 'maybe'})


class Plan(unittest.TestCase):
    def test_dry_plan(self):
        done = subprocess.run([sys.executable, '-B', str(SMOKE), '--dry'], env={**os.environ, 'DSKIT_CONFIG': CFG},
                              capture_output=True, text=True, timeout=60)
        self.assertEqual(done.returncode, 0, done.stderr)
        plan = json.loads(done.stdout)
        self.assertEqual(plan['stages'], ['setup', 'gate', 'post', 'corpse', 'end'])
        for key in ('group_enemies', 'group_enemy_authority', 'group_baggage_gate_apply', 'group_corpse_apply', 'lab_godmode'):
            self.assertIn(key, plan['config_keys'])
        for name in ('post_refused_s1', 'post_refused_counter_grew_s1', 'post_allowed_s0', 'gate_off_post_allowed_s1', 'gate_refused_take_s1', 'authority_take_permitted_s0', 's1_hides_it', 's1_hidden_bit_set', 's1_shows_it_again', 's1_hides_it_when_gone', 'no_crash_records'):
            self.assertIn(repr(name), plan['assertions'])


if __name__ == '__main__':
    unittest.main()
