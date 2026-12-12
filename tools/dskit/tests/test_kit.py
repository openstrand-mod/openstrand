"""Game-free checks of the live kit: its environment rules, the key-step translation and the entry point's refusals."""
# The kit reads its settings once, at import: give it a throw-away config (state in a temp folder) before anything imports it.
import atexit, json as _json, os as _os, shutil as _shutil, tempfile as _tempfile
_CFG = _tempfile.mkdtemp(prefix='dskit-test-'); atexit.register(_shutil.rmtree, _CFG, True)
with open(_os.path.join(_CFG, 'dskit.json'), 'w') as _f: _json.dump(dict(state=_os.path.join(_CFG, 'state')), _f)
for _k in ('DSKIT_STATE', 'DSKIT_SESSION', 'DSKIT_LIVE_LOCK'): _os.environ.pop(_k, None)
_os.environ['DSKIT_CONFIG'] = _os.path.join(_CFG, 'dskit.json')
import json, math, os, subprocess, sys, tempfile, unittest
from pathlib import Path

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import kitinput


def clean_env(**extra):
    """The environment of a child process: no kit variable of this shell, the throw-away config of this test run."""
    env = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'LAB_', 'DS_', 'DSKIT_')) and k not in ('W', 'T', 'EV')}
    env['DSKIT_CONFIG'] = os.environ['DSKIT_CONFIG']
    env.update(extra)
    return env


class Input(unittest.TestCase):
    def test_steps_become_pad_script_lines(self):
        self.assertEqual(kitinput.scripted(['focus', 'wait:1200', 'tap:7C', 'hold:W:900', 'tap:F:250', 'hold:4C:500', 'click:L', 'mhold:R:700']),
                         ['wait 1200', 'key x7C 120', 'wait 250', 'key W 900', 'key F 250', 'wait 250', 'key x4C 500', 'click L 120', 'click R 700'])

    def test_names_and_hex_keys(self):
        # One letter and longer names are names; exactly two hex digits are a virtual key (F5 is 0xF5, as before).
        self.assertEqual(kitinput.scripted(['tap:ENTER', 'hold:SHIFT:10', 'hold:F5:10', 'hold:E:10', 'hold:F:10', 'hold:0d:10']),
                         ['key ENTER 120', 'wait 250', 'key SHIFT 10', 'key xF5 10', 'key E 10', 'key F 10', 'key x0D 10'])

    def test_look_keeps_the_distance_within_the_speed_limit(self):
        for dx, dy in ((30, 0), (-2500, 0), (0, 2500), (20000, -7000), (1, 1)):
            (line,) = kitinput.scripted([f'look:{dx}:{dy}']); _, sx, sy, ms = line.split()
            self.assertLessEqual(max(abs(int(sx)), abs(int(sy))), kitinput.MAX_MOUSE_SPEED)
            self.assertAlmostEqual(int(sx) * int(ms) / 1000, dx, delta=max(1, abs(dx) * 0.01))
            self.assertAlmostEqual(int(sy) * int(ms) / 1000, dy, delta=max(1, abs(dy) * 0.01))
        self.assertEqual(kitinput.scripted(['look:0:0']), [])

    def test_steps_without_a_scripted_form_are_refused_whole(self):
        self.assertIsNone(kitinput.scripted(['hold:W:100', 'at:0.5:0.5']))
        self.assertIsNone(kitinput.scripted(['mdown:L']))

    def test_duration(self):
        self.assertEqual(kitinput.duration_ms(['wait 100', 'key W 900', 'mouse 500 0 60', 'click L 120']), 100 + 900 + 60 + 320)


# What no tool of the kit may name: this PC's folders, a private session's variables (written in pieces: this file is scanned too).
PRIVATE = '|'.join(['/ho' + 'me/[a-z]', 'C:\\\\co' + 'op', '/mnt/c/(co' + 'op|Users|Python)', 'COOP_' + 'SESSION_ID', 'COOP_' + 'NOTES', 'LAB_' + 'OWNER'])
SECOND_PC = ('la' + 'ne', 'lap' + 'top')


class Environment(unittest.TestCase):
    def run_kitenv(self, **env):
        return subprocess.run([sys.executable, '-B', '-c', 'import kitenv; print(kitenv.N); print(kitenv.TOOLS); print(kitenv.DS)'],
                              cwd=KIT, env=clean_env(**env), capture_output=True, text=True)

    def test_needs_no_session_claim(self):
        r = self.run_kitenv()   # only the settings: the default run name is `local`
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(r.stdout.split(), [str(Path(os.environ['DSKIT_CONFIG']).parent / 'state/runs/local'), str(KIT), str(KIT.parent)])

    def test_paths_come_from_the_run_name_and_the_kit_folder(self):
        r = self.run_kitenv(DSKIT_SESSION='s-1')
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(r.stdout.split(), [str(Path(os.environ['DSKIT_CONFIG']).parent / 'state/runs/s-1'), str(KIT), str(KIT.parent)])
        self.assertNotEqual(self.run_kitenv(DSKIT_SESSION='../x').returncode, 0)   # a run name is one folder name

    def test_mod_checkout_must_be_a_mod_checkout(self):
        with tempfile.TemporaryDirectory() as d:
            env = dict(DSKIT_SESSION='s', DS_MOD=d)
            r = subprocess.run([sys.executable, '-B', '-c', 'import kitenv; print(kitenv.W)'], cwd=KIT, env=clean_env(**env), capture_output=True, text=True)
            self.assertNotEqual(r.returncode, 0); self.assertIn('no mod checkout', r.stderr)
            (Path(d) / 'mod').mkdir(); (Path(d) / 'mod' / 'config.cpp').write_text('')
            r = subprocess.run([sys.executable, '-B', '-c', 'import kitenv; print(kitenv.W)'], cwd=KIT, env=clean_env(**env), capture_output=True, text=True)
            self.assertEqual(r.stdout.strip(), str(Path(d).resolve()))

    def test_no_machine_path_is_written_in_any_tool(self):
        for f in KIT.iterdir():
            if f.suffix in ('.py', '.sh') or f.name == 'dskit':
                text = f.read_text(errors='replace')
                self.assertNotRegex(text, PRIVATE, f.name)


class EntryPoint(unittest.TestCase):
    def test_help_needs_no_session_and_names_every_command(self):
        r = subprocess.run([str(KIT / 'dskit'), 'help'], env=clean_env(), capture_output=True, text=True)
        self.assertEqual(r.returncode, 0)
        for word in ('init', 'deploy', 'smoke', 'prepush', 'repeat', 'status'): self.assertIn('dskit ' + word, r.stdout)

    def test_help_lists_no_second_pc_option(self):
        r = subprocess.run([str(KIT / 'dskit'), 'help'], env=clean_env(), capture_output=True, text=True)
        self.assertEqual(r.returncode, 0)
        for word in SECOND_PC: self.assertNotIn(word, r.stdout)
        for word in SECOND_PC: self.assertNotIn(word, (KIT / 'dskit').read_text().lower())   # the entry point has no second-PC branch

    def test_the_evidence_folder_comes_from_the_settings(self):
        import tempfile
        prog = 'import dsconfig as d; print(d.EVIDENCE); print(d.NOTES)'
        with tempfile.TemporaryDirectory() as t:
            for cfg, want in ((dict(state=f'{t}/st'), f'{t}/st/runs'), (dict(state=f'{t}/st', evidence=f'{t}/ev'), f'{t}/ev')):
                Path(t, 'c.json').write_text(json.dumps(cfg))
                env = dict(clean_env(), DSKIT_CONFIG=f'{t}/c.json', DSKIT_SESSION='s1')
                out = subprocess.run([sys.executable, '-B', '-c', prog], cwd=KIT.parent, env=env, capture_output=True, text=True).stdout.split()
                self.assertEqual(out, [want, want + '/s1'], cfg)
                sh = subprocess.run(['bash', '-c', f'. "{KIT}/kitenv.sh" && echo "$EV $SAVE_BEFORE"'], env=dict(env, DS_MOD=str(KIT.parents[2])),
                                    capture_output=True, text=True).stdout.split()
                self.assertEqual(sh, [want + '/s1-live', want + '/s1-save-before.json'], cfg)

    def test_the_live_lock_and_its_holder_come_from_the_settings(self):
        text = (KIT / 'dskit').read_text()
        self.assertIn('exec 9>"$DSKIT_LIVE_LOCK"', text); self.assertIn('live_holder="${DSKIT_LIVE_LOCK%.*}.holder"', text)
        self.assertIn('state="$DSKIT_STATE"', text); self.assertNotIn('COOP_' + 'SESSION_ID', text)

    def test_every_registered_regression_exists(self):
        import re
        table = re.search(r'declare -A SMOKE=\((.*?)\)\n', (KIT / 'dskit').read_text()).group(1)
        files = re.findall(r'="(\S+\.py) \w+"', table)
        self.assertGreaterEqual(len(files), 10)
        for name in files: self.assertTrue((KIT / name).is_file(), name)

    def test_shell_tools_parse(self):
        for f in list(KIT.glob('*.sh')) + [KIT / 'dskit']:
            self.assertEqual(subprocess.run(['bash', '-n', str(f)], capture_output=True).returncode, 0, f.name)


