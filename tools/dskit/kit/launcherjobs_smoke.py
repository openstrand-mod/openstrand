#!/usr/bin/env python3
"""The launcher's Jobs tab, live, end to end: the real launcher window against a real server, then both copies launched
with the job the tab queued (mod feature launcher-jobs; its launcher/README.md "Jobs tab"). Usage: launcherjobs_smoke.py TAG [--dry|--plan] (dskit smoke launcherjobs TAG).

The Jobs tab has no command-line switch and no test hook: it works only in the window, and only after that window
hosted or joined a group ("Host or join a group server first"). So the smoke drives the window, with window messages
only (launcher_ui.py: no mouse, no keys, no focus; the window starts minimized and not active, LAUNCHERJOBS_SHOW 7):
controls by the dialog ids of launcher/main.cpp's enum (read from the checkout at run time), a press as its WM_COMMAND,
the tab by TCM_SETCURFOCUS, rows and texts read back with LB_GETTEXT / WM_GETTEXT. First run of this route: every step
that only the window can show is soft (recorded in `steps`, named in `soft_failed`, never in `pass`).

Before the window: s0's launcher.ini gets a group key when it has none (the window hosts with the kept key, not
--dev-session) and no queue; the checkout's openstrand-server.exe on loopback with the launcher's group-host command line
(port 49100, prefix and relay key w<group key>) and the rules job_actions=message, job_board=off; a second server
(LAUNCHERJOBS_SRC_PORT, 47987; job_actions=weather) only to make the DSJ1- string of a job the first server forbids.
A job token that may publish for `jobauthor`; `Smoke launcher job` (convoy, a message trigger) published on the server.

The window (s0's launcher, --dev-direct --prepare-only --group-host, s0's isolation environment):
- Play: `Start group server and play` pressed: "Configuration prepared; no game started." (no game: --prepare-only).
- Jobs tab: the list shows the published job; the Race filter hides it ("No jobs match this filter."), All shows it.
- its row chosen: the details name it; Like: "Saved: 1 likes." and the SERVER lists 1 like; Refresh, the row again: Unlike
  is offered (the like is this player's on the server).
- Copy DSJ1-: the CLIPBOARD is the server's string (the user's clipboard text is kept and put back).
- Import DSJ1-: a cut string is refused in a message box with the reason ("This job string is incomplete ..."); the
  server's string is taken (details shown, no Like for an imported job).
- policy: the other server's weather job imported: the note gives the rule ("job_actions rule forbids this job's
  actions", "hidden by job_board") and the mode list and Queue button are hidden; the SERVER refuses that job (403).
- Queue for next launch (the job's first allowed mode): "Queued for next group launch"; s0's LAUNCHER.INI has
  queued_job = the server's string, its mode and the server's id. The window is closed.

Then, as launchergroup: the launcher once per copy with --dev-direct --dev-start --prepare-only (s0 --group-host, s1
--group-join 127.0.0.1:49100 --dev-session KEY): s0's mod.json has `jobs`, `job` (the string) and `job_mode`, s1's has
no `job`; a prepare is not a launch, so the queue is still in launcher.ini. Only auto_continue and virtual_pad are
added; both copies launched through the test gates. s0's mod log has `JOB loaded ID vN digest D` for the published job
exactly once (and `JOBS on`), s1's none; both alive.

Not checked (gaps): the launcher clearing its queue after a successful launch, and so "not loaded again on the next
launch": the launcher clears it only when it starts the game itself, which the kit's gates do (ds.py), never the
launcher. Sort by likes, hostile mode, and Clear queue are not driven.

The end: the window closed (killed by its own pid and image if it stays), the clipboard put back, both launcher.ini
files put back byte for byte, then the standard ending (games stopped, servers stopped, configs restored, fault
records, saves compared, both slots verified, ep1)."""
import json
import smokelib
import os
import re
import subprocess
import time
import traceback
from pathlib import Path

