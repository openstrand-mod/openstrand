#!/usr/bin/env python3
"""Two players skip a story cutscene together (mod config `cutscene_skip`, the server rule of the same name, with `group_orders`).
Usage: cutvote_smoke.py TAG [--rule majority|all|host|each] [--dry|--plan] (dskit smoke cutvote TAG).

Two group-play copies (group_live.Live, always cold: the run consumes order 1) on the Episode 1 save `ep1 --only autosave1`, where
main order id 10 (order 1) is under way and both porters stand at its terminal carrying all four cases. `share_story_cases` is set
OFF (each game keeps all four cases, so each hands in alone; configure). Since 2026-12-04 it is on by default with the case ledger and
group_orders, and the ledger makes each story unit one case for the group: the second game's four were removed at its hello, so s0
started with none (zq/zb runs, start_ready_s0). The server rule comes from the command line: the server is started with
`--policy-set cutscene_skip=RULE` (default `all`); the games' own setting stays the default (`each`), so the rule is the server's.
Judged from process state: the mod log's UI state lines (flags, page), its own CUTVOTE / CUTSCENE lines, the mod's answer to
`puppet.ui cutvote state`, missions.py's order rows, the recorded pids' crash records. Pictures are kept for the record, never judged.
Times come from this script's own clock at the moment it read a line (the mod log has no timestamps; resolution about 0.5 s).

Stages (rule majority, all or host; rule `each` is the separate run described at the end):
 see       both copies show each other; woken (`tap C` twice), off the terminal stance, order 10 Progress, four open unit rows, all four
           cases carried (missions.py); the mod answers `cutvote state` in both and says `each=0` (the server rule reached it; `each=1` for
           rule each) within CUTVOTE_RULE_WAIT_S (40).
 hand_in ONE confirm press completes the order (more land in the hand-in animation and open its pause page); a terminal list
           still up after the pads is dismissed and pressed once more, at most twice. Then the hand-in animation (TerminalOperation+Cutscene,
           no page, a scene the mod counts, about 40 s untouched), the Results screens (waited up to CUTVOTE_RESULTS_WAIT_S (90)), the chain;
           a stray pause page is closed with ESC, never its Skip. Both do Complete Order close together: s0 first; the moment s0's confirm is judged OK (open rows exactly 0..3, all carried,
           order Progress) and sent, s1 starts its own terminal (within CUTVOTE_START_GAP_S (10) s, judged) and confirms within
           CUTVOTE_HANDIN_GAP_S (30) s of s0's confirm (its open takes about 20 s: wake, place, F, boxes, the missions read; judged; the
           terminal recipe of the retired storycases smoke, proven 2026-11-30). The Results screens are clicked away in both at the same time (s0 waits at its Results screen up to
           CUTVOTE_RESULTS_HOLD_S (40) for s1's, so that both enter the chain close together); both reach the first real cutscene (flags
           Cutscene, no TerminalOperation, no SystemPause), within CUTVOTE_SCENE_S (180). Nothing is skipped here.
 identity  while both are in a skippable cutscene both logs/answers name the same identity id and source: every id seen per game is
           reported with its time and origin (CUTVOTE identity line, `cutvote state` answer); a mismatch is judged failed. For the whole run
           the report keeps every scene each game entered (occurrence, id, source, time) and says whether an id was reused for a different
           scene (`id_reuse`; a one-game test saw the fallback id of occurrence 2 and 4 equal).
 blocked   (majority, all, host) the first asker (s0; under host the non-host copy) asks to skip as a player does (storydrive's pointer
           click on the Skip prompt, then the pause dialog's Skip if the game opens it: one attempt sequence). For CUTVOTE_BLOCK_S (10) s
           the scene must NOT end in that game (no UI state without the Cutscene flags except the DemoPause page opening and closing; no
           new identity), the vote must be counted (the planner's own line `you voted to skip`, `allow=0` in its state answer; a `1 of 2`
           text is recorded when any line carries it) and the other game must be unaffected (no decided line, still in the scene).
           Pictures of both at the blocked moment.
 agree     the other player asks to skip as well: both leave the scene within CUTVOTE_AGREE_S (15).
 hold      in the next scene (both in a scene, a skippable one) the first asker holds F10 for 3.5 s through pad.script (`key F10 3500`;
           mod: `keyFree(0x79)&&modKey(0x79)`, 3 s: `Vote::holdSkip`, planner line `skip held: skipping alone`). It must leave that scene alone
           within CUTVOTE_HOLD_S (10) while the other game stays in it (it may still be playing), nothing broken there.
 rest      both are driven to gameplay with ordinary skips (both press in the same round, so the vote agrees; storydrive's actions for
           Results, loading, dialogue and Game Over): order 10 result 4 and order 20 under way in both. When nobody can skip (neither game's UI
           moves) for CUTVOTE_NOBODY_S (60) s in a scene, that is recorded and F10 is held in both.
 clean     every game alive, no CRASH/HANG record of the recorded pids, no error line among the CUTVOTE / CUTSCENE lines, the scene ids of
           both games agree over the chain (report `chain_ids`).
Rule each (`--rule each`; stages see, hand_in, identity, each, rest, clean): `each` replaces blocked, agree and hold: the first asker's skip
press ends the scene at once in that game (within CUTVOTE_EACH_S (10) s) and the other game is not taken with it. Stages 4 and 5 are skipped.

Every wait has a timeout and the whole run CUTVOTE_TOTAL_S (2400): a stuck state ends the run in the normal ending (games stopped by
recorded pids, configs restored, crash records read), never a hang. CUTVOTE_HOST_SLOT (0): which copy is the server's owner (the host of
rule host; the first account's copy is assumed to be it). UI state strings and numbers that are assumed, not proven live, are in the
the kit README ("Cutscene vote: cutvote")."""
import os
import re
import sys

import storydrive

ORDER, NEXT = 10, 20                       # main order ids, decimal (missions.py prints hex: a and 14)
UNITS = (0, 1, 2, 3)
DELIVERED = 2
RULES = ('majority', 'all', 'host', 'each')
STANCE = ('-128.13', '-330.06', '131.2', '266')   # the terminal stance (puppet.ride place X Y Z HEADING), proven in the retired storycases smoke
OFF_STANCE = ('-128.1', '-325.5', '131.2', '0')   # about 4 m from it
WAKE = ['tap C', 'wait 1500', 'tap C', 'wait 2000']
OPEN_MORE = ['tap ENTER', 'wait 1800', 'tap ENTER']
CONFIRM = ['key ENTER 1500', 'wait 3500']   # one press: a second one lands in the hand-in animation and opens its pause page
RESULTS = ['key LMB 300', 'wait 1500', 'key ENTER 1500', 'wait 1500']
HOLD_PAD = ['key F10 3500', 'wait 500']    # 0x79 = VK_F10; Vote::holdSkip counts 3 s (HoldSkipMs)
# Where the second porter stands at the terminal while the first one's body is still there (assumed within the terminal's reach).
STANCE_TRIES = (STANCE, ('-128.13', '-328.9', '131.2', '266'), ('-128.13', '-331.2', '131.2', '266'))
RESULT_FLAG = re.compile(r'flags=\S*\bResult\b')
PAUSE_PAGE = re.compile(r'page=\d+:\S*(?:demo_pause|movie_menu)', re.I)
STATE_RE = re.compile(r'^CUTVOTE source=(?P<source>\S+) id=(?P<id>\d+) occurrence=(?P<occ>\d+) active=(?P<active>\d+) skippable=(?P<skip>\d+) '
                      r'each=(?P<each>\d+) allow=(?P<allow>\d+) attempts=(?P<attempts>\d+)')
