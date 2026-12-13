"""Offline coverage for the body-recovery smoke: its plan, its judge (log lines and status) and its registration (no game)."""
import json
import os
import re
import subprocess
import sys
import unittest
from pathlib import Path

import smoketestenv  # noqa: F401  (temporary DSKIT_CONFIG, before any kit import)

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import bodyrecover_rules as rules  # noqa: E402
import feature_smoke  # noqa: E402

SMOKE = KIT / 'bodyrecover_smoke.py'
STATUS_OK = {'others': {'shown': 1, 'bodies': 1, 'troubled': 0}}
STATUS_GONE = {'others': {'shown': 0, 'bodies': 1, 'troubled': 1}}


def run(*args, **extra):
    env = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_', 'BODYRECOVER_'))}
    env.update(extra)
    return subprocess.run([sys.executable, '-B', str(SMOKE), *args], env=env, capture_output=True, text=True, timeout=20)


class Plan(unittest.TestCase):
    def test_plan_names_the_verbs_the_stages_and_the_checks(self):
        out = run('example', '--dry')
        self.assertEqual(out.returncode, 0, out.stderr)
        plan = json.loads(out.stdout)
        self.assertEqual(plan['feature'], 'bodyrecover')
        commands = ' '.join(plan['commands'])
        for verb in ("'failplace'", "'failcreate'", "'key ESC 120'", "'gear', '9'"):
            self.assertIn(verb, commands)
        for stage in ('see', 'place', 'create', 'pause', 'long', 'clean'):
            self.assertIn(stage, plan['stages'])
        for name in ("'place_gone'", "'place_back'", "'place_failed_said_once_with_5s'", "'create_made_again'", "'pause_wait_does_not_run'"):
            self.assertIn(name, plan['assertions'])

    def test_registered(self):
        table = (KIT / 'dskit').read_text()
        self.assertIn('[bodyrecover]="bodyrecover_smoke.py 9br"', table)
        self.assertIn(' bodyrecover ', re.search(r'FEATURE_SMOKES="([^"]*)"', table).group(1))
        self.assertIn('bodyrecover', feature_smoke.FEATURES)
        self.assertIn('bodyrecover', feature_smoke.GROUP_BATCH)

    def test_the_wait_judged_is_the_mods(self):
        header = (KIT.parents[2] / 'mod' / 'retry.h').read_text()
        found = re.search(r'seconds\[\]=\{([^}]*)\}', header)
        self.assertTrue(found, 'retry.h no longer shows its waits: update bodyrecover_rules.WAITS')
        self.assertEqual(tuple(int(x) for x in found[1].split(',')), rules.WAITS)
        self.assertIn('RetryTicksPerSecond=20', header)


class Judge(unittest.TestCase):
    PLACE = "BODY lab: the next 1 placements of other players' bodies fail\nBODY placement failed (forced_failure); trying again in 5 s\n"

    def test_waits_grow_and_cap(self):
        self.assertEqual([rules.wait_for(n) for n in (0, 1, 2, 3, 4, 5, 6, 40)], [5, 5, 30, 60, 120, 300, 300, 300])

    def test_log_lines(self):
        text = self.PLACE.replace('\n', '\r\n') + 'BODY placement works again: a body that failed to be placed is shown\n'
        self.assertEqual(rules.placement_failures(text), [('forced_failure', 5)])
        self.assertTrue(rules.placement_recovered(text) and rules.LAB_PLACE.search(rules.clean(text)))
        self.assertFalse(rules.placement_recovered(self.PLACE))
        create = ('BODY own body removed\nBODY creation refused\nBODY creation refused\n'
                  'BODY creation refused; giving up for now, the resident double is used; trying again in 5 s\n'
                  'BODY trying to make the body again\nBODY creation works again\n')
        self.assertEqual(rules.creation_refusals(create), [None, None, 5])
        self.assertTrue(rules.creation_recovered(create) and rules.BODY_REMOVED.search(create))
        self.assertEqual(rules.creation_refusals('BODY creation refused; giving up for now, the resident double is used; trying again in 30 s\n'), [30])
        # the game writes these through the others' log, with its prefix (live run 2026-12-13): the same lines
        others = ''.join('OTHERS ' + line + '\n' for line in (self.PLACE + 'BODY placement works again: shown\n' + create).splitlines() if line)
        self.assertEqual(rules.placement_failures(others), [('forced_failure', 5)])
        self.assertTrue(rules.placement_recovered(others) and rules.creation_recovered(others) and rules.BODY_REMOVED.search(others))
        self.assertEqual(rules.creation_refusals(others), [None, None, 5])

    def test_status(self):
        self.assertEqual(rules.bodies(STATUS_OK), (1, 1, 0))
        self.assertTrue(rules.is_back(STATUS_OK) and not rules.is_gone(STATUS_OK))
        self.assertTrue(rules.is_gone(STATUS_GONE) and not rules.is_back(STATUS_GONE))
        self.assertFalse(rules.is_gone({'others': {'shown': 0, 'bodies': 0, 'troubled': 0}}))   # never made: not a failure the mod retries
        self.assertIsNone(rules.bodies({}))
        self.assertFalse(rules.is_gone({}) or rules.is_back({}))

    def test_pause_verdict(self):
        ok, _ = rules.pause_verdict(self.PLACE, STATUS_GONE, STATUS_GONE)
        self.assertTrue(ok)
        self.assertFalse(rules.pause_verdict(self.PLACE + 'BODY placement works again: x\n', STATUS_GONE, STATUS_GONE)[0])   # the log says it ran
        self.assertFalse(rules.pause_verdict(self.PLACE, STATUS_OK, STATUS_GONE)[0])                                       # the memory says it ran
        self.assertTrue(rules.pause_verdict(self.PLACE, None, None)[0])                                                      # nothing readable: no evidence against
        self.assertTrue(rules.paused('UI state: paused flags=PauseMenu page=3:x') and not rules.paused('UI state: gameplay flags=none'))
        self.assertEqual(rules.last_ui('a\nUI state: gameplay\nb\nUI state: busy\n'), 'UI state: busy')


class Mod(unittest.TestCase):
    def test_the_status_carries_the_fields_the_judge_reads(self):
        source = (KIT.parents[2] / 'mod' / 'mod.cpp').read_text()
        self.assertIn('\\"troubled\\":', source)
        self.assertIn('\\"shown\\":', source)

    def test_the_log_lines_are_the_mods(self):
        double = (KIT.parents[2] / 'mod' / 'double.cpp').read_text()
        network = (KIT.parents[2] / 'mod' / 'mod_runtime_network.cpp').read_text()
        for needle in ('BODY placement failed (', '); trying again in ', 'BODY placement works again', 'BODY creation refused', 'BODY creation works again', 'giving up for now'):
            self.assertIn(needle, double)
        self.assertIn("BODY lab: the next ", network)
        self.assertIn('(place?" placements":" creations")', network)


if __name__ == '__main__':
    unittest.main()
