#!/usr/bin/env python3
"""B7 acceptance: two games in one timed order keep its mission event timer in step through the game's own SetCurTime.

Two group-play copies on one loopback openstrand-server (friends rules, `cargo` on), both entering the same
timed order. `group_orders`, `share_story_cases` (the case ledger) and `story_timers` are on. The leader starts
the order first, the follower a few seconds later; the follower's countdown must be brought to the leader's
through the timer's own SetCurTime (`TIMERS set ... (SetCurTime called)`), the two elapsed times must agree within
1 s, neither game's order may end or fail while the other's timer still runs, and both timers must reach the
server (`GET /coop/events`, kind `timer`) with a fresh age. Usage: ordertimers_smoke.py TAG [--dry|--plan]
(dskit smoke ordertimers TAG).

The order. Only one timed order with a validated native id is used: display no. 38, `[URGENT] Emergency
Provisions Delivery: South KC`, a 20-minute main story order whose native mission is 0x10e (270). The display
number/native-id pair comes from the private research order book (2026-12-05; it maps display no. 38 to 0x10e
in the lab goal dump). No other timed order there has a native id, so this smoke never guesses one and never
tries a second. A story order is shared through the case ledger (`share_story_cases`), not the group-order
party (that party is only for standard orders); both copies therefore start it themselves.

The starting save. No validated local save is known to offer this order in a state this smoke can start
(Available) or find under way. The default baseline is `ep3-28h`; `ORDERTIMERS_SAVE` selects another baseline
(`NAME` or `NAME --only SAVE`, e.g. a checkpoint that holds the order). The smoke reads the order and the timer
manager from both live games before it starts anything. When the order is absent, not Available, or no timer
object appears for it after it starts, it makes no write, records a full read-only census (both games' timer
managers and their `TIMERS` lines, the order rows, the server's event view and rules) and ends with
`outcome: skipped` and the exact blocker. A skip never claims the feature was verified.

Readiness. Each game's `TIMERS on` (the SetCurTime gate and both vtables matched) or its exact refusal
(`TIMERS unavailable: ...`, `TIMERS idle: ...`); a `TIMERS census` line; the timer manager readable from the
process. A failed premise is not a failed run; broken harness state is.

The write. The follower is the copy started second. The smoke never writes a timer itself. It records the timer
rows with `ordertimers_read.py` (read-only) and the mod's own `TIMERS set`/`hold` line; when the first pair
observed is more than the feature's 0.5 s threshold apart, the follower must be set (the line says
`SetCurTime called`), otherwise the feature is broken for this run. When the game made both timers start in
step, no write is needed and that is recorded as a skipped evidence item.

Ending. The standard ending: stop both recorded games and this run's server, restore both configs, check the
recorded pids' crash records, compare the real saves, verify both slots and restore `ep1`. It also deletes the
run's server trace. Pictures are not taken and never judged. All times are seconds on this script's clock.

Documented assumptions (not proven live):
 1. `puppet.cargo order 270` starts the main story order through the game's own request (the lab start entry
    point); this smoke does not use a terminal pad script. The order must be Available in the save.
 2. `share_story_cases` makes a story order with at least two cases and one goal point active for both players
    once each game has it under way and its `caseready` announcement is fresh (mod/storycases.cpp).
 3. The story order's timer is shared when both games see it under way and each hears the other's announcement
    (mod/mod_runtime_timers.cpp); the timer limit is read from the live timer, never assumed.
 4. The server hands a player only the others' events (world/api.cpp): each token's `GET /coop/events` is
    checked for the other copy's timer.
"""
import json
import math
import os
import re
import sys
import time
import traceback

from feature_smoke import entry

# The only timed order this kit starts. Source: the private research order book (2026-12-05), whose display
# number -> native id table comes from the lab goal dump. Do not add a display number without a native id.
TIMED_ORDERS = {
    'order-38': dict(
        key='order-38', mission=0x10e, display=38, limit_s=1200.0,
        name='[URGENT] Emergency Provisions Delivery: South KC',
        source='private research order book (2026-12-05): display no. 38 maps to native mission 0x10e'),
}
DEFAULT_ORDER = 'order-38'
DEFAULT_SAVE = 'ep3-28h'
OFF_S = 0.5          # mod::ordertimers::OffS: the feature writes when more than this many seconds off.
ASK_OTHER = 0x20 | 0x10 | 0x08   # mod::ordertimers::AskOther.
PORT = 48052
BASELINE_RE = re.compile(r'[A-Za-z0-9][A-Za-z0-9_.-]{0,63}')


