#!/usr/bin/env python3
"""The two native writes behind the world's camp MULEs in group play, in two real games: the baggage gate's detour on the
game's can-move check (`group_baggage_gate_apply`) and the hide of a corpse another game carries off (`group_corpse_apply`).
Mod docs/reference/features/enemies.md "The baggage gate" and "Corpses".

Usage: dskit smoke muleapply TAG [--dry|--plan] [--warm [--from STAGE]] [--soft|--strict].

Two group-play copies on ep3-28h, the Lake Knot camp (MULEAPPLY_CAMP_AT, default 1370,216,150), `group_enemies`,
`group_enemy_authority` (and the keys the launcher writes with it), both apply keys on in both copies, lab godmode.
s0 stands by the camp's central MULE (MULEAPPLY_NEAR_M, 8 m), s1 MULEAPPLY_FAR_M (50) m west of that MULE at the camp's height: the camp is
s0's game's, s1's game follows its MULEs as puppets.

setup   both see each other; the gate says it is in (`BAGGAGE the can-move check is gated`) in both; the camp's MULEs listed in
        s0's game (`wcargo mule near`); after the placing, the anchor MULE is `mine yes` in s0's `worldmules` and `puppet yes` in
        s1's, and s1's BAGGAGE line says `puppets yes` (the gate is per MULE: the camp's other MULEs may be either game's).
gate    s1 makes a crate (`puppet.cargo create`, Resins) and asks the game's own MULE take (`wcargo gather UUID INDEX`, the take
        0x2acc050 reaches the check 0x2cd2390 through 0x2aa48e0 -> 0x2cd21d0 -> 0x2cd22c0) for the central MULE: the take is
        refused (result `not taken`, the record still on the ground) and the gate's refused counter grew. Then s0 does the
        same in its game (it runs that MULE): the record moves onto the MULE (location 2, carrier 8) and, when s0 follows no MULE
        itself, s0's refused counter did not grow. s1 picks its crate up (E): the record is on the porter (location 2, carrier 1): the gate lets a porter's
        own move through while puppets are held (optional: the pad may miss the crate). Both games' checks counters grew.
post    the post rule (a move into a MULE post is refused only where this game follows MULEs and runs none): s1 goes
        MULEAPPLY_POST_M (350) m west of the camp (its game lets every MULE go: a camp leaves a Sam beyond its engage
        distance + 20 m), waits, then stands 2 m behind s0 by the anchor MULE (a camp changes hands only to a Sam a margin
        nearer, so s0 keeps every MULE and s1's game follows them and runs none; live eg2post: 50 and 150 m west of the
        anchor s1's game still ran a western MULE), and asks
        `wcargo postcheck I` (the game's can-move check 0x2cd2390, through the gate's detour, with an empty list into the slot
        of a record lying on a MULE post, `wcargo posts near`) until its answer says `posts_held=yes`: the answer is 0, the
        reason 3 and the gate's refused counter grew. s0 (runs the camp) asks the same of its own post records: answer 1
        (the game's own answer for an empty list), its counter unchanged. Nothing moves. s1 walks back west of the MULE.
        With MULEAPPLY_GATE=off (the mutant) s1's answer is 1.
corpse  s0 kills the nearest standing MULE (`mule 3`); within 40 s both games list that key dead (`muleat`). s1 faces the
        corpse from 12 m (pictures for the record). s0 tries the game's own pick-up: 1 m from the corpse on each side in turn,
        facing it, E (`s0_picked_the_corpse_up` is recorded, not judged: live 2026-12-16 ae1ma and ae5ma the pad never picked it up, and the game's
        first-kill radio call plays meanwhile). When s0 carries it, s0 says carried itself; otherwise the smoke says s0's
        news through the server (`mule` event value 4 with s0's token, `carried_by` records which). Either way s1 logs
        `CORPSE carried elsewhere: hide key K` within 30 s and its MULEPOS row says `hidden yes` (the native hide read back).
        Then lying (s0's E, or value 3): `hidden no` (the native show); then gone (value 5): `hidden yes` again.
end     both alive, no fault record, no `unavailable` line for the gate or the hide.

Environment: MULEAPPLY_STAGES (comma list, default all), MULEAPPLY_CAMP_AT, MULEAPPLY_NEAR_M (8), MULEAPPLY_FAR_M (50), MULEAPPLY_POST_M (350),
MULEAPPLY_GATE (on|off: the apply key in both copies; off is the mutant: the take is then not refused), MULEAPPLY_CORPSE
(on|off: off is the mutant: nothing is hidden)."""
from feature_smoke import entry
import math
import os
import re
import sys
import time
import traceback

