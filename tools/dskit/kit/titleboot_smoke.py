#!/usr/bin/env python3
"""B9/B10 acceptance: named-save startup (`auto_load`), boot-logo skip (`skip_logos`), and private-room wake (`roomwake`).

Independent of synchronized New Game and `titleflow_smoke.py`: both copies run with no `title_flow*` or `story_shared`
key (the mod's default, off without a shared story; `title_flow_default_off_sN` checks no `TITLEFLOW on:` line and no
gate) and `auto_continue=False`.
Usage: titleboot_smoke.py TAG [--dry|--plan] (dskit smoke titleboot TAG).

Disposable checkpoint setup (`TITLEBOOT_BASELINE`, default `full --only autosave6,manualsave0`):
  - Both copies receive the same disposable two-checkpoint set containing two known checkpoints ~1.5 km apart:
      * `manualsave0` -> pinned ESaveGameType::Manual (1), slot 0 (`"1 0"`), older ModificationTime,
        porter at (1052.25, 410.97, 143.63) (Distribution Centre South of Lake Knot City, ep3-28h).
      * `autosave6`   -> pinned ESaveGameType::Automatic (4), slot 6 (`"4 6"`), newer ModificationTime,
        porter at (-439.58, 264.16, 136.52) (Distribution Centre West of Capital Knot City, bosses room save).
  - Because `autosave6` is newer than `manualsave0`, ordinary Continue (`15 255`) would load `autosave6`, never
    `manualsave0`. Loading `s0` with `auto_load="1 0"` and `s1` with `auto_load="4 6"` from the same disposable save
    set proves `0x142624A70(app, type, index)` selects the exact pinned named save rather than Continue.

Parts (`TITLEBOOT_PARTS`, comma-separated subset of `named_save,logo_skip,room_wake`; default all three):
  1. `named_save`:
     - `s0` configures `auto_load="1 0"` (`manualsave0`); `s1` configures `auto_load="4 6"` (`autosave6`).
     - Actual load evidence on both copies (never log-only):
         * mod log records the pinned spec (`TITLE auto_load: save slot type T index I`), no `ignored` line,
           and native acceptance (`TITLE auto_load: asked the game to load the save`);
         * `UI state: gameplay ... world=1` reached without menu input;
         * process-read porter coordinates (`puppet.cargo muleat 1` -> `MULEPOS test: ... porter at X,Y,Z`) land
           within `TITLEBOOT_PLACE_RADIUS_M` (60 m) flat and `TITLEBOOT_PLACE_HEIGHT_M` (30 m) vertical of each
           checkpoint's pinned place, and far (> 200 m) from the other checkpoint's place.
  2. `logo_skip`:
     - `s0` has `skip_logos=True` (apply-on); `s1` has `skip_logos=False` (apply-off control).
     - Requires installation and a receipt from the native skip on `s0`, with both absent on the control copy.
     - Records the startup UI traces. The splash page can briefly exist on both copies before the native update.
  3. `room_wake`:
     - Reuses `bosses_smoke.py`'s established normal room-entry pad staging on `s1` (`autosave6`): settle (C twice),
       hold F at the terminal, UP once (or 9 DOWNs) to "Private Room/Firing Range", ENTER, `TITLEBOOT_ROOM_SUB` DOWNs
       + ENTER for "Rest in Private Room", ENTER on "Enter private room?" OK, wait past terminal/loading, skip the
       opening cutscene until settled `PrivateRoom+StayPrivateRoom` twice in a row.
     - Runs read-only `puppet.cargo roomexit_state` inside the settled room to read the recorded room facility id
       (`P+0xfeb0`), construction-list presence, flow modes (`GF+0x58`), room listener state, and the **exact wake
       record**: the same `0x2c57350` lookup the native wake uses (id hash at `M+0x572e28` first, construction list
       `M+0x56a260` only on a miss), the record's `+0xa8` flags (bit 1 is the wake bit `0x33ca730` sets), and the
       private-room flow mode 1 record `*(GF+0x10)+8` with its `+0x14` active bit and `+0x70` state.
     - **Fail-closed pre-write guard**: `roomwake ID` (`0x1433CA730`) is called ONLY when ALL hold:
         * settled private room reached twice in a row;
         * `roomexit_state` confirms a recorded facility id (`P+0xfeb0`) present in the construction list;
         * the exact `0x2c57350` lookup finds that room record with its own matching id and readable `+0xa8` wake bit;
         * a pinned room ID is explicitly supplied via `TITLEBOOT_ROOM_ID` (unset by default) AND equals the live
           `P+0xfeb0` facility id;
         * the call can have a real side effect: the wake bit is clear, or private-room mode 1 is inactive.
       An already-awake record (`+0xa8` bit 1 set) whose mode 1 is also active is the state a settled room is in:
       `0x33ca730` would only re-set the bit and `0x3411c30` returns at once while mode 1 is active, so the call is
       idempotent and is NOT sent. The smoke records that exact missing prerequisite (the correct live state is
       before the room mode starts, where an area change is still needed for the room to load, B3) and marks
       `room_wake` skipped (so `live_verified` stays `False`).
     - When the guard allows it, calls `puppet.cargo roomwake ID`, requires the mod receipt
       (`ROOM roomwake ID: called`, no refusal / function differs), and requires a real post-wake side effect:
       the same construction's wake bit transitions 0 -> 1 or the same mode 1 record transitions inactive -> active.
       Changes to the UI and listener are recorded independently.

Ending: standard ending (stop recorded games and server, restore configs, check fault records, compare real saves,
verify both slots, restore `ep1`). No pictures taken or judged. Port: 48094 / relay 48095.
"""
import math
import os
from pathlib import Path
import re
import sys
import time
import traceback

from feature_smoke import entry

PORT = 48094
ALL_PARTS = ('named_save', 'logo_skip', 'room_wake')
DEFAULT_PARTS = ','.join(ALL_PARTS)
DEFAULT_SAVE_S0 = 'manualsave0'
DEFAULT_SAVE_S1 = 'autosave6'
DEFAULT_BASELINE = 'full --only autosave6,manualsave0'

# Build 13300582 RTTI ESaveGameType (mod/game_offsets.md:8353, mod/story.h:23, mod/roomexit.cpp:77).
# Never allows Continue (15 255) as a named-save target.
SAVE_TYPES = {'manual': 1, 'quick': 2, 'auto': 4}
MAX_SAVE_SLOT = 22
MAX_ROOM_ID = 0xffffff

