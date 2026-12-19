#!/usr/bin/env python3
"""The one shared helper library of the live smokes and probes.

Before this file every smoke carried its own copies of ds(), until(), log(), run() and win() (87, 79, 42 ...), and a
policy change had to touch 60-76 files. Now a smoke binds them once:

    import smokelib
    ds = smokelib.ds_runner(lambda: tag)             # ds(slot, *a, timeout=600): python3 -B ds.py SLOT TAG ...
    ds = smokelib.ds_runner(lambda: tag, slot=0)     # a one-copy smoke: ds(*a, timeout=600)
    until = smokelib.until_every(2)                  # until(pred, secs, step=2); smokelib.until: adaptive step
    run = smokelib.run_reader(EV, lambda: tag)       # run(slot): the run file's json
    log = smokelib.Logs(run)                         # log(slot): the whole mod log, only appended bytes read per call
    win = smokelib.win

`tests/test_smokelib.py` keeps it that way: a smoke that defines its own ds/until/log/win fails the kit suite.

The mod log is the expensive part: 25-36 MB per log, so a whole-file read per poll cost 0.2 s warm and tens of seconds
cold over /mnt/c. LogTail keeps a cursor and reads only what was appended, as Path.read_text(errors='replace') would show
the file at that moment (universal newlines, a half-written last line included, a character or CRLF cut by a read joined).
A log that shrank (truncated) or was replaced (another inode, e.g. rotated) is read again from the start.

Nothing here needs a game; kitenv is imported only when a call needs the kit paths."""
import codecs, io, json, locale, os, subprocess, sys, time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import dsconfig  # noqa: E402
LAB = dsconfig.COPIES                              # the disposable copies s0, s1 ...
SLOTS = (0, 1)
SERVER_EXE = 'openstrand-server.exe'
DS_ENV = dict(DS_BACKGROUND_FPS='0', DS_EXTRA_ENV='COOP_CRASH_RECORD=2')   # every smoke's ds.py call


# ---------------------------------------------------------------- ds.py

def ds_process(slot, tag, *args, timeout=600, tools=None, cwd=None, env=None):
    """`python3 -B ds.py SLOT TAG ARGS...` with the smoke environment (DS_ENV, then ENV): the finished process.
    TOOLS and CWD default to this kit and its tools/dskit folder."""
    if tools is None or cwd is None:
        import kitenv
        tools = kitenv.TOOLS if tools is None else tools
        cwd = kitenv.DS if cwd is None else cwd
    return subprocess.run(['python3', '-B', str(Path(tools) / 'ds.py'), str(slot), tag, *map(str, args)], capture_output=True, text=True,
                          timeout=timeout, cwd=cwd, env=dict(os.environ, **DS_ENV, **(env or {})))


def run_ds(slot, tag, *args, **kw):
    """ds_process()'s stdout+stderr, stripped: what a smoke's ds() returns."""
    r = ds_process(slot, tag, *args, **kw)
    return (r.stdout + r.stderr).strip()


def ds_runner(tag, slot=None, runtime=None):
    """A smoke's ds(). TAG: the run tag, or a function returning it (a tag that changes with a relaunch). SLOT None:
    ds(slot, *args, timeout=600); a number: a one-copy smoke's ds(*args, timeout=600) on that copy. RUNTIME: a function
    returning the feature_smoke.Runtime whose ds() makes the call (it launches under its own rules, warm sessions
    included); without it the call goes straight to ds.py."""
    now = tag if callable(tag) else (lambda: tag)
    call = (lambda slot, *a, timeout: runtime().ds(slot, now(), *a, timeout=timeout)) if runtime else \
           (lambda slot, *a, timeout: run_ds(slot, now(), *a, timeout=timeout))
    if slot is None:
        return lambda slot, *a, timeout=600: call(slot, *a, timeout=timeout)
    return lambda *a, timeout=600: call(slot, *a, timeout=timeout)


def win(path):
    """The Windows form of a WSL path."""
    return subprocess.run(['wslpath', '-w', str(path)], capture_output=True, text=True).stdout.strip()


# ---------------------------------------------------------------- polling

