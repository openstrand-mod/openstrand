#!/usr/bin/env python3
"""A MULE steals a ledger case and delivers it to its post, across two real games (mod config `case_ledger`,
`share_world_cargo`, `group_enemies`, `group_enemy_authority`; server `GET /coop/cases`).

Usage: dskit smoke mulesteal TAG [--dry|--plan].

Design: docs/design/world-cargo.md "MULE cargo" (stolen cargo), "MULE post live procedure" (P2) and "Live MULE theft: the
recipe and the unknowns". Two group-play copies on ep3-28h (the Lake Knot camp, MULESTEAL_CAMP_AT 1370,216,150), the real
game's own MULE AI (no puppet, no `wcargo gather`, nothing forced), the camp run by one game (authority: the nearer Sam's).

RESEARCH NOTE (what the real game does, what the kit can drive)
 Static, from the RE notes and the mod's research files; none of it is verified live except the lines marked LIVE.
 * The game's MULE theft is HTN behaviour data (names in the domain strings): `mule_chase_baggage_pickup`,
   `mule_notice_discovery_baggage_pickup`, `sticky_gun_baggage` (a sticky-gun lock on a cargo record, ground or carried),
   `rob_truck_baggage`, `pickup_baggage`, `mule_deliver_baggage` (to the camp's postbox/post), `give_up_pickup_baggage`; terms
   DsHasMuleBackpackBaggage0, DsHasMuleTemporaryBaggage0, DsIsMulePickingUpBaggage1, DsMuleGetStickyGunTargetBaggage1. The pick-up
   moves the record into the MULE's `MuleBackPack` slot (24) of its carrier (type 8); delivery moves it to a post carrier
   (type 9) or drops it when the MULE is downed. The native calls behind pickup and delivery were not traced; the MULE's take
   method 0x2acc050 (which `wcargo gather` calls) is the call the camp manager's update 0x2b57f90 makes.
 * What feeds it: the baggage radar (`DSAIHTNPlannerDaemonGroupRaderBaggage`; range float at [*(image+0x7bf29b8)+0x178]+0x24,
   not read) and the MULE Odradek component put knowledge `0x53` RaderBaggage at the nearest radar baggage, and `0x88`
   HasTemporaryBaggage while the actor's `+0xea4` bit 1 is set (copy `+0x120`); `0x2ae7c30` (no-perception knowledge,
   camp-less MULEs) injects them, a camp's own sensors do it for camp MULEs. Whether the radar counts a crate lying alone,
   or only cargo on a porter or a vehicle, is NOT KNOWN.
 * The theft the lab saw (LIVE, wc13): godmode off, MULEs beat the porter, his cases fell (put ground) and a MULE picked
   up a cargo record lying near it by its own AI (record 184, a MULE-dropped round item); then the porter died and the
   game took his cargo. So ground pick-up by the game's own AI happens; delivery was never seen (the porter's Game Over
   ended the run). `wcargo gather` (LIVE wc20) puts the record on the MULE (loc 2, carrier 8, same handle, matched by
   rec+0x90 slot -> slot+0x28 carrier == actor+0xe58, flags +0xea4 logged) but the MULE then kept it 15 minutes without
   delivering (p2a/p2b): the native take alone gives it no errand (the HTN picks the pick-up behaviour itself).
 * godmode (NO_DAMAGE_HIT) skips the whole damage message, hit reaction included: a godmode porter is never knocked down,
   so a porter carrying the case cannot be robbed while it is on. Beating a porter without godmode killed him once.
 What the kit can drive: `puppet.cargo create HASH` (a crate 2 m behind the porter, a ledger ground case), `puppet.ride place`
 (exact place), `puppet.cargo mule 9` (every calm camp on alert, the game's own ForceSetCPPhase), `godmode on|off`,
 `wcargo mule|posts|census|take`, `rec`, `worldmules` (who runs each camp MULE). Not readable today: a MULE's task or its
 actor flags (`+0xea4`, camp phase `+0x214`) outside `wcargo gather`'s own log line; the smoke therefore follows the MULE's
 place and its distance to the post as the proxy for "carrying it to the post" and records `worldmules` rows.
 TWO QUESTIONS, TWO RUNS. The default (MULESTEAL_RECIPES=gather) asks whether the co-op layer handles a theft: the game's own take call
 makes it at once, so every run judges the ledger, the post and the take-back. MULESTEAL_RECIPES=natural (calm,near) asks whether the
 game's AI steals by itself: a chance, so run it several times and count `natural` in the reports (`acted`, `seconds`). A natural run in
 which no MULE took the crate fails with report `outcome` `ai_did_not_act`: the co-op layer was not judged.
 THE BAIT. MULESTEAL_ITEM=HASH makes the crate of another item (default 0x0782598d, Resins). The camp's baggage radar
 (0x2ca8850) counts a record only with +0x204 bit 0x80000, which its creation (0x2c843a0) sets for Locked items (+0x3a 0: order
 and lost cargo, e.g. 0x3d58915b) and decoy cargo (0x1a8b69f4, 0x4e410d1f). Resins are neither: use a Locked item with `natural`.
 THE RECIPE (each rung waits for the record to leave the ground, the first theft ends the ladder; a failed rung costs its wait):
   calm     the crate lies 3 m from the camp's central MULE (made by `create` with s0 5 m west of it, godmode on); s0 then
            stands MULESTEAL_STANDOFF_M (90) from the camp centre, s1 behind him (150): outside every sight rule, so only
            the baggage radar and the camp's own sensors can send a MULE to it. Wait MULESTEAL_CALM_S (240).
   alert    OPT-IN since mci3 (never made the near game's MULE take it in ten runs). `mule 9` puts every calm camp on alert, then wait MULESTEAL_ALERT_S (300): an alert camp searches, and a MULE
            that notices cargo goes for it.
   near     s0 (godmode on) goes to MULESTEAL_NEAR_M (35) from the centre for MULESTEAL_NEAR_S (180) so the camp fights him
            (no damage, no knock-down), the crate lying in the middle; then back at the standoff for 120 s.
   gather   the default, alone (after other rungs when listed): the game's own MULE take call (`wcargo gather UUID INDEX`, 0x2acc050, what the camp manager's update
            calls for a theft) by the standing camp MULE nearest the crate. It puts the record on that MULE's carrier as an AI pick-up
            does, so every later stage (theft report, custody, home, post, take-back) is proven on every run. Reported as rung
            `gather` and `left_by` `gather` (the AI rungs: `ai`); the AI's own theft is observed, not required.
            WHY (mf1-mf7, mci1-mci3): the near game's MULE took the crate within ~50 s in 4 of 10 runs and otherwise never in calm or
            alert (twice in the near rung); the far game's own copy of the same unclaimed MULE, whose porter never came near it, took
            its copy of the crate at 178-190 s in every run it was looked at (mci1, mci2; mf1, mf3, mf4 per their notes). The near
            game's porter is placed 5 m from that MULE to make the crate; what that changes in the MULE's plan is not read (the
            MULE's task is not readable), so the AI theft stays a chance and the ledger is proven by the take call.
   carried  OPT-IN (add it to MULESTEAL_RECIPES; the only way a porter's own load is robbed): s0 picks the crate up, godmode OFF,
            stands MULESTEAL_NEAR_M from the camp until the crate leaves his back or MULESTEAL_CARRIED_S (60) pass, godmode
            on at once after. RISK: the beaten porter died once (wc13); the crate is then lost cargo and the run fails.
 Option not taken: forcing the steal AI task natively (writing the HTN's baggage target or the actor's `+0xea4` bit 1/25 and
 `+0x120`, or `0x2acc050` and then a forced destination `mulegoal`/`mulegoto` to the post): it would show only what the lab
 already shows (a record on carrier 8) and the delivery move itself, bypassing the AI under test; risk: a flag set without the
 AI's plan leaves the MULE holding cargo it never delivers (p2a/p2b), or a forced goto skips the game's own post logic. The
 first live run reads which rung (if any) the real AI answers; `wcargo mule` printing `+0xea4` and the camp phase is the
 follow-up that would show the MULE's state while it waits.

Stages (two copies, case_ledger, share_world_cargo, group_enemies and group_enemy_authority on, server `cargo=on`, lab godmode):
 setup   ledger on, hello answered, the bodies shown, the posts and MULEs of the camp read in both games (observed:
         the posts' construction ids and slots, the MULE rows, `worldmules`: who runs each MULE).
         Hard: at least one MULE and the camp's posts listed in s0's game; the same (construction, slot) set in both.
 crate   s0 makes a Resins crate by the central MULE; the ledger has one ground case of it, s1 shows one copy.
 steal   the ladder. Hard: the record leaves the ground by the game's own AI and sits on carrier 8 with the same handle
         (observed: which rung, the seconds, the MULE, its place).
 onmule  Hard: the mod's MULE census names the record (row=mulecargo: handle on a MULE uuid), the server says `mule` held by
         that MULE's locator uuid, s0 has no second record, s1 no copy of it (within 40 s), both alive.
 deliver follows the record every MULESTEAL_TRAIL_S (15) for MULESTEAL_DELIVER_S (900) with a census of both games every
         third read. Observed: the MULE's place, phase, target and flags, its distance to the nearest post, `worldmules`, the
         CASES lines, and how it got there (`delivered_by`: native, the same handle on a post carrier; home, the game that runs the
         MULE took it home after the ledger's 4 minutes, its `taken home to` line).
         MULESTEAL_RETREAT_M (0): the porter first withdraws that far from the camp (a MULE that stole keeps fighting a porter in sight).
         Hard: the server says `post` (no holder, carrier `post-CONSTRUCTION-SLOT`) at a camp post; when native, that carrier is the
         post row's; s0 has one record at the post (in it, or the copy at it) and s1 shows its copy there (observed: whether the
         copy went into the post, `CASES into post` lines).
 back    s1 (the other player) takes its copy: from the post (`wcargo take INDEX`, the game's own remove and add) when it is in
         it, else picked up where it lies. Hard: s1 carries one more, the server says porter held by s1's account, s0's record goes.
 end     Hard: over the whole trail, s0 never had a second Resins record and s1 never a copy while the server said
         mule or shelf (45 s grace after each change of the server's place); at most one live ledger case and one record in both
         games together; both games alive, no fault record, no CASES refusal. Observed, never judged: every CASES, MULECARGO and WORLDMULE line.

Not known before the first run: whether any rung makes the real AI take a lone crate (the whole point), whether the ledger
reports `put mule` for a ground crate the MULE took while s0 stood 90 m away (the 150 m rule) or only after the move, how long
delivery takes (the wait is 15 minutes: the lab's 15 minute gather never delivered), whether s1 shows the case on the post,
whether `mule 9`'s alert makes the camp come for the porter (and so away from the crate), whether the camp's MULEs stay
the nearer Sam's after the alert, and whether a carried-recipe beating drops the case near the MULEs.
"""
from feature_smoke import entry
import json
import math
import os
import re
import sys
import time
import traceback

