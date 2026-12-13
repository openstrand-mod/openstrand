"""Game-free checks of kit/cutwatch_place.py: the leader's plan line, the status line, the places near and far, the room command and the
refusals. No game, no Windows."""
import contextlib
import io
import json
import sys
import unittest
from pathlib import Path

import testenv  # noqa: F401  (first: the settings the tests run under)

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import cutwatch_place as cp  # noqa: E402

PLAN = ('[1] CUTFOLLOW leader: plan for cs02_s03300 (play fact) said to the others at area 3 (100.5, -20.0, 30.0)\n'
        '[2] CUTFOLLOW leader: plan for cs02_s04000 (play fact) said to the others at area 3 (200.0, 5.0, 7.0) (a private room\'s guard holds: nobody is moved to it)\n')
STATUS = 'CUTWATCH mode=near server_rule=players own=near metres=120 short_s=15 follow=1 guard=none fade=on covers=2 undone=1 retried=2 ground=1 undo=1\n'


def run(argv, logs=None, sent=None):
    out = io.StringIO()
    with contextlib.redirect_stdout(out):
        rc = cp.main(argv, read_log=lambda slot: (logs or {}).get(slot, ''), send=lambda words: sent.append(words) if sent is not None else None)
    return rc, (json.loads(out.getvalue()) if out.getvalue().startswith('{') else out.getvalue())


class Place(unittest.TestCase):
    def test_status_with_a_guard_reason(self):
        # the mod writes the guard's reason in words (live run 2026-12-13, the follower in its private room)
        line = 'CUTWATCH mode=near server_rule=players own=near metres=120 short_s=15 follow=1 guard=this game is in its private room fade=untried covers=0\n'
        s = cp.parse_status(STATUS + line)
        self.assertEqual((s['guard'], s['fade'], s['covers'], s['metres']), ('this game is in its private room', 'untried', 0, 120))
        self.assertEqual(cp.parse_status(STATUS)['guard'], 'none')

    def test_last_plan_is_the_newest(self):
        self.assertEqual(cp.last_plan(PLAN), {'row': 'cs02_s04000', 'area': 3, 'pos': [200.0, 5.0, 7.0]})
        self.assertIsNone(cp.last_plan('nothing'))

    def test_near_and_far_are_east_of_the_plan(self):
        p = {'row': 'r', 'area': 3, 'pos': [100.0, 1.0, 2.0]}
        self.assertEqual(cp.target('near', p), [120.0, 1.0, 2.0, 0.0])
        self.assertEqual(cp.target('far', p, 120), [300.0, 1.0, 2.0, 0.0])
        self.assertEqual(cp.target('far', p, 500), [680.0, 1.0, 2.0, 0.0])
        self.assertIsNone(cp.target('far', p, 0))          # no limit: nothing is far
        self.assertIsNone(cp.target('near', None))

    def test_far_is_beyond_and_near_within_any_default(self):
        p = {'row': 'r', 'area': 3, 'pos': [0.0, 0.0, 0.0]}
        self.assertLessEqual(cp.target('near', p)[0], cp.DEFAULT_METRES)
        self.assertGreater(cp.target('far', p)[0], cp.DEFAULT_METRES)

    def test_room_needs_no_plan(self):
        self.assertEqual(cp.commands('room', None), [['puppet.cargo', 'privateroom', '1']])

    def test_main_sends_the_place_to_the_follower(self):
        sent = []
        rc, out = run(['t', '1', 'far', '--metres', '100'], {0: PLAN}, sent)
        self.assertEqual(rc, 0)
        self.assertEqual(sent, [['puppet.ride', 'place', '380.0', '5.0', '7.0', '0.0']])
        self.assertTrue(out['ok'] and out['where'] == 'far')

    def test_main_refuses_without_a_plan_or_a_limit(self):
        sent = []
        rc, out = run(['t', '1', 'near'], {0: 'no plan here'}, sent)
        self.assertEqual((rc, sent, out['ok']), (1, [], False))
        rc, out = run(['t', '1', 'far', '--metres', '0'], {0: PLAN}, sent)
        self.assertEqual((rc, sent, out['why']), (1, [], 'far needs a distance above 0'))

    def test_status_is_parsed(self):
        sent = []
        rc, out = run(['t', '1', 'status'], {1: STATUS}, sent)
        self.assertEqual(rc, 0)
        self.assertEqual(sent, [['puppet.cargo', 'cutwatch', 'status']])
        self.assertEqual(out['status']['mode'], 'near')
        self.assertEqual(out['status']['covers'], 2)
        self.assertEqual((out['status']['undone'], out['status']['retried'], out['status']['ground']), (1, 2, True))
        self.assertEqual(run(['t', '1', 'status'], {1: ''})[0], 1)

    def test_usage(self):
        self.assertEqual(run(['t', '1', 'sideways'])[0], 2)


if __name__ == '__main__':
    unittest.main()
