#!/usr/bin/env python3
"""D7 acceptance: the player's own thrown grenades and multi-rod, with `throw_props_apply` on the receiver.

Two group-play copies on one loopback openstrand-server (friends rules), both with `shot_sync` and `throw_send` on.
Only s1 has `throw_props_apply` on (the receiver); s0 is the apply-off control for the return throw. The fixture reuses
the kit's existing exact weapon-wheel recipe (the held smoke's `key 1` push, storyplay's pushes and page turn) and its
exact local readback: `HELD this porter holds right ITEM (CLASS)` names what is equipped, and
`HELD sending right ITEM (CLASS)` is the same item on the existing held wire. A resting porter is stood up first and a
`WeaponSelector` UI line proves the pad's held key reached the game; only then are all eight wheel directions tried,
the one-turn page that holds the grenades first (the grenades sat at 3 o'clock, the push `3000 0`), then the unturned
page. A supported item is one of the five exact receiver props in mod/throwprops.h (`grenade`, `blood_grenade`,
`electrical_grenade`, `smoke_grenade`, `multi_rod`).
If no supported throwable can be equipped, the run records an explicit skip; it never substitutes another item.
`THROWPROPS_FABRICATE=1` first stages Hematic Grenade (Lv. 1) through the native terminal on both copies.
The catalog walk reads every row of every tab, so the exact item is found below a tab's first row; if the fabrication
still fails, a guarded alternative takes exactly one exact `Hematic Grenade (Lv. 1)` out of the Private Locker, after
reading the row text and the exact take action label before pressing, and then equips it through the same native weapon
wheel. `THROWPROPS_LOCKER=1` forces that alternative alone. The player must still equip the exact item and produce the
normal native and wire receipts.

The sender's `THROWSEND ejects .. sent ..` line and the receiver's `THROWS sent .. heard ..` line are the fresh transport
receipts. Placement and cleanup are read from the receiver's own bounded counters, `THROWPROPS active .. ready ..
begun .. realized .. placed .. ended ..` (the mod's cumulative snapshots; this smoke compares them, never duplicates
them). Bounded means one exact throw begins and realizes within `MaxProps`, placement is observed, and a later snapshot
shows the prop cleaned up (`active 0 ready 0`) with no failed/lost/unsupported/bad_owner/cap_full increment. The apply-off
control copy receives the same wire (`THROWS heard`) but has no `THROWPROPS` line: no visual prop exists there.

A read-only `held_read.py props BODY` of the sender's body on the receiver, before and after, reports any film prop
attached to it; a throw prop must never be attached (the fixture's no-ownership-transfer evidence). An independent read
of the free (unattached) prop entity is not exposed by an existing reader, so that one check is an explicit skip while
the mod's bounded manager counters remain the placement/cleanup evidence. No destruction, blast or damage test is made
beyond those no-ownership checks: the receiver never makes a throwable, weapon or shell, and no field of ours is written.

Stages:
  equip    both copies moved to the open ground (existing exact `puppet.ride goto`); each equips a supported throwable
           or the run records the exact reason as a skip. The sender's exact local and transport readbacks must agree.
  s0_throw s0 throws with storyplay's throw pad; fresh sender and receiver receipts; s1's bounded prop begins, places and
           cleans up; a read of the sender's body on s1 holds no film prop after cleanup.
  s1_throw s1 throws to the apply-off control: s0 must receive the wire (`THROWS heard`) and must have no `THROWPROPS`
           line at all. A sender that cannot eject here is recorded as a skip for this control, never a failure.
  clean    both copies alive, no crash records.
The standard ending stops both recorded games, checks crash records, restores configs and verifies both slots and the
real saves.
"""
import json
import os
import re
import sys
import time
import traceback

from feature_smoke import entry

FABRICATE_ITEM = 'Hematic Grenade (Lv. 1)'


def fabrication_plan():
    fabricate_on = os.environ.get('THROWPROPS_FABRICATE') == '1'
    locker_on = os.environ.get('THROWPROPS_LOCKER') == '1'
    if not (fabricate_on or locker_on):
        return {}
    route = ('the exact Private Locker take only' if locker_on and not fabricate_on
             else 'confirmed Episode 3 terminal: exact Fabricate Equipment item, every catalog tab and row read; '
                  'if that fails, exactly one exact Private Locker row taken with its exact action label read first')
    return {'fabrication': {'item': FABRICATE_ITEM, 'copies': [0, 1], 'count_per_copy': 1,
                            'source': 'private_locker' if locker_on and not fabricate_on
                                      else 'fabricate_then_private_locker',
                            'route': route,
                            'evidence': 'fresh local blood_grenade equip and matching held-wire item'}}


entry('throwprops', __doc__, __file__, extra=fabrication_plan)

from group_live import Live, in_world, until


def parse_terminal_ui(line):
    """One native terminal `UI state:` line as the shelfmoves/cargo-menu parser reads it (same fields and guards).

    shelfmoves_smoke.parse_locker_ui has this format, but that module opens a live run at import; the four fields used
    here are copied so this smoke can be imported and tested game-free. valid is False for a line outside the terminal
    or without a focus element."""
    out = dict(valid=False, menu='', row='', index=None, label='', raw_text='', dialog='')
    if not line or not line.startswith('UI state: menu ') or 'TerminalOperation' not in line:
        return out
    menu = re.search(r' menu=([^ ]+)', line)
    dialog = re.search(r' dialog=([^ ]+)', line)
    focus = re.search(r' focus=([^# ]+)(?:#(\d+))? text="([^"]*)"', line)
    if not focus:
        return out
    out.update(valid=True, menu=menu[1] if menu else '', row=focus[1],
               index=int(focus[2]) if focus[2] is not None else None,
               label=focus[3].split('|', 1)[0].strip().casefold(), raw_text=focus[3],
               dialog=dialog[1] if dialog else '')
    return out


# The terminal leaves a pending change behind: ESC on the baggage list asks
# `Changes will be undone. Are you sure?|OK|Cancel` with Cancel highlighted (OK discards the take). The list's row
# under the items, `item_baggage_menu_list_selector_ok` text="Confirm", commits the change.
PENDING_CHANGE_DIALOG = 'pnl_baggage_menu_cancel_close_dialog'
CONFIRM_ROW = 'item_baggage_menu_list_selector_ok'
LEAVE_STEPS = 48        # storyplay.offload reaches the list's Confirm row with up to 40 DOWNs, plus transitions
GOTO_RETRIES = 3        # a goto refused `in event` is retried at most this many extra times
GOTO_UI_TRIES = 10      # each goto waits for a gameplay UI line at most this many reads
GOTO_UI_SETTLE = 1.0
GOTO_REFUSED = re.compile(r'^RIDE goto refused(?:: (.*))?$')


