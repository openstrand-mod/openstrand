#!/usr/bin/env python3
"""actorcompare.py [--tag T] [--min-rate R] [--json] [--tolerance N] NAME=LOG [NAME=LOG ...]   compare the actor census of N games.

Each LOG is a mod log (or a file of its `ACTORCENSUS` lines) holding the output of the mod's `actorcensus` verb (mod/actorcensus.h):
the delivery bots, floating carriers, world cargo and enemies of one game, each with a key that does not depend on actor ids (a
locator GUID, a class and a 1 m grid place, a cargo code and its holder's slot or its place) and one CRC over the sorted keys per
kind. The newest finished census in each log (for --tag, when given) is used. Per kind and per pair of games it prints the item
counts, whether the CRCs are equal, the match rate (exact keys first, then keys that differ only by one grid cell on a place key:
the 1 m grid's edges) and what only one side has; then, per kind, how many items every game has, how many only some games have.
Exit 0 when every pair is equal or has a rate of at least --min-rate (default 0: report only), 1 below it, 2 for usage.
Nothing here reads a game: it reads logs. `storyplay TAG census` runs the verb in every game and then this comparison."""
import json
import re
import sys
import zlib
from collections import Counter
from functools import reduce
from itertools import combinations

KINDS = ('bot', 'cart', 'cargo', 'enemy')
LINE = re.compile(r'^(?:\[[^\]]*\]\s*)?ACTORCENSUS (item|summary|skipped|done) (.*)$')
FIELD = re.compile(r'(\w+)=(\S+)')
PLACE_KEY = re.compile(r'^(?P<head>[pc]:[^@]*)@(?P<x>-?\d+),(?P<y>-?\d+),(?P<z>-?\d+)$')


def parse(text, tag=None):
    """The newest finished census in `text` (those of `tag` when given): {'tag', 'kinds': {kind: {'keys': [..], 'summary': {..},
    'skipped': why}}, 'done': {..}} or None when there is none. A census ends at its `done` line; lines of another tag are skipped."""
    run = None
    last = None
    for raw in text.splitlines():
        m = LINE.match(raw.strip())
        if not m:
            continue
        what, rest = m.groups()
        f = dict(FIELD.findall(rest))
        if tag is not None and f.get('tag') != tag:
            continue
        if run is None:
            run = {'tag': f.get('tag'), 'kinds': {}, 'done': {}}
        kind = run['kinds'].setdefault(f['kind'], {'keys': [], 'summary': None, 'skipped': None}) if 'kind' in f else None
        if what == 'item' and kind is not None and 'key' in f:
            kind['keys'].append(f['key'])
        elif what == 'summary' and kind is not None:
            kind['summary'] = {k: (int(v, 16) if k == 'crc' else int(v)) for k, v in f.items() if k not in ('tag', 'kind')}
        elif what == 'skipped' and kind is not None:
            kind['skipped'] = re.sub(r'^.*? why=', '', rest)
        elif what == 'done':
            run['done'] = {k: int(v) for k, v in f.items() if k != 'tag' and v.isdigit()}
            last, run = run, None
    return last


def keys_crc(keys):
    """The census's CRC of a sorted key list: zlib's CRC-32 over each key followed by a 0 byte (mod/actorcensus.h keysCrc)."""
    crc = 0
    for k in sorted(keys):
        crc = zlib.crc32(k.encode() + b'\0', crc)
    return crc


def near(a, b, tolerance=1):
    """True when two place keys have the same head and every grid coordinate within `tolerance` cells."""
    ma, mb = PLACE_KEY.match(a), PLACE_KEY.match(b)
    return bool(ma and mb and ma['head'] == mb['head'] and all(abs(int(ma[c]) - int(mb[c])) <= tolerance for c in 'xyz'))


def match(a, b, tolerance=1):
    """(exact, near, only_a, only_b) for two key lists: exact = multiset intersection; near = leftover place keys matched one to one
    within `tolerance` grid cells; the rest are only on one side."""
    ca, cb = Counter(a), Counter(b)
    exact = sum((ca & cb).values())
    ra, rb = sorted((ca - cb).elements()), sorted((cb - ca).elements())
    paired, free = 0, list(rb)
    left = []
    for k in ra:
        hit = next((i for i, o in enumerate(free) if near(k, o, tolerance)), None)
        if hit is None:
            left.append(k)
        else:
            free.pop(hit)
            paired += 1
    return exact, paired, left, free


