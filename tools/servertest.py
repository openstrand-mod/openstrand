#!/usr/bin/env python3
"""servertest: the one harness every socket test uses to start and talk to the built `openstrand-server`.

    import servertest                                         # tests outside tools/ put ../tools on sys.path first
    server = servertest.start(exe, '--port', str(port), ...)  # a running process: its 'listening' line was read
    servertest.wait_ready(process)                            # for a process the test started itself
    servertest.stop(process)                                  # kill and reap
    servertest.terminate(process)                             # terminate, kill after 10 s
    status, body = servertest.call(port, 'POST', '/coop/x', {'k': 1}, prefix='w46')
    oracle = servertest.oracle_for('my-test')                 # oracle(ok, what) raises AssertionError('my-test oracle: ...')
    servertest.until(lambda: ..., seconds=20)                 # poll a condition (True), or wait_for(predicate) for its result
    code, text = servertest.run(exe, 'export', '--data', f)   # an offline command of the server
    servertest.wait_port(port)                                # poll until something accepts TCP connections
    s = servertest.Server(exe, port, '--prefix', 'w46', '--data', path)   # start / stop / restart / call / gate
    port = servertest.free_port(); servertest.free_port(socket.SOCK_DGRAM)
    port = servertest.group_port()                            # one of the launcher's group ports (49100 and up)

The ports come from tools/testports.py (race-free between tests that run side by side). Readiness is the line
"listening ..." on the server's first output lines; a server that does not say it within `timeout` seconds is killed and
the wait raises AssertionError('<what> did not start'), so a broken build ends a test instead of hanging it. A server that
still runs when the test's process ends (a check failed before the test reached its `finally`) is ended with it.
"""
import atexit
import http.client
import json
import re
import socket
import subprocess
import sys
import threading
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import testports  # noqa: E402

free_port = testports.free_port
take = testports.take
take_slot = testports.take_slot


def group_port():
    """A free port among the launcher's group ports (49100 and up, TCP and UDP), claimed against the other tests running at the same time."""
    return 49100 + take_slot(49100, 15)


_running = []


def _started(process):
    """Notes a server so that it ends with this process, whatever the test does."""
    _running[:] = [p for p in _running if p.poll() is None]
    _running.append(process)
    return process


@atexit.register
def _end_running():
    for process in _running:
        if process.poll() is None:
            stop(process)


def wait_ready(process, what='openstrand-server', lines=8, timeout=60):
    """Reads the server's output until a line says 'listening' (at most `lines` lines) and returns that line. The
    process is killed when it has not said it after `timeout` seconds."""
    timer = threading.Timer(timeout, process.kill)
    timer.start()
    try:
        for _ in range(lines):
            line = process.stdout.readline()
            if 'listening' in line:
                return line
            if not line:
                break
    finally:
        timer.cancel()
    raise AssertionError('%s did not start' % what)


_DERIVED = object()


def start(exe, *args, env=None, what='openstrand-server', ready=True, merge=True, port=None, stdout=subprocess.PIPE,
          stderr=_DERIVED, **popen):
    """Starts the server with its output piped (text; stderr merged into it unless merge=False, or given as stderr=)
    and, unless ready=False, waits for it: for the 'listening' line, or, when `port` is given, until that TCP port
    accepts connections (use it when the output goes to a file or nowhere: stdout=file). A server that is not ready is
    killed and AssertionError raised, with its stderr in the message when that is piped and it has exited."""
    if stderr is _DERIVED:
        stderr = subprocess.STDOUT if merge else None
    process = _started(subprocess.Popen([str(exe), *args], stdout=stdout, stderr=stderr, text=True, env=env, **popen))
    if ready:
        try:
            if port is None:
                wait_ready(process, what)
            else:
                assert wait_port(port, process=process), '%s did not start' % what
        except AssertionError as e:
            detail = ''
            if stderr == subprocess.PIPE and process.poll() is not None:
                detail = ': ' + process.stderr.read()
            stop(process)
            raise AssertionError(str(e) + detail)
    return process


def stop(process):
    """Kills the process and waits for it (a process that is None or already gone is fine)."""
    if process is not None:
        process.kill()
        process.wait()


def terminate(process, timeout=10):
    """Asks the process to end; kills it when it has not ended after `timeout` seconds."""
    process.terminate()
    try:
        process.wait(timeout=timeout)
    except subprocess.TimeoutExpired:
        process.kill()
        process.wait()


def run(exe, *args, timeout=30):
    """An offline command of the server (export, import, ...) to its end: (exit code, stdout + stderr)."""
    r = subprocess.run([str(exe), *args], capture_output=True, text=True, timeout=timeout)
    return r.returncode, r.stdout + r.stderr


def helper_output(argv, timeout=60):
    """Runs a launcher helper that prints `key value` lines: (exit code, stderr, {key: [values, ...]})."""
    r = subprocess.run([str(a) for a in argv], capture_output=True, text=True, timeout=timeout)
    out = {}
    for line in r.stdout.splitlines():
        key, _, value = line.partition(' ')
        out.setdefault(key, []).append(value)
    return r.returncode, r.stderr, out