MOD_KINDS = [Path(os.environ['DS_MOD']) / 'mod/spawnkinds.h'] if os.environ.get('DS_MOD') else []
MOD_KINDS.append(Path(__file__).resolve().parents[3] / 'mod/spawnkinds.h')   # the checkout this kit is in
KINDS_SAMPLE = '''constexpr uint32_t CountMax=0x2000,IdRange=0x2000;
    static const Kind k[]={
        {"titan",Family::Boss,Loader::Stream,64,AnyBehaviour,30,true,"","2026-11-24: 6 titans holding","a titan"},
        {"ghost",Family::Boss,Loader::Resident,1,Roam,20,true,"",
            "2026-11-25: a note","a ghost catcher"},
        {"soldier",Family::Human,Loader::Stream,IdRange,Roam,6,false,"","","Cliff's WW1 soldiers"},
        {"walker",Family::Mule,Loader::Stream,12,Hold|Toward,7.5,false,"no unit yet","",""},
    };'''


def layout_faults(s, lay, groups=None):
    """What is wrong with a showcase layout: groups closer than their radii, BT groups outside the area or others under
    it, a stand-in, the porter or a viewpoint inside the scene. The footprints are recomputed from the kinds table."""
    C = lay['centre']; gs = lay['groups']; bad = []
    for g in gs:
        r = s.footprint(g)
        if r != g['radius']: bad.append(f"{g['kind']} radius {g['radius']} is not its footprint {r}")
    for i, a in enumerate(gs):
        for b in gs[i + 1:]:
            need = s.footprint(a) + s.footprint(b)
            if math.dist(a['at'][:2], b['at'][:2]) < need - .01: bad.append(f"{a['kind']} and {b['kind']} {math.dist(a['at'][:2], b['at'][:2]):.1f} m apart, under {need}")
    area = lay['btarea']
    for g in gs:
        d = math.dist(g['at'][:2], area['at'][:2]) if area else None
        if g['zone'] == 'bt' and area and d + s.footprint(g) > area['radius'] + .01: bad.append(f"{g['kind']} reaches out of the BT area")
        if g['zone'] != 'bt' and area and d < area['radius'] + s.footprint(g) - .01: bad.append(f"{g['kind']} is under the BT area's rain")
    reach = max([math.dist(g['at'][:2], C) + s.footprint(g) for g in gs] + ([math.dist(area['at'], C) + area['radius']] if area else []))
    lo, hi = lay['band']
    if lo < reach + s.RING_MARGIN - .1: bad.append(f'the ring starts at {lo}, the scene reaches {reach:.1f}')
    for p in lay['spots'] + [lay['porter']]:
        if not lo - .02 <= math.dist(p[:2], C) <= hi + 2.02: bad.append(f'a Sam at {p} is outside the band {lay["band"]}')
    for v in lay['views']:
        if math.dist(v[:2], C) < hi: bad.append(f'viewpoint {v} is inside the ring')
    return bad


class RealSaveWarnings(unittest.TestCase):
    """The real saves only warn: no smoke, probe or prepush fails on saves_unchanged."""
    def test_every_smoke_that_checks_saves_unchanged_keeps_it_out_of_its_verdict(self):
        import re
        smokes = [p for p in KIT.glob('*.py') if "check('saves_unchanged'" in p.read_text()]
        self.assertGreater(len(smokes), 30)   # 39 after the two-player link's smokes left (2026-12-07)
        for path in smokes:
            text = path.read_text()
            self.assertIn("name == 'saves_unchanged'", text, path.name)   # its own check() leaves it out of ok and warns
            self.assertNotRegex(text, r"ok = ok and bool\(value\)\n", path.name)

    def test_a_smoke_check_function_as_the_mechanical_edit_wrote_it(self):
        text = (KIT / 'input_smoke.py').read_text()
        start = text.index('def check(name, value):'); end = text.index('\nrun = ', start)
        scope = {'report': {}, 'ok': True}
        exec(text[start:end], scope)
        scope['check']('saves_unchanged', False)
        self.assertTrue(scope['ok']); self.assertEqual(scope['report']['saves_unchanged'], False); self.assertTrue(scope['report']['warnings'])
        scope['check']('alive', False)
        self.assertFalse(scope['ok'])   # every other check still fails the smoke

    def test_group_live_check_warns_for_saves_and_still_fails_others(self):
        import group_live
        live = group_live.Live.__new__(group_live.Live)
        live.report, live.ok, live.stage_name, live.stage_checks = {}, True, None, {}
        live.check('saves_unchanged', False)
        self.assertTrue(live.ok); self.assertEqual(live.report['saves_unchanged'], False); self.assertTrue(live.report['warnings'])
        live.check('verify_s0', False)
        self.assertFalse(live.ok)

    def test_prepush_warns_without_a_settle_wait(self):
        text = (KIT / 'dskit').read_text()
        line = next(l for l in text.splitlines() if 'saves_settled: PASS' in l)
        self.assertNotIn('--settle-seconds', line); self.assertNotIn('fail=1', line)
        self.assertIn('export DSKIT_SETTLE=0', text)
        self.assertNotIn('exit 2; }; }', next(l for l in text.splitlines() if l.startswith('baseline()')))   # a baseline that cannot be written warns


