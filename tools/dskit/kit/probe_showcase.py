#!/usr/bin/env python3
"""A picture of a crowd of Sams around every boss and enemy kind the mod can place (30 Sams in a
ring, facing inwards, around titans, a whale, the BT bosses, Higgs, Cliff, soldiers of four wars, MULEs, BTs, machines).
Usage: probe_showcase.py TAG [--steps a,b] [--dry] | --list   (`dskit probe showcase TAG`; one copy, s0, ep3-28h).

Every kind is placed through the mod's spawn registry (mod spawnreg.h, spawnkinds.h; docs/reference/features/
spawn-registry.md): `puppet.cargo spawn KIND N X Y Z BEHAVIOUR spread S`, read back with `spawned` (per group
`SPAWNREG KEY KIND xN STATE [k/N alive] at X Y Z (BEHAVIOUR, spread S) owner lab[: why]`), all given back with
`despawn all`. (The story-replay keep route, showcase_keep.py, is no longer used here.)

SHOWCASE_LINEUP (SHOWCASE_BOSSES is the same): the groups, "KIND:N[:behaviour][:spread],..." in spawn order. Default
  titan:3:hold, whale:1:hold, octopus:1:hold?, quad:1:hold?, higgs:1, cliff:1, soldier:3, soldier_ww2:3, soldier_vn:2,
  soldier_afg:2, mule:4, demens:3, gazer:8, jellyfish:5, tank:1, launcher:1, plane_ww1:1, plane_ww2:1.
  A kind must be in the mod's kinds table (spawnkinds.h; the deployed checkout's is read at the start, the built-in
  KINDS below otherwise) and not refused there; N is 1..its ceiling; the behaviour one it takes (hold only titan and
  whale: a held whale stays within 80 m of its point; everything else roams around its point). No behaviour given:
  hold where the kind takes it, else roam. `hold?` asks hold where the mod's table takes it, else roam (octopus and
  quad by default: their hold is coming in the mod; a refusal of it falls back to roam). A big body (bosses, machines, Higgs, Cliff) asked N times is N placements of
  one, each with its own place (unless a spread is given: then one group on that ring). A crowd kind (soldiers, MULEs,
  Demens, gazers, jellyfish) is one group at SHOWCASE_GROUP_SPREAD / SHOWCASE_BT_SPREAD (6 m).
SHOWCASE_FOOTPRINT "KIND:m,..." (KIND may be a pattern, plane_*): the layout's spacing per kind (BODY below: whale 35,
  titan 22, octopus 25, quad 18, plane_* 15, tank 10, launcher and guns 8, higgs and cliff 6, soldier, mule and demens
  groups 8, gazer and jellyfish groups 10). spawnkinds.h's spread is a fight's or territory's radius, not a body's.
SHOWCASE_RING: the stand-ins' ring radius (m; default the scene's radius + 4 m, as small as the footprints allow);
  refused when it is not 4 m clear of the scene.
  Opt-in only: ghost (its encounter is an immediate grab of the porter, which godmode ends at once) and hands (they need
  a gazer already hunting in the BT area: the registry waits up to 60 s, then refuses). btarea is the probe's own.
SHOWCASE_SAMS: stand-in players (coop-swarm, broadcast) beside the porter, 0..32 (default 29: with the porter 30 Sams).
SHOWCASE_SEED: the layout's random numbers (default 1). SHOWCASE_CENTRE "X Y": the scene's centre C (default 1215 295,
  on the open ground east of the regressions' 1145,295). SHOWCASE_START "X Y Z": where the porter goes first.
SHOWCASE_SURVEY: cache (default: heights measured before, kept in the state folder, without a goto; the rest surveyed and
  cached), full (all surveyed again) or off (the porter's height everywhere); SHOWCASE_GROUND=0 is off.
  SHOWCASE_SURVEY_LIFT (25 m): how far above his first height a survey goto asks; SHOWCASE_RISE (10 m): a stand-in's
  ground may be this far off C's.
SHOWCASE_GEAR=0: the stand-ins without cargo and guns (GEAR below: coop-swarm --gear --weapon --cases varied, 2-5 cases
  each, and mod.json keys). SHOWCASE_WEAPON: hand (default), holster or off (the gun copies the porter's own weapons).
SHOWCASE_GODMODE=1|0 (default 1): mod.json lab_godmode (when the mod knows it) and `godmode on` before the BT area.
SHOWCASE_BTAREA: spawn (default: the registry's `spawn btarea 1 X Y Z roam spread R`, R covering the BT groups; refused:
  the lab line `btarea X Y Z R` instead), lab (the lab line only) or off. Only when the lineup has a BT kind.
SHOWCASE_GROUP_WAIT: seconds a group may stay queued or placing before the next is sent (default per family: boss 150,
  human 90, mule 90, bt 60). SHOWCASE_PICTURES=0: no pictures. SHOWCASE_VIEWS: the extra viewpoints, degrees around C
  (0 = +x; the porter is at 180), default "60,300". SHOWCASE_FPS=0: no frame-rate reads.
SHOWCASE_HOLD: seconds the scene is kept up for the player after the pictures (default 3600, 0: none), ended early by the
  stop file <evidence>/showcase-TAG.stop (printed). dskit's limit for this probe is SHOWCASE_HOLD + 5400 s.
SHOWCASE_TAGS=1: the name tags over the other players (mod.json partner_tag); default off.
SHOWCASE_FOG: off (default: `scenefog off` once the first boss group is alive and again after the last group, the
  fights' fog and rain cleared) or on (the fights' own weather). The probe passes no hold radius: the mod's (10 m) holds.

The layout (game axes x, y, z up; angles around C, 0 = +x, 90 = +y; `plan`):
  footprint each group's radius: its BODY (a crowd group spread wider than it: spread + 2 m; several big bodies on a
           ring: spread + BODY). Two groups are at least the sum of their radii + GAP (2 m) apart.
  zones    the BT groups are packed together on a small ring under one BT area (its radius: their reach + 5 m); then
           everything is packed largest first (TRIALS seeded tries, each next group touching a placed one where the
           scene grows least, leaning towards its side), turned so the sided groups are best on their sides, and the
           scene's enclosing circle centred on C. Of the tries
           whose whale is beyond C from the porter (around 0 degrees; the porter is at 180), whose BT area is around
           +y (90) and whose machines are near the porter (210), each within 60 degrees, the tightest wins; people and
           MULEs lean to the porter's side (175), between the ring and the bosses. With the default lineup the scene's
           radius is about 92 m (the bodies' areas alone make about 75).
  ring     the porter and the stand-ins on a sporadic ring outside the scene: radius band from SHOWCASE_RING (default
           the scene's radius + 4 m) to 15 m beyond; the porter due west of C at the band's start + 2 m, each stand-in
           in its own slot, angle jittered +-35 % of a slot, radius random in the band; at least 2.5 m apart, 4 m from
           the porter. Everybody faces C.
  facing   coop-swarm turns a --count 1 player only by walking (CircleWalker, mod/partner.h): each stand-in gets a small
           circle (WALK_R, 4 m) and a replay that walks the arc to the angle facing C at WALK_V (2.5 m/s), then stands.
  ground   (without groundz, the fallback) C's ground, each stand-in's spot, each group's point, the BT area's centre
           and each viewpoint, one `puppet.ride goto` each asked SHOWCASE_SURVEY_LIFT above his first height (he drops onto the real ground;
           a goto the game lifted sends him straight back at the lifted height) and his settled height read (cached
           per world save and map area in the state folder's showcase-ground.json). A stand-in's spot is
           kept when he stood (settled, slid <= 1.5 m, no lift) within SHOWCASE_RISE of C's ground; else one more try
           in its slot, then beside a kept spot; none in 3 tries: left out (`ground_dropped`). A group is placed at its
           point's measured height.
  draw     openstrand-server's --relay-enter is widened to the ring's widest porter-to-stand-in distance + 40 m.

Steps (each logs `[timing] STEP S s`; before the hold `[timing] launch .., ground .., crowd .., spawns .., pictures ..,
total ..`, report `timing`):
  ground   group play on its own openstrand-server (friends rules, no near cap, broadcast relay, the porter Host Sam, id 201).
           Every point's ground (C, the stand-ins' spots, the groups, the BT area, the viewpoints, the porter's ring
           point) from the mod's `groundz X1 Y1;X2 Y2..` (answers `GROUNDZ x y z source`; batches of 16; cached points
           are not asked; a spot more than SHOWCASE_RISE off C's ground: a new candidate, up to 3 rounds), then the
           porter's one goto, to his ring point, facing C. A mod that does not answer groundz: the drop survey
           (`ground_survey`: the open ground, one goto per point not cached). Then `godmode on` ('refused: already on'
           is fine: lab_godmode), the BT area and every group's `spawn` line at once (answer `SPAWNREG queued group K` or
           `SPAWNREG spawn KIND refused: why`; a refused hold, asked or implied, is sent again at once as roam), so the
           mod loads them while the stand-ins join.
  crowd    one coop-swarm per stand-in (his circle and replay walk, GEAR's flags; a coop-swarm that refuses them is
           started again without); they walk while the groups load; shown and dressed are read before the pictures.
  spawns   `spawned` every 2 s for all the groups together until each is alive, refused or gone, or its own wait ran
           out (recorded, the run goes on); `scenefog off` once a boss is alive and after the last group; the BT area's
           lab line if the registry's was refused or gone; `godmode state`.
  pictures the stand-ins shown and dressed; behind the porter (he faces C across the scene), Photo Mode (F8, menu
           hidden with middle mouse, then pulled back and up: SHOWCASE_PHOTO pad lines; after F8 off the UI page is read
           until it is not Photo Mode's, F8 again, then Esc) for a wide one, then from each SHOWCASE_VIEWS point
           (outside the ring, facing C; a goto refused twice skips it); the porter back on his ring point; a last
           `spawned` and one summary line per group (`[summary] KIND xN ...: alive k/N | refused: why | gone: why`),
           report `summary`. SHOWCASE_PICTURES=0: only the summary (straight on to the hold).
  hold     the timing line, the frame rates so far (marks, no waiting: `alone`, `crowd and spawns`, `scene`; `hold` at
           the cleanup); SHOWCASE_HOLD: `puppet.ride off` (the porter is the player's), `spawned`, Game Over and godmode
           state each minute, until the time is up or the stop file appears. A death in the hold is recorded and the
           copy stopped instead of the cleanup.
  cleanup  `despawn all`, `spawned` until no group is queued, placing, alive or releasing (60 s), `btarea_drop` when the
           lab line made the area, the stand-ins stopped.
From the ground step on, a line saying the porter died or left the game (VITALS dead=1, UI PlayerDied, KnotSpace,
GameOver, Annihilation, GODMODE blood 0) stops the run (`porter_died`); a refused goto is tried once more, then
that place is skipped. The probe's ending stops the
copy; then the server. Report <evidence>/probe-TAG-showcase.json: `layout`, `ground`, `ground_groups`, `crowd`,
`btarea`, `groups`, `summary`, `pictures`, `fps`, `godmode`, `hold`, `released`, `game_over`."""
import json, math, os, random, re, shutil, subprocess, sys, time
from pathlib import Path
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from probekit import Probe, Stop, OUTDOORS, PY

PORT, RPORT = 47965, 47966
MAX_SAMS = 32                                           # mod others.h MaxOthers
# ---- the kinds (mod spawnkinds.h; `parse_kinds` reads the checkout's, the test keeps this copy equal to it) ----
ANY = ('hold', 'roam', 'toward')
def _k(family, limit, behaviours, spread, boss): return dict(family=family, limit=limit, behaviours=behaviours, spread=float(spread), boss=boss, refused='')
KINDS = {'titan': _k('boss', 64, ANY, 30, True), 'whale': _k('boss', 64, ANY, 80, True), 'octopus': _k('boss', 64, ('hold', 'roam'), 40, True),
         'quad': _k('boss', 64, ('hold', 'roam'), 20, True), 'ghost': _k('boss', 1, ('roam',), 20, True),
         'gazer': _k('bt', 256, ('roam',), 6, False), 'jellyfish': _k('bt', 400, ('roam',), 6, False), 'btarea': _k('bt', 64, ('roam',), 60, False),
         'hands': _k('bt', 1, ('roam',), 60, False),
         **{k: _k('mule', 8192, ('hold', 'roam'), 6, False) for k in ('mule', 'demens', 'mule_friendly')},
         **{k: _k('human', 8192, ('hold', 'roam'), 6, False) for k in ('soldier', 'soldier_ww2', 'soldier_vn', 'soldier_afg')},
         'higgs': _k('human', 8192, ('hold', 'roam'), 6, True),
         **{k: _k('human', 8192, ('roam',), 6, True) for k in ('cliff', 'cliff_ww2', 'cliff_vn')},
         **{k: _k('human', 8192, ('roam',), 6, False) for k in ('gun_ww1', 'launcher', 'launcher_b', 'plane_ww1', 'tank', 'plane_ww2', 'plane_vn',
                                                               'launcher_ww2', 'launcher_vn')},
         **{k: _k('human', 48, ('roam',), 6, False) for k in ('gun_demens', 'gun_rubber')}}
