"""Game-free checks of kit/garage_accept.py: the exact parking manager/vehicle proof, the bounded census, the sibling
comparison (GUID first, live actor id when the garage GUID is zero), the capture/compare CLI, the dry self-check, and
the static rule that the tool only reads (no WriteProcessMemory, no native call to the garage export)."""
import json
import os
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import garage_accept as ga  # noqa: E402

BASE = ga.IMAGE_BASE
MANAGER, TRUCK, TRUCK_BODY, BIKE, BIKE_BODY = 0x700000, 0x710000, 0x720000, 0x730000, 0x740000
TRUCK_GUID = bytes(range(16))
BIKE_GUID = bytes(range(16, 32))


def offline_env():
    return {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'LAB_', 'DS_')) and k not in ('W', 'T', 'EV')}


def memory(manager=True, status=ga.STATUS_STORING, state=0x5a, lift=TRUCK, storing=BIKE, census=True):
    """Fake memory of the pinned build: manager slots, the truck body and the bodyless bike, and the vehicle manager."""
    mem = {}

    def put(addr, data): mem[addr] = data

    def u64(v): return struct.pack('<Q', v)
    def u32(v): return struct.pack('<I', v)
    def u8(v): return struct.pack('<B', v)
    def reader(addr, size):
        data = mem.get(addr)
        return data if data is not None and len(data) == size else None
    if manager:
        put(BASE + ga.MANAGER_SLOT, u64(MANAGER)); put(MANAGER + ga.STATUS, u32(status)); put(MANAGER + ga.STATE, u8(state))
        put(MANAGER + ga.LIFT_ACTOR, u64(lift)); put(MANAGER + ga.STORING_ACTOR, u64(storing))
        put(TRUCK, u64(BASE + 0x3e26a48)); put(TRUCK + ga.ACTOR_ID, u32(0x2000b))
        put(TRUCK + ga.ACTOR_ENTITY, u64(TRUCK_BODY + 0x20)); put(TRUCK + ga.ACTOR_GUID, TRUCK_GUID)
        put(TRUCK + ga.ACTOR_FLAGS, u32(0x20011100))
        put(TRUCK_BODY, u64(BASE + 0x3e26790)); put(TRUCK_BODY + ga.ENTITY_ACTOR_ID, u32(0x2000b))
        put(BIKE, u64(BASE + 0x3e26070)); put(BIKE + ga.ACTOR_ID, u32(0x1e001)); put(BIKE + ga.ACTOR_ENTITY, u64(0))
        put(BIKE + ga.ACTOR_GUID, BIKE_GUID); put(BIKE + ga.ACTOR_FLAGS, u32(0x20011100))
    if census:
        put(BASE + ga.VEHICLE_MANAGER_SLOT, u64(MANAGER))
        for unit, actors, at in ((2, [TRUCK], 0x770000), (3, [BIKE], 0x780000)):
            unit_ptr = 0x750000 + unit * 0x1000
            put(MANAGER + ga.VEHICLE_UNITS + 8 * unit, u64(unit_ptr))
            put(unit_ptr + ga.UNIT_COUNT, u32(len(actors))); put(unit_ptr + ga.UNIT_ACTORS, u64(at))
            for i, actor in enumerate(actors): put(at + 8 * i, u64(actor))
    return mem, reader


