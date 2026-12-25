#!/usr/bin/env python3
"""objcache: a compiler launcher that compiles each source of a command on its own, keeps the objects in a cache
and links them, so a build only compiles what changed.

    objcache.py [--deps] COMPILER ARG..   (the Makefiles put it in front of $(CXX) and $(MINGW); OBJCACHE= turns it off)

A command such as `g++ FLAGS a.cpp b.cpp -o x.so -lfoo` becomes one `g++ FLAGS -c` per source (side by side, the
biggest first) and one link of the objects in the same order. An object is reused when the compiler, the flags, the
source and every header it read (by content) are the same. Macros named MOD_*, MODFEAT_*, MUTANT_*, DS_* or COOP_*
given with -D only count when the source or one of its own headers mentions them: a mutant build (`-DMOD_MUTANT_X`)
recompiles only the files that test that macro and links the rest from the objects of the normal build, and the
module's test builds (`-DMODFEAT_BUILD="A"`) recompile only modfeat.cpp. The binaries are the ones the single command
makes (the compiler driver compiles each source on its own anyway); warnings are replayed on reuse.

--deps writes OUTPUT.d beside what it made: a make rule with every file its objects read. The Makefiles pass it and include
those files, so an edited header makes every binary old that read it, whether or not the binary's rule names it. The
mutant drivers call the launcher without it.

Every compile on the machine takes one of OBJCACHE_SLOTS slots (default half the CPUs) and a source over 512 KB one of
OBJCACHE_BIG_SLOTS (default 3) as well (mod.cpp: near 2 GB of compiler memory; spawners.cpp, 320 KB, under 0.5 GB), so
parallel builds cannot pile up compilers. A second build that needs the same object waits for the first and reuses
it. Cache: OBJCACHE_DIR, default ~/.cache/openstrand/objcache, trimmed to OBJCACHE_MAX_GB (default 5).
OBJCACHE_LOG=FILE appends one line per object (hit/miss, seconds).
A source that a mutant macro (a -D name containing MUTANT) reaches is compiled with MUTANT_OPT (default -O0; not for MinGW) in place
of the command's -O flag: a mutant only has to behave differently, and mod.cpp compiles at -O0 in ~60% of the -O2 time.
MUTANT_OPT= keeps the command's flag (then a mutant binary is byte for byte the direct build's).
OBJCACHE_PCH=NAMES (the mod Makefile sets runtime_headers.h): a source that starts with `#include "NAME"` (its first line
of code, or the first line of code of the header its first line includes, up to four deep) compiles with that header
precompiled for its flags (-include of a cached .gch; the object is byte for byte the one without it). The
precompiled header is cached like an object (its compiler, flags, the macros it mentions and every header it read, by
content), so it is rebuilt when any of them changes and never used stale; the objects made with it list its headers as
their own. If the compiler refuses it, it reads the header itself (-Winvalid-pch says so). Kept apart from the objects,
trimmed to OBJCACHE_PCH_MAX_GB (default 4; one is ~0.5 GB), never while a build uses it.
Anything it does not understand (-E, -M.., -x, no -o, no source) runs the compiler unchanged."""
import hashlib
import json
import os
import random
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time
from concurrent.futures import ThreadPoolExecutor

SOURCE_EXT = ('.cpp', '.cc', '.cxx', '.c', '.C')
LINK_ONLY = {'-shared', '-static', '-static-libgcc', '-static-libstdc++', '-rdynamic', '-mwindows', '-mconsole', '-s'}
LINK_PREFIX = ('-l', '-L', '-Wl,')
WITH_VALUE = {'-I', '-isystem', '-iquote', '-U'}
UNHANDLED = ('-E', '-S', '-M', '-x', '-include', '-imacros', '-fsyntax-only', '-save-temps', '-flto', '-print', '-dump',
             '-v', '--', '-###', '-Xlinker', '-fprofile', '-specs', '-B', '-wrapper')
DROPPABLE = re.compile(r'(?:MOD_|MODFEAT_|MUTANT_|DS_|COOP_)[A-Za-z0-9_]*\Z')
MENTION = re.compile(rb'\b(?:MOD_|MODFEAT_|MUTANT_|DS_|COOP_)[A-Za-z0-9_]*')
BIG_SOURCE = 512 * 1024
DIRECTIVE = re.compile(rb'#[ \t]*(?:include[ \t]*"([^"\n]+)"|pragma[ \t]+once\b)')


