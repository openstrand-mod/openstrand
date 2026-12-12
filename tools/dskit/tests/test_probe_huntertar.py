"""Game-free checks of kit/probe_huntertar.py (read-only A5 observation probe for nonempty hunter tar and crowd records):
options validation, HUNTERTAR/BTPROBE/bt.py/unitcensus parsers, release edge logic, RTTI class cross-checks, dskit
registration, safety/network-policy invariants, dry-run plan, and full fake-game scenarios including mutants that must
fail (refused pin, busy SRW lock, empty active lists, missed catch deadline, pre-catch free/detached log lines).
"""
import atexit
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

TESTS = Path(__file__).resolve().parent
KIT = TESTS.parent / 'kit'
sys.path.insert(0, str(KIT))
sys.path.insert(0, str(TESTS))

_HOME = tempfile.mkdtemp(prefix='dskit-huntertar-test-')
atexit.register(shutil.rmtree, _HOME, True)
CFG = os.path.join(_HOME, 'dskit.json')
Path(CFG).write_text(json.dumps(dict(state=os.path.join(_HOME, 'state'))))
os.environ['DSKIT_CONFIG'] = CFG

import probe_huntertar as ht  # noqa: E402
from probekit import Stop  # noqa: E402

EMPTY_HT_LINES = [
    'HUNTERTAR manager=0x200000 class=unknown hands=0 strength=0 level=0 grab=0 activeArea=0x0 gold=0',
    'HUNTERTAR tars read count=0 read=0',
    'HUNTERTAR crowds read count=0 read=0',
    'HUNTERTAR gazer manager=0x300000 voidout=0x9999 concentration=0.1',
    'HUNTERTAR unknown: hunter manager class unknown (no RTTI/vtable in the pinned layout)',
]

NONEMPTY_HT_LINES = [
    'HUNTERTAR manager=0x200000 class=unknown hands=2 strength=0.75 level=1.1 grab=1 activeArea=0x700020 gold=0',
    'HUNTERTAR tars read count=1 read=1',
    'HUNTERTAR tar 0 pos=669.50,253.25,174.10 radius=7.50 height=2.00',
    'HUNTERTAR crowds read count=1 read=1',
    'HUNTERTAR crowd 0 comp=0x600000 vtable=0x3da7f58 class=proven local=1 complete=1 target=0x2000a actorbits=1 noactor=0 kind=1 kindname=blocker '
    'state=1 flag=0 members=3 centre=669.50,253.25,174.10 radius=12.00 tarpos=669.50,253.25,174.10 tarradius=10.00 tarheight=0.00',
    'HUNTERTAR gazer manager=0x300000 voidout=0x9999 concentration=0.85',
    'HUNTERTAR unknown: hunter manager class unknown (no RTTI/vtable in the pinned layout)',
]

BUSY_HT_LINES = [
    'HUNTERTAR manager=0x200000 class=unknown hands=2 strength=0.75 level=1.1 grab=1 activeArea=0x700020 gold=0',
    'HUNTERTAR tars busy count=0 read=0',
    'HUNTERTAR crowds busy count=0 read=0',
    'HUNTERTAR gazer manager=0x300000 voidout=0x9999 concentration=0.85',
    'HUNTERTAR unknown: hunter manager class unknown (no RTTI/vtable in the pinned layout)',
    'HUNTERTAR unknown: tar list refused: busy',
    'HUNTERTAR unknown: crowd list refused: busy',
]

BT_ACTIVE_TEXT = (
    'gazer manager 300000 timefall 1 sampled at 668.0,252.0,175.0\n'
    'registered areas 3\n'
    'active areas 1\n'
    'live gazers 12\n'
    '  gazer 1a0001 lod 2 at 672.0,255.0,174.0 flags 92251 life 100 uuid aabbccddeeff\n'
    '  gazer 1a0002 lod 2 at 660.0,248.0,174.0 flags a0251 life 100 uuid 112233445566\n'
    'catcher manager 400000 territories streamed 1 records 0 cleared spheres 0\n'
    'hunter manager 200000 crowd 0\n'
)

BT_ACTIVE_HANDS_TEXT = BT_ACTIVE_TEXT.replace('hunter manager 200000 crowd 0', 'hunter manager 200000 crowd 700020')

BTPROBE_BASELINE_LINES = [
    'BTPROBE row=bt id=1 kind=gazer actor=0x800100 uuid=aabbccddeeff00112233445566778899 entity=0x810000 dist=5.2 lod=2 flags=0xa0251 phase=1 components=DSGazerNoPerceptionKnowledgeComponent@0x3da5528',
    'BTPROBE row=end bts=1 all=12 unplaced=0 near_m=150 porter=668.00,252.00,175.00',
]

