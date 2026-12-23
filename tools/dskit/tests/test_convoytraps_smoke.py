"""Offline coverage for the convoytraps smoke (spawn traps in a convoy of two copies): its settings, jobs and plan, the
readers of the mod's lines, the verdict rules, and the whole scenario against a fake pair of copies (group_live.Live's
own checks, stages and resume, with the games, the convoy, the registry and the relay faked) with mutants it must fail."""
import ast
from contextlib import redirect_stdout
import io
import json
import math
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import types
import unittest
import smoketestenv  # noqa: F401  (a temporary DSKIT_CONFIG, before any kit module)
from unittest.mock import patch

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import feature_smoke  # noqa: E402
import group_live  # noqa: E402

SMOKE = KIT / 'convoytraps_smoke.py'
SOURCE = SMOKE.read_text()


def helpers():
    """The smoke's game-free head (everything before its entry() call), run on its own."""
    tree = ast.parse(SOURCE)
    stop = next(i for i, n in enumerate(tree.body) if isinstance(n, ast.Expr) and isinstance(n.value, ast.Call)
                and getattr(n.value.func, 'id', '') == 'entry')
    scope = {'__name__': 'convoytraps_head'}
    exec(compile(ast.Module(tree.body[1:stop], []), str(SMOKE), 'exec'), scope)
    return types.SimpleNamespace(**{k: v for k, v in scope.items() if not k.startswith('__')})


H = helpers()


def offline_env(**extra):
    env = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_', 'CONVOYTRAPS_')) and k not in ('W', 'T', 'EV')}
    env.update(extra)
    return env


def run(*args, **extra):
    return subprocess.run([sys.executable, '-B', str(SMOKE), *args], env=offline_env(**extra), capture_output=True, text=True, timeout=20)


class Settings(unittest.TestCase):
    def test_defaults_and_the_enemies_off_mode(self):
        S = H.settings({})
        self.assertEqual((S['at'], S['enemies'], S['stages'], S['kill'], S['boss'], S['sync_s'], S['move_m'], S['life_pct']),
                         ([1145.0, 295.0, 165.0], 'on', list(H.STAGES), 'auto', 'octopus', 2.0, 20.0, 55))
        self.assertEqual((H.mode(S), H.server_args(S)), ('enemies_on', ()))
        off = H.settings({'CONVOYTRAPS_ENEMIES': 'off'})
        self.assertEqual((off['stages'], H.mode(off), H.server_args(off)), (['possync'], 'enemies_off', ('--policy-set', 'enemies=off')))
        self.assertEqual(H.settings({'CONVOYTRAPS_STAGES': 'cleared, possync'})['stages'], ['cleared', 'possync'])

    def test_bad_values_are_refused(self):
        for env, why in (({'CONVOYTRAPS_ENEMIES': 'maybe'}, 'on or off'), ({'CONVOYTRAPS_STAGES': 'possync,nope'}, 'some of'),
                         ({'CONVOYTRAPS_KILL': 'shoot'}, 'auto'), ({'CONVOYTRAPS_BOSS': 'titan'}, 'octopus'),
                         ({'CONVOYTRAPS_AT': '1,2'}, 'X,Y,Z'), ({'CONVOYTRAPS_MOVE_M': '5'}, '10..40'),
                         ({'CONVOYTRAPS_LIFE_PCT': '61'}, '10..60')):
            with self.subTest(env=env), self.assertRaisesRegex(ValueError, why):
                H.settings(env)

    def test_places_keep_the_copies_in_range_and_until_far_apart(self):
        P = H.places(H.settings({}))
        flat = lambda a, b: math.hypot(a[0] - b[0], a[1] - b[1])
        self.assertEqual(flat(P['start0'], P['area']), 40)
        self.assertLess(flat(P['start1'], P['mules']), 300)                        # games=all's default range
        self.assertLess(flat(P['start1'], P['mules2']), H.FAR_M)                    # s1 stays inside until.far
        self.assertLess(flat(P['area'], P['mules2']), H.FAR_M)
        self.assertGreater(flat(P['far'], P['mules2']), H.FAR_M)                    # s0 goes outside it
        self.assertEqual(flat(P['area'], P['moved']), 20)
        self.assertGreater(flat(P['area'], P['mules']), 12)                         # the MULEs outside the trap's area


class Jobs(unittest.TestCase):
    def test_every_stage_writes_a_format_3_coop_job_whose_trap_fires_on_entering_the_area(self):
        S = H.settings({})
        for stage in H.STAGES:
            doc = H.job_doc(stage, S)
            self.assertEqual((doc['format'], doc['modes'], doc['team']['min']), (3, ['coop'], 2))
            self.assertLessEqual(len(doc['name']), 48)
            self.assertEqual(doc['start']['at'], H.presence(H.places(S)['start0']))
            traps = [t for t in doc['triggers'] if 'spawn' in t['do'][0]]
            self.assertTrue(traps and all(t['when'] == {'enter': 'a1'} for t in traps), stage)
        opts = lambda stage, i=0: [t for t in H.job_doc(stage, S)['triggers'] if 'spawn' in t['do'][0]][i]['do'][0]['spawn']['options']
        self.assertEqual(opts('games_all'), {'games': 'all', 'owner': 'trigger'})
        self.assertEqual(opts('games_trigger'), {'games': 'trigger'})
        self.assertEqual(opts('games_player'), {'games': 'player', 'player': 'VisitSam'})
        self.assertEqual(opts('possync')['move'], {'mode': 'follow'})
        self.assertEqual(opts('shared_life'), {'games': 'all', 'owner': 'trigger', 'aware': 'calm', 'mercy': True, 'tar': {'encounter': 400}})
        self.assertEqual(opts('cleared', 1)['until'], {'far': H.FAR_M})
        each = [t for t in H.job_doc('games_all', S)['triggers'] if t['id'] == 'each'][0]
        self.assertEqual((each['who'], each['do']), ('each', [{'message': H.EACH_TEXT}]))
        self.assertEqual(H.presence([1.1, 2.2, 3.3]), [1.0, 3.25, 2.25])
        self.assertNotIn(' ', H.NICKS[1])   # a trap option `player` is a name without spaces (trapopts.h Type::Name)

    def test_the_boss_trap_takes_the_chosen_boss(self):
        doc = H.job_doc('shared_life', H.settings({'CONVOYTRAPS_BOSS': 'quad'}))
        self.assertEqual(doc['triggers'][0]['do'][0]['spawn']['kind'], 'quad')


