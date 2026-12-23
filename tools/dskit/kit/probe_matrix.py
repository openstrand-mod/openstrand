#!/usr/bin/env python3
"""The live matrix: every row of one or more matrix files run in ONE launch of s0, each judged from state the mod reads
back (its `mstate`, `spawnmembers`, `porterstate` lines and the other state reads), with a green/red table at the end.
Usage: probe_matrix.py TAG [--dry] [--keep | --warm] | --list   (`dskit probe matrix TAG`; one copy, s0, MATRIX_BASELINE
default ep3-28h). --keep: the game stays up after the rows as a warm probe session (probekit); --warm: the rows run on
that game (no launch, no ending: about 4 min less a run; `despawn all` first, then each row's mreset as always).

The engine is matrix.py (its docstring has the row format, the expect grammars and the verdicts); this file launches
the copy through probekit, brings the porter to MATRIX_AT with `puppet.ride`, turns `godmode on`, runs the rows and
writes <evidence>/matrix-TAG.json, matrix-TAG.md (the table) and matrix-TAG.txt (one line per row, also printed by
dskit at the end). The probe's own report is probe-TAG-matrix.json as for every probe.

MATRIX_FILE: matrix files, comma separated (default kit/matrix/strandbox.json). `dream` names the mod checkout's
  docs/design/strandbox-dream.json (its rows whose reads or commands are among its missing_reads are SKIP).
MATRIX_ONLY: a regex: only the rows whose id matches. MATRIX_AT: "X Y Z" the anchor ({x} {y} {z} in rows; default the
  regressions' open ground 1145 295 165). MATRIX_GODMODE=0: no `godmode on`. MATRIX_RESET_S (90), MATRIX_READ_S (15),
  MATRIX_GRACE_S (20): the mreset wait, a read's answer wait, how long failing asserts are read again. MATRIX_READS:
  reads or commands to take as existing beyond matrix.py KNOWN (comma separated). MATRIX_TIME_SCALE (1): every wait
  times this (a slow PC; matrix.py "Time scale").
Job files: kit/matrix/jobs/*.dsjob.json are copied into s0's mod/jobs before the launch; a row that loads a matrix-*
  job with no file is SKIP.
The run stops only on a crash (fault records, the game gone); every other failure is the row's and the next row runs.
Exit 0 only when every row run passed (SKIP rows do not count) and the probe's end checks passed."""
import json, os, re, shutil, sys
from pathlib import Path
from probekit import Probe, OUTDOORS, LAB, Stop
import matrix as mx

KIT = Path(__file__).resolve().parent
DEFAULT_FILE = KIT / 'matrix' / 'strandbox.json'
JOBS = KIT / 'matrix' / 'jobs'


def settings(env=os.environ):
    def num(name, default):
        try: return float(env.get(name, default))
        except ValueError: sys.exit(f'probe matrix: {name} must be a number')
    at = env.get('MATRIX_AT', ' '.join(OUTDOORS)).replace(',', ' ').split()
    if len(at) != 3: sys.exit('probe matrix: MATRIX_AT must be "X Y Z"')
    return dict(files=[f.strip() for f in env.get('MATRIX_FILE', str(DEFAULT_FILE)).split(',') if f.strip()], only=env.get('MATRIX_ONLY', ''),
                at=tuple(float(v) for v in at), godmode=env.get('MATRIX_GODMODE', '1').strip() != '0', reset_s=num('MATRIX_RESET_S', mx.RESET_S),
                read_s=num('MATRIX_READ_S', mx.READ_S), grace_s=num('MATRIX_GRACE_S', mx.GRACE_S),
                known=mx.KNOWN | {t.strip() for t in env.get('MATRIX_READS', '').split(',') if t.strip()}, baseline=env.get('MATRIX_BASELINE', 'ep3-28h'),
                time_scale=scale(num('MATRIX_TIME_SCALE', 1.0)))


def scale(k):
    if not 0 < k <= 20: sys.exit(f'probe matrix: MATRIX_TIME_SCALE must be above 0 and at most 20 ({k:g})')
    return k


