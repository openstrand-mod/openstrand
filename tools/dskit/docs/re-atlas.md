# dskit: RE atlas: code database, RTTI, names, depth

For mod developers: the static research tools on `ds.exe` (code database, reflection data, names, depth review). Paths are relative to `tools/dskit`. Part of the dskit documentation (index: [README](../README.md)). Code comments that say README "<section name>" mean the section of that name here or in the README.

## RE atlas: code database (2026-11-29)

A precomputed static database of the pinned `ds.exe` (all addresses are hex RVAs, 0x optional). It replaces re-scanning the
60 MB exe per question (`xref.c`) and objdump by hand (`dis.sh`). Static only; the game is never started.

Regenerate (once per pinned build; about 18 s including the exe copy, one CPU, under 1 GB; then `names.py`, 2 s):
`python3 kit/re/codedb.py [IMAGE] [--db OUT]`. It copies the exe off `/mnt/c` first, builds Capstone (x86, static, from the
PyPI source tarball) and `kit/re/codedb.c` into `<state>/re/tools/` on first use, and writes
`<state>/re/code.sqlite` (local, not committed; about 235 MB, 270 MB with the names). The file is built under a
`.tmp` name and renamed over the old one only when complete, so readers never see a half-built database; to keep the old one until
`names.py` has run too, build to another name (`--db code.new.sqlite`, `names.py --db code.new.sqlite`) and `mv` it over.
`--frame` also records rsp/rbp-based operands in `mem` (off by default). `--rebuild-tool` rebuilds the C tool. `CODEDB=path`
points the queries elsewhere, `DS_EXE` the exe `dis` reads.

Query (`python3 kit/re/code.py CMD ...`, every query 25 to 50 ms, `dis` 0.5 s; `-n N` limits rows, 0 = all):

| Command | Answers |
|---|---|
| `func RVA` | the function (or chunk) containing RVA: bounds, root, chunks, unwind data, caller/callee/vtable-slot counts |
| `callers RVA` | direct call and tail-jmp sites to RVA, plus data pointers (vtable slots) |
| `callees RVA` | calls and tail jumps made by the function containing RVA |
| `refs RVA [N]` | rip-relative operands (lea/mov/cmp/call/jmp/other, size, write) and data pointers hitting RVA (or the N bytes from it) |
| `str SUBSTR` | ASCII and UTF-16 strings (min 4) and the functions referencing them |
| `vslot DISP` | `call/jmp [reg+DISP]` sites ("who calls vtable slot 0x58"); rsp/rbp bases hidden, `--all` shows them |
| `vtable RVA` | the vtable containing RVA: slots with their functions, code that references it |
| `disp OFF [--write\|--read\|--lea] [--base REG] [--func RVA] [--types]` | every memory operand `[base+index*scale+OFF]` with that displacement: who reads or writes a member at OFF (instruction, access size, base register, function with name). `--types` adds the RTTI classes that have a member covering OFF (`re.py field-at` over all classes, grouped by declaring class, most specific first). Frame slots (rsp/rbp) and calls/jumps through memory (`vslot`) are not in the table |
| `dis RVA [END]` | (a START inside an instruction snaps to the next boundary, decoded from the start of its code chunk, and says so) the containing function through objdump, annotated with strings, vtables and call RVAs; a function with chunks prints all of them in address order with `; chunk i/N` headers (`--chunk`: only the one holding RVA); `jmp` sites of switches are marked |
| `vcall GLOBAL SLOT [--direct] [--loose]` | call sites that load a global (`mov reg,[rip+GLOBAL]`), read its vtable (`mov v,[reg]`) and `call [v+SLOT]`, e.g. `vcall 7bc4e70 40`. Method: the `refs` and `icalls` tables pick the functions that both load the global and call `[reg+SLOT]`, then objdump of the part between the first load and the last such call, replayed with a straight-line register tracker (register copies followed, volatile registers die at a call, jumps ignored and no state merge at joins). Misses: the object loaded in another function, kept in a field or passed in; a vtable read through another path. `--direct`: the global itself holds the vtable; `--loose`: also list the table-only candidates (a call after a load, flow not confirmed). It is not a scan of the decompiled C |
| `jtab RVA` | switch jump tables: RVA is the `jmp reg` site, the table address or a function; cases grouped by target (`case 1 23`, `case 5-8`) |
| `path FROM TO` | shortest call path (calls and tail jumps) between the containing functions, depth 6 |
| `imm VALUE` | instructions using a large immediate (hash, magic number; at least 0x10000, cmp/mov/test/and/or/xor/add/sub/imul/push) |
| `info` | build meta and row counts |

