#!/usr/bin/env python3
"""Query the static code database (built by codedb.py). All addresses are hex RVAs (0x optional;
an absolute address 0x14xxxxxxx is accepted too).

  code.py func RVA            function containing RVA (bounds, chunks, unwind data)
  code.py callers RVA         direct call/tail-jmp sites targeting RVA, plus data pointers (vtable slots)
  code.py callees RVA         direct calls/tail jumps made by the function containing RVA
  code.py refs RVA [N]        rip-relative operands and data pointers hitting RVA (or [RVA, RVA+N))
  code.py str SUBSTR          strings containing SUBSTR (ASCII/UTF-16) and the functions referencing them
  code.py vslot DISP [--all]  indirect call/jmp sites call [reg+DISP] (rsp/rbp bases hidden unless --all)
  code.py vtable RVA          vtable containing RVA: slots and their functions; who references it
  code.py dis RVA [END]       disassembly (objdump) of the containing function with ALL its chunks in address order
                              (--chunk: only the chunk holding RVA), or of [RVA, END); jump tables are marked
  code.py disp OFF [--write|--read|--lea] [--base REG] [--func RVA] [--types] [--all]
                              every [reg+...+OFF] memory operand with that displacement (who reads/writes a member at OFF);
                              --types lists the RTTI classes that have a member there; --all adds rsp and frame-pointer rbp slots (--base rbp shows rbp rows, frame ones marked)
  code.py vcall GLOBAL SLOT [--direct] [--loose]
                              call sites that load the global (mov reg,[rip+GLOBAL]), read its vtable and call [vtable+SLOT]
  code.py jtab RVA            switch jump tables: RVA is a jmp site, a table address or a function; case -> target
  code.py path FROM TO        shortest call path between the functions containing FROM and TO (depth <= 6)
  code.py imm VALUE           instructions using a large immediate (hash / magic number)
  code.py name SUBSTR         functions/data with an RTTI-derived name containing SUBSTR (needs names.py)
  code.py who TYPE            everything known about a type: ctor, vtable, GetRTTI, exports, handlers and the code using it
  code.py info                database meta
Vtables are split at every RTTI vtable start and at every address code loads with a lea (names.py does it), so slot numbers
agree with RTTI. Shared stubs (bare ret, xor eax,eax;ret, mov al,1;ret) are named stub_ret/stub_ret0/stub_ret1..., claimants in name_alts.
Names (run names.py once after codedb.py/rtti_dump.py) show up in func/callers/callees/refs/vtable/dis; an RVA argument
may also be an exact name. `dis` marks `this`-relative members of methods as "guess" (DIS_NOGUESS=1 turns it off).
Options: -n N limits rows (default 100, 0 = all); CODEDB=path overrides the database (default <dsconfig state>/re/code.sqlite).
The database is derived from YOUR copy of the game executable and never shipped: build it with rtti_dump.py, codedb.py and names.py.
"""
# This folder holds re.py, which would shadow the standard library's `re`: drop it from sys.path before any import.
import os as _os
import sys as _sys
_HERE = _os.path.dirname(_os.path.abspath(__file__))
_sys.path[:] = [p for p in _sys.path if _os.path.abspath(p or _os.curdir) != _HERE]
import os, re, sqlite3, subprocess, sys
_sys.path.insert(0, _os.path.abspath(_os.path.join(_HERE, "..", "..")))   # tools/dskit: dsconfig (this folder itself stays off sys.path)
import dsconfig

DB = os.environ.get("CODEDB", os.path.join(os.environ.get("DSKIT_RE_DIR") or os.path.join(str(dsconfig.STATE), "re"), "code.sqlite"))
EXE = os.environ.get("DS_EXE", str(dsconfig.slot(0) / "ds.exe"))
BASE = 0x140000000
KIND = ["lea", "mov", "cmp", "call", "jmp", "other"]
LIMIT = 100
CUR = None  # the open Db, so rva() can resolve names
_thunk = []


def thunk_mod():
    """thunk.py (loaded by path; this folder is not importable) and the opened exe, or (None, None)."""
    if not _thunk:
        try:
            import importlib.util
            spec = importlib.util.spec_from_file_location("redb_thunk", os.path.join(_HERE, "thunk.py"))
            m = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(m)
            _thunk.extend([m, m.open_exe(EXE)])
        except Exception:
            _thunk.extend([None, None])
    return _thunk[0], _thunk[1]


def thunk_note(db, r, pre="  "):
    """'  [thunk: jmp -> 23b1234 Name]' when the function at r is an E9 / FF 25 jump thunk, else ''. Follows up to 4 hops.
    The calls table has the E9 case; the exe is read for the rest (and for the FF 25 slot)."""
    m, exe = thunk_mod()
    if exe is None:
        return ""
    hops = m.chain(exe, r)
    if not hops:
        return ""
    parts = []
    for a, t, kind, slot in hops:
        if t is None:
            parts.append("jmp [%x] (not an image address: import or runtime pointer)" % slot)
        else:
            n = db.name(t)
            parts.append("%s -> %x%s" % (kind if slot is None else "jmp [%x]" % slot, t, "  " + n if n else ""))
    return "%s[thunk: %s]" % (pre, "; then ".join(parts))


def rva(s):
    try:
        v = int(s, 16)
    except ValueError:
        r = CUR.q("SELECT rva FROM names WHERE name=? COLLATE NOCASE", s) if CUR and CUR.has_names else []
        if len(r) != 1:
            sys.exit("%r is not a hex RVA and not an exact name%s" % (s, "" if CUR and CUR.has_names else " (no names table: run names.py)"))
        return r[0][0]
    return v - BASE if v >= BASE else v


