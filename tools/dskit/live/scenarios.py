"""The scenarios. Each is run(ctx): drive the copies, record checks; detectors run inside ctx.sleep/ctx.until."""
import json
import math
import os
import re
import subprocess
from pathlib import Path

RESINS = 125983117   # crate resource the old smoke test used
BAD_DOUBLE_EVENTS = ('yielded', 'failed', 'acquire_unconfirmed', 'release_unconfirmed', 'walk_unavailable')
POSE = 'POSE available'


class Scenario:
    def __init__(self, name, fn, required, slots, allowed_slots, uses_watch=False, needs_partner=False):
        self.name, self.run, self.required, self.slots = name, fn, tuple(required), slots
        self.allowed_slots, self.uses_watch, self.needs_partner = allowed_slots, uses_watch, needs_partner


class Partner:
    """The coop-partner stand-in (a Windows exe) playing the other porter. Stops through its stop file."""
    def __init__(self, ctx, extra):
        self.ctx = ctx; env = ctx.env
        exe = ctx.args.partner or os.environ.get('PARTNER_EXE')
        if not exe or not Path(exe).is_file(): raise FileNotFoundError('partner exe: pass --partner or set PARTNER_EXE')
        self.exe, self.extra = exe, extra
        self.stopfile, self.logfile, self.proc = env.evidence / 'partner.stop', env.evidence / 'partner.log', None

    def start(self, session):
        h = self.ctx.host
        self.stopfile.unlink(missing_ok=True)
        cmd = [self.exe, '--slot', '1', '--peer-slot', '0', '--role', 'client', '--session', str(session),
               '--seconds', '900', '--stop', h.win_path(self.stopfile), *self.extra]
        self.proc = subprocess.Popen(cmd, stdout=self.logfile.open('w'), stderr=subprocess.STDOUT, cwd='/mnt/c')
        self.ctx.cleanups.append(self.stop)

    def log(self): return self.logfile.read_text(errors='replace') if self.logfile.exists() else ''

    def stop(self):
        if not self.proc: return
        self.stopfile.write_text('stop\n'); self.ctx.host.sleep(2)
        if self.proc.poll() is None: self.proc.terminate()   # our own child process
        self.proc = None


def enter_world(ctx, slots, secs=240):
    ok = True
    for s in slots:
        c = ctx.launch(s) if s not in ctx.copies else ctx.copies[s]
    t0 = ctx.host.now()
    for s in slots:
        got = ctx.until(lambda s=s: POSE in ctx.copies[s].log(), max(1, secs - (ctx.host.now() - t0)))
        ok = ctx.v.check(f'in_world_s{s}', bool(got)) and ok
    ctx.timed('in_world_s')
    if not ok: raise Skip()
    return [ctx.copies[s] for s in slots]


class Skip(Exception):
    """Nothing more can be checked (e.g. never reached the world); the failed check is already recorded."""


def guarded(fn):
    def run(ctx):
        try: fn(ctx)
        except Skip: pass
    return run


def read_double(copy, address_text):
    """The double's body position from the game's memory (entity+c8), x y z in game axes."""
    out = copy.memread(int(address_text, 16) + 0xc8, 0x18)
    return [float(x) for x in re.findall(r'd=([-\d.e+]+)', out)][:3], out


def events(log): return re.findall(r'DOUBLE \{"event":"([a-z_]+)"', log)


# --- idle ---------------------------------------------------------------------------------------------------------
def idle(ctx):
    enter_world(ctx, ctx.args.slots)
    ctx.watch(ctx.args.watch_s if ctx.args.watch_s is not None else 30)
    for s, c in ctx.copies.items(): ctx.v.check(f'alive_after_watch_s{s}', c.alive())


