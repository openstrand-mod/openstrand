"""The scenarios. Each is run(ctx): drive the copies, record checks; detectors run inside ctx.sleep/ctx.until."""
import json
from pathlib import Path

POSE = 'POSE available'


class Scenario:
    def __init__(self, name, fn, required, slots, allowed_slots, uses_watch=False):
        self.name, self.run, self.required, self.slots = name, fn, tuple(required), slots
        self.allowed_slots, self.uses_watch = allowed_slots, uses_watch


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


# --- idle ---------------------------------------------------------------------------------------------------------
def idle(ctx):
    enter_world(ctx, ctx.args.slots)
    ctx.watch(ctx.args.watch_s if ctx.args.watch_s is not None else 30)
    for s, c in ctx.copies.items(): ctx.v.check(f'alive_after_watch_s{s}', c.alive())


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
        Scenario('keys', guarded(keys), ['alive_at_end'], [0], (0, 1)),
    )}
