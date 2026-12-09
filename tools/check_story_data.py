#!/usr/bin/env python3
"""check_story_data: the format check of data/story (the story data tables), without the game.

    python3 tools/check_story_data.py [folder]      # default: data/story; exit 1 and one line per problem on failure

Checks, per file: the provenance header, the sha256 of the unchanged body against manifest.txt, the column count and the
GUID format of every row, the vocabularies of the class columns, unique keys, and the row counts. Across files: the row
indexes of the roots and the mirror facts point at real demo rows, no demo play fact is a mirror fact (play facts are never
mirrored), every review line names a demo row, and the generated native/story_catalogue.inc agrees with the text tables
(every GUID as 16 little-endian bytes, every index and the mirror list's crc). README.md in the folder describes the columns.
"""
import hashlib
import re
import sys
import zlib
from pathlib import Path

DEFAULT = Path(__file__).resolve().parent.parent / 'data' / 'story'
HEADER = re.compile(r'^(#|//) OpenStrand import:')
GUID = re.compile(r'^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$')
COMMIT = '937adbe'
# Row counts at the pinned commit. A regenerated table (plan item H2) changes the number here and in the manifest.
COUNTS = {'cutscenes.txt': 611, 'demo-scenes.txt': 197, 'cut-roots.txt': 4697, 'movies.txt': 54, 'mirror-facts.txt': 158,
          'demo-review.txt': 192, 'places.txt': 26}
DEMO_CLASSES = ['story', 'death', 'special', 'other']
TRIGS = ['none', 'walkin', 'area', 'node']
SETTERS = ['unknown', 'graph', 'script', 'network', 'mixed']
ROOT_CLASSES = ['story', 'mission', 'death', 'room', 'cutin', 'bb', 'special', 'other']
MFACT_CLASSES = ['C', 'P', 'F', 'G']
REVIEWS = {'unreviewed': -1, 'ok': 0, 'boss': 1, 'room': 2, 'ok4': 0, 'boss4': 1}
ORDERS = re.compile(r'^(-|\d+(,\d+)*)$')
EPISODE = re.compile(r'^(-|\d+(-\d+)?)$')
INT = re.compile(r'^-?\d+$')
FLOAT = re.compile(r'^-?\d+(\.\d+)?$')


def guid_bytes(text):
    """The 16 bytes the game holds: the first three groups little-endian."""
    h = text.replace('-', '')
    b = bytes.fromhex(h)
    return b[3::-1] + b[5:3:-1] + b[7:5:-1] + b[8:]


class Report:
    def __init__(self):
        self.errors = []

    def bad(self, where, what):
        self.errors.append(f'{where}: {what}')

    def need(self, ok, where, what):
        if not ok:
            self.bad(where, what)
        return ok


def body_lines(raw):
    """The file's lines without the leading provenance header."""
    lines = raw.split('\n')
    while lines and HEADER.match(lines[0]):
        lines.pop(0)
    return lines


def table(folder, name, columns, rep):
    """The data rows of a tab separated file: lists of exactly `columns` fields (bad rows are reported and dropped)."""
    out = []
    path = folder / name
    if not path.exists():
        rep.bad(name, 'missing')
        return out
    for number, line in enumerate(path.read_text(encoding='ascii').split('\n'), 1):
        if not line.strip() or line.startswith('#') or line.startswith('//'):
            continue
        fields = line.split('\t')
        if len(fields) != columns:
            rep.bad(f'{name}:{number}', f'{len(fields)} columns, expected {columns}')
            continue
        out.append(fields)
    return out


def guids(rows, column, name, rep, optional=False):
    for r in rows:
        v = r[column]
        if not (GUID.match(v) or (optional and v == '-')):
            rep.bad(name, f'bad GUID {v!r} in the row of {r[0]!r}')


def unique(values, name, what, rep):
    seen = set()
    for v in values:
        if v in seen:
            rep.bad(name, f'duplicate {what} {v!r}')
        seen.add(v)


