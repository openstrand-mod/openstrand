#!/usr/bin/env python3
"""test_par: the game-free tests of every suite side by side, JOBS at a time, with one summary.

    python3 tools/test_par.py [--jobs N] [--changed] [--suites base,mod,...] [--list] [--keys] [--no-build]

    make test-par JOBS=3          everything
    make test-changed             only the units whose own inputs changed since they last passed (tools/test_cache.py)
    make test-quick               test-changed with MUTANT_SAMPLE=0.2

Every test target of the mod, the world and the launcher (their `test` rules list one target each; an aggregate that
only lists parts counts as its parts), the steps of `test-base` (one target each) and `test-core` is a unit. First the files the units share (fake.so, the server, the swarm
tool) are built once, JOBS compilers at a time, so no two units build the same file. Then the units run longest first
(from the times of earlier runs in $OPENSTRAND_TESTCACHE/../testtimes.json), at most JOBS at once, and a unit is not
started while less than TEST_PAR_MIN_FREE_MB (default 3000) of memory is available unless it would be the only one
running. Ports come from tools/testports.py, so units never collide. Each unit's output goes to its own log; the summary
lists every failure with the tail of its log and the exit status is 1 when anything failed.

TEST_WRAP is a command put in front of every build and unit (for example a scheduler that limits heavy jobs); it is
split like a shell command line. MUTANT_JOBS defaults to the machine's threads divided by the units running (2 to 8). FORCE=1 runs even unchanged suites.

Every unit that passes is recorded under its own key (test_cache.unit_keys: its commands from `make -n -B`, the sources
they name with their includes and imports, the suite's data files), and every suite whose units all passed under the
suite's key. --changed skips an unchanged suite whole, and in a changed suite runs only the units whose own key has no
recorded pass; the shared build then builds only what those units need.
"""
import argparse
import json
import os
import re
import shlex
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_shard  # noqa: E402
import test_cache  # noqa: E402

DEFAULT_SECONDS = 90
BASE_SUITE = {'base-common': 'common', 'base-redirect': 'redirect', 'base-dist': 'dist'}
# Run by the mod's own test list too (build/discovery-test would be built twice at once).
BASE_SKIP = {'base-discovery'}
# Built once up front when their suite runs, whichever unit needs them.
# Targets with no recipe that only list parts (game-thread-test-N, ...) and other tests: their prerequisites run as units
# instead (running the aggregate too would repeat every part).
AGGREGATES = {'game-thread-test', 'pytest-cases_group', 'launcher-mutants-test'}
SHARED = {'world': ['build/openstrand-server'], 'mod': ['build/coop-swarm'], 'launcher': ['../world/build/openstrand-server', '../mod/build/coop-swarm']}


UNIT_SECONDS = int(os.environ.get('UNIT_SECONDS') or 9000)   # a unit that hangs ends the wait here; a slow machine needs well over an hour for the longest (its mutants are built one by one)


def times_path():
    return test_cache.cache_dir().parent / 'testtimes.json'


def load_times():
    try:
        return json.loads(times_path().read_text())
    except (OSError, ValueError):
        return {}


def save_times(times):
    path = times_path()
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_name(f'.{path.name}.{os.getpid()}')
    tmp.write_text(json.dumps(times, indent=1, sort_keys=True))
    os.replace(tmp, path)


def units_of(suite):
    """[(unit name, make directory, make target)] for a suite."""
    if suite in ('base', 'common', 'redirect', 'dist'):
        steps = make_shard.prerequisites(str(ROOT), 'test-base')
        return [(t, '.', t) for t in steps if t not in BASE_SKIP and BASE_SUITE.get(t, 'base') == suite]
    if suite == 'core':
        return [('core', '.', 'test-core')]
    targets = expand(suite, make_shard.prerequisites(str(ROOT / suite), 'test'))
    return [(f'{suite}/{t}', suite, t) for t in targets]


def expand(suite, targets):
    """The targets with every aggregate replaced by the targets it lists (built files left out: the units build them),
    each once, in order."""
    out = []
    for t in targets:
        more = expand(suite, [d for d in make_shard.prerequisites(str(ROOT / suite), t) if '/' not in d]) if t in AGGREGATES else [t]
        out += [m for m in more if m not in out]
    return out


def command(directory, target):
    return ['make', '--no-print-directory', '-C', str(ROOT / directory), target]


