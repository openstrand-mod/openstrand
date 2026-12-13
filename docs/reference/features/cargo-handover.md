# Handing cargo over

Cargo handed to another player or loaded onto their vehicle. Engineering reference. Paths are relative to the repository
root; a file name without a folder is in `mod/`. The server side: [Cargo handed
over](../server-api.md#cargo-vehicles-hand-overs-and-deliveries). Configuration keys:
[configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

- [Handing cargo over in group play](#handing-cargo-over-in-group-play)
- [Loading cargo onto another player's vehicle](#loading-cargo-onto-another-players-vehicle)

## Handing cargo over in group play

Configuration: `group_handover` (off by default), `handover_prompt` (on by default with `group_handover`).

Two porters standing together pass cargo by hand: the item leaves one porter's load and enters the other's, with the
game's own calls, exactly once. With `"group_handover": true` in a group config over the broadcast relay, with the
server's notice token (`handover.h`; the server's side [Cargo handed over](../server-api.md#cargo-vehicles-hand-overs-and-deliveries)):

- **H** with nothing offered to them: this porter offers the cargo they hold (the case in a hand first, else the top
  case of their back, else any case on them) to the nearest other player shown here within 4 m. Their info log says "You
  offer Bob your cargo. H again takes it back."; H again before Bob takes it withdraws the offer ("You keep your cargo.").
- **H** with an offer shown to them (named to them, or to anyone and within 8 m of its place): they take it. Bob's info
  log said "Ann offers you cargo: press H to take it.".
- The server decides each step, first come first served: an accept takes the offer (a second taker, or the giver's
  withdrawal after it, is refused); then the giver's game takes the item out of their load (DeleteBaggage on its record)
  and says so (`released`); then the taker's game makes it in their load (CreateAndAddBaggageToPlayer; when no new record
  of that item appears within 8 s, CreateBaggage at their feet, once) and says so (`received`). "You handed your cargo to
  Bob.", "You took Ann's cargo.".
- Only ordinary cargo (record kind 7) is handed over. **An order's case stays with its porter** ("An order's cargo
  stays with its porter: deliver it, or set it down for others to deliver."): the order is in their save, not the
  taker's, and a case without its order in the taker's world could not be delivered for either of them. The game's own
  way to have another porter deliver an order's cargo is lost cargo: set it down. Story cargo is refused too.
- **Their own gear of four kinds** goes too (2026-11-21, not run in a game): a weapon, a PCC, a ladder or a climbing anchor
  (the record's kind 0, 1 or 2, as a live census found on weapons, PCCs and ladders, and its item's case type Weapon,
  ConstractionMachine, Ladder or Rope; `game_offsets.md`,
  "Handing equipment over"), carried on the back, an arm, the waist or a carrier (not in a hand: "Put the equipment on
  your back first, then hand it over."; not when the carrier chain cannot be read). Only the record offered is taken out
  (another of the same item may be worn or in a weapon slot); after a restart of the giver's mod that record is not
  known, so the hand-over ends and they keep it. The taker gets a new one at their feet the same way as a case, with the
  game's initial values: wear and ammunition do not travel. Other gear (boots, suits and the like, items such as blood
  bags, equipment) is refused: "This item stays with you: weapons, PCCs, ladders and climbing anchors can be handed
  over." The server's side does not change (it holds the item's hash). Log line `HANDOVER gear chosen: item H record I
  case type T`. Tests: `handover_test.cpp` (the choice; the offered record taken, never another; a moved record; a
  restart), mutants `HANDOVER_EQUIPMENT_ANY`, `_EQUIPMENT_HAND`, `_GEAR_OTHER`, `_GEAR_ADOPTED`, `_GEAR_KIND_ZERO`;
  `test_handover_group.py` `equipment` (a kind 1 ladder handed over through the real `openstrand-server`, an item kept;
  the fake load spec `HASHgCASE[kKIND]@SLOT`).

**With `case_ledger` on**, H on a case of the [case ledger](../../design/case-ledger.md) (ordinary cargo, kind 7, no order) is not
an offer: the porter's game sends the ledger's `give` for that case at once, to the nearest other player within 4 m (named by
their relay id, `to_relay`; the server resolves the account and checks that they are within 10 m of the giver, same area). "You
handed your cargo to Bob." is the giver's line; Bob's game finds the case in the ledger as their and makes it in their load (as for
any case the ledger gives them), the giver's copy goes. There is no offer, no second key and no waiting: a refused give (too far,
the case moved meanwhile, not their) leaves the case on the giver's back and tells them once ("Could not hand the cargo over: they are
too far away."). Nobody within 4 m: "Nobody is near enough to hand cargo to." A case that is not in the ledger (their own gear,
cargo the ledger does not keep, a case not reported yet) keeps the offer flow above. Loading a ledger case onto a vehicle
(`group_load`) is not done through the ledger yet: H next to a vehicle with a ledger case in hand hands it to a player or
says nobody is near. Tests: `test_cases_group.py` `give` (the case goes to Bob 2 m away, Ann's copy goes, the ledger says
porter Bob, the old hand-over is not used; 40 m away nothing is handed and the server's 403 leaves the case with Ann),
`caseledger_test.cpp` `givingRefused`, `world/cases_test.cpp` `giveByRelay`; mutant build `fake-cases-no-give.so`.

With keyboard/mouse and the default H key, the native action HUD shows the next hand-over action:

| State | Heading | Action with H keycap |
|---|---|---|
| Eligible carried cargo and a player within 4 m | NAME, with ` · N cases` only when the complete count is known | Hand Over Cargo |
| Their own open offer | Offered to NAME | Take Back |
| An offer shown to them | From NAME | Take Cargo |

The heading has no glyph. An incoming offer has the same priority as the key itself (named-to-them first, then the
newest); an open outgoing offer precedes a new gift. An offer still being sent has no rows because H cannot take it
back yet. No other state shows rows. H assigned to carrying a player or loading a vehicle also hides the pair.
The decision uses `Desk::selection`, also called afresh by `press`; the rows never reserve an action or a recipient. With `case_ledger` on, a ledger case shows the same giver rows: H then hands it over at once through the ledger's `give`
(no offer follows, so no Take Back or Take Cargo rows for it).
The received cargo summary can be truncated, so a summary at its entry limit supplies no case count.

`hudrow.h/.cpp` owns the producer and renderer hooks, token-checked row removal, text, H streaming and heading
opacity. `promptlab` uses the same module. Every called target and both hook sites must pass their byte pins before
installation. Any refusal removes both rows while preserving native rows; hand-over continues through its existing
key and info log. World changes, disabling the feature and shutdown release H, restore attached glyph opacity and
restore the original hook sites. A different `handover_key` or controller input has no H rows.

The taker gets the case set down at their feet, an ordinary crate they pick up (E): the game's give, tried first, made the
item somewhere off the porter in a late save (live, 2026-11-21), so it is not used; a case given back to the giver is set
down the same way. Exactly once, whoever drops out: the item is out of the giver's load before it is made at the taker's feet, and the server
holds each hand-over (in the world file) until both have said their part.

| What happens | Result |
|---|---|
| both keys at the same moment (Ann takes it back, Bob takes it) | whichever reaches the server first; the other is told ("Bob took it first." or the offer has ended) |
| nobody takes it within 60 s | it expires; Ann keeps it |
| Ann puts it down, delivers it or uses it up while it is offered | the offer ends (`cannot`) |
| Ann's game drops out after Bob took it | after 2 minutes the hand-over is void; Bob is told; Ann keeps her item |
| Ann's game took it out of her load but her release reached the server after the 2 minutes | the release is refused and her game gives the item back to her porter |
| Bob's game drops out after they took it | the server keeps it released for a week; their game makes it at its next start (the mod reads its hand-overs first thing) |
| the game makes nothing for Bob (load full?) | set down at their feet once; if that makes nothing too, it waits on the server ("it waits for you on the server") |
| the game never takes it out of Ann's load | after 5 s nothing is handed over (`cannot`), Bob gets nothing |
| Ann's or Bob's mod starts again with a hand-over under way | an open offer of their is taken back (which item is not known any more); an accepted one is finished (the item found on their porter by kind) |

What is not covered: a game that crashes after making or removing the item but before its save, the save then being
older or newer than the server (a game that saved the removal and lost the release counts as handed; one that saved the
item made and crashed before `received` makes it again at its start); the case's condition and look (the taker's is a new
case of the same item); handing a vehicle's or cart's load.

Log lines: `HANDOVER on: ...`, `HANDOVER offer REF item HASH (record N) to RELAYID (NAME)`, `HANDOVER offer REF is ID`,
`HANDOVER offer ID from NAME shown`, `HANDOVER accept ID from NAME`, `HANDOVER ID: removing record N (item HASH)`,
`HANDOVER ID: removed, released`, `HANDOVER handed ID`, `HANDOVER ID: making item HASH on the porter`, `HANDOVER ID: the
item is here, received`, `HANDOVER received ID`, `HANDOVER ID went void`, `HANDOVER nothing offered: ...`, `HANDOVER found
STATE ID from before`. The status has `group_handover` (`on`, `offered`, `handed`, `kept`, `received`, `restored`,
`refused`, `dropped`, `under_way`; in the fake world also `load` and `ground`, the fake porter's cases).
`mod_status` also has `handover_prompt`: `on`, `showing`, `last_refusal`. Prompt logs are changes only:
`HANDPROMPT shows giver NAME`, `taker NAME`, `withdraw NAME`, or `none: WHY`. A continuing refusal gets a 60 s
reminder. `make -C mod handprompt-test` checks decisions, config defaults, the two-row request and lifecycle, with
mutants; `promptlab-test` checks the shared native presentation against fake memory.

Tests: `handover_test.cpp`: which item and whom, the messages, and whole hand-overs of two or three stand-in games
against the server's own `world/handover.h` (once; both keys at once in either order; the giver gone; the release too
late; the taker gone and started again; a Give that makes nothing; a removal that never happens; a released hand-over
read twice), six mutants (`HANDOVER_ORDER`, `_REACH`, `_KEEP_VOID`, `_RELEASE_EARLY`, `_RECEIVED_BLIND`, `_GIVE_AGAIN`);
the config rule in `unit.cpp` (`CONFIG_GROUP_HANDOVER`); and `test_handover_group.py`: four fake-world games through the
real `openstrand-server`: Ann's crate offered to Bob (3 m) and not Cee (6 m), taken by Bob, out of her load and in their once,
her order's case kept, the far player's H reaching nobody; the mutant build `fake-handover-group.so` (the giver's game
never takes the item out) fails it. Not run in a game: whether CreateAndAddBaggageToPlayer puts the case on the back or
in a hand, what it does with a full load, and DeleteBaggage on a carried record (static: the queue takes location 2).

## Loading cargo onto another player's vehicle

Configuration: `group_load` (off by default).

A porter standing next to another player's truck, bike or floating carrier puts one of their cases onto it. The case
leaves their load and is made in the owner's game, on the owner's real vehicle, once. With `"group_load": true` beside
`group_handover` and `others_vehicles` or `others_carts` (`vehicleload.h`; the server's side [Cargo handed over](../server-api.md#cargo-vehicles-hand-overs-and-deliveries), loads):

- **H** within 1.5 m of the outline of another player's vehicle as this game shows it (riding, parked where they got off,
  or a cart they tow; within 2.5 m of its height): the case they hold (the same choice as a hand-over: a hand, the top of
  the back, any case; never an order's case) is offered to be loaded onto it. "You load your cargo onto Bob's truck. H
  again takes it back."; H again before it is taken withdraws it. The key is the hand-over key: an offer shown to them or
  their own open hand-over comes first, then their open load or a vehicle next to them, then the nearest player (a hand-over;
  another feature may route H to a downed player there).
- The owner's game takes it without a key ("Ann loads cargo onto your vehicle."), naming their own carrier: for a truck or
  bike first the carrier of the vehicle they ride, or of the one they last rode when it stands within 15 m of the offer's
  place (the vehicle entity's own carrier component, listed by the game's cargo manager: live 2026-11-22 the truck they
  sat in was not found by place), else their carrier of that kind nearest the offer's place within 15 m (never one their
  game draws for another player), else their own place. When none is found the log says what was read:
  `LOAD no carrier of their found: N carriers listed (...); the vehicle ridden has K carriers 0xADDR (id I type T slots
  ...) | (not listed)`.
- The server's steps are the hand-over's: the giver's game takes the case out of their load (DeleteBaggage) and says
  `released`; the owner's game makes it with CreateBaggage where the giver stood, beside the vehicle, says `received`
  once the record is there, then asks the game to load it (game_offsets.md, "Loading another player's vehicle": the
  game's own fit test first, then a kind-1 request with the record's index, the carrier's id and its slot type; never
  the repacking flag, so none of the owner's cases is moved).
- Loaded only when the record says so: its holder slot's carrier is the vehicle's (read back within 4 s). "Ann's cargo
  is on your vehicle." Otherwise (does not fit, no carrier found, the load call differs from the pinned build, or the
  record does not show it) the case stays beside the vehicle, an ordinary crate they load themselves: "Ann's cargo did not
  fit: it is beside your vehicle." This is the hand-over's lesson (2026-11-21): a call that seems to work is not counted
  until the record is read.

Timeouts, drop-outs and restarts are the hand-over's table above (a void after the removal puts the case back at the
giver's feet; a released load waits a week on the server and is made at the owner's next start, onto the carrier named
at the accept). Not covered: loading onto a vehicle whose owner is not shown here (their presence carries the vehicle);
taking cargo off another player's vehicle; the case's condition (a new case of the same item); which slot of a truck the
mod picks (the first that is not a passenger seat: a truck's bed is slot type 0, `Default`; logged as `LOAD own
carrier ID type T slots ... -> slot S`; slot 255 in a log line means none).

Log lines: `LOAD on: ...`, `LOAD offer REF item HASH (record N) onto RELAYID's vehicle|cart kind K (NAME)`, `LOAD offer
REF is ID`, `LOAD accept ID from NAME onto vehicle|cart carrier C slot S`, `LOAD own carrier ... [(the vehicle they ride | last
rode)]`, `LOAD no carrier of their found: ...`, `LOAD ID: removing
record N`, `LOAD ID: removed, released`, `LOAD handed ID`, `LOAD ID: making item HASH beside the vehicle|cart`, `LOAD
ID: made as record N, received`, `LOAD ID: loading record N onto carrier C slot S`, `LOAD record N carrier C slot S:
load asked | does not fit (the game's own test), left beside it | the carrier or its slot is gone`, `LOAD ID: record N
is on carrier C`, `LOAD ID: record N not on carrier C, left beside it`, `LOAD the game's load call is not used (...)`.
The status has `group_load` (`on`, `offered`, `handed`, `kept`, `restored`, `refused`, `accepted`, `received`,
`loaded`, `beside`, `under_way`; in the fake world also `onto`, the fake records on a carrier).

Tests: `vehicleload_test.cpp`: the outline (beside, behind, turned, height, the nearest, a bike's smaller one), the
owner's carrier, the request's bytes, and whole loads of stand-in games against the server's own `world/handover.h`
(loaded once and read back; a carrier that refuses it; none found; a removal that never happens; a make that makes
nothing, then the owner's game started again; the giver gone; taken back; an offer not their or with cargo off), mutants
`LOAD_REACH`, `LOAD_BLIND`, `LOAD_RECEIVED_EARLY`, `LOAD_RELEASE_EARLY`, `LOAD_ACCEPT_ANY`; the config rule in `unit.cpp`
(`CONFIG_GROUP_LOAD`); and `test_vehicleload_group.py`: four fake-world games through the real `openstrand-server`: Bob rides
a truck, Ann beside it loads a crate onto it (not handed to Bob 2.5 m away), it is on their carrier once; their truck full,
her second crate is beside it; Cee near is never part of it; Dee's H with no vehicle near reaches the hand-over. The
mutant build `fake-vehicleload-group.so` (a load counted without reading the record) fails it. Not run in a game.
