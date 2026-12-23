"""Batch E of the backlog smokes (bugmarks, playerkeys, crowd) against the fake game and server.

Each smoke runs exactly as dskit would run it, with bsmoke_fake's World answering: a passing world (the mod's real log lines,
the server's routes, files in the formats the game and the server write, the stand-in's output) must pass with every named
check true; each mutant is the same world with one reaction missing or wrong and must fail with the right check false.
bugmarks runs the mod checkout's real tools/diag_report.py over diagnostics logs this test writes with the real FNV chain."""
import contextlib
import json
import os
import re
import subprocess
import sys
import tempfile
import unittest
import smoketestenv  # noqa: F401  (a temporary DSKIT_CONFIG, before any kit module)
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bsmoke_fake
from bsmoke_fake import World, run_smoke, FakeLive, FakeRuntime
import feature_smoke as smoke

KIT = Path(__file__).resolve().parents[1] / 'kit'
import modref
MOD = modref.mod_checkout()
MOD_CONFIG = MOD / 'mod/config.cpp'
NAMES = ('bugmarks', 'playerkeys', 'crowd')


def offline_env():
    return {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_')) and k not in ('W', 'T', 'EV')}


@contextlib.contextmanager
def folders(mod=None, make_run=True):
    """The fake copies folder (LAB/sN/...), the server's run folder and a mod checkout (the real one, or a stub with the binaries)."""
    with tempfile.TemporaryDirectory() as root:
        root = Path(root)
        lab, run, stub = root / 'lab', root / 'run', root / 'mod'
        for s in (0, 1):
            (lab / f's{s}' / 'logs').mkdir(parents=True)
            (lab / f's{s}' / 'redirect-data' / 'mod').mkdir(parents=True)
        if make_run:
            run.mkdir()
        if mod is None:
            for exe in ('world/build/openstrand-server.exe', 'mod/build/coop-swarm.exe'):
                (stub / exe).parent.mkdir(parents=True, exist_ok=True)
                (stub / exe).write_bytes(b'MZ')
        real = FakeLive.__init__
        def init(self, *args, **kw):
            real(self, *args, **kw)
            self.lab, self.run, self.mod = lab, run, mod or stub
        with mock.patch.object(FakeLive, '__init__', init):
            yield lab, run


# -------------------------------------------------------------------------------------------------------------- bugmarks
class Diag:
    """A game's diagnostics log as the game writes it: `N UTC-ms FNV text`, the FNV chain continuing from line to line."""
    def __init__(self, lab, slot):
        self.path = lab / f's{slot}' / 'logs' / f'20261129-000000_game_p{100 + slot}.log'
        self.n, self.chain = 0, 2166136261
        self.path.write_text('')
        self.add(1_000, 'session start: game')

    def add(self, utc, text):
        payload = f'{self.n} {utc} {text}'.encode()
        for byte in payload:
            self.chain = ((self.chain ^ byte) * 16777619) & 0xffffffff
        with self.path.open('a') as f:
            f.write(f'{self.n} {utc} {self.chain:08x} {text}\n')
        self.n += 1

    def flight(self, mark, text='flight'):
        self.path.with_name(self.path.stem + f'.flight-{mark}.txt').write_text(f'BUGMARK {mark}\n{text}\n')


BASE, DELAY = 1_795_000_000_000, 150
HOST_FIRST, HOST_SECOND, VISIT = 4_000_000_001, 4_000_000_002, 3_000_000_001


def bug_world(lab, run, skew=0, **flaws):
    """Both games' presses. flaws: visitor_deaf, second_sent, no_flight, server_twice, no_server, no_sender, dead."""
    w = World()
    diag = [Diag(lab, 0), Diag(lab, 1)]
    def server(mark, who, relay_id, at):
        if flaws.get('no_server'):
            return
        with (run / 'events.log').open('a') as f:
            for _ in range(2 if flaws.get('server_twice') else 1):
                f.write(f'[x] bugmark {mark} from {relay_id} ({who}) at {at}\n')
    def host(w, slot, args):
        diag[0].add(BASE, f'BUGMARK {HOST_FIRST}')
        diag[0].add(BASE + 850, f'BUGMARK {HOST_SECOND}')
        diag[0].add(BASE + 850, f'BUGMARK {HOST_SECOND} not sent to the server: at most one every 2 s and 30 an hour')
        if not flaws.get('no_flight'):
            diag[0].flight(HOST_FIRST); diag[0].flight(HOST_SECOND); diag[1].flight(HOST_FIRST)
        if not flaws.get('visitor_deaf'):
            sender = 'Someone' if flaws.get('no_sender') else 'Host Sam'
            diag[1].add(BASE + DELAY + skew, f'BUGMARK {HOST_FIRST} from {sender}')
        if flaws.get('second_sent'):
            diag[1].add(BASE + 850 + DELAY + skew, f'BUGMARK {HOST_SECOND} from Host Sam')
        server(HOST_FIRST, 'Host Sam', 'c9', BASE)
    def visitor(w, slot, args):
        t = BASE + 5_000
        diag[1].add(t + skew, f'BUGMARK {VISIT}')
        diag[1].flight(VISIT); diag[0].flight(VISIT)
        diag[0].add(t + DELAY, f'BUGMARK {VISIT} from Visiting Sam')
        server(VISIT, 'Visiting Sam', 'ca', t)
    w.on_ds(r'^pad key F2', host, slot=0)
    w.on_ds(r'^pad key F2', visitor, slot=1)
    w.alive = not flaws.get('dead')
    return w


class Bugmarks(unittest.TestCase):
    CHECKS = ['diag_logs_found', 'host_marks_logged', 'host_marks_distinct', 'second_press_not_sent', 'visitor_got_first_mark',
              'visitor_never_got_second_mark', 'host_flight_files', 'visitor_flight_file_for_first', 'server_logged_first_once_with_name',
              'server_never_logged_second', 'visitor_mark_logged', 'host_got_visitor_mark', 'server_logged_visitor_mark_once',
              'marks_all_distinct', 'diag_report_ran_and_clean', 'diag_chains_verify', 'report_lists_each_games_marks',
              'report_lists_flight_files', 'shared_marks_are_the_received_ones', 'align_estimated_an_offset', 'offset_small_on_one_clock',
              'aligned_marks_within_2s', 'timeline_has_both_games', 'alive', 'crash_records_clean', 'saves_unchanged']

    def run_world(self, **flaws):
        skew = flaws.pop('skew', 0)
        with folders(mod=MOD) as (lab, run):
            return run_smoke('bugmarks', bug_world(lab, run, skew=skew, **flaws))

    @unittest.skipUnless((MOD / 'tools/diag_report.py').exists(), 'the mod checkout has no tools/diag_report.py')
    def test_a_passing_world_passes_every_check(self):
        report, code = self.run_world()
        self.assertEqual(code, 0, report)
        for name in self.CHECKS:
            self.assertIs(report.get(name), True, (name, report))
        self.assertEqual(report['shared_marks'], sorted([HOST_FIRST, VISIT]))
        self.assertEqual(report['offset_ms'], 0)

    @unittest.skipUnless((MOD / 'tools/diag_report.py').exists(), 'the mod checkout has no tools/diag_report.py')
    def test_mutants_fail_with_the_right_check_false(self):
        for flaws, failing in [
                (dict(visitor_deaf=True), 'visitor_got_first_mark'),               # the other game never logs the mark
                (dict(no_sender=True), 'visitor_got_first_mark'),                   # logged without the sender's name
                (dict(second_sent=True), 'visitor_never_got_second_mark'),         # the rate limit not applied
                (dict(no_flight=True), 'host_flight_files'),                        # no flight files
                (dict(server_twice=True), 'server_logged_first_once_with_name'),   # the server's count wrong
                (dict(no_server=True), 'server_logged_first_once_with_name'),
                (dict(skew=10_000), 'offset_small_on_one_clock'),                  # a clock ten seconds off: the estimate shows it
                (dict(dead=True), 'alive')]:
            with self.subTest(flaws=flaws):
                report, code = self.run_world(**flaws)
                self.assertEqual(code, 1, report)
                self.assertIs(report.get(failing), False, (failing, report))

    @unittest.skipUnless((MOD / 'tools/diag_report.py').exists(), 'the mod checkout has no tools/diag_report.py')
    def test_a_broken_chain_fails_the_report_checks(self):
        with folders(mod=MOD) as (lab, run):
            w = bug_world(lab, run)
            real = w.ds_rules[0][2]
            def corrupt(w, slot, args):
                real(w, slot, args)
                text = (lab / 's1' / 'logs' / '20261129-000000_game_p101.log').read_text().replace('from Host Sam', 'from Host Sax')
                (lab / 's1' / 'logs' / '20261129-000000_game_p101.log').write_text(text)
            w.ds_rules[0] = (w.ds_rules[0][0], 0, corrupt)
            report, code = run_smoke('bugmarks', w)
        self.assertEqual(code, 1, report)
        self.assertIs(report.get('diag_chains_verify'), False)


# ------------------------------------------------------------------------------------------------------------- playerkeys
def fake_run(w, flaws, ids=(201, 202)):
    """subprocess.run for the smoke's own tools: wslpath, openstrand-server keygen and call."""
    def run(args, **kw):
        out = lambda text, code=0: subprocess.CompletedProcess(args, code, text, '')
        if args[0] == 'wslpath':
            return out(str(args[-1]) + '\n')
        who = re.search(r'(host|visit|bea)\.key', str(args[args.index('--out') + 1] if '--out' in args else args[args.index('--key') + 1])).group(1)
        if args[1] == 'keygen':
            return out(f'pub-{who}\n')
        if args[1] == 'call':
            body = json.loads(args[-1])
            assert body['player'] == f'ed25519-pub-{who}', body
            if flaws.get('no_ticket'):
                return out('', 3)
            name = args[-2]
            if name == 'ticket':
                return out(json.dumps({'ticket': f'T-{who}', 'expires': 1}))
            if name == 'relay-token':
                return out(json.dumps({'token': f'R-{who}', 'relay_id': ids[0] if who == 'host' else ids[1], 'expires': 1}))
            if name == 'notice-token':
                return out(json.dumps({'token': f'N-{who}', 'expires': 1}))
        raise AssertionError(('unexpected subprocess', args))
    return run


def keys_world(**flaws):
    """The identity-keys server and both games. flaws: by_name (a game signs in by name), name_ok (the server takes a name),
    spent_ok, no_names, frozen (the server's clock stands still), second_lost_s1, first_lost_s0, no_relay, no_ticket, dead."""
    w = World()
    clock = {'t': 1_000}
    stand = {}
    w.logs['trace'] = ''
    def setup(self, configure, server_args=(), before_launch=None, baseline=('ep3-28h',), launch=True, rankings=False):
        self.start_server(server_args, rankings)              # the smoke's own (identity keys)
        self.world.configs = []
        for slot in (0, 1):
            c = {}
            configure(c, slot)
            self.world.configs.append(c)
        self.world.calls.append(('setup', tuple(server_args), tuple(baseline), bool(rankings)))
        trace = self.world.logs['trace']
        self.world.logs['trace'] = trace + ('/k/hostsam/auth/ds\n' if flaws.get('by_name') else '') + '/t/<ticket>/auth/ds\n' * 2
        if not flaws.get('no_relay'):
            for s in (0, 1):
                self.world.log(s, 'RELAY online (broadcast)')
    def policy(w, body, token):
        if not flaws.get('frozen'):
            clock['t'] += 100
        names = [] if flaws.get('no_names') else ['Host Sam', 'Visiting Sam']
        return {'time': clock['t'], 'players': {'count': 2}, 'online': {'names': names}}
    def name_signin(w, body, token):
        if flaws.get('name_ok'):
            return {'session': {'token': 'x'}}
        raise RuntimeError('HTTP /k/hostsam/auth/ds: 403')
    def ticket_signin(w, body, token):
        ticket = re.search(r'/t/([^/]+)/auth/ds', w.http_path)[1]
        if ticket == 'T-bea' and (not stand.get('bea') or flaws.get('spent_ok')):   # once; nobody of hers is in touch later
            stand['bea'] = True
            return {'session': {'token': 'bea-token'}}
        if ticket == 'T-host' and not flaws.get('locked_out'):   # his game is in touch
            return {'session': {'token': 'again'}}
        raise RuntimeError('HTTP ' + w.http_path + ': 403')
    def create(w, body, token):
        assert token == 'bea-token', token
        stand['n'] = stand.get('n', 0) + 1
        oid = f'n{stand["n"]:012d}'
        for s in (0, 1):
            lost = (flaws.get('second_lost_s1') and s == 1 and stand['n'] == 2) or (flaws.get('first_lost_s0') and s == 0 and stand['n'] == 1)
            if not lost:
                w.stand.setdefault(s, []).append([100 + stand['n'], 'n', 2, 1, oid])
        return {'id': oid}
    w.stand = {}
    w.route('GET', r'/coop/policy', policy)
    w.route('GET', r'^/k/', name_signin)
    w.route('GET', r'^/t/', ticket_signin)
    w.route('POST', r'/gate/e/createObject', create)
    w.reader('records', lambda w, slot, args: w.stand.get(slot, []))
    w.alive = not flaws.get('dead')
    w.setup_patch = setup
    w.fake_run = fake_run(w, flaws)
    return w


class Keys(unittest.TestCase):
    CHECKS = ['server_listening', 'both_signed_in_with_tickets', 'no_sign_in_by_name', 'name_sign_in_refused', 'relay_taken_with_tokens',
              'server_lists_both_players', 'first_structure_made', 'first_structure_stands_s0', 'first_structure_stands_s1',
              'grace_elapsed', 'spent_ticket_refused', 'ticket_good_while_its_game_is_in_touch', 'server_still_lists_both_players', 'second_structure_made',
              'second_structure_stands_after_ticket_expired_s0', 'second_structure_stands_after_ticket_expired_s1', 'alive',
              'crash_records_clean', 'saves_unchanged']

    def run_world(self, **flaws):
        w = keys_world(**flaws)
        spawned = []
        def spawn(self, args, **kw):
            kw['stdout'].write('openstrand-server listening on 127.0.0.1\n'); kw['stdout'].flush()
            spawned.append(args)
            return mock.Mock()
        # The http helper of FakeLive does not tell a route its path: keep it, so the ticket route can read it.
        real_http = FakeLive.http
        def http(self, method, path, body=None, token='', header='Authorization'):
            self.world.http_path = path
            return real_http(self, method, path, body, token, header)
        with folders(make_run=False) as (lab, run), mock.patch.object(FakeLive, 'setup', w.setup_patch), \
                mock.patch.object(FakeLive, 'http', http), mock.patch.object(FakeRuntime, 'spawn', spawn, create=True), \
                mock.patch('subprocess.run', w.fake_run):
            report, code = run_smoke('playerkeys', w)
        w.spawned = spawned
        return w, report, code

    def test_a_passing_world_passes_every_check(self):
        w, report, code = self.run_world()
        self.assertEqual(code, 0, report)
        for name in self.CHECKS:
            self.assertIs(report.get(name), True, (name, report))
        # The server is started with player keys and the games get ticket addresses, relay tokens and notice tokens.
        args = w.spawned[0]
        self.assertIn('identity=keys', args)
        self.assertIn('build=everyone', w.calls[0][1] if w.calls and w.calls[0][0] == 'setup' else
                      [c[1] for c in w.calls if c[0] == 'setup'][0])
        urls = [c['online_server'] for c in w.configs]
        self.assertTrue(urls[0].endswith('/t/T-host/auth/ds') and urls[1].endswith('/t/T-visit/auth/ds'), urls)
        self.assertEqual([(c['relay_key'], c['player_id'], c['strand_token'], c['build_received']) for c in w.configs],
                         [('R-host', 201, 'N-host', True), ('R-visit', 202, 'N-visit', True)])
        self.assertEqual(report['optional']['game_signs_in_again']['result'], 'skipped')

    def test_mutants_fail_with_the_right_check_false(self):
        for flaws, failing in [
                (dict(by_name=True), 'no_sign_in_by_name'),                     # a game signs in by name
                (dict(name_ok=True), 'name_sign_in_refused'),                  # the server takes a name
                (dict(no_relay=True), 'relay_taken_with_tokens'),              # the relay never answers the tokens
                (dict(no_names=True), 'server_lists_both_players'),            # the server does not list the players
                (dict(first_lost_s0=True), 'first_structure_stands_s0'),        # the structure never reaches a game
                (dict(second_lost_s1=True), 'second_structure_stands_after_ticket_expired_s1'),   # lost after the ticket is spent
                (dict(spent_ok=True), 'spent_ticket_refused'),                  # the spent ticket still works
                (dict(locked_out=True), 'ticket_good_while_its_game_is_in_touch'),   # a game that signs in again is refused
                (dict(frozen=True), 'grace_elapsed'),                           # the server's clock never passes the grace
                (dict(dead=True), 'alive')]:
            with self.subTest(flaws=flaws):
                w, report, code = self.run_world(**flaws)
                self.assertEqual(code, 1, report)
                self.assertIs(report.get(failing), False, (failing, report))


# ------------------------------------------------------------------------------------------------------------------- crowd
COUNT = 12


class FakePopen:
    """coop-swarm: the output file is the stand-in's; wait() is the moment the stop file is taken."""
    world = None

    def __init__(self, args, **kw):
        self.args, self.out, self.done = args, kw['stdout'], False
        w = FakePopen.world
        w.swarm_args = args
        w.on_swarm(w)

    def wait(self, timeout=None):
        w = FakePopen.world
        if not self.done:
            self.done = True
            w.on_stop(w)
            self.out.write(w.swarm_output); self.out.flush()
        return 0

    def poll(self):
        return 0 if self.done else None

    def terminate(self):
        self.done = True

    kill = terminate


def crowd_world(lab, **flaws):
    """Two games, COUNT stand-ins. flaws: s1_few, labels_stay_few, no_label_lines, no_chat, no_host_ping, no_visitor_ping, malformed,
    no_name_for_standin, wrong_real_name, stays_s0, no_relay_lines, dead, no_position."""
    w = World()
    labels = {'n': 4}
    if not flaws.get('no_position'):
        (lab / 's0/redirect-data/mod/presence-100-0000000000000000.jsonl').write_text(
            json.dumps({'local': {'available': False}}) + '\n' + json.dumps({'local': {'available': True, 'x': 1.5, 'y': 2.5, 'z': 3.5}}) + '\n')
    ids = range(1001, 1001 + COUNT)
    def near(s, n):
        return f'OTHERS near {n} connected {n} bodies made {n} shown {n}'
    def on_swarm(w):
        w.log(0, near(0, COUNT + 1))
        w.log(1, near(1, COUNT + 1 if not flaws.get('s1_few') else 6))
    def on_stop(w):
        w.log(1, near(1, 1))
        if not flaws.get('stays_s0'):
            w.log(0, near(0, 1))
    def tag_all(w, slot, args):
        w.log(slot, 'TAG test: a label for every shown body (no limit)')
        if not flaws.get('labels_stay_few'):
            labels['n'] = COUNT + 1
        if not flaws.get('no_label_lines'):
            for i in ids:
                w.log(slot, f'TAG player {i} shown')
    def chat(w, slot, args):
        if not flaws.get('no_chat'):
            w.log(0, 'QUICKCHAT sent: Ready'); w.log(1, 'QUICKCHAT from Host Sam: Ready')
    def ping(w, slot, args):
        if slot == 0 and not flaws.get('no_host_ping'):
            w.log(0, 'PING sent at 1,2,3 (aimed: camera row'); w.log(1, 'PING from Host Sam at 1,2,3')
        if slot == 1 and not flaws.get('no_visitor_ping'):
            w.log(0, 'PING from Visiting Sam at 4,5,6')
    def relay_line(w):
        for s in (0, 1):
            if not flaws.get('no_relay_lines'):
                w.log(s, f'RELAY broadcast online near {COUNT + 1} taken 90 in 40 (2000 bytes) out 40 (900 bytes) frames 20 accepted 5 refused 0 '
                         f'unknown 0 malformed {3 if flaws.get("malformed") else 0} fetches 0 clock offset 1 ms rtt 2 ms')
    w.on_ds(r'^cmd puppet\.ride tag all', tag_all)
    w.on_ds(r'^pad tap C', chat, slot=0)
    w.on_ds(r'^pad key B', ping)
    w.reader('status', lambda w, slot, args: {'status': {'labels_shown': labels['n']}})
    names = [f'SWARM name id=201 "{"Hots Sam" if flaws.get("wrong_real_name") else "Host Sam"}"', 'SWARM name id=202 "Visiting Sam"']
    names += [f'SWARM name id={i} "Sam {i}"' for i in ids if not (flaws.get('no_name_for_standin') and i == 1005)]
    w.swarm_output = '\n'.join(names + ['SWARM signal id=1001 from=201 name="Host Sam" kind=ping',
                                         'SWARM traffic mode=broadcast seconds=1.0 per player and second: in=1 in_bytes=1 out=1 out_bytes=1 heard=1',
                                         'SWARM done']) + '\n'
    w.on_swarm, w.on_stop, w.relay_line = on_swarm, on_stop, relay_line
    w.alive = not flaws.get('dead')
    return w


class Crowd(unittest.TestCase):
    CHECKS = ['porter_position_known', 'crowd_drawn_s0', 'crowd_drawn_s1', 'tag_all_taken_s0', 'labels_for_every_body_s0',
              'label_line_per_standin_s0', 'tag_all_taken_s1', 'labels_for_every_body_s1', 'label_line_per_standin_s1',
              'quick_chat_reached_visitor_in_crowd', 'host_ping_reached_visitor_in_crowd', 'visitor_ping_reached_host_in_crowd',
              'both_alive_through_soak', 'logs_grew_through_soak', 'relay_lines_kept_coming_s0', 'relay_near_whole_crowd_s0',
              'relay_nothing_malformed_s0', 'relay_lines_kept_coming_s1', 'relay_near_whole_crowd_s1', 'relay_nothing_malformed_s1',
              'crowd_left_s0', 'crowd_left_s1', 'standins_read_real_names', 'standins_read_each_others_names', 'alive',
              'crash_records_clean', 'saves_unchanged']

    def run_world(self, **flaws):
        popen_world = {}
        with folders() as (lab, run):
            w = crowd_world(lab, **flaws)
            FakePopen.world = w
            def alive(self, slots=(0, 1)):          # the soak's polling is when the games' relay lines come
                if self.world.alive:
                    self.world.relay_line(self.world)
                return self.world.alive
            def run_(args, **kw):
                return subprocess.CompletedProcess(args, 0, str(args[-1]) + '\n', '')
            with mock.patch('subprocess.Popen', FakePopen), mock.patch('subprocess.run', run_), mock.patch.object(FakeLive, 'alive', alive):
                report, code = run_smoke('crowd', w)
        return w, report, code

    def test_a_passing_world_passes_every_check(self):
        w, report, code = self.run_world()
        self.assertEqual(code, 0, report)
        for name in self.CHECKS:
            self.assertIs(report.get(name), True, (name, report))
        args = w.swarm_args
        self.assertEqual(args[args.index('--count') + 1], str(COUNT))
        self.assertEqual(args[args.index('--centre') + 1:args.index('--centre') + 4], ['1.5', '2.5', '3.5'])
        self.assertIn('--names', args)
        self.assertEqual(report['standins_heard_pings'], 1)
        self.assertEqual(report['labels_default'], [4, 4])
        self.assertEqual(sorted(a[1] for a in w.calls if a[0] == 'ds' and a[2][:2] == ('cmd', 'puppet.ride')), [0, 1])

    def test_mutants_fail_with_the_right_check_false(self):
        for flaws, failing in [
                (dict(s1_few=True), 'crowd_drawn_s1'),                         # a game does not draw them all
                (dict(labels_stay_few=True), 'labels_for_every_body_s0'),       # only the nearest few are named
                (dict(no_label_lines=True), 'label_line_per_standin_s1'),
                (dict(no_chat=True), 'quick_chat_reached_visitor_in_crowd'),    # a group feature lost in the crowd
                (dict(no_host_ping=True), 'host_ping_reached_visitor_in_crowd'),
                (dict(no_visitor_ping=True), 'visitor_ping_reached_host_in_crowd'),
                (dict(malformed=True), 'relay_nothing_malformed_s0'),
                (dict(no_relay_lines=True), 'relay_lines_kept_coming_s1'),
                (dict(no_name_for_standin=True), 'standins_read_each_others_names'),
                (dict(wrong_real_name=True), 'standins_read_real_names'),
                (dict(stays_s0=True), 'crowd_left_s0'),
                (dict(no_position=True), 'porter_position_known'),
                (dict(dead=True), 'both_alive_through_soak')]:
            with self.subTest(flaws=flaws):
                w, report, code = self.run_world(**flaws)
                self.assertEqual(code, 1, report)
                self.assertIs(report.get(failing), False, (failing, report))


# ----------------------------------------------------------------------------------------------------- plans and config keys
class Plans(unittest.TestCase):
    def dry(self, name):
        done = subprocess.run([sys.executable, '-B', str(KIT / f'{name}_smoke.py'), 'example', '--dry'], capture_output=True, text=True,
                              env=offline_env(), cwd=str(KIT), timeout=120)
        self.assertEqual(done.returncode, 0, done.stderr[-600:])
        return json.loads(done.stdout)

    def test_dry_plans_describe_the_scenario_without_a_game(self):
        for name in NAMES:
            with self.subTest(name=name):
                plan = self.dry(name)
                self.assertEqual(plan['feature'], name)
                self.assertTrue(plan['assertions'] and plan['commands'] and plan['config_keys'])
                self.assertIn(smoke.FEATURES[name][0], plan['config_keys'])
                self.assertFalse(plan['live_verified'])

    def test_the_plan_lists_the_checks_the_tests_name(self):
        for name, cls in (('bugmarks', Bugmarks), ('playerkeys', Keys), ('crowd', Crowd)):
            plain = {c.strip("'") for c in self.dry(name)['assertions'] if re.fullmatch(r"'[a-z0-9_]+'", c)}
            wanted = {c for c in cls.CHECKS if not c.endswith(('_s0', '_s1')) and c not in ('crash_records_clean', 'saves_unchanged')}
            self.assertFalse(wanted - plain, (name, sorted(wanted - plain)))

    @unittest.skipUnless(MOD_CONFIG.exists(), 'no mod checkout with mod/config.cpp')
    def test_config_keys_are_in_the_real_mods_unknown_key_guard(self):
        guard = smoke.config_keys(MOD_CONFIG.read_text())
        for name in NAMES:
            keys = set(self.dry(name)['config_keys'])
            self.assertFalse(keys - guard, (name, sorted(keys - guard)))

    def test_ports_follow_the_registered_order(self):
        order = ['groupscan', 'groupfootpaths', 'groupvoidouts', 'grouptogether', 'travel', 'buildsocial', 'playermap', 'playerhud',
                 'playerstats', 'routepub', 'serverrules', 'dashboard', 'bugmarks', 'playerkeys', 'crowd']
        for name in NAMES:
            text = (KIT / f'{name}_smoke.py').read_text()
            self.assertIn(str(47990 + 2 * order.index(name)), re.search(r"Live\('%s', sys\.argv\[1\], (\d+)\)" % name, text)[1])


if __name__ == '__main__':
    unittest.main()
