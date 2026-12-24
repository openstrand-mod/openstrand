"""Strandbox, the job editor (jobeditor.h, docs/reference/features/jobs.md "The editor in the game"), in the fake world through the
real openstrand-server: the real mod (fake.so) with `strandbox`.

- editor: Ann opens Strandbox from the debug menu (puppet.menu run strandbox.new), moves through its pages with the
  menu's keys, records a 120 m line by walking, drops two checkpoints, a circle area with a message trigger and a MULE
  trap; the draft is valid and its places are HUD markers. She saves it (jobs/draft-NAME.dsjob.json), copies its DSJ1
  string, dry-runs it to the finish (the runner posts the MULE trap; the editor comes back with the result), stops a
  second dry run half way (the job unloaded, its trap cleaned up) and publishes it with her job token: the server accepts the document and keeps its checkpoints and triggers.
- key: Fay has jobs and strandbox but neither test mode nor the debug menu: F6 (strandbox_key's default) opens a new
  draft on the telop, F6 again hides it, a third press shows it again.
- gate: Bob has jobs but not strandbox: there is no Strandbox in his debug menu, F6 does nothing and an edit line is
  refused.
- shapes: Gus places a polygon corner by corner with a height band, renames a checkpoint, gives a trigger who and every and a
  second action, adds a second stage with an objective and an arena trap, and makes a story job (and is refused a line on it
  and an unverified entry).
- The mutant builds fake-strandbox-ungated.so (the editor whatever the config says) must fail the gate and
  fake-strandbox-key-menu.so (the key only beside the debug menu) the key.

  python3 test_strandbox_world.py WORLD                     the test, then its mutant build
  python3 test_strandbox_world.py WORLD LIBRARY PROPERTY    one property against another build
"""
import ctypes as c
import http.client
import json
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
from fakeworld import free_port, Game, KEY, oracle_for, run, stop, wait_ready, walk

ROOT=Path(__file__).resolve().parent

oracle=oracle_for('strandbox-world')
def stamp(g):g.lib.mod_test_run_stamp.restype=c.c_char_p;return g.lib.mod_test_run_stamp().decode()
def sb(g):return g.status()['strandbox']
def edit(games,g,line,until=None):
    """One edit line through the job command file; waits until the mod took it (and `until`, when given)."""
    before=g.log().count('STRANDBOX ')
    (g.root/'puppet.job').write_text(f'edit {line} {stamp(g)}\n')
    oracle(run(games,4,lambda:not (g.root/'puppet.job').exists() and g.log().count('STRANDBOX ')>before and (until is None or until())),('edit not taken',line,g.log()[-600:]))
def menu(games,g,line):
    (g.root/'puppet.menu').write_text(f'{line} {stamp(g)}\n')
    oracle(run(games,3,lambda:not (g.root/'puppet.menu').exists()),('menu line not taken',line))
    run(games,0.2)

def press(games,g,key='F6'):
    """One press of a key through the pad script (virtual_pad), then a moment for the mod to see it."""
    (g.root/'pad.script').write_text(f'pad {stamp(g)}\nkey {key} 250\nwait 250\n')
    run(games,1.2)

def server(root):
    port,relay=free_port(),free_port(socket.SOCK_DGRAM)
    key=root/'owner.key';owner=subprocess.check_output([world,'keygen','--out',str(key)],text=True).strip()
    srv=subprocess.Popen([world,'--port',str(port),'--prefix','group','--relay-port',str(relay),'--relay-key',KEY,'--data',str(root/'world.json'),'--owner',owner],
                         stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,env=dict(os.environ,XDG_STATE_HOME=str(root/'state-world')))
    wait_ready(srv)
    def call(method,path,body=None):
        k=http.client.HTTPConnection('127.0.0.1',port,timeout=5)
        try:
            k.request(method,'/group/coop/'+path,None if body is None else json.dumps(body),{'Content-Type':'application/json'})
            r=k.getresponse();return r.status,json.loads(r.read())
        finally:k.close()
    return srv,port,relay,call

