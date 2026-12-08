#!/usr/bin/env python3
"""The native hand-over prompt (mod config `handover_prompt`, with `group_handover`) between two real games.

Usage: dskit smoke handprompt TAG [--dry|--plan]. Needs the mod checkout
`feature interactprompt` (DS_MOD: mod/handprompt.cpp, the config key `handover_prompt`). Keyboard/mouse input only (the kit's
scripted keys are keyboard).

Two group-play copies (group_live.Live, ep3-28h, signed in, own account each; group_handover, handover_prompt, others_gear
and others_carry on as the handover smoke has them, case_ledger OFF so H is the offer flow). The crate is the handover
recipe's (the kit's `puppet.cargo create HASH`, a Resins crate about 2 m behind the porter at 1058,410 facing west, then the
game's own E pick-up). H is the mod's hand-over key (`key H 250`, as handover_smoke). The mod writes one log line per change
of the prompt: `HANDPROMPT shows giver NAME` / `taker NAME` / `withdraw NAME` / `none: WHY`; the status JSON has
`handover_prompt` {on, showing, last_refusal}. Stages:
 apart: s1 stands 20 m from s0 for the whole stage; s0 makes and picks up a crate and waits. Hard: no `HANDPROMPT shows giver`
   line in s0's log (the last state is none or no line), and the status says the prompt is on.
 near:  s1 is placed 2.5 m in front of s0, facing each other. Hard: s0 logs `HANDPROMPT shows giver Visiting Sam` within 15 s
   and the status handover_prompt.showing is true. Picture of s0 (`ds shot`), its HUD corner cropped for the record.
 offer: s0 presses H. Hard: s0 logs `HANDPROMPT shows withdraw` and s1 logs `HANDPROMPT shows taker Host Sam`, each within
   20 s. Picture of s1 (and its crop).
 take:  s1 presses H. Hard: the hand-over completes as in handover_smoke (s0 `HANDOVER handed`, s1 `HANDOVER received`; after
   s1 picks the crate at his feet up with E, s0 carries one Resins crate less and s1 one more), and both log `HANDPROMPT shows
   none` after the press. s1 may show giver again once he holds cargo with s0 near: recorded (observations
   `s1_after_take`, `s0_after_take`), never failed.
 clean: both games alive, no fault record, no `HANDPROMPT` line holding `refused` (which covers `cleanup refused`), and no
   `hook not installed` in either log.
Observations (never judged): the crops and pictures, the status JSON at each look, every HANDPROMPT line of both games, the
server's own hand-over record (GET /coop/handover).
Not known before the first run: the exact player name in each log line (the relay nickname Host Sam / Visiting Sam is
assumed, as handover_smoke's `from Host Sam`; a ` · N cases` suffix lives in the heading, not in the log line), whether a
log line for `none` is written at all before the first change (the apart check allows no line), whether s0 still holds
other eligible cargo after the hand-over (then s0 shows giver, not none: the take check would fail and say so), whether the
HUD crop region is right (the lower right of the window, 45-100 % across and 35-90 % down, is a guess: the crop file is
named in the report), and whether a shot of a covered window shows the HUD rows (shot uses PrintWindow).
"""
from feature_smoke import entry
entry('handprompt', __doc__, __file__)
import importlib.util
import os
import re
import time
import traceback
from group_live import Live, until, ALL_NAMES

live = Live('handprompt', __import__('sys').argv[1], 48022)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log
RESINS = 0x0782598d   # 125983117
Z = '143.63'
PICKUP = ['tap C', 'wait 1500', 'tap C', 'wait 2500', 'tap E 200', 'wait 3000']
GIVER, TAKER = ALL_NAMES[0], ALL_NAMES[1]   # s0 hands over to s1
HOME = (1058.0, 410.0)   # s0, facing west; the crate lands about 1060,410
SPOTS = (('1059.10', '410', '0'), ('1060.90', '410', '180'), ('1060', '409.10', '90'), ('1060', '410.90', '270'))
CROP = (0.45, 0.35, 1.0, 0.90)   # x0 y0 x1 y1 as fractions of the picture: the HUD's action corner (a guess)


def configure(c, slot):
    c.update(group_handover=True, handover_prompt=True, case_ledger=False, others_gear=True, others_carry=4)


