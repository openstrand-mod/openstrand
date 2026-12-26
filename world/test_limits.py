"""Limits per address over real sockets (README, "Limits per address"): the built server with small limits applied to
loopback. Connections at once per address, the request rate (429), a block after too many unknown paths and its end,
a request that drips its bytes is cut off, and the admin's signed call (keygen, call) with kick and ban through it.
Then the strict request framing (common/http.h): a second Content-Length, a length that is not digits and a header line
without a colon end the connection unanswered; and with every --max-connections place held by idle connections, a new
connection takes the place of the one idle longest, and the per-address gate comes before that cap (MUTANT_GATE_ORDER). The drip, loose-framing and no-eviction mutants
(MUTANT_GATE_DRIP, MUTANT_HTTP_SERVER_LOOSE, MUTANT_CONN_EVICT) must fail their checks.

usage: test_limits.py build/openstrand-server"""
import json, os, socket, subprocess, sys, tempfile, threading, time
from pathlib import Path

ROOT = Path(__file__).resolve().parent


import os as _os,sys as _sys;_sys.path.insert(0,_os.path.join(_os.path.dirname(_os.path.abspath(__file__)),'..','tools'))
import servertest  # tools/servertest.py: race-free ports (tools/testports.py), the server's start-up and its calls
from servertest import free_port


def request(sock, path, method='GET', body=b''):
    sock.sendall(f'{method} {path} HTTP/1.1\r\nHost: x\r\nContent-Length: {len(body)}\r\n\r\n'.encode() + body)
    data = b''
    while b'\r\n\r\n' not in data:
        chunk = sock.recv(4096)
        if not chunk: return 0, b''
        data += chunk
    head, rest = data.split(b'\r\n\r\n', 1)
    length = 0
    for row in head.split(b'\r\n')[1:]:
        name, _, value = row.partition(b':')
        if name.strip().lower() == b'content-length': length = int(value)
    while len(rest) < length:
        chunk = sock.recv(4096)
        if not chunk: break
        rest += chunk
    return int(head.split()[1]), rest


def connect(port):
    s = socket.create_connection(('127.0.0.1', port), timeout=5); return s


def served(port, path='/k3y/coop/policy'):
    """One request on a new connection: its status, or 0 when the server closed it without an answer."""
    try:
        with connect(port) as s: return request(s, path)[0]
    except OSError:
        return 0


def start(exe, port, data, extra=()):
    return servertest.start(exe, '--port', str(port), '--data', data, '--prefix', 'k3y', '--limit-loopback',
                            '--ip-connections', '3', '--ip-rate', '5', '--ip-burst', '10', '--ip-strikes', '5',
                            '--ip-block', '3', '--request-seconds', '2', *extra, port=port)


def drip_cut(port):
    """True when the server ends a request that drips one byte every 0.4 s within the request time (2 s here)."""
    s = connect(port); s.settimeout(0.2)
    began = time.time(); text = b'GET /k3y/coop/policy HTTP/1.1\r\nHost: x\r\nX-Slow: ' + b'a' * 200
    for b in text:
        try:
            s.sendall(bytes([b]))
            if s.recv(1) == b'': s.close(); return time.time() - began < 4.5
        except socket.timeout: pass
        except OSError: s.close(); return time.time() - began < 4.5
        time.sleep(0.2)
        if time.time() - began > 6: break
    s.close(); return False


def refused(port, head):
    """True when the server ends a request with this head unanswered."""
    try:
        with connect(port) as s:
            s.sendall(head); s.settimeout(3)
            return s.recv(100) == b''
    except OSError:
        return True


def framing_strict(port):
    """A second Content-Length, a length that is not digits, a header line without a colon: each refused."""
    good = refused(port, b'GET /k3y/coop/policy HTTP/1.1\r\nHost: x\r\n\r\n')
    return (not good and refused(port, b'POST /k3y/coop/policy HTTP/1.1\r\nContent-Length: 2\r\nContent-Length: 0\r\n\r\n{}')
            and refused(port, b'POST /k3y/coop/policy HTTP/1.1\r\nContent-Length: +2\r\n\r\n{}')
            and refused(port, b'GET /k3y/coop/policy HTTP/1.1\r\nHost x\r\n\r\n'))


def idle_gives_place(port):
    """Three places (--max-connections 3), all held by connections that sent nothing: a fourth is served, and the one
    idle longest has been closed."""
    held = [connect(port) for _ in range(3)]
    time.sleep(0.3)
    code = served(port)
    held[0].settimeout(2)
    try: first_closed = held[0].recv(1) == b''
    except OSError: first_closed = True
    for h in held: h.close()
    return code == 200 and first_closed


