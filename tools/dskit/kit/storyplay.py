#!/usr/bin/env python3
"""Story playthrough driver for a running trio (three games in group play).

Usage: storyplay.py TAG VERB [ARGS]   (TAG = the trio's tag; the launch tag is TAGa)
  ui                      the UI state line of every game
  esc                     Escape five times in every game (out of menus)
  leave                   every game out of the private room (the door's `1 Leave Private Room`, ledgerplaces' recipe)
  orders [SLOT]           the main orders with a state (storydrive orders, slot 0 by default)
  goals [SLOT]            the destinations the game offers (puppet.cargo goal 0)
  skip [SECONDS]          storydrive skip in every game at once (cutscenes, dialogs, loading), default 300 s
  stance SLOT X Y Z NAME  rings around a terminal's goal point until F opens it; kept in story-stances.json
  list SLOT NAME [ASIDE..]        open the terminal at stance NAME at its order list and leave it open (what is on offer)
  take SLOT NAME COUNT [ASIDE..]  take the first COUNT orders of the list at stance NAME (others moved aside)
  headout SLOT                    after Accept Order(s) by hand: equipment, preparation and 'Head out?' as take does them
  posttake SLOT NAME [ROWS]  take the first ROWS items of the MULE post at stance NAME onto the back
  pickup SLOT HASH  pick the ground record with item hash HASH up onto the back
  deliver SLOT NAME [ASIDE..]  hand in the carried order cargo at the terminal at stance NAME
  travel SLOT NAME  test travel to stance NAME (dropped in from 20 m above)
  recycle SLOT NAME [ASIDE..]  recycle all carried chiral crystals at NAME's terminal (order 8)
  fabricate SLOT NAME ITEM COUNT [ASIDE..]  fabricate COUNT of ITEM at NAME's terminal onto the back (order 15)
  equip SLOT DX DY [PAGE_TURNS]  weapon wheel: push the pointer DX DY and equip; PAGE_TURNS turns its pages
  catcher SLOT [MAX_THROWS]  hematic grenades at the nearest catcher until its life is 0 (btprobe, order 16)
  crystal SLOT X Y Z  collect the chiral crystal at X Y Z (a wcargo crystals row)
  area SLOT VERB [ARGS]   the game's own area change in one game (areachange.py: state, go AREA [noaccept], accept, stop); needs the
                          feature module (dskit reload)
  areas AREA [noaccept] [--slots 0,1,2]  the area change in every listed game at once (storysteps.py)
  trigger NAME [--slot N] [--followers 1,2] [--skip] [--dry]  a recipe of story-recipes.json: teleport to the arrival, wait for the load,
                          place Sam in the trigger volume, wait on a fact (`trigger order16`: the Port KC arrival cutscene); `recipes`, `show NAME`
  steps FILE [--slot N] [--dry]  the steps of a JSON file (storysteps.py: facts, wait_fact, area, place, hold, walk_in_trigger, cutscene_wait, skip)
  cutscene watch [SECONDS] | wait begin|end [SECONDS] | skip SLOT [HOLD_MS]  cutscene state of every game, waits, the skip hold
  devact SLOT VERB [ARGS] a lab dev action in one game (devact.py: faint, gameover, boots, goto, place, state, stop)
  census [SLOTS]          the actor census of every game and the match rates between them (actorcensus.py)
  shot NAME               a picture of every game
  cmd SLOT WORDS..        one mod command (ds.py cmd), the answer lines printed
Input goes through ds.py (pad.script, keys); a game is read from its own mod log. Nothing here completes an order by request.
"""
import json, re, subprocess, sys, time
from pathlib import Path

import smokelib, dsconfig

KIT = Path(__file__).resolve().parent
SLOTS = (0, 1, 2)


def ds(tag, slot, *words, timeout=120):
    """smokelib's ds_process with the story tools' order (TAG first) that raises on a failed command."""
    r = smokelib.ds_process(slot, tag, *words, timeout=timeout)
    if r.returncode:
        raise RuntimeError(f's{slot} ds.py {" ".join(map(str, words))}: rc {r.returncode}: {(r.stdout + r.stderr)[-400:]}')
    return r.stdout


def log(tag, slot):
    return _modlog(tag, slot)


def _modlog(tag, slot):
    """The whole mod log of that copy's game (smokelib.log_path), read again on ENOMEM from the Windows side."""
    import kitenv
    run = json.loads(smokelib.run_file(kitenv.N + '-live', tag, slot).read_text())
    p = smokelib.log_path(slot, run)
    for attempt in range(6):   # ENOMEM from the Windows side when the host is short of memory
        try:
            return p.read_text(errors='replace').replace('\r', '') if p and p.exists() else ''
        except OSError:
            if attempt == 5:
                raise
            time.sleep(5)


def ui(tag, slot, timeout=8):
    mark = len(_modlog(tag, slot))
    try:
        ds(tag, slot, 'cmd', 'puppet.ui', 'state', timeout=60)
    except RuntimeError as e:
        return 'NOT_TICKING' if 'pending' in str(e) else f'ERROR {e}'
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        m = re.findall(r'^UI state:[^\n]*', _modlog(tag, slot)[mark:], re.M)
        if m:
            return m[-1]
        time.sleep(0.5)
    return ''


def pad_done(tag, slot, lines, timeout=60):
    mark = len(_modlog(tag, slot))
    ds(tag, slot, 'pad', *lines)
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        # A `finished` before this script's own `started` belongs to the script before it (f2-saveflow3: the next keys then
        # cut this script short).
        text = _modlog(tag, slot)[mark:]
        began = re.search(r'PAD script started', text)
        m = re.search(r'PAD script (finished|FAILED|refused)[^\n]*', text[began.end():]) if began else \
            re.search(r'PAD script (FAILED|refused)[^\n]*', text)
        if m:
            return m.group(0)
        time.sleep(0.5)
    return f'no PAD line in {timeout} s'


def in_room(state):
    return 'PrivateRoom' in state


def leave_room(tag, slot, tries=30):
    """ledgerplaces_smoke.leave_room: the number keys act on what the room camera faces; only real mouse moves turn it.
    The view Sam is put in on entering already has the door on `1`, so that is tried before the first turn. Then turn
    -1400, then -100 a step and `tap 1` after each settled step; a Cutscene (the shower) is waited out. Returns the try that
    left, counted from 1 (0: none)."""
    if not in_room(ui(tag, slot)):
        return -1
    for n in range(1, tries + 2):
        if n > 1:
            ds(tag, slot, 'keys', 'focus', 'look:%d:0' % (-1500 if n == 2 else -100), 'wait:1500')
        pad_done(tag, slot, ['tap 1 200', 'wait 2500'], timeout=20)
        start, scene = time.monotonic(), False
        while time.monotonic() - start < 60:
            s = ui(tag, slot)
            if s and not in_room(s):
                return n
            if 'Subspace' in s or ('page=' in s and 'page=unknown' not in s):   # a 1 that hit the terminal, table or figures: back out
                pad_done(tag, slot, ['tap ESC 150', 'wait 900'] * 4, timeout=30)
                break
            if 'Cutscene' in s:
                scene = True
            elif scene or time.monotonic() - start > 3:
                break
            time.sleep(1)
    return 0


def storydrive(tag, slot, *words, timeout=900):
    r = subprocess.run(['python3', '-B', str(KIT / 'storydrive.py'), str(slot), tag, *map(str, words)], capture_output=True, text=True, timeout=timeout)
    return r.returncode, r.stdout + r.stderr


STANCES = dsconfig.STATE / 'story-stances.json'


def stances():
    return json.loads(STANCES.read_text()) if STANCES.exists() else {}