What is in it (build 13300582): 155,834 `.pdata` entries (78,199 functions and 77,635 chained chunks, a chunk belongs to its
root function) plus 91,996 code chunks without `.pdata` (leaf functions, found by int3 padding and split at call targets; the
biggest are 0.4 MB with no padding, so treat gap bounds as approximate); 12.9 M instructions; 614 k direct calls/tail jmps; 833 k
rip-relative refs; 65 k indirect calls; 171 k large immediates; 85 k strings with 51 k code references; 347 k data pointers to
functions or strings; 18 k vtables (runs of at least 2 pointers to function starts, 249 k slots). Added 2026-11-29: 1.81 M `mem` rows
(`from_insn, from_func, disp, base, idx, scale, size, kind`; base/idx 0..15 = rax..r15; kind read/write/lea/read+write; nonzero
displacement, no rip, no segment, no call/jmp, no rsp/rbp unless `--frame`; index on disp) and 36.8 k `jtab` rows. Not recorded:
register-indirect targets (`call rax`), jcc inside a function, immediates below 0x10000, nop operands.

Jump tables (`jtab(jmp_insn, from_func, tbl, idx, caseval, target, kind, tbl2)`): found at each `jmp reg` from the previous 24
instructions: MSVC `mov r32,[B+I*4+T]; add r64,B; jmp r64` (T = table of 32-bit RVAs, B = image base), clang `lea Rt,[rip+T];
movsxd r64,[Rt+I*4]; add; jmp` (offsets from T), either behind a byte table `movzx I,byte [B+X+T2]` (kinds 2/3: `tbl` is then the
byte table, `tbl2` the dword table, `idx` the byte index). The count is the nearest `cmp reg,N; ja/jae`, `caseval` is the index plus the
bias of a `sub`/`lea`/`add` before it. A table is recorded only if every entry lands inside the same root function: 1829 of the 4048
`jmp reg` sites qualify (the rest are tail calls through registers). Targets are inside the function, so `callees`/`path` get no edges;
`callees` prints a line saying how many tables the function has, and `dis` marks the `jmp`.
Examples: `jtab 2e5fa40` (table 2e5ff30, 34 cases), `jtab 2e9ff30` (table 2ea01d4, 147 cases).

Stubs: `functions.stub` flags a function that is only `ret`/`ret 0` (1), `xor eax,eax; ret` or `mov al,N; ret` (0x100+N), `or eax,-1; ret`
(0x200) or `mov rax,rcx; ret` (0x300); `names.py` uses it (see names below).

Validation: `xref.c` and `callers`/`refs` agree on 2361990, 22b2a60, 2c1fd40, 22ef6e0 and 2e5fa40. The only differences are
`xref.c` raw-byte false positives (a disp32 pattern inside an immediate, a SIB or a multi-byte nop).
Tests: `python3 tests/test_re_codedb.py` (synthetic PEs through the C tool: displacements, frame flag, stubs, a switch; chunked `dis`;
plus checks against the real database, skipped when absent or built before the mem/jtab tables).

## Static research on the executable (no game running)

