#!/usr/bin/env python3
"""B7 acceptance: two games in one timed order keep its mission event timer in step through the game's own SetCurTime.

Two group-play copies on one loopback openstrand-server (friends rules, `cargo` on), both entering the same
timed order. `group_orders`, `share_story_cases` (the case ledger) and `story_timers` are on. The leader starts
the order first, the follower a few seconds later; the follower's countdown must be brought to the leader's
through the timer's own SetCurTime (`TIMERS set ... (SetCurTime called)`), the two elapsed times must agree within
1 s, neither game's order may end or fail while the other's timer still runs, and both timers must reach the
server (`GET /coop/events`, kind `timer`) with a fresh age. Usage: ordertimers_smoke.py TAG [--dry|--plan]
(dskit smoke ordertimers TAG).

`ORDERTIMERS_PROBE=1` also sets the mod's read-only `lab_mission_start_probe` on both copies and copies every
`MSTART` line each copy wrote into the report (`mstart`).

The order. Only one timed order with a validated native id is used: display no. 38, `[URGENT] Emergency
Provisions Delivery: South Knot City`, a 20-minute main story order whose native mission is 0x10e (270). The display
number/native-id pair comes from the private research order book (2026-12-05; it maps display no. 38 to 0x10e
in the lab goal dump). No other timed order there has a native id, so this smoke never guesses one and never
tries a second. A story order is shared through the case ledger (`share_story_cases`), not the group-order
party (that party is only for standard orders); both copies therefore start it themselves.

The default baseline `ep3-28h` reads this order's table state as Available. That state is not takeability: only the
sender terminal's own list decides what it offers (a live walk found the table Available for an order the terminal
did not list). The opt-in native start walks to Lake Knot City, the order's actual sender: the Distribution Center
south of Lake Knot City held only display nos. 36 and 37 (live, 2026-12-12). `ORDERTIMERS_SAVE` selects another
baseline (`NAME` or `NAME --only SAVE`). The smoke reads both order
tables and timer managers before it requests the order.
If the order is unavailable, the timer never appears, or its countdown stays StandBy, paused or ended, the smoke
records a read-only census (both games' timer managers and their `TIMERS` lines, the order rows, the
order's unit/cargo rows, its goal point, the other player's caseready announcements, the server's event view and
rules) and ends with `outcome: skipped` and the exact blocker. A skip never claims the feature was verified.

The countdown's native trigger. The game creates the order's `DSMissionEventTimer` (state StandBy, elapsed 0) with the
order, but only the order's mission graph starts it: the graph's `StartMissionEventTimer` command (0x33c9780) looks the
timer up (0x33ccdb0) and calls its `Start` virtual (vtable +0x8, 0x3350e80), which the per-timer update (0x3356720)
turns into Running (and posts CountStart). The lab start request (0x33b80a0, what `puppet.cargo order` calls) only
queues the order start and runs no graph. By default the smoke never forces a start or a SetCurTime of its own: a
StandBy timer is recorded as the missing native stage and the run is skipped.

`ORDERTIMERS_START_TIMER=lab` opts in to a lab-only mod verb (`timerstart MISSION TIMER`) that calls the same Start
virtual on one exact timer when both copies hold it at StandBy: s0 first, s1 after `ORDERTIMERS_STAGGER_S`, then the
unchanged sync stages. Its report says `timer_start.native_trigger: false`, so such a run proves the timer sync, never
the native trigger. The verb refuses unless the pins verify, the timer object and its Start slot are the pinned ones,
and the state is StandBy (2) or not started (-1); it is refused in a release build.

The end hold is not exercised here: the mod's SetCurTime path writes only a follower's timer, and no lab verb sets the
leader's timer near its limit, so an end stage would need a new write. The observation stage's `no_premature_end` is
the end-related check this smoke makes.

The story sharing prerequisites. A story order's countdown is shared through `share_story_cases`, not a group-order party,
and needs no cargo. Its cases are shared only with at least two case rows of the order, one goal point, and a fresh
`caseready` announcement from another player (mod/storycases.cpp). `puppet.cargo goal` (read-only) and the reader's unit/cargo rows record which are present, and
`GET /coop/events` records the announcements seen; a missing one is reported, never filled in by the harness.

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
import ordertimers_native as native

# The only timed order this kit starts. Source: the private research order book (2026-12-05), whose display
# number -> native id table comes from the lab goal dump. Do not add a display number without a native id.
TIMED_ORDERS = {
    'order-38': dict(
        key='order-38', mission=0x10e, display=38, limit_s=1200.0,
        name='[URGENT] Emergency Provisions Delivery: South Knot City',
        title='Emergency Provisions Delivery: South Knot City',
        sender='lake-knot', checkpoint='ep3-28h',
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


def mstart_lines(text):
    """The lab mission start probe's lines (MSTART) in one copy's log, in order."""
    return [line for line in (text or '').splitlines() if line.startswith('MSTART')]


def settings():
    """The scenario's inputs and waits from the environment; invalid values are refused before any live action."""
    key = os.environ.get('ORDERTIMERS_ORDER', DEFAULT_ORDER).strip()
    if key not in TIMED_ORDERS:
        raise ValueError(f'ORDERTIMERS_ORDER: {" or ".join(TIMED_ORDERS)} (validated timed orders only)')
    order = dict(TIMED_ORDERS[key])
    baseline = parse_baseline(os.environ.get('ORDERTIMERS_SAVE', DEFAULT_SAVE))
    start_mode = os.environ.get('ORDERTIMERS_START', 'lab').strip().lower()
    if start_mode not in ('lab', 'native'):
        raise ValueError('ORDERTIMERS_START: lab (the default, puppet.cargo order) or native (the guarded terminal UI)')
    if start_mode == 'native':
        confirmed = native.CHECKPOINT['save']
        sender = native.sender_for(order)
        if baseline != [confirmed]:
            raise ValueError(f'ORDERTIMERS_START=native needs the confirmed checkpoint {confirmed} '
                             f'(ORDERTIMERS_SAVE={confirmed}); {sender["name"]} is the order\'s confirmed terminal')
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
    depart = float(os.environ.get('ORDERTIMERS_DEPART_M', '0'))
    goto = parse_point(os.environ.get('ORDERTIMERS_GOTO', ''))
    if goto and start_mode != 'native':
        raise ValueError('ORDERTIMERS_GOTO needs ORDERTIMERS_START=native (it moves the porter after Head out)')
    if goto and depart:
        raise ValueError('ORDERTIMERS_GOTO and ORDERTIMERS_DEPART_M are two ways to move; give one')
    arrive_wait = float(os.environ.get('ORDERTIMERS_ARRIVE_WAIT_S', '90' if goto else '0'))
    if not 0 <= arrive_wait <= 300:
        raise ValueError('ORDERTIMERS_ARRIVE_WAIT_S must be 0..300')
    bare = os.environ.get('ORDERTIMERS_BARE', '') == '1'
    if bare and start_mode != 'native':
        raise ValueError('ORDERTIMERS_BARE needs ORDERTIMERS_START=native (a control of the game\'s own order start)')
    probe = os.environ.get('ORDERTIMERS_PROBE', '') == '1'
    walk = float(os.environ.get('ORDERTIMERS_WALK_S', '0'))
    if not 0 <= walk <= 240:
        raise ValueError('ORDERTIMERS_WALK_S must be 0..240')
    if walk and start_mode != 'native':
        raise ValueError('ORDERTIMERS_WALK_S needs ORDERTIMERS_START=native (it walks out after Head out)')
    walk_key = os.environ.get('ORDERTIMERS_WALK_KEY', 'S').strip().upper()
    if walk_key not in ('W', 'A', 'S', 'D'):
        raise ValueError('ORDERTIMERS_WALK_KEY: W, A, S or D (S, the default, walks away from the terminal it faces)')
    if not 0 <= depart <= 400:
        raise ValueError('ORDERTIMERS_DEPART_M must be 0..400')
    if depart and start_mode != 'native':
        raise ValueError('ORDERTIMERS_DEPART_M needs ORDERTIMERS_START=native (it leaves the sender after Head out)')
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
    # Opt-in lab timer start (lab builds only): the order's own trigger may not run in a fixture. Empty or "none"
    # keeps the smoke a proof of the native trigger; "lab" starts the timer through the lab verb and says so.
    start_timer = os.environ.get('ORDERTIMERS_START_TIMER', '').strip().lower()
    if start_timer in ('', 'none', 'off', '0'):
        start_timer = ''
    elif start_timer != 'lab':
        raise ValueError('ORDERTIMERS_START_TIMER: lab (opt-in), or unset/empty')
    return dict(order=order, mission=order['mission'], baseline=baseline, start_mode=start_mode,
                start_timer=start_timer,
                stagger_s=stagger, observe_s=observe, settle_s=settle, tolerance_s=tolerance, step_s=step,
                start_wait_s=start_wait, timer_wait_s=timer_wait, admit_wait_s=admit_wait, set_wait_s=set_wait,
                read_wait_s=read_wait, census_wait_s=census_wait, depart_m=depart,
                walk_s=walk, walk_key=walk_key, goto=goto, arrive_wait_s=arrive_wait,
                bare=bare, probe=probe)