KIND_ROW = re.compile(r'\{"(\w+)",\s*Family::(\w+),\s*Loader::\w+,\s*(\w+),\s*([\w|]+),\s*([\d.]+),\s*(true|false),\s*"((?:[^"\\]|\\.)*)"')
DEFAULT_LINEUP = ('titan:3:hold,whale:1:hold,octopus:1:hold?,quad:1:hold?,higgs:1,cliff:1,soldier:3,soldier_ww2:3,soldier_vn:2,soldier_afg:2,'
                  'mule:4,demens:3,gazer:8,jellyfish:5,tank:1,launcher:1,plane_ww1:1,plane_ww2:1')
OPT_IN = ('ghost', 'hands')   # never in the default lineup (the docstring says why)
PROBE_OWN = ('btarea',)       # placed by the probe itself, around the BT groups
# The layout's spacing: a body's radius on the ground (spawnkinds.h's spread is the fight's or territory's radius, not
# the body's); for the crowd kinds (people, MULEs, BTs) the whole group's radius at their spread (6 m). SHOWCASE_FOOTPRINT
# "KIND:m,..." (KIND may be a pattern: plane_*) overrides.
BODY = {'whale': 35.0, 'titan': 22.0, 'octopus': 25.0, 'quad': 18.0, 'ghost': 18.0, 'hands': 6.0, 'gazer': 10.0, 'jellyfish': 10.0,
        'plane_ww1': 15.0, 'plane_ww2': 15.0, 'plane_vn': 15.0, 'tank': 10.0, 'launcher': 8.0, 'launcher_b': 8.0, 'launcher_ww2': 8.0,
        'launcher_vn': 8.0, 'gun_ww1': 8.0, 'gun_demens': 8.0, 'gun_rubber': 8.0, 'higgs': 6.0, 'cliff': 6.0, 'cliff_ww2': 6.0, 'cliff_vn': 6.0,
        'soldier': 8.0, 'soldier_ww2': 8.0, 'soldier_vn': 8.0, 'soldier_afg': 8.0, 'mule': 8.0, 'demens': 8.0, 'mule_friendly': 8.0}
CROWD_EDGE = 2.0               # a crowd group spread wider than its footprint: spread + this
GROUP_SPREAD, BT_SPREAD = 6.0, 6.0
FAMILY_WAIT = dict(boss=150, human=90, mule=90, bt=60)
# ---- the layout ----
GAP, BT_EDGE = 2.0, 5.0                      # metres between two footprints; the BT area beyond its groups
SECTORS = dict(bt=90.0, machine=210.0); KIND_SECTOR = dict(whale=0.0)   # held sides: the whale beyond C from the porter (180), machines near him
LEAN = dict(people=175.0)   # a leaned-to side: people and MULEs between the ring and the bosses on the porter's side (the rest lean there in the packing too, which leaves the whale beyond C)
SECTOR_HALF = 60.0; SIDE_BIAS = .1
TRIALS, CANDIDATES = 32, 240
RING_MARGIN, RING_MIN_MARGIN, RING_WIDTH = 4.0, 4.0, 15.0; SAM_APART = 2.5; PORTER_APART = 4.0; VIEW_OUT = 8.0
WALK_R, WALK_V, SWARM_SECONDS = 4.0, 2.5, 2400
HOLD_CENSUS = 60
SURVEY_LIFT, SURVEY_TRIES, SLIDE_M, RISE_M = 25.0, 3, 1.5, 10.0
GROUND_CACHE = str(__import__('kitenv').STATE / 'showcase-ground.json')   # the kit's state folder, beside save-baselines
CACHE_NEAR = 1.0   # a cached height counts for a spot this near it (m)
WORLD_OF = {'ep3-28h': 'ep3-28h', 'full --only autosave6,manualsave0': 'ep3-28h'}   # older reports' world save was ep3-28h
LIFTED = re.compile(r'^RIDE goto: lifted (-?[\d.]+) m above the asked height', re.M)
# The porter is dead or out of the game: VITALS dead, the death screens (UI state flags), GODMODE blood 0. A catch
# (VITALS caught, GODMODE a catch ended) is not in it: with godmode on the run goes on through one. Nor is a refused goto
# (Photo Mode still open, the porter alive): `goto` tries once more, then that place is skipped.
DEATH = re.compile(r'^(VITALS .*\bdead=1\b.*|UI state: .*\b(PlayerDied|KnotSpace|GameOver|Annihilation)\b.*|GODMODE blood 0: .*)$', re.M)
PHOTO_OPEN = re.compile(r'ui_photo_mode_menu_view|PhotoMode')
GODMODE_ENDED = re.compile(r'catches ended (\d+)')
RELAY_MARGIN, RELAY_LEAVE_MORE, RELAY_ENTER_DEFAULT = 40.0, 50.0, 150.0
# The stand-ins' cargo and guns: coop-swarm flags (a coop-swarm that refuses them is started again
# without), and mod.json keys (kept only when the deployed mod's config.cpp knows them: the mod refuses an unknown key;
# others_carry above 8 only where config.cpp has the lab limit OthersCarryLabMax). others_weapon comes from SHOWCASE_WEAPON.
GEAR = dict(swarm=['--gear', '--weapon', '--cases', 'varied'], config={'others_gear': True, 'others_carry': 32})
CARRY_RELEASE_MAX = 8
GEAR_LINES = re.compile(r'^(GEAR player \d+ plan:.*|STACK player \d+ .*|STACK slow .*|GEAR .*has none to copy it from.*|GEAR weapon .*)$', re.M)
DRESSED = re.compile(r'^SWARM dressed id=(\d+) pieces=(\d+) weapon=(\d+) cases=(\d+)', re.M)
SAMS_COUNTED = re.compile(r'^OTHERS near \d+ connected \d+ bodies made \d+ shown (\d+)', re.M)
# The registry's lines (spawnreg.cpp census, mod.cpp runSpawnLine)
SPAWN_ROW = re.compile(r'^SPAWNREG (\d+) (\w+) x(\d+) (queued|placing|alive|releasing|gone|refused)(?: (\d+)/(\d+) alive)? at (\S+) (\S+) (\S+) '
                       r'\((hold|roam|toward), spread ([^)]+)\) owner ([^:\s]+(?::\d+)?)(?:: (.*))?$', re.M)
QUEUED = re.compile(r'^SPAWNREG queued group (\d+): ', re.M)
REFUSED = re.compile(r'^SPAWNREG (?:spawn \w+ )?refused: (.*)$', re.M)
SPAWN_LIVE = ('queued', 'placing', 'alive', 'releasing')


# ---- the kinds table and the lineup ----
def parse_kinds(text):
    """spawnkinds.h's table: {name: dict(family, limit, behaviours, spread, boss, refused)} ({} when nothing is read)."""
    consts = dict((n, int(v, 0)) for n, v in re.findall(r'\b(\w+)=(0x[0-9a-fA-F]+|\d+)\b', text or ''))
    out = {}
    for name, family, limit, beh, spread, boss, refused in KIND_ROW.findall(text or ''):
        limit = int(limit, 0) if limit[0].isdigit() else consts.get(limit)
        behaviours = ANY if beh == 'AnyBehaviour' else tuple(b for b in ANY if b.capitalize() in beh.split('|'))
        out[name] = dict(family=family.lower(), limit=limit, behaviours=behaviours, spread=float(spread), boss=boss == 'true', refused=refused)
    return out


def mod_kinds(w):
    """The kinds table of the mod checkout `w` (None when it has no readable spawnkinds.h)."""
    try: kinds = parse_kinds((Path(w) / 'mod/spawnkinds.h').read_text())
    except (OSError, TypeError): return None
    return kinds or None


def zone(kind, kinds=KINDS):
    """Where a kind goes: big (the bosses), bt (gazers, jellyfish, hands: under the rain), machine, people."""
    k = kinds[kind]
    if k['family'] == 'boss': return 'big'
    if k['family'] == 'bt': return 'bt'
    if kind.startswith(('gun_', 'launcher', 'plane_', 'tank')): return 'machine'
    return 'people'


def crowd_kind(kind, kinds=KINDS): return zone(kind, kinds) in ('people', 'bt')


def lineup(text, kinds=KINDS, group_spread=GROUP_SPREAD, bt_spread=BT_SPREAD, body=None):
    """SHOWCASE_LINEUP -> [dict(kind, count, behaviour, spread)] in spawn order (hands after the other BT groups).
    ValueError for an unknown or refused kind, btarea, a count outside 1..the kind's ceiling, a behaviour it does not
    take, a spread outside 0..500 or a field that is neither. A behaviour with `?` (hold?) is asked where the kind
    takes it, else roam (the group keeps `prefer`; place_group falls back to roam when the mod still refuses it)."""
    out = []
    for part in [p.strip() for p in str(text).split(',') if p.strip()]:
        w = [x.strip() for x in part.split(':')]; kind = w[0].lower()
        if kind in PROBE_OWN: raise ValueError(f'{kind} is placed by the probe itself (SHOWCASE_BTAREA)')
        if kind not in kinds: raise ValueError(f"unknown kind '{kind}' (the mod's kinds: {', '.join(k for k in kinds if k not in PROBE_OWN)})")
        k = kinds[kind]
        if k['refused']: raise ValueError(f'{kind} is refused in this build: {k["refused"]}')
        try: n = int(w[1]) if len(w) > 1 and w[1] else 1
        except ValueError: raise ValueError(f'{part!r} needs KIND:N[:behaviour][:spread]')
        if not 1 <= n <= (k['limit'] or 1): raise ValueError(f'{part!r}: a count 1..{k["limit"]}')
        behaviour = None; spread = None; prefer = None
        for f in w[2:]:
            if not f: continue
            if f.lower() in ANY: behaviour = f.lower(); continue
            if f.endswith('?') and f[:-1].lower() in ANY: prefer = f[:-1].lower(); behaviour = prefer if prefer in k['behaviours'] else 'roam'; continue
            try: spread = float(f)
            except ValueError: raise ValueError(f'{part!r}: {f!r} is neither a behaviour ({", ".join(ANY)}) nor a spread')
            if not 0 <= spread <= 500: raise ValueError(f'{part!r}: a spread 0..500 m')
        if behaviour is None:   # none given: hold where the kind takes it, and roam if the mod still refuses it
            prefer = 'hold'; behaviour = 'hold' if 'hold' in k['behaviours'] else 'roam'
        if behaviour not in k['behaviours']: raise ValueError(f'{kind} cannot {behaviour} (it takes {", ".join(k["behaviours"])})')
        extra = dict(prefer=prefer) if prefer else {}
        if spread is None and not crowd_kind(kind, kinds):   # big bodies: each its own placement, so each gets its own place
            out += [dict(kind=kind, count=1, behaviour=behaviour, spread=k['spread'], **extra) for _ in range(n)]; continue
        if spread is None: spread = bt_spread if zone(kind, kinds) == 'bt' else group_spread
        out.append(dict(kind=kind, count=n, behaviour=behaviour, spread=spread, **extra))
    if not out: raise ValueError('the lineup has no group')
    return [g for g in out if g['kind'] != 'hands'] + [g for g in out if g['kind'] == 'hands']


def body_of(kind, body=None):
    """A kind's body spacing (BODY with SHOWCASE_FOOTPRINT's overrides; a kind in neither: 6 m)."""
    return (BODY_USED if body is None else body).get(kind, 6.0)


def footprints(text, base=BODY, kinds=KINDS):
    """SHOWCASE_FOOTPRINT "KIND:m,..." (KIND may be a pattern such as plane_*) over `base`; ValueError when bad."""
    import fnmatch
    out = dict(base)
    for part in [x.strip() for x in str(text or '').split(',') if x.strip()]:
        name, _, m = part.partition(':')
        try: m = float(m)
        except ValueError: raise ValueError(f'{part!r} is not KIND:METRES')
        hit = [k for k in kinds if fnmatch.fnmatchcase(k, name.strip().lower())]
        if not hit or not 1 <= m <= 200: raise ValueError(f'{part!r}: no such kind, or metres outside 1..200')
        out.update({k: m for k in hit})
    return out


def footprint(g, kinds=KINDS, body=None):
    """A group's radius on the ground: a crowd kind's own (wider when its spread is: spread + CROWD_EDGE); one big
    body its body; several on their ring: the spread plus a body."""
    b = body_of(g['kind'], body)
    if crowd_kind(g['kind'], kinds): return round(max(b, (g['spread'] + CROWD_EDGE) if g['count'] > 1 else 0.0), 1)
    return round(b + (g['spread'] if g['count'] > 1 else 0.0), 1)


