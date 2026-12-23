#!/usr/bin/env python3
"""Warm sessions: both copies and a loopback openstrand-server left running between group feature smokes (README "Fast
iteration"). A smoke run with --warm attaches to them instead of its setup and launch, and ends with a between-smokes
check instead of the standard ending, which `warm down` (or the idle timeout) makes once.

  dskit warm up TAG [--for NAME,..] [--baseline 'ARGS'] [--config-features KEY,..] [--config JSON]
                    [--config-s0 JSON] [--config-s1 JSON] [--server-args 'ARGS'] [--rankings] [--idle MINUTES] [--fast]
  dskit warm status
  dskit warm relaunch [--for NAME,..] [--baseline 'ARGS'] [--deploy TAG]   the games again (fresh from their save), same server
  dskit warm down                                                         the standard ending, the live lock freed
  (dskit's own) warm.py check | touch | hold SESSION

The live lock ($DSKIT_LIVE_LOCK, dsconfig.LIVE_LOCK) is taken by `up` and handed to a small holder process that keeps it
until `down`: other live users get BUSY (exit 3) with the holder text, as for any live run. The holder runs `down`
itself after --idle minutes (default 30) with no smoke using the session. A smoke holds the session's use lock
(warm/use.lock) while it runs, so two never share the games and the holder never ends a session in use.

A probe session (kind `probe`, README "Warm probes"): `dskit probe NAME TAG --keep` leaves its one copy (s0) running
and hands the live lock to the same holder; `dskit probe NAME TAG --warm` attaches to it (or to a group session's s0
when its config fits). Smokes and relaunch refuse a probe session; status, down and the idle timeout serve both kinds.
"""
import argparse
import fcntl
import json
import os
from pathlib import Path
import re
import signal
import subprocess
import sys
import time

KIT = Path(__file__).resolve().parent
sys.path.insert(0, str(KIT)); sys.path.insert(0, str(KIT.parent))
PORT = 47945   # the warm server's (relay +1); no smoke uses 47945/47946
LETTERS = 'abcdefghijklmnopqrstuvwxyz'
IDLE_MINUTES = 30
POLL = 10   # the holder's look at the session, seconds


class Busy(Exception):
    """A lock is held by someone else: exit 3, nothing waits."""


class Refused(Exception):
    """The request cannot be made as asked: exit 2, nothing was changed."""


# -- places and locks ------------------------------------------------------------------------------------------------
def state_dir(environ=os.environ):
    """The kit's state folder: DSKIT_STATE when set, else dsconfig.STATE."""
    import dsconfig
    return Path(environ['DSKIT_STATE']) if environ.get('DSKIT_STATE') else dsconfig.STATE


def session_id(environ=os.environ):
    """The run name that owns sessions and the holder text (DSKIT_SESSION, else dsconfig.SESSION)."""
    import dsconfig
    return environ.get('DSKIT_SESSION') or dsconfig.SESSION


class Places:
    @staticmethod
    def live_files(state):
        """(live lock, its holder text file): the configured ones for the configured state folder (dsconfig.LIVE_LOCK), else
        live.lock and live.holder in that folder (a test's own)."""
        import dsconfig
        if Path(state) == dsconfig.STATE: return dsconfig.LIVE_LOCK, dsconfig.LIVE_HOLDER
        return Path(state) / 'live.lock', Path(state) / 'live.holder'

    def __init__(self, state):
        self.state = Path(state)
        self.warm = self.state / 'warm'
        self.session = self.warm / 'session.json'
        self.use_lock, self.use_holder = self.warm / 'use.lock', self.warm / 'use.holder'
        self.live_lock, self.live_holder = self.live_files(self.state)
        self.warm.mkdir(parents=True, exist_ok=True)


def lock(path, holder=None, what='another live run holds the copies'):
    """An exclusive flock on PATH, not waited for; the open fd (keep it open to keep the lock). Busy names the holder."""
    fd = os.open(path, os.O_WRONLY | os.O_CREAT, 0o644)
    try:
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError:
        os.close(fd)
        text = holder.read_text().strip() if holder and holder.exists() else ''
        raise Busy(f'{what} ({text})' if text else what)
    return fd


