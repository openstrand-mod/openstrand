"""The case ledger (case_ledger), in the fake world through the real server: two copies of the real mod (fake.so, each with a
log folder of its own) on the real openstrand-server's relay and its `/coop/cases`, with the notice tokens this test takes.
Ann and Bob stand a few metres apart; each game's cargo is the fake porter's (mod_test_cases). Properties:

  shared   a crate Ann sets down appears in Bob's game, once; Bob picks it up and Ann's copy goes (the ledger says porter Bob,
           the records of both games, the server's feed); nothing is made twice
  race     both pick up the same crate at once (neither near enough to reserve it): exactly one keeps it (the ledger's
           holder), the other's copy is removed
  near     Ann stands at a crate she set down and Bob walks up beside her: nobody reserves it by standing there (no lease, no
           veto), Bob picks it up at once, Ann's copy goes and the ledger says porter Bob
  reload   Ann carries four cases of the ledger, her game loads (every slot handle changes): the answer to hello keeps each,
           none is made twice or reported gone, the ledger still has four cases of hers, Bob's game shows none of them
  life     Ann's carried case loses condition; after she sets it down, Bob's copy has the ledger's condition
  ground_life  a case on the ground only wears: Ann (at it) loses condition on her copy, the ledger and Bob's copy follow it down;
           a rise in Bob's game is lowered back to the ledger's value (written once) and never reported up
  amount   a material case Ann sets down appears with amount 25 in Bob's game; a new carried record gets its amount too
  move     Bob's copy of a crate lying on the ground is pushed 3 m in his game: the ledger's place wins, his copy is put back
  give     (group_handover too) Ann carries a ledger case; H hands it to Bob 2 m away: Bob carries it, Ann's copy goes, the
           ledger says porter Bob, the old hand-over was not used. With Bob 40 m away H hands nothing over (Ann keeps it), and a
           give the server is asked for from 40 m is refused (403) and leaves the case with Ann
  lose     a carried case the game used up is gone in the ledger; one the game freed while its porter was down is lost, and
           the other game shows neither
  lose_voidout  no vital signs change: a carried case freed within a minute of a crater of Ann's own voidout at her place is lost, once
           (log line "lost in a voidout"); freed with only another player's crater (queued by the mod) at her place, or a far crater of
           her own, it is gone
  poke     a 200 answer to Ann's make, then to her take: her game sends the CasesChanged signal over the relay, Bob's game hears
           it and his courier reads the feed at once (counted apart from its own paced reads); she hears no poke of her own
  story_take     Ann takes an order (three units) first and holds all three in the ledger; Bob takes the same order: his three fresh
           copies are removed, nothing is duplicated, the ledger still has three cases, all Ann's
  story_down     Ann sets a unit down: Bob's game shows it with the order's tag (mission, unit); Bob picks it up, Ann's copy goes
  default_on     no case_ledger key: the ledger runs in group play; a retired group_cargo key is ignored; "case_ledger":false is the kill switch
  story_deliver  Ann hands a unit in (her row turns delivered): the ledger says delivered by Ann; Bob's fresh copy is removed; the arrived
           copy appears in Bob's game only when he is at his destination, once, and is not a case of the ledger

  world_take     generated lost cargo (the game's generator 111 makes the same item, the same round, in both games; generator 222 another):
           Ann takes it, Bob's copy of it goes and the ledger has g111.<round> with Ann; the untouched item of generator 222 is in both games
           and never reaches the ledger; the generator making 111's item again in Bob's game (the same round) is deleted again; Ann sets it
           down and Bob picks it up there; after the game's node lets go of Ann's record (unlink) it still works
  world_race     both porters take the generated item at once: exactly one keeps it
  world_off      "share_world_cargo":false: Ann takes it and Bob keeps his copy; nothing reaches the ledger
  map_take       two locator copies: first take, immediate stream/load veto, cached set, GUID tag, hand-off, delivery retirement
  map_off        map cargo stays per game with share_world_cargo false

  python3 test_cases_group.py WORLD                     the properties, then the mutant builds (CASES_WIRE_NO_DELETE,
                                                        CASELEDGER_RESERVE_NEAR, CASES_WIRE_NO_LIFE, CASES_WIRE_NO_AMOUNT,
                                                        CASES_WIRE_NO_GIVE, CASES_WIRE_NO_LOSE,
                                                        CASES_WIRE_NO_MOVE, CASES_WIRE_NO_ARRIVE, CASES_POKE_IGNORED,
                                                        CASES_POKE_NOT_SENT)
  python3 test_cases_group.py WORLD LIBRARY PROPERTY    one property against another build
  python3 test_cases_group.py WORLD --part PART         one part (PARTS below: some properties and mutant runs, side by side)
"""
import ctypes as c
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile

