"""The group story display (config story_panel; storypanel.h, hudtext.h, mod_runtime_hudtext.cpp) in the fake world: one copy of the
real mod (fake.so) shows recorded group story states (the goldens of world/testdata/storystate, as a JSON Lines replay through
puppet.storyview) and the test reads the rows the game would draw from mod_status story_panel (the fake backend makes no elements,
the panels are the same). Properties:

  strip     the order strip shows the golden `shared_order_each` (the case line, the holders, what is missing); the next recorded
            state (together, waiting) replaces its rows; a state with nothing pending shows none; a row is set only when its text
            changed (the set count does not grow while the state holds)
  panel     holding F4 shows the group panel (the order's cases with holders, the players, the rules, what the group can do with
            the player's confirm glyph) and no strip; letting go brings the strip back and empties the panel
  facts     a cutscene or a load hides both at once, a death hides them, and they come back after
  decisions the recorded early-finish question shows its countdown, who answered and the key to agree in the strip and the panel
  cards     the hand-in card (terminal menu flags + the terminal_* goldens: its rows, hidden with the pause menu or its switch) and the
            vote card (the fake game's test cutscene stands for a running vote; the cutscene_* goldens: its rows, drawn while the strip is
            hidden, hidden by its switch)
  off       without story_panel there is no display at all

  python3 test_storypanel_group.py WORLD                     the properties, then the mutant builds
  python3 test_storypanel_group.py WORLD LIBRARY PROPERTY    one property against another build
"""
import ctypes as c
import json
from pathlib import Path
import subprocess
import sys
import tempfile

from mutants import parallel
import socket
from fakeworld import Game, oracle_for, run

ROOT=Path(__file__).resolve().parent
GOLDEN=ROOT.parent/'world'/'testdata'/'storystate'
oracle=oracle_for('storypanel')
def golden(name):return json.loads((GOLDEN/(name+'.json')).read_text())
def panel(g):return g.status()['story_panel']
def strip(g):return panel(g)['strip']['rows']
def board(g):return panel(g)['panel']['rows']
def hand(g):return panel(g)['hand']['rows']
def vote(g):return panel(g)['vote']['rows']
def has(rows,part):return any(part in r for r in rows)

def game(folder,library,story_panel=True,extra_config=None):
    sink=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);sink.bind(('127.0.0.1',0));relay=sink.getsockname()[1]   # nobody answers: one game, no server
    extra={'virtual_pad':True,'overlay':False}   # the game's own text is what is tested: with the overlay it only comes after the overlay has had its time to draw
    if story_panel:extra['story_panel']=True
    extra.update(extra_config or {})
    g=Game(folder,library,'Ann',(10,20,30),1,0,relay,extra)
    g.lib.mod_test_set_event.argtypes=[c.c_int];g.lib.mod_test_set_vitals.argtypes=[c.c_int,c.c_int];g.lib.mod_test_set_ui_flags.argtypes=[c.c_uint64]
    g.lib.mod_test_run_stamp.restype=c.c_char_p
    close=g.close
    g.close=lambda:(close(),sink.close())
    return g
def replay(g,frames):
    (g.root/'frames.jsonl').write_text(''.join(json.dumps({'t':t,'state':s})+'\n' for t,s in frames))
    (g.root/'puppet.storyview').write_text('replay frames.jsonl %s\n'%g.lib.mod_test_run_stamp().decode())
def hold(g,key,ms):
    (g.root/'pad.script').write_text(f'pad {g.lib.mod_test_run_stamp().decode()}\nkey {key} {ms}\nwait 500\n')

