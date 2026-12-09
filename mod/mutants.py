"""Shared helpers for the game-free mutant tests: run the mutants side by side (one job per CPU, MUTANT_JOBS overrides)
and, for mutants selected by a macro, compile only the sources that can see the macro (the rest link from objects built
once). A mutant that fails to build, survives or times out fails the run exactly as in a serial loop; results are
reported in the listed order.

Environment:
  MUTANT_JOBS    mutants side by side (default: one per CPU).
  MUTANT_OPT     optimisation flag of the mutant compiles done by MacroBuilds (default -O0: the mutants only have to
                 fail, and the compile is about half the time of -O1; the normal builds keep their own flags).
  MUTANT_SAMPLE  fraction (0 to 1) of the mutants to run, e.g. 0.2; unset or 1 = all. The subset is fixed by
                 MUTANT_SEED (default 0) and the mutant's name, so it does not move when other mutants are added.
                 Every mutant whose macro is named in a file changed against MUTANT_BASE (default origin/main, also
                 the working tree and untracked files) always runs, and so does a whole family whose test file
                 changed; when git cannot tell, all run. The run prints how many ran and were skipped, and why."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import hashlib
import os
import re
import shlex
import subprocess
import sys

JOBS = max(1, int(os.environ.get('MUTANT_JOBS', os.cpu_count() or 4)))
# The compiler launcher the Makefiles use (tools/objcache.py: cached objects, only sources that mention the macro are
# recompiled); OBJCACHE= (empty) compiles directly.
_OBJCACHE = Path(__file__).resolve().parent.parent / 'tools' / 'objcache.py'
LAUNCHER = shlex.split(os.environ['OBJCACHE']) if 'OBJCACHE' in os.environ else (
    [sys.executable, '-B', str(_OBJCACHE)] if _OBJCACHE.is_file() and os.name == 'posix' else [])
OPT = os.environ.get('MUTANT_OPT', '-O0')
FLAGS = LAUNCHER + ['g++', '-std=c++17', OPT, '-pthread']


def parallel(function, items):
    """function(item) for every item, JOBS at a time; results in order; the first failure is raised."""
    with ThreadPoolExecutor(max_workers=JOBS) as pool:
        yield from pool.map(function, items)


_REPO = Path(__file__).resolve().parent.parent
_changed_cache = {}


def changed_files(base=None):
    """Absolute paths changed against `base` (default MUTANT_BASE or origin/main), including uncommitted and untracked
    files; None when git cannot tell (then everything counts as changed)."""
    base = base or os.environ.get('MUTANT_BASE') or 'origin/main'
    if base not in _changed_cache:
        try:
            run = lambda *a: subprocess.run(['git', '-C', str(_REPO), *a], capture_output=True, text=True, check=True).stdout
            names = set(run('diff', '--name-only', base).split('\n')) | set(run('ls-files', '--others', '--exclude-standard').split('\n'))
            _changed_cache[base] = {(_REPO / n).resolve() for n in names if n}
        except (OSError, subprocess.CalledProcessError):
            _changed_cache[base] = None
    return _changed_cache[base]


def sampled(name, fraction, seed):
    """True when `name` is in the deterministic sample of the given fraction."""
    h = hashlib.sha256(f'{seed}:{name}'.encode()).digest()
    return int.from_bytes(h[:8], 'big') / 2**64 < fraction


_TOKEN = re.compile(r'[A-Za-z0-9_]+')


def select(names, sources=(), env=None, changed=None, report=True):
    """The names to run, in order: all, or with MUTANT_SAMPLE a deterministic fraction plus every name whose macro is
    mentioned in a changed file (a name matches as itself, MUTANT_<name> or MOD_MUTANT_<name>) plus all of them when a
    test file among `sources` (*_test.* or test_*) changed. `changed` replaces the git query (tests)."""
    env = os.environ if env is None else env
    names = list(names)
    fraction = float(env.get('MUTANT_SAMPLE') or 1)
    if fraction >= 1: return names
    seed = env.get('MUTANT_SEED', '0')
    if changed is None: changed = changed_files(env.get('MUTANT_BASE'))
    if changed is None:
        if report: print(f'mutants: git cannot tell what changed: running all {len(names)}', flush=True)
        return names
    family = any(Path(s).resolve() in changed and re.search(r'(?:_test\.|(?:^|/)test_)', str(s)) for s in sources)
    tokens = set()
    for path in changed:
        if path.suffix in ('.cpp', '.h', '.c', '.cc', '.hpp') and path.is_file():
            tokens.update(_TOKEN.findall(path.read_text(errors='replace')))
    keep, why = [], {'sampled': 0, 'changed code': 0, 'changed family': 0}
    for name in names:
        if sampled(name, fraction, seed): why['sampled'] += 1
        elif family: why['changed family'] += 1
        elif {name, 'MUTANT_' + name, 'MOD_MUTANT_' + name} & tokens: why['changed code'] += 1
        else: continue
        keep.append(name)
    if report:
        print(f'mutants: ran {len(keep)}, skipped {len(names) - len(keep)} of {len(names)} (MUTANT_SAMPLE={fraction}, seed {seed}; '
              + ', '.join(f'{n} {k}' for k, n in why.items() if n) + ')', flush=True)
    return keep


class MacroBuilds:
    """Builds `sources` with one -DMACRO each. A source is recompiled for a macro only when it, or any header beside
    the sources, mentions the macro; a macro mentioned in a header recompiles every source."""

    def __init__(self, directory, roots, flags=(), link_flags=()):
        self.directory, self.flags = Path(directory), list(flags)
        self.link_flags = list(link_flags)
        self.headers = {p: p.read_text(errors='replace') for root in roots for p in Path(root).glob('*.h')}
        self.text, self.objects = {}, {}

    def _object(self, source, macro=None):
        out = self.directory / ((macro or 'base') + '-' + '_'.join(source.resolve().parts[-2:]) + '.o')
        subprocess.run(FLAGS + self.flags + (['-D' + macro] if macro else []) + ['-c', str(source), '-o', str(out)], check=True, capture_output=True)
        return out

    def prepare(self, sources):
        """Compile the unmutated objects once (in parallel)."""
        todo = sorted({Path(s).resolve() for s in sources} - set(self.objects))
        for source in todo: self.text[source] = source.read_text(errors='replace')
        for source, obj in zip(todo, parallel(self._object, todo)): self.objects[source] = obj

    def build(self, macro, sources, executable):
        sources = [Path(s).resolve() for s in sources]
        everywhere = any(macro in text for text in self.headers.values())
        parts = [self._object(s, macro) if everywhere or macro in self.text[s] else self.objects[s] for s in sources]
        assert everywhere or any(macro in self.text[s] for s in sources), f'{macro} appears in no source'
        subprocess.run(FLAGS + self.link_flags + [str(p) for p in parts] + ['-o', str(executable)], check=True, capture_output=True)
        return executable


def main(argv=None):
    """python3 mutants.py --sources "a.cpp b.cpp" [--args "x"] [--prefix build/mutant-] NAME..
    Builds each -DMUTANT_NAME side by side and runs it: a mutant that exits 0 survived (exit 1 here)."""
    import argparse, sys
    p = argparse.ArgumentParser(description=main.__doc__)
    p.add_argument('--sources', required=True); p.add_argument('--args', default=''); p.add_argument('--prefix', default='build/mutant-')
    p.add_argument('names', nargs='+')
    a = p.parse_args(argv)

    def one(name):
        exe = a.prefix + name
        built = subprocess.run(LAUNCHER + ['g++', '-std=c++17', *([os.environ['MUTANT_OPT']] if os.environ.get('MUTANT_OPT') else []), '-DMUTANT_' + name, *a.sources.split(), '-o', exe], capture_output=True, text=True)  # no -O unless MUTANT_OPT is set: the cached objects stay valid
        if built.returncode: return name, 'does not build:\n' + built.stderr[-2000:]
        try:
            ran = subprocess.run(['./' + exe if '/' not in exe else exe, *a.args.split()], capture_output=True, text=True, timeout=300)
        except subprocess.TimeoutExpired:
            return name, ''   # a mutant that hangs is caught as well as one that fails (the test cannot pass while it never ends)
        return name, 'SURVIVED' if ran.returncode == 0 else ''
    names = select(a.names, [s for s in a.sources.split() if Path(s).exists()])
    bad = [f'{name}: {why}' for name, why in parallel(one, names) if why]
    for row in bad: print(row)
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
