"""Game-free coverage of the kit's fast iteration: warm sessions (up, attach, down, the live lock and its idle timeout),
resumable stages, soft requires, fast polling, launching and ending both copies at once."""
# The kit reads its settings once, at import: give it a throw-away config (state in a temp folder) before anything imports it.
import atexit, json as _json, os as _os, shutil as _shutil, tempfile as _tempfile
_CFG = _tempfile.mkdtemp(prefix='dskit-test-'); atexit.register(_shutil.rmtree, _CFG, True)
with open(_os.path.join(_CFG, 'dskit.json'), 'w') as _f: _json.dump(dict(state=_os.path.join(_CFG, 'state')), _f)
for _k in ('DSKIT_STATE', 'DSKIT_SESSION', 'DSKIT_LIVE_LOCK'): _os.environ.pop(_k, None)
_os.environ['DSKIT_CONFIG'] = _os.path.join(_CFG, 'dskit.json')
import json
import re
import os
from pathlib import Path
import signal
import subprocess
import sys
import tempfile
import threading
import time
import unittest
import warnings
from types import SimpleNamespace
from unittest.mock import patch

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import feature_smoke as smoke
import group_live
import warm


def offline_env(**extra):
    env = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'LAB_', 'DS_', 'DSKIT_', 'BOSSES_')) and k not in ('W', 'T', 'EV')}
    env['DSKIT_CONFIG'] = os.environ['DSKIT_CONFIG']
    env.update(extra)
    return env


def flock_busy(path):
    """What another live user sees: bash's `flock -n` on the live lock (dskit's `locked`)."""
    return subprocess.run(['bash', '-c', f'exec 9>"{path}"; flock -n 9'], capture_output=True).returncode != 0


def fake_runtime(folder, warm_session=None):
    runtime = smoke.Runtime.__new__(smoke.Runtime)
    runtime.name, runtime.base, runtime.notes = 'bosses', 'test', str(folder / 'notes')
    runtime.ev = folder / 'evidence'; runtime.ev.mkdir(exist_ok=True)
    runtime.cwd, runtime.lab, runtime.tools, runtime.mod = folder, folder / 'slots', KIT, folder
    runtime.active, runtime.started, runtime.helpers, runtime.ending = {}, [], [], {}
    runtime.warm = warm_session
    return runtime


def stops_are_deferred(commands):
    """Every stop command of the ending is identity-only; the grouped verification runs once afterwards."""
    stops = [c for c in commands if 'stop' in c]
    return bool(stops) and all(c[-1] == '--defer-verification' for c in stops)


def session_dict(**extra):
    s = dict(tag='w1', owner='me', status='up', run='/x/run', port=47945, relay=47946, key='warmwuw1', ids=['A', 'B'],
             tokens=['t0', 't1'], originals=[json.dumps(dict(session=7, provider='real'))] * 2, baseline=['full', '--only', 'autosave6'],
             server_args=['--fight-visitors', '8'], rankings=False, launch_tag='wuw1a', active={'0': 'wuw1a', '1': 'wuw1a'},
             started=[[1, 'wuw1a'], [0, 'wuw1a']], fresh=True, created=1.0, last_used=time.time(), idle_seconds=1800, smokes=[],
             deltas=[{'set': {'group_bosses': True, 'group_boss_replays': True}, 'removed': []}] * 2)
    s.update(extra)
    return s


def fake_live(folder, session=None, soft=None, from_stage=None, name='bosses'):
    """A Live as __init__ makes it, with a fake runtime (no kitenv, no Windows)."""
    live = group_live.Live.__new__(group_live.Live)
    live.name, live.warm = name, session
    live.options = dict(warm=bool(session), from_stage=from_stage, soft=soft)
    live.soft = bool(session) if soft is None else soft
    live.report, live.ok, live.started = {'tag': 't'}, True, time.monotonic()
    live.stage_name, live.stage_checks, live.marks = None, {}, {}
    live.runtime = fake_runtime(folder, session)
    live.lab, live.tools, live.mod = folder / 'slots', KIT, folder
    live.mods = [folder / f'mod{s}.json' for s in (0, 1)]
    if session:
        live.run, live.tag, live.port, live.relay, live.key = Path(session['run']), session['launch_tag'], session['port'], session['relay'], session['key']
        live.ids, live.tokens, live.originals = session['ids'], session['tokens'], session['originals']
        live.runtime.active = {int(s): t for s, t in session['active'].items()}
    else:
        live.run, live.tag, live.port, live.relay, live.key = folder / 'run', 'ta', 47995, 47996, 'bossest'
        live.ids, live.tokens, live.originals = ['A', 'B'], ['t0', 't1'], [json.dumps(dict(session=7))] * 2
    return live


def bosses_configure(c, slot):
    c.update(group_bosses=True, group_boss_replays=True)


