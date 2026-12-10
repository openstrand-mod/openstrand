"""Game-free checks of the smoke selection and pass reuse (kit/smokeselect.py, kit/smoke-areas.txt, `dskit select`): the area map
and its rules, the diff, the weighted cover, the stamp of a run and its reuse, the meta-check, and mutants that each check must catch."""
# The kit reads its settings once, at import: give it a throw-away config before anything imports it.
import atexit, json as _json, os as _os, shutil as _shutil, tempfile as _tempfile
_CFG = _tempfile.mkdtemp(prefix='dskit-test-'); atexit.register(_shutil.rmtree, _CFG, True)
with open(_os.path.join(_CFG, 'dskit.json'), 'w') as _f: _json.dump(dict(state=_os.path.join(_CFG, 'state')), _f)
for _k in ('DSKIT_STATE', 'DSKIT_SESSION', 'DSKIT_LIVE_LOCK'): _os.environ.pop(_k, None)
_os.environ['DSKIT_CONFIG'] = _os.path.join(_CFG, 'dskit.json')
import json
import os
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path
from unittest import mock

TESTS = Path(__file__).resolve().parent
KIT = TESTS.parent / 'kit'
sys.path.insert(0, str(KIT)); sys.path.insert(0, str(TESTS.parent))
import backlog
import smokeselect as ss

MAP = '''
area none no-run : docs
area boot implicit : every run
area core : the core
area cargo : cargo
area ledger : the ledger
area signs : signs
area kit-live : kit
*_test.cpp          none
docs/*              none
mod/ledger.cpp      ledger
mod/config.cpp ~\\bgroup_signs\\b   signs
mod/config.cpp ~\\bgroup_cargo\\b   cargo
tools/dskit/kit/lib.py  kit-live
mod/*               core
smoke alpha  covers: core cargo     seconds: 100
smoke beta   covers: ledger         seconds: 300
smoke gamma  covers: ledger cargo   seconds: 500
smoke delta  covers: signs          seconds: 50
smoke slowall covers: core cargo ledger signs kit-live seconds: 900
smoke lab    covers: core           select: probe seconds: 10
'''
TABLE = {'alpha': 'alpha_smoke.py a', 'beta': 'beta_smoke.py b', 'gamma': 'gamma_smoke.py g', 'delta': 'delta_smoke.py d',
         'slowall': 'slowall_smoke.py s', 'lab': 'lab_probe.py l'}


def entry(path, lines=(), status='M'): return dict(path=path, old=path, status=status, lines=list(lines))


def expect_mutant_caught(test, body):
    with test.assertRaises(AssertionError): body()


class Map(unittest.TestCase):
    def setUp(self): self.m = ss.parse_map(MAP)

    def test_parses_without_errors(self):
        self.assertEqual(self.m['errors'], [])
        self.assertEqual(self.m['smokes']['lab']['select'], 'probe'); self.assertEqual(self.m['smokes']['beta']['seconds'], 300)
        self.assertTrue(self.m['areas']['boot']['implicit']); self.assertTrue(self.m['areas']['none']['no_run'])

    def test_errors(self):
        bad = ss.parse_map('area a : x\narea a : y\nmod/* nowhere\nmod/x ~( a\nsmoke s covers: ghost\nsmoke t covers:\n'
                           'smoke u covers: a select: maybe\nonlyglob\narea Bad Name\n')
        text = '\n'.join(bad['errors'])
        for part in ('declared twice', 'undeclared area nowhere', 'bad regex', 'undeclared area ghost', 'smoke line is', 'select: maybe',
                     'a rule needs a glob', 'bad area line'):
            self.assertIn(part, text)

    def test_first_plain_rule_wins_and_regex_rules_add(self):
        a = ss.file_areas(self.m, 'mod/ledger.cpp', ['group_signs on']); self.assertEqual(a['areas'], ['ledger'])   # the regex rule is for config.cpp only
        a = ss.file_areas(self.m, 'mod/config.cpp', ['x = 1', 'int group_signs = 0;']); self.assertEqual(a['areas'], ['core', 'signs'])
        a = ss.file_areas(self.m, 'mod/config.cpp', ['both group_cargo group_signs']); self.assertEqual(a['areas'], ['core', 'signs', 'cargo'])
        a = ss.file_areas(self.m, 'mod/config.cpp', ['nothing']); self.assertEqual(a['areas'], ['core'])

    def test_long_changed_lines_are_not_matched(self):
        a = ss.file_areas(self.m, 'mod/config.cpp', ['group_signs ' + 'x' * 300]); self.assertEqual(a['areas'], ['core'])

    def test_unmapped_and_script_files(self):
        self.assertTrue(ss.file_areas(self.m, 'world/api.cpp', [])['unmapped'])
        self.assertFalse(ss.file_areas(self.m, 'mod/api.cpp', [])['unmapped'])
        a = ss.file_areas(self.m, 'tools/dskit/kit/beta_smoke.py', [], ss.scripts_of(TABLE))
        self.assertEqual(a['areas'], ['ledger']); self.assertEqual(a['smokes'], ['beta'])
        self.assertEqual(ss.scripts_of({'x': 'p.py a', 'y': 'p.py b'}), {'p.py': ['x', 'y']})