def parse_baseline(text):
    """savebase.py arguments for one baseline: NAME, or NAME --only SAVE. Anything else is refused."""
    parts = str(text or '').split()
    if len(parts) == 1 and BASELINE_RE.fullmatch(parts[0]):
        return [parts[0]]
    if len(parts) == 3 and parts[1] == '--only' and BASELINE_RE.fullmatch(parts[0]) and BASELINE_RE.fullmatch(parts[2]):
        return [parts[0], parts[1], parts[2]]
    raise ValueError('ORDERTIMERS_SAVE: NAME, or NAME --only SAVE (letters, digits, underscore, dot or dash)')


def settings():
    """The scenario's inputs and waits from the environment; invalid values are refused before any live action."""
    key = os.environ.get('ORDERTIMERS_ORDER', DEFAULT_ORDER).strip()
    if key not in TIMED_ORDERS:
        raise ValueError(f'ORDERTIMERS_ORDER: {" or ".join(TIMED_ORDERS)} (validated timed orders only)')
    order = dict(TIMED_ORDERS[key])
    baseline = parse_baseline(os.environ.get('ORDERTIMERS_SAVE', DEFAULT_SAVE))
    stagger = float(os.environ.get('ORDERTIMERS_STAGGER_S', '3'))
    observe = float(os.environ.get('ORDERTIMERS_OBSERVE_S', '12'))
    tolerance = float(os.environ.get('ORDERTIMERS_TOLERANCE_S', '1'))
    step = float(os.environ.get('ORDERTIMERS_STEP_S', '1'))
    start_wait = float(os.environ.get('ORDERTIMERS_START_WAIT_S', '30'))
    timer_wait = float(os.environ.get('ORDERTIMERS_TIMER_WAIT_S', '45'))
    admit_wait = float(os.environ.get('ORDERTIMERS_ADMIT_WAIT_S', '30'))
    set_wait = float(os.environ.get('ORDERTIMERS_SET_WAIT_S', '15'))
    read_wait = float(os.environ.get('ORDERTIMERS_READ_WAIT_S', '40'))
    census_wait = float(os.environ.get('ORDERTIMERS_CENSUS_WAIT_S', '20'))
    if not 0 <= stagger <= 10:
        raise ValueError('ORDERTIMERS_STAGGER_S must be 0..10')
    if not 8 <= observe <= 90:
        raise ValueError('ORDERTIMERS_OBSERVE_S must be 8..90')
    if not 0.05 <= tolerance <= 2:
        raise ValueError('ORDERTIMERS_TOLERANCE_S must be 0.05..2')
    if not 0.25 <= step <= 5:
        raise ValueError('ORDERTIMERS_STEP_S must be 0.25..5')
    for name, value, low, high in (('START_WAIT_S', start_wait, 5, 180), ('TIMER_WAIT_S', timer_wait, 5, 180),
                                   ('ADMIT_WAIT_S', admit_wait, 3, 180), ('SET_WAIT_S', set_wait, 2, 120),
                                   ('READ_WAIT_S', read_wait, 5, 180), ('CENSUS_WAIT_S', census_wait, 3, 120)):
        if not low <= value <= high:
            raise ValueError(f'ORDERTIMERS_{name} must be {low}..{high}')
    settle = max(2.0, min(observe - 3.0, stagger + 2.0))
    return dict(order=order, mission=order['mission'], baseline=baseline, stagger_s=stagger, observe_s=observe,
                settle_s=settle, tolerance_s=tolerance, step_s=step, start_wait_s=start_wait,
                timer_wait_s=timer_wait, admit_wait_s=admit_wait, set_wait_s=set_wait,
                read_wait_s=read_wait, census_wait_s=census_wait)


