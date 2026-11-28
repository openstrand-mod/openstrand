"""Footpaths walked together (groupfootpaths.h, config group_footpaths) in the fake world through the real server:
a copy of the real mod (fake.so) with its notice token reads GET .../coop/footpaths on the real openstrand-server.
When another player uploads a walk (createRoad, wrapped as the game sends it), the mod reads the new walk,
marks a refresh pending, runs the byte-for-byte code check (and refuses to write on non-matching fake memory),
and shuts down cleanly. Without group_footpaths, the server is never read. Under policy footpaths=nobody, the
mod logs that walks are each player's own and never triggers a refresh.

  python3 test_footpaths.py WORLD
"""
import http.client
import json
from pathlib import Path
import socket
import sys
import tempfile
import test_strand_notices as strand

ROOT = Path(__file__).resolve().parent
PATH_B64 = 'QUJDREVGR0hJSktMTU5PUFFSU1RVVldYWVo0NTY3ODk='


def oracle(ok, what):
    if not ok:
        raise AssertionError('footpaths-world oracle: ' + str(what))


import os as _os,sys as _sys;_sys.path.insert(0,_os.path.join(_os.path.dirname(_os.path.abspath(__file__)),'..','tools'));import testports as _testports  # race-free ports (tools/testports.py)
def free_port(): return _testports.free_port()


class Server(strand.Server):
    def __init__(self, world, folder, port, *rules):
        self.world, self.folder, self.port = world, Path(folder), port
        self.data, self.trace = self.folder / 'world.json', self.folder / 'calls.log'
        self.process = None
        self.start('--name', 'North', *rules)

    def create_road(self, session, sid=2101, eid=2102, sq=226, eq=227):
        inner = json.dumps(
            {'sid': sid, 'eid': eid, 'aid': 22123, 'ver': 4, 'len': 1200, 'hdif': 30, 'sq': sq, 'eq': eq,
             'vq': [sq, eq], 'data': PATH_B64},
            separators=(',', ':'),
        )
        h = http.client.HTTPConnection('127.0.0.1', self.port, timeout=5)
        try:
            h.request('POST', '/' + strand.PREFIX + '/gate/e/createRoad',
                      body='{"data":"' + inner + '"}',
                      headers={'Authorization': 'Bearer ' + session})
            r = h.getresponse()
            body = json.loads(r.read() or b'{}')
            oracle(r.status == 200, (r.status, body))
            return body['id']
        finally:
            h.close()

    def footpath_reads(self):
        if not self.trace.exists():
            return []
        return [row for row in self.trace.read_text().splitlines() if '/coop/footpaths' in row]


def run(world, library):
    # 1. With group_footpaths and strand_token (alone, without strand_notices): reads /coop/footpaths, sees Ann's walk,
    #    runs the byte-for-byte code check before touching memory, and shuts down cleanly.
    with tempfile.TemporaryDirectory() as folder:
        port = free_port()
        server = Server(world, folder, port)
        game = None
        try:
            ann, _ = server.sign_in('ann')
            server.sign_in('bob')
            tok = server.notice_token('bob')
            game = strand.Game(folder, library, 'Bob', port, dict(group_footpaths=True, strand_token=tok))
            oracle(game.pump(8, lambda: 'FOOTPATH the server lists 0 walks of other players' in game.log()),
                   ('first footpath read never logged', game.log()[-1000:]))
            oracle('FOOTPATH on:' in game.log(), game.log()[-1000:])
            oracle('FOOTPATH unavailable:' not in game.log(), ('checked code before any new walk', game.log()[-1000:]))
            server.create_road(ann)
            # Wait for the next 10 s poll and the 1 s game-thread check.
            oracle(game.pump(16, lambda: 'FOOTPATH unavailable:' in game.log()),
                   ('new walk did not trigger code check', server.footpath_reads(), game.log()[-1000:]))
            reads = server.footpath_reads()
            oracle(len(reads) >= 2 and any('?since=' in r for r in reads), reads)
            oracle(not any(tok in r for r in reads), ('token leaked to trace', reads))
        finally:
            if game:
                game.close()
            server.stop()

    # 2. Without group_footpaths: never reads /coop/footpaths.
    with tempfile.TemporaryDirectory() as folder:
        port = free_port()
        server = Server(world, folder, port)
        game = None
        try:
            ann, _ = server.sign_in('ann')
            server.sign_in('bob')
            game = strand.Game(folder, library, 'Bob', port, dict())
            game.pump(2)
            server.create_road(ann)
            game.pump(3)
            oracle(server.footpath_reads() == [], ('read /coop/footpaths while off', server.footpath_reads()))
            oracle('FOOTPATH' not in game.log(), game.log()[-800:])
        finally:
            if game:
                game.close()
            server.stop()

    # 3. Under policy footpaths=nobody: logs that walks are each player's own and never triggers a refresh.
    with tempfile.TemporaryDirectory() as folder:
        port = free_port()
        server = Server(world, folder, port, '--policy-set', 'footpaths=nobody')
        game = None
        try:
            ann, _ = server.sign_in('ann')
            server.sign_in('bob')
            tok = server.notice_token('bob')
            game = strand.Game(folder, library, 'Bob', port, dict(group_footpaths=True, strand_token=tok))
            oracle(game.pump(8, lambda: "(walks are each player's own there)" in game.log()),
                   ('did not log footpaths=nobody', game.log()[-1000:]))
            server.create_road(ann)
            oracle(game.pump(15, lambda: len(server.footpath_reads()) >= 2), ('second read never came', server.footpath_reads()))
            game.pump(2)
            oracle('FOOTPATH unavailable:' not in game.log(), ('triggered refresh under footpaths=nobody', game.log()[-1000:]))
        finally:
            if game:
                game.close()
            server.stop()


if __name__ == '__main__':
    world = str(Path(sys.argv[1]).resolve())
    lib = Path(sys.argv[2]).resolve() if len(sys.argv) == 3 else ROOT / 'build/fake.so'
    run(world, lib)
    print('group footpaths (fake world through openstrand-server): reads /coop/footpaths, reacts to new walks with code check, silent when off or footpaths=nobody passed')
