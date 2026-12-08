"""Run lifecycle shared by every scenario: baseline, deploy, launch, detectors throughout, evidence capture on a
finding, stop by identity, leftover-process check, save hashes (before / after / settled), slot verify, verdict."""
import time
from pathlib import Path

import detectors
import foreground
from verdict import Verdict


class Abort(Exception):
    """A detector fired; evidence is captured and the run ends."""
    def __init__(self, finding): super().__init__(finding['kind']); self.finding = finding


class Services:
    """Operations around a run (all reuse the existing gate modules). Tests substitute a fake."""
    def snapshot(self, profile, path):
        import snapshot_saves
        from common import write_json
        write_json(path, snapshot_saves.snapshot(profile), profile)

    def compare_saves(self, profile, baseline, settle_s):
        import json
        import snapshot_saves
        return snapshot_saves.compare_now(profile, json.loads(Path(baseline).read_text()), settle_s)

    def verify_slot(self, profile, env, slot):
        from prepare_instances import verify_sources
        from redirect_support import load_state
        r = verify_sources(load_state(env.slot_dir(slot)), profile, [load_state(env.slot_dir(1 - slot))])
        return bool(r.get('ok', True)) if isinstance(r, dict) else True


class Ctx:
    """What a scenario sees."""
    POLL_EVERY = 2.5

    def __init__(self, env, host, args, verdict, profile, copy_factory):
        self.env, self.host, self.args, self.v, self.profile = env, host, args, verdict, profile
        self.copy_factory, self.copies, self.cleanups, self.last_poll = copy_factory, {}, [], 0.0
        self.firewall_events, self.stage_started = [], host.now()

    # --- copies --------------------------------------------------------------------------------------------------
    def copy(self, slot):
        if slot not in self.copies: self.copies[slot] = self.copy_factory(self.env, self.host, slot, self.profile, self.args.env_map)
        return self.copies[slot]

    def launch(self, slot):
        c = self.copy(slot)
        self.v.notes[f'launch_s{slot}'] = c.launch()
        return c

    # --- time, with the detectors running --------------------------------------------------------------------
    def poll(self, force=False):
        if not force and self.host.now() - self.last_poll < self.POLL_EVERY: return
        self.last_poll = self.host.now()
        for slot, c in self.copies.items():
            if not c.run_file.exists(): continue
            f = c.poll()
            if f: self.fail(f)

    def fail(self, finding):
        self.v.finding(finding)
        self.capture(finding)
        raise Abort(finding)

    def sleep(self, secs):
        end = self.host.now() + secs
        while self.host.now() < end:
            self.host.sleep(min(1.0, max(0.0, end - self.host.now())))
            self.poll()

    def until(self, pred, secs, step=1.0):
        end = self.host.now() + secs
        while True:
            v = pred()
            if v: return v
            if self.host.now() >= end: return None
            self.host.sleep(step)
            self.poll()

    def watch(self, secs=None):
        self.sleep(self.args.watch_s if secs is None else secs)

    def timed(self, name):
        now = self.host.now(); self.v.durations[name] = round(now - self.stage_started); return now

    # --- input: only into the copy that holds the foreground ------------------------------------------------
    def keys(self, slot, steps):
        c = self.copy(slot)
        try:
            foreground.gate(self.host, [c.pid], steps, self.args.allow_focus, self.firewall_events.append)
        except foreground.InputRefused as e:
            self.v.check('input_allowed', False, reason=str(e))
            raise
        return c.keys(steps)

    # --- evidence ---------------------------------------------------------------------------------------------
    def save(self, name, text):
        p = self.env.evidence / name; p.write_text(text if text.endswith('\n') else text + '\n'); return p

    def capture(self, finding):
        """Dialog text, module map (crash address -> module+offset) and thread stacks of the failing copy."""
        slot = finding['slot']; c = self.copies[slot]; detail = {}
        steps = (('dialog', lambda: c.dialog_text()), ('modmap', lambda: c.modules()), ('stacks', lambda: c.stacks()))
        if finding['kind'] == 'exit': steps = (('dialog', steps[0][1]),)
        texts = {}
        for name, fn in steps:
            try:
                texts[name] = fn()
                if texts[name]: self.save(f'{name}-s{slot}.txt', texts[name])
            except Exception as e:
                detail[f'{name}_error'] = repr(e)[-200:]
        info = finding.get('detail')
        if finding['kind'] == 'crash' and isinstance(info, dict) and info.get('address') is not None and texts.get('modmap'):
            info['resolved'] = detectors.resolve_address(info['address'], detectors.parse_modmap(texts['modmap']))
        if detail: finding['capture_errors'] = detail
        try:
            c.shot(self.env.evidence / f'shot-finding-s{slot}.png')
        except Exception:
            pass


