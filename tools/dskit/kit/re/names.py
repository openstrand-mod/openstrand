#!/usr/bin/env python3
"""Put the Decima RTTI names into the code database (tables names, name_alts, types in code.sqlite).

  python3 kit/re/names.py [--rtti rtti.json] [--db code.sqlite]     (about 10 s; rerun after codedb.py or rtti_dump.py)

The data (rtti.json, code.sqlite) is derived from YOUR copy of the game executable and is never shipped. Build it once, in
<dsconfig state>/re ($DSKIT_RE_DIR overrides): `python3 kit/re/rtti_dump.py`, then `python3 kit/re/codedb.py`, then this script.

Function names, by priority (the first claim is the name, the others go to name_alts):
  Owner_ExportedFoo (exports) > Type::method (script methods) > Type::OnMsgX (message handlers) > Type::ctor /
  ctor_impl / dtor / dtor_impl > Type::GetRTTI > Type::get_X / set_X > Type::from_string / to_string /
  exported_symbols > Type::vfunc_<slot> (vtable slots; a function in several vtables is named after the least
  derived type, ties to the lowest vtable address, the other (type, slot) pairs are alts).
A bare stub (`ret`, `xor eax,eax; ret`, `mov al,1; ret`, ... flagged by codedb in functions.stub) claimed by two or more
names is not named after one of them: it is stub_ret / stub_ret0 / stub_ret1 / stub_retm1 / stub_ret_this and every claim
(exports, vtable slots of many types) goes to name_alts. Stubs with a single claim keep it.
Before naming, the vtables recorded by codedb (runs of function pointers) are split at every RTTI vtable start and at every
8-aligned address that code loads with a rip-relative lea (constructors load vtable starts), so slot numbers agree with RTTI;
the split rewrites vtables/vslots in the database and is idempotent.
Data names: RTTI<Type> (type descriptors, enums too), vtbl<Type> (#2.. for a second vtable, vtbl?<Type> for a vtable
candidate the code never loads), `Type+0xOFF vtable` for a vtable a constructor stores at OFF of this (kind vtable2; needs --exe, objdump). A data name covers [rva, rva+size): a vtable runs to the next known vtable.
The kit/re folder must never be on sys.path (re.py would shadow `re`): the guard below drops it when run directly.
"""
import os as _os
import sys as _sys
_HERE = _os.path.dirname(_os.path.abspath(__file__))
_sys.path[:] = [p for p in _sys.path if _os.path.abspath(p or _os.curdir) != _HERE]
import json
import re
import sqlite3
import subprocess
import sys
_sys.path.insert(0, _os.path.abspath(_os.path.join(_HERE, "..", "..")))   # tools/dskit: dsconfig (this folder itself stays off sys.path)
import dsconfig

os = _os
RE_DIR = os.environ.get("DSKIT_RE_DIR") or os.path.join(str(dsconfig.STATE), "re")
PRIO = {"export": 0, "script": 1, "handler": 2, "ctor": 3, "ctor_impl": 4, "dtor": 5, "dtor_impl": 6, "getrtti": 7,
        "getter": 8, "setter": 8, "from_string": 9, "to_string": 9, "exported_symbols": 9, "vfunc": 10,
        "vtable": 20, "vtable2": 20, "vtable?": 21, "rtti": 22, "enum": 22}
SCHEMA = """
DROP TABLE IF EXISTS names; DROP TABLE IF EXISTS name_alts; DROP TABLE IF EXISTS types;
CREATE TABLE names(rva INTEGER PRIMARY KEY, name TEXT, kind TEXT, type TEXT, size INTEGER, isdata INTEGER);
CREATE TABLE name_alts(rva INTEGER, name TEXT, kind TEXT, type TEXT);
CREATE TABLE types(name TEXT PRIMARY KEY, kind TEXT, size INTEGER, rva INTEGER, bases TEXT);
"""
INDEXES = """CREATE INDEX names_name ON names(name); CREATE INDEX names_type ON names(type); CREATE INDEX names_data ON names(isdata, rva);
CREATE INDEX alts_rva ON name_alts(rva); CREATE INDEX alts_type ON name_alts(type);"""


def h(x):
    return int(x, 16) if isinstance(x, str) else x


def stub_name(k):
    return {1: "stub_ret", 0x200: "stub_retm1", 0x300: "stub_ret_this"}.get(k) or "stub_ret%d" % (k - 0x100)