from mutants import parallel
from fakeworld import broadcast_oracle, free_port, Game, logs, oracle_for, others, PREFIX, press, run, Server, verify_chain
ROOT=Path(__file__).resolve().parent
CRATE,CRATE2,CRATE3=0x1111,0x2222,0x3333
ORDER=1000                       # a story order under way in both games (the static mission id)
UNIT=[0x401,0x402,0x403]         # the item of each of its units, one each so a record can be told by it
AREA=200   # every porter in the same map, as live (MAP area 200); the server's proximity needs the relay's area to match
oracle=oracle_for('cases-group')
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
        (root/'server').mkdir();self.server=Server(world,root/'server',port,relay=relay)
        for name,at,player in [('Ann',(10,20,30),1),('Bob',(12,20,30),2)]:
            self.server.sign_in(name)
            status,given=self.server.call('POST','/coop/notice-token',{'player':name,'relay_id':str(player)})   # the relay id: where the server finds his place
            oracle(status==200,given);token=given['token'];self.tokens[name]=token
            self.states[name]=root/('state-'+name);os.environ['XDG_STATE_HOME']=str(self.states[name])
            conf={'virtual_pad':True,'strand_notices':True,'strand_token':token,
                  'online_server':'http://127.0.0.1:%d/%s/k/%s/auth/ds'%(port,PREFIX,name.lower())}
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
    def set_down(self,g,hash,other,amount=None):
        """`g` carries a new crate and sets it down at their feet; it is on the ledger and in `other`'s game."""
        command(g,'add %d carried'%hash)
        command(g,'life %d 1 1'%hash)
        if amount is not None:command(g,'amount %d %g'%(hash,amount))
        oracle(run(self.games,10,lambda:ledger(g.status())['sent']>=1),('hello never sent',ledger(g.status())))
        run(self.games,2)
        command(g,'drop %d'%hash)
        oracle(run(self.games,20,lambda:any(r['case'] for r in have(g,hash,False)) and have(other,hash,False) and all(r['case'] for r in have(other,hash,False))),
               ('the crate never reached the other game',[ledger(x.status()) for x in self.games]))

def default_on(library,world):
    """No case_ledger key: group play has the ledger. group_cargo (retired in 0.3.5; an older launcher writes it) is accepted and does nothing; a game
    that says "case_ledger":false has no ledger and shares no crate (the kill switch)."""
    with tempfile.TemporaryDirectory() as folder:
        w=World(library,world,folder,extra={'group_cargo':True})
        try:
            w.start();a,b=w.a,w.b
            command(a,'add %d carried'%CRATE);run(w.games,3);command(a,'drop %d'%CRATE)
            oracle(run(w.games,20,lambda:len(have(b,CRATE))==1 and have(b,CRATE)[0]['case']),('the crate never reached Bob with the ledger on by default',[ledger(g.status()) for g in w.games]))
            text=w.chains()
        finally:w.close()
        oracle('CASES on:' in text['Ann'],('the log lines',text['Ann'][-1500:]))
    with tempfile.TemporaryDirectory() as folder:
        w=World(library,world,folder,extra={'case_ledger':False})
        try:
            broadcast_oracle(run(w.games,15,lambda:all(others(g.status())['bodies']==1 for g in w.games)),('the games never saw each other',[others(g.status()) for g in w.games]))
            a,b=w.a,w.b
            command(a,'add %d carried'%CRATE);run(w.games,3);command(a,'drop %d'%CRATE);run(w.games,8)
            oracle(not any(ledger(g.status())['on'] for g in w.games) and not have(b,CRATE),('the kill switch left the ledger on',[ledger(g.status()) for g in w.games]))
            oracle(not cases(w.server,w.tokens['Ann']),('a case reached the ledger with it off',cases(w.server,w.tokens['Ann'])))
        finally:w.close()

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

def near(library,world):
    """Standing at a crate keeps nothing: Ann sets one down and stays at it, Bob walks up beside her and picks it up at once
    (no lease was taken, so his copy was never vetoed); Ann's copy goes and the ledger says porter Bob."""
    with tempfile.TemporaryDirectory() as folder:
        w=World(library,world,folder)
        try:
            w.start();a,b=w.a,w.b
            b.place((19,20,30))
            w.set_down(a,CRATE3,b)
            run(w.games,6)
            oracle(not any(x['lease'] for x in cases(w.server,w.tokens['Ann'])),('a lease was taken by standing at the crate',cases(w.server,w.tokens['Ann'])))
            b.place((11,20,30))   # beside Ann, at the crate
            run(w.games,3)
            oracle(ledger(b.status())['vetoes']==0,('Bob\'s copy was vetoed',ledger(b.status())))
            oracle(run(w.games,5,lambda:w.b.lib.mod_test_cases(b'pick %d'%CRATE3)==1),('Bob could not pick up the crate Ann stands at',ledger(b.status()),cases(w.server,w.tokens['Bob'])))
            oracle(run(w.games,30,lambda:any(x['where']=='porter' and x['holder']==ledger(b.status())['account'] for x in cases(w.server,w.tokens['Bob'])) and not have(a,CRATE3)),
                   ('the ledger never said porter Bob',cases(w.server,w.tokens['Bob']),ledger(a.status())['records']))
            text=w.chains()
        finally:w.close()
        oracle('CASES veto record' not in text['Bob'],('Bob\'s log',text['Bob'][-1500:]))

def poke(library,world):
    """The poke: when the server answers 200 to one of Ann's requests (her make, then her take) her game sends CasesChanged
    over the relay; Bob's game hears it and his courier reads the feed at once (a read it counts as begun by the poke), not at
    the feed's 3 s pace. Two events: the make, then the take."""
    with tempfile.TemporaryDirectory() as folder:
        w=World(library,world,folder)
        try:
            w.start();a,b=w.a,w.b
            def poked(what,act):
                heard=ledger(b.status())['pokes_heard'];reads=ledger(b.status())['poked_reads'];sent=ledger(a.status())['pokes_sent']
                act()
                oracle(run(w.games,15,lambda:ledger(b.status())['pokes_heard']>heard),(what+': Bob heard no poke',ledger(a.status()),ledger(b.status())))
                oracle(ledger(a.status())['pokes_sent']>sent,(what+': Ann sent no poke',ledger(a.status())))
                oracle(run(w.games,.6,lambda:ledger(b.status())['poked_reads']>reads),(what+': Bob\'s courier did not read at once',ledger(b.status())))
            command(a,'add %d carried'%CRATE)
            oracle(run(w.games,10,lambda:ledger(a.status())['sent']>=1),('hello never sent',ledger(a.status())))
            run(w.games,2)
            poked('make',lambda:command(a,'drop %d'%CRATE))
            oracle(run(w.games,3,lambda:have(b,CRATE) and have(b,CRATE)[0]['case']),('the crate never reached Bob',ledger(b.status())))
            run(w.games,3)
            poked('take',lambda:command(a,'pick %d'%CRATE))
            oracle(ledger(a.status())['pokes_heard']==0,('Ann heard her own poke',ledger(a.status())))
            text=w.chains()
        finally:w.close()
        oracle('CASES poke sent' in text['Ann'],('Ann\'s log',text['Ann'][-1500:]))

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

