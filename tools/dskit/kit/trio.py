#!/usr/bin/env python3
"""Three disposable copies (s0 host, s1 and s2 two more Sams) in group play: one openstrand-server with the broadcast relay,
one account each, so a whole-story co-op playthrough can be driven and tested (README "Three copies: trio").

  dskit trio deploy TAG                      mod.dll (and the proxy, with fresh probes, when it differs) into s0 s1 s2
  dskit trio up TAG [--baseline NAME [--only SAVE] [--per-slot]] [--config JSON] [--server-args 'ARGS'] [--no-shown] [--keep-on-fail]
                                             server, saves, three configs (group_live.standard_config, player ids 201..203,
                                             mod slots 0 1 2), the games launched one after the other, each waited for 'AUTO in game'
  dskit trio status                          the session, each copy's recorded game, deployed hashes, configs
  dskit trio down                            only the recorded games, the server; every mod.json and the ep1 baselines restored;
                                             crash records reported; the live lock freed
  dskit trio snapshot NAME [--slot N] [--note TEXT]
                                             a copy's checkpoint folders into save-baselines/story-NAME/ (SOURCE.txt); safe while running

`up` takes the live lock (as dskit's warm up: exit 3 BUSY when another run holds the copies) and hands it to a small holder
that keeps it until `down`; a tag runs once. Games are only ever stopped by the identity recorded at launch (pid, creation time,
image: ds.py stop), the server only by its exact image path inside this session's own run folder. Nothing here launches or
changes a copy except `up`, `deploy`, `down` and `snapshot` (which only reads the copy).
"""
import argparse
import hashlib
import json
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time
from pathlib import Path

KIT = Path(__file__).resolve().parent
sys.path.insert(0, str(KIT)); sys.path.insert(0, str(KIT.parent))   # winproc, common: beside the kit
import warm
from warm import Busy, Refused, lock, load, save, stamp, process_start, holder_alive

import dsconfig  # noqa: E402
LAB = dsconfig.COPIES
SLOTS = tuple(int(x) for x in os.environ.get('TRIO_SLOTS', '0,1,2').split(','))   # TRIO_SLOTS=0,1: two copies (three copies need disk space: the copies are full game installs)
PORT = 47947                          # the relay is PORT + 1; no smoke or warm session uses 47947/47948
DEFAULT_BASELINE = ['ep3-28h']        # what warm up uses without --baseline
FOREVER = 10 * 365 * 86400            # the holder never ends a trio session by idling: only `down` does
TAG = re.compile(r'[A-Za-z0-9][A-Za-z0-9_-]{0,30}$')
NAME = re.compile(r'[A-Za-z0-9][A-Za-z0-9_.-]{0,60}$')


# -- places ------------------------------------------------------------------------------------------------------------
class Places:
    """The trio session's files and the live lock (the same one dskit's `locked` and warm.py take)."""
    def __init__(self, state):
        self.state = Path(state)
        self.warm = self.state / 'trio'                  # warm.spawn_holder keeps its log here
        self.session = self.warm / 'session.json'
        self.live_lock, self.live_holder = warm.Places.live_files(self.state)
        self.warm.mkdir(parents=True, exist_ok=True)

    def archived(self, tag):
        return self.warm / f'session-{tag}.json'


def state_dir(environ=os.environ):
    return warm.state_dir(environ)


def current(places):
    if not places.session.exists():
        raise Refused('no trio session: dskit trio up TAG first')
    return load(places.session)


def mine(session, environ=os.environ):
    if session.get('owner') != warm.session_id(environ):
        raise Refused(f"the trio session {session.get('tag')} belongs to {session.get('owner')}, not this run name ({warm.session_id(environ)}) "
                      f"(a game can only be stopped by the run that launched it)")


# -- a tag runs once -----------------------------------------------------------------------------------------------------
def tag_problem(tag, ev, places, slots=SLOTS):
    """Why TAG cannot be used (a word-for-word reuse), or None. Reuse would mix a second run into the first one's evidence,
    run files (the launch is refused anyway, yet the end checks would then ask about games that ran under the old tag)
    and server folder."""
    if not TAG.match(tag or ''):
        return 'TAG: letters, digits, _ or - (at most 31 characters)'
    if places.archived(tag).exists():
        return f'tag {tag} was used before ({places.archived(tag).name}): pick a new tag'
    runs = re.compile(rf'run-{re.escape(tag)}[abc]?(-s\d+)?\.json$')
    used = [p.name for p in Path(ev).glob('run-*.json') if runs.match(p.name)] if Path(ev).is_dir() else []
    if used:
        return f'tag {tag} was used before ({used[0]} exists in this evidence folder): pick a new tag'
    return None


