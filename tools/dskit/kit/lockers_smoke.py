#!/usr/bin/env python3
"""Locker missions reach game memory; first take wins and the owner receives a like.

Two group-play copies on openstrand-server, ep3-28h. State assertions use memory readers,
server responses and game-thread state reads. Seen live (2026-11-21): the seeded deposit is kept and a find is answered,
but the visitor lost its sign-in when the host launched (fixed in the mod), never left Lake Knot to ask again, and the
host's F hold opened no terminal away from the save's spot; the menu path inside the terminal is still a guess (the UI
probe's `locker` step shows the menus: dskit probe ui TAG --steps locker). Seen live (one copy, not signed in, the
terminal says Offline): the first page is Take on Orders, Make Delivery, Claim Materials, Recycle, Private Locker, Garage,
Fabricate Equipment, Private Room/Firing Range; the shared locker exists only signed in.
Discovery mode, LOCKER_DISCOVER=1: the same setup up to the host's open terminal (crate on his back), then, instead of
the put and take, screenshots of the first page and of each entry in LOCKER_DISCOVER_ENTRIES (NAME:DOWNS,..; default
share:5; the cursor starts on Take on Orders and 4 DOWNs land on Entrust Cargo for Delivery): UP to the top, DOWN n, ENTER, DOWN through LOCKER_DISCOVER_DOWNS (8) entries, each tab key of
LOCKER_DISCOVER_TABS (`;`-separated pad lines), ESC back; the mod's `UI state:` line after every step.
NAME:DOWNS>D goes one page further in (up to three `>D`): D DOWNs and ENTER on the page the last ENTER opened, then
the same DOWNs and tabs plus RIGHT, LEFT, Y and X, and ESC until the first page (the Share Locker page: share:5>0
Donate Weapons & Equipment, share:5>1 Claim Cargo; the shots are TAG-disc-sharex0-.. and TAG-disc-sharex1-..). Shots are
TAG-disc-ENTRY-NN-STEP.png in the evidence folder, for the record only (nothing judges them); report `discovery` lists
them in order with the keys that produced each. LOCKER_DISCOVER_SLOTS=0,1 also runs it at the visitor's terminal
(TAG-disc-s1-..., the stand-in's case is handed to him). --dry with LOCKER_DISCOVER=1 prints the sequence.
Usage: [LOCKER_DISCOVER=1] [LOCKER_PART_B=0] [LOCKER_PUT_ROW=9] [LOCKER_PUT_CONFIRM=a;b..] [LOCKER_TAKE_ROW=0] [LOCKER_TAKE_CONFIRM=a;b..] [LOCKER_PUT_MOVE=a;b..] [LOCKER_PUT_PAD=SCRIPT] lockers_smoke.py TAG [--dry|--plan].
"""
import json, os, re, shutil, subprocess, sys, time
from pathlib import Path
from feature_smoke import entry, Runtime
DISCOVER = os.environ.get('LOCKER_DISCOVER') == '1'
# Terminal page tabs: no kit script switches them yet (terminal/orders smokes and the UI probe only use arrows, ENTER and
# ESC). Q/E are the keyboard's page keys in the game's menus; LB/RB the virtual pad's shoulder buttons (mod/pad.h).
DISCOVER_TABS = 'tap E;tap Q;press RB 150;press LB 150'
def discovery_plan(env=os.environ):
    """The discovery screenshots in order and the pad lines before each (game-free: --dry prints it, the run follows it)."""
    entries = []
    for part in [p.strip() for p in env.get('LOCKER_DISCOVER_ENTRIES', 'share:5').split(',') if p.strip()]:
        # NAME:DOWNS, or NAME:DOWNS>DOWNS.. for pages further in: each `>D` is D DOWNs and ENTER on the page the last
        # ENTER opened (share:5 opens Share Locker; share:5>0 then Donate Weapons & Equipment, share:5>1 Claim Cargo).
        name, _, downs = part.partition(':')
        if not re.fullmatch(r'[A-Za-z0-9]+', name.strip()) or not re.fullmatch(r'\d{1,2}(>\d{1,2}){0,3}', downs.strip()):
            raise SystemExit(f'LOCKER_DISCOVER_ENTRIES: {part!r} is not NAME:DOWNS[>DOWNS..] (letters and digits, then 0..99, at most 3 more levels)')
        entries.append((name.strip().lower(), [int(d) for d in downs.strip().split('>')]))
    if not entries: raise SystemExit('LOCKER_DISCOVER_ENTRIES names no entry')
    downs = env.get('LOCKER_DISCOVER_DOWNS', '8')
    if not re.fullmatch(r'\d{1,2}', downs): raise SystemExit(f'LOCKER_DISCOVER_DOWNS: {downs!r} is not 0..99')
    tabs = [t.strip() for t in env.get('LOCKER_DISCOVER_TABS', DISCOVER_TABS).split(';') if t.strip()]
    for t in tabs:
        if not re.fullmatch(r'(tap|press) [A-Z0-9+]+( \d+)?', t): raise SystemExit(f'LOCKER_DISCOVER_TABS: {t!r} is not a tap or press line')
    steps = [dict(shot='disc-top-00-first', keys=[], what='the first page as the terminal opened (online: is there a shared locker entry?)')]
    for name, levels in entries:
        n, deeper = levels[0], levels[1:]
        label = name + ''.join(f'x{d}' for d in deeper)   # shot names stay distinct for share:5>0 and share:5>1
        here = []
        def add(label_, keys, what, back=False):
            here.append(dict(shot=f'disc-{label}-{len(here):02d}-{label_}', keys=keys, what=what,
                             **({'back': True, 'tries': 3 + len(deeper)} if back else {})))
        ups = int(env.get('LOCKER_DISCOVER_UPS', '0'))   # the list wraps (12 UPs from the first entry reached Fabricate Equipment); a fresh terminal opens on the first entry
        add('top', ['tap UP', 'wait 300'] * ups, f'UP {ups} times (0: the cursor where the terminal or the last ESC left it)')
        add('pick', ['tap DOWN', 'wait 700'] * n, f'DOWN {n}: the entry {name} highlighted, before ENTER')
        add('enter', ['tap ENTER', 'wait 2500'], f'ENTER: the page behind {name}')
        for k, d in enumerate(deeper, 1):
            add(f'pick{k}', ['tap DOWN', 'wait 700'] * d, f'level {k}: DOWN {d} on that page, before ENTER')
            add(f'enter{k}', ['tap ENTER', 'wait 2500'], f'level {k}: ENTER, the page behind that entry')
        for i in range(1, int(downs) + 1):
            add(f'down{i}', ['tap DOWN', 'wait 700'], f'DOWN {i} on that page')
        for t in tabs:
            add('tab' + re.sub(r'\W', '', t.split()[1]), [t, 'wait 1500'], f'tab key `{t}` on that page')
        if deeper:   # a page further in: sideways and the game's usual select/confirm prompts too
            for l, t in (('right', 'tap RIGHT'), ('left', 'tap LEFT'), ('pressY', 'press Y 150'), ('pressX', 'press X 150')):
                add(l, [t, 'wait 1500'], f'`{t}` on that page')
        add('back', ['tap ESC', 'wait 1500'], 'ESC: back to the first page (up to 3 times until its line; reopened if the terminal closed)', back=True)
        steps += here
    return dict(entries=[f"{n}:{'>'.join(map(str, d))}" for n, d in entries], downs=int(downs), tabs=tabs, steps=steps)
