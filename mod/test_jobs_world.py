"""Jobs in the fake world through the real server (docs/reference/features/jobs.md, phase 1): four copies of the real mod (fake.so)
in group play with `jobs` and the real openstrand-server relay.

- A convoy (co-op) job, by "any", team of at least 2: Ann and Bob load it (Ann through puppet.job from a file, Bob from a
  DSJ1 paste string in his config, written by a Python encoder here: a second reading of the format), stand at its start;
  Ann's `go` asks the relay (RaceStart), both games count down and start with one convoy id. Bob reaches the first
  checkpoint, Ann the second: the stage is done in both games; both finish. A rain trigger with `where: team` fired by
  Ann's porter is posted in both games (`rain 60` in each one's mod_status `posted`).
- by "all" with Cee in the convoy: Cee rides a vehicle (no_vehicles, each) and fails out; Ann and Bob go on and finish.
- Dee runs a race alone with the private-room fallback on: entering the trap's area posts `privateroom 1`, the room
  (made-up flags) brings `replaycode 289`, the boss beaten and back, the job finishes; a titan boss trap is refused
  without job_arena_bosses; a MULE trap is posted as `mulereinforce` and cleaned up (`mulerelease 0 KEY`, its own MULEs) when its stage ends; a job above `job_actions` is refused at load.
- Traps in a convoy: Ann (host_fights), Bob (join_fights) and Cee (no fights) start a convoy; Ann sets off a catcher
  boss trap and a MULE trap. Ann's game posts `catcherat` and `mulereinforce`; Bob's and Cee's post their own
  `mulereinforce` at the same place and no `catcherat`. Ann's catcher fight (made up here, as the game would start it)
  is offered and Bob joins it as a visitor. When the stage ends, Ann's game ends her fight and releases her MULEs, Bob's
  ends the copy he shows and releases his MULEs, Cee's releases his MULEs and ends no fight (he shows none).
- Titan and whale traps (bossTraps): the arena loaded ahead, the fight at the place, beaten by its life, given back in
  order at the stage's end, after a Game Over and its load (the old fight never ended), on abandon; in a convoy the
  fight is the member's own and never offered (fake-arena-trap-offered.so: Bob joins it, and must fail).
- The job board and story jobs: the board lists the server's job and loads it, a Boss Battle story job runs through the
  room, a standard order story job starts only when available and finishes when completed; an unverified entry is
  refused; no board without `jobs`.
- Hostile mode with the server's `hostile=on`: Ann's shove lands once on Bob (his stamina 100 to 60) and is answered;
  a second within the immunity changes nothing; Cee without `hostile` cannot load the hostile race.
- The mutant builds fake-job-signals.so (nothing of the job reaches the relay) must fail the convoy (it never starts
  together), fake-job-visit-ungated.so (a convoy member's boss trap cleanup without a shown fight) and
  fake-job-visit-end-refused.so (that cleanup refused for the fight a visitor shows, which then outlives the stage) the traps.

  python3 test_jobs_world.py WORLD                     the test, then its mutant builds
  python3 test_jobs_world.py WORLD PROPERTY            one property against build/fake.so
  python3 test_jobs_world.py WORLD mutant FAKE.so      one mutant build against the property it must fail
  python3 test_jobs_world.py WORLD LIBRARY PROPERTY    one property against another build
(make runs the properties and the mutants as targets of their own, jobs-world-PROPERTY and jobs-world-mutant-NAME, so a
parallel test run spreads them.)
"""
import ctypes as c
import json
import os
from pathlib import Path
import re
import socket
import subprocess
import sys
import tempfile
import zlib
from fakeworld import free_port, stop, walk, Game, KEY, oracle_for, run, wait_ready
from dsroute import base32   # after fakeworld, which puts ../tools on sys.path

ROOT=Path(__file__).resolve().parent

oracle=oracle_for('jobs-world')

def paste(text):
    """DSJ1-: CRC-32 (LE) of the token stream, then the stream: literal runs only (a byte n, then n+1 bytes)."""
    raw=text.encode();stream=bytearray()
    for i in range(0,len(raw),128):chunk=raw[i:i+128];stream.append(len(chunk)-1);stream+=chunk
    return 'DSJ1-'+base32(zlib.crc32(bytes(stream)).to_bytes(4,'little')+bytes(stream))

# Presence axes (x, y up, z); the porters move in the game's (x, y, z up). A 60 m job along x at height 5.
def job(name,by='any',extra_triggers=(),stages=None,modes=('coop',),team_min=2,restrictions=None):
    doc={'format':1,'name':name,'modes':list(modes),'team':{'min':team_min,'max':8},
         'start':{'at':[0,5,0],'radius':6,'countdown':True},
         'checkpoints':[{'id':'c1','at':[20,5,0],'radius':4,'name':'Ridge'},{'id':'c2','at':[40,5,0],'radius':4,'name':'Pass'},{'id':'c3','at':[60,5,0],'radius':4,'name':'End'}],
         'areas':[{'id':'a1','circle':{'at':[40,5,0],'radius':6}}],
         'stages':stages or [{'id':'s1','objectives':[{'reach':['c1','c2'],'order':False,'by':by}]},{'id':'s2','objectives':[{'reach':['c3']}]}],
         'restrictions':restrictions if restrictions is not None else [{'rule':'no_vehicles','on':'fail','who':'each'}],
         'triggers':[{'id':'t1','when':{'enter':'a1'},'who':'first','do':[{'message':'Rain on the pass.'},{'rain':{'seconds':60},'where':'team'}]},*extra_triggers]}
    return json.dumps(doc)
def jobs(s):return s['job']
def stamp(g):g.lib.mod_test_run_stamp.restype=c.c_char_p;return g.lib.mod_test_run_stamp().decode()
def command(g,line):(g.root/'puppet.job').write_text(f'{line} {stamp(g)}\n')
def put(g,name,text):(g.root/'jobs').mkdir(exist_ok=True);(g.root/'jobs'/(name+'.dsjob.json')).write_text(text)
def server(root,port,relay,extra=()):
    s=subprocess.Popen([world,'--port',str(port),'--relay-port',str(relay),'--relay-key',KEY,'--data',str(root/'world.json'),*extra],
                       stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,env=dict(os.environ,XDG_STATE_HOME=str(root/'state-world')))
    wait_ready(s);return s