def split_vtables(db, starts):
    """Split the codedb vtable runs at the given RVAs and at every 8-aligned rip-relative lea target inside a run.
    Returns the number of cuts made (0 when already split)."""
    import bisect
    runs = db.execute("SELECT rva, nslots FROM vtables ORDER BY rva").fetchall()
    if not runs:
        return 0
    lea = {r[0] for r in db.execute("SELECT DISTINCT target FROM refs WHERE kind=0 AND target%8=0")} \
        if db.execute("SELECT 1 FROM sqlite_master WHERE name='refs'").fetchone() else set()
    pts = sorted(set(starts) | lea)
    cuts = 0
    for r, n in runs:
        i = bisect.bisect_right(pts, r)
        cur, curn = r, n
        while i < len(pts) and pts[i] < r + 8 * n:
            c = pts[i]
            i += 1
            if (c - cur) % 8 or c <= cur:
                continue
            k = (c - cur) // 8
            db.execute("UPDATE vslots SET vtable=?, slot=slot-? WHERE vtable=? AND slot>=?", (c, k, cur, k))
            db.execute("UPDATE vtables SET nslots=? WHERE rva=?", (k, cur))
            db.execute("INSERT INTO vtables VALUES(?,?)", (c, curn - k))
            cur, curn = c, curn - k
            cuts += 1
    return cuts


BASE = 0x140000000
_R64 = ["rax", "rcx", "rdx", "rbx", "rsp", "rbp", "rsi", "rdi"] + ["r%d" % i for i in range(8, 16)]
ALIAS = {}
for _i, _r in enumerate(_R64[:8]):
    ALIAS[_r] = _r
    ALIAS["e" + _r[1:]] = _r
    ALIAS[("al", "cl", "dl", "bl", "spl", "bpl", "sil", "dil")[_i]] = _r
for _i in range(8, 16):
    for _s in ("", "d", "w", "b"):
        ALIAS["r%d%s" % (_i, _s)] = "r%d" % _i
VOLATILE = {"rax", "rcx", "rdx", "r8", "r9", "r10", "r11"}
NOWRITE = ("cmp", "test", "push", "bt", "nop", "ret", "j", "ucomis", "comis")
INSN = re.compile(r"^\s*([0-9a-f]+):\t(\S+)\s*(.*?)\s*(?:#\s*0x([0-9a-f]+))?(?:\s*;.*)?$")
STORE = re.compile(r"^QWORD PTR \[(r[a-z0-9]+)(?:\+0x([0-9a-f]+))?\]$")


def track_vtable_stores(lines, vtstarts, this_regs):
    """Walk the objdump lines of a constructor (straight line, jumps ignored) and return [(offset, vtable RVA)] for
    every `lea R,[rip+VT]` (VT in vtstarts) that is stored with `mov [this+OFF],R`. `this` starts in this_regs (rcx for a
    constructor, rdx for the RTTI (type, object) wrapper), follows register copies and is lost when its register is
    overwritten or at a call (volatile registers). Offset 0 (the primary vtable, already named from RTTI) is skipped."""
    this, vt, out, seen = set(this_regs), {}, [], set()
    for line in lines:
        m = INSN.match(line)
        if not m:
            continue
        mn, ops, tgt = m.group(2), m.group(3), m.group(4)
        if mn == "call":
            this -= VOLATILE
            vt = {r: v for r, v in vt.items() if r not in VOLATILE}
            continue
        if mn.startswith(NOWRITE) or not ops:
            continue
        a, _, b = ops.partition(",")
        a, b = a.strip(), b.strip()
        if mn == "mov":
            st = STORE.match(a)
            if st:
                src = ALIAS.get(b)
                off = int(st.group(2) or "0", 16)
                if st.group(1) in this and src in vt and off and (off, vt[src]) not in seen:
                    seen.add((off, vt[src]))
                    out.append((off, vt[src]))
                continue
        d = ALIAS.get(a)
        if d is None:
            continue
        was_this, was_vt = (ALIAS.get(b) in this), vt.get(ALIAS.get(b))
        this.discard(d)
        vt.pop(d, None)
        if mn == "lea" and tgt and b.startswith("[rip"):
            t = int(tgt, 16) - BASE
            if t in vtstarts:
                vt[d] = t
        elif mn == "mov" and b in ALIAS and a in _R64 and b in _R64:   # 64-bit register copy
            if was_this:
                this.add(d)
            if was_vt is not None:
                vt[d] = was_vt
    return out


def secondary_vtables(db, exe, ctors, objdump="x86_64-w64-mingw32-objdump"):
    """Vtables a constructor writes at a non-zero offset of `this` (Entity::ctor_impl writes 3d04160 at +0x20).
    Returns {vtable rva: [(offset, type)]} (the caller names each after the
    least derived type that writes it). ctors is [(rva, kind 'ctor'|'ctor_impl', type)]; needs the exe for objdump;
    candidates are the constructors with at least two vtable starts loaded by lea."""
    starts = {r for (r,) in db.execute("SELECT rva FROM vtables")}
    cands = [c for c in ctors if db.execute(
        "SELECT count(*) FROM refs r WHERE r.from_func=? AND r.kind=0 AND r.target IN (SELECT rva FROM vtables)", (c[0],)).fetchone()[0] >= 2]
    found = {}
    for fn, kind, ty in cands:
        lines = []
        for cs, ce in db.execute("SELECT start,end FROM functions WHERE parent=? ORDER BY start", (fn,)).fetchall():
            lines += subprocess.run([objdump, "-d", "-M", "intel", "--no-show-raw-insn", "--start-address=%#x" % (BASE + cs),
                                     "--stop-address=%#x" % (BASE + ce), exe], capture_output=True, text=True).stdout.splitlines()[7:]
        for off, v in track_vtable_stores(lines, starts, {"rcx", "rdx"} if kind == "ctor" else {"rcx"}):
            found.setdefault(v, []).append((off, ty))
    return found


