#!/usr/bin/env python3
"""Probe of the story resync's game calls (mod/story.h: `story_resync`, `puppet.story`), one copy. Usage: probe_story.py TAG [--steps a,b] [--dry] | --list
The one-copy steps 1 to 5 of the live checklist in mod/README.md, "Story within a session": arming, the save state
read, then the two native calls alone, each once: the game's save request (`save 1`), the pause menu's load (`load N`),
and last the open question, a load of a `manualsave0` whose file changed under the running game.
s0 runs the play setup as host with `"story_resync":"key"` on the Episode 3 baseline (it has a `manualsave0`).
The load steps use what is on disk: `load_auto` loads the autosave the game wrote last (400 + its number; skipped when
the copy has none, so run `save` first); `load_changed` copies another checkpoint of the same account (default: autosave0
of the ep1 baseline, PROBE_STORY_OTHER overrides) over manualsave0/checkpoint.dat inside the copy's own save
tree and sends `load 100`. `module_state` and what the save manager does are unknown: the watch rows are kept as read.
Not automated: saving in a private room or a cutscene (checklist 3, the refusals), the two-copy steps 6 and 7."""
import hashlib, os, re
from pathlib import Path
from probekit import Probe, PLAY, find

STORY = r'^(STORY |PROGRESS |AUTO |POSE )'
OTHER = Path(os.environ.get('PROBE_STORY_OTHER', str(__import__('kitenv').STATE / 'save-baselines' / 'ep1' / 'autosave0' / 'checkpoint.dat')))

def account():
    import savebase
    return Path(savebase.acct('s0'))
def newest_autosave():
    """The autosave folder of s0 whose checkpoint was written last, or None."""
    saves = [d for d in account().glob('autosave*') if re.fullmatch(r'autosave\d+', d.name) and (d / 'checkpoint.dat').is_file()]
    return max(saves, key=lambda d: (d / 'checkpoint.dat').stat().st_mtime, default=None)
def digest(path): return hashlib.sha256(path.read_bytes()).hexdigest()[:16]
def on_disk(p, row):
    """The newest checkpoint a STORY row names, as it is on disk: (folder, size in the row, size of the file)."""
    m = re.search(r'newest=(\S+) size=(\d+)', row or '')
    if not m or p.dry: return None
    f = account() / m.group(1) / 'checkpoint.dat'
    return {'folder': m.group(1), 'row_size': int(m.group(2)), 'file_size': f.stat().st_size if f.is_file() else None}

def arming(p):
    p.from_start('the arming line', r'^STORY ', expect=r'STORY resync on: host, key, key \d+, save armed, load armed, account \d+',
                 bad=r'STORY resync on: .*(save off|load off|account unknown)|STORY (saves|save request|load request) unavailable', stop=True)
def state(p):
    rec, _ = p.command('save state and newest checkpoint', 'puppet.story', ['state', '0'], r'STORY test: state ', bad=r'STORY test: command refused|STORY test: state readable=0', capture=r'^STORY ', stop=True,
                       judge=lambda t: 'ok' if re.search(r'STORY test: state readable=1 in_game=1 requests=0 pending_type=255 ', t) else 'unexpected',
                       expected='readable=1 in_game=1 requests=0 pending_type=255 module_state=<unknown: recorded> newest=<the folder continued from>')
    if rec['lines']: rec['disk'] = on_disk(p, rec['lines'][-1]); p.flush()
def watch(p):
    p.command('watch for 5 s', 'puppet.story', ['watch', '5'], r'STORY watch: porter=', bad=r'STORY test: command refused', capture=r'^STORY ', settle=6)
def save(p):
    p.command('watch for 60 s', 'puppet.story', ['watch', '60'], r'STORY watch: porter=', bad=r'STORY test: command refused', capture=r'^STORY watch', stop=True)
    start = p.end
    rec, _ = p.command("the game's save request", 'puppet.story', ['save', '1'], r'STORY test: asked; after: ', bad=r'STORY test: save not asked|STORY test: command refused', capture=r'^STORY test', kind='native', settle=2,
                       expected='STORY test: asked; after: ... pending_type=4')
    before = find(r'before: .*newest=(\S+) size=(\d+) time=(\d+)', '\n'.join(rec['lines']), probe=p, dry=('<folder>', '0', '0'))
    rows, text = p.observe('the rows from the request on, for 45 s', 45, r'^STORY ', kind='native', offset=start)
    last = rows['lines'][-1] if rows['lines'] else ''
    after = find(r'newest=(\S+) size=(\d+) time=(\d+)', last, probe=p, dry=('<folder>', '0', '0'))
    rows.update(newest_before=before, newest_after=after, newest_changed=bool(before and after and before != after), disk=on_disk(p, last),
                pending_types=sorted(set(re.findall(r'pending_type=(\d+)', text))), requests_seen=sorted(set(re.findall(r'requests=(\d)', text))),
                module_states=sorted(set(re.findall(r'module_state=(\d+)', text)))); p.flush()