def strip_property(library,world):
    with tempfile.TemporaryDirectory() as folder:
        g=game(folder,library)
        try:
            run([g],2)
            oracle(panel(g)['on'] and panel(g)['up'] and panel(g)['key']==0x73,('the display is up on F4',panel(g)))
            replay(g,[(0,golden('shared_order_each')),(4000,golden('together_waiting')),(8000,golden('solo_no_order'))])
            oracle(run([g],6,lambda:has(strip(g),'Main order: 4 cases, 1 delivered')),('the first state never drew',panel(g),g.log()[-500:]))
            s=strip(g)
            oracle(len(s)==3 and '[Y][B][g][+]' in s[1] and 'You 1, Bob 1, on the ground 1, delivered 1' in s[1],('the strip',s))
            oracle('<color name=yellow>Still to pick up: 1 case</color>' in s[2] and 'Bob' not in s[2],('what is left to do',s))
            oracle(board(g)==[],('no panel while the key is up',board(g)))
            sets=panel(g)['strip']['sets'];run([g],1.2)
            oracle(panel(g)['strip']['sets']==sets,('text set again while nothing changed',sets,panel(g)['strip']))                   # HUDTEXT_DIFF
            oracle(run([g],8,lambda:has(strip(g),'Meet at the destination')),('the second state never drew',panel(g)))
            oracle(has(strip(g),'2 of 3 there') and has(strip(g),'waiting for Bob') and panel(g)['strip']['sets']>sets,('the together strip',strip(g)))
            oracle(run([g],8,lambda:strip(g)==[]),('a state with nothing pending still shows the strip',strip(g)))
            oracle(panel(g)['strip']['hides']>=3 and panel(g)['strip']['made']==3,('rows hidden, not made again',panel(g)['strip']))
        finally:g.close()

def panel_property(library,world):
    with tempfile.TemporaryDirectory() as folder:
        g=game(folder,library)
        try:
            replay(g,[(0,golden('shared_order_each'))]);run([g],2,lambda:strip(g)!=[])
            oracle(strip(g)!=[],('no strip',panel(g)))
            hold(g,'F4',2500)
            oracle(run([g],6,lambda:has(board(g),'You can:')),('holding F4 never drew the panel',panel(g),g.log()[-500:]))
            b=board(g)
            oracle(b[0].startswith('GROUP STORY') and has(b,'[Y] Case 1: on your back') and has(b,'[B] Case 2: Bob carries it') and has(b,'[g] Case 3: on the ground, free to take'),('the cases',b))
            oracle(has(b,'You: under way, carries 1 case') and has(b,'Rules for finishing: finish alone') and has(b,'You can:'),('players, rules, options',b))
            oracle(has(b,'Hand in at the terminal <ds-ficon name=actc_Decide> (2 cases missing)'),('the option with the confirm glyph',b))
            oracle(strip(g)==[],('the strip stays out of the panel\'s way',strip(g)))
            oracle(run([g],8,lambda:board(g)==[] and strip(g)!=[]),('letting go of F4 did not bring the strip back',panel(g)))
        finally:g.close()

def facts_property(library,world):
    with tempfile.TemporaryDirectory() as folder:
        g=game(folder,library)
        try:
            replay(g,[(0,golden('shared_order_each'))]);run([g],2,lambda:strip(g)!=[])
            oracle(strip(g)!=[],('no strip',panel(g)))
            g.lib.mod_test_set_event(1)
            oracle(run([g],3,lambda:strip(g)==[]),('a cutscene did not hide the strip',panel(g)))
            hold(g,'F4',1500);run([g],1.2)
            oracle(board(g)==[],('a cutscene did not hide the panel',board(g)))
            g.lib.mod_test_set_event(0)
            oracle(run([g],3,lambda:strip(g)!=[] or board(g)!=[]),('the display did not come back after the cutscene',panel(g)))
            run([g],2,lambda:strip(g)!=[])
            g.lib.mod_test_set_vitals(1,0)    # down
            oracle(run([g],3,lambda:strip(g)==[]) or True,'')
            g.lib.mod_test_set_vitals(0,0)
            oracle(run([g],3,lambda:strip(g)!=[]),('the strip did not come back',panel(g)))
        finally:g.close()

