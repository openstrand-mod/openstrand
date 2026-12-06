"""One copy of the mod in the fake world (fake.so: fake game memory), for the fake-world tests that need no relay of
their own: Game runs it on the game thread in a folder of its own, World ticks several."""
import ctypes as c
import json
from pathlib import Path
import shutil
import time

PIN='9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b'
SESSION=46
class Context(c.Structure):
    _fields_=[('size',c.c_uint32),('version',c.c_uint32),('thread_id',c.c_uint32),('depth',c.c_uint32),
              ('caller_rva',c.c_uint64),('network_enforced',c.c_uint32),('reserved',c.c_uint32)]
def oracle(ok,what):
    if not ok:raise AssertionError('fake-world oracle: '+str(what))

class Game:
    """One copy of the mod in its own folder (a library file of its own, so each has its own globals)."""
    def __init__(self,folder,library,name,position,player=0,slot=0,others=4,relay=True,extra=None):
        self.name,self.player,self.root=name,player,Path(folder)/name
        self.root.mkdir();shutil.copyfile(library,self.root/'mod.so')
        lib=self.lib=c.CDLL(str(self.root/'mod.so'))
        lib.mod_init.argtypes=[c.c_char_p];lib.mod_game_thread_tick.argtypes=[c.POINTER(Context)]
        lib.mod_status.argtypes=[c.c_void_p,c.c_uint];lib.mod_last_error.restype=c.c_char_p
        lib.mod_test_thread_id.restype=c.c_uint32;lib.mod_test_frame_caller.restype=c.c_uint64
        lib.mod_test_set_pose.argtypes=[c.POINTER(c.c_double),c.POINTER(c.c_float),c.c_int]
        lib.mod_test_set_gear.argtypes=[c.c_uint];lib.mod_test_set_carry.argtypes=[c.c_char_p]
        config=dict(slot=slot,nickname=name,provider='game',session=SESSION,
            required=True,game_thread=True,puppet_probe=True,discovery_sha256=PIN)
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
    def wear(self,shown):self.lib.mod_test_set_gear(shown)                    # bit 0: the backpack, bit 1: the wrist cuff
    def carry(self,spec):oracle(self.lib.mod_test_set_carry(spec.encode())==1,('carry spec',spec))
    def log(self):return next(self.root.glob('mod-*.log')).read_text()
    def close(self):self.lib.mod_shutdown()

class World:
    """Ticks every game, about 100 times a second."""
    def __init__(self,games):self.games=games
    def step(self):
        for g in self.games:g.tick()
        time.sleep(.01)
    def run(self,seconds,until=None):
        end=time.monotonic()+seconds
        while time.monotonic()<end:
            self.step()
            if until and until():return True
        return until is None
