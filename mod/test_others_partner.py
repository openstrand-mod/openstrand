"""The partner link in the fake world (the two-player direct lobby, kept as a legacy mode): the real mod (fake.so: fake
game memory, datagrams handed over by this test instead of sockets) runs the link between A and B. Also the Game and
World helpers other fake-world tests use.

  python3 test_others_partner.py                    the test
  python3 test_others_partner.py LIBRARY PROPERTY   one property (partner_event): the mutants
"""
import ctypes as c
import json
from pathlib import Path
import shutil
import sys
import tempfile
import time

ROOT=Path(__file__).resolve().parent
PIN='9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b'
SESSION=46
class Context(c.Structure):
    _fields_=[('size',c.c_uint32),('version',c.c_uint32),('thread_id',c.c_uint32),('depth',c.c_uint32),
              ('caller_rva',c.c_uint64),('network_enforced',c.c_uint32),('reserved',c.c_uint32)]
def oracle(ok,what):
    if not ok:raise AssertionError('others-partner oracle: '+str(what))

class Game:
    """One copy of the mod in its own folder (a library file of its own, so each has its own globals)."""
    def __init__(self,folder,library,name,position,player=0,partner=None,others=4,relay=True,tag=True,extra=None):
        self.name,self.player,self.root=name,player,Path(folder)/name
        self.root.mkdir();shutil.copyfile(library,self.root/'mod.so')
        lib=self.lib=c.CDLL(str(self.root/'mod.so'))
        lib.mod_init.argtypes=[c.c_char_p];lib.mod_game_thread_tick.argtypes=[c.POINTER(Context)]
        lib.mod_status.argtypes=[c.c_void_p,c.c_uint];lib.mod_last_error.restype=c.c_char_p
        lib.mod_test_thread_id.restype=c.c_uint32;lib.mod_test_frame_caller.restype=c.c_uint64
        lib.mod_test_set_pose.argtypes=[c.POINTER(c.c_double),c.POINTER(c.c_float),c.c_int]
        lib.mod_test_set_gear.argtypes=[c.c_uint];lib.mod_test_set_carry.argtypes=[c.c_char_p]
        config=dict(role='host',peer='127.0.0.1',slot=0,peer_slot=1,nickname=name,provider='game',session=SESSION,
            required=True,game_thread=True,puppet_probe=True,discovery_sha256=PIN,partner='off')
        if partner:config.update(role=partner[0],slot=partner[1],peer_slot=1-partner[1],partner='own',partner_tag=tag)
        if others:config.update(others=others,relay='127.0.0.1:8090',relay_key='test',player_id=player) if relay else config.update(others=others)
        config.update(extra or {})
        (self.root/'mod.json').write_text(json.dumps(config))
        oracle(lib.mod_init(str(self.root/'mod.json').encode())==1,lib.mod_last_error())
        self.ctx=Context(c.sizeof(Context),1,lib.mod_test_thread_id(),1,lib.mod_test_frame_caller(),1,0)
        self.position=position;self.place(position)
    def place(self,position):
        self.position=position
        self.lib.mod_test_set_pose((c.c_double*3)(*position),(c.c_float*9)(1,0,0,0,1,0,0,0,1),0)
    def tick(self):oracle(self.lib.mod_game_thread_tick(c.byref(self.ctx))==1,self.lib.mod_last_error())
    def status(self):
        cap=self.lib.mod_status(None,0)
        for _ in range(8):
            out=c.create_string_buffer(cap);required=self.lib.mod_status(out,cap)
            if required<=cap:return json.loads(out.value)
            cap=required*2
        raise AssertionError('status kept growing')
    def partner_out(self):
        packet=(c.c_ubyte*128)();out=[]
        while self.lib.mod_test_drain(packet):out.append(bytes(packet))
        return out
    def partner_in(self,datagram):self.lib.mod_test_deliver((c.c_ubyte*128).from_buffer_copy(datagram))
    def wear(self,shown):self.lib.mod_test_set_gear(shown)                    # bit 0: the backpack, bit 1: the wrist cuff
    def carry(self,spec):oracle(self.lib.mod_test_set_carry(spec.encode())==1,('carry spec',spec))
    def log(self):return next(self.root.glob('mod-*.log')).read_text()
    def close(self):self.lib.mod_shutdown()

