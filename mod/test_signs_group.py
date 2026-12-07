"""Signs at once (groupsigns.h) in the fake world through the real server: the real mod (fake.so: fake game memory) in a
group config with online_server, group_signs and the notice token this test takes from the real openstrand-server, while the
test uploads as the other players' games would. Checked from the mod's log and the server's trace: the server is read
with the token; another player's sign is read within seconds of its upload with its kind, his own never; a like for
it lists it again; its removal is read; the game's side is opened once (it needs Windows, so the fake world says so).
Without group_signs the server's signs are never read.

  python3 test_signs_group.py WORLD                      the test, then its mutant build
  python3 test_signs_group.py WORLD LIBRARY PROPERTY     one property against another build
"""
from functools import partial
from pathlib import Path
import subprocess
import sys
import tempfile
import mutants
from fakeworld import OnlineGame, ROOT, Server, free_port, oracle_for

oracle=oracle_for('signs-group')
PREFIX='w47'

class SignServer(Server):
    """The real server with the group's signs: no name, its world written on exit; the signs read are counted."""
    def __init__(self,world,folder,port):
        Server.__init__(self,world,folder,port,name=None,save_delay=False,label='signs-group',prefix=PREFIX)
    def reads(self):return Server.reads(self,'/coop/signs')
    def sign(self,session,x,kind='Type1001'):
        return self.gate(session,'createObject',{'t':'t','x':9,'y':7,'m':22123,'q':226,'px':x,'py':200000,'pz':30000,'rx':0,'ry':0,'rz':9000000,'exp':5,
                                                 'st':kind,'c':{'p':[12,40],'r':'','pi':-1,'d':False,'wr':''}})['id']

Game=partial(OnlineGame,session=47,prefix=PREFIX,check=oracle)    # the mod copy of the signs tests: session 47, the signs server's prefix

def shared(library,world):
    """Ann's game with group_signs: Bob's signs read at once, her own never, a like and a removal read too."""
    with tempfile.TemporaryDirectory() as folder:
        port=free_port();server=SignServer(world,folder,port);game=None
        try:
            ann=server.sign_in('ann')[0];bob=server.sign_in('bob')[0];carl=server.sign_in('carl')[0]
            server.sign(ann,100000)                                                     # her own: never read as another's
            game=Game(folder,library,'Ann',port,dict(group_signs=True,strand_notices=True,strand_token=server.notice_token('ann')))
            oracle(game.pump(10,lambda:server.reads()>=1),('the server was not read',game.log()[-800:]))
            oracle(game.lines('SIGNS on')!=[] and game.lines('SIGNS the server lists 0 signs')!=[],('first read',game.log()[-800:]))
            first=game.lines('SIGNS read');oracle(first==[],('her own sign read as another\'s',first))
            sign=server.sign(bob,2000000)
            oracle(game.pump(10,lambda:any(': 1 signs, 0 removed' in l for l in game.lines('SIGNS read changes'))),('Bob\'s sign was not read at once',game.log()[-800:]))
            oracle(game.pump(5,lambda:game.lines('SIGNS unavailable')!=[]),('the game\'s side was not opened',game.log()[-800:]))
            server.gate(carl,'sendLike',{'oid':sign,'ot':'t','lp':2,'lp2':0,'idx':0,'u':''})
            oracle(game.pump(10,lambda:sum(': 1 signs, 0 removed' in l for l in game.lines('SIGNS read changes'))>=2),('the like did not list it again',game.log()[-800:]))
            server.gate(bob,'deleteObject',{'id':sign})
            oracle(game.pump(10,lambda:any(': 0 signs, 1 removed' in l for l in game.lines('SIGNS read changes'))),('the removal was not read',game.log()[-800:]))
            game.pump(2)
            oracle(len(game.lines('SIGNS unavailable'))==1 and game.lines('SIGNS read refused')==[],('opened once, never refused',game.log()[-1200:]))
        finally:
            if game:game.close()
            server.stop()

def off(library,world):
    """Without group_signs: the server's signs are never read."""
    with tempfile.TemporaryDirectory() as folder:
        port=free_port();server=SignServer(world,folder,port);game=None
        try:
            bob=server.sign_in('bob')[0]
            game=Game(folder,library,'Ann',port,dict(strand_notices=True,strand_token=server.notice_token('ann')))
            game.pump(2);server.sign(bob,2000000);game.pump(8)
            oracle(server.reads()==0 and game.lines('SIGNS')==[],('signs read without group_signs',game.log()[-800:]))
        finally:
            if game:game.close()
            server.stop()

PROPERTIES=dict(shared=shared,off=off)
MUTANTS=[('fake-signs-token.so','shared')]
if __name__=='__main__':
    world=str(Path(sys.argv[1]).resolve())
    if len(sys.argv)==4:
        PROPERTIES[sys.argv[3]](Path(sys.argv[2]).resolve(),world)
    else:
        for name,check in PROPERTIES.items():check(ROOT/'build/fake.so',world)
        def one(job):
            build,prop=job
            r=subprocess.run([sys.executable,'-B',__file__,world,str(ROOT/'build'/build),prop],capture_output=True,text=True,timeout=300)
            assert r.returncode==1 and 'signs-group oracle' in r.stderr,('SURVIVED '+build,r.returncode,r.stderr[-800:])
            return build
        for build in mutants.parallel(one,MUTANTS):print('KILLED '+build)
        print('signs at once (fake world through openstrand-server): another player\'s sign, its like and its removal read with the token, her own never, the game\'s side opened once, nothing when off passed')
