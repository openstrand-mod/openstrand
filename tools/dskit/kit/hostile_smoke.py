#!/usr/bin/env python3
"""Hostile mode (the mod repository's docs/reference/features/jobs.md, "Hostile mode"): a hostile race between the two
copies, the other racer shown and placed on the caption, one shove that lands once on its target; then (phase 2, below)
a battery drain, the result's score and the job's own rules.
Needs a mod build with hostile mode (feature hostile1; feature hostile2 for phase 2) deployed to both copies, and the
checkout's openstrand-server.exe.

Two group-play copies (GroupRun, ep3-28h), the server with `hostile=on` (friends rules otherwise; friendly_fire stays
off: the two are not friends there). Both copies: jobs, job_actions message, hostile (consent). Every step is
soft: recorded in `steps` (and `soft_failed`) with a picture of each copy (`<tag>a-NN-name-sS.png`) and the run goes
on; `pass` is the essential checks below.
 1 together: both at Lake Knot (1145,295,165 and 1148,...), each shows the other.
 2 load: a hostile race (start between them, radius 4; Ridge 40 m east; finish 80 m east) written to both copies'
   jobs/hostile.dsjob.json; `puppet.job load hostile hostile` in both: ready.
 3 go: `puppet.job go` on s0: both held, then running, with one convoy id (mod_status job.team), mode hostile.
 4 apart from the start: s0 goto 8 m east of the start, s1 10 m east (2 m apart, out of the start zone): each shows the
   other within 3 m; mod_status says the field (field 2, place 1 or 2); the caption ("Hostile race - place P of 2",
   three lines) is in the pictures and the telop queue is recorded (ui_game.py reads one-line ASCII text only).
 5 shove: s1's stamina read from the game (ui_game.py: S+0x110 of S+0x104); `puppet.job shove` on s0: s1 logs `JOB
   hostile shove from Host Sam landed`, its status hits_landed 1; s0 logs `Your shove landed on Visiting Sam`,
   landed_out 1; s1's stamina read again right after: dropped by at least 30 % of its maximum and not below 20 %.
 6 once: 3 s later a second shove (inside the 10 s immunity): s1 hits_landed still 1, hits_refused 1 or more.
 7 end: `puppet.job abandon` and `unload` on both.
Pass: the setup's requires, both loaded and running together in mode hostile, the shove landed once on s1 with the
drain, s0 told, the second refused, alive, and the standard ending (configs restored, no crash record, real saves
unchanged, both slots verify, ep1 restored). Usage: dskit smoke hostile TAG [--dry|--plan].

Phase 2 (feature hostile2: the battery drain, a job's own rules, the result's score). HOSTILE_PARTS (default all) adds
parts to the shove above; `HOSTILE_PARTS=shove` is the run above exactly (a job file in both copies, no job token).
With `battery` or `score` the job is the server's: each copy gets a job token (`/coop/job-token`, accounts hostsam and
visitsam) and `online_server` + `job_token` before the launch; the race, with `"pvp": {"actions": ["shove", "battery"],
"friendly_fire": false}`, is written to s0 only, published by it (`puppet.job publish hostile`: `JOB published ID`),
read back from the server (`GET /coop/job?id=`: its `pvp`) and loaded by both with `puppet.job fetch ID hostile`.
battery  after step 6: the rest of the 10 s immunity waited out (from when s1's log said the shove landed);
         `puppet.job battery` on s0: s0 logs `JOB hostile battery asked` and `JOB hostile battery SERIAL at Visiting
         Sam`; s1 logs `JOB hostile battery from Host Sam landed: battery B -> A` with A = B - 40 % of the maximum,
         never under 20 % of it (the maximum and the gauge after from ui_game.py: D+0x4814, D+0x4810; without a
         reading the line's two numbers alone, as a drop); s1's stamina (ui_game.py) not lower than before it. 2 s
         later (inside the new immunity) a second `battery`: s1 `JOB hostile battery from Host Sam refused: ...`, its
         gauge not lower, hits_landed still 2.
score    both walk the race by `puppet.ride goto` in 8 m hops (no teleport for a race: 25 m in 0.5 s, 60 m/s), by Ridge
         to the finish 80 m east: both `JOB result finished` and `JOB hostile score {...}` (hits_landed, hits_taken, ms:
         s0 2 / 0, s1 0 / 2; 1 / 0 and 0 / 1 without the battery part), `JOB verdict`; s0 is told `Hostile result: 2
         hits landed, 0 taken.` (a notice, in the log); the caption's third line (`... | hits 2 landed / 0 taken | boss
         unknown`) is read from the telop queue's lines (ui_game.py telop: soft, the lines' layout is a guess from
         game_offsets.md) and is in the pictures. The server's `GET /coop/job-board?id=&digest=`: a row per copy, each
         with `score` whose `ms` is the row's `ms`; `puppet.job board` on s0: `JOB board score {...}` in its log.
rules    after the end: a second job file on s0 alone (the same line, `"pvp": null`), `load norules hostile`,
         `puppet.job battery`: `JOB hostile battery not sent: action disabled by this job` (a soft step only).
gunfire  (opt in: `HOSTILE_PARTS=gunfire` or `shove,gunfire`; never part of `all`; the outdoor rifle save `full manualsave16` of the
         held smoke, both copies with `shot_sync`, `hostile_damage=full`, the server with `hostile_damage=full`) after the shove
         steps, while the race runs: both copies first go out of the start zone, s0 draws the rifle (the held smoke's pad) and fires a first burst; s1 is moved onto the
         measured line of fire 2.5 m ahead of the muzzle; s0 fires bursts at it. Read: s0 `SHOTAIM on:` and
         `SHOTAIM re-aimed at ID (the camera ray passes it at A m; the game's round met it at B m, C m apart): turned D deg onto the
         body` (or the verdict that left the round alone), its `SHOTS ...; aim re-aimed N not at a body ...` counters; s1's
         `on our Sam dropped N`, its blood (`bossprobe_read.py actors 1`: porter_blood) and stamina (ui_game.py) before and after.
         Checks: gunfire_fired, aim_on_s0, reaimed_at_s1, stamina_largest_fall_s1 in the report (soft: rounds that land have amount 0 in the message and the game's own effect is stamina, which recharges, so only a fall between two reads shows a hit; the first live run saw blood unchanged); the report's
         blood_lowered_s1 is soft (rounds that reach the gear he carries lower nothing). A re-aim line with `not along the camera`
         for every round means the camera's forward row is not the one the mod reads; no `SHOTAIM` line at all, or `no camera`,
         means the camera block was never read.
Every new check is a named check in the report with the lines it read in its step. When the run fails, `last_lines`
keeps the last 60 JOB/HOSTILE lines of each copy.
"""
import itertools
import json
import math
import os
import re
import sys
import time
import traceback
from feature_smoke import entry

