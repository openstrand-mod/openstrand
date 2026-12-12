"""Pure readers and stage plan for the title menu's native New Game flow (titleflow_smoke.py).

The title menu is one page (``ui_title_menu_view``, page 8). A New Game is a sequence of panels inside that page, not
separate pages. The order is static (build 13300582; partner notes and OpenStrand's pinned path in mod/titleflow.h):

    plain title (the menu list) -> "start a new game?" dialog -> difficulty list -> difficulty confirm dialog
        -> text-size list -> the native accept (OnPressAcceptFontSize 0x3279dd0)

``0x327b4a0`` shows the +0xC0 dialog panel; its OK (0x327a370, kind 1 or 3) shows the +0xB0 difficulty panel; the
difficulty accept (0x3279da0) opens confirm kind 2; that confirm's OK shows the +0xB8 text-size panel; the text-size
accept (0x3279dd0) is the New Game start. The DOWN therefore needs five ENTERs in all: the row, the start dialog's OK,
the difficulty accept, the difficulty confirm's OK and the text-size accept. The earlier four-press run did not see the native accept.

This module parses the mod's ``UI state:`` line, including the first-run setup pages after native accept. It sends no
input itself and imports no kit runtime: ``complete_first_run`` takes the caller's ``read`` and ``send`` callbacks, so
the game-free tests exercise the same driver with scripted screens.

First-run setup after the native accept (observed in both copies, build 13300582; see the report's evidence lines):

    Screen Brightness (page 14 ui_sdr_config_menu_view, row 0) -> its Confirm (same page, panel 1)
        -> birthday month (page 11 ui_birthday_menu_view, row 3, "1|1") -> birthday day (row 3, "1|1")
        -> "Is this your birthday?" (panel 2) -> DOOMS text (panel 3)
        -> loading/busy -> the opening cutscene (``UI state: cutscene flags=Cutscene+Movie ... world=1``)

DOWN leaves the brightness row for its Confirm; ENTER leaves every later pinned page. The page after the DOOMS
panel is the game's opening cinematic, not a gameplay UI: both same-tag logs stay in ``cutscene`` for the rest of the
run, so "the world is reached" is a positive read of either a gameplay state without Setup/SystemPause or that
cutscene state. Anything else is an unpinned screen and sends no further input.

The first page after the native New Game accept can be drawn before the game takes pad input: a live run of the
native accept (not the lab direct call) showed the identical pinned brightness line and the first DOWN was dropped
(no UI change for the whole step). The driver therefore re-sends the pinned key while the page is still observed as
exactly the same pinned page (``FIRST_RUN_RESENDS`` bounded sends, ``FIRST_RUN_RESEND_SECONDS`` apart, all inside
``step_seconds``), instead of calling the page stuck after one lost input. It never resends after a page change or an
unpinned screen, and a page that never answers still ends in the documented ``first_run_page_stuck`` skip.
"""
from __future__ import annotations

import re
from dataclasses import dataclass
from typing import Optional

# The title page: EDSUIMenuPageId 8 / the page resource's own name (live: page=8:ui_title_menu_view).
TITLE_PAGE_ID = 8
COMMON_DIALOGUE_PAGE_ID = 6

# Words of a dialog's buttons. The game's common dialog focuses the LAST button when it opens (docs/reference/features/
# group-orders.md), so a Cancel/No focus is moved toward the first (affirmative) button before ENTER. 'continue' is not
# an OK word: the title's first row is Continue.
OK_WORDS = frozenset({'ok', 'okay', 'yes', 'confirm', 'agree', 'accept', 'proceed'})
CANCEL_WORDS = frozenset({'cancel', 'no', 'back', 'decline', 'later', 'abort', 'quit', 'close', 'return', 'exit'})
DIFFICULTY_WORDS = frozenset({'difficulty', 'easy', 'normal', 'hard'})
FONT_WORDS = frozenset({'font', 'fontsize', 'size', 'large'})
# The native New Game difficulty list, in list order (build 13300582; the same values settingmatch_ui uses).
DIFFICULTY_LABELS = {
    0: 'Very Easy',
    1: 'Easy',
    2: 'Normal',
    3: 'Hard',
    4: 'Very Hard',
}
DIFFICULTY_BY_LABEL = {label.casefold(): value for value, label in DIFFICULTY_LABELS.items()}