class Plan(unittest.TestCase):
    def test_dry_prints_every_stage_its_commands_and_checks_with_no_session(self):
        with tempfile.TemporaryDirectory() as folder:
            r = subprocess.run([sys.executable, '-B', str(SMOKE), 'x', '--dry'], env=offline_env(), cwd=folder, capture_output=True, text=True, timeout=20)
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertEqual(list(Path(folder).iterdir()), [])
        plan = json.loads(r.stdout)
        self.assertEqual(plan['stages'], list(H.STAGES))
        c = plan['convoytraps']
        self.assertEqual((c['mode'], c['server_args']), ('enemies_on', []))
        self.assertEqual(set(c['stages']), set(H.STAGES))
        for stage, s in c['stages'].items():
            self.assertTrue(s['selected'])
            self.assertIn(f'both: puppet.job load {H.JOBS[stage]} coop', s['commands'])
            self.assertIn('s0: puppet.job go', s['commands'])
            self.assertEqual([x.split(':')[0] for x in s['checks']], [n for n, _ in H.CHECKS[stage]])
        self.assertIn("s0: puppet.cargo traplife {K0} 0 55", c['stages']['shared_life']['commands'])
        self.assertEqual([x for x in c['stages']['cleared']['commands'] if 'tag {K0}' in x],
                         ['s0: puppet.cargo killgroup tag {K0}', 's0: puppet.cargo despawn tag {K0}'])
        self.assertTrue({'jobs', 'job_actions', 'job_arena_bosses', 'lab_godmode', 'nickname'} <= set(plan['config_keys']))
        for name in ('all_listed_s1', 'trigger_none_listed_s1', 'player_listed_s1', 'sync_follower_within_3m', 'sync_follower_not_moved',
                     'life_synced_in_time', 'cleared_s1_none_alive', 'gone_in_time', 'each_message_once_s1'):
            self.assertIn(repr(name), plan['assertions'])

    def test_off_mode_plan_warm_plan_and_refusals(self):
        c = json.loads(run('x', '--dry', CONVOYTRAPS_ENEMIES='off').stdout)['convoytraps']
        self.assertEqual((c['mode'], c['server_args']), ('enemies_off', ['--policy-set', 'enemies=off']))
        self.assertEqual([s for s, v in c['stages'].items() if v['selected']], ['possync'])
        warm = json.loads(run('x', '--dry', '--warm', '--from', 'shared_life').stdout)['warm']
        self.assertEqual((warm['run_stages'], warm['kept_from_last_report']), (['shared_life', 'cleared', 'handover'], ['games_all', 'games_trigger', 'games_player', 'possync']))
        self.assertIn('settings_error', json.loads(run('x', '--dry', CONVOYTRAPS_BOSS='titan').stdout)['convoytraps'])
        self.assertEqual(run('x', '--warm', '--from', 'nope', '--dry').returncode, 2)
        self.assertEqual(run('x', '--from', 'possync').returncode, 2)            # --from needs --warm

    def test_dskit_registers_it_as_a_feature_and_warm_smoke(self):
        import re
        table = (KIT / 'dskit').read_text()
        self.assertIn('[convoytraps]="convoytraps_smoke.py 9ct"', table)
        for var in ('FEATURE_SMOKES', 'WARM_SMOKES'):
            self.assertIn(' convoytraps ', re.search(var + r'="([^"]*)"', table).group(1))
        self.assertIn('convoytraps', feature_smoke.GROUP_BATCH)
        r = subprocess.run([str(KIT / 'dskit'), 'smoke', 'convoytraps', 'x', '--dry'], env=offline_env(), capture_output=True, text=True, timeout=20)
        self.assertEqual(r.returncode, 0, r.stderr)


class Lines(unittest.TestCase):
    OWN = ('JOB action spawn -> puppet.cargo spawn mule 2 1200 295 165 roam spread 6 tag 3 games=all\n'
           'JOB action spawn -> puppet.cargo spawn mule 1 1175 310 165 roam spread 6 tag 4 until.far=80 games=all\n'
           'JOB trap spawn ran\n')
    COPY = ('JOB action spawn (from the convoy) -> puppet.cargo spawn mule 1 1200 295 165 roam spread 6 tag 9 games=player player=VisitSam\r\n'
            'JOB trap spawn (from the convoy): not made here (games trigger: the game of who set it off)\n'
            "JOB trap spawn: not made here (games player: VisitSam's game makes it)\n")

    def test_posted_spawns_with_their_tags_and_options(self):
        p = H.posted(self.OWN)
        self.assertEqual([(x['remote'], x['kind'], x['count'], x['tag'], x['options']) for x in p],
                         [(False, 'mule', 2, 3, {'games': 'all'}), (False, 'mule', 1, 4, {'until.far': '80', 'games': 'all'})])
        self.assertEqual(p[0]['at'], [1200.0, 295.0, 165.0])
        c = H.posted(self.COPY)
        self.assertEqual((c[0]['remote'], c[0]['tag'], c[0]['options']), (True, 9, {'games': 'player', 'player': 'VisitSam'}))
        self.assertEqual(H.pick(p, remote=False, games='all')['tag'], 3)
        self.assertIsNone(H.pick(p, remote=True, games='all'))
        self.assertEqual(H.pick(c, games='player', player='VisitSam')['tag'], 9)
        self.assertIsNone(H.pick(c, games='player', player='HostSam'))
        self.assertEqual(H.posted('JOB action mule_trap -> puppet.cargo mulereinforce 2 1 2 3 4\n'), [])

    def test_not_made_lines(self):
        self.assertEqual(H.not_made(self.COPY), [dict(remote=True, why='games trigger: the game of who set it off'),
                                                 dict(remote=False, why="games player: VisitSam's game makes it")])

    def mstate(self, alive=2, hp='55.0', expired=0):
        return ('MSTATE row=world porter_x=1 porter_y=2 porter_z=3\n'
                f'MSTATE row=group group=11 kind=mule owner=tag:3 state=alive count=2 alive={alive} expired={expired}\n'
                f'MSTATE row=member group=11 member=0 kind=mule x=1 y=2 z=3 life=- life_full=- hp_pct={hp}\n'
                'MSTATE row=group group=12 kind=mule owner=tag:4 state=alive count=1 alive=1 expired=0\n'
                'MSTATE row=member group=12 member=0 kind=mule x=1 y=2 z=3 life=300 life_full=1000 hp_pct=-\n'
                'MSTATE row=end groups=2 members=2\n')

    def test_mstate_rows_alive_life_and_expiry_by_tag(self):
        rows = H.mstate_rows('MSTATE row=world old=1\nMSTATE row=group group=1 owner=tag:3 alive=9\nMSTATE row=end\n' + self.mstate())
        self.assertEqual([r['row'] for r in rows], ['world', 'group', 'member', 'group', 'member', 'end'])   # the last answer only
        self.assertEqual((H.alive(rows, 3), H.alive(rows, 4), H.alive(rows, 5)), (2, 1, None))
        self.assertEqual((H.life_pct(rows, 3), H.life_pct(rows, 4), H.life_pct(rows, 5)), (55.0, 30.0, None))
        self.assertEqual(H.alive(H.mstate_rows(self.mstate(alive='-')), 3), 0)
        self.assertTrue(H.expired(H.mstate_rows(self.mstate(expired=1)), 3))
        self.assertFalse(H.expired(rows, 3))
        self.assertEqual(len(H.groups(rows)), 2)

    def test_spawnmembers_answer(self):
        line = 'SPAWNMEMBERS ' + json.dumps(dict(ask='tag 3', groups=[11], members=[
            dict(member=1, alive=False, position=[0, 0, 0]), dict(member=0, alive=True, position=[1.5, 2, 3], porter_m=4.0),
            dict(member=2, alive=True, position=None)]))
        ms = H.spawned_members('x\n' + line + '\n')
        self.assertEqual([m['member'] for m in ms], [0, 1])
        self.assertIsNone(H.spawned_members('SPAWNMEMBERS refused: needs puppet_probe\n'))
        self.assertIsNone(H.spawned_members(''))

    def test_messages_counted_whole_and_last_lines(self):
        self.assertEqual(H.message_count(f'JOB {H.EACH_TEXT}\nJOB {H.EACH_TEXT} and more\nNOTICE {H.EACH_TEXT}\nJOB {H.EACH_TEXT}\r\n'), 2)
        text = '\n'.join(['OTHERS x', *[f'JOB {i}' for i in range(70)], 'TRAPSYNC traplife 3', 'RIDE goto'])
        kept = H.last_lines(text)
        self.assertEqual((len(kept), kept[-1]), (60, 'TRAPSYNC traplife 3'))
        self.assertEqual(H.fill('traplife {K0} 0 55', {'K0': 7}), 'traplife 7 0 55')