# a click on the page's Confirm prompt opens 'You will not be able to reclaim any cargo you place in share lockers.
# Are you sure you want to proceed?' (OK / Cancel, Cancel highlighted); LEFT selects OK and ENTER confirms: the server
# then logged `missions from Host Sam: 1, 1 kept in shared lockers`. (point X Y: fractions of the game's window.)
PUT_CONFIRMS = 'point 0.234 0.80 1500 LMB;tap LEFT;tap ENTER'
def pad_lines(env, name, default):
    lines = [m.strip() for m in env.get(name, default).split(';') if m.strip()]
    for m in lines:
        if not re.fullmatch(r'(tap|key|press) [A-Z0-9+]+( \d{1,4})?|click [LRM]( \d{1,4})?|point (0(\.\d+)?|1(\.0+)?) (0(\.\d+)?|1(\.0+)?) \d{1,5}( [A-Z0-9+]+)?', m) or (m.split()[0] in ('key', 'press') and len(m.split()) != 3):
            raise SystemExit(f'{name}: {m!r} is not a tap, key, press or click line')
    if not lines: raise SystemExit(f'{name} names no candidate')
    return lines
def put_plan(env=os.environ):
    """The host's put through the menus, a record shot after each step (discovery): from the first page
    settle, DOWN 5 to Share Locker, ENTER, ENTER on Donate Weapons & Equipment (SELECT CARGO, the cursor on the first row
    carried on the back), DOWN LOCKER_PUT_ROW (9: the tenth carried row was Resins (40), the smoke's crate; the reader
    gives no row order, so it is a count), ENTER (a COMMAND box: Place in Share Locker), ENTER (placed: Share Locker x1).
    The page then shows a mouse-icon Confirm prompt; ESC there asks 'Changes will be undone' (OK discards). The run
    tries LOCKER_PUT_CONFIRM candidates in order and stops at the first that sends addMissions. If none does it leaves
    with ESC and picks Cancel (highlighted) on that dialog, never OK. LOCKER_PUT_MOVE (optional) replaces the two ENTERs
    with candidates of its own; LOCKER_PUT_PAD replaces all of it with one pad script."""
    row = env.get('LOCKER_PUT_ROW', '9')
    if not re.fullmatch(r'\d{1,2}', row): raise SystemExit(f'LOCKER_PUT_ROW: {row!r} is not 0..99')
    # right after the terminal opens the first DOWN was lost (5 DOWNs reached Entrust): settle first, as discovery's top shot did.
    rows = [('share', ['wait 2000'] + ['tap DOWN', 'wait 700'] * 5 + ['tap ENTER', 'wait 2500'], 'settle, DOWN 5, ENTER: the Share Locker page'),
            ('donate', ['tap ENTER', 'wait 2500'], 'ENTER on Donate Weapons & Equipment: SELECT CARGO'),
            ('row', ['tap DOWN', 'wait 700'] * int(row), f'DOWN {row}: the crate row (Resins)')]
    moves = pad_lines(env, 'LOCKER_PUT_MOVE', 'tap ENTER') if env.get('LOCKER_PUT_MOVE') else None
    if not moves:
        rows += [('command', ['tap ENTER', 'wait 1500'], 'ENTER: the COMMAND box (Place in Share Locker)'),
                 ('place', ['tap ENTER', 'wait 2000'], 'ENTER: placed (Share Locker x1, one fewer carried)')]
    confirms = pad_lines(env, 'LOCKER_PUT_CONFIRM', PUT_CONFIRMS)
    return dict(row=int(row), override=bool(env.get('LOCKER_PUT_PAD')),
                steps=[dict(shot=f'disc-{i:02d}-{label}', keys=keys, what=what) for i, (label, keys, what) in enumerate(rows)],
                moves=[dict(shot=f'disc-03-move-{i}', keys=[m, 'wait 1500'], what=f'Move To candidate {i}: `{m}`') for i, m in enumerate(moves or [])],
                confirms=[dict(shot=f'disc-04-confirm-{i}', keys=[m, 'wait 2500'], what=f'Confirm candidate {i}: `{m}`') for i, m in enumerate(confirms)],
                cancel=[dict(shot='disc-05-leave', keys=['tap ESC', 'wait 2000'], what="ESC: the 'Changes will be undone' dialog"),
                        dict(shot='disc-06-cancel', keys=['tap ENTER', 'wait 2000'], what='ENTER on Cancel (highlighted): keep the change, never OK')])
