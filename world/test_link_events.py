"""Two actual servers, stand-in broadcast players, events and filtered structures together; no game or Windows code.
The same relay ids on both homes remain distinct. Directional event filters, local policy/party authority,
structure-level id translation, a wrong key, expiry, and a restart are read back through the mod's real HTTP APIs.
"""
import http.client
import json
import os
import re
import socket
import subprocess
import sys
import tempfile
import time

exe, swarm = sys.argv[1:3]
KEY = 'north-south-events-key'


import os as _os, sys as _sys; _sys.path.insert(0, _os.path.join(_os.path.dirname(_os.path.abspath(__file__)), '..', 'tools'))
import testports as _testports  # race-free ports (tools/testports.py)
def port(kind=socket.SOCK_STREAM):
    return _testports.free_port(kind)


def until(test, seconds=15):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if test():
            return True
        time.sleep(.1)
    return test()


def level_key(online_id):
    h = 1469598103934665603
    for c in online_id.encode():
        h = ((h ^ c) * 1099511628211) & ((1 << 64) - 1)
    return h & ((1 << 52) - 1)


class Server:
    def __init__(self, folder, name):
        self.name, self.port, self.relay = name, port(), port(socket.SOCK_DGRAM)
        self.log = os.path.join(folder, name + '.log')
        self.data = os.path.join(folder, name + '.json')
        self.process = None
        self.args = []

    def start(self):
        self.process = subprocess.Popen([exe, '--port', str(self.port), '--relay-port', str(self.relay),
                                         '--prefix', 'secret', '--data', self.data, '--log', self.log,
                                         '--ip-rate', '1000', *self.args], stdout=subprocess.DEVNULL)

        def up():
            try:
                with socket.create_connection(('127.0.0.1', self.port), timeout=1):
                    return True
            except OSError:
                return False
        assert until(up), self.name + ' failed to start'

    def stop(self):
        if self.process:
            self.process.kill()
            self.process.wait()
            self.process = None

    def call(self, method, path, body=None, headers=None):
        c = http.client.HTTPConnection('127.0.0.1', self.port, timeout=10)
        try:
            c.request(method, '/secret' + path, json.dumps(body) if body is not None else None, headers or {})
            r = c.getresponse()
            return r.status, json.loads(r.read() or b'{}')
        finally:
            c.close()

    def player(self):
        status, d = self.call('GET', f'/k/{self.name}/auth/ds?provider=steam&display_name=Sam&code=00')
        assert status == 200, d
        self.session = d['session']['token']
        status, d = self.call('POST', '/coop/notice-token', {'player': self.name})
        assert status == 200, d
        self.token = d['token']

    def gate(self, name, body):
        status, d = self.call('POST', '/gate/e/' + name, body, {'Authorization': 'Bearer ' + self.session})
        assert status == 200, (name, status, d)
        return d

    def say(self, kind, key, value=1, **extra):
        return self.call('POST', '/coop/events', dict(kind=kind, key=key, value=value, **extra), {'X-Coop-Token': self.token})[0]

    def read(self):
        status, d = self.call('GET', '/coop/events', headers={'X-Coop-Token': self.token})
        assert status == 200, d
        return d['events']

    def has(self, kind, key, value=1):
        return any(e['kind'] == kind and e['key'] == key and e['value'] == value for e in self.read())


for wrong in (['--link-events-import', 'all'],
              ['--link', 'south', '--link-key', KEY, '--link-events-import', 'all'],
              ['--link', 'south', '--link-key', KEY, '--link-events-export', 'unknown'],
              ['--link', 'south', '--link-key', KEY, '--link-events-export', 'rain,rain'],
              ['--link', 'south', '--link-key', KEY, '--link-signals', 'yes'],
              ['--relay-port', '1', '--link', 'south', '--link-key', KEY, '--link-presence', 'yes', '--link-signals', 'maybe']):
    r = subprocess.run([exe, '--port', '1', *wrong], capture_output=True, timeout=20)
    assert r.returncode == 2, (wrong, r.returncode)