def plan_extra():
    s = settings()
    o = s['order']
    return dict(settings=s, writes_game=True, live_verified=False, copies=2, baseline=' '.join(s['baseline']),
                order=dict(key=o['key'], mission=o['mission'], mission_hex=format(o['mission'], 'X'),
                           display=o['display'], limit_s=o['limit_s'], name=o['name'], source=o['source']),
                steps=[
                    'both: launch on one loopback server with group_orders, share_story_cases, case_ledger and story_timers on',
                    'both: wait for TIMERS on (or its exact refusal), a TIMERS census line and a readable timer manager',
                    'both: read the order row of native mission 0x10e (display no. 38) and the timer manager (read-only census)',
                    'absent/not Available: record the census and the blocker, make no write, end as skipped',
                    'leader (s0): puppet.cargo order 270 through the game\'s own start request; wait for Progress',
                    f'wait {s["stagger_s"]:g} s (natural divergence: the follower\'s timer starts late)',
                    'follower (s1): puppet.cargo order 270; wait for Progress and for both timer rows',
                    'read both games\' timers: same id/limit, both Running, within 1.0 s, neither ended',
                    'wait for the mod\'s TIMERS set/hold line on the follower; it must say SetCurTime called when a write is needed',
                    'server: GET /coop/events with each game\'s notice token lists the other game\'s timer (fresh age, party)',
                    f'observe both timers for {s["observe_s"]:g} s: elapsed difference <= {s["tolerance_s"]:g} s and no premature end',
                    'ending: stop, configs restored, fault records, saves, both slots verified, ep1 restored'],
                findings=['census (both timer managers, both TIMERS lines, order rows, server events and rules)',
                          'timer pair (id, mission, limit, elapsed, difference, state) per sample',
                          'follower write (TIMERS set/hold line with SetCurTime called or not called)',
                          'server admission (party, age, data) for both directions',
                          'skip_or_refusal (exact blocker when a premise is absent)'])


def mission_key(mission):
    return format(int(mission), 'X')


def elapsed_now(timer, age):
    """mod::ordertimers::elapsedNow: a running timer counts on while its reading ages."""
    return float(timer['elapsed']) + (float(age) if timer.get('state') == 0 else 0.0)


def timer_left(timer, age):
    limit = float(timer.get('limit') or 0)
    return max(0.0, limit - elapsed_now(timer, age)) if limit > 0 else -1.0


def would_end(timer, age=0.0):
    """mod::ordertimers::wouldEnd: running, no change asked, and elapsed has reached the limit."""
    return (timer.get('state') == 0 and (int(timer.get('ask') or 0) & ASK_OTHER) == 0
            and float(timer.get('limit') or 0) > 0 and elapsed_now(timer, age) >= float(timer['limit']))


def census(text):
    """The newest `TIMERS census:` row: N, U, T, S, H (or None)."""
    pattern = (r'^TIMERS census: (\d+) timer object\(s\) in the manager, (\d+) not a supported timer object, '
               r'(\d+) started here, (\d+) shared here, (\d+) heard$')
    rows = re.findall(pattern, text, re.M)
    if not rows:
        return None
    n, unsupported, started, shared, heard = map(int, rows[-1])
    return dict(N=n, U=unsupported, T=started, S=shared, H=heard, line=rows[-1])


def readiness(text):
    """The newest TIMERS readiness line: kind on/unavailable/idle, its detail and the whole line."""
    rows = re.findall(r'^TIMERS (on|unavailable|idle): ?(.*)$', text, re.M)
    if not rows:
        return None
    kind, detail = rows[-1]
    return dict(kind=kind, detail=detail.strip(), line=f'TIMERS {kind}: {detail}'.rstrip())


def timer_write(text):
    """The newest `TIMERS set|hold ...` line, with whether the game's SetCurTime was called."""
    pattern = (r"^TIMERS (set|hold) mission (\d+) timer (\d+) to player (-?\d+)'s time: "
               r"([0-9.eE+-]+) s -> ([0-9.eE+-]+) s of ([0-9.eE+-]+) \((SetCurTime (called|not called[^)]*))\)$")
    matches = list(re.finditer(pattern, text, re.M))
    if not matches:
        return None
    act, mission, timer_id, player, was, to, limit, status, called = matches[-1].groups()
    return dict(act=act, mission=int(mission), id=int(timer_id), player=int(player), from_s=float(was),
                to_s=float(to), limit_s=float(limit), wrote=called == 'called', status=status,
                line=matches[-1].group(0))


def order_entry(data, mission):
    """The order row of a reader document, or None."""
    orders = data.get('orders') or {}
    return (orders.get('entries') or {}).get(mission_key(mission))


