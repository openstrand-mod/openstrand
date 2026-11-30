"""Story checkpoint transfer and restart through a real server's sockets, without game clients."""
import http.client
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / 'tools'))
from testports import free_port

server, client = map(lambda x: str(Path(x).resolve()), sys.argv[1:])
owner = subprocess.check_output([client, '--owner-public'], text=True).strip()
with tempfile.TemporaryDirectory(prefix='story-save-socket-') as folder:
    root = Path(folder)
    for mode in ('--socket', '--socket-read'):
        port = free_port()
        process = subprocess.Popen([server, '--port', str(port), '--data', str(root / 'world.json'),
                                    '--owner', owner, '--prefix', 'secret', '--no-ip-limits',
                                    '--trace', str(root / 'trace.txt'), '--log', str(root / 'events.txt')],
                                   stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        try:
            for _ in range(100):
                assert process.poll() is None, process.communicate()
                try:
                    with socket.create_connection(('127.0.0.1', port), timeout=0.1):
                        break
                except OSError:
                    time.sleep(0.05)
            else:
                raise AssertionError('server did not listen')
            # A path without the group key has no listing; a player of the group asking before the first game start has.
            for path, status in (('/coop/story-save?player=guest', 404),
                                 ('/secret/coop/story-save?player=guest', 200)):
                connection = http.client.HTTPConnection('127.0.0.1', port, timeout=3)
                connection.request('GET', path)
                reply = connection.getresponse()
                assert reply.status == status, (path, reply.status, reply.read())
                reply.read()
                connection.close()
            subprocess.run([client, mode, str(port)], check=True, timeout=60)
            assert (root / 'world.json.story-save').is_file()
        finally:
            process.terminate()
            output, errors = process.communicate(timeout=10)
        trace = (root / 'trace.txt').read_text()
        assert '/coop/story-save' not in trace and '/coop/owner/story-save' not in trace, 'story transfer in trace'
        assert 'Order No.' not in output + errors + trace + (root / 'events.txt').read_text(), 'checkpoint title in logs'
print('story save socket oracle: transfer, restart, removal and trace privacy passed')