def life(library,world):
    with tempfile.TemporaryDirectory() as folder:
        w=World(library,world,folder)
        try:
            w.start();a,b=w.a,w.b
            w.set_down(a,CRATE,b)
            command(a,'pick %d'%CRATE)
            oracle(run(w.games,20,lambda:not have(b,CRATE) and any(x['where']=='porter' for x in cases(w.server,w.tokens['Ann']))),
                   ('Ann never became the holder',cases(w.server,w.tokens['Ann'])))
            before=ledger(a.status())['setlife']
            command(a,'life %d 0.75 0.5'%CRATE)
            oracle(run(w.games,20,lambda:any(x['life']==[0.75,0.5] for x in cases(w.server,w.tokens['Ann']))),
                   ('the holder never reported condition',cases(w.server,w.tokens['Ann'])))
            run(w.games,6)
            oracle(have(a,CRATE,True)[0]['life']==[0.75,0.5] and ledger(a.status())['setlife']==before,
                   ('the ledger fought the holder\'s game',ledger(a.status())))
            command(a,'drop %d'%CRATE)
            oracle(run(w.games,25,lambda:have(b,CRATE,False) and have(b,CRATE,False)[0]['life']==[0.75,0.5]),
                   ('Bob\'s copy never got the ledger condition',ledger(b.status())))
            oracle(cases(w.server,w.tokens['Ann'])[0]['life']==[0.75,0.5],('the ledger lost condition',cases(w.server,w.tokens['Ann'])))
            text=w.chains()
        finally:w.close()
        oracle('CASES life ' in text['Ann'] and 'CASES setlife ' in text['Bob'],('condition log lines',text))

def ground_life(library,world):
    with tempfile.TemporaryDirectory() as folder:
        w=World(library,world,folder)
        try:
            w.start();a,b=w.a,w.b
            w.set_down(a,CRATE,b)
            command(a,'life %d 0.5 1'%CRATE)
            oracle(run(w.games,25,lambda:cases(w.server,w.tokens['Ann'])[0]['life']==[0.5,1] and have(b,CRATE,False) and have(b,CRATE,False)[0]['life']==[0.5,1]),
                   ('the wear on the ground never reached the ledger and Bob\'s copy',cases(w.server,w.tokens['Ann']),ledger(b.status())))
            run(w.games,12)
            oracle(have(a,CRATE,False)[0]['life']==[0.5,1],('the ledger raised Ann\'s worn copy',have(a,CRATE),ledger(a.status())))
            written=ledger(b.status())['setlife']
            command(b,'life %d 0.9 1'%CRATE)
            oracle(run(w.games,25,lambda:have(b,CRATE,False)[0]['life']==[0.5,1]),('Bob\'s higher copy was not lowered',have(b,CRATE),ledger(b.status())))
            run(w.games,12)
            now=ledger(b.status())['setlife']
            oracle(now==written+1,('the lowering was not written exactly once',written,now))
            oracle(cases(w.server,w.tokens['Ann'])[0]['life']==[0.5,1],('a rise reached the ledger',cases(w.server,w.tokens['Ann'])))
            text=w.chains()
        finally:w.close()
        oracle('CASES life ' in text['Ann'] and 'CASES setlife ' in text['Bob'],('condition log lines',text))

def amount(library,world):
    with tempfile.TemporaryDirectory() as folder:
        w=World(library,world,folder)
        try:
            w.start();a,b=w.a,w.b
            w.set_down(a,CRATE,b,amount=25)
            oracle(run(w.games,15,lambda:have(b,CRATE,False)[0]['amount']==25),('Bob\'s material amount',ledger(b.status())))
            run(w.games,3)
            oracle(have(a,CRATE)[0]['amount']==25 and cases(w.server,w.tokens['Ann'])[0]['amount']==25,
                   ('material amount lost in transit',ledger(a.status()),cases(w.server,w.tokens['Ann'])))
            oracle(ledger(b.status())['setamount']==1 and ledger(a.status())['setamount']==0,
                   ('amount written once to the made record',ledger(a.status()),ledger(b.status())))
            # An explicit ledger creation on the holder exercises AddToPorter and its delayed record match too.
            status,body=w.server.call('POST','/coop/cases',{'op':'make','ref':'amount-carried','hash':CRATE2,'item':0,
                'life':[0,0],'amount':25,'where':'porter','x':10,'y':20,'z':30,'area':AREA},headers={'X-Coop-Token':w.tokens['Ann']})
            oracle(status==200,('make carried material',status,body))
            oracle(run(w.games,20,lambda:have(a,CRATE2,True) and have(a,CRATE2,True)[0]['amount']==25),
                   ('the added record never got its amount',ledger(a.status())))
            run(w.games,6)
            oracle(ledger(a.status())['setamount']==1 and have(a,CRATE2,True)[0]['amount']==25 and
                   any(x['id']==body['case']['id'] and x['amount']==25 for x in cases(w.server,w.tokens['Ann'])),
                   ('the new record reported its default over the ledger amount',ledger(a.status()),cases(w.server,w.tokens['Ann'])))
            text=w.chains()
        finally:w.close()
        oracle('CASES setamount ' in text['Bob'] and 'CASES setamount ' in text['Ann'],('amount log lines',text))