def wait_ui(tag, slot, pred, secs):
    end = time.monotonic() + secs
    while time.monotonic() < end:
        st = ui(tag, slot)
        if pred(st):
            return st
        time.sleep(1)
    return ''


def find_stance(tag, slot, x, y, z, name):
    """Rings around a terminal's goal point (storycases' stance stage: 1.4, 2.2, 1.9 m, eight points each, facing the
    point); the first place where F opens the terminal (TerminalOperation) is kept in story-stances.json under NAME."""
    import math
    known = stances().get(name)
    tries = ([tuple(known['stance'])] if known else [])
    for r in (1.4, 2.2, 1.9, 3.0):
        for k in range(8):
            a = 2 * math.pi * k / 8
            px, py = x + r * math.cos(a), y + r * math.sin(a)
            heading = (math.degrees(math.atan2(y - py, x - px))) % 360
            tries.append((round(px, 2), round(py, 2), round(z + 0.1, 2), round(heading)))
    pad_done(tag, slot, WAKE, timeout=30)
    for n, (px, py, pz, h) in enumerate(tries, 1):
        stand_up(tag, slot)   # a sitting Sam takes F as a massage or a nap
        ds(tag, slot, 'cmd', 'puppet.ride', 'place', px, py, pz, h); time.sleep(3)
        pad_done(tag, slot, ['key F 2000', 'wait 800'], timeout=30)
        st = wait_ui(tag, slot, lambda s: 'TerminalOperation' in s, 8)
        if st:
            d = stances(); d[name] = dict(goal=[x, y, z], stance=[px, py, pz, h], found=time.strftime('%Y-%m-%d %H:%M'), tries=n)
            STANCES.write_text(json.dumps(d, indent=1)); return (px, py, pz, h), n, st
        to_gameplay(tag, slot)   # a blind ESC opened the pause menu, and the next try pressed F in there
    return None, len(tries), ui(tag, slot)


# Wakes a game's input without moving Sam: C toggles crouch, and at a place where Sam already crouches (after a place) a
# second C sits him down to rest so only the camera is nudged.
WAKE = ['mouse 300 0 200', 'wait 300', 'mouse -300 0 200', 'wait 800']


def record_of(tag, slot, hashhex):
    """The `wcargo census used` row of a record with item hash HASHHEX (e.g. 0x7aa35677) as a dict, or None: one on the ground before one
    somebody carries. HASHHEX:HANDLE means that one record (the row's `handle`), where several have the item."""
    hashhex, _, handle = hashhex.partition(':')
    r = subprocess.run([sys.executable, '-B', str(KIT / 'worldcargo_live1.py'), tag, '--run-tag', tag, 'send', str(slot), 'wcargo', 'census', 'used'],
                       capture_output=True, text=True, timeout=300)
    if r.returncode:   # a census that failed is no 'not found'
        raise RuntimeError(f's{slot} cargo census: rc {r.returncode}: {(r.stdout + r.stderr)[-400:]}')
    rows = [dict(kv.split('=', 1) for kv in line.split() if '=' in kv)
            for line in r.stdout.splitlines() if 'row=rec ' in line and f'hash={hashhex} ' in line]
    rows = [row for row in rows if not handle or row.get('handle') == handle]
    return next((row for row in rows if row.get('loc') == '1'), rows[0] if rows else None)


def pickup(tag, slot, hashhex, aside=(), log=print):
    """Picks a cargo record lying on the ground (loc=1) up onto the back: Sam 1.2 m north of it facing south, E held
    ('Carry on Back'), from several sides. Returns the record's row after the tries (loc=2 carrier=1: on the back). With
    two cases together E takes the one in front: check which one moved."""
    r = record_of(tag, slot, hashhex)
    if not r:
        return {'found': False}
    if r.get('loc') != '1':
        return {'found': True, 'loc': r.get('loc'), 'carrier': r.get('carrier'), 'note': 'not on the ground'}
    x, y, z = (float(v) for v in r['at'].split(','))
    # The record's place is where the case was put. When the area around it loads the case settles, up to some metres
    # off: go there first (held in place while the ground streams in), then read where it lies now, again before every try.
    hold(tag, slot, (x, y, z + 0.2, 180), 6)
    r = record_of(tag, slot, hashhex) or r
    for other in aside:   # another Sam on the case turns E into his 'Hand Over Cargo' prompt
        ds(tag, other, 'cmd', 'puppet.ride', 'place', x + 4 + other, y + 3, z, 180)
    # Where Sam stands and faces: right on the case first (the pick-up that worked), then 1.2 m off on four sides.
    # A heading does not always turn him to the case (placed north facing 180, the case was behind him), so every
    # side is tried until the record leaves the ground.
    tries = [(0, 0.15, 180), (0, 1.2, 180), (0, -1.2, 0), (1.2, 0, 270), (-1.2, 0, 90), (1.2, 0, 90), (-1.2, 0, 270)]
    for dx, dy, h in tries:
        x, y, z = (float(v) for v in r['at'].split(','))
        stand_up(tag, slot)   # an asleep Sam has no 'Carry on Back' prompt
        ds(tag, slot, 'cmd', 'puppet.ride', 'place', x + dx, y + dy, z, h); time.sleep(2.5)
        stand_up(tag, slot)
        pad_done(tag, slot, ['wait 1500', 'key E 1500', 'wait 4000'], timeout=40)   # plain E: the WAKE nudge can turn the prompt away
        r = record_of(tag, slot, hashhex) or {}
        if r.get('loc') != '1':   # on somebody's back, or no longer there
            break
    return {'found': True, 'loc': r.get('loc'), 'carrier': r.get('carrier'), 'on_back': r.get('loc') == '2' and r.get('carrier') == '1'}


def resting(tag, slot):
    """True when the mod's last REST line says this porter sits or sleeps (the game's Is_TakeABreak: an idle Sam sits
    down and falls asleep by himself, and then F does not reach a terminal)."""
    m = re.findall(r'^REST this porter (sits down to rest|is up again)', _modlog(tag, slot), re.M)
    return bool(m) and m[-1].startswith('sits')


def stand_up(tag, slot, tries=3):
    """C while resting: asleep -> 'Wake Up' (sitting), sitting -> 'Stand Up'. Never pressed when standing (C sits down)."""
    for _ in range(tries):
        if not resting(tag, slot):
            return True
        pad_done(tag, slot, ['tap C 120', 'wait 4500'], timeout=30)
    return not resting(tag, slot)


def travel(tag, slot, name, hold_s=30):
    """Test travel to stance NAME (teleport travel is a test aid). Sam is placed on the stance again and again (every 0.4 s
    for HOLD_S seconds) while the ground streams in, so he never falls far: a far place lands before the ground is there
    and falls through (a MULE camp); a landing from 20-40 m spills the cargo off his back,
    and a hold 6 m above an underground terminal left it in the ceiling Wakes a resting Sam first."""
    hold(tag, slot, stances()[name]['stance'], hold_s)


def hold(tag, slot, place, hold_s):
    """Places Sam at PLACE (x, y, z, heading) again and again for HOLD_S seconds; see travel."""
    stand_up(tag, slot)
    end = time.time() + hold_s
    while time.time() < end:
        ds(tag, slot, 'cmd', 'puppet.ride', 'place', *place); time.sleep(0.4)
    pad_done(tag, slot, ['wait 3000'], timeout=30)