RESINS = 0x0782598d
STAGE_NAMES = ('setup', 'gate', 'post', 'corpse', 'end')
PICKUP = ['tap C', 'wait 1500', 'tap C', 'wait 2500', 'tap E 200', 'wait 3000']
E_TRIES = ('tap E 200', 'key E 1200', 'key E 2500')
ROW = re.compile(r'(WCARGO row=\w+[^\n]*)')
PREFIX = r'^(?:\d+ \d+ [0-9a-fA-F]+ )?'


# ---- pure parts (tests/test_muleapply_smoke.py) -------------------------------------------------------------------------
def fields(line):
    out = {}
    for word in str(line).split():
        key, eq, value = word.partition('=')
        if eq and key:
            out.setdefault(key, value)
    return out


def number(text):
    try:
        return int(str(text), 0)
    except (TypeError, ValueError):
        return None


def point(text):
    try:
        v = [float(p) for p in str(text).split(',')]
    except ValueError:
        return None
    return v if len(v) == 3 and all(math.isfinite(p) for p in v) else None


def metres(a, b):
    return None if not a or not b else round(math.dist(a[:2], b[:2]), 2)


def heading_deg(frm, to):
    """puppet.ride place's heading (degrees, 0 = +x, 90 = +y) of a Sam at FROM facing TO."""
    return round(math.degrees(math.atan2(to[1] - frm[1], to[0] - frm[0])) % 360.0, 1)


def toward(at, frm, m):
    """The point M metres from AT on the side FROM is (east when FROM is on top of AT)."""
    dx, dy = (frm[0] - at[0], frm[1] - at[1]) if frm else (1.0, 0.0)
    d = math.hypot(dx, dy)
    if d < 1e-3:
        dx, dy, d = 1.0, 0.0, 1.0
    return [at[0] + dx / d * m, at[1] + dy / d * m, at[2]]


def wcargo_rows(text, kind):
    out = []
    for m in ROW.finditer(text or ''):
        f = fields(m.group(1))
        if f.get('row') == kind:
            f['_line'] = m.group(1)[:300]
            out.append(f)
    return out


def mule_rows(text):
    """`wcargo mule near R` rows: [{uuid, at, actor}]."""
    return [dict(uuid=re.sub(r'[^0-9a-f]', '', f.get('uuid', '').lower()), at=point(f.get('at')), actor=number(f.get('actor')))
            for f in wcargo_rows(text, 'mule') if f.get('uuid')]


def census_records(text, hash_=None):
    out = []
    for f in wcargo_rows(text, 'rec'):
        r = dict(index=number(f.get('i')), handle=number(f.get('handle')), loc=number(f.get('loc')), carrier=number(f.get('carrier')),
                 hash=number(f.get('hash')), at=point(f.get('at')))
        if r['handle'] and (hash_ is None or r['hash'] == hash_):
            out.append(r)
    return out


def made_here(new, near, within=10.0):
    """The one new record within WITHIN m of NEAR (the porter who made it): the other game's crate is shared as a copy here
    (live 2026-12-16 ae2ma: s1's crate stood in s0's census beside s0's own), so the newest records are told apart by place."""
    mine = [r for r in new if r.get('at') and near and metres(r['at'], near) is not None and metres(r['at'], near) <= within]
    return mine[0] if len(mine) == 1 else None


def role(rows, uuid):
    """One MULE's role in a game's `worldmules` rows: 'puppet', 'mine' or None (native, unseen)."""
    for l in rows or []:
        if 'uuid %s ' % uuid in l:
            return 'puppet' if 'puppet yes' in l else 'mine' if 'mine yes' in l else None
    return None


