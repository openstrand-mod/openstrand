# Driven vehicles of other players (`vehicle_drive`, `vehicle_drive_apply`)

Status: in development, not run in a game. `vehicle_drive` is on by default and inert; `vehicle_drive_apply` is off.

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

## Not built, and live checks

- The owner's 48 input bytes and chassis velocities are not on the wire yet (the relay and server messages are the next
  step). Until they are, a follower never attaches (`noInputs` counts), so the display vehicle stays.
- Live: a truck and a bike each followed over a drive (wheels turn, placement error under a metre at speed, no runaway), the
  hand-over when the owner leaves, the detach leaving the vehicle drivable, and that a requested truck makes an entity (an
  earlier live note says a truck or trike request can make an actor with no entity).
- The sign of the body's yaw rate and of the steering axis are measured at run time; both need one live drive.