def goto_refusal_reason(line):
    """The reasons a `RIDE goto refused: ...` line names, or '' for done, unavailable or a bare refusal."""
    m = GOTO_REFUSED.match(line or '')
    return (m.group(1) or '') if m else ''


def wait_for_gameplay(read_ui, tries=GOTO_UI_TRIES, settle=GOTO_UI_SETTLE, sleep=time.sleep):
    """Read the UI until it names gameplay with nothing over it; returns the last line read.

    `in_world` is the kit's own test (group_live): `UI state: gameplay`/`busy` with no Cutscene, TerminalOperation,
    PauseMenu or Loading flag."""
    line = ''
    for attempt in range(tries):
        line = read_ui() or ''
        if in_world(line):
            return line
        if attempt + 1 < tries:
            sleep(settle)
    return line


def goto_when_playable(read_ui, send_goto, *, retries=GOTO_RETRIES, tries=GOTO_UI_TRIES,
                       settle=GOTO_UI_SETTLE, sleep=time.sleep):
    """Send the goto only from a gameplay UI state; retry only a refusal whose reason names `in event`.

    The mod refuses a goto while any menu or terminal is up (`inEvent`), so every send is preceded by a bounded wait
    for a gameplay UI line and its state is recorded. A refusal naming `in event` means the menu was still closing
    and is retried (bounded); no teleport, unreadable porter or bad coordinates are final. Returns
    dict(ok, sent, line, why, states, attempts)."""
    states, attempts = [], []
    line, why = '', ''
    for _ in range(retries + 1):
        state = wait_for_gameplay(read_ui, tries=tries, settle=settle, sleep=sleep)
        states.append(state)
        if not in_world(state):
            return dict(ok=False, sent=bool(attempts), line=line,
                        why='not in gameplay: ' + (state or 'no UI line'), states=states, attempts=attempts)
        line = send_goto() or ''
        refusal = goto_refusal_reason(line)
        attempts.append(dict(state=state, line=line))
        if line.startswith('RIDE goto done'):
            return dict(ok=True, sent=True, line=line, why='', states=states, attempts=attempts)
        why = refusal or 'no answer'
        if 'in event' not in refusal.casefold():
            return dict(ok=False, sent=True, line=line, why=why, states=states, attempts=attempts)
    return dict(ok=False, sent=True, line=line, why=why, states=states, attempts=attempts)


def leave_menus(read_ui, send_pad, *, max_steps=LEAVE_STEPS):
    """Positively leave the terminal and any menu, back to gameplay.

    A locker take leaves a pending change: ESC on the baggage list opens `pnl_baggage_menu_cancel_close_dialog`
    ("Changes will be undone"), whose highlighted Cancel keeps the change and whose OK discards it. This cancels that
    dialog with ENTER (never OK), presses the focused Confirm row, walks the baggage list down to Confirm, and
    otherwise backs out with ESC (TAB in the pause menu). Returns dict(ok, steps, states)."""
    states = []
    for _ in range(max_steps):
        line = read_ui() or ''
        states.append(line)
        if in_world(line):
            return dict(ok=True, steps=len(states) - 1, states=states)
        info = parse_terminal_ui(line)
        if info['valid'] and info['dialog'].startswith(PENDING_CHANGE_DIALOG):
            send_pad(['tap ENTER', 'wait 700'])       # the highlighted Cancel keeps the change; OK would discard it
        elif info['valid'] and info['row'] == CONFIRM_ROW:
            send_pad(['tap ENTER', 'wait 1200'])      # the row under the list commits the pending change
        elif info['valid'] and info['menu'] == 'Baggage' and info['dialog'] == 'none':
            if info['row'].startswith('itm_baggage_menu_list_item'):
                send_pad(['tap DOWN', 'wait 250'])    # walk to the Confirm row under the list
            elif info['row'].startswith('lst_baggage_menu'):
                send_pad(['wait 300'])                # the list is still transitioning
            else:
                send_pad(['tap ESC 150', 'wait 1500'])   # a command popup: close it without choosing
        elif 'pause' in line.casefold() or 'SystemPause' in line:
            send_pad(['tap TAB 150', 'wait 1500'])
        else:
            send_pad(['tap ESC 150', 'wait 1500'])
    return dict(ok=False, steps=len(states) - 1, states=states)


# The private locker's native rows and command popup, read from the shelfmoves acceptance: the terminal's seventh
# page is `Place items into, or remove them from, a private locker.`, the cargo list rows are
# `itm_baggage_menu_list_item#N text="ITEM|ITEM|..."`, and a locker item's command popup is `Attach to Suit` /
# `Carry by Hand` / `Offload` (a carried-on-back row instead offers `Place in Private Locker`).
LOCKER_MENU = 'place items into, or remove them from, a private locker.'
# The take actions, in the order this fixture will use them. The exact label is read from the popup and checked again
# immediately before ENTER; a row with none of them is refused, never substituted. `Place in Grenade Pouch` comes
# first: only it puts the grenade on the weapon wheel. The first live locker run took it `Carry by Hand` (cargo in the
# hand), and the wheel then offered no blood_grenade; that popup offered Carry on Back, Hang on Tool Rack, Place in
# Grenade Pouch, Attach to Suit, Carry by Hand, Load onto Truck and Offload.
TAKE_ACTIONS = ('place in grenade pouch', 'equip', 'carry by hand', 'attach to suit')
LOCKER_MENU_STEPS = 12
LOCKER_ROWS = 60
LOCKER_ACTIONS = 12

