"""Ratchet on raw game layout in the mod's sources: game memory is named through the layout headers (gamelayout.h,
bt_layout.h), so the raw literals left in the .cpp files and the copies of a layout global may only go down.

Two counts, each against layout_audit_baseline.json:
  files   per mod/*.cpp (not the *_test.cpp): [addresses, offsets]. An address is a hex literal in the image's range
          (0x1000000 <= value < 0x10000000: a global, vtable or function RVA) that is not a code pin's (`0xRVA,{bytes}`:
          the pin tables keep their own literals) nor another build's own place (image.h `{"xbox",0xRVA}`, BuildOnly:
          tools/buildmap.py reads the written-out literal, which is no address of the pinned build); an offset is a hex literal right after `+` or `-` (address
          arithmetic, `p+0x88`). Comments and strings do not count. A file not in the baseline starts at 0.
  values  per address the layout headers define: how many times it is written as a literal anywhere else in mod/
          (sources and headers, not tests, not codepins.h). One definition, used by name, is the goal.

  python3 layout_audit.py            check (fails when a count rises above its baseline)
  python3 layout_audit.py --list     the counts and the files with the most raw literals
  python3 layout_audit.py --update   write the current counts as the baseline; refused when any count rose (a missing
                                     baseline is written as it is: the first one)
Move a raw literal into a layout header (the game's) or a named constant in the module's header (the module's own
bound); never raise the baseline by hand."""
from pathlib import Path
import json
import re
import sys

HERE = Path(__file__).resolve().parent
BASELINE = HERE / 'layout_audit_baseline.json'
LAYOUT = ('gamelayout.h', 'bt_layout.h')
IMAGE_LO, IMAGE_HI = 0x1000000, 0x10000000
_HEX = re.compile(r'(?<![\w.])0[xX][0-9a-fA-F]+(?:[uU]?[lL]{0,2}|[lL]{1,2}[uU]?)\b')
_PIN = re.compile(r'\s*,\s*\{')
_BUILD_BEFORE = re.compile(r'\{\s*"(?:xbox|epic)"\s*,\s*$')   # image.h BuildOnly{"xbox",0x...}, looked up in the text with its strings
_BUILD_AFTER = re.compile(r'\s*\}')
_OFFSET_BEFORE = re.compile(r'[+-]\s*$')


def strip(text):
    """The text with comments and string/char literals blanked (same length, newlines kept)."""
    out, i, n = [], 0, len(text)
    while i < n:
        c = text[i]
        if text.startswith('//', i):
            j = text.find('\n', i)
            j = n if j < 0 else j
            out.append(' ' * (j - i)); i = j
        elif text.startswith('/*', i):
            j = text.find('*/', i + 2)
            j = n if j < 0 else j + 2
            out.append(re.sub(r'[^\n]', ' ', text[i:j])); i = j
        elif c in '"\'':
            if c == '"' and i > 0 and text[i - 1] == 'R':     # raw string R"x(...)x"
                k = text.find('(', i)
                delim = ')' + text[i + 1:k] + '"'
                j = text.find(delim, k)
                j = n if j < 0 else j + len(delim)
            else:
                j = i + 1
                while j < n and text[j] != c:
                    j += 2 if text[j] == '\\' else 1
                j = min(n, j + 1)
            out.append(re.sub(r'[^\n]', ' ', text[i:j])); i = j
        else:
            out.append(c); i += 1
    return ''.join(out)


def literals(text):
    """[(value, is_address, is_offset)] for every hex literal outside comments and strings."""
    code = strip(text)
    out = []
    for m in _HEX.finditer(code):
        value = int(re.sub(r'[uUlL]+$', '', m.group(0)), 16)
        only = bool(_BUILD_AFTER.match(code, m.end()) and _BUILD_BEFORE.search(text[max(0, m.start() - 40):m.start()]))
        address = IMAGE_LO <= value < IMAGE_HI and not only and not _PIN.match(code, m.end())
        offset = not address and value < IMAGE_LO and bool(_OFFSET_BEFORE.search(code[max(0, m.start() - 4):m.start()]))
        out.append((value, address, offset))
    return out