BTPROBE_ACTIVE_LINES = [
    'BTPROBE row=bt id=1 kind=hands entity=0x700000 dist=0.8 crowd_state=1 crowd_centre=669.50,253.25,174.10 components=DSHunterCrowdComponent@0x3d04160,TransformComponent@0x3a00010',
    'BTPROBE row=bt id=2 kind=gazer actor=0x800100 uuid=aabbccddeeff00112233445566778899 entity=0x810000 dist=2.1 lod=2 flags=0x92251 phase=2 components=DSGazerNoPerceptionKnowledgeComponent@0x3da5528',
    'BTPROBE row=end bts=2 all=13 unplaced=0 near_m=150 porter=669.50,253.25,174.10',
]

ENTITY_DUMP = dict(
    entity='0x700000',
    vtable='0x3d04160',
    cls='DSHunterCrowdEntity',
    parent='0x0',
    component_count=2,
    components=[
        dict(at='0x600000', vtable='0x3d04160', cls='DSHunterCrowdComponent', owner='0x700000', byte_211=0),
        dict(at='0x600800', vtable='0x3a00010', cls='TransformComponent', owner='0x700000', byte_211=0),
    ],
)

UNITCENSUS_LINE = 'UNITCENSUS json ' + json.dumps(dict(
    units=[
        dict(**{'class': 'Gazer'}, uuid='bb' * 16, location='ds/entities/bt/gazer', live=12),
        dict(**{'class': 'Catcher'}, uuid='cc' * 16, location='ds/entities/bt/catcher', live=0),
    ],
    catcher=dict(records=[], territories=[dict(uuid='aa' * 16, type='quad')]),
))


class FakeClock:
    def __init__(self):
        self.t = 100.0

    def monotonic(self):
        return self.t

    def advance(self, dt):
        self.t += dt


class FakeWalker:
    """Fake walkto.py Popen that advances a fake game's log while polled."""

    def __init__(self, on_poll):
        self.on_poll = on_poll
        self.done = False
        self.killed = False
        self.polls = 0

    def poll(self):
        self.polls += 1
        if not self.done and self.on_poll(self.polls):
            self.done = True
        return 0 if self.done else None

    def kill(self):
        self.killed = True
        self.done = True

    def communicate(self, timeout=5):
        return ('{"at": [669.5, 253.2], "distance": 0.7}\n', '')