def convoy(library,world_):
    global world;world=world_
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);port,relay=free_port(),free_port(socket.SOCK_DGRAM);srv=server(root,port,relay)
        games=[];before=os.environ.get('XDG_STATE_HOME')
        try:
            text=job('Pass run')
            for name,at,player,extra in [('Ann',(0,0,5),1,{}),('Bob',(2,0,5),2,{'job':paste(text),'job_mode':'coop'}),('Cee',(1,2,5),3,{})]:
                os.environ['XDG_STATE_HOME']=str(root/('state-'+name))
                games.append(Game(folder,library,name,at,player,0,relay,{'virtual_pad':True,'notices':True,'jobs':True,'job_actions':'enemies',**extra}))
            a,b,cc=games
            oracle(jobs(b.status())['state'] in ('loaded','ready'),('Bob\'s job from the paste string',jobs(b.status())))
            put(a,'pass',text);command(a,'load pass coop')
            # Cee: the same rules but "by all", another job (another digest): not in this convoy.
            put(cc,'all',job('Pass run all',by='all'));command(cc,'load all coop')
            oracle(run(games,10,lambda:all(jobs(g.status())['state']=='ready' for g in games)),('not ready',[jobs(g.status()) for g in games]))
            oracle(jobs(a.status())['digest']==jobs(b.status())['digest'],('one job, one digest',jobs(a.status()),jobs(b.status())))
            run(games,2.5)   # JobJoin every 2 s: Ann's game counts Bob at the start
            command(a,'go')
            oracle(run(games,10,lambda:jobs(a.status())['state']=='running' and jobs(b.status())['state']=='running'),('never started together',[jobs(g.status()) for g in games]))
            sa,sb=jobs(a.status()),jobs(b.status())
            oracle(sa['team']==sb['team'] and sa['team']!=0 and sa['together'] and sb['together'],('one convoy',sa,sb))
            oracle(jobs(cc.status())['state']=='ready',('Cee started with another job\'s convoy',jobs(cc.status())))
            # Bob to Ridge (20 m) and waits; Ann straight to the Pass (40 m): the stage is the convoy's.
            walk([a,b],[[(0,0,5),(41,0,5)],[(2,0,5),(20,0,5)]],8)
            oracle(run(games,4,lambda:jobs(a.status())['stage']==1 and jobs(b.status())['stage']==1),('the stage not merged',jobs(a.status()),jobs(b.status())))
            sa,sb=jobs(a.status()),jobs(b.status())
            oracle(sa['members']==2 and sb['members']==2 and 'c1' in sa['reached'] and 'c2' in sb['reached'],('the checkpoints of both',sa,sb))
            oracle(any('rain 60' in p for p in sa['posted']) and any('rain 60' in p for p in sb['posted']),('the team rain posted in both games',sa['posted'],sb['posted']))
            walk([a,b],[[(41,0,5),(61,0,5)],[(20,0,5),(30,0,5)]],8)
            oracle(run(games,4,lambda:jobs(a.status())['state']=='finished' and jobs(b.status())['state']=='finished'),('not finished together',jobs(a.status()),jobs(b.status())))
            got={g.name:g.status() for g in games}
            telop=c.create_string_buffer(512);a.lib.mod_test_telop(telop,512)
            # The caption paced (live jb7): hidden before each show once up, at most about one show a second.
            cap=got['Ann']['job_caption'];seconds=jobs(got['Ann'])['result_ms']/1000+15
            oracle(1<=cap['shows']<=seconds and cap['hides']>=cap['shows']-1,('the caption shown too often',cap,seconds))
        finally:
            for g in games:g.close()
            stop(srv)
            if before is None:os.environ.pop('XDG_STATE_HOME',None)
            else:os.environ['XDG_STATE_HOME']=before
        shown=got['Ann']['notices_shown']
        oracle('Ridge reached.' in shown or any('finished in' in n for n in shown),('the job\'s lines in the info log',shown))
        oracle(b'Pass run' in telop.value,('the caption',telop.value))

def allConvoy(library,world_):
    global world;world=world_
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);port,relay=free_port(),free_port(socket.SOCK_DGRAM);srv=server(root,port,relay)
        games=[];before=os.environ.get('XDG_STATE_HOME')
        try:
            text=job('Every one',by='all',team_min=3)
            for name,at,player in [('Ann',(0,0,5),1),('Bob',(2,0,5),2),('Cee',(1,2,5),3)]:
                os.environ['XDG_STATE_HOME']=str(root/('state-'+name))
                games.append(Game(folder,library,name,at,player,0,relay,{'virtual_pad':True,'jobs':True}))
            a,b,cc=games
            for g in games:put(g,'every',text);command(g,'load every coop')
            oracle(run(games,10,lambda:all(jobs(g.status())['state']=='ready' for g in games)),('not ready',[jobs(g.status()) for g in games]))
            run(games,2.5);command(b,'go')
            oracle(run(games,10,lambda:all(jobs(g.status())['state']=='running' for g in games)),('never started together',[jobs(g.status()) for g in games]))
            oracle(run(games,3,lambda:all(jobs(g.status())['members']==3 for g in games)),('three members',[jobs(g.status()) for g in games]))
            # Cee rides (no_vehicles, each): he fails out alone.
            walk([a,b],[[(0,0,5),(20,0,5)],[(2,0,5),(20,0,5)]],8)
            oracle(jobs(a.status())['stage']==0,('by all: not done before Cee',jobs(a.status())))
            # Cee's porter rides (the fake world's ride: his presence flags say Vehicle).
            cc.lib.mod_test_set_ride_kind(1)
            oracle(run(games,6,lambda:jobs(cc.status())['state']=='failed'),('Cee did not fail out',jobs(cc.status())))
            oracle(run(games,4,lambda:jobs(a.status())['active']==2 and jobs(b.status())['active']==2),('Cee still counted',jobs(a.status()),jobs(b.status())))
            walk([a,b],[[(20,0,5),(40,0,5),(61,0,5)],[(20,0,5),(40,0,5),(61,0,5)]],8)
            oracle(run(games,4,lambda:jobs(a.status())['state']=='finished' and jobs(b.status())['state']=='finished'),('not finished without Cee',jobs(a.status()),jobs(b.status())))
        finally:
            for g in games:g.close()
            stop(srv)
            if before is None:os.environ.pop('XDG_STATE_HOME',None)
            else:os.environ['XDG_STATE_HOME']=before

def arena(library,world_):
    global world;world=world_
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);port,relay=free_port(),free_port(socket.SOCK_DGRAM);srv=server(root,port,relay)
        games=[];before=os.environ.get('XDG_STATE_HOME')
        try:
            os.environ['XDG_STATE_HOME']=str(root/'state-Dee')
            d=Game(folder,library,'Dee',(0,0,5),4,0,relay,{'virtual_pad':True,'jobs':True,'job_actions':'boss','job_arena_fallback':True});games.append(d)
            d.lib.mod_test_set_job_flags.argtypes=[c.c_uint64,c.c_int]
            trap=[{'id':'t2','when':{'enter':'a1'},'do':[{'arena':{'replay':289}}]},{'id':'t3','when':{'checkpoint':'c1'},'do':[{'boss_trap':{'boss':'titan','at':[20,5,0]}},{'mule_trap':{'count':2,'at':[25,5,3]}}]}]
            text=job('Trap run',extra_triggers=trap,modes=('race',),team_min=1,
                     stages=[{'id':'s1','objectives':[{'reach':['c1','c2']}]},{'id':'s2','objectives':[{'defeat':'t2'}]},{'id':'s3','objectives':[{'reach':['c3']}]}])
            put(d,'trap',text);command(d,'load trap race')
            oracle(run(games,5,lambda:jobs(d.status())['state']=='ready'),('not ready',jobs(d.status())))
            command(d,'go')
            oracle(run(games,9,lambda:jobs(d.status())['state']=='running'),('not started',jobs(d.status())))
            walk([d],[[(0,0,5),(40,0,5)]],8)
            oracle(run(games,2,lambda:jobs(d.status())['state']=='suspended'),('the trap did not suspend the run',jobs(d.status())))
            s=jobs(d.status())
            oracle(any(p.endswith('privateroom 1') for p in s['posted']) and not any('replaycode' in p for p in s['posted']),('the room first',s['posted']))
            oracle(any('job_arena_bosses' in r for r in s['refused']),('the titan trap refused (job_arena_bosses off)',s['refused']))
            oracle(any(re.search(r'mulereinforce 2 25 3 5 \d+$',p) for p in s['posted']),('the MULE trap posted in the game\'s axes',s['posted']))
            # Its handler either ran (then its cleanup comes when stage 1 ends) or refused (said as the trap's message).
            mule_refused=any(r.startswith('mule_trap:') for r in s['refused'])
            d.lib.mod_test_set_job_flags(1<<3,1);d.place((900,900,5))
            oracle(run(games,2,lambda:any('replaycode 289' in p for p in jobs(d.status())['posted'])),('no replay code in the room',jobs(d.status())))
            d.lib.mod_test_set_job_flags(1<<15,1);run(games,0.5);d.lib.mod_test_set_job_flags(1<<16,1);run(games,0.5)
            d.lib.mod_test_set_job_flags(1<<3,1);run(games,0.5);d.place((40,0,5));d.lib.mod_test_set_job_flags(0,1)
            oracle(run(games,3,lambda:jobs(d.status())['state']=='running' and jobs(d.status())['stage']==2),('not back from the fight',jobs(d.status())))
            oracle(mule_refused or any(re.search(r'mulerelease 0 \d+$',p) for p in jobs(d.status())['posted']),('the MULE trap not cleaned up at its stage\'s end',jobs(d.status())))
            walk([d],[[(40,0,5),(61,0,5)]],8)
            oracle(run(games,3,lambda:jobs(d.status())['state']=='finished'),('not finished',jobs(d.status())))
            oracle(jobs(d.status())['breaches']==0,('the trip counted as a teleport',jobs(d.status())))
            # A job above this server's tier (job_actions message, a rain in it) is refused at load.
            os.environ['XDG_STATE_HOME']=str(root/'state-Eve')
            e=Game(folder,library,'Eve',(0,0,5),5,0,relay,{'virtual_pad':True,'jobs':True,'job_actions':'message'});games.append(e)
            put(e,'pass',job('Pass run'));command(e,'load pass coop');run(games,1)
            oracle(not jobs(e.status())['on'] and 'JOB not loaded: not on this server' in e.log(),('above the tier, loaded',jobs(e.status())))
        finally:
            for g in games:g.close()
            stop(srv)
            if before is None:os.environ.pop('XDG_STATE_HOME',None)
            else:os.environ['XDG_STATE_HOME']=before

