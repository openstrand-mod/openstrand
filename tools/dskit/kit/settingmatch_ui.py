"""Pure UI-state parser, positive label matchers and stage plan for B10 difficulty staging (settingmatch_smoke.py).

This module only inspects the mod's read-only ``UI state:`` lines (mod/ui.h). It sends no input, writes no memory, and
imports no kit runtime, so game-free tests can exercise every label, dialog and fail-closed rule directly.

In-game difficulty change route (build 13300582):
  cuff (default): gameplay -> Cuff Links (TAB held, HandcuffDevice / page 0 DeviceMenu) -> left column (A, menu=Top)
      -> positively identified ``System`` -> menu=System -> positively identified ``Options`` -> menu=Config
      -> positively identified ``Game Settings`` (if present as a category) -> positively identified ``Game Difficulty``
      -> change to target difficulty (inline LEFT/RIGHT or ENTER sub-list) -> confirm any safe difficulty dialog
      -> ESC out / wait out reload -> gameplay world=1
  pause (opt-in): gameplay -> PauseMenu (ESC, page 3) -> ``System`` -> ``Options`` -> ``Game Settings``
      -> ``Game Difficulty`` -> change -> exit -> gameplay world=1

Every menu selection requires an exact normalized segment match on the focused element's ``text="..."`` (never a blind
row count, never a substring that could confuse ``Very Hard`` with ``Hard`` or ``System`` with ``Save``/``Quit``), and
every dialog confirmation requires both a safe dialog intent and a positively identified OK button.
"""
from __future__ import annotations

import re
from dataclasses import dataclass
from typing import Optional

DEVICE_PAGE_ID = 0
PAUSE_PAGE_ID = 3
COMMON_DIALOGUE_PAGE_ID = 6
LOADING_PAGE_ID = 7
TITLE_PAGE_ID = 8

DIFFICULTY_LABELS = {
    0: 'Very Easy',
    1: 'Easy',
    2: 'Normal',
    3: 'Hard',
    4: 'Very Hard',
}
DIFFICULTY_BY_LABEL = {label.casefold(): value for value, label in DIFFICULTY_LABELS.items()}

# Destructive or unrelated menu rows that staging must never activate.
FORBIDDEN_LABELS = frozenset({
    'save', 'load', 'load game', 'new game', 'quit', 'quit game', 'exit', 'exit game',
    'return to title screen', 'return to title', 'log in', 'log out', 'delete',
    'reset to default', 'reset to defaults', 'restore defaults', 'default settings',
    'discard', 'discard changes',
})
FORBIDDEN_FOCUS_TOKENS = frozenset({'save', 'load', 'quit', 'title', 'reset', 'delete', 'discard'})

OK_WORDS = frozenset({'ok', 'okay', 'yes', 'confirm', 'agree', 'accept', 'apply', 'proceed'})
CANCEL_WORDS = frozenset({'cancel', 'no', 'back', 'decline', 'later', 'abort', 'quit', 'close', 'return', 'exit', 'discard'})

REFUSAL_PHRASES = (
    'cannot change', 'unable to change', 'cannot be changed', 'not available',
    'unavailable', 'unable to', 'cannot adjust', 'locked',
)
DESTRUCTIVE_PHRASES = (
    'return to title', 'return to the title', 'quit the', 'quit game', 'exit the game',
    'discard', 'without saving', 'overwrite', 'delete', 'reset to default', 'restore default',
)
CONFIRM_DIFFICULTY_PHRASES = (
    'difficulty', 'apply', 'save changes', 'save settings', 'confirm', 'change', 'reload', 'restart',
)

_KIND = re.compile(r'^UI state:\s*([a-z]+)')
_FLAGS = re.compile(r' flags=([^ ]+)')
_NEXT = re.compile(r' next=([^ ]+)')
_PAGE = re.compile(r' page=([^ :]+):([^ ]+)')
_MENU = re.compile(r' menu=([^ ]+)')
_FOCUS = re.compile(r' focus=([^ ]+)(?: text="([^"]*)")?')
_DIALOG = re.compile(r' dialog=([^ ]+)(?: dialogtext="([^"]*)")?')


def _norm(text: str) -> str:
    return ' '.join((text or '').strip().casefold().split())


def _words(text: str) -> set[str]:
    return set(re.findall(r'[a-z0-9]+', (text or '').casefold()))


