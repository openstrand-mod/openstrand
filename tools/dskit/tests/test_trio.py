"""Game-free checks of the three-copy kit (kit/trio.py and the generalisations under it): s0 host + s1 + s2 in group play.
No game, no Windows, no copies folder: fake copies and a fake Live in temp folders. Covered: the two-copy defaults are unchanged
(pairs, SHOWN, accounts, ds.py's peer, deploy scripts), the three configs (player ids 201..203, distinct mod slots, one account
each), the ep1 fallback of a copy without its own snapshot, deploy to stale copies only, `up` (the lock, a refused running
copy, a refused reused tag, the failed-setup ending), `down` (only recorded identities are stopped, the configs are always put
back, crash records are read, the tag is spent), status and snapshot (stable copy, an existing name, a copy that keeps changing).
Mutants (each must be caught by the check it targets): a tag check that allows reuse, an ending that stops an unrecorded game,
a down that leaves the configs when the standard ending fails, a snapshot that skips the stability check, a deploy that does not
look at running copies, a fallback that never finds s0's ep1 set."""
# The kit reads its settings once, at import: give it a throw-away config (state in a temp folder) before anything imports it.
import atexit, json as _json, os as _os, shutil as _shutil, tempfile as _tempfile
_CFG = _tempfile.mkdtemp(prefix='dskit-test-'); atexit.register(_shutil.rmtree, _CFG, True)
with open(_os.path.join(_CFG, 'dskit.json'), 'w') as _f: _json.dump(dict(state=_os.path.join(_CFG, 'state')), _f)
for _k in ('DSKIT_STATE', 'DSKIT_SESSION', 'DSKIT_LIVE_LOCK'): _os.environ.pop(_k, None)
_os.environ['DSKIT_CONFIG'] = _os.path.join(_CFG, 'dskit.json')
import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
import types
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest import mock

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import feature_smoke as smoke
import group_live
import savebase
import trio
import warm


def expect_mutant_caught(test, body):
    with test.assertRaises(AssertionError):
        body()


def write(path, data=b'x'):
    path = Path(path); path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data if isinstance(data, bytes) else data.encode()); return path


ORIGINALS = [json.dumps(dict(role='host' if s == 0 else 'client', peer='127.0.0.1', slot=s, peer_slot=1 - s if s < 2 else 3, session=7,
                             provider='game', nickname=f'porter{s}')) for s in range(3)]


class Folders(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp()); self.addCleanup(shutil.rmtree, self.tmp, True)
        self.state, self.lab, self.ev = self.tmp / 'state', self.tmp / 'lab', self.tmp / 'ev'
        self.ev.mkdir()
        for s in range(3):
            write(self.lab / f's{s}/redirect-data/mod/mod.json', ORIGINALS[s])
            write(self.lab / f's{s}/redirect-data/mod/mod.dll', b'mod-old')
            write(self.lab / f's{s}/d3dcompiler_47.dll', b'proxy-old')
        self.places = trio.Places(self.state)
        self.env = dict(DSKIT_SESSION='me', DSKIT_STATE=str(self.state))


