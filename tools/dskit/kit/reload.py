#!/usr/bin/env python3
"""dskit reload: put a new feature module into a RUNNING copy without a restart (mod docs/design/hot-reload.md).

Usage: dskit reload SLOT TAG [--no-build] [--timeout S]
  SLOT, TAG  the running copy as ds.py names it (run-TAG.json for slot 0, run-TAG-sSLOT.json otherwise)
  --no-build use mod/build/modfeat.dll as it is (its build text is then not checked)
Steps: build mod/build/modfeat.dll with a FIXED build text (make -B ... MODFEAT_BUILD=PLACEHOLDER), so the mod's object
cache (tools/objcache.py) reuses every object whose source did not change (a fresh text in the -D flag missed all 16 of
them: 12-14 s, spawners.cpp alone 11-13 s; a cached relink is about 0.6 s); skipped when the module's sources and built
DLL are unchanged since the last build (stamp in mod/build/.modfeat-stamp.json; DSKIT_REBUILD=1 forces a build). The
staged copy gets a fresh build text (kYYYYmmdd-HHMMSS, the same length) written over the placeholder (stamp_build: the
placeholder must be there whole and nowhere in pieces, else the kit builds with the fresh text in the flag as before).
It goes into the copy's mod folder as modfeat-<build>.dll; `puppet.cargo` is written directly
(`reload modfeat-<build>.dll <stamp>`); only newly appended bytes of the mod log are read every 0.1 s for the
mod's `FEAT loaded|reloaded ... build <build>` line; then one alive check and one fault check: the CRASH/HANG records
appended to this run's own crash log (crash-<stamp>.log) since the command (never a scan of the folder: s0 had 1911
crash logs, and stat-ing them over the Windows drive took 6.5 s of a 7.4 s reload). Per-step seconds go into the
JSON line (`steps`) and the result line.
Exit 0 only then; 1 when the mod answered `FEAT reload failed`, did not answer, the game ended, or a new CRASH/HANG
record appeared; 2 for usage or a copy that is not running.
Never launches, deploys or stops a game and takes no live lock: it works on whatever copy runs (a probe's, a warm
session's), and the copy needs puppet_probe (the lab command files) and the feature-module build of mod.dll and the
redirect proxy. The kit's copy of the DLL is deleted once the mod has made its own staged copy."""
import hashlib
import json
import os
import re
import subprocess
import sys
import time
from datetime import datetime
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import crashlog  # noqa: E402
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))   # dsconfig: beside the kit
import dsconfig  # noqa: E402

ANSWER = re.compile(r'^FEAT (loaded|reloaded) generation (\d+) (\S+) \((\S+) build (\S+)\) in (\d+) ms.*$', re.M)
FAILED = re.compile(r'^FEAT (?:reload failed|refused): .*$', re.M)
FAULT = crashlog.FAULT

LAB = dsconfig.COPIES
POLL = 0.1
CMD_WAIT = 10.0
DEAD_CHECK = 2.0
STAMP_NAME = '.modfeat-stamp.json'
# The fixed build text the module is compiled with (16 bytes, as build_text()'s kYYYYmmdd-HHMMSS); each staged copy gets
# a fresh text written over it.
PLACEHOLDER = 'kDSKITBUILD@@@@@'

_VAR_DEF = re.compile(r'^\s*([A-Za-z_][A-Za-z0-9_]*)\s*(\+=|::=|:=|\?=|=)\s*(.*)$')
_VAR_REF = re.compile(r'\$(?:\(([A-Za-z_][A-Za-z0-9_]*)\)|\{([A-Za-z_][A-Za-z0-9_]*)\})')
_INCLUDE = re.compile(r'^\s*#\s*include\s*"([^"]+)"', re.M)
_SKIP_DIRS = {'build', '.git', '__pycache__'}


class NotRunning(Exception):
    """Raised when the recorded copy is confirmed not running before it ever consumed the command."""


def build_text(now=None):
    """The module's build text for this reload: k + local time, unique per second."""
    return 'k' + (now or datetime.now()).strftime('%Y%m%d-%H%M%S')


def source_name(build):
    """What the kit writes into the mod folder (the mod stages its own copy from it)."""
    name = f'modfeat-{build}.dll'
    assert re.fullmatch(r'modfeat[A-Za-z0-9._-]*\.dll', name) and len(name) <= 64 and '..' not in name, name
    return name


