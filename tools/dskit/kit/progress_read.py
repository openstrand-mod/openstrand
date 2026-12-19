"""Native Windows, read-only: one Death Stranding process's progress (pinned build 13300582, the build
kit/missions.py targets: mission system image+0x7c0aff8). Prints every facility's connection level with its
points, floor and cap (and the story's level cap when the fact database is readable), the porter's likes and
grade totals, and the chiral crystals and other material crates carried. A best-effort section lists material
cargo held by terminal/facility carriers (slots 19..22); that mapping is not established live.

Usage: progress_read.py PID
       progress_read.py compare PID PID PID

Offsets: mod/game_offsets.md "Delivery rewards: likes, porter grade and facility connection levels" and the
retired reward-sharing reader (mod/rewards.cpp at 19027bce / 97a99389); likes at *(base+0x7bf83b0), porter
grade at *(base+0x7bfd960), residents system at *(base+0x7bfd948), cargo manager at *(base+0x7bf4968).
Read-only: ReadProcessMemory only; no writes, no remote threads."""
import ctypes
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imagemap   # a store copy: RVAs through its build map
import ctypes.wintypes as w
import struct
import sys

IMAGE_SPAN = 0x10000000
MAX_POINTS = 100000000
MAX_LEVEL = 99
MOST_FACTS = 1 << 20
PORTER_CARRIER_COMPONENT = 0x54d0          # DSPlayerEntity -> DSBaggage2CarrierComponent
CARRIER_COMPONENT_VTABLE = 0x3dd9750
MAX_AMOUNT = 100000000

# The six material crates' largest sizes (mod/testmode.cpp, from the game's item list; item +0x34 hash,
# +0x48 Amount, +0x50 Weight). Other crate sizes may have other hashes: names are also read and matched.
MATERIALS = (
    (0x3325515b, 'chiral crystals'),
    (0x485b9f46, 'metals'),
    (0x09e6bb84, 'ceramics'),
    (0x2b555a36, 'chemicals'),
    (0x0f0cdc02, 'special alloys'),
    (0x0ae5c9ac, 'resins'),
)
MATERIAL_ORDER = [name for _, name in MATERIALS]
MATERIAL_BY_HASH = dict(MATERIALS)


def mask64(key):
    """The game's mask for a grade total made from a 32-bit key (rewards.cpp mask64)."""
    key &= 0xffffffff
    poly = 0x120400002 if key & 1 else 0
    return (((poly ^ (key & ~1)) << 31) | key) & 0xffffffffffffffff


def level_of(facility, points, highest):
    """The level the game gives `points`: thresholds reached in a row, never above `highest` (0x2f23510)."""
    level = 0
    for n in range(1, min(int(highest), MAX_LEVEL) + 1):
        if n < 5:
            need = facility['thresholds'][n - 1]
        else:
            need = facility['thresholds'][4] + (n - 5) * facility['step']
        if need > points:
            break
        level += 1
    return level


class Proc:
    def __init__(self, pid):
        self.k = ctypes.WinDLL('kernel32', use_last_error=True)
        self.ps = ctypes.WinDLL('psapi')
        self.k.OpenProcess.restype = w.HANDLE
        self.k.OpenProcess.argtypes = (w.DWORD, w.BOOL, w.DWORD)
        self.k.CloseHandle.argtypes = (w.HANDLE,)
        self.k.ReadProcessMemory.restype = w.BOOL
        self.k.ReadProcessMemory.argtypes = (w.HANDLE, ctypes.c_void_p, ctypes.c_void_p,
                                             ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t))
        self.ps.EnumProcessModulesEx.restype = w.BOOL
        self.ps.EnumProcessModulesEx.argtypes = (w.HANDLE, ctypes.POINTER(ctypes.c_void_p), w.DWORD,
                                                ctypes.POINTER(w.DWORD), w.DWORD)
        self.h = self.k.OpenProcess(0x0410, False, int(pid))
        if not self.h:
            raise RuntimeError('OpenProcess(%d) failed (error %d)' % (int(pid), ctypes.get_last_error()))
        mods = (ctypes.c_void_p * 1024)()
        need = w.DWORD()
        if not self.ps.EnumProcessModulesEx(self.h, mods, ctypes.sizeof(mods), ctypes.byref(need), 3) or not mods[0]:
            self.close()
            raise RuntimeError('EnumProcessModulesEx failed (error %d)' % ctypes.get_last_error())
        self.base = imagemap.loaded(int(pid), mods[0])

    def close(self):
        if getattr(self, 'h', None):
            self.k.CloseHandle(self.h)
            self.h = None

    def rd(self, address, size):
        if not address or size <= 0:
            return b''
        buf = ctypes.create_string_buffer(size)
        got = ctypes.c_size_t()
        if not self.k.ReadProcessMemory(self.h, ctypes.c_void_p(address), buf, size, ctypes.byref(got)):
            return b''
        return buf.raw[:got.value]

    def q(self, address):
        raw = self.rd(address, 8)
        return struct.unpack('<Q', raw)[0] if len(raw) == 8 else 0

    def u32(self, address):
        raw = self.rd(address, 4)
        return struct.unpack('<I', raw)[0] if len(raw) == 4 else 0

    def i32(self, address):
        raw = self.rd(address, 4)
        return struct.unpack('<i', raw)[0] if len(raw) == 4 else 0

    def i64(self, address):
        raw = self.rd(address, 8)
        return struct.unpack('<q', raw)[0] if len(raw) == 8 else None


