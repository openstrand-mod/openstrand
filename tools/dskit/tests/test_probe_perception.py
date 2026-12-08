"""Game-free checks of kit/probe_perception.py (enemy perception, H1-H9): the readers of the mod's PERC and WATCH lines,
every verdict on a fake game that behaves as the hypotheses say (all SUPPORTED) and on one that does not (REFUTED or
INCONCLUSIVE, never SUPPORTED), the order (reads before writes, every write put back), --only, the verdict files, the
registration and the dry plan; and the mutants each check must catch."""
import json, os, re, subprocess, sys, tempfile, unittest
from pathlib import Path
from unittest import mock

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import atexit as _atexit, json as _json, shutil as _shutil, tempfile as _tf  # noqa: E402
_HOME = _tf.mkdtemp(prefix='dskit-test-'); _atexit.register(_shutil.rmtree, _HOME, True)   # settings of the tests: state in a temp folder
CFG = os.path.join(_HOME, 'dskit.json'); open(CFG, 'w').write(_json.dumps(dict(state=os.path.join(_HOME, 'state'))))
os.environ['DSKIT_CONFIG'] = CFG
import probe_perception as pp
from probekit import Stop

PORTER_OBJ, BODY_OBJ, AI = '0xb0b0', '0xb0d0', '0xa1000'