def open_terminal(tag, slot, name, aside=()):
    """Opens the terminal at stance NAME (others in ASIDE moved 4 m off) and waits for its main menu (a hologram briefing
    may run first). Returns the UI line or ''. A press that missed the terminal is never followed by menu keys: in
    gameplay DOWN sits Sam down."""
    st = stances()[name]['stance']
    for other in aside:
        ds(tag, other, 'cmd', 'puppet.ride', 'place', st[0] + 4 + other, st[1] + 3, st[2], st[3])
    for attempt in range(3):
        stand_up(tag, slot)
        ds(tag, slot, 'cmd', 'puppet.ride', 'place', *st); time.sleep(3)
        pad_done(tag, slot, WAKE + ['key F 2000', 'wait 800'], timeout=30)
        if wait_ui(tag, slot, lambda s: 'TerminalOperation' in s, 10):
            break
        pad_done(tag, slot, ['key W 250', 'wait 1500'], timeout=20)   # a step, then placed again (never C: a standing Sam sits down)
    else:
        return ''
    menu = wait_ui(tag, slot, lambda s: 'ui_device_menu_view' in s, 180)
    time.sleep(3)
    return menu


def to_handover(tag, slot, limit=10):
    """After the Make Delivery click: ENTER on 'Deliver Requested Cargo' (second menu, index 0) until the hand-in summary
    (menu=HandOver) is up; a voiced line can eat a press. Answers 'no cargo' dialogs with OK. Returns the
    state reached."""
    for _ in range(limit):
        line = ui(tag, slot)
        menu, focus, dialog = _field(line, 'menu'), _field(line, 'focus'), _field(line, 'dialog')
        if menu == 'HandOver':
            return 'handover'
        if 'There is no cargo that can be delivered' in line:
            pad_done(tag, slot, ['tap ENTER', 'wait 2000'], timeout=20); return 'no_cargo'
        if menu == 'Delivery' and dialog == 'none' and 'second_menu#0' in focus:
            pad_done(tag, slot, ['tap ENTER', 'wait 5000'], timeout=30)
        elif menu == 'Delivery' and dialog == 'none' and 'first_menu' in focus:
            pad_done(tag, slot, ['point 0.234 0.293 1200 LMB', 'wait 2500'], timeout=30)
        else:
            pad_done(tag, slot, ['wait 3000'], timeout=20)
    return 'not_reached'


def deliver(tag, slot, name, aside=(), log=print):
    """Delivers the order cargo carried at the terminal at stance NAME: Make Delivery is a click (keys depend on where the
    focus starts), ENTER on 'Deliver Requested Cargo', Confirm (a click), then the scenes and the Results page skipped."""
    out = {}
    menu = open_terminal(tag, slot, name, aside)
    out['menu'] = bool(menu)
    if not menu:
        ds(tag, slot, 'shot', f'deliver-nomenu-s{slot}'); return out
    pad_done(tag, slot, ['point 0.234 0.293 1200 LMB', 'wait 2500'], timeout=30)
    out['handover'] = to_handover(tag, slot)
    rc, txt = storydrive(tag, slot, 'skip', '420', timeout=620)   # storydrive kind 'handover' clicks Next
    out['skip'] = txt.strip().splitlines()[-1][:200] if txt.strip() else rc
    return out


def crystals_near(tag, slot, radius):
    """`wcargo crystals near R`: the crystal rows as dicts and the end row."""
    out = subprocess.run([sys.executable, '-B', str(KIT / 'worldcargo_live1.py'), tag, 'send', str(slot), 'wcargo', 'crystals', 'near', str(radius)],
                         capture_output=True, text=True, timeout=300).stdout
    rows, end = [], {}
    for line in out.splitlines():
        kv = dict(t.split('=', 1) for t in line.split() if '=' in t)
        if 'row=crystal' in line:
            rows.append(kv)
        elif 'row=end' in line:
            end = kv
    return rows, end


def crystal(tag, slot, x, y, z, tries=3):
    """Collects the crystal at X Y Z (a `wcargo crystals` row): Sam placed 1.2 m off (twice: the first place streams the
    spot in), F held 2.5 s ('Pick Up'); done when the end row's gone= count rises. A crystal gets its entity only with a
    porter within a few metres (flags 0x100001,, vtable 0x3d04050)."""
    before = int(crystals_near(tag, slot, 8)[1].get('gone', 0))
    for attempt in range(tries):
        for _ in range(2 if attempt == 0 else 1):
            stand_up(tag, slot)   # an idle Sam sits and sleeps; asleep he has no 'Pick Up' prompt (order 15)
            ds(tag, slot, 'cmd', 'puppet.ride', 'place', x, y + 1.2, z + 0.7, 180); time.sleep(4)
        stand_up(tag, slot)
        pad_done(tag, slot, ['wait 2000', 'key F 2500', 'wait 3000'], timeout=40)
        if int(crystals_near(tag, slot, 8)[1].get('gone', 0)) > before:
            return {'collected': True, 'tries': attempt + 1}
    return {'collected': False, 'tries': tries}


def recycle_crystals(tag, slot, name, aside=()):
    """Order 8 ('Recycle chiral crystals at the DC'): Recycle (a click), the crystals row (the only one), the amount dialog
    raised to all with D held, Confirm (a click), then the reward screen and the hologram talk (storydrive skip)."""
    if not open_terminal(tag, slot, name, aside):
        return {'ok': False, 'why': 'terminal did not open', 'ui': ui(tag, slot)}
    # Order 15: once the order's crystals are carried the terminal opens on a dialog "Recycle the chiral crystals
    # to complete the order '...'|OK|Cancel"; OK closes it and leaves the first menu (the Recycle row is still needed).
    for _ in range(3):
        line = ui(tag, slot)
        if 'dialogtext="Recycle the chiral crystals to complete' not in line:
            break
        pad_done(tag, slot, ['tap ENTER 150', 'wait 3000'], timeout=20)
    # Recycle found by its focus text: the rows move ('Claim Materials' appeared above Recycle after order 8, and
    # the old click at 0.375 opened Claim Materials' 400-crystal dialog).
    for _ in range(12):
        line = ui(tag, slot)
        if re.search(r'focus=itm_delivery_first_menu#\d+ text="[^"]*\|Recycle\|', line):
            break
        pad_done(tag, slot, ['tap DOWN 150', 'wait 900'], timeout=20)
    else:
        return {'ok': False, 'why': 'no Recycle row in the terminal menu', 'ui': line}
    pad_done(tag, slot, ['tap ENTER 150', 'wait 4000'], timeout=30)
    # Order 15: the first Recycle opens a tutorial page (ENTER), and with other cargo carried the crystals are the
    # last row of the list, so the focus walks DOWN until its text names them.
    for _ in range(4):
        line = ui(tag, slot)
        if 'tutorial' not in line:
            break
        pad_done(tag, slot, ['tap ENTER 150', 'wait 2500'], timeout=20)
    for _ in range(30):
        m = re.search(r'focus=\S+ text="([^"]*)', line)
        if m and 'Chiral Crystals' in m.group(1):
            break
        pad_done(tag, slot, ['tap DOWN 150', 'wait 700'], timeout=20)
        line = ui(tag, slot)
    else:
        return {'ok': False, 'why': 'no crystals row on Recycle', 'ui': line}
    pad_done(tag, slot, ['tap ENTER', 'wait 3000', 'key D 2500', 'wait 1000', 'tap ENTER', 'wait 3000',
                         'point 0.234 0.803 1500 LMB', 'wait 6000'], timeout=60)
    rc, txt = storydrive(tag, slot, 'skip', '420', timeout=620)
    return {'ok': rc == 0, 'skip': txt.strip().splitlines()[-1][:200] if txt.strip() else rc}


# ---------------------------------------------------------------- fabricate (order 15)

