#!/usr/bin/env python3
"""Carrying another player (group_carry, H) and the help marker on him (group_signals), on a real catch or fall.

Two group-play copies (GroupRun, ep3-28h). s0 is brought down for real, with no flag injected:
GROUPCARRY_DOWN=catch (default): pullfree's catch recipe (GroupRun.catch: rain at the 668,252 BT area, s0 walks into
the gazers while s1 shadows him 2 m away, until VITALS says caught);
GROUPCARRY_DOWN=fall: deathphoto's fatal fall (placed 80 m up), then the Seam's revive key afterwards.
Then:
 1 help marker: s1's mod logs `SIGNALS help markers: N` (N >= 1) for s0, and its status `group_help` lists him with
   the caught (0x4843) or down (0x4844) tag; after he is up or free the count goes back to 0;
 2 carry: for up to 10 s, each try reads s1's porter and s1's drawn body of 201 (what H targets: the shown player's
   render position within 3 m), places s1 0.8 m beside that body when he is more than 1.5 m off, and presses H, until
   `CARRY asked to carry 201` (report carry_tries: each try's gap and the CARRY key line);
   both agree (`CARRY carrying 201` on s1, `CARRY carried by 202` on s0, `CARRY held at the back of 202 at X,Y,Z`);
   s0's porter is held by the player mover (porter+0xb0 -> +0x720 == 2) within 0.6 m of 0.35 m behind and 0.25 m
   above s1's porter along his facing (README "Carrying another player": carryplayer::backPlace);
 3 set down: s1 presses H again; s0 logs `CARRY let go at` and his mover state returns to 0.
The carried game accepts only while its porter is down or caught by its own reading AND in play, on foot, with the
hold ready (mod.cpp: receive(..., down, play && onFoot && carryHoldReady())). A fall's Down lasts (the dead bit until
the revive) but s0's game is then in its death and Seam sequence, not in play, so it answers 'cannot be held now':
the catch stays the default. A catch that ends before the accept ends it too; the report keeps both CARRY lines. Usage: [GROUPCARRY_DOWN=catch|fall] dskit smoke groupcarry TAG [--dry|--plan].
"""
import math
import os
import re
import sys
import time
import traceback
from feature_smoke import entry
entry('groupcarry', __doc__, __file__)
from group_play_smoke import GroupRun, until
import vehicles2_read as geometry

DOWN = os.environ.get('GROUPCARRY_DOWN', 'catch')
if DOWN not in ('catch', 'fall'): raise SystemExit('GROUPCARRY_DOWN must be catch or fall')
g = GroupRun('groupcarry', sys.argv[1], 47991)
runtime, mods, originals = g.runtime, g.mods, g.originals
check, ds, report = g.check, g.ds, g.report
HELP_TAGS = {0x4843: 'caught', 0x4844: 'down'}


def help_id_low(player):
    """hudmarkers.h helpId's low 48 bits: an FNV-1a of the player's id bytes (the tag is the high 16)."""
    h = 1469598103934665603
    for i in range(8): h = ((h ^ ((player >> (8 * i)) & 0xff)) * 1099511628211) & ((1 << 64) - 1)
    return h & 0xffffffffffff


def configure(c, slot):
    c.update(group_carry=True, group_signals=True)


def rider(slot):
    return runtime.reader(slot, 'vehicles2_read.py', 'rider')