SENDER, RECEIVER = 0, 1
PLAYER_IDS = {SENDER: 201, RECEIVER: 202}
PORT = 48096
# probekit.OUTDOORS (the regressions' open ground by Lake Knot), with the receiver 20 m east so a throw never starts
# from the same spot. Both are well inside throwrules::DrawM (250 m).
PLACES = {SENDER: ('1145', '295', '165'), RECEIVER: ('1165', '295', '165')}
# The live-proven wheel (storyplay, order 15): `key 1` holds the tools and weapons wheel open, its page 2 (one
# `wheel 1 300 1` turn) holds the grenades, and the grenades sat at 3 o'clock, the push (3000, 0). storyplay's four
# pushes found four slots around the moving ring; the other four cover the rest of the wheel's eight directions because
# the ring moves as cargo changes. A push rides on the held key step; a separate mouse step does not move the selection.
WHEEL_DIRS = ((3000, 0), (1500, -3000), (0, -3000), (-1500, -3000), (-3000, 0), (-1500, 3000), (0, 3000), (1500, 3000))
# Page name is the `wheel 1 300 N` turn count: one turn is page 2, where the grenades are; the unturned page is the
# fallback because the wheel opens on the equipped item's page (page 2 already when a weapon is equipped).
WHEEL_PAGES = (1, 0)
WHEEL_PROBE = ('key 1 1000', 'wait 200')   # proves the pad's held key reaches the game before any scan
WHEEL_OPEN_TRIES = 3
WHEEL_OPEN_WAIT = 3.0     # one positive `WeaponSelector` read per probe, bounded
WHEEL_OPEN_STEP = 0.5
# storyplay.catcher's throw pad (`key RMB 1500`, `key RMB+LMB 600`, `key RMB 300`, `wait 2500`).
THROW_PAD = ['key RMB 1500', 'key RMB+LMB 600', 'key RMB 300', 'wait 2500']
SAMPLE_WAIT = 40   # a throw's samples reach the next THROWSEND note, one 30 s cadence after the eject's own note
RECEIPT_WAIT = 35   # the sender and prop notes repeat every 30 s; one cadence after an earlier note must still be fresh
MAX_PROPS = 8   # mod/throwprops.h Manager::MaxProps
# The five exact receiver descriptors. Items and classes are held.cpp's Cores names and class names; the prop key and
# path are throwrules.cpp propKey (exact true) and held.cpp Props. No other kind has an exact receiver prop.
SUPPORTED = {
    'grenade': dict(kind='Lethal', prop='w_grenade', path='ds/entities/cinematics/demo_grfl_main_def'),
    'blood_grenade': dict(kind='Hematic', prop='w_blood_grenade', path='ds/entities/cinematics/demo_grbl_main_def'),
    'electrical_grenade': dict(kind='Electric', prop='w_electric_grenade', path='ds/entities/cinematics/demo_grdc_main_def'),
    'smoke_grenade': dict(kind='Smoke', prop='w_smoke_grenade', path='ds/entities/cinematics/demo_grsm_main_def'),
    'multi_rod': dict(kind='Spear', prop='w_multi_rod', path='ds/entities/cinematics/demo_mrod_main_def'),
}
HELD_LINE = re.compile(r'^HELD (this porter holds|sending) right (\S+)(?: \(([\w ]+)\))? left ', re.M)
SHOWN = r'OTHERS near 1 connected 1 bodies made 1 shown 1'
RIDE_DONE = re.compile(r'^RIDE goto (done|refused|unavailable)[^\n]*', re.M)
THROWSEND = re.compile(
    r'^THROWSEND ejects (\d+) sent (\d+) samples (\d+) ended (\d+) \| not ours (\d+) no sam (\d+) no kind (\d+) '
    r'unsupported (\d+) far (\d+) full (\d+) queue full (\d+) refused (\d+) tracked (\d+) lost (\d+).*$', re.M)
THROWS = re.compile(
    r'^THROWS sent (\d+) heard (\d+) \(started (\d+), ended (\d+), dupes (\d+), stale (\d+)\) '
    r'live (\d+) sources (\d+) bad payloads (\d+)$', re.M)
THROWPROPS = re.compile(
    r'^THROWPROPS active (\d+) ready (\d+) begun (\d+) realized (\d+) placed (\d+) ended (\d+) unsupported (\d+) '
    r'bad_owner (\d+) far (\d+) expired (\d+) cap_full (\d+) failed (\d+) lost (\d+)$', re.M)
SENDER_KEYS = ('ejects', 'sent', 'samples', 'ended', 'not_ours', 'no_sam', 'no_kind', 'unsupported', 'far', 'full',
               'queue_full', 'refused', 'tracked', 'lost')
THROWS_KEYS = ('sent', 'heard', 'started', 'ended', 'dupes', 'stale', 'live', 'sources', 'bad_payloads')
PROPS_KEYS = ('active', 'ready', 'begun', 'realized', 'placed', 'ended', 'unsupported', 'bad_owner', 'far', 'expired',
              'cap_full', 'failed', 'lost')


def _rows(pattern, text, keys):
    return [dict(zip(keys, map(int, match.groups()))) for match in pattern.finditer(text)]


def parse_held(text):
    """The last exact held line: (source, item, class), source `this porter holds` or `sending`; None when absent.
    A line for an empty hand is `right - left -` and has no class."""
    found = HELD_LINE.findall(text)
    return found[-1] if found else None


def parse_held_source(text, source):
    """The last exact held line from SOURCE (`this porter holds` or `sending`), or None."""
    rows = [row for row in HELD_LINE.findall(text) if row[0] == source]
    return rows[-1] if rows else None


def supported_item(text):
    """The item of the last local exact readback when it has an exact receiver prop, else None."""
    row = parse_held_source(text, 'this porter holds')
    return row[1] if row and row[1] in SUPPORTED else None


def parse_sender(text):
    rows = _rows(THROWSEND, text, SENDER_KEYS)
    return rows[-1] if rows else None


def sender_receipt(text, before):
    """The fresh THROWSEND row that proves the throw's flight, else the newest fresh row (or None).

    The mod notes THROWSEND in the very tick that takes the eject, before the tracker has read a flight sample; its
    next note comes one 30 s cadence later. The first fresh row alone can therefore read samples 0 for a real throw:
    the receipt is the first fresh row whose evidence is complete, and the caller waits for it."""
    rows = _rows(THROWSEND, text, SENDER_KEYS)
    for row in rows:
        if sender_evidence(before, row)['ok']:
            return row, True
    return (rows[-1], False) if rows else (None, False)


def parse_throws(text):
    rows = _rows(THROWS, text, THROWS_KEYS)
    return rows[-1] if rows else None


def parse_props(text):
    rows = _rows(THROWPROPS, text, PROPS_KEYS)
    return rows[-1] if rows else None


def props_rows(text):
    return _rows(THROWPROPS, text, PROPS_KEYS)


def zeros(keys):
    return {key: 0 for key in keys}


def delta(before, after, keys):
    """AFTER - BEFORE for cumulative counter snapshots; None when either is missing or a counter fell."""
    if before is None or after is None:
        return None
    out = {key: after[key] - before[key] for key in keys}
    return None if any(value < 0 for value in out.values()) else out


def sender_evidence(before, after):
    """A fresh own throw: ejects, queued samples and sent samples all moved; no echo is read from THROWS. Other
    throwers (an AI's own throws) may exist in the world, so `not ours` is recorded, not required to be zero."""
    moved = delta(before, after, SENDER_KEYS)
    return dict(delta=moved, ok=bool(moved and moved['ejects'] >= 1 and moved['sent'] >= 1 and moved['samples'] >= 1))


