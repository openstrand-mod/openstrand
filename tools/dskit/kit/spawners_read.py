"""Native Windows, read-only: what an open-world spawner would use, read from a running copy.
Usage: spawners_read.py PID [--paths] [--json]

Prints (JSON with --json):
  units       every GameActor unit: class, pool size, live actors, resource (MaxInstanceCount, IsDefaultUnit),
              MULE ReinforceMaxCount (resource +0x78) and the unit's used reinforcements (+0x250),
              catcher type (resource +0x58)
  territories the catcher manager's streamed territories: centre, radii, catcher type, and whether a loaded
              catcher unit has that territory's resource UUID (the fight request needs one: 0x22fac00)
  fight       catcher records, cleared spheres (a request is refused while one runs / inside one)
  reinforce   the MULE manager's reinforcement list (ids made by RequestMuleReinforce 0x2b2dce0)
  paths       (--paths, slow) DSPatrolPath objects found by vtable in private memory: UUID, node count, first node
All offsets: build 13300582, research/open-world-spawners.md in the mod repository. Nothing is written."""
import json
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imagemap   # a store copy: RVAs through its build map
import struct
import sys

ACTOR_MANAGER = 0x7bbb8c0
CATCHER_MANAGER = 0x7bee060
REINFORCE_COUNT, REINFORCE_IDS, REINFORCE_NAME_COUNTER = 0x7bf0fe0, 0x7bf0fe8, 0x7bf09f8
PATROL_PATH_VT = 0x3dc4550
UNIT_CLASSES = {
    0x3db71b8: 'Mule', 0x3dbe8d0: 'MuleCP', 0x3da58a8: 'Gazer', 0x3daf530: 'Catcher', 0x3da81d8: 'CatcherJellyfish',
    0x3e2b878: 'Higgs', 0x3e2a8b0: 'Cliff', 0x3e36f50: 'Amelie', 0x3d7c310: 'Player', 0x3e26b98: 'Truck',
    0x3e261c0: 'Motorbike', 0x3e278e0: 'SpeedCar', 0x3d5f738: 'Cart', 0x3dd9918: 'Baggage', 0x3dd9d70: 'DeliveryPoint',
    0x3e03420: 'ShellLauncher', 0x3e086e0: 'Airplane', 0x3ea61b0: 'FixedGun', 0x3dc38b0: 'DeliveryBot',
}
CATCHER_TYPES = {0: 'octopus', 1: 'quad', 2: 'whale', 3: 'titan', 4: 'ghost'}
MAX_UNITS, MAX_POOL, MAX_TERRITORIES = 256, 8192, 512


class Memory:
    """Reads of another process. Tests pass an object with the same rd(addr, n) method."""

    def __init__(self, pid):
        import ctypes
        import ctypes.wintypes as w
        self.ctypes, self.k = ctypes, ctypes.WinDLL('kernel32')
        ps = ctypes.WinDLL('psapi')
        self.h = self.k.OpenProcess(0x0410, False, pid)
        mods = (ctypes.c_void_p * 1024)(); need = w.DWORD()
        ps.EnumProcessModulesEx(self.h, mods, ctypes.sizeof(mods), ctypes.byref(need), 3)
        self.base = imagemap.loaded(pid, mods[0])

    def rd(self, a, n):
        c = self.ctypes; b = c.create_string_buffer(n); g = c.c_size_t()
        return b.raw[:g.value] if a and self.k.ReadProcessMemory(self.h, c.c_void_p(a), b, n, c.byref(g)) else b''

    def regions(self):
        import ctypes.wintypes as w
        c = self.ctypes

        class MBI(c.Structure):
            _fields_ = [('base', c.c_void_p), ('abase', c.c_void_p), ('aprot', w.DWORD), ('pid', w.WORD), ('size', c.c_size_t),
                        ('state', w.DWORD), ('prot', w.DWORD), ('type', w.DWORD)]
        a = 0x10000
        while a < 1 << 47:
            m = MBI()
            if not self.k.VirtualQueryEx(self.h, c.c_void_p(a), c.byref(m), c.sizeof(m)):
                break
            base = m.base or 0
            if m.state == 0x1000 and m.type == 0x20000 and m.prot in (0x04, 0x40):
                yield base, m.size
            a = base + m.size


def q(m, a):
    b = m.rd(a, 8); return struct.unpack('<Q', b)[0] if len(b) == 8 else 0


def i32(m, a):
    b = m.rd(a, 4); return struct.unpack('<i', b)[0] if len(b) == 4 else 0


def u8(m, a):
    b = m.rd(a, 1); return b[0] if b else None


def f32(m, a):
    b = m.rd(a, 4); return round(struct.unpack('<f', b)[0], 3) if len(b) == 4 else None


def vec(m, a):
    b = m.rd(a, 24); return [round(v, 2) for v in struct.unpack('<ddd', b)] if len(b) == 24 else None


def read_units(m, base):
    M = q(m, base + ACTOR_MANAGER); n = i32(m, M + 0x440); arr = q(m, M + 0x448); out = []
    for i in range(min(max(n, 0), MAX_UNITS)):
        u = q(m, arr + 8 * i)
        if not u:
            continue
        vt = q(m, u) - base; cls = UNIT_CLASSES.get(vt, 'vt_%x' % vt)
        first, count, actors = i32(m, u + 0x30), i32(m, u + 0x40), q(m, u + 0x48)
        live = sum(1 for j in range(min(max(count, 0), MAX_POOL)) if u8(m, q(m, actors + 8 * j) + 0x20))
        res = q(m, u + 0x80)
        row = {'index': i, 'unit': hex(u), 'vtable': hex(vt), 'class': cls, 'first': first, 'pool': count, 'live': live,
               'free': max(count, 0) - live, 'resource': hex(res) if res else None}
        if res:
            row['max_instances'] = i32(m, res + 0x20); row['default_unit'] = bool(u8(m, res + 0x30))
            row['resource_uuid'] = m.rd(res + 0x40, 16).hex()  # OriginalUUID: what 0x22fac00 matches
            if cls == 'Mule':
                row['reinforce_max'] = i32(m, res + 0x78); row['reinforce_used'] = i32(m, u + 0x250)
            if cls == 'Catcher':
                t = u8(m, res + 0x58); row['catcher_type'] = CATCHER_TYPES.get(t, t)
        out.append(row)
    return out


