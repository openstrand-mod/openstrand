"""Game-free tests for tools/dskit/kit/looks_read.py: the game's CRC32C name hash, the head-item tags and the
depth-one head scan that separates a fresh copy (cache -1) from a cached one."""
import os
from pathlib import Path
import struct
import sys
import unittest

KIT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'kit')
sys.path.insert(0, KIT)
import looks_read as lr  # noqa: E402

MOD_LOOKS = Path(__file__).resolve().parents[3] / 'mod' / 'looks.h'
MOD_GEARLOOK = Path(__file__).resolve().parents[3] / 'mod' / 'gearlook.h'
MOD_GEAR = Path(__file__).resolve().parents[3] / 'mod' / 'gear.h'
MOD_LAYOUT = Path(__file__).resolve().parents[3] / 'mod' / 'gamelayout.h'
BASE = 0x140000000


class FakeProc:
    """The Proc methods looks_read uses, over a flat bytearray."""

    def __init__(self, size=0x20000, base=0):
        self.mem = bytearray(size)
        self.base = base

    def put(self, address, data):
        self.mem[address:address + len(data)] = data

    def putq(self, address, value):
        self.put(address, struct.pack('<Q', value))

    def put32(self, address, value):
        self.put(address, struct.pack('<I', value))

    def puti32(self, address, value):
        self.put(address, struct.pack('<i', value))

    def rd(self, address, size):
        if not address or size <= 0 or address + size > len(self.mem):
            return b''
        return bytes(self.mem[address:address + size])

    def q(self, address):
        raw = self.rd(address, 8)
        return struct.unpack('<Q', raw)[0] if len(raw) == 8 else 0

    def u32(self, address):
        raw = self.rd(address, 4)
        return struct.unpack('<I', raw)[0] if len(raw) == 4 else 0

    def i32(self, address):
        raw = self.rd(address, 4)
        return struct.unpack('<i', raw)[0] if len(raw) == 4 else 0


class Hash(unittest.TestCase):
    def test_crc32c_is_the_games_instruction_chain(self):
        # The standard CRC-32C check value pins the table (inverted init/final here; the game uses no inversion).
        self.assertEqual(lr.crc32c(b'123456789', 0xffffffff) ^ 0xffffffff, 0xE3069283)

    def test_the_head_item_tags_are_the_resource_name_hashes(self):
        expected = {'cap00': 0x6322d3ac, 'cap01': 0x114950af, 'cap02': 0x0219a35b,
                    'glasses_a': 0x619bd36c, 'glasses_b': 0x72cb2098,
                    'glasses_c': 0x00a0a39b, 'glasses_d': 0x546ac770}
        for name, tag in expected.items():
            self.assertEqual(lr.crc32c(name.encode()) & 0x7fffffff, tag, name)
            self.assertEqual(lr.name_hash(0xffffffff, name.encode()), tag, name)
            self.assertEqual(lr.tag_name(tag), name)

    def test_the_game_colours_only_the_standard_cap_and_glasses(self):
        self.assertEqual(lr.tag_role(0x6322d3ac), 'cap')
        self.assertEqual(lr.tag_role(0x619bd36c), 'glasses_a')
        self.assertEqual(lr.tag_role(0x72cb2098), 'glasses_b')
        for tag in (0x114950af, 0x0219a35b, 0x00a0a39b, 0x546ac770):
            self.assertIsNone(lr.tag_role(tag))

    def test_a_cached_hash_is_taken_as_it_is(self):
        self.assertEqual(lr.name_hash(0x12345678, b'cap00'), 0x12345678)
        self.assertEqual(lr.name_hash(0, b'cap00'), 0)      # the game skips a zero hash
        self.assertEqual(lr.name_hash(0xffffffff, b''), 0)  # unreadable text


class Heads(unittest.TestCase):
    BODY, CHILD1, CHILD2 = 0x1000, 0x2000, 0x3000

    def setUp(self):
        p = FakeProc()
        # Two direct children; the first's cap00 name is not cached yet (-1), the second's glasses_b is.
        p.putq(self.BODY + 0x78, self.CHILD1)
        p.putq(self.CHILD1 + 0x80, self.CHILD2)
        p.putq(self.CHILD2 + 0x80, 0)
        self._child(p, self.CHILD1, 'cap00', 0xffffffff, 0xa000, 0x4000, 0x5000, 0x6000, 0xb000, 0xb100, b'HLP_Head', 0x2)
        self._child(p, self.CHILD2, 'glasses_b', 0x72cb2098, 0xc000, 0x7000, 0x8000, 0x9000, 0xd000, 0xd100, b'HLP_Head', 0x0)
        self.p = p

    @staticmethod
    def _child(p, child, name, cache, array, comp, res, text, mover, nameptr, helper, flags):
        p.put32(child + 0x90, 1)
        p.putq(child + 0x98, array)
        p.putq(array, comp)
        p.putq(comp + 0x30, res)
        p.putq(comp + 0x48, child)
        p.putq(res + 0x20, text)
        p.put32(text - 0xc, cache)
        p.put32(text - 8, len(name))
        p.put(text, name.encode())
        p.putq(child + 0x88, flags)
        p.putq(child + 0xb0, mover)
        p.putq(mover + 0xb0, nameptr)
        p.put(nameptr, helper + b'\0')

    def test_a_fresh_copy_reports_the_computed_cap_tag(self):
        rows = lr.heads_state(self.p, self.BODY)
        self.assertEqual(len(rows), 2)
        cap = rows[0]
        self.assertEqual(cap['helper'], 'HLP_Head')
        self.assertTrue(cap['visible'])
        c = cap['component_rows'][0]
        self.assertEqual((c['name'], c['cache'], c['computed']), ('cap00', '0xffffffff', True))
        self.assertEqual((c['hash'], c['tag'], c['role']), ('0x6322d3ac', 'cap00', 'cap'))
        self.assertEqual(cap['roles'], ['cap'])

    def test_a_cached_copy_is_not_reported_as_fresh(self):
        rows = lr.heads_state(self.p, self.BODY)
        c = rows[1]['component_rows'][0]
        self.assertEqual((c['name'], c['computed']), ('glasses_b', False))
        self.assertEqual((c['tag'], c['role']), ('glasses_b', 'glasses_b'))
        self.assertFalse(rows[1]['visible'])

    def test_an_unknown_head_item_has_no_role(self):
        p = FakeProc()
        p.putq(self.BODY + 0x78, self.CHILD1)
        p.putq(self.CHILD1 + 0x80, 0)
        self._child(p, self.CHILD1, 'hat_x', 0xffffffff, 0xa000, 0x4000, 0x5000, 0x6000, 0xb000, 0xb100, b'HLP_Head', 0x2)
        c = lr.heads_state(p, self.BODY)[0]['component_rows'][0]
        self.assertIsNone(c['tag'])
        self.assertIsNone(c['role'])
        self.assertIsNotNone(c['hash'])


