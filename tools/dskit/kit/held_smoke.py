#!/usr/bin/env python3
"""E5 acceptance: receiver-only `others_held_apply` draws the held item's film prop on the right hand.

Two group-play copies on one loopback openstrand-server (friends rules), both with `others_gear` and `others_held` on.
Only s1 has `others_held_apply` on (the receiver); s0 is the apply-off control for the same wire. The sender draws the
anti-BT handgun through the kit's existing exact weapon-wheel recipe (`key 1`, `mouse 3000 2400`, `key 1+LMB`), and the
receiver's own log lines are the transport readback (`HELD sending right ITEM (CLASS)` on the sender,
`HELD player ID right: making PROPROP` / `PROPROP is in the hand` on the receiver).

Read-only receiver evidence: `held_read.py props BODY` walks the receiver's body of the sender and reports every direct
child whose resource path is a cutscene prop (`ds/entities/cinematics/`), its hand helper from its mover
(`MTP_R_Hand_a` / `MTP_L_Hand_a`), visibility, world position and its local offset from that verified hand helper. The
expected prop is the exact one from `held.cpp`'s table when the item is one of the eight models with a film prop;
otherwise the class prop the mod documents (a gun for a gun, a grenade for a grenade). A tool with no film prop (ladder,
builder, coating spray, strand, ...) is REPORTED as the exact unsupported item/class and the prop checks are skipped: no
other path is substituted. `HELD_SENDER_PAD` (pipe-separated pad lines) changes the draw for an item whose wheel
position is known.

`HELD_SHOTS=1` adds a D4 check while the equipped firearm and both bodies are still present. It starts from the `full`
save, moves both outdoors and draws the assault rifle (no shot leaves the handgun indoors). One copy fires through
`pad.script`, and fresh per-copy counters must show capture, delivery and replay with no return echo. The mod's bounded
`SHOTCAP`/`SHOTR` readouts then prove the tracer alignment: the replay origin is the shooter's drawn body root + the sent anchor
in its yaw frame (the same call `prepare()` makes), checked offline by `shots_align.py`. No target is on the line of fire
then, so the hit filter has nothing to drop.

`HELD_SHOTS=target` goes on from there: the receiver is moved onto the measured line of fire, 2.5 m in front of the muzzle, and
the sender fires again, aimed a little lower each time (three bursts at most). Hard: the receiver's `on our Sam dropped`
counter rises (the replayed bullets did reach his Sam) and his health and blood are the same as before.

Stages:
  draw     both copies draw the handgun (existing exact wheel recipe); hard: the sender logs the transport readback.
  identity s1 must log the prop being made and hung; `held_read.py` must find the exact film-prop path on the right hand
           helper, visible, with its local offset from the helper within 1.5 m and its world position within 2 m of the
           body. The same check on s0 (apply off) must find none and s0's log must say `would draw; others_held_apply is
           off`. An unsupported item is recorded (not substituted), and its prop checks are skips.
  cleanup  the sender moves far away (existing exact `puppet.ride goto` staging); s1 must positively report that the
           player is no longer near and that his body is no longer made (`OTHERS near 0 ... bodies made 0`), and a body
           it can still read must hold no film prop. `connected` is the presence count (a sample within 3 s) and is 0
           while the moved game loads, so it is not part of "his body is gone". Recorded with the exact reason when the
           move or the relay does not get there.
The shots stage is optional (`HELD_SHOTS=1`); its absence is not a check and is not written as a failed-looking flag.
The standard ending stops both recorded games, checks crash records, restores configs and verifies both slots and the
real saves.
"""
from feature_smoke import entry
entry('held', __doc__, __file__)
import json
import math
import os
import re
import time
import traceback

from group_live import Live, until
from shots_align import align as shots_align, shotcaps

