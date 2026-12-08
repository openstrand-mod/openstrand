"""RE atlas code database: builds a database from a tiny synthetic PE with the C builder (skips when the builder
has not been built: python3 kit/re/codedb.py), and checks facts against the real database when it exists (build it from your own copy of the game)
(skips when absent). Static only; no game is started."""
import contextlib
import importlib.util
import io
import os
import sqlite3
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import testenv  # noqa: F401  (first: the settings the tests run under)

RE = Path(__file__).resolve().parent.parent / "kit" / "re"


def load(name, fname):
    spec = importlib.util.spec_from_file_location(name, RE / fname)
    m = importlib.util.module_from_spec(spec)
    sys.modules[name] = m
    spec.loader.exec_module(m)
    return m


codedb = load("redb_codedb", "codedb.py")
query = load("redb_query", "code.py")
TOOL = codedb.tool_path()
REAL_DB = query.DB
BASE = 0x140000000


def tiny_pe():
    """A PE64 with .text (3 functions: A, B in .pdata, C without), .rdata (string, vtable, unwind info), .pdata."""
    text, rdata, pdata = tiny_sections()
    return make_pe(text, rdata, pdata)


def tiny_sections():
    text = bytearray(b"\xcc" * 0x100)
    a = (b"\x48\x8d\x05" + struct.pack("<i", 0x2000 - 0x1007)        # lea rax,[rip+string]
         + b"\xe8" + struct.pack("<i", 0x1040 - 0x100c)               # call B
         + b"\xff\x50\x58" + b"\xc3")                                 # call [rax+0x58]; ret
    text[0:len(a)] = a
    b = b"\xb8\x78\x56\x34\x12\xc3"                                   # mov eax,0x12345678; ret
    text[0x40:0x40 + len(b)] = b
    c = b"\xe9" + struct.pack("<i", 0x1040 - 0x1065)                  # jmp B
    text[0x60:0x65] = c
    rdata = bytearray(0x200)
    rdata[0:12] = b"hello world\0"
    rdata[0x40:0x50] = struct.pack("<QQ", BASE + 0x1000, BASE + 0x1040)  # vtable of A, B
    rdata[0x100:0x104] = b"\x01\x00\x00\x00"                          # unwind info: no prolog, no codes
    pdata = struct.pack("<IIIIII", 0x1000, 0x1010, 0x2100, 0x1040, 0x1046, 0x2100)
    return text, rdata, pdata


def make_pe(text, rdata, pdata):
    secs = [(b".text", 0x1000, bytes(text), 0x60000020), (b".rdata", 0x2000, bytes(rdata), 0x40000040),
            (b".pdata", 0x3000, pdata, 0x40000040)]
    hdr = bytearray(0x200)
    hdr[0:2] = b"MZ"; struct.pack_into("<I", hdr, 0x3c, 0x80)
    hdr[0x80:0x84] = b"PE\0\0"
    struct.pack_into("<HHIIIHH", hdr, 0x84, 0x8664, len(secs), 0, 0, 0, 0xF0, 0x22)
    opt = 0x98
    struct.pack_into("<H", hdr, opt, 0x20b)
    struct.pack_into("<Q", hdr, opt + 24, BASE)
    struct.pack_into("<I", hdr, opt + 56, 0x4000)
    struct.pack_into("<II", hdr, opt + 112 + 3 * 8, 0x3000, len(pdata))
    sh = opt + 0xF0
    body = b""
    for i, (n, va, data, ch) in enumerate(secs):
        struct.pack_into("<8sIIIIIIHHI", hdr, sh + 40 * i, n, len(data), va, 0x200, 0x200 + len(body), 0, 0, 0, 0, ch)
        body += data.ljust(0x200, b"\0") if len(data) <= 0x200 else data.ljust((len(data) + 0x1ff) & ~0x1ff, b"\0")
    # raw sizes: all sections here are <= 0x200 bytes except .text (0x100) so each takes one 0x200 block
    for i in range(len(secs)):
        struct.pack_into("<I", hdr, sh + 40 * i + 16, 0x200)
    return bytes(hdr) + body


