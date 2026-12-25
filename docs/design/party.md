# Portals, strands and shoving

Three things for jobs that are only about the fun of moving, and of meeting each other. For contributors. Status: In development, not in a release and not seen in the game yet.

## What it is for the player

- **Portals** are on the shelf **Forces** in the [Strandbox](../players/strandbox.md). Place two, and they belong together: whoever goes into the one comes out of the other, with the speed they had, on foot, in the air or at the wheel. One that lies on the ground and one that stands in a wall turn a fall into a shot. **Leads to** links them otherwise: one way only, or three in a ring.
- **Strands** are something everyone can do in a job (**Strand** in its settings). Press the jump key once more in the air and hold it: a strand holds on to what you look at and pulls you there. From something over your head you swing; **W** and **S** take you up and down it. Let go, and you fly on.
- **Shoving** too: the key for a blow (**V**) throws whoever stands before you a few metres. It hurts nobody.

## How it works

**Portals** (`mod/portals.h`, pure). A portal is a ring with a front. Every frame the way of somebody's middle, or of a vehicle's, since the last frame is held against each ring; what crosses it is seen from the other one, half a turn about its upright: place, speed and the way they look. So what goes in on the left comes out on the left as one looks that way, and in at the back is out at the back. Nobody comes out slower than 3 m/s, or nearer than 0.7 m to it. For a third of a second after it no portal counts, or two that face each other would throw him to and fro.
On foot he is put there and thrown with that speed ([leap.h](../../mod/leap.h)), so no fall hurts; a vehicle is moved by the game, which takes a frame or two, and is given its speed until it is there (`Runtime::partyFrame`).
For the clock and the track a portal is a way like any other: `jobs::wayBetween` is the shortest way from one place to another through them, and what is a teleport to everybody else is none to whoever took one.

**A strand** (`leap.h`, `Leaper::hang`). At the press a ray goes from the camera through the middle of the picture, with a few beside it, for a tower far off is thin. What it hits, 4 m to `strand` metres away, is what it holds on to. More than 38 degrees over him he swings: the strand is no longer than it is, what he has away from it is gone, the rest is a pendulum's. Else it gets shorter by itself, up to 34 m/s, and he with it. It lets go 2.3 m before what it holds on to, with a hop that takes him over an edge, or when a wall has held him up for 0.7 s.
The others see it: event 24 of a job says which way it goes from him, a degree each way in one number (`shove.h`, `strandWord`), and their games look for themselves what is there.

**A shove** (`mod/shove.h`). His game sees who stands within 3.4 m before him and tells them (event 23). Theirs checks that he is near enough, and throws them away from him. Falls hurt nobody in such a job's flights.

## In the document

```json
{"objects": [
  {"id": "in", "asset": "portal", "at": [50, 0, 0], "yaw": 270, "to": "out"},
  {"id": "out", "asset": "portal", "at": [800, 20, 0], "radius": 5, "yaw": 90, "tilt": -30, "lift": 12, "strength": 200, "to": "in"}],
 "powers": {"strand": 120, "shove": 12}}
```

- `radius` 2 to 20 m, `tilt` -90 (it looks down) to 90 (it lies on the ground), `lift` its lower edge in decimetres over its place, `strength` how fast one comes out in percent of one's speed. Without `to` it is shut: one can only come out of it.
- `strand` 20 to 300 m, `shove` 3 to 100 m; 0 or left out: none.
- Such a job is format 7.

## Not done

- A strand to something that moves stays where that was. Enemies and thrown things do not go through portals, and nothing is seen of the other side.
- Two portals far apart (over about 500 m) may lead to land that is not loaded yet.
