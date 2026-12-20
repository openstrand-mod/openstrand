"""Other players' vehicles in group play (others_vehicles, rider_pose, vehicle_push), in the fake world through the real
server: two copies of the real mod (fake.so) and the real openstrand-server in broadcast mode. Bob drives a truck (the fake
porter's vehicle, under him) at (10,20,30), facing +y. In Ann's game, checked from her status and her fake porter:
  - walked into Bob's truck she is put just outside its side (it has no collision of its own);
  - J beside it seats her in the cab's other seat with the game's riding pose (Is_Vehicle, Vehicle_Type 1) and she
    goes with the truck when Bob drives on;
  - held above the seat by a roof (the fake mover cannot bring her down through it) she is put back on the seat;
  - J again: she stands (Is_Vehicle cleared) and is set down beside the truck on the ground: her own side has no
    ground (a cliff), so the other side, at the ground's height, never where she sat;
  - driving her own bike into the truck (vehicle_push) her bike is moved out of its box.

  python3 test_vehicles_group.py WORLD                     the test, then its mutant builds
  python3 test_vehicles_group.py WORLD LIBRARY PROPERTY    one property (vehicles) against another build
"""
import ctypes as c
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
from fakeworld import free_port, Game, KEY, oracle_for, run, wait_ready

ROOT=Path(__file__).resolve().parent
oracle=oracle_for('vehicles-group')
def rider(g):return g.status()['rider']
def coll(g):return g.status()['collision']
def near(a,b,tolerance):return all(abs(x-y)<=tolerance for x,y in zip(a,b))