PORT = 49100          # the launcher's server port for a host on game port 49000 (launcher/core.cpp worldPort)
AUTHOR = 'jobauthor'
TITLE = 'Smoke launcher job'
FORBIDDEN_TITLE = 'Smoke weather job'
INI_QUEUE = ('queued_job', 'queued_job_server', 'queued_job_mode')
# Every named step: (name, 'hard' = a check or require of the pass, 'soft' = recorded only, what it shows).
STEPS = (
    ('launcher_has_jobs_tab', 'hard', "the checkout's launcher is built and its source has the Jobs tab and its controls"),
    ('server_listening', 'hard', 'the group server answers on loopback'),
    ('source_server_listening', 'hard', 'the second server (only the forbidden job\'s string) answers'),
    ('job_published', 'hard', 'the smoke\'s job is on the server: id, version, digest, its DSJ1- string, 0 likes'),
    ('forbidden_job_made', 'hard', 'a weather job\'s DSJ1- string from the second server'),
    ('server_refuses_forbidden_job', 'hard', 'the group server refuses to publish the weather job (403: job_actions)'),
    ('source_server_stopped', 'hard', 'the second server stopped by its exact path'),
    ('launcher_window', 'hard', 'the launcher\'s window exists and answers'),
    ('group_hosted_in_window', 'soft', 'Play: the primary button pressed, "Configuration prepared; no game started."'),
    ('jobs_tab_open', 'soft', 'the Jobs tab is the selected tab'),
    ('job_listed', 'soft', 'the list has a row for the published job'),
    ('filter_hides_and_shows', 'soft', 'Race hides the convoy job with "No jobs match this filter."; All modes shows it'),
    ('details_shown', 'soft', 'the row chosen: the details name the job, Like is offered'),
    ('like_note', 'soft', 'Like pressed: "Saved: 1 likes."'),
    ('server_shows_like', 'hard', 'the server lists the job with 1 like'),
    ('like_persists_after_refresh', 'soft', 'Refresh and the row again: Unlike is offered, Like is not'),
    ('copy_note', 'soft', 'Copy DSJ1- pressed: "DSJ1- string copied."'),
    ('clipboard_is_server_string', 'hard', 'the clipboard text equals the server\'s DSJ1- string'),
    ('corrupt_refused_with_reason', 'soft', 'a cut string imported: a message box with the plain reason, the details unchanged'),
    ('import_accepted', 'soft', 'the server\'s string imported: the details name the job, no Like or Unlike'),
    ('policy_reason_and_actions_hidden', 'soft', 'the forbidden job imported: the rule as the reason, mode list and Queue hidden'),
    ('queued_note', 'soft', 'Queue for next launch pressed: "Queued for next group launch (MODE)"'),
    ('queue_in_launcher_ini', 'hard', 's0\'s launcher.ini: queued_job is the server\'s string, with its mode and server id'),
    ('window_closed', 'soft', 'the window closed on WM_CLOSE'),
    ('launcher_wrote_job_s0', 'hard', 's0\'s mod.json from the launcher: jobs, job (the string), job_mode'),
    ('launcher_wrote_group_s1', 'hard', 's1\'s mod.json from the launcher: a group config'),
    ('no_job_for_other_player', 'hard', 's1\'s mod.json has no job: the queue is this install\'s'),
    ('queue_kept_by_prepare_only', 'hard', 'the queue is still in launcher.ini after a prepare (not a launch)'),
    ('in_world_s1', 'hard', 's1 loaded'), ('in_world_s0', 'hard', 's0 loaded'), ('both_shown', 'hard', 'each shows the other'),
    ('jobs_on_s0', 'hard', 's0\'s mod log: JOBS on'),
    ('queued_job_loaded_once_s0', 'hard', 's0\'s mod log: `JOB loaded ID vN` for the published job, exactly one JOB loaded line'),
    ('loaded_digest_is_servers', 'hard', 'that line\'s digest is the server\'s'),
    ('no_job_loaded_s1', 'hard', 's1\'s mod log has no JOB loaded line'),
    ('alive', 'hard', 'both games alive'),
    ('launcher_exited', 'hard', 'no launcher of this run is left running'),
    ('clipboard_restored', 'soft', 'the clipboard text as before the run'),
    ('launcher_ini_restored', 'hard', 'both launcher.ini files byte for byte as before'),
)
GAPS = ('the launcher clears its queue only when it starts the game itself (not with --prepare-only): through the test gates '
        'the consumption after a successful group launch, and no load on the following launch, are not checked',
        'sort by likes, hostile mode and Clear queue are not driven',
        'first run pending: whether LB_GETTEXT/WM_GETTEXT/TCM_SETCURFOCUS reach this window as expected is unproven')


# -- game-free helpers (tests) ------------------------------------------------------------------------------------------
def control_ids(source):
    """The dialog ids of the launcher's controls: the anonymous enum of launcher/main.cpp that starts `Name=101`."""
    m = re.search(r'enum\s*\{\s*(Name\s*=\s*\d+.*?)\}\s*;', source, re.S)
    if not m:
        raise ValueError('launcher/main.cpp: no control id enum (enum {Name=101,...})')
    ids, value = {}, 0
    for item in m.group(1).split(','):
        item = item.strip()
        if not item:
            continue
        name, _, given = item.partition('=')
        value = int(given, 0) if given.strip() else value + 1
        ids[name.strip()] = value
    return ids


def tab_names(source):
    """The launcher's tabs, in order (main.cpp TabNames); Jobs is one of the tiles under More."""
    found = re.search(r'TabNames\[\]=\{([^}]*)\}', source)
    if not found:
        raise ValueError('launcher/main.cpp: no tab list')
    return re.findall(r'L"([^"]*)"', found.group(1))