def from_address(port, last):
    """A connection whose source address is 127.0.0.LAST (Linux takes all of 127/8 for its own)."""
    return socket.create_connection(('127.0.0.1', port), timeout=5, source_address=('127.0.0.%d' % last, 0))


def gate_before_cap(port):
    """Six places (--max-connections 6, two per address), all held idle by three addresses. One of them asks for a
    third: the per-address gate turns it away and no other address's idle connection is sent away for it (the oldest,
    the first address's, still answers); then a fourth address is served in the place of the one idle longest."""
    held = {a: [from_address(port, a) for _ in range(2)] for a in (2, 3, 4)}
    time.sleep(0.3)
    flood = from_address(port, 4)
    flood.settimeout(2)
    try: refused_flood = flood.recv(1) == b''
    except OSError: refused_flood = True
    flood.close()
    try: oldest_alive = request(held[2][0], '/k3y/coop/policy')[0] == 200
    except OSError: oldest_alive = False
    try:
        with from_address(port, 5) as s: new_served = request(s, '/k3y/coop/policy')[0] == 200
    except OSError: new_served = False
    for hs in held.values():
        for h in hs: h.close()
    return refused_flood and oldest_alive and new_served


def idle_ends(port):
    """--idle-seconds 1: a connection that sends nothing is ended by the server within a few seconds."""
    with connect(port) as s:
        s.settimeout(4); began = time.time()
        try: return s.recv(1) == b'' and time.time() - began < 3.5
        except OSError: return False


def mutant(macro, d):
    """The server built with -DMUTANT_<macro> (the objects of the normal build reused where the macro is not seen)."""
    exe = os.path.join(d, 'openstrand-server-' + macro.lower())
    mono = [str(ROOT / '../vendor/monocypher' / f) for f in ('monocypher.c', 'monocypher-ed25519.c')]
    cache = [sys.executable, '-B', str(ROOT / '../tools/objcache.py')] if os.name == 'posix' else []
    subprocess.run([*cache, 'g++', '-std=c++17', '-O1', '-pthread', '-DMUTANT_' + macro,
                    *[str(ROOT / f) for f in ('../directory/protocol.cpp', '../directory/http.cpp', 'main.cpp', 'persist.cpp', 'front.cpp', 'travel.cpp', 'dashboard.cpp','api.cpp', 'link_events.cpp', 'link.cpp', 'world.cpp','../common/characters.cpp', 'stats.cpp', 'collections.cpp', 'collection.cpp', 'relay.cpp','voice.cpp',
                                              'identity.cpp', 'signatures.cpp', 'challenges.cpp', 'jobs.cpp', 'crews.cpp', 'job_document.cpp', 'passers.cpp', '../mod/passers.cpp', 'places.cpp', '../mod/places.cpp', '../mod/jobs.cpp', '../mod/raid.cpp', '../mod/picks.cpp', '../mod/route.cpp')], *mono, '-o', exe], check=True)
    return exe


