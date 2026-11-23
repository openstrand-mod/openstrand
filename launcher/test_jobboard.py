"""Jobs tab core against a disposable OpenStrand server over real sockets. No game clients."""
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path

helper, server = sys.argv[1:]
with tempfile.TemporaryDirectory(prefix='launcher-jobboard-') as directory:
    with socket.socket() as sock:
        sock.bind(('127.0.0.1', 0))
        port = sock.getsockname()[1]
    with open(Path(directory) / 'server.log', 'w+') as log:
        process = subprocess.Popen([server, '--bind', '127.0.0.1', '--port', str(port),
                                    '--prefix', 'group', '--data', str(Path(directory) / 'world.json'),
                                    '--policy', 'friends'], stdout=log, stderr=subprocess.STDOUT)
        try:
            deadline = time.monotonic() + 15
            while time.monotonic() < deadline:
                if process.poll() is not None:
                    raise RuntimeError('job board server exited before readiness')
                try:
                    with socket.create_connection(('127.0.0.1', port), timeout=.2):
                        break
                except OSError:
                    time.sleep(.05)
            else:
                raise RuntimeError('job board server did not listen')
            subprocess.run([helper, str(port)], check=True, timeout=45)
        finally:
            process.terminate()
            try:
                process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()