# --- solo_smoke: one copy + the partner stand-in, no input --------------------------------------------------------
def solo_smoke(ctx):
    a, v = ctx.args, ctx.v
    c, = enter_world(ctx, [0])
    mode = a.mode
    c.double(mode)
    partner = Partner(ctx, ['--follow', '--take-after', '4', '--drop', '20', str(RESINS), '--take-own-after', '8',
                            '--build', '75', '25', '--unbuild-after', '15'])
    partner.start(c.mod_session())
    acq = ctx.until(lambda: re.search(r'DOUBLE \{"event":"acquired","double":"(0x[0-9a-f]+)"', c.log()), 60)
    v.check('double_acquired', acq)
    if mode.startswith('own'):
        own = re.search(r'BODY own body (0x[0-9a-f]+) made and parked', c.log())
        v.check('own_body_driven', own and acq and own.group(1) == acq.group(1))
    if acq:
        ctx.sleep(8)   # the partner walks to its place beside the porter and stops
        st = [l for l in partner.log().splitlines() if l.startswith('STATUS connected=1') and 'partner=' in l]
        m = re.search(r'partner=([-\d.]+),([-\d.]+),([-\d.]+)', st[-1]) if st else None
        d, raw = read_double(c, acq.group(1))
        if m and len(d) == 3:
            px, py, pz = map(float, m.groups())          # adapter axes: x, y up, z
            dist = math.dist((px, pz, py), d)            # game axes: x, y, z up
            v.check('double_at_partner', dist < 0.3, distance_m=round(dist, 3))
        else:
            v.check('double_at_partner', False, read=raw[-200:])
    # cargo, game -> partner -> pick-up removes it in the game
    c.cargo(f'create {RESINS}')
    placed = ctx.until(lambda: re.search(r'CARGO placed item \d+ ref (\d+)', c.log()), 20)
    v.check('game_crate_announced', placed)
    if placed:
        ref = placed.group(1)
        v.check('partner_received_game_crate', ctx.until(lambda: f'ref {ref}' in partner.log() and 'received type 1' in partner.log(), 20))
        v.check('partner_pickup_removed_game_crate', ctx.until(lambda: re.search(rf'CARGO partner took {ref}: removed record \d+', c.log()), 30))
    mine = ctx.until(lambda: re.search(r'CARGO dropped item \d+ ref (\d+)', partner.log()), 60)
    v.check('partner_dropped', mine)
    if mine:
        ref = mine.group(1)
        v.check('game_created_partner_crate', ctx.until(lambda: f'created partner item {RESINS} ref {ref}' in c.log(), 20))
        v.check('partner_pickup_removed_its_crate', ctx.until(lambda: re.search(rf'CARGO partner took {ref}: removed record \d+', c.log()), 30))

    def nets():
        return {l.split(' id ')[1].split()[0] for l in c.contable().splitlines() if re.search(r'id 1\d{5} type 26 cat \d+ state 2', l)}
    before = nets()
    c.cargo('construct 25')
    built = ctx.until(lambda: re.search(r'STRUCT built type 25 id (\d+)', c.log()), 20)
    v.check('game_structure_announced', built)
    if built: v.check('partner_received_structure', ctx.until(lambda: 'STRUCT received type 25' in partner.log(), 20))
    c.cargo('unbuild 1')
    v.check('game_dismantle_announced', ctx.until(lambda: re.search(r'STRUCT dismantled id \d+', c.log()), 20))
    v.check('partner_received_dismantle', ctx.until(lambda: 'CARGO received type 4' in partner.log(), 20))
    v.check('game_created_partner_structure', ctx.until(lambda: 'STRUCT created partner type 25 as 26' in c.log(), 90))
    ctx.sleep(3)
    new = nets() - before
    v.check('net_ladder_built', len(new) == 1, new_ladders=sorted(new))
    v.check('game_removed_partner_structure', ctx.until(lambda: 'STRUCT partner removed' in c.log(), 40))
    ctx.sleep(3)
    left = nets() & new
    v.check('net_ladder_removed', bool(new) and not left, left=sorted(left))
    ev = events(c.log()); v.notes['double_events'] = ev[:20]
    v.check('no_double_failures', not [e for e in ev if e in BAD_DOUBLE_EVENTS])
    v.check('alive_before_stop', c.alive())


# --- peer_free: two copies, no input ----------------------------------------------------------------------------
def peer_free(ctx):
    a, v = ctx.args, ctx.v
    copies = enter_world(ctx, [0, 1], 300)
    v.durations['in_world_both_s'] = v.durations.get('in_world_s')
    mode = a.mode
    for c in copies: c.double(mode)
    ctx.sleep(10)
    ctx.watch(a.watch_s if a.watch_s is not None else 60)
    for c in copies:
        s = c.slot; other = ctx.copies[1 - s]
        v.check(f'not_hung_s{s}', c.process()['status'].casefold() != 'not responding')
        log = c.log(); ev = events(log); v.notes[f'events_s{s}'] = ev[:12]
        want = 2 if mode == 'own' else 1   # own: the resident double is borrowed once, then released for the body
        v.check(f'borrows_s{s}', ev.count('acquired') <= want and not [e for e in ev if e in ('yielded', 'failed', 'acquire_unconfirmed')])
        dbl = re.findall(r'"event":"acquired","double":"(0x[0-9a-f]+)"', log)
        vals, raw = read_double(c, dbl[-1]) if dbl else ([], '')
        avail = [p for p in other.presence() if p['local'].get('available')]
        if len(vals) == 3 and avail:
            o = avail[-1]['local']; d = math.dist(vals, (o['x'], o['z'], o['y']))
            v.check(f'double_at_partner_s{s}', d < 0.3, distance_m=round(d, 3))
        else:
            v.check(f'double_at_partner_s{s}', False, read=raw[-120:])
        rows = c.presence()[-120:]
        # Rows where the partner is in a game event or its private room (flag 16) must hide it; count the rest.
        flagged = [p for p in rows if p['remote'].get('flags', 0) & 16]
        rest = [p for p in rows if not p['remote'].get('flags', 0) & 16]
        v.check(f'hidden_while_in_event_s{s}', not [p for p in flagged if p['remote'].get('visible')], rows_in_event=len(flagged))
        vis = sum(1 for p in rest if p['remote'].get('visible')) / max(1, len(rest))
        v.check(f'partner_visible_s{s}', vis >= 0.95, visible=round(vis, 3))


