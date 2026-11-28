"""Watching another player's delivery (spectate.h, config spectate) in the fake world through the real openstrand-server:
three copies of the real mod (fake.so) on the broadcast relay. Ann (spectate: true, test_mode: {}) watches Bob via
puppet.spectate (`spectate 2 <stamp>`): her fake CameraEntity pose follows Bob at the 4.5 m offset as Bob moves and
orbits, while her local porter stays frozen and mod hotkeys (U) are held back. Esc via pad.script restores her camera
and releases input so U works again. Starting via the roster entry point (mod_test_spectate_watch) and having Bob walk
out of relay range (body removed) immediately returns Ann's camera to her saved pose; a local game event does the same.
Self, absent player, and Cee (spectate: false) are refused. Two mutant builds must fail: fake-spectate-gone.so (leaves
the camera on a removed body) and fake-spectate-keys.so (mod keys still fire while spectating).

  python3 test_spectate_group.py WORLD                     the test, then both mutant builds
  python3 test_spectate_group.py WORLD LIBRARY PROPERTY    one property (spectate|keys) against another build
"""
import ctypes as c
import math
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile

import mutants
from test_others_broadcast import Game, KEY, free_port, oracle as broadcast_oracle, others, run
from test_bugmark_group import logs, verify_chain

ROOT=Path(__file__).resolve().parent
FOLLOW_DIST=4.5
LOOK_HEIGHT=1.45

def oracle(ok,what):
    if not ok:raise AssertionError('spectate-group oracle: '+str(what))

def dist(a,b):
    return math.sqrt(sum((x-y)**2 for x,y in zip(a,b)))

def bind_spectate(g):
    g.lib.mod_test_run_stamp.restype=c.c_char_p
    g.lib.mod_game_thread_frame.argtypes=[c.POINTER(type(g.ctx))]
    g.lib.mod_game_thread_frame.restype=c.c_int
    g.lib.mod_test_camera_pose.argtypes=[c.POINTER(c.c_double),c.POINTER(c.c_float)]
    g.lib.mod_test_camera_pose.restype=c.c_int
    g.lib.mod_test_set_camera_pose.argtypes=[c.POINTER(c.c_double),c.POINTER(c.c_float)]
    g.lib.mod_test_spectate_watch.argtypes=[c.c_uint64,c.c_char_p]
    g.lib.mod_test_spectate_watch.restype=c.c_int
    g.lib.mod_test_spectate_stop.argtypes=[]
    g.lib.mod_test_set_event.argtypes=[c.c_int]
    return g

def cam_pose(g):
    pos=(c.c_double*3)();rot=(c.c_float*9)()
    oracle(g.lib.mod_test_camera_pose(pos,rot)==1,'camera pose unreadable')
    return tuple(pos),tuple(rot)

def set_cam(g,pos):
    g.lib.mod_test_set_camera_pose((c.c_double*3)(*pos),(c.c_float*9)(1,0,0,0,1,0,0,0,1))

def cmd(g,text):
    (g.root/'puppet.spectate').write_text('%s %s\n'%(text,g.lib.mod_test_run_stamp().decode()))

def script(g,text):
    (g.root/'pad.script').write_text('pad %s\n%s'%(g.lib.mod_test_run_stamp().decode(),text))

def spec(g):
    return g.status()['spectate']

