#!/usr/bin/env python3
"""areachange.py TAG SLOT state | go AREA [noaccept] [--timeout S] | accept | stop | watch SECONDS

The game's own area change on a running copy (the mod's `areachange` verb, mod/areachange.h; lab builds, the reloadable
feature module: `dskit reload SLOT LAUNCHTAG` first). TAG and SLOT as storyplay.py: TAG is the trio's tag (the launch tag is
TAGa), or with --launch-tag the launch tag itself (a one-copy run or warm probe).
  state            one state line: the area manager (+0x48 area, +0x4C pending, +0xA0/+0xA4), session +0x44C, the game state words
  go AREA          RequestAreaChange when the world gate is clear, then waits for `AREACHANGE go .. arrived|timed out`; the
                   loading screen's Accept is pressed by the mod once the screen has waited 2.5 s (`noaccept`: not pressed)
  accept           the Accept now, only when the settle rule holds
  stop             forget a running go
  watch SECONDS    print every AREACHANGE line of the next SECONDS
Prints one JSON object: ok, outcome (arrived, timed out, refused, no answer), the state before and after, the lines.
Exit 0 on ok, 1 otherwise, 2 for usage. Nothing here writes game memory by itself: the module does, on the game thread."""
import json
import re
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

ANSWER = re.compile(r'^AREACHANGE .*$', re.M)
DONE = re.compile(r'^AREACHANGE (arrived|timed out|lost the session):', re.M)
REFUSED = re.compile(r'^AREACHANGE (?:go \d+ refused|go \d+ FAILED|go refused|accept refused|usage|go \d+ refused by the game)[^\n]*', re.M)
FIELD = re.compile(r'(\w+)=(\S+)')
GS_BITS = ('Cutscene', 'Movie', 'Loading', 'Setup', 'SystemPause', 'AreaChanging', 'WaitCloseLoadingScreen')


def parse_state(line):
    """The fields of one `AREACHANGE state:` (or step, or the tail of a go/arrived line): area, pending, valid, mgrstate, arg, arrival,
    session44c, gs (number), gs_bits (list), ls_shown, busy, settled; numbers as int, `none`/`?`/`-` as None."""
    text = line.split('state:', 1)[-1] if 'state:' in line else line
    out = {}
    for k, v in FIELD.findall(text):
        if k == 'gs':
            m = re.match(r'(0x[0-9a-fA-F]+)', v)
            out['gs'] = int(m.group(1), 16) if m else None
            continue
        if k == 'arg':
            a = v.split(',')
            out['arg'] = [int(x) for x in a] if all(re.fullmatch(r'-?\d+', x) for x in a) else None
            continue
        out[k] = int(v) if re.fullmatch(r'-?\d+', v) else None
    m = re.search(r'gs=0x[0-9a-fA-F]+ \(([^)]*)\)', text)
    out['gs_bits'] = [b for b in (m.group(1).split('|') if m else []) if b in GS_BITS]
    return out


def lines_after(text, mark):
    return [m.group(0) for m in ANSWER.finditer(text[mark:])]


def outcome(lines):
    """The verdict of one `go` from its AREACHANGE lines: arrived, timed out, refused (the game or the gate said no),
    no answer."""
    text = '\n'.join(lines)
    if DONE.search(text):
        return DONE.search(text).group(1)
    if REFUSED.search(text):
        return 'refused'
    return 'no answer'