def first_include(data):
    """The name a file's first line of code includes (`#include "NAME"`; blank lines, comments and #pragma once
    skipped), or None when its first line of code is anything else. A plain scan: a regular expression with a repeated
    group of comments and spaces backtracked for minutes over a header that starts with a long comment."""
    i, n = 0, len(data)
    while i < n:
        if data[i:i + 1].isspace():
            i += 1
        elif data.startswith(b'//', i):
            j = data.find(b'\n', i)
            i = n if j < 0 else j + 1
        elif data.startswith(b'/*', i):
            j = data.find(b'*/', i + 2)
            if j < 0:
                return None
            i = j + 2
        else:
            m = DIRECTIVE.match(data, i)
            if not m:
                return None   # the first line of code is not an include
            if m.group(1):
                return m.group(1).decode(errors='replace')
            i = m.end()
    return None


# Part of every cache key: change it when the meaning of a stored entry changes (version 2: MODFEAT_ and COOP_ macros
# became droppable, so entries whose mention lists were read without them must not be found).
CACHE_VERSION = 2


def run_unchanged(argv, deps=False):
    """The command as it stands. With DEPS its OUTPUT.d is written all the same, from what the compiler itself says it reads."""
    if not deps and os.name == 'posix':
        os.execvp(argv[0], argv)
    code = subprocess.call(argv)
    parsed = parse(argv[1:]) if deps and not code else None
    if parsed:
        sources, keep, droppable, output, _ = parsed
        said = subprocess.run([argv[0], *keep, *droppable.values(), '-MM', *sources], capture_output=True, text=True)
        if not said.returncode:
            write_rule(output, [p for line in said.stdout.replace('\\\n', ' ').splitlines() for p in dep_list(line)])
    sys.exit(code)


def cache_dir():
    if os.environ.get('OBJCACHE_DIR'):
        return os.environ['OBJCACHE_DIR']
    base = os.environ.get('XDG_CACHE_HOME') or os.path.join(os.path.expanduser('~'), '.cache')
    return os.path.join(base, 'openstrand', 'objcache')


def digest(*parts):
    h = hashlib.sha256()
    for part in parts:
        h.update(part if isinstance(part, bytes) else str(part).encode())
        h.update(b'\0')
    return h.hexdigest()


class Files:
    """Content hashes and macro mentions of the files a build reads, each file read once per run."""

    def __init__(self):
        self.lock, self.known = threading.Lock(), {}

    def read(self, path, fresh=False):
        with self.lock:
            if path in self.known and not fresh: return self.known[path]
        try:
            with open(path, 'rb') as f: data = f.read()
            value = (hashlib.sha1(data).hexdigest(), sorted({m.decode() for m in MENTION.findall(data)}))
        except OSError:
            value = (None, [])
        with self.lock: self.known[path] = value
        return value


def parse(args):
    """(sources, compile-only args, compile_c) or None when the command is not one this launcher splits."""
    sources, keep, droppable, output, compile_c, i = [], [], {}, None, False, 0
    while i < len(args):
        a = args[i]
        if a.startswith(UNHANDLED) or a.startswith('@'):
            return None
        if a == '-o':
            if i + 1 >= len(args): return None
            output, i = args[i + 1], i + 2; continue
        if a.startswith('-o') and len(a) > 2:
            output = a[2:]
        elif a == '-c':
            compile_c = True
        elif a.startswith('-D'):
            if a == '-D':
                if i + 1 >= len(args): return None
                i += 1; a = '-D' + args[i]
            name = a[2:].split('=', 1)[0]
            if DROPPABLE.match(name): droppable[name] = a
            else: keep.append(a)
        elif a in WITH_VALUE:
            if i + 1 >= len(args): return None
            keep += [a, args[i + 1]]; i += 1
        elif a in LINK_ONLY or a.startswith(LINK_PREFIX):
            pass
        elif a.startswith('-'):
            keep.append(a)
        elif a.endswith(SOURCE_EXT):
            sources.append(a)
        i += 1
    if not sources or output is None or (compile_c and len(sources) != 1):
        return None
    return sources, keep, droppable, output, compile_c


