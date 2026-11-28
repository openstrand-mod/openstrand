"""Signals of the players near in group play (group_signals, group_shout; the relay's broadcast mode), in the fake world
through the real server: four copies of the real mod (fake.so, each with a log folder of its own) and the real
openstrand-server. Ann, Bob and Cee stand a few metres apart, Dee far away. Ann's gauges (blood 90 %, stamina 30 %) are on her
tag in Bob's game; Ann goes down and gets up, Bob is caught by BTs and gets free, Cee calls out: each line is told once
by name in the info log of the two others near (and Cee's call voiced on her body there), never in the player's own game
and never at Dee's. Every log's chain holds.

A stand-in from coop-swarm --signals beside one game is told and voiced the same way (what the live smoke test uses).

  python3 test_signals_group.py WORLD                     the test, then its mutant build
  python3 test_signals_group.py WORLD LIBRARY PROPERTY    one property (signals, swarm) against another build
"""
import ctypes as c
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile

from test_others_broadcast import Game, KEY, free_port, oracle as broadcast_oracle, others, run
from test_bugmark_group import logs, verify_chain

ROOT=Path(__file__).resolve().parent
def oracle(ok,what):
    if not ok:raise AssertionError('signals-group oracle: '+str(what))
def signals(s):return s['group_signals']
def told(g,line):return g.status()['notices_shown'].count(line)

def group_signals(library,world):
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);port,relay=free_port(),free_port(socket.SOCK_DGRAM)
        env=dict(os.environ,XDG_STATE_HOME=str(root/'state-world'))
        server=subprocess.Popen([world,'--port',str(port),'--relay-port',str(relay),'--relay-key',KEY],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,env=env)
        games=[];before=os.environ.get('XDG_STATE_HOME');states={}
        try:
            oracle('listening' in server.stdout.readline(),'openstrand-server did not start')
            for name,at,player in [('Ann',(10,20,30),1),('Bob',(13,20,30),2),('Cee',(10,26,30),3),('Dee',(10,20,3000),4)]:
                states[name]=root/('state-'+name);os.environ['XDG_STATE_HOME']=str(states[name])
                games.append(Game(folder,library,name,at,player,0,relay,{'group_signals':True,'group_shout':True}))
            a,b,cc,d=games
            for g in games:
                g.lib.mod_test_set_vitals.argtypes=[c.c_int,c.c_int];g.lib.mod_test_set_call.argtypes=[c.c_int]
                g.lib.mod_test_set_gauges.argtypes=[c.c_float]*4
            broadcast_oracle(run(games,15,lambda:all(others(g.status())['bodies']==2 for g in (a,b,cc))),('the games never saw each other',[others(g.status()) for g in games]))
            oracle(all(signals(g.status())['on'] for g in games),('group signals on',[signals(g.status()) for g in games]))
            # Ann's gauges: on her tag in Bob's game.
            a.lib.mod_test_set_gauges(900,1000,300,1000)
            oracle(run(games,8,lambda:'Ann  B90 S30' in b.status()['label_names']),('her gauges never reached his tag',signals(a.status()),b.status()['label_names']))
            # Ann down, then up; Bob caught, then free; Cee calls out. Each told at the two others near.
            steps=[(lambda:a.lib.mod_test_set_vitals(1,0),'Ann is down.',(b,cc)),(lambda:a.lib.mod_test_set_vitals(0,0),'Ann is back on his feet.',(b,cc)),
                   (lambda:b.lib.mod_test_set_vitals(0,1),'Bob has been caught by BTs.',(a,cc)),(lambda:b.lib.mod_test_set_vitals(0,0),'Bob got free.',(a,cc)),
                   (lambda:cc.lib.mod_test_set_call(1),'Cee is calling out.',(a,b))]
            for act,line,near in steps:
                act()
                oracle(run(games,10,lambda:all(told(g,line)==1 for g in near)),('never told',line,[g.status()['notices_shown'] for g in near]))
            cc.lib.mod_test_set_call(0)
            run(games,3)   # anything more that would arrive
            got={g.name:g.status() for g in games}
        finally:
            for g in games:g.close()
            server.terminate()
            try:server.wait(timeout=10)
            except subprocess.TimeoutExpired:server.kill();server.wait()
            if before is None:os.environ.pop('XDG_STATE_HOME',None)
            else:os.environ['XDG_STATE_HOME']=before
        text={}
        for name,state in states.items():
            files=logs(state,'game');oracle(len(files)==1,('one game log',name,files))
            text[name]=files[0].read_text(encoding='utf-8');verify_chain(files[0])
        s={n:signals(v) for n,v in got.items()};shown={n:v['notices_shown'] for n,v in got.items()}
        lines={'Ann':['Ann is down.','Ann is back on his feet.'],'Bob':['Bob has been caught by BTs.','Bob got free.'],'Cee':['Cee is calling out.']}
        everything=[l for v in lines.values() for l in v]
        # Each line exactly once at the two others near, in order; none of his own in a player's game; nothing at Dee's.
        for name,own in lines.items():
            oracle(not any(l in shown[name] for l in own),('his own line in his game',name,shown[name]))
            for other in ('Ann','Bob','Cee'):
                if other==name:continue
                at=[shown[other].index(l) for l in own]
                oracle(all(shown[other].count(l)==1 for l in own) and at==sorted(at),('told once, in order',other,own,shown[other]))
        oracle(not any(l in shown['Dee'] for l in everything) and s['Dee']['told']==0 and s['Dee']['voiced']==[],('the far player',shown['Dee'],s['Dee']))
        oracle(s['Ann']['told']==3 and s['Bob']['told']==3 and s['Cee']['told']==4,('lines told',s))
        # Cee's call voiced on her body at Ann's and Bob's, once; nobody else's.
        oracle(s['Ann']['voiced']==[3] and s['Bob']['voiced']==[3] and s['Cee']['voiced']==[],('the call voiced',s))
        oracle('SHOUT voiced on the body of 3, container 0' in text['Ann'],('Ann\'s log',text['Ann'][-1500:]))
        # Ann's gauges as she published them (health byte blood 90, stamina byte 30); Dee reads none of hers.
        oracle(s['Ann']['gauges']==[90,30],('her gauges',s['Ann']))
        oracle(not any('B90' in l for l in got['Dee']['label_names']),('the far player\'s tags',got['Dee']['label_names']))

