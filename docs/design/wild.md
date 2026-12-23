# The wild things

Powers for Sam, parts for vehicles, places that pull another way, and games built on them. For contributors. Status: In development, not in a release. Nothing here counts for the story, and none of it is on unless a job or the
owner of a server turns it on.

## What it is for the player

Everything is a thing in the [Strandbox](../reference/features/strandbox.md): placed, sized and turned like a crate, or a setting of the job. A job that uses none of it is played as always, and because every job has a ladder of its own,
a run with jets never stands beside one on foot.

| Kind | What there is |
|---|---|
| **Forces** (placed) | Low gravity, high gravity, gravity well, repulsor, updraft, slipstream, launch pad |
| **Machines** (settings of a placed vehicle) | Jets, wings, a cushion of air, giant wheels; one button changes between them |
| **Powers** (settings of the job) | Leaps of 10 to 1,000 m, leaps in the air, gliding, no harm from falls |
| **Rules** (settings of the job) | The floor is tar, one player is the boss, one giant against the others |

## The ideas, and what each needs

| Idea | Rests on | State |
|---|---|---|
| Huge leaps, bounding on | `mod/leap.h` (pure); Sam held at a place that moves every frame, as on a friend's truck (`mod/passenger.h`, live) | logic tested, not live |
| Gravity zones, wells, repulsors, updrafts, pads | `mod/field.h` (pure); for Sam his mover's own share of the world's gravity | logic tested, not live |
| Jets without a top speed | `mod/machine.h` (pure); the body's velocities set every frame (live on trucks since 2026-12-10); the step's own limits left out (`mod/truckworks.h`) | logic tested, not live |
| Wings that fold out | the same; pieces of scenery carried along for the wings | logic tested, no wings to see yet |
| Giant wheels | the vehicle's own live copy of radius, suspension, gearing and torque (`mod/truckworks.h`); the wheels' joints have a scale | numbers tested on a made-up truck |
| One truck that changes | the four above on one button | - |
| Human cannonball | a catapult as a launch pad with a barrel; steering and gliding from `leap.h` | - |
| Sky islands | scenery raised up to 200 m, solid (released in v0.6.0); leaps and pads between them | needs only the leaps |
| Sky races | gates in the air: a checkpoint that stands upright and is flown through | - |
| Ride the monsters | a boss of the job moved by its rider, Sam held on its back | - |
| Be the boss | the same without Sam: one player's camera and buttons on a boss, everyone else fights it | - |
| The floor is tar | a level that rises; who is under it is out | - |
| Cargo train | floating carriers linked one behind the other | - |
| Giant against tiny | a body drawn larger or smaller; leaps, a stomp that throws people | - |

## How Sam leaps

Held longer than a tap, the jump button gathers a leap; an arc on the ground shows where it ends; let go, he flies. In the air the stick bends the way, another press leaps again or glides where the job allows it, and a press just as he lands bounds
on, further each time. A tap stays the game's own jump. The arc is the mod's (`leap.h`): a parabola with a little more than real weight, so that 80 m take about three seconds. The game holds Sam at a place (`0x26bd130`, the hold a rider has), and the
place is moved every frame. Rays from the game's physics stop him at walls and put him down on the ground. Nothing is written to his speed: his own movement comes from his animation, and a pushed speed is gone in the next frame.

Little weight on foot is another matter: the mover multiplies the world's gravity with a share of its own while the byte beside it is set (`mover+0x160`, `+0x164`; read by `0x3607c20`).

## How a machine moves

The game's vehicle stays a vehicle: engine, tyres, suspension, damage and cargo are its own. On top of what its physics made of the last frame, `machine.h` works out the velocities it should have (thrust, lift, the spring of the cushion) and they
are set on the body (`0x1c34330`). The vehicle's step clamps what comes out of it: 100 m/s on wheels, 25 m/s up a slope over 30 degrees, 15 m/s over 40, 8 m/s upwards, and the kind's own top speed. Bit 3 of the flags at `+0xe0` of its physics object
leaves all of these out; the little state at `+0x10c` would hold the handbrake while that bit is set, so it is parked at a value it does not know.

Its wheels are numbers of its own: the game copies the kind's data into each vehicle as its body is made and reads the copy every step (radius in the wheel's cast and its spin). `truckworks.h` changes the copy while he drives and puts it back.

## With others

A player's machine is driven in his own game and shown in the others' by its place, as every vehicle is. What they need to know besides: which parts it has, how far the wings are out, whether the jets burn. A leap needs nothing: it is where he is.

## Rules

- `powers` (server): `jobs` (the default on the main server: only what a job gives), `on` (everyone, everywhere: a friends' server), `off`.
- What a job gives ends with the job, and with whatever takes Sam away from it: a cutscene, a load, a voidout.