`dis.sh START END` (objdump of an RVA range), `callers.py RVA..` (call/jmp sites), `xref.c` (build with gcc: every
rip-relative reference to an RVA, in about a second), `pe.py` (`q` find a qword, `d` dump qwords with strings, `str`
find text, also a module), `otgc.py [PREFIX]` (reflected classes with members, offsets, types and JSON keys; the online
protocol is prefix `OTGC`). `online.py PID` reads a running copy's online manager, login task and service map; `syncobj.py PID` its per-area
lists of online objects with type and state; `conwatch.py PID TYPE SECONDS OUT` logs every change of new construction
records of one type (start it right at launch: a warm start signs in within 15 s).

## RE atlas: RTTI

The game's own Decima reflection data, dumped statically from the pinned ds.exe (no game). Build it once, about 4 s:
`python3 kit/re/rtti_dump.py` (`--exe PATH`, default the s0 copy; `--out PATH`). It writes
`<state>/re/rtti.json` (local; never commit it): all 44.6k
types (9305 compounds, 1059 enums + 5 flag enums, 42 atoms, 34k Array/Ref/cptr/UUIDRef/WeakPtr/StreamingRef/HashMap
types) with size, alignment, descriptor RVA, bases, members (offset, type, flags, category, getter/setter), flattened
members with inherited offsets, enum values, message handlers, script methods, the RTTI constructor/destructor and the
real constructor behind it, GetRTTI and vtables (8116), and the 1267 `Type_Exported*` functions with their RVAs.

Query it with `python3 kit/re/re.py` (0.3 s, a pickle index beside the dump is rebuilt when the dump changes):

```
re.py type Spawnpoint                # flattened layout sorted by offset, chain, ctor, vtable, handlers, exports
re.py field-at DSGameBaggageListItem 0x3b   # which member covers an offset, recursing into embedded compounds
re.py find Baggage2                  # type names, Type.member names, enum values, exports
re.py enum EDSBaggage2SlotType [VALUE]
re.py derived EntityComponent        # every subclass with its base offset and vtable
re.py desc 0x3dd9768                 # what an RVA (or VA) is: descriptor, vtable slot, GetRTTI, ctor, handler, export
```

`desc` also reads `code.sqlite` when it sits beside the dump: a vtable is bounded by its recorded slots, an address in a vtable
RTTI does not know prints `unknown vtable 0x... +0x8 (slot 1) (not in RTTI); the vtable of T before it has N slots` instead of a late
slot of the neighbouring type (without the database it only stops at the next known vtable start). The text is now
`unknown vtable 0x... +0x8 (slot 1), not in RTTI (nearest RTTI vtable: T at -0x38)`; a vtable a constructor names (see names) prints as
`secondary vtable 0x...: Entity+0x20 vtable`.