def _focus_tail(line):
    """The UI line from ` focus=` on (focus and dialog fields), or ''."""
    return line[line.find(' focus='):] if ' focus=' in line else ''


def _focus_text(line):
    """The focused element's `text="..."` (its shown texts joined by `|`), or ''."""
    m = re.search(r'text="([^"]*)"', _focus_tail(line))
    return m.group(1) if m else ''


def _wish_count(line):
    """The quantity in the Fabricate dialog, or None: the game shows focus=pnl_wish_menu_select_item_detail_order_counter#5
    text="4" and dialogtext="How many do you require?|10.0<TS>kg|4|Total"; it starts at 1."""
    m = re.search(r'focus=pnl_wish_menu_select_item_detail_order_counter#\d+ text="(\d+)"', line)
    if m:
        return int(m.group(1))
    m = re.search(r'dialogtext="How many do you require\?\|[^"|]*\|(\d+)\|Total"', line)
    return int(m.group(1)) if m else None


CATALOG_ROW = 'grd_cel_wish_menu_catalog_list_item'
CATALOG_TABS = 12    # E: a bounded full cycle of the catalog's tabs
CATALOG_ROWS = 24    # DOWN: rows read from one tab before the walk moves on


def catalog_row(line):
    """(index, shown text) of the focused Fabricate catalog row, or None.

    Live terminal lines name the row and its row index: focus=grd_cel_wish_menu_catalog_list_item#0
    text="Bola Gun (Lv. 1)|32|32|80". DOWN moves the same widget down its rows (seen live in the cuff-link catalog:
    #0 Blood Bag, #1 Bridges Boots (Lv. 1), #2 Hematic Grenade (Lv. 1))."""
    match = re.search(r'focus=%s#(\d+) text="([^"]*)"' % CATALOG_ROW, line or '')
    if not match:
        return None
    return int(match.group(1)), match.group(2)


def catalog_select(read_ui, send_pad, item, *, exact_item=False, max_tabs=CATALOG_TABS, max_rows=CATALOG_ROWS):
    """Select ITEM in an already open Fabricate catalog: E switches tabs, DOWN walks the focused tab's rows.

    Each tab opens on its first row (live 2026-12-12 at the Lake Knot terminal: Ladder, Bridges Boots (Lv. 1),
    Bola Gun (Lv. 1), Floating Carrier (Lv. 1)). A tab is only exhausted after every row has been read, because the
    exact item is not always the first row: once the save had unlocked the Bola Gun, Hematic Grenade (Lv. 1) no longer
    held the Weapons tab's first focus. A tutorial page over the catalog is answered with ENTER.

    READ_UI returns the current `UI state:` line; SEND_PAD(lines, timeout) runs a pad script and returns its result.
    Bounded by max_tabs tabs and max_rows rows each; the walk stops on a repeated tab-first row (a full cycle) and on a
    row focus that wrapped back to the tab's first row. Returns dict(ok, why, ui, tab, index, row, tabs): TABS records
    each tab's first row and every row read from it, so a failed walk names the tabs and rows it actually saw."""
    tabs, first_rows, line = [], set(), ''
    for tab in range(max_tabs):
        for _ in range(6):
            line = read_ui() or ''
            if not _field(line, 'focus').startswith('pnl_wish_menu_tutorial_ok_button'):
                break
            send_pad(['tap ENTER 150', 'wait 2500'], 30)
        row = catalog_row(line)
        if row is None:
            return dict(ok=False, why='no Fabricate catalog row', ui=line, tabs=tabs)
        first = row[1].split('|', 1)[0].strip()
        key = row[1].casefold() or '#%d' % tab
        if key in first_rows:
            return dict(ok=False, why=f'no catalog tab names {item}', ui=line, tabs=tabs)
        first_rows.add(key)
        seen = []
        for _ in range(max_rows):
            row = catalog_row(line)
            if row is None:
                break   # the focus left the row list after its last row: this tab is done
            index, text = row
            seen_text = text.split('|', 1)[0].strip()
            matches = (seen_text.casefold() == item.casefold() if exact_item
                       else item.casefold() in text.casefold())
            if matches:
                tabs.append(dict(first=first, rows=seen + [seen_text]))
                return dict(ok=True, tab=tab, first=first, index=index, row=seen_text, ui=line, tabs=tabs)
            if seen and index == 0 and seen_text.casefold() == first.casefold():
                break   # DOWN wrapped back to the tab's first row: this tab is done
            seen.append(seen_text)
            send_pad(['tap DOWN 150', 'wait 500'], 20)
            line = read_ui() or ''
        tabs.append(dict(first=first, rows=seen))
        send_pad(['tap E', 'wait 2000'], 20)
        line = read_ui() or ''
    return dict(ok=False, why=f'no catalog tab names {item}', ui=line, tabs=tabs)


