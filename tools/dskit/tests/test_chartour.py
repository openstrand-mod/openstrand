"""Game-free checks of kit/chartour.py (the character tour): the table reader, the log parser and the tour over a fake pair
with fake mod logs: ok, refused (validation, load), timeout, crash, the `--from` resume and the records written."""
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import testenv  # noqa: F401

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import chartour  # noqa: E402

OK = """CHARACTER begun {k} for player 202 (ds/entities/cinematics/x)
CHARACTER spawned {k} for player 202 in 242 ms
CHARACTER validation {k} for player 202: ok (ok; joints 77, layout bc98a3ec, names match Sam's)
CHARACTER census {k} for player 202: MsgModifyAnimatedPose handlers 2, physics instances 0, collision flag 0
CHARACTER memory {k} for player 202: private memory 10618.5 MB before, 10633.3 MB after (+14.8 MB)
CHARACTER pose: player 202's body latched over 10 frames, hips ratio 0.975166
CHARACTER poses: player 202 fitted poses 469 refused 0 latch 10/10 ratio 0.975166; published 478, mismatched 0
"""
REMOVED = 'CHARACTER removed {k} for player 202: the player is Sam again\n'
BAD_VALIDATION = """CHARACTER begun {k} for player 202 (p)
CHARACTER spawned {k} for player 202 in 300 ms
CHARACTER validation {k} for player 202: refused (joint count differs; joints 61, layout 11223344, names differ)
CHARACTER census {k} for player 202: MsgModifyAnimatedPose handlers 0, physics instances 3, collision flag 1
CHARACTER removed {k} for player 202: joint count differs
CHARACTER refused {k} for player 202: joint count differs; not tried again in this world; the player stays Sam
"""
LOAD_FAILED = """CHARACTER begun {k} for player 202 (p)
CHARACTER removed {k} for player 202: the load timed out
CHARACTER refused {k} for player 202: the load timed out; tried again later; the player stays Sam
"""
NO_LATCH = OK.split('CHARACTER pose:')[0] + "CHARACTER pose: the bind pose of player 202's body could not be latched (3 frames seen, none plausible); it stays shown unposed\n"


class Fake:
    """A pair of games: each key has a script of the lines the mod writes when the command arrives; `die` names the key that kills a game."""
    def __init__(self, scripts, die=None, dead_from=None):
        self.text, self.scripts, self.die, self.calls, self.now, self.dead = '', scripts, die, [], 0.0, set()
        self.current = None

    def ds(self, slot, *w):
        self.calls.append((slot, w))
        if w[0] == 'alive': return 'False' if slot in self.dead else 'True'
        if w[0] == 'cmd':
            key = w[-1]
            if key == 'sam':
                if self.current and self.current not in self.scripts.get('_removed_early', ()): self.text += self.scripts.get(self.current + '.sam', REMOVED.format(k=self.current))
                return ''
            self.current = key
            self.text += self.scripts[key].format(k=key)
            if key == self.die: self.dead.add(1)
        return ''

    def log(self, slot): return self.text
    def sleep(self, s): self.now += s
    def clock(self): return self.now


def rows(*keys):
    return [dict(id=i + 2, key=k, label=k.title(), path='p', guid='g', porter_suit=False, flags='0') for i, k in enumerate(keys)]


def tour(fake, keys, tmp, **kw):
    t = chartour.Tour(fake.ds, fake.log, rows(*keys), Path(tmp) / 'r.json', sleep=fake.sleep, clock=fake.clock, say=lambda *_: None, **kw)
    t.run(); return t


