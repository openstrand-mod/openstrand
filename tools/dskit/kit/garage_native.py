#!/usr/bin/env python3
"""Bounded, cold, disposable acceptance recipe for the game's native garage store/retrieve.

The exact garage state is read by ``garage_accept.py`` (the parking manager ``[image+0x7bf5798]``: status ``+0xc0``,
state ``+0xc8``, lift actor ``+0x460``, storing actor ``+0x470``, plus the bounded vehicle census).  This module adds
the native menu walk that makes the state change through the game's own terminal: the known Episode 3 save at the Lake
Knot garage, the confirmed Lake Knot terminal stance, and the terminal first page's ``Garage`` row.  Nothing here calls
the game or writes game memory: every input is a pad script and every decision is read from the mod's ``UI state:``
line before the next input.

The acceptance is deliberately gated by what is pinned:

* pinned: the terminal stance and the four tries, the terminal ``Garage`` row (found by an exact text node in the
  ``itm_delivery_first_menu`` list, never by a fixed index), the ``Vehicle`` sub-page identity (``menu=Vehicle``), the
  before/after ``garage_accept`` receipts, and the exact comparison of the same vehicle (nonzero GUID first, else the
  live GameActor id within one process creation).
* not pinned: the Vehicle sub-page's row labels and any confirmation popup.  With no configured label the recipe
  performs a bounded read-only discovery and returns ``skipped`` with the rows it saw; it never selects a row it has
  not matched exactly.  With a label configured (``GARAGE_NATIVE_STORE_LABEL`` and friends) it selects only the row
  whose shown text has an exact node equal to that label.  A dialog it cannot match exactly is cancelled with ESC,
  never confirmed.

Run it dry (no Windows, no game, nothing written)::

    garage_native.py --dry [--exe DISPOSABLE_COPY/ds.exe]

Game-free tests: ``tools/dskit/tests/test_garage_native.py``.  The live entry points (``store`` and ``retrieve``) take
an object with the kit's ``ui``/``wait_ui``/``pad_done``/``ds`` calls and an injected read-only ``capture`` callable;
a cold smoke or probe owns the launch and the standard ending.  This module never starts a game.
"""
from contextlib import contextmanager
import copy
import json
import os
import re
import sys
import time

import garage_accept as ga

BASELINE = 'ep3-28h'
COPIES = 1
COLD = True
SLOTS = {'store': 0, 'retrieve': 0}

# The garage truck the kit's vehicle smokes know on ep3-28h (vehicles_smoke/parked_smoke WAYPOINTS; the class is
# garage_accept.FIXTURE's truck body and the live census actor 0x2000b).
GARAGE_TRUCK = dict(
    waypoints=[(1061.5, 423.5, None), (1061.5, 417.5, None), (1055.2, 418.5, None), (1055.2, 418.5, 35.0)],
    enter='tap:7C; wait:300; tap:F:250',
    vtable_rva='0x3e26790',
    actor_id='0x2000b',
    role='the exact vehicle expected on the parking lift (the receipt names it); this recipe does not drive it',
    source='tools/dskit/kit/vehicles_smoke.py and parked_smoke.py WAYPOINTS, garage_accept.FIXTURE',
)

# The confirmed Distribution Center south of Lake Knot City terminal stance and walk-in tries (lockers_smoke,
# ledgerplaces_smoke, ordertimers_native SENDERS['lake-knot-dc']).
TERMINAL = dict(
    key='lake-knot-dc',
    name='Lake Knot City Distribution Center',
    stance=(1052.25, 410.97, 143.63, 291.1),
    source="ledgerplaces_smoke TERMINAL and ordertimers_native SENDERS['lake-knot-dc']",
)
TERMINAL_TRIES = (
    ((1052.25, 410.97, 143.63, 291.1), ''),
    ((1052.25, 410.97, 143.63, 291.1), 'key W 250;wait 800'),
    ((1052.25, 410.97, 143.63, 324.5), ''),
    ((1052.25, 410.97, 143.63, 324.5), 'key W 250;wait 800'),
)

# The terminal first page on ep3-28h: Take on Orders .. Garage (DOWN x7) .. Private Room (DOWN x9).  The row is
# matched by its exact shown label inside the first-menu list, not by the index (rows moved between visits live).
GARAGE_ROW = dict(
    label='Garage',
    focus_prefix='itm_delivery_first_menu',
    index_seen=7,
    source='gameplay-playbook.md terminal rows and ledgerplaces_smoke CONFIRM comment (ep3-28h DOWN x7)',
)

# The device menu's Vehicle sub-page (DSUIDeviceMenuFunctionResource PageElementResource_* index 0x11; mod/ui.h
# subPageName).  It is the identity a garage stage must see before any row in it is considered.
VEHICLE_MENU = dict(
    menu='Vehicle',
    sub_page=0x11,
    page='ui_device_menu_view',
    source='mod/ui.h subPageName and ui-research/H-ui-menus-input.md sub-page table',
)

MAX_MENU_SCROLLS = 12
MAX_VEHICLE_SCROLLS = 16
MAX_WAITS = 24
MAX_CONFIRM_WAITS = 12
MAX_ESC = 8
LABEL_RE = re.compile(r"[A-Za-z0-9][A-Za-z0-9 .,'&()_/+-]{0,63}\Z")
GARAGE_STORE_EXPORT = 0x2d6eea0   # evidence only: the native store export is never called

GUARDS = (
    'the recipe is cold and disposable: save baseline ep3-28h on a kit copy, never a warm session',
    'the terminal Garage row is selected only by an exact shown text node in itm_delivery_first_menu',
    'a Vehicle row is selected only by an exact shown text node equal to a configured store/retrieve label',
    'a dialog is confirmed only by an exact dialog name/focus id or an exact dialog text node; otherwise ESC',
    'with no pinned label the Vehicle menu is read-only discovery and the stage is skipped, never passed',
    'the native store export 0x2d6eea0 is named as evidence and never called',
    'nothing writes game memory; the only game reads are garage_accept capture and the mod UI state line',
    'a before/after receipt must both be readable and be the same exact vehicle; residual garage state is a skip',
)


