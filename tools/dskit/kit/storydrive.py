#!/usr/bin/env python3
"""Unattended story driver for one running Death Stranding copy (test tool; run it live on a running copy).

Usage: storydrive.py SLOT TAG VERB [ARGS] [--timeout S] [--rules FILE] [--ev DIR] [--lab DIR]
  skip [SECONDS]      calm gameplay through cutscenes, pause dialogs, dialogues, Game Over, loading / Resume Game. An
                      unrecognised UI state is never clicked: the driver waits without input, then stops with a
                      screenshot and the UI line saved (exit 4).
  orders [--all]      main and sub orders (all categories with --all): id, number, state, under way (missions.py).
  goto X Y Z          the mod's `puppet.ride goto` (`--exact [--heading H]`: `place`, no ground snap).
  start ID | success ID | giveup ID   the mod's `puppet.cargo order` requests (start; + 1e9; + 2e9). ID: 0x372d7 or decimal.
  interact [MS]       hold F (default 2000 ms, the terminal smoke's press).
  watch SECONDS       one JSON line per event: UI state changes, world changes, BODY/DOUBLE/OTHERS/GUARD/ORDER log lines,
                      mission state changes, CRASH/HANG records, game exit.
  wait SECONDS        nothing pressed, the crash oracle running.
  step FILE           a JSON list of steps ("goto 1 2 3" or {"verb": "goto", "args": [1, 2, 3], "timeout": 90}); stops at
                      the first failure and saves the evidence.
Exit: 0 done, 1 failed or timed out, 2 usage, 3 the game crashed / exited / shows an error dialog, 4 stuck on a UI state.

The crash oracle runs inside every wait of every verb: the recorded process is gone (ds.py alive), or this process's own
crash log (crash-<pid>-<created>.log; a header pid that is not this one is ignored) holds a CRASH record, or the game shows
an error dialog. It reports the crash address and the last 60 log lines. Input goes through the mod's pad.script only; a
copy is read from its own mod log (the run file names its pid), never by scanning folders."""
import argparse, json, os, re, shlex, subprocess, sys, time
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent)); import kitenv

KIT = Path(__file__).resolve().parent
LAB_ROOT = kitenv.LAB
WINPY = list(kitenv.WINPY)
# Clicks that worked live (kit/jobs_smoke.py, bosses_smoke.py).
RESUME = 'point 0.51 0.866 1500 LMB'          # a loading screen at 100 % waits on "Resume Game"
SKIP = 'point 0.855 0.845 1500 LMB'           # a cutscene's Skip prompt, bottom right
SKIP_HELD = 'point 0.855 0.845 3000 LMB'      # a click, then a held press, in turn (a first press may only show it)
PAUSE_SKIP = ['tap RIGHT', 'wait 600', 'tap ENTER', 'wait 1500']   # the cutscene's Pause dialog: Continue, Skip to its right
PAUSE_CLICK = ['point 0.566 0.686 300 LMB']   # the same dialog by pointer (skip.py)
CONFIRM = ['tap ENTER', 'wait 2000']
CATEGORY = {0: 'main', 1: 'sub', 2: 'standard delivery', 3: 'standard collection', 8: 'race', 9: 'firing range'}
ARRAYS = {'108': 'static', '110': 'dynamic', '118': 'online'}
ORDER_RE = re.compile(r'^ \+(?P<arr>[0-9a-f]+) id (?P<id>[0-9a-f]+) state (?P<state>\S+) mask (?P<mask>[0-9a-f]+) flags (?P<flags>[0-9a-f]+) '
                      r'instance (?P<inst>yes|no) no (?P<no>-?\d+) detail (?P<detail>-?\d+)', re.M)
WATCHED = re.compile(r'^(BODY|DOUBLE|OTHERS|GUARD|ORDER)\b')
WORLD = re.compile(r'^(MAP area|SPAWN another world|POSE (?:un)?available|AUTO in game|PROGRESS )')
CALM = ('calm', 'room')
PASSIVE = ('wait', 'none', 'unrecognised', 'radio')


class Fault(Exception):
    """The crash oracle fired: the report says what and where."""
    def __init__(self, report): super().__init__(report.get('kind')); self.report = report


class CommandStuck(Exception):
    """A command file the mod never took (the mod is not ticking: loading, or not running)."""