class Game:
    """A fake s0: answers every line the probe sends, as the mod would print it. good=False: the contrary world (one AI
    elsewhere, a record off list 0, the fight holds when muted, no body in the channel, nothing written by the watched
    slots). The MULE engages at the third `perc ai`."""
    def __init__(self, good=True, die_at=None):
        self.good, self.die_at, self.clock, self.ai_reads, self.engaged = good, die_at, 0.0, 0, False
        self.filter, self.mute, self.stim, self.lp_id, self.sent, self.armed = None, None, False, False, [], {}
        self.slot_next, self.swapped_once = 0, False
    def perc_line(self, verb, obj): return f'PERC {verb} ' + json.dumps(dict(by='mod', **obj))
    def ai(self):
        self.ai_reads += 1
        if self.ai_reads >= 3: self.engaged = True
        held = self.engaged and not (self.mute == 'noop' and self.good)
        swap = self.filter == 'swap' and self.stim and self.good
        entries = [dict(stim='0x1', source=PORTER_OBJ, id='0x0', porter=True, body=False)]
        if self.stim and self.good: entries.append(dict(stim='0x2', source=BODY_OBJ, id='0x1', porter=False, body=True))
        if swap: entries.reverse()
        at = [132.0, 0.0, 200.0] if swap else [104.0, 0.0, 200.0]
        return dict(ai=AI, porter_object=PORTER_OBJ, body_object=BODY_OBJ, ctx_is_mgr=True, at=at,
                    deps=dict(count=3, porter=0 if held else -1, body=-1),
                    threats=dict(count=1 if held else 0, slots_at=hex(int(AI, 16) + 0xe50), free=list(range(32)), porter=held, body=bool(swap)),
                    alert=2 if held else 0, target_porter=held, target_body=bool(swap),
                    channels=[dict(channel='0xc1', id=1, count=len(entries), entries=entries)],
                    knowledge=[dict(kind=1, count=2, ids=['0x0', '0x1'] if swap else ['0x0'])])
    def answer(self, file, words):
        self.sent.append(' '.join(words)); w = words
        if self.die_at and len(self.sent) >= self.die_at: raise Stop('the game exited')
        if file == 'puppet.ride': return 'RIDE goto done'
        v = w[0]
        if v == 'godmode': return f'GODMODE {w[1]}'
        if v == 'targetinfo': return 'TARGETINFO 1 other-player bodies shown of 1'
        if v == 'spawn': return 'SPAWNREG queued group 7: mule x1'
        if v == 'spawned': return 'SPAWNREG 7 mule x1 alive 1/1 at 1145 400 170 (roam, spread 6) owner lab'
        if v == 'despawn': return 'SPAWNREG despawn all: 1 group(s)'
        if v == 'lpredirect': return 'LPREDIRECT id on: porter id 0x0 actor 0x1 -> stand-in 0x2' if w[1:3] == ['id', 'on'] else 'LPREDIRECT ok'
        if v == 'watch' and w[1] == 'off': self.armed = {}; self.slot_next = 0; return 'WATCH off: slots 0 1 2 3 cleared'
        if v == 'watch':
            s = self.slot_next; self.slot_next += 1; self.armed[s] = w[1]
            return f'WATCH slot {s} armed: {w[1]} = {w[1]} (0x1) len {w[2]} {w[3]}'
        if v == 'watchreport':
            out = []
            for s, addr in self.armed.items():
                hits, rows = 0, []
                if addr.startswith('0x') and s == 0 and self.good:   # H4: slot 0 got the porter's record
                    hits = 1; rows.append(f'WATCH slot {s} #0 rip image+0x2518044 count 1 tid 7 value 0x0->{PORTER_OBJ} last {PORTER_OBJ} regs rax=0x0 rbx=0x5 stack image+0x2518030<image+0x24ffa90')
                elif addr.startswith('0x') and s == 0:
                    hits = 1; rows.append(f'WATCH slot {s} #0 rip image+0x2510000 count 1 tid 7 value 0x0->0x9999 last 0x9999 regs rax=0x0 stack image+0x2510000')
                elif addr == 'image+0x2e8dd89':
                    hits = 300; rows.append(f'WATCH slot {s} #0 rip image+0x2e8dd89 count 300 tid 9 regs rax=0x1 rbx=0xc1 stack image+0x2e8dd89')
                elif addr.startswith('image+0x2ae7') or addr.startswith('image+0x2b2'):
                    hits = 120 if self.good else 0
                out.insert(0, f'WATCH slot {s} 0x14{addr[-7:]} ({addr}) len 1 x hits {hits} rows {len(rows)} overflow 0 busy 0 late 0 armed')
                out += rows
            return '\n'.join(out) or 'WATCH report: nothing watched yet'
        if v != 'perc': return ''
        p = w[1]
        if p == 'mgr':
            return self.perc_line('mgr', dict(ais=5, ai_ctx_read=5, ai_ctx_equal=5 if self.good else 4, ai_ctx_zero=0, ai_ctx_other=[] if self.good else ['0x5550'],
                                             same=True, ctx='0xca7e8', first_ctx_plus70_is_record0=True, list0=dict(count=1, players=[dict(p='0xp1')]),
                                             list3=dict(count=1, players=[dict(p='0xp1')]), records=[dict(i=0, player='0xp1')], records_follow_list0=self.good))
        if p == 'body': return self.perc_line('body', dict(body=int(w[2]), entity='0xe', at=[132.0, 0.0, 200.0] if w[2] == '1' else [100.0, 0.0, 200.0]))
        if p == 'ai': return self.perc_line('ai', self.ai())
        if p == 'stims':
            nodes = [dict(node='0x1', source=PORTER_OBJ, id='0x0', porter=True, body=False)]
            if self.stim: nodes.append(dict(node='0x2', source=BODY_OBJ, id='0x1', porter=False, body=True))
            return self.perc_line('stims', dict(count=len(nodes), porter_nodes=1, body_nodes=len(nodes) - 1, nodes=nodes))
        if p == 'stim':
            if len(w) > 2 and w[2] != 'off': self.stim = True
            if len(w) > 2 and w[2] == 'off': self.stim = False
            return self.perc_line('stim', dict(on=self.stim, made=12 if self.stim else 0, refused=0, written=12))
        if p == 'filter':
            if len(w) == 2:
                if not self.filter: return self.perc_line('filter', dict(slots=[]))
                two = self.stim and self.good
                return self.perc_line('filter', dict(slots=[dict(slot=0, mode=self.filter, calls={'1': 60, '2': 30}, rejected=60 if self.filter == 'block1' else 0,
                                                                 swapped=40 if self.filter == 'swap' and two else 0, swap_missing=0, max_count=2 if two else 1,
                                                                 ids_seen=['0x0', '0x1'] if two else ['0x0'], count_hist=[1, 1, 0, 0])]))
            if w[2] == 'off':
                n = 1 if self.filter else 0; self.filter = None
                return self.perc_line('filter', dict(restored=n, skipped=0, slots=[]))
            self.filter = w[4]; return self.perc_line('filter', dict(slots=[dict(slot=0, mode=w[4])]))
        if p == 'mute':
            if len(w) == 2: return self.perc_line('mute', dict(slots=[dict(slot=0, mode=self.mute, calls=240)] if self.mute else []))
            if w[2] == 'off':
                n = 1 if self.mute else 0; self.mute = None; return self.perc_line('mute', dict(restored=n, skipped=0, slots=[]))
            self.mute = w[4]; return self.perc_line('mute', dict(slots=[dict(slot=0, mode=w[4], calls=0, live=True)]))
        return ''