class Slots:
    """Machine-wide compile slots: lock files in the cache, taken without waiting in a loop."""

    def __init__(self, root, name, count):
        self.paths = [os.path.join(root, 'slots', f'{name}{i}.lock') for i in range(max(1, count))]
        os.makedirs(os.path.dirname(self.paths[0]), exist_ok=True)

    def take(self):
        import fcntl
        while True:
            for path in random.sample(self.paths, len(self.paths)):
                f = open(path, 'a')
                try:
                    fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB); return f
                except OSError:
                    f.close()
            time.sleep(0.05 + random.random() * 0.1)


def locked(path):
    import fcntl
    os.makedirs(os.path.dirname(path), exist_ok=True)
    f = open(path, 'a'); fcntl.flock(f, fcntl.LOCK_EX); return f


def write_atomic(path, data):
    fd, tmp = tempfile.mkstemp(dir=os.path.dirname(path), prefix='.tmp-')
    with os.fdopen(fd, 'wb') as f: f.write(data)
    os.replace(tmp, path)


def dep_list(text):
    """The prerequisites of the one rule in a dependency file written by -MMD."""
    line = text.replace('\\\n', ' ').split('\n', 1)[0]
    m = re.match(r'(?:\\.|[^:])*:', line)
    body, out, cur, i = line[m.end():] if m else '', [], '', 0
    while i < len(body):
        c = body[i]
        if c == '\\' and i + 1 < len(body) and body[i + 1] in ' #':
            cur += body[i + 1]; i += 2; continue
        if c in ' \t':
            if cur: out.append(cur); cur = ''
        else:
            cur += c
        i += 1
    if cur: out.append(cur)
    return out


def write_rule(output, read):
    """OUTPUT.d: OUTPUT's rule with every file it was made of. Each of them is a target without a recipe as well, so one
    that is gone makes OUTPUT old instead of stopping make (as the compiler's -MP does)."""
    read = sorted({os.path.normpath(p).replace('\\', '/') for p in read})
    text = ' '.join(p.replace('$', '$$').replace('#', '\\#').replace(' ', '\\ ') for p in read)
    write_atomic(output + '.d', f'{output}: {text}\n{text}:\n'.encode())