_PAGE = re.compile(r'page=([^ :]+):([^ ]+)')
_FOCUS = re.compile(r' focus=([^ ]+)(?: text="([^"]*)")?')
_DIALOG = re.compile(r' dialog=([^ ]+)(?: dialogtext="([^"]*)")?')
_KIND = re.compile(r'^UI state:\s*([a-z]+)')
_FLAGS = re.compile(r' flags=([^ ]+)')
_NEXT = re.compile(r' next=([^ ]+)')


def _words(text: str) -> set[str]:
    return set(re.findall(r'[a-z0-9]+', (text or '').lower()))


@dataclass(frozen=True)
class Ui:
    """The fields of one ``UI state:`` line that the staged New Game flow judges. Missing/unknown stays empty/-1."""
    raw: str
    kind: str = 'unknown'
    flags: frozenset = frozenset()
    next_flags: frozenset = frozenset()
    page_id: Optional[int] = None
    page_name: str = ''
    world: bool = False
    focus_name: str = ''
    focus_index: Optional[int] = None
    focus_text: str = ''
    dialog_name: str = ''
    dialog_text: str = ''

    @property
    def title_page(self) -> bool:
        return (self.page_id == TITLE_PAGE_ID or 'titlemenu' in self.page_name.lower()
                or 'ui_title' in self.page_name.lower())

    @property
    def focus_known(self) -> bool:
        return bool(self.focus_name) and self.focus_name not in ('none', 'unknown')

    @property
    def dialog_open(self) -> bool:
        return bool(self.dialog_name) and self.dialog_name not in ('none', 'unknown')

    @property
    def words(self) -> set[str]:
        return _words(self.focus_name + ' ' + self.focus_text + ' ' + self.dialog_text)

    @property
    def focus_id(self) -> tuple:
        """An identity for change detection: any visible move of the title page changes it."""
        return (self.page_id, self.page_name, self.focus_name, self.focus_index, self.focus_text,
                self.dialog_name, self.dialog_text, self.world)


def focus_id(ui: Optional[Ui]) -> Optional[tuple]:
    """The change-detection identity of a parsed line (None for an unparsed line)."""
    return ui.focus_id if ui is not None else None


@dataclass(frozen=True)
class FirstRunAction:
    """One pinned first-run screen and the single key that leaves it.

    The exact identity is the page id/name and the focused element's name and list index (and the focused text,
    either exact or as a prefix where the live line truncates it). Flags Setup+SystemPause are required by
    ``first_run_page`` for every page, so a normal options page with the same id is not accepted.
    """
    page: str
    key: str
    page_id: int
    page_name: str
    focus_name: str
    focus_index: int
    text: str
    prefix: bool = False


FIRST_RUN_ACTIONS = (
    FirstRunAction('brightness', 'DOWN', 14, 'ui_sdr_config_menu_view', 'lst_item_sdr_config_sdr', 0,
                   'Screen Brightness|Screen Brightness|', prefix=True),
    FirstRunAction('brightness_confirm', 'ENTER', 14, 'ui_sdr_config_menu_view', 'pnl_config_menu_decide_panel', 1,
                   'Confirm'),
    FirstRunAction('birthday_month', 'ENTER', 11, 'ui_birthday_menu_view', 'itm_birthday_list_month', 3, '1|1'),
    FirstRunAction('birthday_day', 'ENTER', 11, 'ui_birthday_menu_view', 'itm_birthday_list_date', 3, '1|1'),
    FirstRunAction('birthday_confirm', 'ENTER', 11, 'ui_birthday_menu_view', 'pnl_birthday_menu_confirmation', 2,
                   'Is this your birthday?'),
    FirstRunAction('birthday_decided', 'ENTER', 11, 'ui_birthday_menu_view', 'pnl_birthday_menu_decided', 3,
                   'Higher levels of DOOMS abilities ', prefix=True),
)
FIRST_RUN_PLAN = {action.page: action for action in FIRST_RUN_ACTIONS}
FIRST_RUN_SETUP_FLAGS = frozenset({'Setup', 'SystemPause'})
FIRST_RUN_MAX_STEPS = 12
# A pinned page that does not change after its key is re-sent this many times (bounded, inside step_seconds), one
# first_run_resend_seconds apart: the first page after the native pad accept can drop the first press.
FIRST_RUN_RESENDS = 3
FIRST_RUN_RESEND_SECONDS = 3.0


