"""Obstacle-aware walking for live smokes: rays ahead of the porter, a heading around what is in the way, a stuck check.

Game free and import free of side effects: the world is reached through callables the caller passes in (Walker), so the
same code walks a real copy (walkto.py) and a fake 2D world (tests/test_obstacle_walk.py).

Axes are the game's: x and y horizontal, z the height; a yaw is in degrees, 0 north (+y), 90 east (+x).
The mod's ray verb (`puppet.cargo ray X1 Y1 Z1 X2 Y2 Z2 [LAYER];...`, at most 64 rays) answers in its log:
    RAY <i> layer <L> hits <N> first <x> <y> <z> dist <d> hitlayer <hl> kind <0xVT>
    RAY <i> layer <L> hits 0 clear
    RAY <i> failed <why>
    RAY end <count>          (a refusal is one line `RAY refused: <why>`)
"""
import collections
import json
import math
import re

HEIGHTS = (0.5, 1.0, 1.7)        # knee, waist, head above the feet point
SIDE_M = 0.4                     # two more waist rays this far left and right: a rock's edge a thin ray passes still stops the body
PER_HEADING = len(HEIGHTS) + 2   # rays a heading takes: knee, waist, head, waist left, waist right
PROBE_LEN = 3.0                  # metres a probe ray reaches
KNEE_NEAR = 1.2                  # a knee-height hit nearer than this blocks; farther is a rising slope
OFFSETS = (0.0, 30.0, 60.0, 90.0)
MAX_RAYS = 64
STUCK_WINDOW_S = 2.0
STUCK_MOVE_M = 0.3
LEG_MS = 900                     # the longest W leg between probes
MS_PER_M = 220                   # W time that covers a metre (walkto's old pacing)
BACK_MS = 700                    # S after a stuck leg
MAX_STUCK = 6                    # stuck legs before giving up
MAX_BOXED = 3                    # probes in a row with no clear heading before giving up
NO_GAIN_LEGS = 14                # legs without getting 1 m closer before giving up
NO_POSITION_TRIES = 15
SETTLE_S = 0.4                   # pause after a leg before the position is read
AVOID_DEG = 20.0                 # a heading this close to a stuck one, near the same place, is skipped
AVOID_M = 3.0

wrap = lambda a: (a + 180.0) % 360.0 - 180.0


# ------------------------------------------------------------------ rays

def unit(yaw):
    """Game-axis direction (dx, dy) of a yaw."""
    r = math.radians(yaw)
    return math.sin(r), math.cos(r)


def forward_rays(pos, yaw, length=PROBE_LEN, heights=HEIGHTS, side=SIDE_M):
    """Rays (x1, y1, z1, x2, y2, z2) from the feet point POS = (x, y, z) along YAW: at each height (knee first), then at
    the waist height SIDE metres to the left and to the right (PER_HEADING in all)."""
    dx, dy = unit(yaw)
    def ray(h, off):
        ox, oy = dy * off, -dx * off   # to the right of the heading
        return (pos[0] + ox, pos[1] + oy, pos[2] + h, pos[0] + ox + dx * length, pos[1] + oy + dy * length, pos[2] + h)
    return [ray(h, 0.0) for h in heights] + [ray(heights[1], -side), ray(heights[1], side)]


def format_rays(rays, layer=None):
    """The argument text of the ray verb: groups `X1 Y1 Z1 X2 Y2 Z2 [LAYER]` joined by `;`."""
    if len(rays) > MAX_RAYS:
        raise ValueError(f'at most {MAX_RAYS} rays')
    tail = '' if layer is None else f' {layer}'
    return ';'.join(' '.join(f'{v:.2f}' for v in ray) + tail for ray in rays)


def _num(text):
    try:
        return float(text)
    except (TypeError, ValueError):
        return None


