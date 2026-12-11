"""Offline coverage for the C3 order-hide acceptance smoke and its read-only reader: the plan and switches, the
ORDERHIDE line parsers, the start and key decisions, the server admission, the reader's hidden-bit/category decode on
fake process memory, the capture's exact missing proof, the mod layout it reuses, and registration in dskit."""
import json
import os
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

import smoketestenv  # noqa: F401  (a temporary DSKIT_CONFIG, before any kit module)

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import feature_smoke  # noqa: E402
import orderhide_smoke as smoke  # noqa: E402
import orderhide_read as reader  # noqa: E402

SMOKE = KIT / 'orderhide_smoke.py'
ROOT = Path(__file__).resolve().parents[3]
MOD_ORDERHIDE = ROOT / 'mod' / 'orderhide.h'
MOD_ORDERS = ROOT / 'mod' / 'orders.h'
MOD_LAYOUT = ROOT / 'mod' / 'gamelayout.h'
MOD_CONFIG = ROOT / 'mod' / 'config.cpp'
BASE = 0x140000000
HIDDEN = 1 << 19


def run(*args, **extra):
    env = {k: v for k, v in os.environ.items()
           if not k.startswith(('COOP_', 'DS_', 'ORDERHIDE_')) and k not in ('W', 'T', 'EV')}
    env.update(extra)
    return subprocess.run([sys.executable, '-B', str(SMOKE), *args], env=env, capture_output=True, text=True, timeout=20)


class Plan(unittest.TestCase):
    def test_plan_needs_no_session_and_writes_nothing(self):
        with tempfile.TemporaryDirectory() as folder:
            out = run('example', '--dry')
            self.assertEqual(out.returncode, 0, out.stderr)
            plan = json.loads(out.stdout)
            self.assertEqual(plan['feature'], 'orderhide')
            self.assertEqual(plan['baseline'], 'ep3-28h')
            self.assertEqual(plan['copies'], 2)
            self.assertTrue(plan['writes_game'] and not plan['live_verified'])
            self.assertIn('order_hide', plan['config_keys'])
            self.assertIn('order_hide_apply', plan['config_keys'])
            self.assertEqual(plan['order']['mission'], 0x372d7)
            self.assertEqual(plan['order']['mission_hex'], '372D7')
            self.assertEqual(plan['order']['display_hint'], 414)
            self.assertEqual(plan['order']['categories'], [2, 3])
            for name in ('visitor_readback_hidden', 'visitor_readback_shown', 'leader_said_hidden',
                         'visitor_applied_hidden', 'server_handed_to_visitor', 'server_own_not_handed',
                         'refusal_bad_key_400', 'refusal_flood_429'):
                self.assertIn("'%s'" % name, plan['assertions'])
            self.assertTrue(any("'puppet.story', 'orderhide'" in command for command in plan['commands']))
            self.assertTrue(any("'puppet.cargo', 'order'" in command for command in plan['commands']))
            self.assertTrue(any('read-only capture' in step for step in plan['steps']))
            self.assertTrue(any('skipped' in step or 'skip' in step for step in plan['steps']))
            self.assertTrue(any('cuff hide/show input binding is not established' in finding for finding in plan['findings']))
            self.assertEqual(list(Path(folder).iterdir()), [])

    def test_switches_and_refusals(self):
        out = run('example', '--dry', ORDERHIDE_SAVE='full --only autosave6', ORDERHIDE_START_WAIT_S='20',
                  ORDERHIDE_RECEIVE_WAIT_S='10')
        self.assertEqual(out.returncode, 0, out.stderr)
        plan = json.loads(out.stdout)
        self.assertEqual(plan['baseline'], 'full --only autosave6')
        self.assertEqual((plan['settings']['start_wait_s'], plan['settings']['receive_wait_s']), (20.0, 10.0))
        for bad in (dict(ORDERHIDE_ORDER='order-1'), dict(ORDERHIDE_SAVE='../secret'),
                    dict(ORDERHIDE_SAVE='full --only'), dict(ORDERHIDE_READ_WAIT_S='1'),
                    dict(ORDERHIDE_RECEIVE_WAIT_S='0'), dict(ORDERHIDE_SERVER_WAIT_S='999')):
            with self.subTest(bad=bad):
                self.assertNotEqual(run('example', '--dry', **bad).returncode, 0)

    def test_a_live_run_needs_a_valid_tag(self):
        self.assertNotEqual(run().returncode, 0)
        self.assertNotEqual(run('bad tag!').returncode, 0)

    @unittest.skipUnless(MOD_CONFIG.exists(), 'the mod checkout is not here')
    def test_config_keys_are_in_the_mods_guard(self):
        plan = json.loads(run('example', '--dry').stdout)
        guard = feature_smoke.config_keys(MOD_CONFIG.read_text())
        self.assertFalse(set(plan['config_keys']) - guard, set(plan['config_keys']) - guard)

    def test_commands_never_write_game_memory(self):
        plan = json.loads(run('example', '--dry').stdout)
        commands = ' '.join(plan['commands'])
        self.assertIn("'puppet.story', 'orderhide'", commands)
        for unsafe in ('memwrite', 'WriteProcessMemory', 'nativeSet(', 'SetShown'):
            self.assertNotIn(unsafe, commands)
        source = SMOKE.read_text()
        self.assertNotIn('WriteProcessMemory', source)
        self.assertNotIn('nativeSet(', source)

    def test_settings_default(self):
        with mock.patch.dict(os.environ, {}, clear=False):
            for key in list(os.environ):
                if key.startswith('ORDERHIDE_'):
                    del os.environ[key]
            s = smoke.settings()
            self.assertEqual((s['mission'], s['baseline']), (0x372d7, ['ep3-28h']))
            self.assertEqual((s['read_wait_s'], s['start_wait_s'], s['receive_wait_s']), (40.0, 30.0, 20.0))


