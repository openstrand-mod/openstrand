"""Fights with visitors (config host_fights, join_fights; fights.h) in the fake world through the real server: copies of
the real mod (fake.so: fake game memory, a fake catcher manager and gazers, mod_test_bts_*; the relay's datagrams
handed over by this test) in group configs in broadcast mode, each with a UDP socket of this test's own to the real
openstrand-server, started with --fight-visitors 2. Checked from each game's status: a catcher fight in the owner's game is
offered and joined by two visitors, each visitor's game shows it with a fight of its own at the owner's life, a
visitor's hit and the owner's own come off one health bar on the owner's terms, a gazer a visitor destroys goes in the
owner's world and in nobody else's, the cap leaves a third player out, a game with a fight of its own and a game without
the settings take no part, a visitor never announces the fight it shows, and when the owner's game goes away the
visitors are released and the fight each showed is sent back (once, not the cleared command: their gazers and cleared
spheres as they were, nothing the visit made left running).

  python3 test_fights.py WORLD                     the test, then its mutant builds
  python3 test_fights.py WORLD LIBRARY PROPERTY    one property (visit) against another build
"""
from pathlib import Path
import socket
import subprocess
import sys
import tempfile

from fakeworld import FightGame as Game, ROOT, free_port, near, oracle_for, relay_server, run, wait_ready

