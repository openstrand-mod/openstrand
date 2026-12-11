#!/usr/bin/env python3
"""B10 acceptance: the group's difficulty match and a bounded subtitle observe-only capture (docs/reference/features/
setting-match.md, docs/reference/features/subtitle-relay.md).

Usage:
  settingmatch_smoke.py TAG [--dry|--plan]                                              (`dskit smoke settingmatch TAG`)
  SETTINGMATCH_MODE=different SETTINGMATCH_STAGE=ui settingmatch_smoke.py TAG [--dry]   (cold different-difficulty fixture)

Two group-play copies on one loopback openstrand-server (friends rules), `setting_match` and `subtitle_relay` on, the
subtitles' apply switch **off** in both. They load normally: `auto_continue` on, the game's own Continue and load, then
ordinary gameplay. Nothing in the scenario writes raw game memory, calls a native difficulty setter, edits a save file
or posts synthetic server events as live proof; the only server writes are the mods' own `setting`/`subtitle` events.

Difficulty is read from each process by the read-only `settingmatch_read.py` (the same two paths the mod reads:
the forced override at 0x147BF83C0 +0x614/+0x615, else the profile byte table at 0x147BE6A48 +0x300, difficulty byte 6).

Default mode (`SETTINGMATCH_STAGE=off`) preserves the equal-mode control and drives no menu:
  different  the two copies' native values differ (the default when they do). Each log must say
             `SETTINGS setting 1 differs in the group (here N): NAME=M (a warning only: nobody is refused)` naming the
             other copy, its value and its own value; each `GET /coop/events` answer must carry the other player's fresh
             `setting` event (kind setting, key 1, the other value, that player's party and name, own false). A run with
             `SETTINGMATCH_MODE=different` and `SETTINGMATCH_STAGE=off` that finds equal values ends as a documented
             skip naming the exact missing proof (a `--per-slot` save pair, or `SETTINGMATCH_STAGE=ui`).
  same       both native values are equal (the default when they are). The mods still say `setting` events to the
             server, each game receives the other's fresh event, and no `SETTINGS ... differs` line appears in either
             log for the run's bounded observation. This is the same-difficulty control.

Guarded optional UI staging (`SETTINGMATCH_STAGE=ui`, cold group baseline only, off by default):
  Changes one disposable slot's difficulty (`SETTINGMATCH_STAGE_SLOT`, default `1`) through the game's own positively
  identified UI labels (`settingmatch_ui.py`: Cuff Links `TAB`+`A` or PauseMenu `ESC` -> exact `System` -> exact
  `Options` -> optional exact `Game Settings` -> exact `Game Difficulty` -> `RIGHT`/`LEFT` or `ENTER` sub-list to target
  difficulty -> confirm only a positively identified safe difficulty/apply dialog -> `ESC` back to gameplay, waiting out
  any reload), then re-reads BOTH copies with `settingmatch_read.py` and runs the `different` acceptance checks on both
  warning values and current authenticated peer events (verifying the peer event's value and newer server stamp).
  Every step fails closed: if the menu does not open, a label is missing, focus wraps, a dialog is a refusal/destructive/
  unrecognized, forced override masks the profile, or the native read stays unchanged, the smoke backs out cleanly and
  ends as a documented skip (`outcome: skipped`, `live_verified: false`) recording the exact missing path or checkpoint
  and every observed `UI state:` line.

`SETTINGMATCH_MODE=auto` chooses the mode the read values call for; `SETTINGMATCH_DIFFICULTY_S0`/`_S1` pin the loaded
saves' initial native difficulty and turn a wrong read into a skip, never a guessed write. `SETTINGMATCH_STAGE_TARGET`
(0..4, optional) pins the staged difficulty of `SETTINGMATCH_STAGE_SLOT`; when empty, an adjacent valid difficulty
different from initial and peer is chosen (for `ep3-28h` Normal=2 -> Hard=3). `SETTINGMATCH_SAVE` takes savebase.py
arguments (NAME, or `NAME --per-slot` for two different test saves).

Subtitle evidence is observe-only and bounded (`SETTINGMATCH_SUBTITLE=observe`, the default; `off` omits it). It waits
for any native cutscene/talk the loaded save plays; it does not drive a story path, open a room or make a movie fact.
With `subtitle_relay_apply` off in both copies, the receiver logs `SUBRELAY would show (subtitle_relay_apply is off):
TEXT` and no `SUBRELAY NAME shown: TEXT` line. The report records the server's `subtitle` events, the would-show lines
and the shown lines and the exact gap: the number of native lines the receiver did not replay. When no native subtitle
is captured in the window, the item is a skip naming that proof; the smoke does not claim it.

No gameplay mutation by the feature is checked as: the difficulty and its whole read source (forced flag/value or profile
byte) unchanged before and after the observation (after any optional UI staging completes), no `SETTINGS` refusal line,
both games alive, and the standard ending's real-save comparison and slot verification. The feature itself only reads
memory and posts events.

The whole run is bounded and ends with the standard checked ending (stop by recorded identity, configs restored, fault
records, real saves compared, both slots verified, ep1 restored).
"""
import json
import os
import re
import sys
import time
import traceback

from feature_smoke import entry
from settingmatch_ui import (
    DIFFICULTY_LABELS,
    default_target,
    dialog_button_kind,
    dialog_intent,
    displayed_difficulty,
    is_difficulty_choice_row,
    is_difficulty_row,
    is_game_settings_row,
    is_options_row,
    is_system_row,
    parse_ui,
    stage_plan,
)

BASELINE_RE = re.compile(r'[A-Za-z0-9][A-Za-z0-9_.-]{0,63}')
PORT = 48091
SETTING_KEY = 1
DIFFICULTY_MOST = 4
MODES = ('auto', 'different', 'same')
SUB_MODES = ('observe', 'off')
STAGE_MODES = ('off', 'ui')
STAGE_ROUTES = ('cuff', 'pause')
SETTING_WARN = re.compile(r'^SETTINGS setting (?P<key>\d+) differs in the group \(here (?P<here>\d+)\):'
                          r'(?P<entries>.*?) \(a warning only: nobody is refused\)$', re.M)
SETTING_ENTRY = re.compile(r'([^=]+)=(\d+)')
SETTING_REFUSAL = re.compile(r'^SETTINGS\b(?!.*\bnobody is refused\b).*\brefus', re.M | re.I)
SUB_ON = re.compile(r'^SUBRELAY on: (?P<what>.*)$', re.M)
SUB_UNAVAILABLE = re.compile(r'^SUBRELAY unavailable: ?(?P<why>.*)$', re.M)
SUB_WOULD = re.compile(r'^SUBRELAY would show \(subtitle_relay_apply is off\): (?P<text>.*)$', re.M)
SUB_SHOWN = re.compile(r'^SUBRELAY (?P<who>.+?) shown: (?P<text>.*)$', re.M)


def parse_baseline(text):
    """savebase.py arguments for one baseline: NAME, or NAME --per-slot."""
    parts = str(text or '').split()
    if len(parts) == 1 and BASELINE_RE.fullmatch(parts[0]):
        return [parts[0]]
    if len(parts) == 2 and parts[1] == '--per-slot' and BASELINE_RE.fullmatch(parts[0]):
        return [parts[0], '--per-slot']
    raise ValueError('SETTINGMATCH_SAVE: NAME, or NAME --per-slot (letters, digits, underscore, dot or dash)')


def _difficulty_value(name, text):
    if text in (None, ''):
        return None
    try:
        value = int(text)
    except (TypeError, ValueError):
        raise ValueError(f'{name} must be a whole number 0..4')
    if not 0 <= value <= DIFFICULTY_MOST:
        raise ValueError(f'{name} must be 0..4')
    return value


