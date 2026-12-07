"""Jobs tab core against a disposable OpenStrand server over real sockets. No game clients."""
import subprocess
import sys
import tempfile
from pathlib import Path

import os as _os
sys.path.insert(0, _os.path.join(_os.path.dirname(_os.path.abspath(__file__)), '..', 'tools'))
import servertest  # tools/servertest.py: race-free ports (tools/testports.py), the server's start-up and its calls

helper, server = sys.argv[1:]
with tempfile.TemporaryDirectory(prefix='launcher-jobboard-') as directory:
    port = servertest.free_port()
    with open(Path(directory) / 'server.log', 'w+') as log:
        process = servertest.start(server, '--bind', '127.0.0.1', '--port', str(port),
                                   '--prefix', 'group', '--data', str(Path(directory) / 'world.json'),
                                   '--policy', 'friends', stdout=log, port=port)
        try:
            subprocess.run([helper, str(port)], check=True, timeout=45)
        finally:
            process.terminate()
            try:
                process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()
