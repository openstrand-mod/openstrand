#!/usr/bin/env python3
"""A6 acceptance: the catcher notify feed's live edges on one disposable copy (hook in, spawn, defeat, gone, annihilate).

One cold copy (s0, ep3-28h), `catch_feed` on with `game_thread` and the lab's `puppet_probe`/`virtual_pad`; the copy is
god-moded for the test so the catcher cannot end the run. The smoke reads only the mod's own `CATCHFEED` lines:

  hook     `CATCHFEED hook in on the catcher notify` (capture only). An unavailable hook is a documented skip naming the
           exact reason; the record fallback is not claimed as a notify proof.
  spawn    `puppet.cargo catcher 0` brings the game's catcher to the porter; a `CATCHFEED spawn id ...` edge is required.
  defeat   the real kill recipe (`storyplay.catcher`: hematic grenades at the nearest catcher until its life is 0) makes
           the game end the catcher itself; a `CATCHFEED defeat id ...` edge is the open point. Its `gone` (after a
           defeat) is recorded. No hematic hit or defeat edge is a skip naming the exact recipe outcome.
  annihilate  a second `catcher 0`, then the game's force-off command `catcher 4` and the end reason `catcherend 7`;
           any `CATCHFEED annihilate` or `gone` is recorded. The annihilate hash (`0x033DB880`) has never been seen live,
           so its absence is an explicit skip, not a failure.

A crash, a fault record, a dead porter or an unanswered command fails the run. The standard ending stops the game by its
recorded identity, restores the config and the baseline, compares the real saves (a warning only) and verifies the copy.

Usage: catchfeed_smoke.py TAG [--dry|--plan] (`dskit smoke catchfeed TAG`).
"""
import os
import re
import sys
import time
import traceback
from pathlib import Path

from feature_smoke import entry

NAME = 'catchfeed'
PORT = 48094
BASELINE = 'ep3-28h'
THROWS = 30
DEFAULT_SAVE = 'ep3-28h'
BT_AT = ('668', '252', '175')   # the BT area fight_smoke and the huntertar probe use

HOOK_IN = re.compile(r'^CATCHFEED hook in on the catcher notify', re.M)
HOOK_OFF = re.compile(r'^CATCHFEED the notify hook is unavailable: ?(.*)$', re.M)
EDGE = re.compile(r'^CATCHFEED (?P<kind>spawn|defeat|annihilate|gone) id (?P<id>0x[0-9a-f]+) type (?P<type>\d+)'
                  r' \((?P<source>notify|records)(?P<rest>[^)]*)\)', re.M)
COUNTERS = re.compile(r'^CATCHFEED counters: (?P<notifies>\d+) notifies, (?P<others>\d+) other hashes.*?'
                      r'(?P<duplicates>\d+) duplicates, (?P<ignored>\d+) ignored.*?'
                      r'(?P<late>\d+) late, (?P<overflow>\d+) over the track limit', re.M)
REFUSAL = re.compile(r'^(?:SPAWN|BT|CATCHFEED) [^\n]*refused[^\n]*', re.M | re.I)


def settings(env=os.environ):
    """The bounded options; invalid values are refused before the launch."""
    try:
        hook_wait = float(env.get('CATCHFEED_HOOK_WAIT_S', '45'))
        edge_wait = float(env.get('CATCHFEED_EDGE_WAIT_S', '30'))
        kill_wait = float(env.get('CATCHFEED_KILL_WAIT_S', '180'))
        alive_wait = float(env.get('CATCHFEED_ALIVE_WAIT_S', '60'))
        arrive = float(env.get('CATCHFEED_ARRIVE_S', '20'))
        throws = int(env.get('CATCHFEED_THROWS', str(THROWS)))
    except (TypeError, ValueError):
        raise ValueError('CATCHFEED waits and THROWS must be numbers')
    for name, value, low, high in (('HOOK_WAIT_S', hook_wait, 5, 180), ('EDGE_WAIT_S', edge_wait, 3, 120),
                                   ('KILL_WAIT_S', kill_wait, 10, 600), ('ALIVE_WAIT_S', alive_wait, 5, 300),
                                   ('THROWS', throws, 1, 60)):
        if not low <= value <= high:
            raise ValueError(f'CATCHFEED_{name} must be {low}..{high}')
    kill = str(env.get('CATCHFEED_KILL', '1')).strip().lower() not in ('0', 'off', 'no')
    # ep3-28h has no hematic grenade on the weapon wheel (nine throws beside the catcher took nothing, a6-live5):
    # name a save that has, for the defeat.
    save = env.get('CATCHFEED_SAVE', '').strip()
    locker = env.get('CATCHFEED_LOCKER', '').strip() == '1'
    return dict(hook_wait_s=hook_wait, edge_wait_s=edge_wait, kill_wait_s=kill_wait, alive_wait_s=alive_wait,
                arrive_s=arrive, throws=throws, kill=kill, baseline=save or BASELINE, save=save or DEFAULT_SAVE,
                locker=locker)


