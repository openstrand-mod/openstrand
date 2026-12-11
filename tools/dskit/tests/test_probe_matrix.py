"""Game-free checks of the live matrix (kit/matrix.py, kit/probe_matrix.py): the expect grammars on a fixture of the
mod's MSTATE / SPAWNMEMBERS / PORTER lines, the row loop against a fake game (mreset between rows, a failing row does
not stop the run, a reset timeout is the row's ERROR, a crash stops the run, SKIP for reads, commands and job files
that do not exist), the reports, the row files, and the mutants each check must catch."""
# The kit reads its settings once, at import: give it a throw-away config (state in a temp folder) before anything imports it.
import atexit, json as _json, os as _os, shutil as _shutil, tempfile as _tempfile
_CFG = _tempfile.mkdtemp(prefix='dskit-test-'); atexit.register(_shutil.rmtree, _CFG, True)
with open(_os.path.join(_CFG, 'dskit.json'), 'w') as _f: _json.dump(dict(state=_os.path.join(_CFG, 'state')), _f)
for _k in ('DSKIT_STATE', 'DSKIT_SESSION', 'DSKIT_LIVE_LOCK'): _os.environ.pop(_k, None)
_os.environ['DSKIT_CONFIG'] = _os.path.join(_CFG, 'dskit.json')
import json, re, subprocess, sys, tempfile, unittest
from pathlib import Path
from unittest import mock

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import matrix as mx

# The mod's lines (mod/mstate.h): one world row, a titan group of 1 and a MULE group of 3.
FIXTURE = """\
MSTATE row=world porter_x=1145.0 porter_y=295.0 porter_z=165.0 spawnmode=on kinds=23 loaded=23 preload_ms=13800 first_key=5 reset=clean groups_live=2 godmode=on mercy=0
MSTATE row=group group=5 kind=titan owner=lab state=alive count=1 alive=1 coming=0 members=1 x=1205.0 y=295.0 z=160.0 behaviour=hold spread=30.0 move=hold target=porter aware=calm opts=aware:calm,life:150 ready_ms=120 despawn_ms=- present=1 beaten=0 expired=0 why=-
MSTATE row=member group=5 member=0 kind=titan state=fighting alive=1 x=1207.0 y=296.0 z=160.0 dist=2.2 home_dist=2.2 porter_dist=62.0 life=1500.0 life_full=1500.0 life_pct=150.0 hp_pct=100.0 aware=calm ai_alert=- ai_wanted=- ai_target=- move=hold held=1 steer=- speed_pct=- weather_off=- encounter=- dive=- fly=- ready_ms=120 despawn_ms=-
MSTATE row=group group=6 kind=mule owner=lab state=alive count=3 alive=3 coming=0 members=3 x=1170.0 y=295.0 z=164.0 behaviour=roam spread=6.0 move=roam target=porter aware=normal opts=- ready_ms=260 despawn_ms=- present=0 beaten=0 expired=0 why=-
MSTATE row=member group=6 member=0 kind=mule state=alive alive=1 x=1176.0 y=295.0 z=164.0 dist=6.0 home_dist=0.5 porter_dist=31.0 life=300.0 life_full=300.0 life_pct=100.0 hp_pct=100.0 aware=normal ai_alert=1 ai_wanted=0 ai_target=porter move=roam held=- steer=- speed_pct=100.0 weather_off=- encounter=- dive=- fly=- ready_ms=260 despawn_ms=-
MSTATE row=member group=6 member=1 kind=mule state=alive alive=1 x=1167.0 y=300.0 z=164.0 dist=5.8 home_dist=0.4 porter_dist=22.0 life=300.0 life_full=300.0 life_pct=100.0 hp_pct=100.0 aware=normal ai_alert=0 ai_wanted=0 ai_target=none move=roam held=- steer=- speed_pct=100.0 weather_off=- encounter=- dive=- fly=- ready_ms=260 despawn_ms=-
MSTATE row=member group=6 member=2 kind=mule state=alive alive=1 x=1166.0 y=291.0 z=164.0 dist=12.4 home_dist=7.0 porter_dist=21.0 life=- life_full=- life_pct=- hp_pct=- aware=normal ai_alert=- ai_wanted=- ai_target=- move=roam held=- steer=- speed_pct=- weather_off=- encounter=- dive=- fly=- ready_ms=260 despawn_ms=-
MSTATE row=end groups=2 members=4
"""
ROWS = mx.mstate_rows(FIXTURE)