class HeadAppearance(unittest.TestCase):
    BODY, CHILD = 0x1000, 0x2000
    APD, SV, ENTRIES = 0x4000, 0x4200, 0x4400

    @staticmethod
    def _entry(p, at, hash_, part, floats, count=None, removed=0):
        key = hash_ | ((part & 0x1ff) << 50)
        vals = list(floats) + [0.0] * (4 - len(floats))
        p.put(at, struct.pack('<QI4f', key, hash_, *vals[:4]))
        p.put(at + 0x1c, bytes([len(floats) if count is None else count, 0, 0, 0, removed]))

    def _setup_art(self, p, child, rows, bad_owner=False, bad_back=False):
        p.putq(child + lr.ENTITY_APD, self.APD)
        p.putq(self.APD, BASE + lr.APD_VTABLE)
        p.putq(self.APD + lr.APD_OWNER, child + (8 if bad_owner else 0))
        p.putq(self.APD + lr.APD_SV, self.SV)
        p.putq(self.SV, BASE + lr.SV_VTABLE)
        p.putq(self.SV + lr.SV_APD, self.APD + (8 if bad_back else 0))
        p.puti32(self.SV + lr.SV_COUNT, len(rows))
        p.putq(self.SV + lr.SV_ENTRIES, self.ENTRIES)
        for i, row in enumerate(rows):
            self._entry(p, self.ENTRIES + i * lr.SV_ENTRY_SIZE, *row)

    def test_heads_read_live_shader_vars_and_applied_variations(self):
        p = FakeProc(base=BASE)
        p.putq(self.BODY + 0x78, self.CHILD)
        Heads._child(p, self.CHILD, 'cap00', 0xffffffff, 0xa000, 0x5000, 0x5200, 0x5400, 0xb000, 0xb100, b'HLP_Head', 0x2)
        # Add two variation components: one applied, one unapplied (must be ignored).
        p.put32(self.CHILD + 0x90, 3)
        for idx, (comp, res, applied, guid) in enumerate((
            (0x6000, 0x6200, 1, bytes(range(16))),
            (0x6100, 0x6300, 0, bytes(range(16, 32))),
        ), start=1):
            p.putq(0xa000 + 8 * idx, comp)
            p.putq(comp, BASE + lr.VARIATION_VTABLE)
            p.putq(comp + 0x48, self.CHILD)
            p.putq(comp + 0x30, res)
            p.put(comp + lr.VARIATION_APPLIED, bytes([applied]))
            p.putq(res, BASE + lr.VARIATION_RESOURCE_VTABLE)
            p.put(res + lr.RESOURCE_GUID, guid)
        # Live shader vars: one live, one removed, one duplicate key updated, one non-finite skipped.
        self._setup_art(p, self.CHILD, [
            (0x11223344, 0x1ff, [1.0], 1, 0),
            (0x55667788, 0x1ff, [9.0], 1, 1),          # removed
            (0x11223344, 0x1ff, [3.0], 1, 0),          # updates same (hash, part)
            (0x99aabbcc, 2, [0.25, 0.5, 0.75], 3, 0),
            (0xdeadbeef, 0x1ff, [float('nan')], 1, 0),  # non-finite skipped
        ])
        rows = lr.heads_state(p, self.BODY)
        self.assertEqual(len(rows), 1)
        row = rows[0]
        self.assertEqual(row['roles'], ['cap'])
        self.assertEqual(row['art'], hex(self.APD))
        self.assertEqual(row['holder'], hex(self.SV))
        self.assertEqual([(v['hash'], v['part'], v['floats']) for v in row['shader_vars']], [
            ('0x11223344', 0x1ff, [3.0]),
            ('0x99aabbcc', 2, [0.25, 0.5, 0.75]),
        ])
        self.assertEqual(len(row['variations']), 1)
        self.assertEqual(row['variations'][0]['guid'], bytes(range(16)).hex())
        self.assertEqual(row['variations'][0]['guid_id'], hex(lr.fnv1a64(bytes(range(16)))))

    def test_bad_apd_owner_or_sv_backlink_yields_no_shader_vars(self):
        for kwargs in (dict(bad_owner=True), dict(bad_back=True)):
            with self.subTest(**kwargs):
                p = FakeProc(base=BASE)
                self._setup_art(p, self.CHILD, [(0x11223344, 0x1ff, [3.0], 1, 0)], **kwargs)
                _, _, svs = lr.shader_vars_state(p, self.CHILD)
                self.assertEqual(svs, [])

    @unittest.skipUnless(MOD_LOOKS.exists() and MOD_GEARLOOK.exists(), 'the mod checkout is not here')
    def test_reader_constants_match_mod_headers(self):
        looks = MOD_LOOKS.read_text()
        gearlook = MOD_GEARLOOK.read_text()
        self.assertIn(f'PorterInventory={lr.INV:#x}', looks)
        self.assertIn(f'PorterStreaming={lr.STREAM:#x}', looks)
        self.assertIn(f'InventoryOutfit={lr.OUTFIT:#x}', looks)
        self.assertIn(f'ApdVtable={lr.APD_VTABLE:#x}', gearlook)
        self.assertIn(f'VariationVtable={lr.VARIATION_VTABLE:#x}', gearlook)
        self.assertIn(f'VariationResourceVtable={lr.VARIATION_RESOURCE_VTABLE:#x}', gearlook)
        self.assertIn(f'SvVtable={lr.SV_VTABLE:#x}', gearlook)
        self.assertIn(f'HashDither={lr.HASH_DITHER:#x}', gearlook)
        # The BB pod light trace: the stress-driven pair and the static bottom pair are separate constants.
        self.assertIn(f'PorterParams={lr.BB_PARAMS:#x}', gearlook)
        self.assertIn(f'ParamStress={lr.BB_STRESS:#x}', gearlook)
        self.assertIn(f'ParamMax={lr.BB_MAX:#x}', gearlook)
        self.assertIn(f'InventoryPod={lr.BB_POD:#x}', gearlook)
        self.assertIn(f'EntityReference={lr.ENTITY_REFERENCE:#x}', gearlook)
        self.assertIn(f'PodVtable={lr.BB_POD_VTABLE:#x}', gearlook)
        self.assertIn(f'HashLightColour=0x{lr.BB_LIGHT["colour"]:08x}', gearlook)
        self.assertIn(f'HashLightIntensity=0x{lr.BB_LIGHT["intensity"]:08x}', gearlook)
        self.assertIn(f'HashBottomLightColour=0x{lr.BB_BOTTOM["colour"]:08x}', gearlook)
        self.assertIn(f'HashBottomLightIntensity=0x{lr.BB_BOTTOM["intensity"]:08x}', gearlook)
        self.assertIn(f'InventoryBlack={lr.BB_BLACK:#x}', gearlook)
        self.assertIn(f'BlackMask=0x{lr.BB_BLACK_MASK:02x}', gearlook)
        if MOD_GEAR.exists() and MOD_LAYOUT.exists():
            gear = MOD_GEAR.read_text()
            layout = MOD_LAYOUT.read_text()
            self.assertIn(f'Vtable={lr.ENTITY_VTABLE:#x}', layout)
            self.assertIn(f'BackpackVtable={lr.BACKPACK_VTABLE:#x}', gear)
            self.assertIn(f'HelperMoverVtable={lr.HELPER_MOVER_VTABLE:#x}', gear)
            self.assertIn(f'BackpackMoverVtable={lr.BACKPACK_MOVER_VTABLE:#x}', gear)
            self.assertIn(f'MaxPieces={lr.GEAR_MAX_PIECES}', gear)
            # The exact pod guard's bounds and component identities.
            self.assertIn(f'ComponentOwner={lr.COMPONENT_OWNER:#x}', gearlook)
            self.assertIn(f'MaxComponents={lr.MAX_COMPONENTS}', gear)
            self.assertIn('InventoryVtable=game::DSPlayerInventoryComponent::Vtable', gear)
            self.assertRegex(layout, rf'namespace DSPlayerInventoryComponent {{\s*constexpr uint64_t Vtable={lr.INVENTORY_VTABLE:#x};')
            self.assertIn(f'Vtable={lr.PARAMS_VTABLE:#x}', layout)


