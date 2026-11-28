"""Blood for a downed or caught player (group_rescue, the relay's broadcast mode), in the fake world through the real
server: four copies of the real mod (fake.so, each with a log folder of its own) and the real openstrand-server. Bob is down
(the fake porter's state) with a quarter of his blood, Ann (full) 2 m from him, Cee (full) 2 m from Ann, Dee far away.
Ann's N: Bob's game gives him a quarter of his maximum (his gauge 1000 -> 2000 of 4000), both info logs name the other
("Ann gave you blood (25%).", "You gave Bob blood (25%)."), and Bob's answer costs Ann the same share (4000 -> 3000).
Cee's N a second later: Bob's game refuses it (one transfusion every 10 s), so Cee keeps all his blood. Dee's N: nobody
down or caught near him, nothing sent. Every log's chain holds.

  python3 test_rescue_group.py WORLD                     the test, then its mutant build
  python3 test_rescue_group.py WORLD LIBRARY PROPERTY    one property (rescue) against another build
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

ROOT=Path(__file__).resolve().parent
def oracle(ok,what):
    if not ok:raise AssertionError('rescue-group oracle: '+str(what))
def rescue(s):return s['group_rescue']
def gauges(g):
    four=(c.c_float*4)();g.lib.mod_test_gauges(four);return tuple(round(v,3) for v in four)

def group_rescue(library,world):
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);port,relay=free_port(),free_port(socket.SOCK_DGRAM)
        env=dict(os.environ,XDG_STATE_HOME=str(root/'state-world'))
        server=subprocess.Popen([world,'--port',str(port),'--relay-port',str(relay),'--relay-key',KEY],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,env=env)
        games=[];before=os.environ.get('XDG_STATE_HOME');states={}
        try:
            oracle('listening' in server.stdout.readline(),'openstrand-server did not start')
            for name,at,player in [('Ann',(10,20,30),1),('Bob',(12,20,30),2),('Cee',(10,22,30),3),('Dee',(10,20,3000),4)]:
                states[name]=root/('state-'+name);os.environ['XDG_STATE_HOME']=str(states[name])
                g=Game(folder,library,name,at,player,0,relay,{'virtual_pad':True,'group_rescue':True})
                g.lib.mod_test_set_gauges.argtypes=[c.c_float]*4;g.lib.mod_test_gauges.argtypes=[c.POINTER(c.c_float)]
                g.lib.mod_test_set_vitals.argtypes=[c.c_int,c.c_int]
                g.lib.mod_test_set_gauges(4000,4000,100,100);games.append(g)
            a,b,cc,d=games
            broadcast_oracle(run(games,15,lambda:all(others(g.status())['bodies']==2 for g in (a,b,cc))),('the games never saw each other',[others(g.status()) for g in games]))
            oracle(all(rescue(g.status())['on'] for g in games),('group rescue on',[rescue(g.status()) for g in games]))
            b.lib.mod_test_set_vitals(1,0);b.lib.mod_test_set_gauges(1000,4000,100,100)
            run(games,2)   # Bob's Down flag held 0.4 s, then in his presence at the others'
            for g,script in ((a,'key N 250\nwait 250\n'),(cc,'wait 1200\nkey N 250\nwait 250\n'),(d,'key N 250\nwait 250\n')):
                g.lib.mod_test_run_stamp.restype=c.c_char_p
                (g.root/'pad.script').write_text(f'pad {g.lib.mod_test_run_stamp().decode()}\n'+script)
            oracle(run(games,10,lambda:rescue(a.status())['given']==1 and rescue(cc.status())['asked']==1 and rescue(b.status())['refused']>=1),
                   ('the transfusion never went round',[rescue(g.status()) for g in games]))
            run(games,2)   # anything more that would arrive
            got={g.name:g.status() for g in games};blood={g.name:gauges(g)[:2] for g in games}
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
        r={n:rescue(s) for n,s in got.items()}
        # Bob: one transfusion, Ann's; Cee's refused; his gauge up a quarter of its maximum.
        oracle(r['Bob']['received']==1 and blood['Bob']==(2000,4000),('Bob is given a quarter',r['Bob'],blood['Bob']))
        oracle('RESCUE blood from Ann: 25% (1000 -> 2000 of 4000, read back 2000)' in text['Bob'] and 'Ann gave you blood (25%).' in got['Bob']['notices_shown'],('Bob\'s logs name Ann',text['Bob'][-1500:],got['Bob']['notices_shown']))
        oracle('RESCUE blood from Cee refused: one transfusion every 10 s' in text['Bob'] and 'Cee gave you blood' not in ''.join(got['Bob']['notices_shown']),('never stacking',text['Bob'][-1500:]))
        # Ann: offered once, answered once, paid the same share.
        oracle(r['Ann']['asked']==1 and r['Ann']['given']==1 and blood['Ann']==(3000,4000),('Ann paid a quarter',r['Ann'],blood['Ann']))
        oracle('RESCUE blood offered to Bob' in text['Ann'] and 'RESCUE blood given to Bob (25%), this porter\'s blood 4000 -> 3000 of 4000, read back 3000' in text['Ann'],('Ann\'s log',text['Ann'][-1500:]))
        oracle('You gave Bob blood (25%).' in got['Ann']['notices_shown'],('Ann\'s info log names Bob',got['Ann']['notices_shown']))
        # Cee: offered, refused by Bob's game: no answer, nothing taken.
        oracle(r['Cee']['asked']==1 and r['Cee']['given']==0 and blood['Cee']==(4000,4000),('Cee keeps his blood',r['Cee'],blood['Cee']))
        # Dee, far away: nobody to help, nothing sent.
        oracle(r['Dee']['asked']==0 and r['Dee']['refused']==1 and blood['Dee']==(4000,4000),('the far player',r['Dee']))
        oracle('RESCUE not offered: nobody down or caught within 3 m' in text['Dee'] and 'Nobody near you is down or caught.' in got['Dee']['notices_shown'],('nobody near Dee',text['Dee'][-800:]))

PROPERTIES=dict(rescue=group_rescue)
if __name__=='__main__':
    world=str(Path(sys.argv[1]).resolve())
    if len(sys.argv)==4:
        PROPERTIES[sys.argv[3]](Path(sys.argv[2]).resolve(),world)
    else:
        for name,check in PROPERTIES.items():check(ROOT/'build/fake.so',world)
        # The mutant: the helper's game takes nothing for the blood it gave.
        r=subprocess.run([sys.executable,'-B',__file__,world,str(ROOT/'build/fake-rescue-group.so'),'rescue'],capture_output=True,text=True,timeout=300)
        assert r.returncode==1 and 'oracle' in r.stderr,('SURVIVED fake-rescue-group.so',r.returncode,r.stderr[-800:])
        print('KILLED fake-rescue-group.so')
        print('Blood for a downed or caught player (fake world through openstrand-server): a quarter given to the downed player and paid by the helper, a second helper refused, nothing far')
