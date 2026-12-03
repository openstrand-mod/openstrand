# Cargo in group play

Cargo set down for the other players through the server. Engineering reference. Paths are relative to the repository
root; a file name without a folder is in `mod/`. The server side: [Cargo set down for the
others](../server-api.md#cargo-vehicles-hand-overs-and-deliveries). Configuration keys:
[configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

Configuration: `case_ledger` (on by default in group play); the server's rule `cargo`.

Two-player cargo goes over the partner link; in group play it goes through the server's case ledger ([Cargo set
down for the others](../server-api.md#cargo-vehicles-hand-overs-and-deliveries)). The ledger is the one way cargo and story
cargo are shared in group play. The launcher's group play turns it on with the notice token, and the mod turns it on by
itself whenever it has `online_server`, `strand_token`, `game_thread` and `puppet_probe` and no `peer`; a config without
those simply runs without the ledger. `"case_ledger":false` switches it off (no cargo is then shared in group play); an
explicit `"case_ledger":true` without the requirements is refused.

`group_cargo` (the earlier crate sharing through `…/coop/cargo`, with `groupcargo.*`) was replaced by the ledger in
v0.3.5. Older launchers still write the key: the mod accepts it, does nothing with it and logs `CASES group_cargo is
ignored: the case ledger replaced it`. The server's `…/coop/cargo` endpoint is deprecated: it still answers older mods for
one more release and is then removed. Not covered by the ledger and kept as they were: vehicle loads (`group_load`), parked
vehicles, lockers and lost-cargo notices.

## The case ledger (`case_ledger`)

With `case_ledger` (on by default in group play; the server's rule `cargo` on) a porter's cargo is
shared through the server's case ledger. One real object per case:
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

Story cargo is in the ledger too: every unit of an order under way in several games is one case (`u<mission>.<unit>`). The
runtime gives the core the orders `storycases` finds shared, so story units need `share_story_cases`, which is on by default
whenever the ledger and `group_orders` are on (`"share_story_cases":false` opts out; the server's story policy `cases` still
overrides). With the ledger on, `story_take_cases`, `story_last_case` and `story_delivered_cargo` have no effect (the ledger
always applies the one-object rule; the mod logs `STORYCASES … have no effect with the case ledger`); `story_finish` and
`story_early_finish` still apply. Config mutants `CONFIG_CASE_LEDGER_OFF`, `CONFIG_CASE_LEDGER_KILL`,
`CONFIG_CASE_LEDGER_ANYWHERE`, `CONFIG_CASE_LEDGER_REFUSE`, `CONFIG_STORY_CASES_DEFAULT`; launcher mutant `GROUP_NO_CASE_LEDGER`;
the property `default_on` of `test_cases_group.py` runs the default path, the ignored `group_cargo` and the kill switch.