class Parsers(unittest.TestCase):
    def test_readiness(self):
        on = smoke.readiness('ORDERHIDE on: the cuff\'s order list follows the group')
        self.assertEqual((on['kind'], on['detail']), ('on', 'the cuff\'s order list follows the group'))
        off = smoke.readiness('ORDERHIDE unavailable: the order hidden setter is not the pinned one')
        self.assertEqual(off['kind'], 'unavailable')
        self.assertIn('pinned', off['detail'])
        self.assertIsNone(smoke.readiness('nothing here'))

    def test_said(self):
        said = smoke.said('ORDERHIDE order 226007 hidden here: said to the group')
        self.assertEqual((said['mission'], said['hidden']), (0x372d7, True))
        shown = smoke.said('ORDERHIDE order 226007 shown here: said to the group')
        self.assertFalse(shown['hidden'])
        self.assertIsNone(smoke.said('ORDERHIDE hid order 226007'))

    def test_applied(self):
        row = smoke.applied('ORDERHIDE hid order 226007')
        self.assertEqual((row['mission'], row['hidden'], row['in_table']), (0x372d7, True, True))
        missing = smoke.applied('ORDERHIDE showed order 226007 (not in the table)')
        self.assertEqual((missing['hidden'], missing['in_table']), (False, False))
        self.assertIsNone(smoke.applied('ORDERHIDE on: ready'))

    def test_lab(self):
        setrow = smoke.lab('ORDERHIDE lab: order 226007 hidden')
        self.assertEqual((setrow['kind'], setrow['mission'], setrow['hidden']), ('set', 0x372d7, True))
        shown = smoke.lab('ORDERHIDE lab: order 226007 shown')
        self.assertFalse(shown['hidden'])
        self.assertEqual(smoke.lab('ORDERHIDE lab: that order is not under way here (or is a main order)')['kind'],
                         'not_under_way')
        refused = smoke.lab('ORDERHIDE lab refused: expected ORDER 0|1')
        self.assertEqual((refused['kind'], refused['detail']), ('refused', 'expected ORDER 0|1'))
        unavailable = smoke.lab('ORDERHIDE lab unavailable: the order hidden setter is not the pinned one')
        self.assertEqual(unavailable['kind'], 'unavailable')
        self.assertIsNone(smoke.lab('ORDERHIDE hid order 1'))

    def test_parse_baseline(self):
        self.assertEqual(smoke.parse_baseline('ep3-28h'), ['ep3-28h'])
        self.assertEqual(smoke.parse_baseline('full --only autosave6'), ['full', '--only', 'autosave6'])
        for bad in ('', '../x', 'full --only', 'full --per-slot x', 'a b c d'):
            with self.subTest(bad=bad):
                with self.assertRaises(ValueError):
                    smoke.parse_baseline(bad)

    def test_mission_hex(self):
        self.assertEqual(smoke.mission_hex(0x372d7), '372D7')
        self.assertEqual(smoke.mission_hex(0x10e), '10E')


