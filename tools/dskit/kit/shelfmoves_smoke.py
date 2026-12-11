#!/usr/bin/env python3
"""The cargo menu's move and the case ledger's shelves: a refused store and the same store allowed, between two real games.

Usage: dskit smoke shelfmoves TAG [--dry|--plan]. Always cold (it leaves the crate in a locker on the disposable copies).

Mod `shelfmove.*` (C2; game_offsets.md "The cargo menu's move") hooks the game's one move function `0x2d1a590`: every take,
store, swap and recycle at a locker, a postbox or a terminal goes through it, and returning its own refusal value (3) leaves
the menu with nothing moved. The lab verb `shelfmove verify | veto BOX... | off` installs that hook only for a test; with no
policy it is not installed at all. This smoke proves the exact native path on the one thing the case ledger uses it for: a
case held on a shelf stays on the shelf when the policy refuses the store, and the same store moves it (and the ledger) once
the policy is off.

Two group-play copies (`group_live.Live`, baseline ep3-28h, `case_ledger` on in both, server rule `cargo=on`). Stages:
 crate   as ledgerstorage: s0 makes a Resins crate 2 m behind him and picks it up with the game's own E. Hard: exactly one
         new ledger case, `porter`, s0's account; s1's game shows no copy within 40 s.
 verify  `shelfmove verify` (read-only, installs nothing): the three pins of the move and the MULE post's add match this
         image. A mismatch records the reason and skips the hook stages; it never falls back to another address.
 refuse  s0 at the Lake Knot terminal, crate on his back. `shelfmove veto locker` then bounded fail-closed focus staging
         of Private Locker (`itm_delivery_first_menu` -> Private Locker; read-only scan of the `menu=Baggage` list that
         inspects every `Resins (40)` row's command popup to separate locker cargo from carried-on-back cargo, fails closed
         with no store/confirm input if carried identity or carried-section matching is missing or ambiguous, then selects
         `Place in Private Locker` on the unique carried row and confirms). `SHELFMOVES_LOCKER_PAD` overrides with a raw pad
         script when explicitly set in the environment. Hard: the `SHELFMOVE` counters show a move that touched the private
         locker and was vetoed; the record still reads loc 2, carrier 1 (on the porter); the ledger's case is still `porter`
         with s0's account and the same id; the terminal is left and the game is in gameplay again; no `CASES put|take` line
         names the case.
 store   `shelfmove off`; the same terminal and bounded fail-closed staging again, with no policy. Hard: the record reads loc 2
         with carrier 14 (TerminalShelf) or 7 (the online terminal's own carrier), the server says the same case id is
         `shelf`, s1's game still shows no copy, and there is still at most one new live case.
 posts   read-only: `wcargo posts near R` on both games names the same MULE-post records (construction id and slot kind,
         item family and hash, place). Then `shelfmove veto mule` installs the MULE box policy (`SHELFMOVE veto on`) and
         `off` removes it; nothing is moved. Driving a MULE post's own menu is marked a skip unless SHELFMOVES_POST_PAD and
         SHELFMOVES_POST_STANCE are given: no post stance in the current area is assumed.
 clean   both alive, no crash/fault record, no `CASES` refusal and no `SHELFMOVE refused` line; no game save was asked for.
         The standard ending compares the real saves (a warning only, per the lab profile).

Pads are verified from ledgerstorage (the locker sequence) and are overridable: an empty variable turns a stage into a
marked skip, never a fabricated pass. The pads count rows of the ep3-28h load; another save needs another count. Nothing
here saves the game: the crate is left in the locker on the disposable copies and the standard ending stops them.
"""
from feature_smoke import entry
import os
import re


def _downs(n, ms):
    return ';'.join(['tap DOWN;wait %d' % ms] * n)


CONFIRM = 'point 0.234 0.80 1500 LMB'
DEFAULT_PADS = {
    # Seen live 2026-12-03 (ledgerstorage, ep3-28h): the online terminal's seventh page is the Private Locker, 11 locker
    # items then the back's ten; its list is Attach to Suit / Carry by Hand / Place in Private Locker / Offload and Confirm
    # is the same click. ESC would undo a store.
    'SHELFMOVES_LOCKER_PAD': _downs(6, 300) + ';tap ENTER;wait 3000;' + _downs(20, 200) + ';tap ENTER;wait 1500;tap DOWN;wait 300;tap DOWN;wait 400;tap ENTER;wait 2500;' + CONFIRM + ';wait 3000',
    # Opt-in only: a MULE post opens with F held about 9 s and has the same per-item command popup. The stance and the row
    # count depend on the save; the read-only posts stage runs without this.
    'SHELFMOVES_POST_PAD': '',
}
PAD_NAMES = ('SHELFMOVES_LOCKER_PAD', 'SHELFMOVES_POST_PAD')
PAD_LINE = re.compile(r'(tap|key|press) [A-Z0-9+]+( \d{1,4})?|click [LRM]( \d{1,4})?|wait \d{1,5}|point (0(\.\d+)?|1(\.0+)?) (0(\.\d+)?|1(\.0+)?) \d{1,5}( [A-Z0-9+]+)?')


def pad_script(name, env=os.environ):
    """A `;`-separated pad script from the environment, else the live-found default; an empty variable turns it off."""
    lines = [m.strip() for m in env.get(name, DEFAULT_PADS.get(name, '')).split(';') if m.strip()]
    for m in lines:
        if not PAD_LINE.fullmatch(m):
            raise SystemExit(f'{name}: {m!r} is not a tap, key, press, click, point or wait line')
    return lines


