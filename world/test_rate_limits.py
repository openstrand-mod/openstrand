"""Account limits through the built server's socket peer plumbing. No game clients.

usage: test_rate_limits.py build/openstrand-server
"""
import http.client
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / 'tools'))
import servertest
from servertest import free_port


def request(port, account, source='127.0.0.1'):
    conn = http.client.HTTPConnection('127.0.0.1', port, timeout=3, source_address=(source, 0))
    try:
        conn.request('GET', '/secret/k/' + account + '/auth/ds')
        reply = conn.getresponse()
        reply.read()
        return reply.status
    finally:
        conn.close()


def run(exe, folder, name, flags, check):
    port = free_port()
    server = servertest.start(exe, '--port', str(port), '--data', str(Path(folder) / (name + '.json')),
                              '--prefix', 'secret', '--no-ip-limits', *flags,
                              stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, port=port)
    try:
        check(port)
    finally:
        server.kill()
        server.wait()
        server.stderr.close()


def players(port):
    assert request(port, 'a') == 200
    assert request(port, 'a', '127.0.0.2') == 200
    assert request(port, 'a', '127.0.0.3') == 429, 'one account shares a bucket across socket peers'
    assert request(port, 'b') == 200, 'another account has its own bucket'
    time.sleep(1.1)
    assert request(port, 'a') == 200, 'account allowance refills'


def accounts(port):
    assert request(port, 'a') == 200
    assert request(port, 'a') == 200, 'returning accounts use no creation slots'
    assert request(port, 'b') == 200
    assert request(port, 'c') == 429
    conn = http.client.HTTPConnection('127.0.0.1', port, timeout=3)
    try:
        conn.request('POST', '/secret/coop/job-token', '{"player":"job-account","publish":false}')
        reply = conn.getresponse()
        reply.read()
        assert reply.status == 429, 'job-token creation shares the same address cap'
    finally:
        conn.close()
    assert request(port, 'a') == 200
    assert request(port, 'c', '127.0.0.2') == 200, 'creation caps use the socket peer'
    time.sleep(2.1)
    assert request(port, 'd') == 200, 'creation window expires'


def exempt(port):
    for i in range(5):
        assert request(port, 'a') == 200
        assert request(port, 'b' + str(i)) == 200


def main():
    exe = str(Path(sys.argv[1]).resolve())
    with tempfile.TemporaryDirectory() as folder:
        run(exe, folder, 'players', ['--limit-loopback', '--policy-set', 'player_rate=1',
                                    '--policy-set', 'player_burst=2'], players)
        run(exe, folder, 'accounts', ['--limit-loopback', '--policy-set', 'player_rate=0',
                                     '--policy-set', 'new_accounts=2', '--policy-set', 'account_window=2'], accounts)
        run(exe, folder, 'exempt', ['--policy-set', 'player_rate=1', '--policy-set', 'player_burst=1',
                                   '--policy-set', 'new_accounts=1'], exempt)
    print('account limits over sockets: ok')


if __name__ == '__main__':
    main()