def gather_result(text):
    """The `WCARGO row=gather ... result=...` outcome of a take: 'taken', 'refused' (the take said no), 'other', or None."""
    for m in re.finditer(r'WCARGO row=gather [^\n]*?native=(true|false) result=([^\n]*)', text or ''):
        res = m.group(2)
        if res.startswith('on the MULE'):
            return 'taken'
        if res.startswith('not taken'):
            return 'refused'
        return 'other'
    if re.search(r'WCARGO row=gather [^\n]*refused:', text or ''):
        return 'unavailable'
    return None


BAGGAGE_RX = re.compile(PREFIX + r'BAGGAGE checks (\d+) refused (\d+) unread (\d+) puppets (yes|no)', re.M)


def baggage(text):
    """The newest `BAGGAGE checks N refused N unread N puppets yes|no` line: dict(checks, refused, unread, puppets) or None."""
    last = None
    for m in BAGGAGE_RX.finditer(text or ''):
        last = dict(checks=int(m.group(1)), refused=int(m.group(2)), unread=int(m.group(3)), puppets=m.group(4) == 'yes')
    return last


def post_rows(text):
    """`wcargo posts` rows of records lying on a MULE post (loc 2): [dict(i, at, d)], nearest first when a distance is given."""
    out = []
    for f in wcargo_rows(text, 'post'):
        if f.get('loc') == '2' and f.get('i', '').isdigit():
            try:
                d = float(f.get('d', ''))
            except ValueError:
                d = None
            out.append(dict(i=int(f['i']), at=point(f.get('at', '')), d=d))
    return sorted(out, key=lambda r: 1e9 if r['d'] is None else r['d'])


def postcheck(text):
    """The newest `WCARGO row=postcheck` answer: dict(answer, reason, before, after, held, gated, refused) or 'refused: ...' or None."""
    last = None
    for f in wcargo_rows(text, 'postcheck'):
        line = f['_line']
        if ' refused: ' in line:
            last = 'refused: ' + line.split(' refused: ', 1)[1]
            continue
        if 'answer' not in f:
            last = 'unavailable'
            continue
        b, _, a = f.get('gate_refused', '').partition('->')
        last = dict(answer=int(f['answer']), reason=int(f.get('reason', '0')), before=int(b) if b.isdigit() else None,
                    after=int(a) if a.isdigit() else None, held=f.get('posts_held') == 'yes', gated=f.get('gated') == 'yes',
                    refused='result=refused by the gate' in line)
    return last


MULEPOS_RX = re.compile(PREFIX + r'MULEPOS test: key ([0-9a-fA-F]+) id ([0-9a-fA-F]+) lod (\d+) state (\d+) at (\S+) heading (\S+) ([0-9.]+) m'
                        r'( rides)?(?: hidden (yes|no))?', re.M)


def mulepos(text):
    """`muleat N` rows of one answer: {key: dict(id, lod, state, at, m, rides, hidden)} (the last row of a key wins)."""
    out = {}
    for m in MULEPOS_RX.finditer(text or ''):
        out[m.group(1).lower()] = dict(id=m.group(2).lower(), lod=int(m.group(3)), state=int(m.group(4)), at=point(m.group(5)),
                                       m=float(m.group(7)), rides=bool(m.group(8)), hidden=None if m.group(9) is None else m.group(9) == 'yes')
    return out


def corpse_lines(text, key=None):
    """The mod's `CORPSE ...` lines (of one key when given, hex without 0x)."""
    rows = re.findall(PREFIX + r'(CORPSE [^\n]*)', text or '', re.M)
    return [r for r in rows if key is None or re.search(r'key %s\b' % re.escape(key.lower()), r.lower())]


def onoff(env, name, default='on'):
    v = env.get(name, default)
    if v not in ('on', 'off'):
        raise SystemExit('%s: on or off' % name)
    return v


