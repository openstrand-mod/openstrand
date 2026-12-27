#!/usr/bin/env python3
"""The languages of the launcher and of the drawing over the game (docs/contributing/translating.md): lang/keys.txt has every English line,
lang/CODE.tsv one language, "English TAB translation" (common/tongue.h reads them).
Usage: lang.py check                 every table: known lines only, the same places in braces, how much of it is there (exit 1: something is wrong)
       lang.py todo CODE [N]         the lines that language does not have yet (the first N)
       lang.py merge CODE FILE       takes the lines of FILE ("English TAB translation") into lang/CODE.tsv, in the order of keys.txt
       lang.py try FILE...           looks at such a file without taking it: what is wrong, and which lines are missing (the first 40)
       lang.py embed OUT             the tables as C++, for the programs (Makefiles)"""
import re, sys
from pathlib import Path

LANG = Path(__file__).resolve().parents[1] / 'lang'
SETTINGS = ('@name', '@join', '@comma', '@stop')
HOLES = re.compile(r'\{([#*]?)([1-9])\}')


def keys(path=None):
    return [l for l in (path or LANG / 'keys.txt').read_text(encoding='utf-8').split('\n') if l and not l.startswith('#')]


def table(text):
    """(settings, {English: translation}, [what is wrong])"""
    settings, lines, wrong = {}, {}, []
    for n, l in enumerate(text.split('\n'), 1):
        l = l.rstrip('\r')
        if not l or l.startswith('#'): continue
        if l.count('\t') != 1: wrong.append(f'line {n}: exactly one tab is needed'); continue
        a, b = l.split('\t')
        if a.startswith('@'):
            if a in SETTINGS: settings[a] = b
            else: wrong.append(f'line {n}: unknown setting {a}')
        elif a in lines: wrong.append(f'line {n}: twice: {a}')
        else: lines[a] = b
    return settings, lines, wrong


def judge(settings, lines, known):
    wrong = [] if settings.get('@name') else ['no @name: the language in its own words']
    for a, b in lines.items():
        if a not in known: wrong.append(f'not a line of keys.txt: {a}'); continue
        if not b: continue
        if sorted(HOLES.findall(a)) != sorted(HOLES.findall(b)) and not set(HOLES.findall(b)) <= set(HOLES.findall(a)): wrong.append(f'other places in braces: {a} -> {b}')
        elif set(HOLES.findall(a)) - set(HOLES.findall(b)): wrong.append(f'a place in braces is missing: {a} -> {b}')
        if len({n for _, n in HOLES.findall(a)}) != len(HOLES.findall(a)): wrong.append(f'one number for two places: {a}')
        if '{' in HOLES.sub('', a): wrong.append(f'a brace that is no place: {a}')
        if b != b.strip(): wrong.append(f'a space at an end: {a}')
        if '"' in b and '"' not in a: wrong.append(f'a straight quotation mark: {a} -> {b}')
    return wrong


def write(code, settings, lines, order):
    out = [f'# {settings["@name"]}: "English TAB translation", the lines of keys.txt (docs/contributing/translating.md). Corrections are welcome.', *(f'{k}\t{settings[k]}' for k in SETTINGS if k in settings), '']
    for l in (LANG / 'keys.txt').read_text(encoding='utf-8').rstrip('\n').split('\n'):
        if l.startswith('# ===='): out += ['', l]
        elif l and not l.startswith('#') and lines.get(l): out.append(f'{l}\t{lines[l]}')
    (LANG / f'{code}.tsv').write_text('\n'.join(out) + '\n', encoding='utf-8')


def quoted(s): return '"' + s.replace('\\', '\\\\').replace('"', '\\"').replace('\t', '\\t') + '\\n"'


def main(argv):
    if not argv: print(__doc__); return 2
    order = keys(); known = set(order)
    if argv[0] == 'check':
        bad = [f'keys.txt: twice: {k}' for k in sorted(known) if order.count(k) > 1]
        for p in sorted(LANG.glob('*.tsv')):
            settings, lines, wrong = table(p.read_text(encoding='utf-8')); wrong += judge(settings, lines, known)
            have = sum(1 for k in order if lines.get(k)); print(f'{p.name}: {settings.get("@name", "?")}, {have} of {len(order)} lines'); bad += [f'{p.name}: {w}' for w in wrong]
        print('\n'.join(bad[:60])) if bad else None
        return bool(bad)
    if argv[0] == 'todo':
        p = LANG / f'{argv[1]}.tsv'; have = table(p.read_text(encoding='utf-8'))[1] if p.exists() else {}
        rest = [k for k in order if not have.get(k)]; print('\n'.join(rest[:int(argv[2])] if len(argv) > 2 else rest)); return 0
    if argv[0] == 'merge':
        p = LANG / f'{argv[1]}.tsv'; settings, lines, _ = table(p.read_text(encoding='utf-8')) if p.exists() else ({}, {}, [])
        s2, new, wrong = table(Path(argv[2]).read_text(encoding='utf-8')); settings.update(s2)
        lines = {k: v for k, v in {**lines, **new}.items() if k in known}; settings.setdefault('@name', argv[1])
        wrong += judge(settings, {k: v for k, v in new.items()}, known); write(argv[1], settings, lines, order)
        print(f'{argv[1]}: {sum(1 for k in order if lines.get(k))} of {len(order)} lines'); print('\n'.join(wrong[:80])); return bool(wrong)
    if argv[0] == 'try':
        settings, lines, wrong = {}, {}, []
        for name in argv[1:]:
            s, l, w = table(Path(name).read_text(encoding='utf-8')); settings.update(s); wrong += [f'{Path(name).name}: {x}' for x in w] + [f'{Path(name).name}: twice: {k}' for k in l if k in lines]; lines.update(l)
        wrong += judge(settings, lines, known); rest = [k for k in order if not lines.get(k)]
        print('\n'.join(wrong[:80])); print(f'{len(order) - len(rest)} of {len(order)} lines, {len(wrong)} wrong'); print('\n'.join(['missing:'] + rest[:40]) if rest else 'complete'); return bool(wrong)
    if argv[0] == 'embed':
        out = ['// made by tools/lang.py from lang/*.tsv', 'constexpr Built Tables[]={']
        for p in sorted(LANG.glob('*.tsv')):
            rows = [l for l in p.read_text(encoding='utf-8').split('\n') if l and not l.startswith('#')]
            out.append(f'    {{"{p.stem}",'); out += ['     ' + quoted(r) for r in rows]; out.append('    },')
        out += ['    {"",""}};', '']; text = '\n'.join(out); target = Path(argv[1])
        if not target.exists() or target.read_text(encoding='utf-8') != text: target.parent.mkdir(parents=True, exist_ok=True); target.write_text(text, encoding='utf-8')
        return 0
    print(__doc__); return 2


if __name__ == '__main__': sys.exit(main(sys.argv[1:]))
