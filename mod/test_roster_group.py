"""The player list and watching a player in group play (group_roster; the relay's broadcast mode and the server's map
list), in the fake world through the real server: four copies of the real mod (fake.so) and the real openstrand-server. Ann,
Bob and Cee are near each other (Bob 30 m east of Ann and down, Cee 40 m north), Dee far above them (only on the map).
Ann holds O: her list names Bob, Cee and Dee with distance, direction and state, never herself, Dee once (from the map);
] watches Bob (his row and his tag marked, the watch line, a HUD mark at his place), ] again Cee, Esc stops it, letting
go of O hides the list. Nobody else's list opens. Every log's chain holds.

  python3 test_roster_group.py WORLD                     the test, then its mutant build
  python3 test_roster_group.py WORLD LIBRARY PROPERTY    one property (roster) against another build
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

ROOT=Path(__file__).resolve().parent
def oracle(ok,what):
    if not ok:raise AssertionError('roster-group oracle: '+str(what))
def roster(s):return s['group_roster']
class Server(strand.Server):
    """openstrand-server with its relay (its key the server's prefix, as test_map.py), the map rule on (the default)."""
    def __init__(self,world,folder,port,relay):
        self.world,self.folder,self.port=world,Path(folder),port;self.data,self.trace=self.folder/'world.json',self.folder/'calls.log';self.process=None
        self.start('--name','North','--relay-port',str(relay),'--relay-key',strand.PREFIX)

def group_roster(library,world):
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);port,relay=free_port(),free_port(socket.SOCK_DGRAM)
        server=Server(world,root,port,relay);games=[];states={};before=os.environ.get('XDG_STATE_HOME')
        try:
            # Game axes (x east, y north, z up); Dee 2970 m above Ann: not near through the relay, on the map.
            for name,at,player in [('Ann',(10,20,30),1),('Bob',(40,20,30),2),('Cee',(10,60,30),3),('Dee',(10,20,3000),4)]:
                server.sign_in(name);token=server.notice_token(name)
                states[name]=root/('state-'+name);os.environ['XDG_STATE_HOME']=str(states[name])
                # Dee has no list, so no token: a token alone is refused (nothing of hers would use it); the server has her
                # on its map through the relay.
                served={'strand_token':token,'online_server':'http://127.0.0.1:%d/%s/auth/ds'%(port,strand.PREFIX)} if name!='Dee' else {}
                games.append(Game(folder,library,name,at,player,0,relay,{'virtual_pad':True,'group_roster':name!='Dee','relay_key':strand.PREFIX,**served}))
            a,b,cc,d=games
            b.lib.mod_test_set_vitals.argtypes=[c.c_int,c.c_int];b.lib.mod_test_set_vitals(1,0)   # Bob is down
            broadcast_oracle(run(games,15,lambda:all(others(g.status())['bodies']==2 for g in (a,b,cc))),('the games never saw each other',[others(g.status()) for g in games]))
            oracle(all(roster(g.status())['on'] for g in (a,b,cc)) and not roster(d.status())['on'],('the opt-in list',[roster(g.status()) for g in games]))
            oracle(run(games,15,lambda:roster(a.status())['rows']==3),('Dee never on Ann\'s list without player_map',roster(a.status())))
            # Ann: hold O; ] (Bob); ] (Cee); Esc; let go.
            a.lib.mod_test_run_stamp.restype=c.c_char_p
            (a.root/'pad.script').write_text(f'pad {a.lib.mod_test_run_stamp().decode()}\n'
                                             'key O 1500\nkey O+xDD 250\nkey O 1500\nkey O+xDD 250\nkey O 1500\n'
                                             'key O+xDB 250\nkey O 1500\nkey O+ESC 250\nkey O 1500\nkey O+xDD 250\nkey O 1500\nwait 1000\n')
            seen=[];tags=[];marks=[]
            def watch():
                s=a.status();r=roster(s)
                if r['shown'] and (not seen or seen[-1]!=(r['watching'],r['body'],r['title'])):seen.append((r['watching'],r['body'],r['title']))
                # Read the published HUD board, not just the proposed mark in the roster's own status.
                for mark in s['group_pings']['hud']:marks.append((r['watching'],mark['at']))
                tags.append(list(s['label_names']))
                return r['picks']>=4 and r['stops']>=2 and r['opens']>=1 and not r['shown']
            oracle(run(games,20,watch),('the list never went through its steps',roster(a.status()),seen[-3:]))
            run(games,1)
            got={g.name:g.status() for g in games}
            # The help key shares the caption: it closes the roster/watch, then O can show a fresh list.
            (a.root/'pad.script').write_text(f'pad {a.lib.mod_test_run_stamp().decode()}\n'
                                             'key O+xDD 1000\nkey O+F1 1000\nkey O 1000\nwait 1000\n')
            help_steps=[]
            def help_watch():
                r=roster(a.status());step=(r['shown'],r['watching'],r['opens'])
                if not help_steps or help_steps[-1]!=step:help_steps.append(step)
                return r['opens']>=3 and not r['shown']
            oracle(run(games,10,help_watch),('F1 never released the caption',help_steps))
            oracle(any(shown and watching==2 and opens==2 for shown,watching,opens in help_steps)
                   and any(not shown and watching==0 and opens==2 for shown,watching,opens in help_steps)
                   and any(shown and watching==0 and opens==3 for shown,watching,opens in help_steps),('F1 caption priority',help_steps))
        finally:
            for g in games:g.close()
            server.stop()
            if before is None:os.environ.pop('XDG_STATE_HOME',None)
            else:os.environ['XDG_STATE_HOME']=before
        text={}
        for name,state in states.items():
            files=logs(state,'game');oracle(len(files)==1,('one game log',name,files))
            text[name]=files[0].read_text(encoding='utf-8');verify_chain(files[0])
        bodies=[body for _,body,_ in seen]
        # The list: Bob (30 m east, down), Cee (40 m north), Dee from the map (2970 m above: no direction); never Ann.
        first=bodies[0]
        oracle(first[:3]==['   Bob  30 m E  down','   Cee  40 m N','   Dee  3.0 km'],('the rows',first))
        oracle(not any('Ann' in l for body in bodies for l in body),('herself listed',bodies))
        oracle(seen[0][2][0].startswith('Players: 3'),('the title',seen[0][2]))
        # ] watches Bob, then Cee; Esc stops; release hides.
        watched=[w for w,_,_ in seen]
        oracle(2 in watched and 3 in watched and watched.index(2)<watched.index(3),('the picks',watched))
        oracle(any('> Bob  30 m E  down' in body and 'Watching Bob: 30 m east' in body for body in bodies),('Bob\'s watch line',bodies))
        oracle(any('> Cee  40 m N' in body and 'Watching Cee: 40 m north' in body for body in bodies),('Cee\'s watch line',bodies))
        oracle(any(w==2 and i>watched.index(3) for i,w in enumerate(watched)),('[ never returned to Bob',watched))
        oracle(any(w==0 and i>watched.index(3) for i,w in enumerate(watched)),('Esc never stopped it',watched))
        oracle(any(w==2 and abs(at[0]-40)<0.5 and abs(at[1]-20)<0.5 and abs(at[2]-30)<0.5 for w,at in marks),('Bob\'s HUD mark',marks[:3]))
        oracle(any('>> Bob <<' in t for t in tags) and any('>> Cee <<' in t for t in tags),('the watched tags',[t for t in tags if any('>>' in n for n in t)][:3]))
        oracle(not any('>>' in n for n in got['Ann']['label_names']),('a tag still marked',got['Ann']['label_names']))
        r=roster(got['Ann'])
        oracle(r['picks']==4 and r['watching']==0 and not r['shown'] and r['opens']==1 and not r['telop_up'],('Ann\'s list at the end',r))
        oracle(not got['Ann']['group_pings']['hud'],('watch marker left after release',got['Ann']['group_pings']['hud']))
        oracle('ROSTER watching 2 (Bob)' in text['Ann'] and 'ROSTER watch off: Esc' in text['Ann'] and 'ROSTER watch off: released' in text['Ann'] and 'ROSTER hidden' in text['Ann'],('Ann\'s log',text['Ann'][-1500:]))
        for name in ('Bob','Cee'):oracle(roster(got[name])['opens']==0 and not roster(got[name])['shown'],('a list opened without O',name,roster(got[name])))
        oracle(not roster(got['Dee'])['on'],('the list enabled without opt-in',roster(got['Dee'])))

PROPERTIES=dict(roster=group_roster)
if __name__=='__main__':
    world=str(Path(sys.argv[1]).resolve())
    if len(sys.argv)==4:
        PROPERTIES[sys.argv[3]](Path(sys.argv[2]).resolve(),world)
    else:
        for name,check in PROPERTIES.items():check(ROOT/'build/fake.so',world)
        # The mutant: the list is never given the players near.
        r=subprocess.run([sys.executable,'-B',__file__,world,str(ROOT/'build/fake-roster-group.so'),'roster'],capture_output=True,text=True,timeout=300)
        assert r.returncode==1 and 'oracle' in r.stderr,('SURVIVED fake-roster-group.so',r.returncode,r.stderr[-800:])
        print('KILLED fake-roster-group.so')
        print('The player list in group play (fake world through openstrand-server): near and far players with distance, direction and state, ] and [ watch one (row, tag, line, HUD mark), Esc and release stop it')