def free(path):
    """True when nobody holds PATH's lock now (asked without keeping it)."""
    try:
        fd = lock(path)
    except Busy:
        return False
    os.close(fd)
    return True


def load(path):
    return json.loads(Path(path).read_text())


def save(path, data):
    temp = Path(path).with_suffix('.tmp'); temp.write_text(json.dumps(data, indent=1)); temp.replace(path)


def holder_alive(session):
    """The holder process of SESSION runs (same pid and start time, and it is warm.py's hold)."""
    pid = session.get('holder_pid')
    if not pid:
        return False
    try:
        start = Path(f'/proc/{pid}/stat').read_text().rsplit(')', 1)[1].split()[19]
        for _ in range(25):   # a process that has only just begun has no command line yet: on a busy machine that is long enough to be seen
            cmd = Path(f'/proc/{pid}/cmdline').read_bytes().split(b'\0')
            if any(cmd):
                break
            time.sleep(0.02)
    except (OSError, IndexError):
        return False
    return str(start) == str(session.get('holder_start')) and b'hold' in cmd and any(c.endswith(b'warm.py') for c in cmd)


def process_start(pid):
    return Path(f'/proc/{pid}/stat').read_text().rsplit(')', 1)[1].split()[19]


def stamp(t):
    return time.strftime('%F %T', time.localtime(t))


def kind(session):
    """'group' (warm up: both copies and a server) or 'probe' (probe --keep: s0 only)."""
    return session.get('kind') or 'group'


def holder_text(session, now=None):
    now = now or time.time()
    if kind(session) == 'trio':   # trio.py's session: three copies, ended by dskit trio down only (no idle time)
        return f"{session['owner']} trio session {session['tag']} (up since {stamp(session['created'])}; dskit trio down frees it)"
    down = session['last_used'] + session['idle_seconds']
    runs = 'probes' if kind(session) == 'probe' else 'smokes'
    return (f"{session['owner']} warm{' probe' if kind(session) == 'probe' else ''} session {session['tag']} "
            f"({len(session.get('smokes', []))} {runs}, up since "
            f"{stamp(session['created'])}, idle down at {stamp(down)}; dskit warm down frees it)")


def mine(session, environ=os.environ):
    if session.get('owner') != session_id(environ):
        raise Refused(f"the warm session {session.get('tag')} belongs to {session.get('owner')}, not this run name ({session_id(environ)})")


def current(places):
    if not places.session.exists():
        raise Refused('no warm session: dskit warm up TAG [--for NAME,..] first')
    return load(places.session)


def check(places, environ=os.environ, states=('up',), kinds=('group',)):
    """For dskit before a warm smoke: the session's path when it is up, this run name's and held; else Refused.
    kinds: the session kinds the caller can use (a smoke needs both copies and the server: group only)."""
    session = current(places)
    mine(session, environ)
    if session.get('status') not in states:
        raise Refused(f"the warm session {session['tag']} is {session.get('status')}: dskit warm down, then warm up again")
    if not holder_alive(session):
        raise Refused(f"the warm session {session['tag']}'s holder is gone (the live lock is no longer held): dskit warm down")
    if kind(session) not in kinds:
        raise Refused(f"the warm session {session['tag']} is a {kind(session)} session (s0 only, kept by dskit probe --keep): "
                      f"warm smokes and relaunch need both copies and the server: dskit warm down (then dskit warm up TAG --for NAME, "
                      f"or dskit probe NAME TAG --keep for another probe game)")
    return str(places.session)


def touch(places, now=None):
    session = load(places.session)
    session['last_used'] = now or time.time()
    save(places.session, session)
    return session


# -- what the smokes need -------------------------------------------------------------------------------------------
def probe(name, tag, environ=os.environ):
    """NAME's setup arguments and config changes, from the smoke itself (group_live.Live.setup with DSKIT_WARM_PROBE:
    nothing is started or written)."""
    out = state_dir(environ) / 'warm' / f'probe-{name}-{os.getpid()}.json'
    out.unlink(missing_ok=True)
    env = {k: v for k, v in environ.items() if k not in ('DSKIT_WARM', 'DSKIT_WARM_SESSION')}
    r = subprocess.run([sys.executable, '-B', str(KIT / f'{name}_smoke.py'), f'wp{tag}'], cwd=KIT, capture_output=True, text=True,
                       timeout=120, env=dict(env, DSKIT_WARM_PROBE=str(out)))
    if r.returncode or not out.exists():
        raise Refused(f'{name} cannot say what it needs ({(r.stdout + r.stderr).strip()[-300:]})')
    try:
        return json.loads(out.read_text())
    finally:
        out.unlink(missing_ok=True)


