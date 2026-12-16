"""Other players in the relay's broadcast mode (config relay_mode "broadcast", crowd.h), in the fake world through the
real server: three copies of the real mod (fake.so: fake game memory; the relay's datagrams handed over by this test
instead of a socket) in group configs, each with a UDP socket of this test's own to the real openstrand-server, and stand-ins
from coop-swarm --mode broadcast around them. Checked from each game's status: bodies made and shown, the names over
them (the stand-ins' too), gear and carried cases with others_gear and others_carry and none without, one player
leaving and coming back, the stand-ins leaving, and that a game's traffic does not grow with the players near it.

  python3 test_others_broadcast.py WORLD SWARM                     the test, then its mutant build
  python3 test_others_broadcast.py WORLD SWARM LIBRARY PROPERTY    one property (crowd, standins) against another build
"""
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from fakeworld import Game, KEY, ROOT, broadcast_oracle as oracle, free_port, labels, others, relay_server, run, wait_ready

def crowd(library,world,swarm):
    """Ann and Bob show gear and cases, Cee has neither setting; three stand-ins walk a circle around them."""
    port,relay=free_port(),free_port(socket.SOCK_DGRAM)
    server=relay_server(world,port,relay)
    games=[];stand=None
    with tempfile.TemporaryDirectory() as folder:
        stop=Path(folder)/'stop'
        try:
            wait_ready(server)
            show=dict(others_gear=True,others_carry=2)
            a=Game(folder,library,'Ann',(10,20,30),1,0,relay,show)
            b=Game(folder,library,'Bob',(13,20,30),2,1,relay,show)
            cc=Game(folder,library,'Cee',(10,26,30),3,2,relay)
            games=[a,b,cc]
            a.wear(2);b.wear(1);cc.wear(3)                                     # Ann the cuff, Bob the backpack (the cases hang on it), Cee both
            b.carry('501:1:3');cc.carry('503:1:4')
            oracle(all(others(g.status())['mode']=='broadcast' and others(g.status())['on'] for g in games),'not in broadcast mode')
            # The three games find each other: two bodies each, shown, named.
            oracle(run(games,15,lambda:all(others(g.status())['bodies']==2 and others(g.status())['shown']==2 for g in games) and labels(a.status())==['Bob','Cee']),
                   ('the games never saw each other',[others(g.status()) for g in games],a.status()['label_names'],a.log()[-1500:]))
            oracle(labels(b.status())==['Ann','Cee'] and labels(cc.status())==['Ann','Bob'],('names',b.status()['label_names'],cc.status()['label_names']))
            # Each label over its own body (2.1 m above the feet).
            at={n['name']:n['at'] for n in a.status()['labels']}
            for g in (b,cc):oracle(abs(at[g.name][0]-g.position[0])<1 and abs(at[g.name][1]-g.position[1])<1 and abs(at[g.name][2]-g.position[2]-2.1)<.5,('label not over its body',g.name,at[g.name],g.position))
            # Three stand-ins on a 9 m circle around Ann, in the same mode.
            x,y,z=a.core()
            stand=subprocess.Popen([swarm,'--relay','127.0.0.1:%d'%relay,'--key',KEY,'--mode','broadcast','--count','3','--centre',str(x),str(y),str(z),'--radius','9',
                                    '--speed','0','--first-id','1001','--seconds','120','--stop',str(stop)],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
            sams=['Sam 1001','Sam 1002','Sam 1003']
            # Five others for Ann; the name labels go to the three nearest (Bob 3 m, Cee 6 m, one of the stand-ins at 9 m:
            # the HUD shows three, nametag::LabelsAtOnce), with the names the stand-ins posted.
            oracle(run(games,15,lambda:others(a.status())['bodies']==5 and others(a.status())['shown']==5 and len(labels(a.status()))==3 and not 'Porter' in labels(a.status())),
                   ('the stand-ins never shown',others(a.status()),a.status()['label_names'],a.log()[-1500:]))
            l=labels(a.status());oracle('Bob' in l and 'Cee' in l and len([n for n in l if n in sams])==1,('labels',l))
            oracle(run(games,5,lambda:others(cc.status())['bodies']==5),('Cee does not see everybody',others(cc.status())))
            # Gear and cases: Bob's cuff and his three cases on his body; Cee sends none and takes none (dropped).
            def dressed():
                s=a.status();by=s['gear_shown']['by']
                return by.get('2')==1 and all(v==0 for k,v in by.items() if k!='2') and s['cases_shown']['by']=={'2':3}
            oracle(run(games,25,dressed),('gear or cases never as sent',a.status()['gear_shown'],a.status()['cases_shown'],a.log()[-2500:]))
            oracle(run(games,10,lambda:b.status()['gear_shown']['by'].get('1')==1),('Bob never dressed Ann',b.status()['gear_shown']))
            sc=cc.status();oracle(sc['gear_shown']['pieces']==0 and sc['cases_shown']['cases']==0 and sc['gear_shown']['sets']==0 and sc['cases_shown']['sets']==0
                                  and sc['cases_shown']['dropped_events']>0,('Cee took something without the settings',sc['gear_shown'],sc['cases_shown']))
            s=a.status();o=others(s)
            oracle(o['refused']==0 and o['malformed']==0 and s['pieces_orphaned']==0,('Ann refused something',o))
            # One client, whoever is near: Ann's datagrams to the server do not grow with five players (pairs: a session each).
            before=o['sent'];began=time.monotonic();run(games,2);rate=(others(a.status())['sent']-before)/(time.monotonic()-began)
            oracle(rate<40,('Ann sends too much for one client',rate))
            # Bob walks away (beyond the server's 200 m): his body, gear, cases and label go; then he comes back.
            b.place((13,20,1000))
            oracle(run(games,10,lambda:others(a.status())['bodies']==4 and 'Bob' not in labels(a.status()) and a.status()['cases_shown']['by']=={} and '2' not in a.status()['gear_shown']['by']),
                   ('Bob never went',others(a.status()),a.status()['label_names'],a.status()['gear_shown'],a.status()['cases_shown']))
            oracle(a.status()['pieces_orphaned']==0,'a body was removed with gear copies on it')
            b.place((13,20,30))
            oracle(run(games,20,lambda:others(a.status())['bodies']==5 and 'Bob' in labels(a.status()) and dressed()),
                   ('Bob came back without his gear or cases',others(a.status()),a.status()['label_names'],a.status()['gear_shown'],a.status()['cases_shown']))
            # The stand-ins stop (BYE): their bodies go; the two games stay.
            stop.write_text('stop');out=stand.communicate(timeout=30)[0];stand=None
            oracle('SWARM done mode=broadcast online=3/3' in out,('the stand-ins',out[-600:]))
            oracle(run(games,10,lambda:others(a.status())['bodies']==2 and labels(a.status())==['Bob','Cee']),('the stand-ins never left',others(a.status()),a.status()['label_names']))
            log=a.log();oracle('OTHERS ready (broadcast)' in log and 'OTHERS player 2 left' in log and log.count('OTHERS player 2 is near')==2,'the log of who came and went')
            oracle(a.status()['pieces_orphaned']==0,'a body was removed with gear copies on it')
        finally:
            if stand:stand.kill();stand.wait()
            for g in games:g.close()
            server.kill();server.wait()

def standins(library,world,swarm):
    """Dressed stand-ins (coop-swarm --gear --weapon --cases varied): Ann (others_gear, others_carry 32, the lab's
    others_weapon "hand") puts on each stand-in's body the pieces it names, a copy of her porter's weapon in its right
    hand, and its 2..5 cases; Bob (others_gear and others_carry only) the same without the weapon. When the stand-ins
    leave, every copy comes off before its body goes."""
    port,relay=free_port(),free_port(socket.SOCK_DGRAM)
    server=relay_server(world,port,relay)
    games=[];stand=None
    with tempfile.TemporaryDirectory() as folder:
        stop=Path(folder)/'stop'
        try:
            wait_ready(server)
            a=Game(folder,library,'Ann',(10,20,30),1,0,relay,dict(others=16,others_gear=True,others_carry=32,others_weapon='hand'))
            b=Game(folder,library,'Bob',(12,20,30),2,1,relay,dict(others=16,others_gear=True,others_carry=32))
            games=[a,b];a.wear(0);b.wear(0)                                    # the porters show nothing: only what the stand-ins name is made
            x,y,z=a.core();count=6
            stand=subprocess.Popen([swarm,'--relay','127.0.0.1:%d'%relay,'--key',KEY,'--mode','broadcast','--count',str(count),'--centre',str(x),str(y),str(z),'--radius','9',
                                    '--speed','0','--first-id','2001','--seconds','120','--stop',str(stop),'--gear','--weapon','--cases','varied'],
                                   stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
            dressed={}
            while len(dressed)<count:
                line=stand.stdout.readline();oracle(line,'coop-swarm ended before it was dressed')
                if line.startswith('SWARM dressed'):
                    f=dict(kv.split('=') for kv in line.split()[2:]);dressed[f['id']]=(int(f['pieces']),int(f['weapon']),int(f['cases']))
            oracle(all(w==1 and 2<=c<=5 and 1<=n<=2 for n,w,c in dressed.values()) and len({c for n,w,c in dressed.values()})>1,('the stand-ins as dressed',dressed))
            want_a={k:n+w for k,(n,w,c) in dressed.items()};want_b={k:n for k,(n,w,c) in dressed.items()};cases={k:c for k,(n,w,c) in dressed.items()}
            def shown(g,want):   # the other game wears and carries nothing
                s=g.status();by={k:v for k,v in s['gear_shown']['by'].items() if k in dressed}
                return others(s)['bodies']==count+1 and by==want and s['cases_shown']['by']==cases
            oracle(run(games,40,lambda:shown(a,want_a) and shown(b,want_b)),
                   ('the stand-ins never dressed',others(a.status()),a.status()['gear_shown'],a.status()['cases_shown'],b.status()['gear_shown'],a.log()[-2500:]))
            s=a.status()
            hands=[p for p in s['pieces'] if p['helper']=='HLP_R_Hand'];oracle(len(hands)==count and all(p['visible'] for p in hands),('weapons in the hands',s['pieces']))
            # Each weapon on its own stand-in's body, 9 m from Ann on the circle; each case one of the two kinds asked for.
            oracle(all(abs(((p['at'][0]-a.position[0])**2+(p['at'][1]-a.position[1])**2)**.5-9)<1.5 for p in hands),('a weapon not on a stand-in',hands))
            oracle(all(c['item'] in (0x0782598d,0) for c in s['cases']) and len(s['cases'])==sum(cases.values()),('cases',s['cases']))
            oracle(not [p for p in b.status()['pieces'] if p['helper']=='HLP_R_Hand'],'a weapon without others_weapon')
            oracle('GEAR player 2001 plan:' in a.log(),'no plan logged for a stand-in')
            # The stand-ins leave: every copy and case goes, and no body went with a copy still on it.
            stop.write_text('stop');stand.communicate(timeout=30);stand=None
            oracle(run(games,15,lambda:others(a.status())['bodies']==1 and a.status()['pieces']==[] and a.status()['cases']==[] and b.status()['pieces']==[]),
                   ('copies left after the stand-ins went',a.status()['pieces'],a.status()['cases']))
            oracle(a.status()['pieces_orphaned']==0 and b.status()['pieces_orphaned']==0,'a body was removed with gear copies on it')
        finally:
            if stand:stand.kill();stand.wait()
            for g in games:g.close()
            server.kill();server.wait()

PROPERTIES=dict(crowd=crowd,standins=standins)
if __name__=='__main__':
    world,swarm=str(Path(sys.argv[1]).resolve()),str(Path(sys.argv[2]).resolve())
    if len(sys.argv)==5:
        PROPERTIES[sys.argv[4]](Path(sys.argv[3]).resolve(),world,swarm)
    else:
        for name,check in PROPERTIES.items():check(ROOT/'build/fake.so',world,swarm)
        # The mutant: a body removed while its copies (the stand-ins' weapons among them) still hang on it.
        r=subprocess.run([sys.executable,'-B',__file__,world,swarm,str(ROOT/'build/fake-others-undressed.so'),'standins'],capture_output=True,text=True,timeout=300)
        assert r.returncode==1 and 'others-broadcast oracle' in r.stderr,('SURVIVED fake-others-undressed.so',r.returncode,r.stderr[-800:])
        print('KILLED fake-others-undressed.so (dressed stand-ins)')
        print('others in broadcast mode (fake world through openstrand-server): names, gear and cases per player, the stand-ins, dressed stand-ins, leaving and coming back passed')
