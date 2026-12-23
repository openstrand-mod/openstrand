"""Game-free checks of the live-proof backlog (kit/backlog.py, kit/backlog.json, `dskit backlog`): the map against dskit's
SMOKE table and the mod's features.toml, the plan (one run per distinct unit, filters, two-PC features never run here, features
without a smoke), --dry (plan and estimate, nothing started, no session), the run on a fake dskit (a failing, a crashing, a
hanging, a busy and a refused unit never stop the batch; sequential; reports after every unit; deploy failure, interruption)
and mutants that each check must catch."""
# The kit reads its settings once, at import: give it a throw-away config (state in a temp folder) before anything imports it.
import atexit, json as _json, os as _os, shutil as _shutil, tempfile as _tempfile
_CFG = _tempfile.mkdtemp(prefix='dskit-test-'); atexit.register(_shutil.rmtree, _CFG, True)
with open(_os.path.join(_CFG, 'dskit.json'), 'w') as _f: _json.dump(dict(state=_os.path.join(_CFG, 'state')), _f)
for _k in ('DSKIT_STATE', 'DSKIT_SESSION', 'DSKIT_LIVE_LOCK'): _os.environ.pop(_k, None)
_os.environ['DSKIT_CONFIG'] = _os.path.join(_CFG, 'dskit.json')
import json
import os
import stat
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

TESTS = Path(__file__).resolve().parent
KIT = TESTS.parent / 'kit'
sys.path.insert(0, str(KIT)); sys.path.insert(0, str(TESTS.parent)); sys.path.insert(0, str(TESTS))
import backlog as bl

import modref
MOD_FEATURES = modref.mod_checkout() / 'docs' / 'status' / 'features.toml'

# The fake dskit: a script that answers like the real one for the commands the backlog runs. FAKE_PLAN (a JSON file) says per
# unit name: exit code, seconds to sleep, whether it writes its report; every call is appended to FAKE_LOG with its times.
FAKE = '''#!/usr/bin/env python3
"""declare -A SMOKE=([alpha]="alpha_smoke.py a" [beta]="beta_smoke.py b" [gamma]="gamma_smoke.py g" [delta]="delta_smoke.py d" [eps]="eps_smoke.py e")
PROBES="matrix ui"
"""
import json, os, sys, time
args = sys.argv[1:]
plan = json.load(open(os.environ['FAKE_PLAN']))
start = time.time()
cmd = args[0]
name = 'deploy' if cmd == 'deploy' else args[1]
tag = args[2] if len(args) > 2 else args[1]
spec = plan.get(name, {})
if cmd == 'deploy': spec = plan.get('deploy', {})
time.sleep(spec.get('sleep', 0))
if spec.get('report', True) and cmd != 'deploy':
    open(os.path.join(os.environ['EV'], f"{'smoke' if cmd == 'smoke' else 'probe'}-{tag}-{name}.json"), 'w').write(json.dumps(dict(pass_=spec.get('exit', 0) == 0, seconds=1)))
with open(os.environ['FAKE_LOG'], 'a') as f:
    f.write(json.dumps(dict(cmd=cmd, name=name, tag=tag, start=start, end=time.time(), env={k: v for k, v in os.environ.items() if k.startswith('JOBS_')}, args=args)) + chr(10))
print(f'{name}: fake', flush=True)
sys.exit(spec.get('exit', 0))
'''

MAPDATA = {
    'units': {'beta-env': {'smoke': 'beta', 'env': {'JOBS_PARTS': 'arena'}, 'why': 'a variant'}},
    'features': {
        'f-alpha': {'smokes': ['alpha'], 'two_pcs': False, 'why': 'w'},
        'f-shared': {'smokes': ['alpha', 'beta'], 'two_pcs': False, 'why': 'w'},
        'f-beta': {'smokes': ['beta', 'beta-env'], 'two_pcs': False, 'why': 'w', 'missing': 'the real key'},
        'f-gamma': {'smokes': ['gamma'], 'two_pcs': False, 'why': 'w'},
        'f-none': {'smokes': [], 'two_pcs': False, 'why': 'w', 'missing': 'a smoke for the none feature'},
        'f-two': {'smokes': ['delta', 'probe:ui'], 'two_pcs': True, 'proxy': True, 'why': 'w'},
        'f-two-none': {'smokes': [], 'two_pcs': True, 'why': 'w', 'missing': 'manual on two PCs'},
        'f-eps': {'smokes': ['eps'], 'two_pcs': False, 'why': 'w'},
    },
}