def settings(env=os.environ):
    camp = point(env.get('MULEAPPLY_CAMP_AT', '1370,216,150'))
    if not camp:
        raise SystemExit('MULEAPPLY_CAMP_AT: X,Y,Z')
    stages = [s.strip() for s in env.get('MULEAPPLY_STAGES', ','.join(STAGE_NAMES)).split(',') if s.strip()]
    bad = [s for s in stages if s not in STAGE_NAMES]
    if bad:
        raise SystemExit('MULEAPPLY_STAGES: a comma list of %s' % ', '.join(STAGE_NAMES))
    return dict(camp=camp, stages=stages, near=float(env.get('MULEAPPLY_NEAR_M', '8')), far=float(env.get('MULEAPPLY_FAR_M', '50')),
                post=float(env.get('MULEAPPLY_POST_M', '350')),
                gate=onoff(env, 'MULEAPPLY_GATE'), corpse=onoff(env, 'MULEAPPLY_CORPSE'))


S = settings()
entry('muleapply', __doc__, __file__, lambda: dict(stages=list(STAGE_NAMES), baseline='ep3-28h', camp_at=S['camp'], gate=S['gate'], corpse=S['corpse']))

from group_live import Live, until

live = Live('muleapply', sys.argv[1], 48106)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log
OBS = report.setdefault('observations', {})
report['settings'] = dict(S)
state = dict(anchor=None, mark=None)


def configure(c, slot):
    c.update(group_enemies=True, group_enemy_authority=True, group_enemy_restrain=True, group_enemy_perceive_apply=True,
             group_enemy_perceive_pick_apply=True, lab_godmode=True, group_corpses=True, group_baggage_gate=True,
             group_baggage_gate_apply=S['gate'] == 'on', group_corpse_apply=S['corpse'] == 'on')


def ask(slot, file, words, end, secs=30):
    mark = len(log(slot))
    ds(slot, 'cmd', file, *[str(w) for w in words])
    got = until(lambda: re.search(end, log(slot)[mark:], re.M), secs, .5)
    return log(slot)[mark:], bool(got)


def mules(slot, radius=400):
    text, ok = ask(slot, 'puppet.cargo', ['wcargo', 'mule', 'near', radius], r'WCARGO (?:row=end mules=|refused)')
    return mule_rows(text) if ok else []


def census(slot):
    text, ok = ask(slot, 'puppet.cargo', ['wcargo', 'census', 'used'], r'WCARGO (?:row=end mode=|refused)', 60)
    return census_records(text, RESINS) if ok else None


def muleat(slot, n=12):
    mark = len(log(slot))
    ds(slot, 'cmd', 'puppet.cargo', 'muleat', str(n))
    until(lambda: re.search(r'MULEPOS test: \d+ MULEs', log(slot)[mark:]), 15, .5)
    time.sleep(1)
    return mulepos(log(slot)[mark:])


def worldmules(slot):
    mark = len(log(slot)); ds(slot, 'cmd', 'puppet.cargo', 'worldmules'); time.sleep(3)
    return [l.strip()[:220] for l in re.findall(PREFIX + r'(WORLDMULE[^\n]*)', log(slot)[mark:], re.M)][:30]


def goto(slot, p, tries=3):
    for _ in range(tries):
        mark = len(log(slot))
        ds(slot, 'cmd', 'puppet.ride', 'goto', '%.1f' % p[0], '%.1f' % p[1], '%.1f' % p[2])
        got = until(lambda: re.search(r'RIDE goto (done|refused|unavailable)', log(slot)[mark:]), 45, .5)
        if got and got.group(1) == 'done':
            return True
        ds(slot, 'pad', 'tap C 150'); time.sleep(5)
    return False


def place(slot, p, heading=0.0):
    ds(slot, 'cmd', 'puppet.ride', 'place', '%.2f' % p[0], '%.2f' % p[1], '%.2f' % p[2], '%g' % heading)


def anchor_roles(uuid):
    """(s0's role, s1's role) of the anchor MULE now."""
    return role(worldmules(0), uuid), role(worldmules(1), uuid)


def baggage_now(slot, since=0):
    return baggage(log(slot)[since:])


def new_crate(slot, before, near):
    """Make a Resins crate behind SLOT's porter (NEAR: where he stands); its census row (index, handle, loc) or None."""
    mark = len(log(slot))
    ds(slot, 'cmd', 'puppet.cargo', 'create', str(RESINS))
    if not until(lambda: 'CARGO create id=' in log(slot)[mark:], 20):
        return None
    time.sleep(4)
    now = census(slot) or []
    new = [r for r in now if r['handle'] not in before]
    return made_here(new, near)





