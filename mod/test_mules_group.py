"""MULEs in the same place in group play (group_enemy_positions, groupmules.h; the relay's STEER, types 106 and 107), in
the fake world through the real server: three copies of the real mod (fake.so, each with MULEs of its own in the fake
world's herd) and the real coop-world. Ann and Bob stand 30 m apart near one camp, each with his own copy of two MULEs
in other places; Dee is far away with her own copy. Ann is nearer the camp's centre: she holds the enemy group, Bob's
copies walk to her places (the one 30 m off is teleported), hers never move, and Dee's never move. Then Bob comes much
nearer the camp than Ann: he takes the group over, she gives it up, and her copy of a MULE he moved walks to his place.
The bytes each STEER costs are counted from the games' own status.

  python3 test_mules_group.py WORLD                     the test, then its mutant build (a holder never gives a group up)
  python3 test_mules_group.py WORLD LIBRARY PROPERTY    one property (mules) against another build
"""
import ctypes as c
import math
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time

from test_others_broadcast import Game, KEY, free_port, others, run

ROOT=Path(__file__).resolve().parent
def oracle(ok,what):
    if not ok:raise AssertionError('mules-group oracle: '+str(what))
def mules(g):return g.status()['group_mules']
def at(g,key):
    out=(c.c_double*3)();oracle(g.lib.mod_test_mule_at(key,out)==1,('no such MULE',g.name,key));return tuple(out)
def apart(a,b):return math.dist(a,b)