def parse_ray_lines(text):
    """The RAY lines of a log text: dict(results={i: result}, end=count or None, refused=why or None).
    A result is dict(i, status 'hit'|'clear'|'failed', layer, dist, first, hitlayer, kind, why). Extra trailing fields
    and a log prefix before RAY are ignored; a hit line whose numbers do not parse counts as failed."""
    out = dict(results={}, end=None, refused=None)
    for line in text.splitlines():
        m = re.search(r'\bRAY refused:?\s*(.*)', line)
        if m:
            out['refused'] = m.group(1).strip() or 'refused'
            continue
        m = re.search(r'\bRAY end\s+(\d+)', line)
        if m:
            out['end'] = int(m.group(1))
            continue
        m = re.search(r'\bRAY (\d+) failed\s*(.*)', line)
        if m:
            i = int(m.group(1))
            out['results'][i] = dict(i=i, status='failed', why=m.group(2).strip())
            continue
        m = re.search(r'\bRAY (\d+) layer (\S+) hits (\d+)(.*)', line)
        if not m:
            continue
        i, layer, hits, rest = int(m.group(1)), m.group(2), int(m.group(3)), m.group(4)
        if hits == 0:
            out['results'][i] = dict(i=i, status='clear', layer=layer, hits=0)
            continue
        f = re.search(r'first (\S+) (\S+) (\S+) dist (\S+)(?: hitlayer (\S+))?(?: kind (\S+))?', rest)
        first = [_num(f.group(k)) for k in (1, 2, 3)] if f else None
        dist = _num(f.group(4)) if f else None
        if not f or dist is None or None in first:
            out['results'][i] = dict(i=i, status='failed', why='unreadable hit line')
            continue
        out['results'][i] = dict(i=i, status='hit', layer=layer, hits=hits, first=first, dist=dist,
                                 hitlayer=f.group(5), kind=f.group(6))
    return out


def ray_results(parsed, count):
    """The parsed lines as a list of COUNT results in ray order; a ray the mod did not answer is `failed`."""
    return [parsed['results'].get(i) or dict(i=i, status='failed', why='no answer') for i in range(count)]


def ask_rays(rays, send, read_log, sleep, clock, layer=None, wait_s=4.0):
    """Send RAYS through send(text) and read the answer from read_log() (the whole log text so far). Returns the list of
    results, or None when the mod refused or did not answer in WAIT_S (an old build): probing is then unavailable."""
    mark = len(read_log())
    send(format_rays(rays, layer))
    end = clock() + wait_s
    while True:
        parsed = parse_ray_lines(read_log()[mark:])
        if parsed['refused'] is not None:
            return None
        if parsed['end'] is not None:
            return ray_results(parsed, len(rays))
        if clock() >= end:
            return None
        sleep(0.2)


# ------------------------------------------------------------------ headings

def ray_blocks(result, near):
    """True when a hit lies within NEAR metres (None: this ray says nothing)."""
    return bool(result) and result.get('status') == 'hit' and result.get('dist') is not None and result['dist'] <= near


def heading_state(knee, waist, head, *sides, length=PROBE_LEN, knee_near=KNEE_NEAR):
    """'blocked', 'clear' or 'unknown' (every ray failed) for the results of one heading. Blocked: a waist, head or side
    hit within the probe length, or a knee hit within KNEE_NEAR (terrain rising gently shows as a knee hit farther on)."""
    rays = (knee, waist, head) + sides
    if all(r is None or r.get('status') == 'failed' for r in rays):
        return 'unknown'
    if any(ray_blocks(r, length) for r in (waist, head) + sides) or ray_blocks(knee, knee_near):
        return 'blocked'
    return 'clear'


def candidate_headings(bearing, prefer=1, offsets=OFFSETS):
    """Headings to try, the target's BEARING straight first, then by smallest deviation, the PREFER side (+1 right, -1
    left) before the other on a tie."""
    side = 1 if prefer >= 0 else -1
    out = []
    for dev in offsets:
        if dev == 0:
            out.append(bearing % 360.0)
        else:
            out += [(bearing + side * dev) % 360.0, (bearing - side * dev) % 360.0]
    return out


def choose_heading(candidates, states, avoid=()):
    """The first candidate whose state is not 'blocked' and is not in AVOID (headings to skip); None when none is."""
    for h, st in zip(candidates, states):
        if st == 'blocked' or any(abs(wrap(h - a)) < AVOID_DEG for a in avoid):
            continue
        return h
    return None


# ------------------------------------------------------------------ stuck