# ---------------------------------------------------------------------------------------------------- the two-copy defaults
class Defaults(unittest.TestCase):
    def test_a_pair_is_what_it_was(self):
        self.assertEqual(smoke.Runtime.slots, (0, 1)); self.assertEqual(group_live.Live.slots, (0, 1))
        self.assertEqual(group_live.shown_pattern(2), group_live.SHOWN)
        self.assertEqual(group_live.shown_pattern(3), 'OTHERS near 2 connected 2 bodies made 2 shown 2')
        rt = smoke.Runtime.__new__(smoke.Runtime)
        self.assertEqual(rt.peer_env(0), {}); self.assertEqual(rt.peer_env(1), {})   # ds.py pairs slot ^ 1 by itself
        rt.slots = (0, 1, 2)
        self.assertEqual(rt.peer_env(1), {'DS_PEERS': '0,2'}); self.assertEqual(rt.others(2), [0, 1])

    def test_the_group_accounts_of_a_pair_are_still_two(self):
        live = group_live.Live.__new__(group_live.Live)
        self.assertEqual(group_live.ALL_ACCOUNTS[:len(live.slots)], group_live.ACCOUNTS)   # the smokes' own two, as they were
        self.assertEqual(len(group_live.NAMES), 2); self.assertEqual(len(group_live.ACCOUNTS), 2)
        self.assertEqual(len(set(group_live.ALL_ACCOUNTS)), 3); self.assertEqual(len(set(group_live.ALL_NAMES)), 3)

    def test_ds_py_and_the_deploy_scripts_take_their_copies_from_the_environment_with_the_pair_as_default(self):
        ds = (KIT / 'ds.py').read_text()
        self.assertIn("os.environ['DS_PEERS']", ds); self.assertIn("LAB / f's{slot ^ 1}'", ds); self.assertIn('inst, peers,', ds)
        for name in ('deploy-mod.py', 'deploy-proxy.py'):
            self.assertIn("os.environ.get('DS_SLOTS','0,1')", (KIT / name).read_text())
        self.assertIn("os.environ.get('DS_SLOTS','0,1')", (KIT / 'savebase.py').read_text())

    def test_the_three_configs_are_group_play_with_player_ids_201_to_203_and_distinct_slots_and_accounts(self):
        live = group_live.Live.__new__(group_live.Live)
        live.slots, live.port, live.relay, live.key = (0, 1, 2), 47947, 47948, 'triot1'
        live.tokens = ['n0', 'n1', 'n2']; live.runtime = smoke.Runtime.__new__(smoke.Runtime)
        cs = [live.standard_config(ORIGINALS[s], s, 7) for s in range(3)]
        self.assertEqual([c['player_id'] for c in cs], [201, 202, 203])
        self.assertEqual([c['slot'] for c in cs], [0, 1, 2]); self.assertEqual(len({c['slot'] for c in cs}), 3)
        self.assertEqual([c['nickname'] for c in cs], list(group_live.ALL_NAMES))
        self.assertEqual(len({c['online_server'] for c in cs}), 3)
        self.assertEqual([c['strand_token'] for c in cs], ['n0', 'n1', 'n2'])
        for c in cs:
            self.assertEqual((c['relay_mode'], c['relay'], c['relay_key'], c['virtual_pad']), ('broadcast', '127.0.0.1:47948', 'triot1', True))
            for gone in ('peer', 'role', 'peer_slot'):
                self.assertNotIn(gone, c)            # group play: no pair partner (an s2 file said peer_slot 3)

    def test_a_third_copy_launches_with_the_other_two_as_peers_and_a_pair_unchanged(self):
        seen = []
        with mock.patch.object(smoke.subprocess, 'run', side_effect=lambda cmd, **kw: (seen.append((cmd, kw.get('env'))), SimpleNamespace(returncode=0, stdout='ok', stderr=''))[1]):
            rt = smoke.Runtime.__new__(smoke.Runtime); rt.warm, rt.relaunching, rt.active, rt.started = None, False, {}, []
            rt.tools, rt.cwd, rt.ev = KIT, '.', Path('/nonexistent'); rt.slots = (0, 1, 2)
            rt.ds(2, 'x1', 'launch'); self.assertEqual(seen[-1][1]['DS_PEERS'], '0,1')
            rt.slots = (0, 1); rt.ds(1, 'x1', 'wait', 'a', '1'); self.assertNotIn('DS_PEERS', {k for k in seen[-1][1] if k == 'DS_PEERS'})


# ---------------------------------------------------------------------------------------------------- savebase
class Ep1(unittest.TestCase):
    def setUp(self):
        self.base = tempfile.mkdtemp(); self.addCleanup(shutil.rmtree, self.base, True)

    def test_a_copy_without_its_own_snapshot_takes_s0s(self):
        for s in ('s0', 's1'):
            os.makedirs(f'{self.base}/{s}-ep1')
        self.assertEqual(savebase.ep1_source('s1', self.base), f'{self.base}/s1-ep1')
        self.assertEqual(savebase.ep1_source('s2', self.base), f'{self.base}/s0-ep1')
        os.makedirs(f'{self.base}/s2-ep1')
        self.assertEqual(savebase.ep1_source('s2', self.base), f'{self.base}/s2-ep1')   # its own, once it has one

    def test_mutant_a_fallback_that_never_finds_s0s_set(self):
        os.makedirs(f'{self.base}/s0-ep1')
        def check():
            with mock.patch.object(savebase, 'ep1_source', lambda slot, base=None: f'{base}/{slot}-ep1'):
                self.assertEqual(savebase.ep1_source('s2', self.base), f'{self.base}/s0-ep1')
        expect_mutant_caught(self, check)

    def test_switching_a_copy_that_never_saved_makes_its_account_folder_and_restores_from_s0s_set(self):
        lab = Path(self.base) / 'lab'; base = Path(self.base) / 'bases'
        write(base / 's0-ep1/autosave0/checkpoint.dat', b'one')
        (lab / 's2/redirect-data/local/kojimaproductions/deathstrandingdc').mkdir(parents=True)
        with mock.patch.object(savebase, 'LAB', str(lab)), mock.patch.object(savebase, 'BASE', str(base)), \
                mock.patch.object(savebase, 'ACCT', '123'), mock.patch.object(savebase, 'running', lambda: False):
            with mock.patch('builtins.print'):
                savebase.switch('s2', 'ep1')
            got = lab / 's2/redirect-data/local/kojimaproductions/deathstrandingdc/123/autosave0/checkpoint.dat'
            self.assertEqual(got.read_bytes(), b'one')