def build(rtti_path, db_path, exe=None):
    with open(rtti_path) as f:
        j = json.load(f)
    db = sqlite3.connect(db_path)
    types = {t["name"]: t for t in j["types"]}

    def depth(n):
        d = 0
        while n in types and types[n].get("bases"):
            n = types[n]["bases"][0]["type"]; d += 1
            if d > 64:
                break
        return d

    claims = {}   # fn rva -> [(prio, order, name, kind, type)]
    order = [0]

    def claim(r, name, kind, ty, extra=0):
        if not r:
            return
        order[0] += 1
        claims.setdefault(h(r), []).append((PRIO[kind], extra, order[0], name, kind, ty))

    for x in j["exports"]:
        claim(x["fn"], x["name"], "export", x.get("owner"))
    data = []   # (rva, name, kind, type, size)
    vt_of = []  # (type, depth, vtable rva, index)
    for t in j["types"]:
        n = t["name"]
        k = t["kind"]
        size = 0xc0 if k == "compound" else 0x20 if k in ("enum", "enum_flags", "atom") else 0x18
        data.append((h(t["rva"]), "RTTI<%s>" % n, "enum" if k.startswith("enum") else "rtti", n, size))
        if k != "compound":
            continue
        for key, nm in (("ctor", "ctor"), ("ctor_impl", "ctor_impl"), ("dtor", "dtor"), ("dtor_impl", "dtor_impl"),
                        ("from_string", "from_string"), ("to_string", "to_string"), ("exported_symbols", "exported_symbols")):
            claim(t.get(key), "%s::%s" % (n, nm), key, n)
        for g in t["get_rtti"]:
            claim(g, "%s::GetRTTI" % n, "getrtti", n)
        for m in t["message_handlers"]:
            claim(m["fn"], "%s::On%s" % (n, m["message"]), "handler", n)
        for fn in t["functions"]:
            claim(fn["fn"], "%s::%s" % (n, fn["name"]), "script", n)
        for m in t["members"]:
            if m.get("heading") or not m.get("name"):
                continue
            claim(m.get("getter"), "%s::get_%s" % (n, m["name"]), "getter", n)
            claim(m.get("setter"), "%s::set_%s" % (n, m["name"]), "setter", n)
        for i, v in enumerate(t["vtables"]):
            data.append((h(v), "vtbl<%s>" % n if i == 0 else "vtbl<%s>#%d" % (n, i + 1), "vtable", n, 0))
            vt_of.append((n, depth(n), h(v)))
        for v in t["vtable_candidates"]:
            data.append((h(v), "vtbl?<%s>" % n, "vtable?", n, 0))
    rtti_starts = {d[0] for d in data if d[2] in ("vtable", "vtable?")}
    ncuts = split_vtables(db, rtti_starts)
    db.execute("INSERT OR REPLACE INTO meta VALUES('vtables_split', ?)", (str(ncuts),))
    sec = {}
    if exe and os.path.exists(exe) and db.execute("SELECT 1 FROM sqlite_master WHERE name='refs'").fetchone():
        ctors = [(fn, c[4], c[5]) for fn, cl in claims.items() for c in cl if c[4] in ("ctor", "ctor_impl")]
        for v, wr in secondary_vtables(db, exe, ctors).items():
            off, ty = min(wr, key=lambda w: (depth(w[1]), w[0]))
            sec[v] = (ty, off)
            data.append((v, "%s+%#x vtable" % (ty, off), "vtable2", ty, 0))
    db.execute("INSERT OR REPLACE INTO meta VALUES('secondary_vtables', ?)", (str(len(sec)),))
    stub = dict(db.execute("SELECT start, stub FROM functions WHERE stub>0").fetchall()) \
        if any(c[1] == "stub" for c in db.execute("PRAGMA table_info(functions)")) else {}
    # vtable extents: up to the next vtable (RTTI or code-db run start), the end of the code-db run, at most 0x1000
    runs = db.execute("SELECT rva, nslots FROM vtables ORDER BY rva").fetchall()
    starts = sorted({d[0] for d in data if d[2] in ("vtable", "vtable?")} | {r for r, _ in runs})
    run_end = {}
    import bisect
    run_rvas = [r for r, _ in runs]
    for r, ns in runs:
        run_end[r] = r + 8 * ns

    def extent(v):
        i = bisect.bisect_right(starts, v)
        end = starts[i] if i < len(starts) else v + 0x1000
        k = bisect.bisect_right(run_rvas, v) - 1
        if k >= 0 and run_rvas[k] + 8 * runs[k][1] > v:
            end = min(end, run_end[run_rvas[k]])
        return max(8, min(end, v + 0x1000) - v)
    data = [(r, nm, k, ty, extent(r) if k.startswith("vtable") else sz) for r, nm, k, ty, sz in data]
    # vtable slot functions
    slot_fn = {at: fn for at, fn in ((v * 1 + 8 * s, f) for v, s, f in db.execute("SELECT vtable,slot,func FROM vslots"))}
    sizes = {r: sz for r, nm, k, ty, sz in data if k.startswith("vtable")}
    for ty, dp, v in vt_of:
        for s in range(sizes[v] // 8):
            fn = slot_fn.get(v + 8 * s)
            if fn:
                claim(fn, "%s::vfunc_%d" % (ty, s), "vfunc", ty, dp)
    names, alts = [], []
    for fn, cl in claims.items():
        cl.sort()
        if fn in stub and len({c[3] for c in cl}) >= 2:
            sn = stub_name(stub[fn])
            names.append((fn, sn, "stub", None, 0, 0))
            seen = {sn}
            for c in cl:
                if c[3] not in seen:
                    seen.add(c[3]); alts.append((fn, c[3], c[4], c[5]))
            continue
        _, _, _, nm, kind, ty = cl[0]
        names.append((fn, nm, kind, ty, 0, 0))
        seen = {nm}
        for c in cl[1:]:
            if c[3] not in seen:
                seen.add(c[3]); alts.append((fn, c[3], c[4], c[5]))
    seen_data = {}
    for r, nm, k, ty, sz in sorted(data, key=lambda d: (PRIO[d[2]], d[0])):
        if r in seen_data:
            alts.append((r, nm, k, ty)); continue
        seen_data[r] = 1
        names.append((r, nm, k, ty, sz, 1))
    # function-claim collisions with data rvas are impossible (code vs data), but keep the primary key honest
    db.executescript(SCHEMA)
    db.executemany("INSERT OR IGNORE INTO names VALUES(?,?,?,?,?,?)", names)
    db.executemany("INSERT INTO name_alts VALUES(?,?,?,?)", alts)
    db.executemany("INSERT INTO types VALUES(?,?,?,?,?)",
                   [(t["name"], t["kind"], t.get("size") or 0, h(t["rva"]),
                     ",".join("%s@%x" % (b["type"], b["offset"]) for b in t.get("bases", ()))) for t in j["types"]])
    db.executescript(INDEXES)
    db.execute("INSERT OR REPLACE INTO meta VALUES('names_from', ?)", (j["binary"]["sha256"],))
    db.commit()
    counts = db.execute("SELECT kind, count(*) FROM names GROUP BY kind ORDER BY 2 DESC").fetchall()
    na = db.execute("SELECT count(*) FROM name_alts").fetchone()[0]
    return counts, na


def main(argv):
    rtti = os.path.join(RE_DIR, "rtti.json")
    dbp = os.environ.get("CODEDB", os.path.join(RE_DIR, "code.sqlite"))
    exe = os.environ.get("DS_EXE", str(dsconfig.slot(0) / "ds.exe"))
    for opt in ("--rtti", "--db", "--exe"):
        if opt in argv:
            i = argv.index(opt)
            if opt == "--rtti":
                rtti = argv[i + 1]
            elif opt == "--exe":
                exe = argv[i + 1]
            else:
                dbp = argv[i + 1]
    for p in (rtti, dbp):
        if not os.path.exists(p):
            sys.exit("missing %s (build rtti_dump.py / codedb.py first)" % p)
    tmp = None
    if exe and exe.startswith("/mnt/") and os.path.exists(exe):   # objdump on the 9p mount takes 0.3 s per call, on a local copy 0.04 s
        import shutil, tempfile
        tmp = tempfile.mkdtemp(prefix="dsexe")
        shutil.copy(exe, os.path.join(tmp, "ds.exe"))
        exe = os.path.join(tmp, "ds.exe")
    try:
        counts, na = build(rtti, dbp, exe)
    finally:
        if tmp:
            import shutil
            shutil.rmtree(tmp, ignore_errors=True)
    tot = sum(c for _, c in counts)
    for k, c in counts:
        print("%-18s %d" % (k, c))
    print("%-18s %d" % ("total names", tot))
    print("%-18s %d" % ("alternative names", na))


if __name__ == "__main__":
    main(sys.argv[1:])