class FakeGame:
    """A mod log and a clock: lab commands answered as the mod answers them; time moves only when the matrix sleeps.
    state: the MSTATE text `mstate all` answers (a function of the clock); crash_on: a command word that kills it."""
    def __init__(self, mstate=FIXTURE, reset='clean', reset_after=1.0, crash_on=None, status=None, jobs=(), members=None):
        self.log, self.t, self.sent = '', 0.0, []
        self.mstate, self.reset_state, self.reset_after, self.crash_on = mstate, reset, reset_after, crash_on
        self.dead, self.fault_count, self.status_doc, self.jobs, self.members = False, 0, status or {}, set(jobs), members
        self.pending = []   # (time, line)
    def write(self, *lines): self.log += ''.join(l + '\n' for l in lines)
    def tick(self):
        due = [p for p in self.pending if p[0] <= self.t]
        self.pending = [p for p in self.pending if p[0] > self.t]
        for _, l in due: self.write(l)
    def text(self): self.tick(); return self.log
    def send(self, file, words):
        if self.dead: return 'game exited'
        self.sent.append(' '.join([file] + list(words)))
        w = list(words)
        if file == 'puppet.cargo' and w and w[0] == self.crash_on: self.dead = True; self.fault_count = 1; return ''
        if file != 'puppet.cargo': return ''
        verb = w[0] if w else ''
        if verb == 'mreset':
            self.write('MRESET row=asked released=1 first_key=7 timeout_ms=90000')
            if self.reset_state: self.pending.append((self.t + self.reset_after, f'MRESET row=done state={self.reset_state} ms=600 first_key=7 groups=0 bosses=0 mules=0 bts=0 humans=0 drops=0 spheres=0 world=1'))
        elif verb == 'mstate': self.write(*(self.mstate(self.t) if callable(self.mstate) else self.mstate).splitlines())
        elif verb == 'spawnmembers': self.write('SPAWNMEMBERS ' + json.dumps(self.members or dict(ask='all', groups=[6], members=[])))
        elif verb == 'porterstate': self.write('PORTER ' + json.dumps(dict(position=[1146, 296, 165], alive=True, caught_seen=False, annihilations=0)))
        elif verb == 'spawn' and 'kind.dive=false' in w and w[1] == 'quad': self.write('SPAWNREG spawn quad refused: kind.dive is not an option of quad (only whale)')
        elif verb == 'spawn': self.write(f'SPAWNREG queued group 7: {w[2]} {w[1]} (roam, owner lab)')
        elif verb == 'spawned': self.write('SPAWNREG 7 gazer x1 alive 1/1 alive at 1134.0 301.0 170.0 (roam, spread 6 ground=keep) owner tag:81')
        return ''
    def alive(self): return not self.dead
    def faults(self): return self.fault_count
    def status(self): return self.status_doc
    def job_exists(self, name): return name in self.jobs
    def sleep(self, s): self.t += max(s, 0.01); self.tick()
    def now(self): return self.t


def row(id, setup=('spawn titan 1 {x+60} {y} hold',), wait=2, asserts=(('mstate all', 'group.alive==1'),), cleanup=('despawn all',)):
    return dict(id=id, setup=list(setup), wait_s=wait, asserts=[dict(read=r, expect=e) for r, e in asserts], cleanup=list(cleanup))


def run(rows, game=None, **kw):
    game = game or FakeGame(); lines = []
    m = mx.Matrix(game, rows, kw.pop('missing', ()), log=lines.append, grace_s=kw.pop('grace_s', 4), read_s=kw.pop('read_s', 3), reset_s=kw.pop('reset_s', 10), **kw)
    return m, m.run(), game, lines