class Db:
    def __init__(self, path=None):
        path = path or DB
        if not os.path.exists(path):
            sys.exit("no code database at %s (build it: python3 %s/codedb.py)" % (path, os.path.dirname(os.path.abspath(__file__))))
        self.c = sqlite3.connect("file:%s?mode=ro" % path, uri=True)
        self.c.execute("PRAGMA cache_size=-200000")
        self.has_names = bool(self.q("SELECT 1 FROM sqlite_master WHERE name='names'"))
        self.has_mem = bool(self.q("SELECT 1 FROM sqlite_master WHERE name='mem'"))
        self.has_jtab = bool(self.q("SELECT 1 FROM sqlite_master WHERE name='jtab'"))
        self.cache = {}

    def q(self, sql, *a):
        return self.c.execute(sql, a).fetchall()

    def func(self, r):
        row = self.q("SELECT start,end,unwind,flags,prolog,frame,handler,parent,kind,ninsn FROM functions "
                     "WHERE start<=? ORDER BY start DESC LIMIT 1", r)
        if row and row[0][1] > r:
            return row[0]
        return None

    def name(self, r):
        """RTTI-derived name of the function starting at r, or of the data (vtable, descriptor) covering r (+0xOFF)."""
        if not self.has_names:
            return None
        if r in self.cache:
            return self.cache[r]
        out = None
        row = self.q("SELECT name,isdata,size FROM names WHERE rva=?", r)
        if row:
            out = row[0][0]
        else:
            d = self.q("SELECT rva,name,size FROM names WHERE isdata=1 AND rva<? ORDER BY rva DESC LIMIT 1", r)
            if d and r < d[0][0] + d[0][2]:
                out = "%s+%#x" % (d[0][1], r - d[0][0])
            else:
                f = self.func(r)
                if f and f[7] != r:
                    p = self.q("SELECT name FROM names WHERE rva=? AND isdata=0", f[7])
                    if p:
                        out = "%s+%#x" % (p[0][0], r - f[7])
        self.cache[r] = out
        return out

    def fname(self, r):
        """Name of the function (root) containing r, no offset."""
        if not self.has_names:
            return None
        row = self.q("SELECT name FROM names WHERE rva=? AND isdata=0", r)
        return row[0][0] if row else None

    def root(self, r):
        f = self.func(r)
        return f[7] if f else None

    def chunks(self, root):
        return self.q("SELECT start,end,kind FROM functions WHERE parent=? ORDER BY start", root)


def h(v):
    return "%x" % v


def nm(db, r, pre="  "):
    n = db.name(r)
    return pre + n if n else ""


def fdesc(db, r):
    """'root+off' description of the function containing r."""
    f = db.func(r)
    if not f:
        return "(no function)"
    root = f[7]
    return "fn %x+%x" % (root, r - root) if r != root else "fn %x" % root


def limit(rows):
    if LIMIT and len(rows) > LIMIT:
        print("... %d more (use -n 0)" % (len(rows) - LIMIT))
        return rows[:LIMIT]
    return rows


def cmd_func(db, a):
    r = rva(a[0]); f = db.func(r)
    if not f:
        print("%x: not inside any function" % r); return 1
    start, end, unw, flags, prolog, frame, handler, parent, kind, ninsn = f
    names = {0: "pdata", 1: "pdata chunk (chained unwind)", 2: "no pdata (code gap chunk)"}
    print("%x is in %s [%x, %x) size %#x, %d insns, %s" % (r, "chunk" if kind else "function", start, end, end - start, ninsn, names[kind]))
    if db.name(r):
        print("name: %s" % db.name(r))
        al = db.q("SELECT name,kind,type FROM name_alts WHERE rva=?", parent)
        for n, k, t in al[:12]:
            print("  also: %s (%s)" % (n, k))
        if len(al) > 12:
            print("  ... %d more claimants (code.py name %s)" % (len(al) - 12, db.fname(parent) or ""))
    if parent != start:
        print("root function: %x%s" % (parent, nm(db, parent)))
    ch = db.chunks(parent)
    if len(ch) > 1:
        print("chunks: " + " ".join("%x-%x" % (s, e) for s, e, k in ch[:20]) + (" ..." if len(ch) > 20 else ""))
    if kind != 2:
        print("unwind info %x flags %d prolog %d frame reg %d handler %s" % (unw, flags, prolog, frame, h(handler) if handler else "-"))
    tn = thunk_note(db, parent, "")
    if tn:
        print("thunk: " + tn.strip("[]").replace("thunk: ", ""))
    nc = db.q('SELECT count(*) FROM calls WHERE "to"=?', parent)[0][0]
    ne = db.q("SELECT count(*) FROM calls WHERE from_func=?", parent)[0][0]
    nv = db.q("SELECT count(*) FROM vslots WHERE func=?", parent)[0][0]
    print("direct callers: %d, direct callees: %d, vtable slots: %d" % (nc, ne, nv))


def data_ptr_lines(db, r, n=1):
    out = []
    for at, t in db.q("SELECT at,target FROM dptr WHERE target>=? AND target<? ORDER BY at", r, r + n):
        v = db.q("SELECT v.vtable,v.slot FROM vslots v WHERE v.vtable<=? AND v.vtable+8*v.slot=? LIMIT 1", at, at)
        out.append("data ptr at %x -> %x%s" % (at, t, "  (vtable %x slot %d, +%#x)" % (v[0][0], v[0][1], v[0][1] * 8) if v else ""))
    return out


def cmd_callers(db, a):
    r = rva(a[0])
    rows = db.q('SELECT from_insn,from_func,kind FROM calls WHERE "to"=? ORDER BY from_insn', r)
    f = db.func(r)
    if f and f[7] != r and not rows:
        print("note: %x is inside fn %x; showing callers of that function" % (r, f[7]))
        r = f[7]; rows = db.q('SELECT from_insn,from_func,kind FROM calls WHERE "to"=? ORDER BY from_insn', r)
    for fi, ff, k in limit(rows):
        print("%x %s from fn %x+%x%s" % (fi, "jmp " if k else "call", ff, fi - ff, nm(db, ff)))
    for l in limit(data_ptr_lines(db, r)):
        print(l)
    print("%d callers" % len(rows))