class Reader(unittest.TestCase):
    def test_exact_manager_and_both_slots(self):
        _, read = memory()
        g = ga.read_garage(read, BASE)
        self.assertTrue(g['managerKnown'] and g['statusKnown'] and g['stateKnown'])
        self.assertEqual((g['status'], g['stateByte'], g['storingDeclared']), (ga.STATUS_STORING, 0x5a, True))
        self.assertEqual(g['lift']['read'], 'vehicle')
        self.assertEqual((g['lift']['actor'], g['lift']['entity'], g['lift']['actorId']), (TRUCK, TRUCK_BODY, 0x2000b))
        self.assertEqual((g['lift']['kind'], g['lift']['vtableRva']), ('truck', 0x3e26790))
        self.assertEqual(g['lift']['guid'], list(TRUCK_GUID))
        self.assertEqual(g['lift']['flags'], 0x20011100)
        # The bike is exact through its actor (no body) and its actor class; not reported as a body or as empty.
        self.assertEqual((g['storing']['read'], g['storing']['kind'], g['storing']['entity']), ('actor', 'bike', None))

    def test_status_gates_storing_and_empty_or_missing_manager_is_unknown(self):
        _, read = memory(status=0, lift=0, storing=0)
        g = ga.read_garage(read, BASE)
        self.assertFalse(g['storingDeclared'])
        self.assertEqual((g['lift']['read'], g['storing']['read']), ('empty', 'empty'))
        _, read = memory(manager=False)
        g = ga.read_garage(read, BASE)
        self.assertFalse(g['managerKnown'])
        self.assertEqual((g['lift']['read'], g['storing']['read']), ('unknown', 'unknown'))

    def test_body_and_actor_id_mismatches_are_unknown(self):
        for change in ('entity_actor', 'body_vtable', 'unaligned', 'unreadable_entity', 'wrong_actor_class'):
            mem, read = memory()
            if change == 'entity_actor': mem[TRUCK_BODY + ga.ENTITY_ACTOR_ID] = struct.pack('<I', 0x2000c)
            if change == 'body_vtable': mem[TRUCK_BODY] = struct.pack('<Q', BASE + 0x3d04050)   # Entity
            if change == 'unaligned': mem[MANAGER + ga.LIFT_ACTOR] = struct.pack('<Q', TRUCK + 4)
            if change == 'unreadable_entity': del mem[TRUCK_BODY + ga.ENTITY_ACTOR_ID]
            if change == 'wrong_actor_class': mem[TRUCK] = struct.pack('<Q', BASE + 0x3d04050)
            g = ga.read_garage(read, BASE)
            self.assertEqual(g['lift']['read'], 'unknown', change)

    def test_census_is_bounded_and_names_the_garage_actors(self):
        _, read = memory()
        c = ga.read_census(read, BASE)
        self.assertTrue(c['known'])
        self.assertEqual([(r['unit'], r['actorId'], r['kind']) for r in c['actors']],
                         [(2, 0x2000b, 'truck'), (3, 0x1e001, 'bike')])
        self.assertEqual(c['actors'][0]['entity'], TRUCK_BODY)
        # A bogus count is capped; an invalid array is skipped, not followed.
        mem, read = memory()
        unit = 0x750000 + 2 * 0x1000
        mem[unit + ga.UNIT_COUNT] = struct.pack('<I', 100000)
        mem[unit + ga.UNIT_ACTORS] = struct.pack('<Q', 0x760000)
        for i in range(ga.MAX_ACTORS): mem[0x760000 + 8 * i] = struct.pack('<Q', TRUCK)
        self.assertLessEqual(len(ga.read_census(read, BASE)['actors']), ga.MAX_ACTORS + 2)
        mem[unit + ga.UNIT_ACTORS] = struct.pack('<Q', 0x760004)
        self.assertNotIn(TRUCK, [r['actor'] for r in ga.read_census(read, BASE)['actors']])