# ---- the checks, each a function returning what is wrong (the mutants below must make it non-empty) ----
def grammar_problems():
    bad = []
    want = {'group.alive>=1': True, 'group#2.alive>=3': True, 'groups.alive>=3': False, 'members#2.dist<=10': False, 'any members#2.dist<=10': True,
            'member#1.0.life==150%': True, 'members#1.aware==calm': True, 'group.ready_ms<=300': True, 'group#2.ready_ms<=200': False,
            'count(members)==4': True, 'count(groups)>=3': False, 'world.preload_ms<=20000': True, 'world.spawnmode==on': True,
            'member#2.2.life_pct>=1': False, 'member#2.2.life_pct<=100': False, 'member#2.1.life<=300': True, 'members#2.ai_target~^(porter|none)$': False,
            'any members#2.ai_target~porter': True, 'member#2.0.life==303': True, 'member#2.0.life==310': False, 'group.opts~life:150': True}
    for expect, ok in want.items():
        got, measured = mx.judge_text(expect, ROWS)
        if got != ok: bad.append(f'{expect}: {got} (measured {measured})')
    for broken in ('nonsense', 'nowhere.alive==1', 'group.nokey==1'):
        if mx.judge_text(broken, ROWS)[0]: bad.append(f'{broken} passed')
    if mx.judge_text('member#2.2.life_pct==-', ROWS)[0]: bad.append('an unread value compared equal')
    return bad

def ops_problems():
    bad = []
    doc = dict(actors=[dict(kind='titan', position=[1176, 336, 9], life=dict(full=9000)), dict(kind='titan', position=[1180, 340, 9]), dict(kind='quad', position=[1162, 331, 2])],
               members=[dict(position=[0, 0, 0], weapon='0x4f', speed=2.0), dict(position=[4, 0.2, 0], weapon='0x4f', speed=2.0), dict(position=[8, 0, 0], weapon='0x4f', speed=2.0)],
               job=dict(posted=['a', 'b', 'c'], verdict='verified', fired=['t1'], digest='abc'), hour=21.05)
    cases = [('actors[kind=titan].position', 'all_within_m', [1176, 336, 10], True), ('actors[kind=titan].position', 'all_within_m', [1176, 336, 3], False),
             ('actors[kind=titan|quad]', 'count==', 3, True), ('actors[kind=whale]', 'count==', 0, True), ('actors', 'count>=', 4, False),
             ('members[*].weapon', 'all==', '0x4f', True), ('members[*].weapon', 'count==', 3, True), ('members[*].speed', 'all==', 2.0, True), ('members[*].position', 'collinear_spacing_m', [4, 0.5], True),
             ('members[*].position', 'collinear_spacing_m', [3, 0.5], False), ('job.posted', 'count>=', 3, True), ('job.verdict', 'in', ['verified', 'track-only'], True),
             ('job.fired', 'contains', 't1', True), ('job.digest', 'matches', '^[a-c]+$', True), ('hour', 'near', [21, 0.1], True), ('hour', 'near', [20, 0.1], False),
             ('actors[0].position', 'within_m', [1176, 336, 1], True), ('actors[0].life.full', '>=', 6000, True), ('actors[1].life.full', '>=', 1, False),
             ('members[5].weapon', '==', '0x4f', False), ('members[0].speed', 'covers', 2, True)]
    for path, op, value, ok in cases:
        vals, many = mx.path_values(doc, path)
        got, measured = mx.judge_op(vals, many, op, value, {})
        if got != ok: bad.append(f'{path} {op} {value}: {got} ({measured})')
    mem = {}
    route = [[0, 0], [10, 0], 2]
    first = mx.judge_op([[0.5, 0, 0]], False, 'visited_m', route, mem)[0]; second = mx.judge_op([[9.5, 0.5, 0]], False, 'visited_m', route, mem)[0]
    if first or not second: bad.append(f'visited_m across reads: {first}, {second}')
    if mx.resolve('$status.job.digest', dict(job=dict(digest='abc'))) != 'abc' or mx.resolve('$job.digest', dict(job=dict(digest='x'))) != 'x': bad.append('$status values')
    return bad