def cmd_callees(db, a):
    r = rva(a[0]); root = db.root(r)
    if root is None:
        print("no function at %x" % r); return 1
    rows = db.q('SELECT from_insn,"to",to_func,kind FROM calls WHERE from_func=? ORDER BY from_insn', root)
    for fi, to, tf, k in limit(rows):
        print("%x %s %x%s%s" % (fi, "jmp " if k else "call", to, "" if tf == to or tf is None else " (in fn %x)" % tf, nm(db, to)))
    print("%d calls from fn %x" % (len(rows), root))
    jt = jtab_sites(db, root)
    if jt:
        print("%d jump tables in this function, %d targets, all inside it, so no call-graph edges (code.py jtab %x)" % (len(jt), sum(j[1] for j in jt), root))


def cmd_refs(db, a):
    r = rva(a[0]); n = int(a[1], 0) if len(a) > 1 else 1
    rows = db.q("SELECT from_insn,from_func,target,kind,size,w FROM refs WHERE target>=? AND target<? ORDER BY target,from_insn", r, r + n)
    for fi, ff, t, k, sz, w in limit(rows):
        print("%x %s%s tgt %x size %d in fn %x+%x%s" % (fi, KIND[k], " (write)" if w else "", t, sz, ff, fi - ff, nm(db, ff)))
    for l in limit(data_ptr_lines(db, r, n)):
        print(l)
    print("%d code refs" % len(rows))


def cmd_str(db, a):
    pat = " ".join(a).lower()
    rows = db.q("SELECT rva,enc,text FROM strings WHERE instr(lower(text),?)>0 ORDER BY rva", pat)
    for r, enc, text in limit(rows):
        refs = db.q("SELECT from_func, count(*) FROM strrefs WHERE string_rva=? GROUP BY from_func ORDER BY from_func", r)
        dp = db.q("SELECT count(*) FROM dptr WHERE target=?", r)[0][0]
        print("%x %s %r  <- %s%s" % (r, "u16" if enc else "a  ", text[:120], " ".join("fn %x%s" % (f, "" if c == 1 else "(x%d)" % c) for f, c in refs[:12]) + (" ..." if len(refs) > 12 else "") if refs else "(no code refs)", " +%d data ptrs" % dp if dp else ""))
    print("%d strings" % len(rows))


def cmd_vslot(db, a):
    d = int(a[0], 16) if not a[0].startswith("-") else -int(a[0][1:], 16)
    rows = db.q("SELECT from_insn,from_func,base,idx,kind FROM icalls WHERE disp=? ORDER BY from_insn", d)
    if "--all" not in a:  # stack-relative calls are not vtable calls
        rows = [r for r in rows if r[2] not in ("rsp", "rbp")]
    for fi, ff, b, ix, k in limit(rows):
        print("%x %s [%s%s+%#x] in fn %x+%x%s" % (fi, "jmp " if k else "call", b or "", "+" + ix if ix else "", d, ff, fi - ff, nm(db, ff)))
    print("%d sites (%d functions)" % (len(rows), len({r[1] for r in rows})))


def cmd_vtable(db, a):
    r = rva(a[0])
    v = db.q("SELECT rva,nslots FROM vtables WHERE rva<=? ORDER BY rva DESC LIMIT 1", r)
    if not v or v[0][0] + 8 * v[0][1] <= r:
        print("%x is not inside a recorded vtable" % r); return 1
    vt, n = v[0]
    print("vtable %x: %d slots (slot at %x)%s" % (vt, n, r, nm(db, r) or nm(db, vt) or "  (not an RTTI vtable)" if db.has_names else ""))
    for slot, fn in limit(db.q("SELECT slot,func FROM vslots WHERE vtable=? ORDER BY slot", vt)):
        f = db.func(fn)
        print("  slot %3d +%#05x -> %x size %#x%s" % (slot, slot * 8, fn, (f[1] - f[0]) if f else 0, nm(db, fn)))
    refs = db.q("SELECT from_insn,from_func,kind FROM refs WHERE target=? ORDER BY from_insn", vt)
    for fi, ff, k in refs[:20]:
        print("  referenced by %x (%s) in fn %x%s" % (fi, KIND[k], ff, nm(db, ff)))
    print("%d code refs to the vtable start" % len(refs))


def annotate(db, line):
    m = re.search(r"# 0x([0-9a-f]+)", line)
    if m:
        t = int(m.group(1), 16) - BASE
        s = db.q("SELECT rva,enc,text,nbytes FROM strings WHERE rva<=? ORDER BY rva DESC LIMIT 1", t)
        if s and t < s[0][0] + s[0][3]:
            return line + "  ; %s\"%s\"" % ("u16 " if s[0][1] else "", s[0][2][:80])
        n = db.name(t)
        if n:
            return line + "  ; %s  (rva %x)" % (n, t)
        v = db.q("SELECT rva FROM vtables WHERE rva<=? ORDER BY rva DESC LIMIT 1", t)
        if v and db.q("SELECT 1 FROM vtables WHERE rva=? AND ?<rva+8*nslots", v[0][0], t):
            return line + "  ; vtable %x" % v[0][0]
        return line + "  ; rva %x" % t
    m = re.search(r"\b(call|jmp)\s+0x([0-9a-f]+)\s*$", line)
    if m:
        t = int(m.group(2), 16) - BASE
        n = db.name(t)
        return line + ("  ; %s  (rva %x)" % (n, t) if n else "  ; rva %x" % t)
    return line


