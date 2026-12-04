"""The group story state (../world/storystate.h, docs/design/group-story-state.md), in the fake world through the real server:
three copies of the real mod (fake.so) on the real openstrand-server, all on one story order of three units (mod_test_cases
"order M story N"), story_finish together. Bob stands at the order's destination, Ann and Cy far from it. Properties:

  shared   each game's document (mod_status story_state) has the order with all three players (the server's parties, each
           named: his own nickname, the others' from the server's by_name on their readiness), Bob ready, Ann and Cy under way, `you` on its own player only,
           the blocker waiting_for_players (1 of 3), and the order text the fake game reports (number 414, category main,
           name SmartDrugs); Ann's has not_at_destination and go_to_destination, Bob's wait_for_ready. The server's
           GET /coop/story-state (a player's notice token, the rule dashboard=players) shows the same order, names and
           order text (what the mod reported in caseready), its `me` the caller's; since=VERSION answers changed:false
           without the document; a wrong token is refused (403)
  replay   puppet.storyview "replay FILE" shows a JSON Lines file's frames instead of the live state, in time; "live 1" ends it;
           "print 1" logs the document as one STORYSTATE line

  python3 test_story_state_group.py WORLD                     the properties, then the mutant builds (STORYSTATE_FROZEN,
                                                              STORYSTATE_OWN_TWICE)
  python3 test_story_state_group.py WORLD LIBRARY PROPERTY    one property against another build
"""
import ctypes as c
import json
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile

from test_others_broadcast import Game, free_port, run
import test_strand_notices as strand
from mutants import parallel
from test_handover_group import KEY

ROOT=Path(__file__).resolve().parent
ORDER=1000
BOB=(12,20,30)                  # the order's destination (game axes): Bob stands at it
PLACES=[('Ann',(10,20,3000),1),('Bob',BOB,2),('Cy',(3000,20,30),3)]
def oracle(ok,what):
    if not ok:raise AssertionError('story-state oracle: '+str(what))
def party(player_id):
    """The server's party of a player id (world.cpp supplyParty, storystate.h partyOf)."""
    h=1469598103934665603^0x5199
    for b in player_id.encode():h=((h^b)*1099511628211)&0xffffffffffffffff
    return 1+(h&((1<<52)-1))
def state(g):return g.status()['story_state']
def order(doc):return next((o for o in doc.get('orders',[]) if o['mission']==ORDER),None)
def by_name(o):return {p['name']:p for p in o['participants']}
def by_party(o):return {p['party']:p for p in o['participants']}
def codes(doc,mission=ORDER):return {b['code'] for b in doc['blockers'] if b['mission'] in (mission,None)}
def options(doc):return {x['id'] for x in doc['options'] if x['enabled']}

class Server(strand.Server):
    def __init__(self,world,folder,port,relay):
        self.world,self.folder,self.port=world,Path(folder),port;self.data,self.trace=self.folder/'world.json',self.folder/'calls.log';self.process=None
        self.start('--name','North','--relay-port',str(relay),'--relay-key',KEY,'--policy-set','dashboard=players')

