"""Offline coverage for the far-fight watch with the mod's `bossstate` and `bosshit` (bosses smoke, stage
roomexit-observe of BOSSES_ARENAKEEP_ROUTE=roomexit / storyload): the plan, the readers of the mod's lines, the order of
the commands against a fake game whose mod answers them, what is soft (findings) and what still fails (a fault
record), BOSSES_FAR_KILL's sequence and its end, and that a mod without `bossstate` gets the watch it had."""
import json
import re
import sys
import unittest
import smoketestenv  # noqa: F401  (a temporary DSKIT_CONFIG, before any kit module)
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_bosses_roomexit import ENV, FAR, STAGES, Game, dry, scope

ACTOR = 0xe000   # catcherfar's recreated actor in the fake's receipt (FAR): (7 << 13) | slot 0
FULL = 1000.0
HEAD = ['roomexit', 'arenarestore', 'catcherkept', 'catcherkept', 'muleat 1', 'catcherfar 140 20 30 3']
END = ['catcherat_end 101', 'catcherfar_drop 0']
WATCH = ['bossstate'] * 4   # the one question, then a readout per sample (4, 30, 60 s)
HIT = ['bossstate', 'bosshit 5', 'bossstate']   # the life before, the hit (the mod logs a readout after it), 3 s later


def readout(life=FULL, at=(140.0, 20.0, 30.0), phase=0, lod=2, active=True, blood=900.0, actors=True, records=True, kind=('titan', 3)):
    """`bossstate`'s JSON as bossstate.cpp writes it, one titan."""
    actor = dict(id=ACTOR, address='0x80', entity='0x90', kind=kind[0], type=kind[1], position=list(at), lod=lod, realization_flags=5,
                 components_known=True, component_vtables=['0x3dac080'], life=dict(current=life, full=FULL), damage_component='0xa0',
                 damage_state='0xb0', phase_flags=phase, accepts_combat_damage=None, invulnerable=None,
                 ai=dict(behaviour_id=None, state_id=None, target=None, targets_porter=None, attack_cooldown=None, last_attack_time=None, actions=[],
                         unknown_reason='target, behaviour node and attack timing layouts not established'),
                 part_lives=[dict(current=50, full=50)] * 2 + [None])
    return dict(actors_known=True, records_known=True, position_axes='native_xyz_z_up', actors=[actor] if actors else [],
                records=[dict(address='0xc0', id=ACTOR, entity='0x90', type=kind[1], active=active, percent=life / FULL * 100)] if records else [],
                porter=dict(entity='0xd0', id=7, destructibility='0x0', destructibility_state='absent', damage=None, extra_life=None, full=None,
                            blood=dict(current=blood, full=1000.0)))