class WarmLock(unittest.TestCase):
    """The live lock is held by the holder between smokes; other live users are BUSY; warm down or the idle timeout frees it."""

    def setUp(self):
        self.folder = Path(tempfile.mkdtemp())
        self.env = offline_env(DSKIT_STATE=str(self.folder), DSKIT_SESSION='me')
        self.places = warm.Places(warm.state_dir(self.env))
        self.children = []
        warnings.simplefilter('ignore', ResourceWarning)   # the holder outlives its Popen on purpose

    def tearDown(self):
        for pid in self.children:
            try: os.kill(pid, signal.SIGKILL); os.waitpid(pid, 0)
            except (ProcessLookupError, ChildProcessError): pass

    def holder(self, session):
        warm.save(self.places.session, session)
        fd = warm.lock(self.places.live_lock, self.places.live_holder)
        pid = warm.spawn_holder(self.places, fd, self.env); self.children.append(pid)
        os.close(fd)   # warm up's own process ends: only the holder keeps the lock
        session.update(holder_pid=pid, holder_start=warm.process_start(pid)); warm.save(self.places.session, session)
        return pid

    def test_holder_keeps_the_lock_after_up_exits_and_check_names_the_session(self):
        pid = self.holder(session_dict(owner='me'))
        self.assertTrue(flock_busy(self.places.live_lock))
        with self.assertRaisesRegex(warm.Busy, 'another live run'):
            warm.lock(self.places.live_lock, self.places.live_holder)
        self.assertEqual(warm.check(self.places, self.env), str(self.places.session))
        with self.assertRaisesRegex(warm.Refused, 'belongs to'):
            warm.check(self.places, dict(self.env, DSKIT_SESSION='someone-else'))
        os.kill(pid, signal.SIGTERM)
        for _ in range(50):
            if not flock_busy(self.places.live_lock): break
            time.sleep(.1)
        self.assertFalse(flock_busy(self.places.live_lock))   # warm down's SIGTERM frees it
        with self.assertRaisesRegex(warm.Refused, 'holder is gone'):
            warm.check(self.places, self.env)

    def test_holder_text_names_the_session_and_the_idle_down_time(self):
        self.holder(session_dict(owner='me'))
        for _ in range(50):
            if self.places.live_holder.exists() and 'warm session w1' in self.places.live_holder.read_text(): break
            time.sleep(.1)
        self.assertIn('me warm session w1', self.places.live_holder.read_text())
        self.assertIn('idle down at', self.places.live_holder.read_text())

    def test_check_refuses_without_a_session_or_when_down(self):
        with self.assertRaisesRegex(warm.Refused, 'no warm session'):
            warm.check(self.places, self.env)
        warm.save(self.places.session, session_dict(owner='me', status='ending'))
        with self.assertRaisesRegex(warm.Refused, 'is ending'):
            warm.check(self.places, self.env)

    def test_idle_timeout_runs_down_only_when_no_smoke_uses_the_session(self):
        warm.save(self.places.session, session_dict(owner='me', last_used=100.0, idle_seconds=60))
        downs, sleeps = [], []
        times = iter([130.0, 130.0] + [170.0] * 10)
        clock = lambda: next(times)
        use = warm.lock(self.places.use_lock)   # a smoke runs
        def sleep(_):
            sleeps.append(1)
            if len(sleeps) == 2: os.close(use)   # the smoke ends
        self.assertEqual(warm.hold(self.places, self.places.session, down_action=lambda: downs.append(1), clock=clock, sleep=sleep), 0)
        self.assertEqual(downs, [1])
        self.assertEqual(len(sleeps), 2)   # not idle yet, then idle but in use, then down
        self.assertIn('warm session w1', self.places.live_holder.read_text())

    def test_holder_exits_when_the_session_is_down_or_gone(self):
        warm.save(self.places.session, session_dict(status='down'))
        self.assertEqual(warm.hold(self.places, self.places.session, down_action=self.fail, sleep=self.fail), 0)
        self.places.session.unlink()
        self.assertEqual(warm.hold(self.places, self.places.session, down_action=self.fail, sleep=self.fail), 0)

    def test_down_makes_the_standard_ending_once_archives_and_ends_the_holder(self):
        pid = self.holder(session_dict(owner='me', started=[[1, 'wuw1a'], [0, 'wuw1a'], [0, 'wuw1b'], [1, 'wuw1b']]))
        calls = []
        class Ending:
            ending = {}
            def cleanup(self, mods, originals, check):
                calls.append(originals); check('stop_s0_wuw1b', True); check('saves_unchanged', True)
        with patch('builtins.print'):
            self.assertEqual(warm.down(self.places, self.env, runtime_factory=lambda s: (calls.append(s['started']), Ending())[1]), 0)
        self.assertEqual(calls[0], [[1, 'wuw1a'], [0, 'wuw1a'], [0, 'wuw1b'], [1, 'wuw1b']])   # every launch is stopped
        self.assertEqual(calls[1], session_dict()['originals'])                                 # the clean configs back
        self.assertFalse(self.places.session.exists())
        self.assertEqual(warm.load(self.places.warm / 'session-w1.json')['status'], 'down')
        for _ in range(50):
            if not flock_busy(self.places.live_lock): break
            time.sleep(.1)
        self.assertFalse(flock_busy(self.places.live_lock))
        self.assertFalse(warm.holder_alive(dict(holder_pid=pid, holder_start='x')))   # the holder ended (warm down's SIGTERM)

    def fake_up(self, fail=False, keep=False):
        """warm up with the smokes' needs and the games faked: what it records, holds and leaves."""
        test = self
        class FakeLive:
            def __init__(self, name, tag, port, keys=None):
                test.made = dict(name=name, tag=tag, port=port, keys=keys)
                self.report, self.ok, self.mod, self.run = {}, True, Path('/m'), Path('/r')
                self.port, self.relay, self.key, self.ids, self.tokens = port, port + 1, 'warm' + tag, ['A', 'B'], ['t0', 't1']
                self.originals, self.mods, self.tag = ['{"session": 1}'] * 2, [], tag + 'a'
                self.runtime = SimpleNamespace(active={0: tag + 'a', 1: tag + 'a'}, started=[(1, tag + 'a'), (0, tag + 'a')], ending={},
                                               cleanup=lambda mods, originals, check: test.ended.append(originals))
            def check(self, name, value): self.report[name] = bool(value)
            def pictures(self, name): test.pictured.append(name); return {'s0': {'picture': name}, 's1': {'picture': name}}
            def setup(self, configure, server_args, baseline, rankings):
                test.setup = dict(server_args=server_args, baseline=baseline, rankings=rankings, config=[{}, {}])
                for slot in (0, 1): configure(test.setup['config'][slot], slot)
                test.lock_busy_during_setup = flock_busy(test.places.live_lock)
                if fail: raise RuntimeError('in_world_s0')
                self.report['both_shown'] = True
        self.ended, self.pictured = [], []
        need = dict(name='bosses', baseline=['full', '--only', 'autosave6'], server_args=['--fight-visitors', '8'], rankings=False,
                    before_launch=False, launch=True, deltas=[{'set': {'group_bosses': True}, 'removed': []}] * 2)
        args = warm.main.__globals__['argparse'].Namespace(tag='w1', for_='bosses', baseline=None, config_features='quick_chat', config=None,
                                                          server_args=None, rankings=False, idle='0.5', keep_on_fail=keep)
        with patch('group_live.Live', FakeLive), patch.object(warm, 'probe', return_value=need), patch('builtins.print'):
            return warm.up(args, self.places, self.env)

    def test_up_launches_through_live_and_leaves_a_session_a_holder_and_the_lock(self):
        self.assertEqual(self.fake_up(), 0)
        self.assertTrue(self.lock_busy_during_setup)
        self.assertEqual(self.made, dict(name='warm', tag='wuw1', port=warm.PORT, keys={'group_bosses', 'quick_chat'}))
        self.assertEqual(self.setup['baseline'], ['full', '--only', 'autosave6'])
        self.assertEqual(self.setup['config'][1], {'quick_chat': True, 'group_bosses': True})
        s = warm.load(self.places.session)
        self.children.append(s['holder_pid'])
        self.assertEqual((s['status'], s['owner'], s['launch_tag'], s['fresh'], s['idle_seconds']), ('up', 'me', 'wuw1a', True, 30))
        self.assertEqual(s['started'], [[1, 'wuw1a'], [0, 'wuw1a']])
        self.assertTrue(warm.holder_alive(s) and flock_busy(self.places.live_lock))
        self.assertEqual(warm.check(self.places, self.env), str(self.places.session))
        with self.assertRaisesRegex(warm.Refused, 'warm session is up'):
            self.fake_up()
        self.assertEqual(self.ended, [])

    def test_up_that_fails_makes_the_standard_ending_and_frees_the_lock(self):
        with self.assertRaises(SystemExit):
            self.fake_up(fail=True)
        self.assertEqual(self.pictured, ['warm-fail'])   # both screens as the failure left them, before the ending
        self.assertEqual(self.ended, [['{"session": 1}'] * 2])
        self.assertFalse(self.places.session.exists())
        self.assertFalse(flock_busy(self.places.live_lock))

    def test_relaunch_stops_and_launches_both_with_the_next_letter_and_keeps_the_server(self):
        self.holder(session_dict(owner='me', fresh=False))
        test, events = self, []
        class FakeLive:
            def __init__(self, name, tag, port, session=None, keys=None):
                self.report, self.tag, self.originals = {}, session['launch_tag'], session['originals']
                self.runtime = SimpleNamespace(active={0: 'wuw1a', 1: 'wuw1a'}, started=[], relaunching=False,
                                               stop=lambda slot, tag: events.append(('stop', slot, tag)))
                events.append(('server', port, session['key']))
            def write_configs(self, configure):
                c = [{}, {}]; [configure(c[i], i) for i in (0, 1)]; events.append(('configs', c[0]))
            def launch_both(self):
                test.assertTrue(self.runtime.relaunching)
                test.assertFalse(warm.free(test.places.use_lock))   # no smoke meanwhile
                for slot in (1, 0): self.runtime.active[slot] = self.tag; self.runtime.started.append((slot, self.tag))
                events.append(('launch', self.tag))
        with patch('group_live.Live', FakeLive), patch.object(warm.subprocess, 'run', return_value=SimpleNamespace(returncode=0)) as run, \
                patch('builtins.print'):
            args = warm.main.__globals__['argparse'].Namespace(for_=None, baseline=None, config=None, config_features=None, deploy=None)
            self.assertEqual(warm.relaunch(args, self.places, self.env), 0)
        self.assertEqual(events[0], ('server', 47945, 'warmwuw1'))
        self.assertEqual(sorted(events[1:3]), [('stop', 0, 'wuw1a'), ('stop', 1, 'wuw1a')])
        self.assertEqual([c.args[0][2:] for c in run.call_args_list], [['s0', 'full', '--only', 'autosave6'], ['s1', 'full', '--only', 'autosave6']])
        self.assertEqual(events[3:], [('configs', {'group_bosses': True, 'group_boss_replays': True}), ('launch', 'wuw1b')])
        s = warm.load(self.places.session)
        self.assertEqual((s['status'], s['fresh'], s['launch_tag'], s['active']), ('up', True, 'wuw1b', {'0': 'wuw1b', '1': 'wuw1b'}))
        self.assertEqual(s['started'][-2:], [[1, 'wuw1b'], [0, 'wuw1b']])
        self.assertFalse(flock_busy(self.places.use_lock))

    def test_up_that_fails_with_keep_on_fail_leaves_the_games_to_a_broken_session(self):
        with self.assertRaises(SystemExit):
            self.fake_up(fail=True, keep=True)
        self.assertEqual((self.pictured, self.ended), (['warm-fail'], []))   # pictured, nothing stopped
        s = warm.load(self.places.session); self.children.append(s['holder_pid'])
        self.assertEqual((s['status'], s['started']), ('broken', [[1, 'wuw1a'], [0, 'wuw1a']]))
        self.assertTrue(warm.holder_alive(s) and flock_busy(self.places.live_lock))   # nobody else launches meanwhile
        with self.assertRaisesRegex(warm.Refused, 'is broken'):
            warm.check(self.places, self.env)                                       # no smoke on it
        self.assertEqual(warm.check(self.places, self.env, states=('up', 'broken')), str(self.places.session))   # relaunch, down

    def test_relaunch_and_down_without_a_session_say_so(self):
        args = warm.main.__globals__['argparse'].Namespace(for_=None, baseline=None, config=None, config_features=None, deploy=None)
        for action in (lambda: warm.relaunch(args, self.places, self.env), lambda: warm.down(self.places, self.env)):
            with self.assertRaisesRegex(warm.Refused, 'no warm session'):
                action()
        with patch('sys.stderr') as err:
            self.assertEqual(warm.main(['down'], self.env), 2)

    def test_down_is_busy_while_a_smoke_runs(self):
        self.holder(session_dict(owner='me'))
        use = warm.lock(self.places.use_lock)
        with self.assertRaisesRegex(warm.Busy, 'running a smoke'):
            warm.down(self.places, self.env, runtime_factory=self.fail)
        os.close(use)


