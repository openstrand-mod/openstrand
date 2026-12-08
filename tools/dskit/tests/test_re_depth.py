"""RE depth review tool (kit/re/depth.py): a synthetic mini mod tree, kit, findings folder, code database
and RTTI dump always run (inventory, grouping, duplicates, typed offsets, ambiguity, score, the no-database fallback, and
two mutants of the tool that the checks must catch); the checks against the real mod checkout and the real atlas skip
when those are absent. Static; no game."""
import contextlib
import importlib.util
import io
import json
import os
import sqlite3
import sys
import tempfile
import time
import unittest
from pathlib import Path
from unittest import mock

RE = Path(__file__).resolve().parent.parent / "kit" / "re"


def load(name, fname):
    spec = importlib.util.spec_from_file_location(name, RE / fname)
    m = importlib.util.module_from_spec(spec)
    sys.modules[name] = m
    spec.loader.exec_module(m)
    return m


depth = load("redepth_depth", "depth.py")
query = load("redepth_query", "code.py")
REAL_DB = query.DB
REAL_MOD = depth._default_mod()

FILES = {
    "mod/cargo.h": """// Cargo records
constexpr uint64_t CargoVtable=0x3dd8cc8,ManagerSlot=0x7bf4968;
constexpr uint64_t Records=0x20;
inline uint32_t count(uint64_t e){return read32(e+0x90);}   // DSBaggage2Entity+0x90
""",
    "mod/gear.h": """constexpr uint64_t BaggageVtable=0x3dd8cc8;   // the same vtable again
constexpr uint64_t PatchSite=0x2a00010;       // a mid-function hook site
""",
    "mod/bts.cpp": """void f(uint64_t base){auto m=read(base+0x7bee060);auto c=read(m+0x48);}  // DSCatcherTitanComponent
void g(uint64_t m){auto z=read(m+0x58);}  // DSCatcherTitanComponent
uint64_t h(){return 0x142a00000;}
""",
    "mod/vehicle.cpp": "constexpr uint64_t BikeFn=0x2b00000;\n",
    "mod/cargo_test.cpp": "constexpr uint64_t OnlyInTest=0x2c00000;\n",
    "mod/mod.cpp": "void w(){m.boardSystem=fake->base+0x2c00010;}\n",
    "mod/keys.h": "constexpr int PadUp=0x1;\n",
    "mod/standin.h": "constexpr uint32_t Resins=0x782598d;\n",
    "mod/game_offsets.md": """# Record
## Cargo records
The vtable `0x3dd8cc8` and the manager `0x7bf4968`; DSBaggage2Entity+0x90 is the count.
## Bike things
`0x2b00000`, and `0x2d00000` that only this file names.
""",
    "kit/tool.py": """CATCHER_MANAGER, ACTOR_MANAGER = 0x7bee060, 0x7bbb8c0
B = 0x140000000
def r(q): return q(B + 0x7bbb8c0)
""",
    "kit/re/ignored.py": "X = 0x2a00000\n",
    "kit/backlog.json": json.dumps({"features": {"cargo-share": {"why": "share cargo"}, "boss-trap": {"why": "a boss fight"}}}),
    "ROADMAP.md": "# Vision\n\n- Players carry cargo together\n- Bosses everywhere\n",
    "state/findings-cargo-a.md": "cargo `0x3dd8cc8`\n",
    "state/findings-cargo-b.md": "more cargo\n",
    "state/subsystem-ui.md": "# UI map\n",
}


def ty(name, rva, flat=(), size=0x100, kind="compound"):
    return dict(name=name, kind=kind, rva="0x%x" % rva, size=size, align=8, bases=[], members=[], functions=[],
                message_handlers=[], vtables=[], vtable_candidates=[], get_rtti=[], flat=[list(f) for f in flat],
                ctor=None, ctor_impl=None, dtor=None, dtor_impl=None, from_string=None, to_string=None,
                exported_symbols=None)


