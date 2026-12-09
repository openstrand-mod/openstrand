#!/usr/bin/env python3
"""test_cache: skip a game-free test suite when nothing it reads has changed since it last passed.

    python3 tools/test_cache.py plan [--force] [SUITE...]   print each suite as RUN or SKIP, with the reason
    python3 tools/test_cache.py record SUITE...             remember that these suites just passed
    python3 tools/test_cache.py key SUITE                   print the suite's cache key
    python3 tools/test_cache.py suites                      list the suites and the paths each one reads

The key of a suite is a SHA-256 over (1) the name and the content hash of every file under the suite's paths, tracked
or untracked but not ignored, uncommitted edits included, (2) the version lines of the tools it builds and runs with
(compilers, python, node), and (3) the settings that change what the tests do (MUTANT_SAMPLE, MUTANT_SEED, MUTANT_BASE).
A suite is skipped when a pass is recorded under the same key. A pass of the full mutant sweep also covers a sampled
run, never the other way round. Records live in $OPENSTRAND_TESTCACHE (default ~/.cache/openstrand/testcache), one
file per suite and key; only passes are recorded. FORCE=1 in the environment (or --force) runs everything.

The paths are deliberately generous: a suite lists every folder whose sources, headers or fixtures it compiles or reads.
Add a path here when a suite starts reading one; a missing path is a wrong skip, an extra one only a rerun.
"""
import hashlib
import json
import os
import re
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
FULL = 'full'
SETTINGS = ('MUTANT_SAMPLE', 'MUTANT_SEED', 'MUTANT_BASE')

COMMON = ['Makefile', 'tools', 'vendor', 'common']
SUITES = {
    # The repository's own scripts: status generation, diagnostics, objcache, saves, find_message_calls, analyse_presence.
    'base': dict(paths=['Makefile', 'tools', 'data', 'docs', 'STATUS.md', 'mod/*.py', 'mod/*.txt', 'launcher/testsaves*', 'launcher/saves*'],
                 tools=['python3']),
    'common': dict(paths=COMMON + ['core', 'redirect', 'mod/*.h'], tools=['g++', 'python3']),
    'core': dict(paths=COMMON + ['core', 'mod/*.h', 'mod/mutants.py'], tools=['g++', 'python3']),
    'redirect': dict(paths=COMMON + ['redirect', 'mod/*.h', 'mod/config.cpp', 'mod/mutants.py', 'mod/objcache*'],
                     tools=['g++', 'mingw', 'python3']),
    'dist': dict(paths=COMMON + ['dist', 'install', 'redirect/*.h', 'mod/*.h'], tools=['g++', 'python3']),
    'mod': dict(paths=COMMON + ['mod', 'core', 'world', 'launcher/saves*', 'launcher/voice_wire.h', 'redirect', 'docs/reference'],
                tools=['g++', 'mingw', 'python3']),
    'launcher': dict(paths=COMMON + ['launcher', 'world', 'mod', 'core', 'redirect', 'dist', 'docs/reference'],
                     tools=['g++', 'mingw', 'python3']),
    'world': dict(paths=COMMON + ['world', 'directory', 'mod', 'core', 'launcher', 'redirect', 'docs/reference', 'docs/ROUTES.md',
                                  'docs/COLLECTIONS.md'],
                  tools=['g++', 'mingw', 'python3', 'node']),
}
TOOL_VERSION = {'g++': ['g++', '--version'], 'python3': ['python3', '--version'], 'node': ['node', '--version'],
                'mingw': ['x86_64-w64-mingw32-g++-posix', '--version']}


def cache_dir():
    return Path(os.environ.get('OPENSTRAND_TESTCACHE') or Path.home() / '.cache' / 'openstrand' / 'testcache')


def mode():
    """The settings that change what a run proves; FULL when none is set."""
    parts = [f'{k}={os.environ[k]}' for k in SETTINGS if os.environ.get(k)]
    return ','.join(parts) or FULL


def tool_version(name):
    cmd = TOOL_VERSION[name]
    for candidate in ([cmd, [cmd[0].replace('-posix', '')] + cmd[1:]] if name == 'mingw' else [cmd]):
        try:
            out = subprocess.run(candidate, capture_output=True, text=True, timeout=20)
            return (out.stdout or out.stderr).splitlines()[0].strip() if out.returncode == 0 else 'missing'
        except (OSError, IndexError, subprocess.TimeoutExpired):
            continue
    return 'missing'


def files(paths, root=ROOT):
    """Tracked and untracked (not ignored) files under the pathspecs, sorted; a file deleted in the tree is still listed."""
    out = subprocess.run(['git', '-C', str(root), 'ls-files', '-z', '--cached', '--others', '--exclude-standard', '--', *paths],
                         capture_output=True, check=True).stdout
    return sorted(set(p for p in out.decode().split('\0') if p))


