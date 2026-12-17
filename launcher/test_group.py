"""Group play over real sockets, game-free: the server command line the launcher makes starts the built openstrand-server
with its relay and the host's choice of rules, the sign-in addresses the launcher writes for the host and for a joiner
are two players there, and stand-in players (mod/swarm.cpp) holding the key and session number of the launcher's mod
config find each other through it. Then the launcher's side of the server's rules (strand.h) on the same server: the
policy read, the joiner's choices remembered and sent, his objects listed, offered and withdrawn; and the joins that
are refused (a wrong key, nobody listening, choices a full server does not take) or go on with defaults (a server
from before the launcher's API, stood in for by a small HTTP server here). Arguments: the launcher's test program,
openstrand-server, coop-swarm."""
import http.client,http.server,json,os,re,socket,subprocess,sys,tempfile,threading
helper,world,swarm=sys.argv[1:4]
def check(ok,what):
    if not ok:
        sys.stderr.write('group server oracle: %s\n'%what);sys.exit(1)
import os as _os,sys as _sys;_sys.path.insert(0,_os.path.join(_os.path.dirname(_os.path.abspath(__file__)),'..','tools'))
import servertest  # tools/servertest.py: race-free ports (tools/testports.py), the server's start-up and its calls
from servertest import free_port
slot=servertest.take_slot(49100,15)
TICKET='14000000aabbccddeeff00117856341201001001'+'0'*40
def strand(*args):
    code,err,out=servertest.helper_output([helper,*args]);check(code==0,'the strand helper ran: %r %s'%(args,err))
    return out
