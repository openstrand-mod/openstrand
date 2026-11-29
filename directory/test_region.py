#!/usr/bin/env python3
"""Game-free integration of region scaling: one directory and four servers on loopback. Three servers are in one
region (two of them in a region group, one not), a fourth is in another region with the same group. Checks that the
directory places new players on a server of the asked region only, the least full first, and keeps a peer on the
server it was given; that the two grouped servers of the region find each other through the directory and form a
presence link (the other two get none); and that a player of one sees a player of the other, named after the
other server. Players are written byte by byte as in world/test_presence.py (layout in core/broadcast.h)."""
import json
import math
import os
import pathlib
import select
import socket
import struct
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / 'tools'))
import testports

GAME, BUILD, TOKEN = 13300582, bytes(range(0xa0, 0xb0)), b'abc'
DOT = ' · '


def get(port, path):
    try:
        with urllib.request.urlopen(f'http://127.0.0.1:{port}{path}', timeout=5) as reply:
            return reply.status, json.loads(reply.read())
    except urllib.error.HTTPError as error:
        return error.code, None


def until(what, seconds):
    end = time.time() + seconds
    while time.time() < end:
        try:
            if what():
                return True
        except (OSError, ValueError):
            pass
        time.sleep(.1)
    return what()


def name_blob(text):
    s = text.encode()[:36]
    total = (len(s) + 8) // 9
    out = bytes([max(total, 1)])
    for k in range(max(total, 1)):
        c = (s[9 * k:9 * k + 9] + bytes(9))[:9]
        item = int.from_bytes(c[:4], 'little')
        ref = k | total << 4 | int.from_bytes(c[4:9], 'little') << 8
        out += struct.pack('<BIQ', 10, item, ref) + bytes(14)
    return out


class Player:
    def __init__(self, ident, name, position, relay):
        self.id, self.name, self.position = ident, name, position
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.connect(('127.0.0.1', relay))
        self.sock.setblocking(False)
        self.sequence = self.stream = self.ack = self.published = self.stamp = self.next_hello = 0
        self.sent, self.offset, self.near, self.stated = {}, None, {}, False

    def place(self, now):
        a = now / 1000 * .75
        x, y, z = self.position
        return x + 2 * math.cos(a), y, z + 2 * math.sin(a)

    def hello(self, now):
        self.sequence += 1
        t0 = int(now)
        self.sent[self.sequence] = t0
        x = [int(round(v * 100)) for v in self.place(now)]
        self.sock.send(struct.pack('<4sHBBQ32sIIIIB3xiii32s', b'DSR1', 2, 1, 0, self.id, TOKEN, self.sequence, self.stream,
                                   self.ack, 0, 1, *x, self.name.encode()) + struct.pack('<I16sQ', GAME, BUILD, t0))
        self.next_hello = now + 500

    def tick(self, now):
        if now >= self.next_hello:
            self.hello(now)
        if self.offset is None:
            return
        if not self.stated:
            blob = name_blob(self.name)
            self.sock.send(struct.pack('<4sHBBQBBHI', b'DSR1', 2, 7, 0, self.id, 1, 0, len(blob), 1) + blob)
            self.stated = True
        self.published += 1
        self.stamp = max(self.stamp + 1, int(now + self.offset))
        x = [int(round(v * 100)) for v in self.place(now)]
        animation = bytes([1, 1, 0, 1, 40]) + struct.pack('<f', .25) + bytes([0, 0, 0])
        self.sock.send(struct.pack('<4sHBBQIBBHQ', b'DSR1', 2, 5, 0, self.id, self.published, 3, 0, len(animation), self.stamp)
                       + struct.pack('<HBBiii', 0, 3, 64, *x) + bytes(36) + animation)

    def receive(self, now):
        while True:
            try:
                b = self.sock.recv(2000)
            except BlockingIOError:
                return
            if b[6] == 2:
                w = struct.unpack('<QIIHHHHQQ4IHHHHH2x', b[8:])
                if w[2] != self.stream:
                    self.stream, self.ack, self.near = w[2], 0, {}
                if w[1] in self.sent and self.sent[w[1]] == w[7] and self.offset is None:
                    self.offset = w[8] - (w[7] + now) / 2
            elif b[6] == 4:
                stream, first, count = struct.unpack_from('<IIB', b, 8)
                o = 20
                for i in range(count):
                    event, player, n = struct.unpack_from('<BQB', b, o)
                    nick = b[o + 10:o + 10 + n].decode()
                    o += 10 + n
                    if stream != self.stream or first + i != self.ack + 1:
                        continue
                    self.ack += 1
                    if event == 1:
                        self.near[player] = nick
                    else:
                        self.near.pop(player, None)
                self.next_hello = now


def play(players, seconds, stop=lambda: False):
    end = time.monotonic() * 1000 + seconds * 1000
    next_tick = time.monotonic() * 1000
    while time.monotonic() * 1000 < end and not stop():
        now = time.monotonic() * 1000
        if now >= next_tick:
            for p in players:
                p.tick(now)
            next_tick += 50
        ready, _, _ = select.select([p.sock for p in players], [], [], max(0, next_tick - time.monotonic() * 1000) / 1000)
        now = time.monotonic() * 1000
        for sock in ready:
            [p for p in players if p.sock is sock][0].receive(now)