# ---------------------------------------------------------------------------------------------------- tags and configs
class Tags(Folders):
    def test_a_fresh_tag_passes_and_a_bad_one_does_not(self):
        self.assertIsNone(trio.tag_problem('t1', self.ev, self.places))
        self.assertIn('letters', trio.tag_problem('bad tag', self.ev, self.places))
        self.assertIn('letters', trio.tag_problem('', self.ev, self.places))

    def test_a_used_tag_is_refused_from_its_run_files_and_from_its_archived_session(self):
        for name in ('run-t1a.json', 'run-t2a-s2.json', 'run-t3.json'):
            write(self.ev / name, '{}')
        for tag in ('t1', 't2', 't3'):
            self.assertIn('used before', trio.tag_problem(tag, self.ev, self.places), tag)
        self.assertIsNone(trio.tag_problem('t', self.ev, self.places))      # t is not t1
        self.assertIsNone(trio.tag_problem('t10', self.ev, self.places))
        write(self.places.archived('t9'), '{}')
        self.assertIn('used before', trio.tag_problem('t9', self.ev, self.places))

    def test_mutant_a_tag_check_that_allows_reuse(self):
        write(self.ev / 'run-t1a.json', '{}')
        def check():
            with mock.patch.object(trio, 'tag_problem', lambda *a, **k: None):
                self.assertIn('used before', trio.tag_problem('t1', self.ev, self.places) or '')
        expect_mutant_caught(self, check)

    def test_clean_configs_keeps_the_first_and_puts_back_a_left_over_change(self):
        notes = trio.clean_configs(self.state, self.lab, (0, 1, 2), self.ev)
        self.assertEqual(len(notes), 3)
        for s in range(3):
            self.assertEqual((self.state / f'slot-config/s{s}-mod.json').read_text(), ORIGINALS[s])
        trio.config_path(self.lab, 2).write_text('{"slot": 9}')
        notes = trio.clean_configs(self.state, self.lab, (0, 1, 2), self.ev)
        self.assertEqual(len(notes), 1); self.assertIn('s2', notes[0])
        self.assertEqual(trio.config_path(self.lab, 2).read_text(), ORIGINALS[2])
        self.assertEqual([p.read_text() for p in self.ev.glob('left-over-s2-mod-*.json')], ['{"slot": 9}'])

    def test_restore_configs_puts_back_only_what_differs(self):
        mods = [trio.config_path(self.lab, s) for s in range(3)]
        mods[1].write_text('changed'); mods[2].unlink()
        self.assertEqual(trio.restore_configs(mods, ORIGINALS), [1, 2])
        self.assertEqual([m.read_text() for m in mods], ORIGINALS)
        self.assertEqual(trio.restore_configs(mods, ORIGINALS), [])