# held.cpp Props: the eight items whose film prop is their own model (ds/entities/cinematics/...).
EXACT_PROPS = {
    'assault_rifle': 'ds/entities/cinematics/demo_apv_asr2_main_def_v04_def',
    'blood_grenade': 'ds/entities/cinematics/demo_grbl_main_def',
    'electrical_grenade': 'ds/entities/cinematics/demo_grdc_main_def',
    'grenade': 'ds/entities/cinematics/demo_grfl_main_def',
    'smoke_grenade': 'ds/entities/cinematics/demo_grsm_main_def',
    'multi_rod': 'ds/entities/cinematics/demo_mrod_main_def',
    'hand_gun': 'ds/entities/cinematics/demo_hag2_main_def',
    'shot_gun': 'ds/entities/cinematics/demo_shg2_main_def',
}
# propFor(..., true): the class fallback the mod actually uses when the item has no exact prop.
CLASS_PROPS = {
    'handgun': 'ds/entities/cinematics/demo_hag2_main_def',
    'maser': 'ds/entities/cinematics/demo_hag2_main_def',
    'long gun': 'ds/entities/cinematics/demo_apv_asr2_main_def_v04_def',
    'launcher': 'ds/entities/cinematics/demo_apv_asr2_main_def_v04_def',
    'grenade': 'ds/entities/cinematics/demo_grfl_main_def',
}
# The exact wheel recipe for the anti-BT handgun (docs/bts-carts.md "Weapon wheel").
DEFAULT_SENDER_PAD = ['key 1 1000', 'key 1 2000 mouse 3000 2400', 'key 1+LMB 300 mouse 3000 2400',
                      'key 1 300 mouse 3000 2400', 'wait 1500']
MAX_OFFSET_M = 1.5
MAX_BODY_DIST_M = 2.0
AWAY = ('1385.8', '247.3', '150')
# The shot run that worked (2026-12-10: 15 of 15 rounds captured, relayed and replayed): the `full` save's assault rifle,
# outdoors, loaded first, aimed a little up. ep3-28h's handgun in the distribution centre fires nothing.
SHOT_BASELINE = ('full', '--only', 'manualsave16')
SHOT_SENDER_PAD = ['key 1 1000', 'key 1 2000 mouse -3000 2400', 'key 1+LMB 300 mouse -3000 2400',
                   'key 1 300 mouse -3000 2400', 'wait 1500']
SHOT_AT = (('1145', '295', '165'), ('1185', '295', '165'))   # sender, receiver
SHOT_PAD = ['key R 500', 'wait 1800', 'key RMB 1200 mouse 0 -280', 'key RMB+LMB 2400', 'key RMB 400', 'wait 500']
SHOT_MODES = ('1', 'target')
# The hit filter's bursts: the same rifle, loaded again, each aimed lower than the one before (recoil and the first burst aim up).
TARGET_M = 2.5
TARGET_PADS = [['key R 500', 'wait 2500', 'key RMB 1200 mouse 0 %d' % dy, 'key RMB+LMB 1500', 'key RMB 400', 'wait 500'] for dy in (150, 150, 150)]
SAM_DROPPED = re.compile(r'^SHOTS sent .*, on our Sam dropped (\d+)', re.M)
SHOT_COUNTERS = re.compile(r'^SHOTS sent (\d+) heard (\d+) replayed (\d+) refused (\d+)\b', re.M)
# The game's own body census (mod_runtime_presence.cpp `OTHERS near N connected C bodies made M shown D`). A sender who
# moved away is `near 0` and his body is gone (`bodies made 0`). `connected` counts presence samples heard within 3 s
# and drops to 0 while the moved game loads, so it is not evidence either way about the body; `bodies made` is the
# positive read the cleanup requires.
BODIES_GONE = re.compile(r'^OTHERS near 0 connected \d+ bodies made 0\b', re.M)
# What the mod logs when its held-prop teardown asked the game to remove the prop entity (held.cpp nativeApi end).
PROP_CLEARED = re.compile(r'^HELD native entity (?:left the world|removal requested)\b', re.M)