def main():
    directory, server = map(lambda p: str(pathlib.Path(p).resolve()), sys.argv[1:3])
    dport = testports.free_port()
    processes = []
    # Options that are refused: the server does not start (a group needs the directory options and a relay).
    for wrong in (['--region-group', 'a-group-secret-one'], ['--region-every', '5'], ['--relay-port', '2', '--region-group', 'a-group-secret-one']):
        assert subprocess.run([server, '--port', '1', *wrong], capture_output=True, timeout=20).returncode == 2, wrong
    try:
        with tempfile.TemporaryDirectory() as temp:
            work = pathlib.Path(temp)
            out = (work / 'directory.txt').open('w')
            processes.append(subprocess.Popen([directory, '--port', str(dport), '--allow-loopback'], stdout=out, stderr=out))
            assert until(lambda: get(dport, '/v1/info')[0] == 200, 20)

            class Node:
                def __init__(self, name, region, group, capacity):
                    self.name, self.region, self.group = name, region, group
                    self.port, self.relay = testports.free_port(), testports.free_port(socket.SOCK_DGRAM)
                    self.key, self.log = work / (name + '.key'), work / (name + '.log')
                    self.pub = subprocess.check_output([server, 'keygen', '--out', str(self.key)], text=True).strip()
                    args = [server, '--port', str(self.port), '--relay-port', str(self.relay), '--relay-players', str(capacity),
                            '--prefix', TOKEN.decode(), '--owner', self.pub, '--name', name, '--log', str(self.log),
                            '--directory-url', f'http://127.0.0.1:{dport}', '--directory-key', str(self.key),
                            '--directory-address', '127.0.0.1', '--directory-region', region, '--directory-version', 'v1']
                    if group:
                        args += ['--region-group', group, '--region-every', '1']
                    self.process = subprocess.Popen(args, stdout=out, stderr=out)
                    processes.append(self.process)

                def text(self):
                    return self.log.read_text(encoding='utf-8') if self.log.exists() else ''

            alpha = Node('Alpha', 'Test', 'a-group-secret-one', 2)
            bravo = Node('Bravo', 'Test', 'a-group-secret-one', 8)
            charlie = Node('Charlie', 'Test', None, 8)
            delta = Node('Delta', 'Elsewhere', 'a-group-secret-one', 8)
            nodes = [alpha, bravo, charlie, delta]
            assert until(lambda: len(get(dport, '/v1/servers')[1]['servers']) == 4, 30), (work / 'directory.txt').read_text()
            rows = {r['name']: r for r in get(dport, '/v1/servers')[1]['servers']}
            ids = {n.name: rows[n.name]['server_id'] for n in nodes}
            assert rows['Alpha']['group'] == rows['Bravo']['group'] == rows['Delta']['group'] and 'group' not in rows['Charlie']
            assert rows['Alpha']['capacity'] == 2 and rows['Bravo']['capacity'] == 8

            # ---- Placement.
            status, answer = get(dport, '/v1/place?region=Test')
            test_ids = [ids['Alpha'], ids['Bravo'], ids['Charlie']]
            first = answer['server']['server_id']
            assert status == 200 and first == min(test_ids), (first, test_ids)
            assert answer['server']['address'] == '127.0.0.1' and answer['server']['port'] in {n.port for n in nodes}
            assert get(dport, '/v1/place?region=Test')[1]['server']['server_id'] == first   # the same peer: the same server
            second = get(dport, '/v1/place?region=Test&preset=' + rows['Alpha']['preset'])[1]['server']['server_id']
            assert second in test_ids and second != first, (first, second)                  # the first's place is counted
            assert get(dport, '/v1/place?region=Elsewhere')[1]['server']['server_id'] == ids['Delta']
            assert get(dport, '/v1/place?region=Nowhere')[1]['server'] is None
            assert get(dport, '/v1/place?region=Test&version=v2')[1]['server'] is None
            assert get(dport, '/v1/place')[0] == 400

            # ---- Presence links: Alpha and Bravo find each other; Charlie (no group) and Delta (another region) get none.
            assert until(lambda: f'presence with server {ids["Bravo"]}' in alpha.text() and f'presence with server {ids["Alpha"]}' in bravo.text(), 30), \
                (alpha.text(), bravo.text())
            time.sleep(3)
            expected = {'Alpha': {'Bravo'}, 'Bravo': {'Alpha'}, 'Charlie': set(), 'Delta': set()}
            for node in nodes:
                found = {other.name for other in nodes if f'region group: server {ids[other.name]}' in node.text()}
                assert found == expected[node.name], (node.name, found)
            assert 'presence with server' not in charlie.text() and 'presence with server' not in delta.text()
            assert alpha.text().count('presence with server') == 1 and bravo.text().count('presence with server') == 1

            # ---- Players near each other on the two servers see each other, named after the other server.
            bea, carl, dee = Player(7, 'Bea', (0, 0, 0), alpha.relay), Player(9, 'Carl', (10, 0, 0), bravo.relay), Player(11, 'Dee', (10, 0, 0), charlie.relay)
            play([bea, carl, dee], 6)
            assert list(carl.near.values()) == ['Bea' + DOT + 'Alpha'] and list(bea.near.values()) == ['Carl' + DOT + 'Bravo'], (bea.near, carl.near)
            assert not dee.near
            print('region scaling socket test: placed on', first[:4], 'then', second[:4], '; Bea and Carl see each other across Alpha and Bravo')
    finally:
        for process in processes:
            if process.poll() is None:
                process.terminate()
        for process in processes:
            try:
                process.wait(timeout=10)
            except subprocess.TimeoutExpired:
                process.kill()


if __name__ == '__main__':
    main()
