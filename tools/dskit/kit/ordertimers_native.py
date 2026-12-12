#!/usr/bin/env python3
"""Guarded native terminal acceptance of the timed Order 38 for ordertimers_smoke.

The smoke's default start is the lab request (`puppet.cargo order 270`). The lab request queues the order but runs no
mission graph, so the game's mission event timer stays StandBy and the smoke can only report the missing native stage.
`ORDERTIMERS_START=native` opts into the game's own terminal UI instead: Take on Orders -> Orders for Sam -> the exact
`[Order No. 38] [URGENT] Emergency Provisions Delivery: South KC` row -> summary -> Select -> Accept Order(s) ->
Delivery Preparation -> Head out. Nothing here writes a timer, game memory or an order state: every input goes through
the mod's pad scripts and every decision is read back from the UI line first.

Only the confirmed sender and checkpoint are used. The order book puts the order's start at Lake Knot City
Distribution Center (PPX source, 2026-12-05), and ep3-28h is the checkpoint the read-only census (2026-12-11) saw offering
display no. 38 as Available. The caller refuses any other baseline before it launches a game.

Guards. A selection is made only when the UI line names the exact order (its `Order No. 38` marker and its full title)
or the exact known menu row (`Take on Orders`, `Orders for Sam`). Any other list row is scrolled past, never selected;
a missing menu, an order that does not appear, a summary that never opens, a Select that does not return to the list,
or a focus on another order stops with `NativeStop` and the exact UI state, never with blind input. The preparation
phase turns the accepted order into Progress and finishes at 'Head out?'; it is the same menu walk as
storyplay.after_accept, with the order guard added to every Accept Order(s) click.

The native Mission page's order rows are `itm_mission_menu_list_item#N`. Their readable text is not always available:
the row carries its decorative panels and cursor variants before its text panel, more than the reader's per-line node
budget, so a live row can be `text=""` (observed at Lake Knot City Distribution Center, 2026-12-12; the reader's budget
now covers the whole row). Such a row is still identified before anything is selected: ENTER opens that row's own
Select dialog, whose popup carries the order number and name. A row whose own text already names the order is confirmed
through the same dialog. A dialog speaking for another order (or naming none when the row did not name one) is cancelled
with ESC and the next row is opened. The load-bearing `Accept Order(s)` click then requires the row verified from its
dialog (or its own text) to still be focused.
"""
import re
import time

ORDER_DISPLAY = 38
ORDER_MISSION = 0x10e
ORDER_NAME = '[URGENT] Emergency Provisions Delivery: South KC'
ORDER_TITLE = 'Emergency Provisions Delivery: South KC'
ORDER_SOURCE = 'private research order book (2026-12-05): display no. 38 maps to native mission 0x10e'

# The confirmed sender terminal. Coordinates are the kit's Lake Knot terminal stance (lockers_smoke/ledgerplaces_smoke),
# which is also where ep3-28h loads the porter facing the terminal. The four tries are the same walk-in sequence those
# smokes use: place, optional nudge, then a 2 s F hold.
SENDER_TERMINAL = dict(
    key='lake-knot-dc', name='Lake Knot City Distribution Center',
    stance=(1052.25, 410.97, 143.63, 291.1),
    source='private research order book (2026-12-05, PPX start facility) and the kit Lake Knot terminal stance')
CHECKPOINT = dict(save='ep3-28h',
                  source='read-only ordertimers census (2026-12-11): ep3-28h offers display no. 38 as Available')