with tempfile.TemporaryDirectory(prefix='ds-launcher-group-') as d:
    lines=subprocess.run([helper,'--group',str(49000+slot),'305419896',os.path.join(d,'world.json'),'public'],capture_output=True,text=True,check=True).stdout.splitlines()
    args=[l[4:] for l in lines if l.startswith('arg ')];said=dict(l.split(' ',1) for l in lines if not l.startswith('arg '))
    port=49100+slot
    check('--relay-port' in args and '--relay-key' in args,'the group server is started with its relay')
    # The public rules take player keys (identity keys): that is test_identity.py. Here the same rules without keys,
    # the way a friends server signs in, by the names and Steam ids the launcher writes for it.
    p=subprocess.Popen([world,*args,'--policy-set','identity=none'],stdout=subprocess.PIPE,text=True)
    try:
        named=p.stdout.readline()
        while named.startswith('owner key'):named=p.stdout.readline()   # the host's key is the owner's (said once, before the name)
        check(named.startswith('server name Host'),'a server without a name is named after its host: '+named)
        first,second=p.stdout.readline(),p.stdout.readline()
        check('listening on 0.0.0.0:%d'%port in first and 'relay on 0.0.0.0:%d'%port in second,'server and relay listen on the port the launcher names: '+first+second)
        p.stdout.readline();check(p.stdout.readline().startswith('policy public:'),'a new world has the rules the host chose')
        check(said['relay']=='127.0.0.1:%d'%port,'the host game is given the relay on loopback')
        c=http.client.HTTPConnection('127.0.0.1',port,timeout=5)
        def sign_in(address,name):
            path=address[len('http://127.0.0.1:%d'%port):];check(address.startswith('http://127.0.0.1:%d/'%port),'sign-in address '+address)
            c.request('GET',path+'?provider=steam&display_name='+name+'&code='+TICKET);r=c.getresponse();return r.status,json.loads(r.read() or b'{}')
        status,host=sign_in(said['host'],'Host');check(status==200,'the host signs in at the address in its config')
        status,join=sign_in(said['join'],'Joiner');check(status==200,'a joiner on the same PC signs in at the address in its config')
        check(host['user']['id']!=join['user']['id'] and join['user']['providerId']=='p78','host and joiner on one PC (one Steam account) are two players')
        # The Epic copy has no Steam ticket: on a server without keys its game signs in under the name in its address.
        path=said['epichost'][len('http://127.0.0.1:%d'%port):];c.request('GET',path+'?display_name=Epic');r=c.getresponse();epic=json.loads(r.read() or b'{}')
        check(r.status==200 and epic['user']['providerId']=='p79' and epic['user']['id'] not in (host['user']['id'],join['user']['id']),'an Epic host signs in without a Steam ticket, as a third player')
        check(said['epicaccount']=='p79','the launcher acts as the account the Epic game signs in as')
        c.request('GET','/auth/ds?provider=steam&display_name=X&code='+TICKET);r=c.getresponse();r.read();check(r.status==404,'nobody signs in without the group key')
        done=subprocess.run([swarm,'--relay',said['relay'],'--key',said['key'],'--count','3','--centre','0','0','0','--radius','5','--seconds','3','--require-connected'],
                            capture_output=True,text=True,timeout=60)
        last=(done.stdout.strip().splitlines() or [''])[-1]
        check(done.returncode==0 and re.match(r'SWARM done mode=broadcast online=3/3 near=6 live=6 ',last),'three players with the launcher\'s key and session meet through the relay: '+last)
        bad=subprocess.run([swarm,'--relay',said['relay'],'--key','w1','--count','2','--centre','0','0','0','--radius','5','--seconds','1.5','--require-connected'],
                           capture_output=True,text=True,timeout=60)
        check(bad.returncode==1 and 'online=0/2' in bad.stdout,'another key is not answered')
        # The server's rules, before the joiner's game connects: read, his choices remembered and sent for the
        # account his game signs in as (on this PC the name in its address, never the host's Steam account).
        account=said['joinaccount'];check(account==join['user']['providerId'],'the launcher acts as the account the joiner\'s game signs in as: '+account)
        key=said['key'];ini=os.path.join(d,'launcher.ini');open(ini,'w').write('[launcher]\nname=Joiner\n')
        j=strand('--strand','127.0.0.1',str(port),key,account,ini)
        check(j['fetched']==['0'] and j['start']==['1'],'the rules read and the join goes on: %r'%j)
        policy=json.loads(j['policy'][0]);check(policy['preset']=='public' and [s['value'] for s in policy['settings'] if s['key']=='build']==['members'],'the policy as the server has it')
        kept=open(ini).read();check('[launcher]\nname=Joiner\n' in kept and '[server-%s]\noffer_builds=yes\noffer_old=no\n'%policy['server'] in kept,'the choices remembered for this server: '+kept)
        j=strand('--strand','127.0.0.1',str(port),key,account,ini,'ask','yes')
        check(j['start']==['1'] and open(ini).read().count('offer_builds=')==1 and 'offer_builds=ask\noffer_old=yes' in open(ini).read(),'other choices replace the remembered ones')
        # A notice token for his game (what it is told about his builds there): his own, a new one with each join.
        notice=j['notice'][0];check(len(notice)>=16,'a notice token for the joiner\'s game: %r'%j)
        c.request('GET','/%s/coop/notices'%key,headers={'X-Coop-Token':notice});r=c.getresponse();told=json.loads(r.read())
        check(r.status==200 and told['full'] and told['objects']==[],'the token reads their own builds there: %r'%told)
        c.request('GET','/%s/coop/me?player=%s'%(key,account));r=c.getresponse();me=json.loads(r.read())
        check(r.status==200 and me['choices']=={'offer_builds':'ask','offer_old':'yes'} and me['player']==join['user']['id'],'the server has their choices: %r'%me)
        # My strand on this server: what he built there, with its state; his offer and his withdrawal.
        c.request('POST','/%s/gate/e/createObject'%key,body=json.dumps({'t':'l','q':226,'px':1,'py':2,'pz':3}),headers={'Authorization':'Bearer '+join['session']['token']})
        r=c.getresponse();made=json.loads(r.read());check(r.status==200,'the joiner\'s game builds')
        rows=strand('--strand-mine','127.0.0.1',str(port),key,account)
        check(rows.get('row',[''])[0].startswith(made['id']+' held 0 ladder  area 226  held: only members build on this server (then your answer)') and '1 held by the server' in rows['me'][0],'the strand view: %r'%rows)
        done=strand('--strand-act','127.0.0.1',str(port),key,account,'offer',made['id'])
        check(done['refused']==['Refused: %s stays held: only members build on this server.'%made['id']],'an offer the rules do not allow is refused in the server\'s words: %r'%done)
        check(strand('--strand-act','127.0.0.1',str(port),key,host['user']['providerId'],'withdraw',made['id']).get('refused'),'nobody withdraws another player\'s object')
        done=strand('--strand-act','127.0.0.1',str(port),key,account,'withdraw','all')
        check(done['done']==['Withdrawn: 1 removed, 0 stay as remnants.'] and 'row' not in strand('--strand-mine','127.0.0.1',str(port),key,account),'withdrawn: %r'%done)
        # Refused joins: a key the server does not know, nobody listening.
        j=strand('--strand','127.0.0.1',str(port),'w1',account,ini);check(j['fetched']==['2'] and j['start']==['0'],'a wrong key: not joined: %r'%j)
        j=strand('--strand','127.0.0.1',str(free_port()),key,account,ini);check(j['fetched']==['3'] and j['start']==['0'] and 'did not answer' in j['message'][0],'nobody listening: not joined: %r'%j)
        c.close()
    finally:
        p.kill();p.wait()
    # The DEFAULT group server (the Friends preset, no keys), started exactly as the host's launcher starts it: the owner key
    # signs no game in there, so the launcher names the host's game by the account it signs in as (--host-account). That
    # game leads the shared title screen (titleflow), the joiner's on the same PC does not, and the joiner is refused the
    # host's phases. The Epic host is named by the name in its address.
    lines=subprocess.run([helper,'--group',str(49000+slot),'305419896',os.path.join(d,'friends.json')],capture_output=True,text=True,check=True).stdout.splitlines()
    args=[l[4:] for l in lines if l.startswith('arg ')];said=dict(l.split(' ',1) for l in lines if not l.startswith('arg '))
    check(args[args.index('--policy')+1]=='friends' and '--policy-set' not in args,'the default group server: friends rules, nothing more')
    check('--host-account' in args and args[args.index('--host-account')+1]=='76561198265685624','the host\'s game named by its Steam id: %r'%args)
    check(said.get('epichostaccount')==said['epicaccount']=='p79','an Epic host\'s game named by the name it signs in under: %r'%said)
    p=subprocess.Popen([world,*args],stdout=subprocess.PIPE,text=True)
    try:
        servertest.wait_ready(p)
        c=http.client.HTTPConnection('127.0.0.1',port,timeout=5)
        def get(path,headers={}):
            c.request('GET',path,headers=headers);r=c.getresponse();return r.status,json.loads(r.read() or b'{}')
        def post(path,body,headers={}):
            c.request('POST',path,body=json.dumps(body),headers=headers);r=c.getresponse();return r.status,json.loads(r.read() or b'{}')
        status,policy=get('/%s/coop/policy'%said['key'])
        check(status==200 and policy['preset']=='friends' and [x['value'] for x in policy['settings'] if x['key']=='identity']==['none'],'a server without keys: %r'%policy.get('preset'))
        status,host=sign_in(said['host'],'Host');check(status==200 and host['user']['providerId']=='76561198265685624','the host\'s game signs in as his Steam account')
        status,join=sign_in(said['join'],'Joiner');check(status==200 and join['user']['providerId']=='p78','the joiner on his PC under its own name')
        tokens={}
        for name,account in (('host','76561198265685624'),('join','p78')):
            status,t=post('/%s/coop/notice-token'%said['key'],{'player':account});check(status==200 and t.get('token'),'a notice token for the %s\'s game'%name);tokens[name]=t['token']
        def title(who,phase,nonce,slot=(255,1000)):   # (type, index); 255 and 1000: no save named
            return post('/%s/coop/events'%said['key'],{'kind':'titleflow','key':1,'value':phase,'data':[nonce,255,slot[0],slot[1]]},{'X-Coop-Token':tokens[who]})
        WAITING,GATE,ALLOW=1,4,5   # world/orderflags.h TitlePhase
        status,said_host=title('host',WAITING,0);check(status==200 and said_host.get('leader') is True,'the host\'s game leads the title screen: %r'%said_host)
        status,said_join=title('join',WAITING,0);check(status==200 and said_join.get('leader') is False,'the joiner\'s does not: %r'%said_join)
        check(title('join',GATE,1)[0]==403 and title('join',ALLOW,1,(15,255))[0]==403,'the joiner cannot gate or release the group')
        check(title('host',ALLOW,1,(15,255))[0]==200,'the host releases the group')
        status,read=get('/%s/coop/events'%said['key'],{'X-Coop-Token':tokens['join']})
        rows={e['name']:e for e in read.get('events',[]) if e.get('kind')=='titleflow'}
        check(status==200 and rows.get('Host',{}).get('leader') is True and rows['Host']['value']==ALLOW and rows.get('Joiner',{}).get('leader') is False,'the joiner reads the host\'s release as the leader\'s: %r'%rows)
        c.close()
    finally:
        p.kill();p.wait()
    # A full server does not take a new player's choices: the game is not started.
    solo_port=free_port();solo=subprocess.Popen([world,'--port',str(solo_port),'--prefix','wsolo','--data',os.path.join(d,'solo.json'),'--policy','solo'],stdout=subprocess.PIPE,text=True)
    try:
        servertest.wait_ready(solo)   # the solo server starts
        c=http.client.HTTPConnection('127.0.0.1',solo_port,timeout=5);c.request('GET','/wsolo/k/owner/auth/ds?provider=steam&display_name=Owner&code=00');r=c.getresponse();r.read();c.close()
        j=strand('--strand','127.0.0.1',str(solo_port),'wsolo','p78',ini)
        check(j['fetched']==['0'] and j['start']==['0'] and 'all its players' in j['message'][0],'choices a full server does not take: not joined: %r'%j)
        check(strand('--strand','127.0.0.1',str(solo_port),'wsolo','owner',ini)['start']==['1'],'its own player joins')
    finally:
        solo.kill();solo.wait()
    # A server from before the launcher's API: it answers the game (401 without a session) and has no /coop/.
    class Old(http.server.BaseHTTPRequestHandler):
        protocol_version='HTTP/1.1'
        def do_GET(self):
            status=401 if self.path.startswith('/wold/gate/') else 404
            body=b'{"status":"%d"}'%status;self.send_response(status);self.send_header('Content-Length',str(len(body)));self.end_headers();self.wfile.write(body)
        def log_message(self,*args):pass
    old=http.server.HTTPServer(('127.0.0.1',0),Old);threading.Thread(target=old.serve_forever,daemon=True).start()
    try:
        before=open(ini).read()
        j=strand('--strand','127.0.0.1',str(old.server_address[1]),'wold','p78',ini)
        check(j['fetched']==['1'] and j['start']==['1'] and 'does not show its rules' in j['message'][0] and open(ini).read()==before,'an older server: said so, joined with its defaults: %r'%j)
        j=strand('--strand','127.0.0.1',str(old.server_address[1]),'wnew','p78',ini);check(j['fetched']==['2'] and j['start']==['0'],'and with a key it does not know: not joined')
    finally:
        old.shutdown()
print('group server socket test passed (port %d)'%port)