def group_mules(library,world):
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);port,relay=free_port(),free_port(socket.SOCK_DGRAM)
        env=dict(os.environ,XDG_STATE_HOME=str(root/'state-world'))
        server=subprocess.Popen([world,'--port',str(port),'--relay-port',str(relay),'--relay-key',KEY],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,env=env)
        games=[];before=os.environ.get('XDG_STATE_HOME')
        try:
            oracle('listening' in server.stdout.readline(),'coop-world did not start')
            extra=dict(group_enemies=True,group_enemy_positions=True,strand_notices=True,strand_token='abcDEF123',online_server='http://127.0.0.1:%d/w46/auth/ds'%port)
            # The game's axes (x, y flat, z up). The camp's cell runs from 128 to 256 m on both flat axes: centre (192, 192).
            for name,place,player in [('Ann',(192,162,0),1),('Bob',(192,132,0),2),('Dee',(192,162,3000),4)]:
                os.environ['XDG_STATE_HOME']=str(root/('state-'+name))
                games.append(Game(folder,library,name,place,player,0,relay,extra))
            a,b,d=games
            for g in games:
                g.lib.mod_test_mule.argtypes=[c.c_uint64,c.c_double,c.c_double,c.c_double,c.c_int]
                g.lib.mod_test_mule_at.argtypes=[c.c_uint64,c.POINTER(c.c_double)];g.lib.mod_test_mule_at.restype=c.c_int
                g.lib.mod_test_mule_moves.argtypes=[c.c_int];g.lib.mod_test_mule_moves.restype=c.c_uint64
                g.lib.mod_test_set_camera.argtypes=[c.POINTER(c.c_double),c.POINTER(c.c_float)]
                oracle(g.lib.mod_test_set_camera((c.c_double*3)(*g.position),(c.c_float*9)(1,0,0,0,1,0,0,0,1))==1,'the fake camera')
            # MULE 11 is 6 m off in Bob's world, MULE 12 30 m off; Dee's are her own, somewhere else.
            for g,m11,m12 in [(a,(190,190,0),(200,200,0)),(b,(196,190,0),(200,230,0)),(d,(150,190,3000),(160,200,3000))]:
                g.lib.mod_test_mule(11,*m11,1);g.lib.mod_test_mule(12,*m12,1)
            oracle(run(games,15,lambda:others(a.status())['bodies']==1 and others(b.status())['bodies']==1),('Ann and Bob never saw each other',[others(g.status()) for g in games]))
            oracle(all(mules(g)['on'] for g in games),('group MULE positions not on',[mules(g) for g in games]))
            # Ann holds the group; Bob follows her: 11 walks to her place, 12 is put there.
            def settled():
                return (mules(a)['held']==1 and mules(b)['held']==0 and mules(b)['following']==1 and apart(at(b,11),(190,190,0))<1 and apart(at(b,12),(200,200,0))<0.1)
            oracle(run(games,20,settled),('Bob\'s MULEs never reached Ann\'s places',mules(a),mules(b),at(b,11),at(b,12),b.log()[-2000:]))
            oracle(b.lib.mod_test_mule_moves(0)>0 and b.lib.mod_test_mule_moves(1)==1,('11 walked, 12 teleported once',b.lib.mod_test_mule_moves(0),b.lib.mod_test_mule_moves(1)))
            oracle(at(a,11)==(190,190,0) and at(a,12)==(200,200,0) and a.lib.mod_test_mule_moves(0)==0 and a.lib.mod_test_mule_moves(1)==0,('the holder\'s own moved',at(a,11),at(a,12)))
            # Dee, far away, holds her own and hears nothing; her MULEs never move.
            oracle(mules(d)['heard']==0 and mules(d)['following']==0 and at(d,11)==(150,190,3000) and d.lib.mod_test_mule_moves(0)==0 and d.lib.mod_test_mule_moves(1)==0,('Dee',mules(d),at(d,11)))
            oracle(mules(d)['sent']==0,('Dee alone sent her groups to nobody',mules(d)))
            # The bytes: Ann's STEERs carry one group of two MULEs (24 + 12 + 2 x 22 bytes), at most about two a second.
            sa=mules(a);sb=mules(b)
            oracle(sa['sent']>0 and sa['sent_bytes']==80*sa['sent'] and sb['heard_bytes']==80*sb['heard'] and sb['heard']>0,('bytes',sa,sb))
            n0,t0=sa['sent'],time.monotonic();run(games,3);rate=(mules(a)['sent']-n0)/(time.monotonic()-t0)
            oracle(rate<=2.6,('Ann sends too often',rate))
            # An error above SnapM in this camera's view walks. Turn only the camera away: a hidden snap may finish it.
            b.place((192,150,0))
            b.lib.mod_test_set_camera((c.c_double*3)(192,150,2),(c.c_float*9)(1,0,0,0,1,0,0,0,1))
            before_snap=b.lib.mod_test_mule_moves(1);before_walk=b.lib.mod_test_mule_moves(0)
            b.lib.mod_test_mule(11,205,190,0,1);run(games,1.2)
            oracle(b.lib.mod_test_mule_moves(1)==before_snap and b.lib.mod_test_mule_moves(0)>before_walk
                   and apart(at(b,11),(190,190,0))<15,('a visible MULE must walk',mules(b),at(b,11)))
            b.lib.mod_test_set_camera((c.c_double*3)(192,150,2),(c.c_float*9)(-1,0,0,0,-1,0,0,0,1))
            oracle(run(games,4,lambda:b.lib.mod_test_mule_moves(1)==before_snap+1 and apart(at(b,11),(190,190,0))<0.1),
                   ('the hidden MULE never snapped',mules(b),at(b,11)))
            # Bob comes 30 m nearer the camp's centre than Ann: he takes the group, she gives it up and follows him.
            b.place((192,182,0));a.place((192,150,0))
            oracle(run(games,10,lambda:mules(b)['held']==1 and mules(a)['held']==0 and mules(a)['lost']>=1 and mules(a)['following']==1),('no hand-off',mules(a),mules(b)))
            b.lib.mod_test_mule(11,180,185,0,1)
            oracle(run(games,20,lambda:apart(at(a,11),(180,185,0))<1),('Ann\'s 11 never walked to Bob\'s place',at(a,11),mules(a),a.log()[-1500:]))
            oracle(at(b,11)==(180,185,0),('the new holder\'s own moved',at(b,11)))
            # And it stays with Bob: no hand back while they stand.
            taken=mules(a)['taken']+mules(b)['taken'];run(games,3)
            oracle(mules(a)['taken']+mules(b)['taken']==taken and mules(b)['held']==1,('handed back and forth',mules(a),mules(b)))
        finally:
            for g in games:g.close()
            server.terminate()
            try:server.wait(timeout=10)
            except subprocess.TimeoutExpired:server.kill();server.wait()
            if before is None:os.environ.pop('XDG_STATE_HOME',None)
            else:os.environ['XDG_STATE_HOME']=before

PROPERTIES=dict(mules=group_mules)
if __name__=='__main__':
    world=str(Path(sys.argv[1]).resolve())
    if len(sys.argv)==4:
        PROPERTIES[sys.argv[3]](Path(sys.argv[2]).resolve(),world)
    else:
        for name,check in PROPERTIES.items():check(ROOT/'build/fake.so',world)
        # The mutant: a game that holds a group never gives it up to a nearer porter.
        r=subprocess.run([sys.executable,'-B',__file__,world,str(ROOT/'build/fake-groupmules-keep.so'),'mules'],capture_output=True,text=True,timeout=300)
        assert r.returncode==1 and 'oracle' in r.stderr,('SURVIVED fake-groupmules-keep.so',r.returncode,r.stderr[-800:])
        print('KILLED fake-groupmules-keep.so')
        print('MULEs in the same place in group play (fake world through coop-world): the nearest porter holds the group, the others walk theirs to its places, a far one is teleported, the holder\'s and a far player\'s never move, the hand-off, the bytes')
