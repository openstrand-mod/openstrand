"""Deliveries made together in group play (group_together; the server's rule together), in the fake world through the
real server: four copies of the real mod (fake.so, each with a log folder of its own) and the real openstrand-server with its
relay in broadcast mode. Ann, Bob and Cee stand within 30 m of each other, Dee 3 km away. Ann takes order no. 414 (3
cases) and completes it: her game says it to the server with Bob and Cee, the server's own record of places credits
both and not Dee, Bob and Cee are told once in their info log who they delivered with, Ann is told who was credited,
Dee nothing, and Bob's like history on the server holds Ann's likes (type together). A completion with nobody near is
not said. Every log's chain holds.

  python3 test_together_group.py WORLD                     the test, then its mutant build
  python3 test_together_group.py WORLD LIBRARY PROPERTY    one property against another build
"""
import ctypes as c
import http.client
import json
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
    if not ok:raise AssertionError('together-group oracle: '+str(what))
def together(s):return s['group_together']
def shown(g):return g.status()['notices_shown']

def call(port,method,path,body=None,headers=None):
    h=http.client.HTTPConnection('127.0.0.1',port,timeout=5)
    try:
        h.request(method,path,body=json.dumps(body) if body is not None else None,headers=headers or {});r=h.getresponse();return r.status,json.loads(r.read() or b'{}')
    finally:h.close()

def group_together(library,world):
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);port,relay=free_port(),free_port(socket.SOCK_DGRAM)
        env=dict(os.environ,XDG_STATE_HOME=str(root/'state-world'))
        server=subprocess.Popen([world,'--port',str(port),'--relay-port',str(relay),'--relay-key',KEY],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,env=env)
        games=[];before=os.environ.get('XDG_STATE_HOME');states={}
        try:
            oracle('listening' in server.stdout.readline(),'openstrand-server did not start')
            for name,at,player in [('Ann',(10,20,30),1),('Bob',(14,20,30),2),('Cee',(10,40,30),3),('Dee',(10,20,3000),4)]:
                key=name.lower();status,given=call(port,'POST','/coop/notice-token',{'player':key});oracle(status==200,given)
                states[name]=root/('state-'+name);os.environ['XDG_STATE_HOME']=str(states[name])
                games.append(Game(folder,library,name,at,player,0,relay,{'group_together':True,'strand_notices':True,'strand_token':given['token'],
                                                                       'online_server':'http://127.0.0.1:%d/k/%s/auth/ds'%(port,key)}))
            a,b,cc,d=games
            for g in games:g.lib.mod_test_set_order.argtypes=[c.c_uint64,c.c_uint,c.c_uint,c.c_uint,c.c_int]
            broadcast_oracle(run(games,15,lambda:all(others(g.status())['bodies']==2 for g in (a,b,cc))),('the games never saw each other',[others(g.status()) for g in games]))
            oracle(run(games,8,lambda:all(together(g.status())['on'] for g in games)),('group together on',[together(g.status()) for g in games]))
            oracle(run(games,8,lambda:all(together(g.status())['near']==2 for g in (a,b,cc)) and together(d.status())['near']==0),('who is near',[together(g.status()) for g in games]))
            # Ann takes order no. 414 (3 cases), carries it a few seconds and hands it in.
            a.lib.mod_test_set_order(0x36330,414,3,4,0);run(games,4)
            a.lib.mod_test_set_order(0x36330,414,3,16,0)
            lines={'Bob':'Delivered together with Ann, Cee: order no. 414, 3 cases. 3 likes.','Cee':'Delivered together with Ann, Bob: order no. 414, 3 cases. 3 likes.',
                   'Ann':'Delivered together with Bob and Cee: they are credited.'}
            oracle(run(games,25,lambda:all(lines[g.name] in shown(g) for g in (a,b,cc))),('never told',[together(g.status()) for g in games],[shown(g) for g in (a,b,cc)]))
            # Dee, 3 km away, takes and hands in an order of her own: nobody near, nothing said.
            d.lib.mod_test_set_order(0x40000,500,1,4,0);run(games,3);d.lib.mod_test_set_order(0x40000,500,1,16,0)
            run(games,8)
            got={g.name:g.status() for g in games}
            # Bob's like history on the server: Ann's likes, of their own type.
            status,auth=call(port,'GET','/k/bob/auth/ds?provider=steam&display_name=Bob&code=00');oracle(status==200,auth)
            status,history=call(port,'POST','/gate/e/getLikeHistory',{'uid':'','since':0},{'Authorization':'Bearer '+auth['session']['token']});oracle(status==200,history)
        finally:
            for g in games:g.close()
            server.terminate()
            try:server.wait(timeout=10)
            except subprocess.TimeoutExpired:server.kill();server.wait()
            if before is None:os.environ.pop('XDG_STATE_HOME',None)
            else:os.environ['XDG_STATE_HOME']=before
        for name,state in states.items():
            files=logs(state,'game');oracle(len(files)==1,('one game log',name,files));verify_chain(files[0])
        t={n:together(v) for n,v in got.items()};s={n:v['notices_shown'] for n,v in got.items()}
        # Each told once; nobody told someone else's line; Dee nothing.
        for name,line in lines.items():
            oracle(s[name].count(line)==1,('told once',name,s[name]))
            oracle(all(line not in s[o] for o in s if o!=name),('told elsewhere',line,s))
        oracle(not any(x.startswith('Delivered together') for x in s['Dee']),('the far player',s['Dee']))
        oracle(t['Ann']['said']==1 and t['Ann']['credited']==2 and t['Ann']['heard']==0,('Ann',t['Ann']))
        oracle(t['Bob']['heard']==1 and t['Cee']['heard']==1 and t['Bob']['said']==0,('the helpers',t))
        oracle(t['Dee']['said']==0 and t['Dee']['heard']==0,('the far player',t['Dee']))
        h=history.get('like_histories',[])
        oracle(len(h)==1 and h[0]['lt']=='together' and h[0]['lp']==3 and h[0]['uid'].startswith('zygo_'),('Bob\'s like history',history))

PROPERTIES=dict(together=group_together)
if __name__=='__main__':
    world=str(Path(sys.argv[1]).resolve())
    if len(sys.argv)==4:
        PROPERTIES[sys.argv[3]](Path(sys.argv[2]).resolve(),world)
    else:
        for name,check in PROPERTIES.items():check(ROOT/'build/fake.so',world)
        # The mutant: a delivery made together is never said to the server.
        r=subprocess.run([sys.executable,'-B',__file__,world,str(ROOT/'build/fake-together-group.so'),'together'],capture_output=True,text=True,timeout=300)
        assert r.returncode==1 and 'oracle' in r.stderr,('SURVIVED fake-together-group.so',r.returncode,r.stderr[-800:])
        print('KILLED fake-together-group.so')
        print('Deliveries made together (fake world through openstrand-server): the helpers near credited by the server and told once, the porter told, likes in the history, nothing far')