class AllShown(unittest.TestCase):
    def test_a_player_drawn_as_a_character_counts_as_shown(self):
        import group_live
        sams = 'OTHERS near 1 connected 1 bodies made 1 shown 1\n'
        self.assertTrue(group_live.all_shown(sams))
        hidden = 'OTHERS near 1 connected 1 bodies made 1 shown 0\n'
        self.assertFalse(group_live.all_shown(hidden))
        self.assertFalse(group_live.all_shown(hidden + 'CHARACTER wanted 1 budget 1 bodies 1 shown 0\n'))
        self.assertTrue(group_live.all_shown(hidden + 'CHARACTER wanted 1 budget 1 bodies 1 shown 1\n'))
        self.assertFalse(group_live.all_shown('OTHERS near 0 connected 0 bodies made 0 shown 0\nCHARACTER wanted 1 budget 1 bodies 1 shown 1\n'))


class WarmPlan(unittest.TestCase):
    def need(self, name, **kw):
        n = dict(name=name, baseline=['ep3-28h'], server_args=[], rankings=False, before_launch=False, launch=True,
                 deltas=[{'set': {name: True}, 'removed': []}] * 2)
        n.update(kw)
        return n

    def test_session_for_several_smokes_is_their_union(self):
        m = warm.merge([self.need('group_bosses', server_args=['--fight-visitors', '8']), self.need('fight_handoff', server_args=['--fight-visitors', '8'])],
                       config={'quick_chat': True})
        self.assertEqual(m['deltas'][0]['set'], {'quick_chat': True, 'group_bosses': True, 'fight_handoff': True})
        self.assertEqual(m['server_args'], ['--fight-visitors', '8'])
        self.assertEqual(m['baseline'], ['ep3-28h'])

    def test_a_slot_config_reaches_only_its_copy_over_the_shared_one(self):
        m = warm.merge([], config={'my_character': 'fragile', 'self_character': True}, slot_config=[{}, {'self_character': False}])
        self.assertEqual(m['deltas'][0]['set'], {'my_character': 'fragile', 'self_character': True})
        self.assertEqual(m['deltas'][1]['set'], {'my_character': 'fragile', 'self_character': False})
        args = type('A', (), {'config_s0': None, 'config_s1': '{"self_character": false}'})()
        self.assertEqual(warm.slot_config_args(args), [{}, {'self_character': False}])
        with self.assertRaisesRegex(warm.Refused, 'config-s0'):
            warm.slot_config_args(type('A', (), {'config_s0': '[1]', 'config_s1': None})())

    def test_conflicts_and_smokes_that_launch_or_seed_themselves_are_refused(self):
        for needs, why in (([self.need('a'), self.need('b', baseline=['ep1'])], 'baseline'),
                           ([self.need('a'), self.need('b', rankings=True)], 'rankings'),
                           ([self.need('a', server_args=['--fight-visitors', '8']), self.need('b', server_args=['--fight-visitors', '4'])], 'server'),
                           ([self.need('a', deltas=[{'set': {'k': 1}, 'removed': []}] * 2), self.need('b', deltas=[{'set': {'k': 2}, 'removed': []}] * 2)], 'k'),
                           ([self.need('bosses', launch=False)], 'launches the games itself'),
                           ([self.need('wasted', before_launch=True)], 'before its games launch')):
            with self.subTest(why=why), self.assertRaisesRegex(warm.Refused, why):
                warm.merge(needs)

    def test_probe_reports_what_setup_would_do_and_exits_before_anything(self):
        with tempfile.TemporaryDirectory() as folder:
            out = Path(folder) / 'need.json'
            code = f'''
import sys, json; sys.path.insert(0, {str(KIT)!r}); sys.path.insert(0, {str(Path(__file__).parent)!r})
from pathlib import Path
import test_fastkit as t, group_live
live = t.fake_live(Path({folder!r}))
live.savebase = live.start_server = live.launch_both = lambda *a, **k: (_ for _ in ()).throw(SystemExit('started something'))
try:
    live.setup(t.bosses_configure, ('--fight-visitors', '8'), baseline=('full', '--only', 'autosave6'))
finally:
    print('not reached')
'''
            r = subprocess.run([sys.executable, '-B', '-c', code], env=offline_env(DSKIT_WARM_PROBE=str(out)), capture_output=True, text=True, timeout=20)
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertNotIn('not reached', r.stdout)   # out at once: no finally, no ending
            need = json.loads(out.read_text())
            self.assertEqual(need['baseline'], ['full', '--only', 'autosave6'])
            self.assertEqual(need['server_args'], ['--fight-visitors', '8'])
            self.assertEqual(need['deltas'][1], {'set': {'group_bosses': True, 'group_boss_replays': True}, 'removed': []})
            self.assertTrue(need['launch'])


