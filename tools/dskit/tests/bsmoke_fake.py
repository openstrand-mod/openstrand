"""A fake game and a fake server for running a group_live.Live smoke script game-free (the backlog smokes' tests).

run_smoke(name, world) executes kit/NAME_smoke.py exactly as dskit would (argv TAG), with group_live.Live replaced by
FakeLive: no Windows, no slot, no sleeping. The scenario's reads and writes go to a World the test scripts:

    world = World()
    world.on_ds(r'puppet\\.scan', lambda w, slot, args: w.log(1, 'SCAN from Host Sam: 3 BTs'))   # a game's reaction
    world.route('GET', r'/coop/leaderboard', lambda w, body, token: {'rows': []})                  # the server's answer
    world.reader('structure', lambda w, slot, args: {...})                                         # a memory reader
    report, code = run_smoke('groupscan', world)

A mutant is the same world with one reaction removed or broken: the smoke must then FAIL (code 1). Everything the smoke
did is in world.calls (('ds', slot, args) / ('http', method, path, body) / ('reader', slot, kind, args)).
"""
import json
import re
import runpy
import sys
import time
from pathlib import Path
from unittest import mock

import smoketestenv  # noqa: F401  (a temporary DSKIT_CONFIG, before any kit module)
KIT = Path(__file__).resolve().parents[1] / 'kit'
if str(KIT) not in sys.path:
    sys.path.insert(0, str(KIT))
import group_live
from group_live import Live

ENDING_CHECKS = ('crash_records_clean', 'saves_unchanged', 'slots_verified', 'servers_stopped')


class World:
    """What the fake games and server know. Nothing here sleeps; log() is how a game 'writes' a mod log line."""

    def __init__(self, slots=2):
        self.logs = {s: '' for s in range(slots)}
        self.calls = []
        self.ds_rules, self.http_rules, self.readers = [], [], {}
        self.ui_state = 'UI state: gameplay flags=0'
        self.ui_states = {}          # slot -> its own UI line; missing slots use ui_state (the old behaviour)
        self.ending_ok = True        # False: the shared ending reports a failed check (crash record, save change ...)
        self.alive = True
        self.ids = ['id-host', 'id-visit']

    def ui(self, slot=0):
        return self.ui_states.get(slot, self.ui_state)

    def log(self, slot, *lines):
        self.logs[slot] += ''.join(l.rstrip('\n') + '\n' for l in lines)

    def on_ds(self, pattern, reaction, slot=None):
        """When a ds call's text (space-joined args, e.g. 'cmd puppet.scan 1') matches PATTERN (and SLOT, if given),
        REACTION(world, slot, args) runs; a returned string is the ds output."""
        self.ds_rules.append((re.compile(pattern), slot, reaction))

    def route(self, method, pattern, reaction):
        """REACTION(world, body, token) -> JSON-able answer for a server call whose path matches PATTERN."""
        self.http_rules.append((method, re.compile(pattern), reaction))

    def reader(self, kind, reaction):
        self.readers[kind] = reaction


class FakeRuntime:
    def __init__(self, world):
        self.world, self.active, self.ending = world, {0: 't', 1: 't'}, {}

    def cleanup(self, mods, originals, check):
        for name in ENDING_CHECKS:
            check(name, self.world.ending_ok)

    def ds(self, slot, tag, *args, **kw):
        return self.world_ds(slot, args)

    def world_ds(self, slot, args):
        w = self.world
        w.calls.append(('ds', slot, args))
        text = ' '.join(str(a) for a in args)
        out = ''
        for pattern, only, reaction in w.ds_rules:
            if (only is None or only == slot) and pattern.search(text):
                got = reaction(w, slot, args)
                out = got if isinstance(got, str) else out
        if args and args[0] == 'alive':
            return 'True' if w.alive else 'False'
        return out

    def reader(self, slot, script, *args, **kw):
        w = self.world
        kind = args[0] if args else script
        w.calls.append(('reader', slot, script, args))
        if kind not in w.readers:
            raise RuntimeError(f'fake reader {kind!r} has no answer (script {script})')
        return w.readers[kind](w, slot, args[1:])

    def run(self, slot):
        return dict(pid=100 + slot, created=slot)

    def stop(self, slot, tag, verify=True):
        self.world.calls.append(('stop', slot, tag))
        return True

    def process_alive(self, slot, tag, tries=3):
        return self.world.alive


