#!/usr/bin/env python3
"""Guarded native terminal acceptance of the timed Order 38 for ordertimers_smoke.

The smoke's default start is the lab request (`puppet.cargo order 270`). The lab request queues the order but runs no
mission graph, so the game's mission event timer stays StandBy and the smoke can only report the missing native stage.
`ORDERTIMERS_START=native` opts into the game's own terminal UI instead: Take on Orders -> Orders for Sam -> the exact
`[Order No. 38] [URGENT] Emergency Provisions Delivery: South Knot City` row -> summary -> Select -> Accept Order(s) ->
Delivery Preparation -> Head out. Nothing here writes a timer, game memory or an order state: every input goes through
the mod's pad scripts and every decision is read back from the UI line first.

The sender. Order 38 starts at Lake Knot City, not at the Distribution Center south of Lake Knot City that the first
fixture used: a live walk on 2026-12-12 found that terminal's Orders-for-Sam list holding only display nos. 36 and 37.
Lake Knot City's terminal is read statically from the game's own data: `data/story/places.txt` has
`lake-knot 200 2587.29 2013.84 208.63`, and delivery point 225's WorldTransform (`ds/location/area02/225`, build
13300582) is position 2587.294,2013.842,208.632 with Orientation.Col0 (0,-1,0) = 270 degrees. The kit's three
delivery-base stances that are proven live (Capital Knot City, Port Knot City and the DC) stand 1.5-2.55 m from their
delivery point, within 35 degrees of its +Col0 axis and facing it, so +Col0 is the terminal's approach side. The walk
starts 2.2 m and 1.4 m along Lake Knot City's +Col0, with and without a nudge, then tries a bounded ring of seven
directions at each radius; every stance it visits is recorded, so one live run pins the terminal. ep3-28h loads in
area 200, the region Lake Knot City is in, so `puppet.ride place` reaches it.

Only the confirmed checkpoint is used. ep3-28h is the checkpoint whose read-only census (2026-12-11) read display no.
38's table state as Available. That table state is not takeability: a live walk on 2026-12-12 found the DC's
Orders-for-Sam list holding only display nos. 36 and 37, so this walk names what it actually saw instead of assuming
the order is offered. The caller refuses any other baseline before it launches a game.

Guards. A selection is made only when the UI line names the exact order (its `Order No. 38` marker and its full title)
or the exact known menu row (`Take on Orders`, `Orders for Sam`). Any other list row is scanned past, never selected.
The scan is monotonic and bounded: a row is remembered by its focus element and shown text, a repeated read of the
same row is a stall, and a repeat of an earlier row is the list's positive wrap/end. DOWN on the native list wraps at
its last row, so a short list cycles forever under a naive scan. At a wrap the walk pages the Mission page's tabs with
the shoulder buttons (`TAB_KEYS`) and scans the next list, up to the page's four tab slots; it never re-visits a row or
a tab it already rejected. A missing menu, an order that does not appear in any tab, a summary that never opens, a
Select that does not return to the list, or a focus on another order stops with `NativeStop` and the exact UI state,
never with blind input. The preparation phase turns the accepted order into Progress and finishes at 'Head out?'; it
is the same menu walk as storyplay.after_accept, with the order guard added to every Accept Order(s) click.

The Mission page is a tabbox: `DSUIDeviceMissionMenuFunction` keeps its current tab at +0x140 and the tab count at
+0x141 (set in `OnVisibleOnTabDetail`), and `OnNextTabDetail`/`OnPreviousTabDetail` wrap the index over four tab slots
(+0x144..+0x147). The game's menu input enum maps those to TAB_PREVIOUS/NEXT, so the pad's shoulder buttons are the
page inputs; DOWN and UP only step the rows and wrap at the ends.

The native Mission page's order rows are `itm_mission_menu_list_item#N`. Their readable text is not always available:
the row carries its decorative panels and cursor variants before its text panel, more than the reader's per-line node
budget, so a live row can be `text=""` (observed at Lake Knot City Distribution Center, 2026-12-12; the reader's budget
now covers the whole row). Such a row is still identified before anything is selected: ENTER opens that row's own
Select dialog, whose popup carries the order number and name. A row whose own text already names the order is confirmed
through the same dialog. A dialog speaking for another order (or naming none when the row did not name one) is cancelled
with ESC and the next row is opened. The load-bearing `Accept Order(s)` click then requires the row verified from its
dialog (or its own text) to still be focused.
"""
import math
import re
import time

ORDER_DISPLAY = 38
ORDER_MISSION = 0x10e
ORDER_NAME = '[URGENT] Emergency Provisions Delivery: South Knot City'
ORDER_TITLE = 'Emergency Provisions Delivery: South Knot City'
ORDER_SOURCE = 'private research order book (2026-12-05): display no. 38 maps to native mission 0x10e'

# Static delivery-point geometry, read-only from the game's archives (build 13300582), ds/location/area02/NNN:
#   225 Lake Knot City:             position 2587.294, 2013.842, 208.632; Orientation.Col0 (0,-1,0) = 270 deg
#   226 DC south of Lake Knot City: position 1054.342,  409.506, 143.632; Col0 (-1,0,0) = 180 deg
# The kit's three live delivery-base stances stand 1.5-2.55 m from their point, within 35 deg of its +Col0 axis and
# facing it, so +Col0 is the approach side. A stance is placed on that side at a proven offset and faces the point.
STANCE_RADII = (2.2, 1.4)
STANCE_OFFSETS = (-45, 45, -90, 90, -135, 135, 180)
MAX_TERMINAL_TRIES = 20
MAX_STANCE_M = 3.0


def stance_at(goal, radius, angle_deg):
    """A stance RADIUS metres from GOAL at ANGLE_DEG, facing the point (the game's heading convention, as the kit's
    live stances use it), at the goal's own ground height."""
    angle = math.radians(angle_deg)
    x, y = round(goal[0] + radius * math.cos(angle), 2), round(goal[1] + radius * math.sin(angle), 2)
    heading = round(math.degrees(math.atan2(goal[1] - y, goal[0] - x)) % 360, 1)
    return (x, y, round(goal[2], 2), heading)


