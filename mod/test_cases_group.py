"""The case ledger (case_ledger), in the fake world through the real server: two copies of the real mod (fake.so, each with a
log folder of its own) on the real openstrand-server's relay and its `/coop/cases`, with the notice tokens this test takes.
Ann and Bob stand a few metres apart; each game's cargo is the fake porter's (mod_test_cases). Properties:

  shared   a crate Ann sets down appears in Bob's game, once; Bob picks it up and Ann's copy goes (the ledger says porter Bob,
           the records of both games, the server's feed); nothing is made twice
  race     both pick up the same crate at once (neither near enough to reserve it): exactly one keeps it (the ledger's
           holder), the other's copy is removed
  veto     Ann stands at a crate she set down (her lease): Bob's copy cannot be picked up; Ann walks off (released) and
           Bob picks it up
  reload   Ann carries four cases of the ledger, her game loads (every slot handle changes): the answer to hello keeps each,
           none is made twice or reported gone, the ledger still has four cases of hers, Bob's game shows none of them

  story_take     Ann takes an order (three units) first and holds all three in the ledger; Bob takes the same order: his three fresh
           copies are removed, nothing is duplicated, the ledger still has three cases, all Ann's
  story_down     Ann sets a unit down: Bob's game shows it with the order's tag (mission, unit); Bob picks it up, Ann's copy goes
  story_deliver  Ann hands a unit in (her row turns delivered): the ledger says delivered by Ann; Bob's fresh copy is removed; the arrived
           copy appears in Bob's game only when he is at his destination, once, and is not a case of the ledger

  python3 test_cases_group.py WORLD                     the properties, then the mutant builds (CASES_WIRE_NO_DELETE,
                                                        CASES_WIRE_NO_VETO, CASES_WIRE_NO_ARRIVE)
  python3 test_cases_group.py WORLD LIBRARY PROPERTY    one property against another build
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
from test_handover_group import Server as HandServer

ROOT=Path(__file__).resolve().parent
CRATE,CRATE2,CRATE3=0x1111,0x2222,0x3333
ORDER=1000                       # a story order under way in both games (the static mission id)
UNIT=[0x401,0x402,0x403]         # the item of each of its units, one each so a record can be told by it
AREA=200   # every porter in the same map, as live (MAP area 200); the server's proximity needs the relay's area to match
def oracle(ok,what):
    if not ok:raise AssertionError('cases-group oracle: '+str(what))
def ledger(s):return s['group_cases']
def command(g,text):oracle(g.lib.mod_test_cases(text.encode())==1,('fake cargo command',g.name,text))
def have(g,hash,carried=None):
    return [r for r in ledger(g.status())['records'] if r['hash']==hash and (carried is None or r['carried']==carried)]
def units(server,token):
    """The order's units in the ledger, by unit number."""
    return {x['unit']:x for x in cases(server,token) if x['id'].startswith('u%d.'%ORDER)}
def cases(server,token,area=AREA):
    """The ledger as the server shows it to this account (a full read)."""
    status,body=server.call('GET','/coop/cases?since=0&area=%d&x=10&z=20&r=3000'%area,headers={'X-Coop-Token':token})
    oracle(status==200,('the ledger read',status,body));return body['cases']