def settings(env=os.environ):
    """The scenario's inputs and waits from the environment; invalid values are refused before any live action."""
    mode = str(env.get('SETTINGMATCH_MODE', 'auto')).strip().lower()
    if mode not in MODES:
        raise ValueError('SETTINGMATCH_MODE: auto, different or same')
    sub_mode = str(env.get('SETTINGMATCH_SUBTITLE', 'observe')).strip().lower()
    if sub_mode not in SUB_MODES:
        raise ValueError('SETTINGMATCH_SUBTITLE: observe or off')
    stage = str(env.get('SETTINGMATCH_STAGE', 'off')).strip().lower()
    if stage not in STAGE_MODES:
        raise ValueError('SETTINGMATCH_STAGE: off or ui')
    if stage == 'ui' and mode == 'same':
        raise ValueError('SETTINGMATCH_STAGE=ui cannot be combined with SETTINGMATCH_MODE=same')
    stage_route = str(env.get('SETTINGMATCH_STAGE_ROUTE', 'cuff')).strip().lower()
    if stage_route not in STAGE_ROUTES:
        raise ValueError('SETTINGMATCH_STAGE_ROUTE: cuff or pause')
    stage_horizontal = str(env.get('SETTINGMATCH_STAGE_HORIZONTAL', 'keyboard')).strip().lower()
    if stage_horizontal not in ('keyboard', 'dpad'):
        raise ValueError('SETTINGMATCH_STAGE_HORIZONTAL: keyboard or dpad')
    try:
        stage_slot = int(env.get('SETTINGMATCH_STAGE_SLOT', '1'))
    except (TypeError, ValueError):
        raise ValueError('SETTINGMATCH_STAGE_SLOT must be 0 or 1')
    if stage_slot not in (0, 1):
        raise ValueError('SETTINGMATCH_STAGE_SLOT must be 0 or 1')
    stage_target = _difficulty_value('SETTINGMATCH_STAGE_TARGET', env.get('SETTINGMATCH_STAGE_TARGET'))
    baseline = parse_baseline(env.get('SETTINGMATCH_SAVE', 'ep3-28h'))
    expected = {slot: _difficulty_value(f'SETTINGMATCH_DIFFICULTY_S{slot}', env.get(f'SETTINGMATCH_DIFFICULTY_S{slot}'))
                for slot in (0, 1)}
    try:
        world_wait = float(env.get('SETTINGMATCH_WORLD_WAIT_S', '300'))
        read_wait = float(env.get('SETTINGMATCH_READ_WAIT_S', '60'))
        warn_wait = float(env.get('SETTINGMATCH_WARN_WAIT_S', '75'))
        same_wait = float(env.get('SETTINGMATCH_SAME_WAIT_S', '12'))
        subtitle_wait = float(env.get('SETTINGMATCH_SUBTITLE_WAIT_S', '20'))
        fresh_s = int(env.get('SETTINGMATCH_FRESH_S', '15'))
        stage_step_s = float(env.get('SETTINGMATCH_STAGE_STEP_S', '20'))
        stage_scan_max = int(env.get('SETTINGMATCH_STAGE_SCAN_MAX', '16'))
    except (TypeError, ValueError):
        raise ValueError('SETTINGMATCH waits, FRESH_S and STAGE_SCAN_MAX must be numbers')
    for name, value, low, high in (('WORLD_WAIT_S', world_wait, 30, 900), ('READ_WAIT_S', read_wait, 5, 300),
                                   ('WARN_WAIT_S', warn_wait, 5, 180), ('SAME_WAIT_S', same_wait, 3, 120),
                                   ('SUBTITLE_WAIT_S', subtitle_wait, 3, 180), ('FRESH_S', fresh_s, 1, 120),
                                   ('STAGE_STEP_S', stage_step_s, 3, 120), ('STAGE_SCAN_MAX', stage_scan_max, 4, 32)):
        if not low <= value <= high:
            raise ValueError(f'SETTINGMATCH_{name} must be {low}..{high}')
    return dict(mode=mode, subtitle=sub_mode, baseline=baseline, expected=expected,
                stage=stage, stage_slot=stage_slot, stage_target=stage_target, stage_route=stage_route,
                stage_horizontal=stage_horizontal,
                stage_step_s=stage_step_s, stage_scan_max=stage_scan_max,
                world_wait_s=world_wait, read_wait_s=read_wait, warn_wait_s=warn_wait, same_wait_s=same_wait,
                subtitle_wait_s=subtitle_wait, fresh_s=fresh_s)


def plan_extra():
    s = settings()
    staged = s['stage'] == 'ui'
    staging = (
        dict(enabled=True, mode='ui', slot=f's{s["stage_slot"]}', route=s['stage_route'],
             horizontal=s['stage_horizontal'],
             target=s['stage_target'],
             target_label=DIFFICULTY_LABELS[s['stage_target']] if s['stage_target'] is not None else None,
             cold_only=True, raw_writes=False, synthetic_events=False,
             stages=stage_plan(s['stage_slot'], s['stage_route'], s['stage_target']))
        if staged else dict(enabled=False, mode='off')
    )
    steps = [
        'both: load one test save normally (auto_continue) on one loopback server with setting_match and '
        'subtitle_relay on, subtitle_relay_apply off; no raw memory write and no synthetic server event',
        'both: read the initial native difficulty and its source with settingmatch_read.py',
    ]
    if staged:
        steps.append(
            f'stage (s{s["stage_slot"]}, {s["stage_route"]}, cold only): change one disposable slot difficulty through '
            'positively identified UI labels (System -> Options -> Game Settings -> Game Difficulty -> target -> safe '
            'confirm if shown -> gameplay), then re-read both slots with settingmatch_read.py; fail closed as a '
            'documented skip proving the exact missing path or checkpoint if any label, dialog or readback is missing'
        )
    steps.extend([
        'different: require the two values differ; else a read-only capture and the exact missing proof (two '
        'saves whose native difficulty differs, or SETTINGMATCH_STAGE=ui on the cold group baseline)',
        'different: each log says SETTINGS setting 1 differs in the group (here N): NAME=M (a warning only: '
        'nobody is refused), naming the other copy and its current value',
        'different: each token-authenticated GET /coop/events carries the other player\'s current fresh setting event '
        '(party, name, key 1, the other value, own false, newer stamp after staging); each view reports its own party',
        'same: the values are equal; both games still relay setting events and neither log says differs',
        'both: read the difficulty and its whole source again after observation; they must be unchanged; no SETTINGS refusal',
        'optional (subtitle observe): wait for a native cutscene/talk the save plays; with apply off the '
        'receiver logs would-show lines and never a shown line; record the server events and the exact gap '
        'to native replay, or skip with the exact missing proof',
        'ending: stop, configs restored, fault records, real saves compared, both slots verified, ep1 restored',
    ])
    findings = [
        'native difficulty and read source for each copy (before and after staging when enabled)',
        'the exact SETTINGS warning line in each copy when the values differ (or none when equal)',
        'the current fresh token-authenticated setting event each copy receives (party, name, value, age, stamp, own)',
        'difficulty and source unchanged before and after the observation (the feature changes no setting)',
        'subtitle: server events, would-show lines, shown lines (zero with apply off) and the exact '
        'gap to native replay, or the exact missing native cutscene/talk proof',
    ]
    if staged:
        findings.append('guarded UI staging trace: every observed UI state, scanned labels, matched difficulty and '
                        'readback, or the exact missing UI path/checkpoint proof')
    else:
        findings.append('no setting route is driven by default: an existing save pair, a read-only capture, or '
                        'opt-in SETTINGMATCH_STAGE=ui is used instead')
    return dict(settings=s, writes_game=False, live_verified=False, copies=2, baseline=' '.join(s['baseline']),
                mode=s['mode'], subtitle=s['subtitle'], staging=staging,
                expected_difficulty={f's{slot}': value for slot, value in s['expected'].items() if value is not None},
                reads=['settingmatch_read.py: the forced override (0x7bf83c0 +0x614/+0x615) else the profile byte '
                       'table (0x7be6a48, +0x300 qword, byte 6), read-only; no raw write of any kind'],
                steps=steps, findings=findings)


def warnings(text, key=SETTING_KEY):
    """Every SETTINGS warning line of one mod log, oldest first: key, this game's value and the named peers."""
    out = []
    for match in SETTING_WARN.finditer(text or ''):
        if int(match.group('key')) != key:
            continue
        entries = [dict(name=name.strip(), value=int(value)) for name, value in SETTING_ENTRY.findall(match.group('entries'))]
        out.append(dict(key=int(match.group('key')), here=int(match.group('here')), entries=entries, line=match.group(0)))
    return out