def terminal_tries(sender):
    """The bounded walk-in spots for SENDER: the two proven offsets on its +Col0 (approach) side, with and without
    the W nudge, then a ring of seven directions at each radius. Every spot faces the delivery point and is within
    MAX_STANCE_M of it; the list is deterministic and at most MAX_TERMINAL_TRIES long."""
    if sender.get('tries'):
        return tuple(sender['tries'])
    goal, front = sender['goal'], float(sender['front_deg'])
    tries = []
    for radius in STANCE_RADII:
        spot = stance_at(goal, radius, front)
        tries.append((spot, ''))
        tries.append((spot, 'key W 250;wait 800'))
        for offset in STANCE_OFFSETS:
            tries.append((stance_at(goal, radius, front + offset), ''))
    return tuple(tries)


# Lake Knot City's delivery base: the order 38 sender. Place and optional nudge, then the 2 s F hold, are the same
# walk-in sequence the kit's other terminal smokes use.
LAKE_KNOT_CITY = dict(
    key='lake-knot', name='Lake Knot City',
    goal=(2587.29, 2013.84, 208.63), front_deg=270.0,
    stance=(2587.29, 2011.64, 208.63, 90.0),
    source="data/story/places.txt lake-knot (delivery base) and delivery point 225 (locator dp_db_city_2e) "
           'WorldTransform (ds/location/area02/225, build 13300582); area 200 is the region ep3-28h loads')
# The Distribution Center south of Lake Knot City: the first fixture. Its own Mission list holds only display nos. 36
# and 37 (live, 2026-12-12), so it cannot take order 38; kept as a named sender and as the recorded wrong terminal.
LAKE_KNOT_DC = dict(
    key='lake-knot-dc', name='Lake Knot City Distribution Center',
    goal=(1054.34, 409.51, 143.63), front_deg=180.0,
    stance=(1052.25, 410.97, 143.63, 291.1),
    tries=(
        ((1052.25, 410.97, 143.63, 291.1), ''),
        ((1052.25, 410.97, 143.63, 291.1), 'key W 250;wait 800'),
        ((1052.25, 410.97, 143.63, 324.5), ''),
        ((1052.25, 410.97, 143.63, 324.5), 'key W 250;wait 800'),
    ),
    source='private research order book (2026-12-05, PPX start facility) and the kit Lake Knot terminal stance; '
           'its Mission list holds only display nos. 36 and 37 (live, 2026-12-12)')
SENDERS = {sender['key']: sender for sender in (LAKE_KNOT_CITY, LAKE_KNOT_DC)}
DEFAULT_SENDER = LAKE_KNOT_CITY['key']
SENDER_TERMINAL = SENDERS[DEFAULT_SENDER]
CHECKPOINT = dict(save='ep3-28h',
                  source='read-only ordertimers census (2026-12-11): ep3-28h offers display no. 38 as Available')


def sender_for(order):
    """The SENDER of ORDER by its `sender` key, or the default sender when the order names none. An unknown key is
    refused: walking to a guessed terminal would not be a guarded action."""
    key = (order or {}).get('sender') or DEFAULT_SENDER
    if key not in SENDERS:
        raise ValueError(f'unknown sender {key!r} (known: {", ".join(sorted(SENDERS))})')
    return SENDERS[key]


TAKE_ORDERS = 'take on orders'
ORDERS_FOR_SAM = 'orders for sam'
ACCEPT_CLICK = 'point 0.28 0.578 1200 LMB'
# A list row can already carry the category `Order for Sam / Main`, so only the summary's own Delivery Volume label
# separates the list from the summary. Without it the flow waits and then names the missing summary; it never selects.
SUMMARY_MARKERS = ('delivery volume',)
# The native order list row and its Select dialog. An unreadable row title is opened (not selected) and its dialog
# must name the exact order before the Select item is pressed.
ROW_ELEMENTS = ('itm_mission_menu_list_item', 'lst_item_mission_list')
SELECT_ITEM = 'itm_mission_menu_select1'
CANCEL_ITEM = 'itm_mission_menu_select2'
POSITIVE_ITEMS = (SELECT_ITEM, 'lst_mission_menu_confirmation_dialog_ok', 'itm_mission_menu_confirmation_dialog_ok')
MAX_ROW_OPENS = 8
MAX_MENU_SCROLLS = 12
MAX_LIST_SCROLLS = 200
MAX_WAITS = 40
MAX_PREP_UNKNOWN = 14
# The Mission page's tabbox has four slots. At a list wrap the walk pages it with the shoulder buttons, in this
# order, and scans the next list; two keys cover both directions when a press does not move the page.
TAB_KEYS = ('RB', 'LB')
MAX_LIST_TABS = 4
MAX_LIST_STALLS = 3
MAX_END_WAITS = 3


class NativeStop(Exception):
    """A guarded native acceptance step could not be taken; the evidence names what the game showed."""

    def __init__(self, kind, why, evidence=None):
        self.kind, self.evidence = kind, dict(evidence or {})
        super().__init__(why)


def ui_fields(line):
    """The menu fields of a mod `UI state:` line: menu, focus (and its element id), dialog, item, page, focus text and
    the dialog's own text."""
    text = line or ''
    out = {}
    for name in ('menu', 'focus', 'dialog', 'item', 'page'):
        match = re.search(rf'\b{name}=(\S+)', text)
        out[name] = match.group(1) if match else ''
    out['focus_id'] = out['focus'].split('#', 1)[0]
    tail = text[text.find(' focus='):] if ' focus=' in text else ''
    match = re.search(r'\btext="([^"]*)"', tail)
    out['text'] = match.group(1) if match else ''
    match = re.search(r'\bdialogtext="([^"]*)"', text)
    out['dialogtext'] = match.group(1) if match else ''
    return out


def plain(text):
    """The focus text as one lower-case phrase: the game's <TS> marker, separators and repeated spaces removed."""
    return ' '.join(str(text or '').replace('<TS>', ' ').replace('|', ' ').split()).casefold()


def order_number(text):
    """The display number the text names, or None.

    The game shows the number in its own list field (`txt_mission_menu_list_item_order_num`) next to the name, so the
    reader's `|`-joined text can carry it as a bare field: `38|Emergency Provisions Delivery: South Knot City|...`. A labelled
    `Order No. 38` (the select dialog's popup) is accepted too. A number only counts together with the exact title,
    which `exact_order` also requires."""
    text = str(text or '')
    match = re.search(r'\bOrder\s+No\.?\s*0*(\d+)\b', text, re.I)
    if match:
        return int(match.group(1))
    fields = text.split('|')
    for at, field in enumerate(fields):
        field = field.strip()
        if not field.isdigit():
            continue
        # A bare number is the row's own number column (its first field) or the select dialog's num/name popup, where
        # the next field is the order title. A weight or like count elsewhere is not an identifier.
        nxt = fields[at + 1].strip() if at + 1 < len(fields) else ''
        if at == 0 or plain(nxt) == plain(ORDER_TITLE):
            return int(field)
    return None


