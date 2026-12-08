#!/usr/bin/env python3
"""RE depth review (docs/re-atlas.md, "RE depth review"): every game address and member offset the mod and the kit use,
resolved through the RE atlas and grouped by subsystem, and a draft score table. Static, no game.

  depth.py inventory [--summary] [--subsystem NAME] [-v] [--json]
      Scans the mod checkout (mod/, world/, core/, common/ C/C++ sources and headers without tests, fakes and fuzzers;
      mod/game_offsets.md) and the kit (*.py; kit/re/findings-*.md and <state>/re/*.md) for game addresses
      (RVAs; absolute 0x14xxxxxxx converted) and member offsets used against game objects, by context: named constants
      (Name=0x.., #define, enum, Name{..} initialisers, Python NAME = 0x..), `base/image + 0x..`, `ptr + 0x..` and
      `ptr[0x..]`, `Type+0x..` and RTTI type names in the line or the comment above. Each address is resolved through the
      code db (containing function, RTTI-derived name and type, data names, code references); each offset whose context
      names one RTTI type through that type's members. Items are grouped by kit/re/subsystems.json (edit it to fix a
      grouping). Per subsystem: distinct addresses and offsets, source files and kit tools using them, findings files,
      the docs that mention them, duplicates (one address or typed offset hard-coded in several files, or two names for
      one thing) and, unless --summary, every item. What cannot be classified is listed under "ambiguous" (-v: all of it).
  depth.py score [--json]
      Draft table per subsystem, sorted by touch: touch (feature modules + hook sites + findings files), rediscovery
      (duplicates + findings files beyond the first), upcoming (kit/backlog.json features and ROADMAP.md lines matching the
      subsystem's keywords), map state (none / partial = findings files / full = <state>/re/subsystem-<name>.md)
      and an empty seam-potential column for the reviewer.

Options for both: --mod PATH (default $DS_MOD, else the checkout the kit is in: kit/modref.py), --kit PATH (default this kit),
--state PATH (RE state folder, default beside the code db), --codedb PATH (default $CODEDB / code.py's), --rtti PATH
(default re.py's rtti.json), --subsystems PATH, --backlog PATH, --vision PATH. Without the code db or the RTTI dump the
items are still listed, marked unresolved. Runs in a few seconds on the real data.
"""
# This folder holds re.py, which would shadow the standard library's `re`: drop it from sys.path before any import.
import os as _os
import sys as _sys
_HERE = _os.path.dirname(_os.path.abspath(__file__))
_sys.path[:] = [p for p in _sys.path if _os.path.abspath(p or _os.curdir) != _HERE]
import argparse
import fnmatch
import importlib.util
import json
import os
import re
import struct
import sys
import time
from bisect import bisect_right
from pathlib import Path

KIT = Path(_HERE).parent
GAME = KIT.parent
def _default_mod():
    """$DS_MOD, else the checkout under test (kit/modref.py)."""
    spec = importlib.util.spec_from_file_location("modref", KIT / "modref.py")
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return str(m.mod_checkout())

SUBSYSTEMS = Path(_HERE) / "subsystems.json"
BASE = 0x140000000
RVA_MIN = 0x100000       # a bare value below this is never taken for an address (offsets go up to ~0x60000)
OFF_MAX = 0x100000
LOW_CODE = 0x1000000     # below this an unconfirmed value is a large offset or a constant rather than a code site
# build 13300582 (used when the exe cannot be read): name, start, end of the sections that hold code and data
DEFAULT_SECTIONS = [(".text", 0x1000, 0x3b399ac), (".rdata", 0x3b3a000, 0x455f2b0), (".data", 0x4560000, 0x7e9d5e0),
                    ("_RDATA", 0x8067000, 0x8068be0)]
CODE_DIRS = ("mod", "world", "core", "common")
CODE_EXT = (".c", ".cc", ".cpp", ".h", ".hpp")
DEFAULT_EXCLUDE = ["*_test.*", "*_tests.*", "*_fuzz.*", "*/fake_*", "*fixture*", "*/tests/*", "*/build/*", "*/vendor/*",
                   "*/test_*"]
BASE_IDENTS = {"base", "image", "b", "imagebase", "image_base", "img", "imgbase", "exe", "module", "modbase", "mod_base",
               "gamebase", "game_base", "g_base", "g_image", "kimagebase"}
# camel-case words of a constant name that say it is not an address or an offset
NONADDR_ANY = {"mask", "hash", "magic", "seed", "port", "crc", "fnv", "key", "keys", "team"}
NONADDR_LAST = {"max", "min", "limit", "timeout", "ms", "sec", "secs", "seconds", "size", "bytes", "len", "length", "span",
                "chunk", "cap", "capacity", "version", "bits", "bit", "stride", "id", "ids", "value", "len", "budget"}
OFFSETISH = {"off", "offset", "field", "member"}
RVAISH_PREFIX = re.compile(r"^(?:k_?rva|rva_|rva)[A-Z_0-9]", re.I)
HOOKISH = re.compile(r"hook|detour|trampoline|\bpatch|\bsite\b|resume", re.I)
FAKE = re.compile(r"\bfake|Fake")   # fake-game scaffolding inside production files (fake->base+0x8000)
HOOK_NAME = re.compile(r"Hook|Site|Detour|Resume|Patch|Inline|Trampoline|Return", re.I)

HEX = re.compile(r"(?<![\w.])0[xX]([0-9a-fA-F]+)(?:[uUlL]{0,3})(?![\w.])")
IDENT = re.compile(r"[A-Za-z_]\w*")
NAMED = [re.compile(r"#\s*define\s+([A-Za-z_]\w*)\s*\(?\s*$"),
         re.compile(r"\b([A-Za-z_]\w*)\s*(?:\[[^\]]*\])?\s*:?=\s*\(?\s*$"),
         re.compile(r"[\"']([A-Za-z_]\w*)[\"']\s*:\s*$")]