def item_from(env=os.environ):
    """The crate's item. A camp's radar counts only Locked items (order and lost cargo; the item's +0x3a is 0) and decoy cargo;
    Resins, the default, are neither (read live 2026-12-22), so an AI theft is only a fair question with MULESTEAL_ITEM."""
    return int(env.get('MULESTEAL_ITEM', '0x0782598d'), 0)


CRATE_ITEM = item_from()
Z = '143.63'
def pickup(count):
    """The pad that picks the crate up, done as soon as Sam carries COUNT of them (pad.h `until`)."""
    return ['tap C', 'wait 1500', 'tap C', 'wait 2500', 'tap E 200', 'wait 10000 until carried %d %d' % (CRATE_ITEM, count)]


LIVE_WHERE = ('ground', 'porter', 'vehicle', 'cart', 'shelf', 'lost', 'mule', 'post')   # every `where` but gone and delivered
RECIPES = ('calm', 'alert', 'near', 'gather', 'carried')
NATURAL = ('calm', 'near')   # MULESTEAL_RECIPES=natural
ROW = re.compile(r'(WCARGO row=\w+[^\n]*)')
REFUSAL = re.compile(r'^(?:\d+ \d+ [0-9a-fA-F]+ )?CASES [^\n]*(?:status [45]\d\d|not applied|refused|no record of|unavailable|could not be read)[^\n]*', re.M)
TEXT_LINES = r'^(?:\d+ \d+ [0-9a-fA-F]+ )?((?:CASES|MULECARGO|WORLDMULE|AUTHORITY world MULE|MULE test|BAGGAGE|MULEENGAGE|MULEPOST)[^\n]*)'
GRACE_S = 45          # the server's change of place reaches the other game within this


# ---- pure parts (tests/test_mulesteal_smoke.py runs this head game-free) ---------------------------------------------
def number(text):
    """An int from a log field: decimal or 0x hex; None when it is neither (`?`, `-`, missing)."""
    try:
        return int(str(text), 0)
    except (TypeError, ValueError):
        return None


def fields(line):
    """{key: value} of the `key=value` words of one log line (the first of a repeated key wins)."""
    out = {}
    for word in str(line).split():
        key, eq, value = word.partition('=')
        if eq and key:
            out.setdefault(key, value)
    return out


def wcargo_rows(text, kind=None):
    """The `WCARGO row=KIND ...` lines of a log text as field dicts (with `_kind`), in order; KIND filters."""
    out = []
    for m in ROW.finditer(text or ''):
        f = fields(m.group(1))
        if kind is None or f.get('row') == kind:
            f['_kind'] = f.get('row')
            f['_line'] = m.group(1)
            out.append(f)
    return out


def point(text):
    """'x,y,z' as floats, None when it is not three numbers."""
    try:
        v = [float(p) for p in str(text).split(',')]
    except ValueError:
        return None
    return v if len(v) == 3 and all(math.isfinite(p) for p in v) else None


def metres(a, b):
    return None if not a or not b else round(math.dist(a[:2], b[:2]), 1)


def place_of(rec):
    """Where a record is, from its location and carrier type: ground, porter, mule, post, cart, vehicle, other, gone."""
    if not rec:
        return 'gone'
    loc, carrier = rec.get('loc'), rec.get('carrier')
    if loc == 1:
        return 'ground'
    if loc == 2:
        return {1: 'porter', 2: 'cart', 3: 'vehicle', 4: 'vehicle', 8: 'mule', 9: 'post'}.get(carrier, 'other')
    return 'other'