RESINS = 0x0782598d   # 125983117
MAX_MENU_STEPS = 12
MAX_CARGO_STEPS = 60
MAX_ACTION_STEPS = 12
MAX_TRANSITION_READS = 4
STUCK_LIMIT = 2


def parse_locker_ui(line):
    """Parse one `UI state:` line inside the native terminal/baggage menu. Returns valid=False when unreadable."""
    out = dict(valid=False, menu='', row='', index=None, label='', raw_text='', dialog='')
    if not line or not line.startswith('UI state: menu ') or 'TerminalOperation' not in line:
        return out
    m_menu = re.search(r' menu=([^ ]+)', line)
    m_dialog = re.search(r' dialog=([^ ]+)', line)
    m_focus = re.search(r' focus=([^# ]+)(?:#(\d+))? text="([^"]*)"', line)
    if not m_focus:
        return out
    raw_text = m_focus[3]
    out.update(
        valid=True,
        menu=m_menu[1] if m_menu else '',
        row=m_focus[1],
        index=int(m_focus[2]) if m_focus[2] is not None else None,
        label=raw_text.split('|', 1)[0].strip().casefold(),
        raw_text=raw_text,
        dialog=m_dialog[1] if m_dialog else '',
    )
    return out


def locker_focus(line):
    """Native terminal focus text, with the menu and action layer kept distinct."""
    info = parse_locker_ui(line)
    return (info['row'], info['label']) if info['valid'] else ('', '')


def locker_menu(row, label):
    return row == 'itm_delivery_first_menu' and label == 'place items into, or remove them from, a private locker.'


def resin_item(row, label):
    return row == 'itm_baggage_menu_list_item' and label == 'resins (40)'


def locker_action(row, label):
    return row == 'itm_baggage_menu_action_list_item' and label == 'place in private locker'


def confirm_item(row, label):
    return row == 'item_baggage_menu_list_selector_ok' and label == 'confirm'


def baggage_list_row(row):
    """Rows the baggage list scan may stand on (items or baggage list headers, never action popups or Confirm)."""
    return bool(row) and 'baggage_menu' in row and row not in ('itm_baggage_menu_action_list_item', 'item_baggage_menu_list_selector_ok')


def classify_cargo_actions(actions):
    """Classify a cargo row from the complete set of labels in its command popup.

    - 'carried_back': offers 'place in private locker' and omits 'carry on back' (cargo currently on Sam's back).
    - 'locker': omits 'place in private locker' (already in Private Locker, or non-storable; any move action on a
      locker item is a Take from Box::Locker and would trip `shelfmove veto locker` on the wrong item).
    - 'other_storable': offers both 'place in private locker' and 'carry on back' (truck, suit, or hand cargo).
    - 'unknown': empty or unreadable action list.
    """
    labels = {a.strip().casefold() for a in actions if a and a.strip()}
    if not labels:
        return 'unknown'
    if 'place in private locker' not in labels:
        return 'locker'
    if 'carry on back' in labels:
        return 'other_storable'
    return 'carried_back'


def carried_resins_identity_error(tracked_record, carried_resins, expected_item=RESINS):
    """Fail-closed pre-check before touching the terminal UI: the tracked Resins crate must be the sole carried one on s0."""
    if not tracked_record or tracked_record.get('item') != expected_item:
        return 'tracked Resins (40) cargo record is missing or unreadable'
    if not (tracked_record.get('loc') == 2 and tracked_record.get('carrier') == 1):
        return 'tracked Resins (40) cargo record is not on s0\'s back (loc=%s carrier=%s)' % (
            tracked_record.get('loc'), tracked_record.get('carrier'))
    if carried_resins != 1:
        return 'ambiguous carried Resins (40) count: expected 1 on s0, read %r' % (carried_resins,)
    return ''


def _pad_ok(result):
    return isinstance(result, str) and result.startswith('PAD script finished')