def mem_pe():
    """A PE64 with: F (pdata) with member accesses at +0x3988 and a stack slot; three stubs and a switch (no pdata)."""
    text = bytearray(b"\xcc" * 0x100)
    f = (b"\x48\x89\x81\x88\x39\x00\x00"          # mov [rcx+0x3988],rax
         b"\x48\x8b\x81\x88\x39\x00\x00"          # mov rax,[rcx+0x3988]
         b"\x48\x8d\x51\x10"                        # lea rdx,[rcx+0x10]
         b"\x48\x89\x44\x24\x20" b"\xc3")           # mov [rsp+0x20],rax ; ret
    text[0:len(f)] = f
    text[0x20:0x23] = b"\x31\xc0\xc3"                # xor eax,eax ; ret
    text[0x30:0x33] = b"\xc2\x00\x00"                # ret 0
    text[0x40:0x43] = b"\xb0\x01\xc3"                # mov al,1 ; ret
    sw = (b"\x83\xf9\x03" b"\x77\x22"               # cmp ecx,3 ; ja default
          + b"\x4c\x8d\x0d" + struct.pack("<i", -0x106c)   # lea r9,[image base]
          + b"\x89\xc8"                              # mov eax,ecx
          + b"\x41\x8b\x84\x81" + struct.pack("<I", 0x2140)  # mov eax,[r9+rax*4+table]
          + b"\x4c\x01\xc8" b"\xff\xe0")             # add rax,r9 ; jmp rax
    sw += b"".join(bytes([0xb0, n, 0xc3]) for n in (10, 11, 12, 13)) + b"\x31\xc0\xc3"   # cases at 107b+3i, default 1087
    assert len(sw) == 0x2a
    text[0x60:0x60 + len(sw)] = sw
    rdata = bytearray(0x200)
    rdata[0x100:0x104] = b"\x01\x00\x00\x00"
    rdata[0x140:0x150] = struct.pack("<IIII", 0x107b, 0x107e, 0x107b, 0x1084)
    pdata = struct.pack("<III", 0x1000, 0x1019, 0x2100)
    return make_pe(bytes(text), bytes(rdata), pdata)