def convoyTraps(library,world_):
    global world;world=world_
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);port,relay=free_port(),free_port(socket.SOCK_DGRAM);srv=server(root,port,relay,('--fight-visitors','4'))
        games=[];before=os.environ.get('XDG_STATE_HOME')
        try:
            trap=[{'id':'t2','when':{'enter':'a1'},'do':[{'boss_trap':{'boss':'octopus','at':[40,5,0]}},{'mule_trap':{'count':2,'at':[45,5,3]}}]}]
            text=job('Trap convoy',extra_triggers=trap,team_min=3,stages=[{'id':'s1','objectives':[{'reach':['c1']}]},{'id':'s2','objectives':[{'reach':['c2','c3']}]}])
            for name,at,player,extra in [('Ann',(0,0,5),1,{'host_fights':True,'join_fights':False}),('Bob',(2,0,5),2,{'join_fights':True,'host_fights':False}),('Cee',(1,2,5),3,{'host_fights':False,'join_fights':False})]:
                os.environ['XDG_STATE_HOME']=str(root/('state-'+name))
                g=Game(folder,library,name,at,player,0,relay,{'virtual_pad':True,'jobs':True,'job_actions':'boss',**extra});games.append(g)
                g.lib.mod_test_set_area.argtypes=[c.c_uint];g.lib.mod_test_set_area(200)   # one map, as live
                put(g,'traps',text);command(g,'load traps coop')
            a,b,cc=games
            oracle(run(games,10,lambda:all(jobs(g.status())['state']=='ready' for g in games)),('not ready',[jobs(g.status()) for g in games]))
            run(games,2.5);command(a,'go')
            oracle(run(games,10,lambda:all(jobs(g.status())['state']=='running' for g in games)),('never started together',[jobs(g.status()) for g in games]))
            # Ann into the trap's area (Bob and Cee stay at the start, 40 m away): the convoy's trap in every game.
            walk([a],[[(0,0,5),(38,0,5)]],8)
            oracle(run(games,4,lambda:all(any(re.search(r'mulereinforce 2 45 3 5 \d+$',p) for p in jobs(g.status())['posted']) for g in games)),
                   ('the MULE trap not made in every game',[jobs(g.status())['posted'] for g in games]))
            oracle(any(p.endswith('catcherat 40 0 5 0') for p in jobs(a.status())['posted']),('Ann\'s catcher fight not asked',jobs(a.status())['posted']))
            oracle(not any('catcherat ' in p for g in (b,cc) for p in jobs(g.status())['posted']),('a second catcher fight',[jobs(g.status())['posted'] for g in (b,cc)]))
            oracle('JOB trap boss_trap (from the convoy)' in b.log() and 'JOB trap boss_trap (from the convoy)' in cc.log(),('the boss trap not heard of',b.log()[-600:]))
            # Ann's game starts the catcher fight (as catcherat does in the game): offered, Bob joins as a visitor.
            a.lib.mod_test_bts_start(1)
            oracle(run(games,12,lambda:b.status()['fights']['joined'] and b.status()['fake_bts']['active']),('Bob did not join Ann\'s fight',b.status()['fights'],a.status()['fights']))
            oracle(cc.status()['fights']['role']=='none' and not cc.status()['fake_bts']['active'],('Cee shows a fight',cc.status()['fights']))
            # Ann to the end: the stage (and the run) ends, every game cleans up its part.
            mark=[len(g.log()) for g in games]
            walk([a],[[(38,0,5),(61,0,5)]],8)
            oracle(run(games,4,lambda:all(jobs(g.status())['state']=='finished' for g in games)),('not finished',[jobs(g.status()) for g in games]))
            run(games,1)
            la,lb,lc=(g.log()[m:] for g,m in zip(games,mark))
            oracle('JOB posted puppet.cargo catcherat_end 101' in la and 'JOB posted puppet.cargo mulerelease 0' in la,('Ann\'s cleanup',la[-800:]))
            oracle('JOB posted puppet.cargo catcherat_end 101' in lb and 'JOB posted puppet.cargo mulerelease 0' in lb,('Bob\'s cleanup (his copy, his MULEs)',lb[-800:]))
            # Bob's cleanup ends the fight his game shows for the visit (sent back once, no cleared area); Ann's own fight is not his to end.
            oracle(run(games,4,lambda:not b.status()['fake_bts']['active']),('the fight Bob shows outlived the trap\'s cleanup',b.status()['fake_bts'],b.status()['fights'],b.log()[-1200:]))
            x=b.status()['fake_bts'];oracle(x['sent_back']==1 and x['cleared']==0 and x['commands']==[0],('Bob\'s world after the cleanup',x))
            oracle(a.status()['fake_bts']['sent_back']==0 and cc.status()['fake_bts']['sent_back']==0,('a fight sent back in another game',a.status()['fake_bts'],cc.status()['fake_bts']))
            run(games,2);oracle(b.status()['fake_bts']['sent_back']==1 and b.status()['fake_bts']['commands']==[0],('sent back twice, or shown again',b.status()['fake_bts']))
            oracle('JOB posted puppet.cargo mulerelease 0' in lc and 'JOB posted puppet.cargo catcherat_end' not in lc and 'JOB not posted: puppet.cargo catcherat_end 101' in lc,
                   ('Cee ended a fight he does not show, or kept his MULEs',lc[-800:]))
        finally:
            for g in games:g.close()
            stop(srv)
            if before is None:os.environ.pop('XDG_STATE_HOME',None)
            else:os.environ['XDG_STATE_HOME']=before

