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

## The case ledger (`case_ledger`)

With `case_ledger` (off by default; the same requirements as `group_cargo`; the server's rule `cargo` on) a porter's cargo is
shared through the server's case ledger instead of the `group_cargo` Plan, which does not run for him. One real object per case:
a crate he sets down is a case on the ground for the others, whose games make it; one picked up is taken in
the ledger the moment it reaches his back (standing beside a crate reserves nothing), the loser of two pick-ups has his copy removed and is told who has it; a load of his game is answered by `hello`, which
keeps what he carries without a second copy. Design: [docs/design/case-ledger.md](../../design/case-ledger.md); server:
[server-api.md](../server-api.md#case-ledger-coopcases). Code: `caseledger.*` (the core), `casecourier.*` (the thread),
`mod_runtime_cases.cpp` (the game side). The log says `CASES on`, `CASES hello sent/answered`, `CASES <op> <id> -> status N`,
`CASES create/add/delete ...`. The core's decisions are in the log too: `CASES hello applied: N carried items asked, keep K, remove R, adopt A`,
`CASES unit <id> delivered because its order <m> completed here ...`, `CASES unit <id> arrived copy not made: <reason>` (once per unit and
reason) and `CASES <id> life written N times in S s` when one action keeps coming back for the same case ([logs.md](../logs.md)). Not done yet (logged as `CASES <action> not applied (unverified)`): moving a record, writing a
case's condition, making a record not take-able while another porter holds the lease. The cargo menu's state is not read yet,
so a pick-up is reported after a short walk. Test: `test_cases_group.py`.