def take_plan(env=os.environ, row=None):
    """The visitor's take through the menus, a record shot after each step: settle, DOWN 5 and ENTER (Share Locker), DOWN
    1 and ENTER (Claim Cargo: the page lists Donate Weapons & Equipment, Claim Cargo, Claim Ranking Rewards), DOWN
    LOCKER_TAKE_ROW (else the host's case's place in the visitor's handed list as the reader reads it, else 1: row 0 can be the
    stand-in's case, the host's is at row 1), ENTER (a COMMAND box, as the put's), ENTER;
    then LOCKER_TAKE_CONFIRM candidates (default the put's: click Confirm, LEFT to OK, ENTER) until the game's take of
    the host's case. LOCKER_TAKE_PAD replaces all of it with one pad script."""
    row = env.get('LOCKER_TAKE_ROW') or str(1 if row is None else row)
    if not re.fullmatch(r'\d{1,2}', row): raise SystemExit(f'LOCKER_TAKE_ROW: {row!r} is not 0..99')
    rows = [('share', ['wait 2000'] + ['tap DOWN', 'wait 700'] * 5 + ['tap ENTER', 'wait 2500'], 'settle, DOWN 5, ENTER: the Share Locker page'),
            ('claim', ['tap DOWN', 'wait 700', 'tap ENTER', 'wait 2500'], 'DOWN 1, ENTER: Claim Cargo'),
            ('row', ['tap DOWN', 'wait 700'] * int(row), f'DOWN {row}: the host\'s case (a guess until the page is seen)'),
            ('command', ['tap ENTER', 'wait 1500'], 'ENTER: a COMMAND box, if any'),
            ('take', ['tap ENTER', 'wait 2000'], 'ENTER: taken onto the porter, if so')]
    confirms = pad_lines(env, 'LOCKER_TAKE_CONFIRM', PUT_CONFIRMS)
    return dict(row=int(row), override=bool(env.get('LOCKER_TAKE_PAD')),
                steps=[dict(shot=f'disc-{i:02d}-{label}', keys=keys, what=what) for i, (label, keys, what) in enumerate(rows)],
                confirms=[dict(shot=f'disc-05-confirm-{i}', keys=[m, 'wait 2500'], what=f'Confirm candidate {i}: `{m}`') for i, m in enumerate(confirms)],
                cancel=[dict(shot='disc-06-leave', keys=['tap ESC', 'wait 2000'], what='ESC: a dialog asking to undo, if any'),
                        dict(shot='disc-07-cancel', keys=['tap ENTER', 'wait 2000'], what='ENTER on Cancel (highlighted): keep it, never OK')])
entry('lockers', __doc__, __file__, extra=lambda: dict({'discovery': discovery_plan()} if DISCOVER else {}, put=put_plan(), take=take_plan()))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
N = __import__('kitenv').N + ''; DS = __import__('kitenv').DS + ''; TOOLS = Path(__import__('kitenv').TOOLS); W = Path(__import__('kitenv').W)
LAB = __import__('kitenv').LAB; EV = Path(N + '-live'); PY = list(__import__('kitenv').WINPY)
base = sys.argv[1]; report = {'tag': base}; ok = True; t0 = time.time()
PORT = 47957; RPORT = 47958; KEY = 'lk' + re.sub(r'\W', '', base)
RUN = __import__('kitenv').run_dir(f'lk-{base}')
tag = base + 'a'
RESINS = 0x0782598d                       # item hash (verified live 2026-11-03); a case of no order carries it as its name
KNOT = ('1054.34', '411.51', '143.63', '180'); KNOT_S1 = ('1056.84', '411.51', '143.63', '180'); AWAY = ('1145', '295', '165')
# Where ep3-28h loads, facing the Lake Knot terminal: F opens it only from here (probe_ui; from KNOT the F hold opened
# nothing). Presence yaw 158.9 at load = heading 291.1 (place: 0 = +x, 90 = +y; presence yaw = 90 - heading). Each try:
# place, an optional nudge, then F; the terminal is open when the mod logs TerminalOperation.
TERMINAL = ('1052.25', '410.97', '143.63', '291.1')
TERMINAL_TRIES = ((TERMINAL, ''), (TERMINAL, 'key W 250;wait 800'), (('1052.25', '410.97', '143.63', '324.5'), ''), (('1052.25', '410.97', '143.63', '324.5'), 'key W 250;wait 800'))
# A place far from Lake Knot (the Engineer's, orderput) and back: the game asks findMissions when the porter arrives at a
# place (0x347d110), and only then or every 1200 s (reader: find_in_ms 1162561); a trip away and back sends only the
# far place's find, not Lake Knot's again, so a deposit made after the visitor's ask waits for his own timer.
FAR = ('2185', '1189', '180')
# Pad scripts inside the open terminal: guesses until the UI probe's `locker` step shows the menus. The smoke opens the
# terminal itself (open_terminal), so these start on its first page.
PUT = os.environ.get('LOCKER_PUT_PAD', '')   # a full override of put_plan's steps (below)
TAKE = os.environ.get('LOCKER_TAKE_PAD', '')   # a full override of take_plan's steps
VIEW = os.environ.get('LOCKER_VIEW_PAD', 'tap RIGHT;wait 800;tap RIGHT;wait 800;tap RIGHT;wait 800;tap ENTER;wait 2500')
def check(name, value):
    global ok
    report[name] = value if isinstance(value, (bool, int, float, str, list, dict)) else bool(value); ok = ok and bool(value)
def note(name, value): report[name] = value
def ds(slot, *a, timeout=600):
    return runtime.ds(slot, tag, *a, timeout=timeout)
def pad(slot, script): return ds(slot, 'pad', *[s.strip() for s in script.split(';') if s.strip()])
def until(pred, secs, step=2):
    end = time.time() + secs
    while time.time() < end:
        v = pred()
        if v: return v
        time.sleep(step)
    return pred()