class Table(unittest.TestCase):
    def test_the_real_table_is_read_in_order_with_sam_first(self):
        r = chartour.table()
        self.assertGreaterEqual(len(r), 85)
        self.assertEqual((r[0]['id'], r[0]['key']), (1, 'sam'))
        self.assertEqual([x['id'] for x in r], sorted(x['id'] for x in r))
        self.assertEqual(r[15]['key'], 'fragile_suit'); self.assertIn('demo_fgl_body_suiti', r[15]['path'])

    def test_pick_skips_sam_filters_and_resumes(self):
        r = chartour.table()
        self.assertNotIn('sam', [x['key'] for x in chartour.pick(r)])
        self.assertEqual([x['key'] for x in chartour.pick(r, ['cliff', 'fragile'])], ['fragile', 'cliff'])
        self.assertEqual(chartour.pick(r, start='deadman')[0]['key'], 'deadman')
        self.assertEqual(chartour.pick(r, start='deadman')[-1]['key'], r[-1]['key'])
        for bad in (dict(keys=['nobody']), dict(start='nobody'), dict(start='sam')):
            with self.assertRaises(SystemExit): chartour.pick(r, **bad)


class Parse(unittest.TestCase):
    def test_a_good_body(self):
        f = chartour.parse(OK.format(k='fragile_suit') + REMOVED.format(k='fragile_suit'), 'fragile_suit')
        self.assertEqual((f['spawned_ms'], f['validation'], f['joints'], f['layout'], f['names_match']), (242, 'ok', 77, 'bc98a3ec', True))
        self.assertEqual((f['handlers'], f['physics'], f['collision_flag'], f['memory_delta_mb']), (2, 0, 0, 14.8))
        self.assertEqual((f['latch'], f['latch_ratio'], f['poses_written'], f['poses_refused'], f['poses_published']), ('ok', 0.975166, 469, 0, 478))
        self.assertTrue(f['removed']); self.assertIsNone(f['refused'])

    def test_gear_on_the_body_is_read_until_it_is_removed(self):
        gear = ('GEAR player 202 removed 7 pieces\nGEAR player 202 HLP_Hcuf: this body has no place for it (not drawn)\n'
                'GEAR player 202 6 pieces on the body\n'
                "GEARFIT player 202 HLP_Backpack on JNT_C_B_004_Spine (the joint): this porter's 0,22,-141 mm, the copy 0,22,-141 mm, off 0 mm\n"
                "GEARFIT player 202 HLP_Bbp on JNT_C_B_005_Spine (the joint): this porter's 5,43,232 mm, the copy 5,43,250 mm, off 18 mm\n")
        after = 'GEAR player 202 7 pieces on the body\nGEARFIT player 202 HLP_Bbp on X (the joint): this porter\'s 0,0,0 mm, the copy 0,0,0 mm, off 99 mm\n'
        f = chartour.parse(OK.format(k='fragile') + gear + REMOVED.format(k='fragile') + after, 'fragile')
        self.assertEqual((f['gear_pieces'], f['gear_unplaced'], f['gear_checks'], f['gear_off_mm']), (6, ['HLP_Hcuf'], 2, 18.0))
        f = chartour.parse(OK.format(k='fragile'), 'fragile')
        self.assertEqual((f['gear_pieces'], f['gear_unplaced'], f['gear_checks'], f['gear_off_mm']), (None, [], 0, None))

    def test_lines_of_another_key_are_not_taken(self):
        self.assertIsNone(chartour.parse(OK.format(k='cliff'), 'cliff_fbk')['validation'])


