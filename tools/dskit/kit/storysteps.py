#!/usr/bin/env python3
"""storysteps.py TAG VERB ...   story steps for a running trio: area jumps, walk-in triggers, cutscene waits (the engine of storyplay's
`trigger`, `steps`, `areas` and `cutscene` verbs; TAG is the trio's tag, the launch tag is TAGa).

  recipes                              the recipes in story-recipes.json with their documentation
  show NAME [--slot N] [--followers 1,2] [--skip]   the expanded steps of a recipe (nothing runs)
  trigger NAME [--slot N] [--followers 1,2] [--skip] [--dry]   run a recipe (the walk-in trigger of an order's arrival cutscene)
  steps FILE [--slot N] [--dry]        run the steps of a JSON file (a list, or an object with `steps`)
  areas AREA [noaccept] [--slots 0,1,2]  the game's own area change in every listed game at once (areachange.py in a thread each)
  cutscene watch [SECONDS] | wait begin|end [SECONDS] [--slots ..] | skip SLOT [HOLD_MS]   cutscene state, waits, the skip hold

A step is a JSON object with a `type`; `slots` (default: the run's slot) names the games it acts on.
  facts         names: [..]                                   read the facts (objectives.py) and record them
  expect_fact   fact, value                                   fail unless the fact has that value
  wait_fact     fact, value, timeout (s, 60), every (s, 1)    wait for a fact in every listed game
  area          area, accept (true), timeout (150)            the game's own area change (skipped when already there)
  place         at: [x, y, z, heading]                        Sam placed at the point (puppet.ride place)
  hold          at, seconds, every (0.4)                      Sam placed again and again (the ground and the scenes stream in)
  walk_in_trigger  arrive, trigger, until_fact, ...           see below
  cutscene_wait phase (begin|end), timeout (s, 120)           a Cutscene flag in the UI state of every listed game
  skip          hold_ms (3500)                                the skip key held in every listed game (it skips for that game alone)
  note          text                                          a line in the report

walk_in_trigger: the way a trigger volume that does not fire on arrival is reached. It (1) checks `pre` facts and that `until_fact` is
not already set (a consumed trigger), (2) changes area when `area` is given and differs, (3) places Sam at `arrive` again and again
until `load_fact` (when given) has `load_value`, then `settle_seconds` more (the scenes stream in about 40 s after a teleport),
(4) places Sam at `trigger` (`settle_placements` times, 0.4 s apart) and waits `wait_seconds` for `until_fact` to reach `until_value`,
and (5) tries each of `alts` (more trigger points) the same way. The report says which point fired.
Facts are read with objectives.py, so a fact must be in its table (`facts=order16` lists the order 16 ones) and the game running.
Exit 0 when every step passed, 1 on a failed step, 2 for usage. Nothing here completes an order by request: Sam walks into the volume."""
import json
import re
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

KIT = Path(__file__).resolve().parent
RECIPES = KIT / 'story-recipes.json'
TYPES = {
    'facts': ('names',), 'expect_fact': ('fact', 'value'), 'wait_fact': ('fact', 'value'), 'area': ('area',), 'place': ('at',),
    'hold': ('at', 'seconds'), 'walk_in_trigger': ('arrive', 'trigger', 'until_fact'), 'cutscene_wait': ('phase',), 'skip': (), 'note': ('text',),
}
CUTSCENE = re.compile(r'Cutscene')   # the UI state's flags: InGameCutscene, then Cutscene+BossBattle
PLACE_GAP = 0.4


def point(p, name='at'):
    """[x, y, z] or [x, y, z, heading] as four floats; ValueError says what is wrong."""
    if not isinstance(p, (list, tuple)) or len(p) not in (3, 4) or not all(isinstance(v, (int, float)) and not isinstance(v, bool) for v in p):
        raise ValueError(f'{name} must be [x, y, z] or [x, y, z, heading]')
    x, y, z, h = (list(p) + [0])[:4]
    if not all(abs(v) < 1e6 for v in (x, y, z)):
        raise ValueError(f'{name} is out of range')
    return float(x), float(y), float(z), float(h)


