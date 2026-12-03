"""Carrying another player in group play (group_carry; the relay's broadcast mode), in the fake world through the real
server: three copies of the real mod (fake.so, each with a log folder of its own) and the real openstrand-server. Ann stands
at (10, 20, 30) facing +y, Bob 1 m beside her is down (mod_test_set_vitals), Cee stands 6 m away.

Ann's H: Bob's game agrees and holds his porter at Ann's back (status held_at: 0.35 m behind her, 0.25 m up, as its
hold would take it), Ann's game draws Bob's body there (body_at), each is told by name in the info log, Cee nothing.
Bob's H: he gets down (let go) and Ann is told. Ann's H again carries him again; Ann's next H sets him down and Bob is
let go and told. Cee's H: nobody down within 3 m, nothing asked. Every log's chain holds.

H is the hand-over's key too (group_handover): with both on, a press goes to carrying when a player near is down or
caught (or a carry goes on), to the hand-over otherwise, never to both (`route`: Ann carries a crate, Bob 1 m away is
down: her H carries him and offers nothing; set down and up again, her next H offers him the crate and asks nothing).

  python3 test_carry_group.py WORLD                     the test, then its mutant builds
  python3 test_carry_group.py WORLD LIBRARY PROPERTY    one property (carry) against another build
"""
# These test the older hand-over/load flow (an offer, the Desk): `case_ledger` is off, because with the ledger on (the default) H on a case is the
# ledger's give and the fake porter's load is the ledger's (test_cases_group.py `give`).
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
from test_handover_group import Server as HandServer, RESINS

ROOT=Path(__file__).resolve().parent
def oracle(ok,what):
    if not ok:raise AssertionError('carry-group oracle: '+str(what))
def carry(s):return s['group_carry']
def told(g,line):return g.status()['notices_shown'].count(line)
def near(a,b,tol=0.05):return len(a)==len(b) and all(abs(x-y)<=tol for x,y in zip(a,b))
def press(g):
    g.lib.mod_test_run_stamp.restype=c.c_char_p
    (g.root/'pad.script').write_text(f'pad {g.lib.mod_test_run_stamp().decode()}\nkey H 250\nwait 250\n')

