#!/usr/bin/env python3
"""Read-only A5 observation probe for nonempty hunter tar and crowd records during a natural BT hunt/grab.

Reuses the existing BT grab/hunt scenario (ep3-28h baseline, BT area 668 252 175, timed non-saved rain 900, bt.py
active-area/gazer poll, walkto.py into lod-2 gazers) and triggers read-only game-thread snapshots on the pinned state
transitions:
  1. hunt_attached: HANDSWATCH reports HunterManager+0x140 != 0 (`attached 0x[1-9a-f]+`)
  2. caught:        VITALS reports `VITALS known=1 dead=0 caught=1`
  3. released/dead: VITALS returns to `caught=0` (and `attached 0x0`) or `dead=1`

At each transition the probe sends only read-only A5/BT commands (`huntertar`, `btprobe list`, `handswatch on/off`,
optional `unitcensus json lines=2000`) and read-only process readers (`bt.py`, `group_play_read.py entitydump`), with no
force/hide/godmode/huntnear calls, no gameplay writes, and no new memory offsets. The summary carries the two A5 verdicts:
`active_capture_proven` (the hunt attached, the manager's activeArea weak pointer resolves to the `hands` crowd entity,
and the crowd list is nonempty) and `ownership_proven` (a manager tar row is the crowd component's own TarRecord at
+0x288, with the owning component in `owned_tar_rows`). Runs on one disposable copy (s0)
under probekit's standard save redirection, save comparison, slot verification, clean mod.json restore, ep1 restore,
and the lab proxy's enforced network policy.

Usage:
  dskit probe huntertar TAG [--steps area,baseline,hunt] [--dry]
  dskit probe huntertar --list
"""
import json
import math
import os
import re
import subprocess
import sys
import time
from probekit import Probe, Stop

DEFAULT_BT_AT = (668.0, 252.0, 175.0)
HUNTERTAR_CAPTURE = r'^HUNTERTAR '
HUNTERTAR_EXPECT = r'^HUNTERTAR (gazer |refused: )'
HUNTERTAR_BAD = r'^HUNTERTAR refused:'
BTPROBE_CAPTURE = r'^BTPROBE '
BTPROBE_EXPECT = r'^BTPROBE row=end\b'
BTPROBE_BAD = r'^BTPROBE (refused:|row=say\b.*ok=0)'
UNITCENSUS_CAPTURE = r'^UNITCENSUS\b'

RE_ATTACHED = re.compile(r'^HANDSWATCH state: .* attached 0x([1-9a-fA-F][0-9a-fA-F]*)\b', re.M)
RE_DETACHED = re.compile(r'^HANDSWATCH state: .* attached 0x0\b', re.M)
RE_HUNTING_GAZER = re.compile(r'^HANDSWATCH hunting gazer (0x[0-9a-fA-F]+) at (\d+) m \(state (\d+)\)', re.M)
RE_CAUGHT = re.compile(r'VITALS known=1 dead=0 caught=1\b')
RE_FREE = re.compile(r'VITALS known=1 dead=0 caught=0\b')
RE_DEAD = re.compile(r'VITALS known=1 dead=1\b')
RE_REST = re.compile(r'^REST this porter (.*)$', re.M)
RE_CROUCH = re.compile(r'^VITALS known=1 dead=\d caught=\d crouch=(\d)', re.M)
RE_BT_ACTIVE = re.compile(r'^active areas (\d+)', re.M)
RE_BT_LIVE = re.compile(r'^live gazers (\d+)', re.M)
RE_BT_GAZER = re.compile(
    r'^\s*gazer ([0-9a-fA-F]+) lod (\d+) at (-?[\d.]+),(-?[\d.]+),(-?[\d.]+) flags ([0-9a-fA-F]+) life (-?[\d.]+) uuid (\S+)',
    re.M,
)
RE_BT_HUNTER = re.compile(r'^hunter manager ([0-9a-fA-F]+) crowd ([0-9a-fA-F]+)', re.M)
RE_BT_CATCHER = re.compile(r'^\s*catcher record (\d+) type (\d+) active (\d+) life (-?[\d.]+)', re.M)

RE_HT_MANAGER = re.compile(
    r'^HUNTERTAR manager=(0x[0-9a-fA-F]+) class=(\S+) hands=(-?\d+) strength=(\S+) level=(\S+) '
    r'grab=(\d+) activeArea=(0x[0-9a-fA-F]+)(?: \((unknown)\))? gold=(\d+)'
)
RE_HT_LIST = re.compile(r'^HUNTERTAR (tars|crowds) (\S+) count=(-?\d+) read=(\d+)')
RE_HT_TAR = re.compile(
    r'^HUNTERTAR tar (\d+) pos=(-?[\d.eE+-]+),(-?[\d.eE+-]+),(-?[\d.eE+-]+) '
    r'radius=(-?[\d.eE+-]+) height=(-?[\d.eE+-]+)'
)
RE_HT_CROWD = re.compile(
    r'^HUNTERTAR crowd (\d+) comp=(0x[0-9a-fA-F]+) vtable=(0x[0-9a-fA-F]+) class=(\S+) '
    r'local=([01])(?: \((unknown)\))? complete=([01]) target=(0x[0-9a-fA-F]+) '
    r'actorbits=([01]) noactor=([01]) kind=(\d+) kindname=(\S+) '
    r'state=(\d+) flag=(\d+) members=(-?\d+) '
    r'centre=(-?[\d.eE+-]+),(-?[\d.eE+-]+),(-?[\d.eE+-]+) radius=(-?[\d.eE+-]+) '
    r'tarpos=(-?[\d.eE+-]+),(-?[\d.eE+-]+),(-?[\d.eE+-]+) tarradius=(-?[\d.eE+-]+) tarheight=(-?[\d.eE+-]+)'
)
TARGET_ACTOR_MASK = 0x1FE000
CROWD_KINDS = ('normal', 'blocker', 'gold', 'catcher', 'hideo')
RE_HT_GAZER = re.compile(
    r'^HUNTERTAR gazer manager=(0x[0-9a-fA-F]+) voidout=(0x[0-9a-fA-F]+) concentration=(\S+)'
)
NO_ACTOR = 0x1FFFFF
AREA_WEAK_BIAS = 0x20