DIFF = '''diff --git a/mod/config.cpp b/mod/config.cpp
index 1..2 100644
--- a/mod/config.cpp
+++ b/mod/config.cpp
@@ -1,2 +1,2 @@
-old group_signs
+new group_signs
diff --git a/docs/x.md b/docs/x.md
new file mode 100644
--- /dev/null
+++ b/docs/x.md
@@ -0,0 +1 @@
+hello
diff --git a/mod/old.cpp b/mod/new.cpp
similarity index 90%
rename from mod/old.cpp
rename to mod/new.cpp
@@ -1 +1 @@
-a
+b
diff --git a/mod/gone.cpp b/mod/gone.cpp
deleted file mode 100644
--- a/mod/gone.cpp
+++ /dev/null
@@ -1 +0,0 @@
-x
'''


class Diff(unittest.TestCase):
    def test_parse(self):
        e = ss.parse_diff(DIFF.splitlines())
        self.assertEqual([(x['path'], x['status']) for x in e], [('mod/config.cpp', 'M'), ('docs/x.md', 'A'), ('mod/new.cpp', 'R'), ('mod/gone.cpp', 'D')])
        self.assertEqual(e[0]['lines'], ['old group_signs', 'new group_signs'])

    def test_git_range_working_tree_and_untracked(self):
        with tempfile.TemporaryDirectory() as d:
            run = lambda *a: subprocess.run(['git', '-C', d, '-c', 'user.name=t', '-c', 'user.email=t@t', *a], check=True, capture_output=True, text=True)
            run('init', '-q'); (Path(d) / 'a.txt').write_text('1\n'); run('add', '.'); run('commit', '-qm', 'one')
            base = run('rev-parse', 'HEAD').stdout.strip()
            (Path(d) / 'a.txt').write_text('2\n'); run('commit', '-qam', 'two')
            (Path(d) / 'a.txt').write_text('3\n'); (Path(d) / 'new.txt').write_text('fresh\n')
            label, e = ss.read_diff(d, base=base)            # the base against the working tree, with the untracked file
            self.assertEqual(sorted(x['path'] for x in e), ['a.txt', 'new.txt'])
            self.assertEqual([x for x in e if x['path'] == 'new.txt'][0]['lines'], ['fresh'])
            label, e = ss.read_diff(d, base=base, head='HEAD')   # committed only
            self.assertEqual([x['path'] for x in e], ['a.txt'])
            with self.assertRaises(ss.Refused): ss.read_diff(d, head='HEAD')
            with self.assertRaises(ss.Refused): ss.read_diff(d, rng='nope..nada')


