#!/usr/bin/env python3
"""Public servers list over real sockets: a running openstrand-directory, an openstrand-server that publishes to it, and
the launcher core's own fetch, validation, ping and join (publiclist_test --socket). Then the server stops: its listing
stays (the directory expires it after 180 s) but the launcher's ping finds no answer, so it is not offered."""
import json
import pathlib
import subprocess
import sys
import tempfile
import time
import urllib.request

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / 'tools'))
import testports


def get(port, path):
    with urllib.request.urlopen(f'http://127.0.0.1:{port}{path}', timeout=5) as reply:
        return reply.status, reply.read()


def wait_for(predicate, seconds=20):
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        try:
            result = predicate()
            if result:
                return result
        except (OSError, ValueError):
            pass
        time.sleep(.05)
    raise AssertionError('service did not become ready')


def main():
    test, directory, server = (str(pathlib.Path(p).resolve()) for p in sys.argv[1:4])
    directory_port, server_port = testports.free_port(), testports.free_port()
    processes = []
    try:
        with tempfile.TemporaryDirectory() as temp:
            work = pathlib.Path(temp)
            key = work / 'owner.key'
            pub = subprocess.check_output([server, 'keygen', '--out', str(key)], text=True).strip()
            log = work / 'process-output.txt'
            with log.open('w') as output:
                processes.append(subprocess.Popen([directory, '--port', str(directory_port), '--allow-loopback'], stdout=output, stderr=output))
                wait_for(lambda: get(directory_port, '/v1/info')[0] == 200)
                processes.append(subprocess.Popen([server, '--port', str(server_port), '--relay-port', str(server_port), '--owner', pub,
                    '--name', 'Socket test', '--policy', 'public', '--policy-set', 'identity=keys', '--prefix', 'published',
                    '--directory-url', f'http://127.0.0.1:{directory_port}', '--directory-key', str(key),
                    '--directory-address', '127.0.0.1', '--directory-region', 'Test', '--directory-version', 'test-build'],
                    stdout=output, stderr=output))
                try:
                    wait_for(lambda: json.loads(get(directory_port, '/v1/servers')[1])['servers'])
                except AssertionError:
                    raise AssertionError('the server never listed itself; process output:\n' + log.read_text())
                args = [test, '--socket', str(directory_port), str(server_port)]
                up = subprocess.run(args + ['up'], capture_output=True, text=True, timeout=60)
                print(up.stdout + up.stderr, end='')
                assert up.returncode == 0, 'launcher core against the live directory and server failed'
                processes[1].terminate()
                processes[1].wait(timeout=10)
                down = subprocess.run(args + ['down'], capture_output=True, text=True, timeout=60)
                print(down.stdout + down.stderr, end='')
                assert down.returncode == 0, 'launcher core against a stopped server failed'
    finally:
        for process in processes:
            if process.poll() is None:
                process.terminate()
                process.wait(timeout=10)
    print('public servers list socket integration passed')


if __name__ == '__main__':
    main()