def target_has_actor_bits(target):
    """The game's own test on the crowd target (0x29d925b: test dword [comp+0x140], 0x1fe000).

    Zero and any other id without those bits means no target (the crowd follows the local player). NoActor (0x1fffff)
    also has the bits set, so this is not the NoActor test; the probe reports both separately. Comparing with NoActor
    alone wrongly called the live target 0 an actor.
    """
    return (int(target) & TARGET_ACTOR_MASK) != 0


def _point(name, default, env):
    raw = env.get(name, default).replace(',', ' ').split()
    if len(raw) != 3:
        raise ValueError(f'{name}: expected three numbers "X Y Z"')
    vals = tuple(float(v) for v in raw)
    if not all(math.isfinite(v) for v in vals):
        raise ValueError(f'{name}: coordinates must be finite')
    return vals


def _num(name, default, lo, hi, env, cast=float):
    try:
        val = cast(env.get(name, str(default)))
    except ValueError as err:
        raise ValueError(f'{name}: expected a number') from err
    if not (lo <= val <= hi):
        raise ValueError(f'{name}: {val} outside {lo}..{hi}')
    return val


def _flag(name, default, env):
    raw = env.get(name, default).strip()
    if raw not in ('0', '1'):
        raise ValueError(f'{name}: expected 0 or 1 (got {raw!r})')
    return raw == '1'


def options(env=os.environ):
    """Validate and return every bounded option of the A5 observation probe."""
    return dict(
        bt_at=_point('HUNTERTAR_BT_AT', ' '.join(f'{v:g}' for v in DEFAULT_BT_AT), env),
        arrive_s=_num('HUNTERTAR_ARRIVE_S', 15.0, 0.0, 120.0, env, float),
        rain_s=_num('HUNTERTAR_RAIN_S', 900, 60, 1800, env, int),
        bt_wait=_num('HUNTERTAR_BT_WAIT', 90.0, 5.0, 300.0, env, float),
        catch_seconds=_num('HUNTERTAR_CATCH_SECONDS', 600.0, 30.0, 1200.0, env, float),
        max_walks=_num('HUNTERTAR_MAX_WALKS', 12, 1, 30, env, int),
        walk_secs=_num('HUNTERTAR_WALK_SECS', 120.0, 10.0, 240.0, env, float),
        burst_samples=_num('HUNTERTAR_BURST_SAMPLES', 3, 1, 10, env, int),
        burst_period=_num('HUNTERTAR_BURST_PERIOD', 2.0, 0.5, 10.0, env, float),
        post_wait=_num('HUNTERTAR_POST_WAIT', 60.0, 5.0, 180.0, env, float),
        read_secs=_num('HUNTERTAR_READ_SECS', 8.0, 2.0, 30.0, env, float),
        entity_dump=_flag('HUNTERTAR_ENTITY_DUMP', '1', env),
        unitcensus=_flag('HUNTERTAR_UNITCENSUS', '1', env),
    )


O = options({})


def parse_bt(text):
    """Parse bt.py output into structured counts, lod-2 gazers, catcher records, and hunter manager weak link."""
    active = RE_BT_ACTIVE.search(text or '')
    live = RE_BT_LIVE.search(text or '')
    hunter = RE_BT_HUNTER.search(text or '')
    gazers = []
    for m in RE_BT_GAZER.finditer(text or ''):
        gazers.append(dict(
            id=int(m.group(1), 16),
            lod=int(m.group(2)),
            pos=[float(m.group(3)), float(m.group(4)), float(m.group(5))],
            flags=int(m.group(6), 16),
            life=float(m.group(7)),
            uuid=m.group(8),
        ))
    catchers = [
        dict(index=int(m.group(1)), type=int(m.group(2)), active=bool(int(m.group(3))), life=float(m.group(4)))
        for m in RE_BT_CATCHER.finditer(text or '')
    ]
    return dict(
        active_areas=int(active.group(1)) if active else 0,
        live_gazers=int(live.group(1)) if live else 0,
        gazers=gazers,
        lod2_gazers=[g for g in gazers if g['lod'] == 2],
        catchers=catchers,
        hunter_manager=hex(int(hunter.group(1), 16)) if hunter else None,
        hunter_crowd=hex(int(hunter.group(2), 16)) if hunter else None,
    )