def fabricate(tag, slot, name, item, count=1, aside=(), *, terminal_menu=None, exact_item=False):
    """Fabricates COUNT of ITEM at the terminal at stance NAME and puts every case on the back (order 15's hematic
    grenades). The rows move, so the Fabricate row is found by its focus text (first_menu#10 text="Use chiral printing to
    fabricate equipment and other items.|..."). catalog_select then walks the catalog's tabs and their rows and selects
    ITEM ("Hematic Grenade (Lv. 1)|4|4|4"; the Weapons tab has it, not always at its first row). ENTER opens 'How many
    do you require?', which starts at 1 and D/A raises/lowers it one a press; ENTER leaves the dialog, Confirm is a
    click at 0.278,0.807 and the product info dialog's OK answers to ENTER. The cases arrive on the Baggage page with
    'Carry on Back' focused: one ENTER carries each (the next item's action list takes the focus). The row under the
    list is Confirm (click 0.234,0.803), then the terminal is left. Other porters in ASIDE are moved off first. Returns
    what happened, including the catalog tabs and rows read."""
    out = {'item': item, 'count': int(count)}
    if int(count) < 1:
        out.update(ok=False, why='COUNT must be at least 1'); return out
    menu = open_terminal(tag, slot, name, aside) if terminal_menu is None else terminal_menu
    out['menu'] = bool(menu)
    if not menu:
        ds(tag, slot, 'shot', f'fabricate-nomenu-s{slot}')
        out.update(ok=False, why='terminal did not open', ui=ui(tag, slot)); return out
    line = ''
    for _ in range(16):
        line = ui(tag, slot)
        if 'Use chiral printing' in _focus_tail(line):
            break
        pad_done(tag, slot, ['tap DOWN', 'wait 900'], timeout=20)
    else:
        out.update(ok=False, why='no Fabricate row in the terminal menu', ui=line); return out
    pad_done(tag, slot, ['tap ENTER', 'wait 4000'], timeout=30)
    # The catalog (menu=Wish), or on a first visit its tutorial page whose OK has the focus (order 15).
    for _ in range(20):
        line = ui(tag, slot)
        if _field(line, 'focus').startswith(('pnl_wish_menu_tutorial_ok_button', 'pnl_tutorial_dialogue')):   # or a new thing's card
            pad_done(tag, slot, ['tap ENTER 150', 'wait 2500'], timeout=30); continue
        if 'focus=grd_cel_wish_menu_catalog_list_item' in line:
            break
        pad_done(tag, slot, ['wait 2000'], timeout=20)
    else:
        out.update(ok=False, why='no Fabricate catalog', ui=line); return out
    picked = catalog_select(lambda: ui(tag, slot),
                            lambda lines, timeout=60: pad_done(tag, slot, lines, timeout=timeout),
                            item, exact_item=exact_item)
    out['catalog'] = dict(ok=picked['ok'], why=picked.get('why', ''), tab=picked.get('tab'),
                          index=picked.get('index'), row=picked.get('row'), tabs=picked.get('tabs', []))
    if not picked['ok']:
        out.update(ok=False, why=picked['why'], ui=picked.get('ui', line)); return out
    line = picked['ui']
    pad_done(tag, slot, ['tap ENTER', 'wait 3000'], timeout=30)   # the quantity dialog
    for _ in range(10):
        line = ui(tag, slot)
        if _wish_count(line) is not None:
            break
        pad_done(tag, slot, ['wait 1500'], timeout=20)
    else:
        out.update(ok=False, why='no quantity dialog', ui=line); return out
    for _ in range(abs(int(count) - 1) * 3 + 12):
        line = ui(tag, slot)
        have = _wish_count(line)
        if have is None:
            pad_done(tag, slot, ['wait 1000'], timeout=20); continue
        if have == int(count):
            break
        pad_done(tag, slot, [f'tap {"D" if have < int(count) else "A"}', 'wait 1200'], timeout=20)
    else:
        out.update(ok=False, why=f'quantity stayed at {_wish_count(line)} (asked {count})', ui=line); return out
    # ENTER leaves the dialog; the Confirm screen follows (a catalog line shows in between).
    pad_done(tag, slot, ['tap ENTER', 'wait 4000'], timeout=30)
    for _ in range(6):
        line = ui(tag, slot)
        if 'pnl_wish_menu_accept' in line or 'pnl_wish_product_info_dialog' in line or 'menu=Baggage' in line:
            break
        pad_done(tag, slot, ['tap ENTER', 'wait 3000'], timeout=30)
    if 'menu=Baggage' not in line:
        pad_done(tag, slot, ['point 0.278 0.807 1200 LMB', 'wait 5000'], timeout=40)   # Confirm
    # The product info dialog's OK answers to ENTER.
    for _ in range(8):
        line = ui(tag, slot)
        if 'menu=Baggage' in line:
            break
        if 'pnl_wish_product_info_dialog' in line:
            pad_done(tag, slot, ['tap ENTER', 'wait 3000'], timeout=30)
        elif 'pnl_wish_menu_accept' in line:
            pad_done(tag, slot, ['point 0.278 0.807 1200 LMB', 'wait 4000'], timeout=30)
        else:
            pad_done(tag, slot, ['wait 2000'], timeout=20)
    else:
        out.update(ok=False, why='product info did not close', ui=line); return out
    # Baggage page: 'Carry on Back' focused, one ENTER per case (the next case's action list takes the focus).
    for _ in range(8):
        line = ui(tag, slot)
        if 'Carry on Back' in _focus_tail(line):
            break
        if 'itm_baggage_menu_list_item' in _focus_tail(line) or 'lst_baggage_menu_list' in _focus_tail(line):
            pad_done(tag, slot, ['tap ENTER', 'wait 2500'], timeout=30)
        else:
            pad_done(tag, slot, ['wait 1500'], timeout=20)
    line = ui(tag, slot)
    if 'menu=Baggage' not in line:
        out.update(ok=False, why='Baggage page did not open', ui=line); return out
    pad_done(tag, slot, ['wait 1500'] + ['tap ENTER', 'wait 3500'] * int(count)
             + ['point 0.234 0.803 1500 LMB', 'wait 6000'], timeout=90 + 10 * int(count))
    to_gameplay(tag, slot)
    out.update(ok=True, carried=int(count), ui=ui(tag, slot))
    return out


# ---------------------------------------------------------------- catcher (order 16)

def btprobe(tag, slot, timeout=8):
    """The nearest catcher's `btprobe list` row as a dict, or None: run `puppet.cargo btprobe list` and read the last
    BTPROBE row=bt kind=catcher before row=end from the mod log (kind=catcher ... dist= life=; life 100 -> 0, a hit
    near it takes ~17). The list holds the BTs within the probe's near range, nearest first."""
    mark = len(_modlog(tag, slot))
    ds(tag, slot, 'cmd', 'puppet.cargo', 'btprobe', 'list')
    end, lines = time.monotonic() + timeout, []
    while time.monotonic() < end:
        lines = _modlog(tag, slot)[mark:].splitlines()
        if any('BTPROBE row=end' in l for l in lines):
            break
        time.sleep(0.5)
    rows = [dict(re.findall(r'(\w+)=(\S+)', l)) for l in lines if 'BTPROBE row=bt ' in l and 'kind=catcher' in l]
    return rows[-1] if rows else None


# The weapon wheel reads the pointer pushed by a held key step's mouse: a separate mouse or point step does not move the
# selection, and the selection angle comes out steeper than the push (3000,-2450 picked the 12-1
# o'clock slot, 3000,-1100 the 1-2). The catcher's ring moves as cargo changes; these four pushes re-found the grenades.
CATCHER_WHEEL_DIRS = ((-1500, -3000), (-1500, 3000), (1500, 3000), (-3000, 0))
CATCHER_NEAR = 7.0   # a hit lands at dist < ~6 m (about 17 life a throw)


def equip(tag, slot, dx, dy, page_turns=0):
    """Pushes the weapon wheel's pointer DX DY and equips the slot under it (the wheel recipe found live: `key 1 1000`,
    `key 1 2000 mouse DX DY`, `key 1+LMB 300 mouse DX DY` equips, `key 1 300 mouse DX DY`; releasing alone does not
    equip). PAGE_TURNS presses `wheel 1 300 N` while the wheel is open to change pages (page 2 has the grenades). DX is
    right, DY down. Returns the pad script's result."""
    steps = ['key 1 1000']
    if page_turns:
        steps.append(f'wheel 1 300 {int(page_turns)}')
    push = f'mouse {int(dx)} {int(dy)}'
    steps += [f'key 1 2000 {push}', f'key 1+LMB 300 {push}', f'key 1 300 {push}', 'wait 1500']
    return pad_done(tag, slot, steps, timeout=40)


def bt_text(runtime, slot):
    """bt.py's text for one copy: `active areas N`, gazers, catcher records (no JSON, so not runtime.reader)."""
    tool = subprocess.check_output(['wslpath', '-w', str(runtime.tools / 'bt.py')], text=True).strip()
    return subprocess.run([*__import__('kitenv').WINPY, tool, str(runtime.run(slot)['pid'])],
                          capture_output=True, text=True, errors='replace', timeout=90).stdout


def search_walk(tag, slot, detector, out):
    """One blind search step (W 600) with a stuck check: the porter's place from the presence log before and after (obstacle_walk's
    StuckDetector, no rays); when W hardly moved him (under 0.3 m over 2 s of samples) he steps back (S) and the camera turns, and
    out['stuck_searches'] counts it. Without a readable place it is the plain step."""
    def pose():
        try:
            ow = __import__('obstacle_walk'); return ow.read_pose(ow.presence_file(slot, tag))
        except Exception:
            return None
    p = pose()
    if p: detector.add(time.monotonic(), p[0], p[1], True)
    pad_done(tag, slot, ['key W 600', 'wait 4000'], timeout=20)
    p = pose()
    if p:
        detector.add(time.monotonic(), p[0], p[1], True)
        if detector.stuck():
            out['stuck_searches'] = out.get('stuck_searches', 0) + 1; out['stuck_at'] = [round(p[0], 1), round(p[1], 1)]
            detector.reset()
            pad_done(tag, slot, ['key S 800', 'wait 300', 'mouse 900 0 300', 'wait 500'], timeout=20)