def rec_of(text, index):
    """The newest `CARGO rec INDEX ...` line of a log text as {handle, loc, carrier, cid, hash, at, ...}; None when there is none
    (or the slot is not in use: its handle reads 0)."""
    line = None
    for m in re.finditer(r'^(?:\d+ \d+ [0-9a-fA-F]+ )?(CARGO rec %d [^\n]*)' % int(index), text or '', re.M):
        line = m.group(1)
    if not line:
        return None
    f = fields(line)
    handle = number(f.get('handle'))
    carrier = number(f.get('carrier'))
    out = dict(index=int(index), handle=handle, loc=number(f.get('loc')), carrier=None if carrier is None else carrier & 0xff,
               cid=number(f.get('holder84')), hash=number(f.get('hash')), at=point(f.get('at')), slot90=number(f.get('slot90')),
               cat=number(f.get('cat')), line=line[:300])
    return out if handle else None


def census_rec(f):
    """One census row (`row=rec`) as the same shape rec_of gives."""
    carrier = number(f.get('carrier'))
    return dict(index=number(f.get('i')), handle=number(f.get('handle')), loc=number(f.get('loc')), carrier=carrier,
                cid=number(f.get('cid')), hash=number(f.get('hash')), at=point(f.get('at')), cat=number(f.get('cat')))


def census_records(text, hash_=None):
    """The census rows (`row=rec`) of a log text as dicts, by item hash when given."""
    out = [census_rec(f) for f in wcargo_rows(text, 'rec')]
    return [r for r in out if r['handle'] and (hash_ is None or r['hash'] == hash_)]


def new_records(rows, base_handles):
    """The rows whose handle the baseline did not have."""
    return [r for r in rows if r['handle'] not in base_handles]


def norm_uuid(text):
    return re.sub(r'[^0-9a-f]', '', str(text or '').lower())


def mule_rows(text):
    """({uuid: {at, id, actor, e58}}, [carried-or-nearby cargo rows]) from `wcargo mule near R`."""
    mules, cargo = {}, []
    for f in wcargo_rows(text, 'mule'):
        mules[norm_uuid(f.get('uuid'))] = dict(uuid=norm_uuid(f.get('uuid')), at=point(f.get('at')), id=number(f.get('id')),
                                                actor=number(f.get('actor')), e58=number(f.get('e58')), phase=number(f.get('phase')),
                                                target=number(f.get('target')), life=number(f.get('life')), flags=number(f.get('flags')))
    for f in wcargo_rows(text, 'mulecargo'):
        cargo.append(dict(uuid=norm_uuid(f.get('uuid')), index=number(f.get('i')), cat=number(f.get('cat')),
                          carrier=number(f.get('carrier')), handle=number(f.get('handle')), hash=number(f.get('hash')),
                          nearby=f.get('nearby') == '1'))
    return mules, cargo


def carried_by(cargo, handle):
    """The uuid of the MULE the mod's census says carries that handle (carrier 8, not a nearby drop); '' when none."""
    for c in cargo:
        if c['handle'] == handle and not c['nearby'] and c['carrier'] == 8:
            return c['uuid']
    return ''


def post_rows(text):
    """`wcargo posts` rows: [{index, construction, slot, cid, handle, hash, family, at}]."""
    out = []
    for f in wcargo_rows(text, 'post'):
        out.append(dict(index=number(f.get('i')), construction=number(f.get('construction')), slot=number(f.get('slot')),
                        cid=number(f.get('cid')), handle=number(f.get('handle')), hash=number(f.get('hash')),
                        family=f.get('family'), at=point(f.get('at'))))
    return out


def post_ids(rows):
    """The set of (construction, slot) the post rows name; unread ones (`?`) count as None."""
    return sorted({(r['construction'], r['slot']) for r in rows}, key=lambda p: (p[0] is None, p[0] or 0, p[1] or 0))


def post_with(rows, handle):
    for r in rows:
        if r['handle'] == handle:
            return r
    return None


def nearest(points, at):
    """(distance, point) of the nearest of POINTS to AT (ground plane), (None, None) when none."""
    best = (None, None)
    for p in points:
        d = metres(p, at)
        if d is not None and (best[0] is None or d < best[0]):
            best = (d, p)
    return best


def standoff(camp, metres_, side=-1.0):
    """The place METRES west (side -1) or east of the camp centre, at its height."""
    return [camp[0] + side * metres_, camp[1], camp[2]]


def shelf_carrier(construction, slot):
    """What the server's `carrier` text of a case in a post is: post-CONSTRUCTION-SLOT (the mod's worldpost naming)."""
    return 'post-%s-%s' % (construction, slot)


def judge_trail(samples, grace=GRACE_S):
    """Violations of 'no duplicates at any time' over the trail samples ({t, server_where, s0_extra, s0_total, s1_copies}).
    s0_extra: Resins records in s0's game beyond its baseline and the stolen handle; s0_total, when read: all of them, the stolen handle
    included (a MULE's delivery taken home replaces the record on the MULE by a copy at the post: one record, another handle).
    s1_copies: Resins records beyond s1's baseline. s1 may show one copy while the server says ground or post (or the case is otherwise
    lying); none while it says mule or shelf, once GRACE seconds have passed since the server's place changed. Samples with None for a
    count were not read."""
    bad, changed, last = [], None, None
    for s in samples:
        where = s.get('server_where')
        if where != last:
            changed, last = s['t'], where
        if s.get('s0_total') is not None:
            if s['s0_total'] > 1 and not (changed is not None and s['t'] - changed < grace):
                bad.append(dict(t=s['t'], what='s0 has %s Resins records' % s['s0_total']))
        elif s.get('s0_extra') not in (None, 0):
            bad.append(dict(t=s['t'], what='s0 has %s extra Resins record(s)' % s['s0_extra']))
        copies = s.get('s1_copies')
        if copies is None:
            continue
        allowed = 1 if where in ('ground', 'lost', 'porter', 'cart', 'vehicle', 'post') else 0
        if where in ('mule', 'shelf') and changed is not None and s['t'] - changed < grace:
            allowed = max(allowed, 1)
        if where in ('ground', 'lost') and changed is not None and s['t'] - changed < grace:
            allowed = max(allowed, 1)
        if copies > allowed and where is not None:
            bad.append(dict(t=s['t'], what='s1 shows %d copy(ies) while the server says %s' % (copies, where)))
    return bad


def first_seen(samples, place):
    """Seconds of the first sample whose record place is PLACE, None when never."""
    for s in samples:
        if s.get('place') == place:
            return s['t']
    return None


def recipes_from(env):
    """MULESTEAL_RECIPES (comma list of calm, alert, near, gather, carried, or natural = calm,near) as a list. The default is gather
    alone; alert is in neither (in ten runs, mf1-mf7 and mci1-mci3, it never made the near game's MULE take the crate)."""
    raw = env.get('MULESTEAL_RECIPES', 'gather')
    out = [x for r in raw.split(',') if r.strip() for x in (NATURAL if r.strip() == 'natural' else (r.strip(),))]
    bad = [r for r in out if r not in RECIPES]
    if bad or not out:
        raise SystemExit('MULESTEAL_RECIPES: natural or a comma list of %s (got %r)' % (', '.join(RECIPES), raw))
    return list(dict.fromkeys(out))