def _flag_set(raw: str) -> frozenset[str]:
    if not raw or raw in ('-', 'unknown', '0'):
        return frozenset()
    return frozenset(part for part in raw.split('+') if part)


def default_target(current: int, peer: Optional[int] = None) -> int:
    """Pick an adjacent valid difficulty (0..4) different from CURRENT (and PEER when given)."""
    candidates = [current + 1, current - 1, 3, 1, 4, 0, 2]
    for candidate in candidates:
        if 0 <= candidate <= 4 and candidate != current and (peer is None or candidate != peer):
            return candidate
    raise ValueError(f'no valid target difficulty different from {current} (peer {peer})')


@dataclass(frozen=True)
class Ui:
    """Parsed fields of one ``UI state:`` line relevant to guarded difficulty staging."""
    raw: str
    kind: str = 'unknown'
    flags: frozenset[str] = frozenset()
    next_flags: frozenset[str] = frozenset()
    page_id: Optional[int] = None
    page_name: str = ''
    world: bool = False
    menu: str = ''
    focus_name: str = ''
    focus_index: Optional[int] = None
    focus_text: str = ''
    dialog_name: str = ''
    dialog_text: str = ''

    @property
    def focus_known(self) -> bool:
        return bool(self.focus_name) and self.focus_name not in ('none', 'unknown')

    @property
    def dialog_open(self) -> bool:
        return ((bool(self.dialog_name) and self.dialog_name not in ('none', 'unknown'))
                or self.page_id == COMMON_DIALOGUE_PAGE_ID
                or 'commondialogue' in self.page_name.casefold())

    @property
    def loading(self) -> bool:
        all_flags = self.flags | self.next_flags
        return (self.kind in ('loading', 'busy')
                or bool(all_flags & {'Loading', 'AreaChanging', 'FastTravel', 'WaitCloseLoadingScreen'})
                or self.page_id == LOADING_PAGE_ID
                or 'loading_screen' in self.page_name.casefold())

    @property
    def on_title(self) -> bool:
        name = self.page_name.casefold()
        return self.page_id == TITLE_PAGE_ID or 'title_menu' in name or 'titlemenu' in name

    @property
    def device_menu(self) -> bool:
        name = self.page_name.casefold()
        return (self.page_id == DEVICE_PAGE_ID or 'device_menu' in name or 'devicemenu' in name
                or 'HandcuffDevice' in self.flags)

    @property
    def pause_menu(self) -> bool:
        name = self.page_name.casefold()
        return (self.page_id == PAUSE_PAGE_ID or 'in_game_pause' in name or 'ingamepause' in name
                or 'PauseMenu' in self.flags)

    @property
    def in_settings_shell(self) -> bool:
        return (self.device_menu or self.pause_menu) and not self.on_title and not self.loading

    @property
    def in_gameplay(self) -> bool:
        return (self.kind == 'gameplay' and self.world and not self.dialog_open
                and not self.loading and not self.on_title)

    @property
    def focus_segments(self) -> tuple[str, ...]:
        parts = []
        for raw_part in (self.focus_text or '').split('|'):
            cleaned = _norm(raw_part)
            if cleaned:
                parts.append(cleaned)
        return tuple(parts)

    @property
    def focus_key(self) -> tuple:
        """Stable identity of the highlighted row inside one menu list (for wrap/repeat detection)."""
        return (self.page_id, self.menu, self.focus_name, self.focus_index, self.focus_text)

    @property
    def identity(self) -> tuple:
        """Full UI identity for change detection after a single pad input."""
        return (self.kind, self.page_id, self.page_name, self.menu, self.focus_name,
                self.focus_index, self.focus_text, self.dialog_name, self.dialog_text, self.world)