class Showcase(unittest.TestCase):
    """probe_showcase.py (30 Sams around every kind the spawn registry places): its plan (--dry), registration, the
    lineup and the kinds table, the layout, the spawn waits and the log readers, game-free."""
    def dry(self, **env):
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / 'mod').mkdir(); (Path(d) / 'mod' / 'config.cpp').write_text('')
            e = clean_env(DSKIT_SESSION='s', DS_MOD=d, **env)
            e = {k: v for k, v in e.items() if not k.startswith('SHOWCASE_')}; e.update({k: v for k, v in env.items() if k.startswith('SHOWCASE_')})
            r = subprocess.run([sys.executable, '-B', str(KIT / 'probe_showcase.py'), 'x', '--dry'], cwd=KIT, env=e, capture_output=True, text=True, timeout=60)
            runs = Path(os.environ['DSKIT_CONFIG']).parent / 'state/runs'
            self.assertEqual(list(runs.glob('*')) if runs.exists() else [], [])   # nothing written
            return r

    def in_order(self, out, order):
        at, pos = [], 0
        for w in order:   # each after the one before
            i = out.find(w, pos); at.append(i)
            if i >= 0: pos = i + len(w)
        self.assertNotIn(-1, at, [w for w, i in zip(order, at) if i < 0])

    def test_the_limit_covers_the_hold(self):
        text = (KIT / 'dskit').read_text()   # the 2700 s default limit once killed a run in the middle of its 3600 s hold
        self.assertIn('limit=$((hold + 5400))', text); self.assertIn('SHOWCASE_HOLD:-3600', text)
        self.assertIn('limit=6600', text)   # census

    def test_registered_for_dskit(self):
        import re
        probes = re.search(r'^PROBES="([^"]*)"', (KIT / 'dskit').read_text(), re.M).group(1).split()
        self.assertIn('showcase', probes)
        for name in probes: self.assertTrue((KIT / f'probe_{name}.py').is_file(), name)

    def test_default_plan_30_sams_around_every_kind_through_the_registry(self):
        import re, probe_showcase as s
        r = self.dry(); self.assertEqual(r.returncode, 0, r.stderr + r.stdout); out = r.stdout
        swarms = [l for l in out.splitlines() if 'coop-swarm.exe' in l and l.lstrip().startswith('$')]
        self.assertEqual(len(swarms), 29)
        self.assertEqual(sorted(int(re.search(r'--first-id (\d+)', l).group(1)) for l in swarms), list(range(5001, 5030)))
        self.assertTrue(all('--count 1 ' in l and '--mode broadcast' in l and '--radius 4 ' in l and '--speed 0 ' in l and '--replay <evidence>/' in l
                            and l.split('   >')[0].endswith('--gear --weapon --cases varied') for l in swarms))
        self.assertRegex(out, r'openstrand-server\.exe .*--relay-enter \d+ --relay-leave \d+')
        spawns = re.findall(r'cmd puppet\.cargo spawn (\w+) (\d+) (\S+) (\S+) (\S+) (hold|roam|toward) spread (\S+)\n', out)
        self.assertEqual([(k, int(n), b) for k, n, *_, b, _ in spawns][1:], [(g['kind'], g['count'], g['behaviour']) for g in s.lineup(s.DEFAULT_LINEUP)])
        self.assertEqual(spawns[0][:2], ('btarea', '1'))   # the BT groups' rain first
        self.in_order(out, ['cargo spawn plane_ww2 1 ', 'coop-swarm.exe', 'cargo spawned', 'cargo scenefog off', 'cargo scenefog off', 'godmode state (after the spawns)'])
        self.assertEqual(out.count('cmd puppet.cargo spawned\n'), 4)   # one poll for every group together (dry), the summary, the hold, the cleanup
        self.assertRegex(out, r'\[timing\] launch \S+ s, ground \S+ s, crowd \S+ s, spawns \S+ s, pictures \S+ s, total \S+ s\n')
        self.assertEqual(out.count('cmd puppet.cargo scenefog off'), 2); self.assertNotIn(' radius ', ' '.join(re.findall(r'cmd puppet\.cargo spawn [^\n]*', out)))   # the mod's hold radius
        self.assertNotIn('cargo scenefog', self.dry(SHOWCASE_FOG='on').stdout); self.assertNotEqual(self.dry(SHOWCASE_FOG='grey').returncode, 0)
        self.assertEqual({k: b for k, _, _, _, _, b, _ in spawns}['titan'], 'hold'); self.assertEqual({k: b for k, _, _, _, _, b, _ in spawns}['whale'], 'hold')
        for k, _, _, _, _, b, _ in spawns: self.assertEqual(b, 'hold' if 'hold' in s.KINDS[k]['behaviours'] and k != 'btarea' else 'roam', k)   # hold wherever the kinds table takes it
        for bad in ('catcherfar', 'arenaload', 'multiboss', 'warriorat', 'higgsat', 'replay 0', 'ghost', 'hands'): self.assertNotIn(f'cargo {bad}', out)
        self.assertNotIn('survey goto', out); self.assertNotIn('goto 1145 295 165', out)   # groundz: no drop survey, no tour
        self.in_order(out, ['cargo groundz ', 'puppet.ride goto ', 'ride place', 'cargo godmode on', 'cargo spawn btarea 1 ', 'cargo spawn titan 1 ', 'cargo spawn titan 1 ', 'cargo spawn titan 1 ',
                            'cargo spawn whale 1 ', 'cargo spawn plane_ww2 1 ', '[timing] ground', 'coop-swarm.exe', '[timing] crowd', 'cargo spawned', 'godmode state (after the spawns)', '[timing] spawns', 'stand-ins shown', 'shot behind', 'click M', 'shot photo2',
                            'shot view60', 'shot view300', 'cargo spawned', '[summary] btarea', '[summary] titan x1 hold', '[summary] plane_ww2',
                            'puppet.ride off', 'showcase-x.stop', 'cargo spawned', 'cargo despawn all', 'cargo spawned', 'ds.py 0 x-showcase stop'])
        self.assertEqual(out.count('[summary] '), len(s.lineup(s.DEFAULT_LINEUP)) + 1)
        added = out.split('config keys added')[1].split('\n')[0]
        self.assertIn('"others_gear": true, "others_carry": 32, "others_weapon": "hand"', added); self.assertIn('"lab_godmode": true', added)
        self.assertIn('"partner_tag": null', added)   # no name tags over the Sams
        self.assertIn('"partner_tag": true', self.dry(SHOWCASE_TAGS='1').stdout.split('config keys added')[1].split('\n')[0])
        self.assertIn('"relay_mode": "broadcast"', out); self.assertIn('"peer": null', out); self.assertIn('--seconds 7200', out)   # the stand-ins outlast the hold
        r = self.dry(SHOWCASE_WEAPON='off'); self.assertEqual(r.returncode, 0, r.stderr)
        self.assertNotIn('--weapon', r.stdout); self.assertNotIn('others_weapon', r.stdout.split('config keys added')[1].split('\n')[0]); self.assertIn('--gear --cases varied', r.stdout)

    def test_switches(self):
        import re
        r = self.dry(SHOWCASE_HOLD='0', SHOWCASE_GODMODE='0', SHOWCASE_PICTURES='0', SHOWCASE_SAMS='2', SHOWCASE_LINEUP='titan:2,soldier:3:5'); self.assertEqual(r.returncode, 0, r.stderr + r.stdout); out = r.stdout
        self.assertNotIn('puppet.ride off', out); self.assertNotIn('cargo godmode', out); self.assertNotIn('lab_godmode', out.split('config keys added')[1].split('\n')[0]); self.assertNotIn(' shot ', out); self.assertNotIn('spawn btarea', out)
        self.assertEqual(sum('coop-swarm.exe' in l and l.lstrip().startswith('$') for l in out.splitlines()), 2)
        self.assertEqual(len(re.findall(r'cargo spawn titan 1 \S+ \S+ \S+ hold spread 30\n', out)), 2)   # two titans, each its own place
        self.assertRegex(out, r'cargo spawn soldier 3 \S+ \S+ \S+ hold spread 5\n')
        self.in_order(out, ['cargo spawn soldier 3', '[summary] titan x1', '[summary] titan x1', '[summary] soldier x3', 'cargo despawn all'])
        r = self.dry(SHOWCASE_BTAREA='off'); self.assertNotIn('btarea', r.stdout.split('--- ground')[1].split('--- pictures')[0])
        r = self.dry(SHOWCASE_PICTURES='0'); self.assertNotIn(' shot ', r.stdout); self.assertIn('[summary] ', r.stdout); self.assertIn('read the mod log for up to 15 s', r.stdout)
        r = self.dry(SHOWCASE_BTAREA='lab'); self.assertIn('cmd puppet.cargo btarea ', r.stdout); self.assertNotIn('spawn btarea', r.stdout)
        r = self.dry(SHOWCASE_LINEUP='gazer:2,hands:1,ghost:1'); self.assertEqual(r.returncode, 0, r.stderr)   # opt-in: hands after the gazers
        self.in_order(r.stdout, ['spawn btarea 1', 'spawn gazer 2', 'spawn ghost 1', 'spawn hands 1'])
        for bad in (dict(SHOWCASE_LINEUP='dragon:1'), dict(SHOWCASE_LINEUP='btarea:1'), dict(SHOWCASE_LINEUP='cliff:1:hold'), dict(SHOWCASE_SAMS='33'),
                    dict(SHOWCASE_CENTRE='1 2 3'), dict(SHOWCASE_BTAREA='x'), dict(SHOWCASE_RING='40'), dict(SHOWCASE_FOOTPRINT='dragon:3'), dict(SHOWCASE_WEAPON='back'), dict(SHOWCASE_SURVEY='some'), dict(SHOWCASE_VIEWS='north')):
            self.assertNotEqual(self.dry(**bad).returncode, 0, bad)

    def test_lineup(self):
        import probe_showcase as s
        gs = s.lineup(s.DEFAULT_LINEUP)
        self.assertEqual([g['kind'] for g in gs][:6], ['titan', 'titan', 'titan', 'whale', 'octopus', 'quad'])   # big bodies one by one
        by = {g['kind']: g for g in gs}
        self.assertEqual((by['titan']['count'], by['titan']['behaviour']), (1, 'hold'))
        self.assertEqual((by['whale']['behaviour'], by['soldier']['count']), ('hold', 3))
        self.assertEqual((by['soldier']['spread'], by['gazer']['spread'], by['octopus']['behaviour']), (6.0, 6.0, 'hold'))
        self.assertEqual((by['octopus']['prefer'], by['quad']['prefer']), ('hold', 'hold'))   # hold? where the mod takes it, else roam
        roams = {k: dict(v) for k, v in s.KINDS.items()}; roams['octopus']['behaviours'] = ('roam',)
        self.assertEqual(s.lineup('octopus:1:hold?', roams)[0]['behaviour'], 'roam'); self.assertEqual(s.lineup('octopus:1:hold?')[0]['behaviour'], 'hold')
        self.assertEqual([(g['kind'], g['count']) for g in s.lineup('plane_ww1:2,mule:4')], [('plane_ww1', 1), ('plane_ww1', 1), ('mule', 4)])
        # the layout's spacing: BODY, SHOWCASE_FOOTPRINT over it, and each group's footprint
        f = s.footprints('whale:30, plane_*:12'); self.assertEqual((f['whale'], f['plane_ww1'], f['plane_vn'], f['titan']), (30.0, 12.0, 12.0, 22.0))
        for bad in ('dragon:3', 'whale:x', 'whale:0', 'whale'):
            with self.assertRaises(ValueError): s.footprints(bad)
        fp = lambda text: [s.footprint(g, body=s.BODY) for g in s.lineup(text, body=s.BODY)]
        self.assertEqual(fp('whale,titan,octopus,quad,plane_ww2,tank,launcher,higgs,cliff'), [35, 22, 25, 18, 15, 10, 8, 6, 6])
        self.assertEqual(fp('soldier:3,mule:4,demens:3,gazer:8,jellyfish:5,soldier:3:12,titan:3:hold:30'), [8, 8, 8, 10, 10, 14, 52])
        self.assertTrue(set(s.OPT_IN).isdisjoint(by) and 'btarea' not in by)
        self.assertEqual(s.lineup('whale, titan:2:toward:12, soldier:4:roam:9'),
                         [dict(kind='whale', count=1, behaviour='hold', spread=80.0, prefer='hold'), dict(kind='titan', count=2, behaviour='toward', spread=12.0),
                          dict(kind='soldier', count=4, behaviour='roam', spread=9.0)])
        self.assertEqual([g['kind'] for g in s.lineup('hands,gazer:3,jellyfish')], ['gazer', 'jellyfish', 'hands'])
        self.assertEqual(s.lineup('mule:2', group_spread=6.5)[0]['spread'], 6.5)
        for bad, said in (('dragon:1', 'unknown kind'), ('btarea:1', 'placed by the probe'), ('cliff:1:hold', 'cannot hold'), ('soldier:0', '1..'),
                          ('ghost:2', '1..1'), ('gun_demens:49', '1..48'), ('soldier:x', 'KIND:N'), ('soldier:3:fly', 'neither'), ('soldier:3:600', '0..500'), (' , ', 'no group')):
            with self.assertRaises(ValueError) as e: s.lineup(bad)
            self.assertIn(said, str(e.exception), bad)
        refused = {k: dict(v) for k, v in s.KINDS.items()}; refused['quad']['refused'] = 'not verified'
        with self.assertRaises(ValueError) as e: s.lineup('quad:1', refused)
        self.assertIn('refused in this build: not verified', str(e.exception))

    def test_kinds_follow_the_mods_table(self):
        import probe_showcase as s
        k = s.parse_kinds(KINDS_SAMPLE)
        self.assertEqual(sorted(k), ['ghost', 'soldier', 'titan', 'walker'])
        self.assertEqual(k['titan'], dict(family='boss', limit=64, behaviours=('hold', 'roam', 'toward'), spread=30.0, boss=True, refused=''))
        self.assertEqual((k['ghost']['limit'], k['ghost']['behaviours']), (1, ('roam',)))   # its row goes on over two lines
        self.assertEqual((k['soldier']['limit'], k['soldier']['family']), (0x2000, 'human'))   # IdRange
        self.assertEqual((k['walker']['behaviours'], k['walker']['spread'], k['walker']['refused']), (('hold', 'toward'), 7.5, 'no unit yet'))
        self.assertEqual(s.parse_kinds(''), {}); self.assertIsNone(s.mod_kinds('/nonexistent'))
        mod = next((m for m in MOD_KINDS if m.is_file()), None)
        if not mod: self.skipTest('no mod checkout with spawnkinds.h here')
        rows = s.parse_kinds(mod.read_text()); self.assertGreaterEqual(len(rows), 25)   # the table was read
        for kind in {g['kind'] for g in s.lineup(s.DEFAULT_LINEUP)} | set(s.OPT_IN) | set(s.PROBE_OWN):   # every kind the probe sends exists and runs there
            self.assertIn(kind, rows); self.assertEqual(rows[kind]['refused'], '', kind)
        self.assertEqual([(g['kind'], g['count']) for g in s.lineup(s.DEFAULT_LINEUP, rows)], [(g['kind'], g['count']) for g in s.lineup(s.DEFAULT_LINEUP)])
        for kind, row in rows.items():   # the probe's own copy is the mod's table
            self.assertIn(kind, s.KINDS)
            self.assertEqual({f: s.KINDS[kind][f] for f in ('family', 'limit', 'behaviours', 'spread', 'boss')},
                             {f: row[f] for f in ('family', 'limit', 'behaviours', 'spread', 'boss')}, kind)

    def test_layout_keeps_every_group_apart_and_the_ring_outside(self):
        import probe_showcase as s
        C = (1215.0, 295.0)
        lineups = (s.DEFAULT_LINEUP, 'titan:6:hold,whale', 'soldier:3,gazer:4,tank', 'gazer:8,jellyfish:5,hands,ghost,octopus,quad,cliff,mule:8')
        for text in lineups:
            for seed in (1, 2, 7):
                gs = s.lineup(text); lay, _ = s.plan(gs, 29, C, seed)
                self.assertEqual(layout_faults(s, lay), [], (text, seed))
                self.assertEqual([g['kind'] for g in lay['groups']], [g['kind'] for g in gs])   # the spawn order kept
                for g in lay['groups']:   # the zones
                    a = math.degrees(math.atan2(g['at'][1] - C[1], g['at'][0] - C[0])) % 360
                    if g['zone'] == 'machine': self.assertLessEqual(abs((a - s.SECTORS['machine'] + 180) % 360 - 180), s.SECTOR_HALF + .5, (text, seed, g))
                if lay['btarea']:
                    b = lay['btarea']; a = math.degrees(math.atan2(b['at'][1] - C[1], b['at'][0] - C[0])) % 360
                    self.assertLessEqual(abs((a - 90 + 180) % 360 - 180), s.SECTOR_HALF + .5); self.assertTrue(10 <= b['radius'] <= 500)
                else: self.assertFalse(any(g['zone'] == 'bt' for g in lay['groups']))
                self.assertEqual(len(lay['spots']), 29); porter = lay['porter']; self.assertLess(porter[0], C[0]); self.assertAlmostEqual(porter[1], C[1], 1)
                self.assertGreaterEqual(min(math.dist(a, b) for i, a in enumerate(lay['spots']) for b in lay['spots'][i + 1:]), s.SAM_APART)
                quads = [sum(1 for x, y in lay['spots'] if q * 90 <= math.degrees(math.atan2(y - C[1], x - C[0])) % 360 < (q + 1) * 90) for q in range(4)]
                self.assertTrue(min(quads) >= 4, quads)   # roughly even all around C
                self.assertGreaterEqual(lay['relay']['enter'], max(math.dist(porter, p) for p in lay['spots']) + 30)   # the far side is drawn
        a, b = s.plan(s.lineup(s.DEFAULT_LINEUP), 29, C, 7)[0], s.plan(s.lineup(s.DEFAULT_LINEUP), 29, C, 7)[0]
        self.assertEqual(a, b)   # the seed decides
        c = s.plan(s.lineup(s.DEFAULT_LINEUP), 29, C, 8)[0]; self.assertNotEqual(a['groups'], c['groups']); self.assertNotEqual(a['spots'], c['spots'])
        default = s.plan(s.lineup(s.DEFAULT_LINEUP), 29, C, 1)[0]; self.assertLess(default['scene'], 100)   # packed, not strung out
        self.assertLess(default['band'][0], 110)
        self.assertEqual(s.plan(s.lineup(s.DEFAULT_LINEUP), 29, C, 1, ring_at=130.0)[0]['band'], [130.0, 145.0])   # SHOWCASE_RING
        with self.assertRaises(ValueError): s.plan(s.lineup(s.DEFAULT_LINEUP), 29, C, 1, ring_at=default['scene'])
        for seed in (1, 2, 7):   # the whale beyond C from the porter, the BT area on +y
            lay = s.plan(s.lineup(s.DEFAULT_LINEUP), 29, C, seed)[0]
            w = next(g for g in lay['groups'] if g['kind'] == 'whale'); a = math.degrees(math.atan2(w['at'][1] - C[1], w['at'][0] - C[0])) % 360
            self.assertLessEqual(abs((a + 180) % 360 - 180), s.SECTOR_HALF + .5, (seed, a)); self.assertGreater(w['at'][0], C[0])
        # the mutants: footprints ignored by the packing, the ring inside the scene, the BT cluster's spacing: the check fails
        from unittest import mock
        with mock.patch.object(s, 'footprint', lambda *a, **k: 1.0):
            broken = s.plan(s.lineup(s.DEFAULT_LINEUP), 29, C, 1)[0]
        self.assertTrue(any('apart, under' in f for f in layout_faults(s, broken)))
        with mock.patch.object(s, 'RING_MARGIN', -60.0): broken = s.plan(s.lineup(s.DEFAULT_LINEUP), 29, C, 1)[0]
        self.assertTrue(any('the ring starts' in f for f in layout_faults(s, broken)))
        with mock.patch.object(s, 'bt_cluster', lambda radii: ([(0.0, 0.0)] * len(radii), max(radii))):
            broken = s.plan(s.lineup(s.DEFAULT_LINEUP), 29, C, 1)[0]
        self.assertTrue(any('gazer and jellyfish' in f for f in layout_faults(s, broken)))

    def test_a_stand_in_walks_to_his_spot_and_faces_c(self):
        import json, probe_showcase as s
        C = (1215.0, 295.0)
        lay, _ = s.plan(s.lineup('titan:2'), 29, C, 3)
        for spot in [tuple(p) for p in lay['spots']] + [(C[0], C[1] + 70), (C[0] + 70, C[1]), (C[0], C[1] - 70), (C[0] - 70, C[1] + 1e-3)]:
            (ox, oy), r, metres = s.walk(spot, C)
            # walk.cpp CircleWalker: start at angle 0, walk `metres` (angle += v/r dt); core (x, y up, z) =
            # O + r (sin a, 0, cos a), walking direction (cos a, 0, -sin a); core z is game y.
            a = metres / r; end = (ox + r * math.sin(a), oy + r * math.cos(a)); faces = (math.cos(a), -math.sin(a))
            self.assertLess(math.dist(end, spot), 1e-6, spot)
            want = ((C[0] - spot[0]) / math.dist(spot, C), (C[1] - spot[1]) / math.dist(spot, C))
            self.assertGreater(faces[0] * want[0] + faces[1] * want[1], math.cos(math.radians(.5)), spot)
            self.assertLessEqual(metres, 2 * math.pi * r)
        line = s.ring_swarm_line('sw.exe', (1150.5, 300.25), 151.5, C, 7, 5001, '127.0.0.1:1', 'k', 'r.replay', 'stop', ['--weapon'])
        (ox, oy), r, _ = s.walk((1150.5, 300.25), C); i = line.index('--centre')
        self.assertEqual([float(v) for v in line[i + 1:i + 4]], [round(ox, 3), 151.5, round(oy, 3)])   # core axes: x, height, game y
        self.assertEqual((line[line.index('--replay') + 1], line[-1], line[line.index('--count') + 1]), ('r.replay', '--weapon', '1'))
        rows = [json.loads(l) for l in s.replay_text(10.0).splitlines()]
        t = [r_['t_us'] / 1e6 for r_ in rows]; x = [r_['local']['x'] for r_ in rows]
        self.assertTrue(all(r_['local']['available'] for r_ in rows)); self.assertEqual(t, sorted(set(t)))
        self.assertAlmostEqual((x[1] - x[0]) / (t[1] - t[0]), s.WALK_V, 3); self.assertEqual(x[1:], [10.0] * 3); self.assertGreater(t[-1], s.SWARM_SECONDS)

    def survey_world(self, rise_from=320.0):
        """A fake copy for the ground survey: ground 148 m, rising 0.4 m per metre north of y=rise_from; a goto asked
        2+ m below the ground is lifted by the game and put back by the mod (inside the ground), as live show2 had it."""
        import types, probe_showcase as s
        ground = lambda x, y: 148.0 + max(0.0, y - rise_from) * .4
        p = types.SimpleNamespace(dry=False, log_text='', at=None, inside=[], report={}, state={}, step='ground')
        def goto(what, x, y, z):
            h = ground(x, y)
            if z < h - 2: p.log_text += f'RIDE goto done\nRIDE goto: lifted {h - z:.1f} m above the asked height; put at the asked height\n'; p.at = (x, y, z); p.inside.append((x, y))
            else: p.log_text += 'RIDE goto done\n'; p.at = (x, y, h)   # falls onto the ground
            return True
        p.goto = goto; p.settled = lambda: (p.at, True); p.mark = lambda: len(p.log_text); p.text = lambda o=0: p.log_text[o:]
        return p, ground, s

    def test_groundz_gives_every_height_and_the_porter_one_goto(self):
        import re
        from unittest import mock
        p, ground, s = self.survey_world(rise_from=400.0)
        lay, rng = s.plan(s.lineup(s.DEFAULT_LINEUP), 29, (1215.0, 295.0), 1)
        p.lay, p.rng, p.selected = lay, rng, []; p.porter = lambda: p.at; p.place = lambda *a: None; p.sleep = lambda *a: None; p.fps = lambda *a: None
        p.flush = lambda: None; p.baseline, p.run_tag = 'ep3-28h', 'x'; rides, asked = [], []
        def ride(verb, *at, wait=8): rides.append((verb, at)); p.goto('', *map(float, at))
        def cargo(what, verb, expect, **k):   # the mod's groundz: GROUNDZ x y z source for each point of the batch
            pts = [tuple(map(float, q.split())) for q in ' '.join(map(str, verb[1:])).split(';')]; asked.extend(pts)
            text = ''.join(f'GROUNDZ {x:.2f} {y:.2f} {ground(x, y):.2f} terrain\n' for x, y in pts); return dict(verdict='ok', lines=text.splitlines()), text
        p.ride, p.cargo = ride, cargo
        with tempfile.TemporaryDirectory() as d, mock.patch.dict(s.S, survey='cache', ground_cache=str(Path(d) / 'ground.json')):
            s.ground(p); first = len(asked)
            self.assertEqual(rides, [('goto', (f"{lay['porter'][0]:.2f}", f"{lay['porter'][1]:.2f}", f"{ground(*lay['porter']) + 1:.2f}"))])   # one goto, no tour
            self.assertEqual(p.log_text.count('RIDE goto done'), 1)
            self.assertEqual(p.report['ground_method'], 'groundz'); self.assertGreater(len(lay['spots']), 15)
            for (x, y), h in zip(lay['spots'], p.state['heights']): self.assertAlmostEqual(h, ground(x, y), 1); self.assertLessEqual(abs(h - p.state['ground_c']), s.RISE_M)
            for g in lay['groups']: self.assertAlmostEqual(g['at'][2], ground(*g['at'][:2]), 1)
            self.assertEqual(len(lay['spots']) + len(p.report.get('ground_dropped', {}).get('stand_ins', [])), 29)
            # the same scene again: every point is cached, nothing asked
            lay2, rng2 = s.plan(s.lineup(s.DEFAULT_LINEUP), 29, (1215.0, 295.0), 1); p.lay, p.rng, p.report, p.state = lay2, rng2, {}, {}; rides.clear()
            s.ground(p); self.assertEqual(len(asked), first); self.assertEqual(len(rides), 1)
        # a mod without groundz: the drop survey
        p2, _, _ = self.survey_world(); p2.lay, p2.rng, p2.selected, p2.baseline, p2.flush = s.plan(s.lineup('titan:2'), 3, (1215.0, 295.0), 1)[0], rng, [], 'ep3-28h', lambda: None
        p2.cargo = lambda what, verb, expect, **k: (dict(verdict='no line', lines=[]), ''); called = []
        with mock.patch.object(s, 'ground_survey', lambda q: called.append(q)): s.ground(p2)
        self.assertEqual(called, [p2])

    def test_survey_drops_onto_the_ground_and_never_keeps_him_inside_it(self):
        p, ground, s = self.survey_world()
        h, row = s.survey(p, (1200.0, 300.0), 148.0 + s.SURVEY_LIFT); self.assertEqual(h, 148.0); self.assertNotIn('lifted', row)
        h, row = s.survey(p, (1200.0, 380.0), 150.0)   # asked too low on the rise (the show2 case): sent back up at once
        self.assertEqual(row['lifted'], 22.0); self.assertGreaterEqual(h, ground(1200, 380) - .01); self.assertGreaterEqual(p.at[2], ground(1200, 380) - .01)
        self.assertFalse(s.judge(row, 148.0)); row2 = dict(got=[1, 2, 151.0], settled=True, slid=.2); self.assertTrue(s.judge(row2, 148.0))
        self.assertFalse(s.judge(dict(got=[1, 2, 148.0 + s.RISE_M + 1], settled=True, slid=.2), 148.0)); self.assertFalse(s.judge(dict(got=[1, 2, 148.0], settled=True, slid=2.0), 148.0))

    def test_ground_keeps_the_ring_off_the_rise_and_puts_each_group_on_its_ground(self):
        import random
        from unittest import mock
        p, ground, s = self.survey_world(rise_from=400.0)
        lay, rng = s.plan(s.lineup(s.DEFAULT_LINEUP), 29, (1215.0, 295.0), 1)
        p.lay, p.rng = lay, rng; p.ride = lambda *a, **k: p.goto('', 1145.0, 295.0, 165.0); p.porter = lambda: p.at
        p.place = lambda *a: None; p.sleep = lambda *a: None; p.fps = lambda *a: None; p.flush = lambda: None
        p.baseline, p.run_tag = 'ep3-28h', 'x'
        with tempfile.TemporaryDirectory() as d, mock.patch.dict(s.S, survey='full', ground_cache=str(Path(d) / 'ground.json')):   # never the real cache
            s.ground_survey(p)   # the fallback when the mod does not answer groundz
            cache = s.load_cache(Path(d) / 'ground.json')
        lifts = [r for row in p.report['ground'] for r in row['tries'] if 'lifted' in r]   # the rise outgrows the 25 m drop at its top
        for r in lifts: self.assertGreaterEqual(r['got'][2], ground(*r['asked']) - .01)   # each sent straight back onto the ground
        kept = lay['spots']; self.assertEqual(len(kept), len(p.state['heights'])); self.assertGreater(len(kept), 15)
        for (x, y), h in zip(kept, p.state['heights']):
            self.assertAlmostEqual(h, ground(x, y), 2); self.assertLessEqual(abs(h - p.state['ground_c']), s.RISE_M)   # standing on it, no floating Sams
        self.assertEqual(len(kept) + len(p.report.get('ground_dropped', {}).get('stand_ins', [])), 29)
        for g in lay['groups']: self.assertGreaterEqual(g['at'][2], ground(*g['at'][:2]) - .01, g['kind'])   # each group on its own ground
        self.assertAlmostEqual(lay['btarea']['at'][2], ground(*lay['btarea']['at'][:2]), 2)
        self.assertTrue(all(len(v) == 4 for v in lay['views']))
        self.assertGreater(len(cache['worlds']['ep3-28h|0']), 15)   # every height he stood on, cached
        gotos = p.log_text.count('RIDE goto done'); self.assertLessEqual(gotos, 2 + 29 * s.SURVEY_TRIES * 2 + 2 * (len(lay['groups']) + 1 + len(lay['views'])) + 1)
        # once cached, the same scene needs no survey goto at all
        p.log_text = ''; lay2, rng2 = s.plan(s.lineup(s.DEFAULT_LINEUP), 29, (1215.0, 295.0), 1); p.lay, p.rng, p.report, p.state = lay2, rng2, {}, {}
        with tempfile.TemporaryDirectory() as d, mock.patch.dict(s.S, survey='cache', ground_cache=str(Path(d) / 'ground.json')):
            s.save_cache(Path(d) / 'ground.json', cache); s.ground_survey(p)
        self.assertLessEqual(p.log_text.count('RIDE goto done'), 1 + 1 + 3 * 29)   # the start, the porter's point (and any spot not stood on before)

    def test_a_group_is_waited_for_until_alive_refused_or_its_wait_runs_out(self):
        import types, probe_showcase as s
        from unittest import mock
        def fake(answers):
            p = types.SimpleNamespace(dry=False, kinds=s.KINDS, sent=[], flush=lambda: None); seq = iter(answers)
            def cargo(what, verb, expect, **k):
                p.sent.append(' '.join(map(str, verb))); text = next(seq); return dict(verdict='ok' if text else 'no line', lines=text.splitlines()), text
            p.cargo = cargo; p.spawned = lambda what, key=None: s.spawned_groups(cargo(what, ['spawned'], '')[1]); return p
        row = lambda st, extra='': f'SPAWNREG 4 soldier x3 {st}{extra} at 1.0 2.0 3.0 (roam, spread 8) owner lab\nSPAWNREG weapon slots 200 free of 288\n'
        g = dict(kind='soldier', count=3, behaviour='roam', spread=8.0, at=[1.0, 2.0, 3.0])
        p = fake(['SPAWNREG queued group 4: 3 soldier (roam, owner lab); `spawned` reads its progress\n', row('queued'), row('placing'), row('alive', ' 3/3 alive')])
        with mock.patch.object(s.time, 'sleep'): got = s.place_group(p, dict(g))
        self.assertEqual((got['key'], got['state'], got['alive'], got['members']), (4, 'alive', 3, 3))
        self.assertEqual(p.sent, ['spawn soldier 3 1.00 2.00 3.00 roam spread 8', 'spawned', 'spawned', 'spawned'])
        self.assertEqual(s.summary_line(got), 'soldier x3 roam spread 8 at 1,2: alive 3/3')
        p = fake(['SPAWNREG spawn octopus refused: octopus cannot hold: an octopus catcher\n'])
        got = s.place_group(p, dict(g, kind='octopus')); self.assertEqual((got['state'], got['why']), ('refused', 'octopus cannot hold: an octopus catcher'))
        self.assertEqual(p.sent, ['spawn octopus 3 1.00 2.00 3.00 roam spread 8'])   # nothing waited for
        p = fake([''])
        self.assertEqual(s.place_group(p, dict(g))['why'], 'no answer to the spawn line (no line)')
        p = fake(['SPAWNREG spawn octopus refused: octopus cannot hold: an octopus catcher\n', 'SPAWNREG queued group 5: 1 octopus\n',
                  'SPAWNREG 5 octopus x1 alive 1/1 alive at 1.0 2.0 3.0 (roam, spread 40) owner lab\n'])   # hold? refused by the mod: roam
        with mock.patch.object(s.time, 'sleep'): got = s.place_group(p, dict(kind='octopus', count=1, behaviour='hold', prefer='hold', spread=40.0, at=[1.0, 2.0, 3.0]))
        self.assertEqual((got['state'], got['behaviour'], p.sent[1]), ('alive', 'roam', 'spawn octopus 1 1.00 2.00 3.00 roam spread 40'))
        self.assertIn('cannot hold', got['fell_back'])
        p = fake(['SPAWNREG spawn octopus refused: octopus cannot hold: x\n'])   # without hold? a refusal stays one
        self.assertEqual(s.place_group(p, dict(kind='octopus', count=1, behaviour='hold', spread=40.0, at=[1.0, 2.0, 3.0]))['state'], 'refused')
        p2 = fake(['SPAWNREG queued group 4: 3 soldier\n', 'SPAWNREG 4 soldier x3 refused at 1.0 2.0 3.0 (roam, spread 8) owner lab: no soldier unit in its area file\n'])
        with mock.patch.object(s.time, 'sleep'): got = s.place_group(p2, dict(g))
        self.assertEqual((got['state'], got['why']), ('refused', 'no soldier unit in its area file'))
        p = fake(['SPAWNREG queued group 4: 3 soldier\n'] + [row('placing')] * 50)
        with mock.patch.object(s.time, 'sleep'): got = s.place_group(p, dict(g), wait=0)
        self.assertTrue(got['timed_out']); self.assertEqual(got['state'], 'placing'); self.assertIn('its wait ran out', s.summary_line(got))

    def test_photo_mode_closed_and_a_refused_goto_tried_again(self):
        import types, probe_showcase as s
        from unittest import mock
        photo = 'UI state: paused flags=SystemPause page=16:ui_photo_mode_menu_view world=1'; play = 'UI state: gameplay flags=none page=unknown world=1'
        for states, pads in (([play], []), ([photo, play], ['F8']), ([photo, photo, play], ['F8', 'ESC']), ([photo] * 3, ['F8', 'ESC'])):
            seq = iter(states); p = types.SimpleNamespace(report={}, flush=lambda: None, ui_state=lambda: next(seq), pads=[])
            p.pad = lambda what, *lines, **k: p.pads.append(lines[0].split()[1])
            self.assertEqual(s.close_photo(p), states[-1] == play); self.assertEqual(p.pads, pads)   # F8 off answered ok, Photo Mode stayed
        answers = []
        def command(self, what, file, verb, expect, **k): answers.append(what); return dict(verdict=next(seq)), ''
        with mock.patch.object(s.Showcase, 'command', command), mock.patch.object(s.Showcase, 'sleep', lambda self, secs: None):
            p = s.Showcase('showcase', '', [], 'x', {}); p.dry = False
            seq = iter(['unexpected', 'unexpected']); self.assertFalse(p.goto('viewpoint 60 degrees', 1, 2, 3)); self.assertEqual(len(answers), 2)
            seq = iter(['unexpected', 'ok']); self.assertTrue(p.goto('viewpoint 60 degrees', 1, 2, 3)); self.assertEqual(len(answers), 4)
            seq = iter(['ok']); self.assertTrue(p.goto('x', 1, 2, 3)); self.assertEqual(len(answers), 5)

    def test_every_group_sent_at_once_and_waited_for_together(self):
        import types, probe_showcase as s
        from unittest import mock
        p = types.SimpleNamespace(dry=False, kinds=s.KINDS, sent=[], flush=lambda: None)
        answers = iter(['SPAWNREG queued group 1: 3 soldier\n', 'SPAWNREG spawn cliff refused: cliff cannot hold: Cliff\n', 'SPAWNREG queued group 2: 1 cliff\n',
                        'SPAWNREG queued group 3: 1 titan\n'])
        def cargo(what, verb, expect, **k): p.sent.append(' '.join(map(str, verb))); text = next(answers); return dict(verdict='ok', lines=text.splitlines()), text
        rows = iter(['SPAWNREG 1 soldier x3 placing at 1 2 3 (roam, spread 6) owner lab\nSPAWNREG 2 cliff x1 queued at 1 2 3 (roam, spread 6) owner lab\n'
                     'SPAWNREG 3 titan x1 alive 1/1 alive at 1 2 3 (hold, spread 30) owner lab\n',
                     'SPAWNREG 1 soldier x3 alive 3/3 alive at 1 2 3 (roam, spread 6) owner lab\nSPAWNREG 2 cliff x1 refused at 1 2 3 (roam, spread 6) owner lab: no locator\n'])
        polls = []
        p.cargo = cargo; p.spawned = lambda what, key=None: polls.append(what) or s.spawned_groups(next(rows))
        gs = [dict(kind='soldier', count=3, behaviour='roam', spread=6.0, at=[1.0, 2.0, 3.0]), dict(kind='cliff', count=1, behaviour='hold', prefer='hold', spread=6.0, at=[1.0, 2.0, 3.0]),
              dict(kind='titan', count=1, behaviour='hold', spread=30.0, at=[1.0, 2.0, 3.0])]
        with mock.patch.object(s.time, 'sleep'):
            for g in gs: s.send_group(p, g)
            self.assertEqual([x.split()[1] for x in p.sent], ['soldier', 'cliff', 'cliff', 'titan']); self.assertIn('roam', p.sent[2])   # a refused hold: roam at once
            seen = []; s.wait_groups(p, gs, on_row=lambda: seen.append([g['state'] for g in gs]))
        self.assertEqual(len(polls), 2)   # one `spawned` a poll for all three
        self.assertEqual(seen, [['placing', 'queued', 'alive'], ['alive', 'refused', 'alive']])
        self.assertEqual([(g['state'], g.get('alive')) for g in gs], [('alive', 3), ('refused', 0), ('alive', 1)])
        t = dict(launch=100.0, ground=60.0, crowd=12.0, spawns=90.5, pictures=0.5)
        q = types.SimpleNamespace(report=dict(timing=dict(t)), flush=lambda: None)
        self.assertEqual(s.timing_line(q), '[timing] launch 100 s, ground 60 s, crowd 12 s, spawns 90.5 s, pictures 0.5 s, total 263 s')
        r = types.SimpleNamespace(report={}, flush=lambda: None, launched_at=0)
        s.timed('crowd', lambda p_: None)(r); self.assertIn('crowd', r.report['timing'])

    def test_death_watch(self):
        import probe_showcase as s
        for line in ('VITALS known=1 dead=1 caught=0 crouch=0', 'UI state: busy flags=PlayerDied page=none', 'UI state: x flags=Loading|KnotSpace',
                     'UI state: gameover flags=GameOver'):
            self.assertEqual(s.death_sign('RIDE goto done\n' + line + '\nlater\n'), line)
        self.assertEqual(s.death_sign('GODMODE blood 0: a death the flags did not stop (porter 0x1)\n'), 'GODMODE blood 0: a death the flags did not stop (porter 0x1)')
        for fine in ('VITALS known=1 dead=0 caught=0 crouch=0', 'UI state: gameplay flags=none', 'RIDE goto done', 'RIDE place refused', 'RIDE goto refused',
                     'RIDE goto refused: in event', 'RIDE goto refused: no teleport, porter unreadable',
                     'VITALS known=1 dead=0 caught=1 crouch=0', "GODMODE a catch ended: the porter's caught state asked to exit"):   # a catch godmode ends goes on
            self.assertIsNone(s.death_sign(fine + '\n'), fine)
        import probekit
        from unittest import mock
        with mock.patch.object(probekit.Probe, 'record', lambda self, *a, **k: {'verdict': 'ok'}):
            p = s.Showcase('showcase', '', [], 'x', {}); p.dry = False; p.report = {}; p.step = 'ground'; p.flush = lambda: None
            p.log = lambda: 'RIDE goto done\nUI state: busy flags=PlayerDied page=none\n'
            self.assertEqual(p.record('before the watch', None, [], 'ok'), {'verdict': 'ok'})   # not armed yet
            p.watch_from = 0
            with self.assertRaises(probekit.Stop): p.record('ground survey goto 1234.0,362.0', None, [], 'ok')
            self.assertEqual((p.report['porter_died']['step'], p.report['porter_died']['after']), ('ground', 'ground survey goto 1234.0,362.0'))
            p.holding = True; self.assertEqual(p.record('during the hold', None, [], 'ok'), {'verdict': 'ok'})   # the owner plays
            p.holding = False; p.watch_from = len(p.log()); self.assertEqual(p.record('after', None, [], 'ok'), {'verdict': 'ok'})
        self.assertEqual(s.lifted_by('RIDE goto: lifted 8.8 m above the asked height; put at the asked height\n'), 8.8); self.assertIsNone(s.lifted_by('RIDE goto done\n'))

    def test_gear_and_mod_readers(self):
        import probe_showcase as s
        cpp = 'for(auto& kv:values) if(!std::set<std::string>{"slot","others","others_gear","partner_gear"}.count(kv.first)) throw'
        self.assertEqual(s.mod_keys(cpp), {'slot', 'others', 'others_gear', 'partner_gear'}); self.assertIsNone(s.mod_keys('')); self.assertIsNone(s.mod_keys(None))
        self.assertEqual(s.gear_config(s.mod_keys(cpp)), ({'others_gear': True}, ['others_carry', 'others_weapon']))
        self.assertEqual(s.gear_config(None), ({'others_gear': True, 'others_carry': 32, 'others_weapon': 'hand'}, []))
        self.assertEqual(s.gear_config(None, 'off', lab_carry=False), ({'others_gear': True, 'others_carry': 8}, []))
        self.assertEqual((s.swarm_gear(), s.swarm_gear('off')), (['--gear', '--weapon', '--cases', 'varied'], ['--gear', '--cases', 'varied']))
        log = ('GEAR player 3 plan: 4 pieces\nOTHERS near 1\nGEAR player 3 plan: 5 pieces, weapon HLP_R_Hand\nSTACK player 3 2 cases on that player\'s body\n'
               'STACK slow make 12 ms\nGEAR a player shows a weapon, and this porter has none to copy it from\nGEAR weapon at holster\n')
        g = s.gear_log(log)
        self.assertEqual((g['plans'], g['stacks'], g['slow'], g['weapon'], g['porter_unarmed']),
                         (['GEAR player 3 plan: 5 pieces, weapon HLP_R_Hand'], ["STACK player 3 2 cases on that player's body"], ['STACK slow make 12 ms'], ['GEAR weapon at holster'], True))
        self.assertEqual(s.dressed('SWARM 1 players\nSWARM dressed id=5003 pieces=2 weapon=1 cases=4\n'), (5003, 2, 1, 4)); self.assertIsNone(s.dressed(''))
        self.assertTrue(s.gear_refused('coop-swarm: unknown option --weapon\nusage: coop-swarm --relay ...'))
        self.assertFalse(s.gear_refused('SWARM 1 players (ids 5001..5001) -> relay 127.0.0.1:47966, broadcast, circle of 4.0 m'))
        self.assertEqual(s.heading((0, 0), (10, 0)), 0.0); self.assertEqual(s.heading((0, 0), (0, 10)), 90.0); self.assertEqual(s.heading((0, 0), (-1, -1)), 225.0)

    def test_a_none_config_key_is_taken_out(self):
        from probekit import configured
        c = {'peer': 2, 'role': 'host', 'session': 5, 'share_orders': True}
        self.assertEqual(configured(c, {'peer': None, 'share_orders': None, 'relay': 'x', 'gone': None}), {'role': 'host', 'session': 5, 'relay': 'x'})
        self.assertEqual(c['peer'], 2)   # the original is not changed

    def test_log_readers(self):
        import probe_showcase as s
        census = ('SPAWNREG soldier: load ready pool 8, 3 wanted\n'
                  'SPAWNREG 1 titan x3 alive 3/3 alive at 1182.8 191.7 150.0 (hold, spread 30) owner lab\n'
                  'SPAWNREG 2 octopus x1 refused at 1285.7 214.4 150.0 (roam, spread 40) owner lab: octopus: the arena did not load\n'
                  'SPAWNREG 3 gazer x8 placing at 1133.1 368.5 150.0 (roam, spread 10) owner lab\n'
                  'SPAWNREG 1 titan x3 gone at 1182.8 191.7 150.0 (hold, spread 30) owner lab: all gone (beaten, or their fight ended)\n'
                  'SPAWNREG weapon slots 200 free of 288 (each armed body takes 2; 24 stay for the game)\nBOSSAPI census ...\n')
        rows = s.spawned_groups(census)
        self.assertEqual(sorted(rows), [1, 2, 3]); self.assertEqual((rows[1]['state'], rows[1]['why']), ('gone', 'all gone (beaten, or their fight ended)'))
        self.assertEqual((rows[2]['state'], rows[2]['why'], rows[3]['state'], rows[3]['at']), ('refused', 'octopus: the arena did not load', 'placing', [1133.1, 368.5, 150.0]))
        self.assertEqual(s.spawned_groups('SPAWNREG 9 mule x4 alive 2/4 alive at 1 2 3 (roam, spread 8) owner tag:3\n')[9]['alive'], 2)
        self.assertEqual(s.queued_key('SPAWNREG queued group 12: 3 soldier (roam, owner lab); `spawned` reads its progress, `despawn 12` gives it back\n'), 12)
        self.assertIsNone(s.queued_key('SPAWNREG spawn whale refused: x\n'))
        self.assertEqual(s.refusal('SPAWNREG spawn whale refused: 64 whale alive or queued: at most 64 at once\n'), '64 whale alive or queued: at most 64 at once')
        self.assertEqual(s.refusal('SPAWNREG refused: needs puppet_probe (the lab\'s command files)\n'), "needs puppet_probe (the lab's command files)")
        g = dict(kind='whale', count=1, behaviour='hold', spread=80.0, at=[1231.2, 327.5, 150.0])
        self.assertEqual(s.summary_line(g), 'whale x1 hold spread 80 at 1231,328: not sent')
        self.assertEqual(s.summary_line(dict(g, state='gone', why='all gone')), 'whale x1 hold spread 80 at 1231,328: gone: all gone')
        self.assertEqual(s.frames('FRAMES 900 game frames in the last 15 s\nFRAMES 1800 game frames in the last minute\n'), [60.0, 30.0])
        self.assertTrue(s.game_over('UI state: gameover flags=Loading|GameOver page=GameOverMenu'))
        self.assertFalse(s.game_over('UI state: gameplay flags=none page=GameOverMenu')); self.assertFalse(s.game_over(None))