def catcher(tag, slot, max_throws=30, log=print, come=None, ring=None):
    """Throws Lv. 1 hematic grenades at the nearest catcher until its life reaches 0 or it is gone (order 16; the loop
    a scratch driver used). Each try probes (`btprobe list`), and throws only within CATCHER_NEAR (a hit at dist
    < ~6 m takes about 17 of the catcher's 100). A Lv. 1 grenade has 5 throws, so after five (or four throws with no life
    change) it re-equips from the wheel with the next direction around the ring. With no catcher row yet it walks W up to
    40 probes (being caught starts the fight); after the fight the row's disappearance ends the loop. Returns what
    happened, MAX_THROWS bounding a fight whose hits never land."""
    out = {'max_throws': int(max_throws)}
    throws = since_equip = dry = waited = idle = di = 0
    last = None
    stuck = __import__('obstacle_walk').StuckDetector()
    while throws < int(max_throws):
        c = btprobe(tag, slot)
        if not c:
            waited += 1
            if last is not None:
                out.update(ok=True, throws=throws, life=last, why='catcher gone'); return out
            if waited > 40:
                out.update(ok=False, throws=throws, why='no catcher row'); return out
            search_walk(tag, slot, stuck, out)
            continue
        try:
            life, dist = float(c['life']), float(c.get('dist', 'inf'))
        except (KeyError, ValueError):
            out.update(ok=False, throws=throws, why=f'unreadable catcher row: {c}'); return out
        if life != last:
            log(f'throws {throws} life {life} dist {dist}')
            last, dry = life, 0
        if life <= 0:
            out.update(ok=True, throws=throws, life=life, dist=dist, why='catcher life 0'); return out
        if dist > CATCHER_NEAR:
            idle += 1
            if idle > 120:
                out.update(ok=False, throws=throws, life=life, dist=dist, why='catcher stayed out of range'); return out
            if come:
                come(c)   # a lab check goes to it (the row's actor_place) instead of waiting to be found
            pad_done(tag, slot, ['wait 2500'], timeout=20)
            continue
        idle = 0
        # RING ((dx, dy, page turns), ...): the grenades' slot is not known, so one throw from each in turn, from the first.
        if (ring and (since_equip >= 1 or not throws)) or (not ring and (since_equip >= 5 or dry >= 4)):
            dirs = ring or [(dx, dy, 0) for dx, dy in CATCHER_WHEEL_DIRS]
            dx, dy, turns = dirs[di % len(dirs)]
            log(f'equip {dx} {dy} {turns}')
            equip(tag, slot, dx, dy, turns)
            di += 1; since_equip = 0; dry = 0
        # A longer LMB throws further (`key RMB 1500`, `key RMB+LMB 600`, `key RMB 300`).
        pad_done(tag, slot, ['key RMB 1500', 'key RMB+LMB 600', 'key RMB 300', 'wait 2500'], timeout=30)
        throws += 1; since_equip += 1; dry += 1
    out.update(ok=False, throws=throws, life=last, why='throw limit reached')
    return out


PREP_OUT = ['wait 6000', 'tap ENTER', 'wait 3000', 'key ENTER 1500', 'wait 4000',
            'point 0.234 0.803 1500 LMB', 'wait 5000', 'point 0.4 0.656 1200 LMB', 'wait 8000']
# PCC tutorial of the first Delivery Preparation: ENTER loads one PCC and opens its Command popup, a held ENTER there is
# Load All (an ESC instead backs out of the preparation: the next click then hits the order summary's 'Cancel the selected
# order?'). Confirm (bottom left) and OK on 'Head out?' are clicks.


def _field(line, name):
    m = re.search(name + r'=(\S+)', line)
    return m.group(1) if m else ''


def after_accept(tag, slot, limit=60):
    """From the order list (orders selected) to 'Head out?' OK, read from the UI line's menu=/focus=/dialog=:
    the heavy-cargo question (OK), tutorial pages (OK, or ENTER once a narrated page ends), Fabricate Equipment (Confirm with
    nothing chosen), Delivery Preparation (ENTER opens a cargo's command popup, a held ENTER there is Load All, then
    Confirm), 'Head out?' (OK). Never answers 'Cancel the selected order?' with OK. Returns the steps taken."""
    done, loaded = [], False
    for _ in range(limit):
        line = ui(tag, slot)
        menu, focus, dialog = _field(line, 'menu'), _field(line, 'focus'), _field(line, 'dialog')
        if 'TerminalOperation' not in line or menu in ('', 'unknown'):
            # The page is gone for a moment between Accept Order(s) and what follows (order 22: straight to the preparation).
            if wait_ui(tag, slot, lambda x: 'TerminalOperation' in x and _field(x, 'menu') not in ('', 'unknown'), 20):
                continue
            done.append('left_menu'); break
        if 'Cancel the selected order' in line:
            pad_done(tag, slot, ['tap ESC 150', 'wait 2500'], timeout=30); done.append('cancel_dialog_esc'); continue
        if dialog.startswith('pnl_mission_menu_confirmation_dialog'):
            if '_ok' in focus:
                pad_done(tag, slot, ['tap ENTER', 'wait 6000'], timeout=40); done.append('heavy_ok')
            else:
                pad_done(tag, slot, ['tap LEFT', 'wait 1200'], timeout=30)
            continue
        if dialog.startswith('pnl_tutorial'):
            # OK is a click; a narrated page has no OK until its line ends (the click then does nothing: wait and retry).
            # Never ENTER here: once the page closes, ENTER picks the focused Fabricate item ('How many do you require?').
            pad_done(tag, slot, ['point 0.866 0.74 1200 LMB', 'wait 3500'], timeout=40)
            done.append('tutorial'); continue
        if menu == 'Wish' and focus.startswith('pnl_wish_menu_tutorial_ok_button'):
            # Fabricate's own tutorial page (order 15's blood bag page): dialog=none, OK has the focus; Confirm clicks
            # under it do nothing, so the driver looped on fabricate_confirm.
            pad_done(tag, slot, ['tap ENTER 150', 'wait 2500'], timeout=30); done.append('fabricate_tutorial_ok'); continue
        if dialog.startswith('pnl_wish_menu_select_item_detail'):
            pad_done(tag, slot, ['tap ESC 150', 'wait 2500'], timeout=30); done.append('fabricate_item_esc'); continue
        if dialog.startswith('pnl_dvc_prep_accept_confirm'):
            if '_ok' in focus:
                pad_done(tag, slot, ['tap ENTER', 'wait 6000'], timeout=40); done.append('head_out'); break
            pad_done(tag, slot, ['tap LEFT', 'wait 1200'], timeout=30); continue
        if menu == 'Wish' and dialog == 'none':
            pad_done(tag, slot, ['point 0.278 0.807 1200 LMB', 'wait 5000'], timeout=40); done.append('fabricate_confirm'); continue
        if menu == 'Mission' and dialog == 'none':
            pad_done(tag, slot, ['point 0.28 0.578 1200 LMB', 'wait 6000'], timeout=40); done.append('accept'); continue
        if menu in ('Baggage', 'Preparation') and dialog == 'none':
            if 'action_list_item' in focus:
                pad_done(tag, slot, ['key ENTER 1500', 'wait 4000'], timeout=40); loaded = True; done.append('load_all')
            elif not loaded:
                pad_done(tag, slot, ['tap ENTER', 'wait 3000'], timeout=40); done.append('open_cargo')
            else:
                pad_done(tag, slot, ['point 0.234 0.803 1500 LMB', 'wait 4000'], timeout=40); done.append('confirm')
            continue
        pad_done(tag, slot, ['wait 3000'], timeout=20); done.append(f'wait:{menu}/{dialog}')
    return done


