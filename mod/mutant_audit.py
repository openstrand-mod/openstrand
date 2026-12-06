"""Audit of the mutant guards: every `MUTANT_*` / `MOD_MUTANT_*` macro defined in the mod sources must be run by
`make test`, and every mutant a Makefile names must be reachable from `make -n test`. A guard nothing builds protects
nothing, and a name placed after `&& echo` in a recipe is an echo argument, not a mutant (the three config mutants
that never ran before this audit).

A macro counts as run when its name, or its name without the MUTANT_ prefix, is a token of the expanded
`make -n -B test` (the part before any `&& echo`) or of a test_*.py that the expansion runs; or when a runner that composes names (family + case) is
used: a lower-case split `family_case` whose two halves are both tokens of one such script.

  python3 mutant_audit.py            audit the tree (fails on any finding)
  python3 mutant_audit.py --list     print the findings and the counts
Only mod/ is audited: core, world and launcher have their own suites. Known gaps are in mutant_audit_known.txt (one macro per line, `#` starts a comment); a name there that is now run
fails the audit too, so the file only shrinks."""
from pathlib import Path
import os
import re
import subprocess
import sys

HERE = Path(__file__).resolve().parent
_MACRO = re.compile(r'\b((?:MOD_)?MUTANT_[A-Z0-9_]*[A-Z0-9])\b')
_TOKEN_RE = re.compile(r'[A-Za-z0-9_]+')


def tokens_of(text):
    """Identifier-like words; `-DNAME` yields NAME."""
    return set(_TOKEN_RE.findall(re.sub(r'-D(?=[A-Za-z_])', ' ', text)))


def base(macro):
    return re.sub(r'^(?:MOD_)?MUTANT_', '', macro)


def defined(dirs):
    """Macros that a source or header defines a guard for: {macro: first file}."""
    found = {}
    for d in dirs:
        for p in sorted(Path(d).glob('*')):
            if p.suffix in ('.cpp', '.h', '.c', '.hpp'):
                for m in _MACRO.findall(p.read_text(errors='replace')):
                    found.setdefault(m, p.name)
    return found


def clean(expansion):
    """The expansion without what follows `&& echo` on a line: a name there is an echo argument, not a mutant."""
    return re.sub(r'&& echo [^\n]*', '', expansion)


def runners(expansion, directory):
    """(tokens of the expansion, [token set of every test script it runs])."""
    scripts = []
    for name in sorted(set(re.findall(r'[\w./-]+\.py\b', expansion))):
        p = (Path(directory) / name).resolve()
        if p.name != Path(__file__).name and p.is_file() and p.parent == Path(directory).resolve():
            scripts.append(tokens_of(p.read_text(errors='replace')))
    return tokens_of(expansion), scripts


def is_run(macro, tokens, scripts):
    b = base(macro)
    if macro in tokens or b in tokens: return True
    low = b.lower().split('_')
    for toks in scripts:
        if macro in toks or b in toks: return True
        lowtoks = {t.lower() for t in toks}
        for i in range(1, len(low)):
            if '_'.join(low[:i]) in lowtoks and '_'.join(low[i:]) in lowtoks: return True
    return False


def audit(sources, expansion, makefile_text, known=(), directory=HERE):
    """(unrun, unreachable, stale_known): sorted macro lists."""
    tokens, scripts = runners(expansion, directory)
    unrun, unreachable = [], []
    named = tokens_of(makefile_text)
    for macro in sorted(sources):
        if is_run(macro, tokens, scripts): continue
        # named in a Makefile (a list variable or a recipe) but absent from the expansion: not reached by `test`
        (unreachable if {macro, base(macro)} & named else unrun).append(macro)
    stale = sorted(k for k in known if k in sources and is_run(k, tokens, scripts))
    return unrun, unreachable, stale


def load_known(path):
    out = set()
    if Path(path).is_file():
        for line in Path(path).read_text().splitlines():
            line = line.split('#')[0].strip()
            if line: out.add(line)
    return out


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    env = {k: v for k, v in os.environ.items() if k not in ('MAKEFLAGS', 'MFLAGS', 'MAKELEVEL')}   # not -n/-j of a calling make
    expansion = subprocess.run(['make', '-n', '-B', '-C', str(HERE), 'test'], capture_output=True, text=True, env=env).stdout
    expansion = clean(expansion)
    if not expansion.strip():
        print('mutant audit: `make -n test` printed nothing'); return 2
    sources = defined([HERE])
    mk = (HERE / 'Makefile').read_text()
    known = load_known(HERE / 'mutant_audit_known.txt')
    unrun, unreachable, stale = audit(sources, expansion, mk, known)
    unrun = [m for m in unrun if m not in known and not m.endswith('_')]
    unreachable = [m for m in unreachable if m not in known and not m.endswith('_')]
    for title, rows in (('guard defined in the sources, run by nothing', unrun),
                        ('named in a Makefile, not reached by `make -n test`', unreachable),
                        ('listed in mutant_audit_known.txt but now run (delete the line)', stale)):
        if rows: print(f'mutant audit: {title} ({len(rows)}):\n  ' + '\n  '.join(f'{m}' + (f'  ({sources[m]})' if m in sources else '') for m in rows))
    if '--list' in argv: print(f'mutant audit: {len(sources)} guards, {len(unrun)} unrun, {len(unreachable)} unreachable, {len(known)} known gaps')
    if unrun or unreachable or stale: return 1
    print(f'mutant audit: {len(sources)} guards, all run or known ({len(known)} known gaps)')
    return 0


if __name__ == '__main__':
    sys.exit(main())
