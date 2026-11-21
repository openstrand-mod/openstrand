"""Vehicles left for the others (parked.h, config parked_vehicles) in the fake world through the real server: two copies
of the real mod (fake.so) with their notice tokens. Ann drives a truck and gets out: a short stop tells nothing; out
longer, the server has it, and Bob's game asks for a copy at its place (the fake world makes it at once). Ann gets in
again: it goes from Bob's world. She leaves it again; Bob gets into the copy: taken (the server lists it to nobody, Ann
cannot bring it back), and the copy stays in Bob's world; Bob leaves it in turn and it reaches Ann's world as his.
With the server's rule cargo=off nothing is told or made.

  python3 test_parked_group.py WORLD
"""
import ctypes as c
from pathlib import Path
import sys
import tempfile
import test_strand_notices as strand
from test_testmode import Game,oracle
TRUCK=0x51000
def game(folder,server,name,player):   # player: a label only (player_id needs a relay)
    server.sign_in(name);t=server.notice_token(name);f=Path(folder)/name;f.mkdir()
    g=Game(f,Path(__file__).resolve().parent/'build/fake.so',dict(nickname=name,parked_vehicles=True,strand_notices=True,strand_token=t,
                                                                   online_server='http://127.0.0.1:%d/%s/auth/ds'%(server.port,strand.PREFIX)))
    g.lib.mod_test_set_ride.argtypes=[c.c_uint64,c.c_int,c.POINTER(c.c_double)]
    g.lib.mod_test_parked.argtypes=[c.c_char_p,c.c_uint];g.lib.mod_test_parked.restype=c.c_uint
    return g
def ride(g,entity,at=None):g.lib.mod_test_set_ride(entity,2,(c.c_double*3)(*at) if at else None)
def copies(g):
    b=c.create_string_buffer(4000);g.lib.mod_test_parked(b,4000)
    return [(p[0],int(p[1]),int(p[2]),tuple(float(v) for v in p[3:6])) for p in (i.split(',') for i in b.value.decode().split(';') if i)]
def state(g):return g.status()['parked_vehicles']
def pump(games,seconds,until):
    for _ in range(int(seconds/.05)):
        for g in games:g.pump(.025)
        if until():return True
    return until()
def main(world):
    with tempfile.TemporaryDirectory() as folder:
        server=strand.Server(world,folder,strand.free_port());both=[]
        try:
            ann=game(folder,server,'Ann',11);both.append(ann);bob=game(folder,server,'Bob',22);both.append(bob)
            oracle(pump(both,6,lambda:state(ann)['on'] and state(bob)['on'] and state(bob)['reads']>=1),('not on',state(ann),state(bob)))
            # A short stop: out and in again within the wait: nothing told.
            ride(ann,TRUCK,(40,25,30));pump(both,.6,lambda:False);ride(ann,0);pump(both,1.2,lambda:False);ride(ann,TRUCK);pump(both,.6,lambda:False)
            oracle(state(ann)['parks']==0,('a short stop was told',state(ann)))
            # Out for good: told once, and Bob's world gets a copy at its place.
            ride(ann,0)
            oracle(pump(both,12,lambda:len(copies(bob))==1),('no copy at Bob',state(ann),state(bob),copies(bob)))
            vid,entity,kind,at=copies(bob)[0]
            oracle(kind==2 and at==(40.0,25.0,30.0) and vid.startswith('y'),('copy',copies(bob)))
            oracle(state(ann)['parks']==1 and state(ann)['parked_here']==1 and copies(ann)==[],('Ann',state(ann),copies(ann)))
            # Ann gets in again: it goes from Bob's world.
            ride(ann,TRUCK)
            oracle(pump(both,10,lambda:copies(bob)==[]),('the copy stayed after Ann drove again',state(ann),state(bob),copies(bob)))
            oracle(state(ann)['backs']==1 and state(bob)['removed']==1,('back',state(ann),state(bob)))
            # She leaves it again; Bob gets into the copy: his.
            ride(ann,0)
            oracle(pump(both,12,lambda:len(copies(bob))==1),('no second copy at Bob',state(ann),state(bob)))
            vid2,entity2,_,_=copies(bob)[0];oracle(vid2!=vid,('a new id',vid,vid2))
            ride(bob,entity2)
            oracle(pump(both,8,lambda:state(bob)['takes']==1 and state(bob)['copies']==0),('no take',state(bob)))
            pump(both,4,lambda:False)
            oracle(state(bob)['listed']==0 and state(ann)['lost']==0,('still listed after the take',state(bob),state(ann)))
            oracle(copies(bob)==[(vid2,entity2,2,(40.0,25.0,30.0))],('the taken copy left Bob\'s world',copies(bob)))
            # Ann driving her own truck again now finds it gone on the server (409), nothing else changes.
            ride(ann,TRUCK);oracle(pump(both,6,lambda:state(ann)['lost']==1),('Ann\'s back after the take',state(ann)))
            # Bob leaves the vehicle he took: it reaches Ann's world as his.
            ride(bob,0)
            oracle(pump(both,12,lambda:len(copies(ann))==1),('Bob\'s left vehicle never reached Ann',state(bob),state(ann)))
            oracle(state(bob)['parks']==1,('Bob parks',state(bob)))
            print('PARKED fake world: park after the wait, copy made, back removes it, a take is the taker\'s, and his left vehicle reaches the owner')
        finally:
            for g in both:g.close()
            server.stop()
    with tempfile.TemporaryDirectory() as folder:
        server=strand.Server(world,folder,strand.free_port());server.stop();server.start('--name','North','--policy-set','cargo=off')
        both=[]
        try:
            ann=game(folder,server,'Ann',11);both.append(ann);bob=game(folder,server,'Bob',22);both.append(bob)
            oracle(pump(both,6,lambda:state(bob)['reads']>=1),('no reads',state(bob)))
            ride(ann,TRUCK,(40,25,30));pump(both,.6,lambda:False);ride(ann,0);pump(both,8,lambda:False)
            oracle(state(ann)['parks']==1 and state(ann)['parked_here']==0 and state(bob)['listed']==0 and copies(bob)==[],('rule off',state(ann),state(bob)))
            print('PARKED fake world: with cargo=off the server refuses and nothing is made')
        finally:
            for g in both:g.close()
            server.stop()
if __name__=='__main__':main(str(Path(sys.argv[1]).resolve()))
