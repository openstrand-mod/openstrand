"""Cargo handed to another player (group_handover), in the fake world through the real server: four copies of the real
mod (fake.so, each with a log folder of its own) on the real openstrand-server's relay (broadcast) and its `/coop/handover`
with the notice tokens this test takes. Ann carries a crate and an order's case; Bob stands 3 m from her, Cee 6 m, Dee
far away with a crate of his own. Ann's H: the crate is offered to Bob (the nearest within 4 m), his info log says so,
Cee's does not. Bob's H: the crate leaves Ann's load and is set down at Bob's feet, once (the fake porters' loads, read from the processes); Ann's info log
says she handed it, Bob's that he took it. Ann's H again: only the order's case is left, and it stays. Dee's H: nobody
within reach. Every log's chain holds.

  python3 test_handover_group.py WORLD                     the test, then its mutant build
  python3 test_handover_group.py WORLD LIBRARY PROPERTY    one property (handover) against another build
"""
# `handover` (a crate) is the older offer flow, which only `"case_ledger":false` still gives a crate: with the ledger on H on a crate is the
# ledger's give (test_cases_group.py `give`). `equipment` (gear, not a case of the ledger) runs with the ledger on, the default.
import ctypes as c
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile

from test_others_broadcast import Game, KEY, free_port, oracle as broadcast_oracle, others, run
from test_bugmark_group import logs, verify_chain
import test_strand_notices as strand

ROOT=Path(__file__).resolve().parent
RESINS,ORDER=0x782598d,0x1234
def oracle(ok,what):
    if not ok:raise AssertionError('handover-group oracle: '+str(what))
def hand(s):return s['group_handover']

class Server(strand.Server):
    def __init__(self,world,folder,port,relay):
        self.world,self.folder,self.port=world,Path(folder),port;self.data,self.trace=self.folder/'world.json',self.folder/'calls.log';self.process=None
        self.start('--name','North','--relay-port',str(relay),'--relay-key',KEY)

def press(g,script):
    g.lib.mod_test_run_stamp.restype=c.c_char_p
    (g.root/'pad.script').write_text(f'pad {g.lib.mod_test_run_stamp().decode()}\n'+script)

def handover(library,world):
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);port,relay=free_port(),free_port(socket.SOCK_DGRAM)
        before=os.environ.get('XDG_STATE_HOME');states={};games=[];server=None
        try:
            os.environ['XDG_STATE_HOME']=str(root/'state-world')
            (root/'server').mkdir();server=Server(world,root/'server',port,relay)
            for name,at,player in [('Ann',(10,20,30),1),('Bob',(13,20,30),2),('Cee',(10,26,30),3),('Dee',(10,20,3000),4)]:
                server.sign_in(name);token=server.notice_token(name)
                states[name]=root/('state-'+name);os.environ['XDG_STATE_HOME']=str(states[name])
                games.append(Game(folder,library,name,at,player,0,relay,{'virtual_pad':True,'case_ledger':False,'group_handover':True,'strand_notices':True,'strand_token':token,
                                                                         'online_server':'http://127.0.0.1:%d/%s/k/%s/auth/ds'%(port,strand.PREFIX,name.lower())}))
            a,b,cc,d=games
            for g in games:g.lib.mod_test_hand_set.argtypes=[c.c_char_p];g.lib.mod_test_hand_set.restype=c.c_int
            oracle(a.lib.mod_test_hand_set(b'%d,%do'%(RESINS,ORDER))==1 and d.lib.mod_test_hand_set(b'%d'%RESINS)==1,'the fake loads')
            broadcast_oracle(run(games,15,lambda:all(others(g.status())['bodies']==2 for g in (a,b,cc))),('the games never saw each other',[others(g.status()) for g in games]))
            oracle(run(games,10,lambda:all(hand(g.status())['on'] for g in games)),('hand-over on',[hand(g.status()) for g in games]))
            oracle(hand(a.status())['load']==[RESINS,ORDER],('Ann carries both',hand(a.status())))
            # Ann's H: offered to Bob; his info log tells him, Cee's not.
            press(a,'key H 250\nwait 250\n')
            oracle(run(games,10,lambda:'Ann offers you cargo: press H to take it.' in b.status()['notices_shown']),('Bob never told',[hand(g.status()) for g in games]))
            # Bob's H: the crate leaves Ann's load and is set down at his feet, once.
            press(b,'key H 250\nwait 250\n')
            oracle(run(games,20,lambda:hand(a.status())['handed']==1 and hand(b.status())['received']==1),('never handed over',[hand(g.status()) for g in games]))
            run(games,2)   # anything more that would happen
            # Ann's H again: only the order's case is left, and it stays. Dee's H: nobody within reach.
            press(a,'key H 250\nwait 250\n');press(d,'key H 250\nwait 250\n')
            run(games,15,lambda:any(n.startswith("An order's cargo") for n in a.status()['notices_shown']) and 'Nobody is near enough to hand cargo to.' in d.status()['notices_shown'])
            run(games,1)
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
        h={n:hand(s) for n,s in got.items()}
        oracle(h['Ann']['load']==[ORDER] and h['Bob']['load']==[] and h['Cee']['load']==[] and h['Dee']['load']==[RESINS],('one crate, out of Ann\'s load',h))
        oracle(h['Bob']['ground']==[RESINS] and all(x['ground']==[] for n,x in h.items() if n!='Bob'),('the crate at Bob\'s feet, once',h))
        oracle(h['Ann']['offered']==1 and h['Ann']['handed']==1 and h['Bob']['received']==1 and h['Cee']['received']==0,('the counts',h))
        oracle('You handed your cargo to Bob.' in got['Ann']['notices_shown'] and "You took Ann's cargo." in got['Bob']['notices_shown'],('the info logs',got['Ann']['notices_shown'],got['Bob']['notices_shown']))
        oracle(not any('offers you cargo' in n for n in got['Cee']['notices_shown']),('Cee was not offered it',got['Cee']['notices_shown']))
        oracle(any(n.startswith("An order's cargo stays with its porter") for n in got['Ann']['notices_shown']),('the order case stays',got['Ann']['notices_shown']))
        oracle('Nobody is near enough to hand cargo to.' in got['Dee']['notices_shown'] and h['Dee']['offered']==0,('nobody near Dee',got['Dee']['notices_shown']))
        oracle('HANDOVER offer ' in text['Ann'] and 'HANDOVER handed ' in text['Ann'] and 'HANDOVER received ' in text['Bob'],('the logs',text['Ann'][-1500:],text['Bob'][-1500:]))

