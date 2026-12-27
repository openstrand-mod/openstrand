"""Game-free tests of kit/storydrive.py: a fake copy (mod log, pad.script and puppet.* command files, a crash log, a run file)
answered by a small thread that plays the mod's part. Negative cases: an unrecognised UI state is never clicked, another
process's crash record does not count, a copy that never answers times out."""
import io
import atexit
import json
import os
import shutil
import tempfile
_cfg = tempfile.mkdtemp(prefix='dskit-test-'); atexit.register(shutil.rmtree, _cfg, True)
with open(os.path.join(_cfg, 'dskit.json'), 'w') as _f: json.dump({'state': os.path.join(_cfg, 'state')}, _f)
os.environ['DSKIT_CONFIG'] = os.path.join(_cfg, 'dskit.json')   # the kit's settings: a temp state folder, never this PC's
import sys
import tempfile
import threading
import time
import unittest
from pathlib import Path

DS = Path(__file__).resolve().parents[1]
KIT = DS / 'kit'
sys.path.insert(0, str(KIT))
import storydrive as sd

GAMEPLAY = 'UI state: gameplay flags=none page=unknown world=1'
CUTSCENE = 'UI state: cutscene flags=Cutscene'
DEMO_PAUSE = 'UI state: paused flags=Cutscene+SystemPause page=2:ui_demo_pause_menu_view phase=2 layers=6/0 world=1'
LOADING = 'UI state: frontend flags=- next=Loading+SystemPause page=7:ui_loading_screen_menu_view phase=2 layers=1/0 world=1'
RESULT = 'UI state: menu flags=PauseMenu page=12:ui_result_menu_view world=1'
PAUSE_MENU = 'UI state: menu flags=BossBattle+PauseMenu page=3:ui_ingame_pause_menu_view world=1'
MISSIONS = """mission system 7ff6a0000000
 +108 id 372d7 state Progress mask 4 flags 0 instance yes no 414 detail 2
 +108 id 10001 state Progress mask 4 flags 0 instance yes no 1 detail 0
 +108 id 10002 state Available mask 1 flags 0 instance no no 2 detail 0
 +108 id 10003 state Success mask 4 flags 0 instance no no 3 detail 1
 +110 id 4000000000036330 state Available mask 1 flags 0 instance no no 5 detail 2
array +108: 4 entries, states {'Progress': 2}
"""
CRASH_TEXT = ('CRASH_RECORD\tv1 level=2 hang=15s pid={pid} main_tid=33680\tstarted 2026-11-29 13:11:36 UTC t=460852843\n'
              'CRASH\tfirst chance 0xc0000005 access violation execute 0x000001ee5d9a4e40 at ?0x1ee5d9a4e40\ttid=32636 t=461463937\n'
              'CRASH_STACK\t#0 ?0x1ee5d9a4e40 #1 ds.exe+0x1c99160 #2 ds.exe+0x1c983a6\n'
              'HANG\tmain thread message pump silent for 15 s\tstack follows tid=33680\n')