def order_title(order):
    """The title without the game's urgency tag, as the order list may show it."""
    title = order.get('title') or order.get('name') or ORDER_TITLE
    for tag in ('[URGENT] ', '[TOP SECRET] '):
        if title.startswith(tag):
            title = title[len(tag):]
    return title


def exact_order(text, order):
    """True only when TEXT is this order's row/summary: its display number and its full title, never another order."""
    if order_number(text) != int(order['display']):
        return False
    return plain(order_title(order)) in plain(text)


def summary_marker(line):
    """Whether the UI line carries the order summary's own labels (not just the list row)."""
    text = plain(line)
    return any(marker in text for marker in SUMMARY_MARKERS)


def known_row(line, phrase):
    """Whether the focused row's shown text is the named menu row."""
    return phrase in plain(ui_fields(line)['text'])


def identity_text(fields):
    """Everything the line shows about the current row/dialog: the focused row's text and the dialog's text."""
    return '|'.join(part for part in (fields.get('text', ''), fields.get('dialogtext', '')) if part)


def row_identity(fields):
    """A list row's identity for the monotonic scan: its focus element and its shown text (which may be empty)."""
    return (fields.get('focus', ''), plain(fields.get('text', '')))


def scan_progress(rows, ident):
    """Where IDENT sits in the rows already scanned: `new`, `same` (the last row read again) or `earlier` (a wrap).

    `same` is a dialog closing back onto its row or a key that has not taken effect yet, not a wrap: the live driver
    only returns a changed UI line, but a cancel animation can show the row again for a tick. `earlier` can only be
    the list's own wrap to its first row, because the scan steps in one direction only."""
    if not rows:
        return 'new'
    if ident == rows[-1]['identity']:
        return 'same'
    return 'earlier' if any(row['identity'] == ident for row in rows) else 'new'


def positive_item(fields):
    """Whether the focused dialog item means Select/OK (not Cancel)."""
    focus_id = fields.get('focus_id', '')
    text = plain(fields.get('text', ''))
    return (focus_id in POSITIVE_ITEMS or focus_id.endswith('_ok') or
            text.startswith(('select', 'accept', 'ok')))


def order_dialog(fields):
    """Whether the line is the native order Select dialog (its panel or its Select/Cancel items)."""
    dialog = fields.get('dialog', '')
    focus_id = fields.get('focus_id', '')
    return (dialog.startswith('pnl_mission_menu_select') or
            focus_id in (SELECT_ITEM, CANCEL_ITEM) or focus_id.startswith('itm_mission_menu_select'))