def classify(line, rules=()):
    """(kind, info) of a `UI state:` line. Kinds: calm, room, demo_pause, cutscene, loading, dialogue, gameover, wait (the
    mod is not ticking: nothing can be pressed), none (no UI line yet), rule (a user rule, info = the rule) and
    unrecognised (never clicked)."""
    if not line: return 'none', None
    for r in rules:
        if re.search(r['match'], line): return 'rule', r
    if 'not ticking' in line: return 'wait', None
    # A radio call after a hand-in (the Elder, order 20): the codec page talks to its end by itself.
    if 'CallingRadio' in line and 'menu=Radio' in line: return 'radio', None
    if 'ui_demo_pause_menu_view' in line: return 'demo_pause', None
    if 'ui_game_over_menu_view' in line or re.search(r' flags=\S*\bGameOver\b', line): return 'gameover', None
    if 'ui_common_dialogue' in line or 'CommonDialogue' in line or re.search(r' page=6\b', line): return 'dialogue', None
    if line.startswith('UI state: loading') or 'ui_loading_screen_menu_view' in line or re.search(r' flags=\S*\bLoading\b', line): return 'loading', None
    # Every terminal menu carries the game's Cutscene flag (bit 6): with the device menu page up it is a menu, never clicked
    # (skip pressed through an open terminal 31 times reached 'Cancel the selected order?'). A terminal hologram
    # scene has no page (page=unknown) and stays a cutscene.
    # The delivery Results page (flag Result, order 7): 'Skip' is a left click.
    if re.search(r' flags=\S*\bResult\b', line): return 'result', None
    # A tutorial page inside a terminal (menu fields as the UI state line shows them; Wind Farm: 'Chiral Bandwidth' on QpidResult):
    # OK is a click; a narrated page has no OK until its line ends (the click then does nothing, the next tick retries).
    if 'dialog=pnl_tutorial' in line: return 'tutorial', None
    # 'Chiral Network Coverage / New strand established' after a facility joins (Wind Farm): Next is a click.
    if 'menu=QpidResult' in line and 'dialog=none' in line: return 'qpid', None
    # 'Deliver Requested Cargo' summary (Port Knot City, a partial 1/4): 'Next' is a click; a partial hand-in goes through.
    if 'menu=HandOver' in line and 'dialog=none' in line: return 'handover', None
    # The order reward screen after a hand-in (order 8: Select Cargo with 'Reward' on the shelf, Subspace set, no
    # Delivery page): ESC leaves it and the reward stays on the shelf (it goes to the private locker).
    if 'TerminalOperation' in line and 'BaggageSelect' in line and 'Subspace' in line and 'menu=Delivery' not in line:
        return 'reward', None
    # Back in the terminal's own first menu, nothing over it (order 24's hand-in ends there): ESC leaves it.
    if 'focus=itm_delivery_first_menu' in line and 'dialog=none' in line: return 'terminal', None
    if 'TerminalOperation' in line and 'ui_device_menu_view' in line: return 'unrecognised', None
    if 'Cutscene' in line or line.startswith('UI state: cutscene'): return 'cutscene', None
    if any(w in line for w in ('TerminalOperation', 'PauseMenu', 'SystemPause')) or line.startswith(('UI state: menu', 'UI state: paused', 'UI state: frontend')):
        return 'unrecognised', None
    if line.startswith('UI state: gameplay'): return 'calm', None
    if line.startswith('UI state: busy') and 'PrivateRoom' in line: return 'room', None
    return 'unrecognised', None


def action_for(kind, info, attempt):
    """The pad lines for a recognised kind; ATTEMPT (tries of that kind so far) alternates the variants."""
    if kind == 'rule': return list(info.get('pad', []))
    if kind == 'demo_pause': return list(PAUSE_SKIP if attempt % 2 == 0 else PAUSE_CLICK)
    if kind == 'cutscene': return [SKIP if attempt % 2 == 0 else SKIP_HELD, 'wait 1000']
    if kind == 'loading': return [RESUME, 'wait 1000']
    if kind in ('dialogue', 'gameover'): return list(CONFIRM)
    if kind == 'result': return ['click L', 'wait 1500']
    if kind == 'tutorial': return ['point 0.866 0.74 1200 LMB', 'wait 3000']
    if kind == 'qpid': return ['point 0.852 0.843 1200 LMB', 'wait 3000']
    if kind == 'handover': return ['point 0.32 0.765 1500 LMB', 'wait 4000']
    if kind == 'terminal': return ['tap ESC 150', 'wait 2500']
    if kind == 'reward': return ['tap ESC 150', 'wait 3000']
    return []


def pad_ms(lines):
    """About how long a pad script runs (its last number, plus the 200 ms release after a press)."""
    total = 0
    for l in lines:
        w = l.split(' until ')[0].split()   # `key W 8000 until near X Y M`: at most its own 8000
        if not w or not w[-1].isdigit(): continue
        total += int(w[-1]) + (200 if w[0] in ('tap', 'press', 'click') else 0)
    return total