class World:
    """The two-player link between a and b."""
    def __init__(self,games,a=None,b=None):
        self.games,self.a,self.b=games,a,b;self.partner_carried=0;self.last_partner={}
    def step(self):
        for g in self.games:g.tick()
        if self.a:
            for src,dst in ((self.a,self.b),(self.b,self.a)):
                for d in src.partner_out():
                    self.last_partner[src.name]=d;dst.partner_in(d);self.partner_carried+=dst is self.a
        time.sleep(.01)
    def run(self,seconds,until=None):
        end=time.monotonic()+seconds
        while time.monotonic()<end:
            self.step()
            if until and until():return True
        return until is None

def partner_event(library):
    """An outfit-changing event retires the partner too: copies, driver, boots, body, then 100 play ticks."""
    with tempfile.TemporaryDirectory() as folder:
        a=Game(folder,library,'Ann',(10,20,30),partner=('host',0),others=0,extra=dict(partner_gear=True))
        b=Game(folder,library,'Bob',(13,20,30),partner=('client',1),others=0)
        w=World([a,b],a,b)
        try:
            a.wear(3);b.wear(3)
            oracle(w.run(15,lambda:a.status()['connected'] and a.status()['gear_shown']['pieces']==2),
                   ('partner never dressed',a.status()['gear_shown']))
            def body():return a.status()['partner_body']
            initial=body();oracle(initial['entity'] and initial['boots'] and initial['made']==1,initial)
            a.lib.mod_test_set_event(1);a.tick()
            retired=body()
            oracle(retired['entity']==0 and retired['removed']==1 and not retired['boots'] and retired['boots_removed']==1,
                   ('partner kept through event',retired))
            oracle(retired['removed_borrowed']==0,('body removed before driver released',retired))
            oracle(a.status()['double']['entity']!=initial['entity'],'resident driver used the removed body')
            oracle(a.status()['pieces_orphaned']==0 and a.status()['pieces']==[],('gear outlived body',a.status()['pieces']))
            for _ in range(120):a.tick()
            oracle(body()==retired,('churn during event',body(),retired))
            a.lib.mod_test_set_event(0)
            for _ in range(70):
                a.tick();oracle(a.status()['double']['entity']==0,('the stand-in shown before play settled',a.status()['double']))
            oracle(body()==retired,('remade before settle',body(),retired))
            # A one-tick event between scenes restarts the whole play settle, even though there is no body now.
            a.lib.mod_test_set_event(1);a.tick();a.lib.mod_test_set_event(0)
            # Loading ticks are not play ticks, even if the event flag itself has already dropped.
            a.lib.mod_test_set_pose((c.c_double*3)(10,20,30),(c.c_float*9)(1,0,0,0,1,0,0,0,1),1)
            for _ in range(120):a.tick()
            oracle(body()==retired,('remade while loading',body(),retired))
            a.place(a.position)
            for _ in range(99):
                a.tick();oracle(a.status()['double']['entity']==0,('the stand-in shown after a brief event',a.status()['double']))
            oracle(body()==retired,('brief event failed to restart settle',body(),retired))
            a.tick();remade=body()
            oracle(remade['entity'] and remade['made']==2 and remade['removed']==1 and remade['boots'],('not remade after 100 ticks',remade))
            # Removal immediately after a remake must not queue another creation inside RemakeSettleTicks.
            a.lib.mod_test_set_event(1);a.tick();a.lib.mod_test_set_event(0)
            for _ in range(99):a.tick()
            oracle(body()['made']==2 and body()['removed']==2 and body()['entity']==0,('remake churn',body()))
            a.tick();oracle(body()['made']==3 and body()['entity'],('second remake',body()))
            # Own mode can be switched off while its body is kept; events still retire that parked body.
            a.lib.mod_test_run_stamp.restype=c.c_char_p
            (a.root/'puppet.double').write_text('off '+a.lib.mod_test_run_stamp().decode()+'\n');a.tick()
            a.lib.mod_test_set_event(1);a.tick()
            oracle(body()['removed']==3 and body()['entity']==0,('off mode kept an event body',body()))
            oracle(body()['removed_borrowed']==0 and a.status()['pieces_orphaned']==0,('unsafe removal',body()))
            print('partner event lifetime: ordered removal, loading, 100 play ticks, short events and repeated remakes passed')
        finally:
            a.close();b.close()

PROPERTIES=dict(partner_event=partner_event)
if __name__=='__main__':
    if len(sys.argv)==3:
        PROPERTIES[sys.argv[2]](Path(sys.argv[1]).resolve())
    else:
        for name,run in PROPERTIES.items():run(ROOT/'build/fake.so')
        print('the partner link (fake world): event lifetime passed')
