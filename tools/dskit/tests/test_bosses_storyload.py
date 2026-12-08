"""Offline coverage for the bosses smoke's BOSSES_ARENAKEEP_ROUTE=storyload (a world save loaded with the titan's arena
held, then the room-exit route's restore and far fight): its plan and seeded saves, the readers of the mod's lines, the
order of its commands against a fake game on each way to the load (the title's Load Game, `roomload` from the room,
`roomexit` then `puppet.story load`), the fallbacks, and how a failed stage ends; the known world save both world
routes load (which file, its row in Load Game's list, a file the game calls corrupted), the porter-on-the-ground check
after the load and after a goto, and a load the game refuses."""
import json
import os
from pathlib import Path
import re
import sys
import tempfile
import unittest
import smoketestenv  # noqa: F401  (a temporary DSKIT_CONFIG, before any kit module)

from test_bosses_roomexit import ACCEPTED, ENV, FAR, KEPT, REPLAY, ROOM, SOURCE, WORLD, Game, dry, scope

LOADING = 'UI state: loading flags=Loading+SystemPause page=7:ui_loading_screen_menu_view phase=2 layers=4/0 world=1'
ASKED = "ROOMLOAD asked: the game's own load of type 2 slot 12 (the pause menu's request 0x3668f00); a loading screen follows only if the game takes it; after: readable=1"
HELD_SET = 'SPAWN held set after world change 2 (a load): 1 kept, 3 of 3 held arena object(s) the same objects with references'
PLACE = (1052.25, 410.97, 143.63)   # manualsave0: where the jobs smokes' save stands
TAIL = ['muleat 1', 'muleat 1', 'roomexit_state', 'catcherkept', 'arenarestore', 'catcherkept', 'muleat 1', 'catcherfar 140 20 30 3',
        'bossstate', 'catcherat_end 101', 'catcherfar_drop 0']   # `bossstate` asked once (an older mod here: unanswered)
OWN = ['storyload-landed', 'storyload-room-settled', 'storyload-request', 'roomexit-world', 'roomexit-fact12-zero', 'storyload-standing',
       'storyload-ground', 'storyload-holds']


def checkpoint(folder, when, body=1000, damage=0, uid='steam_76561190000000000', old=False):
    """A checkpoint.dat as the kit's re-sign leaves one: the plain header with its ModificationTime, then the encrypted
    block whose body ends in the 6-byte period (BODY bytes of it; DAMAGE: that many last bytes wrong; OLD: encrypted as
    dsresign did before its trailing bytes were fixed)."""
    import dsresign, struct
    plain = bytearray(struct.pack('<II', dsresign.MAGIC, 0x1234abcd) + struct.pack('<I', len(uid)) + uid.encode() + bytes.fromhex('0c0607ffff00') * 200)[:12 + len(uid) + body]
    for i in range(damage): plain[-1 - i] ^= 0x5a
    (dsresign.xor_before_fix if old else dsresign.xor)(plain)
    meta = f'[Slot]\r\nTitle = x\r\nModificationTime                = {when}\r\n'.encode()
    Path(folder).mkdir(parents=True); (Path(folder) / 'checkpoint.dat').write_bytes(dsresign.join((meta, [len(meta), 0, len(plain)]), plain))
SHARED = ['roomexit-restore', 'roomexit-holds', 'roomexit-catcherfar', 'roomexit-observe', 'roomexit-end']