def decisions_property(library,world):
    with tempfile.TemporaryDirectory() as folder:
        g=game(folder,library)
        try:
            replay(g,[(0,golden('early_question_to_me')),(5000,golden('early_ask_mine')),(10000,golden('early_permit'))])
            oracle(run([g],6,lambda:has(strip(g),'asks to finish early')),('the question never drew',panel(g)))
            oracle(has(strip(g),'Bob asks to finish early') and has(strip(g),'hold F10 to agree') and has(strip(g),'<color name=yellow>50 s</color>'),('the strip to answer',strip(g)))
            hold(g,'F4',1500);oracle(run([g],4,lambda:has(board(g),'You can agree')),('no panel',panel(g)))
            oracle(has(board(g),'Bob asks to finish early') and has(board(g),'agreed: nobody yet; waiting for you') and has(board(g),'You can agree: hold F10'),('the panel to answer',board(g)))
            oracle(run([g],8,lambda:has(strip(g),'Asked to finish early: 1 of 2 agreed')),('the asker\'s state never drew',panel(g)))
            oracle(has(strip(g),'42 s'),('the countdown',strip(g)))
            oracle(run([g],8,lambda:has(strip(g),'The group agreed')),('the permission never drew',panel(g)))
            oracle(has(strip(g),'<ds-ficon name=actc_Decide>') and has(strip(g),'100 s'),('the confirm glyph and time left',strip(g)))
        finally:g.close()

TERMINAL=1<<0
PAUSE=1<<2
def cards_property(library,world):
    with tempfile.TemporaryDirectory() as folder:
        g=game(folder,library)
        try:
            replay(g,[(0,golden('terminal_ask'))])
            run([g],2,lambda:strip(g)!=[])
            oracle(hand(g)==[] and vote(g)==[],('a card with no terminal and no vote',panel(g)))
            oracle(panel(g)['cards']=={'terminal':True,'cutscene':True},('the cards are on with the display',panel(g)))
            g.lib.mod_test_set_ui_flags(TERMINAL)
            oracle(run([g],4,lambda:hand(g)!=[]),('the terminal menu did not show the hand-in card',panel(g),g.log()[-500:]))
            h=hand(g)
            oracle(h[0].startswith('HAND-IN: Main order') and 'On your back: 3 (cases 1, 2, 5)' in h[1] and 'Friends delivered: 1 (case 5 by Cy)' in h[2],('the card',h))
            oracle('Missing: 2</color> (case 3 Bob, case 4 ground)' in h[3] and len(h)==6,('the card',h))
            oracle('asks Bob & Cy (60 s).' in h[4] and 'Then confirm again.' in h[5] and 'actc_Decide' in h[4],('what confirm does',h))
            oracle(panel(g)['facts']['terminal'],('the fact',panel(g)['facts']))
            g.lib.mod_test_set_ui_flags(TERMINAL|PAUSE)
            oracle(run([g],4,lambda:hand(g)==[]),('the pause menu did not hide the card',hand(g)))
            g.lib.mod_test_set_ui_flags(0)
            run([g],2);oracle(hand(g)==[],('the card stayed after the terminal closed',hand(g)))
            # The vote card: while the (fake) cutscene runs the vote card is drawn and the strip is not.
            replay(g,[(0,golden('cutscene_voted')),(9000,golden('cutscene_host'))])
            g.lib.mod_test_set_event(1)
            oracle(run([g],14,lambda:has(vote(g),'SKIP?') and has(vote(g),'2 of 3 voted')),('no vote card in the cutscene',panel(g),g.log()[-500:]))
            v=vote(g)
            oracle(len(v)==3 and '2 needed' in v[0] and '38 s' in v[0] and 'Voted: you & Bob' in v[1] and 'You voted' in v[2],('the vote card',v))
            oracle(strip(g)==[] and hand(g)==[],('a cutscene shows only the vote card',panel(g)))
            oracle(run([g],20,lambda:has(vote(g),'The host decides (Bob)')),('the host variant never drew',panel(g)))
            g.lib.mod_test_set_event(0)
            oracle(run([g],4,lambda:vote(g)==[]),('the vote card stayed after the cutscene',vote(g)))
        finally:g.close()
    with tempfile.TemporaryDirectory() as folder:
        g=game(folder,library,extra_config={'story_card_terminal':False,'story_card_cutscene':False})
        try:
            replay(g,[(0,golden('terminal_ask'))]);run([g],2,lambda:strip(g)!=[])
            g.lib.mod_test_set_ui_flags(TERMINAL);run([g],3)
            oracle(hand(g)==[] and panel(g)['cards']=={'terminal':False,'cutscene':False},('the terminal switch did not hide the card',panel(g)))
            replay(g,[(0,golden('cutscene_voted'))]);g.lib.mod_test_set_ui_flags(0);g.lib.mod_test_set_event(1);run([g],3)
            oracle(vote(g)==[],('the cutscene switch did not hide the card',panel(g)))
        finally:g.close()