def record(slot, handle):
    for r in census(slot) or []:
        if r['handle'] == handle:
            return r
    return None


# -- stages ----------------------------------------------------------------------------------------------------------
def stage_setup():
    check('both_see_each_other', bool(until(lambda: all(re.search(r'OTHERS near 1 connected 1 bodies made 1 shown 1', log(s)) for s in (0, 1)), 90)))
    for s in (0, 1):
        ds(s, 'cmd', 'puppet.cargo', 'godmode', 'on')
    camp = S['camp']
    live.require('s0_at_camp', goto(0, [camp[0] - 30, camp[1], camp[2]]))
    live.require('s1_near_camp', goto(1, [camp[0] - 80, camp[1], camp[2]]))
    time.sleep(20)
    ms = mules(0)
    OBS['mules_s0'] = [dict(uuid=m['uuid'], at=m['at'], from_camp=metres(m['at'], camp)) for m in ms][:30]
    near = sorted((m for m in ms if m['at']), key=lambda m: metres(m['at'], camp) or 1e9)
    # The camp's MULEs patrol: the nearest stood 50 m from the centre on 2026-12-16 ae2ma and 64 m on ae4ma.
    live.require('camp_has_a_mule_within_100m', bool(near) and (metres(near[0]['at'], camp) or 1e9) <= 100)
    state['anchor'] = a = near[0]
    # goto puts the porter at the asked height (mod: a lift by the game is undone), so every asked height is above the ground:
    # the MULE's own height plus 2 m by the MULE, the camp's height (150, the kit's known standing points) for s1 (live
    # 2026-12-16 ae1ma: s1 asked at the MULE's height 45 m east landed under the terrain, z -17, and followed nothing).
    s0_at = toward(a['at'], [camp[0] - 30, camp[1]], S['near']); s0_at[2] = a['at'][2] + 2.0
    live.require('s0_by_the_mule', goto(0, s0_at))
    # s1 west of the MULE itself (live 2026-12-16 ae7ma: 70 m west of the camp centre put s1 among the western MULEs, 120 m from the
    # anchor, and its game listed the anchor not at all), at the camp's height.
    s1_at = [a['at'][0] - S['far'], a['at'][1], camp[2]]
    report['places'] = dict(s0=s0_at, s1=s1_at, anchor=a['at'])
    live.require('s1_west_of_the_mule', goto(1, s1_at))
    if S['gate'] == 'on':
        check('gate_in_both', bool(until(lambda: all('BAGGAGE the can-move check is gated' in log(s) for s in (0, 1)), 60)))
    wm = {}
    # The gate is per MULE (mod baggagegate.h): what is judged is the anchor's role, s0 runs it, s1 follows it (other MULEs may be
    # either game's: live 2026-12-16 ae8ma the camp split).
    def roles():
        wm[0], wm[1] = worldmules(0), worldmules(1)
        return role(wm[0], a['uuid']) == 'mine' and role(wm[1], a['uuid']) == 'puppet'
    got = until(roles, 60, 3)
    OBS['worldmules'] = {'s0': wm.get(0), 's1': wm.get(1)}
    if 'gate' in S['stages'] or 'corpse' in S['stages']:
        live.require('s1_follows_the_mule_s0_runs_it', bool(got))
    else:   # the post stage alone needs no anchor role: it moves s1 away until its game runs no MULE (live eg1post: a camp fight)
        live.optional('s1_follows_the_mule_s0_runs_it', bool(got))
    if S['gate'] == 'on' and got:
        b = {}
        def held():
            b[1] = baggage_now(1)
            return b[1] and b[1]['puppets']
        check('gate_puppets_s1_yes', bool(until(held, 45, 3)))
        b[0] = baggage_now(0)
        OBS['baggage_setup'] = {'s0': b.get(0), 's1': b.get(1)}
    state['mark'] = (len(log(0)), len(log(1)))
    report['pictures_setup'] = live.pictures('setup')