class StateGame(Game):
    """The room-exit fake with a mod that has `bossstate` and `bosshit`: a titan that walks, changes its phase flags and
    hurts the porter while the clock runs. Switches: state (json | refused | null), hit (ok | refused | nothing: the
    writer ran and the life stayed), moves, hurts, kill_ends (the game ends the fight once the life is at the floor),
    fault_after_hit; end_counts (`catcherat_end` counts the fight records before it acts, as the mod of the live runs
     and does), game_over_at (the life in percent at which the GAME ends the fight on its own end screen: no
    record left, and `bossstate` / `bosshit` refused for an unsettled world: the whale), drop (false: the drop is refused)."""
    def __init__(self, **switch):
        extra = dict(state='json', hit='ok', moves=True, hurts=True, kill_ends=True, fault_after_hit=False, end_counts=None, game_over_at=None, drop=True)
        extra.update(switch)
        super().__init__(**extra)
        self.life = FULL; self.gone = False; self.over = False; self.at = (100.0, 20.0, 30.0); self.gotos = 0

    def ui(self, slot):
        return 'UI state: paused flags=GameOver+Annihilation+SystemPause page=1:ui_game_over_menu_view phase=2 layers=5/0 world=1 item=unknown' if self.over else super().ui(slot)

    def now(self):
        t = self.clock.now; s = self.switch
        if self.gone: return readout(self.life, actors=False, active=False)
        return readout(self.life, (140.0 + (t / 10 if s['moves'] else 0), 20.0, 30.0), phase=int(t // 30) if s['moves'] else 0,
                       blood=900.0 - (t if s['hurts'] else 0), active=self.fight)

    def cargo(self, *words):
        mark = len(self.text); verb = words[0]; s = self.switch
        if verb in ('bossstate', 'bosshit') and self.over:
            self.sent.append(' '.join(map(str, words))); self.write('BOSSSTATE refused: no settled loaded world')
        elif verb == 'catcherat_end' and s['end_counts']:
            # The mod's lines of the live runs: (a record active: released and verified), (none: refused).
            self.sent.append(' '.join(map(str, words)))
            if self.fight:
                self.fight = False
                self.write('SPAWN catcherat_end before: 1 record(s), 1 active (catcher 0xe001), 0 cleared sphere(s)',
                           'SPAWN catcherat_end release: catcher 0xe001 actor 0x4cbce581180 through 0x22fbd10 returned 1',
                           'SPAWN catcherat_end after: 1 record(s), 0 active, 0 cleared sphere(s)',
                           'SPAWN catcherat_end release verified: catcher 0xe001 gone, its fight record inactive, 0 active record(s) left; no cleared sphere is made by this end')
            else:
                self.write('SPAWN catcherat_end before: 0 record(s), 0 active, 0 cleared sphere(s)',
                           'SPAWN catcherat_end release refused: the fight made here (catcher 0xe001) has no active record')
        elif verb == 'catcherfar_drop' and not s['drop']:
            self.sent.append(' '.join(map(str, words))); self.write('SPAWN catcherfar_drop refused: the territory is not the one borrowed here')
        elif verb == 'bossstate':
            self.sent.append('bossstate')
            self.write('BOSSSTATE refused: no settled loaded world' if s['state'] == 'refused' else
                       'BOSSSTATE null' if s['state'] == 'null' else 'BOSSSTATE ' + json.dumps(self.now()))
        elif verb == 'bosshit':
            self.sent.append(' '.join(map(str, words))); n = int(words[1])
            if s['fault_after_hit']: s['faults'] = True
            percent = self.life / FULL * 100; after = max(.05, percent - n)
            if s['hit'] == 'refused': self.write('BOSSHIT refused: no owned far boss in this world')
            elif not after < percent: self.write('BOSSHIT refused: life at floor')
            else:
                before = self.life
                if s['hit'] == 'ok': self.life = FULL * after / 100
                self.write(f'BOSSHIT actor {ACTOR:#x} 0x80 life {before:f} -> {self.life:f} ' +
                           ('(replay health writer; combat acceptance unknown)' if self.life < before else '(unchanged: writer refused)'))
                if s['kill_ends'] and self.life / FULL * 100 <= .06: self.gone = True; self.fight = False
                if s['game_over_at'] is not None and self.life / FULL * 100 <= s['game_over_at']: self.over = True; self.fight = False
            self.write('BOSSSTATE ' + json.dumps(self.now()))
        elif verb == 'muleat': self.sent.append('muleat 1'); self.write('MULEPOS test: 0 MULEs, porter at ' + ','.join(f'{v:g}' for v in self.at))
        elif verb == 'goto':
            self.sent.append(' '.join(map(str, words))); self.gotos += 1
            self.at = tuple(map(float, words[1:4])); self.write('RIDE goto done')
        elif verb == 'state': self.write(self.ui(0))
        else: return super().cargo(*words)
        return self.text[mark:]


def route(game=None, **constants):
    game = game or StateGame()
    s = scope(game, **constants)
    out = dict(steps=[], soft_failed=[])
    lines = lambda text: re.findall(r'^SPAWN [^\n]*', text, re.M)
    def command(*words, wait=5, until_text=None): return game.cargo(*words)
    s['roomexit_route'](out, 3, '33', game.where, command, lines, game.record(out), lambda label: None)
    json.dumps(out)
    return game, out


def step(out, name): return next(r for r in out['steps'] if r['step'] == name)


class Plan(unittest.TestCase):
    def test_both_far_fight_routes_name_the_watch_and_its_defaults(self):
        for key, env in (('roomexit', dict(BOSSES_ARENAKEEP_ROUTE='roomexit')), ('storyload', dict(BOSSES_ARENAKEEP_ROUTE='storyload'))):
            plan = dry(**env, **ENV)['arenakeep'][key]
            b = plan['bossstate']
            self.assertEqual((b['hit'], b['kill'], b['kill_hit'], b['kill_wait_s'], b['near_m'], b['live_verified']), (5, False, 25, 30, 0, False))
            self.assertEqual(b['commands'][-2:], ['bosshit 5', 'bossstate (3 s later)'])
            self.assertIn('older mod', b['commands'][0])
            self.assertEqual(b['findings'], ['boss_moved_m', 'ai_fields_changed', 'damage_registers', 'porter_hurt', 'kill_ends_fight'])
            self.assertIn('fault record', b['soft'])
            self.assertEqual([s['step'] for s in plan['stages']][-5:], ['roomexit-restore', 'roomexit-holds', 'roomexit-catcherfar', 'roomexit-observe', 'roomexit-end'][-4:] + ['drop'])

    def test_the_kill_the_move_and_no_hit_are_asked_for(self):
        b = dry(BOSSES_ARENAKEEP_ROUTE='roomexit', BOSSES_FAR_KILL='1', BOSSES_FAR_KILL_HIT='50', BOSSES_FAR_KILL_WAIT='10', BOSSES_FAR_NEAR_M='20',
                BOSSES_FAR_HIT='0', **ENV)['arenakeep']['roomexit']['bossstate']
        self.assertEqual((b['hit'], b['kill'], b['kill_hit'], b['kill_wait_s'], b['near_m']), (0, True, 50, 10, 20))
        self.assertNotIn('bosshit 0', b['commands'])
        self.assertEqual(b['commands'][-2:], ['bosshit 50 until the floor', 'bossstate every 5 s for 10 s'])
        self.assertTrue(any('20 m from the boss' in c for c in b['commands']))
        for bad in (dict(BOSSES_FAR_HIT='60'), dict(BOSSES_FAR_KILL_HIT='0'), dict(BOSSES_FAR_NEAR_M='-1'), dict(BOSSES_FAR_KILL_WAIT='601')):
            with self.assertRaises(AssertionError, msg=bad): dry(BOSSES_ARENAKEEP_ROUTE='roomexit', **bad, **ENV)

    def test_the_routes_without_a_far_fight_and_the_stage_lists_are_as_they_were(self):
        room = dry(**ENV)['arenakeep']
        self.assertNotIn('bossstate', room); self.assertNotIn('roomexit', room)
        plan = dry(BOSSES_ARENAKEEP_ROUTE='roomexit', **ENV)['arenakeep']['roomexit']
        self.assertEqual([s['step'] for s in plan['stages']], STAGES + ['drop'])
        self.assertEqual(plan['commands'], ['roomexit', 'arenarestore', 'catcherkept', 'muleat 1', 'catcherfar X Y Z T', 'catcherat_end 101',
                                            'catcherfar_drop 0', 'arenadrop', 'catcherfar_drop 1', 'catcherkept'])
        self.assertNotIn('bossstate', dry(BOSSES_MAP='1'))


class Readers(unittest.TestCase):
    def setUp(self): self.s = scope(None)

    def test_bossstate_read_takes_the_json_the_refusals_and_null(self):
        read = self.s['bossstate_read']
        got = read('SPAWN x\nBOSSSTATE ' + json.dumps(readout(life=900)) + '\n')
        self.assertEqual((got['answered'], got['refused'], got['data']['actors'][0]['life']['current']), (True, None, 900))
        refused = read('BOSSSTATE refused: no settled loaded world\n')
        self.assertEqual((refused['answered'], refused['refused'], refused['data']), (True, 'no settled loaded world', None))
        self.assertEqual(read('BOSSSTATE unavailable: natives need Windows\n')['refused'], 'natives need Windows')
        null = read('BOSSSTATE null\n')
        self.assertEqual((null['answered'], null['data'], null['unparsed']), (True, None, ['BOSSSTATE null']))
        self.assertEqual(read('BOSSSTATE {"actors": [\n')['data'], None)   # a cut line is no readout
        self.assertEqual((read('')['answered'], read('BOSSLIFE replay 0\n')['answered']), (False, False))   # an older mod: no answer
        last = read('BOSSSTATE ' + json.dumps(readout(life=900)) + '\nBOSSSTATE ' + json.dumps(readout(life=800)) + '\n')
        self.assertEqual(last['data']['actors'][0]['life']['current'], 800)   # the last one

    def test_brief_keeps_the_parsed_fields(self):
        b = self.s['bossstate_brief'](readout(life=750, at=(1, 2, 3), phase=65536))
        self.assertEqual((b['actors_known'], b['records_known']), (True, True))
        a = b['actors'][0]
        self.assertEqual((a['id'], a['kind'], a['position'], a['lod'], a['realization_flags'], a['life'], a['phase_flags'], a['part_lives']),
                         (ACTOR, 'titan', [1, 2, 3], 2, 5, [750, FULL], 65536, [[50, 50], [50, 50], None]))
        self.assertEqual(b['records'], [dict(id=ACTOR, type=3, active=True, percent=75.0)])
        self.assertEqual(b['porter'], dict(destructibility='absent', damage=None, extra_life=None, full=None, blood=[900.0, 1000.0]))
        self.assertIsNone(self.s['bossstate_brief'](None))
        catcher = dict(readout(), actors=[dict(readout()['actors'][0], ai=dict(actions=[dict(id=77, result_address='0x1', wait_timer=-1)]), life=None)])
        self.assertEqual(self.s['bossstate_brief'](catcher)['actors'][0]['actions'], [[77, -1]])
        self.assertIsNone(self.s['bossstate_brief'](catcher)['actors'][0]['life'])   # a live actor with no body: null life

    def test_the_boss_is_the_receipts_actor_then_the_active_records(self):
        brief, boss, active = self.s['bossstate_brief'], self.s['bossstate_boss'], self.s['fight_active']
        one = brief(readout())
        two = dict(one, actors=one['actors'] + [dict(one['actors'][0], id=ACTOR + 1, kind='catcher')])
        self.assertEqual(boss(two, ACTOR + 1)['kind'], 'catcher')
        self.assertEqual(boss(two, ACTOR | 0x200000)['kind'], 'titan')   # the id's own bits only
        self.assertEqual(boss(two)['kind'], 'titan')   # the active record's
        self.assertIsNone(boss(dict(two, records=[])))   # two actors and nothing to tell them apart
        self.assertEqual(boss(dict(one, records=[]))['id'], ACTOR); self.assertIsNone(boss(None)); self.assertIsNone(boss(brief(readout(actors=False))))
        self.assertIs(active(one, ACTOR), True); self.assertIs(active(brief(readout(active=False)), ACTOR), False)
        self.assertIs(active(brief(readout(records=False)), ACTOR), False)
        self.assertIsNone(active(dict(one, records_known=False), ACTOR)); self.assertIsNone(active(None))
        self.assertIs(active(one, ACTOR + 5), True)   # no record of that id: any active record counts

    def test_findings_come_from_the_actor_transform_the_ai_fields_and_the_porter(self):
        brief, find = self.s['bossstate_brief'], self.s['bossstate_findings']
        rows = [brief(readout(at=(140, 20, 30))), None, brief(readout(life=990, at=(143, 24, 30), phase=4, blood=880))]
        f = find(rows, ACTOR)
        self.assertEqual((f['bossstate_readouts'], f['boss_seen'], f['boss_id'], f['boss_kind']), (2, 2, ACTOR, 'titan'))
        self.assertEqual((f['boss_moved_m'], f['ai_moves'], f['ai_fields_changed'], f['ai_fields']), (5.0, True, True, ['phase_flags']))
        self.assertEqual((f['boss_life'], f['boss_life_changed'], f['porter_blood'], f['porter_hurt']), ([[FULL, FULL], [990, FULL]], True, [900.0, 880], True))
        still = find([brief(readout()), brief(readout())], ACTOR)
        self.assertEqual((still['boss_moved_m'], still['ai_moves'], still['ai_fields_changed'], still['ai_fields'], still['porter_hurt'], still['boss_life_changed']),
                         (0, False, False, [], False, False))
        one = find([brief(readout())], ACTOR)   # one readout says nothing about change
        self.assertEqual((one['boss_moved_m'], one['ai_moves'], one['ai_fields_changed'], one['porter_hurt']), (None, None, None, None))
        none = find([None, None])
        self.assertEqual((none['bossstate_readouts'], none['boss_seen'], none['boss_moved_m'], none['porter_hurt']), (0, 0, None, None))
        healed = find([brief(readout(blood=500)), brief(readout(blood=600))], ACTOR)
        self.assertIs(healed['porter_hurt'], False)

    def test_bosshit_receipt_and_what_registered_means(self):
        receipt, registered = self.s['bosshit_receipt'], self.s['damage_registered']
        ok = receipt(f'BOSSHIT actor {ACTOR:#x} 0x80 life 1000.000000 -> 950.000000 (replay health writer; combat acceptance unknown)\n'
                     'BOSSSTATE ' + json.dumps(readout(life=950)) + '\n')
        self.assertEqual((ok['actor_id'], ok['before'], ok['after'], ok['refused'], ok['answered'], ok['at_floor']), (ACTOR, 1000.0, 950.0, None, True, False))
        self.assertEqual(ok['state']['actors'][0]['life'], [950, FULL])
        for text, why in (('BOSSHIT refused: no owned far boss in this world\nBOSSSTATE {}\n', 'no owned far boss in this world'),
                          ('BOSSSTATE refused: not in open-world play (event or vehicle)\n', 'not in open-world play (event or vehicle)'),
                          ('BOSSHIT unverified: actor/life unavailable after writer\n', 'actor/life unavailable after writer')):
            r = receipt(text)
            self.assertEqual((r['refused'], r['answered'], r['actor_id']), (why, True, None))
        self.assertTrue(receipt('BOSSHIT refused: life at floor\n')['at_floor'])
        self.assertFalse(receipt('')['answered'])
        self.assertIs(registered([1000, 1000], [950, 1000], 5), True)
        self.assertIs(registered([1000, 1000], [950, 1000], 5, [950, 1000]), True)
        self.assertIs(registered([1000, 1000], [950, 1000], 5, [1000, 1000]), False)   # it did not stay down
        self.assertIs(registered([1000, 1000], [1000, 1000], 5), False)   # the writer ran, the life stayed
        self.assertIs(registered([1000, 1000], [900, 1000], 5), False)   # not by that amount
        self.assertIs(registered([20, 1000], [.5, 1000], 5), True)   # the mod's floor: 0.05 percent, never zero
        for before, after in ((None, [1, 2]), ([1, 2], None), ([None, 2], [1, 2]), ([1, 0], [1, 0])):
            self.assertIsNone(registered(before, after, 5))


class Watch(unittest.TestCase):
    def test_a_mod_with_bossstate_is_sampled_hit_once_and_ended_as_before(self):
        game, out = route()
        self.assertEqual(game.sent, HEAD + WATCH + HIT + END)
        self.assertEqual([(r['step'], r['ok']) for r in out['route_steps']], [(s, True) for s in STAGES])
        self.assertTrue(out['route_ok']); self.assertNotIn('route_failed', out)
        watch = out['bossstate']
        self.assertTrue(watch['supported']); self.assertEqual(watch['first']['actors'][0]['id'], ACTOR)
        self.assertEqual([r['at_s'] for r in out['observe']], [4, 30, 60])
        xs = [r['bossstate']['actors'][0]['position'][0] for r in out['observe']]   # the actor transform at each sample (it walks 0.1 m/s)
        self.assertEqual([round(x - xs[0], 1) for x in xs], [0, 2.6, 5.6])
        f = out['findings']
        self.assertEqual((f['boss_moved_m'], f['ai_moves'], f['ai_fields_changed'], f['ai_fields'], f['porter_hurt']), (5.6, True, True, ['phase_flags'], True))
        self.assertEqual((f['damage_registers'], f['hit_refusal'], f['kill_ends_fight']), (True, None, None))
        self.assertEqual(f['reader_boss_moved_m'], 56.0)   # the boss reader's own value is kept beside it
        hit = watch['hit']
        self.assertEqual((hit['percent'], hit['life_before'], hit['life_after'], hit['life_later'], hit['mod_life']),
                         (5, [FULL, FULL], [950.0, FULL], [950.0, FULL], [1000.0, 950.0]))
        observe = step(out, 'roomexit-observe')
        self.assertEqual(observe['after_hits'], [dict(alive=True, fault_records=False)]); self.assertTrue(observe['bossstate']['supported'])
        self.assertEqual(watch['near'], dict(moved=False, why='BOSSES_FAR_NEAR_M 0: the porter stays (no helper turns him toward the boss)'))
        self.assertNotIn('goto', ' '.join(game.sent)); self.assertNotIn('kill', watch)

    def test_an_older_mod_gets_the_watch_it_had(self):
        game, out = route(Game())   # the room-exit fake: `bossstate` is not a command it knows
        self.assertEqual(game.sent, HEAD + ['bossstate'] + END)   # asked once, never again; no hit
        self.assertTrue(out['route_ok'])
        self.assertEqual((out['bossstate']['supported'], 'older mod' in out['bossstate']['skipped']), (False, True))
        self.assertTrue(all('bossstate' not in r for r in out['observe']))
        self.assertEqual(sorted(out['findings']), ['ai_moves', 'boss_life_changed', 'boss_lives', 'boss_moved_m', 'boss_seen', 'porter_damage', 'porter_hurt'])
        self.assertEqual(step(out, 'roomexit-observe')['after_hits'], [])

    def test_everything_the_mod_refuses_or_does_not_show_is_a_finding(self):
        cases = ((dict(hit='refused'), None, 'no owned far boss in this world'), (dict(hit='nothing'), False, None),
                 (dict(moves=False, hurts=False), True, None))
        for switch, registers, refusal in cases:
            with self.subTest(switch=switch):
                game, out = route(StateGame(**switch))
                self.assertTrue(out['route_ok']); self.assertEqual(out['soft_failed'], [])
                self.assertEqual((out['findings']['damage_registers'], out['findings']['hit_refusal']), (registers, refusal))
                self.assertEqual(game.sent[-2:], END)
        self.assertEqual((out['findings']['boss_moved_m'], out['findings']['ai_fields_changed'], out['findings']['porter_hurt']), (0, False, False))
        for state in ('refused', 'null'):   # the mod answers but has no readout: asked on, nothing known, nothing failed
            with self.subTest(state=state):
                game, out = route(StateGame(state=state))
                self.assertTrue(out['route_ok']); self.assertTrue(out['bossstate']['supported'])
                self.assertEqual([r['bossstate'] for r in out['observe']], [None] * 3)
                f = out['findings']
                self.assertEqual((f['bossstate_readouts'], f['boss_moved_m'], f['ai_fields_changed'], f['porter_hurt']), (0, None, None, None))
                self.assertIn('bosshit 5', game.sent)   # the hit is the mod's to refuse
        self.assertEqual(route(StateGame(state='refused'))[1]['bossstate']['refused'], 'no settled loaded world')
        game, out = route(FAR_HIT=0)
        self.assertEqual(game.sent, HEAD + WATCH + END); self.assertIsNone(out['findings']['damage_registers']); self.assertNotIn('hit', out['bossstate'])

    def test_a_fault_record_after_the_hit_fails_the_stage_and_the_end_still_runs(self):
        game, out = route(StateGame(fault_after_hit=True))
        self.assertEqual((out['route_failed'], out['route_ok']), ('roomexit-observe', False))
        self.assertIn('roomexit-observe.ok_no_fault_record', out['soft_failed'])
        self.assertTrue(all(r['fault_records'] is False for r in out['observe']))   # the samples were clean: the hit's own check caught it
        self.assertEqual(game.sent[-2:], END); self.assertTrue(out['log_tail'])
        game, out = route(StateGame(faults=True))   # as before: a fault during the watch
        self.assertEqual(out['route_failed'], 'roomexit-observe'); self.assertEqual(game.sent[-2:], END)
        game, out = route(StateGame(alive=False))
        self.assertEqual(out['route_failed'], 'roomexit-world'); self.assertNotIn('bossstate', game.sent)

    def test_the_porter_is_moved_near_the_boss_only_when_asked(self):
        game, out = route(FAR_NEAR_M=20.0)
        near = out['bossstate']['near']
        x = near['boss'][0]
        self.assertEqual((near['moved'], near['at'], near['metres']), (True, [round(x - 20, 1), 20.0, 30.0], 20.0))   # 20 m from the actor, on the porter's side
        self.assertEqual(game.sent[len(HEAD):len(HEAD) + 4], ['bossstate', 'bossstate', 'bossstate', f'goto {x - 20:g} 20 30'])   # after the first sample
        self.assertTrue(out['route_ok']); self.assertEqual(game.sent[-2:], END)
        game = StateGame(); game.at = (139.0, 20.0, 30.0)
        game, out = route(game, FAR_NEAR_M=20.0)
        self.assertFalse(out['bossstate']['near']['moved']); self.assertNotIn('goto', ' '.join(game.sent))   # near enough already
        game, out = route(StateGame(state='refused'), FAR_NEAR_M=20.0)
        self.assertEqual(out['bossstate']['near'], dict(moved=False, why='no boss actor position or no porter place read')); self.assertTrue(out['route_ok'])


class Kill(unittest.TestCase):
    KILL = ['bossstate', 'bosshit 25'] * 4   # 95 -> 70 -> 45 -> 20 -> the floor (0.05 percent)

    def test_hits_to_the_floor_and_a_fight_the_game_ends_is_not_ended_again(self):
        game, out = route(FAR_KILL=True)
        kill = out['bossstate']['kill']
        self.assertEqual(game.sent[:len(HEAD + WATCH + HIT)], HEAD + WATCH + HIT)   # the test hit first, as without the kill
        tail = game.sent[len(HEAD + WATCH + HIT):]
        self.assertEqual(tail[:8], self.KILL[:8])
        self.assertEqual([h['mod_life'][1] for h in kill['hits']], [700.0, 450.0, 200.0, .5])
        self.assertEqual([h['life_after'] for h in kill['hits']], [[700.0, FULL], [450.0, FULL], [200.0, FULL], None])   # the actor gone with the last one
        self.assertEqual(tail[:8], self.KILL[:8]); self.assertEqual(game.sent.count('bosshit 25'), 4)
        self.assertTrue(kill['floor']); self.assertEqual((kill['ended'], kill['record_inactive']), (True, True))
        self.assertEqual((out['findings']['kill_ends_fight'], out['findings']['kill_floor'], out['findings']['damage_registers']), (True, True, True))
        self.assertNotIn('catcherat_end 101', game.sent); self.assertEqual(game.sent[-1], 'catcherfar_drop 0')   # nothing left to end
        self.assertEqual(out['end'], []); self.assertIn('BOSSES_FAR_KILL', out['end_skipped'])
        end = step(out, 'roomexit-end')
        self.assertTrue(end['ok']); self.assertEqual(end['end_skipped'], out['end_skipped']); self.assertTrue(out['route_ok'])
        self.assertEqual(kill['samples'][0]['fight_active'], False); self.assertEqual(kill['picture'], 'arenakeep-33-roomexit-kill')

    def test_a_boss_that_stays_at_the_floor_is_ended_by_the_route(self):
        game, out = route(StateGame(kill_ends=False), FAR_KILL=True, FAR_KILL_WAIT=10)
        kill = out['bossstate']['kill']
        self.assertEqual((kill['floor'], kill['ended'], kill['record_inactive']), (True, False, False))
        self.assertEqual([r['at_s'] for r in kill['samples']], [0, 5, 10]); self.assertTrue(all(r['fight_active'] for r in kill['samples']))
        self.assertIs(out['findings']['kill_ends_fight'], False)
        self.assertEqual(game.sent[-2:], END); self.assertNotIn('end_skipped', out); self.assertTrue(out['route_ok'])

    def test_a_refused_hit_stops_the_sequence_and_what_is_unread_is_unknown(self):
        game, out = route(StateGame(hit='refused'), FAR_KILL=True, FAR_KILL_WAIT=5)
        kill = out['bossstate']['kill']
        self.assertEqual((len(kill['hits']), kill['floor'], kill['ended']), (1, False, False))
        self.assertEqual(game.sent.count('bosshit 25'), 1); self.assertEqual(game.sent[-2:], END); self.assertTrue(out['route_ok'])
        game = StateGame(); original = game.now
        game.now = lambda: dict(original(), records_known=False) if game.life < 10 else original()   # the records unread at the end
        game, out = route(game, FAR_KILL=True, FAR_KILL_WAIT=5)
        self.assertIsNone(out['findings']['kill_ends_fight']); self.assertEqual(game.sent[-2:], END)   # unknown: the route ends it itself

    def test_a_fight_the_game_ended_unseen_needs_no_release(self):
        # (whale, storyload): after a kill hit the game was on its own end screen, `bossstate` and the next
        # `bosshit` were refused (nothing read), the end was asked and the mod counted no active record.
        game, out = route(StateGame(end_counts=True, kill_ends=False, game_over_at=70), FAR_KILL=True, FAR_KILL_WAIT=10)
        kill = out['bossstate']['kill']
        self.assertEqual([h['refused'] for h in kill['hits']], [None, 'no settled loaded world'])
        self.assertEqual((kill['ended'], kill['record_inactive'], kill['floor']), (None, None, False))   # the watch itself read nothing
        self.assertEqual(game.sent[-2:], END)
        self.assertEqual(out['end'], ['SPAWN catcherat_end before: 0 record(s), 0 active, 0 cleared sphere(s)',
                                      'SPAWN catcherat_end release refused: the fight made here (catcher 0xe001) has no active record'])
        end = step(out, 'roomexit-end')
        self.assertIs(end['ended_by_the_game'], True); self.assertIs(out['ended_by_the_game'], True)
        self.assertEqual(end['records_before_end'], dict(records=0, active=0))
        self.assertEqual((end['ok_end_sent'], end['ok_far_dropped'], end['ok']), (True, True, True)); self.assertTrue(out['route_ok'])
        self.assertIs(out['findings']['kill_ends_fight'], True)                       # it was null
        self.assertIs(step(out, 'roomexit-observe')['findings']['kill_ends_fight'], True)   # the stage's record says the same
        self.assertEqual((out['findings']['kill_end_counted'], out['findings']['kill_game_over']), (dict(records=0, active=0), True))

    def test_a_fight_the_game_ended_still_fails_when_the_drop_does(self):
        game, out = route(StateGame(end_counts=True, kill_ends=False, game_over_at=70, drop=False), FAR_KILL=True, FAR_KILL_WAIT=5)
        end = step(out, 'roomexit-end')
        self.assertEqual((end['ended_by_the_game'], end['ok_end_sent'], end['ok_far_dropped'], end['ok']), (True, True, False, False))
        self.assertEqual((out['route_failed'], out['route_ok']), ('roomexit-end', False)); self.assertEqual(game.sent.count('catcherfar_drop 0'), 4)

    def test_a_record_still_active_after_the_kill_is_released_and_says_the_kill_ends_nothing(self):
        # (titan): alive at the health floor, its record active for the whole watch, the route's release verified.
        game, out = route(StateGame(end_counts=True, kill_ends=False), FAR_KILL=True, FAR_KILL_WAIT=10)
        end = step(out, 'roomexit-end')
        self.assertIs(end['ended_by_the_game'], False); self.assertEqual(end['records_before_end'], dict(records=1, active=1))
        self.assertTrue(any('release verified' in l for l in out['end'])); self.assertTrue(end['ok']); self.assertTrue(out['route_ok'])
        self.assertIs(out['findings']['kill_ends_fight'], False); self.assertIs(out['findings']['kill_game_over'], False)
        # The watch's records unread at the end (it said unknown): the end's own count of an active record says False.
        game = StateGame(end_counts=True, kill_ends=False); original = game.now
        game.now = lambda: dict(original(), records_known=False) if game.life < 10 else original()
        game, out = route(game, FAR_KILL=True, FAR_KILL_WAIT=5)
        self.assertIsNone(out['bossstate']['kill']['ended']); self.assertIs(out['findings']['kill_ends_fight'], False)
        self.assertIs(step(out, 'roomexit-end')['ended_by_the_game'], False); self.assertTrue(out['route_ok'])

    def test_the_end_the_watch_saw_is_ended_by_the_game_too(self):
        game, out = route(StateGame(end_counts=True), FAR_KILL=True)   # record inactive and actor gone in the watch: no end asked
        end = step(out, 'roomexit-end')
        self.assertNotIn('catcherat_end 101', game.sent); self.assertIs(end['ended_by_the_game'], True); self.assertIsNone(end['records_before_end'])
        self.assertIs(out['findings']['kill_ends_fight'], True); self.assertTrue(out['route_ok'])

    def test_the_kill_is_off_unless_asked(self):
        source = (Path(__file__).resolve().parents[1] / 'kit' / 'bosses_smoke.py').read_text()
        self.assertIn("FAR_KILL = os.environ.get('BOSSES_FAR_KILL') == '1'", source)
        self.assertIn("FAR_NEAR_M = float(os.environ.get('BOSSES_FAR_NEAR_M', '0'))", source)
        self.assertEqual(source.count('if fight_left: out['), 1); self.assertEqual(source.count('fight_left = True'), 1)
        game, out = route()
        self.assertNotIn('bosshit 25', game.sent); self.assertIsNone(out['findings']['kill_ends_fight'])


if __name__ == '__main__':
    unittest.main()