def make_fixture(root):
    for rel, text in FILES.items():
        p = Path(root) / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text)
    db = sqlite3.connect(os.path.join(root, "code.sqlite"))
    db.executescript("""CREATE TABLE functions(start INTEGER PRIMARY KEY, end INTEGER, unwind INTEGER, flags INTEGER,
          prolog INTEGER, frame INTEGER, handler INTEGER, parent INTEGER, kind INTEGER, ninsn INTEGER, stub INTEGER);
        CREATE TABLE names(rva INTEGER PRIMARY KEY, name TEXT, kind TEXT, type TEXT, size INTEGER, isdata INTEGER);
        CREATE TABLE refs(from_insn INTEGER, from_func INTEGER, target INTEGER, kind INTEGER, size INTEGER, w INTEGER);
        CREATE TABLE dptr(at INTEGER, target INTEGER, kind INTEGER);
        CREATE TABLE calls(from_insn INTEGER, from_func INTEGER, "to" INTEGER, to_func INTEGER, kind INTEGER);""")
    for f in (0x2a00000, 0x2b00000, 0x2c00000, 0x2d00000):
        db.execute("INSERT INTO functions VALUES(?,?,0,0,0,0,0,?,0,10,0)", (f, f + 0x100, f))
    db.execute("INSERT INTO names VALUES(0x2a00000,'DSBaggage2Manager::vfunc_1','vfunc','DSBaggage2Manager',0,0)")
    db.execute("INSERT INTO names VALUES(0x3dd8cc8,'vtbl<DSBaggage2Entity>','vtable','DSBaggage2Entity',0x80,1)")
    for t in (0x7bee060, 0x7bbb8c0, 0x7bf4968):
        db.execute("INSERT INTO refs VALUES(0x2a00004,0x2a00000,?,1,8,0)", (t,))
    db.commit(); db.close()
    types = [ty("DSBaggage2Entity", 0x4c00000, [(0x90, "Count", "uint32", "DSBaggage2Entity", 0)]),
             ty("DSBaggage2Manager", 0x4c00100),
             ty("DSCatcherTitanComponent", 0x4c00200, [(0x48, "Entity", "cptr<Entity>", "EntityComponent", 0)]),
             ty("uint32", 0x4c00300, size=4, kind="atom"), ty("cptr<Entity>", 0x4c00320, size=8, kind="pointer")]
    with open(os.path.join(root, "rtti.json"), "w") as f:
        json.dump({"binary": {"sha256": "00"}, "stats": {}, "types": types, "exports": []}, f)


def run(root, cmd, db=True, rtti=True):
    argv = [cmd, "--json", "--mod", root, "--kit", os.path.join(root, "kit"), "--state", os.path.join(root, "state"),
            "--codedb", os.path.join(root, "code.sqlite" if db else "absent.sqlite"),
            "--rtti", os.path.join(root, "rtti.json" if rtti else "absent.json"),
            "--vision", os.path.join(root, "ROADMAP.md")]
    out = io.StringIO()
    with contextlib.redirect_stdout(out):
        depth.main(argv)
    return json.loads(out.getvalue())


def items(inv):
    return [i for s in inv["subsystems"].values() for i in s["items"]]


def rva_item(inv, r):
    hits = [i for i in items(inv) if i["kind"] == "rva" and i["rva"] == r]
    return hits[0] if hits else None


def grouping_ok(inv):
    """The facts a working grouping gives on the fixture (also checked against a mutant that groups everything as other)."""
    def sub(r):
        i = rva_item(inv, r)
        return i and i["subsystem"]
    return (sub(0x3dd8cc8) == "cargo" and sub(0x7bee060) == "bts" and sub(0x2b00000) == "vehicles"
            and sub(0x2a00000) == "cargo" and sub(0x7bbb8c0) == "other")


def dedup_ok(inv):
    """The known duplicate: one vtable hard-coded in two mod files under two names."""
    dups = inv["subsystems"]["cargo"]["duplicates"]
    d = [x for x in dups if x["what"] == "0x3dd8cc8"]
    return bool(d) and "2 files" in d[0]["why"] and "2 names" in d[0]["why"] and d[0]["scope"] == "mod"