oracle=oracle_for('fights')
def visit(library,world):
    port,relay=free_port(),free_port(socket.SOCK_DGRAM)
    server=relay_server(world,port,relay,'--fight-visitors','2')
    games=[]
    with tempfile.TemporaryDirectory() as folder:
        try:
            wait_ready(server)
            # group_boss_mirror off: with it (the default) the fight goes on in a visitor's game when the owner's goes
            # (fight_handoff, test_fights_group.py); this is the visit without it, released when the owner goes.
            plain=dict(group_boss_mirror=False)
            both=dict(host_fights=True,join_fights=True,**plain)
            # Both are on by default in group play (owner 2026-12-16): each game here says what it does.
            o=Game(folder,library,'Ona',(0,0,0),1,0,relay,dict(host_fights=True,join_fights=False,**plain))
            a=Game(folder,library,'Abe',(6,0,0),2,1,relay,both)          # a visitor that also hosts its own fights
            b=Game(folder,library,'Bea',(0,8,0),3,2,relay,dict(join_fights=True,host_fights=False,**plain))
            own=Game(folder,library,'Cy',(9,9,0),4,3,relay,dict(join_fights=True,host_fights=False,**plain))
            off=Game(folder,library,'Dot',(3,3,0),5,4,relay,dict(host_fights=False,join_fights=False))
            games=[o,a,b,own,off]
            own.lib.mod_test_bts_start(1);own.lib.mod_test_bts_hit(0,25)   # Cy's game runs a fight of its own
            oracle(run(games,15,lambda:all(g.status()['others']['bodies']==4 for g in games)),('the games never saw each other',[g.status()['others'] for g in games]))
            oracle(all(g.fights()['on'] for g in (o,a,b,own)) and not off.fights()['on'],('fights not ready',[g.fights() for g in games]))
            # A catcher fight starts in Ona's game: offered, joined by Abe and Bea; each shows it with a fight of its own.
            o.lib.mod_test_bts_start(1)
            oracle(run(games,15,lambda:all(g.fights()['joined'] for g in (a,b)) and all(g.bts()['active'] for g in (a,b))),
                   ('the visitors never joined',o.fights(),a.fights(),b.fights(),a.log()[-1500:]))
            oracle(o.fights()['role']=='owner' and a.fights()['role']=='visitor' and b.fights()['role']=='visitor',('roles',o.fights(),a.fights(),b.fights()))
            oracle(run(games,5,lambda:o.fights()['visitors']==2),('the owner never heard of two visitors',o.fights()))
            for g in (a,b):oracle(g.bts()['commands']==[0] and near(g.life(),100),('the shown fight',g.name,g.bts()))
            # Abe hosts fights too, and never announces the one he shows.
            run(games,1.5)
            oracle(a.fights()['hosted']==0 and a.fights()['role']=='visitor' and a.fights()['joined'],('a visitor announced the fight it shows',a.fights()))
            # One health bar on the owner's terms.
            a.lib.mod_test_bts_hit(0,10)
            oracle(run(games,10,lambda:near(o.life(),90) and near(b.life(),90) and near(a.life(),90)),('a visitor\'s hit',o.bts(),a.bts(),b.bts(),o.fights(),a.fights()))
            o.lib.mod_test_bts_hit(0,20)
            oracle(run(games,10,lambda:near(o.life(),70) and near(b.life(),70) and near(a.life(),70)),('the owner\'s hit',o.bts(),a.bts(),b.bts()))
            # A gazer Abe destroys in his world: destroyed in Ona's, in nobody else's.
            a.lib.mod_test_bts_kill(0x501)
            oracle(run(games,10,lambda:o.lib.mod_test_bts_gazer_life(0x501)==0),('the owner never destroyed the visitor\'s gazer',o.bts(),o.fights()))
            oracle(o.bts()['destroyed']==[0x501] and all(g.lib.mod_test_bts_gazer_life(0x501)==300 for g in (b,own,off)),('gazers',[g.bts() for g in games]))
            # Reports reach the owner only; the owner's state the visitors only.
            oracle(o.fights()['reports_taken']>0 and a.fights()['reports_taken']==0 and b.fights()['reports_taken']==0,('reports',o.fights(),a.fights(),b.fights()))
            oracle(o.fights()['states_taken']==0 and own.fights()['states_taken']==0,('states',o.fights(),own.fights()))
            # Cy's own fight comes first; Dot has no settings: neither takes part, nothing is written in their worlds.
            for g in (own,off):oracle(g.bts()['commands']==[] and g.bts()['writes']==0,('a world that took no part',g.name,g.bts()))
            oracle(own.fights()['own_first']>=1 and own.fights()['role']=='none' and near(own.life(),75),('own first',own.fights(),own.bts()))
            # Cy's own fight ends: offered again, but the fight has two visitors, the server's cap: Cy stays out.
            own.lib.mod_test_bts_end(1)
            run(games,4)
            oracle(own.fights()['role']=='none' and own.fights()['visits']==0 and own.bts()['commands']==[],('the cap',own.fights(),own.bts()))
            # Ona's game goes away: both visitors are released and the fight each showed is sent back, no cleared area left.
            writes={g.name:g.bts()['writes'] for g in (a,b)}
            o.close();games=[a,b,own,off]
            oracle(run(games,10,lambda:all(g.fights()['role']=='none' for g in (a,b))),('the visitors never released',a.fights(),b.fights()))
            oracle(run(games,5,lambda:all(not g.bts()['active'] for g in (a,b))),('a fight shown for the visit outlived it',a.bts(),b.bts(),a.fights()))
            run(games,2)
            for g in (a,b):
                x=g.bts()
                oracle(x['commands']==[0] and x['sent_back']==1 and not x['active'] and x['cleared']==0 and x['unkillable']==0 and x['destroyed']==[],('a released visitor\'s world',g.name,x))
                oracle(x['writes']==writes[g.name] and g.fights()['sent_back']==1 and not g.fights()['shown'],('written after the release',g.name,x['writes'],writes[g.name],g.fights()))
            oracle(b.lib.mod_test_bts_gazer_life(0x501)==300 and own.bts()['sent_back']==0 and off.bts()['sent_back']==0,('the other worlds',b.bts(),own.bts(),off.bts()))
            log=a.log();oracle('FIGHT joining the fight of player 1' in log and 'FIGHT the visit ends' in log and 'FIGHT the fight shown here is sent back (the visit is over)' in log,'the log of the visit')
        finally:
            for g in games:g.close()
            server.kill();server.wait()

PROPERTIES=dict(visit=visit)
MUTANTS=['fake-fight-visitor-hosts.so','fake-fight-gone-clears.so','fake-fight-copy-stays.so','fake-fight-settings.so']
if __name__=='__main__':
    world=str(Path(sys.argv[1]).resolve())
    if len(sys.argv)==4:
        PROPERTIES[sys.argv[3]](Path(sys.argv[2]).resolve(),world)
    else:
        for name,check in PROPERTIES.items():check(ROOT/'build/fake.so',world)
        # The mutants: a visitor that announces the fight it shows; the shown fight ended (a cleared sphere written) when
        # the owner goes; the shown fight left running when the owner goes; join_fights ignored (a game without it joins).
        for m in MUTANTS:
            r=subprocess.run([sys.executable,'-B',__file__,world,str(ROOT/'build'/m),'visit'],capture_output=True,text=True,timeout=300)
            assert r.returncode==1 and 'fights oracle' in r.stderr,('SURVIVED '+m,r.returncode,r.stderr[-800:])
            print('KILLED '+m)
        print('fights with visitors (fake world through openstrand-server): offered, joined to the cap, one health bar, gazers, own fights first, the owner leaving passed')