class World:
    """Two games and the server, kept for one property."""
    def __init__(self,library,world,folder,extra=None):
        root=Path(folder);self.root=root;port,relay=free_port(),free_port(socket.SOCK_DGRAM)
        self.before=os.environ.get('XDG_STATE_HOME');self.states={};self.games=[];self.tokens={};self.server=None
        os.environ['XDG_STATE_HOME']=str(root/'state-world')
        (root/'server').mkdir();self.server=HandServer(world,root/'server',port,relay)
        for name,at,player in [('Ann',(10,20,30),1),('Bob',(12,20,30),2)]:
            self.server.sign_in(name)
            status,given=self.server.call('POST','/coop/notice-token',{'player':name,'relay_id':str(player)})   # the relay id: where the server finds his place
            oracle(status==200,given);token=given['token'];self.tokens[name]=token
            self.states[name]=root/('state-'+name);os.environ['XDG_STATE_HOME']=str(self.states[name])
            conf={'virtual_pad':True,'case_ledger':True,'strand_notices':True,'strand_token':token,
                  'online_server':'http://127.0.0.1:%d/%s/k/%s/auth/ds'%(port,strand.PREFIX,name.lower())}
            conf.update(extra or {})
            self.games.append(Game(folder,library,name,at,player,0,relay,conf))
        self.a,self.b=self.games
        for g in self.games:
            g.lib.mod_test_cases.argtypes=[c.c_char_p];g.lib.mod_test_cases.restype=c.c_int
            g.lib.mod_test_set_area.argtypes=[c.c_uint];g.lib.mod_test_set_area(AREA)
    def start(self):
        broadcast_oracle(run(self.games,15,lambda:all(others(g.status())['bodies']==1 for g in self.games)),('the games never saw each other',[others(g.status()) for g in self.games]))
        oracle(run(self.games,15,lambda:all(ledger(g.status())['on'] and ledger(g.status())['fed']>=1 for g in self.games)),('the ledger never read',[ledger(g.status()) for g in self.games]))
        run(self.games,3)   # the relay's place of each reaches the server
    def close(self):
        if sys.exc_info()[0] and os.environ.get('CASES_DEBUG'):   # a failing run: what the games said
            for g in self.games:print('----',g.name,'\n'+''.join(l for l in g.log().splitlines(True) if 'CASES' in l),file=sys.stderr)
        for g in self.games:g.close()
        if self.server:self.server.stop()
        if self.before is None:os.environ.pop('XDG_STATE_HOME',None)
        else:os.environ['XDG_STATE_HOME']=self.before
    def chains(self):
        text={}
        for name,state in self.states.items():
            files=logs(state,'game');oracle(len(files)==1,('one game log',name,files))
            text[name]=files[0].read_text(encoding='utf-8');verify_chain(files[0])
        return text
    def set_down(self,g,hash,other):
        """`g` carries a new crate and sets it down at his feet; it is on the ledger and in `other`'s game."""
        command(g,'add %d carried'%hash)
        oracle(run(self.games,10,lambda:ledger(g.status())['sent']>=1),('hello never sent',ledger(g.status())))
        run(self.games,2)
        command(g,'drop %d'%hash)
        oracle(run(self.games,20,lambda:any(r['case'] for r in have(g,hash,False)) and have(other,hash,False) and all(r['case'] for r in have(other,hash,False))),
               ('the crate never reached the other game',[ledger(x.status()) for x in self.games]))

def shared(library,world):
    with tempfile.TemporaryDirectory() as folder:
        w=World(library,world,folder)
        try:
            w.start();a,b=w.a,w.b
            command(a,'add %d carried'%CRATE)
            run(w.games,3)
            command(a,'drop %d'%CRATE)
            oracle(run(w.games,20,lambda:len(have(b,CRATE))==1 and have(b,CRATE)[0]['case']),('the crate never appeared in Bob\'s game',[ledger(g.status()) for g in w.games]))
            run(w.games,3)   # anything more that would be made
            oracle(len(have(a,CRATE))==1 and len(have(b,CRATE))==1,('one crate in each game, not two',ledger(a.status())['records'],ledger(b.status())['records']))
            oracle(ledger(b.status())['created']==1 and ledger(a.status())['created']==0,('Bob made it once, Ann made nothing',ledger(a.status()),ledger(b.status())))
            oracle(have(a,CRATE)[0]['case']==have(b,CRATE)[0]['case'],('the same case in both games',have(a,CRATE),have(b,CRATE)))
            ours=cases(w.server,w.tokens['Ann']);oracle(len(ours)==1 and ours[0]['where']=='ground' and ours[0]['hash']==CRATE,('one case on the ground in the ledger',ours))
            # Ann walks 7 m away (her lease on it is released), then Bob picks it up: the ledger says porter Bob, and Ann's copy goes.
            a.place((17,20,30));run(w.games,4)
            command(b,'pick %d'%CRATE)
            oracle(run(w.games,30,lambda:not have(a,CRATE) and have(b,CRATE,True)),('Ann\'s copy stayed or Bob\'s was lost',ledger(a.status()),ledger(b.status())))
            run(w.games,3)
            oracle(len(have(b,CRATE,True))==1 and not have(a,CRATE) and ledger(b.status())['added']==0,('Bob carries it, Ann has none',ledger(a.status())['records'],ledger(b.status())))
            ours=cases(w.server,w.tokens['Bob']);oracle(len(ours)==1 and ours[0]['where']=='porter' and ours[0]['holder']==ledger(b.status())['account'],('the ledger: porter Bob',ours,ledger(b.status())['account']))
            oracle(ledger(a.status())['deleted']>=1,('Ann\'s game deleted her copy',ledger(a.status())))
            text=w.chains()
        finally:w.close()
        oracle('CASES on:' in text['Ann'] and 'CASES hello answered' in text['Ann'] and 'CASES make ' in text['Ann'] and 'CASES create ' in text['Bob'] and 'CASES take ' in text['Bob'] and 'CASES delete record' in text['Ann'],('the log lines',text['Ann'][-1500:],text['Bob'][-1500:]))