def spectate_flow(library,world):
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);port,relay=free_port(),free_port(socket.SOCK_DGRAM)
        env=dict(os.environ,XDG_STATE_HOME=str(root/'state-world'))
        server=subprocess.Popen([world,'--port',str(port),'--relay-port',str(relay),'--relay-key',KEY],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,env=env)
        games=[];before=os.environ.get('XDG_STATE_HOME');states={}
        try:
            oracle('listening' in server.stdout.readline(),'openstrand-server did not start')
            cfg_ann={'virtual_pad':True,'spectate':True,'test_mode':{}}
            cfg_bob={'virtual_pad':True}
            cfg_cee={'virtual_pad':True,'spectate':False}
            for name,at,pid,extra in [('Ann',(10,20,30),1,cfg_ann),('Bob',(20,25,30),2,cfg_bob),('Cee',(15,22,30),3,cfg_cee)]:
                states[name]=root/('state-'+name);os.environ['XDG_STATE_HOME']=str(states[name])
                games.append(bind_spectate(Game(folder,library,name,at,pid,0,relay,extra)))
            a,b,cc=games
            rest_cam=(10.0,20.0,31.6)
            set_cam(a,rest_cam);set_cam(cc,(15.0,22.0,31.6))
            broadcast_oracle(run(games,15,lambda:all(others(g.status())['bodies']==2 and others(g.status())['shown']==2 for g in games)),
                             ('the games never saw each other',[others(g.status()) for g in games]))
            oracle(spec(a)['on'] and spec(a)['ready'] and not spec(a)['active'],('ann ready',spec(a)))
            oracle(not spec(cc)['on'] and not spec(cc)['active'],('cee off',spec(cc)))

            # 1. Refusals: self, absent player, and spectate:false.
            cmd(a,'spectate 1');run(games,0.4)
            oracle(not spec(a)['active'] and spec(a)['refusals']>=1,('self refused',spec(a)))
            cmd(a,'spectate 999');run(games,0.4)
            oracle(not spec(a)['active'] and spec(a)['refusals']>=2,('absent refused',spec(a)))
            cmd(cc,'spectate 2');run(games,0.4)
            oracle(not spec(cc)['active'] and dist(cam_pose(cc)[0],(15.0,22.0,31.6))<1e-6,('cee refused',spec(cc),cam_pose(cc)))

            # 2. Start via test command `spectate 2 <stamp>`: camera follows Bob at 4.5 m behind/above focus.
            cmd(a,'spectate 2')
            oracle(run(games,5,lambda:spec(a)['active'] and spec(a)['target']==2 and spec(a)['target_name']=='Bob'),
                   ('did not start spectating Bob',spec(a),a.log()[-1200:]))
            oracle(spec(a)['input_held'] and spec(a)['writes']>=1 and spec(a)['camera_overridden'] is False,('input/writes',spec(a)))
            before_frame_writes=spec(a)['writes']
            a.lib.mod_game_thread_frame(c.byref(a.ctx))
            oracle(spec(a)['writes']>before_frame_writes,('per-frame update did not write',spec(a)))
            pos,_=cam_pose(a)
            focus=(20.0,25.0,30.0+LOOK_HEIGHT)
            oracle(abs(dist(pos,focus)-FOLLOW_DIST)<0.6,('camera offset from Bob',pos,focus))

            # 3. Bob moves -> Ann's camera follows Bob in fake memory.
            b.place((35.0,40.0,32.0))
            focus2=(35.0,40.0,32.0+LOOK_HEIGHT)
            oracle(run(games,6,lambda:abs(dist(cam_pose(a)[0],focus2)-FOLLOW_DIST)<0.6 and cam_pose(a)[0][0]>28.0),
                   ('camera did not follow Bob',cam_pose(a)[0],focus2))

            # 4. Orbit rotates around Bob while staying at FOLLOW_DIST.
            before_orbit=cam_pose(a)[0]
            cmd(a,'orbit 180 30')
            oracle(run(games,3,lambda:dist(cam_pose(a)[0],before_orbit)>0.5),('orbit did not move camera',before_orbit,cam_pose(a)[0]))
            oracle(abs(dist(cam_pose(a)[0],focus2)-FOLLOW_DIST)<0.6,('orbit broke distance',cam_pose(a)[0],focus2))

            # 5. Esc via pad.script returns camera to exact saved resting pose and releases input.
            script(a,'key ESC 250\nwait 250\n')
            oracle(run(games,5,lambda:not spec(a)['active'] and not spec(a)['input_held']),
                   ('Esc did not stop spectate',spec(a)))
            oracle(spec(a)['last_reason']=='esc',('esc reason',spec(a)))
            oracle(dist(cam_pose(a)[0],rest_cam)<1e-6,('camera not restored after Esc',cam_pose(a)[0],rest_cam))

            # 6. Start via roster C++ API (mod_test_spectate_watch), then Bob walks out of relay range -> body removed -> camera MUST restore!
            oracle(a.lib.mod_test_spectate_watch(2,b'Bob')==1,'roster watch call failed')
            oracle(run(games,5,lambda:spec(a)['active'] and spec(a)['target']==2),('roster watch did not activate',spec(a)))
            b.place((35.0,40.0,1000.0))
            oracle(run(games,12,lambda:others(a.status())['bodies']==1),('Bob never left relay range',others(a.status())))
            oracle(not spec(a)['active'] and not spec(a)['input_held'],('camera left on removed body!',spec(a)))
            oracle(dist(cam_pose(a)[0],rest_cam)<1e-6,('camera not restored when body removed',cam_pose(a)[0],rest_cam))

            # 7. Bob returns; Ann watches again; local game event ends spectate and restores camera.
            b.place((20.0,25.0,30.0))
            oracle(run(games,12,lambda:others(a.status())['bodies']==2 and others(a.status())['shown']==2),('Bob never returned',others(a.status())))
            oracle(a.lib.mod_test_spectate_watch(2,b'Bob')==1,'roster watch 2 failed')
            oracle(run(games,5,lambda:spec(a)['active']),('watch 2 did not activate',spec(a)))
            a.lib.mod_test_set_event(1)
            oracle(run(games,4,lambda:not spec(a)['active'] and not spec(a)['input_held']),('local game event did not stop spectate',spec(a)))
            oracle(dist(cam_pose(a)[0],rest_cam)<1e-6,('camera not restored on game event',cam_pose(a)[0],rest_cam))
            a.lib.mod_test_set_event(0)
            log_text=a.log()
            oracle('SPECTATE ready' in log_text and 'SPECTATE watching 2 (Bob)' in log_text and 'SPECTATE stopped: esc' in log_text,log_text[-2000:])
        finally:
            for g in games:g.close()
            server.terminate()
            try:server.wait(timeout=10)
            except subprocess.TimeoutExpired:server.kill();server.wait()
            if before is None:os.environ.pop('XDG_STATE_HOME',None)
            else:os.environ['XDG_STATE_HOME']=before
        for name,state in states.items():
            files=logs(state,'game');oracle(len(files)==1,('one game log',name,files))
            verify_chain(files[0])