# ---------------------------------------------------------------------------------------------------- deploy
class Deploy(Folders):
    def setUp(self):
        super().setUp()
        self.w = self.tmp / 'checkout'
        write(self.w / 'mod/build/mod.dll', b'mod-new'); write(self.w / 'redirect/build/d3dcompiler_47.dll', b'proxy-new')
        self.calls, self.lines = [], []
        self.run = lambda cmd, env: (self.calls.append((cmd[2:], env.get('DS_SLOTS'))), 0)[1]

    def go(self, count=0, run=None):
        return trio.deploy('d1', self.w, lab=self.lab, lab_count=lambda: count, run=run or self.run, environ={}, say=self.lines.append)

    def test_stale_copies_get_the_mod_and_a_changed_proxy_with_fresh_probes_for_s0_s1_s2(self):
        self.assertEqual(self.go(), 0)
        names = [c[0][0] for c in self.calls]
        self.assertEqual(names, ['deploy-proxy.py', 'slot-probes.py', 'slot-probes.py', 'slot-probes.py', 'deploy-mod.py'])
        self.assertEqual([c[1] for c in self.calls if c[0][0] == 'deploy-proxy.py'], ['0,1,2'])
        self.assertEqual([c[0][1] for c in self.calls if c[0][0] == 'slot-probes.py'], ['0', '1', '2'])
        self.assertEqual([c[1] for c in self.calls if c[0][0] == 'deploy-mod.py'], ['0,1,2'])
        self.assertIn('d1-', self.calls[0][0][1])

    def prove(self, slot, proxy=b'proxy-new', ok=True):
        for name in ('.ds-probe.json', '.ds-net-probe.json'):
            (self.lab / f's{slot}' / name).write_text(json.dumps({'ok': ok, 'proxy_sha256': hashlib.sha256(proxy).hexdigest()}))

    def test_a_proxy_in_place_without_its_own_proof_is_probed_again(self):
        for s in (0, 1, 2):
            (self.lab / f's{s}/d3dcompiler_47.dll').write_bytes(b'proxy-new')
            (self.lab / f's{s}/redirect-data/mod/mod.dll').write_bytes(b'mod-new')
        self.prove(0); self.prove(1, ok=False); self.prove(2, proxy=b'proxy-old')   # s2: the probe failed after the upgrade
        self.go()
        self.assertEqual([c[0][:2] for c in self.calls], [['slot-probes.py', '1'], ['slot-probes.py', '2']])
        with self.assertRaises(RuntimeError):
            self.go(run=lambda cmd, env: 1)

    def test_only_what_differs_is_deployed_and_nothing_when_all_match(self):
        self.prove(0); self.prove(2)
        for s in (0, 2):
            (self.lab / f's{s}/d3dcompiler_47.dll').write_bytes(b'proxy-new')
            (self.lab / f's{s}/redirect-data/mod/mod.dll').write_bytes(b'mod-new')
        self.go()
        self.assertEqual([(c[0][0], c[1]) for c in self.calls if c[0][0] in ('deploy-proxy.py', 'deploy-mod.py')],
                         [('deploy-proxy.py', '1'), ('deploy-mod.py', '1')])
        self.assertEqual([c[0][1] for c in self.calls if c[0][0] == 'slot-probes.py'], ['1'])
        self.calls.clear(); self.prove(1); (self.lab / 's1/d3dcompiler_47.dll').write_bytes(b'proxy-new'); (self.lab / 's1/redirect-data/mod/mod.dll').write_bytes(b'mod-new')
        self.go(); self.assertEqual(self.calls, [])

    def test_a_running_copy_stops_the_deploy_before_anything_is_touched(self):
        for count in (1, None):
            with self.assertRaises(trio.Refused):
                self.go(count=count)
        self.assertEqual(self.calls, [])

    def test_mutant_a_deploy_that_does_not_look_at_running_copies(self):
        def check():
            with mock.patch.object(trio, 'sha', trio.sha):
                src = Path(trio.__file__).read_text().replace('if running != 0:\n        raise Refused(f"a test copy\'s ds.exe is running ({running}; None: Windows could not be asked): stop the copies first")', 'pass')
                ns = {'__file__': trio.__file__, '__name__': 'trio_mutant'}
                exec(compile(src, 'trio_mutant', 'exec'), ns)
                ns['deploy']('d1', self.w, lab=self.lab, lab_count=lambda: 1, run=self.run, environ={}, say=self.lines.append)
                self.assertEqual(self.calls, [])
        expect_mutant_caught(self, check)

    def test_a_failed_step_is_an_error_and_the_mod_is_not_deployed_after_a_failed_proxy(self):
        with self.assertRaises(RuntimeError):
            self.go(run=lambda cmd, env: (self.calls.append(cmd[2]), 1)[1])
        self.assertEqual(self.calls, ['deploy-proxy.py'])

    def test_a_missing_build_is_refused(self):
        (self.w / 'mod/build/mod.dll').unlink()
        with self.assertRaises(trio.Refused):
            self.go()


# ---------------------------------------------------------------------------------------------------- up
class FakeLive:
    def __init__(self, test, fail=None):
        self.test = test
        self.report, self.ok, self.mod, self.run = {}, True, Path('/m'), Path('/r')
        self.port, self.relay, self.key, self.ids, self.tokens = trio.PORT, trio.PORT + 1, 'triot1', ['A', 'B', 'C'], ['t0', 't1', 't2']
        self.slots, self.tag, self.originals = (0, 1, 2), 't1a', list(ORIGINALS)
        self.mods = [trio.config_path(test.lab, s) for s in range(3)]
        self.runtime = SimpleNamespace(active={0: 't1a', 1: 't1a', 2: 't1a'}, started=[(2, 't1a'), (1, 't1a'), (0, 't1a')], ending={},
                                       notes=str(test.tmp / 'notes'), cleanup=lambda mods, originals, check: test.ended.append(list(originals)))
        self.fail = fail

    def check(self, name, value): self.report[name] = bool(value)
    def pictures(self, name): return {}

    def setup(self, configure, server_args, baseline=(), **kw):
        configs = [dict() for _ in range(3)]
        for s in range(3):
            configure(configs[s], s)
        self.test.setup = dict(server_args=server_args, baseline=baseline, configs=configs, lock_busy=flock_busy(self.test.places.live_lock))
        if self.fail:
            raise RuntimeError(self.fail)
        self.report['both_shown'] = True


def flock_busy(path):
    return subprocess.run(['bash', '-c', f'exec 9>"{path}"; flock -n 9'], capture_output=True).returncode != 0