class LoadGame(Game):
    """The fake game with a save load: `roomload` and `puppet.story load` start a loading screen when taken."""
    def __init__(self, **switch):
        extra = dict(roomload=[ASKED], taken=True, story=2, story_taken=True, falling=False, lost=False, facts=(0, 0))
        extra.update(switch)
        super().__init__(**extra)
        self.loading = 0; self.places = 0
        if self.where == 'world': self.write(HELD_SET)   # the title's load: the mod saw the new world

    def ui(self, slot):
        if self.loading: self.loading -= 1; return LOADING
        return super().ui(slot)

    def load(self):
        self.loading = 3; self.where = 'world'
        self.write(REPLAY.format(*self.switch['facts']), HELD_SET)

    def cargo(self, *words):
        mark = len(self.text); verb = words[0]; s = self.switch
        if verb == 'roomload':
            self.sent.append(' '.join(map(str, words)))
            self.write('ROOMLOAD preflight: busy, replay 0, armed 0, arena listed 0', *s['roomload'])
            if s['roomload'] == [ASKED] and s['taken']: self.load()
        elif verb == 'load':   # puppet.story load N
            self.sent.append(' '.join(map(str, words)))
            if s['story'] is None: self.write('STORY test: load not asked (not in the world)')
            else:
                self.write('STORY test: asking the game to load type 2 slot 12; before: readable=1', f'STORY test: load result {s["story"]} (0 not asked, 1 the game does not list that save, 2 asked); after: readable=1')
                if s['story'] == 2 and s['story_taken'] and self.where == 'world': self.load()
        elif verb == 'roomexit_state':
            self.sent.append(verb); self.write('ROOMEXIT state: flow room mode 0', 'ROOMEXIT state: porter room/terminal flag (entity+0x322) 0x0')
        elif verb == 'muleat' and s['falling']:
            self.sent.append(' '.join(map(str, words))); self.places += 1
            self.write(f'MULEPOS test: 0 MULEs, porter at 100,20,{500 - 40 * self.places}')
        elif verb == 'muleat' and s.get('stands'):   # where the loaded save (or the last goto) put him
            self.sent.append(' '.join(map(str, words)))
            self.write('MULEPOS test: 0 MULEs, porter at ' + ','.join(f'{v:g}' for v in getattr(self, 'at', s['stands'])))
        elif verb == 'goto':
            self.sent.append(' '.join(map(str, words))); self.gotos = getattr(self, 'gotos', 0) + 1
            x, y, z = map(float, words[1:4])
            hang = s.get('hang', 0)   # that many gotos leave him in the air over the place (418 m up, standing still)
            if s.get('goto', 'done') == 'done': self.at = (x, y, z + 418) if self.gotos <= hang else (x + .02, y + .04, z - 16.1)
            self.write(f"RIDE goto {s.get('goto', 'done')}")
        elif verb == 'state': self.write(self.ui(0))   # puppet.ui state (the goto's retry waits for a playable world)
        elif verb == 'catcherkept' and s['lost']:
            self.sent.append(verb)
            self.write(*KEPT[:3], 'SPAWN arena held scene 0x40: vtable changed (freed or reused)', *KEPT[4:])
        else: return super().cargo(*words)
        return self.text[mark:]


def route(via='title', near=None, at=None, where_landed=None, quit=None, **switch):
    game = LoadGame(**switch)
    s = scope(game, STORYLOAD_SAVE='quicksave12', STORYLOAD_VIA=via, STORYLOAD_TAKEN=45, STORYLOAD_NEAR=near, STORYLOAD_AT=at)
    out = dict(steps=[], soft_failed=[], **(dict(quit=quit) if quit else {}))
    if where_landed: game.where = where_landed
    lines = lambda text: re.findall(r'^SPAWN [^\n]*', text, re.M)
    def command(*words, wait=5, until_text=None): return game.cargo(*words)
    s['storyload_route'](out, 3, '33', game.where, command, lines, game.record(out), lambda label: None)
    json.dumps(out)
    return game, out


def steps(out): return [r['step'] for r in out['route_steps']]


