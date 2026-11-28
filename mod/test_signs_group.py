"""Signs at once (groupsigns.h) in the fake world through the real server: the real mod (fake.so: fake game memory) in a
group config with online_server, group_signs and the notice token this test takes from the real openstrand-server, while the
test uploads as the other players' games would. Checked from the mod's log and the server's trace: the server is read
with the token; another player's sign is read within seconds of its upload with its kind, his own never; a like for
it lists it again; its removal is read; the game's side is opened once (it needs Windows, so the fake world says so).
Without group_signs the server's signs are never read.

  python3 test_signs_group.py WORLD                      the test, then its mutant build
  python3 test_signs_group.py WORLD LIBRARY PROPERTY     one property against another build
"""
import ctypes as c
import http.client
import json
from pathlib import Path
import shutil
import socket
import subprocess
import sys
import tempfile
import time
import mutants

ROOT=Path(__file__).resolve().parent
PIN='9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b'
PREFIX='w47'
class Context(c.Structure):
    _fields_=[('size',c.c_uint32),('version',c.c_uint32),('thread_id',c.c_uint32),('depth',c.c_uint32),
              ('caller_rva',c.c_uint64),('network_enforced',c.c_uint32),('reserved',c.c_uint32)]
def oracle(ok,what):
    if not ok:raise AssertionError('signs-group oracle: '+str(what))
import os as _os,sys as _sys;_sys.path.insert(0,_os.path.join(_os.path.dirname(_os.path.abspath(__file__)),'..','tools'));import testports as _testports  # race-free ports (tools/testports.py)
def free_port(): return _testports.free_port()

