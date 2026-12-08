#!/usr/bin/env python3
"""Probe of the screen reader (mod/ui.h: `puppet.ui`, pad `waitui`), one copy. Usage: probe_ui.py TAG [--steps a,b] [--dry] | --list
The live checklist at the end of "Which screen is up" in mod/game_offsets.md, as far as one copy and known key recipes go.
The reader never writes to the game or calls it: every step is a read; the only risk is the scripted keys themselves.
Episode 3 baseline (the terminal step stands at the Lake Knot terminal). Each `UI state:` line is kept verbatim; where the
checklist calls a value unknown (the page in play, the highlighted entry) the probe only records it.
Not automated: Claim Materials > item > quantity > confirm (no key recipe in the kit), the structure menu, cutscenes,
fast travel. The `terminal` step leaves two `dump`s around one DOWN and lists the rows that differ (the candidate bytes
of the highlighted entry)."""
import re
from probekit import Probe, LAKE_KNOT_TERMINAL

UI = r'^(UI |PAD )'
# The flags could not be read at all: nothing else can be judged. (`page=unknown` alone is not that: ordinary play shows
# `gameplay flags=AllowPathRecord page=unknown`, which the probe records.)
BROKEN = r'UI state: unknown \(no reader|UI state: \w+ flags=unknown|UI command refused'

def last_line(text):
    lines = [l for l in text.splitlines() if l.startswith('UI state: ')]
    return lines[-1] if lines else ''
def read(p, what, want):
    """`puppet.ui state` makes the mod write its line now: `ok` when that line has `want`, `unexpected` when it shows
    another screen, `no line` without a line. Read-only, so the run goes on either way."""
    return p.command(what, 'puppet.ui', ['state'], r'UI state: ', bad=BROKEN, capture=UI, secs=8, expected=want or 'any (recorded)',
                     judge=lambda text: 'ok' if re.search(want, last_line(text)) else 'unexpected')
def kind_now(p):
    rec, new = p.command('which screen now', 'puppet.ui', ['state'], r'UI state: ', capture=r'^UI state', secs=8)
    lines = rec['lines']; m = re.match(r'UI state: (\w+)', lines[-1]) if lines else None
    return 'gameplay' if p.dry else (m.group(1) if m else None)
def back_to_play(p):
    """ESC out of a pause or a menu (each screen on the way is recorded); waits through loading, cutscene and busy."""
    for _ in range(12):
        k = kind_now(p)
        if k == 'gameplay': return
        if k in ('paused', 'menu'): p.pad('ESC to leave', 'tap ESC', 'wait 1500', stop=False)
        else: p.sleep(2)
    p.record('back in play', None, [], 'unexpected', stop=True, note='the game did not come back to gameplay after 12 looks')

def startup(p):
    p.from_start('every UI state line since the launch (title, loading, notices, first play)', r'^UI state: ')
def play(p):
    p.command('the line in ordinary play', 'puppet.ui', ['state'], r'UI state: ', bad=BROKEN, capture=UI, secs=8, stop=True,
                         judge=lambda text: 'ok' if re.search(r'^UI state: gameplay ', text, re.M) else 'unexpected', expected='gameplay flags=- page=none (or a constant page); the line is kept as read')
def dump(p):
    p.command('candidate memory in play', 'puppet.ui', ['dump'], r'UI dump state: ', bad=r'UI dump: no menu object', capture=r'^UI dump', secs=8, settle=1.5)
def pause(p):
    p.pad('ESC', 'tap ESC', 'wait 1500', stop=False)
    read(p, 'pause menu', r'paused flags=\S*PauseMenu\S* .*page=3:')
    p.pad('ESC again', 'tap ESC', 'wait 1500', stop=False)
    read(p, 'back in play', r'gameplay ')
    back_to_play(p)
def waitui(p):
    p.pad('waitui paused after ESC', 'tap ESC', 'waitui paused 5000', 'wait 300', expect=r'PAD waitui met: paused', bad=r'PAD script (FAILED|refused)', capture=UI, stop=False)
    back_to_play(p)
    p.pad('waitui paused in play (must fail)', 'waitui paused 1500', expect=r'PAD script FAILED: waitui paused not there after 1500 ms', bad=r'PAD waitui met|PAD script (finished|refused)', capture=UI, stop=False)
    back_to_play(p)
def cargo(p):
    p.pad('I (cargo)', 'tap I', 'wait 1500', stop=False)
    read(p, 'cargo screen', r'flags=\S*BaggageSelect')
    back_to_play(p)
def cuff(p):
    p.pad('TAB held 800 ms (cuff links)', 'key TAB 800', 'wait 1500', stop=False)
    read(p, 'cuff links', r'flags=\S*HandcuffDevice')
    back_to_play(p)