with tempfile.TemporaryDirectory() as folder:
    a, b = Server(folder, 'north'), Server(folder, 'south')
    a.args = ['--link', 'south', '--link-key', KEY, '--link-url', f'http://127.0.0.1:{b.port}/secret',
              '--link-every', '1', '--link-presence', 'yes', '--link-relay', f'127.0.0.1:{b.relay}', '--link-signals', 'yes',
              '--link-export', 'types=ladder', '--link-import', 'all',
              '--link-events-export', 'all', '--link-events-import', 'all']
    b.args = ['--link', 'north', '--link-key', KEY, '--link-url', f'http://127.0.0.1:{a.port}/secret',
              '--link-every', '1', '--link-presence', 'yes', '--link-signals', 'yes', '--link-export', 'all', '--link-import', 'areas=226',
              '--link-events-export', 'camp,mule,rain,order,unit', '--link-events-import', 'mule,level,order,unit']
    children = []
    try:
        a.start()
        b.start()
        a.player()
        b.player()
        # The real broadcast stand-in speaks the same protocol as the mod, with the same ids on both homes.
        for server in (a, b):
            children.append(subprocess.Popen([swarm, '--relay', f'127.0.0.1:{server.relay}', '--mode', 'broadcast',
                                              '--key', 'secret', '--count', '1', '--centre', '0', '0', '20',
                                              '--radius', '1', '--seconds', '8', '--names', '--pings'],
                                             stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True))
        ladder = a.gate('createObject', dict(t='l', q=226, px=1, py=2, pz=3))['id']
        a.gate('createObject', dict(t='l', q=227, px=200, py=2, pz=3))  # B's import filter drops the area
        a.gate('createObject', dict(t='e', q=226, px=400, py=2, pz=3))  # A's export filter drops the kind
        assert until(lambda: len(b.gate('findQpidObjects', {'q': 226})['n']['oa']) == 1)
        imported = b.gate('findQpidObjects', {'q': 226})['n']['oa'][0]['id']
        assert imported != ladder and b.gate('findQpidObjects', {'q': 227})['n']['oa'] == []
        assert a.say('mule', 100) == 200 and a.say('camp', 101) == 200
        assert b.say('rain', 102) == 200 and b.say('gazer', 103) == 200
        assert a.say('level', level_key(ladder), 3) == 200
        assert until(lambda: b.has('mule', 100) and b.has('level', level_key(imported), 3))
        assert until(lambda: a.has('rain', 102))
        assert not b.has('camp', 101) and not a.has('gazer', 103)  # import and export filters each hold
        assert a.say('order', 200, party=123456, place=[1, 2, 3]) == 200
        assert until(lambda: b.has('order', 200))
        assert b.say('order', 200, 3, party=123456) == 403  # only the home leader may fail it
        assert b.say('unit', 201, party=123456, data=[9999999999, 100, .5]) == 200
        assert b.say('order', 200, 2, party=123456) == 200
        assert until(lambda: a.has('unit', 201) and a.has('order', 200, 2))
        assert b.say('mule', 100, 9) == 200
        assert not b.has('mule', 100)  # a peer cannot replace south's own record
        ask = dict(format=1, server='third', after=0)
        for headers in ({}, {'Authorization': 'Link wrong-key'}, {'Authorization': 'Bearer ' + a.session}):
            assert a.call('POST', '/link/events', ask, headers)[0] == 404
        assert a.call('POST', '/link/events', ask, {'Authorization': 'Link ' + KEY})[0] == 200
        for p, home in zip(children, ('south', 'north')):
            out, err = p.communicate(timeout=38)
            assert p.returncode == 0 and 'online=1/1 near=1 live=1' in out, (out, err)
            assert re.search(r'SWARM name id=\d+ "Sam 1001 · ' + home + '"', out), out
            # Pings cross the link both ways: the stand-in of the other server, under his id here, with his home's name.
            assert re.search(r'SWARM signal id=1001 from=\d+ name="Sam 1001 · ' + home + '" kind=ping', out), out
        # Source restart loses ephemeral events, but objects and the source identity remain. The next full snapshot
        # removes that source's records; south's own events remain available to north after it returns.
        a.stop()
        a.start()
        a.player()
        assert until(lambda: not b.has('level', level_key(imported), 3))
        assert until(lambda: a.has('rain', 102))
    finally:
        for p in children:
            if p.poll() is None:
                p.kill()
                p.wait()
        a.stop()
        b.stop()
print('linked co-op sockets: presence, pings, events, filtered structures, authority and restart passed')
