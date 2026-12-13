"""Game-free checks of the watching switches of the order gate smoke (ORDERGATE_WATCH=fade|move|room, kit/ordergate_smoke.py): the
settings, the recipe rewrite for the moved and the room check, and the judges of the follower's log (the fade cycle, the moved follow, the
room guard), each with the failure it must catch. No game, no Windows."""
import json
import subprocess
import sys
import unittest
from pathlib import Path

import smoketestenv  # noqa: F401  (a temporary DSKIT_CONFIG, before any kit module)

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import ordergate_smoke as og  # noqa: E402

WIDE = {'ORDERGATE_MODE': 'wide'}


def cycle(extra=(), hold_wait=False, last=0):
    lines = ['MOVEFADE cover #1 (a test): the screen cut to black; faded in after 0.7 s', 'MOVEFADE state 2 (black)']
    if hold_wait:
        lines.append('MOVEFADE cover #1 (a test, held): still black: the player view is down; the fade in waits for it')
    lines += list(extra)
    lines += ['MOVEFADE cover #1 (a test): FadeInScreen 0.72 s after the move', 'MOVEFADE state 3 (fading in)', 'MOVEFADE state %d (%s)' % (last, og.FADE_WORDS.get(last, '?'))]
    return '\n'.join(lines) + '\n'


class Settings(unittest.TestCase):
    def test_switch_values(self):
        for w in ('', 'fade', 'move', 'room'):
            self.assertEqual(og.settings(dict(WIDE, ORDERGATE_WATCH=w))['watch'], w)
        with self.assertRaises(ValueError):
            og.settings(dict(WIDE, ORDERGATE_WATCH='sideways'))
        with self.assertRaises(ValueError):
            og.settings({'ORDERGATE_WATCH': 'fade'})           # lease mode has no order16 recipe
        with self.assertRaises(ValueError):
            og.settings(dict(WIDE, ORDERGATE_FADE_HOLD='31'))
        with self.assertRaises(ValueError):
            og.settings(dict(WIDE, ORDERGATE_MOVE_AT='1,2'))
        s = og.settings(dict(WIDE, ORDERGATE_WATCH='move', ORDERGATE_MOVE_AT='-2000, -450, 140', ORDERGATE_WATCH_METRES='90'))
        self.assertEqual((s['move_at'], s['watch_metres']), ([-2000.0, -450.0, 140.0], 90))

    def test_default_move_point_is_a_known_place_far_away_and_the_move_check_has_no_limit(self):
        import math
        places = {}
        for line in (KIT.parents[2] / 'data' / 'story' / 'places.txt').read_text().splitlines():
            f = line.split('#')[0].split()
            if len(f) == 5:
                places[f[0]] = [float(v) for v in f[2:]] + [f[1]]
        self.assertEqual(og.MOVE_AT_DEFAULT, places['ckc'][:3])         # the game's own transform of a delivery point
        self.assertEqual(places['ckc'][3], '100')                         # the area the order16 trigger is in (places.txt: Capital / Port Knot City)
        self.assertGreater(math.hypot(og.MOVE_AT_DEFAULT[0] + 1935.0, og.MOVE_AT_DEFAULT[1] + 503.0), 500)
        self.assertEqual(og.settings(dict(WIDE, ORDERGATE_WATCH='move'))['watch_metres'], 0)
        self.assertIsNone(og.settings(dict(WIDE, ORDERGATE_WATCH='room'))['watch_metres'])
        self.assertEqual(og.settings(dict(WIDE, ORDERGATE_WATCH='move', ORDERGATE_WATCH_METRES='300'))['watch_metres'], 300)

    def test_plan_names_the_switch(self):
        env = dict(__import__('os').environ, ORDERGATE_MODE='wide', ORDERGATE_WATCH='room')
        out = subprocess.run([sys.executable, str(KIT / 'ordergate_smoke.py'), '--dry'], capture_output=True, text=True, env=env, timeout=120)
        self.assertEqual(out.returncode, 0, out.stderr[-500:])
        plan = json.loads(out.stdout)
        self.assertEqual(plan['watch'], 'room')
        self.assertIn('cutscene_watch', json.dumps(plan.get('configuration', plan)))