IDENT_RE = re.compile(r'^CUTVOTE identity=(?P<source>\S+) id=(?P<id>\d+) occurrence=(?P<occ>\d+)')
PLANNER_RE = re.compile(r'^CUTSCENE (?P<hex>[0-9a-f]{16}) (?P<text>.*)$')
VOTED_RE = re.compile(r'^you voted to skip$')
DECIDED_RE = re.compile(r'^(?:skipped by vote\b|already decided by the group\b|skip held\b)')
COUNT_RE = re.compile(r'\b1 of 2\b')
# Lines of the feature whose text says something went wrong. The planner's own warnings that the vote cannot work count too.
ERROR_LINE = re.compile(r'^(?:CUTVOTE|CUTSCENE)\b.*\b(?:error|exception|assert(?:ion)?|fatal|crash(?:ed)?|abort(?:ed)?|unavailable|did not skip|not answering)\b', re.I)
FEATURE_LINE = re.compile(r'^(?:CUTVOTE|CUTSCENE)\b')
MISSION_RE = re.compile(r'^ unit key (?P<key>[0-9a-f]+) \(mission (?P<mission>[0-9a-f]+) unit (?P<unit>\d+)\) state (?P<state>\d+)', re.M)
CARGO_RE = re.compile(r'^ cargo (?P<index>\d+) mission (?P<mission>[0-9a-f]+) flags204 (?P<flags>[0-9a-f]+) point (?P<point>-?\d+) '
                      r'live (?P<live>\d+) kind (?P<kind>\d+) unit (?P<unit>\d+) at (?P<x>[-\w.]+),(?P<y>[-\w.]+),(?P<z>[-\w.]+)', re.M)
STAGES = ('see', 'hand_in', 'identity', 'blocked', 'agree', 'hold', 'rest', 'clean')
STAGES_EACH = ('see', 'hand_in', 'identity', 'each', 'rest', 'clean')


def stages_for(rule):
    return STAGES_EACH if rule == 'each' else STAGES


# -- settings ----------------------------------------------------------------------------------------------------------
def take_rule(argv, env=os.environ):
    """(rule, argv without --rule R / --rule=R): the option is this smoke's own, feature_smoke.entry() never sees it."""
    name, rest, i = env.get('CUTVOTE_RULE', 'all'), [], 0
    while i < len(argv):
        a = argv[i]
        if a == '--rule':
            if i + 1 >= len(argv):
                raise ValueError('--rule needs majority, all, host or each')
            name = argv[i + 1]; i += 2
        elif a.startswith('--rule='):
            name = a.split('=', 1)[1]; i += 1
        else:
            rest.append(a); i += 1
    if name not in RULES:
        raise ValueError(f'--rule: {", ".join(RULES)}, not {name!r}')
    return name, rest


def settings(env=os.environ, rule='all'):
    if rule not in RULES:
        raise ValueError(f'rule: {", ".join(RULES)}')
    S = dict(rule=rule, host_slot=int(env.get('CUTVOTE_HOST_SLOT', '0')),
             block_s=float(env.get('CUTVOTE_BLOCK_S', '10')), agree_s=float(env.get('CUTVOTE_AGREE_S', '15')),
             hold_s=float(env.get('CUTVOTE_HOLD_S', '10')), each_s=float(env.get('CUTVOTE_EACH_S', '10')),
             handin_gap_s=float(env.get('CUTVOTE_HANDIN_GAP_S', '30')), start_gap_s=float(env.get('CUTVOTE_START_GAP_S', '10')), scene_s=float(env.get('CUTVOTE_SCENE_S', '180')),
             rest_s=float(env.get('CUTVOTE_REST_S', '600')), stuck_s=float(env.get('CUTVOTE_STUCK_S', '240')),
             nobody_s=float(env.get('CUTVOTE_NOBODY_S', '60')), total_s=float(env.get('CUTVOTE_TOTAL_S', '2400')),
             rule_wait_s=float(env.get('CUTVOTE_RULE_WAIT_S', '40')), results_hold_s=float(env.get('CUTVOTE_RESULTS_HOLD_S', '40')), results_wait_s=float(env.get('CUTVOTE_RESULTS_WAIT_S', '90')),
             ident_s=float(env.get('CUTVOTE_IDENT_S', '60')), poll_s=0.5, ask_s=2.0, calm_s=5.0)
    if S['host_slot'] not in (0, 1):
        raise ValueError('CUTVOTE_HOST_SLOT: 0 or 1')
    for key, low, high in (('block_s', 3, 60), ('agree_s', 5, 120), ('hold_s', 5, 60), ('each_s', 3, 60), ('handin_gap_s', 3, 120), ('start_gap_s', 1, 60),
                           ('scene_s', 30, 900), ('rest_s', 60, 1800), ('stuck_s', 30, 600), ('nobody_s', 20, 300),
                           ('total_s', 300, 7200), ('rule_wait_s', 10, 120), ('results_hold_s', 0, 120), ('results_wait_s', 30, 300), ('ident_s', 10, 300)):
        if not low <= S[key] <= high:
            raise ValueError(f'CUTVOTE_{key.upper()}: {low}..{high}')
    return S


def roles(rule, host_slot=0):
    """(first, second): the first asks alone (stages blocked, hold, each), the second joins (agree). Under host the first is the
    non-host copy: the host's own vote would decide at once."""
    return (1 - host_slot, host_slot) if rule == 'host' else (0, 1)


# -- readers -----------------------------------------------------------------------------------------------------------
def flags_of(line):
    m = re.search(r' flags=(\S+)', line or '')
    return m[1].split('+') if m else []


def scene_kind(line):
    """none (no line), wait (the mod is not ticking), pause (DemoPause / MovieMenu page: neutral), scene (the Cutscene flag and no
    TerminalOperation) or other (anything else: gameplay, loading, a terminal, Results ...)."""
    if not line or not line.startswith(('UI state:', 'UI state')):
        return 'wait' if line and 'not ticking' in line else 'none'
    if 'not ticking' in line:
        return 'wait'
    flags = flags_of(line)
    if 'ui_demo_pause_menu_view' in line or PAUSE_PAGE.search(line) or ('SystemPause' in flags and 'Cutscene' in flags and re.search(r'page=2\b', line)):
        return 'pause'
    if 'Result' in flags or 'HandcuffDevice' in line:
        return 'other'       # the mod counts the Results screens and the terminal list as no scene
    if 'Cutscene' in flags:
        # The hand-in animation (TerminalOperation+Cutscene, no page) is a real scene the mod counts; a terminal menu page is not.
        return 'scene' if 'TerminalOperation' not in flags or re.search(r'page=(?:unknown|none|-)(?:\s|$)|^(?!.*\bpage=)', line) else 'other'
    return 'other'


def real_scene(line):
    """A chain cutscene (after the hand-in animation and the Results screens): the Cutscene flag, no TerminalOperation, no SystemPause."""
    return scene_kind(line) == 'scene' and 'SystemPause' not in flags_of(line) and 'TerminalOperation' not in flags_of(line)


def is_results(line):
    return bool(RESULT_FLAG.search(line or ''))


def parse_event(line):
    """One mod log line as an event dict (without slot and time), or None for a line this smoke does not read."""
    if line.startswith('UI state'):
        return dict(kind='ui', line=line.strip(), scene=scene_kind(line))
    m = STATE_RE.match(line)
    if m:
        return dict(kind='state', source=m['source'], id=int(m['id']), occ=int(m['occ']), active=int(m['active']), skippable=int(m['skip']),
                    each=int(m['each']), allow=int(m['allow']), attempts=int(m['attempts']))
    m = IDENT_RE.match(line)
    if m:
        return dict(kind='identity', source=m['source'], id=int(m['id']), occ=int(m['occ']))
    m = PLANNER_RE.match(line)
    if m:
        return dict(kind='planner', id=int(m['hex'], 16), text=m['text'].strip())
    if FEATURE_LINE.match(line):
        return dict(kind='cutvote', text=line.strip()[:200])
    return None


def parse_snapshot(text):
    """missions.py's text for the two orders: ok (all parts printed), orders {id: [rows]}, units {unit: state}, carried [units]."""
    text = (text or '').replace('\r', '')
    orders = {}
    for row in storydrive.parse_orders(text):
        orders.setdefault(row['id_dec'], []).append(row)
    units = {int(m['unit']): int(m['state']) for m in MISSION_RE.finditer(text) if int(m['mission'], 16) == ORDER}
    carried = sorted({int(m['unit']) for m in CARGO_RE.finditer(text) if int(m['mission'], 16) == ORDER and int(m['live']) == 2
                      and not (units.get(int(m['unit'])) == DELIVERED and (m['x'], m['y'], m['z']) == ('0', '0', '0'))
                      and not (units.get(int(m['unit'])) == DELIVERED and (m['x'], m['y'], m['z']) == ('0.0', '0.0', '0.0'))})
    ok = all(part in text for part in ('mission system', 'cargo manager', 'unit table'))
    return dict(ok=ok, orders=orders, units=units, carried=carried)


