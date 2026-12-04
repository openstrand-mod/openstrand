"""Dashboard over real loopback sockets: assets, signed owner/token reads, limits and trace secrecy."""
import http.client
import json
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time

exe = str(Path(sys.argv[1]).resolve())


import os as _os, sys as _sys; _sys.path.insert(0, _os.path.join(_os.path.dirname(_os.path.abspath(__file__)), '..', 'tools'))
import testports as _testports  # race-free ports (tools/testports.py)
def port():
    return _testports.free_port()


with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    key = root / 'owner.key'
    pub = subprocess.check_output([exe, 'keygen', '--out', str(key)], text=True).strip()
    p = port()
    trace = root / 'trace.log'
    log = (root / 'server.log').open('w')
    server = subprocess.Popen([exe, '--port', str(p), '--prefix', 'group', '--owner', pub,
                               '--trace', str(trace), '--limit-loopback', '--ip-rate', '20', '--ip-burst', '100',
                               '--ip-strikes', '0', '--relay-port', str(p)], stdout=log, stderr=log)

    def request(path, token='', method='GET', headers=None):
        h = dict(headers or {})
        if token:
            h['X-Coop-Token'] = token
        c = http.client.HTTPConnection('127.0.0.1', p, timeout=5)
        try:
            c.request(method, path, headers=h)
            r = c.getresponse()
            return r.status, dict(r.getheaders()), r.read().decode()
        finally:
            c.close()

    def call(*args):
        return subprocess.run([exe, 'call', '--key', str(key), '--port', str(p), '--prefix', 'group', *args],
                              capture_output=True, text=True, check=True).stdout

    try:
        for _ in range(100):
            try:
                if request('/group/coop/policy')[0] == 200:
                    break
            except OSError:
                time.sleep(.05)
        else:
            raise AssertionError('dashboard server did not start')
        status, headers, html = request('/group/dashboard')
        assert status == 200 and headers['Content-Type'].startswith('text/html')
        assert headers['Cache-Control'] == 'no-store' and headers['X-Content-Type-Options'] == 'nosniff'
        assert 'frame-ancestors' in headers['Content-Security-Policy'] and headers['Referrer-Policy'] == 'no-referrer'
        assert './dashboard.js' in html and 'https://' not in html
        assert 'Group story' in html
        assert request('/dashboard')[0] == 404
        status, headers, script = request('/group/dashboard.js')
        assert status == 200 and headers['Content-Type'].startswith('text/javascript')
        assert 'innerHTML' not in script and 'localStorage' not in script
        assert 'coop/story-state' in script
        assert './dashboard-editor.js' in html
        status, headers, editor = request('/group/dashboard-editor.js')
        assert status == 200 and headers['Content-Type'].startswith('text/javascript')
        assert 'JobEditorCore' in editor and 'innerHTML' not in editor and 'localStorage' not in editor and 'https://' not in editor
        assert request('/group/coop/dashboard')[0] == 403
        token = json.loads(call('POST', 'dashboard-token'))['token']
        status, headers, body = request('/group/coop/dashboard', token)
        assert status == 200
        d = json.loads(body)
        assert d['players'] == [] and d['health']['connections'] >= 1
        # The group story section's own call: the browser token reads it, an anonymous request does not.
        status, _, body = request('/group/coop/story-state', token)
        assert status == 200
        story = json.loads(body)
        assert story['format'] == 1 and story['source'] == 'server' and story['orders'] == []
        assert request('/group/coop/story-state')[0] == 403
        # Wait for the relay thread's health snapshot.
        time.sleep(.3)
        d = json.loads(request('/group/coop/dashboard', token)[2])
        assert d['health']['relay']['enabled'] and d['health']['relay']['players'] == 0
        assert request('/group/coop/dashboard', token, 'POST')[0] != 200
        # The public key alone is no password: an unsigned key header is refused before any data.
        status, _, body = request('/group/coop/dashboard', headers={'X-Coop-Key': pub})
        assert status in (401, 403) and 'structures' not in body
        # The job editor publishes with the browser token: a job through the real server, the answer is the job's id.
        job = {'format': 1, 'name': 'Browser job', 'start': {'at': [0, 0, 0]},
               'stages': [{'id': 's1', 'objectives': [{'reach': ['c1']}]}], 'checkpoints': [{'id': 'c1', 'at': [30, 0, 5]}]}
        c = http.client.HTTPConnection('127.0.0.1', p, timeout=5)
        c.request('POST', '/group/coop/job-publish', json.dumps({'job': job}), {'X-Coop-Token': token, 'Content-Type': 'application/json'})
        r = c.getresponse()
        answer = json.loads(r.read())
        c.close()
        assert r.status == 200 and len(answer['id']) == 12 and answer['version'] == 1, answer
        status, _, body = request('/group/coop/job?id=' + answer['id'])
        assert status == 200 and json.loads(body)['job']['name'] == 'Browser job' and json.loads(body)['paste'].startswith('DSJ1-')
        c = http.client.HTTPConnection('127.0.0.1', p, timeout=5)
        c.request('POST', '/group/coop/job-like', json.dumps({'id': answer['id']}), {'X-Coop-Token': token, 'Content-Type': 'application/json'})
        assert c.getresponse().status == 403
        c.close()
        call('POST', 'owner/policy', '{"set":["dashboard=off"]}')
        assert request('/group/coop/dashboard', token)[0] == 403
        assert request('/group/coop/story-state', token)[0] == 403
        c = http.client.HTTPConnection('127.0.0.1', p, timeout=5)
        c.request('POST', '/group/coop/job-publish', json.dumps({'job': dict(job, name='Again')}), {'X-Coop-Token': token, 'Content-Type': 'application/json'})
        assert c.getresponse().status == 403   # the dashboard rule off ends the token's use for jobs too
        c.close()
        # Both the shell and data use the server's existing address bucket.
        codes = [request('/group/dashboard')[0] for _ in range(160)]
        assert 429 in codes
        trace_text = trace.read_text()
        assert token not in trace_text and '<pass>' in trace_text
        print('dashboard sockets: access, assets, health, trace secrecy, rate limits passed')
    finally:
        server.terminate()
        server.wait(timeout=10)
        log.close()
