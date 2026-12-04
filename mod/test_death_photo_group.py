"""Group-play death animation (`others_death_pose`, death_pose.h) and Photo Mode with others (photo_mode.h) in the fake
world through the real `openstrand-server` relay:
  1. death_pose: Ann (`others_death_pose: true`) and Bob (default off) stand near Cee. Cee dies (`mod_test_set_vitals`):
     Ann's body for Cee enters collapsing (DeadPoseBit | DeadCollapseBit), then lying (DeadPoseBit only), while Bob
     keeps the default behaviour. When Cee is alive again, Ann's body hides (respawning) and reappears upright (alive).
     death_in_event: the same through a real death's order: Cee's game event (PrivateRoom) starts before his Down.
  2. photo_mode: Ann and Bob stand near each other with gear. Ann enters Photo Mode (with `gameEvent` true); Bob's body
     stays shown and posed (not hidden or removed, gear intact). Even while Bob temporarily leaves range and Ann's pose
     flickers unavailable, Bob's body is not removed while paused; when Ann exits Photo Mode and Bob returns within the
     resume grace window, Bob's body is kept (`removes == 0`). A second pause where Bob leaves and stays away removes
     Bob cleanly only after the resume grace expires (`pieces_orphaned == 0`).

  4. pause_menu: the same through the game's pause menu alone (no Photo Mode page): the paused game keeps Bob's body and
     gear and Bob's game keeps Ann's, nothing is made again after the pause; a cutscene under the pause still removes them.

  python3 test_death_photo_group.py WORLD                     both properties + both mutant builds
  python3 test_death_photo_group.py WORLD LIBRARY PROPERTY    one property against one library
"""
import ctypes as c
from pathlib import Path
import socket
import subprocess
import sys
import tempfile

from test_others_broadcast import Game, KEY, free_port, others, run

ROOT=Path(__file__).resolve().parent
DEAD_POSE_BIT=1<<21
DEAD_COLLAPSE_BIT=1<<28

def oracle(ok,what):
    if not ok:raise AssertionError('death-photo-group oracle: '+str(what))

def setup_extra_exports(g):
    g.lib.mod_test_set_vitals.argtypes=[c.c_int,c.c_int]
    g.lib.mod_test_set_event.argtypes=[c.c_int]
    g.lib.mod_test_set_photo.argtypes=[c.c_int]
    g.lib.mod_test_set_ui_flags.argtypes=[c.c_uint64]