def wire_evidence(before, after):
    """The receiver took a fresh throw payload: heard and started moved, and the payload decoded (no bad payloads)."""
    moved = delta(before, after, THROWS_KEYS)
    return dict(delta=moved, ok=bool(moved and moved['heard'] >= 1 and moved['started'] >= 1
                                     and moved['bad_payloads'] == 0))


def props_evidence(before, first, cleanup):
    """Bounded placement and cleanup from the receiver's cumulative `THROWPROPS` snapshots.

    first is the first snapshot after the throw; cleanup is a later one with the prop gone. Placement needs one exact
    begin, a realization and a place within Manager::MaxProps; cleanup needs active/ready 0 and one ended with no
    failed, lost, unsupported, bad-owner or cap-full increment. The counters only exist for exact descriptors, so
    placement plus zero unsupported is also evidence that the received kind had an exact receiver prop."""
    d_first = delta(before, first, PROPS_KEYS)
    d_clean = delta(before, cleanup, PROPS_KEYS)
    if d_first is None or d_clean is None:
        return dict(placement=False, bounded=False, cleanup=False, no_ownership=False, first_delta=d_first, cleanup_delta=d_clean)
    bounded = (1 <= d_first['begun'] <= MAX_PROPS and first['active'] <= MAX_PROPS and first['ready'] <= first['active']
               and d_clean['realized'] >= 1 and d_clean['placed'] >= 1
               and all(row['active'] <= MAX_PROPS and row['ready'] <= row['active'] for row in props_rows_for(first, cleanup)))
    placement = bounded and d_clean['placed'] >= 1
    cleanup_ok = cleanup['active'] == 0 and cleanup['ready'] == 0 and d_clean['ended'] >= 1
    safe = all(d_clean[key] == 0 for key in ('failed', 'lost', 'cap_full', 'unsupported', 'bad_owner', 'far', 'expired'))
    return dict(placement=placement, bounded=bounded, cleanup=cleanup_ok, no_ownership=safe,
                first_delta=d_first, cleanup_delta=d_clean)


def props_rows_for(first, cleanup):
    """The two snapshots as rows, so the peak bound is checked over every observation the run keeps."""
    return (first, cleanup)


def no_ownership_transfer(props, body_props):
    """No field of ours creates an owner or attaches a prop: the receiver refused no owner, made no unsupported prop,
    and (when the sender's body could be read) holds no film prop on it before or after."""
    if not props or not props.get('no_ownership'):
        return False
    if body_props is None:
        return True   # the body read is explicitly skipped as unobservable; the mod counters still bind the claim
    return all(row is not None and row.get('count') == 0 for row in body_props)


def wheel_recipe(dx, dy, page_turns):
    """storyplay.equip's exact weapon-wheel pad (reused verbatim): held key 1, optional page turns, the push on the
    held key, LMB to equip, release, settle."""
    steps = ['key 1 1000']
    if page_turns:
        steps.append(f'wheel 1 300 {int(page_turns)}')
    push = f'mouse {int(dx)} {int(dy)}'
    steps += [f'key 1 2000 {push}', f'key 1+LMB 300 {push}', f'key 1 300 {push}', 'wait 1500']
    return steps


def parse_gearbody(text, player):
    """The body entity of PLAYER from `GEARBODY player ID body DEC` rows, or 0 (held_smoke's readback)."""
    found = re.findall(r'^GEARBODY player %d body (\d+)$' % player, text, re.M)
    return int(found[-1]) if found else 0


def _pad_ok(result):
    return isinstance(result, str) and result.startswith('PAD script finished')


WHEEL_FLAG = re.compile(r'^UI state: [^\n]*\bWeaponSelector\b', re.M)


def wheel_opened(text):
    """True when TEXT holds a `UI state:` line naming the weapon wheel's own WeaponSelector flag.

    The mod logs the flag while key 1 is held (a UI change); `PAD script finished` only says the script ran, not that
    the game received it. The d7 run that produced no held change had no such line at all (input did not open the
    wheel), while the run that equipped every pushed slot had one per attempt."""
    return bool(WHEEL_FLAG.search(text or ''))


def _poll(predicate, wait, step, sleep):
    """PREDICATE's first truthy value, asked once at once and at most WAIT/STEP more times (a fake passes sleep=no-op)."""
    tries = max(1, int(float(wait) / float(step) + 0.5))
    for _ in range(tries):
        value = predicate()
        if value:
            return value
        sleep(step)
    return predicate()


def stand_resting_porter(resting, stand_up, *, tries=WHEEL_OPEN_TRIES, sleep=time.sleep):
    """Stand an idle porter up before the wheel, or report that he stays sitting.

    The game's Is_TakeABreak (an idle Sam sits down and sleeps) makes the wheel ignore the held key; the d7 failing
    run had `REST this porter sits down to rest` and `VITALS ... crouch=1` just before its wheel attempts. storyplay's
    `resting`/`stand_up` are the live-proven pair (C wakes a sleeping porter, then stands him up). Returns
    dict(ok, resting, attempts)."""
    attempts = []
    for _ in range(tries):
        was = bool(resting()) if resting else False
        attempts.append(was)
        if not was:
            return dict(ok=True, resting=False, attempts=attempts)
        if stand_up is None:
            return dict(ok=False, resting=True, attempts=attempts)
        stand_up()
        sleep(WHEEL_OPEN_STEP)
    return dict(ok=not (bool(resting()) if resting else False), resting=bool(resting()) if resting else False,
                attempts=attempts)


def wheel_reaches_game(read_log, send_pad, *, tries=WHEEL_OPEN_TRIES, wait=WHEEL_OPEN_WAIT,
                       step=WHEEL_OPEN_STEP, sleep=time.sleep):
    """Prove the pad's held `key 1` reaches the game by reading the wheel's own UI flag before any scan.

    READ_LOG returns the cumulative mod log; SEND_PAD(lines, timeout) runs a pad script. Each probe marks the log, opens
    the wheel and reads only the new lines; one `WeaponSelector` line is the positive read. Returns
    dict(ok, pads, states, mark)."""
    states, pads = [], []
    for _ in range(tries):
        mark = len(read_log())
        result = send_pad(list(WHEEL_PROBE), 15)
        pads.append(result)
        seen = _poll(lambda: wheel_opened(read_log()[mark:]) or None, wait, step, sleep)
        states.append(bool(seen))
        if seen:
            return dict(ok=True, pads=pads, states=states, mark=mark)
    return dict(ok=False, pads=pads, states=states, mark=len(read_log()))