class GuardedOrderFlow:
    """The native order acceptance as a guarded state machine over one `UI state:` line per step.

    `step(line)` returns the next action — `enter`, `down`, `up`, `wait` or `accept` — and raises `NativeStop` when the
    current phase cannot reach its guard. It never selects a row it has not matched to ORDER_DISPLAY and ORDER_TITLE.
    """

    def __init__(self, order, max_menu_scrolls=MAX_MENU_SCROLLS, max_list_scrolls=MAX_LIST_SCROLLS, max_waits=MAX_WAITS):
        self.order = order
        self.phase = 'terminal'
        self.menu_scrolls = 0
        self.list_scrolls = 0
        self.waits = {}
        self.max_menu_scrolls = max_menu_scrolls
        self.max_list_scrolls = max_list_scrolls
        self.max_waits = max_waits
        self.list_ui = self.summary_ui = self.selected_ui = None
        self.list_rows = []
        self.seen = []
        self.row_focus = None          # the row whose own Select dialog was opened
        self.verified_focus = None     # the row whose dialog named this exact order and was selected
        self.focus_after_select = None   # where the game moved the cursor after Select (the selection stays)
        self.opened_rows = set()       # rows opened and cancelled in this list tab, never selected
        self.order_verified = False    # the exact order was named by a dialog before any selection
        self.scopes = []               # each order-list tab scanned: its rows, scrolls and tab keys
        self.scope = 0                 # index into SCOPES of the tab being scanned
        self.wraps = 0                 # lists seen to wrap (a positive end, never a timeout)
        self.stalls = 0                # reads of the same row with no move yet
        self.tab_moves = 0             # order-list tabs paged to
        self.end = None                # the page state after a detected wrap

    def evidence(self):
        return dict(phase=self.phase, menu_scrolls=self.menu_scrolls, list_scrolls=self.list_scrolls,
                    list_ui=self.list_ui, summary_ui=self.summary_ui, selected_ui=self.selected_ui,
                    row_focus=self.row_focus, verified_focus=self.verified_focus,
                    focus_after_select=self.focus_after_select, opened_rows=sorted(self.opened_rows), order_verified=self.order_verified,
                    rows=self.list_rows[-20:], seen=self.seen[-10:],
                    scopes=[dict(scope) for scope in self.scopes], tabs_scanned=len(self.scopes),
                    wraps=self.wraps, tab_moves=self.tab_moves,
                    end=dict(self.end) if self.end is not None else None)

    def new_scope(self):
        """Start the evidence record for the next order-list tab.

        A tab is its own list: a row focus identity such as `itm_mission_menu_list_item#1` may name another order
        there, so the open-once set and the current row are cleared with the scan. The old tab's opened rows stay in
        its SCOPES evidence."""
        self.scopes.append(dict(rows=[], scrolls=0, tab_keys=[], wrapped=False, start=None, opened=[]))
        self.scope = len(self.scopes) - 1
        self.stalls = 0
        self.opened_rows = set()
        self.row_focus = None
        return self.scopes[self.scope]

    def current_scope(self):
        return self.scopes[self.scope] if self.scopes else self.new_scope()

    def bump_scroll(self, why):
        """Count one row step, against both the tab's and the whole run's bound."""
        self.current_scope()['scrolls'] += 1
        self.list_scrolls += 1
        if self.list_scrolls > self.max_list_scrolls:
            self.fail('order_not_in_list',
                      f'no row for display no. {self.order["display"]} in {self.max_list_scrolls} rows')
        return self.act('down', why)

    def scan_row(self, fields, line):
        """Record a row in the monotonic scan; return an action when it is a stall or a wrap, else None.

        A row is never looked at twice: `earlier` is the list's own wrap, and the walk then pages to another tab
        instead of stepping DOWN through the same rows forever."""
        scope = self.current_scope()
        ident = row_identity(fields)
        progress = scan_progress(scope['rows'], ident)
        if progress == 'same':
            self.stalls += 1
            if self.stalls > MAX_LIST_STALLS:
                self.fail('list_did_not_move', 'the order list did not move after repeated DOWN presses')
            return self.bump_scroll('the list focus has not moved yet')
        if progress == 'earlier':
            return self.begin_wrap(fields, line)
        self.stalls = 0
        if scope['start'] is None:
            if any(older.get('start') == ident for older in self.scopes[:-1]):
                self.fail('order_not_in_list',
                          'the order-list tabs wrapped back to a list already scanned')
            scope['start'] = ident
        scope['rows'].append(dict(focus=fields['focus'], text=plain(fields['text'])[:200], identity=ident))
        self.bump_scroll('scan the order list for the exact order')
        return None

    def begin_wrap(self, fields, line):
        """The focused row repeats one already scanned: the list ended. Page to the next tab."""
        scope = self.current_scope()
        scope['wrapped'] = True
        scope['opened'] = sorted(self.opened_rows)
        self.wraps += 1
        self.end = dict(at=(line or '')[:500], row=row_identity(fields), tried=[], waits=0)
        return self.request_tab()

    def request_tab(self, why=None):
        """Ask for the next tab key; when both keys failed to move the page, name the missing order."""
        end = self.end
        if end is None:
            self.fail('order_not_in_list', 'the order list ended without a page state')
        if not TAB_KEYS:
            self.fail('order_not_in_list',
                      'the order list wrapped and no page key is configured: display no. '
                      f'{self.order["display"]} is not in this list')
        if len(end['tried']) < len(TAB_KEYS):
            key = TAB_KEYS[len(end['tried'])]
        else:
            self.fail('order_not_in_list',
                      f'no row for display no. {self.order["display"]} in {len(self.scopes)} order-list tab(s): '
                      'every list wrapped (a table state of Available does not mean the terminal offers the order)')
        end['tried'].append(key)
        self.current_scope()['tab_keys'].append(key)
        return dict(self.act('tab_next', why or 'the order list wrapped; page to another tab'),
                    key=key)

    def end_step(self, line, fields):
        """One read after a tab key. None means a new tab's list row was accepted; else the next action."""
        end = self.end
        raw = (line or '')[:500]
        if raw == end['at']:
            end['waits'] += 1
            if end['waits'] <= MAX_END_WAITS:
                return self.wait('the order-list tab key has not changed the page yet')
            return self.request_tab('the page did not change; try the other tab key')
        is_row = fields['menu'] == 'Mission' and fields['focus_id'] in ROW_ELEMENTS
        if is_row:
            if row_identity(fields) == end['row']:
                return self.request_tab('the tab key did not change the focused row; try the other tab key')
            if self.tab_moves >= MAX_LIST_TABS - 1:
                self.fail('order_not_in_list',
                          f'no row for display no. {self.order["display"]} in {MAX_LIST_TABS} order-list tabs')
            self.tab_moves += 1
            self.end = None
            self.new_scope()
            return None
        if fields['menu'] == 'Mission':
            end['waits'] += 1
            if end['waits'] <= MAX_END_WAITS:
                return self.wait('the switched order-list tab shows no order row yet')
            if self.tab_moves >= MAX_LIST_TABS - 1:
                self.fail('order_not_in_list',
                          f'no row for display no. {self.order["display"]} in {MAX_LIST_TABS} order-list tabs')
            self.tab_moves += 1
            self.new_scope()
            end['waits'] = 0
            end['tried'] = []
            end['at'] = raw
            end['row'] = None
            return self.request_tab('the order-list tab is empty; page to the next tab')
        end['waits'] += 1
        if end['waits'] <= MAX_END_WAITS:
            return self.wait('the order list is changing pages')
        self.fail('order_list_tab_lost',
                  f'the order-list tab key {end["tried"][-1] if end["tried"] else "?"} left the Mission page '
                  f'(menu={fields["menu"]})')

    def fail(self, kind, why, line=None):
        evidence = self.evidence()
        evidence['line'] = (line or '')[:1000]
        raise NativeStop(kind, why, evidence)

    def act(self, action, why):
        return dict(action=action, phase=self.phase, why=why)

    def wait(self, why):
        self.waits[self.phase] = self.waits.get(self.phase, 0) + 1
        if self.waits[self.phase] > self.max_waits:
            self.fail('ui_state_not_reached', f'{self.phase}: {why}')
        return self.act('wait', why)

    def wait_select_item(self, why):
        """Wait a few reads for the Select item's row text/focus to settle, then refuse the unguarded dialog."""
        if self.waits.get('select_item_focus', 0) < 5:
            self.waits['select_item_focus'] = self.waits.get('select_item_focus', 0) + 1
            return self.wait(why)
        self.fail('select_item_not_focused', why)

    def step(self, line):
        while True:
            fields = ui_fields(line)
            self.seen.append((line or '')[:500])
            phase = self.phase

            if phase == 'terminal':
                if 'TerminalOperation' not in (line or ''):
                    self.fail('terminal_not_open', 'the UI line does not show TerminalOperation')
                if fields['menu'] == 'Mission':
                    self.phase = 'list'
                    continue
                if fields['menu'] == 'Delivery':
                    self.phase = 'first_menu'
                    continue
                return self.wait('the terminal menu is not up yet')

            if phase == 'first_menu':
                if fields['menu'] == 'Mission':
                    self.phase = 'list'
                    continue
                if fields['menu'] != 'Delivery':
                    return self.wait('the terminal menu is not up yet')
                if 'itm_delivery_first_menu' in fields['focus_id']:
                    if known_row(line, TAKE_ORDERS):
                        self.phase = 'second_menu'
                        return self.act('enter', 'Take on Orders')
                    self.menu_scrolls += 1
                    if self.menu_scrolls > self.max_menu_scrolls:
                        self.fail('take_orders_not_found', 'no focused Take on Orders row')
                    return self.act('down', 'scan the terminal rows for Take on Orders')
                if 'itm_delivery_second_menu' in fields['focus_id']:
                    self.phase = 'second_menu'
                    continue
                return self.wait('the terminal first page is not focused')

            if phase == 'second_menu':
                if fields['menu'] == 'Mission':
                    self.phase = 'list'
                    continue
                if fields['menu'] != 'Delivery':
                    return self.wait('the Orders for Sam menu is not up yet')
                if 'itm_delivery_second_menu' in fields['focus_id']:
                    text = plain(fields['text'])
                    if fields['focus'] == 'itm_delivery_second_menu#0' and (
                            ORDERS_FOR_SAM in text or
                            text.startswith("take on orders for which sam's services in particular have been requested.")):
                        self.phase = 'list_wait'
                        return self.act('enter', 'Orders for Sam')
                    self.menu_scrolls += 1
                    if self.menu_scrolls > self.max_menu_scrolls:
                        self.fail('orders_for_sam_not_found', 'no focused Orders for Sam row')
                    return self.act('up', 'move to the Orders for Sam row')
                if 'itm_delivery_first_menu' in fields['focus_id']:
                    self.phase = 'first_menu'
                    continue
                return self.wait('the terminal second page is not focused')

            if phase == 'list_wait':
                if fields['menu'] == 'Mission':
                    self.phase = 'list'
                    continue
                return self.wait('the Orders for Sam list is not up yet')

            if phase == 'list':
                if fields['menu'] != 'Mission':
                    if fields['menu'] == 'Delivery':
                        self.phase = 'second_menu'
                        continue
                    return self.wait('the order list is not up')
                if fields['dialog'] not in ('', 'none'):
                    return self.wait(f'the order list shows dialog {fields["dialog"]}')
                if self.end is not None:
                    verdict = self.end_step(line, fields)
                    if verdict is not None:
                        return verdict
                    # A cleared END means a tab key landed on another list; its first row is handled below.
                self.list_rows.append(dict(focus=fields['focus'], text=plain(fields['text'])[:200]))
                if exact_order(fields['text'], self.order):
                    self.list_ui = line
                    self.row_focus = fields['focus']
                    self.verified_focus = fields['focus']   # the row's own text names the order
                    self.order_verified = True
                    self.phase = 'summary_wait'
                    return self.act('enter', 'open the exact order summary')
                if order_number(fields['text']) == int(self.order['display']):
                    self.fail('order_title_mismatch', 'the order number matches but the focused title does not')
                if order_number(fields['text']) is not None and plain(ORDER_TITLE) in plain(fields['text']):
                    self.fail('order_number_mismatch', 'the order title matches but the focused number does not')
                # The monotonic scan: a new row is recorded and stepped past, a repeated read of the last row is a
                # stall, and a repeat of an earlier row is the list's positive wrap (DOWN wraps at the last row).
                verdict = self.scan_row(fields, line)
                if verdict is not None:
                    return verdict
                if fields['focus_id'] in ROW_ELEMENTS and order_number(fields['text']) is None:
                    # The native row's readable text can be empty: its decorative panels and cursor variants are
                    # followed before its text panel, beyond the screen reader's per-line node budget. Open the row's
                    # own Select dialog; nothing is selected until that dialog names this order.
                    focus = fields['focus']
                    if not focus:
                        return self.wait('the order row has no focus identity')
                    if focus in self.opened_rows:
                        self.fail('order_not_in_list',
                                  f'no row for display no. {self.order["display"]}: every visible row opened '
                                  'without its dialog naming that order')
                    if len(self.opened_rows) >= MAX_ROW_OPENS:
                        self.fail('order_not_in_list',
                                  f'no row for display no. {self.order["display"]} in {MAX_ROW_OPENS} opened rows')
                    self.row_focus = focus
                    self.order_verified = False
                    self.verified_focus = None
                    self.phase = 'row_open'
                    return self.act('enter', 'open the row whose title the reader does not show')
                return self.act('down', 'scan the order list for the exact order')

            if phase == 'row_open':
                if fields['dialog'] not in ('', 'none'):
                    if ((self.order_verified and order_dialog(fields)) or
                            exact_order(identity_text(fields), self.order)):
                        self.order_verified = True
                        if self.verified_focus is None:
                            self.verified_focus = self.row_focus
                        if fields['focus_id'] == CANCEL_ITEM or plain(fields['text']).startswith('cancel'):
                            self.phase = 'select_confirm'
                            return self.act('up', 'move from Cancel to Select')
                        if positive_item(fields):
                            self.phase = 'select_done'
                            return self.act('enter', 'Select the order named in its dialog')
                        return self.wait_select_item('the dialog names the exact order but its Select item is not focused')
                    self.phase = 'row_cancel'
                    return self.act('escape', 'cancel the dialog that does not name this order')
                if fields['menu'] == 'Mission':
                    # A page transition can show the list again for a tick after ENTER; give the row's dialog three
                    # reads to appear before treating the row as a heading that cannot be opened.
                    grace = 'row_open_grace:' + str(self.row_focus)
                    if self.waits.get(grace, 0) < 3:
                        self.waits[grace] = self.waits.get(grace, 0) + 1
                        return self.wait('the row dialog has not opened yet')
                    self.opened_rows.add(self.row_focus)
                    self.phase = 'list'
                    return self.act('down', 'scan past a row that opened no order dialog')
                if fields['menu'] == 'Delivery':
                    self.phase = 'second_menu'
                    continue
                return self.wait('the row dialog has not opened')

            if phase == 'select_confirm':
                if fields['dialog'] in ('', 'none'):
                    return self.wait('the Select dialog closed before its Select item was confirmed')
                if not self.order_verified and not exact_order(identity_text(fields), self.order):
                    self.fail('order_identity_changed', 'the select dialog no longer names the exact order')
                if not positive_item(fields):
                    return self.wait('the Select item is not focused in the order dialog')
                self.phase = 'select_done'
                return self.act('enter', 'Select the order named in its dialog')

            if phase == 'row_cancel':
                if fields['dialog'] not in ('', 'none'):
                    return self.wait('the cancelled order dialog is still open')
                if fields['menu'] == 'Mission':
                    self.opened_rows.add(self.row_focus)
                    self.phase = 'list'
                    return self.act('down', 'scan past the row whose dialog was not this order')
                if fields['menu'] == 'Delivery':
                    self.phase = 'second_menu'
                    continue
                return self.wait('the order list has not returned after cancel')

            if phase == 'select_done':
                if fields['dialog'] not in ('', 'none'):
                    if (order_dialog(fields) and positive_item(fields) and
                            self.waits.get('select_retry', 0) < 2 and self.waits.get(phase, 0) >= 2):
                        self.waits['select_retry'] = self.waits.get('select_retry', 0) + 1
                        return self.act('enter', 'retry Select on the exact order dialog')
                    return self.wait('the Select dialog has not closed')
                if fields['menu'] == 'Mission':
                    if fields['focus'] and self.verified_focus and fields['focus'] != self.verified_focus:
                        # b7-title2: after Select the game moves the cursor on to another row of the list by itself
                        # (#1 order 38 -> #3 order 72). The selection stays on the verified row; Accept takes the
                        # selected orders, and the caller's order-table check refuses any other order made Progress.
                        self.focus_after_select = fields['focus']
                    self.selected_ui = line
                    self.phase = 'accept'
                    return self.act('accept', 'click Accept Order(s) with the exact order verified in its dialog')
                if fields['menu'] in ('Baggage', 'Preparation'):
                    self.fail('selected_row_changed',
                              'the game left the order list after Select without the guarded Accept page')
                return self.wait('the order list has not returned after Select')

            if phase == 'summary_wait':
                if fields['dialog'] not in ('', 'none') and 'Cancel the selected order' in (line or ''):
                    self.fail('cancel_dialog', 'the game asked to cancel the selected order')
                if order_dialog(fields):
                    # The native list opens the Select dialog directly; its popup may not repeat the order name, but
                    # this row's own text already named it before ENTER.
                    if fields['focus_id'] == CANCEL_ITEM or plain(fields['text']).startswith('cancel'):
                        self.phase = 'select_confirm'
                        return self.act('up', 'move from Cancel to Select')
                    if positive_item(fields):
                        self.phase = 'select_done'
                        return self.act('enter', 'Select the exact order in its dialog')
                    return self.wait_select_item('the order Select dialog does not focus its Select item')
                if exact_order(fields['text'], self.order) and summary_marker(line):
                    self.summary_ui = line
                    self.phase = 'select_wait'
                    return self.act('enter', 'select the exact order')
                if exact_order(fields['text'], self.order):
                    # The exact row is still focused: a voiced line may have eaten the first ENTER. Retrying on the
                    # same exact row can only open its summary, never another order's.
                    if self.waits.get('summary_retry', 0) < 3 and self.waits.get(phase, 0) >= 2:
                        self.waits['summary_retry'] = self.waits.get('summary_retry', 0) + 1
                        return self.act('enter', 'retry the exact order summary')
                    return self.wait('the exact order summary has not opened')
                return self.wait('the exact order summary has not opened')

            if phase == 'select_wait':
                if 'Cancel the selected order' in (line or ''):
                    self.fail('cancel_dialog', 'the game asked to cancel the selected order')
                if fields['menu'] != 'Mission':
                    return self.wait('the order list has not returned after Select')
                if exact_order(fields['text'], self.order) and not summary_marker(line):
                    self.selected_ui = line
                    self.phase = 'accept'
                    return self.act('accept', 'click Accept Order(s) with the exact order selected')
                if exact_order(fields['text'], self.order) and summary_marker(line):
                    if self.waits.get('select_retry', 0) < 2:
                        self.waits['select_retry'] = self.waits.get('select_retry', 0) + 1
                        return self.act('enter', 'retry Select on the exact order summary')
                return self.wait('the selected exact order is not visible')

            if phase == 'accept':
                if fields['menu'] != 'Mission' or fields['dialog'] not in ('', 'none'):
                    self.fail('accept_not_ready', 'the Accept Order(s) page is no longer the guarded list')
                if self.order_verified:
                    if fields['focus'] and self.verified_focus and fields['focus'] not in self.accept_focus():
                        self.fail('accept_not_focused', 'the focused row is not the order verified in its dialog')
                elif not exact_order(fields['text'], self.order):
                    self.fail('accept_not_focused', 'the focused row is not the exact order')
                return self.act('accept', 'click Accept Order(s) with the exact order selected')

            self.fail('unknown_phase', f'no handler for phase {phase}')

    def accept_focus(self):
        """The cursor rows Accept may be clicked on: the verified row, and the row the game itself moved the cursor
        to right after Select (the selection stays on the verified row; the order table check follows Accept)."""
        return {focus for focus in (self.verified_focus, self.focus_after_select) if focus}

    def force_accept_guard(self, line):
        """The last check before the Accept click: the exact order row is focused on the plain order list.

        A row verified from its own Select dialog keeps that proof; its focus identity must not have changed, because
        the row text may still be empty. Every other row must carry the exact order number and title."""
        fields = ui_fields(line)
        if fields['menu'] != 'Mission' or fields['dialog'] not in ('', 'none'):
            self.fail('accept_not_ready', 'the Accept Order(s) page is no longer the guarded list', line)
        if self.order_verified:
            if fields['focus'] and self.verified_focus and fields['focus'] not in self.accept_focus():
                self.fail('accept_not_focused', 'the focused row is not the order verified in its dialog', line)
            return
        if not exact_order(fields['text'], self.order):
            self.fail('accept_not_focused', 'the focused row is not the exact order', line)