class StuckDetector:
    """Stuck: W held and less than MIN_MOVE metres of progress over the last WINDOW seconds. Feed (t, x, y) samples while
    W is held; a sample with held=False (standing, not pressing) forgets the run, so it is never stuck."""
    def __init__(self, window=STUCK_WINDOW_S, min_move=STUCK_MOVE_M):
        self.window, self.min_move, self.samples = window, min_move, []

    def reset(self):
        self.samples = []

    def add(self, t, x, y, held=True):
        if not held:
            self.samples = []
            return
        self.samples.append((t, x, y)); del self.samples[:-64]

    def stuck(self):
        if len(self.samples) < 2:
            return False
        t, x, y = self.samples[-1]
        old = [s for s in self.samples[:-1] if t - s[0] >= self.window]
        return bool(old) and math.hypot(x - old[-1][1], y - old[-1][2]) < self.min_move


# ------------------------------------------------------------------ presence log

def pose_from_lines(lines):
    """The newest local pose of a presence log's lines as (x, y, z, yaw_deg) in game axes (presence axes are x, height,
    z), or None. An animation row has no local pose."""
    for line in reversed(lines):
        try:
            l = json.loads(line)['local']
            if l.get('available'):
                return l['x'], l['z'], l['y'], l['yaw_deg']
        except Exception:
            pass
    return None


def presence_file(slot, tag):
    """This run's presence log of a copy (named by the run's pid and creation time); the newest of the folder when the run
    file cannot be read. None when the copy has none."""
    from pathlib import Path
    import kitenv, epiccopy
    folder = epiccopy.folder(slot) / 'redirect-data' / 'mod'   # DS_EPIC_SLOT: the Epic copy's mod folder
    try:
        r = json.loads((Path(kitenv.N + '-live') / (f'run-{tag}.json' if slot == 0 else f'run-{tag}-s{slot}.json')).read_text())
        p = folder / f"presence-{r['pid']}-{r['created']:016x}.jsonl"
        if p.exists():
            return p
    except Exception:
        pass
    try:
        return max(folder.glob('presence-*.jsonl'), key=lambda p: p.stat().st_mtime)
    except (ValueError, OSError):
        return None


def read_pose(path):
    """pose_from_lines of the end of a presence log file; None when it cannot be read."""
    try:
        with open(path, 'rb') as f:
            size = f.seek(0, 2); f.seek(max(0, size - 65536))
            tail = f.read().decode('utf-8', 'replace').splitlines()[1 if size > 65536 else 0:]
    except (OSError, TypeError):
        return None
    return pose_from_lines(tail)


# ------------------------------------------------------------------ turning

class Turner:
    """Turns the camera by mouse look for a Walker. The porter's yaw in the presence log is the BODY's: it stays as it is
    while he stands and only follows the camera over a walking leg (0.6 to 0.9 s seen live), and a step back faces it away
    from the camera. So the camera's yaw is kept here as an estimate: set from the body after a long enough W leg, moved by
    what each look should have turned, and left alone by steps back. One look a turn: reading the body straight after a look
    shows no turn, and correcting that again turns far too much. The gain (mouse units a degree) is learned from each leg.
    position() as the Walker's; look(units), hold_w(ms) and back(ms) do the input. Give the Walker turn_to, hold_w and back."""
    GAIN = 16.0              # mouse units a degree to begin with (15 to 25 learned live)
    GAIN_RANGE = (4.0, 25.0)
    MAX_UNITS = 2500
    NEAR_DEG = 12.0          # nearer than this the camera is left alone
    SETTLE_MS = 600          # a W leg shorter than this does not bring the body round to the camera
    MOVED_M = 0.3            # nor does one that went nowhere

    def __init__(self, position, look, hold_w, back, gain=None):
        self.position, self.look, self._hold_w, self._back = position, look, hold_w, back
        self.gain = gain or self.GAIN
        self.camera = None   # estimated yaw of the camera
        self.turn = None     # (camera before the last look, degrees it was meant to turn)
        self.leg = None      # (x, y) where a settling W leg began

    def _learn(self):
        """Reads the body after a W leg: it faces where the camera does."""
        leg, self.leg = self.leg, None
        here = self.position()
        if here is None or here[3] is None:
            return
        if self.camera is None:
            self.camera = here[3]
        if leg is None or math.hypot(here[0] - leg[0], here[1] - leg[1]) < self.MOVED_M:
            return
        if self.turn:
            before, meant = self.turn; turned = wrap(here[3] - before)
            if abs(meant) > 15 and abs(turned) > 5 and (turned > 0) == (meant > 0):
                self.gain = max(self.GAIN_RANGE[0], min(self.GAIN_RANGE[1], self.gain * meant / turned))
        self.camera, self.turn = here[3], None

    def turn_to(self, heading):
        self._learn()
        if self.camera is None:
            return
        err = wrap(heading - self.camera)
        if abs(err) <= self.NEAR_DEG:
            return
        units = max(-self.MAX_UNITS, min(self.MAX_UNITS, self.gain * err))
        self.look(int(units))
        self.turn = (self.camera, units / self.gain)
        self.camera = (self.camera + units / self.gain) % 360.0

    def hold_w(self, ms):
        here = self.position() if ms >= self.SETTLE_MS else None
        self.leg = here and (here[0], here[1])
        self._hold_w(ms)

    def back(self, ms):
        self._learn()        # before the step back faces the body the other way
        self._back(ms)