def loop_problems():
    """The row loop: a failing row does not stop the run; mreset before every row; a reset timeout is ERROR; SKIP."""
    bad = []
    rows = [row('pass'), row('fail', asserts=(('mstate all', 'group.alive==5'),)), row('skip-read', asserts=(('killgroup 3', 'group.alive==1'),)),
            row('skip-job', setup=('puppet.job load matrix-none',)), row('job', setup=('puppet.job load matrix-have',)),
            row('refusal', setup=(), asserts=(('spawn quad 1 1176 336 kind.dive=false tag 64', dict(line='refused|not an option', op='count>=', value=1)),)),
            row('json', setup=(), asserts=(('porterstate', dict(json_line='PORTER', path='position', op='within_m', value=['{x}', '{y}', 5])),)),
            row('status', setup=(), asserts=(('status:job.verdict', dict(path='job.verdict', op='in', value=['verified'])),)),
            row('bad', setup=(), asserts=()), dict(id='broken', setup='x', wait_s=1, asserts=[], cleanup=[])]
    rows[-2]['wait_s'] = -1
    m, res, game, lines = run(rows, FakeGame(jobs={'matrix-have'}, status=dict(job=dict(verdict='verified'))), missing={'killgroup'})
    v = {r['id']: r['verdict'] for r in res}
    want = {'pass': 'PASS', 'fail': 'FAIL', 'skip-read': 'SKIP', 'skip-job': 'SKIP', 'job': 'PASS', 'refusal': 'PASS', 'json': 'PASS', 'status': 'PASS', 'bad': 'ERROR', 'broken': 'ERROR'}
    if v != want: bad.append(f'verdicts {v}')
    resets = sum(1 for s in game.sent if s.startswith('puppet.cargo mreset'))
    if resets != 6: bad.append(f'{resets} mresets for 6 rows that ran')   # SKIP and bad rows are not reset
    order = [s.split()[1] for s in game.sent if s.startswith('puppet.cargo') and s.split()[1] in ('mreset', 'spawn', 'mstate', 'despawn')]
    if order[:4] != ['mreset', 'spawn', 'mstate', 'despawn'] or order[4] != 'mreset': bad.append(f'order {order[:8]}')
    if 'puppet.cargo spawn titan 1 1205 295 hold' not in game.sent: bad.append(f'placeholders: {game.sent[:4]}')
    if len(lines) != len(rows) or not lines[0].startswith('PASS'): bad.append(f'console lines {lines[:2]}')
    # A reset that never comes clean: that row ERROR, the next row still runs.
    m, res, game, _ = run([row('a'), row('b')], FakeGame(reset='timeout'))
    if [r['verdict'] for r in res] != ['ERROR', 'ERROR'] or 'did not come clean' not in res[0]['why']: bad.append(f'reset timeout {res}')
    m, res, game, _ = run([row('a')], FakeGame(reset=None), reset_s=3)
    if res[0]['verdict'] != 'ERROR' or 'no MRESET answer' not in res[0]['why']: bad.append(f'no reset answer {res[0]}')
    # A crash stops the run: that row ERROR, the rest NOT RUN.
    m, res, game, _ = run([row('a'), row('b', setup=('spawn ghost 1 1 2',)), row('c')], FakeGame(crash_on='spawn'))
    if [r['verdict'] for r in res] != ['ERROR', 'NOT RUN', 'NOT RUN'] or not m.stopped: bad.append(f'crash {[(r["id"], r["verdict"]) for r in res]} {m.stopped}')
    # A value that comes right later is read again within the grace; one that never does fails after it.
    late = lambda t: FIXTURE if t >= 11 else FIXTURE.replace('alive=1 coming=0', 'alive=0 coming=1')
    m, res, game, _ = run([row('late')], FakeGame(mstate=late), grace_s=10)
    if res[0]['verdict'] != 'PASS': bad.append(f'late value {res[0]}')
    m, res, game, _ = run([row('late')], FakeGame(mstate=late), grace_s=0.5)
    if res[0]['verdict'] != 'FAIL': bad.append(f'late value without grace {res[0]}')
    # No answer to a read: ERROR with why.
    m, res, game, _ = run([row('mute')], FakeGame(mstate=''))
    if res[0]['verdict'] != 'ERROR' or 'no answer' not in res[0]['why']: bad.append(f'no answer {res[0]}')
    return bad