def place(slot, x, y, heading):
    ds(slot, 'cmd', 'puppet.ride', 'place', '%.2f' % x, '%.2f' % y, Z, '%g' % heading)


def carried(slot):
    try: return {int(k): v for k, v in runtime.reader(slot, 'groupstate.py', 'carry').items()}
    except Exception: return {}


def status(slot):
    r = runtime.run(slot)
    return runtime.reader(slot, 'group_play_read.py', 'status', f"{r['created']:x}")['status'].get('handover_prompt', {})


def prompt_lines(slot, start=0):
    return re.findall(r'^HANDPROMPT [^\n]*', log(slot)[start:], re.M)


def shows(slot, state, start, name=None, secs=20):
    """The first `HANDPROMPT shows STATE [NAME]` line after START in a game's log, polled for SECS."""
    pattern = r'^HANDPROMPT shows %s%s' % (state, (' ' + re.escape(name)) if name else '')
    found = until(lambda: re.search(pattern, log(slot)[start:], re.M), secs, 1)
    return found.group(0) if found else None


def last_state(slot, start=0):
    lines = [l for l in prompt_lines(slot, start) if l.startswith('HANDPROMPT shows ')]
    return lines[-1] if lines else None


def picture(slot, name):
    """A picture of one game and its HUD corner cropped (for the record, never judged): {picture, crop}."""
    out = {}
    try:
        text = ds(slot, 'shot', name)
        out['picture'] = text[-200:]
        path = text.split()[-1]
        spec = importlib.util.spec_from_file_location('pngcrop', os.path.join(str(live.tools), 'pngcrop.py'))
        src = open(spec.origin).read().split('src,dst,x0')[0]; ns = {}; exec(src, ns)
        w, h, bpp, rows = ns['read'](path)
        x0, y0, x1, y1 = int(w * CROP[0]), int(h * CROP[1]), int(w * CROP[2]), int(h * CROP[3])
        crop = path[:-4] + '-hud.png'
        pixels = [b''.join(rows[y][x * bpp:x * bpp + 3] for x in range(x0, x1)) for y in range(y0, y1)]
        ns['write'](crop, x1 - x0, y1 - y0, pixels)
        out.update(crop=crop, size=[w, h], region=[x0, y0, x1, y1])
    except Exception as e:
        out['error'] = str(e)[-160:]
    return out


