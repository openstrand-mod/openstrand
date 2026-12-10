#!/usr/bin/env python3
"""Which live smokes does a change need, and which already passed on this build.

Usage: dskit select [--base REF] [--head REF] [--range A..B] [--diff-file F] [--explain] [--json] [--no-reuse]
                    [--include-changed] [--tag T]
       dskit select check                      the area map against the smoke table and the tracked files (game-free)
       smokeselect.py stamp REPORT NAME EXIT --spec SPEC --mod DIR [--deployed DLL ...] [-- SMOKE-ARGS]   (dskit smoke calls it)

The changed files (git diff -U0 against the merge base with origin/main, plus the working tree and untracked files; or the
given revisions) map to areas through smoke-areas.txt: the first plain rule a path matches, plus every "~regex" rule whose
regex matches a changed line, plus the areas of a changed smoke's own script. Files in no-run areas need no live run. Each
smoke names the areas it covers in the same file. The choice is a weighted set cover: until every touched area is covered,
take the smoke with the lowest cost per newly covered area (ties: the one that names fewer areas, then the name). Cost is
the seconds of its newest report (backlog.py's history), else the file's `seconds:`, else the kit's default for a one-copy or
a two-copy smoke; a smoke whose script the change touched costs half (it is the change's own proof).

Reuse: after every `dskit smoke` run a stamp `smoke-TAG-NAME.stamp.json` is written beside the report: the exit code, the
SHA-256 of the built mod.dll, modfeat.dll, proxy, server and swarm binaries, whether the copies held that mod.dll, the smoke's arguments,
its spec and a digest of its script with every kit module it imports, and the environment variables those scripts read. A
smoke costs nothing and is listed as reused when its newest stamp passed with the same values as the build and script now.

The design (an area map with first-match rules and regex rules over the changed lines, a greedy cover by cost, a stamp of
the binary hashes and the steps for reuse, a -Check meta-test) follows Stranded Together's tools/testenv/Select-Scenarios.ps1
(TrollTaylor/stranded-together@937adbe); this is a Python version for dskit's smokes and its own file. Exit 0; `check` 1 on a
problem; 2 on a refusal."""
import fnmatch
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import time

KIT = Path(__file__).resolve().parent
sys.path.insert(0, str(KIT)); sys.path.insert(0, str(KIT.parent))
import backlog  # noqa: E402

AREAS_FILE = KIT / 'smoke-areas.txt'
STAMP_FILES = ('mod/build/mod.dll', 'mod/build/modfeat.dll', 'redirect/build/d3dcompiler_47.dll', 'world/build/openstrand-server.exe',
               'mod/build/coop-swarm.exe')
ALWAYS_ENV = ('DSKIT_FAST',)
PLUMBING_ENV = {'DS_MOD', 'W', 'EV', 'N', 'DS_LAB', 'DS_DLL_STORE', 'HOME', 'PATH', 'TMPDIR'}   # where things are, not what a smoke does
LONG_LINE = 200          # a changed line longer than this names every feature (usage lists, log formats): not matched
CHANGED_COST = 0.5       # a smoke whose own script the change touched
AREA_RE = re.compile(r'^area\s+(\S+)((?:\s+(?:implicit|no-run))*)\s*(?::\s*(.*))?$')
NAME_RE = re.compile(r'^[a-z0-9][a-z0-9-]*$')


class Refused(Exception):
    """Cannot answer as asked: exit 2."""