def parse_huntertar(lines):
    """Parse HUNTERTAR lines emitted by Runtime::runHunterTar into a structured snapshot."""
    out = dict(
        refused=None,
        manager=None,
        manager_class=None,
        hands=None,
        strength=None,
        level=None,
        grab=None,
        active_area=None,
        active_area_known=False,
        gold=None,
        tar_status=None,
        tar_count=None,
        tar_read=0,
        tars=[],
        crowd_status=None,
        crowd_count=None,
        crowd_read=0,
        crowds=[],
        gazer=None,
        gazer_unknown=False,
        unknown=[],
    )
    for line in lines:
        if line.startswith('HUNTERTAR refused:'):
            out['refused'] = line[len('HUNTERTAR refused:'):].strip()
            continue
        if line.startswith('HUNTERTAR unknown:'):
            out['unknown'].append(line[len('HUNTERTAR unknown:'):].strip())
            continue
        if line.strip() == 'HUNTERTAR gazer manager/fields unknown':
            out['gazer_unknown'] = True
            continue
        m = RE_HT_MANAGER.match(line)
        if m:
            out.update(
                manager=m.group(1).lower(),
                manager_class=m.group(2),
                hands=int(m.group(3)),
                strength=float(m.group(4)),
                level=float(m.group(5)),
                grab=int(m.group(6)),
                active_area=m.group(7).lower(),
                active_area_known=m.group(8) is None,
                gold=int(m.group(9)),
            )
            continue
        m = RE_HT_LIST.match(line)
        if m:
            kind, status, count, read = m.group(1), m.group(2), int(m.group(3)), int(m.group(4))
            if kind == 'tars':
                out.update(tar_status=status, tar_count=count, tar_read=read)
            else:
                out.update(crowd_status=status, crowd_count=count, crowd_read=read)
            continue
        m = RE_HT_TAR.match(line)
        if m:
            out['tars'].append(dict(
                index=int(m.group(1)),
                pos=[float(m.group(2)), float(m.group(3)), float(m.group(4))],
                radius=float(m.group(5)),
                height=float(m.group(6)),
            ))
            continue
        m = RE_HT_CROWD.match(line)
        if m:
            target_int = int(m.group(8), 16)
            out['crowds'].append(dict(
                index=int(m.group(1)),
                comp=m.group(2).lower(),
                vtable=m.group(3).lower(),
                class_state=m.group(4),
                class_proven=m.group(4) == 'proven',
                local=m.group(5) == '1',
                local_known=m.group(6) is None,
                complete=m.group(7) == '1',
                target=m.group(8).lower(),
                target_has_actor_bits=m.group(9) == '1',
                target_has_actor_bits_expected=target_has_actor_bits(target_int),
                target_is_no_actor=m.group(10) == '1',
                target_is_no_actor_expected=target_int == NO_ACTOR,
                kind=int(m.group(11)),
                kind_name=m.group(12),
                state=int(m.group(13)),
                flag=int(m.group(14)),
                members=int(m.group(15)),
                centre=[float(m.group(16)), float(m.group(17)), float(m.group(18))],
                radius=float(m.group(19)),
                tar=dict(
                    pos=[float(m.group(20)), float(m.group(21)), float(m.group(22))],
                    radius=float(m.group(23)),
                    height=float(m.group(24)),
                ),
            ))
            continue
        m = RE_HT_GAZER.match(line)
        if m:
            out['gazer'] = dict(
                manager=m.group(1).lower(),
                voidout=m.group(2).lower(),
                concentration=float(m.group(3)),
            )
    out['nonempty_tars'] = (
        out['refused'] is None
        and out['tar_status'] == 'read'
        and (out['tar_count'] or 0) > 0
        and len(out['tars']) > 0
    )
    out['nonempty_crowds'] = (
        out['refused'] is None
        and out['crowd_status'] == 'read'
        and (out['crowd_count'] or 0) > 0
        and len(out['crowds']) > 0
    )
    out['empty_clean'] = (
        out['refused'] is None
        and out['tar_status'] == 'read'
        and out['tar_count'] == 0
        and out['crowd_status'] == 'read'
        and out['crowd_count'] == 0
    )
    return out


def parse_btprobe(lines):
    """Parse `BTPROBE row=bt ...` lines emitted by mod/btprobe.cpp into class/id rows by kind."""
    rows = []
    for line in lines:
        if not line.startswith('BTPROBE '):
            continue
        fields = {}
        for tok in line[len('BTPROBE '):].split():
            if '=' not in tok:
                continue
            k, v = tok.split('=', 1)
            fields[k] = v
        if fields.get('row') != 'bt':
            continue
        comps = []
        raw_comps = fields.get('components')
        if raw_comps and raw_comps not in ('none', '-'):
            for item in raw_comps.split(','):
                name, _, vt = item.partition('@')
                comps.append(dict(cls=name, vtable=vt.lower() if vt else None))
        row = dict(
            id=fields.get('id'),
            kind=fields.get('kind'),
            actor=fields.get('actor', '').lower() or None,
            uuid=fields.get('uuid') or None,
            entity=fields.get('entity', '').lower() or None,
            dist=fields.get('dist'),
            lod=fields.get('lod'),
            phase=fields.get('phase'),
            flags=fields.get('flags'),
            crowd_state=fields.get('crowd_state'),
            crowd_centre=fields.get('crowd_centre'),
            components=comps,
        )
        rows.append(row)
    return dict(
        rows=rows,
        hands=[r for r in rows if r['kind'] == 'hands'],
        gazers=[r for r in rows if r['kind'] == 'gazer'],
        catchers=[r for r in rows if r['kind'] == 'catcher'],
    )