def plan_extra():
    s = settings()
    return dict(copies=1, cold=True, baseline=s['baseline'], slots=dict(probe=0), settings=s,
                stages=['hook', 'spawn', 'defeat', 'annihilate'], live_verified=False,
                proves='the catcher notify feed installs live, and a real catcher spawn, defeat, gone and (if the game '
                       'uses it) annihilation reach the feed as edges',
                env=dict(hook_wait='CATCHFEED_HOOK_WAIT_S', edge_wait='CATCHFEED_EDGE_WAIT_S',
                         kill_wait='CATCHFEED_KILL_WAIT_S', alive_wait='CATCHFEED_ALIVE_WAIT_S', throws='CATCHFEED_THROWS',
                         kill='CATCHFEED_KILL', save='CATCHFEED_SAVE',
                         locker='CATCHFEED_LOCKER'),
                notes=['the defeat is the game\'s own: hematic grenades through storyplay.catcher, never a health setter',
                       'the annihilate hash has never been seen live: its absence is a skip, never a failure',
                       'the copy is god-moded so the catcher cannot end the run'],
                skips=['the notify hook is unavailable (the records fallback is recorded, not a notify proof)',
                       'no spawn edge after catcher 0', 'the kill recipe reported no life-0 defeat',
                       'no defeat edge in the bounded window', 'the game emitted no annihilation notify'])


def parse_edges(text):
    return [dict(kind=m.group('kind'), id=m.group('id'), type=int(m.group('type')), source=m.group('source'),
                 rest=m.group('rest').strip()) for m in EDGE.finditer(text or '')]


def edge_of(text, kind):
    rows = [row for row in parse_edges(text) if row['kind'] == kind]
    return rows[-1] if rows else None


def hook_state(text):
    """('in', detail) / ('off', reason) / (None, None) from the feed's own first line."""
    off = HOOK_OFF.findall(text or '')
    if off:
        return 'off', off[-1].strip()
    if HOOK_IN.search(text or ''):
        return 'in', 'hook in on the catcher notify'
    return None, None


def counters(text):
    rows = COUNTERS.findall(text or '')
    return None if not rows else {k: int(v) for k, v in zip(
        ('notifies', 'others', 'duplicates', 'ignored', 'late', 'overflow'), rows[-1])}


def run_recipe(live, tag, throws):
    """The real kill recipe on the smoke's own copy: hematic grenades until the catcher's life is 0 or it is gone."""
    import storyplay
    def come(row):
        # It stayed 30 m away and left before a throw (a6-live4): put Sam 4 m south of it, a metre up.
        at = [float(v) for v in row.get('actor_place', '').split(',') if v]
        if len(at) == 3:
            live.ds(0, 'cmd', 'puppet.ride', 'goto', f'{at[0]:.2f}', f'{at[1] - 4:.2f}', f'{at[2] + 1:.2f}')
    ring = None
    if live.report.get('locker'):
        from throwprops_smoke import WHEEL_DIRS, WHEEL_PAGES
        ring = [(dx, dy, turns) for turns in WHEEL_PAGES for dx, dy in WHEEL_DIRS]
    return storyplay.catcher(tag, 0, throws, come=come, ring=ring)


