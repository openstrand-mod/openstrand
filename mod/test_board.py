"""Delivery board in the fake world: real adapter, fake mission memory, HTTP and player page; base-path mutant fails."""
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
import ctypes as c
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import time
from fakeworld import SoloGame as Game, testmode_oracle as oracle
ROOT=Path(__file__).resolve().parent
class Answer(BaseHTTPRequestHandler):
    protocol_version='HTTP/1.1';seen=[];posts=[]
    def reply(self,status,value):
        body=json.dumps(value).encode();self.send_response(status);self.send_header('Content-Length',str(len(body)));self.send_header('Connection','close');self.end_headers();self.wfile.write(body)
    def do_GET(self):
        Answer.seen.append((self.path,self.headers.get('X-Coop-Token')))
        if self.path=='/secret/coop/policy':self.reply(200,dict(format=1,name='Bridges',preset='friends',settings=[],online=dict(count=2,names=['Ann','Bob'])));return
        if self.path!='/secret/coop/board' or self.headers.get('X-Coop-Token')!='boardtoken1':self.reply(403,{});return
        row=dict(id='cd',number=34,destination='terminal 8',cargo=5,weight='M',premium=True,grade='unknown')
        self.reply(200,dict(format=1,on=True,players=[dict(id='bob',name='Bob',orders=[row])]))
    def do_POST(self):
        body=self.rfile.read(int(self.headers.get('Content-Length',0)))
        if self.path!='/secret/coop/board' or self.headers.get('X-Coop-Token')!='boardtoken1':self.reply(403,{});return
        Answer.posts.append((time.monotonic(),json.loads(body)));self.reply(200,{})
    def log_message(self,*args):pass
def body(game):
    out=c.create_string_buffer(12000);game.lib.mod_test_dialog_body(out,len(out));return out.value.decode()
def run(library,quick=False):
    Answer.posts=[];Answer.seen=[]
    server=ThreadingHTTPServer(('127.0.0.1',0),Answer);threading.Thread(target=server.serve_forever,daemon=True).start()
    url='http://127.0.0.1:%d/secret/auth/ds'%server.server_address[1]
    try:
        with tempfile.TemporaryDirectory() as folder:
            game=Game(folder,library,dict(overlay=False,group_board=True,online_server=url,strand_notices=True,strand_token='boardtoken1'))
            try:
                game.lib.mod_test_board.argtypes=[c.c_int,c.c_int];game.lib.mod_test_board(4,2)
                oracle(game.pump(15,lambda:len(Answer.posts)>0),('board not posted',Answer.seen,game.log()[-800:]))
                posted=Answer.posts[0][1]['orders'];oracle(len(posted)==1 and posted[0]['id']=='ab' and posted[0]['cargo']==2 and posted[0]['weight']=='L' and posted[0]['premium'],posted)
                # P is already reserved by testKeyRefused and honours keyFree; group_board makes its page available.
                game.script('key P 200\nwait 300\n');oracle(game.pump(5,lambda:game.status()['server_info']['open']),game.status()['server_info'])
                game.lib.mod_test_dialog_answer(0);oracle(game.pump(4,lambda:game.status()['server_info']['open'] and game.status()['server_info']['page']==1),game.status()['server_info'])
                oracle('Delivery board' in body(game) and 'Bob: order 34 to terminal 8, 5 cargo, class M, premium grade unknown' in body(game),body(game))
                if not quick:
                    game.pump(11);oracle(len(Answer.posts)==1,Answer.posts)
                    game.lib.mod_test_board(4,3);oracle(game.pump(13,lambda:len(Answer.posts)==2),Answer.posts)
                    oracle(Answer.posts[1][0]-Answer.posts[0][0]>=9.9 and Answer.posts[1][1]['orders'][0]['cargo']==3,Answer.posts)
                    game.lib.mod_test_board(16,3);oracle(game.pump(13,lambda:len(Answer.posts)==3),Answer.posts);oracle(Answer.posts[-1][1]['orders']==[],Answer.posts)
            finally:game.close()
        if not quick:
            with tempfile.TemporaryDirectory() as folder:
                Answer.posts=[];game=Game(folder,library,dict(online_server=url,strand_notices=True,strand_token='boardtoken1'))
                try:game.lib.mod_test_board(4,2);game.pump(2);oracle(not Answer.posts,Answer.posts)
                finally:game.close()
    finally:server.shutdown();server.server_close()
if __name__=='__main__':
    if len(sys.argv)>1:run(Path(sys.argv[1]).resolve(),True)
    else:
        run(ROOT/'build/fake.so')
        r=subprocess.run([sys.executable,'-B',__file__,str(ROOT/'build/fake-board-base.so')],capture_output=True,text=True,timeout=90)
        assert r.returncode==1 and 'test-mode oracle' in r.stderr,('SURVIVED board base mutant',r.returncode,r.stderr[-800:])
        print('board fake world passed; base-path mutant killed')
