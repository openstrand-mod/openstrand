# Scenery that moves

Platforms that go there and back, lifts, doors, drawbridges, beams that sweep round: any piece of the game's scenery in a job can move, all the time or when something happens. For contributors. Status: Experimental, since v0.9.0; along a route from v0.10.0 on. What was seen of it: [VERIFICATION](../VERIFICATION.md#moving).

## What it is for the player

1. Place a piece of scenery in the [Strandbox](../players/strandbox.md) and choose how it moves: **There and back**, **Like a door**, **Like a drawbridge**, **Round and round**, **Like a mill**, **Like a wheel**, **Along a route**.
2. Set how far, how long it takes, how long it rests at both ends, and whether it moves all the time or only when told.
3. What is told moves by a trigger, like everything else in a job: somebody walks into an area, a boss is beaten, a time is over.

Whoever stands on a piece goes with it. Everyone in the run sees it at the same place at the same time.

## How it works

- `mod/motion.h` (pure) says where a piece is so long after the run began. A motion is a shift (on, to the side, up, as the piece faces) and a turn about a line (upright, the way it faces, or across that; through its middle or one of its edges).
  - **Slide**: there in so many seconds, a rest, back, a rest, for ever. It sets off and stops gently.
  - **Round**: so many degrees in so many seconds, for ever, about its own middle or a place beside it.
  - **Route**: along one of the job's paths (`mod/track.h`): through its points, round where they turn, at an even pace, slower at its ends. The piece stands to the route all the way as it did at its beginning; it climbs and falls with it, unless it stays level. Several pieces may name the same path: they go as one, with one
    pace, and what tells one tells all of them (`scenejob::along`, `tell`). With `train` each follows it by itself, as far behind as it stood to the beginning; before the first point and after the last the route goes straight on for that.
    What does not stay level goes over the land and not through it (`track::Bed`): between two points of a route the land has rises and dips of its own. Every game looks at it bit by bit, a little ahead of whatever comes (2 m from the route it is followed all the way, from 3.6 m on the route itself counts: a bridge, the sky), evens it out over a few metres and puts each pair of wheels on it. The land is the same in every game, so the truck is too.
  - **Decks** (`mod/decks.h`). What the game only ever showed from far away has nothing solid: a freighter in the sky could not be stood on. Hidden pieces of road (`Want::hidden`: the game's own way to hide such an entity, and then each body its own layer back) stand where its deck, its hatches and its sides are, and go where it goes.
  - Nothing takes a player into a hillside or through a wall that does not move itself: before he is carried or pushed a ray at his chest and one from over his head look whether there is room. Else he stays where he was, and it goes on without him.
  - **Told**: a trigger of the job names it (`{"move": ["o3"]}`). It goes there when it is told; it comes back after its rest, or with no rest when it is told again. Told on its way there it goes on; told on its way back it turns round where it is.
- Nothing about it is sent while it moves. Every game knows how long the run has gone on, so all of them have it at the same place. That a trigger was set off goes to everyone in the run anyway, and each game tells the piece then: in a convoy, and in a race as well, where
  triggers are otherwise each player's own. The same bridge is down for all of them.
- `mod/mod_runtime_movers.cpp` moves the pieces in every frame with the game's own function that puts an entity elsewhere with all it has: meshes and collision bodies together (`game_offsets.md`, "Scenery at will").
- **Who stands on one.** The game does not take Sam along: the ground slides away under him (live 2026-12-25). Its mover knows where the floor under him is, but not whose (`HumanoidMover` +0xb8 is empty on these pieces). So the mod casts a ray down from his feet; what it meets is a collision body, and that body belongs to a piece or it does not. He is then moved by as much as the piece was, in the same frame, and keeps walking on it as he likes.
  His place and his capsule's are set with the game's own setters (`passenger.h`, `Api::along`), not with its teleport: that one's message takes the speed out of the mover (`+0x140`) in every frame, so nobody could jump from a platform that moved, and whoever came down on one hung half a metre over it (live 2026-12-25).
- **When what he stands on goes.** After a job is done its scenery stays where it is while he is seen from before him, and then it goes. Whoever stands on a piece that goes, and has more than 2.5 m under it, comes down unhurt (`Runtime::letDown`: the flight of a leap with no speed; at the wheel nothing hurts him until he is down). The same when a
  piece is somewhere else at once, and for a builder who took away what he stood on. Without it he fell from a ship in the sky, and the game, which remembers where he last stood, set him up there again each time (live 2026-12-25).
- **Who stands in its way.** The game's walker takes no notice of a solid thing that is put elsewhere: a lift goes up through him, a beam sweeps through him (live 2026-12-25). So in every frame the mod asks for each piece near him: seen from the piece, has he come into it? A ray from where he would be if he had gone
  along with it to where he is meets the piece or it does not, at three heights. If it does, he is pushed out of it the way it goes; from 3.2 m/s on he is thrown (`leap.h`, the flight a monster's blow gives him: no fall hurts).
- In the air he keeps the speed of what he jumped off.
- Enemies plan their ways over the ground as it is when a piece is placed. A piece that moves all the time is left out of that: planning anew in every frame would cost more than it is worth.