def answer(text, build):
    """(verdict, line) for the log text written since the command: ('ok', line) when the module of `build` (None: any)
    was loaded, ('failed', line) for a refusal, (None, None) while neither is there. A load of another build is a
    failure: the mod answered for a different file."""
    failed = FAILED.search(text)
    for m in ANSWER.finditer(text):
        if failed and failed.start() < m.start():
            break
        if build is None or m.group(5) == build:
            return 'ok', m.group(0)
        return 'failed', m.group(0) + f'  (expected build {build})'
    if failed:
        return 'failed', failed.group(0)
    return None, None


def run_file(ev, slot, tag):
    return Path(ev) / (f'run-{tag}.json' if slot == 0 else f'run-{tag}-s{slot}.json')


def crash_log(mod_data, stamp):
    """This run's crash log (the redirect proxy names it crash-<pid>-<created:016x>.log, the mod log's stamp)."""
    return crashlog.crash_log(mod_data, stamp)


def crash_size(mod_data, stamp):
    return crashlog.size(crash_log(mod_data, stamp))


def faults(mod_data, stamp, offset=0):
    """CRASH/HANG records appended to this run's crash log after byte `offset` (crashlog.records; 0 when it has none).
    One file read by name: no scan of the folder (thousands of crash logs over the Windows drive)."""
    return crashlog.records(crash_log(mod_data, stamp), offset) or 0


def read_new(log, offset):
    """Read only bytes appended to `log` after byte `offset`; return (new_bytes, new_offset)."""
    try:
        with open(log, 'rb') as f:
            f.seek(offset)
            data = f.read()
    except FileNotFoundError:
        return b'', offset
    return data, offset + len(data)


def check_alive(rf, pid):
    """True when Windows confirms ds.exe with PID is running, False when gone or unknown.
    Tries winproc.running(pid) first (~0.2 s), falling back to Bridge().status(rf) on interop failure."""
    import winproc
    v = winproc.running(pid)
    if v is None:
        from redirect_support import Bridge
        v = (Bridge().status(rf) or {}).get('alive')
    return v is True


def send_command(folder, name, body, wait=None, poll=None, profile=None, alive=None,
                 sleep=time.sleep, clock=time.time):
    """Write a lab command file (e.g. puppet.cargo) directly, matching ds.py's atomic .tmp -> replace protocol.
    Waits up to `wait` seconds if an earlier command file is still pending; raises NotRunning if a pending file
    belongs to a dead copy, or RuntimeError if the mod is not ticking."""
    wait = CMD_WAIT if wait is None else wait
    poll = POLL if poll is None else poll
    folder = Path(folder)
    target = folder / name
    tmp = target.with_suffix('.tmp')
    if profile is not None:
        from common import safe_destination
        target = safe_destination(target, profile)
        tmp = safe_destination(tmp, profile)
    deadline = clock() + wait
    checked_alive = False
    while target.exists():
        if not checked_alive and alive is not None:
            checked_alive = True
            if not alive():
                raise NotRunning()
        if clock() >= deadline:
            break
        sleep(poll)
    if target.exists():
        raise RuntimeError(f'{name} still pending; mod not ticking?')
    tmp.write_text(body)
    tmp.replace(target)
    return target


def wait_answer(log, offset, build, timeout, poll=None, sleep=time.sleep, clock=time.time,
                cmd_file=None, alive=None, dead_check=None):
    """Poll `log` from byte `offset` every `poll` s, reading only newly appended bytes.
    If `cmd_file` and `alive` are given and no bytes arrive within `dead_check` s while `cmd_file` is still
    untouched, checks `alive()` once so a dead copy does not wait the full timeout.
    Returns (verdict, line, new_offset, new_bytes, alive_seen)."""
    poll = POLL if poll is None else poll
    dead_check = DEAD_CHECK if dead_check is None else dead_check
    start = clock()
    deadline = start + timeout
    buf = bytearray()
    alive_seen = None
    checked_dead = False
    while True:
        chunk, offset = read_new(log, offset)
        if chunk:
            buf.extend(chunk)
            verdict, line = answer(buf.decode('utf-8', 'replace'), build)
            if verdict:
                return verdict, line, offset, len(buf), alive_seen
        now = clock()
        if now >= deadline:
            return None, None, offset, len(buf), alive_seen
        if (not checked_dead and alive is not None and cmd_file is not None
                and not buf and (now - start) >= dead_check and Path(cmd_file).exists()):
            checked_dead = True
            alive_seen = bool(alive())
            if not alive_seen:
                return None, None, offset, len(buf), False
        sleep(min(poll, max(0.0, deadline - now)))