Thunks: `code.py name/who/func` and `re.py type` print the jump target of a handler, ctor, export or method that is a 5-byte `jmp rel32` (`E9`) or `jmp [rip+X]` (`FF 25`) thunk: `[thunk: jmp -> 2352730]` (up to 4 hops; `kit/re/thunk.py` reads the few bytes from the exe).
Enums the game builds at start up (`EPhysicsCollisionLayerGame`: the value table is zero in the file and a static initializer, found through the code db's write refs, copies names and values in): `rtti_dump.py` replays that initializer with objdump when `code.sqlite` sits beside the dump (`runtime_filled`, `runtime_init` in the JSON); without the database `re.py enum` says the names are missing and how to regenerate. Order after a new build: `codedb.py`, `rtti_dump.py`, `names.py`.

What it does not have: members the game never reflected (runtime-only fields, e.g. `DSPlayerEntity+0x54d0`; `field-at`
says "no member covers it" with the neighbours), Havok's own class records (`hknp*`, another reflection system), and the
meaning of the compound header's version/flags words. Static discovery is closed: every type any descriptor references
was found, and every vtable whose slot 0 is a GetRTTI returns a dumped descriptor. Layout notes are in the docstring of
`rtti_dump.py`; `tests/test_re_rtti.py` checks the dump against facts established earlier in `mod/game_offsets.md`.
Never put `kit/re` on `sys.path` (or run `python3 -c`/other scripts from inside it): `re.py` would shadow the standard
`re`. Both scripts guard themselves when run directly; tests load them by path.

## RE atlas: names (code db + RTTI joined)

`python3 kit/re/names.py` (about 2 s; rerun after `codedb.py`, which recreates the database, or `rtti_dump.py`) writes the tables
`names`, `name_alts` and `types` into `code.sqlite` from `rtti.json`: function RVA to name (exports `Spawnpoint_ExportedSpawn`,
`Type::ctor`/`ctor_impl`/`dtor`/`dtor_impl`, `Type::GetRTTI`, `Type::OnMsgX`, script methods `Type::Method`, `Type::get_X`/`set_X`,
`Type::vfunc_<slot>`) and data RVA to name (`RTTI<Type>`, `vtbl<Type>`, `vtbl?<Type>` for a vtable the code never loads). A function
with several claims keeps the highest in that order; the rest, and every other vtable the function sits in, are in `name_alts`
(a vtable function is named after the least derived type that has it). Data names cover a range, so `vtbl<Type>+0x58` works.
`names.py` first splits the vtable runs `codedb` recorded at every RTTI vtable start and at every 8-aligned address that code loads
with a rip-relative `lea` (constructors load vtable starts; it also splits non-RTTI vtables and function-pointer tables), so slot numbers
agree with RTTI (`vtable 3f24178` starts at slot 0 = `AIManagerGame::GetRTTI`, it used to be slot 96 of a merged run) and a type's
`vfunc_N` names stop at its own vtable instead of running into the next one: 9.6 k cuts, `vfunc` names 21.4 k to 14.5 k (the 6.9 k
removed were mostly slots of neighbouring non-RTTI vtables, which stay unnamed). A function that is a bare stub (see `functions.stub`)
and claimed by two or more names (a shared `xor eax,eax; ret` in thousands of vtables and exports) is named `stub_ret`, `stub_ret0`,
`stub_ret1`, `stub_retm1`, `stub_ret_this`, ... and all claimants go to `name_alts` (`code.py func` lists them); single-claim stubs keep
their name. Re-running `names.py` is safe (the split is idempotent).
Secondary vtables: constructors that load two or more vtable starts are disassembled (objdump on a local copy of the exe, about 1.5 min) and a
straight-line tracker follows `this` (rcx; rdx for the RTTI wrapper) to find `lea r,[vtable]; mov [this+OFF],r`; each such vtable is named
`Type+0xOFF vtable` (kind `vtable2`, 2.5 k of them, `Entity+0x20/+0x30/+0x38 vtable` for 3d04160/70/a0; the least derived writer wins, the rest are
alternatives). `names.py --exe PATH` (default `DS_EXE`) selects the exe; without it the step is skipped.

`code.py` uses them everywhere: `dis` annotates call targets, rip-relative operands and vtable loads (`; vtbl<Spawnpoint>+0x110`);
`func/callers/callees/refs/vtable/vslot/imm` print names; any RVA argument may be an exact name. New queries: `name SUBSTR`
(RVAs by name, alternatives included) and `who TYPE` (descriptor, bases, ctor/dtor with direct callers, GetRTTI, exports, handlers,
vtables, and every code site that references the descriptor or a vtable, i.e. where the class is created and used).
`dis` of a method (vtable slot, handler, ctor/dtor, accessor, export) also labels `[this+disp]` with the member name
(`; this+0x160 = Spawnpoint.ImpostorType [guess]`): `this` is rcx at entry, followed through register copies in straight-line
code, volatile registers die at a call, jumps are ignored, and a base-type name for a shared function can be too small; always a
guess (`DIS_NOGUESS=1` turns it off). `code.py c RVA` (when RVA is not a Ghidra function entry and lies past the end of the nearest one, e.g. a thunk target or a small function Ghidra did not define, it says so and prints the `dis` of the code db's function instead of the neighbour's C) prints the Ghidra C from `<state>/re/decomp.sqlite` (when
present, see GHIDRA.md there) with `FUN_/DAT_/PTR_/LAB_<address>` replaced by these names.
Build 13300582: 105,450 names (see `names.py` output for the split). Tests: `python3 tests/test_re_names.py`.
`code.py` now drops `kit/re` from `sys.path` itself (it used to fail with the `re.py` shadow when run directly).

## RE depth review (2026-12-07)

The mod has outgrown per-feature, outside-in reverse engineering (about 1,700 hard-coded addresses and offsets, and the same
subsystem found again by several features). A depth review finds the subsystems that every feature keeps touching, so those
few can be mapped completely and reused. Its first two steps are `kit/re/depth.py` (static, about 2 s on the real data, reads `code.sqlite` and `rtti.json` through `code.py`/`re.py`):

```
depth.py inventory [--summary] [--subsystem NAME] [-v] [--json]   # every address/offset, resolved, grouped, duplicates
depth.py score [--json]                                            # draft table: touch, rediscovery, upcoming, map, seam
  common: --mod PATH (default $DS_MOD, else the checkout this kit is in) --kit PATH --state PATH --codedb PATH --rtti PATH
          --subsystems PATH --backlog PATH --vision PATH (default `docs/ROADMAP.md` of the mod)
```

What it scans: the mod's `mod/ world/ core/ common/` C/C++ sources and headers (not tests, fakes, fuzzers, fixtures or
lines that build a fake game: `fake->base+0x8000`), the kit's `*.py` (not `kit/re/`), and as mentions only
`mod/game_offsets.md` (per `##` section), `kit/re/findings-*.md` and `<state>/re/*.md`. How a hex literal is
classified: an absolute `0x14xxxxxxx`, `base/image/B + 0x..`, a `kRva`/`RVA_` name, or a named value in the image sections
(at least 0x100000) is an address; the code db must confirm an unnamed one (function or chunk start, call target, named
data, data that code references) or it is reported as ambiguous. `ptr+0x..`, `ptr[0x..]` and named small constants are
member offsets when the line or the file has game context (an address on the line, a type, the name used as `x+Name`, or
any address in the file); otherwise ambiguous. An offset is typed by `Type+0xOFF` in the line or the comment above, or by
an RTTI type named on the line (or a descriptor/vtable address there) only when that type has a member at the offset
(`re.py field-at` logic); a runtime-only field stays untyped. Values below 0x1000000 that the db does not confirm are
large member offsets after `ptr+` (the managers are megabytes) or ambiguous; round numbers and masks are ambiguous.
Python `A, B = 0x.., 0x..` tuples are named per element.