def win(p): return subprocess.run(['wslpath', '-w', str(p)], capture_output=True, text=True).stdout.strip()
def run(slot): return runtime.run(slot)
def log(slot):
    try:
        r = run(slot)
        return (LAB / f's{slot}/redirect-data/mod' / f"mod-{r['pid']}-{r['created']:016x}.log").read_text(errors='replace')
    except (OSError, KeyError): return ''
def missions(slot, qid=None):   # the game's own online missions, read from its memory (lockers_read.py)
    r = subprocess.run(PY + [win(TOOLS / 'lockers_read.py'), str(run(slot)['pid'])] + ([str(qid)] if qid is not None else []), capture_output=True, text=True, timeout=90)
    try: return json.loads(r.stdout)
    except Exception: return {'error': (r.stdout + r.stderr)[-300:]}
def http(method, path, body=None, token='', raw=False):
    code = ("import json,sys,urllib.request as u,urllib.error as e\nb=sys.argv[3].encode() if sys.argv[3] else None\nr=u.Request(sys.argv[2],data=b,method=sys.argv[1])\n"
            "sys.argv[4] and r.add_header('Authorization','Bearer '+sys.argv[4])\n"
            "try:\n x=u.urlopen(r,timeout=5);print(json.dumps({'status':x.status,'body':x.read().decode()}))\n"
            "except e.HTTPError as h:print(json.dumps({'status':h.code,'body':h.read().decode()}))\n")
    r = subprocess.run(PY + ['-c', code, method, f'http://127.0.0.1:{PORT}/{KEY}{path}', json.dumps(body) if body is not None else '', token or ''], capture_output=True, text=True, timeout=20)
    out = json.loads(r.stdout) if r.stdout.strip() else {'status': 0, 'body': ''}
    if raw: return out
    try: return json.loads(out['body']) if out['body'] else {}
    except Exception: return {}
def gate(name, body, token, raw=False): return http('POST', f'/gate/e/{name}', body, token, raw)
def calls(name):   # trace lines of one gateway call: (body, status, answer)
    path = RUN / 'calls.log'; out = []
    for l in (path.read_text(errors='replace').splitlines() if path.exists() else []):
        m = re.match(r'^\d+ POST \S*/e/' + name + r' (.*) -> (\d+) (.*)$', l)
        if m: out.append((m.group(1), int(m.group(2)), m.group(3)))
    return out
def inner(body):   # the game wraps its body as {"data":"<JSON>"} with the inner quotes not escaped
    m = re.match(r'^\{"data":"(.*)"\}$', body, re.S); text = m.group(1) if m else body
    try: return json.loads(text)
    except Exception: return {}
def carried(slot):   # item hash -> count on the porter (groupstate carry), {} when unreadable
    try: return {int(k): v for k, v in runtime.reader(slot, 'groupstate.py', 'carry').items()}
    except Exception: return {}
def place(slot, where): ds(slot, 'cmd', 'puppet.ride', 'place', *where); time.sleep(5)
def arrive_again(slot, where):   # leave the place and come back: the game asks findMissions when it arrives at a place
    # goto (the game's teleport with ground placement) needs `puppet.ride on` first: without it a goto is refused and
    # the visitor never left. FAR is another place; AWAY, outdoors at Lake Knot, is where he arrives back.
    mark = len(log(slot)); ds(slot, 'cmd', 'puppet.ride', 'on'); time.sleep(3)
    ds(slot, 'cmd', 'puppet.ride', 'goto', *FAR); time.sleep(16)
    ds(slot, 'cmd', 'puppet.ride', 'goto', *AWAY); time.sleep(12); place(slot, where); time.sleep(10)
    return log(slot)[mark:].count('RIDE goto done')
def open_terminal(slot):   # True once the mod logs TerminalOperation after an F hold at the terminal
    for i, (where, nudge) in enumerate(TERMINAL_TRIES):
        place(slot, where); mark = len(log(slot))
        # the 6 s judge ran out before this 7 s script ended and the next ESC script cut its F hold short (four
        # tries, no terminal). Wait for the script, then judge.
        pad_done(slot, [l for l in ('tap C;wait 800;tap C;wait 800;' + (nudge + ';' if nudge else '') + 'key F 2000;wait 3500').split(';') if l])
        if until(lambda: 'TerminalOperation' in log(slot)[mark:], 6, 1):
            report.setdefault('terminal_tries', {})[f's{slot}'] = i; return True
        leave_terminal(slot)   # whatever the F hold opened instead
    report.setdefault('terminal_tries', {})[f's{slot}'] = -1; return False
def signed_in(slot):   # the login task's step 7, read from the game (lockers_read.py), not a log line
    try: return missions(slot).get('signed_in') is True
    except Exception: return False
def ui_line(slot):   # the mod's `UI state:` line, written now on request (read-only; the UI probe's `read`)
    mark = len(log(slot)); ds(slot, 'cmd', 'puppet.ui', 'state')
    def got():
        lines = re.findall(r'^UI state: .*$', log(slot)[mark:], re.M); return lines[-1] if lines else None
    return until(got, 8, .5) or ''
def pad_done(slot, lines):   # a pad script, waited for until the mod says it finished
    mark = len(log(slot)); ds(slot, 'pad', *lines)
    m = until(lambda: re.search(r'PAD script (finished|FAILED|refused)[^\n]*', log(slot)[mark:]), 60, .5)
    return m.group(0) if m else 'no PAD line in 60 s'