def expect_mutant_caught(test, body):
    with test.assertRaises(AssertionError):
        body()


class Fake:
    """A temp folder with the fake dskit, a map file, an evidence folder, an empty notes folder (no history)."""
    def __init__(self, plan=None, data=MAPDATA):
        self.tmp = tempfile.TemporaryDirectory()
        d = Path(self.tmp.name)
        self.dskit, self.ev, self.log, self.planfile, self.map = d / 'dskit', d / 'ev', d / 'calls.jsonl', d / 'plan.json', d / 'backlog.json'
        self.notes = d / 'notes'; self.notes.mkdir(); self.ev.mkdir()
        self.dskit.write_text(FAKE); self.dskit.chmod(self.dskit.stat().st_mode | stat.S_IEXEC)
        self.planfile.write_text(json.dumps(plan or {})); self.map.write_text(json.dumps(data))
        self.environ = dict(os.environ, DSKIT_BIN=str(self.dskit), FAKE_PLAN=str(self.planfile), FAKE_LOG=str(self.log), EV=str(self.ev),
                            BACKLOG_MAP=str(self.map), BACKLOG_NOTES=str(self.notes))

    def calls(self):
        return [json.loads(l) for l in self.log.read_text().splitlines()] if self.log.exists() else []

    def run(self, argv, **kw):
        out = []
        code = bl.main(list(argv), environ=self.environ, say=lambda *a: out.append(' '.join(str(x) for x in a)), **kw)
        return code, out

    def report(self, tag):
        return json.loads((self.ev / f'backlog-{tag}.json').read_text())

    def close(self):
        self.tmp.cleanup()


class TheMap(unittest.TestCase):
    def test_a_name_twice_is_refused(self):
        with tempfile.TemporaryDirectory() as d:
            f = Path(d) / 'b.json'; f.write_text('{"features": {"a": {"smokes": []}, "a": {"smokes": ["x"]}}}')
            with self.assertRaises(bl.Refused): bl.load_map(f)

    def test_a_unit_may_be_some_steps_of_a_probe(self):
        u = bl.unit_of('air', {'units': {'air': {'probe': 'strandfly', 'args': ['--steps', 'build'], 'why': 'w'}}}, {}, ['strandfly'])
        self.assertEqual((u['kind'], u['name'], u['args']), ('probe', 'strandfly', ['--steps', 'build']))
        with self.assertRaises(bl.Refused): bl.unit_of('air', {'units': {'air': {'probe': 'none'}}}, {}, ['strandfly'])

    def test_the_map_is_consistent_with_dskit(self):
        bmap = bl.load_map()
        bad = bl.check_map(bmap, bl.smoke_table(), bl.probe_names())
        self.assertEqual(bad, [])

    @unittest.skipUnless(MOD_FEATURES.is_file(), 'the mod checkout is not here')
    def test_against_the_features_only_coverage_drifts(self):
        # The map follows features.toml by hand (`backlog.py check` lists the drift): a feature that gained or lost
        # `next = "live-test"` is reported there, not failed here, so a status edit never breaks the kit's tests.
        ids = bl.live_test_ids(MOD_FEATURES)
        self.assertGreater(len(ids), 20)
        drift = ('a live-test feature without an entry', 'an entry whose feature is no live-test one (any more)')
        bad = [b for b in bl.check_map(bl.load_map(), bl.smoke_table(), bl.probe_names(), ids) if not b.endswith(drift)]
        self.assertEqual(bad, [])

    def test_every_feature_names_its_gap_or_its_smokes(self):
        for fid, f in bl.load_map()['features'].items():
            self.assertTrue(f['smokes'] or f.get('missing'), fid)
            self.assertIsInstance(f['two_pcs'], bool, fid)

    def test_unknown_units_and_a_missing_gap_are_found(self):
        bmap = json.loads(json.dumps(MAPDATA))
        bmap['features']['f-alpha']['smokes'] = ['nosuch']
        bmap['features']['f-none']['missing'] = ''
        table = dict(alpha='a_smoke.py a', beta='b_smoke.py b', gamma='x', delta='x', eps='x')
        bad = bl.check_map(bmap, table, ['matrix', 'ui'], ['f-alpha', 'f-new'])
        self.assertTrue(any('nosuch' in b for b in bad), bad)
        self.assertTrue(any('f-none' in b and 'missing' in b for b in bad), bad)
        self.assertTrue(any('f-new' in b for b in bad), bad)

    def test_the_map_text_keeps_two_pc_features_apart(self):
        feats = bl.load_map()['features']
        two = [f for f, v in feats.items() if v['two_pcs']]
        for must in ('other-homes', 'link-presence', 'voice', 'setup', 'vps-rename'):
            self.assertIn(must, two)
        self.assertNotIn('group-handover', two)


