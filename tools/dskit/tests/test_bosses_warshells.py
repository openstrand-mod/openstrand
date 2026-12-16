"""Offline coverage for the bosses smoke's war shells acceptance (BOSSES_WARSHELLS=1 on a Cliff war replay): the dry plan
and its refusals, and the readers of the mod's WARSHELLS and THROWPROPS lines. The default replay path is unchanged."""
import ast
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import unittest
import smoketestenv  # noqa: F401  (a temporary DSKIT_CONFIG, before any kit module)

KIT = Path(__file__).resolve().parents[1] / 'kit'
SMOKE = KIT / 'bosses_smoke.py'
SOURCE = SMOKE.read_text()


def dry(**extra):
    env = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_', 'BOSSES_')) and k not in ('W', 'T', 'EV')}
    env['BOSSES_BASELINE_DIR'] = '/nonexistent/save-baselines'
    env.update(extra)
    return subprocess.run([sys.executable, '-B', str(SMOKE), 'example', '--dry'], env=env, capture_output=True, text=True, timeout=10)


def readers():
    tree = ast.parse(SOURCE)
    s = dict(re=re)
    for node in tree.body:
        if isinstance(node, ast.Assign) and any(getattr(t, 'id', '') in ('WARSHELLS_RX', 'WARDRAW_RX', 'WARHOLD_RX') for t in node.targets):
            exec(compile(ast.Module([node], []), 'bosses', 'exec'), s)
        if isinstance(node, ast.FunctionDef) and node.name in ('warshells_counts', 'wardraw_counts', 'warhold_counts'):
            exec(compile(ast.Module([node], []), 'bosses', 'exec'), s)
    return s


class Plan(unittest.TestCase):
    def test_war_plan(self):
        r = dry(BOSSES_REPLAY='292', BOSSES_WARSHELLS='1')
        self.assertEqual(r.returncode, 0, r.stderr)
        p = json.loads(r.stdout)
        self.assertEqual(p['stages'], ['room', 'replay_start', 'warshells'])
        self.assertEqual(p['warshells']['keys'], ['shot_sync', 'war_shells', 'war_shells_draw', 'war_shells_freeze'])
        self.assertTrue(p['warshells']['freeze'])
        for key in ('war_shells', 'war_shells_draw', 'war_shells_freeze', 'shot_sync'):
            self.assertIn(key, p['config_keys'])
        for name in ('launchers_fire_both', 'test_shell_burst_s1', 'war_drawn_s1', 'war_flights_s1', 'sent_shells_burst', 'no_crash_records',
                     'held_some', 'doubled_under_held', 'doubled_seen'):
            self.assertIn(repr(name), p['assertions'])

    def test_freeze_control(self):
        r = dry(BOSSES_REPLAY='292', BOSSES_WARSHELLS='1', BOSSES_WARSHELLS_FREEZE='0')
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertFalse(json.loads(r.stdout)['warshells']['freeze'])
        self.assertNotEqual(dry(BOSSES_REPLAY='292', BOSSES_WARSHELLS='1', BOSSES_WARSHELLS_FREEZE='no').returncode, 0)

    def test_default_replay_unchanged(self):
        r = dry(BOSSES_REPLAY='292')
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(json.loads(r.stdout)['stages'], ['room', 'replay_start', 'roles', 'hits'])

    def test_refusals(self):
        self.assertNotEqual(dry(BOSSES_WARSHELLS='1').returncode, 0)                                 # not a replay
        self.assertNotEqual(dry(BOSSES_REPLAY='287', BOSSES_WARSHELLS='1').returncode, 0)            # not a war
        self.assertNotEqual(dry(BOSSES_REPLAY='292', BOSSES_WARSHELLS='1', BOSSES_APPLIER='1').returncode, 0)
        self.assertNotEqual(dry(BOSSES_REPLAY='292', BOSSES_WARSHELLS='yes').returncode, 0)
        self.assertNotEqual(dry(BOSSES_REPLAY='292', BOSSES_WARSHELLS='1', BOSSES_WARSHELLS_WATCH='9999').returncode, 0)


class Readers(unittest.TestCase):
    def test_lines(self):
        s = readers()
        text = ('1 2 ab WARSHELLS fires 3 sent 1 samples 10 ended 1 burst 0 launchers 2 x\n'
                'WARSHELLS fires 30 sent 5 samples 300 ended 5 burst 4 launchers 6\n')
        self.assertEqual(s['warshells_counts'](text), dict(fires=30, sent=5, samples=300, ended=5, burst=4))
        self.assertIsNone(s['warshells_counts']('nothing'))
        line = ('THROWPROPS active 1 ready 1 begun 2 realized 2 placed 40 ended 1 unsupported 0 bad_owner 0 far 0 expired 0 cap_full 0 '
                'failed 0 lost 0 | war drawn 2 flights 2 bursts 1 burst_done 1 bursting 0 effects 5 looks 3 (exact 2) no_look 1\n')
        self.assertEqual(s['wardraw_counts'](line), dict(drawn=2, flights=2, bursts=1, done=1, bursting=0, effects=5, looks=3, exact=2, no_look=1))
        self.assertIsNone(s['wardraw_counts']('THROWPROPS active 1 ready 1\n'))
        hold = ('WARSHELLS fires 12 sent 4 samples 90 ended 4 burst 4 launchers 3 held 9 doubled 1 holding 2 heard 3 | not ours 8 unknown 0\n')
        self.assertEqual(s['warhold_counts'](hold), dict(fires=12, sent=4, held=9, doubled=1, holding=2, heard=3))
        self.assertEqual(s['warshells_counts'](hold), dict(fires=12, sent=4, samples=90, ended=4, burst=4))
        self.assertIsNone(s['warhold_counts']('WARSHELLS fires 30 sent 5 samples 300 ended 5 burst 4 launchers 6 | not ours 1\n'))   # v0.4.2's line


if __name__ == '__main__':
    unittest.main()