def editor(library,world_):
    global world;world=world_
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);srv,port,relay,call=server(root)
        games=[];before=os.environ.get('XDG_STATE_HOME')
        try:
            status,got=call('POST','job-token',{'player':'ann','publish':True});oracle(status==200,('job token',status,got))
            url='http://127.0.0.1:%d/group/auth/ds'%port
            os.environ['XDG_STATE_HOME']=str(root/'state-Ann')
            a=Game(folder,library,'Ann',(0,0,5),1,0,relay,{'virtual_pad':True,'notices':True,'jobs':True,'strandbox':True,'debug_menu':True,'job_actions':'boss',
                                                          'online_server':url,'job_token':got['token']});games.append(a)
            oracle(run(games,6,lambda:a.status()['debug_menu']['ready'] and 'JOBS server policy' in a.log()),('no menu or no policy',a.status()['debug_menu'],a.log()[-600:]))
            oracle(sb(a)['on'] and not sb(a)['active'],sb(a))
            # From the debug menu: the panel posts "edit new", Strandbox takes the telop.
            menu(games,a,'open');oracle(a.status()['debug_menu']['open'],'F7 panel not open')
            menu(games,a,'run strandbox.new')
            oracle(run(games,3,lambda:sb(a)['shown'] and not a.status()['debug_menu']['open']),('Strandbox not shown',sb(a),a.log()[-600:]))
            oracle(run(games,2,lambda:sb(a)['drawn']),('not drawn on the telop',sb(a)))
            oracle(not sb(a)['valid'] and any('nothing to do yet' in e for e in sb(a)['errors']),('a new draft has nothing to do',sb(a)))
            # The menu's keys move through its pages: down twice is Points.
            for k in ('down','down','enter'):menu(games,a,'key '+k)
            oracle(sb(a)['page']=='Points' and sb(a)['level']==1,('pages',sb(a)))
            menu(games,a,'key back')
            # The line: recorded while walking 120 m east.
            edit(games,a,'name Strand test')
            edit(games,a,'rec start',lambda:sb(a)['recording'])
            walk([a],[[(0,0,5),(120,0,5)]],30)
            edit(games,a,'rec stop',lambda:not sb(a)['recording'])
            s=sb(a);oracle(s['line_points']>=2 and 115<=s['line_m']<=125 and s['valid'],('the line',s))
            # Two checkpoints, an area with a message, a MULE trap fired at checkpoint 2.
            a.place((40,0,5));run(games,0.1);edit(games,a,'cp 6')
            a.place((80,0,5));run(games,0.1);edit(games,a,'cp 6')
            a.place((60,0,5));run(games,0.1);edit(games,a,'area 10')
            edit(games,a,'message 0 0 30 Rain ahead')
            a.place((100,0,5));run(games,0.1);edit(games,a,'mule 2 2 2 30 0')
            edit(games,a,'boss 5 2 1 30 0')   # Higgs: not available (the titan and the whale are)
            s=sb(a);oracle(s['checkpoints']==2 and s['areas']==1 and s['triggers']==2 and s['valid'] and s['tier']=='enemies',('the draft',s))
            oracle(any('open-world spawner' in l for l in s['log']),('Higgs was not refused',s['log']))
            oracle(s['marks']>=6,('places on the HUD',s))
            oracle(run(games,1,lambda:'HUD pings: ' in a.log()),('no HUD markers published',a.log()[-400:]))
            # Save, copy.
            edit(games,a,'save')
            saved=a.root/'jobs'/'draft-strand-test.dsjob.json';oracle(saved.exists(),'no draft file')
            doc=json.loads(saved.read_text());oracle(doc['name']=='Strand test' and len(doc['checkpoints'])==2 and doc['route'] and doc['finish'],doc)
            edit(games,a,'copy')
            oracle('STRANDBOX copied DSJ1-' in a.log() and (a.root/'jobs'/'draft-strand-test.dsj1.txt').read_text().startswith('DSJ1-'),a.log()[-400:])
            # The dry run: alone, from the start, to the finish; the MULE trap posted; back in the editor after.
            a.place((0,0,5));run(games,0.1)
            edit(games,a,'dry',lambda:a.status()['job']['on'])
            oracle(not sb(a)['shown'] and sb(a)['dry_run'],('the editor hides for the dry run',sb(a)))
            oracle(run(games,9,lambda:a.status()['job']['state']=='running'),('the dry run\'s countdown did not start it',a.status()['job'],a.log()[-500:]))
            walk([a],[[(0,0,5),(121,0,5)]],15)
            oracle(run(games,3,lambda:a.status()['job']['state']=='finished'),('the dry run did not finish',a.status()['job']))
            oracle(any('mulereinforce 2 100 0 5' in p for p in a.status()['job']['posted']),('the MULE trap not posted',a.status()['job']['posted']))
            oracle(run(games,5,lambda:sb(a)['shown'] and not sb(a)['dry_run']),('not back in the editor',sb(a)))
            oracle(any('dry run: finished in' in l for l in sb(a)['log']) and not a.status()['job']['on'],('the dry run\'s result',sb(a),a.status()['job']))
            # The draft put away while it is tried: the try is over with it, and the next one begins.
            a.place((0,0,5));run(games,0.1)
            edit(games,a,'dry',lambda:a.status()['job']['on'])
            oracle(run(games,9,lambda:a.status()['job']['state']=='running'),('the dry run to be closed did not start',a.status()['job']))
            edit(games,a,'close',lambda:not a.status()['job']['on'])
            oracle(run(games,3,lambda:not a.status()['job']['on']) and 'STRANDBOX dry run stopped' in a.log(),('closed, and the try went on',a.status()['job']))
            edit(games,a,'open last');oracle(run(games,3,lambda:sb(a)['active']),('the draft did not open again',sb(a)))
            # A dry run stopped half way: the job unloaded, the MULE trap it set off cleaned up, the editor back.
            a.place((0,0,5));run(games,0.1)
            edit(games,a,'dry',lambda:a.status()['job']['on'])
            oracle(run(games,9,lambda:a.status()['job']['state']=='running'),('the second dry run did not start',a.status()['job']))
            edit(games,a,'save')   # the draft may be saved while its dry run runs
            walk([a],[[(0,0,5),(85,0,5)]],15)
            oracle(run(games,3,lambda:any('mulereinforce 2 100 0 5' in p for p in a.status()['job']['posted'])),('the MULE trap not posted again',a.status()['job']))
            refused=any(r.startswith('mule_trap:') for r in a.status()['job']['refused'])
            mark=len(a.log());edit(games,a,'back',lambda:not a.status()['job']['on'] and sb(a)['shown'])
            oracle(run(games,2,lambda:refused or 'JOB posted puppet.cargo mulerelease 0' in a.log()[mark:]),('the trap not cleaned up when the dry run stopped',a.log()[mark:][-600:]))
            oracle('STRANDBOX dry run stopped' in a.log()[mark:],a.log()[mark:][-400:])
            # Publish with the job token: the server reads the same document.
            edit(games,a,'publish')
            oracle(run(games,6,lambda:'(Strandbox)' in a.log()),('not published',a.log()[-800:]))
            ident=sb(a)['id'];oracle(len(ident)==12,('the server id kept',sb(a)))
            status,job=call('GET','job?id='+ident);oracle(status==200,('GET job',status,job))
            j=job['job'];oracle(j['name']=='Strand test' and len(j['checkpoints'])==2 and len(j['triggers'])==2 and j['route']['points'].startswith('DSR1-'),('the server\'s document',j))
            oracle(any('mule_trap' in t['do'][0] for t in j['triggers']),j['triggers'])
        finally:
            for g in games:g.close()
            stop(srv)
            if before is None:os.environ.pop('XDG_STATE_HOME',None)
            else:os.environ['XDG_STATE_HOME']=before