class Plan(unittest.TestCase):
    TABLE = dict(alpha='a_smoke.py a', beta='b_smoke.py b', gamma='g_smoke.py g', delta='d_smoke.py d', eps='e_smoke.py e')

    def plan(self, only=None, **kw):
        return bl.plan(MAPDATA, self.TABLE, ['matrix', 'ui'], only, **kw)

    def check_shared_unit_runs_once(self):
        p = self.plan(only='^f-(alpha|shared|beta)$')
        keys = [r['key'] for r in p['runs']]
        self.assertEqual(keys, ['alpha', 'beta', 'beta-env'], keys)
        self.assertEqual(p['runs'][0]['features'], ['f-alpha', 'f-shared'])
        self.assertEqual(p['runs'][1]['features'], ['f-shared', 'f-beta'])

    def test_a_unit_two_features_share_runs_once(self):
        self.check_shared_unit_runs_once()

    def test_a_variant_adds_its_environment_and_runs_beside_the_plain_unit(self):
        p = self.plan(only='f-beta')
        env = {r['key']: r['unit']['env'] for r in p['runs']}
        self.assertEqual(env, {'beta': {}, 'beta-env': {'JOBS_PARTS': 'arena'}})

    def test_features_without_a_smoke_and_two_pc_features_are_not_run_with_their_reason(self):
        p = self.plan()
        f = p['features']
        self.assertEqual(f['f-none']['verdict'], 'NOT RUN'); self.assertIn('a smoke for the none feature', f['f-none']['reason'])
        self.assertEqual(f['f-two']['verdict'], 'NOT RUN'); self.assertIn('needs two PCs', f['f-two']['reason'])
        self.assertIn('manual on two PCs', f['f-two-none']['reason'])
        self.assertNotIn('delta', [r['key'] for r in p['runs']])

    def check_two_pc_features_do_not_run(self):
        p = self.plan()
        self.assertNotIn('delta', [r['key'] for r in p['runs']]); self.assertNotIn('probe:ui', [r['key'] for r in p['runs']])
        self.assertEqual(p['features']['f-two']['verdict'], 'NOT RUN')

    def test_two_pc_features_do_not_run_on_one_pc(self):
        self.check_two_pc_features_do_not_run()

    def test_a_run_is_one_command_of_dskit(self):
        p = self.plan(only='f-alpha')
        self.assertEqual(bl.command_of(p['runs'][0], 'T', 'dskit'), ['dskit', 'smoke', 'alpha', 'T-alpha'])
        self.assertEqual(bl.command_of(dict(unit=dict(kind='probe', name='ui', args=[]), tag_suffix='ui'), 'T', 'dskit'), ['dskit', 'probe', 'ui', 'T-ui'])

    def test_only_selects_by_regex_and_refuses_no_match(self):
        self.assertEqual(list(self.plan(only='^f-g')['features']), ['f-gamma'])
        with self.assertRaises(bl.Refused): self.plan(only='nomatch')

    def test_estimates_come_from_history_then_defaults(self):
        u = dict(id='alpha', kind='smoke', name='alpha', env={}, args=[])
        self.assertEqual(bl.estimate(u, {'alpha': (321.0, 'report x')}), (321, 'report x'))
        s, src = bl.estimate(u, {}); self.assertEqual(src, 'default'); self.assertGreater(s, 0)
        m = dict(id='probe:matrix', kind='probe', name='matrix', env={}, args=[])
        self.assertEqual(bl.estimate(m, {'probe:matrix': (87.0, 'a few rows')})[1], 'default')   # a few-row report says little

    def test_the_real_map_plans_every_feature_once(self):
        table, probes = bl.smoke_table(), bl.probe_names()
        p = bl.plan(bl.load_map(), table, probes)
        keys = [r['key'] for r in p['runs']]
        self.assertEqual(len(keys), len(set(keys)))
        self.assertEqual(len(p['features']), len(bl.load_map()['features']))   # every mapped feature, once
        for fid, rec in p['features'].items():
            self.assertTrue(rec['units'] or rec['verdict'] == 'NOT RUN', fid)

    def test_mutant_without_dedup_is_caught(self):
        real = bl.plan
        def dup(*a, **k):
            out = real(*a, **k)
            out['runs'] = out['runs'] + [dict(r, key=r['key'] + '#2') for r in out['runs'] if len(r['features']) > 1]
            return out
        with mock.patch.object(bl, 'plan', dup):
            expect_mutant_caught(self, self.check_shared_unit_runs_once)

    def test_mutant_two_pc_features_run_is_caught(self):
        real = bl.plan
        def runs_two_pc(m, t, p, only=None, *a, **k):
            m = json.loads(json.dumps(m))
            for f in m['features'].values(): f['two_pcs'] = False
            return real(m, t, p, only, *a, **k)
        with mock.patch.object(bl, 'plan', runs_two_pc):
            expect_mutant_caught(self, self.check_two_pc_features_do_not_run)