# ---- game-free: the parts, what the mod's lines say, what the rules allow (tests/test_hostile_smoke.py) ----
PARTS = ('shove', 'battery', 'score', 'rules')
OPT_IN = ('gunfire',)                      # parts that `all` does not run (a different save and server rule)
GUN_BASELINE = ('full', '--only', 'manualsave16')   # the held smoke's outdoor rifle save
GUN_DRAW = ['key 1 1000', 'key 1 2000 mouse -3000 2400', 'key 1+LMB 300 mouse -3000 2400', 'key 1 300 mouse -3000 2400', 'wait 1500']
GUN_FIRST = ['key R 500', 'wait 1800', 'key RMB 1200 mouse 0 -280', 'key RMB+LMB 2400', 'key RMB 400', 'wait 500']
GUN_BURSTS = [['key R 500', 'wait 2500', 'key RMB 1200', 'key RMB+LMB 1500', 'key RMB 400', 'wait 500'] for _ in range(3)]   # no pitch: the camera ray stays where it was read
GUN_RAY_M = 8.0       # s1 stands this far along the camera ray: the aiming camera is ~4 m behind the muzzle (run 8: camera 4.1 m from the muzzle, so a body 4 m along the ray stood at the muzzle: a 129 degree turn), so he is ~4 m beyond the muzzle
GUN_HOLD_MS = 28000   # the first pad holds RMB (aim) this long: the camera is read, s1 placed and shown to s0, then it fires, camera unmoved
GUN_RESERVE_MS = 3200 # the pad's reload, its wait and the aim's settling before the hold is steady
GUN_OUT_M = 8.0      # s0 stands this far beyond the start zone's edge (the victim's gate drops hits inside it, and the aim is off there)
GUN_EAST_HEADING = 90   # `puppet.ride place` heading in degrees from +y (north) toward +x (east): the forward row is (sin h, cos h), as collide_smoke reads it
GUN_ZONE_MARGIN_M = 1.0   # s1's target must be this far outside the start zone's edge
GUN_BODY_UP_M = 1.0   # the body's root this far under the camera ray's point: the ray meets the middle of the axis (root + 0.1 m to + 1.75 m)
GUN_TARGET_M = 2.5
ACCOUNTS = ('hostsam', 'visitsam')
PVP = {'actions': ['shove', 'battery'], 'friendly_fire': False}
IMMUNE_S, SHOVE_EVERY_S = 10, 1.5          # hostile.h: ImmuneMs, ShoveEveryMs
DRAIN_SHARE, FLOOR_SHARE = .4, .2          # hostile.h: DrainShare, FloorShare
HOP_M = 8                                  # a goto this far is no teleport for a race (the phase 1 run's own moves)


def parts(env=None):
    """HOSTILE_PARTS: `all` (default: PARTS, not the OPT_IN ones) or names from PARTS and OPT_IN (commas or spaces); the
    shove always runs. ValueError names an unknown part."""
    words = (os.environ if env is None else env).get('HOSTILE_PARTS', 'all').replace(',', ' ').split()
    if not words or words == ['all']: return PARTS
    unknown = [w for w in words if w not in PARTS + OPT_IN]
    if unknown: raise ValueError(f"HOSTILE_PARTS: unknown part {', '.join(unknown)} (parts: {', '.join(PARTS + OPT_IN)}, or all)")
    return tuple(p for p in PARTS + OPT_IN if p == 'shove' or p in words)


def served(chosen):
    """The job is the server's (published, fetched with a job token) when a part needs the server."""
    return 'battery' in chosen or 'score' in chosen or 'gunfire' in chosen   # gunfire: the mod reads the server's hostile_damage only from its policy


def hits(chosen):
    """Hits s0 lands on s1 in this run: the shove, and the battery drain when that part runs."""
    return 2 if 'battery' in chosen else 1


def hops(start, end, step=HOP_M):
    """Metres east of the start for each goto from START to END, STEP at most each; END exactly last."""
    out = []; at = start
    while at + step < end: at += step; out.append(at)
    return out + [end]


def published(text):
    m = re.search(r'^JOB published ([0-9a-z]{12}) v(\d+) digest ([0-9a-f]{32})', text, re.M)
    return dict(id=m.group(1), version=int(m.group(2)), digest=m.group(3)) if m else None


def battery_sent(text, target):
    """`JOB hostile battery SERIAL at TARGET` (the attacker's): the serial or None."""
    m = re.search(r'^JOB hostile battery (\d+) at ' + re.escape(target) + r'\s*$', text, re.M)
    return int(m.group(1)) if m else None


def battery_landed(text, attacker):
    """`JOB hostile battery from ATTACKER landed: battery B -> A` (the victim's): [B, A] or None."""
    m = re.search(r'^JOB hostile battery from ' + re.escape(attacker) + r' landed: battery (-?\d+) -> (-?\d+)', text, re.M)
    return [int(m.group(1)), int(m.group(2))] if m else None


def refusal(text, action, attacker):
    """`JOB hostile ACTION from ATTACKER refused: WHY` (the victim's): WHY or None."""
    m = re.search(r'^JOB hostile ' + action + ' from ' + re.escape(attacker) + r' refused: ([^\n]*)', text, re.M)
    return m.group(1).strip() if m else None


def drain(before, maximum):
    """hostile::drained: the gauge after a hit, 40 % of the maximum lower and never under 20 % of it."""
    return max(FLOOR_SHARE * maximum, before - DRAIN_SHARE * maximum)


def battery_ok(line, before, after):
    """The battery drain judged. LINE: the victim's [B, A]; BEFORE, AFTER: ui_game.py's [value, maximum] around it (or
    None). With the game's maximum: the line's A is drain(B) within 1 (the line prints whole numbers) and the gauge
    read after is that within 3 % of the maximum (it recharges slowly). Without a reading: the line alone must drop."""
    if not line or line[1] >= line[0]: return False
    maximum = next((r[1] for r in (before, after) if r and r[1] and r[1] > 0), None)
    if maximum is None: return True
    if abs(line[1] - drain(line[0], maximum)) > 1: return False
    return after is None or after[0] is None or abs(after[0] - drain(line[0], maximum)) <= .03 * maximum