REGS = ["rax", "rcx", "rdx", "rbx", "rsp", "rbp", "rsi", "rdi"] + ["r%d" % i for i in range(8, 16)]
ALIAS = {}
for _i, _r in enumerate(REGS[:8]):
    ALIAS[_r] = _r
    ALIAS["e" + _r[1:]] = _r
    ALIAS[_r[1:]] = _r
    ALIAS[{0: "al", 1: "cl", 2: "dl", 3: "bl", 4: "spl", 5: "bpl", 6: "sil", 7: "dil"}[_i]] = _r
for _i in range(8, 16):
    for _s in ("", "d", "w", "b"):
        ALIAS["r%d%s" % (_i, _s)] = "r%d" % _i
VOLATILE = {"rax", "rcx", "rdx", "r8", "r9", "r10", "r11"}
NOWRITE = {"cmp", "test", "push", "bt", "nop", "call", "ret", "ucomiss", "ucomisd", "comiss", "comisd"}
MEM = re.compile(r"\[(r[a-z0-9]+)(?:\+0x([0-9a-f]+))?\]")
LINE = re.compile(r"^\s*([0-9a-f]+):\t(\S+)\s*(.*?)\s*(?:#.*)?$")
_atlas = []


def atlas():
    if not _atlas:
        try:
            import importlib.util
            spec = importlib.util.spec_from_file_location("redb_atlas", os.path.join(_HERE, "re.py"))
            m = importlib.util.module_from_spec(spec)
            sys.modules["redb_atlas"] = m
            spec.loader.exec_module(m)
            _atlas.append(m.Atlas(os.environ.get("RTTI_DB")))
        except BaseException:
            _atlas.append(None)
    return _atlas[0]


def member_at(at, tname, off):
    """'Type.member.sub+0x..' for the member covering off (re.py's field-at logic), or None."""
    cur, rem, path = at.types.get(tname), off, [tname]
    if not cur or cur["kind"] != "compound":
        return None
    inside = 0
    while cur and cur["kind"] == "compound":
        hits = at.covering(cur, rem)
        if not hits:
            break
        r, sz = min(hits, key=lambda h: h[1])
        path.append(r["name"]); inside = rem - r["offset"]
        nxt = at.types.get(r["type"])
        if not nxt or nxt["kind"] != "compound":
            break
        cur, rem = nxt, rem - r["offset"]
    if len(path) == 1:
        return "vptr" if off == 0 and at.types[tname]["vtables"] else None
    return ".".join(path) + ("+%#x" % inside if inside else "")


METHOD_KINDS = ("export", "vfunc", "handler", "getter", "setter", "ctor", "ctor_impl", "dtor", "dtor_impl", "script")


def guess_members(db, lines, start):
    """Annotate [this+disp] of a method: this = rcx at entry, followed through register copies until overwritten;
    straight-line only (jumps and calls are not followed, volatile registers die at a call). Always a guess."""
    if not db.has_names or os.environ.get("DIS_NOGUESS"):
        return lines
    row = db.q("SELECT kind,type FROM names WHERE rva=? AND isdata=0", start)
    if not row or row[0][0] not in METHOD_KINDS:
        return lines
    at = atlas()
    if at is None or row[0][1] not in at.types:
        return lines
    tname, this, cache, out = row[0][1], {"rcx"}, {}, []
    for line in lines:
        m = LINE.match(line)
        if not m:
            out.append(line); continue
        mn, ops = m.group(2), [o for o in m.group(3).split(",")] if m.group(3) else []
        note = ""
        for mm in MEM.finditer(m.group(3)):
            if ALIAS.get(mm.group(1)) == mm.group(1) and mm.group(1) in this:
                off = int(mm.group(2) or "0", 16)
                if off not in cache:
                    cache[off] = member_at(at, tname, off)
                if cache[off]:
                    note += "  ; this+%#x = %s [guess]" % (off, cache[off])
        out.append(line + note)
        if mn.startswith("j") or mn in NOWRITE and mn != "call":
            continue
        if mn == "call":
            this -= VOLATILE; continue
        if mn.startswith("ret"):
            continue
        d = ALIAS.get(ops[0].strip()) if ops else None
        if d is None:
            continue
        sreg = ALIAS.get(ops[1].strip()) if len(ops) > 1 else None
        if mn == "mov" and sreg in this and ops[0].strip() == d and ops[1].strip() == sreg and d != "rsp":
            this.add(d)
        else:
            this.discard(d)
    return out


def objdump_raw(s, e):
    return subprocess.run(["x86_64-w64-mingw32-objdump", "-d", "-M", "intel", "--no-show-raw-insn",
                          "--start-address=%#x" % (BASE + s), "--stop-address=%#x" % (BASE + e), EXE],
                         capture_output=True, text=True).stdout.splitlines()[7:]


def objdump_lines(db, s, e):
    return [annotate(db, line) for line in objdump_raw(s, e)]


def jtab_sites(db, root):
    """[(jmp site, entries, table)] of the jump tables in the function rooted at root."""
    if not db.has_jtab:
        return []
    return db.q("SELECT jmp_insn,count(*),tbl FROM jtab WHERE from_func=? GROUP BY jmp_insn ORDER BY jmp_insn", root)


def mark_jtabs(db, lines, root):
    sites = {j[0]: j for j in jtab_sites(db, root)}
    if not sites:
        return lines
    out = []
    for line in lines:
        m = LINE.match(line)
        j = sites.get(int(m.group(1), 16) - BASE) if m else None
        out.append(line + ("  ; jump table %x, %d cases (code.py jtab %x)" % (j[2], j[1], j[0]) if j else ""))
    return out