def file_counts(directory=HERE):
    counts = {}
    for p in sorted(Path(directory).glob('*.cpp')):
        if p.name.endswith('_test.cpp'): continue
        lits = literals(p.read_text(errors='replace'))
        counts[p.name] = [sum(1 for _, a, _ in lits if a), sum(1 for _, _, o in lits if o)]
    return counts


def layout_values(directory=HERE):
    """The addresses the layout headers define: {value: 'header'}."""
    found = {}
    for name in LAYOUT:
        p = Path(directory) / name
        if not p.is_file(): continue
        for value, address, _ in literals(p.read_text(errors='replace')):
            if address: found.setdefault(value, name)
    return found


def value_counts(values, directory=HERE):
    counts = {v: 0 for v in values}
    for p in sorted(Path(directory).iterdir()):
        if p.suffix not in ('.cpp', '.h', '.inc') or p.name in LAYOUT or p.name == 'codepins.h' or p.name.startswith('buildmap_'): continue   # buildmap_*.h: generated build maps
        if p.name.endswith('_test.cpp') or p.name.endswith('_test.h') or p.name.startswith('fake_'): continue
        for value, address, _ in literals(p.read_text(errors='replace')):
            if address and value in counts: counts[value] += 1
    return counts


def compare(current_files, current_values, baseline):
    """[problem lines]: a file or value above its baseline (absent = 0)."""
    problems = []
    base_files = baseline.get('files', {})
    for name, (a, o) in sorted(current_files.items()):
        ba, bo = base_files.get(name, [0, 0])
        if a > ba: problems.append(f'{name}: {a} raw addresses, baseline {ba}')
        if o > bo: problems.append(f'{name}: {o} raw offsets, baseline {bo}')
    base_values = baseline.get('values', {})
    for value, n in sorted(current_values.items()):
        b = base_values.get(hex(value), 0)
        if n > b: problems.append(f'{hex(value)} (defined in the layout headers) written {n} times elsewhere, baseline {b}')
    return problems


def totals(files):
    return sum(a for a, _ in files.values()), sum(o for _, o in files.values())


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    files = file_counts()
    values = value_counts(layout_values())
    baseline = json.loads(BASELINE.read_text()) if BASELINE.is_file() else {}
    problems = compare(files, values, baseline)
    a, o = totals(files)
    copies = sum(values.values())
    if '--list' in argv:
        for name, (fa, fo) in sorted(files.items(), key=lambda kv: -sum(kv[1]))[:25]: print(f'  {name}: {fa} addresses, {fo} offsets')
        for value, n in sorted(values.items(), key=lambda kv: -kv[1]):
            if n: print(f'  {hex(value)} ({layout_values()[value]}): {n} copies')
    if problems and not ('--update' in argv and not baseline):
        print('layout audit: raw game layout rose above the baseline (name it in gamelayout.h/bt_layout.h or a module header):\n  '
              + '\n  '.join(problems))
        if '--update' in argv: print('layout audit: --update refused: a count rose')
        return 1
    if '--update' in argv:
        data = {'about': 'layout_audit.py: counts that may only go down', 'totals': {'addresses': a, 'offsets': o, 'copies': copies},
                'files': {k: v for k, v in sorted(files.items()) if v != [0, 0]},
                'values': {hex(k): v for k, v in sorted(values.items()) if v}}
        BASELINE.write_text(json.dumps(data, indent=1, sort_keys=False) + '\n')
        print(f'layout audit: baseline written ({a} addresses, {o} offsets in .cpp files, {copies} copies of layout globals)')
        return 0
    ba, bo = totals({k: tuple(v) for k, v in baseline.get('files', {}).items()})
    print(f'layout audit: {a} raw addresses (baseline {ba}), {o} raw offsets (baseline {bo}) in .cpp files, '
          f'{copies} copies of {len(values)} layout globals (baseline {sum(baseline.get("values", {}).values())})')
    return 0


if __name__ == '__main__':
    sys.exit(main())