class FakeProbe:
    """In-memory Probe harness for testing probe_huntertar steps without launching a game."""

    def __init__(self, scenario='happy'):
        self.scenario = scenario
        self.dry = False
        self.tag = 't1'
        self.name = 'huntertar'
        self.run_tag = 't1-huntertar'
        self.game_tag = 't1-huntertar'
        self.TOOLS = KIT
        self.report = dict(steps=[])
        self.step = None
        self.selected = ['area', 'baseline', 'hunt']
        self.clock = FakeClock()
        self.log_text = ''
        self.commands = []
        self.pads = []
        self.readers = []
        self.walkers = []
        self.in_hunt = False
        self.caught = False
        self.released = False
        self.dead = False
        self.huntertar_calls = 0

    def emit(self, *lines):
        self.log_text += ''.join(l + '\n' for l in lines)

    def log(self):
        return self.log_text

    def mark(self):
        return len(self.log_text)

    def alive(self):
        return True

    def faults(self):
        return 0

    def flush(self):
        pass

    def sleep(self, secs):
        self.clock.advance(secs)
        # During the active burst or post-hunt wait, progress the state machine on sleeps.
        if self.scenario == 'happy':
            if self.in_hunt and not self.caught and self.huntertar_calls >= 2:
                self.caught = True
                self.emit('VITALS known=1 dead=0 caught=1 crouch=0')
            elif self.caught and not self.released and self.huntertar_calls >= 4:
                self.released = True
                self.in_hunt = False
                self.caught = False
                self.emit(
                    'VITALS known=1 dead=0 caught=0 crouch=0',
                    'HANDSWATCH state: timefall 1, active BT areas 1, live gazers 12, porter free, crowd held 0x0 attached 0x0',
                )
        elif self.scenario == 'caught_only':
            if self.caught and not self.released and self.huntertar_calls >= 4:
                self.released = True
                self.in_hunt = False
                self.caught = False
                self.emit(
                    'VITALS known=1 dead=0 caught=0 crouch=0',
                    'HANDSWATCH state: timefall 1, active BT areas 1, live gazers 12, porter free, crowd held 0x0 attached 0x0',
                )
        elif self.scenario == 'die_during_catch':
            if self.caught and not self.dead and self.huntertar_calls >= 2:
                self.dead = True
                self.emit('VITALS known=1 dead=1 caught=0 crouch=0')
        elif self.scenario == 'pre_catch_free_then_caught':
            if self.in_hunt and not self.caught and self.huntertar_calls >= 2:
                self.caught = True
                self.emit('VITALS known=1 dead=0 caught=1 crouch=0')
            elif self.caught and not self.released and self.huntertar_calls >= 4:
                self.released = True
                self.in_hunt = False
                self.caught = False
                self.emit(
                    'VITALS known=1 dead=0 caught=0 crouch=0',
                    'HANDSWATCH state: timefall 1, active BT areas 1, live gazers 12, porter free, crowd held 0x0 attached 0x0',
                )

    def record(self, what, command, lines, verdict, kind='read-only', stop=None, **extra):
        rec = dict(step=self.step, what=what, command=command, lines=lines, verdict=verdict, kind=kind, **extra)
        self.report['steps'].append(rec)
        if stop and verdict not in ('ok', 'skipped'):
            raise Stop(f'{verdict} after: {what}')
        return rec

    def ride(self, verb, *at, wait=8):
        self.commands.append(('puppet.ride', [verb, *map(str, at)]))
        self.emit(f'RIDE {verb} done')
        self.clock.advance(wait)
        return self.record(f'puppet.ride {verb}', f'cmd puppet.ride {verb}', [f'RIDE {verb} done'], 'ok')

    def pad(self, what, *lines, wait=True, stop=None, **kw):
        self.pads.append(list(lines))
        self.emit('PAD script finished')
        return self.record(what, 'pad ' + ' | '.join(lines), ['PAD script finished'], 'ok', kind='input', stop=stop), ''

    def command(self, what, file, verb, expect, bad=None, capture=None, secs=15, kind='read-only', stop=None, settle=1.0, **extra):
        verb = [str(v) for v in verb]
        self.commands.append((file, verb))
        mark = len(self.log_text)
        if verb[0] == 'rain':
            self.emit(f'WEATHER test: rain for {verb[1]} s at 668,252 placed')
        elif verb[0] == 'handswatch':
            if verb[1] == 'on':
                self.emit('HANDSWATCH on: the hunter manager, its crowd and the BT state logged on change, twice a second')
                if self.scenario == 'pre_catch_free_then_caught':
                    # Emit pre-catch free + detached lines BEFORE any hunt trigger.
                    self.emit(
                        'VITALS known=1 dead=0 caught=0 crouch=0',
                        'HANDSWATCH state: timefall 1, active BT areas 1, live gazers 12, porter free, crowd held 0x0 attached 0x0',
                    )
            else:
                self.emit('HANDSWATCH off')
        elif verb[0] == 'huntertar':
            self.huntertar_calls += 1
            if self.scenario == 'refused_pins' and self.huntertar_calls >= 2:
                self.emit('HUNTERTAR refused: pinned code differs: tar_read mismatch')
            elif self.scenario == 'busy_lock' and (self.in_hunt or self.caught):
                self.emit(*BUSY_HT_LINES)
            elif self.scenario == 'empty_active':
                self.emit(*EMPTY_HT_LINES)
            elif self.in_hunt or self.caught:
                self.emit(*NONEMPTY_HT_LINES)
            else:
                self.emit(*EMPTY_HT_LINES)
        elif verb[:2] == ['btprobe', 'list']:
            if self.in_hunt or self.caught:
                self.emit(*BTPROBE_ACTIVE_LINES)
            else:
                self.emit(*BTPROBE_BASELINE_LINES)
        elif verb[0] == 'unitcensus':
            self.emit(UNITCENSUS_LINE)
        new = self.log_text[mark:]
        lines = [l for l in new.splitlines() if re.search(capture or expect, l)]
        verdict = 'unexpected' if (bad and re.search(bad, new, re.M)) else 'ok' if re.search(expect, new, re.M) else 'no line'
        return self.record(what, f"cmd {file} {' '.join(verb)}", lines, verdict, kind=kind, stop=stop, **extra), new

    def reader(self, script, *args):
        self.readers.append((script, list(args)))
        if script == 'bt.py':
            return BT_ACTIVE_HANDS_TEXT if (self.in_hunt or self.caught) else BT_ACTIVE_TEXT
        if script == 'group_play_read.py' and args[:1] == ('entitydump',):
            return json.dumps(ENTITY_DUMP)
        return ''

    def start_walker(self, p, gx, gy):
        def on_poll(n):
            if self.scenario == 'timeout':
                self.clock.advance(40.0)
                return True
            if n == 2:
                if self.scenario in ('happy', 'refused_pins', 'busy_lock', 'empty_active', 'pre_catch_free_then_caught'):
                    self.in_hunt = True
                    self.emit(
                        'HANDSWATCH hunting gazer 0x800100 at 3 m (state 2)',
                        'HANDSWATCH state: timefall 1, active BT areas 1, live gazers 12, porter free, crowd held 0x0 attached 0x700020',
                    )
                elif self.scenario in ('caught_only', 'die_during_catch'):
                    self.in_hunt = True
                    self.caught = True
                    self.emit('VITALS known=1 dead=0 caught=1 crouch=0')
            return n >= 5
        w = FakeWalker(on_poll)
        self.walkers.append(w)
        return w