class WarmAttach(unittest.TestCase):
    def setUp(self):
        self.folder = Path(tempfile.mkdtemp())
        self.calls = []
        self.ui = {0: 'UI state: gameplay flags=- page=none world=1', 1: 'UI state: menu flags=TerminalOperation page=0:Device world=1'}

    def ds(self, slot, tag, *args, timeout=600):
        self.calls.append((slot, tag) + args)
        if args[0] == 'launch':
            raise AssertionError('a warm smoke launched a game')
        if args[0] == 'alive': return 'True'
        if args[0] == 'pad' and args[1] == 'tap ESC': self.ui[slot] = 'UI state: gameplay flags=- page=none world=1'
        return ''

    def live(self, **kw):
        live = fake_live(self.folder, session_dict(), **kw)
        live.runtime.ds = self.ds
        live.log = lambda slot: 'x' * 10
        live.ui = lambda slot, timeout=8: self.ui[slot]
        live.pad_done = lambda slot, lines, timeout=60: (self.ds(slot, '', 'pad', *lines), 'PAD script finished')[1]
        return live

    def test_attach_launches_nothing_resets_the_world_and_marks_the_logs(self):
        live = self.live()
        with patch.dict(os.environ, DSKIT_SETTLE_WORLD='0'):
            live.setup(bosses_configure, ('--fight-visitors', '8'), baseline=('full', '--only', 'autosave6'))
        self.assertTrue(live.report['warm_alive'])
        self.assertEqual([c for c in self.calls if c[2] == 'pad'], [(1, '', 'pad', 'tap ESC', 'wait 1200')])   # only the copy in a menu
        self.assertTrue(live.report['warm_reset_s0'] and live.report['warm_reset_s1'])
        self.assertEqual(live.report['log_marks'], {'0': ['wuw1a', 10], '1': ['wuw1a', 10]})
        self.assertEqual(live.report['warm']['session'], 'w1')
        self.assertFalse(any(c[2] == 'launch' for c in self.calls))

    def test_a_resumed_run_does_not_touch_the_games_first(self):
        live = self.live(from_stage='hits')
        live.setup(bosses_configure, ('--fight-visitors', '8'), baseline=('full', '--only', 'autosave6'))
        self.assertFalse([c for c in self.calls if c[2] == 'pad'])

    def test_refused_when_the_games_lack_config_or_differ_in_baseline_server_or_mode(self):
        cases = ((dict(configure=lambda c, s: c.update(group_bosses=True, fight_handoff=True)), 'fight_handoff=true .session: not set.'),
                 (dict(configure=lambda c, s: c.update(group_bosses=False)), 'group_bosses=false'),
                 (dict(baseline=('ep3-28h',)), 'baseline ep3-28h'),
                 (dict(server_args=('--fight-visitors', '4')), 'server arguments'),
                 (dict(rankings=True), 'server arguments'),
                 (dict(launch=False), 'launches the games itself'),
                 (dict(before_launch=print), 'before its games launch'))
        for change, why in cases:
            with self.subTest(why=why):
                live = self.live(); self.calls.clear()
                args = dict(configure=bosses_configure, server_args=('--fight-visitors', '8'), baseline=('full', '--only', 'autosave6'))
                args.update(change)
                with self.assertRaisesRegex(group_live.WarmRefused, why):
                    live.setup(**args)
                self.assertEqual(self.calls, [])   # nothing asked of the games

    def test_extra_session_config_is_allowed_and_reported(self):
        live = self.live()
        with patch.dict(os.environ, DSKIT_SETTLE_WORLD='0'):
            live.setup(lambda c, s: c.update(group_bosses=True), ('--fight-visitors', '8'), baseline=('full', '--only', 'autosave6'))
        self.assertEqual(live.report['warm']['extra_config'][0], {'group_boss_replays': True})

    def test_a_warm_runtime_never_launches_and_ends_with_the_between_check(self):
        runtime = fake_runtime(self.folder, session_dict())
        runtime.active = {0: 'wuw1a', 1: 'wuw1a'}
        with self.assertRaisesRegex(RuntimeError, 'never by a smoke'):
            runtime.ds(0, 'x', 'launch')
        for slot in (0, 1):
            (runtime.lab / f's{slot}/redirect-data').mkdir(parents=True)
            (runtime.lab / f's{slot}/redirect-data/crash-11-{22:016x}.log').write_bytes('started\n'.encode('utf-16-le'))
            runtime.runfile(slot, 'wuw1a').write_text(json.dumps(dict(pid=11, created=22)))
        commands = []
        def run(command, **kwargs):
            commands.append(command)
            return subprocess.CompletedProcess(command, 0, 'True' if command[-1] == 'alive' else '', '')
        checks = {}
        with patch.object(smoke.subprocess, 'run', side_effect=run):
            runtime.cleanup([self.folder / 'm0', self.folder / 'm1'], ['a', 'b'], checks.__setitem__)
        self.assertEqual(checks, dict(warm_alive_s0=True, warm_no_fault_records_s0=True, warm_alive_s1=True, warm_no_fault_records_s1=True))
        self.assertEqual(sorted(c[-1] for c in commands), ['alive', 'alive'])   # no stop, savebase, verify or restore
        self.assertFalse((self.folder / 'm0').exists())


class Failure(unittest.TestCase):
    """report['failure']: setup only when nothing but the setup's checks failed."""
    def live(self):
        live = object.__new__(group_live.Live); live.report, live.ok = {}, True
        live.stage_checks = {}
        return live

    def run_one(self, fail_in, after=None):
        live = self.live()
        def stage(name): return lambda: live.require(name + '_ok', name != fail_in)
        try:
            live.run_stages([(n, stage(n)) for n in ('setup', 'crate', 'steal')], setup=('setup', 'crate'))
        except RuntimeError:
            pass
        if after:
            live.check(after, False)
        return live.failure()

    def test_a_failed_setup_stage_is_the_setup(self):
        self.assertEqual((self.run_one('setup'), self.run_one('crate'), self.run_one('steal')), ('setup', 'setup', 'feature'))

    def test_a_crash_after_a_failed_setup_is_not_hidden(self):
        self.assertEqual(self.run_one('crate', after='no_crash_records'), 'feature')

    def test_a_failed_launch_is_the_setup(self):
        live = self.live()
        with self.assertRaises(RuntimeError):
            group_live.counted_as_setup(lambda self: self.require('in_world_s0', False))(live)
        self.assertEqual(live.failure(), 'setup')

    def ready(self, ui='UI state: gameplay', vitals=None, pad='PAD script finished', at=None):
        live, sent = self.live(), []
        live.wait_ui = lambda slot, pred, secs: ui if pred(ui) else None
        live.ui = lambda slot: ui
        def reader(slot, script, kind):   # the runtime's: a script by name (Live.reader takes a kind of one script)
            self.assertEqual((script, kind), ('groupstate.py', 'vitals'))
            return vitals or {}
        live.runtime = type('Runtime', (), dict(reader=staticmethod(reader)))()
        live.pad_done = lambda slot, lines, timeout: sent.append(lines) or pad
        try:
            live.ready('s0_ready', 0, at=at)
        except RuntimeError:
            pass
        return live.report, sent

    def test_ready_waits_for_the_place_and_for_a_standing_sam(self):
        report, sent = self.ready(at=[10.0, -5.5, 90.0])
        self.assertTrue(report['s0_ready'])
        self.assertNotIn('vitals_error', report['ready']['s0_ready'])
        self.assertEqual(sent, [['wait 20000 until near 10.00 -5.50 3', 'wait 20000 until still 800']])

    def test_ready_says_why_not(self):
        why = 'PAD script FAILED: until near 10 5 3 not there after 20000 ms (last: 41.0 m away at 1.0,2.0,3.0)'
        report, _ = self.ready(pad=why)
        self.assertEqual((report['s0_ready'], report['ready']['s0_ready']['why']), (False, why))
        report, sent = self.ready(ui='UI state: paused flags=PauseMenu')
        self.assertEqual((report['s0_ready'], sent), (False, []))
        report, sent = self.ready(vitals=dict(dead=True))
        self.assertEqual((report['ready']['s0_ready']['why'], sent), ('Sam is dead', []))


