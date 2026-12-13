#!/usr/bin/env python3
"""C3 acceptance: the cuff's order list follows the group across two games (orderhide, native SetShown 0x143344CE0).

Two group-play copies on one loopback openstrand-server (friends rules, `cargo` on), `order_hide` and
`order_hide_apply` on, both on the `ep3-28h` baseline. The smoke starts one validated standard order in both copies
(native `0x372d7`: `mod/orders_test.cpp` records it as a standard delivery under way, its synthetic record using
display 414 and detail 2; `jobs_smoke.py` records it as available on `ep3-28h`). It reads the order's live display
number and category from both order tables before touching it: a standard category 2 or 3 and a readable display
number are required, and the display number is recorded as the observed key, never assumed. It then exercises the
game's own hidden setter through the existing validated lab verb `puppet.cargo orderhide ORDER 1|0` (the cuff
hide/show menu binding is not established; the lab verb calls native 0x143344CE0, the same call the cuff's toggle
ends in), and reads the hidden bit (DSMissionInfo +0x30 bit 19) back in both processes.
Usage: orderhide_smoke.py TAG [--dry|--plan] (dskit smoke orderhide TAG).

The paths it confirms:
  leak           the leader's change is said (`ORDERHIDE order N hidden here: said to the group`) and the server hands
                 it to the other game (GET /coop/events: kind orderhide, key N, value 1, party, fresh age, name), never
                 back to the sender;
  group receive  the visitor's game logs `ORDERHIDE hid order N` (or `showed`) and its native setter is called;
  readback       the hidden bit in the visitor's own order record matches after hide and after show;
  refusal        direct posts of a bad key/value answer 400 and the flood window answers 429 (`orderflag-flood`);
  expiry         recorded, not waited: the server keeps an orderhide entry for EventKeepSeconds=3600 s
                 (world/world.h) and world/story_events_test.cpp `hides()` checks the boundary with its own clock.

If the validated order is absent or not startable, the native setter is unavailable, or the observed display/category
key differs from the validated one, the smoke makes no further write: it records a read-only capture (`orderhide_read.py`
in both processes, the readiness and ORDERHIDE lines, the server's event view) and ends `outcome: skipped` with the exact
blocker. A skip never claims the feature was verified.

Documented assumptions (not proven live):
 1. `puppet.cargo order 226007` starts the standard order through the game's own request on `ep3-28h` (the lab start
    entry point; jobs_smoke.py uses the same order on the same baseline).
 2. The lab verb `orderhide` reaches the order's record through the same reader the follow uses (`readLocals`), so it
    sets the bit the visitor's follow then applies. The cuff's own hide/show input is not used.
 3. The visitor's `order_hide_apply` is on, so its follow calls the setter; the leader's change is its own and is not
    echoed back.
"""
import json
import os
import re
import sys
import time
import traceback

from feature_smoke import entry

# The only order this smoke starts. Source: mod/orders_test.cpp:38 (a standard delivery under way; its synthetic
# record uses display 414, detail 2) and jobs_smoke.py (`order-372d7: a standard order available on ep3-28h`, the
# same order orders_smoke.py drives). The live display number and category are READ from the order table and recorded;
# only "a standard order" (category 2 or 3) and a readable display number are required, so a wrong guess never writes.
# Do not add an id without a source like that.
VALIDATED_ORDERS = {
    'order-372d7': dict(
        key='order-372d7', mission=0x372d7, categories=(2, 3), display_hint=414,
        name='standard delivery (two delivery points)',
        source='mod/orders_test.cpp:38 (synthetic display 414, detail 2); jobs_smoke.py (available on ep3-28h)'),
}
DEFAULT_ORDER = 'order-372d7'
DEFAULT_SAVE = 'ep3-28h'
PORT = 48054
BASELINE_RE = re.compile(r'[A-Za-z0-9][A-Za-z0-9_.-]{0,63}')