class Choice(unittest.TestCase):
    def setUp(self): self.m = ss.parse_map(MAP)

    def pick(self, entries, **kw): return ss.select(self.m, entries, TABLE, **kw)

    def check_cheapest_cover(self):
        # ledger and cargo touched: gamma covers both for 500 (250 each); beta (300) + alpha (100) cost 400 for two areas: 200 each.
        r = self.pick([entry('mod/ledger.cpp'), entry('mod/config.cpp', ['group_cargo'])])
        self.assertEqual(set(r['touched']), {'ledger', 'cargo', 'core'})
        self.assertEqual(r['selected'][0]['name'], 'alpha')                     # core + cargo: 100 / 2
        self.assertEqual([s['name'] for s in r['selected']], ['alpha', 'beta'])
        self.assertEqual(r['estimate'], 400); self.assertEqual(r['uncovered'], [])
        self.assertNotIn('slowall', r['run']); self.assertNotIn('lab', r['run'])   # a probe is never chosen

    def test_cheapest_cover(self): self.check_cheapest_cover()

    def test_no_run_files_need_nothing(self):
        r = self.pick([entry('docs/a.md'), entry('mod/x_test.cpp')])
        self.assertEqual((r['touched'], r['run'], r['estimate']), ([], [], 0))

    def test_deleted_files_touch_nothing_and_unmapped_files_warn(self):
        r = self.pick([entry('mod/gone.cpp', status='D'), entry('world/new.cpp')])
        self.assertEqual(r['touched'], []); self.assertEqual(r['unmapped'], ['world/new.cpp'])

    def test_implicit_areas_are_covered_by_any_smoke(self):
        m = ss.parse_map(MAP + 'mod/boot.cpp   boot\n')   # after mod/*: never reached; use a file the first rules do not take
        m = ss.parse_map(MAP.replace('mod/*               core', 'mod/boot.cpp boot\nmod/*               core'))
        r = ss.select(m, [entry('mod/boot.cpp')], TABLE)
        self.assertEqual(r['touched'], ['boot']); self.assertEqual(r['uncovered'], []); self.assertEqual(len(r['run']), 1)

    def test_an_uncovered_area_is_reported(self):
        m = ss.parse_map('area a : x\narea b : y\nmod/b.cpp b\nmod/* a\nsmoke s covers: a\n')
        r = ss.select(m, [entry('mod/q.cpp'), entry('mod/b.cpp')], {'s': 'x.py 1'})
        self.assertEqual((r['run'], r['uncovered']), (['s'], ['b']))

    def test_history_beats_the_map_and_the_map_beats_the_default(self):
        r = self.pick([entry('mod/ledger.cpp')], history={'beta': (10, 'report x'), 'gamma': (20, 'report y')})
        self.assertEqual(r['selected'][0]['name'], 'beta'); self.assertEqual(r['selected'][0]['source'], 'report x')
        m = ss.parse_map(MAP.replace('seconds: 300', ''))
        self.assertEqual(ss.cost_of(m, 'beta', TABLE, {}), (backlog.DEFAULT_S['two'], 'default'))

    def test_a_changed_smoke_script_costs_half_and_is_preferred(self):
        # beta 300 vs gamma 500 for ledger alone: with gamma's script changed (250) gamma wins.
        r = self.pick([entry('mod/ledger.cpp'), entry('tools/dskit/kit/gamma_smoke.py')])
        self.assertEqual([s['name'] for s in r['selected']], ['alpha', 'gamma']); self.assertIn('script changed', r['selected'][1]['reason'])
        self.assertEqual(self.pick([entry('mod/ledger.cpp')])['selected'][0]['name'], 'beta')

    def test_include_changed_adds_the_changed_smoke(self):
        r = self.pick([entry('tools/dskit/kit/delta_smoke.py')], include_changed=True)
        self.assertEqual(r['run'], ['delta'])

    def check_reuse_costs_nothing(self):
        r = self.pick([entry('mod/ledger.cpp'), entry('mod/config.cpp', ['group_cargo'])], reused={'gamma': 'smoke-x-gamma.stamp.json'})
        self.assertEqual([s['name'] for s in r['selected']][0], 'gamma')
        self.assertEqual(r['reused'], ['gamma']); self.assertNotIn('gamma', r['run'])
        self.assertEqual(r['estimate'], 100)                                       # only alpha for core, nothing for the reused pass

    def test_reuse_costs_nothing(self): self.check_reuse_costs_nothing()

    def test_deterministic_ties(self):
        m = ss.parse_map('area a : x\nmod/* a\nsmoke s2 covers: a seconds: 10\nsmoke s1 covers: a seconds: 10\n')
        t = {'s1': 'x.py 1', 's2': 'y.py 2'}
        self.assertEqual(ss.select(m, [entry('mod/q')], t)['run'], ['s1'])

    # -- mutants -------------------------------------------------------------------------------------------------------
    def test_mutant_reuse_still_costs_is_caught(self):
        real = ss.select
        def costly(m, entries, table, history=None, reused=None, include_changed=False): return real(m, entries, table, history, {}, include_changed)
        with mock.patch.object(ss, 'select', costly):
            expect_mutant_caught(self, self.check_reuse_costs_nothing)

    def test_mutant_picks_by_cover_size_is_caught(self):
        real = ss.cost_of
        with mock.patch.object(ss, 'cost_of', lambda *a: (1, 'mutant')):      # every smoke costs the same: the cheapest cover is gone
            expect_mutant_caught(self, self.check_cheapest_cover)