def race(library,world):
    with tempfile.TemporaryDirectory() as folder:
        w=World(library,world,folder)
        try:
            w.start();a,b=w.a,w.b
            w.set_down(a,CRATE2,b)
            a.place((17,20,30));b.place((3,20,30));run(w.games,6)   # both 7 m from the crate: neither reserves it (no veto)
            # Both press at once (before either game ticks again).
            command(a,'pick %d'%CRATE2);command(b,'pick %d'%CRATE2)
            oracle(run(w.games,30,lambda:sum(len(have(g,CRATE2,True)) for g in w.games)>=1 and sum(len(have(g,CRATE2)) for g in w.games)==1),
                   ('never down to one copy',[ledger(g.status())['records'] for g in w.games]))
            run(w.games,5)
            copies=[(g.name,have(g,CRATE2)) for g in w.games]
            oracle(sum(len(x) for _,x in copies)==1 and sum(len(have(g,CRATE2,True)) for g in w.games)==1,('exactly one keeps it',copies))
            winner=[g for g in w.games if have(g,CRATE2,True)][0];loser=[g for g in w.games if g is not winner][0]
            ours=cases(w.server,w.tokens[winner.name]);oracle(len(ours)==1 and ours[0]['where']=='porter' and ours[0]['holder']==ledger(winner.status())['account'],('the ledger agrees with the one who kept it',ours,winner.name))
            oracle(ledger(loser.status())['deleted']>=1 and not have(loser,CRATE2),('the loser\'s copy was removed',ledger(loser.status())))
            text=w.chains()
        finally:w.close()
        oracle('CASES delete record' in text[loser.name],('the loser\'s log',text[loser.name][-1500:]))

def veto(library,world):
    with tempfile.TemporaryDirectory() as folder:
        w=World(library,world,folder)
        try:
            w.start();a,b=w.a,w.b
            b.place((19,20,30))   # 9 m from Ann's feet: too far to reserve, near enough to be vetoed
            w.set_down(a,CRATE3,b)
            oracle(run(w.games,15,lambda:any(x['lease']==ledger(a.status())['account'] for x in cases(w.server,w.tokens['Ann']))),('Ann never held the lease',cases(w.server,w.tokens['Ann'])))
            oracle(run(w.games,15,lambda:ledger(b.status())['vetoes']>=1),('Bob\'s copy was never vetoed',ledger(b.status())))
            oracle(w.b.lib.mod_test_cases(b'pick %d'%CRATE3)==0,('Bob picked up the crate Ann holds the lease on',ledger(b.status())['records']))
            # Ann walks off: her lease is released, Bob's veto lifted, and he picks it up.
            a.place((40,20,30))
            oracle(run(w.games,20,lambda:w.b.lib.mod_test_cases(b'pick %d'%CRATE3)==1),('the veto stayed after Ann left',ledger(b.status()),cases(w.server,w.tokens['Bob'])))
            oracle(run(w.games,30,lambda:any(x['where']=='porter' and x['holder']==ledger(b.status())['account'] for x in cases(w.server,w.tokens['Bob'])) and not have(a,CRATE3)),
                   ('the ledger never said porter Bob',cases(w.server,w.tokens['Bob']),ledger(a.status())['records']))
            text=w.chains()
        finally:w.close()
        oracle('CASES veto record' in text['Bob'],('Bob\'s log',text['Bob'][-1500:]))