def check_manifest(folder, rep):
    path = folder / 'manifest.txt'
    if not path.exists():
        rep.bad('manifest.txt', 'missing')
        return
    listed = {}
    for line in path.read_text(encoding='ascii').split('\n'):
        if line.strip() and not line.startswith('#'):
            fields = line.split('\t')
            if len(fields) != 3:
                rep.bad('manifest.txt', f'bad line {line!r}')
                continue
            listed[fields[0]] = fields
    on_disk = {p.relative_to(folder).as_posix() for p in folder.rglob('*')
               if p.is_file() and p.suffix in ('.txt', '.inc', '.hpp') and p.name != 'manifest.txt'}
    rep.need(on_disk == set(listed), 'manifest.txt', f'files differ from the folder: {sorted(on_disk ^ set(listed))}')
    for name, (_, source, digest) in listed.items():
        path = folder / name
        if not path.exists():
            continue
        raw = path.read_text(encoding='ascii')
        head = [ln for ln in raw.split('\n')[:3]]
        ok = len(head) == 3 and all(HEADER.match(ln) for ln in head) and source in head[0] and f'@{COMMIT}' in head[0] \
            and 'permission' in head[1] and not HEADER.match(raw.split('\n')[3] if len(raw.split('\n')) > 3 else '')
        rep.need(ok, name, 'the three provenance header lines are missing or wrong (source path, commit, permission)')
        got = hashlib.sha256('\n'.join(body_lines(raw)).encode('ascii')).hexdigest()
        rep.need(got == digest, name, 'the content differs from the imported source (sha256 in manifest.txt)')