def stage_private_locker_store(read_ui, send_pad, tracked_record, carried_resins, trace=None, candidates=None,
                               max_menu=MAX_MENU_STEPS, max_cargo=MAX_CARGO_STEPS, max_actions=MAX_ACTION_STEPS):
    """Bounded fail-closed staging of `Place in Private Locker` on the unique carried-on-back Resins (40) crate.

    Uses only the existing UI reader (`read_ui`) and pad runner (`send_pad`). Performs a read-only pass across the full
    `menu=Baggage` list first (inspecting every `Resins (40)` row's action popup with ENTER/ESC, never executing a move),
    separating locker cargo from carried-on-back cargo. Sends no store or confirm input when identity or section matching
    is missing, contradictory, incomplete, or ambiguous.
    """
    err = carried_resins_identity_error(tracked_record, carried_resins)
    if err:
        return err

    def sample():
        line = read_ui() or ''
        if trace is not None:
            trace.append(line[:350])
        return line, parse_locker_ui(line)

    def send(lines, timeout=10):
        res = send_pad(lines, timeout)
        return res, _pad_ok(res)

    def inspect_popup():
        res, ok = send(['tap ENTER', 'wait 550'], timeout=10)
        if not ok:
            return None, '', None, 'pad failed opening cargo action popup: %s' % res
        info = None
        for attempt in range(MAX_TRANSITION_READS):
            _, info = sample()
            if info['valid'] and info['menu'] == 'Baggage' and info['dialog'] == 'none' and info['row'] == 'itm_baggage_menu_action_list_item':
                break
            if attempt + 1 < MAX_TRANSITION_READS and info['valid'] and info['menu'] == 'Baggage' and info['dialog'] == 'none' and info['row'] == 'itm_baggage_menu_list_item':
                res, ok = send(['wait 350'], timeout=10)
                if not ok:
                    return None, '', info, 'pad failed waiting for action popup: %s' % res
                continue
            return None, '', info, 'action list did not open for Resins (40)'
        first_sig = (info['row'], info['index'], info['raw_text'])
        prev_sig = first_sig
        actions = [info['label']]
        unchanged = 0
        ended = ''
        for _ in range(max_actions):
            res, ok = send(['tap DOWN', 'wait 180'], timeout=10)
            if not ok:
                return None, '', info, 'pad failed stepping action popup: %s' % res
            _, info = sample()
            if not (info['valid'] and info['menu'] == 'Baggage' and info['dialog'] == 'none' and info['row'] == 'itm_baggage_menu_action_list_item'):
                return None, '', info, 'action list lost focus while inspecting Resins (40)'
            sig = (info['row'], info['index'], info['raw_text'])
            if sig == prev_sig:
                unchanged += 1
                if unchanged >= STUCK_LIMIT:
                    ended = 'stuck'
                    break
                continue
            unchanged = 0
            if sig == first_sig:
                ended = 'wrap'
                break
            actions.append(info['label'])
            prev_sig = sig
        if not ended:
            return None, '', info, 'action list exceeded %d-step bound without completing' % max_actions
        return actions, ended, info, ''

    def close_popup():
        res, ok = send(['tap ESC', 'wait 450'], timeout=10)
        if not ok:
            return None, 'pad failed closing action popup: %s' % res
        info = None
        for attempt in range(MAX_TRANSITION_READS):
            _, info = sample()
            if info['valid'] and info['menu'] == 'Baggage' and info['dialog'] == 'none' and info['row'] == 'itm_baggage_menu_list_item':
                return info, ''
            if attempt + 1 < MAX_TRANSITION_READS and info['valid'] and info['menu'] == 'Baggage' and info['dialog'] == 'none' and info['row'] == 'itm_baggage_menu_action_list_item':
                res, ok = send(['wait 350'], timeout=10)
                if not ok:
                    return info, 'pad failed waiting for action popup to close: %s' % res
                continue
            break
        return info, 'cargo list did not return after closing action popup'

    def select_and_confirm(popup_ended, info):
        direction = 'UP' if popup_ended == 'stuck' else 'DOWN'
        if not locker_action(info['row'], info['label']):
            first_sig = (info['row'], info['index'], info['raw_text'])
            prev_sig = first_sig
            unchanged = 0
            found = False
            for _ in range(max_actions):
                res, ok = send([f'tap {direction}', 'wait 180'], timeout=10)
                if not ok:
                    return 'pad failed selecting locker action: %s' % res
                _, info = sample()
                if not (info['valid'] and info['menu'] == 'Baggage' and info['dialog'] == 'none' and info['row'] == 'itm_baggage_menu_action_list_item'):
                    return 'action list lost focus before Place in Private Locker'
                if locker_action(info['row'], info['label']):
                    found = True
                    break
                sig = (info['row'], info['index'], info['raw_text'])
                if sig == prev_sig:
                    unchanged += 1
                    if unchanged >= STUCK_LIMIT:
                        break
                    continue
                unchanged = 0
                if sig == first_sig:
                    break
                prev_sig = sig
            if not found:
                close_popup()
                return 'Place in Private Locker was not focusable on the carried Resins (40) row'
        res, ok = send(['tap ENTER', 'wait 850'], timeout=10)
        if not ok:
            return 'pad failed pressing Place in Private Locker: %s' % res
        _, selected = sample()
        if confirm_item(selected['row'], selected['label']) and selected['dialog'] == 'none':
            res, _ = send(['tap ENTER', 'wait 1200'], timeout=15)
            return res
        if (selected['valid'] and selected['menu'] == 'Baggage' and selected['dialog'] == 'none'
                and selected['row'] == 'itm_baggage_menu_list_item'):
            res, _ = send([CONFIRM, 'wait 1200'], timeout=15)
            return res
        return 'the cargo list did not return after selecting the locker action'

    # 1. Terminal first menu -> Private Locker (exact focus label, dialog=none).
    first_menu_sig = None
    prev_menu_sig = None
    menu_unchanged = 0
    menu_found = False
    for step in range(max_menu + 1):
        _, info = sample()
        if not (info['valid'] and info['dialog'] == 'none' and info['row'] == 'itm_delivery_first_menu'):
            return 'private locker option was not observed'
        if locker_menu(info['row'], info['label']):
            menu_found = True
            break
        sig = (info['row'], info['index'], info['raw_text'])
        if step == 0:
            first_menu_sig = sig
        else:
            if sig == prev_menu_sig:
                menu_unchanged += 1
                if menu_unchanged >= STUCK_LIMIT:
                    break
            else:
                menu_unchanged = 0
                if sig == first_menu_sig:
                    break
        prev_menu_sig = sig
        if step == max_menu:
            break
        res, ok = send(['tap DOWN', 'wait 180'], timeout=10)
        if not ok:
            return 'pad failed stepping terminal menu: %s' % res
    if not menu_found:
        return 'private locker option was not observed'

    res, ok = send(['tap ENTER', 'wait 1200'], timeout=10)
    if not ok:
        return 'pad failed opening Private Locker: %s' % res

    info = None
    for attempt in range(MAX_TRANSITION_READS):
        _, info = sample()
        if info['valid'] and info['menu'] == 'Baggage' and info['dialog'] == 'none':
            break
        if attempt + 1 < MAX_TRANSITION_READS and info['valid'] and info['row'] == 'itm_delivery_first_menu' and info['dialog'] == 'none':
            res, ok = send(['wait 400'], timeout=10)
            if not ok:
                return 'pad failed waiting for Private Locker cargo list: %s' % res
            continue
        return 'private locker cargo list did not open'

    # 2. Read-only bounded pass over the full cargo list to classify every Resins (40) row.
    first_sig = None
    prev_sig = None
    unchanged = 0
    section_hint = ''
    ended = ''
    steps_taken = 0
    inspected = []
    for step in range(max_cargo + 1):
        if step > 0:
            _, info = sample()
        if not (info['valid'] and info['menu'] == 'Baggage' and info['dialog'] == 'none'):
            return 'unexpected UI state while scanning private locker cargo'
        if confirm_item(info['row'], info['label']):
            ended = 'confirm'
            break
        if not baggage_list_row(info['row']):
            return 'unexpected focus while scanning private locker cargo: %s' % info['row']
        sig = (info['row'], info['index'], info['raw_text'])
        if step == 0:
            first_sig = sig
        else:
            if sig == prev_sig:
                unchanged += 1
                if unchanged >= STUCK_LIMIT:
                    ended = 'stuck'
                    break
            else:
                unchanged = 0
                if sig == first_sig:
                    ended = 'wrap'
                    break
        if unchanged == 0:
            if info['row'] != 'itm_baggage_menu_list_item':
                section_hint = info['label']
            elif resin_item(info['row'], info['label']):
                actions, _, _, why = inspect_popup()
                if why:
                    return why
                back_info, close_why = close_popup()
                if close_why:
                    return close_why
                if not resin_item(back_info['row'], back_info['label']):
                    return 'focus moved off Resins (40) after closing action popup'
                kind = classify_cargo_actions(actions)
                row_record = dict(step=step, index=info['index'], text=info['raw_text'],
                                  section=section_hint, actions=actions, kind=kind)
                inspected.append(row_record)
                if candidates is not None:
                    candidates.append(row_record)
                info = back_info
                sig = (info['row'], info['index'], info['raw_text'])
        prev_sig = sig
        if step == max_cargo:
            break
        res, ok = send(['tap DOWN', 'wait 220'], timeout=10)
        if not ok:
            return 'pad failed stepping cargo list: %s' % res
        steps_taken += 1

    # 3. Fail-closed decision gate: require complete scan and exactly one carried-on-back Resins (40) match.
    if not ended:
        return 'private locker cargo list exceeded %d-row scan bound without completing' % max_cargo
    carried_matches = [c for c in inspected if c['kind'] == 'carried_back']
    if not carried_matches:
        if not inspected:
            return 'the Resins (40) cargo row was not observed'
        summary = ', '.join('#%s:%s(%s)' % (c['index'], c['kind'], '/'.join(c['actions'])) for c in inspected[:4])
        return 'no carried Resins (40) row offered Place in Private Locker (observed: %s)' % summary
    if len(carried_matches) > 1:
        return 'ambiguous: %d carried Resins (40) rows offered Place in Private Locker' % len(carried_matches)

    # 4. Return to the unique carried-on-back Resins (40) row, re-verify its popup, and select Place in Private Locker.
    return_dir = 'DOWN' if ended == 'wrap' else 'UP'
    for step in range(steps_taken + 4):
        if step > 0:
            res, ok = send([f'tap {return_dir}', 'wait 220'], timeout=10)
            if not ok:
                return 'pad failed returning to carried Resins (40) row: %s' % res
            _, info = sample()
        if not (info['valid'] and info['menu'] == 'Baggage' and info['dialog'] == 'none'):
            return 'unexpected UI state while returning to carried Resins (40) row'
        if step > 0 and confirm_item(info['row'], info['label']):
            return 'could not re-acquire the carried Resins (40) row before Confirm'
        if step > 0 and not baggage_list_row(info['row']):
            return 'unexpected focus while returning to carried Resins (40) row: %s' % info['row']
        if resin_item(info['row'], info['label']):
            actions, popup_ended, popup_info, why = inspect_popup()
            if why:
                return why
            if classify_cargo_actions(actions) == 'carried_back':
                return select_and_confirm(popup_ended, popup_info)
            back_info, close_why = close_popup()
            if close_why:
                return close_why
            info = back_info
    return 'could not re-acquire the carried Resins (40) row within step bound'


