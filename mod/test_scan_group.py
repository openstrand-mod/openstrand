"""Odradek scans in group play (group_scan, the relay's broadcast mode), in the fake world through the real server: four
copies of the real mod (fake.so, each with a log folder of its own) and the real openstrand-server. Ann, Bob and Cee stand a
few metres apart, Dee far away. Ann's scan counter is learned, then goes up with a BT 30 m away, cargo 30 m away and a
BT 400 m away (beyond her scanner's 120 m): once its wave had time to spread, "SCAN sent: 1 BTs, 1 cargo" in her log and
one scan sent; in Bob's and Cee's logs "SCAN from Ann", the info-log line naming her ("Ann scanned: 1 BT, 1 cargo near
you."), and the two marks on their HUDs at the places her game had them (with the pings' id tag); nothing at Dee's, and
nothing on Ann's own HUD. The counter standing still sends nothing more. Every log's chain holds.

  python3 test_scan_group.py WORLD                     the test, then its mutant build
  python3 test_scan_group.py WORLD LIBRARY PROPERTY    one property (scan) against another build
"""
import ctypes as c
import os
from pathlib import Path
import re
import socket
import subprocess
import sys
import tempfile

from test_others_broadcast import Game, KEY, free_port, oracle as broadcast_oracle, others, run
from test_bugmark_group import logs, verify_chain

ROOT=Path(__file__).resolve().parent
def oracle(ok,what):
    if not ok:raise AssertionError('scan-group oracle: '+str(what))
def scans(s):return s['group_scan']
def hud(s):return s['group_pings']['hud']   # the pings' set of HUD marks, which the others' scans join

def scan(g,pulse,rng,rows):
    flat=[x for row in rows for x in row]
    g.lib.mod_test_scan.argtypes=[c.c_longlong,c.c_uint,c.POINTER(c.c_double),c.c_uint]
    g.lib.mod_test_scan(pulse,rng,(c.c_double*max(1,len(flat)))(*flat),len(rows))

def group_scan(library,world):
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);port,relay=free_port(),free_port(socket.SOCK_DGRAM)
        env=dict(os.environ,XDG_STATE_HOME=str(root/'state-world'))
        server=subprocess.Popen([world,'--port',str(port),'--relay-port',str(relay),'--relay-key',KEY],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,env=env)
        games=[];before=os.environ.get('XDG_STATE_HOME');states={}
        try:
            oracle('listening' in server.stdout.readline(),'openstrand-server did not start')
            for name,at,player in [('Ann',(10,20,30),1),('Bob',(13,20,30),2),('Cee',(10,26,30),3),('Dee',(10,20,3000),4)]:
                states[name]=root/('state-'+name);os.environ['XDG_STATE_HOME']=str(states[name])
                games.append(Game(folder,library,name,at,player,0,relay,{'group_scan':True}))
            a,b,cc,d=games
            broadcast_oracle(run(games,15,lambda:all(others(g.status())['bodies']==2 for g in (a,b,cc))),('the games never saw each other',[others(g.status()) for g in games]))
            oracle(all(scans(g.status())['on'] for g in games),('group scan on',[scans(g.status()) for g in games]))
            # Ann at (10,20,30) in game axes is (10,30,20) in the core's State axes, where the found places are given.
            scan(a,5,120,[]);run(games,1)                                   # learned: an old scan is not news
            found=[(1,40,30,20,3),(2,10,30,50,0x1234),(1,410,30,20,4)]
            scan(a,6,120,found)
            oracle(run(games,10,lambda:scans(b.status())['told']==1 and scans(cc.status())['told']==1),
                   ('the scan never arrived',[scans(g.status()) for g in games]))
            run(games,5)   # anything more that would arrive; the counter stands still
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
        s={n:scans(v) for n,v in got.items()}
        # Ann: one scan sent, the far BT left out; nothing of her own on her HUD.
        oracle(s['Ann']['sent']==1 and s['Ann']['last_sent']=={'bts':1,'cargo':1,'range':120},('Ann sent one scan',s['Ann']))
        oracle(len(re.findall(r' SCAN sent: 1 BTs, 1 cargo, range 120 m, pulse 6',text['Ann']))==1,('Ann\'s log',text['Ann'][-1500:]))
        oracle(hud(got['Ann'])==[] and s['Ann']['told']==0,('nothing of her own scan on her HUD',hud(got['Ann']),s['Ann']))
        # Bob and Cee: her scan told once, its two marks on the HUD where her game had them (game axes).
        for name in ('Bob','Cee'):
            q=s[name];h=hud(got[name])
            oracle(q['told']==1 and q['shown']==1 and len(re.findall(r' SCAN from Ann at 10,30,20: 1 BTs, 1 cargo, range 120 m',text[name]))==1,('one scan from Ann',name,q,text[name][-1500:]))
            places=sorted([round(x) for x in m['at']] for m in h)
            oracle(len(h)==2 and places==[[10,50,30],[40,20,30]] and all(m['id']>>48==0x5047 for m in h) and h[0]['id']!=h[1]['id'],('her marks on his HUD',name,h))
            oracle('Ann scanned: 1 BT, 1 cargo near you.' in got[name]['notices_shown'],('the info log names her',name,got[name]['notices_shown']))
        oracle(hud(got['Bob'])==hud(got['Cee']),('the same marks for both',hud(got['Bob']),hud(got['Cee'])))
        # Dee, far away: nothing of Ann's.
        oracle(s['Dee']['told']==0 and hud(got['Dee'])==[] and 'SCAN from' not in text['Dee'],('the far player',s['Dee']))

PROPERTIES=dict(scan=group_scan)
if __name__=='__main__':
    world=str(Path(sys.argv[1]).resolve())
    if len(sys.argv)==4:
        PROPERTIES[sys.argv[3]](Path(sys.argv[2]).resolve(),world)
    else:
        for name,check in PROPERTIES.items():check(ROOT/'build/fake.so',world)
        # The mutant: this porter's scan is read but never sent.
        r=subprocess.run([sys.executable,'-B',__file__,world,str(ROOT/'build/fake-scan-group.so'),'scan'],capture_output=True,text=True,timeout=300)
        assert r.returncode==1 and 'oracle' in r.stderr,('SURVIVED fake-scan-group.so',r.returncode,r.stderr[-800:])
        print('KILLED fake-scan-group.so')
        print('Odradek scans in group play (fake world through openstrand-server): the scan read after its wave, sent once, told and shown to the near players, nothing far')