def swarm_signals(library,world):
    """A stand-in from coop-swarm --signals beside one game: its down, caught and call told by its name, its gauges on
    its tag, its call voiced; what the live smoke test relies on."""
    swarm=ROOT/'build/coop-swarm'
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);port,relay=free_port(),free_port(socket.SOCK_DGRAM)
        env=dict(os.environ,XDG_STATE_HOME=str(root/'state-world'))
        server=subprocess.Popen([world,'--port',str(port),'--relay-port',str(relay),'--relay-key',KEY],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,env=env)
        stand=None;game=None;before=os.environ.get('XDG_STATE_HOME')
        try:
            oracle('listening' in server.stdout.readline(),'openstrand-server did not start')
            os.environ['XDG_STATE_HOME']=str(root/'state-Ann')
            game=Game(folder,library,'Ann',(10,20,30),1,0,relay,{'group_signals':True,'group_shout':True})
            # The stand-in two metres from her (the core's axes: x, y up, z), standing still.
            stand=subprocess.Popen([str(swarm),'--relay','127.0.0.1:%d'%relay,'--key',KEY,'--mode','broadcast','--count','1','--centre','12','30','20',
                                    '--radius','0','--speed','0','--seconds','60','--signals'],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
            lines=['Sam 1001 is down.','Sam 1001 is back on his feet.','Sam 1001 has been caught by BTs.','Sam 1001 got free.','Sam 1001 is calling out.']
            oracle(run([game],40,lambda:all(l in game.status()['notices_shown'] for l in lines)),('the stand-in\'s signals never told',game.status()['notices_shown'],signals(game.status())))
            oracle(run([game],5,lambda:'Sam 1001  B80 S50' in game.status()['label_names']),('its gauges never on its tag',game.status()['label_names']))
            got=game.status()
        finally:
            if stand:stand.kill();stand.wait()
            if game:game.close()
            server.terminate()
            try:server.wait(timeout=10)
            except subprocess.TimeoutExpired:server.kill();server.wait()
            if before is None:os.environ.pop('XDG_STATE_HOME',None)
            else:os.environ['XDG_STATE_HOME']=before
        shown=got['notices_shown'];at=[shown.index(l) for l in lines]
        oracle(at==sorted(at),('in order',shown))
        oracle(signals(got)['voiced']==[1001],('its call voiced',signals(got)))

def help_markers(library,world):
    """A marker on a player near who is down or caught: Ann goes down, and the games of Bob and Cee (near) show a "down"
    HUD marker on her place, Dee's (far) and her own none; she gets up and Bob is caught: hers is gone everywhere, his
    "caught" marker shows at Ann's and Cee's; he gets free: no marker anywhere."""
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);port,relay=free_port(),free_port(socket.SOCK_DGRAM)
        env=dict(os.environ,XDG_STATE_HOME=str(root/'state-world'))
        server=subprocess.Popen([world,'--port',str(port),'--relay-port',str(relay),'--relay-key',KEY],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,env=env)
        games=[];before=os.environ.get('XDG_STATE_HOME')
        DOWN,CAUGHT=0x4844,0x4843
        def marks(g):return [(m['tag'],[round(x) for x in m['at']]) for m in g.status()['group_help']]
        try:
            oracle('listening' in server.stdout.readline(),'openstrand-server did not start')
            for name,at,player in [('Ann',(10,20,30),1),('Bob',(13,20,30),2),('Cee',(10,26,30),3),('Dee',(10,20,3000),4)]:
                os.environ['XDG_STATE_HOME']=str(root/('state-'+name))
                games.append(Game(folder,library,name,at,player,0,relay,{'group_signals':True}))
            a,b,cc,d=games
            for g in games:g.lib.mod_test_set_vitals.argtypes=[c.c_int,c.c_int]
            broadcast_oracle(run(games,15,lambda:all(others(g.status())['bodies']==2 for g in (a,b,cc))),('the games never saw each other',[others(g.status()) for g in games]))
            oracle(all(marks(g)==[] for g in games),('no marker before',[marks(g) for g in games]))
            a.lib.mod_test_set_vitals(1,0)
            oracle(run(games,10,lambda:marks(b)==[(DOWN,[10,20,30])] and marks(cc)==[(DOWN,[10,20,30])]),('Ann\'s down marker never shown',[marks(g) for g in games]))
            run(games,1);oracle(marks(a)==[] and marks(d)==[],('her own game and the far one',marks(a),marks(d)))
            a.lib.mod_test_set_vitals(0,0);b.lib.mod_test_set_vitals(0,1)
            oracle(run(games,10,lambda:marks(a)==[(CAUGHT,[13,20,30])] and marks(cc)==[(CAUGHT,[13,20,30])] and marks(b)==[]),('Bob\'s caught marker, Ann\'s gone',[marks(g) for g in games]))
            oracle(marks(d)==[],('the far one',marks(d)))
            b.lib.mod_test_set_vitals(0,0)
            oracle(run(games,10,lambda:all(marks(g)==[] for g in games)),('the markers never went',[marks(g) for g in games]))
        finally:
            for g in games:g.close()
            server.terminate()
            try:server.wait(timeout=10)
            except subprocess.TimeoutExpired:server.kill();server.wait()
            if before is None:os.environ.pop('XDG_STATE_HOME',None)
            else:os.environ['XDG_STATE_HOME']=before

PROPERTIES=dict(signals=group_signals,swarm=swarm_signals,help=help_markers)
if __name__=='__main__':
    world=str(Path(sys.argv[1]).resolve())
    if len(sys.argv)==4:
        PROPERTIES[sys.argv[3]](Path(sys.argv[2]).resolve(),world)
    else:
        for name,check in PROPERTIES.items():check(ROOT/'build/fake.so',world)
        # The mutant: the others' flags are never looked at.
        for prop in ('signals','help'):
            r=subprocess.run([sys.executable,'-B',__file__,world,str(ROOT/'build/fake-signals-group.so'),prop],capture_output=True,text=True,timeout=300)
            assert r.returncode==1 and 'oracle' in r.stderr,('SURVIVED fake-signals-group.so',prop,r.returncode,r.stderr[-800:])
            print('KILLED fake-signals-group.so',prop)
        print('Signals in group play (fake world through openstrand-server): down, up, caught, free and a call told by name at the players near, the call voiced, gauges on the tag, nothing at home or far; a marker on a player near while he is down or caught')
