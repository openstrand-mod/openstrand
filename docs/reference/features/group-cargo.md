# Cargo in group play

Cargo set down for the other players through the server. Engineering reference. Paths are relative to the repository
root; a file name without a folder is in `mod/`. The server side: [Cargo set down for the
others](../server-api.md#cargo-vehicles-hand-overs-and-deliveries). Configuration keys:
[configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

Configuration: `case_ledger` (on by default in group play), `share_world_cargo` (on with it); the server's rules `cargo`, `world_cargo` and `mule_restock_minutes`.

In group play cargo goes through the server's case ledger ([Cargo set
down for the others](../server-api.md#cargo-vehicles-hand-overs-and-deliveries)). The ledger is the one way cargo and story
cargo are shared in group play. The launcher's group play turns it on with the notice token, and the mod turns it on by
itself whenever it has `online_server`, `strand_token`, `game_thread` and `puppet_probe`; a config without
those simply runs without the ledger. `"case_ledger":false` switches it off: cargo and story cargo are then not shared in
group play and each game keeps its own. An explicit `"case_ledger":true` without the requirements is refused.

The earlier crate sharing (`group_cargo`, through `…/coop/cargo`) and the story cargo choices `story_take_cases`,
`story_last_case` and `story_delivered_cargo`, with the transport they chose between, were removed in v0.3.5. The mod
still accepts those four keys in an older config and ignores them. The server has no `…/coop/cargo` endpoint any more. Not
covered by the ledger and kept as they were: vehicle loads (`group_load`), parked vehicles, lockers and lost-cargo
notices.

## The case ledger (`case_ledger`)

With `case_ledger` (on by default in group play; the server's rule `cargo` on) a porter's cargo is
shared through the server's case ledger. One real object per case:
a crate they set down is a case on the ground for the others, whose games make it; one picked up is taken in
the ledger the moment it reaches their back (standing beside a crate reserves nothing), the loser of two pick-ups has their copy removed and is told who has it; a load of their game is answered by `hello`, which
keeps what they carry without a second copy. Design: [docs/design/case-ledger.md](../../design/case-ledger.md); server:
[server-api.md](../server-api.md#case-ledger-coopcases). Code: `caseledger.*` (the core), `casecourier.*` (the thread),
`mod_runtime_cases.cpp` (the game side). The log says `CASES on`, `CASES hello sent/answered`, `CASES <op> <id> -> status N`,
`CASES create/add/delete ...`. The core's decisions are in the log too: `CASES hello applied: N carried items asked, keep K, remove R, adopt A`,
`CASES unit <id> delivered because its order <m> completed here ...`, `CASES unit <id> arrived copy not made: <reason>` (once per unit and
reason) and `CASES <id> life written N times in S s` when one action keeps coming back for the same case ([logs.md](../logs.md)). Not done yet (logged as `CASES <action> not applied (unverified)`): moving a record, writing a
case's condition, making a record not take-able while another porter holds the lease. The cargo menu's state is not read yet,
so a pick-up is reported after a short walk. A case set down in the cargo menu is said 0.5 s after it leaves the porter, while
the menu is still open, at the porter's place; its true place follows once the menu lets go of it. The friends' copies
follow that correction when it is more than 1 m. Loose cargo the open menu takes up from the ground is not reported. While the
menu is open the ledger only reports (`CASES put <id> said from the open cargo menu`): the cargo menu is a game event, and nothing
is made, moved or removed in the game until it closes. While a hand-in's scenes run, and in the private room behind them, it only
reports too, and only one thing: this porter's cases of an order that completed here are delivered (`CASES unit <id> delivered: its
order <m> completed here (said during the scenes)`, `Core::sceneTick`). Without it the friends beside him waited at the terminal until he was back in
play, 14 minutes after order 18 (live 2026-12-27). Test: `test_cases_group.py`.

Story cargo is in the ledger too: every unit of an order under way in several games is one case (`u<mission>.<unit>`). The
runtime gives the core the orders `storycases` finds shared, so story units need `share_story_cases`, which is on by default
whenever the ledger and `group_orders` are on (`"share_story_cases":false` opts out; the server's story policy `cases` still
overrides). `story_finish` and `story_early_finish` apply on top. Config mutants `CONFIG_CASE_LEDGER_OFF`, `CONFIG_CASE_LEDGER_KILL`,
`CONFIG_CASE_LEDGER_ANYWHERE`, `CONFIG_CASE_LEDGER_REFUSE`, `CONFIG_STORY_CASES_DEFAULT`; launcher mutant `GROUP_NO_CASE_LEDGER`;
the property `default_on` of `test_cases_group.py` runs the default path, the ignored retired `group_cargo` key and the kill switch.

### Generated lost cargo (`share_world_cargo`)

The loose lost cargo the game makes in the open world (the prologue's, and any lost cargo with or without a destination) comes
from lost-cargo generators, one slot each in the generator manager, and each game makes its own copy. With `share_world_cargo`
(on by default with `case_ledger`; `"share_world_cargo":false` keeps each game's own; true without the ledger is refused) such
an item is one case for the group: `g<generator UniqueId>.<seed>`, both decimal. The seed is the generator's random seed while
its item exists, so a later round (the generator drew again) is another id, and a game that has not drawn like the others
simply does not match (its copy stays its own: nothing is lost, only not shared). The round is the id because the game does
not tell whether and when a generator makes its item again; the ended case stays on the server for good, so a game that
hears late is still told to remove its copy.

- **Untouched it is never sent.** Every game has its copy; the ledger knows nothing of it.
- **The first porter to take it makes the case** (`make` by id, where `porter`; the frame the record reaches their back, the
  cargo menu's staging carrier does not count). The answer to any later claim is that case, and the game that made it
  second deletes its copy and tells the porter who has it.
- **Every other game deletes its copy of that round and keeps it deleted:** a record linked to that generator with the
  same seed is deleted each tick it appears (the log counts them, and says when it keeps coming back), whether the game
  makes the same item again or it streams in late. The next round (another seed) is untouched again.
- **Set down, given, stored, delivered, used up, lost:** as any case. A set-down item is a case on the ground for the
  others; delivered or used up it ends for good.
- The generator of each record is read from the game's history nodes (`worldgen.cpp`; manager `*(image+0x7c0e468)`).
  The core names a record at first sight, so the claim still works if the game lets go of the node when the item is picked
  up (not known yet).
- A server needs nothing but its `cargo` rule: generated cases are made by id, never refused for a count and do not count
  toward a porter's 200 cases.

Log lines for a live check: `WCARGO generated record I handle H item X uid U seed S loc L [first|new (...)]`, `... moved: loc A
-> B`, `... unlinked: the generator let go of it`, `... freed`, `generator U seed A -> B while its record exists` (what the
generator and the record do on pick-up, and whether the same round comes again), and `CASES world cargo g... taken from its
generator: claimed`, `... copy deleted (record I ...): the ledger has it ...`, `... claim lost`. Code: `worldgen.*` (reader and
the watch), `caseledger.cpp` (`matchGenerated`), `world/cases.h` (`makeGenerated`), `mod_runtime_cases.cpp` (`worldCargoMark`).
Tests: `worldgen_test.cpp` (5 mutants), `caseledger_test.cpp` (6 `CASELEDGER_WORLD_*` mutants), `world/cases_test.cpp`
(`CASES_WORLD_*`), `test_cases_group.py` properties `world_take`, `world_unlink`, `world_race`, `world_off`; config mutants
`CONFIG_WORLD_CARGO_OFF`, `CONFIG_WORLD_CARGO_ANYWHERE`; launcher mutant `GROUP_NO_WORLD_CARGO`. Design:
[world-cargo.md](../../design/world-cargo.md).

## A removed duplicate must not cancel the order

When the ledger deletes this game's copy of a piece of order cargo (another porter has it, or it was made twice), the game can
take a running order out of progress. The order guard (`orderstrip.h`) notes the order's state (`+0x2c`) before the first delete of
one of its pieces and reads it again 3 s later. If it was in progress and is not now, and the state is not a success or failure
and the result is not completed (nobody finished or failed it), the delete broke it: the mod log says so (`CASES order N BROKE
after the delete of one of its cases (...)`), the status line of `order_cargo` says how many orders are left alone and why, and
no more pieces of that order are deleted until the world is loaded again (each held delete logs `CASES delete of record I held
back`). The duplicate stays: a nuisance, not a loss. An order not in the table 3 s later (a load) is not judged. Nothing here is
a refusal: no player is stopped from anything.

Live check: put an order's cargo on two players so the ledger deletes one copy while that order is running; expect
`CASES order N after the delete of one of its cases: state 4 result 2 -> state 4 result 2: fine` in the log of the deleting game.
It is disproved by the order leaving progress without a `BROKE` line, or by a `BROKE` line while the order still runs. Code:
`orderstrip.*`, `mod_runtime_cases.cpp` (`orderStripHold`, `orderStripTick`), `caseledger.cpp` (`deleteLocal` names the order).
Tests: `orderstrip_test.cpp` (5 `ORDERSTRIP_*` mutants), `caseledger_test.cpp` (`CASELEDGER_DELETE_MISSION`).

## Map-placed cargo (`share_world_cargo`)

Cargo placed with the map is shared through the case ledger, on by default with `case_ledger` in group play.
An untouched item stays in every game. The first porter to pick it up claims it; the other games remove their copies,
also when an older save or a streamed area brings them back. Set down, it is an ordinary ledger case another porter
can take. Delivered or used up, its origin remains retired on that server.

`"share_world_cargo":false` keeps world cargo per game. The server's `world_cargo` rule must be on, together with
`cargo`. The kill switch does not remove an item the porter already carries. MULE loot without an origin GUID stays
per game; the generator and map paths do not give it an identity.

Engineering: a map case is `w` followed by its 16 origin bytes as 32 lowercase hex digits in record order. Mission
cargo keeps its story-unit identity. Ledger copies receive the GUID at record `+0xde`; the mod checks its readback.
A creation hook at `0x2c470e0` suppresses claimed GUIDs before a record exists. A generator-job wrapper at `0x3443810`
supplies generator identity and seed for the same veto, before the game links its history node. Both entries are
checked against build 13300582 and restored on unload. If the hook is unavailable, census reconciliation continues.

The claimed-id cache, `world-cargo-<scope>.json`, is beside the mod config and is read before world loading. Its scope
is a digest of the server endpoint and player credential; credentials are not stored. A full paginated feed replaces the cached
set, including ids outside the nearby case radius; old claims stay suppressed until its last page arrives. Unknown ids on a first connection, a removed cache or a changed
credential cannot be suppressed until the first server feed. A server world reset is learned on that feed too.
Unknown: whether freeing map cargo allows the game's locator to create it again; either result is handled, and a
reappearing claimed copy is deleted and logged.

See [the design](../../design/world-cargo.md) for the remaining cargo families and live checks.
## MULE cargo (`share_world_cargo`)

On by default with `case_ledger` in group play. A MULE's cargo is one loot round for the group. The first porter to
take its back cargo or knock-out item keeps it. Other games delete their own roll and keep new rolls out until the
server's restock time (`mule_restock_minutes`, default 120 minutes). The next game-created roll can then be taken.
An untouched MULE carries the same item in every game: the game that runs the MULE reports its round's item and amount
(`MULECARGO fix report`), and the other games replace their own roll with it once per round (`MULECARGO fix replaced`).
Ambiguous knock-out drops stay per game.

A MULE that steals a ledger case carries it without a second copy in other games. Only the game whose porter is nearest the
case reports it (at once when it runs the MULE, else after 2 minutes; up to 500 m from the case); a farther game whose own MULE took
its copy keeps it until the nearer game says where the case is. Then it reports where it lands, on the ground or in a shelf. `"share_world_cargo":false` keeps native MULE loot per game; `case_ledger` controls
stolen shared cases. Engineering details and the census are in
[the world cargo design](../../design/world-cargo.md#mule-round-implementation).

### MULE posts and lockers

A MULE post or a camp locker is a holder, not a cargo origin. A record on one has carrier type 9 (`MulePost`), and the
family of the item is whatever made it: a map item (`w`), a generated item (`g`), a MULE item (`m`), an order unit
(`u`), or a porter's own case. A world item taken from a post is claimed like any other take; every other game's copy
goes.

A case that lands in a post is a `shelf` case. Its carrier is the post's construction id and slot kind
(`post-<construction>-<slot>`: 19 private, 20 public, 22 supply), never the game's local carrier id, which is a
per-game index. The construction id is read the way the game's own postbox path reads it. When it cannot be read the
carrier stays `locker`, as for a terminal shelf. A case of a porter's own he puts in a post stays his `shelf` case.

A stolen case a MULE carries home is in the place `post` (nobody's): the game that runs the MULE reports it, and every game
near the post shows it there. That game has the record in the post itself; every other game makes its copy at the post and puts
it in the post with the game's own calls (when the game does not take it there, the copy lies on the ground at the post). Whoever stands within 30 m of it and takes it
(from the post's menu, or picks the copy up) has it, for everyone; every other game's copy goes. A MULE does not always carry
it home by itself: it fights on while a porter is near, drives its truck's round with it (still the MULE's, never a porter's
vehicle), or never had it in the game that runs the camp after a hand-over. So a case its MULE has kept for 4 minutes, with no
porter within 40 m of the MULE, is taken home by the game that runs the MULE (for a MULE no game has claimed, the game whose
MULE has it; another only after 8 minutes, the one whose porter is nearest), to the MULE post nearest where the MULE or its
truck was last reported (within 240 m): the record moves from the MULE into the post, and every
other game's record on the MULE or its truck goes and its copy is made there. A porter who takes it off a MULE or its truck with the cargo menu
has it at once (it is set down by him and taken). The contents of a MULE post are never named as the porter's storage when the
game says hello to the ledger.

Taking a case back from a post of his own is never refused for distance, wherever the porter stands; the case lands where they are. A copy of a ground case that this game's own MULEs carry into a post while the porter is far from the case is not reported as the porter's take. A take the server does refuse is asked again at growing intervals (up to 5 minutes), logged and told once, and the item stays on the porter's back.

The lab command `wcargo posts [near R]` lists the records on MULE posts with the construction id and slot kind, the
record index and the id family. Code: `worldpost.*` (the reader), `caseledger.cpp` (`storageOf`), `worldlab.cpp`
(the census). Design: [world-cargo.md](../../design/world-cargo.md#mule-posts-and-lockers).

## Delivering an order with no terminal

In development, lab only (`deliver ID`, needs `puppet_probe`; not run in a game). When another porter's hand-in has delivered an order's units in the case ledger, the game that owns the order has the units as arrived copies near the order's destination, and the mission system only completes an order through the terminal's own chain. `deliver` runs that chain with no terminal: the request builder at the order's delivery point, the evaluation, the post, the request reset, the order's success, then the leave's resets and deletion of the pieces taken. It refuses while another delivery is held open at a terminal, when a unit has no piece in this world yet, or when more of the order's cargo lies outside the request than the request holds, and it checks that the six mission lists the autosave gate reads all end below 1. The chain is adapted from the Stranded Together mod (credit in `CREDITS.md`, added at integration); the offsets are in `mod/game_offsets.md`. The live acceptance harness is `dskit smoke deliver TAG` ([group-smokes.md](../../../tools/dskit/docs/group-smokes.md#deliver)): two copies on one loopback server, the case ledger's arrived copies in the target game, then the lab verb and checks for the terminal chain's completion, the cargo's deletion, the six save-gate lists and the original saves. It also observes the game's own automatic save after the six lists read zero, bounded by `DELIVER_SAVE_S` and re-reading the order and cargo after the save job; `DELIVER_SAVE_STIMULUS=1` optionally falls back to the pinned native checkpoint and reports that evidence as limited.

## The cargo menu's move

In development, lab only (`shelfmove status | verify | veto BOX... | off`, needs `puppet_probe`; not run in a game). Every take, store, swap and recycle at a locker, a post or a terminal goes through one game function, so a hook on it can see each move of cargo between shelves and refuse it (the game's own "cannot move" answer, nothing moves). `shelfmove verify` is the read-only preflight: it checks the pinned bytes of the move and the MULE post's add in the running image and installs nothing. The hook classifies a move by its slot types (take, store, recycle; private or shared locker, postbox, MULE post, the terminal's recycle shelves) and asks an installed policy; with no policy it is not installed. The case ledger uses it to keep a shelf under its control from changing behind its back. The offsets are in `mod/game_offsets.md`; the idea is adapted from the Stranded Together mod (credit in `CREDITS.md`, added at integration). The live acceptance smoke is `dskit smoke shelfmoves TAG` ([group-smokes.md](../../../tools/dskit/docs/group-smokes.md#case-ledger-smokes)): two copies, a Resins crate on s0's back, `shelfmove verify`, a refused private-locker store with the record and ledger read back unchanged, the same store allowed after `shelfmove off`, and a read-only MULE-post census (`wcargo posts near 800`) in both games. The host-side read-only preflight `python3 tools/dskit/kit/shelfpreflight.py --exe <copy>/ds.exe` checks the three pinned byte sequences, the lab and ledger wiring and the verified pads in a checkout without launching a game. Neither has run live.

