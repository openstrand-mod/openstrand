#!/usr/bin/env python3
"""Game-free integration: real directory, publisher, answer challenge and captured signed requests."""
import http.server
import json
import pathlib
import subprocess
import sys
import tempfile
import threading
import time
import urllib.error
import urllib.request

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / 'tools'))
import testports


def call(port, path, body=None, headers=None):
    request = urllib.request.Request(f'http://127.0.0.1:{port}{path}', body, headers or {})
    try:
        with urllib.request.urlopen(request, timeout=5) as reply:
            return reply.status, reply.read()
    except urllib.error.HTTPError as error:
        return error.code, error.read()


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
    directory, server = map(lambda p: str(pathlib.Path(p).resolve()), sys.argv[1:])
    directory_port, server_port, proxy_port = (testports.free_port() for _ in range(3))
    captured = []

    class Proxy(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            status, body = call(directory_port, self.path)
            self.send_response(status)
            self.send_header('Content-Length', str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def do_POST(self):
            body = self.rfile.read(int(self.headers['Content-Length']))
            headers = {key: value for key, value in self.headers.items() if key.lower().startswith('x-coop-')}
            status, reply = call(directory_port, self.path, body, headers)
            captured.append((body, headers, status))
            self.send_response(status)
            self.send_header('Content-Length', str(len(reply)))
            self.end_headers()
            self.wfile.write(reply)

        def log_message(self, *_args):
            pass

    processes = []
    proxy = http.server.ThreadingHTTPServer(('127.0.0.1', proxy_port), Proxy)
    threading.Thread(target=proxy.serve_forever, daemon=True).start()
    try:
        with tempfile.TemporaryDirectory() as temp:
            work = pathlib.Path(temp)
            key = work / 'owner.key'
            pub = subprocess.check_output([server, 'keygen', '--out', str(key)], text=True).strip()
            assert subprocess.check_output([server, 'pubkey', '--key', str(key)], text=True).strip() == pub
            log = work / 'process-output.txt'
            with log.open('w') as output:
                processes.append(subprocess.Popen([directory, '--port', str(directory_port), '--allow-loopback',
                    '--site', str(pathlib.Path(__file__).resolve().parent / 'site')], stdout=output, stderr=output))
                wait_for(lambda: call(directory_port, '/v1/info')[0] == 200)
                assert b'OpenStrand servers' in call(directory_port, '/')[1]
                assert call(directory_port, '/../protocol.cpp')[0] == 404
                args = [server, '--port', str(server_port), '--relay-port', str(server_port), '--owner', pub,
                    '--name', 'Socket test', '--policy', 'public', '--policy-set', 'identity=keys', '--prefix', 'published',
                    '--directory-url', f'http://127.0.0.1:{proxy_port}', '--directory-key', str(key),
                    '--directory-address', '127.0.0.1', '--directory-region', 'Test', '--directory-version', 'test-build']
                processes.append(subprocess.Popen(args, stdout=output, stderr=output))
                try:
                    wait_for(lambda: captured)
                except AssertionError:
                    raise AssertionError('no heartbeat reached the directory; process output:\n' + log.read_text())
                body, headers, status = captured[0]
                assert status == 200, log.read_text()
                rows = json.loads(call(directory_port, '/v1/servers')[1])['servers']
                assert len(rows) == 1 and rows[0]['owner_key'] == pub
                assert rows[0]['players'] == 0 and rows[0]['prefix'] == 'published'
                assert rows[0]['relay_port'] == server_port
                assert call(directory_port, '/v1/heartbeat', body, headers)[0] == 401  # replay
                changed = json.loads(body)
                changed['name'] = 'Tampered'
                assert call(directory_port, '/v1/heartbeat', json.dumps(changed).encode(), headers)[0] == 401
                assert call(directory_port, '/v1/heartbeat', body)[0] == 401
                admin = subprocess.run([server, 'call', '--key', str(key), '--port', str(server_port), '--prefix',
                    'published', 'GET', 'owner/players'], capture_output=True, text=True)
                assert admin.returncode == 0, admin.stderr
                # A valid ordinary 200 response alone must never count as the signed callback proof.
                assert call(server_port, '/published/coop/directory?challenge=' + '0' * 32 + '&digest=' + '0' * 128)[0] == 404
                # Directory instance changes invalidate captured heartbeats after restart.
                processes[0].terminate()
                processes[0].wait(timeout=10)
                processes[0] = subprocess.Popen([directory, '--port', str(directory_port), '--allow-loopback'], stdout=output, stderr=output)
                wait_for(lambda: call(directory_port, '/v1/info')[0] == 200)
                assert call(directory_port, '/v1/heartbeat', body, headers)[0] == 401
                assert not json.loads(call(directory_port, '/v1/servers')[1])['servers']
                # Off by default: no callback endpoint, and no directory connection configured.
                processes[1].terminate()
                processes[1].wait(timeout=10)
                processes[1] = subprocess.Popen([server, '--port', str(server_port)], stdout=output, stderr=output)
                wait_for(lambda: call(server_port, '/coop/policy')[0] == 200)
                assert call(server_port, '/coop/directory?challenge=' + '0' * 32)[0] == 404
                bad = subprocess.run(args[:args.index('--directory-key')] + ['--directory-key', str(work / 'missing.key')], stdout=output, stderr=output)
                assert bad.returncode == 2
    finally:
        proxy.shutdown()
        proxy.server_close()
        for process in processes:
            if process.poll() is None:
                process.terminate()
                process.wait(timeout=10)
    print('directory socket integration passed')


if __name__ == '__main__':
    main()