def report_problems():
    bad = []
    m, res, game, lines = run([row('pass'), row('fail', asserts=(('mstate all', 'group.alive==5'),)), row('skip', asserts=(('jobdoc', 'group.alive==1'),))], missing={'jobdoc'})
    with tempfile.TemporaryDirectory() as d:
        js, md, txt = mx.write_reports(res, d, 'mx0', dict(tag='mx0', stopped=None))
        data = json.loads(Path(js).read_text()); table = Path(md).read_text(); summary = Path(txt).read_text().splitlines()
    if data['counts'] != {'PASS': 1, 'FAIL': 1, 'SKIP': 1} or [r['id'] for r in data['rows']] != ['pass', 'fail', 'skip']: bad.append(f'json {data["counts"]}')
    if '| pass | PASS |' not in table or '| fail | **FAIL** |' not in table or 'group.alive==5 [1]' not in table: bad.append('md table')
    if len(summary) != 4 or not summary[0].startswith('matrix mx0: 1 FAIL, 1 PASS, 1 SKIP') or not summary[2].startswith('FAIL') or 'no read: jobdoc' not in summary[3]: bad.append(f'txt {summary}')
    return bad

CHECKS = dict(grammar=grammar_problems, ops=ops_problems, loop=loop_problems, report=report_problems)
# Each mutant breaks one protection of matrix.py; the named check must see it.
MUTANTS = {
    'unread compares as a value': ('grammar', 'compare', lambda a, op, b: mx_compare(0 if a == '-' else a, op, b)),
    'any is all': ('grammar', 'judge_text', lambda e, rows: mx_judge_text(e.replace('any ', ''), rows)),
    'no tolerance on numbers': ('grammar', 'same', lambda a, b: str(a) == str(b)),
    'count counts the list once': ('ops', 'judge_op', lambda v, many, op, want, memory=None: mx_judge_op(v, False, op, want, memory)),
    'visited forgets': ('ops', 'judge_op', lambda v, many, op, want, memory=None: mx_judge_op(v, many, op, want, {} if op == 'visited_m' else memory)),
    'no reset between rows': ('loop', 'Matrix.reset', lambda self: ''),
    'a failure stops the run': ('loop', 'Matrix.run_row', lambda self, row: (_ for _ in ()).throw(mx.Crash('fail')) if self.results and self.results[-1]['verdict'] == 'FAIL' else mx_run_row(self, row)),
    'skips run': ('loop', 'skip_reason', lambda *a, **k: ''),
    'no grace': ('loop', 'GRACE', None),
    'report drops skips': ('report', 'counts', lambda results: mx_counts([r for r in results if r['verdict'] != 'SKIP'])),
}
mx_compare, mx_judge_text, mx_judge_op, mx_run_row, mx_counts = mx.compare, mx.judge_text, mx.judge_op, mx.Matrix.run_row, mx.counts