def shared_targets(suite, seeds=None):
    """The file targets under a suite's test rule (or under the SEEDS targets only), so they are built once before the units run."""
    directory = ROOT / suite
    db = subprocess.run(['make', '--no-print-directory', '-C', str(directory), '-pq', 'test', 'MAKE=true'], capture_output=True, text=True).stdout.splitlines()
    start = db.index('# Files') if '# Files' in db else 0
    phony, rules, recipe = set(), {}, set()
    for i, line in enumerate(db[start:], start):
        if line.startswith('.PHONY:'):
            phony.update(line.split()[1:])
        m = re.match(r'^([^\s#:=%$][^:=]*):(?!=|:)(.*)$', line)
        if m and not line.startswith('\t'):
            deps = m.group(2).split('|')[0].split()
            for target in m.group(1).split():
                rules.setdefault(target, set()).update(deps)
                if any('recipe to execute' in x for x in db[i + 1:i + 8]):
                    recipe.add(target)
    seeds = set(make_shard.prerequisites(str(directory), 'test') if seeds is None else seeds)
    seen, todo, out = set(), list(seeds), []
    while todo:
        t = todo.pop()
        if t in seen:
            continue
        seen.add(t)
        todo.extend(rules.get(t, ()))
        if t in recipe and t not in phony and t not in seeds and '/' in t and t != 'build/':
            out.append(t)
    return sorted(out)


def child_env():
    """The environment for make: without the flags and command-line variables of the make that started this (a
    `make test-par JOBS=3` would otherwise override the JOBS the world's Makefile defines, and its -j would be shared)."""
    env = {k: v for k, v in os.environ.items() if k not in ('MAKEFLAGS', 'MFLAGS', 'MAKELEVEL', 'MAKEOVERRIDES', 'JOBS')}
    return env


def mem_available_mb():
    try:
        for line in open('/proc/meminfo'):
            if line.startswith('MemAvailable:'):
                return int(line.split()[1]) // 1024
    except OSError:
        pass
    return 1 << 30