def main():
    exe = os.path.abspath(sys.argv[1])
    failures = []
    def check(ok, what):
        print(('ok   ' if ok else 'FAIL ') + what, flush=True)
        if not ok: failures.append(what)
    with tempfile.TemporaryDirectory() as d:
        port = free_port(); server = start(exe, port, os.path.join(d, 'world.json'),
                                           ['--policy', 'public'])
        try:
            # Connections at once: three held, the fourth is closed unanswered; one freed lets the next in.
            # (The start's readiness probe holds a place until its thread has seen it close: wait for that.)
            time.sleep(1)
            held = [connect(port) for _ in range(3)]
            codes = [request(h, '/k3y/coop/policy')[0] for h in held]
            check(codes == [200] * 3, f'three connections from one address are served ({codes})')
            fourth = served(port)
            check(fourth == 0, f'a fourth connection from one address is closed ({fourth})')
            held.pop().close(); time.sleep(0.2)
            check(served(port) == 200, 'a freed place takes the next connection')
            for h in held: h.close()
            time.sleep(1.5)
            # Rate: the burst of 10 on one keep-alive connection, then 429 and the connection ends.
            with connect(port) as s:
                statuses = []
                for _ in range(20):
                    code, _ = request(s, '/k3y/coop/policy'); statuses.append(code)
                    if code != 200: break
            check(statuses.count(200) >= 9 and statuses[-1] == 429, f'over the rate: 429 ({statuses})')
            time.sleep(2.5)
            check(served(port) == 200, 'the rate comes back')
            # The admin's signed call, on the same server: keygen, then a call the owner key makes and one it may not.
            key = os.path.join(d, 'owner.key')
            made = subprocess.run([exe, 'keygen', '--out', key], capture_output=True, text=True)
            check(made.returncode == 0 and len(made.stdout.strip()) == 64 and (os.stat(key).st_mode & 0o777) == 0o600,
                  'keygen writes a private key file and prints the public half')
            again = subprocess.run([exe, 'keygen', '--out', key], capture_output=True, text=True)
            check(again.returncode == 1, 'keygen never overwrites a key')
            call = lambda *a: subprocess.run([exe, 'call', '--key', key, '--port', str(port), '--prefix', 'k3y', *a],
                                             capture_output=True, text=True)
            not_owner = call('GET', 'owner/players')
            check(not_owner.returncode == 3, 'a key that is not the owner\'s is refused')
            time.sleep(2.5)
        finally:
            server.kill(); server.wait()
        # The same world with that key as the owner's.
        pub = made.stdout.strip()
        server = start(exe, port, os.path.join(d, 'world.json'), ['--owner', pub])
        try:
            players = call('GET', 'owner/players')
            check(players.returncode == 0 and json.loads(players.stdout)['players'] == [], 'the owner\'s key lists the players')
            unknown = call('POST', 'owner/ban', '{"player":"zygo_nobody","ban":"yes"}')
            check(unknown.returncode == 3, 'a ban of nobody is refused')
            wrong = subprocess.run([exe, 'call', '--key', key, '--port', str(port), '--prefix', 'nope', 'GET', 'owner/players'],
                                   capture_output=True, text=True)
            check(wrong.returncode == 3, 'a wrong prefix finds no server')
            time.sleep(2.5)
            # Unknown paths: the fifth 404 in a minute blocks the address for 3 s (the wrong prefix above was the
            # first), then it is let in again.
            codes = [served(port, '/guess%d/coop/policy' % i) for i in range(4)]
            check(codes == [404] * 4, f'unknown paths answer 404 ({codes})')
            check(served(port) == 0, 'then the address is blocked')
            time.sleep(3.5)
            check(served(port) == 200, 'the block ends')
            check(drip_cut(port), 'a request that drips its bytes is cut off')
            check(framing_strict(port), 'a second Content-Length, a length not in digits, a line without a colon: refused')
            log = ''
        finally:
            server.kill(); log = server.communicate()[0]
        check('blocked: too many requests for paths' in log, 'the block is logged')
        # Every place held by idle connections: the one idle longest gives its place (review X5).
        server = start(exe, port, os.path.join(d, 'world3.json'), ['--max-connections', '3', '--ip-connections', '0'])
        try:
            time.sleep(1)
            check(idle_gives_place(port), 'with every place held idle, a new connection is served in the place of the one idle longest')
        finally:
            server.kill(); server.wait()
        # Several addresses hold the places idle: the gate comes before the cap, and a new address is still served.
        server = start(exe, port, os.path.join(d, 'world4.json'), ['--max-connections', '6', '--ip-connections', '2'])
        try:
            time.sleep(1)
            check(gate_before_cap(port), 'three addresses holding every place idle: a third connection of one is refused without sending another address\'s away, a new address is served')
        finally:
            server.kill(); server.wait()
        server = start(exe, port, os.path.join(d, 'world5.json'), ['--idle-seconds', '1', '--request-seconds', '30'])
        try:
            time.sleep(1)
            check(idle_ends(port), '--idle-seconds ends a connection that sent nothing')
        finally:
            server.kill(); server.wait()
        # The mutants, built side by side: without the request deadline the drip is not cut off; with the old loose
        # framing a second Content-Length is taken; without eviction idle connections lock the next one out.
        built = {}
        def build(macro): built[macro] = mutant(macro, d)
        threads = [threading.Thread(target=build, args=(m,)) for m in ('GATE_DRIP', 'HTTP_SERVER_LOOSE', 'CONN_EVICT', 'GATE_ORDER')]
        for t in threads: t.start()
        for t in threads: t.join()
        for macro, probe, extra in (('GATE_DRIP', drip_cut, []), ('HTTP_SERVER_LOOSE', framing_strict, []),
                                    ('CONN_EVICT', idle_gives_place, ['--max-connections', '3', '--ip-connections', '0']),
                                    ('GATE_ORDER', gate_before_cap, ['--max-connections', '6', '--ip-connections', '2'])):
            server = start(built[macro], port, os.path.join(d, 'world-' + macro + '.json'), extra)
            try:
                time.sleep(1)
                survived = probe(port)
            finally:
                server.kill(); server.wait()
            check(not survived, 'KILLED MUTANT_' + macro)
    if failures: print(f'{len(failures)} limits checks failed'); sys.exit(1)
    print('limits over sockets: ok')


main()
