"""Test-only fast timers for one live run (README "Fast timers"). DSKIT_FAST=1 (`dskit smoke NAME TAG --fast`,
`dskit warm up TAG --fast`) puts `"test_fast_timers": true` in each copy's mod.json at launch (ds.py) and in the config
group_live writes, and `--test-fast-timers` on every openstrand-server the run starts (group_live, Runtime.spawn, and, through
kitenv, every other smoke's Popen of openstrand-server.exe). Both are default off in the mod checkout and refused by its release
builds (docs/FAST-TIMERS.md there). Only the mod's and the server's own clocks shrink (polls, waits, settles, retries,
cooldowns); no game-side timer changes (the lockers find clock, the paver and ranking requests stay as they are).

Importing this module changes nothing; kitenv calls install() when DSKIT_FAST=1.
  fast.py preflight MOD_CHECKOUT [SLOT_MOD_DLL..]   exit 2 with the reasons when a binary does not know the switch
  fast.py stamp REPORT NAME                          records fast_timers in a smoke's JSON report (dskit, after the run)
  fast.py restore STATE LAB                          a slot mod.json that differs from its clean config only by the key
  fast.py refuse NAME                                exit 2 when fast timers change what NAME asserts (DSKIT_FAST_FORCE=1 runs it)
  fast.py notes [NAME]                               the timer notes (JSON)"""
import json
import os
from pathlib import Path
import subprocess
import sys

KEY = 'test_fast_timers'
FLAG = '--test-fast-timers'
SERVER_LINE = 'TEST-ONLY --test-fast-timers enabled'   # openstrand-server's line at start (world/main.cpp)

# What fast timers change in each smoke that waits on a mod or server clock (normal -> fast, docs/FAST-TIMERS.md), and
# what stays (game clocks). Timings in reports are expected shorter where a wait polls (`until`); fixed sleeps stay.
TIMERS = {
    'groupextras': 'delivery board: the game\'s board GET (mod.boardWaitMs and world.boardWaitMs 10 s -> 0.2 s), so '
                   'board_answers (until 35 s, a look every 5 s) should hold at its first look; chat poll 2 s -> 0.2 s; '
                   'colour roster poll 5 s -> 0.2 s; board put cooldown 10 s -> 1 s (one post only: no change)',
    'together': 'route.together asks (mod 2-60 s -> 0.2-2 s, world 5 s -> 0.2 s): the countdown starts sooner after K; '
                'the 5 s countdown itself and the native rankings (game clock, 300 s) are unchanged',
    'lockers': 'UNCHANGED find clock: findMissions is the game\'s own (600 s, 1200 s once asked): arrive_again is still '
               'needed; only the mod\'s group cargo poll shrinks (1-60 s -> 0.2-2 s)',
    'lostcargo': 'mod lost cargo poll 10 s -> 0.2 s (handed sooner); the game\'s findMissions (600 s) unchanged',
    'contracts': 'strand notices poll 5 s -> 0.2 s, backoff 30 s -> 1 s; the game\'s strand send/update clocks unchanged',
    'mappins': 'group markers refresh 20 s -> 2 s, read 3 s -> 0.2 s, gap 1 s -> 0.2 s; world pins wait 3 s -> 0.2 s',
    'signs': 'group signs waits 1-60 s -> 0.2-2 s, step 1 s -> 0.2 s, retry 10 s -> 1 s; world signs wait 3 s -> 0.2 s',
    'supply': 'materials step 2 s -> 0.25 s, settle 10 s -> 1 s; the smoke\'s fixed sleeps (10, 12, 20 s) still run',
    'wasted': 'group wear refresh 20 s -> 1 s, grace 60 s -> 2 s: durability is shared sooner (watch the wear checks)',
    'parked': 'park after 3 s -> 0.5 s, the copy appears after 6 s -> 1 s, waits 1-60 s -> 0.2-2 s',
    'handover': 'hand-over waits 0.3-60 s -> 0.1-2 s, give 8 s -> 1.5 s, remove 5 s -> 1 s, ask again 3 s -> 0.5 s',
    'groupload': 'vehicle load: remove 5 s -> 1 s, make 8 s -> 1.5 s, load 4 s -> 1 s, ask again 3 s -> 0.5 s',
    'groupcarry': 'carry hold every 8 s -> 1 s, lost after 20 s -> 3 s, answer wait 5 s -> 1 s (a held carry that misses '
                  '3 s of answers ends: watch held_at_back)',
    'zipline': 'ziplines step 5 s -> 0.5 s',
    'livebuild': 'live build waits 1-60 s -> 0.2-2 s, step 1 s -> 0.2 s, retry 10 s -> 1 s; world built wait 3 s -> 0.2 s',
    'grouproads': 'mod roads step 10 s -> 0.5 s; the game\'s paver request (getHighwayResources, 300 s) unchanged: '
                  '`gave` (until 300 s) need not be faster',
    'groupenemies': 'group enemy settle 10 s -> 1 s, step 0.5 s -> 0.15 s',
    'mulepos': 'MULE look 0.2 s -> 0.1 s, send 0.5 s -> 0.15 s, claim stale 1.5 s -> 0.6 s, retarget 1 s -> 0.25 s',
    'fights2': 'fights rejoin quiet 10 s -> 1 s, report again 1 s -> 0.25 s; relay fight offer every 0.9 s -> 0.2 s',
    'bosses': 'story boss hand-off hold 2 s -> 0.4 s, cooldown 5 s -> 1 s, rejoin quiet 3 s -> 0.5 s; replay after fight '
              '10 s -> 1 s; fights rejoin quiet 10 s -> 1 s (ownership can move sooner); the game\'s boss clocks unchanged',
    'levels': 'levels step 2 s -> 0.25 s',
    'rain': 'rain check step 2 s -> 0.25 s; weather renew 15 s -> 1 s',
    'weather': 'weather renew 15 s -> 1 s, check 2 s -> 0.25 s; group weather resend 20 s -> 1 s',
    'serverworld': 'server world retry 5 s -> 0.25 s, slow retry 30 s -> 1 s, waits 5-600 s -> 0.2-5 s',
    'linked': 'server link every 5 s -> 1 s, full exchange every 600 s -> 10 s, hello/lists 0.5 s -> 0.1 s',
    'signals': 'call-out gap 8 s -> 1 s, voice gap 4 s -> 1 s: repeated call-outs are told sooner and more often',
    'pings': 'relay mark every 2 s -> 0.2 s; call-out gaps as signals',
    'orders': 'group orders join settle 15 s -> 3 s, step 1 s -> 0.2 s',
    'groupbt': 'BT settle 10 s -> 1 s',
    'notice': 'notice gap 2.5 s -> 0.3 s, retry 1 s -> 0.2 s',
    'ui': 'chat poll 2 s -> 0.2 s; relay status line every 10 s -> 2 s',
    'strand': 'offer strand settle 20 s -> 1 s, rescan 60 s -> 2 s, timeout 60 s -> 10 s',
    'online': 'online request every 30 s -> 2 s',
    'debugmenu': 'auto continue first after 5 s -> 0.5 s, every 2 s -> 0.3 s',
}
# Smokes whose checks assert a mod or server clock's normal value: fast timers make them fail for the wrong reason.
CONFLICTS = {
    'rescue': 'second_refused asserts the 10 s one-transfusion window (mod.rescueReceiveEveryMs 10 s -> 1 s): the second N, '
              '4 s after the first, is accepted with fast timers',
}