@dataclass(frozen=True)
class FirstRunResult:
    """The outcome of one bounded first-run walk. ``reached`` names the positive world read: gameplay or cutscene."""
    done: bool
    reached: str = ''
    steps: tuple = ()
    skip_kind: str = ''
    why: str = ''
    last_ui: str = ''


def first_run_page(state: str, plan: Optional[dict] = None) -> str:
    """The pinned first-run setup page this UI line is, else ''.

    Every page requires a ``paused`` line in the world with no open dialog and both Setup and SystemPause flags.
    Anything else is unpinned and must not receive input.
    """
    ui = parse_ui(state)
    if ui is None or not ui.world or ui.kind != 'paused' or ui.dialog_name != 'none':
        return ''
    if not FIRST_RUN_SETUP_FLAGS <= set(ui.flags):
        return ''
    for action in (plan or FIRST_RUN_PLAN).values():
        if (ui.page_id, ui.page_name, ui.focus_name, ui.focus_index) != (
                action.page_id, action.page_name, action.focus_name, action.focus_index):
            continue
        if action.prefix:
            if ui.focus_text.startswith(action.text):
                return action.page
        elif ui.focus_text == action.text:
            return action.page
    return ''


def first_run_transient(state: str) -> bool:
    """A loading/transition line between two first-run pages (never an input target)."""
    ui = parse_ui(state)
    if ui is None:
        return False
    if ui.kind in ('loading', 'busy', 'frontend'):
        return True
    if ui.page_id == 7 or 'loading_screen' in ui.page_name:
        return True
    # The setup page is drawn before its list receives focus (live: page=14 layer 0/0 focus=none); no input is
    # sent on that frame, so it is a transition too.
    if 'Setup' in ui.flags and not ui.focus_known:
        return True
    return bool(({'Loading'} & set(ui.flags)) or ({'Loading'} & set(ui.next_flags)))


def first_run_reached(state: str) -> str:
    """The positive post-setup world read: 'gameplay' or the opening 'cutscene', else ''.

    Gameplay must be world=1 with neither Setup nor SystemPause. The opening cinematic is a real world state the
    game reports as ``cutscene flags=Cutscene[+Movie] ... world=1`` with no gameplay UI; it is accepted as the exit
    of first-run setup, and the result names it so a caller can report which one it observed.
    """
    ui = parse_ui(state)
    if ui is None or not ui.world:
        return ''
    if ui.kind == 'gameplay' and not (FIRST_RUN_SETUP_FLAGS & set(ui.flags)):
        return 'gameplay'
    if ui.kind == 'cutscene' and 'Cutscene' in ui.flags:
        return 'cutscene'
    return ''