def next_ui(live, slot, previous, timeout):
    """The next UI line after a pad script, preferring the first line that changed; else the current line."""
    changed = live.wait_ui(slot, lambda state: bool(state) and state != previous, timeout)
    return changed or live.ui(slot)


def open_terminal(live, slot, evidence=None, aside=(), sender=None):
    """Open SENDER's terminal (default SENDER_TERMINAL) and return its main-menu UI line.

    ASIDE copies are put 4 m off first, as storyplay.open_terminal does, so two bodies do not push each other off the
    terminal. Each try is the kit's known walk-in sequence (place, optional nudge, 2 s F hold); a try that opens
    something else is closed with ESC before the next one. Every try's stance, nudge and UI line is recorded in the
    evidence, so one live run names the stance that opened the terminal. Raises NativeStop with every attempt."""
    evidence = evidence if evidence is not None else {}
    sender = sender or SENDER_TERMINAL
    stance = sender['stance']
    for other in aside:
        live.ds(other, 'cmd', 'puppet.ride', 'place', str(stance[0] + 4 + int(other)), str(stance[1] + 3),
                str(stance[2]), str(stance[3]))
        time.sleep(2)
    attempts = []
    for index, (spot, nudge) in enumerate(terminal_tries(sender)):
        placed = live.ds(slot, 'cmd', 'puppet.ride', 'place', *[str(value) for value in spot])
        time.sleep(4)
        lines = ['tap C', 'wait 800', 'tap C', 'wait 800']
        if nudge:
            lines += [part for part in nudge.split(';') if part]
        lines += ['key F 2000', 'wait 3500']
        live.pad_done(slot, lines, timeout=60)
        line = live.wait_ui(slot, lambda state: bool(state) and 'TerminalOperation' in state, 12)
        shown = (line or live.ui(slot))[:500]
        attempts.append(dict(attempt=index, stance=list(spot), nudge=nudge,
                             place=(placed or '')[-300:], ui=shown))
        if line:
            menu = live.wait_ui(slot, lambda state: 'TerminalOperation' in state and 'ui_device_menu_view' in state, 180)
            if menu:
                evidence.update(terminal_try=index, terminal_ui=menu[:500], terminal=dict(sender),
                                terminal_attempts=attempts)
                return menu
        live.pad_done(slot, ['tap ESC', 'wait 1500'], timeout=20)
    raise NativeStop('terminal_not_open', f'the confirmed {sender["name"]} terminal did not open',
                     dict(attempts=attempts, tries=[attempt['ui'] for attempt in attempts],
                          stance=list(stance), terminal=dict(sender)))


