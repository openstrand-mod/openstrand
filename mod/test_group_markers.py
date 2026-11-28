"""Map markers shared (groupmarkers.h, config group_markers) in the fake world through the real server: two copies of the
real mod (fake.so), each with its notice token. Ann's pins (the fake user-marker block: three of hers and one the mod placed
for the partner path) reach Bob's map with their places, Ann's map and her name; the mod's own pin never does; a pin she
removes goes; a menu (no block) changes nothing on Bob's map; Ann never sees her own; with the server's rule map=off
nothing is said or shown.

  python3 test_group_markers.py WORLD                 the test, then its mutant build
  python3 test_group_markers.py WORLD FAKE_LIBRARY    the test against another build
"""
import ctypes as c
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time
import test_strand_notices as strand
from test_testmode import Game,oracle
ROOT=Path(__file__).resolve().parent
class Server(strand.Server):
    def __init__(self,world,folder,port,*rules):
        self.world,self.folder,self.port=world,Path(folder),port;self.data,self.trace=self.folder/'world.json',self.folder/'calls.log';self.process=None
        self.start('--name','North',*rules)
import os as _os,sys as _sys;_sys.path.insert(0,_os.path.join(_os.path.dirname(_os.path.abspath(__file__)),'..','tools'));import testports as _testports  # race-free ports (tools/testports.py)
def free_port(): return _testports.free_port()
LIBRARY=Path(__file__).resolve().parent/'build/fake.so'
def game(folder,server,name):
    server.sign_in(name);t=server.notice_token(name);f=Path(folder)/name;f.mkdir()
    g=Game(f,LIBRARY,dict(nickname=name,group_markers=True,strand_token=t,online_server='http://127.0.0.1:%d/%s/auth/ds'%(server.port,strand.PREFIX)))
    g.lib.mod_test_pins.argtypes=[c.c_char_p,c.c_uint];g.lib.mod_test_pins.restype=c.c_uint
    g.lib.mod_test_set_user_markers.argtypes=[c.c_char_p];g.lib.mod_test_set_user_markers.restype=c.c_int;g.lib.mod_test_set_area.argtypes=[c.c_uint]
    return g
def pins(g):
    b=c.create_string_buffer(8000);g.lib.mod_test_pins(b,8000)
    out=[]
    for i in b.value.decode().split(';'):
        if i:x,y,z,area,label=i.split(',',4);out.append((float(x),float(y),float(z),int(area),label))
    return sorted(out)
def mark(g,spec):oracle(g.lib.mod_test_set_user_markers(spec.encode())==1,('user markers refused',spec))
def pump(games,seconds,until):
    end=time.monotonic()+seconds
    while time.monotonic()<end:
        for g in games:g.pump(.03)
        if until():return True
    return until()
def main(world):
    with tempfile.TemporaryDirectory() as folder:
        server=Server(world,folder,free_port());ann=game(folder,server,'Ann');bob=game(folder,server,'Bob')
        try:
            ann.lib.mod_test_set_area(200)
            mark(ann,'100,-50,7,0,0;110,-40,7.5,1,0;111,-41,7.5,1,1;50,50,5,4,0,s')
            state=lambda g:g.status()['group_markers']
            oracle(pump([ann,bob],15,lambda:len(pins(bob))>=3),('Ann\'s pins not on Bob\'s map',pins(bob),state(ann),state(bob)))
            want=[(100,-50,7,200,"Ann's marker"),(110,-40,7.5,200,"Ann's marker"),(111,-41,7.5,200,"Ann's marker")]
            oracle(pins(bob)==want,('places, map or name',pins(bob)))
            oracle(state(ann)['own']==3 and state(ann)['said']>=1 and state(bob)['on'] and state(bob)['players']==1,('counters',state(ann),state(bob)))
            oracle(pins(ann)==[],('Ann sees her own pins',pins(ann)))
            # She removes a pin of her route: it goes from Bob's map.
            mark(ann,'100,-50,7,0,0;110,-40,7.5,1,0;50,50,5,4,0,s')
            oracle(pump([ann,bob],12,lambda:len(pins(bob))==2),('removed pin still shown',pins(bob)))
            oracle(pins(bob)==want[:2],('the wrong pin went',pins(bob)))
            # A menu (no block): nothing said, Bob keeps her pins.
            mark(ann,'none');said=state(ann)['said']
            pump([ann,bob],5,lambda:False)
            oracle(pins(bob)==want[:2],('a menu changed Bob\'s map',pins(bob)))
            # All removed: none left.
            mark(ann,'50,50,5,4,0,s')
            oracle(pump([ann,bob],12,lambda:pins(bob)==[]),('cleared pins still shown',pins(bob)))
            oracle(state(ann)['said']>said,('nothing said after the menu',state(ann)))
        finally:
            ann.close();bob.close();server.stop()
    with tempfile.TemporaryDirectory() as folder:
        server=Server(world,folder,free_port(),'--policy-set','map=off');ann=game(folder,server,'Ann');bob=game(folder,server,'Bob')
        try:
            mark(ann,'100,-50,7,0,0')
            state=lambda g:g.status()['group_markers']
            oracle(pump([ann,bob],8,lambda:state(ann)['refused']>=1 and state(bob)['reads']>=2),('no refusal or reads',state(ann),state(bob)))
            oracle(not state(bob)['on'] and pins(bob)==[],('rule off',state(bob),pins(bob)))
        finally:
            ann.close();bob.close();server.stop()
    print('map markers shared (fake world): pins reach the others with place, map and name, the mod\'s own never; a removed pin goes; a menu keeps them; map=off says and shows nothing')
if __name__=='__main__':
    world=str(Path(sys.argv[1]).resolve())
    if len(sys.argv)>2:
        LIBRARY=Path(sys.argv[2]).resolve()
        main(world)
    else:
        main(world)
        r=subprocess.run([sys.executable,'-B',__file__,world,str(ROOT/'build/fake-groupmarkers-stamped.so')],capture_output=True,text=True,timeout=120)
        assert r.returncode==1 and 'oracle' in r.stderr,('SURVIVED fake-groupmarkers-stamped.so',r.returncode,r.stderr[-800:])
        print('KILLED fake-groupmarkers-stamped.so')
