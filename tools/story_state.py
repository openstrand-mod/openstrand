#!/usr/bin/env python3
"""The group story state (docs/design/group-story-state.md) without a game: record a server's documents to a JSON Lines
file, or serve a recorded or hand-written file at GET /coop/story-state as a server would, so a display can be built and
tested against known states.

  story_state.py serve FILE [--port 8790] [--loop]     frames in time from the first request on; the last one holds
                                                       (--loop: starts again); ?since=VERSION as the server answers it
  story_state.py record URL TOKEN FILE [--seconds 60]  URL: the server's base (http://HOST:PORT/PREFIX); TOKEN: a dashboard or
                                                       notice token; one frame per changed document, polled every second

A frame is one line {"t":MS,"state":DOCUMENT}, t the milliseconds since the first frame; empty lines and lines starting
with # are skipped. The mod shows the same files in the game (puppet.storyview "replay FILE").
"""
import argparse
import http.server
import json
from pathlib import Path
import sys
import time
import urllib.parse
import urllib.request

FORMAT = 1


def frames(text):
    """The frames of a JSON Lines text (as storystate.h frames(): format 1, t never going back)."""
    out, last = [], 0
    for n, line in enumerate(text.splitlines(), 1):
        line = line.strip()
        if not line or line.startswith('#'):
            continue
        try:
            v = json.loads(line)
        except ValueError as e:
            raise ValueError('line %d: %s' % (n, e))
        if not isinstance(v, dict) or not isinstance(v.get('t'), int) or v['t'] < 0 or not isinstance(v.get('state'), dict):
            raise ValueError('line %d: a frame is {"t":MS,"state":{...}}' % n)
        if v['state'].get('format') != FORMAT:
            raise ValueError('line %d: state format is not %d' % (n, FORMAT))
        if v['t'] < last:
            raise ValueError('line %d: t goes back' % n)
        last = v['t']
        out.append((v['t'], v['state']))
    if not out:
        raise ValueError('no frames')
    return out


def frame_at(fs, elapsed, loop=False):
    """The index of the frame shown `elapsed` ms after the start."""
    if loop and fs[-1][0] > 0:
        elapsed %= fs[-1][0] + 1000
    i = 0
    while i + 1 < len(fs) and fs[i + 1][0] <= elapsed:
        i += 1
    return i


def answer(fs, elapsed, since='', loop=False):
    """What GET /coop/story-state answers: the document with version and changed, or only the version while unchanged."""
    i = frame_at(fs, elapsed, loop)
    version = 'replay-%d' % i
    if since == version:
        return {'format': FORMAT, 'version': version, 'revision': fs[i][1].get('revision', i), 'changed': False, 'wait_ms': 1000}
    doc = dict(fs[i][1])
    doc.update(version=version, changed=True, wait_ms=1000)
    doc.setdefault('source', 'replay')
    return doc


def serve(fs, port, loop=False, ready=None):
    start = []

    class Handler(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            url = urllib.parse.urlsplit(self.path)
            if not url.path.endswith('/coop/story-state'):
                self.send_error(404)
                return
            if not start:
                start.append(time.monotonic())
            since = urllib.parse.parse_qs(url.query).get('since', [''])[0]
            body = json.dumps(answer(fs, int((time.monotonic() - start[0]) * 1000), since, loop)).encode()
            self.send_response(200)
            self.send_header('Content-Type', 'application/json')
            self.send_header('Content-Length', str(len(body)))
            self.send_header('Access-Control-Allow-Origin', '*')   # a page opened from a file may read it
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, *args):
            pass

    server = http.server.ThreadingHTTPServer(('127.0.0.1', port), Handler)
    if ready:
        ready(server)
    print('story state replay of %d frame(s) at http://127.0.0.1:%d/coop/story-state' % (len(fs), server.server_address[1]), flush=True)
    server.serve_forever()


def record(url, token, path, seconds, read=None, sleep=time.sleep, clock=time.monotonic):
    """Polls the server once a second for `seconds`; writes a frame whenever the version changes. Returns the frame count."""
    def get(since):
        q = '/coop/story-state' + ('?since=' + urllib.parse.quote(since) if since else '')
        req = urllib.request.Request(url.rstrip('/') + q, headers={'X-Coop-Token': token})
        with urllib.request.urlopen(req, timeout=10) as r:
            return json.loads(r.read())
    read = read or get
    start, version, n = clock(), '', 0
    with open(path, 'w', encoding='utf-8') as out:
        out.write('# recorded from %s\n' % urllib.parse.urlsplit(url).path)
        while True:
            doc = read(version)
            if doc.get('changed', True):
                version = doc.get('version', '')
                state = {k: v for k, v in doc.items() if k not in ('version', 'changed', 'wait_ms')}
                out.write(json.dumps({'t': int((clock() - start) * 1000), 'state': state}, separators=(',', ':')) + '\n')
                out.flush()
                n += 1
            if clock() - start >= seconds:
                return n
            sleep(1)


def main(argv):
    p = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    sub = p.add_subparsers(dest='what', required=True)
    s = sub.add_parser('serve')
    s.add_argument('file')
    s.add_argument('--port', type=int, default=8790)
    s.add_argument('--loop', action='store_true')
    r = sub.add_parser('record')
    r.add_argument('url')
    r.add_argument('token')
    r.add_argument('file')
    r.add_argument('--seconds', type=float, default=60)
    a = p.parse_args(argv)
    if a.what == 'serve':
        try:
            fs = frames(Path(a.file).read_text(encoding='utf-8'))
        except (OSError, ValueError) as e:
            sys.exit('story_state.py: %s' % e)
        serve(fs, a.port, a.loop)
    else:
        print('%d frame(s) written' % record(a.url, a.token, a.file, a.seconds))


if __name__ == '__main__':
    main(sys.argv[1:])