def parse_id(text):
    """A mission id as 0x372d7 or decimal digits (never a bare hex: it is ambiguous)."""
    text = str(text).strip().lower()
    if re.fullmatch(r'0x[0-9a-f]+', text): return int(text, 16)
    if re.fullmatch(r'\d+', text): return int(text)
    raise ValueError(f'mission id {text!r}: write it 0x... or in decimal')


def parse_orders(text):
    out = []
    for m in ORDER_RE.finditer(text):
        det = int(m['detail']); mid = int(m['id'], 16); st = m['state']
        out.append(dict(id=hex(mid), id_dec=mid, number=int(m['no']), state=st, category=CATEGORY.get(det, f'detail {det}'), detail=det,
                        mask=int(m['mask'], 16), under_way=st == 'Progress' or m['inst'] == 'yes', instance=m['inst'] == 'yes', array=ARRAYS.get(m['arr'], m['arr'])))
    return out


def crash_info(text, pid=None):
    """What one crash log's text (decoded) says; None when it is another process's log (header pid)."""
    head = re.search(r'^CRASH_RECORD\t.*?\bpid=(\d+)', text, re.M)
    if head and pid is not None and int(head[1]) != int(pid): return None
    lines = text.splitlines(); crashes = [l for l in lines if l.startswith('CRASH\t')]
    info = dict(records=len(crashes), hangs=sum(l.startswith('HANG\t') for l in lines))
    if crashes:
        first = crashes[0]; info['line'] = first[:400]; info['first_chance'] = 'first chance' in first
        code = re.search(r'\b0x[0-9a-fA-F]{8}\b', first); info['code'] = code[0] if code else None
        at = re.search(r'\bat (\S+)', first); ex = re.search(r'\b(?:execute|read|write)\s+(0x[0-9a-fA-F]+)', first)
        info['address'] = at[1] if at else (ex[1] if ex else None); info['access_address'] = ex[1] if ex else None
        info['stack'] = next((l for l in lines if l.startswith('CRASH_STACK')), '')[:600]
    return info