if __name__ == '__main__':
    unittest.main()


class CallsIntoTheGates(unittest.TestCase):
    """The kit's calls into the gate scripts use only the keywords those functions take (a removed option is caught
    here, not by a failed launch)."""
    def test_keywords_match_the_signatures(self):
        import ast
        root = KIT.parent
        sigs = {}
        for mod in ('launch_instance', 'stop_instance', 'prepare_instances', 'snapshot_saves', 'seed_saves', 'redirect_support',
                    'deploy_redirect', 'common', 'winproc'):
            for n in ast.parse((root / f'{mod}.py').read_text()).body:
                if isinstance(n, ast.FunctionDef):
                    a = n.args
                    sigs[(mod, n.name)] = (None if a.kwarg else {x.arg for x in a.args + a.kwonlyargs})
        bad = []
        for f in sorted(list(KIT.glob('*.py')) + list((root / 'live').glob('*.py'))):
            for node in ast.walk(ast.parse(f.read_text())):
                if isinstance(node, ast.Call) and isinstance(node.func, ast.Attribute) and isinstance(node.func.value, ast.Name):
                    known = sigs.get((node.func.value.id, node.func.attr))
                    if known is None: continue
                    bad += [f'{f.name}: {node.func.value.id}.{node.func.attr}({k.arg}=)' for k in node.keywords if k.arg and k.arg not in known]
        self.assertEqual(bad, [])