def merge(needs, baseline=None, config=None, server_args=None, rankings=None, slot_config=None):
    """One session for every smoke in NEEDS (probe results) plus explicit settings; Refused on a conflict.
    SLOT_CONFIG: one dict per slot, over CONFIG for that copy only (one player sees themself as a character, the other not)."""
    result = dict(baseline=list(baseline) if baseline else None, server_args=list(server_args or []), rankings=rankings,
                  deltas=[{'set': {**(config or {}), **((slot_config or [{}, {}])[s] or {})}, 'removed': []} for s in (0, 1)], smokes=[])
    for need in needs:
        name = need['name']
        if not need['launch']:
            raise Refused(f'{name} (in this mode) launches the games itself: it cannot run warm')
        if need['before_launch']:
            raise Refused(f'{name} changes the server before its games launch: it cannot run warm')
        if result['baseline'] is None:
            result['baseline'] = need['baseline']
        elif result['baseline'] != need['baseline']:
            raise Refused(f"{name} needs baseline {' '.join(need['baseline'])}, the session {' '.join(result['baseline'])}")
        if result['rankings'] is None:
            result['rankings'] = need['rankings']
        elif bool(result['rankings']) != bool(need['rankings']):
            raise Refused(f'{name} needs rankings {need["rankings"]}, the session {result["rankings"]}')
        from group_live import server_pairs
        have = dict(server_pairs(result['server_args']))
        for option, value in server_pairs(need['server_args']):
            if option in have and have[option] != value:
                raise Refused(f'{name} needs server {option} {value}, the session {have[option]}')
            if option not in have:
                result['server_args'] += [option] + ([value] if value is not None else []); have[option] = value
        for slot, (mine_, theirs) in enumerate(zip(result['deltas'], need['deltas'])):
            for key, value in theirs['set'].items():
                if key in mine_['set'] and mine_['set'][key] != value:
                    raise Refused(f's{slot} {key}: {name} needs {json.dumps(value)}, the session {json.dumps(mine_["set"][key])}')
                mine_['set'][key] = value
            mine_['removed'] = sorted(set(mine_['removed']) | set(theirs['removed']))
        result['smokes'].append(name)
    result['baseline'] = result['baseline'] or ['ep3-28h']
    result['rankings'] = bool(result['rankings'])
    return result


def configure_from(deltas):
    def configure(c, slot):
        c.update(deltas[slot]['set'])
        for key in deltas[slot]['removed']:
            c.pop(key, None)
    return configure


def config_args(args):
    config = {}
    for key in filter(None, (args.config_features or '').split(',')):
        if not re.fullmatch(r'\w+', key):
            raise Refused(f'--config-features: {key!r} is not a config key')
        config[key.strip()] = True
    if args.config:
        extra = json.loads(args.config)
        if not isinstance(extra, dict):
            raise Refused('--config takes a JSON object')
        config.update(extra)
    return config


def slot_config_args(args):
    """--config-s0 and --config-s1: config keys for one copy only, over --config."""
    out = []
    for slot in (0, 1):
        text = getattr(args, f'config_s{slot}', None)
        extra = json.loads(text) if text else {}
        if not isinstance(extra, dict):
            raise Refused(f'--config-s{slot} takes a JSON object')
        out.append(extra)
    return out


def needs_of(args, tag, environ=os.environ):
    names = [n for n in (args.for_ or '').split(',') if n]
    for name in names:
        if not re.fullmatch(r'\w+', name) or not (KIT / f'{name}_smoke.py').is_file():
            raise Refused(f'--for {name}: no such smoke')
    server_args, rankings = getattr(args, 'server_args', None), getattr(args, 'rankings', False)   # up only
    plan = merge([probe(name, tag, environ) for name in names], args.baseline.split() if args.baseline else None,
                 config_args(args), server_args.split() if server_args else None, rankings or None, slot_config_args(args))
    import fast
    if fast.enabled(environ):   # --fast (DSKIT_FAST=1): the switch in both configs, the flag on the server
        for delta in plan['deltas']:
            delta['set'][fast.KEY] = True
        plan['server_args'] = fast.server_args(plan['server_args'], environ)
    return plan