def serverRound(library,world_):
    """The server's jobs (jobclient.h) through the real openstrand-server: Ann publishes a job file with her job token (publish),
    Ann and Bob fetch it by its id and run it as a convoy started together: each game reports the run (the convoy id as
    its team), its events and its result with the track; the referee's verdict comes back to the caption and the log,
    and the board lists the run. Then the owner sets job_actions=message: Cee's game, configured for boss, refuses a
    rain job (the server's policy over the config)."""
    global world;world=world_
    import http.client
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);port,relay=free_port(),free_port(socket.SOCK_DGRAM)
        key=root/'owner.key';owner=subprocess.check_output([world,'keygen','--out',str(key)],text=True).strip()
        srv=subprocess.Popen([world,'--port',str(port),'--prefix','group','--relay-port',str(relay),'--relay-key',KEY,'--data',str(root/'world.json'),'--owner',owner],
                             stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,env=dict(os.environ,XDG_STATE_HOME=str(root/'state-world')))
        wait_ready(srv)
        def call(method,path,body=None):
            c_=http.client.HTTPConnection('127.0.0.1',port,timeout=5)
            try:
                c_.request(method,'/group/coop/'+path,None if body is None else json.dumps(body),{'Content-Type':'application/json'})
                r=c_.getresponse();return r.status,json.loads(r.read())
            finally:c_.close()
        def signed(method,path,body):
            return json.loads(subprocess.check_output([world,'call','--key',str(key),'--port',str(port),'--prefix','group',method,path,json.dumps(body,separators=(',',':'))],text=True))
        games=[];before=os.environ.get('XDG_STATE_HOME')
        try:
            tokens={}
            for name,publish in (('ann',True),('bob',False),('cee',False)):
                status,got=call('POST','job-token',{'player':name,'publish':publish});oracle(status==200,('job token',name,status,got));tokens[name]=got['token']
            url='http://127.0.0.1:%d/group/auth/ds'%port
            for name,at,player in [('Ann',(0,0,5),1),('Bob',(2,0,5),2)]:
                os.environ['XDG_STATE_HOME']=str(root/('state-'+name))
                games.append(Game(folder,library,name,at,player,0,relay,{'virtual_pad':True,'jobs':True,'job_actions':'boss','online_server':url,'job_token':tokens[name.lower()]}))
            a,b=games
            oracle(run(games,6,lambda:'JOBS server policy' in a.log()),('the policy never read',a.log()[-600:]))
            put(a,'pass',job('Server run'));command(a,'publish pass')
            oracle(run(games,6,lambda:'JOB published ' in a.log()),('not published',a.log()[-800:]))
            ident=a.log().split('JOB published ')[1].split()[0]
            for g in games:command(g,f'fetch {ident} coop')
            oracle(run(games,6,lambda:all(jobs(g.status()).get('id')==ident and jobs(g.status())['state']=='ready' for g in games)),('not fetched',[jobs(g.status()) for g in games]))
            run(games,2.5);command(a,'go')
            oracle(run(games,10,lambda:all(jobs(g.status())['state']=='running' for g in games)),('never started together',[jobs(g.status()) for g in games]))
            oracle(run(games,4,lambda:all('JOB report: run start, convoy %d'%jobs(g.status())['team'] in g.log() for g in games)),('no run reported',a.log()[-600:]))
            walk([a,b],[[(0,0,5),(41,0,5),(61,0,5)],[(2,0,5),(20,0,5)]],8)
            oracle(run(games,8,lambda:all(jobs(g.status())['verdict'] for g in games)),('no verdict',[jobs(g.status()) for g in games],a.log()[-1200:]))
            sa,sb=jobs(a.status()),jobs(b.status())
            oracle(sa['state']=='finished' and 'place 1' in sa['verdict'] and 'like' in sa['verdict'],('Ann\'s verdict',sa))
            oracle('track-only' in sb['verdict'] or 'verified' in sb['verdict'],('Bob\'s verdict',sb))
            telop=c.create_string_buffer(512)
            def caption():a.lib.mod_test_telop(telop,512);return b'place 1' in telop.value
            oracle(run(games,3,caption),('the verdict in the caption',telop.value))   # the caption shows at most once a second
            command(a,'board');oracle(run(games,4,lambda:'JOB board 1: ' in a.log()),('no board',a.log()[-600:]))
            status,board=call('GET','job-board?id=%s&digest=%s'%(ident,sa['digest']))
            oracle(status==200 and board['board'] and board['board'][0]['mode']=='coop',('the server\'s board',board))
            # The owner's policy over Cee's config.
            signed('POST','owner/policy',{'set':['job_actions=message']})
            os.environ['XDG_STATE_HOME']=str(root/'state-Cee')
            cc=Game(folder,library,'Cee',(0,0,5),3,0,relay,{'virtual_pad':True,'jobs':True,'job_actions':'boss','online_server':url,'job_token':tokens['cee']});games.append(cc)
            oracle(run(games,6,lambda:'JOBS server policy: publish everyone, actions up to message' in cc.log()),('Cee never read the policy',cc.log()[-600:]))
            put(cc,'rain',job('Rain run'));command(cc,'load rain coop');run(games,1)
            oracle(not jobs(cc.status())['on'] and 'JOB not loaded: not on this server' in cc.log(),('the server\'s tier ignored',jobs(cc.status())))
        finally:
            for g in games:g.close()
            stop(srv)
            if before is None:os.environ.pop('XDG_STATE_HOME',None)
            else:os.environ['XDG_STATE_HOME']=before

