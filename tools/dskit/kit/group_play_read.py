#!/usr/bin/env python3
"""Windows reader for deathphoto/spectate/pullfree/together, pinned build 13300582.

PID status CREATED_HEX [PID2 CREATED2_HEX] calls the loaded mod.dll's public
mod_status export. This requires CREATE_THREAD/VM_OPERATION/VM_WRITE as well as
read access: only a temporary thunk and JSON buffer are written, never gameplay
state. Exact process creation time is checked before the call. A timeout fails
closed and leaves the buffer allocated until the recorded game is stopped.
PID camera|body|struggle|probe|stack|cameraprobe|entity|entitydump [ENTITY_HEX] and the watch modes use query/read access
only. `entity` prints only the pose; `entitydump` reads the Decima class, the component table (each component's address,
class and owner) and the entity's type-id table, which is what a component-pointer cross-check needs.
Isolated Windows Python (-I) needs this folder explicitly on sys.path.
"""
import argparse
import json
import math
import os
import struct
import sys
import time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from groupstate import Process, porter, pointer, unpack, animation, vitals, blood, count
from vehicles2_read import pose


def export_address(read, base, wanted):
    if read(base, 2) != b'MZ':
        raise ValueError('not a PE image')
    pe = base + unpack(read, base + 0x3c, '<I')[0]
    if read(pe, 4) != b'PE\0\0' or unpack(read, pe + 24, '<H')[0] != 0x20b:
        raise ValueError('not PE32+')
    rva, size = unpack(read, pe + 24 + 112, '<II')
    if not rva or size < 40:
        raise ValueError('no exports')
    directory = base + rva
    functions, names, addresses, strings, ordinals = unpack(read, directory + 20, '<IIIII')
    if not 0 < names <= functions <= 65536:
        raise ValueError('invalid export counts')
    for i in range(names):
        name = base + unpack(read, base + strings + i * 4, '<I')[0]
        raw = bytearray()
        for j in range(128):
            byte = read(name + j, 1)
            if byte == b'\0': break
            raw.extend(byte)
        if raw.decode('ascii') != wanted: continue
        ordinal = unpack(read, base + ordinals + i * 2, '<H')[0]
        if ordinal >= functions: raise ValueError('invalid export ordinal')
        entry = unpack(read, base + addresses + ordinal * 4, '<I')[0]
        if not entry or rva <= entry < rva + size:
            raise ValueError('missing or forwarded export')
        return base + entry
    raise ValueError('mod_status export missing')


def status_thunk(function, buffer, capacity):
    # Windows x64 ABI: aligned stack plus 32-byte shadow space; LPTHREAD_START_ROUTINE.
    return (b'\x48\x83\xec\x28\x48\xb9' + struct.pack('<Q', buffer)
            + b'\xba' + struct.pack('<I', capacity) + b'\x48\xb8' + struct.pack('<Q', function)
            + b'\xff\xd0\x48\x83\xc4\x28\xc3')


