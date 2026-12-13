"""Strand notices (strand_notices.h) in the fake world through the real server: the real mod (fake.so: fake game memory, the
game's info log recorded) in a group config with online_server, strand_notices and the notice token this test takes
from the real openstrand-server, while the test uploads as the player's game would. A server named North shares members'
builds only. Checked from the game's status (the lines its info log took, in order): nothing for what was there before
the game started; a held ladder told once, in the right words; a held cairn told once; nothing for another player's
upload; after the owner made the player a member, accepted the ladder and started the server again, "now shared" for the
ladder and nothing again for the cairn; nothing for an upload that is shared at once. Without strand_notices: no line
and no read of the server at all. With offer_strand alone: the server is read with the token for
its word on the player's older strand (yes, then no after his choice changes in the launcher's API), and nothing about
his builds is told.

  python3 test_strand_notices.py WORLD                       the test, then its three mutant builds side by side
  python3 test_strand_notices.py WORLD LIBRARY PROPERTY      one property against another build
"""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import mutants
from fakeworld import OnlineGame as Game, ROOT, Server, free_port, oracle_for

oracle=oracle_for('strand-notices')
HELD_LADDER="Your ladder is not shared on North: only members' builds are shared here."
HELD_CAIRN="Your cairn is not shared on North: only members' builds are shared here."
SHARED_LADDER='Your ladder is now shared on North.'
def told(library,world):
    """Ann's game with strand_notices (group play)."""
    with tempfile.TemporaryDirectory() as folder:
        port=free_port();server=Server(world,folder,port,'--policy-set','build=members');game=None
        try:
            ann,_=server.sign_in('ann');bob,_=server.sign_in('bob')
            server.upload(ann,'l',1)                                                 # built before this game started
            game=Game(folder,library,'Ann',port,dict(strand_notices=True,strand_token=server.notice_token('ann')))
            oracle(game.pump(10,lambda:game.status()['strand']['answers']>=1),('no first answer',game.status()['strand'],game.log()[-800:]))
            oracle(game.shown()==[],('told what was there before',game.shown()))
            ladder=server.upload(ann,'l',30)
            oracle(game.pump(12,lambda:len(game.shown())>=1),('the held ladder was never told',game.status()['strand'],game.log()[-800:]))
            server.upload(bob,'l',60)                                                # another player's: never his business
            server.upload(ann,'e',90)
            oracle(game.pump(12,lambda:len(game.shown())>=2),('the held cairn was never told',game.shown()))
            game.pump(11)
            oracle(game.shown()==[HELD_LADDER,HELD_CAIRN],('held: once each, in these words',game.shown()))
            # The owner makes Ann a member and accepts her new ladder (not the cairn), with the server stopped; it starts again.
            server.stop()
            game.pump(3)
            players=json.loads(server.data.read_text())['players'];ann_id=next(p['id'] for p in players if p['key']=='ann')
            server.command('player-set','--player',ann_id,'member=yes');server.command('review','--accept',ladder)
            server.start()
            oracle(game.pump(40,lambda:len(game.shown())>=3),('"now shared" never came',game.status()['strand'],game.shown(),game.log()[-800:]))
            server.upload(ann,'l',120)                                               # a member's upload: shared at once
            game.pump(12)
            oracle(game.shown()==[HELD_LADDER,HELD_CAIRN,SHARED_LADDER],('after the restart: the ladder now shared, nothing else',game.shown()))
            s=game.status()['strand'];oracle(s['on'] and not s['refused'] and s['known']==4 and s['told']==3,s)
            log=game.log();oracle('STRAND notices on' in log and 'STRAND first answer: 1 objects' in log and log.count('NOTICE shown: strand')==3,log[-1200:])
        finally:
            if game:game.close()
            server.stop()

def off(library,world):
    """Without strand_notices (group play): no line, and the server is never read."""
    with tempfile.TemporaryDirectory() as folder:
        port=free_port();server=Server(world,folder,port,'--policy-set','build=members');game=None
        try:
            ann,_=server.sign_in('ann')
            game=Game(folder,library,'Ann',port,dict())
            game.pump(2);server.upload(ann,'l',30);game.pump(12)
            oracle(game.shown()==[] and not game.status()['strand']['on'],('told without strand_notices',game.shown(),game.status()['strand']))
            oracle(server.reads()==0,('the server was read without strand_notices',server.trace.read_text()[-600:]))
        finally:
            if game:game.close()
            server.stop()

def offered(library,world):
    """offer_strand without strand_notices (chat on, so the info log is in use): the server's word on their older strand is read, nothing told."""
    with tempfile.TemporaryDirectory() as folder:
        port=free_port();server=Server(world,folder,port,'--policy-set','build=members');game=None
        try:
            ann,_=server.sign_in('ann')
            status,me=server.call('POST','/coop/choices',{'player':'ann','offer_old':'yes'});oracle(status==200 and me['applies']['offer_old']=='yes',me)
            game=Game(folder,library,'Ann',port,dict(chat=True,offer_strand=True,strand_token=server.notice_token('ann')))
            oracle(game.pump(10,lambda:game.status()['strand']['offer_old']=='yes'),('the server\'s yes was not read',game.status()['strand'],game.log()[-800:]))
            server.upload(ann,'l',30)                                                # held for her: strand_notices would tell it
            status,me=server.call('POST','/coop/choices',{'player':'ann','offer_old':'no'});oracle(status==200,me)
            oracle(game.pump(12,lambda:game.status()['strand']['offer_old']=='no'),('her no was not read',game.status()['strand']))
            game.pump(6)
            oracle(game.shown()==[],('told without strand_notices',game.shown()))
            s=game.status();oracle(s['strand']['on'] and s['strand']['answers']>=2 and not s['offer_strand']['on'] and s['offer_strand']['asked']==0,s['strand'])
            log=game.log();oracle('STRAND read on' in log and 'STRAND notices on' not in log and 'NOTICE shown: strand' not in log,log[-1200:])
        finally:
            if game:game.close()
            server.stop()

PROPERTIES=dict(told=told,off=off,offered=offered)
MUTANTS=[('fake-strand-once.so','told'),('fake-strand-gate.so','told'),('fake-strand-off.so','off'),('fake-offer-lines.so','offered')]
if __name__=='__main__':
    world=str(Path(sys.argv[1]).resolve())
    if len(sys.argv)==4:
        PROPERTIES[sys.argv[3]](Path(sys.argv[2]).resolve(),world)
    else:
        for name,check in PROPERTIES.items():check(ROOT/'build/fake.so',world)
        def one(job):
            build,prop=job
            r=subprocess.run([sys.executable,'-B',__file__,world,str(ROOT/'build'/build),prop],capture_output=True,text=True,timeout=300)
            assert r.returncode==1 and 'strand-notices oracle' in r.stderr,('SURVIVED '+build,r.returncode,r.stderr[-800:])
            return build
        for build in mutants.parallel(one,MUTANTS):print('KILLED '+build)
        print('strand notices (fake world through openstrand-server): held told once in words, now shared after a restart, nothing for shared or others, nothing when off, the server word on the older strand read and nothing told for offer_strand alone passed')