AUTH_MINE = ('AUTHORITY tag:3 group 21 mule member 0 key 0x8000e6c4d8000 player 101 epoch 2 mine yes handovers 2 claims 3 pin - heard_ms 40 '
             'puppet no asleep no steps 0 snaps 0 sleeps 1 wakes 2')
AUTH_PUPPET = ('AUTHORITY tag:3 group 21 mule member 0 key 0x20008e6c4d8000 player 101 epoch 2 mine no handovers 2 claims 0 pin 102 heard_ms 55 '
               'puppet yes asleep yes steps 17 snaps 1 sleeps 3 wakes 2 (pinned)')


class Handover(unittest.TestCase):
    def test_settings_and_the_forced_sync(self):
        S = H.settings({'CONVOYTRAPS_HANDOVER_KIND': 'soldier', 'CONVOYTRAPS_POSSYNC_OPTS': '{"sync": "mirror", "aware": "calm"}', 'CONVOYTRAPS_HOLD_S': '12'})
        self.assertEqual((S['handover_kind'], S['hold_s'], S['handover_s'], S['handover_a_s']), ('soldier', 12.0, 20.0, 4.0))
        spawn = H.job_doc('handover', S)['triggers'][0]['do'][0]['spawn']
        self.assertEqual((spawn['kind'], spawn['options']['sync'], spawn['options']['aware'], spawn['options']['move']), ('soldier', 'authority', 'calm', dict(mode='follow')))
        self.assertEqual(H.job_doc('handover', H.settings({}))['triggers'][0]['do'][0]['spawn']['kind'], 'mule')
        self.assertEqual(H.job_doc('possync', H.settings({}))['triggers'][0]['do'][0]['spawn']['options'].get('sync'), None)   # possync is not touched
        self.assertEqual(H.STAGES[-1], 'handover')
        for bad in ({'CONVOYTRAPS_HANDOVER_KIND': 'Mule X'}, {'CONVOYTRAPS_HOLD_S': '1'}, {'CONVOYTRAPS_HANDOVER_S': '500'}):
            with self.assertRaises(ValueError): H.settings(bad)

    def test_plan_places_the_porters_from_the_members_place(self):
        c = json.loads(run('x', '--dry', CONVOYTRAPS_STAGES='handover').stdout)['convoytraps']['stages']['handover']
        self.assertTrue(c['selected'])
        self.assertIn('s1: puppet.ride goto {P1}', c['commands']); self.assertIn('s0: puppet.ride goto {P0}', c['commands'])
        self.assertIn('read: puppet.cargo authority tag {K}', c['commands'])
        self.assertEqual(c['document']['triggers'][0]['do'][0]['spawn']['options']['sync'], 'authority')

    def test_authority_rows(self):
        a, b = H.authority_rows(AUTH_MINE + '\n' + AUTH_PUPPET + '\nAUTHORITY 2 member(s), this game player 101, poses ignored 4\n')
        self.assertEqual((a['tag'], a['group'], a['kind'], a['member'], a['key'], a['player'], a['epoch'], a['mine'], a['handovers'], a['claims'], a['pin'],
                          a['heard_ms'], a['puppet'], a['asleep'], a['steps'], a['snaps'], a['sleeps'], a['wakes']),
                         (3, 21, 'mule', 0, 0x8000e6c4d8000, 101, 2, True, 2, 3, None, 40, False, False, 0, 0, 1, 2))
        self.assertEqual((b['mine'], b['puppet'], b['asleep'], b['pin'], b['steps'], b['pinned'], b['key']), (False, True, True, 102, 17, True, 0x20008e6c4d8000))
        self.assertEqual(H.authority_summary('x\nAUTHORITY 2 member(s), this game player 101, poses ignored 4\n'), dict(members=2, player=101, ignored=4))
        self.assertIsNone(H.authority_summary(AUTH_MINE))
        un = H.authority_rows('AUTHORITY tag:3 group 21 mule member 1 key 0x5 untracked walker none\n')[0]
        self.assertEqual((un['untracked'], un['walker'], un['member']), (True, False, 1))
        # the kit's `SEQ WALLCLOCK_MS HASH` prefix and other AUTHORITY lines
        pre = H.authority_rows('12 1700000 ab12 ' + AUTH_MINE + '\nAUTHORITY group 21 mule member 0: this game takes it (nearest)\nAUTHORITY member 0 of trap tag 3 changed\n')
        self.assertEqual([r['epoch'] for r in pre], [2])
        self.assertEqual(H.authority_rows('no authority here'), [])

    def test_enemyanim_pose_clock_and_growth(self):
        text = ('ENEMYANIM mine 1 puppets 0 said 10 heard 0 refused 0 writes 0 places 0 layout_mismatch 0 stale 0\n'
                '5 99 ff ENEMYANIM mine 1 puppets 1 said 20 heard 7 refused 1 writes 70 places 6 layout_mismatch 2 stale 3\n')
        last = H.enemyanim_last(text)
        self.assertEqual(last, dict(mine=1, puppets=1, said=20, heard=7, refused=1, writes=70, places=6, layout_mismatch=2, stale=3))
        self.assertIsNone(H.enemyanim_last('ENEMYANIM mine 1\n'))
        self.assertTrue(H.grew(dict(said=10), last, 'said')); self.assertFalse(H.grew(dict(said=20), last, 'said'))
        self.assertTrue(H.grew(None, last, 'heard', 'writes', 'places')); self.assertFalse(H.grew(None, None, 'said'))
        self.assertFalse(H.grew(dict(heard=7), last, 'heard', 'writes'))
        self.assertEqual(H.pose_clock('ENEMYPOSE key 0x1 mine t 5 joints 1 q 0 0 0 1\nENEMYPOSE key 0x1 puppet t 469293596 joints 1 q 0 0 0 1\n'), 469293596)
        self.assertIsNone(H.pose_clock('nothing'))

    def test_epoch_rules(self):
        mine, puppet = dict(mine=True, epoch=1, puppet=False, asleep=False), dict(mine=False, epoch=1, puppet=True, asleep=True)
        self.assertEqual(H.start_epoch(mine, puppet), 1)
        self.assertIsNone(H.start_epoch(mine, dict(puppet, epoch=2))); self.assertIsNone(H.start_epoch(mine, dict(puppet, asleep=False)))
        self.assertIsNone(H.start_epoch(None, puppet)); self.assertIsNone(H.start_epoch(dict(mine, mine=False), puppet))
        self.assertEqual(H.agreed_epoch(puppet, mine), 1)       # s0 the puppet, s1 mine
        self.assertIsNone(H.agreed_epoch(mine, puppet)); self.assertIsNone(H.agreed_epoch(puppet, dict(mine, epoch=0)))
        self.assertIsNone(H.agreed_epoch(dict(puppet, puppet=False), mine))


