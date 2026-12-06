"""The game's leaderboards through the real openstrand-server over HTTP (rankings.h, README "Rankings"): three players sign in
as the game does and send its ranking calls with its own bodies ({"data":"<json, quotes not escaped>"}): the seasons
(four, the second the current one, always open), records uploaded and answered with this server's ranks, a worse run
that keeps the best, the boards with names through the mod's token (/coop/rankings), and after a restart on the same
world file the scores are still there; started with --policy-set rankings=off the game is told no season is open.

  python3 test_rankings.py WORLD
"""
import http.client
import json
import os
import socket
import subprocess
import sys
import tempfile

exe=sys.argv[1]
def oracle(ok,what):
    if not ok:raise AssertionError('rankings oracle: '+str(what))
import os as _os,sys as _sys;_sys.path.insert(0,_os.path.join(_os.path.dirname(_os.path.abspath(__file__)),'..','tools'));import testports as _testports  # race-free ports (tools/testports.py)
def free_port(): return _testports.free_port()
def start(port,data,*more):
    p=subprocess.Popen([exe,'--port',str(port),'--data',data,'--save-delay-ms','0','--prefix','abc',*more],stdout=subprocess.PIPE,text=True)
    for _ in range(4):
        if 'listening' in p.stdout.readline():return p
    p.kill();raise AssertionError('server did not start')
class Client:
    def __init__(self,port):self.c=http.client.HTTPConnection('127.0.0.1',port,timeout=5)
    def request(self,method,path,body=None,headers=None):
        self.c.request(method,path,body=body,headers=headers or {});r=self.c.getresponse();return r.status,json.loads(r.read() or b'{}')
    def sign_in(self,name):
        status,auth=self.request('GET','/abc/k/%s/auth/ds?provider=steam&display_name=%s&code=00'%(name,name))
        oracle(status==200,('sign-in',name,status));return auth['session']['token']
    def gate(self,token,name,inner):
        # The game's plain body: the inner JSON between the quotes of "data", its own quotes not escaped.
        return self.request('POST','/abc/gate/e/'+name,body='{"data":"%s"}'%json.dumps(inner,separators=(',',':')),headers={'Authorization':'Bearer '+token})
    def coop(self,method,call,body=None):return self.request(method,'/abc/coop/'+call,None if body is None else json.dumps(body))
    def boards(self,token):return self.request('GET','/abc/coop/rankings',headers={'X-Coop-Token':token})
def record(mid,score,d=0):return {'mid':mid,'sid':1,'s':score,'tc':2,'cc':1,'f':512,'c':8,'r':12,'d':d,'dr':0}

with tempfile.TemporaryDirectory() as d:
    data=os.path.join(d,'world.json')
    port=free_port();p=start(port,data,'--policy-set','rankings=on')
    try:
        c=Client(port);ann,bob,cee=c.sign_in('ann'),c.sign_in('bob'),c.sign_in('cee')
        status,sch=c.gate(ann,'getRankingSchedules',{'rn':4,'ct':1800000000})
        oracle(status==200 and len(sch['rs'])==4 and sch['rs'][1]['bi']==1 and sch['rs'][1]['s']<1800000000<sch['rs'][1]['e'],('the seasons',sch))
        status,a=c.gate(ann,'putRankingRecords',{'recs':[record(1001,500)]})
        oracle(status==200 and [(r['mid'],r['s'],r['r'],r['dr']) for r in a['rs']]==[(1001,500,0,1)] and a['rw']=={'ms':[0]*10},('Ann alone',a))
        status,b=c.gate(bob,'putRankingRecords',{'recs':[record(1001,800),record(2002,40)]})
        oracle(status==200 and [(r['mid'],r['dr']) for r in b['rs']]==[(1001,1),(2002,1)],('Bob',b))
        status,l=c.gate(ann,'getLatestRank',{'mid':1001})
        oracle(status==200 and [(r['s'],r['r'],r['dr']) for r in l['rs']]==[(500,4,51)],('Ann second of two',l))
        status,w=c.gate(ann,'updateRankingRecords',{'recs':[record(1001,100)]})
        oracle(status==200 and w['rs'][0]['s']==500,('a worse run kept the best',w))
        oracle(c.gate(cee,'getLatestRank',{'mid':1001})[1]['rs']==[],'Cee has no score')
        oracle(c.gate(ann,'putRankingRecords',{'recs':[{'mid':1,'s':-5}]})[0]==400,'a negative score')
        status,token=c.coop('POST','notice-token',{'player':'cee'});oracle(status==200,token)
        status,bd=c.boards(token['token'])
        oracle(status==200 and bd['on'] and bd['boards']==[],('Cee has no board',bd))
        status,token=c.coop('POST','notice-token',{'player':'ann'})
        status,bd=c.boards(token['token'])
        oracle(status==200 and [[(x['name'],x['place'],x['own']) for x in b['lines']] for b in bd['boards']]==[[('bob',1,False),('ann',2,True)]],('the board with names',bd))
        oracle(c.boards('wrong')[0]==403,'a wrong token')
        c.c.close()
    finally:
        p.kill();p.wait()
    saved=json.load(open(data));oracle(len(saved['rankings'])==3,('the world file',saved.get('rankings')))
    port=free_port();p=start(port,data,'--policy-set','rankings=on')   # a restart keeps the scores
    try:
        c=Client(port);ann=c.sign_in('ann')
        status,mine=c.gate(ann,'getPlayerRankingRecords',{})
        oracle(status==200 and [(r['mid'],r['s'],r['dr']) for r in mine['rs']]==[(1001,500,51)],('after a restart',mine))
        c.c.close()
    finally:
        p.kill();p.wait()
    port=free_port();p=start(port,data,'--policy-set','rankings=off')
    try:
        c=Client(port);ann=c.sign_in('ann')
        oracle(c.gate(ann,'getRankingSchedules',{'rn':4,'ct':1})[1]['rs']==[],'rankings=off: a season open')
        oracle(c.gate(ann,'getPlayerRankingRecords',{})[1]['rs']==[],'rankings=off: records answered')
        oracle(c.gate(ann,'getPlayerRankingRecords',{})[1]['rw']=={'ms':[0]*10},'rankings=off: the ten medals the game reads unchecked')
        c.c.close()
    finally:
        p.kill();p.wait()
print('rankings over HTTP: seasons, ranks among the players here, best kept, boards with names, kept over a restart, off')
