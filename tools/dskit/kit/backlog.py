#!/usr/bin/env python3
"""The live-proof backlog: the features of the mod repository's docs/status/features.toml that wait for a live test
(`next = "live-test"`), proven in one unattended batch by the smokes and probes that cover them.

Usage: dskit backlog [--only REGEX] [--dry] [--no-deploy] TAG
       dskit backlog --list [--only REGEX]          the features with their units (no TAG, no session)
       python3 backlog.py check [--features FILE]   backlog.json against the mod's features.toml (game-free)

backlog.json (this folder) maps every live-test feature id to the units that prove it (`smokes`; [] = none exists, with
`missing` saying what to write), why, setup, `two_pcs` (needs two PCs: different homes, real internet, servers on two PCs,
a fresh PC, three or more real games), `proxy` (the smoke is the one-PC stand-in) and `related` (units that
prove only a prerequisite: shown, never run). A unit is a SMOKE-table name of dskit, `probe:NAME` or a key of the file's
`units` (a smoke with environment or arguments added).

The run: every distinct unit of the selected features once (a unit two features share runs once), one after another, each
as `dskit smoke NAME TAG-UNIT` (or `dskit probe`), the whole batch under the one live lock `dskit backlog` takes (nothing
else can touch the copies between two units), after one build and one deploy. One failing, refused or crashed unit never
stops the batch; each unit has a time limit and its process group is killed with it. After every unit the report is written,
so a batch that is killed leaves what it had: <evidence>/backlog-TAG.json and .md, per feature PASS / FAIL / NOT RUN with the
smoke reports (<evidence>/smoke-TAG-UNIT-NAME.json) and seconds.

A feature is PASS when every one of its units passed (its `missing` text then says what the smokes still do not cover),
FAIL when one failed or crashed, NOT RUN otherwise: no unit exists (`smokes: []`), two PCs are needed (the batch runs on one
PC: a feature's `proxy` flag says its smoke is the one-PC stand-in), a unit was refused before it launched (exit 2), or
the batch stopped first. --dry prints the plan and the estimated seconds (the unit's `seconds` in the newest report of any
earlier run, else a default per kind) and starts nothing: no game, no lock, no build. Exit 0 when every selected feature passed, 1 when a unit failed or
a feature stayed NOT RUN, 2 refused before anything ran."""
import json
import os
from pathlib import Path
import re
import shlex
import signal
import subprocess
import sys
import time

KIT = Path(__file__).resolve().parent
sys.path.insert(0, str(KIT)); sys.path.insert(0, str(KIT.parent))

MAP = KIT / 'backlog.json'
# The smokes and probes that launch one copy (the others launch both): only the time estimate differs.
ONE_COPY = ('collection', 'extramod', 'freebuild', 'input', 'online', 'shared')
TAG_RE = re.compile(r'[A-Za-z0-9][A-Za-z0-9_-]{0,9}')   # the longest unit tag adds -UNIT (14)
# Seconds a unit is expected to take when no earlier report knows: a one-copy smoke, a two-copy smoke, a probe, the matrix, ...
DEFAULT_S = dict(one=900, two=1500, probe=900, matrix=2400, census=4200, showcase=9000)
# The outer limit of one unit (the kit's own limits are inside: 1500 s, 2700 s + 600, a probe's 2700 s, matrix 7200 s).
LIMIT_S = dict(smoke=4500, probe=4500, matrix=8400, census=7800, showcase=10800)
WORST = ('FAIL', 'NOT RUN', 'PASS')


class Refused(Exception):
    """The batch cannot start as asked: exit 2, nothing was started."""


# -- the data ---------------------------------------------------------------------------------------------------------
def load_map(path=MAP):
    def once(pairs):   # a name twice in one table: the second would win without a word
        names = [k for k, _ in pairs]
        for k in names:
            if names.count(k) > 1: raise Refused(f'{path}: {k!r} is there twice')
        return dict(pairs)
    data = json.loads(Path(path).read_text(), object_pairs_hook=once)
    if not isinstance(data.get('features'), dict): raise Refused(f'{path}: no "features" table')
    return data