def read_facilities(p):
    """The residents system's facilities sorted by name hash, plus a note when something is unreadable."""
    base = p.base
    system = p.q(base + 0x7bfd948)
    if not system:
        return [], 'residents system not found (image+0x7bfd948)'
    resources_list = p.q(system + 0x10)
    records = p.q(system + 0x18)
    if not resources_list or not records:
        return [], 'residents system lists unreadable'
    count = p.i32(resources_list + 0x20)
    if not 0 < count <= 1024:
        return [], 'resource count %d out of range' % count
    array = p.q(resources_list + 0x28)
    raw = p.rd(array, count * 8)
    if len(raw) != count * 8:
        return [], 'resource array short read'
    table = p.q(records + 0x28)
    capacity = p.u32(records + 0x34)
    if not table or not 0 < capacity <= 65536 or capacity & (capacity - 1):
        return [], 'record table header invalid'
    resources = {}
    vtable = 0
    skipped = 0
    for off in range(0, len(raw), 8):
        pointer = struct.unpack_from('<Q', raw, off)[0]
        if not pointer:
            continue
        blob = p.rd(pointer, 0x48)
        if len(blob) < 0x48:
            skipped += 1
            continue
        v = struct.unpack_from('<Q', blob, 0)[0]
        if v < base or v - base >= IMAGE_SPAN:
            skipped += 1
            continue
        if not vtable:
            vtable = v
        if v != vtable:
            skipped += 1
            continue
        name_hash = struct.unpack_from('<I', blob, 0x40)[0]
        floor = struct.unpack_from('<i', blob, 0x20)[0]
        thresholds = list(struct.unpack_from('<5i', blob, 0x28))
        step = struct.unpack_from('<i', blob, 0x3c)[0]
        last = thresholds[4]
        ordered = all(thresholds[i] >= thresholds[i - 1] for i in range(1, 5))
        if (not name_hash or not ordered or step < 0 or step > MAX_POINTS // 94 or
                last > MAX_POINTS - 94 * step or floor < 0 or floor > last):
            skipped += 1
            continue
        resources[(pointer, name_hash)] = {
            'address': pointer, 'hash': name_hash, 'floor': floor, 'thresholds': thresholds,
            'step': step, 'cap': last + 94 * step,
        }
    if not resources:
        return [], 'no facility resources recognised (%d skipped)' % skipped
    blob = p.rd(table, capacity * 0x30)
    if len(blob) != capacity * 0x30:
        return [], 'record table short read'
    facilities = []
    for i in range(capacity):
        entry = i * 0x30
        if struct.unpack_from('<I', blob, entry)[0] == 0:
            continue
        name_hash = struct.unpack_from('<I', blob, entry + 8)[0]
        resource = struct.unpack_from('<Q', blob, entry + 0x10)[0]
        own = resources.get((resource, name_hash))
        if not own:
            continue
        points = struct.unpack_from('<i', blob, entry + 0x18)[0]
        level = struct.unpack_from('<i', blob, entry + 0x1c)[0]
        if points < 0 or points > own['cap'] or level < 0 or level > MAX_LEVEL:
            continue
        f = dict(own)
        f.update(points=points, level=level, level_cap=None)
        facilities.append(f)
    facilities.sort(key=lambda f: f['hash'])
    seen = {}
    duplicates = []
    for f in facilities:
        if f['hash'] in seen:
            duplicates.append(f['hash'])
        seen[f['hash']] = f
    note = ''
    if duplicates:
        keep = {id(f) for f in seen.values()}
        facilities = [f for f in facilities if id(f) in keep]
        note = 'duplicate facility hashes %s; kept one row each' % ', '.join('%08x' % h for h in sorted(set(duplicates)))
    return facilities, note


