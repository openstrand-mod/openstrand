"""The world's camp MULEs under the authority and puppets scheme (group_enemy_authority, worldmules.h; the relay's STEER, types
106 and 107), in the fake world through the real server: three copies of the real mod (fake.so, each with its own copy of four
camp MULEs in the fake world's herd) and the real openstrand-server. Ann and Bob stand 60 m apart at one camp, Dee is 3 km up.
Each MULE of the camp is run by one of the two (awake in his game, asleep in the other's, where it is put at its authority's
place); Dee's are native and never followed. Then Ann walks off and Bob stands at the camp: every MULE is his. Then Bob's game
ends: Ann is alone and every MULE of her world is awake and native again.

  python3 test_mules_world.py WORLD                     the test, then its mutant build (a slept copy never woken)
  python3 test_mules_world.py WORLD LIBRARY PROPERTY    one property (world) against another build
"""
import ctypes as c
import math
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
from fakeworld import free_port, Game, KEY, oracle_for, others, run, wait_ready
from mutants import parallel

ROOT=Path(__file__).resolve().parent
KEYS=(11,12,13,14)
SETTLE_BACK_S=180   # the camp's hold and flap window (see the hand-back leg); usually 3 s
oracle=oracle_for('mules-world')
def at(g,key):
    out=(c.c_double*3)();oracle(g.lib.mod_test_mule_at(key,out)==1,('no such MULE',g.name,key));return tuple(out)
def state(g,key):
    out=(c.c_uint64*8)();oracle(g.lib.mod_test_world(key,out)==1,('no such MULE',g.name,key))
    return dict(followed=out[0],holder=out[1],epoch=out[2],asleep=out[3],handled=out[4],steps=out[5],sleeps=out[6],wakes=out[7])
def apart(a,b):return math.dist(a,b)