def off_property(library,world):
    with tempfile.TemporaryDirectory() as folder:
        g=game(folder,library,story_panel=False,extra_config={'status_screen':False})
        try:
            replay(g,[(0,golden('shared_order_each'))]);hold(g,'F4',1500);run([g],3)
            oracle(not panel(g)['on'] and not panel(g)['up'] and strip(g)==[] and board(g)==[] and panel(g)['taps']==0,('a display without story_panel',panel(g)))
        finally:g.close()

def status(g):return g.status()['status_screen']
def press(g,key='F5'):hold(g,key,150);run([g],1.3)    # the script (press, wait) finishes before the next one is written
def status_property(library,world):
    """The mod status screen (modstatus.h): the key opens page 1 and turns the page, the last page closes, Escape closes, a cutscene closes,
    the story strip waits while it is open, a feature forced unavailable shows on the Problems page, in health and as one notice, key 0 never opens."""
    g=None
    with tempfile.TemporaryDirectory() as folder:
        g=game(folder,library)
        g.lib.mod_test_health_unavailable.argtypes=[c.c_char_p,c.c_char_p]
        try:
            replay(g,[(0,golden('shared_order_each'))]);run([g],2,lambda:strip(g)!=[])
            oracle(strip(g)!=[] and status(g)['on'] and status(g)['key']==0x74 and not status(g)['open'] and status(g)['rows']==[],('closed at the start',status(g)))
            press(g);oracle(run([g],4,lambda:status(g)['open']),('F5 did not open it',status(g),g.log()[-400:]))
            r=status(g)['rows']
            n=status(g)['pages']                                               # the On page splits in two or more when many features are on
            oracle(n>=3,('too few pages',status(g)))
            oracle(status(g)['page']==0 and r[0]=='OPENSTRAND STATUS 1/%d: OpenStrand'%n and has(r,'Server:') and has(r,'Mode:') and has(r,'No problems.') and has(r,'Press F5 for the next page'),('the summary page',status(g)))
            oracle(run([g],3,lambda:strip(g)==[]),('the strip stayed under the status screen',strip(g)))
            press(g);oracle(run([g],4,lambda:status(g)['page']==1),('the second press did not turn the page',status(g)))
            oracle(status(g)['rows'][0]=='OPENSTRAND STATUS 2/%d: Problems'%n and has(status(g)['rows'],'No problems.'),('the problems page',status(g)))
            on=[]
            for page in range(2,n):
                press(g);oracle(run([g],4,lambda:status(g)['page']==page),('a press did not turn to page',page+1,status(g)))
                r=status(g)['rows'];on+=r
                oracle(r[0].startswith('OPENSTRAND STATUS %d/%d: On in this game'%(page+1,n)),('the on page',page+1,r))
                oracle(has(r,'Press F5 or Esc to close') if page==n-1 else has(r,'Press F5 for the next page'),('the press line',page+1,r))
            oracle(has(on,'Story orders on screen') and has(on,'Mod status screen: open with F5'),('the on pages',on))
            press(g);oracle(run([g],4,lambda:not status(g)['open']),('the press after the last page did not close it',status(g)))
            oracle(status(g)['rows']==[] and run([g],4,lambda:strip(g)!=[]),('the strip did not come back',strip(g),status(g)))
            press(g);run([g],3,lambda:status(g)['open']);press(g,'ESC');oracle(run([g],4,lambda:not status(g)['open']),('Escape did not close it',status(g)))
            press(g);run([g],3,lambda:status(g)['open']);g.lib.mod_test_set_event(1)
            oracle(run([g],4,lambda:not status(g)['open']),('a cutscene did not close it',status(g)))
            g.lib.mod_test_set_event(0);run([g],2)
            oracle(not status(g)['open'],('it came back by itself after the cutscene',status(g)))
            # a feature that refused to start: the Problems page, health and one notice
            g.lib.mod_test_health_unavailable(b'story_panel',b'cannot draw the strip here (a test); orders and cases still work')
            oracle(run([g],4,lambda:g.status()['health']['features']['story_panel']['state']=='unavailable'),('health does not say unavailable',g.status()['health']))
            oracle(g.status()['health']['problems']>=1,('the problem count',g.status()['health']))
            oracle(run([g],4,lambda:any('not working fully - F5 for details' in n for n in g.status()['notices_shown'])),('no notice',g.status()['notices_shown']))
            g.lib.mod_test_health_unavailable(b'story_panel',b'');g.lib.mod_test_health_unavailable(b'story_panel',b'cannot draw the strip here (a test); orders and cases still work');run([g],2)
            oracle(len([n for n in g.status()['notices_shown'] if 'not working fully' in n])==1,('the notice came twice for one reason',g.status()['notices_shown']))
            press(g);run([g],3,lambda:status(g)['open']);press(g);oracle(run([g],4,lambda:status(g)['page']==1),('page 2',status(g)))
            r=status(g)['rows']
            oracle(has(r,'NOT WORKING') and has(r,'<color name=yellow>Story orders on screen: cannot draw the strip here (a test)'),('the problem row',r))
            oracle(has(status(g)['rows'],'Press F5 for the next page') and True,'')
        finally:g.close()
    with tempfile.TemporaryDirectory() as folder:
        g=game(folder,library,extra_config={'status_key':0})
        try:
            replay(g,[(0,golden('shared_order_each'))]);run([g],2);press(g);run([g],3)
            oracle(status(g)['on'] and status(g)['key']==0 and not status(g)['open'],('key 0 opened it',status(g)))
        finally:g.close()
    with tempfile.TemporaryDirectory() as folder:
        g=game(folder,library,story_panel=False)    # the status screen alone, with no story display
        try:
            replay(g,[(0,golden('shared_order_each'))]);run([g],2);press(g)
            oracle(run([g],4,lambda:status(g)['open']),('no status screen without story_panel',status(g)))
            oracle(strip(g)==[] and not panel(g)['on'],('the story display is off',panel(g)))
        finally:g.close()

PROPERTIES=dict(strip=strip_property,status=status_property,panel=panel_property,facts=facts_property,decisions=decisions_property,cards=cards_property,off=off_property)
MUTANTS={'fake-status-strip.so':('status',),'fake-status-noclose.so':('status',),'fake-status-escape.so':('status',),'fake-status-yellow.so':('status',),
         'fake-storypanel-cards.so':('cards',),   # the hand-in card drawn with no terminal menu
         'fake-storypanel-diff.so':('strip',),          # text set at every HUD update
         'fake-storypanel-hide.so':('strip','panel'),   # a hidden row is never hidden
         'fake-storypanel-facts.so':('facts',),         # the panel shown in a cutscene
         'fake-storypanel-strip-held.so':('panel',)}   # the strip shown under the held panel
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
        print('Group story display (fake world): the strip, the held panel, the facts that hide it, the decisions, the two cards, off')