class Verdicts(unittest.TestCase):
    def test_the_owner_has_moved_once_it_went_three_quarters_and_stands(self):
        base = [0.0, 0.0, 0.0]
        self.assertTrue(H.owner_arrived(base, [15.2, 0, 0], [15.4, 0, 0], 20, .5))
        self.assertFalse(H.owner_arrived(base, [14.0, 0, 0], [14.9, 0, 0], 20, 5))      # not far enough
        self.assertFalse(H.owner_arrived(base, [15.0, 0, 0], [16.0, 0, 0], 20, .5))     # still walking, 2 m/s
        self.assertFalse(H.owner_arrived(base, [15.0, 0, 0], [15.01, 0, 0], 20, .1))    # reads too close together to judge
        self.assertFalse(H.owner_arrived(None, [15.0, 0, 0], [15.1, 0, 0], 20, 1))

    def test_follow_on_needs_one_pair_within_3m_within_the_window(self):
        o = [20.0, 0.0, 0.0]
        self.assertEqual(H.follow_verdict([(0.4, o, [24.0, 0, 0]), (1.1, o, [22.5, 0, 0])], 'on', 2, [0, 0, 0], [0, 0, 0]),
                         dict(ok=True, seconds=1.1, distance_m=2.5))
        late = H.follow_verdict([(0.4, o, [24.0, 0, 0]), (2.6, o, [21.0, 0, 0])], 'on', 2, [0, 0, 0], [0, 0, 0])
        self.assertFalse(late['ok']); self.assertIn('nearest 1.0 m at 2.6 s', late['why'])
        self.assertFalse(H.follow_verdict([], 'on', 2, None, None)['ok'])
        self.assertTrue(H.follow_verdict([(0.0, o, [20.0, 0, 3.5])], 'on', 2, None, None)['ok'])   # on the ground: height ignored

    def test_follow_off_needs_never_within_3m_and_less_than_half_the_way(self):
        o, fb = [20.0, 0.0, 0.0], [0.0, 0.0, 0.0]
        stays = H.follow_verdict([(t, o, [1.0, 1.0, 0]) for t in (0.5, 3, 6)], 'off', 2, fb, fb)
        self.assertEqual((stays['ok'], stays['share_toward']), (True, 0.05))
        self.assertFalse(H.follow_verdict([(0.5, o, [12.0, 0, 0])], 'off', 2, fb, fb)['ok'])     # 60 % of the way
        near = H.follow_verdict([(0.5, o, [5.0, 0, 0]), (5, o, [18.0, 0, 0])], 'off', 2, fb, fb)
        self.assertFalse(near['ok']); self.assertIn('within 3 m at 5.0 s', near['why'])
        self.assertFalse(H.follow_verdict([(0.5, o, [1.0, 0, 0])], 'off', 2, None, fb)['ok'])     # no start read
        self.assertEqual(H.toward([0, 0], [5, 5], [10, 0]), .5)

    def test_synced_within_the_budget_from_the_first_copys_read(self):
        self.assertTrue(H.synced(10.0, 12.0, 2) and H.synced(10.0, 9.5, 2))
        self.assertFalse(H.synced(10.0, 12.1, 2) or H.synced(None, 11, 2) or H.synced(10, None, 2))


# -- the scenario against fake copies ---------------------------------------------------------------------------------------
def presence_to_game(p):
    return [p[0], p[2], p[1]]