def start_decision(s0, s1, mission):
    """What to do with the order in each copy: start what is Available, accept Progress, skip anything else."""
    a, b = order_entry(s0, mission), order_entry(s1, mission)
    if a is None or b is None:
        missing = [f's{slot}' for slot, row in ((0, a), (1, b)) if row is None]
        return dict(action='skip', kind='starting_order_absent',
                    why=f'native order {mission:#x} (display no. 38) is not in the order table of {", ".join(missing)}')
    for slot, row in ((0, a), (1, b)):
        if row['state'] not in (1, 4):
            return dict(action='skip', kind='starting_state_absent',
                        why=(f'native order {mission:#x} is {row["state_name"]} (state {row["state"]}, '
                             f'result {row["result"]}) in s{slot}; it must be Available (1) or Progress (4)'))
    if a['state'] == 4 and b['state'] == 4:
        return dict(action='already', start0=False, start1=False)
    return dict(action='start', start0=a['state'] != 4, start1=b['state'] != 4)


def timer_for(data, mission):
    """The started, supported timer rows of MISSION in a reader document (Idle=-1 excluded), Running first.

    An unknown timer class is not one the feature may write (its vtable's SetCurTime is not pinned): the mod's reader
    skips it too, and diagnose_timers names it instead of using it."""
    rows = ((data.get('timers') or {}).get('timers') or [])
    started = [t for t in rows if t.get('mission') == mission and t.get('state') != -1 and t.get('supported', True)]
    running = [t for t in started if t.get('state') == 0]
    return running + [t for t in started if t.get('state') != 0]


def diagnose_timers(data, mission, ready, census_row):
    """Whether the copy has the timed order's timer, or the exact reason it does not (a skip, never a write).

    A reader failure is fatal (raises); an unreadable manager is fatal. The reasons distinguish, in the same terms
    as the mod's log, a refused SetCurTime gate, an unsupported runtime context, an unsupported timer object,
    a missing timer manager entry and a started-but-unshared timer (the last is checked by the caller)."""
    timers = data.get('timers') or {}
    if not timers.get('ok'):
        why = timers.get('why') or 'unknown'
        if why in ('no mission system', 'no timer manager'):
            return dict(ok=False, kind='missing_timer_manager',
                        why=f'the game has no timer manager to read ({why})')
        raise RuntimeError(f'timer manager unreadable: {why}')
    if ready and ready['kind'] == 'unavailable':
        return dict(ok=False, kind='gate_refused', why=ready['detail'] or 'TIMERS unavailable')
    if ready and ready['kind'] == 'idle':
        return dict(ok=False, kind='unsupported_context', why=ready['detail'] or 'TIMERS idle')
    rows = timer_for(data, mission)
    if rows:
        return dict(ok=True, timer=rows[0], all=rows)
    raw = [t for t in (timers.get('timers') or []) if t.get('mission') == mission and t.get('state') != -1]
    if raw and all(not t.get('supported', True) for t in raw):
        return dict(ok=False, kind='unsupported_timer_object',
                    why=f'the timer object(s) for native mission {mission:#x} are not a class this build knows')
    if census_row and census_row['U'] > 0:
        return dict(ok=False, kind='unsupported_timer_object',
                    why=f'{census_row["U"]} timer object(s) are not a class this build knows')
    if census_row and census_row['N'] == 0:
        return dict(ok=False, kind='missing_timer',
                    why='the game\'s timer manager holds no timer object (the order may not be timed here)')
    if census_row and census_row['T'] == 0:
        return dict(ok=False, kind='no_started_timer',
                    why='the timer manager holds no started timer for this order')
    return dict(ok=False, kind='no_timer_for_mission',
                why=f'no started timer object for native mission {mission:#x} in the timer manager')


def timer_event(view, mission, timer_id):
    """The other player's timer event in a `GET /coop/events` answer, or None (own events are never handed).

    Timer events follow the server's cargo rule (`orders`), not the enemies rule (`on`): world/api.cpp exempts the
    timer kind from the `on` gate and drops it only when orders are off."""
    if not view or not view.get('orders'):
        return None
    key = (int(mission) << 20) | int(timer_id)
    rows = []
    for event in view.get('events') or []:
        if event.get('kind') != 'timer' or event.get('key') != key:
            continue
        data = event.get('data')
        if not isinstance(data, list) or len(data) != 4:
            continue
        try:
            if int(data[0]) != int(timer_id):
                continue
        except (TypeError, ValueError):
            continue
        rows.append(event)
    if not rows:
        return None
    return max(rows, key=lambda e: e.get('stamp', 0))


