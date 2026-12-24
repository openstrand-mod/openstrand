# Driven vehicles of other players (`vehicle_drive`, `vehicle_drive_apply`)

Status: Experimental. See [STATUS.md](../../../STATUS.md). `vehicle_drive` sends driver and chassis samples by default.
`vehicle_drive_apply` enables the native follower; the launcher writes it in a group with Vehicles left for the others on.

## What main does for another player's vehicle today

With `others_vehicles` (supported, verified 2026-11-20, `docs/VERIFICATION.md`), another player's truck or bike is a
display vehicle made from the game's pools and moved by the vehicle mover's transform playback (`mod/ride.cpp`,
`mod/othervehicles.cpp`). A passenger is held on it by the game's follow helper. What fails:

- The pose lags tens of metres while the vehicle is driven, and jitters when a sample arrives late (a teleport each step).
- Nothing turns the wheels or moves the suspension: wheels pose only from sent joint samples; there is no physics.
- It has no collision: the mod only keeps the porter out of its box (`keepOut`), and `vehicle_push` (off) moves the own
  vehicle out of it.
- It is not a real vehicle: no cargo carrier of its own, no driving it after the owner leaves.

## What this adds

`mod/drivefollow.{h,cpp}` (portable rules, tested without the game): the owner's stream with Hermite interpolation and 250 ms
of dead reckoning, a velocity/steer/throttle controller that feeds the owner's own input bytes to a real vehicle and corrects
its chassis velocity, snap rules (far, angle, stuck, stopped; wider while carrying a passenger), footprint clearance for a
teleport, hand-over when the owner leaves (the vehicle stays where they left it; a driver whose presence is late for a moment has
1.5 s to come back before their vehicle goes), never driving a vehicle the local player
sits in, and at most four followers at a time (they are real vehicles).

One clock for what is shown and what is heard (`shownAt`, `playAt`, `HeardStream` in `mod/drivefollow.{h,cpp}`): the position of
another player that the game shows is the core's sample of `Render::delayMs` ago (120 ms at the least, up to 500 on a slow link),
while the owner's inputs and chassis velocities arrive newer than that. A frame is stamped with the time its position belongs to
(not the present), carries the inputs and velocities the owner SENT at that time (his clock, put on this game's by the quickest
datagram of the last 64), and is played 50 ms behind its own stamp, so the follower trails the owner's shown body by one delay and
not by that plus a fixed 150 ms. Every teleport writes one log line (`VEHICLE-DRIVE teleport`: the rule that fired, the error, the
angle, whether the chassis body was read, whether the local porter rides it, both speeds).

`mod/drivenative.{h,cpp}` (the game calls, Windows only, pinned by bytes in `mod/drivepins.h`): the game's NPC drive
controller built in the mod's memory and attached to the real vehicle (the full attach for a truck, the lite one for a bike),
an input object whose update copies the fed bytes, the chassis body's velocity read and set, and the game's own teleport
request. Ported from Stranded Together (see `mod/game_offsets.md`, "Driven follower of a remote vehicle").

`mod/mod_runtime_drive.cpp`: the glue, run from the others' vehicles tick. Without `vehicle_drive_apply` it only tracks
and counts ("VEHICLE-DRIVE dry run"). With it, a real vehicle is asked for per driver (`ydrive-<player>`, by `parked_vehicles`'
request), the follower attaches and its steps are applied.

**The game's Use Vehicle prompt target.** The display vehicle is a pooled body without a GameActor: its entity's actor
id is the `0x1fffff` sentinel, so the game's own ride prompt never targets it. The follower, once promoted, is a real
vehicle of this game with a local GameActor id (live: truck vtable `0x3e26790`, id `0x2000a`). The rider/offer path
(`mod/mod_runtime_social.cpp`, validation in `mod/rideprompt.{h,cpp}`) may publish that local id as the prompt target
only when `vehicle_drive_apply` is on, the exact current DriveSlot belongs to the same player and is attaching or
following, the follower kind is the displayed kind, the porter is within reach at a boardable height, the entity's
actor backreference (`+0x8a8`) and actor id (`+0x8`, `+0x314`) agree on a valid local 21-bit id, the actor's weak
entity (`+0x68`) points back at that entity, the prompt is otherwise eligible, no save is busy, and the copy is not
marked as this porter's. Anything else fails closed with the first blocker in the bounded `RIDEPROMPT` line, and the
display remains the passenger key's vehicle. Publishing an id only lets the already-intercepted native start match;
it never registers a driver or uses a remote or synthetic id, and the J path holds the porter as before.

## The wire

A porter driving a truck or bike says their input bytes and chassis velocities (`DRIVE` 122, 84-byte payload `mod/drivewire.h`, at the
tick's 20 Hz) while `vehicle_drive` is on; the relay passes `DRIVEN` 123 to the players near who are shown them
([wire-protocol.md](../wire-protocol.md#driven-vehicles-drive)). Old clients and servers refuse or never send the types. The
sender's own read is of their vehicle's input object and chassis body (the game calls above), so it needs the pinned build. The
follower puts the last frame heard (at most 300 ms old, for the same vehicle kind) into its position frames and attaches only while
inputs arrive. Types 118..121 are other branches' (shots and sound). The last four bytes say what the vehicle has besides its engine
([the wild things](../../design/wild.md)): a machine with jets, wings or a cushion of air gets no follower, since no vehicle of the
game's moves like that; its display vehicle is put where the owner's is, with the same parts.

## Live checks

See [Driven vehicles of other players](../../VERIFICATION.md#driven-vehicles-of-other-players) for live results.

- Say-and-hear: one game driving, the other's log `VEHICLE-DRIVE said`/`heard` counters rising (works with apply off).
- With `vehicle_drive_apply`: a truck and a bike each followed over a drive (wheels turn, placement error under a metre at speed, no
  runaway), the hand-over when the owner leaves, the detach leaving the vehicle drivable, and that a requested truck makes an
  entity (an earlier live note says a truck or trike request can make an actor with no entity).
- The sign of the body's yaw rate and of the steering axis are measured at run time; both need one live drive.
