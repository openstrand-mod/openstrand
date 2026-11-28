"""One colour per player in group play (player_colours), in the fake world through the real server: two copies of the
real mod (fake.so, each with a log folder of its own) on the real openstrand-server's relay (broadcast mode), each with the
notice token this test takes for it as the launcher does (its colour choice and its relay id in the request). Ann
chooses teal, Bob leaves it automatic and gets the next colour in join order (orange: Ann's account came first).

Both games read GET /coop/colours and hold the same roster (relay id -> palette index); each mod log says it once
("COLOURS 2 players: 1=teal 2=orange"). Bob pings: the line in Ann's info log carries Bob's colour, and Ann's ping in
Bob's carries hers (the notice adapter gets the colour beside the text, never as markup). Each log's chain holds.

  python3 test_colours_group.py WORLD                     the test, then its mutant build
  python3 test_colours_group.py WORLD LIBRARY PROPERTY    one property (colours) against another build
"""
import ctypes as c
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile

from test_others_broadcast import Game, free_port, oracle as broadcast_oracle, others, run
from test_bugmark_group import logs, verify_chain
import test_strand_notices as strand
from test_handover_group import Server

ROOT=Path(__file__).resolve().parent
TEAL,ORANGE=0x5a9ba9,0xc17936   # palette 1, indices 7 and 1 (world/colours.h)
def oracle(ok,what):
    if not ok:raise AssertionError('colours-group oracle: '+str(what))
def press(g,script):
    g.lib.mod_test_run_stamp.restype=c.c_char_p
    (g.root/'pad.script').write_text(f'pad {g.lib.mod_test_run_stamp().decode()}\n'+script)
def coloured(status,start):
    """The info-log lines that start with `start`, with the colour each was shown in."""
    return [(t,rgb) for t,rgb in zip(status['notices_shown'],status['notices_rgb']) if t.startswith(start)]

def colours(library,world):
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);port,relay=free_port(),free_port(socket.SOCK_DGRAM)
        before=os.environ.get('XDG_STATE_HOME');states={};games=[];server=None
        try:
            os.environ['XDG_STATE_HOME']=str(root/'state-world')
            (root/'server').mkdir();server=Server(world,root/'server',port,relay)
            for name,at,player,choice in [('Ann',(10,20,30),1,'teal'),('Bob',(13,20,30),2,'auto')]:
                server.sign_in(name)
                status,given=server.call('POST','/coop/notice-token',{'player':name,'colour':choice,'relay_id':str(player)});oracle(status==200,given)
                states[name]=root/('state-'+name);os.environ['XDG_STATE_HOME']=str(states[name])
                games.append(Game(folder,library,name,at,player,0,relay,{'virtual_pad':True,'player_colours':True,'group_pings':True,'strand_notices':True,
                                                                         'strand_token':given['token'],'online_server':'http://127.0.0.1:%d/%s/k/%s/auth/ds'%(port,strand.PREFIX,name.lower())}))
            a,b=games
            broadcast_oracle(run(games,15,lambda:all(others(g.status())['bodies']==1 for g in games)),('the games never saw each other',[others(g.status()) for g in games]))
            want={'1':7,'2':1}
            oracle(run(games,20,lambda:all(g.status()['player_colours']['players']==want for g in games)),('the rosters',[g.status()['player_colours'] for g in games]))
            # Bob pings, then Ann: each line in the other's info log in the sender's colour.
            press(b,'key B 250\nwait 250\n')
            oracle(run(games,10,lambda:coloured(a.status(),'Bob pinged')),('Ann never told of Bob\'s ping',a.status()['notices_shown']))
            run(games,1);press(a,'key B 250\nwait 250\n')
            oracle(run(games,10,lambda:coloured(b.status(),'Ann pinged')),('Bob never told of Ann\'s ping',b.status()['notices_shown']))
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
        oracle(coloured(got['Ann'],'Bob pinged')==[(coloured(got['Ann'],'Bob pinged')[0][0],ORANGE)],('Bob\'s ping in Ann\'s log, orange',coloured(got['Ann'],'Bob pinged')))
        oracle(coloured(got['Bob'],'Ann pinged')==[(coloured(got['Bob'],'Ann pinged')[0][0],TEAL)],('Ann\'s ping in Bob\'s log, teal',coloured(got['Bob'],'Ann pinged')))
        oracle(all(rgb==0 for t,rgb in zip(got['Ann']['notices_shown'],got['Ann']['notices_rgb']) if 'pinged' not in t),('only the ping lines coloured',got['Ann']['notices_shown'],got['Ann']['notices_rgb']))
        for name in text:oracle(text[name].count('COLOURS 2 players: 1=teal 2=orange')==1,('the roster logged once',name,text[name][-1500:]))

PROPERTIES=dict(colours=colours)
if __name__=='__main__':
    world=str(Path(sys.argv[1]).resolve())
    if len(sys.argv)==4:
        PROPERTIES[sys.argv[3]](Path(sys.argv[2]).resolve(),world)
    else:
        for name,check in PROPERTIES.items():check(ROOT/'build/fake.so',world)
        # The mutant: every player is looked up as the first one in the roster (Bob's ping drawn in Ann's teal).
        r=subprocess.run([sys.executable,'-B',__file__,world,str(ROOT/'build/fake-colours-lookup.so'),'colours'],capture_output=True,text=True,timeout=300)
        assert r.returncode==1 and 'oracle' in r.stderr,('SURVIVED fake-colours-lookup.so',r.returncode,r.stderr[-800:])
        print('KILLED fake-colours-lookup.so')
        print('Player colours in group play (fake world through openstrand-server): one roster in both games from the server, each ping line in its sender\'s colour')