# ---- the layout ----
def bt_cluster(radii):
    """The BT groups packed on a small ring: (offsets [(dx, dy)], the cluster's radius) for footprints `radii`."""
    k = len(radii)
    if k <= 1: return [(0.0, 0.0)] * k, (radii[0] if radii else 0.0)
    big = sorted(radii)[-2:]; d = (big[0] + big[1] + GAP) / (2 * math.sin(math.pi / k))
    return [(round(d * math.cos(2 * math.pi * i / k), 2), round(d * math.sin(2 * math.pi * i / k), 2)) for i in range(k)], d + max(radii)


def _angle_ok(p, centre, sector):
    a = math.degrees(math.atan2(p[1] - centre[1], p[0] - centre[0])) % 360
    return abs((a - sector + 180) % 360 - 180) <= SECTOR_HALF


def _free(p, r, placed):
    return all(math.hypot(p[0] - q[0], p[1] - q[1]) >= r + q[2] + GAP - 1e-6 for q in placed)


def enclosing(placed, iters=200):
    """The smallest circle around circles [(x, y, r)], nearly (Badoiu-Clarkson from the area-weighted centroid):
    (cx, cy), the exact radius around that centre."""
    tot = sum(r * r for _, _, r in placed); cx = sum(x * r * r for x, _, r in placed) / tot; cy = sum(y * r * r for _, y, r in placed) / tot
    for i in range(1, iters + 1):
        x, y, r = max(placed, key=lambda q: math.hypot(q[0] - cx, q[1] - cy) + q[2]); d = math.hypot(x - cx, y - cy) or 1e-9
        cx += (x + (x - cx) / d * r - cx) / (i + 1); cy += (y + (y - cy) / d * r - cy) / (i + 1)
    return (cx, cy), max(math.hypot(x - cx, y - cy) + r for x, y, r in placed)


def _pack(items, rng):
    """One greedy packing of `items` [(radius, side degrees)], largest first: the first at the origin, each next
    touching a placed one (CANDIDATES tries) where the scene (around the area-weighted centroid) grows least, leaning
    SIDE_BIAS towards its side. [(x, y, r)] around the scene's enclosing circle's centre, and that circle's radius."""
    placed = []
    for r, side in items:
        if not placed: placed.append((0.0, 0.0, r)); continue
        tot = sum(q[2] ** 2 for q in placed); sx = sum(q[0] * q[2] ** 2 for q in placed); sy = sum(q[1] * q[2] ** 2 for q in placed)
        ux, uy = math.cos(math.radians(side)), math.sin(math.radians(side)); best = None
        for _ in range(CANDIDATES):
            q = rng.choice(placed); a = rng.uniform(0, 2 * math.pi); d = q[2] + r + GAP + rng.uniform(0, 1.5)
            p = (q[0] + d * math.cos(a), q[1] + d * math.sin(a))
            if not _free(p, r, placed): continue
            w = tot + r * r; cx, cy = (sx + p[0] * r * r) / w, (sy + p[1] * r * r) / w
            grown = max([math.hypot(o[0] - cx, o[1] - cy) + o[2] for o in placed] + [math.hypot(p[0] - cx, p[1] - cy) + r])
            score = grown - SIDE_BIAS * ((p[0] - cx) * ux + (p[1] - cy) * uy)
            if best is None or score < best[0]: best = (score, p)
        if best is None:   # none touched without overlap: outside everything
            far = max(math.hypot(o[0], o[1]) + o[2] for o in placed) + r + GAP; best = (0, (far * ux, far * uy))
        placed.append((best[1][0], best[1][1], r))
    (cx, cy), radius = enclosing(placed)
    return [(x - cx, y - cy, r) for x, y, r in placed], radius


def turned(placed, sides, leans=None):
    """The packing turned about its centre (every 5 degrees) so that the sided items are best on their sides: fewest
    outside SECTOR_HALF, then the least deviation (weighted by how far out each is: one over the centre has no side; a
    leaned-to side counts half)."""
    leans = leans or [None] * len(placed)
    def at(deg):
        c, s_ = math.cos(math.radians(deg)), math.sin(math.radians(deg))
        return [(x * c - y * s_, x * s_ + y * c, r) for x, y, r in placed]
    def cost(pts):
        dev = lambda x, y, s: abs((math.degrees(math.atan2(y, x)) % 360 - s + 180) % 360 - 180)
        off = [(dev(x, y, s), math.hypot(x, y)) for (x, y, _), s in zip(pts, sides) if s is not None]
        lean = sum(dev(x, y, s) * math.hypot(x, y) for (x, y, _), s in zip(pts, leans) if s is not None)
        return (sum(1 for d, _ in off if d > SECTOR_HALF), sum(d * w for d, w in off) + .5 * lean)
    return min((at(deg) for deg in range(0, 360, 5)), key=cost)


def arrange(groups, centre, seed, kinds=KINDS, body=None):
    """Each group's point (x, y) and radius, the BT area (centre, radius) and the scene's radius around C. The BT
    groups packed as one cluster under the BT area; everything packed largest first (TRIALS seeded tries), the scene's
    enclosing circle centred on C; of the tries whose whale is beyond C from the porter (0 degrees), the BT area on the
    +y side (90) and every machine on the -y side (270), each within SECTOR_HALF, the tightest (none: the tightest)."""
    gs = [dict(g, radius=footprint(g, kinds, body), zone=zone(g['kind'], kinds)) for g in groups]
    bt = [i for i, g in enumerate(gs) if g['zone'] == 'bt']
    offsets, bt_r = bt_cluster([gs[i]['radius'] for i in bt])
    side = lambda g: KIND_SECTOR.get(g['kind'], SECTORS.get(g['zone']))
    lean = lambda g: None if side(g) is not None else LEAN.get(g['zone'])
    items = [(i, gs[i]['radius'], side(gs[i]), lean(gs[i])) for i in range(len(gs)) if gs[i]['zone'] != 'bt']
    if bt: items.append(('bt', round(bt_r + BT_EDGE, 1), SECTORS['bt'], None))
    items.sort(key=lambda t: (-t[1], str(t[0])))
    best = None
    for t in range(TRIALS):
        placed, scene = _pack([(r, s if s is not None else 180.0 if l is None else l) for _, r, s, l in items], random.Random(f'{seed}:{t}'))
        placed = turned(placed, [s for _, _, s, _ in items], [l for _, _, _, l in items])
        sided = all(s is None or _angle_ok((x, y), (0.0, 0.0), s) for (_, _, s, _), (x, y, _) in zip(items, placed))
        key = (not sided, scene)
        if best is None or key < best[0]: best = (key, placed)
    (_, scene), placed = best; area = None; cx, cy = centre
    for (i, r, _, _), (x, y, _) in zip(items, placed):
        x, y = round(cx + x, 2), round(cy + y, 2)
        if i == 'bt':
            area = dict(at=[x, y], radius=round(min(500.0, max(10.0, r)), 1))
            for j, (dx, dy) in zip(bt, offsets): gs[j]['at'] = [round(x + dx, 2), round(y + dy, 2)]
        else: gs[i]['at'] = [x, y]
    reach = max([math.dist(g['at'], centre) + g['radius'] for g in gs] + ([math.dist(area['at'], centre) + area['radius']] if area else []))
    return gs, area, round(reach + .05, 1)


def ring_slot(k, n, centre, porter_angle, lo_hi, rng):
    """Slot k (1..n) of n stand-ins: its angle around C (radians) jittered by +-35 % of a slot, its radius in lo_hi."""
    step = 2 * math.pi / (n + 1)
    a = porter_angle + k * step + rng.uniform(-.35, .35) * step; r = rng.uniform(*lo_hi)
    return (round(centre[0] + r * math.cos(a), 2), round(centre[1] + r * math.sin(a), 2))


def fits(p, others, porter):
    return all(math.dist(p, q) >= SAM_APART for q in others) and math.dist(p, porter) >= PORTER_APART


def ring(n, centre, lo_hi, rng):
    """The porter's ring point (due west of C, the band's start + 2 m) and n stand-in spots (x, y) on the sporadic ring."""
    porter_angle = math.pi; rp = lo_hi[0] + 2.0
    porter = (round(centre[0] + rp * math.cos(porter_angle), 2), round(centre[1] + rp * math.sin(porter_angle), 2))
    spots = []
    for k in range(1, n + 1):
        for _ in range(200):
            p = ring_slot(k, n, centre, porter_angle, lo_hi, rng)
            if fits(p, spots, porter): break
        spots.append(p)
    return porter, spots


def plan(groups, sams, centre, seed, views=(60.0, 300.0), kinds=KINDS, body=None, ring_at=None):
    """The whole layout (no heights yet): the groups' points, the BT area, the ring band (from `ring_at`, SHOWCASE_RING,
    or the scene's radius + RING_MARGIN; ValueError when `ring_at` is not RING_MIN_MARGIN clear of the scene), porter,
    stand-ins, viewpoints and the relay distances that draw them all."""
    gs, area, scene = arrange(groups, centre, seed, kinds, body)
    if ring_at is not None and ring_at < scene + RING_MIN_MARGIN:
        raise ValueError(f'a ring at {ring_at:g} m is inside the scene (its radius {scene:g} m + {RING_MIN_MARGIN:g})')
    lo = round(ring_at if ring_at is not None else scene + RING_MARGIN, 1); band = [lo, round(lo + RING_WIDTH, 1)]
    rng = random.Random(seed)
    porter, spots = ring(sams, centre, band, rng)
    vr = band[1] + VIEW_OUT
    vpts = [[round(centre[0] + vr * math.cos(math.radians(a)), 2), round(centre[1] + vr * math.sin(math.radians(a)), 2), a] for a in views]
    widest = max([math.dist(porter, s) for s in spots] + [0.0])
    enter = max(RELAY_ENTER_DEFAULT, math.ceil(band[0] + 2 + band[1] + RELAY_MARGIN))
    return dict(centre=list(centre), seed=seed, scene=scene, band=band, porter=list(porter), spots=[list(s) for s in spots],
                groups=gs, btarea=area, views=vpts, widest=round(widest, 1), relay=dict(enter=enter, leave=enter + RELAY_LEAVE_MORE)), rng


def heading(frm, to):
    """puppet.ride place's heading (degrees, 0 = +x, 90 = +y) from `frm` towards `to`."""
    return round(math.degrees(math.atan2(to[1] - frm[1], to[0] - frm[0])) % 360, 1)


def walk(spot, centre, r=WALK_R):
    """How a coop-swarm stand-in ends on `spot` (x, y) facing `centre`: CircleWalker starts at angle 0 of his circle
    (core x, y up, z = game x, height, y: centre + r (sin a, 0, cos a)) and faces the way he walks, (cos a, -sin a):
    the angle a whose walking direction points at C, the circle's centre O = spot - r (sin a, cos a), and the metres
    a*r he walks from angle 0 before he stops."""
    fx, fy = centre[0] - spot[0], centre[1] - spot[1]; l = math.hypot(fx, fy) or 1.0
    a = math.atan2(-fy / l, fx / l) % (2 * math.pi)
    return (spot[0] - r * math.sin(a), spot[1] - r * math.cos(a)), r, a * r


def replay_text(metres, speed=WALK_V, seconds=None):
    """A presence recording (mod partner_logic.cpp parseRecording) that walks `metres` at `speed` and then stands for
    the rest of `seconds` (longer than the stand-in runs: the replay never loops)."""
    seconds = seconds or swarm_seconds() + 600; t_walk = max(metres / speed, .001)
    rows = [(0, 0.0), (t_walk, metres), (t_walk + .001, metres), (seconds, metres)]
    return ''.join(json.dumps({'t_us': int(round(t * 1e6)), 'local': {'available': True, 'x': round(x, 4), 'y': 0, 'z': 0, 'yaw_deg': 0}}) + '\n' for t, x in rows)


def ring_swarm_line(exe, spot, height, centre, area, sam_id, relay, key, replay, stop, extra=()):
    """coop-swarm for one ring stand-in: --count 1 on his small circle (O, WALK_R) at the spot's height, his replay walk."""
    (ox, oy), r, _ = walk(spot, centre)
    return [str(exe), '--relay', relay, '--count', '1', '--centre', f'{ox:.3f}', f'{height:.2f}', f'{oy:.3f}', '--radius', f'{r:g}', '--speed', '0',
            '--replay', replay, '--mode', 'broadcast', '--key', key, '--area', str(area), '--first-id', str(sam_id), '--seconds', str(swarm_seconds()),
            '--stop', stop, *extra]


