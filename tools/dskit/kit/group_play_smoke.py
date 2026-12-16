"""Shared live setup and capture recipe for the four small group-play smokes.

Import is game-free. Only GroupRun construction imports kitenv; callers must run
feature_smoke.entry first so help/plans never inspect a session or Windows.
"""
import json
from contextlib import contextmanager
import math
import os
from pathlib import Path
import re
import shutil
import subprocess
import time
import smokelib
from feature_smoke import Runtime
from group_live import server_policy, SHOWN


until = smokelib.until_every(.5)


class GroupRun:
    def __init__(self, name, tag, port):
        import kitenv
        self.name, self.tag, self.port = name, tag, port
        self.tools, self.mod, self.cwd = Path(kitenv.TOOLS), Path(kitenv.W), kitenv.DS
        self.lab = kitenv.LAB
        self.folder = kitenv.run_dir(f'{name}-{tag}')
        self.key = name + re.sub(r'\W', '', tag)
        self.runtime = Runtime(name, tag, kitenv.N, self.cwd, self.tools, self.mod, self.lab, self.folder)
        import epiccopy   # DS_EPIC_SLOT: the Epic copy's data folder in that copy's place
        self.folders = [epiccopy.folder(s) for s in (0, 1)]
        self.mods = [f / 'redirect-data/mod/mod.json' for f in self.folders]
        self.originals = [p.read_text() for p in self.mods]
        self.report = dict(tag=tag, live_verified=False)
        self.ok = True; self.started = time.monotonic()

    def check(self, name, value):
        self.report[name] = bool(value); self.ok = self.ok and bool(value)
        return bool(value)

    def require(self, name, value):
        if not self.check(name, value): raise AssertionError(name)
        return value

    def ds(self, slot, *args):
        return self.runtime.ds(slot, self.tag + 'a', *args)

    def file(self, slot, stem, suffix):
        run = self.runtime.run(slot)
        return self.folders[slot] / 'redirect-data/mod' / f"{stem}-{run['pid']}-{run['created']:016x}.{suffix}"

    def log(self, slot):
        path = self.file(slot, 'mod', 'log')
        tails = self.__dict__.setdefault('tails', {}); t = tails.get(slot)
        if t is None or t.path != path: t = tails[slot] = smokelib.LogTail(path)
        try: return t.read()   # only the bytes appended since the last call
        except OSError: return ''

    def status(self, slot):
        r = self.runtime.run(slot)
        return self.runtime.reader(slot, 'group_play_read.py', 'status', f"{r['created']:x}")['status']

    def pair(self):
        a, b = [self.runtime.run(s) for s in (0, 1)]
        return self.runtime.reader(0, 'group_play_read.py', 'status', f"{a['created']:x}", b['pid'], f"{b['created']:x}")

    def read(self, slot, kind, *args):
        return self.runtime.reader(slot, 'group_play_read.py', kind, *args)

    def place(self, slot):
        try:
            with self.file(slot, 'presence', 'jsonl').open('rb') as f:
                f.seek(0, 2); f.seek(max(0, f.tell() - 16384)); lines = f.read().decode(errors='replace').splitlines()
            for line in reversed(lines):
                try: local = json.loads(line)['local']
                except (ValueError, KeyError): continue
                if local.get('available'): return [local['x'], local['z'], local['y']]  # game axes, z up
        except OSError: pass
        return None

    def setup(self, configure, trace=False, policy_sets=(), baseline=('ep3-28h',), rankings=False):
        # policy_sets: more of the server's settings (KEY=VALUE, --policy-set each), after the friends rules.
        # baseline: savebase.py's arguments after the slot (the default is the distribution centre's save).
        for slot in (0, 1):
            subprocess.run(['python3', str(self.tools / 'savebase.py'), f's{slot}', *baseline], check=True, capture_output=True)
        self.folder.mkdir(parents=True)
        shutil.copy(self.mod / 'world/build/openstrand-server.exe', self.folder / 'openstrand-server.exe')
        command = ['./openstrand-server.exe', '--port', str(self.port), '--data', 'world.json', '--log', 'events.log',
                   '--prefix', self.key, *server_policy(rankings), *[a for p in policy_sets for a in ('--policy-set', p)], '--relay-port', str(self.port + 1), '--relay-key', self.key]
        if trace: command += ['--trace', 'calls.log']
        with (self.folder / 'server.out').open('w') as out:
            self.runtime.spawn(command, cwd=self.folder, stdin=subprocess.DEVNULL, stdout=out,
                               stderr=subprocess.STDOUT, start_new_session=True)
        self.require('server_listening', until(lambda: 'listening' in (self.folder / 'server.out').read_text(), 15))
        session = json.loads(self.originals[0])['session']
        for slot, (path, original) in enumerate(zip(self.mods, self.originals)):
            c = self.runtime.config(original)
            # Clear opt-in interactions left by a prior live experiment, including
            # unprefixed features Runtime.config intentionally preserves for old smokes.
            for key in ('spectate', 'others_death_pose', 'route_together', 'others_vehicles', 'rider_pose', 'vehicle_push',
                        'travel', 'chat', 'player_map', 'offer_strand', 'player_stats', 'player_colours', 'lost_cargo_notices',
                        'strand_notices', 'build_received', 'build_social', 'free_build'):
                c.pop(key, None)
            c.update(server='127.0.0.1', session=session, provider='game', required=True, self_tick=False, discovery=False,
                     game_thread=True, puppet_probe=True, virtual_pad=True, partner_tag=True, others=32,
                     body_hide_metres=0, body_detail_metres=0,
                     relay=f'127.0.0.1:{self.port + 1}', relay_key=self.key, relay_mode='broadcast',
                     player_id=201 + slot, nickname=('Host Sam', 'Visiting Sam')[slot])
            configure(c, slot)
            temporary = path.with_suffix('.tmp'); temporary.write_text(json.dumps(c)); temporary.replace(path)
        for slot in (1, 0):
            self.ds(slot, 'launch')
            self.require(f'in_world_s{slot}', 'AUTO in game' in self.ds(slot, 'wait', 'AUTO in game', '240'))
        # As group_live.setup: s0 logged `AUTO in game`, then a second load screen, and refused the goto sent then.
        self.require('both_shown', until(lambda: all(re.search(SHOWN, self.log(s)) for s in (0, 1)), 90, 2))
        for slot in (0, 1): self.ds(slot, 'cmd', 'puppet.ride', 'on')
        time.sleep(3)

    def goto(self, slot, *at):
        """puppet.ride goto once the game accepts it (refused during a game event); True when the log says done."""
        for _ in range(6):
            mark = len(self.log(slot))
            self.ds(slot, 'cmd', 'puppet.ride', 'goto', *map(str, at))
            answer = until(lambda: re.search(r'^RIDE goto (done|refused)', self.log(slot)[mark:], re.M), 10)
            if answer and answer.group(1) == 'done': return True
            time.sleep(5)
        return False

    def together(self):
        for slot, x in ((0, 1145), (1, 1148)):
            self.require(f'goto_done_s{slot}', self.goto(slot, x, 295, 165))
        def near():
            positions = [self.place(s) for s in (0, 1)]
            return all(positions) and math.dist(*positions) < 8 and all(self.status(s)['others']['shown'] == 1 for s in (0, 1))
        self.require('each_shows_the_other', until(near, 90, 2))

    def catch(self, on_caught):
        """rescue path: walk s0 into gazers while s1 shadows at 2 m; act immediately on VITALS Caught."""
        for slot, x, y in ((0, 668, 252), (1, 674, 258)):
            self.ds(slot, 'cmd', 'puppet.ride', 'goto', str(x), str(y), '175')
        time.sleep(20); self.ds(0, 'cmd', 'puppet.cargo', 'rain', '900')
        def bt():
            return self.text_reader(0, 'bt.py')
        self.require('area_active_s0', until(lambda: re.search(r'active areas [1-9]', bt()), 90, 5))
        # Ignore old caught lines; each walk watches only this capture attempt.
        mark = len(self.log(0)); visited = set(); walks = []
        deadline = time.monotonic() + int(os.environ.get('PULLFREE_CATCH_SECONDS', '600'))
        while time.monotonic() < deadline:
            gazers = [tuple(map(float, m.groups())) for m in re.finditer(r'gazer \w+ lod 2 at (-?[\d.]+),(-?[\d.]+),(-?[\d.]+)', bt())]
            gazers = [p for p in gazers if (round(p[0]), round(p[1])) not in visited]
            if not gazers: visited.clear(); time.sleep(3); continue
            p = gazers[0]; visited.add((round(p[0]), round(p[1])))
            rest = re.findall(r'^REST this porter (.*)$', self.log(0), re.M)
            if rest and 'sits down' in rest[-1]: self.ds(0, 'keys', 'tap:43', 'wait:1500')
            if re.findall(r'^VITALS known=1 dead=\d caught=\d crouch=(\d)', self.log(0), re.M)[-1:] == ['1']:
                self.ds(0, 'keys', 'tap:43', 'wait:800')
            with subprocess.Popen(['python3', '-B', str(self.tools / 'walkto.py'), '0', self.runtime.active[0], str(p[0]), str(p[1]), '0.8'],
                                  stdout=subprocess.PIPE, text=True) as walker:
                try:
                    end = min(deadline, time.monotonic() + 120); shadow_at = 0
                    while time.monotonic() < end:
                        if re.search(r'VITALS known=1 dead=0 caught=1', self.log(0)[mark:]):
                            if walker.poll() is None: walker.kill()
                            walker.communicate(timeout=5)
                            return on_caught()
                        if walker.poll() is not None: break
                        if time.monotonic() - shadow_at > 3:
                            q = self.place(0)
                            if q: self.ds(1, 'cmd', 'puppet.ride', 'goto', str(q[0] + 2), str(q[1]), str(q[2]))
                            shadow_at = time.monotonic()
                        time.sleep(.3)
                finally:
                    if walker.poll() is None: walker.kill()
                    output = walker.communicate(timeout=5)[0]
                    walks.append([p, (output or '')[-120:]])
                    self.report['walks'] = walks[-12:]
            # Capture can start just after the walker finishes.
            if re.search(r'VITALS known=1 dead=0 caught=1', self.log(0)[mark:]): return on_caught()
        raise AssertionError('s0 not caught before capture deadline')

    @contextmanager
    def watch(self, slot, kind, *args):
        import kitenv   # imported at construction only (the module stays game-free): watch and text_reader need it too
        target = subprocess.check_output(['wslpath', '-w', str(self.tools / 'group_play_read.py')], text=True).strip()
        output = self.runtime.ev / f'{self.tag}-{kind}-s{slot}.jsonl'
        # A file avoids pipe backpressure while the scenario is driving the games.
        stop = self.folder / f'{kind}-s{slot}.stop'
        stop_windows = subprocess.check_output(['wslpath', '-w', str(stop)], text=True).strip()
        with output.open('w') as out:
            child = subprocess.Popen([*kitenv.WINPY, target, str(self.runtime.run(slot)['pid']),
                                      kind, *map(str, args), '--stop', stop_windows], stdout=out, stderr=subprocess.PIPE, text=True)
        try:
            self.require(kind + '_ready', until(lambda: output.read_text().startswith('ready\n'), 10, .1))
            yield output
        finally:
            stop.write_text('stop')
            try: _, errors = child.communicate(timeout=10)
            except subprocess.TimeoutExpired:
                child.kill(); _, errors = child.communicate(timeout=5)
                errors += '\nwatcher did not stop on its owned stop file'
            self.report[kind + '_errors'] = errors[-500:]
            self.check(kind + '_no_errors', child.returncode == 0 and not errors)

    def text_reader(self, slot, filename):
        import kitenv
        target = subprocess.check_output(['wslpath', '-w', str(self.tools / filename)], text=True).strip()
        result = subprocess.run([*kitenv.WINPY, target, str(self.runtime.run(slot)['pid'])],
                                capture_output=True, text=True, timeout=90)
        if result.returncode: raise RuntimeError(f'{filename}: {result.stderr[-400:]}')
        return result.stdout

    def finish(self):
        self.report['seconds'] = round(time.monotonic() - self.started, 1)
        self.report['ending'] = self.runtime.ending
        self.report['pass'] = self.ok
        self.report['live_verified'] = self.ok
        print(json.dumps(self.report, indent=1))
        return 0 if self.ok else 1