# -- the copies' configs ---------------------------------------------------------------------------------------------------
def config_path(lab, slot):
    return Path(lab) / f's{slot}/redirect-data/mod/mod.json'


def clean_configs(state, lab, slots, ev, now=None):
    """Each copy's clean mod.json is kept in the kit's state (slot-config/sN-mod.json, made from the copy on first use: dskit's
    slot_config does this for s0 and s1). A copy whose config an earlier run left changed is put back first (the changed one is
    kept in the evidence folder). Returns what it did, one line each."""
    notes, stamp_ = [], time.strftime('%H%M%S', time.localtime(now))
    (Path(state) / 'slot-config').mkdir(parents=True, exist_ok=True)
    for slot in slots:
        mod, clean = config_path(lab, slot), Path(state) / 'slot-config' / f's{slot}-mod.json'
        if not clean.exists():
            shutil.copyfile(mod, clean); notes.append(f's{slot}: kept mod.json as its clean config ({clean})')
        elif mod.read_bytes() != clean.read_bytes():
            if Path(ev).is_dir():
                shutil.copyfile(mod, Path(ev) / f'left-over-s{slot}-mod-{stamp_}.json')
            temp = mod.with_suffix('.restore'); shutil.copyfile(clean, temp); temp.replace(mod)
            notes.append(f's{slot}: mod.json was left changed by an earlier run: clean config restored')
    return notes


def restore_configs(mods, originals):
    """Every mod.json back to its original text, whatever else failed; the slots it had to put back."""
    fixed = []
    for slot, (path, original) in enumerate(zip(mods, originals)):
        try:
            if not Path(path).exists() or Path(path).read_text() != original:
                temp = Path(path).with_suffix('.tmp'); temp.write_text(original); temp.replace(path); fixed.append(slot)
        except OSError:
            pass
    return fixed


# -- up ------------------------------------------------------------------------------------------------------------------------
def baseline_args(args):
    base = [args.baseline] if args.baseline else list(DEFAULT_BASELINE)
    if args.only:
        if not args.baseline:
            raise Refused('--only needs --baseline NAME')
        base += ['--only', args.only]
    if getattr(args, 'per_slot', False):
        if not args.baseline:
            raise Refused('--per-slot needs --baseline NAME')
        base += ['--per-slot']
    return base


def world_seed(args, base=None):
    """The server world a trio starts with: --world FILE, else the baseline's server-world.json (trio snapshot keeps it
    with slot 0's copy), else none (a fresh server)."""
    if getattr(args, 'world', None):
        if not Path(args.world).is_file():
            raise Refused(f'--world {args.world}: no such file')
        return Path(args.world)
    if args.baseline:
        import savebase
        kept = Path(base or savebase.BASE) / args.baseline / 'server-world.json'
        if kept.is_file():
            return kept
    return None


def config_object(text):
    if not text:
        return {}
    try:
        value = json.loads(text)
    except ValueError as e:
        raise Refused(f'--config is not JSON: {e}')
    if not isinstance(value, dict):
        raise Refused('--config takes a JSON object')
    return value


def configure_with(extra):
    def configure(c, slot):
        c.update(extra)
    return configure


def up(args, places, environ=os.environ, live_factory=None, lab=LAB, ev=None, lab_count=None, mod_state=None):
    if ev is None:
        import kitenv
        ev = Path(kitenv.N + '-live')
    problem = tag_problem(args.tag, ev, places)
    if problem:
        raise Refused(problem)
    if places.session.exists() and load(places.session).get('status') != 'down':
        old = load(places.session)
        raise Refused(f"a trio session is {old.get('status')} ({old.get('tag')}): dskit trio down first")
    baseline, extra, server_args = baseline_args(args), config_object(args.config), (args.server_args or '').split()
    fd = lock(places.live_lock, places.live_holder)
    try:
        return up_locked(args, places, environ, fd, baseline, extra, server_args, live_factory, lab, ev, lab_count, mod_state)
    except BaseException:
        places.live_holder.write_text('')
        raise
    finally:
        os.close(fd)   # the holder has its own copy when the session is up; else the lock is free again