TERMINAL_TRIES = (
    ((1052.25, 410.97, 143.63, 291.1), ''),
    ((1052.25, 410.97, 143.63, 291.1), 'key W 250;wait 800'),
    ((1052.25, 410.97, 143.63, 324.5), ''),
    ((1052.25, 410.97, 143.63, 324.5), 'key W 250;wait 800'),
)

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
    reader's `|`-joined text can carry it as a bare field: `38|Emergency Provisions Delivery: South KC|...`. A labelled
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
        self.opened_rows = set()       # rows opened and cancelled, never selected
        self.order_verified = False    # the exact order was named by a dialog before any selection

    def evidence(self):
        return dict(phase=self.phase, menu_scrolls=self.menu_scrolls, list_scrolls=self.list_scrolls,
                    list_ui=self.list_ui, summary_ui=self.summary_ui, selected_ui=self.selected_ui,
                    row_focus=self.row_focus, verified_focus=self.verified_focus,
                    opened_rows=sorted(self.opened_rows), order_verified=self.order_verified,
                    rows=self.list_rows[-20:], seen=self.seen[-10:])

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
                self.list_scrolls += 1
                if self.list_scrolls > self.max_list_scrolls:
                    self.fail('order_not_in_list',
                              f'no row for display no. {self.order["display"]} in {self.max_list_scrolls} rows')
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
                        self.fail('selected_row_changed', 'the focused row changed after Select; refusing Accept')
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
                    if fields['focus'] and self.verified_focus and fields['focus'] != self.verified_focus:
                        self.fail('accept_not_focused', 'the focused row is not the order verified in its dialog')
                elif not exact_order(fields['text'], self.order):
                    self.fail('accept_not_focused', 'the focused row is not the exact order')
                return self.act('accept', 'click Accept Order(s) with the exact order selected')

            self.fail('unknown_phase', f'no handler for phase {phase}')

    def force_accept_guard(self, line):
        """The last check before the Accept click: the exact order row is focused on the plain order list.

        A row verified from its own Select dialog keeps that proof; its focus identity must not have changed, because
        the row text may still be empty. Every other row must carry the exact order number and title."""
        fields = ui_fields(line)
        if fields['menu'] != 'Mission' or fields['dialog'] not in ('', 'none'):
            self.fail('accept_not_ready', 'the Accept Order(s) page is no longer the guarded list', line)
        if self.order_verified:
            if fields['focus'] and self.verified_focus and fields['focus'] != self.verified_focus:
                self.fail('accept_not_focused', 'the focused row is not the order verified in its dialog', line)
            return
        if not exact_order(fields['text'], self.order):
            self.fail('accept_not_focused', 'the focused row is not the exact order', line)


def next_ui(live, slot, previous, timeout):
    """The next UI line after a pad script, preferring the first line that changed; else the current line."""
    changed = live.wait_ui(slot, lambda state: bool(state) and state != previous, timeout)
    return changed or live.ui(slot)


def open_terminal(live, slot, evidence=None, aside=()):
    """Open the confirmed sender terminal and return its main-menu UI line.

    ASIDE copies are put 4 m off first, as storyplay.open_terminal does, so two bodies do not push each other off the
    terminal. Each try is the kit's known Lake Knot sequence (place, optional nudge, 2 s F hold); a try that opens
    something else is closed with ESC before the next one. Raises NativeStop with every try's line."""
    evidence = evidence if evidence is not None else {}
    stance = SENDER_TERMINAL['stance']
    for other in aside:
        live.ds(other, 'cmd', 'puppet.ride', 'place', str(stance[0] + 4 + int(other)), str(stance[1] + 3),
                str(stance[2]), str(stance[3]))
        time.sleep(2)
    tries = []
    for index, (spot, nudge) in enumerate(TERMINAL_TRIES):
        live.ds(slot, 'cmd', 'puppet.ride', 'place', *[str(value) for value in spot])
        time.sleep(4)
        lines = ['tap C', 'wait 800', 'tap C', 'wait 800']
        if nudge:
            lines += [part for part in nudge.split(';') if part]
        lines += ['key F 2000', 'wait 3500']
        live.pad_done(slot, lines, timeout=60)
        line = live.wait_ui(slot, lambda state: bool(state) and 'TerminalOperation' in state, 12)
        tries.append((line or live.ui(slot))[:500])
        if line:
            menu = live.wait_ui(slot, lambda state: 'TerminalOperation' in state and 'ui_device_menu_view' in state, 180)
            if menu:
                evidence.update(terminal_try=index, terminal_ui=menu[:500], terminal=dict(SENDER_TERMINAL))
                return menu
        live.pad_done(slot, ['tap ESC', 'wait 1500'], timeout=20)
    raise NativeStop('terminal_not_open', 'the confirmed Lake Knot terminal did not open',
                     dict(tries=tries, stance=list(stance), terminal=dict(SENDER_TERMINAL)))