def tree_hash(paths, root=ROOT):
    """Name and content hash of every file under the paths; uncommitted edits count, a deleted file counts as absent."""
    names = [p for p in files(paths, root) if (Path(root) / p).is_file()]
    hashes = []
    if names:
        hashes = subprocess.run(['git', '-C', str(root), 'hash-object', '--stdin-paths'], input='\n'.join(names) + '\n',
                                capture_output=True, text=True, check=True).stdout.split()
    h = hashlib.sha256()
    for name, digest in zip(names, hashes):
        h.update(f'{name}\0{digest}\n'.encode())
    return h.hexdigest(), len(names)


def suite_key(name, root=ROOT, versions=None):
    suite = SUITES[name]
    digest, count = tree_hash(suite['paths'], root)
    h = hashlib.sha256(digest.encode())
    for tool in suite['tools']:
        h.update(f'\n{tool}={versions[tool] if versions else tool_version(tool)}'.encode())
    return h.hexdigest()[:24], count


def record_path(name, key, how):
    return cache_dir() / name / f'{key}.{how}'


def lookup(name, key):
    """The recorded pass that covers this run, or None: the same settings, or a full pass."""
    for how in dict.fromkeys([mode(), FULL]):
        path = record_path(name, key, how)
        if path.is_file():
            return json.loads(path.read_text() or '{}') | {'how': how}
    return None


def record(name, key):
    path = record_path(name, key, mode())
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps({'time': time.strftime('%Y-%m-%d %H:%M:%S'), 'branch': branch()}))
    old = sorted(path.parent.iterdir(), key=lambda p: p.stat().st_mtime, reverse=True)
    for stale in old[30:]:  # keep the latest few per suite
        stale.unlink()


def branch():
    r = subprocess.run(['git', '-C', str(ROOT), 'rev-parse', '--abbrev-ref', 'HEAD'], capture_output=True, text=True)
    return r.stdout.strip()


def plan(names=None, force=None, root=ROOT):
    """{suite: (run?, reason, key)} for each suite."""
    force = bool(os.environ.get('FORCE')) if force is None else force
    result = {}
    for name in names or SUITES:
        key, count = suite_key(name, root)
        hit = lookup(name, key)
        if force:
            result[name] = (True, 'FORCE', key)
        elif hit:
            how = '' if hit['how'] == mode() else ' (full run covers this one)'
            result[name] = (False, f"unchanged since it passed at {hit.get('time', '?')} on {hit.get('branch', '?')}{how}; {count} files", key)
        else:
            result[name] = (True, f'no recorded pass for these {count} files and tool versions', key)
    return result


# ---- Per-unit keys (test_par --changed) ----
# A unit (one make target that test_par runs) is keyed by what it really reads, so an edit reruns only the units that
# build or run the edited file:
#   - its commands: `make -n -B -w TARGET`, every command of the target and of all its prerequisites as if all were out
#     of date (recursive makes included), with this checkout's path taken out so worktrees share records;
#   - every source file those commands name, closed over C/C++ includes ("x" and <x> against -I folders), Python imports
#     and path literals in the sources (a test's fixture, a module run with -m), each by content;
#   - the suite's other files (fixtures, data, docs: anything but C/C++, Python and Makefiles under the suite's paths), the tool
#     versions and the mutant settings, as for the suite key.
# A unit whose Python lists folders (glob, iterdir, os.walk, git ls-files: the audits and checks that read every
# source) cannot be scanned that way and takes the whole suite's files instead, as before. A glob for logs or other
# data (`*.log`, `*.json`, ...: what a test reads back from its own temporary folder, or fixtures, which are in every
# unit's key anyway) does not count; a glob for code (`*.cpp`, `*.h`, `*.py`, `*`) does.
CODE_EXT = {'.cpp', '.cc', '.c', '.h', '.hpp', '.inc', '.py'}
LISTS_FILES = re.compile(r'\.iterdir\(|\b(os\.walk|listdir|scandir|glob\.glob)\(|ls-files')
GLOB = re.compile(r'\.r?glob\(\s*(?:[\'"]([^\'"]*)[\'"])?')
# Build and test machinery that lists folders of its own (the object cache, temporary game folders) or every header only
# to choose what to recompile (mutants.py); what it compiles is still in the unit's commands and includes.
LISTS_OWN = {'tools/objcache.py', 'mod/mutants.py', 'mod/fakeworld.py'}
INCLUDE = re.compile(r'^\s*#\s*include\s*([<"])([^>"]+)[>"]', re.M)
LITERAL = re.compile(r'"([^"\\\n]{1,200})"|\'([^\'\\\n]{1,200})\'')
IMPORT = re.compile(r'^\s*(?:from\s+([\w.]+)\s+import|import\s+([\w.]+(?:\s*,\s*[\w.]+)*))', re.M)
ENTER = re.compile(r"^make(?:\[\d+\])?: Entering directory '(.*)'$")
TOKEN = re.compile(r'[\s"\';()|&<>,]+')
TOP = {'', '.', '..'}