def death_pose(library,world):
    port,relay=free_port(),free_port(socket.SOCK_DGRAM)
    server=subprocess.Popen([world,'--port',str(port),'--relay-port',str(relay),'--relay-key',KEY],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
    games=[]
    with tempfile.TemporaryDirectory() as folder:
        try:
            oracle('listening' in server.stdout.readline(),'openstrand-server did not start')
            a=Game(folder,library,'Ann',(10,20,30),1,0,relay,{'others_death_pose':True})
            b=Game(folder,library,'Bob',(13,20,30),2,1,relay)
            cc=Game(folder,library,'Cee',(10,24,30),3,2,relay)
            games=[a,b,cc]
            for g in games:setup_extra_exports(g)
            oracle(run(games,15,lambda:all(others(g.status())['bodies']==2 and others(g.status())['shown']==2 for g in games)),
                   ('the games never saw each other',[others(g.status()) for g in games]))
            oracle(a.status()['death_pose']['on'] and not b.status()['death_pose']['on'],('config flags',a.status()['death_pose'],b.status()['death_pose']))
            # Cee dies: Ann sees Cee enter collapsing with DeadPoseBit | DeadCollapseBit.
            cc.lib.mod_test_set_vitals(1,0)
            oracle(run(games,6,lambda:a.status()['death_pose']['stages'].get('3')=='collapsing'
                       and a.status()['death_pose']['actions'].get('3')==(DEAD_POSE_BIT|DEAD_COLLAPSE_BIT)),
                   ('Ann never saw Cee collapsing',a.status()['death_pose'],a.log()[-1200:]))
            # After CollapseMs (1.2 s): Ann sees Cee transition to lying (DeadCollapseBit cleared, DeadPoseBit held).
            oracle(run(games,6,lambda:a.status()['death_pose']['stages'].get('3')=='lying'
                       and a.status()['death_pose']['actions'].get('3')==DEAD_POSE_BIT),
                   ('Ann never saw Cee lying',a.status()['death_pose'],a.log()[-1200:]))
            # Bob (opt-in off) never ran the death_pose tracker.
            oracle(b.status()['death_pose']['collapses']==0 and b.status()['death_pose']['stages']=={},('Bob ran tracker while off',b.status()['death_pose']))
            # Cee is alive again at a new spot: Ann hides Cee briefly (respawning), then brings Cee back alive.
            cc.place((14,24,30))
            cc.lib.mod_test_set_vitals(0,0)
            saw_respawn=[False]
            def check_respawn():
                st=a.status()['death_pose']
                if st['stages'].get('3')=='respawning':saw_respawn[0]=True
                return st['respawns']>=1 and st['stages'].get('3')=='alive' and others(a.status())['shown']==2
            oracle(run(games,10,check_respawn),('Cee never respawned cleanly',a.status()['death_pose'],others(a.status()),a.log()[-1200:]))
            oracle(saw_respawn[0] or 'DEATH player 3 respawning' in a.log(),('no disappear/respawn step',a.log()[-1200:]))
            log=a.log()
            oracle('DEATH player 3 collapsing' in log and 'DEATH player 3 lying' in log and 'DEATH player 3 respawning' in log and 'DEATH player 3 alive' in log,
                   ('missing death lifecycle log lines',log[-1500:]))
        finally:
            for g in games:g.close()
            server.kill();server.wait()

def death_in_event(library,world):
    """A real death (live gn32): the dying game's death camera is a game event, so its presence says PrivateRoom (hidden)
    before Down is raised. Ann (`others_death_pose`) still sees Cee collapse and lie where Cee was last seen, and when
    Cee is alive again inside the respawn cutscene, Cee's body hides (respawning) and comes back upright (alive)."""
    port,relay=free_port(),free_port(socket.SOCK_DGRAM)
    server=subprocess.Popen([world,'--port',str(port),'--relay-port',str(relay),'--relay-key',KEY],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
    games=[]
    with tempfile.TemporaryDirectory() as folder:
        try:
            oracle('listening' in server.stdout.readline(),'openstrand-server did not start')
            a=Game(folder,library,'Ann',(10,20,30),1,0,relay,{'others_death_pose':True})
            cc=Game(folder,library,'Cee',(10,24,30),3,1,relay)
            games=[a,cc]
            for g in games:setup_extra_exports(g)
            oracle(run(games,15,lambda:others(a.status())['shown']==1 and a.status()['death_pose']['stages'].get('3')=='alive'),
                   ('Ann never saw Cee',others(a.status()),a.status()['death_pose']))
            # Cee's death camera starts first (the event hides Cee from Ann), then Cee's game reads him dead.
            cc.lib.mod_test_set_event(1)
            oracle(run(games,5,lambda:others(a.status())['shown']==0),('Cee in an event stayed shown',others(a.status())))
            cc.lib.mod_test_set_vitals(1,0)
            oracle(run(games,6,lambda:a.status()['death_pose']['stages'].get('3')=='collapsing'
                       and a.status()['death_pose']['actions'].get('3')==(DEAD_POSE_BIT|DEAD_COLLAPSE_BIT)),
                   ('Ann never saw Cee collapsing in his own event',a.status()['death_pose'],others(a.status()),a.log()[-1200:]))
            oracle(run(games,6,lambda:a.status()['death_pose']['stages'].get('3')=='lying'
                       and a.status()['death_pose']['actions'].get('3')==DEAD_POSE_BIT and others(a.status())['shown']==1),
                   ('Ann never saw Cee lying in his own event',a.status()['death_pose'],others(a.status()),a.log()[-1200:]))
            # The Seam: Cee's presence moves away (still near for the relay); the body stays where Cee fell.
            cc.place((40,24,30));run(games,1.5)
            oracle(a.status()['death_pose']['stages'].get('3')=='lying' and others(a.status())['shown']==1,('Cee left the death spot',a.status()['death_pose']))
            # Alive inside the respawn cutscene: hidden (respawning); the event over: upright again (alive).
            cc.lib.mod_test_set_vitals(0,0)
            oracle(run(games,6,lambda:a.status()['death_pose']['stages'].get('3')=='respawning' and others(a.status())['shown']==0),
                   ('Cee alive in his event was not hidden as respawning',a.status()['death_pose'],others(a.status())))
            cc.lib.mod_test_set_event(0)
            oracle(run(games,10,lambda:a.status()['death_pose']['stages'].get('3')=='alive' and a.status()['death_pose']['respawns']>=1
                       and others(a.status())['shown']==1),('Cee never came back alive',a.status()['death_pose'],others(a.status())))
            log=a.log();lines=[log.find('DEATH player 3 '+stage) for stage in ('collapsing','lying','respawning','alive')]
            oracle(min(lines)>=0 and lines==sorted(lines),('death lines missing or out of order',log[-1500:]))
        finally:
            for g in games:g.close()
            server.kill();server.wait()

def photo_mode(library,world):
    port,relay=free_port(),free_port(socket.SOCK_DGRAM)
    server=subprocess.Popen([world,'--port',str(port),'--relay-port',str(relay),'--relay-key',KEY],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
    games=[]
    with tempfile.TemporaryDirectory() as folder:
        try:
            oracle('listening' in server.stdout.readline(),'openstrand-server did not start')
            a=Game(folder,library,'Ann',(10,20,30),1,0,relay,{'others_gear':True})
            b=Game(folder,library,'Bob',(13,20,30),2,1,relay,{'others_gear':True})
            games=[a,b]
            for g in games:setup_extra_exports(g)
            a.wear(2);b.wear(3)
            oracle(run(games,15,lambda:others(a.status())['bodies']==1 and others(a.status())['shown']==1 and a.status()['gear_shown']['by'].get('2')==2),
                   ('Ann never saw dressed Bob',others(a.status()),a.status()['gear_shown'],a.log()[-1200:]))
            # Ann enters Photo Mode (with gameEvent also true, as PauseMenu/SystemPause would set).
            a.lib.mod_test_set_photo(1);a.lib.mod_test_set_event(1)
            run(games,1.0)
            sa=a.status()
            oracle(sa['photo_mode']['paused'] and others(sa)['bodies']==1 and others(sa)['shown']==1 and others(sa)['removes']==0
                   and sa['gear_shown']['by'].get('2')==2 and sa['pieces_orphaned']==0,
                   ('Bob hidden or removed in Photo Mode',sa['photo_mode'],others(sa),sa['gear_shown']))
            # While Ann is paused: Bob moves far (> 200 m -> relay LEAVE) and Ann's pose flickers unavailable (menu=1).
            b.place((13,20,1000))
            a.lib.mod_test_set_pose((c.c_double*3)(10,20,30),(c.c_float*9)(1,0,0,0,1,0,0,0,1),1)
            run(games,2.5)
            sa=a.status()
            oracle(others(sa)['bodies']==1 and others(sa)['shown']==1 and others(sa)['removes']==0 and sa['photo_mode']['kept_pause']>0,
                   ('Bob removed while paused in Photo Mode',others(sa),sa['photo_mode']))
            # Ann exits Photo Mode and pose returns; Bob moves back within resume grace -> body kept without removal!
            a.lib.mod_test_set_pose((c.c_double*3)(10,20,30),(c.c_float*9)(1,0,0,0,1,0,0,0,1),0)
            a.lib.mod_test_set_photo(0);a.lib.mod_test_set_event(0)
            b.place((14,20,30))
            oracle(run(games,5,lambda:others(a.status())['bodies']==1 and others(a.status())['shown']==1 and others(a.status())['near']==1 and not a.status()['photo_mode']['grace']),
                   ('Bob did not resume cleanly after Photo Mode',others(a.status()),a.status()['photo_mode']))
            oracle(others(a.status())['removes']==0 and a.status()['pieces_orphaned']==0,('body removed despite returning in grace',others(a.status())))
            # Second Photo Mode: Bob leaves and STAYS away. Kept while paused + during grace, then cleanly removed after grace!
            a.lib.mod_test_set_photo(1);a.lib.mod_test_set_event(1)
            run(games,0.3)
            b.place((13,20,1000))
            run(games,2.0)
            oracle(others(a.status())['bodies']==1 and others(a.status())['removes']==0,('removed while still paused',others(a.status())))
            a.lib.mod_test_set_photo(0);a.lib.mod_test_set_event(0)
            run(games,0.5)
            oracle(others(a.status())['bodies']==1 and a.status()['photo_mode']['grace'] and others(a.status())['removes']==0,
                   ('removed before resume grace expired',others(a.status()),a.status()['photo_mode']))
            oracle(run(games,6,lambda:others(a.status())['bodies']==0 and others(a.status())['removes']==1 and a.status()['pieces_orphaned']==0),
                   ('absent Bob never cleaned up after grace',others(a.status()),a.status()['photo_mode'],a.status()['pieces_orphaned']))
            log=a.log()
            oracle('PHOTO mode on:' in log and 'PHOTO mode off:' in log,('missing photo log lines',log[-1200:]))
        finally:
            for g in games:g.close()
            server.kill();server.wait()

PAUSE_MENU=1<<2
CUTSCENE=1<<6

def pause_menu(library,world):
    port,relay=free_port(),free_port(socket.SOCK_DGRAM)
    server=subprocess.Popen([world,'--port',str(port),'--relay-port',str(relay),'--relay-key',KEY],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
    games=[]
    with tempfile.TemporaryDirectory() as folder:
        try:
            oracle('listening' in server.stdout.readline(),'openstrand-server did not start')
            a=Game(folder,library,'Ann',(10,20,30),1,0,relay,{'others_gear':True})
            b=Game(folder,library,'Bob',(13,20,30),2,1,relay,{'others_gear':True})
            games=[a,b]
            for g in games:setup_extra_exports(g)
            a.wear(2);b.wear(3)
            oracle(run(games,15,lambda:others(a.status())['bodies']==1 and others(a.status())['shown']==1 and a.status()['gear_shown']['by'].get('2')==2
                       and others(b.status())['bodies']==1 and others(b.status())['shown']==1),
                   ('the games never saw each other dressed',others(a.status()),others(b.status()),a.log()[-1200:]))
            # Ann opens her pause menu: the game's event test is true, her porter is unreadable, no Photo Mode page is open.
            a.lib.mod_test_set_ui_flags(PAUSE_MENU);a.lib.mod_test_set_event(1)
            a.lib.mod_test_set_pose((c.c_double*3)(10,20,30),(c.c_float*9)(1,0,0,0,1,0,0,0,1),1)
            run(games,3.0)
            sa,sb=a.status(),b.status()
            oracle(sa['photo_mode']['paused'] and others(sa)['bodies']==1 and others(sa)['shown']==1 and others(sa)['removes']==0
                   and sa['gear_shown']['by'].get('2')==2 and sa['pieces_orphaned']==0,
                   ('Bob hidden or removed while Ann is paused',sa['photo_mode'],others(sa),sa['gear_shown'],a.log()[-1200:]))
            oracle(others(sb)['bodies']==1 and others(sb)['shown']==1 and others(sb)['removes']==0 and sb['gear_shown']['by'].get('1')==1,
                   ('Ann hidden or removed in Bob\'s game while she is paused',others(sb),sb['gear_shown'],b.log()[-1200:]))
            # The pause closes: nothing was lost, so nothing is made again.
            a.lib.mod_test_set_pose((c.c_double*3)(10,20,30),(c.c_float*9)(1,0,0,0,1,0,0,0,1),0)
            a.lib.mod_test_set_ui_flags(0);a.lib.mod_test_set_event(0)
            run(games,1.0)
            oracle(others(a.status())['bodies']==1 and others(a.status())['shown']==1 and others(a.status())['removes']==0,('body lost over a pause',others(a.status())))
            run(games,4.0)
            # A real event (a cutscene with the pause flag also set) still takes the bodies away.
            a.lib.mod_test_set_ui_flags(PAUSE_MENU|CUTSCENE);a.lib.mod_test_set_event(1)
            oracle(run(games,6,lambda:others(a.status())['removes']>=1 and others(a.status())['bodies']==0),
                   ('a cutscene under a pause kept the bodies',others(a.status()),a.status()['photo_mode'],a.log()[-1200:]))
            log=a.log()
            oracle('PAUSE menu open:' in log,('missing pause log line',log[-1200:]))
        finally:
            for g in games:g.close()
            server.kill();server.wait()

PROPERTIES=dict(death_pose=death_pose,death_in_event=death_in_event,photo_mode=photo_mode,pause_menu=pause_menu)
if __name__=='__main__':
    world=str(Path(sys.argv[1]).resolve())
    if len(sys.argv)==4:
        PROPERTIES[sys.argv[3]](Path(sys.argv[2]).resolve(),world)
    else:
        for name,check in PROPERTIES.items():check(ROOT/'build/fake.so',world)
        for mutant,prop in [('fake-death-pose-off.so','death_pose'),('fake-death-pose-off.so','death_in_event'),('fake-photo-hides.so','photo_mode'),('fake-pause-flag.so','pause_menu'),('fake-pause-cutscene.so','pause_menu')]:
            r=subprocess.run([sys.executable,'-B',__file__,world,str(ROOT/'build'/mutant),prop],capture_output=True,text=True,timeout=300)
            assert r.returncode==1 and 'death-photo-group oracle' in r.stderr,('SURVIVED '+mutant,r.returncode,r.stderr[-800:])
            print('KILLED',mutant)
        print('death animation (others_death_pose) and Photo Mode with others (fake world through openstrand-server): passed')