def validate(step):
    """The problems of one step (empty when it is fine): its type, its required keys, its points, its numbers."""
    if not isinstance(step, dict):
        return ['a step must be an object']
    kind = step.get('type')
    if kind not in TYPES:
        return [f'unknown step type {kind!r} (known: {", ".join(sorted(TYPES))})']
    bad = [f'{kind}: missing {k}' for k in TYPES[kind] if k not in step]
    for key in ('at', 'arrive', 'trigger'):
        if key in step:
            try:
                point(step[key], key)
            except ValueError as e:
                bad.append(f'{kind}: {e}')
    for alt in step.get('alts', []):
        try:
            point(alt, 'alts')
        except ValueError as e:
            bad.append(f'{kind}: {e}')
    for key in ('timeout', 'seconds', 'every', 'wait_seconds', 'settle_seconds', 'hold_seconds', 'load_timeout', 'alt_wait', 'hold_ms'):
        if key in step and (not isinstance(step[key], (int, float)) or isinstance(step[key], bool) or step[key] < 0 or step[key] > 3600000):
            bad.append(f'{kind}: {key} must be a number from 0 to 3600000')
    if kind == 'cutscene_wait' and step.get('phase') not in ('begin', 'end'):
        bad.append('cutscene_wait: phase must be begin or end')
    if kind == 'area' and not (isinstance(step.get('area'), int) and 0 <= step['area'] <= 0x7ffe):
        bad.append('area: area must be an integer from 0 to 32766')
    if kind == 'facts' and not (isinstance(step.get('names'), list) and step['names'] and all(isinstance(n, str) and re.fullmatch(r'\w+', n) for n in step['names'])):
        bad.append('facts: names must be a list of fact names')
    for key in ('fact', 'until_fact', 'load_fact'):
        if key in step and not (isinstance(step[key], str) and re.fullmatch(r'\w+', step[key])):
            bad.append(f'{kind}: {key} must be a fact name')
    for pre in step.get('pre', []):
        if not (isinstance(pre, dict) and isinstance(pre.get('fact'), str) and re.fullmatch(r'\w+', pre['fact'])):
            bad.append(f'{kind}: each pre must be an object with a fact name')
    if 'slots' in step and not (isinstance(step['slots'], list) and step['slots'] and all(isinstance(s, int) and 0 <= s <= 7 for s in step['slots'])):
        bad.append(f'{kind}: slots must be a list of game numbers')
    return bad


def load_recipes(path=RECIPES):
    return json.loads(Path(path).read_text())


def expand(recipe, slot=0, followers=(), skip=False):
    """The steps of a recipe for a run: steps without `slots` act on SLOT; a step with `"for": "followers"` runs on FOLLOWERS (and is
    dropped without them); a step with `"when": "skip"` is dropped unless SKIP. Every step is validated."""
    out = []
    for raw in recipe['steps']:
        step = dict(raw)
        who = step.pop('for', None)
        when = step.pop('when', None)
        if when == 'skip' and not skip:
            continue
        if who == 'followers':
            if not followers:
                continue
            step['slots'] = list(followers)
        elif who == 'all':
            step['slots'] = [slot, *followers]
        else:
            step.setdefault('slots', [slot])
        bad = validate(step)
        if bad:
            raise ValueError('; '.join(bad))
        out.append(step)
    return out


class Failed(Exception):
    """A step that did not hold: the message says what was seen."""