def up_locked(args, places, environ, fd, baseline, extra, server_args, live_factory, lab, ev, lab_count, mod_state):
    tag = args.tag
    places.live_holder.write_text(f"{warm.session_id(environ)} trio up {tag} (since {stamp(time.time())})\n")
    started = time.monotonic()
    if lab_count is None:
        import winproc
        lab_count = winproc.lab_ds_count
    running = lab_count()
    if running != 0:
        raise Refused(f'a test copy\'s ds.exe is running ({running}; None: Windows could not be asked): stop the copies first')
    for line in clean_configs(places.state, lab, SLOTS, ev):
        print('dskit: ' + line, file=sys.stderr)
    mods = {s: sha(Path(lab) / f's{s}/redirect-data/mod/mod.dll') for s in SLOTS}
    if len(set(mods.values())) > 1:   # another build is told apart on the wire: that copy would play alone
        raise Refused('the copies have different builds of the mod (' + ', '.join(f's{s} {h}' for s, h in mods.items()) + '): dskit trio deploy TAG first')
    if live_factory is None:
        from group_live import Live
        live_factory = lambda: Live('trio', tag, PORT, keys=set(extra), slots=SLOTS)
    live = live_factory()
    live.wait_shown = not getattr(args, 'no_shown', False)
    live.world_seed = world_seed(args)
    live.report['plan'] = dict(baseline=baseline, config=extra, server_args=server_args, slots=list(SLOTS))
    try:
        live.setup(configure_with(extra), server_args, baseline=baseline)
    except BaseException as e:
        live.ok = False
        live.report['error'] = f'{type(e).__name__}: {e}'[-600:]
        try:
            live.report['pictures'] = live.pictures('trio-fail')   # every screen as the failure left them
        except Exception:
            pass
        if getattr(args, 'keep_on_fail', False) and live.runtime.started and not isinstance(e, KeyboardInterrupt):
            session = session_of(tag, live, baseline, extra, started, environ, status='broken')
            warm.hand_over(places, fd, session, environ)
            live.report['kept'] = f'games left up (session {tag} broken): dskit trio down ends them'
            print(json.dumps(live.report, indent=2))
            raise SystemExit(1)
        live.runtime.cleanup(live.mods, live.originals, live.check)
        live.report['ending'] = live.runtime.ending
        print(json.dumps(live.report, indent=2))
        raise SystemExit(1)
    session = session_of(tag, live, baseline, extra, started, environ, mod_state=mod_state)
    warm.hand_over(places, fd, session, environ)
    print(json.dumps(dict(trio=tag, up_seconds=session['up_seconds'], launch_tag=live.tag, baseline=baseline, config=extra,
                          slots=session['slots'], ids=live.ids, **{k: v for k, v in live.report.items() if v is True})))
    return 0


def mod_commit(mod):
    def git(*a):
        r = subprocess.run(['git', '-C', str(mod), *a], capture_output=True, text=True)
        return r.stdout.strip() if r.returncode == 0 else ''
    head, changed = git('rev-parse', '--short', 'HEAD'), git('status', '--short').splitlines()
    if not head:
        return 'unknown'
    return head + (f' (+{len(changed)} changed files)' if changed else '')


def session_of(tag, live, baseline, extra, started, environ, status='up', mod_state=None):
    now = time.time()
    notes = getattr(live.runtime, 'notes', None)
    return dict(version=1, kind='trio', status=status, tag=tag, owner=warm.session_id(environ),
                mod=str(live.mod), mod_commit=mod_state or mod_commit(live.mod), notes=str(notes) if notes else None,
                run=str(live.run), port=live.port, relay=live.relay, key=live.key, ids=list(live.ids), tokens=list(live.tokens),
                originals=list(live.originals), slots=list(live.slots), baseline=baseline, config=extra, launch_tag=live.tag,
                active={str(s): t for s, t in live.runtime.active.items()}, started=[list(x) for x in live.runtime.started],
                created=now, last_used=now, idle_seconds=FOREVER, smokes=[], up_seconds=round(time.monotonic() - started))