def stage_gate():
    a = state['anchor']
    before = {s: {r['handle'] for r in (census(s) or [])} for s in (0, 1)}
    crate = new_crate(1, before[1], report['places']['s1'])
    if S['gate'] == 'on':   # the take is judged only while s1's game holds puppets (its BAGGAGE line says so at once when it changes)
        live.require('s1_follows_the_mule_at_the_take', bool(until(lambda: anchor_roles(a['uuid']) == ('mine', 'puppet'), 45, 3)))
    b1 = baggage_now(1) or dict(checks=0, refused=0)
    live.require('s1_crate_made', bool(crate) and crate['loc'] == 1)
    report['crate_s1'] = crate
    text, _ = ask(1, 'puppet.cargo', ['wcargo', 'gather', a['uuid'], crate['index']], r'WCARGO row=gather [^\n]*(?:result=|refused:)', 20)
    report['gather_s1'] = [f['_line'] for f in wcargo_rows(text, 'gather')]
    res1 = gather_result(text)
    after = record(1, crate['handle'])
    report['crate_s1_after'] = after
    if S['gate'] == 'on':
        check('gate_refused_take_s1', res1 == 'refused' and bool(after) and after['loc'] == 1)
        grew = until(lambda: (lambda n: n and n['refused'] > b1['refused'])(baggage_now(1)), 40, 2)
        check('gate_refused_counter_grew_s1', bool(grew))
    else:
        report['gather_s1_result'] = res1
        check('gate_off_take_not_refused_s1', res1 == 'taken')   # the mutant: with the detour out, the take goes through
    # The game that runs the camp: the same take moves the crate onto the MULE.
    b0 = baggage_now(0) or dict(checks=0, refused=0)
    crate0 = new_crate(0, before[0], report['places']['s0'])
    live.require('s0_crate_made', bool(crate0) and crate0['loc'] == 1)
    text, _ = ask(0, 'puppet.cargo', ['wcargo', 'gather', a['uuid'], crate0['index']], r'WCARGO row=gather [^\n]*(?:result=|refused:)', 20)
    report['gather_s0'] = [f['_line'] for f in wcargo_rows(text, 'gather')]
    check('authority_take_permitted_s0', gather_result(text) == 'taken')
    time.sleep(32)
    n0 = baggage_now(0)
    report['baggage_after'] = {'s0': n0, 's1': baggage_now(1)}
    if S['gate'] == 'on':
        if n0 and n0['puppets']:   # s0 follows other MULEs too: its own MULEs' grabs of their puppets may be refused, the take above is what counts
            report['authority_refused_s0'] = n0['refused'] - b0['refused']
        else:
            check('authority_not_refused_s0', bool(n0) and n0['refused'] == b0['refused'] and n0['checks'] > b0['checks'])
    # A porter's own move in the game that holds puppets: the gate lets it through.
    if after and after['loc'] == 1:
        ds(1, 'pad', *PICKUP); time.sleep(8)
        mine = record(1, crate['handle'])
        report['crate_s1_pickup'] = mine
        live.optional('porter_move_permitted_s1', bool(mine) and mine['loc'] == 2 and mine['carrier'] == 1)


def posts(slot, radius=600):
    text, ok = ask(slot, 'puppet.cargo', ['wcargo', 'posts', 'near', radius], r'WCARGO (?:row=end posts|refused)', 30)
    return post_rows(text) if ok else []


def ask_post(slot, index):
    text, _ = ask(slot, 'puppet.cargo', ['wcargo', 'postcheck', index], r'WCARGO row=postcheck [^\n]*(?:result=|refused:)', 20)
    return postcheck(text), [f['_line'] for f in wcargo_rows(text, 'postcheck')]