def order_view(snap, oid):
    rows = snap['orders'].get(oid, [])
    return dict(known=bool(rows), progress=any(r['state'] == 'Progress' for r in rows), result4=any(r['mask'] == 4 for r in rows),
                under_way=any(r['under_way'] for r in rows), states=sorted({r['state'] for r in rows}), masks=sorted({r['mask'] for r in rows}))


def yes(why='ok', **more):
    return dict(ok=True, why=why, **more)


def no(why, **more):
    return dict(ok=False, why=why, **more)


def decide_ready(snap):
    """The start of a hand-in (stage see, and before each confirm): four open unit rows, all four cases on the porter, order 10 Progress,
    order 20 not started."""
    if not snap['ok']:
        return no('missions.py did not print all of its parts')
    if sorted(snap['units']) != list(UNITS):
        return no(f'unit rows {sorted(snap["units"])}, expected {list(UNITS)}')
    delivered = sorted(u for u, s in snap['units'].items() if s == DELIVERED)
    if delivered:
        return no(f'units {delivered} already delivered')
    if snap['carried'] != list(UNITS):
        return no(f'the porter carries {snap["carried"]}, expected all of {list(UNITS)}')
    a, b = order_view(snap, ORDER), order_view(snap, NEXT)
    if not (a['known'] and a['progress'] and not a['result4'] and not b['under_way']):
        return no(f'order 10 is not plainly under way: {a}, order 20 {b}')
    return yes('four open rows, four cases carried, order 10 Progress')


def decide_rest(snap):
    """The order is done in this game: result mask 4 on order 10 and order 20 under way."""
    if not snap['ok']:
        return no('missions.py did not print all of its parts')
    a, b = order_view(snap, ORDER), order_view(snap, NEXT)
    if a['result4'] and b['under_way']:
        return yes('result 4 and order 20 under way')
    return no(f'order 10 {a}, order 20 {b}')


def decide_rule_state(ev, want_each):
    """The mod's `cutvote state` answer says the server rule reached it: each=0 for majority/all/host, each=1 for rule each."""
    if not ev:
        return no('no `cutvote state` answer')
    if ev['each'] != want_each:
        return no(f'the answer says each={ev["each"]}, expected {want_each} (the server rule has not reached the mod)', answer=ev)
    return yes(f'each={ev["each"]}', answer=ev)


def decide_gap(t_first, t_second, limit):
    """Both Complete Orders were confirmed within LIMIT s of each other."""
    if t_first is None or t_second is None:
        return no('one of the confirms was never sent', gap=None)
    gap = abs(t_second - t_first)
    return (yes if gap <= limit else no)(f'confirms {gap:.1f} s apart (limit {limit:g})', gap=round(gap, 1))


# -- events: what the scenario saw -------------------------------------------------------------------------------------
def window(events, slot, t0, t1=None):
    return [e for e in events if e['slot'] == slot and e['t'] > t0 and (t1 is None or e['t'] <= t1)]


def left_at(events, slot, t0, scene_id, t1=None):
    """When this game left the scene after T0: the first UI state without the Cutscene flags (not the DemoPause page), or the first
    identity of another scene. None when it did not."""
    for e in window(events, slot, t0, t1):
        if e['kind'] == 'ui' and e['scene'] in ('other', 'wait'):
            return e['t']
        if e['kind'] == 'identity' and e['id'] != scene_id:
            return e['t']
    return None


def decided_lines(events, slot, t0, t1=None):
    return [e for e in window(events, slot, t0, t1) if e['kind'] == 'planner' and DECIDED_RE.match(e['text'])]


def voted_lines(events, slot, t0, scene_id, t1=None):
    return [e for e in window(events, slot, t0, t1) if e['kind'] == 'planner' and e['id'] == scene_id and VOTED_RE.match(e['text'])]


def count_texts(events, t0, t1=None):
    return [e['text'] for e in events if e['t'] > t0 and (t1 is None or e['t'] <= t1) and e['kind'] in ('planner', 'cutvote') and COUNT_RE.search(e['text'])]


def last_state(events, slot, t0):
    states = [e for e in window(events, slot, t0) if e['kind'] == 'state']
    return states[-1] if states else None


def identity_samples(events, slot, t0):
    """Every identity this game named since T0 (identity lines and active `cutvote state` answers): [(t, id, source, origin)]."""
    out = []
    for e in events:
        if e['slot'] != slot or e['t'] < t0:
            continue
        if e['kind'] == 'identity':
            out.append((round(e['t'], 1), e['id'], e['source'], 'identity line'))
        elif e['kind'] == 'state' and e['active']:
            out.append((round(e['t'], 1), e['id'], e['source'], 'state answer'))
    return out


def decide_identity(samples):
    """samples {slot: [(t, id, source, origin)]}: both games named exactly one identity each and it is the same id and source."""
    seen = {s: sorted({(i, src) for _, i, src, _ in v}) for s, v in samples.items()}
    out = dict(ids={f's{s}': [dict(t=t, id=i, source=src, origin=o) for t, i, src, o in v] for s, v in samples.items()})
    if any(not v for v in seen.values()):
        return no('a game named no identity: ' + ', '.join(f's{s}: {len(v)}' for s, v in sorted(seen.items())), **out)
    if any(len(v) > 1 for v in seen.values()):
        return no('a game named more than one identity within one scene: ' + ', '.join(f's{s}: {v}' for s, v in sorted(seen.items())), **out)
    values = list(seen.values())
    if all(v == values[0] for v in values):
        return yes(f'both name id {values[0][0][0]} source {values[0][0][1]}', **out)
    return no('different identities: ' + ', '.join(f's{s}: id {v[0][0]} source {v[0][1]}' for s, v in sorted(seen.items())), **out)


def decide_rule_in_force(events, slots, rule, t0):
    """While the rule is not each no game may say each=1 in a state answer of a scene (the policy is not in force there) or log that
    menu interception is unavailable (its skip would be its own)."""
    if rule == 'each':
        return yes('rule each: nothing to check')
    bad = [f's{e["slot"]} each=1 in a state answer (id {e["id"]})' for e in events
           if e['slot'] in slots and e['t'] >= t0 and e['kind'] == 'state' and e['active'] and e['each']]
    bad += [f's{e["slot"]}: {e["text"][:80]}' for e in events
            if e['slot'] in slots and e['t'] >= t0 and e['kind'] == 'cutvote' and 'interception unavailable' in e['text']]
    return no('; '.join(bad[:4]), count=len(bad)) if bad else yes('no each=1 in a scene, no interception warning')


def scenes_of(events, slot):
    """The scenes this game entered, in order: (occurrence, id, source, t) of its identity lines."""
    return [(e['occ'], e['id'], e['source'], round(e['t'], 1)) for e in events if e['slot'] == slot and e['kind'] == 'identity']


def id_reuse(events, slots=(0, 1)):
    """Per game: its scenes, the ids that came back for a different scene (another occurrence), and per occurrence index whether the two
    games named the same id (chain_equal). The fallback id of occurrence 2 and 4 was seen equal in a one-game test."""
    out = dict(per_game={}, reused={}, chain_equal=None)
    chains = {}
    for s in slots:
        scenes = scenes_of(events, s)
        out['per_game'][f's{s}'] = [dict(occurrence=o, id=i, source=src, t=t) for o, i, src, t in scenes]
        by_id = {}
        for o, i, src, t in scenes:
            by_id.setdefault(i, []).append(o)
        out['reused'][f's{s}'] = {str(i): occs for i, occs in by_id.items() if len(set(occs)) > 1}
        chains[s] = [i for _, i, _, _ in scenes]
    if len(slots) == 2:
        a, b = (chains[s] for s in slots)
        out['chain_equal'] = a == b
        out['first_difference'] = next((n for n, (x, y) in enumerate(zip(a, b)) if x != y), None if len(a) == len(b) else min(len(a), len(b)))
    return out


