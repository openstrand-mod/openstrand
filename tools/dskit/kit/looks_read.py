"""Native Windows: a game's looks state from process memory, and (lab only) setting the porter's looks for a live check.

Usage:
  looks_read.py PID porter                 the porter's outfit bytes, exos index, body variant (what the mod sends)
  looks_read.py PID body ADDR_HEX          the suit colour shader variable and the variation components of a body entity
                                           (a copy of another player: `gear 9` prints its address, decimal)
  looks_read.py PID heads ADDR_HEX|porter  every direct child of a body (or the local porter) with its helper, visibility,
                                           component resource name/hash, cap/glasses role, live shader variables and applied
                                           ArtPartsVariation components (read-only head-item acceptance check)
  looks_read.py PID bb [PORTER_HEX]        the BB's stress, the porter's visual light table (where the game's stress
                                           update writes LightColor/LightIntensity) and the pod's ArtParts light entries
                                           (the mod's accessor), with the stress-driven inside pair and the static
                                           bottom pair kept apart (read-only)
  looks_read.py PID bbwatch SECONDS [PORTER_HEX]  sample `bb` for SECONDS: first, last and which candidate values changed
                                           (read-only; raise the BB's stress while it runs)
  looks_read.py PID snapshot [BODY_HEX]    one read-only JSON snapshot of porter, porter_heads, and (with BODY_HEX) body
                                           and body_heads
  looks_read.py PID gear [BODY_HEX|porter] every direct child of a body (or the local porter) with its entity/mover class,
                                           helper, ordinal, worn index, pod flag, applied ArtPartsVariation components,
                                           held ArtPartsVariationResource GUID ids (`resourcesOf`), live shader variables
                                           and (on a pod) inside vs static bottom light candidates (read-only E7 check)
  looks_read.py PID pose [BODY_HEX|porter] every direct child with a helper: its pose in the body's frame, its mover's local
                                           matrix (+60) and identity flag (+a0), and a second piece on the same helper (the
                                           baby on the pod's HLP_Bbp) in the first one's frame (read-only: a copy against the
                                           porter's own piece)
  looks_read.py PID gearlooks [BODY_HEX]   one read-only JSON snapshot for E7: porter_gear, porter_held_variation_ids,
                                           bb (stress, visual table and local pod ArtParts), and (with BODY_HEX) body_gear
                                           and body_pod
  looks_read.py PID accessories            the porter's outfit bytes and every cosmetic head accessory of its inventory (index, type, name,
                                           worn flag): what the mod's own-look feature (mod/ownlook.h) reads and writes (read-only)
  looks_read.py PID set KEY=N [KEY=N..]    write the porter's bytes (read-modify-write, one byte each); keys: suit cap exos
                                           lens0 lens1 frame0 frame1 variant. A lab test of the SENDER side: the game is not told.
Offsets: mod/looks.h (inventory +4bdc..+4be1, exos at porter +a60+3a50, streaming variant +74); the shader variable table is
art parts data (+180) -> +f0 object, count +50, entries at +58 of 0x28 bytes (key +0, hash +8, value float[count] +c,\ncount +1c) whose key's low half is the variable's hash 0x2967e719 (0x284cda0 and 0x22bdcc0 write the same entry).

The cap/glasses head items are found by the CRC32C the game computes over the accessory component resource's name
(0x190D040, masked to 31 bits; cached at the string's text-0xc, -1 until first asked). The names are cap00..cap02 and
glasses_a..glasses_d. The game's colour handler 0x284CEB0 applies the outfit bytes only to cap00, glasses_a and
glasses_b: a copy named cap01/cap02/glasses_c/d is not one of the components that handler colours (the map 0x283EF40
knows them as other parts). The outfit bytes 0x17 and 0x18 are special (the setters 0x284AA30/0x284ABF0 apply a mesh
resource on the standard item), 0xff is none, and cap 0 means no cap. A live
acceptance run therefore separates the three failures:
  1. sample: `porter` on the sender must show a real cap colour (1..14) and/or glasses lens/frame for A or B, not
     0xff, 0x17 or 0x18;
  2. relay: `body BODY` on the receiver shows the suit-colour entry (hash 0x2967e719) after `LOOKS ... suit colour set`;
  3. render: `heads BODY` on the receiver shows the head-item copy and its role. If it is cap00/glasses_a/glasses_b
     and the mod logs no `LOOKS ... set`, the native call was refused or not made; if it is cap01/cap02/glasses_c/d,
     the sender is wearing a head item the game does not colour, so the run must use cap00/glasses_a/glasses_b.

Offsets and tags: mod/looks.h and mod/game_offsets.md "Suit colour, cap and glasses: where they live (E1)".
Read-only except `set`."""
import ctypes
import json
import math
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from progress_read import Proc, porter_entity  # noqa: E402