def wheel(p):
    p.pad('1 held 3 s (weapon wheel)', 'key 1 3000', 'wait 500', wait=False); start = p.end
    p.sleep(1.2)
    read(p, 'while the wheel is held', r'flags=\S*WeaponSelector')
    p.observe('every line of the hold, until it is over', 8, UI, until=r'PAD script (finished|FAILED)', offset=start)
    back_to_play(p)
def terminal(p):
    # The ep3-28h baseline loads standing at the Lake Knot terminal (the terminal regression relies on it); placing there by
    # coordinates left the prompt out of reach, so the porter is left where the save put him.
    p.pad('F held 2 s at the terminal', 'key F 2000', 'wait 2500', stop=False)
    read(p, 'terminal open', r'menu flags=\S*TerminalOperation\b.* page=0:')
    a, _ = p.command('dump before DOWN', 'puppet.ui', ['dump'], r'UI dump state: ', capture=r'^UI dump', secs=8, settle=1.5)
    p.pad('DOWN on the list', 'tap DOWN', 'wait 600', stop=False)
    read(p, 'after DOWN', r'')
    b, _ = p.command('dump after DOWN', 'puppet.ui', ['dump'], r'UI dump state: ', capture=r'^UI dump', secs=8, settle=1.5)
    changed = [[x, y] for x, y in zip(a['lines'], b['lines']) if x != y] if len(a['lines']) == len(b['lines']) else None
    p.record('dump rows that differ across one DOWN (candidates for the highlighted entry)', None, [], 'ok' if changed else 'no line', stop=False,
             rows_changed=changed, note=None if changed is not None else 'the two dumps have different row counts: compare them by hand')
    p.pad('ENTER on that entry', 'tap ENTER', 'wait 1500', stop=False)
    read(p, 'after ENTER', r'')
    back_to_play(p)

def locker(p):
    # One copy, not signed in (the terminal says Offline and has no shared locker): for the signed-in menus use the
    # lockers smoke's discovery mode (LOCKER_DISCOVER=1 dskit smoke lockers TAG).
    # Menu discovery for the lockers smoke (its LOCKER_PUT/TAKE/VIEW_PAD are guesses): the terminal's first page and each
    # entry one DOWN at a time, a screenshot of each (the reader cannot tell the entries apart); then, when the
    # environment names one, a path into the menus (`;`-separated pad lines, as LOCKER_PUT_PAD) with a screenshot after
    # every line. Enters nothing by itself. Same spot as `terminal`: the porter where the save put him.
    import os
    p.pad('F held 2 s at the terminal', 'tap C', 'wait 700', 'tap C', 'wait 700', 'key F 2000', 'wait 3000', stop=False)
    read(p, 'terminal open', r'menu flags=\S*TerminalOperation\b.* page=0:')
    p.shot('locker-menu-0')
    for i in range(1, int(os.environ.get('LOCKER_PROBE_DOWNS', '9')) + 1):
        p.pad(f'DOWN {i}', 'tap DOWN', 'wait 700', stop=False); p.shot(f'locker-menu-{i}')
    path = [s.strip() for s in os.environ.get('LOCKER_PROBE_PATH', '').split(';') if s.strip()]
    if path:
        for _ in range(12): p.pad('UP back to the first entry', 'tap UP', 'wait 300', stop=False)
        for i, line in enumerate(path):
            p.pad(f'path {i}: {line}', line, 'wait 1200', stop=False); read(p, f'after path {i}', r''); p.shot(f'locker-path-{i}')
    back_to_play(p)

STEPS = [
    ('startup', 'read-only', 'the UI state lines the mod logged from the title screen to play (checklist 1)', startup),
    ('play', 'read-only', '`state` in ordinary play: expect gameplay flags=- page=none (checklist 1)', play),
    ('dump', 'read-only', '`dump` in play: the menu, its managers and layer entries', dump),
    ('pause', 'input', 'ESC: expect paused flags=PauseMenu page=3; ESC again: play (checklist 2)', pause),
    ('waitui', 'input', '`waitui paused 5000` after ESC is met; `waitui paused 1500` in play fails (checklist 7)', waitui),
    ('cargo', 'input', 'I: expect BaggageSelect (checklist 5)', cargo),
    ('cuff', 'input', 'TAB held: expect HandcuffDevice (checklist 5)', cuff),
    ('wheel', 'input', '1 held: expect WeaponSelector while held (checklist 5)', wheel),
    ('terminal', 'input', 'Lake Knot terminal: F opens it (TerminalOperation, page 0), dumps around one DOWN, ENTER, ESC out (checklist 3, 4)', terminal),
    ('locker', 'input', 'Lake Knot terminal menu screenshots for the shared locker: each entry by DOWN, then LOCKER_PROBE_PATH with a shot per line', locker),
]
PROBE = Probe('ui', __doc__, STEPS, 'ep3-28h', {})   # virtual_pad is in the copies' clean config: the mod logs every change
if __name__ == '__main__': raise SystemExit(PROBE.main())