def read_level_caps(p, facilities):
    """Fill level_cap the way readHighest (0x2f2cd60) does; None stays unknown. Returns a note on read failure."""
    for f in facilities:
        f['level_cap'] = None
    base = p.base
    database_raw = p.rd(base + 0x5794720, 8)
    if len(database_raw) < 8 or not struct.unpack('<Q', database_raw)[0]:
        return 'fact database not found (image+0x5794720)'
    database = struct.unpack('<Q', database_raw)[0]
    key_raw = p.rd(base + 0x7bfd980, 16)
    if len(key_raw) < 16:
        return 'fact context key unreadable (image+0x7bfd980)'
    key0, key1 = struct.unpack('<QQ', key_raw)
    contexts_raw = p.rd(database + 0x20, 8)
    slots_raw = p.rd(database + 0x2c, 4)
    if len(contexts_raw) < 8 or len(slots_raw) < 4:
        return 'fact context table header unreadable'
    contexts = struct.unpack('<Q', contexts_raw)[0]
    slots = struct.unpack('<I', slots_raw)[0]
    if not contexts or not slots or slots > MOST_FACTS or slots & (slots - 1):
        return 'fact context table invalid (%d slots)' % slots
    blob = p.rd(contexts, slots * 0x20)
    if len(blob) != slots * 0x20:
        return 'fact context table short read'
    context = 0
    for i in range(slots):
        entry = i * 0x20
        if struct.unpack_from('<I', blob, entry)[0] == 0:
            continue
        if (struct.unpack_from('<Q', blob, entry + 8)[0] == key0 and
                struct.unpack_from('<Q', blob, entry + 0x10)[0] == key1):
            context = struct.unpack_from('<Q', blob, entry + 0x18)[0]
            break
    values_blob = b''
    values_count = 0
    if context:
        values_raw = p.rd(context + 0x50, 8)
        count_raw = p.rd(context + 0x5c, 4)
        if len(values_raw) < 8 or len(count_raw) < 4:
            return 'fact value table header unreadable'
        values = struct.unpack('<Q', values_raw)[0]
        values_count = struct.unpack('<I', count_raw)[0]
        if values:
            if not values_count or values_count > MOST_FACTS or values_count & (values_count - 1):
                return 'fact value table invalid (%d slots)' % values_count
            values_blob = p.rd(values, values_count * 0x18)
            if len(values_blob) != values_count * 0x18:
                return 'fact value table short read'
        else:
            values_count = 0                  # no table: every fact has its default
    for f in facilities:
        fact_raw = p.rd(f['address'] + 0x58, 8)
        if len(fact_raw) < 8:
            continue
        fact = struct.unpack('<Q', fact_raw)[0]
        if not fact:                                # no cap fact: the game takes 99
            f['level_cap'] = MAX_LEVEL
            continue
        ident_raw = p.rd(fact + 8, 16)
        default_raw = p.rd(fact + 0x30, 4)
        if len(ident_raw) < 16 or len(default_raw) < 4:
            continue
        ident0, ident1 = struct.unpack('<QQ', ident_raw)
        value = struct.unpack('<i', default_raw)[0]
        for i in range(values_count):
            entry = i * 0x18
            if struct.unpack_from('<I', values_blob, entry)[0] == 0:
                continue
            if (struct.unpack_from('<Q', values_blob, entry + 4)[0] == ident0 and
                    struct.unpack_from('<Q', values_blob, entry + 0xc)[0] == ident1):
                value = struct.unpack_from('<i', values_blob, entry + 0x14)[0]
                break
        f['level_cap'] = max(0, min(MAX_LEVEL, value))
    return ''


def item_name(p, item):
    """The item list's name text, best effort (listitems.py's three candidate paths)."""
    if not item:
        return ''
    text = p.q(item + 0x20)
    if not text:
        return ''
    for candidate in (p.q(text + 0x20), text + 0x20, p.q(p.q(text + 0x20))):
        if not candidate:
            continue
        raw = p.rd(candidate, 120).split(b'\0')[0]
        try:
            name = raw.decode('ascii')
        except UnicodeDecodeError:
            continue
        if 3 <= len(name) <= 120 and all(32 <= ord(c) < 127 for c in name):
            return name
    return ''