class Compare(unittest.TestCase):
    def v(self, **kw):
        base = dict(read='vehicle', actorId=0x2000b, kind='truck', kindValue=2, guid=list(TRUCK_GUID))
        base.update(kw)
        return base

    def test_same_and_different(self):
        a = self.v()
        self.assertEqual(ga.compare_vehicle(a, dict(a)), 'same')
        self.assertEqual(ga.compare_vehicle(a, self.v(guid=list(BIKE_GUID))), 'different')   # GUID first
        self.assertEqual(ga.compare_vehicle(a, self.v(actorId=0x1e001)), 'same')   # same persistent GUID: the same vehicle
        self.assertEqual(ga.compare_vehicle(a, self.v(actorId=0x1e001, guid=list(BIKE_GUID))), 'different')
        self.assertEqual(ga.compare_vehicle(a, self.v(kind='bike', kindValue=1)), 'different')
        self.assertEqual(ga.compare_vehicle(dict(read='unknown'), a), 'unknown')
        empty = dict(read='empty')
        self.assertEqual(ga.compare_vehicle(empty, dict(empty)), 'same')
        self.assertEqual(ga.compare_vehicle(empty, a), 'different')

    def test_zero_guid_falls_back_to_the_live_actor_id(self):
        zero = [0] * 16
        a = self.v(guid=zero, actorId=0x2000b)
        self.assertEqual(ga.compare_vehicle(a, self.v(guid=zero, actorId=0x2000b)), 'same')
        self.assertEqual(ga.compare_vehicle(a, self.v(guid=zero, actorId=0x1e001)), 'different')
        self.assertEqual(ga.compare_vehicle(self.v(guid=None), self.v(guid=None)), 'same')
        self.assertEqual(ga.compare_vehicle(self.v(guid=None, actorId=None), self.v(guid=None)), 'unknown')

    def test_snapshots_same_stored_retrieved_and_unknown(self):
        _, read = memory()
        garage = ga.read_garage(read, BASE); census = ga.read_census(read, BASE)
        doc = dict(format='garage-accept-1', base=BASE, garage=garage, census=census)
        self.assertEqual(ga.compare_snapshots(doc, doc)['verdict'], 'same')
        self.assertTrue(ga.compare_snapshots(doc, doc)['census_match'])
        # stored: the truck on the lift before, the same truck declared in the storing slot after.
        after = json.loads(json.dumps(doc)); after['garage']['storing'] = json.loads(json.dumps(garage['lift']))
        after['garage']['storing']['slot'] = 'storing'; after['garage']['storingDeclared'] = True
        r = ga.compare_snapshots(doc, after, 'stored')
        self.assertEqual((r['verdict'], r['comparison']), ('same', 'same'))
        # retrieved: the reverse, and the lift must be occupied.
        before = json.loads(json.dumps(doc)); before['garage']['storing'] = json.loads(json.dumps(garage['lift']))
        before['garage']['storing']['slot'] = 'storing'; before['garage']['storingDeclared'] = True
        r = ga.compare_snapshots(before, doc, 'retrieved')
        self.assertEqual((r['verdict'], r['comparison']), ('same', 'same'))
        # Different, missing and unreadable are never a pass (the default pick is the declared storing actor here).
        other = json.loads(json.dumps(doc)); other['garage']['storing']['guid'] = list(TRUCK_GUID)
        self.assertEqual(ga.compare_snapshots(doc, other)['verdict'], 'different')
        self.assertEqual(ga.compare_snapshots(doc, other, 'stored')['verdict'], 'different')
        missing = json.loads(json.dumps(doc)); missing['garage']['lift'] = dict(read='empty')
        missing['garage']['storing'] = dict(read='empty')
        self.assertEqual(ga.compare_snapshots(doc, missing)['verdict'], 'different')
        bad = json.loads(json.dumps(doc)); bad['garage']['managerKnown'] = False
        self.assertEqual(ga.compare_snapshots(doc, bad)['verdict'], 'unknown')


    def test_snapshot_actor_id_is_scoped_to_a_process_creation(self):
        _, read = memory()
        doc = dict(garage=ga.read_garage(read, BASE), census=ga.read_census(read, BASE),
                   process=dict(pid=500, created=123))
        doc['garage']['lift']['guid'] = [0] * 16
        same = ga.compare_snapshots(doc, doc, slot='lift')
        self.assertEqual((same['verdict'], same['identity']), ('same', 'actor_id'))
        for other_process in (None, {'pid': 501, 'created': 123}, {'pid': 500, 'created': 456}):
            after = dict(doc, process=other_process)
            self.assertEqual(ga.compare_snapshots(doc, after, slot='lift')['verdict'], 'unknown')

    def test_persistent_guid_uses_each_capture_own_census_actor(self):
        _, read = memory()
        before = dict(garage=ga.read_garage(read, BASE), census=ga.read_census(read, BASE))
        after = json.loads(json.dumps(before))
        original = before['garage']['lift']
        moved = after['garage']['lift']
        moved['actorId'] = original['actorId'] + 1
        moved['actor'] = original['actor'] + 0x1000
        corresponding = next(a for a in after['census']['actors'] if a['actor'] == original['actor'])
        corresponding.update(actor=moved['actor'], actorId=moved['actorId'])
        same = ga.compare_snapshots(before, after, slot='lift')
        self.assertEqual((same['verdict'], same['identity'], same['census_match']), ('same', 'guid', True))
        corresponding['actor'] = original['actor']
        self.assertEqual(ga.compare_snapshots(before, after, slot='lift')['verdict'], 'unknown')


