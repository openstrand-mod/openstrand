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
    'base': dict(paths=['Makefile', 'tools', 'docs', 'STATUS.md', 'mod/*.py', 'mod/*.txt', 'launcher/testsaves*', 'launcher/saves*'],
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