HEAD_OUT_TRANSITION_WAITS = 60   # 2 s reads after a Head out that kept the terminal open (its cutscene)
MAX_HEAD_OUTS = 3   # Head out OK presses in one preparation (a retrieved vehicle can bring Baggage back once)


def prepare_after_accept(live, slot, order, limit=150, verified_focus=None, also_focus=None):
    """From the order list (exact order selected) to 'Head out?' OK, as storyplay.after_accept, with the order guard.

    The Accept Order(s) click and the preparation menus are only pressed on the known UI states. A focused Mission row
    that is not the exact order is refused; a row VERIFIED_FOCUS was proven by its own Select dialog, whose text may be
    the only place the order is named, so that exact focused row is accepted instead. An unrecognised state is waited
    out at most MAX_PREP_UNKNOWN times and then reported. Returns ok, the steps and bounded evidence."""
    done, loaded, seen, unknown = [], False, [], 0
    vehicle_tries = 0   # the Vehicle step after Fabricate at a garage facility (b7-cursor3, Lake Knot City)

    def stop(kind, why):
        return dict(ok=False, kind=kind, why=why, steps=done, seen=seen[-12:])

    for _ in range(limit):
        line = live.ui(slot)
        seen.append((line or '')[:400])
        fields = ui_fields(line)
        menu, focus, dialog, text = fields['menu'], fields['focus'], fields['dialog'], fields['text']
        if 'TerminalOperation' not in (line or '') or menu in ('', 'unknown'):
            # A page transition can show an empty/unknown menu for a tick; only a terminal that stays gone is a stop.
            # After a Head out that did not close the terminal the game plays a terminal cutscene first
            # (b7-headout8: TerminalOperation+Cutscene, menu unknown, over 28 s; b7-wait7 then showed Baggage again).
            if 'head_out' in done and line and 'TerminalOperation' not in line and 'UI state: ' in line:
                done.append('terminal_closed')   # the post-Head-out transition ended in the world
                return dict(ok=True, steps=done, seen=seen[-12:])
            unknown += 1
            if 'head_out' in done and 'TerminalOperation' in (line or ''):
                if unknown > HEAD_OUT_TRANSITION_WAITS:
                    return stop('head_out_transition', 'the terminal stayed in its post-Head-out transition')
            elif unknown > MAX_PREP_UNKNOWN:
                return stop('preparation_left_terminal', 'the terminal closed before Head out')
            live.pad_done(slot, ['wait 2000'], timeout=15)
            done.append('wait:terminal_transition')
            continue
        if 'Cancel the selected order' in line:
            live.pad_done(slot, ['tap ESC 150', 'wait 2500'], timeout=30)
            done.append('cancel_dialog_esc')
            continue
        if dialog.startswith('pnl_mission_menu_confirmation_dialog'):
            if '_ok' in focus:
                live.pad_done(slot, ['tap ENTER', 'wait 6000'], timeout=40)
                done.append('heavy_ok')
            else:
                live.pad_done(slot, ['tap LEFT', 'wait 1200'], timeout=30)
            continue
        if dialog.startswith('pnl_tutorial'):
            live.pad_done(slot, ['point 0.866 0.74 1200 LMB', 'wait 3500'], timeout=40)
            done.append('tutorial')
            continue
        if menu == 'Wish' and focus.startswith('pnl_wish_menu_tutorial_ok_button'):
            live.pad_done(slot, ['tap ENTER 150', 'wait 2500'], timeout=30)
            done.append('fabricate_tutorial_ok')
            continue
        if dialog.startswith('pnl_wish_menu_select_item_detail'):
            live.pad_done(slot, ['tap ESC 150', 'wait 2500'], timeout=30)
            done.append('fabricate_item_esc')
            continue
        if dialog.startswith('pnl_dvc_prep_accept_confirm'):
            if '_ok' in focus:
                live.pad_done(slot, ['tap ENTER', 'wait 6000'], timeout=40)
                done.append('head_out')
                # Head out is final only once the terminal has closed. b7-wait7: with a retrieved vehicle the game
                # came back to the Baggage page (65.2 -> 100.7 kg) after OK; that page is driven again, at most
                # MAX_HEAD_OUTS times in all.
                after = live.ui(slot) or ''
                seen.append(after[:400])
                if 'TerminalOperation' not in after:
                    return dict(ok=True, steps=done, seen=seen[-12:])
                if done.count('head_out') >= MAX_HEAD_OUTS:
                    return stop('head_out_returned', f'Head out OK {MAX_HEAD_OUTS} times and the terminal stayed open')
                loaded = False   # the page that came back is loaded and confirmed again
                done.append('head_out_returned:' + ui_fields(after)['menu'])
                continue
            live.pad_done(slot, ['tap LEFT', 'wait 1200'], timeout=30)
            continue
        if menu == 'Wish' and dialog in ('', 'none'):
            live.pad_done(slot, ['point 0.278 0.807 1200 LMB', 'wait 5000'], timeout=40)
            done.append('fabricate_confirm')
            continue
        if menu == 'Mission' and dialog in ('', 'none'):
            if verified_focus is not None:
                if focus and focus not in (verified_focus, also_focus):   # also: where the game moved it after Select
                    return stop('accept_order_not_focused',
                                'the list before Accept Order(s) is not the row verified in its dialog')
            elif not exact_order(text, order):
                return stop('accept_order_not_focused',
                            'the list before Accept Order(s) is not focused on the exact order')
            live.pad_done(slot, [ACCEPT_CLICK, 'wait 6000'], timeout=40)
            done.append('accept')
            continue
        if menu == 'Vehicle' and dialog in ('', 'none') and focus.startswith('itm_vehicle_menu_command_list_item'):
            # b7-vehicle4: taking the vehicle opens its command list, focused on 'Retrieve Vehicle' (the garage's own
            # retrieve). It is pressed once; any other command is never pressed.
            if plain(text).startswith('retrieve vehicle') and 'vehicle_retrieve' not in done:
                live.pad_done(slot, ['tap ENTER 150', 'wait 5000'], timeout=40)
                done.append('vehicle_retrieve')
                continue
            return stop('preparation_vehicle_command', f'the vehicle command list shows {text[:60]!r}')
        if menu == 'Vehicle' and dialog in ('', 'none') and focus.startswith('pnl_vehicle_menu_accept'):
            # b7-retrieve5: after Retrieve Vehicle the page asks Confirm (a panel, not a dialog); pressed once.
            if plain(text) == 'confirm' and 'vehicle_retrieve' in done and 'vehicle_accept' not in done:
                live.pad_done(slot, ['tap ENTER 150', 'wait 6000'], timeout=40)
                done.append('vehicle_accept')
                continue
            return stop('preparation_vehicle_accept', f'the vehicle Confirm panel shows {text[:60]!r} again or early')
        if menu == 'Vehicle' and dialog not in ('', 'none'):
            # A confirmation after Retrieve Vehicle: only an OK/Yes focus is pressed.
            if 'vehicle_retrieve' in done and any(word in focus.lower() for word in ('_ok', 'yes')):
                live.pad_done(slot, ['tap ENTER 150', 'wait 5000'], timeout=40)
                done.append('vehicle_confirm')
                continue
            return stop('preparation_vehicle_dialog', f'the Vehicle page shows dialog {dialog} focused on {focus}')
        if menu == 'Vehicle' and dialog in ('', 'none') and 'itm_vechicle_menu_list_item' in focus:
            # A facility with a garage offers its vehicles during preparation. Skipping (ESC) is tried first; if the
            # page comes back, the focused vehicle is taken (ENTER). Nothing else is pressed on this page.
            vehicle_tries += 1
            if vehicle_tries == 1:
                live.pad_done(slot, ['tap ESC 150', 'wait 3000'], timeout=30)
                done.append('vehicle_skip')
                continue
            if vehicle_tries == 2:
                live.pad_done(slot, ['tap ENTER 150', 'wait 4000'], timeout=30)
                done.append('vehicle_take:' + text.split('|')[0][:40])
                continue
            return stop('preparation_vehicle_page', 'the Vehicle page stayed after skipping and taking a vehicle')
        if menu in ('Baggage', 'Preparation') and dialog in ('', 'none'):
            if 'action_list_item' in focus:
                live.pad_done(slot, ['key ENTER 1500', 'wait 4000'], timeout=40)
                loaded = True
                done.append('load_all')
            elif not loaded:
                live.pad_done(slot, ['tap ENTER', 'wait 3000'], timeout=40)
                done.append('open_cargo')
            else:
                live.pad_done(slot, ['point 0.234 0.803 1500 LMB', 'wait 4000'], timeout=40)
                done.append('confirm')
            continue
        unknown += 1
        if unknown > MAX_PREP_UNKNOWN:
            return stop('preparation_not_reached', f'the preparation stopped at {menu}/{dialog}')
        live.pad_done(slot, ['wait 3000'], timeout=20)
        done.append(f'wait:{menu}/{dialog}')
    return stop('preparation_not_reached', f'{limit} steps without Head out')


