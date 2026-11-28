"""Game-free test of the compiler launcher (objcache.py).

    python3 -B tools/test_objcache.py          a small project in a temporary folder (seconds)
    python3 -B tools/test_objcache.py --tree   also real targets of this checkout, built directly and through the
                                               launcher, must come out byte for byte the same (minutes: run it
                                               through the heavy-command wrapper)

The small project checks that a launched build makes the same binary as the direct command, that a -DMUTANT_X build
(or -DMODFEAT_X, -DCOOP_X) compiles only the sources that mention the macro (or include a header that does), that a
header or source edit recompiles its users, that warnings come back when an object is reused, and that MUTANT_OPT
(-O0 by default) changes only the sources a mutant macro reaches. Three mutants of the launcher must fail it: one that
ignores header contents, one that ignores every -D macro and one that compiles every source of a mutant build at -O0."""
from pathlib import Path
import os
import shutil
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parent.parent
LAUNCHER = ROOT / 'tools' / 'objcache.py'

FILES = {
    'a.cpp': '#include "h.h"\nint a(){\n#ifdef MUTANT_A\n return 7;\n#elif defined(MODFEAT_BUILD)\n return sizeof(MODFEAT_BUILD);\n#else\n return 1;\n#endif\n}\n',
    'b.cpp': '#include "h.h"\nint a();\nint main(){ int unused; return a() + h() + 10; }\n',
    'c.cpp': 'int c(){ return 3; }\n',
    'h.h': '#pragma once\ninline int h(){\n#ifdef MUTANT_H\n return 100;\n#else\n return 0;\n#endif\n}\n',
}


class Failed(Exception):
    pass


def check(condition, what):
    if not condition: raise Failed(what)