class FakeWorld:
    """Both copies as the smoke sees them: each copy's log, porter, job runner, registry and the convoy between them. Time
    moves only when the smoke sleeps or sends (0.15 s a command). MUTANT breaks one behaviour of the mod."""
    LAG = 0.6       # the follower trails the owner's member by this (the STEER path)
    SYNC = 0.8      # a convoy event (TrapLife, TrapCleared, TrapGone) reaches the other copy after this
    SPEED = 5.0     # m/s a member walks

    def __init__(self, folder, mutant='', killgroup=True):
        self.mutant, self.killgroup, self.now = mutant, killgroup, 1000.0
        self.mods = [Path(folder) / f's{s}/mod/mod.json' for s in (0, 1)]
        for m in self.mods: m.parent.mkdir(parents=True)
        self.logs = ['JOBS on\n', 'JOBS on\n']; self.porter = [[1052.0, 410.0, 143.0], [1050.0, 410.0, 143.0]]
        self.jobs = [None, None]; self.state = ['idle', 'idle']; self.groups = [{}, {}]; self.next_tag = [0, 0]; self.key = 10
        self.fired = set(); self.events = []; self.sent = []; self.enemies = 'on'; self.configs = [None, None]
        self.auth = {}; self.view = [{}, {}]; self.pose_t = None; self.bound = set(); self.anim = [dict(said=0, heard=0, writes=0, places=0) for _ in (0, 1)]
        self.anim_at = 10.0; self.shots = []

    # time and events
    def tick(self, dt=0.0):
        self.now += dt
        for e in sorted([e for e in self.events if e[0] <= self.now], key=lambda e: e[0]):
            self.events.remove(e); e[1]()
        self.auth_step(); self.emit()

    # sync=authority: the nearest Sam's game owns the member (80 m, 8 m nearer, 1.5 s); poses and counters in the logs
    JOINTS = ['JNT_Root', 'JNT_Arm', 'MTP_Face', 'JNT_Still']

    def auth_step(self):
        for pair, a in self.auth.items():
            g = self.groups[a['slot']].get(pair)
            if not g or g['state'] != 'alive' or self.mutant == 'no_handover': continue
            m = self.place(a['slot'], g)[0]
            d = [math.hypot(self.porter[s][0] - m[0], self.porter[s][1] - m[1]) for s in (0, 1)]
            cur, o = a['slot'], 1 - a['slot']
            if d[o] <= 80 and d[cur] - d[o] > 8:
                a['since'] = self.now if a['since'] is None else a['since']
                if self.now - a['since'] >= 1.5: self.switch(pair, a, o, m)
            else:
                a['since'] = None

    def switch(self, pair, a, o, m):
        a['slot'] = o; a['epoch'] += 0 if self.mutant == 'epoch_stuck' else 1; a['handovers'] += 1; a['since'] = None
        for s in (0, 1):
            self.groups[s][pair]['owner_slot'] = o
        g = self.groups[o][pair]; g['at_now'], g['at_t'], g['history'] = list(m), self.now, [(self.now, list(m))]
        epoch = a['epoch']
        self.view[o][pair] = (o, epoch)
        self.later(self.SYNC, lambda: self.view[1 - o].__setitem__(pair, (o, epoch)))

    def theta(self, j, t, phase=0.0):
        return 0.8 * math.sin(2 * math.pi * t / 2.4 + j + phase)

    def pose_line(self, slot, pair, a, role, t):
        key = 0x8000e6c4d8000 | (a['epoch'] << 40)
        if (slot, role) not in self.bound:
            self.bound.add((slot, role))
            self.say(slot, f'ENEMYBIND key 0x{key:x} {role} entity 0x1000 joints 4: ' + ' '.join(f'{i}={n}' for i, n in enumerate(self.JOINTS)) + ' | components 1: image+10')
        late, phase = (0.1, 2.0 if self.mutant == 'pose_unrelated' else 0.0) if role == 'puppet' else (0.0, 0.0)
        q = lambda th: f'0.000 0.000 {math.sin(th / 2):.3f} {math.cos(th / 2):.3f}'
        x = t - late
        qs = [q(self.theta(0, x, phase)), q(self.theta(1, x, phase)), q(self.theta(2, x, phase) + (2.5 if role == 'puppet' else 0)), q(0.0)]
        self.say(slot, f'ENEMYPOSE key 0x{key:x} {role} t {int(t * 1000)} joints 4 q ' + ' '.join(qs))

    def emit(self):
        live = [(p, a) for p, a in self.auth.items() if any(self.groups[s].get(p, {}).get('state') == 'alive' for s in (0, 1))]
        if not live:
            self.pose_t = None; return
        if self.pose_t is None: self.pose_t = self.now; self.anim_at = self.now + 10.0
        while self.pose_t <= self.now:
            for pair, a in live:
                for slot in (0, 1):
                    if self.groups[slot].get(pair, {}).get('state') != 'alive': continue
                    mine = a['slot'] == slot
                    self.pose_line(slot, pair, a, 'mine' if mine else 'puppet', self.pose_t)
                    c = self.anim[slot]
                    if mine:
                        if not (self.mutant == 's1_mute' and slot == 1): c['said'] += 4
                    elif self.mutant != 'puppet_silent' or slot != 0:
                        c['heard'] += 4; c['writes'] += 40; c['places'] += 4
            self.pose_t += 0.2
        while self.now >= self.anim_at and any(any(c.values()) for c in self.anim):
            for slot in (0, 1):
                c = self.anim[slot]
                if any(c.values()):
                    self.say(slot, f"ENEMYANIM mine 1 puppets 0 said {c['said']} heard {c['heard']} refused 0 writes {c['writes']} places {c['places']} layout_mismatch 0 stale 0")
            self.anim_at += 10.0

    def later(self, dt, fn):
        self.events.append((self.now + dt, fn))

    def say(self, slot, *lines):
        self.logs[slot] += ''.join(l + '\n' for l in lines)

    # members
    def place(self, slot, g):
        """Each member's place now: still at its point, or (follow) walking to the owner's porter / after the owner's."""
        if g.get('follow') and g.get('owner_slot') == slot:
            target = [self.porter[slot][0] + 4, self.porter[slot][1], self.porter[slot][2]]
            at, t = g['at_now'], g['at_t']
            d = math.hypot(target[0] - at[0], target[1] - at[1]); step = self.SPEED * (self.now - t)
            at = target if d <= step else [at[0] + (target[0] - at[0]) * step / d, at[1] + (target[1] - at[1]) * step / d, at[2]]
            g['at_now'], g['at_t'] = at, self.now; g['history'].append((self.now, list(at)))
            return [list(at) for _ in range(g['count'])]
        if g.get('follow'):
            owner = self.groups[g['owner_slot']].get(g['pair'])
            steer = (self.enemies == 'on' or self.mutant == 'steer_ungated') and self.mutant != 'steer_off'
            if owner and steer:
                self.place(g['owner_slot'], owner)
                past = [p for t, p in owner['history'] if t <= self.now - self.LAG]
                if past: return [list(past[-1]) for _ in range(g['count'])]
        return [[g['at'][0] + 2 * i, g['at'][1], g['at'][2]] for i in range(g['count'])]

    # the job runner and the convoy
    def doc(self, slot, name):
        return json.loads((self.mods[slot].parent / 'jobs' / (name + '.dsjob.json')).read_text())

    def in_start(self, slot):
        s = presence_to_game(self.jobs[slot]['start']['at'])
        return math.hypot(self.porter[slot][0] - s[0], self.porter[slot][1] - s[1]) <= self.jobs[slot]['start']['radius']

    def makes(self, slot, opts):
        games = opts.get('games')
        if self.mutant == 'games_any' and games in ('trigger', 'player'): return True, ''
        if games == 'trigger': return slot == 0, ('500 m from its place, range 300 m' if self.mutant == 'wrong_reason' else 'games trigger: the game of who set it off')
        if games == 'player': return self.configs[slot]['nickname'].lower() == opts['player'].lower(), f"games player: {opts['player']}'s game makes it"
        if games == 'all' and slot == 1 and self.mutant == 'all_self_only': return False, 'games all is not built'
        return True, ''

    def fire(self):
        doc = self.jobs[0]
        for t in doc['triggers']:
            if t['id'] in self.fired or t['when'] != {'enter': 'a1'}: continue
            self.fired.add(t['id'])
            sp = t['do'][0]['spawn']; opts = sp['options']
            flat = {('until.far' if k == 'until' else 'move.mode' if k == 'move' else 'tar.encounter' if k == 'tar' else k):
                    (list(v.values())[0] if isinstance(v, dict) else v) for k, v in opts.items() if not (k == 'owner' and v == 'trigger')}
            words = ' '.join(f'{k}={str(v).lower() if isinstance(v, bool) else v}' for k, v in flat.items())
            pair = self.key
            for slot in (0, 1):
                remote = ' (from the convoy)' if slot else ''
                ok, why = self.makes(slot, opts)
                if not ok:
                    self.say(slot, f'JOB trap spawn{remote}: not made here ({why})'); continue
                self.next_tag[slot] += 1; tag = self.next_tag[slot]; self.key += 1
                at = presence_to_game(sp['at'])
                self.say(slot, f"JOB action spawn{remote} -> puppet.cargo spawn {sp['kind']} {sp['count']} {at[0]:g} {at[1]:g} {at[2]:g} "
                               f"{sp['behaviour']} spread 6 tag {tag} {words}", 'JOB trap spawn ran')
                boss = sp['kind'] in ('octopus', 'quad', 'whale')
                if opts.get('sync') == 'authority' and pair not in self.auth:
                    self.auth[pair] = dict(slot=0, epoch=0, since=None, handovers=0)
                self.view[slot][pair] = (0, 0)
                self.groups[slot][pair] = dict(key=self.key, tag=tag, kind=sp['kind'], count=sp['count'], alive=sp['count'], at=at,
                                               life=100.0 if boss else None, state='alive', expired=0, far=opts.get('until', {}).get('far'),
                                               follow=opts.get('move') == {'mode': 'follow'}, owner_slot=0, pair=pair, at_now=list(at),
                                               at_t=self.now, history=[(self.now, list(at))], trigger=t['id'])
                if self.mutant == 'copy_refused' and slot == 1 and opts.get('games') == 'all':   # posted, never placed
                    self.groups[slot][pair].update(alive=0, state='refused')

    def by_tag(self, slot, tag):
        return next((g for g in self.groups[slot].values() if g['tag'] == tag), None)

    def give_back(self, slot, pair, why):
        g = self.groups[slot].get(pair)
        if g and g['state'] == 'alive':
            g['alive'] = 0; g['state'] = 'gone'
            self.say(slot, f"JOB action cleanup of spawn {why} -> puppet.cargo despawn tag {g['tag']}")

    def check_far(self):
        for slot in (0, 1):
            for pair, g in self.groups[slot].items():
                if g['far'] and g['state'] == 'alive' and math.hypot(self.porter[slot][0] - g['at'][0], self.porter[slot][1] - g['at'][1]) > g['far']:
                    g['alive'] = 0; g['state'] = 'gone'; g['expired'] = 0 if self.mutant == 'far_not_expired' else 1
                    if self.mutant not in ('gone_local', 'far_not_expired'):
                        self.later(self.SYNC, lambda pair=pair, o=1 - slot: self.give_back(o, pair, "(the convoy's: beaten or given back in a member's game)"))

    # commands
    def cmd(self, slot, file, words):
        self.sent.append((self.stage(), slot, file, ' '.join(words[:-1]) if words and words[-1] == 'STAMP' else ' '.join(words)))
        w = list(words)
        if file == 'puppet.ride':
            if w[0] == 'goto':
                self.porter[slot] = [float(x) for x in w[1:4]]
                if slot == 0 and self.state[0] == 'running':
                    a = self.jobs[0]['areas'][0]['circle']; c = presence_to_game(a['at'])
                    if math.hypot(self.porter[0][0] - c[0], self.porter[0][1] - c[1]) <= a['radius']: self.fire()
            return
        if file == 'puppet.job':
            if w[0] in ('unload', 'abandon'):
                for pair in list(self.groups[slot]): self.give_back(slot, pair, f'({w[0]})')
                if w[0] == 'unload': self.jobs[slot] = None; self.state[slot] = 'idle'
            elif w[0] == 'load':
                self.jobs[slot] = self.doc(slot, w[1]); self.fired = set(); self.say(slot, 'JOB state idle -> loaded')
                if self.in_start(slot): self.state[slot] = 'ready'; self.say(slot, 'JOB state loaded -> ready')
            elif w[0] == 'go' and self.state == ['ready', 'ready']:
                for s in (0, 1):
                    self.state[s] = 'running'; self.say(s, 'JOB state ready -> held', 'JOB state held -> running')
                    if any(t.get('who') == 'each' for t in self.jobs[s]['triggers']):
                        self.say(s, *(['JOB ' + H.EACH_TEXT] * (2 if s == 1 and self.mutant == 'each_twice' else 1)))
            return
        assert file == 'puppet.cargo', file
        if w[0] == 'mreset':
            self.groups[slot] = {}; self.say(slot, 'MRESET row=asked', 'MRESET row=done state=clean ms=12')
        elif w[0] == 'mstate':
            self.check_far()
            out = ['MSTATE row=world porter_x=0']
            for g in self.groups[slot].values():
                out.append(f"MSTATE row=group group={g['key']} kind={g['kind']} owner=tag:{g['tag']} state={g['state']} count={g['count']} "
                           f"alive={g['alive']} expired={g['expired']}")
                for i, p in enumerate(self.place(slot, g) if g['alive'] else []):
                    hp = '-' if g['life'] is None else f"{g['life']:.1f}"
                    out.append(f"MSTATE row=member group={g['key']} member={i} kind={g['kind']} x={p[0]:.1f} y={p[1]:.1f} z={p[2]:.1f} hp_pct={hp}")
            self.say(slot, *out, f'MSTATE row=end groups={len(self.groups[slot])}')
        elif w[0] == 'spawnmembers':
            g = self.by_tag(slot, int(w[2]))
            ms = [] if not g else [dict(member=i, alive=bool(g['alive']), position=p,
                                        porter_m=math.hypot(p[0] - self.porter[slot][0], p[1] - self.porter[slot][1]),
                                        # a follower copy walks to the owner's place (2026-11-27 counters)
                                        sync_walks=(0 if self.mutant == 'follower_snaps' else 3) if slot == 1 else None,
                                        sync_puts=(1 if self.mutant == 'follower_snaps' else 0) if slot == 1 else None)
                  for i, p in enumerate(self.place(slot, g))]
            self.say(slot, 'SPAWNMEMBERS ' + json.dumps(dict(ask=' '.join(w[1:3]), groups=[g['key']] if g else [], members=ms)))
        elif w[0] == 'authority':
            g = self.by_tag(slot, int(w[2])); pair = next(p for p, x in self.groups[slot].items() if x is g); a = self.auth[pair]
            who, epoch = self.view[slot][pair]; mine = who == slot
            if self.mutant == 'both_mine' and slot == 1 and epoch == 0: mine = True
            self.say(slot, f"AUTHORITY tag:{w[2]} group {g['key']} {g['kind']} member 0 key 0x{0x8000e6c4d8000 | (epoch << 40):x} player {slot + 101} epoch {epoch} "
                           f"mine {'yes' if mine else 'no'} handovers {a['handovers']} claims 0 pin - heard_ms 40 puppet {'no' if mine else 'yes'} "
                           f"asleep {'no' if mine else 'yes'} steps 0 snaps 0 sleeps 0 wakes 0",
                     f'AUTHORITY 1 member(s), this game player {slot + 101}, poses ignored 0')
        elif w[0] == 'traplife':
            g = self.by_tag(slot, int(w[1])); pct = float(w[3])
            g['life'] = min(g['life'], pct); self.say(slot, f"TRAPSYNC traplife {w[1]} member 0 100% -> {pct:.0f}%: written")
            if self.mutant != 'life_silent':
                def there(pair=next(p for p, x in self.groups[slot].items() if x is g), o=1 - slot):
                    x = self.groups[o][pair]; x['life'] = min(x['life'], pct + (25 if self.mutant == 'life_partial' else 0))
                    self.say(o, f"JOB action shared life of a spawn trap -> puppet.cargo traplife {x['tag']} 0 {pct:.0f}")
                self.later(3.5 if self.mutant == 'life_slow' else self.SYNC, there)
        elif w[0] == 'killgroup':
            if not self.killgroup: return
            g = self.by_tag(slot, int(w[2])); pair = next(p for p, x in self.groups[slot].items() if x is g)
            g['alive'] = 0; g['state'] = 'beaten'; self.say(slot, f"KILLGROUP tag {w[2]}: {g['count']} killed", 'JOB They are beaten.')
            if self.mutant != 'cleared_local':
                self.later(self.SYNC, lambda: (self.say(1 - slot, 'JOB They are beaten (by the convoy).'),
                                               self.give_back(1 - slot, pair, "(the convoy's: beaten or given back in a member's game)")))
        elif w[0] == 'despawn':
            g = self.by_tag(slot, int(w[2])); g['alive'] = 0; g['state'] = 'gone'; self.say(slot, f"SPAWNREG group {g['key']} despawned")
        else:
            raise AssertionError(w)


