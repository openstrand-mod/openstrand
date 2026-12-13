"""Game-free judging for the own-look smoke (ownlook_smoke.py): the look the launcher flow leaves in a copy's inventory, the remembered
look it is compared with, and the log lines. The file format and the types are mod/ownlook.h's (`ownlook v1 b0..b5 have worn known`;
TypeId 0x0d 0x0e 0x0f 0x24 0x31 0x32 0x35). Nothing here touches a game."""
import re

TYPES = (0x0d, 0x0e, 0x0f, 0x24, 0x31, 0x32, 0x35)
BYTE_NAMES = ('lens0', 'lens1', 'frame0', 'frame1', 'cap', 'suit')
BYTE_MAX = (63, 63, 63, 63, 24, 16)    # the largest value the mod writes to each byte (ownlook.h ByteMax)
FLIPPED = (0x0d, 0x0f)                 # glasses A and the cap: the head items whose worn flag the smoke turns over
ALL_KNOWN = (1 << (len(BYTE_NAMES) + len(TYPES))) - 1
FILE_FORMAT = 'ownlook v1 {} {} {} {} {} {} {} {} {}\n'
RESTORED = re.compile(r'^OWNLOOK (?:your look restored \(round (?P<n1>\d+)\)|after the restore \(round (?P<n2>\d+)\): your look is back)', re.M)
NOT_RESTORED = re.compile(r'^OWNLOOK your look is NOT restored', re.M)
ALREADY = re.compile(r'^OWNLOOK your look is this world\'s already', re.M)
REMEMBERED = re.compile(r'^OWNLOOK remembered look: ', re.M)
NONE_YET = re.compile(r'^OWNLOOK no look of yours is remembered yet', re.M)
ON_LINE = re.compile(r'^OWNLOOK on: (?P<what>.*)$', re.M)
CHANGED = re.compile(r'^OWNLOOK remembered look changed', re.M)


def file_name(player):
    return f'own-look-{int(player)}.txt'


def snapshot(state):
    """A looks_read.py `accessories` answer as (bytes[6], have mask, worn mask); None when it is not readable."""
    if not state or any(n not in state for n in BYTE_NAMES):
        return None
    b = [int(state[n]) for n in BYTE_NAMES]
    have = worn = 0
    for row in state.get('accessories', []):
        if row['type'] in TYPES:
            i = TYPES.index(row['type'])
            have |= 1 << i
            if row['worn']:
                worn |= 1 << i
    return b, have, worn


def remembered_from(save_look):
    """A remembered look that differs from the save's in every field that can differ, using only what the save shows.
    Bytes: each takes a different value; the pool is the values the save holds in its other bytes (a colour the save has), else the neighbour
    inside the mod's limit. Accessories: the worn flag of the glasses A and the cap is turned over where the save lists them (a cap off,
    glasses on), the rest stay as the save has them, so the restore has to take off and put on. Returns (bytes, have, worn)."""
    b, have, worn = save_look
    out = list(b)
    for i in range(len(out)):
        if b[i] == 0xff:
            continue                         # unreadable: left as it is (the mod does not write it either)
        pool = [v for j, v in enumerate(b) if j != i and v != b[i] and v != 0xff and v <= BYTE_MAX[i]]
        out[i] = pool[0] if pool else (b[i] + 1 if b[i] + 1 <= BYTE_MAX[i] else b[i] - 1)
    flip = sum(1 << TYPES.index(t) for t in FLIPPED) & have
    return out, have, worn ^ flip


def file_text(look):
    b, have, worn = look
    return FILE_FORMAT.format(*b, have, worn, ALL_KNOWN)


def parse_file(text):
    m = re.match(r'ownlook v1 ' + r'(\d+) ' * 8 + r'(\d+)', (text or '').strip())
    if not m:
        return None
    v = [int(x) for x in m.groups()]
    return v[:6], v[6], v[7]


def differs(a, b):
    """The field names in which two looks differ (bytes by name, accessories by index of TYPES)."""
    out = [BYTE_NAMES[i] for i in range(6) if a[0][i] != b[0][i]]
    out += [f'type_{TYPES[i]:#04x}' for i in range(len(TYPES)) if ((a[2] ^ b[2]) >> i) & 1 and ((a[1] & b[1]) >> i) & 1]
    return out


def restored_round(text):
    """The round the restore was confirmed in (1 or more), or None."""
    m = RESTORED.search(text or '')
    return int(m['n1'] or m['n2']) if m else None


def judge_restore(remembered, after):
    """(ok, differences): AFTER is the copy's look read back from memory; REMEMBERED the file's. Accessories the save does not list (not in AFTER's have mask) are
    never judged: the mod does not force them."""
    d = [BYTE_NAMES[i] for i in range(6) if remembered[0][i] != 0xff and remembered[0][i] != after[0][i]]
    for i in range(len(TYPES)):
        if (after[1] >> i) & 1 and ((remembered[2] >> i) & 1) != ((after[2] >> i) & 1):
            d.append(f'type_{TYPES[i]:#04x}')
    return not d, d


def judge_kept(save, after):
    """The control: the copy still shows the save's own look."""
    ok = save[0] == after[0] and save[2] == after[2] and save[1] == after[1]
    return ok, differs(save, after)


def picture_note(a, b):
    """What can be said of two pictures without looking at them: identical bytes, or different (animation noise alone differs too)."""
    if a is None or b is None:
        return 'no picture'
    return 'identical bytes' if a == b else 'different bytes: look at both pictures, the check is only that the files differ'