class BbLight(unittest.TestCase):
    """The read-only BB pod diagnostic: stress, the inside-light pair and the static bottom pair kept apart, in the
    game's visual table (where its own stress update writes) and the pod's ArtParts (the mod's accessor)."""
    PORTER, PARAMS, INV, POD = 0x1000, 0x2000, 0x3000, 0x4000
    APD, SV, ENTRIES, ARR, COMP = 0x5000, 0x6000, 0x7000, 0x8000, 0x9000
    ROWS = [(0x4358c509, 0x1ff, [1.0, 0.5, 0.1]),      # LightColor, all parts
            (0x381eb25b, 0x1ff, [1.0]),                # LightIntensity
            (0x0978e0a1, 0x1ff, [0.1, 0.2, 0.9]),      # BottomLightColor
            (0x2b11751d, 0x1ff, [0.3]),                # BottomLightIntensity
            (0x0e31c57a, 0x1ff, [1.0]),                # GridMask
            (0x11223344, 2, [9.0])]                    # something else

    @staticmethod
    def _entry(p, at, hash_, part, floats, count=None, removed=0):
        key = hash_ | ((part & 0x1ff) << 50)
        vals = list(floats) + [0.0] * (4 - len(floats))
        p.put(at, struct.pack('<QI4f', key, hash_, *vals[:4]))
        p.put(at + 0x1c, bytes([len(floats) if count is None else count, 0, 0, 0, removed]))

    @staticmethod
    def _visual(p, i, hash_, target_colour, target_values, current_colour, current_values, flags=2):
        at = BbLight.PORTER + lr.BB_VISUAL + lr.BB_VISUAL_ENTRY + i * lr.BB_VISUAL_STRIDE
        p.put32(at + lr.BB_VISUAL_HASH, hash_)
        p.put(at + 0x00, struct.pack('<3f', *target_colour))
        p.put(at + 0x10, struct.pack('<3f', *current_colour))
        p.put(at + 0x24, struct.pack('<f', current_values[0]))
        p.put(at + 0x28, struct.pack('<2f', *target_values))
        p.put(at + 0x30, struct.pack('<2f', *current_values[1:]))
        p.put(at + lr.BB_VISUAL_FLAGS, bytes([flags]))

    def setUp(self):
        p = FakeProc(base=BASE)
        p.putq(self.PORTER + lr.BB_PARAMS, self.PARAMS)
        p.putq(self.PORTER + lr.INV, self.INV)
        # The exact readBb guards: the parameter and inventory components have their vtables and owner back-links.
        p.putq(self.PARAMS, BASE + lr.PARAMS_VTABLE)
        p.putq(self.PARAMS + lr.COMPONENT_OWNER, self.PORTER)
        p.putq(self.INV, BASE + lr.INVENTORY_VTABLE)
        p.putq(self.INV + lr.COMPONENT_OWNER, self.PORTER)
        p.put(self.PARAMS + lr.BB_STRESS, struct.pack('<f', 30.0))
        p.put(self.PARAMS + lr.BB_MAX, struct.pack('<f', 100.0))
        p.putq(self.INV + lr.BB_POD, self.POD + lr.ENTITY_REFERENCE)
        # The porter's visual table: the game's stress update 0x27F9290 writes the target fields.
        self._visual(p, 0, 0x4358c509, [1.0, 0.5, 0.1], [0.0, 0.0], [1.0, 0.5, 0.1], [0.0, 0.0, 0.0])
        self._visual(p, 1, 0x381eb25b, [0.0, 0.0, 0.0], [1.0, 1.0], [0.0, 0.0, 0.0], [1.0, 0.0, 0.0])
        self._visual(p, 2, 0x0978e0a1, [0.1, 0.2, 0.9], [0.0, 0.0], [0.1, 0.2, 0.9], [0.0, 0.0, 0.0])
        self._visual(p, 3, 0x2b11751d, [0.0, 0.0, 0.0], [0.3, 0.3], [0.0, 0.0, 0.0], [0.3, 0.0, 0.0])
        self._visual(p, 4, 0x0e31c57a, [0.0, 0.0, 0.0], [1.0, 1.0], [0.0, 0.0, 0.0], [1.0, 0.0, 0.0])
        # The pod entity, with its DSBBPodComponent and its ArtPartsData -> shader variable component.
        p.put32(self.POD + 0x90, 1)
        p.putq(self.POD + 0x98, self.ARR)
        p.putq(self.ARR, self.COMP)
        p.putq(self.COMP, BASE + lr.BB_POD_VTABLE)
        p.putq(self.POD + lr.ENTITY_APD, self.APD)
        p.putq(self.APD, BASE + lr.APD_VTABLE)
        p.putq(self.APD + lr.APD_OWNER, self.POD)
        p.putq(self.APD + lr.APD_SV, self.SV)
        p.putq(self.SV, BASE + lr.SV_VTABLE)
        p.putq(self.SV + lr.SV_APD, self.APD)
        p.puti32(self.SV + lr.SV_COUNT, len(self.ROWS))
        p.putq(self.SV + lr.SV_ENTRIES, self.ENTRIES)
        for i, row in enumerate(self.ROWS):
            self._entry(p, self.ENTRIES + i * lr.SV_ENTRY_SIZE, *row)
        self.p = p

    def test_the_inside_light_and_the_bottom_light_are_separate_candidates(self):
        s = lr.bb_state(self.p, self.PORTER)
        self.assertEqual((s['porter'], s['pod'], s['pod_is_pod']), (hex(self.PORTER), hex(self.POD), True))
        self.assertEqual((s['stress'], s['max'], s['percent']), (30.0, 100.0, 30))
        # The game's own table: the target fields it writes and the current fields it reads.
        light = s['visual']['candidates']['light']
        self.assertEqual((light['colour']['hash'], light['colour']['name']), (hex(0x4358c509), 'LightColor'))
        self.assertEqual(light['colour']['entry']['target_colour'], [1.0, 0.5, 0.1])
        self.assertEqual(light['colour']['entry']['current_colour'], [1.0, 0.5, 0.1])
        self.assertEqual(light['intensity']['entry']['target_values'], [1.0, 1.0])
        self.assertEqual(light['intensity']['entry']['current_values'][0], 1.0)
        bottom = s['visual']['candidates']['bottom']
        self.assertEqual((bottom['colour']['name'], bottom['colour']['entry']['target_colour']),
                         ('BottomLightColor', [0.1, 0.2, 0.9]))
        self.assertEqual((bottom['intensity']['name'], bottom['intensity']['entry']['target_values'][0]),
                         ('BottomLightIntensity', 0.3))
        self.assertEqual({e['name'] for e in s['visual']['entries']},
                         {'LightColor', 'LightIntensity', 'BottomLightColor', 'BottomLightIntensity', 'GridMask'})
        # The pod's ArtParts (the mod's accessor): the same hashes, separate values.
        art = s['art']['candidates']['light']
        self.assertEqual((art['colour']['name'], art['colour']['floats']), ('LightColor', [1.0, 0.5, 0.1]))
        self.assertEqual((art['intensity']['name'], art['intensity']['floats']), ('LightIntensity', [1.0]))
        self.assertEqual(s['art']['candidates']['bottom']['intensity']['floats'], [0.3])
        self.assertEqual({e['part'] for e in s['art']['entries']}, {2, 0x1ff})

    def test_a_stress_change_moves_the_inside_light_not_the_bottom(self):
        first = lr.bb_state(self.p, self.PORTER)
        # The game's stress update writes the visual table's target LightColor and LightIntensity; the bottom pair stays.
        self._visual(self.p, 0, 0x4358c509, [1.0, 0.04, 0.02], [0.0, 0.0], [1.0, 0.04, 0.02], [0.0, 0.0, 0.0])
        self._visual(self.p, 1, 0x381eb25b, [0.0, 0.0, 0.0], [2.5, 2.5], [0.0, 0.0, 0.0], [2.5, 0.0, 0.0])
        second = lr.bb_state(self.p, self.PORTER)
        self.assertEqual(set(lr.bb_diff(first, second)), {'visual_light_colour', 'visual_light_intensity'})
        # The pod's ArtParts is a separate table: moving it is reported on its own (the accessor the mod writes).
        self._entry(self.p, self.ENTRIES + 0 * lr.SV_ENTRY_SIZE, 0x4358c509, 0x1ff, [0.2, 0.3, 0.4])
        self._entry(self.p, self.ENTRIES + 1 * lr.SV_ENTRY_SIZE, 0x381eb25b, 0x1ff, [0.9])
        third = lr.bb_state(self.p, self.PORTER)
        self.assertEqual(set(lr.bb_diff(second, third)), {'art_light_colour', 'art_light_intensity'})
        # Moving the bottom light later is reported on its own.
        self._visual(self.p, 3, 0x2b11751d, [0.0, 0.0, 0.0], [0.7, 0.7], [0.0, 0.0, 0.0], [0.7, 0.0, 0.0])
        fourth = lr.bb_state(self.p, self.PORTER)
        self.assertEqual(set(lr.bb_diff(third, fourth)), {'visual_bottom_intensity'})

    def test_no_pod_still_reports_the_stress_and_the_visual_table(self):
        self.p.putq(self.INV + lr.BB_POD, 0)
        s = lr.bb_state(self.p, self.PORTER)
        self.assertEqual((s['pod'], s['pod_is_pod']), (None, False))
        self.assertEqual(s['pod_guard'], 'no_pod_pointer')
        self.assertEqual(s['percent'], 30)
        self.assertTrue(s['visual']['candidates']['light']['colour']['present'])
        self.assertFalse(any(r['present'] for pair in s['art']['candidates'].values() for r in pair.values()))
        self.assertEqual(lr.bb_state(FakeProc(), 0)['porter'], None)