def is_code(name):
    """Code is followed through the commands; a Makefile through the commands it expands to (`make -n -B`)."""
    return Path(name).suffix in CODE_EXT or Path(name).name == 'Makefile'


def lists_code(text):
    """Whether Python text lists folders for code: any iterdir/walk/listdir/ls-files, or a glob for code or for everything."""
    if LISTS_FILES.search(text):
        return True
    for m in GLOB.finditer(text):
        pattern = m.group(1)
        if pattern is None or pattern.endswith('*') or Path(pattern).suffix in CODE_EXT:
            return True
    return False


def dry_run(directory, target, root=ROOT):
    """The commands of a make target and all its prerequisites as if everything were out of date, and the folders they run in."""
    env = {k: v for k, v in os.environ.items() if k not in ('MAKEFLAGS', 'MFLAGS', 'MAKELEVEL', 'MAKEOVERRIDES', 'JOBS')}
    out = subprocess.run(['make', '-n', '-B', '-w', '-C', str(Path(root) / directory), target], capture_output=True, text=True,
                         env=env, stdin=subprocess.DEVNULL, timeout=120)
    return out.stdout + (f'\nexit {out.returncode}\n{out.stderr}' if out.returncode else '')


class Scanner:
    """The closure of source files a unit's commands read, from one tree (tracked and untracked files, not ignored)."""

    def __init__(self, root=ROOT):
        self.root = Path(root).resolve()
        self.known = set(files(['.'], self.root))
        self.dirs = {}
        for f in self.known:
            parts = f.split('/')
            for i in range(1, len(parts)):
                self.dirs.setdefault('/'.join(parts[:i]), []).append(f)
        self.parsed = {}

    def rel(self, path):
        try:
            r = Path(os.path.normpath(path)).relative_to(self.root).as_posix()
        except ValueError:
            return None
        return r

    def resolve(self, name, bases, folders=False):
        """Known files (and, for folders=True, the files under a known folder below the top level) that NAME names."""
        found = []
        for base in bases:
            for candidate in (name, name + '.py'):
                r = self.rel(Path(base) / candidate)
                if r is None or r in TOP:
                    continue
                if r in self.known:
                    found.append(r)
                elif folders and r in self.dirs and '/' in r:
                    found.extend(self.dirs[r])
        return found

    def parse(self, rel, cwds, includes):
        """(files this file names, whether it lists folders)."""
        memo = (rel, tuple(cwds), tuple(includes))
        if memo in self.parsed:
            return self.parsed[memo]
        path = self.root / rel
        ext = path.suffix
        names, lists = [], False
        if ext in CODE_EXT:
            text = path.read_text(errors='replace')
            here = [path.parent]
            if ext == '.py':
                lists = rel not in LISTS_OWN and lists_code(text)
                for m in IMPORT.finditer(text):
                    for module in (m.group(1) or m.group(2)).split(','):
                        module = module.strip().split(' ')[0].split('.')[0]
                        if module:
                            names += self.resolve(module + '.py', here + [self.root / 'tools', self.root / 'mod'] + cwds)
            else:
                for kind, name in INCLUDE.findall(text):
                    names += self.resolve(name, (here if kind == '"' else []) + includes)
            for m in LITERAL.finditer(text):
                lit = m.group(1) or m.group(2)
                if ('/' in lit or '.' in lit or '_' in lit) and ' ' not in lit and '%' not in lit and '{' not in lit:
                    names += self.resolve(lit, here + cwds + [self.root], folders=True)
        self.parsed[memo] = (names, lists)
        return self.parsed[memo]

    def closure(self, text, directory):
        """(sorted files, lists folders?) for the commands of one dry run started in DIRECTORY."""
        cwd = self.root / directory
        stack, cwds, includes, seeds = [cwd], [cwd], [], []
        for line in text.splitlines():
            m = ENTER.match(line)
            if m:
                stack.append(Path(m.group(1)))
                cwds.append(stack[-1])
                continue
            if re.match(r'^make(?:\[\d+\])?: Leaving directory', line):
                stack.pop() if len(stack) > 1 else None
                continue
            here = [stack[-1]]
            tokens = [t for t in TOKEN.split(line) if t]
            for i, t in enumerate(tokens):
                if t == 'cd' and i + 1 < len(tokens):
                    here.append((stack[-1] / tokens[i + 1]).resolve())
            for t in tokens:
                if t.startswith('-I') and len(t) > 2:
                    includes.append((stack[-1] / t[2:]).resolve())
                elif not t.startswith('-'):
                    seeds += self.resolve(t, here)
        seen, todo, lists = set(), list(seeds), False
        cwds = list(dict.fromkeys(cwds))
        includes = list(dict.fromkeys(includes))
        while todo:
            f = todo.pop()
            if f in seen:
                continue
            seen.add(f)
            names, l = self.parse(f, cwds, includes)
            lists |= l
            todo.extend(n for n in names if n not in seen)
        return sorted(seen), lists


