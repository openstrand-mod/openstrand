"""Materials and repairs on shared structures (group_materials, groupsupply.h) in the fake world through the real server:
two copies of the real mod (fake.so) with online_server and the notice tokens this test takes from the real openstrand-server,
each with the same structure in its fake construction table (Ann's own generator; in Bob's game the copy of another
player's). What Ann puts in reaches Bob's copy as others' materials, once; what Bob puts in reaches hers, which then
has its next level supplied and queues its level-up (once), and her info log tells her a porter put materials into one
of her structures. Both worn, Bob repairs his copy: hers gets the same durability, once. Read again for a while:
nothing counted twice. A server whose rules say nobody builds: nothing goes.

  python3 test_supply_group.py WORLD            the test, then its mutant build (others' totals added, not topped up)
  python3 test_supply_group.py WORLD LIBRARY    the test against another build
"""
import ctypes as c
from pathlib import Path
import subprocess
import sys
import tempfile
import test_strand_notices as strand
from test_testmode import Game,oracle
from test_chat import Server,free_port
ROOT=Path(__file__).resolve().parent
K=4242   # the structure's key (its online id's hash)
Need=(300,300,300,0,0,0)
def game(folder,library,server,name,owner):
    server.sign_in(name);t=server.notice_token(name);f=Path(folder)/name;f.mkdir()
    g=Game(f,library,dict(nickname=name,group_materials=True,strand_notices=True,strand_token=t,online_server='http://127.0.0.1:%d/%s/auth/ds'%(server.port,strand.PREFIX)))
    lib=g.lib
    lib.mod_test_supply_add.argtypes=[c.c_int64,c.c_int,c.c_uint,c.c_uint,c.POINTER(c.c_int32),c.c_float]
    lib.mod_test_supply_put.argtypes=[c.c_int64,c.c_int,c.POINTER(c.c_int32)]
    lib.mod_test_supply_wear.argtypes=[c.c_int64,c.c_float];lib.mod_test_supply_state.argtypes=[c.c_int64,c.POINTER(c.c_double)]
    lib.mod_test_supply_add(K,owner,1,3,(c.c_int32*6)(*Need),1000.0)
    return g
def put(g,counts,repair=False):oracle(g.lib.mod_test_supply_put(K,1 if repair else 0,(c.c_int32*6)(*counts))==1,'put')
def state(g):
    out=(c.c_double*21)();oracle(g.lib.mod_test_supply_state(K,out)==1,'state')
    return dict(level=int(out[0]),durability=out[1],level_ups=int(out[2]),own=tuple(int(x) for x in out[3:9]),net=tuple(int(x) for x in out[9:15]),repair=tuple(int(x) for x in out[15:21]))
def pump(games,seconds,until):
    for _ in range(int(seconds/.05)):
        for g in games:g.pump(.025)
        if until():return True
    return until()
gm=lambda g:g.status()['group_materials']
shown=lambda g:g.status()['notices_shown']
def run(world,library):
    with tempfile.TemporaryDirectory() as folder:
        server=Server(world,folder,free_port());ann=game(folder,library,server,'Ann',1);bob=game(folder,library,server,'Bob',2);both=[ann,bob]
        try:
            oracle(pump(both,8,lambda:gm(ann)['on'] and gm(bob)['on']),('never on',gm(ann),gm(bob)))
            pump(both,2.5,lambda:False)   # the porters settle
            put(ann,(100,100,100,0,0,0))
            oracle(pump(both,10,lambda:state(bob)['net']==(100,100,100,0,0,0)),('Ann\'s materials never reached Bob',state(bob),gm(bob)))
            oracle(state(ann)['net']==(0,)*6 and state(bob)['level']==1,('nothing else moves',state(ann),state(bob)))
            put(bob,(100,100,100,0,0,0));oracle(state(bob)['level']==2,('his menu: level 2 with hers and his',state(bob)))
            oracle(pump(both,10,lambda:state(ann)['level']==2),('Bob\'s materials never reached Ann',state(ann),gm(ann)))
            oracle(state(ann)['net']==(100,100,100,0,0,0) and state(ann)['level_ups']==1 and state(bob)['level_ups']==0,('queued once, only where a give supplied it',state(ann),state(bob)))
            line='A porter put materials into one of your structures.'
            oracle(pump(both,4,lambda:line in shown(ann)),('the builder is not told',shown(ann)))
            oracle(line not in shown(bob),('Bob told of his own copy',shown(bob)))
            # Both worn; Bob repairs his copy with 50 of a material worth 2 each: +100 in both games.
            for g in both:oracle(g.lib.mod_test_supply_wear(K,100.0)==1,'wear')
            put(bob,(0,0,50,0,0,0),repair=True);oracle(state(bob)['durability']==200,state(bob))
            oracle(pump(both,10,lambda:state(ann)['durability']==200),('the repair never reached Ann',state(ann),gm(ann)))
            oracle(pump(both,4,lambda:'A porter repaired one of your structures.' in shown(ann)),('the builder is not told of the repair',shown(ann)))
            # Read on for a while: nothing counted twice.
            pump(both,6,lambda:False)
            a,b=state(ann),state(bob)
            oracle(a['net']==(100,100,100,0,0,0) and b['net']==(100,100,100,0,0,0),('counted twice',a,b))
            oracle(a['durability']==200 and b['durability']==200 and a['level_ups']==1,('repaired or queued twice',a,b))
            oracle(gm(bob)['repaired']==0 and gm(ann)['repaired']==1,('repairs applied',gm(ann),gm(bob)))
        finally:
            for g in both:g.close()
            server.stop()
    with tempfile.TemporaryDirectory() as folder:
        server=Server(world,folder,free_port(),'--policy-set','build=nobody');ann=game(folder,library,server,'Ann',1);bob=game(folder,library,server,'Bob',2);both=[ann,bob]
        try:
            oracle(pump(both,8,lambda:gm(ann)['on'] and gm(bob)['on']),'never on');pump(both,2.5,lambda:False)
            put(ann,(100,100,100,0,0,0));pump(both,6,lambda:False)
            oracle(state(bob)['net']==(0,)*6 and gm(ann)['said']>=1,('shared on a server where nobody builds',state(bob),gm(ann)))
        finally:
            for g in both:g.close()
            server.stop()
if __name__=='__main__':
    world=str(Path(sys.argv[1]).resolve())
    if len(sys.argv)==3:run(world,Path(sys.argv[2]).resolve())
    else:
        run(world,ROOT/'build/fake.so')
        r=subprocess.run([sys.executable,'-B',__file__,world,str(ROOT/'build/fake-supply-adds.so')],capture_output=True,text=True,timeout=300)
        assert r.returncode==1 and 'test-mode oracle' in r.stderr,('SURVIVED fake-supply-adds.so',r.returncode,r.stderr[-500:])
        print('materials and repairs (fake world): put in one game, given in the other once; a supplied level queued once; a repair applied once; the builder told; nothing on a server where nobody builds')