class TestMatrix(unittest.TestCase):
    def test_checks_pass(self):
        for name, check in CHECKS.items():
            with self.subTest(check=name): self.assertEqual(check(), [])

    def test_mutants_are_caught(self):
        for name, (check, target, patch) in MUTANTS.items():
            with self.subTest(mutant=name):
                if target == 'GRACE':   # the grace taken away inside the loop
                    with mock.patch.object(mx.Matrix, '__init__', lambda self, *a, **k: mx_init(self, *a, **dict(k, grace_s=0))): problems = CHECKS[check]()
                elif '.' in target:
                    cls, attr = target.split('.')
                    with mock.patch.object(getattr(mx, cls), attr, patch): problems = CHECKS[check]()
                else:
                    with mock.patch.object(mx, target, patch): problems = CHECKS[check]()
                self.assertNotEqual(problems, [], f'mutant {name} survived')

    def test_placeholders(self):
        at = (1145.0, 295.0, 165.0)
        self.assertEqual(mx.placeholders('spawn titan 1 {x+60} {y-12.5} {z}', at), 'spawn titan 1 1205 282.5 165')
        self.assertEqual(mx.placeholders('route.points={x},{y},{z}/{x+10},{y},{z}', at), 'route.points=1145,295,165/1155,295,165')
        self.assertEqual(mx.substitute(dict(read='a {x}', value=['{x}', '{y+1}', 5], path='p'), at), dict(read='a 1145', value=[1145.0, 296.0, 5], path='p'))

    def test_answers_parse(self):
        self.assertEqual(len(ROWS), 8)
        self.assertEqual(mx.json_after('x\nSPAWNMEMBERS {"members":[1]}\nSPAWNMEMBERS {bad\n', 'SPAWNMEMBERS'), {'members': [1]})
        self.assertIsNone(mx.json_after('PORTERX {"a":1}', 'PORTER'))
        self.assertEqual(mx.path_values({'a': [{'k': 'x', 'v': 1}, {'k': 'y', 'v': 2}]}, 'a[k=y|z].v'), ([2], True))

    def test_files(self):
        rows, missing = mx.load(KIT / 'matrix' / 'strandbox.json')
        self.assertEqual([r['id'] for r in rows if mx.check_row(r)], [])
        self.assertEqual(len({r['id'] for r in rows}), len(rows))
        for r in rows: self.assertEqual(set(r) - {'_needs', 'heavy'}, {'id', 'setup', 'wait_s', 'asserts', 'cleanup'}, r['id'])   # the shape the spec's rows share
        kinds = {l.split()[1] for r in rows for l in r['setup'] if l.startswith('spawn ')}
        for k in ('titan', 'whale', 'octopus', 'quad', 'ghost', 'gazer', 'jellyfish', 'btarea', 'mule', 'demens', 'mule_friendly', 'soldier', 'soldier_ww2', 'soldier_vn',
                  'soldier_afg', 'higgs', 'cliff', 'cliff_ww2', 'cliff_vn', 'gun_ww1', 'gun_demens', 'gun_rubber', 'launcher', 'launcher_b', 'launcher_ww2', 'launcher_vn',
                  'tank', 'plane_ww1', 'plane_ww2', 'plane_vn'):
            self.assertIn(k, kinds)
        for r in rows:
            for a in r['asserts']:
                e = a['expect']
                if isinstance(e, str): self.assertTrue(re.fullmatch(r'\s*(?:(any|all)\s+)?[\w#]+(?:\.\d+)?\.\w+\s*(==|!=|>=|<=|>|<|~)\s*\S+\s*|\s*count\(\s*[\w#.]+\s*\)\s*\S+\s*\S+\s*', e), (r['id'], e))
                else: self.assertIn(e['op'], mx.OPS)
        # The dream spec's shape: items with rows, missing reads named by token, needs_read kept per row.
        spec = dict(items=[dict(id='A', matrix=True, row=row('A')), dict(id='B', matrix=False, needs_read=['jobdoc'], row=row('B')), dict(id='C', matrix=False)],
                    missing_reads=[dict(read='jobdoc', tokens=['jobdoc']), dict(read='edit redo', tokens=['edit redo'])])
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / 'spec.json'; p.write_text(json.dumps(spec))
            rows, missing = mx.load(p)
            self.assertEqual([r['id'] for r in rows], ['A', 'B']); self.assertEqual(missing, {'jobdoc', 'edit redo'})
            self.assertEqual(mx.skip_reason(rows[1], missing, lambda n: True), 'no read: jobdoc')
            self.assertEqual(mx.skip_reason(row('E', setup=('puppet.job edit redo',)), missing, lambda n: True), 'no command: edit redo')
            self.assertEqual(mx.skip_reason(row('F', asserts=(('x', dict(op='sideways', value=1)),)), set(), lambda n: True), 'operator not supported: sideways')
            sys.path.insert(0, str(KIT))
            import probe_matrix as pm
            (Path(d) / 'other.json').write_text(json.dumps([row('A'), row('Z1'), row('Z2')]))
            rows, missing, per = pm.rows_of([str(p), str(Path(d) / 'other.json')], only='^[AZ]')
            self.assertEqual([r['id'] for r in rows], ['A', 'Z1', 'Z2'])   # A once, the first file's
            self.assertEqual(pm.resolve_file('dream', '/m'), Path('/m/docs/design/strandbox-dream.json'))

    def test_registered(self):
        text = (KIT / 'dskit').read_text()
        probes = re.search(r'^PROBES="([^"]*)"$', text, re.M)
        self.assertIsNotNone(probes)
        self.assertIn('matrix', probes.group(1).split())
        self.assertIn('matrix-$tag.txt', text)
        out = subprocess.run([sys.executable, '-B', str(KIT / 'probe_matrix.py'), '--list'], capture_output=True, text=True, cwd=KIT, timeout=60)
        self.assertEqual(out.returncode, 0, out.stderr); self.assertIn('matrix', out.stdout)


