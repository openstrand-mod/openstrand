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
from pathlib import Path
import subprocess
import sys
import tempfile
from functools import partial
import mutants
from fakeworld import ROOT, SoloGame, oracle_for

oracle=oracle_for('feature-fault',say=True)   # said at once: a mutant whose log write throws also throws at shutdown, and that ends the process before the exception is printed
Game=partial(SoloGame,check=oracle)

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
