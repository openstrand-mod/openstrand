#!/usr/bin/env python3
"""What the game shows again and again, gone through by itself (mod/flow.h, docs/reference/features/veteran.md).

Steps:
 byhand   main order 1 handed in with everything off: the pages and scenes pressed away as a player does; what is left behind is kept
 byitself the same from the same save with skip_results and skip_scenes all: after the confirm no key is pressed at all; the same is left behind
Each step hands the same order in, so one run does one step (--steps byhand, then --steps byitself); the second compares with the first's file.
 camera   a BT area in the rain, walked up to with the game's own option at `every time` (the lab writes it): the scanner's scene comes; with
          skip_bt_camera it does not. On the save ep3-28h: PROBE_BASELINE=ep3-28h.
"""
import json, os, re, time, types
from pathlib import Path
import storyplay
from probekit import Probe, Stop

_text = (Path(__file__).resolve().parent / 'cutvote_smoke.py').read_text()   # its head: the save, the terminal and the readers of the same order, without its run
_head = dict(__name__='cutvote_head', __file__=__file__); exec(compile(_text[:_text.index('\nCHOSEN_RULE = ')], 'cutvote_smoke.py', 'exec'), _head); C = types.SimpleNamespace(**_head)

SEAM = 'flags=KnotSpace+PlayerDied'
SHOW = r'^(FLOW|CUTSCENE|UI state|PROGRESS|ORDER)'
KEPT = lambda p: Path(p.EV) / 'veteran-byhand.json'


def left(p):
    """The order's rows, the units, the cases carried, the like counters: what a hand-in leaves behind."""
    snap = C.parse_snapshot(p.reader('missions.py')); likes = p.reader('likes.py', p.reader('modbase.py', 'ds.exe').strip() or '0x140000000')
    return dict(order=C.order_view(snap, C.ORDER), next=C.order_view(snap, C.NEXT), units=snap['units'], carried=snap['carried'], likes=re.findall(r'(\+\w+) (-?\d+)', likes))


def flow(p, *words): p.command('lab: ' + ' '.join(words), 'puppet.environment', ['flow', *words], r'^FLOW lab', capture=SHOW, kind='native', stop=True)


def hand_in(p, by_itself, own=True):
    """own: the mod's own switches; False: they are off, and something else goes through it (probe_comfort.py)."""
    on = 'on' if by_itself and own else 'off'; flow(p, 'watch', 'on'); flow(p, 'results', on); flow(p, 'loading', on); flow(p, 'scenes', 'all' if on == 'on' else 'off')
    if p.dry: print('  (the terminal, Complete Order, then ' + ('no key at all' if by_itself else 'storydrive skip') + ' until he can walk)'); return {}, 0
    p.awake(); before = left(p); p.record('before', None, [json.dumps(before)], 'ok' if before['order']['progress'] and before['carried'] == [0, 1, 2, 3] else 'unexpected', stop=True)
    for _ in range(3):
        p.pad('awake', *C.WAKE); p.command('at the terminal', 'puppet.ride', ['place', *C.STANCE], r'^RIDE place', stop=False); p.sleep(1.5)
        p.pad('F at the terminal', 'key F 2000', 'wait 800')
        for _ in range(8):
            if 'TerminalOperation' in (p.ui_state() or ''): break
            time.sleep(1)
        else: continue
        break
    else: raise Stop('the terminal did not open')
    p.pad('to Complete Order', *C.OPEN_MORE); boxes = 0
    for i in range(14):
        if C.layer_count(p.ui_state() or '') == 1: p.pad('a box', 'tap ENTER', 'wait 600'); boxes += 1; continue
        if boxes or i >= 4: break
        p.sleep(1.5)
    p.shot('veteran-complete'); mark = p.mark(); p.pad('Complete Order', *C.CONFIRM); t0 = time.time(); seen = []; free = seam = back = None
    if by_itself:
        while time.time() - t0 < 600:
            ui = p.ui_state() or ''; key = re.sub(r'\d{4,}', '', ui)[:200]
            if not seen or seen[-1][1] != key: seen.append((round(time.time() - t0, 1), key)); p.shot(f'veteran-{len(seen):02d}') if len(seen) < 25 else None
            if SEAM in ui and 'Cutscene' not in ui and 'Pause' not in ui:   # the chain of this order ends in the Seam, where he moves himself
                seam = seam or time.time()
                if time.time() - seam > 5 and not back: back = round(seam - t0, 1); p.shot('veteran-seam'); p.pad('back to life', 'key F 4000')
                time.sleep(.7); continue
            busy = re.search(r'Cutscene|Result|TerminalOperation|Loading|loading|dialog=(?!none|unknown)|SystemPause|menu=(?!none|unknown|-)', ui)
            free = None if busy or not ui else free or time.time()
            if free and time.time() - free > 12: break
            time.sleep(.7)
    else:
        rc, text = storyplay.storydrive(p.game_tag or p.run_tag, 0, 'skip', '420', timeout=600); seen = [(0, text[-1500:])]
        if SEAM in text[-1500:]: back = round(time.time() - t0, 1); p.shot('veteran-seam'); p.pad('back to life', 'key F 4000'); rc, text = storyplay.storydrive(p.game_tag or p.run_tag, 0, 'skip', '420', timeout=600); seen.append((back, text[-1500:]))
        free = time.time()
    took = round((free or time.time()) - t0, 1); p.shot('veteran-after'); p.sleep(5); after = left(p)
    log = p.log()[mark:]; lines = [l for l in log.splitlines() if re.search(r'^(FLOW|CUTSCENE)', l)]
    p.record('what came', None, lines[:120], 'ok', took=took, seam_after=back, states=seen)
    good = bool(free) and not after['order']['progress'] and after['next']['under_way'] and not after['carried']
    p.record(f'handed in, free after {took} s', None, [json.dumps(after)], 'ok' if good else 'unexpected', before=before, after=after)
    return after, took


def byhand(p):
    after, took = hand_in(p, False)
    if not p.dry: KEPT(p).write_text(json.dumps(dict(after=after, took=took)))


def byitself(p, own=True):
    after, took = hand_in(p, True, own)
    if p.dry: return
    if not KEPT(p).exists(): p.record('compared with the one by hand', None, [], 'skipped', why='no run of byhand yet'); return
    hand = json.loads(KEPT(p).read_text()); same = json.loads(json.dumps(after)) == hand['after']
    p.record('the same is left behind', None, [json.dumps(hand['after']), json.dumps(after)], 'ok' if same else 'unexpected', by_hand_s=hand['took'], by_itself_s=took)


STEPS = [('byhand', 'native', 'order 1 handed in, pressed through as a player does', byhand), ('byitself', 'native', 'the same with no key after the confirm', byitself)]
def config(selected): return dict(puppet_probe=True, virtual_pad=True)
PROBE = Probe('veteran', __doc__, STEPS, os.environ.get('PROBE_BASELINE', 'ep1 --only autosave1'), config)
if __name__ == '__main__': raise SystemExit(PROBE.main())
