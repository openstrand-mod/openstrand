"""Batch C backlog smokes (playermap, playerhud, playerstats) against the fake game and server (bsmoke_fake.py).

Each smoke has a passing world with the mod's real log lines and the server's real answer shapes, mutants (a missing or
broken reaction: the named check must fail and the run exit 1), a --dry plan test and the real config guard.
"""
import json
import math
import os
import re
import subprocess
import sys
import unittest
import smoketestenv  # noqa: F401  (a temporary DSKIT_CONFIG, before any kit module)
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
from bsmoke_fake import World, run_smoke, KIT
import feature_smoke as smoke

import modref
MOD = modref.mod_checkout()
NAMES = {'201': 'Host Sam', '202': 'Visiting Sam'}


def offline_env():
    return {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_')) and k not in ('W', 'T', 'EV')}


def query(world):
    """x, y of the last server call's query string."""
    path = [c for c in world.calls if c[0] == 'http'][-1][2]
    return float(re.search(r'x=([-\d.]+)', path)[1]), float(re.search(r'y=([-\d.]+)', path)[1])


# ------------------------------------------------------------------------------------------------ playermap

def playermap_world(**fault):
    w = World()
    st = dict(pos={0: [1054.3, 411.5, 143.6], 1: [1056.8, 411.5, 143.6]}, crowd={}, calls=0, reads={0: 0, 1: 0}, updates={0: 0, 1: 0},
              first_pos=None)
    for s in (0, 1):
        w.log(s, 'MAP on', 'MAP area 3')

    def entries():
        st['calls'] += 1
        out = [dict(id='201', name='Host Sam', x=st['pos'][0][0], y=st['pos'][0][1], z=st['pos'][0][2], area=3)]
        if not fault.get('no_other'):
            x, y, z = st['pos'][1]
            if fault.get('frozen_place'):
                st['first_pos'] = st['first_pos'] or [x, y, z]
                x, y, z = st['first_pos']
            out.append(dict(id='202', name='Visiting Sam', x=x + fault.get('place_error', 0), y=y, z=z, area=3))
        for i, (cx, cy, cz) in st['crowd'].items():
            walk = 0 if fault.get('crowd_static') else 6 * st['calls']
            out.append(dict(id=str(i), name='Sam %d' % i, x=cx + walk, y=cy, z=cz, area=3))
        return out

    def rows_for(qx, qy):
        rows = entries()
        if not fault.get('unsorted'):
            rows.sort(key=lambda p: math.hypot(p['x'] - qx, p['y'] - qy))
        else:
            rows.sort(key=lambda p: -math.hypot(p['x'] - qx, p['y'] - qy))
        if not fault.get('uncapped'):
            rows = rows[:128]
        return rows

    def listing(w, body, token):
        return {'format': 1, 'on': True, 'players': rows_for(*query(w)), 'wait_ms': 2000}

    def status(w, slot, args):
        st['reads'][slot] += 1
        mine = str(201 + slot)
        shown = len([p for p in rows_for(*st['pos'][slot][:2]) if p['id'] != mine])
        if fault.get('empty_map'):
            shown = 0
        return {'status': {'player_map': dict(ready=True, on=True, reads=st['reads'][slot] if not fault.get('stuck_reads') else 5, shown=shown,
                                             area=3, updates=st['updates'][slot], taken=shown, refused=0, shown_area=3, mode=0)}}

    def open_map(w, slot, args):
        if fault.get('no_open_line') and slot == 0:
            return
        st['updates'][slot] += 1
        shown = status(w, slot, args)['status']['player_map']['shown']
        w.log(slot, f"MAP open: updates {st['updates'][slot]} taken {shown} refused {50 if fault.get('refused') else 0} "
                    f"map area {3 if not fault.get('area_wrong') else 4} mode 0 porter area 3 server on 1 players {shown}")

    def swarm(args, **kw):
        a = list(args)
        at = a.index('--centre')
        count, first = int(a[a.index('--count') + 1]), int(a[a.index('--first-id') + 1])
        cx, up, ground = (float(v) for v in a[at + 1:at + 4])
        for i in range(count):
            st['crowd'][first + i] = (cx, ground + i, up)   # core axes (x, y up, z) listed in game axes
        return mock.Mock()

    def goto(w, slot, args):
        st['pos'][slot] = [float(args[3]), float(args[4]), float(args[5])]

    def enter(w, slot, args):
        if fault.get('enter_moves'):
            st['pos'][0][0] += 40

    w.reader('rider', lambda w, slot, a: {'pos': list(st['pos'][slot])})
    w.reader('status', status)
    w.route('GET', r'/coop/map', listing)
    w.on_ds(r'puppet\.ride goto', goto, slot=1)
    w.on_ds(r'pad key TAB', open_map)
    w.on_ds(r'pad key ENTER', enter)
    w.swarm = swarm
    w.state = st
    return w


def run_playermap(world, crowd=None):
    env = {'PLAYERMAP_CROWD': str(crowd)} if crowd else {}
    with mock.patch('subprocess.Popen', world.swarm), mock.patch('shutil.copy'):
        return run_smoke('playermap', world, env=env)


class PlayerMap(unittest.TestCase):
    def passing(self, **fault):
        report, code = run_playermap(playermap_world(**fault))
        return report, code

    def test_a_passing_world_passes_with_every_check_true(self):
        report, code = self.passing()
        self.assertEqual(code, 0, report.get('error'))
        for name in ('map_lists_other_porter', 'map_place_matches_porter', 'map_nearest_first', 'map_nearest_other_is_porter',
                     'map_open_logged_s0', 'map_takes_icons_s1', 'map_area_matches_porter_s0', 'game_shows_listed_others_s0',
                     'game_shows_listed_others_s1', 'select_icon_harmless', 'map_place_follows_move', 'map_place_follows_real_position',
                     'map_reads_continue', 'crowd_places_follow', 'alive', 'crowd_listed_by_server'):
            self.assertIs(report[name], True, name)
        self.assertIn('map_list_capped_at_128', report['optional'])      # skipped for a small crowd
        self.assertEqual(report['optional']['map_list_capped_at_128']['result'], 'skipped')

    def test_the_crowd_is_started_around_the_porter_on_the_games_area(self):
        w = playermap_world()
        launched = []
        real = w.swarm
        w.swarm = lambda *a, **k: (launched.append(a[0]), real(*a, **k))[1]
        run_playermap(w)
        args = launched[0]
        self.assertEqual(args[args.index('--area') + 1], '3')
        self.assertEqual(args[args.index('--count') + 1], '6')
        self.assertEqual(args[args.index('--first-id') + 1], '5001')

    def fails(self, check, **fault):
        report, code = self.passing(**fault)
        self.assertEqual(code, 1)
        self.assertIs(report[check], False, check)

    def test_mutant_the_server_does_not_list_the_other_porter(self):
        self.fails('crowd_listed_by_server', no_other=True)

    def test_mutant_the_listed_place_is_far_from_the_porter(self):
        self.fails('map_place_matches_porter', place_error=40)

    def test_mutant_the_list_is_not_nearest_first(self):
        self.fails('map_nearest_first', unsorted=True)

    def test_mutant_the_game_never_logs_the_map_opening(self):
        self.fails('map_open_logged_s0', no_open_line=True)

    def test_mutant_the_game_map_refuses_the_icons(self):
        self.fails('map_takes_icons_s0', refused=True)

    def test_mutant_the_game_map_is_on_another_area(self):
        self.fails('map_area_matches_porter_s1', area_wrong=True)

    def test_mutant_the_game_shows_none_of_the_list(self):
        self.fails('game_shows_listed_others_s0', empty_map=True)

    def test_mutant_the_listed_place_does_not_follow_a_move(self):
        self.fails('map_place_follows_move', frozen_place=True)

    def test_mutant_the_games_reads_stop(self):
        self.fails('map_reads_continue', stuck_reads=True)

    def test_mutant_the_crowd_stands_still(self):
        self.fails('crowd_places_follow', crowd_static=True)

    def test_mutant_enter_on_the_map_moves_the_porter(self):
        self.fails('select_icon_harmless', enter_moves=True)

    def test_mutant_a_game_is_dead(self):
        w = playermap_world()
        w.alive = False
        report, code = run_playermap(w)
        self.assertEqual(code, 1)
        self.assertIs(report['alive'], False)

    def test_a_crowd_of_130_shows_the_servers_nearest_128_cap(self):
        report, code = run_playermap(playermap_world(), crowd=130)
        self.assertEqual(code, 0, report.get('error'))
        self.assertIs(report['map_list_capped_at_128'], True)
        self.assertIs(report['game_shows_listed_others_s0'], True)

    def test_mutant_a_big_crowd_is_not_capped(self):
        report, code = run_playermap(playermap_world(uncapped=True), crowd=130)
        self.assertEqual(code, 1)
        self.assertIs(report['map_list_capped_at_128'], False)


# ------------------------------------------------------------------------------------------------ playerhud

def playerhud_world(**fault):
    w = World()
    st = dict(pos={0: [1054.3, 411.5, 143.6], 1: [1056.8, 411.5, 143.6]}, added={0: 0, 1: 0}, frames={0: 0, 1: 0}, names=0, placed=set())
    for s in (0, 1):
        w.log(s, 'MAP on', 'MAP area 3', 'HUD markers on')

    def emit(w):
        gap = math.dist(st['pos'][0], st['pos'][1])
        far = 1 if gap > 200 and not fault.get('no_far') else 0
        drawn = 0 if gap > 200 else 1
        if fault.get('stays') and st['placed'] == {0, 1} and gap < 200 and st.get('been_far'):
            far, drawn = 1, 0
        if gap > 200:
            st['been_far'] = True
        for slot in (0, 1):
            if drawn:
                w.log(slot, 'OTHERS near 1 connected 1 bodies made 1 shown 1')
            else:
                w.log(slot, 'OTHERS near 0 connected 1 bodies made 1 shown 0')
            for _ in range(2):
                st['frames'][slot] += 600
                if far and not (fault.get('frozen_records') and st['added'][slot]):
                    st['added'][slot] += 600
                names = st['names'] if slot == 0 and far else 0
                w.log(slot, f"HUD markers: {far} far players ({drawn} drawn as bodies), HUD frames {st['frames'][slot]} records added "
                            f"{st['added'][slot]} kept {far} icon 0 restyled 0 names {names}")

    def place(w, slot, args):
        st['pos'][slot] = [float(args[3]), float(args[4]), float(args[5])]
        st['placed'].add(slot)
        emit(w)

    def hudnames(w, slot, args):
        if fault.get('no_names'):
            return
        w.log(0, 'HUD names over 1 far players')
        st['names'] = 1
        emit(w)

    def listing(w, body, token):
        x, y, z = st['pos'][1]
        rows = [dict(id='201', name='Host Sam', x=st['pos'][0][0], y=st['pos'][0][1], z=st['pos'][0][2], area=3)]
        if not fault.get('not_listed'):
            rows.append(dict(id='202', name='Visiting Sam', x=x, y=y, z=z, area=3))
        return {'format': 1, 'on': True, 'players': rows, 'wait_ms': 2000}

    w.reader('rider', lambda w, slot, a: {'pos': list(st['pos'][slot])})
    w.route('GET', r'/coop/map', listing)
    w.on_ds(r'puppet\.ride (place|goto)', place)
    w.on_ds(r'puppet\.map hudnames', hudnames)
    w.state = st
    return w


class PlayerHud(unittest.TestCase):
    def test_a_passing_world_passes_with_every_check_true(self):
        report, code = run_smoke('playerhud', playerhud_world())
        self.assertEqual(code, 0, report.get('error'))
        for name in ('hud_on_s0', 'no_far_marker_when_drawn_s1', 'porters_over_200m_apart', 'far_marker_s0', 'far_marker_s1',
                     'hud_keeps_adding_records_s0', 'hud_keeps_adding_records_s1', 'map_lists_far_player', 'far_name_label',
                     'marker_source_follows_move', 'marker_stays_while_moving', 'marker_gone_when_drawn_s0', 'marker_gone_when_drawn_s1',
                     'alive'):
            self.assertIs(report[name], True, name)
        self.assertGreater(report['gap_m'], 200)

    def fails(self, check, **fault):
        report, code = run_smoke('playerhud', playerhud_world(**fault))
        self.assertEqual(code, 1)
        self.assertIs(report[check], False, check)

    def test_mutant_no_far_player_gets_a_marker(self):
        self.fails('far_marker_s0', no_far=True)

    def test_mutant_the_huds_records_stop_growing(self):
        self.fails('hud_keeps_adding_records_s0', frozen_records=True)

    def test_mutant_the_marker_stays_when_the_body_is_drawn(self):
        self.fails('marker_gone_when_drawn_s0', stays=True)

    def test_mutant_the_server_does_not_list_the_far_player(self):
        self.fails('map_lists_far_player', not_listed=True)

    def test_mutant_the_name_label_never_appears(self):
        self.fails('far_name_label', no_names=True)

    def test_mutant_a_game_is_dead(self):
        w = playerhud_world()
        w.alive = False
        report, code = run_smoke('playerhud', w)
        self.assertEqual(code, 1)
        self.assertIs(report['alive'], False)

    def test_mutant_the_hud_could_not_hook(self):
        w = playerhud_world()
        w.log(0, 'HUD markers unavailable: x')
        report, code = run_smoke('playerhud', w)
        self.assertEqual(code, 1)
        self.assertIs(report['hud_not_unavailable_s0'], False)


# ------------------------------------------------------------------------------------------------ playerstats

KEYS = ['orders_taken', 'deliveries', 'units_delivered', 'structures_built', 'level_1', 'level_2', 'level_3', 'likes_given',
        'likes_received', 'road_materials', 'cargo_set_down', 'cargo_taken', 'mules_downed', 'walked_cm', 'driven_cm', 'played_ms']
LABELS = ['Orders taken together', 'Deliveries together', 'Units handed in', 'Structures built', 'Structures raised to level 1',
          'Structures raised to level 2', 'Structures raised to level 3', 'Likes given', 'Likes received', 'Road materials',
          'Cargo set down', 'Cargo taken', 'MULEs downed', 'Distance walked', 'Distance driven', 'Time played']
TOKENS = {'token-0': 'host', 'token-1': 'visit', 'bea-notice': 'bea'}
DISPLAY = {'host': 'Host Sam', 'visit': 'Visiting Sam', 'bea': 'Bea'}


def playerstats_world(**fault):
    w = World()
    totals = {p: dict.fromkeys(KEYS, 0) for p in DISPLAY}
    st = dict(once=set(), up={0: False, 1: False}, page={0: 0, 1: 0}, tries=0)
    for s in (0, 1):
        w.log(s, 'SERVERINFO on: P')

    def board(token):
        me = TOKENS[token]
        boards = []
        for key, label in zip(KEYS, LABELS):
            order = sorted(DISPLAY, key=lambda p: (-totals[p][key], p))
            rows = [dict(name=DISPLAY[p], value=totals[p][key], own=p == me, rank=n + 1) for n, p in enumerate(order)]
            boards.append(dict(stat=key, label=label, leaders=rows[:5], me=next(r for r in rows if r['own'])))
        return {'format': 1, 'others': True, 'top': 5, 'boards': boards}

    def pages(slot):
        data = board('token-%d' % slot)
        shown = [b for b in data['boards'] if any(r['value'] > 0 for r in b['leaders']) or b['me']['value'] > 0]
        if fault.get('lose_a_page'):
            shown = shown[:-1]
        out = ['Smoke (friends rules)\nOnline now: 3\nNear you: nobody', 'Rules 1 of 1\nBuilding is shared with friends']
        for k, b in enumerate(shown):
            text = f"Players {k + 1} of {len(shown)}\n{b['label']}"
            for n, r in enumerate(b['leaders']):
                you = ' (you)' if r['own'] and not fault.get('no_you') else ''
                text += f"\n{n + 1}. {r['name']}{you}: {r['value']}"
            out.append(text + f"\nYou: {b['me']['value']} (rank {b['me']['rank']})")
        return out

    def sign_in(w, body, token):
        return {'session': {'token': 'bea-session'}, 'user': {'id': 'id-bea'}}

    def stats(w, body, token):
        return board(token)

    def create(w, body, token):
        totals['bea']['structures_built'] += 1
        return {'id': 'n%012d' % totals['bea']['structures_built']}

    def events(w, body, token):
        who = TOKENS[token]
        kind, key, party, value = body['kind'], body['key'], body.get('party', 0), body['value']
        if kind == 'order' and value in (1, 2):
            stat = 'orders_taken' if value == 1 else 'deliveries'
            marker = (who, kind, key, party, value)
            if marker not in st['once'] or fault.get('replay_counts'):
                st['once'].add(marker)
                totals[who][stat] += 1
        elif kind in ('unit', 'mule') and (who, kind, key, party) not in st['once']:
            st['once'].add((who, kind, key, party))
            totals[who]['units_delivered' if kind == 'unit' else 'mules_downed'] += 1
        return {'format': 1}

    def build(w, slot, args):
        st['tries'] += 1
        if fault.get('idle_builds'):
            totals['visit']['structures_built'] += 1
        if fault.get('no_build'):
            w.log(0, 'CARGO refused command')
            return
        totals['host']['structures_built'] += 2 if fault.get('double_build') else 1

    def idle_work(w, slot, args):
        totals['visit']['structures_built'] += 1

    def keys(w, slot, args):
        text = ' '.join(args)
        if fault.get('no_dialogue'):
            return
        if 'key RIGHT 120' in text:
            st['up'][slot] = False
        elif 'key P 120' in text:
            st['up'][slot], st['page'][slot] = True, 0
        elif 'key ENTER 120' in text:
            st['page'][slot] = min(st['page'][slot] + 1, len(pages(slot)) - 1)

    def dialogue(w, slot, args):
        shown = pages(slot)
        return dict(up=st['up'][slot], body=shown[st['page'][slot]] if st['up'][slot] else '', rows=['Next page', 'Close', ''])

    w.route('GET', r'/auth/ds', sign_in)
    w.route('POST', r'/coop/notice-token', lambda w, body, token: {'token': 'bea-notice'})
    w.route('GET', r'/coop/stats', stats)
    w.route('POST', r'/gate/e/createObject', create)
    w.route('POST', r'/coop/events', events)
    w.on_ds(r'puppet\.cargo request 5015', build, slot=0)
    w.on_ds(r'^pad ', keys)
    w.reader('ui_game.py', dialogue)
    w.state, w.totals = st, totals
    return w


class PlayerStats(unittest.TestCase):
    def test_a_passing_world_passes_with_every_check_true(self):
        report, code = run_smoke('playerstats', playerstats_world())
        self.assertEqual(code, 0, report.get('error'))
        for name in ('real_build_counted', 'real_build_counted_once', 'bea_builds_counted', 'bea_order_counted_once',
                     'bea_unit_and_mule_counted_once', 'host_orders_unchanged', 'idle_player_unchanged', 'leaders_rank_builders_s0',
                     'leaders_rank_builders_s1', 'own_line_is_mine_s0', 'own_line_is_mine_s1', 'p_opens_s0', 'p_players_pages_match_server_s0',
                     'p_builders_page_s0', 'p_orders_page_s0', 'p_closes_s0', 'p_players_pages_match_server_s1', 'p_builders_page_s1',
                     'p_orders_page_s1', 'p_closes_s1', 'alive'):
            self.assertIs(report[name], True, name)
        self.assertEqual(report['bea_totals']['structures_built'], 2)
        self.assertEqual(report['expected_pages'], ['Orders taken together', 'Deliveries together', 'Units handed in',
                                                    'Structures built', 'MULEs downed'])
        self.assertEqual(set(report['optional']), {'walked_driven_played', 'stats_own_pages', 'dialogue_line_cut'})

    def fails(self, check, **fault):
        report, code = run_smoke('playerstats', playerstats_world(**fault))
        self.assertEqual(code, 1)
        self.assertIs(report[check], False, check)

    def test_mutant_the_real_build_is_never_counted(self):
        self.fails('real_build_counted', no_build=True)

    def test_mutant_the_real_build_is_counted_twice(self):
        self.fails('real_build_counted_once', double_build=True)

    def test_mutant_a_replayed_order_counts_again(self):
        self.fails('bea_order_counted_once', replay_counts=True)

    def test_mutant_the_idle_player_gets_counts(self):
        self.fails('idle_player_unchanged', idle_builds=True)

    def test_mutant_the_game_page_loses_a_players_page(self):
        self.fails('p_players_pages_match_server_s0', lose_a_page=True)

    def test_mutant_the_own_line_is_not_marked(self):
        self.fails('p_builders_page_s0', no_you=True)

    def test_mutant_the_server_page_never_opens(self):
        self.fails('p_opens_s0', no_dialogue=True)

    def test_mutant_a_game_is_dead(self):
        w = playerstats_world()
        w.alive = False
        report, code = run_smoke('playerstats', w)
        self.assertEqual(code, 1)
        self.assertIs(report['alive'], False)


# ------------------------------------------------------------------------------------------------ plans and config

class Plans(unittest.TestCase):
    NAMES = ('playermap', 'playerhud', 'playerstats')

    def test_the_dry_plan_needs_no_session_and_names_its_scenario(self):
        for name in self.NAMES:
            with self.subTest(name=name):
                r = subprocess.run([sys.executable, '-B', str(KIT / (name + '_smoke.py')), 'example', '--dry'], env=offline_env(),
                                   capture_output=True, text=True, timeout=60)
                self.assertEqual(r.returncode, 0, r.stderr)
                plan = json.loads(r.stdout)
                self.assertEqual(plan['feature'], name)
                self.assertTrue(plan['assertions'] and plan['commands'])
                self.assertIn(smoke.FEATURES[name][0], plan['config_keys'])
                self.assertEqual(plan['baseline'], 'ep3-28h')

    def test_every_config_key_is_in_the_real_mods_guard(self):
        config = MOD / 'mod/config.cpp'
        if not config.exists():
            self.skipTest('no mod checkout')
        known = smoke.config_keys(config.read_text())
        for name in self.NAMES:
            plan = smoke.plan(name, (KIT / (name + '_smoke.py')).read_text())
            with self.subTest(name=name):
                self.assertEqual(set(plan['config_keys']) - known, set())

    def test_the_ports_are_the_registered_ones(self):
        for name, port in (('playermap', 48002), ('playerhud', 48004), ('playerstats', 48006)):
            self.assertIn(f"{port})", (KIT / (name + '_smoke.py')).read_text().split('\n')[[i for i, l in enumerate((KIT / (name + '_smoke.py')).read_text().split('\n')) if l.startswith('live = Live(')][0]])


if __name__ == '__main__':
    unittest.main()