def boardAndStory(library,world_):
    """The job board and story jobs (jobboard.h, jobs.h "Story jobs") through the real openstrand-server: Fay publishes a job;
    `puppet.job page open` shows the board, which asks the server for its list; the board's keys load the community job
    and ask its board; on the story list the first catcher's Boss Battle loads as a race, starts with `go`, posts
    `privateroom 1` and in the room (made-up flags) `replaycode 287`; the boss beaten and back, the job finishes. A
    standard order (the fake mission system's order 0x36330) cannot start until the save has it available, then its
    start request `order 222000` is posted and the order under way and completed finishes the job. An entry that is not
    verified is refused; a game without `jobs` has no board."""
    global world;world=world_
    import http.client
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);port,relay=free_port(),free_port(socket.SOCK_DGRAM)
        key=root/'owner.key';owner=subprocess.check_output([world,'keygen','--out',str(key)],text=True).strip()
        srv=subprocess.Popen([world,'--port',str(port),'--prefix','group','--relay-port',str(relay),'--relay-key',KEY,'--data',str(root/'world.json'),'--owner',owner],
                             stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,env=dict(os.environ,XDG_STATE_HOME=str(root/'state-world')))
        wait_ready(srv)
        def call(method,path,body=None):
            c_=http.client.HTTPConnection('127.0.0.1',port,timeout=5)
            try:
                c_.request(method,'/group/coop/'+path,None if body is None else json.dumps(body),{'Content-Type':'application/json'})
                r=c_.getresponse();return r.status,json.loads(r.read())
            finally:c_.close()
        games=[];before=os.environ.get('XDG_STATE_HOME')
        try:
            status,got=call('POST','job-token',{'player':'fay','publish':True});oracle(status==200,('job token',status,got))
            url='http://127.0.0.1:%d/group/auth/ds'%port
            os.environ['XDG_STATE_HOME']=str(root/'state-Fay')
            f=Game(folder,library,'Fay',(0,0,5),6,0,relay,{'virtual_pad':True,'jobs':True,'job_actions':'boss','online_server':url,'job_token':got['token']});games.append(f)
            f.lib.mod_test_set_job_flags.argtypes=[c.c_uint64,c.c_int]
            f.lib.mod_test_set_order.argtypes=[c.c_uint64,c.c_uint,c.c_uint,c.c_uint,c.c_int]
            board=lambda:f.status()['job_board']
            oracle(run(games,6,lambda:'JOBS server policy' in f.log()),('the policy never read',f.log()[-600:]))
            oracle(board()['on'] and board()['story']>=10 and not board()['shown'],('the board',board()))
            put(f,'pass',job('Board run',team_min=1));command(f,'publish pass')
            oracle(run(games,6,lambda:'JOB published ' in f.log()),('not published',f.log()[-800:]))
            ident=f.log().split('JOB published ')[1].split()[0]
            # The board: opened, the server's list on it, the community job loaded from its row, its board asked.
            command(f,'page open')
            oracle(run(games,6,lambda:board()['shown'] and board()['community']==1),('the board has no community jobs',board(),f.log()[-600:]))
            def key(name):command(f,'page key '+name);run(games,0.3)
            key('enter');key('enter')
            oracle(run(games,6,lambda:jobs(f.status()).get('id')==ident and jobs(f.status())['state'] in ('loaded','ready')),('not loaded from the board',board(),jobs(f.status())))
            key('down');key('down');key('enter')
            oracle(run(games,6,lambda:'JOB board: empty' in f.log() or 'JOB board 1:' in f.log()),('the board not asked',board(),f.log()[-600:]))
            key('back')
            # The story list: the first catcher as a race, started from the board.
            key('right');oracle(board()['source']=='story' and board()['selected']=='boss-octopus',('the story list',board()))
            key('enter');key('down');key('enter')
            oracle(run(games,4,lambda:jobs(f.status()).get('story',{}).get('entry')=='boss-octopus' and jobs(f.status())['state']=='ready'),('the story job not loaded',jobs(f.status()),f.log()[-600:]))
            key('down');key('enter')
            oracle(run(games,10,lambda:jobs(f.status())['state']=='suspended'),('the story job did not start',jobs(f.status()),f.log()[-800:]))
            key('back');key('back');oracle(not board()['shown'],('the board still shown',board()))
            s=jobs(f.status())
            oracle(any(p.endswith('privateroom 1') for p in s['posted']) and not any('replaycode' in p for p in s['posted']),('the room first',s['posted'],s['refused']))
            f.lib.mod_test_set_job_flags(1<<3,1);f.place((900,900,5))
            oracle(run(games,2,lambda:any(p.endswith('replaycode 287') for p in jobs(f.status())['posted'])),('no replay code in the room',jobs(f.status())))
            f.lib.mod_test_set_job_flags(1<<15,1);run(games,0.5)
            oracle(not jobs(f.status())['story']['done'],('done before the boss was beaten',jobs(f.status())))
            f.lib.mod_test_set_job_flags(1<<16,1);run(games,0.5)
            f.lib.mod_test_set_job_flags(1<<3,1);run(games,0.5);f.place((40,0,5));f.lib.mod_test_set_job_flags(0,1)
            oracle(run(games,4,lambda:jobs(f.status())['state']=='finished' and jobs(f.status())['story']['done']),('the story job not finished',jobs(f.status())))
            # Not verified: refused with why.
            command(f,'story boss-cliff2 race')
            oracle(run(games,3,lambda:'JOB not loaded: story entry boss-cliff2 is not verified' in f.log()),('an unverified entry loaded',f.log()[-600:]))
            # A standard order: refused while this save does not have it available, then started and completed.
            command(f,'story order-36330 race')
            oracle(run(games,4,lambda:jobs(f.status()).get('story',{}).get('entry')=='order-36330'),('the order job not loaded',jobs(f.status()),f.log()[-600:]))
            f.lib.mod_test_set_order(0x36330,414,2,4,0)   # already under way in this save
            oracle(run(games,3,lambda:'not available in this save' in jobs(f.status())['story']['order_ready']),('the order state not read',jobs(f.status())))
            command(f,'go');oracle(run(games,2,lambda:'JOB not started together: order 36330 is not available' in f.log()),('started an order under way',f.log()[-600:]))
            f.lib.mod_test_set_order(0x36330,414,2,1,0)
            oracle(run(games,3,lambda:jobs(f.status())['story']['order_ready']==''),('the order not available',jobs(f.status())))
            posted=lambda:any(p.endswith('order 222000') for p in jobs(f.status())['posted'])
            for _ in range(4):   # the relay answers one start together a player every 10 s
                command(f,'go')
                if run(games,4,posted):break
            oracle(posted(),('no start request',jobs(f.status()),f.log()[-600:]))
            f.lib.mod_test_set_order(0x36330,414,2,4,0)
            oracle(run(games,3,lambda:jobs(f.status())['story']['started']),('the order not under way',jobs(f.status())))
            f.lib.mod_test_set_order(0x36330,414,2,16,0)
            oracle(run(games,4,lambda:jobs(f.status())['state']=='finished'),('the order job not finished',jobs(f.status()),f.log()[-600:]))
            # Without jobs: no board, no page command.
            os.environ['XDG_STATE_HOME']=str(root/'state-Gus')
            gg=Game(folder,library,'Gus',(0,0,5),7,0,relay,{'virtual_pad':True});games.append(gg)
            run(games,1);oracle(not gg.status()['job_board']['on'],('a board without jobs',gg.status()['job_board']))
        finally:
            for g in games:g.close()
            stop(srv)
            if before is None:os.environ.pop('XDG_STATE_HOME',None)
            else:os.environ['XDG_STATE_HOME']=before