def move(library,world):
    with tempfile.TemporaryDirectory() as folder:
        w=World(library,world,folder)
        try:
            w.start();a,b=w.a,w.b
            w.set_down(a,CRATE,b)
            a.place((17,20,30));run(w.games,4)   # nobody near it: no lease
            place=have(b,CRATE)[0]['at']
            command(b,'nudge %d 3 0 0'%CRATE)
            oracle(have(b,CRATE)[0]['at'][0]>place[0]+2.5,('the push',have(b,CRATE)))
            oracle(run(w.games,20,lambda:abs(have(b,CRATE)[0]['at'][0]-place[0])<0.5 and ledger(b.status())['moves']>=1),('the copy was never put back',have(b,CRATE),ledger(b.status())))
            run(w.games,4)
            ours=cases(w.server,w.tokens['Ann']);oracle(len(ours)==1 and ours[0]['where']=='ground',('still one case on the ground',ours))
            oracle(len(have(a,CRATE))==1 and len(have(b,CRATE))==1,('one copy each',ledger(a.status())['records'],ledger(b.status())['records']))
            text=w.chains()
        finally:w.close()
        oracle('CASES move ' in text['Bob'],('Bob\'s log',text['Bob'][-1500:]))

def carry(w,g,other,hash):
    """`g` sets a new case down and picks it up again: the ledger says porter `g`, and `other` has no copy."""
    w.set_down(g,hash,other);run(w.games,2)
    command(g,'pick %d'%hash)
    oracle(run(w.games,30,lambda:have(g,hash,True) and not have(other,hash) and any(x['where']=='porter' and x['hash']==hash for x in cases(w.server,w.tokens[g.name]))),
           ('the case never became his',hash,[ledger(x.status())['records'] for x in w.games],cases(w.server,w.tokens[g.name])))
def entry(w,g,hash):
    found=[x for x in cases(w.server,w.tokens[g.name]) if x['hash']==hash];oracle(len(found)==1,('one case of that item',hash,found));return found[0]

def give(library,world):
    with tempfile.TemporaryDirectory() as folder:
        w=World(library,world,folder,extra={'group_handover':True})
        try:
            w.start();a,b=w.a,w.b
            oracle(run(w.games,10,lambda:all(s.status()['group_handover']['on'] for s in w.games)),('hand-over on',[g.status()['group_handover'] for g in w.games]))
            carry(w,a,b,CRATE);carry(w,a,b,CRATE2)
            # H: Bob is 2 m away. One of them goes to him.
            press(a,'key H 250\nwait 250\n')
            oracle(run(w.games,30,lambda:sum(len(have(g,x,True)) for g in (b,) for x in (CRATE,CRATE2))==1 and sum(len(have(a,x)) for x in (CRATE,CRATE2))==1),
                   ('the case never went to Bob',[ledger(g.status())['records'] for g in w.games],cases(w.server,w.tokens['Ann'])))
            run(w.games,4)   # anything more that would happen
            given=[x for x in (CRATE,CRATE2) if have(b,x,True)][0];kept=CRATE2 if given==CRATE else CRATE
            oracle(len(have(b,given,True))==1 and not have(a,given) and len(have(a,kept,True))==1 and not have(b,kept),('Bob carries the one, Ann the other',[ledger(g.status())['records'] for g in w.games]))
            oracle(entry(w,a,given)['where']=='porter' and entry(w,a,given)['holder']==ledger(b.status())['account'] and entry(w,a,kept)['holder']==ledger(a.status())['account'],('the ledger: porter Bob and porter Ann',cases(w.server,w.tokens['Ann'])))
            oracle(ledger(b.status())['added']==1 and ledger(a.status())['deleted']>=1 and ledger(a.status())['created']==0,('Bob made it in his load, Ann deleted hers',ledger(a.status()),ledger(b.status())))
            hand_a=a.status()['group_handover'];oracle(hand_a['offered']==0 and hand_a['handed']==0 and b.status()['group_handover']['received']==0,('the old hand-over was not used',hand_a))
            oracle('You handed your cargo to Bob.' in a.status()['notices_shown'],('Ann was told',a.status()['notices_shown']))
            # Bob 40 m away: H hands nothing over, and the server refuses a give from there.
            b.place((50,20,30));run(w.games,6)
            press(a,'key H 250\nwait 250\n')
            oracle(run(w.games,15,lambda:'Nobody is near enough to hand cargo to.' in a.status()['notices_shown']),('Ann never told nobody is near',a.status()['notices_shown']))
            account=ledger(a.status())['account'];mine=entry(w,a,kept)
            status,body=w.server.call('POST','/coop/cases',{'op':'give','id':mine['id'],'from':{'where':'porter','holder':account},'dest':'porter','to_relay':'%016x'%2},headers={'X-Coop-Token':w.tokens['Ann']})
            oracle(status==403 and body.get('code')=='far',('a give from 40 m must be refused',status,body))
            run(w.games,4)
            oracle(len(have(a,kept,True))==1 and not have(b,kept) and entry(w,a,kept)['holder']==account,('Ann keeps it',[ledger(g.status())['records'] for g in w.games],entry(w,a,kept)))
            text=w.chains()
        finally:w.close()
        oracle('CASES give ' in text['Ann'] and 'CASES give '+mine['id']+' -> status 403' not in text['Ann'] and 'CASES add ' in text['Bob'],('the log lines',text['Ann'][-1500:],text['Bob'][-1500:]))