def enabled(env=None):
    return (os.environ if env is None else env).get('DSKIT_FAST') == '1'


def configure(c, env=None):
    """C (a mod.json dict) with the switch on when fast timers are asked for; C itself is changed and returned."""
    if enabled(env):
        c[KEY] = True
    return c


def server_args(args, env=None):
    args = list(args)
    if enabled(env) and FLAG not in args:
        args.append(FLAG)
    return args


def is_server(args):
    """True for an openstrand-server command line (argv list or a command string)."""
    if isinstance(args, (str, bytes, os.PathLike)):
        first = os.fsdecode(args).split()[0] if os.fsdecode(args).split() else ''
    else:
        args = list(args)
        first = os.fsdecode(args[0]) if args else ''
    name = first.replace('\\', '/').rsplit('/', 1)[-1].lower()
    return name in ('openstrand-server.exe', 'openstrand-server')


def with_flag(args):
    """ARGS with the server flag added when they start openstrand-server and lack it; anything else unchanged."""
    if not is_server(args):
        return args
    if isinstance(args, (str, bytes, os.PathLike)):
        text = os.fsdecode(args)
        return text if FLAG in text.split() else text + ' ' + FLAG
    args = list(args)
    return args if FLAG in map(os.fsdecode, args) else args + [FLAG]


_installed = None


def install():
    """Every later subprocess.Popen (and so subprocess.run) of openstrand-server gets the flag. Idempotent."""
    global _installed
    if _installed is not None:
        return _installed
    base = subprocess.Popen

    class FastPopen(base):
        def __init__(self, args, *rest, **kwargs):
            super().__init__(with_flag(args), *rest, **kwargs)

    subprocess.Popen = FastPopen
    _installed = FastPopen
    return FastPopen


def record(name, server_line=None):
    """The report's fast_timers entry."""
    out = dict(on=True, mod_key=KEY, server_flag=FLAG, timers=TIMERS.get(name, 'no mod or server clock this smoke waits '
               'on is listed (docs/FAST-TIMERS.md): timings as usual'))
    if name in CONFLICTS:
        out['conflict'] = CONFLICTS[name]
    if server_line is not None:
        out['server_line'] = bool(server_line)
    return out