try:
    live.setup(configure)
    check('prompt_on_in_both', bool(until(lambda: all(status(s).get('on') for s in (0, 1)), 60, 2)))
    check('handover_on', bool(until(lambda: all('HANDOVER on' in log(s) for s in (0, 1)), 90)))
    live.require('both_see_each_other', until(lambda: all(re.search(r'OTHERS near 1 connected 1 bodies made 1 shown 1', log(s)) for s in (0, 1)), 60))
    base_carried = {s: carried(s).get(RESINS, 0) for s in (0, 1)}; report['carried_resins_at_start'] = base_carried

    with live.stage('apart'):
        # s1 stays where it starts (the terminal, about 5.8 m from HOME: beyond the 4 m reach). A place 20 m west killed
        # it (PlayerDied right after the place, off the platform).
        place(0, HOME[0], HOME[1], 180); time.sleep(12)
        mark0 = len(log(0))
        ds(0, 'cmd', 'puppet.cargo', 'create', str(RESINS))
        live.require('crate_made_s0', until(lambda: 'CARGO create id=' in log(0)[mark0:], 20))
        time.sleep(4)
        got = False
        for x, y, h in SPOTS:
            place(0, float(x), float(y), float(h)); time.sleep(3)
            ds(0, 'pad', *PICKUP)
            if until(lambda: carried(0).get(RESINS, 0) > base_carried[0], 8, 2): got = True; break
        live.require('s0_carries_crate', got)
        place(0, HOME[0], HOME[1], 180); time.sleep(15)
        report['apart_status_s0'] = status(0)
        report['apart_lines_s0'] = prompt_lines(0, mark0)[-6:]
        check('no_giver_rows_apart', shows(0, 'giver', mark0, secs=0) is None)
        report['apart_last_state_s0'] = last_state(0, mark0)

    with live.stage('near'):
        mark0, mark1 = len(log(0)), len(log(1))
        place(0, HOME[0], HOME[1], 180); place(1, HOME[0] - 2.5, HOME[1], 0)
        line = shows(0, 'giver', mark0, TAKER, 15)
        report['giver_line_s0'] = line
        check('giver_row_names_s1_in_15s', bool(line))
        check('status_showing', bool(until(lambda: status(0).get('showing') is True, 15, 1)))
        report['near_status_s0'] = status(0)
        report['near_picture_s0'] = picture(0, 'handprompt-near-s0')

    with live.stage('offer'):
        mark0, mark1 = len(log(0)), len(log(1))
        ds(0, 'pad', 'key H 250', 'wait 500')
        check('offered_s0', bool(until(lambda: re.search(r'^HANDOVER offer \w+ item \d+ \(record \d+\) to \w+', log(0)[mark0:], re.M), 20, 1)))
        check('withdraw_row_s0_in_20s', bool(shows(0, 'withdraw', mark0, secs=20)))
        taker = shows(1, 'taker', mark1, GIVER, 20)
        report['taker_line_s1'] = taker
        check('taker_row_names_s0_in_20s', bool(taker))
        report['offer_status'] = [status(0), status(1)]
        report['offer_picture_s1'] = picture(1, 'handprompt-offer-s1')

    with live.stage('take'):
        mark0, mark1 = len(log(0)), len(log(1))
        before = [carried(s) for s in (0, 1)]
        ds(1, 'pad', 'key H 250', 'wait 500')
        check('accepted_s1', bool(until(lambda: 'HANDOVER accepted ' in log(1)[mark1:], 20, 1)))
        check('handed_s0', bool(until(lambda: 'HANDOVER handed ' in log(0)[mark0:], 30, 1)))
        check('received_s1', bool(until(lambda: 'HANDOVER received ' in log(1)[mark1:], 30, 1)))
        # After the hand-over the offer rows go; what follows is not judged: on ep3-28h both still carry gear the hand-over may give
        # (PCCs, a ladder, an anchor), so either may show giver again while the other stands near.
        left = lambda slot, state: until(lambda: (lambda l: l if l and not l.startswith('HANDPROMPT shows ' + state) else None)(last_state(slot, mark0 if slot == 0 else mark1)), 20, 1)
        check('withdraw_row_gone_s0', bool(left(0, 'withdraw')))
        check('taker_row_gone_s1', bool(left(1, 'taker')))
        time.sleep(5)
        # The taker's case is a crate at his feet: the game's own E picks it up (as handover_smoke), then both loads are read.
        for _ in range(3):
            ds(1, 'pad', *PICKUP)
            if until(lambda: carried(1).get(RESINS, 0) > before[1].get(RESINS, 0), 8, 2): break
        check('crate_on_s1', carried(1).get(RESINS, 0) == before[1].get(RESINS, 0) + 1)
        check('s0_lost_one', carried(0).get(RESINS, 0) == before[0].get(RESINS, 0) - 1)
        time.sleep(8)
        report['s0_after_take'] = last_state(0, mark0)
        report['s1_after_take'] = last_state(1, mark1)
        report['s1_shows_giver_again'] = bool(shows(1, 'giver', mark1, secs=0))
        report['take_status'] = [status(0), status(1)]
        try: report['server_handover'] = live.http('GET', '/coop/handover?relay=' + format(201, '016x'), token=live.tokens[0], header='X-Coop-Token').get('mine', [])
        except Exception as e: report['server_handover'] = 'unread: ' + str(e)[-120:]

    with live.stage('clean'):
        for s in (0, 1):
            report['handprompt_lines_s%d' % s] = prompt_lines(s)[-16:]
            bad = [l for l in prompt_lines(s) if 'refused' in l]
            report['refusals_s%d' % s] = bad[:6]
            report['not_drawn_s%d' % s] = [l for l in prompt_lines(s) if 'still not drawn' in l][:3]
        check('no_handprompt_refusals', not any(report['refusals_s%d' % s] for s in (0, 1)))
        check('no_hook_not_installed', not any('hook not installed' in log(s) for s in (0, 1)))
        report['status_end'] = [status(0), status(1)]
        check('alive', live.alive())
        launches = runtime.started or [(s, runtime.active[s]) for s in live.slots]
        check('no_crash_records', all(runtime.no_faults(s, launches) for s in live.slots))
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
