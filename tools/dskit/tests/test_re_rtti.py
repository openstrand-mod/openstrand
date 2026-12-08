"""The RTTI atlas (kit/re/rtti_dump.py + kit/re/re.py) against facts the research record established independently
(mod/game_offsets.md, research/*.md): descriptor addresses, sizes, constructors, vtables, member offsets and enum values.
The facts tests use the dump at <dsconfig state>/re/rtti.json (or $DSKIT_RE_DIR); without it they dump the pinned
ds.exe into a temporary folder, and skip when neither exists. The query tests run on a small synthetic dump, always."""
import contextlib
import importlib.util
import io
import json
import os
from pathlib import Path
import sqlite3
import tempfile
import unittest

import testenv  # noqa: F401  (first: the settings the tests run under)

RE_DIR = Path(__file__).resolve().parents[1] / 'kit' / 're'
PINNED_SHA256 = '9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b'   # build 13300582


def load(name):
    # by path: kit/re holds re.py, which must never be put on sys.path (it would shadow the standard `re`)
    spec = importlib.util.spec_from_file_location('ds_re_' + name, RE_DIR / (name + '.py'))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


rtti_dump = load('rtti_dump')
re_cli = load('re')
_ATLAS = None
_TMP = None


def atlas():
    """The real dump (made on the fly from the pinned binary if only the binary is there), or skip."""
    global _ATLAS, _TMP
    if _ATLAS is not None:
        return _ATLAS
    db = rtti_dump.default_out_dir() / 'rtti.json'
    if not db.exists():
        exe = os.environ.get('DS_EXE', rtti_dump.DEFAULT_EXE)
        if not os.path.exists(exe):
            raise unittest.SkipTest('no RTTI dump and no ds.exe')
        _TMP = tempfile.TemporaryDirectory()
        db = Path(_TMP.name) / 'rtti.json'
        db.write_text(json.dumps(rtti_dump.run(exe, quiet=True)))
    _ATLAS = re_cli.Atlas(db)
    if _ATLAS.binary['sha256'] != PINNED_SHA256:
        raise unittest.SkipTest('the dump is of another build')
    return _ATLAS


def member(t, name):
    """The flattened member NAME of compound t: (offset, type, declaring type, is property)."""
    for r in atlas().flat(t):
        if r['name'] == name:
            return r['offset'], r['type'], r['owner'], r['property']
    raise AssertionError('%s has no member %s' % (t['name'], name))


