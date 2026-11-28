"""A route challenge started together (docs/reference/features/route-challenges.md, "Starting together"), in the fake
world through the real server: four copies of the real mod (fake.so) in group play with route_together and the real
openstrand-server. Ann and Bob stand at the start of the same challenge, Cee a few metres away with another challenge, Dee
300 m off with the same one. Ann's K: her game asks the relay for a start (RaceStart), the relay answers RaceGo to
her and the players near at once; Ann's and Bob's games count down in the info log ("You start ... together in 5 s.",
"Ann starts ... together in 5 s.", ..., "Go!") and start their runs at the same moment (their clocks within 300 ms of
each other); Cee's game ignores it (another challenge), Dee's never hears of it. Bob waits 3 s at the start after the
moment: his time is 3 s longer. Both walk to the finish; Ann's result, sent to the server's challenge board, is
counted. Every log's chain holds.

  python3 test_route_together.py WORLD                     the test, then its mutant build (fake-route-together.so)
  python3 test_route_together.py WORLD LIBRARY PROPERTY    one property (together) against another build
"""
import ctypes as c
import json
import os
from pathlib import Path
import re
import socket
import subprocess
import sys
import tempfile
import time
import urllib.request

from test_others_broadcast import Game, KEY, free_port, oracle as broadcast_oracle, others, run
from test_bugmark_group import logs, verify_chain

ROOT=Path(__file__).resolve().parent
sys.path.insert(0,str(ROOT.parent/'world'))
from test_challenges import route as make_route   # the DSR1 encoder written in Python (a second reading of the format)

def oracle(ok,what):
    if not ok:raise AssertionError('route-together oracle: '+str(what))
def route(s):return s['route']

def press(g,script):
    g.lib.mod_test_run_stamp.restype=c.c_char_p
    (g.root/'pad.script').write_text(f'pad {g.lib.mod_test_run_stamp().decode()}\n'+script)
def walk(games,paths,speed):
    """Moves each game's porter along its path (game axes, z up) at `speed` m/s in real time, all at once."""
    began=time.monotonic();longest=max(sum(((b[0]-a[0])**2+(b[1]-a[1])**2)**.5 for a,b in zip(p,p[1:])) for p in paths)
    while True:
        travelled=(time.monotonic()-began)*speed
        for g,p in zip(games,paths):
            left=travelled
            for a,b in zip(p,p[1:]):
                d=((b[0]-a[0])**2+(b[1]-a[1])**2)**.5
                if left<=d:f=left/d if d else 1;g.place(tuple(a[i]+(b[i]-a[i])*f for i in range(3)));break
                left-=d
            else:g.place(p[-1])
        run(games,0.02)
        if travelled>=longest:return