def parse_unitcensus(lines):
    """Compact summary of `UNITCENSUS json` lines (same JSON-per-line or joined-chunk format as probe_census)."""
    objs = []
    parts = []
    for line in lines:
        i = min((p for p in (line.find('{'), line.find('[')) if p >= 0), default=-1)
        if i < 0:
            continue
        tail = line[i:]
        try:
            objs.append(json.loads(tail))
        except ValueError:
            parts.append(tail)
    if not objs and parts:
        try:
            objs.append(json.loads(''.join(parts)))
        except ValueError:
            pass
    units = []
    territories = 0
    for obj in objs:
        if isinstance(obj, dict):
            units.extend(obj.get('units') or [])
            territories += len(((obj.get('catcher') or {}).get('territories')) or [])
    classes = {}
    for u in units:
        cls = u.get('class') or 'unknown'
        row = classes.setdefault(cls, dict(units=0, live=0))
        row['units'] += 1
        row['live'] += int(u.get('live') or 0)
    return dict(parsed=bool(objs), units=len(units), classes=classes, territories=territories)


def active_entity_from_area(active_area_hex):
    """Resolve HunterManager::CrowdWeak (activeArea = entity + 0x20) to entity hex string, or None."""
    if not active_area_hex:
        return None
    try:
        val = int(active_area_hex, 16)
    except ValueError:
        return None
    if val <= AREA_WEAK_BIAS:
        return None
    return hex(val - AREA_WEAK_BIAS)


def cross_check(snaps, btprobe_batches, entity_dumps):
    """Cross-check HUNTERTAR crowd component pointers against BTPROBE kind=hands and group_play_read entity dumps."""
    comp_index = {}
    for dump in entity_dumps:
        if not isinstance(dump, dict):
            continue
        ent = (dump.get('entity') or '').lower()
        for c in dump.get('components') or []:
            at = (c.get('at') or '').lower()
            if at:
                comp_index[at] = dict(
                    comp=at,
                    entity=ent,
                    entity_cls=dump.get('cls'),
                    cls=c.get('cls'),
                    vtable=(c.get('vtable') or '').lower() or None,
                    owner=(c.get('owner') or '').lower() or None,
                )
    hands_entities = sorted({
        r['entity']
        for batch in btprobe_batches
        for r in (batch.get('hands') or [])
        if r.get('entity')
    })
    matches = []
    seen = set()
    area_matches_hands = False
    for snap in snaps:
        ent = active_entity_from_area(snap.get('active_area'))
        if ent and ent in hands_entities:
            area_matches_hands = True
        for c in snap.get('crowds') or []:
            comp = (c.get('comp') or '').lower()
            if not comp or comp in seen:
                continue
            seen.add(comp)
            info = comp_index.get(comp)
            matches.append(dict(
                comp=comp,
                crowd_vtable=c.get('vtable'),
                class_proven=c.get('class_proven'),
                local=c.get('local'),
                target=c.get('target'),
                target_has_actor_bits=c.get('target_has_actor_bits'),
                target_is_no_actor=c.get('target_is_no_actor'),
                kind=c.get('kind'),
                kind_name=c.get('kind_name'),
                state=c.get('state'),
                members=c.get('members'),
                entity_match=info is not None,
                cls=info['cls'] if info else None,
                vtable=info['vtable'] if info else None,
                owner=info['owner'] if info else None,
                entity=info['entity'] if info else None,
            ))
    return dict(
        hands_entities=hands_entities,
        active_area_matches_hands_entity=area_matches_hands,
        crowd_class_matches=matches,
    )


def crowd_owning_tar(tar, crowds, pos_tol=0.75, radius_tol=0.5):
    """The comp whose own TarRecord (+0x288) this manager tar row is, or None.

    The game appends each crowd's record at comp+0x288 to the manager tar list. A row seen right after a release is
    usually that record: its position follows the hands entity and the release path (0x29b9660) does not unlink it; the
    component's PrepareForRemoval does.
    """
    for c in crowds or []:
        own = c.get('tar') or {}
        if not own:
            continue
        if all(abs(tar['pos'][i] - own['pos'][i]) <= pos_tol for i in range(3)) and \
           abs(tar.get('radius', 0.0) - own.get('radius', 0.0)) <= radius_tol:
            return c.get('comp')
    return None


def _tag_tars(tars, crowds):
    rows = []
    for t in tars:
        row = dict(t)
        row['crowd'] = crowd_owning_tar(t, crowds)
        rows.append(row)
    return rows


