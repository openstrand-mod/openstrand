"""Quick chat in group play (quickchat.h, config quick_chat) in the fake world through the real server: four copies of
the real mod (fake.so) connected to openstrand-server over both HTTP (chat channel) and UDP (broadcast relay). Ann, Bob and
Cee stand near each other, Dee far away. Holding X opens the wheel on the telop; pressing 1-8 or moving the mouse picks
a line; release sends it through the chat path (all four players' info logs) AND as a broadcast SignalKind::QuickChat
so Bob and Cee see it over Ann's head on her name tag for 5 s, while Dee (far away) does not; after 5 s the name tag
returns to Ann's plain name. Esc and neutral release send nothing. On a server with chat=off, holding X tells the
player and sends nothing.

  python3 test_quickchat.py WORLD                     the test, then its mutant build
  python3 test_quickchat.py WORLD LIBRARY PROPERTY    one property (quickchat, off) against another build
"""
import ctypes as c
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile

import test_strand_notices as strand
from test_others_broadcast import Game, KEY, free_port, oracle as broadcast_oracle, others, run
from test_bugmark_group import logs, verify_chain

ROOT=Path(__file__).resolve().parent
def oracle(ok,what):
    if not ok:raise AssertionError('quickchat oracle: '+str(what))
def qc(s):return s['quick_chat']
def chat(s):return s['chat']
def script(g,body):
    g.lib.mod_test_run_stamp.restype=c.c_char_p
    (g.root/'pad.script').write_text(f'pad {g.lib.mod_test_run_stamp().decode()}\n'+body)
def telop(g):
    g.lib.mod_test_telop.argtypes=[c.c_char_p,c.c_uint];g.lib.mod_test_telop.restype=c.c_uint
    b=c.create_string_buffer(800);g.lib.mod_test_telop(b,800);return b.value.decode()

class Server(strand.Server):
    def __init__(self,world,folder,port,relay,*rules):
        self.world,self.folder,self.port,self.relay=world,Path(folder),port,relay
        self.data,self.trace=self.folder/'world.json',self.folder/'calls.log'
        self.process=None;self.start('--name','North','--relay-port',str(relay),'--relay-key',KEY,*rules)

def quickchat_world(library,world):
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);port,relay=free_port(),free_port(socket.SOCK_DGRAM)
        before=os.environ.get('XDG_STATE_HOME');states={};games=[]
        os.environ['XDG_STATE_HOME']=str(root/'state-world')
        server=Server(world,folder,port,relay)
        try:
            for name,at,player in [('Ann',(10,20,30),1),('Bob',(13,20,30),2),('Cee',(10,26,30),3),('Dee',(10,20,3000),4)]:
                server.sign_in(name);tok=server.notice_token(name)
                states[name]=root/('state-'+name);os.environ['XDG_STATE_HOME']=str(states[name])
                extra={'virtual_pad':True,'chat':True,'quick_chat':True,'strand_token':tok,
                       'online_server':f'http://127.0.0.1:{port}/{strand.PREFIX}/auth/ds'}
                games.append(Game(folder,library,name,at,player,0,relay,extra))
            a,b,cc,d=games
            broadcast_oracle(run(games,15,lambda:all(others(g.status())['bodies']==2 for g in (a,b,cc))
                                 and all(chat(g.status())['reads']>0 and chat(g.status())['on'] and qc(g.status())['on'] for g in games)),
                             ('games never ready',[(g.name,others(g.status()),chat(g.status()),qc(g.status())) for g in games]))

            # 1. Ann holds X, presses 3 ("Over here"), releases: telop shows selection, then sends to chat + nearby tags for 5 s.
            script(a,'key X 200\nkey X+3 250\nwait 200\n')
            oracle(run(games,5,lambda:qc(a.status())['open'] and qc(a.status())['selected']==3 and '> 3  Over here' in telop(a)),
                   ('wheel did not highlight 3',qc(a.status()),telop(a)))
            oracle(run(games,8,lambda:qc(a.status())['sent']==1 and not qc(a.status())['open']
                       and all('Ann: Over here' in g.status()['notices_shown'] for g in games)
                       and 'Ann: Over here' in b.status()['label_names'] and 'Ann: Over here' in cc.status()['label_names']),
                   ('quick chat 3 did not reach chat and nearby tags',
                    [(g.name,qc(g.status()),g.status()['label_names'],g.status()['notices_shown']) for g in games]))
            oracle(telop(a)=='',('telop left up after release',telop(a)))
            # Far player Dee got the server chat line, NOT the nearby name-tag bubble signal.
            oracle(qc(d.status())['signals_shown']==0 and qc(d.status())['active_bubbles']==0 and 'Ann: Over here' not in d.status()['label_names'],
                   ('far player got bubble',qc(d.status()),d.status()['label_names']))
            # After 5 s the overhead name-tag bubble expires and reverts to plain "Ann".
            oracle(run(games,7,lambda:'Ann' in b.status()['label_names'] and 'Ann: Over here' not in b.status()['label_names']
                       and qc(b.status())['active_bubbles']==0 and 'Ann' in cc.status()['label_names']),
                   ('bubble did not expire after 5 s',b.status()['label_names'],qc(b.status())))

            # 2. Bob holds X and moves mouse UP (screen dy < 0 -> octant 1 "Ready"), releases.
            script(b,'key X 150\nkey X 250 mouse 0 -2000\nwait 200\n')
            oracle(run(games,8,lambda:qc(b.status())['sent']==1
                       and 'Bob: Ready' in a.status()['notices_shown'] and 'Bob: Ready' in b.status()['notices_shown']
                       and 'Bob: Ready' in a.status()['label_names'] and 'Bob: Ready' in cc.status()['label_names']),
                   ('mouse pick Ready failed',[(g.name,qc(g.status()),g.status()['label_names'],g.status()['notices_shown']) for g in games]))

            # 3. Cee holds X, picks 5 ("Thanks"), cancels with Esc -> nothing sent.
            script(cc,'key X+5 150\nkey X+ESC 150\nwait 200\n')
            run(games,2.5)
            oracle(qc(cc.status())['sent']==0 and qc(cc.status())['signals_sent']==0
                   and not any('Thanks' in l for g in games for l in g.status()['notices_shown']),
                   ('Esc cancel sent a line',qc(cc.status()),a.status()['notices_shown']))

            # 4. Ann holds X without picking and releases -> nothing sent.
            script(a,'key X 200\nwait 200\n')
            run(games,2.0)
            oracle(qc(a.status())['sent']==1,('neutral release sent',qc(a.status())))
        finally:
            for g in games:g.close()
            server.stop()
            if before is None:os.environ.pop('XDG_STATE_HOME',None)
            else:os.environ['XDG_STATE_HOME']=before
        for name,state in states.items():
            files=logs(state,'game');oracle(len(files)==1,('one game log',name,files))
            verify_chain(files[0])