# Known disposable checkpoints with pinned places from bosses_smoke.py / showcase_keep.py.
KNOWN_CHECKPOINTS = {
    'manualsave0': dict(
        folder='manualsave0',
        save_type=1,
        save_index=0,
        auto_load='1 0',
        place=(1052.25, 410.97, 143.63),
        place_name='Distribution Centre South of Lake Knot City (ep3-28h)',
        has_terminal_room_entry=False,
    ),
    'autosave6': dict(
        folder='autosave6',
        save_type=4,
        save_index=6,
        auto_load='4 6',
        place=(-439.58, 264.16, 136.52),
        place_name='Distribution Centre West of Capital Knot City (bosses room save)',
        has_terminal_room_entry=True,
    ),
}

BASELINE_NAME_RE = re.compile(r'[A-Za-z0-9][A-Za-z0-9_.-]{0,63}')
SAVE_FOLDER_RE = re.compile(r'^(auto|manual|quick)save(\d+)$')

# Established normal room-entry pad staging constants from bosses_smoke.py.
SKIP = 'point 0.855 0.845 {} LMB'
ROOM_BUSY = (
    'DirectIntoPrivateRoom', 'Loading', 'Setup', 'SystemPause', 'Cutscene',
    'AreaChanging', 'WaitCloseLoadingScreen', 'GameOver', 'BossBattle',
)
WORLD_BUSY = ROOM_BUSY + ('PrivateRoom', 'StayPrivateRoom', 'TerminalOperation', 'PauseMenu')

# Exact log parsers matching mod/mod_runtime_storysmall.cpp, mod/roomexit.cpp, mod/ui.h, and spawnprobe_smoke.py.
POS_RE = re.compile(r'MULEPOS test: \d+ MULEs, porter at ([-\d.e]+),([-\d.e]+),([-\d.e]+)')
AUTO_LOAD_SPEC_RE = re.compile(r'^TITLE auto_load: save slot type (\d+) index (\d+)$', re.M)
AUTO_LOAD_ASKED_RE = re.compile(r'^TITLE auto_load: asked the game to load the save$', re.M)
AUTO_LOAD_IGNORED_RE = re.compile(r'^TITLE auto_load ignored:', re.M)
SKIP_LOGOS_OK_RE = re.compile(r'^TITLE boot-logo skip installed$', re.M)
SKIP_LOGOS_FAIL_RE = re.compile(r'^TITLE boot-logo skip not installed: (.*)$', re.M)
SKIP_LOGOS_RESULT_RE = re.compile(
    r'^TITLE boot-logo skip result (skipped|native) state=(\d+) next=(\d+) dialog=([01]) tag=([01]) menu=([01])$', re.M)
UI_LINE_RE = re.compile(r'^UI state: .*$', re.M)
ROOMEXIT_UI_RE = re.compile(r'^ROOMEXIT state: (.*)$', re.M)
ROOMEXIT_FLOW_RE = re.compile(
    r'^ROOMEXIT state flow (0x[0-9a-f]+|\?): modes \(GF\+0x58\) (0x[0-9a-f]+|\?).*?'
    r'room listener (0x[0-9a-f]+|\?) active (0x[0-9a-f]+|\?), state (0x[0-9a-f]+|\?), '
    r'pending (0x[0-9a-f]+|\?), step (0x[0-9a-f]+|\?), exit flags (0x[0-9a-f]+|\?)',
    re.M,
)
ROOMEXIT_FAC_RE = re.compile(
    r'^ROOMEXIT state room facility: id \(P\+0xfeb0\) (0x[0-9a-f]+|\?), '
    r'actor handle \(P\+0xfeb4\) (0x[0-9a-f]+|\?)(.*)$',
    re.M,
)
ROOMEXIT_FAC_OBJ_RE = re.compile(
    r', object (0x[0-9a-f]+) type (\d+) area (\d+) at ([-\d.]+),([-\d.]+),([-\d.]+)'
)
# Exact room record observer from mod/roomexit.cpp: 0x2c57350's lookup path, the +0xa8 wake bit and mode 1.
ROOMEXIT_RECORD_RE = re.compile(
    r'^ROOMEXIT state room record: id \(P\+0xfeb0\) (0x[0-9a-f]+|\?), '
    r'lookup (hash|array|none), object (0x[0-9a-f]+|none)(?: \(id (0x[0-9a-f]+|\?)\))?, '
    r'flags \(\+0xa8\) (0x[0-9a-f]+|\?), wake bit ([01?]), '
    r'private-room mode \(GF\+0x10\[1\]\) (0x[0-9a-f]+|\?), '
    r'active (0x[0-9a-f]+|\?), state \(\+0x70\) (0x[0-9a-f]+|\?)$',
    re.M,
)


def pinned_save_spec(folder):
    """Map a checkpoint folder name to its pinned (ESaveGameType, slot) spec; refuse unpinned or out-of-range names."""
    m = SAVE_FOLDER_RE.fullmatch(str(folder or '').strip())
    if not m:
        raise ValueError(f'checkpoint folder must be (auto|manual|quick)save0..{MAX_SAVE_SLOT}, got {folder!r}')
    kind, idx = m.group(1), int(m.group(2))
    if not 0 <= idx <= MAX_SAVE_SLOT:
        raise ValueError(f'checkpoint slot index out of range 0..{MAX_SAVE_SLOT}: {folder!r}')
    stype = SAVE_TYPES[kind]
    return dict(folder=m.group(0), save_type=stype, save_index=idx, auto_load=f'{stype} {idx}')


def parse_room_id(text):
    """Parse optional TITLEBOOT_ROOM_ID (decimal or 0x hex in 0..0xffffff); empty returns None."""
    raw = str(text or '').strip()
    if not raw:
        return None
    try:
        val = int(raw, 0)
    except ValueError as err:
        raise ValueError(f'TITLEBOOT_ROOM_ID must be empty or integer 0..0xffffff, got {raw!r}') from err
    if not 0 <= val <= MAX_ROOM_ID:
        raise ValueError(f'TITLEBOOT_ROOM_ID out of range 0..0xffffff: {val}')
    return val


def parse_parts(text):
    """Parse TITLEBOOT_PARTS as an ordered, deduplicated tuple from ALL_PARTS."""
    raw = str(text if text is not None else DEFAULT_PARTS).strip()
    if not raw:
        raise ValueError(f'TITLEBOOT_PARTS must select at least one of {", ".join(ALL_PARTS)}')
    parts = []
    for item in raw.split(','):
        name = item.strip()
        if name not in ALL_PARTS:
            raise ValueError(f'TITLEBOOT_PARTS unknown part {name!r}; expected subset of {", ".join(ALL_PARTS)}')
        if name not in parts:
            parts.append(name)
    return tuple(parts)