class Runner:
    """Runs steps against `io`, an object with place(slot, x, y, z, h), area(slot) -> int|None, area_go(slot, area, accept, timeout) -> dict,
    fact(slot, name) -> int|None, ui(slot) -> str, key(slot, line), sleep(s) and clock() -> s (LiveIO below; fakes in the tests)."""

    def __init__(self, io, log=print):
        self.io, self.log = io, log
        self.facts = {}

    # ---- reading
    def read(self, slot, name):
        v = self.io.fact(slot, name)
        self.facts[(slot, name)] = v
        return v

    def poll(self, check, timeout, every=1.0):
        """Calls check() until it returns something truthy (returned) or `timeout` s pass (None)."""
        end = self.io.clock() + timeout
        while True:
            got = check()
            if got:
                return got
            if self.io.clock() >= end:
                return None
            self.io.sleep(every)

    # ---- the steps
    def facts_step(self, step):
        return {'facts': {f'{s}:{n}': self.read(s, n) for s in step['slots'] for n in step['names']}}

    def expect_fact(self, step):
        bad = {s: v for s in step['slots'] if (v := self.read(s, step['fact'])) != step['value']}
        if bad:
            raise Failed(f'{step["fact"]} is {bad} (want {step["value"]})')
        return {'fact': step['fact'], 'value': step['value']}

    def wait_fact(self, step):
        want, name = step['value'], step['fact']
        pending = set(step['slots'])

        def done():
            for s in sorted(pending):
                if self.read(s, name) == want:
                    pending.discard(s)
            return not pending
        if not self.poll(done, step.get('timeout', 60), step.get('every', 1.0)):
            raise Failed(f'{name} did not reach {want} in game(s) {sorted(pending)} within {step.get("timeout", 60)} s')
        return {'fact': name, 'value': want}

    def area(self, step):
        out = {}
        for s in step['slots']:
            now = self.io.area(s)
            if now == step['area']:
                out[s] = 'already there'
                continue
            r = self.io.area_go(s, step['area'], step.get('accept', True), step.get('timeout', 150))
            if not r.get('ok'):
                raise Failed(f'area {step["area"]} in game {s}: {r.get("outcome", "no answer")}')
            out[s] = r.get('outcome')
        return {'area': out}

    def place(self, step):
        x, y, z, h = point(step['at'])
        for s in step['slots']:
            self.io.place(s, x, y, z, h)
        return {'at': [x, y, z, h]}

    def hold(self, step, stop=None):
        """Places again and again for `seconds` (or until stop() says so); returns the seconds held."""
        x, y, z, h = point(step['at'])
        start = self.io.clock()
        while self.io.clock() - start < step['seconds']:
            for s in step['slots']:
                self.io.place(s, x, y, z, h)
            if stop and stop():
                break
            self.io.sleep(step.get('every', PLACE_GAP))
        return {'held': round(self.io.clock() - start, 1)}

    def walk_in_trigger(self, step):
        (slot,) = step['slots'][:1]
        until, until_value = step['until_fact'], step.get('until_value', 1)
        for pre in step.get('pre', []):
            v = self.read(slot, pre['fact'])
            if v != pre.get('value', 1):
                raise Failed(f'precondition {pre["fact"]} is {v} (want {pre.get("value", 1)})')
        if self.read(slot, until) == until_value:
            raise Failed(f'{until} is already {until_value}: the trigger has fired in this world (reload the baseline)')
        report = {'slot': slot}
        if step.get('area') is not None:
            report['area'] = self.area({'slots': [slot], 'area': step['area'], 'accept': True, 'timeout': step.get('area_timeout', 150)})['area']
        ax, ay, az, ah = point(step['arrive'], 'arrive')
        load, load_value = step.get('load_fact'), step.get('load_value', 1)
        loaded = {'at': None}

        def stop():
            if load is None:
                return False
            if loaded['at'] is None and self.read(slot, load) == load_value:
                loaded['at'] = self.io.clock()
            return loaded['at'] is not None and self.io.clock() - loaded['at'] >= step.get('settle_seconds', 10)
        limit = step.get('load_timeout', 90) if load else step.get('hold_seconds', 40)
        held = self.hold({'slots': [slot], 'at': step['arrive'], 'seconds': limit, 'every': step.get('every', PLACE_GAP)}, stop)
        report['arrival'] = {'at': [ax, ay, az, ah], 'held': held['held'], 'loaded': loaded['at'] is not None if load else None}
        if load and loaded['at'] is None:
            raise Failed(f'{load} never became {load_value} within {limit} s at the arrival point')
        points = [step['trigger'], *step.get('alts', [])]
        for i, p in enumerate(points):
            x, y, z, h = point(p, 'trigger')
            for _ in range(step.get('settle_placements', 3)):
                self.io.place(slot, x, y, z, h)
                self.io.sleep(PLACE_GAP)
            wait = step.get('wait_seconds', 15) if i == 0 else step.get('alt_wait', 8)
            if self.poll(lambda: self.read(slot, until) == until_value, wait):
                report['fired'] = {'index': i, 'point': [x, y, z, h], 'fact': until}
                return report
        raise Failed(f'{until} did not reach {until_value} at any of {len(points)} trigger point(s)')

    def cutscene_wait(self, step):
        want = step['phase'] == 'begin'
        pending = set(step['slots'])

        def done():
            for s in sorted(pending):
                if bool(CUTSCENE.search(self.io.ui(s) or '')) == want:
                    pending.discard(s)
            return not pending
        if not self.poll(done, step.get('timeout', 120), step.get('every', 1.0)):
            raise Failed(f'the cutscene did not {"begin" if want else "end"} in game(s) {sorted(pending)} within {step.get("timeout", 120)} s')
        return {'phase': step['phase']}

    def skip(self, step):
        hold = int(step.get('hold_ms', 3500))
        for s in step['slots']:
            self.io.key(s, f'key F10 {hold}')
        return {'hold_ms': hold}

    def note(self, step):
        self.log(f'note: {step["text"]}')
        return {}

    def run(self, steps):
        """Runs the steps in order until one fails. The report: ok, the steps with their outcome and seconds, the failed index, the facts."""
        report = {'ok': True, 'steps': [], 'failed': None}
        handlers = {'facts': self.facts_step, 'expect_fact': self.expect_fact, 'wait_fact': self.wait_fact, 'area': self.area, 'place': self.place,
                    'hold': self.hold, 'walk_in_trigger': self.walk_in_trigger, 'cutscene_wait': self.cutscene_wait, 'skip': self.skip, 'note': self.note}
        for i, step in enumerate(steps):
            bad = validate(step)
            t0 = self.io.clock()
            row = {'i': i, 'type': step.get('type'), 'slots': step.get('slots')}
            try:
                if bad:
                    raise Failed('; '.join(bad))
                row['result'] = handlers[step['type']](step)
                row['ok'] = True
            except Failed as e:
                row.update(ok=False, why=str(e))
            row['seconds'] = round(self.io.clock() - t0, 1)
            report['steps'].append(row)
            self.log(f'step {i} {row["type"]}: {"ok" if row["ok"] else "FAILED: " + row["why"]} ({row["seconds"]} s)')
            if not row['ok']:
                report['ok'], report['failed'] = False, i
                break
        report['facts'] = {f'{s}:{n}': v for (s, n), v in self.facts.items()}
        return report