def discover(slot, prefix, steps=None):   # at an open terminal: discovery_plan's steps (or the put's), a record shot after each
    steps, out = steps or discovery_plan()['steps'], []
    first_page = previous = None   # the first page's ` page=..` token, from the line read as the terminal opened
    for i, step in enumerate(steps):
        name = prefix + step['shot'][len('disc'):]
        rec = dict(shot=f'{tag}-{name}.png', after=previous, keys=list(step['keys']), what=step['what'])
        if step.get('back'):
            rec['keys'] = []
            for _ in range(step.get('tries', 3)):   # ESC until the first page's line (one more per level further in)
                rec['pad'] = pad_done(slot, step['keys']); rec['keys'] += step['keys']; rec['ui'] = ui_line(slot)
                if 'TerminalOperation' in rec['ui'] and first_page and first_page in rec['ui']: break
                if rec['ui'].startswith('UI state: gameplay'):
                    rec['reopened'] = open_terminal(slot); rec['ui'] = ui_line(slot); break
        else:
            if step['keys']: rec['pad'] = pad_done(slot, step['keys'])
            rec['ui'] = ui_line(slot)
        if i == 0: m = re.search(r' page=\S+', rec['ui']); first_page = m.group(0) if m else None
        try: rec['shot_out'] = ds(slot, 'shot', name, timeout=90)[-160:]
        except Exception as error: rec['shot_out'] = 'failed: ' + str(error)[-160:]
        rec['saved'] = (EV / rec['shot']).exists(); out.append(rec); previous = rec['shot']
        if rec.get('reopened') is False: out.append(dict(stopped='the terminal closed and did not open again')); break
    return out
class Discovered(Exception): pass
class Skipped(Exception): pass   # LOCKER_PART_B=0: the rest of part B is left out, reported
def leave_terminal(slot, tries=5):
    """ESC one step at a time until the game is in play, closing the pause menu if an ESC too many opened it.:
    the visitor's fixed three ESCs after his terminal opened the pause menu (SystemPause), his game clock stood still
    for the whole Part B wait (find_in_ms 1161273 -> 1142946 in 22 min) and he never asked for Lake Knot again."""
    # pad() returns before the ESC is played, so the state read next was still the menu's and ESCs piled up
    # (the visitor did reach gameplay); each ESC is now waited for before the state is read.
    for _ in range(tries):
        ui = ui_line(slot)
        if ui.startswith('UI state: gameplay'): return True
        pad_done(slot, ['tap ESC', 'wait 1500'])
    return ui_line(slot).startswith('UI state: gameplay')
def find_rows():   # each findMissions in the trace, without account ids: (time, qids, status, answer length, names B, names A)
    rows = []
    path = RUN / 'calls.log'
    for l in (path.read_text(errors='replace').splitlines() if path.exists() else []):
        m = re.match(r'^(\d+) POST \S*/e/findMissions (.*) -> (\d+) (.*)$', l)
        if not m: continue
        rows.append(dict(t=int(m.group(1)), qids=inner(m.group(2)).get('qids'), status=int(m.group(3)), answer_chars=len(m.group(4)),
                         names=[k for k, v in (('host_case', globals().get('id_b')), ('standin_case', globals().get('id_a'))) if v and v in m.group(4)]))
        # The gateway path and the trace carry no account (the token header is not written). A game is never
        # handed its own cases: an answer naming the host's case is not the host's ask.
        rows[-1]['by'] = 'not the host (names his case)' if 'host_case' in rows[-1]['names'] else 'unknown (no account in the trace)'
    return rows
def find_answers(mid, start=0):   # findMissions answers (any game's) since START that hand out mission MID
    return sum(1 for body, status, answer in calls('findMissions')[start:] if status == 200 and mid and mid in answer)
runtime = Runtime('lockers', base, N, DS, TOOLS, W, LAB, RUN)
mods = [LAB / f's{s}/redirect-data/mod/mod.json' for s in (0, 1)]; originals = [m.read_text() for m in mods]
tokens = [None, None]; ids = ['', '']; session = 0
ACCOUNTS = ('hostsam', 'visitsam')
def configure(i):
    global session
    c = runtime.config(originals[i]); session = session or c['session']
    c.update(server='127.0.0.1', session=session, game_thread=True, puppet_probe=True, partner_tag=True, others=32, relay=f'127.0.0.1:{RPORT}', relay_key=KEY, relay_mode='broadcast', player_id=231 + i,
             nickname=('Host Sam', 'Visiting Sam')[i], online_server=f'http://127.0.0.1:{PORT}/{KEY}/k/{ACCOUNTS[i]}/auth/ds', virtual_pad=True, strand_token=tokens[i],
             group_cargo=True, strand_notices=True)
    t = mods[i].with_suffix('.tmp'); t.write_text(json.dumps(c)); t.replace(mods[i])
def launch(slot):
    report[f'launch{slot}-{tag}'] = ds(slot, 'launch')[-60:]
    return 'AUTO in game' in (ds(slot, 'wait', 'AUTO in game', '240') or '')