def complete_first_run(state: str, read, send, *, step_seconds: float = 25.0, settle_seconds: float = 120.0,
                       max_steps: int = FIRST_RUN_MAX_STEPS, plan: Optional[dict] = None,
                       resends: int = FIRST_RUN_RESENDS,
                       resend_seconds: float = FIRST_RUN_RESEND_SECONDS) -> FirstRunResult:
    """Drive the observed first-run setup after the native New Game accept, one key per observed page.

    ``read(predicate, timeout)`` returns the first UI line the predicate accepts (``None`` on timeout);
    ``send(key)`` sends one pad input and returns a non-empty success string (``''``/``None`` on failure). The loop:

    * reads the exact page identity before every press (``first_run_page``); an unknown/pinned-differently screen
      stops with ``first_run_page_unpinned`` and sends nothing more;
    * sends the one key pinned for that page, then requires the page identity to change;
    * when nothing changed, re-reads the current screen; if it is still exactly the same pinned page the press was
      not taken (the game can still be taking the page into its input loop), so the same key is re-sent up to
      ``resends`` times, ``resend_seconds`` apart and all inside ``step_seconds``. A screen that answers none of
      them stops with ``first_run_page_stuck``;
    * waits through loading/busy/transition lines (bounded by ``settle_seconds``) and stops in a positive
      ``first_run_reached`` state, named gameplay or cutscene;
    * is bounded by ``max_steps`` observed inputs.

    Mutating ``plan`` exercises the fail-closed paths in the game-free tests.
    """
    steps = []
    current = state or ''
    for _ in range(max_steps):
        reached = first_run_reached(current)
        if reached:
            return FirstRunResult(True, reached, tuple(steps), last_ui=current)
        if first_run_transient(current):
            nxt = read(lambda line: not first_run_transient(line), settle_seconds)
            if not nxt:
                return FirstRunResult(False, '', tuple(steps), 'first_run_transient_timeout',
                                      f'the first-run screen stayed in a loading/transition state for '
                                      f'{settle_seconds} s', current)
            current = nxt
            continue
        page = first_run_page(current, plan)
        if not page:
            return FirstRunResult(False, '', tuple(steps), 'first_run_page_unpinned',
                                  f'the observed screen is not a pinned first-run page: {current[:300]!r}', current)
        action = (plan or FIRST_RUN_PLAN)[page]
        budget, attempts, nxt, sent = step_seconds, 0, None, ''
        while True:
            attempts += 1
            sent = send(action.key)
            if not sent:
                steps.append(dict(stage=page, key=action.key, before=current, after='', pad='',
                                  result='pad_failed', attempts=attempts))
                return FirstRunResult(False, '', tuple(steps), 'first_run_pad_failed',
                                      f'the pad script for {page} ({action.key}) did not finish', current)
            wait_for = budget if attempts > resends else min(resend_seconds, budget)
            wait_for = max(0.0, wait_for)
            nxt = read(lambda line, page=page: first_run_page(line, plan) != page, wait_for)
            budget -= wait_for
            if nxt:
                break
            if attempts > resends or budget <= 0:
                break
            # The page did not change: only re-send when a fresh read still shows exactly this pinned page (a press
            # the game did not take). A changed/transition/unreadable screen is handled by the loop above/below.
            probe = read(lambda line: True, 0.5)
            if not probe:
                break
            if first_run_page(probe, plan) != page:
                nxt = probe
                break
        if not nxt:
            steps.append(dict(stage=page, key=action.key, before=current, after='', pad=sent,
                              result='stuck', attempts=attempts))
            return FirstRunResult(False, '', tuple(steps), 'first_run_page_stuck',
                                  f'{page} did not change within {step_seconds} s after {action.key} '
                                  f'({attempts} sends)', current)
        step = dict(stage=page, key=action.key, before=current, after=nxt, pad=sent)
        if attempts > 1:
            step['attempts'] = attempts
        steps.append(step)
        current = nxt
    return FirstRunResult(False, '', tuple(steps), 'first_run_budget',
                          f'the first-run setup did not finish within {max_steps} observed inputs', current)