def hostileRace(library,world_):
    """Hostile mode (hostile.h) through the real openstrand-server with `hostile=on`: Ann and Bob (both `hostile`) load a hostile
    race and start it together; side by side 2 m apart out of the start zone Ann's shove lands on Bob once: his stamina
    drops from 100 to 60 (never below 20) and Ann is told; a second shove within the immunity changes nothing. Both
    captions show the places. Cee (no `hostile`) cannot load the job as a hostile race. The job is published with both
    actions (`pvp`): a battery drain inside the shove's immunity changes nothing; after it, Bob's battery drops from 1000
    to 600 and his stamina stays; both finish, and the server's board has each one's score (hits landed and taken)."""
    import http.client
    global world;world=world_
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);port,relay=free_port(),free_port(socket.SOCK_DGRAM)
        srv=subprocess.Popen([world,'--port',str(port),'--prefix','group','--relay-port',str(relay),'--relay-key',KEY,'--data',str(root/'world.json'),'--policy-set','hostile=on'],
                             stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,env=dict(os.environ,XDG_STATE_HOME=str(root/'state-world')))
        wait_ready(srv)
        games=[];before=os.environ.get('XDG_STATE_HOME')
        try:
            def call(method,path,body=None,token=''):
                connection=http.client.HTTPConnection('127.0.0.1',port,timeout=5)
                try:
                    connection.request(method,'/group/coop/'+path,json.dumps(body) if body is not None else None,{'Content-Type':'application/json','X-Coop-Job-Token':token})
                    reply=connection.getresponse();status=reply.status;value=json.loads(reply.read());oracle(status==200,(path,status,value));return value
                finally:connection.close()
            tokens={name:call('POST','job-token',{'player':name.lower(),'publish':True})['token'] for name in ('Ann','Bob')}
            doc=json.loads(job('Contact run',modes=('race','hostile'),team_min=1,restrictions=[]))
            doc['pvp']={'actions':['shove','battery'],'friendly_fire':False}
            pub=call('POST','job-publish',{'job':doc},tokens['Ann'])
            text=json.dumps(call('GET','job?id='+pub['id'])['job'])
            for name,at,player,extra in [('Ann',(0,0,5),1,{'hostile':True}),('Bob',(2,0,5),2,{'hostile':True}),('Cee',(1,2,5),3,{})]:
                os.environ['XDG_STATE_HOME']=str(root/('state-'+name))
                games.append(Game(folder,library,name,at,player,0,relay,{'virtual_pad':True,'notices':True,'jobs':True,'job_actions':'enemies',**({'online_server':'http://127.0.0.1:%d/group/auth/ds'%port,'job_token':tokens[name]} if name in tokens else {}),**extra}))
            a,b,cc=games
            b.lib.mod_test_set_gauges.argtypes=[c.c_float]*4;b.lib.mod_test_gauges.argtypes=[c.POINTER(c.c_float)]
            def stamina():
                four=(c.c_float*4)();b.lib.mod_test_gauges(four);return round(four[2],2)
            b.lib.mod_test_set_gauges(100,100,100,100)
            b.lib.mod_test_set_battery.argtypes=[c.c_float,c.c_float];b.lib.mod_test_battery.restype=c.c_float
            b.lib.mod_test_set_battery(1000,1000)
            for g in games:put(g,'shove',text)
            command(cc,'load shove hostile');command(a,'load shove hostile');command(b,'load shove hostile')
            oracle(run(games,10,lambda:all(jobs(g.status())['state']=='ready' for g in (a,b))),('not ready',[jobs(g.status()) for g in games]))
            oracle(not jobs(cc.status())['on'] and 'hostile mode is off here' in cc.log(),('Cee loaded a hostile race without hostile',jobs(cc.status())))
            run(games,2.5);command(a,'go')
            oracle(run(games,10,lambda:all(jobs(g.status())['state']=='running' for g in (a,b))),('never started together',[jobs(g.status()) for g in games]))
            sa,sb=jobs(a.status()),jobs(b.status())
            oracle(sa['mode']=='hostile' and sa['team']==sb['team']!=0,('one hostile convoy',sa,sb))
            walk([a,b],[[(0,0,5),(20,0,5)],[(2,0,5),(22,0,5)]],8)
            run(games,1)
            command(a,'shove')
            oracle(run(games,5,lambda:jobs(b.status())['hostile']['hits_landed']==1 and jobs(a.status())['hostile']['landed_out']==1),
                   ('the shove did not land',jobs(a.status()),jobs(b.status()),a.log()[-600:],b.log()[-600:]))
            oracle(stamina()==60,('Bob\'s stamina',stamina()))
            run(games,2);command(a,'shove')
            oracle(run(games,4,lambda:jobs(b.status())['hostile']['hits_refused']>=1),('the second shove not refused',jobs(b.status())))
            oracle(stamina()==60 and jobs(b.status())['hostile']['hits_landed']==1,('a shove within the immunity landed',stamina(),jobs(b.status())))
            oracle(jobs(a.status())['field']==2 and jobs(b.status())['field']==2,('the field',jobs(a.status()),jobs(b.status())))
            telop=c.create_string_buffer(512);b.lib.mod_test_telop(telop,512)
            oracle(b'Hostile race - place' in telop.value,('the caption',telop.value))
            # The battery action shares the shove's immunity; after expiry it changes only battery.
            command(a,'battery');run(games,1)
            oracle(b.lib.mod_test_battery()==1000,('battery bypassed shove immunity',b.lib.mod_test_battery()))
            run(games,10);command(a,'battery')
            oracle(run(games,5,lambda:jobs(a.status())['score']['hits_landed']==2),('battery not acknowledged',a.log()[-800:],b.log()[-800:]))
            oracle(b.lib.mod_test_battery()==600 and stamina()==60,('wrong battery effect',b.lib.mod_test_battery(),stamina()))
            oracle(jobs(b.status())['score']['hits_taken']==2,('taken score',jobs(b.status())))
            walk([a,b],[[(20,0,5),(60,0,5)],[(22,0,5),(60,0,5)]],8)
            oracle(run(games,8,lambda:all(jobs(g.status())['state']=='finished' and 'JOB verdict' in g.log() for g in (a,b))),('result missing',a.log()[-1000:],b.log()[-1000:]))
            rows=call('GET','job-board?id='+pub['id']+'&digest='+pub['digest'])['board']
            oracle(len(rows)==2,('board',rows))
            scores=sorted((row['score']['hits_landed'],row['score']['hits_taken']) for row in rows)   # the token's name is the same for both
            oracle(scores==[(0,2),(2,0)],('board scores',rows))
            oracle(all(row['score']['ms']==row['ms']>0 and row['score']['boss_share_bp'] is None for row in rows),('score clock and unknown boss',rows))
            oracle('JOB hostile score ' in a.log() and 'JOB hostile battery from Ann landed: battery 1000 -> 600' in b.log(),('score logs',a.log()[-700:],b.log()[-700:]))
        finally:
            for g in games:g.close()
            stop(srv)
            if before is None:os.environ.pop('XDG_STATE_HOME',None)
            else:os.environ['XDG_STATE_HOME']=before

