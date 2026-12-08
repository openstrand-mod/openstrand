"""One disposable game copy: launch, command files, observations, stop. Launch and stop reuse the gates
(launch_instance.launch, stop_instance.stop); this adds only what the old ds.py driver did around them."""
import json
import re
import time
from pathlib import Path

import detectors

DEFAULT_ENV = {'COOP_THREAD_TRACE': '1', 'COOP_VIRTUAL_PAD': '1', 'COOP_BACKGROUND_FPS': '0'}


class Copy:
    def __init__(self, env, host, slot, profile, extra_env=None):
        self.env, self.host, self.slot, self.profile = env, host, slot, profile
        self.inst, self.peer = env.slot_dir(slot), env.slot_dir(1 - slot)
        self.run_file = env.run_file(slot)
        self.launch_env = dict(DEFAULT_ENV, **(extra_env or {}))
        self.detector = detectors.Detector(slot)
        self.record = None

    # --- identity -------------------------------------------------------------------------------------------
    def run(self):
        if self.record is None: self.record = json.loads(self.run_file.read_text())
        return self.record

    @property
    def pid(self): return self.run()['pid']

    def stamp(self):
        r = self.run(); return f"{r['pid']}-{r['created']:016x}"

    @property
    def mod_dir(self): return self.inst / 'redirect-data' / 'mod'

    # --- launch / stop (the gates) -----------------------------------------------------------------
    def launch(self):
        import launch_instance
        original = launch_instance.redirect_env
        extra = self.launch_env
        launch_instance.redirect_env = lambda profile, instance: dict(original(profile, instance), **extra)
        try:
            r = launch_instance.launch(self.profile, self.inst, [self.peer], self.env.baseline(), self.run_file)
        finally:
            launch_instance.redirect_env = original
        self.record = None
        return {k: r[k] for k in ('pid', 'created', 'run_file')}

    def stop(self):
        """Stop by recorded identity (pid + creation time + image). The caller already captured dialogs."""
        import stop_instance
        self.detector.expected_exit = True
        if not self.run_file.exists(): return {'ok': True, 'skipped': 'never launched'}
        return stop_instance.stop(self.profile, self.run_file)

    # --- observations ---------------------------------------------------------------------------------------
    def modlog_path(self): return self.mod_dir / f'mod-{self.stamp()}.log'

    def log(self):
        p = self.modlog_path()
        return p.read_text(errors='replace') if p.exists() else ''

    def tasklist(self): return self.host.tasklist(self.pid)

    def process(self): return detectors.parse_tasklist(self.tasklist(), self.pid)

    def alive(self): return self.process()['present']

    def dialog_text(self):
        rc, out, err = self.host.winpy('dialog.py', self.pid, timeout=30)
        return out.strip()

    def poll(self):
        """One pass of every detector; returns a finding or None."""
        return self.detector.poll(self.tasklist(), self.pid, self.dialog_text(), self.log())

    def modules(self):
        rc, out, err = self.host.winpy('modmap.py', self.pid, timeout=30)
        return out

    def stacks(self):
        rc, out, err = self.host.winpy('stacks.py', self.pid, timeout=60)
        return out + err

    def memread(self, address, size):
        rc, out, err = self.host.winpy('memread.py', self.pid, '%x' % address, '%x' % size, timeout=30)
        return out

    def contable(self):
        rc, out, err = self.host.winpy('contable.py', self.pid, timeout=60)
        return out

    def shot(self, path, printwindow=True):
        rc, out, err = self.host.winpy('shot.py', self.pid, self.host.win_path(path), 2, *(['printwindow'] if printwindow else []), timeout=60)
        return out.strip() or err[-200:]

    def keys(self, steps):
        rc, out, err = self.host.winpy('keys.py', self.pid, *steps, timeout=120)
        return (out + err).strip()

    # --- commands to the mod (files it consumes) -----------------------------------------------------------
    def command(self, name, body, wait_s=10):
        target = self.mod_dir / name
        end = self.host.now() + wait_s
        while target.exists() and self.host.now() < end: self.host.sleep(.1)
        if target.exists(): raise RuntimeError(f'{name} still pending; mod not ticking?')
        tmp = target.with_suffix('.tmp'); tmp.write_text(body); tmp.replace(target)

    def pad(self, lines): self.command('pad.script', f'pad {self.stamp()}\n' + ''.join(l + '\n' for l in lines))
    def double(self, mode): self.command('puppet.double', f'{mode} {self.stamp()}\n')
    def cargo(self, line): self.command('puppet.cargo', f'{line} {self.stamp()}\n')
    def body(self, line): self.command('puppet.body', f'{line} {self.stamp()}\n')

    def mod_session(self): return json.loads((self.mod_dir / 'mod.json').read_text())['session']

    def presence(self):
        files = sorted(self.mod_dir.glob(f"presence-{self.pid}-*.jsonl"))
        if not files: return []
        return [json.loads(l) for l in files[-1].read_text().splitlines() if l.strip()]