def carry(help_mark):
    """s0 is down or caught now: the help marker on s1, then s1's H carries him, then sets him down."""
    marks = [len(g.log(s)) for s in (0, 1)]
    # H finds its target where s1's game DRAWS player 201 (carryplayer target(): the shown player's render
    # position within 3 m), and the BT grab drags s0 while a one-shot place completes (3.9 m). So, every try: read s1's
    # porter and s1's drawn body of 201 in one read, place s1 0.8 m beside that body if he is not within 1.5 m, H.
    bodies = re.findall(r'OTHERS BODY own body (0x[0-9a-f]+) made and parked', g.log(1))
    g.require('shown_body_known', bodies); body = bodies[-1]
    asked = None; tries = []; help = None; end = time.monotonic() + 10
    while not asked and time.monotonic() < end:
        r = runtime.reader(1, 'vehicles2_read.py', 'rider', body); shown = r['entities'].get(body) or {}
        row = dict(t=round(time.monotonic() - end + 10, 1))
        if 'pos' in shown:
            b = shown['pos']; row['gap_m'] = round(math.dist(r['pos'], b), 2)
            if row['gap_m'] > 1.5:
                ds(1, 'cmd', 'puppet.ride', 'place', f'{b[0] + 0.8:.2f}', f'{b[1]:.2f}', f'{b[2] + 0.3:.2f}', '180'); row['placed'] = True
        else: row['body'] = shown.get('error', 'unread')
        ds(1, 'pad', 'key H 150', 'wait 150')
        asked = until(lambda: re.search(r'CARRY asked to carry 201', g.log(1)[marks[1]:]), .4, .1)
        row['said'] = (re.findall(r'^CARRY (key: .*|asked to carry .*)$', g.log(1)[marks[1]:], re.M) or [''])[-1]
        tries.append(row)
        if help is None:   # the marker exists only while he is caught: sample it during the catch (read [] after it)
            entries = g.status(1).get('group_help') or []
            if entries: help = entries
    report['carry_tries'] = tries; report['help_status'] = help or []
    marker = until(lambda: re.search(r'SIGNALS help markers: [1-9]', g.log(1)[help_mark:]), 5, .2)
    check('help_marker_logged', marker)
    # group_help (mod_status): id, tag (0x4843 caught, 0x4844 down) and `at`, where s1 draws 201 (game axes).
    check('help_marker_on_s0', any(HELP_TAGS.get(m.get('tag')) and m.get('id', 0) & 0xffffffffffff == help_id_low(201) for m in help or []))
    g.require('carry_asked', asked)
    agreed = until(lambda: 'CARRY carrying 201' in g.log(1)[marks[1]:] and 'CARRY carried by 202' in g.log(0)[marks[0]:], 10, .3)
    report['carry_lines'] = [[l for l in g.log(s)[marks[s]:].splitlines() if l.startswith('CARRY')][-12:] for s in (0, 1)]
    g.require('carry_agreed', agreed)
    check('held_at_back_logged', until(lambda: re.search(r'CARRY held at the back of 202 at ', g.log(0)[marks[0]:]), 5, .2))
    held = until(lambda: (lambda r: r if r['mover_state'] == 2 else None)(rider(0)), 10, .5)
    check('held_by_mover', held)
    if held:
        back = geometry.point(rider(1), 0, -0.35, 0.25); now = rider(0)
        report['held_gap_m'] = round(math.dist(now['pos'], back), 3)
        check('held_at_back_within_0_6m', report['held_gap_m'] < .6)
    report['carry_status'] = [g.status(s).get('group_carry') for s in (0, 1)]
    mark = len(g.log(0)); ds(1, 'pad', 'key H 150', 'wait 500')
    check('set_down_let_go', until(lambda: 'CARRY let go at' in g.log(0)[mark:], 10, .3))
    check('mover_released', until(lambda: rider(0)['mover_state'] == 0, 10, .5))


try:
    g.setup(configure)
    g.require('carry_on', until(lambda: all('CARRY on (group play)' in g.log(s) for s in (0, 1)), 90, 2))   # 'CARRY hold ready' is logged lazily, at the first carry
    g.require('signals_on', all('SIGNALS on' in g.log(s) for s in (0, 1)))
    help_mark = len(g.log(1)); report['down'] = DOWN
    if DOWN == 'catch':
        g.catch(lambda: carry(help_mark))
    else:
        q = g.place(0); g.require('s0_position_known', q is not None)
        ds(0, 'cmd', 'puppet.ride', 'place', str(q[0]), str(q[1]), str(q[2] + 80), '0')
        g.require('s0_down', until(lambda: runtime.reader(0, 'groupstate.py', 'vitals')['dead'], 60, 1))
        landed = until(lambda: g.place(0), 10, 1) or q
        ds(1, 'cmd', 'puppet.ride', 'goto', str(landed[0] + 1.5), str(landed[1]), str(landed[2]))
        time.sleep(3)
        carry(help_mark)
        ds(0, 'pad', *os.environ.get('DEATHPHOTO_REVIVE_PAD', 'key LMB 5000;wait 1000').split(';'))
    check('help_marker_cleared', until(lambda: re.findall(r'SIGNALS help markers: (\d+)', g.log(1))[-1:] == ['0'], 120, 2))
    check('alive', all(ds(s, 'alive') == 'True' for s in (0, 1)))
except BaseException:
    g.ok = False; report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    sys.exit(g.finish())