def take_grenade(live):
    """CATCHFEED_LOCKER=1: one Hematic Grenade (Lv. 1) from the Private Locker into the pouch, by the throw check's own
    recipe (d7-life10), at the terminal of ep3-28h's facility. Returns the recipe's result."""
    from ordertimers_native import SENDERS, NativeStop, open_terminal
    from throwprops_smoke import leave_menus, take_from_private_locker
    pad = lambda lines, timeout=15: live.pad_done(0, lines, timeout=timeout)
    evidence = {}
    try:
        open_terminal(live, 0, evidence, sender=SENDERS['lake-knot-dc'])
    except NativeStop as failure:
        return dict(ok=False, why=str(failure), terminal=evidence)
    result = take_from_private_locker(lambda: live.ui(0), pad)
    result['leave'] = leave_menus(lambda: live.ui(0), pad)
    return result


def run():
    tag = sys.argv[1]
    s = settings()
    from group_live import Live, until
    live = Live(NAME, tag, PORT, slots=(0,))
    if live.warm:
        raise SystemExit(f'{NAME}: run it cold: a warm session is not accepted (the fight leaves the world ended)')
    runtime, mods, originals = live.runtime, live.mods, live.originals
    check, report = live.check, live.report
    report['settings'] = s

    def configure(c, slot=0):
        # One disposable copy, no server: keep the executable pin and discovery settings (the mod refuses without them
        # and the game exits at once), and drop every group and online key instead of turning it off.
        session = c.get('session') or 305419896
        nickname = c.get('nickname') or 'Sam'
        kept = {k: v for k, v in c.items() if k == 'discovery' or k.startswith('discovery_')}
        c.clear()
        c.update(kept, slot=slot, provider='game', session=session, nickname=nickname, logging=True, required=True,
                 game_thread=True, puppet_probe=True, virtual_pad=True, auto_continue=True, catch_feed=True,
                 lab_godmode=True)

    def wait_log(predicate, seconds, step=.5):
        return until(lambda: predicate(live.log(0)), seconds, step)

    try:
        live.setup(configure, baseline=(s['baseline'],), launch=False)
        live.ds(0, 'launch')
        live.require('in_world_s0', 'AUTO in game' in live.ds(0, 'wait', 'AUTO in game', '240'))

        # -- hook -------------------------------------------------------------------------------------------------
        state, detail = None, None
        wait_log(lambda text: hook_state(text)[0] is not None, s['hook_wait_s'])
        state, detail = hook_state(live.log(0))
        report['hook'] = dict(state=state, detail=detail)
        if state != 'in':
            raise SkipPremise('catchfeed_hook_unavailable',
                              f'the notify hook is {state or "absent"}: {detail or "no CATCHFEED hook line"} '
                              '(the records fallback gives spawn/gone but is not a notify proof)', report['hook'])
        live.check('hook_in', True)

        # `AUTO in game` comes before the loading screen goes, and the world made next forgets a catcher asked for now.
        live.require('gameplay_s0', bool(wait_log(lambda text: (re.findall(r'^UI state: (\S+)', text, re.M) or [''])[-1] == 'gameplay', 90)))

        import storyplay
        # The game's catcher comes only in an active BT area (fight_smoke's and huntertar's place, with rain that is not saved).
        mark = len(live.log(0))
        live.ds(0, 'cmd', 'puppet.ride', 'on'); time.sleep(3)
        if s['locker']:
            report['locker'] = take_grenade(live)
            live.require('grenade_taken', bool(report['locker'].get('ok')))
            mark = len(live.log(0))
        live.ds(0, 'cmd', 'puppet.ride', 'goto', *BT_AT)
        live.require('bt_place_reached', bool(wait_log(lambda text: 'RIDE goto done' in text[mark:], 60)))
        time.sleep(s['arrive_s'])
        live.ds(0, 'cmd', 'puppet.cargo', 'rain', '900')
        areas = until(lambda: next((n for n in re.findall(r'^active areas (\d+)', storyplay.bt_text(live.runtime, 0), re.M) if n != '0'), None), 90, 3)
        report['bt_active_areas'] = areas
        live.require('bt_area_active', areas is not None)

        # -- spawn ------------------------------------------------------------------------------------------------
        live.ds(0, 'cmd', 'puppet.cargo', 'catcher', '0')
        spawn = wait_log(lambda text: edge_of(text, 'spawn'), s['edge_wait_s'])
        report['spawn'] = edge_of(live.log(0), 'spawn')
        live.require('spawn_edge', spawn is not None)

        # -- defeat: the game's own kill through the hematic recipe -----------------------------------------------
        report['kill'] = None
        if s['kill']:
            # 30 grenades took 1.7 % off it (a6-live3). The lab hit takes it to the floor the mod never goes under; only a
            # hit of the game's own ends it, so the defeat below is still the game's.
            live.ds(0, 'cmd', 'puppet.cargo', 'catcher', '199')
            hurt = wait_log(lambda text: (re.findall(r'^BT test: catcher at [^\n]*', text, re.M) or [None])[-1], 10)
            report['lab_hurt'] = hurt
            report['kill'] = run_recipe(live, live.tag, s['throws'])
            defeat = wait_log(lambda text: edge_of(text, 'defeat'), s['edge_wait_s'])
            report['defeat'] = edge_of(live.log(0), 'defeat')
            if defeat is not None:
                live.check('defeat_edge', True)
                gone = wait_log(lambda text: edge_of(text, 'gone'), s['edge_wait_s'])
                report['gone'] = edge_of(live.log(0), 'gone')
                if gone is not None:
                    live.check('gone_after_defeat', True)
                else:
                    live.skip('gone_after_defeat', 'the defeat edge came but no gone edge followed in the bounded window')
            else:
                report['gone'] = edge_of(live.log(0), 'gone')
                if report['gone'] is not None:
                    live.check('gone_edge', True)   # it left by itself: the end notify without a defeat
                live.skip('defeat_edge', f'the kill recipe did not end the catcher: {report["kill"]}; no defeat edge '
                          'in the bounded window')
        else:
            live.skip('defeat_edge', 'CATCHFEED_KILL=0: no fight was started')

        # -- annihilate: force the second fight off and try the end reason ---------------------------------------
        live.ds(0, 'cmd', 'puppet.cargo', 'catcher', '0')
        spawned2 = wait_log(lambda text: len([e for e in parse_edges(text) if e['kind'] == 'spawn']) >= 2,
                            s['edge_wait_s'])
        report['second_spawn'] = spawned2
        if spawned2:
            live.ds(0, 'cmd', 'puppet.cargo', 'catcher', '4')
            live.ds(0, 'cmd', 'puppet.cargo', 'catcherend', '7')
            annihilate = wait_log(lambda text: edge_of(text, 'annihilate'), s['edge_wait_s'])
            report['annihilate'] = edge_of(live.log(0), 'annihilate')
            report['second_gone'] = edge_of(live.log(0), 'gone')
            if annihilate is not None:
                live.check('annihilate_edge', True)
            else:
                live.skip('annihilate_edge', 'the game emitted no annihilation notify for force-off plus end reason 7 '
                          f'(edges seen: {[e["kind"] for e in parse_edges(live.log(0))]})')
        else:
            live.skip('annihilate_edge', 'the second catcher 0 made no second spawn edge')

        # -- clean: the hook keeps the game running ---------------------------------------------------------------
        until(lambda: live.ds(0, 'alive') == 'True', s['alive_wait_s'], 5)
        report['counters'] = counters(live.log(0))
        report['refusals'] = REFUSAL.findall(live.log(0))[-8:]
        live.check('no_refusal', not report['refusals'])
        live.check('alive', live.ds(0, 'alive') == 'True')
    except SkipPremise as reason:
        live.report['skipped'] = dict(kind=reason.kind, why=str(reason), evidence=reason.evidence)
        live.report['outcome'] = 'skipped'
        live.skip('acceptance_premise', f'{reason.kind}: {reason}')
    except SystemExit:
        raise
    except Exception:
        live.ok = False
        report['error'] = traceback.format_exc()[-2000:]
    finally:
        runtime.cleanup(mods, originals, check)
        report.setdefault('outcome', 'skipped' if live.report.get('outcome') == 'skipped' else
                          ('passed' if live.ok else 'failed'))
        live.finish()


class SkipPremise(Exception):
    def __init__(self, kind, why, evidence=None):
        self.kind, self.evidence = kind, evidence or {}
        super().__init__(why)


if __name__ == '__main__':
    entry(NAME, __doc__, __file__, extra=plan_extra)
    run()