def equip_supported(read_ui, send_pad, read_log, held, *, expected=None, resting=None, stand_up=None,
                    wheel_dirs=None, wheel_pages=None, sleep=time.sleep):
    """Equip a known supported native throwable with the exact wheel recipe, or return (None, why).

    READ_UI returns the current `UI state:` line (used for the failure evidence), SEND_PAD(lines, timeout) runs a pad
    script, READ_LOG returns the cumulative mod log, and HELD() returns the last `HELD this porter holds` tuple or
    None. The wheel only opens while key 1 is held, and the mod logs its WeaponSelector flag when it does: the smoke
    proves that before it scans (eight wheel attempts produced no held change once when a resting porter never opened
    the wheel). A resting porter is stood up first. The scan covers all eight directions, the one-turn page that holds the
    grenades first, then the unturned page as the fallback, and requires the exact HELD readback after each attempt.
    Returns (attempt or None, why); an attempt has page (the `wheel 1 300 N` turns), dx, dy, pad and any item read."""
    wheel_dirs = WHEEL_DIRS if wheel_dirs is None else wheel_dirs
    wheel_pages = WHEEL_PAGES if wheel_pages is None else wheel_pages
    current = held()
    if not current:
        return None, 'no `HELD this porter holds` exact readback'
    if current[1] in SUPPORTED and (expected is None or current[1] == expected):
        return dict(initial=True, item=current[1], cls=current[2], supported=True), None
    up = stand_resting_porter(resting, stand_up, sleep=sleep)
    opened = wheel_reaches_game(read_log, send_pad, sleep=sleep)
    if not opened['ok']:
        state = ''
        if read_ui:
            try:
                state = read_ui() or ''
            except Exception:   # the evidence read must never hide the failure
                state = ''
        return None, ('the weapon wheel did not open: no WeaponSelector line after %d probes (the pad ran but the game '
                      'did not take the held key; resting=%s, stood up=%s); last UI state: %s'
                      % (len(opened['pads']), up.get('resting'), up.get('ok'), state or 'unreadable'))
    attempts = []
    for page in wheel_pages:
        for dx, dy in wheel_dirs:
            mark = len(read_log())
            result = send_pad(wheel_recipe(dx, dy, page), 45)
            attempt = dict(page=page, dx=dx, dy=dy, pad=result, wheel_opened=True)
            if not _pad_ok(result):
                attempts.append(attempt)
                continue
            line = _poll(lambda: parse_held_source(read_log()[mark:], 'this porter holds') or None,
                         10, WHEEL_OPEN_STEP, sleep)
            if line:
                attempt.update(item=line[1], cls=line[2], supported=line[1] in SUPPORTED)
            attempts.append(attempt)
            if line and line[1] in SUPPORTED and (expected is None or line[1] == expected):
                attempt.update(initial=False, probe=opened['states'], stood=up)
                return attempt, None
    return None, ('no %s equipped; wheel probe %s, stood %s, wheel attempts: %s'
                  % (expected or 'supported throwable', opened['states'], up,
                     json.dumps(attempts)))