def compare(games, tolerance=1):
    """games: name -> parse() result. Returns {'pairs': [..], 'kinds': {..}}: one row per kind and pair with counts, crc_equal, exact,
    near, rate, only_a, only_b; one row per kind with the counts of every game and how many keys all games share."""
    pairs, kinds = [], {}
    for kind in KINDS:
        have = {n: g['kinds'][kind] for n, g in games.items() if kind in g['kinds'] and not g['kinds'][kind]['skipped']}
        for (na, ga), (nb, gb) in combinations(sorted(have.items()), 2):
            exact, nearly, only_a, only_b = match(ga['keys'], gb['keys'], tolerance)
            total = max(len(ga['keys']), len(gb['keys']))
            sa, sb = ga['summary'] or {}, gb['summary'] or {}
            pairs.append({'kind': kind, 'a': na, 'b': nb, 'n_a': len(ga['keys']), 'n_b': len(gb['keys']), 'crc_equal': bool(sa) and sa.get('crc') == sb.get('crc'),
                          'exact': exact, 'near': nearly, 'rate': round((exact + nearly) / total, 4) if total else 1.0,
                          'only_a': only_a[:20], 'only_b': only_b[:20], 'only_a_count': len(only_a), 'only_b_count': len(only_b)})
        if have:
            counters = {n: Counter(g['keys']) for n, g in have.items()}
            everywhere = sum(reduce(lambda x, y: x & y, counters.values()).values())
            union = sum(max(c[k] for c in counters.values()) for k in set().union(*counters.values()))
            kinds[kind] = {'counts': {n: len(g['keys']) for n, g in have.items()}, 'in_all': everywhere, 'in_some': union - everywhere,
                           'summary_n': {n: (g['summary'] or {}).get('n') for n, g in have.items()},
                           'crc_all_equal': len({(g['summary'] or {}).get('crc') for g in have.values()}) == 1}
        for n, g in games.items():
            if kind in g['kinds'] and g['kinds'][kind]['skipped']:
                kinds.setdefault(kind, {'counts': {}, 'in_all': 0, 'in_some': 0, 'summary_n': {}, 'crc_all_equal': False})['skipped_' + n] = g['kinds'][kind]['skipped']
    return {'pairs': pairs, 'kinds': kinds}


def check_summaries(games):
    """Problems in the logs themselves: a summary whose count or CRC does not match its item lines (lines were cut by --radius, or the
    log is damaged). Item lines are only comparable when the census ran without --radius or nolines."""
    out = []
    for n, g in games.items():
        for kind, k in g['kinds'].items():
            s = k['summary']
            if s and k['keys'] and (s['n'] != len(k['keys']) or s['crc'] != keys_crc(k['keys'])):
                out.append(f'{n} {kind}: summary says n={s["n"]} crc=0x{s["crc"]:08X}, the item lines are {len(k["keys"])} keys crc=0x{keys_crc(k["keys"]):08X}')
    return out


def render(result, notes):
    lines = []
    for p in result['pairs']:
        lines.append(f'{p["kind"]:6} {p["a"]} vs {p["b"]}: {p["n_a"]} / {p["n_b"]} items, crc {"equal" if p["crc_equal"] else "DIFFERENT"}, match {p["exact"]} exact + {p["near"]} near'
                     f' = {p["rate"] * 100:.1f}%, only {p["a"]} {p["only_a_count"]}, only {p["b"]} {p["only_b_count"]}')
        for side, rows in (('a', p['only_a']), ('b', p['only_b'])):
            for k in rows[:5]:
                lines.append(f'         only {p[side]}: {k}')
    for kind, k in result['kinds'].items():
        lines.append(f'{kind:6} all games: {k["counts"]}, in every game {k["in_all"]}, in some {k["in_some"]}, crc {"all equal" if k["crc_all_equal"] else "differ"}')
        for key, v in k.items():
            if key.startswith('skipped_'):
                lines.append(f'         {key[8:]} did not read {kind}: {v}')
    lines += [f'note: {n}' for n in notes]
    return '\n'.join(lines)


def main(argv, read=lambda p: open(p, errors='replace').read(), out=print):
    opts = {'tag': None, 'min_rate': 0.0, 'json': False, 'tolerance': 1}
    logs, i = [], 0
    try:
        while i < len(argv):
            a = argv[i]
            if a in ('-h', '--help'):
                out(__doc__)
                return 0
            if a in ('--tag', '--min-rate', '--tolerance'):
                v = argv[i + 1]
                opts[a[2:].replace('-', '_')] = v if a == '--tag' else float(v) if a == '--min-rate' else int(v)
                i += 2
            elif a == '--json':
                opts['json'] = True
                i += 1
            elif '=' in a and not a.startswith('-'):
                logs.append(a.split('=', 1))
                i += 1
            else:
                raise ValueError(f'unknown argument {a}')
        if len(logs) < 2 or not 0 <= opts['min_rate'] <= 1 or not 0 <= opts['tolerance'] <= 3:
            raise ValueError('need at least two NAME=LOG, --min-rate 0..1, --tolerance 0..3')
    except (ValueError, IndexError) as e:
        out(f'actorcompare: {e}\n{__doc__}')
        return 2
    games, notes = {}, []
    for name, path in logs:
        try:
            g = parse(read(path), opts['tag'])
        except OSError as e:
            out(f'actorcompare: {name}: {e}')
            return 2
        if g is None:
            notes.append(f'{name}: no finished actor census in {path}' + (f' for tag {opts["tag"]}' if opts['tag'] else ''))
        else:
            games[name] = g
    if len(games) < 2:
        out('\n'.join(notes + ['actorcompare: fewer than two games have a census']))
        return 1
    result = compare(games, opts['tolerance'])
    notes += check_summaries(games)
    low = [p for p in result['pairs'] if not p['crc_equal'] and p['rate'] < opts['min_rate']]
    if opts['json']:
        out(json.dumps({**result, 'notes': notes, 'below': [(p['kind'], p['a'], p['b']) for p in low]}))
    else:
        out(render(result, notes))
    return 1 if low else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