def key(library,world_):
    global world;world=world_
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);srv,port,relay,call=server(root)
        games=[];before=os.environ.get('XDG_STATE_HOME')
        try:
            os.environ['XDG_STATE_HOME']=str(root/'state-Fay')
            f=Game(folder,library,'Fay',(0,0,5),3,0,relay,{'virtual_pad':True,'jobs':True,'strandbox':True});games.append(f)
            oracle(run(games,4,lambda:'STRANDBOX on: no debug menu, its key 117' in f.log()),('Strandbox not on with its key',f.log()[-600:]))
            oracle(sb(f)['on'] and not sb(f)['active'] and not f.status()['debug_menu']['ready'],('no debug menu, Strandbox idle',sb(f),f.status()['debug_menu']))
            press(games,f)
            oracle(run(games,3,lambda:sb(f)['shown'] and sb(f)['active']),('F6 did not open Strandbox',sb(f),f.log()[-600:]))
            oracle(run(games,2,lambda:sb(f)['drawn']),('not drawn on the telop',sb(f)))
            press(games,f)
            oracle(run(games,3,lambda:not sb(f)['shown'] and sb(f)['active']),('F6 did not hide it',sb(f)))
            press(games,f)
            oracle(run(games,3,lambda:sb(f)['shown']),('F6 did not show it again',sb(f)))
        finally:
            for g in games:g.close()
            stop(srv)
            if before is None:os.environ.pop('XDG_STATE_HOME',None)
            else:os.environ['XDG_STATE_HOME']=before