class Plan(unittest.TestCase):
    ROUTE = dict(BOSSES_ARENAKEEP_ROUTE='storyload', **ENV)

    def test_the_route_is_named_stage_by_stage_with_its_saves(self):
        plan = dry(**self.ROUTE)
        keep = plan['arenakeep']; r = keep['storyload']
        self.assertEqual((keep['route'], keep['command']), ('storyload', 'arenakeep 1'))
        self.assertEqual([s['step'] for s in r['stages']], OWN + SHARED + ['drop'])
        # The jobs smokes' own save (manualsave0 of the `full` baseline), its place, open ground for the fight.
        self.assertEqual((r['save'], r['number'], r['via'], r['seeded']), ('manualsave0', 100, 'title', ['autosave6', 'manualsave0']))
        self.assertEqual((r['title_row'], r['list_keys'], r['taken_s'], r['near'], r['observe_s'], r['ahead_m']),
                         (2, ['tap UP', 'wait 700'], 45, list(PLACE), 60, 40))
        self.assertEqual((r['at'], r['ground']), ([1145.0, 295.0, 165.0], dict(tol_m=30.0, radius_m=15.0, wait_s=20, hop_m=0.0)))
        self.assertIn('unread', r['list_order']); self.assertIsNone(r['save_file'])   # this test brings no save files
        self.assertEqual(r['commands'][-6:], ['catcherfar X Y Z T', 'catcherat_end 107', 'catcherfar_drop 0', 'arenadrop', 'catcherfar_drop 1', 'catcherkept'])
        # The save's place, open ground, then the held set, read before the restore.
        self.assertEqual(r['commands'][:8], ['muleat 1', 'muleat 1', 'roomexit_state', 'puppet.ride goto 1145 295 165', 'muleat 1', 'muleat 1', 'catcherkept', 'arenarestore'])
        other = dry(BOSSES_STORYLOAD_SAVE='quicksave12', **self.ROUTE)['arenakeep']['storyload']   # a save with no known place: as it was
        self.assertEqual((other['near'], other['at'], other['commands'][:5]), (None, None, ['muleat 1', 'muleat 1', 'roomexit_state', 'catcherkept', 'arenarestore']))
        moved = dry(BOSSES_STORYLOAD_AT='none', BOSSES_STORYLOAD_NEAR='none', BOSSES_GROUND_TOL='50', **self.ROUTE)['arenakeep']['storyload']
        self.assertEqual((moved['near'], moved['at'], moved['ground']['tol_m']), (None, None, 50.0))
        self.assertEqual(r['pass_requires'], ['arenakeep_storyload']); self.assertFalse(r['live_verified'])
        self.assertNotIn('roomexit', keep)
        room = dry(BOSSES_STORYLOAD_VIA='room', BOSSES_STORYLOAD_SAVE='manualsave12', BOSSES_ROOMEXIT_END='101', BOSSES_STORYLOAD_NEAR='10,20,30,80', **self.ROUTE)['arenakeep']['storyload']
        self.assertEqual((room['commands'][0], room['number'], room['near']), ('roomload 112', 112, [10.0, 20.0, 30.0, 80.0]))
        self.assertIn('catcherat_end 101', room['commands'])
        world = dry(BOSSES_STORYLOAD_VIA='world', BOSSES_STORYLOAD_SAVE='autosave5', **self.ROUTE)['arenakeep']['storyload']
        self.assertEqual(world['commands'][:2], ['roomexit', 'puppet.story load 405'])

    def test_bad_options_are_refused_and_other_routes_are_untouched(self):
        for bad in (dict(BOSSES_STORYLOAD_SAVE='autosave6'), dict(BOSSES_STORYLOAD_SAVE='quicksave23'), dict(BOSSES_STORYLOAD_SAVE='save1'),
                    dict(BOSSES_STORYLOAD_VIA='menu'), dict(BOSSES_STORYLOAD_TITLE_ROW='9'), dict(BOSSES_STORYLOAD_NEAR='1,2'),
                    dict(BOSSES_STORYLOAD_AT='1,2'), dict(BOSSES_GROUND_TOL='0'), dict(BOSSES_GROUND_HOP_M='-1')):
            with self.assertRaises(AssertionError, msg=bad): dry(**bad, **self.ROUTE)
        for other in (dict(), dict(BOSSES_ARENAKEEP_ROUTE='roomexit')):
            plan = dry(**other, **ENV)
            self.assertNotIn('storyload', plan['arenakeep'])
        self.assertIn('catcherat_end 101', dry(BOSSES_ARENAKEEP_ROUTE='roomexit', **ENV)['arenakeep']['roomexit']['commands'])

    def test_the_slot_is_seeded_with_both_saves_on_this_route_only(self):
        s = scope(None, MAP=True, ARENAKEEP=True, STORYLOAD=True, WARWORLD_LOAD=False, STORYLOAD_SAVE='quicksave12')
        tree = __import__('ast').parse(SOURCE)
        for node in tree.body:
            if getattr(node, 'name', '') == 'seeded_saves': exec(compile(__import__('ast').Module([node], []), 'bosses', 'exec'), s)
        self.assertEqual(s['seeded_saves']('autosave6'), 'autosave6,quicksave12')
        s['STORYLOAD'] = False; self.assertEqual(s['seeded_saves']('autosave6'), 'autosave6')
        s.update(ARENAKEEP=False, WARWORLD_LOAD=True); self.assertEqual(s['seeded_saves']('autosave6'), 'autosave6,quicksave12')   # the open-world warriors
        self.assertIn("'full', '--only', seeded_saves(save)]", SOURCE)
        savebase = (__import__('pathlib').Path(__file__).resolve().parents[1] / 'kit' / 'savebase.py').read_text()
        self.assertIn("n in only.split(',')", savebase)
        part = SOURCE[SOURCE.index('def arena_keep'):SOURCE.index('def spawn_far')]
        self.assertLess(part.index("record('destination'"), part.index('if STORYLOAD:   # a world save'))
        self.assertLess(part.index('if STORYLOAD:   # a world save'), part.index('time.sleep(30)'))
        self.assertIn('if ARENAKEEP and STORYLOAD:', SOURCE)