def parse_ui(state: str) -> Optional[Ui]:
    """Parse one ``UI state:`` line; None when STATE is empty or not a UI state line."""
    if not state or not state.startswith('UI state:'):
        return None
    m_kind = _KIND.search(state)
    kind = m_kind.group(1) if m_kind else 'unknown'
    m_flags = _FLAGS.search(state)
    flags = _flag_set(m_flags.group(1)) if m_flags else frozenset()
    m_next = _NEXT.search(state)
    next_flags = _flag_set(m_next.group(1)) if m_next else frozenset()
    page_id, page_name = None, ''
    m_page = _PAGE.search(state)
    if m_page:
        try:
            page_id = int(m_page.group(1))
        except ValueError:
            page_id = None
        page_name = m_page.group(2)
    m_menu = _MENU.search(state)
    menu = m_menu.group(1) if m_menu else ''
    focus_name, focus_index, focus_text = '', None, ''
    m_focus = _FOCUS.search(state)
    if m_focus:
        token = m_focus.group(1)
        focus_text = m_focus.group(2) or ''
        if '#' in token:
            focus_name, _, idx = token.partition('#')
            if idx.isdigit():
                focus_index = int(idx)
        else:
            focus_name = token
    dialog_name, dialog_text = '', ''
    m_dialog = _DIALOG.search(state)
    if m_dialog:
        dialog_name = m_dialog.group(1)
        dialog_text = m_dialog.group(2) or ''
    return Ui(raw=state, kind=kind, flags=flags, next_flags=next_flags, page_id=page_id,
              page_name=page_name, world=' world=1' in state, menu=menu, focus_name=focus_name,
              focus_index=focus_index, focus_text=focus_text, dialog_name=dialog_name,
              dialog_text=dialog_text)


def is_forbidden(ui: Optional[Ui]) -> bool:
    """True when the focused row looks like Save/Load/Quit/Return-to-Title/Reset (never activate)."""
    if ui is None:
        return True
    if any(seg in FORBIDDEN_LABELS for seg in ui.focus_segments):
        return True
    name_tokens = set(re.findall(r'[a-z]+', (ui.focus_name or '').casefold()))
    return bool(name_tokens & FORBIDDEN_FOCUS_TOKENS)


def is_system_row(ui: Optional[Ui]) -> bool:
    """Positively identified ``System`` entry in Cuff Links Top or PauseMenu (not inside System/Config)."""
    if ui is None or not ui.in_settings_shell or ui.dialog_open or not ui.focus_known or is_forbidden(ui):
        return False
    if ui.menu in ('System', 'Config'):
        return False
    return 'system' in ui.focus_segments


def is_options_row(ui: Optional[Ui]) -> bool:
    """Positively identified ``Options`` entry inside the System menu (or PauseMenu)."""
    if ui is None or not ui.in_settings_shell or ui.dialog_open or not ui.focus_known or is_forbidden(ui):
        return False
    if ui.device_menu and ui.menu not in ('System', '-', 'unknown', ''):
        return False
    return 'options' in ui.focus_segments


def is_game_settings_row(ui: Optional[Ui]) -> bool:
    """Positively identified ``Game Settings`` entry inside Options (menu=Config or PauseMenu)."""
    if ui is None or not ui.in_settings_shell or ui.dialog_open or not ui.focus_known or is_forbidden(ui):
        return False
    if ui.device_menu and ui.menu in ('Top', 'System'):
        return False
    return 'game settings' in ui.focus_segments


def is_difficulty_row(ui: Optional[Ui]) -> bool:
    """Positively identified ``Game Difficulty`` (or ``Difficulty``) setting row inside Options/Game Settings."""
    if ui is None or not ui.in_settings_shell or ui.dialog_open or not ui.focus_known or is_forbidden(ui):
        return False
    if ui.device_menu and ui.menu in ('Top', 'System'):
        return False
    for seg in ui.focus_segments:
        head = seg.split(':', 1)[0].strip()
        if head in ('game difficulty', 'difficulty'):
            return True
    return False


def displayed_difficulty(ui: Optional[Ui]) -> Optional[int]:
    """The unique difficulty level (0..4) positively named by an exact segment in UI's focus text, else None.

    Uses exact normalized segment matching so ``Very Hard`` never matches ``Hard`` and descriptive sentences never
    match a difficulty name. Returns None if zero or multiple distinct difficulty labels are present.
    """
    if ui is None or not ui.focus_segments:
        return None
    found = set()
    for seg in ui.focus_segments:
        if seg in DIFFICULTY_BY_LABEL:
            found.add(DIFFICULTY_BY_LABEL[seg])
            continue
        if ':' in seg:
            _, _, tail = seg.partition(':')
            tail_norm = _norm(tail)
            if tail_norm in DIFFICULTY_BY_LABEL:
                found.add(DIFFICULTY_BY_LABEL[tail_norm])
    return next(iter(found)) if len(found) == 1 else None


def is_difficulty_choice_row(ui: Optional[Ui], target: Optional[int] = None) -> bool:
    """A standalone difficulty option row in a difficulty sub-selector (e.g. ``Hard`` without ``Game Difficulty``)."""
    if ui is None or not ui.in_settings_shell or ui.dialog_open or not ui.focus_known or is_forbidden(ui):
        return False
    if ui.device_menu and ui.menu in ('Top', 'System'):
        return False
    if is_difficulty_row(ui):
        return False
    value = displayed_difficulty(ui)
    if value is None:
        return False
    return target is None or value == target