def parse_makefile_vars(text):
    """Extract top-level Makefile variable assignments, joining backslash continuations."""
    joined = re.sub(r'\\\r?\n[ \t]*', ' ', text)
    vars_ = {}
    for raw in joined.splitlines():
        if raw.startswith('\t'):
            continue
        line = raw.split('#', 1)[0]
        m = _VAR_DEF.match(line)
        if not m:
            continue
        name, op, val = m.group(1), m.group(2), m.group(3).strip()
        if op == '+=':
            vars_[name] = (vars_.get(name, '') + ' ' + val).strip()
        elif op == '?=':
            vars_.setdefault(name, val)
        else:
            vars_[name] = val
    return vars_


def expand_make_var(name, vars_, seen=()):
    if name not in vars_ or name in seen:
        return None
    def repl(m):
        ref = m.group(1) or m.group(2)
        sub = expand_make_var(ref, vars_, seen + (name,))
        return m.group(0) if sub is None else sub
    return _VAR_REF.sub(repl, vars_[name])


def _is_test_file(path):
    return path.stem.endswith('_test') or path.name.startswith('test_')


def _walk_mod(mod_src, exts):
    found = []
    for dirpath, dirnames, filenames in os.walk(mod_src):
        dirnames[:] = sorted(d for d in dirnames if d not in _SKIP_DIRS)
        for fn in sorted(filenames):
            p = Path(dirpath) / fn
            if p.suffix.lower() in exts and not _is_test_file(p):
                found.append(p)
    return found


def module_sources(mod_src):
    """Return (sorted resolved files, sorted missing MODFEAT_SRC tokens) that affect mod/build/modfeat.dll:
    Makefile, MODFEAT_SRC sources (or all non-test .cpp/.c if MODFEAT_SRC cannot be statically expanded),
    all non-test .h/.hpp under mod_src, and transitive #include \"...\" headers reachable from them."""
    mod_src = Path(mod_src)
    files = set()
    missing = []
    makefile = mod_src / 'Makefile'
    cpp_files = None
    if makefile.is_file():
        files.add(makefile.resolve())
        vars_ = parse_makefile_vars(makefile.read_text(errors='replace'))
        expanded = expand_make_var('MODFEAT_SRC', vars_)
        if expanded is not None and '$' not in expanded:
            tokens = expanded.split()
            if tokens:
                cpp_files = []
                for tok in tokens:
                    p = mod_src / tok
                    if p.is_file():
                        cpp_files.append(p.resolve())
                    else:
                        missing.append(tok)
    if cpp_files is None:
        cpp_files = [p.resolve() for p in _walk_mod(mod_src, {'.cpp', '.c'})]
    files.update(cpp_files)
    for h in _walk_mod(mod_src, {'.h', '.hpp'}):
        files.add(h.resolve())
    queue = list(files)
    visited = set(files)
    while queue:
        cur = queue.pop()
        if cur.name == 'Makefile':
            continue
        try:
            text = cur.read_text(errors='replace')
        except OSError:
            continue
        for inc in _INCLUDE.findall(text):
            for base in (cur.parent, mod_src):
                cand = (base / inc).resolve()
                if cand.is_file():
                    if cand not in visited:
                        visited.add(cand)
                        files.add(cand)
                        queue.append(cand)
                    break
    return sorted(files), sorted(set(missing))