# -- up, relaunch, down ---------------------------------------------------------------------------------------------
def spawn_holder(places, fd, environ=os.environ):
    log = open(places.warm / 'holder.log', 'a')
    child = subprocess.Popen([sys.executable, '-B', str(Path(__file__).resolve()), 'hold', str(places.session)], pass_fds=(fd,),
                             stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT, start_new_session=True, env=dict(environ))
    log.close()
    return child.pid


def up(args, places, environ=os.environ):
    tag = args.tag
    if not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9_-]{0,40}', tag):
        raise Refused('TAG: letters, digits, _ or -')
    if places.session.exists() and load(places.session).get('status') != 'down':
        raise Refused(f"a warm session is {load(places.session).get('status')} ({load(places.session)['tag']}): dskit warm down first")
    fd = lock(places.live_lock, places.live_holder)
    try:
        return up_locked(args, places, environ, fd)
    except BaseException:
        places.live_holder.write_text('')
        raise
    finally:
        os.close(fd)   # the holder has its own copy when the session is up; else the lock is free again


def up_locked(args, places, environ, fd):
    tag = args.tag
    places.live_holder.write_text(f"{session_id(environ)} warm up {tag} (since {stamp(time.time())})\n")
    started = time.monotonic()
    plan = needs_of(args, tag, environ)
    from group_live import Live
    keys = set(plan['deltas'][0]['set']) | set(plan['deltas'][1]['set'])
    live = Live('warm', 'wu' + tag, PORT, keys=keys)
    live.report['plan'] = plan
    try:
        live.setup(configure_from(plan['deltas']), plan['server_args'], baseline=plan['baseline'], rankings=plan['rankings'])
    except BaseException as e:
        live.ok = False
        live.report['error'] = f'{type(e).__name__}: {e}'[-600:]
        live.report['pictures'] = live.pictures('warm-fail')   # both screens as the failure left them
        if getattr(args, 'keep_on_fail', False) and live.runtime.started and not isinstance(e, KeyboardInterrupt):
            # The games stay up for a look; the holder keeps the lock, `warm down` (or the idle time) ends them.
            session = session_of(args, live, plan, started, environ, status='broken')
            hand_over(places, fd, session, environ)
            live.report['kept'] = f"games left up (session {tag} broken): dskit warm down ends them"
            print(json.dumps(live.report, indent=2))
            raise SystemExit(1)
        live.runtime.cleanup(live.mods, live.originals, live.check)
        live.report['ending'] = live.runtime.ending
        print(json.dumps(live.report, indent=2))
        raise SystemExit(1)
    session = session_of(args, live, plan, started, environ)
    hand_over(places, fd, session, environ)
    print(json.dumps(dict(warm=tag, up_seconds=session['up_seconds'], launch_tag=live.tag, for_=plan['smokes'],
                          baseline=plan['baseline'], config=plan['deltas'], **{k: v for k, v in live.report.items() if v is True})))
    return 0


def session_of(args, live, plan, started, environ, status='up'):
    now, tag = time.time(), args.tag
    return dict(version=1, status=status, tag=tag, owner=session_id(environ),
                   mod=str(live.mod), run=str(live.run), port=live.port, relay=live.relay, key=live.key, ids=live.ids,
                   tokens=live.tokens, originals=live.originals, baseline=plan['baseline'], server_args=plan['server_args'],
                   rankings=plan['rankings'], deltas=plan['deltas'], smokes_for=plan['smokes'], launch_tag=live.tag,
                   active={str(s): t for s, t in live.runtime.active.items()}, started=live.runtime.started, fresh=True,
                   created=now, last_used=now, idle_seconds=int(float(args.idle) * 60), smokes=[],
                   up_seconds=round(time.monotonic() - started), fast=__import__('fast').FLAG in plan['server_args'])