class Stages(unittest.TestCase):
    def setUp(self):
        self.folder = Path(tempfile.mkdtemp())
        self.session_file = self.folder / 'session.json'
        self.session_file.write_text(json.dumps(session_dict()))
        self.env = patch.dict(os.environ, DSKIT_WARM_SESSION=str(self.session_file)); self.env.start()

    def tearDown(self):
        self.env.stop()

    def scenario(self, live, fail=None, soft_fail=False):
        ran = []
        def room(): ran.append('room'); live.check('room_entered_both', True)
        def replay_start(): ran.append('replay_start'); live.require('replay_catchers_both', fail != 'replay_start')
        def roles():
            ran.append('roles'); live.require('replay_fact_12_both', not soft_fail, essential=False)
            live.report['owner_slot'] = 1; live.require('one_owner_one_visitor', fail != 'roles')
        def hits(): ran.append('hits'); live.check('hit_once_s1', live.report['owner_slot'] == 1 and fail != 'hits')
        try:
            live.run_stages([('room', room), ('replay_start', replay_start), ('roles', roles), ('hits', hits)], fresh=('room',))
        except group_live.WarmRefused:
            raise
        except RuntimeError:
            live.ok = False
        return ran

    def finish(self, live):
        with patch('builtins.print'), self.assertRaises(SystemExit):
            live.finish()
        return json.loads((self.folder / 'last-bosses.json').read_text())

    def test_failed_stage_is_recorded_and_a_resume_keeps_the_earlier_stages(self):
        first = fake_live(self.folder, session_dict()); first.report['mode'] = 'replay'; first.report['warm'] = {'session': 'w1'}
        self.assertEqual(self.scenario(first, fail='roles'), ['room', 'replay_start', 'roles'])
        last = self.finish(first)
        self.assertEqual(last['failed_stage'], 'roles')
        self.assertEqual(last['stages']['replay_start']['checks'], ['replay_catchers_both'])
        self.assertEqual(last['stages']['roles']['result'], 'failed')
        second = fake_live(self.folder, session_dict(fresh=False), from_stage='roles'); second.report['mode'] = 'replay'
        second.report['warm'] = {'session': 'w1'}
        self.assertEqual(self.scenario(second), ['roles', 'hits'])
        self.assertTrue(second.ok)
        self.assertEqual(second.report['stages']['room']['result'], 'kept')
        self.assertTrue(second.report['room_entered_both'] and second.report['replay_catchers_both'])
        self.assertEqual(second.report['resumed_from'], dict(stage='roles', report='t'))
        self.finish(second)
        # A kept stage's failed check still fails the resumed run.
        broken = json.loads((self.folder / 'last-bosses.json').read_text()); broken['replay_catchers_both'] = False
        (self.folder / 'last-bosses.json').write_text(json.dumps(broken))
        third = fake_live(self.folder, session_dict(fresh=False), from_stage='hits'); third.report['mode'] = 'replay'
        self.scenario(third)
        self.assertFalse(third.ok)

    def test_resume_refuses_past_the_failed_stage_another_session_or_mode(self):
        first = fake_live(self.folder, session_dict()); first.report.update(mode='replay', warm={'session': 'w1'})
        self.scenario(first, fail='replay_start'); self.finish(first)
        for kw, mode, why in ((dict(), 'replay', 'failed in replay_start'), (dict(tag='w2'), 'replay', 'warm session w1'),
                              (dict(), 'campaign', 'mode replay')):
            with self.subTest(why=why):
                live = fake_live(self.folder, session_dict(fresh=False, **kw), from_stage='hits'); live.report['mode'] = mode
                with self.assertRaisesRegex(group_live.WarmRefused, why):
                    live.run_stages([('room', None), ('replay_start', None), ('roles', None), ('hits', None)])
        live = fake_live(self.folder, session_dict(), from_stage='nope')
        with self.assertRaisesRegex(group_live.WarmRefused, "stages are room"):
            live.run_stages([('room', None), ('hits', None)])

    def test_a_full_warm_run_refuses_used_games_when_its_first_stage_needs_them_fresh(self):
        live = fake_live(self.folder, session_dict(fresh=False)); live.report['mode'] = 'replay'
        with self.assertRaisesRegex(group_live.WarmRefused, 'dskit warm relaunch'):
            self.scenario(live)
        explicit = fake_live(self.folder, session_dict(fresh=False), from_stage='room')   # you say where the games are
        self.assertEqual(self.scenario(explicit), ['room', 'replay_start', 'roles', 'hits'])

    def test_a_refused_run_leaves_the_last_report_in_place(self):
        live = fake_live(self.folder, session_dict(fresh=False)); live.report['warm'] = {'session': 'w1'}
        with patch('builtins.print'), self.assertRaises(SystemExit):
            live.finish()
        self.assertFalse((self.folder / 'last-bosses.json').exists())

    def test_soft_mode_records_non_essential_requires_and_goes_on(self):
        soft = fake_live(self.folder, session_dict()); soft.report['mode'] = 'replay'
        self.assertEqual(self.scenario(soft, soft_fail=True), ['room', 'replay_start', 'roles', 'hits'])
        self.assertFalse(soft.ok)
        self.assertEqual(soft.report['soft_failures'], ['replay_fact_12_both'])
        self.assertEqual(soft.report['stages']['roles']['result'], 'failed')
        self.assertNotIn('failed_stage', soft.report)
        strict = fake_live(self.folder, session_dict(), soft=False)
        self.assertEqual(self.scenario(strict, soft_fail=True), ['room', 'replay_start', 'roles'])
        self.assertEqual(strict.report['failed_stage'], 'roles')
        essential = fake_live(self.folder, session_dict(), soft=True)
        self.assertEqual(self.scenario(essential, fail='replay_start'), ['room', 'replay_start'])   # essential: stops
        cold = fake_live(self.folder)
        self.assertFalse(cold.soft)