def not_lower(before, after, share=.01):
    """A gauge [value, maximum] read twice: not lower the second time (SHARE of the maximum allowed for the read)."""
    return bool(before and after) and None not in (before[0], before[1], after[0]) and after[0] >= before[0] - share * before[1]


def result(text):
    """`JOB result STATE N ms...`: dict(state, ms) or None (the last one)."""
    rows = re.findall(r'^JOB result (\w+) (\d+) ms', text, re.M)
    return dict(state=rows[-1][0], ms=int(rows[-1][1])) if rows else None


def score(text, prefix='JOB hostile score '):
    """The last `JOB hostile score {...}` (or `JOB board score {...}` with PREFIX) as a dict, or None."""
    rows = re.findall('^' + re.escape(prefix) + r'(\{[^\n]*\})\s*$', text, re.M)
    try: return json.loads(rows[-1]) if rows else None
    except ValueError: return None


def score_ok(s, landed, taken):
    return isinstance(s, dict) and s.get('hits_landed') == landed and s.get('hits_taken') == taken


def has_ms(s):
    return isinstance(s, dict) and isinstance(s.get('ms'), int) and not isinstance(s.get('ms'), bool) and s['ms'] > 0


def caption_tail(landed, taken):
    """How the result caption's third line ends (jobrunner.cpp; no boss in this race: unknown)."""
    return f'| hits {landed} landed / {taken} taken | boss unknown'


def caption_ok(telops, landed, taken):
    """ui_game.py telop rows: some caption line ends with the result's hits."""
    tail = caption_tail(landed, taken)
    texts = [str(x) for t in telops if isinstance(t, dict) for x in [t.get('text', ''), *(t.get('lines') or [])]]
    return any(line.rstrip().endswith(tail) for text in texts for line in text.split('\n'))


def board_ok(rows, landed):
    """The server's board rows for the two copies: each carries `score` with the row's own `ms`, and the two scores are
    the attacker's (LANDED / 0) and the victim's (0 / LANDED). Returns dict(carry, ms, scores)."""
    rows = [r for r in rows if isinstance(r, dict)] if isinstance(rows, list) else []
    scored = [r for r in rows if isinstance(r.get('score'), dict)]
    return dict(carry=len(rows) == 2 and len(scored) == 2,
                ms=bool(scored) and len(scored) == len(rows) and all(has_ms(r['score']) and r['score']['ms'] == r.get('ms') for r in scored),
                scores=sorted((r['score'].get('hits_landed'), r['score'].get('hits_taken')) for r in scored) == [(0, landed), (landed, 0)])


def last_lines(text, count=60):
    """The last COUNT JOB/HOSTILE lines of a mod log (kept when the run fails)."""
    return [l for l in text.splitlines() if l.startswith(('JOB', 'HOSTILE'))][-count:]


def line_of_fire(cap, metres=GUN_TARGET_M):
    """The place METRES in front of a captured shot's muzzle, level with it, as game-axes numbers (held_smoke.in_line_of_fire)."""
    x, y, z = cap['origin']; dx, dy, _ = cap['dir']; flat = math.hypot(dx, dy)
    if flat < .5: raise ValueError('the shot does not go along the ground')
    return [round(v, 2) for v in (x + dx / flat * metres, y + dy / flat * metres, z)]


AIMCAM = re.compile(r'^SHOTAIM camera at (-?[\d.]+) (-?[\d.]+) (-?[\d.]+) fwd (-?[\d.]+) (-?[\d.]+) (-?[\d.]+) frame (\d+)', re.M)
NOT_AT_BODY = re.compile(r'^SHOTAIM not at a body: the nearest is (\d+), its axis (-?[\d.]+) m from the camera ray \(the ray\'s nearest point to it is (-?[\d.]+) m along', re.M)


def gun_aim_pad(hold_ms=GUN_HOLD_MS):
    """The first burst's pad: reload, wait, hold RMB (aim) for HOLD_MS with no mouse movement, then fire with RMB still held. The camera
    read and the placement of s1 happen during the hold (the pad runs on its own timer); the second step list item is the fire."""
    return ['key R 500', 'wait 2500', f'key RMB {int(hold_ms)}', 'key RMB+LMB 1500', 'key RMB 400', 'wait 500']


def aim_pad_ok(hold_ms, reads_ms, place_ms, settle_ms):
    """Whether the hold outlasts the work done during it: the camera read at READS_MS into it, then placing s1 (PLACE_MS at most) and the
    wait for his place to reach s0 (SETTLE_MS), all inside HOLD_MS."""
    return reads_ms + place_ms + settle_ms <= hold_ms


def out_of_zone(start, radius, east_m=GUN_OUT_M):
    """Where a player goes to be clear of the start zone: east of its centre by the radius and EAST_M (game axes, z up)."""
    return [round(start[0] + radius + east_m, 2), start[1], start[2]]


def in_zone(at, start, radius):
    """Whether a place (game axes) is inside the zone the mod calls safe (flat distance, as jobrunner's safeZone)."""
    return math.hypot(at[0] - start[0], at[1] - start[1]) <= radius


def stamina_hit(samples, min_drop=4.0):
    """Stamina [value, maximum] samples read in time order during and after a burst: the stamina recharges by itself, so any fall between
    two samples (by MIN_DROP or more) is a hit. Returns the largest fall, or 0.0 when it never fell."""
    values = [s[0] for s in samples if isinstance(s, (list, tuple)) and len(s) > 1 and isinstance(s[0], (int, float)) and not isinstance(s[0], bool)]
    falls = [a - b for a, b in zip(values, values[1:]) if a - b >= min_drop]
    return max(falls) if falls else 0.0


def facing(heading_deg):
    """The forward direction (x east, y north) of a `puppet.ride place` heading: row 1 of btprobe::basisOf, (sin h, cos h)."""
    a = math.radians(heading_deg)
    return [round(math.sin(a), 6), round(math.cos(a), 6)]


def target_clear(at, start, radius, margin=GUN_ZONE_MARGIN_M):
    """Whether s1's target is outside the start zone by MARGIN, and the sentence that says why not when it is not."""
    d = math.hypot(at[0] - start[0], at[1] - start[1])
    if d > radius + margin: return True, ''
    return False, (f'the camera-ray target is {d:.1f} m from the start centre, inside the start zone (radius {radius} m, margin {margin} m): '
                   's0 aims back toward the zone, where the aim is off and hits on s1 are refused')