def vehicles(library,world):
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);port,relay=free_port(),free_port(socket.SOCK_DGRAM)
        env=dict(os.environ,XDG_STATE_HOME=str(root/'state-world'))
        server=subprocess.Popen([world,'--port',str(port),'--relay-port',str(relay),'--relay-key',KEY],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,env=env)
        games=[];before=os.environ.get('XDG_STATE_HOME')
        try:
            wait_ready(server)
            rides={'virtual_pad':True,'others_vehicles':True,'rider_pose':True,'vehicle_push':True,'others_collision':True,'ride_camera':True,'save_guard':True}
            def join(name,at,player,extra):
                os.environ['XDG_STATE_HOME']=str(root/('state-'+name))
                g=Game(folder,library,name,at,player,0,relay,extra)
                g.lib.mod_test_set_ride_kind.argtypes=[c.c_int];g.lib.mod_test_set_ground.argtypes=[c.c_double,c.c_double];g.lib.mod_test_set_roof.argtypes=[c.c_double]
                g.lib.mod_test_run_stamp.restype=c.c_char_p
                games.append(g)
                return g
            for name,at,player,extra in [('Ann',(14,20,30),1,rides),
                                         ('Bob',(10,20,30),2,{'others_vehicles':True})]:
                join(name,at,player,extra)
            a,b=games
            def key(g,script):(g.root/'pad.script').write_text(f'pad {g.lib.mod_test_run_stamp().decode()}\n'+script)
            # Other players' bodies are solid: Bob on foot 4 m away gets a capsule in Ann's world; inside him it goes out (0.55 m),
            # and it is back from 0.9 m; far away there is none; Bob's own game (no setting) has none.
            oracle(run(games,10,lambda:coll(a)['fake_in_world']==1),('no capsule on Bob\'s body 4 m away',coll(a),a.log()[-1500:]))
            a.place((10.2,20,30));oracle(run(games,6,lambda:coll(a)['fake_in_world']==0),('the capsule stayed under Ann',coll(a)))
            a.place((11,20,30));oracle(run(games,6,lambda:coll(a)['fake_in_world']==1),('no capsule back at 1 m',coll(a)))
            a.place((40,20,30));oracle(run(games,6,lambda:coll(a)['fake_in_world']==0),('a capsule on a body 30 m away',coll(a)))
            oracle(not b.status()['collision']['on'] and b.status()['collision']['attaches']==0,('Bob\'s game has capsules',b.status()['collision']))
            a.place((14,20,30));run(games,1)
            # Bob drives a truck: Ann's game shows it under him.
            b.lib.mod_test_set_ride_kind(2)
            oracle(run(games,15,lambda:rider(a)['vehicles']==1 and rider(a)['fake_vehicles']==1),('Bob\'s truck never shown',rider(a),a.log()[-1500:]))
            # On foot, walked into it: put out through the nearest side (its right, +x) by the margin.
            a.place((10.5,21,30))
            oracle(run(games,5,lambda:rider(a)['kept_out']>=1 and near(rider(a)['porter'],(11.65,21,30),.05)),('not kept out of the truck',rider(a)))
            # J beside it: seated in the cab's other seat (0.43 right, 0.82 ahead, 1.94 up) in the game's riding pose.
            a.place((13.5,20,30));run(games,.5)
            key(a,'key J 250\nwait 250\n')
            oracle(run(games,8,lambda:rider(a)['riding'] and rider(a)['fake_mover']==2),('never got on',rider(a),a.log()[-1500:]))
            run(games,1)
            r=rider(a)
            oracle(r['seated'] and r['fake_is_vehicle'] and r['fake_vehicle_type']==1 and r['vehicle_type']==1 and r['place_seat'],('not seated in the riding pose',r))
            oracle(near(r['porter'],(10.43,20.82,31.94),.1),('not held in the cab',r['porter']))
            oracle(r['fake_pack_flags']==0x47,('the pack is not hidden in the cab',r))
            oracle(r['fake_states']==5 and r['fake_legs']==0,('his falling, walking and resting are not held off in the seat',r))
            oracle(run(games,5,lambda:rider(b)['fake_not_solid']==2),('her body and its piece are still solid in the driver\'s game',rider(b)))
            # Bob drives on 20 m: she goes with the truck.
            b.place((10,40,30))
            oracle(run(games,8,lambda:near(rider(a)['porter'],(10.43,40.82,31.94),.1)),('not carried with the truck',rider(a)))
            # Two more get on the same truck at the same moment: the cab is taken, so both choose the first place on the roof (0.5 right,
            # 0.9 behind, 3.09 up) and stand there with their packs and their own states; the one with the higher number moves over. The
            # driver's game has none of the riders solid. They get off again and leave.
            d=join('Cid',(13.5,40,30),3,rides);e=join('Dee',(6.5,40,30),4,rides)
            oracle(run(games,20,lambda:all(rider(g)['vehicles']==1 and 'OTHERS near 3' in g.log() for g in (d,e))),('the truck and the others never shown to both',rider(d),d.log()[-1500:]))
            run(games,1)
            for g in (d,e):key(g,'key J 250\nwait 250\n')
            oracle(run(games,8,lambda:rider(e)['riding'] and rider(e)['place']==2 and near(rider(e)['porter'],(9.5,39.1,33.09),.1)),('Dee has no place of her own',rider(e),e.log()[-1500:]))
            oracle('PASSENGER two got on at once: to place 3 of 7' in e.log(),('they did not get on at once',e.log()[-1500:]))
            oracle(run(games,8,lambda:rider(d)['riding'] and rider(d)['fake_mover']==2),('Cid never got on',rider(d),d.log()[-1500:]))
            run(games,1);r=rider(d)
            oracle(r['place']==1 and near(r['porter'],(10.5,39.1,33.09),.1),('Cid is not on the roof',r))
            oracle(r['vehicle_type']==10 and r['fake_pack_flags']==0x44 and r['fake_states']==2 and r['fake_legs']==1,('Cid does not stand there',r))
            oracle(rider(a)['place']==0 and near(rider(a)['porter'],(10.43,40.82,31.94),.1),('Ann lost her seat',rider(a)))
            oracle(run(games,5,lambda:rider(b)['fake_not_solid']==6),('the three riders are solid in the driver\'s game',rider(b)))
            for g in (d,e):key(g,'key J 250\nwait 250\n')
            oracle(run(games,8,lambda:not rider(d)['riding'] and not rider(e)['riding']),('they never got off',rider(d),rider(e),d.log()[-1500:]))
            oracle(run(games,5,lambda:rider(b)['fake_not_solid']==2),('they are not solid again in the driver\'s game',rider(b)))
            for g in (d,e):games.remove(g);g.close()
            # Her pause menu (PauseMenu and SystemPause, with the game's own event flag up) keeps her seat and Bob's truck; a real
            # event (the flag without a pause) still ends the ride, see the save below for the other way off.
            a.lib.mod_test_set_ui_flags.argtypes=[c.c_uint64];a.lib.mod_test_set_event.argtypes=[c.c_int]
            a.lib.mod_test_set_ui_flags((1<<2)|(1<<28));run(games,.3);a.lib.mod_test_set_event(1);run(games,3)
            oracle(rider(a)['riding'] and rider(a)['fake_vehicles']==1 and 'PASSENGER off' not in a.log(),('the pause menu ended the ride',rider(a),a.log()[-1500:]))
            a.lib.mod_test_set_event(0);run(games,.3);a.lib.mod_test_set_ui_flags(0);run(games,1)
            oracle(rider(a)['riding'] and rider(a)['seated'] and 'PASSENGER off' not in a.log(),('the ride ended as the pause menu closed',rider(a),a.log()[-1500:]))
            # Held above the seat by a roof: put back on it.
            a.lib.mod_test_set_roof(38);a.place((10.43,40.82,40))
            oracle(run(games,8,lambda:rider(a)['reseats']>=1 and near(rider(a)['porter'],(10.43,40.82,31.94),.1)),('not put back on the seat',rider(a),a.log()[-1500:]))
            oracle(rider(a)['riding'] and rider(a)['fake_is_vehicle'],('the move back ended the ride',rider(a)))
            # J again: she stands and is set down on the ground beside the truck. No ground on her side (x >= 11: a
            # cliff), ground at 30 on the other: set down there, at 30, not at the seat's 31.94.
            a.lib.mod_test_set_roof(float('nan'));a.lib.mod_test_set_ground(30.0,11.0)
            key(a,'key J 250\nwait 250\n')
            oracle(run(games,8,lambda:not rider(a)['riding'] and rider(a)['set_downs']==1),('never set down',rider(a),a.log()[-1500:]))
            # The game lifts her onto a roof right after it (a garage's): put back on the ground she was set down on.
            a.place((7.5,40,50))
            oracle(run(games,2,lambda:near(rider(a)['porter'],(7.5,40,30),.05)),('left on the roof',rider(a),a.log()[-1500:]))
            oracle('PASSENGER set-down: lifted 20.0 m above the asked height; put at the asked height' in a.log(),('the lift is not said',a.log()[-1500:]))
            run(games,.5)
            r=rider(a)
            oracle(r['fake_pack_flags']==0x44,('the pack is not shown again as it was',r))
            oracle(run(games,5,lambda:rider(b)['fake_not_solid']==0),('her body is not solid again in the driver\'s game',rider(b)))
            oracle(r['fake_states']==2 and r['fake_legs']==1,('his own states are not given back',r))
            oracle(not r['seated'] and not r['fake_is_vehicle'] and r['stood']==1 and r['fake_mover']==0,('still in the riding pose',r))
            oracle(r['set_down_tries']==2 and r['last_resorts']==0 and near(r['set_down_at'],(7.5,40,30),.05) and near(r['porter'],(7.5,40,30),.05),('not set down on the ground on the other side',r))
            kept=r['kept_out']
            # Riding again: the ride camera of the truck (parameter 0x2b) is fed; a save's capture job ends the ride first (he is set
            # down beside the truck), then the kick runs and the job is gone.
            # She sleeps on the ground when the key is pressed: she is asked to sit up and to stand, and gets on once she is up.
            run(games,1);a.place((7.5,40,30));run(games,1)
            a.lib.mod_test_set_rest.argtypes=[c.c_int];a.lib.mod_test_set_rest(5)
            key(a,'key J 250\nwait 250\n')
            oracle(run(games,5,lambda:rider(a)['fake_rest']==16),('not asked to get up',rider(a),a.log()[-1500:]));run(games,1)
            oracle(not rider(a)['riding'] and 'PASSENGER key: resting, getting up first' in a.log(),('on the truck while she rests',rider(a),a.log()[-1500:]))
            a.lib.mod_test_set_rest(-1)
            oracle(run(games,8,lambda:rider(a)['riding']),('never got on again',rider(a),a.log()[-1500:]))
            run(games,1)
            oracle([a.log().count(l) for l in ('PASSENGER key: resting, getting up first','PASSENGER up from the rest')]==[1,1],('the rest is not said once',a.log()[-1500:]))
            oracle(run(games,4,lambda:a.status()['ride_camera']['active'] and a.status()['ride_camera']['fake_parameter']==0x2b),('no ride camera fed',a.status()['ride_camera']))
            a.lib.mod_test_set_save.argtypes=[c.c_int];a.lib.mod_test_set_save(1)
            oracle(run(games,8,lambda:not rider(a)['riding'] and a.status()['save_guard']['ride_ends']>=1),('the save did not end the ride',a.status()['save_guard'],a.log()[-1500:]))
            oracle(run(games,8,lambda:a.status()['save_guard']['fake_job']==0),('the save was never let through',a.status()['save_guard']))
            oracle(a.status()['save_guard']['fake_holds']>=1 and not a.status()['ride_camera']['active'] and a.status()['ride_camera']['vehicle']==0,('hold or camera state',a.status()['save_guard'],a.status()['ride_camera']))
            # Driving her own bike into the truck: her bike is pushed out of its box (0.45 m in, out by 0.6).
            a.lib.mod_test_set_ride_kind(1);a.place((11.5,40,30))
            oracle(run(games,6,lambda:rider(a)['pushes']>=1 and rider(a)['porter'][0]>=12.05),('the bike drove into the truck',rider(a),a.log()[-1500:]))
            run(games,1)
            oracle(rider(a)['kept_out']==kept and rider(a)['porter'][0]<12.2,('a driver is not kept out on foot, nor pushed on',rider(a)))
            # Bob's game: no push, no rider (it has none of the two settings).
            oracle(rider(b)['pushes']==0 and not rider(b)['seated'],('Bob\'s game',rider(b)))
        finally:
            for g in games:g.close()
            server.terminate()
            try:server.wait(timeout=10)
            except subprocess.TimeoutExpired:server.kill();server.wait()
            if before is None:os.environ.pop('XDG_STATE_HOME',None)
            else:os.environ['XDG_STATE_HOME']=before

