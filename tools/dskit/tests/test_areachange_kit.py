"""Game-free checks of kit/areachange.py (the driver of the mod's `areachange` verb): the state parser, the outcome rule and the
`go` loop against a fake mod log that answers like the module does. No game, no Windows."""
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import testenv  # noqa: F401  (first: the settings the tests run under)

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import areachange  # noqa: E402

STATE = ('AREACHANGE state: area=200 pending=none valid=1 mgrstate=0 arg=-1,-1 arrival=0 session44c=0 gs=0x40000000000 '
         '(WaitCloseLoadingScreen) ls_shown=1 busy=0 settled=1')


class FakeGame:
    """A mod log that grows as the module's answers would, one script step per poll of the log."""

    def __init__(self, script):
        self.log, self.sent, self.script, self.now = 'old noise\n', [], list(script), 0.0

    def send(self, words):
        self.sent.append(words)
        if words[0] == 'state':
            self.log += STATE + '\n'
        elif words[0] == 'go':
            self.log += self.script.pop(0)

    def read(self):
        if self.sent and self.sent[-1][0] == 'go' and self.script and self.script[0].startswith('LATER'):
            self.log += self.script.pop(0)[5:]
        return self.log

    def sleep(self, s):
        self.now += s

    def clock(self):
        return self.now


def area(script):
    g = FakeGame(script)
    return areachange.Area('t', 0, read_log=g.read, send=g.send, sleep=g.sleep, clock=g.clock), g


GO = ('AREACHANGE go 100 asking; before: area=200 pending=none\nAREACHANGE go 200 -> 100 requested\n')


class Parse(unittest.TestCase):
    def test_state_fields(self):
        s = areachange.parse_state(STATE)
        self.assertEqual((s['area'], s['pending'], s['valid'], s['arrival'], s['session44c'], s['ls_shown'], s['busy'], s['settled']),
                         (200, None, 1, 0, 0, 1, 0, 1))
        self.assertEqual(s['arg'], [-1, -1])
        self.assertEqual(s['gs'], 0x40000000000)
        self.assertEqual(s['gs_bits'], ['WaitCloseLoadingScreen'])

    def test_a_step_line_and_unknown_values(self):
        s = areachange.parse_state('AREACHANGE step +1.2 s: area=?  pending=100 gs=? ls_shown=- busy=?')   # state tail of a step line
        self.assertEqual((s['pending'], s['busy'], s['ls_shown']), (100, None, None))
        self.assertIsNone(s['gs'])

    def test_outcome(self):
        self.assertEqual(areachange.outcome(['AREACHANGE arrived: 200 -> 100 after 12.3 s']), 'arrived')
        self.assertEqual(areachange.outcome(['AREACHANGE timed out: 200 -> 100 after 120.0 s']), 'timed out')
        self.assertEqual(areachange.outcome(['AREACHANGE go 100 refused: busy (a save or load); area=200']), 'refused')
        self.assertEqual(areachange.outcome(['AREACHANGE go 100 refused by the game (RequestAreaChange returned 0)']), 'refused')
        self.assertEqual(areachange.outcome(['AREACHANGE go refused: RequestAreaChange differs from the pinned build']), 'refused')
        self.assertEqual(areachange.outcome([]), 'no answer')
        self.assertEqual(areachange.outcome(['AREACHANGE step +1.0 s: area=200']), 'no answer')


class Go(unittest.TestCase):
    def test_a_go_that_arrives(self):
        a, g = area([GO + 'AREACHANGE accept pressed after the screen waited 2500 ms\nAREACHANGE arrived: 200 -> 100 after 31.0 s, accept pressed; area=100\n'])
        r = a.go(100)
        self.assertTrue(r['ok'])
        self.assertEqual(r['outcome'], 'arrived')
        self.assertTrue(r['accept_pressed'])
        self.assertEqual(g.sent[1], ['go', '100'])
        self.assertEqual(r['before']['area'], 200)

    def test_noaccept_is_sent(self):
        a, g = area([GO + 'AREACHANGE arrived: 200 -> 100 after 5.0 s, accept not asked for; area=100\n'])
        r = a.go(100, accept=False)
        self.assertEqual(g.sent[1], ['go', '100', 'noaccept'])
        self.assertFalse(r['accept_pressed'])

    def test_a_refused_go_stops_at_once(self):
        a, g = area(['AREACHANGE go 100 refused: the area manager is mid-change (pending 300); area=200\n'])
        r = a.go(100)
        self.assertFalse(r['ok'])
        self.assertEqual(r['outcome'], 'refused')
        self.assertLess(g.now, 5)

    def test_an_unanswered_go_says_so_after_the_wait(self):
        a, g = area([''])
        r = a.go(100)
        self.assertEqual(r['outcome'], 'no answer')
        self.assertGreaterEqual(g.now, 20)

    def test_a_go_that_never_ends_times_out_in_the_kit(self):
        a, g = area([GO])
        r = a.go(100, timeout=30)
        self.assertEqual(r['outcome'], 'no answer')
        self.assertGreaterEqual(g.now, 30)

    def test_only_this_gos_own_lines_count(self):
        old = 'AREACHANGE go 100 asking; before: x\nAREACHANGE arrived: 300 -> 200 after 9.0 s, accept pressed; y\n'
        a, g = area([GO])
        g.log += old
        r = a.go(100, timeout=10)
        self.assertEqual(r['outcome'], 'no answer')   # the earlier go's `arrived` is not this go's


class Tool(unittest.TestCase):
    def run_tool(self, *args):
        return subprocess.run([sys.executable, '-B', str(KIT / 'areachange.py'), *args], capture_output=True, text=True, timeout=60, cwd=tempfile.gettempdir())

    def test_usage(self):
        for flag in ('--help', '-h'):
            d = self.run_tool(flag)
            self.assertEqual(d.returncode, 0)
            self.assertIn('areachange.py', d.stdout)
        d = self.run_tool()
        self.assertEqual(d.returncode, 2)
        d = self.run_tool('t', '0', 'go')
        self.assertEqual(d.returncode, 2)
        d = self.run_tool('t', '0', 'go', 'x')
        self.assertEqual(d.returncode, 2)

    def test_storyplay_lists_the_verb(self):
        import storyplay
        self.assertIn('area SLOT VERB', storyplay.__doc__)


if __name__ == '__main__':
    unittest.main()