def run_fake(scenario, env=None):
    p = FakeProbe(scenario)
    opts = ht.options(dict(
        HUNTERTAR_ARRIVE_S='0',
        HUNTERTAR_BT_WAIT='10',
        HUNTERTAR_CATCH_SECONDS='60',
        HUNTERTAR_MAX_WALKS='3',
        HUNTERTAR_WALK_SECS='30',
        HUNTERTAR_BURST_SAMPLES='3',
        HUNTERTAR_BURST_PERIOD='1',
        HUNTERTAR_POST_WAIT='10',
        **(env or {}),
    ))
    stopped = None
    with patch.object(ht, 'O', opts), \
         patch.object(ht.time, 'monotonic', p.clock.monotonic), \
         patch.object(ht, '_start_walker', p.start_walker):
        try:
            for name, _kind, _summary, fn in ht.STEPS:
                if name in p.selected:
                    p.step = name
                    fn(p)
        except Stop as err:
            stopped = str(err)
    json.dumps(p.report)
    return p, stopped


class Pure(unittest.TestCase):
    def test_options_defaults_and_validation(self):
        o = ht.options({})
        self.assertEqual(o['bt_at'], (668.0, 252.0, 175.0))
        self.assertEqual((o['rain_s'], o['catch_seconds'], o['max_walks'], o['burst_samples']), (900, 600.0, 12, 3))
        self.assertTrue(o['entity_dump'] and o['unitcensus'])
        custom = ht.options(dict(HUNTERTAR_BT_AT='1,2,3', HUNTERTAR_BURST_SAMPLES='5', HUNTERTAR_ENTITY_DUMP='0'))
        self.assertEqual(custom['bt_at'], (1.0, 2.0, 3.0))
        self.assertEqual(custom['burst_samples'], 5)
        self.assertFalse(custom['entity_dump'])
        for bad in (
            dict(HUNTERTAR_BT_AT='1 2'),
            dict(HUNTERTAR_BT_AT='nan 2 3'),
            dict(HUNTERTAR_RAIN_S='10'),
            dict(HUNTERTAR_CATCH_SECONDS='5'),
            dict(HUNTERTAR_BURST_SAMPLES='0'),
            dict(HUNTERTAR_BURST_SAMPLES='99'),
            dict(HUNTERTAR_BURST_PERIOD='0.1'),
            dict(HUNTERTAR_ENTITY_DUMP='yes'),
            dict(HUNTERTAR_UNITCENSUS='2'),
        ):
            with self.assertRaises(ValueError, msg=bad):
                ht.options(bad)

    def test_parsers_empty_nonempty_busy_and_refused(self):
        empty = ht.parse_huntertar(EMPTY_HT_LINES)
        self.assertTrue(empty['empty_clean'])
        self.assertFalse(empty['nonempty_tars'])
        self.assertFalse(empty['nonempty_crowds'])
        self.assertEqual(empty['manager_class'], 'unknown')
        self.assertEqual(empty['gazer']['voidout'], '0x9999')

        full = ht.parse_huntertar(NONEMPTY_HT_LINES)
        self.assertTrue(full['nonempty_tars'])
        self.assertTrue(full['nonempty_crowds'])
        self.assertFalse(full['empty_clean'])
        self.assertEqual(full['tars'][0]['radius'], 7.5)
        self.assertEqual(full['crowds'][0]['comp'], '0x600000')
        c = full['crowds'][0]
        self.assertTrue(c['local'] and c['target_has_actor_bits'])
        self.assertFalse(c['target_is_no_actor'])
        self.assertTrue(c['class_proven'])
        self.assertEqual((c['kind'], c['kind_name'], c['state'], c['flag'], c['members']), (1, 'blocker', 1, 0, 3))
        self.assertEqual(c['tar']['radius'], 10.0)
        self.assertEqual(ht.active_entity_from_area(full['active_area']), '0x700000')

        # The game's own test is the 0x1fe000 mask, not `target != NoActor`: live target 0 is no target at all.
        zero = [l.replace('target=0x2000a actorbits=1 noactor=0', 'target=0x0 actorbits=0 noactor=0')
                for l in NONEMPTY_HT_LINES]
        z = ht.parse_huntertar(zero)['crowds'][0]
        self.assertFalse(z['target_has_actor_bits'])
        self.assertFalse(z['target_is_no_actor'])
        self.assertFalse(z['target_has_actor_bits_expected'])

        busy = ht.parse_huntertar(BUSY_HT_LINES)
        self.assertEqual((busy['tar_status'], busy['crowd_status']), ('busy', 'busy'))
        self.assertFalse(busy['nonempty_tars'] or busy['nonempty_crowds'] or busy['empty_clean'])

        refused = ht.parse_huntertar(['HUNTERTAR refused: pinned code differs: tar_read'])
        self.assertIn('pinned code differs', refused['refused'])
        self.assertFalse(refused['nonempty_tars'] or refused['empty_clean'])

    def test_btprobe_bt_unitcensus_and_cross_check(self):
        bt_info = ht.parse_bt(BT_ACTIVE_HANDS_TEXT)
        self.assertEqual((bt_info['active_areas'], bt_info['live_gazers'], len(bt_info['lod2_gazers'])), (1, 12, 2))
        self.assertEqual(bt_info['hunter_crowd'], '0x700020')

        btp = ht.parse_btprobe(BTPROBE_ACTIVE_LINES)
        self.assertEqual((len(btp['hands']), len(btp['gazers']), len(btp['catchers'])), (1, 1, 0))
        self.assertEqual(btp['hands'][0]['components'][0]['cls'], 'DSHunterCrowdComponent')

        snap = ht.parse_huntertar(NONEMPTY_HT_LINES)
        xc = ht.cross_check([snap], [btp], [ENTITY_DUMP])
        self.assertTrue(xc['active_area_matches_hands_entity'])
        self.assertEqual(xc['hands_entities'], ['0x700000'])
        self.assertEqual(len(xc['crowd_class_matches']), 1)
        m = xc['crowd_class_matches'][0]
        self.assertTrue(m['entity_match'] and m['class_proven'])
        self.assertEqual((m['comp'], m['cls'], m['owner']), ('0x600000', 'DSHunterCrowdComponent', '0x700000'))

        # A pose-only dump (the old `group_play_read.py entity`) has no component addresses, so the pointer cannot
        # match: this is the live "component pointer did not match an entity snapshot" observation, not a data mismatch.
        pose_only = {k: v for k, v in ENTITY_DUMP.items() if k != 'components'}
        xc_pose = ht.cross_check([snap], [btp], [pose_only])
        self.assertFalse(xc_pose['crowd_class_matches'][0]['entity_match'])
        # A line whose actor flag disagrees with the 0x1fe000 mask is recorded, never silently trusted.
        bad = [l.replace('target=0x2000a actorbits=1', 'target=0x2000a actorbits=0') for l in NONEMPTY_HT_LINES]
        summary = ht.summarise(dict(baseline=ht.parse_huntertar(EMPTY_HT_LINES),
                                    active_samples=[ht.parse_huntertar(bad)], after=None))
        self.assertTrue(any('disagrees with the 0x1fe000 mask' in u for u in summary['unknowns']))
        self.assertFalse(ht.target_has_actor_bits(0))
        self.assertTrue(ht.target_has_actor_bits(ht.NO_ACTOR))

        # The crowd's own TarRecord (+0x288) is how a tar row survives a release: a matching row is tagged with its
        # comp, a different one is not.
        full = ht.parse_huntertar(NONEMPTY_HT_LINES)
        own = dict(pos=[669.50, 253.25, 174.10], radius=10.0, height=0.0)
        self.assertEqual(ht.crowd_owning_tar(own, full['crowds']), '0x600000')
        other = dict(pos=[700.0, 253.25, 174.10], radius=10.0, height=0.0)
        self.assertIsNone(ht.crowd_owning_tar(other, full['crowds']))

        uc = ht.parse_unitcensus([UNITCENSUS_LINE])
        self.assertTrue(uc['parsed'])
        self.assertEqual(uc['classes']['Gazer']['live'], 12)
        self.assertEqual(uc['territories'], 1)

    def test_the_two_a5_verdicts_are_single_readable_booleans(self):
        # Active capture needs all three: the hunt attached, the manager's activeArea weak pointer resolving to the
        # hands entity, and a nonempty crowd record. Ownership needs a tar row tagged as the crowd's own TarRecord.
        # The manager tar row is the crowd's own TarRecord: the same place and the same radius (the fixture's manager
        # row otherwise carries a different radius, which is a different record and must stay untagged).
        own_lines = [l.replace('radius=7.50 height=2.00', 'radius=10.00 height=0.00') for l in NONEMPTY_HT_LINES]
        snap = ht.parse_huntertar(own_lines)
        btp = ht.parse_btprobe(BTPROBE_ACTIVE_LINES)
        proven = ht.summarise(dict(transitions_seen=['area_active', 'hunt_attached', 'caught', 'released'],
                                   baseline=ht.parse_huntertar(EMPTY_HT_LINES), active_samples=[snap],
                                   active_btprobe=[btp], entity_dumps=[ENTITY_DUMP], after=None))
        self.assertTrue(proven['hunt_attached_observed'])
        self.assertTrue(proven['active_capture_proven'])
        self.assertTrue(proven['ownership_proven'])
        self.assertEqual([row['crowd'] for row in proven['owned_tar_rows']], ['0x600000'])
        # No hunt-attached transition: the same crowd and tar do not claim an active capture (a mutant the verdict
        # must fail, not silently pass).
        no_hunt = ht.summarise(dict(transitions_seen=['area_active', 'caught'], baseline=ht.parse_huntertar(EMPTY_HT_LINES),
                                    active_samples=[snap], active_btprobe=[btp], entity_dumps=[ENTITY_DUMP], after=None))
        self.assertFalse(no_hunt['active_capture_proven'])
        self.assertTrue(no_hunt['ownership_proven'])   # ownership does not depend on the transition
        # A tar row at another place is not tagged: ownership stays unproven rather than being guessed.
        moved = [l.replace('tar 0 pos=669.50,253.25,174.10', 'tar 0 pos=700.00,253.25,174.10') for l in own_lines]
        unowned = ht.summarise(dict(transitions_seen=['hunt_attached'], baseline=None,
                                    active_samples=[ht.parse_huntertar(moved)], after=None))
        self.assertFalse(unowned['ownership_proven'])
        self.assertEqual(unowned['owned_tar_rows'], [])
        # No activeArea pointer match: the capture is not claimed even with a hunt and a crowd.
        far = [l.replace('activeArea=0x700020', 'activeArea=0x900020') for l in NONEMPTY_HT_LINES]
        far_summary = ht.summarise(dict(transitions_seen=['hunt_attached'], baseline=None,
                                        active_samples=[ht.parse_huntertar(far)], active_btprobe=[btp],
                                        entity_dumps=[ENTITY_DUMP], after=None))
        self.assertFalse(far_summary['active_area_matches_hands_entity'])
        self.assertFalse(far_summary['active_capture_proven'])

    def test_is_released_ignores_pre_trigger_free_and_detached_lines(self):
        pre = (
            'VITALS known=1 dead=0 caught=0 crouch=0\n'
            'HANDSWATCH state: timefall 1, active BT areas 1, live gazers 12, porter free, crowd held 0x0 attached 0x0\n'
        )
        self.assertFalse(ht._is_released(pre))
        active = pre + (
            'HANDSWATCH state: timefall 1, active BT areas 1, live gazers 12, porter free, crowd held 0x0 attached 0x700020\n'
            'VITALS known=1 dead=0 caught=1 crouch=0\n'
        )
        self.assertFalse(ht._is_released(active))
        still_attached = active + 'VITALS known=1 dead=0 caught=0 crouch=0\n'
        self.assertFalse(ht._is_released(still_attached))
        released = still_attached + 'HANDSWATCH state: timefall 1, active BT areas 1, live gazers 12, porter free, crowd held 0x0 attached 0x0\n'
        self.assertTrue(ht._is_released(released))

    def test_registered_in_dskit_and_config_preserves_safety_and_network_policy(self):
        dskit = (KIT / 'dskit').read_text()
        probes = re.search(r'^PROBES="([^"]*)"', dskit, re.M).group(1).split()
        self.assertIn('huntertar', probes)
        cfg = ht.config(['area', 'baseline', 'hunt'])
        self.assertEqual(cfg['game_thread'], True)
        self.assertEqual(cfg['puppet_probe'], True)
        self.assertEqual(cfg['virtual_pad'], True)
        for cleared in ('lab_godmode', 'group_gazer_authority', 'group_pull_free', 'group_rescue'):
            self.assertIsNone(cfg[cleared])
        for forbidden in ('online_server', 'network_policy', 'relay', 'server_world'):
            self.assertNotIn(forbidden, cfg)