def cmd_dis(db, a):
    pos = [x for x in a if x != "--chunk"]
    r = rva(pos[0])
    if len(pos) > 1:
        s, e = r, rva(pos[1])
        f = db.func(s); track = bool(f and f[0] == s and f[7] == s)
        if db.name(s) and db.fname(s):
            print("; %s" % db.fname(s))
        # START may be mid-instruction (objdump would decode garbage from there): disassemble from the start of the code
        # chunk containing it and keep the lines from the first real instruction boundary at or after START
        cs = f[0] if f else s
        out = objdump_raw(cs, e)
        keep = [i for i, line in enumerate(out) if LINE.match(line) and int(LINE.match(line).group(1), 16) - BASE >= s]
        prev = int(LINE.match(out[keep[0] - 1]).group(1), 16) - BASE if keep and keep[0] and LINE.match(out[keep[0] - 1]) else None
        out = [annotate(db, line) for line in out[keep[0]:]] if keep else []
        if f and out:
            first = int(LINE.match(out[0]).group(1), 16) - BASE
            if first != s:
                print("; %x is inside the instruction at %s: snapped to the next boundary %x" % (s, "%x" % prev if prev else "?", first))
        elif not f:
            print("; %x is not inside any known function: START is not snapped, the first lines may be misaligned" % s)
        if f:
            out = mark_jtabs(db, out, f[7])
        if track:
            out = guess_members(db, out, s)
        for line in out:
            print(line)
        return 0
    f = db.func(r)
    if not f:
        print("%x: not inside any function (give an END)" % r); return 1
    root = f[7]
    ch = db.chunks(root)
    if "--chunk" in a or len(ch) < 2:
        ch = [(f[0], f[1], f[8])]
    if db.fname(root):
        print("; %s" % db.fname(root))
    total = sum(e - s for s, e, k in ch)
    cap = total > 0x20000 and "-n" not in sys.argv and not os.environ.get("DIS_ALL")
    if cap:
        print("; %#x bytes in %d chunks; showing the first 0x2000 of each (DIS_ALL=1 or -n 0 for everything)" % (total, len(ch)))
    starts = [c[0] for c in ch]
    shown = [(s, min(e, s + 0x2000) if cap else e) for s, e, k in ch]
    lines = {}   # chunk index -> its lines
    i = 0
    while i < len(shown):   # one objdump per run of adjacent chunks
        j = i
        while j + 1 < len(shown) and shown[j][1] == shown[j + 1][0]:
            j += 1
        cur = i
        for line in objdump_lines(db, shown[i][0], shown[j][1]):
            m = LINE.match(line)
            if m:
                ad = int(m.group(1), 16) - BASE
                while cur < j and ad >= shown[cur + 1][0]:
                    cur += 1
            lines.setdefault(cur, []).append(line)
        i = j + 1
    for n, (s, e, k) in enumerate(ch):
        if len(ch) > 1 or s != root:
            print("; chunk %d/%d %x-%x (%#x bytes)%s of fn %x" % (n + 1, len(ch), s, e, e - s, "" if s != root else " [entry]", root))
        out = lines.get(n, [])
        if s == root and not cap:
            out = guess_members(db, out, s)
        for line in mark_jtabs(db, out, root):
            print(line)
    return 0


def cmd_path(db, a):
    s, t = db.root(rva(a[0])), db.root(rva(a[1]))
    if s is None or t is None:
        print("endpoint not inside a function"); return 1
    if s == t:
        print("same function %x" % s); return 0
    fwd, bwd = {s: None}, {t: None}
    ff, bf = [s], [t]

    def expand(front, seen, forward):
        nxt = []
        for i in range(0, len(front), 500):
            part = front[i:i + 500]; ph = ",".join(map(str, part))
            sql = ("SELECT DISTINCT from_func,to_func FROM calls WHERE from_func IN (%s) AND to_func IS NOT NULL" if forward else
                   "SELECT DISTINCT to_func,from_func FROM calls WHERE to_func IN (%s)") % ph
            for x, y in db.q(sql):
                if y not in seen:
                    seen[y] = x; nxt.append(y)
        return nxt
    meet = None; depth = 0
    while depth < 6 and ff and bf and meet is None:
        if len(ff) <= len(bf):
            ff = expand(ff, fwd, True)
            meet = next((n for n in ff if n in bwd), None)
        else:
            bf = expand(bf, bwd, False)
            meet = next((n for n in bf if n in fwd), None)
        depth += 1
    if meet is None:
        print("no call path of depth <= 6 from fn %x to fn %x" % (s, t)); return 1
    left = []; n = meet
    while n is not None:
        left.append(n); n = fwd[n]
    right = []; n = bwd[meet]
    while n is not None:
        right.append(n); n = bwd[n]
    p = left[::-1] + right
    print(" -> ".join("%x" % x for x in p) + "   (%d calls)" % (len(p) - 1))
    for x in p:
        if db.fname(x):
            print("  %x %s" % (x, db.fname(x)))


def cmd_imm(db, a):
    v = int(a[0], 16)
    rows = db.q("SELECT from_insn,from_func,op,size FROM consts WHERE imm=? OR imm=? ORDER BY from_insn", v, v - (1 << 64) if v >= 1 << 63 else v)
    for fi, ff, op, sz in limit(rows):
        print("%x %s imm%d in fn %x+%x%s" % (fi, op, sz * 8, ff, fi - ff, nm(db, ff)))
    print("%d uses (immediates >= 0x10000 in cmp/mov/test/and/or/xor/add/sub/imul/push only)" % len(rows))


def cmd_name(db, a):
    if not db.has_names:
        print("no names table: run names.py"); return 1
    pat = " ".join(a).lower()
    rows = db.q("SELECT rva,name,kind,isdata,0 FROM names WHERE instr(lower(name),?)>0 UNION ALL "
                "SELECT rva,name,kind,0,1 FROM name_alts WHERE instr(lower(name),?)>0 ORDER BY 1", pat, pat)
    for r, n, k, d, alt in limit(rows):
        print("%x %-9s %s%s%s" % (r, k, n, "   (alternative name of %s)" % db.name(r) if alt else "", "" if d else thunk_note(db, r, "   ")))
    print("%d names" % len(rows))


