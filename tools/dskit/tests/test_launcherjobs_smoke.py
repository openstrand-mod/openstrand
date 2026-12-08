"""Offline coverage for the launcher Jobs tab smoke: its plan (steps, hard and soft), its registration, the readers of
the launcher's source (control ids, tabs), the launcher.ini helpers, the job it publishes and the mod's JOB loaded line."""
import ast
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest
import smoketestenv  # noqa: F401  (a temporary DSKIT_CONFIG, before any kit module)

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import feature_smoke  # noqa: E402
import launcherjobs_smoke as smoke  # noqa: E402

SMOKE = KIT / 'launcherjobs_smoke.py'
MAIN = '''enum Page {PagePlay=0,PageSaves,PageChallenges,PageJobs,PageSettings,PageAbout,Pages};
enum {Name=101,Host,Join,Solo,Primary,Paste,Rows,Status,
      ChRecorded=0x200,ChName, JList,JSort,JFilter,JRefresh,JDetails,JPaste,JImport,JCopy,JLike,JUnlike,JMode,JQueue,JClear,JNote,JQueued,JInfo};
void buildControls(){
    for(auto name:{L"Play",L"Saves",L"Challenges",L"Jobs",L"Settings",L"About"}){TCITEMW t{};}
}'''


def run(*args, cwd=None, **extra):
    env = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_', 'LAUNCHERJOBS_')) and k not in ('W', 'T', 'EV')}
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
                        self.assertEqual((plan['feature'], plan['copies'], plan['baseline']), ('launcherjobs', 2, 'ep3-28h'))
                        self.assertEqual(plan['config_keys'], ['auto_continue', 'jobs', 'virtual_pad'])   # the launcher writes the rest
                        self.assertEqual(plan['server']['port'], 49100)
                        self.assertIn('job_actions=message', plan['server']['rules'])
                        self.assertTrue(plan['gaps'] and plan['soft_steps'] and plan['hard_steps'])
                        self.assertIn('stop recorded games', plan['ending'])
            self.assertEqual(list(Path(folder).iterdir()), [])
        self.assertEqual(json.loads(run('x', '--dry', LAUNCHERJOBS_SRC_PORT='47001').stdout)['server']['second']['port'], 47001)
        self.assertEqual(run('bad/tag', '--dry').returncode, 2)
        self.assertEqual(run().returncode, 2)   # a live run needs a tag

    def test_steps_are_in_order_and_each_is_what_the_source_does(self):
        names = [n for n, _, _ in smoke.STEPS]
        self.assertEqual(len(names), len(set(names)))
        order = [names.index(n) for n in ('server_listening', 'job_published', 'launcher_window', 'jobs_tab_open', 'job_listed', 'server_shows_like',
                                          'clipboard_is_server_string', 'corrupt_refused_with_reason', 'queue_in_launcher_ini', 'launcher_wrote_job_s0',
                                          'queued_job_loaded_once_s0', 'launcher_ini_restored')]
        self.assertEqual(order, sorted(order))
        hard, soft = set(), set()
        for node in ast.walk(ast.parse(SMOKE.read_text())):
            if isinstance(node, ast.Call) and node.args and isinstance(node.args[0], ast.Constant) and isinstance(node.args[0].value, str):
                called = node.func.id if isinstance(node.func, ast.Name) else node.func.attr if isinstance(node.func, ast.Attribute) else ''
                if called in ('check', 'require'):
                    hard.add(node.args[0].value)
                if called == 'step':
                    soft.add(node.args[0].value)
        launch = {'in_world_s0', 'in_world_s1', 'both_shown'}   # group_live.launch_both's requires
        self.assertEqual(hard | launch, {n for n, k, _ in smoke.STEPS if k == 'hard'})
        self.assertEqual(soft, {n for n, k, _ in smoke.STEPS if k == 'soft'})
        # Server, clipboard, ini, config and log facts are hard; what only the window shows is soft.
        for name in ('server_shows_like', 'clipboard_is_server_string', 'queue_in_launcher_ini', 'launcher_wrote_job_s0', 'queued_job_loaded_once_s0',
                     'no_job_for_other_player', 'server_refuses_forbidden_job'):
            self.assertIn(name, hard)
        for name in ('jobs_tab_open', 'job_listed', 'like_note', 'policy_reason_and_actions_hidden', 'corrupt_refused_with_reason', 'queued_note'):
            self.assertIn(name, soft)

    def test_registration(self):
        table = (KIT / 'dskit').read_text()
        self.assertIn('[launcherjobs]="launcherjobs_smoke.py 9lj"', table)
        prefixes = re.findall(r'\[\w+\]="\S+\.py (\w+)', table)
        self.assertEqual(prefixes.count('9lj'), 1)
        self.assertIn(' launcherjobs ', re.search(r'FEATURE_SMOKES="([^"]*)"', table).group(1))
        self.assertNotIn(' launcherjobs ', re.search(r'WARM_SMOKES="([^"]*)"', table).group(1))   # it launches the games itself
        self.assertEqual(feature_smoke.FEATURES['launcherjobs'][0], 'jobs')
        self.assertNotIn('launcherjobs', feature_smoke.GROUP_BATCH)
        r = subprocess.run([str(KIT / 'dskit'), 'smoke', 'launcherjobs', 'x', '--dry'], capture_output=True, text=True, timeout=10,
                           env={k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_'))})
        self.assertEqual(json.loads(r.stdout)['feature'], 'launcherjobs', r.stderr)
        self.assertIn('`launcherjobs`', ''.join(p.read_text() for p in [KIT.parent / 'README.md', *sorted((KIT.parent / 'docs').glob('*.md'))]))

    def test_window_helper_compiles_and_never_uses_input_or_focus(self):
        source = (KIT / 'launcher_ui.py').read_text()
        compile(source, 'launcher_ui.py', 'exec')
        for word in ('SendInput', 'keybd_event', 'mouse_event', 'SetForegroundWindow', 'SetCursorPos', 'taskkill'):
            self.assertNotIn(word, source)
        for op in ('start', 'snapshot', 'click', 'settext', 'select', 'combo', 'tab', 'dismiss', 'clipboard', 'clipboard_set', 'close', 'kill', 'alive'):
            self.assertIn(op + '=', re.search(r'OPS = dict\((.*?)\n\s*close=.*?\)\n', source, re.S).group(0))
        self.assertIn("ui('" , SMOKE.read_text())
        used = set(re.findall(r"ui\('(\w+)'", SMOKE.read_text()))
        self.assertTrue(used <= {'start', 'snapshot', 'click', 'settext', 'select', 'combo', 'tab', 'dismiss', 'clipboard', 'clipboard_set', 'close', 'kill', 'alive'}, used)


class Readers(unittest.TestCase):
    def test_control_ids_and_tabs_from_the_launcher_source(self):
        ids = smoke.control_ids(MAIN)
        self.assertEqual((ids['Name'], ids['Host'], ids['Primary'], ids['Status']), (101, 102, 105, 108))
        self.assertEqual((ids['ChRecorded'], ids['ChName'], ids['JList'], ids['JInfo']), (0x200, 0x201, 0x202, 0x202 + 15))
        self.assertNotIn('PagePlay', ids)   # the pages' enum is not the controls'
        self.assertEqual(smoke.tab_names(MAIN), ['Play', 'Saves', 'Challenges', 'Jobs', 'Settings', 'About'])
        self.assertEqual(smoke.tab_names(MAIN).index('Jobs'), 3)
        for bad in ('', 'enum {A=1,B};'):
            with self.assertRaises(ValueError):
                smoke.control_ids(bad)
            with self.assertRaises(ValueError):
                smoke.tab_names(bad)

    def test_real_launcher_source_when_a_checkout_is_given(self):
        mod = os.environ.get('DS_MOD')
        if not mod or not (Path(mod) / 'launcher/jobs.cpp').is_file():
            self.skipTest('DS_MOD is not a checkout with the Jobs tab')
        source = (Path(mod) / 'launcher/main.cpp').read_text(errors='replace')
        ids = smoke.control_ids(source)
        self.assertEqual(ids['Name'], 101)
        for name in ('Primary', 'Status', 'JList', 'JFilter', 'JRefresh', 'JDetails', 'JPaste', 'JImport', 'JCopy', 'JLike', 'JUnlike', 'JMode', 'JQueue', 'JNote', 'JQueued'):
            self.assertIn(name, ids)
        self.assertIn('Jobs', smoke.tab_names(source))

    def test_ini(self):
        text = '[launcher]\nname=Porter\ngroup_secret=0\n\n[server-ab]\noffer_builds=yes\nqueued_job=other\n'
        self.assertEqual(smoke.ini_get(text, 'launcher', 'name'), 'Porter')
        self.assertEqual(smoke.ini_get(text, 'launcher', 'queued_job'), '')   # another section's key is not the launcher's
        self.assertEqual(smoke.group_secret(text), 0)
        seeded = smoke.seeded_ini(text, 123456)
        self.assertEqual(smoke.group_secret(seeded), 123456)
        self.assertEqual(smoke.ini_get(seeded, 'server-ab', 'queued_job'), 'other')
        self.assertEqual(seeded.count('group_secret='), 1)
        kept = smoke.seeded_ini('[launcher]\r\ngroup_secret=77\r\nqueued_job=DSJ1-OLD\r\nqueued_job_mode=race\r\n', 5)
        self.assertEqual(smoke.group_secret(kept), 77)   # a kept key stays
        self.assertEqual(smoke.queue_of(kept), dict(paste='', server='', mode=''))
        self.assertIn('\r\n', kept)
        self.assertEqual(smoke.seeded_ini(seeded, 9), seeded)   # nothing to change: the file is not rewritten
        self.assertEqual(smoke.group_secret(smoke.seeded_ini('', 42)), 42)
        added = smoke.ini_set('[a]\nx=1\n\n[b]\ny=2\n', 'a', 'z', '3')
        self.assertEqual(added, '[a]\nx=1\nz=3\n\n[b]\ny=2\n')
        for bad in ('99999999999', 'x', '-1', ''):
            self.assertEqual(smoke.group_secret(f'[launcher]\ngroup_secret={bad}\n'), 0)
        with self.assertRaises(ValueError):
            smoke.ini_set(text, 'launcher', 'queued_job', 'a\nb')
        queued = smoke.ini_set(smoke.ini_set(text, 'launcher', 'queued_job', 'DSJ1-AB'), 'launcher', 'queued_job_mode', 'coop')
        self.assertEqual(smoke.queue_of(queued), dict(paste='DSJ1-AB', server='', mode='coop'))

    def test_job_strings_rows_and_modes(self):
        paste = 'DSJ1-' + 'ABCDEFGH' * 20
        cut = smoke.corrupted(paste)
        self.assertTrue(cut.startswith('DSJ1-') and len(cut) == len(paste) - 9 and paste.startswith(cut))
        self.assertEqual((smoke.mode_of('Convoy'), smoke.mode_of('race'), smoke.mode_of('Hostile'), smoke.mode_of(None), smoke.mode_of('All modes')),
                         ('coop', 'race', 'hostile', None, None))
        rows = ['Other job by A | race | 0 likes | x | No traps', 'Smoke launcher job by Smoke | convoy | 1 likes | Actions: message | No traps']
        self.assertEqual(smoke.job_row(rows, smoke.TITLE), 1)
        self.assertIsNone(smoke.job_row(rows[:1] + ['Smoke launcher job 2 by X | race'], smoke.TITLE))
        self.assertIsNone(smoke.job_row(None, smoke.TITLE))

    def test_published_jobs(self):
        job, weather = smoke.smoke_job(), smoke.smoke_job(weather=True)
        self.assertEqual((job['name'], job['modes'], job['format']), (smoke.TITLE, ['coop'], 1))
        actions = lambda j: [list(a)[0] for t in j['triggers'] for a in t['do']]
        self.assertEqual(actions(job), ['message'])              # the tier the group server allows
        self.assertEqual(actions(weather), ['message', 'rain'])  # one tier above it
        self.assertNotEqual(weather['name'], job['name'])
        self.assertEqual(job['stages'][0]['objectives'][0]['reach'], [c['id'] for c in job['checkpoints']])

    def test_command_lines(self):
        server = smoke.server_arguments(49100, 'w5', ['rankings=off', 'job_actions=message'])
        self.assertEqual(server[server.index('--bind') + 1], '127.0.0.1')
        self.assertEqual((server[server.index('--prefix') + 1], server[server.index('--relay-key') + 1], server[server.index('--relay-port') + 1]), ('w5', 'w5', '49100'))
        self.assertEqual([server[i + 1] for i, a in enumerate(server) if a == '--policy-set'], ['rankings=off', 'job_actions=message'])
        window = smoke.launcher_arguments(0, 'C:\\s0', window=True)
        self.assertEqual(window, ['--dev-direct', '--game-dir', 'C:\\s0', '--data-dir', 'C:\\s0', '--prepare-only', '--group-host'])
        self.assertNotIn('--dev-start', window)   # with it there is no window
        for slot in (0, 1):
            args = smoke.launcher_arguments(slot, 'C:\\s', 77)
            self.assertIn('--prepare-only', args)   # the launcher never starts a game here
            self.assertIn('--dev-start', args)
        self.assertEqual(smoke.launcher_arguments(1, 'C:\\s', 77)[-4:], ['--group-join', '127.0.0.1:49100', '--dev-session', '77'])
        self.assertNotIn('--dev-session', smoke.launcher_arguments(0, 'C:\\s', 77))   # the host's key is the kept one, as in the window

    def test_job_loaded_lines(self):
        log = ('JOBS on: actions up to message\nJOB loaded ab12cd34ef56 v1 digest 0123456789abcdef0123456789abcdef tier message\n'
               'JOB state idle -> loaded\nJOB not loaded: x\n')
        self.assertEqual(smoke.loaded_lines(log), [dict(id='ab12cd34ef56', version=1, digest='0123456789abcdef0123456789abcdef', tier='message')])
        self.assertTrue(smoke.loaded_once(log, 'ab12cd34ef56', 1))
        self.assertFalse(smoke.loaded_once(log, 'ab12cd34ef56', 2))
        self.assertFalse(smoke.loaded_once(log, 'other', 1))
        self.assertFalse(smoke.loaded_once(log + 'JOB loaded ab12cd34ef56 v1 digest 0123456789abcdef0123456789abcdef tier message\n', 'ab12cd34ef56', 1))
        self.assertFalse(smoke.loaded_once('JOBS on\n', 'ab12cd34ef56', 1))


class Ending(unittest.TestCase):
    def test_the_end_restores_what_the_smoke_changed_before_the_standard_ending(self):
        source = SMOKE.read_text()
        final = source[source.rindex('    finally:'):]
        order = [final.index(w) for w in ("check('launcher_exited'", "ui('clipboard_set'", "check('launcher_ini_restored'",
                                          'runtime.cleanup(mods, originals, check)', 'live.finish()')]
        self.assertEqual(order, sorted(order))
        self.assertNotRegex(source, r"ds\([^\n]*['\"]shot['\"]")
        # The launcher is only ever run with --prepare-only: it starts no game and no server of its own.
        self.assertEqual(source.count("'--prepare-only'"), 1)


if __name__ == '__main__':
    unittest.main()
