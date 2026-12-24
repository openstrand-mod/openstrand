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

"Live" says what has been seen in the game itself, on one copy unless it says two.

| Idea | Rests on | State |
|---|---|---|
| Huge leaps, bounding on, leaps in the air, gliding | `mod/leap.h`; Sam held at a place that moves every frame, as on a friend's truck (`mod/passenger.h`) | Live: 80 m flat and high, lands unhurt. Leaps in the air and gliding: not yet live |
| Gravity zones, wells, repulsors, updrafts, slipstreams, pads | `mod/field.h`; for Sam his mover's own share of the world's gravity | Not yet live |
| Jets without a top speed | `mod/machine.h`; the body's velocities set every frame; the step's own limits left out (`mod/truckworks.h`) | Live: 27 to 211 km/h in three seconds |
| Wings that fold out | the same; pieces of scenery carried along for the wings (`mod/rig.h`) | Not yet live |
| Giant wheels | the vehicle's own live copy of radius, suspension, gearing and torque; the wheels' joints have a scale | Live: twice and three and a half times their size |
| One truck that changes | the four above on one button (`mod/changer.h`) | Not yet live |
| Human cannonball | a pad with a barrel that follows his look (`mod/leap.h`, `mod/rig.h`) | Not yet live |
| Sky islands | scenery raised up to 200 m, solid; leaps and pads between them | The scenery is live since v0.6.0 |
| Sky races | gates in the air (`mod/gate.h`): a checkpoint that stands upright and is flown through | Not yet live |
| Ride the monsters | a boss of the job whose mind sleeps, moved by its rider (`mod/beast.h`) | Not yet live |
| Be the boss | the same with the player inside it; its strikes cost the others blood | Not yet live |
| The floor is tar | a level that rises; who has it over his head is out (`mod/jobs.h` `Tar`) | Rule tested; no tar to see yet |
| Cargo train | wagons that go where the truck has been (`mod/train.h`) | Not yet live |
| Giant against tiny | a body drawn at another size: the scale of its root joint (`mod/animpose.h` `size`) | Not yet live |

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

## How a monster is led

A job's titan, whale, octopus, quad or ghost has a setting `lead`: `ride` (whoever climbs on its back) or `boss` (one player is it). Its own mind sleeps from the start (`MsgSleepAIIndividual`, as with `aware=calm`) and nothing wakes it. Who stands before it
and presses the passenger key leads it: the free camera of the Strandbox goes behind the monster (`mod/flycam.h`, `mod/spectate.h`), the stick says where it goes from there, and `mod/beast.h` makes a place and a heading of that, with the speed, the bend and the
weight of its kind. Every frame the body is put there with the game's own setters (as the shared story bosses are, `mod/catchercopy.h`), and the controls of its animations are set as its own mind would set them, so that it walks and does not glide.
Sam is held on its back. A strike has a wind-up, a place where it lands and a time to rest: enemies on foot under it are knocked out, players near it are thrown, and lose blood where one player is the monster.

A fight of the game ends when the porter leaves its territory. The territory of a monster that is led is 20 km wide.

## With others

- **A machine** is driven in its driver's game. Its place comes as every vehicle's does; the drive message (`mod/drivewire.h`) says what it has besides its engine: parts, wheel size, wagons, how far the wings are out, how hard the jets burn. A machine with
  jets, wings or a cushion gets no driven follower in the others' games, since no vehicle of the game moves like that: the display vehicle is put where it is.
- **A leap** needs nothing: Sam is where he is.
- **A monster** is led in one game. It tells the others its place and the controls of its animations twenty times a second (the enemies' animation messages, `mod/enemyanim.h`), with the number of its strikes and where the last one landed. Their copy sleeps too and
  goes where it says. Two who climb on at once: the lower player number has it, in every game. Not heard of for a second and a half, it is free again.

## Rules

- `powers` (server): `jobs` (the default: only what a job gives) or `on` (everyone can leap 80 m, once more in the air, and glide, and any vehicle changes between road, giant wheels and wings; everywhere outside a run).
- What a job gives ends with the job, and with whatever takes Sam away from it: a cutscene, a load, a voidout.
