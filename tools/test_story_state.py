#!/usr/bin/env python3
"""story_state.py without a game or a server: the frames of a JSON Lines file (the same rules as storystate.h), what the
replay server answers in time and for ?since=, over real HTTP, and a recording read back as frames."""
import json
from pathlib import Path
import sys
import tempfile
import threading
import urllib.request

sys.path.insert(0, str(Path(__file__).resolve().parent))
import story_state as ss  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]


def oracle(ok, what):
    if not ok:
        raise AssertionError('story_state oracle: ' + str(what))


def doc(revision, code):
    return {'format': 1, 'source': 'mod', 'revision': revision, 'orders': [], 'decisions': [],
            'blockers': [{'code': code, 'mission': None, 'detail': {}}], 'options': []}


TEXT = '# two frames\n' + json.dumps({'t': 0, 'state': doc(1, 'loading')}) + '\n\n' + json.dumps({'t': 1500, 'state': doc(2, 'cutscene')}) + '\n'


def checks():
    fs = ss.frames(TEXT)
    oracle(len(fs) == 2 and fs[1][0] == 1500, 'two frames')
    for bad in ('{"t":0,"state":{"format":2}}', '{"t":5,"state":{"format":1}}\n{"t":4,"state":{"format":1}}', '{"state":{"format":1}}', '', 'nope'):
        try:
            ss.frames(bad)
        except ValueError:
            continue
        raise AssertionError('story_state oracle: accepted ' + repr(bad))
    oracle([ss.frame_at(fs, t) for t in (0, 1499, 1500, 99999)] == [0, 0, 1, 1], 'frames in time, the last one holds')
    oracle(ss.frame_at(fs, 2600, loop=True) == 0, 'a loop starts again')
    first = ss.answer(fs, 10)
    oracle(first['changed'] and first['version'] == 'replay-0' and first['blockers'][0]['code'] == 'loading', first)
    same = ss.answer(fs, 900, 'replay-0')
    oracle(same['changed'] is False and 'blockers' not in same, ('unchanged since', same))
    oracle(ss.answer(fs, 1600, 'replay-0')['changed'], 'a new frame is a change')
    # Over HTTP, and a recording of it read back.
    box = []
    t = threading.Thread(target=ss.serve, args=(fs, 0), kwargs={'ready': box.append}, daemon=True)
    t.start()
    while not box:
        pass
    port = box[0].server_address[1]
    with urllib.request.urlopen('http://127.0.0.1:%d/x/coop/story-state' % port, timeout=5) as r:
        oracle(json.loads(r.read())['revision'] == 1, 'served')
    clock = [0.0]
    with tempfile.TemporaryDirectory() as folder:
        out = Path(folder) / 'rec.jsonl'
        reads = []

        def read(since):
            reads.append(since)
            return ss.answer(fs, int(clock[0] * 1000), since)

        def sleep(s):
            clock[0] += s
        n = ss.record('http://127.0.0.1:%d/x' % port, 'token', out, 3, read=read, sleep=sleep, clock=lambda: clock[0])
        back = ss.frames(out.read_text())
        oracle(n == 2 and [f[1]['revision'] for f in back] == [1, 2] and back[1][0] == 2000, ('recorded', n, back))
        oracle(reads[:2] == ['', 'replay-0'] and 'version' not in back[0][1], ('since sent, version not stored', reads))
        oracle('token' not in out.read_text(), 'no token in the recording')
    box[0].shutdown()
    # The goldens of the C++ test are valid frames' states.
    for g in sorted((ROOT / 'world' / 'testdata' / 'storystate').glob('*.json')):
        ss.frames(json.dumps({'t': 0, 'state': json.loads(g.read_text())}))


def main():
    checks()
    print('story_state tool: frames, replay answers, HTTP and recording hold')


if __name__ == '__main__':
    main()