class Dry(unittest.TestCase):
    def dry(self, *args, via_dskit=False, **env):
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / 'mod').mkdir()
            (Path(d) / 'mod' / 'config.cpp').write_text('')
            e = {
                k: v for k, v in os.environ.items()
                if not k.startswith(('COOP_', 'DS_', 'HUNTERTAR_')) and k not in ('W', 'T', 'EV')
            }
            e.update(DSKIT_SESSION='s', DS_MOD=d, DSKIT_CONFIG=CFG, **env)
            cmd = [str(KIT / 'dskit'), 'probe', 'huntertar', *args] if via_dskit else [sys.executable, '-B', str(KIT / 'probe_huntertar.py'), *args]
            r = subprocess.run(cmd, cwd=KIT, env=e, capture_output=True, text=True, timeout=60)
            runs = Path(_HOME) / 'state' / 'runs'
            self.assertEqual([p for p in runs.rglob('*') if p.is_file()] if runs.exists() else [], [])
            return r

    def in_order(self, out, order):
        at = -1
        for token in order:
            at = out.find(token, at + 1)
            self.assertNotEqual(at, -1, f'{token!r} not found after preceding tokens')

    def test_list_and_dry_plan_through_dskit(self):
        lst = self.dry('--list', via_dskit=True)
        self.assertEqual(lst.returncode, 0, lst.stderr + lst.stdout)
        for step in ('area', 'baseline', 'hunt'):
            self.assertIn(step, lst.stdout)

        r = self.dry('dry1', '--dry', via_dskit=True)
        self.assertEqual(r.returncode, 0, r.stderr + r.stdout)
        out = r.stdout
        self.in_order(out, [
            'savebase.py s0 ep3-28h',
            '"puppet_probe": true',
            'ds.py 0 dry1-huntertar launch',
            "ds.py 0 dry1-huntertar wait 'AUTO in game' 240",
            'cmd puppet.ride goto 668 252 175',
            'cmd puppet.cargo rain 900',
            'bt.py <pid of s0>',
            'cmd puppet.cargo huntertar',
            'cmd puppet.cargo btprobe list',
            'cmd puppet.cargo handswatch on',
            'walkto.py 0 dry1-huntertar',
            "pad 'wait 1000'",
            'cmd puppet.cargo huntertar',
            'cmd puppet.cargo btprobe list',
            'group_play_read.py <pid of s0> entitydump',
            'cmd puppet.cargo unitcensus json lines=2000',
            'cmd puppet.cargo handswatch off',
            'ds.py 0 dry1-huntertar stop',
            'snapshot_saves.py --compare',
            'prepare_instances.py --verify',
            'savebase.py s0 ep1',
        ])
        # Strictly read-only A5 probe: no force/hide/godmode/huntnear/mutating btprobe commands or log-only policy,
        # and the resulting s0 mod.json for the run never carries lab_godmode or authority/online keys.
        run_cfg_line = next(l for l in out.splitlines() if l.startswith('s0 mod.json for the run: '))
        run_cfg = json.loads(run_cfg_line.split(': ', 1)[1])
        for absent in ('lab_godmode', 'group_gazer_authority', 'group_pull_free', 'group_rescue', 'online_server'):
            self.assertNotIn(absent, run_cfg)
        for forbidden in (
            'huntnear', 'cargo godmode', 'spawn ', 'log-only', 'btprobe sleep', 'btprobe wake',
            'btprobe pause', 'btprobe place', 'btprobe hold', 'btprobe pose', 'btprobe copy',
        ):
            self.assertNotIn(forbidden, out)

    def test_steps_subset_and_invalid_option_exit_2(self):
        r = self.dry('dry2', '--steps', 'area,baseline', '--dry')
        self.assertEqual(r.returncode, 0, r.stderr + r.stdout)
        self.assertIn('cmd puppet.cargo huntertar', r.stdout)
        self.assertNotIn('handswatch on', r.stdout)
        self.assertNotIn('walkto.py', r.stdout)

        bad = self.dry('dry3', '--dry', HUNTERTAR_BURST_SAMPLES='0')
        self.assertEqual(bad.returncode, 2)