class TourRuns(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp()

    def test_ok_refused_load_failure_and_no_latch_each_get_their_verdict(self):
        fake = Fake({'a': OK, 'b': BAD_VALIDATION, 'c': LOAD_FAILED, 'd': NO_LATCH})
        t = tour(fake, 'abcd', self.tmp)
        self.assertEqual([r['verdict'] for r in t.records], ['ok', 'refused', 'refused', 'refused'])
        a, b = t.records[0], t.records[1]
        self.assertEqual((a['spawned_ms'], a['joints'], a['layout_same'], a['handlers'], a['physics'], a['memory_delta_mb'], a['latch_ratio'],
                          a['poses_written'], a['poses_refused']), (242, 77, True, 2, 0, 14.8, 0.975166, 469, 0))
        self.assertEqual((b['layout_same'], b['validation'], b['refused']), (False, 'refused', 'joint count differs; not tried again in this world; the player stays Sam'))
        self.assertIsNone(t.records[2]['validation'])
        self.assertFalse(t.crashed)

    def test_every_body_is_cleared_with_sam_and_both_games_are_checked(self):
        fake = Fake({'a': OK, 'b': OK}); tour(fake, 'ab', self.tmp)
        cmds = [w[-1] for s, w in fake.calls if w[0] == 'cmd']
        self.assertEqual(cmds, ['a', 'sam', 'b', 'sam'])
        self.assertTrue(all(s == 0 for s, w in fake.calls if w[0] == 'cmd'))
        self.assertEqual({s for s, w in fake.calls if w[0] == 'alive'}, {0, 1})

    def test_a_silent_body_times_out_and_the_tour_goes_on(self):
        fake = Fake({'a': 'CHARACTER begun a for player 202 (p)\n', 'a.sam': '', 'b': OK})
        t = tour(fake, 'ab', self.tmp, timeout=20, removed_wait=3)
        self.assertEqual([r['verdict'] for r in t.records], ['timeout', 'ok'])
        self.assertTrue(t.records[0]['removed_missing'])
        self.assertGreaterEqual(fake.now, 20)

    def test_a_dead_game_stops_the_tour_and_names_the_key(self):
        fake = Fake({'a': OK, 'b': OK, 'c': OK}, die='b')
        t = tour(fake, 'abc', self.tmp)
        self.assertEqual([(r['key'], r['verdict']) for r in t.records], [('a', 'ok'), ('b', 'crash')])
        self.assertEqual(t.crashed, 'b'); self.assertEqual(t.records[1]['dead_slots'], [1])
        self.assertNotIn('c', [w[-1] for s, w in fake.calls if w[0] == 'cmd'])
        data = json.loads((Path(self.tmp) / 'r.json').read_text())
        self.assertEqual(data['crashed'], 'b'); self.assertIn('1 crash', data['summary'])

    def test_a_game_that_dies_while_waiting_is_found_before_the_timeout(self):
        fake = Fake({'a': 'CHARACTER begun a for player 202 (p)\n'}, die='a')
        t = tour(fake, 'a', self.tmp, timeout=600)
        self.assertEqual(t.records[0]['verdict'], 'crash'); self.assertLess(fake.now, 30)

    def test_records_json_and_markdown(self):
        fake = Fake({'a': OK, 'b': BAD_VALIDATION}); tour(fake, 'ab', self.tmp)
        data = json.loads((Path(self.tmp) / 'r.json').read_text())
        self.assertEqual([r['key'] for r in data['records']], ['a', 'b']); self.assertEqual(data['summary'], '2 bodies: 1 ok, 1 refused')
        md = (Path(self.tmp) / 'r.md').read_text().splitlines()
        self.assertIn('verdict', md[0])
        self.assertIn('| a | A | 242 | ok | 77 | y | 2 | 0 | +14.8 | 0.9752 | 469 | 0 |  |  | ok |', md[2])
        self.assertIn('| b | B | 300 | refused | 61 | n | 0 | 3 |', md[3])

    def test_resume_keeps_the_rows_of_the_earlier_run_in_table_order(self):
        first = Fake({'a': OK, 'b': OK}, die='b'); t1 = tour(first, 'ab', self.tmp)
        second = Fake({'b': OK, 'c': OK})
        t2 = chartour.Tour(second.ds, second.log, rows('b', 'c'), Path(self.tmp) / 'r.json', sleep=second.sleep, clock=second.clock, say=lambda *_: None)
        t2.all_rows = rows('a', 'b', 'c'); t2.prior_records = json.loads((Path(self.tmp) / 'r.json').read_text())['records']
        t2.run()
        data = json.loads((Path(self.tmp) / 'r.json').read_text())
        self.assertEqual([(r['key'], r['verdict']) for r in data['records']], [('a', 'ok'), ('b', 'ok'), ('c', 'ok')])
        self.assertIsNone(data['crashed']); self.assertEqual([c for s, w in second.calls if w[0] == 'cmd' for c in w[-1:]], ['b', 'sam', 'c', 'sam'])

    def test_shots_only_for_bodies_that_validated(self):
        fake = Fake({'a': OK, 'b': BAD_VALIDATION}); t = tour(fake, 'ab', self.tmp, shots=True)
        self.assertEqual([w for s, w in fake.calls if w[0] == 'shot'], [('shot', 'chartour-a')])
        self.assertEqual(t.records[0]['shot'], 'chartour-a')

    def test_front_close_ups_put_slot_1_before_the_camera_first_and_only_for_good_bodies(self):
        fake = Fake({'a': OK, 'b': BAD_VALIDATION}); placed = []
        def front():
            placed.append(len(fake.calls)); return '1 2 3 heading 4'
        t = tour(fake, 'ab', self.tmp, shots=False, front=front)
        self.assertEqual([w for s, w in fake.calls if w[0] == 'shot'], [('shot', 'chartour-a-front')])   # --front alone takes pictures
        self.assertEqual(len(placed), 1)
        self.assertEqual(fake.calls[placed[0]], (0, ('shot', 'chartour-a-front')))   # placed, then the picture
        self.assertEqual((t.records[0]['placed'], t.records[1]['placed']), ('1 2 3 heading 4', None))

    def test_a_failed_placement_is_recorded_and_the_picture_still_taken(self):
        fake = Fake({'a': OK})
        def front(): raise ValueError('camera not unique')
        t = tour(fake, 'a', self.tmp, front=front)
        self.assertEqual(t.records[0]['placed'], 'not placed: camera not unique'); self.assertEqual(t.records[0]['shot'], 'chartour-a-front')


class FrontSpot(unittest.TestCase):
    """Where slot 1 stands for a close-up: along the camera's view on the ground, facing back at the camera."""
    def test_straight_ahead_and_facing_the_camera(self):
        # A camera at (10, 20, 5) looking along +y (view row (0, 1, 0)), right row +x.
        x, y, z, h = chartour.front_spot((10, 20, 5), [(1, 0, 0), (0, 1, 0), (0, 0, 1)], 3.0, 4)
        self.assertAlmostEqual(x, 10); self.assertAlmostEqual(y, 24); self.assertEqual(z, 3.0); self.assertAlmostEqual(h, 270)

    def test_a_tilted_view_is_flattened_and_the_side_moves_along_the_right_row(self):
        x, y, z, h = chartour.front_spot((0, 0, 2), [(0, -1, 0), (0.6, 0, -0.8), (0.8, 0, 0.6)], 0.0, 5, 1)
        self.assertAlmostEqual(x, 5); self.assertAlmostEqual(y, -1); self.assertAlmostEqual(h, 180)

    def test_a_view_straight_down_is_refused(self):
        with self.assertRaises(ValueError): chartour.front_spot((0, 0, 0), [(1, 0, 0), (0, 0, -1), (0, 1, 0)], 0, 4)


class Cli(unittest.TestCase):
    def run_tool(self, *a):
        return subprocess.run([sys.executable, '-B', str(KIT / 'chartour.py'), *a], capture_output=True, text=True, timeout=60, cwd=tempfile.gettempdir())

    def test_dry_lists_the_keys_without_a_game(self):
        r = self.run_tool('T', '--keys', 'cliff,fragile', '--dry')
        self.assertEqual(r.returncode, 0, r.stderr); self.assertIn('2 bodies: fragile cliff', r.stdout)

    def test_help_and_an_unknown_key(self):
        self.assertIn('chartour.py', self.run_tool('--help').stdout)
        self.assertNotEqual(self.run_tool('T', '--from', 'nobody', '--dry').returncode, 0)


if __name__ == '__main__':
    unittest.main()
