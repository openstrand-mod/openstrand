#!/usr/bin/env python3
"""Run the game-free unit tests (tools/dskit/tests) in parallel worker processes.

    runtests.py                  every test, -j4 worker processes
    runtests.py -j 3 -k warm     three workers, only tests whose id contains "warm" (substring or fnmatch pattern)
    runtests.py --changed        only the modules the files under tools/dskit changed against main (and uncommitted) can affect
    runtests.py --changed HEAD~3 ... against another ref
    runtests.py --list           the units that would run, with their last known duration

The unit of work is one TestCase class (a module with no recognisable class runs whole), started longest first from the
durations of the previous run, so one slow module does not hold the others back. Each unit is its own Python process with
its own TMPDIR, so tests that use temp folders or change os.environ cannot collide. The suite uses no fixed ports (the
fast-kit ports in the tests are fake numbers) and no shared paths; the one build folder (mod/build) belongs to a single
class, ModTests, which stays in one process. Output of passing tests is hidden, failures print with their tracebacks.
Exit status: 0 all passed, 1 a test failed or errored, 2 usage error."""
import argparse
import ast
import fnmatch
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
import unittest
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]          # the kit root: tools/dskit
TESTS = ROOT / 'tests'
MAX_JOBS = 4                                         # a modest default: each unit is a Python process
UNIT_TIMEOUT = 1200
CACHE = Path(os.environ.get('XDG_CACHE_HOME', Path.home() / '.cache')) / 'dskit-runtests' / 'durations.json'
CODE_SUFFIXES = {'.py', '.sh', '.json', '.h', '.cpp', '.c', '.ps1', '.txt'}


# ---------------------------------------------------------------- discovery

def classes_of(path):
    """TestCase classes of a test module, found without importing it. Whole-module unit [None] when unsure."""
    source = path.read_text()
    if 'load_tests' in source or 'def suite(' in source:
        return [None]
    tree = ast.parse(source)
    found = {}
    for node in tree.body:
        if isinstance(node, ast.ClassDef):
            bases = [ast.unparse(b) for b in node.bases]
            own = any(isinstance(n, (ast.FunctionDef, ast.AsyncFunctionDef)) and n.name.startswith('test') for n in node.body)
            found[node.name] = (bases, own)
    units = []
    for name, (bases, own) in found.items():
        inherits = any(b.endswith('TestCase') or (b in found and found[b][1]) for b in bases)
        if own or inherits:
            if own or any(b.endswith('TestCase') for b in bases) or inherits:
                units.append(name)
    return units or [None]


def discover():
    """[(unit id, module, class or None)], in file order."""
    units = []
    for path in sorted(TESTS.glob('test_*.py')):
        for cls in classes_of(path):
            units.append((f'{path.stem}.{cls}' if cls else path.stem, path.stem, cls))
    return units


# ---------------------------------------------------------------- --changed

def changed_files(ref):
    """The files changed against REF (and uncommitted), relative to ROOT: only those under tools/dskit count."""
    top = subprocess.run(['git', '-C', str(ROOT), 'rev-parse', '--show-toplevel'], capture_output=True, text=True, check=True).stdout.strip()
    if subprocess.run(['git', '-C', top, 'rev-parse', '--verify', '--quiet', ref + '^{commit}'], capture_output=True).returncode and ref == 'main':
        ref = 'origin/main'                            # a clone with no local main
    names = set()
    for args in (['diff', '--name-only', f'{ref}...HEAD'], ['diff', '--name-only', 'HEAD'], ['ls-files', '--others', '--exclude-standard']):
        r = subprocess.run(['git', '-C', top, *args], capture_output=True, text=True)
        if r.returncode:
            return None
        names.update(r.stdout.split())
    out = []
    for name in sorted(names):
        try:
            out.append((Path(top) / name).resolve().relative_to(ROOT))
        except ValueError:
            continue        # outside tools/dskit: not covered by these tests
    return out