def seconds(env, name, default):
    try:
        value = float(env.get(name, default))
    except ValueError:
        raise SystemExit('%s: seconds, a number' % name)
    if not 0 <= value <= 7200:
        raise SystemExit('%s: 0..7200 seconds' % name)
    return value


def settings(env=os.environ):
    camp = point(env.get('MULESTEAL_CAMP_AT', '1370,216,150'))
    if not camp:
        raise SystemExit('MULESTEAL_CAMP_AT: X,Y,Z')
    return dict(camp=camp, recipes=recipes_from(env), standoff=seconds(env, 'MULESTEAL_STANDOFF_M', 90), far=seconds(env, 'MULESTEAL_S1_M', 150),
                near=seconds(env, 'MULESTEAL_NEAR_M', 35), calm=seconds(env, 'MULESTEAL_CALM_S', 240), alert=seconds(env, 'MULESTEAL_ALERT_S', 300),
                near_s=seconds(env, 'MULESTEAL_NEAR_S', 180), carried_s=seconds(env, 'MULESTEAL_CARRIED_S', 60),
                deliver=seconds(env, 'MULESTEAL_DELIVER_S', 900), retreat=seconds(env, 'MULESTEAL_RETREAT_M', 0), trail=seconds(env, 'MULESTEAL_TRAIL_S', 15),
                anchor=seconds(env, 'MULESTEAL_ANCHOR_M', 120), launcher_keys=env.get('MULESTEAL_LAUNCHER_KEYS') == '1', gate=env.get('MULESTEAL_GATE') == '1')


S = settings()
entry('mulesteal', __doc__, __file__, lambda: dict(
    stages=['setup', 'crate', 'steal', 'onmule', 'deliver', 'back', 'end'], baseline='ep3-28h', policy_set='cargo=on',
    recipes=S['recipes'], camp_at=S['camp'], standoff_m=S['standoff'], deliver_s=S['deliver'],
    unverified='whether any rung makes the real MULE AI take a lone crate; delivery time; whether the ledger reports put mule for a ground '
               'crate taken while s0 stands 90 m away; whether the MULE delivers by itself or is taken home'))

from group_live import Live, until, in_world

live = Live('mulesteal', sys.argv[1], 48100)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log
OBS = report.setdefault('observations', {})   # facts recorded, never judged
base = dict(ids=set(), handles={0: set(), 1: set()}, carried={0: 0, 1: 0}, posts={0: [], 1: []})
state = dict(account='', index=None, handle=None, case_id='', camp=S['camp'], anchor=None, mule='', post=None, t0=0.0,
             samples=[], rung='')


def configure(c, slot):
    c.update(case_ledger=True, share_world_cargo=True, group_enemies=True, group_enemy_authority=True, lab_godmode=True)
    if S['launcher_keys']:   # what the launcher writes with group_enemy_authority
        c.update(group_enemy_restrain=True, group_enemy_perceive_apply=True, group_enemy_perceive_pick_apply=True)
    if S['gate']:
        c.update(group_baggage_gate_apply=True)


def lines(slot, pattern, start=0):
    return re.findall(pattern, log(slot)[start:], re.M)


def ask(slot, words, end, secs=40):
    """One lab line to a game (`puppet.cargo WORDS`), then its new log text once a line matching END shows (or after SECS):
    (text, answered)."""
    mark = len(log(slot))
    ds(slot, 'cmd', 'puppet.cargo', *[str(w) for w in words])
    got = until(lambda: re.search(end, log(slot)[mark:], re.M), secs, .5)
    return log(slot)[mark:], bool(got)


MULE_END = r'WCARGO (?:row=end mules=|refused)'
POST_END = r'WCARGO (?:row=end posts=|refused)'
CENSUS_END = r'WCARGO (?:row=end mode=|refused)'


def census(slot, secs=60):
    text, ok = ask(slot, ['wcargo', 'census', 'used'], CENSUS_END, secs)
    return census_records(text) if ok else None


def mules(slot, radius=400):
    text, ok = ask(slot, ['wcargo', 'mule', 'near', radius], MULE_END, 30)
    return mule_rows(text) if ok else (None, None)


def posts(slot):
    text, ok = ask(slot, ['wcargo', 'posts'], POST_END, 30)
    return post_rows(text) if ok else None


def rec(slot, index, secs=10):
    mark = len(log(slot)); ds(slot, 'cmd', 'puppet.cargo', 'rec', str(index))
    until(lambda: re.search(r'^(?:\d+ \d+ [0-9a-fA-F]+ )?CARGO rec %d [^\n]*' % int(index), log(slot)[mark:], re.M), secs, .5)
    return rec_of(log(slot)[mark:], index)


def worldmules(slot):
    """`worldmules` of one game: the WORLDMULE rows as text lines (recorded, not parsed: the format is the mod's)."""
    mark = len(log(slot)); ds(slot, 'cmd', 'puppet.cargo', 'worldmules')
    time.sleep(3)
    return [l.strip()[:220] for l in re.findall(r'^(?:\d+ \d+ [0-9a-fA-F]+ )?(WORLDMULE[^\n]*)', log(slot)[mark:], re.M)][:30]


def area():
    m = re.search(r'^MAP area (\d+)', log(0), re.M)
    return int(m[1]) if m else int(os.environ.get('MULESTEAL_AREA', '200'))


def server_cases(slot):
    """The server's cases of the crate's item the baseline did not have (every `where`), as one slot sees them (the wire's axes:
    y up, north z); None when the feed could not be read."""
    c = state['camp']
    try:
        feed = live.http('GET', '/coop/cases?area=%d&r=3000&x=%g&z=%g' % (area(), c[0], c[1]), token=live.tokens[slot], header='X-Coop-Token')
    except Exception as error:
        report['feed_error_s%d' % slot] = str(error)[-160:]
        return None
    return [x for x in feed.get('cases', []) if x.get('hash') == CRATE_ITEM and x.get('id') not in base['ids']]


def case_of(slot=1):
    got = [x for x in (server_cases(slot) or []) if x.get('id') == state['case_id']] if state['case_id'] else (server_cases(slot) or [])
    return got[0] if len(got) == 1 else None


def server_view(cases):
    return [{k: x.get(k) for k in ('id', 'where', 'holder', 'owner', 'carrier', 'x', 'y', 'z', 'area', 'lease', 'mission')} for x in cases or []]


def carried(slot):
    try:
        return {int(k): v for k, v in runtime.reader(slot, 'groupstate.py', 'carry').items()}.get(CRATE_ITEM, 0)
    except Exception:
        return None


def vitals(slot):
    try:
        return runtime.reader(slot, 'groupstate.py', 'vitals')
    except Exception:
        return {}


def status(slot):
    r = runtime.run(slot)
    return runtime.reader(slot, 'group_play_read.py', 'status', f"{r['created']:x}")['status'].get('group_cases', {})


def place(slot, p, heading=0):
    ds(slot, 'cmd', 'puppet.ride', 'place', '%.2f' % p[0], '%.2f' % p[1], '%.2f' % p[2], '%g' % heading)


