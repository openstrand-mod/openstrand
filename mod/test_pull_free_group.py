"""A bounded BT struggle assist and N's blood fallback through the real openstrand-server, without a game.
The fake receiver exposes its progress separately from its acknowledgements: a no-write mutant must fail.
"""
import ctypes as c
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
from test_others_broadcast import Game, KEY, free_port, others, run
from test_rescue_group import gauges

ROOT = Path(__file__).resolve().parent

def oracle(ok, what):
    if not ok:
        raise AssertionError('pull-free oracle: ' + str(what))

def tap(g):
    g.lib.mod_test_run_stamp.restype = c.c_char_p
    (g.root / 'pad.script').write_text(f'pad {g.lib.mod_test_run_stamp().decode()}\nkey N 250\nwait 250\n')

def pull_free(library, world):
    with tempfile.TemporaryDirectory() as folder:
        root = Path(folder)
        port, relay = free_port(), free_port(socket.SOCK_DGRAM)
        server = subprocess.Popen([world, '--port', str(port), '--relay-port', str(relay), '--relay-key', KEY],
                                  stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                                  env=dict(os.environ, XDG_STATE_HOME=str(root / 'world')))
        games = []
        previous = os.environ.get('XDG_STATE_HOME')
        try:
            oracle('listening' in server.stdout.readline(), 'server did not start')
            for name, at, player in [('Ann', (10,20,30), 1), ('Bob', (12,20,30), 2),
                                     ('Cee', (14,20,30), 3), ('Dee', (10,20,3000), 4)]:
                os.environ['XDG_STATE_HOME'] = str(root / name)
                g = Game(folder, library, name, at, player, 0, relay,
                         {'virtual_pad': True, 'group_rescue': True, 'group_pull_free': True})
                games.append(g)
                g.lib.mod_test_set_vitals.argtypes = [c.c_int, c.c_int]
                g.lib.mod_test_set_gauges.argtypes = [c.c_float] * 4
                g.lib.mod_test_gauges.argtypes = [c.POINTER(c.c_float)]
                g.lib.mod_test_struggle.argtypes = [c.c_int, c.c_float]
                g.lib.mod_test_struggle_progress.restype = c.c_float
                g.lib.mod_test_set_gauges(4000,4000,100,100)
            a,b,cc,d = games
            oracle(run(games, 15, lambda: all(others(g.status())['bodies'] == 2 for g in (a,b,cc))), 'near roster')
            oracle(all(g.status()['group_pull_free']['on'] for g in games), 'pull-free on in group play')
            b.lib.mod_test_set_vitals(0,1)
            b.lib.mod_test_set_gauges(1000,4000,100,100)
            b.lib.mod_test_struggle(1,0)
            a.lib.mod_test_set_gauges(1000,4000,100,100)  # pulling needs no blood donation
            run(games,2)
            tap(a)
            oracle(run(games,8,lambda: a.status()['group_pull_free']['helped'] == 1), 'pull answer')
            oracle(b.lib.mod_test_struggle_progress() == 25, 'the receiver must actually add bounded progress')
            oracle(gauges(a)[:2] == (1000,4000) and gauges(b)[:2] == (1000,4000), 'pulling costs no blood')
            tap(cc);tap(d);run(games,3)
            oracle(b.lib.mod_test_struggle_progress() == 25 and b.status()['group_pull_free']['received'] == 1,
                   'helpers do not stack; active struggle is never transfused as fallback')
            oracle(d.status()['group_pull_free']['asked'] == 0 and gauges(cc)[:2] == (4000,4000), 'range and rejected helper')
            # The receiver's own state changes: Caught still reported, but no active struggle. N now gives blood.
            b.lib.mod_test_struggle(0,0);a.lib.mod_test_set_gauges(4000,4000,100,100)
            run(games,8);tap(a)
            oracle(run(games,8,lambda: a.status()['group_rescue']['given'] == 1), 'blood fallback answer')
            oracle(gauges(a)[:2] == (3000,4000) and gauges(b)[:2] == (2000,4000), 'fallback transfuses and charges once')
            oracle(b.status()['group_pull_free']['received'] == 1, 'fallback adds no struggle progress')
            b.lib.mod_test_set_vitals(0,0);run(games,2);tap(a);run(games,1)
            oracle(a.status()['group_pull_free']['asked'] == 2, 'no pull for an uncaught player')
        finally:
            for g in games:
                g.close()
            server.terminate()
            try:
                server.wait(timeout=10)
            except subprocess.TimeoutExpired:
                server.kill();server.wait()
            if previous is None:
                os.environ.pop('XDG_STATE_HOME',None)
            else:
                os.environ['XDG_STATE_HOME'] = previous

if __name__ == '__main__':
    world = str(Path(sys.argv[1]).resolve())
    if len(sys.argv) == 3:
        pull_free(Path(sys.argv[2]).resolve(), world)
    else:
        pull_free(ROOT/'build/fake.so', world)
        r = subprocess.run([sys.executable,'-B',__file__,world,str(ROOT/'build/fake-pull-free-group.so')],
                           capture_output=True,text=True,timeout=300)
        assert r.returncode == 1 and 'pull-free oracle' in r.stderr, ('SURVIVED pull-free mutant',r.returncode,r.stderr[-1000:])
        print('KILLED fake-pull-free-group.so')
        print('Pull-free group: bounded progress, no blood cost, no stacking, range, native-state routing and blood fallback passed')