HASHES=[0x301,0x302,0x303,0x304]
def reload(library,world):
    with tempfile.TemporaryDirectory() as folder:
        w=World(library,world,folder)
        try:
            w.start();a,b=w.a,w.b
            for h in HASHES:w.set_down(a,h,b)
            run(w.games,2)
            for h in HASHES:command(a,'pick %d'%h)
            oracle(run(w.games,30,lambda:all(have(a,h,True) for h in HASHES) and not any(have(b,h) for h in HASHES)),('Ann never carries the four',ledger(a.status())['records'],ledger(b.status())['records']))
            run(w.games,3)
            before=ledger(a.status());ours=cases(w.server,w.tokens['Ann'])
            oracle(len(ours)==4 and all(x['where']=='porter' and x['holder']==before['account'] for x in ours),('the ledger: four porter Ann',ours))
            ids={x['id'] for x in ours}
            # The game loads: every record has a new slot handle.
            command(a,'reload')
            oracle(run(w.games,20,lambda:ledger(a.status())['sent']>before['sent'] and ledger(a.status())['mapped']==4),('hello never kept the four',ledger(a.status())))
            run(w.games,5)
            after=ledger(a.status());ours=cases(w.server,w.tokens['Ann'])
            oracle(all(len(have(a,h,True))==1 for h in HASHES) and after['added']==0 and after['created']==before['created'],('no duplicate, nothing made or added',ledger(a.status())['records'],after))
            oracle(len(ours)==4 and {x['id'] for x in ours}==ids and all(x['where']=='porter' and x['holder']==before['account'] for x in ours),('the ledger still has the same four of Ann\'s',ours))
            oracle(not any(have(b,h) for h in HASHES) and ledger(b.status())['created']==ledger(b.status())['created'],('Bob shows none',ledger(b.status())['records']))
            text=w.chains()
        finally:w.close()
        oracle(text['Ann'].count('CASES hello answered')>=2 and 'CASES gone' not in text['Ann'],('two hellos, nothing gone',text['Ann'][-2000:]))

def story_take(library,world):
    with tempfile.TemporaryDirectory() as folder:
        w=World(library,world,folder)
        try:
            w.start();a,b=w.a,w.b
            for g in w.games:command(g,'order %d open'%ORDER)
            # Ann takes the order: the terminal puts all three units on her back, and she makes each.
            for i,h in enumerate(UNIT):command(a,'add %d carried %d %d'%(h,ORDER,i))
            oracle(run(w.games,30,lambda:len(units(w.server,w.tokens['Ann']))==3),('the three units never reached the ledger',ledger(a.status()),cases(w.server,w.tokens['Ann'])))
            run(w.games,3)
            mine=ledger(a.status())['account'];ours=units(w.server,w.tokens['Ann'])
            oracle(all(x['where']=='porter' and x['holder']==mine and x['mission']==ORDER and x['hash']==UNIT[i] and x['flags']==1 and x['type']==1 for i,x in sorted(ours.items())) and sorted(ours)==[0,1,2],('three units, Ann\'s, with the order\'s tag',ours))
            oracle(all(len(have(a,h,True))==1 and have(a,h,True)[0]['case']=='u%d.%d'%(ORDER,i) for i,h in enumerate(UNIT)),('Ann\'s records are the units, by mission and unit',ledger(a.status())['records']))
            # Bob takes it too: his three copies are removed, whatever the order they came in.
            for i,h in enumerate(UNIT):command(b,'add %d carried %d %d'%(h,ORDER,i))
            oracle(run(w.games,30,lambda:not any(have(b,h) for h in UNIT) and ledger(b.status())['deleted']>=3),('Bob kept a copy',ledger(b.status())['records'],ledger(b.status())))
            run(w.games,5)
            after=units(w.server,w.tokens['Bob'])
            oracle(sorted(after)==[0,1,2] and all(x['where']=='porter' and x['holder']==mine for x in after.values()),('the ledger changed hands or grew',after))
            oracle(all(len(have(a,h))==1 and len(have(a,h,True))==1 for h in UNIT) and not any(have(b,h) for h in UNIT) and ledger(b.status())['created']==0 and ledger(b.status())['added']==0,('duplicated',ledger(a.status())['records'],ledger(b.status())['records']))
            text=w.chains()
        finally:w.close()
        oracle('CASES make u%d.0'%ORDER in text['Ann'] and 'CASES delete record' in text['Bob'] and 'notice' in text['Bob'],('the log lines',text['Ann'][-1500:],text['Bob'][-1500:]))

