"""Game-free coverage of warm probes (kit README "Warm probes"): `dskit probe NAME TAG --keep` leaves s0 up as a warm
probe session and hands the live lock to warm.py's holder; `--warm` attaches to it (use lock, refusals, the reset hook,
the between-probes check, a broken session). The game is a fake behind Probe.ds; savebase, the save compare and the
verifies are faked subprocess calls; the holder is warm.py's real one."""
# The kit reads its settings once, at import: give it a throw-away config (state in a temp folder) before anything imports it.
import atexit, json as _json, os as _os, shutil as _shutil, tempfile as _tempfile
_CFG = _tempfile.mkdtemp(prefix='dskit-test-'); atexit.register(_shutil.rmtree, _CFG, True)
with open(_os.path.join(_CFG, 'dskit.json'), 'w') as _f: _json.dump(dict(state=_os.path.join(_CFG, 'state')), _f)
for _k in ('DSKIT_STATE', 'DSKIT_SESSION', 'DSKIT_LIVE_LOCK'): _os.environ.pop(_k, None)
_os.environ['DSKIT_CONFIG'] = _os.path.join(_CFG, 'dskit.json')
import io
import json
import os
import re
from pathlib import Path
import signal
import subprocess
import sys
import tempfile
import time
import types
import unittest
import warnings
from unittest.mock import patch

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import probekit
import warm
from test_fastkit import flock_busy, offline_env


def end(pid):
    """Kill a holder and reap it (its copy of the live lock goes with it)."""
    try: os.kill(pid, signal.SIGKILL); os.waitpid(pid, 0)
    except (ProcessLookupError, ChildProcessError): pass


def expect_mutant_caught(test, body):
    """A mutant (a behaviour broken on purpose) must make the test body fail."""
    with test.assertRaises(AssertionError):
        body()


class FakeGame:
    """One copy behind Probe.ds: a mod log that answers each lab command, Windows' alive answer, a crash log."""
    def __init__(self, lab, ev, ui='UI state: gameplay flags=none'):
        self.lab, self.ev, self.calls, self.lines, self.up, self.ui = lab, ev, [], [], True, list(ui) if isinstance(ui, list) else [ui]
        self.die_on, self.crash_on = None, None

    def crash_path(self, tag):
        r = json.loads((self.ev / f'run-{tag}.json').read_text())
        return self.lab / 's0/redirect-data' / f"crash-{r['pid']}-{r['created']:016x}.log"

    def __call__(self, probe, *a, timeout=600):
        tag = probe.game_tag or probe.run_tag
        a = [str(x) for x in a]
        if a[0] not in ('log', 'alive'):
            self.calls.append((tag, *a))
        if a[0] == 'log': return '\n'.join(self.lines) + '\n' if self.lines else ''
        if a[0] == 'alive': return 'True' if self.up else 'False'
        if a[0] == 'launch':
            (self.ev / f'run-{tag}.json').write_text(json.dumps(dict(pid=4242, created=77)))
            self.crash_path(tag).write_bytes('START\n'.encode('utf-16-le'))
            self.lines.append('AUTO in game'); return '{"pid": 4242}'
        if a[0] == 'wait': return 'AUTO in game'
        if a[0] == 'stop': self.up = False; return '{"ok": true}'
        if a[0] == 'pad': self.lines += ['PAD script started', 'PAD script finished']; return ''
        if a[0] == 'shot': return 'shot ' + a[1]
        if a[0] == 'cmd':
            words = ' '.join(a[2:])
            if a[1] == 'puppet.ui':
                state = self.ui.pop(0) if len(self.ui) > 1 else self.ui[0]
                if state: self.lines.append(state)
            elif a[1] == 'puppet.ride': self.lines.append(f'RIDE {a[2]} done' if a[2] in ('goto', 'place') else 'RIDE ignored command for another process')   # the mod since `on` went
            else: self.lines.append(f'SPAWNREG {words}: answered')
            if self.crash_on and self.crash_on in words:
                with open(self.crash_path(tag), 'ab') as f: f.write('CRASH access violation\n'.encode('utf-16-le'))
            if self.die_on and self.die_on in words: self.up = False
            return ''
        return ''