TUPLE_ASSIGN = re.compile(r"^\s*((?:[A-Za-z_]\w*\s*,\s*)+[A-Za-z_]\w*)\s*=\s*((?:[^,=()\[\]{}]+,\s*)*)$")
BRACE_FIRST =re.compile(r"\b([A-Za-z_]\w*)\s*\{\s*$")
BRACE_LATER = re.compile(r"\b([A-Za-z_]\w*)\s*\{([^{}]*),\s*$")
BEFORE_BASE = re.compile(r"\b([A-Za-z_]\w*)\s*\+\s*\(?\s*$")
BEFORE_PLUS = re.compile(r"[\w\)\]]\s*\+\s*\(?\s*$")
BEFORE_INDEX = re.compile(r"[\w\)\]]\s*\[\s*$")
BEFORE_MASK = re.compile(r"(?:[&|^%~]|<<|>>)\s*$")
AFTER_MASK = re.compile(r"^\s*(?:<<|>>|&(?!&)|\|(?!\|)|\^)")
BEFORE_CMP = re.compile(r"(?:==|!=|<|>)\s*$")
TYPE_PLUS = re.compile(r"\b([A-Za-z_]\w*)\s*\+\s*0[xX]([0-9a-fA-F]+)")
TYPE_MEMBER = re.compile(r"\b([A-Za-z_]\w*)(?:::|\.)[A-Za-z_]")
CAMEL = re.compile(r"[A-Z]+(?=[A-Z][a-z]|\d|\b|_)|[A-Z]?[a-z]+|[A-Z]+|\d+")
GENERIC_WORD = re.compile(r"^[A-Z][a-z]+$")   # Entity, Player, Mission: types only when written as Type+0x.. / Type::


def load(name, fname):
    spec = importlib.util.spec_from_file_location(name, os.path.join(_HERE, fname))
    m = importlib.util.module_from_spec(spec)
    sys.modules[name] = m
    spec.loader.exec_module(m)
    return m


def words(name):
    return [w.lower() for w in CAMEL.findall(name.replace("_", " "))] or [name.lower()]


def norm_name(n):
    n = re.sub(r"^(?:k_?rva_?|rva_|k(?=[A-Z]))", "", n)
    return n.replace("_", "").lower()


def pe_sections(path):
    try:
        with open(path, "rb") as f:
            h = f.read(0x1000)
        pe = struct.unpack_from("<I", h, 0x3c)[0]
        n = struct.unpack_from("<H", h, pe + 6)[0]
        sh = pe + 24 + struct.unpack_from("<H", h, pe + 20)[0]
        out = []
        for i in range(n):
            nm, vs, va = struct.unpack_from("<8sII", h, sh + 40 * i)
            nm = nm.rstrip(b"\0").decode("ascii", "replace")
            if nm in (".text", ".rdata", ".data", "_RDATA"):
                out.append((nm, va, va + vs))
        return out or DEFAULT_SECTIONS
    except (OSError, struct.error):
        return DEFAULT_SECTIONS


# ---------------------------------------------------------------- resolution (code db + RTTI)
class Resolver:
    def __init__(self, codedb=None, rtti=None):
        self.notes = []
        self.code = load("redb_depth_code", "code.py")
        self.db = None
        path = codedb or self.code.DB
        if os.path.exists(path):
            try:
                self.db = self.code.Db(path)
            except (SystemExit, Exception) as e:
                self.notes.append("code db %s unreadable: %s" % (path, e))
        else:
            self.notes.append("no code db at %s: addresses unresolved (build it: kit/re/codedb.py, names.py)" % path)
        self.codedb_path = path if self.db else None
        self.atlas = None
        try:
            self.atlas = load("redb_atlas", "re.py").Atlas(rtti)
        except (SystemExit, Exception) as e:
            self.notes.append("no RTTI dump (%s): offsets untyped, no RTTI names (build it: kit/re/rtti_dump.py)"
                              % str(e).strip())
        if self.atlas:
            self.compounds = {n for n, t in self.atlas.types.items() if t["kind"] == "compound"}
        elif self.db and self.db.q("SELECT 1 FROM sqlite_master WHERE name='types'"):
            self.compounds = {r[0] for r in self.db.q("SELECT name FROM types WHERE kind='compound'")}
        else:
            self.compounds = set()
        self.line_types = {n for n in self.compounds if not GENERIC_WORD.match(n) and len(n) >= 5}
        self.sections = pe_sections(self.code.EXE)
        self.cache = {}

    def section(self, r):
        for n, s, e in self.sections:
            if s <= r < e:
                return n
        return None

    def in_image(self, r):
        return self.section(r) is not None

    def rva(self, r):
        """{section, where, name, type, strength}: strength strong (function or chunk start, call target, named, data
        that code references), weak (inside a function, unreferenced unnamed data), unknown (no database), none
        (outside the image sections)."""
        if r in self.cache:
            return self.cache[r]
        sec = self.section(r)
        out = {"section": sec, "where": None, "name": None, "type": None, "strength": "none" if sec is None else "unknown"}
        if sec and self.db:
            out.update(self._db_rva(r, sec))
        elif sec and self.atlas:
            out.update(self._atlas_rva(r))
        if out["name"] and not out["type"]:
            out["type"] = type_of_name(out["name"])
        self.cache[r] = out
        return out

    def _db_rva(self, r, sec):
        db = self.db
        q = db.q
        out = {}
        if sec == ".text":
            f = db.func(r)
            if not f:
                return {"where": "code (no function)", "strength": "weak"}
            root = f[7]
            out["where"] = "fn %x" % root if r == root else "fn %x+%#x" % (root, r - root)
            if db.has_names:
                row = q("SELECT name,type FROM names WHERE rva=? AND isdata=0", root)
                if row:
                    out["name"] = row[0][0] if r == root else "%s+%#x" % (row[0][0], r - root)
                    out["type"] = row[0][1]
            target = r == root or r == f[0] or q('SELECT 1 FROM calls WHERE "to"=? LIMIT 1', r)
            out["strength"] = "strong" if target else "weak"
            return out
        if db.has_names:
            row = q("SELECT rva,name,type,size FROM names WHERE isdata=1 AND rva<=? ORDER BY rva DESC LIMIT 1", r)
            if row and r < row[0][0] + max(row[0][3] or 0, 1):
                n = row[0][1] if r == row[0][0] else "%s+%#x" % (row[0][1], r - row[0][0])
                return {"where": "data", "name": n, "type": row[0][2], "strength": "strong"}
        refs = q("SELECT count(*) FROM refs WHERE target=?", r)[0][0] + q("SELECT count(*) FROM dptr WHERE target=?", r)[0][0]
        return {"where": "data, %d code refs" % refs if refs else "data, unreferenced", "strength": "strong" if refs else "weak"}

    def _atlas_rva(self, r):
        a = self.atlas
        labels = a.rev.get(r)
        if not labels:
            i = bisect_right(a.range_starts, r) - 1
            if i >= 0 and a.ranges[i][0] <= r < a.ranges[i][1]:
                s, e, lab = a.ranges[i]
                labels = [lab if r == s else "%s +%#x" % (lab, r - s)]
        if not labels:
            return {}
        lab = labels[0]
        m = re.search(r"\bof ([A-Za-z_]\w*)", lab)
        return {"where": "rtti", "name": lab, "type": m.group(1) if m else None, "strength": "strong"}

    def member(self, tname, off):
        if not self.atlas or tname not in self.atlas.types:
            return None
        try:
            return self.code.member_at(self.atlas, tname, off)
        except Exception:
            return None