def order_row(mission, state=4, flags=0, display=414, category=2, result=2):
    return dict(id=mission, id_hex=format(mission, 'X'), state=state, state_name='Progress', result=result,
                flags=flags, display=display, category=category)


def doc(rows):
    return dict(orders=dict(ok=True, total=len(rows), entries={row['id_hex']: row for row in rows}),
                capture=None)


class Decisions(unittest.TestCase):
    def test_start_decision(self):
        a = doc([order_row(0x372d7, state=1)])
        self.assertEqual(smoke.start_decision(a, a, 0x372d7), dict(action='start', start0=True, start1=True))
        both = doc([order_row(0x372d7, state=4)])
        self.assertEqual(smoke.start_decision(both, both, 0x372d7)['action'], 'already')
        absent = doc([])
        skipped = smoke.start_decision(a, absent, 0x372d7)
        self.assertEqual((skipped['action'], skipped['kind']), ('skip', 'starting_order_absent'))
        completed = doc([order_row(0x372d7, state=16, result=4)])
        self.assertEqual(smoke.start_decision(completed, completed, 0x372d7)['kind'], 'starting_state_absent')

    def test_key_matches(self):
        order = smoke.VALIDATED_ORDERS['order-372d7']
        good, why = smoke.key_matches(order_row(0x372d7, state=4), order)
        self.assertTrue(good, why)
        collection, why = smoke.key_matches(order_row(0x372d7, state=4, category=3), order)
        self.assertTrue(collection, why)
        main, why = smoke.key_matches(order_row(0x372d7, state=4, category=0), order)
        self.assertFalse(main)
        self.assertIn('standard order', why)
        unread, why = smoke.key_matches(order_row(0x372d7, state=4, display=None), order)
        self.assertFalse(unread)
        self.assertIn('display number', why)
        missing, _ = smoke.key_matches(None, order)
        self.assertFalse(missing)

    def test_event_for_and_admission(self):
        event = dict(kind='orderhide', key=0x372d7, value=1, party=7, age=500, own=False,
                     name='Host Sam', stamp=9)
        view = dict(you=5, on=True, orders=True, events=[dict(event, stamp=3), event])
        self.assertEqual(smoke.event_for(view, 0x372d7)['stamp'], 9)
        got = smoke.admission(view, 0x372d7, True)
        self.assertTrue(got['ok'], got)
        self.assertEqual((got['event']['party'], got['event']['age']), (7, 500))
        self.assertFalse(smoke.admission(dict(view, events=[dict(event, value=0)]), 0x372d7, True)['ok'])
        self.assertFalse(smoke.admission(dict(view, events=[dict(event, own=True)]), 0x372d7, True)['ok'])
        self.assertFalse(smoke.admission(dict(view, you=7), 0x372d7, True)['ok'])
        self.assertFalse(smoke.admission(dict(view, events=[dict(event, age=9000)]), 0x372d7, True)['ok'])
        self.assertIsNone(smoke.event_for(dict(view, events=[]), 0x372d7))

    def test_target_hidden(self):
        document = dict(capture=dict(ok=True, target=dict(hidden=True)))
        self.assertTrue(smoke.target_hidden(document))
        self.assertIsNone(smoke.target_hidden(dict(capture=dict(ok=False))))


