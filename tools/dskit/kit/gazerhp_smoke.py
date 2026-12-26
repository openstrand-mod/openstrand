#!/usr/bin/env python3
"""A gazer one player hurt loses the same share of life in the other player's game (mod `group_gazer_health`, mod/bts.h GazerHp; with
`group_gazer_authority` the authority's own hit path carries it and the share is not counted twice).

Usage: gazerhp_smoke.py TAG [--dry|--plan] (dskit smoke gazerhp TAG). A cold run: s1 is restarted with other keys and then both are.

Two group-play copies (ep3-28h) at the BT area (668,252 and 674,258), rain placed so the area is active, `group_enemies` on. The lab verb
`gazerhp read` lists each game's gazers within 150 m with the life, the full life seen and the permille of it, keyed the same in both games;
`gazerhp hurt 30` takes 30 % of the life of s0's nearest gazer that has a body, as a blow of s0's player would. Nobody is hurt (the targeting
LAB RULE does not apply). Judged from the rows read out of both games; the BTHP and GAZERHP log lines are read too, never alone.

Stages:
 share     the default keys (`group_gazer_health` on, `group_gazer_authority` off). s0 hurts its nearest bodied gazer G that both games list;
           within SHARE_S (6) G's permille in s1 has dropped by what it dropped in s0 (within 5 % of full); for HOLD_S (15) more neither
           game's value for G rises; s0's `worldbts` counters say it said, s1's say it heard and wrote.
 share (second half): both hurt it by 20 % in the same moment: what each took is gone in both games, once, and it stays there.
 control   s1 is restarted (both, the way setup started them: one after the other, until each shows the other) with `group_gazer_health` false in s1 (s0 keeps it on); then the same area setup as `setup` (porters, rain, wait for the BT area) and a fresh hurt: s1's value for the hurt
           gazer stays where it was within 2 % for CONTROL_S (10), s0's dropped, and s1's counters say the option is off.
 authority both are restarted with `group_enemy_authority` and `group_gazer_authority` true (and the health key on): the hurt gazer's
           permille in s1 follows what it dropped in s0, never drops by more than a second share on top of it (not counted twice) and never rises.
           The poke is on s0 whether s0 runs the gazer (it says its share) or follows it (its lost life goes to the authority as a hit, which
           lowers the gazer there, and the authority's share comes back).
 clean     both copies alive, no crash record.
Whether the hurt gazer is the one the authority follows is read from s1's counters (`held`/`written`); a run where the authority path took the
gazer (no write in s1) and s1 still dropped is reported as `carried_by_authority`. Not proven live before this run: the whole flow.
"""
from feature_smoke import entry
entry('gazerhp', __doc__, __file__)
import json
import os
import sys
import time
import traceback
from group_live import Live, until
import gazerhp_rules as rules

live = Live('gazerhp', sys.argv[1], 48098)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log

FIRST_TAG = live.tag
STAGES = [x.strip() for x in os.environ.get('GAZERHP_STAGES', 'share,control,authority').split(',') if x.strip()]
if not STAGES or set(STAGES) - {'share', 'control', 'authority'}:
    raise SystemExit('GAZERHP_STAGES: some of share, control, authority')
SHARE_S = float(os.environ.get('GAZERHP_SHARE_S', '6'))
HOLD_S = float(os.environ.get('GAZERHP_HOLD_S', '15'))
CONTROL_S = float(os.environ.get('GAZERHP_CONTROL_S', '10'))
AT = ((0, ('668', '252', '175')), (1, ('674', '258', '175')))


def configure(c, slot):
    c.update(group_enemies=True)   # group_gazer_health is on by default; the authority keys come with their stage


def edit_config(slot, **keys):
    """mod.json of SLOT with KEYS set (a None value removes the key): the keys of the start about to be made."""
    path = mods[slot]
    c = json.loads(path.read_text())
    for k, v in keys.items():
        if v is None:
            c.pop(k, None)
        else:
            c[k] = v
    temp = path.with_suffix('.tmp'); temp.write_text(json.dumps(c)); temp.replace(path)


def restart(slots, suffix, keys):
    """Stop the copies, set KEYS[slot] (a dict, None removes a key) in each, start them again under a new tag and wait for the world."""
    stopped = all([runtime.stop(s, runtime.active[s], verify=False) for s in slots])
    for s in slots:
        edit_config(s, **keys[s])
    live.tag = FIRST_TAG + suffix   # a started copy's tag is used once
    try:
        live.launch_both()   # the setup's own start: one copy after the other, each waited for, then both showing each other
    except RuntimeError:
        return False
    return stopped