# ---------------------------------------------------------------- small parsers -----------------------------------------
def ui_fields(line):
    """The menu fields of a mod ``UI state:`` line: page, menu, focus (and its element id), dialog and shown text."""
    text = line or ''
    out = {}
    for name in ('menu', 'focus', 'dialog', 'item', 'page'):
        match = re.search(rf'\b{name}=(\S+)', text)
        out[name] = match.group(1) if match else ''
    out['focus_id'] = out['focus'].split('#', 1)[0]
    tail = text[text.find(' focus='):] if ' focus=' in text else text
    match = re.search(r'\btext="([^"]*)"', tail)
    out['text'] = match.group(1) if match else ''
    match = re.search(r'\bdialogtext="([^"]*)"', text)
    out['dialog_text'] = match.group(1) if match else ''
    return out


def plain(text):
    """One lower-case phrase: the game's ``<TS>`` marker and ``|`` separators removed, whitespace collapsed."""
    return ' '.join(str(text or '').replace('<TS>', ' ').replace('|', ' ').split()).casefold()


def text_nodes(text):
    """The ``|``-separated shown text nodes, normalized.  A row's label is normally one whole node."""
    nodes = []
    for part in str(text or '').split('|'):
        node = ' '.join(part.replace('<TS>', ' ').split())
        if node:
            nodes.append(node)
    return nodes


def exact_node(text, label):
    """True only when one whole shown-text node equals LABEL (case-insensitive), never a substring."""
    want = plain(label)
    return bool(want) and any(plain(node) == want for node in text_nodes(text))


def row_is(fields, label, focus_prefix=None):
    """True only for a focused list row whose exact shown label is LABEL and whose focus id has PREFIX when given."""
    focus, focus_id = fields.get('focus', ''), fields.get('focus_id', '')
    if not focus or focus in ('none', 'unknown'):
        return False
    if focus_prefix and not focus_id.startswith(focus_prefix):
        return False
    return exact_node(fields.get('text', ''), label)


def dialog_is(fields, label):
    """True only when the open dialog's name, focus element id or a whole text node equals LABEL exactly."""
    want = plain(label)
    if not want:
        return False
    if (plain(fields.get('dialog', '')) == want or plain(fields.get('focus_id', '')) == want
            or plain(fields.get('focus', '')) == want):
        return True
    return exact_node(fields.get('dialog_text', ''), label)


def vehicle_identity(line):
    """The actual native identity of a Vehicle sub-page line, or None when it is not that sub-page."""
    fields = ui_fields(line)
    if fields.get('menu') != VEHICLE_MENU['menu'] or fields.get('page') in ('', 'none', 'unknown'):
        return None
    return dict(page=fields.get('page', ''), menu=fields.get('menu', ''), focus=fields.get('focus', ''),
                focus_id=fields.get('focus_id', ''), dialog=fields.get('dialog', ''),
                text=fields.get('text', ''), line=(line or '')[:1000])


# ---------------------------------------------------------------- flow errors -------------------------------------------
class NativeStop(Exception):
    """A pinned step could not be taken; evidence names what the game showed."""

    def __init__(self, kind, why, evidence=None):
        self.kind, self.evidence = kind, dict(evidence or {})
        super().__init__(why)


class NativeSkip(Exception):
    """An unpinned gate was reached after read-only discovery; nothing was selected and the stage is skipped."""

    def __init__(self, kind, why, evidence=None):
        self.kind, self.evidence = kind, dict(evidence or {})
        super().__init__(why)


class Refused(Exception):
    """The requested run is not this recipe (warm, another baseline, missing input)."""