def summarise(data):
    """Build the compact machine-readable summary stored in `huntertar_summary`."""
    active = data.get('active_samples') or []
    tars = [t for s in active for t in (s.get('tars') or [])]
    crowds = [c for s in active for c in (s.get('crowds') or [])]
    refusals = []
    unknowns = []
    for label, snap in [('baseline', data.get('baseline')), *[(f'active_{i}', s) for i, s in enumerate(active)], ('after', data.get('after'))]:
        if not snap:
            continue
        if snap.get('refused'):
            refusals.append(f'{label}: refused: {snap["refused"]}')
        for kind in ('tar', 'crowd'):
            st = snap.get(f'{kind}_status')
            if st and st != 'read':
                refusals.append(f'{label}: {kind}List={st}')
        for u in snap.get('unknown') or []:
            if u not in unknowns:
                unknowns.append(u)
        for c in snap.get('crowds') or []:
            if c.get('complete') and not c.get('class_proven'):
                u = f'{label}: crowd class not proven (vtable {c.get("vtable")})'
                if u not in unknowns:
                    unknowns.append(u)
            if c.get('kind') not in range(len(CROWD_KINDS)):
                u = f'{label}: crowd kind {c.get("kind")} outside 0..{len(CROWD_KINDS) - 1}'
                if u not in unknowns:
                    unknowns.append(u)
            if c.get('target_has_actor_bits') != c.get('target_has_actor_bits_expected'):
                u = (f'{label}: crowd target actor-bits flag {c.get("target_has_actor_bits")} disagrees with the '
                     f'0x{TARGET_ACTOR_MASK:x} mask')
                if u not in unknowns:
                    unknowns.append(u)
            if c.get('target_is_no_actor') != c.get('target_is_no_actor_expected'):
                u = f'{label}: crowd NoActor flag {c.get("target_is_no_actor")} disagrees with 0x{NO_ACTOR:x}'
                if u not in unknowns:
                    unknowns.append(u)
    xc = cross_check(active, data.get('active_btprobe') or [], data.get('entity_dumps') or [])
    baseline = data.get('baseline')
    after = data.get('after')
    tar_owners = [_tag_tars(s.get('tars') or [], s.get('crowds') or []) for s in active]
    # The two A5 questions this probe exists to settle, each a single machine-readable verdict: the corrected active
    # capture (the HunterManager's activeArea weak pointer resolves to a crowd entity the game calls `hands`, with a
    # nonempty crowd record) and ownership (a manager tar row is the crowd component's own TarRecord at +0x288).
    hunt_attached = 'hunt_attached' in (data.get('transitions_seen') or [])
    ownership = [row for rows in tar_owners for row in rows if row.get('crowd')]
    return dict(
        transitions_seen=list(data.get('transitions_seen') or []),
        trigger=data.get('trigger'),
        baseline_empty=bool(baseline and baseline.get('empty_clean')) if baseline else None,
        after_empty=bool(after and after.get('empty_clean')) if after else None,
        active_sample_count=len(active),
        nonempty_tar_observed=any(s.get('nonempty_tars') for s in active),
        nonempty_crowd_observed=any(s.get('nonempty_crowds') for s in active),
        peak_tar_count=max((s.get('tar_count') or 0 for s in active if s.get('tar_status') == 'read'), default=0),
        peak_crowd_count=max((s.get('crowd_count') or 0 for s in active if s.get('crowd_status') == 'read'), default=0),
        tar_rows=tars,
        tar_owners=tar_owners,
        after_tar_rows=_tag_tars((after or {}).get('tars') or [], (after or {}).get('crowds') or []),
        crowd_rows=crowds,
        crowd_class_matches=xc['crowd_class_matches'],
        hands_entities_seen=xc['hands_entities'],
        active_area_matches_hands_entity=xc['active_area_matches_hands_entity'],
        hunt_attached_observed=hunt_attached,
        active_capture_proven=bool(xc['active_area_matches_hands_entity'] and hunt_attached
                                   and any(s.get('nonempty_crowds') for s in active)),
        ownership_proven=bool(ownership),
        owned_tar_rows=ownership,
        hunting_gazers_seen=list(data.get('hunting_gazers') or []),
        unit_census=data.get('unit_census'),
        refusals=refusals,
        unknowns=unknowns,
    )


def _store(p):
    return p.report.setdefault('huntertar', {})


def _record_transition(data, name):
    seq = data.setdefault('transitions_seen', [])
    if name not in seq:
        seq.append(name)


def _sample_huntertar(p, label, settle=0.25):
    """Send read-only `puppet.cargo huntertar` and return parsed snapshot."""
    rec, _ = p.command(
        f'huntertar ({label})',
        'puppet.cargo',
        ['huntertar'],
        HUNTERTAR_EXPECT,
        bad=HUNTERTAR_BAD,
        capture=HUNTERTAR_CAPTURE,
        secs=O['read_secs'],
        kind='read-only',
        stop=False,
        settle=settle,
    )
    return parse_huntertar(rec['lines'])


def _sample_btprobe(p, label, settle=0.3):
    """Send read-only `puppet.cargo btprobe list` and return parsed class/id rows."""
    rec, _ = p.command(
        f'btprobe list ({label})',
        'puppet.cargo',
        ['btprobe', 'list'],
        BTPROBE_EXPECT,
        bad=BTPROBE_BAD,
        capture=BTPROBE_CAPTURE,
        secs=O['read_secs'],
        kind='read-only',
        stop=False,
        settle=settle,
    )
    return parse_btprobe(rec['lines'])


def _read_entity(p, entity_hex):
    """Read-only process dump of an entity's Decima RTTI class and component table via group_play_read.py."""
    raw = p.reader('group_play_read.py', 'entitydump', entity_hex)
    if p.dry:
        return None
    try:
        return json.loads(raw)
    except ValueError:
        return dict(entity=entity_hex, error=(raw or 'empty output')[-200:])


def _stand_up(p):
    """Stand a seated or crouched porter up (reuses GroupRun.catch / rescue_smoke's check)."""
    if p.dry:
        return
    text = p.log()
    rest = RE_REST.findall(text)
    if rest and 'sits down' in rest[-1]:
        p.pad('stand up from resting (tap C)', 'tap C', 'wait 1200', stop=False)
    crouch = RE_CROUCH.findall(p.log())
    if crouch[-1:] == ['1']:
        p.pad('stand up from crouch (tap C)', 'tap C', 'wait 800', stop=False)


def _start_walker(p, gx, gy):
    """Start walkto.py for s0 toward (gx, gy) with 0.8 m tolerance (same command as GroupRun.catch)."""
    tag = p.game_tag or p.run_tag
    argv = [sys.executable, '-B', str(p.TOOLS / 'walkto.py'), '0', tag, f'{gx:.2f}', f'{gy:.2f}', '0.8']
    return subprocess.Popen(argv, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)