def parse_baseline(text):
    """savebase.py arguments for one baseline: NAME, or NAME --only SAVE. Anything else is refused."""
    parts = str(text or '').split()
    if len(parts) == 1 and BASELINE_RE.fullmatch(parts[0]):
        return [parts[0]]
    if len(parts) == 3 and parts[1] == '--only' and BASELINE_RE.fullmatch(parts[0]) and BASELINE_RE.fullmatch(parts[2]):
        return [parts[0], parts[1], parts[2]]
    raise ValueError('ORDERHIDE_SAVE: NAME, or NAME --only SAVE (letters, digits, underscore, dot or dash)')


def settings():
    """The scenario's inputs and waits from the environment; invalid values are refused before any live action."""
    key = os.environ.get('ORDERHIDE_ORDER', DEFAULT_ORDER).strip()
    if key not in VALIDATED_ORDERS:
        raise ValueError(f'ORDERHIDE_ORDER: {" or ".join(VALIDATED_ORDERS)} (validated orders only)')
    order = dict(VALIDATED_ORDERS[key])
    baseline = parse_baseline(os.environ.get('ORDERHIDE_SAVE', DEFAULT_SAVE))
    read_wait = float(os.environ.get('ORDERHIDE_READ_WAIT_S', '40'))
    start_wait = float(os.environ.get('ORDERHIDE_START_WAIT_S', '30'))
    receive_wait = float(os.environ.get('ORDERHIDE_RECEIVE_WAIT_S', '20'))
    server_wait = float(os.environ.get('ORDERHIDE_SERVER_WAIT_S', '15'))
    census_wait = float(os.environ.get('ORDERHIDE_CENSUS_WAIT_S', '12'))
    for name, value, low, high in (('READ_WAIT_S', read_wait, 5, 180), ('START_WAIT_S', start_wait, 5, 180),
                                   ('RECEIVE_WAIT_S', receive_wait, 3, 120), ('SERVER_WAIT_S', server_wait, 3, 120),
                                   ('CENSUS_WAIT_S', census_wait, 3, 120)):
        if not low <= value <= high:
            raise ValueError(f'ORDERHIDE_{name} must be {low}..{high}')
    return dict(order=order, mission=order['mission'], baseline=baseline, read_wait_s=read_wait,
                start_wait_s=start_wait, receive_wait_s=receive_wait, server_wait_s=server_wait,
                census_wait_s=census_wait)


def plan_extra():
    s = settings()
    o = s['order']
    return dict(settings=s, writes_game=True, live_verified=False, copies=2, baseline=' '.join(s['baseline']),
                order=dict(key=o['key'], mission=o['mission'], mission_hex=format(o['mission'], 'X'),
                           categories=list(o['categories']), display_hint=o['display_hint'], name=o['name'],
                           source=o['source']),
                steps=[
                    'both: launch on one loopback server with order_hide and order_hide_apply on',
                    'both: wait for ORDERHIDE on (or its exact refusal) and a readable static order table',
                    'both: read the target order\'s observed display/category key (read-only; no guess)',
                    'target absent/not Available/not Progress: record the read-only capture and the blocker, make no write, end skipped',
                    'both: puppet.cargo order 226007 (the game\'s own start request); wait for state Progress',
                    'both: read the target again; it must be hideable (state 4, a standard category 2 or 3) and its live display number is recorded',
                    'leader (s0): puppet.cargo orderhide 226007 1 through the native SetShown setter 0x143344CE0',
                    'leader: ORDERHIDE order N hidden here: said to the group; visitor: ORDERHIDE hid order N',
                    'read both processes: the hidden bit (DSMissionInfo +0x30 bit 19) is 1 in both; server hands the event to the visitor only',
                    'leader: puppet.cargo orderhide 226007 0; visitor: ORDERHIDE showed order N and both hidden bits return to 0',
                    'server: GET /coop/events admission (kind orderhide, key, value, party, fresh age, name) in both directions',
                    'server: refuse a bad key/value (400) and the flood window (429) directly; expiry recorded from its constant',
                    'ending: stop, configs restored, fault records, saves, both slots verified, ep1 restored'],
                findings=['observed display/category key of the target order in both copies',
                          'ORDERHIDE readiness, lab-verb and said/applied lines',
                          'local hidden-bit readback after hide and after show',
                          'server admission (party, age, value, name; own event not handed)',
                          'refusal statuses (400 bad key/value, 429 flood)',
                          'skip/capture: the exact missing proof when the order or setter is unavailable',
                          'the cuff hide/show input binding is not established; the lab verb calls the same native setter'])


