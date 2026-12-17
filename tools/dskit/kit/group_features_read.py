#!/usr/bin/env python3
"""Read-only JSON state for group feature smokes, pinned build 13300582.

Catcher component and record life: mod/bts.cpp readCatchers. Structures:
groupsupply.h/groupwear.cpp. Isolated Windows Python needs this folder on sys.path.
Decoders accept a reader and are also exercised without Windows.
"""
import argparse
import json
import math
import os
import re
import struct
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from groupstate import Process, pointer, count, unpack, supply, porter


def bt_areas(read, base):
    manager = pointer(read, base + 0x7bebec0)
    return count(read, manager + 0x330, 256)


def gazers(read, base):
    """Every live gazer's place (x, y, z as bt.py prints them) and the place the gazer manager sampled last (the
    player's, as bt.py prints it). Same walk as bt.py: manager ids (+0x78/+0x80), the unit array of the unit with
    vtable +0x3da58a8, entity place at +0x28. A gazer whose entity cannot be read is counted in `unreadable`."""
    manager = pointer(read, base + 0x7bebec0)
    n = count(read, manager + 0x78, 256)
    ids = pointer(read, manager + 0x80)
    sampled = list(unpack(read, manager + 0x118, '<3d'))
    units_manager = pointer(read, base + 0x7bbb8c0)
    units = pointer(read, units_manager + 0x448)
    unit = 0
    for i in range(count(read, units_manager + 0x440, 256)):
        candidate = pointer(read, units + 8 * i)
        if candidate and pointer(read, candidate) == base + 0x3da58a8:
            unit = candidate
    places, unreadable = [], 0
    if n and not unit:
        raise ValueError('no gazer unit table')
    for j in range(n):
        ident = unpack(read, ids + 4 * j, '<I')[0]
        first = unpack(read, unit + 0x30, '<I')[0]
        entity = pointer(read, pointer(read, unit + 0x48) + 8 * ((ident & 0x1fff) - first))
        try:
            places.append(list(unpack(read, entity + 0x28, '<3d')))
        except (ValueError, OSError):
            unreadable += 1
    return dict(count=n, sampled=sampled, places=places, unreadable=unreadable)


def fights(read, base):
    manager = pointer(read, base + 0x7bee060)
    n = count(read, manager + 0x88, 64)
    records = pointer(read, manager + 0x90)
    out = []
    for i in range(n):
        record = records + 0x110 * i
        if unpack(read, record + 0xf0, '<B')[0]:
            continue
        weak = pointer(read, record)
        entity = weak - 0x20
        if weak < 0x20:
            raise ValueError('active catcher has no entity')
        ident = unpack(read, record + 0x20, '<I')[0]
        parts = pointer(read, entity + 0x98)
        found = None
        kind = unpack(read, record + 0x28, '<B')[0]
        for j in range(count(read, entity + 0x90, 512)):
            part = pointer(read, parts + j * 8)
            if part and kind == 3 and pointer(read, part) == base + 0x3dac080:
                # The titan has no catcher base component: DSCatcherTitanDamageComponent, its state block *(+0x880)
                # life +0x50 / full +0x54 (static 2026-11-23, game_offsets.md "Titan and Higgs health"; unverified).
                if pointer(read, part + 0x48) != entity:
                    raise ValueError('titan component owner differs')
                state = pointer(read, part + 0x880)
                life, most = unpack(read, state + 0x50, '<2f')
                record_life = unpack(read, record + 0xf4, '<f')[0]
                if not all(math.isfinite(v) for v in (most, life, record_life)) or not 0 <= life <= most or most <= 0:
                    raise ValueError('invalid titan life')
                found = dict(id=ident, kind=3, life=100 * life / most, record_life=record_life, titan=True)
                break
            if not part or pointer(read, part) != base + 0x3daf340:
                continue
            if pointer(read, part + 0x48) != entity or unpack(read, part + 0x58, '<I')[0] != ident:
                raise ValueError('catcher component owner differs')
            most, life = unpack(read, part + 0x138, '<2f')
            record_life = unpack(read, record + 0xf4, '<f')[0]
            if not all(math.isfinite(v) for v in (most, life, record_life)) or not 0 <= life <= most or most <= 0:
                raise ValueError('invalid catcher life')
            found = dict(id=ident, kind=unpack(read, record + 0x28, '<B')[0], life=100 * life / most, record_life=record_life)
            break
        if found is None:
            raise ValueError('active catcher component not found')
        out.append(found)
    return dict(active=len(out), catchers=out, cleared=count(read, manager + 0xa8, 4096))


