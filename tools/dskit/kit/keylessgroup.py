"""The keyless group the real launchers make on the two copies of this PC, as players do (titleflow smoke,
TITLEFLOW_LAUNCHER=1). Never starts a game: the smoke launches both copies through the kit's gates afterwards.

The checkout's launcher and server are copied together into one fixed folder beside the copies (LAB/launcher-test: the
launcher starts the openstrand-server.exe beside itself, and one path keeps one firewall answer). Then:

  host   openstrand.exe --dev-direct --game-dir s0 --data-dir s0 --dev-start --prepare-only --dev-host-server
         --dev-session N --group-host
         The launcher starts the group's server as for a game (its DEFAULT rules: the Friends preset, no player keys, its key
         the owner's, its game named by the Steam account it signs in as), shares the host's newest save there and
         writes s0's mod.json.
         With host_saves=False (TITLEFLOW_NEWJOIN=1) s0 has no save first (the empty save baseline `nosave`): the host has none to
         share, but plays the shared story, so the server says so (story-save host_shared) and the joiner joins its playthrough.
  join   openstrand.exe --dev-direct --game-dir s1 --data-dir s1 --dev-start --prepare-only --dev-session N
         --group-join 127.0.0.1:PORT --strand-policy REPORT
         A first-time joiner: s1 has no playthrough of this server (its playthroughs and launcher.ini are put aside for
         the run), so its launcher takes the host's save into a new shared playthrough and writes s1's mod.json.

What each copy's launcher had before the run (launcher.ini, playthroughs, s0's world folder) is put aside in the run
folder and put back by restore(); the copies' saves go back to their baseline in the smoke's standard ending.
"""
import json
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

import smokelib

PORT = 49100            # a launcher's default port (49000) + 100: its group server's TCP and UDP port
FOLDER = 'launcher-test'
KEPT = {0: ('launcher.ini', 'playthroughs', 'world'), 1: ('launcher.ini', 'playthroughs')}
SERVER_IMAGE = 'openstrand-server.exe'


def ps(command, timeout=60):
    return subprocess.run(['powershell.exe', '-NoProfile', '-Command', command], capture_output=True, text=True,
                          timeout=timeout).stdout


def server_processes(executable):
    """[(pid, command line)] of the openstrand-server.exe processes at exactly EXECUTABLE (never any other server)."""
    path = smokelib.win(executable).replace("'", "''")
    out = ps("Get-CimInstance Win32_Process -Filter \"Name='" + SERVER_IMAGE + "'\" | Where-Object { $_.ExecutablePath -eq '"
             + path + "' } | ForEach-Object { \"$($_.ProcessId)|$($_.CommandLine)\" }")
    return [(int(line.split('|', 1)[0]), line.split('|', 1)[1].strip()) for line in out.splitlines() if '|' in line]


def stop_server(executable):
    """Stops the launcher-started server at EXECUTABLE (exact image path); True when none is left."""
    path = smokelib.win(executable).replace("'", "''")
    ps(f"Get-Process openstrand-server -ErrorAction SilentlyContinue | Where-Object {{ $_.Path -eq '{path}' }} | Stop-Process -Force")
    return not server_processes(executable)