def _stop_walker(walker):
    if walker is None:
        return ''
    if walker.poll() is None:
        walker.kill()
    try:
        out, _ = walker.communicate(timeout=5)
    except subprocess.TimeoutExpired:
        walker.kill()
        out, _ = walker.communicate(timeout=5)
    return (out or '').strip()[-160:]


# ---- probe steps ----

def step_area(p):
    """Go to the BT area (668 252 175), place timed non-saved rain 900, wait for active area and lod-2 gazers."""
    data = _store(p)
    x, y, z = O['bt_at']
    p.ride('goto', f'{x:g}', f'{y:g}', f'{z:g}', wait=O['arrive_s'])
    p.command(
        f'timed non-saved rain ({O["rain_s"]} s) at BT area',
        'puppet.cargo',
        ['rain', str(O['rain_s'])],
        r'WEATHER test: rain',
        bad=r'WEATHER .*(refused|unavailable)',
        capture=r'^WEATHER ',
        secs=15,
        kind='input',
        stop=True,
    )
    if p.dry:
        p.reader('bt.py')
        print(f'  (poll bt.py every 5 s up to {O["bt_wait"]:g} s until active areas > 0 and lod-2 gazers appear)')
        p.record('BT area active with lod-2 gazers', 'bt.py', [], 'dry', kind='read-only', stop=True)
        return
    deadline = time.monotonic() + O['bt_wait']
    last = {}
    while time.monotonic() < deadline:
        last = parse_bt(p.reader('bt.py'))
        if last['active_areas'] > 0 and last['lod2_gazers']:
            break
        if not p.alive():
            raise Stop('the game exited while waiting for the BT area to activate')
        p.sleep(5)
    data['bt_area'] = dict(
        active_areas=last.get('active_areas', 0),
        live_gazers=last.get('live_gazers', 0),
        lod2_count=len(last.get('lod2_gazers') or []),
        hunter_manager=last.get('hunter_manager'),
        hunter_crowd=last.get('hunter_crowd'),
    )
    ok = last.get('active_areas', 0) > 0 and bool(last.get('lod2_gazers'))
    if ok:
        _record_transition(data, 'area_active')
    p.record(
        'BT area active with lod-2 gazers',
        'bt.py',
        [f"active areas {last.get('active_areas', 0)}, live gazers {last.get('live_gazers', 0)}, lod2 {len(last.get('lod2_gazers') or [])}"],
        'ok' if ok else 'no line',
        kind='read-only',
        stop=True,
    )


def step_baseline(p):
    """Pre-hunt read-only baseline in the active BT area: huntertar, btprobe list, bt.py."""
    data = _store(p)
    snap = _sample_huntertar(p, 'baseline', settle=0.5)
    btp = _sample_btprobe(p, 'baseline', settle=0.5)
    bt_info = parse_bt(p.reader('bt.py'))
    if p.dry:
        return
    data['baseline'] = snap
    data['baseline_btprobe'] = btp
    data['baseline_bt'] = dict(
        active_areas=bt_info['active_areas'],
        live_gazers=bt_info['live_gazers'],
        hunter_manager=bt_info['hunter_manager'],
        hunter_crowd=bt_info['hunter_crowd'],
    )
    p.report['huntertar_summary'] = summarise(data)
    p.flush()


def _is_released(tail):
    """True when the latest VITALS and HANDSWATCH lines after the last active trigger both report free/detached."""
    caught = list(RE_CAUGHT.finditer(tail))
    attached = list(RE_ATTACHED.finditer(tail))
    if not caught and not attached:
        return False
    free = list(RE_FREE.finditer(tail))
    detached = list(RE_DETACHED.finditer(tail))
    caught_clear = not caught or (bool(free) and free[-1].start() > caught[-1].start())
    attach_clear = not attached or (bool(detached) and detached[-1].start() > attached[-1].start())
    return caught_clear and attach_clear


def _sample_active_window(p, data, trigger, mark):
    """Burst-sample huntertar, btprobe list, entity class/id dump, and bt.py during the active hunt/grab."""
    data['trigger'] = trigger
    _record_transition(data, trigger)
    p.pad('hold porter idle during active hunt/grab', 'wait 1000', wait=False)
    active_samples = data.setdefault('active_samples', [])
    btp_batches = data.setdefault('active_btprobe', [])
    entity_dumps = data.setdefault('entity_dumps', [])

    # Immediate sample 0 on the transition edge (fastest in-process read first).
    s0 = _sample_huntertar(p, f'active_0:{trigger}', settle=0.2)
    active_samples.append(s0)
    b0 = _sample_btprobe(p, f'active_0:{trigger}', settle=0.3)
    btp_batches.append(b0)

    caught_sampled = trigger == 'caught'
    for idx in range(1, O['burst_samples']):
        if p.dry:
            p.sleep(O['burst_period'])
            _sample_huntertar(p, f'active_{idx}', settle=0.2)
            continue
        wait_until = time.monotonic() + O['burst_period']
        edge = f'active_{idx}'
        stop_early = False
        while time.monotonic() < wait_until:
            tail = p.log()[mark:]
            if RE_DEAD.search(tail):
                _record_transition(data, 'dead')
                stop_early = True
                break
            if not caught_sampled and RE_CAUGHT.search(tail):
                _record_transition(data, 'caught')
                caught_sampled = True
                edge = f'active_{idx}:caught'
                break
            if caught_sampled and _is_released(tail):
                _record_transition(data, 'released')
                stop_early = True
                break
            if not p.alive():
                raise Stop('the game exited during the active hunt/grab burst')
            p.sleep(0.2)
        if stop_early:
            break
        si = _sample_huntertar(p, edge, settle=0.2)
        active_samples.append(si)
        if edge.endswith(':caught'):
            btp_batches.append(_sample_btprobe(p, edge, settle=0.3))

    # Read-only external process reads after the fast in-process burst: Decima RTTI class/component dump + bt.py.
    if O['entity_dump']:
        if p.dry:
            p.reader('group_play_read.py', 'entitydump', '<hex(activeArea - 0x20)>')
        else:
            candidates = []
            for s in active_samples:
                ent = active_entity_from_area(s.get('active_area'))
                if ent and ent not in candidates:
                    candidates.append(ent)
            for b in btp_batches:
                for h in b.get('hands') or []:
                    ent = h.get('entity')
                    if ent and ent not in candidates:
                        candidates.append(ent)
            for ent in candidates[:2]:
                entity_dumps.append(_read_entity(p, ent))
    bt_active = parse_bt(p.reader('bt.py'))
    if not p.dry:
        data['active_bt'] = dict(
            active_areas=bt_active['active_areas'],
            live_gazers=bt_active['live_gazers'],
            hunter_manager=bt_active['hunter_manager'],
            hunter_crowd=bt_active['hunter_crowd'],
            catchers=bt_active['catchers'],
        )
        # Collect any hunting gazers noticed by handswatch during the window.
        hunting = []
        for m in RE_HUNTING_GAZER.finditer(p.log()[mark:]):
            row = dict(actor=m.group(1).lower(), dist_m=int(m.group(2)), state=int(m.group(3)))
            if row not in hunting:
                hunting.append(row)
        data['hunting_gazers'] = hunting