def decide_blocked(events, first, second, scene_id, t0, t_end, states):
    """The first game asked to skip at T0; until T_END (the window) the scene must not end there, the vote must be counted and the
    second game must be untouched. states {slot: last `cutvote state` answer taken at the end, or None}.
    Returns blocked / counted / other_ok (each its own verdict) with the evidence."""
    out = dict(left_first=left_at(events, first, t0, scene_id, t_end), left_second=left_at(events, second, t0, scene_id, t_end))
    decided_first = decided_lines(events, first, t0, t_end)
    voted = voted_lines(events, first, t0, scene_id, t_end)
    out['voted_lines'] = [e['text'] for e in voted]
    out['decided_first'] = [e['text'] for e in decided_first]
    out['count_text'] = count_texts(events, t0, t_end)
    sf, ss = states.get(first), states.get(second)
    out['state_first'], out['state_second'] = sf, ss
    if out['left_first'] is not None:
        out['blocked'] = no(f'the scene ended in the asker\'s game {out["left_first"] - t0:.1f} s after the press (the skip went through while blocked)'
                            + ('' if decided_first else '; no decided line: it may have ended by itself'))
    elif decided_first:
        out['blocked'] = no('the planner decided the skip with one vote: ' + decided_first[0]['text'])
    elif not sf:
        out['blocked'] = no('no `cutvote state` answer from the asker at the end of the window')
    elif not sf['active'] or sf['id'] != scene_id:
        out['blocked'] = no(f'the asker\'s state says active={sf["active"]} id {sf["id"]}: not the scene it asked in')
    elif sf['allow']:
        out['blocked'] = no('the asker\'s game allows its own skip (allow=1) while the vote is open')
    else:
        out['blocked'] = yes(f'still in the scene after {t_end - t0:.1f} s, allow=0')
    if not voted:
        out['counted'] = no('no planner line `you voted to skip` for this scene in the asker\'s log: the press was not counted')
    else:
        out['counted'] = yes('planner: ' + voted[0]['text'] + (f'; count text {out["count_text"][0]!r}' if out['count_text'] else '; no `1 of 2` text in any line (the count is on the HUD only)'))
    decided_second = decided_lines(events, second, t0, t_end)
    if out['left_second'] is not None:
        out['other_ok'] = no(f'the other game left the scene {out["left_second"] - t0:.1f} s after the press (affected, or it ended by itself)')
    elif decided_second:
        out['other_ok'] = no('the other game logged ' + decided_second[0]['text'])
    elif not ss:
        out['other_ok'] = no('no `cutvote state` answer from the other game at the end of the window')
    elif not ss['active'] or ss['id'] != scene_id:
        out['other_ok'] = no(f'the other game\'s state says active={ss["active"]} id {ss["id"]}')
    else:
        out['other_ok'] = yes('the other game is still in the scene, nothing decided')
    return out


def decide_agree(events, first, second, scene_id, t0, limit):
    """Both games left the scene within LIMIT s of the second player's skip at T0."""
    left = {s: left_at(events, s, t0, scene_id, t0 + limit) for s in (first, second)}
    out = dict(left={f's{s}': (None if t is None else round(t - t0, 1)) for s, t in left.items()},
               decided=[(s, e['text']) for s in (first, second) for e in decided_lines(events, s, t0, t0 + limit + 5)])
    missing = [f's{s}' for s, t in left.items() if t is None]
    if len(missing) == 2:
        return no(f'neither game left the scene in {limit:g} s', **out)
    if missing:
        return no(f'only one game left: {missing[0]} did not in {limit:g} s', **out)
    return yes(f'both left: ' + ', '.join(f's{s} after {t - t0:.1f} s' for s, t in sorted(left.items())), **out)


def decide_hold(events, first, second, scene_id, t0, limit, state_second, faults_ok):
    """The first game held its hold-to-skip input at T0: it leaves alone within LIMIT s, the planner says `skip held`, the second game
    stays in the scene (not affected, no decided line, still answering), and nothing broke there."""
    out = dict(left_first=left_at(events, first, t0, scene_id, t0 + limit))
    held = [e['text'] for e in window(events, first, t0, t0 + limit) if e['kind'] == 'planner' and e['text'].startswith('skip held')]
    out['held_line'] = held
    if out['left_first'] is None:
        out['first_left'] = no(f'the held input did not end the scene in {limit:g} s (hold not working)')
    elif not held:
        out['first_left'] = no('the scene ended but the planner never said `skip held` (it ended another way)')
    else:
        out['first_left'] = yes(f'left {out["left_first"] - t0:.1f} s after the press; ' + held[0])
    end = (out['left_first'] if out['left_first'] is not None else t0 + limit) + 3
    left_second = left_at(events, second, t0, scene_id, end)
    decided = decided_lines(events, second, t0, end)
    out['left_second'] = left_second
    if decided:
        out['second_ok'] = no('the other game was taken along: ' + decided[0]['text'])
    elif left_second is not None:
        out['second_ok'] = no(f'the other game left the scene {left_second - t0:.1f} s after the hold (affected, or it ended by itself: inconclusive)')
    elif not state_second:
        out['second_ok'] = no('no `cutvote state` answer from the other game')
    elif not (state_second['active'] and state_second['id'] == scene_id):
        out['second_ok'] = no(f'the other game\'s state says active={state_second["active"]} id {state_second["id"]}')
    else:
        out['second_ok'] = yes('the other game is still in the scene, nothing decided')
    out['second_unbroken'] = yes('no crash record, still answering') if faults_ok and state_second else no('the other game wrote a crash record or did not answer')
    return out


def decide_each(events, first, second, scene_id, t0, limit):
    """Rule each: the first game's press ends the scene in that game within LIMIT s; the other game is not taken along."""
    t_first = left_at(events, first, t0, scene_id, t0 + limit)
    out = dict(left_first=None if t_first is None else round(t_first - t0, 1))
    if t_first is None:
        out['first_left'] = no(f'the press did not end the scene in {limit:g} s (each: the game\'s own skip must work at once)')
    else:
        out['first_left'] = yes(f'left {t_first - t0:.1f} s after the press')
    end = (t_first if t_first is not None else t0 + limit) + 3
    t_second = left_at(events, second, t0, scene_id, end)
    decided = decided_lines(events, second, t0, end)
    if decided:
        out['other_ok'] = no('the other game logged ' + decided[0]['text'])
    elif t_second is not None:
        out['other_ok'] = no(f'the other game left the scene {t_second - t0:.1f} s after the press (taken along, or it ended by itself)')
    else:
        out['other_ok'] = yes('the other game stayed in the scene')
    return out


def nobody_can_skip(last_progress, now, scenes_now, limit):
    """Neither game has left its scene or named a new one for LIMIT s (pressing only toggles the pause page) and both are still in a
    scene (or its pause page): the vote leaves nobody a skip."""
    return bool(scenes_now) and all(k in ('scene', 'pause') for k in scenes_now) and now - last_progress >= limit


def error_lines(text):
    return [l.strip()[:200] for l in (text or '').splitlines() if ERROR_LINE.search(l)]


def feature_lines(text, n=40):
    return [l.strip()[:200] for l in (text or '').splitlines() if FEATURE_LINE.match(l)][-n:]


def layer_count(line):
    m = re.search(r'\blayers=(\d+)/(\d+)', line or '')
    return int(m[2]) if m else None


def brief(e, t_zero=0.0):
    """One event as a short report line."""
    head = f'{e["t"] - t_zero:7.1f} s{e["slot"]} '
    if e['kind'] == 'ui':
        return head + 'ui ' + e['scene'] + ' ' + e['line'][:150]
    if e['kind'] == 'state':
        return head + f'state active={e["active"]} id={e["id"]} src={e["source"]} occ={e["occ"]} skippable={e["skippable"]} each={e["each"]} allow={e["allow"]} attempts={e["attempts"]}'
    if e['kind'] == 'identity':
        return head + f'identity id={e["id"]} src={e["source"]} occ={e["occ"]}'
    if e['kind'] == 'planner':
        return head + f'planner {e["id"]:016x} {e["text"]}'
    return head + e.get('text', '')