def structure(read, base, wanted):
    result = supply(read, base, wanted)
    manager = pointer(read, base + 0x7bf4960)
    objects = pointer(read, manager + 0x56a260)
    for i in range(count(read, manager + 0x56a258, 3140)):
        obj = pointer(read, objects + i * 8)
        if obj and unpack(read, obj + 0x30, '<I')[0] == wanted:
            config = pointer(read, obj + 0x90)
            level = min(5, max(1, result['level']))
            result['maximum'] = unpack(read, config + 0xa0 + 4 * (level - 1), '<f')[0]
            if not math.isfinite(result['durability']) or not math.isfinite(result['maximum']) or result['maximum'] <= 0:
                raise ValueError('structure does not wear or has invalid durability')
            return result
    raise ValueError('structure disappeared')


# EDSGameStateForScript bits 0..30 and EDSGameStateForScript2 shifted by 31 (mod/ui.h flagName; game_offsets.md).
STATE_BITS = ('TerminalOperation TerminalOperationSimple PauseMenu PrivateRoom BaggageSelect HandcuffDevice Cutscene '
    'WeaponSelector Subspace KnotSpace StrideAreaEvent Result FastTravel GameOver Faint BossBattle AfterBeatBoss Annihilation '
    'Movie InGameCutscene InGameActing RelocateBaggage Loading HeartmanRoom Renovation Onsen Setup CallingRadio SystemPause '
    'AreaChanging DirectIntoPrivateRoom Night WW1 M650Beach HiggsFistfight AllowPathRecord PathRecordStraightMode '
    'CancelMission EventsRestricted StayPrivateRoom RainSheleterSkipTime WaitCloseLoadingScreen PlayerDied PlayerFainted '
    'HUDHideImmediately HUDHideFadeout SignboardMenu ExplosionObjectSuspendRequest ExplosionObjectRemoveRequest '
    'CanMoveCameraForInGameCutscene StaySubspace MemoriesOfCliff EndingStaffRoll HeavyCutscene '
    'ExplosionObjectRemoveRequestForBeforeExplosion ExplosionObjectRemoveRequestForDetonatableState RaceMode FiringRangeMode '
    'AfterBeatBossForTimer').split()


def state_names(flags):
    return [STATE_BITS[i] if i < len(STATE_BITS) else f'bit{i}' for i in range(64) if flags >> i & 1]


def boss(read, base):
    """Story boss state (mod/game_offsets.md, "Story bosses in group play"): the game-state word G = *(image+0x7bf6e88),
    frame bits at G+8 (13 GameOver, 15 BossBattle, 16 AfterBeatBoss), and the active catchers (fights) with their type
    (record +0x28: 0 octopus, 1 quad, 2 whale, 3 titan, 4 ghost) and entity place (entity+0xc8, game axes, z up).
    Fact 12 (a private-room replay) is a game call; the mod's `replay 0` watcher logs it."""
    game = pointer(read, base + 0x7bf6e88)
    if not game:
        raise ValueError('game-state object missing')
    flags = unpack(read, game + 8, '<Q')[0]
    result = dict(flags=flags, states=state_names(flags), boss_battle=bool(flags >> 15 & 1), after_beat=bool(flags >> 16 & 1), game_over=bool(flags >> 13 & 1))
    result.update(fights(read, base))
    manager = pointer(read, base + 0x7bee060)
    records = pointer(read, manager + 0x90)
    places = {}
    for i in range(count(read, manager + 0x88, 64)):
        record = records + 0x110 * i
        if unpack(read, record + 0xf0, '<B')[0]:
            continue
        at = unpack(read, pointer(read, record) - 0x20 + 0xc8, '<3d')
        if all(math.isfinite(v) for v in at):
            places[unpack(read, record + 0x20, '<I')[0]] = list(at)
    for catcher in result['catchers']:
        catcher['at'] = places.get(catcher['id'])
    for name, reader in (('higgs', higgs), ('cliff', cliff)):
        try: result[name] = reader(read, base)
        except (OSError, ValueError, struct.error) as error: result[name] = dict(error=str(error))
    return result


def boss_actors(read, base, unit_vtable, actor_vtable):
    """The live actors of the class ACTOR_VTABLE in units of UNIT_VTABLE (the actor manager walk)."""
    manager = pointer(read, base + 0x7bbb8c0)
    units = pointer(read, manager + 0x448)
    for i in range(count(read, manager + 0x440, 256)):
        unit = pointer(read, units + 8 * i)
        if not unit or pointer(read, unit) != base + unit_vtable:
            continue
        actors = pointer(read, unit + 0x48)
        for j in range(count(read, unit + 0x40, 1024)):
            actor = pointer(read, actors + 8 * j)
            if actor and unpack(read, actor + 0x20, '<B')[0] and pointer(read, actor) == base + actor_vtable:
                yield actor