def parse_baseline(text, required_saves=()):
    """Parse savebase.py arguments: NAME or NAME --only SAVE[,SAVE...]."""
    parts = str(text or '').split()
    if len(parts) == 1 and BASELINE_NAME_RE.fullmatch(parts[0]):
        return [parts[0]]
    if len(parts) == 3 and parts[1] == '--only' and BASELINE_NAME_RE.fullmatch(parts[0]):
        saves = [s.strip() for s in parts[2].split(',') if s.strip()]
        if not saves:
            raise ValueError('TITLEBOOT_BASELINE --only requires at least one checkpoint folder')
        for s in saves:
            pinned_save_spec(s)
        missing = [s for s in required_saves if s not in saves]
        if missing:
            raise ValueError(f'TITLEBOOT_BASELINE --only {parts[2]} is missing required checkpoint(s): {", ".join(missing)}')
        return [parts[0], '--only', ','.join(saves)]
    raise ValueError('TITLEBOOT_BASELINE: NAME or NAME --only SAVE[,SAVE...]')


def settings(env=None):
    """Validate and return all scenario settings from ENV; invalid values fail closed before any live action."""
    env = os.environ if env is None else env
    parts = parse_parts(env.get('TITLEBOOT_PARTS', DEFAULT_PARTS))
    save_s0_name = (env.get('TITLEBOOT_SAVE_S0', DEFAULT_SAVE_S0) or DEFAULT_SAVE_S0).strip()
    save_s1_name = (env.get('TITLEBOOT_SAVE_S1', DEFAULT_SAVE_S1) or DEFAULT_SAVE_S1).strip()
    for label, name in (('TITLEBOOT_SAVE_S0', save_s0_name), ('TITLEBOOT_SAVE_S1', save_s1_name)):
        pinned_save_spec(name)
        if name not in KNOWN_CHECKPOINTS:
            raise ValueError(f'{label} must be a known pinned checkpoint ({", ".join(sorted(KNOWN_CHECKPOINTS))}), got {name!r}')
    if 'named_save' in parts and save_s0_name == save_s1_name:
        raise ValueError('named_save requires distinct TITLEBOOT_SAVE_S0 and TITLEBOOT_SAVE_S1 so named-save selection differs from Continue')
    if 'room_wake' in parts and not KNOWN_CHECKPOINTS[save_s1_name]['has_terminal_room_entry']:
        raise ValueError(f'room_wake requires TITLEBOOT_SAVE_S1 to have established terminal room entry (autosave6), got {save_s1_name!r}')

    required = tuple(dict.fromkeys((save_s0_name, save_s1_name)))
    baseline = parse_baseline(env.get('TITLEBOOT_BASELINE', DEFAULT_BASELINE), required_saves=required)
    pinned_room_id = parse_room_id(env.get('TITLEBOOT_ROOM_ID', ''))
    room_entry = (env.get('TITLEBOOT_ROOM_ENTRY', 'up') or 'up').strip().lower()
    if room_entry not in ('up', 'down'):
        raise ValueError('TITLEBOOT_ROOM_ENTRY must be up or down')
    room_sub = int(env.get('TITLEBOOT_ROOM_SUB', '0') or 0)
    if not 0 <= room_sub <= 5:
        raise ValueError('TITLEBOOT_ROOM_SUB must be 0..5')
    waitui = env.get('TITLEBOOT_WAITUI', '1') != '0'
    skip_tries = int(env.get('TITLEBOOT_SKIP_TRIES', '17') or 17)
    if not 1 <= skip_tries <= 40:
        raise ValueError('TITLEBOOT_SKIP_TRIES must be 1..40')
    save_check = env.get('TITLEBOOT_SAVE_CHECK', '1') != '0'

    world_s = float(env.get('TITLEBOOT_WORLD_SECONDS', '300'))
    room_s = float(env.get('TITLEBOOT_ROOM_SECONDS', '120'))
    wake_s = float(env.get('TITLEBOOT_WAKE_SECONDS', '90'))
    radius_m = float(env.get('TITLEBOOT_PLACE_RADIUS_M', '60'))
    height_m = float(env.get('TITLEBOOT_PLACE_HEIGHT_M', '30'))
    for name, value, low, high in (
        ('WORLD_SECONDS', world_s, 30, 900),
        ('ROOM_SECONDS', room_s, 30, 600),
        ('WAKE_SECONDS', wake_s, 10, 300),
        ('PLACE_RADIUS_M', radius_m, 5, 500),
        ('PLACE_HEIGHT_M', height_m, 5, 200),
    ):
        if not low <= value <= high:
            raise ValueError(f'TITLEBOOT_{name} must be {low}..{high}')

    return dict(
        parts=list(parts),
        baseline=baseline,
        save_s0=dict(KNOWN_CHECKPOINTS[save_s0_name]),
        save_s1=dict(KNOWN_CHECKPOINTS[save_s1_name]),
        pinned_room_id=pinned_room_id,
        room_entry=room_entry,
        room_sub=room_sub,
        waitui=waitui,
        skip_tries=skip_tries,
        save_check=save_check,
        world_s=world_s,
        room_s=room_s,
        wake_s=wake_s,
        radius_m=radius_m,
        height_m=height_m,
    )


def room_entry_plan(entry_dir='up', sub=0, waitui=True):
    """Established normal room-entry pad staging reused from bosses_smoke.py."""
    def settle(ms, state):
        return f'waitui {state} {ms}' if waitui else f'wait {ms}'

    entry_keys = ['wait 2000', 'tap UP', 'wait 700'] if entry_dir == 'up' else ['wait 2000'] + ['tap DOWN', 'wait 700'] * 9
    return [
        ('00-terminal', ['tap C', 'wait 800', 'tap C', 'wait 800', 'key F 2000', settle(3500, 'TerminalOperation')],
         'settle, F hold at facility terminal'),
        ('01-last-entry', entry_keys,
         'Private Room/Firing Range: ' + ('UP once (wraps)' if entry_dir == 'up' else '9 DOWNs')),
        ('02-entered', ['tap ENTER', 'wait 2500'], 'ENTER: Private Room / Firing Range sub-menu'),
        ('03-chosen', ['tap DOWN', 'wait 700'] * sub + ['tap ENTER', 'wait 3000'], f'{sub} DOWNs, ENTER (Rest in Private Room)'),
        ('03b-confirm', ['tap ENTER', settle(3000, 'loading|cutscene')], 'ENTER on OK (Enter private room?)'),
    ]


