"""Shared runner of the one-copy probes (probe_*.py; `dskit probe NAME TAG`). Not a regression: a probe tries what has
never run in a game, one command at a time, and writes down what the mod logged.

A probe is a list of steps. The runner puts the save baseline in s0, adds the probe's config keys to s0's mod.json,
launches s0, waits for `AUTO in game`, and before every step taps C twice (an idle porter sits down). A step sends lab
commands through `ds.py 0 TAG cmd FILE VERB..` (or pad scripts), each read from the mod log from the offset taken right
before it. Every command becomes one record of the report `<evidence>/probe-TAG-NAME.json`:
  step, what, command, lines (the matching log lines, verbatim), verdict, native, faults (records of this run's crash log)
Verdicts: `ok` (the expected line), `unexpected` (a line that says otherwise), `no line` (nothing within the wait);
`skipped` when a step's precondition was not met and nothing was sent; `dry` in a dry run.
The run stops at the first fault record, STALL line, dead game, or native call that did not answer `ok`; a read-only
step that reads something unexpected is recorded and the run goes on unless the step says the rest depends on it. The
copy is always stopped by identity, mod.json restored, saves compared, slots verified, s0 put back on ep1.

Options: --list (the steps), --steps a,b,c (only these, in the probe's order), --dry (print every ds.py invocation
and the config JSON; nothing is launched, read or written). The run's tag for ds.py is TAG-NAME.

Warm probes (README "Warm probes"): --keep makes the cold run above but leaves s0 running at its end (alive, no fault
record) as a warm probe session: the live lock goes to warm.py's holder (dskit's own lock, DSKIT_LIVE_FD, or one this
process takes), and `dskit warm down` (or --idle MINUTES, default 30, with no probe) makes the ending once. --warm
attaches to the warm session's s0 (a probe session, or a group session's s0 when its config fits): no savebase, config
or launch, no stop or ending; the session's use lock while it runs (BUSY = exit 3). A probe that needs another
baseline or config than the warm game, or has no warm mode (Probe(..., warm=True) says it has), is refused (exit 2).
Before the steps: the game out of any menu (Esc), then the reset hook: Probe(reset=[LINE, ..]) or a function, replaced
by --reset 'LINE;LINE' or PROBE_RESET (`none`: no reset). A LINE is a lab line (lab_line: `VERB ARG..` to
puppet.cargo, `FILE.VERB ARG..`, `ride goto X Y Z`, `pad A|B`, `sleep S`, `shot NAME`). At the end: alive and no new
fault record, else the session is marked broken (dskit warm down ends it). Pictures are named LAUNCH-TAG-NAME-PIC.png."""
import json, math, os, re, shlex, signal, subprocess, sys, time
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))   # dsconfig: beside the kit
import dsconfig  # noqa: E402

LAB = dsconfig.COPIES
PY = list(dsconfig.WINPY)
PLAY = dict(partner='own', partner_gear=True, partner_marker=True)   # start2.sh's play setup
LAKE_KNOT_TERMINAL = ('1054.34', '411.51', '143.63', '180')          # kit README: puppet.ride place
OUTDOORS = ('1145', '295', '165')                                    # the regressions' open ground by Lake Knot (goto)
FLOAT = r'-?\d+(?:\.\d+)?(?:e[-+]?\d+)?'
XYZ = rf'({FLOAT}),({FLOAT}),({FLOAT})'


class Stop(Exception):
    """The run ends here; the copy is still stopped cleanly."""


class Refused(Exception):
    """The run cannot be made as asked (warm: another baseline or config, no warm session): exit 2, nothing changed."""


class Busy(Exception):
    """Someone holds what the run needs (the live lock, the warm session's use lock): exit 3, nothing waits."""


RESET_CAPTURE = r'^[A-Z][A-Z0-9]{2,}\w* '   # a reset line's record: any lab prefix (SPAWNREG, RIDE, MRESET ..)
MODES = ('cold', 'keep', 'warm')