class Copy:
    """One running copy, read and driven through the mod's files (ds.py's own protocol): the mod log, pad.script and the
    puppet.* command files; ds.py for liveness and screenshots; the native Windows readers (dialog.py, missions.py)."""
    def __init__(self, slot, tag, ev, lab=LAB_ROOT, runner=None, native=None, clock=time.time, sleep=time.sleep, poll=1.0, command_wait=10.0):
        self.slot, self.tag, self.ev, self.lab = int(slot), tag, Path(ev), Path(lab)
        self.runner, self.native = runner or self._ds, native or self._native
        self.clock, self.sleep, self.poll, self.command_wait = clock, sleep, poll, command_wait
        self._run = None
    # -- the recorded process
    @property
    def run_file(self): return self.ev / (f'run-{self.tag}.json' if self.slot == 0 else f'run-{self.tag}-s{self.slot}.json')
    def run(self):
        if self._run is None:
            try: self._run = json.loads(self.run_file.read_text())
            except (OSError, ValueError): raise SystemExit(f'no run file {self.run_file}: launch the copy under this tag first')
        return self._run
    def stamp(self): r = self.run(); return f"{r['pid']}-{r['created']:016x}"
    @property
    def inst(self): return self.lab / f's{self.slot}'
    def mod_dir(self): return self.inst / 'redirect-data' / 'mod'
    def log_path(self): return self.mod_dir() / f'mod-{self.stamp()}.log'
    def crash_path(self): return self.inst / 'redirect-data' / f'crash-{self.stamp()}.log'
    def presence_path(self): return self.mod_dir() / f'presence-{self.stamp()}.jsonl'
    # -- the mod log
    def size(self):
        try: return self.log_path().stat().st_size
        except OSError: return 0
    def read_from(self, offset):
        """(complete new lines, new offset): a line still being written is left for the next read."""
        try:
            with open(self.log_path(), 'rb') as f:
                end = f.seek(0, 2); offset = offset if 0 <= offset <= end else 0; f.seek(offset); data = f.read()
        except OSError: return [], offset
        cut = data.rfind(b'\n') + 1
        return data[:cut].decode('utf-8', 'replace').splitlines(), offset + cut
    def tail(self, n=60, chunk=1 << 20):
        try:
            with open(self.log_path(), 'rb') as f:
                end = f.seek(0, 2); f.seek(max(0, end - chunk)); data = f.read()
        except OSError: return []
        return data.decode('utf-8', 'replace').splitlines()[-n:]
    def last_ui(self):
        for l in reversed(self.tail(4000, 4 << 20)):
            if l.startswith('UI state:'): return l
        return None
    # -- commands to the mod
    def command(self, name, body):
        target = self.mod_dir() / name; deadline = self.clock() + self.command_wait
        while target.exists() and self.clock() < deadline: self.sleep(.05)
        if target.exists(): raise CommandStuck(f'{name} still pending: the mod is not ticking')
        tmp = target.with_suffix('.tmp'); tmp.write_text(body); tmp.replace(target)
    def cmd(self, name, *words): self.command(name, ' '.join([*map(str, words), self.stamp()]) + '\n')
    def pad(self, lines): self.command('pad.script', f'pad {self.stamp()}\n' + ''.join(l + '\n' for l in lines))
    # -- ds.py and the native readers
    def _ds(self, args, timeout=60):
        try: r = subprocess.run(['python3', '-B', str(KIT / 'ds.py'), str(self.slot), self.tag, *map(str, args)], capture_output=True, text=True, timeout=timeout)
        except subprocess.TimeoutExpired: return ''
        return (r.stdout + r.stderr).strip()
    def _native(self, script, *args, timeout=90):
        try:
            win = subprocess.check_output(['wslpath', '-w', str(KIT / script)], text=True).strip()
            r = subprocess.run(WINPY + [win, *map(str, args)], capture_output=True, text=True, errors='replace', timeout=timeout)
        except (subprocess.SubprocessError, OSError): return ''
        return r.stdout
    def alive(self):
        """True / False as ds.py alive answered, None when Windows could not be asked."""
        lines = (self.runner(['alive'], 60) or '').strip().splitlines(); v = lines[-1] if lines else ''
        return True if v == 'True' else False if v == 'False' else None
    def dialog(self): return (self.native('dialog.py', self.run()['pid'], timeout=30) or '').strip()
    def missions_text(self): return self.native('missions.py', self.run()['pid'], 'all') or ''
    def shot(self, name):
        out = (self.runner(['shot', name], 60) or '').split()
        return out[-1] if out else ''
    def position(self):
        """The porter's place from the presence log's tail, in goto's axes (presence x, z, y: walkto.py's reading), or None."""
        try:
            with open(self.presence_path(), 'rb') as f:
                size = f.seek(0, 2); f.seek(max(0, size - 65536)); tail = f.read().decode('utf-8', 'replace').splitlines()
        except OSError: return None
        for line in reversed(tail):
            try:
                l = json.loads(line)['local']
                if l.get('available'): return [l['x'], l['z'], l.get('y')]
            except (ValueError, KeyError, TypeError): pass
        return None


class Oracle:
    """The crash oracle shared by every verb. check() returns a fault report or None; a fault latches."""
    def __init__(self, copy, alive_every=5.0, dialog_every=20.0):
        self.copy, self.alive_every, self.dialog_every = copy, alive_every, dialog_every
        self.fault = None; self._alive_at = self._dialog_at = -1e18; self.unknown = 0
        self.records = []; self._seen = set()     # CRASH/HANG lines not yet taken by take_records()
    def crash_log(self):
        """(info, text) of this process's own crash log; None when absent or another process's."""
        try: raw = self.copy.crash_path().read_bytes()
        except OSError: return None
        text = raw.decode('utf-16-le', 'replace') if raw[1:2] == b'\0' else raw.decode('utf-8', 'replace')
        info = crash_info(text, self.copy.run()['pid'])
        return None if info is None else (info, text)
    def take_records(self):
        out, self.records = self.records, []; return out
    def check(self, force=False):
        if self.fault: return self.fault
        c = self.copy; now = c.clock(); kind = None; extra = {}
        got = self.crash_log()
        if got:
            for l in got[1].splitlines():
                if l.startswith(('CRASH\t', 'HANG\t')) and l not in self._seen: self._seen.add(l); self.records.append(l[:400])
            if got[0]['records']: kind, extra = 'crash', dict(crash=got[0])
        if not kind and (force or now - self._alive_at >= self.alive_every):
            self._alive_at = now; a = c.alive()
            if a is False: kind = 'exit'
            elif a is None: self.unknown += 1
        if not kind and (force or now - self._dialog_at >= self.dialog_every):
            self._dialog_at = now; d = c.dialog()
            if d: kind, extra = 'dialog', dict(dialog=d[:800])
        if kind:
            r = c.run(); self.fault = dict(kind=kind, pid=r['pid'], created=r['created'], **extra)
            if kind != 'crash':
                got = self.crash_log()
                if got and got[0]['records']: self.fault['crash'] = got[0]
            self.fault['last_log'] = c.tail(60)
        return self.fault