# -- the area map -----------------------------------------------------------------------------------------------------
def parse_map(text):
    """{areas: {name: {implicit, no_run, text}}, rules: [{glob, regex, areas, line}], smokes: {name: {covers, select, seconds, line}},
    errors: [text]} from the text of smoke-areas.txt."""
    m = dict(areas={}, rules=[], smokes={}, errors=[])
    for n, raw in enumerate(text.splitlines(), 1):
        line = raw.strip()
        if not line or line.startswith('#'): continue
        if line.startswith('area ') or line == 'area':
            a = AREA_RE.match(line)
            if not a or not NAME_RE.match(a.group(1)): m['errors'].append(f'line {n}: bad area line: {line}'); continue
            if a.group(1) in m['areas']: m['errors'].append(f'line {n}: area {a.group(1)} declared twice'); continue
            flags = a.group(2).split()
            m['areas'][a.group(1)] = dict(implicit='implicit' in flags, no_run='no-run' in flags, text=a.group(3) or '')
            continue
        if line.startswith('smoke '):
            words = line.split()
            if len(words) < 4 or words[2] != 'covers:': m['errors'].append(f'line {n}: a smoke line is "smoke NAME covers: AREA.. [select: auto|probe] [seconds: N]"'); continue
            rec = dict(covers=[], select='auto', seconds=None, line=n); key = 'covers'
            for w in words[3:]:
                if w in ('select:', 'seconds:'): key = w[:-1]; continue
                if key == 'covers': rec['covers'].append(w)
                elif key == 'select': rec['select'] = w
                else:
                    if not w.isdigit(): m['errors'].append(f'line {n}: seconds: needs a number'); continue
                    rec['seconds'] = int(w)
            if rec['select'] not in ('auto', 'probe'): m['errors'].append(f'line {n}: select: {rec["select"]} (auto or probe)')
            if words[1] in m['smokes']: m['errors'].append(f'line {n}: smoke {words[1]} declared twice'); continue
            m['smokes'][words[1]] = rec
            continue
        words = line.split()
        if len(words) < 2: m['errors'].append(f'line {n}: a rule needs a glob and at least one area: {line}'); continue
        rx, areas = None, words[1:]
        if areas[0].startswith('~'):
            try: rx = re.compile(areas[0][1:], re.I)
            except re.error: m['errors'].append(f'line {n}: bad regex {areas[0]}'); continue
            areas = areas[1:]
            if not areas: m['errors'].append(f'line {n}: a ~regex rule needs at least one area'); continue
        m['rules'].append(dict(glob=words[0], regex=rx, areas=areas, line=n))
    for r in m['rules']:
        for a in r['areas']:
            if a not in m['areas']: m['errors'].append(f'line {r["line"]}: undeclared area {a}')
    for s, rec in m['smokes'].items():
        if not rec['covers']: m['errors'].append(f'line {rec["line"]}: smoke {s} names no area')
        for a in rec['covers']:
            if a not in m['areas']: m['errors'].append(f'line {rec["line"]}: smoke {s}: undeclared area {a}')
    return m


def scripts_of(table):
    """{script file name: [smoke names]} from the SMOKE table ({name: 'SCRIPT TAGPREFIX [args]'})."""
    out = {}
    for name, spec in table.items():
        out.setdefault(spec.split()[0], []).append(name)
    return out


def file_areas(m, path, changed=(), scripts=None):
    """{path, areas, plain (the rule line or 'script'), extra (the regex rule lines), unmapped} of one changed file."""
    p = path.replace('\\', '/')
    scripts = scripts or {}
    if p.startswith('tools/dskit/kit/') and p.count('/') == 3 and p.rsplit('/', 1)[1] in scripts:
        names = scripts[p.rsplit('/', 1)[1]]
        areas = []
        for s in names:
            for a in (m['smokes'].get(s) or {}).get('covers', []):
                if a not in areas: areas.append(a)
        return dict(path=p, areas=areas, plain='script', extra=[], unmapped=False, smokes=names)
    plain, extra = None, []
    for r in m['rules']:
        if not fnmatch.fnmatchcase(p, r['glob']): continue
        if r['regex']:
            if any(len(c) <= LONG_LINE and r['regex'].search(c) for c in changed): extra.append(r)
        elif plain is None: plain = r
    areas = []
    for r in ([plain] if plain else []) + extra:
        for a in r['areas']:
            if a not in areas: areas.append(a)
    return dict(path=p, areas=areas, plain=plain['line'] if plain else None, extra=[r['line'] for r in extra], unmapped=plain is None, smokes=[])