class Readers(unittest.TestCase):
    def setUp(self): self.s = scope(None)

    def test_save_numbers(self):
        n = self.s['save_number']
        self.assertEqual([n(x) for x in ('autosave6', 'quicksave12', 'manualsave0', 'quicksave22')], [406, 212, 100, 222])
        for bad in ('autosave23', 'save1', '', None, 'autosave', 'checkpoint6'): self.assertIsNone(n(bad), bad)

    def test_loading_and_receipts(self):
        loading, room, story = self.s['loading_now'], self.s['roomload_receipt'], self.s['storyload_receipt']
        self.assertTrue(loading(LOADING)); self.assertTrue(loading('UI state: paused flags=Loading+SystemPause page=unknown world=1'))
        for state in (ROOM, WORLD, '', 'not ticking'): self.assertFalse(loading(state), state)
        ok = room('ROOMLOAD preflight: x\n' + ASKED + '\n')
        self.assertTrue(ok['asked'] and ok['answered']); self.assertEqual(len(ok['lines']), 2)
        for refusal in ('ROOMLOAD refused: PrivateRoom and StayPrivateRoom must be present now and next frame (in the world: puppet.story load)',
                        'ROOMLOAD refused: the game does not list the save of type 2 slot 12', 'ROOMLOAD unavailable: load request function differs'):
            r = room('ROOMLOAD preflight: x\n' + refusal + '\n')
            self.assertEqual((r['asked'], r['answered'], r['refused']), (False, True, refusal.split(': ', 1)[1]))
        self.assertFalse(room(ASKED + '\nROOMLOAD refused: x\n')['asked'])
        self.assertEqual(room('SPAWN x\n'), dict(lines=[], asked=False, refused=None, answered=False))
        self.assertTrue(story('STORY test: asking the game to load type 2 slot 12; before: x\nSTORY test: load result 2 (0 not asked); after: y\n')['asked'])
        listed = story('STORY test: load result 1 (0 not asked, 1 the game does not list that save, 2 asked); after: y\n')
        self.assertEqual((listed['asked'], listed['result'], listed['answered']), (False, 1, True))
        gate = story('STORY test: load not asked (not in the world)\n')
        self.assertTrue(gate['answered'] and not gate['asked'] and gate['refused'])
        self.assertFalse(story('SPAWN x\n')['answered'])

    def test_the_ground_verdict(self):
        verdict = self.s['ground_verdict']
        still = verdict([[100, 20, 30], [100.2, 20, 30.1]])
        self.assertEqual((still['still'], still['near'], still['level'], still['away_m'], still['grounded'], still['why']), (True, None, None, None, True, None))
        falling = verdict([[100, 20, 500], [100, 20, 460]])
        self.assertFalse(falling['still'] or falling['grounded']); self.assertIn('40 m between the last two reads', falling['why'])
        for reads in ([[100, 20, 30], None], [None, [100, 20, 30]], [[100, 20, 30]]):   # a missing read is not standing
            self.assertFalse(verdict(reads)['grounded'], reads)
        self.assertEqual(verdict([None, None])['why'], 'no place read (muleat 1 unanswered)')
        # The jobs smokes' goto: asked 1145,295,165, on the ground at 148.88.
        landed = verdict([[1145.02, 295.04, 148.88]] * 2, [1145, 295, 165], 15, 30)
        self.assertEqual((landed['near'], landed['level'], landed['grounded'], landed['away_m'], landed['height_m']), (True, True, True, 0.0, -16.1))
        # asked 1370,216,150, standing still at 568.043 over the mountains.
        hang = verdict([[1370.0, 216.0, 568.043]] * 2, [1370, 216, 150], 15, 30)
        self.assertEqual((hang['still'], hang['near'], hang['level'], hang['grounded']), (True, True, False, False))
        self.assertIn('hanging: 418 m above the asked height 150', hang['why'])
        self.assertIn('below the asked height', verdict([[10, 20, -90]] * 2, [10, 20, 30], 15, 30)['why'])
        away = verdict([[100, 20, 30]] * 2, list(PLACE), 60, 30)   # another save's world
        self.assertEqual((away['near'], away['grounded']), (False, False)); self.assertIn("another save's world", away['why'])
        self.assertTrue(verdict([[100, 20, 30]] * 2, [900, 20, 30], 1000, 30)['grounded'])
        json.dumps(hang)

    def test_the_ground_check_polls_until_he_stands_and_retries_a_goto_once(self):
        def run(at=None, move=False, **switch):
            game = LoadGame(where='world', **switch); s = scope(game, GROUND_WAIT=20)
            out = {}; return game, out, s['porter_ground'](out, at, goto=move)
        game, out, r = run(stands=PLACE, at=list(PLACE))   # after a load: no goto, two reads that agree
        self.assertEqual((game.sent, r['grounded'], r['attempts'], r['goto'], out['ground']['ground']['here']), (['muleat 1'] * 2, True, 1, None, list(PLACE)))
        game, out, r = run(falling=True)   # six reads at most
        self.assertEqual((game.sent, r['grounded']), (['muleat 1'] * 6, False))
        game, out, r = run(stands=PLACE, at=[1145, 295, 165], move=True)
        self.assertEqual((game.sent, r['grounded'], r['attempts'], r['goto']), (['goto 1145 295 165', 'muleat 1', 'muleat 1'], True, 1, dict(done=True, answers=['done'], legs=1)))
        self.assertEqual(r['here'], [1145.02, 295.04, 148.9])
        game, out, r = run(stands=PLACE, at=[1145, 295, 165], move=True, hang=1)   # hanging once: a wait, the goto again
        self.assertEqual((game.sent, r['grounded'], r['attempts']), (['goto 1145 295 165', 'muleat 1', 'muleat 1'] * 2, True, 2))
        self.assertIn('hanging: 418 m above', r['tries'][0]['why']); self.assertIsNone(r['tries'][1]['why'])
        self.assertGreaterEqual(game.clock.now, 20)
        game, out, r = run(stands=PLACE, at=[1145, 295, 165], move=True, hang=2)   # still hanging: the reason, no third goto
        self.assertEqual((game.sent.count('goto 1145 295 165'), r['grounded'], r['attempts']), (2, False, 2)); self.assertIn('hanging', r['why'])
        game, out, r = run(stands=PLACE, at=[1145, 295, 165], move=True, goto='refused')
        self.assertFalse(r['grounded']); self.assertIn('the goto was not made: refused', r['why']); self.assertNotIn('muleat 1', game.sent)
        game = LoadGame(where='world', stands=PLACE); s = scope(game, GROUND_HOP=50.0)   # legs of at most 50 m (about 148 m away)
        r = s['porter_ground']({}, [1145, 295, 165], goto=True)
        self.assertEqual((r['goto']['legs'], [w for w in game.sent if w.startswith('goto')][-1], r['grounded']), (3, 'goto 1145 295 165', True))

    def test_the_list_row_is_counted_from_the_end_by_the_saves_own_dates(self):
        ups = self.s['list_ups']
        times = dict(autosave6=63800000200000000, manualsave0=63800000000000000, quicksave12=63800000100000000, autosave9=63800000300000000).get
        self.assertEqual(ups('manualsave0', ['autosave6'], times)[0], 1)   # the oldest seeded save: the last row
        self.assertEqual(ups('quicksave12', ['autosave6'], times)[0], 1)
        self.assertEqual(ups('autosave6', ['manualsave0', 'quicksave12'], times), (3, '2 seeded save(s) older than autosave6 (manualsave0, quicksave12)'))
        self.assertEqual(ups('autosave9', ['autosave6'], times)[0], 2)
        count, how = ups('manualsave0', ['autosave6'], lambda folder: None)
        self.assertEqual(count, 1); self.assertIn('unread', how)
        with tempfile.TemporaryDirectory() as tmp:
            checkpoint(f'{tmp}/autosave6', 300); checkpoint(f'{tmp}/manualsave0', 100); checkpoint(f'{tmp}/quicksave3', 200, damage=3)
            checkpoint(f'{tmp}/quicksave4', 400)
            s = scope(None, os=os, BASELINE_DIR=tmp)
            self.assertEqual([s['save_time'](f) for f in ('autosave6', 'manualsave0', 'missing')], [300, 100, None])
            plan = dry(BOSSES_BASELINE_DIR=tmp, **Plan.ROUTE)['arenakeep']['storyload']
            self.assertEqual((plan['list_keys'], plan['save_file']['loadable'], plan['save_file']['garbage']), (['tap UP', 'wait 700'], True, 0))
            self.assertIn('the last row', plan['list_order'])
            # A file the game calls corrupted is refused before any launch; so is a world save newer than the room save.
            for bad, said in (('quicksave3', 'Save data is corrupted'), ('quicksave4', 'not older than the room save')):
                with self.assertRaises(AssertionError) as e: dry(BOSSES_BASELINE_DIR=tmp, BOSSES_STORYLOAD_SAVE=bad, **Plan.ROUTE)
                self.assertIn(said, str(e.exception))
            asked = dry(BOSSES_BASELINE_DIR=tmp, BOSSES_STORYLOAD_SAVE='quicksave3', BOSSES_SAVE_CHECK='0', **Plan.ROUTE)['arenakeep']['storyload']
            self.assertEqual((asked['save_file']['loadable'], asked['save_file']['garbage']), (False, 3))
            self.assertIn('3 trailing byte(s) damaged', asked['save_file']['why'])

    def test_the_re_sign_damage_is_read_from_the_file(self):
        import dsresign
        with tempfile.TemporaryDirectory() as tmp:
            # body sizes: the encrypted bytes after the 8-byte head are 4 + 23 + body
            for name, body, damage, expect in (('whole', 1002, 0, (0, False, True)), ('garbage', 1002, 6, (6, False, False)),
                                               ('misaligned', 1010, 0, (0, True, False)), ('no_tail', 1005, 0, (0, False, True)),
                                               ('second_half', 1010, 0, (0, False, True))):   # the same size, written right
                checkpoint(f'{tmp}/{name}', 1, body=body, damage=damage, old=name == 'misaligned')
                r = dsresign.tail_report(Path(f'{tmp}/{name}/checkpoint.dat').read_bytes())
                self.assertEqual((r['garbage'], r['misaligned'], r['loadable']), expect, (name, r))
                self.assertEqual(r['why'] is None, r['loadable'], name)

    def test_the_title_steps_are_load_game_the_list_row_and_enter(self):
        seen = []
        s = scope(None, STORYLOAD_TITLE_ROW=1, STORYLOAD_LIST=['tap UP', 'wait 700'], STORYLOAD_SAVE='quicksave12', log=lambda slot: 'x' * 7,
                  room_step=lambda slot, route, name, keys, what: seen.append((name, keys)) or 'ui')
        route = {}; s['storyload_title'](route, '33')
        self.assertEqual(seen, [('arenakeep-33-title-load', ['wait 2000', 'tap DOWN', 'wait 700', 'tap ENTER', 'wait 3000']),
                                ('arenakeep-33-title-list', ['tap UP', 'wait 700', 'wait 800']), ('arenakeep-33-title-pick', ['tap ENTER', 'wait 2500'])])
        self.assertTrue(route['storyload_title']); self.assertEqual((route['storyload_prefix'], route['storyload_mark']), ('arenakeep-33', 7))
        del seen[:]; s['storyload_title']({}, '36', 'warriors-36')   # the open-world warriors share it
        self.assertEqual([n for n, _ in seen], ['warriors-36-title-load', 'warriors-36-title-list', 'warriors-36-title-pick'])
        self.assertIn("storyload_title(route, code, f'{tag}-{code}')", SOURCE)   # tag: warriors, or higgs on the Higgs probe

    def test_after_the_pick_a_title_screen_again_is_a_refused_load(self):
        seen, pads = [], []
        s = scope(None, STORYLOAD_SAVE='quicksave12', pad_done=lambda slot, lines: pads.append(lines),
                  room_step=lambda slot, route, name, keys, what: seen.append(name) or 'ui')
        picked = s['storyload_picked']
        title = 'UI state: unknown flags=unknown page=8:ui_title_menu_view phase=2 layers=4/0 world=0 item=unknown'
        dialog = 'UI state: frontend flags=- next=Loading+SystemPause page=7:ui_loading_screen_menu_view phase=2 layers=4/4 world=0 item=unknown'   #
        self.assertIsNone(picked({}, title)); self.assertIsNone(picked({}, dialog)); self.assertEqual((seen, pads), ([], []))   # every other route: nothing
        route = dict(storyload_title=True, storyload_prefix='arenakeep-33')
        self.assertEqual(picked(route, dialog), 'loading'); self.assertEqual(picked(route, dialog), 'loading')
        self.assertEqual(seen, ['arenakeep-33-title-loading'])   # pictured once: the dialog shows there
        self.assertEqual(pads, [['tap ENTER', 'wait 1500', 'resume', 'wait 1000']] * 2)   # the dialog's OK, then Resume Game
        self.assertEqual(picked(route, WORLD), 'playing'); self.assertNotIn('load_refused', route)
        self.assertEqual(picked(route, title), 'refused')
        self.assertEqual(seen[-1], 'arenakeep-33-title-refused'); self.assertIn('did not load quicksave12', route['load_refused'])
        self.assertIn('Save data is corrupted', route['load_refused'])
        part = SOURCE[SOURCE.index('def arena_keep'):SOURCE.index('def spawn_far')]
        self.assertIn("if STORYLOAD and (out.get('quit') or {}).get('load_refused'): where = 'refused'", part)
        for body in (part, SOURCE[SOURCE.index('def warriors_leave'):SOURCE.index('def warriors_arrive')]):
            self.assertLess(body.index('picked = storyload_picked(route, state)'), body.index('if controllable(state) and'))
            self.assertIn("if picked == 'refused': break", body)
        part = SOURCE[SOURCE.index('def arena_keep'):SOURCE.index('def spawn_far')]
        self.assertIn("if STORYLOAD and STORYLOAD_VIA == 'title' and titles == 0:", part)   # once; a second title screen takes the first row