mx_init = mx.Matrix.__init__

class Anchor(unittest.TestCase):
    """The goto back to the anchor (and its 3 s) only when the porter is away from it or the last row moved him."""
    def gotos(self, game): return [x for x in game.sent if x.startswith('puppet.ride goto')]

    def test_no_goto_while_he_stays_at_the_anchor(self):
        m, res, game, _ = run([row('a'), row('b'), row('c')])
        self.assertEqual(self.gotos(game), []); self.assertEqual([r['anchor'] for r in res], ['kept (1.4 m)'] * 3)

    def test_goto_after_a_row_that_moved_him(self):
        m, res, game, _ = run([row('a', setup=('puppet.ride place 1200 300 165', 'spawn titan 1 {x} {y} hold')), row('b'), row('c')])
        self.assertEqual(len(self.gotos(game)), 1); self.assertEqual([r['anchor'] for r in res], ['kept (1.4 m)', 'goto', 'kept (1.4 m)'])

    def test_goto_when_he_is_away(self):
        game = FakeGame(); real = game.send
        def far(file, words):
            if list(words)[:1] == ['porterstate']: game.write('PORTER ' + json.dumps(dict(position=[1183, 295, 165]))); return ''   # 38 m
            return real(file, words)
        game.send = far
        m, res, game, _ = run([row('a'), row('b')], game)
        self.assertEqual(len(self.gotos(game)), 2); self.assertEqual([r['anchor'] for r in res], ['goto', 'goto'])

    def test_goto_every_row_when_porterstate_does_not_answer(self):
        game = FakeGame(); real = game.send
        asked = []
        def mute(file, words):
            if list(words)[:1] == ['porterstate']: asked.append(1); return ''
            return real(file, words)
        game.send = mute
        m, res, game, _ = run([row('a'), row('b'), row('c')], game)
        self.assertEqual(len(self.gotos(game)), 3); self.assertEqual(len(asked), 1)   # asked once, then not again

    def test_a_row_that_goes_itself_is_left_alone(self):
        m, res, game, _ = run([row('a', setup=('puppet.ride goto 1 2 3',))])
        self.assertEqual(res[0]['anchor'], 'the row goes'); self.assertEqual(self.gotos(game), ['puppet.ride goto 1 2 3'])

    def test_mutant_skipping_after_a_moving_row_is_caught(self):
        original = mx.Matrix.near_anchor
        def never_moved(self_): self_.moved = False; return original(self_)   # the mutant: trusts porterstate after a ride
        with mock.patch.object(mx.Matrix, 'near_anchor', never_moved):
            with self.assertRaises(AssertionError): self.test_goto_after_a_row_that_moved_him()


