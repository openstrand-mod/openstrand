"""Jobs through the real HTTP server, with independent Python DSR1/DJT1 encoders and digest reading.
No game clients. Run only this feature: python3 test_jobs.py build/openstrand-server.
"""
import hashlib
import http.client
import json
from pathlib import Path
import socket
import struct
import subprocess
import sys
import tempfile
import time
import os as _os
sys.path.insert(0, _os.path.join(_os.path.dirname(_os.path.abspath(__file__)), '..', 'tools'))
import testports as _testports  # race-free ports (tools/testports.py)
from test_challenges import base32, route


def main(executable):
    with tempfile.TemporaryDirectory() as folder:
        root = Path(folder)
        data, trace, log = root/'world.json', root/'trace.log', root/'server.log'
        port = _testports.free_port()
        key = root/'owner.key'
        owner = subprocess.check_output([executable, 'keygen', '--out', str(key)], text=True).strip()
        server = None

        def call(method, path, body=None, token='', header='X-Coop-Job-Token'):
            connection = http.client.HTTPConnection('127.0.0.1', port, timeout=5)
            try:
                headers = {'Content-Type': 'application/json'}
                if token:
                    headers[header] = token
                connection.request(method, '/group/coop/'+path,
                                   None if body is None else json.dumps(body), headers)
                result = connection.getresponse()
                return result.status, json.loads(result.read())
            finally:
                connection.close()

        def signed(method, path, body=None):
            args = [executable, 'call', '--key', str(key), '--port', str(port), '--prefix', 'group', method, path]
            if body is not None:
                args.append(json.dumps(body, separators=(',', ':')))
            return json.loads(subprocess.check_output(args, text=True))

        def start():
            nonlocal server
            output = log.open('a')
            server = subprocess.Popen([executable, '--port', str(port), '--prefix', 'group', '--data', str(data),
                                       '--owner', owner, '--trace', str(trace)], stdout=output, stderr=output)
            output.close()
            for _ in range(100):
                try:
                    if call('GET', 'policy')[0] == 200:
                        return
                except OSError:
                    pass
                if server.poll() is not None:
                    raise AssertionError(log.read_text())
                time.sleep(.05)
            raise AssertionError('server did not start')

        def stop():
            if server is not None and server.poll() is None:
                server.terminate()
                try:
                    server.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    server.kill()
                    server.wait()

        try:
            start()
            status, notice = call('POST', 'notice-token', {'player': 'ann'})
            assert status == 200, notice
            status, read_only = call('POST', 'job-token', {'player': 'ann'})
            assert status == 200 and read_only['publish'] is False, (status, read_only)
            doc = {'format': 1, 'name': 'Socket line', 'start': {'at': [0, 0, 0], 'radius': 2, 'countdown': False},
                   'route': {'points': route('Line', [(0, 0, 0), (40, 0, 0)])[0], 'width': 10, 'must_follow': True},
                   'stages': [{'id': 's1', 'objectives': [{'follow': True}]}],
                   'finish': {'at': [40, 0, 0], 'radius': 2},
                   'restrictions': [{'rule': 'no_vehicles', 'on': 'fail'}]}
            assert call('POST', 'job-publish', {'job': doc}, notice['token'])[0] == 403
            assert call('POST', 'job-publish', {'job': doc}, read_only['token'])[0] == 403
            status, credential = call('POST', 'job-token', {'player': 'ann', 'publish': True})
            assert status == 200, credential
            token = credential['token']
            status, pub = call('POST', 'job-publish', {'job': doc}, token)
            assert status == 200, (status, pub)
            status, fetched = call('GET', f"job?id={pub['id']}")
            assert status == 200 and fetched['digest'] == pub['digest'], fetched
            canonical = fetched['job']
            rules = {k: v for k, v in canonical.items() if k not in {'name', 'text', 'author', 'forked_from', 'version'}}
            digest = hashlib.sha512(json.dumps(rules, separators=(',', ':'), ensure_ascii=False).encode()).hexdigest()[:32]
            assert digest == pub['digest'], (digest, pub)
            status, listing = call('GET', 'jobs?sort=near&x=0&z=0&mode=race&search=Socket')
            assert status == 200 and listing['jobs'][0]['name'] == 'Socket line', listing
            assert call('POST', 'job-publish', {'job': doc}, token)[0] == 429
            assert call('POST', 'job-like', {'id': pub['id']}, token)[0] == 200
            status, liked = call('POST', 'job-like', {'id': pub['id']}, token)
            assert status == 200 and liked['likes'] == 1, liked
            assert listing['policy'] == {'jobs': 'everyone', 'job_actions': 'boss', 'job_saves': 'off',
                                         'job_fallback': 'off', 'job_board': 'on', 'hostile': 'off'}, listing
            assert fetched['paste'].startswith('DSJ1-') and fetched['tier'] == 'message' and fetched['traps'] == []
            status, run = call('POST', 'job-run-start', dict(pub, mode='race', team=0), token)
            assert status == 200, (status, run)
            event = {'seq': 1, 'kind': 'started', 'arg': 0, 'ms': 0}
            assert call('POST', 'job-run-event', {'run': run['run'], 'events': [event]}, token)[0] == 200
            assert call('POST', 'job-run-event', {'run': run['run'], 'events': []}, token)[0] == 429
            # DJT1: no game's encoder involved. All offsets and dimensions are explicit.
            points = [(0, 0), (1000, 4), (2000, 10), (3000, 20), (4000, 30), (5000, 40)]
            binary = struct.pack('<IIH', int(digest[:8], 16) or 1, 4000, len(points))
            for ms, x in points:
                binary += struct.pack('<IiihB', ms//100, x*2, 0, 0, 0)
            track = 'DJT1-'+base32(binary)
            result = {'run': run['run'], 'outcome': 'finished', 'ms': 4000, 'events': [], 'track': track}
            # A result sooner than the server's clock allows is refused, and that ends the run.
            assert call('POST', 'job-run-result', result, token)[0] == 403
            assert call('POST', 'job-run-result', result, token)[0] == 409
            status, runs = call('GET', 'job-runs', token=token)
            assert runs['runs'][0]['verdict'] == 'refused' and runs['runs'][0]['reason'], runs
            assert call('POST', 'job-run-start', dict(pub, mode='race', team=0), token)[0] == 429   # one start every 5 s
            time.sleep(5.05)
            status, run = call('POST', 'job-run-start', dict(pub, mode='race', team=0), token)
            assert status == 200, (status, run)
            result['run'] = run['run']
            time.sleep(5.05)
            status, finished = call('POST', 'job-run-result', result, token)
            assert status == 200 and finished['verdict'] == 'track-only' and finished['place'] == 1, (status, finished)
            assert call('POST', 'job-run-result', result, token)[0] == 409
            assert call('GET', 'job-runs?player=bob', token=token)[0] == 403
            assert [r['outcome'] for r in call('GET', 'job-runs?player=ann', token=token)[1]['runs']] == ['finished', 'finished']
            browser = signed('POST', 'dashboard-token')['token']
            status, dashboard = call('GET', 'dashboard', token=browser, header='X-Coop-Token')
            assert status == 200 and dashboard['jobs'][0]['name'] == 'Socket line', dashboard
            assert 'ed25519-' not in json.dumps(dashboard['jobs'])
            assert token not in trace.read_text() and read_only['token'] not in trace.read_text()
            # Owner policy and signed publishing use the same live API.
            signed('POST', 'owner/policy', {'set': ['job_board=off', 'job_actions=enemies']})
            assert call('GET', f"job-board?id={pub['id']}")[1]['board'] == []
            stop()
            saved = json.loads(data.read_text())
            assert saved['jobs']['format'] == 1 and saved['jobs']['entries'][0]['runs'] == 1
            assert token not in json.dumps(saved['jobs'])
            start()
            assert call('GET', 'job-runs?player=ann', token=token)[0] == 200
            assert call('GET', f"job?id={pub['id']}")[1]['digest'] == digest
            signed('POST', 'owner/policy', {'set': ['job_board=on']})
            assert call('GET', f"job-board?id={pub['id']}")[1]['board'][0]['ms'] == 4000
            assert call('POST', 'job-remove', {'id': pub['id']}, token)[0] == 200
            assert call('GET', 'jobs')[1]['jobs'] == []
        finally:
            stop()
    print('jobs HTTP: scope, publish, independent digest/track replay, timing, board, dashboard, trace and restart passed')


if __name__ == '__main__':
    main(str(Path(sys.argv[1]).resolve()))