# -- the scenario ------------------------------------------------------------------------------------------------------
class Scenario:
    """io: shown() pad(slot, lines, timeout=60, wait=True) (wait False: a token) pad_finished(slot, token) cmd(slot, *words) ui(slot)
    new_lines(slot) wait_state(slot, pred, s) wait_layers(slot, n, s) snapshot(slot) settle_world(slot) picture(slot, name) faults()
    alive(slots=None) log(slot) skip(name, why) clock() sleep(s). check(name, value) records, require(name, value) records and stops."""
    def __init__(self, io, check, require, report, S):
        self.io, self.check, self.require, self.report, self.S = io, check, require, report, S
        self.slots = (0, 1)
        self.first, self.second = roles(S['rule'], S['host_slot'])
        self.events = []
        self.ui_line = {0: None, 1: None}
        self.progress_at = {0: io.clock(), 1: io.clock()}   # the last time a game's UI left the scene (or named a new scene): a skip press that only toggles the pause page is no progress
        self.asked = {0: -1e18, 1: -1e18, 'ui': -1e18}
        self.t_zero = io.clock()
        self.deadline = io.clock() + S['total_s']
        self.scene = None      # {id, source, t}: the scene the identity stage settled on
        self.cmd_errors = []

    # -- plumbing
    def values(self, stage):
        return self.report.setdefault('values', {}).setdefault(stage, {})

    def left(self):
        return self.deadline - self.io.clock()

    def rel(self, t):
        return round(t - self.t_zero, 1)

    def kind(self, slot):
        return scene_kind(self.ui_line[slot])

    def pump(self, ask=True):
        """Read what both mod logs wrote since the last call (stamped with now); ask `cutvote state` in a game that is in a scene every
        ask_s and the UI state every 5 s otherwise, so a game whose change log is off still answers. Returns the new events."""
        io, now, new = self.io, self.io.clock(), []
        for slot in self.slots:
            if ask:
                try:
                    if self.kind(slot) in ('scene', 'pause') and now - self.asked[slot] >= self.S['ask_s']:
                        self.asked[slot] = now; io.cmd(slot, 'puppet.ui', 'cutvote', 'state')
                    elif now - self.asked['ui'] >= 5.0:
                        io.cmd(slot, 'puppet.ui', 'state')
                except RuntimeError as error:
                    self.cmd_errors.append(str(error)[:160])
            for line in io.new_lines(slot):
                e = parse_event(line)
                if not e:
                    continue
                e.update(slot=slot, t=now)
                self.events.append(e); new.append(e)
                if e['kind'] == 'ui':
                    if e['scene'] not in ('scene', 'pause'):
                        self.progress_at[slot] = now
                    self.ui_line[slot] = e['line']
                elif e['kind'] == 'identity':
                    self.progress_at[slot] = now
        if ask and now - self.asked['ui'] >= 5.0:
            self.asked['ui'] = now
        return new

    def wait_for(self, pred, seconds, ask=True):
        """PRED true within SECONDS (and the run's total budget): its value, else None. Events are pumped on every turn."""
        end = self.io.clock() + min(seconds, max(0.0, self.left()))
        while True:
            self.pump(ask)
            value = pred()
            if value:
                return value
            if self.io.clock() >= end:
                return None
            self.io.sleep(self.S['poll_s'])

    def press(self, slots_lines, timeout=None):
        """Pad scripts started in every named game at once and waited for while the logs are pumped: {slot: finished}."""
        io = self.io
        tokens = {slot: io.pad(slot, lines, wait=False) for slot, lines in slots_lines.items()}
        longest = max(storydrive.pad_ms(lines) for lines in slots_lines.values()) / 1000
        end = io.clock() + (timeout or longest + 15)
        done = {}
        while len(done) < len(tokens) and io.clock() < end:
            self.pump()
            for slot, token in tokens.items():
                if slot not in done and io.pad_finished(slot, token):
                    done[slot] = True
            if len(done) < len(tokens):
                io.sleep(self.S['poll_s'])
        self.pump()
        return {slot: slot in done for slot in tokens}

    def ask_state(self, slot, seconds=6.0):
        """`puppet.ui cutvote state` to one game and its answer (a state event newer than the ask), or None."""
        mark = len(self.events)
        try:
            self.io.cmd(slot, 'puppet.ui', 'cutvote', 'state')
        except RuntimeError as error:
            self.cmd_errors.append(str(error)[:160]); return None
        self.asked[slot] = self.io.clock()
        return self.wait_for(lambda: next((e for e in self.events[mark:] if e['slot'] == slot and e['kind'] == 'state'), None), seconds, ask=False)

    def snap(self, slot):
        return parse_snapshot(self.io.snapshot(slot))

    def both_in_scene(self):
        return all(self.kind(s) in ('scene', 'pause') for s in self.slots)

    def press_skip(self, slot):
        """A player's skip: storydrive's pointer click on the Skip prompt; when the game then opens its pause dialog the dialog's own Skip
        (storydrive's PAUSE_SKIP). One attempt sequence, nothing repeated."""
        rec = dict(slot=slot, at=self.rel(self.io.clock()), clicks=0)
        opened = False
        for attempt in range(5):   # a first press may only show the prompt, the next ones (a click, a held press, in turn) open the page
            click = storydrive.action_for('cutscene', None, attempt)
            self.press({slot: click}); rec['click'] = click; rec['clicks'] = attempt + 1
            opened = self.wait_for(lambda: self.kind(slot) == 'pause', 4.0)
            if opened or self.kind(slot) not in ('scene', 'pause'):
                break
        rec['pause_opened'] = bool(opened)
        if opened:
            pause = storydrive.action_for('demo_pause', None, 0)
            self.press({slot: pause}); rec['pause'] = pause
        rec['done_at'] = self.rel(self.io.clock())
        return rec

    def close_pause(self, slot, v, name):
        """A pause dialog left up after the window: Continue (ENTER on its first item), once, recorded."""
        if self.kind(slot) == 'pause':
            self.press({slot: ['tap ESC', 'wait 1000']}); v[name] = 'pause page still open after the window: ESC (Continue) pressed once, never its Skip'

    # -- stage see
    def see(self):
        io, v, S = self.io, self.values('see'), self.S
        self.require('both_see_each_other', io.shown())
        for slot in self.slots:
            io.pad(slot, WAKE)
        io.sleep(6)
        for slot in self.slots:
            io.cmd(slot, 'puppet.ride', 'place', *OFF_STANCE)
        io.sleep(2)
        for slot in self.slots:
            snap = self.snap(slot)
            d = decide_ready(snap)
            v[f's{slot}'] = dict(ready=d['why'], carried=snap['carried'], units=snap['units'])
            self.require(f'start_ready_s{slot}', d['ok'])
        want = 1 if S['rule'] == 'each' else 0
        end = io.clock() + S['rule_wait_s']
        answers = {}
        while True:
            for slot in self.slots:
                answers[slot] = self.ask_state(slot) or answers.get(slot)
            if all(decide_rule_state(answers.get(s), want)['ok'] for s in self.slots) or io.clock() >= end or self.left() <= 0:
                break
            io.sleep(3)
        v['rule'] = S['rule']
        for slot in self.slots:
            d = decide_rule_state(answers.get(slot), want)
            v[f'state_s{slot}'] = d['why']
            self.check(f'state_answers_s{slot}', answers.get(slot) is not None)
            self.require(f'rule_reached_s{slot}', d['ok'])

    # -- stage hand_in
    def dismiss_boxes(self, slot):
        io, seen, boxes = self.io, [], 0
        for i in range(14):
            n = layer_count(io.ui(slot)); seen.append(n)
            if n == 1:
                io.pad(slot, ['tap ENTER', 'wait 600']); boxes += 1
                continue
            if boxes or i >= 4:
                break
            io.sleep(1.5)
        return dict(layers=seen, boxes=boxes)

    def prepare_confirm(self, slot, v, stances):
        """Open the terminal, make it ready for Complete Order and judge the state. Raises (never confirms) when it is not what the stage
        means. Returns True when the confirm may be pressed."""
        io, key = self.io, f's{slot}'
        opened, tries = None, []
        for attempt, stance in enumerate(stances):
            io.settle_world(slot)
            io.pad(slot, WAKE, timeout=30)
            for other in self.slots:
                if other != slot and attempt == 0 and not self.busy.get(other):
                    io.cmd(other, 'puppet.ride', 'place', *OFF_STANCE)
            io.cmd(slot, 'puppet.ride', 'place', *stance); io.sleep(1.5)
            io.pad(slot, ['key F 2000', 'wait 800'])
            opened = io.wait_state(slot, lambda s: 'TerminalOperation' in s, 10)
            tries.append(dict(stance=list(stance), ui=(opened or io.ui(slot))[:200]))
            if opened:
                break
        v[f'terminal_{key}'] = tries
        self.require(f'terminal_open_{key}', opened)
        io.pad(slot, OPEN_MORE)
        v[f'boxes_{key}'] = self.dismiss_boxes(slot)
        snap = self.snap(slot)
        d = decide_ready(snap)
        v[f'before_confirm_{key}'] = d['why']
        io.picture(slot, f'cutvote-complete-s{slot}')
        self.require(f'ready_to_confirm_{key}', d['ok'])
        return True

    def hand_in(self):
        io, v, S = self.io, self.values('hand_in'), self.S
        self.busy = {}
        t_confirm = {}
        self.prepare_confirm(0, v, STANCE_TRIES[:1] * 3)
        token0 = io.pad(0, CONFIRM, wait=False); t_confirm[0] = io.clock(); self.busy[0] = True
        t_start1 = io.clock()   # s1 starts its own terminal at once: the first confirm was judged OK and sent
        self.prepare_confirm(1, v, STANCE_TRIES)
        token1 = io.pad(1, CONFIRM, wait=False); t_confirm[1] = io.clock()
        end = io.clock() + 40
        while io.clock() < end and not (io.pad_finished(0, token0) and io.pad_finished(1, token1)):
            self.pump(); io.sleep(S['poll_s'])
        start = decide_gap(t_confirm.get(0), t_start1, S['start_gap_s'])
        v['start_gap'] = start
        self.check('second_started_at_once', start['ok'])
        gap = decide_gap(t_confirm.get(0), t_confirm.get(1), S['handin_gap_s'])
        v['confirm_gap'] = gap
        self.check('both_confirmed_within_gap', gap['ok'])
        self.require('confirm_pads_finished', io.pad_finished(0, token0) and io.pad_finished(1, token1))
        repeats = {}
        for s in self.slots:   # still the terminal's own list: the press was swallowed (a late tutorial box), once more at most twice
            for attempt in range(2):
                line = io.ui(s)
                if 'HandcuffDevice' not in line or not decide_ready(self.snap(s))['ok']:
                    break
                self.dismiss_boxes(s)
                if decide_ready(self.snap(s))['ok']:
                    io.pad(s, CONFIRM, timeout=60); repeats[f's{s}'] = attempt + 1
        v['confirm_repeats'] = repeats
        v['rows_after_confirm'] = {f's{s}': dict(order10=order_view(self.snap(s), ORDER)) for s in self.slots}
        self.clear_results(v)
        v['ids_before_chain'] = {f's{s}': identity_samples(self.events, s, self.t_zero)[:8] for s in self.slots}   # the hand-in animation's id, per game
        reached = {}

        def both():
            for s in self.slots:
                if real_scene(self.ui_line[s]):
                    reached.setdefault(s, self.io.clock())
            self.light()
            return len(reached) == 2
        got = self.wait_for(both, S['scene_s'])
        v['first_scene_at'] = {f's{s}': self.rel(t) for s, t in reached.items()}
        v['ui_s0'], v['ui_s1'] = (self.ui_line[0] or '')[:200], (self.ui_line[1] or '')[:200]
        self.require('both_reach_first_cutscene', got)

    def clear_results(self, v):
        """After a good confirm the game plays the hand-in animation (TerminalOperation+Cutscene, a real scene, about 40 s when nothing is
        pressed), then the Results screens, then the chain. Nothing is pressed meanwhile (a press there opens the pause page; a stray
        pause page is closed with ESC). The first Results screen is waited for CUTVOTE_RESULTS_WAIT_S (90); both are then clicked away
        together: s0 waits at its own until s1 shows one (CUTVOTE_RESULTS_HOLD_S), so that the games enter the chain close together."""
        io, S = self.io, self.S
        t0, pressed, held_since, last_press, esc = io.clock(), 0, None, None, 0
        end = t0 + S['results_wait_s'] + 90
        while io.clock() < end and self.left() > 0:
            self.pump()
            now = io.clock()
            res = {s: is_results(self.ui_line[s]) for s in self.slots}
            if not any(res.values()) and all(real_scene(self.ui_line[s]) for s in self.slots):
                break    # in the chain already (the animation and Results were skipped or too quick to see)
            stray = [s for s in self.slots if self.kind(s) == 'pause' and not res[s]]
            if stray:
                self.press({s: ['tap ESC', 'wait 1200'] for s in stray}); esc += 1
                continue
            if not any(res.values()):
                if pressed and now - last_press > 3:
                    break
                if not pressed and now - t0 > S['results_wait_s']:
                    break
                io.sleep(S['poll_s']); continue
            if res[0] != res[1] and held_since is None:
                held_since = now
            if res[0] != res[1] and now - held_since < S['results_hold_s']:
                io.sleep(S['poll_s']); continue
            held_since = None
            self.press({s: list(RESULTS) for s in self.slots if res[s]}); pressed += 1; last_press = io.clock()
        v['results_screens'] = dict(pressed=pressed, seconds=round(io.clock() - t0, 1), esc_closed_pauses=esc,
                                    still={f's{s}': is_results(self.ui_line[s]) for s in self.slots})
        self.require('results_cleared', not any(is_results(self.ui_line[s]) for s in self.slots))

    def light(self):
        """Between the hand-in and the first scene only what is in the way is pressed: loading, dialogue, Game Over (never a skip)."""
        acts = {}
        for s in self.slots:
            k, info = storydrive.classify(self.ui_line[s])
            if is_results(self.ui_line[s]):
                acts[s] = list(RESULTS)
            elif k in ('loading', 'dialogue', 'gameover'):
                acts[s] = storydrive.action_for(k, info, 0)
            elif self.kind(s) == 'pause':   # a stray press opened the pause page: close it (Continue), never Skip
                acts[s] = ['tap ESC', 'wait 1200']
        if acts:
            self.press(acts)

    # -- stage identity
    def identity(self):
        """Both in a skippable scene and naming the same identity. Waits through scenes that are not skippable or whose state is missing."""
        io, v, S = self.io, self.values('identity'), self.S
        end = io.clock() + S['ident_s'] + 30
        decided, started = None, None
        while io.clock() < end and self.left() > 0:
            self.pump()
            if not self.both_in_scene():
                started = None; io.sleep(S['poll_s']); continue
            if started is None:
                started = io.clock()
            states = {s: self.ask_state(s, 4.0) for s in self.slots}
            if not all(states.values()):
                continue
            if not all(st['active'] and st['skippable'] for st in states.values()):
                v.setdefault('not_skippable', []).append({f's{s}': dict(id=st['id'], active=st['active'], skippable=st['skippable']) for s, st in states.items()})
                started = None
                self.wait_for(lambda: not self.both_in_scene(), 20)   # a scene that cannot be skipped plays out: the next one
                continue
            io.sleep(3)
            self.pump()
            for s in self.slots:
                self.ask_state(s, 3.0)
            samples = {s: identity_samples(self.events, s, started - 1.5) for s in self.slots}
            decided = decide_identity(samples)
            v['attempt'] = decided
            if decided['ok'] or io.clock() - started >= S['ident_s']:
                break
        if decided is None:
            decided = no('no scene both games were in with a state answer in time')
        v['ids'] = decided.get('ids')
        v['judged'] = decided['why']
        self.check('identity_same_in_both', decided['ok'])
        force = decide_rule_in_force(self.events, self.slots, S['rule'], self.t_zero)
        v['rule_in_force'] = force
        self.check('identity_rule_in_force', force['ok'])
        self.require('identity_stage_saw_a_scene', self.both_in_scene())
        st = {s: last_state(self.events, s, self.t_zero) for s in self.slots}
        a = st[self.first]
        self.scene = dict(id=a['id'] if a else None, source=a['source'] if a else None, t=self.io.clock(),
                          occ={s: (st[s] or {}).get('occ') for s in self.slots})
        v['scene'] = dict(self.scene, t=self.rel(self.scene['t']), occ={f's{s}': o for s, o in self.scene['occ'].items()})
        self.require('scene_identified', a and a['active'])

    # -- stages blocked / agree / hold / each
    def have_scene(self, v, name):
        ok = self.both_in_scene() and all((last_state(self.events, s, self.t_zero) or {}).get('id') == self.scene['id'] for s in self.slots)
        if not ok:
            v[f'{name}_not_run'] = f'not both in scene {self.scene["id"]}: ui s0 {self.kind(0)}, s1 {self.kind(1)}'
            self.check(f'{name}_scene_still_there', False)
        return ok

    def blocked(self):
        io, v, S = self.io, self.values('blocked'), self.S
        if not self.have_scene(v, 'blocked'):
            return
        first, second, sid = self.first, self.second, self.scene['id']
        t0 = io.clock()
        rec = self.press_skip(first)
        v['press'] = rec
        t_end = max(io.clock(), t0) + S['block_s']
        v['host_slot'] = S['host_slot']; v['first'] = first; v['second'] = second
        self.wait_for(lambda: io.clock() >= t_end, S['block_s'] + 2)
        for slot in self.slots:
            io.picture(slot, f'cutvote-blocked-s{slot}')
        v['pictures'] = [f'cutvote-blocked-s{s}' for s in self.slots]
        states = {s: self.ask_state(s) for s in self.slots}
        t_judge = io.clock()
        d = decide_blocked(self.events, first, second, sid, t0, t_judge, states)
        v['events'] = [brief(e, self.t_zero) for e in self.events if t0 < e['t'] <= t_judge][-60:]
        for k in ('blocked', 'counted', 'other_ok'):
            v[k] = d[k]
        v['count_text'] = d['count_text']
        self.check('blocked_scene_not_ended_in_asker', d['blocked']['ok'])
        self.check('blocked_vote_counted', d['counted']['ok'])
        self.check('blocked_other_game_unaffected', d['other_ok']['ok'])
        self.close_pause(first, v, 'pause_closed_first')
        self.t_blocked = t0

    def agree(self):
        io, v, S = self.io, self.values('agree'), self.S
        if not self.have_scene(v, 'agree'):
            return
        first, second, sid = self.first, self.second, self.scene['id']
        t0 = io.clock()
        v['press'] = self.press_skip(second)
        limit = io.clock() - t0 + S['agree_s']   # the 15 s count from the end of the press sequence
        self.wait_for(lambda: left_at(self.events, first, t0, sid) is not None and left_at(self.events, second, t0, sid) is not None, S['agree_s'])
        d = decide_agree(self.events, first, second, sid, t0, limit)
        v['judged'] = d
        self.check('agree_both_left_in_time', d['ok'])
        for s in self.slots:
            self.close_pause(s, v, f'pause_closed_s{s}')

    def next_scene(self, v, seconds):
        """Both games in a scene that is not the one settled so far: the new scene's id per game (state answers)."""
        old = self.scene['occ']
        found = {}

        def look():
            if not self.both_in_scene():
                return False
            for s in self.slots:
                st = self.ask_state(s, 3.0)
                if not st or not st['active'] or st['occ'] == old.get(s) or not st['skippable']:
                    return False
                found[s] = st
            return True
        got = self.wait_for(look, seconds)
        v['next_scene'] = {f's{s}': dict(id=st['id'], source=st['source'], occ=st['occ']) for s, st in found.items()} if got else None
        return got and found

    def hold(self):
        io, v, S = self.io, self.values('hold'), self.S
        found = self.next_scene(v, S['scene_s'])
        self.require('next_scene_both', found)
        first, second = self.first, self.second
        sid = found[first]['id']
        v['ids_equal_in_next_scene'] = found[0]['id'] == found[1]['id']
        self.check('next_scene_same_identity', found[0]['id'] == found[1]['id'] and found[0]['source'] == found[1]['source'])
        t0 = io.clock()
        self.press({first: list(HOLD_PAD)}, timeout=S['hold_s'] + 10)
        self.wait_for(lambda: left_at(self.events, first, t0, sid) is not None, max(1.0, S['hold_s'] - (io.clock() - t0)))
        io.sleep(3)
        self.pump()
        st = self.ask_state(second)
        d = decide_hold(self.events, first, second, sid, t0, S['hold_s'], st, io.faults())
        v['judged'] = d
        v['events'] = [brief(e, self.t_zero) for e in self.events if e['t'] > t0 and e['kind'] != 'ui'][-40:]
        self.check('hold_first_left_alone', d['first_left']['ok'])
        self.check('hold_other_game_stays', d['second_ok']['ok'])
        self.check('hold_other_game_unbroken', d['second_unbroken']['ok'])
        self.scene = dict(id=sid, source=found[first]['source'], t=io.clock(), occ={s: found[s]['occ'] for s in self.slots})

    def each(self):
        io, v, S = self.io, self.values('each'), self.S
        if not self.have_scene(v, 'each'):
            return
        first, second, sid = self.first, self.second, self.scene['id']
        t0 = io.clock()
        v['press'] = self.press_skip(first)
        limit = io.clock() - t0 + S['each_s']
        self.wait_for(lambda: left_at(self.events, first, t0, sid) is not None, S['each_s'])
        io.sleep(3); self.pump()
        d = decide_each(self.events, first, second, sid, t0, limit)
        v['judged'] = d
        self.check('each_press_ended_the_scene', d['first_left']['ok'])
        self.check('each_other_game_not_taken_along', d['other_ok']['ok'])
        for s in self.slots:
            self.close_pause(s, v, f'pause_closed_s{s}')

    # -- stage rest
    def rest(self):
        """Both driven to gameplay with ordinary skips, both pressing in the same round."""
        io, v, S = self.io, self.values('rest'), self.S
        t0 = io.clock(); end = t0 + S['rest_s']
        tries = {0: {}, 1: {}}
        calm_since, nobody, kinds = None, [], []
        result = None
        while io.clock() < end and self.left() > 0:
            self.pump()
            now = io.clock()
            cl = {}
            for s in self.slots:
                line = self.ui_line[s]
                k, info = storydrive.classify(line)
                if is_results(line):
                    k = 'results'
                cl[s] = (k, info, line)
            pair = (cl[0][0], cl[1][0])
            if not kinds or kinds[-1] != pair:
                kinds.append(pair)
            if all(cl[s][0] in storydrive.CALM for s in self.slots):
                calm_since = calm_since or now
                if now - calm_since >= S['calm_s']:
                    result = 'calm'; break
                io.sleep(1.0); continue
            calm_since = None
            for s in self.slots:
                if now - self.progress_at[s] > S['stuck_s'] and cl[s][0] not in storydrive.CALM:
                    v['stuck'] = dict(slot=s, ui=(self.ui_line[s] or '')[:200], kind=cl[s][0], seconds=round(now - self.progress_at[s]))
                    self.require(f'rest_not_stuck_s{s}', False)
            if nobody_can_skip(max(self.progress_at.values()), now, [self.kind(s) for s in self.slots], S['nobody_s']) and len(nobody) < 3 and (not nobody or now - nobody[-1]['at_abs'] > S['nobody_s']):
                nobody.append(dict(at=self.rel(now), at_abs=now, ui={f's{s}': (self.ui_line[s] or '')[:160] for s in self.slots},
                                   state={f's{s}': self.ask_state(s, 3.0) for s in self.slots}))
                self.press({s: list(HOLD_PAD) for s in self.slots}, timeout=15)
                continue
            acts = {}
            for s in self.slots:
                k, info, line = cl[s]
                if k == 'results':
                    acts[s] = list(RESULTS)
                elif k not in storydrive.PASSIVE and k not in storydrive.CALM:
                    lines = storydrive.action_for(k, info, tries[s].get(k, 0))
                    if lines:
                        tries[s][k] = tries[s].get(k, 0) + 1; acts[s] = lines
            if acts:
                self.press(acts)
            io.sleep(1.0)
        v['nobody_could_skip'] = [{k: x for k, x in n.items() if k != 'at_abs'} for n in nobody]
        v['kinds'] = [f'{a}/{b}' for a, b in kinds[-40:]]
        v['seconds'] = round(io.clock() - t0, 1)
        self.check('nobody_could_skip_never', not nobody)
        self.require('rest_reached_gameplay', result == 'calm')
        for s in self.slots:
            d = self.wait_decision(s)
            v[f'order_s{s}'] = d['why']
            self.check(f'order_completed_s{s}', d['ok'])

    def wait_decision(self, slot):
        last = {}

        def look():
            last['d'] = decide_rest(self.snap(slot))
            return last['d']['ok']
        self.wait_for(look, 40, ask=False)
        return last['d']

    # -- stage clean
    def clean(self):
        io, v = self.io, self.values('clean')
        self.check('alive', io.alive())
        self.check('no_crash_records', io.faults())
        errors = {f's{s}': error_lines(io.log(s)) for s in self.slots}
        v['error_lines'] = errors
        v['feature_lines'] = {f's{s}': feature_lines(io.log(s)) for s in self.slots}
        self.check('no_error_lines', not any(errors.values()))
        reuse = id_reuse(self.events, self.slots)
        v['id_reuse'] = reuse
        v['cmd_errors'] = self.cmd_errors[-10:]
        self.check('chain_ids_agree', reuse['chain_equal'] is not False and all(reuse['per_game'][f's{s}'] for s in self.slots))
        self.report['timeline'] = [brief(e, self.t_zero) for e in self.events if e['kind'] != 'ui' or e['scene'] != 'other'][-150:]

    def stages(self):
        return [(name, getattr(self, name)) for name in stages_for(self.S['rule'])]