class LiveIO:
    """The running trio: storyplay's commands (ds.py), objectives.py for facts (Windows, read-only), areachange.py for the area."""

    def __init__(self, tag):
        self.tag = tag   # the launch tag (TAGa)

    def place(self, slot, x, y, z, h):
        import storyplay as sp
        sp.ds(self.tag, slot, 'cmd', 'puppet.ride', 'place', x, y, z, h)

    def _area(self, slot):
        import areachange
        return areachange.Area(self.tag, slot)

    def area(self, slot):
        st, _ = self._area(slot).state()
        return st.get('area')

    def area_go(self, slot, area, accept, timeout):
        return self._area(slot).go(area, accept=accept, timeout=timeout)

    def pid(self, slot):
        import kitenv, smokelib
        return json.loads(smokelib.run_file(kitenv.N + '-live', self.tag, slot).read_text())['pid']

    def fact(self, slot, name):
        import subprocess
        import kitenv, smokelib
        out = subprocess.run([*kitenv.WINPY, smokelib.win(kitenv.KIT / 'objectives.py'), str(self.pid(slot)), f'fact={name}'],
                             capture_output=True, text=True, timeout=120).stdout
        return parse_fact(out, name)

    def ui(self, slot):
        import storyplay as sp
        return sp.ui(self.tag, slot)

    def key(self, slot, line):
        import storyplay as sp
        sp.pad_done(self.tag, slot, [line, 'wait 500'], timeout=30)

    sleep = staticmethod(time.sleep)
    clock = staticmethod(time.monotonic)


def parse_fact(text, name):
    """The value objectives.py printed for NAME (` NAME  UUID = V (...)`) as an int, or None when the line is not there."""
    m = re.search(rf'^\s*{re.escape(name)}\s+[0-9a-fA-F-]{{36}} = (-?\d+)', text, re.M)
    return int(m.group(1)) if m else None


def parse_args(argv):
    """(positionals, options): --slot N, --slots A,B, --followers A,B, --skip, --dry as options."""
    pos, opt, i = [], {'slot': 0, 'slots': None, 'followers': (), 'skip': False, 'dry': False}, 0
    while i < len(argv):
        a = argv[i]
        if a in ('--slot', '--slots', '--followers'):
            if i + 1 >= len(argv):
                raise ValueError(f'{a} needs a value')
            v = argv[i + 1]
            if a == '--slot':
                opt['slot'] = int(v)
            else:
                opt[a[2:]] = tuple(int(x) for x in v.split(',') if x != '')
            i += 2
        elif a in ('--skip', '--dry'):
            opt[a[2:]] = True
            i += 1
        else:
            pos.append(a)
            i += 1
    return pos, opt


def watch_lines(tag, slots, seconds, io=None):
    """The cutscene state of every game, printed when it changes, for SECONDS: the Cutscene flag and the newest CUTFOLLOW and CUTVOTE lines."""
    import storyplay as sp
    io = io or LiveIO(tag)
    end, last = time.monotonic() + seconds, {}
    while True:
        for s in slots:
            now = (bool(CUTSCENE.search(io.ui(s) or '')), tuple(re.findall(r'^(?:CUTFOLLOW|CUTVOTE)[^\n]*', sp._modlog(tag, s), re.M)[-3:]))
            if last.get(s) != now:
                last[s] = now
                print(f's{s} cutscene={"yes" if now[0] else "no"}', *(('| ' + l) for l in now[1]), sep='\n  ' if now[1] else ' ', flush=True)
        if time.monotonic() >= end:
            return 0
        time.sleep(2)


