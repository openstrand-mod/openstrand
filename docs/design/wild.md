# The wild things

Powers for Sam, parts for vehicles, places that pull another way, and games built on them. For contributors. Status: Experimental, since v0.8.0; what was seen of it: [VERIFICATION](../VERIFICATION.md#wild). Nothing here counts for the story, and none of it is on unless a job or the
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
| Huge leaps, bounding on, leaps in the air, gliding | `mod/leap.h`; Sam held at a place that moves every frame, as on a friend's truck (`mod/passenger.h`) | Live: 80 m flat and high, a second leap in the air, 177 m on a glide, always landing unhurt |
| Gravity zones, wells, repulsors, updrafts, slipstreams, pads | `mod/field.h`; for Sam his mover's own share of the world's gravity | Live: a pad set to 120 m threw him 127 m downhill, unhurt; a well holds him, an updraft lifts him 12 m a second |
| Jets that push up to 1,600 km/h | `mod/machine.h`; the body's velocities set every frame; the step's own limits left out (`mod/truckworks.h`) | Live: 434 km/h |
| Wings that fold out | the same; pieces of scenery carried along for the wings (`mod/rig.h`) | Live: a truck over the hills at 220 km/h |
| Giant wheels | the vehicle's own live copy of radius, suspension, gearing and torque; the wheels' joints have a scale | Live: twice and three and a half times their size |
| One truck that changes | the four above on one button (`mod/changer.h`) | Live: all its shapes |
| Human cannonball | a pad with a barrel that follows his look (`mod/leap.h`, `mod/rig.h`) | Live: 210 m |
| Sky islands | scenery raised up to 200 m, solid; leaps and pads between them | The scenery is live since v0.6.0 |
| Sky races | gates in the air (`mod/gate.h`): a checkpoint that stands upright and is flown through | Live: gone through in the air |
| Ride the monsters | a boss of the job whose mind sleeps, moved by its rider (`mod/beast.h`) | Live: titan, whale, lion and octopus are climbed, led, strike and are left again. The titan and the whale with two copies: the other sees it where it is and is thrown by its strike |
| Be the boss | the same with the player inside it; its strikes cost the others blood | Live with two copies: one is the titan and throws the other, they bring it down, both games end the job, and who was it stands there unhurt |
| The floor is tar | the game's own sea of tar (`mod/tarsea.h`): it rises, spreads from the start, or is all bare ground (`mod/jobs.h` `Tar`) | Live: bare ground against rocks, one that spreads, one that rises. With two copies: the last one standing wins |
| Cargo train | wagons that go where the truck has been (`mod/train.h`) | Live: ten wagons through a bend at 40 km/h |
| Giant against tiny | a body drawn at another size, its view and its steps to match (`mod/giant.h`) | Live with two copies: both see both sizes, the giant's view and steps, and who gets under those feet is thrown and out in the end |
| Arms and gear for everyone | the game's own cargo, made in each game for its own player (`mod/cargokinds.h`, `mod/cargoset.h`) | Live with two copies: everyone finds their own, one that was taken comes back, all of it is gone after the job |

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
Sam is held on a joint of it (between the lion's tentacles, before the whale's mask, on the titan's shoulder), and never under the ground when it dives. A strike has a wind-up, a place where it lands and a time to rest: enemies on foot under it are
knocked out, players near it are thrown, and lose blood where one player is the monster. The titan aims: its camera looks past its shoulder, a ring on the ground shows where the blow would land, and the same ring is red in every game while it is on its
way. Its great blow is a rock, held in its hand until it throws (a piece of scenery that is moved every frame, `mod/rig.h`); it lies where it fell for a while.

One that nobody leads sleeps at its place and looks towards the start; left somewhere else, it stays there. The ghost is not led: its fight ends as soon as somebody comes near it.

A fight of the game ends when the porter leaves its territory. The territory of a monster that is led is 20 km wide.

## How the ground turns to tar

The game floods the land round a catcher's fight with a sea of tar, and that sea has numbers of its own: a middle, a radius, a share and a weight (`mod/game_offsets.md`, "The sea of tar"). `mod/tarsea.h` writes them without a fight. It is one flat disc,
as wide as asked (3 km was seen), solid as far as its radius and in puddles for 75 m more, and what stands out of the ground stays dry. A job has three ways of it. **All bare ground:** after a wait everything is tar, and he must stand on something: rocks,
buildings, what the job placed, a vehicle. The game's own layers tell land from the rest. **It spreads:** a circle round the start grows, and he has to keep ahead of it. **It rises:** a level over the start; the edge of the sea is drawn at the nearest
shore of that level. In every one of them he has a second and a half to get out.

## How somebody is a giant

A job says how large everyone is, and whether whoever starts it is a giant. The game draws the bodies: the root joint of each has its scale set after every animation (`mod/animpose.h` `size`), and all they wear and carry comes with it. The collision of
the body stays that of a porter, so a giant does not get stuck between two rocks.

- **The view.** The game's own camera goes on as always, under one of the mod's (`mod/spectate.h`, the pushed camera) that stands as many times as far from the giant's feet, the same way round. Mouse and stick turn the game's camera, and the walking keys go by
  it: nothing about the controls is different.
- **The steps.** The control `Speed` of his animations says how fast his legs take him. `mod/giant.h` goes on from the last place with that speed times his size, over everything lower than his knee and up to anything higher, and the game's own player teleport puts
  him there in every frame. So his feet do not slide.
- **What is under those feet.** Each player's own game looks whether somebody much larger treads on him, or lands beside him: he is thrown, and in a race loses blood. Nothing is sent for it. Enemies on foot are knocked out in the giant's game, as under a monster.
- **Out.** Nothing of this kills anybody. Where who dies is out of the run, he is out of it as his blood would end, and stands there with half of it.

Who started a run is told by the number of its team, which came with the start (`Glue::startedBy`): who joins later knows the giant too.

## With others

- **A machine** is driven in its driver's game. Its place comes as every vehicle's does; the drive message (`mod/drivewire.h`) says what it has besides its engine: parts, wheel size, wagons, how far the wings are out, how hard the jets burn. A machine with
  jets, wings or a cushion gets no driven follower in the others' games, since no vehicle of the game moves like that: the display vehicle is put where it is.
- **A leap** needs nothing: Sam is where he is.
- **A monster** is led in one game. It tells the others its place and the controls of its animations twenty times a second (the enemies' animation messages, `mod/enemyanim.h`), with the number of its strikes, which one is under way and where it lands. Their copy sleeps too and
  goes where it says. Two who climb on at once: the lower player number has it, in every game. Not heard of for a second and a half, it is free again.

## Rules

- `powers` (server): `jobs` (the default: only what a job gives) or `on` (everyone can leap 80 m, once more in the air, and glide, and any vehicle changes between road, giant wheels and wings; everywhere outside a run).
- What a job gives ends with the job, and with whatever takes Sam away from it: a cutscene, a load, a voidout.