def count_callers(db, r):
    return db.q('SELECT count(*) FROM calls WHERE "to"=?', r)[0][0]


def cmd_who(db, a):
    if not db.has_names:
        print("no names table: run names.py"); return 1
    t = db.q("SELECT name,kind,size,rva,bases FROM types WHERE name=? COLLATE NOCASE", a[0])
    if not t:
        sim = db.q("SELECT name FROM types WHERE instr(lower(name),?)>0 AND kind NOT IN ('pointer','container') ORDER BY length(name),name", a[0].lower())
        if len(sim) == 1:
            t = db.q("SELECT name,kind,size,rva,bases FROM types WHERE name=?", sim[0][0])
        else:
            print("no type %r%s" % (a[0], "; similar: " + ", ".join(x[0] for x in sim[:20]) if sim else "")); return 1
    name, kind, size, drva, bases = t[0]
    print("%s  %s  size %#x  descriptor %x  bases %s" % (name, kind, size, drva, bases or "-"))
    fns = db.q("SELECT rva,name,kind FROM names WHERE type=? AND isdata=0 AND kind!='vfunc' ORDER BY kind,rva", name)
    alts = db.q("SELECT rva,name,kind FROM name_alts WHERE type=? AND kind!='vfunc' AND rva IN (SELECT rva FROM functions) ORDER BY kind,rva", name)
    order = ["ctor", "ctor_impl", "dtor", "dtor_impl", "getrtti", "export", "handler", "script", "exported_symbols", "from_string", "to_string"]
    for k in order:
        rows = [f for f in fns if f[2] == k]
        for r, n, _ in rows[:30]:
            print("  %-16s %7x  %s  (%d direct callers)%s" % (k, r, n, count_callers(db, r), thunk_note(db, r)))
        if len(rows) > 30:
            print("  %-16s ... %d more" % (k, len(rows) - 30))
    acc = [f for f in fns if f[2] in ("getter", "setter")]
    if acc:
        print("  accessors        %d getters/setters (code.py name %s::get_)" % (len(acc), name))
    for r, n, k in alts:
        if r not in {f[0] for f in fns}:
            print("  also             %7x  %s (%s)" % (r, n, k))
    vts = db.q("SELECT rva,name,size,kind FROM names WHERE type=? AND isdata=1 AND kind IN ('vtable','vtable2','vtable?') ORDER BY rva", name)
    for r, n, sz, k in vts:
        sl = db.q("SELECT count(*) FROM vslots WHERE vtable<=? AND vtable+8*slot>=? AND vtable+8*slot<?", r, r, r + sz)[0][0]
        print("  %-16s %7x  %s  (%d slots with functions; code.py vtable %x)" % (k, r, n, sl, r))
    seen = set()
    for what, r, sz in [("descriptor", drva, 0xc0 if kind == "compound" else 0x20)] + [("vtable", r, 8) for r, n, s2, k in vts if k in ("vtable", "vtable2")]:
        rows = db.q("SELECT from_insn,from_func,kind FROM refs WHERE target>=? AND target<? ORDER BY from_insn", r, r + sz)
        print("code referencing the %s %x (%d refs, %d functions):" % (what, r, len(rows), len({x[1] for x in rows})))
        for fi, ff, k in limit(rows):
            print("  %x %-4s in fn %x+%x%s" % (fi, KIND[k], ff, fi - ff, nm(db, ff)))
        seen.add(what)
    ctors = [f for f in fns if f[2] in ("ctor", "ctor_impl")]
    for r, n, _ in ctors:
        rows = db.q('SELECT from_insn,from_func,kind FROM calls WHERE "to"=? ORDER BY from_insn', r)
        if rows:
            print("callers of %s (%d):" % (n, len(rows)))
            for fi, ff, k in limit(rows):
                print("  %x %s in fn %x+%x%s" % (fi, "jmp " if k else "call", ff, fi - ff, nm(db, ff)))


REGNUM = {r: i for i, r in enumerate(REGS)}


def sx(v):
    return -int(v[1:], 16) if v.startswith("-") else int(v, 16)


INSN = re.compile(r"^\s*([0-9a-f]+):\t(\S+)\s*(.*?)\s*(?:#\s*0x([0-9a-f]+))?(?:\s*;.*)?$")
MEMOP = re.compile(r"^(?:[A-Z]+ PTR )?\[(r[a-z0-9]+)(?:\+0x([0-9a-f]+))?\]$")
NOSET = ("cmp", "test", "push", "j", "nop", "ret", "bt", "ucomis", "comis")


def track_vcalls(lines, g, slot, direct=False):
    """Replay the objdump lines of one function (straight line: jumps are ignored and state is not merged at joins) and return
    [(call insn RVA, vtable-load insn RVA, global-load insn RVA)] for `mov O,[rip+G]` (the object pointer), `mov V,[O]` (its
    vtable) and `call/jmp [V+slot]`, following 64-bit register copies. direct=True: the global holds the vtable itself
    (`mov V,[rip+G]; call [V+slot]`). A register dies when it is overwritten, volatile ones at a call."""
    obj, vt, hits = {}, {}, []   # reg -> load insn of the global / (vtable load insn, global load insn)
    for line in lines:
        m = INSN.match(line)
        if not m:
            continue
        at, mn, ops, tgt = int(m.group(1), 16) - BASE, m.group(2), m.group(3), m.group(4)
        if mn in ("call", "jmp"):
            mm = MEMOP.match(ops)
            if mm and ALIAS.get(mm.group(1)) in vt and int(mm.group(2) or "0", 16) == slot:
                hits.append((at,) + vt[ALIAS[mm.group(1)]])
            if mn == "call":
                for r in VOLATILE:
                    obj.pop(r, None); vt.pop(r, None)
            continue
        if not ops or mn.startswith(NOSET):
            continue
        a, _, b = ops.partition(",")
        a, b = a.strip(), b.strip()
        if MEMOP.match(a):
            continue   # a store
        d = ALIAS.get(a)
        if d is None:
            continue
        sb, mb = ALIAS.get(b), MEMOP.match(b)
        new_obj = new_vt = None
        if mn == "mov" and a in REGS and b.startswith("QWORD PTR [rip") and tgt and int(tgt, 16) - BASE == g:
            if direct:
                new_vt = (at, at)
            else:
                new_obj = at
        elif mn == "mov" and a in REGS and mb and not mb.group(2) and ALIAS.get(mb.group(1)) in obj:
            new_vt = (at, obj[ALIAS[mb.group(1)]])
        elif mn == "mov" and a in REGS and b in REGS:
            new_obj, new_vt = obj.get(sb), vt.get(sb)
        obj.pop(d, None); vt.pop(d, None)
        if new_obj is not None:
            obj[d] = new_obj
        if new_vt is not None:
            vt[d] = new_vt
    return hits