def lose(library,world):
    with tempfile.TemporaryDirectory() as folder:
        w=World(library,world,folder)
        try:
            w.start();a,b=w.a,w.b
            carry(w,a,b,CRATE);carry(w,a,b,CRATE2)
            # Used up (a build's materials): gone.
            command(a,'vanish %d'%CRATE)
            oracle(run(w.games,20,lambda:entry(w,a,CRATE)['where']=='gone'),('the used case is not gone',cases(w.server,w.tokens['Ann'])))
            # Her porter goes down and the game frees the case (made it lost cargo): lost, where she was.
            a.lib.mod_test_set_vitals(1,0);run(w.games,3)
            command(a,'vanish %d'%CRATE2)
            oracle(run(w.games,20,lambda:entry(w,a,CRATE2)['where']=='lost'),('the lost case is not lost',cases(w.server,w.tokens['Ann'])))
            run(w.games,4)
            oracle(not have(a,CRATE) and not have(a,CRATE2) and not have(b,CRATE) and not have(b,CRATE2),('no game shows either',[ledger(g.status())['records'] for g in w.games]))
            oracle(ledger(a.status())['created']==0 and ledger(b.status())['created']==ledger(b.status())['created'] and ledger(b.status())['added']==0,('nothing was made again',ledger(a.status()),ledger(b.status())))
            lost=entry(w,a,CRATE2);oracle((abs(lost['x']-a.core()[0])<1 and abs(lost['y']-a.core()[1])<1 and abs(lost['z']-a.core()[2])<1),('lost where she stood',lost,a.core()))
            text=w.chains()
        finally:w.close()
        oracle('CASES gone ' in text['Ann'] and 'CASES lose ' in text['Ann'] and 'made lost cargo' in text['Ann'],('the log lines',text['Ann'][-1500:]))

def lose_voidout(library,world):
    with tempfile.TemporaryDirectory() as folder:
        w=World(library,world,folder)
        try:
            w.start();a,b=w.a,w.b
            for h in (CRATE,CRATE2,CRATE3):carry(w,a,b,h)
            # A crater the mod queued for another player stands at her feet (game axes: x, y on the ground, z up): never her voidout.
            command(a,'craterremote 10 30 20 75');run(w.games,2)
            command(a,'vanish %d'%CRATE)
            oracle(run(w.games,20,lambda:entry(w,a,CRATE)['where']=='gone'),('a case freed beside another player\'s crater is not gone',cases(w.server,w.tokens['Ann'])))
            # Her own crater, 500 m away: she was not in it.
            command(a,'crater 510 30 20 75');run(w.games,2)
            command(a,'vanish %d'%CRATE2)
            oracle(run(w.games,20,lambda:entry(w,a,CRATE2)['where']=='gone'),('a case freed far from her crater is not gone',cases(w.server,w.tokens['Ann'])))
            # Her own voidout at her place (she is not down): the case is lost there, once.
            command(a,'crater 10 30 20 75');run(w.games,2)
            command(a,'vanish %d'%CRATE3)
            oracle(run(w.games,20,lambda:entry(w,a,CRATE3)['where']=='lost'),('a case freed in her voidout is not lost',cases(w.server,w.tokens['Ann'])))
            run(w.games,4)
            oracle(not any(have(g,h) for g in w.games for h in (CRATE,CRATE2,CRATE3)),('no game shows any',[ledger(g.status())['records'] for g in w.games]))
            lost=entry(w,a,CRATE3);oracle(abs(lost['x']-10)<1 and abs(lost['y']-30)<1 and abs(lost['z']-20)<1,('lost where she stood',lost))
            text=w.chains()
        finally:w.close()
        oracle(text['Ann'].count('CASES a carried case was lost in a voidout')==1 and 'made lost cargo by the game' not in text['Ann'] and text['Ann'].count('CASES gone ')==2 and text['Ann'].count('CASES lose ')==1,('the log lines',text['Ann'][-2000:]))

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
            oracle(run(w.games,30,lambda:not any(have(b,h) for h in UNIT) and ledger(b.status())['deleted']>=1),('Bob kept a copy',ledger(b.status())['records'],ledger(b.status())))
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

def storage(library,world,where):
    with tempfile.TemporaryDirectory() as folder:
        w=World(library,world,folder)
        try:
            w.start();a,b=w.a,w.b
            carry(w,a,b,CRATE)
            for h in (0x9001,0x9002,0x9003):command(a,'add %d carried'%h)
            run(w.games,2)
            before=ledger(a.status()).copy()
            command(a,('vehicle' if where=='vehicle' else 'shelf')+' %d'%CRATE)
            oracle(run(w.games,25,lambda:entry(w,a,CRATE)['where']==where),
                   ('case never reported in storage',where,entry(w,a,CRATE),ledger(a.status())))
            mine=ledger(a.status())['account'];stored=entry(w,a,CRATE)
            oracle(stored['holder']==mine and stored['carrier']==('131083' if where=='vehicle' else 'locker'),('storage holder and carrier',stored))
            oracle(not have(b,CRATE) and have(a,CRATE)[0]['carrier']==(3 if where=='vehicle' else 14),('only Ann has the stored record',ledger(a.status()),ledger(b.status())))
            # Four records change handles together: the stored ledger case and three private cases. Hello must keep storage.
            sent=ledger(a.status())['sent'];command(a,'reload')
            oracle(run(w.games,20,lambda:ledger(a.status())['sent']>sent and ledger(a.status())['mapped']==1),('hello did not map storage',ledger(a.status())))
            run(w.games,5)
            after=entry(w,a,CRATE)
            oracle(after['id']==stored['id'] and after['where']==where and after['holder']==mine and after['carrier']==stored['carrier'],('hello moved storage',stored,after))
            oracle(len(have(a,CRATE))==1 and not have(b,CRATE) and ledger(a.status())['created']==before['created'] and ledger(a.status())['added']==before['added'],('storage made a copy',ledger(a.status()),ledger(b.status())))
            command(a,'back %d'%CRATE)
            oracle(run(w.games,25,lambda:entry(w,a,CRATE)['where']=='porter' and have(a,CRATE,True)),('storage never came back onto the porter',entry(w,a,CRATE),ledger(a.status())))
            oracle(entry(w,a,CRATE)['holder']==mine and not have(b,CRATE),('holder after take from storage',entry(w,a,CRATE),ledger(b.status())))
            text=w.chains()
        finally:w.close()
        oracle(text['Ann'].count('CASES hello answered')>=2,('hello did not run after storage load',text['Ann'][-2000:]))