class Dry(unittest.TestCase):
    def test_dry_prints_plan_and_estimate_and_starts_nothing(self):
        f = Fake()
        try:
            f.environ.pop('EV')
            (f.notes / 'a-live').mkdir()
            (f.notes / 'a-live' / 'smoke-old-alpha.json').write_text(json.dumps(dict(seconds=700, **{'pass': True})))
            def boom(*a, **k): raise AssertionError('a unit was started')
            code, out = f.run(['--dry', '--only', 'f-alpha|f-gamma'], runner=boom)
            self.assertEqual(code, 0, out)
            text = '\n'.join(out)
            self.assertIn('2 feature(s), 2 distinct unit run(s), estimated', text)
            self.assertIn('700 s (report smoke-old-alpha.json)', text)   # alpha's earlier seconds
            self.assertIn('(default)', text)                             # gamma has no earlier report
            total = 700 + bl.DEFAULT_S['two']
            self.assertIn(f'estimated {total} s', text)
            self.assertFalse(f.log.exists()); self.assertEqual(list(f.ev.iterdir()), [])
        finally: f.close()

    def test_dry_needs_no_tag_but_a_run_does(self):
        f = Fake()
        try:
            self.assertEqual(f.run(['--dry'])[0], 0)
            code, out = f.run([]); self.assertEqual(code, 2); self.assertIn('usage', out[0])
        finally: f.close()

    def test_dry_lists_what_is_not_run_and_why(self):
        f = Fake()
        try:
            code, out = f.run(['--dry', 'T']); text = '\n'.join(out)
            self.assertIn('f-none: no smoke proves it', text); self.assertIn('f-two: needs two PCs', text)
        finally: f.close()

    def test_dskit_backlog_dry_needs_no_session_or_windows(self):
        import subprocess
        env = {k: v for k, v in os.environ.items() if not k.startswith(('DS_', 'DSKIT_'))}; env['DSKIT_CONFIG'] = os.environ['DSKIT_CONFIG']
        r = subprocess.run(['bash', str(KIT / 'dskit'), 'backlog', '--dry', '--only', '^lockers$', 'T'], env=env, capture_output=True, text=True, timeout=60)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn('1 feature(s), 1 distinct unit run(s)', r.stdout)
        r = subprocess.run(['bash', str(KIT / 'dskit'), 'backlog', 'check', '--features', '/nonexistent/docs/status/features.toml'], env=env, capture_output=True, text=True, timeout=60)
        self.assertEqual(r.returncode, 0, r.stderr + r.stdout)

    def test_bad_arguments_are_refused(self):
        f = Fake()
        try:
            for argv in (['--bogus', 'T'], ['--dry', 'a/b'], ['--dry', 'WAYTOOLONGTAG'], ['--dry', '--only', 'zz', 'T']):
                self.assertEqual(f.run(argv)[0], 2, argv)
        finally: f.close()