def parse_point(text):
    """ORDERTIMERS_GOTO: 'X,Y,Z' in kit coordinates (Z up), or '' for none. Order 38's countdown starts only near the
    tar-swamp scene by South Knot City (docs/reference/features/order-timers.md), far from the sender."""
    text = (text or '').strip()
    if not text:
        return None
    try:
        point = [float(v) for v in text.split(',')]
    except ValueError:
        raise ValueError('ORDERTIMERS_GOTO must be X,Y,Z') from None
    if len(point) != 3 or not all(math.isfinite(v) and abs(v) < 10000 for v in point):
        raise ValueError('ORDERTIMERS_GOTO must be X,Y,Z, each finite and inside the map')
    return point


def depart_point(sender, metres):
    """The point METRES out from the sender's delivery point on its approach side (front_deg, 0 = +x, 90 = +y), 20 m
    above it so the goto settles onto the ground. b7-cutscene9: after the native Head out both orders were Progress with
    their timer at StandBy; the countdown may wait for the porter to leave the facility."""
    angle = math.radians(float(sender['front_deg']))
    x, y, z = sender['goal']
    return [round(x + math.cos(angle) * metres, 2), round(y + math.sin(angle) * metres, 2), round(z + 20.0, 2)]


WALK_CHUNK_MS = 10000
# A persistent fact ep3-28h has set (order 16 is done there): read next to order 38's facts, it tells an unset fact from
# a reader that finds none.
CONTROL_FACT = 'ldfp_00120_success'
# ORDERTIMERS_BARE: the story-sharing features a bare control run turns off (each is a config key of the mod).
# group_orders stays on with story_timers: the timers feature says nothing without it (b7-bare14).
BARE_OFF = ('share_story_cases', 'case_ledger', 'story_facts', 'story_steps', 'order_gate', 'order_hide',
            'cutscene_follow')