def group_carry(library,world):
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);port,relay=free_port(),free_port(socket.SOCK_DGRAM)
        env=dict(os.environ,XDG_STATE_HOME=str(root/'state-world'))
        server=subprocess.Popen([world,'--port',str(port),'--relay-port',str(relay),'--relay-key',KEY],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,env=env)
        games=[];before=os.environ.get('XDG_STATE_HOME');states={}
        try:
            oracle('listening' in server.stdout.readline(),'openstrand-server did not start')
            for name,at,player in [('Ann',(10,20,30),1),('Bob',(11,20,30),2),('Cee',(10,26,30),3)]:
                states[name]=root/('state-'+name);os.environ['XDG_STATE_HOME']=str(states[name])
                games.append(Game(folder,library,name,at,player,0,relay,{'virtual_pad':True,'group_carry':True}))
            a,b,cc=games
            for g in games:g.lib.mod_test_set_vitals.argtypes=[c.c_int,c.c_int]
            broadcast_oracle(run(games,15,lambda:all(others(g.status())['bodies']==2 for g in games)),('the games never saw each other',[others(g.status()) for g in games]))
            oracle(all(carry(g.status())['on'] for g in games),('group carry on',[carry(g.status()) for g in games]))
            b.lib.mod_test_set_vitals(1,0);run(games,2)   # Bob is down; his presence says so
            # Ann carries Bob: his game holds him at her back, hers draws his body there.
            press(a)
            oracle(run(games,8,lambda:carry(a.status())['role']=='carrying' and carry(b.status())['held']),('never carried',carry(a.status()),carry(b.status())))
            run(games,2)
            ca,cb,cs=carry(a.status()),carry(b.status()),carry(cc.status())
            oracle(ca['other']==2 and cb['role']=='carried' and cb['other']==1,('who carries whom',ca,cb))
            oracle(near(cb['held_at'],[10,20-0.35,30+0.25]),('Bob held at her back (game axes)',cb))
            oracle(near(ca['body_at'],[10,30+0.25,20-0.35]) and ca['body_placed']>0,('his body drawn at her back (State axes)',ca))
            oracle(cs['role']=='none' and cs['told']==0,('Cee has nothing to do with it',cs))
            oracle(told(a,'You are carrying Bob.')==1 and told(b,'Ann is carrying you. Press H to get down.')==1,('the lines',a.status()['notices_shown'],b.status()['notices_shown']))
            # Bob gets down: let go, Ann told.
            press(b)
            oracle(run(games,8,lambda:carry(a.status())['role']=='none' and not carry(b.status())['held']),('never got down',carry(a.status()),carry(b.status())))
            oracle(carry(b.status())['held_at']==[] and told(b,'You got down.')==1,('Bob let go',carry(b.status())))
            oracle(run(games,4,lambda:told(a,'Bob got down.')==1),('Ann never told',a.status()['notices_shown']))
            # Ann carries him again, then sets him down.
            run(games,1);press(a)
            oracle(run(games,8,lambda:carry(b.status())['held']),('never carried again',carry(a.status()),carry(b.status())))
            run(games,1);press(a)
            oracle(run(games,8,lambda:carry(a.status())['role']=='none' and not carry(b.status())['held']),('never set down',carry(a.status()),carry(b.status())))
            oracle(run(games,4,lambda:told(b,'Ann set you down.')==1 and told(a,'You set Bob down.')==1),('the set-down lines',a.status()['notices_shown'],b.status()['notices_shown']))
            # Cee: nobody down within 3 m (Bob is 6 m away): nothing asked.
            press(cc);run(games,3)
            oracle(told(cc,'Nobody near you is down or caught.')==1 and carry(cc.status())['asked']==0,('Cee asked nobody',carry(cc.status())))
            run(games,2)   # anything more that would arrive
            got={g.name:g.status() for g in games}
        finally:
            for g in games:g.close()
            server.terminate()
            try:server.wait(timeout=10)
            except subprocess.TimeoutExpired:server.kill();server.wait()
            if before is None:os.environ.pop('XDG_STATE_HOME',None)
            else:os.environ['XDG_STATE_HOME']=before
        text={}
        for name,state in states.items():
            files=logs(state,'game');oracle(len(files)==1,('one game log',name,files))
            text[name]=files[0].read_text(encoding='utf-8');verify_chain(files[0])
        k={n:carry(s) for n,s in got.items()}
        oracle(k['Ann']['asked']==2 and k['Ann']['carried']==2 and k['Bob']['been_carried']==2,('two carries',k))
        oracle(k['Bob']['role']=='none' and k['Ann']['role']=='none' and k['Cee']['been_carried']==0,('all over',k))
        oracle(text['Bob'].count('CARRY held at the back of 1')==2 and text['Bob'].count('CARRY let go')==2,('Bob\'s log',text['Bob'][-2000:]))
        oracle('CARRY sent' not in text['Cee'],('Cee sent nothing',text['Cee'][-1500:]))