# ---------------------------------------------------------------- terminal and Garage row ------------------------------
class GarageMenuFlow:
    """From ``TerminalOperation`` to the Vehicle sub-page, selecting the Garage row only by an exact label.

    ``step(line)`` returns ``{action, phase, why}``: ``down``/``up`` scan, ``enter`` opens the exact Garage row,
    ``vehicle`` means the Vehicle sub-page is open (hand off to the action flow), ``wait`` asks for another read.
    The focused row's exact text node is the only selection proof; a row whose description merely mentions
    "garage" is never selected.
    """

    def __init__(self, garage_label=GARAGE_ROW['label'], max_scrolls=MAX_MENU_SCROLLS, max_waits=MAX_WAITS):
        self.garage_label = garage_label
        self.max_scrolls, self.max_waits = max_scrolls, max_waits
        self.phase = 'terminal'
        self.scrolls, self.waits = 0, {}
        self.rows, self.seen = [], []
        self.vehicle_ui = None
        self.entered = False

    def evidence(self):
        return dict(phase=self.phase, garage_label=self.garage_label, scrolls=self.scrolls,
                    rows=self.rows[-20:], seen=self.seen[-8:], vehicle_ui=self.vehicle_ui)

    def fail(self, kind, why, line=None):
        evidence = self.evidence()
        evidence['line'] = (line or '')[:1000]
        raise NativeStop(kind, why, evidence)

    def wait(self, why, line=None):
        self.waits[self.phase] = self.waits.get(self.phase, 0) + 1
        if self.waits[self.phase] > self.max_waits:
            self.fail('ui_state_not_reached', f'{self.phase}: {why}', line)
        return dict(action='wait', phase=self.phase, why=why)

    def step(self, line):
        while True:
            fields = ui_fields(line)
            self.seen.append((line or '')[:500])
            phase = self.phase
            if phase == 'terminal':
                if 'TerminalOperation' not in (line or ''):
                    return self.wait('the terminal is not open yet', line)
                if fields['menu'] == 'Delivery':
                    self.phase = 'first_menu'
                    continue
                return self.wait('the terminal first page is not up yet', line)
            if phase == 'first_menu':
                if fields['menu'] == VEHICLE_MENU['menu']:
                    self.phase = 'vehicle'
                    self.vehicle_ui = (line or '')[:1000]
                    return dict(action='vehicle', phase=self.phase, why='the Vehicle sub-page is open')
                if fields['menu'] not in ('Delivery', ''):
                    return self.wait('the terminal menu is changing', line)
                if fields['focus_id'].startswith(GARAGE_ROW['focus_prefix']):
                    self.rows.append(dict(focus=fields['focus'], text=plain(fields['text'])[:200]))
                    if row_is(fields, self.garage_label, GARAGE_ROW['focus_prefix']):
                        if self.entered:
                            return self.wait('the Garage row was already entered', line)
                        self.entered = True
                        self.phase = 'vehicle_wait'
                        return dict(action='enter', phase=self.phase,
                                    why=f'exact terminal row {self.garage_label!r}')
                    self.scrolls += 1
                    if self.scrolls > self.max_scrolls:
                        self.fail('garage_row_not_found',
                                  f'no exact {self.garage_label!r} row in {self.max_scrolls} terminal rows', line)
                    return dict(action='down', phase=self.phase,
                                why=f'scan the terminal rows for the exact {self.garage_label!r} row')
                return self.wait('the terminal first page is not focused', line)
            if phase == 'vehicle_wait':
                if fields['menu'] == VEHICLE_MENU['menu']:
                    self.phase = 'vehicle'
                    self.vehicle_ui = (line or '')[:1000]
                    return dict(action='vehicle', phase=self.phase, why='the Vehicle sub-page is open')
                if fields['menu'] == 'Delivery':
                    self.phase = 'first_menu'
                    continue
                return self.wait('the Vehicle sub-page is not open yet', line)
            if phase == 'vehicle':
                return dict(action='vehicle', phase=self.phase, why='the Vehicle sub-page is open')
            self.fail('unknown_phase', f'no handler for phase {phase}', line)


# ---------------------------------------------------------------- Vehicle sub-page and action --------------------------
class VehicleActionFlow:
    """Bounded read-only discovery of the Vehicle sub-page, selecting only an exact configured action label.

    No label configured means discovery only: the flow scrolls a bounded number of rows, records their exact text and
    raises ``NativeSkip``; it never presses ENTER in the Vehicle sub-page.  With a label, only a focused row whose
    whole text node equals it is selected.  If a dialog opens, only an exact ``confirm`` may be entered; anything else
    is cancelled with ESC.  The caller proves the actual state change with ``garage_accept`` receipts.
    """

    def __init__(self, action_label=None, confirm=None, max_scrolls=MAX_VEHICLE_SCROLLS, max_waits=MAX_CONFIRM_WAITS):
        self.action_label, self.confirm = action_label, confirm
        self.max_scrolls, self.max_waits = max_scrolls, max_waits
        self.phase = 'scan'
        self.scrolls, self.waits = 0, 0
        self.rows, self.dialogs, self.seen = [], [], []
        self.selected_label = None
        self.identity = None
        self.abort_kind = None

    def evidence(self):
        return dict(phase=self.phase, action_label=self.action_label, confirm=self.confirm,
                    selected_label=self.selected_label, identity=self.identity, scrolls=self.scrolls,
                    aborted=self.abort_kind, rows=self.rows[-30:], dialogs=self.dialogs[-10:],
                    seen=self.seen[-10:])

    def skip(self, kind, why, line=None):
        evidence = self.evidence()
        evidence['line'] = (line or '')[:1000]
        raise NativeSkip(kind, why, evidence)

    def fail(self, kind, why, line=None):
        evidence = self.evidence()
        evidence['line'] = (line or '')[:1000]
        raise NativeStop(kind, why, evidence)

    def act(self, action, why):
        return dict(action=action, phase=self.phase, why=why)

    def step(self, line):
        fields = ui_fields(line)
        self.seen.append((line or '')[:500])
        if self.phase in ('done', 'aborted'):
            return self.act(self.phase, self.abort_kind or 'finished')
        dialog = fields['dialog']
        if dialog not in ('', 'none', 'unknown'):
            self.dialogs.append(dict(dialog=dialog, focus=fields['focus'], text=plain(fields['dialog_text'])[:200]))
            if self.phase == 'confirm':
                self.waits += 1
                if self.waits > self.max_waits:
                    self.phase = 'done'
                    return self.act('done', 'the confirmed dialog stayed; the receipt decides')
                return self.act('wait', 'the exact confirm was sent; waiting for the dialog to close')
            if self.confirm and dialog_is(fields, self.confirm):
                self.phase = 'confirm'
                return self.act('enter', f'exact confirm dialog {self.confirm!r}')
            self.abort_kind = 'unknown_dialog'
            self.phase = 'aborted'
            return self.act('escape', f'the dialog {dialog!r} is not the pinned confirm; cancelling')
        if self.phase == 'confirm':
            self.phase = 'done'
            return self.act('done', 'the confirm dialog closed')
        if fields['menu'] != VEHICLE_MENU['menu']:
            if self.selected_label:
                # The action was selected and the Vehicle page closed: the receipt decides whether it happened.
                self.phase = 'done'
                return self.act('done', 'the Vehicle sub-page closed after the exact selection')
            self.abort_kind = 'left_vehicle_menu'
            self.phase = 'aborted'
            return self.act('escape', f'the Vehicle sub-page changed to {fields["menu"]!r}')
        if self.selected_label:
            self.waits += 1
            if self.waits > self.max_waits:
                self.phase = 'done'
                return self.act('done', 'the action page stayed; the receipt decides')
            return self.act('wait', 'waiting for the action result or dialog')
        if not fields['focus'] or fields['focus'] in ('none', 'unknown'):
            self.waits += 1
            if self.waits > self.max_waits:
                self.skip('vehicle_row_not_focused', 'no focused Vehicle row within the bound', line)
            return self.act('wait', 'no focused Vehicle row yet')
        self.identity = self.identity or vehicle_identity(line)
        self.rows.append(dict(focus=fields['focus'], text=plain(fields['text'])[:200],
                              dialog=fields['dialog']))
        if self.action_label and row_is(fields, self.action_label):
            self.selected_label = self.action_label
            self.phase = 'selected'
            return self.act('enter', f'exact Vehicle row {self.action_label!r}')
        if not self.action_label:
            self.scrolls += 1
            if self.scrolls > self.max_scrolls:
                self.skip('labels_unpinned',
                          'the Vehicle row labels are not pinned; read-only discovery only, no selection', line)
            return self.act('down', 'read-only discovery of the Vehicle rows')
        self.scrolls += 1
        if self.scrolls > self.max_scrolls:
            self.skip('action_row_not_found',
                      f'no exact {self.action_label!r} row in {self.max_scrolls} Vehicle rows', line)
        return self.act('down', f'scan the Vehicle rows for the exact {self.action_label!r} row')