class Up(Folders):
    def setUp(self):
        super().setUp()
        self.ended, self.handed, self.setup = [], [], None
        self.args = argparse.Namespace(tag='t1', baseline=None, only=None, config=None, server_args=None, keep_on_fail=False)

    def up(self, count=0, fail=None, **over):
        args = argparse.Namespace(**dict(vars(self.args), **over))
        factory = lambda: FakeLive(self, fail)
        with mock.patch.object(warm, 'hand_over', lambda places, fd, session, env: (self.handed.append(session), warm.save(places.session, session))), \
                mock.patch('builtins.print'):
            return trio.up(args, self.places, self.env, live_factory=factory, lab=self.lab, ev=self.ev, lab_count=lambda: count, mod_state='abc123')

    def test_up_records_the_session_under_the_live_lock_with_the_default_baseline(self):
        self.assertEqual(self.up(), 0)
        self.assertTrue(self.setup['lock_busy'])                      # dskit and warm see BUSY while it works
        self.assertEqual(self.setup['baseline'], ['ep3-28h'])
        s = self.handed[0]
        self.assertEqual((s['kind'], s['status'], s['owner'], s['slots'], s['mod_commit']), ('trio', 'up', 'me', [0, 1, 2], 'abc123'))
        self.assertEqual(s['started'], [[2, 't1a'], [1, 't1a'], [0, 't1a']])
        self.assertEqual(s['originals'], ORIGINALS)
        self.assertEqual(trio.config_path(self.lab, 1).read_text(), ORIGINALS[1])
        self.assertIn('trio session t1', warm.holder_text(s))

    def test_baseline_only_and_config_reach_all_three_copies(self):
        self.up(baseline='story-x', only='autosave3', config='{"debug_menu": true}', server_args='--foo 1')
        self.assertEqual(self.setup['baseline'], ['story-x', '--only', 'autosave3'])
        self.assertEqual(self.setup['configs'], [{'debug_menu': True}] * 3); self.assertEqual(self.setup['server_args'], ['--foo', '1'])
        with self.assertRaises(trio.Refused): self.up(tag='t2', only='autosave3')
        with self.assertRaises(trio.Refused): self.up(tag='t2', config='[1]')

    def test_a_running_copy_refuses_before_anything_is_made(self):
        made = []
        with self.assertRaises(trio.Refused):
            with mock.patch('builtins.print'):
                trio.up(self.args, self.places, self.env, live_factory=lambda: made.append(1), lab=self.lab, ev=self.ev, lab_count=lambda: 1)
        self.assertEqual(made, []); self.assertFalse(flock_busy(self.places.live_lock))        # nothing left held

    def test_a_busy_live_lock_is_busy_not_waited_for(self):
        fd = warm.lock(self.places.live_lock, self.places.live_holder)
        try:
            with self.assertRaises(warm.Busy):
                self.up()
        finally:
            os.close(fd)
        self.assertEqual(self.handed, [])

    def test_a_reused_tag_and_a_second_session_are_refused(self):
        write(self.ev / 'run-t1a.json', '{}')
        with self.assertRaises(trio.Refused): self.up()
        (self.ev / 'run-t1a.json').unlink()
        self.up()
        with self.assertRaises(trio.Refused): self.up(tag='t2')    # a session is up: down first

    def test_a_failed_setup_ends_everything_and_puts_the_configs_back(self):
        with self.assertRaises(SystemExit) as e:
            self.up(fail='in_world_s2')
        self.assertEqual(e.exception.code, 1)
        self.assertEqual(self.ended, [ORIGINALS]); self.assertEqual(self.handed, [])
        self.assertFalse(flock_busy(self.places.live_lock)); self.assertFalse(self.places.session.exists())

    def test_keep_on_fail_leaves_a_broken_session_for_down(self):
        with self.assertRaises(SystemExit):
            self.up(fail='both_shown', keep_on_fail=True)
        self.assertEqual(self.handed[0]['status'], 'broken'); self.assertEqual(self.ended, [])


# ---------------------------------------------------------------------------------------------------- down
def real_ending(test, session, extra_started=()):
    """The real ending_runtime with a fake kitenv; the standard ending's subprocesses recorded, not run."""
    fake = types.SimpleNamespace(N=session['notes'], DS=str(test.tmp), W=str(test.tmp))
    with mock.patch.dict(sys.modules, {'kitenv': fake}):
        runtime = trio.ending_runtime(session)
    runtime.lab = test.lab
    runtime.started += [tuple(x) for x in extra_started]
    return runtime