def accept_order(live, slot, order, read_order=None, aside=(), max_seconds=240.0, evidence=None):
    """Accept exactly ORDER at the confirmed terminal, finish Head out, and return the bounded evidence.

    READ_ORDER(slot) returns the order table row just before the Accept click; the row must be Available. The Accept
    click itself is guarded by `force_accept_guard`. Raises NativeStop for every missing state."""
    evidence = dict(evidence or {})
    sender = sender_for(order)
    evidence.update(order=dict(key=order.get('key'), display=order['display'], mission=order['mission'],
                               name=order['name'], sender=dict(sender), checkpoint=dict(CHECKPOINT)))
    line = open_terminal(live, slot, evidence, aside=aside, sender=sender)
    flow = GuardedOrderFlow(order)
    steps = []
    deadline = time.monotonic() + max_seconds
    while True:
        if time.monotonic() > deadline:
            flow.fail('accept_timeout', f'the guarded native acceptance did not reach Accept Order(s) in {max_seconds:g} s')
        verdict = flow.step(line)
        step = dict(action=verdict['action'], phase=verdict['phase'], why=verdict['why'], ui=(line or '')[:500])
        if 'key' in verdict:
            step['key'] = verdict['key']
        steps.append(step)
        if verdict['action'] == 'wait':
            time.sleep(1)
            line = live.ui(slot)
            continue
        if verdict['action'] == 'accept':
            break
        if verdict['action'] == 'enter':
            pad = ['tap ENTER', 'wait 2500']
        elif verdict['action'] == 'down':
            pad = ['tap DOWN 150', 'wait 700']
        elif verdict['action'] == 'up':
            pad = ['tap UP 150', 'wait 700']
        elif verdict['action'] == 'escape':
            pad = ['tap ESC 150', 'wait 1200']
        elif verdict['action'] == 'tab_next':
            # The order list wrapped at its last row: page the Mission page's tabs (TAB_PREVIOUS/NEXT). The shoulder
            # buttons are gamepad buttons, so the pad line is `press`, not the keyboard `tap` the arrows use.
            pad = [f'press {verdict["key"]} 150', 'wait 1200']
        else:
            flow.fail('unknown_action', f'no pad script for {verdict["action"]}')
        live.pad_done(slot, pad, timeout=45)
        line = next_ui(live, slot, line, 12)
    flow.force_accept_guard(line)
    row = read_order(slot) if read_order else None
    if row is not None and row.get('state') != 1:
        flow.fail('order_not_available_before_accept',
                  f'the exact order is {row.get("state_name")} (state {row.get("state")}) before Accept Order(s)', line)
    live.pad_done(slot, [ACCEPT_CLICK, 'wait 6000'], timeout=90)
    steps.append(dict(action='click_accept', phase='accept', why='Accept Order(s)', ui=(line or '')[:500]))
    prep = prepare_after_accept(live, slot, order, verified_focus=flow.verified_focus,
                                also_focus=flow.focus_after_select)
    evidence.update(steps=steps[-80:], flow=flow.evidence(), prep=prep, order_before=row)
    if not prep.get('ok'):
        raise NativeStop(prep.get('kind') or 'preparation_not_reached',
                         prep.get('why') or 'the preparation did not reach Head out', evidence)
    return evidence
