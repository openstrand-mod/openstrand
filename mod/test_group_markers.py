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
def game(folder,server,name,extra=None):
    server.sign_in(name);t=server.notice_token(name);f=Path(folder)/name;f.mkdir()
    conf=dict(nickname=name,group_markers=True,strand_token=t,online_server='http://127.0.0.1:%d/%s/auth/ds'%(server.port,strand.PREFIX))
    conf.update(extra or {})
    g=Game(f,LIBRARY,conf)
    g.lib.mod_test_pins.argtypes=[c.c_char_p,c.c_uint];g.lib.mod_test_pins.restype=c.c_uint
    g.lib.mod_test_set_user_markers.argtypes=[c.c_char_p];g.lib.mod_test_set_user_markers.restype=c.c_int;g.lib.mod_test_set_area.argtypes=[c.c_uint]
    g.lib.mod_test_cases.argtypes=[c.c_char_p];g.lib.mod_test_cases.restype=c.c_int
    return g
def cases(g):
    """The fake game's ledger records, as its status shows them."""
    return g.status()['group_cases']['records']
def command(g,text):oracle(g.lib.mod_test_cases(text.encode())==1,('fake cargo command',text))
def markers(g):
    m=g.status()['case_markers'];return m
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
    # A story case on the ground: its marker on the HUD and its pin on the map (case_markers), at the ledger's place; the
    # pin goes when the case is taken. The games need player_map for the map half (its hook is what the map's icons attach to).
    with tempfile.TemporaryDirectory() as folder:
        server=Server(world,folder,free_port());extra=dict(player_map=True,player_hud=True,group_markers=False)
        ann=game(folder,server,'Ann',extra);bob=game(folder,server,'Bob',extra)
        try:
            for g in (ann,bob):
                g.lib.mod_test_set_area(200)
                command(g,'order 1000 open');command(g,'order 1000 story 3 no 7 cat main name CaseOrder')
            pump([ann,bob],3,lambda:False)
            command(ann,'add 1026 carried 1000 1')   # the order's unit 1 on Ann's back
            oracle(pump([ann,bob],25,lambda:any(r['case']=='u1000.1' for r in cases(ann))),('the unit never reached the ledger',ann.status()['group_cases']))
            command(ann,'drop 1026')
            oracle(pump([ann,bob],25,lambda:any(r['case']=='u1000.1' and not r['carried'] for r in cases(bob))),('the unit never lay on the ground for Bob',bob.status()['group_cases']))
            oracle(pump([ann,bob],20,lambda:len(markers(bob)['pins'])==1),('no case pin on Bob\'s map',markers(bob),pins(bob)))
            m=markers(bob);pin=m['pins'][0]
            oracle(pin['label']=='Order 7 case 2 (ground)',('the pin label',pin))
            oracle(abs(pin['at'][0]-10)<2 and abs(pin['at'][1]-20)<2 and abs(pin['at'][2]-30)<2,('the pin place',pin))
            oracle(len(m['marks'])==1 and m['marks'][0]['label'].startswith('Case 2') and abs(m['marks'][0]['at'][0]-10)<2,('the HUD marker',m))
            oracle(any(p[4]=='Order 7 case 2 (ground)' for p in pins(bob)),('the pin the map draws',pins(bob)))
            # The feature health (modstatus.h) in the status document: the ledger and the markers run, nothing is refused or failing.
            oracle(pump([ann,bob],20,lambda:'1 case marked' in bob.status()['health']['features']['case_markers']['now']),('the markers\' own count',bob.status()['health']))   # the "now" texts are set once a second
            h=bob.status()['health'];fs=h['features']
            oracle(fs['case_ledger']['state']=='on' and fs['case_markers']['state']=='on' and h['problems']==0,('the health of the story features',h))
            oracle('1 case marked' in fs['case_markers']['now'] and all(set(f)>={'state','reason','since','failures','now'} for f in fs.values()),('the health shape',h))
            oracle(not [k for k,f in fs.items() if f['state'] in ('unavailable','failing')],('a feature is not working',h))
        finally:
            ann.close();bob.close();server.stop()
    print('map markers shared (fake world): pins reach the others with place, map and name, the mod\'s own never; a removed pin goes; a menu keeps them; map=off says and shows nothing; a story case on the ground is marked on the HUD and pinned on the map')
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
