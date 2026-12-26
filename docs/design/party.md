# Portals, strands, ropes, shoving and catching

Things for jobs that are only about the fun of moving, and of meeting each other. For contributors. Status: Experimental, from v0.10.0 on; what was seen of it: [VERIFICATION](../VERIFICATION.md#portals).

## What it is for the player

- **Portals** are on the shelf **Forces** in the [Strandbox](../players/strandbox.md). Place two, and they belong together: whoever goes into the one comes out of the other, with the speed they had, on foot, in the air or at the wheel. One that lies on the ground and one that stands in a wall turn a fall into a shot. **Leads to** links them otherwise: one way only, or three in a ring.
- **Strands** are something everyone can do in a job (**Strand** in its settings). Press the jump key once more in the air and hold it: a strand holds on to what you look at and pulls you there. From something over your head you swing; hold **W** for more of it and let go on the way up. Hanging still, **W** and **S** take you up and down it. Let go, and you fly on.
- **Shoving** too: the key for a blow (**V**) throws whoever stands before you a few metres. It hurts nobody.
- **Tied together**: everyone is on one rope. Whoever falls hangs from the others, and climbs up again with **W**. Ready job: **On one rope**. (Not in v0.10.0 yet.)
- **Shared pain**: when one is hurt, all are. It never kills anybody. (Not in v0.10.0 yet.)
- **They catch each other** (in the job's settings, for whoever plays against the others). Whoever starts the job catches first, once the others have had their head start; a touch is enough. **One at a time**: whoever is caught catches next. **It spreads**: they catch too, and the last one who is free wins. Every second in which one is free is a point. Whoever catches goes about in a red light.
- **Hide and seek** with it: nobody sees the names of the others, on the display or over their heads, and whoever seeks stands in the dark until the head start is over.

## How it works

**Portals** (`mod/portals.h`, pure). A portal is a ring with a front. Every frame the way of somebody's middle, or of a vehicle's, since the last frame is held against each ring; what crosses it is seen from the other one, half a turn about its upright: place, speed and the way they look. So what goes in on the left comes out on the left as one looks that way, and in at the back is out at the back. One that lies on the ground is touched with the feet, one that hangs over him with the head, and whoever steps over the rim of one that lies falls in. Nobody comes out slower than 3 m/s, or nearer than 0.7 m to it. For a third of a second after it no portal counts, or two that face each other would throw him to and fro.
On foot he is put there and thrown with that speed ([leap.h](../../mod/leap.h)), so no fall hurts, and his BB stays calm (`Runtime::wildBaby`: its stress does not rise in the air, and what the game puts on its list of worries for the landing, 2.5 points a second for 40 s, all of its nerves, is over before it counts); a vehicle is moved by the game, which takes a frame or two, and is given its speed until it is there (`Runtime::partyFrame`).
For the clock and the track a portal is a way like any other: `jobs::wayBetween` is the shortest way from one place to another through them, and what is a teleport to everybody else is none to whoever took one.

**A strand** (`leap.h`, `Leaper::hang`). At the press a ray goes from the camera through the middle of the picture, with a few beside it, for a tower far off is thin. What it hits, 4 m to `strand` metres away, is what it holds on to. Hits it nothing, or only ground lower than he is, a fan of rays looks for what hangs over his way, more than 38 degrees over him and with room under it to swing through: whoever looks where he goes swings all the same.
More than 38 degrees over him he swings: the strand is no longer than it is, what he has away from it is gone, the rest is a pendulum's. It gets shorter by itself where he would come nearer than 2.5 m to the ground, and forward pushes him on up to 27 m/s, less and less: from strand to strand he is not to get quicker without end. Else it gets shorter by itself, up to 34 m/s, and he with it. It lets go 2.3 m before what it holds on to, with a hop that takes him over an edge, or when a wall has held him up for 0.7 s.
The others see it: event 24 of a job says which way it goes from him, a degree each way in one number (`shove.h`, `strandWord`), and their games look for themselves what is there.

**A rope** (`mod/tether.h`, pure). Those of a run are tied in the order of their numbers, `tied` metres from one to the next; in a match with sides each side by itself. Nothing is sent: every game moves its own Sam only, and goes by where it sees the others. He is held by a neighbour with ground under his feet, or by one who hangs himself from somebody who has; of two by the one further away. When nobody stands, nobody is held.
Past the end of the rope, with nothing under his feet, he hangs from it (`Leaper::hang`, as on a strand that swings): it takes him in again where it ran out too far, forward and back take him 2.6 m/s up and down it, and along a wall he goes. On the ground, 0.8 m further than it is long and on his way off, it pulls him back with a hop. If something solid is between him and whoever holds him, the rope lies over the edge he fell from: he hangs right before the place he stood on last, and steps back on to it (`tether::bent`).
Whoever drives or rides is on no rope, and neither is one who is 25 m further off than it is long (a load, a journey). While he hangs, `falls` does not count.

**Shared pain** (`mod/pain.h`, pure). Every game looks at its own Sam's blood ten times a second. What he loses, from a hundredth of all of it on, it says (event 28, thousandths), at most every 0.6 s; the others take `pain` percent of that from theirs, down to 12 percent of all of it and no further. What another's pain took from him is not said again. Healing is not shared.

**A shove** (`mod/shove.h`). His game sees who stands within 3.4 m before him and tells them (event 23). Theirs checks that he is near enough, and throws them away from him. Falls hurt nobody in such a job's flights.

**Catching** (`mod/chase.h`, pure) is a points match of its own kind. The game of whoever catches says whom he touched (event 25): within 2 m, not in the first 3 s after he was caught himself, and not the one who had him for 7 s. All games go by that. Who catches first is the player the run's number comes from, or the first of them by number once he has left.
While the head start lasts, games still find each other, and the one who catches first is chosen anew with everybody that comes; once it is over, that one says so once (the same event, naming themselves), and from then on it stands.
Whoever comes later hears it from each of those who catch, and waits up to 10 s for that before it goes by its own choice, so nobody is caught by somebody who does not catch. A match is over when its time is, or when it has spread to everybody.

**What waits to be sent.** A game sends a few events a second. Where a strand holds and how the points stand are only worth their last word, so a new one takes the place of the one that still waits; that somebody was caught goes before everything else (`Glue::queue`).

**Scenery along a route** is described in [moving.md](moving.md).

**What only goes with somebody** (`mod/escort.h`, pure): a piece of scenery along a route with `with`, so many metres. It goes on while somebody is that near to it, a quarter quicker for each one more and never more than twice as quick, and stands while an enemy is within 8 m of it (`Runtime::tickParty`, `foesUp`). Where it is does not go by the
clock then, so the games have to agree: each works it out by whom it sees beside it, and the game of the first of those by number says every 1.5 s, and when it stops, how far it is and whether it goes on (event 26: route, one bit, 2048 steps of its length). The others make up what they are off bit by bit, or at once from 20 m on.
Whoever joins later hears the last such event. The objective `{"escort": "o3"}` is done when it is at the end of its route; a route that goes round is gone round once.

## In the document

```json
{"objects": [
  {"id": "in", "asset": "portal", "at": [50, 0, 0], "yaw": 270, "to": "out"},
  {"id": "out", "asset": "portal", "at": [800, 20, 0], "radius": 5, "yaw": 90, "tilt": -30, "lift": 12, "strength": 200, "to": "in"}],
 "powers": {"strand": 120, "shove": 12}}
```

- `radius` 2 to 20 m, `tilt` -90 (it looks down) to 90 (it lies on the ground), `lift` its lower edge in decimetres over its place, `strength` how fast one comes out in percent of one's speed. Without `to` it is shut: one can only come out of it.
- `strand` 20 to 300 m, `shove` 3 to 100 m; 0 or left out: none.
- `tied` 5 to 60 m from one player to the next; 0 or left out: no rope. Such a job is format 8.
- `pain` 10 to 100 percent of what one loses, for all the others; 0 or left out: everybody only feels their own. Format 8 as well.
- `{"points": {"to": 10000, "seconds": 300, "catch": "spread", "hide": true, "lead": 30}}` is a stage's objective: `catch` is `tag` or `spread`, `lead` the head start in seconds (0 to 120; 10, or 30 with `hide`). It needs `seconds`, 30 or more, and goes without `teams`.
- Such a job is format 7.

## Not done

- Enemies and thrown things do not go through portals, and nothing is seen of the other side.
- Nobody is asked whether he agrees to be caught when his own game saw it otherwise: the game of whoever catches decides.
- Two portals far apart (over about 500 m) may lead to land that is not loaded yet.