def type_of_name(n):
    m = re.match(r"(?:RTTI|vtbl\??)<([^>]+)>", n)
    if m:
        return m.group(1)
    m = re.match(r"([A-Za-z_]\w*?)(?:::|_Exported|_sExported|\+0x[0-9a-f]+ vtable)", n)
    return m.group(1) if m else None


# ---------------------------------------------------------------- scanning
def split_c(line, in_block):
    """(code, comment, in_block) of one C/C++ line; string literals are blanked in the code part."""
    if not in_block and "/" not in line and '"' not in line and "'" not in line:
        return line, "", False
    code, com, i, n = [], [], 0, len(line)
    while i < n:
        if in_block:
            j = line.find("*/", i)
            if j < 0:
                com.append(line[i:]); i = n
            else:
                com.append(line[i:j]); i = j + 2; in_block = False
            continue
        c = line[i]
        if c in "\"'":
            j = i + 1
            while j < n and line[j] != c:
                j += 2 if line[j] == "\\" else 1
            code.append(c + " " * max(0, min(j, n) - i - 1) + c); i = j + 1
        elif line.startswith("//", i):
            com.append(line[i + 2:]); i = n
        elif line.startswith("/*", i):
            in_block = True; i += 2
        else:
            code.append(c); i += 1
    return "".join(code), " ".join(com), in_block


def split_py(line, in_doc):
    """(code, comment, in_doc) of one Python line; docstrings count as comments."""
    s = line
    if not in_doc and "#" not in s and '"' not in s and "'" not in s:
        return s, "", None
    for q in ('"""', "'''"):
        if in_doc == q:
            if q in s:
                return "", s, None
            return "", s, q
    for q in ('"""', "'''"):
        if q in s:
            k = s.index(q)
            rest = s[k + 3:]
            if q in rest:      # one-line docstring/string
                return s[:k], rest, None
            return s[:k], rest, q
    code, i, n = [], 0, len(s)
    while i < n:
        c = s[i]
        if c in "\"'":
            j = i + 1
            while j < n and s[j] != c:
                j += 2 if s[j] == "\\" else 1
            code.append(c + " " * max(0, min(j, n) - i - 1) + c); i = j + 1
        elif c == "#":
            return "".join(code), s[i + 1:], None
        else:
            code.append(c); i += 1
    return "".join(code), "", None


class Use:
    __slots__ = ("file", "line", "name", "ctx", "hook", "origin")

    def __init__(self, file, line, name, ctx, hook, origin):
        self.file, self.line, self.name, self.ctx, self.hook, self.origin = file, line, name, ctx, hook, origin


