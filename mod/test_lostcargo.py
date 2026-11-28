"""Lost cargo notices (lostcargo.h) in the fake world through the real server: the real mod (fake.so: fake game memory,
the game's info log recorded) in a group config with online_server, lost_cargo_notices and the notice token this test
takes from the real openstrand-server, while the test is the players' games: Ann's game sends what she lost (addMissions),
Bob's game is handed it (findMissions) and delivers it (setMissionProgress). Checked from Ann's game's status (the lines
its info log took): nothing for a delivery made before her game started; Bob's delivery after it told once, in the right
words; nothing for a delivery of another player's lost cargo. Without lost_cargo_notices: no line and no read of
/coop/lost at all.

  python3 test_lostcargo.py WORLD                       the test, then its mutant build
  python3 test_lostcargo.py WORLD LIBRARY PROPERTY      one property against another build
"""
from pathlib import Path
import subprocess
import sys
import tempfile
import mutants
from test_strand_notices import Server,Game,free_port

ROOT=Path(__file__).resolve().parent
TOLD='bob delivered your lost cargo: 1 case, 10 likes.'
def oracle(ok,what):
    if not ok:raise AssertionError('lost-cargo oracle: '+str(what))
def lost(server,session,nm):
    body={'ms':[{'mid':0,'qid':100,'mt':'LostObject','omt':'Private','aid':2,'sid':-1,'eid':-1,'b':[{'nm':nm,'ui':0,'x':100,'y':200,'z':300,'a':1.0,'am':[],'ret':0}]}]}
    status,made=server.call('POST','/gate/e/addMissions',body,{'Authorization':'Bearer '+session});oracle(status==200 and len(made['ms'])==1,made);return made['ms'][0]
def deliver(server,session,mission):
    status,found=server.call('POST','/gate/e/findMissions',{'areaId':2,'qids':[100]},{'Authorization':'Bearer '+session})
    oracle(status==200 and mission['id'] in [m['id'] for m in found['missions']],('not handed',found))
    for state in ('Progress','Success'):
        status,now=server.call('POST','/gate/e/setMissionProgress',{'cr':mission['cr'],'id':mission['id'],'pr':state,'bgs':[],'did':7,'qid':100},{'Authorization':'Bearer '+session})
        oracle(status==200 and now['pr']==state,now)
class LostServer(Server):
    """The real openstrand-server as test_strand_notices has it, under the friends rules (everyone's lost cargo shared)."""
    def __init__(self,world,folder,port):
        self.world,self.folder,self.port=world,Path(folder),port
        self.data,self.trace=self.folder/'world.json',self.folder/'calls.log'
        self.process=None;self.start('--name','North')
def reads(server):return sum('/coop/lost' in row for row in server.trace.read_text().splitlines()) if server.trace.exists() else 0

def told(library,world):
    """Ann's game with lost_cargo_notices (group play)."""
    with tempfile.TemporaryDirectory() as folder:
        port=free_port();server=LostServer(world,folder,port);game=None
        try:
            ann,_=server.sign_in('ann');bob,_=server.sign_in('bob');carl,_=server.sign_in('carl')
            deliver(server,bob,lost(server,ann,11))                                # delivered before her game started
            game=Game(folder,library,'Ann',port,dict(lost_cargo_notices=True,strand_token=server.notice_token('ann')))
            oracle(game.pump(15,lambda:'LOST first answer' in game.log()),('no first answer',game.log()[-800:]))
            oracle(game.shown()==[],('told what was there before',game.shown()))
            deliver(server,bob,lost(server,ann,12))
            deliver(server,bob,lost(server,carl,13))                               # Carl's: never her business
            oracle(game.pump(25,lambda:len(game.shown())>=1),('the delivery was never told',game.log()[-800:]))
            game.pump(12)
            oracle(game.shown()==[TOLD],('told once, in these words',game.shown()))
            log=game.log();oracle('LOST notices on' in log and log.count('LOST told 1 line')==1,log[-1200:])
        finally:
            if game:game.close()
            server.stop()

def off(library,world):
    """Without lost_cargo_notices (strand notices on, group play): no lost cargo line, and /coop/lost is never read."""
    with tempfile.TemporaryDirectory() as folder:
        port=free_port();server=LostServer(world,folder,port);game=None
        try:
            ann,_=server.sign_in('ann');bob,_=server.sign_in('bob')
            game=Game(folder,library,'Ann',port,dict(strand_notices=True,strand_token=server.notice_token('ann')))
            game.pump(2);deliver(server,bob,lost(server,ann,21));game.pump(12)
            oracle(not any('lost cargo' in line for line in game.shown()),('told without lost_cargo_notices',game.shown()))
            oracle(reads(server)==0,('/coop/lost read without lost_cargo_notices',server.trace.read_text()[-600:]))
        finally:
            if game:game.close()
            server.stop()

PROPERTIES=dict(told=told,off=off)
MUTANTS=[('fake-lost-first.so','told')]
if __name__=='__main__':
    world=str(Path(sys.argv[1]).resolve())
    if len(sys.argv)==4:
        PROPERTIES[sys.argv[3]](Path(sys.argv[2]).resolve(),world)
    else:
        for name,check in PROPERTIES.items():check(ROOT/'build/fake.so',world)
        def one(job):
            build,prop=job
            r=subprocess.run([sys.executable,'-B',__file__,world,str(ROOT/'build'/build),prop],capture_output=True,text=True,timeout=300)
            assert r.returncode==1 and 'oracle' in r.stderr,('SURVIVED '+build,r.returncode,r.stderr[-800:])
            return build
        for build in mutants.parallel(one,MUTANTS):print('KILLED '+build)
        print('lost cargo notices (fake world through openstrand-server): a delivery told once in words, nothing from before the game, nothing of others, nothing and no read when off passed')