def _sample_post_hunt(p, data, mark):
    """Wait for native release (bounded), then take post-hunt teardown huntertar, btprobe list, and optional unitcensus."""
    if p.dry:
        print(f'  (wait up to {O["post_wait"]:g} s for VITALS caught=0 / HANDSWATCH attached 0x0)')
        _sample_huntertar(p, 'after', settle=0.4)
        _sample_btprobe(p, 'after', settle=0.4)
        if O['unitcensus']:
            p.command(
                'unitcensus json (active BT area)',
                'puppet.cargo',
                ['unitcensus', 'json', 'lines=2000'],
                UNITCENSUS_CAPTURE,
                capture=UNITCENSUS_CAPTURE,
                secs=20,
                kind='read-only',
                stop=False,
                settle=2.0,
            )
        return
    if 'dead' not in (data.get('transitions_seen') or []):
        deadline = time.monotonic() + O['post_wait']
        while time.monotonic() < deadline:
            tail = p.log()[mark:]
            if RE_DEAD.search(tail):
                _record_transition(data, 'dead')
                break
            if _is_released(tail):
                _record_transition(data, 'released')
                break
            if not p.alive():
                raise Stop('the game exited while waiting for post-hunt release')
            p.sleep(1.0)
    if p.alive() and 'dead' not in (data.get('transitions_seen') or []):
        data['after'] = _sample_huntertar(p, 'after', settle=0.4)
        data['after_btprobe'] = _sample_btprobe(p, 'after', settle=0.4)
        if O['unitcensus']:
            rec, _ = p.command(
                'unitcensus json (active BT area)',
                'puppet.cargo',
                ['unitcensus', 'json', 'lines=2000'],
                UNITCENSUS_CAPTURE,
                capture=UNITCENSUS_CAPTURE,
                secs=20,
                kind='read-only',
                stop=False,
                settle=2.0,
            )
            data['unit_census'] = parse_unitcensus(rec['lines'])