def prepare_after_accept(live, slot, order, limit=60, verified_focus=None):
    """From the order list (exact order selected) to 'Head out?' OK, as storyplay.after_accept, with the order guard.

    The Accept Order(s) click and the preparation menus are only pressed on the known UI states. A focused Mission row
    that is not the exact order is refused; a row VERIFIED_FOCUS was proven by its own Select dialog, whose text may be
    the only place the order is named, so that exact focused row is accepted instead. An unrecognised state is waited
    out at most MAX_PREP_UNKNOWN times and then reported. Returns ok, the steps and bounded evidence."""
    done, loaded, seen, unknown = [], False, [], 0

    def stop(kind, why):
        return dict(ok=False, kind=kind, why=why, steps=done, seen=seen[-12:])

    for _ in range(limit):
        line = live.ui(slot)
        seen.append((line or '')[:400])
        fields = ui_fields(line)
        menu, focus, dialog, text = fields['menu'], fields['focus'], fields['dialog'], fields['text']
        if 'TerminalOperation' not in (line or '') or menu in ('', 'unknown'):
            # A page transition can show an empty/unknown menu for a tick; only a terminal that stays gone is a stop.
            unknown += 1
            if unknown > MAX_PREP_UNKNOWN:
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
                return dict(ok=True, steps=done, seen=seen[-12:])
            live.pad_done(slot, ['tap LEFT', 'wait 1200'], timeout=30)
            continue
        if menu == 'Wish' and dialog in ('', 'none'):
            live.pad_done(slot, ['point 0.278 0.807 1200 LMB', 'wait 5000'], timeout=40)
            done.append('fabricate_confirm')
            continue
        if menu == 'Mission' and dialog in ('', 'none'):
            if verified_focus is not None:
                if focus and focus != verified_focus:
                    return stop('accept_order_not_focused',
                                'the list before Accept Order(s) is not the row verified in its dialog')
            elif not exact_order(text, order):
                return stop('accept_order_not_focused',
                            'the list before Accept Order(s) is not focused on the exact order')
            live.pad_done(slot, [ACCEPT_CLICK, 'wait 6000'], timeout=40)
            done.append('accept')
            continue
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
    evidence.update(order=dict(key=order.get('key'), display=order['display'], mission=order['mission'],
                               name=order['name'], sender=dict(SENDER_TERMINAL), checkpoint=dict(CHECKPOINT)))
    line = open_terminal(live, slot, evidence, aside=aside)
    flow = GuardedOrderFlow(order)
    steps = []
    deadline = time.monotonic() + max_seconds
    while True:
        if time.monotonic() > deadline:
            flow.fail('accept_timeout', f'the guarded native acceptance did not reach Accept Order(s) in {max_seconds:g} s')
        verdict = flow.step(line)
        steps.append(dict(action=verdict['action'], phase=verdict['phase'], why=verdict['why'], ui=(line or '')[:500]))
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
    prep = prepare_after_accept(live, slot, order, verified_focus=flow.verified_focus)
    evidence.update(steps=steps[-80:], flow=flow.evidence(), prep=prep, order_before=row)
    if not prep.get('ok'):
        raise NativeStop(prep.get('kind') or 'preparation_not_reached',
                         prep.get('why') or 'the preparation did not reach Head out', evidence)
    return evidence