class Route(unittest.TestCase):
    def test_happy_path_hunt_attached_to_caught_nonempty_and_class_match(self):
        p, stopped = run_fake('happy')
        self.assertIsNone(stopped)
        s = p.report['huntertar_summary']
        self.assertEqual(s['trigger'], 'hunt_attached')
        self.assertEqual(s['transitions_seen'], ['area_active', 'hunt_attached', 'caught', 'released'])
        self.assertTrue(s['baseline_empty'])
        self.assertTrue(s['after_empty'])
        self.assertTrue(s['nonempty_tar_observed'])
        self.assertTrue(s['nonempty_crowd_observed'])
        self.assertEqual((s['peak_tar_count'], s['peak_crowd_count']), (1, 1))
        self.assertTrue(s['active_area_matches_hands_entity'])
        self.assertEqual(s['crowd_class_matches'][0]['cls'], 'DSHunterCrowdComponent')
        self.assertEqual(s['hunting_gazers_seen'][0]['actor'], '0x800100')
        self.assertEqual(s['refusals'], [])
        self.assertEqual(s['unit_census']['classes']['Gazer']['live'], 12)
        self.assertTrue(p.walkers[0].killed)
        self.assertEqual(p.commands[-1], ('puppet.cargo', ['handswatch', 'off']))
        summary_rec = next(r for r in p.report['steps'] if r['what'] == 'A5 active huntertar summary')
        self.assertEqual(summary_rec['verdict'], 'ok')

    def test_direct_caught_trigger(self):
        p, stopped = run_fake('caught_only')
        self.assertIsNone(stopped)
        s = p.report['huntertar_summary']
        self.assertEqual(s['trigger'], 'caught')
        self.assertTrue(s['nonempty_tar_observed'] and s['nonempty_crowd_observed'])
        self.assertIn('released', s['transitions_seen'])

    def test_death_during_catch_stops_burst_and_disarms_handswatch(self):
        p, stopped = run_fake('die_during_catch')
        self.assertIsNone(stopped)
        s = p.report['huntertar_summary']
        self.assertIn('dead', s['transitions_seen'])
        self.assertIsNone(s['after_empty'])
        self.assertEqual(p.commands[-1], ('puppet.cargo', ['handswatch', 'off']))

    def test_pre_catch_free_lines_do_not_abort_active_burst(self):
        p, stopped = run_fake('pre_catch_free_then_caught')
        self.assertIsNone(stopped)
        s = p.report['huntertar_summary']
        self.assertIn('caught', s['transitions_seen'])
        self.assertEqual(s['active_sample_count'], 3)
        self.assertTrue(s['nonempty_tar_observed'] and s['nonempty_crowd_observed'])

    # ---- mutants that must fail ----

    def test_mutant_refused_huntertar_is_caught(self):
        p, stopped = run_fake('refused_pins')
        self.assertIsNone(stopped)
        s = p.report['huntertar_summary']
        self.assertFalse(s['nonempty_tar_observed'] or s['nonempty_crowd_observed'])
        self.assertTrue(any('refused' in r for r in s['refusals']))
        summary_rec = next(r for r in p.report['steps'] if r['what'] == 'A5 active huntertar summary')
        self.assertEqual(summary_rec['verdict'], 'unexpected')

    def test_mutant_busy_lock_never_counts_as_nonempty(self):
        p, stopped = run_fake('busy_lock')
        self.assertIsNone(stopped)
        s = p.report['huntertar_summary']
        self.assertFalse(s['nonempty_tar_observed'] or s['nonempty_crowd_observed'])
        self.assertTrue(any('tarList=busy' in r for r in s['refusals']))
        self.assertTrue(any('crowdList=busy' in r for r in s['refusals']))
        summary_rec = next(r for r in p.report['steps'] if r['what'] == 'A5 active huntertar summary')
        self.assertEqual(summary_rec['verdict'], 'unexpected')

    def test_mutant_empty_lists_during_active_catch_fail_verdict(self):
        p, stopped = run_fake('empty_active')
        self.assertIsNone(stopped)
        s = p.report['huntertar_summary']
        self.assertFalse(s['nonempty_tar_observed'] or s['nonempty_crowd_observed'])
        self.assertEqual((s['peak_tar_count'], s['peak_crowd_count']), (0, 0))
        summary_rec = next(r for r in p.report['steps'] if r['what'] == 'A5 active huntertar summary')
        self.assertEqual(summary_rec['verdict'], 'unexpected')

    def test_mutant_missed_catch_deadline_records_no_line_and_cleans_up(self):
        p, stopped = run_fake('timeout')
        self.assertIsNone(stopped)
        rec = p.report['steps'][-2]
        self.assertEqual(rec['verdict'], 'no line')
        self.assertIn('no hunt/grab transition', rec['what'])
        self.assertEqual(p.commands[-1], ('puppet.cargo', ['handswatch', 'off']))


if __name__ == '__main__':
    unittest.main()