class Scanner:
    def __init__(self, res, mod, kit, state, exclude):
        self.res, self.mod, self.kit, self.state = res, Path(mod), Path(kit), Path(state) if state else None
        self.exclude = exclude
        self.rvas = {}          # rva -> [Use]
        self.offs = {}          # (type|None, off, file|None) -> [Use]
        self.ambiguous = []     # (reason, file, line, text)
        self.name_ctx = {}      # constant name -> {"base": n, "plus": n}
        self.pending = []       # small named constants waiting for the name-context pass
        self.big_named = []     # named values in the image range waiting for validation
        self.big_inline = []
        self.docs = {}          # doc unit -> {"rvas": set, "offs": set}
        self.files = {"code": [], "kit": [], "docs": []}

    # -- file lists
    def excluded(self, rel):
        return any(fnmatch.fnmatch("/" + rel, "*" + p if not p.startswith("*") else p) or fnmatch.fnmatch(rel, p)
                   for p in self.exclude)

    def code_files(self):
        out = []
        for d in CODE_DIRS:
            root = self.mod / d
            if not root.is_dir():
                continue
            for p in sorted(root.rglob("*")):
                if p.suffix in CODE_EXT and p.is_file():
                    rel = "%s" % p.relative_to(self.mod)
                    if not self.excluded(rel):
                        out.append((p, rel))
        return out

    def kit_files(self):
        out = []
        for p in sorted(self.kit.rglob("*.py")):
            rel = "kit/%s" % p.relative_to(self.kit)
            if "__pycache__" in rel or p.name == "depth.py" or self.excluded(rel):
                continue
            out.append((p, rel))
        return out

    def doc_files(self):
        out = []
        g = self.mod / "mod" / "game_offsets.md"
        if g.is_file():
            out.append((g, "mod/game_offsets.md"))
        for p in sorted((self.kit / "re").glob("findings-*.md")):
            out.append((p, "kit/re/%s" % p.name))
        if self.state and self.state.is_dir():
            for p in sorted(self.state.glob("*.md")):
                out.append((p, "re/%s" % p.name))
        return out

    # -- scanning
    def run(self):
        for p, rel in self.code_files():
            self.files["code"].append(rel)
            self.scan_code(p, rel, split_c)
        for p, rel in self.kit_files():
            self.files["kit"].append(rel)
            self.scan_code(p, rel, split_py)
        self.finish_pending()
        for p, rel in self.doc_files():
            self.files["docs"].append(rel)
            self.scan_doc(p, rel)

    def scan_code(self, path, rel, splitter):
        try:
            text = path.read_text(errors="replace")
        except OSError:
            return
        state = False if splitter is split_c else None
        prev_comment = ""    # a comment-only line names the type of the line below it
        for ln, line in enumerate(text.splitlines(), 1):
            code, com, state = splitter(line, state)
            self.note_name_ctx(code)
            if "0x" in code or "0X" in code:
                self.scan_line(rel, ln, code, com, prev_comment)
            prev_comment = com if com and not code.strip() else ""

    def note_name_ctx(self, code):
        if "+" not in code:
            return
        for m in re.finditer(r"\b([A-Za-z_]\w*)\s*\+\s*\(?\s*([A-Za-z_]\w*)\b", code):
            a, b = m.group(1), m.group(2)
            d = self.name_ctx.setdefault(b, {"base": 0, "plus": 0})
            d["base" if a.lower() in BASE_IDENTS else "plus"] += 1

    def line_types(self, full):
        """explicit {off: Type} from Type+0xOFF, and the RTTI types named in the line (not generic words)."""
        res = self.res
        explicit = {}
        for m in TYPE_PLUS.finditer(full):
            if m.group(1) in res.compounds:
                explicit[int(m.group(2), 16)] = m.group(1)
        named = set()
        for m in TYPE_MEMBER.finditer(full):
            if m.group(1) in res.compounds:
                named.add(m.group(1))
        for t in IDENT.findall(full):
            if t in res.line_types:
                named.add(t)
        return explicit, named

    def scan_line(self, rel, ln, code, com, prev_comment):
        res = self.res
        if FAKE.search(code):
            return
        full = code + " " + com + " " + prev_comment
        hook_line = bool(HOOKISH.search(code + " " + com))
        lits = []
        for m in HEX.finditer(code):
            v = int(m.group(1), 16)
            before, after = code[:m.start()], code[m.end():]
            name = None
            mt = TUPLE_ASSIGN.match(before)
            if mt:     # Python: A, B = 0x.., 0x..
                names = [x.strip() for x in mt.group(1).split(",")]
                k = mt.group(2).count(",")
                name = names[k] if k < len(names) else None
            for rx in NAMED if not mt else ():
                mm = rx.search(before)
                if mm:
                    name = mm.group(1); break
            if not name:
                mm = BRACE_FIRST.search(before)
                if mm:
                    name = mm.group(1) + "[0]"
                else:
                    mm = BRACE_LATER.search(before)
                    if mm and "(" not in mm.group(2):
                        name = "%s[%d]" % (mm.group(1), mm.group(2).count(",") + 1)
            ctx = "other"
            mb = BEFORE_BASE.search(before)
            if mb and mb.group(1).lower() in BASE_IDENTS:
                ctx = "base"
            elif BEFORE_PLUS.search(before):
                ctx = "plus"
            elif BEFORE_INDEX.search(before):
                ctx = "index"
            elif BEFORE_MASK.search(before) or AFTER_MASK.search(after):
                ctx = "mask"
            elif BEFORE_CMP.search(before):
                ctx = "cmp"
            lits.append((v, name, ctx))
        line_has_rva = False
        offs, bigs = [], []
        for v, name, ctx in lits:
            hook = hook_line or bool(name and HOOK_NAME.search(name))
            if BASE + 0x1000 <= v < BASE + 0x10000000:
                self.add_rva(v - BASE, Use(rel, ln, name, "abs", hook, "code")); line_has_rva = True
                continue
            if ctx == "base" and v >= RVA_MIN:
                self.add_rva(v, Use(rel, ln, name, "base", hook, "code")); line_has_rva = True
                continue
            if name:
                bare = name.split("[")[0]
                ws = words(bare)
                if RVAISH_PREFIX.match(bare) and v >= 0x1000:
                    self.add_rva(v, Use(rel, ln, name, "named rva", hook, "code")); line_has_rva = True
                    continue
                if NONADDR_ANY.intersection(ws) or ws[-1] in NONADDR_LAST:
                    continue
                if v >= RVA_MIN:
                    if res.in_image(v):
                        self.big_named.append((v, Use(rel, ln, name, "named", hook, "code"), code.strip()))
                        line_has_rva = True; bigs.append(v)
                    continue
                offs.append((v, name, ctx, bool(OFFSETISH.intersection(ws))))
                continue
            if ctx == "mask" or v < 1:
                continue
            if v >= RVA_MIN:
                if res.in_image(v):
                    self.big_inline.append((v, Use(rel, ln, None, ctx, hook, "code"), code.strip()))
                    line_has_rva = True; bigs.append(v)
                continue
            if ctx in ("plus", "index"):
                offs.append((v, None, ctx, True))
        if not offs:
            return
        explicit, named_types = self.line_types(full)
        for v in bigs:     # a descriptor or vtable on the line names the type of its offsets
            r = res.rva(v)
            if r["type"] and r["strength"] == "strong" and r["type"] in res.compounds and r["where"] in ("data", "rtti"):
                named_types.add(r["type"])
        for v, name, ctx, offsetish in offs:
            # Type+0xOFF in the line binds the type; a type merely named on the line (or by a descriptor/vtable there)
            # is taken only when RTTI has a member at the offset, else the offset stays untyped and is reported
            typ, why = explicit.get(v), "explicit"
            if not typ and named_types:
                cands = sorted(named_types)
                hits = [t for t in cands if res.member(t, v)]
                if len(hits) == 1:
                    typ, why = hits[0], "type named on the line, member verified"
                elif len(hits) > 1:
                    self.ambiguous.append(("offset with several RTTI types on the line (%s)" % ", ".join(hits[:4]),
                                           rel, ln, "%#x" % v))
                elif name or ctx in ("plus", "index"):
                    self.ambiguous.append(("offset not a member of the type(s) on the line (%s; runtime-only field or "
                                           "another object)" % ", ".join(cands[:3]), rel, ln, "%s%#x" % (
                                               name + "=" if name else "+", v)))
            u = Use(rel, ln, name, ctx if not typ else "%s (%s)" % (ctx, why), False, "code")
            if name and not typ:
                self.pending.append((v, u, offsetish, line_has_rva or bool(named_types), code.strip()))
                continue
            self.add_off(typ, v, u)

    def add_rva(self, r, use):
        self.rvas.setdefault(r, []).append(use)

    def add_off(self, typ, v, use):
        key = (typ, v, None) if typ else (None, v, feature_of(use.file))
        self.offs.setdefault(key, []).append(use)

    def finish_pending(self):
        """Second pass over the values that need the whole scan or the database to classify. A value in the image range
        that the database does not confirm (mid-function, unreferenced data): at or above LOW_CODE inside .text it is
        kept as a weak address (patch and hook sites sit mid-function); below LOW_CODE after `ptr+` or under a name it is
        a large member offset (the managers are megabytes: DSBaggage2Manager is 0x46e0e0 bytes); round numbers and
        unreferenced data stay ambiguous."""
        res = self.res
        for v, u, text in self.big_named:
            r = res.rva(v)
            ctx = self.name_ctx.get(u.name.split("[")[0], {})
            if r["strength"] in ("strong", "unknown") or HOOK_NAME.search(u.name) or ctx.get("base"):
                self.add_rva(v, u)
            elif round_number(v):
                self.ambiguous.append(("round number in the image range", u.file, u.line, "%s=%#x" % (u.name, v)))
            elif r["section"] == ".text" and v >= LOW_CODE:
                self.add_rva(v, u)
            elif v < LOW_CODE:
                u.ctx = "named large offset"
                self.add_off(None, v, u)
            else:
                self.ambiguous.append(("named value in the image range that resolves to nothing (%s)" % (r["where"] or "?"),
                                       u.file, u.line, "%s=%#x" % (u.name, v)))
        for v, u, text in self.big_inline:
            r = res.rva(v)
            if r["strength"] == "strong" or (r["strength"] == "unknown" and u.ctx in ("other", "cmp")):
                self.add_rva(v, u)
            elif round_number(v):
                self.ambiguous.append(("round number in the image range", u.file, u.line, "%#x" % v))
            elif r["section"] == ".text" and v >= LOW_CODE and u.ctx != "plus":
                self.add_rva(v, u)
            elif u.ctx in ("plus", "index") and v < LOW_CODE:
                u.ctx = "large offset after ptr+"
                self.add_off(None, v, u)
            else:
                self.ambiguous.append(("inline value in the image range that resolves to nothing (%s)" % (r["where"] or "?"),
                                       u.file, u.line, "%#x" % v))
        game_files = {u.file for uses in self.rvas.values() for u in uses}
        for v, u, offsetish, game_line, text in self.pending:
            ctx = self.name_ctx.get(u.name.split("[")[0], {})
            if offsetish or ctx.get("plus") or game_line:
                self.add_off(None, v, u)
            elif round_number(v) and v >= 0xff:
                self.ambiguous.append(("small round constant", u.file, u.line, "%s=%#x" % (u.name, v)))
            elif u.file in game_files:
                u.ctx = "named, file uses game addresses"
                self.add_off(None, v, u)
            else:
                self.ambiguous.append(("small named constant in a file without game addresses", u.file, u.line,
                                       "%s=%#x" % (u.name, v)))

    def scan_doc(self, path, rel):
        try:
            text = path.read_text(errors="replace")
        except OSError:
            return
        unit = rel
        res = self.res
        sectioned = rel.endswith("game_offsets.md")
        for line in text.splitlines():
            if sectioned and line.startswith("## "):
                unit = "%s#%s" % (rel, line[3:].strip())
                continue
            if "0x" not in line:
                continue
            d = self.docs.setdefault(unit, {"rvas": set(), "offs": set()})
            for m in HEX.finditer(line):
                v = int(m.group(1), 16)
                if BASE + 0x1000 <= v < BASE + 0x10000000:
                    v -= BASE
                elif v < RVA_MIN:
                    continue
                r = res.rva(v)
                if r["strength"] in ("strong", "unknown"):
                    d["rvas"].add(v)
            for m in TYPE_PLUS.finditer(line):
                if m.group(1) in res.compounds:
                    d["offs"].add((m.group(1), int(m.group(2), 16)))