def affected_modules(ref, modules):
    """Test modules a change against REF can affect, or None for 'run everything'."""
    files = changed_files(ref)
    if files is None:
        return None
    importers = {}      # stem -> stems of the sibling .py files that import it
    for path in list(ROOT.glob('*.py')) + list((ROOT / 'kit').glob('*.py')):
        try:
            tree = ast.parse(path.read_text())
        except (SyntaxError, UnicodeDecodeError):
            continue
        for node in ast.walk(tree):
            names = [a.name for a in node.names] if isinstance(node, ast.Import) else [node.module or ''] if isinstance(node, ast.ImportFrom) else []
            for name in names:
                importers.setdefault(name.split('.')[0], set()).add(path.stem)
    texts = {m: (TESTS / f'{m}.py').read_text() for m in modules}
    picked = set()
    for rel in files:
        if rel.name == 'runtests.py' or (rel.suffix not in CODE_SUFFIXES and rel.name not in ('dskit', 'Makefile')):
            continue                                    # notes, pictures: no test can depend on them
        if rel.parts[0] == 'tests':
            if rel.name.startswith('test_') and rel.stem in modules:
                picked.add(rel.stem)
                continue
            if rel.parts[1:2] == ('fixtures',) or not rel.name.startswith('test_'):
                return None                             # shared helper or fixture: unsure
            continue
        stems, todo = set(), [rel.stem]
        while todo:                                     # the file, then whoever imports it, and so on
            stem = todo.pop()
            if stem not in stems:
                stems.add(stem)
                todo.extend(importers.get(stem, ()))
        hits = {m for m in modules if m == f'test_{rel.stem}' or any(re.search(rf'(?<![\w]){re.escape(s)}(?![\w])', texts[m]) for s in stems)}
        if not hits:
            return None                                 # code nothing mentions: unsure
        picked |= hits
    return picked


# ---------------------------------------------------------------- worker

def worker(unit, pattern, out_path):
    """Run one unit in this process; write {tests: [[id, seconds, outcome]], failures: [text]} to out_path."""
    sys.path.insert(0, str(TESTS))
    os.chdir(TESTS)
    module, _, cls = unit.partition('.')
    name = f'{module}.{cls}' if cls else module
    suite = unittest.defaultTestLoader.loadTestsFromName(name)

    def flat(s):
        for t in s:
            yield from flat(t) if isinstance(t, unittest.TestSuite) else [t]
    tests = [t for t in flat(suite) if matches(t.id(), pattern)]
    times, outcome = {}, {}

    class Result(unittest.TextTestResult):
        def startTest(self, test):
            times[test.id()] = time.monotonic()
            super().startTest(test)

        def stopTest(self, test):
            times[test.id()] = time.monotonic() - times[test.id()]
            super().stopTest(test)

        def addSkip(self, test, reason):
            outcome[test.id()] = 'skip'
            super().addSkip(test, reason)

    result = unittest.TextTestRunner(stream=open(os.devnull, 'w'), resultclass=Result, buffer=True).run(unittest.TestSuite(tests))
    failures = []
    for kind, rows in (('FAIL', result.failures), ('ERROR', result.errors)):
        for test, text in rows:
            outcome[test.id()] = kind
            failures.append(f'{kind}: {test.id()}\n{text}')
    json.dump(dict(tests=[[t.id(), times.get(t.id(), 0.0), outcome.get(t.id(), 'ok')] for t in tests], failures=failures),
              open(out_path, 'w'))


def matches(test_id, pattern):
    if not pattern:
        return True
    return fnmatch.fnmatchcase(test_id, pattern) if any(c in pattern for c in '*?[') else pattern in test_id


# ---------------------------------------------------------------- parent

def run_unit(unit, pattern, scratch):
    work = scratch / unit
    work.mkdir()
    tmp = work / 'tmp'
    tmp.mkdir()
    out = work / 'result.json'
    env = dict(os.environ, TMPDIR=str(tmp), PYTHONDONTWRITEBYTECODE='1', PYTHONHASHSEED='0')
    began = time.monotonic()
    try:
        r = subprocess.run([sys.executable, '-B', str(Path(__file__).resolve()), '--worker', unit, '--result', str(out)]
                           + (['-k', pattern] if pattern else []), env=env, capture_output=True, text=True, timeout=UNIT_TIMEOUT)
        data = json.loads(out.read_text()) if out.exists() else None
        if data is None:
            data = dict(tests=[], failures=[f'ERROR: {unit} (the worker died, exit {r.returncode})\n{r.stdout}{r.stderr}'])
    except subprocess.TimeoutExpired:
        data = dict(tests=[], failures=[f'ERROR: {unit} (no result after {UNIT_TIMEOUT} s)'])
    data['unit'], data['seconds'] = unit, time.monotonic() - began
    return data