class Tail(unittest.TestCase):
    """matrix.LogTail: the mod log as read_text() has it, reading only appended bytes."""
    def test_same_text_as_read_text_in_pieces(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / 'mod.log'; data = 'MRESET row=done state=clean\r\nPORTER {"x": "\u00e9t\u00e9"}\r\nend\n'.encode('utf-8')
            p.write_bytes(b''); t = mx.LogTail(p, 'utf-8')
            for cut in (1, 27, 28, 44, 45, len(data)):   # inside CRLF and inside a two-byte character
                with open(p, 'wb') as f: f.write(data[:cut])
                t.read()
            self.assertEqual(t.read(), p.read_text(encoding='utf-8', errors='replace'))

    def test_reads_only_new_bytes(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / 'mod.log'; p.write_text('a' * 100000 + '\n'); t = mx.LogTail(p, 'utf-8'); t.read()
            with open(p, 'a') as f: f.write('NEW\n')
            sizes = []; real_open = open
            class Spy:
                def __init__(s, f): s.f = f
                def __enter__(s): return s
                def __exit__(s, *a): s.f.close()
                def __getattr__(s, n): return getattr(s.f, n)
                def read(s, *a): b = s.f.read(*a); sizes.append(len(b)); return b
            with mock.patch('builtins.open', lambda *a, **k: Spy(real_open(*a, **k))):
                self.assertTrue(t.read().endswith('NEW\n'))
            self.assertEqual(sizes, [4])

    def test_truncated_or_replaced_log_is_read_whole(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / 'mod.log'; p.write_text('one\ntwo\n'); t = mx.LogTail(p, 'utf-8'); t.read()
            p.write_text('3\n'); self.assertEqual(t.read(), '3\n')                    # shrank
            q = Path(d) / 'new.log'; q.write_text('3\nfour\n'); q.replace(p)        # replaced, longer
            self.assertEqual(t.read(), '3\nfour\n')

class DirectSend(unittest.TestCase):
    """ProbeGame.send writes the lab command file itself, exactly as `ds.py 0 TAG cmd FILE WORDS..` does."""
    def setUp(self):
        import probe_matrix as pm
        self.pm = pm; self.d = Path(tempfile.mkdtemp()); self.lab = self.d / 'lab'; (self.lab / 's0/redirect-data/mod').mkdir(parents=True)
        ev = self.d / 'ev'; ev.mkdir(); (ev / 'run-k1-matrix.json').write_text(json.dumps(dict(pid=4242, created=0x1dc5f0e1a2b3c4d)))
        self.ds_calls = []
        self.p = mock.Mock(EV=ev, game_tag='k1-matrix', run_tag='w1-matrix', dry=False)
        self.p.ds.side_effect = lambda *a, **k: self.ds_calls.append(a) or ''
        self.patch = mock.patch.object(pm, 'LAB', self.lab); self.patch.start()

    def tearDown(self):
        self.patch.stop()

    def test_the_file_ds_py_would_write(self):
        g = self.pm.ProbeGame(self.p)
        self.assertEqual(g.send('puppet.cargo', ['mstate', 'all']), '')
        self.assertEqual((self.lab / 's0/redirect-data/mod/puppet.cargo').read_text(), 'mstate all 4242-01dc5f0e1a2b3c4d\n')
        self.assertEqual(self.ds_calls, [])                                   # no ds.py process
        self.assertEqual(g.send('pad.script', ['tap C']), ''); self.assertEqual(self.ds_calls, [('pad', 'tap C')])

    def test_a_pending_command_is_said(self):
        import reload
        (self.lab / 's0/redirect-data/mod/puppet.ride').write_text('goto 1 2 3 x\n')
        with mock.patch.object(reload, 'CMD_WAIT', 0.05):
            self.assertIn('still pending', self.pm.ProbeGame(self.p).send('puppet.ride', ['goto', '1', '2', '3']))

    def test_through_ds_py_when_asked(self):
        with mock.patch.dict('os.environ', MATRIX_CMD_VIA_DS='1'):
            self.pm.ProbeGame(self.p).send('puppet.cargo', ['mstate', 'all'])
        self.assertEqual(self.ds_calls, [('cmd', 'puppet.cargo', 'mstate', 'all')])
        self.assertFalse((self.lab / 's0/redirect-data/mod/puppet.cargo').exists())

if __name__ == '__main__': unittest.main()