INV, STREAM, EXOS = 0x54c8, 0x54f8, 0xa60 + 0x3a50
OUTFIT = 0x4bdc
NAMES = ('lens0', 'lens1', 'frame0', 'frame1', 'cap', 'suit')
HASH = 0x2967e719
# ArtPartsData and ArtPartsVariation layout (mod/gearlook.h, build 13300582).
ENTITY_APD, APD_OWNER, APD_SV = 0x180, 0x48, 0xf0
SV_APD, SV_COUNT, SV_ENTRIES, SV_ENTRY_SIZE = 0x80, 0x50, 0x58, 0x28
APD_VTABLE, VARIATION_VTABLE, VARIATION_RESOURCE_VTABLE, SV_VTABLE = 0x3cf2b18, 0x3cf4850, 0x3cf4798, 0x3cf4bc0
VARIATION_APPLIED, RESOURCE_GUID = 0x50, 0x08
HASH_DITHER = 0x42a726aa
EXCLUDED_GEARLOOK_HASHES = frozenset({HASH_DITHER, HASH})
MAX_LIVE_ENTRIES = 128
# Gear entity/mover vtables and piece bounds (mod/gamelayout.h, mod/gear.h, build 13300582).
ENTITY_VTABLE, BACKPACK_VTABLE = 0x3d04050, 0x3dcb9e0
HELPER_MOVER_VTABLE, BACKPACK_MOVER_VTABLE = 0x3d0b140, 0x3ded730
GEAR_MAX_PIECES = 24
# The BB pod's light shader variables (mod/gearlook.h; game_offsets.md "Gear looks and the BB pod light"). The pod's
# animated shader event resources select them by TargetParam: EDSBBPodShaderFloat3Type.LightColor/BottomLightColor and
# EDSBBPodShaderFloat1Type.LightIntensity/BottomLightIntensity. The game's pod update 0x27F9290 changes the inside light
# (the `light` pair) with the BB's stress; the bottom pair comes from the inventory resource's display colour and stays.
BB_PARAMS, BB_STRESS, BB_MAX = 0x54c0, 0x4334, 0xfb0
BB_POD = 0x4d48
ENTITY_REFERENCE = 0x20    # the inventory holds the game's entity reference: the pod entity's address + 0x20 (28 live readings)
BB_BLACK, BB_BLACK_MASK = 0x4c81, 0x08   # unverified in game_offsets.md; read passively only
BB_POD_VTABLE = 0x3da3700
# The exact guards mod/gearlook.cpp readBb/isPodEntity use before trusting the porter's pod pointer.
MAX_COMPONENTS = 256        # gear::MaxComponents (mod/gear.h); isPodEntity rejects count > this
PARAMS_VTABLE = 0x3d7cb10   # game::DSPlayerParamComponent::Vtable (mod/gamelayout.h)
INVENTORY_VTABLE = 0x3d81a88  # gear::InventoryVtable (mod/gear.h)
COMPONENT_OWNER = 0x48      # mod/gearlook.h ComponentOwner: a component's back-link to its entity
BB_LIGHT = {'colour': 0x4358c509, 'intensity': 0x381eb25b}
BB_BOTTOM = {'colour': 0x0978e0a1, 'intensity': 0x2b11751d}
BB_PARAM_HASHES = {0x0e31c57a: 'GridMask', 0x79c2f0fa: 'Black', 0x00094f9e: 'FadeRange',
                   0x4358c509: 'LightColor', 0x381eb25b: 'LightIntensity',
                   0x0978e0a1: 'BottomLightColor', 0x2b11751d: 'BottomLightIntensity'}
# The game's own stress update (`0x27F9290`) writes the pod light into the porter's visual shader-variable table, not the
# pod entity's ArtParts: `porter+0xa60`, bank 0 at +0x2150, 9 entries of 0x50. Entry: target colour +0x00 (0x1426B8A00),
# hash +0x20, target values +0x28/+0x2c (0x1426B8A70), flags +0x38 (bit 2 live); the getters read the current values at
# +0x10 (0x1426998B0), +0x24 (0x142697FC0) and +0x30/+0x34 (0x142699830). The pod's ArtParts entries are read too (the
# accessor mod/gearlook.cpp uses), so the diagnostic shows whether the two agree.
BB_VISUAL, BB_VISUAL_ENTRY, BB_VISUAL_STRIDE, BB_VISUAL_ENTRIES = 0xa60, 0x2150, 0x50, 9
BB_VISUAL_HASH, BB_VISUAL_FLAGS = 0x20, 0x38
# The accessory component resource names the game hashes (0x190D040) and compares/maps: 0x284CEB0 colours only the
# first three; 0x283EF40 knows all seven (cap00/cap01/cap02 and glasses_a..d). The values are the CRC32C, 31 bits.
TAGS = {0x6322d3ac: 'cap00', 0x114950af: 'cap01', 0x0219a35b: 'cap02',
        0x619bd36c: 'glasses_a', 0x72cb2098: 'glasses_b',
        0x00a0a39b: 'glasses_c', 0x546ac770: 'glasses_d'}
COLOUR_ROLES = {'cap00': 'cap', 'glasses_a': 'glasses_a', 'glasses_b': 'glasses_b'}


def _crc32c_table():
    table = []
    for i in range(256):
        v = i
        for _ in range(8):
            v = (v >> 1) ^ 0x82F63B78 if v & 1 else v >> 1
        table.append(v)
    return tuple(table)


_CRC32C = _crc32c_table()


def crc32c(data, acc=0):
    """The game's crc32 instruction chain: CRC32C (Castagnoli), start `acc`, no inversion."""
    for b in data:
        acc = _CRC32C[(acc ^ b) & 0xff] ^ (acc >> 8)
    return acc & 0xffffffff


def name_hash(cache, data):
    """The game's cached name hash: the cached value unless -1; else CRC32C of the bytes, 31 bits. 0: nothing."""
    if cache != 0xffffffff:
        return cache
    if not data:
        return 0
    return crc32c(data) & 0x7fffffff


def tag_name(hash_):
    """The head-item resource name for a known tag, or None."""
    return TAGS.get(hash_)


def tag_role(hash_):
    """The cap/glasses role the game's colour handler applies to this tag, or None."""
    return COLOUR_ROLES.get(TAGS.get(hash_))