# -- down ------------------------------------------------------------------------------------------------------------------------
def ending_runtime(session):
    """The standard ending's Runtime for a session made by another process: the games it recorded (slot, tag), the server
    (by its exact image path), the slots it ran. Nothing else is known to it, so nothing else can be stopped."""
    import kitenv
    from feature_smoke import Runtime
    runtime = Runtime.__new__(Runtime)
    runtime.name, runtime.base = 'trio', session['tag']
    runtime.notes = session.get('notes') or kitenv.N
    runtime.cwd, runtime.tools, runtime.mod = kitenv.DS, KIT, Path(session['mod'])
    runtime.lab = LAB; runtime.ev = Path(runtime.notes + '-live')
    runtime.slots = tuple(session['slots'])
    runtime.active = {int(s): t for s, t in session['active'].items()}
    runtime.started = [tuple(x) for x in session['started']]
    runtime.helpers = [(warm.Gone(), Path(session['run']) / 'openstrand-server.exe')] if session.get('run') else []
    runtime.ending = {}
    runtime.warm, runtime.relaunching = None, False
    return runtime


def crash_records(session, ev, lab=LAB):
    """What each recorded launch's crash record says: {sN: [{tag, file, state: clean|CRASH|HANG|missing, lines}]}. A copy that
    never wrote one (COOP_CRASH_RECORD=2 makes every launch write it) is `missing`, not clean."""
    out = {}
    for slot, tag in session['started']:
        run = Path(ev) / (f'run-{tag}.json' if int(slot) == 0 else f'run-{tag}-s{slot}.json')
        entry = dict(tag=tag)
        try:
            r = json.loads(run.read_text())
            path = Path(lab) / f's{slot}/redirect-data' / f"crash-{r['pid']}-{r['created']:016x}.log"
            entry['file'] = path.name
            if not path.exists():
                entry.update(state='missing', lines=[])
            else:
                text = path.read_bytes().decode('utf-16-le', 'replace').lstrip('﻿')
                lines = [l[:200] for l in text.splitlines() if re.match(r'(CRASH|HANG)\b', l)]
                entry.update(state=(lines[0].split()[0] if lines else 'clean'), lines=lines[:10])
        except (OSError, ValueError, KeyError):
            entry.update(state='missing', lines=[])
        out.setdefault(f's{slot}', []).append(entry)
    return out


def down(places, environ=os.environ, runtime_factory=None, lab=LAB, ev=None):
    """The standard ending once for every launch the session made: the recorded games stopped by identity, the server by its
    path, every mod.json and the ep1 baselines restored, crash records read; then the holder ends and the live lock is free."""
    session = current(places)
    mine(session, environ)
    held = None
    mods = [config_path(lab, s) for s in session['slots']]
    report = {'trio': session['tag']}
    ok = []
    try:
        if not holder_alive(session):   # the holder is gone, so the live lock may be free: take it
            held = lock(places.live_lock, places.live_holder)
        session['status'] = 'ending'; save(places.session, session)
        started = time.monotonic()
        def record(name, value):
            report[name] = bool(value); ok.append(bool(value))
        try:
            runtime = (runtime_factory or ending_runtime)(session)
            report['stops_recorded_only'] = [list(x) for x in runtime.started]
            runtime.cleanup(mods, session['originals'], record)
            report['ending'] = runtime.ending
        except Exception as e:   # the ending itself failed: the configs below are still put back
            ok.append(False); report['ending_error'] = f'{type(e).__name__}: {e}'[-400:]
        finally:
            fixed = restore_configs(mods, session['originals'])
            report['configs_put_back_after'] = fixed   # empty when the standard ending restored them all
            record('configs_restored', all(config_path(lab, s).is_file() and config_path(lab, s).read_text() == o
                                           for s, o in zip(session['slots'], session['originals'])))
        evidence = Path(ev) if ev else Path((session.get('notes') or '') + '-live')
        report['crash_records'] = crash_records(session, evidence, lab)
        report.update(ending_seconds=round(time.monotonic() - started), pass_=all(ok))
        try:
            (evidence / f"trio-{session['tag']}-down.json").write_text(json.dumps(report, indent=2))
        except OSError:
            pass
        session.update(status='down', down=time.time(), ending_pass=all(ok))
        save(places.session, session)
        save(places.archived(session['tag']), session)   # the tag is spent
        places.session.unlink()
        print(json.dumps(report, indent=2))
        return 0 if all(ok) else 1
    finally:
        if holder_alive(session):
            os.kill(session['holder_pid'], signal.SIGTERM)
            for _ in range(50):
                if not holder_alive(session): break
                time.sleep(.1)
        places.live_holder.write_text('')
        if held is not None: os.close(held)