def kept(library,world_):
    """A draft that was never saved is there again in the next game; a second draft of the same name gets its own file."""
    global world;world=world_
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);srv,port,relay,call=server(root)
        games=[];before=os.environ.get('XDG_STATE_HOME')
        try:
            os.environ['XDG_STATE_HOME']=str(root/'state-Hal')
            extra={'virtual_pad':True,'jobs':True,'strandbox':True}
            h=Game(folder,library,'Hal',(0,0,5),4,0,relay,extra);games.append(h)
            oracle(run(games,4,lambda:sb(h)['on']),'Strandbox not on')
            edit(games,h,'new');edit(games,h,'name Night run');edit(games,h,'cp 10');edit(games,h,'area 20')
            file=h.root/'jobs/autosave.dsjob.json'
            oracle(run(games,6,lambda:file.exists() and json.loads(file.read_text())['name']=='Night run' and len(json.loads(file.read_text())['areas'])==1),('the draft is not kept',h.log()[-600:]))
            edit(games,h,'save');text=file.read_text()
            oracle((h.root/'jobs/draft-night-run.dsjob.json').exists(),'not saved')
            edit(games,h,'save');oracle(not (h.root/'jobs/draft-night-run-2.dsjob.json').exists(),'its own file twice')
            edit(games,h,'new');edit(games,h,'name Night run');edit(games,h,'cp 12');edit(games,h,'save')
            oracle((h.root/'jobs/draft-night-run-2.dsjob.json').exists() and len(json.loads((h.root/'jobs/draft-night-run.dsjob.json').read_text())['areas'])==1,'a second draft went over the first')
            oracle(run(games,6,lambda:(h.root/'jobs/autosave-previous.dsjob.json').exists()),'the draft before it is gone')
            oracle((h.root/'jobs/autosave-previous.dsjob.json').read_text()==text,'the draft before it is another one')
            h.close();games.remove(h)
            i=Game(folder,library,'Ida',(0,0,5),5,0,relay,extra);games.append(i)
            d=json.loads(text);d['objects']=[{'id':f'o{k}','asset':'shelter','at':[10*k,5,0],'yaw':0} for k in range(1,71)];big=json.dumps(d);oracle(len(big)>4500,'too small to tell')   # a job of the usual size: more than 4 KB could not be opened (v0.5.0 to v0.7.0)
            (i.root/'jobs').mkdir(exist_ok=True);(i.root/'jobs/autosave.dsjob.json').write_text(big)
            oracle(run(games,4,lambda:sb(i)['on'] and not sb(i)['active']),'Strandbox not idle in the new game')
            press(games,i)
            oracle(run(games,3,lambda:sb(i)['active'] and sb(i)['checkpoints']==1 and sb(i)['valid']),('F6 did not open the last draft',sb(i),i.log()[-600:]))
        finally:
            for g in games:g.close()
            stop(srv)
            if before is None:os.environ.pop('XDG_STATE_HOME',None)
            else:os.environ['XDG_STATE_HOME']=before

def gate(library,world_):
    global world;world=world_
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);srv,port,relay,call=server(root)
        games=[];before=os.environ.get('XDG_STATE_HOME')
        try:
            os.environ['XDG_STATE_HOME']=str(root/'state-Bob')
            b=Game(folder,library,'Bob',(0,0,5),2,0,relay,{'virtual_pad':True,'jobs':True,'debug_menu':True});games.append(b)
            oracle(run(games,4,lambda:b.status()['debug_menu']['ready']),'no debug menu')
            oracle(not sb(b)['on'],('Strandbox on by default',sb(b)))
            menu(games,b,'run strandbox.new')
            oracle('refused strandbox.new: no such action' in b.log(),('a Strandbox category without strandbox',b.log()[-400:]))
            press(games,b);oracle(not sb(b)['on'] and 'STRANDBOX' not in b.log(),('F6 without strandbox',sb(b),b.log()[-400:]))
            (b.root/'puppet.job').write_text(f'edit new {stamp(b)}\n')
            oracle(run(games,3,lambda:'STRANDBOX refused: strandbox is off' in b.log()),('an edit without strandbox',b.log()[-400:]))
            oracle(not sb(b)['on'],sb(b))
        finally:
            for g in games:g.close()
            stop(srv)
            if before is None:os.environ.pop('XDG_STATE_HOME',None)
            else:os.environ['XDG_STATE_HOME']=before