# ------------------------------------------------------------------ walker

class Walker:
    """Walks to a point in legs: probe, choose a heading, turn, hold W, check for stuck. The world comes in as callables:
    position() -> (x, y, z, yaw) or None; rays(list of 6-tuples) -> list of results (parse_ray_lines shape) or None when
    probing is unavailable; turn_to(yaw_deg) (None: the walker cannot turn, only the straight heading is tried);
    hold_w(ms); back(ms); clock() -> seconds; sleep(seconds); log(text) optional. Without rays it falls back to the stuck
    check alone (result['probes'] is then 'unavailable'). walk() returns dict(result 'arrived'|'stuck'|'timeout'|
    'no_position', at, distance, legs, probes, evidence)."""
    def __init__(self, position, rays, turn_to, hold_w, back, clock, sleep, log=None,
                 leg_ms=LEG_MS, back_ms=BACK_MS, settle_s=SETTLE_S, probe_len=PROBE_LEN):
        self.position, self.rays, self.turn_to, self.hold_w, self.back = position, rays, turn_to, hold_w, back
        self.clock, self.sleep, self.log = clock, sleep, log or (lambda text: None)
        self.leg_ms, self.back_ms, self.settle_s, self.probe_len = leg_ms, back_ms, settle_s, probe_len
        self.probes_ok = rays is not None
        self.probe_note = None

    def _probe(self, pos, headings):
        """Per-heading states for HEADINGS from one ray request; ('unknown' for all when probing failed)."""
        if not self.probes_ok:
            return ['unknown'] * len(headings), None
        rays = [r for h in headings for r in forward_rays(pos[:3], h, self.probe_len)]
        try:
            res = self.rays(rays)
        except Exception as e:
            res, self.probe_note = None, f'{type(e).__name__}: {e}'[:120]
        if not res or len(res) != len(rays):
            self.probes_ok = False
            self.probe_note = self.probe_note or 'no answer'
            return ['unknown'] * len(headings), None
        states = [heading_state(*res[PER_HEADING * i:PER_HEADING * (i + 1)], length=self.probe_len) for i in range(len(headings))]
        if all(s == 'unknown' for s in states):
            self.probes_ok = False; self.probe_note = 'every ray failed'
        return states, res

    def walk(self, target, tol=1.2, budget_s=150.0, max_legs=60):
        tx, ty = target
        t0 = self.clock(); det = StuckDetector()
        ev = dict(positions=collections.deque(maxlen=40), headings=collections.deque(maxlen=40),
                  probes=collections.deque(maxlen=3), stuck_events=0, boxed=0)
        avoid = []; side = 0; legs = 0; best = None; no_gain = 0; here = None; d = None

        def finish(result):
            return dict(result=result, at=here and [round(here[0], 2), round(here[1], 2)],
                        distance=None if d is None else round(d, 2), legs=legs,
                        probes='ok' if self.probes_ok else 'unavailable', evidence=dict(
                            positions=list(ev['positions']), headings=list(ev['headings']), probes=list(ev['probes']),
                            stuck_events=ev['stuck_events'], boxed=ev['boxed'], note=self.probe_note))
        misses = 0
        while True:
            here = self.position()
            if here is None:
                misses += 1
                if misses >= NO_POSITION_TRIES:
                    return finish('no_position')
                self.sleep(0.4)
                continue
            misses = 0
            x, y = here[0], here[1]; d = math.hypot(tx - x, ty - y)
            ev['positions'].append([round(self.clock() - t0, 1), round(x, 2), round(y, 2)])
            if d < tol:
                return finish('arrived')
            if self.clock() - t0 >= budget_s or legs >= max_legs:
                return finish('timeout')
            if best is None or d < best - 1.0:
                best, no_gain = d, 0
            else:
                no_gain += 1
                if no_gain >= NO_GAIN_LEGS:
                    return finish('stuck')
            avoid = [a for a in avoid if math.hypot(a[0] - x, a[1] - y) < AVOID_M * 2]
            bearing = math.degrees(math.atan2(tx - x, ty - y)) % 360.0
            err = wrap(bearing - here[3]) if here[3] is not None else 0.0
            prefer = side or (1 if err >= 0 else -1)
            cands = candidate_headings(bearing, prefer, OFFSETS if self.turn_to else (0.0,))
            states, res = self._probe(here, cands)
            near = [a[2] for a in avoid if math.hypot(a[0] - x, a[1] - y) < AVOID_M]
            heading = choose_heading(cands, states, near)
            ev['probes'].append(dict(at=[round(x, 2), round(y, 2)], headings=[round(c) for c in cands], states=states))
            if heading is None:
                ev['boxed'] += 1
                if ev['boxed'] >= MAX_BOXED:
                    return finish('stuck')
                self.back(self.back_ms); det.reset(); legs += 1
                self.sleep(self.settle_s)
                continue
            ev['boxed'] = 0
            dev = wrap(heading - bearing)
            side = 0 if abs(dev) < 1 else (1 if dev > 0 else -1)
            ev['headings'].append(round(heading))
            if self.turn_to:
                self.turn_to(heading)
            det.add(self.clock(), x, y, True)
            self.hold_w(int(min(self.leg_ms, max(250, d * MS_PER_M)))); legs += 1
            self.sleep(self.settle_s)
            after = self.position()
            if after is None:
                continue
            det.add(self.clock(), after[0], after[1], True)
            if det.stuck():
                ev['stuck_events'] += 1
                avoid.append((after[0], after[1], heading))
                self.log(f'stuck at {after[0]:.1f},{after[1]:.1f} heading {heading:.0f}')
                if ev['stuck_events'] >= MAX_STUCK:
                    here = after; d = math.hypot(tx - after[0], ty - after[1])
                    return finish('stuck')
                self.back(self.back_ms); det.reset()
                self.sleep(self.settle_s)
                if not self.turn_to:
                    here = after; d = math.hypot(tx - after[0], ty - after[1])
                    return finish('stuck')

    def line(self, yaw, total_ms, leg_ms=None):
        """Walk along the fixed heading YAW (a walker that cannot turn, or a line already chosen) for TOTAL_MS of W in legs:
        probe ahead before each leg, stop on a blocked line or a stuck leg. Returns dict(result 'done'|'blocked'|'stuck',
        legs=[(x, y, z) after each], evidence)."""
        det = StuckDetector(); walked = 0; out = []; ev = dict(positions=[], probes=[])
        leg_ms = leg_ms or self.leg_ms
        while walked < total_ms:
            here = self.position()
            if here is None:
                return dict(result='no_position', legs=out, evidence=ev, probes='ok' if self.probes_ok else 'unavailable')
            states, res = self._probe(here, [yaw % 360.0])
            ev['probes'].append(dict(at=[round(here[0], 2), round(here[1], 2)], states=states))
            if states[0] == 'blocked':
                return dict(result='blocked', legs=out, evidence=ev, probes='ok' if self.probes_ok else 'unavailable')
            ms = min(leg_ms, total_ms - walked)
            det.add(self.clock(), here[0], here[1], True)
            self.hold_w(ms); walked += ms
            self.sleep(self.settle_s)
            after = self.position()
            if after is None:
                continue
            out.append((after[0], after[1], after[2])); ev['positions'].append([round(after[0], 2), round(after[1], 2)])
            det.add(self.clock(), after[0], after[1], True)
            if det.stuck():
                self.back(self.back_ms)
                return dict(result='stuck', legs=out, evidence=ev, probes='ok' if self.probes_ok else 'unavailable')
        return dict(result='done', legs=out, evidence=ev, probes='ok' if self.probes_ok else 'unavailable')