# -- the diff ---------------------------------------------------------------------------------------------------------
def parse_diff(lines):
    """[{path, old, status (M A D R), lines}] from `git diff -U0` text: the added and removed lines without their sign."""
    entries, cur, in_hunk = [], None, False
    for l in lines:
        mm = re.match(r'^diff --git a/(.*) b/(.*)$', l)
        if mm:
            cur = dict(path=mm.group(2), old=mm.group(1), status='M', lines=[]); entries.append(cur); in_hunk = False; continue
        if cur is None: continue
        if not in_hunk:
            if l.startswith('new file mode'): cur['status'] = 'A'
            elif l.startswith('deleted file mode'): cur['status'] = 'D'
            elif l.startswith('rename to '): cur['path'] = l[10:]; cur['status'] = 'R'
            elif l.startswith('@@'): in_hunk = True
            continue
        if l.startswith('@@'): continue
        if l.startswith(('+', '-')): cur['lines'].append(l[1:])
    return entries


def git(root, *args):
    r = subprocess.run(['git', '-C', str(root), '-c', 'core.quotepath=off', *args], capture_output=True, text=True)
    if r.returncode: raise Refused(f'git {" ".join(args)} failed: {r.stderr.strip()[:200]}')
    return r.stdout


def read_diff(root, base=None, head=None, rng=None, diff_file=None):
    """(label, entries) of the change: a diff file; A..B; BASE..HEAD; or BASE (default: the merge base with origin/main, else
    HEAD) against the working tree with the untracked files."""
    if diff_file: return f'diff file {diff_file}', parse_diff(Path(diff_file).read_text().splitlines())
    if head and not base: raise Refused('--head needs --base')
    untracked = []
    if rng: args, label = [rng], rng
    elif base and head: args, label = [base, head], f'{base} {head}'
    else:
        if not base:
            r = subprocess.run(['git', '-C', str(root), 'merge-base', 'origin/main', 'HEAD'], capture_output=True, text=True)
            base = r.stdout.strip() if r.returncode == 0 and r.stdout.strip() else 'HEAD'
        args, label = [base], f'{base[:10]} and the working tree'
        untracked = [u for u in git(root, 'ls-files', '--others', '--exclude-standard').splitlines() if u]
    entries = parse_diff(git(root, 'diff', '-U0', '--no-color', '--no-ext-diff', '--find-renames', *args).splitlines())
    for u in untracked:
        try:
            full = Path(root) / u
            content = full.read_text(errors='replace').splitlines() if full.stat().st_size < 2_000_000 else []
        except OSError: content = []
        entries.append(dict(path=u, old=u, status='A', lines=content))
    return label, entries


