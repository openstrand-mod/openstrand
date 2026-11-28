"""The real mod in fake games through openstrand-server, with enemies off: zipline levels reach a late Net copy,
stay out of a save's own zipline, and never echo; missing links become reciprocal and a removed end leaves the list.
Reads the fake construction state through the C ABI, rather than trusting the log's claims. No Windows programs.
"""
import ctypes as c
from pathlib import Path
import sys
import tempfile
import time

from test_chat import Server, free_port
from test_testmode import Game

ROOT = Path(__file__).resolve().parent

def oracle(ok, why):
    if not ok:
        raise AssertionError('ziplines-world oracle: ' + str(why))

def game(root, library, server, name):
    server.sign_in(name)
    token = server.notice_token(name)
    folder = root / name
    folder.mkdir()
    g = Game(folder, library, dict(nickname=name, strand_token=token, build_received=True,
        group_ziplines=True, online_server=f'http://127.0.0.1:{server.port}/w46/auth/ds'))
    g.lib.mod_test_zipline.argtypes = [c.c_uint, c.c_char_p, c.c_uint, c.c_uint, c.c_double, c.c_uint]
    g.lib.mod_test_zipline_level.argtypes = [c.c_uint]
    g.lib.mod_test_zipline_level.restype = c.c_uint
    g.lib.mod_test_zipline_link.argtypes = [c.c_uint, c.c_uint]
    g.lib.mod_test_zipline_link.restype = c.c_int
    return g, token

def put(g, slot, online, owner, level, x, state=2):
    g.lib.mod_test_zipline(slot, online.encode(), owner, level, x, state)

def pump(games, seconds, until=lambda: False):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        for g in games:
            g.pump(.025)
        if until():
            return True
    return until()

def run(world, library):
    with tempfile.TemporaryDirectory() as folder:
        root = Path(folder)
        server = Server(world, folder, free_port(), '--policy-set', 'enemies=off')
        games = []
        try:
            ann, ta = game(root, library, server, 'Ann'); games.append(ann)
            bob, tb = game(root, library, server, 'Bob'); games.append(bob)
            put(ann, 1, 'zFIRSTZIPLINE', 1, 2, 0)
            # No Bob construction yet: the server event must survive a streaming delay and a gated game event.
            bob.lib.mod_test_set_event(1)
            oracle(pump(games, 12, lambda: 'is level 2 here -> server' in ann.log()), 'Ann did not publish her level')
            pump(games, 7)
            put(bob, 1, 'zFIRSTZIPLINE', 2, 1, 0)
            put(bob, 2, 'zSECONDZIPLINE', 1, 1, 200)
            put(bob, 3, 'zFIRSTZIPLINE', 1, 1, 1000)  # a save's own object must stay at its own level
            pump(games, 6)
            oracle(bob.lib.mod_test_zipline_level(1) == 1, 'upgrade ran during a game event')
            bob.lib.mod_test_set_event(0)
            oracle(pump(games, 18, lambda: bob.lib.mod_test_zipline_level(1) == 2), 'late Net copy was not raised')
            oracle(bob.lib.mod_test_zipline_level(3) == 1, 'a save zipline was raised')
            oracle(pump(games, 12, lambda: bob.lib.mod_test_zipline_link(1, 2) and bob.lib.mod_test_zipline_link(2, 1)),
                   'links were not repaired both ways')
            status, read = server.call('GET', '/coop/events', headers={'X-Coop-Token': ta})
            oracle(status == 200 and not read['events'], ('received level echoed to Ann', status, read))
            put(ann, 1, 'zFIRSTZIPLINE', 1, 3, 0)
            oracle(pump(games, 15, lambda: bob.lib.mod_test_zipline_level(1) == 3), 'level 3 did not arrive')
            # The target goes inactive under server_world; the standing neighbour must lose its ghost link.
            put(bob, 1, 'zFIRSTZIPLINE', 2, 3, 0, state=0)
            oracle(pump(games, 15, lambda: not bob.lib.mod_test_zipline_link(2, 1)), 'inactive target stayed linked')
            # A fresh session reads the persistent level even before it has any constructions.
            cee, tc = game(root, library, server, 'Cee'); games.append(cee)
            pump(games, 7)
            put(cee, 1, 'zFIRSTZIPLINE', 2, 1, 0)
            oracle(pump(games, 15, lambda: cee.lib.mod_test_zipline_level(1) == 3), 'new player missed the stored level')
        finally:
            for g in games:
                g.close()
            server.stop()
    print('ziplines fake world: levels with enemies off, late copies, game-event gate, no echo, reciprocal links and removal pass')

if __name__ == '__main__':
    run(str(Path(sys.argv[1]).resolve()), ROOT / 'build/fake.so')