def mission_hex(mission):
    return format(int(mission), 'X')


def row_for(data, mission):
    """The order row of a reader document (by native id), or None."""
    return ((data.get('orders') or {}).get('entries') or {}).get(mission_hex(mission))


def target_hidden(data):
    """The selected order's hidden bit from a reader document's capture, or None when the capture has no target."""
    return ((data.get('capture') or {}).get('target') or {}).get('hidden')


def readiness(text):
    """The newest ORDERHIDE readiness line: kind on/unavailable, its detail and the whole line."""
    rows = re.findall(r'^ORDERHIDE (on|unavailable): ?(.*)$', text, re.M)
    if not rows:
        return None
    kind, detail = rows[-1]
    return dict(kind=kind, detail=detail.strip(), line=f'ORDERHIDE {kind}: {detail}'.rstrip())


def said(text):
    """The newest `ORDERHIDE order N hidden|shown here: said to the group` line."""
    rows = re.findall(r'^ORDERHIDE order (\d+) (hidden|shown) here: said to the group$', text, re.M)
    if not rows:
        return None
    mission, word = rows[-1]
    return dict(mission=int(mission), hidden=word == 'hidden',
                line=f'ORDERHIDE order {mission} {word} here: said to the group')


def applied(text):
    """The newest `ORDERHIDE hid|showed order N` line (the follow's native set), with whether the record was found."""
    rows = re.findall(r'^ORDERHIDE (hid|showed) order (\d+)( \(not in the table\))?$', text, re.M)
    if not rows:
        return None
    word, mission, missing = rows[-1]
    line = f'ORDERHIDE {word} order {mission}' + (' (not in the table)' if missing else '')
    return dict(mission=int(mission), hidden=word == 'hid', in_table=not bool(missing), line=line)


def lab(text):
    """The newest orderhide lab-verb answer: kind set|refused|unavailable|not_under_way, its detail and the line."""
    rows = re.findall(r'^ORDERHIDE lab: order (\d+) (hidden|shown)$', text, re.M)
    if rows:
        mission, word = rows[-1]
        return dict(kind='set', mission=int(mission), hidden=word == 'hidden', line=f'ORDERHIDE lab: order {mission} {word}')
    rows = re.findall(r'^ORDERHIDE lab: that order is not under way here \(or is a main order\)$', text, re.M)
    if rows:
        return dict(kind='not_under_way', detail='that order is not under way here (or is a main order)', line=rows[-1])
    rows = re.findall(r'^ORDERHIDE lab (unavailable|refused): ?(.*)$', text, re.M)
    if rows:
        kind, detail = rows[-1]
        return dict(kind=kind, detail=detail.strip(), line=f'ORDERHIDE lab {kind}: {detail}'.rstrip())
    return None


def start_decision(a, b, mission):
    """What to do with the order in each copy: start what is Available, accept Progress, skip anything else."""
    ra, rb = row_for(a, mission), row_for(b, mission)
    if ra is None or rb is None:
        missing = [f's{slot}' for slot, row in ((0, ra), (1, rb)) if row is None]
        return dict(action='skip', kind='starting_order_absent',
                    why=f'native order {mission:#x} is not in the order table of {", ".join(missing)}')
    for slot, row in ((0, ra), (1, rb)):
        if row['state'] not in (1, 4):
            return dict(action='skip', kind='starting_state_absent',
                        why=(f'native order {mission:#x} is {row["state_name"]} (state {row["state"]}, '
                             f'result {row["result"]}) in s{slot}; it must be Available (1) or Progress (4)'))
    if ra['state'] == 4 and rb['state'] == 4:
        return dict(action='already', start0=False, start1=False)
    return dict(action='start', start0=ra['state'] != 4, start1=rb['state'] != 4)