class World:
    def __init__(self,library,world,folder):
        root=Path(folder);port,relay=free_port(),free_port(socket.SOCK_DGRAM)
        self.before=os.environ.get('XDG_STATE_HOME');self.games=[];self.tokens={};self.ids={};self.server=None
        os.environ['XDG_STATE_HOME']=str(root/'state-world')
        (root/'server').mkdir();self.server=Server(world,root/'server',port,relay)
        for name,at,player in PLACES:
            _,self.ids[name]=self.server.sign_in(name)
            status,given=self.server.call('POST','/coop/notice-token',{'player':name,'relay_id':str(player)});oracle(status==200,given);self.tokens[name]=given['token']
            os.environ['XDG_STATE_HOME']=str(root/('state-'+name))
            self.games.append(Game(folder,library,name,at,player,0,relay,{'strand_notices':True,'strand_token':given['token'],'group_orders':True,'story_finish':'together',
                'online_server':'http://127.0.0.1:%d/%s/k/%s/auth/ds'%(port,strand.PREFIX,name.lower())}))
        for g in self.games:
            g.lib.mod_test_cases.argtypes=[c.c_char_p];g.lib.mod_test_cases.restype=c.c_int
            g.lib.mod_test_run_stamp.restype=c.c_char_p
        self.a,self.b,self.c=self.games
    def close(self):
        if sys.exc_info()[0] and os.environ.get('STORYSTATE_DEBUG'):
            for g in self.games:print('----',g.name,'\n'+''.join(l for l in g.log().splitlines(True) if 'STORY' in l),file=sys.stderr)
        for g in self.games:g.close()
        if self.server:self.server.stop()
        if self.before is None:os.environ.pop('XDG_STATE_HOME',None)
        else:os.environ['XDG_STATE_HOME']=self.before
    def take_order(self):
        for g in self.games:
            for command in ('order %d open'%ORDER,'order %d story 3 no 414 cat main name SmartDrugs'%ORDER,'order %d dest %g %g %g'%((ORDER,)+BOB)):
                oracle(g.lib.mod_test_cases(command.encode())==1,('fake order command',g.name,command))
        bob=party(self.ids['Bob'])
        def everyone():
            for g in self.games:
                o=order(state(g))
                if not o or len(o['participants'])<3 or by_party(o).get(bob,{}).get('status')!='ready':return False
            return True
        oracle(run(self.games,40,everyone),('the order never showed all three',[state(g) for g in self.games]))
    def storyview(self,g,text):
        (g.root/'puppet.storyview').write_text('%s %s\n'%(text,g.lib.mod_test_run_stamp().decode()))

def shared(library,world):
    with tempfile.TemporaryDirectory() as folder:
        w=World(library,world,folder)
        try:
            w.take_order();run(w.games,2)
            for g in w.games:
                doc=state(g);o=order(doc);parties={n:party(i) for n,i in w.ids.items()};p={n:by_party(o).get(parties[n]) for n in parties}
                oracle(doc['format']==1 and doc['source']=='mod' and doc['me']==parties[g.name],('the document and its player',g.name,doc['me'],doc['source']))
                oracle(all(p.values()) and len(o['participants'])==3,('three participants, once each',g.name,o['participants']))   # MUTANT_STORYSTATE_OWN_TWICE
                oracle([n for n,x in p.items() if x['you']]==[g.name],('you',g.name,p))
                oracle(p['Bob']['status']=='ready' and p['Ann']['status']=='under_way' and p['Cy']['status']=='under_way',('who is ready',g.name,p))
                oracle(o['here'] and o['shared'] and o['kind']=='main' and o['units']['total']==3 and o['ready']=={'count':1,'of':3,'latched':False},('the order',g.name,o))
                oracle(o['number']==414 and o['category']=='main' and o['name']=='SmartDrugs',('the order text',g.name,o))
                oracle(not [x for x in doc['players'] if x['name']=='SmartDrugs'] and not [x for x in o['participants'] if x['name']=='SmartDrugs'],('no player is named after the order (live sa2)',g.name,doc['players']))   # MUTANT_STORYSTATE_ORDER_AS_PLAYER
                named={x['party']:x['name'] for x in doc['players']}
                oracle(all(named.get(parties[n])==n for n in parties),('every player by name (live sa3: a friend with no cases was "a friend")',g.name,named))   # MUTANT_STORYSTATE_NO_BY_NAME
                wait=[b for b in doc['blockers'] if b['code']=='waiting_for_players' and b['mission']==ORDER]
                oracle(len(wait)==1 and wait[0]['detail']['ready']==1 and wait[0]['detail']['of']==3,('waiting for players',g.name,doc['blockers']))
                oracle(doc['rules']['story_finish']=='together' and doc['health']['server_ok'],('rules and health',g.name,doc['rules'],doc['health']))
            ann,bob=state(w.a),state(w.b)
            oracle('not_at_destination' in codes(ann) and 'go_to_destination' in options(ann),('Ann is told to go there',ann['blockers'],ann['options']))
            oracle('not_at_destination' not in codes(bob) and 'wait_for_ready' in options(bob),('Bob is told to wait',bob['blockers'],bob['options']))
            # The server's view: the same order and names, from the caller's side.
            status,doc=w.server.call('GET','/coop/story-state',headers={'X-Coop-Token':w.tokens['Cy']})
            oracle(status==200 and doc['source']=='server' and doc['me']==party(w.ids['Cy']) and doc['changed'],('the server document',status,doc))
            o=order(doc);oracle(o and sorted(by_name(o))==['Ann','Bob','Cy'] and by_name(o)['Bob']['status']=='ready' and by_name(o)['Cy']['you'],('the server order',doc))
            oracle(o['number']==414 and o['category']=='main' and o['name']=='SmartDrugs',('the server keeps the reported order text',o))
            oracle(all(w.ids[n] not in json.dumps(doc) and w.tokens[n] not in json.dumps(doc) for n in w.ids),('no player ids or tokens',doc))
            again=w.server.call('GET','/coop/story-state?since='+doc['version'],headers={'X-Coop-Token':w.tokens['Ann']})[1]
            oracle(again['changed'] is False and 'orders' not in again and again['version']==doc['version'],('unchanged since',again))
            oracle(w.server.call('GET','/coop/story-state',headers={'X-Coop-Token':'nobody'})[0]==403,'a wrong token is refused')
        finally:w.close()