def steps_of(log):
    def run(p):
        log.append('run')
        p.lab_line(['spawn', 'titan', '1'], r'^SPAWNREG ', secs=1, settle=0)
        p.shot('end')
    return [('run', 'native', 'one spawn', run)]


class WarmProbes(unittest.TestCase):
    def setUp(self):
        warnings.simplefilter('ignore', ResourceWarning)   # the holder outlives its Popen on purpose
        self.root = Path(tempfile.mkdtemp())
        self.lab, self.state = self.root / 'lab', self.root / 'state'
        for s in (0, 1):
            (self.lab / f's{s}/redirect-data/mod').mkdir(parents=True)
            (self.lab / f's{s}/redirect-data/mod/mod.json').write_text(json.dumps(dict(session=s, provider='real')))
        self.notes = self.root / 'notes'; self.ev = Path(str(self.notes) + '-live'); self.ev.mkdir()
        self.env = offline_env(DSKIT_STATE=str(self.state), DSKIT_SESSION='me')
        self.places = warm.Places(warm.state_dir(self.env))
        self.game = FakeGame(self.lab, self.ev)
        self.subprocess_calls = []
        self.children = []
        kitenv = types.SimpleNamespace(N=str(self.notes), DS=str(self.root), TOOLS=str(KIT), W=str(self.root / 'mod'))
        real_run = subprocess.run
        def fake_run(argv, *a, **kw):   # savebase, the save compare, the verifies: never the real thing
            if 'snapshot_saves.py' in ' '.join(map(str, argv)) or 'savebase.py' in ' '.join(map(str, argv)) \
                    or 'prepare_instances.py' in ' '.join(map(str, argv)):
                self.subprocess_calls.append([Path(str(x)).name for x in argv if str(x).endswith('.py')] + [str(x) for x in argv if not str(x).endswith('.py')][2:])
                return subprocess.CompletedProcess(argv, 0, '{"ok": true, "changes": []}', '')
            return real_run(argv, *a, **kw)
        self.patches = [patch.dict(os.environ, self.env, clear=True), patch.dict(sys.modules, kitenv=kitenv),
                        patch.object(probekit, 'LAB', self.lab), patch.object(probekit.Probe, 'ds', lambda probe, *a, **kw: self.game(probe, *a, **kw)),
                        patch.object(probekit.subprocess, 'run', fake_run), patch.object(probekit.time, 'sleep', lambda s: None),
                        patch('sys.stdout', new_callable=io.StringIO)]
        for p in self.patches: p.start()
        self.ran = []

    def tearDown(self):
        for p in reversed(self.patches): p.stop()
        for pid in set(self.children + self.holders()): end(pid)

    def holders(self):
        pids = []
        for f in [self.places.session, *self.places.warm.glob('session-*.json')]:
            try: pids.append(int(json.loads(f.read_text()).get('holder_pid') or 0))
            except (OSError, ValueError): pass
        return [p for p in pids if p]

    def probe(self, warm_ok=True, reset=None, baseline='ep3-28h', config=None):
        return probekit.Probe('labx', 'doc', steps_of(self.ran), baseline, dict(config or dict(puppet_probe=True)), reset=reset, warm=warm_ok)

    def keep(self, tag='k1', **kw):
        code = self.probe(**kw).main([tag, '--keep', '--idle', '5'])
        session = warm.load(self.places.session) if self.places.session.exists() else None
        if session: self.children.append(session['holder_pid'])
        return code, session

    def report(self, tag):
        return json.loads((self.ev / f'probe-{tag}-labx.json').read_text())

    # -- keep ------------------------------------------------------------------------------------------------------------
    def test_keep_leaves_s0_up_as_a_probe_session_and_hands_the_live_lock_to_the_holder(self):
        code, session = self.keep()
        self.assertEqual(code, 0)
        self.assertEqual([c[1] for c in self.game.calls].count('launch'), 1)
        self.assertNotIn('stop', [c[1] for c in self.game.calls])
        self.assertEqual((session['kind'], session['status'], session['launch_tag'], session['active']), ('probe', 'up', 'k1-labx', {'0': 'k1-labx'}))
        self.assertEqual(session['baseline'], ['ep3-28h']); self.assertEqual(session['idle_seconds'], 300)
        self.assertEqual(json.loads(session['originals'][0]), dict(session=0, provider='real'))   # the clean config, for warm down
        self.assertTrue(json.loads((self.lab / 's0/redirect-data/mod/mod.json').read_text())['puppet_probe'])   # the game's config stays
        self.assertTrue(warm.holder_alive(session))
        self.assertTrue(flock_busy(self.places.live_lock))   # the holder keeps the lock after this process let go
        self.assertIn('warm probe session k1', self.places.live_holder.read_text())
        names = [c[0] for c in self.subprocess_calls]
        self.assertEqual(names, ['savebase.py'])   # no save compare, verify or ep1: those wait for warm down
        r = self.report('k1')
        self.assertEqual((r['mode'], r['complete'], r['saves_unchanged']), ('keep', True, 'at dskit warm down'))
        self.assertEqual(r['kept']['session'], 'k1')

    def test_keep_takes_dskits_open_lock_and_refuses_another_fd(self):
        fd = warm.lock(self.places.live_lock)
        with patch.dict(os.environ, DSKIT_LIVE_FD=str(fd)):
            code, session = self.keep()
        os.close(fd)   # dskit's bash lets go; the holder's copy keeps it
        self.assertEqual(code, 0)
        self.assertTrue(flock_busy(self.places.live_lock))
        end(session['holder_pid'])
        self.assertFalse(flock_busy(self.places.live_lock))
        other = os.open(self.root / 'x', os.O_WRONLY | os.O_CREAT)
        with patch.dict(os.environ, DSKIT_LIVE_FD=str(other)):
            self.assertEqual(self.probe().main(['k2', '--keep']), 2)
        self.assertEqual(self.game.calls[-1][0], 'k1-labx')   # k2 sent nothing

    def test_keep_is_refused_while_a_warm_session_is_up_and_busy_when_the_lock_is_held(self):
        self.keep()
        calls = len(self.game.calls)
        self.assertEqual(self.probe().main(['k2', '--keep']), 2)
        warm.save(self.places.session, dict(warm.load(self.places.session), status='down'))
        self.assertEqual(self.probe().main(['k3', '--keep']), 3)   # the holder still has the lock
        self.assertEqual(len(self.game.calls), calls)

    def test_a_game_that_died_or_faulted_is_not_kept_the_standard_ending_runs(self):
        for what in ('die', 'crash'):
            with self.subTest(what=what):
                self.game.__init__(self.lab, self.ev)
                setattr(self.game, 'die_on' if what == 'die' else 'crash_on', 'titan')
                code, session = self.keep(tag='d' + what)
                self.assertEqual(code, 1)
                self.assertIsNone(session)
                self.assertIn('stop', [c[1] for c in self.game.calls] if what == 'crash' else ['stop'])
                r = self.report('d' + what)
                self.assertFalse(r['kept']); self.assertIn('snapshot_saves.py', [c[0] for c in self.subprocess_calls])
                self.assertFalse(flock_busy(self.places.live_lock))   # the own lock was let go
                self.assertEqual(json.loads((self.lab / 's0/redirect-data/mod/mod.json').read_text()), dict(session=0, provider='real'))

    # -- warm ------------------------------------------------------------------------------------------------------------
    def test_warm_attaches_resets_runs_and_keeps_the_game(self):
        self.keep()
        self.game.calls.clear(); self.ran.clear(); self.subprocess_calls.clear()
        self.game.ui = ['UI state: menu flags=PauseMenu', 'UI state: gameplay flags=none']
        self.assertEqual(self.probe(reset=['despawn all']).main(['w1', '--warm']), 0)
        verbs = [c[1:] for c in self.game.calls]
        self.assertTrue(all(c[0] == 'k1-labx' for c in self.game.calls))   # every call to the kept game
        self.assertNotIn(('launch',), verbs); self.assertNotIn(('stop',), verbs)
        self.assertEqual(self.subprocess_calls, [])   # no savebase, compare, verify
        self.assertIn(('pad', 'tap ESC', 'wait 1200'), verbs)   # out of the pause menu first
        reset = verbs.index(('cmd', 'puppet.cargo', 'despawn', 'all')); spawn = verbs.index(('cmd', 'puppet.cargo', 'spawn', 'titan', '1'))
        self.assertLess(reset, spawn)
        self.assertIn(('shot', 'w1-labx-end'), verbs)   # pictures named after this probe too
        r = self.report('w1')
        self.assertEqual((r['mode'], r['complete'], r['warm']['launch_tag'], r['warm']['reset'], r['warm']['status_after']),
                         ('warm', True, 'k1-labx', ['despawn all'], 'up'))
        self.assertIn('k1-labx-w1-labx-end.png', r['shots'])
        s = warm.load(self.places.session)
        self.assertEqual([x['tag'] for x in s['smokes']], ['k1', 'w1']); self.assertEqual(s['status'], 'up')
        self.assertFalse(flock_busy(self.places.use_lock))   # the use lock is free again
        self.assertTrue(flock_busy(self.places.live_lock))

    def test_reset_from_the_command_line_or_the_environment_and_none(self):
        self.keep()
        self.game.calls.clear()
        self.assertEqual(self.probe(reset=['despawn all']).main(['w1', '--warm', '--reset', 'mreset;ride goto 1 2 3']), 0)
        verbs = [' '.join(c[1:]) for c in self.game.calls]
        self.assertIn('cmd puppet.cargo mreset', verbs); self.assertIn('cmd puppet.ride goto 1 2 3', verbs)
        self.assertNotIn('cmd puppet.ride on', verbs)   # gone from the mod with the two-player link: goto does its own setup
        self.assertNotIn('cmd puppet.cargo despawn all', verbs)
        self.game.calls.clear()
        with patch.dict(os.environ, PROBE_RESET='none'):
            self.assertEqual(self.probe(reset=['despawn all']).main(['w2', '--warm']), 0)
        self.assertNotIn('cmd puppet.cargo despawn all', [' '.join(c[1:]) for c in self.game.calls])
        self.assertEqual(self.report('w2')['warm']['reset'], [])

    def test_warm_refusals_change_nothing(self):
        self.refusals(self.subTest)

    def refusals(self, sub):
        self.keep()
        self.game.calls.clear()
        cases = [(dict(baseline='ep1'), 'baseline'), (dict(config=dict(puppet_probe=True, group_pings=True)), 'group_pings'),
                 (dict(config=dict(puppet_probe=None)), 'without puppet_probe'), (dict(warm_ok=False), 'no warm mode')]
        for i, (kw, why) in enumerate(cases):
            with sub(why=why):
                with patch('sys.stderr', new_callable=io.StringIO) as err:
                    self.assertEqual(self.probe(**kw).main([f'r{i}', '--warm']), 2)
                self.assertIn(why, err.getvalue())
        self.assertEqual(self.game.calls, [])
        self.assertEqual(warm.load(self.places.session)['smokes'][-1]['tag'], 'k1')

    def test_warm_is_busy_while_another_run_uses_the_session_and_refused_without_one(self):
        self.keep()
        self.game.calls.clear()
        use = warm.lock(self.places.use_lock)
        self.assertEqual(self.probe().main(['b1', '--warm']), 3)
        os.close(use)
        self.assertEqual(self.game.calls, [])
        warm.save(self.places.session, dict(warm.load(self.places.session), owner='other'))
        self.assertEqual(self.probe().main(['b2', '--warm']), 2)
        self.places.session.unlink()
        self.assertEqual(self.probe().main(['b3', '--warm']), 2)
        self.assertEqual(self.game.calls, [])

    def test_a_game_that_dies_or_faults_in_a_warm_run_breaks_the_session(self):
        for what in ('die', 'crash'):
            with self.subTest(what=what):
                for pid in self.holders(): end(pid)
                self.places.session.unlink(missing_ok=True)
                self.game.__init__(self.lab, self.ev)
                code, _ = self.keep(tag='k' + what)
                self.assertEqual(code, 0)
                setattr(self.game, 'die_on' if what == 'die' else 'crash_on', 'titan')
                self.assertEqual(self.probe().main(['x' + what, '--warm']), 1)
                s = warm.load(self.places.session)
                self.assertEqual(s['status'], 'broken')
                r = self.report('x' + what)
                self.assertEqual(r['warm']['status_after'], 'broken (dskit warm down)')
                self.assertEqual(self.probe().main(['y' + what, '--warm']), 2)   # refused until warm down

    def test_mutant_a_warm_probe_that_ignores_the_baseline_is_caught(self):
        def mutant():
            with patch.object(probekit, 'warm_refusal', lambda *a, **k: None):
                self.refusals(lambda **kw: __import__('contextlib').nullcontext())
        expect_mutant_caught(self, mutant)

    def test_mutant_a_keep_that_stops_the_game_is_caught(self):
        def mutant():
            with patch.object(probekit.Probe, 'keep_refusal', lambda self: 'mutant: never kept'):
                self.test_keep_leaves_s0_up_as_a_probe_session_and_hands_the_live_lock_to_the_holder()
        expect_mutant_caught(self, mutant)

    def test_mutant_a_warm_probe_without_the_use_lock_is_caught(self):
        def mutant():
            real = warm.lock
            with patch.object(warm, 'lock', lambda path, *a, **k: os.open(path, os.O_WRONLY | os.O_CREAT) if 'use' in str(path) else real(path, *a, **k)):
                self.test_warm_is_busy_while_another_run_uses_the_session_and_refused_without_one()
        expect_mutant_caught(self, mutant)