def smoke_table(dskit=None):
    """{name: 'SCRIPT TAGPREFIX [args]'} from dskit's SMOKE=(...) declaration, read from the text (no bash)."""
    text = Path(dskit or KIT / 'dskit').read_text()
    m = re.search(r'declare -A SMOKE=\((.*?)\)\n', text, re.S)
    if not m: raise Refused('dskit: no SMOKE table')
    return dict(re.findall(r'\[([A-Za-z0-9_]+)\]="([^"]*)"', m.group(1)))


def probe_names(dskit=None):
    m = re.search(r'^PROBES="([^"]*)"', Path(dskit or KIT / 'dskit').read_text(), re.M)
    return m.group(1).split() if m else []


def unit_of(uid, bmap, table, probes):
    """The unit a name in a feature's `smokes` stands for: {id, kind, name, env, args, why}; Refused when it is none."""
    variants = bmap.get('units') or {}
    if uid in variants:
        v = variants[uid]
        if v.get('probe'):   # some steps of a probe
            if v['probe'] not in probes: raise Refused(f'unit {uid}: no dskit probe {v["probe"]!r}')
            return dict(id=uid, kind='probe', name=v['probe'], env=dict(v.get('env') or {}), args=list(v.get('args') or []), why=v.get('why', ''))
        if v.get('smoke') not in table: raise Refused(f'unit {uid}: smoke {v.get("smoke")!r} is not in dskit SMOKE')
        return dict(id=uid, kind='smoke', name=v['smoke'], env=dict(v.get('env') or {}), args=list(v.get('args') or []), why=v.get('why', ''))
    if uid.startswith('probe:'):
        name = uid[6:]
        if name not in probes: raise Refused(f'unit {uid}: no dskit probe {name!r} ({" ".join(probes)})')
        return dict(id=uid, kind='probe', name=name, env={}, args=[], why='')
    if uid not in table: raise Refused(f'unit {uid!r} is no SMOKE name of dskit, no "probe:NAME" and no key of "units"')
    return dict(id=uid, kind='smoke', name=uid, env={}, args=[], why='')


def check_map(bmap, table, probes, feature_ids=None):
    """Problems of backlog.json (a list of text): unknown units, a feature without smokes and without `missing`, a feature
    not in (or only in) features.toml's live-test ids FEATURE_IDS."""
    bad = []
    for fid, f in bmap['features'].items():
        if not isinstance(f.get('smokes'), list): bad.append(f'{fid}: "smokes" is not a list'); continue
        if not isinstance(f.get('two_pcs'), bool): bad.append(f'{fid}: "two_pcs" must be true or false')
        if not f.get('why'): bad.append(f'{fid}: no "why"')
        if not f['smokes'] and not f.get('missing'): bad.append(f'{fid}: no smoke and no "missing" naming what to write')
        for u in f['smokes'] + list(f.get('related') or []):
            try: unit_of(u, bmap, table, probes)
            except Refused as e: bad.append(f'{fid}: {e}')
    if feature_ids is not None:
        for fid in sorted(set(feature_ids) - set(bmap['features'])): bad.append(f'{fid}: a live-test feature without an entry')
        for fid in sorted(set(bmap['features']) - set(feature_ids)): bad.append(f'{fid}: an entry whose feature is no live-test one (any more)')
    return bad


def live_test_ids(features_toml):
    """The ids of the `next = "live-test"` features, read with the mod repository's own TOML-subset reader."""
    root = Path(features_toml).resolve().parents[2]
    sys.path.insert(0, str(root / 'tools'))
    try:
        import status
        data = status.load_toml(Path(features_toml))
    finally:
        sys.path.remove(str(root / 'tools'))
    return [f['id'] for f in data['feature'] if f.get('next') == 'live-test']


