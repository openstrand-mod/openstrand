"""Game-free checks of dskit's deploy guard (kit/deployguard.py): a probe that launches s0 runs the mod checkout's build.
Fake slot folders and checkouts (no game, no Windows): the same build runs as is; a stale s0 (mod or proxy) is deployed
first with one line and checked again; DSKIT_PROBE_DEPLOY=refuse gives the exact command and changes nothing; asis runs
what is deployed and says so; a warm probe only warns; uncommitted changes are flagged; the record reaches the probe's
report and the matrix table's head; dskit's probe() calls the guard after the build and before the probe. Mutants: a
guard that compares nothing, one that ignores the proxy, one that skips the check after the deploy, one blind to
uncommitted changes."""
# The kit reads its settings once, at import: give it a throw-away config (state in a temp folder) before anything imports it.
import atexit, json as _json, os as _os, shutil as _shutil, tempfile as _tempfile
_CFG = _tempfile.mkdtemp(prefix='dskit-test-'); atexit.register(_shutil.rmtree, _CFG, True)
with open(_os.path.join(_CFG, 'dskit.json'), 'w') as _f: _json.dump(dict(state=_os.path.join(_CFG, 'state')), _f)
for _k in ('DSKIT_STATE', 'DSKIT_SESSION', 'DSKIT_LIVE_LOCK'): _os.environ.pop(_k, None)
_os.environ['DSKIT_CONFIG'] = _os.path.join(_CFG, 'dskit.json')
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import deployguard as dg
import matrix as mx


def expect_mutant_caught(test, body):
    with test.assertRaises(AssertionError):
        body()


def write(path, data):
    path = Path(path); path.parent.mkdir(parents=True, exist_ok=True); path.write_bytes(data); return path


class Fixture:
    """slots/s0 with a deployed mod.dll and proxy, a checkout with built ones; deploy() copies the build into the slots."""
    def __init__(self, root, mod=b'mod-new', proxy=b'proxy-new', slot_mod=b'mod-new', slot_proxy=b'proxy-new'):
        self.root = Path(root); self.slots = self.root / 'slots'; self.w = self.root / 'checkout'
        write(self.w / 'mod/build/mod.dll', mod); write(self.w / 'redirect/build/d3dcompiler_47.dll', proxy)
        for s in (0, 1):
            write(self.slots / f's{s}/redirect-data/mod/mod.dll', slot_mod); write(self.slots / f's{s}/d3dcompiler_47.dll', slot_proxy)
        self.deploys, self.lines = [], []
        self.deploy_code, self.deploy_copies = 0, True

    def deploy(self, tag, checkout):
        self.deploys.append((tag, str(checkout)))
        if self.deploy_copies:
            for s in (0, 1):
                shutil.copyfile(self.w / 'mod/build/mod.dll', self.slots / f's{s}/redirect-data/mod/mod.dll')
                shutil.copyfile(self.w / 'redirect/build/d3dcompiler_47.dll', self.slots / f's{s}/d3dcompiler_47.dll')
        return self.deploy_code, f'deployed mod {dg.sha16(self.w / "mod/build/mod.dll")} proxy x (build 0 s, proxy+probes 0 s, mod 1 s)'

    def run(self, mode=None, warm=False, git=lambda w: ('abc1234', 0)):
        return dg.guard(self.slots, self.w, 'matrix', 'mx9', warm=warm, mode=mode, deploy=self.deploy, say=self.lines.append, git=git)