def ini_get(text, section, key):
    """As the launcher's strand::iniGet: the trimmed value of KEY in [SECTION], '' when absent."""
    inside = False
    for row in text.splitlines():
        row = row.strip()
        if row.startswith('['):
            inside = row == f'[{section}]'; continue
        name, eq, value = row.partition('=')
        if inside and eq and name.strip() == key:
            return value.strip()
    return ''


def ini_set(text, section, key, value):
    """KEY=VALUE in [SECTION] (replaced, else added after the section's last row; the section added when missing)."""
    if any(c in value for c in '\r\n'):
        raise ValueError('a setting with a line break')
    newline = '\r\n' if '\r\n' in text else '\n'
    rows = text.splitlines(); inside, header, last = False, -1, -1
    for i, row in enumerate(rows):
        r = row.strip()
        if r.startswith('['):
            inside = r == f'[{section}]'
            if inside:
                header = last = i
            continue
        if not inside:
            continue
        if r:
            last = i
        name, eq, _ = r.partition('=')
        if eq and name.strip() == key:
            rows[i] = f'{key}={value}'
            return newline.join(rows) + newline
    if header < 0:
        rows += [f'[{section}]', f'{key}={value}']
    else:
        rows.insert(last + 1, f'{key}={value}')
    return newline.join(rows) + newline


def group_secret(text):
    """The launcher's kept group key (settingNumber, at most 32 bits), 0 when none."""
    v = ini_get(text, 'launcher', 'group_secret')
    return int(v) if v.isdigit() and len(v) <= 15 and 0 < int(v) <= 0xffffffff else 0


def seeded_ini(text, secret):
    """s0's launcher.ini for the run: the group key (kept when it has one) and no queued job."""
    if not group_secret(text):
        text = ini_set(text, 'launcher', 'group_secret', str(secret))
    for key in INI_QUEUE:
        if ini_get(text, 'launcher', key):
            text = ini_set(text, 'launcher', key, '')
    return text


def queue_of(text):
    return dict(paste=ini_get(text, 'launcher', 'queued_job'), server=ini_get(text, 'launcher', 'queued_job_server'),
                mode=ini_get(text, 'launcher', 'queued_job_mode'))


def corrupted(paste):
    """A job string cut short: its checksum no longer fits (the mod's reader: "This job string is incomplete ...")."""
    return paste[:max(6, len(paste) - 9)]


def mode_of(label):
    """The job_mode of a row of the tab's mode list (Convoy is the mod's coop)."""
    label = (label or '').strip().lower()
    return 'coop' if label == 'convoy' else label if label in ('race', 'hostile') else None


def job_row(rows, title):
    """The index of the list row of the job TITLE (Listed::text starts `TITLE by AUTHOR | `), or None."""
    for i, row in enumerate(rows or []):
        if row and row.startswith(title + ' by '):
            return i
    return None


def loaded_lines(log):
    """The mod's `JOB loaded ID vN digest D tier T` lines (jobrunner.cpp), in order."""
    return [dict(id=m[0], version=int(m[1]), digest=m[2], tier=m[3])
            for m in re.findall(r'^JOB loaded (\S+) v(\d+) digest ([0-9a-f]+) tier (\S+)', log, re.M)]


def loaded_once(log, job_id, version):
    lines = loaded_lines(log)
    return len(lines) == 1 and lines[0]['id'] == job_id and lines[0]['version'] == version


def smoke_job(weather=False):
    """The job the smoke publishes: a convoy line of three checkpoints with a message trigger (the `message` tier); with
    WEATHER a rain is added (the `weather` tier, which the group server's rules forbid)."""
    at = lambda m: [1145.0 + m, 165.0, 295.0]   # presence axes (x, y up, z): open ground at Lake Knot (jobs_smoke)
    do = [dict(message='On the line.')] + ([dict(rain=dict(seconds=60))] if weather else [])
    return dict(format=1, name=FORBIDDEN_TITLE if weather else TITLE, text='The kit smoke: the launcher\'s Jobs tab.', modes=['coop'],
                team=dict(min=1, max=8), start=dict(at=at(0), radius=8, countdown=True),
                checkpoints=[dict(id='c1', at=at(20), radius=10, name='Ridge'), dict(id='c2', at=at(40), radius=10, name='Pass'),
                             dict(id='c3', at=at(60), radius=10, name='End')],
                areas=[dict(id='a1', circle=dict(at=at(30), radius=8))],
                stages=[dict(id='s1', objectives=[dict(reach=['c1', 'c2', 'c3'], order=True)])],
                triggers=[dict(id='t1', when=dict(enter='a1'), do=do)])


