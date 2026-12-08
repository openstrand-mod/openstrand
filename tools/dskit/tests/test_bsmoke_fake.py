"""The fake-game harness itself (bsmoke_fake.py), proven on the existing contracts smoke."""
import sys
import unittest
import smoketestenv  # noqa: F401  (a temporary DSKIT_CONFIG, before any kit module)
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from bsmoke_fake import World, run_smoke


def contracts_world():
    w = World()
    state = {'strand': []}
    def set_strand(w, body, token):
        state['strand'] = body['add']; w.logs['trace'] += '/setStrand\n'; return {}
    def relationships(w, body, token):
        w.logs['trace'] += '/getRelationships\n'; return {'strand': [{'uid': u} for u in state['strand']]}
    w.logs['trace'] = ''
    w.route('POST', r'/gate/e/setStrand', set_strand)
    w.route('POST', r'/gate/e/getRelationships', relationships)
    w.route('GET', r'/coop/contracts', lambda w, b, t: {'on': True, 'contracts': [{'id': u} for u in state['strand']]})
    return w


class Harness(unittest.TestCase):
    def test_a_passing_world_passes_and_runs_the_shared_ending(self):
        report, code = run_smoke('contracts', contracts_world())
        self.assertEqual(code, 0, report)
        self.assertTrue(report['pass'] and report['crash_records_clean'])

    def test_a_missing_server_answer_fails_the_smoke(self):
        w = contracts_world()
        w.http_rules = [r for r in w.http_rules if 'contracts' not in r[1].pattern]
        report, code = run_smoke('contracts', w)
        self.assertEqual(code, 1)
        self.assertIn('error', report)

    def test_a_failed_ending_check_fails_the_smoke(self):
        w = contracts_world(); w.ending_ok = False
        self.assertEqual(run_smoke('contracts', w)[1], 1)

    def test_a_dead_game_fails_the_smoke(self):
        w = contracts_world(); w.alive = False
        self.assertEqual(run_smoke('contracts', w)[1], 1)


if __name__ == '__main__':
    unittest.main()
