# Driven vehicles of other players (`vehicle_drive`, `vehicle_drive_apply`)

Status: Experimental. See [STATUS.md](../../../STATUS.md). `vehicle_drive` sends driver and chassis samples by default.
`vehicle_drive_apply` enables the native follower and is off by default.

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
teleport, hand-over when the owner leaves (the vehicle stays where he left it), never driving a vehicle the local player
sits in, and at most four followers at a time (they are real vehicles).

`mod/drivenative.{h,cpp}` (the game calls, Windows only, pinned by bytes in `mod/drivepins.h`): the game's NPC drive
controller built in the mod's memory and attached to the real vehicle (the full attach for a truck, the lite one for a bike),
an input object whose update copies the fed bytes, the chassis body's velocity read and set, and the game's own teleport
request. Ported from Stranded Together (see `mod/game_offsets.md`, "Driven follower of a remote vehicle").

`mod/mod_runtime_drive.cpp`: the glue, run from the others' vehicles tick. Without `vehicle_drive_apply` it only tracks
and counts ("VEHICLE-DRIVE dry run"). With it, a real vehicle is asked for per driver (`ydrive-<player>`, by `parked_vehicles`'
request), the follower attaches and its steps are applied.

## The wire

A porter driving a truck or bike says his input bytes and chassis velocities (`DRIVE` 122, 80-byte payload `mod/drivewire.h`, at the
tick's 20 Hz) while `vehicle_drive` is on; the relay passes `DRIVEN` 123 to the players near who are shown him
([wire-protocol.md](../wire-protocol.md#driven-vehicles-drive)). Old clients and servers refuse or never send the types. The
sender's own read is of his vehicle's input object and chassis body (the game calls above), so it needs the pinned build. The
follower puts the last frame heard (at most 300 ms old, for the same vehicle kind) into its position frames and attaches only while
inputs arrive. Types 118..121 are other branches' (shots and sound).

## Live checks

See [Driven vehicles of other players](../../VERIFICATION.md#driven-vehicles-of-other-players) for live results.

- Say-and-hear: one game driving, the other's log `VEHICLE-DRIVE said`/`heard` counters rising (works with apply off).
- With `vehicle_drive_apply`: a truck and a bike each followed over a drive (wheels turn, placement error under a metre at speed, no
  runaway), the hand-over when the owner leaves, the detach leaving the vehicle drivable, and that a requested truck makes an
  entity (an earlier live note says a truck or trike request can make an actor with no entity).
- The sign of the body's yaw rate and of the steering axis are measured at run time; both need one live drive.