Grouping: `kit/re/subsystems.json` (12 subsystems; per subsystem RTTI type regexes, function/constant name regexes, source
globs, findings-file globs, backlog/ROADMAP keywords, map file). Highest score wins: type +4, name +2, source files +1/+2,
a findings file or a `game_offsets.md` section title that mentions the item +1; ties go to the earlier entry (generic
`player`/`entity` last), nothing to `other`. Duplicates: one address or typed offset in two or more files or under two
names (`scope` mod when two mod files or two mod names, else kit), and an untyped named offset (same name and value) in
two or more files. Score columns: touch = mod feature modules (file stems) + hook sites (an address in .text on a line
or under a name that says hook/site/detour/patch/resume) + findings files; rediscovery = duplicates + findings files
beyond the first; upcoming = `kit/backlog.json` features + ROADMAP.md lines matching the keywords; map = full when
`<state>/re/subsystem-<name>.md` exists, partial with findings files; seam potential is left to the reviewer.
Without the code db or the RTTI dump everything is still listed, unresolved and untyped, with a note.
Tests: `python3 kit/runtests.py -k depth` (`tests/test_re_depth.py`: a synthetic mod/kit/db/RTTI fixture, two mutants of
the tool that the checks must catch, and real-data checks that skip when the db or the mod checkout is absent).
