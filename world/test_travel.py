"""Travel (/coop/travel) on the built server over real UDP relay and HTTP sockets:
two players with Ed25519 keys take tickets, relay tokens and notice tokens, send relay HELLOs
in the same region (area 200), heartbeat their travel states, verify the eligible list, travel
grant coordinates (relay axes x, up, y -> game axes x, y, z up), target notice delivery, and
cooldown refusal (429). Also checks travel=nobody default refusal.

  python3 test_travel.py build/openstrand-server
"""
import http.client
import json
import os
import socket
import struct
import subprocess
import sys
import tempfile
import time


def oracle(ok, what):
    if not ok:
        raise AssertionError('travel socket oracle: ' + str(what))


import os as _os,sys as _sys;_sys.path.insert(0,_os.path.join(_os.path.dirname(_os.path.abspath(__file__)),'..','tools'));import testports as _testports  # race-free ports (tools/testports.py)
def free_port(kind=socket.SOCK_STREAM): return _testports.free_port(kind)


def hello(player, token, seq, area, pos, name):
    return struct.pack(
        '<4sHBBQ32sIIIIB3xiii32sI16sQ',   # the broadcast envelope (version 2): game build, mod build, clock
        b'DSR1', 2, 1, 0, player, token.encode(), seq, 0, 0, area, 1,
        *[int(round(v * 100)) for v in pos], name.encode(), 1, b'test', 1
    )


def start(exe, port, relay, data, *extra):
    p = subprocess.Popen(
        [exe, '--port', str(port), '--relay-port', str(relay), '--prefix', 'trv',
         '--data', data, '--policy', 'public', *extra],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True
    )
    for _ in range(100):
        try:
            socket.create_connection(('127.0.0.1', port), timeout=0.2).close()
            return p
        except OSError:
            time.sleep(0.05)
    p.kill()
    raise AssertionError('openstrand-server did not start')


def signed(exe, key, port, method, call, body=''):
    args = [exe, 'call', '--key', key, '--port', str(port), '--prefix', 'trv', method, call]
    if body:
        args.append(body)
    r = subprocess.run(args, capture_output=True, text=True, timeout=30)
    oracle(r.returncode == 0, (call, r.returncode, r.stdout, r.stderr))
    return json.loads(r.stdout)


def http_call(port, method, path, token, body=None):
    c = http.client.HTTPConnection('127.0.0.1', port, timeout=10)
    try:
        c.request(method, '/trv' + path, body=None if body is None else json.dumps(body),
                  headers={'X-Coop-Token': token})
        r = c.getresponse()
        return r.status, json.loads(r.read() or b'{}')
    finally:
        c.close()


def main():
    exe = os.path.abspath(sys.argv[1])
    with tempfile.TemporaryDirectory(prefix='ds-travel-') as d:
        ka, kb = os.path.join(d, 'ann.key'), os.path.join(d, 'bob.key')
        pub_a = subprocess.run([exe, 'keygen', '--out', ka], capture_output=True, text=True, check=True).stdout.strip()
        pub_b = subprocess.run([exe, 'keygen', '--out', kb], capture_output=True, text=True, check=True).stdout.strip()
        acc_a, acc_b = 'ed25519-' + pub_a, 'ed25519-' + pub_b

        # Default public preset: travel is off (travel=nobody).
        port, relay = free_port(), free_port(socket.SOCK_DGRAM)
        server = start(exe, port, relay, os.path.join(d, 'off.json'))
        try:
            ta = signed(exe, ka, port, 'POST', 'notice-token', json.dumps({'player': acc_a}))['token']
            st, ans = http_call(port, 'GET', '/coop/travel', ta)
            oracle(st == 200 and ans['format'] == 1 and ans['on'] is False and ans['players'] == [], (st, ans))
        finally:
            server.kill()
            server.wait()

        # Enabled: travel=everyone, real UDP relay spots -> HTTP /coop/travel.
        port, relay = free_port(), free_port(socket.SOCK_DGRAM)
        server = start(exe, port, relay, os.path.join(d, 'on.json'), '--policy-set', 'travel=everyone')
        ua = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        ub = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        try:
            signed(exe, ka, port, 'POST', 'ticket', json.dumps({'player': acc_a, 'name': 'Ann'}))
            signed(exe, kb, port, 'POST', 'ticket', json.dumps({'player': acc_b, 'name': 'Bob'}))
            ra = signed(exe, ka, port, 'POST', 'relay-token', json.dumps({'player': acc_a}))
            rb = signed(exe, kb, port, 'POST', 'relay-token', json.dumps({'player': acc_b}))
            ta = signed(exe, ka, port, 'POST', 'notice-token', json.dumps({'player': acc_a}))['token']
            tb = signed(exe, kb, port, 'POST', 'notice-token', json.dumps({'player': acc_b}))['token']
            ida, idb = int(ra['relay_id']), int(rb['relay_id'])

            ua.connect(('127.0.0.1', relay))
            ub.connect(('127.0.0.1', relay))
            # Core/relay axes: (x, y_up, z) -> game axes: (x, z, y_up).
            for seq in range(1, 5):
                ua.send(hello(ida, ra['token'], seq, 200, (10.0, 5.0, 20.0), 'Ann'))
                ub.send(hello(idb, rb['token'], seq, 200, (120.0, 35.0, 240.0), 'Bob'))
                time.sleep(0.35)

            st_a, _ = http_call(port, 'POST', '/coop/travel', ta, {'play': True, 'vehicle': False, 'cases': 0})
            st_b, _ = http_call(port, 'POST', '/coop/travel', tb, {'play': True, 'vehicle': False, 'cases': 0})
            oracle(st_a == 200 and st_b == 200, (st_a, st_b))

            st, listed = http_call(port, 'GET', '/coop/travel', ta)
            oracle(st == 200 and listed['on'] is True and listed['players'] == [{'id': str(idb), 'name': 'Bob'}],
                   (st, listed))

            st, grant = http_call(port, 'POST', '/coop/travel', ta,
                                  {'play': True, 'vehicle': False, 'cases': 0, 'target': str(idb)})
            oracle(st == 200 and grant['target'] == str(idb) and grant['area'] == 200 and grant['cases'] == 0
                   and abs(grant['x'] - 120.0) < 0.05 and abs(grant['y'] - 240.0) < 0.05
                   and abs(grant['z'] - 35.0) < 0.05, (st, grant))

            st, news = http_call(port, 'GET', '/coop/travel', tb)
            oracle(st == 200 and news['news'] == ['Ann is travelling to you.'], (st, news))

            st, again = http_call(port, 'POST', '/coop/travel', ta,
                                  {'play': True, 'vehicle': False, 'cases': 0, 'target': str(idb)})
            oracle(st == 429, (st, again))
        finally:
            ua.close()
            ub.close()
            server.kill()
            server.wait()
    print('travel socket test passed')


if __name__ == '__main__':
    main()