def refusal(name, env=None):
    env = os.environ if env is None else env
    if enabled(env) and name in CONFLICTS and env.get('DSKIT_FAST_FORCE') != '1':
        return f'{name} cannot run with fast timers: {CONFLICTS[name]} (DSKIT_FAST_FORCE=1 runs it anyway)'
    return None


def preflight(mod, slot_dlls=()):
    """Reasons the run cannot use fast timers: a binary or the config guard that does not know the switch."""
    mod = Path(mod)
    problems = []
    def knows(path, needle, what):
        path = Path(path)
        if not path.is_file():
            problems.append(f'{what}: {path} is missing')
        elif needle.encode() not in path.read_bytes():
            problems.append(f'{what}: {path} does not know {needle} (build or deploy a checkout with the fast timers)')
    config = mod / 'mod/config.cpp'
    if config.is_file():
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        from feature_smoke import config_keys
        try:
            if KEY not in config_keys(config.read_text()):
                problems.append(f'mod/config.cpp: no {KEY} key (integrate the fast timers first)')
        except ValueError as e:
            problems.append(f'mod/config.cpp: {e}')
    else:
        problems.append(f'{config} is missing')
    knows(mod / 'mod/build/mod.dll', KEY, 'built mod')
    knows(mod / 'world/build/openstrand-server.exe', FLAG, 'built server')
    for dll in slot_dlls:
        knows(dll, KEY, 'deployed mod')
    return problems


def last_json(text):
    """(start, object, end) of the last top-level JSON object in TEXT (a report printed after other output), or None."""
    decoder = json.JSONDecoder()
    starts = [0] if text.startswith('{') else []
    starts += [i + 1 for i in range(len(text) - 1) if text[i] == '\n' and text[i + 1] == '{']
    for start in reversed(starts):
        try:
            obj, end = decoder.raw_decode(text, start)
        except ValueError:
            continue
        if isinstance(obj, dict):
            return start, obj, end
    return None


def stamp(report, name):
    """Record fast_timers in REPORT (a smoke's output file): into its JSON report when there is one (keeping what the
    smoke itself recorded there), else as a line of its own. Returns the entry."""
    path = Path(report)
    text = path.read_text(errors='replace') if path.exists() else ''
    entry = record(name)
    found = last_json(text)
    if found:
        start, obj, end = found
        entry = dict(entry, **obj.get('fast_timers', {}))
        obj['fast_timers'] = entry
        text = text[:start] + json.dumps(obj, indent=2) + text[end:]
    else:
        text += ('' if not text or text.endswith('\n') else '\n') + 'FAST_TIMERS ' + json.dumps(entry) + '\n'
    temp = path.with_name(path.name + '.fast-tmp')
    temp.write_text(text)
    temp.replace(path)
    return entry


def restore(state, lab, slots=(0, 1)):
    """A copy's mod.json that differs from its clean config (dskit's slot-config) only by the switch gets the clean
    text back (ds.py put the switch in at launch; a smoke that does not write configs leaves it). Others untouched."""
    restored = []
    for slot in slots:
        current = Path(lab) / f's{slot}/redirect-data/mod/mod.json'
        clean = Path(state) / f'slot-config/s{slot}-mod.json'
        try:
            now, then = json.loads(current.read_text()), json.loads(clean.read_text())
        except (OSError, ValueError):
            continue
        if KEY in now and KEY not in then and {k: v for k, v in now.items() if k != KEY} == then:
            temp = current.with_name(current.name + '.fast-tmp')
            temp.write_text(clean.read_text())
            temp.replace(current)
            restored.append(slot)
    return restored


def switch_on(path):
    """ds.py launch: the copy's mod.json with the switch on (written whole, then moved into place). True when changed."""
    path = Path(path)
    c = json.loads(path.read_text())
    if c.get(KEY) is True:
        return False
    c[KEY] = True
    temp = path.with_name(path.name + '.fast-tmp')
    temp.write_text(json.dumps(c))
    temp.replace(path)
    return True


def main(argv):
    if not argv or argv[0] in ('-h', '--help', 'help'):
        print(__doc__)
        return 0
    cmd, rest = argv[0], argv[1:]
    if cmd == 'preflight':
        problems = preflight(rest[0], rest[1:])
        for p in problems:
            print('dskit: fast timers: ' + p, file=sys.stderr)
        return 2 if problems else 0
    if cmd == 'stamp':
        stamp(rest[0], rest[1])
        return 0
    if cmd == 'restore':
        for slot in restore(rest[0], rest[1]):
            print(f'dskit: s{slot} mod.json: fast timers switch taken out again (clean config)', file=sys.stderr)
        return 0
    if cmd == 'refuse':
        why = refusal(rest[0])
        if why:
            print('dskit: ' + why, file=sys.stderr)
            return 2
        return 0
    if cmd == 'notes':
        print(json.dumps(record(rest[0]) if rest else dict(timers=TIMERS, conflicts=CONFLICTS), indent=2))
        return 0
    print(f'fast.py: unknown command {cmd}', file=sys.stderr)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
