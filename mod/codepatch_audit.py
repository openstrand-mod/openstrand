"""Check that page protection, executable allocations and instruction-cache flushes stay in codepatch.cpp: every code or
slot patch of the mod goes through codepatch.h (its table, its groups, its arena), so a new hand-written writer cannot
creep back. Counts VirtualProtect, VirtualAlloc, VirtualFree and FlushInstructionCache outside comments and strings in
mod/*.cpp and mod/*.h, other than codepatch.cpp and the tests (*_test.cpp, which build their own pages). Any use fails,
except the uses listed in ALLOWED (file and call, with the reason and how many).

  python3 codepatch_audit.py          check
  python3 codepatch_audit.py --list   every use, file and line"""
from pathlib import Path
import re
import sys

from layout_audit import strip

HERE = Path(__file__).resolve().parent
BACKEND = 'codepatch.cpp'
# Not a patch: safecopy's fault handler gives a game guard page its guard back, inside the handler (no locks, no table).
ALLOWED = {('safecopy.inc', 'VirtualProtect'): 1}
CALLS = re.compile(r'\b(VirtualProtect|VirtualAlloc|VirtualFree|FlushInstructionCache)\b')


def uses(directory=HERE):
    """[(file, line, call)] outside the backend and the tests."""
    out = []
    for p in sorted(Path(directory).iterdir()):
        if p.suffix not in ('.cpp', '.h', '.inc') or p.name == BACKEND: continue
        if p.name.endswith('_test.cpp') or p.name.endswith('_test.h'): continue
        code = strip(p.read_text(errors='replace'))
        for n, line in enumerate(code.split('\n'), 1):
            for m in CALLS.finditer(line): out.append((p.name, n, m.group(1)))
    return out


def unexplained(found, allowed=ALLOWED):
    """The uses beyond each allowed file and call's count."""
    seen, out = {}, []
    for name, n, call in found:
        seen[(name, call)] = seen.get((name, call), 0) + 1
        if seen[(name, call)] > allowed.get((name, call), 0): out.append((name, n, call))
    return out


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    every = uses()
    found = unexplained(every)
    if '--list' in argv:
        for name, n, call in every: print(f'  {name}:{n}: {call}')
    if found:
        print(f'codepatch audit: {len(found)} uses of page protection, executable pages or cache flushes outside {BACKEND} '
              '(write code and slots through codepatch.h Group, thunks through codepatch::arena(), buffers through dataPages()):')
        for name, n, call in found[:20]: print(f'  {name}:{n}: {call}')
        return 1
    print(f'codepatch audit: page protection, executable pages and cache flushes only in {BACKEND}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