class FakeLive(group_live.Live):
    """group_live.Live with its checks, requires, stages and resume as they are; the games, server and ending faked."""
    def __init__(self, world, options=None, warm=None):
        self.w, self.name = world, 'convoytraps'
        self.options = dict(dict(warm=False, from_stage=None, soft=None), **(options or {}))
        self.warm = warm
        self.soft = bool(warm) if self.options['soft'] is None else self.options['soft']
        self.report = {'tag': 'fake', 'live_verified': False}
        self.ok, self.started = True, 0.0
        self.stage_name, self.stage_checks, self.marks = None, {}, {}
        self.mods, self.originals = world.mods, ['{}', '{}']
        self.runtime = types.SimpleNamespace(ending={'fake': True}, cleanup=lambda mods, originals, check: world.sent.append('cleanup'))

    def ds(self, slot, *args):
        self.w.tick(0.15)
        if args[0] == 'alive': return 'True'
        assert args[0] == 'cmd', args
        self.w.cmd(slot, args[1], list(args[2:]))
        return ''

    def log(self, slot):
        self.w.tick(); return self.w.logs[slot]

    def pictures(self, name):
        self.w.shots.append((self.stage_name, name, round(self.w.now, 1)))
        return {f's{s}': dict(picture=name, ui=None) for s in (0, 1)}

    def http(self, method, path, body=None, token='', header='Authorization'):
        assert (method, path) == ('GET', '/coop/policy')
        return dict(settings=[dict(key='rankings', value='off'), dict(key='enemies', value=self.w.enemies)])

    def setup(self, configure, server_args=(), **kwargs):
        self.w.server_args = tuple(server_args)
        self.w.enemies = 'off' if ('--policy-set', 'enemies=off') == tuple(server_args) and self.w.mutant != 'rule_ignored' else 'on'
        for slot in (0, 1):
            c = {}; configure(c, slot); self.w.configs[slot] = c