def bossTraps(library,world_):
    """Titan and whale traps (bosstrap.h) on the fake world's arena (mod_test_arena_trap): Dee alone; the titan's arena
    loaded ahead of the trap, the fight at its place when c1 fires it, the boss's life at 0 beats it and the stage's end
    gives everything back in order (end, dropfar, dropkept, unload). Again with a Game Over in the fight: the titan's
    fight is ended in its Game Over before the load (left to the load, the game reads its removed child entities), nothing
    else is asked there nor in the load after it, and the rest is given back in the new world. Again with the failed result before the world changed (the Game Over flag gone with the same porter, then
    the load): nothing asked until the world after it settled. Again abandoned in the fight: given back. Then a convoy: Ann (host_fights) sets the trap off, Bob
    (join_fights) hears of it and makes nothing; Ann's fight is never offered, so Bob never joins it."""
    global world;world=world_
    trap=[{'id':'t3','when':{'checkpoint':'c1'},'do':[{'boss_trap':{'boss':'titan','at':[30,5,10]}}]}]
    stages=[{'id':'s1','objectives':[{'reach':['c1']}]},{'id':'s2','objectives':[{'defeat':'t3'}]},{'id':'s3','objectives':[{'reach':['c3']}]}]
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);port,relay=free_port(),free_port(socket.SOCK_DGRAM);srv=server(root,port,relay,('--fight-visitors','4'))
        games=[];before=os.environ.get('XDG_STATE_HOME')
        try:
            os.environ['XDG_STATE_HOME']=str(root/'state-Dee')
            d=Game(folder,library,'Dee',(0,0,5),4,0,relay,{'virtual_pad':True,'jobs':True,'job_actions':'boss','job_arena_bosses':True});games.append(d)
            d.lib.mod_test_set_job_flags.argtypes=[c.c_uint64,c.c_int];d.lib.mod_test_arena_trap.argtypes=[c.c_int,c.c_double]
            put(d,'bt',job('Titan run',extra_triggers=trap,modes=('race',),team_min=1,stages=stages))
            arena=lambda:d.status()['arena_trap'];fake=lambda:d.status()['fake_arena']
            def start():
                d.place((0,0,5));command(d,'load bt race')
                oracle(run(games,8,lambda:jobs(d.status())['state']=='ready' and arena()['phase']=='ready'),('the arena not loaded ahead of the trap',jobs(d.status()),arena(),fake()))
                oracle(fake()['kept'] and not fake()['borrowed'],('loaded, not fighting',fake()))
                command(d,'go');oracle(run(games,9,lambda:jobs(d.status())['state']=='running'),('not started',jobs(d.status())))
                walk([d],[[(0,0,5),(20,0,5)]],8)
                oracle(run(games,8,lambda:arena()['phase']=='fighting'),('no fight at the trap',arena(),fake(),jobs(d.status())))
                oracle(fake()['calls'][-1]=='spawn 30 10 5' and 'arena titan 30 10 5' in jobs(d.status())['posted'],('the fight not at the trap\'s place',fake(),jobs(d.status())['posted']))
            # Beaten by its life, then given back when its stage ends.
            start();oracle(fake()['calls']==['load','spawn 30 10 5'],('one load, one fight',fake()))
            run(games,1);d.lib.mod_test_arena_trap(3,0)
            oracle(run(games,4,lambda:jobs(d.status())['stage']==2),('the titan at 0 not beaten',jobs(d.status()),arena()))
            oracle(run(games,6,lambda:arena()['phase']=='idle'),('not given back',arena(),fake()))
            oracle(fake()['calls']==['load','spawn 30 10 5','end','dropfar','dropkept','unload'] and not fake()['requested'] and not fake()['kept'],('the release order',fake()))
            walk([d],[[(20,0,5),(61,0,5)]],8)
            oracle(run(games,3,lambda:jobs(d.status())['state']=='finished'),('not finished',jobs(d.status())))
            # A Game Over in the fight, then the load: nothing asked meanwhile; the old fight never ended.
            d.lib.mod_test_arena_trap(3,100);start();n=len(fake()['calls'])
            d.lib.mod_test_set_job_flags(1<<13,1)
            oracle(run(games,3,lambda:jobs(d.status())['state']=='failed'),('the Game Over did not fail the run',jobs(d.status())))
            oracle('the titan won' in jobs(d.status())['reason'],('the reason',jobs(d.status())))
            run(games,3);oracle(fake()['calls'][n:]==['end'] and not fake()['fight'],('the titan\'s fight not ended in its Game Over, or more asked there',fake()))
            oracle('ARENATRAP ended before the load (titan' in d.log(),('the end before the load not said',d.log()[-800:]))
            d.lib.mod_test_arena_trap(2,0);d.lib.mod_test_set_job_flags(0,1)
            oracle(run(games,12,lambda:arena()['phase']=='idle'),('not given back after the load',arena(),fake()))
            oracle(fake()['calls'][n:]==['end','dropfar','dropkept','unload'] and fake()['stale_ends']==0 and not fake()['requested'],('the old world\'s fight ended, or the rest kept',fake()))
            oracle('ARENATRAP another world' in d.log(),('the load not said',d.log()[-800:]))
            # The boss won before the world changed (live: the failed result, then a step in the Game Over): the flag goes
            # away with the same porter (the gap after the menu), then the load, then another world that must settle
            # (bosstrap.h SettleMs); nothing asked before it settled, the old fight never ended, "another world" said
            # before its release.
            start();n=len(fake()['calls']);mark=len(d.log());d.lib.mod_test_arena_trap(8,1)   # the driver's look lags the job's
            d.lib.mod_test_set_job_flags(1<<13,1)
            oracle(run(games,3,lambda:jobs(d.status())['state']=='failed'),('the Game Over did not fail the run',jobs(d.status())))
            d.lib.mod_test_set_job_flags(0,1)
            run(games,3);oracle(len(fake()['calls'])==n,('asked in the gap after the Game Over',fake()['calls'][n:]))
            d.lib.mod_test_arena_trap(8,0)
            d.lib.mod_test_arena_trap(1,0);run(games,2);oracle(len(fake()['calls'])==n,('asked in the load',fake()['calls'][n:]))
            d.lib.mod_test_arena_trap(2,0);d.lib.mod_test_arena_trap(1,1)
            run(games,2);oracle(len(fake()['calls'])==n,('asked before the world settled',fake()['calls'][n:]))
            oracle(run(games,12,lambda:arena()['phase']=='idle'),('not given back after the load',arena(),fake()))
            oracle(fake()['calls'][n:]==['dropfar','dropkept','unload'] and fake()['stale_ends']==0 and not fake()['requested'],('the old world\'s fight ended, or the rest kept',fake()))
            tail=d.log()[mark:]
            oracle('ARENATRAP the run ended in a Game Over' in tail and -1<tail.find('ARENATRAP another world')<tail.find('ARENATRAP titan dropfar: ok'),('the order of the lines',tail[-1200:]))
            # Abandoned in the fight.
            start();n=len(fake()['calls']);command(d,'abandon')
            oracle(run(games,6,lambda:arena()['phase']=='idle'),('not given back on abandon',arena(),fake()))
            oracle(fake()['calls'][n:]==['end','dropfar','dropkept','unload'],('abandoned: the release',fake()))
            command(d,'unload');run(games,1)
            # A convoy: Ann's titan is hers alone.
            text=job('Titan convoy',extra_triggers=trap,team_min=2,stages=stages)
            for name,at,player,extra in [('Ann',(0,0,5),1,{'host_fights':True,'join_fights':False}),('Bob',(2,0,5),2,{'join_fights':True,'host_fights':False})]:
                os.environ['XDG_STATE_HOME']=str(root/('state-'+name))
                g=Game(folder,library,name,at,player,0,relay,{'virtual_pad':True,'jobs':True,'job_actions':'boss','job_arena_bosses':True,**extra});games.append(g)
                g.lib.mod_test_set_area.argtypes=[c.c_uint];g.lib.mod_test_set_area(200);g.lib.mod_test_arena_trap.argtypes=[c.c_int,c.c_double]
                put(g,'tc',text);command(g,'load tc coop')
            a,b=games[1:]
            oracle(run(games,10,lambda:all(jobs(g.status())['state']=='ready' for g in (a,b))),('not ready',[jobs(g.status()) for g in (a,b)]))
            run(games,2.5);command(a,'go')
            oracle(run(games,10,lambda:all(jobs(g.status())['state']=='running' for g in (a,b))),('never started together',[jobs(g.status()) for g in (a,b)]))
            walk([a],[[(0,0,5),(20,0,5)]],8)
            oracle(run(games,4,lambda:a.status()['arena_trap']['phase']=='fighting'),('Ann\'s fight',a.status()['arena_trap']))
            oracle(run(games,6,lambda:'a titan fight is the member\'s own' in b.log()) and not any(x.startswith('spawn') for x in b.status()['fake_arena']['calls']),('Bob made a titan',b.log()[-600:],b.status()['fake_arena']))
            oracle(run(games,6,lambda:b.status()['arena_trap']['phase']=='idle' and not b.status()['fake_arena']['requested']),('Bob\'s preload not given back once the trap fired',b.status()['arena_trap'],b.status()['fake_arena']))
            a.lib.mod_test_bts_start(1)   # the fight's record in Ann's game, as the catcher manager holds it
            oracle(not run(games,8,lambda:b.status()['fights']['joined']),('Bob joined Ann\'s titan fight',b.status()['fights'],a.status()['fights']))
        finally:
            for g in games:g.close()
            stop(srv)
            if before is None:os.environ.pop('XDG_STATE_HOME',None)
            else:os.environ['XDG_STATE_HOME']=before

def twoBossTraps(library,world_):
    """A titan and a whale trap in one trigger (research/multiple-bosses.md): Dee alone; a driver per boss loads each
    arena ahead and makes each fight at its own place when c1 fires; each boss is beaten by its own fight's life (the
    titan at 0 does not finish the defeat while the whale fights); both are given back in order when the stage ends."""
    global world;world=world_
    trap=[{'id':'t3','when':{'checkpoint':'c1'},'do':[{'boss_trap':{'boss':'titan','at':[30,5,10]}},{'boss_trap':{'boss':'whale','at':[30,5,-10]}}]}]
    stages=[{'id':'s1','objectives':[{'reach':['c1']}]},{'id':'s2','objectives':[{'defeat':'t3'}]},{'id':'s3','objectives':[{'reach':['c3']}]}]
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);port,relay=free_port(),free_port(socket.SOCK_DGRAM);srv=server(root,port,relay,('--fight-visitors','4'))
        games=[];before=os.environ.get('XDG_STATE_HOME')
        try:
            os.environ['XDG_STATE_HOME']=str(root/'state-Dee')
            d=Game(folder,library,'Dee',(0,0,5),4,0,relay,{'virtual_pad':True,'jobs':True,'job_actions':'boss','job_arena_bosses':True});games.append(d)
            d.lib.mod_test_arena_trap_boss.argtypes=[c.c_int,c.c_int,c.c_double]
            put(d,'bt2',job('Two bosses',extra_triggers=trap,modes=('race',),team_min=1,stages=stages))
            traps=lambda:d.status()['arena_traps'];fakes=lambda:d.status()['fake_arenas']
            d.place((0,0,5));command(d,'load bt2 race')
            oracle(run(games,8,lambda:jobs(d.status())['state']=='ready'),('not ready',jobs(d.status())))
            command(d,'go');oracle(run(games,9,lambda:jobs(d.status())['state']=='running'),('not started',jobs(d.status())))
            walk([d],[[(0,0,5),(20,0,5)]],8)
            oracle(run(games,8,lambda:all(t['phase']=='fighting' for t in traps())),('not both fighting',traps(),fakes(),jobs(d.status())))
            oracle(fakes()[0]['calls'][-1]=='spawn 30 10 5' and fakes()[1]['calls'][-1]=='spawn 30 -10 5',('each fight at its own place',fakes()))
            d.lib.mod_test_arena_trap_boss(0,3,0);run(games,3)
            oracle('Titan beaten.' in d.log() and jobs(d.status())['stage']==1,('the titan not beaten alone, or the defeat done without the whale',jobs(d.status()),traps()))
            d.lib.mod_test_arena_trap_boss(1,3,0)
            oracle(run(games,4,lambda:jobs(d.status())['stage']==2),('the whale at 0 not beaten',jobs(d.status()),traps()))
            oracle(run(games,8,lambda:all(t['phase']=='idle' for t in traps())),('not given back',traps(),fakes()))
            for k,boss in enumerate(('titan','whale')):
                oracle(fakes()[k]['calls'][-4:]==['end','dropfar','dropkept','unload'] and not fakes()[k]['requested'],('the release order of the '+boss,fakes()[k]))
        finally:
            for g in games:g.close()
            stop(srv)
            if before is None:os.environ.pop('XDG_STATE_HOME',None)
            else:os.environ['XDG_STATE_HOME']=before