def load_cache():
    try:
        return json.loads(CACHE.read_text())
    except (OSError, ValueError):
        return {}


def main(argv=None):
    ap = argparse.ArgumentParser(description='Run the game-free unit tests in parallel.')
    ap.add_argument('-j', '--jobs', type=int, default=MAX_JOBS, help=f'worker processes (default {MAX_JOBS})')
    ap.add_argument('-k', dest='pattern', help='only tests whose id contains this text (or matches this fnmatch pattern)')
    ap.add_argument('--changed', nargs='?', const='main', metavar='REF', help='only modules affected by files changed against REF (default main)')
    ap.add_argument('--list', action='store_true', help='list the units and their last durations, run nothing')
    ap.add_argument('--worker', help=argparse.SUPPRESS)
    ap.add_argument('--result', help=argparse.SUPPRESS)
    args = ap.parse_args(argv)
    if args.worker:
        worker(args.worker, args.pattern, args.result)
        return 0
    if args.jobs < 1:
        ap.error('-j must be at least 1')

    units = discover()
    note = ''
    if args.changed is not None:
        picked = affected_modules(args.changed, {m for _, m, _ in units})
        if picked is None:
            note = f' (--changed {args.changed}: not sure what is affected, running everything)'
        else:
            units = [u for u in units if u[1] in picked]
            note = f' (--changed {args.changed}: {len(picked)} module(s))'
    cache = load_cache()
    units.sort(key=lambda u: -cache.get(u[0], 5.0))        # longest first; unknown units count as 5 s
    if args.list:
        for uid, _, _ in units:
            print(f'{cache.get(uid, float("nan")):7.1f}  {uid}')
        return 0
    if not units:
        print('nothing to run' + note)
        return 0

    scratch = Path(tempfile.mkdtemp(prefix='runtests-'))
    began = time.monotonic()
    results = []
    print(f'{len(units)} units, {min(args.jobs, len(units))} workers{note}', flush=True)
    try:
        with ThreadPoolExecutor(min(args.jobs, len(units))) as pool:
            for data in pool.map(lambda u: run_unit(u[0], args.pattern, scratch), units):
                results.append(data)
                bad = len(data['failures'])
                print(f"  {'FAIL' if bad else 'ok  '} {data['seconds']:6.1f}s {len(data['tests']):4d} tests  {data['unit']}", flush=True)
    finally:
        shutil.rmtree(scratch, ignore_errors=True)
    wall = time.monotonic() - began

    tests = [t for r in results for t in r['tests']]
    failures = [f for r in results for f in r['failures']]
    for text in failures:
        print('\n' + '=' * 70 + '\n' + text.rstrip())
    if not args.pattern and args.changed is None:
        cache = {r['unit']: round(r['seconds'], 2) for r in results}
    else:
        cache.update({r['unit']: round(r['seconds'], 2) for r in results if r['tests'] or not args.pattern})
    try:
        CACHE.parent.mkdir(parents=True, exist_ok=True)
        CACHE.write_text(json.dumps(cache, indent=0))
    except OSError:
        pass
    print('\nslowest tests:')
    for tid, seconds, _ in sorted(tests, key=lambda t: -t[1])[:10]:
        print(f'  {seconds:6.1f}s  {tid}')
    skipped = sum(1 for t in tests if t[2] == 'skip')
    print(f"\n{len(tests)} tests, {len(failures)} failed or errored, {skipped} skipped, "
          f"{wall:.1f} s wall ({sum(r['seconds'] for r in results):.0f} s of work in {min(args.jobs, len(units))} workers)")
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