def vehicle(library,world):storage(library,world,'vehicle')
def shelf(library,world):storage(library,world,'shelf')

GEN,GEN2=0x4472,0x4473            # the items generators 111 and 222 make (a record each, kind 0, no GUID)
GENPLACE=(11,30,20)                 # where both games have them (game axes), a metre from each porter
def gen_id(server,token):
    return [x for x in cases(server,token) if x['id'].startswith('g')]
def world_take(library,world):
    with tempfile.TemporaryDirectory() as folder:
        w=World(library,world,folder)
        try:
            w.start();a,b=w.a,w.b
            for g in w.games:
                command(g,'gen 111 5000 %d %g %g %g'%((GEN,)+GENPLACE));command(g,'gen 222 6000 %d %g %g %g'%((GEN2,)+GENPLACE))
            run(w.games,8)
            # Untouched: both games have both items, and the ledger has nothing.
            oracle(all(len(have(g,GEN))==1 and len(have(g,GEN2))==1 for g in w.games) and not gen_id(w.server,w.tokens['Ann']),('untouched items changed or were sent',[ledger(g.status())['records'] for g in w.games],gen_id(w.server,w.tokens['Ann'])))
            # Ann takes the first; her game claims it; Bob's copy goes, his other one stays.
            command(a,'pick %d'%GEN)
            oracle(run(w.games,30,lambda:have(a,GEN,True) and not have(b,GEN)),('Bob kept his copy or Ann lost hers',[ledger(g.status())['records'] for g in w.games]))
            run(w.games,4)
            ours=gen_id(w.server,w.tokens['Ann']);mine=ledger(a.status())['account']
            oracle(len(ours)==1 and ours[0]['id']=='g111.5000' and ours[0]['where']=='porter' and ours[0]['holder']==mine,('the ledger: g111.5000 with Ann',ours,mine))
            oracle(have(a,GEN,True)[0]['case']=='g111.5000' and len(have(b,GEN2))==1 and len(have(a,GEN2))==1,('Ann carries the case; the untouched one stays in both',[ledger(g.status())['records'] for g in w.games]))
            # The generator makes the same round again in Bob's game (his record was freed): it is deleted again, however often.
            for n in range(2):
                command(b,'regen 111');oracle(run(w.games,20,lambda:not have(b,GEN)),('Bob\'s regenerated copy stayed',n,ledger(b.status())['records']))
            oracle(ledger(b.status())['deleted']>=1 and len(gen_id(w.server,w.tokens['Ann']))==1,('deleted counts',ledger(b.status()),gen_id(w.server,w.tokens['Ann'])))
            # The next round (another seed) is untouched again, and stays.
            command(b,'regen 111 5001');run(w.games,8);oracle(len(have(b,GEN))==1 and len(gen_id(w.server,w.tokens['Ann']))==1,('the next round was taken away',ledger(b.status())['records']))
            # Ann sets it down: it is a case on the ground, Bob can take it (his round-2 copy is another item, so he takes the ledger's).
            command(a,'drop %d'%GEN)
            oracle(run(w.games,30,lambda:any(r['case']=='g111.5000' for r in have(b,GEN,False))),('the case never reached Bob',[ledger(g.status())['records'] for g in w.games]))
            command(b,'unlink 111')      # the game's node lets go of Bob's round-2 record: nothing changes for the ledger
            run(w.games,4)
            text=w.chains()
        finally:w.close()
        oracle('CASES world cargo g111.5000 taken from its generator: claimed' in text['Ann'] and 'CASES world cargo g111.5000 copy deleted' in text['Bob'],('the log lines',text['Ann'][-1500:],text['Bob'][-1500:]))

def world_unlink(library,world):
    """The game's node lets go of the record the moment it is picked up: the claim was named before, and the keep-out still holds."""
    with tempfile.TemporaryDirectory() as folder:
        w=World(library,world,folder)
        try:
            w.start();a,b=w.a,w.b
            for g in w.games:command(g,'gen 111 5000 %d %g %g %g'%((GEN,)+GENPLACE))
            run(w.games,6)
            command(a,'pick %d'%GEN);command(a,'unlink 111')
            oracle(run(w.games,30,lambda:have(a,GEN,True) and not have(b,GEN) and gen_id(w.server,w.tokens['Ann'])),('claim or removal missing after the unlink',[ledger(g.status())['records'] for g in w.games]))
            ours=gen_id(w.server,w.tokens['Ann']);oracle(ours[0]['id']=='g111.5000' and ours[0]['where']=='porter',('the case',ours))
            command(b,'regen 111');oracle(run(w.games,20,lambda:not have(b,GEN)),('regenerated copy stayed',ledger(b.status())['records']))
        finally:w.close()