def teamMatch(library,world_):
    """Four players, two against two, a zone 30 m away: a mate's points count for both, two mates score once, one of the others stops
    them, the first side at 25 ends it for all four."""
    global world;world=world_
    doc=json.dumps({'format':4,'name':'Two sides','modes':['race'],'team':{'min':1,'max':8},'start':{'at':[0,5,0],'radius':10,'countdown':True},
        'areas':[{'id':'z1','circle':{'at':[30,5,0],'radius':8},'capture':True}],'stages':[{'id':'s1','objectives':[{'points':{'to':25,'seconds':300,'teams':2}}]}]})
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);port,relay=free_port(),free_port(socket.SOCK_DGRAM);srv=server(root,port,relay)
        games=[];before=os.environ.get('XDG_STATE_HOME')
        try:
            for i,name in enumerate(('Ann','Bob','Cee','Dee')):
                os.environ['XDG_STATE_HOME']=str(root/('state-'+name))
                games.append(Game(folder,library,name,(i,0,5),i+1,0,relay,{'virtual_pad':True,'notices':True,'jobs':True,'job_actions':'enemies'}))
            for g in games:put(g,'sides',doc);command(g,'load sides race')
            J=lambda g:jobs(g.status())
            oracle(run(games,10,lambda:all(J(g)['state']=='ready' for g in games)),('not ready',[J(g) for g in games]))
            run(games,2.5);command(games[0],'go')
            oracle(run(games,12,lambda:all(J(g)['state']=='running' and J(g).get('sides')==2 for g in games)),('not running',[J(g) for g in games]))
            run(games,1);of=[J(g)['side'] for g in games];oracle(sorted(of)==[0,0,1,1],('two and two',of))
            a,b=[g for g,s in zip(games,of) if s==of[0]];x,y=[g for g,s in zip(games,of) if s!=of[0]]
            home={g:(i,0,5) for i,g in enumerate(games)};spot={a:(30,0,5),b:(31,2,5),x:(29,2,5)}
            go=lambda who,out:walk(who,[[home[g],spot[g]] if out else [spot[g],home[g]] for g in who],5)
            go([a],True);oracle(run(games,12,lambda:J(a)['points_side']>=5),('nothing scored',J(a)))
            oracle(run(games,3,lambda:J(b)['points_side']>=5 and J(x)['points_rival']>=5 and J(y)['points_side']==0),('the side\'s points',[J(g) for g in games]))
            go([b],True);run(games,1.5);was=J(a)['points_side'];run(games,5);both=J(a)['points_side']-was
            oracle(3<=both<=7,('two mates score once',both))
            go([x],True);run(games,1.5);was=J(a)['points_side'];run(games,4);oracle(J(a)['points_side']-was<=1 and J(x)['points_side']==0,('not stopped',J(a),J(x)))
            go([x],False);oracle(run(games,40,lambda:all(J(g)['state']=='finished' for g in games)),('not finished',[J(g) for g in games]))
            oracle(J(b)['points_side']>=25 and J(y)['points_rival']>=25 and J(y)['points_side']==0,('the end',J(b),J(y)))
            run(games,6,lambda:all(any(' wins, ' in n for n in g.status()['notices_shown']) for g in games))   # said a moment after the end, once the others' last points are in
            told=[g.status()['notices_shown'] for g in games];print('team match:',of,both,[t[-1:] for t in told])
            oracle(all(any('Your side wins, ' in n for n in t)==(g in (a,b)) and (g in (a,b) or any((' wins, 2' in n and ' to 0.' in n) for n in t)) for g,t in zip(games,told)),('who won',told))
        finally:
            for g in games:g.close()
            stop(srv)
            if before is None:os.environ.pop('XDG_STATE_HOME',None)
            else:os.environ['XDG_STATE_HOME']=before

PROPERTIES=dict(teams=teamMatch,convoy=convoy,all=allConvoy,arena=arena,traps=convoyTraps,server=serverRound,story=boardAndStory,hostile=hostileRace,bosstraps=bossTraps,twoboss=twoBossTraps)
world=None
# Each mutant build, the property it must fail and the text its failure must carry.
MUTANTS={'fake-job-signals.so':('convoy','oracle'),'fake-arena-trap-offered.so':('bosstraps','joined Ann'),
         'fake-arena-lost.so':('bosstraps','asked in the gap'),'fake-job-visit-ungated.so':('traps','oracle'),
         'fake-job-visit-end-refused.so':('traps','oracle'),'fake-hostile-battery-stamina.so':('hostile','wrong battery effect')}
if __name__=='__main__':
    w=str(Path(sys.argv[1]).resolve())
    def killed(library):
        prop,text=MUTANTS[Path(library).name]
        r=subprocess.run([sys.executable,'-B',__file__,w,str(library),prop],capture_output=True,text=True,timeout=300)
        assert r.returncode==1 and text in r.stderr,('SURVIVED',Path(library).name,r.returncode,r.stderr[-800:])
        print('KILLED',Path(library).name)
    if len(sys.argv)==4 and sys.argv[3]=='hostile-mutant':killed(Path(sys.argv[2]).resolve())
    elif len(sys.argv)==4 and sys.argv[2]=='mutant':killed(ROOT/'build'/sys.argv[3])
    elif len(sys.argv)==4:
        PROPERTIES[sys.argv[3]](Path(sys.argv[2]).resolve(),w)
    elif len(sys.argv)==3:
        PROPERTIES[sys.argv[2]](ROOT/'build/fake.so',w);print('jobs world:',sys.argv[2],'ok')
    else:
        for name,check in PROPERTIES.items():check(ROOT/'build/fake.so',w);print('jobs world:',name,'ok')
        for library in MUTANTS:killed(ROOT/'build'/library)
        print('Jobs in the fake world through openstrand-server: a convoy started together merges its checkpoints and finishes; a member out by a rule is not waited for; the trap fallback posts its two lines; a convoy\'s traps reach every member and are cleaned up in each game; a titan trap loads its arena, fights, and is given back on every way out; a titan trap without job_arena_bosses and a job above the tier are refused; the job board loads a community job and story jobs (a Boss Battle replay, a standard order) run to their end')