def main(argv, io_factory=LiveIO, out=print):
    if len(argv) < 2 or argv[0] in ('-h', '--help'):
        out(__doc__)
        return 0 if argv[:1] in (['-h'], ['--help']) else 2
    trio, verb = argv[0], argv[1]
    tag = trio + 'a'
    try:
        pos, opt = parse_args(argv[2:])
        if verb == 'recipes':
            for name, r in load_recipes().items():
                out(f'{name}: {r.get("doc", "")}')
            return 0
        if verb in ('show', 'trigger'):
            if len(pos) != 1:
                out(__doc__)
                return 2
            recipes = load_recipes()
            if pos[0] not in recipes:
                out(f'no recipe {pos[0]!r} (known: {", ".join(recipes)})')
                return 2
            steps = expand(recipes[pos[0]], opt['slot'], opt['followers'], opt['skip'])
        elif verb == 'steps':
            if len(pos) != 1:
                out(__doc__)
                return 2
            data = json.loads(Path(pos[0]).read_text())
            steps = data['steps'] if isinstance(data, dict) else data
            steps = [{**s, 'slots': s.get('slots', [opt['slot']])} for s in steps]
        elif verb == 'areas':
            return areas(tag, pos, opt, io_factory, out)
        elif verb == 'cutscene':
            return cutscene(tag, pos, opt, io_factory, out)
        else:
            out(__doc__)
            return 2
    except (ValueError, KeyError, OSError) as e:
        out(f'storysteps: {e}')
        return 2
    if verb == 'show' or opt['dry']:
        for s in steps:
            out(json.dumps(s))
        return 0
    report = Runner(io_factory(tag), log=out).run(steps)
    out(json.dumps(report))
    return 0 if report['ok'] else 1


def areas(tag, pos, opt, io_factory, out):
    """`areas AREA [noaccept] [--slots 0,1,2]`: the area change in every listed game, one thread each; exit 0 when all arrived."""
    import threading
    if not pos or not pos[0].isdigit() or len(pos) > 2 or (len(pos) == 2 and pos[1] != 'noaccept'):
        out(__doc__)
        return 2
    area, slots, io, results = int(pos[0]), opt['slots'] or (0, 1, 2), io_factory(tag), {}
    if not validate({'type': 'area', 'area': area}) == []:
        out(f'area {area} is out of range')
        return 2

    def go(s):
        try:
            results[s] = {'already': True, 'ok': True} if io.area(s) == area else io.area_go(s, area, len(pos) == 1, 150)
        except Exception as e:   # a game that does not answer must not hide the others
            results[s] = {'ok': False, 'outcome': f'error: {e}'}
    threads = [threading.Thread(target=go, args=(s,)) for s in slots]
    [t.start() for t in threads]
    [t.join() for t in threads]
    out(json.dumps({f's{s}': {'ok': r.get('ok'), 'outcome': r.get('outcome', 'already there' if r.get('already') else None)} for s, r in sorted(results.items())}))
    return 0 if all(r.get('ok') for r in results.values()) else 1


def cutscene(tag, pos, opt, io_factory, out):
    sub = pos[0] if pos else ''
    slots = opt['slots'] or (0, 1, 2)
    if sub == 'watch':
        return watch_lines(tag, slots, float(pos[1]) if len(pos) > 1 else 60.0, io_factory(tag))
    if sub == 'wait' and len(pos) >= 2 and pos[1] in ('begin', 'end'):
        step = {'type': 'cutscene_wait', 'phase': pos[1], 'slots': list(slots), 'timeout': float(pos[2]) if len(pos) > 2 else 120}
        report = Runner(io_factory(tag), log=out).run([step])
        out(json.dumps(report))
        return 0 if report['ok'] else 1
    if sub == 'skip' and len(pos) >= 2 and pos[1].isdigit():
        step = {'type': 'skip', 'slots': [int(pos[1])], 'hold_ms': int(pos[2]) if len(pos) > 2 else 3500}
        report = Runner(io_factory(tag), log=out).run([step])
        out(json.dumps(report))
        return 0 if report['ok'] else 1
    out(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