class DskitLock(unittest.TestCase):
    """dskit's locked(): it exports the open lock (DSKIT_LIVE_FD=9) and leaves the holder text a probe --keep wrote."""
    def run_locked(self, body, source=None):
        source = source or (KIT / 'dskit').read_text()
        start = source.index('locked() {'); fn = source[start:source.index('\n}\n', start) + 3]
        with tempfile.TemporaryDirectory() as d:
            script = (f'state={d}; DSKIT_SESSION=me; DSKIT_LIVE_LOCK={d}/live.lock; live_holder={d}/live.holder\n{fn}\n'
                      f'job() {{ {body}; }}\nlocked job; echo "holder=$(cat {d}/live.holder)"')
            # a test run under a live lock (dskit prepush) inherits DSKIT_LOCKED: without it locked() takes the lock itself
            env = {k: v for k, v in os.environ.items() if k not in ('DSKIT_LOCKED', 'DSKIT_LIVE_FD')}
            return subprocess.run(['bash', '-c', script], capture_output=True, text=True, env=env).stdout

    def test_the_lock_is_exported_and_a_handed_over_holder_text_stays(self):
        out = self.run_locked('echo "fd=$DSKIT_LIVE_FD"; [ -e /proc/self/fd/$DSKIT_LIVE_FD ] && echo open; echo "me warm probe session k1" > "$live_holder"')
        self.assertIn('fd=9', out); self.assertIn('open', out); self.assertIn('holder=me warm probe session k1', out)
        self.assertIn('holder=\n', self.run_locked('true'))   # an ordinary run clears its own text

    def test_mutant_a_locked_that_always_clears_is_caught(self):
        old = (KIT / 'dskit').read_text().replace('[ "$(cat "$live_holder" 2>/dev/null)" = "$text" ] && : > "$live_holder"',
                                                   ': > "$live_holder"')
        expect_mutant_caught(self, lambda: self.assertIn('holder=me warm', self.run_locked(
            'echo "me warm probe session k1" > "$live_holder"', old)))


