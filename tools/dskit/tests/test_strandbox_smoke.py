"""Offline coverage for the strandbox smoke (the mod's job editor, live): its plan and switches, the readers of the mod's
STRANDBOX and JOB lines, the saved draft's check, its registration."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import atexit as _atexit, json as _json, shutil as _shutil, tempfile as _tf  # noqa: E402
_HOME = _tf.mkdtemp(prefix='dskit-test-'); _atexit.register(_shutil.rmtree, _HOME, True)   # settings of the tests: state in a temp folder
CFG = os.path.join(_HOME, 'dskit.json'); open(CFG, 'w').write(_json.dumps(dict(state=os.path.join(_HOME, 'state'))))
os.environ['DSKIT_CONFIG'] = CFG
import strandbox_smoke as smoke  # noqa: E402

SMOKE = KIT / 'strandbox_smoke.py'


def run(*args, cwd=None, **extra):
    env = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_', 'STRANDBOX_')) and k not in ('W', 'T', 'EV')}
    env.update(extra)
    return subprocess.run([sys.executable, '-B', str(SMOKE), *args], env=env, cwd=cwd, capture_output=True, text=True, timeout=10)


class Plan(unittest.TestCase):
    def test_plan_needs_no_session_and_writes_nothing(self):
        with tempfile.TemporaryDirectory() as folder:
            for args in (['--help'], ['example', '--dry'], ['--plan']):
                with self.subTest(args=args):
                    r = run(*args, cwd=folder)
                    self.assertEqual(r.returncode, 0, r.stderr)
                    if args != ['--help']:
                        plan = json.loads(r.stdout)
                        self.assertEqual((plan['feature'], plan['copies'], plan['baseline']), ('strandbox', 1, 'ep3-28h'))
                        self.assertTrue(plan['config']['strandbox'] and plan['config']['jobs'] and plan['config']['debug_menu'])
                        self.assertTrue(plan['writes_game'] and plan['soft_steps'] and not plan['live_verified'])
                        self.assertIn('mod_has_strandbox', plan['pass_requires'])
            self.assertEqual(list(Path(folder).iterdir()), [])

    def test_switches(self):
        self.assertEqual(json.loads(run('--dry', STRANDBOX_MOVE='goto').stdout)['settings']['move'], 'goto')
        self.assertNotEqual(run('--dry', STRANDBOX_MOVE='fly').returncode, 0)
        self.assertNotEqual(run('--dry', STRANDBOX_SEGMENTS='2').returncode, 0)
        plan = json.loads(run('--dry', STRANDBOX_SEGMENTS='4').stdout)
        self.assertEqual(sum('muleat 1 (where)' in s for s in plan['steps']), 1)

    def test_open_ground_first(self):
        plan = json.loads(run('--dry').stdout)
        self.assertEqual(plan['settings']['open_at'], [1145.0, 295.0, 165.0])
        self.assertTrue(any(s.startswith('goto [1145.0, 295.0, 165.0]') for s in plan['steps']))
        self.assertLess(next(i for i, s in enumerate(plan['steps']) if s.startswith('goto')), next(i for i, s in enumerate(plan['steps']) if 'rec start' in s))
        self.assertEqual(json.loads(run('--dry', STRANDBOX_OPEN_AT='10,20,30').stdout)['settings']['open_at'], [10.0, 20.0, 30.0])
        self.assertNotEqual(run('--dry', STRANDBOX_OPEN_AT='nowhere').returncode, 0)
        self.assertTrue(any('countdown' in s and 'running' in s for s in plan['steps']))
        self.assertTrue(any(s.startswith('edit back when the dry run is still on') for s in plan['steps']))

    def test_a_live_run_needs_a_tag(self):
        self.assertNotEqual(run().returncode, 0)
        self.assertNotEqual(run('bad tag!').returncode, 0)


class Readers(unittest.TestCase):
    LOG = '\n'.join([
        'STRANDBOX on: F7 -> Strandbox',
        'STRANDBOX new: new job: start here; record a line (Line) or drop checkpoints (Points)',
        'STRANDBOX cp 8: checkpoint 1 (c1) here, 8 m',
        'STRANDBOX boss 4 2 1 30 0: refused: titan boss trap: needs the open-world spawner',
        'STRANDBOX rec stop: line recorded: 34 m, 6 points',
        'STRANDBOX copied DSJ1-ABCDE-12345',
        'JOB posted puppet.cargo mulereinforce 2 10 20 30',
        'JOB result finished 31200 ms',
        'STRANDBOX dry run finished in 0:31.2',
        'JOB published abcdefghjk23 v1 digest ' + '0' * 32 + ' (Strandbox)',
    ])

    def test_edit_results(self):
        self.assertEqual(smoke.edit_result(self.LOG, 'cp 8'), 'checkpoint 1 (c1) here, 8 m')
        self.assertTrue(smoke.refused(smoke.edit_result(self.LOG, 'boss 4 2 1 30 0')))
        self.assertTrue(smoke.refused(smoke.edit_result(self.LOG, 'area 8')))   # never said: refused
        self.assertFalse(smoke.refused(smoke.edit_result(self.LOG, 'new')))

    def test_line_copy_dry_publish(self):
        self.assertEqual(smoke.recorded_metres(self.LOG), (34, 6))
        self.assertEqual(smoke.copied(self.LOG), 'DSJ1-ABCDE-12345')
        self.assertEqual(smoke.dry_run(self.LOG), 'finished in 0:31.2')
        self.assertEqual(smoke.result(self.LOG)['state'], 'finished')
        self.assertEqual(smoke.posted(self.LOG), ['puppet.cargo mulereinforce 2 10 20 30'])
        self.assertEqual(smoke.published(self.LOG)['id'], 'abcdefghjk23')
        self.assertIsNone(smoke.published('JOB published abcdefghjk23 v1 digest ' + '0' * 32))   # not the editor's

    def test_document(self):
        doc = dict(name='Smoke box', checkpoints=[{}, {}], areas=[{}], route={'points': 'DSR1-X'}, finish={'at': [0, 0, 0]},
                   triggers=[dict(do=[dict(message='Strandbox smoke.', where='team')]), dict(do=[dict(mule_trap=dict(count=2), where='self')])])
        self.assertTrue(smoke.document_ok(doc))
        self.assertFalse(smoke.document_ok(dict(doc, checkpoints=[{}])))
        self.assertFalse(smoke.document_ok(dict(doc, triggers=doc['triggers'][:1])))
        self.assertFalse(smoke.document_ok(None))


class Registration(unittest.TestCase):
    def test_dskit_registers_it(self):
        self.assertIn('[strandbox]="strandbox_smoke.py 9sb"', (KIT / 'dskit').read_text())


if __name__ == '__main__':
    unittest.main()