def world_race(library,world):
    with tempfile.TemporaryDirectory() as folder:
        w=World(library,world,folder)
        try:
            w.start();a,b=w.a,w.b
            for g in w.games:command(g,'gen 111 5000 %d %g %g %g'%((GEN,)+GENPLACE))
            run(w.games,6)
            command(a,'pick %d'%GEN);command(b,'pick %d'%GEN)
            oracle(run(w.games,30,lambda:sum(len(have(g,GEN)) for g in w.games)==1 and sum(len(have(g,GEN,True)) for g in w.games)==1),('never down to one copy',[ledger(g.status())['records'] for g in w.games]))
            run(w.games,5)
            winner=[g for g in w.games if have(g,GEN,True)][0];loser=[g for g in w.games if g is not winner][0]
            ours=gen_id(w.server,w.tokens[winner.name]);oracle(len(ours)==1 and ours[0]['where']=='porter' and ours[0]['holder']==ledger(winner.status())['account'],('the ledger agrees with the one who kept it',ours,winner.name))
            oracle(ledger(loser.status())['deleted']>=1 and not have(loser,GEN),('the loser\'s copy was removed',ledger(loser.status())))
        finally:w.close()

def world_off(library,world):
    with tempfile.TemporaryDirectory() as folder:
        w=World(library,world,folder,{'share_world_cargo':False})
        try:
            w.start();a,b=w.a,w.b
            for g in w.games:command(g,'gen 111 5000 %d %g %g %g'%((GEN,)+GENPLACE))
            run(w.games,6)
            command(a,'pick %d'%GEN);run(w.games,15)
            oracle(have(a,GEN,True) and len(have(b,GEN))==1 and not gen_id(w.server,w.tokens['Ann']),('the switch did not keep each game its own',[ledger(g.status())['records'] for g in w.games],gen_id(w.server,w.tokens['Ann'])))
        finally:w.close()

GUID='00112233445566778899aabbccddeeff'
GUID2='ffeeddccbbaa99887766554433221100'
def map_take(library,world):
    with tempfile.TemporaryDirectory() as folder:
        w=World(library,world,folder)
        try:
            w.start();a,b=w.a,w.b
            for g in w.games:
                command(g,'place %s %d 10 30 20'%(GUID,CRATE));command(g,'place %s %d 12 30 20'%(GUID2,CRATE2));command(g,'stream')
            run(w.games,5)
            oracle(not cases(w.server,w.tokens['Ann']) and all(len(have(g,CRATE))==1 and len(have(g,CRATE2))==1 for g in w.games),'untouched map cargo must stay local')
            command(a,'pick %d'%CRATE)
            oracle(run(w.games,25,lambda:have(a,CRATE,True) and not have(b,CRATE)),'first map take must remove Bob copy')
            oracle(any(x['id']=='w'+GUID and x['where']=='porter' for x in cases(w.server,w.tokens['Ann'])),'map claim id')
            run(w.games,4)
            # Immediate inspection, before any game tick: a vetoed locator never creates a record.
            command(b,'stream');oracle(not have(b,CRATE),'stream created a claimed map item before reconciliation')
            command(b,'reload');command(b,'cache-reload');command(b,'stream');oracle(not have(b,CRATE),'cache must suppress creation immediately after load')
            cache=list(Path(folder).rglob('world-cargo-*.json'));oracle(cache and any('w'+GUID in x.read_text() for x in cache),'claimed set was not persisted')
            command(a,'drop %d'%CRATE)
            oracle(run(w.games,25,lambda:have(b,CRATE,False)),'put down map case missing in Bob game')
            run(w.games,2)
            oracle(have(b,CRATE)[0]['origin']=='w'+GUID,'ledger copy lacks verified map GUID tag')
            command(b,'stream');oracle(len(have(b,CRATE))==1,'tagged copy duplicated')
            command(b,'pick %d'%CRATE)
            oracle(run(w.games,25,lambda:have(b,CRATE,True) and not have(a,CRATE)),'Bob could not take map ledger case')
            # Record a delivery as the native runtime does, before the game frees the record.
            command(b,'deliver %d'%CRATE)
            oracle(run(w.games,25,lambda:any(x['id']=='w'+GUID and x['where']=='delivered' for x in cases(w.server,w.tokens['Ann']))),'map delivery did not retire case')
            run(w.games,4)
            for g in w.games:
                command(g,'stream');oracle(not have(g,CRATE),'retired map item reappeared');oracle(len(have(g,CRATE2))==1,'untouched map item removed')
        finally:w.close()

def map_off(library,world):
    with tempfile.TemporaryDirectory() as folder:
        w=World(library,world,folder,{'share_world_cargo':False})
        try:
            w.start()
            for g in w.games:command(g,'place %s %d 10 30 20'%(GUID,CRATE));command(g,'stream')
            command(w.a,'pick %d'%CRATE);run(w.games,6)
            oracle(have(w.a,CRATE,True) and have(w.b,CRATE) and not cases(w.server,w.tokens['Ann']),'map kill switch')
        finally:w.close()