def world_mules(library,world):
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);port,relay=free_port(),free_port(socket.SOCK_DGRAM)
        env=dict(os.environ,XDG_STATE_HOME=str(root/'state-world'))
        server=subprocess.Popen([world,'--port',str(port),'--relay-port',str(relay),'--relay-key',KEY],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,env=env)
        games=[];before=os.environ.get('XDG_STATE_HOME')
        try:
            wait_ready(server)
            extra=dict(group_enemies=True,group_enemy_authority=True,strand_notices=True,strand_token='abcDEF123',online_server='http://127.0.0.1:%d/w46/auth/ds'%port)
            # The game's axes (x, y flat, z up). The camp stands at y = 130 (30 m from Ann and from Bob).
            for name,place,player in [('Ann',(192,100,0),1),('Bob',(192,160,0),2),('Dee',(192,100,3000),4)]:
                os.environ['XDG_STATE_HOME']=str(root/('state-'+name))
                games.append(Game(folder,library,name,place,player,0,relay,extra))
            a,b,d=games
            for g in games:
                g.lib.mod_test_mule.argtypes=[c.c_uint64,c.c_double,c.c_double,c.c_double,c.c_int]
                g.lib.mod_test_mule_at.argtypes=[c.c_uint64,c.POINTER(c.c_double)];g.lib.mod_test_mule_at.restype=c.c_int
                g.lib.mod_test_world.argtypes=[c.c_uint64,c.POINTER(c.c_uint64)];g.lib.mod_test_world.restype=c.c_int
            # Each game's own copies of the camp (its own simulation put them a few metres apart); Dee's are her own, 3 km up.
            for g,shift,z in [(a,0,0),(b,4,0),(d,2,3000)]:
                for i,k in enumerate(KEYS):g.lib.mod_test_mule(k,186+6*i+shift,130+shift,z,1)
            oracle(run(games,15,lambda:others(a.status())['bodies']==1 and others(b.status())['bodies']==1),('Ann and Bob never saw each other',[others(g.status()) for g in games]))
            # Every MULE of the camp has one authority, the same in both games, awake there and asleep in the other game.
            def settled():
                for k in KEYS:
                    x,y=state(a,k),state(b,k)
                    if not(x['followed'] and y['followed'] and x['holder'] in (1,2) and x['holder']==y['holder'] and x['epoch']==y['epoch']):return False
                    own,other=(a,b) if x['holder']==1 else (b,a)
                    if state(own,k)['asleep'] or not state(other,k)['asleep']:return False
                return True
            oracle(run(games,25,settled),('the camp\'s MULEs never found their authorities',[(k,state(a,k),state(b,k)) for k in KEYS],a.log()[-1500:]))
            holders={k:state(a,k)['holder'] for k in KEYS}
            oracle(1 in holders.values() and 2 in holders.values(),('the camp\'s MULEs did not split between the two Sams',holders))
            # The puppets are put at their authority's places (4 m off in Bob's world at the start).
            def together():
                for k in KEYS:
                    own=a if holders[k]==1 else b;other=b if own is a else a
                    if apart(at(own,k),at(other,k))>1:return False
                return True
            oracle(run(games,15,together),('a puppet never reached its authority\'s place',[(k,holders[k],at(a,k),at(b,k)) for k in KEYS]))
            # The separation measurement runs on the real tick: each game says it runs and, holding copies of the other's MULEs (the camp split
            # between the two), says the closest of them to its own Sam.
            for g in (a,b):
                oracle('ENEMYSEP tick running' in g.log(),('the ENEMYSEP tick never ran',g.name,g.lines('ENEMYSEP')[-3:]))
                oracle(any('ENEMYSEP closest' in l for l in g.lines('ENEMYSEP')),('no ENEMYSEP closest line',g.name,g.lines('ENEMYSEP')[-3:]))
            # A MULE whose copy in Bob's world is 215 m away on its own patrol (Ann's is 15 m from her, 45 m from Bob): Bob follows it for the place
            # Ann says, its copy asleep and put there.
            for g,spot in [(a,(190,115,0)),(b,(190,330,0)),(d,(190,115,3000))]:g.lib.mod_test_mule(15,*spot,1)
            def remote():
                x,y=state(a,15),state(b,15)
                return x['holder']==1 and y['holder']==1 and y['followed'] and y['asleep'] and not x['asleep'] and apart(at(b,15),at(a,15))<1
            oracle(run(games,25,remote),('Bob did not follow the MULE 215 m away to Ann\'s place',state(a,15),state(b,15),at(a,15),at(b,15),b.log()[-1500:]))
            oracle(not state(d,15)['followed'],('Dee follows nothing',state(d,15)))
            # Dee, 3 km away: none of hers is followed, none asleep, nothing said to her.
            oracle(all(not state(d,k)['followed'] and not state(d,k)['asleep'] and not state(d,k)['holder'] for k in KEYS),('Dee follows nothing',[state(d,k) for k in KEYS]))
            # The same MULE is not handled by the positions option: handled in both Ann's and Bob's games.
            oracle(all(state(a,k)['handled'] and state(b,k)['handled'] for k in KEYS),('the MULEs run by the scheme are left to it',[state(a,k) for k in KEYS]))
            # Ann walks 90 m off, still within her reach; Bob stands at the camp: every MULE is Bob's, awake in his game, asleep in Ann's.
            a.place((192,40,0));b.place((192,128,0))
            def bobs():
                return all(state(a,k)['holder']==2 and state(b,k)['holder']==2 and state(a,k)['asleep'] and not state(b,k)['asleep'] for k in KEYS)
            oracle(run(games,40,bobs),('the camp did not go to Bob',[(k,state(a,k),state(b,k)) for k in KEYS],b.log()[-1500:]))
            # Ann walks 330 m off, out of reach of the camp and of Bob: nothing is followed in her game, her slept copies are all woken.
            wakes=state(a,KEYS[0])['wakes'];a.place((192,-200,0))
            oracle(run(games,30,lambda:all(not state(a,k)['asleep'] and not state(a,k)['followed'] for k in KEYS+(15,))),('Ann\'s slept copies were not woken when she went far',[(k,state(a,k)) for k in KEYS],a.log()[-1500:]))
            oracle(state(a,KEYS[0])['wakes']>=wakes+len(KEYS),('Ann\'s copies were not woken by the release',wakes,state(a,KEYS[0])))
            # She comes back to the edge of the camp: they are slept again (Bob holds every one). Bob's game may still be
            # processing her far place from the leg above; when it reaches him he lets the camp go and takes it again,
            # and every epoch moves. Wait for both the hand-back and a stable epoch set (the same epochs for a whole
            # second of ticks): a re-take after a same-epoch tie is held by the camp's flap window, up to a minute.
            # When Bob's game was slow to see her far place (a loaded machine), both games take the camp unheld at one epoch and Ann's
            # wins the tie; Bob then takes each member back only after the camp's 15 s hold and not while its two hand-overs of the last
            # minute flag it as flapping (authority_camp.h HoldMs, FlipWindowMs, FlipMax). That ends in about two minutes (121.7 s in a
            # measured run, with Bob's game left unpumped for 3 s to force it; the camp stays agreed in both games meanwhile, one holder
            # per member), so the wait is longer than the usual 3 s the leg takes and a run that is not slowed still ends at once.
            a.place((192,40,0))
            settle={'epochs':None,'ticks':0}
            def back():
                cur={k:state(b,k)['epoch'] for k in KEYS}
                if bobs() and cur==settle['epochs']:settle['ticks']+=1
                else:settle['epochs'],settle['ticks']=cur,0
                return bobs() and settle['ticks']>=100
            oracle(run(games,SETTLE_BACK_S,back),('the camp did not settle back to Bob with Ann asleep',[(k,state(a,k),state(b,k)) for k in KEYS],b.log()[-1500:]))
            # Leave the actors' KeepM (140 m), but stay within Bob's OtherM (250 m): only Ann retires the keys.
            # Beyond OtherKeepM (280 m) BOTH games stop following, so there is no active epoch left to test.
            epochs={k:state(b,k)['epoch'] for k in KEYS}
            a.place((192,-50,0))
            def departed():
                # Retired: Ann's table no longer has the key (holder 0), so the epoch she kept is in its retired
                # record and the return below comes back at Bob's unchanged epoch. Waiting for that (the tick after
                # the last follow, when keep retires it) is what exercises the same-epoch return path.
                return all(not state(a,k)['followed'] and not state(a,k)['asleep'] and state(a,k)['holder']==0 and state(a,k)['epoch']==0
                           and state(b,k)['followed'] and state(b,k)['holder']==2 and state(b,k)['epoch']==epochs[k] for k in KEYS)
            oracle(run(games,15,departed),('only Ann must retire the keys while Bob retains the epochs',[(k,state(a,k),state(b,k)) for k in KEYS]))
            # The world list goes on the tick she stops following; the authority table keeps the keys until its
            # keep (every 200 ms) runs with them absent. Hold her here a second so that retirement happens (the
            # state's holder cannot show it once the world list is gone): the return then has to restore the
            # retired epoch and adopt Bob's unchanged one.
            run(games,1)
            a.place((192,40,0))
            oracle(run(games,15,lambda:bobs() and all(state(a,k)['epoch']==epochs[k] and state(b,k)['epoch']==epochs[k] for k in KEYS)),
                   ('Ann must adopt Bob at his unchanged epoch',epochs,[(k,state(a,k),state(b,k)) for k in KEYS]))
            # Bob's game ends: Ann is alone, every MULE of her world (four slept copies) awake and native, nothing followed.
            wakes=state(a,KEYS[0])['wakes'];slept=sum(state(a,k)['asleep'] for k in KEYS)
            oracle(slept==len(KEYS),('Ann\'s four copies are asleep before Bob leaves',[state(a,k) for k in KEYS]))
            b.close();games.remove(b)
            def alone():
                return all(not state(a,k)['asleep'] and not state(a,k)['followed'] for k in KEYS)
            oracle(run(games,40,alone),('Ann still has a MULE asleep or followed after Bob left',[(k,state(a,k)) for k in KEYS],a.log()[-1500:]))
            oracle(state(a,KEYS[0])['wakes']>=wakes+len(KEYS),('Ann\'s MULEs were not woken',wakes,state(a,KEYS[0])))
        finally:
            for g in games:g.close()
            server.terminate()
            try:server.wait(timeout=10)
            except subprocess.TimeoutExpired:server.kill();server.wait()
            if before is None:os.environ.pop('XDG_STATE_HOME',None)
            else:os.environ['XDG_STATE_HOME']=before

PROPERTIES=dict(world=world_mules)
if __name__=='__main__':
    world=str(Path(sys.argv[1]).resolve())
    if len(sys.argv)==4:
        PROPERTIES[sys.argv[3]](Path(sys.argv[2]).resolve(),world)
    else:
        for name,check in PROPERTIES.items():check(ROOT/'build/fake.so',world)
        def mutant(library):
            r=subprocess.run([sys.executable,'-B',__file__,world,str(ROOT/'build'/library),'world'],capture_output=True,text=True,timeout=400)
            assert r.returncode==1 and 'oracle' in r.stderr,('SURVIVED',library,r.returncode,r.stderr[-800:])
            print('KILLED',library)
        for _ in parallel(mutant,['fake-worldmules-forget.so','fake-worldmules-epoch.so']):pass
        print('The world\'s camp MULEs in the fake world through openstrand-server: each MULE has one authority, awake there and asleep elsewhere, put at its authority\'s place; a far player follows nothing; a hand-over; a game that ends wakes every MULE')