def spawn_verb(g):
    """The registry's lab line for one group (puppet.cargo, the stamp added by ds.py)."""
    x, y, z = g['at']
    return ['spawn', g['kind'], g['count'], f'{x:.2f}', f'{y:.2f}', f'{z:.2f}', g['behaviour'], 'spread', f"{g['spread']:g}"]


def group_config(token, key, online, tags=False):
    """s0's mod.json keys for group play (bodyperf_probe.py's configure + its own keys); None takes a key out. No name
    tags over the other players unless `tags` (SHOWCASE_TAGS=1): mod.json partner_tag (mod nametag.h, its default off)."""
    c = dict(server='127.0.0.1', game_thread=True, puppet_probe=True, partner_tag=True if tags else None, others=MAX_SAMS, relay=f'127.0.0.1:{RPORT}', relay_key=key,
             relay_mode='broadcast', player_id=201, nickname='Host Sam', online_server=online, virtual_pad=True, player_map=True,
             strand_token=token, build_received=True, group_cargo=True, player_hud=True, strand_notices=True)
    c.update({k: None for k in ('peer', 'role', 'peer_slot', 'bind', 'partner', 'join_at_host')})
    return c


# ---- the settings ----
def survey_mode(env):
    """SHOWCASE_SURVEY: cache (default: cached heights without a goto, the rest surveyed and cached), full (every spot
    surveyed again, the cache refreshed) or off (no survey, the porter's height); SHOWCASE_GROUND=0 is off."""
    v = env.get('SHOWCASE_SURVEY', '').strip() or ('off' if env.get('SHOWCASE_GROUND', '1') == '0' else 'cache')
    if v not in ('cache', 'full', 'off'): raise SystemExit('probe showcase: SHOWCASE_SURVEY is cache, full or off')
    return v


def settings(env=os.environ):
    def num(name, default, lo, hi, kind=int):
        v = env.get(name, '')
        try: v = kind(v) if v.strip() else default
        except ValueError: raise SystemExit(f'probe showcase: {name} must be a number')
        if not lo <= v <= hi: raise SystemExit(f'probe showcase: {name} must be {lo}..{hi}')
        return v
    text = env.get('SHOWCASE_LINEUP', '').strip() or env.get('SHOWCASE_BOSSES', '').strip() or DEFAULT_LINEUP
    gs, bs = num('SHOWCASE_GROUP_SPREAD', GROUP_SPREAD, 0.0, 500.0, float), num('SHOWCASE_BT_SPREAD', BT_SPREAD, 0.0, 500.0, float)
    try: body = footprints(env.get('SHOWCASE_FOOTPRINT', ''))
    except ValueError as e: raise SystemExit(f'probe showcase: SHOWCASE_FOOTPRINT: {e}')
    try: groups = lineup(text, KINDS, gs, bs, body)
    except ValueError as e: raise SystemExit(f'probe showcase: SHOWCASE_LINEUP: {e}')
    try: centre = tuple(float(v) for v in (env.get('SHOWCASE_CENTRE', '').split() or ['1215', '295']))
    except ValueError: centre = ()
    if len(centre) != 2: raise SystemExit('probe showcase: SHOWCASE_CENTRE is "X Y"')
    try: start = tuple(float(v) for v in env.get('SHOWCASE_START', '').split()) or None
    except ValueError: start = ()
    if start is not None and len(start) != 3: raise SystemExit('probe showcase: SHOWCASE_START is "X Y Z"')
    weapon = env.get('SHOWCASE_WEAPON', '').strip() or 'hand'
    if weapon not in ('hand', 'holster', 'off'): raise SystemExit('probe showcase: SHOWCASE_WEAPON is hand, holster or off')
    fog = env.get('SHOWCASE_FOG', '').strip() or 'off'
    if fog not in ('off', 'on'): raise SystemExit('probe showcase: SHOWCASE_FOG is off or on')
    btarea = env.get('SHOWCASE_BTAREA', '').strip() or 'spawn'
    if btarea not in ('spawn', 'lab', 'off'): raise SystemExit('probe showcase: SHOWCASE_BTAREA is spawn, lab or off')
    try: views = [float(v) % 360 for v in re.split(r'[,\s]+', env.get('SHOWCASE_VIEWS', '60,300').strip()) if v]
    except ValueError: raise SystemExit('probe showcase: SHOWCASE_VIEWS is degrees around C, "60,300"')
    photo = [l.strip() for l in env.get('SHOWCASE_PHOTO', 'key S+SHIFT 2500;key E+SHIFT 2000;wait 800').split(';') if l.strip()]
    ring_at = num('SHOWCASE_RING', 0.0, 0.0, 1000.0, float) or None
    return dict(lineup_text=text, groups=groups, body=body, ring_at=ring_at, group_spread=gs, bt_spread=bs, sams=num('SHOWCASE_SAMS', 29, 0, MAX_SAMS), seed=num('SHOWCASE_SEED', 1, 0, 2 ** 31),
                centre=centre, start=start, hold=num('SHOWCASE_HOLD', 3600, 0, 4 * 3600), survey_lift=num('SHOWCASE_SURVEY_LIFT', SURVEY_LIFT, 10.0, 80.0, float),
                rise=num('SHOWCASE_RISE', RISE_M, 1.0, 60.0, float), godmode=env.get('SHOWCASE_GODMODE', '1').strip() != '0', survey=survey_mode(env),
                ground_cache=env.get('SHOWCASE_GROUND_CACHE', '').strip() or GROUND_CACHE, gear=env.get('SHOWCASE_GEAR', '1') != '0',
                btarea=btarea, wait=num('SHOWCASE_GROUP_WAIT', 0, 0, 1800), pictures=env.get('SHOWCASE_PICTURES', '1') != '0', views=views,
                weapon=weapon, photo=photo, fps=env.get('SHOWCASE_FPS', '1').strip() != '0', tags=env.get('SHOWCASE_TAGS', '0').strip() == '1', fog=fog)


BODY_USED = BODY
S = settings()
BODY_USED = S['body']
def swarm_seconds(): return max(SWARM_SECONDS, S['hold'] + 3600)
def group_wait(g, kinds=KINDS): return S['wait'] or FAMILY_WAIT[kinds[g['kind']]['family']]


# ---- what the deployed mod knows ----
def mod_keys(text):
    """The config keys the mod accepts (config.cpp's list of known keys); None when it cannot be read."""
    m = re.search(r'std::set<std::string>\{("[^}]*)\}\.count\(kv\.first\)', text or '')
    return set(re.findall(r'"([a-z0-9_]+)"', m.group(1))) if m else None
def gear_config(known, weapon='hand', lab_carry=True):
    """GEAR's mod.json keys (with others_weapon unless `weapon` is off) the mod knows (all of them when that is unknown)
    and the ones left out; others_carry at most CARRY_RELEASE_MAX without the mod's lab limit."""
    keys = dict(GEAR['config'], **({'others_weapon': weapon} if weapon != 'off' else {}))
    if not lab_carry: keys['others_carry'] = min(keys['others_carry'], CARRY_RELEASE_MAX)
    if known is None: return keys, []
    return {k: v for k, v in keys.items() if k in known}, [k for k in keys if k not in known]
def swarm_gear(weapon='hand'):
    """GEAR's coop-swarm flags (--weapon only when the game shows a weapon)."""
    return [a for a in GEAR['swarm'] if weapon != 'off' or a != '--weapon']
def gear_log(text):
    """What the mod logged of the stand-ins' gear: the last plan of each player, the stack lines, the slow ones, and
    whether this porter had no weapon to copy."""
    lines = GEAR_LINES.findall(text or ''); plans = {}
    for l in lines:
        m = re.match(r'GEAR player (\d+) plan:', l)
        if m: plans[m.group(1)] = l
    return dict(plans=list(plans.values()), stacks=[l for l in lines if l.startswith('STACK player')][-40:],
                slow=[l for l in lines if l.startswith('STACK slow')][-20:], weapon=[l for l in lines if l.startswith('GEAR weapon')][-10:],
                porter_unarmed=any('has none to copy' in l for l in lines))
def dressed(text):
    """coop-swarm's SWARM dressed line: (id, pieces, weapon, cases) or None."""
    m = DRESSED.search(text or '')
    return tuple(int(v) for v in m.groups()) if m else None
def gear_refused(log_text):
    """coop-swarm stopped at its option check (usage: 'unknown option ...')."""
    return bool(re.search(r'unknown option|usage', log_text or '', re.I))


# ---- log readers ----
def lifted_by(text):
    """How far the game had put the porter above a goto's asked height before the mod put him back (None: no lift)."""
    m = LIFTED.search(text or '')
    return float(m.group(1)) if m else None
def death_sign(text):
    """The first line that says the porter died or left the game (None while he is fine)."""
    m = DEATH.search(text or '')
    return m.group(0) if m else None
def frames(text):
    """Frames per second of each FRAMES line (the mod logs one every 15 s; older builds every minute)."""
    return [round(int(n) / (60 if span == 'minute' else 15), 1) for n, span in re.findall(r'FRAMES (\d+) game frames in the last (minute|15 s)', text)]
def game_over(state):
    """The Game Over as jobs_smoke.py reads the mod's `UI state:` line."""
    return bool(state) and ('ui_game_over_menu_view' in state or bool(re.search(r' flags=\S*\bGameOver\b', state)))
def spawned_groups(text):
    """The groups of `spawned` text: {key: dict(kind, count, state, alive, members, at, behaviour, owner, why)}, the
    last row of each key."""
    out = {}
    for m in SPAWN_ROW.finditer(text or ''):
        out[int(m.group(1))] = dict(key=int(m.group(1)), kind=m.group(2), count=int(m.group(3)), state=m.group(4),
                                    alive=int(m.group(5)) if m.group(5) else 0, members=int(m.group(6)) if m.group(6) else 0,
                                    at=[float(m.group(i)) for i in (7, 8, 9)], behaviour=m.group(10), owner=m.group(12), why=m.group(13) or '')
    return out
def queued_key(text):
    """The group key of `SPAWNREG queued group K: ...` (None: not queued)."""
    m = QUEUED.search(text or '')
    return int(m.group(1)) if m else None
def refusal(text):
    """Why `spawn` was refused (`SPAWNREG spawn KIND refused: why`, `SPAWNREG refused: why`), or None."""
    m = REFUSED.search(text or '')
    return m.group(1).strip() if m else None
def summary_line(g):
    """One group's line for the summary: alive k/N, refused: why, gone: why, or where it stopped."""
    x, y = g['at'][:2]; head = f"{g['kind']} x{g['count']} {g['behaviour']} spread {g['spread']:g} at {x:.0f},{y:.0f}"
    st = g.get('state') or 'not sent'
    if st in ('alive', 'releasing'): tail = f"alive {g.get('alive', 0)}/{g.get('members') or g['count']}"
    elif st in ('refused', 'gone'): tail = f"{st}: {g.get('why') or '?'}"
    elif st in ('queued', 'placing'): tail = f"{st} after {g.get('waited_s', 0):g} s (its wait ran out)"
    else: tail = st
    return f'{head}: {tail}'