def round_number(v):
    """A power of two or an all-ones mask (0x100000, 0xffffff): a size or a mask far more often than an address."""
    return v & (v - 1) == 0 or (v + 1) & v == 0


def feature_of(rel):
    p = rel.rsplit(".", 1)[0]
    return p


# ---------------------------------------------------------------- grouping
def globs_rx(globs):
    return re.compile("|".join("(?:%s)" % fnmatch.translate(g) for g in globs) if globs else r"(?!x)x")


class Subsystems:
    def __init__(self, path):
        with open(path) as f:
            j = json.load(f)
        self.exclude = j.get("exclude", DEFAULT_EXCLUDE)
        self.order = []
        self.cfg = {}
        for name, c in j["subsystems"].items():
            self.order.append(name)
            self.cfg[name] = {
                "title": c.get("title", name),
                "types": [re.compile(p) for p in c.get("types", [])],
                "functions": [re.compile(p, re.I) for p in c.get("functions", [])],
                "sources": c.get("sources", []),
                "sources_rx": globs_rx(c.get("sources", [])),
                "findings": c.get("findings", []),
                "findings_rx": globs_rx(c.get("findings", [])),
                "keywords": [re.compile(p, re.I) for p in c.get("keywords", [])],
                "map": c.get("map", "subsystem-%s.md" % name),
            }
        self.fallback = j.get("fallback", self.order[-1])

    def score(self, name, types, fnames, files, docs):
        c = self.cfg[name]
        s = 0
        if any(p.search(t) for p in c["types"] for t in types if t):
            s += 4
        if any(p.search(n) for p in c["functions"] for n in fnames if n):
            s += 2
        hit = sum(1 for f in files if c["sources_rx"].match(f))
        if hit:
            s += 1 + (hit * 2 > len(files))
        if any(c["findings_rx"].match(d.split("#")[0].rsplit("/", 1)[-1]) for d in docs):
            s += 1
        # a game_offsets.md section (unit 'mod/game_offsets.md#Title') whose title matches a function pattern
        if any(p.search(d.split("#", 1)[1]) for p in c["functions"] for d in docs if "#" in d):
            s += 1
        return s

    def assign(self, types, fnames, files, docs=()):
        best, bs = self.fallback, 0
        for n in self.order:
            s = self.score(n, types, fnames, files, docs)
            if s > bs:
                best, bs = n, s
        return best