def expected_prop(item, cls):
    """The film prop the mod would draw for ITEM/CLASS, or None when the item has none: the exact table first, then the
    documented class fallback. Never a substitute for a tool."""
    if item in EXACT_PROPS:
        return EXACT_PROPS[item]
    return CLASS_PROPS.get(cls)


def sender_pad(env=os.environ):
    raw = env.get('HELD_SENDER_PAD', '').strip()
    return [p.strip() for p in raw.split('|') if p.strip()] if raw else \
        list(SHOT_SENDER_PAD if env.get('HELD_SHOTS') in SHOT_MODES else DEFAULT_SENDER_PAD)


def parse_sending(text):
    """The sender's transport readback: (item, class) of the last `HELD sending right ...` line, or None."""
    found = re.findall(r'^HELD sending right (\S+) \((\w[\w ]*)\) left ', text, re.M)
    return found[-1] if found else None


def parse_garment(text, player):
    """The body address `GEARBODY player ID body DEC` of a player, or 0."""
    found = re.findall(r'^GEARBODY player %d body (\d+)$' % player, text, re.M)
    return int(found[-1]) if found else 0


def bodies_gone(text):
    """Whether a game has positively reported that nobody else is near and no other body is made: the cleanup read. A
    line with a body still made (`bodies made 1`), or with the body state missing, is not that read."""
    return bool(BODIES_GONE.search(text))


def prop_cleared(text):
    """Whether the mod logged its held-prop teardown asking the game to remove the prop (recorded as evidence, not a
    check: the game may unload the body and the prop with it before the mod's next tick)."""
    return bool(PROP_CLEARED.search(text))


def shots_report(shots):
    """The report marker of the optional D4 shot stage: present only when HELD_SHOTS asked for it. It is a mode marker,
    not a check, so an unrequested stage is never written as a `false` that a failed run's summary lists."""
    return {'shots_requested': True} if shots else {}


def shot_counters(text):
    match = list(SHOT_COUNTERS.finditer(text))
    return dict(zip(('sent', 'heard', 'replayed', 'refused'), map(int, match[-1].groups()))) if match else None


def sam_dropped(text):
    """The receiver's count of replayed hits dropped on his own Sam, from the last `SHOTS` line, or None."""
    found = SAM_DROPPED.findall(text)
    return int(found[-1]) if found else None


def body_shown(text):
    """Whether the last body census of a log has the other player's body made and shown."""
    rows = re.findall(r'^OTHERS near \d+ connected \d+ bodies made \d+ shown \d+', text, re.M)
    return bool(rows) and rows[-1].endswith('bodies made 1 shown 1')


def in_line_of_fire(cap, metres=TARGET_M):
    """The place METRES in front of a captured shot's muzzle, level with it (`goto` lets the porter down), as text."""
    x, y, z = cap['origin']; dx, dy, _ = cap['dir']; flat = math.hypot(dx, dy)
    if flat < .5: raise ValueError('the shot does not go along the ground')
    return tuple('%.2f' % v for v in (x + dx / flat * metres, y + dy / flat * metres, z))


def unhurt(before, after):
    """Whether the porter lost no health and no blood between two `bossprobe_read actors` reads. None: one was not read."""
    def row(r):
        health = (r or {}).get('porter_health') or {}
        # The porter has no destructible part (`d` 0): his blood is his health. One that is there must be read.
        return 0. if health.get('d') == '0x0' else health.get('damage'), ((r or {}).get('porter_blood') or {}).get('value')
    rows = [row(before), row(after)]
    if any(None in row for row in rows): return None
    return rows[1][0] <= rows[0][0] + .01 and rows[1][1] >= rows[0][1] - .01