def warning_for(text, name, value, key=SETTING_KEY):
    """The newest warning line naming NAME at VALUE, or None."""
    rows = [row for row in warnings(text, key) if any(e['name'] == name and e['value'] == value for e in row['entries'])]
    return rows[-1] if rows else None


def warning_named(text, name, key=SETTING_KEY):
    """Whether any warning line names NAME (used to prove a peer is not warned about itself)."""
    return any(any(e['name'] == name for e in row['entries']) for row in warnings(text, key))


def setting_event(view, key=SETTING_KEY):
    """The newest peer setting event in one GET /coop/events answer, or None."""
    rows = [event for event in (view.get('events') or [])
            if event.get('kind') == 'setting' and event.get('key') == key]
    return max(rows, key=lambda event: event.get('stamp', 0)) if rows else None


def event_admission(view, name, value, fresh_s, key=SETTING_KEY, min_stamp=None):
    """The other player's setting event is current, fresh, authenticated as that player and carries VALUE."""
    event = setting_event(view, key)
    if event is None:
        return dict(ok=False, why='the server hands this token no setting event from the other copy', event=None)
    why = []
    if event.get('value') != value:
        why.append(f'value {event.get("value")} is not the other player\'s {value}')
    party = event.get('party')
    if not isinstance(party, int) or party <= 0:
        why.append('no party')
    if isinstance(view.get('you'), int) and party == view.get('you'):
        why.append('the event is this token\'s own party')
    if event.get('own'):
        why.append('the event is marked own')
    if event.get('name') != name:
        why.append(f'name {event.get("name")!r} is not {name!r}')
    age = event.get('age')
    if not isinstance(age, (int, float)) or age < 0 or age > fresh_s:
        why.append(f'age {age} s is outside 0..{fresh_s} s')
    if min_stamp is not None:
        stamp = event.get('stamp')
        if not isinstance(stamp, int) or stamp <= min_stamp:
            why.append(f'stamp {stamp} is not newer than pre-stage stamp {min_stamp}')
    return dict(ok=not why, why='; '.join(why), event=event)


def subrelay_state(text):
    """The newest SUBRELAY readiness line: on with its detail, unavailable with the reason, or None."""
    on = SUB_ON.findall(text or '')
    unavailable = SUB_UNAVAILABLE.findall(text or '')
    if not on and not unavailable:
        return None
    if on and (not unavailable or text.rfind(on[-1]) > text.rfind(unavailable[-1])):
        return dict(kind='on', detail=on[-1].strip(), line=f'SUBRELAY on: {on[-1].strip()}')
    return dict(kind='unavailable', detail=unavailable[-1].strip(), line=f'SUBRELAY unavailable: {unavailable[-1].strip()}')


def would_show(text):
    """The receiver's would-show lines (apply off), oldest first."""
    return [match.group(0) for match in SUB_WOULD.finditer(text or '')]


def shown_lines(text):
    """The lines this game says it showed through the native request, oldest first."""
    return [match.group(0) for match in SUB_SHOWN.finditer(text or '')]


def subtitle_events(view):
    """The peer subtitle show events in one GET /coop/events answer."""
    return [event for event in (view.get('events') or [])
            if event.get('kind') == 'subtitle' and event.get('value') == 1]


def subtitle_admission(view, fresh_s):
    """Whether one subtitle event a view carries is a valid, fresh line from another player."""
    rows = subtitle_events(view)
    if not rows:
        return dict(ok=False, why='no subtitle show event', event=None)
    event = max(rows, key=lambda row: row.get('stamp', 0))
    why = []
    if not isinstance(event.get('key'), int) or event['key'] < 1:
        why.append('no line key')
    if not event.get('text'):
        why.append('no text')
    data = event.get('data')
    if not isinstance(data, list) or len(data) != 4:
        why.append('the four-word data is not present')
    party = event.get('party')
    if not isinstance(party, int) or party <= 0:
        why.append('no party')
    if isinstance(view.get('you'), int) and party == view.get('you'):
        why.append('the event is this token\'s own party')
    if event.get('own'):
        why.append('the event is marked own')
    if not event.get('name'):
        why.append('no speaker player name')
    age = event.get('age')
    if not isinstance(age, (int, float)) or age < 0 or age > fresh_s:
        why.append(f'age {age} s is outside 0..{fresh_s} s')
    return dict(ok=not why, why='; '.join(why), event=event)


class SkipPremise(Exception):
    def __init__(self, kind, why, evidence=None):
        self.kind, self.evidence = kind, evidence or {}
        super().__init__(why)