def digests(names, root=ROOT):
    names = [n for n in names if (Path(root) / n).is_file()]
    if not names:
        return {}
    out = subprocess.run(['git', '-C', str(root), 'hash-object', '--stdin-paths'], input='\n'.join(names) + '\n',
                         capture_output=True, text=True, check=True).stdout.split()
    return dict(zip(names, out))


def unit_keys(units, root=ROOT, versions=None, jobs=8):
    """{unit name: (key, number of files, lists folders?)} for [(name, directory, target, suite), ...]."""
    from concurrent.futures import ThreadPoolExecutor
    root = Path(root).resolve()
    scanner = Scanner(root)
    with ThreadPoolExecutor(jobs) as pool:
        texts = list(pool.map(lambda u: dry_run(u[1], u[2], root), units))
    texts = [t.replace(str(root), '<root>') for t in texts]
    closures = [scanner.closure(t.replace('<root>', str(root)), u[1]) for t, u in zip(texts, units)]
    suites = sorted({u[3] for u in units})
    suite_files = {s: [f for f in files(SUITES[s]['paths'], root)] for s in suites}
    wanted = set(f for c in closures for f in c[0]) | set(f for fs in suite_files.values() for f in fs)
    digest = digests(sorted(wanted), root)
    versions = versions or {}
    for s in suites:
        for tool in SUITES[s]['tools']:
            versions.setdefault(tool, tool_version(tool))
    result = {}
    for (name, directory, target, suite), text, (closure, lists) in zip(units, texts, closures):
        h = hashlib.sha256(f'unit {directory} {target}\n{text}'.encode())
        chosen = suite_files[suite] if lists else sorted(set(closure) | {f for f in suite_files[suite] if not is_code(f)})
        for f in chosen:
            h.update(f'{f}\0{digest.get(f, "absent")}\n'.encode())
        for tool in SUITES[suite]['tools']:
            h.update(f'\n{tool}={versions[tool]}'.encode())
        result[name] = (h.hexdigest()[:24], len(chosen), lists)
    return result


def unit_record_name(name):
    return 'units/' + name.replace('/', '__')


def plan_units(units, force=None, root=ROOT, keys=None):
    """{unit name: (run?, reason, key)}."""
    force = bool(os.environ.get('FORCE')) if force is None else force
    keys = keys or unit_keys(units, root)
    result = {}
    for u in units:
        key, count, lists = keys[u[0]]
        hit = None if force else lookup(unit_record_name(u[0]), key)
        if force:
            result[u[0]] = (True, 'FORCE', key)
        elif hit:
            result[u[0]] = (False, f"unchanged since it passed at {hit.get('time', '?')}; {count} files{' (whole suite)' if lists else ''}", key)
        else:
            result[u[0]] = (True, f"no recorded pass for these {count} files{' (whole suite)' if lists else ''}", key)
    return result


def main(argv):
    force = '--force' in argv
    argv = [a for a in argv if a != '--force']
    if not argv or argv[0] not in ('plan', 'record', 'key', 'suites'):
        sys.exit(__doc__)
    command, names = argv[0], argv[1:]
    for n in names:
        if n not in SUITES:
            sys.exit(f'test_cache: unknown suite {n}; the suites are {" ".join(SUITES)}')
    if command == 'suites':
        for n, s in SUITES.items():
            print(f'{n}: {" ".join(s["paths"])}  [{" ".join(s["tools"])}]')
    elif command == 'key':
        for n in names or SUITES:
            print(n, *suite_key(n))
    elif command == 'plan':
        for n, (run, why, _) in plan(names, force or None).items():
            print(f'{"RUN " if run else "SKIP"} {n}: {why}')
    else:
        for n in names:
            record(n, suite_key(n)[0])
            print(f'recorded pass: {n}')


if __name__ == '__main__':
    main(sys.argv[1:])