class Pins(unittest.TestCase):
    def test_source_pins_are_the_garage_ones(self):
        pins = ga.pins_from_source(ga.mod_checkout())
        self.assertEqual([(n, r) for n, r, _ in pins],
                         [('garage_store_export', 0x2d6eea0), ('garage_get_storing_vehicle', 0x2d6db60),
                          ('garage_get_vehicle_on_lift', 0x2d6dbb0)])
        self.assertTrue(all(any(b >= 0 for b in body) for _, _, body in pins))

    def image(self, folder, corrupt=None):
        """A minimal PE32+ with one .text section at RVA 0x1000; every garage pin's concrete bytes written there."""
        pins = ga.pins_from_source(ga.mod_checkout())
        raw, va, base = 0x200, 0x1000, 0x140000000
        size = max(rva + len(want) for _, rva, want in pins) - va
        data = bytearray(raw + size)
        data[:2] = b'MZ'; struct.pack_into('<I', data, 0x3c, 0x40)
        data[0x40:0x44] = b'PE\0\0'
        struct.pack_into('<HHIIIHH', data, 0x44, 0x8664, 1, 0, 0, 0, 0xf0, 0x22)
        opt = 0x58; struct.pack_into('<H', data, opt, 0x20b); struct.pack_into('<Q', data, opt + 24, base)
        table = opt + 0xf0
        data[table:table + 8] = b'.text\0\0\0'
        struct.pack_into('<IIII', data, table + 8, size, va, size, raw)
        for name, rva, want in pins:
            at = raw + (rva - va)
            for i, value in enumerate(want):
                data[at + i] = 0 if value < 0 else value
        if corrupt:
            rva, offset, value = corrupt
            data[raw + (rva - va) + offset] = value
        path = Path(folder) / ('bad.exe' if corrupt else 'good.exe'); path.write_bytes(data)
        return path

    def test_every_pin_byte_is_checked_against_an_image(self):
        with tempfile.TemporaryDirectory() as folder:
            good = self.image(folder)
            report = ga.pins_report(ga.mod_checkout(), good)
            self.assertTrue(report['ok'], report)
            self.assertTrue(all(c['ok'] for c in report['checks']))
            bad = self.image(folder, corrupt=(0x2d6db60, 20, 0x00))   # a concrete branch byte
            report = ga.pins_report(ga.mod_checkout(), bad)
            self.assertFalse(report['ok'])
            self.assertEqual([c['name'] for c in report['checks'] if not c['ok']], ['garage_get_storing_vehicle'])
            with self.assertRaises(ValueError):
                ga.load_image(self._not_pe(folder))

    def _not_pe(self, folder):
        path = Path(folder) / 'plain.bin'; path.write_bytes(b'not a pe'); return path

    def test_pins_cli(self):
        with tempfile.TemporaryDirectory() as folder:
            good = self.image(folder)
            r = subprocess.run([sys.executable, '-B', str(KIT / 'garage_accept.py'), 'pins', '--exe', str(good)],
                               env=offline_env(), capture_output=True, text=True, timeout=30)
            self.assertEqual(r.returncode, 0, r.stderr + r.stdout)
            self.assertTrue(json.loads(r.stdout)['ok'])


