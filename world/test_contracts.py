"""Strand contracts through the built server over a real socket (README "Strand contracts"): bodies in the game's plain
form ({"data":"<json>"}); a contract made with setStrand is read back with getRelationships, puts that builder's cairn
first in what the game is handed (over a newer one it was handed before), is listed for the launcher, is kept over a
restart, changes no answer under `contracts=off` (set on the stopped world), and goes with `remove-player`.

  python3 test_contracts.py WORLD
"""
import http.client,json,os,socket,subprocess,sys,tempfile
exe=sys.argv[1]
import os as _os,sys as _sys;_sys.path.insert(0,_os.path.join(_os.path.dirname(_os.path.abspath(__file__)),'..','tools'));import testports as _testports  # race-free ports (tools/testports.py)
def free_port(): return _testports.free_port()
def start(data):
    port=free_port()
    p=subprocess.Popen([exe,'--port',str(port),'--data',data,'--prefix','abc'],stdout=subprocess.PIPE,text=True)
    for _ in range(4):
        if 'listening' in p.stdout.readline():return p,port
    p.kill();raise AssertionError('server did not start')
def stop(p):
    p.terminate()
    try:p.wait(timeout=10)
    except subprocess.TimeoutExpired:p.kill();p.wait()
class Game:
    def __init__(self,port,name):
        self.c=http.client.HTTPConnection('127.0.0.1',port,timeout=5)
        self.c.request('GET','/abc/k/%s/auth/ds?provider=steam&display_name=%s&code=00'%(name,name.title()))
        auth=json.loads(self.c.getresponse().read());self.token,self.id=auth['session']['token'],auth['user']['id']
    def gate(self,name,body):
        # The game's plain body: the inner JSON between the quotes, not escaped.
        self.c.request('POST','/abc/gate/e/'+name,body='{"data":"%s"}'%json.dumps(body,separators=(',',':')),headers={'Authorization':'Bearer '+self.token})
        r=self.c.getresponse();return r.status,json.loads(r.read() or b'{}')
    def handed(self,extra=None):
        status,a=self.gate('findQpidObjects',{'q':226,'aid':22123,**(extra or {}),'o':{'ct':{'e':1}}});assert status==200,a
        return [o['id'] for o in a['n']['oa']]
    def relations(self):
        status,a=self.gate('getRelationships',{'uid':self.id});assert status==200,a
        return [e['uid'] for e in a['strand']],[e['uid'] for e in a['history']]
def launcher(port,player):
    c=http.client.HTTPConnection('127.0.0.1',port,timeout=5);c.request('GET','/abc/coop/contracts?player='+player)
    r=c.getresponse();return r.status,json.loads(r.read() or b'{}')
with tempfile.TemporaryDirectory() as d:
    data=os.path.join(d,'world.json')
    p,port=start(data)
    try:
        ann,bob,carl=Game(port,'ann'),Game(port,'bob'),Game(port,'carl')
        status,b=bob.gate('createObject',{'t':'e','q':226,'px':0,'py':0,'pz':0,'exp':2});assert status==200,b
        status,c=carl.gate('createObject',{'t':'e','q':226,'px':4000,'py':0,'pz':0,'exp':2});assert status==200,c
        newest=ann.handed();assert len(newest)==1,newest
        other=b['id'] if newest==[c['id']] else c['id']
        # Ann's game makes a contract with the builder she was not handed: his cairn comes first from now on.
        owner=bob.id if other==b['id'] else carl.id
        assert ann.gate('setStrand',{'add':[owner,ann.id,'zygo_nobody']})==(200,{})
        assert ann.relations()==([owner],[]),ann.relations()
        assert ann.handed()==[other],ann.handed()
        assert bob.relations()==([],[]) and carl.relations()==([],[])
        assert ann.gate('setStrand',{'add':'x'})[0]==400
        # A like makes a player met (history).
        assert bob.gate('sendLike',{'oid':c['id'],'ot':'e','lt':'normal','lp':1,'lp2':0})[0]==200
        assert bob.relations()==([],[carl.id]) and carl.relations()==([],[bob.id])
        # The launcher lists it, with the builder's name.
        status,v=launcher(port,'ann');assert status==200 and [x['id'] for x in v['contracts']]==[owner] and v['contracts'][0]['name'] in ('Bob','Carl') and v['on'],v
        assert launcher(port,'bob')[1]['contracts']==[]
    finally:stop(p)
    saved=json.load(open(data));assert saved['contracts']==[{'player':ann.id,'with':[{'id':owner,'since':saved['contracts'][0]['with'][0]['since']}]}],saved.get('contracts')
    # Kept over a restart.
    p,port=start(data)
    try:
        ann=Game(port,'ann');assert ann.relations()[0]==[owner] and ann.handed()==[other]
    finally:stop(p)
    # The rule off (on the stopped world): kept and read back, and the answer is the order's alone again.
    run=lambda *a:subprocess.run([exe,*a],capture_output=True,text=True,timeout=30)
    r=run('policy','--data',data,'--set','contracts=off');assert r.returncode==0,(r.stdout,r.stderr)
    p,port=start(data)
    try:
        ann=Game(port,'ann');assert ann.relations()[0]==[owner]
        dan=Game(port,'dan');assert dan.gate('setStrand',{'add':[owner]})==(200,{}) and dan.relations()[0]==[owner]
        assert dan.handed()==newest and dan.handed({'u':[owner]})==newest,(dan.handed(),newest)   # his contract, and his game's u, change nothing
        assert launcher(port,'ann')[1]['on'] is False
    finally:stop(p)
    # remove-player takes every contract with him away.
    r=run('remove-player','--data',data,'--player',owner);assert r.returncode==0,(r.stdout,r.stderr)
    assert 'contracts' not in json.load(open(data))
    p,port=start(data)
    try:
        ann=Game(port,'ann');assert ann.relations()[0]==[]
    finally:stop(p)
print('test_contracts: ok')