def build(args):
    t0 = time.time()
    res = Resolver(args.codedb, args.rtti)
    subs = Subsystems(args.subsystems)
    state = args.state or (os.path.dirname(res.codedb_path or res.code.DB))
    sc = Scanner(res, args.mod, args.kit, state, subs.exclude)
    sc.run()
    # doc mentions per item
    rva_docs, off_docs = {}, {}
    for unit, d in sc.docs.items():
        for r in d["rvas"]:
            rva_docs.setdefault(r, set()).add(unit)
        for k in d["offs"]:
            off_docs.setdefault(k, set()).add(unit)
    items = []
    for r, uses in sc.rvas.items():
        info = res.rva(r)
        names = sorted({u.name for u in uses if u.name})
        files = sorted({u.file for u in uses})
        docs = sorted(rva_docs.get(r, ()))
        sub = subs.assign([info["type"]], names + [info["name"]], files, docs)
        items.append({"kind": "rva", "rva": r, "resolved": info, "names": names, "files": files, "docs": docs,
                      "hook": any(u.hook for u in uses) and info["section"] == ".text", "subsystem": sub,
                      "uses": [[u.file, u.line, u.name, u.ctx] for u in uses]})
    code_rvas = set(sc.rvas)
    for r, units in rva_docs.items():
        if r in code_rvas:
            continue
        info = res.rva(r)
        docs = sorted(units)
        sub = subs.assign([info["type"]], [info["name"]], [], docs)
        items.append({"kind": "rva", "rva": r, "resolved": info, "names": [], "files": [], "docs": docs, "hook": False,
                      "subsystem": sub, "uses": [], "doc_only": True})
    for (typ, v, feat), uses in sc.offs.items():
        names = sorted({u.name for u in uses if u.name})
        files = sorted({u.file for u in uses})
        member = res.member(typ, v) if typ else None
        docs = sorted(off_docs.get((typ, v), ())) if typ else []
        sub = subs.assign([typ], names, files, docs)
        items.append({"kind": "off", "type": typ, "off": v, "member": member, "names": names, "files": files, "docs": docs,
                      "subsystem": sub, "uses": [[u.file, u.line, u.name, u.ctx] for u in uses]})
    dups = duplicates(items, sc)
    # findings files per subsystem (globs) and doc units mentioning its items
    findings_all = [d for d in sc.files["docs"] if not d.endswith("game_offsets.md")]
    out = {"meta": {"mod": str(args.mod), "kit": str(args.kit), "state": state, "codedb": res.codedb_path,
                    "rtti": str(res.atlas.db) if res.atlas else None, "notes": res.notes,
                    "files": {k: len(v) for k, v in sc.files.items()}, "seconds": None},
           "subsystems": {}, "ambiguous": [list(a) for a in sc.ambiguous]}
    for n in subs.order:
        mine = [i for i in items if i["subsystem"] == n]
        c = subs.cfg[n]
        src, kit = {}, {}
        for i in mine:
            for f in i["files"]:
                (kit if f.startswith("kit/") else src)[f] = (kit if f.startswith("kit/") else src).get(f, 0) + 1
        mentions = {}
        for i in mine:
            for d in i["docs"]:
                mentions[d] = mentions.get(d, 0) + 1
        findings = [d for d in findings_all if c["findings_rx"].match(d.rsplit("/", 1)[-1])
                    and not d.rsplit("/", 1)[-1].startswith("subsystem-")]
        feats = sorted({feature_of(f) for f in src})
        state_dir = Path(state) if state else None
        mapped = bool(state_dir and (state_dir / c["map"]).is_file())
        out["subsystems"][n] = {
            "title": c["title"],
            "addresses": sum(1 for i in mine if i["kind"] == "rva" and not i.get("doc_only")),
            "doc_only_addresses": sum(1 for i in mine if i.get("doc_only")),
            "offsets": sum(1 for i in mine if i["kind"] == "off"),
            "typed_offsets": sum(1 for i in mine if i["kind"] == "off" and i["type"]),
            "hooks": sum(1 for i in mine if i.get("hook")),
            "sources": dict(sorted(src.items(), key=lambda kv: (-kv[1], kv[0]))),
            "features": feats,
            "kit_tools": dict(sorted(kit.items(), key=lambda kv: (-kv[1], kv[0]))),
            "findings": findings,
            "mentioned_in": dict(sorted(mentions.items(), key=lambda kv: (-kv[1], kv[0]))),
            "duplicates": [d for d in dups if d["subsystem"] == n],
            "map": c["map"], "map_state": "full" if mapped else "partial" if findings else "none",
            "items": sorted(mine, key=lambda i: (i["kind"], i.get("rva", 0), i.get("type") or "", i.get("off", 0))),
        }
    out["meta"]["seconds"] = round(time.time() - t0, 2)
    out["_subs"] = subs
    return out