def play(mutant='', env=None, killgroup=True, options=None, warm=None, last=None):
    """The whole smoke against FakeWorld (no game, no Windows, no session): (world, live, exit code)."""
    with tempfile.TemporaryDirectory() as folder:
        world = FakeWorld(folder, mutant, killgroup)
        world.stage = lambda: live.stage_name
        live = FakeLive(world, options, warm)
        def sleep(seconds): world.tick(max(0, seconds))
        environ = offline_env(DSKIT_SERIAL='1', **(env or {}))
        if last is not None:
            Path(folder, 'last.json').write_text(json.dumps(last)); environ['DSKIT_WARM_LAST'] = str(Path(folder, 'last.json'))
        code = None
        with patch.dict(os.environ, environ, clear=True), patch.object(feature_smoke, 'entry', lambda *a, **k: None), \
             patch.object(group_live, 'Live', lambda name, tag, port: live), patch.object(sys, 'argv', ['convoytraps_smoke.py', 'fake']), \
             patch('time.sleep', sleep), patch('time.monotonic', lambda: world.now), patch('time.time', lambda: 1.8e9 + world.now), redirect_stdout(io.StringIO()):
            try: exec(compile(SOURCE, str(SMOKE), 'exec'), {'__name__': 'convoytraps_fake', '__file__': str(SMOKE)})
            except SystemExit as e: code = e.code
        world.files = sorted(str(f.relative_to(folder)) for f in Path(folder).rglob('*.dsjob.json'))
        return world, live, code


SOFT = dict(soft=True)


def failed(live):
    return {k for k, v in live.report.items() if v is False and k not in ('pass', 'live_verified')}