# -- history, estimates ---------------------------------------------------------------------------------------------------
def copies_of(u):
    """1 for a unit that launches one copy (a probe, ONE_COPY), else 2."""
    return 1 if u['kind'] == 'probe' or u['name'] in ONE_COPY else 2


def notes_dirs(environ=os.environ):
    """The configured evidence folders for each run, with BACKLOG_NOTES as an override."""
    if environ.get('BACKLOG_NOTES'): root = Path(environ['BACKLOG_NOTES'])
    else:
        import dsconfig
        root = dsconfig.EVIDENCE
    return sorted(root.glob('*-live')) if root.is_dir() else []


def history_of(units, environ=os.environ):
    """{unit id: (seconds, source)} from earlier reports: an earlier backlog report's unit seconds, else the newest report of
    the unit's smoke or probe (smoke-TAG-NAME.json, probe-TAG-NAME.json) that has `seconds`, a passing one first."""
    found = {}
    folders = notes_dirs(environ)
    if not folders: return found
    reports = {}
    for d in folders:
        for p in d.glob('backlog-*.json'):
            try: doc = json.loads(p.read_text())
            except (OSError, ValueError): continue
            for key, rec in (doc.get('units') or {}).items():
                if isinstance(rec, dict) and rec.get('status') in ('PASS', 'FAIL') and rec.get('seconds'):
                    reports.setdefault(key, []).append((p.stat().st_mtime, float(rec['seconds']), 'earlier backlog run'))
    for u in units:
        names = reports.get(u['id'], [])
        pattern = f"{'smoke' if u['kind'] == 'smoke' else 'probe'}-*-{u['name']}.json"
        for d in folders:
            for p in d.glob(pattern):
                try: doc = json.loads(p.read_text())
                except (OSError, ValueError): continue
                s = doc.get('seconds') if isinstance(doc, dict) else None
                if isinstance(s, (int, float)) and s > 0 and not u['env'] and not u['args']:
                    names.append((p.stat().st_mtime + (1e9 if doc.get('pass') else 0), float(s), f'report {p.name}'))
        if names:
            best = max(names)
            found[u['id']] = (best[1], best[2])
    return found


def estimate(u, history):
    """(seconds, source) the unit is expected to take."""
    if u['id'] in history and not (u['name'] == 'matrix' and history[u['id']][0] < DEFAULT_S['matrix'] / 4):   # a matrix report of a few rows says little
        s, src = history[u['id']]
    else:
        kind = 'matrix' if u['name'] == 'matrix' else u['name'] if u['name'] in ('census', 'showcase') else 'probe' if u['kind'] == 'probe' else 'one' if copies_of(u) == 1 else 'two'
        s, src = DEFAULT_S[kind], 'default'
    return round(s), src


def limit_of(u):
    if u['name'] in LIMIT_S: return LIMIT_S[u['name']]
    return LIMIT_S[u['kind']]


# -- the plan -----------------------------------------------------------------------------------------------------------
def plan(bmap, table, probes, only=None, history=None):
    """The run as data: {features: {id: {...verdict-so-far, reason}}, runs: [{key, unit, features, est, source}]}.

    A feature with no smokes, or one that needs two PCs, is NOT RUN with its reason and puts nothing in `runs`. A unit shared
    by features is one run (key = id)."""
    history = history or {}
    pat = re.compile(only) if only else None
    ids = [f for f in bmap['features'] if pat is None or pat.search(f)]
    if not ids: raise Refused(f'--only {only!r} matches no feature')
    feats, runs, by_key = {}, [], {}
    for fid in ids:
        f = bmap['features'][fid]
        rec = dict(id=fid, verdict=None, reason='', units=[], two_pcs=bool(f.get('two_pcs')), proxy=bool(f.get('proxy')),
                   missing=f.get('missing', ''), why=f.get('why', ''), related=list(f.get('related') or []))
        feats[fid] = rec
        if not f['smokes']:
            rec.update(verdict='NOT RUN', reason='no smoke proves it: ' + (f.get('missing') or 'unmapped'))
            continue
        if f.get('two_pcs'):
            rec.update(verdict='NOT RUN', reason='needs two PCs: this batch runs on one')
            continue
        for key in f['smokes']:
            u = unit_of(key, bmap, table, probes)
            if key not in by_key:
                secs, src = estimate(u, history)
                by_key[key] = dict(key=key, unit=u, features=[], est=secs, source=src, tag_suffix=u['id'].replace('probe:', ''))
                runs.append(by_key[key])
            if fid not in by_key[key]['features']: by_key[key]['features'].append(fid)
            rec['units'].append(key)
    return dict(features=feats, runs=runs)


