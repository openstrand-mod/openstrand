"""End-to-end Linux UDP loopback test of launcher ds::voice::Client + CaptureResampler +
RenderResampler against the real built openstrand-server relay with stand-in game sockets.
"""
import select
import socket
import struct
import subprocess
import sys
import tempfile
import time
from pathlib import Path

CLIENT_TEST = str(Path(sys.argv[1]).resolve())
WORLD_EXE = str(Path(sys.argv[2]).resolve())
BUILD = bytes(range(16))


import os as _os,sys as _sys;_sys.path.insert(0,_os.path.join(_os.path.dirname(_os.path.abspath(__file__)),'..','tools'));import testports as _testports  # race-free ports (tools/testports.py)
def free_port(kind): return _testports.free_port(kind)


class GameStandIn:
    def __init__(self, ident, relay, x, token=b'abc'):
        self.id = ident
        self.x = x
        self.token = token
        self.seq = 0
        self.stream = 0
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.connect(('127.0.0.1', relay))
        self.sock.setblocking(False)

    def hello(self):
        self.seq += 1
        base = struct.pack('<4sHBBQ32sIIIIBB2xiii32s', b'DSR1', 2, 1, 0, self.id, self.token,
                           self.seq, self.stream, 0, 0, 1, 0, int(self.x * 100), 0, 0, b'Stand-in')
        self.sock.send(base + struct.pack('<I16sQ', 13300582, BUILD, int(time.monotonic() * 1000)))

    def drain(self):
        end = time.monotonic() + 0.04
        while time.monotonic() < end:
            ready, _, _ = select.select([self.sock], [], [], max(0, end - time.monotonic()))
            if not ready:
                break
            msg = self.sock.recv(2000)
            if len(msg) >= 24 and msg[6] == 2:
                self.stream = struct.unpack_from('<I', msg, 20)[0]

    def close(self):
        self.sock.close()


def parse_kv(text):
    out = {}
    for tok in text.strip().split():
        k, v = tok.split('=', 1)
        out[k] = v
    return out


with tempfile.TemporaryDirectory() as directory:
    port, relay = free_port(socket.SOCK_STREAM), free_port(socket.SOCK_DGRAM)
    server = subprocess.Popen(
        [WORLD_EXE, '--port', str(port), '--relay-port', str(relay), '--prefix', 'abc',
         '--data', str(Path(directory) / 'world.json'), '--policy-set', 'voice=on'],
        stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True
    )
    games = []
    try:
        deadline = time.monotonic() + 10
        while True:
            try:
                with socket.create_connection(('127.0.0.1', port), timeout=0.1):
                    break
            except OSError:
                assert server.poll() is None, server.stderr.read()
                assert time.monotonic() < deadline, 'server startup timeout'
                time.sleep(0.02)

        g1 = GameStandIn(1, relay, 0.0)
        g2 = GameStandIn(2, relay, 0.0)
        games = [g1, g2]

        def run_at(distance_m):
            g1.x = 0.0
            g2.x = distance_m
            for g in games:
                g.hello()
            for g in games:
                g.drain()
            for g in games:
                g.hello()
            proc = subprocess.run(
                [CLIENT_TEST, '--socket-test', str(relay), 'abc', '1', '2'],
                text=True, capture_output=True, timeout=10, check=True
            )
            return parse_kv(proc.stdout)

        near = run_at(0.0)
        mid = run_at(15.0)
        far = run_at(31.0)

        assert near['attached'] == '1,1' and int(near['sent']) >= 5 and int(near['recv']) >= 5, near
        assert int(near['gain']) == 65535, near
        assert float(near['listener_rms']) > 0.25 and float(near['self_rms']) == 0.0, near

        assert mid['attached'] == '1,1' and int(mid['recv']) >= 5, mid
        assert int(mid['gain']) == 32768, mid
        assert 0.10 < float(mid['listener_rms']) < float(near['listener_rms']) * 0.65, (near, mid)
        assert float(mid['self_rms']) == 0.0, mid

        assert far['attached'] == '1,1' and int(far['recv']) == 0 and float(far['listener_rms']) == 0.0, far
    finally:
        for g in games:
            g.close()
        server.terminate()
        try:
            server.wait(timeout=5)
        except subprocess.TimeoutExpired:
            server.kill()
            server.wait(timeout=5)
        errors = server.stderr.read()
        server.stderr.close()
    assert not errors, errors

print('voice client socket oracle: 48kHz stereo resample, clock sync, distance RMS (0m/15m/31m) and no self-echo passed')