def hand_over(places, fd, session, environ):
    """The session written, the live lock handed to its holder."""
    save(places.session, session)
    session['holder_pid'] = pid = spawn_holder(places, fd, environ)
    session['holder_start'] = process_start(pid)
    save(places.session, session)
    places.live_holder.write_text(holder_text(session) + '\n')


def relaunch(args, places, environ=os.environ):
    """The games again, fresh from their save (and the deployed mod), with the same server: a stop, a savebase, both
    launched at once. --for/--baseline change the config or baseline; --deploy TAG deploys the checkout first."""
    session = current(places)
    mine(session, environ)
    check(places, environ, states=('up', 'broken'))   # broken: a relaunch that failed, or warm up --keep-on-fail
    # (a probe session is refused there too: its game is relaunched by dskit warm down, then dskit probe NAME TAG --keep)
    if session.get('fast'):   # a fast session stays fast: the relaunched games get the switch again (--for included)
        environ = dict(environ, DSKIT_FAST='1')
        os.environ['DSKIT_FAST'] = '1'
    use = lock(places.use_lock, places.use_holder, 'the warm session is running a smoke')
    live = None
    try:
        places.use_holder.write_text(f"{session_id(environ)} warm relaunch (since {stamp(time.time())})\n")
        plan = session
        if args.for_ or args.baseline or args.config or args.config_features:
            plan = needs_of(args, session['tag'], environ)
            from group_live import server_pairs
            if not set(server_pairs(plan['server_args'])) <= set(server_pairs(session['server_args'])) or \
                    (plan['smokes'] and plan['rankings'] != session['rankings']):
                raise Refused(f"the server arguments differ ({plan['server_args']} rankings {plan['rankings']}, the server "
                              f"{session['server_args']} rankings {session['rankings']}): dskit warm down, then warm up with --for")
        from group_live import Live
        live = Live('warm', 'wr' + session['tag'] + str(int(time.time()) % 100000), session['port'], session=session,
                    keys=set(plan['deltas'][0]['set']) | set(plan['deltas'][1]['set']))
        live.runtime.relaunching = True
        if args.deploy:   # built while the games still run (they run what is deployed), deployed once they are stopped
            build = subprocess.run([str(KIT / 'dskit'), 'build'], env=dict(environ), capture_output=True, text=True)
            if build.returncode:
                raise Refused('build failed: ' + (build.stdout + build.stderr)[-400:])
        from feature_smoke import parallel
        parallel([lambda slot=slot: live.runtime.stop(slot, live.runtime.active[slot]) for slot in (0, 1)])
        session['fresh'] = False; session['status'] = 'relaunching'; save(places.session, session)
        if args.deploy:
            r = subprocess.run([str(KIT / 'dskit'), 'deploy', args.deploy], env=dict(environ, DSKIT_LOCKED='1'), capture_output=True, text=True)
            if r.returncode:
                raise Refused('deploy failed (the games are stopped; dskit warm down ends the session): ' + (r.stdout + r.stderr)[-400:])
        for slot in (0, 1):   # savebase refuses while a ds.exe runs: the stop can take a moment to show
            from group_live import until
            if not until(lambda slot=slot: subprocess.run(['python3', str(KIT / 'savebase.py'), f's{slot}', *plan['baseline']],
                                                          capture_output=True).returncode == 0, 60, 3):
                raise RuntimeError(f"savebase s{slot} {' '.join(plan['baseline'])} still refused after 60 s")
        live.write_configs(configure_from(plan['deltas']))
        letter = LETTERS[LETTERS.index(session['launch_tag'][-1]) + 1]
        live.tag = session['launch_tag'][:-1] + letter
        try:
            live.launch_both()
        finally:
            session.update(launch_tag=live.tag, active={str(s): t for s, t in live.runtime.active.items()},
                           started=session['started'] + live.runtime.started, last_used=time.time())
            save(places.session, session)
        session.update(status='up', fresh=True, baseline=plan['baseline'], deltas=plan['deltas'],
                       smokes_for=sorted(set(session.get('smokes_for', [])) | {n for n in plan.get('smokes', []) if isinstance(n, str)}))   # a plan that is the session has its run records there
        save(places.session, session)
        print(json.dumps(dict(warm=session['tag'], relaunched=live.tag, **{k: v for k, v in live.report.items() if v is True})))
        return 0
    except (RuntimeError, Refused) as e:   # once the games were stopped the session is broken: warm down ends it
        if session.get('status') == 'relaunching':
            session['status'] = 'broken'; save(places.session, session)
        if isinstance(e, Refused):
            raise
        print(json.dumps(dict(warm=session['tag'], relaunch_failed=str(e)[-400:], report=live.report if live else None)), file=sys.stderr)
        return 1
    finally:
        places.use_holder.write_text('')
        os.close(use)