PROPERTIES=dict(vehicles=vehicles)
if __name__=='__main__':
    world=str(Path(sys.argv[1]).resolve())
    if len(sys.argv)==4:
        PROPERTIES[sys.argv[3]](Path(sys.argv[2]).resolve(),world)
    else:
        for name,check in PROPERTIES.items():check(ROOT/'build/fake.so',world)
        # The mutants: the rider never given the game's riding pose; other players' vehicles not solid on foot.
        for mutant in ('fake-rider-rests.so','fake-rider-stands.so','fake-setdown-lifted.so','fake-riders-one-place.so','fake-seat-stays-shared.so','fake-vehicles-ghosts.so','fake-save-off-ignored.so','fake-ridecam-never.so','fake-collision-never.so','fake-pause-flag.so'):
            r=subprocess.run([sys.executable,'-B',__file__,world,str(ROOT/'build'/mutant),'vehicles'],capture_output=True,text=True,timeout=300)
            assert r.returncode==1 and 'oracle' in r.stderr,('SURVIVED '+mutant,r.returncode,r.stderr[-800:])
            print('KILLED '+mutant)
        print('Vehicles in group play (fake world through openstrand-server): kept out of another player\'s truck, seated in its cab in the riding pose and carried, put back on the seat, set down on the ground (also from a roof), two more on the roof at the same moment, a driven bike pushed out')