def cmd_vcall(db, a):
    """Call sites that load global GLOBAL, take its vtable and call slot SLOT (offset in bytes, e.g. 0x40)."""
    pos = [x for x in a if not x.startswith("--")]
    if len(pos) < 2:
        print(__doc__); return 2
    g, slot, direct, loose = rva(pos[0]), int(pos[1], 16), "--direct" in a, "--loose" in a
    loads = db.q("SELECT from_insn,from_func FROM refs WHERE target=? AND kind=1 AND w=0 AND size=8 ORDER BY from_insn", g)
    calls = db.q("SELECT from_insn,from_func,base FROM icalls WHERE disp=? ORDER BY from_insn", slot)
    calls = [c for c in calls if c[2] not in ("rsp", "rbp")]
    cf = {}
    for fi, ff, b in calls:
        cf.setdefault(ff, []).append(fi)
    lf = {}
    for fi, ff in loads:
        lf.setdefault(ff, []).append(fi)
    cand = sorted(set(lf) & set(cf))
    n_hit, rows = 0, []
    for ff in cand:
        lines = []
        for cs, ce, k in db.chunks(ff):   # only from the first load to the last call of the slot in each chunk
            ls = [x for x in lf[ff] if cs <= x < ce]
            cl = [x for x in cf[ff] if cs <= x < ce and ls and x > ls[0]]
            if cl:
                lines += objdump_raw(ls[0], min(ce, cl[-1] + 16))
        hits = track_vcalls(lines, g, slot, direct)
        n_hit += bool(hits)
        if hits:
            for at, vl, gl in hits:
                rows.append("%x %s [vtable+%#x] in fn %x+%x%s   (global loaded at %x, vtable read at %x)" % (
                    at, "call", slot, ff, at - ff, nm(db, ff), gl, vl))
        elif loose:
            for ci in [c for c in cf[ff] if c > lf[ff][0]]:   # calls after the first load of the global
                rows.append("%x loose [reg+%#x] in fn %x+%x%s   (the function also loads the global at %s; register flow not confirmed)" % (
                    ci, slot, ff, ci - ff, nm(db, ff), " ".join("%x" % x for x in lf[ff][:3])))
    for r in limit(rows):
        print(r)
    print("%d confirmed sites in %d functions; %d functions load the global %x and call [reg+%#x] (%d without a confirmed "
          "vtable chain, e.g. no call after the load%s)" % (sum(1 for r in rows if " loose " not in r), n_hit, len(cand), g, slot, len(cand) - n_hit,
                              "" if loose else ", --loose lists them"))
    print("method: refs/icalls tables find the functions, then objdump of the function with a straight-line register tracker "
          "(copies followed, no jump merging); misses: the object loaded in another function, kept in a field or passed in, "
          "or a vtable read through a different base")
    return 0


def cmd_disp(db, a):
    if not db.has_mem:
        print("no mem table: rebuild with codedb.py"); return 1
    pos, opts, i = [], {}, 0
    while i < len(a):
        if a[i] in ("--base", "--func"):
            opts[a[i]] = a[i + 1]; i += 2
        elif a[i].startswith("--"):
            opts[a[i]] = True; i += 1
        else:
            pos.append(a[i]); i += 1
    d = sx(pos[0])
    where, args = ["disp=?"], [d]
    if opts.get("--write"):
        where.append("kind IN (1,3)")
    if opts.get("--read"):
        where.append("kind IN (0,3)")
    if opts.get("--lea"):
        where.append("kind=2")
    if "--base" in opts:
        b = REGNUM.get(ALIAS.get(opts["--base"].lower(), ""))
        if b is None:
            sys.exit("unknown register %r" % opts["--base"])
        where.append("base=?"); args.append(b)
    if "--func" in opts:
        where.append("from_func=?"); args.append(db.root(rva(opts["--func"])) or rva(opts["--func"]))
    hasf = any(r[1] == "frame" for r in db.q("PRAGMA table_info(mem)"))   # older databases: no frame column, rbp rows absent
    rows = db.q("SELECT from_insn,from_func,base,idx,scale,size,kind,%s FROM mem WHERE %s ORDER BY from_insn" % ("frame" if hasf else "0", " AND ".join(where)), *args)
    if not opts.get("--all"):
        # rsp rows are stack slots; rbp rows are frame slots only in functions that use rbp as a frame pointer (otherwise a plain register).
        # An explicit --base rbp keeps them, marked.
        rows = [r for r in rows if r[2] != 4 and not (r[2] == 5 and r[7] and "--base" not in opts)]
    for fi, ff, b, ix, sc, sz, k, isf in limit(rows):
        reg = (REGS[b] if b is not None else "") + ("+%s*%d" % (REGS[ix], sc) if ix is not None else "")
        print("%x %-5s %d [%s%s%#x] in fn %x+%x%s%s" % (fi, ["read", "write", "lea", "rw"][k], sz, reg, "+" if d >= 0 else "-", abs(d), ff, fi - ff, nm(db, ff),
                                                       "  (frame slot)" if isf and b in (4, 5) else ""))
    nf = len({r[1] for r in rows})
    fr = db.q("SELECT val FROM meta WHERE key='mem_frame'")
    print("%d sites in %d functions (%s)" % (len(rows), nf, "rsp frame accesses included" if fr and fr[0][0] == "1" else "rsp frame accesses not recorded" + ("" if hasf else "; rbp not recorded either (old database)")))
    if opts.get("--types"):
        at = atlas()
        if at is None:
            print("no RTTI dump for --types"); return 1
        groups = {}
        for tn, t in at.types.items():
            if t["kind"] != "compound" or not t.get("size") or t["size"] <= d or d < 0:
                continue
            hits = at.covering(t, d)
            if not hits:
                continue
            r, sz = min(hits, key=lambda h: h[1])
            groups.setdefault((r["owner"], r["name"], r["type"], r["offset"], sz), []).append(tn)
        print("RTTI classes with a member covering +%#x (%d members, most specific first):" % (d, len(groups)))
        for (own, mn, mt, off, sz), tns in limit(sorted(groups.items(), key=lambda g: (len(g[1]), g[0][0], g[0][1]))):
            print("  %s.%s %s at +%#x size %#x%s: %s" % (own, mn, mt, off, sz, "" if d == off else " (+%#x inside)" % (d - off),
                  ", ".join(sorted(tns)[:4]) + (" and %d more" % (len(tns) - 4) if len(tns) > 4 else "")))
    return 0