def stage_post():
    camp = S['camp']
    # Away high above the ground (goto keeps the asked height and the porter falls to the ground; lab godmode is on).
    far = [camp[0] - S['post'], camp[1], camp[2] + 100]
    report['places']['s1_away'] = far
    live.require('s1_far_west', goto(1, far))
    time.sleep(30)
    report['baggage_away_s1'] = baggage_now(1)
    beside = [report['places']['s0'][0] - 2.0, report['places']['s0'][1], report['places']['s0'][2] + 1.0]
    report['places']['s1_post'] = beside
    live.require('s1_beside_s0', goto(1, beside))
    rows1 = posts(1)
    OBS['posts_s1'] = rows1[:12]
    live.require('s1_sees_a_post_record', bool(rows1))
    got = {}
    def held():
        got['a'], got['lines'] = ask_post(1, rows1[0]['i'])
        return isinstance(got['a'], dict) and (got['a']['held'] or S['gate'] == 'off')
    ok = until(held, 150, 6)
    report['postcheck_s1'] = got.get('lines')
    report['postcheck_s1_answer'] = got.get('a')
    report['baggage_post_s1'] = baggage_now(1)
    ans = got.get('a') if isinstance(got.get('a'), dict) else None
    if S['gate'] == 'on':
        live.require('s1_posts_held', bool(ok))
        check('post_refused_s1', bool(ans) and ans['answer'] == 0 and ans['reason'] == 3)
        check('post_refused_counter_grew_s1', bool(ans) and ans['after'] is not None and ans['before'] is not None and ans['after'] > ans['before'])
        check('post_refused_by_the_gate_s1', bool(ans) and ans['refused'])
    else:
        check('gate_off_post_allowed_s1', bool(ans) and ans['answer'] == 1)
    # The game that runs the camp: the same question into one of its own post records is the game's own answer.
    rows0 = posts(0)
    OBS['posts_s0'] = rows0[:12]
    if rows0:
        a0, lines0 = ask_post(0, rows0[0]['i'])
        report['postcheck_s0'] = lines0
        report['postcheck_s0_answer'] = a0
        if isinstance(a0, dict) and not a0['held']:
            check('post_allowed_s0', a0['answer'] == 1 and a0['after'] == a0['before'])
        else:
            report['post_s0_not_judged'] = 's0 follows MULEs and runs none, or no answer: %r' % (a0,)
    else:
        live.optional('s0_sees_a_post_record', False)
    goto(1, report['places']['s1'])


def shot(slot, name):
    """A picture of one game's screen under its own name (live.pictures names both copies' pictures alike)."""
    try:
        return ds(slot, 'shot', '%s-s%d' % (name, slot))[-200:]
    except Exception as error:
        return 'no picture: %s' % error


def say_corpse(key, value):
    """The corpse news as s0's game says it (`mule` event, value 3 lying, 4 carried, 5 gone) through the server, s0's token."""
    try:
        live.http('POST', '/coop/events', dict(kind='mule', key=int(key, 16), value=value), token=live.tokens[0], header='X-Coop-Token')
        return True
    except Exception as error:
        report.setdefault('say_errors', []).append(str(error)[-200:])
        return False