class StatusProcess(Process):
    def __init__(self, pid, created):
        super().__init__(pid)
        c, k = self.c, self.kernel
        k.OpenProcess.argtypes = [c.c_ulong, c.c_int, c.c_ulong]
        k.CloseHandle.argtypes = [c.c_void_p]
        k.CloseHandle(self.handle)
        self.handle = k.OpenProcess(0x043a, False, pid)
        if not self.handle: raise OSError(c.get_last_error(), 'OpenProcess status')
        try:
            k.GetProcessTimes.argtypes = [c.c_void_p] + [c.c_void_p] * 4
            times = [c.c_uint64() for _ in range(4)]
            if not k.GetProcessTimes(self.handle, *[c.byref(t) for t in times]) or times[0].value != created:
                raise ValueError('recorded process identity differs')
            ps = c.WinDLL('psapi')
            modules = (c.c_void_p * 1024)(); needed = c.c_ulong()
            ps.EnumProcessModulesEx.argtypes = [c.c_void_p, c.c_void_p, c.c_ulong, c.c_void_p, c.c_ulong]
            ps.GetModuleFileNameExW.argtypes = [c.c_void_p, c.c_void_p, c.c_void_p, c.c_ulong]
            if not ps.EnumProcessModulesEx(self.handle, modules, c.sizeof(modules), c.byref(needed), 3):
                raise OSError('EnumProcessModulesEx')
            found = []
            for module in modules[:needed.value // c.sizeof(c.c_void_p)]:
                path = c.create_unicode_buffer(32768)
                if not ps.GetModuleFileNameExW(self.handle, module, path, len(path)): raise OSError('module path unreadable')
                if path.value.replace('\\', '/').split('/')[-1].lower() == 'mod.dll': found.append(module)
            if len(found) != 1: raise ValueError('expected one loaded mod.dll')
            self.function = export_address(self.read, found[0], 'mod_status')
            k.VirtualAllocEx.argtypes = [c.c_void_p, c.c_void_p, c.c_size_t, c.c_ulong, c.c_ulong]
            k.VirtualAllocEx.restype = c.c_void_p
            k.VirtualFreeEx.argtypes = [c.c_void_p, c.c_void_p, c.c_size_t, c.c_ulong]
            k.VirtualProtectEx.argtypes = [c.c_void_p, c.c_void_p, c.c_size_t, c.c_ulong, c.c_void_p]
            k.WriteProcessMemory.argtypes = [c.c_void_p, c.c_void_p, c.c_void_p, c.c_size_t, c.c_void_p]
            k.FlushInstructionCache.argtypes = [c.c_void_p, c.c_void_p, c.c_size_t]
            k.CreateRemoteThread.argtypes = [c.c_void_p, c.c_void_p, c.c_size_t, c.c_void_p, c.c_void_p, c.c_ulong, c.c_void_p]
            k.CreateRemoteThread.restype = c.c_void_p
            k.WaitForSingleObject.argtypes = [c.c_void_p, c.c_ulong]
            k.GetExitCodeThread.argtypes = [c.c_void_p, c.c_void_p]
        except BaseException:
            self.close()
            raise

    def status(self):
        c, k = self.c, self.kernel
        capacity = 65536
        memory = k.VirtualAllocEx(self.handle, None, capacity + 4096, 0x3000, 4)
        if not memory: raise OSError(c.get_last_error(), 'VirtualAllocEx status')
        thread = None; completed = True
        try:
            code = status_thunk(self.function, memory, capacity)
            written = c.c_size_t(); old = c.c_ulong()
            if not k.WriteProcessMemory(self.handle, memory + capacity, code, len(code), c.byref(written)) or written.value != len(code):
                raise OSError('status thunk write failed')
            if not k.VirtualProtectEx(self.handle, memory + capacity, 4096, 0x20, c.byref(old)):
                raise OSError('status thunk protection failed')
            if not k.FlushInstructionCache(self.handle, memory + capacity, len(code)):
                raise OSError('status thunk cache flush failed')
            before = time.monotonic() * 1000
            thread = k.CreateRemoteThread(self.handle, None, 0, memory + capacity, None, 0, None)
            if not thread: raise OSError(c.get_last_error(), 'CreateRemoteThread mod_status')
            completed = False
            if k.WaitForSingleObject(thread, 5000) != 0:
                raise TimeoutError('mod_status did not return; stop recorded game; scratch allocation retained')
            completed = True
            after = time.monotonic() * 1000
            size = c.c_ulong()
            if not k.GetExitCodeThread(thread, c.byref(size)) or not 2 <= size.value <= capacity:
                raise ValueError('mod_status failed or output exceeds buffer')
            raw = self.read(memory, size.value)
            if raw[-1:] != b'\0': raise ValueError('mod_status not terminated')
            return dict(status=json.loads(raw[:-1]), sampled_ms=(before + after) / 2, uncertainty_ms=(after - before) / 2)
        finally:
            if thread: k.CloseHandle(thread)
            if completed and not k.VirtualFreeEx(self.handle, memory, 0, 0x8000):
                raise OSError('status scratch allocation could not be freed')


def camera(read, base):
    me = porter(read, base); child = pointer(read, me + 0x78); found = []; seen = set()
    while child:
        if child in seen or len(seen) >= 128: raise ValueError('invalid camera child list')
        seen.add(child)
        if pointer(read, child + 0x70) != me: raise ValueError('camera child parent differs')
        if pointer(read, child) == base + 0x3d198e8: found.append(child)
        child = pointer(read, child + 0x80)
    if len(found) != 1: raise ValueError('camera not unique')
    return dict(entity=hex(found[0]), **pose(read, found[0]))


def camera_stack(read, base):
    """The local Player's camera stack, bottom to top (mod spectate.h readStack): i32 count +0xe8 (at most 32), entries
    pointer +0xf0, 24-byte weak entries whose target minus 0x20 is the camera (0: destroyed). Each camera's vtable
    (image-relative) and mode byte +0x39c are kept for diagnosis."""
    me = porter(read, base); manager = pointer(read, base + 0x7bc7568)
    n = count(read, manager + 0x38, 16); array = pointer(read, manager + 0x40); player = 0
    for i in range(n):
        p = pointer(read, array + 8 * i)
        if unpack(read, p + 0x88, '<I')[0] == 0 and pointer(read, p + 0x70) == me: player = p; break
    if not player: raise ValueError('local player not found')
    depth = count(read, player + 0xe8, 32)
    entries = pointer(read, player + 0xf0) if depth else 0
    cameras = []
    for i in range(depth):
        weak = pointer(read, entries + 0x18 * i); camera = weak - 0x20 if weak >= 0x20 else 0
        row = dict(entity=camera)
        if camera:
            row.update(vtable=hex(pointer(read, camera) - base), mode=unpack(read, camera + 0x39c, '<B')[0])
        cameras.append(row)
    return dict(player=hex(player), depth=depth, top=cameras[-1]['entity'] if cameras else 0, cameras=cameras)


THIRD_PERSON_TYPES = dict(ThirdPersonPlayerCameraComponent=0x4e99d50, DSThirdPersonPlayerCameraComponent=0x4bb25e0)


def type_name(read, base, vtable):
    """Decima class name of an object by its vtable: slot 0 is the type getter `lea rax,[rip+X]; ret` and the type
    record X names the class at +0x40. None when the getter has another shape."""
    try:
        getter = pointer(read, vtable); code = read(getter, 8)
        if len(code) != 8 or code[:3] != b'\x48\x8d\x05' or code[7] != 0xc3: return None
        record = getter + 7 + struct.unpack('<i', code[3:7])[0]
        raw = read(pointer(read, record + 0x40), 96).split(b'\0')[0]
        return raw.decode('ascii') if raw and raw.isascii() else None
    except (OSError, ValueError, struct.error): return None


def entity_dump(read, base, entity, most=96):
    """An entity's class, parent (+0x70), camera mode byte (+0x39c), the raw words +0x90..+0xb0, its component list
    (u32 count +0x90, pointers +0x98: each component's image-relative vtable, class name, owner +0x48 and the byte
    +0x211) and its sorted u16 type-id table (i32 count +0xa0, ids +0xa8), the table the game's lookup 0x22b2a60 reads."""
    vt = pointer(read, entity)
    row = dict(entity=hex(entity), vtable=hex(vt - base), cls=type_name(read, base, vt), parent=hex(pointer(read, entity + 0x70)),
               mode=unpack(read, entity + 0x39c, '<B')[0], words_90=[hex(pointer(read, entity + 0x90 + 8 * i)) for i in range(5)])
    try:
        n = unpack(read, entity + 0x90, '<I')[0]; array = pointer(read, entity + 0x98); components = []
        for i in range(min(n, most) if n <= 4096 else 0):
            c = pointer(read, array + 8 * i); item = dict(at=hex(c))
            if c:
                cv = pointer(read, c)
                item.update(vtable=hex(cv - base), cls=type_name(read, base, cv), owner=hex(pointer(read, c + 0x48)),
                            byte_211=unpack(read, c + 0x211, '<B')[0])
            components.append(item)
        row.update(component_count=n, components=components)
    except (OSError, ValueError, struct.error) as error: row['components_error'] = str(error)
    try:
        n = unpack(read, entity + 0xa0, '<i')[0]
        ids = list(struct.unpack(f'<{min(n, 256)}H', read(pointer(read, entity + 0xa8), 2 * min(n, 256)))) if 0 < n <= 4096 else []
        row.update(type_id_count=n, type_ids=ids)
    except (OSError, ValueError, struct.error) as error: row['type_ids_error'] = str(error)
    return row


def entity_resource(read, base, entity):
    """The resource behind an entity's reference at +0x58, resolved like the game's getter 0x1dde990: block = [+0x58],
    object = [block], loaded when bit 59 of [block+8] is set, resource = [object+0x20]. 0 when not loaded."""
    block = pointer(read, entity + 0x58); obj = pointer(read, block) if block else 0
    if not obj or not (pointer(read, block + 8) >> 59) & 1: return 0
    return pointer(read, obj + 0x20)


def resource_dump(read, base, resource, most=64):
    """A resource's class and its component-resource list (i32 count +0x90, the count the creator's post-step
    0x234f3e0 adds; pointers +0x98), each entry's class: which components an entity made from it would get."""
    vt = pointer(read, resource)
    row = dict(resource=hex(resource), vtable=hex(vt - base), cls=type_name(read, base, vt), words_90=[hex(pointer(read, resource + 0x90 + 8 * i)) for i in range(3)])
    try:
        n = unpack(read, resource + 0x90, '<i')[0]; array = pointer(read, resource + 0x98); items = []
        for i in range(min(n, most) if 0 <= n <= 4096 else 0):
            r = pointer(read, array + 8 * i); item = dict(at=hex(r))
            if r: rv = pointer(read, r); item.update(vtable=hex(rv - base), cls=type_name(read, base, rv))
            items.append(item)
        row.update(count=n, components=items)
    except (OSError, ValueError, struct.error) as error: row['components_error'] = str(error)
    return row


def camera_probe(read, base):
    """Spectate research (mod game_offsets.md, "Pushing a camera for the watched player"): the porter's camera, the
    local Player's camera at +0x180 (a weak reference: target - 0x20) and the stack, each camera dumped by entity_dump,
    with the third-person component type records' run-time ids (u16 id, u16 range) to match against the id tables."""
    stack = camera_stack(read, base); player = int(stack['player'], 16)
    porter_camera = int(camera(read, base)['entity'], 16)
    out = dict(stack=stack, porter_camera=entity_dump(read, base, porter_camera),
               types={name: dict(zip(('id', 'range'), unpack(read, base + rva, '<HH')), cls=type_name_at(read, base, base + rva))
                      for name, rva in THIRD_PERSON_TYPES.items()})
    weak = pointer(read, player + 0x180); out['player_180'] = hex(weak)
    if weak >= 0x20:
        try: out['player_180_camera'] = entity_dump(read, base, weak - 0x20)
        except (OSError, ValueError, struct.error) as error: out['player_180_error'] = str(error)
    # The camera resources reachable from the porter: its own camera's (expect the DS third-person component resource)
    # and the DS porter parameter block's camera resource ([porter+0x510]+0x320, used by 0x269f540 for a child camera).
    for key, fn in (('porter_camera_resource', lambda: entity_resource(read, base, porter_camera)),
                    ('porter_510_camera_resource', lambda: pointer(read, pointer(read, porter(read, base) + 0x510) + 0x320))):
        try:
            res = fn(); out[key] = resource_dump(read, base, res) if res else hex(res)
        except (OSError, ValueError, struct.error) as error: out[key] = dict(error=str(error))
    # The system assets' camera resource (mod spectate.h SystemAssets*): GameLibSystemAssets = [image + 0x7c309a8]
    # (vtable 0x3f50638), its CameraEntityResource at +0xc8, from which the game makes an unparented camera.
    try:
        assets = pointer(read, base + 0x7c309a8); out['system_assets'] = dict(at=hex(assets), vtable=hex(pointer(read, assets) - base) if assets else None)
        res = pointer(read, assets + 0xc8) if assets else 0
        out['system_assets_camera_resource'] = resource_dump(read, base, res) if res else hex(res)
    except (OSError, ValueError, struct.error) as error: out['system_assets_camera_resource'] = dict(error=str(error))
    out['stack_cameras'] = []
    for row in stack['cameras']:
        if row['entity'] and row['entity'] != porter_camera:
            try: out['stack_cameras'].append(entity_dump(read, base, row['entity']))
            except (OSError, ValueError, struct.error) as error: out['stack_cameras'].append(dict(entity=hex(row['entity']), error=str(error)))
    return out


def type_name_at(read, base, record):
    try:
        raw = read(pointer(read, record + 0x40), 96).split(b'\0')[0]
        return raw.decode('ascii') if raw and raw.isascii() else None
    except (OSError, ValueError, struct.error): return None


def entity_pose(read, base, entity):
    """Any entity's world pose (the spectate route's pushed camera) and its image-relative vtable."""
    return dict(entity=hex(entity), vtable=hex(pointer(read, entity) - base), **pose(read, entity))


def body(read, base, entity):
    if pointer(read, entity) != base + 0x3d7de48: raise ValueError('body class differs')
    controls = animation(read, base, hex(entity))
    values = {key: bool(controls[key][2]) for key in ('Is_Dead', 'Temporary_Bool0')}
    return dict(entity=hex(entity), flags=pointer(read, entity + 0x88), **pose(read, entity), **values)


def struggle(read, base):
    # The mod's corrected chain (feat/gs-pullfree2, confirmed by the gn51 probe): porter -> controller -> player state
    # -> drag state, every vtable and back link checked (porter+0x54c8 is the inventory, never the player state).
    me = porter(read, base); controller = pointer(read, me + 0x5460)
    if not controller or pointer(read, controller) != base + 0x3d6f488: raise ValueError('no controller (porter+0x5460)')
    player = pointer(read, controller + 0x54a0)
    if not player or pointer(read, player) != base + 0x3d82348: raise ValueError('no player state (controller+0x54a0)')
    if pointer(read, player + 0x30) != me or pointer(read, player + 0x418) != controller:
        raise ValueError('player state links differ')
    state = pointer(read, player + 0x8a0)
    if not state: raise ValueError('no drag state (player+0x8a0 null)')
    if (pointer(read, state) != base + 0x3d841f8 or pointer(read, state + 0x28) != controller
            or pointer(read, state + 0x30) != me or pointer(read, state + 0x38) != pointer(read, me + 0x54c0)):
        raise ValueError('struggle identity differs')
    params = pointer(read, state + 0x38)
    active = unpack(read, state + 8, '<B')[0]
    current = unpack(read, state + 0x108, '<B')[0]
    requested, forced = unpack(read, state + 0x10a, '<BB')
    phase = unpack(read, state + 0x140, '<B')[0]
    routine = pointer(read, state + 0x130)
    progress = unpack(read, state + 0x3c8, '<f')[0]
    threshold = unpack(read, params + 0x1144, '<f')[0]
    kick = unpack(read, params + 0x1160, '<f')[0]
    scale = unpack(read, state + 0x2c8, '<f')[0]
    if not all(math.isfinite(v) for v in (progress, threshold, kick, scale)) or not 0 < threshold <= 1e6:
        raise ValueError('invalid struggle floats')
    context = pointer(read, state + 0xd8) + 0x4a0
    eligible = ((active & 5) == 1 and current == requested == 4 and not forced and phase == 3 and routine == base + 0x287f250
                and 0 <= progress < threshold and kick > 0 and 0 < scale <= 4)
    return dict(state=hex(state), eligible=eligible, active=active, current=current, requested=requested, forced=forced,
                phase=phase, progress=progress, threshold=threshold, kick=kick, scale=scale,
                handle=unpack(read, context + 0xc, '<I')[0], target=pointer(read, context + 0x18),
                vitals=vitals(read, base), blood=blood(read, base))


# Struggle probe (static re-derivation 2026-11-22, build 13300582; game_offsets.md "Assisting the BT struggle" took
# P = *(porter+0x54c8), but that component is DSPlayerInventoryComponent (RTTI 0x4bcf950, 0x4fa0 bytes): its +0x8a0
# was null all through gn46's 7 s catch). Derived chain, each link read here and checked by its back pointers:
#   E = porter (DSPlayerEntity, vtable 0x3d7d0d8); C = *(E+0x5460) DSPlayerController (vtable 0x3d6f488, cached by
#   0x271fa60); P = *(C+0x54a0) DSPlayerState (vtable 0x3d82348; set by P's init 0x27e6538, cleared by 0x279a3d2);
#   P+0x30 = E, P+0x418 = C, P+0x428 = *(E+0x54c0) DSPlayerParamComponent, *(C+0x5370) = P+0x820 (0x26b8b00).
#   Second candidate: *(E+0x520), which 0x2706e30/0x26e9f27 type-check as DSPlayerState.
#   T = *(P+0x8a0) (vtable 0x3d841f8), allocated unconditionally in P's init 0x2798690 (alive the whole session);
#   the init loop 0x27e6621 sets T+0x28 = C (not E), T+0x30 = E, T+0x38 = D = P+0x428 (threshold D+0x1144).
VT_ENTITY, VT_CONTROLLER, VT_PLAYER_STATE, VT_DRAG = 0x3d7d0d8, 0x3d6f488, 0x3d82348, 0x3d841f8
PROBE_CONTROLS = dict(dead=0x0c, drag=0x12, c1b=0x1b, c1c=0x1c, c1d=0x1d, gazer_catch=0x25, gazer_cut=0x26)


def probe(read, base):
    """One sample of every struggle chain candidate; a failed link is named in `errors`, the rest still reads."""
    out = dict(errors={})
    image = lambda p: base <= p < base + 0x10000000
    rel = lambda p: hex(p - base) if image(p) else hex(p)

    def attempt(name, fn):
        try: return fn()
        except (OSError, ValueError, struct.error) as error:
            out['errors'][name] = str(error); return None

    def vtable(p):
        if not 0x10000 <= p < 0x800000000000: return None
        v = pointer(read, p); return rel(v)

    def byte(a): return unpack(read, a, '<B')[0]

    def f32(a): return unpack(read, a, '<f')[0]

    me = porter(read, base); out['entity'] = hex(me)
    out['entity_vt'] = attempt('entity_vt', lambda: vtable(me))
    out['vitals'] = attempt('vitals', lambda: vitals(read, base))
    out['controls'] = attempt('controls', lambda: {k: byte(me + 0x4dc8 + 12 * i) for k, i in PROBE_CONTROLS.items()})
    params = attempt('params', lambda: pointer(read, me + 0x54c0)) or 0
    inventory = attempt('inventory', lambda: pointer(read, me + 0x54c8)) or 0
    out['inventory'] = hex(inventory); out['inventory_vt'] = attempt('inventory_vt', lambda: vtable(inventory))

    def scan(obj, start, end):
        found = []
        for offset in range(start, end, 8):
            value = pointer(read, obj + offset)
            if not value: continue
            try: vt = vtable(value)
            except (OSError, ValueError, struct.error): vt = None
            found.append([hex(offset), rel(value), vt])
        return found
    if inventory: out['inventory_800_900'] = attempt('inventory_scan', lambda: scan(inventory, 0x800, 0x900))
    controller = attempt('controller', lambda: pointer(read, me + 0x5460)) or 0
    out['controller'] = hex(controller); out['controller_vt'] = attempt('controller_vt', lambda: vtable(controller))
    candidates = dict(via_controller=attempt('state_via_controller', lambda: pointer(read, controller + 0x54a0)) if controller else None,
                      via_entity_520=attempt('state_via_entity', lambda: pointer(read, me + 0x520)))
    out['states'] = {}; state = 0
    for name, p in candidates.items():
        if not p: out['states'][name] = None; continue
        row = dict(at=hex(p), vt=attempt(name + '_vt', lambda: vtable(p)))
        if row['vt'] == rel(base + VT_PLAYER_STATE):
            row.update(attempt(name + '_links', lambda: dict(
                owner_is_entity=pointer(read, p + 0x30) == me, controller_back=pointer(read, p + 0x418) == controller,
                params_back=pointer(read, p + 0x428) == params, array_back=bool(controller) and pointer(read, controller + 0x5370) == p + 0x820)) or {})
            state = state or p
        out['states'][name] = row
    if not state: return out
    out['state'] = hex(state)

    def active_slots():
        # DSPlayerState's 0x25 state slots (P+0x820): the generic active bit is +8 bit 0 (0x27d4fa0 / 0x27d1ed0).
        rows = []
        for index in range(0x25):
            s = pointer(read, state + 0x820 + 8 * index)
            if s and byte(s + 8) & 1: rows.append([index, vtable(s), byte(s + 8), byte(s + 0x108), byte(s + 0x10a)])
        return rows
    out['active_slots'] = attempt('active_slots', active_slots)
    drag = attempt('drag', lambda: pointer(read, state + 0x8a0)) or 0
    out['drag'] = hex(drag)
    if not drag: return out

    def drag_fields():
        d = pointer(read, drag + 0x38); context = pointer(read, drag + 0xd8)
        return dict(vt=vtable(drag), vt_ok=pointer(read, drag) == base + VT_DRAG,
                    t28_is_controller=pointer(read, drag + 0x28) == controller, t30_is_entity=pointer(read, drag + 0x30) == me,
                    t38_is_params=d == params, t28=hex(pointer(read, drag + 0x28)), t38=hex(d),
                    flags=byte(drag + 8), current=byte(drag + 0x108), requested=byte(drag + 0x10a), forced=byte(drag + 0x10b),
                    routine=rel(pointer(read, drag + 0x130)), phase=byte(drag + 0x140), elapsed=f32(drag + 0x138),
                    progress=f32(drag + 0x3c8), scale=f32(drag + 0x2c8), path_done=byte(drag + 0x2d0), b480=byte(drag + 0x480),
                    threshold=f32(d + 0x1144) if d else None, kick=f32(d + 0x1160) if d else None,
                    handle=unpack(read, context + 0x4a0 + 0xc, '<I')[0] if context else None,
                    context_bits=byte(context + 0x4a0 + 0x74) if context else None)
    out['t'] = attempt('drag_fields', drag_fields)
    return out


def probe_hot(sample):
    """A sample of the caught window: the game's caught/drag controls, or the drag state active or in a sub-state."""
    t = sample.get('t') or {}
    return bool((sample.get('vitals') or {}).get('caught') or (t.get('flags', 0) & 1) or t.get('current') or t.get('requested'))


def follow_gap(cam, target):
    focus = [target['pos'][0], target['pos'][1], target['pos'][2] + 1.45]
    behind = sum((cam['pos'][i] - focus[i]) * target['rot'][3 + i] for i in range(3))
    return dict(distance=math.dist(cam['pos'], focus), behind=behind)


def clock_gap(pair):
    a, b = pair
    # Normalize to one observation moment; include both calls' uncertainty.
    raw = a['status']['route']['elapsed_ms'] - b['status']['route']['elapsed_ms']
    return abs(raw - (a['sampled_ms'] - b['sampled_ms'])) + a['uncertainty_ms'] + b['uncertainty_ms']


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('pid', type=int)
    p.add_argument('kind', choices=('status', 'camera', 'body', 'struggle', 'probe', 'stack', 'cameraprobe', 'entity', 'entitydump', 'watchbody', 'watchstruggle', 'watchprobe'))
    p.add_argument('extra', nargs='*'); p.add_argument('--stop', help='owned watcher stop file'); args = p.parse_args()
    if args.kind == 'status':
        if len(args.extra) not in (1, 3): p.error('status requires CREATED_HEX [PID2 CREATED2_HEX]')
        identities = [(args.pid, int(args.extra[0], 16))]
        if len(args.extra) == 3: identities.append((int(args.extra[1]), int(args.extra[2], 16)))
        processes = []
        try:
            # Open and resolve both before sampling, so module enumeration adds no clock skew.
            for pid, created in identities: processes.append(StatusProcess(pid, created))
            result = [process.status() for process in processes]
            print(json.dumps(result if len(result) == 2 else result[0]))
        finally:
            for process in processes: process.close()
    else:
        process = Process(args.pid)
        try:
            if args.kind == 'watchstruggle':
                if len(args.extra) != 1: p.error('watchstruggle requires SECONDS')
                seconds = float(args.extra[0])
                if not 0 < seconds <= 1800: p.error('watchstruggle seconds outside 0..1800')
                print('ready', flush=True); end = time.monotonic() + seconds; previous = None; printed = 0
                while time.monotonic() < end and not (args.stop and os.path.exists(args.stop)):
                    # Keep polling through any read error. An unreadable struggle still carries the porter's vitals, so
                    # the caught window shows in the file; a repeated error is written once a second (gn45 wrote one
                    # error row for 321 s and nobody could tell a stalled reader from a null drag state).
                    try: sample = struggle(process.read, process.base)
                    except (OSError, ValueError, struct.error) as error:
                        sample = dict(error=str(error))
                        try: sample['vitals'] = vitals(process.read, process.base)
                        except (OSError, ValueError, struct.error): pass
                    signature = json.dumps(sample, sort_keys=True); now = time.monotonic()
                    if signature != previous or ('error' in sample and now - printed >= 1):
                        print(json.dumps(dict(sample, observed_ms=now * 1000)), flush=True)
                        previous, printed = signature, now
                    time.sleep(.05)
                return
            if args.kind == 'watchprobe':
                if len(args.extra) not in (1, 2): p.error('watchprobe requires SECONDS [PERIOD]')
                seconds = float(args.extra[0]); period = float(args.extra[1]) if len(args.extra) == 2 else .2
                if not 0 < seconds <= 3600 or not .05 <= period <= 5: p.error('watchprobe seconds 0..3600, period .05..5')
                print('ready', flush=True); end = time.monotonic() + seconds; printed = 0; hot_until = 0
                while time.monotonic() < end and not (args.stop and os.path.exists(args.stop)):
                    # Every period while caught (and 3 s after), else one row every 2 s: a whole capture walk stays small.
                    try: sample = probe(process.read, process.base)
                    except (OSError, ValueError, struct.error) as error: sample = dict(error=str(error))
                    now = time.monotonic()
                    if probe_hot(sample): hot_until = now + 3
                    if now < hot_until or now - printed >= 2:
                        print(json.dumps(dict(sample, observed_ms=now * 1000, hot=now < hot_until)), flush=True); printed = now
                    time.sleep(max(0, period - (time.monotonic() - now)))
                return
            if args.kind == 'watchbody':
                if len(args.extra) != 2: p.error('watchbody requires SECONDS BODY_HEX')
                seconds, entity = float(args.extra[0]), int(args.extra[1], 16)
                if not 0 < seconds <= 600: p.error('watchbody seconds outside 0..600')
                print('ready', flush=True)
                end = time.monotonic() + seconds; previous = None
                while time.monotonic() < end and not (args.stop and os.path.exists(args.stop)):
                    sample = body(process.read, process.base, entity)
                    signature = (sample['flags'] & 2, sample['Is_Dead'], sample['Temporary_Bool0'])
                    if signature != previous:
                        print(json.dumps(dict(sample, observed_ms=time.monotonic() * 1000)), flush=True)
                        previous = signature
                    time.sleep(.05)
                return
            functions = dict(camera=camera, body=body, struggle=struggle, probe=probe, stack=camera_stack,
                             cameraprobe=camera_probe, entity=entity_pose, entitydump=entity_dump)
            extra = [int(args.extra[0], 16)] if args.kind in ('body', 'entity', 'entitydump') and len(args.extra) == 1 else []
            if args.kind in ('body', 'entity', 'entitydump') and not extra: p.error(args.kind + ' requires ENTITY_HEX')
            print(json.dumps(functions[args.kind](process.read, process.base, *extra)))
        finally: process.close()


if __name__ == '__main__': main()
