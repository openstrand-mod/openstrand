"""Shared live-only setup for the second group smoke batch; imported after entry().

No live action occurs on import. Runtime owns every recorded game and helper and
performs the standard checked ending, including deleting the trace file.

Fast iteration (README "Fast iteration"): a Live made with a warm session (`dskit smoke NAME TAG --warm`) attaches to
the games and server `dskit warm up` left running instead of starting its own, and its end is the between-smokes check;
`run_stages` lets a warm run be resumed from a stage (`--from STAGE`); `require(..., essential=False)` records and goes
on in soft mode; `until` and `wait_ui` poll as fast as what they read allows.
"""
import contextlib
import functools
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import time
import sys
import traceback
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))   # dsconfig: beside the kit
import dsconfig  # noqa: E402
import smokelib
from feature_smoke import Runtime, OPTIONS, parallel
import fast

PY = list(dsconfig.WINPY)
LAB = dsconfig.COPIES
# The smoke server's policy. Rankings stay off: a game signed in to the server (online_server) asks for its ranking
# records once the save is loaded, and a world before 4f06e41 answers them with an empty rw.ms, which the game reads ten
# medals from unchecked (ds.exe+0x3459890): a smoke crashed both copies 2.5 s after `AUTO in game`, which the
# relay showed as `OTHERS player 20x left` and `frames 0`. Off, the schedules are empty and the game asks nothing more.
# signals_smoke never signs in, so it never met this. A smoke that needs rankings passes rankings=True.
def server_policy(rankings=False):
    return ['--policy', 'friends', '--policy-set', 'rankings=' + ('on' if rankings else 'off')]
# Both copies show the other's body: the wait that works after launch The two saves start side by side, and a
# game's first `AUTO in game` can come before a second load screen, so act on a copy only after this line.
SHOWN = r'OTHERS near 1 connected 1 bodies made 1 shown 1'
NOT_TICKING_MARK = 'mod not ticking'   # ds.py command(): a command file the mod did not take in 10 s
NOT_TICKING = 'UI state: loading flags=unknown (mod not ticking: a command is still pending)'
ACCOUNTS = ('hostsam', 'visitsam')
NAMES = ('Host Sam', 'Visiting Sam')
# One account and name per copy, in slot order, for a run of more copies (trio.py); a Live uses as many as it has slots.
ALL_ACCOUNTS = ACCOUNTS + ('thirdsam',)
ALL_NAMES = NAMES + ('Third Sam',)


def shown_pattern(copies=2):
    """The log line of a game that shows every other copy's body: SHOWN for two copies, `near 2 ...` for three."""
    n = copies - 1
    return f'OTHERS near {n} connected {n} bodies made {n} shown {n}'
def all_shown(text, copies=2):
    """TEXT (a game's mod log) shows every other copy: shown_pattern, or a player drawn as their chosen character (their
    Sam body hidden, `CHARACTER wanted .. shown K`) making up the Sam bodies that are not shown."""
    if re.search(shown_pattern(copies), text):
        return True
    n = copies - 1
    sams = re.findall(rf'^OTHERS near {n} connected {n} bodies made {n} shown (\d+)', text, re.M)
    chars = re.findall(r'^CHARACTER wanted \d+ budget \d+ bodies \d+ shown (\d+)', text, re.M)
    return bool(sams and chars) and int(sams[-1]) + int(chars[-1]) >= n
# Report keys a resumed run (--from) never takes from the last report: they describe that run, not the scenario.
RUN_KEYS = {'tag', 'pass', 'live_verified', 'seconds', 'error', 'ending', 'warm', 'stages', 'failed_stage', 'soft_failures',
            'resumed_from', 'log_marks', 'warnings', 'failure', 'ready'}


until = smokelib.until   # the one polling loop (smokelib.until: adaptive step, a last ask at the deadline)


def level_key(oid):
    h = 1469598103934665603  # groupevents.cpp's basis (not textbook FNV-1a)
    for ch in oid.encode():
        h = ((h ^ ch) * 1099511628211) & ((1 << 64) - 1)
    return h & ((1 << 52) - 1)


def in_world(state):
    """A `UI state:` line of a game a smoke can start from: in the world (or a stopping room), no menu, pause, terminal,
    cutscene or load over it."""
    return bool(state) and state.startswith(('UI state: gameplay', 'UI state: busy')) and not any(
        f in state for f in ('Cutscene', 'TerminalOperation', 'PauseMenu', 'Loading'))


def server_pairs(args):
    """Server arguments as (option, value) pairs; a flag without a value pairs with None."""
    args, pairs, i = list(args), [], 0
    while i < len(args):
        if i + 1 < len(args) and not str(args[i + 1]).startswith('--'):
            pairs.append((args[i], args[i + 1])); i += 2
        else:
            pairs.append((args[i], None)); i += 1
    return pairs