STATE_LINE = re.compile(r'^HOSTILE state: level (\w+), opted in (yes|no), hostile run (yes|no), running (yes|no), in world (yes|no), '
                        r'down (yes|no), safe zone (yes|no); aim (on|off)(?:: ([^\n]*))?', re.M)


def hostile_state(text):
    """The last `HOSTILE state: ...` line of a mod log as dict(level, opted, run, running, in_world, down, safe_zone, aim, why), or None."""
    rows = STATE_LINE.findall(text or '')
    if not rows: return None
    r = rows[-1]
    return dict(level=r[0], opted=r[1] == 'yes', run=r[2] == 'yes', running=r[3] == 'yes', in_world=r[4] == 'yes', down=r[5] == 'yes',
                safe_zone=r[6] == 'yes', aim=r[7], why=r[8])


def aimcam(text):
    """The last `SHOTAIM camera at X Y Z fwd A B C frame N` line (the mod logs one a second while the aim has a camera) as dict(at, fwd, frame), or None."""
    rows = AIMCAM.findall(text or '')
    return dict(at=[float(v) for v in rows[-1][:3]], fwd=[float(v) for v in rows[-1][3:6]], frame=int(rows[-1][6])) if rows else None


def on_camera_ray(cam, metres=GUN_RAY_M, up=GUN_BODY_UP_M):
    """Where a body's root goes so the camera ray passes the middle of its axis METRES along: the ray's point, UP lower (game axes, z up)."""
    return [round(cam['at'][0] + cam['fwd'][0] * metres, 2), round(cam['at'][1] + cam['fwd'][1] * metres, 2),
            round(cam['at'][2] + cam['fwd'][2] * metres - up, 2)]


def near_misses(text):
    """The `SHOTAIM not at a body: the nearest is ID, its axis M m from the camera ray ...` lines as dicts (target, miss, along)."""
    return [dict(target=int(a), miss=float(b), along=float(c)) for a, b, c in NOT_AT_BODY.findall(text or '')]


AIM_LINE = re.compile(r"^SHOTAIM (re-aimed|not at a body|the game aimed nearer|not along the camera|too big a change) at (\d+) "
                      r"\(the camera ray passes it at (-?[\d.]+) m; the game's round met it at (-?[\d.]+) m, (-?[\d.]+) m apart\)"
                      r"(?:: turned (-?[\d.]+) deg onto the body)?"
                      r"(?:: the turn would be (-?[\d.]+) deg, the limit (-?[\d.]+) deg \(hostile_aim_degrees\)|: the muzzle is at the body)?(?:; it hits \d+ as it is)?\s*$", re.M)
AIM_COUNTS = re.compile(r'^SHOTS sent .*; aim re-aimed (\d+) not at a body (\d+) nearer (\d+) not along camera (\d+) too big (\d+) '
                        r'stale (\d+) no camera (\d+)', re.M)
SAM_DROPPED = re.compile(r'^SHOTS sent .*, on our Sam dropped (\d+)', re.M)


def aim_lines(text):
    """The `SHOTAIM <verdict> at ID (...)` lines of a mod log as dicts (verdict, target, along, meet, gap, degrees)."""
    return [dict(verdict=m.group(1), target=int(m.group(2)), along=float(m.group(3)), meet=float(m.group(4)), gap=float(m.group(5)),
                 degrees=float(m.group(6)) if m.group(6) else None,
                 would_turn=float(m.group(7)) if m.group(7) else None, limit=float(m.group(8)) if m.group(8) else None) for m in AIM_LINE.finditer(text or '')]


def aim_state(text):
    """The last `SHOTAIM on|off` line: 'on', 'on, no camera', 'off' or None (never logged)."""
    rows = re.findall(r'^SHOTAIM (on: |on, but no camera read yet|off)', text or '', re.M)
    return None if not rows else {'on: ': 'on', 'off': 'off'}.get(rows[-1], 'on, no camera')


def aim_counts(text):
    """The last `SHOTS ...; aim re-aimed N not at a body ...` counters as a dict, or None."""
    rows = AIM_COUNTS.findall(text or '')
    return dict(zip(('re_aimed', 'not_at_body', 'nearer', 'not_along_camera', 'too_big', 'stale', 'no_camera'), map(int, rows[-1]))) if rows else None


def reaimed(text):
    """The re-aim lines of a log: those that turned a round onto a body (fixed) and those that left it alone (left)."""
    rows = aim_lines(text)
    return dict(fixed=[r for r in rows if r['verdict'] == 're-aimed'], left=[r for r in rows if r['verdict'] != 're-aimed'])


ROUND_BLOOD_LINE = re.compile(r'HOSTILE round blood: [^\n]*')


def round_blood_env(text):
    """HOSTILE_ROUND_BLOOD as the rule's value: '' or 0 is off (None); 1..1000; anything else stops the run."""
    text = (text or '').strip()
    if not text or text == '0': return None
    if not text.isdigit() or not 1 <= int(text) <= 1000: raise SystemExit(f'HOSTILE_ROUND_BLOOD must be 0..1000, not {text!r}')
    return int(text)


ROUND_BLOOD_STEP = re.compile(r'HOSTILE round blood: ([0-9.]+) -> ([0-9.]+)')


def round_blood_held(lines, after):
    """True when the mod's round blood lines lowered blood and the final read still shows where the last one ended (within 1)."""
    steps = [tuple(map(float, m.groups())) for m in (ROUND_BLOOD_STEP.search(x) for x in lines or ()) if m]
    if not steps or after is None: return False
    return steps[0][0] > steps[-1][1] and abs(after - steps[-1][1]) <= 1.0


def blood_of(read):
    """The porter's blood value from a `bossprobe_read.py actors` read, or None."""
    v = ((read or {}).get('porter_blood') or {}).get('value')
    return float(v) if isinstance(v, (int, float)) and not isinstance(v, bool) else None


def blood_lowered(before, after):
    """Blood read twice (numbers or None): True when it fell by more than a read's noise, None when one is missing."""
    return None if before is None or after is None else after < before - .01


def plan_extra():
    try: chosen = parts()
    except ValueError as e: return dict(parts_error=str(e))
    return dict(parts=list(chosen), job='the server\'s (published by s0, fetched by both with a job token)' if served(chosen) else 'a file in both copies',
                pvp=PVP if served(chosen) else None, hits_expected=hits(chosen))


entry('hostile', __doc__, __file__, extra=plan_extra)
from group_live import Live
from group_play_smoke import GroupRun, until
from shots_align import shotcaps

