"""The achievements rule in the fake world (achievements.h, config achievement_guard): the real mod (fake.so, a lab build with the
scripted pad, so a test copy) reports in its status what holds the game's achievements and stats back.

- test copy: the status says on, blocked, held by TestCopy, nothing tainted.
- off: with achievement_guard false the guard is off and nothing is reported as held back.
(The hook itself is tested in a fake process by achievements_test.cpp; the game's ordinary play, which no test copy can show, is
a live check.)

  python3 test_achievements_group.py                     the test, then its mutant build
  python3 test_achievements_group.py LIBRARY PROPERTY    one property against another build
"""
from pathlib import Path
import subprocess
import sys
import tempfile
from fakeworld import oracle_for, SoloGame as Game
ROOT=Path(__file__).resolve().parent
oracle=oracle_for('achievements')
def ach(game):return game.status()['achievements']

def rule(library):
    with tempfile.TemporaryDirectory() as folder:
        game=Game(folder,library,dict())
        try:
            game.pump(.6)
            a=ach(game)
            oracle(a['on'] and a['blocked'] and a['why']=='held: TestCopy' and 'TestCopy' in a['held'] and a['tainted']==[],('a test copy holds',a))
        finally:game.close()

def off(library):
    with tempfile.TemporaryDirectory() as folder:
        game=Game(folder,library,dict(achievement_guard=False))
        try:
            game.pump(.6)
            a=ach(game)
            oracle(not a['on'] and not a['blocked'] and a['why']=='' ,('the guard off',a))
        finally:game.close()

PROPERTIES=dict(rule=rule,off=off)
if __name__=='__main__':
    if len(sys.argv)==3:
        PROPERTIES[sys.argv[2]](Path(sys.argv[1]).resolve())
    else:
        for name,check in PROPERTIES.items():check(ROOT/'build/fake.so')
        for lib,prop in (('fake-achievements-testcopy.so','rule'),):
            r=subprocess.run([sys.executable,'-B',__file__,str(ROOT/'build'/lib),prop],capture_output=True,text=True,timeout=300)
            assert r.returncode==1 and 'achievements oracle' in r.stderr,('SURVIVED '+lib,r.returncode,r.stderr[-800:])
            print('KILLED '+lib)
