#!/usr/bin/env python3
"""check_shared: each shared helper exists once (common/README.md "Shared code").

The helpers in common/ (http.h, http_client.h, hash.h, utf8.h, json.h, fileio.h, random.h) and core/api.h replaced
copies in every tree. This check counts what a new copy looks like in the C++ sources (tests and vendor/ left out) and
fails when a file holds more of it than its budget below: a budget may only go down. A file not listed has a budget of
0. `--report` prints every count instead.

    python3 tools/check_shared.py [--report]
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TREES = ('common', 'core', 'world', 'directory', 'launcher', 'mod', 'redirect', 'dist')

# name: (what it finds, where the one copy lives, {file: what is left elsewhere, with why})
KINDS = {
    'fnv-basis': (re.compile(r'1469598103934665603|14695981039346656037|0xcbf29ce484222325|2166136261|0x811c9dc5', re.I),
                  ['common/hash.h'], {
                      'common/diag_log.h': 1,      # the log chain's basis, documented with the log format
                      'mod/reptrace.cpp': 1,       # mixes whole 64-bit values, not bytes
                  }),
    # The end of a head looked for, or a Content-Length written: an HTTP message framed by hand.
    'http-framing': (re.compile(r'find\("\\r\\n\\r\\n"|Content-Length: "\s*\+'), ['common/http.h', 'common/http_client.h'], {
                      'launcher/portmap.cpp': 2,   # UPnP routers answer chunked or until close: not this API's framing
                      'launcher/portmap_win.h': 2,
                      'directory/http.cpp': 1,     # the read loop waiting for a head's end; common/http.h parses it
                      'world/main.cpp': 1,
                  }),
    'atomic-write': (re.compile(r'MoveFileEx[AW]?\(|\+=\s*"\.tmp"|\+\s*"\.tmp"'), ['common/fileio.h'], {
                      'redirect/redirect.cpp': 6,  # the save redirection hooks the game's own moves
                      'launcher/install.cpp': 2,   # moves a staged file over the installed one; no text to write
                  }),
    'utf8-validator': (re.compile(r'0x[cC]2&&|>=0x[cC]2'), ['common/utf8.h'], {
                      'mod/hudtext.cpp': 1,        # decoders of code points for drawing glyphs, not validators
                      'mod/trapopts.h': 1,
                  }),
    'utf8-cutter': (re.compile(r'&0x[cC]0\)==0x80'), ['common/utf8.h'], {
                      'mod/ui.cpp': 1,             # a backspace: drops a whole last character, not a cut to a size
                  }),
    'json-quote': (re.compile(r"""c=='"'\|\|c=='\\\\'"""), ['common/json.h'], {
                      'launcher/core.cpp': 1,      # a name rule that refuses quotes, not a quote
                      'mod/modstatus.cpp': 1,      # ASCII-only status text (other bytes become '?')
                      'mod/perception.cpp': 1,     # ASCII-only log text (other bytes are dropped)
                  }),
    'os-random': (re.compile(r'BCryptGenRandom\(|/dev/urandom|random_device'), ['common/random.h'], {
                      'redirect/redirect.cpp': 1,  # a call never taken that keeps the import bound; no random number
                  }),
    'api-path': (re.compile(r'"/coop/'), ['core/api.h'], {}),
}


def sources():
    for tree in TREES:
        for p in sorted((ROOT / tree).rglob('*')):
            if p.suffix not in ('.cpp', '.h', '.inc') or not p.is_file():
                continue
            rel = p.relative_to(ROOT).as_posix()
            if '/build/' in rel or '/vendor/' in rel or rel.endswith('_test.cpp') or '/tests/' in rel or 'fixture' in rel:
                continue
            yield rel, p.read_text(encoding='utf-8', errors='replace')


def counts():
    out = {k: {} for k in KINDS}
    for rel, text in sources():
        for kind, (pattern, home, _) in KINDS.items():
            if rel in home:
                continue
            n = len(pattern.findall(text))
            if n:
                out[kind][rel] = n
    return out


def main(argv):
    found = counts()
    if '--report' in argv:
        for kind, files in found.items():
            print(f'{kind}: {sum(files.values())} outside its home')
            for rel, n in sorted(files.items()):
                print(f'  {rel}: {n}')
        return 0
    bad = []
    for kind, files in found.items():
        budget = KINDS[kind][2]
        for rel, n in sorted(files.items()):
            if n > budget.get(rel, 0):
                bad.append(f'{kind}: {rel} has {n}, budget {budget.get(rel, 0)} (use {" or ".join(KINDS[kind][1])})')
    if bad:
        print('check_shared: a shared helper was copied again:\n  ' + '\n  '.join(bad))
        return 1
    print('check_shared: every shared helper exists once (' + ', '.join(f'{k} {sum(v.values())} left' for k, v in found.items()) + ')')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
