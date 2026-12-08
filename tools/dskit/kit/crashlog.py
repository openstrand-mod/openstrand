"""CRASH/HANG records of this run's games, read by name: never a scan of the crash-log folder.

Which files a run can write: the redirect proxy's crash recorder (COOP_CRASH_RECORD, set by every smoke and probe) opens
exactly one log per game process at start, `<instance>/redirect-data/crash-<pid>-<created:016x>.log` (CREATE_NEW;
redirect.cpp: the pid and the process creation FILETIME, the stamp of the mod log and of the run file), and appends
every CRASH and HANG record of that process to it. So the records a run can add are in the logs of the processes it
launched, and each launch is in its run file (ds.py: run-TAG.json, run-TAG-sN.json, with pid, created and instance).
The folder holds every earlier run's log too (thousands): sorting it by mtime stat-ed them all over the Windows
drive, about 6.5 s per copy per check. Here: the run files of this run (local ext4, cheap), one read per launch.
"""
import os, re, time
from pathlib import Path

FAULT = re.compile(r'^(CRASH|HANG)\b', re.M)


def stamp_of(record):
    return f"{int(record['pid'])}-{int(record['created']):016x}"


def crash_log(mod_data, stamp):
    """The crash log of the process with this stamp (pid-created:016x) in a copy's redirect-data folder."""
    return Path(mod_data) / f'crash-{stamp}.log'


def size(path):
    try:
        return Path(path).stat().st_size
    except OSError:
        return 0


def records(path, offset=0):
    """CRASH/HANG records in `path` after byte `offset` (UTF-16-LE: an odd offset is taken back to a character; a log
    that shrank is read whole). None when there is no such file."""
    try:
        with open(path, 'rb') as f:
            end = f.seek(0, 2)
            f.seek(offset - offset % 2 if 0 <= offset <= end else 0)
            data = f.read()
    except OSError:
        return None
    return len(FAULT.findall(data.decode('utf-16-le', 'replace')))


def process_started(pid='self'):
    """Wall-clock start of a process (from /proc; about 1 s resolution: the boot time is whole seconds)."""
    try:
        ticks = int(Path(f'/proc/{pid}/stat').read_text().rsplit(')', 1)[1].split()[19])
        btime = next(int(l.split()[1]) for l in Path('/proc/stat').read_text().splitlines() if l.startswith('btime '))
        return btime + ticks / os.sysconf('SC_CLK_TCK')
    except (OSError, ValueError, IndexError, StopIteration):
        return None


def _slot_of(name, record):
    inst = record.get('instance')
    if inst:
        m = re.fullmatch(r's(\d+)', Path(inst).name)
        if m: return int(m.group(1))
    m = re.search(r'-s(\d+)\.json$', name)
    return int(m.group(1)) if m else 0


def launches(ev, slot, since=None, lab=None):
    """This run's launches in copy `slot`: the run files in `ev` written at or after `since` (default: when this process
    started, less 2 s), oldest first, as (run file, record, crash log path)."""
    import json
    if since is None:
        started = process_started()
        since = (started if started is not None else time.time()) - 2
    out = []
    try:
        entries = list(os.scandir(ev))
    except OSError:
        return out
    for e in entries:
        if not (e.name.startswith('run-') and e.name.endswith('.json')) or e.name.endswith(('.start.json', '.cleanup.json')):
            continue
        try:
            mtime = e.stat().st_mtime
            if mtime < since: continue
            record = json.loads(Path(e.path).read_text())
            if _slot_of(e.name, record) != slot: continue
            inst = Path(record['instance']) if record.get('instance') else Path(lab or __import__('dsconfig').COPIES) / f's{slot}'
            out.append((mtime, Path(e.path), record, crash_log(inst / 'redirect-data', stamp_of(record))))
        except (OSError, ValueError, KeyError, TypeError):
            continue
    return [x[1:] for x in sorted(out, key=lambda x: x[0])]


def run_faults(ev, slot, since=None, missing=-1, lab=None):
    """CRASH/HANG records in the crash logs of every game this run launched in copy `slot` (all of them: a fault of
    an earlier launch of the run counts too). `missing` when nothing can be read: no launch of the slot since `since`,
    or a launched game without its crash log (the recorder always opens one at start)."""
    found = launches(ev, slot, since, lab)
    if not found: return missing
    total = 0
    for _, _, log in found:
        n = records(log)
        if n is None: return missing
        total += n
    return total