def oracle_for(label, say=False):
    """A checker `oracle(ok, what)` that raises AssertionError('<label> oracle: <what>'); say=True also prints the message
    to stderr at once (a mutant whose shutdown throws ends the process before the exception is printed)."""
    def oracle(ok, what):
        if not ok:
            message = label + ' oracle: ' + str(what)
            if say:
                print(message, file=sys.stderr, flush=True)
            raise AssertionError(message)
    return oracle


def until(test, seconds=20, step=.1, tolerate=()):
    """True once test() holds (checked a last time at the end); exceptions listed in `tolerate` count as not yet."""
    def ready():
        try:
            return bool(test())
        except tolerate:
            return False
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if ready():
            return True
        time.sleep(step)
    return ready()


def wait_for(predicate, seconds=20):
    """The first true result of predicate() (OSError and ValueError count as not yet); AssertionError after `seconds`."""
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        try:
            result = predicate()
            if result:
                return result
        except (OSError, ValueError):
            pass
        time.sleep(.05)
    raise AssertionError('service did not become ready')


def wait_port(port, seconds=20, process=None):
    """True once something accepts TCP connections on 127.0.0.1:port (False early when `process` has ended)."""
    def up():
        try:
            socket.create_connection(('127.0.0.1', port), timeout=1).close()
            return True
        except OSError:
            return False
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if up():
            return True
        if process is not None and process.poll() is not None:
            return False
        time.sleep(.05)
    return up()


def call(port, method, path, body=None, headers=None, prefix='', timeout=10, raw=False):
    """One HTTP request to the server on loopback. `body` is sent as JSON unless it is already text or bytes (raw=True
    sends it as given). Returns (status, parsed JSON of the answer; {} when it is empty)."""
    h = http.client.HTTPConnection('127.0.0.1', port, timeout=timeout)
    try:
        if body is not None and not raw and not isinstance(body, (str, bytes)):
            body = json.dumps(body)
        h.request(method, ('/' + prefix if prefix else '') + path, body=body, headers=headers or {})
        r = h.getresponse()
        return r.status, json.loads(r.read() or b'{}')
    finally:
        h.close()


def _assert(ok, what):
    assert ok, what


class Server:
    """One server process: `exe --port PORT *args`, started with start() (again after stop()), reached with call().
    The first arguments are fixed; `extra` (a list a test may set) and start(*more) add to them for this run. `check(ok, what)` is what the helpers
    (sign_in, gate) assert with; a test passes its oracle. ready='listening' (the default) waits for
    the 'listening' line on its output; ready='port' starts it with its output discarded and waits for the TCP port; ready=None only starts it (the test waits)."""

    def __init__(self, exe, port, *args, prefix='', timeout=10, what='openstrand-server', ready='listening', check=None):
        self.check = check or _assert
        self.exe, self.port, self.args, self.prefix, self.timeout, self.what, self.ready = str(exe), port, list(args), prefix, timeout, what, ready
        self.extra = []     # arguments a test sets for the next start()
        self.process = None

    def start(self, *more, **popen):
        argv = ['--port', str(self.port), *self.args, *self.extra, *more]
        if self.ready in ('port', None):
            self.process = _started(subprocess.Popen([self.exe, *argv], stdout=subprocess.DEVNULL, **popen))
            if self.ready == 'port':
                assert wait_port(self.port), '%s did not start' % self.what
        else:
            self.process = start(self.exe, *argv, what=self.what, **popen)
        return self.process

    def stop(self):
        stop(self.process)
        self.process = None

    def call(self, method, path, body=None, headers=None):
        return call(self.port, method, path, body, headers, prefix=self.prefix, timeout=self.timeout)

    def sign_in(self, name, display=None):
        """The game's sign-in (/k/NAME/auth/ds): (session token, user id)."""
        status, auth = self.call('GET', '/k/%s/auth/ds?provider=steam&display_name=%s&code=00' % (name, display or name))
        self.check(status == 200, auth)
        return auth['session']['token'], auth['user']['id']

    def gate(self, session, name, body):
        """One game-API call (/gate/e/NAME) as the signed-in player."""
        status, out = self.call('POST', '/gate/e/' + name, body, {'Authorization': 'Bearer ' + session})
        self.check(status == 200, (name, out))
        return out


def server_sources():
    """Every source of the server, as world/Makefile lists them (SERVER_SOURCES): a test that builds a mutant of it keeps no list of its own."""
    world = Path(__file__).resolve().parent.parent / 'world'
    line = re.search(r'^SERVER_SOURCES := (.*)$', (world / 'Makefile').read_text(encoding='utf-8'), re.M)[1].replace('$(MONO)', '../vendor/monocypher/monocypher.c ../vendor/monocypher/monocypher-ed25519.c')
    assert '$' not in line, 'an unknown variable in SERVER_SOURCES: ' + line
    return [str(world / f) for f in line.split()]