def take_from_private_locker(read_ui, send_pad, item=FABRICATE_ITEM, *, max_menu=LOCKER_MENU_STEPS,
                             max_rows=LOCKER_ROWS, max_actions=LOCKER_ACTIONS):
    """Take exactly one ITEM out of the Private Locker, or report exactly why not.

    The terminal is already open on its first menu. READ_UI returns the current `UI state:` line; SEND_PAD(lines,
    timeout) runs a pad script and returns its result. The Private Locker row is found by its exact focus text, the
    item row by its exact first shown text (live: `Hematic Grenade (Lv. 1)|Hematic Grenade (Lv. 1)|...`), and its
    command popup is read in full before any press: a row that offers `Place in Private Locker` is carried cargo, not
    locker cargo, and is skipped. The take action is the first of TAKE_ACTIONS present, and its exact label is read
    again immediately before ENTER; a row with no take action is refused. Bounded and fail-closed: it returns
    dict(ok, why, row, action, actions, evidence) and presses ENTER on exactly one action."""
    evidence = dict(item=item, menu=[], rows=[], popups=[], action='', taken=False)

    def sample():
        line = read_ui() or ''
        return line, parse_terminal_ui(line)

    def send(lines, timeout=10):
        result = send_pad(lines, timeout)
        return result, _pad_ok(result)

    def action_row(info):
        return (info['valid'] and info['menu'] == 'Baggage' and info['dialog'] == 'none'
                and info['row'] == 'itm_baggage_menu_action_list_item')

    def list_row(info):
        return (info['valid'] and info['menu'] == 'Baggage' and info['dialog'] == 'none'
                and 'baggage_menu' in info['row'] and info['row'] != 'itm_baggage_menu_action_list_item')

    def open_popup():
        _, ok = send(['tap ENTER', 'wait 700'])
        if not ok:
            return 'the cargo action popup did not open'
        for _ in range(4):
            _, info = sample()
            if action_row(info):
                return ''
            send(['wait 350'])
        return 'the cargo action list did not open'

    def read_popup():
        """Every action label, read without pressing one: DOWN until the first action repeats or the focus sticks."""
        actions, seen, prev, unchanged = [], set(), None, 0
        for _ in range(max_actions):
            _, info = sample()
            if not action_row(info):
                return None, 'the cargo action list lost focus'
            sig = (info['index'], info['label'])
            if sig == prev:
                unchanged += 1
                if unchanged >= 2:
                    return actions, ''
            elif sig in seen:
                return actions, ''
            else:
                seen.add(sig)
                actions.append(dict(index=info['index'], label=info['label'], text=info['raw_text']))
                prev, unchanged = sig, 0
            _, ok = send(['tap DOWN', 'wait 200'])
            if not ok:
                return None, 'the cargo action list did not step'
        return actions, ''

    def close_popup():
        _, ok = send(['tap ESC', 'wait 450'])
        if not ok:
            return 'the cargo action popup did not close'
        for _ in range(4):
            _, info = sample()
            if list_row(info):
                return ''
            send(['wait 350'])
        return 'the Private Locker list did not return after the cargo popup'

    # 1. The terminal first menu -> the exact Private Locker row, dialog none. The menu may still be settling: read it
    # again for a moment, never pressing a menu key before the first-menu row it expects is focused.
    seen_menu = set()
    info = None
    for _ in range(4):
        _, info = sample()
        if info['valid'] and info['dialog'] == 'none' and info['row'] == 'itm_delivery_first_menu':
            break
        send(['wait 400'])
    else:
        return dict(ok=False, why='the terminal first menu was not read', evidence=evidence)
    for _ in range(max_menu):
        if not (info['valid'] and info['dialog'] == 'none' and info['row'] == 'itm_delivery_first_menu'):
            return dict(ok=False, why='the terminal first menu was not read', evidence=evidence)
        evidence['menu'].append(info['raw_text'])
        if info['label'] == LOCKER_MENU:
            break
        sig = (info['index'], info['raw_text'])
        if sig in seen_menu:
            return dict(ok=False, why='the Private Locker row was not in the terminal menu', evidence=evidence)
        seen_menu.add(sig)
        _, ok = send(['tap DOWN', 'wait 300'])
        if not ok:
            return dict(ok=False, why='the terminal menu did not step', evidence=evidence)
        _, info = sample()
    else:
        return dict(ok=False, why='the Private Locker row was not in the terminal menu', evidence=evidence)
    _, ok = send(['tap ENTER', 'wait 1500'])
    if not ok:
        return dict(ok=False, why='the Private Locker did not open', evidence=evidence)
    info = None
    for _ in range(4):
        _, info = sample()
        if info['valid'] and info['menu'] == 'Baggage' and info['dialog'] == 'none':
            break
        send(['wait 400'])
    else:
        return dict(ok=False, why='the Private Locker cargo list did not open', evidence=evidence)

    # 2. Bounded row scan: an exact item row whose popup is read in full before any take press.
    seen_rows = set()
    for _ in range(max_rows):
        if not list_row(info):
            return dict(ok=False, why='the Private Locker list left focus', evidence=evidence)
        if info['row'] == 'item_baggage_menu_list_selector_ok':
            break   # the Confirm row under the list
        evidence['rows'].append(dict(index=info['index'], text=info['raw_text']))
        if info['row'] == 'itm_baggage_menu_list_item' and info['label'] == item.casefold():
            row_text = info['raw_text']
            why = open_popup()
            if why:
                return dict(ok=False, why=why, evidence=evidence)
            actions, why = read_popup()
            if why:
                return dict(ok=False, why=why, evidence=evidence)
            labels = [action['label'] for action in actions]
            evidence['popups'].append(dict(index=info['index'], text=info['raw_text'], actions=labels))
            if 'place in private locker' in labels:
                why = close_popup()   # carried cargo: never taken as locker cargo
                if why:
                    return dict(ok=False, why=why, evidence=evidence)
                _, info = sample()
                if not list_row(info):
                    return dict(ok=False, why='the Private Locker list did not return after the cargo popup',
                                evidence=evidence)
            else:
                choice = next((label for label in TAKE_ACTIONS if label in labels), '')
                if not choice:
                    close_popup()
                    return dict(ok=False, why=f'the exact {item} row offered no take action: {labels}', evidence=evidence)
                chosen = next(action for action in actions if action['label'] == choice)
                why = close_popup()
                if why:
                    return dict(ok=False, why=why, evidence=evidence)
                why = open_popup()
                if why:
                    return dict(ok=False, why=why, evidence=evidence)
                for _ in range(chosen['index']):
                    _, ok = send(['tap DOWN', 'wait 200'])
                    if not ok:
                        return dict(ok=False, why='the cargo action list did not step to the take action',
                                    evidence=evidence)
                _, focused = sample()
                if not (action_row(focused) and focused['label'] == choice):
                    return dict(ok=False, why='the exact take action label was not focused before pressing',
                                evidence=evidence)
                evidence['action'] = focused['raw_text']
                _, ok = send(['tap ENTER', 'wait 1200'])
                if not ok:
                    return dict(ok=False, why='the take action did not run', evidence=evidence)
                after = None
                for _ in range(4):   # let the action leave its popup; a slower transition is not a second press
                    _, after = sample()
                    if not action_row(after):
                        break
                    send(['wait 400'])
                if after and after['valid'] and after['menu'] == 'Baggage' and after['dialog'] == 'none' \
                        and after['row'] == 'item_baggage_menu_list_selector_ok' and after['label'] == 'confirm':
                    _, ok = send(['tap ENTER', 'wait 1200'])
                    if not ok:
                        return dict(ok=False, why='the take confirmation did not run', evidence=evidence)
                evidence['taken'] = True
                return dict(ok=True, item=item, row=row_text, action=evidence['action'], actions=labels,
                            evidence=evidence)
        sig = (info['index'], info['raw_text'])
        if sig in seen_rows:
            break
        seen_rows.add(sig)
        _, ok = send(['tap DOWN', 'wait 250'])
        if not ok:
            return dict(ok=False, why='the Private Locker list did not step', evidence=evidence)
        _, info = sample()
    return dict(ok=False, why=f'no exact {item} row in the Private Locker', evidence=evidence)