class Run(unittest.TestCase):
    def batch(self, plan, only='^f-(alpha|shared|beta|gamma|eps|none)$', extra=(), tag='B1', **kw):
        f = Fake(plan)
        code, out = f.run([*extra, '--only', only, tag], **kw)
        return f, code, out

    def check_failures_never_stop_the_batch(self):
        f, code, out = self.batch({'alpha': {'exit': 1}, 'beta': {'exit': 0}, 'gamma': {'exit': 7, 'report': False}, 'eps': {'exit': 3}})
        try:
            self.assertEqual(code, 1, out)
            doc = f.report('B1')
            units = {k: v['status'] for k, v in doc['units'].items()}
            self.assertEqual(units, {'alpha': 'FAIL', 'beta': 'PASS', 'beta-env': 'PASS', 'gamma': 'FAIL', 'eps': 'NOT RUN'}, units)
            self.assertEqual([c['name'] for c in f.calls()], ['deploy', 'alpha', 'beta', 'beta', 'gamma', 'eps'])   # every unit was tried
            feats = {k: v['verdict'] for k, v in doc['plan']['features'].items()}
            self.assertEqual(feats, {'f-alpha': 'FAIL', 'f-shared': 'FAIL', 'f-beta': 'PASS', 'f-gamma': 'FAIL', 'f-none': 'NOT RUN', 'f-eps': 'NOT RUN'}, feats)
            self.assertIn('BUSY', doc['units']['eps']['reason'])
            self.assertIn('exit 7', doc['units']['gamma']['reason'])
            self.assertIsNone(doc['units']['gamma']['report']); self.assertEqual(doc['units']['alpha']['report'], 'smoke-B1-alpha-alpha.json')
            self.assertIn('not covered: the real key', doc['plan']['features']['f-beta']['reason'])
            self.assertEqual(doc['counts'], {'PASS': 1, 'FAIL': 3, 'NOT RUN': 2})
            md = (f.ev / 'backlog-B1.md').read_text()
            for word in ('| f-alpha | FAIL |', '| f-beta | PASS |', '| f-none | NOT RUN |', '| f-eps | NOT RUN |'): self.assertIn(word, md)
        finally: f.close()

    def test_a_failing_crashing_busy_unit_never_stops_the_batch(self):
        self.check_failures_never_stop_the_batch()

    def test_units_run_one_after_another_each_with_its_own_tag_and_environment(self):
        f, code, out = self.batch({'alpha': {'sleep': 0.2}, 'beta': {'sleep': 0.2}, 'beta-env': {'sleep': 0.2}})
        try:
            calls = f.calls()
            for a, b in zip(calls, calls[1:]): self.assertLessEqual(a['end'], b['start'] + 0.01, (a['name'], b['name']))   # never at once
            tags = [c['tag'] for c in calls if c['cmd'] != 'deploy']
            self.assertEqual(len(tags), len(set(tags)))
            self.assertEqual(tags[0], 'B1-alpha')
            self.assertEqual([c['tag'] for c in calls if c['name'] == 'beta'], ['B1-beta', 'B1-beta-env'])   # both call smoke beta
            self.assertEqual(f.report('B1')['units']['beta-env']['tag'], 'B1-beta-env')
        finally: f.close()

    def test_the_variants_environment_reaches_its_smoke(self):
        f, code, out = self.batch({}, only='f-beta')
        try:
            beta = [c for c in f.calls() if c['name'] == 'beta']
            self.assertEqual([c['env'] for c in beta], [{}, {'JOBS_PARTS': 'arena'}])
        finally: f.close()

    def test_the_report_is_written_after_every_unit(self):
        f = Fake({})
        seen = []
        real = bl.run_command
        def spy(cmd, env, limit, log):
            if (f.ev / 'backlog-B2.json').exists():
                seen.append({k: v['status'] for k, v in json.loads((f.ev / 'backlog-B2.json').read_text())['units'].items()})
            return real(cmd, env, limit, log)
        try:
            f.run(['--only', 'f-alpha|f-gamma', 'B2'], runner=spy)
            self.assertEqual(seen[0].get('alpha'), 'NOT RUN')            # the first report, before the first unit
            self.assertTrue(any(s.get('alpha') == 'PASS' and s.get('gamma') in ('NOT RUN', 'RUNNING') for s in seen), seen)   # alpha done, gamma not yet
        finally: f.close()

    def test_a_unit_that_hangs_is_killed_at_its_limit_and_the_batch_goes_on(self):
        with mock.patch.dict(bl.LIMIT_S, {'smoke': 1}):
            f, code, out = self.batch({'alpha': {'sleep': 30}}, only='f-alpha|f-gamma')
        try:
            doc = f.report('B1')
            self.assertEqual((doc['units']['alpha']['status'], doc['units']['alpha']['reason']), ('FAIL', 'timed out'))
            self.assertEqual(doc['units']['gamma']['status'], 'PASS')
            self.assertLess(doc['units']['alpha']['seconds'], 20)
        finally: f.close()

    def test_a_runner_that_raises_fails_its_unit_only(self):
        real = bl.run_command
        def flaky(cmd, env, limit, log):
            if 'alpha' in cmd[2:4]: raise OSError('no such thing')
            return real(cmd, env, limit, log)
        f, code, out = self.batch({}, only='f-alpha|f-gamma', runner=flaky)
        try:
            doc = f.report('B1')
            self.assertEqual(doc['units']['alpha']['status'], 'FAIL'); self.assertIn('OSError', doc['units']['alpha']['reason'])
            self.assertEqual(doc['units']['gamma']['status'], 'PASS')
        finally: f.close()

    def test_a_failed_deploy_runs_no_unit(self):
        f, code, out = self.batch({'deploy': {'exit': 1}}, only='f-alpha|f-gamma')
        try:
            doc = f.report('B1')
            self.assertEqual([c['name'] for c in f.calls()], ['deploy'])
            self.assertEqual({v['status'] for v in doc['units'].values()}, {'NOT RUN'})
            self.assertIn('deploy failed', doc['units']['alpha']['reason']); self.assertEqual(code, 1)
        finally: f.close()

    def test_no_deploy_skips_it(self):
        f, code, out = self.batch({}, only='f-alpha', extra=['--no-deploy'])
        try:
            self.assertEqual([c['name'] for c in f.calls()], ['alpha']); self.assertEqual(code, 0)
        finally: f.close()

    def test_an_interrupt_leaves_a_report_and_the_rest_not_run(self):
        real = bl.run_command
        def stop(cmd, env, limit, log):
            if 'beta' in cmd[2:4]: raise KeyboardInterrupt('signal 15')
            return real(cmd, env, limit, log)
        f, code, out = self.batch({}, only='f-(alpha|shared|gamma)', runner=stop)
        try:
            self.assertEqual(code, 130)
            doc = f.report('B1')
            self.assertEqual({k: v['status'] for k, v in doc['units'].items()}, {'alpha': 'PASS', 'beta': 'NOT RUN', 'gamma': 'NOT RUN'})
            self.assertIn('interrupted', doc['state']); self.assertEqual(doc['units']['beta']['reason'], 'interrupted')
        finally: f.close()

    def test_two_pc_features_are_not_run_and_start_nothing(self):
        f, code, out = self.batch({}, only='f-two')
        try:
            self.assertEqual(f.calls(), []); self.assertEqual(code, 1)
            self.assertEqual(f.report('B1')['plan']['features']['f-two']['verdict'], 'NOT RUN')
            self.assertIn('needs two PCs', f.report('B1')['plan']['features']['f-two']['reason'])
        finally: f.close()

    def test_a_tag_is_used_once(self):
        f, code, out = self.batch({}, only='f-alpha')
        try:
            code2, out2 = f.run(['--only', 'f-alpha', 'B1'])
            self.assertEqual(code2, 2); self.assertIn('tag used before', out2[0])
        finally: f.close()

    def test_a_run_without_an_evidence_folder_is_refused(self):
        f = Fake()
        try:
            f.environ.pop('EV'); code, out = f.run(['--only', 'f-alpha', 'T'])
            self.assertEqual(code, 2); self.assertIn('no evidence folder', out[0])
            self.assertFalse(f.log.exists())
        finally: f.close()

    def test_an_all_pass_batch_exits_zero(self):
        f, code, out = self.batch({}, only='f-(alpha|shared|gamma)')
        try:
            self.assertEqual(code, 0, out); self.assertEqual(f.report('B1')['counts'], {'PASS': 3, 'FAIL': 0, 'NOT RUN': 0})
            self.assertEqual(f.report('B1')['state'], 'complete')
        finally: f.close()

    def test_a_shared_feature_passes_only_when_all_its_units_do(self):
        f, code, out = self.batch({'beta': {'exit': 1}}, only='f-(alpha|shared)')
        try:
            feats = {k: v['verdict'] for k, v in f.report('B1')['plan']['features'].items()}
            self.assertEqual(feats, {'f-alpha': 'PASS', 'f-shared': 'FAIL'})
        finally: f.close()

    # -- mutants ----------------------------------------------------------------------------------------------------
    def test_mutant_every_exit_passes_is_caught(self):
        with mock.patch.object(bl, 'judge', lambda code, timed: ('PASS', '')):
            expect_mutant_caught(self, self.check_failures_never_stop_the_batch)

    def test_mutant_one_passing_unit_passes_the_feature_is_caught(self):
        real = bl.finish_features
        def lenient(plan_, results):
            real(plan_, results)
            for rec in plan_['features'].values():
                if any((results.get(k) or {}).get('status') == 'PASS' for k in rec['units']): rec['verdict'] = 'PASS'
        with mock.patch.object(bl, 'finish_features', lenient):
            expect_mutant_caught(self, self.check_failures_never_stop_the_batch)

    def test_mutant_the_batch_stops_at_the_first_failure_is_caught(self):
        real = bl.run_command
        def stopper(cmd, env, limit, log):
            code, secs, timed = real(cmd, env, limit, log)
            if code not in (0,) and cmd[1] != 'deploy': raise KeyboardInterrupt('first failure')
            return code, secs, timed
        def body():
            f, code, out = self.batch({'alpha': {'exit': 1}}, only='f-(alpha|gamma)', runner=stopper)
            try: self.assertEqual(f.report('B1')['units']['gamma']['status'], 'PASS')
            finally: f.close()
        expect_mutant_caught(self, body)

    def test_mutant_reports_only_at_the_end_is_caught(self):
        real = bl.write_reports
        count = []
        def late(ev, tag, doc):
            count.append(1)
            if doc.get('state') != 'running' and doc.get('seconds') is not None: real(ev, tag, doc)
        def body():
            with mock.patch.object(bl, 'write_reports', late):
                f = Fake({}); seen = []
                rr = bl.run_command
                def spy(cmd, env, limit, log):
                    seen.append((f.ev / 'backlog-B2.json').exists()); return rr(cmd, env, limit, log)
                try:
                    f.run(['--only', 'f-alpha|f-gamma', 'B2'], runner=spy)
                    self.assertTrue(all(seen), seen)
                finally: f.close()
        expect_mutant_caught(self, body)

    def test_mutant_timeouts_are_not_enforced_is_caught(self):
        def body():
            with mock.patch.dict(bl.LIMIT_S, {'smoke': 1}):
                f = Fake({'alpha': {'sleep': 3}})
                real = bl.run_command
                try:
                    f.run(['--only', 'f-alpha', 'B1'], runner=lambda cmd, env, limit, log: real(cmd, env, 600, log))
                    self.assertEqual(f.report('B1')['units']['alpha']['reason'], 'timed out')
                finally: f.close()
        expect_mutant_caught(self, body)


if __name__ == '__main__':
    unittest.main()