class Server:
    def __init__(self,world,folder,port):
        self.port,self.trace=port,Path(folder)/'calls.log'
        self.process=subprocess.Popen([world,'--port',str(port),'--prefix',PREFIX,'--data',str(Path(folder)/'world.json'),'--trace',str(self.trace)],
                                      stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
        for _ in range(4):
            if 'listening' in self.process.stdout.readline():return
        raise AssertionError('openstrand-server did not start')
    def stop(self):self.process.kill();self.process.wait()
    def call(self,method,path,body=None,headers=None):
        h=http.client.HTTPConnection('127.0.0.1',self.port,timeout=5)
        try:
            h.request(method,'/'+PREFIX+path,body=json.dumps(body) if body is not None else None,headers=headers or {});r=h.getresponse();return r.status,json.loads(r.read() or b'{}')
        finally:h.close()
    def sign_in(self,name):
        status,auth=self.call('GET','/k/%s/auth/ds?provider=steam&display_name=%s&code=00'%(name,name));oracle(status==200,auth);return auth['session']['token']
    def notice_token(self,name):
        status,given=self.call('POST','/coop/notice-token',{'player':name});oracle(status==200,given);return given['token']
    def gate(self,session,name,body):
        status,out=self.call('POST','/gate/e/'+name,body,{'Authorization':'Bearer '+session});oracle(status==200,(name,out));return out
    def sign(self,session,x,kind='Type1001'):
        return self.gate(session,'createObject',{'t':'t','x':9,'y':7,'m':22123,'q':226,'px':x,'py':200000,'pz':30000,'rx':0,'ry':0,'rz':9000000,'exp':5,
                                                 'st':kind,'c':{'p':[12,40],'r':'','pi':-1,'d':False,'wr':''}})['id']
    def reads(self):return sum('/coop/signs' in row for row in self.trace.read_text().splitlines()) if self.trace.exists() else 0

class Game:
    def __init__(self,folder,library,name,port,extra):
        self.root=Path(folder)/name;self.root.mkdir();shutil.copyfile(library,self.root/'mod.so')
        lib=self.lib=c.CDLL(str(self.root/'mod.so'))
        lib.mod_init.argtypes=[c.c_char_p];lib.mod_game_thread_tick.argtypes=[c.POINTER(Context)]
        lib.mod_last_error.restype=c.c_char_p;lib.mod_test_thread_id.restype=c.c_uint32;lib.mod_test_frame_caller.restype=c.c_uint64
        lib.mod_test_set_pose.argtypes=[c.POINTER(c.c_double),c.POINTER(c.c_float),c.c_int]
        config=dict(slot=0,server='127.0.0.1',nickname=name,provider='game',session=47,required=True,game_thread=True,discovery_sha256=PIN,
                    online_server='http://127.0.0.1:%d/%s/k/%s/auth/ds'%(port,PREFIX,name.lower()))
        config.update(extra)
        (self.root/'mod.json').write_text(json.dumps(config))
        oracle(lib.mod_init(str(self.root/'mod.json').encode())==1,lib.mod_last_error())
        self.ctx=Context(c.sizeof(Context),1,lib.mod_test_thread_id(),1,lib.mod_test_frame_caller(),1,0)
        lib.mod_test_set_pose((c.c_double*3)(10,20,30),(c.c_float*9)(1,0,0,0,1,0,0,0,1),0)
    def pump(self,seconds,until=None):
        end=time.monotonic()+seconds
        while time.monotonic()<end:
            oracle(self.lib.mod_game_thread_tick(c.byref(self.ctx))==1,self.lib.mod_last_error())
            if until and until():return True
            time.sleep(.02)
        return until is None
    def log(self):return next(self.root.glob('mod-*.log')).read_text()
    def lines(self,start):return [l for l in self.log().splitlines() if start in l]
    def close(self):self.lib.mod_shutdown()

def shared(library,world):
    """Ann's game with group_signs: Bob's signs read at once, her own never, a like and a removal read too."""
    with tempfile.TemporaryDirectory() as folder:
        port=free_port();server=Server(world,folder,port);game=None
        try:
            ann=server.sign_in('ann');bob=server.sign_in('bob');carl=server.sign_in('carl')
            server.sign(ann,100000)                                                     # her own: never read as another's
            game=Game(folder,library,'Ann',port,dict(group_signs=True,strand_notices=True,strand_token=server.notice_token('ann')))
            oracle(game.pump(10,lambda:server.reads()>=1),('the server was not read',game.log()[-800:]))
            oracle(game.lines('SIGNS on')!=[] and game.lines('SIGNS the server lists 0 signs')!=[],('first read',game.log()[-800:]))
            first=game.lines('SIGNS read');oracle(first==[],('her own sign read as another\'s',first))
            sign=server.sign(bob,2000000)
            oracle(game.pump(10,lambda:any(': 1 signs, 0 removed' in l for l in game.lines('SIGNS read changes'))),('Bob\'s sign was not read at once',game.log()[-800:]))
            oracle(game.pump(5,lambda:game.lines('SIGNS unavailable')!=[]),('the game\'s side was not opened',game.log()[-800:]))
            server.gate(carl,'sendLike',{'oid':sign,'ot':'t','lp':2,'lp2':0,'idx':0,'u':''})
            oracle(game.pump(10,lambda:sum(': 1 signs, 0 removed' in l for l in game.lines('SIGNS read changes'))>=2),('the like did not list it again',game.log()[-800:]))
            server.gate(bob,'deleteObject',{'id':sign})
            oracle(game.pump(10,lambda:any(': 0 signs, 1 removed' in l for l in game.lines('SIGNS read changes'))),('the removal was not read',game.log()[-800:]))
            game.pump(2)
            oracle(len(game.lines('SIGNS unavailable'))==1 and game.lines('SIGNS read refused')==[],('opened once, never refused',game.log()[-1200:]))
        finally:
            if game:game.close()
            server.stop()

def off(library,world):
    """Without group_signs: the server's signs are never read."""
    with tempfile.TemporaryDirectory() as folder:
        port=free_port();server=Server(world,folder,port);game=None
        try:
            bob=server.sign_in('bob')
            game=Game(folder,library,'Ann',port,dict(strand_notices=True,strand_token=server.notice_token('ann')))
            game.pump(2);server.sign(bob,2000000);game.pump(8)
            oracle(server.reads()==0 and game.lines('SIGNS')==[],('signs read without group_signs',game.log()[-800:]))
        finally:
            if game:game.close()
            server.stop()

PROPERTIES=dict(shared=shared,off=off)
MUTANTS=[('fake-signs-token.so','shared')]
if __name__=='__main__':
    world=str(Path(sys.argv[1]).resolve())
    if len(sys.argv)==4:
        PROPERTIES[sys.argv[3]](Path(sys.argv[2]).resolve(),world)
    else:
        for name,check in PROPERTIES.items():check(ROOT/'build/fake.so',world)
        def one(job):
            build,prop=job
            r=subprocess.run([sys.executable,'-B',__file__,world,str(ROOT/'build'/build),prop],capture_output=True,text=True,timeout=300)
            assert r.returncode==1 and 'signs-group oracle' in r.stderr,('SURVIVED '+build,r.returncode,r.stderr[-800:])
            return build
        for build in mutants.parallel(one,MUTANTS):print('KILLED '+build)
        print('signs at once (fake world through openstrand-server): another player\'s sign, its like and its removal read with the token, her own never, the game\'s side opened once, nothing when off passed')