def walk_carrier(p, carrier, slot_types):
    """Aggregate cargo records held by `carrier` in the given slot types: hash -> amount/cases/name."""
    out = {}
    if not carrier:
        return out
    slot_count = p.i32(carrier + 0x10)
    if not 0 <= slot_count <= 64 or not slot_count:
        return out
    slots_array = p.q(carrier + 0x18)
    slots_raw = p.rd(slots_array, slot_count * 8)
    if len(slots_raw) != slot_count * 8:
        return out
    seen = set()
    for i in range(slot_count):
        slot = struct.unpack_from('<Q', slots_raw, i * 8)[0]
        if not slot:
            continue
        slot_type_raw = p.rd(slot + 1, 1)
        if len(slot_type_raw) != 1:
            continue
        slot_type = slot_type_raw[0]
        if slot_type not in slot_types:
            continue
        slot_carrier_raw = p.rd(slot + 0x28, 8)
        if len(slot_carrier_raw) < 8 or struct.unpack('<Q', slot_carrier_raw)[0] != carrier:
            continue
        stack_count = p.i32(slot + 0x18)
        if not 0 <= stack_count <= 64:
            continue
        stacks_array = p.q(slot + 0x20)
        stacks_raw = p.rd(stacks_array, stack_count * 8)
        if len(stacks_raw) != stack_count * 8:
            continue
        for j in range(stack_count):
            stack = struct.unpack_from('<Q', stacks_raw, j * 8)[0]
            if not stack:
                continue
            record_count = p.i32(stack + 0x10)
            if not 0 <= record_count <= 64:
                continue
            records_array = p.q(stack + 0x18)
            records_raw = p.rd(records_array, record_count * 8)
            if len(records_raw) != record_count * 8:
                continue
            for k in range(record_count):
                record = struct.unpack_from('<Q', records_raw, k * 8)[0]
                if not record or record in seen:
                    continue
                seen.add(record)
                holder_raw = p.rd(record + 0x90, 8)
                if len(holder_raw) < 8:
                    continue
                holder = struct.unpack('<Q', holder_raw)[0]
                holder_carrier_raw = p.rd(holder + 0x28, 8) if holder else b''
                if len(holder_carrier_raw) < 8 or struct.unpack('<Q', holder_carrier_raw)[0] != carrier:
                    continue
                item = p.q(record + 0x28)
                item_hash = p.u32(record + 0xc8)
                if not item_hash and item:
                    item_hash = p.u32(item + 0x34)
                if not item_hash:
                    continue
                amount = None
                if item:
                    amount_raw = p.rd(item + 0x48, 4)
                    if len(amount_raw) == 4:
                        candidate = struct.unpack('<i', amount_raw)[0]
                        if 0 <= candidate <= MAX_AMOUNT:
                            amount = candidate
                entry = out.setdefault(item_hash, {'amount': 0, 'cases': 0, 'unknown': 0, 'name': ''})
                entry['cases'] += 1
                if amount is None:
                    entry['unknown'] += 1
                else:
                    entry['amount'] += amount
                if not entry['name']:
                    entry['name'] = item_name(p, item)
    return out


def canonical_material(item_hash, name):
    if item_hash in MATERIAL_BY_HASH:
        return MATERIAL_BY_HASH[item_hash]
    lowered = name.lower()
    if 'chiral crystal' in lowered:
        return 'chiral crystals'
    for material in MATERIAL_ORDER:
        if material in lowered:
            return material
    return ''


def material_rows(mats):
    """Aggregate by the six material names; ignores other cargo."""
    aggregate = {}
    for item_hash, data in mats.items():
        label = canonical_material(item_hash, data['name'])
        if not label:
            continue
        row = aggregate.setdefault(label, {'amount': 0, 'cases': 0, 'unknown': 0})
        row['amount'] += data['amount']
        row['cases'] += data['cases']
        row['unknown'] += data['unknown']
    return [(name, aggregate[name]) for name in MATERIAL_ORDER if name in aggregate]


def amount_text(row):
    if row['unknown']:
        return '%d+?' % row['amount']
    return str(row['amount'])


def materials_text(rows):
    return '; '.join('%s %s (%d case%s)' % (name, amount_text(row), row['cases'],
                                             '' if row['cases'] == 1 else 's') for name, row in rows)