class Pair:
    def __init__(self, live, mod, lab, run, session):
        self.live, self.mod, self.lab, self.run, self.session = live, Path(mod), Path(lab), Path(run), session
        self.folder = self.lab / FOLDER
        self.launcher, self.server = self.folder / 'openstrand.exe', self.folder / SERVER_IMAGE
        self.kept = self.run / 'launcher-kept'
        self.put_aside = False

    def data(self, slot):
        return self.lab / f's{slot}'

    def env(self, slot):
        import kitenv
        if kitenv.DS not in sys.path:
            sys.path.insert(0, kitenv.DS)
        from common import load_profile
        from redirect_support import redirect_env
        env = redirect_env(load_profile(), self.data(slot))
        return dict(os.environ, **env, WSLENV=':'.join(filter(None, [os.environ.get('WSLENV', '')] + list(env))))

    def install(self):
        """The checkout's launcher and server in the fixed folder (a server of an earlier run of it stopped first)."""
        self.folder.mkdir(parents=True, exist_ok=True)
        if self.server.exists() and not stop_server(self.server):
            raise RuntimeError('a server from ' + smokelib.win(self.server) + ' is still running')
        for source, target in ((self.mod / 'launcher/build/openstrand.exe', self.launcher),
                               (self.mod / 'world/build/openstrand-server.exe', self.server)):
            temp = target.with_suffix('.tmp'); shutil.copy(source, temp); temp.replace(target)

    def set_aside(self):
        """Each copy's launcher state goes into the run folder: s1 joins as a first-time joiner, s0 hosts a new world."""
        self.kept.mkdir(parents=True, exist_ok=True)
        for slot, names in KEPT.items():
            for name in names:
                source = self.data(slot) / name
                if source.exists():
                    shutil.move(str(source), str(self.kept / f's{slot}-{name}'))
                else:
                    (self.kept / f's{slot}-{name}.none').touch()
        self.put_aside = True

    def restore(self):
        """What the run made goes, what was there comes back. True when every copy is as before.

        A restore that was cut off can run again: a name with neither a kept copy nor a "was not there" mark is back already."""
        if not self.put_aside:
            return True
        ok = True
        for slot, names in KEPT.items():
            for name in names:
                made, kept = self.data(slot) / name, self.kept / f's{slot}-{name}'
                none = self.kept / f's{slot}-{name}.none'
                if not kept.exists() and not none.exists():
                    continue
                try:
                    if made.is_dir():
                        shutil.rmtree(made)
                    elif made.exists():
                        made.unlink()
                    if kept.exists():
                        shutil.move(str(kept), str(made))
                    none.unlink(missing_ok=True)
                except OSError:
                    ok = False
        return ok

    def launcher_run(self, slot, *group, timeout=150):
        args = [str(self.launcher), '--dev-direct', '--game-dir', smokelib.win(self.data(slot)), '--data-dir',
                smokelib.win(self.data(slot)), '--dev-start', '--prepare-only', *group]
        try:
            done = subprocess.run(args, env=self.env(slot), cwd='/mnt/c', stdin=subprocess.DEVNULL, capture_output=True,
                                  text=True, timeout=timeout)
            return done.returncode
        except subprocess.TimeoutExpired:
            return 'timeout (an error dialog?)'

    def mod_config(self, slot):
        path = self.data(slot) / 'redirect-data/mod/mod.json'
        return json.loads(path.read_text()) if path.exists() else {}

    def playthroughs(self, slot):
        path = self.data(slot) / 'playthroughs/index.json'
        return json.loads(path.read_text()) if path.exists() else {}

    def start(self, switches, baseline=('ep3-28h',), host_saves=True):
        """Host, then join, then SWITCHES added to both written configs (the test's only additions). Returns what the
        smoke judges (titleflow_smoke.judge_launcher_group): the configs as the launchers wrote them."""
        out = {'port': PORT, 'key': f'w{self.session}', 'session': self.session}
        self.run.mkdir(parents=True, exist_ok=True)
        self.live.savebase(baseline)
        if not host_saves:   # a New Game together: the host has no save, so none is on the server (the empty baseline `nosave`)
            subprocess.run(['python3', str(self.live.tools / 'savebase.py'), 's0', 'nosave'], check=True, capture_output=True)
        self.install()
        self.set_aside()
        out['joiner_before'] = self.playthroughs(1)
        before = [self.mod_config(s) for s in (0, 1)]
        out['host_exit'] = self.launcher_run(0, '--dev-host-server', '--dev-session', str(self.session), '--group-host')
        servers = server_processes(self.server)
        out['server'] = {'running': len(servers), 'pid': servers[0][0] if servers else 0, 'command': servers[0][1] if servers else ''}
        report = self.run / 'join-report.json'
        out['join_exit'] = self.launcher_run(1, '--dev-session', str(self.session), '--group-join', f'127.0.0.1:{PORT}',
                                             '--strand-policy', smokelib.win(report))
        try:
            out['join_report'] = json.loads(report.read_text())
        except (OSError, ValueError):
            out['join_report'] = {}
        out['configs'] = {slot: self.mod_config(slot) for slot in (0, 1)}
        out['configs_changed'] = {slot: out['configs'][slot] != before[slot] for slot in (0, 1)}
        out['joiner_after'] = self.playthroughs(1)
        for slot in (0, 1):
            if out['configs_changed'][slot]:
                path = self.data(slot) / 'redirect-data/mod/mod.json'
                c = dict(out['configs'][slot], **switches)
                temp = path.with_suffix('.tmp'); temp.write_text(json.dumps(c)); temp.replace(path)
        return out

    def players(self):
        """The server's players as its world file has them: [(account key, name)]."""
        path = self.data(0) / 'world/world.json'
        try:
            world = json.loads(path.read_text())
        except (OSError, ValueError):
            return []
        return [(p.get('key', ''), p.get('name', '')) for p in world.get('players', [])]

    def stop(self):
        return stop_server(self.server)


def wait_players(pair, count, seconds=60):
    """The world file names COUNT players (the server saves it two seconds after a change)."""
    end = time.monotonic() + seconds
    while True:
        players = pair.players()
        if len(players) >= count or time.monotonic() > end:
            return players
        time.sleep(1)