def until(pred, seconds, step=None):
    """PRED's first truthy value, or its last value after SECONDS (PRED is asked once more at the deadline). step None:
    as fast as PRED allows: a cheap predicate (a log read) is asked again after 0.25 s, an expensive one (a native
    reader, a ds call, HTTP) after about as long as it took, at most 2 s. An explicit step is kept (a fixed cadence
    on purpose)."""
    end = time.monotonic() + seconds
    while True:
        asked = time.monotonic()
        value = pred()
        now = time.monotonic()
        if value or now >= end:
            return value
        wait = step if step is not None else min(2.0, max(0.25, now - asked))
        time.sleep(max(0.0, min(wait, end - now)))


def until_every(step):
    """until() whose default cadence is STEP seconds (the old per-smoke copies each had their own: 0.4 ... 2)."""
    def poll(pred, seconds, step=step):
        return until(pred, seconds, step)
    return poll


# ---------------------------------------------------------------- the mod log, incrementally

class LogTail:
    """A growing log read like Path.read_text(errors='replace') (universal newlines), but only its appended bytes each
    time: a cursor, an incremental decoder (a character or CRLF split across reads is joined). A log that shrank or
    was replaced (another file id) is read again whole. `changed` says whether the last read() saw new bytes or a
    reset, so a caller that scans the text can skip the scan when nothing came."""
    def __init__(self, path, encoding=None):
        self.path, self.encoding = Path(path), encoding or locale.getpreferredencoding(False)
        self.reset()

    def reset(self):
        self.offset, self.ident, self.text, self.changed = 0, None, '', True
        self.decoder = io.IncrementalNewlineDecoder(codecs.getincrementaldecoder(self.encoding)('replace'), True)

    def read(self):
        """The whole text so far; raises OSError when the log cannot be read."""
        with open(self.path, 'rb') as f:
            st = os.fstat(f.fileno()); ident = (st.st_dev, st.st_ino)
            if ident != self.ident or st.st_size < self.offset:
                self.reset(); self.ident = ident
            f.seek(self.offset); data = f.read()
        self.offset += len(data)
        self.changed = bool(data) or self.changed
        if data: self.text += self.decoder.decode(data)
        return self.text

    def take(self):
        """read(), and `changed` cleared for the next call."""
        text = self.read(); self.changed = False
        return text


def run_file(ev, tag, slot):
    return Path(ev) / (f'run-{tag}.json' if slot == 0 else f'run-{tag}-s{slot}.json')


def run_reader(ev, tag):
    """A smoke's run(slot): the json of that copy's run file (TAG or a function returning it)."""
    now = tag if callable(tag) else (lambda: tag)
    return lambda slot: json.loads(run_file(ev, now(), slot).read_text())


def log_path(slot, run, lab=LAB):
    """The mod log of the game a run record names: mod-PID-CREATED.log, else (an old record without `created`) the newest
    mod-PID-*.log. None when there is none."""
    folder = Path(lab) / f's{slot}/redirect-data/mod'
    if run.get('store') in ('epic', 'xbox'): folder = Path(run['instance']) / 'redirect-data/mod'   # a store's copy (epiccopy.py, xboxcopy.py)
    if 'created' in run:
        return folder / f"mod-{run['pid']}-{run['created']:016x}.log"
    logs = list(folder.glob(f"mod-{run['pid']}-*.log"))
    return max(logs, key=lambda p: p.stat().st_mtime) if logs else None


def own_log(ev, tag, slot=0):
    """A one-copy smoke's log(): the whole mod log of that copy ('' when there is none yet), appended bytes only."""
    logs = Logs(run_reader(ev, tag))
    return lambda: logs(slot)


class Logs:
    """A smoke's log(slot): the whole mod log of that copy's game so far ('' when there is none yet), reading only the
    bytes appended since the last call. RUN: the smoke's run(slot)."""
    def __init__(self, run, lab=LAB):
        self.run, self.lab, self.tails = run, lab, {}

    def tail(self, slot):
        """The LogTail of that copy's current log (None when the game has no log yet)."""
        try:
            path = log_path(slot, self.run(slot), self.lab)
        except (OSError, KeyError, ValueError):
            return None
        if path is None: return None
        t = self.tails.get(slot)
        if t is None or t.path != path:
            t = self.tails[slot] = LogTail(path)
        return t

    def __call__(self, slot):
        t = self.tail(slot)
        if t is None: return ''
        try: return t.read()
        except OSError: return ''