# ---------------------------------------------------------------- before/after receipts --------------------------------
def capture_document(reader, base=ga.IMAGE_BASE, process=None):
    """A garage-accept-1 document read through READER (the pure reader; no game is started)."""
    return dict(format='garage-accept-1', base=base, process=process,
                garage=ga.read_garage(reader, base), census=ga.read_census(reader, base))


@contextmanager
def win_capture(pid, base=None):
    """A capture document from a running game through garage_accept's read-only Windows reader (capture hosts only).

    BASE None reads at the process's own main-module address (the game is relocated); a capture whose base is unknown
    is refused rather than read at the preferred base."""
    with ga.win_reader(pid) as (reader, process):
        if base is None:
            base = (process or {}).get('base')
        if not base:
            raise ga.Refused('the main module address of the game process is unknown')
        yield capture_document(reader, base, process)


def garage_of(doc):
    return doc.get('garage', doc) if isinstance(doc, dict) else None


def _present(vehicle):
    return bool(vehicle and vehicle.get('read') in ('actor', 'vehicle'))


def _known_garage_truck(vehicle):
    """The known ep3-28h garage truck: a truck actor/body (both the actor and body class are pinned)."""
    return _present(vehicle) and vehicle.get('kindValue') == 2 and vehicle.get('kind') == 'truck'


def _reject(why, **extra):
    out = dict(status='skip', kind='receipt_precondition', why=why)
    out.update(extra)
    return out


def receipt_verdict(before, after, stage):
    """The exact read-only receipt verdict for STORE or RETRIEVE.

    ``status`` is ``pass`` only for the same exact vehicle in the expected slot with the census check held; ``fail``
    for a different vehicle or a failed transition; ``unknown`` when a capture is unreadable; ``skip`` when a
    prerequisite is missing.  A garage already in the stage's post-state (residual state) is always a skip, never a
    pass.  The comparison itself is ``garage_accept.compare_snapshots`` (GUID first, else process-scoped actor id).
    """
    stage = str(stage).lower()
    if stage not in ('store', 'retrieve'):
        raise ValueError('stage is store or retrieve')
    expect = 'stored' if stage == 'store' else 'retrieved'
    gb, af = garage_of(before), garage_of(after)
    if not gb or not gb.get('managerKnown'):
        return dict(status='unknown', kind='manager_unreadable_before', verdict='unknown',
                    why='the parking manager was not readable before the action')
    if not af or not af.get('managerKnown'):
        return dict(status='unknown', kind='manager_unreadable_after', verdict='unknown',
                    why='the parking manager was not readable after the action')
    if stage == 'store':
        if gb.get('storingDeclared') and _present(gb.get('storing')):
            return _reject('the storing slot is already occupied before store: residual garage state is not a pass',
                           verdict='skip', residual=True)
        if not _present(gb.get('lift')):
            return _reject('no exact vehicle on the parking lift before store', verdict='skip')
        if not _known_garage_truck(gb.get('lift')):
            return _reject('the lift does not hold the known ep3-28h garage truck before store', verdict='skip')
    else:
        if not (gb.get('storingDeclared') and _present(gb.get('storing'))):
            return _reject('no declared exact storing vehicle before retrieve', verdict='skip',
                           residual=_present(gb.get('lift')))
        if not _known_garage_truck(gb.get('storing')):
            return _reject('the storing slot does not hold the known ep3-28h garage truck before retrieve',
                           verdict='skip')
        if _present(gb.get('lift')):
            return _reject('the parking lift is already occupied before retrieve: residual/ambiguous state is not '
                           'a pass', verdict='skip', residual=True)
    bl = (before.get('census') or {}).get('actors') if isinstance(before, dict) else None
    al = (after.get('census') or {}).get('actors') if isinstance(after, dict) else None
    if not bl or not al:
        return dict(status='unknown', kind='census_missing', verdict='unknown',
                    why='the bounded vehicle census was empty or unreadable in a capture')
    result = ga.compare_snapshots(before, after, expect=expect)
    status = {'same': 'pass', 'different': 'fail', 'unknown': 'unknown'}.get(result.get('verdict'), 'unknown')
    out = dict(status=status, kind='receipt_' + str(result.get('verdict')), expect=expect,
               comparison=result.get('comparison'), verdict=result.get('verdict'), reason=result.get('reason'),
               identity=result.get('identity'), census_match=result.get('census_match'),
               before=result.get('before'), after=result.get('after'))
    return out