class Builder:
    def __init__(self, compiler, args, deps=False):
        self.compiler, self.args, self.deps, self.read_by = compiler, args, deps, {}
        self.root = os.path.abspath(cache_dir())
        self.files = Files()
        self.pch_names = set((os.environ.get('OBJCACHE_PCH') or '').split())
        self.pch_lock, self.pch_made, self.pch_holds, self.pch_shown = threading.Lock(), {}, [], set()
        cpus = os.cpu_count() or 4
        self.slots = Slots(self.root, 'cc', int(os.environ.get('OBJCACHE_SLOTS') or max(2, cpus // 2)))
        self.big = Slots(self.root, 'big', int(os.environ.get('OBJCACHE_BIG_SLOTS') or 3))
        self.jobs = int(os.environ.get('OBJCACHE_JOBS') or len(self.slots.paths))
        self.log = os.environ.get('OBJCACHE_LOG')
        self.out_lock = threading.Lock()
        self.temporary = []   # build folders of objects not kept: removed after the link
        exe = shutil.which(compiler)
        if not exe: raise FileNotFoundError(compiler)
        real = os.path.realpath(exe); st = os.stat(real)
        env = [f'{k}={os.environ[k]}' for k in ('CPATH', 'CPLUS_INCLUDE_PATH', 'C_INCLUDE_PATH', 'GCC_EXEC_PREFIX',
                                               'COMPILER_PATH', 'SOURCE_DATE_EPOCH') if k in os.environ]
        self.compiler_id = [real, st.st_size, st.st_mtime_ns, env]

    def note(self, source, what, seconds):
        if not self.log: return
        with self.out_lock, open(self.log, 'a') as f:
            f.write(f'{time.strftime("%H:%M:%S")} {what} {seconds:.1f}s {os.getcwd()} {source}\n')

    def lookup(self, folder, droppable, suffix='.o'):
        try:
            names = [n for n in os.listdir(folder) if n.endswith('.json')]
        except OSError:
            return None
        metas = []
        for name in names:
            try:
                with open(os.path.join(folder, name)) as f: metas.append((name, json.load(f)))
            except (OSError, ValueError):
                continue
        metas.sort(key=lambda m: -m[1].get('time', 0))
        for name, meta in metas:
            if any(self.files.read(p)[0] != h for p, h in meta['deps']):
                continue
            relevant = {n: a for n, a in droppable.items() if n in meta['mentioned']}
            if relevant != meta['macros']:
                continue
            obj = os.path.join(folder, name[:-5] + suffix)
            if not os.path.exists(obj):
                continue
            try: os.utime(os.path.join(folder, name))
            except OSError: pass
            return obj, meta
        return None

    def estimate(self, folder, source, droppable):
        """The -D macros that probably matter, from the headers an earlier compile of this source read (only to let
        builds that need different objects compile side by side; correctness comes from lookup)."""
        paths = {source}
        try:
            for name in os.listdir(folder):
                if name.endswith('.json'):
                    with open(os.path.join(folder, name)) as f: paths.update(p for p, _ in json.load(f)['deps'])
                    break
        except (OSError, ValueError, KeyError):
            d = os.path.dirname(source) or '.'
            paths.update(os.path.join(d, n) for n in os.listdir(d) if n.endswith('.h'))
        mentioned = set()
        for p in paths: mentioned.update(self.files.read(p)[1])
        return sorted(a for n, a in droppable.items() if n in mentioned)

    def mutant_opt(self, source, keep, droppable):
        """keep with its -O flag replaced by MUTANT_OPT (default -O0) when a mutant macro (a -D name containing MUTANT)
        probably reaches this source: a mutant only has to behave differently, and -O0 compiles mod.cpp in ~60% of the
        -O2 time. The guess comes from the headers the last normal compile read; it only picks the optimisation level,
        never whether an object is reused (lookup checks the macros the object really saw). MUTANT_OPT= keeps the flag."""
        opt = os.environ.get('MUTANT_OPT', '-O0')
        mutant = {n: a for n, a in droppable.items() if 'MUTANT' in n}
        if not opt or not mutant or not any(a.startswith('-O') for a in keep):
            return keep
        if 'mingw' in os.path.basename(self.compiler):
            # PE objects hold at most 32767 sections; mod.cpp at -O0 makes ~100k (as: "too many sections"), so the
            # Windows mutant builds (build/mod-no-build.dll ...) keep the command's flag.
            return keep
        normal = digest(json.dumps([CACHE_VERSION, self.compiler_id, keep, source] + ([os.getcwd()] if any(a.startswith('-g') for a in keep) else [])))
        if not self.estimate(os.path.join(self.root, 'o', normal[:2], normal), source, mutant):
            return keep
        return [opt if a.startswith('-O') else a for a in keep]

    def compile(self, source, keep, droppable):
        keep = self.mutant_opt(source, keep, droppable)
        pch = self.pch_for(source)
        base = digest(json.dumps([CACHE_VERSION, self.compiler_id, keep + (['pch:' + pch[0]] if pch else []), source] + ([os.getcwd()] if any(a.startswith('-g') for a in keep) else [])))
        folder = os.path.join(self.root, 'o', base[:2], base)
        guard = locked(os.path.join(self.root, 'locks', digest(base, *self.estimate(folder, source, droppable))[:32] + '.lock'))
        try:
            hit = self.lookup(folder, droppable)
            if hit:
                obj, meta = hit
                if meta.get('stderr'):
                    with self.out_lock: sys.stderr.write(meta['stderr']); sys.stderr.flush()
                self.note(source, 'hit', 0)
                self.read_by[source] = [p for p, _ in meta['deps']]
                return obj, 0
            made = self.precompile(pch[0], pch[1], keep, droppable) if pch else None
            os.makedirs(folder, exist_ok=True)
            work = tempfile.mkdtemp(dir=folder, prefix='.build-')
            obj, dep = os.path.join(work, 'out.o'), os.path.join(work, 'out.d')
            extra = ['-iquote', pch[1], '-include', made[0], '-Winvalid-pch'] if made else []
            cmd = [self.compiler] + keep + list(droppable.values()) + extra + ['-c', source, '-o', obj, '-MMD', '-MF', dep]
            slot = self.slots.take()
            big = self.big.take() if os.path.getsize(source) >= BIG_SOURCE else None
            started = time.time()
            try:
                done = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            finally:
                if big: big.close()
                slot.close()
            took = time.time() - started
            out = done.stdout.decode(errors='replace') + done.stderr.decode(errors='replace')
            if out:
                with self.out_lock: sys.stderr.write(out); sys.stderr.flush()
            if done.returncode:
                shutil.rmtree(work, ignore_errors=True)
                return None, done.returncode
            with open(dep) as f: deps = [p for p in dep_list(f.read()) if not self.in_cache(p)]
            if source not in deps: deps.insert(0, source)
            # The headers the precompiled header holds are this object's too (the compiler does not list them).
            if made: deps += [p for p, _ in made[1] if p not in deps]
            changed = False
            for p in deps:
                try: changed |= os.stat(p).st_mtime > started - 0.05
                except OSError: changed = True
            read = [(p, self.files.read(p, fresh=True)) for p in deps]
            self.read_by[source] = deps
            if made:   # a header edited after its precompiled copy was made: this object saw the old one
                then = dict(made[1])
                changed |= any(p in then and h != then[p] for p, (h, _) in read)
            mentioned = sorted({m for _, (_, ms) in read for m in ms})
            macros = {n: a for n, a in droppable.items() if n in mentioned}
            meta = {'deps': [(p, h) for p, (h, _) in read], 'mentioned': mentioned, 'macros': macros,
                    'stderr': out, 'time': time.time(), 'seconds': round(took, 2)}
            entry = digest(base, json.dumps(meta['deps']), json.dumps(sorted(macros.items())))[:40]
            final = os.path.join(folder, entry + '.o')
            if changed or any(h is None for _, (h, _) in read):
                # A file changed while it compiled: use the object for this link only, do not keep it.
                self.temporary.append(work)
                self.note(source, 'miss-nostore', took)
                return obj, 0
            os.replace(obj, final)
            write_atomic(os.path.join(folder, entry + '.json'), json.dumps(meta).encode())
            shutil.rmtree(work, ignore_errors=True)
            self.note(source, 'miss', took)
            if random.random() < 0.02: self.trim()
            return final, 0
        finally:
            guard.close()

    def write_deps(self, output, sources):
        write_rule(output, [p for s in sources for p in self.read_by.get(s, [s])])

    def in_cache(self, path):
        return os.path.abspath(path).startswith(self.root + os.sep)

    def pch_for(self, source):
        """(header, the folder its #include is resolved from) when OBJCACHE_PCH names the header this C++ source starts
        with: its first line of code includes it, or includes a header that starts with it (runtime.h starts with
        runtime_headers.h), up to four deep. Precompiled, it then comes in before the source's first line, as it would."""
        if not self.pch_names or source.endswith('.c'):
            return None
        path = source
        for _ in range(4):
            try:
                with open(path, 'rb') as f: name = first_include(f.read(1 << 16))
            except OSError:
                return None
            if not name:
                return None
            folder = os.path.dirname(path) or '.'
            path = os.path.normpath(os.path.join(folder, name))
            if not os.path.isfile(path):
                return None
            if name in self.pch_names:
                return name, folder
        return None

    def precompile(self, name, folder, keep, droppable):
        """The header precompiled for these flags and macros, made at most once per run: (wrapper to -include, the
        headers it read as [(path, hash)]) or None when it cannot be made (the source then compiles without it)."""
        key = json.dumps([name, folder, keep, sorted(droppable.items())])
        with self.pch_lock:
            entry = self.pch_made.setdefault(key, {'lock': threading.Lock()})
        with entry['lock']:
            if 'made' not in entry:
                entry['made'] = self.precompile_once(name, folder, keep, droppable)
            return entry['made']

    def hold(self, where, entry, wrapper):
        """A shared lock on a cached precompiled header until this run ends (trim_pch never removes a held one);
        False when it was removed between the lookup and the lock."""
        import fcntl
        f = open(os.path.join(where, entry + '.use'), 'a'); fcntl.flock(f, fcntl.LOCK_SH)
        if os.path.isfile(wrapper) and os.path.isfile(wrapper + '.gch'):
            self.pch_holds.append(f); return True
        f.close(); return False

    def show_pch(self, wrapper, text):
        with self.out_lock:
            if text and wrapper not in self.pch_shown: sys.stderr.write(text); sys.stderr.flush()
            self.pch_shown.add(wrapper)

    def precompile_once(self, name, folder, keep, droppable):
        base = digest(json.dumps([CACHE_VERSION, 'pch', self.compiler_id, keep, folder, name]))
        where = os.path.join(self.root, 'pch', base[:2], base)
        wrap_name = 'pch-' + os.path.basename(name)
        guard = locked(os.path.join(self.root, 'locks', digest(base, *sorted(droppable.values()))[:32] + '.lock'))
        try:
            hit = self.lookup(where, droppable, suffix='')
            if hit:
                path, meta = hit
                wrapper = os.path.join(path, wrap_name)
                if self.hold(where, os.path.basename(path), wrapper):
                    self.note(name, 'pch-hit', 0)
                    self.show_pch(wrapper, meta.get('stderr'))
                    return wrapper, meta['deps']
            os.makedirs(where, exist_ok=True)
            work = tempfile.mkdtemp(dir=where, prefix='.build-')
            wrapper, dep = os.path.join(work, wrap_name), os.path.join(work, 'out.d')
            with open(wrapper, 'w') as f: f.write(f'#include "{name}"\n')
            cmd = [self.compiler] + keep + list(droppable.values()) + ['-iquote', folder, '-x', 'c++-header', wrapper,
                                                                         '-o', wrapper + '.gch', '-MMD', '-MF', dep]
            slot, big = self.slots.take(), self.big.take()   # as much compiler memory as the biggest source
            started = time.time()
            try:
                done = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            finally:
                big.close(); slot.close()
            took = time.time() - started
            if done.returncode:   # the sources that include it report the error themselves
                shutil.rmtree(work, ignore_errors=True)
                self.note(name, 'pch-failed', took)
                return None
            out = done.stdout.decode(errors='replace') + done.stderr.decode(errors='replace')
            with open(dep) as f: deps = [p for p in dep_list(f.read()) if not self.in_cache(p)]
            changed = False
            for p in deps:
                try: changed |= os.stat(p).st_mtime > started - 0.05
                except OSError: changed = True
            read = [(p, self.files.read(p, fresh=True)) for p in deps]
            mentioned = sorted({m for _, (_, ms) in read for m in ms})
            macros = {n: a for n, a in droppable.items() if n in mentioned}
            meta = {'deps': [(p, h) for p, (h, _) in read], 'mentioned': mentioned, 'macros': macros,
                    'stderr': out, 'time': time.time(), 'seconds': round(took, 2)}
            if changed or any(h is None for _, (h, _) in read):
                self.temporary.append(work)   # a header changed while it compiled: for this run only
                self.note(name, 'pch-nostore', took)
                self.show_pch(wrapper, out)
                return wrapper, meta['deps']
            entry = digest(base, json.dumps(meta['deps']), json.dumps(sorted(macros.items())))[:40]
            final = os.path.join(where, entry)
            if os.path.isdir(final):
                shutil.rmtree(work, ignore_errors=True)
            else:
                os.replace(work, final)
            write_atomic(os.path.join(where, entry + '.json'), json.dumps(meta).encode())
            wrapper = os.path.join(final, wrap_name)
            if not self.hold(where, entry, wrapper):
                return None
            self.note(name, 'pch-miss', took)
            self.show_pch(wrapper, out)
            self.trim_pch()
            return wrapper, meta['deps']
        finally:
            guard.close()

    def trim_pch(self):
        """The cached precompiled headers down to 80% of OBJCACHE_PCH_MAX_GB once over it, least recently used first,
        never one a build holds; build folders older than a day go too."""
        import fcntl
        top, entries, total = os.path.join(self.root, 'pch'), [], 0
        for dirpath, dirs, names in os.walk(top):
            if os.path.basename(dirpath).startswith('.build-'):
                try:
                    if time.time() - os.stat(dirpath).st_mtime > 86400: shutil.rmtree(dirpath, ignore_errors=True)
                except OSError: pass
                continue
            for n in names:
                p = os.path.join(dirpath, n)
                try: size = os.stat(p).st_size
                except OSError: continue
                total += size
                if n.endswith('.json'):
                    try: entries.append((os.stat(p).st_mtime, dirpath, n[:-5]))
                    except OSError: pass
        limit = float(os.environ.get('OBJCACHE_PCH_MAX_GB') or 4) * 1e9
        if total <= limit:
            return
        for _, where, entry in sorted(entries):
            if total <= 0.8 * limit: break
            f = open(os.path.join(where, entry + '.use'), 'a')
            try:
                fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
            except OSError:
                f.close(); continue
            try:
                os.remove(os.path.join(where, entry + '.json'))   # first, so no lookup finds it any more
                for top_, _, names in os.walk(os.path.join(where, entry)):
                    for n in names:
                        try: total -= os.stat(os.path.join(top_, n)).st_size
                        except OSError: pass
                shutil.rmtree(os.path.join(where, entry), ignore_errors=True)
                os.remove(os.path.join(where, entry + '.use'))
            except OSError:
                pass
            finally:
                f.close()

    def trim(self):
        import fcntl
        try:
            f = open(os.path.join(self.root, 'trim.lock'), 'a'); fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError:
            return
        limit = float(os.environ.get('OBJCACHE_MAX_GB') or 5) * 1e9
        entries, total = [], 0
        for top, _, names in os.walk(os.path.join(self.root, 'o')):
            for n in names:
                p = os.path.join(top, n)
                try: st = os.stat(p)
                except OSError: continue
                total += st.st_size
                if n.endswith('.json'): entries.append((st.st_mtime, p))
            if top != os.path.join(self.root, 'o') and os.path.basename(top).startswith('.build-'):
                try:
                    if time.time() - os.stat(top).st_mtime > 86400: shutil.rmtree(top, ignore_errors=True)
                except OSError: pass
        locks = os.path.join(self.root, 'locks')
        for n in os.listdir(locks) if os.path.isdir(locks) else []:
            try:
                if time.time() - os.stat(os.path.join(locks, n)).st_mtime > 7 * 86400: os.remove(os.path.join(locks, n))
            except OSError: pass
        if total <= limit: f.close(); return
        for mtime, p in sorted(entries):
            if total <= 0.8 * limit or time.time() - mtime < 3600: break
            try:
                if os.stat(p).st_mtime != mtime: continue   # used since the walk: a build may be linking it right now
            except OSError: continue
            for q in (p, p[:-5] + '.o'):
                try: total -= os.stat(q).st_size; os.remove(q)
                except OSError: pass
        f.close()

    def run(self):
        parsed = parse(self.args)
        if parsed is None:
            run_unchanged([self.compiler] + self.args, self.deps)
        sources, keep, droppable, output, compile_c = parsed
        order = sorted(dict.fromkeys(sources), key=lambda s: -os.path.getsize(s) if os.path.exists(s) else 0)
        missing = [s for s in order if not os.path.exists(s)]
        if missing:
            run_unchanged([self.compiler] + self.args, self.deps)
        try:
            return self.build(sources, keep, droppable, output, compile_c, order)
        finally:
            for work in self.temporary: shutil.rmtree(work, ignore_errors=True)
            for f in self.pch_holds: f.close()

    def build(self, sources, keep, droppable, output, compile_c, order):
        objects = {}
        with ThreadPoolExecutor(max_workers=max(1, min(self.jobs, len(order)))) as pool:
            for source, (obj, code) in zip(order, pool.map(lambda s: self.compile(s, keep, droppable), order)):
                if code: return code
                objects[source] = obj
        if compile_c:
            tmp = output + '.objcache-tmp'
            shutil.copyfile(objects[sources[0]], tmp); os.replace(tmp, output)
            if self.deps: self.write_deps(output, sources)
            return 0
        link = [self.compiler]
        for a in self.args:
            if a == '-c': continue
            link.append(objects[a] if a in objects else a)
        code = subprocess.run(link).returncode
        if not code and self.deps: self.write_deps(output, sources)
        return code


def main():
    argv, deps = sys.argv[1:], False
    while argv:   # wrapped twice when a sub-make wraps again
        if argv[0] == '--deps': deps, argv = True, argv[1:]
        elif os.path.basename(argv[0]) in ('objcache.py', 'objcache'): argv = argv[1:]
        elif argv[0] in ('python3', 'python') and argv[1:2] == ['-B'] and argv[2:3] and argv[2].endswith('objcache.py'): argv = argv[3:]
        else: break
    if not argv:
        sys.exit(__doc__)
    if os.name != 'posix' or os.environ.get('OBJCACHE_OFF'):
        run_unchanged(argv, deps)
    try:
        builder = Builder(argv[0], argv[1:], deps)
    except (FileNotFoundError, OSError):
        run_unchanged(argv, deps)
    sys.exit(builder.run())


if __name__ == '__main__':
    main()