def check_tables(folder, rep):
    cuts = table(folder, 'cutscenes.txt', 4, rep)
    guids(cuts, 1, 'cutscenes.txt', rep)
    unique((r[1] for r in cuts), 'cutscenes.txt', 'GUID', rep)  # names repeat: a name can have several sequences
    for r in cuts:
        rep.need(re.match(r'^[A-Za-z0-9_]+(/[A-Za-z0-9_]+)?$', r[0]), 'cutscenes.txt', f'bad name {r[0]!r}')
        rep.need(ORDERS.match(r[2]) and EPISODE.match(r[3]), 'cutscenes.txt', f'bad orders or episode in {r[0]!r}')

    movies = table(folder, 'movies.txt', 4, rep)
    guids(movies, 1, 'movies.txt', rep)
    unique((r[1] for r in movies), 'movies.txt', 'GUID', rep)
    for r in movies:
        rep.need(ORDERS.match(r[2]) and EPISODE.match(r[3]), 'movies.txt', f'bad orders or episode in {r[0]!r}')

    demo = table(folder, 'demo-scenes.txt', 20, rep)
    for col in (1, 5, 6, 15, 18):
        guids(demo, col, 'demo-scenes.txt', rep, optional=True)
    unique((r[0] for r in demo), 'demo-scenes.txt', 'row name', rep)
    plays = {}
    for r in demo:
        w = 'demo-scenes.txt'
        rep.need(INT.match(r[2]) and INT.match(r[4]) and INT.match(r[10]), w, f'bad order, area or mission in {r[0]!r}')
        rep.need(r[9] in DEMO_CLASSES and r[11] in TRIGS and r[14] in SETTERS, w, f'unknown class, trig or setter in {r[0]!r}')
        rep.need(all(r[c] in ('0', '1') for c in (8, 12, 13, 16, 17)), w, f'a flag is not 0 or 1 in {r[0]!r}')
        rep.need(INT.match(r[19]), w, f'bad since in {r[0]!r}')
        rep.need((r[6] == '-') == (r[7] == '-'), w, f'play fact GUID and name must both be set or both be "-" in {r[0]!r}')
        if r[6] != '-':
            rep.need(plays.setdefault(r[6], r[7]) == r[7], w, f'one play fact GUID with two names ({r[6]})')

    roots = table(folder, 'cut-roots.txt', 6, rep)
    guids(roots, 0, 'cut-roots.txt', rep)
    unique((r[0] for r in roots), 'cut-roots.txt', 'GUID', rep)
    ok = [r for r in roots if GUID.match(r[0])]
    keys = [guid_bytes(r[0]) for r in ok]
    rep.need(keys == sorted(keys), 'cut-roots.txt', 'rows are not sorted by GUID bytes (the mod bisects them)')
    for r in roots:
        w = 'cut-roots.txt'
        rep.need(r[3] in ROOT_CLASSES and INT.match(r[2]) and INT.match(r[4]) and INT.match(r[5]), w, f'bad row of {r[1]!r}')
        if INT.match(r[5]):
            rep.need(-1 <= int(r[5]) < len(demo), w, f'demo row {r[5]} of {r[1]!r} is out of range')

    mirror = table(folder, 'mirror-facts.txt', 8, rep)
    guids(mirror, 0, 'mirror-facts.txt', rep)
    unique((r[0] for r in mirror), 'mirror-facts.txt', 'GUID', rep)
    unique((r[1] for r in mirror), 'mirror-facts.txt', 'name', rep)
    for r in mirror:
        w = 'mirror-facts.txt'
        rep.need(r[2] in ('bool', 'int') and r[3] in MFACT_CLASSES and r[4] in ('0', '1') and r[5] in ('0', '1'), w,
                 f'bad kind, class or flag in {r[1]!r}')
        for col in (6, 7):
            for v in ([] if r[col] == '-' else r[col].split(',')):
                rep.need(v.isdigit() and int(v) < len(demo), w, f'row {v!r} of {r[1]!r} is not a demo row')
    # Play facts are never mirrored (docs: the story fact mirror rules); the lists must not overlap.
    rep.need(not ({r[6] for r in demo} & {r[0] for r in mirror}), 'mirror-facts.txt', 'a demo play fact is also a mirror fact')

    review = table(folder, 'demo-review.txt', 4, rep)
    guids(review, 0, 'demo-review.txt', rep)
    unique((r[0] for r in review), 'demo-review.txt', 'key', rep)
    demo_keys = {r[6] if r[6] != '-' else r[5] for r in demo}
    for r in review:
        rep.need(r[2] in REVIEWS, 'demo-review.txt', f'unknown verdict {r[2]!r}')
        rep.need(r[0] in demo_keys, 'demo-review.txt', f'{r[0]} is neither a play fact nor a root network of a demo row')

    places, names = [], []
    path = folder / 'places.txt'
    for number, line in enumerate(path.read_text(encoding='ascii').split('\n'), 1) if path.exists() else []:
        text = line.split('#', 1)[0].strip()
        if not text:
            continue
        f = text.split()
        if len(f) != 5 or not re.match(r'^[a-z0-9-]{1,32}$', f[0]) or not INT.match(f[1]) or not all(FLOAT.match(v) for v in f[2:]):
            rep.bad(f'places.txt:{number}', f'bad place line {line!r}')
            continue
        names.append(f[0])
        places.append(f)
    unique(names, 'places.txt', 'place name', rep)

    declared, used = set(), []
    path = folder / 'test-areas.txt'
    for number, line in enumerate(path.read_text(encoding='ascii').split('\n'), 1) if path.exists() else []:
        if not line.strip() or line.startswith('#'):
            continue
        if line.startswith('area '):
            m = re.match(r'^area (\S+)(?: (implicit-host|implicit|no-run))?\s*:', line)
            if rep.need(m, f'test-areas.txt:{number}', f'bad area line {line!r}'):
                rep.need(m.group(1) not in declared, f'test-areas.txt:{number}', f'area {m.group(1)} declared twice')
                declared.add(m.group(1))
        else:
            f = line.split()
            if rep.need(len(f) >= 2, f'test-areas.txt:{number}', f'bad rule line {line!r}'):
                used.append((number, [a for a in f[1:] if not a.startswith('~')]))
    for number, areas in used:
        for a in areas:
            rep.need(a in declared, f'test-areas.txt:{number}', f'area {a!r} is not declared')
    rep.need(declared and used, 'test-areas.txt', 'no areas or no rules')

    counts = {'cutscenes.txt': cuts, 'demo-scenes.txt': demo, 'cut-roots.txt': roots, 'movies.txt': movies,
              'mirror-facts.txt': mirror, 'demo-review.txt': review, 'places.txt': places}
    for name, rows in counts.items():
        rep.need(len(rows) == COUNTS[name], name, f'{len(rows)} rows, expected {COUNTS[name]}')
    return dict(cuts=cuts, demo=demo, roots=roots, movies=movies, mirror=mirror, review=review)


def split_args(text):
    out, cur, quoted = [], '', False
    for ch in text:
        if ch == '"':
            quoted = not quoted
        if ch == ',' and not quoted:
            out.append(cur.strip())
            cur = ''
        else:
            cur += ch
    out.append(cur.strip())
    return out


def inc_rows(folder, rep):
    path = folder / 'native' / 'story_catalogue.inc'
    out = {}
    if not path.exists():
        rep.bad('native/story_catalogue.inc', 'missing')
        return out
    for line in path.read_text(encoding='ascii').split('\n'):
        m = re.match(r'^(ST_[A-Z]+)\((.*)\)$', line)
        if m:
            out.setdefault(m.group(1), []).append(split_args(m.group(2)))
    return out