def stage_verdict(stage, receipt, flow):
    """A stage passes only when the exact native menu selection AND the exact receipt both pass."""
    out = dict(stage=stage, receipt=receipt, flow=flow)
    if flow.get('status') != 'pass':
        out.update(status=flow.get('status') or 'skip', kind=flow.get('kind') or 'native_flow_not_pass',
                   why=flow.get('why') or 'the native menu selection did not pass')
        return out
    if receipt.get('status') != 'pass':
        out.update(status=receipt.get('status') or 'unknown', kind=receipt.get('kind') or 'receipt_not_pass',
                   why=receipt.get('why') or receipt.get('reason') or 'the exact receipt did not pass')
        return out
    out.update(status='pass', kind='native_menu_and_receipt',
               why='the exact Vehicle menu action ran and the before/after receipts show the same vehicle moved')
    return out


# ---------------------------------------------------------------- recipe settings ---------------------------------------
def _label(env, name):
    raw = env.get(name, '') or ''
    value = raw.strip()
    if not value:
        return None
    if raw != value or not LABEL_RE.fullmatch(value):
        raise ValueError(f'{name}: one exact label, 1..64 printable characters without a pipe')
    return value


def recipe_settings(env=None):
    """The actions' optional exact labels from the environment (empty: safe discovery/skip) and the fixed recipe."""
    env = os.environ if env is None else env
    settings = dict(
        baseline=BASELINE, copies=COPIES, cold=COLD,
        garage_label=GARAGE_ROW['label'],
        store_label=_label(env, 'GARAGE_NATIVE_STORE_LABEL'),
        store_confirm=_label(env, 'GARAGE_NATIVE_STORE_CONFIRM'),
        retrieve_label=_label(env, 'GARAGE_NATIVE_RETRIEVE_LABEL'),
        retrieve_confirm=_label(env, 'GARAGE_NATIVE_RETRIEVE_CONFIRM'),
        max_menu_scrolls=MAX_MENU_SCROLLS, max_vehicle_scrolls=MAX_VEHICLE_SCROLLS,
    )
    if settings['baseline'] != BASELINE:
        raise ValueError(f'the recipe is fixed to the {BASELINE} checkpoint')
    return settings


def labels_pinned(settings, stage):
    return bool(settings.get(stage + '_label'))


# ---------------------------------------------------------------- live driver (no launch here) -------------------------
def next_ui(live, slot, previous, timeout):
    """The next UI line after a pad script, preferring the first line that changed; else the current line."""
    changed = live.wait_ui(slot, lambda state: bool(state) and state != previous, timeout)
    return changed or live.ui(slot)


def open_terminal(live, slot, evidence=None, tries=TERMINAL_TRIES):
    """Put the porter at the confirmed Lake Knot stance and open the terminal with the known F hold.

    Each try is the kit's sequence (place, optional nudge, two C taps, 2 s F hold).  Raises NativeStop with every
    try's line when TerminalOperation/the device menu does not open."""
    evidence = evidence if evidence is not None else {}
    tries_seen = []
    for index, (spot, nudge) in enumerate(tries):
        live.ds(slot, 'cmd', 'puppet.ride', 'place', *[str(value) for value in spot])
        lines = ['tap C', 'wait 800', 'tap C', 'wait 800']
        if nudge:
            lines += [part for part in nudge.split(';') if part]
        lines += ['key F 2000', 'wait 3500']
        live.pad_done(slot, lines, timeout=60)
        line = live.wait_ui(slot, lambda state: bool(state) and 'TerminalOperation' in state, 12)
        tries_seen.append((line or live.ui(slot))[:500])
        if line:
            menu = live.wait_ui(slot, lambda state: 'TerminalOperation' in state and 'ui_device_menu_view' in state,
                                180)
            if menu:
                evidence.update(terminal_try=index, terminal_ui=menu[:500], terminal=dict(TERMINAL))
                return menu
        live.pad_done(slot, ['tap ESC', 'wait 1500'], timeout=20)
    raise NativeStop('terminal_not_open', 'the confirmed Lake Knot terminal did not open',
                     dict(tries=tries_seen, stance=list(TERMINAL['stance']), terminal=dict(TERMINAL)))


def _driven(live, slot, flow, line, max_steps=120):
    """Drive one flow state machine with pad scripts; return (final verdict, final line)."""
    for _ in range(max_steps):
        verdict = flow.step(line)
        action = verdict['action']
        if action in ('vehicle', 'done'):
            return verdict, line
        if action == 'wait':
            time.sleep(0.5)
            line = live.ui(slot)
            continue
        if action == 'escape':
            pad = ['tap ESC', 'wait 1500']
        elif action == 'enter':
            pad = ['tap ENTER', 'wait 2500']
        elif action == 'down':
            pad = ['tap DOWN 150', 'wait 700']
        elif action == 'up':
            pad = ['tap UP 150', 'wait 700']
        else:
            raise NativeStop('unknown_action', f'no pad script for {action}')
        live.pad_done(slot, pad, timeout=45)
        line = next_ui(live, slot, line, 12)
    raise NativeStop('flow_timeout', f'the native flow did not settle in {max_steps} steps', flow.evidence())


def close_menu(live, slot, line, max_esc=MAX_ESC):
    """ESC back to ordinary play after the action, so the after-receipt is taken with the terminal closed."""
    for _ in range(max_esc):
        fields = ui_fields(line)
        if 'TerminalOperation' not in (line or '') and fields['menu'] in ('', '-', 'none', 'unknown'):
            return line
        live.pad_done(slot, ['tap ESC', 'wait 1500'], timeout=30)
        line = live.ui(slot)
    raise NativeStop('menu_not_closed', f'the terminal did not close in {max_esc} ESC steps', {'line': (line or '')[:1000]})


