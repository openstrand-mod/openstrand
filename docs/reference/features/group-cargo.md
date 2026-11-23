# Cargo in group play

Cargo set down for the other players through the server. Engineering reference. Paths are relative to the repository
root; a file name without a folder is in `mod/`. The server side: [Cargo set down for the
others](../server-api.md#cargo-vehicles-hand-overs-and-deliveries). Configuration keys:
[configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

Configuration: `group_cargo`; the server's rule `cargo`.

Two-player cargo goes over the partner link; in group play it goes through the server ([Cargo set
down for the others](../server-api.md#cargo-vehicles-hand-overs-and-deliveries)). The same detection (`cargo.h` Sync, on a Sync of its own): what this porter sets down is told
(`op place`, the server's id back), what he picks up or sees vanish of a crate the server knows is told (`op take`; one
picked up before the server answered is told when it does). The others' crates are read every 3 s and made within 1.5 km
of the porter, eight at a time (CreateBaggage, registered with the Sync first so they are never told back); one the
server lists as taken is removed here (DeleteBaggage). An order's case is never told. Messages and reads go through one
thread of their own (`Courier`), never the game thread. Requires `online_server`, `strand_token`, `game_thread` and
`puppet_probe`, and no `peer`; the launcher's group play sets it whenever it has the notice token. It needs that token only,
not the game's own sign-in.

The log says `CARGOSRV on`, `CARGOSRV set down item …`, `CARGOSRV set-down N is ID on the server`, `CARGOSRV made another
player's item …`, `CARGOSRV another player took it: removed record …`. Not covered: two players taking the same crate
within the 3 s between reads (each keeps one), cargo of a world that is the server's going into the save (no way to
leave it out is known yet), a crate's heading. `groupcargo.h`; tests `groupcargo_test.cpp`, mutants `LOSE_EARLY_TAKE`,
`KEEP_TAKEN`, `FAR`; config mutant `CONFIG_GROUP_CARGO`; launcher mutant `GROUP_NO_CARGO`.