def raw16(args):
    return bytes(int(a, 16) for a in args)


def check_inc(folder, t, rep):
    w = 'native/story_catalogue.inc'
    inc = inc_rows(folder, rep)
    if not inc:
        return

    q = lambda s: '"' + s + '"'
    h = lambda b: [f'0x{x:02x}' for x in b]

    def dash(v):
        return '' if v == '-' else v

    def guid_or_zero(v):
        return ['0'] * 16 if v == '-' else h(guid_bytes(v))  # the generated file writes an absent GUID as sixteen plain 0

    def same(kind, rows, build):
        got = inc.get(kind, [])
        if not rep.need(len(got) == len(rows), w, f'{kind}: {len(got)} rows, the table has {len(rows)}'):
            return
        for i, (g, r) in enumerate(zip(got, rows)):
            if g != build(r):
                rep.bad(w, f'{kind} row {i} ({r[0]}) differs from the text table')
                return

    same('ST_CUT', t['cuts'], lambda r: [q(r[0]), q(dash(r[2])), q(dash(r[3]))] + h(guid_bytes(r[1])))
    same('ST_MOVIE', t['movies'], lambda r: [q(r[0]), q(dash(r[2])), q(dash(r[3]))] + h(guid_bytes(r[1])))
    same('ST_ROOT', t['roots'], lambda r: [q(r[1]), str(ROOT_CLASSES.index(r[3])), str(int(r[4])), str(int(r[5])), str(int(r[2]))]
         + h(guid_bytes(r[0])))
    same('ST_MFACT', t['mirror'], lambda r: [q(r[1]), str(int(r[2] == 'int')), str(MFACT_CLASSES.index(r[3])), r[4], r[5]]
         + h(guid_bytes(r[0])))
    reviews = {r[0]: (REVIEWS[r[2]], 4 if r[2].endswith('4') else 0) for r in t['review']}

    def demo(r):
        key = r[6] if r[6] != '-' else r[5]
        verdict, since = reviews.get(key, (-1, 0))
        return ([q(r[0]), str(int(r[2])), q(dash(r[3])), str(int(r[4])), q(dash(r[7])), r[8], str(DEMO_CLASSES.index(r[9])),
                 str(int(r[10])), str(TRIGS.index(r[11])), r[12], r[13], str(SETTERS.index(r[14])), str(verdict), r[16], r[17],
                 str(max(int(r[19]), since))] + sum((guid_or_zero(r[c]) for c in (1, 5, 6, 15, 18)), []))
    same('ST_DEMO', t['demo'], demo)
    for kind, col in (('ST_MFOWN', 6), ('ST_MFREAD', 7)):
        want = [[str(i), str(int(v))] for i, r in enumerate(t['mirror']) for v in ([] if r[col] == '-' else r[col].split(','))]
        rep.need(inc.get(kind, []) == want, w, f'{kind} pairs differ from the mirror table')
    crc = 0
    for r in t['mirror']:
        crc = zlib.crc32(guid_bytes(r[0]) + bytes([int(r[2] == 'int')]), crc)
    rep.need(inc.get('ST_MFCRC') == [[f'0x{crc & 0xFFFFFFFF:08x}u']], w, 'the mirror list crc differs from the table')
    text = (folder / 'native' / 'story_catalogue.inc').read_text(encoding='ascii')
    want = (f'// rows: {len(t["cuts"])} cutscenes, {len(t["demo"])} demo scenes, {len(t["movies"])} movies, '
            f'{len(t["roots"])} cut roots, {len(t["mirror"])} mirror facts')
    rep.need(want in text.split('\n'), w, 'the row counts line differs from the tables')


def check(folder=DEFAULT):
    folder = Path(folder)
    rep = Report()
    check_manifest(folder, rep)
    before = len(rep.errors)
    t = check_tables(folder, rep)
    if len(rep.errors) == before:
        check_inc(folder, t, rep)  # compared only when the tables themselves are well formed
    return rep.errors


def main(argv):
    errors = check(argv[1] if len(argv) > 1 else DEFAULT)
    for e in errors:
        print('story data: ' + e)
    if errors:
        print(f'story data: {len(errors)} problem(s)')
        return 1
    print('story data: ok ' + ', '.join(f'{k.split(".")[0]} {v}' for k, v in COUNTS.items()))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