def together(library,world):
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);port,relay=free_port(),free_port(socket.SOCK_DGRAM)
        env=dict(os.environ,XDG_STATE_HOME=str(root/'state-world'))
        server=subprocess.Popen([world,'--port',str(port),'--relay-port',str(relay),'--relay-key',KEY,'--data',str(root/'world.json')],
                                stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,env=env)
        # Presence axes (x, y up, z): a 60 m straight route along the game's x at height 5; Cee's runs along y.
        line,line_id=make_route('Together',[(0,5,0),(30,5,0),(60,5,0)])
        other,_=make_route('Other',[(0,5,0),(0,5,30),(0,5,60)])
        games=[];before=os.environ.get('XDG_STATE_HOME');states={}
        try:
            oracle('listening' in server.stdout.readline(),'openstrand-server did not start')
            for name,at,player,challenge in [('Ann',(0,0,5),1,line),('Bob',(3,0,5),2,line),('Cee',(2,3,5),3,other),('Dee',(0,300,5),4,line)]:
                states[name]=root/('state-'+name);os.environ['XDG_STATE_HOME']=str(states[name])
                games.append(Game(folder,library,name,at,player,0,relay,{'virtual_pad':True,'notices':True,'route':challenge,'route_together':True}))
            a,b,cc,d=games
            broadcast_oracle(run(games,15,lambda:all(others(g.status())['bodies']>=2 for g in (a,b,cc))),('the games never saw each other',[others(g.status()) for g in games]))
            oracle(all(route(g.status())['state']=='ready' for g in (a,b,cc)),('not at the start',[route(g.status()) for g in games]))
            press(a,'key K 250\nwait 250\n')
            oracle(run(games,6,lambda:route(a.status())['held'] and route(b.status())['held']),('no countdown',[route(g.status()) for g in games]))
            asked=time.monotonic()
            oracle(run(games,8,lambda:route(a.status())['state']=='running' and route(b.status())['state']=='running'),('the run never started',[route(g.status()) for g in games]))
            started=time.monotonic()-asked
            sa,sb=route(a.status()),route(b.status())
            oracle(sa['together'] and sb['together'] and abs(sa['elapsed_ms']-sb['elapsed_ms'])<=300,('not started together',sa,sb))
            oracle(4.3<=started<=5.6,('the countdown',started))
            oracle(not route(cc.status())['held'] and route(cc.status())['state']=='ready' and not route(d.status())['held'],('Cee or Dee held',route(cc.status()),route(d.status())))
            # Ann goes at once; Bob waits 3 s at the start, then both walk the 60 m (Bob 3 s behind).
            walk([a],[[(0,0,5),(62,0,5)]],15)
            hold_end=time.monotonic()+max(0,3-(time.monotonic()-asked-started))
            while time.monotonic()<hold_end:run(games,0.05)
            walk([b],[[(3,0,5),(62,0,5)]],15)
            oracle(run(games,4,lambda:route(a.status())['state']=='finished' and route(b.status())['state']=='finished'),('not finished',route(a.status()),route(b.status())))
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
        ra,rb=route(got['Ann']),route(got['Bob'])
        oracle(rb['elapsed_ms']-ra['elapsed_ms']>=2500,('Bob waited 3 s at the start: his time is longer',ra,rb))
        oracle('ROUTE start together asked' in text['Ann'] and 'ROUTE start together from You: the run starts in 5000 ms' in text['Ann'],('Ann\'s log',text['Ann'][-1500:]))
        oracle('ROUTE start together from Ann: the run starts in 5000 ms' in text['Bob'],('Bob\'s log',text['Bob'][-1500:]))
        for name,first in (('Ann','You start Together together in 5 s.'),('Bob','Ann starts Together together in 5 s.')):
            shown=got[name]['notices_shown']
            oracle(first in shown and 'Go!' in shown and 'Together started together.' in shown,('the countdown in the info log',name,shown))
        oracle('ROUTE start together from Ann ignored: another challenge' in text['Cee'],('Cee\'s log',text['Cee'][-1500:]))
        oracle('ROUTE start together from' not in text['Dee'],('Dee heard of it',text['Dee'][-1500:]))
        # Ann's result on the server's board (published first): counted, though it began at the common moment.
        m=re.search(r'ROUTE result finished (\d+) ms track=(DST1-[0-9A-Z-]+)',text['Ann']);oracle(m,('Ann\'s result line',text['Ann'][-800:]))
        mb=re.search(r'ROUTE result finished (\d+) ms track=(DST1-[0-9A-Z-]+)',text['Bob']);oracle(mb,('Bob\'s result line',text['Bob'][-800:]))
        server=subprocess.Popen([world,'--port',str(port),'--data',str(root/'world.json')],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,env=env)
        try:
            seen=[server.stdout.readline() for _ in range(2)]   # a world file is loaded first ("world loaded: ...")
            oracle(any('listening' in l for l in seen),('openstrand-server did not start again',seen))
            def coop(call,body):
                req=urllib.request.Request(f'http://127.0.0.1:{port}/coop/{call}',data=json.dumps(body).encode(),method='POST',headers={'Content-Type':'application/json'})
                with urllib.request.urlopen(req,timeout=5) as r:return json.loads(r.read())
            made=coop('challenge-publish',{'player':'ann','route':line,'name':'Ann'})
            for who,res in (('ann',m),('bob',mb)):
                placed=coop('challenge-result',{'player':who,'challenge':made['id'],'track':res.group(2),'name':who})
                oracle(placed.get('place') in (1,2),('the result on the board',who,placed))
        finally:
            server.terminate();server.wait(timeout=10)

PROPERTIES=dict(together=together)
if __name__=='__main__':
    world=str(Path(sys.argv[1]).resolve())
    if len(sys.argv)==4:
        PROPERTIES[sys.argv[3]](Path(sys.argv[2]).resolve(),world)
    else:
        for name,check in PROPERTIES.items():check(ROOT/'build/fake.so',world)
        # The mutant: K at the start asks for no start.
        r=subprocess.run([sys.executable,'-B',__file__,world,str(ROOT/'build/fake-route-together.so'),'together'],capture_output=True,text=True,timeout=300)
        assert r.returncode==1 and 'oracle' in r.stderr,('SURVIVED fake-route-together.so',r.returncode,r.stderr[-800:])
        print('KILLED fake-route-together.so')
        print('A route challenge started together (fake world through openstrand-server): one countdown, one moment, the near players with the same challenge only; results counted')