try:
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep3-28h'], check=True, capture_output=True)
    RUN.mkdir(parents=True, exist_ok=True); shutil.copy(W / 'world/build/openstrand-server.exe', RUN / 'openstrand-server.exe')
    # Rankings off (with them on, s0 crashed in the game's reader for gateway answers).
    runtime.spawn(['./openstrand-server.exe', '--port', str(PORT), '--data', 'world.json', '--log', 'events.log', '--trace', 'calls.log', '--prefix', KEY, '--relay-port', str(RPORT), '--relay-key', KEY,
                      '--name', 'Locker', '--policy', 'friends', '--policy-set', 'rankings=off'], cwd=RUN, stdin=subprocess.DEVNULL, stdout=open(RUN / 'server.out', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
    check('server_listening', bool(until(lambda: 'listening' in (RUN / 'server.out').read_text(), 15, .4)))
    for i, (who, shown) in enumerate(zip(ACCOUNTS, ('Host%20Sam', 'Visiting%20Sam'))):
        ids[i] = http('GET', f'/k/{who}/auth/ds?provider=steam&display_name={shown}&code=00').get('user', {}).get('id', ''); tokens[i] = http('POST', '/coop/notice-token', {'player': who}).get('token')
    standin = http('GET', '/k/standin/auth/ds?provider=steam&display_name=Stand%20In&code=00'); stoken = standin.get('session', {}).get('token', ''); sid_standin = standin.get('user', {}).get('id', '')
    check('accounts', all(ids) and bool(stoken))
    # A: the stand-in leaves a case at Lake Knot before either game launches, so the visitor's first find for it hands it
    # over (the server hands the case in every later find; deposited it just after the visitor's ask).
    QID0, AREA0, FAC0 = 226, 22123, 226   # ep3-28h at Lake Knot (every run's find_body and reader)
    a = gate('addMissions', {'ms': [{'mid': 0, 'qid': QID0, 'mt': 'LostObject', 'omt': 'Private', 'aid': AREA0, 'sid': FAC0, 'eid': -1,
                                     'b': [{'nm': RESINS, 'ui': 0, 'x': 0, 'y': 0, 'z': 0, 'a': 1.0, 'am': [], 'ret': 0}]}]}, stoken)
    id_a = (a.get('ms') or [{}])[0].get('id', ''); check('standin_deposit', bool(id_a))
    tag = base + 'b'; configure(0); configure(1)
    for s in (1, 0): check(f'in_world_s{s}', launch(s))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    check('signed_in', bool(until(lambda: all(re.search(r'ONLINE login task state \d+ step 7', log(s)) for s in (0, 1)), 120, 3)))
    # The second copy's sign-in asks Steam for its ticket; the answer also reaches the first copy (one Steam account), whose
    # login task then sat at step 3 for good (every pair: the first launched lost its sign-in). The mod puts it back.
    note('resumed', {f's{s}': log(s).count('knocked back to step 3 by a Steam ticket') for s in (0, 1)})
    check('signed_in_read', bool(until(lambda: signed_in(0) and signed_in(1), 60, 3)))
    place(1, AWAY); place(0, KNOT); place(1, KNOT_S1); time.sleep(20)
    # The place Lake Knot's terminal is to the online layer: a findMissions body with qids, sent on arrival.
    def asked():
        for body, status, _ in reversed(calls('findMissions')):
            b = inner(body)
            if b.get('qids'): return b
        return None
    found = until(asked, 60, 3); note('find_body', found)
    check('find_with_place', bool(found))
    if not found: raise SystemExit
    QID = found['qids'][0]; AREA = found.get('areaId', 0)
    fac = missions(1, QID); note('reader_s1', {k: fac.get(k) for k in ('manager', 'signed_in', 'login_step', 'm46c', 'find_in_ms', 'queued_count', 'handed_count', 'facilities', 'error')})
    check('reader_ran', 'error' not in fac and fac.get('manager') not in (None, '0x0'))
    check('signed_in_read_s1', fac.get('signed_in') is True)   # still signed in after the placements
    check('facility_found', bool(fac.get('facilities')))
    if not fac.get('facilities'): raise SystemExit
    FAC = fac['facilities'][0]['construction'] if fac.get('facilities') else -1
    # A: the visitor's game is handed the stand-in's case deposited before launch.
    check('ep3_place', (QID, AREA, FAC) == (QID0, AREA0, FAC0))
    handed = until(lambda: next((m for m in missions(1).get('handed', []) if m.get('id') == id_a), None), 120, 5)
    note('find_answers_with_a', find_answers(id_a, 0))
    note('handed_a', handed); check('visitor_handed_standin_case', bool(handed) and handed.get('sid') == FAC)
    place(0, KNOT)   # the host steps off the terminal spot
    if open_terminal(1) and not DISCOVER: pad(1, VIEW)   # VIEW is a guess: discovery leaves it out
    note('visitor_view_terminal_open', report['terminal_tries'].get('s1', -1) >= 0)
    check('visitor_back_in_play', leave_terminal(1)); place(1, KNOT_S1)
    # B: the host puts a carried case in the shared locker through the menus.
    # An ordinary crate on the host's back, as the handover smoke makes one: the kit's create (a world record 2 m behind
    # him, about 1060,410), then the game's own E pick-up. The kit's give put nothing on the porter in ep3-28h.
    ds(0, 'cmd', 'puppet.ride', 'place', '1058', '410', '143.63', '180'); time.sleep(6)
    ds(0, 'cmd', 'puppet.cargo', 'create', str(RESINS))
    check('host_crate_made', bool(until(lambda: 'CARGO create id=' in log(0), 20))); time.sleep(4)
    got = False
    for x, y, h in (('1059.10', '410', '0'), ('1060.90', '410', '180'), ('1060', '409.10', '90'), ('1060', '410.90', '270')):
        ds(0, 'cmd', 'puppet.ride', 'place', x, y, '143.63', h); time.sleep(3)
        ds(0, 'pad', 'tap C', 'wait 1500', 'tap C', 'wait 2500', 'tap E 200', 'wait 3000')
        if until(lambda: RESINS in carried(0), 8, 2): got = True; break
    check('host_carries_crate', got)
    if not got: raise SystemExit
    cargo_lines = len(re.findall(r'^CARGOSRV set down', log(0), re.M))
    adds = len(calls('addMissions'))
    check('host_terminal_open', open_terminal(0))
    if not report['host_terminal_open']: raise SystemExit
    if DISCOVER:
        note('discovery_plan', {k: v for k, v in discovery_plan().items() if k != 'steps'}); note('evidence', str(EV))
        note('discovery_reader_s0', {k: missions(0).get(k) for k in ('signed_in', 'queued_count', 'handed_count')})
        report['discovery'] = discover(0, 'disc')
        if '1' in os.environ.get('LOCKER_DISCOVER_SLOTS', '0').split(','):
            leave_terminal(0); place(0, KNOT)   # off the terminal spot
            if open_terminal(1): report['discovery_s1'] = discover(1, 'disc-s1')
            else: note('discovery_s1', 'the visitor\'s terminal did not open')
            leave_terminal(1)
        note('discovery_ui_read', all(r.get('ui') for r in report['discovery'] if 'shot' in r))
        check('alive', ds(0, 'alive') == 'True' and ds(1, 'alive') == 'True')
        raise Discovered
    # The host's put, from three sources. put it (events.log: `missions from Host Sam: 1, 1 kept in shared lockers`)
    # but the check said no: the trace keeps at most 600 characters of each answer, so a mission answer with its cargo
    # never parsed as JSON. Now: (1) a parsed answer of the host's; (2) an id in a cut answer (only the host's game puts
    # after `adds`: the stand-in's deposit came before and the visitor puts nothing); (3) the server's own line, with the
    # mission id found as the one new locker mission at Lake Knot.
    known = {m.get('id') for m in gate('findMissions', {'areaId': AREA, 'qids': [QID], 'limit': 50}, stoken).get('missions', [])}
    def server_lines(): return re.findall(r'^missions from Host Sam: \d+, ([1-9]\d*) kept in shared lockers', (RUN / 'events.log').read_text(errors='replace'), re.M)
    kept_before = len(server_lines())
    def host_added():
        sent = [(body, answer) for body, status, answer in calls('addMissions')[adds:] if status == 200]
        for body, answer in sent:
            try: ms = json.loads(answer).get('ms', [])
            except Exception: ms = []
            for m in ms:
                if m.get('cr') == ids[0]: return (inner(body), dict(m, via='trace'))
        evidence = ['trace (answer cut)'] if sent else []
        if len(server_lines()) > kept_before: evidence.append('events.log')
        if not evidence: return None
        new = [m.get('id') for m in gate('findMissions', {'areaId': AREA, 'qids': [QID], 'limit': 50}, stoken).get('missions', [])
               if m.get('id') and m.get('id') not in known]
        return (inner(sent[-1][0]) if sent else {}, dict(id=new[0], via=' + '.join(evidence) + ', id from findMissions')) if len(new) == 1 else None
    ui_mark = len(log(0))
    if os.environ.get('LOCKER_PUT_PAD'): pad(0, PUT)
    else:
        plan = put_plan(); report['put'] = discover(0, 'put', plan['steps'])
        if plan['moves']:   # LOCKER_PUT_MOVE: candidates of its own instead of the two ENTERs
            seen = report['put'][-1].get('ui', '') if report['put'] else ''; moved = None
            for i, move in enumerate(plan['moves']):
                report['put'] += discover(0, 'put', [move]); ui = report['put'][-1].get('ui', '')
                if until(host_added, 4, 1): moved = dict(index=i, candidate=move['keys'][0], by='addMissions'); break
                if ui and seen and ui != seen: moved = dict(index=i, candidate=move['keys'][0], by='UI state changed', ui=ui); break
                seen = ui or seen
            note('put_move_worked', moved or 'none of LOCKER_PUT_MOVE sent addMissions or changed the UI state line')
        worked = dict(index=None, candidate='(none needed: sent on placing)', by='addMissions') if until(host_added, 3, 1) else None
        for i, confirm in enumerate([] if worked else plan['confirms']):   # placed, then a mouse-icon Confirm prompt
            report['put'] += discover(0, 'put', [confirm])
            if until(host_added, 5, 1): worked = dict(index=i, candidate=confirm['keys'][0], by='addMissions'); break
        note('put_confirm_worked', worked or 'none of LOCKER_PUT_CONFIRM sent addMissions')
        if not worked: report['put'] += discover(0, 'put', plan['cancel'])   # leave, Cancel on 'Changes will be undone'
    got = until(host_added, 60, 3)
    note('host_put_ui', re.findall(r'^UI state: .*$', log(0)[ui_mark:], re.M)[-12:])
    check('host_sent_addMissions', bool(got))
    if not got: raise SystemExit
    sent, mission = got; id_b = mission['id']; note('host_put_seen_via', mission.get('via'))
    note('host_add_body', {k: (sent.get('ms') or [{}])[0].get(k) for k in ('mt', 'omt', 'sid', 'qid', 'eid', 'dsi', 'b', 'si')})
    check('kept_as_locker', bool(next((m for m in gate('findMissions', {'areaId': AREA, 'qids': [QID], 'limit': 50}, stoken).get('missions', []) if m.get('id') == id_b), None)))
    check('not_shared_as_set_down', len(re.findall(r'^CARGOSRV set down', log(0), re.M)) == cargo_lines)
    check('host_back_in_play', leave_terminal(0)); place(0, KNOT)   # out of the terminal and off its spot
    finds = len(calls('findMissions'))
    # The visitor's game asks for Lake Knot again only on its own timer (up to 1200 s; a trip away and back does not).
    if os.environ.get('LOCKER_PART_B', '1') == '0':
        note('visitor_handed_host_case', "skipped: LOCKER_PART_B=0 (waits for the visitor's own find timer, up to 1200 s)")
        check('alive', ds(0, 'alive') == 'True' and ds(1, 'alive') == 'True')
        raise Skipped
    # Wait by the visitor's own clock, not a real-time bound: poll his find_in_ms until it wraps (a new find) and he is
    # handed the case. A clock that stands still for a minute means his game is not in play: put it back.
    check('visitor_in_play_for_wait', leave_terminal(1))
    first = missions(1).get('find_in_ms') or 0; wait_s = first / 1000 * 1.5 + 180; note('visitor_find_wait_s', round(wait_s))
    clock = dict(last=first, still_since=time.monotonic(), wrapped=None, stalls=0, samples=[])
    def visitor_handed():
        r = missions(1); now = r.get('find_in_ms')
        if any(m.get('id') == id_b for m in r.get('handed', [])): return True
        if now is not None:
            if clock['wrapped'] is None and now > clock['last'] + 5000: clock['wrapped'] = round(time.monotonic() - started)
            if now != clock['last']: clock['still_since'] = time.monotonic()
            elif time.monotonic() - clock['still_since'] > 60:
                clock['stalls'] += 1; leave_terminal(1); clock['still_since'] = time.monotonic()
            clock['last'] = now
            if len(clock['samples']) < 200: clock['samples'].append([round(time.monotonic() - started), now])
        if clock['wrapped'] is not None and time.monotonic() - started > clock['wrapped'] + 60:
            return 'his find came and went without the case'   # stops the wait; not a pass
        return None
    started = time.monotonic()
    handed_b = until(visitor_handed, wait_s, 10)
    note('visitor_clock', {k: v for k, v in clock.items() if k != 'still_since'})
    check('visitor_handed_host_case', handed_b is True)
    note('find_answers_with_b', find_answers(id_b, finds))
    # not handed in 1232 s, and the trace (deleted at the end) could not say whether the visitor's game asked for
    # Lake Knot at all. Keep each findMissions after the put without account ids: when, which places, the status, the
    # answer's length (the trace keeps 600 characters) and whether it names the host's or the stand-in's case. The
    # visitor's own timer read again says whether it was reset by an ask.
    note('finds_after_put', find_rows()[finds:])
    note('reader_s1_after_wait', {k: missions(1).get(k) for k in ('find_in_ms', 'queued_count', 'handed_count')})
    takes = len(calls('setMissionProgress'))
    check('visitor_terminal_open', open_terminal(1))
    def taken_line(): return re.search(rf'^locker mission {re.escape(id_b)} taken by Visiting Sam', (RUN / 'events.log').read_text(errors='replace'), re.M)
    def visitor_took():
        for body, status, answer in calls('setMissionProgress')[takes:]:
            b = inner(body)
            if b.get('id') == id_b: return (b.get('pr'), status, 'trace')
        return ('?', 200, 'events.log') if taken_line() else None   # the trace's answers are cut at 600 characters
    if TAKE: pad(1, TAKE)
    elif report['visitor_terminal_open']:
        handed = [m.get('id') for m in missions(1).get('handed', [])]
        auto = handed.index(id_b) if id_b in handed else None
        note('take_row', {'row': int(os.environ.get('LOCKER_TAKE_ROW') or (1 if auto is None else auto)),
                          'from': 'LOCKER_TAKE_ROW' if os.environ.get('LOCKER_TAKE_ROW') else ('the handed list' if auto is not None else 'default 1'),
                          'handed_order': ['host_case' if i == id_b else 'standin_case' if i == id_a else 'other' for i in handed]})
        plan = take_plan(row=auto); report['take_steps'] = discover(1, 'take', plan['steps']); worked = None
        for i, confirm in enumerate([] if until(visitor_took, 3, 1) else plan['confirms']):
            report['take_steps'] += discover(1, 'take', [confirm])
            if until(visitor_took, 5, 1): worked = dict(index=i, candidate=confirm['keys'][0]); break
        note('take_confirm_worked', worked or ('none needed' if until(visitor_took, 1, 1) else 'none of LOCKER_TAKE_CONFIRM took it'))
        if not until(visitor_took, 1, 1): report['take_steps'] += discover(1, 'take', plan['cancel'])
    took = until(visitor_took, 60, 3); note('take', took)
    check('visitor_took', bool(took) and took[1] == 200 and bool(taken_line()))
    # Only after the visitor's take: a visitor that never took it, so this stand-in call was the FIRST take
    # (`locker mission .. taken by Stand In`) and the server's automatic like on it passed host_liked.
    if report['visitor_took']:
        check('second_take_refused', gate('setMissionProgress', {'cr': ids[0], 'id': id_b, 'pr': 'Progress'}, stoken, raw=True).get('status') == 409)
    else: note('second_take_refused', 'skipped: the visitor never took it (a stand-in take would be the first)')
    # The server marks the case used by the visitor (world.json: state Used, worker the visitor): required. Whether the
    # host's game reads it (getOrderedMissions) is its own timer's business: saw no read in 900 s while the host
    # was in play. Observed, with each read's time, status and answer length (the trace keeps 600 characters).
    def server_used():
        try: w = json.loads((RUN / 'world.json').read_text())
        except Exception: return None
        return next((m for m in w.get('lockers', {}).get('missions', []) if m.get('id') == id_b and m.get('state') == 'Used' and m.get('worker') == ids[1]), None)
    check('server_marks_used', bool(until(server_used, 30, 3)))
    taken_at = time.time()
    def ordered_rows():
        path = RUN / 'calls.log'; rows = []
        for l in (path.read_text(errors='replace').splitlines() if path.exists() else []):
            m = re.match(r'^(\d+) POST \S*/e/getOrderedMissions (.*) -> (\d+) (.*)$', l)
            if m: rows.append(dict(t=int(m.group(1)), status=int(m.group(3)), answer_chars=len(m.group(4)), names_host_case=id_b in m.group(4)))
        return rows
    read = until(lambda: next((r for r in ordered_rows() if r['status'] == 200 and r['names_host_case']), None), int(os.environ.get('LOCKER_HOST_READ_S', '900')), 10)
    note('host_reads_it', dict(result='observed' if read else 'not observed (the host game\'s own timer)',
                               seconds_after_take=round(read['t'] - taken_at) if read else None, waited_s=round(time.time() - taken_at),
                               reads=[r for r in ordered_rows() if r['t'] >= int(taken_at) - 120][-12:]))
    def liked():
        try: w = json.loads((RUN / 'world.json').read_text())
        except Exception: return None
        return [l for l in w.get('likes', []) if l.get('object') == id_b and l.get('to') == ids[0] and l.get('from') == ids[1]] or None   # the visitor's
    check('host_liked', bool(until(liked, 60, 5)))
    note('game_sendLike', [inner(b) for b, s, a in calls('sendLike') if id_b in b][-3:])
    note('host_reader_after', {k: missions(0).get(k) for k in ('queued_count', 'handed_count')})
    note('server_events', [l for l in (RUN / 'events.log').read_text(errors='replace').splitlines() if 'locker' in l or 'missions from' in l][-12:])
    check('alive', ds(0, 'alive') == 'True' and ds(1, 'alive') == 'True')
except SystemExit: ok = False
except (Discovered, Skipped): pass   # discovery mode or LOCKER_PART_B=0: the checks made and the ending decide the verdict
except Exception as error:
    import traceback; ok = False; report['error'] = traceback.format_exc()[-600:]
finally:
    runtime.cleanup(mods, originals, check); report['ending'] = runtime.ending
    report['pass'] = ok; report['seconds'] = round(time.time() - t0)
    print(json.dumps(report, indent=1, ensure_ascii=False)); sys.exit(0 if ok else 1)