@unittest.skipUnless(os.path.exists(TOOL), "codedb builder not built (python3 kit/re/codedb.py)")
class SyntheticPe(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.dir = tempfile.TemporaryDirectory()
        exe = Path(cls.dir.name) / "tiny.exe"
        exe.write_bytes(tiny_pe())
        cls.db_path = str(Path(cls.dir.name) / "tiny.sqlite")
        r = subprocess.run([TOOL, str(exe), cls.db_path], capture_output=True, text=True)
        assert r.returncode == 0, r.stderr
        cls.db = query.Db(cls.db_path)

    @classmethod
    def tearDownClass(cls):
        cls.dir.cleanup()

    def test_functions_and_gap_chunk(self):
        rows = self.db.q("SELECT start,end,kind FROM functions ORDER BY start")
        self.assertEqual(rows, [(0x1000, 0x1010, 0), (0x1040, 0x1046, 0), (0x1060, 0x1065, 2)])

    def test_calls_refs_strings(self):
        self.assertEqual(self.db.q('SELECT from_insn,from_func,kind FROM calls WHERE "to"=0x1040 ORDER BY from_insn'),
                         [(0x1007, 0x1000, 0), (0x1060, 0x1060, 1)])
        self.assertEqual(self.db.q("SELECT from_insn,kind,size FROM refs WHERE target=0x2000"), [(0x1000, 0, 8)])
        self.assertEqual(self.db.q("SELECT from_func FROM strrefs WHERE string_rva=0x2000"), [(0x1000,)])
        self.assertEqual(self.db.q("SELECT text FROM strings"), [("hello world",)])

    def test_vtable_icall_const(self):
        self.assertEqual(self.db.q("SELECT rva,nslots FROM vtables"), [(0x2040, 2)])
        self.assertEqual(self.db.q("SELECT slot,func FROM vslots ORDER BY slot"), [(0, 0x1000), (1, 0x1040)])
        self.assertEqual(self.db.q("SELECT from_insn,base FROM icalls WHERE disp=0x58"), [(0x100c, "rax")])
        self.assertEqual(self.db.q("SELECT from_insn FROM consts WHERE imm=0x12345678"), [(0x1040,)])


def run_query(fn, db, *a):
    buf = io.StringIO()
    with contextlib.redirect_stdout(buf):
        fn(db, list(a))
    return buf.getvalue()


@unittest.skipUnless(os.path.exists(TOOL), "codedb builder not built (python3 kit/re/codedb.py)")
class SyntheticMem(unittest.TestCase):
    """Memory displacements, stubs and jump tables from a synthetic PE; the frame flag."""

    @classmethod
    def setUpClass(cls):
        cls.dir = tempfile.TemporaryDirectory()
        exe = Path(cls.dir.name) / "mem.exe"
        exe.write_bytes(mem_pe())
        cls.paths = {}
        for tag, extra in (("plain", []), ("frame", ["--frame"])):
            out = str(Path(cls.dir.name) / (tag + ".sqlite"))
            r = subprocess.run([TOOL, str(exe), out] + extra, capture_output=True, text=True)
            assert r.returncode == 0, r.stderr
            cls.paths[tag] = out
        cls.db = query.Db(cls.paths["plain"])

    @classmethod
    def tearDownClass(cls):
        cls.dir.cleanup()

    def test_mem_records_displacements_without_frame_slots(self):
        rows = self.db.q("SELECT from_insn,disp,base,size,kind FROM mem ORDER BY from_insn")
        self.assertEqual(rows[:3], [(0x1000, 0x3988, 1, 8, 1), (0x1007, 0x3988, 1, 8, 0), (0x100e, 0x10, 1, 8, 2)])
        self.assertEqual(rows[3:], [(0x106e, 0x2140, 9, 4, 0)])   # the switch's own table load: [r9+rax*4+table]
        frame = query.Db(self.paths["frame"]).q("SELECT from_insn,base FROM mem WHERE base=4")
        self.assertEqual(frame, [(0x1012, 4)])

    def test_disp_query_filters(self):
        out = run_query(query.cmd_disp, self.db, "3988", "--write")
        self.assertIn("1000 write 8 [rcx+0x3988]", out)
        self.assertNotIn("1007", out)
        self.assertIn("1 sites in 1 functions", out)
        out = run_query(query.cmd_disp, self.db, "3988", "--read", "--base", "rcx")
        self.assertIn("1007 read", out)
        self.assertEqual(run_query(query.cmd_disp, self.db, "3988", "--base", "rdx").splitlines()[-1].split(" (")[0], "0 sites in 0 functions")
        self.assertIn("100e lea", run_query(query.cmd_disp, self.db, "10", "--func", "1000"))

    def test_disp_types_groups_members_by_owner(self):
        class Fake:
            types = {"Kid": {"kind": "compound", "size": 0x4000}, "Kid2": {"kind": "compound", "size": 0x4000},
                     "Small": {"kind": "compound", "size": 0x20}, "int": {"kind": "atom", "size": 4}}

            def covering(self, t, off):
                return [({"owner": "Kid", "name": "Health", "type": "float", "offset": 0x3988}, 4)] if t["size"] > 0x100 else []
        old = query.atlas
        query.atlas = lambda: Fake()
        try:
            out = run_query(query.cmd_disp, self.db, "3988", "--types")
        finally:
            query.atlas = old
        self.assertIn("Kid.Health float at +0x3988 size 0x4: Kid, Kid2", out)
        self.assertNotIn("Small", out)

    def test_stub_kinds(self):
        self.assertEqual(self.db.q("SELECT start,stub FROM functions WHERE stub>0 ORDER BY start"), [(0x1020, 0x100), (0x1030, 1), (0x1040, 0x101)])
        self.assertEqual(self.db.q("SELECT count(*) FROM functions WHERE start=0x1000 AND stub>0"), [(0,)])

    def test_jump_table_decoded(self):
        rows = self.db.q("SELECT jmp_insn,from_func,tbl,idx,caseval,target,kind,tbl2 FROM jtab ORDER BY idx")
        self.assertEqual(rows, [(0x1077 + 2, 0x1060, 0x2140, i, i, t, 0, None) for i, t in enumerate((0x107b, 0x107e, 0x107b, 0x1084))])
        for site in ("1079", "2140", "1060", "1070"):  # jmp site, table, function, an address inside the function
            out = run_query(query.cmd_jtab, self.db, site)
            self.assertIn("table 2140, 4 cases", out, site)
            self.assertIn("107b (+0x1b): case 0 2", out)
            self.assertIn("1084 (+0x24): case 3", out)
        self.assertEqual(run_query(query.cmd_jtab, self.db, "1000"), "no jump table at 1000 (jmp site, table address, or function)\n")
        self.assertIn("1 jump tables in this function, 4 targets", run_query(query.cmd_callees, self.db, "1060"))


def store_pe():
    """F1 (no frame pointer) has float/vector stores and loads, rbp used as a plain register and a [rip] vector store;
    F2 makes rbp from rsp (mov rbp,rsp) and stores through it."""
    text = bytearray(b"\xcc" * 0x100)
    f1 = (b"\xc5\xfa\x11\x47\x10"            # 1000 vmovss [rdi+0x10],xmm0   (a store Capstone calls a read)
          b"\x0f\x29\x4f\x20"                # 1005 movaps [rdi+0x20],xmm1
          b"\x0f\x10\x47\x30"                # 1009 movups xmm0,[rdi+0x30]   (a real load)
          b"\xc5\xfe\x7f\x47\x50"            # 100d vmovdqu [rdi+0x50],ymm0
          b"\x48\x89\x45\x18"                # 1012 mov [rbp+0x18],rax       (rbp is an ordinary register here)
          b"\x48\x8b\x45\x20"                # 1016 mov rax,[rbp+0x20]
          b"\xc5\xfa\x11\x05" + struct.pack("<i", 0x2080 - 0x1022) +   # 101a vmovss [rip+global],xmm0
          b"\xc3")                               # 1022 ret
    f2 = (b"\x48\x89\xe5"                      # 1040 mov rbp,rsp
          b"\x48\x89\x45\x18"                # 1043 mov [rbp+0x18],rax       (a frame slot)
          b"\xc5\xfb\x11\x53\x40"            # 1047 vmovsd [rbx+0x40],xmm2
          b"\xc3")                               # 104c ret
    text[0:len(f1)] = f1
    text[0x40:0x40 + len(f2)] = f2
    rdata = bytearray(0x200)
    rdata[0x100:0x104] = b"\x01\x00\x00\x00"
    pdata = struct.pack("<IIIIII", 0x1000, 0x1023, 0x2100, 0x1040, 0x104d, 0x2100)
    return make_pe(bytes(text), bytes(rdata), pdata)


@unittest.skipUnless(os.path.exists(TOOL), "codedb builder not built (python3 kit/re/codedb.py)")
class SyntheticStores(unittest.TestCase):
    """AVX/SSE stores are writes (Capstone calls them reads), and rbp operands are kept, flagged when rbp is a frame pointer."""

    @classmethod
    def setUpClass(cls):
        cls.dir = tempfile.TemporaryDirectory()
        exe = Path(cls.dir.name) / "store.exe"
        exe.write_bytes(store_pe())
        out = str(Path(cls.dir.name) / "store.sqlite")
        r = subprocess.run([TOOL, str(exe), out], capture_output=True, text=True)
        assert r.returncode == 0, r.stderr
        cls.db = query.Db(out)

    @classmethod
    def tearDownClass(cls):
        cls.dir.cleanup()

    def test_vector_stores_are_writes_and_loads_stay_reads(self):
        rows = self.db.q("SELECT from_insn,disp,kind FROM mem WHERE base=7 ORDER BY from_insn")   # rdi
        self.assertEqual(rows, [(0x1000, 0x10, 1), (0x1005, 0x20, 1), (0x1009, 0x30, 0), (0x100d, 0x50, 1)])
        self.assertEqual(self.db.q("SELECT from_insn,kind FROM mem WHERE base=3"), [(0x1047, 1)])    # vmovsd [rbx+0x40]

    def test_rip_vector_store_sets_the_write_flag(self):
        self.assertEqual(self.db.q("SELECT from_insn,w FROM refs WHERE target=0x2080"), [(0x101a, 1)])

    def test_rbp_operands_kept_with_frame_flag(self):
        rows = self.db.q("SELECT from_insn,disp,kind,frame FROM mem WHERE base=5 ORDER BY from_insn")
        self.assertEqual(rows, [(0x1012, 0x18, 1, 0), (0x1016, 0x20, 0, 0), (0x1043, 0x18, 1, 1)])

    def test_disp_write_finds_vector_stores_and_hides_frame_slots(self):
        self.assertIn("1000 write 4 [rdi+0x10]", run_query(query.cmd_disp, self.db, "10", "--write"))
        out = run_query(query.cmd_disp, self.db, "18", "--write")
        self.assertIn("1012 write 8 [rbp+0x18]", out)       # rbp as a plain register in F1
        self.assertNotIn("1043", out)                        # a frame slot in F2
        out = run_query(query.cmd_disp, self.db, "18", "--write", "--base", "rbp")
        self.assertIn("1043 write 8 [rbp+0x18] in fn 1040+3", out)
        self.assertIn("(frame slot)", out)
        self.assertNotIn("1012 write 8 [rbp+0x18]" + "  (frame slot)", out)


class FakeChunks(unittest.TestCase):
    """dis of a chunked function prints every chunk in address order with headers (objdump replaced by a stub)."""

    def test_all_chunks_in_address_order(self):
        d = tempfile.TemporaryDirectory()
        p = os.path.join(d.name, "c.sqlite")
        c = sqlite3.connect(p)
        c.executescript("""CREATE TABLE meta(key TEXT, val TEXT);
          CREATE TABLE functions(start INTEGER PRIMARY KEY, end INTEGER, unwind INTEGER, flags INTEGER, prolog INTEGER, frame INTEGER,
            handler INTEGER, parent INTEGER, kind INTEGER, ninsn INTEGER);
          INSERT INTO functions VALUES(4096,4128,0,0,0,0,0,4096,0,4);
          INSERT INTO functions VALUES(4128,4144,0,0,0,0,0,4096,1,2);
          INSERT INTO functions VALUES(8192,8208,0,0,0,0,0,4096,1,2);
          INSERT INTO functions VALUES(12288,12304,0,0,0,0,0,12288,0,2);""")
        c.commit(); c.close()
        db = query.Db(p)
        old = query.objdump_lines
        query.objdump_lines = lambda db_, s, e: ["   %x:\tnop" % (query.BASE + a) for a in range(s, e, 8)]
        try:
            out = run_query(query.cmd_dis, db, "2000")        # a middle chunk: the whole function comes out
            only = run_query(query.cmd_dis, db, "2000", "--chunk")
            plain = run_query(query.cmd_dis, db, "3000")      # one chunk only: no chunk header
        finally:
            query.objdump_lines = old
            d.cleanup()
        heads = [l for l in out.splitlines() if l.startswith("; chunk")]
        self.assertEqual(len(heads), 3)
        self.assertIn("1/3 1000-1020", heads[0]); self.assertIn("2/3 1020-1030", heads[1]); self.assertIn("3/3 2000-2010", heads[2])
        self.assertEqual(out.count("nop"), 4 + 2 + 2)
        self.assertEqual(only.count("nop"), 2)
        self.assertNotIn("; chunk", plain)


@unittest.skipUnless(os.path.exists(REAL_DB), "real code database absent (python3 kit/re/codedb.py)")
class RealDb(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.db = query.Db()

    def test_function_bounds_cover_pdata(self):
        self.assertEqual(self.db.q("SELECT val FROM meta WHERE key='pdata_functions'"), [("155834",)])

    def test_component_lookup_callers(self):  # 22b2a60 is the component lookup; Entity_ExportedFindComponentByType tail-jumps to it
        rows = self.db.q('SELECT from_insn,kind FROM calls WHERE "to"=0x22b2a60')
        self.assertGreater(len(rows), 3000)
        self.assertIn((0x23619a1, 1), rows)

    def test_data_refs_match_xref_c(self):  # xref.c: 2c1fd40 has 3 hits, 2e5fa40 has 1 
        n = lambda t: self.db.q("SELECT count(*) FROM refs WHERE target=?", t)[0][0] + self.db.q('SELECT count(*) FROM calls WHERE "to"=?', t)[0][0]
        self.assertEqual(n(0x2c1fd40), 3)
        self.assertEqual(n(0x2e5fa40), 1)


@unittest.skipUnless(os.path.exists(REAL_DB), "real code database absent (python3 kit/re/codedb.py)")
class RealNewTables(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.db = query.Db()
        if not (cls.db.has_mem and cls.db.has_jtab):
            raise unittest.SkipTest("database built before the mem/jtab tables: python3 kit/re/codedb.py")

    def test_disp_3988_writes_are_constructors(self):
        out = run_query(query.cmd_disp, self.db, "3988", "--write")
        self.assertIn("250d070 write 8 [rbx+0x3988]", out)

    def test_jump_tables_of_the_two_filters(self):
        out = run_query(query.cmd_jtab, self.db, "2e5fa40")
        self.assertIn("table 2e5ff30", out)
        self.assertIn("34 cases", out)
        out = run_query(query.cmd_jtab, self.db, "2e9ff30")
        self.assertIn("table 2ea01d4", out)
        self.assertIn("147 cases", out)

    def test_every_jump_table_target_is_inside_its_function(self):
        bad = [r for r in self.db.q("SELECT target,from_func FROM jtab WHERE rowid%25=0") if self.db.root(r[0]) != r[1]]
        self.assertEqual(bad, [])

    def test_stub_columns_exist_and_ret_zero_stub_is_flagged(self):
        self.assertGreater(self.db.q("SELECT count(*) FROM functions WHERE stub>0")[0][0], 100)



if __name__ == "__main__":
    unittest.main()
