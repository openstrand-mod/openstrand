#!/usr/bin/env python3
"""B10 acceptance: the group's difficulty match and a bounded subtitle observe-only capture (docs/reference/features/
setting-match.md, docs/reference/features/subtitle-relay.md).

Usage: settingmatch_smoke.py TAG [--dry|--plan]   (`dskit smoke settingmatch TAG`).

Two group-play copies on one loopback openstrand-server (friends rules), `setting_match` and `subtitle_relay` on, the
subtitles' apply switch **off** in both. They load normally: `auto_continue` on, the game's own Continue and load, then
ordinary gameplay. Nothing in the scenario calls a native function that writes a setting, writes process memory, edits a
save or starts an order; the only server writes are the mods' own `setting`/`subtitle` events.

Difficulty is read from the process by the new read-only `settingmatch_read.py` (the same two paths the mod reads:
the forced override at 0x147BF83C0 +0x614/+0x615, else the profile byte table at 0x147BE6A48 +0x300, difficulty byte 6).
No setting route (menu, difficulty that can be changed in an existing save) is established in this build, so the smoke
never pretends to drive one. It runs one of two bounded modes:

  different  the two copies' native values differ (the default when they do). Each log must say
             `SETTINGS setting 1 differs in the group (here N): NAME=M (a warning only: nobody is refused)` naming the
             other copy, its value and its own value; each `GET /coop/events` answer must carry the other player's fresh
             `setting` event (kind setting, key 1, the other value, that player's party and name, own false). A run with
             `SETTINGMATCH_MODE=different` that finds equal values ends as a documented skip naming the exact missing
             proof: two saves whose native difficulty differs (use SETTINGMATCH_SAVE with `--per-slot`), or a verified
             setting route, which this build does not have.
  same       both native values are equal (the default when they are). The mods still say `setting` events to the
             server, each game receives the other's fresh event, and no `SETTINGS ... differs` line appears in either
             log for the run's bounded observation. This is the same-difficulty control.

`SETTINGMATCH_MODE=auto` chooses the one the read values call for; an expected value per slot
(`SETTINGMATCH_DIFFICULTY_S0`/`_S1`) pins a known save pair and turns a wrong read into a skip, never a guessed write.
`SETTINGMATCH_SAVE` takes savebase.py arguments (NAME, or `NAME --per-slot` for two different test saves).

Subtitle evidence is observe-only and bounded (`SETTINGMATCH_SUBTITLE=observe`, the default; `off` omits it). It waits
for any native cutscene/talk the loaded save plays; it does not drive a story path, open a room or make a movie fact.
With `subtitle_relay_apply` off in both copies, the receiver logs `SUBRELAY would show (subtitle_relay_apply is off):
TEXT` and no `SUBRELAY NAME shown: TEXT` line. The report records the server's `subtitle` events, the would-show lines
and the shown lines and the exact gap: the number of native lines the receiver did not replay. When no native subtitle
is captured in the window, the item is a skip naming that proof; the smoke does not claim it.

No gameplay mutation by the feature is checked as: the difficulty and its whole read source (forced flag/value or profile
byte) unchanged before and after the observation, no `SETTINGS` refusal line, both games alive, and the standard ending's
real-save comparison and slot verification. The feature itself only reads memory and posts events.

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

BASELINE_RE = re.compile(r'[A-Za-z0-9][A-Za-z0-9_.-]{0,63}')
PORT = 48091
SETTING_KEY = 1
DIFFICULTY_MOST = 4
MODES = ('auto', 'different', 'same')
SUB_MODES = ('observe', 'off')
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
    except (TypeError, ValueError):
        raise ValueError('SETTINGMATCH waits and FRESH_S must be numbers')
    for name, value, low, high in (('WORLD_WAIT_S', world_wait, 30, 900), ('READ_WAIT_S', read_wait, 5, 300),
                                   ('WARN_WAIT_S', warn_wait, 5, 180), ('SAME_WAIT_S', same_wait, 3, 120),
                                   ('SUBTITLE_WAIT_S', subtitle_wait, 3, 180), ('FRESH_S', fresh_s, 1, 120)):
        if not low <= value <= high:
            raise ValueError(f'SETTINGMATCH_{name} must be {low}..{high}')
    return dict(mode=mode, subtitle=sub_mode, baseline=baseline, expected=expected, world_wait_s=world_wait,
                read_wait_s=read_wait, warn_wait_s=warn_wait, same_wait_s=same_wait,
                subtitle_wait_s=subtitle_wait, fresh_s=fresh_s)


def plan_extra():
    s = settings()
    return dict(settings=s, writes_game=False, live_verified=False, copies=2, baseline=' '.join(s['baseline']),
                mode=s['mode'], subtitle=s['subtitle'],
                expected_difficulty={f's{slot}': value for slot, value in s['expected'].items() if value is not None},
                reads=['settingmatch_read.py: the forced override (0x7bf83c0 +0x614/+0x615) else the profile byte '
                       'table (0x7be6a48, +0x300 qword, byte 6), read-only; no write of any kind'],
                steps=[
                    'both: load one test save normally (auto_continue) on one loopback server with setting_match and '
                    'subtitle_relay on, subtitle_relay_apply off; no setting is driven and no memory is written',
                    'both: read the native difficulty and its source with settingmatch_read.py',
                    'different: require the two values differ; else a read-only capture and the exact missing proof (two '
                    'saves whose native difficulty differs, or the setting route this build does not establish)',
                    'different: each log says SETTINGS setting 1 differs in the group (here N): NAME=M (a warning only: '
                    'nobody is refused), naming the other copy and its value',
                    'different: each token-authenticated GET /coop/events carries the other player\'s fresh setting event '
                    '(party, name, key 1, the other value, own false); each view reports its own party',
                    'same: the values are equal; both games still relay setting events and neither log says differs',
                    'both: read the difficulty and its whole source again; they must be unchanged; no SETTINGS refusal',
                    'optional (subtitle observe): wait for a native cutscene/talk the save plays; with apply off the '
                    'receiver logs would-show lines and never a shown line; record the server events and the exact gap '
                    'to native replay, or skip with the exact missing proof',
                    'ending: stop, configs restored, fault records, real saves compared, both slots verified, ep1 restored'],
                findings=['native difficulty and read source for each copy',
                          'the exact SETTINGS warning line in each copy when the values differ (or none when equal)',
                          'the fresh token-authenticated setting event each copy receives (party, name, value, age, own)',
                          'difficulty and source unchanged before and after (the feature changes no setting)',
                          'subtitle: server events, would-show lines, shown lines (zero with apply off) and the exact '
                          'gap to native replay, or the exact missing native cutscene/talk proof',
                          'no setting route is driven: an existing save pair or a read-only capture is used instead'])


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


def event_admission(view, name, value, fresh_s, key=SETTING_KEY):
    """The other player's setting event is fresh, authenticated as that player and carries VALUE."""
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
    runtime, mods, originals = live.runtime, live.mods, live.originals
    check, report = live.check, live.report
    report.update(settings=s, mode=s['mode'], subtitle=s['subtitle'])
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
            settings={f's{slot}': dict(difficulty=(report.get('native') or {}).get(f's{slot}'),
                                       warnings=warnings(texts[slot]), subrelay=subrelay_state(texts[slot]),
                                       lines=[line for line in texts[slot].splitlines()
                                              if line.startswith(('SETTINGS', 'SUBRELAY'))][-20:])
                      for slot in (0, 1)},
            server=report.get('server'))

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

        # The read-only native difficulty, then the mode the run can prove.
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
        requested = s['mode']
        differ = values[0] != values[1]
        if requested == 'different' and not differ:
            raise SkipPremise('native_difficulty_not_different',
                              f'both copies read difficulty {values[0]}; no setting route is established in this build, '
                              'so a mismatch needs two saves whose native difficulty differs (SETTINGMATCH_SAVE with '
                              '--per-slot and SETTINGMATCH_DIFFICULTY_S0/S1 pinned)', evidence())
        if requested == 'same' and differ:
            raise SkipPremise('native_difficulty_not_same',
                              f'copies read {values[0]} and {values[1]}; the same control needs one save whose native '
                              'difficulty is equal on both (SETTINGMATCH_MODE=auto runs the different path)', evidence())
        mode = requested if requested in ('different', 'same') else ('different' if differ else 'same')
        report['mode'], report['difficulty'] = mode, values
        def collect_setting_relay():
            """Latch each copy's fresh token-authenticated peer setting event independently over the renewal window.

            The two copies launch sequentially, so their periodic setting renewals can be out of phase by more than
            fresh_s; latching each slot once its own view admits a fresh peer event preserves strict freshness
            (0..fresh_s) without requiring both renewals to coincide on the same poll."""
            admitted, last = {}, {}
            def ask():
                views = read_views()
                for slot in (0, 1):
                    last[slot] = views[slot]
                    if slot not in admitted:
                        row = event_admission(views[slot], NAMES[peer[slot]], values[peer[slot]], s['fresh_s'])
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
                    rows[slot] = event_admission(views[slot], NAMES[peer[slot]], values[peer[slot]], s['fresh_s'])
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

        if mode == 'different':
            live.check('difficulty_values_differ', differ)
            def peer_warning(slot):
                rows = [row for row in warnings(texts[slot])
                        if any(entry['name'] == NAMES[peer[slot]] for entry in row['entries'])]
                return rows[-1] if rows else None
            found = until(lambda: (both_texts() and peer_warning(0) and peer_warning(1)), s['warn_wait_s'], .5)
            live.require('warnings_both_ways', bool(found))
            rows = {0: peer_warning(0), 1: peer_warning(1)}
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