def shapes(library,world_):
    """The editor's later parts through the job command file: a polygon placed corner by corner with a height band, a renamed
    checkpoint, a trigger's who and every, a second action, a second stage with objectives, an arena trap, a story job."""
    global world;world=world_
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder);srv,port,relay,call=server(root)
        games=[];before=os.environ.get('XDG_STATE_HOME')
        try:
            os.environ['XDG_STATE_HOME']=str(root/'state-Gus')
            g=Game(folder,library,'Gus',(0,0,5),4,0,relay,{'virtual_pad':True,'jobs':True,'strandbox':True});games.append(g)
            oracle(run(games,4,lambda:sb(g)['on']),('Strandbox not on',sb(g)))
            edit(games,g,'new',lambda:sb(g)['active'])
            g.place((40,0,5));run(games,0.1);edit(games,g,'cp 6')
            edit(games,g,'cpname 1 The gate')
            edit(games,g,'poly start')
            for pos in ((10,10,5),(50,10,5),(50,50,5)):
                g.place(pos);run(games,2);edit(games,g,'poly corner',lambda:sb(g)['corners']>0)
            oracle(sb(g)['placing'] and sb(g)['corners']==3,('three corners placed',sb(g)))
            g.place((30,30,20));run(games,2);edit(games,g,'poly close 15',lambda:not sb(g)['placing'])
            s=sb(g);oracle(s['polygons']==1 and s['areas']==1 and s['valid'],('the polygon',s))
            edit(games,g,'message 0 1 30 In the yard')
            edit(games,g,'trigwho 1 1');edit(games,g,'trigevery 1 20')
            edit(games,g,'actadd rain 1 60')
            s=sb(g);oracle(s['valid'] and s['triggers']==1,('who, every and a second action',s))
            edit(games,g,'stageadd')
            s=sb(g);oracle(not s['managed'] and s['stages']==2 and not s['valid'],('a second stage',s))
            edit(games,g,'obj reach 2 1 0 1')
            edit(games,g,'arena 287 3 0 30')
            s=sb(g);oracle(s['valid'] and s['stages']==2 and s['triggers']==2 and s['tier']=='boss',('objectives and an arena',s))
            digest=s['digest'];oracle(len(digest)==32,s)
            edit(games,g,'story boss-octopus',lambda:sb(g)['story'])
            s=sb(g);oracle(s['story'] and s['valid'] and s['digest']!=digest and s['line_points']==0,('a story job',s))
            edit(games,g,'rec start')
            oracle(any('refused' in l and "story entry" in l for l in sb(g)['log']),('a story job takes no line',sb(g)['log']))
            edit(games,g,'story boss-cliff2')
            oracle(any('not verified' in l for l in sb(g)['log']) and sb(g)['story'],('an unverified entry refused',sb(g)['log']))
        finally:
            for k in games:k.close()
            stop(srv)
            if before is None:os.environ.pop('XDG_STATE_HOME',None)
            else:os.environ['XDG_STATE_HOME']=before

PROPERTIES=dict(editor=editor,key=key,gate=gate,shapes=shapes,kept=kept)
world=None
if __name__=='__main__':
    w=str(Path(sys.argv[1]).resolve())
    if len(sys.argv)==4:
        PROPERTIES[sys.argv[3]](Path(sys.argv[2]).resolve(),w)
    else:
        for name,check in PROPERTIES.items():check(ROOT/'build/fake.so',w);print('strandbox world:',name,'ok')
        r=subprocess.run([sys.executable,'-B',__file__,w,str(ROOT/'build/fake-strandbox-ungated.so'),'gate'],capture_output=True,text=True,timeout=300)
        assert r.returncode==1 and 'oracle' in r.stderr,('SURVIVED fake-strandbox-ungated.so',r.returncode,r.stderr[-800:])
        print('KILLED fake-strandbox-ungated.so')
        r=subprocess.run([sys.executable,'-B',__file__,w,str(ROOT/'build/fake-strandbox-key-menu.so'),'key'],capture_output=True,text=True,timeout=300)
        assert r.returncode==1 and 'oracle' in r.stderr,('SURVIVED fake-strandbox-key-menu.so',r.returncode,r.stderr[-800:])
        print('KILLED fake-strandbox-key-menu.so')
        print('Strandbox in the fake world through openstrand-server: opened from the debug menu and with F6 alone, a line recorded, checkpoints, an area with a message and a MULE trap placed, saved, copied, dry-run to the finish and published; off without strandbox')