class FakeCopy:
    """The copy's files in a temp folder and the thread that answers the mod's command files like the mod does."""
    def __init__(self, root, pid=4242, created=0x01dd800000000001, state=GAMEPLAY):
        self.root = Path(root); self.pid, self.created = pid, created
        self.ev = self.root / 'ev-live'; self.ev.mkdir()
        self.lab = self.root / 'lab'; self.mod = self.lab / 's0' / 'redirect-data' / 'mod'; self.mod.mkdir(parents=True)
        (self.ev / 'run-t1.json').write_text(json.dumps({'pid': pid, 'created': created, 'instance': str(self.lab / 's0')}))
        self.stamp = f'{pid}-{created:016x}'
        self.log = self.mod / f'mod-{self.stamp}.log'; self.log.write_text('POSE available reason=\n')
        self.crash = self.lab / 's0' / 'redirect-data' / f'crash-{self.stamp}.log'
        self.state = state; self.pads = []; self.commands = []; self.alive_text = 'True'; self.dialog_text = ''; self.missions_text = MISSIONS
        self.silent = False; self.on_pad = lambda lines, game: None; self.ride = 'done'; self.cargo = 'accepted'; self.shots = 0
        self.stop = False; self.thread = threading.Thread(target=self.loop, daemon=True)

    def start(self): self.thread.start(); return self
    def close(self): self.stop = True; self.thread.join(2)
    def write(self, line):
        with open(self.log, 'a') as f: f.write(line + '\n')
    def set_state(self, line): self.state = line; self.write(line)
    def write_crash(self, text, path=None): (path or self.crash).write_bytes(text.encode('utf-16-le'))

    def take(self, name):
        p = self.mod / name
        if not p.exists(): return None
        text = p.read_text(); p.unlink(); return text

    def loop(self):
        while not self.stop:
            time.sleep(0.005)
            if self.silent: continue
            if (t := self.take('puppet.ui')) is not None: self.write(self.state)
            if (t := self.take('pad.script')) is not None:
                lines = t.splitlines(); assert lines[0] == f'pad {self.stamp}', lines[0]
                self.pads.append(lines[1:]); self.write('PAD script started steps=%d' % len(lines[1:]))
                self.on_pad(lines[1:], self); self.write('PAD script finished')
            if (t := self.take('puppet.ride')) is not None:
                assert t.endswith(self.stamp + '\n'); self.commands.append(('ride', t.split()))
                self.write(f'RIDE goto {self.ride}')
            if (t := self.take('puppet.cargo')) is not None:
                assert t.endswith(self.stamp + '\n'); n = int(t.split()[1]); self.commands.append(('cargo', n))
                self.write(f'ORDER test: request {1 + n // 10**9} id {n % 10**9:x} {self.cargo}')

    # what the Windows helpers and ds.py would answer
    def runner(self, args, timeout=60):
        if args[0] == 'alive': return self.alive_text
        if args[0] == 'shot':
            self.shots += 1; p = self.ev / f't1-{args[1]}.png'; p.write_bytes(b'png'); return f'{{"width": 1}} {p}'
        return ''
    def native(self, script, *a, timeout=90):
        return self.dialog_text if script == 'dialog.py' else self.missions_text if script == 'missions.py' else ''