class FastPolling(unittest.TestCase):
    def test_until_asks_a_cheap_predicate_again_after_a_quarter_second(self):
        times = []
        def pred():
            times.append(time.monotonic()); return len(times) == 4
        started = time.monotonic()
        self.assertTrue(group_live.until(pred, 10))
        self.assertLess(time.monotonic() - started, 1.2)   # was 3 steps of 2 s
        gaps = [b - a for a, b in zip(times, times[1:])]
        self.assertTrue(all(.2 <= g < .5 for g in gaps), gaps)

    def test_until_waits_about_as_long_as_an_expensive_predicate_took_and_keeps_an_explicit_step(self):
        times = []
        def slow():
            times.append(time.monotonic()); time.sleep(.4); return len(times) == 2
        group_live.until(slow, 10)
        self.assertGreaterEqual(times[1] - times[0], .75)
        with patch.object(group_live.time, 'sleep') as sleep:
            group_live.until(iter([0, 0, 1]).__next__, 10, 3)
        self.assertEqual([c.args[0] for c in sleep.call_args_list], [3, 3])

    def test_until_gives_up_at_its_time(self):
        started = time.monotonic()
        self.assertEqual(group_live.until(lambda: 0, .6), 0)
        self.assertLess(time.monotonic() - started, 1.0)

    def test_wait_ui_returns_on_the_logged_change_without_a_fixed_wait(self):
        with tempfile.TemporaryDirectory() as folder:
            log = Path(folder) / 'mod.log'; log.write_text('UI state: loading flags=Loading page=unknown world=0\n')
            live = fake_live(Path(folder))
            live.log_path = lambda slot: log
            live.ui = lambda slot, timeout=8: 'UI state: loading flags=Loading page=unknown world=0'
            def later():
                time.sleep(.6)
                with log.open('a') as f: f.write('OTHERS x\nUI state: cutscene flags=Cutscene page=unknown world=1\n')
                time.sleep(.3)
                with log.open('a') as f: f.write('UI state: gameplay flags=- page=none world=1\n')
            threading.Thread(target=later).start()
            started = time.monotonic()
            state = live.wait_ui(0, group_live.in_world, 10)
            self.assertEqual(state, 'UI state: gameplay flags=- page=none world=1')
            self.assertLess(time.monotonic() - started, 1.6)
            self.assertIsNone(live.wait_ui(0, lambda u: 'never' in u, .5))

    def test_wait_ui_waits_for_a_log_that_is_not_there_yet(self):
        with tempfile.TemporaryDirectory() as folder:
            log = Path(folder) / 'mod.log'   # a game that has just started: its mod opens the log some seconds later
            live = fake_live(Path(folder))
            live.log_path = lambda slot: log
            live.ui = lambda slot, timeout=8: ''
            def later():
                time.sleep(.9); log.write_text('UI state: gameplay flags=- page=none world=1\n')
            threading.Thread(target=later).start()
            self.assertEqual(live.wait_ui(0, group_live.in_world, 10), 'UI state: gameplay flags=- page=none world=1')

    def test_in_world(self):
        self.assertTrue(group_live.in_world('UI state: busy flags=PrivateRoom+StayPrivateRoom page=unknown world=1'))
        for state in ('UI state: menu flags=TerminalOperation', 'UI state: gameplay flags=PauseMenu', 'UI state: cutscene flags=Cutscene',
                      'UI state: loading flags=Loading', '', None):
            self.assertFalse(group_live.in_world(state), state)


class BothAtOnce(unittest.TestCase):
    def test_pictures_of_every_launched_game_never_fail(self):
        with tempfile.TemporaryDirectory() as folder:
            live = fake_live(Path(folder)); live.runtime.active = {0: 'ta', 1: 'ta'}
            def ds(slot, *args):
                if slot == 1: raise RuntimeError('ds s1 shot failed')
                return 'saved x.png'
            live.ds = ds; live.log = lambda slot: 'UI state: paused flags=Setup+SystemPause page=7:ui_loading_screen_menu_view\n'
            shots = live.pictures('warm-fail')
            self.assertEqual(shots['s0'], dict(picture='saved x.png', ui='UI state: paused flags=Setup+SystemPause page=7:ui_loading_screen_menu_view'))
            self.assertIn('no picture', shots['s1']['picture'])

    def test_one_after_the_other_by_default_both_at_once_only_when_asked(self):
        # Launched at once, both games signed in at the same time and s1 took s0's Steam ticket answer on its
        # loading screen and never reached the world. The default is the order that worked.
        with tempfile.TemporaryDirectory() as folder:
            live = fake_live(Path(folder))
            order, lock = [], threading.Lock()
            def ds(slot, *args):
                with lock: order.append((args[0], slot))
                time.sleep(.3)
                return 'AUTO in game' if args[0] == 'wait' else ''
            live.ds = ds
            live.log = lambda slot: group_live.SHOWN
            with patch.dict(os.environ, {k: v for k, v in os.environ.items() if k != 'DSKIT_PARALLEL_LAUNCH'}, clear=True):
                live.launch_both()
            self.assertEqual(order, [('launch', 1), ('wait', 1), ('launch', 0), ('wait', 0)])
            self.assertTrue(live.report['in_world_s0'] and live.report['in_world_s1'] and live.report['both_shown'])
            order.clear()
            started = time.monotonic()
            with patch.dict(os.environ, DSKIT_PARALLEL_LAUNCH='1'):
                live.launch_both()
            self.assertLess(time.monotonic() - started, .9)   # two launches and two waits of 0.3 s: 0.6 s at once, 1.2 s one by one
            self.assertEqual(sorted(order[:2]), [('launch', 0), ('launch', 1)])

    def test_ending_stops_both_slots_at_once_and_reports_as_before(self):
        with tempfile.TemporaryDirectory() as folder:
            folder = Path(folder); runtime = fake_runtime(folder)
            runtime.started = [(1, 'ta'), (0, 'ta'), (0, 'tb')]
            for slot, tag in runtime.started:
                runtime.runfile(slot, tag).write_text(json.dumps(dict(pid=1, created=2)))
            spans = {}
            verifies = []
            commands = []
            def run(command, **kwargs):
                commands.append(command)
                if 'stop' in command:
                    began = time.monotonic(); time.sleep(.3); spans[(command[3], command[4])] = (began, time.monotonic())
                if 'snapshot_saves.py' in command:
                    time.sleep(.3); return subprocess.CompletedProcess(command, 0, '{"changes": []}', '')
                if 'prepare_instances.py' in command:
                    verifies.append(command)
                    time.sleep(.3)
                return subprocess.CompletedProcess(command, 0, '', '')
            checks = {}
            started = time.monotonic()
            with patch.object(smoke.subprocess, 'run', side_effect=run):
                runtime.cleanup([folder / 'm0', folder / 'm1'], ['a', 'b'], checks.__setitem__)
            elapsed = time.monotonic() - started
            s1 = spans[('1', 'ta')]; s0 = spans[('0', 'tb')]
            self.assertLess(max(s0[0], s1[0]), min(s0[1], s1[1]))   # the two slots' stops overlap
            self.assertLess(spans[('0', 'tb')][1], spans[('0', 'ta')][0] + .05)   # one slot's launches newest first
            self.assertLess(elapsed, 1.3)   # serial: 0.9 s of stops, 0.3 compare, 0.6 verify
            self.assertEqual(list(checks)[:3], ['stop_s0_tb', 'stop_s0_ta', 'stop_s1_ta'])
            self.assertEqual(list(checks)[-5:], ['saves_unchanged', 'verify_s0', 'ep1_restored_s0', 'verify_s1', 'ep1_restored_s1'])
            self.assertTrue(all(v for k, v in checks.items() if not k.startswith('no_fault')), checks)
            self.assertEqual(len(verifies), 1)
            self.assertEqual(verifies[0].count('--verify-group'), 2)
            # Both concurrent stops are identity-only; the one grouped verify above is the source scan.
            self.assertTrue(stops_are_deferred(commands), commands)

    def test_mutant_a_stop_that_ignores_the_deferral_would_scan_both_copies_at_once(self):
        with tempfile.TemporaryDirectory() as folder:
            folder = Path(folder); runtime = fake_runtime(folder)
            runtime.started = [(1, 'ta'), (0, 'ta')]
            commands = []
            def run(command, **kwargs):
                commands.append(command)
                if 'snapshot_saves.py' in command:
                    return subprocess.CompletedProcess(command, 0, '{"changes": []}', '')
                return subprocess.CompletedProcess(command, 0, '', '')
            def ending(r):
                commands.clear()
                with patch.object(smoke.subprocess, 'run', side_effect=run):
                    r.cleanup([folder / 'm0', folder / 'm1'], ['a', 'b'], lambda *a: None)
                return list(commands)
            for slot, tag in runtime.started:
                runtime.runfile(slot, tag).write_text(json.dumps(dict(pid=1, created=2)))
            self.assertTrue(stops_are_deferred(ending(runtime)))   # the real Runtime defers
            # The mutant: Runtime.stop drops cleanup's verify=False, so each concurrent stop scans the installation.
            def stop_ignoring_deferral(slot, tag, verify=True):
                return smoke.Runtime.stop(runtime, slot, tag)   # always verify=True
            runtime.stop = stop_ignoring_deferral
            with self.assertRaises(AssertionError):
                self.assertTrue(stops_are_deferred(ending(runtime)))

    def test_a_failed_grouped_verify_falls_back_to_one_scan_at_a_time(self):
        # F1 turnpark: both per-slot verifies failed together while the saves were unchanged, because two full source
        # scans ran at once under memory pressure. The fallback after a failed group verify must not repeat that.
        with tempfile.TemporaryDirectory() as folder:
            folder = Path(folder); runtime = fake_runtime(folder)
            runtime.started = [(0, 'ta'), (1, 'ta')]
            spans, verifies = {}, []
            def run(command, **kwargs):
                if 'snapshot_saves.py' in command:
                    return subprocess.CompletedProcess(command, 0, '{"changes": []}', '')
                if 'prepare_instances.py' in command:
                    group = '--verify-group' in command
                    verifies.append(command)
                    if group:
                        return subprocess.CompletedProcess(command, 1, '', 'source changed: data/x')
                    began = time.monotonic(); time.sleep(.3)
                    spans[command[4].rsplit('/', 1)[-1]] = (began, time.monotonic())
                return subprocess.CompletedProcess(command, 0, '', '')
            checks = {}
            with patch.object(smoke.subprocess, 'run', side_effect=run):
                runtime.cleanup([folder / 'm0', folder / 'm1'], ['a', 'b'], checks.__setitem__)
            self.assertEqual(len(verifies), 3)                       # one grouped try, then each copy
            self.assertEqual(verifies[0].count('--verify-group'), 2)
            self.assertTrue(checks['verify_s0'] and checks['verify_s1'], checks)
            (a0, b0), (a1, b1) = spans['s0'], spans['s1']
            self.assertLessEqual(b0, a1 + .02)                       # the fallback verifies never overlap

    def test_mutant_a_parallel_isolation_fallback_would_scan_both_copies_at_once(self):
        # The mutant: the old parallel fallback (the two full source scans at once that failed in F1 turnpark).
        with tempfile.TemporaryDirectory() as folder:
            folder = Path(folder); runtime = fake_runtime(folder)
            runtime.started = [(0, 'ta'), (1, 'ta')]
            spans = {}
            def run(command, **kwargs):
                if 'snapshot_saves.py' in command:
                    return subprocess.CompletedProcess(command, 0, '{"changes": []}', '')
                if 'prepare_instances.py' in command:
                    if '--verify-group' in command:
                        return subprocess.CompletedProcess(command, 1, '', 'source changed: data/x')
                    began = time.monotonic(); time.sleep(.3)
                    spans[command[4].rsplit('/', 1)[-1]] = (began, time.monotonic())
                return subprocess.CompletedProcess(command, 0, '', '')
            checks = {}
            with patch.object(smoke, 'serial', smoke.parallel), patch.object(smoke.subprocess, 'run', side_effect=run):
                runtime.cleanup([folder / 'm0', folder / 'm1'], ['a', 'b'], checks.__setitem__)
            (a0, b0), (a1, b1) = spans['s0'], spans['s1']
            self.assertLess(max(a0, a1), min(b0, b1))                # the mutant scans the two copies together