try: PART = parts()
except ValueError as e: sys.exit(str(e))
SERVED, HITS = served(PART), hits(PART)
GUNFIRE = 'gunfire' in PART
# HOSTILE_ROUND_BLOOD=N (gunfire only): the server's hostile_round_blood rule, the blood a landed amount-less round costs; then blood
# lowering on s1 and the mod's `HOSTILE round blood` line are hard checks.
ROUND_BLOOD = round_blood_env(os.environ.get('HOSTILE_ROUND_BLOOD', ''))

g = GroupRun('hostile', sys.argv[1], 47997)
runtime, mods, originals = g.runtime, g.mods, g.originals
check, ds, report = g.check, g.ds, g.report
report['steps'] = []; report['soft_failed'] = []
NAMES = ('Host Sam', 'Visiting Sam')
count = [0]


def http(method, path, body=None, token=''):
    """The smoke's server on Windows loopback (group_live's call), the job token in its header."""
    return Live.http(g, method, path, body, token, 'X-Coop-Job-Token')


def configure(c, slot):
    c.update(jobs=True, job_actions='message', hostile=True)
    if GUNFIRE: c.update(shot_sync=True, hostile_damage='full')
    for key in ('job', 'job_mode', 'job_token', 'strandbox', 'strandbox_key', 'hostile_key', 'test_mode', 'debug_menu'):
        c.pop(key, None)
    if SERVED:   # called by setup once the server listens: a job token (may publish) for this copy's account
        token = http('POST', '/coop/job-token', {'player': ACCOUNTS[slot], 'publish': True}).get('token', '')
        report.setdefault('job_tokens', []).append(bool(token))
        if not token: raise AssertionError(f'no job token for {ACCOUNTS[slot]}')
        c.update(online_server=f'http://127.0.0.1:{g.port}/{g.key}/k/{ACCOUNTS[slot]}/auth/ds', job_token=token)


def presence(game):
    """A place in the game's axes (x, y on the ground, z up) as the job's presence axes (x, y up, z), quarter metres."""
    q = lambda v: round(v * 4) / 4
    return [q(game[0]), q(game[2]), q(game[1])]


def race(start):
    """The hostile race: start at START (game axes), Ridge 40 m east, the finish 80 m east; no restrictions of its own
    (a race adds no_fast_travel; the 8 m gotos below are no teleport for it)."""
    east = lambda m: presence([start[0] + m, start[1], start[2]])
    return {'format': 1, 'name': 'Kit hostile', 'modes': ['race', 'hostile'], 'team': {'min': 1, 'max': 8},
            'start': {'at': presence(start), 'radius': 4, 'countdown': True},
            'checkpoints': [{'id': 'c1', 'at': east(40), 'radius': 6, 'name': 'Ridge'}],
            'stages': [{'id': 's1', 'objectives': [{'reach': ['c1']}]}],
            'finish': {'at': east(80), 'radius': 6}, 'restrictions': []}


def job(slot):
    try: return g.status(slot).get('job') or {}
    except Exception as e: return {'error': str(e)[-200:]}


def gauges(slot):
    try: return runtime.reader(slot, 'ui_game.py')
    except Exception as e: return {'error': str(e)[-200:]}


def telop(slot):
    try: return runtime.reader(slot, 'ui_game.py', 'telop')
    except Exception as e: return {'error': str(e)[-200:]}


def lines(slot, mark):
    return [l for l in g.log(slot)[mark:].splitlines() if l.startswith('JOB')][-20:]


def write_job(slot, name, doc):
    folder = g.mods[slot].parent / 'jobs'; folder.mkdir(exist_ok=True)
    tmp = folder / (name + '.tmp'); tmp.write_text(json.dumps(doc)); tmp.replace(folder / (name + '.dsjob.json'))


def step(name, **record):
    """A soft step: recorded with a picture of each copy; its ok_ fields that are false go to soft_failed."""
    count[0] += 1; record['step'] = name
    for slot in (0, 1):
        try: record[f'picture_s{slot}'] = ds(slot, 'shot', f'{count[0]:02d}-{name}-s{slot}')[-160:]
        except Exception as e: record[f'picture_s{slot}'] = 'no picture: ' + str(e)[-120:]
    failed = [k for k, v in record.items() if k.startswith('ok_') and not v]
    record['ok'] = not failed
    report['steps'].append(record); report['soft_failed'] += [f'{name}.{k}' for k in failed]
    return record


def command(slot, *words, wait=6, text=None):
    mark = len(g.log(slot)); ds(slot, 'cmd', 'puppet.job', *words)
    if text: until(lambda: text in g.log(slot)[mark:], wait, .3)
    else: time.sleep(wait)
    return mark