class Stamp(unittest.TestCase):
    def kit(self, d):
        kit = Path(d) / 'kit'; kit.mkdir()
        (kit / 'one_smoke.py').write_text("import os, helper\nfrom other import x\nmode = os.environ.get('ONE_MODE')\nsubprocess.run(['tool.py'])\nos.getenv('ONE_GETENV')\n")
        (kit / 'helper.py').write_text(
            "import os\nlevel = os.environ['HELPER_LEVEL']\nx = os.environ.get('DS_MOD') or os.environ.get('DSKIT_SESSION')\n"
            "def settings(env=os.environ): return env.get('ONE_STAGE', 'all')\n")
        (kit / 'other.py').write_text('x = 1\n'); (kit / 'tool.py').write_text("print(os.environ.get('TOOL_FLAG'))\n"); (kit / 'unrelated.py').write_text('y = 2\n')
        mod = Path(d) / 'mod'
        for rel, data in (('mod/build/mod.dll', b'MOD1'), ('redirect/build/d3dcompiler_47.dll', b'PROXY'), ('world/build/openstrand-server.exe', b'SRV')):
            (mod / rel).parent.mkdir(parents=True, exist_ok=True); (mod / rel).write_bytes(data)
        return kit, mod

    def stamp(self, kit, mod, exit_code=0, args=(), env=None, deployed=None, spec='one_smoke.py o'):
        dll = mod / 'mod/build/mod.dll'
        dep = [dll, dll] if deployed is None else deployed
        return ss.make_stamp('one', exit_code, spec, args, mod, dep, env or {}, kit)

    def test_closure_follows_imports_and_named_tools(self):
        with tempfile.TemporaryDirectory() as d:
            kit, mod = self.kit(d)
            c = ss.script_closure('one_smoke.py', kit)
            self.assertEqual(sorted(c), ['helper.py', 'one_smoke.py', 'other.py', 'tool.py'])
            self.assertEqual(ss.env_names(c, kit), ['DSKIT_FAST', 'HELPER_LEVEL', 'ONE_GETENV', 'ONE_MODE', 'ONE_STAGE', 'TOOL_FLAG'])

    def test_stamp_content(self):
        with tempfile.TemporaryDirectory() as d:
            kit, mod = self.kit(d)
            s = self.stamp(kit, mod, env={'ONE_MODE': 'x', 'HOME': '/h', 'DS_MOD': '/some/checkout', 'DSKIT_SESSION': 'a'})
            self.assertTrue(s['passed']); self.assertTrue(s['deployed_ok']); self.assertEqual(s['env'], {'ONE_MODE': 'x'})
            self.assertEqual(sorted(s['files']), ['mod/build/mod.dll', 'redirect/build/d3dcompiler_47.dll', 'world/build/openstrand-server.exe'])
            self.assertFalse(self.stamp(kit, mod, exit_code=1)['passed'])
            (mod / 'mod/build/mod.dll').write_bytes(b'MOD1')
            other = Path(d) / 'old.dll'; other.write_bytes(b'OLD')
            self.assertFalse(self.stamp(kit, mod, deployed=[mod / 'mod/build/mod.dll', other])['deployed_ok'])   # a copy held another mod.dll
            self.assertFalse(self.stamp(kit, mod, deployed=[mod / 'mod/build/mod.dll', Path(d) / 'missing.dll'])['deployed_ok'])
            self.assertFalse(self.stamp(kit, mod, deployed=[])['deployed_ok'])

    def test_select_discovers_stamps_under_configured_evidence(self):
        import dsconfig

        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            evidence = root / 'evidence'
            report_dir = evidence / 'one-live'
            report_dir.mkdir(parents=True)
            with mock.patch.object(dsconfig, 'EVIDENCE', evidence):
                self.assertEqual(backlog.notes_dirs({}), [report_dir])
                self.assertEqual(backlog.notes_dirs({'BACKLOG_NOTES': str(root / 'override')}), [])

    def check_reuse_rules(self):
        with tempfile.TemporaryDirectory() as d:
            kit, mod = self.kit(d)
            old = self.stamp(kit, mod)
            now = lambda **kw: self.stamp(kit, mod, **kw)
            self.assertTrue(ss.reusable(old, now()))
            self.assertFalse(ss.reusable(dict(old, passed=False, exit=1), now()), 'a failed run is not reused')
            self.assertFalse(ss.reusable(dict(old, deployed_ok=False), now()), 'copies held another build')
            self.assertFalse(ss.reusable(dict(old, deployed=old['deployed'][:1]), now()), 'older stamp recorded only one copy')
            self.assertFalse(ss.reusable(dict(old, env_keys=None), now()), 'older stamp may omit scenario settings')
            (mod / 'mod/build/mod.dll').write_bytes(b'MOD2')                                  # the DLL changed
            self.assertFalse(ss.reusable(old, now()), 'a changed mod.dll')
            (mod / 'mod/build/mod.dll').write_bytes(b'MOD1')
            (mod / 'world/build/openstrand-server.exe').write_bytes(b'SRV2')
            self.assertFalse(ss.reusable(old, now()), 'a changed server')
            (mod / 'world/build/openstrand-server.exe').write_bytes(b'SRV')
            self.assertFalse(ss.reusable(old, now(args=['--fast'])), 'other arguments')
            self.assertFalse(ss.reusable(old, now(spec='one_smoke.py o --x')), 'another spec')
            self.assertFalse(ss.reusable(old, now(env={'ONE_MODE': 'y'})), 'another environment')
            self.assertFalse(ss.reusable(old, now(env={'ONE_STAGE': 'camp'})), 'a different scenario subset')
            helper = kit / 'helper.py'
            helper.write_text(helper.read_text() + '# edited\n')
            self.assertFalse(ss.reusable(old, now()), 'an edited imported module')
            (kit / 'unrelated.py').write_text('y = 3\n')
            self.assertTrue(ss.reusable(self.stamp(kit, mod), now()), 'a module the script does not use is no reason')

    def test_reuse_rules(self): self.check_reuse_rules()

    def test_reuse_when_unchanged_and_an_unrelated_edit(self):
        with tempfile.TemporaryDirectory() as d:
            kit, mod = self.kit(d)
            old = self.stamp(kit, mod)
            (kit / 'unrelated.py').write_text('y = 3\n')
            self.assertTrue(ss.reusable(old, self.stamp(kit, mod)))

    def test_find_reusable_takes_the_newest_match(self):
        with tempfile.TemporaryDirectory() as d:
            kit, mod = self.kit(d); ev = Path(d) / 'ev'; ev.mkdir()
            good = self.stamp(kit, mod); bad = dict(good, passed=False)
            (ev / 'smoke-a1-one.stamp.json').write_text(json.dumps(good)); (ev / 'smoke-a2-one.stamp.json').write_text(json.dumps(good))
            (ev / 'smoke-a3-one.stamp.json').write_text(json.dumps(bad)); (ev / 'smoke-a4-one.stamp.json').write_text('{ not json')
            (ev / 'smoke-a5-other.stamp.json').write_text(json.dumps(good))
            os.utime(ev / 'smoke-a1-one.stamp.json', (1, 1)); os.utime(ev / 'smoke-a2-one.stamp.json', (5, 5)); os.utime(ev / 'smoke-a3-one.stamp.json', (9, 9))
            self.assertEqual(ss.find_reusable('one', self.stamp(kit, mod), [ev]).name, 'smoke-a2-one.stamp.json')
            self.assertIsNone(ss.find_reusable('none', self.stamp(kit, mod), [ev]))
            self.assertIsNone(ss.find_reusable('one', self.stamp(kit, mod), [Path(d) / 'missing']))

    def test_stamp_command_writes_beside_the_report(self):
        with tempfile.TemporaryDirectory() as d:
            kit, mod = self.kit(d); report = Path(d) / 'smoke-t1-one.json'; report.write_text('{"pass": true}')
            ss.stamp_main(['x'] if False else [str(report), 'one', '0', '--spec', 'one_smoke.py o', '--mod', str(mod), '--deployed', str(mod / 'mod/build/mod.dll'), '--', '--fast', 'x'],
                          environ={'DSKIT_FAST': '1'})
            doc = json.loads((Path(d) / 'smoke-t1-one.stamp.json').read_text())
            self.assertEqual((doc['smoke'], doc['args'], doc['passed'], doc['env']), ('one', ['--fast', 'x'], True, {'DSKIT_FAST': '1'}))
            self.assertEqual(report.read_text(), '{"pass": true}')               # the report itself is untouched
            with self.assertRaises(ss.Refused): ss.stamp_main([str(report), 'one'])

    def test_mutant_reuse_ignores_a_changed_dll_is_caught(self):
        real = ss.reusable
        def blind(old, now):
            return real(old, dict(now, files=old.get('files')))
        with mock.patch.object(ss, 'reusable', blind):
            expect_mutant_caught(self, self.check_reuse_rules)

    def test_mutant_reuse_ignores_the_arguments_is_caught(self):
        real = ss.reusable
        with mock.patch.object(ss, 'reusable', lambda old, now: real(old, dict(now, args=old.get('args')))):
            expect_mutant_caught(self, self.check_reuse_rules)

    def test_mutant_reuse_ignores_the_script_is_caught(self):
        real = ss.reusable
        with mock.patch.object(ss, 'reusable', lambda old, now: real(old, dict(now, script=old.get('script')))):
            expect_mutant_caught(self, self.check_reuse_rules)

    def test_mutant_reuse_accepts_a_failed_run_is_caught(self):
        real = ss.reusable
        with mock.patch.object(ss, 'reusable', lambda old, now: real(dict(old, passed=True), now)):
            expect_mutant_caught(self, self.check_reuse_rules)

    def test_mutant_reuse_accepts_one_copy_is_caught(self):
        real = ss.reusable

        def use_one_copy(old, now):
            if len(old.get('deployed', [])) == 1:
                old = dict(old, deployed=old['deployed'] * 2)
            return real(old, now)

        with mock.patch.object(ss, 'reusable', use_one_copy):
            expect_mutant_caught(self, self.check_reuse_rules)

    def test_mutant_reuse_ignores_unrecorded_environment_keys_is_caught(self):
        real = ss.reusable
        with mock.patch.object(ss, 'reusable', lambda old, now: real(dict(old, env_keys=now['env_keys']), now)):
            expect_mutant_caught(self, self.check_reuse_rules)