class FakeP:
    """probekit.Probe's surface the probe uses, on a Game."""
    def __init__(self, game, ev):
        self.game, self.EV, self.tag, self.dry, self.step = game, Path(ev), 't1', False, None
    def command(self, what, file, verb, expect, bad=None, capture=None, secs=15, kind='read-only', stop=None, settle=1.0, **extra):
        return dict(verdict='ok'), self.game.answer(file, [str(v) for v in verb])
    def ride(self, verb, *at, wait=8): self.game.answer('puppet.ride', [verb, *map(str, at)])
    def partner(self, name, *args, **k): self.game.sent.append('partner ' + ' '.join(args)); return True
    def sleep(self, secs): self.game.clock += secs


def run(good=True, only=None, die_at=None):
    game = Game(good, die_at)
    with tempfile.TemporaryDirectory() as d, mock.patch.dict(os.environ, {'PERC_ONLY': only or ','.join(pp.HYPS)}):
        p = FakeP(game, d); stopped = None
        try: pp.run_all(p)
        except Stop as e: stopped = str(e)
        files = {n: (Path(d) / n).read_text() for n in (f'perception-t1.json', f'perception-t1.md') if (Path(d) / n).exists()}
    data = json.loads(files['perception-t1.json']) if files else None
    return game, data, files, stopped


def verdicts(data): return {k: v['verdict'] for k, v in data['hypotheses'].items()}


# ---- the checks (each returns what is wrong; the mutants below must make one of them non-empty) ----
def supported_problems():
    game, data, files, stopped = run(True)
    bad = []
    if stopped: bad.append(f'stopped: {stopped}')
    v = verdicts(data)
    if v != {h: 'SUPPORTED' for h in pp.HYPS}: bad.append(f'verdicts {v}')
    h4 = data['hypotheses']['H4']['numbers']
    if h4.get('writer_rip') != 'image+0x2518044' or not str(h4.get('path', '')).startswith('AlertForEntity'): bad.append(f'H4 writer {h4}')
    if data['hypotheses']['H5']['numbers'].get('notice_rbx') != ['0xc1']: bad.append('H5 rbx')
    if '| H8 | SUPPORTED |' not in files['perception-t1.md']: bad.append('md')
    return bad
def contrary_problems():
    game, data, files, stopped = run(False)
    v = verdicts(data); bad = []
    for h, want in dict(H1='REFUTED', H9='REFUTED', H3='REFUTED', H4='INCONCLUSIVE', H7='INCONCLUSIVE', H8='INCONCLUSIVE').items():
        if v[h] != want: bad.append(f'{h} {v[h]} (wanted {want})')
    if 'SUPPORTED' in [v[h] for h in ('H1', 'H9', 'H3', 'H4', 'H7', 'H8')]: bad.append('a contrary world SUPPORTED')
    return bad
def order_problems():
    game, data, files, stopped = run(True)
    s = game.sent; bad = []
    def at(prefix, start=0):
        for i in range(start, len(s)):
            if s[i].startswith(prefix): return i
        return -1
    if not (at('perc mgr') < at('spawn mule') < at('watch 0x') < at('watch image+0x2e8dd89') < at('watch image+0x2ae7') < at('perc filter last 0 block1')
            < at('perc mute last 0') < at('perc stim 1') < at('perc filter last 0 swap 1')): bad.append('reads before writes')
    # every filter or mute write put back before the next one, and everything put back at the end
    for i, line in enumerate(s):
        if line.startswith(('perc filter last', 'perc mute last')):
            kind = line.split()[1]; nxt = at(f'perc {kind} last', i + 1); off = at(f'perc {kind} off', i + 1)
            if off < 0 or (nxt >= 0 and off > nxt and not (kind == 'filter' and 'count' in line)): bad.append(f'{line} not put back before the next')
    tail = s[-8:]
    for want in ('perc filter off', 'perc mute off', 'perc stim off', 'lpredirect id off', 'lpredirect off', 'watch off', 'godmode off', 'despawn all'):
        if want not in tail: bad.append(f'end lacks {want}')
    if game.filter or game.mute or game.stim: bad.append('a write left in place')
    return bad