def garage_brief(doc):
    """A compact garage state for the report: status bits, state byte and the two slots' actor ids."""
    g = garage_of(doc) or {}

    def slot(name):
        v = g.get(name) or {}
        return dict(read=v.get('read'), actorId=v.get('actorId'), kind=v.get('kind')) if _present(v) else None
    census = (doc.get('census') or {}).get('actors') if isinstance(doc, dict) else None
    return dict(manager=bool(g.get('managerKnown')), status=g.get('status'), declared=bool(g.get('storingDeclared')),
                state=g.get('stateByte'), lift=slot('lift'), storing=slot('storing'),
                census=len(census) if isinstance(census, list) else None)


def _wait_receipt(capture, slot, before, stage, timeout=20.0, interval=1.0, timeline=None):
    """Poll the read-only capture until the exact receipt passes, a precondition skips, or the bound expires.

    A failing read is not final: the game's store/retrieve runs over several frames (the lift moves), so a fail is
    only the verdict once the bound has expired. TIMELINE (a list) receives each poll's compact garage state."""
    started = time.monotonic()
    deadline = started + timeout
    last, verdict = None, None
    while True:
        last = capture(slot)
        verdict = receipt_verdict(before, last, stage)
        if timeline is not None:
            timeline.append(dict(t=round(time.monotonic() - started, 1), verdict=verdict['status'],
                                 **garage_brief(last)))
        if verdict['status'] in ('pass', 'skip') or time.monotonic() >= deadline:
            return last, verdict
        time.sleep(interval)


def run_stage(live, slot, stage, capture, settings=None, receipt_timeout=20.0):
    """Run one store or retrieve stage on an already cold ep3-28h copy.

    ``live`` is the kit's live object (``ui``, ``wait_ui``, ``pad_done``, ``ds``); ``capture(slot)`` is a read-only
    ``garage-accept-1`` document producer.  Returns a stage verdict dict; raises ``Refused`` for a non-cold/other
    baseline run and ``NativeStop`` for a pinned step that failed.  With no pinned action label the Vehicle sub-page is
    read-only discovery: the result is ``skipped`` and no row in it was selected."""
    stage = str(stage).lower()
    if stage not in ('store', 'retrieve'):
        raise ValueError('stage is store or retrieve')
    settings = settings or recipe_settings()
    if settings.get('cold') is not True:
        raise Refused('the garage acceptance is cold only: a warm session is not accepted')
    if settings.get('baseline') != BASELINE:
        raise Refused(f'the garage acceptance needs the {BASELINE} checkpoint')
    if getattr(live, 'mode', 'cold') == 'warm':
        raise Refused('the garage acceptance is cold only: the live object is a warm session')
    evidence = dict(stage=stage, baseline=BASELINE, cold=True, slot=slot,
                    action=dict(label=settings.get(stage + '_label'),
                                confirm=settings.get(stage + '_confirm')))
    line = open_terminal(live, slot, evidence)
    menu = GarageMenuFlow(settings.get('garage_label', GARAGE_ROW['label']),
                          settings.get('max_menu_scrolls', MAX_MENU_SCROLLS))
    _, line = _driven(live, slot, menu, line)
    identity = vehicle_identity(line)
    if identity is None:
        raise NativeStop('vehicle_menu_not_open', 'the Vehicle sub-page identity is not on the UI line',
                         dict(menu=menu.evidence(), line=(line or '')[:1000]))
    before = capture(slot)
    flow = VehicleActionFlow(settings.get(stage + '_label'), settings.get(stage + '_confirm'),
                             settings.get('max_vehicle_scrolls', MAX_VEHICLE_SCROLLS))
    try:
        _, line = _driven(live, slot, flow, line)
    except NativeSkip as reason:
        try:
            close_menu(live, slot, live.ui(slot))
        except NativeStop:
            pass   # the skip itself stands; the caller's ending stops the game
        flow_evidence = flow.evidence()
        flow_evidence.update(status='skip', kind=reason.kind, why=str(reason))
        evidence.update(menu=menu.evidence(), vehicle=flow_evidence, native_identity=identity,
                        before=before, status='skip', kind=reason.kind, why=str(reason))
        result = stage_verdict(stage, dict(status='unknown', kind='not_run',
                                           why='the stage skipped before a receipt could be taken'), flow_evidence)
        result['evidence'] = evidence
        return result
    close_menu(live, slot, line)
    timeline = []
    after, receipt = _wait_receipt(capture, slot, before, stage, timeout=receipt_timeout, timeline=timeline)
    flow_evidence = flow.evidence()
    flow_evidence.update(status='pass', kind='exact_native_action',
                         why='the Vehicle sub-page was open and the exact configured row was selected')
    evidence.update(menu=menu.evidence(), vehicle=flow_evidence, native_identity=identity,
                    before=before, after=after, garage_before=garage_brief(before), garage_timeline=timeline)
    result = stage_verdict(stage, receipt, flow_evidence)
    result['evidence'] = evidence
    return result


def store(live, slot=0, capture=None, settings=None, receipt_timeout=20.0):
    """The store stage: the exact garage vehicle moves from the parking lift to the declared storing slot."""
    if capture is None:
        raise Refused('store needs an injected read-only capture callable')
    return run_stage(live, slot, 'store', capture, settings, receipt_timeout)


def retrieve(live, slot=0, capture=None, settings=None, receipt_timeout=20.0):
    """The retrieve stage: the declared storing vehicle moves back to the parking lift."""
    if capture is None:
        raise Refused('retrieve needs an injected read-only capture callable')
    return run_stage(live, slot, 'retrieve', capture, settings, receipt_timeout)