class Facts(unittest.TestCase):
    """Each block cites where the fact was established before this tool existed."""

    def t(self, name):
        return atlas().get(name)

    def offs(self, tname, expect):
        t = self.t(tname)
        for name, off in expect.items():
            self.assertEqual(member(t, name)[0], off, '%s.%s' % (tname, name))

    def test_spawnpoint(self):
        # game_offsets.md "The partner's own body: the engine's spawn path, read from RTTI"
        t = self.t('Spawnpoint')
        self.assertEqual((t['rva'], t['size'], t['ctor'], t['dtor']), ('0x4b1dbc0', 0x1b0, '0x23cd210', '0x23cd230'))
        self.offs('Spawnpoint', {'ObjectUUID': 0x8, 'SpawnSetup': 0x88, 'EntityResource': 0x90,
                                 'FactsArePersistent': 0xb0, 'AutoSpawn': 0xb1})
        self.assertEqual(member(t, 'ObjectUUID')[1], 'GGUUID')
        self.assertEqual(member(t, 'Orientation')[1:], ('WorldTransform', 'WorldNode', True))
        orient = next(m for m in self.t('WorldNode')['members'] if m.get('name') == 'Orientation')
        self.assertEqual((orient['getter'], orient['setter']), ('0x1dfe580', '0x1dfe5c0'))
        self.assertEqual(atlas().chain(t)[:3], ['SpawnpointBase', 'ParentWorldNode', 'WorldNode'])

    def test_entity_and_akukan(self):
        # game_offsets.md, same section, and "Entity reflection names +0x260 ActivationPolicy"
        t = self.t('Entity')
        self.assertEqual((t['rva'], t['size'], t['ctor'], t['dtor']), ('0x4afcdb0', 0x330, '0x2330720', '0x2330780'))
        self.offs('Entity', {'Resource': 0x58, 'Model': 0xb8, 'ActivationPolicy': 0x260})
        a = self.t('DSPlayerAKukanEntity')
        self.assertEqual((a['rva'], a['size'], a['ctor'], a['dtor']), ('0x4bca020', 0x7a0, '0x26eeb20', '0x26eeb40'))
        self.assertEqual([b['type'] for b in a['bases']], ['Entity'])
        self.assertFalse([m for m in a['members'] if not m.get('heading')])
        self.assertEqual(self.t('EntityResource')['rva'], '0x4b02810')
        self.assertEqual(self.t('SpawnSetup')['rva'], '0x4ed4830')

    def test_carrier_component_vtable(self):
        # game_offsets.md "Carried cargo": DSBaggage2CarrierComponent (vtable 3dd9750, type 4c39790, 0xb0 bytes)
        t = self.t('DSBaggage2CarrierComponent')
        self.assertEqual((t['rva'], t['size']), ('0x4c39790', 0xb0))
        self.assertIn('0x3dd9750', t['vtables'])
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            atlas().cmd_desc('0x3dd9750')
        self.assertIn('vtable of DSBaggage2CarrierComponent', out.getvalue())

    def test_runtime_filled_collision_layer_enum(self):   # the table is built by an initializer at start up (was 122 rows of None)
        e = atlas().get('EPhysicsCollisionLayerGame')
        if not e.get('runtime_init'):
            self.skipTest('dump made without code.sqlite beside it (python3 kit/re/rtti_dump.py)')
        by = {v['value']: v['name'] for v in e['values']}
        self.assertEqual((by[1], by[2], by[3], by[50], by[123]), ('Static', 'Dynamic HQ', 'Dynamic', 'Neutral NPC with Chiral Bridge',
                                                                     'Collision Check Tool'))
        self.assertFalse([v for v in e['values'] if v['name'] is None])

    def test_baggage_enums(self):
        # game_offsets.md "Carried cargo": EDSBaggage2SlotType, EDSBaggage2CarrierType, EDSBaggage2Category
        slots = {v['value']: v['name'] for v in self.t('EDSBaggage2SlotType')['values']}
        self.assertEqual([slots[i] for i in range(19)], [
            'Default', 'BackPack', 'LeftArm', 'RightArm', 'LeftWaist', 'RightWaist', 'LeftHand', 'RightHand',
            'LeftCarrier', 'RightCarrier', 'MainWeapon', 'SubWeapon', 'SubWeaponPouch', 'Item', 'Shoes', 'SpareShoes',
            'SuitParts', 'Glove', 'Mask'])
        car = {v['value']: v['name'] for v in self.t('EDSBaggage2CarrierType')['values']}
        self.assertEqual({k: car[k] for k in (0, 1, 2, 3, 4, 6, 7, 8, 12, 13, 14, 17, 20)}, {
            0: 'None', 1: 'Player', 2: 'Cart', 3: 'Truck', 4: 'Bike', 6: 'Post', 7: 'Terminal', 8: 'Mule',
            12: 'Ground', 13: 'AutoDeliveryCarrier', 14: 'TerminalShelf', 17: 'PrivateRoomStorage', 20: 'PlayerBackup'})
        cat = {v['value']: v['name'] for v in self.t('EDSBaggage2Category')['values']}
        self.assertEqual((cat[7], cat[5], cat[0]), ('DynamicOffline', 'FriendlyMule', 'Private'))
        # game_offsets.md: EDSConstructionPointType has 0x31 values
        self.assertEqual(len(self.t('EDSConstructionPointType')['values']), 0x31)

    def test_baggage_config_and_list_item(self):
        # game_offsets.md "Where model and size come from"
        self.offs('DSBaggage2Config', {'ModelResources': 0x198, 'DeadBodyBagModelResources': 0x250})
        self.offs('DSGameBaggageListItem', {'TypeOfCase': 0x3b, 'TypeOfContentsDamage': 0x3c, 'TypeOfVolume': 0x3e,
                                            'Weight': 0x50})

    def test_actor_unit_resources(self):
        # game_offsets.md: GameActorUnitResource 0x4af0e20 +0x38 DefaultSpecificData; GameActorSpecificData 0x4af0ee0
        self.assertEqual(self.t('GameActorUnitResource')['rva'], '0x4af0e20')
        self.offs('GameActorUnitResource', {'DefaultSpecificData': 0x38})
        self.assertEqual(self.t('GameActorSpecificData')['rva'], '0x4af0ee0')
        self.offs('GameActorSpecificData', {'EntityResource': 0x38})

    def test_vehicles(self):
        # game_offsets.md vehicle sections
        self.offs('VehicleEntityResource', {'PaintResource': 0x1d8, 'GoldApv': 0x1f8, 'BrokenGoldApv': 0x210})
        self.assertEqual(member(self.t('VehicleEntityResource'), 'PaintResource')[1], 'Ref<DSVehiclePaintResource>')
        self.assertEqual(self.t('DSVehiclePaintResource')['rva'], '0x4ca5a60')
        self.offs('DSVehicleTruckResource', {'IsEnemy': 0x30c, 'HalflifeApv': 0x2b0})
        self.offs('DSVehicleMotorbikeResource', {'FrontWheelRadius': 0x2e0})
        # hknpVehicleInstance (0x4ad1ba0) is a Havok class record, a separate reflection system: not in this dump
        self.offs('MountableComponent', {'Mounter': 0x58})

    def test_ui_and_settings(self):
        # game_offsets.md: DSUIMarkerHUDLogic descriptor 0x4cf0800 ("descriptor correction"; first noted as 0x4cf0810),
        # vtable 0x3e53b50, constructor 0x307f430, `307a180: lea rax,[image+4cf0800]`; DSUIMarkerHUDIconResource 0x4cf0680
        t = self.t('DSUIMarkerHUDLogic')
        self.assertEqual((t['rva'], t['ctor_impl'], t['get_rtti']), ('0x4cf0800', '0x307f430', ['0x307a180']))
        self.assertIn('0x3e53b50', t['vtables'])
        icon = self.t('DSUIMarkerHUDIconResource')
        self.assertEqual((icon['rva'], icon['size']), ('0x4cf0680', 0x638))
        self.assertEqual(self.t('DSUIMenuResource')['size'], 0x588)
        g = self.t('EDSGameStateForScript')
        self.assertEqual((g['rva'], len(g['values'])), ('0x4c66648', 32))
        save = {v['value']: v['name'] for v in self.t('ESaveGameType')['values']}
        self.assertEqual((save[1], save[2], save[4]), ('Manual', 'Quick', 'Automatic'))
        self.offs('DSPlayRecordSettingsResource', {'TakeLikeReason_Other': 0xcc})
        self.offs('DSCatcherParameterBaseResource', {'IsDisableWeatherControl': 0xb7})
        self.offs('DSHouseholdInfoResource', {'LevelCap': 0x58})
        self.offs('DSMissionGoalsResource', {'CurrentEpisodeHashFact': 0x68, 'CurrentEpisodeIndexFact': 0xa0})
        z = self.t('DSZiplineConstructionPoint')
        self.assertEqual((z['rva'], z['size']), ('0x4c45150', 0x590))
        n = self.t('DSNetStrandManagerConfig')
        self.assertEqual((n['rva'], [m['name'] for m in n['members'] if not m.get('heading')]),
                         ('0x4dfa5b0', ['StrandCounts']))
        o = self.t('OTGCObjectResponse')
        self.assertEqual((o['size'], member(o, 'Tags')[0]), (0x118, 0x100))   # the notes use the JSON key `tags`

    def test_exports(self):
        # game_offsets.md: the export table (Spawnpoint/MultiSpawnpoint_ExportedSpawn 0x23da6c0 / 0x23da650),
        # Entity_ExportedFindComponentByType 2361990, EntityResource_ExportedCreateEntity 0x23806a0,
        # DSPlayerSystem_sExportedDoesHaveBaggage (thunk 26e67a0)
        got = {x['name']: x['fn'] for x in atlas().exports}
        self.assertEqual({k: got.get(k) for k in (
            'Spawnpoint_ExportedSpawn', 'MultiSpawnpoint_ExportedSpawn', 'Entity_ExportedFindComponentByType',
            'EntityResource_ExportedCreateEntity', 'DSPlayerSystem_sExportedDoesHaveBaggage')}, {
            'Spawnpoint_ExportedSpawn': '0x23da6c0', 'MultiSpawnpoint_ExportedSpawn': '0x23da650',
            'Entity_ExportedFindComponentByType': '0x2361990', 'EntityResource_ExportedCreateEntity': '0x23806a0',
            'DSPlayerSystem_sExportedDoesHaveBaggage': '0x26e67a0'})

    def test_dump_is_closed(self):
        """Every type a descriptor names was found statically, and the counts did not collapse."""
        s = atlas().stats
        self.assertEqual(s['unresolved_refs'], 0)
        self.assertEqual(s['duplicate_names'], 0)
        self.assertGreater(s['by_kind']['compound'], 9000)
        self.assertGreater(s['by_kind']['enum'], 1000)
        self.assertGreater(s['vtables'], 8000)

    def test_flattening_shifts_secondary_bases(self):
        """Multiple inheritance: a base at a non-zero offset contributes its members shifted by that offset."""
        a = atlas()
        checked = 0
        for t in a.types.values():
            if t['kind'] != 'compound':
                continue
            flat = {(r['name'], r['offset']) for r in a.flat(t)}
            for b in t['bases']:
                bt = a.types[b['type']]
                for r in a.flat(bt)[:3]:
                    self.assertIn((r['name'], r['offset'] + b['offset']), flat, '%s via %s' % (t['name'], b['type']))
                    checked += b['offset'] != 0
        self.assertGreater(checked, 10)

    def test_field_at_recurses(self):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            atlas().cmd_field_at('Spawnpoint', 0x158)
        self.assertIn('Spawnpoint.OriginalUUID.Data8', out.getvalue())