def goto(slot, p, tries=3):
    """The kit's ground-snapping move (`puppet.ride goto`): true when the mod said done."""
    for _ in range(tries):
        mark = len(log(slot))
        ds(slot, 'cmd', 'puppet.ride', 'goto', '%.1f' % p[0], '%.1f' % p[1], '%.1f' % p[2])
        got = until(lambda: re.search(r'RIDE goto (done|refused|unavailable)', log(slot)[mark:]), 45, .5)
        if got and got.group(1) == 'done':
            return True
        ds(slot, 'pad', 'tap C 150')
        time.sleep(5)
    return False


def godmode(slot, on):
    ds(slot, 'cmd', 'puppet.cargo', 'godmode', 'on' if on else 'off')


def camp_ready(slot):
    """The camp as SLOT's game lists it once it has streamed in: ({uuid: mule}, cargo rows, post rows, [the MULEs, nearest first]) when a
    MULE is within MULESTEAL_ANCHOR_M of the centre and the posts are listed, the same number of each in two reads running. None yet."""
    ms, cargo = mules(slot)
    rows = posts(slot) if ms else None
    near = sorted((m for m in (ms or {}).values() if m['at']), key=lambda m: metres(m['at'], state['camp']))
    size = (len(ms or {}), len(rows or []))
    steady, state['camp_size'] = state.get('camp_size') == size, size
    OBS['camp_seen'] = dict(mules=size[0], posts=size[1], nearest_m=metres(near[0]['at'], state['camp']) if near else None)
    return (ms, cargo, rows, near) if steady and rows and near and metres(near[0]['at'], state['camp']) <= S['anchor'] else None


def elapsed():
    return round(time.monotonic() - state['t0'])


def sample(deep=False):
    """One read of the stolen record and the ledger (a census of both games when DEEP): appended to the trail and returned."""
    r = rec(0, state['index']) if state['index'] is not None else None
    if r and r['handle'] != state['handle']:
        r = None   # the slot now holds another record: the stolen one is gone
    s = dict(t=elapsed(), place=place_of(r), loc=r and r['loc'], carrier=r and r['carrier'], cid=r and r['cid'], at=r and r['at'])
    c = case_of(1)
    s['server_where'] = c.get('where') if c else None
    s['server_holder'] = c.get('holder') if c else None
    s['server_carrier'] = c.get('carrier') if c else None
    if deep:
        a, b = census(0), census(1)
        s['s0_extra'] = None if a is None else len([x for x in new_records(a, base['handles'][0]) if x['hash'] == CRATE_ITEM and x['handle'] != state['handle']])
        s['s0_total'] = None if a is None else len([x for x in new_records(a, base['handles'][0]) if x['hash'] == CRATE_ITEM])
        s['s1_copies'] = None if b is None else len([x for x in new_records(b, base['handles'][1]) if x['hash'] == CRATE_ITEM])
    state['samples'].append(s)
    return s


def trail_view():
    """The trail without bulk: every sample, at most 240."""
    keep = state['samples']
    return keep if len(keep) <= 240 else keep[:60] + keep[-180:]


# -- stages ----------------------------------------------------------------------------------------------------------
def stage_setup():
    check('ledger_on', bool(until(lambda: all('CASES on:' in log(s) for s in (0, 1)), 90)))
    check('hello_answered', bool(until(lambda: all('CASES hello answered: status 200' in log(s) for s in (0, 1)), 60)))
    check('both_see_each_other', bool(until(lambda: all(re.search(r'OTHERS near 1 connected 1 bodies made 1 shown 1', log(s)) for s in (0, 1)), 60)))
    for s in (0, 1):
        godmode(s, True)
    time.sleep(2)
    camp = state['camp']
    live.require('s0_at_standoff', goto(0, standoff(camp, S['standoff'])))
    live.require('s1_far_behind', goto(1, standoff(camp, S['far'])))
    live.ready('s0_ready_at_standoff', 0)
    live.ready('s1_ready_far_behind', 1)
    began = time.monotonic()
    camp_now = until(lambda: camp_ready(0), 120, 2)   # streamed in, and a MULE on its rounds near enough (the anchor)
    OBS['camp_ready_s'] = round(time.monotonic() - began, 1)
    live.require('camp_ready_s0', bool(camp_now))
    ms, cargo, posts0, near = camp_now
    base['ids'] = {x['id'] for x in (server_cases(0) or [])}
    for s in (0, 1):
        now = census(s) or []
        base['handles'][s] = {x['handle'] for x in now if x['hash'] == CRATE_ITEM}
        base['carried'][s] = carried(s) or 0
    report['baseline'] = dict(ids=sorted(base['ids']), handles={'s%d' % s: sorted(hex(h) for h in base['handles'][s]) for s in (0, 1)}, carried=base['carried'])
    OBS['mules_s0'] = [dict(uuid=m['uuid'], at=m['at'], id=m['id'], from_camp=metres(m['at'], camp)) for m in ms.values()][:40]
    OBS['mule_cargo_rows_s0'] = [c for c in cargo][:40]
    state['anchor'] = near[0]
    OBS['anchor_mule'] = dict(uuid=near[0]['uuid'], at=near[0]['at'], from_camp=metres(near[0]['at'], camp))
    rows = {0: posts0, 1: posts(1)}
    for s in (0, 1):
        base['posts'][s] = rows[s] or []
        OBS['posts_s%d' % s] = [dict(construction=p['construction'], slot=p['slot'], family=p['family'], handle=p['handle'], at=p['at']) for p in (rows[s] or [])][:60]
    camp_posts = [p for p in rows[0] if p['at'] and (metres(p['at'], camp) or 1e9) <= 150]
    OBS['camp_post_ids_s0'] = post_ids(camp_posts)
    check('camp_posts_found_s0', bool(camp_posts))
    if rows[1]:
        check('post_ids_agree_both', set(post_ids(rows[0])) == set(post_ids(rows[1])))
    else:
        # From the far standoff (about 215 m) s1's game holds no post contents yet (mcs1, mcs2, mf1, mf2); the naming is checked once
        # its copy is in the post (s1_names_the_servers_post).
        live.skip('post_ids_agree_both', 's1 lists no post records from its standoff')
    OBS['worldmules_s0'] = worldmules(0)
    OBS['worldmules_s1'] = worldmules(1)
    OBS['standoff_m'] = dict(s0=metres(standoff(camp, S['standoff']), near[0]['at']), s1=metres(standoff(camp, S['far']), near[0]['at']))


