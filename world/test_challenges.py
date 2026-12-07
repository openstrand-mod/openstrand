"""Route challenges through the real openstrand-server over HTTP (challenges.h, ../docs/reference/features/route-challenges.md
"Server API"), with a challenge string and a track made here by an encoder of this test's own (a second reading of
the DSR1 and DST1 formats): a challenge is published, listed, a run is counted on the board and a teleporting run
refused, and all of it is still there after the server is started again on the same world file.

  python3 test_challenges.py WORLD
"""
import json
from pathlib import Path
import sys
import tempfile
import urllib.error
import urllib.request

import os as _os,sys as _sys;_sys.path.insert(0,_os.path.join(_os.path.dirname(_os.path.abspath(__file__)),'..','tools'))
import servertest
from dsroute import route, track
from servertest import free_port, terminate as stop
def call(port,method,name,body=None):
    data=None if body is None else json.dumps(body).encode()
    req=urllib.request.Request(f'http://127.0.0.1:{port}/coop/{name}',data=data,method=method,headers={'Content-Type':'application/json'})
    try:
        with urllib.request.urlopen(req,timeout=5) as r:return r.status,json.loads(r.read())
    except urllib.error.HTTPError as e:return e.code,json.loads(e.read() or b'{}')
def start(world,port,data):return servertest.start(world,'--port',str(port),'--data',str(data))

def main(world):
    points=[(0,0,0),(150,20,0),(300,0,0)]
    text,route_id=route('Py ridge',points)
    run=[(0,(0,0,0)),(200,(5,0,0))]+[(1000+2000*i,(12+12*i,0,1)) for i in range(25)]
    start_ms,finish_ms=1000,1000+2000*24          # out of the start zone at x=12, in the finish zone at x=300
    good=track(route_id,finish_ms-start_ms,run,points[0])
    jump=track(route_id,finish_ms-start_ms,run[:6]+[(run[6][0],(900,0,1))]+run[7:],points[0])
    with tempfile.TemporaryDirectory() as folder:
        data=Path(folder)/'world.json';port=free_port();server=start(world,port,data)
        try:
            status,out=call(port,'POST','challenge-publish',{'player':'ann','route':text,'name':'Ann'})
            assert status==200 and out['id']=='c1',(status,out)
            status,out=call(port,'GET','challenges')
            c=out['challenges'][0];assert c['name']=='Py ridge' and c['author']=='Ann' and c['length_m']==300 and c['route']==text,c
            status,out=call(port,'POST','challenge-result',{'player':'bob','challenge':'c1','track':good,'name':'Bob'})
            assert status==200 and out['place']==1,(status,out)
            status,out=call(port,'POST','challenge-result',{'player':'cee','challenge':'c1','track':jump,'name':'Cee'})
            assert status==403 and 'teleported' in out['message'],(status,out)
        finally:stop(server)
        saved=json.loads(data.read_text());assert saved['challenges']['list'][0]['id']=='c1',saved.get('challenges')
        server=start(world,port,data)
        try:
            status,out=call(port,'GET','challenges');c=out['challenges'][0]
            assert c['board'][0]['name']=='Bob' and c['board'][0]['ms']==finish_ms-start_ms and c['runs']==1,c
            status,out=call(port,'POST','challenge-publish',{'player':'ann','route':route('Second',[(0,0,0),(50,0,0)])[0]})
            assert status==200 and out['id']=='c2',(status,out)
        finally:stop(server)
    print('challenges over HTTP: published, listed, a run counted and a teleport refused, kept across a restart')

if __name__=='__main__':main(str(Path(sys.argv[1]).resolve()))