def file_sha256(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for block in iter(lambda: f.read(1 << 20), b''):
            h.update(block)
    return h.hexdigest()


def module_sources_hash(mod_src):
    """Deterministic SHA-256 over the feature module's sources, headers, and Makefile."""
    mod_src = Path(mod_src).resolve()
    files, missing = module_sources(mod_src)
    h = hashlib.sha256()
    for p in files:
        try:
            rel = p.relative_to(mod_src).as_posix()
        except ValueError:
            rel = os.path.relpath(p, mod_src).replace('\\', '/')
        data = p.read_bytes()
        h.update(f'F:{rel}:{len(data)}\0'.encode('utf-8'))
        h.update(data)
    for tok in missing:
        h.update(f'M:{tok}\0'.encode('utf-8'))
    return h.hexdigest()


def stamp_path(mod_src):
    return Path(mod_src) / 'build' / STAMP_NAME


def load_build_stamp(mod_src):
    p = stamp_path(mod_src)
    try:
        data = json.loads(p.read_text())
        if isinstance(data, dict):
            return data
    except (OSError, ValueError):
        pass
    return None


def save_build_stamp(mod_src, sources_sha256, dll_sha256, build):
    p = stamp_path(mod_src)
    p.parent.mkdir(parents=True, exist_ok=True)
    tmp = p.with_suffix('.tmp')
    tmp.write_text(json.dumps({'sources_sha256': sources_sha256, 'dll_sha256': dll_sha256, 'build': build}) + '\n')
    tmp.replace(p)


def cached_build(mod_src, dll, src_hash):
    """Return the staged build text if sources and built DLL are unchanged since the last staged build, else None."""
    if os.environ.get('DSKIT_REBUILD') == '1':
        return None
    if not Path(dll).is_file():
        return None
    st = load_build_stamp(mod_src)
    if not st or not isinstance(st.get('build'), str) or not st['build']:
        return None
    if st.get('sources_sha256') != src_hash:
        return None
    if st.get('dll_sha256') != file_sha256(dll):
        return None
    return st['build']


def stamp_build(data, build, placeholder=PLACEHOLDER):
    """DLL bytes with every copy of the placeholder build text replaced by `build` (same length), or None when that is
    not safe: no whole placeholder, or a 4-byte piece of it outside the whole copies (the compiler split the text into
    immediates somewhere: that copy would keep the placeholder)."""
    ph, new = placeholder.encode('ascii'), build.encode('ascii')
    if len(ph) != len(new) or ph not in data:
        return None
    rest = data.replace(ph, b'\0' * len(ph))
    if any(ph[i:i + 4] in rest for i in range(0, len(ph) - 3)):
        return None
    return data.replace(ph, new)


def run_make(mod_src, build):
    return subprocess.run(
        ['make', '-B', '-C', str(mod_src), 'build/modfeat.dll', f'MODFEAT_BUILD={build}'],
        capture_output=True, text=True,
    )


def build_module(mod_src, dll, steps, clock=time.time):
    """(build text the DLL carries or None, skipped, error). The fixed placeholder build when it can be stamped, else
    (a Makefile or compiler that does not keep the placeholder whole) a build with a fresh text in the flag, as before."""
    t = clock(); src_hash = module_sources_hash(mod_src); steps['hash'] = round(clock() - t, 3)
    cached = cached_build(mod_src, dll, src_hash)
    if cached is not None:
        return cached, True, None
    t = clock()
    for build in (PLACEHOLDER, None):
        build = build or build_text()
        b = run_make(mod_src, build)
        if b.returncode:
            stamp_path(mod_src).unlink(missing_ok=True); steps['make'] = round(clock() - t, 3)
            return None, False, 'reload: build failed\n' + (b.stdout + b.stderr)[-2000:]
        if not dll.is_file():
            break
        data = dll.read_bytes()
        if build != PLACEHOLDER or stamp_build(data, 'k00000000-000000') is not None:
            save_build_stamp(mod_src, src_hash, hashlib.sha256(data).hexdigest(), build)
            steps['make'] = round(clock() - t, 3)
            return build, False, None
        steps['placeholder_refused'] = True   # not stampable: the slow way, a fresh text in the flag
    steps['make'] = round(clock() - t, 3)
    return None, False, None


def main(argv):
    args = [a for a in argv if not a.startswith('--')]
    opts = {a for a in argv if a.startswith('--')}
    timeout = 30.0
    for i, a in enumerate(argv):
        if a == '--timeout' and i + 1 < len(argv):
            timeout = float(argv[i + 1]); args.remove(argv[i + 1]); opts.discard('--timeout')
    if len(args) != 2 or not args[0].isdigit() or opts - {'--no-build', '--timeout'}:
        print(__doc__.splitlines()[2], file=sys.stderr); return 2
    slot, tag = int(args[0]), args[1]
    t0 = time.time(); steps = {}
    import kitenv
    if kitenv.DS not in sys.path:
        sys.path.insert(0, kitenv.DS)
    from common import load_profile, safe_destination
    ev, mod_src = Path(kitenv.N + '-live'), Path(kitenv.W) / 'mod'
    inst = LAB / f's{slot}'
    rf = run_file(ev, slot, tag)
    if not rf.exists():
        print(f'reload: no {rf.name}: no copy launched as slot {slot} tag {tag}', file=sys.stderr); return 2
    r = json.loads(rf.read_text()); stamp = f"{r['pid']}-{r['created']:016x}"
    alive_fn = lambda: check_alive(rf, r['pid'])
    steps['start'] = round(time.time() - t0, 3)
    build = None
    build_skipped = False
    dll = mod_src / 'build' / 'modfeat.dll'
    if '--no-build' not in opts:
        build, build_skipped, error = build_module(mod_src, dll, steps)
        if error:
            print(error, file=sys.stderr); return 1
    if not dll.is_file():
        print(f'reload: no {dll}', file=sys.stderr); return 2
    built = time.time()
    # The staged copy: a fresh build text over the placeholder (also for --no-build when the DLL carries it).
    t = time.time(); data = dll.read_bytes()
    fresh = build_text()
    stamped = stamp_build(data, fresh)
    if stamped is not None:
        data, build = stamped, fresh
    elif build == PLACEHOLDER:   # the stamp said stampable; the DLL changed since: refuse rather than guess
        print('reload: mod/build/modfeat.dll no longer carries the placeholder build text: build again (DSKIT_REBUILD=1)', file=sys.stderr); return 1
    name = source_name(build or fresh)
    folder = inst / 'redirect-data' / 'mod'
    profile = load_profile()
    target = safe_destination(folder / name, profile)
    tmp = safe_destination(folder / (name + '.tmp'), profile)
    tmp.write_bytes(data); tmp.replace(target)
    log = folder / f'mod-{stamp}.log'
    offset = log.stat().st_size if log.exists() else 0
    crash_offset = crash_size(inst / 'redirect-data', stamp)
    steps['stage'] = round(time.time() - t, 3)
    cmd_body = f'reload {name} {stamp}\n'
    sent_at = time.time()
    try:
        cmd_file = send_command(folder, 'puppet.cargo', cmd_body, profile=profile, alive=alive_fn)
    except NotRunning:
        target.unlink(missing_ok=True)
        print(f'reload: the copy of {rf.name} is not running', file=sys.stderr); return 2
    except (OSError, RuntimeError, ValueError) as e:
        print('reload: command not sent: ' + str(e).strip()[-300:], file=sys.stderr)
        target.unlink(missing_ok=True); return 1
    t = time.time(); steps['send'] = round(t - sent_at, 3)
    verdict, line, offset, new_bytes, alive_seen = wait_answer(
        log, offset, build, timeout, cmd_file=cmd_file, alive=alive_fn)
    steps['answer'] = round(time.time() - t, 3); t = time.time()
    alive = False if alive_seen is False else alive_fn()
    steps['alive'] = round(time.time() - t, 3); t = time.time()
    crash = faults(inst / 'redirect-data', stamp, crash_offset)
    steps['faults'] = round(time.time() - t, 3)
    target.unlink(missing_ok=True)   # the mod copied it to its own staged name; ours is not loaded
    if verdict is None and not alive and not crash and new_bytes == 0 and cmd_file.exists():
        try:
            if cmd_file.read_text() == cmd_body:
                cmd_file.unlink(missing_ok=True)
        except OSError:
            pass
        print(f'reload: the copy of {rf.name} is not running', file=sys.stderr); return 2
    build_note = ' (unchanged)' if build_skipped else ''
    steps['total'] = round(time.time() - t0, 3)
    took = (f'build {built - t0:.1f} s{build_note}, reload {time.time() - sent_at:.1f} s; '
            + ', '.join(f'{k} {v:.2f}' for k, v in steps.items() if isinstance(v, float)))
    record = {'slot': slot, 'tag': tag, 'build': build, 'file': name, 'verdict': verdict or 'no answer', 'line': line,
              'alive': alive, 'faults': crash, 'seconds': round(time.time() - t0, 1), 'build_skipped': build_skipped,
              'steps': steps}
    with (ev / f'reload-{tag}-s{slot}.jsonl').open('a') as f: f.write(json.dumps(record) + '\n')
    if verdict == 'ok' and alive and not crash:
        print(f'RELOADED {line}  ({took})'); return 0
    why = line or f'no FEAT answer within {timeout:g} s (puppet_probe on? the feature-module build of mod.dll and the redirect proxy deployed?)'
    if not alive: why += '; the game is not running any more'
    if crash: why += f'; {crash} new CRASH/HANG record(s)'
    print(f'RELOAD FAILED: {why}  ({took})', file=sys.stderr); return 1


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