def porter_entity(p, base):
    manager = p.q(base + 0x7bc7568)
    if not manager:
        return 0
    count = p.i32(manager + 0x38)
    if not 0 <= count <= 16:
        return 0
    array = p.q(manager + 0x40)
    raw = p.rd(array, count * 8)
    if len(raw) != count * 8:
        return 0
    for i in range(count):
        player = struct.unpack_from('<Q', raw, i * 8)[0]
        if not player:
            continue
        if p.u32(player + 0x88) == 0:
            entity = p.q(player + 0x70)
            if entity:
                return entity
    return 0


def porter_carrier(p, base):
    entity = porter_entity(p, base)
    if not entity:
        return 0, 'local porter not found'
    component = p.q(entity + PORTER_CARRIER_COMPONENT)
    if not component:
        return 0, 'porter carrier component missing'
    vtable = p.q(component)
    if vtable != base + CARRIER_COMPONENT_VTABLE:
        return 0, 'carrier component class differs'
    carrier = p.q(component + 0x50)
    if not carrier:
        return 0, 'porter carrier missing'
    return carrier, ''


def read_porter(p, base):
    likes = None
    likes_raw = p.q(base + 0x7bf83b0)
    if likes_raw:
        values = [p.i64(likes_raw + off) for off in (0x18, 0x20, 0x28, 0x60)]
        if all(v is not None for v in values):
            reasons = [p.i64(likes_raw + off) for off in (0x1158, 0x11e8)]
            likes = values + [v if v is not None else 0 for v in reasons]
    grade = None
    grade_note = ''
    grade_state = p.q(base + 0x7bfd960)
    if grade_state:
        masked_raw = p.rd(grade_state + 0x18, 40)
        levels_raw = p.rd(grade_state + 0x538, 20)
        keys_raw = p.rd(grade_state + 0x8b8, 44)
        if len(masked_raw) == 40 and len(levels_raw) == 20 and len(keys_raw) == 44:
            masked = struct.unpack('<5Q', masked_raw)
            levels = struct.unpack('<5I', levels_raw)
            keys = struct.unpack('<11I', keys_raw)

            def key(offset):
                return keys[(offset - 0x8b8) // 4]

            experience_keys = (0x8bc, 0x8c0, 0x8c4, 0x8c8, 0x8cc)
            level_keys = ((0x8c8, 0x8dc), (0x8cc, 0x8dc), (0x8d0, 0x8dc), (0x8d4, 0x8dc), (0x8e0, 0x8b8))
            experience = []
            grades = []
            for i in range(5):
                experience.append(masked[i] ^ mask64(key(experience_keys[i]) ^ key(0x8d8)))
                grades.append((levels[i] ^ key(level_keys[i][0]) ^ key(level_keys[i][1])) & 0xffffffff)
            if all(v <= 999999999999 for v in experience) and all(v <= 999999999 for v in grades):
                grade = (experience, grades)
            else:
                grade_note = 'grade mask did not validate'
        else:
            grade_note = 'grade state short read'
    return likes_raw, likes, grade_state, grade, grade_note


def format_facility(f):
    cap_text = 'unknown' if f['level_cap'] is None else str(f['level_cap'])
    alone = level_of(f, f['points'], MAX_LEVEL)
    return ('facility %08x points %d level %d (floor %d, cap %d) level cap %s, '
            'points alone give level %d' % (f['hash'], f['points'], f['level'], f['floor'], f['cap'], cap_text, alone))


def show(pid):
    p = Proc(pid)
    try:
        print('process %d image base %#x mission system %#x' % (pid, p.base, p.q(p.base + 0x7c0aff8)))
        facilities, note = read_facilities(p)
        if not facilities:
            print('facilities: 0 (%s)' % (note or 'unreadable'))
        else:
            if note:
                print('residents: %s' % note)
            cap_note = read_level_caps(p, facilities)
            if cap_note:
                print('level caps: %s' % cap_note)
            print('facilities: %d' % len(facilities))
            for f in facilities:
                print('  ' + format_facility(f))
        likes_state, likes, grade_state, grade, grade_note = read_porter(p, p.base)
        if likes is None:
            print('likes: unreadable (state %#x)' % likes_state)
        else:
            print('likes state %#x local %d online %d cumulative %d/%d reason17 %d/%d' %
                  ((likes_state,) + tuple(likes)))
        if grade is None:
            print('porter grade: unreadable (state %#x%s)' % (grade_state, (', ' + grade_note) if grade_note else ''))
        else:
            print('porter grade %#x experience %s level %s' %
                  ((grade_state,) + tuple([' '.join(str(x) for x in grade[0]),
                                           ' '.join(str(x) for x in grade[1])])))
        carrier, carrier_note = porter_carrier(p, p.base)
        if not carrier:
            print('carried cargo: %s' % carrier_note)
        else:
            rows = material_rows(walk_carrier(p, carrier, set(range(1, 10))))
            crystals = next((row for name, row in rows if name == 'chiral crystals'), None)
            if crystals is None:
                print('chiral crystals carried: 0 (0 cases)')
            else:
                print('chiral crystals carried: %s (%d case%s)' %
                      (amount_text(crystals), crystals['cases'], '' if crystals['cases'] == 1 else 's'))
            print('carried materials: %s' % (materials_text(rows) or 'none'))
        facility_materials, material_note = read_facility_materials(p)
        if facility_materials:
            print('facility materials (best effort: terminal carriers, slots 19..22):')
            for carrier_type, carrier_id, rows in facility_materials:
                print('  carrier type %d id %d: %s' % (carrier_type, carrier_id, materials_text(rows)))
        else:
            print('facility materials: none found%s' % ((' (%s)' % material_note) if material_note else
                                                        ' (terminal carriers, slots 19..22)'))
    finally:
        p.close()


def read_facility_materials(p):
    """Material cargo in terminal/facility carriers' slots 19..22. Best effort: the carrier-to-facility mapping is
    not established live, so no facility name is claimed."""
    manager = p.q(p.base + 0x7bf4968)
    if not manager:
        return [], 'cargo manager not found (image+0x7bf4968)'
    count = p.i32(manager + 0x46d280)
    if not 0 <= count <= 4096:
        return [], 'carrier count %d out of range' % count
    array = p.q(manager + 0x46d288)
    raw = p.rd(array, count * 8)
    if len(raw) != count * 8:
        return [], 'carrier array short read'
    out = []
    for i in range(count):
        carrier = struct.unpack_from('<Q', raw, i * 8)[0]
        if not carrier:
            continue
        carrier_type = p.u32(carrier)
        if carrier_type not in (7, 14):              # 7 Terminal, 14 TerminalShelf
            continue
        rows = material_rows(walk_carrier(p, carrier, {19, 20, 21, 22}))
        if rows:
            out.append((carrier_type, p.i32(carrier + 0x38), rows))
    return out, ''


def compare(pids):
    readers = []
    tables = []
    notes = []
    for pid in pids:
        try:
            p = Proc(pid)
        except Exception as e:
            tables.append({})
            notes.append('process %d: %s' % (pid, e))
            continue
        try:
            facilities, read_note = read_facilities(p)
            tables.append({f['hash']: f['level'] for f in facilities})
            if read_note:
                notes.append('process %d: %s' % (pid, read_note))
        except Exception as e:
            tables.append({})
            notes.append('process %d: %s' % (pid, e))
        readers.append(p)
    for note in notes:
        print('note: ' + note)
    print('facility connection levels for PIDs %s' % ', '.join(str(pid) for pid in pids))
    hashes = sorted(set().union(*(set(t) for t in tables))) if tables else []
    differences = []
    for name_hash in hashes:
        values = [table.get(name_hash) for table in tables]
        print('%08x %s' % (name_hash, ' '.join('-' if v is None else '%2d' % v for v in values)))
        if len(set(values)) > 1:
            differences.append((name_hash, values))
    if differences:
        print('differences: %d; %s' % (len(differences), '; '.join(
            '%08x %s' % (name_hash, '/'.join('-' if v is None else str(v) for v in values))
            for name_hash, values in differences)))
    else:
        print('differences: none')
    for p in readers:
        p.close()


def main(argv):
    if len(argv) == 2 and argv[1] in ('-h', '--help'):
        print(__doc__.strip())
        return 0
    if len(argv) == 3 and argv[2] == 'compare':
        print('usage: progress_read.py compare PID PID PID', file=sys.stderr)
        return 2
    if len(argv) >= 2 and argv[1] == 'compare':
        if len(argv) != 5:
            print('usage: progress_read.py compare PID PID PID', file=sys.stderr)
            return 2
        try:
            pids = [int(pid) for pid in argv[2:]]
        except ValueError:
            print('PIDs must be decimal integers', file=sys.stderr)
            return 2
        compare(pids)
        return 0
    if len(argv) != 2:
        print(__doc__.strip(), file=sys.stderr)
        return 2
    try:
        pid = int(argv[1])
    except ValueError:
        print('PID must be a decimal integer', file=sys.stderr)
        return 2
    try:
        show(pid)
    except RuntimeError as e:
        print('progress_read: %s' % e, file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    raise SystemExit(main(sys.argv))