class Steps(unittest.TestCase):
    def steps(self, watch):
        s = og.settings(dict(WIDE, ORDERGATE_WATCH=watch))
        return s, og.wide_recipe_steps(s)

    def test_move_keeps_the_follower_far_and_drops_its_place(self):
        s, steps = self.steps('move')
        mine = [x for x in steps if x['slots'] == [s['follower_slot']]]
        self.assertFalse([x for x in mine if x['type'] == 'place'])
        holds = [x for x in mine if x['type'] == 'hold']
        self.assertEqual(len(holds), 1)
        self.assertEqual(holds[0]['at'][:3], og.MOVE_AT_DEFAULT)

    def test_room_leaves_the_follower_out_of_the_recipe(self):
        s, steps = self.steps('room')
        self.assertTrue(steps)
        self.assertFalse([x for x in steps if s['follower_slot'] in x['slots']])
        self.assertTrue([x for x in steps if x['type'] == 'cutscene_wait'])     # the leader's still waits for its own cutscene

    def test_default_and_fade_leave_the_recipe_alone(self):
        for w in ('', 'fade'):
            s, steps = self.steps(w)
            self.assertTrue([x for x in steps if x['type'] == 'place' and x['slots'] == [s['follower_slot']]])


class FadeCycle(unittest.TestCase):
    def test_a_clean_cycle(self):
        r = og.fade_cycle(cycle())
        self.assertTrue(r['ok'], r)
        self.assertEqual(r['states'], [2, 3, 0])

    def test_a_screen_left_black_fails(self):
        r = og.fade_cycle(cycle(last=2))
        self.assertFalse(r['returned'] or r['ok'])
        self.assertFalse(og.fade_cycle('MOVEFADE cover #1 (a test): the screen cut to black; faded in after 0.7 s\nMOVEFADE state 2 (black)\n')['ok'])

    def test_a_fade_in_that_did_not_take_fails(self):
        text = cycle(['MOVEFADE cover #1 (a test): NOT faded in: the fade in did not take 6 times'])
        r = og.fade_cycle(text)
        self.assertTrue(r['bad'] and not r['ok'])

    def test_no_cover_or_a_missing_fade_fails(self):
        self.assertFalse(og.fade_cycle('MOVEFADE unavailable: a pin differs; moves are made without the fade\n')['ok'])
        self.assertFalse(og.fade_cycle('MOVEFADE no fade here\n')['ok'])
        self.assertFalse(og.fade_cycle('')['ok'])
        self.assertFalse(og.fade_cycle(cycle().replace('; faded in after 0.7 s', ' (no fade came up)'))['cut_to_black'])

    def test_a_held_view_makes_the_fade_in_wait(self):
        held = 'MOVEFADE cover #1 (a test, held): the screen cut to black; faded in after 0.7 s\nMOVEFADE state 2 (black)\n' \
               'MOVEFADE cover #1 (a test, held): still black: the player view is down; the fade in waits for it\n' \
               'MOVEFADE cover #1 (a test, held): FadeInScreen 12.30 s after the move\nMOVEFADE state 3 (fading in)\nMOVEFADE state 0 (none)\n'
        self.assertTrue(og.fade_cycle(held, hold=12, why='a test, held')['ok'])
        early = held.replace('12.30', '0.72')                  # faded in while the view was meant to be down: the hold did not hold
        self.assertFalse(og.fade_cycle(early, hold=12, why='a test, held')['ok'])
        silent = held.replace('MOVEFADE cover #1 (a test, held): still black: the player view is down; the fade in waits for it\n', '')
        self.assertFalse(og.fade_cycle(silent, hold=12, why='a test, held')['ok'])