def stage_corpse():
    camp = S['camp']
    m0, m1 = len(log(0)), len(log(1))
    text, _ = ask(0, 'puppet.cargo', ['mule', '3'], r'MULE test: [^\n]*', 15)
    line = (re.findall(r'MULE test: [^\n]*', text) or [''])[-1]
    report['kill'] = line[:200]
    live.require('mule_killed_s0', bool(re.search(r'MULE test: id \w+ kind 3', line)))
    at = point((re.search(r' at (\S+) \(', line) or [None, ''])[1])
    rows = {}
    def dead_both():
        rows[0], rows[1] = muleat(0), muleat(1)
        k = [key for key, r in rows[0].items() if r['state'] == 3 and r['at'] and at and metres(r['at'], at) < 4]
        if not k:
            return None
        return k[0] if rows[1].get(k[0], {}).get('state') == 3 else None
    key = until(dead_both, 40, 3)
    report['dead_rows'] = {'s0': rows.get(0), 's1': rows.get(1)}
    live.require('dead_in_both', bool(key))
    state['key'] = key
    body = rows[0][key]['at']
    report['corpse_key'] = key
    # s1 faces the corpse from 12 m (asked 1.5 m above the corpse's height) for the record pictures.
    s1_at = toward(body, [camp[0] - 60, camp[1]], 12); s1_at[2] = body[2] + 1.5
    place(1, s1_at, heading_deg(s1_at, body)); time.sleep(4)
    rows1 = muleat(1).get(key, {})
    report['s1_before'] = rows1
    check('s1_corpse_shown_before', rows1.get('hidden') is False)
    report['pictures_before'] = {'s0': shot(0, 'corpse-before'), 's1': shot(1, 'corpse-before')}
    # The game's own pick-up: s0 1 m from the corpse on each side in turn, facing it, E.
    carried = False
    for side in ((-1, 0), (0, -1), (1, 0), (0, 1)):
        p = [body[0] + side[0], body[1] + side[1], body[2] + 0.5]
        place(0, p, heading_deg(p, body)); time.sleep(3)
        ds(0, 'pad', 'tap E 200', 'wait 2500'); time.sleep(5)
        r0 = muleat(0).get(key, {})
        report.setdefault('pickup_tries', []).append(dict(side=side, row=r0, picture=shot(0, 'pickup-%d%d' % side)))
        if r0.get('rides'):
            carried = True
            break
    report['carried_by'] = 's0 picked it up' if carried else 'injected: the pad did not pick it up, s0\'s carried news said through the server'
    report['s0_picked_the_corpse_up'] = carried   # recorded, not judged: the pad pick-up of a MULE corpse missed on every run (ae1ma, ae5ma)
    if carried:
        check('s0_said_carried', bool(until(lambda: any('carried here' in l for l in corpse_lines(log(0)[m0:], key)), 20)))
    else:
        check('carried_said_through_the_server', say_corpse(key, 4))
    if S['corpse'] == 'on':
        check('s1_hides_it', bool(until(lambda: any('carried elsewhere: hide' in l and 'not done' not in l for l in corpse_lines(log(1)[m1:], key)), 30)))
        check('s1_hidden_bit_set', bool(until(lambda: muleat(1).get(key, {}).get('hidden') is True, 20, 2)))
    else:
        check('s1_apply_off_not_done', bool(until(lambda: any('not done' in l for l in corpse_lines(log(1)[m1:], key)), 30)))
        check('s1_apply_off_still_shown', muleat(1).get(key, {}).get('hidden') is False)
    report['pictures_hidden'] = {'s1': shot(1, 'corpse-hidden')}
    # Put down again: the copy shows again (the game's own E when s0 carries it, else the news).
    if carried:
        ds(0, 'pad', 'tap E 200', 'wait 3000'); time.sleep(6)
        if muleat(0).get(key, {}).get('rides'):
            say_corpse(key, 3)
    else:
        say_corpse(key, 3)
    if S['corpse'] == 'on':
        check('s1_shows_it_again', bool(until(lambda: muleat(1).get(key, {}).get('hidden') is False, 30, 3)))
        report['pictures_shown'] = {'s1': shot(1, 'corpse-shown')}
        # Gone (incinerated, voided out) is final: hidden for good.
        say_corpse(key, 5)
        check('s1_hides_it_when_gone', bool(until(lambda: muleat(1).get(key, {}).get('hidden') is True, 30, 3)))
        report['pictures_gone'] = {'s1': shot(1, 'corpse-gone')}
    report['corpse_lines'] = {'s0': corpse_lines(log(0)[m0:])[-12:], 's1': corpse_lines(log(1)[m1:])[-12:]}


def stage_end():
    mark = state.get('mark') or (0, 0)
    bad = {'s%d' % s: re.findall(PREFIX + r'((?:BAGGAGE gate unavailable|CORPSE hide unavailable)[^\n]*)', log(s), re.M)[:3] for s in (0, 1)}
    report['unavailable'] = bad
    check('no_unavailable_lines', not any(bad.values()))
    report['baggage_end'] = {'s%d' % s: baggage_now(s) for s in (0, 1)}
    check('alive', live.alive())
    launches = runtime.started or [(s, runtime.active[s]) for s in live.slots]
    check('no_crash_records', all(runtime.no_faults(s, launches) for s in live.slots))


try:
    live.setup(configure)
    chosen = [(n, f) for n, f in (('setup', stage_setup), ('gate', stage_gate), ('post', stage_post), ('corpse', stage_corpse), ('end', stage_end))
              if n in S['stages'] or n in ('setup', 'end')]
    live.run_stages(chosen)
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    try:
        for s in (0, 1):
            ds(s, 'cmd', 'puppet.cargo', 'godmode', 'on')
    except Exception:
        pass
    runtime.cleanup(mods, originals, check)
    live.finish()