def only_problems():
    bad = []
    game, data, files, _ = run(True, only='H1,H9')
    if any(l.startswith(('spawn', 'perc filter last', 'perc mute last', 'perc stim 1', 'watch 0x')) for l in game.sent): bad.append('H1,H9 spawned or wrote')
    v = verdicts(data)
    if v['H1'] != 'SUPPORTED' or v['H9'] != 'SUPPORTED' or v['H5'] != 'NOT RUN': bad.append(f'H1,H9 verdicts {v}')
    game, data, files, _ = run(True, only='H5')
    if not any(l.startswith('spawn mule') for l in game.sent) or any(l.startswith(('perc filter last', 'perc mute last', 'watch 0x')) for l in game.sent): bad.append('H5 alone')
    if verdicts(data)['H5'] != 'SUPPORTED' or verdicts(data)['H1'] != 'NOT RUN': bad.append(f'H5 verdicts {verdicts(data)}')
    return bad
def stop_problems():
    """A game that dies mid-run: the verdicts so far kept, the rest NOT RUN, and no exception from the put-back."""
    game, data, files, stopped = run(True, die_at=40)
    bad = []
    if not stopped: bad.append('no stop')
    if not data: return bad + ['no verdict file']
    v = verdicts(data)
    if v['H1'] != 'SUPPORTED' or 'NOT RUN' not in v.values(): bad.append(f'verdicts {v}')
    return bad

def no_actor_problems():
    """`lpredirect id on` refused: no body stimulus and no swap are made (GameActorID 1 would have no actor)."""
    game = Game(True); game.answer_lp = game.answer
    def answer(file, words):
        if words[:3] == ['lpredirect', 'id', 'on']: game.sent.append(' '.join(words)); return 'LPREDIRECT id on refused: the porter\'s actor id is not learned yet'
        return game.answer_lp(file, words)
    game.answer = answer
    with tempfile.TemporaryDirectory() as d, mock.patch.dict(os.environ, {'PERC_ONLY': 'H7,H8'}):
        pp.run_all(FakeP(game, d)); data = json.loads((Path(d) / 'perception-t1.json').read_text())
    bad = []
    if any(l.startswith(('perc stim 1', 'perc filter last 0 swap')) for l in game.sent): bad.append('stim or swap made without the id stand-in')
    if verdicts(data)['H7'] != 'INCONCLUSIVE' or verdicts(data)['H8'] != 'INCONCLUSIVE': bad.append(f'verdicts {verdicts(data)}')
    return bad

CHECKS = dict(supported=supported_problems, contrary=contrary_problems, order=order_problems, only=only_problems, stop=stop_problems, no_actor=no_actor_problems)
_j = {n: getattr(pp, n) for n in ('judge_h1', 'judge_h9', 'judge_h3', 'judge_h4', 'judge_h7', 'judge_h8', 'judge_h2', 'run_end')}
MUTANTS = {
    'H1 ignores the other contexts': ('contrary', 'judge_h1', lambda m: _j['judge_h1'](dict(m or {}, ai_ctx_equal=(m or {}).get('ai_ctx_read')))),
    'H9 trusts any records': ('contrary', 'judge_h9', lambda m: _j['judge_h9'](dict(m or {}, records_follow_list0=True))),
    'H3 reads a held fight as dropped': ('contrary', 'judge_h3', lambda c, mu, b, a, calls: _j['judge_h3'](c, mu, b, dict(a or {}, threats={}, target_porter=False), calls)),
    'H4 takes any write': ('contrary', 'judge_h4', lambda r, po, e: _j['judge_h4'](r, '0x9999', e)),
    'H7 needs no channel': ('contrary', 'judge_h7', lambda st, s, stim: pp.V('SUPPORTED', 'any node') if (st or {}).get('body_nodes') is not None else _j['judge_h7'](st, s, stim)),
    'H8 needs no knowledge': ('contrary', 'judge_h8', lambda s, b, a, at: pp.V('SUPPORTED', 'installed') if s else _j['judge_h8'](s, b, a, at)),
    'H2 never compares': ('supported', 'judge_h2', lambda samples: pp.V('INCONCLUSIVE', 'skipped')),
    'nothing put back at the end': ('order', 'run_end', lambda p: None),
}