class Cli(unittest.TestCase):
    def run_tool(self, *args, env=None):
        with tempfile.TemporaryDirectory() as folder:
            return subprocess.run([sys.executable, '-B', str(KIT / 'garage_accept.py'), *args],
                                  cwd=folder, env=env or offline_env(), capture_output=True, text=True, timeout=30)

    def test_help_and_dry_need_no_windows_and_write_nothing(self):
        with tempfile.TemporaryDirectory() as folder:
            for args in (['--help'], ['--dry']):
                r = self.run_tool(*args)
                self.assertEqual(r.returncode, 0, r.stderr)
            self.assertIn('capture PID BASE OUT.json', self.run_tool('--help').stdout)
            self.assertEqual(list(Path(folder).iterdir()), [])
        dry = json.loads(self.run_tool('--dry').stdout)
        self.assertTrue(dry['ok'])
        self.assertEqual(dry['native_ui_route'], 'unavailable')
        self.assertTrue(all(dry['self_check']['checks'].values()))
        self.assertEqual(dry['accessors']['get_storing_vehicle']['rva'], 0x2d6db60)
        self.assertEqual(dry['accessors']['get_vehicle_on_lift']['rva'], 0x2d6dbb0)

    def test_capture_with_a_fake_reader_and_compare_exit_codes(self):
        mem, read = memory()
        with tempfile.TemporaryDirectory() as folder:
            before = Path(folder) / 'before.json'; after = Path(folder) / 'after.json'
            doc = ga._capture(0, BASE, before, reader=read)
            self.assertTrue(doc['garage']['managerKnown'])
            after_doc = json.loads(before.read_text())
            after_doc['garage']['storing'] = json.loads(json.dumps(after_doc['garage']['lift']))
            after_doc['garage']['storing']['slot'] = 'storing'; after_doc['garage']['storingDeclared'] = True
            after.write_text(json.dumps(after_doc))
            ok = subprocess.run([sys.executable, '-B', str(KIT / 'garage_accept.py'), 'compare', str(before), str(after),
                                 '--expect', 'stored'], env=offline_env(), capture_output=True, text=True, timeout=30)
            self.assertEqual(ok.returncode, 0, ok.stderr + ok.stdout)
            self.assertEqual(json.loads(ok.stdout)['verdict'], 'same')
            different = json.loads(before.read_text()); different['garage']['storing']['guid'] = list(TRUCK_GUID)
            after.write_text(json.dumps(different))
            bad = subprocess.run([sys.executable, '-B', str(KIT / 'garage_accept.py'), 'compare', str(before), str(after)],
                                 env=offline_env(), capture_output=True, text=True, timeout=30)
            self.assertEqual(bad.returncode, 1, bad.stderr + bad.stdout)
            unknown = json.loads(before.read_text()); unknown['garage']['managerKnown'] = False
            after.write_text(json.dumps(unknown))
            u = subprocess.run([sys.executable, '-B', str(KIT / 'garage_accept.py'), 'compare', str(before), str(after)],
                               env=offline_env(), capture_output=True, text=True, timeout=30)
            self.assertEqual(u.returncode, 2, u.stderr + u.stdout)
            self.assertEqual(json.loads(u.stdout)['verdict'], 'unknown')

    def test_bad_arguments_refused(self):
        for args in (['compare'], ['compare', 'one.json', 'two.json', '--expect', 'maybe'], ['capture', 'x', 'y', 'z'],
                     ['unknown']):
            r = self.run_tool(*args)
            self.assertEqual(r.returncode, 2, (args, r.stdout, r.stderr))

    def test_the_tool_only_reads(self):
        source = (KIT / 'garage_accept.py').read_text()
        for forbidden in ('WriteProcessMemory', 'CreateRemoteThread', 'CreateThread', 'VirtualProtectEx', 'ctypes.windll'):
            self.assertNotIn(forbidden, source)
        # The export is named as evidence, never invoked: no call site, no address-to-function plumbing.
        self.assertIn('0x2d6eea0', source)
        self.assertNotIn('2d6eea0(', source)
        self.assertNotIn('garage_store_export(', source)

    def test_the_accessor_pins_are_the_mods(self):
        """The kit's names and RVAs are the mod's vehicleextra pins and gamelayout fields (no second address book)."""
        mod = KIT.parents[2] / 'mod'
        source = (mod / 'vehicleextra.cpp').read_text()
        layout = (mod / 'gamelayout.h').read_text()
        for pin, key in (('garage_get_storing_vehicle', 'get_storing_vehicle'),
                         ('garage_get_vehicle_on_lift', 'get_vehicle_on_lift')):
            accessor = ga.ACCESSORS[key]
            self.assertIn(f'"{pin}", 0x{accessor["rva"]:x}', source)
        self.assertIn('namespace ParkingManager', layout)
        self.assertIn('Slot=0x7bf5798', layout)
        self.assertIn('LiftActor=0x460,StoringActor=0x470', layout)


if __name__ == '__main__':
    unittest.main()