def cliff(read, base):
    """Cliff (static 2026-11-23, game_offsets.md "Cliff health"; unverified): the one live DSCliffGameActor (0x3e2c958)
    of the DSCliffGameActorUnit (0x3e2a8b0): life +0x160 out of MaxLife (*(actor+0xb8)+0x20), percent. None if absent."""
    found = []
    for actor in boss_actors(read, base, 0x3e2a8b0, 0x3e2c958):
        life = unpack(read, actor + 0x160, '<f')[0]
        full = unpack(read, pointer(read, actor + 0xb8) + 0x20, '<f')[0]
        if not all(math.isfinite(v) for v in (life, full)) or full <= 0 or not 0 <= life <= full:
            raise ValueError('invalid Cliff life')
        # state +0x1f4 (2: his death ran), flags +0x1f8 (bit 14 Occupied: a frozen copy), phase +0x1fc (mod/boss_layout.h)
        state, flags, phase = unpack(read, actor + 0x1f4, '<III')
        found.append(dict(actor=actor, life=life, full=full, percent=100 * life / full,
                          escapes=unpack(read, actor + 0x210, '<i')[0], at=list(unpack(read, actor + 0x28, '<3d')),
                          state=state & 0xff, dead=state & 0xff == 2, occupied=bool(flags >> 14 & 1), cliff_phase=phase,
                          flags=flags))
    if len(found) > 1:
        raise ValueError('more than one Cliff actor')
    return found[0] if found else None


def higgs(read, base):
    """Higgs (static 2026-11-23, game_offsets.md "Titan and Higgs health"; unverified): the one live actor of the
    DSHiggsGameActorUnit (0x3e2b878) that is a DSHiggsGameActor (0x3e2b738): phase +0x154, life +0x158, the phase's
    full life +0x160 + 4 phase, percent. None when no such actor is up."""
    found = []
    for actor in boss_actors(read, base, 0x3e2b878, 0x3e2b738):
        phase = unpack(read, actor + 0x154, '<b')[0]
        life = unpack(read, actor + 0x158, '<f')[0]
        if not 0 <= phase < 3:
            found.append(dict(actor=actor, phase=phase, life=life, percent=None)); continue
        full = unpack(read, actor + 0x160 + 4 * phase, '<f')[0]
        if not all(math.isfinite(v) for v in (life, full)) or full <= 0 or not 0 <= life <= full:
            raise ValueError('invalid Higgs life')
        # flags +0x150 (0x20 Occupied: a frozen copy), the phase-2 "down" latch +0x174 (mod/boss_layout.h)
        found.append(dict(actor=actor, phase=phase, life=life, full=full, percent=100 * life / full,
                          at=list(unpack(read, actor + 0x28, '<3d')), occupied=bool(unpack(read, actor + 0x150, '<I')[0] & 0x20),
                          down=unpack(read, actor + 0x174, '<B')[0]))
    if len(found) > 1:
        raise ValueError('more than one Higgs actor')
    return found[0] if found else None


# The local porter's action flags (EDSPlayerActionFlagExported, 262 values): bit N of the bitset at Params+0x5b0, Params =
# *(porter entity+0x54c0), the DSPlayerParamComponent (mod/godmode.h: NO_DAMAGE 0xd7 is bit 23 of the word at +0x5c8).
ACTION_PARAMS, ACTION_BITS, ACTION_BYTES = 0x54c0, 0x5b0, 33
ACTION_NAMES = {21: 'COMBO_MISS', 22: 'COMBO_ATTACKING', 23: 'COMBO_ATTACK_STATE', 24: 'COMBO_STATE', 78: 'ATTACK_MODE',
                91: 'TAKE_A_BREAK', 92: 'TAKE_A_BREAK_SLEEPING_STATE', 93: 'TAKE_A_BREAK_SLEEPING', 94: 'TAKE_A_BREAK_NAP',
                95: 'TAKE_A_BREAK_IS_CROUCH', 96: 'TAKE_A_BREAK_IS_SITDOWN'}
