# Who writes this value: the write watch

Engineering reference for contributors reverse-engineering DEATH STRANDING DIRECTOR'S CUT with the mod's lab write
watch: which code writes (or reads, or runs at) a given address, from one live run. Usage, risks, and the first three
questions it was built for.
Status: **In development**, 2026-11-26. Game-free tests and mutants; live runs are recorded in [STATUS.md](../STATUS.md).

Target: Steam build 13300582. Addresses are RVAs (add the image base) unless written as `0x...` absolute.

- [What it does](#what-it-does)
- [Commands](#commands)
- [Reading the output](#reading-the-output)
- [Risks](#risks)
- [First questions](#first-questions)

## What it does

`watch` arms one of the CPU's four debug registers (DR0..DR3, enabled in DR7) on every thread of the game. When an
instruction writes the watched bytes (`w`), reads or writes them (`rw`) or is executed (`x`), the CPU raises a
single-step exception after the access; the mod's vectored handler records the thread, the RIP, the value before (a
copy kept since the last hit) and after, eight registers (`rax rbx rcx rdx rsi rdi r8 r9`) and six frames of the stack
unwound from the hit's context, and counts identical (RIP, first return address) pairs in a fixed table of 32 rows per
watch. The same setter called from two places gives two rows, so the caller is visible. Nothing is logged by the
handler; the mod's tick prints each new row once (at most eight lines every half second) and the whole table when the
watch ends.

A watch ends after SECS seconds (default 30, at most 600), after HITS hits (default 5000, at most 1000000), at
`watch off` or at mod shutdown. A thread that hits a watch past its limit disarms it on itself at once; the worker
thread clears it on every other thread. When the last watch ends, the debug registers are cleared on every thread and
the handler is removed.

Code: [mod/writewatch.h](../mod/writewatch.h); commands in the [debug menu reference](../docs/reference/debug-menu.md#write-watch-watch).

## Commands

In `puppet.cargo` (stamped), lab only: needs `puppet_probe` and command files, refused in a release build and off
Windows.

```text
watch ADDR [STEPS] [LEN] [w|rw|x] [SECS] [HITS]
watch off [SLOT]
watch list
watch selftest
watchreport [SLOT]
```

A read/write (`rw`) watch's hits carry no value (0): reading the watched address inside the handler would hit the same
watch again on that thread, and the handler re-entered until the stack overflowed (2026-11-27, a game lost). Write
watches keep the value written; execute watches keep `rcx`.

`watch off` without a slot also ends the run: the next watches take slots 0, 1, 2 and 3 in the order they are armed
(within a run a cleared slot keeps its table while a never-used slot is left), and `hit S REG` refuses a slot armed
before it (`WATCH refused: hit 1 rbx: slot 1 was armed before the last \`watch off\``). So a script that starts with
`watch off` can count its slots from 0.

`watch selftest` proves that execute watches fire: an `x` watch on `image+0x263d2ae` (`test al,al` right after the main
loop's per-frame call `call [rax+0x1d8]` at `0x263d2a8`) for 5 s or 300 hits. That instruction is the frame return
the mod's game-thread gate requires ([mod/game_thread.h](../mod/game_thread.h) `FrameReturn`), so it runs once a frame
on the game thread whenever the mod reads its commands at all. Its table ends with
`WATCH selftest slot N PASS: ... fired H times, first on thread T`, or `FAIL: no hit ... execute watches did not fire`.

ADDR is one of:

| ADDR | Address |
|---|---|
| `0xADDRESS` | absolute |
| `image+0xRVA` | in the game image (`image+2518076` is read as hex too) |
| `porter` | the porter's entity |
| `group G member M [actor\|entity]`, `group last member M ...` | a spawn-registry member: its actor (default; a boss's catcher actor) or its entity (a boss's body); `last` is the newest live group |
| `body N` | as `targetinfo` numbers them: 0 the porter, then other-player bodies nearest first |
| `gazer N`, `hunter N` | the Nth nearest live gazer actor not hunting (`+0x24` not 2), or hunting; the line `WATCH gazer N: actor .. state .. at .. m` names it |
| `hit S REG` | register REG at the first hit of slot S's first row (to chain a second watch from what the first saw); refused while slot S has no hit in this run |

STEPS follow ADDR: `+0xN` and `-0xN` add (hex only), `*` reads the 8-byte pointer there. `porter +0x178 * +0x6c`
is the first hostility byte of the porter's faction. LEN is 1, 2, 4 or 8 (default 4; `x` is always 1); the address
must be aligned to LEN (the CPU ignores the low bits). `w` is the default type.

## Reading the output

```text
WATCH slot 0 armed: group last member 0 entity +0xc8 = 0x... len 8 w value 0x... for 60 s or 5000 hits; every thread within 1000 ms
WATCH registers set on 212 threads (generation 1, failed 0, foreign 0)
WATCH new slot 0 #0 rip image+0x22e988f count 1 tid 4312 value 0x...->0x... last 0x... regs rax=.. rbx=.. ... stack image+0x22e988f<image+0x2a30d3e<...
WATCH slot 0 cleared (timeout): its table follows
WATCH slot 0 0x... (group last member 0 entity +0xc8) len 8 w hits 1830 rows 3 overflow 0 busy 0 late 0 cleared (timeout)
WATCH slot 0 #0 rip image+0x22e988f count 1790 tid 4312 value ... stack ...
WATCH handler removed: no debug register of ours is left on any thread
```

- `rip` is the instruction after the access for `w` and `rw` (a data breakpoint traps after the instruction), the
  watched instruction for `x`. Code outside the game image is named by module (`mod.dll+0x...`, `ntdll.dll+0x...`).
- `value BEFORE->AFTER last VALUE`: the bytes before the first hit of this row, after it, and after its last hit.
  With several threads writing, BEFORE is the value after the previous hit of any row. `x` rows print no value; their
  `regs` are the arguments (`rcx`, `rdx`, `r8`, `r9`) and the registers at the instruction, `last` the same at the last hit.
- `overflow`: hits whose (RIP, caller) found no free row; `busy`: hits dropped while the table was being copied;
  `late`: hits after the limit on threads not yet cleared.
- `watch list` gives each slot, and the engine line: threads armed, `failed` (a thread that could not be opened or
  suspended: retried every second), `foreign` (threads whose register was already in use by someone else: left as it
  was, not watched there), `new threads armed` (threads started after the watch, armed by the one-second sweep).

## Risks

- **Threads started after a watch** are armed by the next sweep, within one second; a write in its first second of
  life is missed. A thread that reuses the id of one that exited within the same second may stay unarmed.
- **Other users of the debug registers.** The mod used none before this (checked 2026-11-25: the redirect's crash
  recorder and the mod's culling guard handle access violations only; the crash recorder ignores single-step
  exceptions). A slot another debugger or anti-tamper code already enabled on a thread is left alone there (`foreign`).
  Code that checks the debug registers would see ours; none is known in this build.
- **Exception handlers in front.** The handler goes in first; a vectored handler added later in front of it sees the
  single-step exceptions first. The game's own handlers are not known to take them.
- **Suspending threads.** The worker suspends each thread for one Get/SetThreadContext pair and allocates nothing
  while one is suspended (a thread may hold the heap lock). It never sets its own thread's registers; the game thread
  is set like any other, from the worker.
- **Cost.** Every hit is an exception dispatch plus a six-frame unwind, a few microseconds. A value written every
  frame by many objects (a position field read by everyone, a hot function under `x`) can reach thousands of hits a
  second: keep HITS low for those (a few hundred), or watch an instruction in the specific path instead.
- **Freed memory.** A watched object freed and reused (a load, a despawn) goes on reporting whatever uses the memory
  next. The watch is not cleared at a world change; end it with `watch off` before a load.
- **Execute watches against the processor's rules (checked 2026-11-26).** An `x` slot is R/W `00` and LEN `00` with its
  L bit (Intel SDM vol. 3, 17.2.4); its address must be the first byte of an instruction, prefixes included (the
  three faction-gate addresses below are: `4c 8b 06`, `80 7c 0b 6c 00`, `84 c0`). An instruction breakpoint is a
  fault: RIP is the instruction, and the handler returns with RF set so the instruction runs once instead of trapping
  again. It is armed on every thread like a data watch. Whether it fires in the game is what `watch selftest` shows.
- **Unknown until the first run.** That the exception context carries DR6 with B0..B3 for our slots and that DR7
  changes made in the handler are applied on return (both are what hardware-breakpoint tools rely on); a thread the
  worker sets while it is inside the handler may get the handler's DR7 back on return (a slot cleared there disarms
  itself at its next hit, `Idle`).
- **Shutdown.** At mod shutdown every thread is cleared and the handler removed before the module unloads (waited for
  at most 10 s; the handler is removed even if the worker did not finish).

## First questions

The command lines for the first run of each, in `puppet.cargo` order (one per line; a lab probe takes them `;`-separated
with the `WATCH` prefix in its capture). Spawn and BT commands are in the
[debug menu reference](../docs/reference/debug-menu.md#open-world-spawners).

### What puts a gazer in its hunting state (actor `+0x24` = 2)

The hunting gazers come from a registered BT area's own hunting, not from the gazers standing near the porter
([BT units](../mod/game_offsets.md#ordinary-bts-in-the-open-world)); `+0x24` is also the field the unit census reads
as an actor's LOD (2: has a body), so it may be written by the generic actor code. A gazer the mod places (`btat
gazer`) has no area (`StrayConfig`) and never hunts, so none is spawned here: one would also be the nearest `gazer 0`.
The gazer code (`0x2990000..0x29b0000`) has no store of the constant 2 to an actor's `+0x24` (read 2026-11-26), only
compares (`0x29956a8`, `0x2997b69`, `0x299f018`, `0x29ab3b9`): the writer is elsewhere. Stand by 640,252 inside the
area by 668,252, rain on it, watch the three resting gazers nearest the porter while they walk into them (four 8 s legs,
as the live hand runs did), then the first hunting one (a data watch also reports a write of the same value, so a
state rewritten every update shows its writer):

```text
watch off
godmode off
btarea 668 252 175 180
sleep 5
watch gazer 0 +0x24 4 w 300 50000
watch gazer 1 +0x24 4 w 300 50000
watch gazer 2 +0x24 4 w 300 50000
watch list
(walk: forward 8 s; turn and forward 8 s, twice; forward 8 s)
watch hunter 0 +0x24 4 w 60 50000
sleep 20
watchreport
watch off
btarea_drop
```

A row whose value goes `0x0->0x2` names the writer and its callers; the `hunter` watch shows who changes a hunting
gazer's state again (often the same setter). Many rows writing the same value every frame mean the field is
recomputed, and the caller stack names the recomputation.

### What moves the quad's body

The held quad's body walked while its catcher actor stayed clamped (live, 2026-11-25); the entity place is `+0xc8` (x, y, z
doubles), written by the setter `0x22dff80` (store `0x22dffb6`) and the component setter `0x22e97f0` (store
`0x22e988f`); the actor place is `+0x28`. Watch the body's x and the actor's x while the porter is near:

```text
spawn quad 1 1176 336 hold
sleep 20
spawned
watch group last member 0 entity +0xc8 8 w 90 200000
watch group last member 0 actor +0x28 8 w 90 200000
watch list
sleep 40
watchreport
watch off
despawn all
```

The rows' stacks separate the game's writers from the mod's put-back (`mod.dll+...` in the stack).

### Where an AI's faction comes from (threat records, `0x2518030`)

A live run (2026-11-25) read the same faction pointer at entity `+0x178` for the porter, a stand-in body and the MULEs,
all sixteen hostility bytes zero, and AlertForEntity on the porter left the MULEs' threats at 0: the faction the
threat-record check uses is not what `+0x178` gives. `0x2518030(K, object)` (`rdi` = K, `rsi` = the object) calls the
AI's own object's (`*K`) virtual `+0x50` (the faction F, kept in `rbx`), the object's virtual `+0x50` (the faction G,
in `rax`), and refuses unless the byte `F + 0x6c + G.index` is set (`movsxd rcx,[rax+0x28]` at `0x2518072`, the
compare at `0x2518076`); it then asks `0x25400a0` (refused when `al` is set at `0x251808f`). Execute watches on those
instructions give F, G and the index at every evaluation, with the caller.

The way there (read in ds.exe 2026-11-26): `aitarget` calls `0x34d5a80(component, body)`, which builds an
`AIAlertForEntityMessage` (descriptor `0x4b8abe0`) and hands it to `0x25487d0(AI, message)`. That call does not run the
handler: it appends the message to the AI's queue (count `AI+0x50`, under the lock `AI+0x60`), and only when the AI's
`vt[+0x30]()` gives an object and the AI's byte `+0x48` is not 1 or 3 and `+0x49` is 0 (otherwise the message is
dropped). The queue is handled at the AI's next update by a handler object (vtable `0x3d48448`: `+0x10` tests the
message's type against `0x4b8abe0`, `+0x20` is `0x24ffa60`), whose call at `0x24ffa90` is the only caller of
`0x2518030`. So the gate runs a frame or more after `aitarget`, on the thread that updates that AI, and the watches
see it there; with the MULEs' all-zero hostility row `0x2518065` and `0x2518076` should hit and `0x251808f` should not.

The registry's keys grow over a game session, so the script names its group `last` and starts with `watch off` (so
the three watches are slots 0, 1 and 2, and `hit 1` is the compare's slot):

```text
watch off
spawn mule 2 1165 295 hold
sleep 15
targetinfo
watch image+0x2518065 x 60 500
watch image+0x2518076 x 60 500
watch image+0x251808f x 60 500
aitarget last 0
sleep 5
watch hit 1 rbx +0x6c 4 rw 30 500
aitarget last 0
sleep 5
watchreport
watch off
despawn all
```

At `0x2518065` `rax` is F, `rdi` K, `rsi` the object; at `0x2518076` `rbx` is F, `rax` G and `rcx` G's index; a
hit at `0x251808f` means the faction check passed (`rax`'s low byte: the `0x25400a0` refusal). The fourth watch reads
and writes of F's first four hostility bytes (from the first hit at `0x2518076`; `+0x6c` is 4-aligned, not 8) shows who
fills or reads that table; it is refused when the compare had no hit (no `aitarget` reached the gate). `AITARGET
refused` before it means the gate was never asked: no hit on the execute watches says nothing about them then.

Measured 2026-11-27 (one copy, one MULE on `hold`, `targetinfo` then `aitarget last 0`): `0x34d5a80` ran once per
member with `rcx` the member's component and `rdx` the body; it called `0x25487d0` with `rcx` the member's AI (the
`ai50` of `targetinfo`). A write watch on that AI's `+0x50` (through `watch hit 0 rcx +0x50 * +0x50 8 w`) saw the
append at `image+0x2548862` (called from `0x34d5b10`) move the queue word from `0x300000000` to `0x300000001`: the
message **is queued** (the AI's `+0x48` and `+0x49` read 0 for a live MULE; a released one read `+0x48` = 1). The AI's
update then empties the queue at `image+0x253c95b` (called through `0x2554671` and `0x25575..`; about 3000 times in 5 s
over every AI), but the AlertForEntity handler `0x24ffa60`, its call `0x24ffa90` and the gate `0x2518030` got 0 hits.
So a MULE's AI takes the message off its queue without handing it to that handler: AlertForEntity does not reach a
MULE's targeting, and another way in (its threat or perception list) is needed for a MULE to take another player as
its target.