def read_catchers(m, base, units):
    C = q(m, base + CATCHER_MANAGER)
    # 0x22fac00 (unit by resource) compares the resources' OriginalUUID (+0x40), not their addresses
    loaded = {u['resource_uuid']: u for u in units if u['class'] == 'Catcher' and u.get('resource_uuid')}
    terr = []
    n = i32(m, C + 0x308); arr = q(m, C + 0x310)
    for i in range(min(max(n, 0), MAX_TERRITORIES)):
        t = q(m, arr + 8 * i)
        if not t:
            continue
        res = q(m, t + 0x70); typ = u8(m, res + 0x58) if res else None
        unit = loaded.get(m.rd(res + 0x40, 16).hex()) if res else None
        terr.append({'territory': hex(t), 'uuid': m.rd(t + 8, 16).hex(), 'centre': vec(m, t + 0x20),
                     'encounter_radius': f32(m, t + 0x80), 'annihilation_radius': f32(m, t + 0x84),
                     'type': CATCHER_TYPES.get(typ, typ), 'resource': hex(res) if res else None,
                     'unit_loaded': unit is not None, 'unit_free': unit['free'] if unit else 0})
    spheres = []
    ns = i32(m, C + 0xa8); sp = q(m, C + 0xb0)
    for i in range(min(max(ns, 0), 64)):
        b = m.rd(sp + 16 * i, 16)
        if len(b) == 16:
            spheres.append([round(v, 1) for v in struct.unpack('<4f', b)])
    records = []
    nr = i32(m, C + 0x88); rp = q(m, C + 0x90)
    for i in range(min(max(nr, 0), 16)):
        r = rp + 0x110 * i; t = u8(m, r + 0x28)
        records.append({'actor': hex(i32(m, r + 0x20) & 0xffffffff), 'type': CATCHER_TYPES.get(t, t),
                        'active': u8(m, r + 0xf0) == 0, 'life_percent': f32(m, r + 0xf4)})
    return {'manager': hex(C), 'territories': terr, 'records': records, 'cleared_spheres': spheres}


def read_reinforce(m, base):
    n = i32(m, base + REINFORCE_COUNT); arr = q(m, base + REINFORCE_IDS)
    ids = [hex(i32(m, arr + 4 * i) & 0xffffffff) for i in range(min(max(n, 0), 256))]
    return {'count': n, 'ids': ids, 'name_counter': i32(m, base + REINFORCE_NAME_COUNTER)}


def path_row(m, p):
    n = i32(m, p + 0x80); nodes = q(m, p + 0x88); first = q(m, nodes) if n > 0 else 0
    return {'path': hex(p), 'uuid': m.rd(p + 8, 16).hex(), 'nodes': n, 'first': vec(m, first + 0x20) if first else None}


def read_paths(m, base, limit=400):
    want = struct.pack('<Q', base + PATROL_PATH_VT); out = []
    for start, size in m.regions():
        off = 0
        while off < size and len(out) < limit:
            chunk = m.rd(start + off, min(1 << 24, size - off)); i = chunk.find(want)
            while i >= 0 and len(out) < limit:
                if i % 8 == 0:
                    row = path_row(m, start + off + i)
                    if 0 < row['nodes'] < 4096:
                        out.append(row)
                i = chunk.find(want, i + 1)
            off += 1 << 24
    return out


def summary(m, base, paths=False):
    units = read_units(m, base)
    out = {'base': hex(base), 'units': units, 'catchers': read_catchers(m, base, units), 'reinforce': read_reinforce(m, base)}
    spawnable = sorted({t['type'] for t in out['catchers']['territories'] if t['unit_loaded'] and t['unit_free'] > 0}, key=str)
    out['catcher_types_spawnable_here'] = spawnable
    if paths:
        out['patrol_paths'] = read_paths(m, base)
    return out


def main(argv):
    if len(argv) < 2 or argv[1] in ('-h', '--help'):
        print(__doc__); return 0
    m = Memory(int(argv[1])); s = summary(m, m.base, '--paths' in argv)
    if '--json' in argv:
        print(json.dumps(s, indent=1)); return 0
    for u in s['units']:
        extra = ' '.join('%s=%s' % (k, u[k]) for k in ('max_instances', 'default_unit', 'reinforce_max', 'reinforce_used', 'catcher_type') if k in u)
        print('unit %(index)d %(class)s pool %(pool)d live %(live)d free %(free)d' % u, extra)
    c = s['catchers']
    print('catcher manager %s territories %d records %d cleared %d' % (c['manager'], len(c['territories']), len(c['records']), len(c['cleared_spheres'])))
    for t in c['territories']:
        print('  territory %s %s at %s r %s unit_loaded %s' % (t['uuid'][:12], t['type'], t['centre'], t['encounter_radius'], t['unit_loaded']))
    print('catcher types spawnable here:', s['catcher_types_spawnable_here'])
    print('reinforcements', s['reinforce'])
    for p in s.get('patrol_paths', []):
        print('  path %s nodes %d first %s' % (p['uuid'][:12], p['nodes'], p['first']))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
