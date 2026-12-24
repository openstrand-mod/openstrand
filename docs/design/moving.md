# Scenery that moves

Platforms that go there and back, lifts, doors, drawbridges, beams that sweep round: any piece of the game's scenery in a job can move, all the time or when something happens. For contributors. Status: In development, not in a release.

## What it is for the player

1. Place a piece of scenery in the [Strandbox](../players/strandbox.md) and choose how it moves: **Slides**, **Lifts**, **Swings like a door**, **Tips like a drawbridge**, **Turns round**, **Circles**.
2. Set how far, how long it takes, how long it rests at both ends, and whether it moves all the time or only when told.
3. What is told moves by a trigger, like everything else in a job: somebody walks into an area, a boss is beaten, a time is over.

Whoever stands on a piece goes with it. Everyone in the run sees it at the same place at the same time.

## How it works

- `mod/motion.h` (pure) says where a piece is so long after the run began. A motion is a shift (on, to the side, up, as the piece faces) and a turn about a line (upright, the way it faces, or across that; through its middle or one of its edges).
  - **Slide**: there in so many seconds, a rest, back, a rest, for ever. It sets off and stops gently.
  - **Round**: so many degrees in so many seconds, for ever, about its own middle or a place beside it.
  - **Told**: it goes there when it is told, and back when it is told; from wherever it is.
- Nothing about it is sent while it moves. Every game knows how long the run has gone on, so all of them have it at the same place. What a trigger tells a piece goes to the others like every trigger's action does.
- `mod/mod_runtime_movers.cpp` moves the pieces in every frame with the game's own function that puts an entity elsewhere with all it has: meshes and collision bodies together (`game_offsets.md`, "Scenery at will").
- **Who stands on one.** The game does not take Sam along: the ground slides away under him (live 2026-12-25). Its mover knows where the floor under him is, but not whose (`HumanoidMover` +0xb8 is empty on these pieces). So the mod casts a ray down from his feet; what it meets is a collision body, and that body belongs to a piece or it does not. He is then moved by as much as the piece was, in the same frame, and keeps walking on it as he likes.
- Enemies plan their ways over the ground as it is when a piece is placed. A piece that moves all the time is left out of that: planning anew in every frame would cost more than it is worth.