class Driver:
    def __init__(self, copy, oracle=None, rules=(), out=None, patience=15.0, calm=6.0, stuck=180.0, mission_every=10.0):
        self.c, self.o = copy, oracle or Oracle(copy); self.rules = list(rules); self.patience, self.calm, self.stuck = patience, calm, stuck
        self.mission_every = mission_every; self.evdir = copy.ev / f'storydrive-{copy.tag}'; self.out = out; self.count = 0

    # -- plumbing
    def emit(self, ev):
        ev = dict(ev); ev.setdefault('t', round(self.c.clock(), 3)); self.count += 1
        line = json.dumps(ev, ensure_ascii=False, default=str)
        if self.out is not None: print(line, file=self.out, flush=True)
        try:
            self.evdir.mkdir(parents=True, exist_ok=True)
            with open(self.evdir / 'events.jsonl', 'a') as f: f.write(line + '\n')
        except OSError: pass
    def check(self):
        f = self.o.check()
        if f: raise Fault(f)
    def nap(self, secs=None):
        self.c.sleep(self.c.poll if secs is None else secs); self.check()
    def until(self, pred, deadline, step=None):
        """pred() truthy -> its value; None at the deadline. The oracle runs on every turn."""
        while True:
            v = pred()
            if v: return v
            if self.c.clock() >= deadline: return None
            self.nap(step)
    def ask(self, name, *words):
        try: self.c.cmd(name, *words); return True
        except CommandStuck as e: self.emit(dict(ev='command_stuck', file=name, why=str(e))); return False
    def run_pad(self, lines, deadline):
        """Send a pad script and wait for the mod to finish it: {'ok', 'why'}."""
        cur = [self.c.size()]
        try: self.c.pad(lines)
        except CommandStuck as e: return dict(ok=False, why=str(e))
        def done():
            new, cur[0] = self.c.read_from(cur[0])
            return next((l for l in new if l.startswith(('PAD script FAILED', 'PAD script finished'))), None)
        got = self.until(done, min(deadline, self.c.clock() + pad_ms(lines) / 1000 + 15))
        if got is None: return dict(ok=False, why='the mod did not finish the pad script in time')
        return dict(ok=not got.startswith('PAD script FAILED'), why=got[:200])
    def ui_now(self, wait=2.5):
        """(newest UI line, fresh): asked for now; fresh is False when the mod did not answer (not ticking)."""
        cur = [self.c.size()]
        if not self.ask('puppet.ui', 'state'): return self.c.last_ui(), False
        def new():
            ls, cur[0] = self.c.read_from(cur[0]); u = [l for l in ls if l.startswith('UI state:')]
            return u[-1] if u else None
        line = self.until(new, self.c.clock() + wait)
        return (line, True) if line else (self.c.last_ui(), False)
    def evidence(self, name, result):
        """What a failure needs saved: the result, the last 60 log lines, the UI line, a screenshot."""
        d = self.evdir / name; d.mkdir(parents=True, exist_ok=True)
        (d / 'log-last60.txt').write_text('\n'.join(self.c.tail(60)) + '\n')
        (d / 'ui.txt').write_text((self.c.last_ui() or '(no UI state line in the log)') + '\n')
        try: result['shot'] = self.c.shot(f'storydrive-{name}'); (d / 'shot.txt').write_text(result['shot'] + '\n')
        except Exception as e: (d / 'shot.txt').write_text(f'screenshot failed: {e}\n')
        result['evidence'] = str(d)
        (d / 'result.json').write_text(json.dumps(result, indent=1, ensure_ascii=False, default=str))

    # -- verbs
    def skip(self, seconds=600.0, deadline=None):
        t0 = self.c.clock(); end = min(t0 + float(seconds), deadline or 1e18)
        calm_since = last_key = same_since = None; tries = {}
        def done(ok, **kw): return dict(verb='skip', ok=ok, actions=dict(tries), seconds=round(self.c.clock() - t0, 1), **kw)
        while self.c.clock() < end:
            line, fresh = self.ui_now(); now = self.c.clock()
            kind, info = classify(line, self.rules)
            if kind in CALM:
                calm_since = calm_since or now
                if now - calm_since >= self.calm: return done(True, place='world' if kind == 'calm' else 'room', ui=line)
                self.nap(); continue
            calm_since = None
            if (kind, line) != last_key: last_key, same_since = (kind, line), now
            if kind in PASSIVE:   # nothing is pressed: wait for the state to change
                if now - same_since > self.patience * {'wait': 4, 'radio': 20}.get(kind, 1):
                    why = {'wait': 'the mod does not answer (not ticking)', 'none': 'no UI state line in the log (virtual_pad off?)', 'radio': 'a radio call without an end'}.get(kind, 'unrecognised UI state: nothing was pressed')
                    return done(False, kind='stuck', why=why, ui=line)
                self.nap(); continue
            if now - same_since > self.stuck: return done(False, kind='stuck', why=f'{kind}: the same state for {self.stuck:.0f} s after {tries.get(kind, 0)} tries', ui=line)
            lines = action_for(kind, info, tries.get(kind, 0))
            if not lines: self.nap(); continue
            tries[kind] = tries.get(kind, 0) + 1
            r = self.run_pad(lines, end); self.emit(dict(ev='skip_action', kind=kind, pad=lines, ok=r['ok'], ui=(line or '')[:160]))
            self.nap(1.0)
        return done(False, kind='failed', why='timeout: not in calm gameplay in time', ui=self.c.last_ui())

    def read_orders(self, include_all=False):
        text = self.c.missions_text()
        if 'mission system' not in text: return None
        rows = parse_orders(text)
        return rows if include_all else [r for r in rows if r['category'] in ('main', 'sub') or r['under_way']]

    def orders(self, include_all=False):
        rows = self.read_orders(include_all)
        if rows is None: return dict(verb='orders', ok=False, kind='failed', why='missions.py printed no mission system (not in a world, or the Windows reader failed)')
        return dict(verb='orders', ok=True, count=len(rows), under_way=[r for r in rows if r['under_way']], orders=rows)

    def goto(self, x, y, z, exact=False, heading=0.0, tol=40.0, deadline=None):
        deadline = deadline or self.c.clock() + 120
        fail = lambda why, **kw: dict(verb='goto', ok=False, kind='failed', why=why, **kw)
        if any(v != v or abs(v) > 1e7 for v in (x, y, z, heading)): return fail('coordinate out of range')
        cur = [self.c.size()]
        n = lambda v: str(int(v)) if v == int(v) else repr(v)
        if not self.ask('puppet.ride', *(['place', n(x), n(y), n(z), n(heading)] if exact else ['goto', n(x), n(y), n(z)])): return fail('puppet.ride still pending: the mod is not ticking')
        def got():
            ls, cur[0] = self.c.read_from(cur[0])
            return next((l for l in ls if re.match(r'RIDE (goto|place) (done|refused|unavailable)', l)), None)
        line = self.until(got, deadline)
        if line is None: return fail('timeout: the mod logged neither done nor refused')
        if not line.endswith(' done'): return fail(line[:200] + ' (needs a porter in the world and no game event or cutscene)')
        if self.c.position() is None and not self.c.presence_path().exists(): return dict(verb='goto', ok=True, verified=None, note='no presence log: arrival not read back')
        def arrived():
            p = self.c.position()
            return p if p and ((p[0] - x) ** 2 + (p[1] - y) ** 2) ** .5 <= tol else None
        p = self.until(arrived, deadline)
        if p is None: return fail(f'timeout: the porter is not within {tol:.0f} m of the place', at=self.c.position())
        return dict(verb='goto', ok=True, verified=True, at=p)

    def request(self, verb, mid, deadline=None, verify=20.0):
        what = {'start': 0, 'success': 1, 'giveup': 2}[verb]; deadline = deadline or self.c.clock() + 60; mid = parse_id(mid)
        fail = lambda why, **kw: dict(verb=verb, ok=False, kind='failed', why=why, **kw)
        if mid >= 1_000_000_000: return fail('the mod command carries ids below 1e9 only (puppet.cargo order N + k*1e9)')
        cur = [self.c.size()]
        if not self.ask('puppet.cargo', 'order', mid + what * 1_000_000_000): return fail('puppet.cargo still pending: the mod is not ticking')
        rx = re.compile(r'ORDER test(?:: request (\d) id ([0-9a-f]+) (accepted|refused)| unavailable: (.*))')
        def got():
            ls, cur[0] = self.c.read_from(cur[0])
            for l in ls:
                m = rx.match(l)
                if m and (m[4] is not None or int(m[2], 16) == mid and int(m[1]) == what + 1): return l
        line = self.until(got, deadline)
        if line is None: return fail('timeout: no ORDER test line (the mod needs puppet_probe and the cargo commands)')
        if not line.endswith(' accepted'): return fail(line[:200])
        want = {'start': ('Progress',), 'success': ('Success', 'CompleteAutomation'), 'giveup': ('Failed', 'Cancel', 'Returned')}[verb]; seen = []
        def state():
            rows = self.read_orders(True)
            row = next((r for r in rows or [] if r['id_dec'] == mid), None); seen[:] = [rows is not None, row]
            # A completed main order falls back to state Available with result (mask) 4 and no instance (order 2 in three copies).
            done = verb == 'success' and row and row.get('mask') == 4 and not row['instance']
            return row if row and (row['state'] in want or verb == 'start' and row['instance'] or done) else None
        row = self.until(state, min(deadline, self.c.clock() + verify), 2.0)
        if row: return dict(verb=verb, ok=True, accepted=True, verified=True, order=row)
        if not (seen and seen[0] and seen[1]): return dict(verb=verb, ok=True, accepted=True, verified=None, note='accepted; the order state could not be read back')
        return fail(f'accepted, but the state read is {seen[1]["state"]} (wanted {"/".join(want)})', accepted=True, verified=False, order=seen[1])

    def interact(self, ms=2000, deadline=None):
        before = self.c.last_ui(); r = self.run_pad([f'key F {int(ms)}', 'wait 500'], deadline or self.c.clock() + 30)
        after, _ = self.ui_now()
        res = dict(verb='interact', ok=r['ok'], ui_before=before, ui_after=after, ui_changed=before != after)
        if not r['ok']: res.update(kind='failed', why=r['why'])
        return res

    def wait(self, seconds, deadline=None):
        end = min(self.c.clock() + float(seconds), deadline or 1e18); self.until(lambda: self.c.clock() >= end, end)
        return dict(verb='wait', ok=True)

    def flush_records(self):
        for l in self.o.take_records(): self.emit(dict(ev='crash_record', line=l))

    def watch(self, seconds, deadline=None):
        t0 = self.c.clock(); end = min(t0 + float(seconds), deadline or 1e18)
        cur = self.c.size(); last_ui = self.c.last_ui(); pos0 = self.c.position(); missions = None; mission_at = -1e18
        self.emit(dict(ev='watch_start', ui=last_ui, pos=pos0, seconds=seconds))
        while self.c.clock() < end:
            lines, cur = self.c.read_from(cur)
            for l in lines:
                if l.startswith('UI state:'):
                    if l != last_ui: self.emit(dict(ev='ui', state=l, kind=classify(l)[0])); last_ui = l
                elif WATCHED.match(l): self.emit(dict(ev=l.split(None, 1)[0].lower(), line=l[:400]))
                elif WORLD.match(l): self.emit(dict(ev='world', line=l[:300]))
            p = self.c.position()
            if p and pos0 and sum((a - b) ** 2 for a, b in zip(p[:2], pos0[:2])) ** .5 > 100: self.emit(dict(ev='world', change='moved', **{'from': pos0, 'to': p})); pos0 = p
            elif p and not pos0: pos0 = p
            if self.c.clock() - mission_at >= self.mission_every:
                mission_at = self.c.clock(); rows = self.read_orders(True)
                if rows is not None:
                    now = {r['id_dec']: r for r in rows}
                    for k, r in now.items():
                        was = (missions or {}).get(k)
                        if missions is not None and (was and (was['state'], was['instance']) != (r['state'], r['instance']) or not was and r['state'] not in ('Available', 'NotAvailable')):
                            self.emit(dict(ev='mission', id=r['id'], number=r['number'], category=r['category'], to=r['state'], was=was and was['state'], under_way=r['under_way']))
                    missions = now
            try: self.nap()
            except Fault as f:
                self.flush_records()
                self.emit(dict(ev='exit' if f.report['kind'] == 'exit' else 'fault', **{k: v for k, v in f.report.items() if k != 'last_log'}))
                raise
            self.flush_records()
        self.emit(dict(ev='watch_end', events=self.count))
        return dict(verb='watch', ok=True, events=self.count, seconds=round(self.c.clock() - t0, 1))

    # -- one verb with the oracle, a deadline and the evidence of a failure
    def execute(self, verb, args, timeout=None, name=None):
        """Run one verb: a dict with ok and, when it failed, kind (failed, fault, stuck, usage), why or fault, evidence."""
        args = [str(a) for a in args]; name = name or verb; t0 = self.c.clock()
        try:
            self.check()
            num = lambda i, d=None: float(args[i]) if len(args) > i else d
            need = dict(goto=120, orders=90, interact=30).get(verb, 60)
            if verb in ('skip', 'watch', 'wait'): need = (num(0, 600.0 if verb == 'skip' else 0) or 0) + (10 if verb == 'wait' else 30)
            deadline = t0 + float(timeout or need)
            if verb == 'skip': r = self.skip(num(0, 600.0), deadline)
            elif verb == 'orders': r = self.orders('--all' in args)
            elif verb == 'goto':
                heading = 0.0; rest = list(args)
                if '--heading' in rest: i = rest.index('--heading'); heading = float(rest[i + 1]); del rest[i:i + 2]
                nums = [a for a in rest if not a.startswith('--')]
                if len(nums) != 3: return dict(verb=verb, ok=False, kind='usage', why='usage: goto X Y Z [--exact] [--heading H]')
                r = self.goto(*map(float, nums), exact='--exact' in rest, heading=heading, deadline=deadline)
            elif verb in ('start', 'success', 'giveup'):
                if not args: return dict(verb=verb, ok=False, kind='usage', why=f'usage: {verb} ID')
                r = self.request(verb, args[0], deadline)
            elif verb == 'interact': r = self.interact(num(0, 2000), deadline)
            elif verb in ('watch', 'wait'):
                if not args: return dict(verb=verb, ok=False, kind='usage', why=f'usage: {verb} SECONDS')
                r = self.watch(num(0), deadline) if verb == 'watch' else self.wait(num(0), deadline)
            else: return dict(verb=verb, ok=False, kind='usage', why=f'unknown verb {verb!r}')
            if r['ok'] and verb in ('watch', 'wait'):   # a last full look: process, dialog
                f = self.o.check(force=True)
                if f: raise Fault(f)
        except Fault as f: r = dict(verb=verb, ok=False, kind='fault', fault=f.report)
        except (ValueError, IndexError) as e: return dict(verb=verb, ok=False, kind='usage', why=f'bad arguments: {e}')
        r['seconds'] = round(self.c.clock() - t0, 1)
        if not r['ok']: self.evidence(name, r)
        return r

    def step(self, steps, timeout=None):
        results = []; failed = None
        for i, s in enumerate(steps):
            if isinstance(s, str): words = shlex.split(s); verb, args, to = words[0], words[1:], None
            else: verb, args, to = s['verb'], s.get('args', []), s.get('timeout')
            r = self.execute(verb, args, to or timeout, name=f'step-{i:02d}-{verb}'); r['index'] = i; results.append(r)
            self.emit(dict(ev='step', index=i, verb=verb, ok=r['ok'], kind=r.get('kind'), seconds=r.get('seconds')))
            if not r['ok']: failed = i; break
        last = results[-1] if results else {}
        out = dict(verb='step', ok=failed is None, kind=None if failed is None else last.get('kind', 'failed'), failed_at=failed, ran=len(results), of=len(steps), steps=results)
        if failed is not None and last.get('fault'): out['fault'] = last['fault']
        return out