class Refusal(unittest.TestCase):
    """warm_refusal (pure): what a probe needs against the warm game."""
    session = dict(active={'0': 'k1-labcmd'}, baseline=['ep3-28h'], fast=False)
    running = dict(session=3, nickname='Host Sam', others_gear=True, puppet_probe=True, group_pings=True)

    def test_keys_the_game_has_and_the_probe_does_not_set_are_fine(self):
        self.assertIsNone(probekit.warm_refusal('labcmd', 'ep3-28h', dict(nickname='Host Sam', puppet_probe=True), self.session, self.running, {}))

    def test_baseline_values_removed_keys_fast_and_no_s0(self):
        r = lambda **kw: probekit.warm_refusal('labcmd', kw.get('baseline', 'ep3-28h'), kw.get('extra', {}), kw.get('session', self.session),
                                               self.running, kw.get('env', {}))
        self.assertIn('baseline ep1 but the warm game has ep3-28h', r(baseline='ep1'))
        self.assertIn('nickname="Bea" (the game: "Host Sam")', r(extra=dict(nickname='Bea')))
        self.assertIn("player_id=201 (the game: not set)", r(extra=dict(player_id=201)))
        self.assertIn('without group_pings', r(extra=dict(group_pings=None)))
        self.assertIn('fast timers', r(env=dict(DSKIT_FAST='1')))
        self.assertIn('no game in s0', r(session=dict(self.session, active={'1': 'x'})))
        self.assertIn('dskit probe labcmd TAG --keep', r(baseline='ep1'))


