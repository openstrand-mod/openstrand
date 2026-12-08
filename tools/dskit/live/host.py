"""The only code that runs Windows programs. Tests replace this class with a fake."""
import json
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import dsconfig  # noqa: E402

WIN_DIR = Path(__file__).resolve().parent / 'win'


class Host:
    sleep = staticmethod(time.sleep)
    now = staticmethod(time.time)

    def win_path(self, path):
        return subprocess.check_output(['wslpath', '-w', str(path)], text=True).strip()

    def winpy(self, script, *args, timeout=60):
        """Run live/win/<script> with the native Windows Python (isolated mode); returns (returncode, stdout, stderr)."""
        r = subprocess.run([*dsconfig.WINPY, self.win_path(WIN_DIR / script), *map(str, args)], capture_output=True, text=True, timeout=timeout)
        return r.returncode, r.stdout, r.stderr

    # Both return None when Windows could not be asked (WSL interop failing, retried with backoff in winproc).
    def tasklist(self, pid):
        import winproc
        return winproc.tasklist('/FI', f'PID eq {pid}', '/V', '/FO', 'LIST')

    def game_processes(self):
        """[(pid, image path)] of every ds.exe, or None when Windows could not be asked (winproc.ds_processes)."""
        import winproc
        return winproc.ds_processes()

    def foreground(self):
        rc, out, err = self.winpy('winfg.py', 'info', timeout=20)
        try: return json.loads(out)
        except ValueError: return {'hwnd': 0, 'pid': 0, 'image': '', 'title': '', 'class': '', 'error': (err or out)[-200:]}

    def cancel_firewall(self, images):
        rc, out, err = self.winpy('winfg.py', 'cancel', *images, timeout=60)
        try: return json.loads(out)
        except ValueError: return {'cancelled': False, 'how': 'helper failed: ' + (err or out)[-200:]}

    def leftover_copies(self):
        """After the stops: the test copies' ds.exe still running, {'ok': none left (False when Windows could not be asked), 'running': [...]}.
        Nothing is killed here; a copy that is still up is a failed run."""
        import winproc
        out = self.game_processes()
        if out is None: return {'ok': False, 'running': None, 'error': 'process query failed'}
        left = [(pid, path) for pid, path in out if winproc.in_lab(path)]
        return {'ok': not left, 'running': left[:4]}