class Base(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(); self.addCleanup(self.tmp.cleanup)
        self.game = FakeCopy(self.tmp.name).start(); self.addCleanup(self.game.close)

    def driver(self, **kw):
        c = sd.Copy(0, 't1', self.game.ev, self.game.lab, runner=self.game.runner, native=self.game.native, poll=0.02, command_wait=0.4)
        o = sd.Oracle(c, alive_every=0.05, dialog_every=0.05)
        opts = dict(patience=0.4, calm=0.1, stuck=5.0, mission_every=0.05); opts.update(kw)
        self.out = io.StringIO()
        return sd.Driver(c, o, out=self.out, **opts)

    def events(self): return [json.loads(l) for l in self.out.getvalue().splitlines()]


class ClassifyTest(unittest.TestCase):
    def test_states(self):
        for line, kind in [(GAMEPLAY, 'calm'), ('UI state: gameplay flags=BossBattle page=unknown world=1', 'calm'),
                           ('UI state: busy flags=PrivateRoom+StayPrivateRoom page=unknown world=1', 'room'), (CUTSCENE, 'cutscene'),
                           (DEMO_PAUSE, 'demo_pause'), (LOADING, 'loading'), ('UI state: loading flags=Loading', 'loading'),
                           ('UI state: paused flags=Setup+SystemPause page=7:ui_loading_screen_menu_view', 'loading'),
                           ('UI state: loading flags=unknown (mod not ticking: a command is still pending)', 'wait'),
                           ('UI state: menu page=6 ui_common_dialogue', 'dialogue'),
                           ('UI state: gameplay flags=GameOver', 'gameover'), ('UI state: menu page=ui_game_over_menu_view flags=GameOver', 'gameover'),
                           ('UI state: gameplay flags=Cutscene', 'cutscene'), (None, 'none'),
                           (PAUSE_MENU, 'unrecognised'), (RESULT, 'unrecognised'), ('UI state: menu flags=TerminalOperation page=0:Device world=1', 'unrecognised'),
                           ('UI state: unknown flags=unknown page=8:ui_title_menu_view phase=2 layers=5/0 world=0 item=unknown', 'unrecognised'),
                           ('UI state: busy', 'unrecognised'), ('UI state: something new', 'unrecognised')]:
            self.assertEqual(sd.classify(line)[0], kind, line)
        # The terminal's own first menu after a hand-in (order 24) is left with ESC; with a dialog over it nothing is pressed.
        first = 'UI state: menu flags=TerminalOperation+Cutscene page=0:ui_device_menu_view phase=2 layers=14/0 world=1 item=unknown menu=Delivery focus=itm_delivery_first_menu#0 text="Take on Orders" dialog=none'
        self.assertEqual(sd.classify(first)[0], 'terminal'); self.assertEqual(sd.action_for('terminal', None, 0)[0], 'tap ESC 150')
        self.assertEqual(sd.classify(first.replace('dialog=none', 'dialog=pnl_delivery_confirm_dialog'))[0], 'unrecognised')

    def test_a_user_rule_wins_and_only_it(self):
        rules = [{'match': 'ui_result_menu_view', 'pad': ['tap ENTER']}]
        self.assertEqual(sd.classify(RESULT, rules)[0], 'rule'); self.assertEqual(sd.classify(PAUSE_MENU, rules)[0], 'unrecognised')

    def test_actions_alternate_and_calm_has_none(self):
        self.assertEqual(sd.action_for('demo_pause', None, 0), sd.PAUSE_SKIP); self.assertEqual(sd.action_for('demo_pause', None, 1), sd.PAUSE_CLICK)
        self.assertEqual(sd.action_for('cutscene', None, 0)[0], sd.SKIP); self.assertEqual(sd.action_for('cutscene', None, 1)[0], sd.SKIP_HELD)
        for kind in ('calm', 'room', 'unrecognised', 'wait', 'none'): self.assertEqual(sd.action_for(kind, None, 0), [])

    def test_ids(self):
        self.assertEqual(sd.parse_id('0x372d7'), 0x372d7); self.assertEqual(sd.parse_id('225000'), 225000)
        with self.assertRaises(ValueError): sd.parse_id('372d7')

    def test_orders_parse(self):
        rows = {r['id']: r for r in sd.parse_orders(MISSIONS)}
        self.assertEqual(rows['0x10001']['category'], 'main'); self.assertTrue(rows['0x10001']['under_way']); self.assertEqual(rows['0x10001']['number'], 1)
        self.assertFalse(rows['0x10002']['under_way']); self.assertEqual(rows['0x10003']['category'], 'sub'); self.assertEqual(rows['0x372d7']['category'], 'standard delivery')
        self.assertEqual(rows[hex(0x4000000000036330)]['array'], 'dynamic')


class SkipTest(Base):
    def test_through_load_cutscene_pause_dialog_to_gameplay(self):
        g = self.game; g.state = LOADING; chain = [(sd.RESUME, CUTSCENE), (sd.SKIP, DEMO_PAUSE), (sd.PAUSE_SKIP[0], 'UI state: menu page=6 ui_common_dialogue'), ('tap ENTER', GAMEPLAY)]
        def on_pad(lines, game):
            want, nxt = chain[0]
            self.assertIn(want, lines); chain.pop(0); game.set_state(nxt)
        g.on_pad = on_pad
        r = self.driver().skip(20)
        self.assertTrue(r['ok'], r); self.assertEqual(r['place'], 'world'); self.assertEqual(chain, [])
        self.assertEqual(r['actions'], {'loading': 1, 'cutscene': 1, 'demo_pause': 1, 'dialogue': 1})

    def test_unrecognised_state_is_never_clicked(self):
        g = self.game; g.state = PAUSE_MENU; d = self.driver()
        r = d.execute('skip', ['5'])
        self.assertFalse(r['ok']); self.assertEqual(r['kind'], 'stuck'); self.assertIn('unrecognised', r['why'])
        self.assertEqual(g.pads, []); self.assertFalse((g.mod / 'pad.script').exists())
        ev = Path(r['evidence']); self.assertEqual((ev / 'ui.txt').read_text().strip(), PAUSE_MENU)
        self.assertTrue(Path(r['shot']).exists()); self.assertIn('PAUSE', (ev / 'log-last60.txt').read_text() + PAUSE_MENU.upper())
        self.assertEqual(sd.exit_code(r), 4)

    def test_a_rule_handles_the_result_screen(self):
        g = self.game; g.state = RESULT; g.on_pad = lambda lines, game: game.set_state(GAMEPLAY)
        r = self.driver(rules=[{'match': 'ui_result_menu_view', 'pad': ['tap ENTER', 'wait 500']}]).skip(10)
        self.assertTrue(r['ok']); self.assertEqual(g.pads[0], ['tap ENTER', 'wait 500'])

    def test_a_hang_times_out_with_no_input(self):
        g = self.game; g.state = CUTSCENE; g.on_pad = lambda lines, game: None   # the skip never takes
        r = self.driver(stuck=60).execute('skip', ['1.5'])
        self.assertFalse(r['ok']); self.assertEqual(r['kind'], 'failed'); self.assertIn('timeout', r['why']); self.assertGreaterEqual(len(g.pads), 1)

    def test_a_mod_that_does_not_answer_is_waited_for_not_pressed(self):
        g = self.game; g.silent = True
        r = self.driver(patience=0.1).execute('skip', ['3'])
        self.assertFalse(r['ok']); self.assertEqual(g.pads, [])

    def test_a_crash_while_skipping_is_reported(self):
        g = self.game; g.state = CUTSCENE
        def crash(lines, game): game.write_crash(CRASH_TEXT.format(pid=game.pid))
        g.on_pad = crash
        r = self.driver().execute('skip', ['10'])
        self.assertEqual(r['kind'], 'fault'); self.assertEqual(r['fault']['kind'], 'crash'); self.assertEqual(sd.exit_code(r), 3)
        self.assertEqual(r['fault']['crash']['address'], '?0x1ee5d9a4e40'); self.assertEqual(r['fault']['crash']['code'], '0xc0000005')


class OracleTest(Base):
    def oracle(self): return self.driver().o

    def test_quiet_copy(self): self.assertIsNone(self.oracle().check(force=True))

    def test_crash_record_of_this_pid(self):
        self.game.write_crash(CRASH_TEXT.format(pid=self.game.pid))
        f = self.oracle().check(); self.assertEqual(f['kind'], 'crash'); self.assertEqual(f['pid'], self.game.pid)
        self.assertEqual(f['crash']['address'], '?0x1ee5d9a4e40'); self.assertTrue(f['crash']['first_chance']); self.assertIn('ds.exe+0x1c99160', f['crash']['stack'])
        self.assertEqual(f['crash']['hangs'], 1)

    def test_last_60_log_lines(self):
        for i in range(100): self.game.write(f'LINE {i}')
        self.game.write_crash(CRASH_TEXT.format(pid=self.game.pid))
        f = self.oracle().check(); self.assertEqual(len(f['last_log']), 60); self.assertEqual(f['last_log'][-1], 'LINE 99')

    def test_crash_record_of_another_pid_does_not_count(self):
        redirect = self.game.lab / 's0' / 'redirect-data'
        self.game.write_crash(CRASH_TEXT.format(pid=9999), redirect / 'crash-9999-01dd800000000009.log')       # another process's file
        self.game.write_crash(CRASH_TEXT.format(pid=9999))                                                      # this name, a header of another pid
        self.assertIsNone(self.oracle().check(force=True))

    def test_other_created_same_pid_does_not_count(self):
        self.game.write_crash(CRASH_TEXT.format(pid=self.game.pid), self.game.lab / 's0' / 'redirect-data' / f'crash-{self.game.pid}-{0x01dd8000000000ff:016x}.log')
        self.assertIsNone(self.oracle().check(force=True))

    def test_a_hang_alone_is_not_a_crash(self):
        self.game.write_crash('CRASH_RECORD\tv1 pid=%d\nHANG\tmain thread message pump silent for 15 s\n' % self.game.pid)
        o = self.oracle(); self.assertIsNone(o.check(force=True)); self.assertEqual(len(o.take_records()), 1)

    def test_process_exit(self):
        self.game.alive_text = 'False'; f = self.oracle().check(force=True); self.assertEqual(f['kind'], 'exit')

    def test_unknown_liveness_is_not_an_exit(self):
        self.game.alive_text = 'unknown: Windows could not be asked'; o = self.oracle(); self.assertIsNone(o.check(force=True)); self.assertEqual(o.unknown, 1)

    def test_error_dialog(self):
        self.game.dialog_text = "DIALOG 'ERROR'\n  [Button] OK"; f = self.oracle().check(force=True)
        self.assertEqual(f['kind'], 'dialog'); self.assertIn('ERROR', f['dialog'])

    def test_fault_latches(self):
        o = self.oracle(); self.game.alive_text = 'False'; o.check(force=True); self.game.alive_text = 'True'; self.assertEqual(o.check()['kind'], 'exit')


class VerbsTest(Base):
    def test_goto_done_and_refused(self):
        r = self.driver().goto(1145, 295, 165)
        self.assertTrue(r['ok']); self.assertEqual(self.game.commands[0][1][:4], ['goto', '1145', '295', '165'])
        self.game.ride = 'refused'; r = self.driver().execute('goto', ['1', '2', '3'])
        self.assertFalse(r['ok']); self.assertIn('refused', r['why']); self.assertTrue(Path(r['evidence']).is_dir())

    def test_goto_exact_is_place(self):
        self.assertTrue(self.driver().execute('goto', ['1054.34', '411.51', '143.63', '--exact', '--heading', '180'])['ok'])
        self.assertEqual(self.game.commands[0][1][:5], ['place', '1054.34', '411.51', '143.63', '180'])

    def test_goto_reads_the_arrival_back_when_there_is_a_presence_log(self):
        p = self.game.mod / f'presence-{self.game.stamp}.jsonl'
        p.write_text(json.dumps({'local': {'available': True, 'x': 10, 'y': 5, 'z': 20, 'yaw_deg': 0}}) + '\n')
        r = self.driver().execute('goto', ['11', '21', '5', '--timeout', '1'][:3]); self.assertTrue(r['ok']); self.assertTrue(r['verified'])
        r = self.driver().execute('goto', ['900', '900', '5'], timeout=0.4); self.assertFalse(r['ok']); self.assertIn('not within', r['why'])

    def test_goto_that_the_mod_never_answers_times_out(self):
        self.game.silent = True; r = self.driver().execute('goto', ['1', '2', '3'], timeout=0.4)
        self.assertFalse(r['ok']); self.assertIn('timeout', r['why'])

    def test_start_success_giveup_commands_and_verification(self):
        d = self.driver()
        self.assertTrue(d.execute('start', ['0x372d7'])['ok']); self.assertEqual(self.game.commands[-1], ('cargo', 0x372d7))
        self.game.missions_text = MISSIONS.replace('id 10003 state Success', 'id 10003 state Progress')
        r = d.execute('start', ['65539']); self.assertTrue(r['ok'] and r['verified'], r)
        self.game.missions_text = MISSIONS.replace('id 10001 state Progress', 'id 10001 state Success')
        r = d.execute('success', ['0x10001']); self.assertTrue(r['ok'] and r['verified'], r); self.assertEqual(self.game.commands[-1], ('cargo', 0x10001 + 10**9))
        # A completed main order reads Available with result 4 (live 2026-11-30); result 1 is one that never started.
        self.game.missions_text = MISSIONS.replace('id 10001 state Progress mask 4 flags 0 instance yes', 'id 10001 state Available mask 4 flags 4004a instance no')
        r = d.execute('success', ['0x10001']); self.assertTrue(r['ok'] and r['verified'], r)
        r = d.execute('success', ['0x10002'], timeout=0.5); self.assertFalse(r['ok']); self.assertFalse(r['verified'])
        r = d.execute('giveup', ['0x10002'], timeout=0.5); self.assertEqual(self.game.commands[-1], ('cargo', 0x10002 + 2 * 10**9))
        self.assertFalse(r['ok']); self.assertFalse(r['verified']); self.assertIn('Available', r['why'])

    def test_refused_request_and_big_id(self):
        self.game.cargo = 'refused'; r = self.driver().execute('start', ['0x10002']); self.assertFalse(r['ok']); self.assertIn('refused', r['why'])
        r = self.driver().execute('start', [str(10**9)]); self.assertFalse(r['ok']); self.assertIn('1e9', r['why']); self.assertEqual(len(self.game.commands), 1)
        self.assertEqual(self.driver().execute('start', ['372d7'])['kind'], 'usage')

    def test_orders_main_and_sub_and_all(self):
        r = self.driver().execute('orders', [])
        self.assertEqual(sorted(o['id'] for o in r['orders']), ['0x10001', '0x10002', '0x10003', '0x372d7']); self.assertEqual(sorted(o['id'] for o in r['under_way']), ['0x10001', '0x372d7'])
        self.assertEqual(self.driver().execute('orders', ['--all'])['count'], 5)
        self.game.missions_text = ''; self.assertFalse(self.driver().execute('orders', [])['ok'])

    def test_interact_presses_f_and_reports_the_ui(self):
        self.game.on_pad = lambda lines, game: game.set_state('UI state: menu flags=TerminalOperation page=0:Device world=1')
        r = self.driver().execute('interact', ['1500'])
        self.assertTrue(r['ok']); self.assertEqual(self.game.pads[0][0], 'key F 1500'); self.assertTrue(r['ui_changed']); self.assertIn('TerminalOperation', r['ui_after'])

    def test_unknown_verb_and_usage(self):
        self.assertEqual(self.driver().execute('dance', [])['kind'], 'usage'); self.assertEqual(self.driver().execute('goto', ['1'])['kind'], 'usage')
        self.assertEqual(self.driver().execute('watch', [])['kind'], 'usage')


class WatchTest(Base):
    def test_events(self):
        g = self.game; d = self.driver()
        def script():
            time.sleep(0.15); g.set_state(CUTSCENE); g.write('BODY own body 0x1 made and parked'); g.write('DOUBLE {"event":"acquired"}')
            g.write('OTHERS 2 bodies'); g.write('MAP area 226'); g.write('unrelated line')
            g.missions_text = MISSIONS.replace('id 10002 state Available', 'id 10002 state Progress'); time.sleep(0.2)
            g.write_crash(CRASH_TEXT.format(pid=g.pid))
        threading.Thread(target=script, daemon=True).start()
        r = d.execute('watch', ['5'])
        self.assertEqual(r['kind'], 'fault'); evs = self.events(); kinds = [e['ev'] for e in evs]
        for k in ('watch_start', 'ui', 'body', 'double', 'others', 'world', 'mission', 'crash_record', 'fault'): self.assertIn(k, kinds)
        self.assertNotIn('unrelated', self.out.getvalue()); self.assertEqual([e for e in evs if e['ev'] == 'ui'][0]['kind'], 'cutscene')
        m = [e for e in evs if e['ev'] == 'mission'][0]; self.assertEqual((m['id'], m['was'], m['to']), ('0x10002', 'Available', 'Progress'))
        self.assertTrue((Path(r['evidence']) / 'log-last60.txt').exists())
        self.assertEqual(len((self.game.ev / 'storydrive-t1' / 'events.jsonl').read_text().splitlines()), len(evs))

    def test_game_exit_ends_the_watch(self):
        g = self.game; d = self.driver()
        threading.Thread(target=lambda: (time.sleep(0.15), setattr(g, 'alive_text', 'False')), daemon=True).start()
        r = d.execute('watch', ['5']); self.assertEqual(r['fault']['kind'], 'exit'); self.assertIn('exit', [e['ev'] for e in self.events()])

    def test_quiet_watch_ends_ok(self):
        r = self.driver().execute('watch', ['0.3']); self.assertTrue(r['ok']); self.assertEqual(self.events()[-1]['ev'], 'watch_end')

    def test_a_crash_of_another_pid_is_not_reported(self):
        self.game.write_crash(CRASH_TEXT.format(pid=1), self.game.lab / 's0' / 'redirect-data' / 'crash-1-01dd800000000001.log')
        self.assertTrue(self.driver().execute('watch', ['0.3'])['ok'])


class StepTest(Base):
    def test_stops_at_the_first_failure_with_evidence(self):
        self.game.ride = 'refused'
        r = self.driver().step(['wait 0.05', 'goto 1 2 3', 'wait 0.05'])
        self.assertFalse(r['ok']); self.assertEqual((r['failed_at'], r['ran'], r['of']), (1, 2, 3))
        self.assertTrue((Path(r['steps'][1]['evidence']) / 'result.json').exists()); self.assertEqual(len(self.game.commands), 1)

    def test_all_pass_with_dict_steps(self):
        r = self.driver().step([{'verb': 'goto', 'args': [1, 2, 3], 'timeout': 5}, {'verb': 'start', 'args': ['0x10001']}, 'orders'])
        self.assertTrue(r['ok'], r); self.assertEqual(r['ran'], 3)

    def test_step_timeout(self):
        self.game.silent = True; t0 = time.time()
        r = self.driver().step([{'verb': 'goto', 'args': [1, 2, 3], 'timeout': 0.3}, 'wait 0.05'])
        self.assertEqual((r['ok'], r['ran']), (False, 1)); self.assertLess(time.time() - t0, 3)

    def test_a_crash_in_a_step_stops_the_list(self):
        self.game.write_crash(CRASH_TEXT.format(pid=self.game.pid))
        r = self.driver().step(['wait 0.05', 'wait 0.05'])
        self.assertEqual((r['ok'], r['kind'], r['ran']), (False, 'fault', 1)); self.assertEqual(r['fault']['crash']['address'], '?0x1ee5d9a4e40')


class CliTest(Base):
    def test_main_runs_a_step_file_and_exits_with_the_code(self):
        steps = Path(self.tmp.name) / 'steps.json'; steps.write_text(json.dumps(['goto 1 2 3', 'start 0x10001']))
        out = io.StringIO()
        argv = ['0', 't1', 'step', str(steps), '--ev', str(self.game.ev), '--lab', str(self.game.lab), '--poll', '0.02']
        code = sd.main(argv, runner=self.game.runner, native=self.game.native, out=out)
        self.assertEqual(code, 0, out.getvalue()); self.assertTrue(json.loads(out.getvalue().splitlines()[-1])['ok'])
        self.game.alive_text = 'False'
        out = io.StringIO(); code = sd.main(['0', 't1', 'orders', '--ev', str(self.game.ev), '--lab', str(self.game.lab), '--poll', '0.02'], runner=self.game.runner, native=self.game.native, out=out)
        self.assertEqual(code, 3)

    def test_negative_coordinates_parse(self):
        out = io.StringIO()
        code = sd.main(['0', 't1', 'goto', '-1145', '-295.5', '165', '--ev', str(self.game.ev), '--lab', str(self.game.lab), '--poll', '0.02'], runner=self.game.runner, native=self.game.native, out=out)
        self.assertEqual(code, 0, out.getvalue()); self.assertEqual(self.game.commands[0][1][1:4], ['-1145', '-295.5', '165'])


if __name__ == '__main__':
    unittest.main()