def fnv1a64(data):
    """Standard 64-bit FNV-1a over bytes (common/hash.h fnv1a64Bytes, mod/gearlook.cpp guidId)."""
    h = 0xcbf29ce484222325
    for b in data:
        h = ((h ^ b) * 0x100000001b3) & 0xffffffffffffffff
    return h


def shader_vars_state(p, entity):
    """Live ArtPartsShaderVariableComponent entries on ENTITY (mod/gearlook.cpp liveVars, read-only).

    Returns (art, holder, entries) where each entry has key, hash, part, count and floats.
    When p.base is non-zero, verifies ArtPartsData/SV vtables and owner/back links as the mod does."""
    art = p.q(entity + ENTITY_APD)
    if not art:
        return 0, 0, []
    base = getattr(p, 'base', 0)
    if base and (p.q(art) != base + APD_VTABLE or p.q(art + APD_OWNER) != entity):
        return art, 0, []
    holder = p.q(art + APD_SV)
    if not holder:
        return art, 0, []
    if base and (p.q(holder) != base + SV_VTABLE or p.q(holder + SV_APD) != art):
        return art, holder, []
    raw_count = p.rd(holder + SV_COUNT, 4)
    if len(raw_count) != 4:
        return art, holder, []
    count = struct.unpack('<i', raw_count)[0]
    arr = p.q(holder + SV_ENTRIES)
    if not arr or count <= 0 or count > MAX_LIVE_ENTRIES:
        return art, holder, []
    raw = p.rd(arr, count * SV_ENTRY_SIZE)
    by_key = {}
    for i in range(len(raw) // SV_ENTRY_SIZE):
        row = raw[i * SV_ENTRY_SIZE:(i + 1) * SV_ENTRY_SIZE]
        key, h = struct.unpack_from('<QI', row, 0)
        floats = struct.unpack_from('<4f', row, 0x0c)
        n, removed = row[0x1c], row[0x20]
        if removed or not (1 <= n <= 4) or not h:
            continue
        vals = list(floats[:n])
        if not all(math.isfinite(f) for f in vals):
            continue
        part = (key >> 50) & 0x1ff
        by_key[(h, part)] = {'key': hex(key), 'hash': hex(h), 'part': part, 'count': n,
                             'floats': [round(f, 4) for f in vals]}
    return art, holder, [by_key[k] for k in sorted(by_key)]


def variations_state(p, entity, limit=64):
    """Applied ArtPartsVariation components on ENTITY (mod/gearlook.cpp appliedOf, read-only)."""
    base = getattr(p, 'base', 0)
    if not base:
        return []
    cnt, arr = p.u32(entity + 0x90), p.q(entity + 0x98)
    out = []
    for i in range(min(cnt, limit) if arr else 0):
        c = p.q(arr + 8 * i)
        if not c or p.q(c) != base + VARIATION_VTABLE or p.q(c + 0x48) != entity:
            continue
        applied = p.rd(c + VARIATION_APPLIED, 1)
        if not applied or applied[0] == 0:
            continue
        res = p.q(c + 0x30)
        if not res or p.q(res) != base + VARIATION_RESOURCE_VTABLE:
            continue
        guid = p.rd(res + RESOURCE_GUID, 16)
        if len(guid) != 16:
            continue
        out.append({'component': hex(c), 'resource': hex(res), 'guid': guid.hex(), 'guid_id': hex(fnv1a64(guid))})
    out.sort(key=lambda r: (r['guid_id'], r['component']))
    return out


def held_variations_of(p, entity, limit=256):
    """ArtPartsVariationResource GUID ids reachable from ENTITY without loading anything (mod/gearlook.cpp resourcesOf).

    Checks applied variation components' resources and the first 0x200 bytes of each owned component's resource
    (direct pointer or {count, cap, data} array of variation resources). Read-only."""
    base = getattr(p, 'base', 0)
    if not entity or not base:
        return []
    cnt, arr = p.u32(entity + 0x90), p.q(entity + 0x98)
    if not arr or cnt > 256:
        return []
    found = set()

    def take(res):
        if not res or p.q(res) != base + VARIATION_RESOURCE_VTABLE:
            return
        guid = p.rd(res + RESOURCE_GUID, 16)
        if len(guid) == 16:
            found.add(hex(fnv1a64(guid)))

    for row in variations_state(p, entity, limit=min(cnt, limit)):
        found.add(row['guid_id'])

    for i in range(min(cnt, limit)):
        c = p.q(arr + 8 * i)
        if not c or p.q(c + 0x48) != entity:
            continue
        res = p.q(c + 0x30)
        if not res:
            continue
        buf = p.rd(res, 0x200)
        if len(buf) != 0x200:
            continue
        for k in range(0, 0x200, 8):
            take(struct.unpack_from('<Q', buf, k)[0])
            if k + 16 <= 0x200:
                arr_cnt, arr_cap, data = struct.unpack_from('<IIQ', buf, k)
                if 1 <= arr_cnt <= 64 and arr_cap >= arr_cnt and arr_cap <= 4096 and data > 0x10000 and (data & 7) == 0:
                    el_raw = p.rd(data, 8 * arr_cnt)
                    if len(el_raw) == 8 * arr_cnt:
                        els = struct.unpack(f'<{arr_cnt}Q', el_raw)
                        if els[0] and p.q(els[0]) == base + VARIATION_RESOURCE_VTABLE:
                            for el in els:
                                take(el)
    return sorted(found)


def bb_art_candidates(entries):
    """Split a pod entity's ArtParts shader-variable entries into the inside-light and static-bottom candidates."""
    by_hash = {int(e['hash'], 16): e for e in entries}
    out = {'light': {}, 'bottom': {}}
    for name, pair in (('light', BB_LIGHT), ('bottom', BB_BOTTOM)):
        for role, h in pair.items():
            row = by_hash.get(h)
            out[name][role] = {'hash': hex(h), 'name': BB_PARAM_HASHES.get(h),
                               'present': row is not None,
                               'part': row['part'] if row else None,
                               'count': row['count'] if row else None,
                               'floats': row['floats'] if row else None}
    return out


def f32(p, address):
    """One little-endian float, None when unreadable."""
    raw = p.rd(address, 4)
    return struct.unpack('<f', raw)[0] if len(raw) == 4 else None


def is_pod(p, entity):
    """True when a component of ENTITY is a DSBBPodComponent (mod/gearlook.cpp isPodEntity, exact: count at +0x90,
    array at +0x98, at most gear::MaxComponents=256, and a component's vtable is image base + 0x3da3700)."""
    if not entity:
        return False
    count, array = p.u32(entity + 0x90), p.q(entity + 0x98)
    if not array or count > MAX_COMPONENTS:
        return False
    base = getattr(p, 'base', 0)
    for i in range(count):
        comp = p.q(array + 8 * i)
        if comp and p.q(comp) == base + BB_POD_VTABLE:
            return True
    return False


def pod_components(p, entity):
    """(component count, components whose vtable is a DSBBPodComponent) under the exact isPodEntity bound. This is
    the diagnostic that tells 'no pod component' apart from 'unreadable/invalid entity'."""
    if not entity:
        return 0, 0
    count, array = p.u32(entity + 0x90), p.q(entity + 0x98)
    if not array or count > MAX_COMPONENTS:
        return count, 0
    base = getattr(p, 'base', 0)
    matching = 0
    for i in range(count):
        comp = p.q(array + 8 * i)
        if comp and p.q(comp) == base + BB_POD_VTABLE:
            matching += 1
    return count, matching


def find_pod_child(p, root, limit=64):
    """First direct child of ROOT (the porter or a partner body) that carries a DSBBPodComponent, by is_pod. This is
    the pod the game actually loaded under the entity hierarchy; the inventory's own reference (+0x4d48) names the same one."""
    child, n = p.q(root + 0x78), 0
    while child and n < limit:
        if is_pod(p, child):
            return child
        child, n = p.q(child + 0x80), n + 1
    return 0


def verified_component(p, address, vtable_rva, owner):
    """The mod's readBb guard for one component: the image base + RVA vtable and a back-link to OWNER."""
    if not address:
        return False
    return p.q(address) == getattr(p, 'base', 0) + vtable_rva and p.q(address + COMPONENT_OWNER) == owner


def bb_visual_table(p, porter):
    """The porter's visual shader-variable table entries by hash (read-only; mod/game_offsets.md addresses)."""
    out = {}
    if not porter:
        return out
    base = porter + BB_VISUAL + BB_VISUAL_ENTRY
    for i in range(BB_VISUAL_ENTRIES):
        at = base + i * BB_VISUAL_STRIDE
        h = p.u32(at + BB_VISUAL_HASH)
        if not h:
            continue
        raw = p.rd(at + BB_VISUAL_FLAGS, 1)
        flags = raw[0] if raw else 0

        def f(off):
            v = f32(p, at + off)
            return round(v, 4) if v is not None and math.isfinite(v) else None

        out[h] = {'hash': hex(h), 'name': BB_PARAM_HASHES.get(h), 'entry': hex(at),
                  'flags': hex(flags), 'live': bool(flags & 2),
                  # target values the game writes, and the current values its getters read
                  'target_colour': [f(0x00), f(0x04), f(0x08)], 'target_values': [f(0x28), f(0x2c)],
                  'current_colour': [f(0x10), f(0x14), f(0x18)], 'current_values': [f(0x24), f(0x30), f(0x34)]}
    return out


def bb_state(p, porter=0):
    """The porter's BB stress and the pod's light shader variables (read-only).

    Two tables are reported because the game and the mod use different ones:
      visual  porter+0xa60: where the game's stress update 0x27F9290 writes LightColor/LightIntensity (the target and
              current fields); the game's own pod uses this.
      art     the pod entity's ArtPartsShaderVariableComponent: the accessor mod/gearlook.cpp reads and writes.
    Both are split into the two candidates:
      light  (inside): 0x4358C509 LightColor,         0x381EB25B LightIntensity         - the game's stress light
      bottom:          0x0978E0A1 BottomLightColor,  0x2B11751D BottomLightIntensity - the static bottom light

    The inventory pod pointer (+0x4d48) is unverified in game_offsets.md, so the exact guards mod/gearlook.cpp readBb
    uses are reported too: params_verified/inventory_verified (vtable + owner), pod_component_count and
    pod_matching_components, and gear_pod, the porter's own loaded child that carries a DSBBPodComponent. A nonzero
    inventory pointer whose exact guard fails is not a pod; `pod_is_pod` then stays false so the smoke cannot call a
    nonzero object a readable BB.

    Run it at two stress levels, or run bbwatch, to see which pair the game changes. Nothing is written."""
    if not porter:
        porter = porter_entity(p, p.base)
    out = {'porter': hex(porter) if porter else None, 'params': None, 'inventory': None, 'pod': None,
           'pod_is_pod': False, 'params_verified': False, 'inventory_verified': False,
           'pod_guard': None, 'pod_component_count': None, 'pod_matching_components': None,
           'gear_pod': None, 'gear_pod_is_pod': False,
           'stress': None, 'max': None, 'percent': None,
           'visual': {'entries': [], 'candidates': {'light': {}, 'bottom': {}}},
           'art': {'data': None, 'holder': None, 'entries': [], 'candidates': {'light': {}, 'bottom': {}}}}
    if not porter:
        return out
    params, inv = p.q(porter + BB_PARAMS), p.q(porter + INV)
    out['params'] = hex(params) if params else None
    out['inventory'] = hex(inv) if inv else None
    out['params_verified'] = verified_component(p, params, PARAMS_VTABLE, porter)
    out['inventory_verified'] = verified_component(p, inv, INVENTORY_VTABLE, porter)
    if params:
        stress, maximum = f32(p, params + BB_STRESS), f32(p, params + BB_MAX)
        if stress is not None and maximum is not None and math.isfinite(stress) and math.isfinite(maximum):
            out['stress'], out['max'] = round(stress, 4), round(maximum, 4)
            if maximum > 0:
                out['percent'] = int(round(min(1.0, max(0.0, stress / maximum)) * 20) * 5)
    visual = bb_visual_table(p, porter)
    out['visual']['entries'] = [visual[h] for h in sorted(visual)]
    for name, pair in (('light', BB_LIGHT), ('bottom', BB_BOTTOM)):
        for role, h in pair.items():
            row = visual.get(h)
            out['visual']['candidates'][name][role] = {'hash': hex(h), 'name': BB_PARAM_HASHES.get(h),
                                                       'present': row is not None, 'entry': row}
    pod = p.q(inv + BB_POD) if inv else 0
    pod = pod - ENTITY_REFERENCE if pod > ENTITY_REFERENCE else 0
    out['pod'] = hex(pod) if pod else None
    # The exact isPodEntity guard, but only after the inventory component itself passes readBb's vtable/owner check
    # (the mod returns no BB at all when that fails).
    pod_count, pod_matching = pod_components(p, pod)
    out['pod_component_count'], out['pod_matching_components'] = pod_count, pod_matching
    out['pod_is_pod'] = bool(out['inventory_verified'] and pod_matching > 0)
    if pod_is_pod := out['pod_is_pod']:
        out['pod_guard'] = 'pod_component_found'
    elif not inv:
        out['pod_guard'] = 'no_inventory'
    elif not out['inventory_verified']:
        out['pod_guard'] = 'inventory_unverified'
    elif not pod:
        out['pod_guard'] = 'no_pod_pointer'
    elif pod_count > MAX_COMPONENTS:
        out['pod_guard'] = 'component_count_out_of_range'
    elif pod_matching:
        out['pod_guard'] = 'pod_component_found'
    else:
        out['pod_guard'] = 'no_pod_component'
    gear_pod = find_pod_child(p, porter) if porter else 0
    out['gear_pod'] = hex(gear_pod) if gear_pod else None
    out['gear_pod_is_pod'] = bool(gear_pod)
    art, holder, entries = shader_vars_state(p, pod) if pod else (0, 0, [])
    out['art']['data'] = hex(art) if art else None
    out['art']['holder'] = hex(holder) if holder else None
    out['art']['entries'] = [{'hash': e['hash'], 'name': BB_PARAM_HASHES.get(int(e['hash'], 16)),
                              'part': e['part'], 'count': e['count'], 'floats': e['floats']} for e in entries]
    out['art']['candidates'] = bb_art_candidates(entries)
    return out


def bb_diff(before, after):
    """Values that differ between two bb_state snapshots, e.g. {'visual_light_intensity': {before, after}}.

    The key starts with the table (`visual` for the game's own stress update, `art` for the mod's accessor) so a run
    shows both which candidate the stress moves and whether the ArtParts copy agrees."""
    out = {}
    for table in ('visual', 'art'):
        for name in ('light', 'bottom'):
            for role in ('colour', 'intensity'):
                a = before.get(table, {}).get('candidates', {}).get(name, {}).get(role, {})
                b = after.get(table, {}).get('candidates', {}).get(name, {}).get(role, {})
                if a != b:
                    out[f'{table}_{name}_{role}'] = {'before': a, 'after': b}
    return out


def porter_state(p):
    ent = porter_entity(p, p.base)
    if not ent:
        return None
    inv, sc = p.q(ent + INV), p.q(ent + STREAM)
    raw = p.rd(inv + OUTFIT, 6)
    out = {'porter': hex(ent), 'inventory': hex(inv), 'exos': (p.rd(ent + EXOS, 1) or b'\xff')[0],
           'variant': (p.rd(sc + 0x74, 1) or b'\xff')[0]}
    out.update({n: raw[i] for i, n in enumerate(NAMES)} if len(raw) == 6 else {})
    return out


# The inventory's accessory list (mod/ownlook.h, mod/game_offsets.md "The player's accessory list and own look"): 64 entries of 0x40 bytes
# at +0x37F9, the type at +0, the worn flag at +0x1D. Only the head cosmetics the own-look feature keeps are listed.
ACC_LIST, ACC_STRIDE, ACC_WORN, ACC_COUNT = 0x37f9, 0x40, 0x1d, 64
COSMETIC = {0x0d: 'glasses_a', 0x0e: 'glasses_b', 0x0f: 'cap', 0x24: 'santa_cap', 0x31: 'headcrab', 0x32: 'hair_ornament', 0x35: 'cyphead'}


def accessory_rows(raw):
    """The cosmetic entries of the accessory list's bytes: [{index, type, name, worn}] in list order."""
    rows = []
    for i in range(len(raw) // ACC_STRIDE):
        t, w = raw[i * ACC_STRIDE], raw[i * ACC_STRIDE + ACC_WORN]
        if t in COSMETIC:
            rows.append({'index': i, 'type': t, 'name': COSMETIC[t], 'worn': w})
    return rows


def accessories_state(p):
    st = porter_state(p)
    if not st or not st.get('inventory'):
        return None
    inv = int(st['inventory'], 16)
    raw = p.rd(inv + ACC_LIST, ACC_COUNT * ACC_STRIDE)
    out = {n: st[n] for n in NAMES if n in st}
    out.update({'inventory': st['inventory'], 'accessories': accessory_rows(raw) if len(raw) == ACC_COUNT * ACC_STRIDE else []})
    return out


def body_state(p, body):
    vt = p.q(body)
    art = p.q(body + 0x180)
    holder = p.q(art + 0xf0) if art else 0
    out = {'body': hex(body), 'vtable_rva': hex(vt - p.base) if vt else None, 'art': hex(art), 'holder': hex(holder), 'colour_entries': []}
    if holder:
        count, arr = p.i32(holder + 0x50), p.q(holder + 0x58)
        out['table_count'] = count
        if arr and 0 <= count <= 4096:
            raw = p.rd(arr, count * 0x28)
            for i in range(len(raw) // 0x28):
                row = raw[i * 0x28:(i + 1) * 0x28]
                key = struct.unpack_from('<Q', row, 0)[0]
                if key & 0xffffffff == HASH:
                    # entry: +0 key, +8 hash, +c float[count] (0x22bdcc0 copies the value there), +1c count
                    out['colour_entries'].append({'key': hex(key), 'value': round(struct.unpack_from('<f', row, 0xc)[0], 3), 'count': row[0x1c],
                                                  'floats': [round(f, 3) for f in struct.unpack_from('<4f', row, 0xc)]})
    n, comps = p.u32(body + 0x90), p.q(body + 0x98)
    res = []
    if comps and n <= 512:
        raw = p.rd(comps, n * 8)
        for i in range(len(raw) // 8):
            c = struct.unpack_from('<Q', raw, i * 8)[0]
            if c and p.q(c + 0x48) == body:
                res.append(hex(p.q(c + 0x30)))
    out['components'] = n
    out['component_resources'] = res
    return out


def cstring(p, address, limit=64):
    """A bounded printable C string, empty when unreadable."""
    if not address:
        return ''
    raw = p.rd(address, limit)
    text = raw.split(b'\0', 1)[0]
    return ''.join(chr(b) if 32 <= b < 127 else '?' for b in text)


def heads_state(p, body, limit=64):
    """The depth-one children of a body and each component's head-item name and role (mod/looks.cpp headsOf).

    Reads the same fields the mod does, but computes the name hash when the string's cache is still -1: a fresh
    copy has not asked for its hash yet, so a cache-only read reports no tag and hides a working cap/glasses copy.
    """
    rows, child, n = [], p.q(body + 0x78), 0
    while child and n < limit:
        comps = []
        cnt, arr = p.u32(child + 0x90), p.q(child + 0x98)
        for i in range(min(cnt, 64) if arr else 0):
            c = p.q(arr + 8 * i)
            if not c:
                continue
            owner, res = p.q(c + 0x48), p.q(c + 0x30)
            text = p.q(res + 0x20) if res else 0
            cache = p.u32(text - 0xc) if text else 0
            length = p.u32(text - 8) if text else 0
            data = p.rd(text, length) if text and 0 < length <= 256 else b''
            h = name_hash(cache, data)
            comps.append({'component': hex(c), 'owner': hex(owner), 'resource': hex(res),
                          'text': hex(text), 'cache': hex(cache), 'computed': cache == 0xffffffff,
                          'name': cstring(p, text) if text else '',
                          'hash': hex(h) if h else None, 'tag': tag_name(h), 'role': tag_role(h)})
        flags = p.q(child + 0x88)
        mover = p.q(child + 0xb0)
        nameptr = p.q(mover + 0xb0) if mover else 0
        art, holder, shader_vars = shader_vars_state(p, child)
        variations = variations_state(p, child)
        rows.append({'child': hex(child), 'helper': cstring(p, nameptr), 'flags': hex(flags),
                     'visible': bool(flags & 0x2), 'components': cnt, 'component_rows': comps,
                     'tags': [r['hash'] for r in comps if r['hash']],
                     'roles': [r['role'] for r in comps if r['role']],
                     'art': hex(art), 'holder': hex(holder),
                     'shader_vars': shader_vars, 'variations': variations})
        child, n = p.q(child + 0x80), n + 1
    return rows


def snapshot_state(p, body=0):
    """One read-only snapshot: local porter outfit + heads, and optional partner body + heads."""
    porter = porter_state(p)
    porter_ent = int(porter['porter'], 16) if porter else 0
    return {'porter': porter,
            'porter_heads': heads_state(p, porter_ent) if porter_ent else [],
            'body': body_state(p, body) if body else None,
            'body_heads': heads_state(p, body) if body else []}


def gear_state(p, root, is_porter=False, limit=64):
    """Direct gear children of ROOT (local porter or partner body) with ArtParts variations, held variation resources,
    live shader variables and pod light candidates (read-only; mod/gear.h & mod/gearlook.h)."""
    if not root:
        return []
    base = getattr(p, 'base', 0)
    rows, child, n = [], p.q(root + 0x78), 0
    helper_counts = {}
    worn_index = 0
    while child and n < limit:
        vt = p.q(child)
        vt_rva = (vt - base) if (base and vt >= base) else None
        if vt_rva == ENTITY_VTABLE:
            entity_kind = 'entity'
        elif vt_rva == BACKPACK_VTABLE:
            entity_kind = 'backpack'
        else:
            entity_kind = 'other' if base else 'unknown'
        flags = p.q(child + 0x88)
        visible = bool(flags & 0x2)
        mover = p.q(child + 0xb0)
        mover_vt = p.q(mover) if mover else 0
        mover_rva = (mover_vt - base) if (base and mover_vt >= base) else None
        if mover_rva == HELPER_MOVER_VTABLE:
            mover_kind = 'plain'
        elif mover_rva == BACKPACK_MOVER_VTABLE:
            mover_kind = 'backpack'
        else:
            mover_kind = 'other' if base else 'unknown'
        nameptr = p.q(mover + 0xb0) if mover else 0
        helper = cstring(p, nameptr)
        ordinal = None
        if helper:
            seen = helper_counts.get(helper, 0)
            ordinal = min(seen, 15)
            helper_counts[helper] = seen + 1
        copyable = bool(helper and entity_kind in ('entity', 'backpack') and mover_kind in ('plain', 'backpack'))
        widx = None
        if is_porter and copyable and visible and worn_index < GEAR_MAX_PIECES:
            widx = worn_index
            worn_index += 1
        pod = is_pod(p, child)
        art, holder, raw_svs = shader_vars_state(p, child)
        shader_vars = []
        for e in raw_svs:
            h_int = int(e['hash'], 16)
            shader_vars.append(dict(e, name=BB_PARAM_HASHES.get(h_int), excluded=h_int in EXCLUDED_GEARLOOK_HASHES))
        variations = variations_state(p, child)
        held_ids = held_variations_of(p, child)
        rows.append({
            'entity': hex(child),
            'vtable_rva': hex(vt_rva) if vt_rva is not None else None,
            'entity_kind': entity_kind,
            'mover_kind': mover_kind,
            'helper': helper,
            'ordinal': ordinal,
            'flags': hex(flags),
            'visible': visible,
            'copyable': copyable,
            'worn_index': widx,
            'is_pod': pod,
            'art': hex(art),
            'holder': hex(holder),
            'variations': variations,
            'held_variation_ids': held_ids,
            'shader_vars': shader_vars,
            'bb_candidates': bb_art_candidates(raw_svs) if pod else None,
        })
        child, n = p.q(child + 0x80), n + 1
    return rows


ENTITY_POSITION, ENTITY_ROTATION = 0xc8, 0xe0   # mod/gear.h EntityPosition (3 doubles), EntityRotation (9 floats, rows)
MOVER_LOCAL, MOVER_IDENTITY = 0x60, 0xa0        # AttachToHelperMover: the local Mat44 its update applies, and its identity flag


def entity_pose(p, entity):
    """(position, rows) of an entity's world pose, or None when unreadable or not finite."""
    raw_p, raw_r = p.rd(entity + ENTITY_POSITION, 24), p.rd(entity + ENTITY_ROTATION, 36)
    if len(raw_p) != 24 or len(raw_r) != 36:
        return None
    pos, rot = struct.unpack('<3d', raw_p), struct.unpack('<9f', raw_r)
    if not all(math.isfinite(v) for v in pos + rot):
        return None
    return list(pos), [list(rot[0:3]), list(rot[3:6]), list(rot[6:9])]


def pose_in(frame, pose):
    """POSE (position, rows) in FRAME's frame: the position along FRAME's rows and each of POSE's rows in FRAME's
    rows (the game's row convention: rows are the world axes of the local right, forward and up)."""
    (fp, fr), (pp, pr) = frame, pose
    d = [pp[k] - fp[k] for k in range(3)]
    at = [sum(fr[i][k] * d[k] for k in range(3)) for i in range(3)]
    rows = [[sum(pr[i][k] * fr[j][k] for k in range(3)) for j in range(3)] for i in range(3)]
    return at, rows


def _r(v, n=3):
    return [round(x, n) for x in v]


def pose_state(p, root, limit=64):
    """Every direct child of ROOT (the local porter or another player's body) with a helper: its pose in ROOT's frame,
    its mover's local matrix (+0x60) and identity flag (+0xa0), and for a second piece on the same helper (the baby on
    the pod's HLP_Bbp) its pose in the first piece's frame. Read-only: whether a copy stands as the porter's own piece."""
    base = getattr(p, 'base', 0)
    rp = entity_pose(p, root) if root else None
    out = {'root': hex(root) if root else None, 'root_pose': rp and {'at': _r(rp[0]), 'rows': [_r(r) for r in rp[1]]}, 'pieces': []}
    if not rp:
        return out
    child, n, first = p.q(root + 0x78), 0, {}
    while child and n < limit:
        mover = p.q(child + 0xb0)
        mover_vt = p.q(mover) if mover else 0
        rva = (mover_vt - base) if (base and mover_vt >= base) else None
        kind = 'plain' if rva == HELPER_MOVER_VTABLE else 'customized' if rva == BACKPACK_MOVER_VTABLE else ('vt ' + hex(rva) if rva is not None else 'none')
        helper = cstring(p, p.q(mover + 0xb0)) if mover else ''
        pose = entity_pose(p, child)
        if helper and pose:
            at, rows = pose_in(rp, pose)
            raw = p.rd(mover + MOVER_LOCAL, 64) if mover else b''
            local = list(struct.unpack('<16f', raw)) if len(raw) == 64 else None
            flag = p.rd(mover + MOVER_IDENTITY, 1) if mover else b''
            row = {'entity': hex(child), 'helper': helper, 'mover': kind, 'visible': bool(p.q(child + 0x88) & 0x2),
                   'at': _r(at), 'rows': [_r(r) for r in rows],
                   'mover_local': _r(local, 4) if local else None, 'mover_identity': flag[0] if len(flag) == 1 else None}
            if helper in first:
                fat, frows = pose_in(first[helper], pose)
                row['in_first'] = {'at': _r(fat), 'rows': [_r(r) for r in frows]}
            else:
                first[helper] = pose
            out['pieces'].append(row)
        child, n = p.q(child + 0x80), n + 1
    return out


def gearlooks_snapshot(p, body=0):
    """One read-only E7 snapshot: local porter worn gear, held variation resources, BB state (stress, visual table and
    local pod ArtParts), and optional partner body gear copies and pod copy."""
    porter = porter_entity(p, p.base)
    bb = bb_state(p, porter)
    black_raw = None
    if bb.get('inventory'):
        raw = p.rd(int(bb['inventory'], 16) + BB_BLACK, 1)
        if len(raw) == 1:
            black_raw = bool(raw[0] & BB_BLACK_MASK)
    porter_gear = gear_state(p, porter, is_porter=True) if porter else []
    body_gear = gear_state(p, body, is_porter=False) if body else []
    body_pod = next((r for r in body_gear if r['is_pod']), None)
    return {
        'porter': hex(porter) if porter else None,
        'porter_gear': porter_gear,
        'porter_held_variation_ids': held_variations_of(p, porter) if porter else [],
        'bb': bb,
        'bb_black_raw_unverified': black_raw,
        'body': hex(body) if body else None,
        'body_gear': body_gear,
        'body_pod': body_pod,
    }


def write_byte(pid, address, value):
    k = ctypes.WinDLL('kernel32', use_last_error=True)
    k.OpenProcess.restype = ctypes.c_void_p
    k.WriteProcessMemory.argtypes = (ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t))
    h = k.OpenProcess(0x0038 | 0x0400, False, pid)
    if not h:
        return False
    buf, got = ctypes.create_string_buffer(bytes([value])), ctypes.c_size_t()
    ok = k.WriteProcessMemory(ctypes.c_void_p(h), ctypes.c_void_p(address), buf, 1, ctypes.byref(got))
    k.CloseHandle(ctypes.c_void_p(h))
    return bool(ok) and got.value == 1


def main(argv):
    if len(argv) < 3:
        print(__doc__.strip())
        return 2
    pid, mode = int(argv[1]), argv[2]
    p = Proc(pid)
    try:
        if mode == 'porter':
            print(json.dumps(porter_state(p)))
        elif mode == 'body':
            print(json.dumps(body_state(p, int(argv[3], 16))))
        elif mode == 'heads':
            target = porter_entity(p, p.base) if len(argv) > 3 and argv[3] == 'porter' else int(argv[3], 16)
            print(json.dumps(heads_state(p, target) if target else []))
        elif mode == 'bb':
            porter = int(argv[3], 16) if len(argv) > 3 else 0
            print(json.dumps(bb_state(p, porter)))
        elif mode == 'bbwatch':
            seconds = float(argv[3]) if len(argv) > 3 else 2.0
            porter = int(argv[4], 16) if len(argv) > 4 else 0
            first = bb_state(p, porter)
            last, deadline = first, time.time() + max(0.0, seconds)
            while time.time() < deadline:
                time.sleep(0.25)
                last = bb_state(p, porter)
            print(json.dumps({'first': first, 'last': last, 'changed': bb_diff(first, last)}))
        elif mode == 'snapshot':
            body = int(argv[3], 16) if len(argv) > 3 else 0
            print(json.dumps(snapshot_state(p, body)))
        elif mode == 'gear':
            is_porter = len(argv) <= 3 or argv[3] == 'porter'
            target = porter_entity(p, p.base) if is_porter else int(argv[3], 16)
            print(json.dumps(gear_state(p, target, is_porter=is_porter) if target else []))
        elif mode == 'pose':
            target = porter_entity(p, p.base) if len(argv) <= 3 or argv[3] == 'porter' else int(argv[3], 16)
            print(json.dumps(pose_state(p, target)))
        elif mode == 'gearlooks':
            body = int(argv[3], 16) if len(argv) > 3 else 0
            print(json.dumps(gearlooks_snapshot(p, body)))
        elif mode == 'accessories':
            print(json.dumps(accessories_state(p)))
        elif mode == 'set':
            ent = porter_entity(p, p.base)
            inv = p.q(ent + INV) if ent else 0
            if not inv:
                print(json.dumps({'error': 'no porter'}))
                return 1
            done = {}
            for kv in argv[3:]:
                key, val = kv.split('=')
                val = int(val)
                if key == 'exos':
                    done[key] = write_byte(pid, ent + EXOS, val)
                elif key == 'variant':   # the streaming control's body variant: 0 is the porter suit (a short lab test of the sender's flag)
                    done[key] = write_byte(pid, p.q(ent + STREAM) + 0x74, val)
                elif key in NAMES:
                    done[key] = write_byte(pid, inv + OUTFIT + NAMES.index(key), val)
                else:
                    done[key] = 'unknown key'
            print(json.dumps({'written': done, 'now': porter_state(p)}))
        else:
            print(__doc__.strip())
            return 2
    finally:
        p.close()
    return 0


if __name__ == '__main__':
    raise SystemExit(main(sys.argv))