class Probe:
    def __init__(self, name, doc, steps, baseline, config, reset=None, warm=False):
        """steps: [(name, kind, summary, function)], kind 'read-only' | 'input' | 'native'. baseline: savebase arguments for
        s0 (a name, or words: 'full --only autosave6,manualsave0', showcase_keep.baseline). config: extra mod.json
        keys, or a function of the selected step names returning them; a key whose value is None is taken out of s0's
        mod.json for the run (group play: no peer, role, partner ...). warm: the steps can run on a game an earlier
        probe used (--warm); reset: what puts such a game back first (lab lines, or a function of the probe)."""
        self.name, self.doc, self.steps, self.baseline, self.config = name, doc, steps, baseline, config
        self.reset, self.warm_ok = reset, warm
        self.mode, self.reset_arg, self.idle = 'cold', None, None
        self.game_tag = None; self.fault_base = 0; self.live_fd = None; self.own_fd = False; self.handed_over = False
        self.dry = False; self.report = {}; self.step = None; self.procs = []; self.stops = []; self.launched_at = 0; self.end = 0

    # ---- command line ----
    def main(self, argv=None):
        argv = list(sys.argv[1:] if argv is None else argv)
        names = [s[0] for s in self.steps]
        if '--list' in argv:
            print(f'probe {self.name}: baseline {self.baseline}')
            for n, kind, summary, _ in self.steps: print(f'  {n:<14} {kind:<9} {summary}')
            return 0
        self.dry = '--dry' in argv; argv = [a for a in argv if a != '--dry']
        warm_, keep = '--warm' in argv or os.environ.get('DSKIT_WARM') == '1', '--keep' in argv
        argv = [a for a in argv if a not in ('--warm', '--keep')]
        if warm_ and keep: sys.exit(f'probe {self.name}: --warm attaches to a kept game, --keep starts one: not both')
        self.mode = 'warm' if warm_ else 'keep' if keep else 'cold'
        for option in ('--reset', '--idle'):
            if option in argv:
                i = argv.index(option)
                if i + 1 >= len(argv): sys.exit(f'probe {self.name}: {option} takes a value')
                setattr(self, 'reset_arg' if option == '--reset' else 'idle', argv[i + 1]); del argv[i:i + 2]
        if self.idle is not None and (self.mode != 'keep' or not re.fullmatch(r'\d+(\.\d+)?', self.idle)):
            sys.exit(f'probe {self.name}: --idle MINUTES goes with --keep')
        selected = names
        if '--steps' in argv:
            i = argv.index('--steps'); want = argv[i + 1].split(','); del argv[i:i + 2]
            unknown = [w for w in want if w not in names]
            if unknown: sys.exit(f'probe {self.name}: unknown step(s) {unknown}; --list shows them')
            selected = [n for n in names if n in want]
        if len(argv) != 1 or argv[0].startswith('-'):
            sys.exit(f"usage: probe_{self.name}.py TAG [--steps a,b,c] [--dry] [--keep [--idle MIN] | --warm] [--reset 'LINE;..'] | --list")
        self.tag = argv[0]; self.run_tag = f'{self.tag}-{self.name}'; self.selected = selected
        try:
            return self.run()
        except Refused as e:
            print(f'dskit: probe {self.name}: {e}', file=sys.stderr); return 2
        except Busy as e:
            print(f'dskit: BUSY: {e}', file=sys.stderr); return 3

    # ---- the kit's helpers ----
    def ds(self, *a, timeout=600):
        if self.dry:
            print('  $ python3 -B ds.py 0 ' + ' '.join(shlex.quote(str(x)) for x in (self.game_tag or self.run_tag, *a))); return ''
        r = subprocess.run(['python3', '-B', str(self.TOOLS / 'ds.py'), '0', self.game_tag or self.run_tag, *map(str, a)], capture_output=True, text=True, timeout=timeout, cwd=self.DS,
                           env=dict(os.environ, DS_BACKGROUND_FPS='0', DS_EXTRA_ENV='COOP_CRASH_RECORD=2'))
        return (r.stdout + r.stderr).strip()
    def log(self): return self.ds('log', '100000')
    def mark(self): return len(self.log())
    def alive(self): return self.dry or self.ds('alive') == 'True'
    def sleep(self, secs):
        if self.dry: print(f'  (wait {secs:g} s)')
        else: time.sleep(secs)
    def pid(self): return json.loads((self.EV / f'run-{self.game_tag or self.run_tag}.json').read_text())['pid']
    def win(self, p): return subprocess.check_output(['wslpath', '-w', str(p)], text=True).strip()
    def crash_log(self):
        """The game's crash log: the one its run file names (crash-PID-CREATED.log), else (a cold run) the log of the
        newest launch in s0 since this one began (crashlog.launches: run files, never a scan of the crash-log folder)."""
        try:
            r = json.loads((self.EV / f'run-{self.game_tag or self.run_tag}.json').read_text())
            exact = LAB / 's0/redirect-data' / f"crash-{r['pid']}-{int(r['created']):016x}.log"
            if exact.exists(): return exact
        except (OSError, ValueError, KeyError, TypeError): pass
        if self.mode == 'warm': return None
        if not self.launched_at: return None
        logs = [log for _, _, log in __import__('crashlog').launches(self.EV, 0, self.launched_at - 5) if log.exists()]
        return logs[-1] if logs else None
    def fault_count(self):
        """CRASH/HANG records in the game's crash log so far (0 when it has none)."""
        log = self.crash_log()
        self.report['crash_log'] = log.name if log else None
        return len(re.findall(r'^(CRASH|HANG)\b', log.read_bytes().decode('utf-16-le', 'replace'), re.M)) if log else 0
    def faults(self):
        """Fault and hang records this run added to the game's crash log (a warm run: since it attached)."""
        if self.dry: return 0
        return self.fault_count() - self.fault_base
    def flush(self):
        if not self.dry: tmp = self.out.with_suffix('.tmp'); tmp.write_text(json.dumps(self.report, indent=1)); tmp.replace(self.out)

    # ---- records ----
    def record(self, what, command, lines, verdict, kind='read-only', stop=None, **extra):
        """One record. stop: None = the rule of the kind (native: anything but ok ends the run; otherwise go on);
        True = anything but ok ends the run; 'unexpected' = only that verdict does; False = never for the verdict."""
        rec = {'step': self.step, 'what': what, 'command': command, 'lines': lines, 'verdict': 'dry' if self.dry else verdict,
               'native': kind == 'native', 'faults': self.faults(), **extra}
        self.report['steps'].append(rec); self.flush()
        print(f"[{self.step}] {what}: {rec['verdict']}" + (f" ({len(lines)} line(s), faults {rec['faults']})" if not self.dry else ''), flush=True)
        if self.dry: return rec
        if rec['faults'] > 0: raise Stop(f"{rec['faults']} fault record(s) after: {what}")
        if any(l.startswith('STALL ') for l in lines): raise Stop(f'the mod reported a stall after: {what}')
        ends = verdict == 'unexpected' if stop == 'unexpected' else ((kind == 'native') if stop is None else stop) and verdict not in ('ok', 'skipped')
        if ends: raise Stop(f'{verdict} after: {what}')
        return rec
    def skip(self, what, why): return self.record(what, None, [], 'skipped', why=why)
    def _wait(self, offset, expect, bad, secs, settle):
        """The log text after offset once expect or bad is in it (or secs passed), read once more after settle."""
        end = time.time() + secs; rx = re.compile(expect, re.M) if expect else None; rb = re.compile(bad, re.M) if bad else None
        while True:
            new = self.log()[offset:]
            if (rx and rx.search(new)) or (rb and rb.search(new)) or 'STALL the game thread' in new or time.time() >= end: break
            if not self.alive(): self.end = offset + len(new); return new, False
            time.sleep(.5)
        time.sleep(settle); new = self.log()[offset:]; self.end = offset + len(new)
        return new, True
    def _judge(self, new, expect, bad, capture):
        lines = [l for l in new.splitlines() if re.search(capture, l) or l.startswith('STALL ')]
        verdict = 'unexpected' if (bad and re.search(bad, new, re.M)) else 'ok' if (expect and re.search(expect, new, re.M)) else 'no line'
        return lines, verdict
    def command(self, what, file, verb, expect, bad=None, capture=None, secs=15, kind='read-only', stop=None, settle=1.0, judge=None, **extra):
        """Send one lab command (ds.py cmd FILE VERB..) and record what the mod logged for it. Returns (record, text)."""
        verb = [str(v) for v in verb]; text = f"cmd {file} {' '.join(verb)}"; capture = capture or expect
        if self.dry: self.ds('cmd', file, *verb); return self.record(what, text, [], 'dry', kind, stop, **extra), ''
        offset = self.mark(); sent = self.ds('cmd', file, *verb)
        if 'still pending' in sent:   # ds.py: the earlier command file was never taken
            return self.record(what, text, [], 'no line', kind, True, note=sent[-200:], **extra), ''
        new, up = self._wait(offset, expect, bad, secs, settle)
        lines, verdict = self._judge(new, expect, bad, capture)
        if judge and verdict == 'ok': verdict = judge(new)
        rec = self.record(what, text, lines, verdict, kind, stop, **extra)
        if not up: raise Stop(f'the game exited after: {what}')
        return rec, new
    def pad(self, what, *lines, expect=None, bad=None, capture=r'^PAD ', wait=True, stop=None):
        """Run a pad script (ds.py pad LINE..) to its end and record the PAD lines. wait=False returns right after sending."""
        text = 'pad ' + ' | '.join(lines)
        if self.dry: self.ds('pad', *lines); return self.record(what, text, [], 'dry', 'input', stop), ''
        offset = self.mark(); sent = self.ds('pad', *lines)
        if 'still pending' in sent: return self.record(what, text, [], 'no line', 'input', True, note=sent[-200:]), ''
        if not wait: self.end = offset; return None, ''
        new, up = self._wait(offset, r'PAD script (finished|FAILED|refused)', None, pad_ms(lines) / 1000 + 20, .3)
        got, verdict = self._judge(new, expect or r'PAD script finished', bad or (None if expect else r'PAD script (FAILED|refused)'), capture)
        rec = self.record(what, text, got, verdict, 'input', stop)
        if not up: raise Stop(f'the game exited after: {what}')
        return rec, new
    def observe(self, what, secs, capture, until=None, bad=None, offset=None, kind='read-only', stop=None, quiet=False, idle_ok=False, **extra):
        """Record the log lines that appear without a command: from offset (default: the end of the last read) for secs,
        or until a line matches. quiet: `ok` means that no captured line appeared at all; idle_ok: no line is `ok` too."""
        if self.dry: print(f'  (read the mod log for up to {secs:g} s' + (f', until /{until}/)' if until else ')')); return self.record(what, None, [], 'dry', kind, stop, **extra), ''
        offset = self.end if offset is None else offset
        new, up = self._wait(offset, until, bad, secs, .5)
        lines = [l for l in new.splitlines() if re.search(capture, l) or l.startswith('STALL ')]
        kept = [l for i, l in enumerate(lines) if i == 0 or l != lines[i - 1]]
        if quiet: verdict = 'unexpected' if lines else 'ok'
        elif bad and re.search(bad, new, re.M): verdict = 'unexpected'
        elif until: verdict = 'ok' if re.search(until, new, re.M) else 'no line'
        else: verdict = 'ok' if lines or idle_ok else 'no line'
        rec = self.record(what, None, kept, verdict, kind, stop, **dict(extra, **({'repeats_dropped': len(lines) - len(kept)} if len(lines) != len(kept) else {})))
        if not up: raise Stop(f'the game exited during: {what}')
        return rec, new
    def from_start(self, what, capture, expect=None, bad=None, stop=None):
        """Lines the mod logged since the launch (arming lines), without a command."""
        if self.dry: print('  (read the mod log from its start)'); return self.record(what, None, [], 'dry', 'read-only', stop), ''
        new = self.log(); self.end = len(new)
        lines, verdict = self._judge(new, expect or capture, bad, capture)
        return self.record(what, None, lines, verdict, 'read-only', stop), new
    def shot(self, name):
        if self.mode == 'warm': name = f'{self.run_tag}-{name}'   # ds.py names it after the game: LAUNCH-TAG-NAME-PIC.png
        out = self.ds('shot', name, timeout=90)
        if not self.dry: self.report.setdefault('shots', []).append(f'{self.game_tag or self.run_tag}-{name}.png')
        return out
    def reader(self, script, *args):
        """A read-only kit reader on the running copy (actors.py, missions.py): its text."""
        if self.dry: print(f'  $ python.exe -I {script} <pid of s0> ' + ' '.join(args)); return ''
        return subprocess.run(PY + [self.win(self.TOOLS / script), str(self.pid()), *args], capture_output=True, text=True, errors='replace', timeout=90).stdout

    # ---- common moves ----
    def awake(self):
        """`tap C` twice: an idle porter sits down and sleeps after a few minutes (kit README)."""
        self.pad('keep the porter up (tap C twice)', 'tap C', 'wait 700', 'tap C', 'wait 700', stop=False)
    def lab_line(self, words, capture, secs=12, settle=3.0, what=None, stop=False):
        """One lab line (probe_labcmd's LABCMD syntax, also the reset hook's): `shot NAME`, `sleep S`, `pad A|B` (pad lines),
        `ride VERB X Y Z [H]` (puppet.ride on, then the verb), `FILE.VERB ARG..`, else `VERB ARG..` to puppet.cargo."""
        words = [str(w) for w in words]
        if not words: return None
        what = what or ' '.join(words)
        if words[0] == 'shot': return self.shot(words[1] if len(words) > 1 else 'shot')
        if words[0] == 'sleep': return self.sleep(float(words[1]))
        if words[0] == 'pad': return self.pad(what, *' '.join(words[1:]).split('|'), stop=stop)
        if words[0] == 'ride' and len(words) > 2: return self.ride(words[1], *words[2:])
        file, verb = (words[0], words[1:]) if '.' in words[0] else ('puppet.cargo', words)
        return self.command(what, file, verb, capture, capture=capture, secs=secs, kind='native', stop=stop, settle=settle)
    def ride(self, verb, *at, wait=8):
        """puppet.ride on, then place (exact) or goto (snapped to the terrain) as the kit README has them."""
        self.command('puppet.ride on', 'puppet.ride', ['on'], r'RIDE command on', bad=r'RIDE ignored', stop=True); self.sleep(3)
        for last in (False, True):   # a slow PC refuses the first goto while the world still settles: once more after 10 s
            rec, _ = self.command(f'puppet.ride {verb} ' + ' '.join(map(str, at)), 'puppet.ride', [verb, *at], rf'RIDE {verb} done', bad=rf'RIDE {verb} (refused|unavailable)', capture=r'^RIDE ', secs=30, stop=last)
            if last or self.dry or rec.get('verdict') == 'ok': break
            self.sleep(10)
        self.sleep(wait); return rec
    def partner(self, name, *args, role='client', seconds=900):
        """Start the stand-in partner (coop-partner.exe of the mod checkout under test) on slot 1; False when it is not built
        or did not connect. Stopped with its stop file at the end of the run."""
        exe = Path(os.environ.get('PARTNER_EXE', str(Path(self.W) / 'mod/build/coop-partner.exe')))
        stop = self.EV / f'partner-{self.run_tag}-{name}.stop'; out = self.EV / f'partner-{self.run_tag}-{name}.log'
        line = [str(exe), '--slot', '1', '--peer-slot', '0', '--role', role, '--session', '<session of s0 mod.json>', '--seconds', str(seconds), '--stop', '<evidence>/' + stop.name, *map(str, args)]
        text = ' '.join(line)
        if self.dry: print('  $ ' + text + f'   > <evidence>/{out.name}'); self.record(f'stand-in partner {name}', text, [], 'dry'); return True
        if not exe.is_file(): self.record(f'stand-in partner {name}', text, [], 'skipped', why=f'{exe} is not built (make all)'); return False
        stop.unlink(missing_ok=True); line[8] = str(json.loads(self.M.read_text())['session']); line[12] = self.win(stop)
        self.procs.append(subprocess.Popen(line, stdout=out.open('w'), stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, cwd='/mnt/c', start_new_session=True)); self.stops.append(stop)
        end = time.time() + 60
        while time.time() < end and 'HANDSHAKE' not in out.read_text(errors='replace'): time.sleep(.5)
        said = [l for l in out.read_text(errors='replace').splitlines() if not l.startswith('STATUS')]
        return self.record(f'stand-in partner {name}', ' '.join(line), said[:12], 'ok' if any('HANDSHAKE' in l for l in said) else 'no line', stop=True, source=out.name)['verdict'] == 'ok'
    def partner_stop(self):
        for s in self.stops: s.write_text('stop\n')
        for p in self.procs:
            try: p.wait(timeout=15)
            except Exception: p.terminate()
        self.procs, self.stops = [], []

    # ---- the run ----
    def run_steps(self):
        for name, kind, summary, function in self.steps:
            if name not in self.selected: continue
            self.step = name; print(f'--- {name} ({kind}): {summary}', flush=True)
            if name != self.steps[0][0] or kind != 'read-only': self.awake()
            function(self)
            if not self.alive(): raise Stop(f'the game is not running after step {name}')

    def run(self):
        extra = self.config(self.selected) if callable(self.config) else dict(self.config)
        import kitenv
        self.N = kitenv.N; self.DS = kitenv.DS; self.TOOLS = Path(kitenv.TOOLS); self.W = kitenv.W; self.EV = Path(self.N + '-live')
        self.M = LAB / 's0/redirect-data/mod/mod.json'; self.out = self.EV / f'probe-{self.tag}-{self.name}.json'
        self.report = {'probe': self.name, 'tag': self.tag, 'run_tag': self.run_tag, 'mod': self.W, 'baseline': self.baseline, 'config_added': extra,
                       'selected': self.selected, 'mode': self.mode, 'build': build_record(), 'steps': []}
        if self.mode == 'warm': return self.run_warm(extra)
        self.game_tag = self.run_tag
        t0 = time.time(); original = None; launched = False; stopped = None
        if not self.dry and (self.EV / f'run-{self.run_tag}.json').exists(): sys.exit(f"probe {self.name}: tag '{self.tag}' was used before in this evidence folder: pick a new tag")
        if self.mode == 'keep' and not self.dry: self.take_live_lock()   # refused or BUSY before anything changes
        signal.signal(signal.SIGTERM, lambda *a: (_ for _ in ()).throw(KeyboardInterrupt('SIGTERM')))
        try:
            if self.dry:
                print(f'probe {self.name} (dry run: nothing is launched, read or written)\nreport: <evidence>/probe-{self.tag}-{self.name}.json   run tag: {self.run_tag}')
                print('environment of every ds.py call: DS_BACKGROUND_FPS=0 DS_EXTRA_ENV=COOP_CRASH_RECORD=2, cwd tools/dskit')
                if self.mode == 'keep': print('--keep: no warm session may be up; the live lock (dskit\'s, DSKIT_LIVE_FD) is handed to warm.py\'s holder at the end')
                print(f'  $ python3 savebase.py s0 {self.baseline}')
                c = json.loads(self.M.read_text()) if self.M.is_file() else {'<s0 clean mod.json>': '...'}; c = configured(c, extra)
                print(f'config keys added to s0 mod.json: {json.dumps(extra)}\ns0 mod.json for the run: {json.dumps(c)}')
            else:
                self.EV.mkdir(parents=True, exist_ok=True)
                subprocess.run(['python3', str(self.TOOLS / 'savebase.py'), 's0', *str(self.baseline).split()], check=True, capture_output=True)
                original = self.M.read_text(); c = configured(json.loads(original), extra)
                text = json.dumps(c)
                if not all(32 <= ord(ch) < 127 for ch in text): raise Stop('config strings must be printable ASCII')
                self.report['config'] = c; tmp = self.M.with_suffix('.tmp'); tmp.write_text(text); tmp.replace(self.M)
            self.launched_at = time.time(); launched = True
            self.report['launch'] = self.ds('launch')[-120:]
            got = self.ds('wait', 'AUTO in game', '240')
            self.report['in_world'] = self.dry or 'AUTO in game' in (got or '')
            if not self.report['in_world']: raise Stop('s0 did not reach the world (no AUTO in game line in 240 s)')
            self.sleep(8)
            self.run_steps()
        except Stop as e: stopped = str(e)
        except subprocess.TimeoutExpired as e: stopped = f'a kit tool timed out: {e.cmd[:6]}'
        except KeyboardInterrupt as e: stopped = f'interrupted ({e})'
        except Exception as e: stopped = f'probe error: {e!r}'
        finally:
            self.step = 'end'; self.report['stopped'] = stopped
            if self.dry:
                if stopped: print('DRY RUN FAILED:', stopped); return 1
                if self.mode == 'keep':
                    print(f'--- end (--keep): the game alive and no CRASH/HANG record -> it stays up as warm probe session {self.tag} '
                          f'($DSKIT_STATE/warm/session.json, kind probe; idle down after {self.idle or 30} min); '
                          'mod.json, the save compare, the verifies and ep1 wait for dskit warm down. Otherwise the ending below.')
                print('--- end: stop and checks'); self.ds('stop')
                print('  (restore s0 mod.json; count CRASH/HANG records of this launch\'s crash log)')
                print('  $ python3 -B snapshot_saves.py --compare <notes>-save-before.json --settle-seconds ${DSKIT_SETTLE:-0}')
                for s in (0, 1): print(f'  $ python3 -B prepare_instances.py --verify {LAB}/s{s} --peer-instance {LAB}/s{1 - s}')
                print('  $ python3 savebase.py s0 ep1')
                print(f"steps: {', '.join(self.selected)}; records: {len(self.report['steps'])}")
                return 0
            ok = stopped is None
            try: self.partner_stop()
            except Exception as e: self.report['partner_stop_error'] = repr(e)
            if self.mode == 'keep' and launched:
                why = 'interrupted: the game is not kept' if (stopped or '').startswith('interrupted') else self.keep_refusal()
                if why is None:
                    try:
                        return self.keep_game(extra, original, stopped, t0)
                    except Exception as e:
                        if self.handed_over: raise   # the holder has the game now: never stop it here
                        why = f'the hand-over to the warm holder failed: {e!r}'[:300]
                self.report['kept'] = False; self.report['not_kept'] = why
                print(f'--keep: the game is not kept ({why}): the standard ending', flush=True)
            if launched: self.report['stop'] = self.ds('stop')[-120:]
            if original is not None: tmp = self.M.with_suffix('.tmp'); tmp.write_text(original); tmp.replace(self.M)
            faults = __import__('crashlog').run_faults(self.EV, 0, self.launched_at - 5) if launched else -1   # this probe's launch only (crashlog.py)
            self.report['fault_records'] = faults; ok = ok and faults == 0
            saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', self.N + '-save-before.json', '--settle-seconds', os.environ.get('DSKIT_SETTLE', '0')], capture_output=True, text=True, cwd=self.DS)
            self.report['saves_unchanged'] = '"changes": []' in saves.stdout and saves.returncode == 0   # a warning, not part of ok
            if not self.report['saves_unchanged']: self.report.setdefault('warnings', []).append('the real saves changed or could not be compared (not a failure)')
            for s in (0, 1):
                v = subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(LAB / f's{s}'), '--peer-instance', str(LAB / f's{1 - s}')], capture_output=True, cwd=self.DS)
                self.report[f'verify_s{s}'] = v.returncode == 0; ok = ok and v.returncode == 0
            back = subprocess.run(['python3', str(self.TOOLS / 'savebase.py'), 's0', 'ep1'], capture_output=True, text=True)
            self.report['savebase_restored'] = (back.stdout + back.stderr).strip()[-200:]
            self.release_live_lock()
            self.finish(ok, t0, ('fault_records', 'saves_unchanged', 'verify_s0', 'verify_s1'))
        return 0 if ok else 1

    def finish(self, ok, t0, keys):
        verdicts = [r['verdict'] for r in self.report['steps']]
        self.report['verdicts'] = {v: verdicts.count(v) for v in sorted(set(verdicts))}
        self.report['complete'] = ok; self.report['seconds'] = round(time.time() - t0); self.flush()
        print(json.dumps({k: self.report.get(k) for k in ('probe', 'tag', 'mode', 'stopped', 'verdicts', *keys, 'complete', 'seconds')}, indent=1))
        print('report:', self.out)

    # ---- warm probes: --keep leaves the game up, --warm attaches to it ----
    def places(self):
        import warm
        return warm, warm.Places(warm.state_dir())

    def take_live_lock(self):
        """--keep: the live lock the holder will keep. dskit's own (DSKIT_LIVE_FD, its open lock), else
        taken here (BUSY = exit 3). Refused while any warm session is up (a second game would need the same copy)."""
        warm, places = self.places()
        if places.session.exists():
            s = warm.load(places.session)
            if s.get('status') != 'down':
                raise Refused(f"a warm session is {s.get('status')} ({s.get('tag')}, {warm.kind(s)}, owner {s.get('owner')}): "
                              f"dskit probe {self.name} TAG --warm runs on it; dskit warm down ends it")
        fd = os.environ.get('DSKIT_LIVE_FD')
        if fd:
            try: same = os.fstat(int(fd)).st_ino == os.stat(places.live_lock).st_ino
            except (OSError, ValueError): same = False
            if not same: raise Refused(f'DSKIT_LIVE_FD={fd} is not an open live lock ({places.live_lock}): run it through dskit')
            self.live_fd, self.own_fd = int(fd), False
            return
        try: self.live_fd = warm.lock(places.live_lock, places.live_holder)
        except warm.Busy as e: raise Busy(str(e))
        self.own_fd = True
        places.live_holder.write_text(f"{warm.session_id()} probe {self.name} {self.tag} --keep (since {warm.stamp(time.time())})\n")

    def release_live_lock(self):
        if self.live_fd is not None and self.own_fd:
            try: self.places()[1].live_holder.write_text('')
            except OSError: pass
            os.close(self.live_fd)
        self.live_fd = None

    def keep_refusal(self):
        """Why the game cannot stay up for warm probes, or None: it must be in the world, running, with no fault record."""
        if not self.report.get('in_world'): return 'it never reached the world'
        if not self.alive(): return 'the game is not running'
        n = self.fault_count()
        return f'{n} CRASH/HANG record(s) in its crash log' if n else None

    def keep_game(self, extra, original, stopped, t0):
        """--keep's end: the game stays up as a warm probe session (kind probe) and the live lock goes to the holder."""
        warm, places = self.places()
        now = time.time(); config = json.loads(self.M.read_text())
        session = dict(version=1, kind='probe', status='up', tag=self.tag, owner=warm.session_id(),
                       mod=str(self.W), baseline=str(self.baseline).split(), config_added=extra, config=config,
                       originals=[original, (LAB / 's1/redirect-data/mod/mod.json').read_text()],
                       launch_tag=self.game_tag, active={'0': self.game_tag}, started=[[0, self.game_tag]], fresh=False,
                       created=now, last_used=now, idle_seconds=int(float(self.idle or warm.IDLE_MINUTES) * 60),
                       smokes=[dict(name=self.name, tag=self.tag, exit=0 if stopped is None else 1, at=warm.stamp(now), probe=True)],
                       up_seconds=round(now - t0), fast=os.environ.get('DSKIT_FAST') == '1', kept_by=f'probe {self.name} {self.tag}',
                       smokes_for=[], server_args=[], rankings=False, deltas=[
                           dict(set={k: v for k, v in extra.items() if v is not None}, removed=sorted(k for k, v in extra.items() if v is None)),
                           dict(set={}, removed=[])])
        try:
            warm.hand_over(places, self.live_fd, session, os.environ)
        except BaseException:
            places.session.unlink(missing_ok=True)   # no session without a holder
            raise
        self.handed_over = True
        if self.own_fd: os.close(self.live_fd)   # the holder has its own copy now
        self.live_fd = None
        self.report['kept'] = dict(session=self.tag, launch_tag=self.game_tag, idle_minutes=session['idle_seconds'] / 60,
                                   holder_pid=session['holder_pid'], ending='dskit warm down (or the idle timeout)')
        self.report['fault_records'] = 0
        for k in ('saves_unchanged', 'verify_s0', 'verify_s1'): self.report[k] = 'at dskit warm down'
        print(f'--keep: s0 stays up as warm probe session {self.tag} (next: dskit probe NAME TAG --warm; dskit warm down ends it)', flush=True)
        self.finish(stopped is None, t0, ('fault_records', 'kept'))
        return 0 if stopped is None else 1

    def run_warm(self, extra):
        t0 = time.time()
        if self.dry: return self.warm_dry(extra)
        if self.out.exists(): raise Refused(f"tag '{self.tag}' was used before ({self.out.name}): pick a new tag")
        if not self.warm_ok:
            raise Refused(f'probe {self.name} has no warm mode (its steps assume a freshly loaded save): run it without --warm')
        warm, places = self.places()
        if not places.session.exists():
            raise Refused(f'no warm session: dskit probe {self.name} TAG --keep starts one (dskit warm up TAG a group one)')
        try:
            session = warm.current(places); warm.mine(session)
        except warm.Refused as e: raise Refused(str(e))
        def usable(session):
            if session.get('status') != 'up':
                raise Refused(f"the warm session {session.get('tag')} is {session.get('status')}: dskit warm down (then dskit probe {self.name} TAG --keep)")
            if not warm.holder_alive(session):
                raise Refused(f"the warm session {session.get('tag')}'s holder is gone (the live lock is no longer held): dskit warm down")
        usable(session)
        running = json.loads(self.M.read_text())
        why = warm_refusal(self.name, self.baseline, extra, session, running)
        if why: raise Refused(f"warm session {session.get('tag')} refused: {why}")
        try: use = warm.lock(places.use_lock, places.use_holder, 'the warm session is running a smoke or probe')
        except warm.Busy as e: raise Busy(str(e))
        try:
            places.use_holder.write_text(f"{warm.session_id()} probe {self.name} {self.tag} (since {warm.stamp(time.time())})\n")
            session = warm.load(places.session); usable(session)   # again under the use lock: the idle timeout may have ended it
            return self.attached(warm, places, session, extra, running, t0)
        finally:
            places.use_holder.write_text(''); os.close(use)

    def attached(self, warm, places, session, extra, running, t0):
        """A warm run: the session's s0, back in the world, the reset hook, the steps; at the end the between-probes check
        (alive, no new fault record). Nothing is launched, stopped, configured or restored."""
        self.game_tag = session['active']['0']; stopped = None
        added = (session.get('config_added') if warm.kind(session) == 'probe' else session['deltas'][0]['set']) or {}
        self.report.update(config=running, warm=dict(session=session['tag'], kind=warm.kind(session), launch_tag=self.game_tag,
                           since=warm.stamp(session['created']), fresh=bool(session.get('fresh')), runs_before=len(session.get('smokes', [])),
                           fast=bool(session.get('fast')), extra_config={k: v for k, v in added.items() if k not in extra}))
        signal.signal(signal.SIGTERM, lambda *a: (_ for _ in ()).throw(KeyboardInterrupt('SIGTERM')))
        try:
            if not self.alive(): raise Stop('the warm game is not running (dskit warm down ends the session)')
            self.fault_base = self.fault_count(); self.report['warm']['fault_records_before'] = self.fault_base
            if self.fault_base: raise Stop(f'the warm game has {self.fault_base} CRASH/HANG record(s) from before this probe: dskit warm down')
            self.end = self.mark(); self.report['log_mark'] = self.end
            session['fresh'] = False; warm.save(places.session, session)
            self.step = 'attach'; self.back_to_world()
            self.step = 'reset'; self.run_reset()
            self.run_steps()
        except Stop as e: stopped = str(e)
        except subprocess.TimeoutExpired as e: stopped = f'a kit tool timed out: {e.cmd[:6]}'
        except KeyboardInterrupt as e: stopped = f'interrupted ({e})'
        except Exception as e: stopped = f'probe error: {e!r}'
        finally:
            self.step = 'end'; self.report['stopped'] = stopped
            try: self.partner_stop()
            except Exception as e: self.report['partner_stop_error'] = repr(e)
            alive = self.alive(); faults = self.faults(); total = self.fault_count()
            broken = not alive or total > 0
            try:
                session = warm.load(places.session)
                session['last_used'] = time.time(); session['fresh'] = False
                session.setdefault('smokes', []).append(dict(name=self.name, tag=self.tag, exit=0 if stopped is None and not broken else 1,
                                                             at=warm.stamp(time.time()), probe=True))
                if broken: session['status'] = 'broken'
                warm.save(places.session, session)
            except (OSError, ValueError) as e: self.report['warm']['session_error'] = repr(e)
            self.report['warm'].update(alive_after=alive, status_after='broken (dskit warm down)' if broken else 'up')
            self.report['fault_records'] = faults
            for k in ('saves_unchanged', 'verify_s0', 'verify_s1'): self.report[k] = 'at dskit warm down'
            ok = stopped is None and alive and faults == 0
            self.finish(ok, t0, ('fault_records', 'warm'))
        return 0 if ok else 1

    def warm_dry(self, extra):
        print(f'probe {self.name} --warm (dry run: nothing is read, sent or written)\nreport: <evidence>/probe-{self.tag}-{self.name}.json')
        if not self.warm_ok: print(f'REFUSED when run: probe {self.name} has no warm mode (Probe(..., warm=True))')
        print("attach: the warm session's s0 (dskit warm status: this run name's, up, holder alive); its use lock "
              "($DSKIT_STATE/warm/use.lock, BUSY = exit 3); no savebase, config, launch, stop or ending")
        print(f"refused unless the warm game has baseline {self.baseline} and these s0 mod.json keys: {json.dumps(extra)}")
        self.game_tag = '<warm s0>'
        try:
            self.step = 'attach'; self.back_to_world()
            self.step = 'reset'; self.run_reset()
            self.run_steps()
        except Exception as e:
            print('DRY RUN FAILED:', repr(e)); return 1
        print('--- end: the between-probes check: the game alive and no new CRASH/HANG record (else the session is marked broken); '
              'the game stays up; dskit warm down makes the standard ending once')
        print(f"steps: {', '.join(self.selected)}; records: {len(self.report['steps'])}")
        return 0

    def ui_state(self, secs=8):
        """The mod's `UI state:` line, written on request (read-only); None when none came."""
        offset = self.mark(); sent = self.ds('cmd', 'puppet.ui', 'state')
        if 'still pending' in sent: return 'UI state: loading (mod not ticking: a command is still pending)'
        end = time.time() + secs
        while time.time() < end:
            lines = re.findall(r'^UI state: .*$', self.log()[offset:], re.M)
            if lines: return lines[-1]
            time.sleep(.5)
        return None

    def back_to_world(self, tries=5):
        """A warm attach: the game out of whatever the last run left open (Esc while a menu, pause or the terminal is up; a
        wait while a cutscene or load runs). One record; it never ends the run (the steps say whether they can go on)."""
        if self.dry:
            print('  (puppet.ui state; Esc while a menu is up, a wait while a cutscene or load runs)')
            return self.record('back in the world', 'cmd puppet.ui state', [], 'dry', stop=False)
        from group_live import in_world
        state, escapes = self.ui_state(), 0
        for _ in range(tries):
            if not state or state.startswith('UI state: unknown') or in_world(state): break
            if 'Cutscene' in state or 'Loading' in state or state.startswith(('UI state: cutscene', 'UI state: loading')): time.sleep(2)
            else: self.pad('Esc out of ' + state[10:70], 'tap ESC', 'wait 1200', stop=False); escapes += 1
            state = self.ui_state()
        verdict = 'ok' if in_world(state) else 'no line' if not state or state.startswith('UI state: unknown') else 'unexpected'
        return self.record('back in the world', 'cmd puppet.ui state', [state] if state else [], verdict, stop=False, escapes=escapes)

    def reset_plan(self):
        """The reset hook: --reset / PROBE_RESET (`LINE;LINE`, `none`), else the probe's own: word lists or a function."""
        text = self.reset_arg if self.reset_arg is not None else os.environ.get('PROBE_RESET')
        if text is not None:
            return [] if text.strip().lower() in ('', 'none') else [l.split() for l in text.split(';') if l.strip()]
        if callable(self.reset): return self.reset
        return [str(l).split() for l in (self.reset or [])]

    def run_reset(self):
        """What puts a used game back before the steps (a warm run only: a fresh launch needs none)."""
        plan = self.reset_plan()
        self.report.setdefault('warm', {})['reset'] = getattr(plan, '__name__', 'function') if callable(plan) else [' '.join(w) for w in plan]
        if callable(plan): return plan(self)
        for words in plan: self.lab_line(words, RESET_CAPTURE, secs=8, settle=1.0, what='reset: ' + ' '.join(words))