def server_arguments(port, key, policy):
    """launcher/core.cpp worldArguments for a group host, bound to loopback, with the smoke's rules."""
    args = ['./openstrand-server.exe', '--port', str(port), '--bind', '127.0.0.1', '--prefix', key, '--data', 'world.json', '--idle-exit', '21600',
            '--relay-port', str(port), '--relay-key', key, '--log', 'events.log', '--policy', 'friends']
    for rule in policy:
        args += ['--policy-set', rule]
    return args


def launcher_arguments(slot, game, secret=None, window=False):
    """The launcher's command line for a copy: the window (s0 as the group's host) or a headless prepare."""
    args = ['--dev-direct', '--game-dir', game, '--data-dir', game, '--prepare-only']
    if window:
        return args + ['--group-host']
    return args + ['--dev-start'] + (['--group-host'] if slot == 0 else ['--group-join', f'127.0.0.1:{PORT}', '--dev-session', str(secret)])


def plan_extra():
    return dict(copies=2, launcher='launcher/build/openstrand.exe (the window by window messages: launcher_ui.py)',
                server=dict(port=PORT, rules=['rankings=off', 'job_actions=message', 'job_board=off'],
                            second=dict(port=int(os.environ.get('LAUNCHERJOBS_SRC_PORT', '47987')), rules=['rankings=off', 'job_actions=weather'])),
                steps=[dict(step=n, kind=k, shows=t) for n, k, t in STEPS], hard_steps=[n for n, k, _ in STEPS if k == 'hard'],
                soft_steps=[n for n, k, _ in STEPS if k == 'soft'], gaps=list(GAPS),
                restores=['both launcher.ini files', 'the clipboard text', 'both mod.json (the standard ending)'])


