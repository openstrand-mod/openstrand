"""RE atlas names (kit/re/names.py + the name features of kit/re/code.py): a synthetic build always runs; the checks
against the real code database skip when it has no names table (python3 kit/re/names.py). Static; no game."""
import contextlib
import importlib.util
import io
import os
import sqlite3
import sys
import tempfile
import unittest
import json
import struct
import subprocess
from pathlib import Path

import testenv  # noqa: F401  (first: the settings the tests run under)

RE = Path(__file__).resolve().parent.parent / "kit" / "re"


def load(name, fname):
    spec = importlib.util.spec_from_file_location(name, RE / fname)
    m = importlib.util.module_from_spec(spec)
    sys.modules[name] = m
    spec.loader.exec_module(m)
    return m


names = load("renm_names", "names.py")
query = load("renm_query", "code.py")


def ty(name, **kw):
    t = dict(name=name, kind="compound", rva="0x%x" % kw.pop("rva"), size=16, align=8, bases=[], members=[], functions=[],
             message_handlers=[], vtables=[], vtable_candidates=[], get_rtti=[], flat=[], ctor=None, ctor_impl=None,
             dtor=None, dtor_impl=None, from_string=None, to_string=None, exported_symbols=None)
    t.update(kw)
    return t


class Synthetic(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.dir = tempfile.TemporaryDirectory()
        cls.dbp = os.path.join(cls.dir.name, "code.sqlite")
        db = sqlite3.connect(cls.dbp)
        db.executescript("""CREATE TABLE meta(key TEXT PRIMARY KEY, val TEXT);
            CREATE TABLE functions(start INTEGER PRIMARY KEY, end INTEGER, unwind INTEGER, flags INTEGER, prolog INTEGER,
              frame INTEGER, handler INTEGER, parent INTEGER, kind INTEGER, ninsn INTEGER, stub INTEGER);
            CREATE TABLE vtables(rva INTEGER PRIMARY KEY, nslots INTEGER);
            CREATE TABLE vslots(vtable INTEGER, slot INTEGER, func INTEGER);
            CREATE TABLE refs(from_insn INTEGER, from_func INTEGER, target INTEGER, kind INTEGER, size INTEGER, w INTEGER);""")
        for f in (0x1000, 0x1040, 0x1080, 0x10c0, 0x1100):
            db.execute("INSERT INTO functions VALUES(?,?,0,0,0,0,0,?,0,3,?)", (f, f + 0x20, f, {0x10c0: 1, 0x1100: 1}.get(f, 0)))
        db.execute("INSERT INTO vtables VALUES(0x3000, 4)")     # no RTTI type: split where a constructor loads it (lea 0x3010)
        db.executemany("INSERT INTO vslots VALUES(0x3000,?,?)", [(0, 0x1000), (1, 0x10c0), (2, 0x1040), (3, 0x10c0)])
        db.execute("INSERT INTO refs VALUES(0x1000, 0x1000, 0x3010, 0, 8, 0)")
        db.execute("INSERT INTO vtables VALUES(0x2000, 4)")     # Base vtable: GetRTTI, 0x1040; Derived: 0x1000, 0x1040
        db.executemany("INSERT INTO vslots VALUES(0x2000,?,?)", [(0, 0x1000), (1, 0x1040), (2, 0x1000), (3, 0x1040)])
        db.commit(); db.close()
        types = [ty("Base", rva=0x5000, vtables=["0x2000"], get_rtti=["0x1000"], message_handlers=[{"message": "MsgHi", "fn": "0x1080"}]),
                 ty("Derived", rva=0x5100, bases=[{"type": "Base", "offset": 0}], vtables=["0x2010"],
                    functions=[{"name": "Run", "args": None, "ret": 0, "fn": "0x1080"}, {"name": "Nop", "args": None, "ret": 0, "fn": "0x10c0"},
                               {"name": "Solo", "args": None, "ret": 0, "fn": "0x1100"}]),
                 ty("EKind", kind="enum", rva=0x5200, values=[])]
        cls.rtti = os.path.join(cls.dir.name, "rtti.json")
        with open(cls.rtti, "w") as f:
            json.dump({"binary": {"sha256": "00"}, "types": types,
                       "exports": [{"name": "Base_ExportedGo", "fn": "0x1040", "owner": "Base"},
                                   {"name": "Base_ExportedNop", "fn": "0x10c0", "owner": "Base"}]}, f)
        cls.counts, cls.alts = names.build(cls.rtti, cls.dbp)
        cls.db = query.Db(cls.dbp)

    @classmethod
    def tearDownClass(cls):
        cls.dir.cleanup()

    def test_function_priority_and_alternatives(self):
        q = self.db.q
        self.assertEqual(q("SELECT name FROM names WHERE rva=0x1040"), [("Base_ExportedGo",)])        # export beats vfunc
        self.assertEqual(q("SELECT name FROM names WHERE rva=0x1000"), [("Base::GetRTTI",)])
        self.assertEqual(q("SELECT name FROM names WHERE rva=0x1080"), [("Derived::Run",)])          # script beats handler
        self.assertIn(("Base::OnMsgHi",), q("SELECT name FROM name_alts WHERE rva=0x1080"))
        self.assertIn(("Base::vfunc_1",), q("SELECT name FROM name_alts WHERE rva=0x1040"))

    def test_shared_stub_is_not_named_after_one_claimant(self):
        q = self.db.q
        self.assertEqual(q("SELECT name,kind FROM names WHERE rva=0x10c0"), [("stub_ret", "stub")])
        self.assertEqual({n for n, in q("SELECT name FROM name_alts WHERE rva=0x10c0")}, {"Base_ExportedNop", "Derived::Nop"})
        self.assertEqual(q("SELECT name FROM names WHERE rva=0x1100"), [("Derived::Solo",)])   # one claim: keeps its name

    def test_vtables_split_at_rtti_starts_and_lea_loads(self):
        q = self.db.q
        self.assertEqual(q("SELECT rva,nslots FROM vtables ORDER BY rva"), [(0x2000, 2), (0x2010, 2), (0x3000, 2), (0x3010, 2)])
        self.assertEqual(q("SELECT slot,func FROM vslots WHERE vtable=0x2010 ORDER BY slot"), [(0, 0x1000), (1, 0x1040)])
        self.assertEqual(q("SELECT slot,func FROM vslots WHERE vtable=0x3010 ORDER BY slot"), [(0, 0x1040), (1, 0x10c0)])
        self.assertEqual(q("SELECT name FROM names WHERE rva=0x1000"), [("Base::GetRTTI",)])
        # rerunning leaves the split alone
        names.build(self.rtti, self.dbp)
        self.assertEqual(query.Db(self.dbp).q("SELECT count(*) FROM vtables"), [(4,)])

    def test_data_names_and_ranges(self):
        self.assertEqual(self.db.name(0x5000), "RTTI<Base>")
        self.assertEqual(self.db.name(0x5008), "RTTI<Base>+0x8")
        self.assertEqual(self.db.name(0x2000), "vtbl<Base>")
        self.assertEqual(self.db.name(0x2018), "vtbl<Derived>+0x8")
        self.assertEqual(self.db.name(0x5200), "RTTI<EKind>")

def tiny_exe(text):
    """A minimal PE (one .text section at RVA 0x1000, raw 0x200) holding `text` at its start."""
    d = bytearray(0x400)
    d[0x3c:0x40] = struct.pack("<I", 0x40)
    d[0x40:0x44] = b"PE\0\0"
    struct.pack_into("<H", d, 0x46, 1)
    struct.pack_into("<H", d, 0x40 + 20, 0xf0)
    struct.pack_into("<Q", d, 0x40 + 48, 0x140000000)
    d[0x148:0x150] = b".text\0\0\0"
    struct.pack_into("<IIII", d, 0x150, 0x200, 0x1000, 0x200, 0x200)
    d[0x200:0x200 + len(text)] = text
    return bytes(d)


def insn(rva, text):
    return "   %x:\t%s" % (0x140000000 + rva, text)


class Gaps(Synthetic):
    """Gap fixes on the synthetic database: thunks, dis snapping, vcall, secondary vtables,
    quiet exit on a closed pipe."""

    @classmethod
    def setUpClass(cls):
        super().setUpClass()
        c = sqlite3.connect(cls.dbp)
        c.execute('CREATE TABLE calls(from_insn INTEGER, from_func INTEGER, "to" INTEGER, to_func INTEGER, kind INTEGER)')
        c.commit(); c.close()
        cls.db = query.Db(cls.dbp)

    def out(self, fn, *a):
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            fn(self.db, list(a))
        return buf.getvalue()

    @staticmethod
    def reset_thunk():
        if len(query._thunk) == 2 and query._thunk[1] is not None:
            query._thunk[1].close()
        del query._thunk[:]

    def with_exe(self):
        text = bytearray(0x200)
        text[0:5] = b"\xe9" + struct.pack("<i", 0x1040 - 0x1005)                 # 1000: jmp 1040
        text[0x10:0x16] = b"\xff\x25" + struct.pack("<i", 0x1100 - 0x1016)        # 1010: jmp [1100]
        text[0x100:0x108] = struct.pack("<Q", 0x140000000 + 0x1080)                # the slot holds 1080
        p = os.path.join(self.dir.name, "thunks.exe")
        with open(p, "wb") as f:
            f.write(tiny_exe(bytes(text)))
        old = query.EXE
        query.EXE = p
        self.reset_thunk()
        return old

    def test_thunk_targets_are_printed(self):   # gap 2
        old = self.with_exe()
        try:
            self.assertEqual(query.thunk_note(self.db, 0x1000), "  [thunk: jmp -> 1040  Base_ExportedGo]")
            self.assertIn("jmp [1100] -> 1080  Derived::Run", query.thunk_note(self.db, 0x1010))
            self.assertEqual(query.thunk_note(self.db, 0x1040), "")                  # not a jump
            self.assertIn("[thunk: jmp -> 1040", self.out(query.cmd_name, "Base::GetRTTI"))   # 1000 is a thunk here
            self.assertIn("thunk: jmp -> 1040", self.out(query.cmd_func, "1000"))
            self.assertIn("[thunk: jmp -> 1040", self.out(query.cmd_who, "Base"))
        finally:
            query.EXE = old
            self.reset_thunk()

    def test_dis_start_mid_instruction_snaps(self):   # gap 4
        old = query.objdump_raw
        calls = []

        def fake(s, e):
            calls.append((s, e))
            return [insn(a, "mov    rax,rbx") for a in range(s, e, 3)]    # boundaries at 0x1000 + 3k
        query.objdump_raw = fake
        try:
            out = self.out(query.cmd_dis, "1007", "1018")
            same = self.out(query.cmd_dis, "1009", "1018")
        finally:
            query.objdump_raw = old
        self.assertEqual(calls[0][0], 0x1000)           # decoded from the start of the function chunk
        self.assertIn("snapped to the next boundary 100", out)
        self.assertNotIn("140001006:", out)
        self.assertNotIn("140001007:", out)
        self.assertIn("140001009:", out)
        self.assertNotIn("snapped", same)
        self.assertIn("140001009:", same)

    def test_vcall_tracker_follows_the_vtable_chain(self):   # gap 5
        g, slot = 0x7000, 0x40
        lines = [
            insn(0x1000, "mov    rax,QWORD PTR [rip+0x1234]        # 0x%x" % (0x140000000 + g)),
            insn(0x1007, "mov    rbx,rax"),
            insn(0x100a, "mov    rcx,QWORD PTR [rbx]"),         # vtable of the global's object, via the copy
            insn(0x100d, "call   QWORD PTR [rcx+0x40]"),        # hit
            insn(0x1010, "mov    rdx,QWORD PTR [rip+0x1234]        # 0x%x" % (0x140000000 + g + 8)),   # another global
            insn(0x1017, "mov    rcx,QWORD PTR [rdx]"),
            insn(0x101a, "call   QWORD PTR [rcx+0x40]"),        # not ours
            insn(0x101d, "mov    rcx,QWORD PTR [rbx]"),         # rbx survives the calls (non-volatile)
            insn(0x1020, "call   QWORD PTR [rcx+0x48]"),        # another slot
            insn(0x1023, "mov    rax,QWORD PTR [rbx+0x8]"),     # not the vtable
            insn(0x1027, "call   QWORD PTR [rax+0x40]"),
        ]
        self.assertEqual(query.track_vcalls(lines, g, slot), [(0x100d, 0x100a, 0x1000)])
        lines2 = [insn(0x2000, "mov    rax,QWORD PTR [rip+0x1]        # 0x%x" % (0x140000000 + g)),
                  insn(0x2007, "call   0x140009000"),
                  insn(0x200c, "mov    rcx,QWORD PTR [rax]"),    # rax is volatile: dead after the call
                  insn(0x200f, "call   QWORD PTR [rcx+0x40]")]
        self.assertEqual(query.track_vcalls(lines2, g, slot), [])
        direct = [insn(0x3000, "mov    rax,QWORD PTR [rip+0x1]        # 0x%x" % (0x140000000 + g)),
                  insn(0x3007, "call   QWORD PTR [rax+0x40]")]
        self.assertEqual(query.track_vcalls(direct, g, slot), [])
        self.assertEqual(query.track_vcalls(direct, g, slot, direct=True), [(0x3007, 0x3000, 0x3000)])

    def test_vcall_command_joins_tables_and_confirms_with_the_disassembly(self):   # gap 5
        c = sqlite3.connect(self.dbp)
        c.execute("CREATE TABLE IF NOT EXISTS icalls(from_insn INTEGER, from_func INTEGER, disp INTEGER, base TEXT, idx TEXT, kind INTEGER)")
        c.execute("DELETE FROM refs WHERE target=0x7000"); c.execute("DELETE FROM icalls")
        c.execute("INSERT INTO refs VALUES(0x1004, 0x1000, 0x7000, 1, 8, 0)")      # mov in fn 1000
        c.execute("INSERT INTO refs VALUES(0x1044, 0x1040, 0x7000, 1, 8, 0)")      # mov in fn 1040
        c.execute("INSERT INTO icalls VALUES(0x100e, 0x1000, 0x40, 'rcx', NULL, 0)")
        c.execute("INSERT INTO icalls VALUES(0x1050, 0x1040, 0x40, 'rcx', NULL, 0)")
        c.commit(); c.close()
        db = query.Db(self.dbp)
        old = query.objdump_raw
        body = {0x1004: [insn(0x1004, "mov    rax,QWORD PTR [rip+0x1]        # 0x%x" % (0x140000000 + 0x7000)),
                         insn(0x100b, "mov    rcx,QWORD PTR [rax]"), insn(0x100e, "call   QWORD PTR [rcx+0x40]")],
                0x1044: [insn(0x1044, "mov    rax,QWORD PTR [rip+0x1]        # 0x%x" % (0x140000000 + 0x7000)),
                         insn(0x104b, "mov    rcx,QWORD PTR [rdx]"), insn(0x1050, "call   QWORD PTR [rcx+0x40]")]}
        query.objdump_raw = lambda s, e: body[s]
        try:
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                query.cmd_vcall(db, ["7000", "40"])
            loose = io.StringIO()
            with contextlib.redirect_stdout(loose):
                query.cmd_vcall(db, ["7000", "40", "--loose"])
        finally:
            query.objdump_raw = old
        self.assertIn("100e call [vtable+0x40] in fn 1000+e", buf.getvalue())
        self.assertNotIn("1050", buf.getvalue())            # loads the global, calls the slot, but through another register chain
        self.assertIn("1 confirmed sites in 1 functions; 2 functions load the global", buf.getvalue())
        self.assertIn("1050 loose", loose.getvalue())

    def test_constructor_vtable_stores_are_found(self):   # gap 6
        starts = {0x3d04050, 0x3d04160, 0x3d04170}
        lines = [
            insn(0x10, "lea    rax,[rip+0x1]        # 0x%x" % (0x140000000 + 0x3d04050)),
            insn(0x17, "mov    rbx,rcx"),
            insn(0x1a, "mov    QWORD PTR [rcx],rax"),            # primary: skipped
            insn(0x1d, "lea    rax,[rip+0x1]        # 0x%x" % (0x140000000 + 0x3d04160)),
            insn(0x24, "mov    QWORD PTR [rcx+0x20],rax"),
            insn(0x28, "lea    rax,[rip+0x1]        # 0x%x" % (0x140000000 + 0x3d04170)),
            insn(0x2f, "mov    QWORD PTR [rbx+0x30],rax"),       # through the copy
            insn(0x33, "lea    rdx,[rip+0x1]        # 0x%x" % (0x140000000 + 0x3d04170)),
            insn(0x3a, "mov    QWORD PTR [rax+0x40],rdx"),       # not this
            insn(0x3e, "lea    rax,[rip+0x1]        # 0x%x" % (0x140000000 + 0x3d04160)),
            insn(0x45, "call   0x140009000"),
            insn(0x4a, "mov    QWORD PTR [rcx+0x50],rax"),       # rcx and rax died at the call
            insn(0x4e, "lea    rax,[rip+0x1]        # 0x%x" % (0x140000000 + 0x9999)),
            insn(0x55, "mov    QWORD PTR [rbx+0x58],rax"),       # not a vtable start
        ]
        self.assertEqual(names.track_vtable_stores(lines, starts, {"rcx"}), [(0x20, 0x3d04160), (0x30, 0x3d04170)])
        self.assertEqual(names.track_vtable_stores(lines, starts, {"rdx"}), [])       # rdx is not this here: nothing is stored through it

    def test_secondary_vtables_are_named_in_the_database(self):   # gap 6
        d = tempfile.TemporaryDirectory()
        try:
            dbp = os.path.join(d.name, "code.sqlite")
            shutil_copy = __import__("shutil").copy
            shutil_copy(self.dbp, dbp)
            old = names.secondary_vtables
            names.secondary_vtables = lambda db, exe, ctors: {0x3010: [(0x20, "Derived"), (0x28, "Base")]}
            fake = os.path.join(d.name, "ds.exe"); open(fake, "wb").close()
            try:
                names.build(self.rtti, dbp, fake)
            finally:
                names.secondary_vtables = old
            db = query.Db(dbp)
            self.assertEqual(db.name(0x3010), "Base+0x28 vtable")          # the least derived type that writes it
            self.assertEqual(db.name(0x3018), "Base+0x28 vtable+0x8")
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                query.cmd_who(db, ["Base"])
            self.assertIn("vtable2", out.getvalue())
            self.assertEqual(db.q("SELECT val FROM meta WHERE key='secondary_vtables'"), [("1",)])
        finally:
            d.cleanup()
        names.build(self.rtti, self.dbp)           # the shared database goes back to its plain state

    def test_closed_pipe_exits_quietly(self):   # gap 8
        env = dict(os.environ, CODEDB=self.dbp)
        p = subprocess.Popen([sys.executable, str(RE / "code.py"), "info"], stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=env)
        p.stdout.close()          # the reader (`head`) is gone before the first write
        err = p.stderr.read().decode()
        p.stderr.close()
        self.assertEqual(p.wait(), 0)
        self.assertEqual(err, "")


REAL = query.DB


@unittest.skipUnless(os.path.exists(REAL), "real code database absent")
class Real(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.db = query.Db()
        if not cls.db.has_names:
            raise unittest.SkipTest("no names table: python3 kit/re/names.py")

    def run_cmd(self, fn, *a):
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            fn(self.db, list(a))
        return buf.getvalue()

    def test_export_named(self):
        self.assertEqual(self.db.name(0x23da6c0), "Spawnpoint_ExportedSpawn")

    def test_vtable_named(self):
        self.assertEqual(self.db.name(0x3dd9750), "vtbl<DSBaggage2CarrierComponent>")
        self.assertEqual(self.db.name(0x3dd9758), "vtbl<DSBaggage2CarrierComponent>+0x8")

    def test_who_spawnpoint_lists_constructor(self):
        out = self.run_cmd(query.cmd_who, "Spawnpoint")
        self.assertIn("Spawnpoint::ctor", out)
        self.assertIn("Spawnpoint_ExportedSpawn", out)
        self.assertIn("vtbl<Spawnpoint>", out)

    def test_vtable_slots_agree_with_rtti(self):   # AIManagerGame's vtable 3f24178 used to be the tail of a longer run (slot 96)
        out = self.run_cmd(query.cmd_vtable, "3f24178")
        self.assertIn("slot   0 +0x000 -> 36753e0 size 0x8  AIManagerGame::GetRTTI", out)

    def test_shared_stubs_have_stub_names(self):
        rows = self.db.q("SELECT rva,name FROM names WHERE kind='stub'")
        self.assertGreater(len(rows), 5)
        self.assertIn("stub_ret0", {n for _, n in rows})
        rva = [r for r, n in rows if n == "stub_ret0"][0]
        self.assertGreater(len(self.db.q("SELECT 1 FROM name_alts WHERE rva=?", rva)), 1)

    def test_non_rtti_vtable_is_unknown_in_desc(self):
        d = query.os.path.dirname(query.DB)
        if not os.path.exists(os.path.join(d, "rtti.json")):
            self.skipTest("rtti.json absent")
        at = query.atlas()
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            at.cmd_desc("3b9b558")
        self.assertIn("unknown vtable 0x3b9b550", buf.getvalue())

    @unittest.skipUnless(os.path.exists(query.EXE), "ds.exe copy absent")
    def test_gaps_on_the_real_build(self):
        self.assertIn("jmp -> 2352730", self.run_cmd(query.cmd_name, "Entity::OnMsgDamage"))      # handler thunk
        self.assertIn("thunk: jmp -> 2352730", self.run_cmd(query.cmd_func, "2363900"))
        self.assertEqual(self.db.name(0x3d04160), "Entity+0x20 vtable")
        self.assertEqual(self.db.name(0x3d04170), "Entity+0x30 vtable")
        self.assertEqual(self.db.name(0x3d041a0), "Entity+0x38 vtable")
        self.assertIn("Entity+0x20 vtable", self.run_cmd(query.cmd_vtable, "3d04160"))
        out = self.run_cmd(query.cmd_dis, "2345a1b", "2345a30")      # mid-instruction start: snapped to 2345a22
        self.assertIn("snapped to the next boundary 2345a22", out)
        self.assertIn("142345a22:\tlea", out)
        out = self.run_cmd(query.cmd_vcall, "7bc4e70", "40")
        self.assertIn("2a79361 call [vtable+0x40] in fn 2a77a40", out)
        self.assertRegex(out, r"\n[0-9]+ confirmed sites in [0-9]+ functions")

    def test_name_query_and_vfunc(self):
        out = self.run_cmd(query.cmd_name, "Spawnpoint_ExportedSp")
        self.assertIn("23da6c0", out)
        self.assertEqual(self.db.name(0x23cc8c0), "Spawnpoint::GetRTTI")

    @unittest.skipUnless(os.path.exists(query.EXE), "ds.exe copy absent")
    def test_dis_annotates_and_guesses_members(self):
        out = self.run_cmd(query.cmd_dis, "23cef90")   # Spawnpoint::ctor_impl
        self.assertIn("vtbl<Spawnpoint>", out)
        self.assertIn("[guess]", out)


if __name__ == "__main__":
    unittest.main()