def to_order_list(tag, slot, limit=12):
    """From the terminal's main menu to 'Orders for Sam' (menu=Mission), read from the UI line: ENTER on 'Take on Orders'
    (first menu) and on 'Orders for Sam' (second menu, index 0); a voiced briefing may eat a press so it
    checks after each one. Returns True once the order list is up."""
    for _ in range(limit):
        line = ui(tag, slot)
        menu, focus, dialog = _field(line, 'menu'), _field(line, 'focus'), _field(line, 'dialog')
        if menu == 'Mission':
            return True
        if menu == 'Delivery' and dialog == 'none' and ('first_menu#0' in focus or 'second_menu#0' in focus):
            pad_done(tag, slot, ['tap ENTER', 'wait 3500'], timeout=30)
        elif menu == 'Delivery' and 'second_menu' in focus:
            pad_done(tag, slot, ['tap UP', 'wait 1000'], timeout=30)
        elif menu == 'Delivery' and 'first_menu' in focus:
            pad_done(tag, slot, ['tap UP', 'wait 1000'], timeout=30)
        else:
            pad_done(tag, slot, ['wait 3000'], timeout=30)
    return False


def focus_to(tag, slot, text, key='DOWN', limit=24):
    """Steps the menu focus with KEY until the UI line's focus text contains TEXT. Returns the line or ''."""
    for _ in range(limit):
        line = ui(tag, slot)
        if text in line[line.find(' focus='):]:
            return line
        pad_done(tag, slot, [f'tap {key}', 'wait 700'], timeout=20)
    return ''


def to_gameplay(tag, slot, limit=6):
    """ESC out of menus (Tab out of the pause menu) until gameplay. Returns True there."""
    for _ in range(limit):
        line = ui(tag, slot)
        if line.startswith('UI state: gameplay'):
            return True
        pad_done(tag, slot, ['tap ESC 150', 'wait 2500'] if 'pause_menu' not in line else ['tap TAB 150', 'wait 2500'], timeout=30)
    return ui(tag, slot).startswith('UI state: gameplay')


def offload(tag, slot, items):
    """Cargo Management (map: Tab held, then the Sam card's 'Manage Cargo' is a left click) -> per ITEM (row text) ENTER
    (command popup: Attach to Suit, Carry by Hand, Offload) -> 'Offload' -> ENTER; the row leaves the list. Then the
    Confirm row under the list (DOWN past the last row, ENTER) applies it: the cases land at Sam's feet (nothing drops before Confirm). Returns the
    items offloaded."""
    if isinstance(items, str):
        items = [items]
    stand_up(tag, slot)
    pad_done(tag, slot, ['key TAB 600', 'wait 3500', 'click L', 'wait 3500'], timeout=40)
    done = []
    if 'menu=Baggage' in ui(tag, slot):
        for item in items:
            if not focus_to(tag, slot, item):
                continue
            pad_done(tag, slot, ['tap ENTER', 'wait 2000'], timeout=20)
            if focus_to(tag, slot, 'Offload', limit=6):
                pad_done(tag, slot, ['tap ENTER', 'wait 3000'], timeout=20); done.append(item)
            else:
                pad_done(tag, slot, ['tap ESC 150', 'wait 1500'], timeout=20)
        if done and focus_to(tag, slot, 'Confirm', limit=40):   # the row under the list (item_baggage_menu_list_selector_ok)
            pad_done(tag, slot, ['tap ENTER', 'wait 5000'], timeout=30)   # a click on it is not reliable (ignored)
    to_gameplay(tag, slot)
    return done


def save(tag, slot):
    """The game's own save, so a snapshot holds what is on the backs now (an offload or a pick-up does not autosave). Map (Tab held), A (the menu column), down to System, ENTER, Save
    (first row), ENTER: 'Save completed.' OK. Returns True when the dialog said so, 'refused: ...' with the game's
    reason ('You are currently unable to save.'), else False."""
    stand_up(tag, slot)
    to_gameplay(tag, slot)
    pad_done(tag, slot, ['key TAB 600', 'wait 3000', 'tap A 150', 'wait 2000'], timeout=30)
    ok = False
    for _ in range(12):
        line = ui(tag, slot)
        if 'focus=lst_itm_top_menu' in line and 'text="System|' in line:
            break
        pad_done(tag, slot, ['tap DOWN 150', 'wait 700'], timeout=20)
    pad_done(tag, slot, ['tap ENTER', 'wait 2500'], timeout=20)
    if 'first_menu_save' in ui(tag, slot):
        pad_done(tag, slot, ['tap ENTER', 'wait 4000'], timeout=20)
        for _ in range(10):
            line = ui(tag, slot)
            if 'Save completed' in line:
                ok = True; pad_done(tag, slot, ['tap ENTER', 'wait 1500'], timeout=20); break
            if 'unable to save' in line:   # the game refuses at times (for one, after a hand-in)
                m = re.search(r'dialogtext="([^"|]*)', line); ok = 'refused: ' + (m.group(1) if m else '?'); pad_done(tag, slot, ['tap ENTER', 'wait 1500'], timeout=20); break
            pad_done(tag, slot, ['wait 1500'], timeout=20)
    to_gameplay(tag, slot)
    return ok


def take_orders(tag, slot, name, count, aside=(), log=print):
    """Takes the first COUNT orders of the terminal's 'Orders for Sam' list at stance NAME:
    F; a hologram briefing may run first (page unknown) until the main menu (page ui_device_menu_view);
    ENTER Take on Orders, ENTER the list, then per order ENTER (summary) + ENTER (Select); ENTER Accept Order(s);
    Delivery Preparation (BaggageSelect): click Confirm (bottom left), ENTER OK on 'Head out?'; the scenes after it skipped
    (storydrive skip). Other porters in ASIDE are moved 3 m off first. Returns a dict of what happened."""
    out = {}
    menu = open_terminal(tag, slot, name, aside)
    out['menu'] = bool(menu)
    if not menu:
        ds(tag, slot, 'shot', f'take-nomenu-s{slot}'); return out
    time.sleep(2)
    # Accept Order(s) is a click: after the last Select the focus stays on an order row, where ENTER opens its summary.
    out['list'] = to_order_list(tag, slot)
    if not out['list']:
        ds(tag, slot, 'shot', f'take-nolist-s{slot}'); return out
    out['selected'] = select_orders(tag, slot, count)
    if out['selected'] < count:
        ds(tag, slot, 'shot', f'take-noselect-s{slot}'); return out
    pad_done(tag, slot, ['point 0.28 0.578 1200 LMB', 'wait 10000'], timeout=40)
    return head_out(tag, slot, out)


def select_orders(tag, slot, count):
    """Selects the first COUNT orders of the open list, read from the UI line's focus: a row (ENTER opens its summary), the summary's
    Select (ENTER takes it, the focus goes on to the next row that is on offer), or Accept Order(s) (none is left). A press that a
    voiced line ate is made again. Returns how many were selected."""
    chosen = 0
    for _ in range(4 * count + 4):
        focus = _field(ui(tag, slot), 'focus')
        if chosen >= count or 'mission_menu_accept' in focus:
            break
        pad_done(tag, slot, ['tap ENTER', 'wait 3500'], timeout=30)
        if 'mission_menu_select' in focus and 'mission_menu_select' not in _field(ui(tag, slot), 'focus'):
            chosen += 1
    return chosen


def head_out(tag, slot, out=None):
    """From Accept Order(s) through the equipment and the preparation to the world: what take_orders does last, and the verb `headout`."""
    out = {} if out is None else out
    out['steps'] = after_accept(tag, slot)
    out['preparation'] = 'head_out' in out['steps']
    if not out['preparation']:
        ds(tag, slot, 'shot', f'take-noprep-s{slot}'); return out
    rc, txt = storydrive(tag, slot, 'skip', '240', timeout=400)
    out['skip'] = txt.strip().splitlines()[-1][:200] if txt.strip() else rc
    return out