class Plans(unittest.TestCase):
    def dry(self, *args, **env):
        return subprocess.run([sys.executable, '-B', str(KIT / 'bosses_smoke.py'), 'example', '--dry', *args], env=offline_env(**env),
                              capture_output=True, text=True, timeout=10)

    def test_bosses_plan_names_its_stages_soft_requires_and_the_warm_run(self):
        r = self.dry('--warm', BOSSES_REPLAY='289')
        self.assertEqual(r.returncode, 0, r.stderr)
        plan = json.loads(r.stdout)
        self.assertEqual(plan['stages'][:4], ['room', 'replay_start', 'roles', 'hits'])
        self.assertTrue(plan['warm_ready'])
        self.assertEqual(plan['warm']['run_stages'], plan['stages'])
        self.assertEqual(set(plan['warm']['soft']), {"'replay_fact_12_both'", "'campaign_not_replay_both'", "'hit_converged_s' + str(slot)"})
        self.assertIn('warm down', ' '.join(plan['warm']['ending']))
        resumed = json.loads(self.dry('--warm', '--from', 'hits', BOSSES_REPLAY='289').stdout)['warm']
        self.assertEqual((resumed['run_stages'], resumed['kept_from_last_report']), (['hits'], ['room', 'replay_start', 'roles']))
        self.assertIn('skipped', resumed['reset'])
        campaign = json.loads(self.dry('--warm', BOSSES_CAMPAIGN='1').stdout)
        self.assertFalse(campaign['warm_ready'])
        self.assertIn('BOSSES_REPLAY', campaign['warm_refusal'])
        self.assertEqual(campaign['stages'][:1], ['candidates'])

    def test_bosses_default_is_the_first_catchers_replay(self):
        # The campaign search (the old default) failed all seven of its live runs since 2026-11-23: no candidate save holds a
        # boss fight. The default is replay 287 (the first catcher), which runs warm, on the room save.
        plan = json.loads(self.dry('--warm').stdout)
        self.assertTrue(plan['warm_ready'])
        self.assertEqual((plan['stages'][:4], plan['code'], plan['baseline']),
                         (['room', 'replay_start', 'roles', 'hits'], '287', 'full --only autosave6'))
        self.assertEqual(json.loads(self.dry(BOSSES_REPLAY='289').stdout)['code'], '289')
        self.assertEqual(json.loads(self.dry(BOSSES_MAP='1').stdout).get('code'), None)
        self.assertEqual(json.loads(self.dry(BOSSES_CAMPAIGN='1').stdout)['baseline'], 'full --only quicksave21,quicksave22')

    def test_from_needs_warm_and_a_known_stage(self):
        self.assertEqual(self.dry('--from', 'hits').returncode, 2)
        r = self.dry('--warm', '--from', 'nope', BOSSES_REPLAY='289')
        self.assertEqual(r.returncode, 2); self.assertIn("stages are room", r.stderr)
        self.assertEqual(self.dry('--soft', '--strict').returncode, 2)

    def test_dskit_routes_a_warm_plan_without_a_session_and_a_live_warm_run_needs_dskit(self):
        r = subprocess.run([str(KIT / 'dskit'), 'smoke', 'bosses', 'example', '--warm', '--dry'], env=offline_env(BOSSES_REPLAY='289'),
                           capture_output=True, text=True, timeout=10)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn('warm', json.loads(r.stdout))
        r = subprocess.run([sys.executable, '-B', str(KIT / 'bosses_smoke.py'), 'example', '--warm'], env=offline_env(BOSSES_REPLAY='289'),
                           capture_output=True, text=True, timeout=10)
        self.assertEqual(r.returncode, 2); self.assertIn('runs through dskit', r.stderr)

    def test_dskit_registers_warm_smokes_that_use_live(self):
        table = (KIT / 'dskit').read_text()
        import re
        names = re.search(r'WARM_SMOKES=" ([^"]+) "', table).group(1).split()
        for name in names:
            self.assertIn("Live('" + name + "'", (KIT / f'{name}_smoke.py').read_text())
        self.assertEqual(subprocess.run(['bash', '-n', str(KIT / 'dskit')]).returncode, 0)