# ---- the run ----
class Showcase(Probe):
    """The probe with its own server (started before the copy, stopped after the probe's ending) and stand-ins."""
    kinds, kinds_from = KINDS, 'the probe'
    def run(self):
        import kitenv
        ev = Path(kitenv.N + '-live')
        self.key = 'sc' + re.sub(r'\W', '', self.tag); self.token = '<notice token>'
        self.online = f'http://127.0.0.1:{PORT}/{self.key}/k/hostsam/auth/ds'
        self.run_dir = __import__('kitenv').run_dir(f'sc-{self.tag}')
        self.state = dict(at=None, area=None, heights=None)
        found = mod_kinds(kitenv.W)
        if found: self.kinds, self.kinds_from = found, f'{kitenv.W}/mod/spawnkinds.h'
        try: groups = lineup(S['lineup_text'], self.kinds, S['group_spread'], S['bt_spread'], S['body'])
        except ValueError as e: sys.exit(f'probe {self.name}: SHOWCASE_LINEUP against the kinds of {self.kinds_from}: {e}')
        try: self.lay, self.rng = plan(groups, S['sams'], S['centre'], S['seed'], S['views'], self.kinds, S['body'], S['ring_at'])
        except ValueError as e: sys.exit(f'probe {self.name}: SHOWCASE_RING: {e}')
        relay = ['--relay-enter', f"{self.lay['relay']['enter']:g}", '--relay-leave', f"{self.lay['relay']['leave']:g}"]
        cmd = ['--port', str(PORT), '--data', 'world.json', '--log', 'events.log', '--prefix', self.key, '--relay-port', str(RPORT), '--relay-key', self.key,
               *relay, '--name', 'Showcase', '--policy', 'friends', '--policy-set', 'near_cap=0']
        if self.dry:
            print(f"(server) $ openstrand-server.exe {' '.join(cmd)}   (cwd <run>/sc-{self.tag}); sign in hostsam, notice token")
            print(f'kinds from {self.kinds_from}; layout: ' + json.dumps(self.lay))
            return super().run()
        if (ev / f'run-{self.run_tag}.json').exists(): sys.exit(f"probe {self.name}: tag '{self.tag}' was used before in this evidence folder: pick a new tag")
        server = None
        try:
            self.run_dir.mkdir(parents=True, exist_ok=True); shutil.copy(Path(kitenv.W) / 'world/build/openstrand-server.exe', self.run_dir / 'openstrand-server.exe')
            server = subprocess.Popen(['./openstrand-server.exe', *cmd], cwd=self.run_dir, stdin=subprocess.DEVNULL, stdout=open(self.run_dir / 'server.out', 'w'),
                                      stderr=subprocess.STDOUT, start_new_session=True)
            end = time.time() + 15
            while time.time() < end and 'listening' not in (self.run_dir / 'server.out').read_text(errors='replace'): time.sleep(.4)
            if 'listening' not in (self.run_dir / 'server.out').read_text(errors='replace'): sys.exit(f'probe {self.name}: openstrand-server did not listen (server.out)')
            self.http('GET', '/k/hostsam/auth/ds?provider=steam&display_name=Host%20Sam&code=00')
            self.token = self.http('POST', '/coop/notice-token', {'player': 'hostsam'}).get('token')
            return super().run()
        finally:
            if server:
                try: server.terminate(); server.wait(timeout=10)
                except Exception: pass
            subprocess.run(['powershell.exe', '-NoProfile', '-Command', "Get-Process openstrand-server -ErrorAction SilentlyContinue | Where-Object { $_.Path -like '*\\sc-%s\\*' } | Stop-Process -Force" % self.tag],
                           capture_output=True, timeout=60)
    def record(self, what, command, lines, verdict, kind='read-only', stop=None, **extra):
        """Every record, then the watch: once armed (the ground step), a line saying the porter died or left the
        game (DEATH) stops the run at once (`porter_died`): the probe's ending stops the copy, nothing else is asked.
        During SHOWCASE_HOLD the player plays: a death there is recorded at the hold's end instead."""
        rec = super().record(what, command, lines, verdict, kind, stop, **extra)
        if not self.dry and getattr(self, 'watch_from', None) is not None and not getattr(self, 'holding', False):
            sign = death_sign(self.log()[self.watch_from:])
            if sign:
                self.report['porter_died'] = dict(step=self.step, after=what, line=sign); self.flush()
                raise Stop(f'porter died at step {self.step} (after: {what}): {sign}')
        return rec
    def http(self, method, path, body=None):
        code = ("import json,sys,urllib.request as u\nb=sys.argv[3].encode() if sys.argv[3] else None\nr=u.Request(sys.argv[2],data=b,method=sys.argv[1])\n"
                "print(u.urlopen(r,timeout=5).read().decode())")
        r = subprocess.run(PY + ['-c', code, method, f'http://127.0.0.1:{PORT}/{self.key}{path}', json.dumps(body) if body is not None else ''], capture_output=True, text=True, timeout=20)
        try: return json.loads(r.stdout) if r.stdout.strip() else {}
        except ValueError: return {}

    # ---- helpers of the steps ----
    def text(self, offset=0): return '' if self.dry else self.log()[offset:]
    def fps(self, label):
        """A frame-rate mark (no wait): the FRAMES lines from here to the next mark are its rate (`fps_report`)."""
        if not S['fps']: return
        if self.dry: print(f'  (frame rate "{label}": the FRAMES lines from here to the next mark)'); return
        self.state.setdefault('fps_marks', []).append((label, self.mark()))
    def fps_report(self):
        """Each mark's frames per second (its FRAMES lines but the first, which straddles), into report fps."""
        if self.dry or not self.state.get('fps_marks'): return
        marks = self.state['fps_marks'] + [(None, None)]; text = self.log()
        for (label, a), (_, b) in zip(marks, marks[1:]):
            f = frames(text[a:b]); kept = f[1:] or f
            self.report.setdefault('fps', {})[label] = dict(windows=kept[-8:], fps=round(sum(kept) / len(kept), 1) if kept else None)
        print('[fps] ' + ', '.join(f"{k} {v['fps']}" for k, v in self.report['fps'].items()), flush=True); self.flush()
    def ui_state(self):
        """The mod's `UI state:` line for `puppet.ui state` (None when none came)."""
        if self.dry: self.ds('cmd', 'puppet.ui', 'state'); return None
        offset = self.mark(); self.ds('cmd', 'puppet.ui', 'state'); end = time.time() + 8
        while time.time() < end:
            m = re.search(r'^UI state: [^\n]*', self.text(offset), re.M)
            if m: return m.group(0)
            time.sleep(.5)
        return None
    def over(self, when):
        """True (and recorded once) when the game shows a Game Over."""
        if self.report.get('game_over'): return True
        state = self.ui_state()
        if game_over(state):
            self.report['game_over'] = dict(seen=when, ui=state[:300]); self.flush(); print(f'[{self.step}] Game Over seen {when}', flush=True); return True
        return False
    def porter(self):
        if self.dry: return (1145.0, 295.0, 150.0)
        try: r = json.loads(self.reader('vehicles2_read.py', 'rider').strip().splitlines()[-1])
        except (ValueError, IndexError): return None
        return tuple(round(v, 2) for v in r['pos']) if 'pos' in r else None
    def settled(self):
        """The porter's place once two reads a second apart agree within 0.1 m (at most 8 reads), and whether they did."""
        if self.dry: a = getattr(self, 'asked', None); return ((a[0], a[1], self.porter()[2]) if a else self.porter()), True
        prev = None
        for k in range(8):
            time.sleep(1.5 if k == 0 else 1.0); cur = self.porter()
            if cur and prev and math.dist(cur, prev) < .1: return cur, True
            prev = cur or prev
        return prev, False
    def goto(self, what, x, y, z):
        """puppet.ride goto; refused (a menu open, not a death: the watch reads VITALS for that): once more after 2 s.
        True when he went."""
        self.asked = (round(x, 2), round(y, 2))
        for attempt in range(2):
            rec, _ = self.command(what + (' (again, after a refusal)' if attempt else ''), 'puppet.ride', ['goto', f'{x:.2f}', f'{y:.2f}', f'{z:.2f}'], r'RIDE goto done',
                                  bad=r'RIDE goto (refused|unavailable)', capture=r'^RIDE ', secs=15, stop=False, settle=.3)
            if rec['verdict'] in ('ok', 'dry') or rec['verdict'] == 'no line': break
            self.sleep(2)
        return rec['verdict'] in ('ok', 'dry')
    def place(self, what, at, h):
        return self.command(what, 'puppet.ride', ['place', f'{at[0]:.2f}', f'{at[1]:.2f}', f'{at[2]:.2f}', f'{h:.1f}'], r'RIDE place done',
                            bad=r'RIDE place (refused|unavailable)', capture=r'^RIDE ', secs=15, stop=False)[0]
    def cargo(self, what, verb, expect, bad=None, capture=None, secs=15, settle=0.8, **extra):
        rec, text = self.command(what, 'puppet.cargo', verb, expect, bad=bad, capture=capture, secs=secs, kind='native', stop=False, settle=settle, **extra)
        return rec, text
    def spawned(self, what, key=None):
        """`spawned`: the registry's groups ({key: row}); the record keeps group KEY's line (all of them without KEY)."""
        _, text = self.cargo(what, ['spawned'], r'^SPAWNREG ', capture=rf'^SPAWNREG {key} ' if key else r'^SPAWNREG ', secs=8, settle=.5)
        return spawned_groups(text)


# ---- the ground cache (heights he stood on, per world save and map area) ----
def world_key(baseline, area):
    """The cache's key: the world save's terrain and the map area."""
    return f'{WORLD_OF.get(str(baseline), str(baseline))}|{area}'
def load_cache(path):
    try: c = json.loads(Path(path).read_text())
    except (OSError, ValueError): c = {}
    c.setdefault('version', 1); c.setdefault('worlds', {}); return c
def save_cache(path, cache):
    path = Path(path); path.parent.mkdir(parents=True, exist_ok=True); tmp = path.with_suffix('.tmp')
    tmp.write_text(json.dumps(cache, indent=1)); tmp.replace(path)
def cached(points, xy, near=CACHE_NEAR):
    """The cached ground height nearest `xy` within `near` m (None: not cached)."""
    best = min(((math.dist(xy, q[:2]), q) for q in points), default=None, key=lambda t: t[0])
    return best[1][2] if best and best[0] <= near else None
def cache_add(points, x, y, h, source):
    """One measured ground point (replacing any within 0.25 m)."""
    points[:] = [q for q in points if math.dist((x, y), q[:2]) > .25] + [[round(x, 2), round(y, 2), round(h, 2), source]]
def cacheable(row):
    """A survey row whose height is the ground's: he stood there (settled, not slid, no lift)."""
    return bool(row.get('got')) and bool(row.get('settled')) and row.get('slid', 99) <= SLIDE_M and 'lifted' not in row and not row.get('cached')
def seed_cache(cache, reports):
    """Ground points from earlier probe reports (their `ground` tries marked good, and `ground_c`): how many added."""
    added = 0
    for path in reports:
        d = json.loads(Path(path).read_text()); area = d.get('area')
        if not area or not d.get('ground'): continue
        pts = cache['worlds'].setdefault(world_key(d.get('baseline'), area), [])
        rows = [t for r in d['ground'] for t in r['tries'] if t.get('good') and t.get('got')] + ([d['ground_c']] if (d.get('ground_c') or {}).get('settled') and d['ground_c'].get('got') else [])
        for t in rows: cache_add(pts, t['got'][0], t['got'][1], t['got'][2], Path(path).name); added += 1
    return added


def measure(p, spot, ask, points):
    """The ground at `spot`: from the cache (no goto) when SHOWCASE_SURVEY is cache and it has it, else surveyed (and
    a height he stood on cached)."""
    if S['survey'] == 'cache' and points is not None:
        h = cached(points, spot)
        if h is not None: return h, dict(asked=list(spot), got=[spot[0], spot[1], h], settled=True, slid=0.0, cached=True)
    h, row = survey(p, spot, ask)
    if points is not None and cacheable(row): cache_add(points, row['got'][0], row['got'][1], row['got'][2], p.run_tag); p.state['cache_new'] = p.state.get('cache_new', 0) + 1
    return h, row


def survey(p, spot, ask_z):
    """The ground's height at `spot`, one goto: the porter asked SURVEY_LIFT m above the porter's first height (his
    ground placement finds nothing that high, so he drops onto the real ground) and his settled place read. If the mod
    says it lifted him and put him back at the asked height (the ground there is higher than asked: he would be inside
    it), he is sent at once to the lifted height (+2 m, inside the placement's reach) and that height is the ground's,
    never one below it. (height, record): height None when the goto was refused or nothing could be read."""
    offset = p.mark() if not p.dry else 0
    if not p.goto(f'ground survey goto {spot[0]:.1f},{spot[1]:.1f}', spot[0], spot[1], ask_z): return None, dict(asked=list(spot), got=None, refused=True)
    at, still = p.settled(); lifted = lifted_by(p.text(offset)); row = dict(asked=list(spot), ask_z=round(ask_z, 2))
    if lifted is not None:
        row['lifted'] = lifted
        if p.goto(f'ground survey: back onto the ground at {spot[0]:.1f},{spot[1]:.1f}', spot[0], spot[1], ask_z + lifted + 2): at, still = p.settled()
        if at and at[2] < ask_z + lifted - 1: at = (at[0], at[1], round(ask_z + lifted, 2))   # never below what the game found
    if not at: return None, dict(row, got=None, settled=False)
    return at[2], dict(row, got=list(at), settled=still, slid=round(math.dist(at[:2], spot), 2))


def judge(row, ground_c, rise=None):
    """A surveyed spot is usable: settled, not slid more than SLIDE_M, within SHOWCASE_RISE of C's ground, no lift."""
    if not row.get('got'): return False
    rise = S['rise'] if rise is None else rise
    row['off_c'] = round(row['got'][2] - ground_c, 2)
    row['good'] = bool(row.get('settled')) and row['slid'] <= SLIDE_M and abs(row['off_c']) <= rise and 'lifted' not in row
    return row['good']


def near_good(i, n, good_spots, centre, lo_hi, rng):
    """A candidate for a slot whose ground failed: beside a spot whose ground was good (its angle +-half a slot, a radius
    in the band): the ring leans away from rising ground."""
    x, y = rng.choice(good_spots); a = math.atan2(y - centre[1], x - centre[0]) + rng.uniform(-.5, .5) * 2 * math.pi / (n + 1)
    r = rng.uniform(*lo_hi)
    return [round(centre[0] + r * math.cos(a), 2), round(centre[1] + r * math.sin(a), 2)]