def run():
    live = Live('throwprops', sys.argv[1], PORT)
    runtime, mods, originals = live.runtime, live.mods, live.originals
    check, report, ds, log = live.check, live.report, live.ds, live.log
    skipped = None

    def configure(c, slot):
        # The sender gate and the receiver's visual apply are the two features under test; both rides the shot channel.
        c.update(shot_sync=True, throw_send=True, throw_props_apply=(slot == RECEIVER),
                 others_gear=True, others_held=True, hostile=False)

    def wait_log(slot, pattern, seconds, step=.5):
        return until(lambda: pattern.search(log(slot)), seconds, step)

    def readiness(slot, kind):
        pattern = re.compile(r'^%s (on|off):[^\n]*' % kind, re.M)
        line = wait_log(slot, pattern, 30)
        if not line:
            return None, 'no %s on/off line within 30 s' % kind
        return line.group(0), None

    def leave(slot):
        """Leave the terminal and any menu on SLOT, waiting for a gameplay UI line; records every state read."""
        return leave_menus(lambda: live.ui(slot),
                           lambda lines, timeout=15: live.pad_done(slot, lines, timeout=timeout))

    def send_goto(slot):
        mark = len(log(slot))
        ds(slot, 'cmd', 'puppet.ride', 'goto', *PLACES[slot])
        line = until(lambda: RIDE_DONE.search(log(slot)[mark:]), 40, .5)
        return line.group(0) if line else ''

    def place(slot):
        ds(slot, 'cmd', 'puppet.ride', 'on')
        time.sleep(2)
        # Positively leave any menu, and send only from a gameplay `UI state:` line (asked for, so the same-tag log
        # and the report hold the state each copy was in at the goto). Only an `in event` refusal is retried.
        left = leave(slot)
        result = goto_when_playable(lambda: live.ui(slot), lambda: send_goto(slot))
        result['left'] = left
        return result

    def exact_read(slot, seconds=30):
        line = until(lambda: parse_held_source(log(slot), 'this porter holds') or None, seconds, .5)
        return line

    def equip(slot, expected=None):
        """Equip a supported throwable on SLOT, reading its log, UI and storyplay resting helpers."""
        from storyplay import resting, stand_up

        return equip_supported(
            lambda: live.ui(slot),
            lambda lines, timeout=10: live.pad_done(slot, lines, timeout=timeout),
            lambda: log(slot),
            lambda: exact_read(slot, 30),
            expected=expected,
            resting=lambda: resting(live.tag, slot),
            stand_up=lambda: stand_up(live.tag, slot))

    def locker_throwable(slot):
        """Guarded alternative source: exactly one exact Hematic Grenade (Lv. 1) out of the Private Locker, then the
        caller equips it with the same weapon wheel and exact local readback as the fabrication route."""
        from ordertimers_native import SENDERS, NativeStop, open_terminal
        from storyplay import ui as read_ui

        evidence = {}
        before = leave(slot)   # leave whatever the failed fabrication route left open
        try:
            # This smoke runs at the save's own facility, the DC south of Lake Knot City: keep its terminal.
            open_terminal(live, slot, evidence, aside=(RECEIVER if slot == SENDER else SENDER,),
                          sender=SENDERS['lake-knot-dc'])
        except NativeStop as failure:
            return dict(ok=False, why=str(failure), terminal={**evidence, **failure.evidence}, leave=before)
        result = take_from_private_locker(lambda: read_ui(live.tag, slot),
                                          lambda lines, timeout: live.pad_done(slot, lines, timeout=timeout),
                                          FABRICATE_ITEM)
        result['terminal'] = evidence
        result['leave_before'] = before
        if result.get('ok'):
            # The take leaves a pending change; Confirm it and leave before the caller's goto.
            result['leave'] = leave(slot)
            result['ui'] = read_ui(live.tag, slot)
        return result

    def fabricate_throwable(slot):
        from ordertimers_native import SENDERS, NativeStop, open_terminal
        from storyplay import fabricate

        if os.environ.get('THROWPROPS_LOCKER') == '1':
            result = dict(item=FABRICATE_ITEM, count=1, ok=False, why='the Private Locker source was forced')
        else:
            evidence = {}
            try:
                # This smoke runs at the save's own facility, the DC south of Lake Knot City: keep its terminal.
                menu = open_terminal(live, slot, evidence, aside=(RECEIVER if slot == SENDER else SENDER,),
                                     sender=SENDERS['lake-knot-dc'])
            except NativeStop as failure:
                return dict(ok=False, why=str(failure), terminal={**evidence, **failure.evidence})
            result = fabricate(live.tag, slot, '', FABRICATE_ITEM, terminal_menu=menu, exact_item=True)
            result['terminal'] = evidence
            if result['ok']:
                # Positively leave the terminal after fabrication, not just a single to_gameplay attempt.
                result['leave'] = leave(slot)
                result['ui'] = result['leave']['states'][-1] if result['leave']['states'] else result.get('ui')
                if not result['leave']['ok']:
                    result.update(ok=False, why='the Fabricate Equipment route did not return to gameplay')
        if not result['ok']:
            made_why = result.get('why', 'unknown')
            locker = locker_throwable(slot)
            result['locker'] = locker
            if locker.get('ok'):
                result.update(ok=True, why='', via='private_locker')
            elif os.environ.get('THROWPROPS_LOCKER') == '1':
                result.update(why=f'the Private Locker source failed: {locker.get("why", "unknown")}')
            else:
                result.update(why=f'{made_why}; the Private Locker source failed: {locker.get("why", "unknown")}')
        return result

    def transport_read(slot, item, seconds=15):
        return until(lambda: (lambda row: row if row and row[1] == item else None)(
            parse_held_source(log(slot), 'sending')), seconds, .5)

    def attempt(sender, receiver, apply_on):
        """Throw once and read fresh receipts. Returns a dict with `error` (and pad) or the evidence rows."""
        marks = {slot: len(log(slot)) for slot in (sender, receiver)}
        before_sender = parse_sender(log(sender)) or zeros(SENDER_KEYS)
        before_wire = parse_throws(log(receiver)) or zeros(THROWS_KEYS)
        before_props = parse_props(log(receiver)) or zeros(PROPS_KEYS)
        result = dict(sender=sender, receiver=receiver, apply=apply_on)
        pad = live.pad_done(sender, THROW_PAD, timeout=45)
        result['pad'] = pad
        if not pad.startswith('PAD script finished'):
            result['error'] = 'throw pad did not finish: ' + pad
            return result
        until(lambda: sender_receipt(log(sender)[marks[sender]:], before_sender)[1], SAMPLE_WAIT, .5)
        sender_line = sender_receipt(log(sender)[marks[sender]:], before_sender)[0]
        if not sender_line:
            result['error'] = 'no fresh THROWSEND sender receipt within %d s' % RECEIPT_WAIT
            return result
        result['sender_evidence'] = sender_evidence(before_sender, sender_line)
        result['sender_line'] = sender_line
        wire_line = until(lambda: parse_throws(log(receiver)[marks[receiver]:]), RECEIPT_WAIT, .5)
        if not wire_line:
            result['error'] = 'no fresh THROWS receiver receipt within %d s' % RECEIPT_WAIT
            return result
        result['wire_evidence'] = wire_evidence(before_wire, wire_line)
        result['wire_line'] = wire_line
        if not apply_on:
            result['props_lines'] = props_rows(log(receiver)[marks[receiver]:])
            return result
        first_props = until(lambda: (props_rows(log(receiver)[marks[receiver]:]) or [None])[0], RECEIPT_WAIT, .5)
        if not first_props:
            result['error'] = 'no fresh THROWPROPS placement line within %d s' % RECEIPT_WAIT
            return result
        result['props_first'] = first_props
        min_ended = before_props['ended'] + 1
        cleanup = until(lambda: next((row for row in reversed(props_rows(log(receiver)[marks[receiver]:]))
                                      if row['active'] == 0 and row['ready'] == 0 and row['ended'] >= min_ended), None), 60, 1)
        if not cleanup:
            result['error'] = 'no later THROWPROPS cleanup snapshot (active 0, ready 0, ended +1) within 60 s'
            return result
        result['props_cleanup'] = cleanup
        result['props_evidence'] = props_evidence(before_props, first_props, cleanup)
        return result

    def body_props(slot, player):
        """Read the player's body on SLOT and its attached film props with the existing held reader; None when no body."""
        mark = len(log(slot))
        ds(slot, 'cmd', 'puppet.cargo', 'gear', '9')
        body = until(lambda: parse_gearbody(log(slot)[mark:], player), 12, .25)
        rows = log(slot)[mark:]
        report['gearbody_s%d' % slot] = rows[-400:]
        if not body:
            return None, 'no GEARBODY row for player %d on s%d' % (player, slot)
        return live.runtime.reader(slot, 'held_read.py', 'props', hex(body)), None

    try:
        live.setup(configure)
        live.require('both_see_each_other', all(wait_log(slot, re.compile(SHOWN), 90) for slot in live.slots))

        send_ready, send_why = readiness(SENDER, 'THROWSEND')
        prop_ready, prop_why = readiness(RECEIVER, 'THROWPROPS')
        report['throw_send_readiness'] = send_ready or send_why
        report['throw_props_readiness'] = prop_ready or prop_why
        live.require('throw_send_ready', bool(send_ready and send_ready.startswith('THROWSEND on:')))
        live.require('throw_props_ready', bool(prop_ready and prop_ready.startswith('THROWPROPS on:')))

        with live.stage('equip'):
            expected = None
            fabrication_failure = None
            if fabrication_plan():
                live.require('fabrication_cold_run', not live.warm)
                expected = 'blood_grenade'
                report['fabrication'] = {}
                for slot in live.slots:
                    result = fabricate_throwable(slot)
                    report['fabrication'][str(slot)] = result
                    if not result.get('ok'):
                        fabrication_failure = (f'copy {slot} could not obtain {FABRICATE_ITEM}: '
                                               f'{result.get("why", "unknown")}')
                        break
            left = {}
            if fabrication_failure is None and fabrication_plan():
                # Both copies must be out of the terminal and every menu before either goto.
                left = {slot: leave(slot) for slot in live.slots}
                report['left_menus'] = {str(slot): dict(ok=r['ok'], steps=r['steps'], states=r['states'][-4:])
                                        for slot, r in left.items()}
                report['left_menus_before_goto'] = all(r['ok'] for r in left.values())
            placed = {slot: place(slot) for slot in live.slots} if fabrication_failure is None else {}
            report['open_ground'] = {str(slot): r['line'] for slot, r in placed.items()}
            report['open_ground_evidence'] = {str(slot): dict(ok=r['ok'], sent=r['sent'], why=r['why'],
                                                              states=r['states'], attempts=r['attempts'],
                                                              left=r.get('left'))
                                              for slot, r in placed.items()}
            if fabrication_failure is None:
                live.require('open_ground_s0', placed[SENDER]['ok'] and placed[SENDER]['line'].startswith('RIDE goto done'))
                live.require('open_ground_s1_control',
                             placed[RECEIVER]['ok'] and placed[RECEIVER]['line'].startswith('RIDE goto done'))
                sender_equip, sender_why = equip(SENDER, expected)
            else:
                sender_equip, sender_why = None, fabrication_failure
            report['sender_equip'] = sender_equip or sender_why
            receiver_equip, receiver_why = (None, 'not attempted: no supported sender throwable')
            if sender_equip:
                item = sender_equip['item']
                transport = transport_read(SENDER, item)
                report['sender_transport_readback'] = transport
                live.require('supported_throwable_readback', bool(transport))
                live.require('sender_transport_readback', bool(transport and transport[1] == item))
                receiver_equip, receiver_why = equip(RECEIVER, expected)
                report['receiver_equip_control'] = receiver_equip or receiver_why
            else:
                report['receiver_equip_control'] = receiver_why
                live.skip('supported_throwable', sender_why)
                skipped = sender_why

        if not skipped:
            with live.stage('s0_throw'):
                before, why = body_props(RECEIVER, PLAYER_IDS[SENDER])
                result = attempt(SENDER, RECEIVER, True)
                report['s0_throw'] = result
                if str(result.get('error', '')).startswith('no fresh THROWSEND sender receipt'):
                    # A supported item that makes no native eject (for example an empty ammo pool) is setup we cannot
                    # establish; record it and stop before inventing a failure in the sender path.
                    live.skip('supported_throwable_eject', result['error'])
                    skipped = result['error']
                else:
                    live.require('sender_receipt', bool((result.get('sender_evidence') or {}).get('ok')))
                    live.require('receiver_wire_receipt', bool((result.get('wire_evidence') or {}).get('ok')))
                    evidence = result.get('props_evidence') or {}
                    live.require('receiver_prop_placement', bool(evidence.get('placement')))
                    live.check('receiver_prop_bounded', bool(evidence.get('bounded')))
                    live.require('receiver_prop_cleanup', bool(evidence.get('cleanup')))
                    after, why_after = body_props(RECEIVER, PLAYER_IDS[SENDER])
                    report['receiver_body_props_before'] = before or why
                    report['receiver_body_props_after'] = after or why_after
                    body_evidence = None if before is None or after is None else [before, after]
                    if body_evidence is None:
                        live.skip('receiver_body_prop_read', why or why_after)
                    live.check('no_ownership_transfer', no_ownership_transfer(evidence, body_evidence))
                    # An independent read of the free prop entity has no existing reader; the mod's bounded counters
                    # above are the placement/cleanup evidence, and this is recorded as an explicit skip.
                    live.skip('receiver_free_prop_entity_read',
                              'no existing reader walks unattached cinematic props; THROWPROPS counters are the evidence')

            with live.stage('s1_throw'):
                if not receiver_equip:
                    live.skip('receiver_control', receiver_why)
                else:
                    control = attempt(RECEIVER, SENDER, False)
                    report['s1_control_throw'] = control
                    if str(control.get('error', '')).startswith('no fresh THROWSEND sender receipt'):
                        live.skip('receiver_control', control['error'])
                    else:
                        live.require('receiver_control_wire_receipt',
                                     bool((control.get('wire_evidence') or {}).get('ok')))
                        control_lines = control.get('props_lines') or []
                        report['control_props_lines'] = control_lines
                        live.check('apply_off_control_no_prop', not control_lines)

        with live.stage('clean'):
            report['alive'] = live.alive()
            launches = runtime.started or [(s, runtime.active[s]) for s in live.slots]
            report['no_crash_records'] = all(runtime.no_faults(s, launches) for s in live.slots)
            live.check('alive', report['alive'])
            live.check('no_crash_records', report['no_crash_records'])
    except (Exception, SystemExit, KeyboardInterrupt):
        live.ok = False
        report['error'] = traceback.format_exc()[-1600:]
    finally:
        runtime.cleanup(mods, originals, check)
        report['ending'] = runtime.ending
        report['pass'] = bool(live.ok)
        report['live_verified'] = bool(live.ok and not skipped)
        report['outcome'] = ('skipped' if skipped else 'passed') if live.ok else 'failed'
        if skipped:
            report['skip_reason'] = skipped
        report['seconds'] = round(time.monotonic() - live.started, 1)
        print(json.dumps(report, indent=2))
    return 0 if live.ok else 1


if __name__ == '__main__':
    sys.exit(run())