class PodGuard(unittest.TestCase):
    """The exact pod guard: the same component count bound and vtable test mod/gearlook.cpp isPodEntity uses, the
    readBb inventory/params vtable+owner checks, and the port of the retest proof (a nonzero inventory pointer that is
    not a pod while the porter's own gear child is)."""

    PORTER, PARAMS, INV = 0x1000, 0x2000, 0x3000

    @staticmethod
    def _component(p, entity, index, array, vtable_rva):
        p.putq(array + 8 * index, 0x9000 + 0x100 * index)
        p.putq(0x9000 + 0x100 * index, BASE + vtable_rva)

    def _porter(self, base_writer=True):
        p = FakeProc(size=0x40000, base=BASE)
        p.putq(self.PORTER + lr.BB_PARAMS, self.PARAMS)
        p.putq(self.PORTER + lr.INV, self.INV)
        if base_writer:
            p.putq(self.PARAMS, BASE + lr.PARAMS_VTABLE)
            p.putq(self.PARAMS + lr.COMPONENT_OWNER, self.PORTER)
            p.putq(self.INV, BASE + lr.INVENTORY_VTABLE)
            p.putq(self.INV + lr.COMPONENT_OWNER, self.PORTER)
        p.put(self.PARAMS + lr.BB_STRESS, struct.pack('<f', 0.0))
        p.put(self.PARAMS + lr.BB_MAX, struct.pack('<f', 1000.0))
        return p

    def test_is_pod_uses_the_mods_exact_component_bound(self):
        # MaxComponents=256: a pod at index 255 is found, but a count of 257 is rejected even with a pod at index 256.
        p = FakeProc(size=0x40000, base=BASE)
        ent, arr = 0x10000, 0x11000
        p.put32(ent + 0x90, 256)
        p.putq(ent + 0x98, arr)
        self._component(p, ent, 255, arr, lr.BB_POD_VTABLE)
        self.assertTrue(lr.is_pod(p, ent))
        self.assertEqual(lr.pod_components(p, ent), (256, 1))

        p.put32(ent + 0x90, 257)
        self._component(p, ent, 256, arr, lr.BB_POD_VTABLE)
        self.assertFalse(lr.is_pod(p, ent))
        self.assertEqual(lr.pod_components(p, ent), (257, 0))
        self.assertEqual(lr.MAX_COMPONENTS, 256)

        # A nonzero object with no DSBBPodComponent is not a pod.
        p.put32(ent + 0x90, 2)
        p.putq(arr, 0x20000)
        p.putq(0x20000, BASE + 0x3d04050)
        self.assertFalse(lr.is_pod(p, ent))

    def test_nonzero_inventory_pod_that_is_not_a_pod_yields_the_verified_gear_pod(self):
        # The retest proof: +0x4d48 is nonzero but has no DSBBPodComponent, while a porter gear child does.
        p = self._porter()
        fake_pod = 0x5000
        p.putq(self.INV + lr.BB_POD, fake_pod + lr.ENTITY_REFERENCE)
        p.put32(fake_pod + 0x90, 3)
        p.putq(fake_pod + 0x98, 0x5100)
        for i in range(3):
            p.putq(0x5100 + 8 * i, 0x5200 + 0x100 * i)
            p.putq(0x5200 + 0x100 * i, BASE + lr.VARIATION_VTABLE)
        gear_pod = 0x6000
        p.putq(self.PORTER + 0x78, gear_pod)
        p.putq(gear_pod + 0x80, 0)
        p.putq(gear_pod + 0x88, 0x2)
        p.put32(gear_pod + 0x90, 1)
        p.putq(gear_pod + 0x98, 0x6100)
        p.putq(0x6100, 0x6200)
        p.putq(0x6200, BASE + lr.BB_POD_VTABLE)

        s = lr.bb_state(p, self.PORTER)
        self.assertEqual(s['pod'], hex(fake_pod))
        self.assertTrue(s['params_verified'])
        self.assertTrue(s['inventory_verified'])
        self.assertFalse(s['pod_is_pod'])
        self.assertEqual(s['pod_guard'], 'no_pod_component')
        self.assertEqual((s['pod_component_count'], s['pod_matching_components']), (3, 0))
        self.assertEqual(s['gear_pod'], hex(gear_pod))
        self.assertTrue(s['gear_pod_is_pod'])
        self.assertEqual(lr.find_pod_child(p, self.PORTER), gear_pod)

    def test_unverified_inventory_is_not_trusted_even_with_a_pod_shaped_pointer(self):
        p = self._porter(base_writer=False)      # the inventory vtable/owner do not check out
        pod = 0x5000
        p.putq(self.INV + lr.BB_POD, pod + lr.ENTITY_REFERENCE)
        p.put32(pod + 0x90, 1)
        p.putq(pod + 0x98, 0x5100)
        p.putq(0x5100, 0x5200)
        p.putq(0x5200, BASE + lr.BB_POD_VTABLE)
        s = lr.bb_state(p, self.PORTER)
        self.assertFalse(s['inventory_verified'])
        self.assertFalse(s['pod_is_pod'])
        self.assertEqual(s['pod_guard'], 'inventory_unverified')
        # The raw component scan still reports what the pointer holds; the guard refuses to trust it.
        self.assertEqual((s['pod_component_count'], s['pod_matching_components']), (1, 1))