def stage_crate():
    camp, anchor = state['camp'], state['anchor']
    mule = anchor['at']
    here = [mule[0] - 5.0, mule[1], mule[2] + 0.3]   # 5 m west of the central MULE, facing west (heading 180): the crate lands 2 m behind
    place(0, here, 180)
    live.ready('s0_ready_at_the_mule', 0, at=here)
    mark = len(log(0))
    ds(0, 'cmd', 'puppet.cargo', 'create', str(CRATE_ITEM))
    live.require('crate_made_s0', until(lambda: 'CARGO create id=' in log(0)[mark:], 20))
    new = []
    def landed():
        new[:] = [x for x in new_records(census(0) or [], base['handles'][0]) if x['hash'] == CRATE_ITEM]
        return len(new) == 1 and new[0]['loc'] == 1
    until(landed, 20, 1)
    live.require('one_new_record_s0', len(new) == 1)
    state['index'], state['handle'] = new[0]['index'], new[0]['handle']
    report['crate'] = dict(index=state['index'], handle=hex(state['handle']), at=new[0]['at'], loc=new[0]['loc'], from_mule_m=metres(new[0]['at'], mule))
    check('crate_on_the_ground', new[0]['loc'] == 1)
    cases = until(lambda: server_cases(0) or None, 30, 2) or []
    live.require('server_has_one_new_case', len(cases) == 1)
    state['case_id'] = cases[0]['id']
    report['case_id'] = state['case_id']
    check('server_says_ground', cases[0].get('where') == 'ground')
    mine = []
    def s1_copy():
        b = census(1) or []
        mine[:] = [x for x in new_records(b, base['handles'][1]) if x['hash'] == CRATE_ITEM]
        return len(mine) >= 1
    until(s1_copy, 40, 4)
    check('s1_one_copy_on_the_ground', len(mine) == 1 and mine[0]['loc'] == 1)
    OBS['s1_copy'] = mine[:2]
    state['account'] = status(0).get('account', '')
    report['account_s0'] = state['account']
    state['t0'] = time.monotonic()
    state['mark'] = (len(log(0)), len(log(1)))
    # Out of the camp again before any rung: the crate was made 5 m from the MULE, and while a porter is within 40 m of the MULE that has
    # the case it is never taken home (caseledger.h homeClear). With `gather` first and s0 left there, it fought him: delivery came after
    # 354-479 s instead of 240, and once not in 900 s.
    live.require('s0_back_at_standoff', goto(0, standoff(camp, S['standoff'])))


def porter_to_mule(rows, uuid):
    """How far a game's porter is from the MULE, from that game's `worldmules` rows (`porter_m`); None when the MULE is not listed."""
    for row in rows or []:
        m = re.search(r'porter_m (\d+)', row)
        if uuid and uuid in row and m:
            return int(m[1])
    return None


def go_standoff():
    goto(0, standoff(state['camp'], S['standoff']))


def watch(secs, label):
    """Poll the record until it leaves the ground (true), or SECS pass (false). One census of both games every 4th read."""
    n = [0]
    def left():
        n[0] += 1
        s = sample(deep=n[0] % 4 == 0)
        return s['place'] not in ('ground',)
    return bool(until(left, secs, S['trail']))


def rung_calm():
    go_standoff()
    return watch(S['calm'], 'calm')


def rung_alert():
    go_standoff()
    text, _ = ask(0, ['mule', '9'], r'MULE test: [^\n]*', 15)
    OBS['alert_line'] = (re.findall(r'MULE test: [^\n]*', text) or [''])[-1][:200]
    return watch(S['alert'], 'alert')


def rung_near():
    goto(0, standoff(state['camp'], S['near']))
    OBS['near_worldmules_s0'] = worldmules(0)
    stolen = watch(S['near_s'], 'near')
    go_standoff()
    return stolen or watch(120, 'near_back')


def rung_gather():
    """The last rung: the game's own MULE take call (`wcargo gather UUID INDEX`: 0x2acc050, the call the camp manager's update makes for
    a theft), by the standing camp MULE nearest the crate. The record goes onto that MULE's carrier exactly as an AI pick-up puts it, so
    every later stage (the theft report, custody, the home, the post, the take-back) is proven on every run, also when the AI took nothing
    (mci1, mf7). Reported as rung `gather` and `left_by` `gather`, never as the AI's theft."""
    s = sample()
    if s['place'] != 'ground':
        return True
    at = s['at'] or state['anchor']['at']
    ms, _ = mules(0)
    standing = sorted((m for m in (ms or {}).values() if m['at'] and m.get('life') != 0), key=lambda m: metres(m['at'], at) or 1e9)
    tries = OBS.setdefault('gather', [])
    for m in standing[:3]:
        text, _ = ask(0, ['wcargo', 'gather', m['uuid'], state['index']], r'WCARGO row=gather [^\n]*(?:result=|refused)', 20)
        rows = [f['_line'][:300] for f in wcargo_rows(text, 'gather')]
        tries.append(dict(uuid=m['uuid'], from_crate_m=metres(m['at'], at), rows=rows[-2:]))
        if any('result=on the MULE' in r for r in rows):
            break
    return watch(30, 'gather')


def rung_carried():
    """OPT-IN. s0 takes the crate, godmode off, stands near the camp until it leaves his back, godmode on at once."""
    sample()
    if state['samples'][-1]['place'] != 'ground':
        return state['samples'][-1]['place'] != 'ground'
    at = state['samples'][-1]['at'] or [state['camp'][0], state['camp'][1], state['camp'][2]]
    got = False
    for _ in range(3):
        place(0, [at[0] - 0.9, at[1], at[2]], 0)
        OBS['carried_pickup'] = said = live.pad_done(0, ['wait 10000 until near %.2f %.2f 0.7' % (at[0] - 0.9, at[1]), 'wait 10000 until still 500'] + pickup(base['carried'][0] + 1), timeout=50)
        if said.startswith('PAD script finished'):
            got = True
            break
    OBS['carried_picked_up'] = got
    if not got:
        return False
    try:
        godmode(0, False)
        goto(0, standoff(state['camp'], S['near']))
        t0 = time.monotonic()
        while time.monotonic() - t0 < S['carried_s']:
            s = sample()
            OBS.setdefault('carried_vitals', []).append(dict(t=s['t'], place=s['place'], dead=vitals(0).get('dead')))
            if s['place'] not in ('porter',) or vitals(0).get('dead'):
                break
            time.sleep(2)
    finally:
        godmode(0, True)
        go_standoff()
    if state['samples'][-1]['place'] == 'ground':   # it fell near the camp: the MULEs may still take it
        return watch(S['near_s'], 'carried_after')
    return state['samples'][-1]['place'] in ('mule', 'post')


RUNGS = dict(calm=rung_calm, alert=rung_alert, near=rung_near, gather=rung_gather, carried=rung_carried)


def stage_steal():
    stolen = False
    for name in S['recipes']:
        state['rung'] = name
        began = elapsed()
        stolen = RUNGS[name]()
        OBS.setdefault('rungs', []).append(dict(rung=name, seconds=elapsed() - began, stolen=bool(stolen), last_place=state['samples'][-1]['place'] if state['samples'] else None))
        if stolen:
            break
    report['rung'] = state['rung'] if stolen else None
    last = state['samples'][-1] if state['samples'] else {}
    OBS['steal'] = dict(rung=state['rung'], at_s=elapsed(), place=last.get('place'), record=last)
    # Who moved it: the game's AI (calm, alert, near, carried) or the game's own take call (gather, the last rung).
    report['left_by'] = ('gather' if state['rung'] == 'gather' else 'ai') if stolen else None
    OBS['ai_took_it'] = bool(stolen) and state['rung'] != 'gather'
    if 'gather' not in S['recipes']:   # the AI was asked, nothing forced: one draw of a chance, never the co-op layer's failure
        report['natural'] = dict(acted=bool(stolen), seconds=OBS['rungs'] and sum(r['seconds'] for r in OBS['rungs']), rung=report['rung'])
        if not stolen:
            report['outcome'] = 'ai_did_not_act'
    live.require('record_left_the_ground_by_a_mule', stolen and last.get('place') in ('mule', 'post', 'vehicle'))
    check('record_on_a_mule_carrier_same_handle', last.get('place') in ('mule', 'post', 'vehicle') and last.get('loc') == 2)