def replay(library,world):
    with tempfile.TemporaryDirectory() as folder:
        w=World(library,world,folder)
        try:
            a=w.a;run(w.games,3)
            frame=lambda revision,code:{'format':1,'source':'mod','revision':revision,'orders':[],'decisions':[],'blockers':[{'code':code,'mission':None,'detail':{}}],'options':[]}
            (a.root/'frames.jsonl').write_text('# a hand-written session\n'+json.dumps({'t':0,'state':frame(1,'loading')})+'\n\n'+json.dumps({'t':2500,'state':frame(2,'cutscene')})+'\n')
            w.storyview(a,'replay frames.jsonl')
            oracle(run(w.games,3,lambda:state(a)['source']=='replay'),('the replay never started',state(a),a.log()[-800:]))
            oracle(state(a)['revision']==1 and state(a)['blockers'][0]['code']=='loading',('the first frame',state(a)))
            oracle(run(w.games,6,lambda:state(a)['revision']==2),('the second frame never came',state(a)))
            oracle(state(w.b)['source']=='mod','only Ann replays')
            w.storyview(a,'live 1')
            oracle(run(w.games,3,lambda:state(a)['source']=='mod'),('live never came back',state(a)))
            w.storyview(a,'print 1');run(w.games,2)
            line=[l for l in a.log().splitlines() if 'STORYSTATE {' in l]
            oracle(line and json.loads(line[-1][line[-1].index('{'):])['format']==1,('the printed document',a.log()[-800:]))
            (a.root/'bad.jsonl').write_text('{"t":0,"state":{"format":9}}\n');w.storyview(a,'replay bad.jsonl');run(w.games,2)
            oracle('STORYSTATE replay refused' in a.log() and state(a)['source']=='mod',('a frame of another format is refused',a.log()[-600:]))
        finally:w.close()

PROPERTIES=dict(shared=shared,replay=replay)
MUTANTS={'fake-storystate-frozen.so':('shared',),       # the snapshot is never published again after the first look
         'fake-storystate-own-twice.so':('shared',),    # this game's own announcement read back counts it twice
         'fake-storystate-order-as-player.so':('shared',),
         'fake-storystate-no-by-name.so':('shared',)}   # the readiness's by_name not read: friends without cases unnamed   # the order name a caseready carries taken for a player's name
def kill(args):
    world,mutant,prop=args
    r=subprocess.run([sys.executable,'-B',__file__,world,str(ROOT/'build'/mutant),prop],capture_output=True,text=True,timeout=300)
    assert r.returncode==1 and 'oracle' in r.stderr,('SURVIVED '+mutant,prop,r.returncode,r.stderr[-800:])
    return 'KILLED '+mutant+' '+prop
if __name__=='__main__':
    world=str(Path(sys.argv[1]).resolve())
    if len(sys.argv)==4:
        PROPERTIES[sys.argv[3]](Path(sys.argv[2]).resolve(),world)
    else:
        for name,check in PROPERTIES.items():check(ROOT/'build/fake.so',world);print('ok',name,flush=True)
        for result in parallel(kill,[(world,mutant,prop) for mutant,props in MUTANTS.items() for prop in props]):print(result,flush=True)
        print('Group story state (fake world through openstrand-server): three games on one order, the documents both sides, replay')