def unit_tag(tag, run):
    return f'{tag}-{run["tag_suffix"]}'


def command_of(run, tag, dskit):
    u = run['unit']
    return [str(dskit), 'smoke' if u['kind'] == 'smoke' else 'probe', u['name'], unit_tag(tag, run), *u['args']]


def report_name(run, tag):
    u = run['unit']
    return f"{'smoke' if u['kind'] == 'smoke' else 'probe'}-{unit_tag(tag, run)}-{u['name']}.json"


# -- the run ------------------------------------------------------------------------------------------------------------
def run_command(cmd, env, limit, log):
    """(exit code, seconds, timed_out) of CMD, its output appended to LOG; the whole process group is killed at LIMIT."""
    t0 = time.monotonic()
    with open(log, 'wb') as out:
        p = subprocess.Popen(cmd, env=env, stdout=out, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, start_new_session=True)
        try:
            code = p.wait(timeout=limit); timed = False
        except subprocess.TimeoutExpired:
            timed = True
            for sig in (signal.SIGTERM, signal.SIGKILL):
                try: os.killpg(p.pid, sig)
                except ProcessLookupError: break
                try: p.wait(timeout=60); break
                except subprocess.TimeoutExpired: continue
            code = p.returncode if p.returncode is not None else -9
    return code, round(time.monotonic() - t0), timed


def tail_of(path, n=600):
    try: return Path(path).read_text(errors='replace')[-n:].strip()
    except OSError: return ''


def judge(code, timed):
    """(status, reason) of one unit run from its exit code."""
    if timed: return 'FAIL', 'timed out'
    if code == 0: return 'PASS', ''
    if code == 3: return 'NOT RUN', 'BUSY: another run holds the copies (exit 3)'
    if code == 2: return 'NOT RUN', 'refused before it launched (exit 2)'
    if code < 0: return 'FAIL', f'killed by signal {-code}'
    return 'FAIL', f'exit {code}'


def finish_features(plan_, results):
    """Each feature's verdict from its units' results ({key: record}); features decided already keep theirs."""
    for rec in plan_['features'].values():
        if rec['verdict'] is not None and not rec['units']: continue
        have = [results.get(k) for k in rec['units']]
        states = [r['status'] if r else 'NOT RUN' for r in have]
        if any(s in ('FAIL', 'ERROR') for s in states): rec['verdict'] = 'FAIL'
        elif all(s == 'PASS' for s in states): rec['verdict'] = 'PASS'
        else: rec['verdict'] = 'NOT RUN'
        bad = [f"{k}: {r['status']}{' (' + r['reason'] + ')' if r and r.get('reason') else ''}" for k, r in zip(rec['units'], have) if not r or r['status'] != 'PASS']
        rec['reason'] = '; '.join(bad) if bad else ('passed; not covered: ' + rec['missing'] if rec['missing'] else 'passed')
        rec['seconds'] = sum((r or {}).get('seconds', 0) for r in have)


def counts_of(plan_):
    c = dict(PASS=0, FAIL=0)
    c['NOT RUN'] = 0
    for rec in plan_['features'].values(): c[rec['verdict'] or 'NOT RUN'] += 1
    return c