class FakeMemory:
    def __init__(self):
        self.data = {}

    def put(self, address, raw):
        for i, byte in enumerate(raw):
            self.data[address + i] = byte

    def put_u8(self, address, value):
        self.put(address, struct.pack('<B', value))

    def put_u32(self, address, value):
        self.put(address, struct.pack('<I', value))

    def put_i32(self, address, value):
        self.put(address, struct.pack('<i', value))

    def put_u64(self, address, value):
        self.put(address, struct.pack('<Q', value))

    def read(self, address, size):
        try:
            return bytes(self.data[address + i] for i in range(size))
        except KeyError:
            raise OSError(f'unreadable {address:#x}+{size}')


def world(orders=(), no_system=False):
    """A fake process memory with the mission system's static order table (ordertimers_read's offsets)."""
    m = FakeMemory()
    if no_system:
        return m
    system, array, records = 0x1000, 0x2000, 0x3000
    m.put_u64(BASE + reader.order_table.MISSION_SYSTEM, system)
    m.put_u64(system + reader.order_table.ORDERS_TABLE, array)
    m.put_i32(array, len(orders))
    m.put_u64(array + 8, records)
    m.put(records, bytes(len(orders) * reader.order_table.ORDER_RECORD))
    for i, o in enumerate(orders):
        at = records + i * reader.order_table.ORDER_RECORD
        resource = 0xa000 + 0x80 * i
        m.put_u64(at + reader.order_table.ORDER_RESOURCE, resource)
        m.put_u8(at + reader.order_table.ORDER_RESULT, o.get('result', 1))
        m.put(at + reader.order_table.ORDER_STATE, struct.pack('<H', o.get('state', 1)))
        m.put_u32(at + reader.order_table.ORDER_FLAGS, o.get('flags', 0))
        m.put_u64(at + reader.order_table.ORDER_ID, o.get('id', 0))
        m.put_u32(resource + reader.order_table.RESOURCE_DISPLAY, o.get('display', 0))
        m.put_u8(resource + reader.order_table.RESOURCE_CATEGORY, o.get('category', 0))
    return m