class Guard(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(); self.addCleanup(self.tmp.cleanup)

    def test_the_same_build_runs_as_is(self):
        f = Fixture(self.tmp.name)
        code, rec = f.run()
        self.assertEqual((code, rec['action'], f.deploys), (0, 'same', []))
        self.assertEqual(rec['deployed'], rec['built']); self.assertEqual(f.lines, [])

    def check_stale_is_deployed_first(self, f):
        code, rec = f.run()
        self.assertEqual(code, 0, f.lines)
        self.assertEqual(f.deploys, [('mx9-matrix-guard', str(f.w))])
        self.assertEqual(rec['action'], 'deployed')
        self.assertEqual(rec['deployed_after'], rec['built'])
        self.assertNotEqual(rec['deployed'], rec['built'])
        said = [l for l in f.lines if 'deploying' in l]
        self.assertEqual(len(said), 1, f.lines); self.assertIn('dskit deploy mx9-matrix-guard', said[0])

    def test_a_stale_mod_is_deployed_first_with_one_line(self):
        self.check_stale_is_deployed_first(Fixture(self.tmp.name, slot_mod=b'mod-1145'))

    def test_a_stale_proxy_is_deployed_too(self):
        self.check_stale_is_deployed_first(Fixture(self.tmp.name, slot_proxy=b'proxy-old'))

    def test_a_missing_slot_binary_is_stale(self):
        f = Fixture(self.tmp.name); (f.slots / 's0/redirect-data/mod/mod.dll').unlink()
        self.check_stale_is_deployed_first(f)

    def test_refuse_names_the_exact_command_and_changes_nothing(self):
        f = Fixture(self.tmp.name, slot_mod=b'mod-1145')
        code, rec = f.run(mode='refuse')
        self.assertEqual((code, rec['action'], f.deploys), (2, 'refused', []))
        self.assertEqual((f.slots / 's0/redirect-data/mod/mod.dll').read_bytes(), b'mod-1145')
        self.assertIn(f'DS_MOD={f.w} dskit deploy mx9-deploy', f.lines[-1])
        self.assertIn(dg.sha16(f.w / 'mod/build/mod.dll'), f.lines[-1])

    def test_refuse_with_the_same_build_runs(self):
        f = Fixture(self.tmp.name)
        self.assertEqual(f.run(mode='refuse')[0], 0)

    def test_asis_runs_what_is_deployed_and_says_so(self):
        f = Fixture(self.tmp.name, slot_mod=b'mod-1145')
        code, rec = f.run(mode='asis')
        self.assertEqual((code, rec['action'], f.deploys), (0, 'asis', []))
        self.assertTrue(any('asis' in l and 'not the checkout' in l for l in f.lines), f.lines)

    def test_an_unknown_mode_is_refused(self):
        f = Fixture(self.tmp.name, slot_mod=b'mod-1145')
        self.assertEqual(f.run(mode='yes')[0], 2); self.assertEqual(f.deploys, [])

    def test_a_failed_deploy_stops_the_probe(self):
        f = Fixture(self.tmp.name, slot_mod=b'mod-1145'); f.deploy_code = 1
        self.assertEqual(f.run()[0], 1)

    def test_a_deploy_that_left_s0_stale_stops_the_probe(self):
        f = Fixture(self.tmp.name, slot_mod=b'mod-1145'); f.deploy_copies = False
        code, rec = f.run()
        self.assertEqual(code, 1); self.assertIn('still differs', f.lines[-1])

    def test_no_build_is_refused(self):
        f = Fixture(self.tmp.name); (f.w / 'mod/build/mod.dll').unlink()
        code, rec = f.run()
        self.assertEqual((code, f.deploys), (2, [])); self.assertIn('dskit build first', f.lines[-1])

    def test_warm_never_deploys_and_warns_once(self):
        f = Fixture(self.tmp.name, slot_mod=b'mod-1145')
        code, rec = f.run(warm=True)
        self.assertEqual((code, rec['action'], f.deploys), (0, 'warm-differs', []))
        self.assertEqual(len(f.lines), 1); self.assertIn('WARNING', f.lines[0])
        f2 = Fixture(Path(self.tmp.name) / 'b')
        self.assertEqual(f2.run(warm=True)[1]['action'], 'warm-same')

    def dirty_fixture(self, name):
        f = Fixture(Path(self.tmp.name) / name)
        g = lambda *a: subprocess.run(['git', '-C', str(f.w), *a], capture_output=True, text=True, check=True)
        g('init', '-q'); g('add', '.'); g('-c', 'user.name=t', '-c', 'user.email=t@x', 'commit', '-qm', 'one')
        self.assertEqual(dg.git_state(f.w)[1], 0)
        (f.w / 'mod/a.cpp').write_text('new'); (f.w / 'mod/build/mod.dll').write_bytes(b'mod-new')
        g('add', 'mod/build/mod.dll'); (f.w / 'mod/build/mod.dll').write_bytes(b'mod-new2')
        for s in (0, 1): shutil.copyfile(f.w / 'mod/build/mod.dll', f.slots / f's{s}/redirect-data/mod/mod.dll')
        return f

    def check_uncommitted_flagged(self, f):
        code, rec = f.run(git=None)
        self.assertEqual((code, rec['action'], rec['changed']), (0, 'same', 2))
        self.assertTrue(rec['commit'])
        flagged = [l for l in f.lines if 'uncommitted' in l]
        self.assertEqual(len(flagged), 1, f.lines); self.assertIn('2 uncommitted change(s)', flagged[0])

    def test_uncommitted_changes_are_flagged(self):
        self.check_uncommitted_flagged(self.dirty_fixture('d1'))

    def test_no_git_checkout_is_unknown_not_clean(self):
        self.assertEqual(dg.git_state(self.tmp.name), (None, None))

    def test_mutants(self):
        def compares_nothing(a, b): return []
        def ignores_proxy(a, b): return [k for k in ('mod',) if a.get(k) != b.get(k)]
        with mock.patch.object(dg, 'differs', compares_nothing):
            expect_mutant_caught(self, lambda: self.check_stale_is_deployed_first(Fixture(Path(self.tmp.name) / 'm1', slot_mod=b'old')))
        with mock.patch.object(dg, 'differs', ignores_proxy):
            expect_mutant_caught(self, lambda: self.check_stale_is_deployed_first(Fixture(Path(self.tmp.name) / 'm2', slot_proxy=b'old')))
        real = dg.differs
        calls = []
        def no_recheck(a, b):   # the first comparison only: the check after the deploy always passes
            calls.append(1); return real(a, b) if len(calls) == 1 else []
        def stale_after():
            f = Fixture(Path(self.tmp.name) / f'm3{len(calls)}', slot_mod=b'old'); f.deploy_copies = False
            self.assertEqual(f.run()[0], 1)
        with mock.patch.object(dg, 'differs', no_recheck):
            expect_mutant_caught(self, stale_after)
        with mock.patch.object(dg, 'git_state', lambda w: ('abc', 0)):   # blind to uncommitted changes
            expect_mutant_caught(self, lambda: self.check_uncommitted_flagged(self.dirty_fixture('m4')))


class Cli(unittest.TestCase):
    """The real command line with a fake dskit beside it: the deploy is `dskit deploy TAG` under the lock already held."""
    def test_deploy_runs_through_dskit_with_the_lock_and_no_build(self):
        with tempfile.TemporaryDirectory() as d:
            kit = Path(d) / 'kit'; kit.mkdir(); shutil.copy(KIT / 'deployguard.py', kit)
            f = Fixture(Path(d) / 'fx', slot_mod=b'mod-1145')
            (kit / 'dskit').write_text(
                '#!/bin/bash\n'
                '[ "$1" = deploy ] && [ "$DSKIT_LOCKED" = 1 ] && [ "$DSKIT_NO_BUILD" = 1 ] || { echo "bad call $* L=$DSKIT_LOCKED B=$DSKIT_NO_BUILD"; exit 9; }\n'
                f'for s in 0 1; do cp "$DS_MOD/mod/build/mod.dll" {f.slots}/s$s/redirect-data/mod/mod.dll; done\n'
                'echo "deployed mod x proxy y (build 0 s, proxy+probes 0 s, mod 1 s)"\n')
            (kit / 'dskit').chmod(0o755)
            env = {k: v for k, v in os.environ.items() if k != 'DSKIT_PROBE_DEPLOY'}
            r = subprocess.run([sys.executable, '-B', str(kit / 'deployguard.py'), str(f.slots), str(f.w), 'matrix', 'mx1'],
                               capture_output=True, text=True, env=env, timeout=60)
            self.assertEqual(r.returncode, 0, r.stderr)
            rec = json.loads(r.stdout)
            self.assertEqual(rec['action'], 'deployed'); self.assertIn('deployed mod x', rec['deploy_line'])
            self.assertEqual(rec['deployed_after']['mod'], rec['built']['mod'])
            self.assertEqual(len([l for l in r.stderr.splitlines() if 'deploying' in l]), 1, r.stderr)
            r = subprocess.run([sys.executable, '-B', str(kit / 'deployguard.py'), str(f.slots), str(f.w), 'matrix', 'mx2'],
                               capture_output=True, text=True, env=dict(env, DSKIT_PROBE_DEPLOY='refuse'), timeout=60)
            self.assertEqual((r.returncode, json.loads(r.stdout)['action']), (0, 'same'))


class Wiring(unittest.TestCase):
    def test_dskit_builds_then_guards_every_launching_probe(self):
        text = (KIT / 'dskit').read_text()
        probe = re.search(r'^probe\(\) \{.*?^\}', text, re.M | re.S).group(0)
        guard, launch = probe.index('deployguard.py'), probe.index('"probe_$name.py"')
        self.assertLess(probe.index('used_tag'), guard); self.assertLess(guard, launch)
        self.assertIn('|| return $?', probe[guard:launch]); self.assertIn('export DSKIT_PROBE_BUILD', probe[guard:launch])
        case = re.search(r'^  probe\) .*?;;$', text, re.M | re.S).group(0)
        cold = case[case.index('else baseline'):]
        self.assertLess(cold.index('build ||'), cold.index('locked probe'))   # the build is before the live lock

    def test_the_record_reaches_the_report_and_the_matrix_head(self):
        import probekit
        rec = dict(action='deployed', deployed={'mod': 'aaaa'}, deployed_after={'mod': 'bbbb'}, commit='65c87cd', changed=3)
        self.assertEqual(probekit.build_record({'DSKIT_PROBE_BUILD': json.dumps(rec)}), rec)
        self.assertIsNone(probekit.build_record({}))
        note = mx.build_note(rec)
        self.assertIn('mod bbbb', note); self.assertIn('deployed first', note); self.assertIn('3 uncommitted', note)
        self.assertIn('NOT', mx.build_note(dict(action='asis', deployed={'mod': 'cccc'})))
        with tempfile.TemporaryDirectory() as d:
            res = [dict(id='r1', verdict='PASS', why='', asserts=[], seconds=1.0)]
            _, _, txt = mx.write_reports(res, d, 'mx0', dict(tag='mx0', stopped=None, build=rec))
            head = Path(txt).read_text().splitlines()[0]
            self.assertTrue(head.startswith('matrix mx0: 1 PASS; mod bbbb'), head)
            _, _, txt = mx.write_reports(res, d, 'mx1', dict(tag='mx1', stopped=None))
            self.assertEqual(Path(txt).read_text().splitlines()[0], 'matrix mx1: 1 PASS')


if __name__ == '__main__':
    unittest.main()
