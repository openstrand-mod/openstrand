#!/usr/bin/env python3
"""devact.py TAG SLOT VERB [ARGS]   a lab dev action in one running game (the mod's `devact` verb, mod/devact.h; lab builds, the
reloadable feature module: `dskit reload SLOT LAUNCHTAG` first). TAG is the trio's tag (the launch tag is TAGa).
  state                      the game's flow, faint and boots state, as one DEVACT line
  faint [X Y [Z]]            the game's own faint (a fainting Sam), optionally with the wake point
  gameover [REASON]          the game's Game Over (REASON 1..255, default 1)
  boots PERCENT | boots log  the boots' life set to PERCENT (0..100), or logged
  goto X Y Z                 Sam to a ground point (puppet.ride goto, with a settle and fall check)
  place ID                   Sam to the front of the construction point ID (place by structure)
  stop                       forget a running goto or place
Waits up to --timeout seconds (default 40) for the DEVACT line that ends the action and prints one JSON object: ok, outcome, lines.
After `faint` the loading screen's Accept is pressed by `areachange.py TAG SLOT accept` (--accept does it once). Exit 0 on ok, 1 otherwise,
2 for usage. Every action refuses itself unless the game is a lab build, settled and on its game thread."""
import json
import re
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

VERBS = {'state': 0, 'faint': 3, 'gameover': 1, 'boots': 1, 'goto': 3, 'place': 1, 'stop': 0}
LINE = re.compile(r'^DEVACT [^\n]*$', re.M)
FAIL = re.compile(r'DEVACT [^\n]*\b(refused|FAILED|usage)\b')
LONG_END = re.compile(r'DEVACT (?:(?:goto|place) (?:settled: |FAILED)|stopped|place refused|goto refused)')   # a goto or place ends on these


def valid(words):
    """The problem with a verb's words (None when fine): the verb, the count of numbers, ranges."""
    if not words or words[0] not in VERBS:
        return f'verb must be one of {", ".join(VERBS)}'
    verb, args = words[0], words[1:]
    if verb in ('goto',) and len(args) not in (2, 3):
        return 'goto needs X Y [Z]'
    if verb == 'faint' and len(args) not in (0, 2, 3):
        return 'faint takes X Y [Z] or nothing'
    if verb == 'boots' and not (len(args) == 1 and (args[0] == 'log' or args[0].isdigit() and int(args[0]) <= 100)):
        return 'boots needs PERCENT 0..100 or log'
    if verb == 'gameover' and not (len(args) == 0 or len(args) == 1 and args[0].isdigit() and 1 <= int(args[0]) <= 255):
        return 'gameover takes an optional reason 1..255'
    if verb == 'place' and not (len(args) == 1 and args[0].isdigit()):
        return 'place needs a construction point id'
    if verb in ('state', 'stop') and args:
        return f'{verb} takes no arguments'
    for a in args:
        if verb in ('goto', 'faint') and not re.fullmatch(r'-?\d+(\.\d+)?', a):
            return f'{a!r} is not a number'
    return None


def run(tag, slot, words, timeout=40, send=None, read_log=None, sleep=time.sleep, clock=time.monotonic):
    """Sends `devact WORDS` and returns {'ok', 'outcome', 'lines'}; the lines are the new DEVACT lines of the log."""
    bad = valid(words)
    if bad:
        return {'ok': False, 'outcome': 'usage: ' + bad, 'lines': []}
    import storyplay as sp
    read_log = read_log or (lambda: sp._modlog(tag, slot))
    send = send or (lambda w: sp.ds(tag, slot, 'cmd', 'puppet.cargo', 'devact', *w))
    mark = len(read_log())
    send([str(w) for w in words])
    end, seen = clock() + timeout, []
    while True:
        seen = LINE.findall(read_log()[mark:])
        if seen and (words[0] not in ('goto', 'place') or any(LONG_END.search(l) for l in seen)):
            break
        if clock() >= end:
            break
        sleep(0.5)
    if not seen:
        return {'ok': False, 'outcome': 'no answer', 'lines': []}
    bad_line = next((l for l in seen if FAIL.search(l)), None)
    return {'ok': bad_line is None, 'outcome': (bad_line or seen[-1])[:200], 'lines': seen}


def main(argv):
    if len(argv) < 3 or argv[0] in ('-h', '--help'):
        print(__doc__)
        return 0 if argv[:1] in (['-h'], ['--help']) else 2
    tag, slot, rest = argv[0] + 'a', None, argv[1:]
    timeout, accept = 40.0, False
    words = []
    i = 0
    while i < len(rest):
        if rest[i] == '--timeout' and i + 1 < len(rest):
            timeout = float(rest[i + 1]); i += 2
        elif rest[i] == '--accept':
            accept = True; i += 1
        else:
            words.append(rest[i]); i += 1
    if not words or not words[0].isdigit():
        print(__doc__)
        return 2
    slot, words = int(words[0]), words[1:]
    r = run(tag, slot, words, timeout)
    if accept and r['ok'] and words[0] == 'faint':
        import areachange
        areachange.Area(tag, slot).command('accept', wait_for=r'AREACHANGE accept', timeout=20)
    print(json.dumps(r))
    return 0 if r['ok'] else (2 if r['outcome'].startswith('usage') else 1)


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