def plan_extra(env=os.environ):
    """The game-free part of --dry: the exact native/lab paths this scenario depends on, and its no-save promise."""
    return dict(prerequisites=dict(
        native='cargo menu move 0x2d1a590; MULE post add thunk 0x2cd1350 -> body 0x2cd6270',
        lab='shelfmove verify | veto locker|shared|post|mule|recycle|donation | off (puppet_probe, game thread)',
        verify='read-only pin check first: shelfmove verify installs nothing',
        locker_default='bounded fail-closed focus scan: exact carried-on-back Resins (40) vs locker cargo, no store input when missing or ambiguous',
        pads={n: bool(pad_script(n, env)) for n in PAD_NAMES},
        saves='read-only: no puppet.story save is requested; the standard ending compares the real saves'))


COUNT = re.compile(r'(\d+) (moves|touched a box|vetoed|unread)')
BOXES = re.compile(r', (private locker|shared locker|postbox|MULE post|recycle|donation) (\d+)')


def shelf_counts(line):
    """{moves, touched, vetoed, unread, boxes: {name: count}, hooked} from a `SHELFMOVE status` line."""
    out = dict(hooked=line.startswith('SHELFMOVE hooked'), moves=0, touched=0, vetoed=0, unread=0, boxes={})
    for n, what in COUNT.findall(line):
        out[{'moves': 'moves', 'touched a box': 'touched', 'vetoed': 'vetoed', 'unread': 'unread'}[what]] = int(n)
    for name, n in BOXES.findall(line):
        out['boxes'][name] = int(n)
    return out