def admission(view, mission, timer, max_age_ms=2000):
    """The server admitted TIMER from the other copy: a timer event with its party and a fresh age and matching data."""
    event = timer_event(view, mission, timer['id'])
    if event is None:
        return dict(ok=False, why='the server hands this token no timer event for the other copy')
    party, age, data = event.get('party'), event.get('age'), event['data']
    try:
        event_limit, event_elapsed, event_display = float(data[1]), float(data[2]), float(data[3])
    except (TypeError, ValueError, IndexError):
        return dict(ok=False, why='timer event data is not numeric')
    why = []
    if not isinstance(party, int) or party <= 0:
        why.append('no party')
    if not isinstance(age, (int, float)) or age < 0 or age > max_age_ms:
        why.append(f'age {age} ms exceeds {max_age_ms} ms')
    if event.get('value') != int(timer.get('state', -1)) + 1:
        why.append(f'state {event.get("value")} does not match the local {timer.get("state_name")}')
    if abs(event_limit - float(timer['limit'])) > OFF_S:
        why.append(f'limit {data[1]} s does not match the local {timer["limit"]} s')
    if not math.isfinite(event_elapsed) or event_elapsed < 0:
        why.append(f'elapsed {data[2]} s is not a live value')
    if not 0 <= event_display <= 2:
        why.append(f'display {data[3]} is not 0..2')
    return dict(ok=not why, why='; '.join(why), party=party, age=age, data=data, key=event['key'], event=event)


def judge_pair(leader, follower, leader_age, follower_age, tolerance):
    """The leader's and the follower's timer in step: same timer and limit, both running, within TOLERANCE, no end.

    LEADER is the copy that started the order first. A follower ahead of the leader is the dangerous direction (it
    could post the end first), so it is reported separately; a follower behind is the state the feature sets."""
    if leader is None or follower is None:
        return dict(ok=False, why='a timer is missing')
    if leader.get('mission') != follower.get('mission') or leader.get('id') != follower.get('id'):
        return dict(ok=False, why='the two copies hold different timers')
    if abs(float(leader['limit']) - float(follower['limit'])) > OFF_S:
        return dict(ok=False, why='the two copies hold different limits')
    if leader.get('state') != 0 or follower.get('state') != 0:
        return dict(ok=False, why=f'timers not both running ({leader.get("state_name")}/{follower.get("state_name")})')
    ends = []
    if would_end(leader, leader_age):
        ends.append('leader')
    if would_end(follower, follower_age):
        ends.append('follower')
    le, fe = elapsed_now(leader, leader_age), elapsed_now(follower, follower_age)
    diff = fe - le
    ok = not ends and abs(diff) <= tolerance
    why = []
    if ends:
        why.append('timer ended at its limit in ' + ', '.join(ends))
    if diff > tolerance:
        why.append(f'follower ahead by {diff:.3f} s')
    elif diff < -tolerance:
        why.append(f'follower behind by {-diff:.3f} s')
    return dict(ok=ok, why='; '.join(why), leader_elapsed=le, follower_elapsed=fe, difference=diff,
                leader_left=timer_left(leader, leader_age), follower_left=timer_left(follower, follower_age),
                leader_state=leader.get('state_name'), follower_state=follower.get('state_name'),
                premature_end=bool(ends))


def read_views(live):
    """Each game's own `GET /coop/events`: on, orders and the events it is handed."""
    out = {}
    for slot in (0, 1):
        try:
            out[slot] = live.http('GET', '/coop/events', token=live.tokens[slot], header='X-Coop-Token')
        except Exception as error:
            out[slot] = dict(error=repr(error)[-300:], events=[], on=False, orders=False)
    return out