def plan_extra():
    """Game-free --dry/--plan summary (writes nothing, touches no kitenv or Windows)."""
    s = settings()
    return dict(
        settings=s,
        copies=2,
        live_verified=False,
        baseline=' '.join(s['baseline']),
        independent_of_newgame=True,
        title_flow_disabled=True,
        named_save=dict(
            s0=dict(folder=s['save_s0']['folder'], auto_load=s['save_s0']['auto_load'],
                    save_type=s['save_s0']['save_type'], save_index=s['save_s0']['save_index'],
                    place=list(s['save_s0']['place'])),
            s1=dict(folder=s['save_s1']['folder'], auto_load=s['save_s1']['auto_load'],
                    save_type=s['save_s1']['save_type'], save_index=s['save_s1']['save_index'],
                    place=list(s['save_s1']['place'])),
            proves='auto_load loads distinct pinned checkpoints from the same disposable save set and lands at each pinned place',
        ),
        logo_skip=dict(
            apply_on_slot=0,
            apply_off_slot=1,
            requires_native_skip_receipt=True,
            observable_ui_page='page=9 (SplashScreenMenu)',
            compares_apply_off_when_observable=True,
        ),
        room_wake=dict(
            slot=1,
            save=s['save_s1']['folder'],
            pinned_room_id=s['pinned_room_id'],
            writes_allowed=s['pinned_room_id'] is not None,
            room_entry_steps=[dict(name=n, keys=k, what=w) for n, k, w in room_entry_plan(s['room_entry'], s['room_sub'], s['waitui'])],
            exact_observer='roomexit_state room record: the 0x2c57350 lookup (hash M+0x572e28 first, list M+0x56a260 only on a miss), record +0xa8 wake bit, and private-room mode 1 *(GF+0x10)+8 +0x14 active bit',
            pre_write_gate=('settled PrivateRoom+StayPrivateRoom twice, read-only roomexit_state facility and exact room record found, '
                            'readable +0xa8 wake bit, explicit TITLEBOOT_ROOM_ID matching live P+0xfeb0, and a real possible side effect '
                            '(wake bit clear or mode 1 inactive); an already-awake+active room is recorded as idempotent and skipped with no write'),
            accepted_evidence='wake bit 0 -> 1 on the same room construction or mode 1 inactive -> active on the same mode record; UI and listener state are recorded for diagnosis',
        ),
    )


# ---- Pure readers, parsers and judges (unit-tested game-free) -------------------------------------------------------

def _parse_hex_or_none(token):
    if not token or token == '?':
        return None
    try:
        return int(token, 16)
    except ValueError:
        return None


def parse_auto_load_log(text):
    """Parse TITLE auto_load log lines from mod_runtime_storysmall.cpp."""
    specs = AUTO_LOAD_SPEC_RE.findall(text or '')
    return dict(
        spec=(int(specs[-1][0]), int(specs[-1][1])) if specs else None,
        asked=bool(AUTO_LOAD_ASKED_RE.search(text or '')),
        ignored=bool(AUTO_LOAD_IGNORED_RE.search(text or '')),
    )


def parse_skip_logos_log(text):
    """Read the splash hook's install line and first native update decision."""
    fails = SKIP_LOGOS_FAIL_RE.findall(text or '')
    rows = SKIP_LOGOS_RESULT_RE.findall(text or '')
    receipt = None
    if rows:
        action, *fields = rows[-1]
        receipt = dict(zip(('state', 'next', 'dialog', 'tag', 'menu'), map(int, fields)), action=action)
    return dict(
        installed=bool(SKIP_LOGOS_OK_RE.search(text or '')),
        not_installed=fails[-1].strip() if fails else None,
        receipt=receipt,
    )


def _is_splash_ui(line):
    low = (line or '').lower()
    return 'page=9:' in low or 'splashscreenmenu' in low or 'ui_splash' in low


def _is_title_ui(line):
    low = (line or '').lower()
    return 'page=8:' in low or 'titlemenu' in low or 'ui_title' in low


def _is_loading_ui(line):
    low = (line or '').lower()
    return line.startswith('UI state: loading') or 'page=7:' in low or 'loadingscreenmenu' in low


def in_world_gameplay(state):
    """Settled open-world gameplay (no private room, terminal, pause, loading or cutscene)."""
    if not state or not state.startswith('UI state: gameplay') or 'world=1' not in state:
        return False
    m = re.search(r' flags=(\S+)', state)
    flags = m.group(1).split('+') if m else []
    return not any(f in flags for f in WORLD_BUSY)


def controllable(state):
    """Controllable game state (open world reads gameplay, settled private room reads busy)."""
    return bool(state) and state.startswith(('UI state: gameplay', 'UI state: busy')) and 'Cutscene' not in state


def menu_up(state):
    """True when a menu page is open over the private room."""
    if not state:
        return False
    if state.startswith('UI state: menu'):
        return True
    return bool(re.search(r' page=(?!none\b|unknown\b)\S+', state)) and 'PrivateRoom' in state


def room_settled(state):
    """Settled private room matching mod/ui.h privateRoomSettled and bosses_smoke.py."""
    if not controllable(state) or menu_up(state):
        return False
    m = re.search(r' flags=(\S+)', state or '')
    flags = m.group(1).split('+') if m else []
    return ('PrivateRoom' in flags and 'StayPrivateRoom' in flags
            and not any(f in flags for f in ROOM_BUSY + ('TerminalOperation', 'PauseMenu')))


def parse_ui_trace(text):
    """Extract ordered startup UI state transitions from a mod log."""
    lines = UI_LINE_RE.findall(text or '')
    splash = [l for l in lines if _is_splash_ui(l)]
    title = [l for l in lines if _is_title_ui(l)]
    loading = [l for l in lines if _is_loading_ui(l)]
    world = [l for l in lines if in_world_gameplay(l)]
    return dict(
        total=len(lines),
        splash_seen=bool(splash),
        splash_count=len(splash),
        splash_lines=splash[:8],
        title_seen=bool(title),
        loading_seen=bool(loading),
        world_seen=bool(world),
        lines=lines[:30],
    )