def read_options():
    """--rule is taken out of the command line before feature_smoke.entry() parses it (it knows nothing of it)."""
    try:
        rule, rest = take_rule(sys.argv[1:])
        settings({}, rule)
        sys.argv[1:] = rest
    except ValueError as error:
        raise SystemExit(f'cutvote: {error}')
    return rule


CHOSEN_RULE = read_options()
from feature_smoke import entry
entry('cutvote', __doc__, __file__, lambda: dict(rule=CHOSEN_RULE, stages=list(stages_for(CHOSEN_RULE)), baseline='ep1 --only autosave1',
                                                 policy_set=f'cutscene_skip={CHOSEN_RULE}', first_asker=f's{roles(CHOSEN_RULE)[0]}'))
import subprocess
import time
import traceback
from group_live import Live, PY, in_world, shown_pattern
S = settings(os.environ, CHOSEN_RULE)
live = Live('cutvote', sys.argv[1], 48040, slots=(0, 1))
if live.warm:
    raise SystemExit('cutvote: run it cold: it completes order 1 and plays its cutscene chain, so it never leaves a warm session as it found it')
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log
report['mode'] = f'rule-{CHOSEN_RULE}'
report['settings'] = dict(S)


def configure(c, slot):
    # share_story_cases OFF by name: it defaults on with the case ledger and group_orders (mod, 2026-12-04), and the ledger keeps each
    # story unit once for the group, so the game that says hello second lost its four cases and stage `see` (all four carried in both,
    # each hands in alone) failed start_ready_s0 (zq/zb runs). The server's cutscene_skip rule is the only rule in force.
    c.update(group_orders=True, share_story_cases=False)
    if os.environ.get('CUTVOTE_CONFIG'):   # extra config keys for this run (JSON), e.g. the story panel for the vote card
        import json
        c.update(json.loads(os.environ['CUTVOTE_CONFIG']))