def carried_at(data, mission):
    """Where MISSION's first cargo row is (the carried cargo moves with the porter), rounded; None when unread."""
    rows = [c for c in ((data.get('cargo') or {}).get('entries') or []) if c.get('mission') == mission and c.get('at')]
    return [round(float(v), 1) for v in rows[0]['at']] if rows else None


def plan_extra():
    s = settings()
    o = s['order']
    sender = native.sender_for(o)
    native_ui = s['start_mode'] == 'native'
    start_steps = [
        'leader (s0): puppet.cargo order 270 through the game\'s own start request; wait for Progress',
        f'wait {s["stagger_s"]:g} s (natural divergence: the follower\'s timer starts late)',
        'follower (s1): puppet.cargo order 270; wait for Progress and for both timer rows',
    ]
    if native_ui:
        start_steps = [
            f'leader (s0): native UI start at {sender["name"]} (stance '
            f'{", ".join(str(v) for v in sender["stance"])}, then a bounded observed walk-in search '
            f'from {", ".join(str(v) for v in sender["goal"])}); hold F and verify TerminalOperation',
            'leader (s0): guarded Take on Orders -> Orders for Sam; scan for the exact [Order No. 38] '
            f'{native.ORDER_TITLE} row (never another row), summary -> Select -> Accept Order(s) -> Head out',
            'leader (s0): verify native order 0x10e is Progress and no other order became Progress; otherwise skip',
            f'wait {s["stagger_s"]:g} s (natural divergence: the follower\'s timer starts late)',
            'follower (s1): the same guarded native acceptance after the leader; verify the exact order and no '
            'other newly-Progress order, or skip with the missing UI state',
        ]
    if s['start_timer'] == 'lab':
        start_steps.append(
            'both: while both copies hold the order timer at StandBy, call the lab verb timerstart MISSION TIMER '
            f'on s0, wait for it Running, then the same on s1 after {s["stagger_s"]:g} s; report '
            'timer_start.native_trigger false (this is not a proof of the native trigger), then run the unchanged '
            'sync stages')
    return dict(settings=s, writes_game=True, live_verified=False, copies=2, baseline=' '.join(s['baseline']),
                start_mode=s['start_mode'], start_timer=s['start_timer'],
                order=dict(key=o['key'], mission=o['mission'], mission_hex=format(o['mission'], 'X'),
                           display=o['display'], limit_s=o['limit_s'], name=o['name'], source=o['source']),
                native=dict(enabled=native_ui, writes_timers=s['start_timer'] == 'lab',
                            sender_terminal=dict(sender),
                            checkpoint=dict(native.CHECKPOINT),
                            order=dict(display=o['display'], mission=o['mission'], title=native.ORDER_TITLE,
                                       name=o['name']),
                            steps=[f'hold F at the {sender["name"]} delivery terminal (bounded walk-in search '
                                   'from the static delivery point) and verify TerminalOperation',
                                   'Take on Orders -> Orders for Sam',
                                   'scan the list monotonically for the exact [Order No. 38] title and verify '
                                   'number+title before ENTER; a repeated row is a positive wrap, then page the '
                                   "Mission page's tabs (RB/LB, at most four) and scan the next list",
                                   'summary -> Select; verify the exact title is still shown',
                                   'Accept Order(s) only with the exact row focused; Delivery Preparation -> Head out',
                                   'read the order table: 0x10e Progress and no other order newly Progress'],
                            guards=['exact Order No. 38 + full title', 'exact Take on Orders row',
                                    'exact Orders for Sam row', 'exact summary title', 'no cancel dialog',
                                    'no other order accepted', 'monotonic scan: no row or tab is visited twice',
                                    'a list wrap is a positive end, never a scroll timeout',
                                    'tab paging is bounded to the four Mission tab slots'],
                            page_keys=list(native.TAB_KEYS),
                            commands=['puppet.ride place',
                                      'pad.script: tap C/key F 2000/tap ENTER/tap DOWN/tap UP/press RB/press LB',
                                      'pad.script: point 0.28 0.578 LMB (Accept Order(s))',
                                      'ordertimers_read.py --all-orders (read-only order transitions)']),
                steps=[
                    'both: launch on one loopback server with group_orders, share_story_cases, case_ledger and story_timers on',
                    'both: wait for TIMERS on (or its exact refusal), a TIMERS census line and a readable timer manager',
                    'both: read the order row of native mission 0x10e (display no. 38) and the timer manager (read-only census)',
                    'absent/not Available: record the census and the blocker, make no write, end as skipped',
                    *start_steps,
                    'read both games\' timers: same id/limit, both Running, within 1.0 s, neither ended',
                    'timer not Running: record the read-only missing-stage evidence (units, cargo, goal point, caseready roster) and skip; never force a start',
                    'wait for the mod\'s TIMERS set/hold line on the follower; it must say SetCurTime called when a write is needed',
                    'server: GET /coop/events with each game\'s notice token lists the other game\'s timer (fresh age, party)',
                    f'observe both timers for {s["observe_s"]:g} s: elapsed difference <= {s["tolerance_s"]:g} s and no premature end',
                    'ending: stop, configs restored, fault records, saves, both slots verified, ep1 restored'],
                findings=['census (both timer managers, both TIMERS lines, order rows, server events and rules)',
                          'missing native stage (timer state, unit/cargo rows, goal points, caseready roster)',
                          'lab timer start when opted in (verb line, each copy\'s state after it, native_trigger false)',
                          'timer pair (id, mission, limit, elapsed, difference, state) per sample',
                          'follower write (TIMERS set/hold line with SetCurTime called or not called)',
                          'server admission (party, age, data) for both directions',
                          'native acceptance (terminal UI, exact-order guards, preparation steps, order transitions)',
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


def order_changes(before, after, limit=24):
    """Every order whose state, result or flags changed between two `--all-orders` documents (bounded evidence)."""
    old = (before or {}).get('entries') or {}
    rows = []
    for key, row in sorted(((after or {}).get('entries') or {}).items()):
        previous = old.get(key)
        if previous is None or any(previous.get(k) != row.get(k) for k in ('state', 'result', 'flags')):
            rows.append(dict(id_hex=key, display=row.get('display'),
                             before={k: (previous or {}).get(k) for k in ('state', 'result', 'flags')},
                             after={k: row.get(k) for k in ('state', 'result', 'flags')}))
    return rows[:limit]


def newly_progress(before, after, mission):
    """The other orders that reached Progress between two `--all-orders` documents (never MISSION itself)."""
    old = (before or {}).get('entries') or {}
    rows = []
    for key, row in ((after or {}).get('entries') or {}).items():
        if row.get('state') != 4 or int(row.get('id') or -1) == int(mission):
            continue
        previous = old.get(key)
        if previous is None or previous.get('state') != 4:
            rows.append(row)
    return sorted(rows, key=lambda row: row.get('id') or 0)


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


RUNNING = 0
# The one native path that starts an order's countdown (traced statically in the RE atlas): the mission graph command
# StartMissionEventTimer (0x33c9780) looks the timer up (0x33ccdb0) and calls the timer's Start virtual (vtable +0x8,
# 0x3350e80), which sets the ask byte so the per-timer update (0x3356720) enters Running and posts CountStart. The lab's
# start request (0x33b80a0, `puppet.cargo order`) only queues the order: it runs no mission graph, so the timer the game
# creates with the order stays StandBy. No other function calls the timer lookup; no code refs the Start function.
NATIVE_START = ('the countdown starts through the mission graph\'s StartMissionEventTimer command (0x33c9780), '
                'which calls the timer Start virtual (vtable +0x8, 0x3350e80); the lab order request (0x33b80a0) '
                'queues the order and does not run its graph')
STAGE_PREFIXES = ('TIMERS', 'STORYCASES', 'CASES orders under way', 'ORDER test', 'ORDER goal')
GOAL_ID = re.compile(r'^ORDER goal id (?:0x)?([0-9a-fA-F]+)\b')


def running_timers(rows):
    """The rows whose state is Running (the only state a countdown advances in)."""
    return [t for t in rows if t.get('state') == RUNNING]


def lab_start_decision(first, second):
    """What the opt-in lab timer start does with the two copies' timer rows: 'start' (both StandBy, same id), 'already'
    (both Running before the verb) or 'skip' with the reason. A mixed or absent pair is never started: it is not the
    fixture the verb is for."""
    if not first or not second:
        return 'skip', 'the two copies do not both hold the order timer'
    if first.get('id') != second.get('id'):
        return 'skip', 'the two copies hold different timer ids'
    states = (first.get('state'), second.get('state'))
    if states == (RUNNING, RUNNING):
        return 'already', 'both timers were already Running before the lab verb: the native trigger ran'
    if states == (2, 2):
        return 'start', ''
    return 'skip', f'the timers are in states {states[0]} and {states[1]}, not both StandBy (2)'


def timer_stage(data, mission):
    """Each copy's timer rows of MISSION and whether a countdown actually runs: the missing-stage verdict, read-only.

    A row that exists but is StandBy/Paused/Ended is the game having created the order's timer without starting its
    countdown; diagnose_timers accepts any started row, so this stage is what tells the two apart."""
    out = {}
    for slot in (0, 1):
        rows = timer_for(data.get(slot) or {}, mission)
        states = sorted({t.get('state_name') or str(t.get('state')) for t in rows})
        out[f's{slot}'] = dict(timers=rows, running=bool(running_timers(rows)),
                               states=states or ['absent'])
    return out


def native_stage_why(stage):
    """"the countdown was never started", in the log's own timer terms, with the native trigger named; '' if running."""
    parts = []
    for slot in (0, 1):
        row = stage.get(f's{slot}') or {}
        if not row.get('timers'):
            parts.append(f's{slot}: no timer row for the order')
        elif not row.get('running'):
            elapsed = min((float(t.get('elapsed') or 0.0) for t in row['timers']), default=0.0)
            parts.append(f's{slot}: the timer exists at {" / ".join(row.get("states") or [])} with elapsed {elapsed:g} s')
    if not parts:
        return ''
    return ('the order is Progress but its native mission event timer did not start ('
            + '; '.join(parts) + '). ' + NATIVE_START + '.')


def stage_verdict(stage, evidence=None):
    """The missing-native-stage skip when no copy's countdown runs: (kind, why), else None.

    EVIDENCE (when built) adds the story-sharing prerequisites the same run saw; they are reported next to the native
    stage, never used to fake a running timer."""
    if all(row.get('running') for row in stage.values()):
        return None
    why = native_stage_why(stage)
    missing = ((evidence or {}).get('share_story_cases') or {}).get('missing') or []
    if missing:
        why += ' share_story_cases is also not satisfied: ' + '; '.join(missing) + '.'
    start = (evidence or {}).get('timer_start') or {}
    if start.get('mode') == 'lab' and start.get('native_trigger') is False:
        why += (' The opt-in lab timer-start verb was used (native_trigger false, result '
                + str(start.get('result')) + '): this run is not evidence of the native trigger.')
    return 'timer_not_started', why


def stage_lines(text, limit=16):
    """The newest bounded log lines that tell the stage: timers, story cases, under-way orders and order tests/goals."""
    rows = [line for line in text.splitlines() if line.startswith(STAGE_PREFIXES)]
    return rows[-limit:]


def goal_rows(text, mission):
    """The newest `ORDER goal` row of MISSION (puppet.cargo goal, read-only): point count and whether one was found.

    The log keeps every earlier read, so one row per id (the last one) is returned: a repeated read of the same order
    cannot look like several goal points."""
    out = {}
    for line in text.splitlines():
        match = GOAL_ID.match(line)
        if not match:
            continue
        try:
            mid = int(match.group(1), 16)
        except ValueError:
            continue
        if mid != int(mission):
            continue
        points = re.search(r'\bpoints (-?\d+)$', line)
        out[mid] = dict(id=mid, points=int(points.group(1)) if points else None,
                        found=' none:' not in line, line=line)
    return list(out.values())


def under_way(text, mission):
    """Whether the newest `CASES orders under way:` line lists MISSION, or None when no such line was logged yet."""
    rows = re.findall(r'^CASES orders under way:(.*)$', text, re.M)
    if not rows:
        return None
    line = rows[-1].strip()
    if not line or line == 'none':
        return False
    return bool(re.search(rf'(?<!\d){int(mission)}\(', line))


def story_events(view, mission):
    """The newest caseready row per player for MISSION in one game's `GET /coop/events` view (the story-case roster).

    The server keeps a day of announcements and a player says his again every 10 s, so only the newest row of each
    (own, party) is kept; the value is kept as said (0: withdrawn), and `peers` counts the fresh non-zero ones."""
    out = {}
    for event in (view or {}).get('events') or []:
        if event.get('kind') != 'caseready' or event.get('key') != int(mission):
            continue
        row = dict(kind='caseready', key=event.get('key'), value=event.get('value'),
                   party=event.get('party'), age=event.get('age'), own=bool(event.get('own')),
                   by_name=event.get('by_name'), stamp=event.get('stamp'))
        key = (row['own'], row['party'])
        old = out.get(key)
        if old is None or (row.get('stamp') or 0) >= (old.get('stamp') or 0):
            out[key] = row
    return list(out.values())


def share_prerequisites(data, views, texts, mission, rules=None):
    """The share_story_cases prerequisites the run can see, read-only: case rows, goal points and the caseready roster.

    A story order is shared only with at least two case rows, one goal point, and a fresh caseready announcement from
    another player (mod/storycases.cpp). The timer then counts as shared in the mod (`TIMERS census ... shared here > 0`)
    and is said to the server. This records which of those was absent; it never substitutes a timer or an announcement."""
    out = dict(mission=mission, slots={}, missing=[])
    if rules and rules.get('story_cases') == 'off':
        out['missing'].append('the server rule story_cases is off')
    if rules and rules.get('cargo') not in (None, 'on'):
        out['missing'].append(f'the server rule cargo is {rules.get("cargo")}, not on')
    for slot in (0, 1):
        row = data.get(slot) or {}
        units = row.get('units') or dict(ok=False, why='not read')
        cargo = row.get('cargo') or dict(ok=False, why='not read')
        goals = goal_rows(texts[slot], mission)
        ready = story_events(views.get(slot), mission)
        peers = sorted({int(e['party']) for e in ready
                        if not e.get('own') and isinstance(e.get('party'), int)
                        and int(e.get('value') or 0) > 0})
        out['slots'][f's{slot}'] = dict(units=units, unit_rows=len(units.get('entries') or []),
                                        cargo=cargo, cargo_rows=len(cargo.get('entries') or []),
                                        goals=goals, under_way=under_way(texts[slot], mission),
                                        caseready=ready, peers=peers)
        if units.get('ok') and len(units.get('entries') or []) < 2:
            out['missing'].append(f's{slot}: {len(units.get("entries") or [])} case row(s) of the order; '
                                  f'share_story_cases needs at least two')
        if not units.get('ok'):
            out['missing'].append(f's{slot}: the unit table is unreadable ({units.get("why") or "unknown"})')
        if any((g.get('points') or 0) > 1 for g in goals):
            out['missing'].append(f's{slot}: the order has more than one goal point')
        if not peers:
            out['missing'].append(f's{slot}: no other player\'s fresh caseready announcement for the order')
    out['missing'] = sorted(set(out['missing']))
    return out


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


def configure(c, slot, s):
    """The config of both copies: group play, the timers and, with ORDERTIMERS_PROBE, the read-only mission start probe."""
    c.update(group_orders=True, share_story_cases=True, case_ledger=True, story_timers=True, strand_notices=True)
    if s.get('probe'):
        # Lab only: read-only detours on the mission start transition; the mod writes no game memory for it.
        c.update(lab_mission_start_probe=True)
    if s.get('bare'):
        # Control (opt-in): the order's own start with every story-sharing feature off, so a fact or timer the game
        # leaves unset is the game's, not ours. story_timers and group_orders stay on: they only read until a countdown
        # runs.
        c.update({key: False for key in BARE_OFF})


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

    def pump(slot):
        texts[slot] = live.log(slot)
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

    def order_facts():
        """Order 38's countdown trigger facts in each copy, with CONTROL_FACT (read-only, best effort: a failed read is
        recorded)."""
        out = {}
        for slot in (0, 1):
            try:
                out[f's{slot}'] = runtime.reader(slot, 'objectives.py', '--json', 'facts=order38',
                                                 f'fact={CONTROL_FACT}')
            except Exception as error:
                out[f's{slot}'] = dict(error=repr(error)[-300:])
        return out

    def snapshot():
        out = {}
        for slot in (0, 1):
            try:
                out[slot] = read_slot(slot)
            except Exception as error:
                out[slot] = dict(error=repr(error)[-300:], timers=dict(ok=False, why='reader failed'),
                                 orders=dict(ok=False, why='reader failed', entries={}),
                                 units=dict(ok=False, why='reader failed', entries=[]),
                                 cargo=dict(ok=False, why='reader failed', entries=[]))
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

    def policy_rules():
        """The server's rules, read-only (GET /coop/policy): story_cases tells whether any caseready can be expected."""
        try:
            policy = live.http('GET', '/coop/policy')
        except Exception as error:
            return dict(error=repr(error)[-300:]), {}
        if not isinstance(policy, dict):
            return dict(error=f'unexpected policy answer {type(policy).__name__}'), {}
        rules = {}
        for item in policy.get('settings') or []:
            if isinstance(item, dict) and item.get('key') is not None:
                rules[str(item['key'])] = item.get('value')
        return policy, rules

    def read_goal(slot):
        """`puppet.cargo goal` (read-only): the order's delivery point and how many points it has, in the mod's log."""
        mark = len(texts[slot])
        try:
            live.ds(slot, 'cmd', 'puppet.cargo', 'goal', str(mission))
        except Exception:
            pass   # an unreadable goal is evidence, never a failed premise
        pump(slot)
        return goal_rows(texts[slot][mark:], mission)

    def stage_evidence(data=None, views=None, read_goal_now=True):
        """Bounded, read-only evidence for a missing countdown or admission: both timer/case views and the story roster."""
        data = snapshot() if data is None else data
        policy, rules = policy_rules()
        if read_goal_now:
            for slot in (0, 1):
                read_goal(slot)
        views = read_views(live) if views is None else views
        evidence = census_evidence(views, data)
        prereq = share_prerequisites(data, views, texts, mission, rules)
        for slot in (0, 1):
            row = data.get(slot) or {}
            evidence[f's{slot}'].update(
                units=row.get('units'), cargo=row.get('cargo'),
                stage_lines=stage_lines(texts[slot]),
                goals=goal_rows(texts[slot], mission),
                under_way=under_way(texts[slot], mission))
        evidence['native_timer_start'] = NATIVE_START
        evidence['timer_start'] = report.get('timer_start')
        evidence['share_story_cases'] = prereq
        # Only the rules this evidence needs, never the policy's player names.
        rules_seen = {key: rules[key] for key in ('cargo', 'story_cases', 'story_finish', 'story_early_finish')
                      if key in rules}
        evidence['policy'] = rules_seen if rules_seen or not policy.get('error') else dict(error=policy['error'])
        return evidence

    try:
        live.setup(lambda c, slot: configure(c, slot, s), baseline=tuple(s['baseline']), launch=False)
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
        report['census_before'] = stage_evidence(data=first)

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

        def read_all_orders(slot):
            """Every order row in one process (`ordertimers_read.py --all-orders`, read-only)."""
            data = runtime.reader(slot, 'ordertimers_read.py', '--all-orders')
            return data.get('orders') or {}

        def native_start(slot):
            """Accept the exact Order 38 through the game's terminal UI, then verify only it became Progress."""
            before, before_note = None, None
            try:
                before = read_all_orders(slot)
                before_note = len(before.get('entries') or {})
            except Exception as error:   # evidence, never a reason to skip the guarded exact-order checks
                before_note = repr(error)[-300:]
            evidence = dict(slot=slot, start_mode='native', sender=dict(native.sender_for(s['order'])),
                            checkpoint=dict(native.CHECKPOINT), all_orders_before=before_note)
            try:
                result = native.accept_order(live, slot, s['order'],
                                             read_order=lambda target: order_entry(snapshot()[target], mission),
                                             aside=[other for other in (0, 1) if other != slot],
                                             max_seconds=max(90.0, s['start_wait_s'] * 6), evidence=evidence)
            except native.NativeStop as reason:
                evidence.update(kind=reason.kind, why=str(reason))
                evidence.update(reason.evidence)
                report.setdefault('native', {})[f's{slot}'] = evidence
                raise SkipPremise(reason.kind, f's{slot}: {reason}', evidence)
            evidence = result
            report.setdefault('native', {})[f's{slot}'] = evidence
            if not wait_progress(slot, s['start_wait_s']):
                row = order_entry(snapshot()[slot], mission)
                # What the acceptance did change, and where the game is now (b7-confirm6: Head out done, order 38
                # still Available with flags 72 -> 76).
                try:
                    evidence['order_changes'] = order_changes(before, read_all_orders(slot))
                except Exception as error:
                    evidence['order_changes'] = repr(error)[-300:]
                evidence['ui_after'] = (live.ui(slot) or '')[:400]
                raise SkipPremise('order_not_under_way',
                                  f's{slot} after native acceptance: {row or "not in the table"}', evidence)
            after, after_note = None, None
            try:
                after = read_all_orders(slot)
                after_note = len(after.get('entries') or {})
            except Exception as error:
                after_note = repr(error)[-300:]
            result['all_orders_after'] = after_note
            if before is not None and after is not None:
                wrong = newly_progress(before, after, mission)
                result['newly_progress'] = wrong
                if wrong:
                    raise SkipPremise('wrong_order_accepted',
                                      f's{slot}: native acceptance also made Progress '
                                      + ', '.join(row['id_hex'] for row in wrong), evidence)
            return True

        start = native_start if s['start_mode'] == 'native' else start_here
        report['start_mode'] = s['start_mode']
        if decision['start0']:
            report['leader_request_seen' if s['start_mode'] == 'lab' else 'leader_native_seen'] = start(0)
        else:
            report['leader_already_under_way'] = True
        if decision['start0'] and s['stagger_s']:
            time.sleep(s['stagger_s'])
        if decision['start1']:
            report['follower_request_seen' if s['start_mode'] == 'lab' else 'follower_native_seen'] = start(1)
        else:
            report['follower_already_under_way'] = True
        live.check('order_progress_s0', (order_entry(snapshot()[0], mission) or {}).get('state') == 4)
        live.check('order_progress_s1', (order_entry(snapshot()[1], mission) or {}).get('state') == 4)
        if s['start_mode'] == 'native':
            if decision['start0']:
                live.check('native_order_s0', bool((report.get('native') or {}).get('s0')))
            if decision['start1']:
                live.check('native_order_s1', bool((report.get('native') or {}).get('s1')))

        if s.get('depart_m') or s.get('goto'):
            # Leave the sender (opt-in): both porters go out from the facility, or to an explicit point, before the
            # timers are read.
            point = s.get('goto') or depart_point(native.sender_for(s['order']), s['depart_m'])
            report['depart'] = dict(metres=s.get('depart_m'), at=point, lines={})
            for slot in (0, 1):
                got = None
                for _ in range(4):
                    mark = len(live.log(slot))
                    live.ds(slot, 'cmd', 'puppet.ride', 'goto', *('%.2f' % v for v in point))
                    got = until(lambda: re.search(r'^RIDE goto (?:done|refused)[^\n]*', live.log(slot)[mark:], re.M),
                                15, .5)
                    if got and got.group(0).startswith('RIDE goto done'):
                        break
                    time.sleep(3)
                report['depart']['lines'][f's{slot}'] = got.group(0)[:200] if got else None
            live.check('departed_s0', (report['depart']['lines'].get('s0') or '').startswith('RIDE goto done'))
            live.check('departed_s1', (report['depart']['lines'].get('s1') or '').startswith('RIDE goto done'))

        if s.get('arrive_wait_s'):
            # After the move: wait (bounded, read-only) for each copy's countdown, with order 38's trigger facts
            # before and after (objectives.py facts=order38).
            arrive = report['arrive'] = dict(wait_s=s['arrive_wait_s'], facts_before=order_facts(), started={})
            began = time.monotonic()
            while time.monotonic() - began < s['arrive_wait_s']:
                stage = timer_stage(snapshot(), mission)
                for slot in (0, 1):
                    if stage[f's{slot}']['running'] and f's{slot}' not in arrive['started']:
                        arrive['started'][f's{slot}'] = round(time.monotonic() - began, 1)
                if len(arrive['started']) == 2:
                    break
                time.sleep(3)
            arrive['facts_after'] = order_facts()

        if s.get('walk_s'):
            # Walk out (opt-in): order 38's countdown belongs to its bomb-carry script, whose update counts the distance
            # carried (FirstCountDistance / NextCountDistanceDifference); a goto covers none of it. Both porters hold the
            # walk key in WALK_CHUNK_MS stretches and each copy's timer is read between them, read-only.
            walk = report['walk'] = dict(seconds=s['walk_s'], key=s['walk_key'], chunks=[], started={})
            walked = 0.0
            while walked < s['walk_s']:
                ms = int(min(WALK_CHUNK_MS, (s['walk_s'] - walked) * 1000))
                for slot in (0, 1):
                    live.ds(slot, 'pad', f"key {s['walk_key']} {ms}", 'wait 300')
                time.sleep(ms / 1000.0 + 1.5)
                walked += ms / 1000.0
                data = snapshot()
                stage = timer_stage(data, mission)
                chunk = dict(walked_s=walked, at={})
                for slot in (0, 1):
                    row = stage[f's{slot}']
                    chunk[f's{slot}'] = dict(states=row['states'], elapsed=[t.get('elapsed') for t in row['timers']])
                    chunk['at'][f's{slot}'] = carried_at(data.get(slot) or {}, mission)
                    if row['running'] and f's{slot}' not in walk['started']:
                        walk['started'][f's{slot}'] = walked
                walk['chunks'].append(chunk)
                if all(stage[f's{slot}']['running'] for slot in (0, 1)):
                    break
            report.setdefault('optional', {})['walk_started_countdown'] = dict(
                result='pass' if len(walk['started']) == 2 else 'skipped',
                reason=f"countdown running after walking {walk['started']} s" if walk['started']
                else f"no countdown after {walked:g} s of walking")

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
            raise SkipPremise(bad['kind'], bad['why'], stage_evidence(data=data))
        live.check('timers_read_s0', diagnosed[0]['ok'])
        live.check('timers_read_s1', diagnosed[1]['ok'])
        leader_timer, follower_timer = diagnosed[0]['timer'], diagnosed[1]['timer']
        report['timer_pair'] = dict(leader=leader_timer, follower=follower_timer)
        live.check('timers_same_order', leader_timer.get('mission') == follower_timer.get('mission')
                   and leader_timer.get('id') == follower_timer.get('id'))

        # Opt-in lab timer start (lab builds only). The game's own StartMissionEventTimer may not run in a fixture, so
        # the countdown can stay StandBy. This starts it through the timer's own Start virtual, exactly as that command
        # does, one copy at a time. The report says native_trigger false, so the run is never evidence of the native
        # trigger; the existing sync stages below run unchanged.
        timer_start = report['timer_start'] = dict(
            mode=s['start_timer'] or 'none', native_trigger=True, result='not_requested', lines={}, started={})
        if s['start_timer'] == 'lab':
            def timer_rows():
                data = snapshot()
                out = {}
                for slot in (0, 1):
                    rows = timer_for(data[slot], mission)
                    out[slot] = rows[0] if rows else None
                return out

            pair = until(lambda: (lambda rows: rows if all(rows.values()) else None)(timer_rows()),
                         s['timer_wait_s'], 1)
            action, why = lab_start_decision(pair.get(0) if pair else None, pair.get(1) if pair else None)
            timer_start['decision'] = dict(action=action, why=why)
            if action == 'already':
                timer_start.update(result='already_running', why=why)
            elif action == 'skip':
                timer_start.update(result='skipped', why=why)
            else:
                timer_start['native_trigger'] = False   # the lab verb starts it: not a native-trigger proof
                timer_id = pair[0]['id']
                for n, slot in enumerate((0, 1)):
                    if n and s['stagger_s']:
                        time.sleep(s['stagger_s'])
                    mark = len(texts[slot])
                    try:
                        live.ds(slot, 'cmd', 'puppet.cargo', 'timerstart', str(mission), str(timer_id))
                    except Exception as error:
                        timer_start.update(result='failed', why=f's{slot}: timerstart failed: {error!r}')
                        break
                    line = until(lambda: (pump(slot), next((row for row in reversed(texts[slot][mark:].splitlines())
                                                             if row.startswith('TIMERSTART ')), None))[1], 15, .5)
                    timer_start['lines'][f's{slot}'] = line
                    if not line or not line.startswith('TIMERSTART '):
                        timer_start.update(result='failed', why=f's{slot}: no TIMERSTART line')
                        break
                    if line.startswith('TIMERSTART refused'):
                        timer_start.update(result='refused', why=f's{slot}: {line}')
                        break
                    began = time.monotonic()
                    row = None
                    while time.monotonic() - began < 20:
                        row = timer_rows().get(slot)
                        if row and row.get('state') == RUNNING:
                            break
                        time.sleep(1)
                    if not row or row.get('state') != RUNNING:
                        state = row.get('state_name') if row else 'absent'
                        timer_start.update(result='not_running', why=f's{slot}: the timer is {state} after the Start call')
                        break
                    timer_start['started'][f's{slot}'] = round(time.monotonic() - began, 1)
                else:
                    timer_start['result'] = 'started'
        report['native_trigger'] = timer_start['native_trigger']

        # A timer object is created with the order but its countdown starts only when the order's mission graph runs
        # StartMissionEventTimer. The lab start request leaves it StandBy (elapsed 0); that is a missing native stage,
        # not a timer pair to compare, and no write may start it. Record the bounded read-only evidence and skip.
        stage_data = snapshot()
        stage = timer_stage(stage_data, mission)
        report['timer_stage'] = stage
        if not all(row['running'] for row in stage.values()):
            evidence = stage_evidence(data=stage_data)
            kind, why = stage_verdict(stage, evidence)
            raise SkipPremise(kind, why, evidence)
        live.check('timers_running_both', all(row['running'] for row in stage.values()))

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
            evidence = stage_evidence(views=views, data=views_data)
            if any(not v.get('orders') for v in views.values()):
                raise SkipPremise('server_rule_cargo_off',
                                  'the server does not hand out order events (GET /coop/events orders=false)', evidence)
            why = 'both timers exist but the server hands the other copy no fresh timer event'
            missing = (evidence.get('share_story_cases') or {}).get('missing') or []
            if missing:
                why += "; the order's cases are not shared either (a timer does not need them): " + '; '.join(missing)
            raise SkipPremise('server_admission_absent', why, evidence)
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
        if s.get('probe'):
            # The lab probe's evidence: every MSTART line each copy wrote, copied before the ending restores the configs
            # and stops the games.
            mstart = {}
            for slot in (0, 1):
                try:
                    mstart[f's{slot}'] = mstart_lines(live.log(slot))
                except Exception as error:
                    mstart[f's{slot}'] = [('log unreadable: ' + repr(error))[-300:]]
            live.report['mstart'] = mstart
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