class Scenario(unittest.TestCase):
    def test_every_stage_passes_against_a_mod_that_behaves(self):
        w, live, code = play()
        r = live.report
        self.assertEqual((code, r.get('error'), r.get('soft_failures'), failed(live)), (0, None, None, set()))
        self.assertEqual([(s, r['stages'][s]['result']) for s in H.STAGES], [(s, 'passed') for s in H.STAGES])
        for stage in H.STAGES:
            for name, _ in H.CHECKS[stage] + [(n.replace('STAGE', stage), '') for n, _ in H.COMMON]:
                if name in ('sync_follower_not_moved',):
                    self.assertEqual(r['optional'][name]['result'], 'skipped'); continue
                self.assertIs(r[name], True, name)
                self.assertIn(name, r['stages'][stage]['checks'])
        self.assertEqual(r['mode'], 'enemies_on')
        self.assertEqual(w.server_args, ())
        self.assertEqual([c['nickname'] for c in w.configs], ['HostSam', 'VisitSam'])
        self.assertTrue(all(c['jobs'] and c['job_actions'] == 'boss' and c['job_arena_bosses'] and c['lab_godmode'] for c in w.configs))
        self.assertEqual(w.files, sorted(f's{s}/mod/jobs/{j}.dsjob.json' for s in (0, 1) for j in H.JOBS.values()))
        v = r['values']
        self.assertEqual(v['games_all']['each_messages'], [1, 1])
        self.assertEqual(v['possync']['verdict']['ok'], True); self.assertLessEqual(v['possync']['verdict']['seconds'], 2)
        self.assertGreaterEqual(v['possync']['owner_arrived']['moved_m'], 15)
        self.assertLessEqual(v['shared_life']['s1']['life'], 61); self.assertLessEqual(v['shared_life']['s1']['seconds_after_s0'], 2)
        h = v['handover']
        self.assertEqual((h['start']['rows'][0]['mine'], h['start']['rows'][1]['asleep'], h['handover']['epoch_before'], h['handover']['epoch_after']), (True, True, 0, 1))
        self.assertLessEqual(h['handover']['seconds'], 6); self.assertEqual(h['hold']['seconds'], 20.0)
        self.assertEqual(h['pose_follows']['ok'], True); self.assertLess(h['pose_follows']['median'], 5)
        self.assertEqual(next(iter(h['pose_hold_s1_to_s0']['members'].values()))['best_lag_ms'], 100)
        self.assertGreater(next(iter(h['pose_start_s0_to_s1']['members'].values()))['samples'], 5)
        self.assertEqual([x[1] for x in w.shots], ['handover_hold_start', 'handover_hold_end'])
        self.assertEqual(round(h['hold']['window_wall'][1] - h['hold']['window_wall'][0]), 20)
        self.assertEqual(v['cleared']['killed_by'], 'killgroup')
        self.assertFalse(v['cleared']['gone_s1']['expired_here'])   # s1's copy went by the convoy's TrapGone, not its own lifetime
        self.assertEqual(w.sent[-1], 'cleanup')

    def test_it_sends_exactly_the_planned_commands_in_their_order(self):
        w, live, code = play()
        S = H.settings({})
        for stage in H.STAGES:
            planned = [(who, file, line) for who, file, line in H.flat(H.script(stage, S)) if who != 'read']
            reads = {line.split()[0] for who, file, line in H.flat(H.script(stage, S)) if who == 'read'}
            sent = [(slot, file, line) for st, slot, file, line in [x for x in w.sent if isinstance(x, tuple)] if st == stage]
            fixed = {line for who, file, line in planned if '{P' not in line}
            def norm(line):   # handover: the porters' places come from the member's place, so any goto but the fixed ones is `{P}`
                if stage == 'handover' and line.startswith('goto') and line not in fixed:
                    return 'goto {P}'
                return ' '.join('{K}' if p.isdigit() and i and line.split()[i - 1] in ('tag', 'traplife') else p for i, p in enumerate(line.split()))
            expected = [(slot, file, norm(line.replace('{K0}', '{K}'))) for who, file, line in planned
                        for slot in ((0, 1) if who == 'both' else (int(who[1]),))]
            got = [(slot, file, norm(line)) for slot, file, line in sent if line.split()[0] not in reads]
            # killgroup worked here, so the planned fallback despawn is never sent: the sent commands are the plan, in order.
            it = iter(got)
            self.assertTrue(all(e in it for e in expected if not e[2].startswith('despawn')), (stage, got))
            self.assertEqual({g for g in got}, {e for e in expected if not e[2].startswith('despawn')}, stage)

    def test_mods_that_misbehave_fail_their_checks(self):
        for mutant, env, want in (
                ('all_self_only', None, {'all_posted_s1', 'all_listed_s1', 'sync_listed_both'}),   # possync's essential require stops the run
                ('games_any', None, {'trigger_not_made_s1', 'trigger_none_listed_s1', 'player_not_made_s0', 'player_none_listed_s0'}),
                ('steer_off', None, {'sync_follower_within_3m'}),
                ('steer_ungated', {'CONVOYTRAPS_ENEMIES': 'off'}, {'sync_follower_not_moved'}),
                ('rule_ignored', {'CONVOYTRAPS_ENEMIES': 'off'}, {'server_rule_enemies', 'sync_follower_not_moved'}),   # a server not told
                ('life_silent', None, {'life_s1_le61', 'life_synced_in_time'}),
                ('life_slow', None, {'life_synced_in_time'}),
                ('life_partial', None, {'life_s1_le61', 'life_synced_in_time'}),   # lowered, but not to the shared life
                ('wrong_reason', None, {'trigger_not_made_s1'}),                   # not made for another reason than games
                ('cleared_local', None, {'cleared_s1_none_alive', 'cleared_in_time'}),
                ('gone_local', None, {'gone_s1_given_back', 'gone_in_time'}),
                ('far_not_expired', None, {'gone_s0_expired', 'gone_s1_given_back', 'gone_in_time'}),   # given back, not by its lifetime
                ('copy_refused', None, {'all_listed_s1', 'sync_listed_both'}),     # the copy's line posted, the registry refused it
                ('each_twice', None, {'each_message_once_s1'})):
            with self.subTest(mutant=mutant):
                w, live, code = play(mutant, env, options=SOFT)
                self.assertEqual(code, 1)
                self.assertEqual(failed(live), want)
                self.assertEqual(w.sent[-1], 'cleanup')

    def test_handover_mods_that_misbehave_fail_their_checks(self):
        only = {'CONVOYTRAPS_STAGES': 'handover'}
        for mutant, want in (('no_handover', {'handover_agreed', 'handover_epoch_up', 'handover_s1_says', 'handover_s0_animated', 'handover_pose_follows'}),
                             ('epoch_stuck', {'handover_epoch_up'}),                  # handed over, the epoch not raised
                             ('both_mine', {'handover_start_s1_puppet', 'handover_epoch_up'}),   # s1 claims at the start
                             ('s1_mute', {'handover_s1_says'}), ('puppet_silent', {'handover_s0_animated'}),
                             ('pose_unrelated', {'handover_pose_follows'})):
            with self.subTest(mutant=mutant):
                w, live, code = play(mutant, only, options=SOFT)
                self.assertEqual((code, failed(live)), (1, want))
                self.assertEqual(w.sent[-1], 'cleanup')

    def test_handover_poses_of_another_kind_are_recorded_not_judged(self):
        w, live, code = play('pose_unrelated', {'CONVOYTRAPS_STAGES': 'handover', 'CONVOYTRAPS_HANDOVER_KIND': 'soldier'})
        self.assertEqual((code, failed(live)), (0, set()))
        self.assertEqual(live.report['optional']['handover_pose_follows']['result'], 'skipped')
        self.assertFalse(live.report['values']['handover']['pose_follows']['ok'])

    def test_a_cold_strict_run_stops_at_the_first_failed_require_and_keeps_the_last_lines(self):
        w, live, code = play('all_self_only')
        r = live.report
        self.assertEqual((code, r['failed_stage']), (1, 'games_all'))
        self.assertIn('all_posted_s1', r['error'])
        self.assertNotIn('games_trigger', r['stages'])
        self.assertEqual(len(r['last_lines']), 2); self.assertTrue(any('JOB action spawn' in l for l in r['last_lines'][0]))
        self.assertEqual(w.sent[-1], 'cleanup')

    def test_enemies_off_runs_possync_alone_and_the_follower_stays(self):
        w, live, code = play(env={'CONVOYTRAPS_ENEMIES': 'off'})
        r = live.report
        self.assertEqual((code, r.get('error'), failed(live)), (0, None, set()))
        self.assertEqual((r['mode'], w.server_args, r['server_rule_enemies'], r['sync_follower_not_moved']), ('enemies_off', ('--policy-set', 'enemies=off'), True, True))
        self.assertEqual(r['optional']['sync_follower_within_3m']['result'], 'skipped')
        self.assertEqual([s for s in H.STAGES if r['optional'].get(s, {}).get('result') == 'skipped'],
                         ['games_all', 'games_trigger', 'games_player', 'shared_life', 'cleared', 'handover'])
        self.assertTrue(r['values']['possync']['verdict']['ok'])
        self.assertFalse(any(f == 'puppet.job' for st, s, f, l in [x for x in w.sent if isinstance(x, tuple)] if st != 'possync'))

    def test_a_follower_copy_that_was_snapped_not_walked_fails(self):
        w, live, code = play('follower_snaps', env={'CONVOYTRAPS_STAGES': 'possync'})
        self.assertNotEqual(code, 0)
        self.assertIn('sync_follower_walked', failed(live))
        self.assertEqual(live.report['values']['possync']['follower_sync'][0], dict(walks=0, puts=1))

    def test_a_build_without_killgroup_falls_back_to_despawn_and_skips_the_clear(self):
        w, live, code = play(killgroup=False)
        r = live.report
        self.assertEqual((code, failed(live)), (0, set()))
        self.assertEqual(r['values']['cleared']['killed_by'], 'despawn')
        self.assertEqual(r['values']['cleared']['s1_alive_after_despawn'], 2)    # a despawn reaches nobody (by design)
        for name in ('cleared_s1_none_alive', 'cleared_in_time'):
            self.assertEqual(r['optional'][name]['result'], 'skipped')
        self.assertTrue(r['gone_s1_given_back'])
        forced = play(killgroup=False, env={'CONVOYTRAPS_KILL': 'killgroup', 'CONVOYTRAPS_STAGES': 'cleared'})[1]
        self.assertEqual(failed(forced), {'clear_killed_s0'})

    def test_a_warm_resume_runs_from_its_stage_and_keeps_the_earlier_ones(self):
        warm = dict(tag='w1')
        first = play(options=dict(warm=True), warm=warm)[1].report
        first['warm'] = dict(session='w1')
        w, live, code = play(options=dict(warm=True, from_stage='shared_life'), warm=warm, last=first)
        r = live.report
        self.assertEqual((code, failed(live)), (0, set()))
        self.assertEqual(r['resumed_from']['stage'], 'shared_life')
        self.assertEqual([r['stages'][s]['result'] for s in H.STAGES], ['kept'] * 4 + ['passed'] * 3)
        self.assertEqual(set(r['values']), set(H.STAGES))                    # the kept stages' values came along
        self.assertTrue(r['all_listed_s1'] and r['sync_follower_within_3m'])  # and their checks count again
        stages = {x[0] for x in w.sent if isinstance(x, tuple)}
        self.assertEqual(stages, {'shared_life', 'cleared', 'handover'})
        other = dict(first, mode='enemies_off')
        self.assertIn('mode enemies_off', play(options=dict(warm=True, from_stage='possync'), warm=warm, last=other)[1].report['error'])


if __name__ == '__main__':
    unittest.main()