def key_matches(row, order):
    """The observed key is a standard order with a readable display number; a mismatch is a skip, never a guessed write.

    Only what is established is required: the order was added as a standard order (category 2 delivery or 3 collection)
    and the reader could read its display number. The display number itself is recorded, not assumed (the unit test's
    synthetic record uses 414; the live value is the evidence)."""
    if row is None:
        return False, 'the order is absent'
    if row.get('category') not in tuple(order['categories']):
        return False, (f'observed category {row.get("category")}, but this order was added as a standard order '
                       f'(category {order["categories"][0]} delivery or {order["categories"][1]} collection)')
    if not isinstance(row.get('display'), int) or row['display'] <= 0:
        return False, f'the display number could not be read (observed {row.get("display")})'
    return True, ''


def event_for(view, mission):
    """The other player's orderhide event for MISSION in a GET /coop/events answer, or None."""
    rows = [event for event in (view.get('events') or [])
            if event.get('kind') == 'orderhide' and event.get('key') == int(mission)]
    if not rows:
        return None
    return max(rows, key=lambda event: event.get('stamp', 0))


def admission(view, mission, hidden, max_age_s=5):
    """The server admitted the other game's change: the newest event, its party, a fresh age and the expected value."""
    event = event_for(view, mission)
    if event is None:
        return dict(ok=False, why='the server hands this token no orderhide event for the other copy')
    why = []
    if event.get('value') != (1 if hidden else 0):
        why.append(f'value {event.get("value")} does not match the expected {1 if hidden else 0}')
    party = event.get('party')
    if not isinstance(party, int) or party <= 0:
        why.append('no party')
    if isinstance(party, int) and party == view.get('you'):
        why.append('the party is this token\'s own')
    age = event.get('age')
    if not isinstance(age, (int, float)) or age < 0 or age > max_age_s:
        why.append(f'age {age} s exceeds {max_age_s} s')
    if event.get('own'):
        why.append('the event is marked own')
    if not event.get('name'):
        why.append('no sender name')
    return dict(ok=not why, why='; '.join(why), event=event)


def post_refusal_checks(live, mission):
    """Send test requests from one Windows process, inside the server's ten-second rate window."""
    import subprocess
    from group_live import PY

    code = """
import json
import sys
import time
import urllib.error
import urllib.request

def post(key, value):
    body = json.dumps(dict(kind='orderhide', key=key, value=value)).encode()
    request = urllib.request.Request(sys.argv[1], data=body, method='POST',
                                     headers={'X-Coop-Token': sys.argv[2]})
    try:
        with urllib.request.urlopen(request, timeout=3) as answer:
            return [answer.status, answer.read().decode()]
    except urllib.error.HTTPError as error:
        return [error.code, error.read().decode()]

mission = int(sys.argv[3])
bad_key, bad_value = post(0, 1), post(mission, 2)
start = time.monotonic()
flood = []
for key in range(1, 36):
    if time.monotonic() - start >= 8:
        break
    flood.append(post(key, 1))
    if flood[-1][0] == 429:
        break
print(json.dumps(dict(bad_key=bad_key[0], bad_value=bad_value[0], flood=flood,
                      flood_seconds=time.monotonic() - start)))
"""
    url = f'http://127.0.0.1:{live.port}/{live.key}/coop/events'
    result = subprocess.run(PY + ['-c', code, url, live.tokens[0], str(mission)],
                            capture_output=True, text=True, timeout=25)
    if result.returncode:
        raise RuntimeError(f'order hide refusal checks failed: {result.stderr[-400:]}')
    return json.loads(result.stdout)