def judge_logo_skip(apply_on_log, apply_off_log):
    """Compare apply-on (`skip_logos=True`) vs apply-off (`skip_logos=False`) startup evidence.

    The write-once receipt must be the native skip: action `skipped`, the page-on next 1, no settings-reset dialog and
    both finish widgets present. The first observed update is state 0 (page-on) when the slot was patched in time, or
    state 1 when the game's first update ran before the patch installed; both are the same pre-logo step (next 1).
    State 2 is the settings-reset dialog and 3/5/6/7 are logo fades, so any other state is not a skip receipt.
    The UI watcher can also see SplashScreenMenu before that first update.
    """
    on_install = parse_skip_logos_log(apply_on_log)
    off_install = parse_skip_logos_log(apply_off_log)
    on_ui = parse_ui_trace(apply_on_log)
    off_ui = parse_ui_trace(apply_off_log)

    installed_on = on_install['installed'] and not on_install['not_installed']
    absent_off = not (off_install['installed'] or off_install['not_installed'] or off_install['receipt'])
    ui_observable = off_ui['splash_seen']
    receipt = on_install['receipt']
    applied = bool(receipt and receipt.get('action') == 'skipped'
                   and receipt.get('state') in (0, 1)          # pre-logo state, before the dialog/logo states
                   and receipt.get('next') == 1                # the page-on next (a non-logo step)
                   and receipt.get('dialog') == 0             # no settings-reset dialog open
                   and receipt.get('tag') == 1 and receipt.get('menu') == 1)   # page-on finish widgets present
    verdict = 'failed'
    if installed_on and absent_off and applied:
        verdict = 'passed' if ui_observable else 'skipped'

    return dict(
        installed_on=installed_on,
        not_installed_on=on_install['not_installed'],
        absent_off=absent_off,
        ui_observable=ui_observable,
        ui_compared=ui_observable,
        native_skip_applied=applied,
        apply_on_receipt=on_install['receipt'],
        apply_off_receipt=off_install['receipt'],
        verdict=verdict,
        skip_reason='' if ui_observable else 'SplashScreenMenu (page=9) was not observed on the apply-off copy',
        apply_on_ui=on_ui,
        apply_off_ui=off_ui,
    )


def judge_place(here, expected, other=None, radius_m=60.0, height_m=30.0):
    """Judge process-read porter coordinates against a checkpoint's pinned place (and distinctness from OTHER)."""
    if not here or len(here) != 3:
        return dict(here=here, expected=list(expected), ok=False, near=False, level=False, distinguished=False,
                    why='porter coordinates unreadable')
    flat = math.hypot(here[0] - expected[0], here[1] - expected[1])
    up = abs(here[2] - expected[2])
    near = flat <= radius_m
    level = up <= height_m
    other_flat = None
    distinguished = True
    if other is not None:
        other_flat = round(math.hypot(here[0] - other[0], here[1] - other[1]), 2)
        distinguished = other_flat > max(radius_m * 2.0, 200.0) and flat < other_flat
    ok = bool(near and level and distinguished)
    return dict(
        here=[round(float(v), 2) for v in here],
        expected=[round(float(v), 2) for v in expected],
        flat_m=round(flat, 2),
        height_delta_m=round(up, 2),
        near=near,
        level=level,
        other_flat_m=other_flat,
        distinguished=distinguished,
        ok=ok,
    )


def parse_room_record(text):
    """Parse the exact room-record line: the 0x2c57350 lookup path, +0xa8 wake bit and private-room mode 1 state."""
    rows = ROOMEXIT_RECORD_RE.findall(text or '')
    if not rows:
        return None
    id_s, lookup, object_s, object_id_s, flags_s, wake_s, mode_s, active_s, state_s = rows[-1]
    fac_id = _parse_hex_or_none(id_s)
    active = _parse_hex_or_none(active_s)
    object_id = _parse_hex_or_none(object_id_s)
    return dict(
        readable=True,
        id=fac_id,
        recorded=(fac_id is not None and fac_id != 0xffffffff),
        lookup=lookup,
        object=_parse_hex_or_none(object_s),
        object_id=object_id,
        found=object_s != 'none',
        id_matches=(None if object_id is None else object_id == fac_id),
        flags=_parse_hex_or_none(flags_s),
        wake_bit=(None if wake_s == '?' else wake_s == '1'),
        mode=_parse_hex_or_none(mode_s),
        mode1_active=(None if active is None else bool(active & 1)),
        mode_state=_parse_hex_or_none(state_s),
    )


def parse_roomexit_state(text):
    """Parse read-only `ROOMEXIT state ...` output emitted by mod/roomexit.cpp."""
    raw = [line for line in (text or '').splitlines() if line.startswith('ROOMEXIT state')]
    ui_matches = ROOMEXIT_UI_RE.findall(text or '')
    flow_matches = ROOMEXIT_FLOW_RE.findall(text or '')
    fac_matches = ROOMEXIT_FAC_RE.findall(text or '')

    flow = None
    if flow_matches:
        f_ptr, modes_s, listener_s, active_s, state_s, pending_s, step_s, exit_s = flow_matches[-1]
        modes = _parse_hex_or_none(modes_s)
        flow = dict(
            flow=f_ptr,
            modes=modes,
            bit25_room=(bool(modes & (1 << 25)) if modes is not None else None),
            bit0_terminal=(bool(modes & 1) if modes is not None else None),
            listener=listener_s,
            listener_active=_parse_hex_or_none(active_s),
            listener_state=_parse_hex_or_none(state_s),
            listener_pending=_parse_hex_or_none(pending_s),
            listener_step=_parse_hex_or_none(step_s),
            listener_exit_flags=_parse_hex_or_none(exit_s),
        )

    facility = None
    if fac_matches:
        id_s, handle_s, tail = fac_matches[-1]
        fac_id = _parse_hex_or_none(id_s)
        handle = _parse_hex_or_none(handle_s)
        recorded = fac_id is not None and fac_id != 0xffffffff
        obj = ROOMEXIT_FAC_OBJ_RE.search(tail)
        facility = dict(
            id=fac_id,
            id_hex=(hex(fac_id) if fac_id is not None else None),
            handle=handle,
            recorded=recorded,
            found=bool(recorded and obj),
            object=(obj.group(1) if obj else None),
            type=(int(obj.group(2)) if obj else None),
            area=(int(obj.group(3)) if obj else None),
            at=([float(obj.group(4)), float(obj.group(5)), float(obj.group(6))] if obj else None),
            raw_tail=tail.strip(),
        )

    return dict(
        readable=bool(flow is not None or facility is not None),
        ui_line=(ui_matches[-1].strip() if ui_matches else None),
        flow=flow,
        facility=facility,
        room_record=parse_room_record(text),
        raw=raw[-12:],
    )


