"""Cargo loaded onto another player's vehicle (group_load), in the fake world through the real server: four copies of
the real mod (fake.so, each with a log folder of its own) on the real openstrand-server's relay (broadcast) and its
`/coop/handover` with the notice tokens this test takes. Bob rides a truck (his sample says so; his own game has its
carrier); Ann stands next to its side with two crates and an order's case; Cee stands near Ann with nothing to do with
it; Dee is far away with a crate of his own. Ann's H: a crate is offered to be loaded onto Bob's truck (not handed to Bob,
who is 2.5 m away), Bob's game takes it without a key, it leaves Ann's load and is made in Bob's game on that carrier,
read back from the record, once. Bob's truck full: Ann's second crate is left beside it, said so and not counted loaded
(the mutant build counts a load without reading the record and must fail). Dee's H: no vehicle near, the hand-over
answers (nobody near). Cee is never part of it. Every log's chain holds.

  python3 test_vehicleload_group.py WORLD                     the test, then its mutant build
  python3 test_vehicleload_group.py WORLD LIBRARY PROPERTY    one property (load) against another build
"""
import ctypes as c
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile

from test_others_broadcast import Game, KEY, free_port, oracle as broadcast_oracle, others, run
from test_bugmark_group import logs, verify_chain
from test_handover_group import Server, press
import test_strand_notices as strand

ROOT=Path(__file__).resolve().parent
RESINS,METALS,ORDER=0x782598d,0x1111,0x1234
TRUCK=16385   # Bob's truck's carrier id in his game
def oracle(ok,what):
    if not ok:raise AssertionError('vehicleload-group oracle: '+str(what))
def load(s):return s['group_load']
def hand(s):return s['group_handover']

