#!/usr/bin/env python3
"""testports: ports for tests that run side by side (several shards, or several checkouts, on one machine).

    import testports
    port = testports.free_port()                  # a TCP and UDP port nobody else holds or listens on
    port = testports.free_port(socket.SOCK_DGRAM) # the kind only says what the caller wants it for; both are checked
    testports.take(49100)                         # a fixed port: True and claimed, or False when held or busy

Binding to port 0 and closing the socket is racy: the kernel can hand the same number to the next process that asks,
before the first one has started its server. Here every port is also claimed with an exclusive lock file
(<tmp>/openstrand-ports-<uid>/<port>, holding the claimant's pid), which every test process honours, and stays claimed
until the claiming process exits (a dead claimant's, or a claim older than 12 hours, is taken over).

Ports come from 20000-29999 (below the kernel's ephemeral range, so outgoing connections never take them), or from
TEST_PORT_BASE to TEST_PORT_BASE+1999 when that is set (a different range per machine slot or per shard).
"""
import atexit
import os
import random
import socket
import tempfile
import time

_held = []


def _dir():
    d = os.path.join(tempfile.gettempdir(), 'openstrand-ports-%d' % os.getuid())
    os.makedirs(d, exist_ok=True)
    return d


def _alive(pid):
    try:
        os.kill(pid, 0)
        return True
    except ProcessLookupError:
        return False
    except PermissionError:
        return True


def _claim(port):
    path = os.path.join(_dir(), str(port))
    for _ in range(2):
        try:
            fd = os.open(path, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600)
        except FileExistsError:
            try:
                with open(path) as f:
                    pid = int(f.read() or 0)
                stale = not _alive(pid) or time.time() - os.path.getmtime(path) > 12 * 3600
            except (OSError, ValueError):
                stale = False
            if not stale:
                return False
            try:
                os.unlink(path)  # two takers can race here; the O_EXCL retry decides
            except OSError:
                pass
            continue
        os.write(fd, str(os.getpid()).encode())
        os.close(fd)
        _held.append(path)
        return True
    return False


def release(port):
    path = os.path.join(_dir(), str(port))
    if path in _held:
        _held.remove(path)
        try:
            os.unlink(path)
        except OSError:
            pass


@atexit.register
def _release_all():
    for path in list(_held):
        try:
            os.unlink(path)
        except OSError:
            pass


def _bindable(port):
    for kind in (socket.SOCK_STREAM, socket.SOCK_DGRAM):
        s = socket.socket(socket.AF_INET, kind)
        if kind == socket.SOCK_STREAM:
            s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)  # as the servers bind: closing connections do not count
        try:
            s.bind(('0.0.0.0', port))
        except OSError:
            return False
        finally:
            s.close()
    return True


def take(port):
    """Claim a fixed port: True when nobody holds it and nothing listens on it (TCP and UDP)."""
    if not _claim(port):
        return False
    if _bindable(port):
        return True
    release(port)
    return False


def take_slot(first, count, wait=300):
    """Claim one of the fixed ports first .. first+count-1 and return its index; waits (up to `wait` seconds) while all
    are held, because the launcher's group ports are a small fixed range that parallel tests share."""
    end = time.monotonic() + wait
    while True:
        for n in range(count):
            if take(first + n):
                return n
        if time.monotonic() > end:
            raise OSError('testports: all of %d..%d stay busy' % (first, first + count - 1))
        time.sleep(1)


def free_port(kind=socket.SOCK_STREAM):
    base = os.environ.get('TEST_PORT_BASE')
    low, span = (int(base), 2000) if base else (20000, 10000)
    rng = random.SystemRandom()
    for _ in range(2000):
        port = low + rng.randrange(span)
        if take(port):
            return port
    raise OSError('testports: no free port in %d-%d' % (low, low + span - 1))