def resolve_file(name, mod_checkout=None):
    if name == 'dream':
        root = mod_checkout or os.environ.get('DS_MOD') or ''
        return Path(root) / 'docs' / 'design' / 'strandbox-dream.json'
    p = Path(name)
    return p if p.is_absolute() or p.exists() else KIT / name


def rows_of(files, only='', mod_checkout=None):
    """(rows, missing tokens, per-file counts) of the files, filtered by MATRIX_ONLY; a row id seen twice keeps the first."""
    rows, missing, seen, per = [], set(), set(), {}
    for f in files:
        path = resolve_file(f, mod_checkout)
        got, miss = mx.load(path); missing |= miss; n = 0
        for r in got:
            rid = r.get('id') if isinstance(r, dict) else None
            if only and not (rid and re.search(only, rid)): continue
            if rid in seen: continue
            seen.add(rid); rows.append(r); n += 1
        per[str(path)] = n
    return rows, missing, per


class ProbeGame:
    """matrix.Matrix's game on a probekit Probe (s0): the mod log read from its file, commands through ds.py."""
    def __init__(self, p):
        self.p = p; self._log = None; self._tail = None
    def game_tag(self): return self.p.game_tag or self.p.run_tag   # a warm run: the kept game's launch tag
    def run_record(self): return json.loads((self.p.EV / f'run-{self.game_tag()}.json').read_text())
    def log_path(self):
        if self._log is None:
            r = self.run_record()
            self._log = LAB / 's0' / 'redirect-data' / 'mod' / f"mod-{r['pid']}-{r['created']:016x}.log"
        return self._log
    def text(self):
        """The mod log so far: only the bytes appended since the last call are read (matrix.LogTail; read every 0.5 s)."""
        if self.p.dry: return ''
        try:
            if self._tail is None: self._tail = mx.LogTail(self.log_path())
            return self._tail.read()
        except OSError: return self.p.log()
    def send(self, file, words):
        """A pad script through ds.py; a lab command file written here as `ds.py 0 TAG cmd FILE WORDS..` writes it (the
        words, the game's stamp; .tmp then replace, after up to 10 s for a pending one): no python start per command
        (about 0.1 s each, some 450 a matrix). MATRIX_CMD_VIA_DS=1: through ds.py as before."""
        if file == 'pad.script' or os.environ.get('MATRIX_CMD_VIA_DS') == '1':
            out = self.p.ds('pad', *words) if file == 'pad.script' else self.p.ds('cmd', file, *words)
            return out[-200:] if 'still pending' in (out or '') or 'Traceback' in (out or '') else ''
        import reload
        r = self.run_record()
        try: reload.send_command(LAB / 's0' / 'redirect-data' / 'mod', file, ' '.join([*map(str, words), f"{r['pid']}-{int(r['created']):016x}"]) + '\n')
        except RuntimeError as e: return str(e)[-200:]
        except OSError as e: return f'not written: {e!r}'[-200:]
        return ''
    def alive(self): return self.p.alive()
    def faults(self): return self.p.faults()
    def status(self):
        if self.p.dry: return {}
        r = self.run_record()
        out = self.p.reader('group_play_read.py', 'status', f"{r['created']:x}")
        try:
            d = json.loads(out)
            return d.get('status') if isinstance(d, dict) else None
        except ValueError: return None
    def job_exists(self, name): return (LAB / 's0' / 'redirect-data' / 'mod' / 'jobs' / f'{name}.dsjob.json').is_file() or (JOBS / f'{name}.dsjob.json').is_file()
    def sleep(self, s): self.p.sleep(s)
    def now(self):
        import time
        return time.time()
    def between(self):
        """Before each row: tap C twice every 4 minutes (an idle porter sits down, then sleeps: kit README)."""
        if self.now() - getattr(self, '_awake', 0) > 240:
            self._awake = self.now(); self.p.ds('pad', 'tap C', 'wait 700', 'tap C', 'wait 700')