class Gone:
    """The server's process as cleanup knows it, seen from a process that did not start it: stopped by its path."""
    def poll(self):
        return None


def down(places, environ=os.environ, auto=False, runtime_factory=None):
    """The standard ending once, for every launch the session made; then the holder ends and the live lock is free."""
    session = current(places)
    if not auto:
        mine(session, environ)
    use = None if auto else lock(places.use_lock, places.use_holder, 'the warm session is running a smoke')
    held = None
    try:
        if not auto and not holder_alive(session):   # the holder is gone, so the live lock may be free: take it
            held = lock(places.live_lock, places.live_holder)
        session['status'] = 'ending'; save(places.session, session)
        runtime = (runtime_factory or ending_runtime)(session)
        report = {'warm': session['tag'], 'auto': auto, 'smokes': session.get('smokes', [])}
        started = time.monotonic()
        ok = []
        def record(name, value):
            report[name] = bool(value); ok.append(bool(value))
        mods = [__import__('kitenv').LAB / f's{s}/redirect-data/mod/mod.json' for s in (0, 1)]
        runtime.cleanup(mods, session['originals'], record)
        report.update(ending=runtime.ending, ending_seconds=round(time.monotonic() - started), pass_=all(ok))
        try:
            import kitenv
            (Path(kitenv.N + '-live') / f"warm-{session['tag']}-down.json").write_text(json.dumps(report, indent=2))
        except (Exception, SystemExit):
            pass
        session.update(status='down', down=time.time(), ending_pass=all(ok))
        save(places.session, session)
        save(places.warm / f"session-{session['tag']}.json", session)
        places.session.unlink()
        print(json.dumps(report, indent=2))
        return 0 if all(ok) else 1
    finally:
        if not auto and holder_alive(session):
            os.kill(session['holder_pid'], signal.SIGTERM)
            for _ in range(50):
                if not holder_alive(session): break
                time.sleep(.1)
        places.live_holder.write_text('')
        if held is not None: os.close(held)
        if use is not None: os.close(use)


def ending_runtime(session):
    import kitenv
    from feature_smoke import Runtime
    runtime = Runtime.__new__(Runtime)
    runtime.name, runtime.base = 'warm', session['tag']
    runtime.notes, runtime.cwd, runtime.tools, runtime.mod = kitenv.N, kitenv.DS, KIT, Path(session['mod'])
    runtime.lab = kitenv.LAB; runtime.ev = Path(kitenv.N + '-live')
    runtime.active = {int(s): t for s, t in session['active'].items()}
    runtime.started = [tuple(x) for x in session['started']]
    runtime.helpers = [(Gone(), Path(session['run']) / 'openstrand-server.exe')] if session.get('run') else []   # a probe session has no server
    runtime.ending = {}
    return runtime


def hold(places, session_path, poll=POLL, down_action=None, clock=time.time, sleep=time.sleep):
    """The holder: keeps the live lock (an inherited fd) while the session is up; ends it after its idle time with no
    smoke using it; exits on SIGTERM (warm down) or when the session is gone or down."""
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(0))
    while True:
        try:
            session = load(session_path)
        except (OSError, ValueError):
            return 0
        if session.get('status') == 'down':
            return 0
        if session.get('status') in ('up', 'broken'):   # not while warm down or a relaunch works on it
            places.live_holder.write_text(holder_text(session, clock()) + '\n')
            if clock() - session['last_used'] >= session['idle_seconds']:
                try:
                    use = lock(places.use_lock, places.use_holder)
                except Busy:
                    use = None   # a smoke runs: it touches the session when it ends
                if use is not None:
                    try:
                        (down_action or (lambda: down(places, auto=True)))()
                    finally:
                        os.close(use)
                    return 0
        sleep(poll)