# -- the stamp --------------------------------------------------------------------------------------------------------
def sha256_of(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for block in iter(lambda: f.read(1 << 20), b''): h.update(block)
    return h.hexdigest()


IMPORT_RE = re.compile(r'^\s*(?:from\s+([A-Za-z_][A-Za-z0-9_]*)\s+import|import\s+([A-Za-z_][A-Za-z0-9_, ]*))', re.M)
FILE_RE = re.compile(r'''['"]([A-Za-z0-9_-]+\.(?:py|sh))['"]''')
ENV_RE = re.compile(r'''\b(?:(?:environ|env)(?:\.get|\.setdefault|\.pop)?\s*[\[(]|getenv\s*\()\s*['"]([A-Z][A-Z0-9_]*)['"]''')


def script_closure(script, kit=KIT):
    """{file name: sha256} of a smoke script and every kit module or tool it imports or names, transitively (the kit folder and
    its parent, tools/dskit)."""
    kit = Path(kit); seen = {}; todo = [script]
    while todo:
        name = todo.pop()
        if name in seen: continue
        path = next((p for p in (kit / name, kit.parent / name) if p.is_file()), None)
        if path is None: continue
        seen[name] = sha256_of(path)
        if path.suffix != '.py' and path.suffix != '.sh': continue
        text = path.read_text(errors='replace')
        for a, b in IMPORT_RE.findall(text):
            for mod in ([a] if a else [x.strip() for x in b.split(',')]):
                if mod: todo.append(mod.split()[0] + '.py')
        todo += FILE_RE.findall(text)
    return seen


def env_names(closure, kit=KIT):
    """The environment variables the files of CLOSURE read, with the ones every run reads; the kit's own plumbing (paths, session,
    lock: DS_MOD, DSKIT_*) is left out, so a pass counts in another checkout or session."""
    names = set(ALWAYS_ENV)
    for name in closure:
        path = next((p for p in (Path(kit) / name, Path(kit).parent / name) if p.is_file()), None)
        if path: names.update(ENV_RE.findall(path.read_text(errors='replace')))
    return sorted(n for n in names if n in ALWAYS_ENV or not (n in PLUMBING_ENV or n.startswith('DSKIT_')))


def build_hashes(mod_root):
    """{relative path: sha256} of the built binaries a run uses that exist now."""
    return {rel: sha256_of(Path(mod_root) / rel) for rel in STAMP_FILES if (Path(mod_root) / rel).is_file()}


def make_stamp(name, exit_code, spec, args, mod_root, deployed=(), environ=os.environ, kit=KIT, clock=time.time):
    """The stamp of one smoke run (see the module text)."""
    closure = script_closure(spec.split()[0], kit)
    names = env_names(closure, kit)
    files = build_hashes(mod_root)
    dep = [sha256_of(p) if Path(p).is_file() else None for p in deployed]
    built = files.get('mod/build/mod.dll')
    return dict(smoke=name, exit=int(exit_code), passed=int(exit_code) == 0, spec=spec, args=list(args), files=files,
                deployed=dep, deployed_ok=built is not None and dep == [built, built],
                script=hashlib.sha256(json.dumps(sorted(closure.items())).encode()).hexdigest(),
                env_keys=names, env={n: environ[n] for n in names if n in environ},
                time=time.strftime('%F %T', time.localtime(clock())))


def reusable(old, now):
    """Whether the stamp OLD of an earlier run stands for a run NOW (a stamp made for the same smoke now): it passed, the copies
    held the built mod.dll, and the binaries, spec, arguments, script digest and environment are the same."""
    if not isinstance(old, dict) or not old.get('passed') or not old.get('deployed_ok') or not old.get('files'): return False
    built = old['files'].get('mod/build/mod.dll')
    if built is None or old.get('deployed') != [built, built]: return False
    return all(old.get(k) == now.get(k) for k in ('smoke', 'files', 'spec', 'args', 'script', 'env_keys', 'env'))


def find_reusable(name, now, dirs):
    """Path of the newest stamp in DIRS (evidence folders) that reusable() accepts, or None."""
    found = []
    for d in dirs:
        for p in Path(d).glob(f'smoke-*-{name}.stamp.json'):
            try: old = json.loads(p.read_text())
            except (OSError, ValueError): continue
            if reusable(old, now): found.append((p.stat().st_mtime, p))
    return max(found)[1] if found else None


def current_stamp(name, spec, mod_root, args=(), environ=os.environ, kit=KIT):
    """The current build and script inputs to compare with a recorded run."""
    return make_stamp(name, 0, spec, args, mod_root, environ=environ, kit=kit)


# -- the selection ----------------------------------------------------------------------------------------------------
def effective(m, name):
    rec = m['smokes'][name]
    return rec['covers'] + [a for a, v in m['areas'].items() if v['implicit'] and a not in rec['covers']]


def cost_of(m, name, table, history):
    u = dict(id=name, kind='smoke', name=name, env={}, args=[], why='')
    secs, src = backlog.estimate(u, history)
    if src == 'default' and m['smokes'][name]['seconds']: return m['smokes'][name]['seconds'], 'the map'
    return secs, src


def select(m, entries, table, history=None, reused=None, include_changed=False):
    """The choice as data: files, touched, uncovered, unmapped, selected (in pick order, each {name, est, source, reason,
    reused}), run (names to run, cheapest first), reused, estimate (seconds)."""
    history, reused = history or {}, reused or {}
    scripts = scripts_of(table)
    files, touched, changed_smokes = [], [], set()
    for e in entries:
        fa = file_areas(m, e['path'], e['lines'], scripts); fa['status'] = e['status']; files.append(fa)
        if e['status'] == 'D': continue
        changed_smokes.update(fa['smokes'])
        for a in fa['areas']:
            if a in m['areas'] and not m['areas'][a]['no_run'] and a not in touched: touched.append(a)
    unmapped = [f['path'] for f in files if f['unmapped'] and f['status'] != 'D']
    info = {}
    for name, rec in m['smokes'].items():
        if name not in table: continue
        est, src = cost_of(m, name, table, history)
        w = float(est) * (CHANGED_COST if name in changed_smokes else 1)
        if name in reused: w = 0.0
        info[name] = dict(name=name, est=est, source=src, weight=w, cover=effective(m, name), n=len(rec['covers']), select=rec['select'],
                          reused=reused.get(name), changed=name in changed_smokes)
    selected, covered = [], set()

    def pick(name, reason):
        s = dict(info[name], reason=reason); selected.append(s)
        covered.update(a for a in s['cover'] if a in touched)

    if include_changed:
        for name in sorted(changed_smokes):
            if name in info and info[name]['select'] == 'auto': pick(name, 'its script changed (--include-changed)')
    cands = [s for s in info.values() if s['select'] == 'auto']
    while True:
        left = [a for a in touched if a not in covered]
        if not left: break
        best, key = None, None
        for s in cands:
            if any(x['name'] == s['name'] for x in selected): continue
            gain = [a for a in s['cover'] if a in left]
            if not gain: continue
            k = (s['weight'] / len(gain), s['n'], s['name'])
            if key is None or k < key: best, key, bestgain = s, k, gain
        if best is None: break
        why = 'covers ' + ', '.join(bestgain)
        if best['reused']: why += ' (passed on this build)'
        elif best['changed']: why += ' (its script changed: preferred)'
        pick(best['name'], why)
    run = sorted((s for s in selected if not s['reused']), key=lambda s: (s['est'], s['name']))
    return dict(files=files, touched=touched, uncovered=[a for a in touched if a not in covered], unmapped=unmapped, selected=selected,
                run=[s['name'] for s in run], reused=[s['name'] for s in selected if s['reused']],
                estimate=sum(s['est'] for s in run), info=info, norun={a: v['no_run'] for a, v in m['areas'].items()})


# -- the check --------------------------------------------------------------------------------------------------------
def check(m, table, files, kit=KIT):
    """Problems (text) of the area map: parse errors, a SMOKE name with no smoke line (no coverage) or a line for no SMOKE name,
    a smoke whose script is missing, an area no auto smoke covers, a tracked file no plain rule maps."""
    bad = list(m['errors'])
    for name in sorted(table):
        if name not in m['smokes']: bad.append(f'smoke {name}: no "smoke" line in the area map (it names no coverage)')
        script = table[name].split()[0]
        if not (Path(kit) / script).is_file(): bad.append(f'smoke {name}: script {script} is not in the kit')
    for name in sorted(m['smokes']):
        if name not in table: bad.append(f'smoke {name}: in the area map but not in dskit SMOKE')
    for a, v in m['areas'].items():
        if v['no_run'] or v['implicit']: continue
        if not any(rec['select'] == 'auto' and a in rec['covers'] for n, rec in m['smokes'].items() if n in table):
            bad.append(f'area {a}: no smoke that `dskit select` may choose covers it')
    scripts = scripts_of(table)
    for f in files:
        if file_areas(m, f, (), scripts)['unmapped']: bad.append(f'file {f}: no rule in the area map matches it')
    return bad


# -- the command line -------------------------------------------------------------------------------------------------
def fmt_s(s):
    s = int(s)
    return f'{s // 3600}h{(s % 3600) // 60:02d}m' if s >= 3600 else f'{s // 60}m{s % 60:02d}s'


def report(res, label, tag, say, explain=False):
    info = res['info']
    say(f'change: {label} ({len(res["files"])} file(s))')
    if explain:
        say('files -> areas:')
        quiet = [f for f in res['files'] if not f['unmapped'] and not [a for a in f['areas'] if not res['norun'].get(a)]]
        for f in res['files']:
            if f in quiet: continue
            if f['unmapped']: txt = 'UNMAPPED (add a rule to smoke-areas.txt)'
            elif f['plain'] == 'script': txt = f'{" ".join(f["areas"])} (the smoke script of {", ".join(f["smokes"])})'
            else: txt = ' '.join(f['areas']) or 'no live run'
            if f['extra']: txt += f' (regex rule lines {", ".join(map(str, f["extra"]))})'
            say(f'  {f["path"]:<56} {txt}' + (' (deleted)' if f['status'] == 'D' else ''))
        if quiet: say(f'  no live run: {len(quiet)} file(s)')
    say(f'touched areas ({len(res["touched"])}): {" ".join(res["touched"]) or "none"}')
    if explain:
        for s in res['selected']:
            how = f'reused {s["reused"]}' if s['reused'] else f'~{s["est"]} s ({s["source"]})'
            say(f'  {s["name"]:<16} {how}: {s["reason"]}')
        for a in res['touched']:
            who = next((s['name'] for s in res['selected'] if a in s['cover']), None)
            alts = sorted((i for i in info.values() if a in i['cover'] and i['select'] == 'auto' and i['name'] != who), key=lambda i: (i['weight'], i['name']))[:3]
            say(f'  area {a:<14} {who or "NONE: no smoke covers it"}' + (f'; else {", ".join(i["name"] + " ~" + str(i["est"]) + " s" for i in alts)}' if alts else ''))
    for p in res['unmapped']: say(f'warning: unmapped: {p} (no rule in smoke-areas.txt)')
    if res['uncovered']: say(f'warning: no smoke covers: {", ".join(res["uncovered"])}')
    for n in res['reused']: say(f'reused: {n} (a pass with this build, script and arguments)')
    if res['run']:
        say(f'{len(res["run"])} smoke(s), about {fmt_s(res["estimate"])}, one live run at a time:')
        for n in res['run']: say(f'  dskit smoke {n} {tag}-{n}      # ~{info[n]["est"]} s ({info[n]["source"]})')
    elif not res['touched']: say('no live run needed (only no-run areas touched)')
    else: say('nothing to run')


def mod_root(environ=os.environ):
    import modref
    return str(modref.mod_checkout(environ))


def select_main(argv, say=print, environ=os.environ, root=None, table=None, areas_file=None, history=None, dirs=None):
    opts = dict(base=None, head=None, range=None, diff_file=None, explain=False, json=False, reuse=True, include_changed=False, tag='s')
    i = 0
    flags = {'--explain': 'explain', '--json': 'json', '--include-changed': 'include_changed'}
    while i < len(argv):
        a = argv[i]
        if a in flags: opts[flags[a]] = True
        elif a == '--no-reuse': opts['reuse'] = False
        elif a in ('--base', '--head', '--range', '--diff-file', '--tag') and i + 1 < len(argv): opts[a[2:].replace('-', '_')] = argv[i + 1]; i += 1
        elif a in ('-h', '--help'): say(__doc__); return 0
        else: raise Refused(f'unknown argument {a} (see --help)')
        i += 1
    root = root or mod_root(environ)
    table = table if table is not None else backlog.smoke_table()
    m = parse_map(Path(areas_file or AREAS_FILE).read_text())
    if m['errors']: raise Refused('smoke-areas.txt: ' + '; '.join(m['errors'][:5]))
    label, entries = read_diff(root, opts['base'], opts['head'], opts['range'], opts['diff_file'])
    if history is None:
        names = [dict(id=n, kind='smoke', name=n, env={}, args=[], why='') for n in m['smokes'] if n in table]
        history = backlog.history_of(names, environ)
    reused = {}
    if opts['reuse']:
        dirs = backlog.notes_dirs(environ) if dirs is None else dirs
        if build_hashes(root).get('mod/build/mod.dll'):
            for n in m['smokes']:
                if n not in table: continue
                p = find_reusable(n, current_stamp(n, f'{table[n]}', root, (), environ), dirs)
                if p: reused[n] = p.name
        else: say('note: no built mod.dll: nothing can be reused (dskit build first)')
    res = select(m, entries, table, history, reused, opts['include_changed'])
    if opts['json']:
        say(json.dumps({k: res[k] for k in ('touched', 'uncovered', 'unmapped', 'run', 'reused', 'estimate')}, indent=1))
    else: report(res, label, opts['tag'], say, opts['explain'])
    return 0


def check_main(argv, say=print, root=None, table=None, areas_file=None):
    root = root or mod_root()
    table = table if table is not None else backlog.smoke_table()
    m = parse_map(Path(areas_file or AREAS_FILE).read_text())
    files = [f for f in git(root, 'ls-files').splitlines() if f]
    bad = check(m, table, files)
    for b in bad: say(f'smoke-areas: {b}')
    say(f'smoke-areas: {len(m["areas"])} areas, {len(m["rules"])} rules, {len(m["smokes"])} smokes, {len(files)} files, {len(bad)} problem(s)')
    return 1 if bad else 0


def stamp_main(argv, say=print, environ=os.environ):
    """stamp REPORT NAME EXIT --spec SPEC --mod DIR [--deployed DLL ...] [-- SMOKE-ARGS]: write REPORT's .stamp.json sibling."""
    if '--' in argv: argv, args = argv[:argv.index('--')], argv[argv.index('--') + 1:]
    else: args = []
    pos, opts, deployed, i = [], {}, [], 0
    while i < len(argv):
        if argv[i] in ('--spec', '--mod') and i + 1 < len(argv): opts[argv[i][2:]] = argv[i + 1]; i += 2
        elif argv[i] == '--deployed' and i + 1 < len(argv): deployed.append(argv[i + 1]); i += 2
        else: pos.append(argv[i]); i += 1
    if len(pos) != 3 or 'spec' not in opts or 'mod' not in opts or not pos[2].lstrip('-').isdigit():
        raise Refused('usage: smokeselect.py stamp REPORT NAME EXIT --spec SPEC --mod DIR [--deployed DLL ..] [-- ARGS]')
    report_path = Path(pos[0])
    out = report_path.with_name(report_path.name[:-5] + '.stamp.json' if report_path.name.endswith('.json') else report_path.name + '.stamp.json')
    doc = make_stamp(pos[1], pos[2], opts['spec'], args, opts['mod'], deployed, environ)
    tmp = out.with_name(out.name + '.tmp'); tmp.write_text(json.dumps(doc, indent=1)); os.replace(tmp, out)
    return 0


def main(argv=None):
    argv = list(sys.argv[1:] if argv is None else argv)
    try:
        if argv[:1] == ['check']: return check_main(argv[1:])
        if argv[:1] == ['stamp']: return stamp_main(argv[1:])
        return select_main(argv)
    except Refused as e:
        print(f'dskit select: {e}', file=sys.stderr); return 2


if __name__ == '__main__':
    sys.exit(main())