class GearLooksRead(unittest.TestCase):
    """Read-only E7 gear/gearlooks inspection: worn_index, ordinals, resourcesOf held variations, and pod copies."""

    @staticmethod
    def _var_res(p, addr, seed):
        guid = bytes((seed + i) & 0xff for i in range(16))
        p.putq(addr, BASE + lr.VARIATION_RESOURCE_VTABLE)
        p.put(addr + lr.RESOURCE_GUID, guid)
        return hex(lr.fnv1a64(guid))

    @staticmethod
    def _sv_entry(p, at, hash_, part, floats, count=None, removed=0):
        key = hash_ | ((part & 0x1ff) << 50)
        vals = list(floats) + [0.0] * (4 - len(floats))
        p.put(at, struct.pack('<QI4f', key, hash_, *vals[:4]))
        p.put(at + 0x1c, bytes([len(floats) if count is None else count, 0, 0, 0, removed]))

    def _put_gear_child(self, p, ent, vt_rva, mover, mover_vt_rva, nameptr, helper, flags, next_sib=0):
        p.putq(ent, BASE + vt_rva)
        p.putq(ent + 0x80, next_sib)
        p.putq(ent + 0x88, flags)
        p.putq(ent + 0xb0, mover)
        if mover:
            p.putq(mover, BASE + mover_vt_rva)
            p.putq(mover + 0xb0, nameptr)
            p.put(nameptr, helper.encode() + b'\0')

    def test_held_variations_of_mirrors_mod_resources_of(self):
        p = FakeProc(size=0x30000, base=BASE)
        ent = 0x11000
        arr = 0x11200
        comp_var, res_applied = 0x11400, 0x11500
        comp_other, res_other = 0x11600, 0x11800
        res_ptr, res_el0, res_el1, el_arr = 0x12000, 0x12100, 0x12200, 0x12400

        id_applied = self._var_res(p, res_applied, 10)
        id_ptr = self._var_res(p, res_ptr, 60)
        id_el0 = self._var_res(p, res_el0, 70)
        id_el1 = self._var_res(p, res_el1, 80)

        p.put32(ent + 0x90, 2)
        p.putq(ent + 0x98, arr)
        p.putq(arr, comp_var)
        p.putq(arr + 8, comp_other)

        p.putq(comp_var, BASE + lr.VARIATION_VTABLE)
        p.putq(comp_var + 0x48, ent)
        p.putq(comp_var + 0x30, res_applied)
        p.put(comp_var + lr.VARIATION_APPLIED, b'\x01')

        p.putq(comp_other, BASE + 0x1234)
        p.putq(comp_other + 0x48, ent)
        p.putq(comp_other + 0x30, res_other)
        p.putq(res_other + 0x20, res_ptr)
        p.put32(res_other + 0x40, 2)
        p.put32(res_other + 0x44, 4)
        p.putq(res_other + 0x48, el_arr)
        p.putq(el_arr, res_el0)
        p.putq(el_arr + 8, res_el1)

        held = lr.held_variations_of(p, ent)
        self.assertEqual(held, sorted([id_applied, id_ptr, id_el0, id_el1]))
        # Pointer to non-variation resource is ignored.
        p.putq(res_other + 0x20, 0x13000)
        self.assertNotIn(id_ptr, lr.held_variations_of(p, ent))

    def test_gear_state_tracks_worn_index_ordinals_pod_candidates_and_exclusions(self):
        p = FakeProc(size=0x30000, base=BASE)
        root = 0x10000
        bp, hid, pod, baby = 0x10200, 0x10400, 0x10600, 0x10800
        p.putq(root + 0x78, bp)
        self._put_gear_child(p, bp, lr.BACKPACK_VTABLE, 0x11000, lr.BACKPACK_MOVER_VTABLE, 0x11100, 'HLP_Backpack', 0x2, hid)
        self._put_gear_child(p, hid, lr.ENTITY_VTABLE, 0x11200, lr.HELPER_MOVER_VTABLE, 0x11300, 'HLP_Bbp', 0x0, pod)
        self._put_gear_child(p, pod, lr.ENTITY_VTABLE, 0x11400, lr.HELPER_MOVER_VTABLE, 0x11500, 'HLP_Bbp', 0x2, baby)
        self._put_gear_child(p, baby, lr.ENTITY_VTABLE, 0x11600, lr.BACKPACK_MOVER_VTABLE, 0x11700, 'HLP_Bbp', 0x2, 0)

        # Backpack has applied variation + one ordinary shader var + dither (excluded).
        id_gold = self._var_res(p, 0x13000, 5)
        p.put32(bp + 0x90, 1); p.putq(bp + 0x98, 0x13100); p.putq(0x13100, 0x13200)
        p.putq(0x13200, BASE + lr.VARIATION_VTABLE); p.putq(0x13200 + 0x48, bp)
        p.putq(0x13200 + 0x30, 0x13000); p.put(0x13200 + lr.VARIATION_APPLIED, b'\x01')
        p.putq(bp + lr.ENTITY_APD, 0x13400); p.putq(0x13400, BASE + lr.APD_VTABLE); p.putq(0x13400 + lr.APD_OWNER, bp)
        p.putq(0x13400 + lr.APD_SV, 0x13600); p.putq(0x13600, BASE + lr.SV_VTABLE); p.putq(0x13600 + lr.SV_APD, 0x13400)
        p.puti32(0x13600 + lr.SV_COUNT, 2); p.putq(0x13600 + lr.SV_ENTRIES, 0x13800)
        self._sv_entry(p, 0x13800, 0x3a3714ed, 0x1ff, [22.0])
        self._sv_entry(p, 0x13800 + lr.SV_ENTRY_SIZE, lr.HASH_DITHER, 0x1ff, [0.5])

        # Pod has DSBBPodComponent + LightColor/LightIntensity + BottomLightIntensity.
        p.put32(pod + 0x90, 1); p.putq(pod + 0x98, 0x14000); p.putq(0x14000, 0x14100)
        p.putq(0x14100, BASE + lr.BB_POD_VTABLE)
        p.putq(pod + lr.ENTITY_APD, 0x14400); p.putq(0x14400, BASE + lr.APD_VTABLE); p.putq(0x14400 + lr.APD_OWNER, pod)
        p.putq(0x14400 + lr.APD_SV, 0x14600); p.putq(0x14600, BASE + lr.SV_VTABLE); p.putq(0x14600 + lr.SV_APD, 0x14400)
        p.puti32(0x14600 + lr.SV_COUNT, 3); p.putq(0x14600 + lr.SV_ENTRIES, 0x14800)
        self._sv_entry(p, 0x14800, 0x4358c509, 0x1ff, [1.0, 0.3, 0.05])
        self._sv_entry(p, 0x14800 + lr.SV_ENTRY_SIZE, 0x381eb25b, 0x1ff, [1.5])
        self._sv_entry(p, 0x14800 + 2 * lr.SV_ENTRY_SIZE, 0x2b11751d, 0x1ff, [0.3])

        rows = lr.gear_state(p, root, is_porter=True)
        self.assertEqual(len(rows), 4)
        self.assertEqual([(r['helper'], r['ordinal'], r['visible'], r['worn_index'], r['entity_kind']) for r in rows], [
            ('HLP_Backpack', 0, True, 0, 'backpack'),
            ('HLP_Bbp', 0, False, None, 'entity'),   # hidden child increments HLP_Bbp ordinal, no worn_index
            ('HLP_Bbp', 1, True, 1, 'entity'),
            ('HLP_Bbp', 2, True, 2, 'entity'),
        ])
        self.assertEqual([v['guid_id'] for v in rows[0]['variations']], [id_gold])
        self.assertEqual(rows[0]['held_variation_ids'], [id_gold])
        by_h = {v['hash']: v for v in rows[0]['shader_vars']}
        self.assertFalse(by_h['0x3a3714ed']['excluded'])
        self.assertTrue(by_h[hex(lr.HASH_DITHER)]['excluded'])
        self.assertTrue(rows[2]['is_pod'])
        self.assertEqual(rows[2]['bb_candidates']['light']['colour']['floats'], [1.0, 0.3, 0.05])
        self.assertEqual(rows[2]['bb_candidates']['light']['intensity']['floats'], [1.5])
        self.assertEqual(rows[2]['bb_candidates']['bottom']['intensity']['floats'], [0.3])
        self.assertIsNone(rows[0]['bb_candidates'])