def write_atomic(path, text):
    tmp = Path(str(path) + '.tmp')
    tmp.write_text(text); os.replace(tmp, path)


def md_of(doc):
    p = doc['plan']
    c = doc['counts']
    lines = [f"# Live-proof backlog {doc['tag']}", '',
             f"{c['PASS']} PASS, {c['FAIL']} FAIL, {c['NOT RUN']} NOT RUN of {len(p['features'])} features"
             f"{'; ' + doc['state'] if doc.get('state') != 'complete' else ''}. "
             f"Mod {doc.get('mod') or 'unknown'}. {doc.get('seconds', 0)} s.", '',
             '| Feature | Verdict | Units (seconds) | Note |', '|---|---|---|---|']
    for fid, rec in p['features'].items():
        us = ', '.join(f"{k} {doc['units'][k]['status']}{' ' + str(doc['units'][k].get('seconds')) + ' s' if k in doc['units'] and 'seconds' in doc['units'][k] else ''}" if k in doc['units'] else f'{k} not run'
                       for k in rec['units']) or '-'
        note = rec['reason'].replace('|', '/') + (' (one-PC stand-in)' if rec['proxy'] and rec['verdict'] == 'PASS' else '')
        lines.append(f"| {fid} | {rec['verdict']} | {us} | {note} |")
    lines += ['', '## Units', '', '| Unit | Status | Seconds | Features | Report | Note |', '|---|---|---|---|---|---|']
    for k, r in doc['units'].items():
        lines.append(f"| {k} | {r['status']} | {r.get('seconds', '')} | {', '.join(r['features'])} | {r.get('report') or ''} | {r.get('reason', '')} |")
    return '\n'.join(lines) + '\n'


def write_reports(ev, tag, doc):
    finish_features(doc['plan'], doc['units'])
    doc['counts'] = counts_of(doc['plan'])
    write_atomic(ev / f'backlog-{tag}.json', json.dumps(doc, indent=1, default=str))
    write_atomic(ev / f'backlog-{tag}.md', md_of(doc))