# ---------------------------------------------------------------- self-check and dry -------------------------------------
def receipt_fixtures():
    """Fake-memory before/after documents for the store and retrieve receipts (pure; no Windows)."""
    ok, detail = ga.self_check()
    if not ok:
        raise RuntimeError(f'garage_accept self-check failed: {detail.get("checks")}')
    captured = copy.deepcopy(detail['captured'])
    captured['format'] = 'garage-accept-1'
    captured['process'] = dict(pid=4242, created=20261212)
    truck = copy.deepcopy(captured)
    truck['garage']['storing'] = ga.blank_vehicle('storing')
    truck['garage']['storingDeclared'] = False
    truck['census']['actors'] = [row for row in truck['census']['actors']
                                 if row.get('actorId') == truck['garage']['lift'].get('actorId')]
    stored = copy.deepcopy(truck)
    stored['garage']['storing'] = copy.deepcopy(truck['garage']['lift'])
    stored['garage']['storing']['slot'] = 'storing'
    stored['garage']['storingDeclared'] = True
    stored['garage']['lift'] = ga.blank_vehicle('lift')
    return dict(format='garage-accept-1', lift=truck, stored=stored,
                process=dict(pid=4242, created=20261212))


TERMINAL_UI = ('UI state: menu flags=TerminalOperation+Cutscene page=0:ui_device_menu_view phase=0 layers=1/0 '
               'world=1 item=unknown menu=Delivery focus=itm_delivery_first_menu#0 '
               'text="Take on delivery requests.|Take on Orders|Take on Orders" dialog=none')
GARAGE_UI = ('UI state: menu flags=TerminalOperation+Cutscene page=0:ui_device_menu_view phase=0 layers=1/0 '
             'world=1 item=unknown menu=Delivery focus=itm_delivery_first_menu#7 '
             'text="Take a vehicle out of the garage.|Garage|Garage" dialog=none')
VEHICLE_UI = ('UI state: menu flags=TerminalOperation+Cutscene page=0:ui_device_menu_view phase=0 layers=1/0 '
              'world=1 item=unknown menu=Vehicle focus=lst_item_vehicle#0 '
              'text="Your vehicles.|Truck|Retrieve" dialog=none')
RETRIEVE_DIALOG = ('UI state: menu flags=TerminalOperation+Cutscene page=0:ui_device_menu_view phase=0 layers=1/0 '
                   'world=1 item=unknown menu=Vehicle focus=pnl_garage_retrieve_ok#0 text="Your vehicles.|Truck" '
                   'dialog=pnl_garage_retrieve dialogtext="Retrieve this vehicle?|OK"')


def self_check():
    """Pure checks of the exact-row/dialog guards and the receipt gate; returns (ok, detail)."""
    checks = {}
    # 1. The Garage row is selected only by an exact first-menu node.
    flow = GarageMenuFlow()
    checks['terminal_row_scanned'] = flow.step(TERMINAL_UI)['action'] == 'down'
    enter = flow.step(GARAGE_UI)
    checks['garage_row_entered'] = enter['action'] == 'enter' and enter['phase'] == 'vehicle_wait'
    decoy = ('UI state: menu flags=TerminalOperation page=0:ui_device_menu_view world=1 menu=Delivery '
             'focus=itm_delivery_first_menu#3 text="Drive a vehicle out of the garage.|Recycle|Recycle" dialog=none')
    flow = GarageMenuFlow()
    flow.step(TERMINAL_UI)
    checks['garage_substring_not_selected'] = flow.step(decoy)['action'] == 'down'
    # 2. No pinned label: read-only discovery and a skip, never an ENTER in the Vehicle sub-page.
    discovery = VehicleActionFlow(max_scrolls=1)
    first = discovery.step(VEHICLE_UI)
    checks['unpinned_scrolls'] = first['action'] == 'down'
    try:
        discovery.step(VEHICLE_UI)
        checks['unpinned_skips'] = False
    except NativeSkip as reason:
        checks['unpinned_skips'] = reason.kind == 'labels_unpinned'
    checks['unpinned_never_entered'] = discovery.selected_label is None
    # 3. An exact pinned label selects; a substring does not.
    exact = VehicleActionFlow('Retrieve', max_scrolls=2)
    checks['exact_action_selected'] = exact.step(VEHICLE_UI)['action'] == 'enter'
    substring = VehicleActionFlow('Retrieve vehicles', max_scrolls=2)
    checks['action_substring_not_selected'] = substring.step(VEHICLE_UI)['action'] == 'down'
    # 4. A dialog is entered only with the exact confirm; an unknown one is cancelled.
    pinned = VehicleActionFlow('Retrieve', 'pnl_garage_retrieve', max_scrolls=2)
    pinned.step(VEHICLE_UI)
    checks['exact_dialog_confirmed'] = pinned.step(RETRIEVE_DIALOG)['action'] == 'enter'
    guarded = VehicleActionFlow('Retrieve', 'pnl_other_dialog', max_scrolls=2)
    guarded.step(VEHICLE_UI)
    checks['unknown_dialog_cancelled'] = guarded.step(RETRIEVE_DIALOG)['action'] == 'escape'
    # 5. The receipts: same exact vehicle passes; different/unknown/residual never pass.
    fixtures = receipt_fixtures()
    lift, stored = fixtures['lift'], fixtures['stored']
    store_pass = receipt_verdict(lift, stored, 'store')
    retrieve_pass = receipt_verdict(stored, lift, 'retrieve')
    checks['store_receipt_pass'] = store_pass['status'] == 'pass' and store_pass['comparison'] == 'same'
    checks['retrieve_receipt_pass'] = retrieve_pass['status'] == 'pass' and retrieve_pass['comparison'] == 'same'
    checks['residual_store_skips'] = receipt_verdict(stored, stored, 'store')['status'] == 'skip'
    checks['residual_retrieve_skips'] = receipt_verdict(lift, lift, 'retrieve')['status'] == 'skip'
    other = copy.deepcopy(stored)
    other['garage']['storing']['guid'] = [7] * 16
    checks['different_vehicle_fails'] = receipt_verdict(lift, other, 'store')['status'] == 'fail'
    unknown = copy.deepcopy(stored)
    unknown['garage']['managerKnown'] = False
    checks['unknown_never_passes'] = receipt_verdict(lift, unknown, 'store')['status'] == 'unknown'
    checks['stage_requires_both'] = (stage_verdict('store', store_pass, dict(status='pass'))['status'] == 'pass'
                                     and stage_verdict('store', store_pass, dict(status='skip'))['status'] == 'skip'
                                     and stage_verdict('store', receipt_verdict(stored, stored, 'store'),
                                                       dict(status='pass'))['status'] == 'skip')
    return all(checks.values()), dict(checks=checks)