class Area:
    """One copy. `read_log()` returns the whole mod log, `send(words)` writes one `areachange` command line (injected in the tests)."""

    def __init__(self, tag, slot, read_log=None, send=None, sleep=time.sleep, clock=time.monotonic):
        self.tag, self.slot = tag, slot
        import storyplay as sp
        self._read = read_log or (lambda: sp._modlog(tag, slot))
        self._send = send or (lambda words: sp.ds(tag, slot, 'cmd', 'puppet.cargo', 'areachange', *words))
        self.sleep, self.clock = sleep, clock

    def command(self, *words, wait_for=None, timeout=20, poll=0.5):
        """Sends the command and returns the new AREACHANGE lines once `wait_for` (a regex) matches one, or after `timeout` s."""
        mark = len(self._read())
        self._send([str(w) for w in words])
        end = self.clock() + timeout
        rx = re.compile(wait_for) if wait_for else None
        while True:
            new = lines_after(self._read(), mark)
            if new and (rx is None or any(rx.search(l) for l in new)):
                return new
            if self.clock() >= end:
                return new
            self.sleep(poll)

    def state(self):
        lines = self.command('state', wait_for=r'AREACHANGE state:', timeout=15)
        st = [l for l in lines if l.startswith('AREACHANGE state:')]
        return (parse_state(st[-1]), st[-1]) if st else ({}, '')

    def go(self, area, accept=True, timeout=150):
        before, before_line = self.state()
        words = ['go', area] + ([] if accept else ['noaccept'])
        # the answer to the request is quick; the end is `arrived` or `timed out` (the module's own limit is 120 s)
        lines = self.command(*words, wait_for=r'AREACHANGE (go \d+ -> \d+ requested|go \d+ refused|go \d+ FAILED|go refused|usage)', timeout=20)
        res = outcome(lines)
        if any(re.search(r'go \d+ -> \d+ requested', l) for l in lines):   # the game took it: wait for the end
            end = self.clock() + timeout
            while True:
                full = [m.group(0) for m in ANSWER.finditer(self._read())]
                start = max([i for i, l in enumerate(full) if re.match(r'AREACHANGE go \d+ asking', l)] or [0])   # this go's own lines
                lines = full[start:]
                if DONE.search('\n'.join(lines)) or self.clock() >= end:
                    break
                self.sleep(1)
            res = outcome(lines)
        after, after_line = self.state()
        return {'ok': res == 'arrived', 'outcome': res, 'area': area, 'before': before, 'after': after, 'before_line': before_line,
                'after_line': after_line, 'accept_pressed': any('accept pressed' in l for l in lines), 'lines': lines}


def main(argv):
    argv = list(argv)
    launch = '--launch-tag' in argv
    if launch:
        argv.remove('--launch-tag')
    timeout = 150
    if '--timeout' in argv:
        i = argv.index('--timeout'); timeout = int(argv[i + 1]); del argv[i:i + 2]
    if len(argv) < 3 or argv[0] in ('-h', '--help'):
        print(__doc__)
        return 0 if argv[:1] in (['-h'], ['--help']) else 2
    tag, slot, verb, args = argv[0] if launch else argv[0] + 'a', int(argv[1]), argv[2], argv[3:]
    a = Area(tag, slot)
    if verb == 'state':
        st, line = a.state()
        print(json.dumps({'ok': bool(st), 'state': st, 'line': line}))
        return 0 if st else 1
    if verb == 'go':
        if not args or not args[0].isdigit() or len(args) > 2 or (len(args) == 2 and args[1] != 'noaccept'):
            print(__doc__)
            return 2
        r = a.go(int(args[0]), accept=len(args) == 1, timeout=timeout)
        print(json.dumps(r))
        return 0 if r['ok'] else 1
    if verb in ('accept', 'stop'):
        lines = a.command(verb, wait_for=r'AREACHANGE (accept|stopped|stop)', timeout=15)
        ok = any(re.search(r'accept pressed|stopped|stop:', l) for l in lines)
        print(json.dumps({'ok': ok, 'lines': lines}))
        return 0 if ok else 1
    if verb == 'watch' and args and args[0].isdigit():
        mark, end = len(a._read()), time.monotonic() + int(args[0])
        shown = 0
        while time.monotonic() < end:
            new = lines_after(a._read(), mark)
            for l in new[shown:]:
                print(l, flush=True)
            shown = len(new)
            time.sleep(1)
        return 0
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
