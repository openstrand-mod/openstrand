"""Game-free test of the compiler launcher (objcache.py).

    python3 -B tools/test_objcache.py          a small project in a temporary folder (seconds)
    python3 -B tools/test_objcache.py --tree   also real targets of this checkout, built directly and through the
                                               launcher, must come out byte for byte the same (minutes: run it
                                               through the heavy-command wrapper)

The small project checks that a launched build makes the same binary as the direct command, that a -DMUTANT_X build
(or -DMODFEAT_X, -DCOOP_X) compiles only the sources that mention the macro (or include a header that does), that a
header or source edit recompiles its users, that warnings come back when an object is reused, and that MUTANT_OPT
(-O0 by default) changes only the sources a mutant macro reaches. With OBJCACHE_PCH it checks the precompiled header: the
binary equals the direct build's, a source that starts with the header (directly or through a header that starts with it)
uses it and one that does not is left alone, an edit of a header only the precompiled copy holds rebuilds it and its
users, a macro it mentions and other flags get a copy of their own, the compiler never refuses it. The trim leaves an object
that a build took up while it looked. With --deps make knows what a binary read, the four Makefiles use it, and
name in their rules what has to be generated first. Eleven mutants of the
launcher must fail it: one that ignores header contents, one that ignores every -D macro, one that compiles every source of
a mutant build at -O0, one whose objects do not list the precompiled header's headers, one that precompiles for a source
whose first line is not the header, one that keys the precompiled header without the flags, four that write down too little and
one that trims what a build took up. A header that starts with
a long comment is read in a moment (a regular expression once backtracked on one for minutes)."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parent.parent
LAUNCHER = ROOT / 'tools' / 'objcache.py'

PCH_FILES = {
    'deep.h': '#pragma once\ninline int deep(){ return 4; }\n',
    'pre.h': '#pragma once\n#include "deep.h"\ninline int pre(){ return deep() + 1; }\n#ifdef MOD_TWEAK\nconstexpr int tweak = 1000;\n#else\nconstexpr int tweak = 0;\n#endif\n',
    'top.h': '#pragma once\n// starts with the precompiled header\n#include "pre.h"\ninline int top(){ return pre() * 10; }\n',
    'u.cpp': '/* a user,\n   through top.h */\n#include "top.h"\nint u(){ return top() + tweak; }\n',
    'v.cpp': '#define MOD_TWEAK 1\n#include "pre.h"\nint v(){ return tweak; }\n',
    'm.cpp': 'int u(); int v();\nint main(){ return (u() + v()) % 256; }\n',
    # A header that starts with a comment holding a long run of spaces, then code: the launcher reads its first line of
    # code in a moment (a regular expression once backtracked over such a run for hours: 2^40 ways to split it).
    'slow.h': '#pragma once\n// a step\n//' + ' ' * 40 + 'and its comment\ninline int slow(){ return 3; }\n',
    'w.cpp': '#include "slow.h"\nint w(){ return slow(); }\n',
}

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


def run_pch(launcher, work):
    """The precompiled header (OBJCACHE_PCH=pre.h) in a small project; raises Failed on the first property that does not hold."""
    project = work / 'pch'; shutil.rmtree(project, ignore_errors=True); project.mkdir(parents=True)
    for name, text in PCH_FILES.items(): (project / name).write_text(text)
    env = dict(os.environ, OBJCACHE_DIR=str(work / 'pcache'), OBJCACHE_LOG=str(work / 'plog'), MUTANT_OPT='', OBJCACHE_PCH='pre.h')
    shutil.rmtree(work / 'pcache', ignore_errors=True)
    sources = ['u.cpp', 'v.cpp', 'w.cpp', 'm.cpp']

    def build(out, *extra, wrapped=True):
        time.sleep(0.1)
        log = work / 'plog'; log.unlink(missing_ok=True)
        cmd = ['g++', '-std=c++17', '-O2', '-Wall', *extra, *sources, '-o', out]
        try:
            r = subprocess.run(([sys.executable, '-B', str(launcher)] if wrapped else []) + cmd, cwd=project, env=env, capture_output=True, text=True, timeout=120)
        except subprocess.TimeoutExpired:
            raise Failed(f'pch build {out} {extra} took over 120 s')
        check(r.returncode == 0, f'pch build {out} {extra}: {r.stderr[-500:]}')
        check('.gch' not in r.stderr, f'the compiler refused the precompiled header ({out} {extra}): {r.stderr[-500:]}')
        lines = log.read_text().splitlines() if log.exists() else []
        return {line.split()[-1]: line.split()[1] for line in lines}

    def code(out):
        return subprocess.run(['./' + out], cwd=project).returncode

    seen = build('p')
    check(seen.get('pre.h') == 'pch-miss' and seen.get('u.cpp') == 'miss', f'u.cpp (through top.h) gets pre.h precompiled: {seen}')
    check(code('p') == (50 + 1000) % 256, 'a source whose first line is not the header compiles without it')
    build('p-direct', wrapped=False)
    check((project / 'p').read_bytes() == (project / 'p-direct').read_bytes(), 'with a precompiled header the binary equals the direct one')
    seen = build('p2')
    check(all(seen.get(s) == 'hit' for s in sources), f'a second build reuses every object: {seen}')
    (project / 'deep.h').write_text(PCH_FILES['deep.h'].replace('4', '6'))
    seen = build('p3')
    check(seen.get('pre.h') == 'pch-miss' and seen.get('u.cpp') == 'miss', f'a header only the precompiled copy holds rebuilds it and its users: {seen}')
    check(code('p3') == (70 + 1000) % 256, 'the edit of a precompiled header reaches the binary')
    (project / 'top.h').write_text(PCH_FILES['top.h'].replace('* 10', '* 2'))
    seen = build('p4')
    check(seen.get('pre.h') == 'pch-hit' and seen.get('u.cpp') == 'miss', f'a header outside it reuses the precompiled copy: {seen}')
    check(code('p4') == (14 + 1000) % 256, 'the edit of the outer header reaches the binary')
    seen = build('p5', '-DMOD_TWEAK')
    check(seen.get('pre.h') == 'pch-miss' and code('p5') == (14 + 1000 + 1000) % 256, f'a macro the header mentions gets a copy of its own: {seen}')
    seen = build('p6', '-O0')
    check(seen.get('pre.h') == 'pch-miss' and code('p6') == (14 + 1000) % 256, f'other flags get a copy of their own: {seen}')
    seen = build('p7')
    check(all(seen.get(s) == 'hit' for s in sources) and code('p7') == (14 + 1000) % 256, f'the first copy is still there: {seen}')
    (project / 'pre.h').write_text('#pragma once\ninline int pre( {\n')
    r = subprocess.run([sys.executable, '-B', str(launcher), 'g++', '-std=c++17', *sources, '-o', 'never'], cwd=project, env=env, capture_output=True, text=True)
    check(r.returncode != 0 and 'pre.h' in r.stderr and not (project / 'never').exists(), 'a broken precompiled header fails the build with its error')


MUTANTS = {
    'header contents ignored': ("if any(self.files.read(p)[0] != h for p, h in meta['deps']):",
                                "if any(self.files.read(p)[0] != h for p, h in meta['deps'][:1]):"),
    'macros ignored': ("relevant = {n: a for n, a in droppable.items() if n in meta['mentioned']}",
                       "relevant = meta['macros']"),
    'mutant optimisation on every source': ("if not self.estimate(os.path.join(self.root, 'o', normal[:2], normal), source, mutant):",
                                            "if False:"),
    'precompiled headers not listed by their objects': ("if made: deps += [p for p, _ in made[1] if p not in deps]", "if False: pass"),
    'precompiled before any first line': ("                return None   # the first line of code is not an include",
                                          "                i = data.find(b'\\n', i) + 1 or n; continue"),
    'precompiled header keyed without the flags': ("base = digest(json.dumps([CACHE_VERSION, 'pch', self.compiler_id, keep, folder, name]))",
                                                   "base = digest(json.dumps([CACHE_VERSION, 'pch', self.compiler_id, folder, name]))"),
    'only the first source is written down': ("for s in sources for p in self.read_by.get(s, [s])", "for s in sources[:1] for p in self.read_by.get(s, [s])"),
    'an object taken from the cache tells nothing': ("                self.read_by[source] = [p for p, _ in meta['deps']]\n", ""),
    'a header that is gone stops make': ("{text}\\n{text}:\\n", "{text}\\n"),
    'a command as it stands writes down its first source only': ("for line in said.stdout.replace('\\\\\\n', ' ').splitlines() for p in dep_list(line)", "for p in dep_list(said.stdout)"),
    'trims what a build took up': ("if os.stat(p).st_mtime != mtime: continue", "if False: continue"),
}


def run_trim(launcher, work):
    """The trim takes the oldest objects, but none that a build has taken up since the trim's walk (its link would miss it)."""
    root = work / 'tcache'
    shutil.rmtree(root, ignore_errors=True)
    for name in ('old', 'taken'):
        folder = root / 'o' / name; folder.mkdir(parents=True)
        for end in ('.json', '.o'):
            (folder / ('x' + end)).write_text('0' * 1000); os.utime(folder / ('x' + end), (1, 1))
    code = ("import builtins, importlib.util, os, sys\n"
            "spec = importlib.util.spec_from_file_location('launcher', sys.argv[1]); m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)\n"
            "m.sorted = lambda entries: (os.utime(sys.argv[2]), builtins.sorted(entries))[1]\n"
            "m.Builder('g++', []).trim()\n")
    subprocess.run([sys.executable, '-B', '-c', code, str(launcher), str(root / 'o' / 'taken' / 'x.json')], check=True,
                   env=dict(os.environ, OBJCACHE_DIR=str(root), OBJCACHE_MAX_GB='0.000001'))
    check(not (root / 'o' / 'old' / 'x.o').exists(), 'the trim takes old objects')
    check((root / 'o' / 'taken' / 'x.o').exists(), 'the trim leaves what a build took up meanwhile')