def parse_posts(text):
    """The `WCARGO row=post` rows and the end row of a `wcargo posts` reply (read-only; the game's own fields)."""
    rows = []
    for m in re.finditer(r'^WCARGO row=post i=(\d+) construction=(\d+|\?) slot=(\d+|\?) cid=0x[0-9a-f]+ handle=0x[0-9a-f]+ '
                         r'hash=0x([0-9a-f]+) family=(\S+) cat=(\d+) loc=(\d+) guid=(\S+) at=([-\d.]+),([-\d.]+),([-\d.]+)',
                         text, re.M):
        rows.append(dict(index=int(m[1]), construction=m[2], slot=m[3], hash=m[4], family=m[5], cat=int(m[6]),
                         loc=int(m[7]), at=tuple(round(float(m[k]), 2) for k in (9, 10, 11))))
    facts = {}
    end = re.search(r'^WCARGO row=end posts=[^\n]*', text, re.M)
    if end:
        body = end.group(0)
        for key in ('posts', 'shown', 'named', 'truncated'):
            n = re.search(r'%s=(\d+)' % key, body)
            facts[key] = int(n[1]) if n else None
        facts['construction_manager'] = 'read' if 'construction_manager=read' in body else 'unreadable'
    return rows, facts


entry('shelfmoves', __doc__, __file__, lambda: dict(
    stages=['crate', 'verify', 'refuse', 'store', 'posts', 'clean'], baseline='ep3-28h', policy_set='cargo=on',
    pads={n: pad_script(n) for n in PAD_NAMES}, **plan_extra(),
    unverified='the pads are ledgerstorage/ep3-28h row counts; the MULE post menu needs SHELFMOVES_POST_PAD and SHELFMOVES_POST_STANCE'))
import subprocess
import sys
import time
import traceback
from group_live import Live, until

live = Live('shelfmoves', sys.argv[1], 48082)
if live.warm:
    raise SystemExit('shelfmoves: run it cold: the crate ends in a locker, so a warm session is not left as it was found')
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log
SPOT = (1060.0, 410.0)   # where the crate lands from a porter at 1058,410 facing west
Z = '143.63'
PICKUP = ['tap C', 'wait 1500', 'tap C', 'wait 2500', 'tap E 200', 'wait 3000']
# Lake Knot's terminal as lockers_smoke opens it: F opens it only from here (a hold; the mod logs TerminalOperation).
TERMINAL = ('1052.25', '410.97', Z, '291.1')
TERMINAL_TRIES = ((TERMINAL, ''), (TERMINAL, 'key W 250;wait 800'), (('1052.25', '410.97', Z, '324.5'), ''),
                  (('1052.25', '410.97', Z, '324.5'), 'key W 250;wait 800'))
REFUSAL = re.compile(r'^CASES [^\n]*(?:status [45]\d\d|not applied|refused|no record of|unavailable|could not be read)[^\n]*', re.M)
SHELFMOVE_REFUSED = re.compile(r'^SHELFMOVE (?:refused|verify: [^\n]*differs)[^\n]*', re.M)
LOCKER_PAD, POST_PAD = (pad_script(n) for n in PAD_NAMES)
obs = report.setdefault('observations', {})   # facts recorded, never judged
base = dict(ids=set(), records={0: set(), 1: set()}, carried={0: 0, 1: 0})
state = dict(index=None, account='')


def configure(c, slot):
    c.update(case_ledger=True)


def observe(name, value):
    obs[name] = value


def lines(slot, pattern, start=0):
    return re.findall(pattern, log(slot)[start:], re.M)


def area():
    m = re.search(r'^MAP area (\d+)', log(0), re.M)
    return int(m[1]) if m else int(os.environ.get('SHELFMOVES_AREA', '200'))


def server_cases(slot):
    """The server's cases of the crate's item the baseline did not have, as one slot sees them (wire axes: y up, north z)."""
    try:
        feed = live.http('GET', '/coop/cases?area=%d&r=3000&x=%g&z=%g' % (area(), SPOT[0], SPOT[1]), token=live.tokens[slot], header='X-Coop-Token')
    except Exception as error:
        report['feed_error_s%d' % slot] = str(error)[-160:]
        return []
    return [c for c in feed.get('cases', []) if c.get('hash') == RESINS and c.get('id') not in base['ids']]


def server_says(where, secs=30, slot=1):
    """The crate's case once the server lists it `where` (all the new ones when none does)."""
    found = until(lambda: [c for c in server_cases(slot) if c.get('where') == where] or None, secs, 2)
    return (found or [None])[0]


def resins(slot, secs=15):
    """Every Resins record the game lists (`puppet.cargo list 0`): {index: (state, (x, y, z))}; None when no list came."""
    mark = len(log(slot)); ds(slot, 'cmd', 'puppet.cargo', 'list', '0')
    line = until(lambda: re.search(r'^CARGO list \d+ records[^\n]*', log(slot)[mark:], re.M), secs, .5)
    if not line:
        return None
    out = {}
    for m in re.finditer(r'i=(\d+) slot=\w+ h=0x\w+ s=0x(\w+) item=0x(\w+) at=([-\d.e+]+),([-\d.e+]+),([-\d.e+]+)', line.group(0)):
        if int(m[3], 16) == RESINS:
            out[int(m[1])] = (int(m[2], 16), tuple(float(m[k]) for k in (4, 5, 6)))
    return out


