#!/usr/bin/env python3
"""Read the native garage of one running game, read-only, and print it as a garage-accept-1 JSON document.

Usage: garage_read.py PID [BASE]     (BASE is hexadecimal; default the pinned image base 0x140000000)

This is the Windows-side half of the `garagenative` smoke: it runs under the copy's native Windows Python (the kit's
Runtime.reader), opens the game's process read-only through garage_accept.win_reader and prints the parking-manager
state and the bounded vehicle census. It never calls a game function and never writes game memory; the recipe only
reads this document. Game-free checks: tools/dskit/tests/test_garagenative_smoke.py.
"""
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(globals().get('__file__', os.curdir))))   # isolated Windows Python
import garage_native as gn


def main(argv=None):
    argv = list(sys.argv[1:] if argv is None else argv)
    if argv[:1] in (['-h'], ['--help'], ['help']):
        print(__doc__)
        return 0
    if len(argv) not in (1, 2):
        print('usage: garage_read.py PID [BASE]', file=sys.stderr)
        return 2
    try:
        pid = int(argv[0])
        base = int(argv[1], 16) if len(argv) == 2 else gn.ga.IMAGE_BASE
    except ValueError:
        print('garage_read: PID and BASE are numbers (BASE hexadecimal)', file=sys.stderr)
        return 2
    try:
        with gn.win_capture(pid, base) as document:
            text = json.dumps(document)
    except Exception as error:   # OpenProcess/ctypes failures: a readable line, never a partial document
        print(f'garage_read: {error}', file=sys.stderr)
        return 1
    print(text)
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