def execute(args, env, host, profile, scenario, services=None, copy_factory=None):
    """Returns the Verdict. Never raises for run failures: they become checks, findings or `error`."""
    from instance import Copy
    services = services or Services()
    v = Verdict(scenario.name, env.tag, scenario.required)
    t0 = host.now()
    ctx = Ctx(env, host, args, v, profile, copy_factory or Copy)
    try:
        env.evidence.mkdir(parents=True, exist_ok=False)
        services.snapshot(profile, env.baseline())
        v.durations['baseline_s'] = round(host.now() - t0)
        if args.mod or args.proxy:
            import deploy
            if args.proxy: v.notes['proxy_deployed'] = deploy.deploy_proxy(env, host, profile, args.proxy)
            if args.mod: v.notes['mod_deployed'] = deploy.deploy_mod(env, host, profile, args.mod)
        ctx.stage_started = host.now()
        scenario.run(ctx)
        if args.watch_s and not scenario.uses_watch:
            ctx.watch()
        v.check('survived', True)
    except Abort:
        pass
    except foreground.InputRefused as e:
        v.error = f'keyboard input refused: {e}'
    except Exception as e:
        v.error = repr(e)[-400:]
    finally:
        finish(ctx, services, t0)
    return v


def finish(ctx, services, t0):
    v, host, env, profile, args = ctx.v, ctx.host, ctx.env, ctx.profile, ctx.args
    t = host.now()
    for fn in reversed(ctx.cleanups):
        try: fn()
        except Exception as e: v.notes.setdefault('cleanup_errors', []).append(repr(e)[-150:])
    for slot, c in ctx.copies.items():
        try:
            if c.run_file.exists():
                try:
                    d = c.dialog_text()
                    if d: ctx.save(f'dialog-s{slot}.txt', d)
                except Exception: pass
                log = c.log()
                if log: ctx.save(f'modlog-s{slot}.log', log)
                presence = c.presence()
                if presence: ctx.save(f'presence-s{slot}.jsonl', '\n'.join(__import__('json').dumps(r) for r in presence))
        except Exception as e:
            v.notes.setdefault('evidence_errors', []).append(repr(e)[-150:])
        try:
            v.notes[f'stop_s{slot}'] = str(c.stop())[:300]
        except Exception as e:
            # A copy that already died (crash/exit finding) cannot be stopped again: that is the finding, not a second fault.
            if v.findings: v.notes[f'stop_s{slot}'] = 'not stopped: ' + repr(e)[-200:]
            else: v.check(f'stopped_s{slot}', False, error=repr(e)[-300:])
    v.notes['leftover'] = host.leftover_copies()
    v.check('copies_stopped', v.notes['leftover'].get('ok'))
    try:
        rep = services.compare_saves(profile, env.baseline(), args.settle_s)
        v.saves_unchanged = bool(rep.get('ok'))
        v.notes['saves'] = {'changes': len(rep.get('changes', [])), 'settled_changes': len(rep.get('settled_changes', [])), 'settle_seconds': args.settle_s}
        if not v.saves_unchanged: ctx.save('saves-compare.json', __import__('json').dumps(rep, indent=1)[:200000])
    except Exception as e:
        v.saves_unchanged = None; v.notes['saves_error'] = repr(e)[-300:]
    for s in (0, 1):
        try: v.slots_verify[f's{s}'] = bool(services.verify_slot(profile, env, s))
        except Exception as e:
            v.slots_verify[f's{s}'] = False; v.notes.setdefault('verify_errors', {})[f's{s}'] = repr(e)[-200:]
    v.durations['total_s'] = round(host.now() - t0)
    v.durations['teardown_s'] = round(host.now() - t)
    if env.evidence.is_dir():
        out = env.evidence / 'verdict.json'
        v.artifacts = sorted(p.name for p in env.evidence.iterdir() if p.is_file()) + ['verdict.json']
        v.artifacts = sorted(set(v.artifacts))
        out.write_text(v.dumps() + '\n')