def execute(pl, tag, ev, dskit, environ, say, deploy=True, runner=run_command):
    """Run the plan's units one after another and write the reports after each. Returns the report document."""
    ev = Path(ev); ev.mkdir(parents=True, exist_ok=True)
    started = time.time()
    doc = dict(tag=tag, started=time.strftime('%F %T'), plan=pl, units={}, state='running',
               mod=environ.get('DS_MOD', ''), session=environ.get('DSKIT_SESSION', ''))
    for run in pl['runs']: doc['units'][run['key']] = dict(status='NOT RUN', reason='the batch has not reached it', features=run['features'],
                                                         estimated=run['est'])
    write_reports(ev, tag, doc)
    env = dict(environ)
    stop_reason = ''
    if deploy and pl['runs']:
        code, secs, timed = runner([str(dskit), 'deploy', f'{tag}-dep'], env, 1800, ev / f'backlog-{tag}-deploy.log')
        doc['deploy'] = dict(exit=code, seconds=secs, log=f'backlog-{tag}-deploy.log', tail=tail_of(ev / f'backlog-{tag}-deploy.log', 300))
        say(f'backlog {tag}: deploy {"ok" if code == 0 else f"FAILED (exit {code})"} in {secs} s')
        if code != 0: stop_reason = f'the deploy failed (exit {code}): no unit ran'
    interrupted = None

    def on_term(signum, frame): raise KeyboardInterrupt(f'signal {signum}')
    old = signal.signal(signal.SIGTERM, on_term) if _main_thread() else None
    try:
        for i, run in enumerate(pl['runs'], 1):
            rec = doc['units'][run['key']]
            if stop_reason: rec['reason'] = stop_reason; continue
            u = run['unit']
            log = f"backlog-{tag}-{run['key'].replace(':', '_').replace('@', '-')}.log"
            say(f"backlog {tag}: [{i}/{len(pl['runs'])}] {run['key']} ({u['kind']} {u['name']}) for {', '.join(run['features'])}")
            unit_env = dict(env); unit_env.update(u['env'])
            rec.update(status='RUNNING', reason='', command=command_of(run, tag, dskit), tag=unit_tag(tag, run), log=log)
            write_reports(ev, tag, doc)
            try:
                code, secs, timed = runner(rec['command'], unit_env, limit_of(u), ev / log)
                status, reason = judge(code, timed)
                rec.update(status=status, reason=reason, exit=code, seconds=secs)
                rep = ev / report_name(run, tag)
                rec['report'] = rep.name if rep.exists() else None
                if status != 'PASS': rec['output_tail'] = tail_of(ev / log)
            except KeyboardInterrupt:
                rec.update(status='NOT RUN', reason='interrupted'); raise
            except Exception as e:   # the runner itself broke: this unit is an error, the batch goes on
                rec.update(status='FAIL', reason=f'the runner failed: {type(e).__name__}: {e}', exit=None)
            say(f"backlog {tag}: {run['key']}: {rec['status']}{' (' + rec['reason'] + ')' if rec['reason'] else ''} in {rec.get('seconds', 0)} s")
            write_reports(ev, tag, doc)
    except KeyboardInterrupt as e:
        interrupted = str(e) or 'interrupted'
    finally:
        if old is not None: signal.signal(signal.SIGTERM, old)
    for rec in doc['units'].values():
        if rec['status'] == 'RUNNING': rec.update(status='NOT RUN', reason='interrupted')
    doc['seconds'] = round(time.time() - started)
    doc['state'] = f'interrupted ({interrupted})' if interrupted else stop_reason or 'complete'
    write_reports(ev, tag, doc)
    if interrupted: raise KeyboardInterrupt(interrupted)
    return doc


def _main_thread():
    import threading
    return threading.current_thread() is threading.main_thread()


# -- the command line ---------------------------------------------------------------------------------------------------
def fmt_s(s):
    s = int(s)
    return f'{s // 3600}h{(s % 3600) // 60:02d}m' if s >= 3600 else f'{s // 60}m{s % 60:02d}s'


def print_plan(pl, tag, say):
    runs, feats = pl['runs'], pl['features']
    total = sum(r['est'] for r in runs)
    say(f"backlog {tag}: {len(feats)} feature(s), {len(runs)} distinct unit run(s), estimated {total} s ({fmt_s(total)}), one after another")
    for i, r in enumerate(runs, 1):
        u = r['unit']
        extra = ' '.join([f'{k}={v}' for k, v in u['env'].items()] + u['args'])
        say(f"  {i:2}. {r['key']:<22} {u['kind']:<5} {r['est']:>5} s ({r['source']}){' ' + extra if extra else ''} -> {', '.join(r['features'])}")
    skipped = [(f, rec) for f, rec in feats.items() if not rec['units']]
    if skipped:
        say(f'  NOT RUN without a unit ({len(skipped)}):')
        for f, rec in skipped: say(f"    {f}: {rec['reason']}")
    c = dict(run=sum(1 for rec in feats.values() if rec['units']), none=len(skipped))
    say(f"  features with units to run: {c['run']}; NOT RUN: {c['none']}")