def to_area():
    """Both porters to the BT area and the rain on, until both games have an active BT area."""
    for slot, at in AT:
        ds(slot, 'cmd', 'puppet.ride', 'on'); time.sleep(3)
        ds(slot, 'cmd', 'puppet.ride', 'goto', *at)
    time.sleep(20)
    for slot in (0, 1):
        ds(slot, 'cmd', 'puppet.cargo', 'rain', '900')
    return bool(until(lambda: all(live.reader(s, 'bt_areas') > 0 for s in (0, 1)), 90))


def ask(slot, line, end, secs=8):
    """One lab read: the log text of its answer, '' when unanswered."""
    mark = len(log(slot))
    ds(slot, 'cmd', 'puppet.cargo', *line.split())
    return until(lambda: (lambda t: t if end.search(t) else '')(log(slot)[mark:]), secs, 0.4) or ''


def read(slot):
    return rules.rows(ask(slot, 'gazerhp read', rules.END))


def counters(slot):
    return rules.counters(ask(slot, 'worldbts', rules.SAID))


def pair():
    """A gazer both games list and the hurt game can hurt: (key, s0's table, s1's table) or None."""
    t = (read(0), read(1))
    key = rules.pick(t[0], t[1])
    return (key, t[0], t[1]) if key else None


def hurt_one(pct=rules.FIRST_HURT):
    """Hurt s0's nearest bodied gazer: the key it names, the permille of that gazer in both games before and the answer's lives."""
    got = until(pair, 90, 3)
    if not got:
        report['unlisted'] = rules.missing(read(0), read(1))   # why no gazer could be named: the tables as they are now
        return None
    key, t0, t1 = got
    said = rules.hurt(ask(0, f'gazerhp hurt {pct}', rules.HURT, 6) or ask(0, 'gazerhp hurt none', rules.HURT_NONE, 1))
    return dict(named=said[0] if said else None, key=key, before=[rules.permille_of(t0, key), rules.permille_of(t1, key)], lives=said and said[1:])


def watch(key, secs, slots=(0, 1)):
    """The permille of KEY in each game read every 2 s for SECS: {slot: [values]}."""
    series, end = {s: [] for s in slots}, time.monotonic() + secs
    while time.monotonic() < end:
        for s in slots:
            series[s].append(rules.permille_of(read(s), key))
        time.sleep(1.0)
    return series