def vehicleload(library,world,ledger=True):
    """Ann's two crates and an order's case; Bob's truck 0.9 m from her. With the ledger on (the default) the crates are cases of the
    ledger and H beside the truck must still load them (the vehicle has the key before the ledger's give: Bob stands 2.5 m from Ann)."""
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);port,relay=free_port(),free_port(socket.SOCK_DGRAM)
        before=os.environ.get('XDG_STATE_HOME');states={};games=[];server=None
        try:
            os.environ['XDG_STATE_HOME']=str(root/'state-world')
            (root/'server').mkdir();server=Server(world,root/'server',port,relay)
            for name,at,player in [('Ann',(11.5,20,30),1),('Bob',(14,20,30),2),('Cee',(11.5,16,30),3),('Dee',(10,20,3000),4)]:
                server.sign_in(name);token=server.notice_token(name)
                states[name]=root/('state-'+name);os.environ['XDG_STATE_HOME']=str(states[name])
                games.append(Game(folder,library,name,at,player,0,relay,{'virtual_pad':True,**({} if ledger else {'case_ledger':False}),'group_handover':True,'group_load':True,'others_vehicles':True,
                                                                         'strand_notices':True,'strand_token':token,
                                                                         'online_server':'http://127.0.0.1:%d/%s/k/%s/auth/ds'%(port,strand.PREFIX,name.lower())}))
            a,b,cc,d=games
            for g in games:
                g.lib.mod_test_hand_set.argtypes=[c.c_char_p];g.lib.mod_test_hand_set.restype=c.c_int
                g.lib.mod_test_load_set.argtypes=[c.c_char_p];g.lib.mod_test_load_set.restype=c.c_int
                g.lib.mod_test_set_ride_offset.argtypes=[c.c_int,c.c_double,c.c_double,c.c_double]
            oracle(a.lib.mod_test_hand_set(b'%d,%d,%do'%(RESINS,METALS,ORDER) if not ledger else b'%do'%ORDER)==1 and d.lib.mod_test_hand_set(b'%d'%RESINS)==1,'the fake loads')
            if ledger:
                a.lib.mod_test_cases.argtypes=[c.c_char_p];a.lib.mod_test_cases.restype=c.c_int
            # Bob drives a truck 2 m north of where he sits (its middle at 14,22): Ann stands 0.9 m off its left side.
            b.lib.mod_test_set_ride_offset(2,0.0,2.0,0.0)
            oracle(b.lib.mod_test_load_set(b'%d,3,14,22,30,19;77,2,14,60,30,8'%TRUCK)==1,'Bob\'s carriers')
            broadcast_oracle(run(games,15,lambda:all(others(g.status())['bodies']==2 for g in (a,b,cc))),('the games never saw each other',[others(g.status()) for g in games]))
            oracle(run(games,10,lambda:all(load(g.status())['on'] for g in games)),('load on',[load(g.status()) for g in games]))
            if ledger:   # the crates are the ledger's: each is made there for Ann before she presses H
                oracle(run(games,10,lambda:a.status()['group_cases']['on']),('Ann\'s ledger',a.status()['group_cases']))
                def mine(h,carried):return [r for r in a.status()['group_cases']['records'] if r['hash']==h and r['carried']==carried and r['case']]
                oracle(run(games,10,lambda:a.status()['group_cases']['sent']>=1),('hello never sent',a.status()['group_cases']))
                for h in (RESINS,METALS):   # set down, so it is a case of the ledger, then picked up again
                    oracle(a.lib.mod_test_cases(b'add %d carried'%h)==1,'the ledger crate');run(games,2)
                    oracle(a.lib.mod_test_cases(b'drop %d'%h)==1,'drop');oracle(run(games,20,lambda:mine(h,False)),('never a case of the ledger',a.status()['group_cases']))
                    oracle(a.lib.mod_test_cases(b'pick %d'%h)==1,'pick');oracle(run(games,20,lambda:mine(h,True)),('never carried again',a.status()['group_cases']))
            # Ann's H: a crate (the order's case stays) offered for Bob's truck; his game takes it, loads it, reads it back.
            press(a,'key H 250\nwait 250\n')
            oracle(run(games,25,lambda:load(a.status())['handed']==1 and load(b.status())['loaded']==1),('never loaded',[load(g.status()) for g in games]))
            run(games,2)
            # Bob's truck is full now: Ann's next crate is left beside it.
            oracle(b.lib.mod_test_load_set(b'%d,3,14,22,30,19,full'%TRUCK)==1,'Bob\'s full truck')
            press(a,'key H 250\nwait 250\n')
            oracle(run(games,25,lambda:load(a.status())['handed']==2 and load(b.status())['beside']>=1),('never left beside it',[load(g.status()) for g in games]))
            # Dee: no vehicle near him, the hand-over answers.
            press(d,'key H 250\nwait 250\n')
            run(games,10,lambda:'Nobody is near enough to hand cargo to.' in d.status()['notices_shown'])
            run(games,2)
            got={g.name:g.status() for g in games}
        finally:
            for g in games:g.close()
            if server:server.stop()
            if before is None:os.environ.pop('XDG_STATE_HOME',None)
            else:os.environ['XDG_STATE_HOME']=before
        text={}
        for name,state in states.items():
            files=logs(state,'game');oracle(len(files)==1,('one game log',name,files))
            text[name]=files[0].read_text(encoding='utf-8');verify_chain(files[0])
        h={n:hand(s) for n,s in got.items()};l={n:load(s) for n,s in got.items()}
        oracle(h['Ann']['load']==[ORDER] and h['Bob']['load']==[] and h['Cee']['load']==[] and h['Dee']['load']==[RESINS],('both crates out of Ann\'s load, the order\'s case kept',h))
        if ledger:   # Bob's ground also holds the ledger's copies of the crates Ann set down earlier: only the loads are compared
            oracle(len(l['Bob']['onto'])==1 and l['Bob']['onto'][0][1]==TRUCK,('one crate on Bob\'s truck',l['Bob']))
            oracle(all(l[n]['onto']==[] for n in h if n!='Bob'),('nothing loaded anywhere else',l))
            oracle('CASES give ' not in text['Ann'],('H beside the truck gave a ledger case to a player',text['Ann'][-1500:]))
        else:
            oracle(l['Bob']['onto']==[[METALS,TRUCK]] and h['Bob']['ground']==[RESINS],('one crate on Bob\'s truck, the other beside it',l['Bob'],h['Bob']))
            oracle(all(x['ground']==[] and l[n]['onto']==[] for n,x in h.items() if n!='Bob'),('nothing anywhere else',h,l))
        oracle(l['Ann']['offered']==2 and l['Ann']['handed']==2 and l['Bob']['accepted']==2 and l['Bob']['received']==2,('the counts',l))
        oracle(l['Bob']['loaded']==1 and l['Bob']['beside']==1,('loaded is read back from the record, the full truck said so',l['Bob']))
        oracle(l['Cee']['accepted']==0 and l['Dee']['offered']==0 and h['Ann']['offered']==0 and h['Bob']['received']==0,('nobody else, no hand-over',l,h))
        oracle("You load your cargo onto Bob's truck. H again takes it back." in got['Ann']['notices_shown'],('Ann told',got['Ann']['notices_shown']))
        oracle("Ann loads cargo onto your vehicle." in got['Bob']['notices_shown'] and "Ann's cargo is on your vehicle." in got['Bob']['notices_shown']
               and "Ann's cargo did not fit: it is beside your vehicle." in got['Bob']['notices_shown'],('Bob told',got['Bob']['notices_shown']))
        oracle(not any('cargo' in n for n in got['Cee']['notices_shown']),('Cee told nothing',got['Cee']['notices_shown']))
        oracle('Nobody is near enough to hand cargo to.' in got['Dee']['notices_shown'],('Dee: the hand-over answered',got['Dee']['notices_shown']))
        oracle('LOAD offer ' in text['Ann'] and 'LOAD handed ' in text['Ann'] and 'LOAD accept ' in text['Bob'] and 'is on carrier %d'%TRUCK in text['Bob'],('the logs',text['Ann'][-1500:],text['Bob'][-1500:]))

PROPERTIES=dict(load=vehicleload,load_old=lambda library,world:vehicleload(library,world,False))
if __name__=='__main__':
    world=str(Path(sys.argv[1]).resolve())
    if len(sys.argv)==4:
        PROPERTIES[sys.argv[3]](Path(sys.argv[2]).resolve(),world)
    else:
        for name,check in PROPERTIES.items():check(ROOT/'build/fake.so',world)
        # The mutants: the owner's game counts a load without reading the record back; H beside a vehicle gives a ledger case to a player.
        for mutant in ('fake-vehicleload-group.so','fake-vehicleload-precedence.so'):
            r=subprocess.run([sys.executable,'-B',__file__,world,str(ROOT/'build'/mutant),'load'],capture_output=True,text=True,timeout=300)
            assert r.returncode==1 and 'oracle' in r.stderr,('SURVIVED '+mutant,r.returncode,r.stderr[-800:])
            print('KILLED '+mutant)
        print('Cargo loaded onto another player\'s vehicle (fake world through openstrand-server): loaded once and read back, beside a full truck, nobody else')