def rec(slot, index, secs=10):
    """One record's fields as the game's `puppet.cargo rec` prints them (loc, carrier, holder84, slot90, flags204, item)."""
    if index is None:
        return {}
    mark = len(log(slot)); ds(slot, 'cmd', 'puppet.cargo', 'rec', str(index))
    line = until(lambda: re.search(r'^CARGO rec %d [^\n]*' % index, log(slot)[mark:], re.M), secs, .5)
    if not line:
        return {}
    text = line.group(0)
    out = {'line': text[:300]}
    for key, pattern in (('loc', r' loc=(\d+)'), ('carrier', r' carrier=0x([0-9a-f]+)'), ('holder84', r' holder84=0x([0-9a-f]+)'),
                         ('slot90', r' slot90=0x([0-9a-f]+)'), ('flags204', r' flags=0x([0-9a-f]+)'), ('item', r' hash=0x([0-9a-f]+)')):
        m = re.search(pattern, text)
        out[key] = (int(m[1]) if key == 'loc' else int(m[1], 16)) if m else None
    return out


def crate_record(slot):
    """The crate's record in s0's game: the remembered index while its item still reads resins, else the one new such record."""
    if state['index'] is not None and rec(slot, state['index']).get('item') == RESINS:
        return rec(slot, state['index'])
    now = resins(slot) or {}
    new = sorted(set(now) - base['records'][slot])
    for index in new:
        r = rec(slot, index)
        if r.get('item') == RESINS:
            state['index'] = index
            return r
    return {}


def s1_copies(secs=0):
    """Resins records s1's game has beyond its baseline (any place); with secs the highest count seen over that time."""
    end, worst = time.monotonic() + secs, 0
    while True:
        now = resins(1)
        worst = max(worst, len(set(now or {}) - base['records'][1]))
        if time.monotonic() >= end:
            return worst
        time.sleep(3)


def carried(slot):
    try:
        return {int(k): v for k, v in runtime.reader(slot, 'groupstate.py', 'carry').items()}
    except Exception:
        return {}


def status(slot):
    r = runtime.run(slot)
    return runtime.reader(slot, 'group_play_read.py', 'status', f"{r['created']:x}")['status'].get('group_cases', {})


def place(slot, x, y, heading, z=Z):
    ds(slot, 'cmd', 'puppet.ride', 'place', str(x) if isinstance(x, str) else '%.2f' % x, str(y) if isinstance(y, str) else '%.2f' % y, z, str(heading))


def shelfmove(slot, *words):
    """One `shelfmove` lab line (puppet.cargo, game thread) and its SHELFMOVE reply, or '' when none came."""
    mark = len(log(slot)); ds(slot, 'cmd', 'puppet.cargo', 'shelfmove', *words)
    line = until(lambda: re.search(r'^SHELFMOVE [^\n]*', log(slot)[mark:], re.M), 12, .5)
    return line.group(0) if line else ''


def posts_near(slot, radius=800):
    """The `wcargo posts near R` rows of one game and its end-row facts (read-only)."""
    mark = len(log(slot)); ds(slot, 'cmd', 'wcargo', 'posts', 'near', str(radius))
    until(lambda: re.search(r'^WCARGO row=end posts=[^\n]*', log(slot)[mark:], re.M), 25, .5)
    return parse_posts(log(slot)[mark:])


def walk_yaw(heading):
    """walkto's face (0 north +y, 90 east +x) for a `puppet.ride place` heading: 90 minus it (live: place 291.1 = walkto 158.9)."""
    return '%.1f' % ((90 - float(heading)) % 360)


def walk(slot, points, tol='0.9'):
    out = []
    for x, y, face in points:
        w = subprocess.run(['python3', '-B', str(live.tools / 'walkto.py'), str(slot), runtime.active[slot], x, y, tol] +
                           ([face] if face else []), capture_output=True, text=True, timeout=240)
        out.append(w.stdout.strip()[-100:])
    return out


def open_terminal(slot):
    for i, (where, nudge) in enumerate(TERMINAL_TRIES):
        report.setdefault('terminal_walks', []).extend(walk(slot, [(where[0], where[1], walk_yaw(where[3]))], tol='0.4'))
        time.sleep(2)
        live.pad_done(slot, [l for l in ('tap C;wait 800;tap C;wait 800;' + (nudge + ';' if nudge else '') + 'key F 2000;wait 3500').split(';') if l])
        if until(lambda: 'TerminalOperation' in live.ui(slot), 8, 1):
            report['terminal_try'] = i
            return True
        leave_terminal(slot)
    report['terminal_try'] = -1
    return False


def store_locker(slot, phase, tracked_record=None, carried_resins=None):
    if 'SHELFMOVES_LOCKER_PAD' in os.environ:
        return live.pad_done(slot, LOCKER_PAD, timeout=120)
    if tracked_record is None:
        tracked_record = crate_record(slot)
    if carried_resins is None:
        carried_resins = carried(slot).get(RESINS, 0)
    return stage_private_locker_store(
        read_ui=lambda: live.ui(slot),
        send_pad=lambda pad_lines, timeout=15: live.pad_done(slot, pad_lines, timeout=timeout),
        tracked_record=tracked_record,
        carried_resins=carried_resins,
        trace=report.setdefault('locker_focus', {}).setdefault(phase, []),
        candidates=report.setdefault('locker_candidates', {}).setdefault(phase, []),
    )


def leave_terminal(slot, tries=5):
    for _ in range(tries):
        if live.ui(slot).startswith('UI state: gameplay'):
            return True
        live.pad_done(slot, ['tap ESC', 'wait 1500'], timeout=15)
    return live.ui(slot).startswith('UI state: gameplay')


def one_case_and_no_copy(name):
    """The hard facts of every observation: at most one new live case in the ledger, no copy of it in s1's game."""
    cases = server_cases(1)
    observe(name + '_ledger_cases', len(cases))
    check(name + '_at_most_one_ledger_case', len(cases) <= 1)
    check(name + '_s1_shows_no_copy', s1_copies(9) == 0)
    return cases