class Sessions(unittest.TestCase):
    """warm.py with a probe session: smokes and relaunch refuse it, status names it, warm down has no server to stop."""
    def setUp(self):
        self.folder = Path(tempfile.mkdtemp())
        self.env = offline_env(DSKIT_STATE=str(self.folder), DSKIT_SESSION='me')
        self.places = warm.Places(warm.state_dir(self.env))
        self.session = dict(kind='probe', tag='k1', owner='me', status='up', launch_tag='k1-labcmd', active={'0': 'k1-labcmd'},
                            started=[[0, 'k1-labcmd']], baseline=['ep3-28h'], config_added=dict(puppet_probe=True), mod=str(self.folder),
                            originals=['{}', '{}'], created=1.0, last_used=time.time(), idle_seconds=1800, smokes=[dict(tag='k1')],
                            holder_pid=os.getpid(), holder_start='x')

    def test_smokes_refuse_a_probe_session(self):
        warm.save(self.places.session, self.session)
        with patch.object(warm, 'holder_alive', lambda s: True):
            with self.assertRaisesRegex(warm.Refused, 'probe session'):
                warm.check(self.places, self.env)
            self.assertEqual(warm.check(self.places, self.env, kinds=('group', 'probe')), str(self.places.session))
        self.assertIn('warm probe session k1 (1 probes', warm.holder_text(self.session))

    def test_status_and_ending_runtime(self):
        warm.save(self.places.session, self.session)
        with patch('builtins.print') as out:
            warm.status(self.places)
        text = ' '.join(str(c.args[0]) for c in out.call_args_list)
        self.assertIn('probe game s0 k1-labcmd', text); self.assertIn('puppet_probe', text)
        kitenv = types.SimpleNamespace(N=str(self.folder / 'n'), DS=str(self.folder), TOOLS=str(KIT), W=str(self.folder), LAB=self.folder / 'slots')
        with patch.dict(sys.modules, kitenv=kitenv):
            runtime = warm.ending_runtime(self.session)
        self.assertEqual(runtime.helpers, [])   # no openstrand-server to stop
        self.assertEqual(runtime.started, [(0, 'k1-labcmd')]); self.assertEqual(runtime.active, {0: 'k1-labcmd'})