class DryGame(ProbeGame):
    """--dry: every command printed; mreset answered clean, every other read by nothing (the rows end ERROR, no answer)."""
    def __init__(self, p): super().__init__(p); self.t = 0.0; self.fake = ''
    def text(self): return self.fake
    def send(self, file, words):
        if file == 'pad.script': self.p.ds('pad', *words)
        else: self.p.ds('cmd', file, *words)
        if file == 'puppet.cargo' and words and words[0] == 'mreset': self.fake += 'MRESET row=done state=clean ms=0 (dry)\n'
        return ''
    def between(self): pass
    def alive(self): return True
    def faults(self): return 0
    def status(self): return {}
    def sleep(self, s): self.t += s
    def now(self): return self.t


def run(p):
    S = settings(); p.report['matrix_settings'] = {k: (sorted(v) if isinstance(v, set) else v) for k, v in S.items() if k != 'known'}
    rows, missing, per = rows_of(S['files'], S['only'], getattr(p, 'W', None))
    p.report['matrix_files'] = per
    if not rows: raise Stop('no rows (MATRIX_FILE, MATRIX_ONLY)')
    print(f'matrix: {len(rows)} row(s) from {per}', flush=True)
    p.ride('goto', *[f'{v:g}' for v in S['at']])
    game = DryGame(p) if p.dry else ProbeGame(p)
    m = mx.Matrix(game, rows, missing, at=S['at'], known=S['known'], reset_s=S['reset_s'], read_s=S['read_s'], grace_s=S['grace_s'],
                  godmode=S['godmode'], log=lambda line: print(line, flush=True), time_scale=S['time_scale'])
    if S['time_scale'] != 1: print(f"matrix: waits times {S['time_scale']:g} (MATRIX_TIME_SCALE)", flush=True)
    results = m.run()
    meta = dict(tag=p.tag, mod=getattr(p, 'W', None), build=p.report.get('build'), files=per, anchor=S['at'], stopped=m.stopped, time_scale=S['time_scale'])
    if not p.dry:
        js, md, txt = mx.write_reports(results, p.EV, p.tag, meta)
        p.report['matrix'] = dict(counts=mx.counts(results), json=js.name, md=md.name, txt=txt.name)
        p.record('matrix', None, [mx.summary_line(r) for r in results], 'ok' if not m.stopped else 'unexpected', 'native', stop=False, counts=mx.counts(results))
    p.matrix_results = results
    if m.stopped: raise Stop(f'crash: {m.stopped}')


def install_jobs():
    """kit/matrix/jobs/*.dsjob.json into s0's mod/jobs (the copy's own folder: replaced, never written in place)."""
    if not JOBS.is_dir(): return []
    dest = LAB / 's0' / 'redirect-data' / 'mod' / 'jobs'; dest.mkdir(parents=True, exist_ok=True); done = []
    for f in sorted(JOBS.glob('*.dsjob.json')):
        tmp = dest / (f.name + '.tmp'); shutil.copyfile(f, tmp); tmp.replace(dest / f.name); done.append(f.name)
    return done


class MatrixProbe(Probe):
    def run(self):
        if not self.dry:
            try: self.report_jobs = install_jobs()
            except OSError as e: print(f'matrix: job files not installed: {e}', flush=True)
        code = super().run()
        results = getattr(self, 'matrix_results', None)
        if results is None: return code
        bad = [r for r in results if r['verdict'] not in ('PASS', 'SKIP')]
        return code if code else (1 if bad else 0)


STEPS = [('matrix', 'native', 'go to MATRIX_AT, godmode on, then every row: mreset, setup, wait, reads, cleanup', run)]
# The rows edit, run and publish jobs too; without these the job lines are never taken.
def config(selected): return dict(puppet_probe=True, jobs=True, strandbox=True, virtual_pad=True, job_actions='boss', job_arena_bosses=True)
PROBE = MatrixProbe('matrix', __doc__, STEPS, settings()['baseline'], config, reset=['despawn all'], warm=True)
if __name__ == '__main__': raise SystemExit(PROBE.main())