# -- status -----------------------------------------------------------------------------------------------------------------------
def sha(path):
    import hashlib
    try:
        return hashlib.sha256(Path(path).read_bytes()).hexdigest()[:16]
    except OSError:
        return '-'


def status(places, environ=os.environ, lab=LAB, ev=None, alive=None, say=print, built=None):
    if alive is None:
        import winproc
        alive = winproc.running
    if not places.session.exists():
        say('trio      none')
    else:
        s = load(places.session)
        say(f"trio      {s['tag']} {s['status']} (owner {s['owner']}, holder {'alive' if holder_alive(s) else 'GONE'}, games {s.get('launch_tag', '?')}, "
            f"mod {s.get('mod_commit', '?')}, baseline {' '.join(s.get('baseline', []))}, up since {stamp(s['created'])})")
        say(f"server    {s['run']} port {s.get('port', '?')} relay {s.get('relay', '?')}")
        evidence = Path(ev) if ev else Path((s.get('notes') or '') + '-live')
        for slot in s['slots']:
            tag = s['active'].get(str(slot))
            try:
                r = json.loads((evidence / (f'run-{tag}.json' if slot == 0 else f'run-{tag}-s{slot}.json')).read_text())
                a = alive(int(r['pid']))
                say(f"s{slot}        {tag} pid {r['pid']} created {r['created']:016x} {'running' if a else 'NOT running' if a is False else 'unknown'}"
                    f" player {201 + slot}")
            except (OSError, ValueError, KeyError, TypeError):
                say(f's{slot}        {tag}: no run record')
    for slot in SLOTS:
        mod = config_path(lab, slot)
        clean = places.state / 'slot-config' / f's{slot}-mod.json'
        cfg = 'no clean copy yet' if not clean.exists() else 'clean' if mod.exists() and mod.read_bytes() == clean.read_bytes() else 'CHANGED (not the clean config)'
        say(f"slot s{slot}   mod {sha(Path(lab) / f's{slot}/redirect-data/mod/mod.dll')} proxy {sha(Path(lab) / f's{slot}/d3dcompiler_47.dll')} config {cfg}")
    if built:
        say(f"built     mod {sha(built[0])} proxy {sha(built[1])}")
    return 0