class Reader(unittest.TestCase):
    def document(self):
        m = world([
            dict(id=0x372d7, state=4, flags=HIDDEN, display=414, category=2),
            dict(id=0x14, state=1, flags=0, display=2, category=0),
            dict(id=0x15, state=4, flags=0, display=3, category=0),      # main order under way: not hideable
            dict(id=0x16, state=4, flags=0, display=4, category=1),      # sub order under way: hideable
        ])
        return reader.read_orders(m.read, BASE, all_orders=True)

    def test_decode_hidden_and_hideable(self):
        document = self.document()
        self.assertTrue(document['orders']['ok'])
        rows = document['orders']['entries']
        self.assertTrue(reader.hidden(rows['372D7']))
        self.assertFalse(reader.hidden(rows['16']))
        self.assertTrue(reader.hideable(rows['372D7']))
        self.assertTrue(reader.hideable(rows['16']))
        self.assertFalse(reader.hideable(rows['15']))     # category 0: a main order
        self.assertFalse(reader.hideable(rows['14']))     # not under way
        self.assertEqual([row['id'] for row in reader.hideable_rows(document['orders'])], [0x16, 0x372d7])

    def test_capture_target_and_missing_proof(self):
        document = self.document()
        ok = reader.capture(document['orders'], 0x372d7)
        self.assertTrue(ok['ok'])
        self.assertEqual(ok['kind'], 'hideable_order')
        self.assertEqual((ok['target']['display'], ok['target']['category'], ok['target']['hidden']),
                         (414, 2, True))
        self.assertEqual(reader.capture(document['orders'])['target']['id'], 0x16)
        main = reader.capture(document['orders'], 0x15)
        self.assertEqual((main['ok'], main['kind']), (False, 'target_not_hideable'))
        absent = reader.capture(document['orders'], 0x999)
        self.assertEqual((absent['ok'], absent['kind']), (False, 'target_absent'))
        empty = reader.capture(dict(ok=True, total=0, entries={}))
        self.assertEqual((empty['ok'], empty['kind']), (False, 'no_hideable_order'))

    def test_unreadable_is_not_a_success(self):
        unreadable = reader.order_table.read_orders(world(no_system=True).read, BASE)
        capture = reader.capture(unreadable, 0x372d7)
        self.assertEqual((capture['ok'], capture['kind']), (False, 'order_table_unreadable'))
        self.assertIn('mission system', capture['why'])
        document = reader.read_orders(world(no_system=True).read, BASE)
        self.assertFalse(document['capture']['ok'])
        self.assertIsNone(document['observed'])

    def test_observed_key(self):
        document = self.document()
        observed = reader.observed(document['orders']['entries']['372D7'])
        self.assertEqual((observed['id'], observed['display'], observed['category'], observed['hidden'], observed['hideable']),
                         (0x372d7, 414, 2, True, True))

    def test_default_document_keeps_the_target_and_hideable_rows_only(self):
        m = world([
            dict(id=0x372d7, state=4, display=414, category=2),
            dict(id=0x14, state=1, display=2, category=0),
            dict(id=0x15, state=4, display=3, category=0),
            dict(id=0x16, state=4, display=4, category=1),
        ])
        trimmed = reader.read_orders(m.read, BASE, 0x15)
        self.assertEqual(set(trimmed['orders']['entries']), {'15', '16', '372D7'})
        self.assertEqual(trimmed['capture']['kind'], 'target_not_hideable')
        all_rows = reader.read_orders(m.read, BASE, 0x15, all_orders=True)
        self.assertEqual(set(all_rows['orders']['entries']), {'14', '15', '16', '372D7'})

    @unittest.skipUnless(MOD_ORDERHIDE.exists() and MOD_ORDERS.exists() and MOD_LAYOUT.exists(),
                         'the mod checkout is not here')
    def test_reader_constants_match_the_mod(self):
        orderhide = MOD_ORDERHIDE.read_text()
        orders = MOD_ORDERS.read_text()
        layout = MOD_LAYOUT.read_text()
        self.assertIn('HiddenBit=1u<<19', orderhide)
        self.assertIn('GetRva=0x33423d0,SetRva=0x3344ce0', orderhide)
        self.assertIn('FlagsOff=0x30', orderhide)
        self.assertIn('Available=1,Progress=4', orders)
        self.assertIn(f'Slot={reader.order_table.MISSION_SYSTEM:#x}', layout)
        self.assertEqual(reader.HIDDEN_BIT, 1 << 19)
        self.assertEqual(reader.PROGRESS, 4)
        self.assertEqual(reader.MAIN_CATEGORY, 0)


class Registration(unittest.TestCase):
    def test_dskit_registers_it(self):
        text = (KIT / 'dskit').read_text()
        self.assertIn('[orderhide]="orderhide_smoke.py 9oh"', text)
        self.assertIn(' orderhide ', text)
        self.assertEqual(feature_smoke.FEATURES['orderhide'][0], 'order_hide')
        self.assertIn('orderhide', feature_smoke.GROUP_BATCH)
        areas = (KIT / 'smoke-areas.txt').read_text()
        self.assertIn('smoke orderhide', areas)
        self.assertIn('mod/orderhide.*', areas)
        backlog = json.loads((KIT / 'backlog.json').read_text())
        self.assertEqual(backlog['features']['order-hide']['smokes'], ['orderhide'])
        docs = (KIT.parent / 'docs' / 'group-smokes.md').read_text()
        self.assertIn('orderhide', docs)
        self.assertIn('orderhide_read.py', docs)
        self.assertIn('`orderhide`', (KIT.parent / 'README.md').read_text())


if __name__ == '__main__':
    unittest.main()