def parse_ui(state: str) -> Optional[Ui]:
    """Parse a ``UI state:`` line; None when STATE is empty or not a UI line."""
    if not state or not state.startswith('UI state:'):
        return None
    m = _KIND.search(state)
    kind = m.group(1) if m else 'unknown'
    page_id = None
    page_name = ''
    p = _PAGE.search(state)
    if p:
        try:
            page_id = int(p.group(1))
        except ValueError:
            page_id = None
        page_name = p.group(2)
    focus_name, focus_index, focus_text = '', None, ''
    f = _FOCUS.search(state)
    if f:
        token = f.group(1)
        focus_text = f.group(2) or ''
        if '#' in token:
            focus_name, _, idx = token.partition('#')
            if idx.isdigit():
                focus_index = int(idx)
        else:
            focus_name = token
    dialog_name, dialog_text = '', ''
    d = _DIALOG.search(state)
    if d:
        dialog_name = d.group(1)
        dialog_text = d.group(2) or ''

    def flag_set(pattern):
        found = pattern.search(state)
        if not found or found.group(1) in ('-', 'unknown', '0'):
            return frozenset()
        return frozenset(part for part in found.group(1).split('+') if part)

    return Ui(raw=state, kind=kind, flags=flag_set(_FLAGS), next_flags=flag_set(_NEXT),
              page_id=page_id, page_name=page_name, world=' world=1' in state,
              focus_name=focus_name, focus_index=focus_index, focus_text=focus_text,
              dialog_name=dialog_name, dialog_text=dialog_text)


def button_kind(ui: Optional[Ui]) -> str:
    """What the focused tag of a dialog says: 'ok', 'cancel', 'ambiguous' (both) or 'unknown'.

    Only the focused tag's own name and text count; the dialog's message and the other buttons do not, or every dialog
    would read as ambiguous.
    """
    if ui is None:
        return 'unknown'
    words = _words(ui.focus_name + ' ' + ui.focus_text)
    ok = bool(words & OK_WORDS)
    cancel = bool(words & CANCEL_WORDS)
    if ok and cancel:
        return 'ambiguous'
    if ok:
        return 'ok'
    if cancel:
        return 'cancel'
    return 'unknown'


def _question(ui: Ui) -> bool:
    text = (ui.focus_text + ' ' + ui.dialog_text).lower()
    return '?' in text and bool(_words(text) & {'new', 'game', 'start', 'overwrite', 'sure', 'confirm'})


def stage_of(state: str) -> str:
    """The flow stage this UI line is in, using only what the reader shows.

    Kinds: unknown, loading, world, dialog, difficulty, fontsize, title. A title page with no positive panel/button
    evidence is 'title'; the caller distinguishes the plain menu rows by focus/text.
    """
    ui = parse_ui(state)
    if ui is None:
        return 'unknown'
    if ui.world:
        return 'world'
    if ui.kind in ('loading', 'busy') or 'flags=Loading' in ui.raw or 'next=Loading' in ui.raw:
        return 'loading'
    if not ui.title_page:
        if ui.page_id == COMMON_DIALOGUE_PAGE_ID or 'commondialogue' in ui.page_name.lower():
            return 'dialog'
        return 'unknown'
    if ui.dialog_open:
        return 'dialog'
    words = ui.words
    if words & FONT_WORDS:
        return 'fontsize'
    if words & DIFFICULTY_WORDS:
        return 'difficulty'
    if _question(ui) or button_kind(ui) != 'unknown':
        return 'dialog'
    return 'title'


def _segments(text: str) -> tuple[str, ...]:
    """The game's pipe-separated focused text, each segment normalized for exact label matching."""
    return tuple(part for part in (' '.join((raw or '').strip().casefold().split())
                                   for raw in (text or '').split('|')) if part)


def difficulty_option(ui: Optional[Ui]) -> Optional[int]:
    """The exact difficulty level the focused row of the title's difficulty list names, else None.

    The row must be on the title page, not in a dialog, and be the difficulty panel (``stage_of``), not the later
    text-size panel whose rows also say ``Normal``. Only an exact focused-text segment counts: ``Very Hard`` never
    matches ``Hard``, and a generic/empty/item row fails instead of being guessed by index or order.
    """
    if ui is None or not ui.title_page or ui.dialog_open or not ui.focus_known:
        return None
    if stage_of(ui.raw) != 'difficulty':
        return None
    if _words(ui.focus_name) & FONT_WORDS:
        return None
    found = {DIFFICULTY_BY_LABEL[segment] for segment in _segments(ui.focus_text)
             if segment in DIFFICULTY_BY_LABEL}
    return next(iter(found)) if len(found) == 1 else None


