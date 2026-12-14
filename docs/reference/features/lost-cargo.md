# Lost cargo through the server

Lost cargo delivered by other players. Engineering reference. Paths are relative to the repository root; a file name
without a folder is in `mod/`. The server side: [Lost cargo](../server-api.md#lost-cargo), [Wasted
cargo](../server-api.md#wasted-cargo). Configuration keys:
[configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

Configuration: the game's own calls; `lost_cargo_notices` (off by default in the mod; the launcher turns it on in group play).

The game shares lost cargo by itself while it is signed in to the players' own server (`online_server`): what its porter
loses (left lying, swept away, dropped when they died) is sent as missions, other players' lost cargo is asked for per
pot and delivered with the game's own mission calls, and `openstrand-server` answers them ([Lost cargo](../server-api.md#lost-cargo);
the game's side: `game_offsets.md`, "Lost cargo (missions)"). No mod code takes part in that: it needs no key here.

**Not the same as cargo set down** (the case ledger, `case_ledger`): that is every crate a porter sets down, at once, through the
mod, and the first to take it has it; lost cargo is what the game itself counts as lost, made by the game, delivered to
a terminal for its owner's likes. A crate shared both ways would be in the others' worlds twice: the server never hands
as lost cargo a mission whose cases are its owner's ledger cases already lying on the ground there (same item, within 3 m).

**With `case_ledger` on** the ledger follows what the game does to a case its porter carries (`mod_runtime_cases.cpp`
`caseLoseWatch`): a carried ledger case whose record is freed within 30 s of the porter going down (the vitals' dead state) is
reported as `lose` at their place (the game made it lost cargo; the ledger says `lost`, the other games remove their copy and the
game's own lost-cargo missions show it to whoever finds it); any other carried case that vanishes near them (materials spent on
a build, a case broken) is `gone`, never lost cargo. A case the game drops to the ground on death is the ordinary set-down
(`put`). Voidouts are not detected as lost yet (no game signal found: research H6). Tests: `test_cases_group.py` `lose` (a used
case is gone, a freed one while down is lost, neither is shown in the other game), mutant build `fake-cases-no-lose.so`.

With `lost_cargo_notices` the owner is told in the game's info log when another player delivered their lost cargo:
"Sam delivered your lost cargo: 2 cases, 10 likes." (one line per porter per read; "Sam delivered 3 of your lost cargo:
..." for several). The mod reads `GET [/PREFIX]/coop/lost` with the notice token (`strand_token`) every 10 s on a thread
of its own; what was delivered before the game started is not told, each delivery once; a refused token stops the
reads. The lines go through the notices' queue as the strand notices' do. Requires `online_server` (with its path) and
`strand_token`. Log lines `LOST notices on`, `LOST first answer: ...`, `LOST told N line(s)`. Written by the launcher in group play (not run in a game yet). `lostcargo.h`; tests `lostcargo_test.cpp` (mutants `LOSTCARGO_PARSE`,
`LOSTCARGO_TWICE`, `LOSTCARGO_FIRST`) and `test_lostcargo.py` in the fake world through `openstrand-server` (mutant build
`fake-lost-first.so`); config mutant `CONFIG_LOST_CARGO`.

Which real actions make the game itself send lost cargo is not known. The kit's exploratory smoke `lostsource`
(`tools/dskit/kit/lostsource_smoke.py`, [group smokes](../../../tools/dskit/docs/group-smokes.md)) tries a crate left far away, a
save and reload, deep water, falls with and without the crate and a voidout crater, and records per action whether the game
POSTed `addMissions` (bodies, item hash, place), what became of the crate's record and what the other game then finds.