# --- own_ab: the own-body experiment (screenshots while the partner replays a walk) ------------------------------
def own_ab(ctx):
    a, v = ctx.args, ctx.v
    if not a.replay: raise ValueError('own_ab needs --replay FILE (the walk the partner replays)')
    c, = enter_world(ctx, [0])
    c.double('peer')
    partner = Partner(ctx, ['--replay', ctx.host.win_path(Path(a.replay)), '--where-recorded'])
    partner.start(c.mod_session())
    v.check('double_acquired', ctx.until(lambda: '"event":"acquired"' in c.log(), 60))
    c.double(a.mode); ctx.sleep(6)
    shots = 0
    for i in range(1, 9):
        if a.allow_focus: ctx.keys(0, ['focus'])
        out = c.shot(ctx.env.evidence / f'own-s{i}.png', printwindow=not a.allow_focus)
        shots += 1 if (ctx.env.evidence / f'own-s{i}.png').exists() or out else 0
        ctx.sleep(4)
    v.check('shots_taken', shots == 8, shots=shots)
    v.check('not_hung', c.process()['status'].casefold() != 'not responding')
    ctx.save('body-lines.txt', '\n'.join(l[:160] for l in c.log().splitlines() if re.search(r'BODY|STALL|PART', l)))
    v.check('alive_at_end', c.alive())


# --- keys: a step file -----------------------------------------------------------------------------------------
def parse_steps(text):
    """One keys.py invocation per line; # starts a comment. -> [[step, ...], ...]"""
    lines = []
    for raw in text.splitlines():
        raw = raw.split('#', 1)[0].strip()
        if raw: lines.append(raw.split())
    return lines


def keys(ctx):
    a, v = ctx.args, ctx.v
    if not a.steps: raise ValueError('keys needs --steps FILE')
    lines = parse_steps(Path(a.steps).read_text())
    if not lines: raise ValueError('step file has no steps')
    c, = enter_world(ctx, a.slots[:1])
    outputs = []
    for i, steps in enumerate(lines, 1):
        out = ctx.keys(c.slot, steps)
        outputs.append({'line': i, 'steps': steps, 'output': out[-200:]})
        v.check(f'step_line_{i}', out.endswith('ok'), output=out[-120:])
        ctx.sleep(1)
    ctx.save('keys-output.json', json.dumps(outputs, indent=1))
    v.check('alive_at_end', c.alive())


def build():
    return {s.name: s for s in (
        Scenario('idle', guarded(idle), [], [0], (0, 1), uses_watch=True),
        Scenario('solo_smoke', guarded(solo_smoke), ['in_world_s0', 'double_acquired', 'double_at_partner', 'game_crate_announced',
                 'partner_pickup_removed_game_crate', 'game_created_partner_crate', 'net_ladder_built', 'net_ladder_removed',
                 'no_double_failures', 'alive_before_stop'], [0], (0,), needs_partner=True),
        Scenario('peer_free', guarded(peer_free), ['in_world_s0', 'in_world_s1', 'borrows_s0', 'borrows_s1', 'double_at_partner_s0',
                 'double_at_partner_s1', 'partner_visible_s0', 'partner_visible_s1', 'not_hung_s0', 'not_hung_s1'], [0, 1], (0, 1), uses_watch=True),
        Scenario('own_ab', guarded(own_ab), ['in_world_s0', 'double_acquired', 'shots_taken', 'not_hung', 'alive_at_end'], [0], (0,), needs_partner=True),
        Scenario('keys', guarded(keys), ['alive_at_end'], [0], (0, 1)),
    )}
