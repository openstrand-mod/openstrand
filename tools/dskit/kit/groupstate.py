#!/usr/bin/env python3
"""Read-only Windows process state for group smokes (build 13300582).

Usage: groupstate.py PID carry|pins|blood|info|supply [RECORD_ID]
Offsets follow mod/carry_visual.h, marker.h, testmode.h, groupsupply.h and
kit/infolog.py. Failed or short reads are errors, never empty successful state.
The decoders take a reader so their failure cases can be tested without Windows.
"""
import argparse
import json
import math
import struct


def unpack(read, address, fmt):
    size = struct.calcsize(fmt)
    raw = read(address, size)
    if len(raw) != size:
        raise ValueError(f'short read at {address:#x}: {len(raw)}/{size}')
    return struct.unpack(fmt, raw)


def pointer(read, address):
    return unpack(read, address, '<Q')[0]


def count(read, address, most):
    value = unpack(read, address, '<i')[0]
    if not 0 <= value <= most:
        raise ValueError(f'invalid count {value} at {address:#x}')
    return value


def porter(read, base):
    manager = pointer(read, base + 0x7bc7568)
    n = count(read, manager + 0x38, 16)
    array = pointer(read, manager + 0x40)
    for i in range(n):
        player = pointer(read, array + 8 * i)
        if unpack(read, player + 0x88, '<I')[0] == 0:
            entity = pointer(read, player + 0x70)
            if entity:
                return entity
    raise ValueError('local porter not found')


def carried(read, base):
    entity = porter(read, base)
    component = pointer(read, entity + 0x54d0)
    if pointer(read, component) != base + 0x3dd9750:
        raise ValueError('carrier component class differs')
    carrier = pointer(read, component + 0x50)
    n = count(read, carrier + 0x10, 48)
    slots = pointer(read, carrier + 0x18)
    totals = {}
    for i in range(n):
        slot = pointer(read, slots + 8 * i)
        kind = unpack(read, slot + 1, '<B')[0]
        if not 1 <= kind <= 9:
            continue
        stacks = pointer(read, slot + 0x20)
        for j in range(count(read, slot + 0x18, 16)):
            stack = pointer(read, stacks + 8 * j)
            items = pointer(read, stack + 0x18)
            for k in range(count(read, stack + 0x10, 32)):
                record = pointer(read, items + 8 * k)
                holder = pointer(read, record + 0x90)
                if not holder or pointer(read, holder + 0x28) != carrier:
                    continue
                item = unpack(read, record + 0xc8, '<I')[0]
                totals[item] = totals.get(item, 0) + 1
    return totals


def pins(read, base):
    manager = pointer(read, base + 0x7bfd940)
    raw = read(manager + 0x5ef8, 50 * 0x50)
    if len(raw) != 50 * 0x50:
        raise ValueError('incomplete user-marker block')
    out = []
    for i in range(50):
        r = raw[i * 0x50:(i + 1) * 0x50]
        if not r[0x2c] & 1:
            continue
        xyz = struct.unpack_from('<3f', r, 0x10)
        if r[0x2d] != 6 or r[0x4c] >= 5 or r[0x4d] >= 10 or not all(math.isfinite(x) for x in xyz):
            raise ValueError('user-marker record layout differs')
        out.append(dict(id=struct.unpack_from('<Q', r, 0x20)[0], group=r[0x4c], point=r[0x4d], at=xyz))
    return out


def blood(read, base):
    component = pointer(read, porter(read, base) + 0x54e0)
    value, maximum = unpack(read, component + 0xc0, '<2f')
    if not all(math.isfinite(x) for x in (value, maximum)) or not 0 <= value <= maximum or not 0 < maximum <= 1e6:
        raise ValueError('invalid blood gauge')
    return dict(value=value, maximum=maximum, rate=value / maximum)


def vitals(read, base):
    entity = porter(read, base)
    def control(index):
        value = unpack(read, entity + 0x4dc8 + 12 * index, '<B')[0]
        return bool(value & 2 or (value & 0x10 if value & 4 else value & 8))
    return dict(dead=bool(pointer(read, entity + 0x88) & 0x80) or control(0xc),
                caught=control(0x12) or control(0x25))


def animation(read, base, entity):
    entity = int(entity, 16)
    n = count(read, entity + 0x90, 4096)
    array = pointer(read, entity + 0x98)
    manager = None
    for i in range(n):
        component = pointer(read, array + 8 * i)
        if pointer(read, component) == base + 0x3d09910:
            manager = component
            break
    if not manager:
        raise ValueError('animation manager not found')
    n = count(read, manager + 0x50, 4096)
    array = pointer(read, manager + 0x58)
    out = {}
    for i in range(n):
        raw = read(array + i * 48, 48)
        name = read(struct.unpack_from('<Q', raw)[0], 48).split(b'\0')[0].decode('latin1')
        out[name] = [struct.unpack_from('<i', raw, 8)[0], struct.unpack_from('<f', raw, 0x20)[0], raw[0x20]]
    return out