import modref
MOD_CONFIG = modref.mod_checkout() / 'mod/config.cpp'


def strand_token_users(config_source):
    """The keys config.cpp accepts as a use of strand_token, from its own refusal text ("strand_token requires A, B or C")."""
    m = re.search(r'strand_token requires ([\w, ]+?)"', config_source)
    return set(re.findall(r'\w+', m[1].replace(' or ', ', '))) if m else set()


class StrandTokenSmokes(unittest.TestCase):
    """The mod refuses a strand_token that no feature uses, before the game starts (redirect: invalid mod config):
    gestures failed that way every run from 11-21 to 11-29, and playerkeys would have on its first run."""
    @unittest.skipUnless(MOD_CONFIG.exists(), 'no mod checkout with mod/config.cpp')
    def test_a_smoke_that_sets_strand_token_turns_on_a_feature_that_uses_it(self):
        users = strand_token_users(MOD_CONFIG.read_text())
        self.assertIn('player_map', users)
        bad = [p.name for p in sorted(KIT.glob('*.py')) if 'strand_token=' in (t := p.read_text(errors='replace'))
               and not any(re.search(rf"\b{k}=|['\"]{k}['\"]\s*[:\]]", t) for k in users)]
        self.assertEqual(bad, [])

    def test_the_list_is_read_from_the_refusal_text(self):
        self.assertEqual(strand_token_users('throw x("strand_token requires chat, player_map or travel");'), {'chat', 'player_map', 'travel'})
        self.assertEqual(strand_token_users('nothing'), set())


class RelayKey(unittest.TestCase):
    def test_a_live_key_fits_the_relay_token(self):
        """The server refuses a relay token over 32 characters and exits (world/relay.cpp): groupfootpaths' name plus its
        batch tag made 34."""
        text = (KIT / 'group_live.py').read_text()
        self.assertIn("self.key = (name + re.sub(r'\\W', '', tag))[:32]", text)
        name, tag = 'groupfootpaths', 'gfpns2-groupfootpaths'
        self.assertLessEqual(len((name + re.sub(r'\W', '', tag))[:32]), 32)


class OwnedKeyServer(unittest.TestCase):
    def test_host_ticket_uses_the_public_key_that_owns_the_server(self):
        with tempfile.TemporaryDirectory() as folder:
            live = group_live.Live.__new__(group_live.Live)
            live.mod = Path(folder)
            live.run = live.mod / 'run'
            live.port, live.relay, live.key = 48023, 48024, 'title-proof'
            live.win = str
            live.require = lambda name, check: self.assertTrue(check, name)
            exe = live.mod / 'world/build/openstrand-server.exe'
            exe.parent.mkdir(parents=True)
            exe.touch()
            issued = []
            keys = {'host.key': 'a' * 64, 'visit.key': 'b' * 64}

            def generate(args, **_):
                name = Path(args[-1]).name
                issued.append(name)
                return SimpleNamespace(stdout=keys[name])

            def spawn(args, *, stdout, **_):
                self.assertEqual(issued, ['host.key'])
                self.assertEqual(args[args.index('--owner') + 1], keys['host.key'])
                stdout.write('listening\n')
                stdout.flush()

            def call(who, method, endpoint, body):
                self.assertEqual(body['player'], 'ed25519-' + keys[who + '.key'])
                return {'ticket': 'ticket', 'token': 'token', 'relay_id': 201}

            live.runtime = SimpleNamespace(spawn=spawn)
            live.call = call
            with patch.object(group_live.subprocess, 'run', side_effect=generate):
                live.start_keys_server(('--policy-set', 'identity=keys'), owned=True)
            self.assertEqual(issued, ['host.key', 'visit.key'])
            self.assertEqual(live.ids, ['ed25519-' + keys['host.key'], 'ed25519-' + keys['visit.key']])


class TimeoutLeftovers(unittest.TestCase):
    """A smoke or probe killed by its timeout skips its own cleanup: dskit stops the games and servers it launched
    (a loadtest's game and server once outlived its timeout and the runs after it failed)."""
    def functions(self):
        text = (KIT / 'dskit').read_text()
        return text[text.index('timed_out() {'):text.index('used_tag() {')]

    def run_leftovers(self, base, files, fake_ds='echo "$@" >> "$LOG"'):
        with tempfile.TemporaryDirectory() as d:
            d = Path(d); ev = d / 'ev'; ev.mkdir(); bin_ = d / 'bin'; bin_.mkdir(); log = d / 'calls'
            for f in files: (ev / f).write_text('{}')
            (d / 'ds.py').write_text('import os, sys\nopen(os.environ["LOG"], "a").write("ds " + " ".join(sys.argv[1:]) + "\\n")\n')
            ps = bin_ / 'powershell.exe'; ps.write_text('#!/bin/sh\nprintf "ps %s\\n" "$*" >> "$LOG"\n'); ps.chmod(0o755)
            script = self.functions() + f'stop_leftovers {base}\n'
            env = dict(os.environ, PATH=f'{bin_}:{os.environ["PATH"]}', EV=str(ev), T=str(d), LOG=str(log), DSKIT_SESSION='sess-1')
            r = subprocess.run(['bash', '-c', script], env=env, capture_output=True, text=True, timeout=30)
            self.assertEqual(r.returncode, 0, r.stderr)
            return log.read_text().splitlines() if log.exists() else []

    def test_each_run_file_of_the_run_is_stopped_and_its_servers(self):
        calls = self.run_leftovers('lt1-loadtest', ['run-lt1-loadtestb.json', 'run-lt1-loadtestb-s1.json',
                                   'run-lt1-loadtestb.start.json', 'run-lt1-loadtestb.cleanup.json', 'run-tw1-towb.json'])
        self.assertEqual(sorted(c for c in calls if c.startswith('ds ')), ['ds 0 lt1-loadtestb stop', 'ds 1 lt1-loadtestb stop'])
        ps = [c for c in calls if c.startswith('ps ')]
        self.assertEqual(len(ps), 1)
        self.assertIn(r"\sess-1\*-lt1-loadtest*\openstrand-server.exe", ps[0])

    def test_nothing_launched_stops_no_game(self):
        self.assertEqual([c for c in self.run_leftovers('x-y', ['run-other.json']) if c.startswith('ds ')], [])

    def test_timeouts_only(self):
        f = self.functions()
        for code, want in ((124, 0), (137, 0), (1, 1), (0, 1)):
            self.assertEqual(subprocess.run(['bash', '-c', f + f'timed_out {code}']).returncode, want, code)

    def test_smoke_and_cold_probe_call_it_after_their_timeout(self):
        text = (KIT / 'dskit').read_text()
        self.assertIn('timed_out $e && stop_leftovers "${spec[1]}$tag"', text)
        self.assertIn('timed_out $e && ! wants_warm "$@" && stop_leftovers "$tag-$name"', text)


if __name__ == '__main__':
    unittest.main()