DIFFICULTY_AXIS_KEYS = {
    'vertical': {'UP': 'UP', 'DOWN': 'DOWN'},
    'horizontal': {'UP': 'LEFT', 'DOWN': 'RIGHT'},
}


def difficulty_moves(current: Optional[int], target: Optional[int], axis: str = 'vertical') -> list[str]:
    """The bounded arrow-key steps that walk the static list from CURRENT to TARGET on AXIS.

    AXIS is ``vertical`` (UP/DOWN, the ordered list) or ``horizontal`` (LEFT/RIGHT); either way the difficulty order
    is the static one and an unknown current/target yields no step. Nothing is guessed about the game's layout here.
    """
    if current is None or target is None or current == target or not (0 <= current <= 4 and 0 <= target <= 4):
        return []
    key = 'DOWN' if target > current else 'UP'
    key = DIFFICULTY_AXIS_KEYS.get(axis, DIFFICULTY_AXIS_KEYS['vertical'])[key]
    return [key] * abs(target - current)


def difficulty_move(current: Optional[int], target: Optional[int], axis: str = 'vertical') -> Optional[str]:
    """The next arrow key of ``difficulty_moves`` (None when CURRENT already is TARGET or is unknown)."""
    moves = difficulty_moves(current, target, axis)
    return moves[0] if moves else None


def title_continue(ui: Optional[Ui]) -> bool:
    """The plain title with Continue (the first row) focused. Live: focus=itm_continue#0 text="Continue|Continue"."""
    if ui is None or not ui.title_page or ui.dialog_open or stage_of(ui.raw) != 'title':
        return False
    if 'continue' in ui.words:
        return True
    return ui.focus_index == 0 and bool(ui.focus_text)


def title_row(ui: Optional[Ui], row: int) -> bool:
    """The plain title with the requested row focused (row 0 Continue, row 1 New Game, row 2 Load Game)."""
    if ui is None or not ui.title_page or ui.dialog_open or stage_of(ui.raw) != 'title':
        return False
    if 'new' in ui.words and ('game' in ui.words or 'newgame' in ui.words):
        return True
    return ui.focus_index == row and bool(ui.focus_text)


def stage_plan(row: int = 1) -> list[dict]:
    """The ordered, evidence-gated inputs of the native New Game. One input per stage; the flow reads the screen after
    each and stops before the next input when the observation is not one of the expected stages."""
    return [
        {'stage': 'title_continue', 'input': 'none',
         'expect': 'page 8 TitleMenu, Continue (first row) focused, no dialog'},
        {'stage': 'title_row', 'input': f'tap DOWN x{row}',
         'expect': 'the plain title with the selected row focused (row 1 is New Game: Title_Continue/Title_NewGame/Title_LoadGame)'},
        {'stage': 'dialog', 'input': 'tap ENTER',
         'expect': 'the "start a new game?" dialog panel (the OK branch shows the difficulty panel)'},
        {'stage': 'dialog_ok', 'input': 'tap ENTER (move off Cancel first when that is focused)',
         'expect': 'the difficulty list (the dialog closed, a list row focused)'},
        {'stage': 'difficulty', 'input': 'tap ENTER',
         'expect': 'the difficulty confirm dialog (the difficulty accept opens confirm kind 2)'},
        {'stage': 'confirm_ok', 'input': 'tap ENTER (move off Cancel first when that is focused)',
         'expect': 'the text-size list (the confirm OK shows the +0xB8 panel)'},
        {'stage': 'text_size', 'input': 'tap ENTER',
         'expect': 'the native accept: ng_accept=1 ng_start_type=1 and then ng_world=1'},
    ]