class LiveIO:
    """The scenario's io on the real pair: the mod's pad and command files through ds.py, missions.py natively."""
    clock, sleep = staticmethod(time.monotonic), staticmethod(time.sleep)
    offsets = {}

    def shown(self):
        return all(re.search(shown_pattern(2), live.log(s)) for s in live.slots)

    def pad(self, slot, lines, timeout=60, wait=True):
        if wait:
            return live.pad_done(slot, lines, timeout)
        path = live.log_path(slot)
        mark = path.stat().st_size if path.exists() else 0
        ds(slot, 'pad', *lines)
        return dict(mark=mark)

    def pad_finished(self, slot, token):
        path = live.log_path(slot)
        if not path.exists():
            return False
        with path.open('rb') as f:
            f.seek(token['mark']); data = f.read().decode('utf-8', 'replace')
        return bool(re.search(r'PAD script (finished|FAILED|refused)', data))

    def cmd(self, slot, *words):
        ds(slot, 'cmd', *map(str, words))

    def ui(self, slot):
        return live.ui(slot)

    def new_lines(self, slot):
        """The complete lines written to the slot's mod log since the last call (the first call: from the start of the log)."""
        path = live.log_path(slot)
        if not path.exists():
            return []
        offset = self.offsets.get(slot, 0)
        with path.open('rb') as f:
            end = f.seek(0, 2)
            if not 0 <= offset <= end:
                offset = 0
            f.seek(offset); data = f.read()
        cut = data.rfind(b'\n') + 1
        self.offsets[slot] = offset + cut
        return data[:cut].decode('utf-8', 'replace').splitlines()

    def wait_state(self, slot, predicate, timeout):
        return live.wait_ui(slot, predicate, timeout)

    def wait_layers(self, slot, want, timeout):
        return live.wait_ui(slot, lambda s: layer_count(s) == want, timeout)

    def snapshot(self, slot):
        """missions.py on the game's pid (all orders; the unit rows of orders 10 and 20 always)."""
        win = subprocess.run(['wslpath', '-w', str(live.tools / 'missions.py')], capture_output=True, text=True).stdout.strip()
        done = subprocess.run(PY + [win, str(runtime.run(slot)['pid']), 'all', 'units=%x,%x' % (ORDER, NEXT)], capture_output=True, text=True,
                              errors='replace', timeout=90, cwd='/mnt/c')
        return done.stdout

    def settle_world(self, slot, tries=6):
        for _ in range(tries):
            state = live.ui(slot)
            if not state or state.startswith('UI state: unknown') or in_world(state):
                break
            if 'Cutscene' in state or 'Loading' in state or state.startswith(('UI state: cutscene', 'UI state: loading')):
                time.sleep(2)
            else:
                live.pad_done(slot, ['tap ESC', 'wait 1200'], timeout=15)
        time.sleep(1.5)

    def alive(self, slots=None):
        return live.alive(slots)

    def faults(self):
        launches = runtime.started or [(s, runtime.active[s]) for s in live.slots]
        return all(runtime.no_faults(s, launches) for s in live.slots)

    def log(self, slot):
        return live.since(slot)

    def picture(self, slot, name):
        try:
            ds(slot, 'shot', name)   # for the record: never judged
        except RuntimeError:
            pass

    def skip(self, name, why):
        live.skip(name, why)


scenario = Scenario(LiveIO(), check, live.require, report, S)
try:
    live.setup(configure, ('--policy-set', f'cutscene_skip={CHOSEN_RULE}'), baseline=('ep1', '--only', 'autosave1'))
    live.run_stages(scenario.stages())
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
    try:
        report['feature_lines'] = {f's{s}': feature_lines(live.since(s)) for s in live.slots}
        report['timeline'] = [brief(e, scenario.t_zero) for e in scenario.events if e['kind'] != 'ui' or e['scene'] != 'other'][-150:]
    except Exception:
        pass
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
