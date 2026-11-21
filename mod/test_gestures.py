"""Gestures (gestures.h, config gestures) in the fake world: the real mod (fake.so: fake game memory; the game's player
message recorded, and the fake porter then plays the gesture for 1.2 s: Is_InGameGesture and its type) in a group
config with gestures on.

- keys: NumPad 1 (through the virtual pad) asks the game for gesture 1 (its message and argument logged) and the watch
  logs it played with InGameGesture_Type 4; NumPad 2 half a second later is refused (the porter is gesturing, and the
  pace); NumPad 3 three seconds later asks for gesture 3 (type 3). During a game event NumPad 4 asks for nothing.
  Without the config key nothing is asked and the status says off.

  python3 test_gestures.py                     the test, then its mutant build
  python3 test_gestures.py LIBRARY PROPERTY    one property against another build
"""
from pathlib import Path
import subprocess
import sys
import tempfile
from test_testmode import Game

ROOT=Path(__file__).resolve().parent
def oracle(ok,what):
    if not ok:raise AssertionError('gestures oracle: '+str(what))
def gestures(game):return game.status()['gestures']

def keys(library):
    """NumPad 1-5 ask the game for its gestures, refused while busy, paced, and not during a game event."""
    with tempfile.TemporaryDirectory() as folder:
        game=Game(folder,library,dict(gestures=True))
        try:
            game.pump(1)
            oracle(gestures(game)['on'],gestures(game))
            game.script('key x61 200\nwait 300\nkey x62 200\nwait 2800\nkey x63 200\nwait 300\n')
            oracle(game.pump(8,lambda:gestures(game)['asked']==2 and gestures(game)['played']==2),('two asked and played',gestures(game)))
            g=gestures(game);oracle(g['refused']==1 and g['not_played']==0 and g['last_type']==3,('one refused, the last type 3',g))
            log=game.log()
            oracle('GESTURES on: NumPad 1-5' in log,log[-1500:])
            oracle('GESTURE 1 asked (message 0x26c38479, argument 0, request 7)' in log and 'GESTURE 3 asked (message 0x46fe4b26, argument 1, request 6)' in log,log[-1500:])
            oracle('GESTURE 1 played after ' in log and 'InGameGesture_Type 4' in log and 'GESTURE 3 played after ' in log,log[-1500:])
            oracle('GESTURE 2 refused: the porter is busy (Is_InGameGesture)' in log,log[-1500:])
            game.lib.mod_test_set_event(1);game.pump(.5)
            game.script('key x64 200\nwait 300\n');game.pump(1.5)
            g=gestures(game);oracle(g['asked']==2 and g['refused']==2,('asked during a game event',g))
            oracle('GESTURE 4 refused: not in play' in game.log(),game.log()[-800:])
            game.lib.mod_test_set_event(0)
        finally:game.close()
    with tempfile.TemporaryDirectory() as folder:   # no config key: no gestures
        game=Game(folder,library,{})
        try:
            game.pump(.5);game.script('key x61 200\nwait 300\n');game.pump(1.5)
            g=gestures(game);oracle(not g['on'] and g['asked']==0 and g['refused']==0,('gestures without the key',g))
            oracle('GESTURE' not in game.log(),game.log()[-800:])
        finally:game.close()

PROPERTIES=dict(keys=keys)
if __name__=='__main__':
    if len(sys.argv)==3:
        PROPERTIES[sys.argv[2]](Path(sys.argv[1]).resolve())
    else:
        for name,check in PROPERTIES.items():check(ROOT/'build/fake.so')
        # The mutant: a gesture asked for during a game event.
        r=subprocess.run([sys.executable,'-B',__file__,str(ROOT/'build/fake-gestures-event.so'),'keys'],capture_output=True,text=True,timeout=300)
        assert r.returncode==1 and 'gestures oracle' in r.stderr,('SURVIVED fake-gestures-event.so',r.returncode,r.stderr[-800:])
        print('KILLED fake-gestures-event.so')
        print('Gestures (fake world): NumPad keys ask the game for its gestures, the watch sees them played, busy and paced presses refused, none in a game event, nothing without the key')