# -- deploy ------------------------------------------------------------------------------------------------------------------------
def deploy(tag, mod, lab=LAB, slots=SLOTS, lab_count=None, run=None, environ=os.environ, say=print):
    """The checkout's built mod.dll into every copy that differs, and the proxy (then fresh probes) where that differs: through
    the kit's deploy-mod.py / deploy-proxy.py / slot-probes.py, for these slots only (DS_SLOTS). Needs the copies stopped."""
    if not TAG.match(tag or ''):
        raise Refused('TAG: letters, digits, _ or - (at most 31 characters)')
    built_mod, built_proxy = Path(mod) / 'mod/build/mod.dll', Path(mod) / 'redirect/build/d3dcompiler_47.dll'
    for f in (built_mod, built_proxy):
        if not f.is_file():
            raise Refused(f'no {f}: dskit build first')
    if lab_count is None:
        import winproc
        lab_count = winproc.lab_ds_count
    running = lab_count()
    if running != 0:
        raise Refused(f"a test copy's ds.exe is running ({running}; None: Windows could not be asked): stop the copies first")
    run = run or (lambda cmd, env: subprocess.run(cmd, cwd=KIT, env=env).returncode)
    unique = f'{tag}-{os.getpid()}'
    stale_proxy = [s for s in slots if sha(Path(lab) / f's{s}/d3dcompiler_47.dll') != sha(built_proxy)]
    # A proxy that is in place but whose probes failed or never ran is probed again.
    def proven(s):
        wanted = hashlib.sha256(built_proxy.read_bytes()).hexdigest()
        for name in ('.ds-probe.json', '.ds-net-probe.json'):
            try:
                proof = json.loads((Path(lab) / f's{s}' / name).read_text())
            except (OSError, ValueError):
                return False
            if not proof.get('ok') or proof.get('proxy_sha256') != wanted:
                return False
        return True
    unproven = [s for s in slots if s not in stale_proxy and not proven(s)]
    stale_mod = [s for s in slots if sha(Path(lab) / f's{s}/redirect-data/mod/mod.dll') != sha(built_mod)]
    started = time.monotonic()
    if stale_proxy:
        env = dict(environ, DS_SLOTS=','.join(map(str, stale_proxy)))
        steps = [['python3', '-B', 'deploy-proxy.py', unique]] + [['python3', '-B', 'slot-probes.py', str(s), unique] for s in stale_proxy]
        for cmd in steps:
            if run(cmd, env):
                raise RuntimeError(f"proxy deploy or probes failed ({' '.join(cmd[2:])})")
    for s in unproven:
        cmd = ['python3', '-B', 'slot-probes.py', str(s), unique]
        if run(cmd, dict(environ)):
            raise RuntimeError(f"probes failed ({' '.join(cmd[2:])})")
    if stale_mod:
        if run(['python3', '-B', 'deploy-mod.py', unique], dict(environ, DS_SLOTS=','.join(map(str, stale_mod)))):
            raise RuntimeError('mod deploy failed')
    say(f"deployed mod {sha(built_mod)} proxy {sha(built_proxy)} to s{', s'.join(map(str, slots))} "
        f"(proxy+probes {stale_proxy or 'unchanged'}, probes only {unproven or 'none'}, mod {stale_mod or 'unchanged'}, {round(time.monotonic() - started)} s)")
    return 0


# -- snapshot ------------------------------------------------------------------------------------------------------------------------
def tree_sizes(root):
    """{relative path: size} of every file under ROOT (a folder that is not there: empty)."""
    root = Path(root)
    return {str(p.relative_to(root)): p.stat().st_size for p in sorted(root.rglob('*')) if p.is_file()} if root.is_dir() else {}


def snapshot(name, slot=0, note='', base=None, acct_dir=None, mod=None, tmp_root=None, tries=6, pause=1.0, sleep=time.sleep, now=None, world=None):
    """The copy's current checkpoint folders (autosaveN, manualsaveN, quicksaveN) into BASE/story-NAME/, with SOURCE.txt (the
    note, the mod commit, the time). While the game runs a save can be mid-write: the folders are copied to a temp folder and
    kept only when the source's sizes did not change during the copy and match the copy's (asked again up to TRIES times).
    WORLD (the running trio's server world.json, given for slot 0) is kept beside them as server-world.json: the shared
    state of a group (the case ledger: who carries which order case, what was delivered) lives on the server, so a test
    save of three games is only whole with it (a fresh server forgets the friends' hand-ins)."""
    import savebase
    if not NAME.match(name or ''):
        raise Refused('NAME: letters, digits, . _ - (it becomes save-baselines/story-NAME)')
    base = Path(base or savebase.BASE)
    acct = Path(acct_dir or savebase.acct(f's{slot}'))
    target = base / f'story-{name}'
    if target.exists():
        raise Refused(f'{target} exists: pick another NAME (a story baseline is never overwritten)')
    if not acct.is_dir():
        raise Refused(f"s{slot} has no account folder ({acct})")
    saves = sorted(n for n in os.listdir(acct) if savebase.SAVE.match(n) and (acct / n / 'checkpoint.dat').is_file())   # the game makes empty folders for every slot
    if not saves:
        raise Refused(f's{slot} has no checkpoint folders in {acct}')
    tmp_root = Path(tmp_root) if tmp_root else base.parent / 'trio-tmp'
    tmp_root.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f'story-{name}-', dir=tmp_root))
    try:
        stable = False
        for attempt in range(tries):
            copy = work / 'copy'
            shutil.rmtree(copy, ignore_errors=True); copy.mkdir()
            before = {n: tree_sizes(acct / n) for n in saves}
            for n in saves:
                shutil.copytree(acct / n, copy / n)
            after = {n: tree_sizes(acct / n) for n in saves}
            copied = {n: tree_sizes(copy / n) for n in saves}
            if before == after == copied:
                stable = True; break
            sleep(pause)
        if not stable:
            raise Refused(f"s{slot}'s checkpoint folders kept changing during {tries} copies (the game is saving): try again in a moment")
        lines = [f'story-{name}', f'note: {note or "-"}', f'slot: s{slot}', f'source: {acct}',
                 f'mod commit: {mod_commit(mod) if mod else "unknown"}', f'taken: {time.strftime("%F %T", time.localtime(now))}',
                 f'checkpoints: {", ".join(saves)}', f'digest: {savebase.digest(str(copy))}',
                 'use: dskit savebase.py sN story-' + name + ' [--only SAVE], or dskit trio up TAG --baseline story-' + name]
        if world and Path(world).is_file():
            shutil.copy(world, copy / 'server-world.json'); lines.append('server world: server-world.json (trio up seeds the server with it)')
        (copy / 'SOURCE.txt').write_text('\n'.join(lines) + '\n')
        copy.replace(target)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print(json.dumps(dict(snapshot=str(target), slot=slot, checkpoints=saves, stable=True)))
    return 0