def plan(exe=None, env=None):
    """The dry plan: the fixed setup, the native identities, the gates and the pure self-checks.  No game is read."""
    settings = recipe_settings(env)
    ok_self, self_detail = self_check()
    try:
        pins = ga.pins_report(ga.mod_checkout(), exe)
        pins_error = None
    except (OSError, ValueError) as error:
        pins, pins_error = None, str(error)
    ok_pins = bool(pins and pins.get('ok'))
    out = dict(
        format='garage-native-1', recipe='native garage store/retrieve (cold, disposable)',
        baseline=BASELINE, copies=COPIES, cold=COLD, stages=['store', 'retrieve'], slots=SLOTS,
        setup=dict(garage_truck=dict(GARAGE_TRUCK), terminal=dict(TERMINAL), terminal_tries=[
            dict(stance=list(spot), nudge=nudge) for spot, nudge in TERMINAL_TRIES],
            garage_row=dict(GARAGE_ROW), vehicle_menu=dict(VEHICLE_MENU)),
        actions=dict(store=dict(label=settings['store_label'], confirm=settings['store_confirm']),
                     retrieve=dict(label=settings['retrieve_label'], confirm=settings['retrieve_confirm']),
                     labels_pinned=dict(store=labels_pinned(settings, 'store'),
                                        retrieve=labels_pinned(settings, 'retrieve'))),
        native_identity=dict(
            terminal=dict(flag='TerminalOperation', page=VEHICLE_MENU['page']),
            garage_row=dict(exact_label=GARAGE_ROW['label'], focus_prefix=GARAGE_ROW['focus_prefix']),
            vehicle_menu=dict(menu=VEHICLE_MENU['menu'], sub_page=VEHICLE_MENU['sub_page']),
            selection='an exact whole shown-text node in the focused row; never a substring or a fixed index',
            dialog='an exact dialog name, focus id or whole dialog-text node may be confirmed; anything else is ESC',
            unpinned='no label configured -> bounded read-only discovery and skipped, never selected'),
        native=dict(store_export=hex(GARAGE_STORE_EXPORT), store_export_called=False,
                    menu=VEHICLE_MENU['menu'], sub_page=VEHICLE_MENU['sub_page']),
        receipts=dict(tool='garage_accept.py', format='garage-accept-1',
                      known_vehicle=dict(kind='truck', actor_id=GARAGE_TRUCK['actor_id'],
                                         vtable_rva=GARAGE_TRUCK['vtable_rva']),
                      store='lift -> declared storing (--expect stored); retrieve: storing -> lift (--expect retrieved)',
                      identity='nonzero GUID first, else the live GameActor id within the same process creation',
                      pass_requires='both captures readable, same exact vehicle and the census match',
                      residual='a garage already in the post-state is skipped, never passed',
                      unknown='unreadable/unavailable is unknown and never a pass'),
        steps=[
            'use a cold disposable ep3-28h copy; refuse a warm session or any other checkpoint',
            'place the porter at the confirmed Lake Knot terminal stance and hold F through the known tries',
            'scan the terminal first page for the exact Garage text node (never a fixed index) and open it',
            'require the Vehicle sub-page identity (menu=Vehicle on the device-menu page) before reading a row',
            'capture the before garage-accept-1 receipt (read-only)',
            'store: select only an exact configured Store label and confirm only an exact configured dialog; '
            'unpinned labels are read-only discovery and a skip',
            'close the terminal, capture the after receipt and require lift -> declared storing for the same truck',
            'retrieve: the same guarded walk with the Retrieve label; require storing -> lift for the same truck',
            'a residual or unknown garage state is a skip or unknown, never a pass',
        ],
        guards=list(GUARDS),
        pins=pins, pins_error=pins_error, self_check=self_detail,
        ok=ok_self and ok_pins,
    )
    return out


# ---------------------------------------------------------------- command line ------------------------------------------
def main(argv=None):
    argv = list(sys.argv[1:] if argv is None else argv)
    if not argv or argv[0] in ('-h', '--help', 'help'):
        print(__doc__)
        return 0
    if argv[0] in ('--dry', 'plan'):
        args = argv[1:]
        exe = None
        if '--exe' in args:
            index = args.index('--exe')
            if index + 1 >= len(args):
                print('garage_native: --exe takes a ds.exe path', file=sys.stderr)
                return 2
            exe = args[index + 1]
            del args[index:index + 2]
        if args:
            print('usage: garage_native.py --dry [--exe DISPOSABLE_COPY/ds.exe]', file=sys.stderr)
            return 2
        try:
            report = plan(exe)
        except (OSError, ValueError) as error:
            print(f'garage_native: {error}', file=sys.stderr)
            return 1
        print(json.dumps(report, indent=1))
        return 0 if report['ok'] else 1
    print(f'garage_native: unknown command {argv[0]!r}; try --dry or --help', file=sys.stderr)
    return 2


if __name__ == '__main__':
    raise SystemExit(main())
