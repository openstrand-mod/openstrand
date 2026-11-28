"""One owner and four visitors, plus a mid-fight join, through the real openstrand-server.
Also exercises two linked openstrand-server processes with colliding player ids. Game-free only.
"""
from test_fights import Game, oracle, run, near, free_port, KEY, ROOT
import ctypes as c
import socket
import subprocess
import sys
import tempfile
from pathlib import Path
from mutants import parallel

def scenario(library,world,linked=False):
    servers=[];games=[]
    with tempfile.TemporaryDirectory() as folder:
        try:
            ports=[free_port() for _ in range(2 if linked else 1)]
            relays=[free_port(socket.SOCK_DGRAM) for _ in ports]
            for i,port in enumerate(ports):
                args=[world,'--port',str(port),'--relay-port',str(relays[i]),'--relay-key',KEY,'--fight-visitors','8']
                if linked:args += ['--data',str(Path(folder)/('world%d.json'%i)),'--link','other','--link-key','fight-link-key','--link-presence','yes','--link-fights','yes','--link-relay','127.0.0.1:%d'%relays[1-i]]
                server=subprocess.Popen(args,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True);servers.append(server)
                oracle('listening' in server.stdout.readline(),'openstrand-server did not start')
            def add(name,player,x,index):
                g=Game(folder,library,name,(x,0,0),player,len(games),relays[index],dict(host_fights=True,join_fights=True,fight_handoff=True));games.append(g)
                g.lib.mod_test_set_area.argtypes=[c.c_uint];g.lib.mod_test_set_area(200)   # every porter in the same map, as live (MAP area 200)
                return g
            o=add('Owner',1,0,0)
            visitors=[add('Visitor%d'%i,i+1 if linked else i+2,3+5*i,1 if linked else 0) for i in range(4)]
            oracle(run(games,18,lambda:all(g.fights()['on'] for g in games) and all(g.status()['others']['bodies']>=1 for g in games)),('not ready',[g.status()['others'] for g in games]))
            o.lib.mod_test_bts_start(1)
            oracle(run(games,18,lambda:all(g.fights()['joined'] and g.bts()['active'] for g in visitors)),('not joined',[g.fights() for g in games]))
            for i,g in enumerate(visitors):g.lib.mod_test_bts_hit(0,i+2)
            oracle(run(games,12,lambda:all(near(g.life(),86) for g in games)),('four reports',[g.bts() for g in games]))
            run(games,2.5)
            oracle(all(near(g.life(),86) for g in games),('damage repeated',[g.bts() for g in games]))
            late=add('Late',8,30,1 if linked else 0)
            oracle(run(games,12,lambda:late.fights()['joined'] and near(late.life(),86)),('late join',late.bts(),late.fights()))
            # Remove the owner while all visitors remain. Only the nearest one is promoted.
            o.close();alive=[g for g in games if g is not o]
            oracle(run(alive,15,lambda:visitors[0].fights()['role']=='owner' and all(g.fights()['joined'] for g in alive if g is not visitors[0])),('lost hand-off',[g.fights() for g in alive]))
            run(alive,2)
            oracle(sum(g.fights()['role']=='owner' for g in alive)==1,('two owners',[g.fights() for g in alive]))
            oracle(all(near(g.life(),86) for g in alive),('damage replayed after hand-off',[g.bts() for g in alive]))
            for g in visitors[1:]:g.lib.mod_test_bts_hit(0,3)
            late.lib.mod_test_bts_hit(0,4)
            oracle(run(alive,12,lambda:all(near(g.life(),73) for g in alive)),('successor reports',[g.bts() for g in alive]))
            run(alive,2)
            oracle(all(near(g.life(),73) for g in alive),('successor damage repeated',[g.bts() for g in alive]))
            for g in alive:oracle(g.bts()['unkillable']==0 and g.bts()['cleared']==0,('native writes',g.bts()))
            oracle('FIGHT hand-off: this game owns' in visitors[0].log(),'promotion not logged')
        finally:
            for g in games:g.close()
            for s in servers:
                s.kill();s.wait()

def mutant(args):
    world,name=args
    result=subprocess.run([sys.executable,'-B',__file__,world,str(ROOT/'build'/name),'single'],capture_output=True,text=True,timeout=240)
    oracle(result.returncode==1 and 'fights oracle' in result.stderr,('SURVIVED '+name,result.returncode,result.stderr[-1800:]))
    return 'KILLED '+name

if __name__=='__main__':
    world=str(Path(sys.argv[1]).resolve())
    if len(sys.argv)>2:scenario(Path(sys.argv[2]).resolve(),world,len(sys.argv)>3 and sys.argv[3]=='linked')
    else:
        scenario(ROOT/'build/fake.so',world)
        scenario(ROOT/'build/fake.so',world,True)
        for line in parallel(mutant,[(world,name) for name in ['fake-fight-double.so','fake-fight-no-handoff.so','fake-fight-two-owners.so','fake-fight-area-zero.so']]):print(line)
        print('many visitors and linked fights passed')