def spectate_keys(library,world):
    """While spectating, mod keys (U) are suppressed; after Esc returns the camera, U drops crates again."""
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);port,relay=free_port(),free_port(socket.SOCK_DGRAM)
        env=dict(os.environ,XDG_STATE_HOME=str(root/'state-world'))
        server=subprocess.Popen([world,'--port',str(port),'--relay-port',str(relay),'--relay-key',KEY],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,env=env)
        games=[];before=os.environ.get('XDG_STATE_HOME')
        try:
            oracle('listening' in server.stdout.readline(),'openstrand-server did not start')
            os.environ['XDG_STATE_HOME']=str(root/'state-Ann')
            a=bind_spectate(Game(folder,library,'Ann',(10,20,30),1,0,relay,{'virtual_pad':True,'spectate':True,'test_mode':{}}))
            os.environ['XDG_STATE_HOME']=str(root/'state-Bob')
            b=bind_spectate(Game(folder,library,'Bob',(20,25,30),2,0,relay,{'virtual_pad':True}))
            games=[a,b]
            set_cam(a,(10.0,20.0,31.6))
            broadcast_oracle(run(games,15,lambda:others(a.status())['bodies']==1 and others(a.status())['shown']==1),('no Bob body',others(a.status())))
            cmd(a,'spectate 2')
            oracle(run(games,5,lambda:spec(a)['active']),('not spectating',spec(a)))
            sets=lambda:a.status()['test_mode']['sets']
            script(a,'key U 200\nwait 300\n');run(games,1.2)
            oracle(sets()==0,('U acted while spectating',sets()))
            script(a,'key ESC 200\nwait 200\n')
            oracle(run(games,4,lambda:not spec(a)['active']),('Esc failed',spec(a)))
            run(games,0.5)
            script(a,'key U 200\nwait 300\n')
            oracle(run(games,4,lambda:sets()==1),('U after spectate',sets()))
        finally:
            for g in games:g.close()
            server.terminate()
            try:server.wait(timeout=10)
            except subprocess.TimeoutExpired:server.kill();server.wait()
            if before is None:os.environ.pop('XDG_STATE_HOME',None)
            else:os.environ['XDG_STATE_HOME']=before

PROPERTIES=dict(spectate=spectate_flow,keys=spectate_keys)
MUTANTS=[('fake-spectate-gone.so','spectate'),('fake-spectate-keys.so','keys')]

if __name__=='__main__':
    world=str(Path(sys.argv[1]).resolve())
    if len(sys.argv)==4:
        PROPERTIES[sys.argv[3]](Path(sys.argv[2]).resolve(),world)
    else:
        for name,fn in PROPERTIES.items():fn(ROOT/'build/fake.so',world)
        def one(job):
            build,prop=job
            r=subprocess.run([sys.executable,'-B',__file__,world,str(ROOT/'build'/build),prop],capture_output=True,text=True,timeout=300)
            assert r.returncode==1 and 'spectate-group oracle' in r.stderr,('SURVIVED '+build,r.returncode,r.stderr[-800:])
            return build
        for build in mutants.parallel(one,MUTANTS):print('KILLED '+build)
        print('spectate (fake world through openstrand-server): follow, orbit, Esc restore, body-removed fallback, game-event fallback, key hold-back passed')