# -- stages -----------------------------------------------------------------------------------------------------------
def stage_crate():
    check('ledger_on', bool(until(lambda: all('CASES on:' in log(s) for s in (0, 1)), 90)))
    check('hello_answered', bool(until(lambda: all('CASES hello answered: status 200' in log(s) for s in (0, 1)), 60)))
    place(1, 1050.0, 410.0, 0)
    place(0, 1058.0, 410.0, 180)
    live.require('both_see_each_other', bool(until(
        lambda: all(re.search(r'OTHERS near 1 connected 1 bodies made 1 shown 1', log(s)) for s in (0, 1)), 60)))
    st = status(0)
    state['account'] = st.get('account', '')
    base['ids'] = {c['id'] for c in server_cases(0)}
    base['records'] = {s: set(resins(s) or {}) for s in (0, 1)}
    base['carried'] = {s: carried(s).get(RESINS, 0) for s in (0, 1)}
    report['baseline'] = dict(ids=sorted(base['ids']), records={f's{s}': sorted(v) for s, v in base['records'].items()},
                              carried=base['carried'], account_s0=state['account'])
    mark = len(log(0))
    ds(0, 'cmd', 'puppet.cargo', 'create', str(RESINS))
    live.require('crate_made_s0', until(lambda: 'CARGO create id=' in log(0)[mark:], 20))
    cases = until(lambda: server_cases(0) or None, 30, 2) or []
    live.require('server_has_one_new_case', len(cases) == 1)
    report['case_id'] = cases[0]['id']
    time.sleep(5)
    got = False
    for _ in range(3):   # the porter 0.9 m west of the crate, facing it, then the game's own E
        place(0, SPOT[0] - 0.9, SPOT[1], 0); time.sleep(3)
        ds(0, 'pad', *PICKUP)
        if until(lambda: carried(0).get(RESINS, 0) > base['carried'][0], 8, 2):
            got = True
            break
    live.require('s0_carries_it', got)
    held = server_says('porter', 30, 0)
    check('server_porter_is_s0', bool(held) and bool(state['account']) and held.get('holder') == state['account'] and held['id'] == report['case_id'])
    check('s1_copy_gone_in_40s', bool(until(lambda: s1_copies() == 0, 40, 3)))
    one_case_and_no_copy('crate')


def stage_verify():
    line = shelfmove(0, 'verify')
    report['shelfmove_verify'] = line
    ok = line.startswith('SHELFMOVE verify: ok')
    check('shelfmove_verify_ok', ok)
    state['verified'] = ok
    if not ok:
        live.skip('shelfmove_hook', line or 'no SHELFMOVE reply: the lab verb is unavailable')
    return ok


def stage_refuse():
    if not state.get('verified'):
        live.skip('locker_refuse', 'the shelfmove pins did not verify: the hook was not installed')
        return
    r = crate_record(0)
    if not (r.get('loc') == 2 and r.get('carrier') == 1):
        live.skip('locker_refuse', 'the crate is not on s0\'s back (record %s): the pad starts from there' % {k: r.get(k) for k in ('loc', 'carrier')})
        return
    if not LOCKER_PAD:
        live.skip('locker_refuse', 'SHELFMOVES_LOCKER_PAD is set empty')
        return
    carried_now = carried(0).get(RESINS, 0)
    observe('carried_resins_before_refuse', carried_now)
    if 'SHELFMOVES_LOCKER_PAD' not in os.environ:
        id_err = carried_resins_identity_error(r, carried_now)
        if id_err:
            report['refuse_pad_result'] = id_err
            live.require('refuse_exact_menu_action', False)
            return
    live.require('terminal_open_s0', open_terminal(0), essential=False)
    if not report.get('terminal_open_s0'):
        live.skip('locker_refuse', 'the terminal did not open')
        return
    before = shelf_counts(shelfmove(0, 'status'))
    veto = shelfmove(0, 'veto', 'locker')
    report['veto_line'] = veto
    live.require('veto_installed', veto.startswith('SHELFMOVE veto on'))
    mark = len(log(0))
    report['refuse_pad_result'] = store_locker(0, 'refuse', r, carried_now)
    live.require('refuse_exact_menu_action', (report['refuse_pad_result'] or '').startswith('PAD script finished'))
    after = shelf_counts(shelfmove(0, 'status'))
    report['shelfmove_before_refuse'], report['shelfmove_after_refuse'] = before, after
    check('refuse_move_seen', after['touched'] > before['touched'])
    check('refuse_vetoed', after['vetoed'] > before['vetoed'])
    check('refuse_box_private_locker', after['boxes'].get('private locker', 0) > before['boxes'].get('private locker', 0))
    r = crate_record(0)
    observe('record_after_refusal', r)
    check('refused_record_still_on_porter', r.get('loc') == 2 and r.get('carrier') == 1)
    cases = server_cases(1)
    held = [c for c in cases if c.get('id') == report.get('case_id')]
    observe('server_after_refusal', [{k: c.get(k) for k in ('id', 'where', 'holder', 'carrier')} for c in cases])
    check('refused_ledger_unchanged', bool(held) and held[0].get('where') == 'porter' and held[0].get('holder') == state['account'])
    moved_lines = lines(0, r'^CASES (?:put|take) ' + re.escape(report.get('case_id', '')) + r' ->[^\n]*', mark)
    report['refusal_cases_lines'] = moved_lines[:6]
    check('refused_no_case_move_reported', not moved_lines)
    check('menu_usable_after_refusal', leave_terminal(0))
    check('s0_alive_after_refusal', live.alive())
    one_case_and_no_copy('refuse')