def shot_transfer(before, after):
    if not all(row is not None for row in (*before, *after)):
        return None
    sender, receiver = ({key: a[key] - b[key] for key in b} for b, a in zip(before, after))
    if any(value < 0 for row in (sender, receiver) for value in row.values()):
        return None
    return {
        'sender': sender,
        'receiver': receiver,
        'matched': sender['sent'] > 0 and sender['sent'] == receiver['heard'] == receiver['replayed'],
        'no_echo': sender['heard'] == sender['replayed'] == receiver['sent'] == 0,
        'no_refusal': sender['refused'] == receiver['refused'] == 0,
    }


def run():
    live = Live('held', __import__('sys').argv[1], 48027)
    runtime, mods, originals = live.runtime, live.mods, live.originals
    check, report, ds, log = live.check, live.report, live.ds, live.log
    sender, receiver = 0, 1
    sender_id, receiver_id = 201, 202
    shots = os.environ.get('HELD_SHOTS') in SHOT_MODES
    target = os.environ.get('HELD_SHOTS') == 'target'

    def configure(c, slot):
        c.update(others_gear=True, others_held=True, others_carry=4, others_held_apply=(slot == receiver))
        if shots:
            c.update(shot_sync=True, hostile=False, puppet_probe=True)

    def pad(slot, lines):
        return live.pad_done(slot, lines, timeout=60)

    def body_of(slot, player):
        mark = len(log(slot))
        ds(slot, 'cmd', 'puppet.cargo', 'gear', '9')
        body = until(lambda: parse_garment(log(slot)[mark:], player), 12, .25)
        rows = log(slot)[mark:]
        report['gearbody_s%d' % slot] = rows[-400:]
        return body

    def props(slot, body):
        return live.runtime.reader(slot, 'held_read.py', 'props', hex(body))

    def shown(slot, mark=0):
        return until(lambda: re.search(r'OTHERS near 1 connected 1 bodies made 1 shown 1', log(slot)[mark:]), 90, 2)

    def shown_now(slot):
        """The census line is written when it changes: the last one says what holds now."""
        return until(lambda: body_shown(log(slot)), 60, 1)

    report['sender_pad'] = sender_pad()
    report.update(shots_report(shots))
    sending = report['sender_transport'] = None
    try:
        live.setup(configure, baseline=SHOT_BASELINE if shots else ('ep3-28h',))
        live.require('both_see_each_other', all(shown(s) for s in (sender, receiver)))
        if shots:
            for s, at in zip((sender, receiver), SHOT_AT):
                mark = len(log(s))
                ds(s, 'cmd', 'puppet.ride', 'on'); ds(s, 'cmd', 'puppet.ride', 'goto', *at)
                live.require(f'shots_outdoors_s{s}', bool(until(lambda: 'RIDE goto done' in log(s)[mark:], 60, 1)))
            time.sleep(20)   # the ground and the game event after the move
            live.require('shots_see_each_other_outdoors', all(shown(s, len(log(s))) for s in (sender, receiver)))
            pad(sender, ['key W 800', 'wait 1500'])
        draw_mark = {s: len(log(s)) for s in (sender, receiver)}
        empty_mark = {s: len(log(s)) for s in (sender, receiver)}

        with live.stage('draw'):
            results = [pad(s, sender_pad()) for s in (sender, receiver)]
            report['draw_pad_results'] = dict((f's{s}', r) for s, r in zip((sender, receiver), results))
            sending = until(lambda: parse_sending(log(sender)[draw_mark[sender]:]), 30, 1)
            report['sender_transport'] = sending
            live.require('sender_transport_readback', bool(sending))
            item, cls = sending
            expected = expected_prop(item, cls)
            report['held_item'] = dict(item=item, cls=cls, expected_prop=expected)
            if expected is None:
                report['unsupported_resource'] = dict(
                    item=item, cls=cls,
                    resource=('ds/entities/weapons/' + item) if item not in ('other', '-') else item + ' (' + cls + ')',
                    why='no film prop in held.cpp for this item/class; no path is substituted')
                live.skip('film_prop_resource', f'{item} ({cls}): no film prop; reported, not substituted')

        if shots:
            live.require('shots_firearm_equipped', cls in ('handgun', 'long gun') and item not in ('-', 'other'))

            def baseline_shot_counters():
                current = [shot_counters(log(s)) for s in live.slots]
                return current if all(current) else None

            before = until(baseline_shot_counters, 45, .5)
            report['shot_counters_before'] = before
            live.require('shots_baseline_read', bool(before))
            marks = {s: len(log(s)) for s in live.slots}
            pad_result = pad(sender, SHOT_PAD)
            report['shot_pad_result'] = pad_result
            live.require('shots_pad_finished', (pad_result or '').startswith('PAD script finished'))

            def fresh_shot_transfer():
                after = [shot_counters(log(s)[marks[s]:]) for s in live.slots]
                flow = shot_transfer(before, after)
                report['shot_transfer'] = flow
                return flow if flow and flow['matched'] else None

            transfer = until(fresh_shot_transfer, 70, .5)
            live.require('shots_capture_delivery_and_replay', bool(transfer))
            live.check('shots_no_return_echo', transfer['no_echo'])
            live.check('shots_no_refusals', transfer['no_refusal'])
            # D4 tracer alignment: the receiver's replay origin against its own drawn body root + the sent anchor (shots_align.py).
            a = shots_align(log(sender)[marks[sender]:], log(receiver)[marks[receiver]:])
            report['shot_tracer'] = a
            report['shot_hits_dropped'] = [int(m.group(1)) if (m := re.search(r'hits dropped (\d+)', log(s))) else None for s in live.slots]
            if a['pairs']:
                live.check('shots_tracer_aligned', a['ok'])
            else:
                live.skip('shots_tracer_aligned', a['why'] or 'no anchored replay pair: an older build, or the replay came from another source')

        if target:
            with live.stage('target'):
                caps = shotcaps(log(sender)[marks[sender]:])
                live.require('target_line_of_fire_known', bool(caps))
                at = in_line_of_fire(caps[min(caps)])
                report['target_at'] = at
                mark = len(log(receiver))
                ds(receiver, 'cmd', 'puppet.ride', 'on'); ds(receiver, 'cmd', 'puppet.ride', 'goto', *at)
                live.require('target_in_place', bool(until(lambda: 'RIDE goto done' in log(receiver)[mark:], 60, 1)))
                time.sleep(8)   # his place reaches the sender, and he stands
                live.require('target_seen', bool(shown_now(sender)))

                def health():
                    return live.runtime.reader(receiver, 'bossprobe_read.py', 'actors', '1')
                dropped = until(lambda: sam_dropped(log(receiver)), 45, 1) if sam_dropped(log(receiver)) is None else sam_dropped(log(receiver))
                first = health()
                report['target_before'] = dict(dropped=dropped, health=first.get('porter_health'), blood=first.get('porter_blood'))
                hits = None
                for lines in TARGET_PADS:
                    mark = len(log(receiver))
                    live.require('target_pad_finished', (pad(sender, lines) or '').startswith('PAD script finished'))
                    until(lambda: sam_dropped(log(receiver)[mark:]) is not None, 45, 1)
                    time.sleep(1)
                    now_dropped = sam_dropped(log(receiver))
                    hits = None if None in (now_dropped, dropped) else now_dropped - dropped
                    if hits: break
                last = health()
                report['target_after'] = dict(hits=hits, health=last.get('porter_health'), blood=last.get('porter_blood'))
                live.check('shots_hit_our_sam_and_dropped', bool(hits))
                live.check('shots_do_not_hurt', unhurt(first, last) is True)

        if expected is not None:
            with live.stage('identity'):
                receiving = until(lambda: re.search(r'^HELD player %d right: making (\S+)' % sender_id,
                                                    log(receiver)[empty_mark[receiver]:], re.M), 40, 1)
                hung = until(lambda: re.search(r'^HELD player %d right: (\S+) is in the hand' % sender_id,
                                               log(receiver)[empty_mark[receiver]:], re.M), 40, 1)
                report['receiver_lines'] = [l for l in log(receiver)[empty_mark[receiver]:].splitlines()
                                            if l.startswith('HELD ')][-12:]
                live.require('receiver_made_prop', bool(receiving))
                live.require('receiver_hung_prop', bool(hung))
                body_rx = body_of(receiver, sender_id)
                report['receiver_body'] = body_rx
                live.require('receiver_body_found', bool(body_rx))
                # Two games on one PC: the sender's game may run slowly behind the other window, his place goes stale and his
                # body (with its prop) blinks off for a moment. The prop must be seen shown within 20 s, not at one read.
                last = {}

                def shown_prop():
                    last['seen'] = props(receiver, body_rx)
                    return (last['seen'].get('right') or {}).get('visible') is True
                report['prop_shown_in_time'] = bool(until(shown_prop, 20, .5))
                seen = last['seen']
                report['receiver_props'] = seen
                right = seen.get('right') or {}
                live.check('prop_right_hand_exact', right.get('path') == expected)
                live.check('prop_helper_is_hand', right.get('helper') == 'MTP_R_Hand_a')
                live.check('prop_visible', right.get('visible') is True)
                live.check('prop_near_verified_joint',
                           right.get('offset_m') is not None and right['offset_m'] <= MAX_OFFSET_M
                           and right.get('dist_m') is not None and right['dist_m'] <= MAX_BODY_DIST_M)
                # Apply-off control on the same wire: s0 receives the receiver's held item and logs it, but draws nothing.
                body_ctl = body_of(sender, receiver_id)
                control = props(sender, body_ctl) if body_ctl else {'props': [], 'count': 0}
                report['control_body'] = body_ctl
                report['control_props'] = control
                live.check('apply_off_control_no_prop', bool(body_ctl) and control.get('count') == 0)
                live.check('apply_off_control_logged', bool(re.search(
                    r'^HELD player %d holds right %s.*would draw; others_held_apply is off' % (receiver_id, re.escape(item)),
                    log(sender)[draw_mark[sender]:], re.M)))

            with live.stage('cleanup'):
                try:
                    ds(sender, 'cmd', 'puppet.ride', 'goto', *AWAY)
                except Exception as error:
                    report['cleanup_move_error'] = str(error)[-200:]
                gone = until(lambda: bodies_gone(log(receiver)[empty_mark[receiver]:]), 60, 2)
                body_after = body_of(receiver, sender_id)
                after = props(receiver, body_after) if body_after else {'props': [], 'count': 0}
                report['cleanup_body'] = body_after
                report['cleanup_props'] = after
                report['cleanup_mod_cleared'] = prop_cleared(log(receiver)[empty_mark[receiver]:])
                live.check('cleanup_body_gone', bool(gone))
                live.check('cleanup_prop_removed', bool(gone) and after.get('count') == 0)

        with live.stage('clean'):
            report['alive'] = live.alive()
            launches = runtime.started or [(s, runtime.active[s]) for s in live.slots]
            report['no_crash_records'] = all(runtime.no_faults(s, launches) for s in live.slots)
            live.check('alive', report['alive'])
            live.check('no_crash_records', report['no_crash_records'])
    except (Exception, SystemExit, KeyboardInterrupt):
        live.ok = False
        report['error'] = traceback.format_exc()[-1600:]
    finally:
        runtime.cleanup(mods, originals, check)
        unsupported = bool(report.get('unsupported_resource'))
        report['ending'] = runtime.ending
        report['pass'] = bool(live.ok)
        report['live_verified'] = bool(live.ok and not unsupported)
        report['outcome'] = ('skipped' if unsupported else 'passed') if live.ok else 'failed'
        report['seconds'] = round(time.monotonic() - live.started, 1)
        print(json.dumps(report, indent=2))
    return 0 if live.ok else 1


if __name__ == '__main__':
    __import__('sys').exit(run())
