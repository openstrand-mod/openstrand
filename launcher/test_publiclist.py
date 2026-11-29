#!/usr/bin/env python3
"""Public servers list over real sockets: a running openstrand-directory, an openstrand-server that publishes to it, and
the launcher core's own fetch, validation, ping and join (publiclist_test --socket). Then two more servers (two in one
region, one in another) and the quick join (publiclist_test --place): it must join the server the directory places.
Then the first server stops: its listing stays (the directory expires it after 180 s) but the launcher's ping finds no
answer, so it is not offered, and a quick join that is placed on it is refused."""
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
    directory_port = testports.free_port()
    processes = []

    def run(args, what):
        done = subprocess.run([test] + args, capture_output=True, text=True, timeout=60)
        print(done.stdout + done.stderr, end='')
        assert done.returncode == 0, what + ' failed'

    try:
        with tempfile.TemporaryDirectory() as temp:
            work = pathlib.Path(temp)
            log = work / 'process-output.txt'
            with log.open('w') as output:
                processes.append(subprocess.Popen([directory, '--port', str(directory_port), '--allow-loopback'], stdout=output, stderr=output))
                wait_for(lambda: get(directory_port, '/v1/info')[0] == 200)

                def start(name, region):
                    port = testports.free_port()
                    key = work / (name.replace(' ', '-') + '.key')
                    pub = subprocess.check_output([server, 'keygen', '--out', str(key)], text=True).strip()
                    process = subprocess.Popen([server, '--port', str(port), '--relay-port', str(port), '--owner', pub,
                        '--name', name, '--policy', 'public', '--policy-set', 'identity=keys', '--prefix', 'published',
                        '--directory-url', f'http://127.0.0.1:{directory_port}', '--directory-key', str(key),
                        '--directory-address', '127.0.0.1', '--directory-region', region, '--directory-version', 'test-build'],
                        stdout=output, stderr=output)
                    processes.append(process)
                    return process, port

                def listed(count):
                    rows = json.loads(get(directory_port, '/v1/servers')[1])['servers']
                    return {r['name']: r['server_id'] for r in rows} if len(rows) >= count else None

                first, first_port = start('Socket test', 'Test')
                try:
                    wait_for(lambda: listed(1))
                except AssertionError:
                    raise AssertionError('the server never listed itself; process output:\n' + log.read_text())
                run(['--socket', str(directory_port), str(first_port), 'up'], 'launcher core against the live directory and server')

                # Two servers in one region and one elsewhere: the quick join takes the server the directory places.
                spare, spare_port = start('Socket spare', 'Test')
                start('Socket other', 'Elsewhere')
                try:
                    ids = wait_for(lambda: listed(3))
                except AssertionError:
                    raise AssertionError('the servers never listed themselves; process output:\n' + log.read_text())
                # Both Test servers are empty and equally large: the lowest server id wins the tie.
                placed = min(ids['Socket test'], ids['Socket spare'])
                run(['--place', str(directory_port), 'Test', 'test-build', placed], 'quick join in a region of two servers')
                run(['--place', str(directory_port), 'Elsewhere', 'test-build', ids['Socket other']], 'quick join in the other region')
                run(['--place', str(directory_port), 'Test', 'another-build', 'none'], 'quick join for a version nobody runs')
                run(['--place', str(directory_port), 'Nowhere', 'test-build', 'none'], 'quick join in a region nobody listed')

                # Stop the server the directory placed. The directory still lists it, and still holds this peer on it:
                # the launcher's own ping must refuse it, for the list and for the quick join.
                stopped, stopped_port = (first, first_port) if placed == ids['Socket test'] else (spare, spare_port)
                stopped.terminate()
                stopped.wait(timeout=10)
                run(['--socket', str(directory_port), str(stopped_port), 'down'], 'launcher core against a stopped server')
                run(['--place', str(directory_port), 'Test', 'test-build', 'dead'], 'quick join placed on a stopped server')
    finally:
        for process in processes:
            if process.poll() is None:
                process.terminate()
                process.wait(timeout=10)
    print('public servers list socket integration passed')


if __name__ == '__main__':
    main()