def run_suite(launcher, work):
    """Every property of the small project with this launcher; raises Failed on the first that does not hold."""
    project = work / 'p'; shutil.rmtree(project, ignore_errors=True); project.mkdir(parents=True)
    for name, text in FILES.items(): (project / name).write_text(text)
    # MUTANT_OPT= : the byte-for-byte checks below compare with direct -O2 builds; the -O0 mutant path is checked last.
    env = dict(os.environ, OBJCACHE_DIR=str(work / 'cache'), OBJCACHE_LOG=str(work / 'log'), MUTANT_OPT='')
    shutil.rmtree(work / 'cache', ignore_errors=True)
    sources = ['a.cpp', 'b.cpp', 'c.cpp']

    def build(out, *macros, wrapped=True, opt=''):
        time.sleep(0.1)   # the launcher keeps no object of a file written while (or just before) it compiled
        log = work / 'log'; log.unlink(missing_ok=True)
        cmd = ['g++', '-std=c++17', '-O2', '-Wall', '-Wextra', *('-D' + m for m in macros), *sources, '-o', out]
        r = subprocess.run(([sys.executable, '-B', str(launcher)] if wrapped else []) + cmd, cwd=project, env=dict(env, MUTANT_OPT=opt), capture_output=True, text=True)
        check(r.returncode == 0, f'build {out} {macros}: {r.stderr[-500:]}')
        lines = log.read_text().splitlines() if log.exists() else []
        return {line.split()[-1]: line.split()[1] for line in lines}, r.stderr

    def code(out):
        return subprocess.run(['./' + out], cwd=project).returncode

    def same(a, b):
        return (project / a).read_bytes() == (project / b).read_bytes()

    first, err = build('x')
    check(first == {s: 'miss' for s in sources}, f'first build compiles every source: {first}')
    check('unused' in err, 'warnings are shown on a first build')
    build('x-direct', wrapped=False)
    check(same('x', 'x-direct'), 'launched binary equals the direct one')
    check(code('x') == 11, 'normal result')
    again, err = build('x2')
    check(again == {s: 'hit' for s in sources}, f'second build reuses every object: {again}')
    check('unused' in err, 'warnings are replayed when an object is reused')
    seen, _ = build('xa', 'MUTANT_A')
    check(seen == {'a.cpp': 'miss', 'b.cpp': 'hit', 'c.cpp': 'hit'}, f'MUTANT_A compiles only a.cpp: {seen}')
    check(code('xa') == 17, 'MUTANT_A result')
    build('xa-direct', 'MUTANT_A', wrapped=False)
    check(same('xa', 'xa-direct'), 'MUTANT_A binary equals the direct one')
    seen, _ = build('xh', 'MUTANT_H')
    check(seen == {'a.cpp': 'miss', 'b.cpp': 'miss', 'c.cpp': 'hit'}, f'MUTANT_H compiles the includers of h.h: {seen}')
    check(code('xh') == 111, 'MUTANT_H result')
    seen, _ = build('xu', 'MUTANT_UNUSED')
    check(seen == {s: 'hit' for s in sources}, f'a macro nobody mentions compiles nothing: {seen}')
    seen, _ = build('xm', 'MODFEAT_BUILD="AB"')
    check(seen == {'a.cpp': 'miss', 'b.cpp': 'hit', 'c.cpp': 'hit'}, f'a module build name compiles only its user: {seen}')
    check(code('xm') == 13, 'MODFEAT_BUILD result')
    build('xm-direct', 'MODFEAT_BUILD="AB"', wrapped=False)
    check(same('xm', 'xm-direct'), 'MODFEAT_BUILD binary equals the direct one')
    seen, _ = build('xv', 'COOP_UNUSED')
    check(seen == {s: 'hit' for s in sources}, f'an unmentioned COOP_ macro compiles nothing: {seen}')
    (project / 'h.h').write_text(FILES['h.h'].replace('return 0;', 'return 20;'))
    seen, _ = build('xe')
    check(seen == {'a.cpp': 'miss', 'b.cpp': 'miss', 'c.cpp': 'hit'}, f'a header edit recompiles its includers: {seen}')
    check(code('xe') == 31, 'header edit result')
    (project / 'c.cpp').write_text(FILES['c.cpp'].replace('3', '4'))
    seen, _ = build('xc')
    check(seen == {'a.cpp': 'hit', 'b.cpp': 'hit', 'c.cpp': 'miss'}, f'a source edit recompiles that source: {seen}')
    (project / 'h.h').write_text(FILES['h.h'])
    seen, _ = build('xr')
    check(seen['b.cpp'] == 'hit' and code('xr') == 11, f'the earlier header content is reused: {seen}')
    seen, _ = build('xo', 'MUTANT_A', opt='-O0')
    check(seen == {'a.cpp': 'miss', 'b.cpp': 'hit', 'c.cpp': 'hit'}, f'MUTANT_OPT=-O0 recompiles only the mutated source: {seen}')
    check(code('xo') == 17, 'MUTANT_OPT=-O0 result')
    direct = ['g++', '-std=c++17', '-Wall', '-Wextra']
    for name, opt, extra in (('a', '-O0', ['-DMUTANT_A']), ('b', '-O2', []), ('c', '-O2', [])):
        subprocess.run(direct + [opt, *extra, '-c', name + '.cpp', '-o', name + '-direct.o'], cwd=project, check=True, capture_output=True)
    subprocess.run(direct + ['a-direct.o', 'b-direct.o', 'c-direct.o', '-o', 'xo-direct'], cwd=project, check=True)
    check(same('xo', 'xo-direct'), 'MUTANT_OPT=-O0: the mutated source at -O0, the others at -O2, as a direct build')
    seen, _ = build('xo2', 'MUTANT_UNUSED', opt='-O0')
    check(seen == {s: 'hit' for s in sources} and same('xo2', 'xr'), f'MUTANT_OPT never touches a source the macro misses: {seen}')
    r = subprocess.run([sys.executable, '-B', str(launcher), 'g++', '-std=c++17', '-c', 'c.cpp', '-o', 'c.o'], cwd=project, env=env)
    check(r.returncode == 0 and (project / 'c.o').exists(), 'a -c compile writes its object')
    bad = project / 'bad.cpp'; bad.write_text('int f( {\n')
    r = subprocess.run([sys.executable, '-B', str(launcher), 'g++', 'bad.cpp', 'c.cpp', '-o', 'never'], cwd=project, env=env, capture_output=True, text=True)
    check(r.returncode != 0 and 'bad.cpp' in r.stderr and not (project / 'never').exists(), 'a compile error fails the build')