LADDER,KIT=0x5a5a,0x6b6b
def equipment(library,world):
    """His own gear: Ann carries a ladder (gear of case type 12, kind 1 as live) under a blood bag (gear of case type 3, an item) on her
    back, Bob stands 3 m from her. Ann's H offers the ladder (the item stays); Bob's H: the ladder leaves her load and is
    set down at his feet, once; her H again: the item stays with her."""
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);port,relay=free_port(),free_port(socket.SOCK_DGRAM)
        before=os.environ.get('XDG_STATE_HOME');states={};games=[];server=None
        try:
            os.environ['XDG_STATE_HOME']=str(root/'state-world')
            (root/'server').mkdir();server=Server(world,root/'server',port,relay)
            for name,at,player in [('Ann',(10,20,30),1),('Bob',(13,20,30),2)]:
                server.sign_in(name);token=server.notice_token(name)
                states[name]=root/('state-'+name);os.environ['XDG_STATE_HOME']=str(states[name])
                games.append(Game(folder,library,name,at,player,0,relay,{'virtual_pad':True,'group_handover':True,'strand_notices':True,'strand_token':token,
                                                                         'online_server':'http://127.0.0.1:%d/%s/k/%s/auth/ds'%(port,strand.PREFIX,name.lower())}))
            a,b=games
            for g in games:g.lib.mod_test_hand_set.argtypes=[c.c_char_p];g.lib.mod_test_hand_set.restype=c.c_int
            oracle(a.lib.mod_test_hand_set(b'%dg12k1@1,%dg3@1'%(LADDER,KIT))==1,'the fake load')   # a live ladder's kind: 1
            broadcast_oracle(run(games,15,lambda:all(others(g.status())['bodies']==1 for g in games)),('the games never saw each other',[others(g.status()) for g in games]))
            oracle(run(games,10,lambda:all(hand(g.status())['on'] for g in games)),('hand-over on',[hand(g.status()) for g in games]))
            run(games,2)   # each shown to the other
            press(a,'key H 250\nwait 250\n')
            oracle(run(games,10,lambda:'Ann offers you cargo: press H to take it.' in b.status()['notices_shown']),('Bob never told',[hand(g.status()) for g in games]))
            press(b,'key H 250\nwait 250\n')
            oracle(run(games,20,lambda:hand(a.status())['handed']==1 and hand(b.status())['received']==1),('never handed over',[hand(g.status()) for g in games]))
            run(games,2)
            press(a,'key H 250\nwait 250\n')
            run(games,10,lambda:any('stays with you' in n for n in a.status()['notices_shown']))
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
        h={n:hand(s) for n,s in got.items()}
        oracle(h['Ann']['load']==[KIT] and h['Bob']['load']==[] and h['Bob']['ground']==[LADDER] and h['Ann']['ground']==[],('the ladder at Bob\'s feet, the item kept',h))
        oracle(h['Ann']['offered']==1 and h['Ann']['handed']==1 and h['Bob']['received']==1,('the counts',h))
        oracle('HANDOVER gear chosen: item %d record 1 case type 12'%LADDER in text['Ann'],('the gear chosen',text['Ann'][-1500:]))
        oracle(any(n.startswith('This item stays with you') for n in got['Ann']['notices_shown']),('the item stays',got['Ann']['notices_shown']))

PROPERTIES=dict(handover=handover,equipment=equipment)
if __name__=='__main__':
    world=str(Path(sys.argv[1]).resolve())
    if len(sys.argv)==4:
        PROPERTIES[sys.argv[3]](Path(sys.argv[2]).resolve(),world)
    else:
        for name,check in PROPERTIES.items():check(ROOT/'build/fake.so',world)
        # The mutant: the giver's game never takes the item out of its load.
        for prop in PROPERTIES:
            r=subprocess.run([sys.executable,'-B',__file__,world,str(ROOT/'build/fake-handover-group.so'),prop],capture_output=True,text=True,timeout=300)
            assert r.returncode==1 and 'oracle' in r.stderr,('SURVIVED fake-handover-group.so',prop,r.returncode,r.stderr[-800:])
            print('KILLED fake-handover-group.so',prop)
        print('Cargo handed over in group play (fake world through openstrand-server): offered to the nearest, taken once, the order case kept, nobody far; a ladder handed over, an item kept')
