# One real object per case: the case ledger

Design for group play through the OpenStrand server. Engineering reference, for contributors. Status: In development
(2026-12-02); on by default in group play from v0.3.5 (2026-12-04), as the one cargo and story-cargo path. The server ledger, mod core and runtime are built, including vehicle, cart, shelf and private-room
classification. Storage moves and reconciliation have game-free checks; live storage behavior is unknown.
Live: shared cases and story units across two games (2026-12-02, research table); storage and voidout not yet.
Live evidence for the shared-case path is in [Verification](../VERIFICATION.md).
Game side: [research/cargo-identity-re.md](../../research/cargo-identity-re.md), with live
results for H1-H6, H8 and H9 (H7 open). What exists today: [STATUS.md](../../STATUS.md#group-cargo), `mod/cargo.h`,
`mod/handover.h`, `mod/vehicleload.h`, `world/handover.h`.

- [The problem](#the-problem)
- [The rule](#the-rule)
- [A case on the server](#a-case-on-the-server)
- [Where a case is, and who may move it](#where-a-case-is-and-who-may-move-it)
- [Holding is a lock](#holding-is-a-lock)
- [Each game converges to the ledger](#each-game-converges-to-the-ledger)
- [Absence, death, voidout and reload](#absence-death-voidout-and-reload)
- [Which cases the ledger keeps](#which-cases-the-ledger-keeps)
- [A job's crates](#a-jobs-crates)
- [Story units in the ledger](#story-units-in-the-ledger)
- [The API (`/coop/cases`)](#the-api-coopcases)
- [What becomes of today's features](#what-becomes-of-todays-features)
- [Scale](#scale)
- [Build order and tests](#build-order-and-tests)
- [Questions for the game](#questions-for-the-game)

## The problem

Every game keeps its own copy of a shared case, and the mod patches the copies so they agree. Each feature has its own
store and its own rules: crates set down (the earlier `/coop/cargo`, first take wins; removed in v0.3.5), hand-overs (`/coop/handover`, a six-state
offer), vehicle loads (a hand-over with a destination), lockers and lost cargo (the game's missions). Ways a case is
duplicated or lost today:

| Path | What goes wrong |
|---|---|
| Two porters pick up the same crate | The game lets both. The pick-up is reported only after a 0.5 m walk, the server's first take wins, and the second porter keeps their copy. |
| A hand-over that fails half way | The giver's case is deleted, the taker's game cannot add it (full load), and it is made at their feet only if the 8 s wait is reached while they are still in the game. |
| A porter leaves the game carrying a shared case | Nobody else can have it, and nobody is told. |
| Reload | A case made by `CreateBaggage` has no id (`+84` = `0x1fffff`); after a load the mod no longer knows which local record was which shared case. |
| Condition | A case made again in another game starts undamaged. |
| Split deliveries | The other porter's carried copy of a handed-in unit: unknown (TASKS.md). |

## The rule

**The server's ledger is the only truth about a shared case. Each game shows the ledger, and asks the ledger before it
changes anything.** No game decides on its own that a case moved between players.

Two consequences:
- Every movement between players is one ledger operation that names the case, the old holder and the new one. The
  ledger refuses an operation whose old holder is wrong. That makes duplication impossible on the server, whatever the
  games do.
- A game that is wrong (it shows a case on its porter's back that the ledger gives to someone else) is corrected by its
  own mod: the case is removed and the player is told why. Correcting a game is the convergence loop
  ([Each game converges](#each-game-converges-to-the-ledger)), not special code per feature.

## A case on the server

| Field | Meaning |
|---|---|
| `id` | `c` + base-36 counter, never reused in a world |
| `hash`, `item` | The item hash (record `+c8`) and the item's own hash (`+34` of its list item; differs for order cargo) |
| `life` | The two condition values (record `+30`, `+34`), as last reported by its holder |
| `amount` | Saved amount (record `+100`, float); finite, `0..1000000`; 0 means the item's default |
| `owner` | The account the case belongs to: whoever brought it into the ledger, or the account it was given to |
| `where` | `ground`, `porter`, `vehicle`, `cart`, `shelf`, `delivered`, `lost`, `gone` |
| `holder` | For `porter`: the account carrying it. For `vehicle`/`cart`/`shelf`: the account storing it. Else empty. |
| `carrier` | For `vehicle`/`cart`: the saved owner-local carrier id as decimal text, or an existing server vehicle id (`y...`). For `shelf`: the facility name, `locker` when unknown, or `private-room`. At most 64 printable ASCII characters. |
| `x y z yaw area` | Its place for `ground` and `lost`; the holder's last known place otherwise |
| `mission` | The order it belongs to in its owner's game (0 = none); see [Which cases](#which-cases-the-ledger-keeps) |
| `job` | The run of a job a crate belongs to; only a job's own crates have it ([A job's crates](#a-jobs-crates)) |
| `lease`, `until` | A reservation: the account that may take it next, and until when (server seconds) |
| `made`, `changed`, `stamp` | Times and the version stamp for the read feed |

Policy: the server's rule `cargo` (as today). Caps: 200 live cases a player brings in (as crates today), 20000 a world;
`gone` and `delivered` cases are kept 10 minutes for the feed, then pruned. Saved in `world.json` (`cases`).

## Where a case is, and who may move it

One operation per movement. `me` is the calling account. Every operation carries `from`: the state the caller believes
the case is in (`where` and `holder`). A wrong `from` is refused with `409` and the case's real state, so the caller
converges.

| Operation | From | To | Who may call |
|---|---|---|---|
| `make` | (new) | `ground`, `porter` | anyone; idempotent on the caller's `ref` |
| `reserve` | `ground`, `vehicle`, `cart` | same, `lease` = me for 10 s | anyone near it (10 m, same area) |
| `release` | any | same, my lease dropped | the lease holder (sent when they walk 5 m away); no `from` |
| `take` | `ground` (free or leased to me), `vehicle`/`cart`/`shelf` of mine | `porter` me | the reserver, else anyone if free. Only a ground take is refused for distance (10 m): a case in the porter's own storage is already on their back when the take arrives (a post's terminal menu is not at the place the case was left, and the server's position can lag), so it is never `far`, and it lands where the porter is |
| `put` | `porter` or `vehicle`/`cart`/`shelf` me | `ground`, `vehicle`/`cart`/`shelf` of mine | the holder |
| `put` | `ground`, set down by me | `ground` within 5 m (`PlaceAgain`): its place said again | who set it down, while no other leases it |
| `give` | `porter` me | `porter` other, `vehicle`/`cart` of other | the holder; the other within 10 m (15 m for a vehicle), same area |
| `deliver` | `porter` me | `delivered` | the holder; credits per [What becomes of](#what-becomes-of-todays-features) |
| `lose` | `porter` me | `lost` at a place | the holder's game (death, voidout, the game's own lost cargo) |
| `gone` | `porter` me, `ground` | `gone` | the holder; for `ground`, the game that saw it destroyed near its porter (timefall, a river), reported by two games or by the case's owner |
| `life` | `porter` me | same, new `life` and optional `amount` | the holder (batched, at most every 5 s a case) |
| `life` | `ground` | same, a lower first `life` value only | any signed-in player's game with the case mapped near its porter (the same batch; see [Condition](#condition)) |

`give` has no offer state. The giver's game sends `give` only after the taker's game said it wants the case (a relay
signal, as the H prompt does today). The taker's game then has the case in the ledger and must make it; if it cannot
(full load) it sends `put` to `ground` at its porter's feet. The case is always somewhere in the ledger, and no state
waits for a second message to stop a case being lost.

The core reads location `+0x21` with carrier type `+0x80`: Player (1) includes the back and both hands;
Truck (3) and Bike (4) mean `vehicle`; Cart (2) means `cart`; TerminalShelf (14), or location 9
(delivery-point/postbox storage), means `shelf`. PrivateRoomStorage (17) means `shelf` with carrier `private-room`.
Vehicle and cart names use record `+0x84`, stable across a load in the same game, scoped to the holder account.
The record alone does not establish the facility construction id, so the core uses `locker` for terminal shelves.
Location 2 with Ground (12) is the cargo menu's ground. A case that went there from the porter (or their vehicle or cart) and
stayed `menuDownMs` (0.5 s) is set down: `put` (or `make`, for an item that is not a case yet) at the porter's place, because the
record holds a carry-frame place until the menu lets go of it. Then its true place is sent with another `put` when it lies more
than 0.25 m away. Chosen back onto the porter, it is a `take`. The open menu also moves loose cargo near the porter to this
carrier; a record that did not come from the porter is not reported. The menu raises the game's event flag, so the ledger's normal tick
stands still; `Core::menuTick` runs instead (`ui::cargoMenuOpen`: BaggageSelect without a terminal, pause, load, cutscene,
private room or death) and sends requests only, never an action in the game. Other known carrier types are not porter cases.

## Holding is a lock

A case on a porter's back is their alone: only their `put`, `give`, `deliver`, `lose` or `gone` moves it. The race
left is between two porters taking the same case from the ground or from a vehicle bed.

1. **No reservation on approach.** A porter standing beside a case keeps nothing: walking up to a crate, or standing
   at one they set down, never blocks another who walks up to take it. (Until 2026-12-03 a porter within 4 m, then
   2 m, reserved it; live, a Sam merely standing beside a crate kept it from another. The game's E gives no earlier
   sign of a pick-up than the crate reaching their back: the pick-up handler's committed record at `+0x228` was never
   seen set for an E pick-up, see [research](../../research/cargo-identity-re.md#pick-up-target).) The mod still
   watches the record their E would take (the handler's `+0x220`) every frame, and the moment that record reaches their
   back the ledger runs in that frame instead of on its 250 ms pace. `reserve` and the lease remain in the API for
   clients that want them (`Config::reserveNear` brings the old rule back).
2. **Veto.** While another porter holds a lease on a case (a client that reserves; the shipped mod does not by
   default) and this porter is within 15 m, the mod sets bit 31 of the record's `+0x204`: the game's candidate
   scans (E, grab, the cargo menu) skip it (research H4b, confirmed live for E and the menu). A `reserve` the server
   refuses vetoes their copy at the next tick. The bit is also the game's own "scheduled for removal" mark, which its
   area and load passes may act on, so it is set only near the porter and cleared when the lease ends or they walk
   off. A case vetoed when the game saves may be freed on the next load; the ledger then makes it again.
3. **Take, then the ledger decides.** The mod reports a pick-up at once (the record's location turns 2), not after the
   0.5 m walk; the cargo menu's staged items (location 2 while the menu is open) are reported when the menu closes
   with the case still carried. A pick-up counts as the porter's only when they are within `nearRange` (15 m) of where the ledger has the case: a copy of a ground case that this game's own MULEs carried off (onto a carrier, into a MULE post) while the porter is elsewhere is left as the game has it and logged once, never reported as a take. A take the server refuses (`403`: leased, not yours, cargo off) is asked again with the porter's position of that moment, each time later than the last (15 s, 30 s, 1 min, up to 5 min), never in a tight loop; the third refusal in a row is logged and told to the porter once, and the item is never taken from their back. The loser of a take gets `409`, and their mod removes their copy from their back (H5) and
   tells them who has it. The take is sent in the frame the crate reaches the back, and the winner's mod pokes the others
   over the relay (below), so the loser's copy is usually gone within one network round trip; two porters who press
   the button in the same moment are decided by the server, one keeps it.

## Each game converges to the ledger

The mod keeps a map of local records to case ids, and a loop that compares the game with the ledger for every case in
view. Game-free core: `mod/caseledger.h`; the game calls stay in the existing `nativeCargo*` wrappers (`double.cpp`).

| Ledger says | This game shows | The mod does |
|---|---|---|
| `ground` here | nothing | `CreateBaggage(hash, place)`, then positive amount at `+100` once its record is matched, and life at `+30/+34` |
| `ground` here | a record elsewhere | moves it when the difference is over 1 m and nobody holds it |
| `porter` me | nothing | `CreateAndAddBaggageToPlayer`, else `CreateBaggage` at their feet and `take` again |
| `porter`/`vehicle`/`cart`/`shelf` other | a world or carried record | deletes it (the other's cargo is drawn by `carry_visual`, not by records) |
| `vehicle`/`cart`/`shelf` me | its record | keeps it there; `put` when stored, `take` when back on the porter; never creates a copy |
| `delivered`, `gone`, `lost` | a record | deletes it; for `lost` the game's own lost-cargo mission shows it to the others |
| (no case) | a new shared-kind record by this porter | `make` (set down: `ground`; picked up from the game: none, it is their own until they set it down) |

The hash of a case is the id the game makes it by. A case a terminal hands out (a ladder or climbing anchor fabricated
there) carries the case's own name at `+c8`, which no item has; its list item's id (`+0x34`) is shared instead
(`cargo::makeId`, checked with the game's list-item lookup `3439df0`). The game queues any id given to `CreateBaggage` or
`CreateAndAddBaggageToPlayer`, and a spawn whose id no item has never resolves: the cargo manager never goes idle and a
private room's setup waits for that forever. So the mod never passes the game an id no item has, whoever asks for it
(a case from an older server, a hand-over, the partner's cargo): it says so in the log instead.

### Condition

The holder's game supplies condition and amount of a carried case through one batched `life` request, at most once
per five seconds per case. SetLife is enabled by default and applies the ledger's condition to ground records at
`+30/+34`; it never restores the ledger's old condition onto a carried record.

A record has two values: `+30` is the container, `+34` is what is in it. The container goes first; once it is broken, falls,
water and timefall reach the content. (Earlier versions took the second value for the first one's maximum, and made a content
that was damaged on the ground whole again.)

On the ground condition only goes down. Only the holder may report a carried case, so nobody could report a rise on
the ground, and writing the ledger's value upward would undo the wear (timefall) every five seconds, in every game,
forever. The rules:

- A game with the case mapped in the world and its porter within `reserveRange` (and in the case's area) whose copy has
  either value lower than the ledger's by more than `lifeDelta` reports what is lower in the same `life` batch, at most every
  `lifeEveryMs` per case, and takes the report as the ledger's value at once.
- A copy with a value higher than the ledger's by more than `lifeDelta`, and none lower, gets the ledger's values (SetLife), at
  most every `lifeEveryMs`. Once the values are equal nothing is written.
- A ground copy is never written upward, with one exception: a copy the game made for the ledger starts at the
  game's default, and its first write after it appears may go either way, once (it is not wear, and is never
  reported). Copies that were carried count as in step with the ledger.
- The server applies a ground entry from any signed-in player only when neither value is higher than the stored one and one of
  them is lower. Any other ground entry is skipped without error (the answer carries the stored case), so
  it never fails the holder's porter entries in the same batch. A porter case that is not the sender's still fails
  the batch with `403`. The five-second limit per case applies to ground reports too. The amount of a ground case
  is the ledger's and is not changed by a report.
- The log line of a batch names the first case and the count: `CASES life c1 (2 cases) -> status 200`.

Positive amounts are initialised at `+100` once a record
made by Create or AddToPorter matches the core's expectation. A zero initial amount preserves the item's default.
Both runtime writes check the manager vtable, the record's full handle and its non-null `+28` in-use pointer.

Mapping a record to its case:
- **In a run:** the record's 64-bit slot handle (`+18`, unique among records in use, given by the game's allocator).
- **Across a save and a load:** the game keeps a record's handle, so what each save holds is noted beside it (below). A case
  in a save nothing was noted of is matched by item, holder and place (the same `ground` case within 0.5 m; the same item on
  the porter's back), and `hello` settles the rest.

## What a save holds

A save stays as it was while the group plays on. A case that somebody took, used up or delivered in the meantime is in it
still, on the player's back or on the ground, and playing on from it would double the case (live 2026-12-28: a crate a friend
had taken and one that was used up lay there again after a restart).

- **Noted with the save.** Each time the game begins to write a save, the mod notes which records are cases of the ledger:
  handle, item, place, the case's id and the ledger's name (`book`, from the server's id). It is kept under the save's
  SHA-256 in `story-group-cases.json`, as the player's own things are ([group story save](group-story-save.md)). A game that
  ended before the mod could look at the finished file goes by the note made as the save began, when the times of the two
  files fit. Every save file has its note, one each (at most 48 a playthrough, 96 in all), so a manual save's outlives the
  autosaves of a long evening.
- **Whichever save is loaded.** The game does not say which save it loaded, and it need not be the newest one. At each `hello`
  the mod takes the note whose cases are found in the world: a record found counts for a note, a missing one half as much
  against it, and the newest of those that fit as well wins.
- **Asked at `hello`.** Something carried that the save's note names is sent with `was` and `book`; what lies on the ground is
  sent in `lying`. The server answers `keep` when the case is still his (or still lies there), and `remove` when it is with
  somebody else, was set down elsewhere, or is over. A number that was given and is forgotten counts as over. An entry of
  another ledger, or whose item is another one, is not a case: it stays.
- **What he ended himself comes back**, as after any load of an older save: he used a grenade and reloads, so he has it. The mod
  keeps the numbers of the cases its player used up, handed in or lost (`cases-ended.json`, the newest 1,000) and says so
  (`ended`). The journal then no longer offers to give that thing back; when it was given back already, the copy in the old
  save goes.
- **The group's save** brings its note along: the launcher sends it with the upload (at most 400 cases, the newest) and writes
  it for the save it puts in another player's place, whose bytes are signed for that player and so have another SHA-256.
- **Fetched things.** A case the server gives a player (fetched, made again) is never taken for a thing of the same kind he had
  already.

## Absence, death, voidout and reload

- **`hello` on joining and after every load.** The mod sends what its porter carries and stores (item, condition,
  place, carrier and its tag if any)
  and the server answers per case: `keep` (the ledger agrees), `remove` (the ledger gave it to someone else meanwhile),
  `adopt` (a case the ledger does not know: it is their own). The mod applies the answer before reporting anything else.
- **A porter who left.** Their cases stay `porter` them for `case_absent_seconds` (rule, default 600; 0 = forever). After
  that each one becomes `ground` at their last known place (the relay's record of their game, `World::noteTravel`), owned by
  them and marked `dropped`, and anyone may take it. When they come back, `hello` keeps (and gives back) every one nobody
  took, and removes the others from their game. `hello` items need no id: the server matches an item to a case of the
  same item that they carry, unless the save's own note names it ("What a save holds").
- **Stored cases during absence.** Vehicle, cart and shelf cases stay with their holder and carrier. They do not
  become ground cases at their last place. Hello keeps their storage place after a load.
- **Death and voidout.** The game drops or loses the porter's cases. The mod reports each case it saw leave their back as
  `put` (it lies in the world here) or `lose` (the game made it lost cargo, H6). The others see it where it fell. A
  carried case that simply vanishes (materials used on a build, a case broken) is `gone`, never lost cargo. A freed carried
  case is `lose` when the porter went down (vitals, 30 s) or when a new crater of their own game's table (a voidout; never one
  this mod queued for another player) appeared within 60 s and the porter's last place with the case was inside its radius
  plus 25 m: either signal, either order, told once ([Lost cargo](../reference/features/lost-cargo.md)). The one live voidout
  with a carried case (a porter caught by gazers) dropped the crate to the ground instead (`put`), with no lost-cargo mission;
  the smoke `voidoutcargo` records what a voidout does to a carried case.
- **The server restarts.** The ledger is in `world.json`; leases are not saved, nor who is in which run of a job.

## Which cases the ledger keeps

- **Shared kinds** (record kind other than 4 cart and 5 body, no mission): every case a porter sets down while the rule
  `cargo` is on: materials, ordinary cases, weapons, PCCs, ladders, items and equipment. Picked up again, it stays in the
  ledger as `porter` them. (Until 2026-12-07 only kind 7 was shared; a live census showed 7 marks raw materials only.)
- **A shared order's cases** (`share_order_units`, story cases in Shared story): the ledger keeps them with `mission`
  set, so the split-delivery question is answered by the rule (`deliver` moves the case, the other games remove their
  copies). The order itself stays in the owner's save; handing one in at a terminal of another player's game is the
  [native orders](../../STATUS.md#native-orders) research.
- **Not kept:** carts (kind 4: the record makes a floating carrier), story cargo outside Shared story (kind 5). Gear they wear is named in `hello` like anything they carry (at most 200 items, named cases first) but never becomes a case until they set it down. A ledger case moved into private-room storage remains a shelf case; private items are not introduced by storage. Cargo the game placed in the world (a map item's GUID, a lost-cargo generator's record) is never a porter's `make`, even carried and set down again: with `share_world_cargo` it is shared by its world id, without it each game keeps its own.
- **Cargo the game puts in the world** (placed with the map, generated lost cargo, MULE cargo): Planned, see
  [world-cargo.md](world-cargo.md).

## A job's crates

What a job wants delivered (`objects` with cargo) belongs to the run, not to the world. Everybody in the run has the same
crates, whichever game made them:

- **Every game says which run it is in**, with each read of the feed (`job=N`, 0 for none) and with each `hello`. The number
  is `jobs::Runner::team`: from who started it and from the job's digest.
- **Every crate has a number**: which of the job's crates it is, from 1, the same in every game. `make` names the run and the
  number, and there is one crate for each of them: whoever makes it second is given the first one's, and one that is gone for
  good is not made again (`409 crate-gone`). Each read says which have been made so far (`made`).
- **Whoever is near makes it** (`mod/jobcrates.h`). The ground is there, and a crate can lie on it, within 300 m of a porter.
  Many are near as a run begins, so they take turns: whoever began it makes a crate at once, anybody else 3 s after they came
  near, or 15 s as long as whoever began it is near too, or somebody nearer. Until the server has said which crates of the run
  have been made, and while the run is counted down, only the game of whoever began it makes any. A crate that falls through the
  ground is put back, not made anew.
- **`make` says a crate as soon as it lies still**, wherever it lies: the others see it before anybody has been near it. The
  crates of a draft and of a job somebody plays alone are nobody else's and are never said. With the first one who joins in they
  are, and from the countdown on in a job that has one: who else is in it is heard of only once it runs.
- **Only the games in that run show them.** Nobody else on the server has them in the way, and nobody takes one by accident.
- **They are there for as long as anybody is in the run**, also when whoever made them is out of it first (a race). Who
  leaves it with one on their back leaves it where they stood, for those who go on. With the last one out all of them are
  `gone`, off a back too.
- **A crate a MULE took** stays with that MULE for as long as it is there: knock it down and the crate falls off. When the MULE
  goes without dropping it (its group was beaten in another game, and each game then takes its own copy of the group away), the
  crate lies where the MULE was last, 5 s later (`Core::strays`). The same when whoever's game ran the MULE leaves the run or is
  not heard of. The run always has all of its crates.
- **A game that is not heard of** for 60 s (`JobIdleSeconds`): what it carried lies where its porter was last, for the others
  in the run, and is theirs again if they are heard of before anybody took it. After 10 minutes (`JobOverSeconds`) they are
  out of the run. Reads that fail are a minute apart at most, and after a restart of the server everyone has those 10 minutes
  to name their run again.
- **The same job once more** by the same player has the same number. Whoever begins a run says when (`start`), so the server
  knows it from the one before: what was left of that one is gone when the new one begins. Who comes back into a run they began
  says no `start`, and finds everything where it was.
- **Each counts once**, for the whole convoy and by its number, wherever it was set down or driven to in the zone, whoever
  brought it (`jobs::Runner::counts`, the event `brought`). In a race, and where everybody has crates of their own to bring, only what
  somebody has had themselves counts for them. The way on leads past those already brought and those somebody else has.
- **Without the ledger** (`cargo=off`, or a server of one's own with nobody else in it) every game makes all of them for itself. They
  count by their number all the same, so nobody has to bring what somebody else has brought.
- **`hello` never matches a crate of a run the caller is not in.** What their save has on their back may be their own.

Tests: `world/cases_test.cpp`, `mod/caseledger_test.cpp` (`jobCrates`), `mod/jobcrates_test.cpp` (who makes which, what counts for
whom), `mod/jobs_test.cpp` (`numberedCrates`); two games: `jobmatch_smoke.py`, parts `crates` and `far`.

## Story units in the ledger

In Shared story every porter has the same order under way in their own save, so each game has its own record of every
unit. The ledger makes each unit **one** case for the whole group, so story cargo follows the same rule as every other
case: one place, one holder, the others' copies follow.

**Identity.** A unit is the case `u<mission>.<unit>` (the static mission id, decimal; the unit number 0-63). Its
record in any game is found by `+0xb0` (mission) and the unit tag, never by guessing: no `ref`, no hash match. The
first game that reports the unit makes it (`make` with that `id`, idempotent; the server checks the form and that
the mission id is the one the record carries). It carries the record's item, case name, flags and type, so any game
can make the unit again with the order's own tag (`orderload::Case`).

**Places.** As for any case: `porter X`, `ground` (place, area), `vehicle`, `cart`, `shelf`, and
`delivered` (by whom, when). `delivered` is final for the group: no game shows that unit as cargo in the world
again. Each other game, whose story still needs its own hand-in, gets an **arrived** copy at its own destination (the
existing rule: made within 60 m of the goal, only while the row is open). The copies are laid out on floor around the
goal that can be walked to and has room on each side (`mod/groundz.h` `layPlaces`), because the hatch of a terminal's
cargo lift lies right beside the goal and a case put against it slides under it. An arrived copy is that game's paperwork, not
a ledger object: it is never reported, and it is removed when that game hands it in.

**Taking the order.** The terminal puts every unit on the taker's back. For each unit:
- not in the ledger: they report it (`make` porter them). The first taker holds all units;
- in the ledger with another holder, on the ground or delivered: their fresh copy is removed (the unit stays where it is;
  a delivered unit becomes their arrived copy at the destination);
- the earlier choice `story_take_cases=keep` (each keeps their own copies) is gone: the ledger always applies the one-object rule.

**Carrying, setting down, handing over, vehicles.** Exactly as for a shared case: take, put, give, lease and veto,
the convergence table. A set-down unit appears in every game that has the order under way, with the order's tag, so
anyone may carry it and hand it in.

**Delivering.** When a unit's row turns delivered here, the mod sends `deliver` (from porter me). Every other game
removes its copy (carried, lying or stored) and applies the arrived rule. The last hand-in completes the order, and the
order leaves the orders under way before its row is read delivered: a unit the ledger still has on this porter when their
game shows the order completed is delivered too. An order that leaves without completing (abandoned, failed) says
nothing about its units. The finish rules (`story_finish` each,
together, host; early finish) are policy on top and read the ledger.

**A game without the order.** A unit is shown only in games that have its order under way: the feed carries the
mission, and a game whose order row is not under way neither makes nor removes copies of it.

**Reload and older saves.** `hello` names carried units by `(mission, unit)`, exact. Whatever an older save brings
back, the ledger wins: a unit held by another or lying elsewhere is removed here; a delivered one becomes arrived.

**What it replaced.** Until v0.3.5 `storycases` kept these units with event-server holds (`casehold`), hand-ins as unit
events and a recovery journal; that transport and the choices `story_take_cases`, `story_last_case` and
`story_delivered_cargo` were removed. The ledger keeps holder, place, tag and delivery. `storycases` stays as the tracker of
the orders under way and the home of the finish policies (together, host, early finish). With `"case_ledger":false` (the kill
switch) no story case is shared: each game keeps its own. `share_story_cases` is the gate that says which orders are shared; it
follows `group_orders` and the ledger by default.

## The poke

A game learns of another porter's lease or take on its next feed read, up to `wait_ms` (3 s) away. So that a take made
the moment a crate reaches a porter's back is heard within about one network round trip, a game whose request the server answered `200`
(reserve, release, take, put, give, deliver, lose, gone or make) also sends one relay signal, kind `80` (`CasesChanged`), at
most one in 250 ms. It carries nothing but its sender (target `0`, the sender's place; no case id: the receiver reads the
feed anyway). The relay passes it to the shown players within 50 m of the sender, under its own limit of 4 a second and 120 a
minute, and never across a link. A game that hears it reads the feed at once (`Courier::readNow`, at least 100 ms between
such reads, never waiting on the game thread). The poke is only a hint: a lost datagram, an older server that refuses the
kind, or a game outside the 50 m changes nothing but the pace, which falls back to the normal feed pace. See
[server-api.md](../reference/server-api.md#signals-pings-likes-quick-chat-rescue-carry-scans-races-struggle-assist).

## The API (`/coop/cases`)

Requires `X-Coop-Token` and the rule `cargo`. JSON as the other `/coop` endpoints.

- `POST` `{"op":OP,"id":ID,"from":{"where":W,"holder":A},...}`. Answers `200` `{"format":1,"case":CASE}` with the
  case after the operation, or `409` `{"format":1,"code":"moved","case":CASE}`, `403` (`cargo` off, too far, not
  yours), `404` (no such case), `429` (caps). `make` takes `ref` (caller's number, idempotent) and the fields of the
  case, including optional `amount` (default 0 = the item's default) and, for [a job's crate](#a-jobs-crates), `job`; `give` takes `to` (account) or `to_relay` (the receiver's relay id,
  16 hex digits; resolved by the server, `404` for none) and `dest`
  (`porter`, `vehicle`, `cart`); `put` takes `where`, the place and, for storage, `carrier`.
  `life` takes a list (`{"op":"life","cases":[{"id":"c1","life":[a,b],"amount":N}]}`). Amount is optional;
  omission keeps the stored amount. Condition and amount share the five-second limit, including amount changes
  when materials are partly used. Older saved cases without `amount` load as 0.
- `POST` `{"op":"hello","held":[{"id"|"tag","hash","life"}],"job":N}` -> `{"format":1,"answers":[{"i":N,"do":"keep"|"remove"|"adopt","case":CASE}]}`.
- `GET` `.../coop/cases?since=V&area=N&x=X&z=Z&r=R&job=N` -> `{"format":1,"on","me","version","full","more","wait_ms","cases":[...],"removed":[...]}`:
  the cases changed since `V` within `R` metres (default 1500, at most 3000) of the point in that area, plus every case
  `porter`, `vehicle`, `cart` or `shelf` of the caller, every case of an order (`u<mission>.<unit>`) and every crate of the
  caller's run wherever it is. Long-poll (`wait_ms` 500 while a lease or
  give involves the caller, else 3000). A change outside the radius reaches a reader only as `removed`, so the mod reads
  the feed whole again (`since=0`) whenever its porter is more than 500 m from the centre of its last whole read, as it
  does in another area: a unit a friend delivered, or a case set down, while they were far is there when they arrive. What a
  whole read does not list is dropped only after its last page (`more` false).
- `/coop/cargo` was removed in v0.3.5 (404). `/coop/handover` answers as before.

## What becomes of today's features

| Feature | Becomes |
|---|---|
| Cargo set down (`group_cargo`) | **Replaced** (v0.3.5): `make` to `ground`; others' pick-ups `reserve` + `take`. The mod's `groupcargo.*` and its timers and the server's `/coop/cargo` are removed; the key is accepted and ignored |
| Handing over (`group_handover`, H) | **Built** (fake world, behind `case_ledger`): H on a ledger case is `give` to `porter` of the nearest player within 4 m (`to_relay`: the server resolves the account); no offer; a refused give leaves it with the giver. Cases outside the ledger keep the offer flow |
| Loading another player's vehicle (`group_load`) | `give` to `vehicle`/`cart` (not built: `group_load` stays as it was; with a vehicle aimed at, H goes to the load desk before the ledger's `give`, so the ledger sees the case leave as `gone` and the other game's copy as a new `make`) |
| Vehicles left for the others (`parked_vehicles`) | the vehicle's load as `vehicle` cases of the vehicle (today: an empty vehicle) |
| Shared lockers | `put` to and `take` from `shelf` of its holder; the game's mission calls remain the transport |
| Lost cargo | **Built** (fake world): a carried case the game frees within 30 s of its porter going down is `lose`; any other vanished carried case is `gone`. Naming the game's mission is not done (no game signal found) |
| Story cargo (`share_story_cases`) | Story units are ledger cases. `share_story_cases` is on by default with `group_orders` (it is the gate that tells the ledger which orders are shared); `story_finish` and `story_early_finish` stay. `story_take_cases`, `story_last_case`, `story_delivered_cargo` and the transport they chose between were removed (v0.3.5; the mod accepts the keys and ignores them); with `"case_ledger":false` no story case is shared |
| Delivery credit | `deliver` records who held the case for each stretch (`porter` intervals), the input for credit by contribution |

## Scale

The feed is by area and radius, so a 100-player server sends each game the cases near its porter, plus its own, the
crates of its run, and the cases of orders (one of each in a world, so no more for 100 players than for two). A
case changes holder a few times in its life; `life` is the only frequent write and is batched. Caps as in [A case on
the server](#a-case-on-the-server).

## Build order and tests

1. **Server ledger** (`world/cases.h`, game-free): the case, the operations with `from` checks, leases, absence,
   `hello`, the feed, `world.json`. Tests: every row of the movement table, every refusal, idempotent `make`, lease
   expiry and renewal, absence timeout, `hello` answers, feed by area and radius, save and load. Mutants: a `take` that
   ignores the lease; `from` not checked; a `give` that does not check distance; absence that never ends; `hello`
   that keeps a case someone else holds; a feed that leaks far cases.
2. **Mod core** (`mod/caseledger.h`, game-free): the record map, the convergence table, reserve on approach, instant
   pick-up report with the staged-menu rule, the `409` correction, `hello`. Tests with recorded record snapshots.
   Mutants: the 0.5 m walk kept; a loser keeps their copy; a mirror announced back; `hello` answer ignored.
3. **Fake world and socket tests**: two and three fake games on one real server; the duplication paths of [The
   problem](#the-problem) each as a test.
4. **Live**: two copies, the warm loop. Checks in [the research document](../../research/cargo-identity-re.md).
5. **Switch the features** of the table above, one at a time, each behind its existing key.

## Questions for the game

Research in `research/cargo-identity-re.md`, each with one live check (H1-H6, H8, H9 checked live on 2026-12-02; H7
open):
H1 a saved field to tag a case with; H2 whether a record's index is stable; H3 writing a case's condition; H4 vetoing
one case's pick-up; H5 `DeleteBaggage` on a carried case; H6 death, voidout and lost cargo; H7 reading the holder of
any case (back, hands, truck bed, cart, terminal, private room); H8 the amount of a material case; H9 whether a case
made by `CreateBaggage` is saved.

## MULE custody

Carrier 8 is the `mule` place, with the locator UUID as holder. The authority reports a `put` from the porter's case
to that place and another `put` when it lands on `ground` or `shelf`. Other games create nothing while it is on a
MULE. The server keeps the reporting account separately from the holder for subsequent movement reports.
[MULE rounds](world-cargo.md#mule-round-implementation) give native MULE loot its group identity.