def build_record(environ=os.environ):
    """The deploy guard's record for this run (dskit probe(): deployguard.py, DSKIT_PROBE_BUILD): deployed and built
    hashes, what was done about a difference, the checkout's commit and uncommitted changes. None outside dskit."""
    try: return json.loads(environ.get('DSKIT_PROBE_BUILD') or 'null')
    except ValueError: return {'unreadable': environ.get('DSKIT_PROBE_BUILD', '')[:200]}


def warm_refusal(name, baseline, extra, session, running, environ=os.environ):
    """Why probe NAME (its baseline and config keys EXTRA) cannot run on the warm SESSION whose s0 runs with the mod.json
    RUNNING, or None. The mod reads mod.json once, at launch; keys the game has and the probe does not set are allowed."""
    tell = f'dskit warm down, then dskit probe {name} TAG --keep'
    if '0' not in (session.get('active') or {}): return f"the warm session has no game in s0: {tell}"
    want, have = str(baseline).split(), list(session.get('baseline') or [])
    if want != have: return f"baseline {' '.join(want)} but the warm game has {' '.join(have) or 'none'}: {tell}"
    if environ.get('DSKIT_FAST') == '1' and not session.get('fast'): return f'fast timers asked but the warm game runs without them: {tell} --fast'
    missing = []
    for k, v in extra.items():
        if v is None:
            if k in running: missing.append(f'without {k} (the game: {json.dumps(running[k])})')
        elif k not in running or running[k] != v:
            missing.append(f"{k}={json.dumps(v)} (the game: {json.dumps(running[k]) if k in running else 'not set'})")
    if missing: return 'the mod reads its config once, at launch, and the warm game lacks: ' + '; '.join(missing) + ': ' + tell
    return None