class WarmRefused(RuntimeError):
    """The warm session cannot run this smoke as it is (config, baseline, server, mode): nothing was changed."""


def counted_as_setup(method):
    """Checks that fail inside METHOD are the setup's (Live.failure); the mark stays when it raises."""
    @functools.wraps(method)
    def run(self, *args, **kwargs):
        self.setting_up = True
        result = method(self, *args, **kwargs)
        self.setting_up = False
        return result
    return run


class Live:
    # Defaults for a Live made without __init__ (the tests): a cold run, no stage open.
    warm, soft, stage_name, marks, options = None, False, None, {}, {}
    slots = (0, 1)   # the copies of the run; trio.py passes (0, 1, 2)
    setting_up, setup_stages = False, ()   # inside setup(); the stages run_stages(setup=..) named

    def __init__(self, name, tag, port, session=None, keys=None, slots=None):
        """session: a warm session (warm.py) to attach to, else the one dskit named (--warm), else a cold run.
        keys: the config keys to preflight when NAME is not a feature smoke (warm.py's own setup)."""
        import kitenv
        self.name = name
        if slots is not None:
            self.slots = tuple(slots)
        self.tools, self.mod = Path(kitenv.TOOLS), Path(kitenv.W)
        self.lab = LAB
        self.options = dict(OPTIONS)
        if session is None and self.options.get('warm'):
            session = json.loads(Path(os.environ['DSKIT_WARM_SESSION']).read_text())
        self.warm = session
        self.mods = [self.folder(s) / 'redirect-data/mod/mod.json' for s in self.slots]
        self.tokens, self.ids = [], []
        self.report = {'tag': tag, 'live_verified': False}
        self.ok, self.started = True, time.monotonic()
        soft = self.options.get('soft')
        self.soft = bool(session) if soft is None else soft
        self.stage_name, self.stage_checks, self.marks = None, {}, {}
        if session:
            # The session's server and games; this smoke's own tag names only its report and pictures.
            self.run = Path(session['run'])
            self.tag, self.port, self.relay, self.key = session['launch_tag'], session['port'], session['relay'], session['key']
            self.ids, self.tokens = list(session['ids']), list(session['tokens'])
            self.originals = list(session['originals'])
            self.runtime = Runtime(name, tag, kitenv.N, kitenv.DS, self.tools, self.mod, self.lab, self.run, warm=session, keys=keys, slots=self.slots)
            self.runtime.active = {int(s): t for s, t in session['active'].items()}
        else:
            self.run = kitenv.run_dir(name + '-' + tag)
            self.tag, self.port, self.relay = tag + 'a', port, port + 1
            self.key = (name + re.sub(r'\W', '', tag))[:32]   # the relay token's limit (world/relay.cpp): groupfootpaths+gfpns2groupfootpaths is 34
            self.runtime = Runtime(name, tag, kitenv.N, kitenv.DS, self.tools, self.mod, self.lab, self.run, keys=keys, slots=self.slots)
            self.originals = [m.read_text() for m in self.mods]

    # -- checks ---------------------------------------------------------------------------------------------------
    def check(self, name, value):
        self.report[name] = bool(value)
        if name == 'saves_unchanged':   # the real saves: a warning, never a failure
            if not value: self.report.setdefault('warnings', []).append('the real saves changed or could not be compared (not a failure)')
        else:
            self.ok = self.ok and bool(value)
            if not value:
                self.__dict__.setdefault('failed_checks', []).append((name, self.setting_up or self.stage_name in self.setup_stages))
        if self.stage_name:
            self.stage_checks.setdefault(self.stage_name, []).append(name)
        return bool(value)

    def require(self, name, value, essential=True):
        """A check the run cannot go on without. essential=False: the next steps can still run without it, so in soft
        mode (--soft, the default in a warm run) it is recorded as failed and the run goes on."""
        if not self.check(name, value):
            if self.soft and not essential:
                self.report.setdefault('soft_failures', []).append(name)
                return value
            raise RuntimeError(name)
        return value

    def skip(self, name, why):
        self.report.setdefault('optional', {})[name] = {'result': 'skipped', 'reason': why}

    def optional(self, name, value):
        self.report.setdefault('optional', {})[name] = {'result': 'passed' if value else 'failed'}
        self.check(name, value)

    # -- games, logs, server --------------------------------------------------------------------------------------
    def ds(self, slot, *args):
        return self.runtime.ds(slot, self.tag, *args)

    def folder(self, slot):
        """The folder of the copy that plays SLOT: the kit copy's, or a store copy's data folder (DS_EPIC_SLOT, DS_XBOX_SLOT)."""
        import epiccopy
        return epiccopy.folder(slot) if epiccopy.is_store_copy(slot) else self.lab / f's{slot}'

    def log_path(self, slot):
        r = self.runtime.run(slot)
        return self.folder(slot) / 'redirect-data/mod' / f"mod-{r['pid']}-{r['created']:016x}.log"

    def log(self, slot):
        path = self.log_path(slot)
        tails = self.__dict__.setdefault('tails', {}); t = tails.get(slot)
        if t is None or t.path != path: t = tails[slot] = smokelib.LogTail(path)
        try: return t.read()   # cumulative log, with only the newly appended bytes read from disk
        except OSError: return ''

    def since(self, slot):
        """This smoke's part of a game's log: from where it stood when the smoke attached (a warm session's log holds
        the earlier smokes too; a resumed run keeps its first attempt's mark). A cold run: the whole log."""
        tag, mark = self.marks.get(slot, (None, 0))
        text = self.log(slot)
        return text[mark:] if tag == self.runtime.active.get(slot) else text

    def trace(self):
        path = self.run / 'calls.log'
        return path.read_text(errors='replace') if path.exists() else ''

    def http(self, method, path, body=None, token='', header='Authorization'):
        # Windows loopback is where the smoke's server lives. Check every status;
        # an interop/HTTP failure is never an empty successful answer.
        code = ("import json,sys,urllib.request as u\n"
                "r=u.Request(sys.argv[1],data=sys.argv[3].encode() if sys.argv[3] else None,method=sys.argv[2])\n"
                "sys.argv[4] and r.add_header(sys.argv[5],('Bearer ' if sys.argv[5]=='Authorization' else '')+sys.argv[4])\n"
                "print(u.urlopen(r,timeout=8).read().decode())")
        for attempt in range(3):
            result = subprocess.run(PY + ['-c', code, f'http://127.0.0.1:{self.port}/{self.key}' + path,
                method, json.dumps(body) if body is not None else '', token, header], capture_output=True, text=True, timeout=25)
            # WSL could not start the Windows program (a busy machine): nothing was sent yet, so it is asked again.
            if not result.returncode or 'UtilAcceptVsock' not in result.stderr:
                break
            time.sleep(2)
        if result.returncode:
            raise RuntimeError('HTTP ' + path + ': ' + result.stderr[-400:])
        return json.loads(result.stdout)

    def gateway(self, slot, call, body):
        # A game's own login replaces any token obtained before launch. Resolve
        # its current session fresh from world.json for each request.
        world = json.loads((self.run / 'world.json').read_text())
        token = next(t for t, player in world['sessions'].items() if player == self.ids[slot])
        return self.http('POST', '/gate/e/' + call, body, token)

    def reader(self, slot, kind, *args):
        return self.runtime.reader(slot, 'group_features_read.py', kind, *args)

    # -- UI ---------------------------------------------------------------------------------------------------------
    def ui(self, slot, timeout=8):
        """The mod's `UI state:` line, written now on request (read-only). On the whale's long load the mod did not
        tick and the request stayed pending (ds.py: 'still pending; mod not ticking?'); that is a load, never the end:
        NOT_TICKING, which reads as loading."""
        mark = len(self.log(slot))
        try:
            self.ds(slot, 'cmd', 'puppet.ui', 'state')
        except RuntimeError as error:
            if NOT_TICKING_MARK in str(error):
                return NOT_TICKING
            raise
        def got():
            lines = re.findall(r'^UI state: .*$', self.log(slot)[mark:], re.M); return lines[-1] if lines else None
        return until(got, timeout) or ''

    def wait_ui(self, slot, predicate, timeout, step=.25):
        """The first `UI state:` line PREDICATE accepts, or None after TIMEOUT s: no fixed wait. With virtual_pad on
        the mod logs every change (looked at four times a second), so after one line on request only the log's new
        part is read, every STEP s; the line is asked for again every 3 s in case the change log is off."""
        state = self.ui(slot)
        if predicate(state):
            return state
        path, end, asked = self.log_path(slot), time.monotonic() + timeout, time.monotonic()
        offset = path.stat().st_size if path.exists() else 0
        while time.monotonic() < end:
            time.sleep(step)
            if time.monotonic() - asked >= 3:
                asked = time.monotonic(); state = self.ui(slot, timeout=2)
                if state and predicate(state):
                    return state
                offset = path.stat().st_size if path.exists() else offset
                continue
            try:
                with path.open('rb') as f:
                    f.seek(offset); chunk = f.read()
            except FileNotFoundError: continue   # the game has just started: its mod has not opened the log yet
            whole = chunk.rfind(b'\n') + 1
            offset += whole
            lines = re.findall(r'^UI state: .*$', chunk[:whole].decode('utf-8', 'replace'), re.M)
            if lines and predicate(lines[-1]):
                return lines[-1]
        return None

    def pad_done(self, slot, lines, timeout=60):
        """A pad script, waited for until the mod says it finished (or failed, or refused it)."""
        mark = len(self.log(slot)); self.ds(slot, 'pad', *lines)
        m = until(lambda: re.search(r'PAD script (finished|FAILED|refused)[^\n]*', self.log(slot)[mark:]), timeout)
        return m.group(0) if m else f'no PAD line in {timeout} s'

    def reset_to_world(self, slots=None, tries=5):
        """A warm smoke's start: each game out of whatever the last smoke left open (menus, pause, the terminal) and back
        to play: Esc while a menu is up, a wait while a cutscene or load runs, then a short settle. Recorded in the report
        (warm.reset); `warm_reset_sN` fails when a game is still not in the world (soft: the smoke goes on)."""
        slots = self.slots if slots is None else slots
        def one(slot):
            steps, state = [], self.ui(slot)
            for _ in range(tries):
                if not state or state.startswith('UI state: unknown') or in_world(state):
                    break
                if 'Cutscene' in state or state.startswith(('UI state: cutscene', 'UI state: loading')) or 'Loading' in state:
                    time.sleep(2)
                else:
                    steps.append(self.pad_done(slot, ['tap ESC', 'wait 1200'], timeout=15)[:80])
                state = self.ui(slot)
            return dict(escapes=steps, state=state[:200])
        result = dict(zip(slots, parallel([lambda slot=slot: one(slot) for slot in slots])))
        time.sleep(float(os.environ.get('DSKIT_SETTLE_WORLD', '1.5')))
        self.report.setdefault('warm', {})['reset'] = {f's{s}': r for s, r in result.items()}
        for slot, r in result.items():
            known = r['state'] and not r['state'].startswith('UI state: unknown')
            self.require(f'warm_reset_s{slot}', in_world(r['state']) or not known, essential=False)
        return result

    # -- setup ----------------------------------------------------------------------------------------------------
    def standard_config(self, original, slot, session, tokens=None):
        c = self.runtime.config(original)
        tokens = tokens or self.tokens
        c['slot'] = slot   # distinct per copy (the mod wants 0..15 apart; a third copy's own file says 2 already)
        c.update(server='127.0.0.1', provider='game', session=session, game_thread=True, puppet_probe=True, partner_tag=True,
            others=32, relay=f'127.0.0.1:{self.relay}', relay_key=self.key, relay_mode='broadcast', player_id=201 + slot,
            nickname=ALL_NAMES[slot], online_server=f'http://127.0.0.1:{self.port}/{self.key}/k/{ALL_ACCOUNTS[slot]}/auth/ds',
            virtual_pad=True, strand_token=tokens[slot], strand_notices=True)
        return c

    def deltas(self, configure, originals=None):
        """What CONFIGURE changes in each slot's standard config: {'set': {key: value}, 'removed': [key]} per slot.
        Independent of the server's port, key and tokens, so a smoke's needs compare with a warm session's."""
        originals = originals or self.originals
        session = json.loads(originals[0])['session']
        out = []
        for slot, original in enumerate(originals):
            standard = self.standard_config(original, slot, session, ['token-' + str(s) for s in self.slots])
            after = json.loads(json.dumps(standard)); configure(after, slot); fast.configure(after)
            out.append({'set': {k: v for k, v in after.items() if k not in standard or standard[k] != v},
                        'removed': sorted(set(standard) - set(after))})
        return out

    def savebase(self, baseline):
        # '--per-slot' (trio up --per-slot): slot N > 0 gets NAME-sN, the per-game test saves `trio snapshot --slot N` keeps.
        per_slot = '--per-slot' in baseline
        base = [b for b in baseline if b != '--per-slot']
        for slot in self.slots:   # one after the other: savebase keeps an unknown state as a baseline of its own
            mine = [f'{base[0]}-s{slot}', *base[1:]] if per_slot and slot != 0 else base
            subprocess.run(['python3', str(self.tools / 'savebase.py'), f's{slot}', *mine], check=True, capture_output=True)

    def start_server(self, server_args=(), rankings=False):
        self.run.mkdir(parents=True, exist_ok=False)
        shutil.copy(self.mod / 'world/build/openstrand-server.exe', self.run / 'openstrand-server.exe')
        if getattr(self, 'world_seed', None):   # trio up: the test save's server world (trio.world_seed)
            shutil.copy(self.world_seed, self.run / 'world.json')
        with open(self.run / 'server.out', 'w') as output:
            self.runtime.spawn(['./openstrand-server.exe', '--port', str(self.port), '--data', 'world.json', '--log', 'events.log',
                '--trace', 'calls.log', '--prefix', self.key, '--relay-port', str(self.relay), '--relay-key', self.key,
                '--name', 'Smoke', *server_policy(rankings), *server_args], cwd=self.run, stdin=subprocess.DEVNULL,
                stdout=output, stderr=subprocess.STDOUT, start_new_session=True, seeded=bool(getattr(self, 'world_seed', None)))
        self.require('server_listening', until(lambda: 'listening' in (self.run / 'server.out').read_text(), 15, .4))
        for i, account in enumerate(ALL_ACCOUNTS[:len(self.slots)]):
            auth = self.http('GET', f'/k/{account}/auth/ds?provider=steam&display_name=' + ALL_NAMES[i].replace(' ', '%20') + '&code=00')
            self.ids.append(auth['user']['id'])
            self.tokens.append(self.http('POST', '/coop/notice-token', {'player': account, 'relay_id': str(201 + i)})['token'])

    # -- identity=keys ----------------------------------------------------------------------------------------------
    passes = {}   # slot -> ticket, relay token and id, notice token, account; made by start_keys_server

    def win(self, path):
        return smokelib.win(path)

    def call(self, who, method, name, body):
        """One signed call of a launcher (`openstrand-server call`), its JSON answer."""
        exe = self.run / 'openstrand-server.exe'
        done = subprocess.run([str(exe), 'call', '--key', self.win(self.run / f'{who}.key'), '--port', str(self.port), '--prefix', self.key,
                               method, name, json.dumps(body)], capture_output=True, text=True, timeout=60, cwd=self.run)
        if done.returncode:
            raise RuntimeError(f'signed call {name} of {who}: {done.stderr[-300:] or done.stdout[-300:]}')
        return json.loads(done.stdout)

    def start_keys_server(self, server_args=(), rankings=False, standins=(), *, owned=False):
        """start_server for identity keys (the smoke passes `--policy-set identity=keys` itself): no /k/ sign-in. The launcher's
        part is made here: a key per player (`openstrand-server keygen`), its ticket, and for the two games the relay token and
        the notice token. STANDINS names further keys (a ticket each, no relay) that the smoke signs in itself. Used as
        `live.start_server = live.start_keys_server`; `live.passes[slot]` holds them, `live.keys_configure` writes them."""
        self.run.mkdir(parents=True, exist_ok=False)
        exe = self.run / 'openstrand-server.exe'
        shutil.copy(self.mod / 'world/build/openstrand-server.exe', exe)

        def keygen(who):
            public = subprocess.run([str(exe), 'keygen', '--out', self.win(self.run / f'{who}.key')],
                                    check=True, capture_output=True, text=True, timeout=60, cwd=self.run).stdout.strip()
            return public

        owner = keygen('host') if owned else ''
        if owned and not re.fullmatch(r'[0-9a-f]{64}', owner):
            raise RuntimeError('keygen did not return a server owner public key')
        owner_args = ['--owner', owner] if owner else []
        if getattr(self, 'world_seed', None):   # trio up: the test save's server world (trio.world_seed)
            shutil.copy(self.world_seed, self.run / 'world.json')
        with open(self.run / 'server.out', 'w') as output:
            self.runtime.spawn(['./openstrand-server.exe', '--port', str(self.port), '--data', 'world.json', '--log', 'events.log',
                '--trace', 'calls.log', '--prefix', self.key, '--relay-port', str(self.relay), '--relay-key', self.key,
                '--name', 'Smoke', *server_policy(rankings), *server_args, *owner_args], cwd=self.run, stdin=subprocess.DEVNULL,
                stdout=output, stderr=subprocess.STDOUT, start_new_session=True, seeded=bool(getattr(self, 'world_seed', None)))
        self.require('server_listening', until(lambda: 'listening' in (self.run / 'server.out').read_text(), 15, .4))
        self.passes = {}
        for slot, who in enumerate(('host', 'visit') + tuple(standins)):
            public = owner if who == 'host' and owner else keygen(who)
            account = 'ed25519-' + public
            name = NAMES[slot] if slot < 2 else who.capitalize()
            entry_ = dict(account=account, ticket=self.call(who, 'POST', 'ticket', {'player': account, 'name': name})['ticket'], who=who, name=name)
            if slot < 2:
                token = self.call(who, 'POST', 'relay-token', {'player': account})
                entry_.update(relay=token['token'], relay_id=token['relay_id'],
                              notice=self.call(who, 'POST', 'notice-token', {'player': account, 'relay_id': str(token['relay_id'])})['token'])
            self.passes[slot] = entry_
        self.ids = [self.passes[0]['account'], self.passes[1]['account']]
        self.tokens = [self.passes[0]['notice'], self.passes[1]['notice']]

    def keys_configure(self, c, slot):
        """The games' keys config: the ticket address, the relay token and its id, the notice token. player_map is on because the
        mod refuses a strand_token no feature uses (strand_token_users)."""
        p = self.passes.get(slot, {})
        c.update(online_server=f'http://127.0.0.1:{self.port}/{self.key}/t/{p.get("ticket", "")}/auth/ds',
                 relay_key=p.get('relay', ''), player_id=int(p.get('relay_id', 201 + slot)), strand_token=p.get('notice', ''),
                 player_map=True)

    def write_configs(self, configure):
        session = json.loads(self.originals[0])['session']
        written = []
        for i, original in enumerate(self.originals):
            c = self.standard_config(original, i, session)
            configure(c, i)
            fast.configure(c)   # DSKIT_FAST=1: the test-only fast timers (fast.py)
            temp = self.mods[i].with_suffix('.tmp'); temp.write_text(json.dumps(c)); temp.replace(self.mods[i])
            written.append(c)
        return written

    def ready(self, name, slot, at=None, within=3.0, still_ms=800, seconds=20):
        """Requires a Sam a step can start from: in the world with nothing open, not dead or caught, within WITHIN metres of AT
        (game axes, when given) and standing still for STILL_MS. The game says when (pad.h `until`), so it takes as long as it
        takes, at most SECONDS a step. report['ready'][NAME] has what was seen; its failure in a setup stage is a setup failure."""
        seen = self.report.setdefault('ready', {})[name] = dict(slot=slot)
        started, why = time.monotonic(), ''
        state = self.wait_ui(slot, in_world, seconds)
        if not state:
            why = 'not in the world: ' + (self.ui(slot) or 'no UI line')[:200]
        if not why:
            try:
                vitals = self.runtime.reader(slot, 'groupstate.py', 'vitals')
            except Exception as e:
                vitals = {}; seen['vitals_error'] = str(e)[-160:]   # unread is said, not judged: the steps below still prove him there
            if vitals.get('dead') or vitals.get('caught'):
                why = 'Sam is ' + ('dead' if vitals.get('dead') else 'caught')
        if not why:
            ms, lines = int(seconds * 1000), []
            if at:
                lines.append(f'wait {ms} until near {at[0]:.2f} {at[1]:.2f} {within:g}')
            lines.append(f'wait {ms} until still {int(still_ms)}')
            answer = self.pad_done(slot, lines, timeout=len(lines) * seconds + 10)
            why = '' if answer.startswith('PAD script finished') else answer[:300]
        seen.update(seconds=round(time.monotonic() - started, 1), why=why)
        return self.require(name, not why)

    def launch_both(self, slots=None, wait='240'):
        """Both games launched and loaded: one after the other by default (s1 waited for before s0 starts).
        DSKIT_PARALLEL_LAUNCH=1 launches and loads them at once, for configs where the games do not both sign in: a
        warm up that launched both at once saw s1 take a Steam ticket answer meant for s0 while on
        its loading screen (`ONLINE login task state 6`, signed in again), stayed `paused flags=Setup+SystemPause` on
        that screen and never reached the world, so both_shown failed. One after the other, the second game's sign-in
        only knocks the first back once it plays, which the mod puts right."""
        slots = tuple(reversed(self.slots)) if slots is None else slots   # (1, 0) for the pair: the last slot first
        if os.environ.get('DSKIT_PARALLEL_LAUNCH') != '1':
            for slot in slots:
                self.ds(slot, 'launch')
                self.require(f'in_world_s{slot}', 'AUTO in game' in self.ds(slot, 'wait', 'AUTO in game', wait))
        else:
            parallel([lambda slot=slot: self.ds(slot, 'launch') for slot in slots])
            loaded = parallel([lambda slot=slot: self.ds(slot, 'wait', 'AUTO in game', wait) for slot in slots])
            for slot, text in zip(slots, loaded):
                self.require(f'in_world_s{slot}', 'AUTO in game' in text)
        if getattr(self, 'wait_shown', True):   # trio up --no-shown: a save that starts in a cutscene shows nobody until it ends
            self.require('both_shown', until(lambda: all(all_shown(self.log(s), len(self.slots)) for s in self.slots), 90))

    def pictures(self, name):
        """A picture of each launched game's screen, NAME-s0, NAME-s1 (for the record, never judged), and its UI line from the log."""
        out = {}
        for slot in sorted(self.runtime.active):
            try:
                lines = re.findall(r'^UI state: .*$', self.log(slot), re.M)
                out[f's{slot}'] = dict(picture=self.ds(slot, 'shot', f'{name}-s{slot}')[-200:], ui=lines[-1][:200] if lines else None)
            except Exception as e:
                out[f's{slot}'] = dict(picture='no picture: ' + str(e)[-160:])
        return out

    @counted_as_setup
    def setup(self, configure, server_args=(), before_launch=None, baseline=('ep3-28h',), launch=True, rankings=False):
        # baseline: savebase.py's arguments after the slot (bosses: the `full` baseline with one checkpoint kept).
        server_args = fast.server_args(server_args)   # DSKIT_FAST=1: --test-fast-timers (a warm session must have it too)
        probe = os.environ.get('DSKIT_WARM_PROBE')
        if probe:   # warm.py up --for NAME: what this smoke needs, then out before anything is started or written
            Path(probe).write_text(json.dumps(dict(name=self.name, baseline=list(baseline), server_args=list(server_args),
                rankings=bool(rankings), before_launch=bool(before_launch), launch=bool(launch), deltas=self.deltas(configure))))
            os._exit(0)
        if self.warm:
            if self.warm.get('fast'):
                self.report['fast_timers'] = fast.record(self.name)
            return self.attach(configure, server_args, before_launch, baseline, launch, rankings)
        self.savebase(baseline)
        self.start_server(server_args, rankings)
        if fast.FLAG in server_args:   # the server says it took the flag (world/main.cpp), else the run is not fast
            self.report['fast_timers'] = fast.record(self.name)
            self.require('fast_server_on', until(lambda: fast.SERVER_LINE in (self.run / 'server.out').read_text(), 10))
            self.report['fast_timers']['server_line'] = True
        self.write_configs(configure)
        if before_launch:
            before_launch()
        if not launch:   # the smoke launches itself (bosses: one launch per candidate checkpoint)
            return
        self.launch_both()

    def refusal(self, configure, server_args=(), before_launch=None, baseline=('ep3-28h',), launch=True, rankings=False):
        """Why the warm session cannot run this smoke as it is, or None."""
        s, tell = self.warm, 'dskit warm relaunch --for ' + self.name
        if not launch:
            return 'this smoke (in this mode) launches the games itself: run it without --warm'
        if before_launch:
            return 'this smoke changes the server before its games launch: run it without --warm'
        if list(baseline) != list(s['baseline']):
            return f"baseline {' '.join(baseline)} but the warm session has {' '.join(s['baseline'])}: {tell} --baseline '{' '.join(baseline)}'"
        if bool(rankings) != bool(s.get('rankings')) or not set(server_pairs(server_args)) <= set(map(tuple, server_pairs(s['server_args']))):
            return (f"server arguments {list(server_args)} rankings {rankings} but the warm server has {s['server_args']} rankings "
                    f"{s.get('rankings')}: dskit warm down, then dskit warm up TAG --for {self.name}")
        missing = []
        for slot, (mine, theirs) in enumerate(zip(self.deltas(configure), s['deltas'])):
            missing += [f's{slot} {k}={json.dumps(v)} (session: {json.dumps(theirs["set"][k]) if k in theirs["set"] else "not set"})'
                        for k, v in mine['set'].items() if k not in theirs['set'] or theirs['set'][k] != v]
            missing += [f's{slot} without {k}' for k in mine['removed'] if k not in theirs['removed']]
        if missing:
            return ('the mod reads its config once, at launch, and the warm games lack: ' + '; '.join(missing) +
                    f': {tell} (keeps the server, about 2 minutes)')
        return None

    def attach(self, configure, server_args=(), before_launch=None, baseline=('ep3-28h',), launch=True, rankings=False):
        """A warm run's setup: the session's games and server, after checking they are what this smoke would have
        made. Nothing is written or launched; the games are put back in the world unless the run resumes a stage."""
        why = self.refusal(configure, server_args, before_launch, baseline, launch, rankings)
        s = self.warm
        info = self.report.setdefault('warm', {})
        info.update(session=s['tag'], since=s['created'], launch_tag=s['launch_tag'], fresh=bool(s.get('fresh')),
                    extra_config=[{k: v for k, v in theirs['set'].items() if k not in mine['set']}
                                  for mine, theirs in zip(self.deltas(configure), s['deltas'])] if not why else None)
        if why:
            raise WarmRefused('warm session refused: ' + why)
        self.require('warm_alive', all(parallel([lambda slot=slot: self.runtime.process_alive(slot, self.runtime.active[slot])
                                                 for slot in self.slots])))
        self.marks = {slot: (self.runtime.active[slot], len(self.log(slot))) for slot in self.slots}
        self.report['log_marks'] = {str(slot): list(mark) for slot, mark in self.marks.items()}
        self.mark_used()
        if not self.options.get('from_stage'):
            self.reset_to_world()

    def mark_used(self):
        """The session's games are no longer as their save left them (warm.py: `fresh`)."""
        path = os.environ.get('DSKIT_WARM_SESSION')
        if path and Path(path).exists():
            s = json.loads(Path(path).read_text())
            if s.get('fresh'):
                s['fresh'] = False
                temp = Path(path).with_suffix('.tmp'); temp.write_text(json.dumps(s, indent=1)); temp.replace(path)

    # -- stages ---------------------------------------------------------------------------------------------------
    @contextlib.contextmanager
    def stage(self, name):
        """One named part of the scenario, recorded in report['stages'] (result, seconds, the checks it made). A failure
        inside names it `failed_stage`: in a warm run the games stay up and `--from NAME` reruns from here."""
        record = self.report.setdefault('stages', {}).setdefault(name, {})
        self.stage_name, started = name, time.monotonic()
        try:
            yield
            record['result'] = 'passed' if all(self.report.get(c) for c in self.stage_checks.get(name, [])) else 'failed'
        except BaseException as e:
            record['result'] = 'failed'
            record['error'] = (str(e) or type(e).__name__)[-300:]
            self.report.setdefault('failed_stage', name)
            raise
        finally:
            record['seconds'] = round(time.monotonic() - started, 1)
            record['checks'] = self.stage_checks.get(name, [])
            self.stage_name = None

    def last_report(self):
        path = os.environ.get('DSKIT_WARM_LAST') or str(Path(os.environ.get('DSKIT_WARM_SESSION', '.')).parent / f'last-{self.name}.json')
        if not Path(path).exists():
            raise WarmRefused(f'--from: no earlier warm run of {self.name} in this session to keep the first stages from')
        return json.loads(Path(path).read_text())

    def resume(self, names, start):
        """--from START: the stages before START keep what the last report of this smoke (same warm session, same
        mode) recorded; their checks count again in this run's verdict."""
        last = self.last_report()
        if (last.get('warm') or {}).get('session') != self.warm['tag'] or last.get('mode') != self.report.get('mode'):
            raise WarmRefused(f"--from: the last {self.name} report is from warm session {(last.get('warm') or {}).get('session')} "
                              f"mode {last.get('mode')}, not {self.warm['tag']} mode {self.report.get('mode')}")
        failed = last.get('failed_stage')
        if failed in names and names.index(start) > names.index(failed):
            raise WarmRefused(f'--from {start}: the last run failed in {failed}, so the stages after it never ran: --from {failed} (or earlier)')
        for key, value in last.items():
            if key not in RUN_KEYS:
                self.report.setdefault(key, value)
        marks = last.get('log_marks') or {}
        self.marks = {int(s): tuple(m) for s, m in marks.items()} or self.marks
        self.report['log_marks'] = {str(s): list(m) for s, m in self.marks.items()}
        self.report['resumed_from'] = dict(stage=start, report=last.get('tag'))
        for name in names[:names.index(start)]:
            kept = dict((last.get('stages') or {}).get(name, {}), result='kept')
            self.report.setdefault('stages', {})[name] = kept
            for check in kept.get('checks', []):
                self.check(check, last.get(check))

    def run_stages(self, stages, fresh=(), setup=()):
        """STAGES: [(name, callable)] run in order, each inside stage(name). --from NAME (warm) starts there.
        fresh: stage names that need games just as their save left them: a warm run that would start at one refuses when
        an earlier smoke used the games (dskit warm relaunch), unless --from names it (you know where the games are).
        setup: stage names that only bring the games to where the feature is tried; when nothing but their checks failed the
        report's `failure` says `setup`: the feature was not judged."""
        self.setup_stages = tuple(setup)
        names = [n for n, _ in stages]
        asked = self.options.get('from_stage')
        start = asked or names[0]
        if start not in names:
            raise WarmRefused(f"--from {start}: this smoke's stages are {', '.join(names)}")
        if start != names[0]:
            self.resume(names, start)
        elif self.warm and not asked and names[0] in fresh and not self.warm.get('fresh'):
            raise WarmRefused(f"{self.name}'s first stage {names[0]} needs the games as their save left them and an earlier smoke "
                              f"used them: dskit warm relaunch (or --from {names[0]} when they still stand where it starts)")
        for name, action in stages[names.index(start):]:
            with self.stage(name):
                action()

    # -- end --------------------------------------------------------------------------------------------------------
    def records(self, slot):
        return self.runtime.reader(slot, 'world_records.py')['records']

    def alive(self, slots=None):
        slots = self.slots if slots is None else slots
        return all(self.ds(s, 'alive') == 'True' for s in slots)

    def failure(self):
        """`setup` when only checks of the setup failed (the feature was never judged), else `feature`. One failed check outside
        the setup (a crash, the ending's checks) makes it `feature`: nothing about the feature is hidden behind the setup."""
        failed = self.__dict__.get('failed_checks', [])
        if failed:
            return 'setup' if all(in_setup for _, in_setup in failed) else 'feature'
        return 'setup' if self.setting_up or self.report.get('failed_stage') in self.setup_stages else 'feature'

    def finish(self):
        self.report['ending'] = self.runtime.ending
        skipped = self.report.get('outcome') == 'skipped'   # a documented skip is not a live verification
        self.report['pass'] = self.ok
        self.report['live_verified'] = bool(self.ok and not skipped)
        if not self.ok:
            self.report['failure'] = self.failure()
        self.report['seconds'] = round(time.monotonic() - self.started)
        if self.warm and os.environ.get('DSKIT_WARM_SESSION') and self.report.get('stages'):
            # The next `--from` keeps the stages before it from here (written whole, then moved into place). A run that
            # was refused before its first stage leaves the last one in place.
            path = Path(os.environ['DSKIT_WARM_SESSION']).parent / f'last-{self.name}.json'
            try:
                temp = path.with_suffix('.tmp'); temp.write_text(json.dumps(self.report, indent=1)); temp.replace(path)
            except OSError:
                self.report['warm']['last_report'] = 'not written: ' + traceback.format_exc(limit=1)[-200:]
        print(json.dumps(self.report, indent=2))
        raise SystemExit(0 if self.ok else 1)
