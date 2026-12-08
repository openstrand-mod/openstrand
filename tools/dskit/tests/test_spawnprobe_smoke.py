"""Offline coverage for the spawnprobe smoke (open-world spawner reads at a few places): its plan, its places, its
summary of a spawners_read.py result, its read wrapper, its registration."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from types import SimpleNamespace

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import atexit as _atexit, json as _json, shutil as _shutil, tempfile as _tf  # noqa: E402
_HOME = _tf.mkdtemp(prefix='dskit-test-'); _atexit.register(_shutil.rmtree, _HOME, True)   # settings of the tests: state in a temp folder
CFG = os.path.join(_HOME, 'dskit.json'); open(CFG, 'w').write(_json.dumps(dict(state=os.path.join(_HOME, 'state'))))
os.environ['DSKIT_CONFIG'] = CFG
import spawnprobe_smoke as smoke  # noqa: E402

SMOKE = KIT / 'spawnprobe_smoke.py'


def offline_env(**extra):
    env = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_', 'SPAWNPROBE_')) and k not in ('W', 'T', 'EV')}
    env.update(extra)
    return env


def run(*args, cwd=None, **extra):
    return subprocess.run([sys.executable, '-B', str(SMOKE), *args], env=offline_env(**extra), cwd=cwd, capture_output=True, text=True, timeout=10)


def read(paths=None):
    """A spawners_read.py --json result: an octopus territory with its unit loaded at 668,252, a quad one without."""
    out = dict(units=[dict(index=0, **{'class': 'Catcher'}, pool=1, live=0, free=1, catcher_type='octopus'),
                      dict(index=5, **{'class': 'Mule'}, pool=40, live=12, free=28, default_unit=True, reinforce_max=6, reinforce_used=0)],
               catchers=dict(territories=[dict(uuid='aa' * 8, type='octopus', centre=[670., 250., 170.], encounter_radius=250., unit_loaded=True, unit_free=1),
                                          dict(uuid='bb' * 8, type='quad', centre=[2000., 900., 100.], encounter_radius=300., unit_loaded=False, unit_free=0)],
                             records=[dict(active=False)], cleared_spheres=[[1., 2., 3., 280.]]),
               reinforce=dict(count=0, ids=[]), catcher_types_spawnable_here=['octopus'])
    if paths is not None:
        out['patrol_paths'] = paths
    return out


class Plan(unittest.TestCase):
    def test_plan_needs_no_session_and_writes_nothing(self):
        with tempfile.TemporaryDirectory() as folder:
            for args in (['--help'], ['example', '--dry'], ['--plan']):
                with self.subTest(args=args):
                    r = run(*args, cwd=folder)
                    self.assertEqual(r.returncode, 0, r.stderr)
                    if args != ['--help']:
                        plan = json.loads(r.stdout)
                        self.assertEqual((plan['feature'], plan['copies'], plan['baseline']), ('spawnprobe', 1, 'ep3-28h'))
                        self.assertFalse(plan['writes_game'] or plan['live_verified'])
            self.assertEqual(list(Path(folder).iterdir()), [])

    def test_default_places_and_their_steps(self):
        plan = json.loads(run('x', '--dry').stdout)
        self.assertEqual([p['name'] for p in plan['places']], ['bt_area', 'lake_knot', 'mule_camp'])
        self.assertEqual(plan['places'][0]['at'], [668.0, 252.0, 175.0])
        steps = '\n'.join(plan['steps'])
        self.assertIn('ds cmd puppet.ride goto 668 252 175', steps)
        self.assertEqual(steps.count('--json --paths'), 3)
        self.assertNotIn('catcherat', steps)   # read-only: no spawner command
        quiet = json.loads(run('x', '--dry', SPAWNPROBE_PATHS='0').stdout)
        self.assertNotIn('--paths', '\n'.join(quiet['steps']))

    def test_places_override_and_refusals(self):
        self.assertEqual(smoke.places('1,2,3;camp=4.5,-6,7'), [('at1', 1.0, 2.0, 3.0), ('camp', 4.5, -6.0, 7.0)])
        for bad in ('1,2', 'a b=1,2,3', '1,2,3;x=1,2,nan', '1,2,1e9', ';'.join(['1,2,3'] * 9), 'a=1,2,3;a=4,5,6', ''):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                smoke.places(bad)
        r = run('x', '--dry', SPAWNPROBE_AT='1,2')
        self.assertNotEqual(r.returncode, 0)
        self.assertIn('SPAWNPROBE_AT', r.stderr)
        plan = json.loads(run('x', '--dry', SPAWNPROBE_AT='here=10,20,30').stdout)
        self.assertEqual(plan['places'], [dict(name='here', at=[10.0, 20.0, 30.0])])


class Play(unittest.TestCase):
    """`AUTO in game` can come during the load; the first goto was refused and never sent again."""
    LOADING = 'UI state: gameplay flags=- next=Loading+SystemPause page=7:ui_loading_screen_menu_view phase=2 layers=4/0 world=1 item=unknown'
    PLAY = 'UI state: gameplay flags=AllowPathRecord page=unknown world=1 item=unknown'

    def game(self, states, goto_answers):
        """A fake copy: each `puppet.ui state` logs the next state; each goto logs the next answer (None: nothing)."""
        log = ['']; sent = []; states = list(states); answers = list(goto_answers); clock = [0.0]
        def ds(*args):
            sent.append(args)
            if args[1] == 'puppet.ui': log[0] += (states.pop(0) if len(states) > 1 else states[0]) + '\n'
            if args[1] == 'puppet.ride':
                a = answers.pop(0)
                if a: log[0] += f'RIDE goto {a}\n'
            return ''
        def sleep(s): clock[0] += s
        return ds, (lambda: log[0]), sleep, (lambda: clock[0]), sent

    def test_playable(self):
        self.assertTrue(smoke.playable(self.PLAY))
        for state in (self.LOADING, 'UI state: busy flags=Setup page=unknown world=1 item=unknown',
                      'UI state: gameplay flags=Cutscene page=unknown world=1 item=unknown', 'UI state: gameplay flags=- world=0', '', None):
            self.assertFalse(smoke.playable(state), state)

    def test_wait_play_until_the_load_is_over(self):
        ds, log, sleep, clock, sent = self.game([self.LOADING, self.LOADING, self.PLAY], [])
        self.assertEqual(smoke.wait_play(ds, log, 60, sleep, clock), self.PLAY)
        self.assertEqual(len(sent), 3)
        ds, log, sleep, clock, sent = self.game([self.LOADING], [])
        self.assertEqual(smoke.wait_play(ds, log, 20, sleep, clock), self.LOADING)   # gives up, says what it saw

    def test_a_refused_goto_is_sent_again_after_the_world_is_playable(self):
        ds, log, sleep, clock, sent = self.game([self.PLAY], ['refused', None, 'done'])
        done, answers = smoke.goto(ds, log, (668, 252, 175), sleep=sleep, clock=clock)
        self.assertTrue(done)
        self.assertEqual(answers, ['refused', 'no answer', 'done'])
        self.assertEqual([a[3:] for a in sent if a[1] == 'puppet.ride'], [('668', '252', '175')] * 3)
        ds, log, sleep, clock, sent = self.game([self.PLAY], ['refused'] * 3)
        self.assertEqual(smoke.goto(ds, log, (1, 2, 3), sleep=sleep, clock=clock), (False, ['refused'] * 3))


class Summary(unittest.TestCase):
    def test_summary_of_a_place(self):
        s = smoke.summary(read([dict(first=[700., 260., 170.]), dict(first=[2000., 0., 0.]), dict(first=None)]), [668., 252., 175.])
        self.assertEqual((s['territories'], [t['uuid'] for t in s['loaded']], s['inside']), (2, ['aa' * 6], ['aa' * 6]))
        self.assertEqual(s['spawnable'], ['octopus'])
        self.assertEqual(s['mule_units'][0]['reinforce_max'], 6)
        self.assertEqual((s['paths'], s['nearest_path_m'], s['cleared'], s['fight_active']), (3, 33, 1, 0))
        self.assertFalse(s['whale_or_titan_loaded'])
        bare = smoke.summary(read())
        self.assertIsNone(bare['paths'])
        self.assertEqual(bare['inside'], [])   # no place: no distances
        titan = read(); titan['units'][0]['catcher_type'] = 'titan'
        self.assertTrue(smoke.summary(titan, [0, 0, 0])['whale_or_titan_loaded'])

    def test_read_wrapper_records_failures(self):
        ok = smoke.read_spawners(['py'], 'r.py', 7, True, 5, run=lambda args, **k: SimpleNamespace(returncode=0, stdout=json.dumps(dict(args=args)), stderr=''))
        self.assertEqual(ok['args'], ['py', 'r.py', '7', '--json', '--paths'])
        failed = smoke.read_spawners(['py'], 'r.py', 7, run=lambda args, **k: SimpleNamespace(returncode=1, stdout='', stderr='OpenProcess failed'))
        self.assertIn('OpenProcess', failed['error'])
        def slow(args, **k): raise subprocess.TimeoutExpired(args, k['timeout'])
        self.assertIn('timed out', smoke.read_spawners(['py'], 'r.py', 7, True, 240, run=slow)['error'])
        self.assertIn('not JSON', smoke.read_spawners(['py'], 'r.py', 7, run=lambda a, **k: SimpleNamespace(returncode=0, stdout='x', stderr=''))['error'])


class Registration(unittest.TestCase):
    def test_registered(self):
        self.assertIn('[spawnprobe]="spawnprobe_smoke.py 9ow"', (KIT / 'dskit').read_text())
        source = SMOKE.read_text()
        self.assertNotIn("'1', tag", source)   # s0 only
        # The saved reads carry the run tag.
        self.assertIn("f'{tag}-spawners-", source)


if __name__ == '__main__':
    unittest.main()