def run_deps(launcher, work, off=False):
    """--deps: make knows every file a binary read, though its rule names only the source: an edited header, one included by a
    header or by another source of it, makes it again; so does one that is gone; nothing else does. OFF: the launcher runs
    the command as it stands (on Windows it always does)."""
    project = work / 'd'; shutil.rmtree(project, ignore_errors=True); (project / 'build').mkdir(parents=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith(('MAKE', 'OBJCACHE'))}; env['OBJCACHE_DIR'] = str(work / 'dcache')
    if off: env['OBJCACHE_OFF'] = '1'
    shutil.rmtree(work / 'dcache', ignore_errors=True)
    files = {'a.cpp': '#include "one.h"\nint two();\nint main(){ return one() + two(); }\n', 'one.h': '#include "sub/deep.h"\ninline int one(){ return deep(); }\n',
             'sub/deep.h': 'inline int deep(){ return 1; }\n', 'b.cpp': '#include "sub/../two.h"\nint two(){ return Two; }\n', 'two.h': 'enum { Two = 10 };\n', 'none.h': '\n',
             'Makefile': f'CXX := {sys.executable} -B {launcher} --deps g++\nall: build/x build/y.o\nbuild/x: a.cpp b.cpp\n\t$(CXX) a.cpp b.cpp -o $@\nbuild/y.o: b.cpp\n\t$(CXX) -c b.cpp -o $@\n'
                         'DEPS := $(wildcard build/*.d)\n$(DEPS): ;\n-include $(DEPS)\n'}
    for name, text in files.items(): (project / name).parent.mkdir(exist_ok=True); (project / name).write_text(text); os.utime(project / name, (1, 1))

    def make():
        """What was made again."""
        time.sleep(0.1); r = subprocess.run(['make', '--no-print-directory'], cwd=project, env=env, capture_output=True, text=True)
        check(r.returncode == 0, f'make: {(r.stdout + r.stderr)[-500:]}')
        return sorted(line.rsplit(' ', 1)[1] for line in r.stdout.splitlines() if ' -o ' in line)

    def edit(name, text): (project / name).write_text(text)
    x = lambda: subprocess.run(['./build/x'], cwd=project).returncode
    check(make() == ['build/x', 'build/y.o'] and x() == 11, 'both are made')
    check(make() == [], 'nothing is made twice')
    edit('sub/deep.h', 'inline int deep(){ return 2; }\n'); check(make() == ['build/x'] and x() == 12, 'a header behind a header')
    edit('two.h', 'enum { Two = 20 };\n'); check(make() == ['build/x', 'build/y.o'] and x() == 22, 'a header of the second source')
    edit('none.h', '\n\n'); check(make() == [], 'a header nobody reads')
    edit('one.h', 'inline int one(){ return 5; }\n'); (project / 'sub' / 'deep.h').unlink(); check(make() == ['build/x'] and x() == 25, 'a header that is gone')
    check('deep.h' not in (project / 'build' / 'x.d').read_text(), 'and is forgotten')
    for name in ('mod', 'world', 'launcher', 'redirect'):   # the Makefiles do as this one does
        text = (ROOT / name / 'Makefile').read_text()
        check(text.count('$(OBJCACHE) ') == text.count('$(OBJCACHE) $(if $(OBJCACHE),--deps) ') and text.rstrip().endswith('-include $(DEPS)'), f'{name}/Makefile includes what its binaries were made of')