class Check(unittest.TestCase):
    def check_meta(self):
        with tempfile.TemporaryDirectory() as d:
            kit = Path(d)
            for s in ('alpha_smoke.py', 'beta_smoke.py', 'gamma_smoke.py', 'delta_smoke.py', 'slowall_smoke.py', 'lab_probe.py'): (kit / s).write_text('')
            m = ss.parse_map(MAP)
            files = ['mod/a.cpp', 'docs/x.md', 'mod/a_test.cpp']
            self.assertEqual(ss.check(m, TABLE, files, kit), [])
            bad = ss.check(m, dict(TABLE, orphan='orphan_smoke.py o'), files, kit)                     # a smoke that names no coverage
            self.assertTrue(any('orphan: no "smoke" line' in b for b in bad), bad)
            bad = ss.check(ss.parse_map(MAP + 'smoke ghost covers: core\n'), TABLE, files, kit)       # a line for a smoke that is gone
            self.assertTrue(any('ghost: in the area map but not in dskit SMOKE' in b for b in bad), bad)
            nosigns = MAP.replace('slowall covers: core cargo ledger signs kit-live', 'slowall covers: core cargo ledger kit-live')
            bad = ss.check(ss.parse_map(nosigns.replace('smoke delta  covers: signs', 'smoke delta  covers: core')), TABLE, files, kit)
            self.assertTrue(any('area signs: no smoke' in b for b in bad), bad)                      # an area no smoke covers
            bad = ss.check(m, TABLE, files + ['world/api.cpp'], kit)                                   # a file no rule maps
            self.assertTrue(any('file world/api.cpp' in b for b in bad), bad)
            bad = ss.check(m, TABLE, files, Path(d) / 'empty')                                         # scripts missing
            self.assertTrue(any('script alpha_smoke.py is not in the kit' in b for b in bad), bad)
            bad = ss.check(ss.parse_map(nosigns.replace('smoke delta  covers: signs  ', 'smoke delta  covers: signs select: probe')), TABLE, files, kit)
            self.assertTrue(any('area signs' in b for b in bad), bad)                                  # a probe does not cover

    def test_meta_check(self): self.check_meta()

    def test_mutant_check_ignores_a_smoke_without_coverage_is_caught(self):
        real = ss.check
        def lax(m, table, files, kit=ss.KIT): return real(m, {k: v for k, v in table.items() if k in m['smokes']}, files, kit)
        with mock.patch.object(ss, 'check', lax):
            expect_mutant_caught(self, self.check_meta)

    def test_mutant_check_ignores_unmapped_files_is_caught(self):
        real = ss.check
        with mock.patch.object(ss, 'check', lambda m, table, files, kit=ss.KIT: real(m, table, [f for f in files if not f.startswith('world/')], kit)):
            expect_mutant_caught(self, self.check_meta)