MUTANTS = {
    'header contents ignored': ("if any(self.files.read(p)[0] != h for p, h in meta['deps']):",
                                "if any(self.files.read(p)[0] != h for p, h in meta['deps'][:1]):"),
    'macros ignored': ("relevant = {n: a for n, a in droppable.items() if n in meta['mentioned']}",
                       "relevant = meta['macros']"),
    'mutant optimisation on every source': ("if not self.estimate(os.path.join(self.root, 'o', normal[:2], normal), source, mutant):",
                                            "if False:"),
}


def tree():
    """Real targets of this checkout, direct and launched, in a copy of the sources: identical bytes (the Windows
    binaries link without a time stamp)."""
    targets = [('mod', 'build/fake.so'), ('mod', 'build/fake-route-axes.so'), ('mod', 'build/fake-strand-once.so'),
               ('mod', 'build/fake-colours-lookup.so'), ('mod', 'build/fake-fight-gone-clears.so'), ('mod', 'build/mod.dll'),
               ('redirect', 'build/hooks-disabled.dll'), ('redirect', 'build/d3dcompiler_47.dll')]
    with tempfile.TemporaryDirectory(prefix='objcache-tree-') as tmp:
        tmp = Path(tmp)
        for name in ('direct', 'launched'):
            dest = tmp / name; dest.mkdir()
            files = subprocess.run(['git', '-C', str(ROOT), 'ls-files', '-z'], capture_output=True, check=True).stdout.split(b'\0')
            for f in files:
                if not f: continue
                src = ROOT / f.decode(); out = dest / f.decode()
                if src.is_file(): out.parent.mkdir(parents=True, exist_ok=True); shutil.copy2(src, out)
        env = dict(os.environ, OBJCACHE_DIR=str(tmp / 'cache'), MUTANT_OPT='')   # byte for byte: the direct -O2 flags
        def make(name, d, targets, *extra):
            return subprocess.run(['make', '-s', '-j3', '-C', str(tmp / name / d), *targets, *extra], env=env,
                                  stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode == 0
        for d in dict.fromkeys(d for d, _ in targets):   # launched: one make per folder, 3 commands at a time
            check(make('launched', d, [t for e, t in targets if e == d]), f'{d}: launched targets build')
        from concurrent.futures import ThreadPoolExecutor   # direct: 3 at a time (a direct mod build peaks near 2 GB)
        with ThreadPoolExecutor(3) as pool:
            built = list(pool.map(lambda item: make('direct', item[0], [item[1]], 'OBJCACHE='), targets))
        check(all(built), 'every tree target builds directly')
        for d, target in targets:
            a = (tmp / 'direct' / d / target).read_bytes(); b = (tmp / 'launched' / d / target).read_bytes()
            ok = a == b
            check(ok, f'{d}/{target}: launched build differs from the direct one')
            print(f'tree: {d}/{target} identical')


def main():
    if not shutil.which('g++'):
        print('test_objcache: no g++, skipped'); return 0
    with tempfile.TemporaryDirectory(prefix='objcache-test-') as tmp:
        tmp = Path(tmp)
        run_suite(LAUNCHER, tmp)
        print('objcache: small project OK')
        for name, (old, new) in MUTANTS.items():
            text = LAUNCHER.read_text()
            assert text.count(old) == 1, name
            mutant = tmp / 'mutant' / 'objcache.py'; mutant.parent.mkdir(exist_ok=True)
            mutant.write_text(text.replace(old, new))
            try:
                run_suite(mutant, tmp / 'm')
            except Failed as e:
                print(f'KILLED objcache mutant: {name} ({e})'); continue
            print(f'SURVIVED objcache mutant: {name}'); return 1
    if '--tree' in sys.argv:
        tree()
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main())
    except Failed as e:
        print('objcache test FAILED:', e); sys.exit(1)