def main(argv=None, environ=os.environ, say=print, runner=run_command):
    argv = list(sys.argv[1:] if argv is None else argv)
    try:
        if argv and argv[0] == 'check': return check_main(argv[1:], say)
        opts = dict(only=None, dry=False, deploy=True, list=False, dskit=environ.get('DSKIT_BIN') or str(KIT / 'dskit'), evidence=environ.get('BACKLOG_EVIDENCE'))
        rest, i = [], 0
        while i < len(argv):
            a = argv[i]
            if a in ('-h', '--help'): say(__doc__); return 0
            if a == '--dry': opts['dry'] = True
            elif a == '--list': opts['list'] = True
            elif a == '--no-deploy': opts['deploy'] = False
            elif a in ('--only', '--evidence') and i + 1 < len(argv): opts[a[2:]] = argv[i + 1]; i += 1
            elif a.startswith(('--only=', '--evidence=')): k, v = a[2:].split('=', 1); opts[k] = v
            elif a.startswith('-'): raise Refused(f'unknown option {a} (see --help)')
            else: rest.append(a)
            i += 1
        if opts['list']: return list_main(opts, say)
        if len(rest) > 1 or (not rest and not opts['dry']): raise Refused('usage: dskit backlog [--only REGEX] [--dry] [--no-deploy] TAG')
        tag = rest[0] if rest else 'dry'
        if not TAG_RE.fullmatch(tag): raise Refused('TAG: 1 to 10 letters, digits, _ or - (each unit adds its name)')
        dskit = opts['dskit']
        table, probes, bmap = smoke_table(dskit), probe_names(dskit), load_map(environ.get('BACKLOG_MAP') or MAP)
        bad = check_map(bmap, table, probes)
        if bad: raise Refused('backlog.json: ' + '; '.join(bad[:5]))
        pre = plan(bmap, table, probes, opts['only'])   # to know the units for the history
        history = history_of([r['unit'] for r in pre['runs']], environ)
        pl = plan(bmap, table, probes, opts['only'], history)
        if opts['dry']:
            print_plan(pl, tag, say)
            return 0
        ev = opts['evidence'] or environ.get('EV')
        if not ev: raise Refused('no evidence folder: run through dskit backlog (EV), or pass --evidence DIR')
        for name in (f'backlog-{tag}.json',):
            if (Path(ev) / name).exists(): raise Refused(f'tag used before ({name} exists): pick a new tag')
        print_plan(pl, tag, say)
        doc = execute(pl, tag, ev, dskit, environ, say, opts['deploy'], runner)
        c = doc['counts']
        say(f"backlog {tag}: {c['PASS']} PASS, {c['FAIL']} FAIL, {c['NOT RUN']} NOT RUN in {doc['seconds']} s -> {Path(ev) / f'backlog-{tag}.md'}")
        return 0 if c['FAIL'] == 0 and c['NOT RUN'] == 0 else 1
    except Refused as e:
        say(f'dskit backlog: {e}'); return 2
    except KeyboardInterrupt as e:
        say(f'dskit backlog: interrupted ({e}): the report so far is written'); return 130


def list_main(opts, say):
    dskit = opts['dskit']
    table, probes, bmap = smoke_table(dskit), probe_names(dskit), load_map(os.environ.get('BACKLOG_MAP') or MAP)
    pat = re.compile(opts['only']) if opts['only'] else None
    n = 0
    for fid, f in bmap['features'].items():
        if pat and not pat.search(fid): continue
        n += 1
        say(f"{fid:<28} {'2PC ' if f['two_pcs'] else '    '}{', '.join(f['smokes']) or '(no smoke)'}" + (f"   missing: {f['missing']}" if f.get('missing') else ''))
    say(f'{n} feature(s)')
    return 0 if n else 2


def check_main(argv, say):
    path = None
    if argv[:1] == ['--features'] and len(argv) > 1: path = argv[1]
    else:
        import kitenv
        path = str(Path(kitenv.W) / 'docs' / 'status' / 'features.toml')
    bmap, table, probes = load_map(), smoke_table(), probe_names()
    ids = live_test_ids(path) if Path(path).is_file() else None
    bad = check_map(bmap, table, probes, ids)
    for b in bad: say(f'backlog.json: {b}')
    say(f"backlog.json: {len(bmap['features'])} feature(s), {len(bad)} problem(s)" + ('' if ids is not None else ' (no features.toml: ids not compared)'))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