def load(p, what, code):
    """watch, then one load request; the rows until the porter is gone and back are kept."""
    p.command('watch for 240 s', 'puppet.story', ['watch', '240'], r'STORY watch: porter=', bad=r'STORY test: command refused', capture=r'^STORY watch', stop=True)
    start = p.end
    p.command(what, 'puppet.story', ['load', code], r'STORY test: load result 2 ', bad=r'STORY test: load result [01] |STORY test: load not asked|STORY test: command refused', capture=r'^STORY test', kind='native', settle=1,
              expected='STORY test: load result 2; after: requests=1 module_state=3')
    p.observe('the world is left (porter=0), rows from the request on', 45, STORY, until=r'STORY watch: porter=0 ', kind='native', offset=start)
    p.observe('back in the world (porter=1 after porter=0), rows from the request on', 240, STORY, until=r'STORY watch: porter=0 [\s\S]*STORY watch: porter=1 event=0 ', kind='native', offset=start)
    p.sleep(10)
    rec, _ = p.command('save state after the load', 'puppet.story', ['state', '0'], r'STORY test: state ', capture=r'^STORY test')
    p.observe('progress and pose lines since the request', 1, r'^(PROGRESS |POSE |AUTO |UI state: loading)', offset=start, stop=False)
def load_auto(p):
    if p.dry: code = '<400 + number of the newest autosave on disk>'
    else:
        d = newest_autosave()
        if not d: return p.skip('load of an autosave', 'the copy has no autosave folder: run the save step first')
        code = str(400 + int(re.sub(r'\D', '', d.name))); p.record('the autosave to load', None, [], 'ok', folder=d.name, size=(d / 'checkpoint.dat').stat().st_size, sha256_16=digest(d / 'checkpoint.dat'))
    load(p, "the pause menu's load of that autosave", code)
def load_changed(p):
    if p.dry:
        print(f'  (copy {OTHER} over <s0 account>/manualsave0/checkpoint.dat: write a temporary file beside it, then replace)')
    else:
        target = account() / 'manualsave0' / 'checkpoint.dat'
        if not target.is_file(): return p.skip('load of a changed manualsave0', 'the copy has no manualsave0/checkpoint.dat')
        if not OTHER.is_file(): return p.skip('load of a changed manualsave0', f'no other checkpoint at {OTHER}')
        was = {'size': target.stat().st_size, 'sha256_16': digest(target)}
        tmp = target.with_suffix('.probe'); tmp.write_bytes(OTHER.read_bytes()); tmp.replace(target)   # never written in place
        p.record('manualsave0 replaced under the running game', None, [], 'ok', was=was, now={'size': target.stat().st_size, 'sha256_16': digest(target)}, source=str(OTHER))
    load(p, 'load 100 (manualsave0) after its file changed', '100')

STEPS = [
    ('arming', 'read-only', 'expect `STORY resync on: host, key, key 120, save armed, load armed, account <id>` (checklist 1)', arming),
    ('state', 'read-only', '`state 0`: readable=1 in_game=1 requests=0 pending_type=255, newest checkpoint (checklist 2)', state),
    ('watch', 'read-only', '`watch 5`: the rows the later steps read', watch),
    ('save', 'native', '`watch 60`, `save 1`: the save request alone; rows and the file on disk (checklist 3)', save),
    ('load_auto', 'native', '`watch 240`, `load 400+N` of the newest autosave: result 2, porter=0, porter=1 (checklist 4)', load_auto),
    ('load_changed', 'native', 'another checkpoint copied over manualsave0, then `load 100` (checklist 5, the open question)', load_changed),
]
PROBE = Probe('story', __doc__, STEPS, 'ep3-28h', dict(PLAY, role='host', story_resync='key'))
if __name__ == '__main__': raise SystemExit(PROBE.main())
