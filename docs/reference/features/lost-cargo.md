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
`caseLoseWatch`): a carried ledger case whose record is freed is reported as `lose` at their place (the game made it lost cargo;
the ledger says `lost`, the other games remove their copy and the game's own lost-cargo missions show it to whoever finds it)
when either of two signals holds, in either order, and it is told once:

- the porter went down (the vitals' dead state) within the last 30 s;
- a voidout of this game's own porter happened at them (`voidoutlost_rules.h`): a NEW crater appeared in the game's crater table
  (`voidout.h`, the table `group_voidouts` reads; here it is only read, whether or not `group_voidouts` is on, and nothing is
  written), within 60 s before the record was freed, and the porter's last place with the case on their back is inside the
  crater's radius plus 25 m (flat distance, as the game's own crater test measures it). The log line is `CASES a carried case was
  lost in a voidout: ID`; the dead-state path keeps `CASES a carried case was made lost cargo by the game`. When both hold the
  voidout is the one named. The table is read every 250 ms while a case is on their back (else every second), because the game
  queues the crater when the catch starts, seconds before it frees the record; a crater seen only after the record vanished does
  not change the `gone` already told.

Craters that came from another player (queued by `group_voidouts`, or by the lab's partner crater command) never count: the mod
remembers the ids it queued. History never counts: the first read, and the first after a load (the counter went down), only learn
the table. Any other carried case that vanishes near them (materials spent on a build, a case broken) is `gone`, never lost cargo.
A case the game drops to the ground is the ordinary set-down (`put`).

What the game does with carried cargo in a voidout (static research in `mod/game_offsets.md`, one live run): **known** (a porter caught by gazers while carrying a crate): the voidout death DROPPED the crate (a `put` on the ground, then the game moved it out of
the crater); the game sent no `addMissions` for it, so no lost-cargo mission was made, and the ledger kept one case on the
ground with no copy made twice. **Not known:** which game action turns cargo into an online lost-cargo mission (the uploader
`0x347cbd0` is reached from the porter's state routine, medium confidence for when), whether any voidout frees a carried record
instead of dropping it (the only case the detection above reports), whether a voidout puts the porter into the vitals' dead state
before the record is freed (the 30 s path may already fire), and the crater's exact radius against the area the game takes cargo
from. So today the voidout path is a net for the case the game frees (it never double-counts the dropped case: that one
stays `put`), and the live smoke `voidoutcargo` records what the game really does (`tools/dskit`, group smokes).
Tests: `test_cases_group.py` `lose` (a used case is gone, a freed one while down is lost, neither is shown in the other game) and
`lose_voidout` (a freed case beside the porter's own crater is lost, once; beside another player's crater, or a far one of their
own, it is gone), mutant builds `fake-cases-no-lose.so`, `fake-cases-voidout-remote.so`, `fake-cases-voidout-far.so`,
`fake-cases-voidout-off.so`; the game-free rules `voidoutlost_rules_test.cpp`, ten `VOIDOUTLOST_*` mutants.

With `lost_cargo_notices` the owner is told in the game's info log when another player delivered their lost cargo:
"Sam delivered your lost cargo: 2 cases, 10 likes." (one line per porter per read; "Sam delivered 3 of your lost cargo:
..." for several). The mod reads `GET [/PREFIX]/coop/lost` with the notice token (`strand_token`) every 10 s on a thread
of its own; what was delivered before the game started is not told, each delivery once; a refused token stops the
reads. The lines go through the notices' queue as the strand notices' do. Requires `online_server` (with its path) and
`strand_token`. Log lines `LOST notices on`, `LOST first answer: ...`, `LOST told N line(s)`. Written by the launcher in group play; the seeded smoke `lostcargo` has run live: a seeded lost mission reached the other game, was delivered there, and its owner got one notice ("Visiting Sam delivered your lost cargo: 1 case, 10 likes."). Whether the game itself sends its porter's lost cargo is still the open question above. `lostcargo.h`; tests `lostcargo_test.cpp` (mutants `LOSTCARGO_PARSE`,
`LOSTCARGO_TWICE`, `LOSTCARGO_FIRST`) and `test_lostcargo.py` in the fake world through `openstrand-server` (mutant build
`fake-lost-first.so`); config mutant `CONFIG_LOST_CARGO`.

Which real actions make the game itself send lost cargo is not known. The kit's exploratory smoke `lostsource`
(`tools/dskit/kit/lostsource_smoke.py`, [group smokes](../../../tools/dskit/docs/group-smokes.md)) tries a crate left far away, a
save and reload, deep water, falls with and without the crate and a voidout crater, and records per action whether the game
POSTed `addMissions` (bodies, item hash, place), what became of the crate's record and what the other game then finds.