def duplicates(items, sc):
    """Rediscovery: one address or typed offset hard-coded in two or more files, or under two names; an untyped named
    offset (same name and value) defined in two or more files."""
    out = []
    for i in items:
        if i.get("doc_only"):
            continue
        if i["kind"] == "rva" or i["type"]:
            norm = sorted({norm_name(n.split("[")[0]) for n in i["names"]})
            modf = [f for f in i["files"] if not f.startswith("kit/")]
            modn = {norm_name(u[2].split("[")[0]) for u in i["uses"] if u[2] and not u[0].startswith("kit/")}
            why = []
            if len(i["files"]) >= 2:
                why.append("%d files" % len(i["files"]))
            if len(norm) >= 2:
                why.append("%d names" % len(norm))
            if why:
                key = "%#x" % i["rva"] if i["kind"] == "rva" else "%s+%#x" % (i["type"], i["off"])
                out.append({"what": key, "why": ", ".join(why), "names": i["names"], "subsystem": i["subsystem"],
                            "scope": "mod" if len(modf) >= 2 or len(modn) >= 2 else "kit",
                            "places": sorted({"%s:%d" % (u[0], u[1]) for u in i["uses"]})[:12]})
    seen = {}
    for i in items:
        if i["kind"] == "off" and not i["type"]:
            for u in i["uses"]:
                if u[2]:
                    seen.setdefault((norm_name(u[2]), i["off"]), []).append((u, i["subsystem"]))
    for (n, v), lst in sorted(seen.items()):
        files = sorted({u[0] for u, s in lst})
        if len(files) >= 2:
            out.append({"what": "%s=%#x" % (lst[0][0][2], v), "why": "%d files (untyped)" % len(files),
                        "names": sorted({u[2] for u, s in lst}), "subsystem": lst[0][1],
                        "scope": "mod" if sum(1 for f in files if not f.startswith("kit/")) >= 2 else "kit",
                        "places": sorted({"%s:%d" % (u[0], u[1]) for u, s in lst})[:12]})
    return out


# ---------------------------------------------------------------- score
def upcoming(subs, backlog, vision):
    texts = []
    if backlog and os.path.exists(backlog):
        try:
            with open(backlog) as f:
                feats = json.load(f).get("features", {})
            for k, v in feats.items():
                t = " ".join([k.replace("-", " ")] + [str(v.get(x, "")) for x in ("why", "missing", "setup")])
                texts.append(("backlog", k, t))
        except (OSError, ValueError):
            pass
    if vision and os.path.exists(vision):
        with open(vision) as f:
            for ln, line in enumerate(f, 1):
                s = line.strip()
                if s and not s.startswith("#"):
                    texts.append(("vision", "ROADMAP.md:%d" % ln, s))
    out = {}
    for n in subs.order:
        kws = subs.cfg[n]["keywords"]
        hit = [(src, k) for src, k, t in texts if any(p.search(t) for p in kws)]
        out[n] = {"backlog": [k for s, k in hit if s == "backlog"], "vision": [k for s, k in hit if s == "vision"]}
    return out


def score_rows(inv, args):
    subs = inv["_subs"]
    up = upcoming(subs, args.backlog, args.vision)
    rows = []
    for n, s in inv["subsystems"].items():
        feats, hooks, finds = len(s["features"]), s["hooks"], len(s["findings"])
        dups = len(s["duplicates"])
        mod_dups = sum(1 for d in s["duplicates"] if d["scope"] == "mod")
        extra = max(0, finds - 1)
        u = up[n]
        rows.append({"subsystem": n, "title": s["title"], "touch": feats + hooks + finds, "features": feats, "hooks": hooks,
                     "findings": finds, "rediscovery": dups + extra, "duplicates": dups, "mod_duplicates": mod_dups,
                     "kit_duplicates": dups - mod_dups, "extra_findings": extra,
                     "upcoming": len(u["backlog"]) + len(u["vision"]), "backlog": len(u["backlog"]),
                     "vision": len(u["vision"]), "backlog_items": u["backlog"], "map_state": s["map_state"],
                     "map": s["map"], "addresses": s["addresses"], "offsets": s["offsets"], "seam_potential": ""})
    rows.sort(key=lambda r: (-r["touch"], -r["upcoming"], r["subsystem"]))
    return rows


# ---------------------------------------------------------------- output
def fmt_rva_item(i):
    r = i["resolved"]
    desc = r["name"] or r["where"] or ("outside the image" if r["section"] is None else "unresolved")
    if r["name"] and r["where"] and r["where"].startswith("fn ") and "+" in (r["where"] or "") and "+" not in r["name"]:
        desc += " (%s)" % r["where"]
    names = ",".join(i["names"])
    first = i["uses"][0] if i["uses"] else None
    where = "%s:%d" % (first[0], first[1]) if first else (i["docs"][0] if i["docs"] else "")
    more = len({(u[0], u[1]) for u in i["uses"]}) - 1
    return "  %8x  %-50s %s%s %s%s" % (i["rva"], desc[:50], "[%s] " % names if names else "", where,
                                        "+%d" % more if more > 0 else "", " HOOK" if i.get("hook") else "")