def chat_off(library,world):
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);port,relay=free_port(),free_port(socket.SOCK_DGRAM)
        before=os.environ.get('XDG_STATE_HOME')
        os.environ['XDG_STATE_HOME']=str(root/'state-world')
        server=Server(world,folder,port,relay,'--policy-set','chat=off')
        g=None
        try:
            server.sign_in('Ann');tok=server.notice_token('Ann')
            os.environ['XDG_STATE_HOME']=str(root/'state-Ann')
            extra={'virtual_pad':True,'chat':True,'quick_chat':True,'strand_token':tok,
                   'online_server':f'http://127.0.0.1:{port}/{strand.PREFIX}/auth/ds'}
            g=Game(folder,library,'Ann',(10,20,30),1,0,relay,extra)
            oracle(run([g],8,lambda:chat(g.status())['reads']>0),'no chat read')
            oracle(not chat(g.status())['on'],chat(g.status()))
            script(g,'key X+1 250\nwait 200\n')
            oracle(run([g],6,lambda:'Text chat is off on this server.' in g.status()['notices_shown']),
                   ('chat off not told',g.status()['notices_shown']))
            oracle(qc(g.status())['sent']==0 and not qc(g.status())['open'],qc(g.status()))
        finally:
            if g:g.close()
            server.stop()
            if before is None:os.environ.pop('XDG_STATE_HOME',None)
            else:os.environ['XDG_STATE_HOME']=before

PROPERTIES=dict(quickchat=quickchat_world,off=chat_off)
if __name__=='__main__':
    world=str(Path(sys.argv[1]).resolve())
    if len(sys.argv)==4:
        PROPERTIES[sys.argv[3]](Path(sys.argv[2]).resolve(),world)
    else:
        for name,check in PROPERTIES.items():check(ROOT/'build/fake.so',world)
        r=subprocess.run([sys.executable,'-B',__file__,world,str(ROOT/'build/fake-quickchat.so'),'quickchat'],capture_output=True,text=True,timeout=300)
        assert r.returncode==1 and 'quickchat oracle' in r.stderr,('SURVIVED fake-quickchat.so',r.returncode,r.stderr[-800:])
        print('KILLED fake-quickchat.so')
        print('Quick chat in group play (fake world through openstrand-server): 1-8 and mouse pick, chat line + 5 s name-tag bubble near, nothing far, Esc/neutral cancel, chat=off')
