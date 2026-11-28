"""Timefall wear kept in step on shared structures (group_wear, groupwear.h) in the fake world through the real server:
two copies of the real mod (fake.so) with online_server and the notice tokens this test takes from the real openstrand-server,
each with the same structure in its fake construction table (Ann's own generator; in Bob's game the copy of another
player's). Ann's wears: Bob's copy follows hers. Bob's wears faster: it is set back to hers, and hers never follows his.
A difference below the threshold (2% of its most durability) is left alone. A server whose rules say nobody builds:
nothing is followed.

  python3 test_wear_group.py WORLD            the test, then its mutant build (any difference followed)
  python3 test_wear_group.py WORLD LIBRARY    the test against another build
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
def game(folder,library,server,name,owner):
    server.sign_in(name);t=server.notice_token(name);f=Path(folder)/name;f.mkdir()
    g=Game(f,library,dict(nickname=name,group_wear=True,strand_notices=True,strand_token=t,online_server='http://127.0.0.1:%d/%s/auth/ds'%(server.port,strand.PREFIX)))
    lib=g.lib
    lib.mod_test_supply_add.argtypes=[c.c_int64,c.c_int,c.c_uint,c.c_uint,c.POINTER(c.c_int32),c.c_float]
    lib.mod_test_supply_wear.argtypes=[c.c_int64,c.c_float];lib.mod_test_supply_state.argtypes=[c.c_int64,c.POINTER(c.c_double)]
    lib.mod_test_supply_add(K,owner,1,3,(c.c_int32*6)(300,300,300,0,0,0),1000.0)
    return g
def durability(g):
    out=(c.c_double*21)();oracle(g.lib.mod_test_supply_state(K,out)==1,'state')
    return out[1]
def wear(g,d):oracle(g.lib.mod_test_supply_wear(K,d)==1,'wear')
def pump(games,seconds,until):
    for _ in range(int(seconds/.05)):
        for g in games:g.pump(.025)
        if until():return True
    return until()
gw=lambda g:g.status()['group_wear']
def run(world,library):
    with tempfile.TemporaryDirectory() as folder:
        server=Server(world,folder,free_port());ann=game(folder,library,server,'Ann',1);bob=game(folder,library,server,'Bob',2);both=[ann,bob]
        try:
            oracle(pump(both,8,lambda:gw(ann)['on'] and gw(bob)['on']),('never on',gw(ann),gw(bob)))
            pump(both,2.5,lambda:False)   # the porters settle
            wear(ann,600)
            oracle(pump(both,12,lambda:durability(bob)==600),('Bob\'s copy never followed Ann\'s',durability(bob),gw(ann),gw(bob)))
            oracle(durability(ann)==600 and gw(bob)['set']==1,('one write',gw(bob)))
            wear(bob,300)
            oracle(pump(both,12,lambda:durability(bob)==600),('Bob\'s copy wore faster and stayed so',durability(bob),gw(bob)))
            pump(both,4,lambda:False)
            oracle(durability(ann)==600 and gw(ann)['set']==0,('the builder followed a copy',durability(ann),gw(ann)))
            sets=gw(bob)['set']
            wear(ann,595)   # 5 below: less than the threshold (20 of 1000)
            pump(both,8,lambda:False)
            oracle(durability(bob)==600 and gw(bob)['set']==sets,('a difference below the threshold was followed',durability(bob),gw(bob)))
        finally:
            for g in both:g.close()
            server.stop()
    with tempfile.TemporaryDirectory() as folder:
        server=Server(world,folder,free_port(),'--policy-set','build=nobody');ann=game(folder,library,server,'Ann',1);bob=game(folder,library,server,'Bob',2);both=[ann,bob]
        try:
            oracle(pump(both,8,lambda:gw(ann)['on'] and gw(bob)['on']),'never on');pump(both,2.5,lambda:False)
            wear(ann,600);pump(both,8,lambda:False)
            oracle(durability(bob)==1000 and gw(ann)['said']>=1,('followed on a server where nobody builds',durability(bob),gw(ann)))
        finally:
            for g in both:g.close()
            server.stop()
if __name__=='__main__':
    world=str(Path(sys.argv[1]).resolve())
    if len(sys.argv)==3:run(world,Path(sys.argv[2]).resolve())
    else:
        run(world,ROOT/'build/fake.so')
        r=subprocess.run([sys.executable,'-B',__file__,world,str(ROOT/'build/fake-wear-threshold.so')],capture_output=True,text=True,timeout=300)
        assert r.returncode==1 and 'test-mode oracle' in r.stderr,('SURVIVED fake-wear-threshold.so',r.returncode,r.stderr[-500:])
        print('timefall wear (fake world): a copy follows its builder\'s durability, the builder follows nobody, a small difference is left, nothing on a server where nobody builds')