_MESSAGE_NAME_WORDS = frozenset({'message', 'prompt', 'label', 'text', 'description', 'body'})


def dialog_button_kind(ui: Optional[Ui]) -> str:
    """Classify the focused button of an open dialog: 'ok', 'cancel', 'ambiguous' or 'unknown'.

    Only a positively identified button counts: the focused element's own name may name the action, or its text may be a
    short button label. A message/prompt focus is never treated as OK merely because its sentence contains 'apply' or
    'confirm'. Never inspects dialog_text.
    """
    if ui is None or not ui.dialog_open:
        return 'unknown'
    name_words = _words(ui.focus_name)
    if name_words & _MESSAGE_NAME_WORDS:
        return 'unknown'
    text = _norm(ui.focus_text)
    label_words = _words(text) if text and len(text) <= 24 else set()
    words = name_words | (label_words & (OK_WORDS | CANCEL_WORDS))
    ok = bool(words & OK_WORDS)
    cancel = bool(words & CANCEL_WORDS)
    if ok and cancel:
        return 'ambiguous'
    if ok:
        return 'ok'
    if cancel:
        return 'cancel'
    return 'unknown'


def dialog_intent(ui: Optional[Ui]) -> str:
    """Classify an open dialog's message: 'refusal', 'destructive', 'confirm_difficulty' or 'unknown'."""
    if ui is None or not ui.dialog_open:
        return 'unknown'
    text = _norm(ui.dialog_text or ui.focus_text)
    if not text:
        return 'unknown'
    if any(phrase in text for phrase in DESTRUCTIVE_PHRASES):
        return 'destructive'
    if any(phrase in text for phrase in REFUSAL_PHRASES):
        return 'refusal'
    if any(phrase in text for phrase in CONFIRM_DIFFICULTY_PHRASES):
        return 'confirm_difficulty'
    return 'unknown'


def stage_plan(slot: int = 1, route: str = 'cuff', target: Optional[int] = None) -> list[dict]:
    """Ordered, label-gated UI staging plan for one disposable slot (game-free)."""
    target_desc = (f'{target} ({DIFFICULTY_LABELS[target]})' if target is not None
                   else 'adjacent valid difficulty different from initial and peer (e.g. 2 Normal -> 3 Hard)')
    open_step = (
        {'stage': 'open_menu', 'input': 'key TAB 600',
         'expect': f's{slot} Cuff Links open (HandcuffDevice / page 0 DeviceMenu), then tap A for menu=Top focus'}
        if route == 'cuff' else
        {'stage': 'open_menu', 'input': 'tap ESC 150',
         'expect': f's{slot} PauseMenu open (page 3) with readable focus labels'}
    )
    return [
        {'stage': 'precheck', 'input': 'none',
         'expect': f's{slot} in gameplay world=1 with profile-backed difficulty (not forced override)'},
        open_step,
        {'stage': 'find_system', 'input': 'tap DOWN (bounded) -> tap ENTER on exact label "System"',
         'expect': 'positively identified System row focused (never Save/Load/Quit/Return to Title), then System menu'},
        {'stage': 'find_options', 'input': 'tap DOWN (bounded) -> tap ENTER on exact label "Options"',
         'expect': 'positively identified Options row focused inside System, then Options (menu=Config)'},
        {'stage': 'find_difficulty',
         'input': 'tap DOWN (bounded) -> optional ENTER on exact "Game Settings" -> exact "Game Difficulty"',
         'expect': 'positively identified Game Difficulty row focused in Options/Game Settings'},
        {'stage': 'change_difficulty',
         'input': 'tap RIGHT/LEFT (or ENTER sub-list if inline does not move) -> confirm safe difficulty dialog if shown',
         'expect': f'displayed difficulty label matches {target_desc}; any refusal or unknown dialog fails closed'},
        {'stage': 'exit_menu', 'input': 'tap ESC (bounded), confirm safe apply dialog if shown, wait out reload if any',
         'expect': f's{slot} returned to gameplay world=1'},
        {'stage': 'verify_native', 'input': 'settingmatch_read.py on s0 and s1 (read-only)',
         'expect': f's{slot} native difficulty changed to {target_desc}, peer unchanged, s0 != s1'},
    ]