class MatrixGame(FakeGame):
    """FakeGame that also answers the matrix's reads: mreset clean, porterstate at the anchor."""
    def __call__(self, probe, *a, timeout=600):
        a = [str(x) for x in a]
        if a[:3] == ['cmd', 'puppet.cargo', 'mreset']:
            self.calls.append((probe.game_tag or probe.run_tag, *a)); self.lines.append('MRESET row=done state=clean ms=1'); return ''
        if a[:3] == ['cmd', 'puppet.cargo', 'porterstate']:
            self.calls.append((probe.game_tag or probe.run_tag, *a)); self.lines.append('PORTER {"position": [1145.5, 295.0, 165.0]}'); return ''
        return super().__call__(probe, *a, timeout=timeout)


class MatrixWarm(unittest.TestCase):
    """`dskit probe matrix TAG --keep` leaves s0 up; `--warm` runs the rows on that game: no launch, no stop, no ending."""
    setUp, tearDown, holders = WarmProbes.setUp, WarmProbes.tearDown, WarmProbes.holders

    def matrix(self, argv):
        import probe_matrix as pm
        rows = self.root / 'rows.json'
        rows.write_text(json.dumps([dict(id='r1', setup=['spawn titan 1 {x} {y} hold'], wait_s=0,
                                         asserts=[dict(read='spawned', expect=dict(line='^SPAWNREG', op='count>=', value=1))], cleanup=[])]))
        self.game.__class__ = MatrixGame
        with patch.object(pm, 'LAB', self.lab), patch.object(pm, 'JOBS', self.root / 'no-jobs'), \
                patch.dict(os.environ, MATRIX_CMD_VIA_DS='1', MATRIX_FILE=str(rows), MATRIX_RESET_S='5', MATRIX_READ_S='2', MATRIX_GRACE_S='1'):
            probe = pm.MatrixProbe('matrix', pm.__doc__, pm.STEPS, 'ep3-28h', pm.config, reset=['despawn all'], warm=pm.PROBE.warm_ok)
            code = probe.main(argv)
        return code, pm

    def test_keep_then_warm_runs_the_rows_on_the_kept_game(self):
        code, pm = self.matrix(['k1', '--keep', '--idle', '5'])
        self.assertEqual(code, 0)
        session = warm.load(self.places.session); self.children.append(session['holder_pid'])
        self.assertEqual(session['status'], 'up')
        self.game.calls.clear(); self.subprocess_calls.clear()
        code, pm = self.matrix(['w1', '--warm'])
        self.assertEqual(code, 0)
        verbs = [c[1:] for c in self.game.calls]
        self.assertTrue(all(c[0] == 'k1-matrix' for c in self.game.calls), self.game.calls)   # every command to the kept game
        self.assertNotIn(('launch',), verbs); self.assertNotIn(('stop',), verbs); self.assertEqual(self.subprocess_calls, [])
        self.assertIn(('cmd', 'puppet.cargo', 'spawn', 'titan', '1', '1145', '295', 'hold'), verbs)
        self.assertLess(verbs.index(('cmd', 'puppet.cargo', 'despawn', 'all')), verbs.index(('cmd', 'puppet.cargo', 'mreset', '5')))
        table = json.loads((self.ev / 'matrix-w1.json').read_text())
        self.assertEqual([(r['verdict'], r.get('anchor')) for r in table['rows']], [('PASS', 'kept (0.5 m)')])   # no goto: he is at the anchor
        self.assertEqual(json.loads((self.ev / 'probe-w1-matrix.json').read_text())['warm']['launch_tag'], 'k1-matrix')

    def test_mutant_matrix_without_a_warm_mode_is_caught(self):
        import probe_matrix as pm
        def body():
            with patch.object(pm.PROBE, 'warm_ok', False): self.test_keep_then_warm_runs_the_rows_on_the_kept_game()
        expect_mutant_caught(self, body)


if __name__ == '__main__':
    unittest.main()