# ---- small readers of log text ----
def configured(c, extra):
    """s0's mod.json for the run: extra's keys set, the ones whose value is None taken out."""
    c = dict(c); c.update({k: v for k, v in extra.items() if v is not None})
    for k in [k for k, v in extra.items() if v is None]: c.pop(k, None)
    return c
def find(pattern, text, dry=None, probe=None):
    """The groups of the last match of pattern in text; in a dry run the placeholders given."""
    if probe is not None and probe.dry: return dry
    m = None
    for m in re.finditer(pattern, text, re.M): pass
    return m.groups() if m else None
def xyz(groups): return tuple(float(g) for g in groups)
def dist(a, b, dims=3): return math.sqrt(sum((a[i] - b[i]) ** 2 for i in range(dims)))
def toward(origin, target, metres):
    """The point `metres` from origin in the direction of target (x, y); east when they coincide."""
    dx, dy = target[0] - origin[0], target[1] - origin[1]; l = math.hypot(dx, dy)
    if l < 1: dx, dy, l = 1.0, 0.0, 1.0
    return origin[0] + dx / l * metres, origin[1] + dy / l * metres
def pad_ms(lines):
    """How long a pad script runs at most (mod/pad.h: a tap or click is its hold, 120 by default, and 200 released)."""
    total = 0
    for line in lines:
        w = line.split()
        if w[0] in ('wait', 'hold', 'press'): total += int(w[-1]) + (200 if w[0] == 'press' else 0)
        elif w[0] in ('key', 'waitui', 'wheel'): total += int(w[2])
        elif w[0] in ('tap', 'click'): total += (int(w[2]) if len(w) > 2 else 120) + 200
        elif w[0] in ('mouse', 'stick', 'look'): total += int(w[3])
    return total