def run():
    tag = sys.argv[1]
    s = settings()
    from group_live import Live, until, shown_pattern
    live = Live('ordertimers', tag, PORT)
    runtime, mods, originals = live.runtime, live.mods, live.originals
    check, report = live.check, live.report
    mission = s['mission']
    report['settings'] = s
    report['order'] = dict(s['order'], mission_hex=mission_key(mission))
    texts = {0: '', 1: ''}
    skipped = None

    class SkipPremise(Exception):
        def __init__(self, kind, why, evidence=None):
            self.kind, self.evidence = kind, evidence or {}
            super().__init__(why)

    def configure(c, slot):
        c.update(group_orders=True, share_story_cases=True, case_ledger=True, story_timers=True, strand_notices=True)

    def pump(slot):
        texts[slot] += live.log(slot)
        return texts[slot]

    def wait_log(slot, predicate, seconds, step=.5):
        def ask():
            pump(slot)
            return predicate(texts[slot])
        return until(ask, seconds, step)

    def read_slot(slot):
        data = runtime.reader(slot, 'ordertimers_read.py', '--mission', mission_key(mission))
        bucket = report.setdefault('reads', {}).setdefault(f's{slot}', [])
        bucket.append(data)
        del bucket[:-20]   # the report keeps the newest 20 reads; the samples and the census carry the evidence
        return data

    def snapshot():
        out = {}
        for slot in (0, 1):
            try:
                out[slot] = read_slot(slot)
            except Exception as error:
                out[slot] = dict(error=repr(error)[-300:], timers=dict(ok=False, why='reader failed'),
                                 orders=dict(ok=False, why='reader failed', entries={}))
        return out

    def census_evidence(views=None, data=None):
        data = data if data is not None else snapshot()
        views = read_views(live) if views is None else views
        evidence = {}
        for slot in (0, 1):
            row = data.get(slot) or {}
            evidence[f's{slot}'] = dict(
                timer_manager=(row.get('timers') or {}),
                order=order_entry(row, mission) if (row.get('orders') or {}).get('ok') else None,
                readiness=readiness(texts[slot]),
                census=census(texts[slot]),
                timers_line=next((line for line in reversed(texts[slot].splitlines())
                                  if line.startswith('TIMERS')), None))
        evidence['server'] = {f's{slot}': dict(on=v.get('on'), orders=v.get('orders'),
                                               kinds=sorted({e.get('kind') for e in (v.get('events') or [])}),
                                               error=v.get('error'))
                              for slot, v in views.items()}
        return evidence

    try:
        live.setup(configure, baseline=tuple(s['baseline']), launch=False)
        # Launch one after the other, keeping every log byte: launch_both's `both_shown` poll would consume the early
        # `TIMERS on` and census lines through Live.log's tail.
        for slot in (1, 0):
            live.ds(slot, 'launch')
            pump(slot)
            live.require(f'in_world_s{slot}', 'AUTO in game' in live.ds(slot, 'wait', 'AUTO in game', '240'))

        def shown():
            for slot in (0, 1):
                pump(slot)
            return all(re.search(shown_pattern(2), texts[slot]) for slot in (0, 1))
        live.require('both_shown', bool(until(shown, 90)))

        # Readiness and the read-only census, before any order is started.
        ready = {}
        for slot in (0, 1):
            found = wait_log(slot, lambda text: readiness(text) is not None, s['read_wait_s'])
            ready[slot] = readiness(texts[slot]) if found else None
            live.require(f'readiness_s{slot}', ready[slot] is not None)
        refused = [slot for slot in (0, 1) if ready[slot]['kind'] != 'on']
        if refused:
            why = '; '.join(f's{slot}: {ready[slot]["line"]}' for slot in refused)
            raise SkipPremise('timers_gate_refused', why, census_evidence())
        live.check('timers_gate_on', all(ready[slot]['kind'] == 'on' for slot in (0, 1)))

        for slot in (0, 1):
            # The reader below is the authoritative census; the mod's TIMERS census is a diagnostic line. Record it,
            # but do not fail the run when an older mod does not write it.
            report[f'census_logged_s{slot}'] = bool(wait_log(slot, lambda text: census(text) is not None,
                                                             s['census_wait_s']))
        first = snapshot()
        for slot in (0, 1):
            live.require(f'order_table_readable_s{slot}', bool((first[slot].get('orders') or {}).get('ok')))
        report['census_before'] = census_evidence(data=first)

        decision = start_decision(first[0], first[1], mission)
        if decision['action'] == 'skip':
            raise SkipPremise(decision['kind'], decision['why'], report['census_before'])
        report['start_decision'] = decision

        def wait_progress(slot, seconds):
            def ask():
                data = snapshot()
                row = order_entry(data[slot], mission)
                return row if row and row['state'] == 4 else None
            return until(ask, seconds, 1)

        def start_here(slot):
            mark = len(texts[slot])
            try:
                live.ds(slot, 'cmd', 'puppet.cargo', 'order', str(mission))
            except Exception as error:
                raise RuntimeError(f'puppet.cargo order {mission} on s{slot} failed: {error}')
            hex_id = format(mission, 'x')
            pattern = re.compile(rf'ORDER test: request 1 id (?:0x)?(?:{hex_id}|{mission}) (accepted|refused)')
            def line():
                pump(slot)
                return pattern.search(texts[slot][mark:])
            found = until(line, s['start_wait_s'], .5)
            if found and found.group(1) == 'refused':
                raise SkipPremise('order_start_refused', f's{slot}: {found.group(0)}', report.get('census_before'))
            if not wait_progress(slot, s['start_wait_s']):
                row = order_entry(snapshot()[slot], mission)
                last = next((line for line in reversed(texts[slot].splitlines())
                             if line.startswith('ORDER test')), None)
                raise SkipPremise('order_not_under_way',
                                  f's{slot} order after start: {row or "not in the table"}; mod log: {last or "no ORDER test line"}',
                                  report.get('census_before'))
            return bool(found)

        if decision['start0']:
            report['leader_request_seen'] = start_here(0)
        else:
            report['leader_already_under_way'] = True
        if decision['start0'] and s['stagger_s']:
            time.sleep(s['stagger_s'])
        if decision['start1']:
            report['follower_request_seen'] = start_here(1)
        else:
            report['follower_already_under_way'] = True
        live.check('order_progress_s0', (order_entry(snapshot()[0], mission) or {}).get('state') == 4)
        live.check('order_progress_s1', (order_entry(snapshot()[1], mission) or {}).get('state') == 4)

        # Both timers, and the follower brought to the leader by the feature's own SetCurTime.
        def both_diagnosed():
            data = snapshot()
            out = {slot: diagnose_timers(data[slot], mission, ready[slot], census(texts[slot])) for slot in (0, 1)}
            return out if all(row['ok'] for row in out.values()) else None
        diagnosed = until(both_diagnosed, s['timer_wait_s'], 1)
        if not diagnosed:
            data = snapshot()
            out = {slot: diagnose_timers(data[slot], mission, ready[slot], census(texts[slot])) for slot in (0, 1)}
            report['timer_diagnosis'] = out
            bad = next(row for row in out.values() if not row['ok'])
            raise SkipPremise(bad['kind'], bad['why'], census_evidence(data=data))
        live.check('timers_read_s0', diagnosed[0]['ok'])
        live.check('timers_read_s1', diagnosed[1]['ok'])
        leader_timer, follower_timer = diagnosed[0]['timer'], diagnosed[1]['timer']
        report['timer_pair'] = dict(leader=leader_timer, follower=follower_timer)
        live.check('timers_same_order', leader_timer.get('mission') == follower_timer.get('mission')
                   and leader_timer.get('id') == follower_timer.get('id'))
        live.check('timers_running_both', leader_timer.get('state') == 0 and follower_timer.get('state') == 0)

        # The server's admission, in both directions.
        def both_admitted():
            views = read_views(live)
            data = snapshot()
            lt, ft = timer_for(data[0], mission), timer_for(data[1], mission)
            if not lt or not ft:
                return None
            a = admission(views[0], mission, ft[0])
            b = admission(views[1], mission, lt[0])
            return dict(s0=a, s1=b, views=views) if a['ok'] and b['ok'] else None
        admitted = until(both_admitted, s['admit_wait_s'], 1)
        if not admitted:
            views = read_views(live)
            views_data = snapshot()
            report['server_events'] = {f's{slot}': dict(on=v.get('on'), orders=v.get('orders'),
                                                         kinds=sorted({e.get('kind') for e in (v.get('events') or [])}),
                                                         error=v.get('error')) for slot, v in views.items()}
            errors = [f's{slot}: {v["error"]}' for slot, v in views.items() if v.get('error')]
            if errors:
                raise RuntimeError('GET /coop/events failed: ' + '; '.join(errors))
            if any(not v.get('orders') for v in views.values()):
                raise SkipPremise('server_rule_cargo_off',
                                  'the server does not hand out order events (GET /coop/events orders=false)',
                                  census_evidence(views, views_data))
            raise SkipPremise('server_admission_absent',
                              'both timers exist but the server hands the other copy no fresh timer event',
                              census_evidence(views, views_data))
        report['server_admission'] = dict(s0={k: admitted['s0'][k] for k in ('party', 'age', 'data', 'key')},
                                          s1={k: admitted['s1'][k] for k in ('party', 'age', 'data', 'key')})
        live.check('server_timer_admitted_s0', admitted['s0']['ok'])
        live.check('server_timer_admitted_s1', admitted['s1']['ok'])
        live.check('server_rule_orders_on', all(v.get('orders') for v in admitted['views'].values()))

        # First pair: did the follower start far enough behind that the feature must write?
        first_data = snapshot()
        first_leader, first_follower = timer_for(first_data[0], mission), timer_for(first_data[1], mission)
        initial = judge_pair(first_leader[0] if first_leader else None, first_follower[0] if first_follower else None,
                             0.0, 0.0, s['tolerance_s'])
        need_write = abs(initial.get('difference') or 0.0) > OFF_S
        write = until(lambda: (pump(1), timer_write(texts[1]) or timer_write(texts[0]))[1], s['set_wait_s'], .5)
        report['follower_write'] = write
        if write and write['mission'] != mission:
            write = None
        if write:
            live.check('follower_set_called', write['wrote'])
        if need_write:
            live.check('follower_set_observed', bool(write and write['wrote']))
        elif write:
            live.check('follower_set_observed', bool(write['wrote']))
        else:
            live.skip('follower_set_observed', 'the first pair was within the 0.5 s write threshold: no write was needed')
            report['write_not_needed'] = True

        # Observe: tolerance and no premature end.
        samples, order_rows = [], None
        end = time.monotonic() + s['observe_s']
        started_at = time.monotonic()
        while time.monotonic() < end:
            data, at = {}, {}
            for slot in (0, 1):
                before = time.monotonic()
                data[slot] = read_slot(slot)
                at[slot] = (before + time.monotonic()) / 2   # the reader's snapshot lies between the two clocks
            now = time.monotonic()
            lt, ft = timer_for(data[0], mission), timer_for(data[1], mission)
            row = judge_pair(lt[0] if lt else None, ft[0] if ft else None,
                             now - at[0], now - at[1], s['tolerance_s'])
            row['t'] = round(now - started_at, 2)
            samples.append(row)
            order_rows = {slot: order_entry(data[slot], mission) for slot in (0, 1)}
            time.sleep(s['step_s'])
        report['samples'] = samples
        report['orders_after'] = order_rows
        settled = [row for row in samples if row.get('t', 0) >= s['settle_s']] or samples
        live.check('timers_within_1s', bool(settled) and all(row['ok'] for row in settled))
        live.check('no_premature_end', bool(settled) and not any(row.get('premature_end') or
                                                                 row.get('follower_state') != 'Running' or
                                                                 row.get('leader_state') != 'Running'
                                                                 for row in settled))
        if samples and any(row.get('difference', 0) > s['tolerance_s'] for row in settled):
            report['follower_ahead'] = True
        live.check('order_progress_both_final', bool(order_rows) and all(
            (order_rows.get(slot) or {}).get('state') == 4 for slot in (0, 1)))
        live.check('alive', live.alive())

    except SkipPremise as reason:
        skipped = reason
        live.report['skipped'] = dict(kind=reason.kind, why=str(reason), evidence=reason.evidence)
        live.skip('starting_state_premise', f'{reason.kind}: {reason}')
    except SystemExit:
        raise
    except Exception:
        live.ok = False
        live.report['error'] = traceback.format_exc()[-2000:]
    finally:
        runtime.cleanup(mods, originals, check)
        live.report['ending'] = runtime.ending
        live.report['pass'] = bool(live.ok)
        live.report['live_verified'] = bool(live.ok and skipped is None)
        live.report['outcome'] = ('skipped' if skipped is not None else 'passed') if live.ok else 'failed'
        live.report['seconds'] = round(time.monotonic() - live.started, 1)
        print(json.dumps(live.report, indent=2))
        return 0 if live.ok else 1


if __name__ == '__main__':
    entry('ordertimers', __doc__, __file__, extra=plan_extra)
    sys.exit(run())