def main():
    from feature_smoke import entry
    entry('launcherjobs', __doc__, __file__, extra=plan_extra)
    import sys
    import kitenv
    from group_live import Live, until, PY
    sys.path.insert(0, kitenv.DS)
    live = Live('launcherjobs', sys.argv[1], PORT)
    runtime, mods, originals = live.runtime, live.mods, live.originals
    check, report, log = live.check, live.report, live.log
    W, TOOLS, LAB = Path(kitenv.W), Path(kitenv.TOOLS), live.lab
    LAUNCHER = W / 'launcher/build/openstrand.exe'
    SRC_PORT = int(os.environ.get('LAUNCHERJOBS_SRC_PORT', '47987'))
    SRC_RUN = live.run.with_name(live.run.name + '-src'); SRC_KEY = 'src' + re.sub(r'\W', '', sys.argv[1])
    inis = [LAB / f's{s}/launcher.ini' for s in (0, 1)]
    ini_before = [p.read_bytes() if p.exists() else None for p in inis]
    report['steps'] = []; report['soft_failed'] = []; report['gaps'] = list(GAPS)
    state = dict(pid=None, clipboard=None, clipboard_read=False)
    win = smokelib.win

    def step(name, ok, **evidence):
        """A soft step: recorded with its evidence; a failure is named in soft_failed and the run goes on."""
        report['steps'].append(dict(step=name, ok=bool(ok), **evidence))
        if not ok:
            report['soft_failed'].append(name)
        return bool(ok)

    def isolation(slot):
        from common import load_profile
        from redirect_support import redirect_env
        env = redirect_env(load_profile(), LAB / f's{slot}')
        return dict(os.environ, **env, WSLENV=':'.join(filter(None, [os.environ.get('WSLENV', '')] + list(env))))

    def ui(op, env=None, timeout=60, **arguments):
        """One launcher_ui.py call (native Windows Python); a failure is an `error`, never an exception."""
        try:
            r = subprocess.run(PY + [win(TOOLS / 'launcher_ui.py'), op], input=json.dumps(arguments).encode(), capture_output=True,
                               timeout=timeout, env=env, cwd='/mnt/c')
            return json.loads(r.stdout.decode('utf-8')) if r.returncode == 0 and r.stdout else dict(error=r.stderr.decode(errors='replace')[-300:] or 'no answer')
        except Exception as e:
            return dict(error=str(e)[-300:])

    def snap(**what):
        return ui('snapshot', pid=state['pid'], **what)

    def press(name):
        return ui('click', pid=state['pid'], id=ID[name])

    def seen(pred, seconds, **what):
        """The first snapshot PRED accepts, else the last one."""
        last = {}
        def look():
            nonlocal last
            last = snap(**what)
            return last if 'error' not in last and pred(last) else None
        return until(look, seconds, .5) or last

    def texts(s, *names):
        return {n: (s.get('texts') or {}).get(str(ID[n])) for n in names}

    def boxes(s):
        return [dict(title=b.get('title'), texts=b.get('texts')) for b in s.get('boxes') or []]

    def clear_boxes(where):
        """Message boxes left open are recorded and closed (their first button), so the next step is not held."""
        s = snap()
        for _ in s.get('boxes') or []:
            report.setdefault('boxes_closed', []).append(dict(at=where, box=boxes(s)))
            ui('dismiss', pid=state['pid']); time.sleep(.5); s = snap()

    def at(port, key, method, path, body=None, token='', header='Authorization'):
        kept = live.port, live.key
        live.port, live.key = port, key
        try:
            return live.http(method, path, body, token, header)
        finally:
            live.port, live.key = kept

    def publish(port, key, job, player=AUTHOR):
        token = at(port, key, 'POST', '/coop/job-token', dict(player=player, publish=True))['token']
        return at(port, key, 'POST', '/coop/job-publish', dict(player=player, job=job), token, 'X-Coop-Job-Token')

    def listed(job_id):
        return next((j for j in live.http('GET', '/coop/jobs?sort=new&mode=').get('jobs', []) if j.get('id') == job_id), None)

    def start_server(run, port, key, policy):
        import shutil
        run.mkdir(parents=True, exist_ok=False); shutil.copy(W / 'world/build/openstrand-server.exe', run / 'openstrand-server.exe')
        with open(run / 'server.out', 'w') as output:
            runtime.spawn(server_arguments(port, key, policy), cwd=run, stdin=subprocess.DEVNULL, stdout=output, stderr=subprocess.STDOUT, start_new_session=True)
        return until(lambda: 'listening' in (run / 'server.out').read_text(), 15, .4)

    def stop_server(run):
        path = win(run / 'openstrand-server.exe').replace("'", "''")
        script = f"Get-Process openstrand-server -ErrorAction SilentlyContinue | Where-Object {{ $_.Path -eq '{path}' }} | Stop-Process -Force -ErrorAction Stop"
        return subprocess.run(['powershell.exe', '-NoProfile', '-Command', script], capture_output=True, timeout=60).returncode == 0

    def prepare(slot, secret):
        """The launcher writes this copy's config and exits (no game, no window). Time-limited: an error dialog would block."""
        p = subprocess.Popen([str(LAUNCHER)] + launcher_arguments(slot, win(LAB / f's{slot}'), secret), env=isolation(slot), cwd='/mnt/c',
                             stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            return p.wait(timeout=60)
        except subprocess.TimeoutExpired:
            p.kill(); return 'timeout (an error dialog?)'

    def window_stage(job, paste, forbidden):
        """The Jobs tab in the launcher's window. Returns the queue read from s0's launcher.ini."""
        started = ui('start', env=isolation(0), exe=win(LAUNCHER), args=launcher_arguments(0, win(LAB / 's0'), window=True),
                     show=int(os.environ.get('LAUNCHERJOBS_SHOW', '7')))
        report['launcher_start'] = started; state['pid'] = started.get('pid')
        first = seen(lambda s: s.get('window'), 30) if state['pid'] else started
        report['launcher_first'] = dict(window=first.get('window'), tab=first.get('tab'), tabs=first.get('tabs'), boxes=boxes(first), error=first.get('error'))
        live.require('launcher_window', bool(first.get('window')))
        clear_boxes('start')
        # Play: host the group from this window (the tab's server is the one this window last hosted or joined).
        before = mods[0].stat().st_mtime_ns
        label = texts(snap(texts=[ID['Primary']]), 'Primary')['Primary']
        press('Host'); pressed = press('Primary')   # the first screen, then the step
        s = seen(lambda s: 'Configuration prepared' in (texts(s, 'Status')['Status'] or '') or s.get('boxes'), 45, texts=[ID['Status']])
        step('group_hosted_in_window', 'Configuration prepared' in (texts(s, 'Status')['Status'] or '') and not s.get('boxes'),
             button=label, pressed=pressed, status=texts(s, 'Status')['Status'], boxes=boxes(s), config_written=mods[0].stat().st_mtime_ns != before)
        clear_boxes('host')
        # The Jobs tab: its list is read from the server when the tab opens.
        moved = ui('tab', pid=state['pid'], index=TAB); time.sleep(1); press('SubJobs')
        s = seen(lambda s: s.get('tab') == TAB, 20)
        step('jobs_tab_open', s.get('tab') == TAB, asked=moved, tab=s.get('tab'), tabs=s.get('tabs'))
        jobs_view = dict(texts=[ID[n] for n in ('JNote', 'JDetails', 'JQueued')], lists=[ID['JList']], combos=[ID['JMode'], ID['JFilter'], ID['JSort']],
                         visible=[ID[n] for n in ('JLike', 'JUnlike', 'JCopy', 'JMode', 'JQueue', 'JList', 'JImport', 'JPaste')])
        rows = lambda s: ((s.get('lists') or {}).get(str(ID['JList'])) or {}).get('rows') or []
        vis = lambda s, n: (s.get('visible') or {}).get(str(ID[n]))
        note = lambda s: texts(s, 'JNote')['JNote'] or ''
        details = lambda s: texts(s, 'JDetails')['JDetails'] or ''
        s = seen(lambda s: job_row(rows(s), TITLE) is not None, 20, **jobs_view)
        step('job_listed', job_row(rows(s), TITLE) is not None, rows=rows(s), note=note(s), boxes=boxes(s))
        clear_boxes('list')
        # Filter: Race (row 2) hides a convoy job; All modes (row 0) shows it again.
        a = ui('combo', pid=state['pid'], id=ID['JFilter'], index=2)
        hidden = seen(lambda s: not rows(s) and 'No jobs match' in note(s), 15, **jobs_view)
        b = ui('combo', pid=state['pid'], id=ID['JFilter'], index=0)
        s = seen(lambda s: job_row(rows(s), TITLE) is not None, 15, **jobs_view)
        step('filter_hides_and_shows', not rows(hidden) and 'No jobs match' in note(hidden) and job_row(rows(s), TITLE) is not None,
             asked=[a, b], race_rows=rows(hidden), race_note=note(hidden), all_rows=rows(s))

        def choose():
            index = job_row(rows(snap(**jobs_view)), TITLE)
            asked = ui('select', pid=state['pid'], id=ID['JList'], index=index) if index is not None else dict(error='no row for the job')
            return asked, seen(lambda s: TITLE in details(s) and (vis(s, 'JLike') or vis(s, 'JUnlike')), 15, **jobs_view)
        asked, s = choose()
        step('details_shown', TITLE in details(s) and bool(vis(s, 'JLike')), asked=asked, details=details(s)[:400], like=vis(s, 'JLike'),
             unlike=vis(s, 'JUnlike'), copy=vis(s, 'JCopy'), note=note(s), boxes=boxes(s))
        clear_boxes('details')
        # Like: the note, and the server's own list.
        pressed = press('JLike')
        s = seen(lambda s: note(s).startswith('Saved:') or s.get('boxes'), 15, **jobs_view)
        step('like_note', note(s).startswith('Saved: 1 likes'), pressed=pressed, note=note(s), boxes=boxes(s))
        clear_boxes('like')
        row = until(lambda: (lambda r: r if r and r.get('likes') == 1 else None)(listed(job['id'])), 10) or listed(job['id'])
        report['server_job_after_like'] = row
        check('server_shows_like', bool(row) and row.get('likes') == 1)
        pressed = press('JRefresh'); time.sleep(1.5)
        asked, s = choose()
        step('like_persists_after_refresh', bool(vis(s, 'JUnlike')) and not vis(s, 'JLike'), refresh=pressed, asked=asked, like=vis(s, 'JLike'),
             unlike=vis(s, 'JUnlike'), rows=rows(s))
        # Copy: the clipboard is the server's string. The user's clipboard text is put back at the end.
        kept = ui('clipboard'); state['clipboard'], state['clipboard_read'] = kept.get('text'), 'error' not in kept
        pressed = press('JCopy')
        clip = until(lambda: (lambda c: c if c.get('text') == paste else None)(ui('clipboard')), 10) or ui('clipboard')
        s = snap(**jobs_view)
        step('copy_note', 'copied' in note(s), pressed=pressed, note=note(s), boxes=boxes(s))
        report['clipboard'] = dict(length=len(clip.get('text') or ''), server_length=len(paste), head=(clip.get('text') or '')[:24], error=clip.get('error'))
        check('clipboard_is_server_string', clip.get('text') == paste)
        clear_boxes('copy')
        # Import: a cut string is refused with the reason; the whole string is taken.
        was = details(snap(**jobs_view))
        typed = ui('settext', pid=state['pid'], id=ID['JPaste'], text=corrupted(paste)); pressed = press('JImport')
        s = seen(lambda s: s.get('boxes'), 15, **jobs_view)
        reason = ' '.join(t for b in s.get('boxes') or [] for t in b.get('texts') or [])
        step('corrupt_refused_with_reason', 'incomplete' in reason and details(s) == was, typed=typed, pressed=pressed, boxes=boxes(s), reason=reason[:300],
             details_unchanged=details(s) == was)
        clear_boxes('corrupt import')
        typed = ui('settext', pid=state['pid'], id=ID['JPaste'], text=forbidden); pressed = press('JImport')
        s = seen(lambda s: FORBIDDEN_TITLE in details(s) or s.get('boxes'), 15, **jobs_view)
        step('policy_reason_and_actions_hidden', FORBIDDEN_TITLE in details(s) and 'job_actions rule forbids' in note(s) and 'hidden by job_board' in note(s)
             and vis(s, 'JMode') is False and vis(s, 'JQueue') is False,
             typed=typed, pressed=pressed, note=note(s), mode_list=vis(s, 'JMode'), queue=vis(s, 'JQueue'), details=details(s)[:300], boxes=boxes(s))
        clear_boxes('forbidden import')
        typed = ui('settext', pid=state['pid'], id=ID['JPaste'], text=paste); pressed = press('JImport')
        s = seen(lambda s: TITLE in details(s) and FORBIDDEN_TITLE not in details(s) or s.get('boxes'), 15, **jobs_view)
        step('import_accepted', TITLE in details(s) and FORBIDDEN_TITLE not in details(s) and not vis(s, 'JLike') and not vis(s, 'JUnlike') and not s.get('boxes'),
             typed=typed, pressed=pressed, details=details(s)[:400], like=vis(s, 'JLike'), unlike=vis(s, 'JUnlike'), queue=vis(s, 'JQueue'), boxes=boxes(s))
        clear_boxes('import')
        # Queue: the first allowed mode of the list, as it stands.
        combo = (s.get('combos') or {}).get(str(ID['JMode'])) or {}
        chosen = combo.get('rows', [None])[combo.get('selected', 0)] if combo.get('rows') and 0 <= combo.get('selected', -1) < len(combo['rows']) else None
        pressed = press('JQueue')
        s = seen(lambda s: (texts(s, 'JQueued')['JQueued'] or '').startswith('Queued for next group launch') or s.get('boxes'), 20, **jobs_view)
        step('queued_note', (texts(s, 'JQueued')['JQueued'] or '').startswith('Queued for next group launch'), mode_row=chosen, pressed=pressed,
             queued=texts(s, 'JQueued')['JQueued'], note=note(s), boxes=boxes(s))
        clear_boxes('queue')
        queue = until(lambda: (lambda q: q if q['paste'] else None)(queue_of(inis[0].read_text(errors='replace'))), 5) or queue_of(inis[0].read_text(errors='replace'))
        report['queue'] = dict(mode=queue['mode'], server=queue['server'], paste_length=len(queue['paste']), mode_row=chosen)
        live.require('queue_in_launcher_ini', queue['paste'] == paste and queue['mode'] in ('coop', 'race', 'hostile') and bool(queue['server'])
                     and (mode_of(chosen) in (None, queue['mode'])))
        closed = ui('close', pid=state['pid'], seconds=10)
        step('window_closed', closed.get('exited') is True, answer=closed)
        return queue

    def end_launcher():
        """No launcher of this run stays: closed, else killed by its pid and image."""
        if not state['pid']:
            return True
        if ui('alive', pid=state['pid']).get('alive') is False:
            return True
        clear_boxes('end')
        if ui('close', pid=state['pid'], seconds=8).get('exited'):
            return True
        report['launcher_killed'] = ui('kill', pid=state['pid'], exe=win(LAUNCHER))
        time.sleep(1)
        return ui('alive', pid=state['pid']).get('alive') is False

    def restore_inis():
        same = True
        for path, before in zip(inis, ini_before):
            try:
                if before is None:
                    path.unlink(missing_ok=True)
                elif not path.exists() or path.read_bytes() != before:
                    temp = path.with_suffix('.tmp'); temp.write_bytes(before); temp.replace(path)
                same = same and ((before is None and not path.exists()) or path.read_bytes() == before)
            except OSError:
                same = False
        return same

    try:
        source = (W / 'launcher/main.cpp').read_text(errors='replace')
        ID, tabs = control_ids(source), tab_names(source)
        needed = ('Host', 'SubJobs', 'Primary', 'Status', 'JList', 'JSort', 'JFilter', 'JRefresh', 'JDetails', 'JPaste', 'JImport', 'JCopy', 'JLike', 'JUnlike', 'JMode',
                  'JQueue', 'JNote', 'JQueued')
        report['launcher_source'] = dict(tabs=tabs, missing=[n for n in needed if n not in ID])
        live.require('launcher_has_jobs_tab', LAUNCHER.is_file() and 'More' in tabs and all(n in ID for n in needed))
        TAB = tabs.index('More')
        live.savebase(('ep3-28h',))
        # s0's launcher.ini: a group key the window hosts with, and no queue left from before.
        text = ini_before[0].decode('utf-8', 'replace') if ini_before[0] is not None else ''
        seeded = seeded_ini(text, 100000 + int(time.time()) % 800000)
        if seeded != text:
            temp = inis[0].with_suffix('.tmp'); temp.write_text(seeded); temp.replace(inis[0])
        secret = group_secret(seeded); live.key = f'w{secret}'; live.relay = PORT
        report['group'] = dict(key=live.key, key_seeded=not group_secret(text))
        live.require('server_listening', start_server(live.run, PORT, live.key, ['rankings=off', 'job_actions=message', 'job_board=off']))
        live.require('source_server_listening', start_server(SRC_RUN, SRC_PORT, SRC_KEY, ['rankings=off', 'job_actions=weather']))
        # The job on the server, and the string of one its rules forbid.
        job = publish(PORT, live.key, smoke_job())
        got = live.http('GET', f"/coop/job?id={job['id']}&version={job['version']}")
        paste, row = got.get('paste', ''), listed(job['id'])
        report['job'] = dict(id=job.get('id'), version=job.get('version'), digest=job.get('digest'), tier=got.get('tier'), paste_length=len(paste), listed=row)
        live.require('job_published', paste.startswith('DSJ1-') and bool(row) and row.get('likes') == 0)
        other = publish(SRC_PORT, SRC_KEY, smoke_job(weather=True))
        forbidden = at(SRC_PORT, SRC_KEY, 'GET', f"/coop/job?id={other['id']}&version={other['version']}").get('paste', '')
        live.require('forbidden_job_made', forbidden.startswith('DSJ1-') and forbidden != paste)
        try:
            refused = 'published: ' + json.dumps(publish(PORT, live.key, smoke_job(weather=True), AUTHOR + 'two'))[:200]   # another author: one publish a minute each
        except RuntimeError as e:
            refused = str(e)[-300:]
        report['forbidden_publish'] = refused
        check('server_refuses_forbidden_job', '403' in refused)
        check('source_server_stopped', stop_server(SRC_RUN))
        queue = window_stage(job, paste, forbidden)
        # As launchergroup: the launcher writes each copy's config; s0's has the queued job.
        written = []
        for slot in (0, 1):
            before = mods[slot].stat().st_mtime_ns
            report[f'launcher_exit_s{slot}'] = prepare(slot, secret)
            c = json.loads(mods[slot].read_text()) if mods[slot].stat().st_mtime_ns != before else {}
            written.append(c)
            report[f'launcher_config_s{slot}'] = {k: (c.get(k) if k != 'job' else (c.get(k) or '')[:24]) for k in
                ('server', 'session', 'relay', 'relay_key', 'player_id', 'others', 'jobs', 'job', 'job_mode', 'job_actions', 'job_saves', 'hostile')}
            group = (report[f'launcher_exit_s{slot}'] == 0 and 'peer' not in c and c.get('server') == '127.0.0.1' and c.get('relay') == f'127.0.0.1:{PORT}'
                     and c.get('relay_key') == live.key and bool(c.get('player_id')))
            if slot == 0:
                live.require('launcher_wrote_job_s0', group and c.get('jobs') is True and c.get('job') == paste and c.get('job_mode') == queue['mode'])
            else:
                live.require('launcher_wrote_group_s1', group)
                check('no_job_for_other_player', not c.get('job'))
        check('queue_kept_by_prepare_only', queue_of(inis[0].read_text(errors='replace'))['paste'] == paste)
        for slot, c in enumerate(written):
            c.update(auto_continue=True, virtual_pad=True)   # the only additions: unattended load of the save
            temp = mods[slot].with_suffix('.tmp'); temp.write_text(json.dumps(c)); temp.replace(mods[slot])
        live.launch_both()
        # The mod loads the config's job once, when its jobs start.
        check('jobs_on_s0', bool(until(lambda: 'JOBS on' in log(0), 30)))
        until(lambda: loaded_lines(log(0)), 30)
        time.sleep(10)   # a second load would have come by now
        lines = [loaded_lines(log(s)) for s in (0, 1)]
        report['job_loaded'] = lines
        report['job_lines'] = [[l for l in log(s).splitlines() if l.startswith('JOB')][:20] for s in (0, 1)]
        live.require('queued_job_loaded_once_s0', loaded_once(log(0), job['id'], job['version']))
        check('loaded_digest_is_servers', lines[0][0]['digest'] == job.get('digest'))
        check('no_job_loaded_s1', not lines[1])
        check('alive', live.alive())
    except (Exception, SystemExit, KeyboardInterrupt):
        live.ok = False
        report['error'] = traceback.format_exc()[-1200:]
    finally:
        try:
            check('launcher_exited', end_launcher())
            if state['clipboard_read']:
                ui('clipboard_set', text=state['clipboard'])
                step('clipboard_restored', ui('clipboard').get('text') == state['clipboard'])
            if SRC_RUN.exists():
                stop_server(SRC_RUN)
        except Exception:
            check('launcher_exited', False); report['end_error'] = traceback.format_exc()[-600:]
        check('launcher_ini_restored', restore_inis())
        runtime.cleanup(mods, originals, check)
        live.finish()


if __name__ == '__main__':
    main()