class Runner:
    def __init__(self, units, jobs, wrap, logdir, times, unit_keys=None):
        self.queue, self.jobs, self.wrap, self.logdir, self.times = list(units), jobs, wrap, logdir, times
        self.unit_keys = unit_keys or {}
        self.total, self.done, self.results, self.running = len(units), 0, [], 0
        self.lock = threading.Lock()
        self.min_free = int(os.environ.get('TEST_PAR_MIN_FREE_MB', '3000'))
        self.env = child_env()

    def next_unit(self):
        waited = 0
        while True:
            with self.lock:
                if not self.queue:
                    return None
                if self.running == 0 or mem_available_mb() >= self.min_free or waited > 900:
                    self.running += 1
                    return self.queue.pop(0)
            time.sleep(3)
            waited += 3

    def work(self):
        while (unit := self.next_unit()):
            name, directory, target = unit[:3]
            env = dict(self.env)
            if 'MUTANT_JOBS' not in os.environ:  # the machine's threads shared by the units running now
                env['MUTANT_JOBS'] = str(max(2, min(8, (os.cpu_count() or 4) // max(1, self.running))))
            log = self.logdir / (name.replace('/', '__') + '.log')
            began = time.monotonic()
            with open(log, 'w') as out:
                try:
                    code = subprocess.run(self.wrap + command(directory, target),
                                          stdout=out, stderr=subprocess.STDOUT, env=env, timeout=UNIT_SECONDS, stdin=subprocess.DEVNULL).returncode
                except subprocess.TimeoutExpired:
                    code = 124
            took = time.monotonic() - began
            with self.lock:
                self.running -= 1
                self.done += 1
                self.results.append((name, code, took, log))
                if code == 0:  # kept as they come in, so an interrupted run still teaches the next one
                    self.times[name] = round(took, 1)
                    if name in self.unit_keys:
                        test_cache.record(test_cache.unit_record_name(name), self.unit_keys[name])
                    merged = load_times()
                    merged.update(self.times)
                    save_times(merged)
                print(f'[{self.done:3}/{self.total}] {"PASS" if code == 0 else "FAIL"} {name} {took:.0f}s', flush=True)

    def run(self):
        threads = [threading.Thread(target=self.work) for _ in range(self.jobs)]
        for t in threads:
            t.start()
        for t in threads:
            t.join()
        return self.results


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--jobs', type=int, default=int(os.environ.get('JOBS') or 3))
    ap.add_argument('--changed', action='store_true', help='skip suites and units whose inputs are unchanged since they passed')
    ap.add_argument('--suites', default=','.join(test_cache.SUITES))
    ap.add_argument('--list', action='store_true')
    ap.add_argument('--keys', action='store_true', help="print each unit's key and how many files it reads, run nothing")
    ap.add_argument('--no-build', action='store_true')
    a = ap.parse_args()
    clean = child_env()  # the rules below are read without the starting make's command-line variables
    os.environ.clear()
    os.environ.update(clean)
    suites = [s for s in a.suites.split(',') if s]
    wrap = shlex.split(os.environ.get('TEST_WRAP', ''))
    started = time.monotonic()

    # Keys are taken before anything runs, and every suite whose units all pass is recorded (a plain test-par too), so
    # the next test-changed skips it.
    plan = test_cache.plan(suites, force=not a.changed or None)
    keys = {s: plan[s][2] for s in suites}
    if a.changed:
        for s in suites:
            print(f'{"RUN " if plan[s][0] else "SKIP"} {s}: {plan[s][1]}')
        suites = [s for s in suites if plan[s][0]]
    units = [(*u, s) for s in suites for u in units_of(s)]
    if a.keys:
        for n, (key, count, lists) in test_cache.unit_keys(units).items():
            print(f'{n} {key} {count} files{" (whole suite: lists code folders)" if lists else ""}')
        return 0
    # Every unit's own key (test_cache.unit_keys): a passing unit is recorded under it, and test-changed runs only the
    # units of a changed suite whose own inputs changed.
    began = time.monotonic()
    ukeys = {n: k[0] for n, k in test_cache.unit_keys(units).items()} if units else {}
    cached = set()
    if a.changed and units:
        uplan = test_cache.plan_units(units, keys={n: (ukeys[n], 0, False) for n in ukeys})
        cached = {n for n, (run, _, _) in uplan.items() if not run}
        for s in suites:
            names = [u[0] for u in units if u[3] == s]
            todo = [n for n in names if n not in cached]
            print(f'  {s}: {len(todo)} of {len(names)} units changed' + (': ' + ' '.join(todo) if 0 < len(todo) <= 40 else ''))
        print(f'  (unit keys in {time.monotonic() - began:.0f}s)')
    every = units
    units = [u for u in units if u[0] not in cached]
    if a.list:
        for u in units:
            print(*u)
        return 0
    if not units:
        for s in suites:   # every unit unchanged since its pass: so is the suite
            test_cache.record(s, keys[s])
        print('nothing to run')
        return 0

    jobs = max(1, a.jobs)
    if not a.no_build:
        for directory in [d for d in ('mod', 'world', 'launcher') if d in {u[3] for u in units}]:
            mine = [u[2] for u in units if u[3] == directory]
            targets = shared_targets(directory, mine)
            targets += [t for t in SHARED[directory] if t not in targets and not cached]
            if not targets:
                continue
            print(f'building {len(targets)} shared files in {directory} ...', flush=True)
            began = time.monotonic()
            build_log = Path(tempfile.gettempdir()) / f'openstrand-testpar-build-{directory}.log'
            with open(build_log, 'w') as out:
                r = subprocess.run(wrap + ['make', '--no-print-directory', '-C', str(ROOT / directory), f'-j{jobs}', '-k', *targets],
                                   stdout=out, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, env=child_env())
            if r.returncode:
                print(f'the shared build in {directory} failed (units below will show why); see {build_log}')
            print(f'  built in {time.monotonic() - began:.0f}s', flush=True)

    times = load_times()
    units.sort(key=lambda u: -times.get(u[0], DEFAULT_SECONDS))
    logdir = Path(tempfile.mkdtemp(prefix='openstrand-testpar-'))
    print(f'{len(units)} units, {jobs} at a time, logs in {logdir}', flush=True)
    runner = Runner(units, jobs, wrap, logdir, times, ukeys)
    results = runner.run()
    old = load_times()
    old.update(runner.times)
    save_times(old)

    failed = [r for r in results if r[1] != 0]
    status = {r[0]: r[1] for r in results}
    status.update({n: 0 for n in cached})   # unchanged since a recorded pass
    for s in suites:
        if all(status.get(u[0]) == 0 for u in every if u[3] == s):
            test_cache.record(s, keys[s])
    print('\n==== summary ====')
    for name, code, took, log in sorted(failed):
        print(f'FAIL {name} (exit {code}, {took:.0f}s), end of {log}:')
        print('    ' + '\n    '.join(log.read_text(errors='replace').splitlines()[-25:]))
    slow = sorted(results, key=lambda r: -r[2])[:5]
    print('slowest: ' + ', '.join(f'{r[0]} {r[2]:.0f}s' for r in slow))
    wall = time.monotonic() - started
    print(f'{len(results) - len(failed)} passed, {len(failed)} failed of {len(results)} units in {wall / 60:.1f} min wall '
          f'({sum(r[2] for r in results) / 60:.1f} min of unit time)')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
