# Vehicles in group play

Other players' vehicles and floating carriers, and vehicles left for others. Engineering reference. Paths are relative
to the repository root; a file name without a folder is in `mod/`. The server side: [Vehicles left for the
others](../server-api.md#cargo-vehicles-hand-overs-and-deliveries). Configuration keys:
[configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

## Vehicles in group play

Configuration: `others_vehicles` (on in the launcher's group play).

Every presence sample through the relay carries the vehicle its player sits on (kind, offset, angles, variant, paint).
For each other player drawn here who rides, this world shows a truck or bike of that kind under them, made and moved (`ride.h`): one per player, each with a pool of its own, at most 16 at once; it
stays parked where they got off and goes with them when they leave. **Riding along:** next to another player's truck or
bike while they drive, J (`passenger_key`) holds this porter on it; the nearest one being
driven within 4.5 m; they are let go when the driver gets out or leaves. Log lines `VEHICLES`, `PASSENGER`.
**Height:** the vehicle is chosen across the ground, and the game's hold does not bring a porter down from a roof
(live: held 9.5 m above a carrier's seat). Within 1.5 m of the seat's height they are held as before; up to 20 m above or
below they are first moved to the vehicle with the game's teleport and its ground placement (onto a place seat, or beside
a truck), then held (`PASSENGER moved to the vehicle first`); further, or with the teleport unavailable, the key is
refused (`PASSENGER key: not now (... m above the seat ...)`). **Set down:** a rider let go by the key, a game event,
the driver getting out or the vehicle going is put beside the vehicle's place, or its last known place when the event
or the fleet took it in the same tick, at the vehicle's height plus 1 m with the ground placement, never at the height
they hung (`PASSENGER set down beside the vehicle`). Tests: `passenger_test.cpp` (mutants HIGH, CLIMB, DROP, FORGET).
Whether they are above or below is measured from the vehicle's own height (its wheels' ground), not the seat's.
**Set down on the ground:** each place is tried with the game's ground placement (2 m up and down) and read back: one
left at the asked height found no ground. Beside the vehicle on their side, then the other side, behind and in front;
the first that stands within 2.5 m below to 2 m above the vehicle's height is kept, else they are put beside it at the
vehicle's own height exactly (`PASSENGER set down beside the vehicle (place N of 4) ... on the ground`). Under a garage's roof
the game may lift the rider onto it a moment later: for 3 s a jump above the place is watched for and they are put back
(`PASSENGER set-down: lifted 19.2 m above the asked height; put at the asked height`; mutant SETDOWN_LIFTED).
**Solid:** none of these vehicles has collision of its own, so a porter on foot found inside the box of any of them,
driven or parked, is put just outside its nearest side (`PASSENGER kept out of another
player's vehicle`). **Driving into one** (`vehicle_push`, off by default, not run live): this porter's own vehicle is
moved out of the box it overlaps most deeply, across the ground, with the game's entity placement
(`Entity_ExportedPlaceOnWorldTransform`, no ground placement; its velocity is left to the game, so it may stop at
the side with a jitter; deeper than 2 m: left alone) (`VEHICLES this porter's vehicle pushed out ...`).
**Seated (`rider_pose`, off by default, not run live):** a rider gets the game's own riding pose: the mod makes the
mount's own calls on their animation records (`Is_Vehicle`, the two entry pulses, `Vehicle_Type` 1 for a truck, 0 for
a bike, 10 for a floating carrier, `Vehicle_Seat` and `Turn_Heading` 0) and clears `Is_Vehicle` when they get off;
the truck's rider sits in the cab's other seat (0.43 m right, 0.82 m ahead, 1.94 m up, where the driver's game shows
them) instead of hanging on its side (`PASSENGER seated: ...`, `PASSENGER stands again`). **No pack in the cab:** the
game's own wishes to hide the pack and the spare shoes on it (the inventory component's `+0x4c7c`, bits 0 and 1) are set while a
rider sits in a truck's cab, and the bits the mod set are cleared when they get off (`PASSENGER pack hidden in the cab`, `PASSENGER
pack shown again`); the other players copy the gear the rider shows, so it goes from their screens too. Not on a bike or a floating
carrier (mutants PACK_ANY_RIDE, PACK_ONCE, PACK_GAMES_BITS, PACK_STALE). **Really sitting:** the
mod holds the rider without the game's riding state, so their on-foot states kept running and replaced the pose: they stood, with
head and chest out of the cab's roof. Every tick of a seated ride the mod therefore holds off their falling, walking and
resting and the game's fitting of the legs to the ground, and gives back what it changed when they get off (`PASSENGER sits: ...`,
`PASSENGER falling, walking and resting are his own again`). Without the last one the rider hung up to 0.6 m too low.
Not for a floating carrier (its rider stands). The Xbox app's build has the same fields read by other code, so that code is
checked at its own places there (mutants PASSENGER_XBOX_UNCHECKED, STILL_FALLS, STILL_RESTS, STILL_WALKS, STILL_LEGS, STILL_LEGS_KEPT,
STILL_ONCE, STILL_GAMES_FLAGS, STILL_STALE, STILL_WALK_ALWAYS). **More than one passenger:** a new rider takes the first
place no other rider is at: a truck has the cab's other seat, then six places to stand on its roof (two abreast, three rows, each row
at the roof's own height there: 3.09, 2.94 and 2.75 m; mutant PASSENGER_ROOF_FLAT); a bike has the seat
behind the driver and one more behind it; a floating carrier has one. When every place is taken the last is shared, nobody is
refused (`PASSENGER place N of M: the ones before it are taken`; mutants PASSENGER_ONE_PLACE, PASSENGER_SEAT_SHARED,
PASSENGER_TOP_SITS). When two get on at the same moment and pick the same place, the one with the higher player number moves to the
next free one (`PASSENGER two got on at once: to place N of M`; mutants PASSENGER_BOTH_MOVE, SEAT_STAYS_SHARED). **Resting when the key is
pressed:** a porter left alone sits down and later sleeps; held at a seat like that he kept the pose, on the ground inside the vehicle.
So he gets up first, by the requests the game's own rest state makes, and gets on once he is up, about 5 s later (`PASSENGER key:
resting, getting up first`, `PASSENGER up from the rest`); not up after 15 s, the key is dropped (mutants PASSENGER_RISE_NEVER,
RISE_FOREVER, RISE_ASLEEP, RISE_AT_ONCE, `fake-rider-rests.so`). **Riders are not solid:** while a player drives or rides,
their body in everyone else's game, and every piece worn on it, has its collision switched off, and on again when they get off
(`OTHERS n players in a vehicle: their bodies are not solid here`): inside the cab the body pressed the driver's truck into the
ground and the worn pieces held it, so it hardly drove (mutants
SOLID_STAYS, SOLID_NEVER_BACK, SOLID_ANY_BODY, SOLID_STALE, SOLID_PIECES). **Kept at the seat's
height:** a rider found more than 0.75 m off their seat's height three ticks running once held is moved onto it exactly
and held again, at most every 2 s and five times a ride (`PASSENGER back on the seat: ...`). game_offsets.md, "A
seated rider and solid vehicles". Tests: `passenger_test.cpp` (mutants CAB, POSE, DRIFT, RESEAT_GAP, ONE_SIDE,
LANDED, DEEP, INWARD), `othervehicles_test.cpp` (PARKED_GHOST, FIRST_ONLY, NO_PUSH, SHALLOWEST), config mutants
CONFIG_RIDER_POSE and CONFIG_VEHICLE_PUSH, and `test_vehicles_group.py` (two fake games through the real
`openstrand-server`: kept out, seated in the cab and carried, put back on the seat under a roof, set down on the ground on
the side that has some, a driven bike pushed out; mutant builds `fake-rider-stands.so`, `fake-vehicles-ghosts.so`).
The launcher writes `rider_pose` and `vehicle_push` when they are chosen on Group settings (with other players shown).
`othervehicles.h`; tests `othervehicles_test.cpp` (mutants UNCAPPED, NO_REUSE, KEEP_GONE, ANY_DISTANCE), config
mutant CONFIG_OTHERS_VEHICLES, launcher mutant GROUP_NO_VEHICLES. Live: the host's truck was shown in the visitor's
game and followed the real one (2026-11-20); riding along live the same day: held on the host's truck with J and
carried 24 m. The copy is placed where the mod last put it: its entity's own pose lags tens of metres while driven.

## Vehicles left for the others

Configuration: `parked_vehicles` (off by default; the server's rule `cargo`).

As in the game's own online play, a truck or bike another player left behind stands in this world as a real vehicle of
the game that anyone may drive away, and whoever gets in first has it (`parked.h`; the server's side:
[Vehicles left for the others](../server-api.md#cargo-vehicles-hand-overs-and-deliveries)).

- **Leaving one.** When this porter gets out of a truck or bike and stays out 3 s, the mod tells `…/coop/vehicles`
  (op `park`: kind, variant, paint, where it stands now and its rotation, the area, their relay id) and keeps the
  server's id. When they get into it again, op `back`: it goes from the others' worlds. Nothing changes in their own
  world. A vehicle gone from their world before they leave it (stored at a garage, destroyed) is never told.
- **The others'.** Every 3 s the server's list is read; the vehicles on the same map within 800 m of the porter are asked of the game,
  nearest first, one a step (every 250 ms), at most 8 at once, with the game's own request for an online vehicle
  (`0x2f654e0` with the online path's flags; `game_offsets.md`, "Vehicles left by other players"): an ordinary vehicle
  of the game, not the display vehicle other players ride on, made empty (the request carries no cargo) and marked as
  an online vehicle with the server's id. One the game has not made within 6 s is asked again, three asks at most. A
  copy beyond 1200 m goes, and is made again when they come near.
- **Taking one.** Getting into a copy sends op `take`: the server lists it as gone to everyone else, and the copy stays
  in this world, their from then on (left again, it is told as their). Two players getting in within the 3 s between reads
  each keep theirs (the second take is answered 409, logged).
- **Gone.** A copy whose vehicle the server lists as gone (taken by someone else, driven back by its owner, a week old,
  the rule `cargo` off) is released with the game's own routine (`0x2f69a70`), never while this porter sits in it.
- **What is not the server's.** The mod asks the game for vehicles of its own in the same way: the vehicles of a job (`yjob-…`), the follower of
  somebody who drives (`ydrive-…`), one asked for by hand (`ydebug-…`). The server's ids are letters and digits only, so an id with a hyphen
  is none of its business: the plan never sees such a copy, and never takes it away as "no longer on the server" (`mod::parked::onlyShared`). While
  the player rides a job's vehicle they count as on foot here, so one that is left is not told to the server and does not outlive its job.
  A save can keep one all the same (the rule below), and it comes back with that save when its job is long over: every 5 s and in each new world
  whatever has a `yjob-` id and was not made by the run of now is released, never while the player sits in it (`leftOver`; mutant `SWEEP_RIDDEN`).
- **The owner's display.** While a copy of a player's vehicle stands here, their display vehicle parked where they got off
  (`others_vehicles`) goes, never while they drive; it comes back under them when they ride again (`othervehicles.h`
  `Fleet::hide`; mutant `OTHERVEHICLES_HIDE_DRIVEN`).
- **The save.** The game keeps an online vehicle out of the save unless the player has driven it, its cargo-carrier
  record at actor `+0x140` has a 32-bit field at `+0xc` that reads as f32 `> 0` (the atlas calls it the record's used
  count; it is not a parking flag), or it stands strictly within 150 m of them in 3D when the game saves (static,
  `0x2f70020`); then it is written as an online vehicle, not as their own, as the game does with its own online vehicles.
  A copy the save kept and that comes back with the next load is found again by its id: still on the server, it is
  followed again; no longer there and never driven by this porter, it is released; driven by them, it stays their. The
  reader reports the decision as unknown when the carrier record cannot be validated or the place is unreadable;
  it never claims the save drops such a copy.

Requires `online_server`, `strand_token`, `game_thread` and `puppet_probe`. The launcher writes
it when it is chosen on Group settings (with the notice token). Log lines `PARKED on`, `PARKED this porter left their vehicle: told to the server`, `PARKED left
vehicle E is ID on the server`, `PARKED asked the game for another player's truck ID at X,Y,Z`, `PARKED this porter took
the vehicle ID`, `PARKED this porter drives their vehicle ID again`, `PARKED removed the copy of ID: …`, `PARKED given up:
…`, `PARKED unavailable: …` (the game's code differs: nothing is made). Status `parked_vehicles` (reads, listed, copies,
parked_here, made, removed, parks, takes, backs, lost). Tests: `parked_test.cpp` (mutants `AT_ONCE`, `NO_BACK`,
`TAKE_LOST`, `KEEP_REMOVED`, `FAR`, `AREA`, `UNCAPPED`, `RETRY_FOREVER`, `HIDE_EARLY`, `OWN`, `REMOVE_USED`, `JOB_VEHICLES`, `JOB_RIDE`, `SWEEP_RIDDEN`), config mutant
`CONFIG_PARKED_VEHICLES`, and in the fake world with the real server `test_parked_group.py` (park after the wait, the
copy at its place, back removes it, a take is the taker's, a vehicle they leave reaches its first owner as their, nothing
with `cargo=off`). Not known until a live run: that the request makes a drivable vehicle at the place asked, the "Use"
prompt, its battery, and whether a load keeps the copy's id.

## Garage persistence (read-only acceptance)

The game's garage store state is in `DSParkingMenuInfo` at `[image+0x7bf5798]`: status `u32 +0xc0` (bit 0: a storing
vehicle exists), state byte `+0xc8` (the store export `0x2d6eea0` reads it before its two branches), the actor on the
parking lift `+0x460` and the actor being stored `+0x470`. The game's own accessors `0x2d6dbb0` and `0x2d6db60`
resolve each actor's body as `*(actor+0x68)-0x20`; the store export itself is not called. `vehicleextra::readGarage`
reads the manager and both slots only after validating the manager pointer, the actor id (`+0x8`), the actor class
(`DSVehicle*GameActor`), the body class (`DSVehicle*`) and `Entity::ActorId (+0x314) == actor id`; a bodyless stored
actor is exact through its id, GUID (`+0x188`) and actor class, and any unreadable or mismatched pointer is `unknown`,
never an empty slot or a guessed vehicle. `vehicleextra::compareGarageVehicle` compares the persistent GUID when both
sides carry a nonzero one, else the live GameActor id (the live garage truck and online bike carry a zero GUID).

The kit's `garage_accept.py` is the acceptance: `capture PID BASE OUT.json` writes the manager state and the bounded
vehicle census `[image+0x7bfecc0]`; `compare BEFORE.json AFTER.json --expect same|stored|retrieved` exits 0 for the
same exact vehicle (stored: lift to the declared storing slot; retrieved: storing to the lift), 1 for different and 2
for unknown/unavailable. An actor ID requires the same process ID and creation time in both captures. A persistent
GUID can identify a vehicle across captures even when each census has a different actor ID for it.
`pins --exe DS.EXE` checks the three `vehicleextra` garage pin byte sequences in a disposable
copy's executable, and `--dry` runs the map, the source pins and a fake-memory self-check without Windows. The
terminal's native store/retrieve pad route is not established, so no UI action is claimed and no native function is
called. Game-free checks: `make -C mod vehicleextra-test` (23 mutants) and `garage_accept.py --dry`;
`tools/dskit/tests/test_garage_accept.py` covers the reader, comparison and pin checks.

### Native store/retrieve acceptance

`tools/dskit/kit/garage_native.py` is the bounded, cold, disposable recipe for the terminal route; its live entry
point is the one-copy `garagenative` smoke (`dskit smoke garagenative TAG`), which owns the launch, the configuration
and the standard ending. It reuses the
Episode 3 garage truck, the confirmed Lake Knot terminal stance and walk-in tries, and the terminal first page's
`Garage` row, and it requires the `Vehicle` sub-page identity (`menu=Vehicle`, sub-page `0x11`) before it reads a row.
The Vehicle row labels and any confirmation popup are not pinned. With no `GARAGE_NATIVE_STORE_LABEL` and
`GARAGE_NATIVE_RETRIEVE_LABEL` (and optional `_CONFIRM` values) the recipe does a bounded read-only discovery and
reports a skip; it never presses ENTER in that sub-page. With a label it selects only a focused row whose whole shown
text node equals it, and confirms only an exact dialog name, focus id or whole dialog-text node; anything else is
cancelled with ESC. A stage passes only when the exact native menu identity and a before/after `garage_accept` receipt
both pass: the known ep3-28h garage truck (a truck actor/body, `0x3e26790`) on the lift moving to the declared
storing slot (store) or the storing slot moving to the lift (retrieve), with the bounded census check. A garage already
in the stage's post-state is residual and a skip, never a
pass, and an unreadable capture is unknown, never a pass. The recipe never calls the store export `0x2d6eea0` and
never writes game memory; `--dry` prints the plan, the source pins and the fake-memory self-checks without Windows.
The smoke's first run has no pinned labels: the `Vehicle` rows it reads are written to `discovery.vehicle_rows` in the
report and the run is a documented skip, so the labels can be chosen from them. A labeled run passes only when both
exact receipts pass. Each capture is read in the copy's native Windows Python by `garage_read.py`, which prints the same
read-only `garage-accept-1` document; the WSL smoke never opens the game process itself.
Game-free checks: `tools/dskit/tests/test_garage_native.py` and `tools/dskit/tests/test_garagenative_smoke.py`.

## Floating carriers in group play

Configuration: `others_carts` (on in the launcher's group play).

The carts a player tows (at most two) go in their animation samples to the others, and each other player's are made here at their body and moved with them (`carts.h`: one display per player). A
copy this porter attaches is taken back and made again at its owner. **Riding on one:** J next to another player's
cart while they pull it holds this porter standing on it (a place seat 0.85 m up, `passenger.h` CartKind), and
carries them. Lab: `cartlink 0|1|2|3` (the game's link routine 0x265a260 on the nearest cart: let go, to this porter,
to the vehicle they ride; 3 lists the carts with mode and puller), the start of towing a cart behind a vehicle. Not
run live yet.

## Vehicle body promotion

`vehiclebody.*` follows debug truck and trike requests, and new parked-vehicle requests with `puppet_probe`, through
a guarded native actor/body transition. It validates the new actor's exact id, place, ownership, pending record,
loaded resources and scene before one creation attempt and one LOD finish. Observations continue for 20 s; porter
changes discard requests and gate loss permanently cancels promotion. It writes no persistence records directly.
Gates, diagnostics and the check procedure: [Vehicle body probe](../debug-menu.md#vehicle-body-probe). Native call
contracts and pending record layout: [game research](../../../mod/game_offsets.md#vehicle-body-promotion).

Game-free checks: `make -C mod vehiclebody-test` runs the fake-memory sequence and 20 protection mutants through
`mutants.py`. Request parsing and menu checks are `mod/build/commands-test` and `mod/build/debugmenu-test`; parked
planning checks are `mod/build/parked-test`. Live evidence: [debug menu](../../verification/tools.md#debug-menu).
