"""Launcher sockets attached to independent stand-in game sockets through the real server.
No game, microphone or Windows executable. Wire bytes are written independently of the C++ encoder.
"""
import select
import socket
import struct
import subprocess
import sys
import tempfile
import time
from pathlib import Path

EXE = str(Path(sys.argv[1]).resolve())
BUILD = bytes(range(16))

import os as _os,sys as _sys;_sys.path.insert(0,_os.path.join(_os.path.dirname(_os.path.abspath(__file__)),'..','tools'));import testports as _testports  # race-free ports (tools/testports.py)
def free_port(kind): return _testports.free_port(kind)

def wire(kind, player, session, stamp=0, sequence=0, gain=0, stream=0, payload=b''):
    return struct.pack('<4sHBBQQQIHHQ', b'DSV1', 1, kind, 0, player, session, stamp, sequence, gain, 0, stream) + payload

def receive(sockets, seconds=.08):
    output = {s: [] for s in sockets}
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        ready, _, _ = select.select(sockets, [], [], max(0, end-time.monotonic()))
        for s in ready:
            output[s].append(s.recv(2000))
    return output

class Player:
    def __init__(self, ident, relay, x, area=0, build=BUILD, show=0, position=True):
        self.id, self.session, self.x, self.area, self.build, self.show, self.position = ident, ident+1000, x, area, build, show, position
        self.sequence = 0
        self.stream = 0
        self.game = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.voice = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        for s in (self.game, self.voice):
            s.connect(('127.0.0.1', relay))
            s.setblocking(False)
    def hello(self):
        self.sequence += 1
        base = struct.pack('<4sHBBQ32sIIIIBB2xiii32s', b'DSR1', 2, 1, 0, self.id, b'abc', self.sequence, self.stream, 0,
                           self.area, self.position, self.show, int(self.x*100), 0, 0, b'Stand-in')
        self.game.send(base + struct.pack('<I16sQ', 13300582, self.build, int(time.monotonic()*1000)))
    def attach(self, token=b'abc'):
        self.voice.send(wire(1, self.id, self.session, payload=token.ljust(32, b'\0')))
    def audio(self, sequence, stamp):
        self.voice.send(wire(3, self.id, self.session, stamp, sequence, payload=bytes([0xce])*160))
    def close(self):
        self.game.close()
        self.voice.close()

with tempfile.TemporaryDirectory() as directory:
    for policy in ('off', 'on'):
        port, relay = free_port(socket.SOCK_STREAM), free_port(socket.SOCK_DGRAM)
        server = subprocess.Popen([EXE, '--port', str(port), '--relay-port', str(relay), '--prefix', 'abc',
                                   '--data', str(Path(directory)/('world-'+policy+'.json')), '--policy-set', 'voice='+policy],
                                  stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
        players = []
        try:
            end = time.monotonic()+10
            while True:
                try:
                    with socket.create_connection(('127.0.0.1', port), timeout=.1):
                        break
                except OSError:
                    assert server.poll() is None, server.stderr.read()
                    assert time.monotonic()<end, 'server startup timeout'
                    time.sleep(.02)
            # Source, half volume, boundary, far, different area, build, hidden, no position, no microphone.
            for ident, args in enumerate(((0,), (15,), (30,), (100,), (1, 1), (1, 0, bytes([255])*16),
                                          (1, 0, BUILD, 2), (1, 0, BUILD, 0, False), (1,)), 1):
                players.append(Player(ident, relay, *args))
            for p in players:
                p.hello()
            game_replies = receive([p.game for p in players])
            for p in players:
                for message in game_replies[p.game]:
                    if message[6] == 2:
                        p.stream = struct.unpack_from('<I', message, 20)[0]
            for p in players[:-1]:
                p.attach()
            replies = receive([p.voice for p in players])
            if policy == 'off':
                assert not any(replies.values()), replies
                players[0].audio(1, int(time.monotonic()*1000))
                assert not any(receive([p.voice for p in players]).values())
                continue
            for p in players:
                expected = p.id not in (8, 9)
                assert bool(replies[p.voice]) == expected, (p.id, replies[p.voice])
            welcome = replies[players[0].voice][0]
            assert len(welcome) == 48 and welcome[6] == 2
            stamp = struct.unpack_from('<Q', welcome, 24)[0]
            # Renew game positions before each phase; voice never sends a position.
            for p in players:
                p.hello()
            players[0].audio(1, stamp)
            got = receive([p.voice for p in players])
            for p in players:
                assert len(got[p.voice]) == (1 if p.id == 2 else 0), (p.id, got[p.voice])
            audio = got[players[1].voice][0]
            header = struct.unpack('<4sHBBQQQIHHQ', audio[:48])
            assert header == (b'DSV1', 1, 4, 0, 1, 1002, stamp, 1, 32768, 0, 1001), header
            assert audio[48:] == bytes([0xce])*160
            # Replay, stale and future timestamps, mismatched id/session, unregistered endpoint and malformed frame.
            players[0].audio(1, stamp)
            players[0].audio(2, stamp-1000)
            players[0].audio(3, stamp+10000)
            players[0].voice.send(wire(3, 2, 1001, stamp, 4, payload=bytes(160)))
            players[8].audio(1, stamp)
            players[0].voice.send(wire(3, 1, 1001, stamp, 5, payload=bytes(159)))
            assert not any(receive([p.voice for p in players]).values())
            # Game moves beyond talk radius: an attached launcher cannot retain the old place.
            players[1].x = 31
            for p in players:
                p.hello()
            receive([p.game for p in players], .03)
            now = int(time.monotonic()*1000)
            players[0].audio(6, now)
            assert not any(receive([p.voice for p in players]).values())
        finally:
            for p in players:
                p.close()
            server.terminate()
            try:
                server.wait(timeout=5)
            except subprocess.TimeoutExpired:
                server.kill()
                server.wait(timeout=5)
            errors = server.stderr.read()
            server.stderr.close()
        assert not errors, errors
print('voice socket oracle: opt-in, independent launcher sockets, gain, radius, area/build/choice, replay/stale/spoof and movement passed')