def route(library,world):
    """H shared by carrying and the hand-over: each press goes to exactly one of them, chosen by whether a player near is
    down or caught (or a carry goes on)."""
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);port,relay=free_port(),free_port(socket.SOCK_DGRAM)
        before=os.environ.get('XDG_STATE_HOME');states={};games=[];server=None
        try:
            os.environ['XDG_STATE_HOME']=str(root/'state-world')
            (root/'server').mkdir();server=HandServer(world,root/'server',port,relay)
            for name,at,player in [('Ann',(10,20,30),1),('Bob',(11,20,30),2)]:
                server.sign_in(name);token=server.notice_token(name)
                states[name]=root/('state-'+name);os.environ['XDG_STATE_HOME']=str(states[name])
                games.append(Game(folder,library,name,at,player,0,relay,{'virtual_pad':True,'case_ledger':False,'group_carry':True,'group_handover':True,'strand_notices':True,'strand_token':token,
                                                                         'online_server':'http://127.0.0.1:%d/%s/k/%s/auth/ds'%(port,strand.PREFIX,name.lower())}))
            a,b=games
            for g in games:
                g.lib.mod_test_set_vitals.argtypes=[c.c_int,c.c_int]
                g.lib.mod_test_hand_set.argtypes=[c.c_char_p];g.lib.mod_test_hand_set.restype=c.c_int
            oracle(a.lib.mod_test_hand_set(b'%d'%RESINS)==1,'the fake load')
            broadcast_oracle(run(games,15,lambda:all(others(g.status())['bodies']==1 for g in games)),('the games never saw each other',[others(g.status()) for g in games]))
            oracle(run(games,10,lambda:all(g.status()['group_handover']['on'] and carry(g.status())['on'] for g in games)),('both on',[g.status()['group_handover'] for g in games]))
            b.lib.mod_test_set_vitals(1,0);run(games,2)   # Bob is down; his presence says so
            # Ann's H with Bob down beside her: carried, no cargo offered.
            press(a)
            oracle(run(games,8,lambda:carry(a.status())['role']=='carrying' and carry(b.status())['held']),('never carried',carry(a.status()),a.status()['group_handover']))
            run(games,2)
            ka,ha=carry(a.status()),a.status()['group_handover']
            oracle(ka['key_to_carry']==1 and ka['key_to_handover']==0 and ha['offered']==0,('the press went to the hand-over too',ka,ha))
            # Ann's H again: a carry goes on, so it is carrying's (he is set down), still nothing offered.
            run(games,1);press(a)
            oracle(run(games,8,lambda:carry(a.status())['role']=='none' and not carry(b.status())['held']),('never set down',carry(a.status()),carry(b.status())))
            oracle(carry(a.status())['key_to_carry']==2 and a.status()['group_handover']['offered']==0,('set down: the hand-over took it',carry(a.status()),a.status()['group_handover']))
            # Bob up again: nobody down near, so Ann's H is the hand-over's: the crate offered to him, nobody asked to be carried.
            b.lib.mod_test_set_vitals(0,0);run(games,2);press(a)
            oracle(run(games,10,lambda:'Ann offers you cargo: press H to take it.' in b.status()['notices_shown']),('Bob never offered the crate',carry(a.status()),a.status()['group_handover']))
            run(games,2)
            got={g.name:g.status() for g in games}
        finally:
            for g in games:g.close()
            if server:server.stop()
            if before is None:os.environ.pop('XDG_STATE_HOME',None)
            else:os.environ['XDG_STATE_HOME']=before
        for name,state in states.items():
            files=logs(state,'game');oracle(len(files)==1,('one game log',name,files));verify_chain(files[0])
        k={n:carry(s) for n,s in got.items()};h={n:s['group_handover'] for n,s in got.items()}
        oracle(k['Ann']['key_to_carry']==2 and k['Ann']['key_to_handover']==1 and k['Ann']['asked']==1 and k['Ann']['carried']==1,('the presses',k['Ann']))
        oracle(h['Ann']['offered']==1 and k['Bob']['been_carried']==1,('one offer, one carry',h['Ann'],k['Bob']))
        oracle(not any(n.startswith('Nobody near you is down') for n in got['Ann']['notices_shown']),('carrying told about the hand-over press',got['Ann']['notices_shown']))

PROPERTIES=dict(carry=group_carry,route=route)
if __name__=='__main__':
    world=str(Path(sys.argv[1]).resolve())
    if len(sys.argv)==4:
        PROPERTIES[sys.argv[3]](Path(sys.argv[2]).resolve(),world)
    else:
        for name,check in PROPERTIES.items():check(ROOT/'build/fake.so',world)
        # The mutant: no carry message is ever answered.
        r=subprocess.run([sys.executable,'-B',__file__,world,str(ROOT/'build/fake-carry-group.so'),'carry'],capture_output=True,text=True,timeout=300)
        assert r.returncode==1 and 'oracle' in r.stderr,('SURVIVED fake-carry-group.so',r.returncode,r.stderr[-800:])
        print('KILLED fake-carry-group.so')
        # The mutant: the hand-over takes every shared H, a down player beside the giver is never carried.
        r=subprocess.run([sys.executable,'-B',__file__,world,str(ROOT/'build/fake-carry-route.so'),'route'],capture_output=True,text=True,timeout=300)
        assert r.returncode==1 and 'oracle' in r.stderr,('SURVIVED fake-carry-route.so',r.returncode,r.stderr[-800:])
        print('KILLED fake-carry-route.so')
        print('Carrying another player in group play (fake world through openstrand-server): held at the carrier\'s back, his body drawn there, every end told, nothing for the others; H shared with the hand-over goes to one of them')