def start_point(lay):
    """Where the porter goes first: SHOWCASE_START, else the regressions' open ground (1145 295 165) for the default
    centre, else his ring point at the open ground's asked height (a scene moved elsewhere)."""
    if S['start']: return tuple(f'{v:g}' for v in S['start'])
    if tuple(lay['centre']) == (1215.0, 295.0): return OUTDOORS
    return (f"{lay['porter'][0]:.2f}", f"{lay['porter'][1]:.2f}", OUTDOORS[2])


def godmode_state(p, label):
    """`godmode state` into report godmode.states (with the catches it ended so far)."""
    if not S['godmode']: return None
    rec, text = p.cargo(f'godmode state ({label})', ['godmode', 'state'], r'^GODMODE (on|off)', capture=r'^GODMODE ', secs=8)
    line = next((l for l in rec['lines'] if re.match(r'GODMODE (on|off)', l)), None); m = GODMODE_ENDED.search(line or '')
    row = dict(label=label, line=line, catches_ended=int(m.group(1)) if m else None)
    p.report.setdefault('godmode', dict(asked=True, states=[])).setdefault('states', []).append(row); p.flush()
    return row


GROUNDZ = re.compile(r'^GROUNDZ (-?[\d.]+) (-?[\d.]+) (\S+)(?: (\S+))?', re.M)
GROUNDZ_BATCH = 16   # points per `groundz` line


def groundz_lines(text):
    """[(x, y, z or None, source)] of the mod's `GROUNDZ x y z source` answers."""
    out = []
    for x, y, z, src in GROUNDZ.findall(text or ''):
        try: zv = float(z)
        except ValueError: zv = None
        out.append((float(x), float(y), zv, src or ''))
    return out


def groundz(p, pts):
    """The terrain's height at each point (x, y) from the mod's `groundz X1 Y1;X2 Y2..` (mod lab line, no goto), in
    batches of GROUNDZ_BATCH: [(z or None, source)] in the points' order, or None when the mod does not answer it
    (refused, unknown: the drop survey is the fallback)."""
    got = []
    for i in range(0, len(pts), GROUNDZ_BATCH):
        part = pts[i:i + GROUNDZ_BATCH]
        verb = ['groundz'] + ';'.join(f'{x:.2f} {y:.2f}' for x, y in part).split(' ')
        rec, text = p.cargo(f'groundz {len(part)} point(s)', verb, r'^GROUNDZ ', bad=r'^GROUNDZ refused', capture=r'^GROUNDZ ', secs=8, settle=.3)
        if p.dry: got += [(150.0, 'dry')] * len(part); continue
        rows = groundz_lines(text)
        if rec['verdict'] != 'ok' or not rows: return None if not got else got + [(None, 'no answer')] * (len(pts) - len(got))
        for x, y in part:
            near = min(rows, key=lambda r: math.dist((x, y), r[:2]))
            got.append((near[2], near[3]) if math.dist((x, y), near[:2]) < .5 else (None, 'no answer'))
    return got


def ground(p):
    """The ground of every point: the mod's `groundz` in one batch (no goto: the porter's one goto is to his ring
    point), the cache first; when the mod does not answer groundz, the drop survey (`ground_survey`)."""
    p.watch_from = p.mark() if not p.dry else 0   # the death watch from here on
    area = re.findall(r'MAP area (\d+)', p.text()); p.state['area'] = area[-1] if area else ('<MAP area>' if p.dry else '0'); p.report['area'] = p.state['area']
    if S['survey'] == 'off' or not ground_by_groundz(p): return ground_survey(p)


def ground_by_groundz(p):
    """groundz for C, the stand-ins' spots (a spot more than SHOWCASE_RISE off C's ground or without a height: a new
    candidate in its slot, then beside a kept spot, up to SURVEY_TRIES rounds, else left out), the groups, the BT area,
    the viewpoints and the porter's ring point; heights cached (cached points are not asked again). Then the porter's
    one goto to his ring point. False (nothing moved) when the mod does not answer groundz."""
    lay = p.lay; C = lay['centre']; band = lay['band']; n = len(lay['spots'])
    cache = load_cache(S['ground_cache']) if not p.dry or os.environ.get('SHOWCASE_GROUND_CACHE') else load_cache('/nonexistent')
    points = cache['worlds'].setdefault(world_key(p.baseline, p.state['area']), [])
    def heights(pts):   # [(z, source)]: the cache's, the rest in one groundz batch; None when groundz is not answered
        out = [(cached(points, xy), 'cache') if S['survey'] == 'cache' else (None, '') for xy in pts]
        ask = [i for i, (z, _) in enumerate(out) if z is None]
        if ask:
            got = groundz(p, [pts[i] for i in ask])
            if got is None: return None
            for i, (z, src) in zip(ask, got):
                out[i] = (z, src)
                if z is not None and not p.dry: cache_add(points, pts[i][0], pts[i][1], z, 'groundz'); p.state['cache_new'] = p.state.get('cache_new', 0) + 1
        return out
    others = [g['at'][:2] for g in lay['groups']] + ([lay['btarea']['at'][:2]] if lay['btarea'] else []) + [v[:2] for v in lay['views']]
    first = heights([C, lay['porter']] + [list(s) for s in lay['spots']] + others)
    if first is None: p.report['groundz'] = 'not answered: the drop survey instead'; p.flush(); return False
    ground_c = first[0][0]
    if ground_c is None: p.report['groundz'] = 'no height at C: the drop survey instead'; p.flush(); return False
    p.state['ground_c'] = ground_c; p.report['ground_c'] = dict(height=ground_c, source=first[0][1]); p.report['ground_method'] = 'groundz'
    porter_z = first[1][0] if first[1][0] is not None else ground_c
    spot_h = first[2:2 + n]; rest = first[2 + n:]
    good = lambda z: z is not None and abs(z - ground_c) <= S['rise']
    rows = [dict(stand_in=i + 1, tries=[dict(asked=list(s), got=spot_h[i][0], source=spot_h[i][1])]) for i, s in enumerate(lay['spots'])]
    kept = {i: (list(s), spot_h[i][0]) for i, s in enumerate(lay['spots']) if good(spot_h[i][0])}
    for t in range(1, SURVEY_TRIES):
        bad = [i for i in range(n) if i not in kept]
        if not bad: break
        cands = {}
        for i in bad:   # once more in its slot, then beside a kept spot
            others_ = [v[0] for v in kept.values()] + [c for c in cands.values()]
            for _ in range(200):
                cand = list(ring_slot(i + 1, n, C, math.pi, band, p.rng)) if t == 1 or not kept else near_good(i, n, [v[0] for v in kept.values()], C, band, p.rng)
                if fits(cand, others_, lay['porter']): break
            cands[i] = cand
        hs = heights([cands[i] for i in bad])
        for i, (z, src) in zip(bad, hs or [(None, 'no answer')] * len(bad)):
            rows[i]['tries'].append(dict(asked=cands[i], got=z, source=src))
            if good(z): kept[i] = (cands[i], z)
    for r in rows: r['good'] = (r['stand_in'] - 1) in kept
    p.report['ground'] = rows
    dropped = [r['stand_in'] for r in rows if not r['good']]
    if dropped: p.report['ground_dropped'] = dict(stand_ins=dropped, why=f"no spot within {S['rise']:g} m of C's ground in {SURVEY_TRIES} tries (groundz)")
    order = sorted(kept); lay['spots'] = [kept[i][0] for i in order]; p.state['heights'] = [kept[i][1] for i in order]
    grows = []
    things = [('group', g) for g in lay['groups']] + ([('btarea', lay['btarea'])] if lay['btarea'] else []) + [('view', v) for v in lay['views']]
    for (what, thing), (z, src) in zip(things, rest):
        z = round(z if z is not None else ground_c, 2)
        if isinstance(thing, dict): thing['at'] = [thing['at'][0], thing['at'][1], z]
        else: thing[:] = [thing[0], thing[1], thing[2], z]
        grows.append(dict(what=what, kind=thing.get('kind') if isinstance(thing, dict) else None, height=z, source=src))
    p.report['ground_groups'] = grows
    if not p.dry and p.state.get('cache_new'): save_cache(S['ground_cache'], cache)
    # the porter: one goto, to his ring point just above its ground, facing C
    px, py = lay['porter']; p.asked = (px, py)
    for attempt in range(3):
        try: p.ride('goto', f'{px:.2f}', f'{py:.2f}', f'{porter_z + 1.0:.2f}', wait=0); break
        except Stop as e:
            if attempt == 2 or 'goto' not in str(e): raise
            p.sleep(2)
    here, _ = p.settled(); here = here or (px, py, porter_z); p.fps('alone')
    p.place('puppet.ride place facing C', here, heading(here, C))
    p.sleep(1); p.state['at'] = (None if p.dry else p.porter()) or here; p.state['base'] = p.state['at'][2]
    p.report['porter'] = p.state['at']; p.report['porter_heading'] = heading(here, C); p.report['layout'] = lay
    lay['widest_measured'] = round(max([math.dist(p.state['at'][:2], s) for s in lay['spots']] + [0.0]), 1); p.flush()
    send_all(p)   # the arenas and units stream while the stand-ins join
    return True


def ground_survey(p):
    """The fallback without groundz: the open ground, the drop survey (C, the ring, the groups' points, the BT area,
    the viewpoints; cached points are not surveyed again), the porter on his ring point facing C."""
    for attempt in range(3):
        try: p.ride('goto', *start_point(p.lay), wait=0); break
        except Stop as e:
            if attempt == 2 or 'goto' not in str(e): raise
            p.sleep(5)
    at, _ = p.settled(); p.report['porter'] = at; p.fps('alone')   # once he stands (no fixed wait)
    if not at: raise Stop('the porter\'s place could not be read (vehicles2_read rider)')
    area = re.findall(r'MAP area (\d+)', p.text()); p.state['area'] = area[-1] if area else ('<MAP area>' if p.dry else '0'); p.report['area'] = p.state['area']
    lay = p.lay; C = lay['centre']; base = at[2]; band = lay['band']; p.report['layout'] = lay; p.state['base'] = base
    ask = base + S['survey_lift']; ground_c = base; points = None; cache = None
    if S['survey'] != 'off':
        cache = load_cache(S['ground_cache']) if not p.dry or os.environ.get('SHOWCASE_GROUND_CACHE') else load_cache('/nonexistent')
        points = cache['worlds'].setdefault(world_key(p.baseline, p.state['area']), []); had = len(points)
        p.report['ground_cache'] = dict(path=S['ground_cache'], key=world_key(p.baseline, p.state['area']), points=had, mode=S['survey'])
        h, row = measure(p, C, ask, points); ground_c = h if h is not None and row.get('settled') else base; p.report['ground_c'] = dict(row, height=ground_c)
    p.state['ground_c'] = ground_c
    # the stand-ins' spots: kept only where he stood within SHOWCASE_RISE of C's ground
    heights, rows, kept, n = [], [], [], len(lay['spots'])
    for i, spot in enumerate(lay['spots']):
        if S['survey'] == 'off': kept.append(spot); heights.append(base); continue
        tries = []
        for t in range(SURVEY_TRIES):
            h, row = measure(p, spot, ask, points); row['try'] = t + 1; tries.append(row)
            if h is not None and judge(row, ground_c): break
            if t + 1 == SURVEY_TRIES: break
            others = kept + lay['spots'][i + 1:]; good = list(kept)   # the spots kept so far stood within SHOWCASE_RISE of C
            for _ in range(200):   # the next try: once more in the slot, then beside a spot whose ground was good
                cand = list(ring_slot(i + 1, n, C, math.pi, band, p.rng)) if t == 0 or not good else near_good(i, n, good, C, band, p.rng)
                if fits(cand, others, lay['porter']): break
            spot = cand
        best = next((r for r in tries if r.get('good')), None)
        if best: kept.append([round(best['got'][0], 2), round(best['got'][1], 2)]); heights.append(best['got'][2])
        rows.append(dict(stand_in=i + 1, tries=tries, kept=kept[-1] if best else None, height=heights[-1] if best else None, good=bool(best)))
        p.report['ground'] = rows; p.flush()
    dropped = [r['stand_in'] for r in rows if not r['good']]
    if dropped: p.report['ground_dropped'] = dict(stand_ins=dropped, why=f"no spot within {S['rise']:g} m of C's ground that he stood on in {SURVEY_TRIES} tries")
    lay['spots'] = kept; p.state['heights'] = heights
    # the groups' points, the BT area's centre, the viewpoints: one measure each, its height (C's when none was read)
    places = [('group', g) for g in lay['groups']] + ([('btarea', lay['btarea'])] if lay['btarea'] else []) + [('view', v) for v in lay['views']]
    grows = []
    for what, thing in places:
        xy = list(thing['at'][:2]) if isinstance(thing, dict) else list(thing[:2])
        h, row = (None, dict(asked=xy, off=True)) if S['survey'] == 'off' else measure(p, xy, ask, points)
        z = round(h if h is not None else ground_c, 2)
        if isinstance(thing, dict): thing['at'] = [xy[0], xy[1], z]
        else: thing[:] = [xy[0], xy[1], thing[2], z]   # a viewpoint: x, y, degrees, height
        grows.append(dict(what=what, kind=thing.get('kind') if isinstance(thing, dict) else None, at=xy, height=z, measured=h is not None,
                          **{k: row[k] for k in ('lifted', 'cached', 'refused') if k in row}))
    p.report['ground_groups'] = grows; p.flush()
    if points is not None:
        tries_all = [t for r in rows for t in r['tries']] + grows
        p.report['ground_cache'].update(used=sum(1 for t in tries_all if t.get('cached')) + bool(p.report['ground_c'].get('cached')),
                                        surveyed=sum(1 for t in tries_all if not t.get('cached')) + (not p.report['ground_c'].get('cached')))
        if not p.dry and p.state.get('cache_new'): save_cache(S['ground_cache'], cache)
    # the porter to his ring point, facing C (asked just above its cached ground: no drop)
    px, py = lay['porter']; hp = cached(points, (px, py)) if points else None
    if p.goto('the porter to his ring point', px, py, hp + 1.0 if hp is not None else base + S['survey_lift']): here, _ = p.settled()
    else: here = None
    here = here or at
    p.place('puppet.ride place facing C', here, heading(here, C))
    p.sleep(1); p.state['at'] = (None if p.dry else p.porter()) or here; p.report['porter'] = p.state['at']; p.report['porter_heading'] = heading(here, C)
    lay['widest_measured'] = round(max([math.dist(p.state['at'][:2], s) for s in lay['spots']] + [0.0]), 1); p.flush()
    send_all(p)   # the arenas and units stream while the stand-ins join


