# Lost cargo through the server

Lost cargo delivered by other players. Engineering reference. Paths are relative to the repository root; a file name
without a folder is in `mod/`. The server side: [Lost cargo](../../../world/README.md#lost-cargo), [Wasted
cargo](../../../world/README.md#wasted-cargo) in `world/README.md`. Configuration keys:
[configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

Configuration: the game's own calls; `lost_cargo_notices` (off by default).

The game shares lost cargo by itself while it is signed in to the players' own server (`online_server`): what its porter
loses (left lying, swept away, dropped when he died) is sent as missions, other players' lost cargo is asked for per
pot and delivered with the game's own mission calls, and `coop-world` answers them (`world/README.md`, "Lost cargo";
the game's side: `game_offsets.md`, "Lost cargo (missions)"). No mod code takes part in that: it needs no key here.

**Not the same as cargo set down** (`group_cargo`, above): that is every crate a porter sets down, at once, through the
mod, and the first to take it has it; lost cargo is what the game itself counts as lost, made by the game, delivered to
a terminal for its owner's likes. A crate shared both ways would be in the others' worlds twice: the server never hands
as lost cargo a mission whose cases are its owner's crates already set down there (same item, within 3 m).

With `lost_cargo_notices` the owner is told in the game's info log when another player delivered his lost cargo:
"Sam delivered your lost cargo: 2 cases, 10 likes." (one line per porter per read; "Sam delivered 3 of your lost cargo:
..." for several). The mod reads `GET [/PREFIX]/coop/lost` with the notice token (`strand_token`) every 10 s on a thread
of its own; what was delivered before the game started is not told, each delivery once; a refused token stops the
reads. The lines go through the notices' queue as the strand notices' do. Requires `online_server` (with its path) and
`strand_token`. Log lines `LOST notices on`, `LOST first answer: ...`, `LOST told N line(s)`. Not in the launcher's
group play yet (not run in a game). `lostcargo.h`; tests `lostcargo_test.cpp` (mutants `LOSTCARGO_PARSE`,
`LOSTCARGO_TWICE`, `LOSTCARGO_FIRST`) and `test_lostcargo.py` in the fake world through `coop-world` (mutant build
`fake-lost-first.so`); config mutant `CONFIG_LOST_CARGO`.