def stage_store():
    if not state.get('verified'):
        live.skip('locker_store', 'the shelfmove pins did not verify: the hook was not installed')
        return
    if not LOCKER_PAD:
        live.skip('locker_store', 'SHELFMOVES_LOCKER_PAD is set empty')
        return
    off = shelfmove(0, 'off')
    report['off_line'] = off
    live.require('hook_off', off.startswith('SHELFMOVE off'))
    r = crate_record(0)
    if not (r.get('loc') == 2 and r.get('carrier') == 1):
        live.skip('locker_store', 'the crate is not on s0\'s back after the refusal: %s' % {k: r.get(k) for k in ('loc', 'carrier')})
        return
    carried_now = carried(0).get(RESINS, 0)
    observe('carried_resins_before_store', carried_now)
    if 'SHELFMOVES_LOCKER_PAD' not in os.environ:
        id_err = carried_resins_identity_error(r, carried_now)
        if id_err:
            report['store_pad_result'] = id_err
            live.require('store_exact_menu_action', False)
            return
    live.require('terminal_open_again', open_terminal(0), essential=False)
    if not report.get('terminal_open_again'):
        live.skip('locker_store', 'the terminal did not open again')
        return
    mark = len(log(0))
    report['store_pad_result'] = store_locker(0, 'store', r, carried_now)
    live.require('store_exact_menu_action', (report['store_pad_result'] or '').startswith('PAD script finished'))
    stored = until(lambda: (lambda x: x if x.get('loc') == 2 and x.get('carrier') in (7, 14) else None)(crate_record(0)), 30, 3)
    observe('record_after_store', stored or crate_record(0))
    check('stored_in_locker', bool(stored))
    cases = until(lambda: [c for c in server_cases(1) if c.get('id') == report.get('case_id') and c.get('where') == 'shelf'] or None, 30, 2) or []
    observe('server_after_store', [{k: c.get(k) for k in ('id', 'where', 'holder', 'carrier')} for c in server_cases(1)])
    check('server_says_shelf', bool(cases))
    check('store_same_case_id', bool(cases) and cases[0].get('id') == report.get('case_id'))
    check('store_holder_is_s0', bool(cases) and cases[0].get('holder') == state['account'])
    report['store_cases_lines'] = lines(0, r'^CASES [^\n]*', mark)[:8]
    one_case_and_no_copy('store')


def stage_posts():
    """Read-only MULE-post preflight: both games name the same post records, and the MULE box policy installs and comes off."""
    report['left_terminal_before_posts'] = leave_terminal(0)
    rows0, facts0 = posts_near(0)
    rows1, facts1 = posts_near(1)
    observe('posts_s0', rows0[:12]); observe('posts_s1', rows1[:12]); report['posts_end_s0'], report['posts_end_s1'] = facts0, facts1
    if facts0.get('construction_manager') != 'read' or facts1.get('construction_manager') != 'read':
        live.skip('post_reader', 'the construction manager could not be read in both games')
        return
    if not facts0.get('posts'):
        live.skip('post_reader', 'no MULE post record within %d m of s0 on this baseline' % 800)
        return
    check('post_rows_all_named', facts0.get('named') == facts0.get('posts') and all(r['construction'] != '?' and r['slot'] != '?' for r in rows0))
    key = lambda r: (r['construction'], r['slot'], r['family'], r['hash'], r['at'])
    check('post_rows_agree_both', sorted(map(key, rows0)) == sorted(map(key, rows1)))
    veto = shelfmove(0, 'veto', 'mule')
    report['post_veto_line'] = veto
    check('post_veto_installed', veto.startswith('SHELFMOVE veto on'))
    off = shelfmove(0, 'off')
    report['post_off_line'] = off
    check('post_hook_off', off.startswith('SHELFMOVE off'))
    if not (POST_PAD and os.environ.get('SHELFMOVES_POST_STANCE')):
        live.skip('post_take', 'needs SHELFMOVES_POST_PAD and SHELFMOVES_POST_STANCE: no MULE-post menu stance is assumed')
        return
    # Opt-in only, for a verified stance near a listed post. Kept bounded: one refused take, then one allowed take.
    live.skip('post_take', 'a MULE-post menu drive is not scripted here yet: POST_PAD/STANCE are reserved for the next live pass')


def stage_clean():
    check('alive', live.alive())
    launches = runtime.started or [(s, runtime.active[s]) for s in live.slots]
    check('no_crash_records', all(runtime.no_faults(s, launches) for s in live.slots))
    bad = {'s%d' % s: [l.strip()[:200] for l in REFUSAL.findall(log(s))][:8] for s in live.slots}
    report['refusals'] = bad
    check('no_cases_refusals', not any(bad.values()))
    report['shelfmove_refusals'] = {'s%d' % s: SHELFMOVE_REFUSED.findall(log(s))[:4] for s in live.slots}
    check('no_shelfmove_refusals', not any(report['shelfmove_refusals'].values()))
    check('no_save_requested', not re.search(r'^STORY test: asked', log(0), re.M))
    report['status_end'] = {'s%d' % s: status(s) for s in live.slots}
    report['cases_lines'] = {'s%d' % s: lines(s, r'^CASES [^\n]*')[-16:] for s in live.slots}


try:
    live.wait_shown = False  # Stage both porters on the open exercise ground before checking visibility.
    live.setup(configure, ('--policy-set', 'cargo=on'))
    live.run_stages([('crate', stage_crate), ('verify', stage_verify),
                     ('refuse', stage_refuse), ('store', stage_store),
                     ('posts', stage_posts), ('clean', stage_clean)])
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