def start_swarm(p, line, out, gear):
    """Start one coop-swarm with GEAR's flags (gear True); without them when they were refused before."""
    if not gear:
        flags = GEAR['swarm']; i = line.index(flags[0]) if flags[0] in line else len(line); line = line[:i]   # the gear flags are last
    proc = subprocess.Popen(line, stdout=out.open('w'), stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, cwd='/mnt/c', start_new_session=True)
    p.procs.append(proc); return proc


def crowd_step(p):
    n = len(p.lay['spots']); at = p.state['at'] or p.porter()
    if not n: return p.skip('stand-ins', 'SHOWCASE_SAMS is 0' if not S['sams'] else 'no ring spot had usable ground (report ground)')
    if not at: raise Stop('no place of the porter for the crowd')
    if not p.state.get('area'): p.state['area'] = '<MAP area>' if p.dry else (re.findall(r'MAP area (\d+)', p.text()) or ['0'])[-1]
    exe = Path(p.W) / 'mod/build/coop-swarm.exe' if not p.dry else Path('<mod>/mod/build/coop-swarm.exe')
    stop = p.EV / f'swarm-{p.run_tag}.stop'
    offset = p.mark() if not p.dry else 0
    if not p.dry and not exe.is_file(): return p.record('stand-ins', str(exe), [], 'skipped', why=f'{exe} is not built (make all)')
    if not p.dry: stop.unlink(missing_ok=True); p.stops.append(stop)
    stop_arg = '<evidence>/' + stop.name if p.dry else p.win(stop); relay = f'127.0.0.1:{RPORT}'
    extra = swarm_gear(S['weapon']) if S['gear'] else []
    lines, longest = [], 0.0
    C = p.lay['centre']; heights = p.state.get('heights') or [at[2]] * n
    spots = [(s[0], s[1], heights[i]) for i, s in enumerate(p.lay['spots'])]
    for i, (x, y, h) in enumerate(spots):
        _, _, metres = walk((x, y), C); longest = max(longest, metres / WALK_V)
        rp = p.EV / f'swarm-{p.run_tag}-{i + 1}.replay'
        if not p.dry: rp.write_text(replay_text(metres))
        lines.append(ring_swarm_line(exe, (x, y), h, C, p.state['area'], 5001 + i, relay, p.key, '<evidence>/' + rp.name if p.dry else p.win(rp), stop_arg, extra))
    p.report['crowd'] = dict(sams=n, layout='ring', spots=[list(s) for s in spots], facing=f'C {C}', walk=dict(radius=WALK_R, speed=WALK_V, longest_s=round(longest, 1)))
    gear = dict(asked=bool(extra), flags=list(extra), refused=False, retried=[])
    p.report['crowd']['gear'] = gear
    if p.dry:
        for i, line in enumerate(lines): print('  $ ' + ' '.join(map(str, line)) + f'   > <evidence>/swarm-{p.run_tag}-{i + 1}.log')
        if extra: print(f'  (a coop-swarm that stops at once on an unknown option is started again without {" ".join(extra)})')
    else:
        use = bool(extra); procs = []
        for i, line in enumerate(lines):
            out = p.EV / f'swarm-{p.run_tag}-{i + 1}.log'; procs.append((start_swarm(p, line, out, use), line, out))
            if i == 0 and use:   # the first one tells whether coop-swarm knows the gear flags
                time.sleep(1.5)
                if procs[0][0].poll() is not None and gear_refused(out.read_text(errors='replace')):
                    use = False; gear['refused'] = True; gear['said'] = out.read_text(errors='replace').strip().splitlines()[:3]
                    procs[0] = (start_swarm(p, line, out, False), line, out); gear['retried'].append(1)
        if extra:
            time.sleep(1)
            for i, (proc, line, out) in enumerate(procs):
                if proc.poll() is not None and gear_refused(out.read_text(errors='replace')) and (i + 1) not in gear['retried']:
                    gear['refused'] = True; start_swarm(p, line, out, False); gear['retried'].append(i + 1)
        gear['used'] = bool(extra) and not gear['refused']; p.flush()
    p.state['crowd_wait'] = dict(offset=offset, n=n, longest=longest, extra=extra, started=time.time()); p.fps('crowd and spawns')
    if 'spawns' in p.selected:   # the stand-ins walk to their spots while the groups spawn
        print(f'[crowd] {n} stand-ins started; shown and dressed are read after the spawns', flush=True); return
    crowd_shown(p)


def crowd_shown(p):
    """Once: every stand-in shown (OTHERS ... shown N, read from the crowd's start), their walks done, what they wore."""
    w = p.state.pop('crowd_wait', None)
    if not w: return
    n, longest, extra, gear = w['n'], w['longest'], w['extra'], p.report['crowd']['gear']
    rec, text = p.observe(f'{n} stand-ins shown', 150 if S['pictures'] else 15, r'^OTHERS near', until=rf'^OTHERS near \d+ connected \d+ bodies made \d+ shown {n}\b', offset=w['offset'], stop=False)
    shown = [int(v) for v in SAMS_COUNTED.findall(text)]; p.report['crowd']['shown'] = max(shown) if shown else 0
    left = max(8.0, math.ceil(longest) + 3) - (0 if p.dry else time.time() - w['started'])
    if left > 0: p.sleep(round(left, 1))
    if not p.dry and extra:
        got = [dressed(_read(p.EV / f'swarm-{p.run_tag}-{i + 1}.log')) for i in range(n)]
        gear['dressed'] = [list(d) for d in got if d]; gear['undressed'] = [5001 + i for i, d in enumerate(got) if not d]
    record_gear(p, 'after the crowd')


def record_gear(p, when):
    """The mod's gear and stack lines so far and this run's fault records, into `gear_log`."""
    if p.dry: print(f'  (gear lines of the mod log {when}: GEAR player N plan, STACK player N, STACK slow, porter without a weapon)'); return
    row = gear_log(p.text()); row.update(when=when, faults=p.faults(), weapon_setting=S['weapon'] if S['gear'] else 'off')
    p.report['gear_log'] = row; p.flush()


def send_group(p, g, what=None):
    """One `spawn` line, read until its answer (`SPAWNREG queued group K` or a refusal); a refused `hold?` (or a behaviour
    given implicitly) is sent again at once with roam. The group's dict gets sent, key and sent_at, or state refused."""
    what = what or f"spawn {g['kind']} x{g['count']} {g['behaviour']}"
    def send(label):
        rec, text = p.cargo(label, spawn_verb(g), r'^SPAWNREG (queued group \d+|(spawn \w+ )?refused)', bad=r'^SPAWNREG (spawn \w+ )?refused',
                            capture=r'^SPAWNREG (queued|spawn|refused)', secs=10, settle=.1)
        g['sent'] = ' '.join(map(str, spawn_verb(g))); return rec, text
    rec, text = send(what)
    if p.dry: g.update(state='dry', sent_at=time.time()); return g
    key = queued_key(text)
    if key is None and g.get('prefer') and g['behaviour'] != 'roam' and re.search(r'cannot ' + g['behaviour'], refusal(text) or ''):
        g['fell_back'] = f"{g['behaviour']} refused: {refusal(text)}"; g['behaviour'] = 'roam'   # the mod does not take it yet
        rec, text = send(what.replace(' hold', '') + ' roam (the mod refused hold)'); key = queued_key(text)
    if key is None:
        g.update(state='refused', why=refusal(text) or f"no answer to the spawn line ({rec['verdict']})"); print(f"[spawns] {summary_line(g)}", flush=True)
    else: g.update(key=key, state='queued', sent_at=time.time())
    return g


def wait_groups(p, groups, waits=None, poll=2.0, on_row=None):
    """`spawned` every `poll` s for every sent group together until each is alive, refused or gone, or its own wait
    (from its sending; FAMILY_WAIT or SHOWCASE_GROUP_WAIT) ran out (timed_out). on_row(g) after each poll's update.
    Each group's state, alive, members, why and waited_s are kept on its dict; a line is printed as each settles."""
    pending = [g for g in groups if g.get('key') is not None and g.get('state') in ('queued', 'placing')]
    if p.dry:
        p.spawned('spawned (every group sent, until each is alive, refused or gone)'); return
    while pending:
        rows = p.spawned(f'spawned ({len(pending)} group(s) still queued or placing)')
        now = time.time()
        for g in list(pending):
            r = rows.get(g['key'])
            if r: g.update(state=r['state'], alive=r['alive'], members=r['members'], why=r['why'])
            g['waited_s'] = round(now - g['sent_at'], 1)
            wait = (waits or {}).get(id(g)); wait = group_wait(g, p.kinds) if wait is None else wait
            if g['state'] not in ('queued', 'placing') or now - g['sent_at'] > wait:
                if g['state'] in ('queued', 'placing'): g['timed_out'] = True
                pending.remove(g); print(f"[spawns] {summary_line(g)}", flush=True)
        if on_row: on_row()
        p.flush()
        if pending: time.sleep(poll)


def place_group(p, g, what=None, wait=None):
    """One group sent and waited for (the BT area; the tests)."""
    send_group(p, g, what)
    wait_groups(p, [g], {id(g): wait} if wait is not None else None)
    return g


def btarea_lab(p, row):
    """The lab line `btarea X Y Z R` (the registry's refused or gone)."""
    area = p.lay['btarea']; x, y, z = area['at']
    rec, _ = p.cargo('btarea (lab line)', ['btarea', f'{x:.2f}', f'{y:.2f}', f'{z:.2f}', f"{area['radius']:g}"], r'^BTAREA rain placed', bad=r'^BTAREA refused', capture=r'^BTAREA ', secs=12)
    row.update(via='lab', lab_verdict=rec['verdict'], lab_lines=rec['lines'][:4]); p.state['btarea_lab'] = rec['verdict'] in ('ok', 'dry')


def send_all(p):
    """`godmode on`, the BT area, then every group's `spawn` line at once (the mod loads them side by side); the end
    of the ground step, so the arenas stream while the stand-ins join."""
    if 'spawns' not in getattr(p, 'selected', ()) or p.state.get('sent_all'): return
    p.state['sent_all'] = True; t0 = time.time()
    if S['godmode']:   # besides lab_godmode: on now; 'already on' (lab_godmode had it) is fine
        rec, text = p.cargo('godmode on', ['godmode', 'on'], r'^GODMODE (on|refused: already on)', bad=r'^GODMODE (refused: (?!already on)|unavailable)', capture=r'^GODMODE ', secs=8, settle=.1)
        p.report['godmode'] = dict(asked=True, on=[l for l in rec['lines'] if l.startswith('GODMODE')][:3], verdict=rec['verdict'], states=[],
                                   already=bool(re.search(r'^GODMODE refused: already on', text, re.M))); p.flush()
    p.report['kinds_from'] = p.kinds_from
    area = p.lay['btarea']; row = None
    if area and S['btarea'] != 'off':
        row = dict(at=area['at'], radius=area['radius'], mode=S['btarea'])
        if S['btarea'] == 'spawn':
            g = dict(kind='btarea', count=1, behaviour='roam', spread=area['radius'], at=area['at']); send_group(p, g, "spawn btarea (the BT groups' rain)")
            row.update(via='spawn', group=g); p.state['btarea_group'] = g
            if g.get('state') == 'refused': btarea_lab(p, row)
        else: btarea_lab(p, row)
    p.report['btarea'] = row or dict(asked=bool(area), mode=S['btarea'], skipped=True)
    p.report['groups'] = p.lay['groups']
    for g in p.lay['groups']: send_group(p, g)
    p.state['sent_s'] = round(time.time() - t0, 1); p.flush()