def post_take(tag, slot, name, rows=1, log=print):
    """Takes ROWS items (the first rows of the list, top down) from the MULE post at stance NAME onto the back. A MULE post
    unlocks with F held about 6 s (3 s is not enough), then opens the 'MULE Postbox' cargo page (TerminalOperation +
    BaggageSelect); per item ENTER (Command popup) + ENTER (Carry on Back); Confirm is a click."""
    st = stances()[name]['stance']
    out = {}
    pad_done(tag, slot, WAKE, timeout=30)
    for attempt in range(3):
        ds(tag, slot, 'cmd', 'puppet.ride', 'place', *st); time.sleep(3)
        pad_done(tag, slot, ['key F 9000', 'wait 3000'], timeout=40)
        if wait_ui(tag, slot, lambda s: 'BaggageSelect' in s, 10):
            break
    else:
        out['open'] = 'FAILED'; ds(tag, slot, 'shot', f'posttake-closed-s{slot}'); return out
    out['open'] = True
    pad_done(tag, slot, ['wait 1500'] + ['tap ENTER', 'wait 2500', 'tap ENTER', 'wait 3000'] * rows
             + ['point 0.234 0.803 1500 LMB', 'wait 5000'], timeout=90)
    out['closed'] = bool(wait_ui(tag, slot, lambda s: 'BaggageSelect' not in s and 'TerminalOperation' not in s, 20))
    return out


def main(argv):
    if len(argv) < 2:
        print(__doc__); return 2
    trio, verb, args = argv[0], argv[1], argv[2:]
    tag = trio + 'a'
    if verb == 'ui':
        for s in SLOTS:
            print(f's{s}', ui(tag, s))
    elif verb == 'esc':
        for s in SLOTS:
            pad_done(tag, s, ['tap ESC 150', 'wait 900'] * 5, timeout=40); print(f's{s}', ui(tag, s))
    elif verb == 'leave':
        for s in SLOTS:
            n = leave_room(tag, s)
            print(f's{s} leave: {"not in the room" if n < 0 else f"left on try {n}" if n else "FAILED"}', ui(tag, s), flush=True)
    elif verb == 'orders':
        rc, out = storydrive(tag, int(args[0]) if args else 0, 'orders', timeout=200); print(out[-4000:])
    elif verb == 'goals':
        print(ds(tag, int(args[0]) if args else 0, 'cmd', 'puppet.cargo', 'goal', '0'))
        time.sleep(3); print('\n'.join(re.findall(r'^(?:GOAL|CARGO goal|ORDER goal)[^\n]*', _modlog(tag, int(args[0]) if args else 0), re.M)[-80:]))   # one answer is about 62 rows
    elif verb == 'skip':
        secs = args[0] if args else '300'
        procs = [subprocess.Popen(['python3', '-B', str(KIT / 'storydrive.py'), str(s), tag, 'skip', secs], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True) for s in SLOTS]
        for s, p in zip(SLOTS, procs):
            out, _ = p.communicate(); print(f'== s{s} rc {p.returncode}\n{out[-1500:]}')
    elif verb == 'stance':   # stance SLOT X Y Z NAME
        st, n, state = find_stance(tag, int(args[0]), float(args[1]), float(args[2]), float(args[3]), args[4])
        print(f'stance {args[4]}: {st} after {n} tries; {state}')
    elif verb == 'list':   # list SLOT NAME [ASIDE_SLOT..]
        menu = open_terminal(tag, int(args[0]), args[1], [int(a) for a in args[2:]])
        print(json.dumps({'menu': bool(menu), 'list': bool(menu) and to_order_list(tag, int(args[0])), 'ui': ui(tag, int(args[0]))}))
    elif verb == 'take':   # take SLOT NAME COUNT [ASIDE_SLOT..]
        print(json.dumps(take_orders(tag, int(args[0]), args[1], int(args[2]), [int(a) for a in args[3:]])))
    elif verb == 'headout':   # headout SLOT
        print(json.dumps(head_out(tag, int(args[0]))))
    elif verb == 'posttake':   # posttake SLOT NAME [ROWS]
        print(json.dumps(post_take(tag, int(args[0]), args[1], int(args[2]) if len(args) > 2 else 1)))
    elif verb == 'pickup':   # pickup SLOT HASH
        print(json.dumps(pickup(tag, int(args[0]), args[1], [int(a) for a in args[2:]])))
    elif verb == 'deliver':   # deliver SLOT NAME [ASIDE..]
        print(json.dumps(deliver(tag, int(args[0]), args[1], [int(a) for a in args[2:]])))
    elif verb == 'offload':   # offload SLOT ITEM TEXT[,ITEM TEXT..]
        print(json.dumps({'offload': offload(tag, int(args[0]), ' '.join(args[1:]).split(','))}))
    elif verb == 'save':      # save SLOT..: the game's own save in each
        print(json.dumps({f's{a}': save(tag, int(a)) for a in args}))
    elif verb == 'travel':   # travel SLOT NAME
        travel(tag, int(args[0]), args[1]); print(json.dumps({'travel': args[1], 'ui': ui(tag, int(args[0]))[:80]}))
    elif verb == 'recycle':   # recycle SLOT NAME [ASIDE..]
        print(json.dumps(recycle_crystals(tag, int(args[0]), args[1], [int(a) for a in args[2:]])))
    elif verb == 'fabricate':   # fabricate SLOT NAME ITEM COUNT [ASIDE..]
        if len(args) < 4:
            print(__doc__); return 2
        print(json.dumps(fabricate(tag, int(args[0]), args[1], args[2], int(args[3]), [int(a) for a in args[4:]])))
    elif verb == 'equip':   # equip SLOT DX DY [PAGE_TURNS]
        page = int(args[3]) if len(args) > 3 else 0
        print(json.dumps({'equip': f'{args[1]} {args[2]}', 'page_turns': page,
                          'pad': equip(tag, int(args[0]), int(args[1]), int(args[2]), page),
                          'ui': ui(tag, int(args[0]))}))
    elif verb == 'catcher':   # catcher SLOT [MAX_THROWS]
        print(json.dumps(catcher(tag, int(args[0]), int(args[1]) if len(args) > 1 else 30)))
    elif verb == 'crystal':   # crystal SLOT X Y Z
        print(json.dumps(crystal(tag, int(args[0]), float(args[1]), float(args[2]), float(args[3]))))
    elif verb == 'area':   # area SLOT VERB [ARGS]
        import areachange
        return areachange.main([trio, args[0], *args[1:]]) if len(args) > 1 else (print(__doc__) or 2)
    elif verb in ('areas', 'trigger', 'steps', 'recipes', 'show', 'cutscene'):
        import storysteps
        return storysteps.main([trio, verb, *args])
    elif verb == 'devact':   # devact SLOT VERB [ARGS]
        import devact
        return devact.main([trio, *args]) if len(args) > 1 else (print(__doc__) or 2)
    elif verb == 'census':   # census [SLOTS]
        import actorcensus
        return actorcensus.main([trio, *args])
    elif verb == 'shot':
        for s in SLOTS:
            print(f's{s}', ds(tag, s, 'shot', f'{args[0]}-s{s}').strip().splitlines()[-1:])
    elif verb == 'cmd':
        s = int(args[0]); mark = len(_modlog(tag, s)); print(ds(tag, s, 'cmd', *args[1:])); time.sleep(3); print(_modlog(tag, s)[mark:][-3000:])
    else:
        print(__doc__); return 2
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