KINDJT = ["32-bit RVAs", "offsets from the table", "byte index + 32-bit RVAs", "byte index + offsets"]


def cmd_jtab(db, a):
    if not db.has_jtab:
        print("no jtab table: rebuild with codedb.py"); return 1
    r = rva(a[0])
    rows = db.q("SELECT jmp_insn,from_func,tbl,idx,caseval,target,kind,tbl2 FROM jtab WHERE jmp_insn=? ORDER BY idx", r)
    if not rows:
        rows = db.q("SELECT jmp_insn,from_func,tbl,idx,caseval,target,kind,tbl2 FROM jtab WHERE tbl=? OR tbl2=? ORDER BY jmp_insn,idx", r, r)
    if not rows:
        root = db.root(r)
        rows = db.q("SELECT jmp_insn,from_func,tbl,idx,caseval,target,kind,tbl2 FROM jtab WHERE from_func=? ORDER BY jmp_insn,idx", root) if root is not None else []
    if not rows:
        print("no jump table at %x (jmp site, table address, or function)" % r); return 1
    sites = {}
    for row in rows:
        sites.setdefault(row[0], []).append(row)
    for j, rs in limit(sorted(sites.items())):
        ff, tbl, kind, t2 = rs[0][1], rs[0][2], rs[0][6], rs[0][7]
        print("jmp at %x in fn %x+%x%s: table %x%s, %d cases, %s" % (j, ff, j - ff, nm(db, ff), tbl, " -> dwords at %x" % t2 if t2 else "", len(rs), KINDJT[kind]))
        by = {}
        for _, _, _, idx, cv, tg, _, _ in rs:
            by.setdefault(tg, []).append(cv)
        for tg, cvs in sorted(by.items(), key=lambda kv: min(kv[1])):
            runs, st, pv = [], cvs[0], cvs[0]
            for c in cvs[1:] + [None]:
                if c is not None and c == pv + 1:
                    pv = c; continue
                runs.append("%d" % st if st == pv else "%d-%d" % (st, pv))
                if c is not None:
                    st = pv = c
            print("  %x (+%#x): case %s" % (tg, tg - ff, " ".join(runs)))
    return 0


def cmd_info(db, a):
    for k, v in db.q("SELECT key,val FROM meta"):
        print("%-16s %s" % (k, v))
    for t in ("functions", "calls", "refs", "icalls", "consts", "strings", "strrefs", "dptr", "vtables", "vslots", "mem", "jtab"):
        if db.q("SELECT 1 FROM sqlite_master WHERE name=?", t):
            print("%-16s %d rows" % (t, db.q("SELECT count(*) FROM %s" % t)[0][0]))


CMDS = {"func": (cmd_func, 1), "callers": (cmd_callers, 1), "callees": (cmd_callees, 1), "refs": (cmd_refs, 1),
        "str": (cmd_str, 1), "vslot": (cmd_vslot, 1), "vtable": (cmd_vtable, 1), "dis": (cmd_dis, 1),
        "path": (cmd_path, 2), "imm": (cmd_imm, 1), "info": (cmd_info, 0),
        "name": (cmd_name, 1), "who": (cmd_who, 1), "disp": (cmd_disp, 1), "vcall": (cmd_vcall, 2), "jtab": (cmd_jtab, 1)}


def main(argv):
    global LIMIT
    args = []
    i = 0
    while i < len(argv):
        if argv[i] == "-n":
            LIMIT = int(argv[i + 1]); i += 2; continue
        args.append(argv[i]); i += 1
    if not args or args[0] not in CMDS or len(args) - 1 < CMDS[args[0]][1]:
        print(__doc__); return 2
    global CUR
    CUR = Db()
    return CMDS[args[0]][0](CUR, args[1:]) or 0


if __name__ == "__main__":
    try:
        rc = main(sys.argv[1:])
        sys.stdout.flush()
    except BrokenPipeError:
        os.dup2(os.open(os.devnull, os.O_WRONLY), sys.stdout.fileno())   # `| head`: leave quietly, no traceback at exit
        rc = 0
    sys.exit(rc)