def room_wake_gate(pinned_room_id, room_entered, settled_twice, before_state):
    """Fail-closed pre-write guard before `roomwake ID`.

    Returns (allowed: bool, code: str, reason: str). Never authorizes a write without settled room state,
    a construction-list facility record from read-only `roomexit_state`, and an explicit matching pinned room ID.
    """
    if not room_entered or not settled_twice:
        return (False, 'room_not_settled',
                'normal room-entry pad staging did not reach a settled private room (PrivateRoom+StayPrivateRoom twice)')
    fac = (before_state or {}).get('facility')
    if not fac:
        return (False, 'roomexit_state_unreadable',
                'read-only roomexit_state did not report room facility state (P+0xfeb0)')
    if not fac.get('recorded'):
        return (False, 'no_room_facility_recorded',
                f"roomexit_state reported no recorded room facility id (P+0xfeb0={fac.get('id_hex') or 'unread'})")
    if not fac.get('found'):
        return (False, 'facility_not_in_constructions',
                f"roomexit_state facility id {fac['id']} ({fac['id_hex']}) is NOT in the construction manager list (0x2c57350)")
    rec = (before_state or {}).get('room_record')
    if not rec:
        return (False, 'room_record_unreadable',
                'read-only roomexit_state did not report the construction record of the recorded room facility '
                '(the exact 0x2c57350 hash/list lookup and +0xa8 wake bit)')
    if rec.get('id') != fac.get('id'):
        return (False, 'room_record_id_mismatch',
                f"the room record line names id {rec.get('id')!r}, not the recorded facility id "
                f"{fac.get('id')!r}; the observer read is inconsistent")
    if not rec.get('found'):
        return (False, 'room_record_not_found',
                f"the exact 0x2c57350 lookup (hash M+0x572e28 then list M+0x56a260) did not find room record "
                f"{rec.get('id')!r} in the readable state")
    if rec.get('id_matches') is None:
        return (False, 'room_object_id_unreadable', 'the returned room object has no readable own id')
    if rec.get('id_matches') is False:
        return (False, 'room_record_id_mismatch',
                f"the exact lookup returned an object whose own id is {rec.get('object_id')!r}, not the recorded "
                f"room id {rec.get('id')!r}; the wake bit would be written to the wrong object")
    if rec.get('wake_bit') is None:
        return (False, 'room_record_wake_unreadable',
                'the room record flags (+0xa8) are unreadable, so a wake-bit transition cannot be verified')
    if pinned_room_id is None:
        return (False, 'missing_pinned_room_id',
                f"no pinned room ID supplied (TITLEBOOT_ROOM_ID unset; read-only roomexit_state observed facility id "
                f"{fac['id']} ({fac['id_hex']}) in construction list — pin TITLEBOOT_ROOM_ID={fac['id']} to run roomwake)")
    if pinned_room_id != fac['id']:
        return (False, 'pinned_room_id_mismatch',
                f"pinned TITLEBOOT_ROOM_ID {pinned_room_id} ({pinned_room_id:#x}) does not match live "
                f"roomexit_state facility id {fac['id']} ({fac['id_hex']})")
    if rec.get('wake_bit') and rec.get('mode1_active') is None:
        return (False, 'room_mode_unreadable', 'the wake bit is already set and private-room mode 1 is unreadable')
    if rec.get('wake_bit') and rec.get('mode1_active'):
        return (False, 'already_awake_and_active',
                f"facility {rec['id']} ({rec['id']:#x}) is already awake (+0xa8 bit 1 set) and private-room flow "
                "mode 1 is already active; 0x33ca730 only sets +0xa8 bit 1 and its start call 0x3411c30 returns at "
                "once while mode 1 is active, so the call would be idempotent, not a wake. Correct prerequisite: "
                "run before the room mode is active (from the open world, where the area change is still needed, "
                "B3) or on a facility whose +0xa8 bit 1 is clear")
    return (True, 'ready', '')


def parse_roomwake_receipt(text, room_id):
    """Parse `ROOM roomwake ...` output emitted by mod/mod_runtime_storysmall.cpp."""
    called = bool(re.search(rf'^ROOM roomwake {int(room_id)}: called\b', text or '', re.M))
    refused = bool(re.search(r'^ROOM roomwake refused:', text or '', re.M))
    differs = bool(re.search(r'^ROOM roomwake: the game\'s function differs$', text or '', re.M))
    lines = re.findall(r'^ROOM roomwake[^\n]*', text or '', re.M)
    return dict(called=called, refused=refused, differs=differs, lines=lines[-4:])


def judge_room_wake_evidence(before_ui, after_ui, before_state, after_state, receipt):
    """Require both the mod's `called` receipt and a real post-wake side effect (never log-only, never a re-read).

    A real side effect is a wake-bit transition on the same construction or an inactive-to-active
    transition on the same mode record. UI and listener changes are diagnostic context.
    """
    called_ok = bool(receipt and receipt.get('called') and not receipt.get('refused') and not receipt.get('differs'))
    left_settled = bool(after_ui) and not room_settled(after_ui)
    reached_world = in_world_gameplay(after_ui)

    bf = (before_state or {}).get('flow') or {}
    af = (after_state or {}).get('flow') or {}
    br = (before_state or {}).get('room_record') or {}
    ar = (after_state or {}).get('room_record') or {}
    room_bit_cleared = (bf.get('bit25_room') is True and af.get('bit25_room') is False)
    listener_changed = any(
        bf.get(k) is not None and af.get(k) is not None and bf.get(k) != af.get(k)
        for k in ('listener_state', 'listener_pending', 'listener_step', 'listener_exit_flags')
    )
    flow_changed = bool(room_bit_cleared or listener_changed)
    same_record = (br.get('id_matches') is True and ar.get('id_matches') is True
                   and br.get('id') == ar.get('id') and bool(br.get('object')) and br.get('object') == ar.get('object'))
    same_mode = bool(br.get('mode')) and br.get('mode') == ar.get('mode')
    wake_bit_set = same_record and br.get('wake_bit') is False and ar.get('wake_bit') is True
    mode_started = same_record and same_mode and br.get('mode1_active') is False and ar.get('mode1_active') is True
    idempotent_already_awake = bool(
        br.get('wake_bit') is True and br.get('mode1_active') is True
        and not wake_bit_set and not mode_started and not left_settled)
    wake_side_effect = bool(wake_bit_set or mode_started)
    wake_evidence = wake_side_effect

    return dict(
        called_ok=called_ok,
        left_settled_room=left_settled,
        reached_world=reached_world,
        room_bit_cleared=room_bit_cleared,
        listener_changed=listener_changed,
        flow_changed=flow_changed,
        before_wake_bit=br.get('wake_bit'),
        after_wake_bit=ar.get('wake_bit'),
        wake_bit_set=wake_bit_set,
        before_mode1_active=br.get('mode1_active'),
        after_mode1_active=ar.get('mode1_active'),
        mode_started=mode_started,
        wake_side_effect=wake_side_effect,
        idempotent_already_awake=idempotent_already_awake,
        wake_evidence=wake_evidence,
        ok=bool(called_ok and wake_evidence),
        before_ui=(before_ui or '')[:200],
        after_ui=(after_ui or '')[:200],
    )


