#!/usr/bin/env python3
"""check_shared: each shared helper exists once (common/README.md "Shared code").

The same count runs over the tests (TEST_KINDS): a test uses common/test_support.h (CHECK, the failure counter, write_file,
TempDir, put_le, testsup::Memory) and the Python fixtures in tools/servertest.py and mod/fakeworld.py, and does not
define its own again or import another test module.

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
                      'redirect/net_probe.cpp': 2, # a stand-in server that keeps what came over the wire, byte for byte
                  }),
    'atomic-write': (re.compile(r'MoveFileEx[AW]?\(|\+=\s*"\.tmp"|\+\s*"\.tmp"'), ['common/fileio.h'], {
                      'redirect/redirect.cpp': 6,  # the save redirection hooks the game's own moves
                      'launcher/install.cpp': 2,   # moves a staged file over the installed one; no text to write
                  }),
    'utf8-validator': (re.compile(r'0x[cC]2&&|>=0x[cC]2'), ['common/utf8.h'], {
                      'mod/hudtext.cpp': 1,        # decoders of code points for drawing glyphs, not validators
                      'mod/trapopts.h': 1,
                      'world/dashboard_editor.h': 1,   # the page's own decoder, in JavaScript
                  }),
    'utf8-cutter': (re.compile(r'&0x[cC]0\)==0x80'), ['common/utf8.h'], {
                      'mod/ui.cpp': 1,             # a backspace: drops a whole last character, not a cut to a size
                  }),
    'json-quote': (re.compile(r"""c=='"'\|\|c=='\\\\'"""), ['common/json.h'], {
                      'launcher/core.cpp': 1,      # a name rule that refuses quotes, not a quote
                      'mod/modstatus.cpp': 1,      # ASCII-only status text (other bytes become '?')
                  }),
    'os-random': (re.compile(r'BCryptGenRandom\(|/dev/urandom|random_device'), ['common/random.h'], {
                      'redirect/redirect.cpp': 1,  # a call never taken that keeps the import bound; no random number
                  }),
    'api-path': (re.compile(r'"/coop/'), ['core/api.h'], {}),
}


# Tests: name: (what a test's own copy looks like, where the one copy lives, {file: what is left, with why}). Matched
# line by line in every *_test.cpp, core/tests/*.cpp and test_*.py; a budget may only go down.
TEST_KINDS = {
    'cpp-check-macro': (re.compile(r'^\s*#\s*define\s+(CHECK|REQUIRE|REQUIRE_EXIT|CHECK_MSG)\b'), 'cpp',
                        ['common/test_support.h'], {}),
    'cpp-failure-counter': (re.compile(r'^\s*(?:static\s+)?(?:unsigned|int)\s+failures\s*='), 'cpp', ['common/test_support.h'], {}),
    'cpp-check-function': (re.compile(r'^\s*(?:static\s+)?(?:inline\s+)?void\s+check\('), 'cpp', ['common/test_support.h'], {}),
    'cpp-includes-a-test': (re.compile(r'#\s*include\s+"[^"]*_test\.cpp"'), 'cpp', [], {}),
    # A fake process memory with no testsup base: a new one derives from testsup::Memory/RegionMemory/FlatMemory.
    'cpp-own-memory': (re.compile(r'^\s*struct\s+(?:Memory|Mem|Fake)\s*\{'), 'cpp', ['common/test_support.h'], {
                      'mod/mstate_test.cpp': 1, 'mod/groupwear_test.cpp': 1, 'mod/labreads_test.cpp': 1,   # fakes of game logic
                      'mod/roads_test.cpp': 1, 'mod/muleat_test.cpp': 1,   # page-backed: unwritten bytes in a page read as zero
                      'mod/vehiclebody_test.cpp': 1, 'mod/weaponslots_test.cpp': 1, 'mod/spawners_test.cpp': 1,
                      'mod/areachange_test.cpp': 1,   # the request's calls counted, on that test's World
                      'launcher/core_test.cpp': 1,   # a fake HTTP transport, not a memory
                  }),
    # Python tests: the harness lives in tools/servertest.py, tools/testports.py and mod/fakeworld.py.
    'py-harness-class': (re.compile(r'^\s*class\s+(?:Server|Game)\b'), 'py', ['tools/servertest.py', 'mod/fakeworld.py'], {
                      'world/test_contracts.py': 1,   # an HTTP stand-in for the game, not the fake world's Game
                      # the live-test kit's stand-ins for a running game's log and keys, not the fake world's Game
                      'tools/dskit/tests/test_bosses_higgs.py': 1, 'tools/dskit/tests/test_bosses_roomexit.py': 1,
                      'tools/dskit/tests/test_bosses_warriors.py': 1, 'tools/dskit/tests/test_bosses_warriors_world.py': 1,
                      'tools/dskit/tests/test_cutvote_smoke.py': 1, 'tools/dskit/tests/test_showcase_keep.py': 1,
                  }),
    'py-harness-function': (re.compile(r'^\s*def\s+(?:oracle|free_port)\('), 'py', ['tools/servertest.py', 'mod/fakeworld.py', 'tools/testports.py'], {
                      'dist/test_dist.py': 1,   # an oracle over Setup's own results, not the harness's
                      'tools/dskit/tests/test_storydrive.py': 1,   # the story driver's oracle, not the harness's
                  }),
    'py-ready-loop': (re.compile(r"'listening'\s+in\b"), 'py', ['tools/servertest.py', 'mod/fakeworld.py'], {
                      'world/test_relay.py': 1,   # asserts the exact start-up lines
                  }),
    'py-test-import': (re.compile(r'^\s*(?:from|import)\s+test_\w+'), 'py', [], {
                      'tools/test_par.py': 1, 'tools/test_test_cache.py': 1,   # test_cache.py is a tool, not a test
                      # the live-test kit's tests share their stand-ins (a game's log, a lock, a built DLL) with each other
                      'tools/dskit/tests/test_bosses_bossstate.py': 1, 'tools/dskit/tests/test_bosses_storyload.py': 1,
                      'tools/dskit/tests/test_bsmoke_B.py': 1, 'tools/dskit/tests/test_fastkit.py': 1,
                      'tools/dskit/tests/test_probe_census.py': 1, 'tools/dskit/tests/test_redirect.py': 1,
                      'tools/dskit/tests/test_warmprobes.py': 1,
                  }),
    'cpp-write-file': (re.compile(r'^\s*static\s+void\s+(?:write|put|writeFile)\(const\s+fs::path&'), 'cpp', ['common/test_support.h'], {
                      'launcher/storysave_test.cpp': 1,   # no parent folders made: the test makes them itself
                  }),
}


def test_sources(kind):
    for tree in TREES + ('tools', 'deploy', 'directory'):
        for p in sorted((ROOT / tree).rglob('*')):
            if not p.is_file():
                continue
            rel = p.relative_to(ROOT).as_posix()
            if '/build/' in rel or '/vendor/' in rel:
                continue
            if kind == 'cpp' and (rel.endswith('_test.cpp') or rel.startswith('core/tests/')):
                yield rel, p.read_text(encoding='utf-8', errors='replace')
            elif kind == 'py' and p.suffix == '.py' and (p.name.startswith('test_') or p.name.endswith('_test.py')):
                yield rel, p.read_text(encoding='utf-8', errors='replace')


def test_counts():
    out = {k: {} for k in TEST_KINDS}
    for kind, (pattern, language, home, _) in TEST_KINDS.items():
        for rel, text in test_sources(language):
            if rel in home:
                continue
            n = sum(1 for line in text.split('\n') if pattern.search(line))
            if n:
                out[kind][rel] = n
    return out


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
    found_tests = test_counts()
    if '--report' in argv:
        for kind, files in found_tests.items():
            print(f'{kind}: {sum(files.values())} in tests')
            for rel, n in sorted(files.items()):
                print(f'  {rel}: {n}')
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
    for kind, files in found_tests.items():
        budget = TEST_KINDS[kind][3]
        for rel, n in sorted(files.items()):
            if n > budget.get(rel, 0):
                bad.append(f'{kind}: {rel} has {n}, budget {budget.get(rel, 0)} (use {" or ".join(TEST_KINDS[kind][2]) or "the shared test modules"})')
    if bad:
        print('check_shared: a shared helper was copied again:\n  ' + '\n  '.join(bad))
        return 1
    print('check_shared: every shared helper exists once (' + ', '.join(f'{k} {sum(v.values())} left' for k, v in found.items()) + '; tests: '
          + ', '.join(f'{k} {sum(v.values())}' for k, v in found_tests.items()) + ')')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