def load_rules(path):
    """User rules for UI states the built-ins do not know: [{"match": REGEX, "pad": [LINES]}] (an empty pad: wait there)."""
    rules = json.loads(Path(path).read_text())
    for r in rules: re.compile(r['match']); assert isinstance(r.get('pad', []), list)
    return rules


def exit_code(r):
    return 0 if r['ok'] else {'fault': 3, 'stuck': 4, 'usage': 2}.get(r.get('kind'), 1)


def main(argv=None, runner=None, native=None, out=None, sleep=time.sleep):
    ap = argparse.ArgumentParser(prog='storydrive.py', description=__doc__.split('\n')[0])
    ap.add_argument('slot', type=int); ap.add_argument('tag'); ap.add_argument('verb'); ap.add_argument('args', nargs='*')
    ap.add_argument('--timeout', type=float); ap.add_argument('--rules'); ap.add_argument('--ev'); ap.add_argument('--lab', default=str(LAB_ROOT))
    ap.add_argument('--poll', type=float, default=1.0)
    ns = ap.parse_intermixed_args(argv); out = out or sys.stdout; ev = ns.ev
    if not ev: sys.path.insert(0, str(KIT)); import kitenv; ev = kitenv.N + '-live'
    c = Copy(ns.slot, ns.tag, ev, ns.lab, runner=runner, native=native, sleep=sleep, poll=ns.poll)
    rules = ns.rules or os.environ.get('DS_STORY_RULES')
    d = Driver(c, rules=load_rules(rules) if rules else [], out=out)
    r = d.step(json.loads(Path(ns.args[0]).read_text()), ns.timeout) if ns.verb == 'step' and ns.args else d.execute(ns.verb, ns.args, ns.timeout)
    print(json.dumps(r, ensure_ascii=False, default=str), file=out, flush=True)
    return exit_code(r)


if __name__ == '__main__':
    sys.exit(main())
