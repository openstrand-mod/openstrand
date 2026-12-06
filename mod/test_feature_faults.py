"""A failing feature costs that feature, never the mod (runFeature in runtime.h, FEATURE in mod_runtime_tick.cpp): the
real mod in the fake world (fake.so), a group config on the game thread.

- feature: a feature's tick throws (mod_test_fault_feature). Every game-thread tick still succeeds; the feature is
  stopped for the session, said once in the log (FEATURE ... stopped) and in the status document's feature health as
  unavailable; a feature later in the tick (the pad script) still runs; the faulted feature is not run again.
- log: the mod log cannot be written any more (mod_test_break_log). note() never throws: ticks still succeed, no feature
  is stopped by it, the lost lines are counted (log_dropped).

  python3 test_feature_faults.py                     the test, then its mutant builds side by side
  python3 test_feature_faults.py LIBRARY PROPERTY    one property against another build
"""
import ctypes as c
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time
import mutants

ROOT=Path(__file__).resolve().parent
PIN='9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b'
class Context(c.Structure):
    _fields_=[('size',c.c_uint32),('version',c.c_uint32),('thread_id',c.c_uint32),('depth',c.c_uint32),
              ('caller_rva',c.c_uint64),('network_enforced',c.c_uint32),('reserved',c.c_uint32)]
def oracle(ok,what):
    if not ok:
        # Said at once: a mutant whose log write throws also throws at shutdown, and that ends the process before the
        # exception is printed.
        print('feature-fault oracle: '+str(what),file=sys.stderr,flush=True)
        raise AssertionError('feature-fault oracle: '+str(what))

class Game:
    """One copy of the mod in its own folder, in a group config (no partner, no relay)."""
    def __init__(self,folder,library):
        self.root=Path(folder)/'game';self.root.mkdir();shutil.copyfile(library,self.root/'mod.so')
        lib=self.lib=c.CDLL(str(self.root/'mod.so'))
        lib.mod_init.argtypes=[c.c_char_p];lib.mod_game_thread_tick.argtypes=[c.POINTER(Context)]
        lib.mod_status.argtypes=[c.c_void_p,c.c_uint];lib.mod_last_error.restype=c.c_char_p
        lib.mod_test_thread_id.restype=c.c_uint32;lib.mod_test_frame_caller.restype=c.c_uint64;lib.mod_test_run_stamp.restype=c.c_char_p
        lib.mod_test_set_pose.argtypes=[c.POINTER(c.c_double),c.POINTER(c.c_float),c.c_int]
        lib.mod_test_fault_feature.argtypes=[c.c_char_p]
        config=dict(slot=0,server='127.0.0.1',nickname='Ann',provider='game',session=46,required=True,game_thread=True,puppet_probe=True,
                    virtual_pad=True,discovery_sha256=PIN)
        (self.root/'mod.json').write_text(json.dumps(config))
        oracle(lib.mod_init(str(self.root/'mod.json').encode())==1,lib.mod_last_error())
        self.ctx=Context(c.sizeof(Context),1,lib.mod_test_thread_id(),1,lib.mod_test_frame_caller(),1,0)
        lib.mod_test_set_pose((c.c_double*3)(10,20,30),(c.c_float*9)(1,0,0,0,1,0,0,0,1),0)
    def pump(self,seconds,until=None):
        end=time.monotonic()+seconds
        while time.monotonic()<end:
            result=self.lib.mod_game_thread_tick(c.byref(self.ctx))
            oracle(result==1,('a tick failed',result,self.lib.mod_last_error()))
            if until and until():return True
            time.sleep(.02)
        return until is None
    def status(self):
        cap=self.lib.mod_status(None,0)
        for _ in range(8):
            out=c.create_string_buffer(cap);required=self.lib.mod_status(out,cap)
            if required<=cap:return json.loads(out.value)
            cap=required*2
        raise AssertionError('status kept growing')
    def script(self,text):(self.root/'pad.script').write_text('pad %s\n%s'%(self.lib.mod_test_run_stamp().decode(),text))
    def log(self):return next(self.root.glob('mod-*.log')).read_text()
    def close(self):self.lib.mod_shutdown()

def feature(library):
    """One feature throws: it alone stops, said once; the tick and a later feature go on."""
    with tempfile.TemporaryDirectory() as folder:
        game=Game(folder,library)
        try:
            game.pump(.3)
            oracle(game.status()['stopped_features']==0,game.status())
            game.lib.mod_test_fault_feature(b'tickRoute')   # early in the tick: the pad script runs near its end
            game.pump(.5)
            s=game.status()
            oracle(not s['failed'] and s['stopped_features']==1,('stopped',s['failed'],s['stopped_features']))
            route=s['health']['features'].get('tickRoute')
            oracle(route and route['state']=='unavailable' and 'test fault' in route['reason'],('health',route))
            log=game.log()
            oracle(log.count('FEATURE tickRoute stopped for this session after an error: test fault')==1,log[-1500:])
            game.script('wait 100\n')
            oracle(game.pump(3,lambda:'PAD script finished' in game.log()),('a later feature did not run',game.log()[-1500:]))
            # The stopped feature is skipped: asking it to fault again changes nothing (it never runs to throw).
            game.lib.mod_test_fault_feature(b'tickRoute');game.pump(.3)
            oracle(game.log().count('FEATURE tickRoute stopped')==1,game.log()[-1500:])
            # A whole block of the tick, contained the same way.
            game.lib.mod_test_fault_feature(b'lab commands');game.pump(.3)
            s=game.status()
            oracle(not s['failed'] and s['stopped_features']==2 and s['health']['features']['lab commands']['state']=='unavailable',('block',s['stopped_features']))
        finally:game.close()

def log(library):
    """The mod log stops taking lines: nothing fails, the loss is counted."""
    with tempfile.TemporaryDirectory() as folder:
        game=Game(folder,library)
        try:
            game.pump(.3)
            game.lib.mod_test_break_log()
            game.script('wait 100\n')   # "PAD script started" and "finished" go to the broken log
            game.pump(1)
            s=game.status()
            oracle(not s['failed'] and s['stopped_features']==0,('a log write stopped something',s['failed'],s['stopped_features'],s['health']['features']))
            oracle(s['log_dropped']>=2,('lost lines not counted',s['log_dropped']))
        finally:game.close()

PROPERTIES=dict(feature=feature,log=log)
MUTANTS=[('fake-feature-uncontained.so','feature'),('fake-log-throws.so','log')]
if __name__=='__main__':
    if len(sys.argv)==3:
        PROPERTIES[sys.argv[2]](Path(sys.argv[1]).resolve())
    else:
        for name,check in PROPERTIES.items():check(ROOT/'build/fake.so')
        def one(job):
            build,prop=job
            r=subprocess.run([sys.executable,'-B',__file__,str(ROOT/'build'/build),prop],capture_output=True,text=True,timeout=300)
            assert r.returncode!=0 and 'feature-fault oracle' in r.stderr,('SURVIVED '+build,r.returncode,r.stderr[-800:])
            return build
        for build in mutants.parallel(one,MUTANTS):print('KILLED '+build)
        print('feature faults (fake world): a feature that throws is stopped alone, said once in the log and the feature health, skipped after, the tick and later features go on; a mod log that cannot be written loses lines, counted, and stops nothing passed')