PROPERTIES=dict(map_take=map_take,map_off=map_off,world_take=world_take,world_unlink=world_unlink,world_race=world_race,world_off=world_off,default_on=default_on,vehicle=vehicle,shelf=shelf,shared=shared,poke=poke,race=race,near=near,reload=reload,life=life,ground_life=ground_life,amount=amount,move=move,give=give,lose=lose,lose_voidout=lose_voidout,story_take=story_take,story_down=story_down,story_deliver=story_deliver)
MUTANTS={'fake-cases-map-no-tag.so':('map_take',),'fake-cases-truck-porter.so':('vehicle',),
         'fake-cases-world-off.so':('world_take','world_race'),
         'fake-cases-world-untouched-sent.so':('world_take',),
         'fake-cases-no-delete.so':('shared','race','story_take','world_take'),   # the ones that need a Delete action carried out
         'fake-cases-reserve-near.so':('near',),
         'fake-cases-no-life.so':('life',),
         'fake-cases-ground-life-up.so':('ground_life',),   # the core raises a worn ground copy back to the ledger's condition
         'fake-cases-no-amount.so':('amount',),
         'fake-cases-no-give.so':('give',),     # H on a ledger case sends no give
         'fake-cases-no-lose.so':('lose','lose_voidout'),
         'fake-cases-voidout-remote.so':('lose_voidout',),   # a crater queued for another player counts as this porter's voidout
         'fake-cases-voidout-far.so':('lose_voidout',),      # any crater counts, however far
         'fake-cases-voidout-off.so':('lose_voidout',),      # the crater table is never read
         'fake-cases-no-move.so':('move',),
         'fake-cases-poke-ignored.so':('poke',),     # a heard poke does not make the courier read
         'fake-cases-poke-not-sent.so':('poke',),    # a 200 answer sends no poke
         'fake-cases-no-arrive.so':('story_deliver',)}               # the arrived copy never made     # the ledger's place is never applied to a copy     # the ledger is not told the game made the case lost cargo
def kill(args):
    world,mutant,prop=args
    r=subprocess.run([sys.executable,'-B',__file__,world,str(ROOT/'build'/mutant),prop],capture_output=True,text=True,timeout=300)
    assert r.returncode==1 and 'oracle' in r.stderr,('SURVIVED '+mutant,prop,r.returncode,r.stderr[-800:])
    return 'KILLED '+mutant+' '+prop
# The parts of the test, one make target each (`pytest-cases_group-PART`, mod/Makefile) so test-par runs them side by side: the
# properties and the mutant runs ('MUTANT.so:PROPERTY') of one area. Every property and every (mutant, property) pair of
# MUTANTS is in exactly one part (checked on every run, and against the Makefile's list by --check-parts).
PARTS={'ground':['shared','race','near','fake-cases-no-delete.so:shared','fake-cases-no-delete.so:race','fake-cases-reserve-near.so:near'],
       'poke_move':['poke','move','default_on','fake-cases-poke-ignored.so:poke','fake-cases-poke-not-sent.so:poke','fake-cases-no-move.so:move'],
       'life':['life','ground_life','fake-cases-no-life.so:life','fake-cases-ground-life-up.so:ground_life'],
       'amount_map':['amount','map_take','map_off','fake-cases-no-amount.so:amount','fake-cases-map-no-tag.so:map_take'],
       'reload':['reload','vehicle','shelf','fake-cases-truck-porter.so:vehicle'],
       'give_lose':['give','lose','fake-cases-no-give.so:give','fake-cases-no-lose.so:lose'],
       'lose_voidout':['lose_voidout','fake-cases-no-lose.so:lose_voidout','fake-cases-voidout-remote.so:lose_voidout','fake-cases-voidout-far.so:lose_voidout','fake-cases-voidout-off.so:lose_voidout'],
       'story':['story_take','story_down','story_deliver','fake-cases-no-arrive.so:story_deliver','fake-cases-no-delete.so:story_take'],
       'world_take':['world_take','world_unlink','fake-cases-world-off.so:world_take','fake-cases-world-untouched-sent.so:world_take','fake-cases-no-delete.so:world_take'],
       'world_race':['world_race','world_off','fake-cases-world-off.so:world_race']}
def check_parts():
    """Every property and every (mutant, property) pair in exactly one part, none unknown."""
    items=[i for part in PARTS.values() for i in part]
    want=list(PROPERTIES)+[m+':'+p for m,props in MUTANTS.items() for p in props]
    assert sorted(items)==sorted(want),('the parts do not hold every property and mutant run once',sorted(set(want)-set(items)),sorted(i for i in set(items) if items.count(i)>1 or i not in want))
def item(args):
    """One property (alone, against the unmutated build) or one mutant run, in a process of its own."""
    world,name=args
    if ':' in name:
        mutant,prop=name.split(':');return kill((world,mutant,prop))
    r=subprocess.run([sys.executable,'-B',__file__,world,str(ROOT/'build/fake.so'),name],capture_output=True,text=True,timeout=300)
    assert r.returncode==0,('FAILED '+name,r.returncode,r.stderr[-1500:])
    return 'ok '+name
if __name__=='__main__':
    check_parts()
    if sys.argv[1:2]==['--list-parts']:print(' '.join(PARTS));sys.exit(0)
    if sys.argv[1:2]==['--check-parts']:
        assert sorted(sys.argv[2].split())==sorted(PARTS),('mod/Makefile CASES_GROUP_PARTS and PARTS differ',sys.argv[2],list(PARTS));print('parts ok');sys.exit(0)
    world=str(Path(sys.argv[1]).resolve())
    if len(sys.argv)==4 and sys.argv[2]=='--part':
        for result in parallel(item,[(world,name) for name in PARTS[sys.argv[3]]]):print(result,flush=True)
    elif len(sys.argv)==4:
        PROPERTIES[sys.argv[3]](Path(sys.argv[2]).resolve(),world)
    else:
        for name,check in PROPERTIES.items():check(ROOT/'build/fake.so',world);print('ok',name,flush=True)
        for result in parallel(kill,[(world,mutant,prop) for mutant,props in MUTANTS.items() for prop in props]):print(result,flush=True)
        print('Case ledger in group play (fake world through openstrand-server): shared, poke, race, near, reload, condition, material amount, the ledger\'s place (move), hand-over (give), lost cargo and story units (take, down, deliver)')