class Real(unittest.TestCase):
    """The shipped map against the shipped dskit and this checkout's tracked files."""
    def test_shipped_map(self):
        m = ss.parse_map(ss.AREAS_FILE.read_text())
        self.assertEqual(m['errors'], [])
        table = backlog.smoke_table()
        import modref
        root = modref.mod_checkout()
        files = subprocess.run(['git', '-C', str(root), 'ls-files'], capture_output=True, text=True).stdout.split()
        self.assertEqual(ss.check(m, table, files) if files else [], [])

    def test_a_change_to_a_smoke_script_selects_that_smoke(self):
        m = ss.parse_map(ss.AREAS_FILE.read_text()); table = backlog.smoke_table()
        r = ss.select(m, [entry('tools/dskit/kit/bosses_smoke.py')], table)
        self.assertIn('bosses', r['run'])


class Command(unittest.TestCase):
    def test_select_main_with_a_diff_file_and_a_reused_pass(self):
        with tempfile.TemporaryDirectory() as d:
            d = Path(d)
            (d / 'areas.txt').write_text(MAP)
            (d / 'change.diff').write_text('diff --git a/mod/ledger.cpp b/mod/ledger.cpp\n--- a/mod/ledger.cpp\n+++ b/mod/ledger.cpp\n@@ -1 +1 @@\n-a\n+b\n')
            root = d / 'checkout'; (root / 'mod/build').mkdir(parents=True); (root / 'mod/build/mod.dll').write_bytes(b'M')
            out = []
            env = dict(os.environ, BACKLOG_NOTES=str(d / 'notes'))
            run = lambda *extra: ss.select_main(['--diff-file', str(d / 'change.diff'), '--tag', 'q', *extra], out.append, env, str(root), TABLE, d / 'areas.txt', {}, [d / 'ev'])
            self.assertEqual(run(), 0)
            self.assertIn('dskit smoke beta q-beta', '\n'.join(out))
            ev = d / 'ev'; ev.mkdir()
            with mock.patch.object(ss, 'script_closure', lambda script, kit=None: {script: 'h'}):   # no kit scripts in this fake
                dll = root / 'mod/build/mod.dll'
                stamp = ss.make_stamp('beta', 0, 'beta_smoke.py b', [], root, [dll, dll], {})
                (ev / 'smoke-x-beta.stamp.json').write_text(json.dumps(stamp))
                out.clear()
                self.assertEqual(run(), 0)
            text = '\n'.join(out)
            self.assertIn('reused: beta', text); self.assertNotIn('dskit smoke beta', text)
            out.clear(); self.assertEqual(run('--no-reuse'), 0); self.assertIn('dskit smoke beta', '\n'.join(out))
            out.clear(); self.assertEqual(run('--json'), 0); self.assertEqual(json.loads('\n'.join(out))['run'], ['beta'])
            with self.assertRaises(ss.Refused): run('--bogus')


if __name__ == '__main__': unittest.main()