class PoseRead(unittest.TestCase):
    """`pose`: a piece's pose in its body's frame and the baby's in the pod's frame, so a copy can be set against the
    porter's own piece whatever way the two bodies face."""

    def put_pose(self, f, entity, pos, rows):
        f.put(entity + lr.ENTITY_POSITION, struct.pack('<3d', *pos))
        f.put(entity + lr.ENTITY_ROTATION, struct.pack('<9f', *[x for r in rows for x in r]))

    def test_pose_in_is_the_frames_rows(self):
        # A frame turned 90 degrees (its right is world +y): a point 1 m along world +y is 1 m along its right.
        frame = ([10.0, 20.0, 30.0], [[0, 1, 0], [-1, 0, 0], [0, 0, 1]])
        at, rows = lr.pose_in(frame, ([10.0, 21.0, 30.5], [[0, 1, 0], [-1, 0, 0], [0, 0, 1]]))
        self.assertEqual([round(v, 6) for v in at], [1.0, 0.0, 0.5])
        self.assertEqual([[round(v, 6) for v in r] for r in rows], [[1, 0, 0], [0, 1, 0], [0, 0, 1]])
        # A pose turned half a turn about the frame's right: forward and up are reversed in the frame.
        _, rows = lr.pose_in(frame, ([10.0, 20.0, 30.0], [[0, 1, 0], [1, 0, 0], [0, 0, -1]]))
        self.assertEqual([[round(v, 6) for v in r] for r in rows], [[1, 0, 0], [0, -1, 0], [0, 0, -1]])

    def test_pose_state_reads_pieces_movers_and_the_second_on_a_helper(self):
        f = FakeProc(size=0x40000, base=BASE)
        body, pod, baby, mover_a, mover_b, name = 0x1000, 0x2000, 0x3000, 0x4000, 0x5000, 0x6000
        f.put(name, b'HLP_Bbp\0')
        self.put_pose(f, body, (100.0, 200.0, 10.0), [[1, 0, 0], [0, 1, 0], [0, 0, 1]])
        self.put_pose(f, pod, (100.0, 200.3, 11.2), [[1, 0, 0], [0, 1, 0], [0, 0, 1]])
        self.put_pose(f, baby, (100.0, 200.4, 11.1), [[1, 0, 0], [0, -1, 0], [0, 0, -1]])
        f.putq(body + 0x78, pod); f.putq(pod + 0x80, baby); f.putq(baby + 0x80, 0)
        for e, m, vt in ((pod, mover_a, lr.HELPER_MOVER_VTABLE), (baby, mover_b, lr.BACKPACK_MOVER_VTABLE)):
            f.putq(e + 0xb0, m); f.putq(m, BASE + vt); f.putq(m + 0xb0, name); f.putq(e + 0x88, 0x2)
        f.put(mover_a + lr.MOVER_LOCAL, struct.pack('<16f', 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1)); f.put(mover_a + lr.MOVER_IDENTITY, b'\x01')
        f.put(mover_b + lr.MOVER_LOCAL, struct.pack('<16f', 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, -0.019, -0.159, 1))
        out = lr.pose_state(f, body)
        self.assertEqual(out['root'], hex(body))
        pod_row, baby_row = out['pieces']
        self.assertEqual((pod_row['helper'], pod_row['mover'], pod_row['mover_identity']), ('HLP_Bbp', 'plain', 1))
        self.assertEqual(pod_row['at'], [0.0, 0.3, 1.2])
        self.assertNotIn('in_first', pod_row)
        self.assertEqual(baby_row['mover'], 'customized')
        self.assertEqual(baby_row['mover_local'][12:15], [0.0, -0.019, -0.159])
        self.assertEqual(baby_row['in_first']['at'], [0.0, 0.1, -0.1])
        self.assertEqual(baby_row['in_first']['rows'], [[1, 0, 0], [0, -1, 0], [0, 0, -1]])

    def test_an_unreadable_root_has_no_pieces(self):
        out = lr.pose_state(FakeProc(base=BASE), 0)
        self.assertEqual(out['pieces'], [])


if __name__ == '__main__':
    unittest.main()