try:
    g.setup(configure, policy_sets=('hostile=on', *(('hostile_damage=full',) if GUNFIRE else ()),
                                         *((f'hostile_round_blood={ROUND_BLOOD}',) if GUNFIRE and ROUND_BLOOD else ())),
            baseline=GUN_BASELINE if GUNFIRE else ('ep3-28h',))
    g.require('jobs_on', until(lambda: all('JOBS on' in g.log(s) for s in (0, 1)), 60, 2))
    g.together()
    a, b = g.place(0), g.place(1)
    step('together', s0=a, s1=b, gap_m=round(math.dist(a, b), 2) if a and b else None, ok_places=bool(a and b))
    start = [(a[0] + b[0]) / 2, (a[1] + b[1]) / 2, (a[2] + b[2]) / 2] if a and b else [1146.5, 295, 165]
    doc = race(start); report['parts'] = list(PART)
    if SERVED: doc['pvp'] = PVP
    report['job'] = doc
    pub = None
    if SERVED:
        # The server's job: s0 publishes its file, both fetch it by id with their job tokens.
        policy = until(lambda: all('JOBS server policy' in g.log(s) for s in (0, 1)), 40, 2)
        check('server_policy_read_both', bool(policy))
        write_job(0, 'hostile', doc)
        mark = command(0, 'publish', 'hostile', wait=12, text='JOB published')
        pub = published(g.log(0)[mark:]); report['published'] = pub
        try: stored = http('GET', '/coop/job?id=' + pub['id']) if pub else {}
        except Exception as e: stored = {'error': str(e)[-300:]}
        rules = (stored.get('job') or {}).get('pvp')
        step('publish', lines=lines(0, mark), published=pub, server_pvp=rules, server_digest=stored.get('digest'), error=stored.get('error'),
             ok_published=bool(pub), ok_rules=rules == PVP)
        check('job_published_with_pvp_rules', bool(pub) and rules == PVP and stored.get('digest') == pub['digest'])
        marks = [command(s, 'fetch', pub['id'] if pub else 'none', 'hostile', wait=10, text='JOB state') for s in (0, 1)]
        check('both_fetched_by_token', bool(pub) and all(f"JOB fetched {pub['id']} digest {pub['digest']}" in g.log(s)[marks[s]:] for s in (0, 1)))
    else:
        for slot in (0, 1): write_job(slot, 'hostile', doc)
        marks = [command(s, 'load', 'hostile', 'hostile', wait=8, text='JOB state') for s in (0, 1)]
    ready = until(lambda: all(job(s).get('state') == 'ready' for s in (0, 1)), 20, 1)
    jobs = [job(s) for s in (0, 1)]
    step('load', jobs=jobs, lines=[lines(s, marks[s]) for s in (0, 1)],
         ok_loaded=all('hostile race' in ' '.join(lines(s, marks[s])) for s in (0, 1)), ok_ready=bool(ready))
    check('both_loaded_hostile', all(j.get('mode') == 'hostile' for j in jobs))
    time.sleep(3)   # JobJoin every 2 s: s0 counts s1 at the start
    marks = [len(g.log(s)) for s in (0, 1)]
    ds(0, 'cmd', 'puppet.job', 'go')
    running = until(lambda: all(job(s).get('state') == 'running' for s in (0, 1)), 20, .5)
    jobs = [job(s) for s in (0, 1)]
    together = bool(running) and jobs[0].get('team') == jobs[1].get('team') != 0
    step('go', jobs=jobs, lines=[lines(s, marks[s]) for s in (0, 1)], ok_running=bool(running), ok_one_convoy=together)
    check('running_together', together and all(j.get('mode') == 'hostile' for j in jobs))
    for slot, metres in ((0, 8), (1, 10)):
        check(f'apart_goto_s{slot}', g.goto(slot, start[0] + metres, start[1], start[2]))
    time.sleep(4)
    a, b = g.place(0), g.place(1)
    gap = round(math.dist(a, b), 2) if a and b else None
    shown = [g.status(s)['others']['shown'] for s in (0, 1)]
    jobs = [job(s) for s in (0, 1)]
    step('apart', s0=a, s1=b, gap_m=gap, shown=shown, jobs=jobs, telop=[telop(s) for s in (0, 1)],
         ok_within_3m=gap is not None and gap < 3, ok_shown=all(n >= 1 for n in shown),
         ok_still_running=all(j.get('state') == 'running' for j in jobs),
         ok_field=all(j.get('field') == 2 and j.get('place') in (1, 2) for j in jobs))
    before = gauges(1); report['stamina_before'] = before.get('stamina')
    marks = [len(g.log(s)) for s in (0, 1)]
    ds(0, 'cmd', 'puppet.job', 'shove')
    landed = until(lambda: 'JOB hostile shove from Host Sam landed' in g.log(1)[marks[1]:], 10, .2)
    shoved_at = time.monotonic()   # seen in the log by now: the 10 s immunity began before this
    after = gauges(1); report['stamina_after'] = after.get('stamina')
    told = until(lambda: 'Your shove landed on Visiting Sam' in g.log(0)[marks[0]:], 10, .3)
    jobs = [job(s) for s in (0, 1)]
    st0, st1 = (before.get('stamina') or [None, None]), (after.get('stamina') or [None, None])
    drained = None not in (st0[0], st0[1], st1[0]) and st0[1] > 0 and st0[0] - st1[0] >= .3 * st0[1] and st1[0] >= .2 * st0[1] - .5
    step('shove', lines=[lines(s, marks[s]) for s in (0, 1)], stamina_before=st0, stamina_after=st1, jobs=jobs,
         ok_landed=bool(landed), ok_told=bool(told), ok_drained=drained,
         ok_counts=jobs[1].get('hostile', {}).get('hits_landed') == 1 and jobs[0].get('hostile', {}).get('landed_out') == 1)
    check('shove_landed_on_s1', bool(landed) and jobs[1].get('hostile', {}).get('hits_landed') == 1)
    check('stamina_drained_to_floor_at_most', drained)
    check('shover_told', bool(told))
    time.sleep(3)
    marks = [len(g.log(s)) for s in (0, 1)]
    ds(0, 'cmd', 'puppet.job', 'shove')
    refused = until(lambda: re.search(r'JOB hostile shove from Host Sam refused: ', g.log(1)[marks[1]:]), 10, .3)
    jobs = [job(s) for s in (0, 1)]; h = jobs[1].get('hostile', {})
    step('once', lines=[lines(s, marks[s]) for s in (0, 1)], jobs=jobs, stamina=gauges(1).get('stamina'),
         ok_refused=bool(refused), ok_still_one=h.get('hits_landed') == 1)
    check('second_shove_refused', bool(refused) and h.get('hits_landed') == 1 and h.get('hits_refused', 0) >= 1)
    if 'battery' in PART:
        # The shove's immunity waited out, then the battery drain: s1's battery, not its stamina.
        time.sleep(max(0, shoved_at + IMMUNE_S + 1.5 - time.monotonic()))
        before = gauges(1); report['battery_before'] = before.get('battery')
        marks = [len(g.log(s)) for s in (0, 1)]
        ds(0, 'cmd', 'puppet.job', 'battery')
        hit = until(lambda: battery_landed(g.log(1)[marks[1]:], NAMES[0]), 12, .2)
        drained_at = time.monotonic()
        after = gauges(1); report['battery_after'] = after.get('battery')
        asked = until(lambda: 'JOB hostile battery asked' in g.log(0)[marks[0]:], 6, .2)
        serial = until(lambda: battery_sent(g.log(0)[marks[0]:], NAMES[1]), 6, .2)
        # A second drain 2 s later, inside the immunity the first began (before any picture: they take seconds).
        time.sleep(max(0, drained_at + SHOVE_EVERY_S + .5 - time.monotonic()))
        mark2 = [len(g.log(s)) for s in (0, 1)]
        ds(0, 'cmd', 'puppet.job', 'battery')
        why = until(lambda: refusal(g.log(1)[mark2[1]:], 'battery', NAMES[0]), 8, .2)
        again = gauges(1); report['battery_after_refused'] = again.get('battery')
        told = until(lambda: 'Your battery drain landed on Visiting Sam' in g.log(0)[marks[0]:], 6, .3)
        jobs = [job(s) for s in (0, 1)]; h = jobs[1].get('hostile', {})
        text0 = g.log(0)[marks[0]:]
        in_order = bool(asked) and serial and text0.index('JOB hostile battery asked') < text0.index(f'JOB hostile battery {serial} at ')
        dropped = battery_ok(hit, before.get('battery'), after.get('battery'))
        step('battery', lines=[lines(s, marks[s]) for s in (0, 1)], serial=serial, line=hit, battery_before=before.get('battery'),
             battery_after=after.get('battery'), stamina_before=before.get('stamina'), stamina_after=after.get('stamina'),
             gauge_source='ui_game.py' if before.get('battery') or after.get('battery') else 'the log line only', jobs=jobs,
             ok_asked=bool(asked), ok_sent=bool(serial), ok_asked_then_sent=bool(in_order), ok_landed=bool(hit), ok_told=bool(told),
             ok_drop=dropped, ok_stamina=not_lower(before.get('stamina'), after.get('stamina')),
             ok_counts=h.get('hits_landed') == 2 and jobs[0].get('hostile', {}).get('landed_out') == 2)
        check('battery_asked', bool(asked))
        check('battery_sent_at_s1', bool(serial))
        check('battery_landed_on_s1', bool(hit) and h.get('hits_landed') == 2)
        check('battery_dropped_40pct_of_max_floor_20pct', dropped)
        check('stamina_unchanged_by_battery', not_lower(before.get('stamina'), after.get('stamina')))
        step('battery-immune', lines=[lines(s, mark2[s]) for s in (0, 1)], refused=why, battery=again.get('battery'), jobs=jobs,
             ok_refused=bool(why), ok_gauge=not_lower(after.get('battery'), again.get('battery')), ok_still_two=h.get('hits_landed') == 2)
        check('battery_in_immunity_refused', bool(why) and h.get('hits_landed') == 2)
        check('battery_unchanged_by_refused', not_lower(after.get('battery'), again.get('battery')))
    if 'score' in PART:
        # Both to the finish in hops (a race refuses teleports): the result, its score, the caption, the server's board.
        marks = [len(g.log(s)) for s in (0, 1)]
        walked = []
        for m0, m1 in itertools.zip_longest(hops(8, 80), hops(10, 80)):
            if m0 is not None: walked.append(g.goto(0, start[0] + m0, start[1], start[2]))
            if m1 is not None: walked.append(g.goto(1, start[0] + m1, start[1] + 2, start[2]))
            time.sleep(1)
        check('walked_to_finish', all(walked))
        until(lambda: all(result(g.log(s)[marks[s]:]) and score(g.log(s)[marks[s]:]) for s in (0, 1)), 60, 1)
        until(lambda: all('JOB verdict' in g.log(s)[marks[s]:] for s in (0, 1)), 30, 1)
        time.sleep(2)   # the caption changes at most once a second
        texts = [g.log(s)[marks[s]:] for s in (0, 1)]
        results, scores = [result(t) for t in texts], [score(t) for t in texts]
        telops = [telop(s) for s in (0, 1)]; jobs = [job(s) for s in (0, 1)]
        said = f'Hostile result: {HITS} hits landed, 0 taken.' in texts[0]
        caption = isinstance(telops[0], list) and caption_ok(telops[0], HITS, 0)
        report['results'] = results; report['scores'] = scores
        step('result', lines=[lines(s, marks[s]) for s in (0, 1)], results=results, scores=scores, telop=telops, jobs=jobs,
             status_scores=[j.get('score') for j in jobs], caption_expected=caption_tail(HITS, 0),
             ok_finished=all(r and r['state'] == 'finished' for r in results), ok_scores=all(scores), ok_said=said,
             ok_caption=caption, ok_verdict=all('JOB verdict' in t for t in texts),
             ok_status=score_ok(jobs[0].get('score'), HITS, 0) and score_ok(jobs[1].get('score'), 0, HITS))
        check('both_finished', all(r and r['state'] == 'finished' for r in results))
        check('score_logged_both', all(scores))
        check('score_attacker_landed_all_taken_0', score_ok(scores[0], HITS, 0))
        check('score_victim_landed_0_taken_all', score_ok(scores[1], 0, HITS))
        check('score_ms_present_both', all(has_ms(x) for x in scores))
        check('attacker_told_result_hits', said)
        mark = command(0, 'board', wait=10, text='JOB board score')
        time.sleep(1)
        try: board = http('GET', f"/coop/job-board?id={pub['id']}&digest={pub['digest']}") if pub else {'error': 'not published'}
        except Exception as e: board = {'error': str(e)[-300:]}
        rows = board.get('board'); judged = board_ok(rows, HITS)
        mod_score = score(g.log(0)[mark:], 'JOB board score ')
        step('board', lines=[l for l in lines(0, mark) if 'board' in l], board=board, mod_board_score=mod_score,
             ok_rows=judged['carry'], ok_ms=judged['ms'], ok_scores=judged['scores'], ok_mod_line=bool(mod_score))
        check('board_rows_carry_score', judged['carry'] and judged['scores'])
        check('board_score_ms_is_row_ms', judged['ms'])
        check('mod_board_score_logged', has_ms(mod_score))
    if GUNFIRE:
        # Gunfire at the other body in the running race (shot-sync.md, "Shots at other players"): s0 fires, s1 stands on the line.
        def pad(slot, lines):
            mark = len(g.log(slot)); ds(slot, 'pad', *lines)
            m = until(lambda: re.search(r'PAD script (finished|FAILED|refused)[^\n]*', g.log(slot)[mark:]), 60)
            return m.group(0) if m else 'no PAD line in 60 s'
        def health(slot):
            try: return runtime.reader(slot, 'bossprobe_read.py', 'actors', '1')
            except Exception as e: return {'error': str(e)[-200:]}
        marks = [len(g.log(s)) for s in (0, 1)]
        # Both well out of the start zone first: inside it the aim is off and a hit on him is refused (the zone's radius is the job's).
        out = out_of_zone(start, doc['start']['radius']); out1 = [out[0], out[1] + 2, out[2]]
        moved_out = [g.goto(0, *out), g.goto(1, *out1)]
        # s0 faces east, away from the zone's centre (the zone is west of him): `place` at where he stands with that heading; the camera then
        # looks east too, so the camera-ray target for s1 lands farther out, not back inside.
        here0 = g.place(0)
        if here0: ds(0, 'cmd', 'puppet.ride', 'place', *(f'{v:.2f}' for v in here0), str(GUN_EAST_HEADING)); time.sleep(3)
        report['gunfire_faced_east'] = bool(here0)
        until(lambda: (hostile_state(g.log(0)) or {}).get('safe_zone') is False, 20, .5)   # the state line is written when it changes: the last one in the whole log says what holds now
        clear = hostile_state(g.log(0)); report['gunfire_out_of_zone'] = dict(moved=moved_out, state=clear)
        check('gunfire_out_of_start_zone', all(moved_out) and bool(clear) and clear['safe_zone'] is False)
        drawn = pad(0, GUN_DRAW)
        # The first burst is one pad that holds RMB (aim): the camera read WHILE AIMING (over the shoulder, not the idle one) places s1, then
        # the same pad fires with RMB still held, so the camera has not moved. The pad runs on its own timer while this code works.
        until(lambda: aim_state(g.log(0)) == 'on', 15, .5)   # likewise written on change: the last line in the whole log
        pad_mark = len(g.log(0)); ds(0, 'pad', *gun_aim_pad())
        time.sleep(GUN_RESERVE_MS / 1000)
        held_at = time.monotonic(); cam = None
        cmark = len(g.log(0))   # the mod logs the camera itself once a second while the aim has one (no command: puppet.map needs player_map)
        cam = until(lambda: aimcam(g.log(0)[cmark:]), 12, .3)
        report['gunfire_camera'] = cam
        moved = False
        if cam:
            at = on_camera_ray(cam); clear_target, why = target_clear(at, start, doc['start']['radius'])
            report['gunfire_target_in_zone'] = not clear_target; report['gunfire_target_in_zone_why'] = why
            g.require('gunfire_target_outside_start_zone', clear_target)   # a hard stop with the sentence above in the report, not a silent drop
            report['gunfire_target_at'] = at; report['gunfire_target_from'] = 'the camera ray while aiming'
            moved = g.goto(1, *at); time.sleep(6)   # his place reaches s0, and he stands
        report['gunfire_hold_left_s'] = round(GUN_HOLD_MS / 1000 - (time.monotonic() - held_at), 1)
        series = []   # s1's stamina read through the burst and after it: it recharges, so a fall between two reads is a hit (rounds cost stamina, not blood)
        def pad_done():
            series.append(gauges(1).get('stamina'))
            return re.search(r'PAD script (finished|FAILED|refused)[^\n]*', g.log(0)[pad_mark:])
        m = until(pad_done, 60, .2)
        first = m.group(0) if m else 'no PAD line in 60 s'
        caps = shotcaps(g.log(0)[marks[0]:])
        aimed = bool(caps)
        state = aim_state(g.log(0))
        blood0, stamina0 = health(1), gauges(1).get('stamina')
        lowered, bursts = None, []
        for burst in GUN_BURSTS:
            bmark = len(g.log(0)); ds(0, 'pad', *burst)
            def burst_done():
                series.append(gauges(1).get('stamina'))
                return re.search(r'PAD script (finished|FAILED|refused)[^\n]*', g.log(0)[bmark:])
            mm = until(burst_done, 60, .2); bursts.append(mm.group(0) if mm else 'no PAD line in 60 s'); time.sleep(2)
            lowered = blood_lowered(blood_of(blood0), blood_of(health(1)))
            if lowered: break
        blood1, stamina1 = health(1), gauges(1).get('stamina')
        shots0, shots1 = g.log(0)[marks[0]:], g.log(1)[marks[1]:]
        seen = reaimed(shots0)
        step('gunfire', drawn=drawn, first_burst=first, bursts=bursts, state=state, aim_lines=(seen['fixed'] + seen['left'])[-12:],
             aim_counts=aim_counts(shots0), near_misses=near_misses(shots0)[-12:], victim_dropped=SAM_DROPPED.findall(shots1)[-1:] or None, blood_before=blood_of(blood0),
             blood_after=blood_of(blood1), stamina_before=stamina0, stamina_after=stamina1,
             ok_fired=aimed, ok_moved=moved, ok_aim_on=state == 'on', ok_reaimed=bool(seen['fixed']), ok_stamina=not_lower(stamina0, stamina1), stamina_series=series, stamina_largest_fall=stamina_hit(series), ok_stamina_fell=stamina_hit(series) > 0)
        check('gunfire_fired', aimed)
        check('aim_on_s0', state == 'on')
        check('reaimed_at_s1', bool(seen['fixed']))
        report['stamina_largest_fall_s1'] = stamina_hit(series)   # soft: a fall between two reads is a round that landed (run 8: 7 landed with amount 0; the game's own effect, not blood)
        report['blood_lowered_s1'] = lowered   # soft unless HOSTILE_ROUND_BLOOD: rounds that reach the gear he carries lower nothing
        if ROUND_BLOOD:
            lines_rb = ROUND_BLOOD_LINE.findall(g.log(1)[marks[1]:])
            report['round_blood_lines_s1'] = lines_rb[:6]
            check('round_blood_line_s1', bool(lines_rb))
            # the first burst can land before the smoke's first blood read (live 2026-12-13: read 850 after 1000 -> 850), so the
            # mod's own chain is judged against the final read: it began higher and the game still holds where it ended
            held = round_blood_held(lines_rb, blood_of(blood1))
            report['round_blood_held_s1'] = held
            check('round_blood_lowered_s1', bool(lowered) or held)
    for slot in (0, 1):
        command(slot, 'abandon', wait=2); command(slot, 'unload', wait=2)
    step('end', jobs=[job(s) for s in (0, 1)], ok_unloaded=all(job(s).get('on') is False for s in (0, 1)))
    if 'rules' in PART:
        # A job without rules of its own (`pvp` null) allows the shove only: the battery drain is not sent. Soft.
        write_job(0, 'norules', dict(race(start), name='Kit hostile no rules', pvp=None))
        mark = command(0, 'load', 'norules', 'hostile', wait=8, text='JOB state')
        loaded = job(0)
        ds(0, 'cmd', 'puppet.job', 'battery')
        not_sent = until(lambda: 'JOB hostile battery not sent: action disabled by this job' in g.log(0)[mark:], 8, .3)
        step('rules', lines=lines(0, mark), job=loaded, ok_loaded=loaded.get('mode') == 'hostile', ok_not_sent=bool(not_sent))
        command(0, 'unload', wait=2)
    check('alive', all(ds(s, 'alive') == 'True' for s in (0, 1)))
except BaseException:
    g.ok = False; report['error'] = traceback.format_exc()[-1200:]
finally:
    if not g.ok:
        try: report['last_lines'] = [last_lines(g.log(s)) for s in (0, 1)]
        except Exception as e: report['last_lines'] = 'not read: ' + str(e)[-200:]
    runtime.cleanup(mods, originals, check)
    sys.exit(g.finish())