class TestReaders(unittest.TestCase):
    def test_perc_and_watch_lines(self):
        t = 'x\nPERC ai {"a": 1}\nPERC mgr {"b": 2}\nPERC ai {"a": 3}\nPERC refused: ai: no\n'
        self.assertEqual(pp.last_json(t, 'ai'), {'a': 3}); self.assertEqual(pp.last_json(t, 'mgr'), {'b': 2}); self.assertIsNone(pp.last_json(t, 'stims'))
        self.assertIsNone(pp.last_json('PERC ai {broken', 'ai'))
        rep = pp.watch_report('WATCH slot 1 0x142e8dd89 (image+0x2e8dd89) len 1 x hits 300 rows 1 overflow 0 busy 0 late 0 armed\n'
                              'WATCH slot 1 #0 rip image+0x2e8dd89 count 300 tid 9 regs rax=0x1 rbx=0xc1 stack image+0x2e8dd89<image+0x2e8d000\n'
                              'WATCH slot 2 0x1 (0xab0) len 8 w hits 1 rows 1 overflow 0 busy 0 late 0 cleared (timeout)\n'
                              'WATCH slot 2 #0 rip image+0x2518044 count 1 tid 7 value 0x0->0xb0b0 last 0xb0b0 regs rax=0x0 stack image+0x2518030\n')
        self.assertEqual(rep[1]['hits'], 300); self.assertEqual(rep[1]['rows'][0]['regs']['rbx'], '0xc1'); self.assertEqual(rep[1]['rows'][0]['stack'], 'image+0x2e8dd89<image+0x2e8d000')
        self.assertEqual(rep[2]['rows'][0]['value'], '0xb0b0'); self.assertEqual(rep[2]['label'], '0xab0')
        self.assertEqual(pp.num('0x10'), 16); self.assertIsNone(pp.num(None))

    def test_only_option(self):
        env = {}
        self.assertEqual(pp.only_steps(['t', '--only', 'h1,H5', '--dry'], env), ['t', '--dry']); self.assertEqual(env['PERC_ONLY'], 'H1,H5')
        with self.assertRaises(SystemExit): pp.only_steps(['t', '--only', 'H10'], {})
        with self.assertRaises(SystemExit): pp.only_steps(['t', '--only'], {})


class TestProbe(unittest.TestCase):
    def test_checks_pass(self):
        for name, check in CHECKS.items():
            with self.subTest(check=name): self.assertEqual(check(), [])

    def test_mutants_are_caught(self):
        for name, (check, target, patch) in MUTANTS.items():
            with self.subTest(mutant=name), mock.patch.object(pp, target, patch):
                self.assertNotEqual(CHECKS[check](), [], f'mutant {name} survived')

    def test_registered_with_dskit_and_the_readme(self):
        dskit = (KIT / 'dskit').read_text()
        self.assertIn('perception', re.search(r'^PROBES="([^"]*)"', dskit, re.M).group(1).split())
        if (KIT.parent / 'README.md').is_file(): self.assertIn('probe perception', (KIT.parent / 'README.md').read_text())
        self.assertTrue(pp.PROBE.warm_ok); self.assertEqual(pp.PROBE.baseline, 'ep3-28h')
        self.assertEqual(pp.config(['run']), dict(pp.PLAY, puppet_probe=True))   # labcmd's: a labcmd --keep game fits


class Dry(unittest.TestCase):
    def dry(self, *args, **env):
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / 'mod').mkdir(); (Path(d) / 'mod' / 'config.cpp').write_text('')
            e = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_', 'PERC_')) and k not in ('W', 'T', 'EV')}
            e.update(DSKIT_SESSION='s', DS_MOD=d, **env)
            r = subprocess.run([sys.executable, '-B', str(KIT / 'probe_perception.py'), 'x', '--dry', *args], cwd=KIT, env=e, capture_output=True, text=True, timeout=60)
            self.assertEqual([p for p in (Path(_HOME) / 'state' / 'runs').rglob('*') if p.is_file()], [])   # nothing written
            return r

    def test_plan(self):
        r = self.dry(); self.assertEqual(r.returncode, 0, r.stderr + r.stdout); out = r.stdout
        self.assertIn('perception plan: H1, H9, H4, H2, H5, H3, H6, H7, H8', out); self.assertIn('savebase.py s0 ep3-28h', out)
        at = -1
        for w in ('perc body 1', 'perc mgr', 'spawn mule 1 1145 400 move.mode=follow', 'watch AI+0xe50+0x0 8 w', 'watch image+0x2e8dd89 1 x',
                  'watch image+0x2ae7c30 1 x', 'perc filter last 0 block1', 'perc mute last 0 noop', 'perc stim 1 id 1 secs 120',
                  'perc filter last 0 swap 1', 'perc filter off', 'despawn all'):
            at = out.find(w, at + 1); self.assertNotEqual(at, -1, f'{w!r} not after the ones before it')

    def test_only_h1(self):
        r = self.dry('--only', 'H1'); self.assertEqual(r.returncode, 0, r.stderr + r.stdout)
        self.assertIn('perception plan: H1', r.stdout); self.assertNotIn('spawn mule', r.stdout); self.assertIn('perc mgr', r.stdout)


if __name__ == '__main__':
    unittest.main()