def story_down(library,world):
    with tempfile.TemporaryDirectory() as folder:
        w=World(library,world,folder)
        try:
            w.start();a,b=w.a,w.b
            for g in w.games:command(g,'order %d open'%ORDER)
            command(a,'add %d carried %d 1'%(UNIT[1],ORDER))
            oracle(run(w.games,30,lambda:1 in units(w.server,w.tokens['Ann'])),('the unit never reached the ledger',ledger(a.status())))
            run(w.games,3)
            command(a,'drop %d'%UNIT[1])
            oracle(run(w.games,30,lambda:len(have(b,UNIT[1],False))==1 and have(b,UNIT[1])[0]['case']),('the unit never appeared in Bob\'s game',[ledger(g.status()) for g in w.games]))
            run(w.games,3)
            copy=have(b,UNIT[1])[0]
            oracle(copy['mission']==ORDER and copy['unit']==1 and copy['case']=='u%d.1'%ORDER and len(have(b,UNIT[1]))==1 and len(have(a,UNIT[1]))==1,('Bob\'s copy lacks the order\'s tag, or there are two',have(a,UNIT[1]),have(b,UNIT[1])))
            ours=units(w.server,w.tokens['Bob']);oracle(ours[1]['where']=='ground' and len(ours)==1,('one unit lying in the ledger',ours))
            # Ann walks off (her lease is released), Bob picks it up: it is Bob's, and Ann's copy goes.
            a.place((17,20,30));run(w.games,4)
            command(b,'pick %d'%UNIT[1])
            oracle(run(w.games,30,lambda:not have(a,UNIT[1]) and have(b,UNIT[1],True)),('Ann\'s copy stayed or Bob\'s was lost',ledger(a.status())['records'],ledger(b.status())['records']))
            run(w.games,3)
            ours=units(w.server,w.tokens['Bob'])
            oracle(len(ours)==1 and ours[1]['where']=='porter' and ours[1]['holder']==ledger(b.status())['account'] and len(have(b,UNIT[1],True))==1,('the ledger: porter Bob',ours))
            oracle(ledger(a.status())['deleted']>=1,('Ann\'s game deleted her copy',ledger(a.status())))
            text=w.chains()
        finally:w.close()
        oracle('CASES create u%d.1'%ORDER in text['Bob'] and '(unit of its order)' in text['Bob'] and 'CASES take u%d.1'%ORDER in text['Bob'],('Bob\'s log',text['Bob'][-1500:]))