class FakeLive(Live):
    """The real Live's checks, stages, require/skip/optional and finish; the games, the server and the clock are fake."""
    world = None

    def __init__(self, name, tag, port, session=None, keys=None, slots=None):
        w = self.world
        self.name, self.tag, self.port, self.relay, self.key = name, tag + 'a', port, port + 1, name + tag
        self.slots = tuple(slots) if slots is not None else (0, 1)
        self.tools = self.mod = self.lab = self.run = Path('/nonexistent-fake')
        self.options, self.warm, self.soft = {}, None, False
        # A world may name real config files (w.mods) for a smoke that edits one before a restart.
        self.mods = list(getattr(w, 'mods', None) or [Path('/nonexistent/s0'), Path('/nonexistent/s1')])
        self.originals = ['{}', '{}']
        self.tokens, self.ids = ['token-0', 'token-1'], list(w.ids)
        self.report, self.ok, self.started = {'tag': tag, 'live_verified': False}, True, time.monotonic()
        self.stage_name, self.stage_checks, self.marks = None, {}, {}
        self.runtime = FakeRuntime(w)

    def setup(self, configure, server_args=(), before_launch=None, baseline=('ep3-28h',), launch=True, rankings=False):
        for slot in (0, 1):
            # The configure callback must run for both slots without error; a world may name a starting config
            # (w.base_config, e.g. a stale key the smoke must refuse to run on).
            configure(dict(getattr(self.world, 'base_config', None) or {}), slot)
        self.world.calls.append(('setup', tuple(server_args), tuple(baseline), bool(rankings)))
        if before_launch:
            before_launch()

    def ds(self, slot, *args):
        return self.runtime.world_ds(slot, args)

    def log_path(self, slot):
        return Path(f'/nonexistent/log{slot}')

    def log(self, slot):
        return self.world.logs[slot]

    def trace(self):
        return self.world.logs.get('trace', '')

    def http(self, method, path, body=None, token='', header='Authorization'):
        w = self.world
        w.calls.append(('http', method, path, body))
        for m, pattern, reaction in w.http_rules:
            if m == method and pattern.search(path):
                return json.loads(json.dumps(reaction(w, body, token)))
        raise RuntimeError(f'HTTP {path}: the fake server has no route')

    def gateway(self, slot, call, body):
        return self.http('POST', '/gate/e/' + call, body, 'token-' + str(slot))

    def reader(self, slot, kind, *args):
        return self.runtime.reader(slot, 'group_features_read.py', kind, *args)

    def ui(self, slot, timeout=8):
        return self.world.ui(slot)

    def wait_ui(self, slot, predicate, timeout, step=.25):
        state = self.world.ui(slot)
        return state if predicate(state) else None

    def pad_done(self, slot, lines, timeout=60):
        self.world.calls.append(('pad', slot, tuple(lines)))
        self.ds(slot, 'pad', *lines)
        return 'PAD script finished'

    def records(self, slot):
        return self.runtime.reader(slot, 'world_records.py', 'records')

    def alive(self, slots=(0, 1)):
        return self.world.alive

    def finish(self):
        self.report['ending'] = {}
        self.report['pass'] = self.ok
        self.report['live_verified'] = bool(self.ok and self.report.get('outcome') != 'skipped')
        raise SystemExit(0 if self.ok else 1)


def _fast_until(pred, seconds, step=None):
    value = pred()
    return value if value else pred()


def run_smoke(name, world, tag='t1', env=None):
    """Run kit/NAME_smoke.py with the fakes. Returns (report, exit code). The fake clock never sleeps."""
    FakeLive.world = world
    captured = {}
    real_finish = FakeLive.finish

    def finish(self):
        captured['report'] = self.report
        return real_finish(self)

    code = 0
    import signal
    handlers = {s: signal.getsignal(s) for s in (signal.SIGTERM, signal.SIGINT)}   # entry() installs its own
    try:
        return _run(name, tag, env, captured, finish)
    finally:
        for s, h in handlers.items():
            signal.signal(s, h)


def _run(name, tag, env, captured, finish):
    code = 0
    with mock.patch.object(group_live, 'Live', FakeLive), mock.patch.object(group_live, 'until', _fast_until), \
            mock.patch.object(FakeLive, 'finish', finish), mock.patch.object(time, 'sleep', lambda s: None), \
            mock.patch.dict('os.environ', env or {}), mock.patch.object(sys, 'argv', [name + '_smoke.py', tag]):
        try:
            runpy.run_path(str(KIT / (name + '_smoke.py')), run_name='__main__')
        except SystemExit as e:
            code = e.code if isinstance(e.code, int) else 1
    return captured.get('report', {}), code