def stage_onmule():
    first = first_seen(state['samples'], 'mule')
    OBS['seconds_to_mule'] = first
    ms, cargo = mules(0)
    holder = carried_by(cargo or [], state['handle'])
    state['mule'] = holder
    mule = (ms or {}).get(holder) if holder else None
    OBS['mule_s0'] = dict(uuid=holder, at=mule and mule['at'], id=mule and mule['id'], e58=mule and mule['e58'])
    if first is None:
        OBS['onmule_note'] = 'the record was seen on a post at its first read after the ground: it was on the MULE between two reads'
    on_now = state['samples'][-1]['place'] == 'mule'
    if on_now:
        r = rec(0, state['index'])
        OBS['record_on_mule'] = r and dict(handle=r['handle'], carrier=r['carrier'], cid=r['cid'], loc=r['loc'], line=r['line'])
        on_truck = bool(r and r['carrier'] == 3)   # the MULEs loaded it onto their truck (still the MULE's case)
        OBS['on_the_mules_truck'] = on_truck
        if on_truck:
            live.skip('census_names_the_mule', 'on the MULEs\' truck, not on a MULE')
            live.skip('carrier_id_is_the_mules_id', 'on the MULEs\' truck, not on a MULE')
        else:
            check('census_names_the_mule', bool(holder))
            check('carrier_id_is_the_mules_id', bool(r and mule and mule['id'] is not None and r['cid'] == mule['id']))   # may be reassigned: see the design note
        got = until(lambda: (case_of(1) or {}).get('where') == 'mule', 45, 3)
        c = case_of(1)
        OBS['server_on_mule'] = server_view([c] if c else [])
        check('server_says_mule', bool(got))
        # The MULE that runs in the game that reported the theft (either game: an unclaimed MULE runs in each) is one of the camp's.
        check('server_holder_is_a_camp_mule', bool(c) and norm_uuid(c.get('holder')) in (ms or {}))
        OBS['server_holder_is_s0s_mule'] = bool(c) and bool(holder) and norm_uuid(c.get('holder')) == holder
    else:
        OBS['onmule_note'] = 'already past the MULE at the first read: the on-MULE checks are skipped, the trail below holds what was seen'
        live.skip('server_says_mule', 'the record was not on the MULE at the first read after the ground')
    time.sleep(8)
    b = census(1) or []
    copies = [x for x in new_records(b, base['handles'][1]) if x['hash'] == CRATE_ITEM]
    OBS['s1_copies_after_steal'] = copies[:3]
    check('s1_no_copy_while_mule_holds_it', bool(until(lambda: len([x for x in new_records(census(1) or [], base['handles'][1]) if x['hash'] == CRATE_ITEM]) == 0, 40, 4)) or not on_now)
    a = census(0) or []
    extra = [x for x in new_records(a, base['handles'][0]) if x['hash'] == CRATE_ITEM and x['handle'] != state['handle']]
    check('s0_has_no_second_record', not extra)
    OBS['worldmules_s0_on_mule'] = worldmules(0)
    OBS['worldmules_s1_on_mule'] = worldmules(1)
    OBS['porter_to_mule_m'] = porter_to_mule(OBS['worldmules_s0_on_mule'], state['mule'])
    check('alive_after_steal', live.alive())


def copies_near(slot, at, radius=40):
    """The Resins records of one game beyond its baseline within RADIUS metres of AT (all three axes); None when unread."""
    rows = census(slot)
    if rows is None:
        return None
    return [x for x in new_records(rows, base['handles'][slot]) if x['hash'] == CRATE_ITEM and x['at'] and at and math.dist(x['at'], at) <= radius]


def stage_deliver():
    camp = state['camp']
    # MULESTEAL_RETREAT_M (0 = stay at the standoff): a MULE that has stolen keeps fighting a porter in sight and never heads for its
    # post (run 2), so the porter withdraws that far from the camp first and the record is followed from there.
    if S['retreat']:
        OBS['retreat_m'] = S['retreat']; OBS['retreated'] = bool(goto(0, standoff(camp, S['retreat'])))
    t_end = time.monotonic() + S['deliver']
    reached = False
    n = 0
    trail = OBS.setdefault('trail', [])
    while time.monotonic() < t_end:
        n += 1
        s = sample(deep=n % 3 == 0)
        ms, cargo = mules(0)
        holder = carried_by(cargo or [], state['handle']) or state['mule']
        mule = (ms or {}).get(holder) if holder else None
        post_rows_now = posts(0) or []
        d, p = nearest([r['at'] for r in post_rows_now if r['at'] and (metres(r['at'], camp) or 1e9) <= 150], mule['at'] if mule else s.get('at'))
        trail.append(dict(t=s['t'], place=s['place'], server=s.get('server_where'), mule_at=mule and mule['at'], to_post_m=d,
                          phase=mule and mule.get('phase'), target=mule and mule.get('target'), flags=mule and mule.get('flags')))
        # In the post: the game's own MULE put the record there (the same handle on a post carrier), or the MULE kept it too long and
        # the game that runs it took it home (caseledger.h home: the server says post, the record on the MULE goes, a copy is made at the post).
        if s['place'] == 'post' or s.get('server_where') == 'post':
            reached = True
            break
        if s['place'] == 'porter' or s.get('server_where') in ('porter', 'gone', 'lost', 'delivered'):
            break
        time.sleep(max(0.0, S['trail'] - 3))
    OBS['trail'] = trail[-120:]
    if not reached:   # a porter within 40 m keeps the case on the MULE: said, so the reader need not guess
        OBS['worldmules_s0_at_timeout'] = worldmules(0)
        OBS['porter_to_mule_at_timeout_m'] = porter_to_mule(OBS['worldmules_s0_at_timeout'], state['mule'])
    OBS['seconds_to_post'] = first_seen(state['samples'], 'post')
    OBS['places_seen'] = sorted({s['place'] for s in state['samples']})
    # Only this smoke's case: another stolen case (a world item a MULE also carried) may go home in the same minutes (mcs2: c3 went
    # home while c1 sat on the MULEs' truck, and the report said `home`).
    homed = [l.strip()[:240] for sl in (0, 1) for l in lines(sl, r'^(?:\d+ \d+ [0-9a-fA-F]+ )?(CASES [^\n]*taken home to[^\n]*)', state['mark'][sl])
             if 'case %s:' % state['case_id'] in l]
    native = any(x['place'] == 'post' for x in state['samples'])
    # native-other: the server says post with no home line: the MULE as it runs in the other game delivered it (its ledger reported it)
    # A home moves the same record into the post (mf6: on the MULEs' truck 8 minutes, then home): its line decides.
    OBS['delivered_by'] = None if not reached else 'home' if homed else 'native' if native else 'native-other'
    OBS['home_lines'] = homed[:4]
    report['delivered_by'] = OBS['delivered_by']
    live.require('case_reaches_a_post', reached)
    got = until(lambda: (case_of(1) or {}).get('where') == 'post', 60, 3)
    c = case_of(1)
    OBS['server_on_post'] = server_view([c] if c else [])
    check('server_says_post', bool(got))
    check('server_post_has_no_holder', bool(c) and not c.get('holder'))
    check('server_carrier_names_a_post', bool(c) and bool(re.fullmatch(r'post-\d+-\d+', str(c.get('carrier') or ''))))
    at = [c['x'], c['z'], c['y']] if c and all(isinstance(c.get(k), (int, float)) for k in 'xyz') else None   # the wire is y up: game axes
    state['post_at'] = at
    check('post_is_a_camp_post', bool(at) and math.dist(at, camp) <= 200)
    if native:
        row = post_with(posts(0) or [], state['handle'])
        OBS['post_row'] = row
        check('native_post_row_is_the_servers', bool(row) and bool(c) and c.get('carrier') == shelf_carrier(row['construction'], row['slot']))
    else:
        live.skip('native_post_row_is_the_servers', 'taken home: the record on the MULE went and a copy was made at the post')
    # Every game near the post shows it there: s0 one record (in the post, or the copy at it), s1 its copy at it.
    s0 = []; s1 = []
    until(lambda: s0.__setitem__(slice(None), copies_near(0, at) or []) or len(s0) == 1, 60, 5)
    until(lambda: s1.__setitem__(slice(None), copies_near(1, at) or []) or len(s1) == 1, 60, 5)
    OBS['s0_at_post'] = s0[:3]; OBS['s1_at_post'] = s1[:3]
    check('s0_one_record_at_the_post', len(s0) == 1)
    check('s1_shows_the_case_at_the_post', len(s1) == 1)
    state['s1_copy'] = s1[0] if s1 else None
    s1rows = [p for p in (posts(1) or []) if p['hash'] == CRATE_ITEM]
    OBS['s1_post_rows_of_resins'] = [dict(construction=p['construction'], slot=p['slot'], handle=p['handle'], family=p['family']) for p in s1rows]
    # s1's own census names the post (construction, slot) as the server does: the two games name posts alike. Only when its copy
    # is in the post: the game may not take the copy in (mf6: the post's add answered false), and it then lies at the post.
    if s1 and s1[0].get('carrier') == 9:
        check('s1_names_the_servers_post', bool(c) and any(shelf_carrier(p['construction'], p['slot']) == c.get('carrier') for p in s1rows))
    else:
        live.skip('s1_names_the_servers_post', "s1's copy lies at the post, not in it")