def story_deliver(library,world):
    with tempfile.TemporaryDirectory() as folder:
        w=World(library,world,folder)
        try:
            w.start();a,b=w.a,w.b
            for g in w.games:command(g,'order %d open'%ORDER)
            command(b,'order %d dest 400 300 20'%ORDER)   # Bob's destination: far from where he stands (game axes)
            command(a,'add %d carried %d 2'%(UNIT[2],ORDER))
            oracle(run(w.games,30,lambda:2 in units(w.server,w.tokens['Ann'])),('the unit never reached the ledger',ledger(a.status())))
            run(w.games,3)
            # Ann hands it in: her row turns delivered (the game keeps her record at the terminal).
            command(a,'order %d deliver 2'%ORDER)
            oracle(run(w.games,30,lambda:units(w.server,w.tokens['Ann'])[2]['where']=='delivered'),('the ledger never said delivered',units(w.server,w.tokens['Ann']),ledger(a.status())))
            done=units(w.server,w.tokens['Ann'])[2]
            oracle(done['by']==ledger(a.status())['account'] and done['delivered']>0 and done['holder']=='',('delivered by Ann, and when',done))
            # Bob takes the order after that: his fresh copy goes; he is far from his destination, so no arrived copy.
            command(b,'add %d carried %d 2'%(UNIT[2],ORDER))
            oracle(run(w.games,30,lambda:not have(b,UNIT[2]) and ledger(b.status())['deleted']>=1),('Bob kept the delivered unit',ledger(b.status())['records'],ledger(b.status())))
            run(w.games,8)
            oracle(not have(b,UNIT[2]) and ledger(b.status())['arrived']==0 and ledger(a.status())['arrived']==0 and len(have(a,UNIT[2]))==1,('an arrived copy before the destination, or Ann\'s record handled',ledger(a.status()),ledger(b.status())))
            # He walks to his destination (wire axes): the arrived copy is made there, once, and is no case of the ledger.
            b.place((400,300,20))
            oracle(run(w.games,30,lambda:len(have(b,UNIT[2],False))==1),('no arrived copy at the destination',ledger(b.status())))
            run(w.games,8)
            copy=have(b,UNIT[2])[0]
            oracle(len(have(b,UNIT[2]))==1 and copy['case']=='' and copy['mission']==ORDER and copy['unit']==2 and abs(copy['at'][0]-400)<3 and abs(copy['at'][1]-300)<3 and ledger(b.status())['arrived']==1,('the arrived copy',have(b,UNIT[2]),ledger(b.status())))
            after=units(w.server,w.tokens['Bob']);oracle(len(after)==1 and after[2]['where']=='delivered' and after[2]['by']==done['by'] and ledger(a.status())['arrived']==0,('the ledger changed',after))
            text=w.chains()
        finally:w.close()
        oracle('CASES deliver u%d.2'%ORDER in text['Ann'] and 'CASES arrive u%d.2'%ORDER in text['Bob'] and 'CASES make' not in text['Bob'],('the log lines',text['Ann'][-1500:],text['Bob'][-1500:]))

PROPERTIES=dict(shared=shared,race=race,veto=veto,reload=reload,story_take=story_take,story_down=story_down,story_deliver=story_deliver)
MUTANTS={'fake-cases-no-delete.so':('shared','race','story_take'),   # the ones that need a Delete action carried out
         'fake-cases-no-veto.so':('veto',),
         'fake-cases-no-arrive.so':('story_deliver',)}               # the arrived copy never made
if __name__=='__main__':
    world=str(Path(sys.argv[1]).resolve())
    if len(sys.argv)==4:
        PROPERTIES[sys.argv[3]](Path(sys.argv[2]).resolve(),world)
    else:
        for name,check in PROPERTIES.items():check(ROOT/'build/fake.so',world);print('ok',name,flush=True)
        # The mutants: the game never deletes a record the core asked to delete; never vetoes one; never makes an arrived copy.
        for mutant,props in MUTANTS.items():
            for prop in props:
                r=subprocess.run([sys.executable,'-B',__file__,world,str(ROOT/'build'/mutant),prop],capture_output=True,text=True,timeout=300)
                assert r.returncode==1 and 'oracle' in r.stderr,('SURVIVED '+mutant,prop,r.returncode,r.stderr[-800:])
                print('KILLED',mutant,prop)
        print('Case ledger in group play (fake world through openstrand-server): a crate set down appears once in the other game, a pick-up removes the other copy, two pick-ups leave one, another porter\'s lease vetoes the pick-up, a load keeps the carried cases without duplicates, an order\'s units are one case each for the group: the first taker holds them, a set-down unit appears with its tag, a delivered one is removed and arrives at the other\'s destination')