class Down(Folders):
    def setUp(self):
        super().setUp()
        self.notes = str(self.tmp / 'notes')
        Path(self.notes + '-live').mkdir()
        self.ev = Path(self.notes + '-live')
        for s in range(3):
            write(self.ev / (f'run-t1a.json' if s == 0 else f'run-t1a-s{s}.json'), json.dumps(dict(pid=100 + s, created=5 + s)))
        write(self.ev / 'run-stray.json', json.dumps(dict(pid=999, created=9)))          # a game this session never launched
        self.session = dict(version=1, kind='trio', status='up', tag='t1', owner='me', notes=self.notes, mod=str(self.tmp), run=str(self.tmp / 'run'),
                            slots=[0, 1, 2], originals=ORIGINALS, started=[[2, 't1a'], [1, 't1a'], [0, 't1a']], active={'0': 't1a', '1': 't1a', '2': 't1a'},
                            created=1.0, last_used=1.0, idle_seconds=1, smokes=[])
        warm.save(self.places.session, self.session)
        self.cmds = []
        for s in range(3):
            trio.config_path(self.lab, s).write_text('{"left": "over"}')       # the run changed every config

    def fake_run(self, cmd, **kw):
        self.cmds.append([str(c) for c in cmd])
        return SimpleNamespace(returncode=0, stdout=json.dumps({'changes': []}), stderr='')

    def go(self, factory=None, env=None):
        with mock.patch.object(smoke.subprocess, 'run', self.fake_run), \
                mock.patch.object(smoke.subprocess, 'check_output', lambda *a, **k: 'C:\\run\\openstrand-server.exe\n'), \
                mock.patch.object(smoke.Runtime, 'no_faults', lambda self, slot, launches: True), \
                mock.patch('builtins.print'):
            return trio.down(self.places, env or self.env, runtime_factory=factory or (lambda s: real_ending(self, s)), lab=self.lab, ev=self.ev)

    def stops(self):
        # The grouped ending asks for the identity-checked stop only; the copies are verified once afterwards.
        return [c for c in self.cmds if len(c) > 6 and c[5] == 'stop']

    def test_only_the_recorded_games_are_stopped_and_the_server_by_its_path(self):
        self.assertEqual(self.go(), 0)
        stops = self.stops()
        self.assertEqual(sorted((c[3], c[4]) for c in stops), [('0', 't1a'), ('1', 't1a'), ('2', 't1a')])
        self.assertTrue(all(c[-1] == '--defer-verification' for c in stops), stops)
        self.assertFalse(any('stray' in ' '.join(c) for c in self.cmds))
        ps = [c for c in self.cmds if c[0] == 'powershell.exe']
        self.assertEqual(len(ps), 1); self.assertIn("$_.Path -eq 'C:\\run\\openstrand-server.exe'", ps[0][-1])   # exact image path, no name-wide kill

    def test_mutant_an_ending_that_stops_an_unrecorded_game_is_caught(self):
        def check():
            self.cmds.clear()
            def reckless(session):
                return real_ending(self, session, extra_started=[[0, 'stray']])    # something this session never launched
            self.go(factory=reckless)
            self.assertFalse(any('stray' in ' '.join(c) for c in self.cmds))
        expect_mutant_caught(self, check)

    def test_the_configs_and_ep1_baselines_are_restored_for_all_three_copies_and_each_is_verified_against_the_other_two(self):
        self.assertEqual(self.go(), 0)
        for s in range(3):
            self.assertEqual(trio.config_path(self.lab, s).read_text(), ORIGINALS[s])
        ep1 = [c for c in self.cmds if c[-1] == 'ep1']; self.assertEqual(sorted(c[-2] for c in ep1), ['s0', 's1', 's2'])
        verifies = [cmd for cmd in self.cmds if '--verify-group' in cmd]
        self.assertEqual(len(verifies), 1)
        group = verifies[0]
        instances = [group[i + 1] for i, arg in enumerate(group) if arg == '--verify-group']
        self.assertEqual(sorted(instances), [str(self.lab / f's{s}') for s in range(3)])
        self.assertLess(self.cmds.index(group), min(self.cmds.index(cmd) for cmd in ep1))

    def test_the_configs_come_back_even_when_the_standard_ending_fails_or_cannot_be_made(self):
        def boom(session):
            raise RuntimeError('cannot ask Windows')
        with mock.patch.object(smoke.subprocess, 'run', self.fake_run):
            self.assertEqual(self.go(factory=boom), 1)
        for s in range(3):
            self.assertEqual(trio.config_path(self.lab, s).read_text(), ORIGINALS[s])
        report = json.loads((self.ev / 'trio-t1-down.json').read_text())
        self.assertIn('cannot ask Windows', report['ending_error']); self.assertFalse(report['pass_'])

        class Failing:
            started, ending = [], {}
            def cleanup(self, mods, originals, check): raise OSError('disk')
        self.session['tag'] = 't2'; warm.save(self.places.session, self.session)
        for s in range(3): trio.config_path(self.lab, s).write_text('{"left": "over"}')
        self.assertEqual(self.go(factory=lambda s: Failing()), 1)
        for s in range(3):
            self.assertEqual(trio.config_path(self.lab, s).read_text(), ORIGINALS[s])

    def test_mutant_a_down_that_leaves_the_configs_when_the_ending_fails(self):
        def check():
            class Failing:
                started, ending = [], {}
                def cleanup(self, mods, originals, check): raise OSError('disk')
            with mock.patch.object(trio, 'restore_configs', lambda mods, originals: []):
                self.go(factory=lambda s: Failing())
            for s in range(3):
                self.assertEqual(trio.config_path(self.lab, s).read_text(), ORIGINALS[s])
        expect_mutant_caught(self, check)

    def test_crash_records_are_reported_per_launch(self):
        def crash(slot, pid, created, text):
            write(self.lab / f's{slot}/redirect-data/crash-{pid}-{created:016x}.log', ('\ufeff' + text).encode('utf-16-le'))
        crash(0, 100, 5, 'start\nCRASH access violation at 0x1\n')
        crash(1, 101, 6, 'start\nall quiet\n')
        report = trio.crash_records(self.session, self.ev, self.lab)
        self.assertEqual((report['s0'][0]['state'], report['s1'][0]['state'], report['s2'][0]['state']), ('CRASH', 'clean', 'missing'))
        self.assertIn('access violation', report['s0'][0]['lines'][0])
        self.go()
        printed = json.loads((self.ev / 'trio-t1-down.json').read_text())
        self.assertEqual(printed['crash_records']['s0'][0]['state'], 'CRASH')

    def test_down_archives_the_session_so_its_tag_is_spent_and_frees_the_lock(self):
        self.assertEqual(self.go(), 0)
        self.assertFalse(self.places.session.exists()); self.assertEqual(warm.load(self.places.archived('t1'))['status'], 'down')
        self.assertIn('used before', trio.tag_problem('t1', self.ev, self.places))
        self.assertFalse(flock_busy(self.places.live_lock))

    def test_another_run_names_session_is_not_ended(self):
        with self.assertRaises(trio.Refused):
            self.go(env=dict(self.env, DSKIT_SESSION='someone-else'))
        self.assertEqual(self.cmds, []); self.assertTrue(self.places.session.exists())
        os.remove(self.places.session)
        with self.assertRaises(trio.Refused): self.go()

    def test_status_names_each_recorded_game_and_the_copies_state(self):
        lines = []
        for slot in range(3): write(self.state / f'slot-config/s{slot}-mod.json', ORIGINALS[slot])
        trio.status(self.places, self.env, lab=self.lab, ev=self.ev, alive=lambda pid: pid != 101, say=lines.append)
        text = '\n'.join(lines)
        self.assertIn('t1 up', text); self.assertIn('pid 100', text); self.assertRegex(text, r's1 +t1a pid 101.* NOT running')
        self.assertIn('player 203', text); self.assertIn('CHANGED', text)
        lines.clear(); self.places.session.unlink()
        trio.status(self.places, self.env, lab=self.lab, ev=self.ev, alive=lambda pid: True, say=lines.append)
        self.assertEqual(lines[0].split()[:2], ['trio', 'none'])