class Route(unittest.TestCase):
    def whole(self, game, out, sent, via, own):
        self.assertEqual(game.sent, sent)
        self.assertEqual([(r['step'], r['ok']) for r in out['route_steps'] if r['ok'] is not None], [(s, True) for s in own + SHARED if s != 'storyload-ground'])   # no BOSSES_STORYLOAD_AT here: skipped
        self.assertTrue(out['route_ok']); self.assertNotIn('route_failed', out); self.assertEqual(out['storyload_via'], via)
        by = {s['step']: s for s in out['steps']}
        self.assertEqual(by['storyload-standing']['places'], [[100.0, 20.0, 30.0]] * 2)
        self.assertEqual(by['storyload-standing']['held_set'], [HELD_SET])
        self.assertEqual((by['storyload-holds']['held_count'], by['storyload-holds']['objects_same']), (3, True))
        self.assertLess(game.sent.index('catcherkept'), game.sent.index('arenarestore'))   # the held set first, nothing listed before it

    def test_the_titles_load_landed_in_the_world(self):
        game, out = route(where='world')
        self.whole(game, out, TAIL, 'title', ['storyload-landed', 'roomexit-world', 'roomexit-fact12-zero', 'storyload-standing', 'storyload-holds'])

    def test_facts_unread_after_a_load_count_as_no_replay(self):
        game = LoadGame(where='world'); game.text = REPLAY.format(-1, -1) + '\n'
        s = scope(game, STORYLOAD_SAVE='quicksave12', STORYLOAD_VIA='title', STORYLOAD_TAKEN=45, STORYLOAD_NEAR=None)
        out = dict(steps=[], soft_failed=[])
        s['storyload_route'](out, 3, '33', 'world', lambda *w, **k: game.cargo(*w), lambda text: re.findall(r'^SPAWN [^\n]*', text, re.M), game.record(out), None)
        self.assertTrue(out['route_ok'], out.get('route_failed'))

    def test_the_room_asks_the_load_itself(self):
        game, out = route()   # the title way landed in the room: it goes on as `room`
        self.whole(game, out, ['roomload 212'] + TAIL, 'room', OWN)
        self.assertIn(ASKED, {s['step']: s for s in out['steps']}['storyload-request']['lines'])
        self.assertTrue(any('resume' in pad for pad in game.pads))   # the loading screen's Resume Game

    def test_a_room_load_refused_or_not_taken_goes_through_the_room_exit(self):
        own = OWN[:2] + ['roomexit-room-settled', 'roomexit-request', 'roomexit-world', 'roomexit-fact12-zero'] + OWN[2:]
        for switch in (dict(roomload=['ROOMLOAD refused: the save system is unread or busy (a save or a load is under way), or no game runs']), dict(taken=False)):
            with self.subTest(switch=switch):
                game, out = route(**switch)
                self.whole(game, out, ['roomload 212', 'roomexit', 'load 212'] + TAIL, 'world', own)
                self.assertFalse(out['roomload']['taken']); self.assertTrue(out['storyload']['taken'])

    def test_the_world_way_never_asks_the_room(self):
        game, out = route(via='world')
        self.assertEqual(game.sent, ['roomexit', 'load 212'] + TAIL); self.assertTrue(out['route_ok'])
        self.assertNotIn('roomload', out)

    def test_no_load_taken_lists_nothing(self):
        for switch in (dict(taken=False, story_taken=False), dict(taken=False, story=1), dict(taken=False, story=None)):
            with self.subTest(switch=switch):
                game, out = route(**switch)
                self.assertEqual((out['route_failed'], out['route_ok']), ('storyload-request', False))
                self.assertEqual(game.sent, ['roomload 212', 'roomexit', 'load 212'])
                self.assertTrue(out['log_tail']); self.assertIn('failed', out['blocked'])
        game, out = route(taken=False, roomexit=['ROOMEXIT refused: needs puppet_probe'])
        self.assertEqual((out['route_failed'], game.sent), ('roomexit-request', ['roomload 212', 'roomexit']))

    def test_each_failed_stage_stops_before_anything_is_listed(self):
        cases = ((dict(settled=False), 'storyload-room-settled', []),
                 (dict(falling=True), 'storyload-standing', ['roomload 212'] + ['muleat 1'] * 6 + ['roomexit_state']),
                 (dict(lost=True), 'storyload-holds', ['roomload 212', 'muleat 1', 'muleat 1', 'roomexit_state', 'catcherkept']),
                 (dict(alive=False), 'roomexit-world', ['roomload 212']),
                 (dict(facts=(1, 0)), 'roomexit-fact12-zero', ['roomload 212']))
        for switch, failed, sent in cases:
            with self.subTest(switch=switch):
                game, out = route(**switch)
                self.assertEqual((out['route_failed'], out['route_ok'], game.sent), (failed, False, sent))
                self.assertNotIn('arenarestore', game.sent); self.assertTrue(out['log_tail'])
        game, out = route(near=[900, 20, 30])
        self.assertEqual(out['route_failed'], 'storyload-standing'); self.assertNotIn('arenarestore', game.sent)
        stand = {s['step']: s for s in out['steps']}['storyload-standing']
        self.assertIn("another save's world", stand['why']); self.assertFalse(stand['ok_near'])
        self.assertTrue(route(near=[110, 20, 30])[1]['route_ok'])
        game, out = route(near=[100, 20, 500])   # at the place on the map, 470 m under its height
        self.assertEqual(out['route_failed'], 'storyload-standing'); self.assertIn('below the asked height', out['storyload_standing']['why'])

    def test_the_known_save_is_checked_by_its_place_then_open_ground_before_anything_is_listed(self):
        game, out = route(where='world', near=list(PLACE), at=[1145.0, 295.0, 165.0], stands=PLACE)
        self.assertTrue(out['route_ok'], out.get('route_failed'))
        self.assertEqual(game.sent, ['muleat 1', 'muleat 1', 'roomexit_state', 'goto 1145 295 165', 'muleat 1', 'muleat 1', 'catcherkept', 'arenarestore',
                                     'catcherkept', 'muleat 1', 'catcherfar 1185 295 148.9 3', 'bossstate', 'catcherat_end 101', 'catcherfar_drop 0'])
        by = {s['step']: s for s in out['steps']}
        self.assertEqual((by['storyload-standing']['here'], by['storyload-standing']['near'], by['storyload-standing']['level']), (list(PLACE), True, True))
        ground = by['storyload-ground']
        self.assertEqual((ground['here'], ground['height_m'], ground['grounded'], ground['attempts'], ground['goto']['answers']),
                         ([1145.02, 295.04, 148.9], -16.1, True, 1, ['done']))
        self.assertEqual([r['step'] for r in out['route_steps'] if r['ok']][:5], ['storyload-landed', 'roomexit-world', 'roomexit-fact12-zero', 'storyload-standing', 'storyload-ground'])
        # Another save loaded (the porter is not at this save's place): the step fails, nothing is moved or listed.
        game, out = route(where='world', near=list(PLACE), at=[1145.0, 295.0, 165.0], stands=(100.0, 20.0, 30.0))
        self.assertEqual((out['route_failed'], game.sent), ('storyload-standing', ['muleat 1', 'muleat 1', 'roomexit_state']))
        # A porter left hanging over the target after both gotos fails storyload-ground with that reason.
        game, out = route(where='world', near=list(PLACE), at=[1145.0, 295.0, 165.0], stands=PLACE, hang=2)
        self.assertEqual((out['route_failed'], game.sent.count('goto 1145 295 165')), ('storyload-ground', 2))
        self.assertIn('hanging: 418 m above the asked height 165', {s['step']: s for s in out['steps']}['storyload-ground']['why'])
        self.assertNotIn('catcherkept', game.sent); self.assertNotIn('arenarestore', game.sent)
        game, out = route(where='world', near=list(PLACE), at=[1145.0, 295.0, 165.0], stands=PLACE, hang=1)   # one retry is enough
        self.assertTrue(out['route_ok']); self.assertEqual(out['storyload_ground']['attempts'], 2)

    def test_a_load_the_game_refuses_fails_the_landing_with_its_reason(self):
        refused = "the game did not load quicksave12: back at the title screen after the pick"
        game, out = route(where='world', quit=dict(room_steps=[dict(name='arenakeep-33-title-pick')], load_refused=refused), where_landed='world')
        s = scope(game, STORYLOAD_SAVE='quicksave12', STORYLOAD_VIA='title', STORYLOAD_TAKEN=45, STORYLOAD_NEAR=None)
        out = dict(steps=[], soft_failed=[], quit=dict(room_steps=[dict(name='arenakeep-33-title-pick')], load_refused=refused))
        game.sent.clear()
        s['storyload_route'](out, 3, '33', 'refused', lambda *w, **k: game.cargo(*w), lambda text: re.findall(r'^SPAWN [^\n]*', text, re.M), game.record(out), None)
        self.assertEqual((out['route_failed'], out['route_ok'], game.sent), ('storyload-landed', False, []))
        landed = out['steps'][0]
        self.assertEqual((landed['refused'], landed['ok_save_taken'], landed['ok_landed'], landed['title_steps']), (refused, False, False, ['arenakeep-33-title-pick']))

    def test_the_shared_stages_fail_as_on_the_room_exit_route(self):
        game, out = route(restore=False)
        self.assertEqual((out['route_failed'], game.sent[-1]), ('roomexit-restore', 'arenarestore'))
        game, out = route(far=FAR[:2] + ['SPAWN catcherfar refused: released boss needs a readable idle unit'])
        self.assertEqual(out['route_failed'], 'roomexit-catcherfar'); self.assertEqual(game.sent[-2:], ['catcherat_end 101', 'catcherfar_drop 0'])


if __name__ == '__main__':
    unittest.main()