def run():
    tag = sys.argv[1]
    s = settings()
    from group_live import Live, NAMES, shown_pattern, until
    live = Live('settingmatch', tag, PORT)
    if s['stage'] == 'ui' and live.warm:
        raise SystemExit('settingmatch: SETTINGMATCH_STAGE=ui must run cold (it changes one disposable slot\'s '
                         'difficulty on the cold group baseline)')
    runtime, mods, originals = live.runtime, live.mods, live.originals
    check, report = live.check, live.report
    report.update(settings=s, mode=s['mode'], subtitle=s['subtitle'], stage=s['stage'])
    texts = {0: '', 1: ''}
    skipped = None
    peer = {0: 1, 1: 0}

    def configure(c, slot):
        # The run's own config. Nothing here writes a setting: the mod only reads the difficulty and posts events.
        c.update(setting_match=True, subtitle_relay=True, subtitle_relay_apply=False, auto_continue=True)

    def pump(slot):
        texts[slot] = live.log(slot)
        return texts[slot]

    def wait_log(slot, predicate, seconds, step=.5):
        def ask():
            pump(slot)
            return predicate(texts[slot])
        return until(ask, seconds, step)

    def read_difficulty(slot):
        data = runtime.reader(slot, 'settingmatch_read.py')
        bucket = report.setdefault('reads', {}).setdefault(f's{slot}', [])
        bucket.append(data)
        del bucket[:-20]
        return data

    captured_sub_events = {0: [], 1: []}
    captured_sub_seen = {0: set(), 1: set()}
    captured_sub_admission = {0: None, 1: None}

    def capture_subtitles(slot, view):
        rows = subtitle_events(view)
        if not rows:
            return
        for event in rows:
            ident = (event.get('party'), event.get('key'), event.get('stamp'))
            if ident not in captured_sub_seen[slot]:
                captured_sub_seen[slot].add(ident)
                captured_sub_events[slot].append(event)
        row = subtitle_admission(view, s['fresh_s'])
        if row['ok'] or captured_sub_admission[slot] is None or not captured_sub_admission[slot]['ok']:
            captured_sub_admission[slot] = row

    def read_views():
        out = {}
        for slot in (0, 1):
            try:
                out[slot] = live.http('GET', '/coop/events', token=live.tokens[slot], header='X-Coop-Token')
                capture_subtitles(slot, out[slot])
            except Exception as error:
                out[slot] = dict(error=repr(error)[-300:], events=[], on=False)
        return out

    def source(doc):
        """The whole setting read the feature makes: value, source and both raw paths (the no-mutation comparison)."""
        return {key: (doc or {}).get(key) for key in ('difficulty', 'source', 'forced', 'profile')}

    def both_texts():
        for slot in (0, 1):
            pump(slot)
        return texts[0], texts[1]

    def evidence():
        return dict(
            native=report.get('native'),
            staging=report.get('staging'),
            settings={f's{slot}': dict(difficulty=(report.get('native') or {}).get(f's{slot}'),
                                       warnings=warnings(texts[slot]), subrelay=subrelay_state(texts[slot]),
                                       lines=[line for line in texts[slot].splitlines()
                                              if line.startswith(('SETTINGS', 'SUBRELAY'))][-20:])
                      for slot in (0, 1)},
            server=report.get('server'))

    def stage_ui_difficulty(before_docs, initial_values):
        """Guarded optional UI staging: change one disposable slot's difficulty through positively identified UI labels.

        Never writes raw memory, never calls a native setter, never posts synthetic server events. Fails closed as
        SkipPremise naming the exact missing path, label, dialog or checkpoint state if any step cannot be proven.
        """
        slot = s['stage_slot']
        other = peer[slot]
        route = s['stage_route']
        step_s = s['stage_step_s']
        scan_max = s['stage_scan_max']

        requested_target = s['stage_target']
        if requested_target is not None:
            if requested_target == initial_values[other]:
                rec = dict(enabled=True, mode='ui', slot=f's{slot}', route=route, target=requested_target,
                           target_label=DIFFICULTY_LABELS[requested_target], initial=dict(initial_values),
                           changed=False, skip_kind='stage_target_matches_peer',
                           missing=f'target difficulty different from peer s{other} ({initial_values[other]})')
                report['staging'] = rec
                raise SkipPremise('stage_target_matches_peer',
                                  f'SETTINGMATCH_STAGE_TARGET={requested_target} matches untouched peer s{other} '
                                  f'({initial_values[other]}); choose a target different from the peer', evidence())
            if requested_target == initial_values[slot]:
                rec = dict(enabled=True, mode='ui', slot=f's{slot}', route=route, target=requested_target,
                           target_label=DIFFICULTY_LABELS[requested_target], initial=dict(initial_values),
                           changed=False, skipped_walk='already_at_target')
                report['staging'] = rec
                return before_docs, dict(initial_values), {0: 0, 1: 0}, {}
            target = requested_target
        else:
            if initial_values[0] != initial_values[1]:
                rec = dict(enabled=True, mode='ui', slot=f's{slot}', route=route, initial=dict(initial_values),
                           changed=False, skipped_walk='already_different')
                report['staging'] = rec
                return before_docs, dict(initial_values), {0: 0, 1: 0}, {}
            target = default_target(initial_values[slot], initial_values[other])

        # A forced override masks profile byte 6, so the Options menu cannot change the value the reader sees.
        # Skip before sending any input: it is never ambiguity about the menu, it is the wrong read source.
        if before_docs[slot].get('source') == 'forced':
            rec = dict(enabled=True, mode='ui', slot=f's{slot}', route=route, target=target,
                       target_label=DIFFICULTY_LABELS[target], initial=dict(initial_values),
                       changed=False, skip_kind='stage_forced_override',
                       missing='profile-backed native difficulty (forced override is active)')
            report['staging'] = rec
            raise SkipPremise('stage_forced_override',
                              f's{slot} reads difficulty {initial_values[slot]} from the forced override '
                              '(0x7bf83c0 +0x614/+0x615), which masks profile byte 6; changing the Options menu '
                              'cannot alter a forced difficulty', evidence())

        rec = dict(enabled=True, mode='ui', slot=f's{slot}', route=route, target=target,
                   target_label=DIFFICULTY_LABELS[target], initial=dict(initial_values),
                   steps=[], scanned={}, changed=False)
        report['staging'] = rec

        def note_step(step, state='', **extra):
            entry_rec = dict(step=step)
            if state:
                entry_rec['ui'] = state[:500]
                rec['last_ui'] = state[:500]
            entry_rec.update(extra)
            rec['steps'].append(entry_rec)
            del rec['steps'][:-80]

        def read_ui():
            try:
                line = live.ui(slot, timeout=8) or ''
            except Exception as error:
                line = ''
                note_step('ui_read_error', error=repr(error)[-200:])
            return line, parse_ui(line)

        def send_pad(step, lines, timeout=20):
            res = live.pad_done(slot, lines, timeout=timeout)
            note_step(step + '_pad', pad=' '.join(lines), result=(res or '')[:160])
            if not res or res.startswith('no PAD') or 'FAILED' in res or 'refused' in res:
                live.check('stage_pad_ok', False)
                raise RuntimeError(f'staging pad failed at {step}: {res}')
            return res

        def wait_for(predicate, timeout=None):
            got = live.wait_ui(slot, lambda line: (u := parse_ui(line)) is not None and predicate(u),
                               step_s if timeout is None else timeout)
            if got:
                return got, parse_ui(got)
            return read_ui()

        def safe_abort_cleanup():
            for i in range(6):
                _, cur = read_ui()
                if cur is None or cur.in_gameplay or cur.on_title or cur.loading or cur.dialog_open:
                    break
                if not cur.in_settings_shell:
                    break
                try:
                    live.pad_done(slot, ['tap ESC 150', 'wait 800'], timeout=12)
                except Exception:
                    break

        def skip_stage(kind, why, missing):
            line, _ = read_ui()
            note_step('skipped_' + kind, line, why=why, missing=missing)
            rec['skip_kind'], rec['skip_why'], rec['missing'] = kind, why, missing
            safe_abort_cleanup()
            raise SkipPremise(kind, why, evidence())

        def confirm_dialog(step, ui, after_pred):
            intent = dialog_intent(ui)
            note_step(step, ui.raw, intent=intent, dialog=ui.dialog_name, dialog_text=ui.dialog_text)
            if intent == 'refusal':
                skip_stage('stage_difficulty_locked',
                           f'the game refused to change difficulty on this checkpoint: {ui.dialog_text or ui.focus_text!r}',
                           'a checkpoint or gameplay state where Game Difficulty can be changed')
            if intent != 'confirm_difficulty':
                skip_stage('stage_unexpected_dialog',
                           f'unexpected {intent} dialog during difficulty staging: {ui.dialog_text or ui.focus_text!r}',
                           'a positively identified difficulty/apply confirmation dialog')
            cur = ui
            for move in range(3):
                btn = dialog_button_kind(cur)
                note_step(f'{step}_button_{move}', cur.raw, button=btn)
                if btn == 'ok':
                    prev = cur
                    send_pad(f'{step}_ok', ['tap ENTER', 'wait 800'])
                    line, nxt = wait_for(lambda u, prev=prev: u.identity != prev.identity and after_pred(u))
                    if nxt is None or not after_pred(nxt):
                        skip_stage('stage_dialog_confirm_failed',
                                   f'confirmation dialog did not close after pressing OK (last UI: {line!r})',
                                   'dialog dismissal after confirming difficulty change')
                    note_step(f'{step}_confirmed', line)
                    return nxt
                if btn == 'cancel' and move < 2:
                    prev = cur
                    send_pad(f'{step}_left_{move + 1}', ['tap LEFT 150', 'wait 400'])
                    line, nxt = wait_for(lambda u, prev=prev: u.dialog_open and u.identity != prev.identity,
                                         min(step_s, 8.0))
                    if nxt is None or nxt.identity == prev.identity or not nxt.dialog_open:
                        skip_stage('stage_dialog_button_unknown',
                                   f'dialog focus did not move off Cancel after LEFT (last UI: {line!r})',
                                   'positively identified OK button in difficulty dialog')
                    cur = nxt
                    continue
                skip_stage('stage_dialog_button_unknown',
                           f'dialog button focus is {btn} (focus={cur.focus_name!r} text={cur.focus_text!r})',
                           'positively identified OK/Cancel dialog button')
            skip_stage('stage_dialog_button_unknown', 'dialog focus stayed on Cancel', 'positively identified OK button')

        def scan_menu(step, ui, match_pred, missing_kind, missing_label, alt_pred=None):
            seen, rows = [], []
            cur = ui
            for idx in range(scan_max + 1):
                if cur is None:
                    rec['scanned'][step] = rows
                    skip_stage(missing_kind, f'UI state became unreadable while scanning for {missing_label!r}',
                               f'readable UI state for {missing_label!r}')
                if cur.on_title:
                    rec['scanned'][step] = rows
                    skip_stage('stage_unexpected_title', f'reached title screen while scanning for {missing_label!r}',
                               f'in-game settings menu with {missing_label!r}')
                if cur.dialog_open:
                    rec['scanned'][step] = rows
                    skip_stage('stage_unexpected_dialog',
                               f'unexpected dialog while scanning for {missing_label!r}: {cur.dialog_text or cur.focus_text!r}',
                               f'unblocked menu row {missing_label!r}')
                if not cur.in_settings_shell:
                    rec['scanned'][step] = rows
                    skip_stage('stage_left_menu', f'left settings menu while scanning for {missing_label!r}: {cur.raw}',
                               f'open settings menu containing {missing_label!r}')
                if not cur.focus_known or not cur.focus_segments:
                    rec['scanned'][step] = rows
                    skip_stage(missing_kind,
                               f'no readable focused label while scanning for {missing_label!r} (focus={cur.focus_name!r} '
                               f'text={cur.focus_text!r})', f'readable menu label {missing_label!r}')
                row_info = dict(step=idx, menu=cur.menu, focus=cur.focus_name, index=cur.focus_index, text=cur.focus_text)
                rows.append(row_info)
                note_step(f'{step}_row_{idx}', cur.raw, focus=cur.focus_text)
                if match_pred(cur):
                    rec['scanned'][step] = rows
                    return 'primary', cur
                if alt_pred is not None and alt_pred(cur):
                    rec['scanned'][step] = rows
                    return 'alt', cur
                if cur.focus_key in seen or idx == scan_max:
                    break
                seen.append(cur.focus_key)
                prev = cur
                send_pad(f'{step}_down_{idx + 1}', ['tap DOWN 150', 'wait 450'])
                line, nxt = wait_for(lambda u, prev=prev: u.identity != prev.identity, min(step_s, 6.0))
                if nxt is None or nxt.identity == prev.identity:
                    break
                cur = nxt
            rec['scanned'][step] = rows
            labels = [r['text'] for r in rows]
            skip_stage(missing_kind,
                       f'positively identified {missing_label!r} label not found after {len(rows)} row(s): {labels}',
                       f'menu entry positively labeled {missing_label!r}')

        # Record log marks and pre-stage server event stamps before changing difficulty.
        both_texts()
        warn_marks = {0: len(texts[0]), 1: len(texts[1])}
        pre_views = read_views()
        pre_stamps = {}
        for k in (0, 1):
            ev = setting_event(pre_views[k])
            if ev is not None and isinstance(ev.get('stamp'), int):
                pre_stamps[k] = ev['stamp']
        rec['pre_stage_stamps'] = {f's{k}': v for k, v in pre_stamps.items()}

        # 1. Open Cuff Links (or PauseMenu) and confirm readable menu focus.
        if route == 'cuff':
            send_pad('open_cuff', ['key TAB 600', 'wait 1500'])
            line, ui = wait_for(lambda u: u.device_menu)
            if ui is None or not ui.device_menu:
                skip_stage('stage_cuff_unavailable',
                           f'Cuff Links did not open after TAB on s{slot} (last UI: {line!r})',
                           'gameplay checkpoint where TAB opens Cuff Links (HandcuffDevice / page 0 DeviceMenu)')
            note_step('cuff_opened', line)
            if not (ui.focus_known and ui.focus_segments and (ui.menu in ('Top', 'System') or is_system_row(ui))):
                send_pad('focus_top_menu', ['tap A 150', 'wait 800'])
                line, ui = wait_for(lambda u: u.device_menu and u.focus_known and bool(u.focus_segments),
                                    min(step_s, 8.0))
                if ui is None or not (ui.device_menu and ui.focus_known and ui.focus_segments):
                    send_pad('focus_top_menu_left', ['tap LEFT 150', 'wait 800'])
                    line, ui = wait_for(lambda u: u.device_menu and u.focus_known and bool(u.focus_segments),
                                        min(step_s, 8.0))
                if ui is None or not (ui.device_menu and ui.focus_known and ui.focus_segments):
                    skip_stage('stage_top_menu_unreadable',
                               f'Cuff Links top menu focus remained unreadable on s{slot} (last UI: {line!r})',
                               'readable Cuff Links top-menu labels (menu=Top focus=lst_itm_top_menu)')
            note_step('top_menu_focused', line)
        else:
            send_pad('open_pause', ['tap ESC 150', 'wait 1200'])
            line, ui = wait_for(lambda u: (u.pause_menu or u.device_menu) and u.focus_known and bool(u.focus_segments))
            if ui is None or not ((ui.pause_menu or ui.device_menu) and ui.focus_known and ui.focus_segments):
                skip_stage('stage_pause_unavailable',
                           f'Pause menu with readable focus did not open after ESC on s{slot} (last UI: {line!r})',
                           'gameplay checkpoint where ESC opens PauseMenu with readable labels')
            note_step('pause_opened', line)

        # 2. Enter positively identified System (unless already on menu=System).
        if not (ui.device_menu and ui.menu == 'System'):
            _, ui = scan_menu('find_system', ui, is_system_row, 'stage_system_label_missing', 'System')
            prev = ui
            send_pad('enter_system', ['tap ENTER', 'wait 1000'])
            line, ui = wait_for(lambda u, prev=prev: u.in_settings_shell and u.identity != prev.identity
                                and not is_system_row(u))
            if ui is None or not ui.in_settings_shell or ui.identity == prev.identity or is_system_row(ui):
                skip_stage('stage_system_enter_failed',
                           f'ENTER on System did not open the System sub-menu (last UI: {line!r})',
                           'System sub-menu after pressing ENTER on System')
            note_step('system_entered', line)

        # 3. Enter positively identified Options.
        _, ui = scan_menu('find_options', ui, is_options_row, 'stage_options_label_missing', 'Options')
        prev = ui
        send_pad('enter_options', ['tap ENTER', 'wait 1000'])
        line, ui = wait_for(lambda u, prev=prev: u.in_settings_shell and u.identity != prev.identity
                            and not is_options_row(u))
        if ui is None or not ui.in_settings_shell or ui.identity == prev.identity or is_options_row(ui):
            skip_stage('stage_options_enter_failed',
                       f'ENTER on Options did not open Options/Config (last UI: {line!r})',
                       'Options (menu=Config) screen after pressing ENTER on Options')
        note_step('options_entered', line)

        # 4. Find Game Difficulty (directly in Config, or inside Game Settings).
        which, ui = scan_menu('find_config', ui, is_difficulty_row, 'stage_difficulty_label_missing',
                              'Game Settings / Game Difficulty', alt_pred=is_game_settings_row)
        if which == 'alt':
            prev = ui
            send_pad('enter_game_settings', ['tap ENTER', 'wait 1000'])
            line, ui = wait_for(lambda u, prev=prev: u.in_settings_shell and u.identity != prev.identity
                                and not is_game_settings_row(u))
            if ui is None or not ui.in_settings_shell or ui.identity == prev.identity or is_game_settings_row(ui):
                skip_stage('stage_game_settings_enter_failed',
                           f'ENTER on Game Settings did not open the Game Settings list (last UI: {line!r})',
                           'Game Settings list containing Game Difficulty')
            note_step('game_settings_entered', line)
            _, ui = scan_menu('find_difficulty', ui, is_difficulty_row, 'stage_difficulty_label_missing',
                              'Game Difficulty')
        note_step('difficulty_row_focused', ui.raw, displayed=displayed_difficulty(ui))

        # 5. Change Game Difficulty to target (inline LEFT/RIGHT, or ENTER sub-list if inline does not move).
        disp_before = displayed_difficulty(ui)
        if disp_before is not None and disp_before != initial_values[slot]:
            skip_stage('stage_displayed_mismatch',
                       f'UI Game Difficulty displays {disp_before} ({DIFFICULTY_LABELS[disp_before]}) while '
                       f'settingmatch_read.py reads {initial_values[slot]}',
                       'consistent UI difficulty label and native difficulty read')

        step_key = 'RIGHT' if target > initial_values[slot] else 'LEFT'
        flipped = False
        seen_disp = {disp_before} if disp_before is not None else set()
        reached_via_sublist = False

        for move in range(5):
            cur_disp = displayed_difficulty(ui)
            if cur_disp == target:
                note_step('difficulty_target_displayed', ui.raw, displayed=cur_disp)
                break
            if cur_disp is not None:
                want_key = 'RIGHT' if target > cur_disp else 'LEFT'
                if flipped:
                    want_key = 'LEFT' if want_key == 'RIGHT' else 'RIGHT'
                step_key = want_key
            prev = ui
            action = 'press' if s['stage_horizontal'] == 'dpad' else 'tap'
            send_pad(f'difficulty_{step_key.lower()}_{move + 1}', [f'{action} {step_key} 150', 'wait 600'])
            line, nxt = wait_for(lambda u, prev=prev: u.identity != prev.identity, min(step_s, 6.0))
            if nxt is None:
                skip_stage('stage_difficulty_control_unresponsive',
                           'UI state became unreadable while changing Game Difficulty',
                           'readable UI state on Game Difficulty')
            if nxt.on_title:
                skip_stage('stage_unexpected_title', 'reached title screen while changing Game Difficulty',
                           'in-game difficulty setting')
            if nxt.dialog_open:
                nxt = confirm_dialog(f'difficulty_dialog_{move + 1}', nxt,
                                     lambda u: not u.dialog_open or u.loading or u.in_gameplay)
                ui = nxt
                if ui.loading or ui.in_gameplay:
                    break
                continue
            if nxt.loading or nxt.in_gameplay:
                ui = nxt
                break
            if nxt.identity != prev.identity:
                new_disp = displayed_difficulty(nxt)
                note_step(f'difficulty_moved_{move + 1}', line, displayed=new_disp)
                if new_disp is not None:
                    if new_disp == target:
                        ui = nxt
                        break
                    if cur_disp is not None and move == 0 and abs(target - new_disp) > abs(target - cur_disp) and not flipped:
                        flipped = True
                    if new_disp in seen_disp:
                        skip_stage('stage_target_unreachable',
                                   f'Game Difficulty wrapped back to {new_disp} ({DIFFICULTY_LABELS[new_disp]}) '
                                   f'without reaching target {target} ({DIFFICULTY_LABELS[target]})',
                                   f'selectable Game Difficulty {target} ({DIFFICULTY_LABELS[target]})')
                    seen_disp.add(new_disp)
                    ui = nxt
                    continue
                ui = nxt
                continue

            # Horizontal key produced no UI identity change: check if native read changed silently, else try ENTER sub-list once.
            try:
                probe_doc = read_difficulty(slot)
            except Exception:
                probe_doc = {}
            if probe_doc.get('difficulty') == target:
                note_step('difficulty_changed_native_inline', line, native=probe_doc.get('difficulty'))
                break
            if move == 0 and not reached_via_sublist:
                reached_via_sublist = True
                send_pad('difficulty_enter', ['tap ENTER', 'wait 800'])
                line, sub_ui = wait_for(lambda u, prev=prev: u.identity != prev.identity, min(step_s, 6.0))
                if sub_ui is None or sub_ui.identity == prev.identity:
                    skip_stage('stage_difficulty_control_unresponsive',
                               f'Game Difficulty row did not respond to {step_key} or ENTER (last UI: {line!r})',
                               'working input control on the Game Difficulty row')
                if sub_ui.dialog_open:
                    ui = confirm_dialog('difficulty_enter_dialog', sub_ui,
                                        lambda u: not u.dialog_open or u.loading or u.in_gameplay)
                    if ui.loading or ui.in_gameplay:
                        break
                    continue
                if is_difficulty_choice_row(sub_ui):
                    _, chosen_ui = scan_menu('find_difficulty_choice', sub_ui,
                                             lambda u: is_difficulty_choice_row(u, target=target),
                                             'stage_target_unreachable', DIFFICULTY_LABELS[target])
                    prev_choice = chosen_ui
                    send_pad('accept_difficulty_choice', ['tap ENTER', 'wait 800'])
                    line, after_choice = wait_for(
                        lambda u, prev=prev_choice: u.identity != prev.identity, min(step_s, 8.0))
                    if after_choice is None:
                        skip_stage('stage_difficulty_control_unresponsive',
                                   f'UI unreadable after selecting {DIFFICULTY_LABELS[target]}',
                                   'difficulty choice confirmation')
                    if after_choice.dialog_open:
                        after_choice = confirm_dialog('difficulty_choice_dialog', after_choice,
                                                      lambda u: not u.dialog_open or u.loading or u.in_gameplay)
                    ui = after_choice
                    break
                skip_stage('stage_difficulty_control_unresponsive',
                           f'ENTER on Game Difficulty opened an unrecognized screen (last UI: {line!r})',
                           f'difficulty choice list with {DIFFICULTY_LABELS[target]!r} or confirmation dialog')
            skip_stage('stage_difficulty_control_unresponsive',
                       f'Game Difficulty stopped responding to {step_key} before reaching {target} '
                       f'({DIFFICULTY_LABELS[target]}) (last UI: {line!r})',
                       f'selectable Game Difficulty {target} ({DIFFICULTY_LABELS[target]})')
        else:
            if displayed_difficulty(ui) != target:
                skip_stage('stage_target_unreachable',
                           f'Game Difficulty did not reach {target} ({DIFFICULTY_LABELS[target]}) within 5 steps '
                           f'(last UI: {ui.raw!r})',
                           f'selectable Game Difficulty {target} ({DIFFICULTY_LABELS[target]})')

        # 6. Exit back to ordinary gameplay (handling any apply/confirm dialog or checkpoint reload).
        for esc_i in range(8):
            line, ui = read_ui()
            if ui is None:
                line, ui = wait_for(lambda u: u.in_gameplay or u.loading or u.in_settings_shell or u.dialog_open,
                                    min(step_s, 8.0))
            if ui is None:
                skip_stage('stage_exit_menu_failed', f'UI unreadable while exiting settings menu (last UI: {line!r})',
                           'return to gameplay world=1')
            if ui.in_gameplay:
                note_step('returned_to_gameplay', ui.raw)
                break
            if ui.on_title:
                skip_stage('stage_unexpected_title', 'reached title screen while exiting Options',
                           'in-world return to gameplay after changing difficulty')
            if ui.loading:
                note_step('reloading_after_difficulty', ui.raw)
                line, loaded = wait_for(lambda u: u.in_gameplay, s['world_wait_s'])
                if loaded is None or not loaded.in_gameplay:
                    skip_stage('stage_reload_timeout',
                               f's{slot} did not return to gameplay within {s["world_wait_s"]} s after difficulty reload '
                               f'(last UI: {line!r})', 'gameplay world=1 after difficulty reload')
                ui = loaded
                note_step('returned_after_reload', ui.raw)
                break
            if ui.dialog_open:
                ui = confirm_dialog(f'exit_dialog_{esc_i + 1}', ui,
                                    lambda u: not u.dialog_open or u.loading or u.in_gameplay)
                continue
            prev = ui
            send_pad(f'exit_esc_{esc_i + 1}', ['tap ESC 150', 'wait 1000'])
            wait_for(lambda u, prev=prev: u.identity != prev.identity or u.in_gameplay or u.loading,
                     min(step_s, 8.0))
        else:
            line, ui = read_ui()
            if ui is None or not ui.in_gameplay:
                skip_stage('stage_exit_menu_failed',
                           f's{slot} did not return to gameplay after 8 ESC presses (last UI: {line!r})',
                           'gameplay world=1 after leaving Options')

        # 7. Re-read BOTH copies' native difficulty via the existing read-only reader.
        staged_docs = {}
        def staged_readable():
            try:
                doc = read_difficulty(slot)
            except Exception:
                return None
            if doc.get('difficulty') is None:
                return None
            staged_docs[slot] = doc
            if int(doc['difficulty']) != initial_values[slot]:
                return doc
            return None
        until(staged_readable, min(s['read_wait_s'], 20.0), 1)
        if slot not in staged_docs:
            try:
                staged_docs[slot] = read_difficulty(slot)
            except Exception as error:
                skip_stage('stage_reread_failed', f'could not re-read s{slot} difficulty after staging: {error}',
                           'readable native difficulty after UI staging')
        def other_readable():
            try:
                doc = read_difficulty(other)
            except Exception:
                return None
            if doc.get('difficulty') is None:
                return None
            staged_docs[other] = doc
            return doc
        live.require(f'difficulty_reread_after_stage_s{other}', bool(until(other_readable, s['read_wait_s'], 1)))
        new_val = staged_docs[slot].get('difficulty')
        other_val = int(staged_docs[other]['difficulty'])
        rec['after_read'] = {
            f's{k}': dict(difficulty=staged_docs[k].get('difficulty'), source=staged_docs[k].get('source'),
                          forced=staged_docs[k].get('forced'), profile=staged_docs[k].get('profile'))
            for k in (0, 1)
        }
        if new_val is None or int(new_val) == initial_values[slot]:
            skip_stage('stage_difficulty_unchanged',
                       f'UI staging reached Game Difficulty (target {target} {DIFFICULTY_LABELS[target]}) and returned '
                       f'to gameplay, but settingmatch_read.py on s{slot} still reads {new_val}',
                       'UI difficulty change persisted to profile byte 6')
        new_val = int(new_val)
        if requested_target is not None and new_val != requested_target:
            skip_stage('stage_target_mismatch',
                       f's{slot} native difficulty changed to {new_val}, expected SETTINGMATCH_STAGE_TARGET={requested_target}',
                       f'native difficulty {requested_target} ({DIFFICULTY_LABELS[requested_target]})')

        live.require('stage_peer_unchanged', other_val == initial_values[other])
        live.check('stage_pad_ok', True)
        live.check('stage_difficulty_changed', new_val != initial_values[slot])
        live.check('stage_native_profile_source', staged_docs[slot].get('source') == 'profile')

        final_values = {slot: new_val, other: other_val}
        rec['changed'] = True
        rec['final'] = dict(final_values)
        min_stamps = {other: pre_stamps[other]} if other in pre_stamps else {}
        return staged_docs, final_values, warn_marks, min_stamps

    try:
        live.setup(configure, baseline=tuple(s['baseline']), launch=False)
        # Launch one after the other; the later copy signs in after the first has loaded, as group_live does.
        for slot in (1, 0):
            live.ds(slot, 'launch')
            pump(slot)
            live.require(f'in_world_s{slot}', 'AUTO in game' in live.ds(slot, 'wait', 'AUTO in game',
                                                                        str(s['world_wait_s'])))
        def shown():
            both_texts()
            return all(re.search(shown_pattern(2), texts[slot]) for slot in (0, 1))
        if '--per-slot' in s['baseline']:
            report['both_shown'] = bool(until(shown, 30))   # per-slot saves may stand apart; server events prove both signed in
        else:
            live.require('both_shown', bool(until(shown, 90)))
        # The exact state the setting is read in: ordinary gameplay, not a title, menu, terminal, pause or load.
        for slot in (0, 1):
            state = live.wait_ui(slot, lambda value: value.startswith('UI state: gameplay') and 'world=1' in value, 60)
            report[f'world_ui_s{slot}'] = (state or '')[:200]
            live.require(f'world_ui_s{slot}', bool(state))

        # The read-only native difficulty, then optional guarded UI staging, then the mode the run can prove.
        before, errors = {}, {}
        for slot in (0, 1):
            def readable(slot=slot):
                try:
                    data = read_difficulty(slot)
                except Exception as error:
                    errors[slot] = repr(error)[-300:]
                    return None
                if data.get('difficulty') is None:
                    errors[slot] = data.get('why') or 'no difficulty read'
                    return None
                before[slot] = data
                return data
            found = until(readable, s['read_wait_s'], 1)
            live.require(f'difficulty_read_s{slot}', bool(found))
        values = {slot: int(before[slot]['difficulty']) for slot in (0, 1)}
        report['native'] = {f's{slot}': dict(difficulty=values[slot], source=before[slot].get('source'),
                                             forced=before[slot].get('forced'), profile=before[slot].get('profile'))
                            for slot in (0, 1)}
        for slot, expected in s['expected'].items():
            if expected is not None and values[slot] != expected:
                raise SkipPremise('native_difficulty_unexpected',
                                  f's{slot} reads {values[slot]}, the run expects {expected}: choose the save pair and the '
                                  'expected values together (SETTINGMATCH_SAVE/SETTINGMATCH_DIFFICULTY_S0/S1)',
                                  evidence())

        warn_marks = {0: 0, 1: 0}
        min_stamps = {}
        if s['stage'] == 'ui':
            report['native_initial'] = dict(report['native'])
            before, values, warn_marks, min_stamps = stage_ui_difficulty(before, values)
            report['native'] = {f's{slot}': dict(difficulty=values[slot], source=before[slot].get('source'),
                                                 forced=before[slot].get('forced'), profile=before[slot].get('profile'))
                                for slot in (0, 1)}

        requested = s['mode']
        differ = values[0] != values[1]
        if requested == 'different' and not differ:
            raise SkipPremise('native_difficulty_not_different',
                              f'both copies read difficulty {values[0]}; enable guarded UI staging '
                              '(SETTINGMATCH_STAGE=ui on the cold group baseline) or supply two saves whose native '
                              'difficulty differs (SETTINGMATCH_SAVE with --per-slot and SETTINGMATCH_DIFFICULTY_S0/S1)',
                              evidence())
        if requested == 'same' and differ:
            raise SkipPremise('native_difficulty_not_same',
                              f'copies read {values[0]} and {values[1]}; the same control needs one save whose native '
                              'difficulty is equal on both (SETTINGMATCH_MODE=auto runs the different path)', evidence())
        mode = requested if requested in ('different', 'same') else ('different' if differ else 'same')
        report['mode'], report['difficulty'] = mode, values

        def collect_setting_relay():
            """Latch each copy's current fresh token-authenticated peer setting event independently over the renewal window.

            The two copies launch sequentially, so their periodic setting renewals can be out of phase by more than
            fresh_s; latching each slot once its own view admits a fresh peer event preserves strict freshness
            (0..fresh_s) without requiring both renewals to coincide on the same poll."""
            admitted, last = {}, {}
            def ask():
                views = read_views()
                for slot in (0, 1):
                    last[slot] = views[slot]
                    if slot not in admitted:
                        row = event_admission(views[slot], NAMES[peer[slot]], values[peer[slot]], s['fresh_s'],
                                              min_stamp=min_stamps.get(slot))
                        if row['ok']:
                            admitted[slot] = (views[slot], row)
                return admitted if len(admitted) == 2 else None
            until(ask, s['warn_wait_s'], .5)
            views, rows = {}, {}
            for slot in (0, 1):
                if slot in admitted:
                    views[slot], rows[slot] = admitted[slot]
                else:
                    views[slot] = last.get(slot) or read_views()[slot]
                    rows[slot] = event_admission(views[slot], NAMES[peer[slot]], values[peer[slot]], s['fresh_s'],
                                                 min_stamp=min_stamps.get(slot))
            return views, rows

        def check_setting_relay(views, rows):
            report['server'] = {f's{slot}': dict(you=views[slot].get('you'), event=setting_event(views[slot]),
                                                 error=views[slot].get('error')) for slot in (0, 1)}
            live.check('server_relay_s0', rows[0]['ok'])
            live.check('server_relay_s1', rows[1]['ok'])
            for slot in (0, 1):
                row = rows[slot]
                report[f'server_admission_s{slot}'] = row
                live.check(f'server_token_authenticated_s{slot}', isinstance(views[slot].get('you'), int)
                           and views[slot].get('you') > 0)
                event = row['event'] or {}
                live.check(f'server_peer_not_own_s{slot}', bool(event) and event.get('party') != views[slot].get('you')
                           and not event.get('own'))
                live.check(f'server_event_fresh_s{slot}', isinstance(event.get('age'), (int, float))
                           and 0 <= event.get('age') <= s['fresh_s'])
                if slot in min_stamps:
                    live.check(f'server_event_current_s{slot}', isinstance(event.get('stamp'), int)
                               and event.get('stamp') > min_stamps[slot])

        if mode == 'different':
            live.check('difficulty_values_differ', differ)
            def peer_warning(slot):
                rows = [row for row in warnings(texts[slot][warn_marks[slot]:])
                        if any(entry['name'] == NAMES[peer[slot]] for entry in row['entries'])]
                return rows[-1] if rows else None
            def current_warning(slot, row):
                return bool(row and row['here'] == values[slot] and any(
                    entry['name'] == NAMES[peer[slot]] and entry['value'] == values[peer[slot]]
                    for entry in row['entries']))
            until(lambda: (both_texts() and current_warning(0, peer_warning(0))
                           and current_warning(1, peer_warning(1))), s['warn_wait_s'], .5)
            both_texts()
            rows = {0: peer_warning(0), 1: peer_warning(1)}
            live.require('warnings_both_ways', bool(rows[0] and rows[1]))
            report['setting_warnings'] = {f's{slot}': rows[slot] for slot in (0, 1)}
            for slot in (0, 1):
                row = rows[slot]
                live.check(f'warning_s{slot}_names_peer', bool(row and any(
                    entry['name'] == NAMES[peer[slot]] and entry['value'] == values[peer[slot]]
                    for entry in row['entries'])))
                live.check(f'warning_s{slot}_here_is_own', bool(row and row['here'] == values[slot]))
                live.check(f'warning_s{slot}_exact_suffix', bool(row and row['line'].endswith(
                    '(a warning only: nobody is refused)')))
                live.check(f'warning_s{slot}_does_not_name_self', not warning_named(texts[slot], NAMES[slot]))
                live.check(f'no_feature_refusal_s{slot}', not SETTING_REFUSAL.search(texts[slot]))
            views, admitted_rows = collect_setting_relay()
            check_setting_relay(views, admitted_rows)
        else:
            live.check('difficulty_values_same', not differ)
            # Wait for the relay first (the same fresh event path), then the bounded no-warning window (still polling
            # views so short-lived native subtitles during the window are captured before remove/expiry).
            views, admitted_rows = collect_setting_relay()
            until(lambda: (both_texts(), read_views(), False)[-1], s['same_wait_s'], .5)
            both_texts()
            for slot in (0, 1):
                live.check(f'no_difference_warning_s{slot}', not warnings(texts[slot]))
                live.check(f'no_feature_refusal_s{slot}', not SETTING_REFUSAL.search(texts[slot]))
            check_setting_relay(views, admitted_rows)

        # No gameplay mutation by the feature: the whole setting read is exactly as it was, and no refusal was logged.
        after = {}
        for slot in (0, 1):
            def again(slot=slot):
                try:
                    after[slot] = read_difficulty(slot)
                    return True
                except Exception as error:
                    report.setdefault('read_errors_after', {})[f's{slot}'] = repr(error)[-300:]
                    return False
            live.require(f'difficulty_reread_s{slot}', until(again, s['read_wait_s'], 1))
            live.check(f'difficulty_unchanged_s{slot}', after[slot].get('difficulty') == values[slot])
            live.check(f'difficulty_source_unchanged_s{slot}', source(after[slot]) == source(before[slot]))
            live.check(f'no_feature_refusal_s{slot}', not SETTING_REFUSAL.search(texts[slot]))

        # Bounded subtitle observe-only evidence: the receiver apply switch is off in both copies.
        if s['subtitle'] == 'observe':
            ready = {}
            for slot in (0, 1):
                found = wait_log(slot, lambda text: subrelay_state(text) is not None, s['read_wait_s'])
                ready[slot] = subrelay_state(texts[slot]) if found else None
                live.require(f'subrelay_ready_s{slot}', ready[slot] is not None)
            unavailable = [slot for slot in (0, 1) if ready[slot]['kind'] != 'on']
            if unavailable:
                live.skip('subtitle_observe', '; '.join(f's{slot}: {ready[slot]["line"]}' for slot in unavailable))
            else:
                for slot in (0, 1):
                    live.check(f'subrelay_on_s{slot}', ready[slot]['kind'] == 'on')
                    live.check(f'subrelay_apply_off_s{slot}', 'subtitle_relay_apply' in ready[slot]['detail'])
            def activity():
                both_texts()
                read_views()
                return any(captured_sub_admission[slot] and captured_sub_admission[slot]['ok'] for slot in (0, 1))
            if not unavailable:
                until(activity, s['subtitle_wait_s'], .5)
                if any(captured_sub_events.values()) and not any(would_show(texts[slot]) for slot in (0, 1)):
                    until(lambda: (both_texts() and any(would_show(texts[slot]) for slot in (0, 1))), 3, .5)
            if not unavailable:
                both_texts()
                views = read_views()
                would = {slot: would_show(texts[slot]) for slot in (0, 1)}
                shown = {slot: shown_lines(texts[slot]) for slot in (0, 1)}
                events = {slot: list(captured_sub_events[slot]) for slot in (0, 1)}
                total_events = len({event.get('key') for rows in events.values() for event in rows})
                total_would = sum(len(rows) for rows in would.values())
                total_shown = sum(len(rows) for rows in shown.values())
                admission = {slot: (captured_sub_admission[slot]
                                    if captured_sub_admission[slot] is not None
                                    else subtitle_admission(views[slot], s['fresh_s']))
                             for slot in (0, 1)}
                report['subtitle_evidence'] = dict(
                    would_show={f's{slot}': would[slot][-8:] for slot in (0, 1)},
                    shown={f's{slot}': shown[slot][-8:] for slot in (0, 1)},
                    server_events={f's{slot}': events[slot][-8:] for slot in (0, 1)},
                    admission={f's{slot}': admission[slot] for slot in (0, 1)},
                    apply='off', events=total_events, would_show_lines=total_would, shown_lines=total_shown,
                    gap=dict(native_lines_not_replayed=total_events - total_shown, shown_lines=total_shown,
                             apply='off', why='subtitle_relay_apply is off in both copies, so no line is replayed through the '
                                              'game\'s native request; the receiver logs the would-show lines instead'))
                live.check('subtitle_no_replay_while_off', total_shown == 0)
                if total_events == 0 and total_would == 0:
                    live.skip('subtitle_observe', 'no native subtitle request was captured in either copy in '
                              f'{s["subtitle_wait_s"]:.0f} s: this save\'s load plays no native cutscene/talk with subtitles. '
                              'Drive an existing native cutscene/talk, then rerun; no replay is claimed here')
                elif total_events == 0:
                    live.check('subtitle_receiver_apply_off', total_shown == 0)
                    live.skip('subtitle_server_capture',
                              'the receiver logged would-show line(s) from an earlier short-lived native subtitle, but no '
                              'active subtitle show event remained on GET /coop/events during polling (the game removes a '
                              'finished subtitle with value=0 and the server keeps it at most 20 s); no server-view '
                              'admission is claimed here')
                else:
                    live.check('subtitle_relayed_to_server', total_events > 0)
                    if total_would > 0:
                        live.check('subtitle_receiver_apply_off', total_shown == 0)
                    else:
                        live.skip('subtitle_receiver_apply_off',
                                  'the native lines reached the server but the receiver logged no would-show line: both games '
                                  'may have played the same scene itself (the relay suppresses a line it plays locally) or the '
                                  'line never reached the receiver. No line was replayed (apply is off); the exact gap is recorded')
                    for slot in (0, 1):
                        if events[slot]:
                            live.check(f'subtitle_event_admitted_s{slot}', admission[slot]['ok'])
                        else:
                            live.skip(f'subtitle_event_admitted_s{slot}',
                                      f's{peer[slot]} emitted no native subtitle in the bounded window; only the emitting '
                                      'direction is present on GET /coop/events')

        live.check('alive', live.alive())

    except SkipPremise as reason:
        skipped = reason
        live.report['skipped'] = dict(kind=reason.kind, why=str(reason), evidence=reason.evidence)
        live.report['outcome'] = 'skipped'
        live.skip('acceptance_premise', f'{reason.kind}: {reason}')
    except SystemExit:
        raise
    except Exception:
        live.ok = False
        report['error'] = traceback.format_exc()[-2000:]
    finally:
        runtime.cleanup(mods, originals, check)
        if skipped is None:
            report.setdefault('outcome', 'passed' if live.ok else 'failed')
        else:
            report['outcome'] = 'skipped'
        live.finish()


if __name__ == '__main__':
    entry('settingmatch', __doc__, __file__, extra=plan_extra)
    sys.exit(run())