RESTING = (91, 92, 93, 94)          # sitting or asleep on the ground: no strike starts from there
NAPPING = (92, 93, 94)              # asleep: the take-a-break key (C) wakes him to sitting first; a move key does nothing
STRIKING = (22, 23, 24)             # a melee combo runs (live 2026-12-08: the Melee key gives 23+24 at once, 22 for ~0.15 s)


def porter_action(read, base):
    """The local porter's action flags: {'flags': [set bit numbers], 'named': [names of the set ones we know], 'resting': bool,
    'napping': bool, 'striking': bool}. Live 2026-12-08 (mulesam lrm1, lrm4): an idle porter sits down and naps by himself
    (91, 93, 94), and the game's Melee key does nothing until he stands up; asleep, `key W` does not wake him, `tap C` does
    (to sitting, 91 only), then `key W 800` stands him up."""
    entity = porter(read, base)
    params = pointer(read, entity + ACTION_PARAMS)
    if not params:
        raise ValueError('porter parameter component missing')
    bits = int.from_bytes(read(params + ACTION_BITS, ACTION_BYTES), 'little')
    flags = [b for b in range(ACTION_BYTES * 8) if bits >> b & 1]
    return dict(flags=flags, named=[ACTION_NAMES[b] for b in flags if b in ACTION_NAMES],
                resting=any(b in flags for b in RESTING), napping=any(b in flags for b in NAPPING), striking=any(b in flags for b in STRIKING))


def first_life(snapshot):
    """The first boss part's life in percent (the one `catcher 100+N` or `storybosshit 100+N` hurts): the first catcher,
    else Higgs or Cliff; None when there is none."""
    if snapshot.get('catchers'):
        return snapshot['catchers'][0]['life']
    for name in ('higgs', 'cliff'):
        if (snapshot.get(name) or {}).get('percent') is not None:
            return snapshot[name]['percent']
    return None


def first_lives_equal(snapshots, tolerance=.6):
    """Both games' first boss part at one life; None when either has no part (a catcher's record agrees with it)."""
    lives = [first_life(s) for s in snapshots]
    if None in lives or not all(abs(s['catchers'][0]['record_life'] - s['catchers'][0]['life']) < tolerance
                                for s in snapshots if s.get('catchers')):
        return None
    return lives[0] if abs(lives[0] - lives[1]) < tolerance else None


def at_health(snapshot, expected, tolerance=.6):
    return (snapshot['active'] == 1 and len(snapshot['catchers']) == 1 and
            all(abs(c['life'] - expected) < tolerance and abs(c['record_life'] - expected) < tolerance for c in snapshot['catchers']))


MULE_ROW = re.compile(r'MULEPOS test: key (\w+) id \w+ lod (\d+) state (\d+) at ([-\d.e+]+),([-\d.e+]+),([-\d.e+]+) heading [-\d.e+]+ ([\d.e+]+) m( rides)?')


def parse_mules(text):
    return {m[1]: dict(at=list(map(float, m.group(4, 5, 6))),
        eligible=int(m[2]) == 2 and int(m[3]) in (1, 2) and 3 < float(m[7]) <= 80 and not m[8])
        for m in MULE_ROW.finditer(text)}


def compare_mules(a, b, tolerance=.75):
    # Exclude a known exception on either side from both sets. A missing id is
    # different: it must not vanish into the intersection and produce a PASS.
    excluded = {k for k in a.keys() | b.keys() if any(k in s and not s[k]['eligible'] for s in (a, b))}
    aa, bb = a.keys() - excluded, b.keys() - excluded
    ids = sorted(aa & bb)
    missing = sorted(aa ^ bb)
    gaps = {k: math.dist(a[k]['at'], b[k]['at']) for k in ids}
    return dict(ids=ids, missing=missing, excluded=sorted(excluded), gaps=gaps,
        matches=bool(ids) and not missing and all(math.isfinite(d) and d <= tolerance for d in gaps.values()))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('pid', type=int)
    parser.add_argument('kind', choices=('fights', 'structure', 'bt_areas', 'gazers', 'boss', 'porter_action'))
    parser.add_argument('record', nargs='?', type=int)
    args = parser.parse_args()
    if args.kind == 'structure' and args.record is None:
        parser.error('structure needs a record id')
    process = Process(args.pid)
    try:
        if args.kind == 'structure':
            value = structure(process.read, process.base, args.record)
        else:
            value = {'fights': fights, 'bt_areas': bt_areas, 'gazers': gazers, 'boss': boss, 'porter_action': porter_action}[args.kind](process.read, process.base)
        print(json.dumps(value))
    finally:
        process.close()


if __name__ == '__main__':
    main()