# -- main ----------------------------------------------------------------------------------------------------------------------------
def parser():
    p = argparse.ArgumentParser(prog='trio', description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest='command', required=True)
    sub.add_parser('deploy').add_argument('tag')
    u = sub.add_parser('up'); u.add_argument('tag')
    u.add_argument('--baseline', help='savebase.py NAME applied to all three copies (default ep3-28h)')
    u.add_argument('--only', help='keep just this checkpoint folder (A,B keeps both)')
    u.add_argument('--per-slot', action='store_true', help='copy N > 0 gets NAME-sN (the per-game snapshots)')
    u.add_argument('--config', metavar='JSON', help='config keys and values for all three copies')
    u.add_argument('--server-args', help="the server's extra arguments")
    u.add_argument('--no-shown', action='store_true', help='do not wait until every game shows the others (a save that starts in a cutscene)')
    u.add_argument('--world', metavar='FILE', help="the server's world.json to start from (default: the baseline's server-world.json, if it has one)")
    u.add_argument('--keep-on-fail', action='store_true', help='a failed up leaves the games running as a broken session (down ends it)')
    sub.add_parser('status'); sub.add_parser('down')
    s = sub.add_parser('snapshot'); s.add_argument('name')
    s.add_argument('--slot', type=int, default=0); s.add_argument('--note', default='')
    return p


def main(argv=None, environ=os.environ):
    args = parser().parse_args(argv)
    places = Places(state_dir(environ))
    try:
        if args.command == 'up':
            try: return up(args, places, environ)
            except SystemExit as e: return e.code
        if args.command == 'down': return down(places, environ)
        if args.command == 'status':
            import kitenv
            return status(places, environ, ev=Path(kitenv.N + '-live'), built=(kitenv.W + '/mod/build/mod.dll', kitenv.W + '/redirect/build/d3dcompiler_47.dll'))
        if args.command == 'deploy':
            import kitenv
            fd = None
            if not environ.get('DSKIT_LOCKED'):   # dskit's `locked` holds the lock already; a direct run takes it for the deploy
                fd = lock(places.live_lock, places.live_holder)
            try: return deploy(args.tag, kitenv.W, environ=environ)
            finally:
                if fd is not None: os.close(fd)
        if args.command == 'snapshot':
            import kitenv
            world = None
            if args.slot == 0 and places.session.exists() and load(places.session).get('status') == 'up':
                world = Path(load(places.session).get('run') or '') / 'world.json'
            return snapshot(args.name, args.slot, args.note, mod=kitenv.W, world=world)
    except Busy as e:
        print(f'dskit: BUSY: {e}', file=sys.stderr); return 3
    except Refused as e:
        print(f'dskit: trio: {e}', file=sys.stderr); return 2
    except RuntimeError as e:   # a preflight of the setup (config keys of the checkout, a used tag), a failed deploy
        print(f'dskit: trio: {e}', file=sys.stderr); return 2


if __name__ == '__main__':
    sys.exit(main())
