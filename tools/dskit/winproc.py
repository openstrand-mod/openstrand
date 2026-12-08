"""Ask Windows about a process from WSL. Game-free on import.

WSL interop can fail to start or finish a Windows program when many run at once (the program does
not start, exits nonzero or prints nothing). Such a failure is retried with backoff and is never
read as "the process is gone": only an answer Windows gave counts. tasklist exits 0 and prints an
INFO line when no process matches.
"""
import csv
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import dsconfig  # noqa: E402

TASKLIST = '/mnt/c/Windows/System32/tasklist.exe'
DELAYS = (0.5, 1, 2, 4)


def tasklist(*args, run=subprocess.run, sleep=time.sleep, delays=DELAYS):
    """stdout of `tasklist ARGS`, or None when Windows could not be asked after the retries."""
    for delay in (*delays, None):
        try:
            r = run([TASKLIST, *args], capture_output=True, text=True, timeout=30)
            if r.returncode == 0 and r.stdout.strip(): return r.stdout
        except (OSError, subprocess.TimeoutExpired):
            pass
        if delay is None: return None
        sleep(delay)


def running(pid, image='ds.exe', **kw):
    """True if tasklist lists PID with this image, False if it answered without it, None if it could not be asked."""
    out = tasklist('/FI', f'PID eq {pid}', '/FO', 'CSV', '/NH', **kw)
    if out is None: return None
    return any(len(row) > 1 and row[0].casefold() == image.casefold() and row[1].strip() == str(pid)
               for row in csv.reader(out.splitlines()))


# -- which ds.exe is a test copy's -----------------------------------------------------------------------------
# A deploy needs the test copies stopped, not the real game: only a ds.exe whose image path is inside the copies' folder
# counts. tasklist has no image paths, so these ask Win32_Process through PowerShell.
POWERSHELL = '/mnt/c/Windows/System32/WindowsPowerShell/v1.0/powershell.exe'
LAB_ROOT = dsconfig.COPIES_WIN
_QUERY = ("Get-CimInstance Win32_Process -Filter \"Name = 'ds.exe'\" | ForEach-Object "
          "{ \"$($_.ProcessId)|$($_.ExecutablePath)\" }")


def ds_processes(run=subprocess.run, sleep=time.sleep, delays=DELAYS):
    """[(pid, image path)] of every running ds.exe (path '' when Windows would not tell it), or None when Windows could not
    be asked after the retries. An answer with no process is [] (PowerShell exits 0 and prints nothing)."""
    for delay in (*delays, None):
        try:
            r = run([POWERSHELL, '-NoProfile', '-Command', _QUERY], capture_output=True, text=True, timeout=60)
            if r.returncode == 0:
                out = []
                for line in r.stdout.splitlines():
                    pid, _, path = line.strip().partition('|')
                    if pid.isdigit(): out.append((int(pid), path.strip()))
                    elif line.strip(): raise ValueError(line)
                return out
        except (OSError, subprocess.TimeoutExpired, ValueError):
            pass
        if delay is None: return None
        sleep(delay)


def in_lab(path, roots=(LAB_ROOT,)):
    """True when the image path is inside one of the copies' folders (either slash, any letter case). A path Windows would not
    give is taken as a test copy's: unknown never passes."""
    if not path: return True
    norm = path.replace('/', '\\').rstrip('\\').casefold()
    return any(norm.startswith(r.replace('/', '\\').rstrip('\\').casefold() + '\\') for r in roots)


def lab_ds_count(roots=(LAB_ROOT,), **kw):
    """How many running ds.exe are test copies' (the real game is not one), or None when Windows could not be asked."""
    procs = ds_processes(**kw)
    if procs is None: return None
    return sum(1 for _, path in procs if in_lab(path, roots))


def wsl_to_windows(path):
    """/mnt/c/a/b -> C:\\a\\b."""
    p = str(path)
    if len(p) > 6 and p.startswith('/mnt/') and p[5].isalpha() and p[6] == '/':
        return p[5].upper() + ':' + p[6:].replace('/', '\\')
    return p


if __name__ == '__main__':   # python3 winproc.py labcount: the number of test-copy ds.exe, or ? (exit 1) when Windows could not be asked
    import sys
    if sys.argv[1:] == ['labcount']:
        n = lab_ds_count()
        print('?' if n is None else n)
        raise SystemExit(0 if n is not None else 1)
    raise SystemExit('usage: winproc.py labcount')