def print_inventory(inv, summary=False, only=None, verbose=False):
    m = inv["meta"]
    print("RE depth inventory: mod %s, kit %s" % (m["mod"], m["kit"]))
    print("  scanned %d source files, %d kit scripts, %d docs; code db %s; rtti %s; %.1f s" % (
        m["files"]["code"], m["files"]["kit"], m["files"]["docs"], m["codedb"] or "ABSENT", m["rtti"] or "ABSENT",
        m["seconds"]))
    for n in m["notes"]:
        print("  note: " + n)
    tot_a = sum(s["addresses"] for s in inv["subsystems"].values())
    tot_o = sum(s["offsets"] for s in inv["subsystems"].values())
    tot_t = sum(s["typed_offsets"] for s in inv["subsystems"].values())
    print("  %d addresses, %d offsets (%d typed), %d ambiguous (end of the output)" % (tot_a, tot_o, tot_t, len(inv["ambiguous"])))
    for n, s in inv["subsystems"].items():
        if only and n != only:
            continue
        print("\n== %s (%s): %d addresses (%d hook sites), %d offsets (%d typed), %d doc-only addresses; map %s" % (
            n, s["title"], s["addresses"], s["hooks"], s["offsets"], s["typed_offsets"], s["doc_only_addresses"],
            s["map_state"]))
        if s["sources"]:
            print("  sources (%d, %d features): %s" % (len(s["sources"]), len(s["features"]), ", ".join(
                "%s %d" % kv for kv in list(s["sources"].items())[:12]) + (" ..." if len(s["sources"]) > 12 else "")))
        if s["kit_tools"]:
            print("  kit tools (%d): %s" % (len(s["kit_tools"]), ", ".join(
                "%s %d" % kv for kv in list(s["kit_tools"].items())[:10]) + (" ..." if len(s["kit_tools"]) > 10 else "")))
        print("  findings files (%d): %s" % (len(s["findings"]), ", ".join(s["findings"]) or "-"))
        if s["mentioned_in"]:
            print("  mentioned in: %s" % "; ".join("%s (%d)" % kv for kv in list(s["mentioned_in"].items())[:6])
                  + (" ..." if len(s["mentioned_in"]) > 6 else ""))
        if s["duplicates"]:
            print("  duplicates (%d):" % len(s["duplicates"]))
            for d in s["duplicates"][: None if verbose or only else 15]:
                print("    %s%s [%s] %s: %s" % ("" if d["scope"] == "mod" else "(kit) ", d["what"],
                                             ",".join(d["names"]) or "inline", d["why"], " ".join(d["places"][:6])))
            if not (verbose or only) and len(s["duplicates"]) > 15:
                print("    ... %d more (-v or --subsystem %s)" % (len(s["duplicates"]) - 15, n))
        if summary:
            continue
        rv = [i for i in s["items"] if i["kind"] == "rva" and not i.get("doc_only")]
        if rv:
            print("  addresses:")
            for i in rv:
                print(fmt_rva_item(i))
        typed = [i for i in s["items"] if i["kind"] == "off" and i["type"]]
        if typed:
            print("  typed offsets:")
            for i in typed:
                u = i["uses"][0]
                print("    %s+%#x = %s %s%s:%d%s  (%s)" % (i["type"], i["off"], i["member"] or "(no RTTI member)",
                                                        "[%s] " % ",".join(i["names"]) if i["names"] else "", u[0], u[1],
                                                        " +%d" % (len(i["uses"]) - 1) if len(i["uses"]) > 1 else "",
                                                        u[3]))
        untyped = {}
        for i in s["items"]:
            if i["kind"] == "off" and not i["type"]:
                for f in i["files"]:
                    untyped.setdefault(f, set()).add(i["off"])
        if untyped:
            print("  untyped offsets by file:")
            for f, offs in sorted(untyped.items()):
                o = sorted(offs)
                print("    %s: %s%s" % (f, " ".join("%#x" % x for x in o[:24]), " ... (%d)" % len(o) if len(o) > 24 else ""))
    if only:
        return
    print("\n== ambiguous (%d): not counted above; fix the source context or extend depth.py" % len(inv["ambiguous"]))
    by = {}
    for reason, f, ln, what in inv["ambiguous"]:
        key, _, detail = reason.partition(" (")
        by.setdefault(key, []).append("%s:%d %s%s" % (f, ln, what, "  (" + detail if detail else ""))
    for k, lst in sorted(by.items(), key=lambda kv: -len(kv[1])):
        print("  %s: %d" % (k, len(lst)))
        for x in lst[: None if verbose else 6]:
            print("    " + x)


def print_score(rows):
    print("Draft depth scores (correct them, fill seam potential, pick 1-2 with high touch x upcoming and no full map)")
    print("%-14s %5s %-15s %5s %-15s %5s %-11s %-8s %s" % ("subsystem", "touch", "(feat hk find)", "redis",
                                                         "(mod kit fnd+)", "upcom", "(bklg vis)", "map", "seam potential"))
    for r in rows:
        print("%-14s %5d %-15s %5d %-15s %5d %-11s %-8s %s" % (
            r["subsystem"], r["touch"], "(%d %d %d)" % (r["features"], r["hooks"], r["findings"]), r["rediscovery"],
            "(%d %d %d)" % (r["mod_duplicates"], r["kit_duplicates"], r["extra_findings"]), r["upcoming"],
            "(%d %d)" % (r["backlog"], r["vision"]), r["map_state"], "____"))
    print("\ntouch = mod feature modules using the subsystem's addresses/offsets + hook sites + findings files;"
          " rediscovery = duplicates (hard-coded in 2+ mod files or under 2 names / only in kit scripts) + findings"
          " files beyond the first; upcoming = kit backlog features + ROADMAP.md lines matching its keywords"
          " (subsystems.json); map = full when <state>/re/<map> exists, partial with findings files."
          " Details: depth.py inventory --subsystem NAME")


def jsonable(inv):
    return {k: v for k, v in inv.items() if not k.startswith("_")}


def main(argv=None):
    ap = argparse.ArgumentParser(prog="depth.py", description=__doc__.split("\n\n")[0],
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("cmd", choices=["inventory", "score"])
    ap.add_argument("--mod", default=None)
    ap.add_argument("--kit", default=str(KIT))
    ap.add_argument("--state", default=None)
    ap.add_argument("--codedb", default=None)
    ap.add_argument("--rtti", default=None)
    ap.add_argument("--subsystems", default=str(SUBSYSTEMS))
    ap.add_argument("--backlog", default=None)
    ap.add_argument("--vision", default=None)
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--summary", action="store_true", help="inventory: per-subsystem summary only, no item lists")
    ap.add_argument("--subsystem", default=None, help="inventory: only this subsystem, every duplicate")
    ap.add_argument("-v", "--verbose", action="store_true", help="inventory: every duplicate and ambiguous entry")
    a = ap.parse_args(argv)
    a.mod = a.mod or _default_mod()
    a.backlog = a.backlog or os.path.join(a.kit, "backlog.json")
    a.vision = a.vision or os.path.join(a.mod, "docs", "ROADMAP.md")
    inv = build(a)
    if a.subsystem and a.subsystem not in inv["subsystems"]:
        sys.exit("no subsystem %r (have: %s)" % (a.subsystem, ", ".join(inv["subsystems"])))
    if a.cmd == "inventory":
        if a.json:
            j = jsonable(inv)
            if a.subsystem:
                j["subsystems"] = {a.subsystem: j["subsystems"][a.subsystem]}
            json.dump(j, sys.stdout, indent=1, default=sorted)
            print()
        else:
            print_inventory(inv, a.summary, a.subsystem, a.verbose)
    else:
        rows = score_rows(inv, a)
        if a.json:
            json.dump({"meta": inv["meta"], "rows": rows}, sys.stdout, indent=1)
            print()
        else:
            print_score(rows)
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except BrokenPipeError:     # `depth.py inventory | head`
        os.dup2(os.open(os.devnull, os.O_WRONLY), sys.stdout.fileno())
        sys.exit(0)