def stage_back():
    """s1 (another player) takes it at the post: it is his, for everyone; s0's record of it goes."""
    copy = state.get('s1_copy')
    live.require('s1_has_a_copy_at_the_post', bool(copy and copy.get('at')))
    at = copy['at']
    account1 = status(1).get('account', '')
    OBS['s1_account_known'] = bool(account1)
    got = False
    OBS['s1_copy_in_the_post'] = in_post = copy.get('loc') == 2 and copy.get('carrier') == 9
    if in_post:   # its copy went into the post: the post's take (the game's own remove and add, as its menu does)
        goto(1, standoff(at, 3)); time.sleep(3)
        text, _ = ask(1, ['wcargo', 'take', copy['index']], r'WCARGO row=take i=%d [^\n]*(?:result=|refused)' % copy['index'], 30)
        OBS['s1_take_lines'] = [x[:400] for x in re.findall(r'WCARGO row=take i=%d [^\n]*' % copy['index'], text)][-3:]
        got = bool(until(lambda: (carried(1) or 0) > base['carried'][1], 15, 2))
    else:         # it lies at the post: picked up
        for _ in range(3):
            goto(1, [at[0] - 3.0, at[1], at[2]]); place(1, [at[0] - 0.9, at[1], at[2]], 0)
            OBS['s1_pickup'] = said = live.pad_done(1, ['wait 10000 until near %.2f %.2f 0.7' % (at[0] - 0.9, at[1]), 'wait 10000 until still 500'] + pickup(base['carried'][1] + 1), timeout=50)
            if said.startswith('PAD script finished'):
                got = True
                break
    check('s1_takes_it', got)
    got = until(lambda: (case_of(1) or {}).get('where') == 'porter', 60, 3)
    c = case_of(1)
    OBS['server_after_take'] = server_view([c] if c else [])
    check('server_says_porter', bool(got))
    check('server_holder_is_s1', bool(c) and bool(account1) and c.get('holder') == account1)
    s0 = [0]
    until(lambda: s0.__setitem__(0, len([x for x in new_records(census(0) or [], base['handles'][0]) if x['hash'] == CRATE_ITEM])) or s0[0] == 0, 60, 5)
    check('s0_record_goes', s0[0] == 0)
    check('s1_carries_one_more', (carried(1) or 0) == base['carried'][1] + 1)


def stage_end():
    bad = judge_trail(state['samples'])
    report['trail_violations'] = bad[:12]
    check('no_duplicate_over_the_trail', not bad)
    live_now = [x for x in server_view(server_cases(1)) if x.get('where') in LIVE_WHERE]
    report['server_final'] = live_now
    check('ledger_at_most_one_live_case', len(live_now) <= 1)
    a, b = census(0) or [], census(1) or []
    all0 = [x for x in new_records(a, base['handles'][0]) if x['hash'] == CRATE_ITEM]
    copies1 = [x for x in new_records(b, base['handles'][1]) if x['hash'] == CRATE_ITEM]
    check('one_record_in_all_at_the_end', len(all0) + len(copies1) == 1)
    report['trail'] = trail_view()
    mark = state.get('mark') or (0, 0)
    report['lines'] = {'s%d' % s: [l.strip()[:260] for l in lines(s, TEXT_LINES, mark[s])][-60:] for s in (0, 1)}
    refusals = {'s%d' % s: [l.strip()[:200] for l in REFUSAL.findall(log(s)[mark[s]:])][:8] for s in (0, 1)}
    report['refusals'] = refusals
    check('no_cases_refusals', not any(refusals.values()))
    report['status_end'] = {'s%d' % s: status(s) for s in (0, 1)}
    check('alive', live.alive())
    launches = runtime.started or [(s, runtime.active[s]) for s in live.slots]
    check('no_crash_records', all(runtime.no_faults(s, launches) for s in live.slots))


try:
    live.setup(configure, ('--policy-set', 'cargo=on'))
    live.run_stages([('setup', stage_setup), ('crate', stage_crate), ('steal', stage_steal), ('onmule', stage_onmule),
                     ('deliver', stage_deliver), ('back', stage_back), ('end', stage_end)], setup=('setup', 'crate'))
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
    try:
        report['trail'] = trail_view()
        report['lines'] = {'s%d' % s: [l.strip()[:260] for l in lines(s, TEXT_LINES, (state.get('mark') or (0, 0))[s])][-60:] for s in (0, 1)}
    except Exception:
        pass
finally:
    try:
        godmode(0, True)
    except Exception:
        pass
    runtime.cleanup(mods, originals, check)
    live.finish()