def spawns(p):
    """Every group waited for together (sent at the end of the ground step); `scenefog off` once a boss is alive and
    after the last group; the BT area's lab line if the registry's was refused or gone; `godmode state`."""
    send_all(p)
    area_g = p.state.get('btarea_group'); groups = ([area_g] if area_g else []) + p.lay['groups']
    def fog():
        if not p.state.get('fog_sent') and any(p.kinds.get(g['kind'], {}).get('family') == 'boss' and g.get('state') in ('alive', 'dry') for g in p.lay['groups']):
            scenefog(p, 'the first boss alive')
    wait_groups(p, groups, on_row=fog)
    if p.dry: fog()
    row = p.report.get('btarea') or {}
    if area_g:
        row.update(state=area_g.get('state'), key=area_g.get('key'), why=area_g.get('why')); row.pop('group', None)
        if area_g.get('state') in ('refused', 'gone'): btarea_lab(p, row)
    scenefog(p, 'after the last group')   # each placed fight gets the flag while it fights: the later ones too
    godmode_state(p, 'after the spawns')


def scenefog(p, label):
    """SHOWCASE_FOG off (default): `scenefog off`, the placed fights' fog and rain cleared (about 40 m of sight became clear sky). on: nothing sent."""
    if S['fog'] != 'off': return
    rec, _ = p.cargo(f'scenefog off ({label})', ['scenefog', 'off'], r'^SCENEFOG off', bad=r'^SCENEFOG refused', capture=r'^SCENEFOG ', secs=8)
    p.state['fog_sent'] = True; p.report.setdefault('scenefog', []).append(dict(label=label, verdict=rec['verdict'], lines=rec['lines'][:2])); p.flush()


def _read(path):
    try: return Path(path).read_text(errors='replace')
    except OSError: return None


def refresh(p, label):
    """A `spawned` with every group's line: each group's state brought up to date; {key: row}."""
    rows = p.spawned(f'spawned ({label})')
    for g in p.lay['groups']:
        r = rows.get(g.get('key'))
        if r: g.update(state=r['state'], alive=r['alive'], members=r['members'], why=r['why'])
    return rows


def summary(p):
    """A last `spawned` and one line per group (and the BT area)."""
    refresh(p, 'the summary')
    lines = [summary_line(g) for g in p.lay['groups']]
    b = p.report.get('btarea') or {}
    if b and not b.get('skipped'):
        lines.insert(0, f"btarea r {b['radius']:g} via {b.get('via')}: {b.get('state') or b.get('lab_verdict')}" + (f" ({b['why']})" if b.get('why') else ''))
    p.report['summary'] = lines; p.flush()
    for l in lines: print(f'[summary] {l}', flush=True)


def close_photo(p):
    """After `Photo Mode off (F8)`: the UI page read until it is not Photo Mode's (F8 off answered ok, Photo
    Mode stayed open and every goto after it was refused); still open: F8 once more, then Esc. report ui_after_photo."""
    tries = []
    for extra in ([], ['key F8 200', 'wait 2000'], ['key ESC 200', 'wait 2000']):
        if extra: p.pad('Photo Mode still open: ' + extra[0].split()[1], *extra, stop=False)
        state = p.ui_state(); tries.append(state)
        if not PHOTO_OPEN.search(state or ''): break
    p.report['ui_after_photo'] = dict(closed=not PHOTO_OPEN.search(tries[-1] or ''), reads=tries); p.flush()
    return p.report['ui_after_photo']['closed']


def pictures(p):
    crowd_shown(p)   # the stand-ins walked while the groups spawned: shown and dressed read now
    if not S['pictures']:
        p.skip('pictures', 'SHOWCASE_PICTURES=0'); p.fps('scene'); return summary(p)
    pics = p.report.setdefault('pictures', [])
    def shot(name):
        if p.over(f'before picture {name}'): return False
        p.shot(name); pics.append(str(p.EV / f'{p.run_tag}-{name}.png')); p.flush(); return True
    def pad(what, *lines): p.pad(what, *lines, stop=False)
    at = p.state['at'] or p.porter(); C = p.lay['centre']; face = heading(at, C)
    taken = shot('behind')
    if taken:   # the wide one: Photo Mode pulled back and up from behind the porter
        pad('Photo Mode on (F8)', 'key F8 200', 'wait 2500'); pad('Photo Mode menu hidden (middle mouse)', 'click M', 'wait 800')
        p.shot('photo'); pics.append(str(p.EV / f'{p.run_tag}-photo.png'))
        pad('Photo Mode camera back and up', *S['photo']); p.shot('photo2'); pics.append(str(p.EV / f'{p.run_tag}-photo2.png'))
        pad('Photo Mode off (F8)', 'key F8 200', 'wait 2000'); close_photo(p)
    for x, y, deg, z in p.lay['views']:   # from outside the ring, facing C
        if not taken: break
        if not p.goto(f'viewpoint {deg:g} degrees', x, y, z + 1.0):   # refused twice: this view is skipped
            p.report.setdefault('views_skipped', []).append(dict(degrees=deg, why='goto refused twice', ui=p.ui_state())); p.flush(); continue
        here, _ = p.settled(); here = here or (x, y, z)
        p.place(f'viewpoint {deg:g}: facing C', here, heading(here, C)); p.sleep(1)
        taken = shot(f'view{deg:g}')
    if p.lay['views']:   # back on his ring point, facing C
        if p.goto('the porter back to his ring point', at[0], at[1], at[2] + 1.0): p.settled()
        p.place('puppet.ride place facing C again', at, face); p.sleep(1)
    record_gear(p, 'after the pictures'); p.fps('scene')
    summary(p)


def hold(p):
    """SHOWCASE_HOLD: no input; the scene kept up for the player to play and take pictures until the time is up
    or the stop file appears: puppet.ride off (the game's own control), `spawned`, Game Over and godmode state every
    HOLD_CENSUS s. A death in the hold is recorded at its end and the copy stopped instead of the cleanup."""
    timing_line(p); p.fps_report(); p.fps('hold')
    if not S['hold']: return p.skip('hold', 'SHOWCASE_HOLD is 0')
    stop = p.EV / f'showcase-{p.tag}.stop'
    p.command('puppet.ride off (the porter is the player\'s)', 'puppet.ride', ['off'], r'RIDE command', capture=r'^RIDE ', secs=10, stop=False)
    print(f'[hold] the scene is up for {S["hold"]} s: play it with your own keyboard and mouse (click the game window); end it early with: touch {stop}', flush=True)
    if S['gear'] and S['weapon'] != 'off':
        print(f"[hold] move the stand-ins' guns live (stamp-guarded puppet.gear, with this session's exports): cd {p.DS} && "
              f"python3 -B {p.TOOLS / 'ds.py'} 0 {p.run_tag} cmd puppet.gear weapon holster   (or: weapon hand)", flush=True)
    p.report['hold'] = dict(seconds=S['hold'], stop_file=str(stop), began=round(time.time(), 1), censuses=0); p.flush()
    if p.dry: refresh(p, 'during the hold (every 60 s)'); p.over('during the hold'); godmode_state(p, 'during the hold'); return
    p.holding = True; began = p.mark()
    stop.unlink(missing_ok=True); end = time.time() + S['hold']; nxt = time.time() + HOLD_CENSUS
    while time.time() < end and not stop.exists():
        if not p.alive(): raise Stop('the game exited during the hold')
        if time.time() >= nxt:
            nxt = time.time() + HOLD_CENSUS; rows = refresh(p, 'during the hold'); p.report['hold']['censuses'] += 1
            p.report['hold']['last'] = {str(k): f"{r['kind']} {r['state']} {r['alive']}/{r['members']}" for k, r in rows.items()}
            p.over('during the hold'); godmode_state(p, 'during the hold')
        time.sleep(2)
    p.report['hold'].update(ended=round(time.time(), 1), by='stop file' if stop.exists() else 'time'); record_gear(p, 'after the hold')
    p.holding = False; sign = death_sign(p.text(began))
    if sign:   # the copy is stopped instead of a cleanup in a world that may have changed
        p.report['hold']['died'] = sign; p.report['porter_died'] = dict(step='hold', line=sign); p.flush()
        raise Stop(f'the porter died during the hold: {sign}')
    p.watch_from = p.mark()


def cleanup(p):
    p.fps_report()
    p.cargo('despawn all', ['despawn', 'all'], r'^SPAWNREG \d+ group\(s\) to release', capture=r'^SPAWNREG ', secs=10)
    for _ in range(1 if p.dry else 20):
        rows = p.spawned('spawned: everything given back?')
        live = [k for k, r in rows.items() if r['state'] in SPAWN_LIVE]
        p.report['released'] = dict(live=live, rows=len(rows))
        if p.dry or not live: break
        time.sleep(3)
    if p.state.get('btarea_lab'): p.cargo('btarea_drop', ['btarea_drop'], r'^BTAREA drop', capture=r'^BTAREA ', secs=10)
    p.flush(); p.partner_stop()


def timed(name, fn):
    """A step that logs its own time (`[timing] NAME S s`, report timing); the ground's also the launch's."""
    def run(p):
        t0 = time.time(); timing = p.report.setdefault('timing', {})
        if name == 'ground' and getattr(p, 'launched_at', 0): timing['launch'] = round(t0 - p.launched_at, 1)
        try: return fn(p)
        finally:
            timing[name] = round(time.time() - t0, 1); p.flush()
            print(f'[timing] {name} {timing[name]:g} s', flush=True)
    return run


def timing_line(p):
    """`[timing] launch .., ground .., crowd .., spawns .., pictures .., total ..` (launch to the scene up, before the hold)."""
    t = p.report.get('timing', {}); parts = [k for k in ('launch', 'ground', 'crowd', 'spawns', 'pictures') if k in t]
    t['total'] = round(sum(t[k] for k in parts), 1); p.flush()
    line = '[timing] ' + ', '.join(f'{k} {t[k]:g} s' for k in parts + ['total'])
    print(line, flush=True); return line


STEPS = [('ground', 'native', "group play on openstrand-server; groundz for every point (else the drop survey), the porter's one goto to his ring point facing C; godmode on, the BT area and every group's spawn line sent", ground),
         ('crowd', 'native', 'SHOWCASE_SAMS stand-ins on the ring facing C, gear, cases and guns (they walk while the groups spawn)', crowd_step),
         ('spawns', 'native', 'spawned for every group together until each is alive, refused or gone; scenefog off', spawns),
         ('pictures', 'input', 'stand-ins shown; behind the porter, Photo Mode wide, each viewpoint; frame rate; the summary line per group', pictures),
         ('hold', 'native', "SHOWCASE_HOLD: the porter the player's, spawned each minute, until the stop file or the time", hold),
         ('cleanup', 'native', 'despawn all, spawned until nothing is live, btarea_drop (lab line), stand-ins stopped', cleanup)]
STEPS = [(name, kind, summary_, timed(name, fn)) for name, kind, summary_, fn in STEPS]


def config(selected):
    c = group_config(PROBE.token, PROBE.key, PROBE.online, S['tags'])
    import kitenv
    cpp = _read(Path(kitenv.W) / 'mod/config.cpp'); known = mod_keys(cpp)
    if S['gear']:
        keys, left = gear_config(known, S['weapon'], lab_carry=cpp is None or not cpp.strip() or 'OthersCarryLabMax' in cpp)
        c.update(keys)
        if left: print(f'probe showcase: the mod does not know {left}: left out of mod.json', file=sys.stderr)
    if S['godmode']:
        if known is None or 'lab_godmode' in known: c['lab_godmode'] = True
        else: print('probe showcase: the mod does not know lab_godmode: left out of mod.json (godmode on is still sent)', file=sys.stderr)
    if not PROBE.dry:   # the partner link's sharing switches go too (bodyperf_probe.py's configure)
        from probekit import LAB
        c.update({k: None for k in json.loads((LAB / 's0/redirect-data/mod/mod.json').read_text()) if k.startswith('share_')})
    return c
PROBE = Showcase('showcase', __doc__, STEPS, 'ep3-28h', config)
if __name__ == '__main__': raise SystemExit(PROBE.main())