def step_hunt(p):
    """Walk into lod-2 gazers until pinned hunt/grab transition fires, burst-sample A5 census, then observe teardown."""
    data = _store(p)
    p.command(
        'arm read-only handswatch observer',
        'puppet.cargo',
        ['handswatch', 'on'],
        r'^HANDSWATCH on:',
        bad=r'^HANDSWATCH refused:',
        capture=r'^HANDSWATCH ',
        secs=10,
        kind='read-only',
        stop=True,
    )
    try:
        if p.dry:
            print(
                f'  (loop up to {O["max_walks"]} walks / {O["catch_seconds"]:g} s: bt.py lod-2 gazers, stand up via '
                f'pad tap C if seated/crouched, walkto.py 0 {p.run_tag} <gx> <gy> 0.8 for <= {O["walk_secs"]:g} s each)'
            )
            print('  (watch mod log for pinned transitions: HANDSWATCH attached 0x[1-9a-f]+ OR VITALS known=1 dead=0 caught=1)')
            _sample_active_window(p, data, 'hunt_attached', 0)
            _sample_post_hunt(p, data, 0)
            p.record('A5 active huntertar summary', None, [], 'dry', kind='read-only', stop=False)
            return

        mark = p.mark()
        deadline = time.monotonic() + O['catch_seconds']
        visited = set()
        walks = []
        triggered = None
        last_alive = time.monotonic()

        def check_trigger():
            tail = p.log()[mark:]
            if RE_DEAD.search(tail):
                return 'dead'
            if RE_CAUGHT.search(tail):
                return 'caught'
            if RE_ATTACHED.search(tail):
                return 'hunt_attached'
            return None

        while time.monotonic() < deadline and len(walks) < O['max_walks'] and not triggered:
            bt_info = parse_bt(p.reader('bt.py'))
            gazers = [
                g for g in bt_info['lod2_gazers']
                if (round(g['pos'][0]), round(g['pos'][1])) not in visited
            ]
            if not gazers:
                visited.clear()
                gazers = bt_info['lod2_gazers']
            if not gazers:
                p.sleep(3)
                triggered = check_trigger()
                continue
            target = gazers[0]
            gx, gy = target['pos'][0], target['pos'][1]
            visited.add((round(gx), round(gy)))
            _stand_up(p)
            walker = _start_walker(p, gx, gy)
            try:
                leg_end = min(deadline, time.monotonic() + O['walk_secs'])
                while time.monotonic() < leg_end:
                    triggered = check_trigger()
                    if triggered:
                        break
                    if walker.poll() is not None:
                        break
                    if time.monotonic() - last_alive >= 5.0:
                        last_alive = time.monotonic()
                        if not p.alive():
                            raise Stop('the game exited during gazer walk')
                        if p.faults() > 0:
                            raise Stop('fault record appeared during gazer walk')
                    p.sleep(0.25)
            finally:
                out = _stop_walker(walker)
                walks.append(dict(target=[round(gx, 1), round(gy, 1)], uuid=target.get('uuid'), output=out))
                data['walks'] = walks[-O['max_walks']:]
            if not triggered:
                # A hunt or grab can fire right after a walk finishes.
                for _ in range(4):
                    triggered = check_trigger()
                    if triggered:
                        break
                    p.sleep(0.4)

        if triggered == 'dead':
            _record_transition(data, 'dead')
            p.report['huntertar_summary'] = summarise(data)
            p.record('porter died before hunt/grab transition', None, [], 'unexpected', kind='read-only', stop=False)
            return
        if not triggered:
            p.report['huntertar_summary'] = summarise(data)
            p.record(
                f'no hunt/grab transition within {O["catch_seconds"]:g} s ({len(walks)} walk(s))',
                None,
                [],
                'no line',
                kind='read-only',
                stop=False,
            )
            return

        _sample_active_window(p, data, triggered, mark)
        _sample_post_hunt(p, data, mark)
        summary = summarise(data)
        p.report['huntertar_summary'] = summary
        p.flush()
        nonempty = summary['nonempty_tar_observed'] or summary['nonempty_crowd_observed']
        clean = not summary['refusals']
        verdict = 'ok' if (nonempty and clean) else 'unexpected'
        p.record(
            'A5 active huntertar summary',
            None,
            [
                f"trigger={summary['trigger']} transitions={','.join(summary['transitions_seen'])} "
                f"peak_tars={summary['peak_tar_count']} peak_crowds={summary['peak_crowd_count']} "
                f"refusals={len(summary['refusals'])}"
            ],
            verdict,
            kind='read-only',
            stop=False,
            nonempty_tar_observed=summary['nonempty_tar_observed'],
            nonempty_crowd_observed=summary['nonempty_crowd_observed'],
        )
    finally:
        if p.dry or p.alive():
            p.command(
                'disarm handswatch observer',
                'puppet.cargo',
                ['handswatch', 'off'],
                r'^HANDSWATCH off\b',
                capture=r'^HANDSWATCH ',
                secs=8,
                kind='read-only',
                stop=False,
                settle=0.2,
            )


STEPS = [
    ('area', 'input', 'BT area HUNTERTAR_BT_AT (668 252 175): goto, rain 900, active area and lod-2 gazers', step_area),
    ('baseline', 'read-only', 'Pre-hunt read-only baseline in active BT area: huntertar, btprobe list, bt.py', step_baseline),
    ('hunt', 'input', 'Walk into lod-2 gazers until hunt_attached/caught, burst-sample huntertar/btprobe/entity, then teardown', step_hunt),
]


def config(selected):
    """Read-only A5 observation config on s0: game_thread, puppet_probe, virtual_pad; no godmode or authority writes."""
    return dict(
        game_thread=True,
        puppet_probe=True,
        virtual_pad=True,
        lab_godmode=None,
        group_gazer_authority=None,
        group_pull_free=None,
        group_rescue=None,
    )


class HunterTarProbe(Probe):
    def run(self):
        self.report_plan = dict(
            steps=self.selected,
            options=dict(O),
            transitions=['area_active', 'hunt_attached (H+0x140 != 0)', 'caught (VITALS caught=1)', 'released / dead'],
            read_only_commands=['huntertar', 'btprobe list', 'handswatch on/off', 'unitcensus json lines=2000'],
            read_only_readers=['bt.py', 'group_play_read.py entitydump'],
            network_policy='enforce (lab proxy default; offline single copy, no online_server)',
        )
        if self.dry:
            x, y, z = O['bt_at']
            print(
                f"huntertar: steps {', '.join(self.selected)}; bt_at {x:g} {y:g} {z:g}; baseline ep3-28h; "
                f"catch_s {O['catch_seconds']:g}; max_walks {O['max_walks']}; "
                f"burst {O['burst_samples']}x{O['burst_period']:g}s; post_wait {O['post_wait']:g}s; "
                f"entity_dump {int(O['entity_dump'])}; unitcensus {int(O['unitcensus'])}"
            )
        return super().run()

    def flush(self):
        if self.report is not None and 'plan' not in self.report and getattr(self, 'report_plan', None):
            self.report['plan'] = self.report_plan
        super().flush()


PROBE = HunterTarProbe('huntertar', __doc__, STEPS, 'ep3-28h', config, warm=False)


def main(argv=None):
    global O
    argv = list(sys.argv[1:] if argv is None else argv)
    try:
        O = options()
    except ValueError as err:
        print(f'probe huntertar: {err}', file=sys.stderr)
        return 2
    return PROBE.main(argv)


if __name__ == '__main__':
    raise SystemExit(main())