class Synthetic(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.dir = tempfile.TemporaryDirectory()
        cls.root = cls.dir.name
        make_fixture(cls.root)
        cls.inv = run(cls.root, "inventory")
        cls.score = run(cls.root, "score")

    @classmethod
    def tearDownClass(cls):
        cls.dir.cleanup()

    def test_addresses_resolved_through_the_code_db(self):
        v = rva_item(self.inv, 0x3dd8cc8)
        self.assertEqual(v["resolved"]["name"], "vtbl<DSBaggage2Entity>")
        self.assertEqual(v["resolved"]["type"], "DSBaggage2Entity")
        self.assertEqual(sorted(v["names"]), ["BaggageVtable", "CargoVtable"])
        f = rva_item(self.inv, 0x2a00000)            # written as the absolute 0x142a00000
        self.assertEqual(f["resolved"]["name"], "DSBaggage2Manager::vfunc_1")
        self.assertEqual(f["uses"][0][3], "abs")
        site = rva_item(self.inv, 0x2a00010)
        self.assertEqual(site["resolved"]["where"], "fn 2a00000+0x10")
        self.assertTrue(site["hook"])
        self.assertEqual(rva_item(self.inv, 0x7bee060)["uses"][0][3], "base")

    def test_tests_fakes_and_kit_re_are_not_scanned(self):
        self.assertIsNone(rva_item(self.inv, 0x2c00000))    # only in cargo_test.cpp
        self.assertIsNone(rva_item(self.inv, 0x2c00010))    # fake->base+ scaffolding
        files = {f for i in items(self.inv) for f in i["files"]}
        self.assertNotIn("kit/re/ignored.py", files)

    def test_python_tuple_assignment_names(self):
        self.assertEqual(rva_item(self.inv, 0x7bee060)["names"], ["CATCHER_MANAGER"])
        self.assertEqual(rva_item(self.inv, 0x7bbb8c0)["names"], ["ACTOR_MANAGER"])

    def test_grouping(self):
        self.assertTrue(grouping_ok(self.inv))
        self.assertEqual(rva_item(self.inv, 0x2d00000).get("doc_only"), True)
        self.assertEqual(rva_item(self.inv, 0x2d00000)["subsystem"], "vehicles")   # from the game_offsets.md section title

    def test_duplicates(self):
        self.assertTrue(dedup_ok(self.inv))
        kit = [d for s in self.inv["subsystems"].values() for d in s["duplicates"] if d["what"] == "0x7bbb8c0"]
        self.assertEqual([], kit)     # used twice but in one kit file under one name: not a duplicate

    def test_offsets_typed_only_when_rtti_agrees(self):
        offs = [i for i in items(self.inv) if i["kind"] == "off"]
        typed = {(i["type"], i["off"]): i for i in offs if i["type"]}
        self.assertEqual(typed[("DSBaggage2Entity", 0x90)]["member"], "DSBaggage2Entity.Count")
        self.assertIn("mod/game_offsets.md#Cargo records", typed[("DSBaggage2Entity", 0x90)]["docs"])
        self.assertEqual(typed[("DSCatcherTitanComponent", 0x48)]["member"], "DSCatcherTitanComponent.Entity")
        self.assertNotIn(("DSCatcherTitanComponent", 0x58), typed)     # the line names the type, RTTI has no member there
        self.assertTrue(any(i["off"] == 0x58 and not i["type"] for i in offs))
        self.assertTrue(any(a[0].startswith("offset not a member") and a[1] == "mod/bts.cpp" for a in self.inv["ambiguous"]))
        self.assertTrue(any(i["off"] == 0x20 and "Records" in i["names"] for i in offs))   # file uses game addresses

    def test_ambiguous_is_reported_not_guessed(self):
        amb = {(a[1], a[3]) for a in self.inv["ambiguous"]}
        self.assertIn(("mod/standin.h", "Resins=0x782598d"), amb)
        self.assertIn(("mod/keys.h", "PadUp=0x1"), amb)
        self.assertIsNone(rva_item(self.inv, 0x782598d))

    def test_subsystem_summary(self):
        c = self.inv["subsystems"]["cargo"]
        self.assertEqual(c["findings"], ["re/findings-cargo-a.md", "re/findings-cargo-b.md"])
        self.assertEqual(c["map_state"], "partial")
        self.assertIn("mod/cargo.h", c["sources"])
        self.assertIn("re/findings-cargo-a.md", c["mentioned_in"])
        self.assertEqual(self.inv["subsystems"]["ui"]["map_state"], "full")

    def test_score_table(self):
        rows = {r["subsystem"]: r for r in self.score["rows"]}
        self.assertEqual(len(rows), 12)
        c = rows["cargo"]
        self.assertEqual(c["findings"], 2)
        self.assertEqual(c["extra_findings"], 1)
        self.assertGreaterEqual(c["rediscovery"], 2)        # the duplicate + the second findings file
        self.assertEqual(c["backlog"], 1)                   # cargo-share
        self.assertEqual(c["vision"], 1)
        self.assertEqual(rows["bts"]["backlog"], 1)
        self.assertEqual(c["seam_potential"], "")
        touch = [r["touch"] for r in self.score["rows"]]
        self.assertEqual(touch, sorted(touch, reverse=True))

    def test_text_output_runs(self):
        for cmd in (["inventory"], ["inventory", "--summary", "-v"], ["inventory", "--subsystem", "cargo"], ["score"]):
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                depth.main(cmd + ["--mod", self.root, "--kit", os.path.join(self.root, "kit"),
                                  "--state", os.path.join(self.root, "state"),
                                  "--codedb", os.path.join(self.root, "code.sqlite"),
                                  "--rtti", os.path.join(self.root, "rtti.json")])
            self.assertIn("cargo", out.getvalue())

    def test_without_db_or_rtti_items_are_listed_unresolved(self):
        inv = run(self.root, "inventory", db=False, rtti=False)
        self.assertTrue(any("no code db" in n for n in inv["meta"]["notes"]))
        self.assertTrue(any("no RTTI dump" in n for n in inv["meta"]["notes"]))
        v = rva_item(inv, 0x3dd8cc8)
        self.assertEqual(v["resolved"]["strength"], "unknown")
        self.assertIsNone(v["resolved"]["name"])
        self.assertTrue(dedup_ok(inv))
        self.assertFalse(any(i["kind"] == "off" and i["type"] for i in items(inv)))

    # mutants: a broken tool must fail the checks above
    def test_mutant_grouping_everything_other_is_caught(self):
        with mock.patch.object(depth.Subsystems, "assign", lambda self, *a, **k: self.fallback):
            self.assertFalse(grouping_ok(run(self.root, "inventory")))

    def test_mutant_without_dedup_is_caught(self):
        with mock.patch.object(depth, "duplicates", lambda items, sc: []):
            self.assertFalse(dedup_ok(run(self.root, "inventory")))


@unittest.skipUnless(os.path.exists(REAL_DB) and os.path.isdir(os.path.join(REAL_MOD, "mod")),
                     "real code database or mod checkout absent")
class RealData(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        t = time.time()
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            depth.main(["score", "--json"])
        cls.seconds = time.time() - t
        cls.score = json.loads(out.getvalue())
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            depth.main(["inventory", "--json"])
        cls.inv = json.loads(out.getvalue())

    def test_fast(self):
        self.assertLess(self.seconds, 60)

    def test_known_resolutions(self):   # checked against code.py func / re.py desc on 2026-12-07
        self.assertEqual(rva_item(self.inv, 0x3e03420)["resolved"]["name"], "vtbl<DSShellLauncherGameActorUnit>")
        self.assertEqual(rva_item(self.inv, 0x2642a00)["resolved"]["name"], "Application_sExportedContinueLastSave")
        self.assertEqual(rva_item(self.inv, 0x3e25db8)["subsystem"], "vehicles")

    def test_actor_manager_rediscovered(self):   # the actor manager global, hard-coded in many files
        # (in mod/ until the 2026-12-07 review gave it one home there; the kit's readers still repeat it)
        d = [x for s in self.inv["subsystems"].values() for x in s["duplicates"] if x["what"] == "0x7bbb8c0"]
        self.assertTrue(d and d[0]["scope"] in ("mod", "kit"), d)

    def test_every_subsystem_scored(self):
        self.assertEqual(len(self.score["rows"]), len(self.inv["subsystems"]))
        self.assertGreater(sum(r["touch"] for r in self.score["rows"]), 100)


if __name__ == "__main__":
    unittest.main()