def run_generated():
    """No header is named in a rule, but one that is generated has to be: whatever a binary's sources include (however deep) from a
    build folder is a prerequisite of it, or it could not be made in a fresh clone."""
    include, known, read = re.compile(r'^[ \t]*#[ \t]*include[ \t]*"([^"\n]+)"', re.M), {}, 0

    def includes(path):
        if path not in known:
            text = Path(path).read_text(errors='replace') if os.path.isfile(path) else ''
            known[path] = [os.path.normpath(os.path.join(os.path.dirname(path), i)) for i in include.findall(text)]
        return known[path]

    env = {k: v for k, v in os.environ.items() if not k.startswith('MAKE')}
    for name in ('mod', 'world', 'launcher', 'redirect'):
        rules = subprocess.run(['make', '-pnrR', 'FORCE'], cwd=ROOT / name, env=env, capture_output=True, text=True).stdout.split('\n\n')
        for rule in rules:
            m = re.search(r'^(build/\S+): *(?!=)(.*)((?:\n.*)*)', rule, re.M)
            if not m or m.group(1).endswith('.d'): continue
            named = {os.path.normpath(p) for p in m.group(2).split()}
            commands = ' '.join(l for l in m.group(3).split('\n') if l.startswith('\t'))
            todo, seen, made = [str(ROOT / name / s) for s in named | set(re.findall(r'[\w./+-]+\.(?:cpp|cc|c)\b', commands)) if s.endswith(('.cpp', '.cc', '.c'))], set(), set()
            while todo:
                path = os.path.normpath(todo.pop())
                if path in seen: continue
                seen.add(path)
                if '/build/' in path: made.add(os.path.relpath(path, ROOT / name))
                else: todo += includes(path)
            read += bool(made)
            check(made <= named, f'{name}/Makefile: {m.group(1)} reads {sorted(made - named)}, which its rule does not name')
    check(read > 100, f'only {read} binaries read a generated file')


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
        # direct: 3 at a time (a direct mod build peaks near 2 GB)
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
        tmp = Path(tmp); parts = (run_suite, run_pch, run_trim, run_deps, lambda launcher, work: run_deps(launcher, work, off=True))

        def killed(number, name, old, new):
            """What the first part said that this mutant failed, or nothing."""
            text = LAUNCHER.read_text(); assert text.count(old) == 1, name
            mutant = tmp / f'mutant{number}' / 'objcache.py'; mutant.parent.mkdir()
            mutant.write_text(text.replace(old, new))
            try:
                for part in parts: part(mutant, mutant.parent / 'm')
            except Failed as e: return e

        with ThreadPoolExecutor(int(os.environ.get('MUTANT_JOBS') or max(2, min(6, (os.cpu_count() or 4) // 2)))) as pool:   # each in a folder of its own
            for done in [pool.submit(part, LAUNCHER, tmp / f'part{i}') for i, part in enumerate(parts)] + [pool.submit(run_generated)]: done.result()
            print('objcache: small project OK (with a precompiled header)')
            for name, why in [(name, pool.submit(killed, i, name, *change)) for i, (name, change) in enumerate(MUTANTS.items())]:
                if not why.result(): print(f'SURVIVED objcache mutant: {name}'); return 1
                print(f'KILLED objcache mutant: {name} ({why.result()})')
    if '--tree' in sys.argv:
        tree()
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main())
    except Failed as e:
        print('objcache test FAILED:', e); sys.exit(1)