MOVED = ('CUTFOLLOW Sam is moved to the cutscene cs02_s03300 so its scene streams in\n'
         "MOVEFADE cover #1 (a friend's cutscene): the screen cut to black; faded in after 0.7 s\nMOVEFADE state 2 (black)\n"
         "MOVEFADE cover #1 (a friend's cutscene): FadeInScreen 0.71 s after the move\nMOVEFADE state 3 (fading in)\nMOVEFADE state 0 (none)\n"
         'CUTFOLLOW this game starts cs02_s03300 by its play fact\nCUTFOLLOW the cutscene cs02_s03300 began here\n')


class MoveRun(unittest.TestCase):
    def test_a_moved_follow_passes(self):
        r = og.move_run(MOVED)
        self.assertEqual(r['status'], 'moved')
        self.assertTrue(r['ok'], r)

    def test_a_move_without_the_fade_fails(self):
        r = og.move_run(MOVED.split('MOVEFADE')[0] + 'MOVEFADE unavailable: a pin differs; moves are made without the fade\n'
                        'CUTFOLLOW the cutscene cs02_s03300 began here\n')
        self.assertEqual(r['status'], 'moved')
        self.assertFalse(r['ok'])

    def test_a_fade_before_the_pull_or_never_back_fails(self):
        lines = MOVED.splitlines(True)
        swapped = ''.join(lines[1:3] + lines[:1] + lines[3:])
        self.assertFalse(og.move_run(swapped)['ok'])
        self.assertFalse(og.move_run(MOVED.replace('MOVEFADE state 0 (none)\n', '').replace('MOVEFADE state 3 (fading in)\n', ''))['ok'])   # never faded back (the fade-in state is gone too)

    def test_a_fade_in_that_the_cutscene_began_over_is_returned(self):
        dim = MOVED.replace('MOVEFADE state 0 (none)\n', '')           # the log ends at 'fading in' and the cutscene began (the live move run)
        self.assertEqual(og.move_run(dim)['states'][-1], 3)
        self.assertTrue(og.move_run(dim)['ok'])
        self.assertFalse(og.move_run(dim.replace('CUTFOLLOW the cutscene cs02_s03300 began here\n', ''))['ok'])   # dim and nothing began: not accepted
        stuck = dim + "MOVEFADE cover #1 (a friend's cutscene): NOT settled: still fading in 20.00 s after the fade in\n"
        self.assertFalse(og.move_run(stuck)['ok'])                                                            # the cover itself says it did not settle
        back = dim + "MOVEFADE cover #1 (a friend's cutscene): the screen is back (state none) 3.10 s after the fade in\n"
        self.assertTrue(og.move_run(back)['ok'])

    def test_the_causes_of_no_move(self):
        self.assertEqual(og.move_run('CUTFOLLOW this game starts cs02_s03300 by its play fact\n')['status'], 'no_pull_started')
        self.assertEqual(og.move_run('CUTFOLLOW told: Host Sam started a cutscene 140 m north. You keep playing.\n')['status'], 'told')
        self.assertEqual(og.move_run('')['status'], 'no_pull')


ROOM = ('CUTWATCH move guard on: this game is in its private room; no automatic move\n'
        "CUTFOLLOW held: cs02_s03300: no move: a private room's guard holds\n")


class RoomRun(unittest.TestCase):
    def test_the_guard_holds(self):
        r = og.room_run(ROOM)
        self.assertTrue(r['ok'] and r['held_by_guard'], r)

    def test_a_move_in_the_room_fails(self):
        self.assertFalse(og.room_run(ROOM + MOVED)['ok'])
        self.assertFalse(og.room_run(ROOM + "MOVEFADE cover #1 (a friend's cutscene): the screen cut to black; faded in after 0.7 s\n")['ok'])
        self.assertFalse(og.room_run(ROOM + 'CUTFOLLOW the cutscene cs02_s03300 began here\n')['ok'])

    def test_no_guard_line_fails(self):
        self.assertFalse(og.room_run('')['ok'])


if __name__ == '__main__':
    unittest.main()