# ---------------------------------------------------------------------------------------------------- snapshot
class Snapshot(Folders):
    def setUp(self):
        super().setUp()
        self.base = self.tmp / 'bases'; self.base.mkdir()
        self.acct = self.tmp / 'acct'
        write(self.acct / 'autosave0/checkpoint.dat', b'a' * 10); write(self.acct / 'manualsave1/checkpoint.dat', b'b' * 20)
        write(self.acct / 'manualsave1/extra.bin', b'c'); write(self.acct / 'profile/keep.dat', b'not a checkpoint')

    def take(self, name='ch1', **kw):
        with mock.patch('builtins.print'):
            return trio.snapshot(name, slot=2, note=kw.pop('note', 'after chapter 1'), base=self.base, acct_dir=self.acct, mod=None,
                                 tmp_root=self.tmp / 'tmp', sleep=lambda s: None, **kw)

    def test_the_checkpoint_folders_are_copied_with_a_source_note(self):
        self.take()
        out = self.base / 'story-ch1'
        self.assertEqual(sorted(p.name for p in out.iterdir()), ['SOURCE.txt', 'autosave0', 'manualsave1'])   # not profile/
        self.assertEqual((out / 'manualsave1/checkpoint.dat').read_bytes(), b'b' * 20)
        src = (out / 'SOURCE.txt').read_text()
        for needle in ('note: after chapter 1', 'slot: s2', 'mod commit:', 'taken: 20', 'checkpoints: autosave0, manualsave1', 'digest:'):
            self.assertIn(needle, src)
        self.assertEqual(list((self.tmp / 'tmp').iterdir()), [])             # the temp folder is gone
        self.assertEqual(savebase.digest(str(out)), re.search(r'digest: (\w+)', src).group(1))

    def test_the_servers_world_is_kept_and_seeds_the_next_up(self):
        world = self.tmp / 'run/world.json'; write(world, b'{"cases":[1]}')
        self.take(world=world)
        out = self.base / 'story-ch1'
        self.assertEqual((out / 'server-world.json').read_bytes(), b'{"cases":[1]}')
        self.assertIn('server world: server-world.json', (out / 'SOURCE.txt').read_text())
        args = trio.parser().parse_args(['up', 't1', '--baseline', 'story-ch1'])
        self.assertEqual(trio.world_seed(args, base=self.base), out / 'server-world.json')
        args = trio.parser().parse_args(['up', 't1', '--baseline', 'story-ch1', '--world', str(world)])
        self.assertEqual(trio.world_seed(args, base=self.base), world)                    # --world wins
        self.assertIsNone(trio.world_seed(trio.parser().parse_args(['up', 't1']), base=self.base))   # no baseline: fresh
        with self.assertRaises(trio.Refused):
            trio.world_seed(trio.parser().parse_args(['up', 't1', '--world', str(self.tmp / 'none.json')]), base=self.base)

    def test_a_snapshot_without_a_running_server_has_no_world(self):
        self.take(world=self.tmp / 'gone/world.json')
        self.assertFalse((self.base / 'story-ch1/server-world.json').exists())

    def test_an_existing_name_is_never_overwritten(self):
        self.take()
        with self.assertRaises(trio.Refused):
            self.take(note='again')
        self.assertIn('after chapter 1', (self.base / 'story-ch1/SOURCE.txt').read_text())

    def test_a_save_that_is_being_written_is_copied_again_until_the_sizes_hold(self):
        real, grew = shutil.copytree, []
        def growing(src, dst, *a, **k):
            r = real(src, dst, *a, **k)
            if not grew:
                grew.append(1); (Path(src) / 'checkpoint.dat').write_bytes(b'a' * 99)     # the game wrote during the first copy
            return r
        with mock.patch.object(trio.shutil, 'copytree', growing):
            self.take()
        self.assertEqual(len(grew), 1)
        self.assertEqual(len((self.base / 'story-ch1/autosave0/checkpoint.dat').read_bytes()), 99)

    def test_a_save_that_never_settles_is_refused_not_kept_half_written(self):
        real, n = shutil.copytree, [0]
        def always_growing(src, dst, *a, **k):
            r = real(src, dst, *a, **k); n[0] += 1
            with open(Path(src) / 'checkpoint.dat', 'ab') as f: f.write(b'z' * n[0])
            return r
        with mock.patch.object(trio.shutil, 'copytree', always_growing):
            with self.assertRaises(trio.Refused):
                self.take(tries=3)
        self.assertFalse((self.base / 'story-ch1').exists()); self.assertEqual(list((self.tmp / 'tmp').iterdir()), [])

    def test_mutant_a_snapshot_that_skips_the_stability_check(self):
        def check():
            real = shutil.copytree
            def always_growing(src, dst, *a, **k):
                r = real(src, dst, *a, **k)
                with open(Path(src) / 'checkpoint.dat', 'ab') as f: f.write(b'z')
                return r
            with mock.patch.object(trio.shutil, 'copytree', always_growing), mock.patch.object(trio, 'tree_sizes', lambda root: {}):
                with self.assertRaises(trio.Refused):   # what the real check does with a save that never settles
                    self.take(tries=3)
        expect_mutant_caught(self, check)

    def test_a_copy_without_checkpoints_or_a_bad_name_is_refused(self):
        shutil.rmtree(self.acct / 'autosave0'); shutil.rmtree(self.acct / 'manualsave1')
        with self.assertRaises(trio.Refused): self.take()
        with self.assertRaises(trio.Refused): self.take(name='../x')