class Queries(unittest.TestCase):
    """re.py on a synthetic dump: flattening offsets, embedded compounds, derived, desc. Game-free."""

    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        types = [
            {'name': 'int', 'kind': 'atom', 'rva': '0x100', 'size': 4, 'align': 4},
            {'name': 'Vec', 'kind': 'compound', 'rva': '0x200', 'size': 8, 'align': 4, 'bases': [],
             'members': [{'name': 'X', 'type': 'int', 'offset': 0, 'flags': 0},
                         {'name': 'Y', 'type': 'int', 'offset': 4, 'flags': 0}],
             'flat': [[0, 'X', 'int', 'Vec', 0], [4, 'Y', 'int', 'Vec', 0]]},
            {'name': 'Base', 'kind': 'compound', 'rva': '0x300', 'size': 0x10, 'align': 8, 'bases': [],
             'members': [{'name': 'Pos', 'type': 'Vec', 'offset': 8, 'flags': 0}],
             'flat': [[8, 'Pos', 'Vec', 'Base', 0]]},
            {'name': 'Kid', 'kind': 'compound', 'rva': '0x400', 'size': 0x20, 'align': 8,
             'bases': [{'type': 'Base', 'offset': 0}],
             'members': [{'category': 'Logic', 'heading': True}, {'name': 'N', 'type': 'int', 'offset': 0x10, 'flags': 0}],
             'flat': [[8, 'Pos', 'Vec', 'Base', 0], [0x10, 'N', 'int', 'Kid', 0]]},
            {'name': 'EColor', 'kind': 'enum', 'rva': '0x500', 'size': 1, 'align': 1,
             'values': [{'value': 0, 'name': 'Red', 'aliases': []}, {'value': 1, 'name': 'Blue', 'aliases': []}]},
        ]
        for t in types:
            if t['kind'] == 'compound':
                t.update(ctor=None, ctor_impl=None, dtor=None, dtor_impl=None, from_string=None, to_string=None,
                         exported_symbols=None, get_rtti=[], vtables=[], vtable_candidates=[], functions=[],
                         message_handlers=[], message_order=[], flags=0, version=0)
        types[3].update(vtables=['0x900'], get_rtti=['0x1234'], ctor='0x2000')
        db = Path(cls.tmp.name) / 'rtti.json'
        db.write_text(json.dumps({'binary': {'image_base': '0x140000000', 'sha256': 'x'}, 'stats': {}, 'types': types}))
        cls.a = re_cli.Atlas(db)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def run_cmd(self, fn, *args):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            fn(*args)
        return out.getvalue()

    def test_field_at_through_base_and_embedded(self):
        text = self.run_cmd(self.a.cmd_field_at, 'Kid', 0xc)
        self.assertIn('Kid.Pos.Y', text)
        self.assertIn('no member covers', self.run_cmd(self.a.cmd_field_at, 'Kid', 0x2))

    def test_desc_bounds_vtables_with_the_code_database(self):
        import sqlite3
        d = tempfile.TemporaryDirectory()
        try:
            (Path(d.name) / 'rtti.json').write_text((Path(self.tmp.name) / 'rtti.json').read_text())
            c = sqlite3.connect(str(Path(d.name) / 'code.sqlite'))
            c.execute('CREATE TABLE vtables(rva INTEGER PRIMARY KEY, nslots INTEGER)')
            c.executemany('INSERT INTO vtables VALUES(?,?)', [(0x900, 3), (0x918, 2)])   # Kid's vtable, then one RTTI does not know
            c.execute('CREATE TABLE names(rva INTEGER PRIMARY KEY, name TEXT, kind TEXT, type TEXT, size INTEGER, isdata INTEGER)')
            c.execute("INSERT INTO names VALUES(0x918,'Kid+0x20 vtable','vtable2','Kid',16,1)")   # a constructor writes it at Kid+0x20
            c.commit(); c.close()
            a = re_cli.Atlas(Path(d.name) / 'rtti.json')
            self.assertIn('vtable of Kid +0x10 (slot 2)', self.run_cmd(a.cmd_desc, '0x910'))
            self.assertIn('secondary vtable 0x918 +0x8 (slot 1): Kid+0x20 vtable', self.run_cmd(a.cmd_desc, '0x920'))
            c = sqlite3.connect(str(Path(d.name) / 'code.sqlite'))
            c.execute('DELETE FROM names'); c.commit(); c.close()
            a._cdb.close(); del a._cdb
            late = self.run_cmd(a.cmd_desc, '0x920')
            self.assertIn('unknown vtable 0x918 +0x8 (slot 1)', late)
            self.assertIn('nearest RTTI vtable: Kid at -0x18', late)       # not "the vtable of Kid" as if it were Kid's
            self.assertIn('not in RTTI', late)
            self.assertNotIn('of Kid +', late)
            self.assertNotIn('(slot 4)', late)
            self.assertIn('not a slot of it', self.run_cmd(a.cmd_desc, '0x940'))
            if getattr(a, '_cdb', None):
                a._cdb.close()
        finally:
            d.cleanup()

    def test_enum_whose_table_is_filled_at_run_time_says_so(self):   # EPhysicsCollisionLayerGame: 122 "None 0" rows before
        t = {'name': 'ELate', 'kind': 'enum', 'rva': '0x600', 'size': 4, 'align': 4, 'runtime_filled': True,
             'values': [{'value': 0, 'name': None, 'aliases': []}] * 3}
        self.a.types['ELate'] = t
        self.a.lower['elate'] = 'ELate'
        try:
            out = self.run_cmd(self.a.cmd_enum, 'ELate')
            self.assertIn('not in the executable file', out)
            self.assertIn('rtti_dump.py', out)
            self.assertNotIn('None', out)
            t['runtime_init'] = '0x1856110'          # recovered from the initializer: the values print
            t['values'] = [{'value': 1, 'name': 'Static', 'aliases': []}]
            self.assertIn('Static', self.run_cmd(self.a.cmd_enum, 'ELate'))
        finally:
            del self.a.types['ELate']

    def test_initializer_replay_recovers_names_and_values(self):
        base = 0x140000000
        img = {0x4ade250: base + 0x3b98b1c, 0x4ade260: base + 0x3bdd638}
        L = lambda a, t: '   %x:\t%s' % (base + a, t)
        lines = [L(0x10, 'mov    rax,QWORD PTR [rip+0x1]        # 0x%x' % (base + 0x4ade250)),
                 L(0x17, 'mov    QWORD PTR [rip+0x2],rax        # 0x%x' % (base + 0x4adea08)),
                 L(0x1e, 'xor    eax,eax'),
                 L(0x20, 'mov    QWORD PTR [rip+0x2],rax        # 0x%x' % (base + 0x4adea10)),
                 L(0x27, 'mov    DWORD PTR [rip+0x2],0x2        # 0x%x' % (base + 0x4adea28)),
                 L(0x31, 'mov    rax,QWORD PTR [rip+0x1]        # 0x%x' % (base + 0x4ade260)),
                 L(0x38, 'mov    QWORD PTR [rip+0x2],rax        # 0x%x' % (base + 0x4adea30)),
                 L(0x3f, 'ret    ')]
        st = rtti_dump.emulate_init(lines, base, lambda r: img[r])
        self.assertEqual(st, {0x4adea08: (8, base + 0x3b98b1c), 0x4adea10: (8, 0), 0x4adea28: (4, 2),
                              0x4adea30: (8, base + 0x3bdd638)})

    def test_type_find_enum_derived_desc(self):
        self.assertIn('+0x10', self.run_cmd(self.a.cmd_type, 'kid'))
        self.assertIn('member Kid.N', self.run_cmd(self.a.cmd_find, 'n'))
        self.assertIn('Blue', self.run_cmd(self.a.cmd_enum, 'EColor', '1'))
        self.assertIn('Kid', self.run_cmd(self.a.cmd_derived, 'Base'))
        self.assertIn('vtable of Kid +0x10 (slot 2)', self.run_cmd(self.a.cmd_desc, '0x910'))
        self.assertIn('GetRTTI of Kid', self.run_cmd(self.a.cmd_desc, '0x140001234'))
        self.assertIn('descriptor of Kid', self.run_cmd(self.a.cmd_desc, '0x400'))


if __name__ == '__main__':
    unittest.main()
