#!/usr/bin/env python3
"""The Strandbox checklist (docs/design/strandbox-dream.md) and its machine-readable twin (.json), kept in step.
Usage: dream_items.py check                                 both say the same, the ticks and the summary are right (exit 1: what is not)
       dream_items.py set ID STATUS ["EVIDENCE"]            in both files, then the summary; EVIDENCE takes the place of what stood there
       dream_items.py summary                               only the summary, counted again
       dream_items.py list [STATUS]                         one line per item"""
import collections, datetime, json, re, sys, textwrap
from pathlib import Path

HERE = Path(__file__).resolve().parents[1] / 'docs' / 'design'
STATUSES = ('Live-proven', 'Built not live', 'Designed', 'Not started', 'Needs research')
ITEM = re.compile(r'^- \[( |x)\] \*\*(SB-[A-Z]+-\d+)\*\* (.*?)(?=^- \[|^#|^$|\Z)', re.M | re.S)
STATUS = re.compile(r'(%s) \(value (\d), size (S|M|L|XL)\) \| (.*?) \| Depends on:' % '|'.join(STATUSES))
flat = lambda s: ' '.join(s.split())


def items(md):
    """ID -> (tick, status, value, size, evidence) as the text says."""
    out = {}
    for m in ITEM.finditer(md):
        s = STATUS.search(flat(m[3]))
        if s: out[m[2]] = (m[1] == 'x', s[1], int(s[2]), s[3], s[4])
    return out


def summary(data):
    """The table and the two lines around it."""
    areas = collections.OrderedDict()
    for i in data['items']: areas.setdefault(i['area'], collections.Counter())[i['status']] += 1
    row = lambda name, c, b='': '| ' + ' | '.join(f'{b}{x}{b}' for x in (name, *(c[s] for s in STATUSES), sum(c.values()))) + ' |'
    total = sum(areas.values(), collections.Counter())
    table = '\n'.join(['| Area | ' + ' | '.join(STATUSES) + ' | All |', '|---' * (len(STATUSES) + 2) + '|', *(row(a, c) for a, c in areas.items()), row('All', total, '**')])
    live = lambda v: (sum(1 for i in data['items'] if i['value'] == v and i['status'] == 'Live-proven'), sum(1 for i in data['items'] if i['value'] == v))
    return table, 'By value: ' + '; '.join('value %d: %d of %d Live-proven' % (v, *live(v)) for v in (3, 2, 1)) + '.', {s: total[s] for s in STATUSES}


def with_summary(md, data):
    table, by_value, counts = summary(data); data['summary'] = counts
    md, n = re.subn(r'^\| Area \| Live-proven .*?^\| \*\*All\*\*[^\n]*$', lambda _: table, md, flags=re.M | re.S)
    md, k = re.subn(r'^By value: .*?Live-proven\.$', lambda _: by_value, md, flags=re.M | re.S)
    md, j = re.subn(r'^Counts per status, as of [\d-]+:', f"Counts per status, as of {data['as_of']}:", md, flags=re.M)
    if (n, k, j) != (1, 1, 1): sys.exit('dream_items: the summary was not found in its known form')
    return md


def set_item(md, data, ident, status, evidence=None):
    if status not in STATUSES: sys.exit(f'dream_items: unknown status {status!r}: ' + ', '.join(STATUSES))
    entry = next((i for i in data['items'] if i['id'] == ident), None)
    found = next((m for m in ITEM.finditer(md) if m[2] == ident), None)
    if not entry or not found: sys.exit(f'dream_items: no item {ident}')
    body = flat(found[3]); s = STATUS.search(body)
    if not s: sys.exit(f'dream_items: {ident} is not in the known form')
    said = evidence if evidence is not None else s[4]
    if '|' in said: sys.exit('dream_items: no | in the evidence')
    rest = f'{status} (value {s[2]}, size {s[3]}) | {said} | Depends on:' + body[s.end():]
    block = f"- [{'x' if status == 'Live-proven' else ' '}] **{ident}** {body[:s.start()].rstrip()}\n" + textwrap.fill(rest, 118, initial_indent='  ', subsequent_indent='  ', break_long_words=False, break_on_hyphens=False) + '\n'
    entry['status'], entry['evidence'] = status, said
    return md[:found.start()] + block + md[found.end():]


def check(md, data):
    wrong, text = [], items(md)
    for i in data['items']:
        t = text.pop(i['id'], None)
        if not t: wrong.append(f"{i['id']}: not in the text, or not in the known form"); continue
        if t[1] != i['status']: wrong.append(f"{i['id']}: {t[1]} in the text, {i['status']} in the json")
        if t[0] != (t[1] == 'Live-proven'): wrong.append(f"{i['id']}: the tick does not fit {t[1]}")
        if (t[2], t[3]) != (i['value'], i['size']): wrong.append(f"{i['id']}: value and size differ")
    wrong += [f'{k}: only in the text' for k in text]
    if with_summary(md, json.loads(json.dumps(data))) != md or data['summary'] != summary(data)[2]: wrong.append('the summary is not what the items say: dream_items.py summary')
    return wrong


def main(argv, here=HERE):
    files = here / 'strandbox-dream.md', here / 'strandbox-dream.json'
    md, data = files[0].read_text(encoding='utf-8'), json.loads(files[1].read_text(encoding='utf-8'))
    if argv[:1] == ['check']:
        wrong = check(md, data); print('\n'.join(wrong) or f"dream items: {len(data['items'])}, text and json agree"); return bool(wrong)
    if argv[:1] == ['list']:
        for i in data['items']:
            if len(argv) < 2 or i['status'] == argv[1]: print(i['id'], '|', i['status'], '|', i['behaviour'])
        return 0
    if argv[:1] == ['set'] and len(argv) in (3, 4): md = set_item(md, data, *argv[1:])
    elif argv != ['summary']: print(__doc__); return 2
    data['as_of'] = datetime.date.today().isoformat()
    md = with_summary(md, data)
    files[0].write_text(md, encoding='utf-8'); files[1].write_text(json.dumps(data, indent=INDENT, ensure_ascii=False) + '\n', encoding='utf-8')
    return 0


INDENT = 1
if __name__ == '__main__': sys.exit(main(sys.argv[1:]))