# ---------------------------------------------------------------------------------------------------- dskit and docs
class Registered(unittest.TestCase):
    def test_dskit_routes_trio_and_the_help_names_it(self):
        text = (KIT / 'dskit').read_text()
        self.assertIn('  trio) case', text)
        self.assertRegex(text, r'deploy\) baseline;.*\n\s+locked python3 -B "\$T/trio.py" deploy')   # the deploy runs under the live lock
        self.assertRegex(text, r'up\) baseline; python3 -B "\$T/trio.py" "\$@"')                      # up takes the lock itself, as warm up
        help_ = subprocess.run(['bash', str(KIT / 'dskit'), '--help'], capture_output=True, text=True).stdout
        self.assertIn('dskit trio deploy TAG | up TAG', help_)

    def test_the_readme_has_its_section(self):
        self.assertIn('## Three copies', ''.join(p.read_text() for p in [KIT.parent / 'README.md', *sorted((KIT.parent / 'docs').glob('*.md'))]))

    def test_the_parser_takes_the_documented_commands(self):
        p = trio.parser()
        a = p.parse_args(['up', 'x1', '--baseline', 'story-a', '--only', 'autosave2', '--config', '{}'])
        self.assertEqual((a.tag, a.baseline, a.only, a.config), ('x1', 'story-a', 'autosave2', '{}'))
        s = p.parse_args(['snapshot', 'n1', '--slot', '1', '--note', 'hi']); self.assertEqual((s.name, s.slot, s.note), ('n1', 1, 'hi'))
        for cmd in (['deploy', 'd'], ['status'], ['down']):
            p.parse_args(cmd)


if __name__ == '__main__':
    unittest.main()
