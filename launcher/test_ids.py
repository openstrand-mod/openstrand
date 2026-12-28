"""No two controls of the launcher window share a dialog id. GetDlgItem answers the first control with an id, so a clash
hides a control (an earlier one shared 200 between a label and a button, and the button was never placed). The ids are
read from main.cpp: the enumerators of its enums (the first starts at 101) and the numbers given to label(), heading() and
control() and to the controls buildControls creates by hand. Mutants (copies of the source with one id clashing) must fail.
Usage: test_ids.py [main.cpp]"""
import re, sys
from pathlib import Path


def enum_values(source):
    values = {}
    for m in re.finditer(r'(?m)^enum\s*\{\s*([A-Za-z_]\w*\s*=\s*\d+.*?)\}\s*;', source, re.S):
        value = 0
        for item in m.group(1).split(','):
            item = item.strip()
            if not item:
                continue
            name, _, given = item.partition('=')
            value = int(given, 0) if given.strip() else value + 1
            values.setdefault(name.strip(), []).append(value)
    return values


def window_ids(source):
    """[(id, where)] for every control the launcher window creates."""
    names = enum_values(source)
    out = []
    for name, vs in names.items():
        for v in vs:
            out.append((v, 'enumerator ' + name))
    # Numbers given at creation: label(page,260,...), heading(page,Name,...), control(page,Name,...). An enumerator needs no
    # entry of its own: it is an id already. Literal numbers are ids of their own.
    start = source.index('void buildControls(')
    body = source[start:]
    for m in re.finditer(r'\b(?:label|heading|control)\(\s*\w+\s*,\s*(\d+)\s*,', body):
        out.append((int(m.group(1)), 'literal ' + m.group(1)))
    for m in re.finditer(r'\b(?:label|heading|control)\(\s*\w+\s*,\s*([A-Za-z_]\w*)\s*,', body):
        if m.group(1) not in names:
            out.append((-1, 'unknown id name ' + m.group(1)))
    return out


def clashes(source):
    seen, bad = {}, []
    for ident, where in window_ids(source):
        if ident < 0:
            bad.append(where)
        elif ident in seen and seen[ident] != where:
            bad.append(f'id {ident}: {seen[ident]} and {where}')
        seen[ident] = where
    # Literal ids are collected once per use: the same literal in two creations is two controls with one id.
    literal = [w for _, w in window_ids(source) if w.startswith('literal')]
    for w in set(literal):
        if literal.count(w) > 1:
            bad.append(f'{w} is used by {literal.count(w)} controls')
    return bad


def main():
    path = Path(sys.argv[1] if len(sys.argv) > 1 else Path(__file__).with_name('main.cpp'))
    source = path.read_text(encoding='utf-8')
    ids = window_ids(source)
    if len(ids) < 150:
        print(f'ids: only {len(ids)} ids found: the source layout changed'); return 1
    bad = clashes(source)
    if bad:
        print('ids: clash:\n  ' + '\n  '.join(bad)); return 1
    mutants = {
        'a label takes an enumerator id': ('label(0,252,', 'label(0,101,'),
        'the group page falls back into the labels': ('QuickChatBox=300', 'QuickChatBox=263'),
        'two labels share a literal id': ('label(PageGroup,278,', 'label(PageGroup,293,'),
    }
    for name, (old, new) in mutants.items():
        if old not in source:
            print(f'ids: mutant "{name}" no longer applies: update the test'); return 1
        if not clashes(source.replace(old, new, 1)):
            print(f'ids: mutant "{name}" SURVIVED'); return 1
    print(f'ids: {len(ids)} ids, no clash; {len(mutants)} mutants killed')
    return 0


if __name__ == '__main__':
    sys.exit(main())