def status(places):
    if not places.session.exists():
        print('warm      none'); return 0
    s = load(places.session)
    probe = kind(s) == 'probe'
    print(f"warm      {s['tag']} {s['status']} (owner {s['owner']}, holder {'alive' if holder_alive(s) else 'GONE'}, "
          f"{'probe game s0' if probe else 'games'} {s['launch_tag']}, {'fresh' if s.get('fresh') else 'used'}, "
          f"{len(s.get('smokes', []))} {'probes' if probe else 'smokes'}, idle down at {stamp(s['last_used'] + s['idle_seconds'])})")
    if probe:
        print(f"warm for  probes (dskit probe NAME TAG --warm); baseline {' '.join(s['baseline'])}; config added "
              f"{json.dumps(s.get('config_added') or {})}" + ('; FAST TIMERS (test only)' if s.get('fast') else ''))
        return 0
    print(f"warm for  {','.join(s.get('smokes_for', [])) or '-'}; baseline {' '.join(s['baseline'])}; server {' '.join(s['server_args']) or '-'}"
          + ('; FAST TIMERS (test only)' if s.get('fast') else ''))
    return 0


def main(argv=None, environ=os.environ):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest='command', required=True)
    for name in ('up', 'relaunch'):
        p = sub.add_parser(name)
        if name == 'up':
            p.add_argument('tag')
            p.add_argument('--idle', default=str(IDLE_MINUTES), help='minutes without a smoke before the holder runs warm down')
            p.add_argument('--server-args', help="the server's extra arguments (else the smokes' of --for)")
            p.add_argument('--rankings', action='store_true')
            p.add_argument('--keep-on-fail', action='store_true', help='a failed warm up leaves the games running (pictures of both '
                           'screens are taken either way) as a broken session: look, then dskit warm relaunch or down')
            p.add_argument('--fast', action='store_true', help='test-only fast timers (DSKIT_FAST=1, fast.py): test_fast_timers in '
                           'both configs and --test-fast-timers on the server, for every smoke of the session')
        else:
            p.add_argument('--deploy', metavar='TAG', help='build, then deploy the checkout while the games are stopped')
        p.add_argument('--for', dest='for_', metavar='NAME,..', help='smokes the session must serve (their config, baseline, server)')
        p.add_argument('--baseline', help="savebase.py arguments after the slot, e.g. 'full --only autosave6'")
        p.add_argument('--config-features', metavar='KEY,..', help='config keys switched on in both copies')
        p.add_argument('--config', metavar='JSON', help='config keys and values for both copies')
        for slot in (0, 1):
            p.add_argument(f'--config-s{slot}', metavar='JSON', help=f'config keys and values for s{slot} only, over --config')
    for name in ('down', 'status', 'check'):
        sub.add_parser(name)
    p = sub.add_parser('touch'); p.add_argument('record', nargs='*', help='NAME TAG EXIT of the smoke that ended')
    p = sub.add_parser('hold'); p.add_argument('session')
    args = parser.parse_args(argv)
    if getattr(args, 'fast', False):   # the probes, the setup and the server all read it from the environment
        environ = dict(environ, DSKIT_FAST='1')
        os.environ['DSKIT_FAST'] = '1'
    places = Places(state_dir(environ))
    try:
        if args.command == 'up':
            try: return up(args, places, environ)
            except SystemExit as e: return e.code
        if args.command == 'relaunch': return relaunch(args, places, environ)
        if args.command == 'down': return down(places, environ)
        if args.command == 'status': return status(places)
        if args.command == 'check': print(check(places, environ)); return 0
        if args.command == 'touch':
            session = touch(places)
            session.setdefault('smokes', []).append(dict(zip(('name', 'tag', 'exit'), args.record), at=stamp(time.time())))
            save(places.session, session); return 0
        if args.command == 'hold': return hold(places, Path(args.session))
    except Busy as e:
        print(f'dskit: BUSY: {e}', file=sys.stderr); return 3
    except Refused as e:
        print(f'dskit: warm: {e}', file=sys.stderr); return 2
    except RuntimeError as e:   # a preflight of the warm setup (config keys of the checkout, a used tag)
        print(f'dskit: warm: {e}', file=sys.stderr); return 2


if __name__ == '__main__':
    sys.exit(main())