def info(read, base):
    owner = pointer(read, base + 0x7c00128)
    hud = pointer(read, owner + 0x48)
    if not hud:
        raise ValueError('info log not found')
    queue = hud + 0x28
    rows = []
    for i in range(100):
        raw = read(queue + 0x28 * i, 0x28)
        if len(raw) != 0x28:
            raise ValueError('incomplete info-log queue')
        text, ident, order = struct.unpack_from('<QII', raw)
        if text and ident == 0x434f4f50:
            n = count(read, text + 8, 400)
            rows.append((order, read(text + 0x10, 2 * n).decode('utf-16-le')))
    return [text for _, text in sorted(rows)]


def supply(read, base, wanted):
    manager = pointer(read, base + 0x7bf4960)
    n = count(read, manager + 0x56a258, 3140)
    array = pointer(read, manager + 0x56a260)
    for i in range(n):
        obj = pointer(read, array + 8 * i)
        if not obj or unpack(read, obj + 0x30, '<I')[0] != wanted:
            continue
        fields = lambda offset: list(unpack(read, obj + offset, '<6i'))
        config = pointer(read, obj + 0x90)
        listed = [0] * 6
        a = pointer(read, obj + 0x230)
        for j in range(count(read, obj + 0x228, 64)):
            mats = unpack(read, a + 0x38 * j + 0x10, '<6i')
            listed = [v + m for v, m in zip(listed, mats)]
        return dict(type=unpack(read, obj + 0x34, '<B')[0], owner=unpack(read, obj + 0xb2, '<B')[0],
            level=unpack(read, obj + 0x84, '<I')[0], top=unpack(read, config + 0x98, '<I')[0],
            durability=unpack(read, obj + 0xd8, '<f')[0], own=fields(0x210), net=fields(0x248), repair=fields(0x260), listed=listed)
    raise ValueError(f'structure record {wanted} not found')


class Process:
    def __init__(self, pid):
        import ctypes as c
        self.c = c
        self.kernel = c.WinDLL('kernel32', use_last_error=True)
        self.kernel.OpenProcess.restype = c.c_void_p
        self.kernel.ReadProcessMemory.argtypes = [c.c_void_p, c.c_void_p, c.c_void_p, c.c_size_t, c.POINTER(c.c_size_t)]
        self.handle = self.kernel.OpenProcess(0x0410, False, pid)
        if not self.handle:
            raise OSError(c.get_last_error(), 'OpenProcess')
        modules = (c.c_void_p * 1024)(); needed = c.c_ulong()
        psapi = c.WinDLL('psapi')
        psapi.EnumProcessModulesEx.argtypes = [c.c_void_p, c.c_void_p, c.c_ulong, c.c_void_p, c.c_ulong]
        if not psapi.EnumProcessModulesEx(self.handle, modules, c.sizeof(modules), c.byref(needed), 3) or not modules[0]:
            raise OSError('EnumProcessModulesEx')
        import os, sys
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imagemap   # the Epic copy: RVAs through the build map
        self.base = imagemap.loaded(pid, modules[0])

    def read(self, address, size):
        c = self.c
        if not 0 < address < 0x800000000000 or not 0 <= size <= 32 * 1024 * 1024:
            raise ValueError('invalid memory read')
        buf = c.create_string_buffer(size); got = c.c_size_t()
        if not self.kernel.ReadProcessMemory(self.handle, address, buf, size, c.byref(got)) or got.value != size:
            raise OSError(c.get_last_error(), f'ReadProcessMemory {address:#x}')
        return buf.raw

    def close(self):
        self.kernel.CloseHandle(self.c.c_void_p(self.handle))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('pid', type=int)
    parser.add_argument('kind', choices=('carry', 'pins', 'blood', 'info', 'supply', 'porter', 'vitals', 'animation'))
    parser.add_argument('record', nargs='?')
    args = parser.parse_args()
    process = Process(args.pid)
    try:
        functions = dict(carry=carried, pins=pins, blood=blood, info=info, supply=supply,
                         porter=lambda read, base: hex(porter(read, base)), vitals=vitals, animation=animation)
        extra = [args.record] if args.kind in ('supply', 'animation') else []
        if extra == [None]:
            parser.error('supply/animation requires RECORD_ID/ENTITY_HEX')
        if args.kind == 'supply':
            extra = [int(args.record)]
        print(json.dumps(functions[args.kind](process.read, process.base, *extra)))
    finally:
        process.close()


if __name__ == '__main__':
    main()