try:
    live.setup(configure)
    with live.stage('setup'):
        live.require('bt_area_active_both', to_area())
        check('gazers_in_both', bool(until(pair, 90, 3)))
        c = [counters(0), counters(1)]
        report['counters_start'] = c
        check('option_on_both', all(x is not None and not x['off'] for x in c))

    hurt_before = set()

    def share(stage):
        """Hurt once; read how the other game's value follows over SHARE_S and then HOLD_S. Returns the measurements (checks are the caller's)."""
        h = hurt_one()
        report[stage + '_hurt'] = h
        if stage == 'share' and h:
            report['share_key'] = h['named']
        if stage == 'authority' and h:
            report['authority_key_is_the_share_key'] = h['named'] == report.get('share_key')
        out = dict(h=h, listed_both=bool(h), answered=bool(h and h['named']), listed=bool(h and h['named'] == h['key']), whole=bool(h and all(v is not None for v in h['before'])))
        if not out['answered']:
            return out
        key, base = h['named'], h['before']
        drop0 = None
        def done():
            nonlocal drop0
            drop0 = rules.dropped(base[0], rules.permille_of(read(0), key))
            return drop0 is not None and drop0 > 0
        out['hurt_dropped'] = bool(until(done, 6, 1))
        last, began = {}, time.monotonic()
        def follows():   # both games agree on what is left (the server may still hold an earlier stage's blows at the same gazer: then both go down to that)
            last['v'] = rules.permille_of(read(1), key)
            return rules.share_ok(rules.dropped(base[0], rules.permille_of(read(0), key)), rules.dropped(base[1], last['v']))
        out['follows'] = bool(until(follows, SHARE_S, 1))
        series = watch(key, HOLD_S)
        drop1 = rules.dropped(base[1], series[1][-1] if series[1] else None)
        fresh = key not in hurt_before   # nobody hurt it earlier in this run: then what the one blow took is all that may be missing
        hurt_before.add(key)
        if not fresh:
            drop0 = rules.dropped(base[0], series[0][-1] if series[0] else None)
        out['fresh'] = fresh
        out.update(drop_s0=drop0, drop_s1=drop1, share_seconds=round(time.monotonic() - began, 1) if out['follows'] else None, series=series,
                   not_twice=rules.not_twice(drop0, drop1), raised_s1=not rules.never_raised([base[1]] + series[1]),
                   raised_s0=not rules.never_raised([base[0]] + series[0]))
        report[stage + '_measured'] = {k: v for k, v in out.items() if k != 'h'}
        return out

    def both_at_once(first):
        """Both players hurt that gazer in the same moment: what each took is gone in both games, once."""
        key = first and first['named']
        full = first['lives'][0] / first['before'][0] * 1000 if key and first['lives'] else None
        start = rules.permille_of(read(0), key) if key else None
        marks = [len(log(s)) for s in (0, 1)]
        for s in (0, 1):
            ds(s, 'cmd', 'puppet.cargo', 'gazerhp', 'hurt', '20')
        said = [rules.hurt(until(lambda: (lambda t: t if rules.HURT.search(t) else '')(log(s)[marks[s]:]), 8, .3) or '') for s in (0, 1)]
        report['both_hurt'] = said
        if not full or not start or not all(said) or any(x[0] != key for x in said):
            report['both_skipped'] = 'the two porters do not stand nearest to the same gazer'; return
        want = start - sum((x[1] - x[2]) for x in said) / full * 1000
        series = watch(key, 12)
        report['both_measured'] = dict(start=start, want=round(want), series=series)
        check('both_blows_count_in_both', all(series[s] and abs(series[s][-1] - want) <= 12 for s in (0, 1)))
        check('both_stay_there', all(max(series[s][-4:]) - min(series[s][-4:]) <= 4 for s in (0, 1)))

    if 'share' in STAGES:
        with live.stage('share'):
            m = share('share')
            check('share_gazer_listed_in_both', m['listed_both'])
            check('share_hurt_answered', m['answered'])
            check('share_named_is_listed', m['listed'])
            check('share_both_whole_before', m['whole'])
            check('share_hurt_game_dropped', m.get('hurt_dropped'))
            check('share_other_follows_in_time', m.get('follows'))
            check('share_not_counted_twice', m.get('not_twice'))
            check('share_never_raised_s1', m.get('raised_s1') is False)
            check('share_never_raised_s0', m.get('raised_s0') is False)
            c = [counters(0), counters(1)]
            report['counters_share'] = c
            check('share_said_by_s0', bool(c[0] and c[0]['said'] > 0))
            check('share_events_reached_s1', bool(c[1] and c[1].get('seen_gazer', 0) > 0))   # the transport: bosslife events with the gazer bit read from the server
            check('share_heard_and_written_by_s1', bool(c[1] and c[1]['heard'] > 0 and c[1]['written'] > 0))

            both_at_once(m.get('h'))

    if 'control' in STAGES:
        with live.stage('control'):
            check('control_s1_restarted', restart((0, 1), 'c', {0: dict(group_gazer_health=None), 1: dict(group_gazer_health=False)}))
            live.require('control_area_active', to_area())
            c = counters(1)
            check('control_option_off_s1', bool(c and c['off']))
            h = hurt_one()
            report['control_hurt'] = h
            check('control_gazer_listed_in_both', bool(h))   # named from the restarted games' own lists; the reason is report['unlisted']
            if not h:
                raise RuntimeError('control_gazer_listed_in_both: ' + report.get('unlisted', ''))
            check('control_hurt_answered', bool(h['named']))
            report['control_key_is_the_share_key'] = h['named'] == report.get('share_key')   # whether a gazer's key is the same after a restart
            key = h['named']
            hurt_before.add(key)
            series = watch(key, CONTROL_S)
            report['control_series'] = series
            drop0 = rules.dropped(h['before'][0], series[0][-1] if series[0] else None)
            check('control_s0_dropped', bool(drop0 and drop0 > 0))
            check('control_s1_stays', rules.stays(h['before'][1], series[1][-1] if series[1] else None))
            c = counters(1)
            report['counters_control'] = c
            check('control_s1_wrote_nothing', bool(c and c['written'] == 0))

    if 'authority' in STAGES:
        with live.stage('authority'):
            both = dict(group_gazer_health=None, group_enemy_authority=True, group_gazer_authority=True)
            check('authority_restarted', restart((0, 1), 'a', {0: both, 1: both}))
            live.require('authority_area_active', to_area())
            m = share('authority')
            check('authority_gazer_listed_in_both', m['listed_both'])
            if not m['listed_both']:
                raise RuntimeError('authority_gazer_listed_in_both: ' + report.get('unlisted', ''))
            check('authority_hurt_answered', m['answered'])
            check('authority_hurt_game_dropped', m.get('hurt_dropped'))
            check('authority_not_counted_twice', m.get('not_twice'))
            check('authority_never_raised_s1', m.get('raised_s1') is False)
            check('authority_other_follows_in_time', m.get('follows'))   # the authority's game says its gazer's share, a puppet's lost life goes to it as a hit and comes back as that share
            c = [counters(0), counters(1)]
            report['counters_authority'] = c
            report['carried_by_authority'] = bool(c[1] and c[1]['written'] == 0)

    with live.stage('clean'):
        check('alive', live.alive())
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