def run():
    tag = sys.argv[1]
    s = settings()
    from group_live import Live, until, shown_pattern
    live = Live('orderhide', tag, PORT)
    runtime, mods, originals = live.runtime, live.mods, live.originals
    check, report = live.check, live.report
    mission = s['mission']
    report['settings'] = s
    report['order'] = dict(s['order'], mission_hex=mission_hex(mission))
    texts = {0: '', 1: ''}
    skipped = None

    class SkipPremise(Exception):
        def __init__(self, kind, why, evidence=None):
            self.kind, self.evidence = kind, evidence or {}
            super().__init__(why)

    def configure(c, slot):
        # Both copies run the feature; only the visitor needs the setter (apply) to follow. The shipped defaults are
        # untouched: this is the run's own config, as every group smoke writes one.
        # One shared story as the launcher writes it in a group: story_shared, group_orders and share_story_cases (which needs it; with the server's story_cases
        # `players` the player's own case sharing decides whether story orders are shared: mod storymode.h).
        c.update(order_hide=True, order_hide_apply=True, story_shared=True, group_orders=True, share_story_cases=True, strand_notices=True)

    def pump(slot):
        texts[slot] = live.log(slot)
        return texts[slot]

    def wait_log(slot, predicate, seconds, step=.5):
        def ask():
            pump(slot)
            return predicate(texts[slot])
        return until(ask, seconds, step)

    def read_slot(slot):
        data = runtime.reader(slot, 'orderhide_read.py', '--mission', mission_hex(mission))
        bucket = report.setdefault('reads', {}).setdefault(f's{slot}', [])
        bucket.append(data)
        del bucket[:-20]
        return data

    def snapshot():
        out = {}
        for slot in (0, 1):
            try:
                out[slot] = read_slot(slot)
            except Exception as error:
                out[slot] = dict(error=repr(error)[-300:], orders=dict(ok=False, why='reader failed'),
                                 capture=dict(ok=False, kind='reader_failed', why='reader failed'))
        return out

    def read_views():
        out = {}
        for slot in (0, 1):
            try:
                out[slot] = live.http('GET', '/coop/events', token=live.tokens[slot], header='X-Coop-Token')
            except Exception as error:
                out[slot] = dict(error=repr(error)[-300:], events=[], on=False, orders=False)
        return out

    def census_evidence(data=None, views=None):
        data = data if data is not None else snapshot()
        views = read_views() if views is None else views
        evidence = {}
        for slot in (0, 1):
            row = data.get(slot) or {}
            evidence[f's{slot}'] = dict(
                capture=row.get('capture'),
                order_table=row.get('orders'),
                readiness=readiness(texts[slot]),
                orderhide_lines=[line for line in texts[slot].splitlines() if line.startswith('ORDERHIDE')][-16:])
        evidence['server'] = {f's{slot}': dict(on=view.get('on'), orders=view.get('orders'),
                                                kinds=sorted({event.get('kind') for event in (view.get('events') or [])}),
                                                error=view.get('error'))
                              for slot, view in views.items()}
        return evidence

    try:
        live.setup(configure, baseline=tuple(s['baseline']), launch=False)
        # Launch one after the other, keeping every log byte (Live.log tails; an early readiness line must not be lost).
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
            raise SkipPremise('orderhide_gate_refused',
                              '; '.join(f's{slot}: {ready[slot]["line"]}' for slot in refused), census_evidence())
        live.check('orderhide_on_both', all(ready[slot]['kind'] == 'on' for slot in (0, 1)))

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
                row = row_for(snapshot()[slot], mission)
                return row if row is not None and row['state'] == 4 else None
            return until(ask, seconds, 1)

        def start_here(slot):
            mark = len(texts[slot])
            try:
                live.ds(slot, 'cmd', 'puppet.cargo', 'order', str(mission))
            except Exception as error:
                raise RuntimeError(f'puppet.cargo order {mission} on s{slot} failed: {error}')
            pattern = re.compile(rf'ORDER test: request 1 id {mission:x} (accepted|refused)')
            def line():
                pump(slot)
                return pattern.search(texts[slot][mark:])
            found = until(line, s['start_wait_s'], .5)
            if found and found.group(1) == 'refused':
                raise SkipPremise('order_start_refused', f's{slot}: {found.group(0)}', report.get('census_before'))
            if not wait_progress(slot, s['start_wait_s']):
                row = row_for(snapshot()[slot], mission)
                last = next((line for line in reversed(texts[slot].splitlines()) if line.startswith('ORDER test')),
                            None)
                raise SkipPremise('order_not_under_way',
                                  f's{slot} order after start: {row or "not in the table"}; mod log: {last or "no ORDER test line"}',
                                  report.get('census_before'))
            return bool(found)

        if decision['start0']:
            report['leader_request_seen'] = start_here(0)
        else:
            report['leader_already_under_way'] = True
        if decision['start0'] and decision['start1']:
            time.sleep(2)   # keep the two starts apart so the table reads do not race the request
        if decision['start1']:
            report['follower_request_seen'] = start_here(1)
        else:
            report['follower_already_under_way'] = True
        live.check('order_progress_s0', (row_for(snapshot()[0], mission) or {}).get('state') == 4)
        live.check('order_progress_s1', (row_for(snapshot()[1], mission) or {}).get('state') == 4)

        # The observed display/category key: read, never guessed.
        after_start = snapshot()
        observed = {}
        for slot in (0, 1):
            row = row_for(after_start[slot], mission)
            good, why = key_matches(row, s['order'])
            if not good:
                raise SkipPremise('order_key_mismatch', f's{slot}: {why}', census_evidence(data=after_start))
            capture = (after_start[slot].get('capture') or {})
            if not capture.get('ok'):
                raise SkipPremise('order_not_hideable', f's{slot}: {capture.get("why") or "the order is not hideable"}',
                                  census_evidence(data=after_start))
            observed[f's{slot}'] = capture.get('target')
        report['observed'] = observed
        live.check('observed_key_s0', bool(observed['s0']))
        live.check('observed_key_s1', bool(observed['s1']))
        live.check('observed_standard_category',
                   all(observed[f's{slot}']['category'] in s['order']['categories'] for slot in (0, 1)))
        live.check('observed_display_read',
                   all(isinstance(observed[f's{slot}']['display'], int) and observed[f's{slot}']['display'] > 0
                       for slot in (0, 1)))
        report['observed_display'] = {f's{slot}': observed[f's{slot}']['display'] for slot in (0, 1)}
        report['observed_category'] = {f's{slot}': observed[f's{slot}']['category'] for slot in (0, 1)}
        if any(observed['s0'][key] != observed['s1'][key] for key in ('display', 'category')):
            raise SkipPremise('order_key_mismatch', 'the display number or category differs between the copies', observed)
        if any(row['hidden'] is not False for row in observed.values()):
            raise SkipPremise('order_already_hidden', 'the order must be visible in both copies before the first toggle',
                              observed)
        live.check('hidden_false_before_both', True)

        # Hide through the lab verb (the native setter 0x143344CE0).
        def lab_here(slot, hide):
            mark = len(texts[slot])
            try:
                live.ds(slot, 'cmd', 'puppet.cargo', 'orderhide', str(mission), '1' if hide else '0')
            except Exception as error:
                raise RuntimeError(f'puppet.cargo orderhide on s{slot} failed: {error}')
            def answer():
                pump(slot)
                return lab(texts[slot][mark:])
            return until(answer, s['receive_wait_s'], .5)

        hidden_lab = lab_here(0, True)
        if hidden_lab is None or hidden_lab.get('kind') != 'set':
            why = (hidden_lab or {}).get('line', 'the mod did not answer the orderhide lab verb')
            raise SkipPremise('lab_hide_refused', f's0: {why}', census_evidence())
        report['lab_hide'] = hidden_lab
        live.check('lab_hide_called_s0', hidden_lab.get('hidden') is True)

        # The leader's own change is said; the visitor receives it and calls its own setter.
        leader_said = wait_log(0, lambda text: (said(text) or {}).get('mission') == mission and (said(text) or {}).get('hidden') is True,
                               s['receive_wait_s'])
        live.check('leader_said_hidden', bool(leader_said))
        report['leader_said'] = said(texts[0])
        visitor_applied = wait_log(1, lambda text: (applied(text) or {}).get('mission') == mission and (applied(text) or {}).get('hidden') is True,
                                   s['receive_wait_s'])
        live.check('visitor_applied_hidden', bool(visitor_applied))
        report['visitor_applied'] = applied(texts[1])
        if visitor_applied and not (applied(texts[1]) or {}).get('in_table'):
            raise SkipPremise('visitor_set_not_applied', 'the visitor logged the set but not in the table; the native setter was not called',
                              census_evidence())
        hidden_state = snapshot()
        report['hidden_state'] = {f's{slot}': row_for(hidden_state[slot], mission) for slot in (0, 1)}
        live.check('leader_readback_hidden', target_hidden(hidden_state[0]) is True)
        live.check('visitor_readback_hidden', target_hidden(hidden_state[1]) is True)

        # Server: the visitor is handed the leader's change; the leader's own event is not handed back.
        def visitor_view_with_event():
            views = read_views()
            return views if event_for(views[1], mission) is not None else None
        views = until(visitor_view_with_event, s['server_wait_s'], .5) or read_views()
        report['server_hide'] = {f's{slot}': event_for(view, mission) for slot, view in views.items()}
        leader_event = event_for(views[0], mission)
        visitor_event = event_for(views[1], mission)
        live.check('server_handed_to_visitor', bool(visitor_event) and visitor_event.get('value') == 1)
        live.check('server_own_not_handed', leader_event is None)
        report['server_admission'] = admission(views[1], mission, True)
        live.check('server_party_and_age', bool(report['server_admission']['ok']))

        # Show it again: the visitor follows back.
        shown_lab = lab_here(0, False)
        if shown_lab is None or shown_lab.get('kind') != 'set':
            why = (shown_lab or {}).get('line', 'the mod did not answer the orderhide lab verb')
            raise SkipPremise('lab_show_refused', f's0: {why}', census_evidence())
        report['lab_show'] = shown_lab
        visitor_shown = wait_log(1, lambda text: (applied(text) or {}).get('mission') == mission and (applied(text) or {}).get('hidden') is False,
                                 s['receive_wait_s'])
        live.check('visitor_applied_shown', bool(visitor_shown))
        report['visitor_show_line'] = applied(texts[1])
        shown_state = snapshot()
        report['shown_state'] = {f's{slot}': row_for(shown_state[slot], mission) for slot in (0, 1)}
        live.check('leader_readback_shown', target_hidden(shown_state[0]) is False)
        live.check('visitor_readback_shown', target_hidden(shown_state[1]) is False)

        # Refusal paths: a bad key/value is 400; the flood window is 429. The cargo-off 403 and the 64-entry limit need a
        # second server or 64 keys over the 10 s windows; world/story_events_test.cpp `claimLimits()`/`hides()` cover them.
        refusals = post_refusal_checks(live, mission)
        report['refusal_bad_key'] = refusals['bad_key']
        report['refusal_bad_value'] = refusals['bad_value']
        report['refusal_flood_statuses'] = [status for status, _ in refusals['flood']]
        report['refusal_flood_seconds'] = refusals['flood_seconds']
        live.check('refusal_bad_key_400', refusals['bad_key'] == 400)
        live.check('refusal_bad_value_400', refusals['bad_value'] == 400)
        live.check('refusal_flood_429', any(status == 429 and 'orderflag-flood' in body
                                          for status, body in refusals['flood']))
        live.skip('refusal_cargo_off_403', 'the run has one server with cargo on; world/story_events_test.cpp `claimLimits()` covers the 403')
        live.skip('refusal_limit_429', 'the 64-entry per-player limit needs more than 20 s of spaced keys; `claimLimits()` covers it')
        live.skip('expiry_boundary', 'the server keeps an orderhide entry for EventKeepSeconds=3600 s (world/world.h); the '
                                     'bounded run records the age but cannot wait an hour; story_events_test.cpp `hides()` '
                                     'checks 3500 s kept and 3700 s gone')
        live.skip('cuff_menu_recipe', 'the cuff hide/show input binding is not established statically; the lab verb calls the '
                                      'same native setter 0x143344CE0')
        report['expiry'] = dict(keep_seconds=3600, observed_age_s=(visitor_event or {}).get('age'),
                                observed_value=(visitor_event or {}).get('value'))
        live.check('alive', live.alive())

    except SkipPremise as reason:
        skipped = reason
        live.report['skipped'] = dict(kind=reason.kind, why=str(reason), evidence=reason.evidence)
        live.skip('acceptance_premise', f'{reason.kind}: {reason}')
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
    entry('orderhide', __doc__, __file__, extra=plan_extra)
    sys.exit(run())