def check_disposable_checkpoints(baseline_dir, folders):
    """Verify disposable checkpoint files with dsresign.tail_report when the baseline directory exists on disk."""
    results = {}
    root = Path(baseline_dir)
    if not root.is_dir():
        return results
    import dsresign
    for folder in folders:
        path = root / folder / 'checkpoint.dat'
        if not path.is_file():
            results[folder] = dict(loadable=False, why=f'missing {path}')
            continue
        results[folder] = dsresign.tail_report(path.read_bytes())
    return results


# ---- Live scenario (only imported and executed under __main__ after entry()) ----------------------------------------


def run():
    from group_live import Live, until
    import kitenv

    cfg = settings()
    parts = set(cfg['parts'])
    save_s0, save_s1 = cfg['save_s0'], cfg['save_s1']

    live = Live('titleboot', sys.argv[1], PORT)
    runtime, mods, originals = live.runtime, live.mods, live.originals
    check, report, ds, log = live.check, live.report, live.ds, live.log

    report['parts'] = list(cfg['parts'])
    report['baseline'] = ' '.join(cfg['baseline'])
    report['independent_of_newgame'] = True

    def configure(c, slot):
        target = save_s0 if slot == 0 else save_s1
        # Independent of synchronized New Game & titleflow_smoke.py: no title_flow* key is written, so the mod's own
        # default applies (off without story_shared, as in a solo game or a group of own stories: checked below);
        # auto_continue stays off. Only this disposable test run opts into auto_load / skip_logos.
        for key in ('title_flow', 'title_flow_apply', 'title_flow_session', 'story_shared'):
            c.pop(key, None)
        c.update(
            game_thread=True,
            puppet_probe=True,
            virtual_pad=True,
            auto_continue=False,
            auto_load=target['auto_load'],
            skip_logos=(slot == 0 and 'logo_skip' in parts),
        )

    def read_porter_place(slot):
        mark = len(log(slot))
        try:
            ds(slot, 'cmd', 'puppet.cargo', 'muleat', '1')
        except RuntimeError as err:
            report.setdefault('command_errors', []).append(dict(slot=slot, command='muleat 1', error=str(err)[-160:]))
            return None
        m = until(lambda: POS_RE.search(log(slot)[mark:]), 12, .5)
        return [float(v) for v in m.groups()] if m else None

    def read_roomexit_state(slot):
        mark = len(log(slot))
        try:
            ds(slot, 'cmd', 'puppet.cargo', 'roomexit_state')
        except RuntimeError as err:
            report.setdefault('command_errors', []).append(dict(slot=slot, command='roomexit_state', error=str(err)[-160:]))
            return parse_roomexit_state('')
        # state() logs the world line last; waiting for it guarantees the room-record line (after the facility
        # line) is already in the same read.
        text = until(lambda: log(slot)[mark:] if 'ROOMEXIT state world:' in log(slot)[mark:] else None, 12, .5)
        return parse_roomexit_state(text or log(slot)[mark:])

    def ui_now(slot):
        try:
            return live.ui(slot, timeout=8)
        except Exception:
            return ''

    def settle(ms, state):
        return f'waitui {state} {ms}' if cfg['waitui'] else f'wait {ms}'

    def enter_room_normal(slot):
        """Established normal room-entry pad staging from bosses_smoke.py (terminal -> Private Room -> settled)."""
        seen = {'steps': []}

        def step(name, lines, what):
            rec = dict(name=name, keys=list(lines), what=what)
            if lines:
                rec['pad'] = live.pad_done(slot, lines, timeout=60)
            rec['ui'] = ui_now(slot)[:240]
            seen['steps'].append(rec)
            return rec['ui']

        plan_steps = room_entry_plan(cfg['room_entry'], cfg['room_sub'], cfg['waitui'])
        name0, keys0, what0 = plan_steps[0]
        state = step(name0, keys0, what0)
        for retry in (1, 2):
            if 'TerminalOperation' in state:
                break
            state = step(f'00-terminal-retry{retry}', ['tap C', 'wait 1500', 'key F 2000', settle(3500, 'TerminalOperation')],
                         'C (sit toggle), F hold')
        seen['terminal_open'] = 'TerminalOperation' in state
        if not seen['terminal_open']:
            return False, False, seen

        for name, keys, what in plan_steps[1:]:
            step(name, keys, what)

        def out_of_terminal_and_load(u):
            busy = ('TerminalOperation', 'Loading', 'AreaChanging', 'WaitCloseLoadingScreen')
            return bool(u) and not u.startswith('UI state: loading') and not any(b in u for b in busy)

        live.wait_ui(slot, out_of_terminal_and_load, cfg['room_s'])
        step('04-room', [], 'after terminal and loading')

        skips = []
        for _ in range(cfg['skip_tries']):
            state = ui_now(slot)
            if not ('Cutscene' in state or state.startswith('UI state: cutscene')):
                break
            live.pad_done(slot, [SKIP.format(1500 if len(skips) % 2 == 0 else 3000), settle(1500, '!cutscene')], timeout=30)
            skips.append(state[:160])
        seen['skips'] = skips

        settled_hits, settled_states = 0, []
        for _ in range(15):
            state = ui_now(slot)
            settled_states.append(state[:200])
            settled_hits = settled_hits + 1 if room_settled(state) else 0
            if settled_hits >= 2:
                break
            time.sleep(2)
        seen['settled_states'] = settled_states[-6:]
        seen['room_state'] = settled_states[-1] if settled_states else ''
        entered = settled_hits >= 1 or ('PrivateRoom' in seen['room_state'] and controllable(seen['room_state']))
        return entered, settled_hits >= 2, seen

    skipped_any = False
    try:
        if cfg['save_check']:
            base_dir = Path(os.environ.get('TITLEBOOT_BASELINE_DIR', str(kitenv.STATE / 'save-baselines' / cfg['baseline'][0])))
            integrity = check_disposable_checkpoints(base_dir, (save_s0['folder'], save_s1['folder']))
            report['checkpoint_integrity'] = integrity
            for folder, info in integrity.items():
                live.require(f'checkpoint_loadable_{folder}', info.get('loadable', False))

        live.setup(configure, baseline=tuple(cfg['baseline']), launch=False)
        # Settle the first loading screen before a second Steam ticket is requested.
        for slot in (1, 0):
            ds(slot, 'launch')
            world = live.wait_ui(slot, in_world_gameplay, cfg['world_s'])
            report[f'world_ui_s{slot}'] = (world or ui_now(slot))[:240]
            live.require(f'in_world_s{slot}', bool(world))
        # The default config without story_shared: the shared title flow and its gate stay off.
        for slot in (0, 1):
            text = log(slot)
            check(f'title_flow_default_off_s{slot}', 'TITLEFLOW on:' not in text and 'TITLEFLOW Continue/Load gate detour installed' not in text)

        # ---- 1. Named-save startup acceptance (actual load evidence) ------------------------------------------------
        if 'named_save' in parts:
            ns_report = {}
            for slot, target, other in ((0, save_s0, save_s1), (1, save_s1, save_s0)):
                parsed = parse_auto_load_log(log(slot))
                place = read_porter_place(slot)
                verdict = judge_place(place, target['place'], other=other['place'],
                                      radius_m=cfg['radius_m'], height_m=cfg['height_m'])
                ns_report[f's{slot}'] = dict(
                    folder=target['folder'],
                    expected_spec=[target['save_type'], target['save_index']],
                    log=parsed,
                    place=verdict,
                )
                check(f'auto_load_spec_s{slot}', parsed['spec'] == (target['save_type'], target['save_index']))
                check(f'auto_load_not_ignored_s{slot}', not parsed['ignored'])
                check(f'auto_load_asked_s{slot}', parsed['asked'])
                check(f'auto_load_place_s{slot}', verdict['ok'])
                check(f'auto_load_distinguished_s{slot}', verdict['distinguished'])
            report['named_save'] = ns_report

        # ---- 2. Boot-logo skip acceptance (apply-on vs apply-off control) -------------------------------------------
        if 'logo_skip' in parts:
            ls = judge_logo_skip(log(0), log(1))
            report['logo_skip'] = ls
            check('skip_logos_installed_s0', ls['installed_on'])
            check('skip_logos_absent_apply_off_s1', ls['absent_off'])
            check('logo_skip_native_applied', ls['native_skip_applied'])
            if ls['ui_observable']:
                check('logo_skip_apply_off_saw_splash', True)
            else:
                skipped_any = True
                live.skip('logo_skip_apply_off_ui_compare', ls['skip_reason'])

        # ---- 3. Private-room wake acceptance (reused room-entry staging + fail-closed pinned room ID gate) ----------
        if 'room_wake' in parts:
            room_slot = 1
            entered, settled_twice, staging = enter_room_normal(room_slot)
            before_ui = ui_now(room_slot)
            before_state = read_roomexit_state(room_slot) if entered else parse_roomexit_state('')
            allowed, gate_code, gate_reason = room_wake_gate(cfg['pinned_room_id'], entered, settled_twice, before_state)

            rw = dict(
                slot=room_slot,
                save=save_s1['folder'],
                pinned_room_id=cfg['pinned_room_id'],
                staging=staging,
                entered=entered,
                settled_twice=settled_twice,
                before_ui=before_ui[:240],
                before_state=before_state,
                before_record=(before_state or {}).get('room_record'),
                gate=dict(allowed=allowed, code=gate_code, reason=gate_reason),
                writes_performed=False,
                verified=False,
            )
            report['room_wake'] = rw
            check('room_entry_terminal_opened', bool(staging.get('terminal_open')))
            check('room_entry_settled', bool(entered and settled_twice))

            if not allowed:
                # Fail closed BEFORE any write (`roomwake` is NEVER sent).
                rw['missing_prerequisite'] = gate_reason
                if gate_code == 'pinned_room_id_mismatch':
                    check('roomwake_pinned_id_matches_live', False)
                else:
                    if gate_code == 'already_awake_and_active':
                        rw['idempotent_already_awake'] = True
                    skipped_any = True
                    live.skip('room_wake', gate_reason)
            else:
                check('roomwake_pinned_id_matches_live', True)
                room_id = cfg['pinned_room_id']
                mark = len(log(room_slot))
                rw['writes_performed'] = True
                ds(room_slot, 'cmd', 'puppet.cargo', 'roomwake', str(room_id))
                until(lambda: re.search(r'^ROOM roomwake\b', log(room_slot)[mark:], re.M), 15, .5)
                receipt = parse_roomwake_receipt(log(room_slot)[mark:], room_id)
                rw['receipt'] = receipt
                live.require('roomwake_called', receipt['called'] and not receipt['refused'] and not receipt['differs'])

                # Wait for a real side effect: the exact record's wake bit/mode changed, the room was left with a
                # flow/listener change, or settled open-world gameplay was reached. The record is polled read-only
                # even while the UI still shows the settled room (an idempotent no-op never passes).
                def woke():
                    u = ui_now(room_slot)
                    st = read_roomexit_state(room_slot)
                    ev = judge_room_wake_evidence(before_ui, u, before_state, st, receipt)
                    if ev['wake_evidence']:
                        return u or 'UI state: unknown'
                    return None

                after_ui = until(woke, cfg['wake_s'], 1.5) or ui_now(room_slot)
                after_state = read_roomexit_state(room_slot)
                evidence = judge_room_wake_evidence(before_ui, after_ui, before_state, after_state, receipt)
                rw['after_ui'] = (after_ui or '')[:240]
                rw['after_state'] = after_state
                rw['after_record'] = (after_state or {}).get('room_record')
                rw['evidence'] = evidence
                rw['verified'] = evidence['ok']
                check('roomwake_actual_wake_or_exit', evidence['wake_evidence'])
                check('roomwake_verified', evidence['ok'])

        check('alive', live.alive())
        report['outcome'] = ('skipped' if skipped_any else 'passed') if live.ok else 'failed'
    except (Exception, SystemExit, KeyboardInterrupt):
        live.ok = False
        report['outcome'] = 'failed'
        report['error'] = traceback.format_exc()[-1200:]
    finally:
        runtime.cleanup(mods, originals, check)
        live.finish()


if __name__ == '__main__':
    entry('titleboot', __doc__, __file__, extra=plan_extra)
    run()
