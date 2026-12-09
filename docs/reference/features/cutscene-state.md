# Cutscene state

Which cutscene each player is in, read from the game and named from the story tables, so the group knows who is in the same one.
Engineering reference, for contributors. Paths are relative to the repository root; a file name without a folder is in `mod/`.
Configuration key: [configuration.md](../configuration.md). Status: In development, see [STATUS.md](../../../STATUS.md).
The layouts and addresses are in [game_offsets.md](../../../mod/game_offsets.md#cutscene-state-per-player). The reader's
layouts and the "same cut" rule come from Stranded Together (TrollTaylor/stranded-together@937adbe), credited in
[CREDITS.md](../../../CREDITS.md); the cutscene names are the story tables of `data/story/` (same credit).

Configuration: `cutscene_state` (on by default; read only; used when the server connection is on).

- [What it does](#what-it-does)
- [Reader](#reader)
- [Group view](#group-view)
- [Names](#names)
- [Limits](#limits)
- [Live checks](#live-checks)
- [Tests](#tests)

## What it does

Each tick of the cutscene vote (`mod_runtime_cutscene.cpp`) the game reads the local player's cutscene: the kind from the game
state flags (movie, in-game cutscene, cutscene; the private room one walks in is none) and the sequence behind the player's
entity with its root GUID, frame, stop frame, next frame and parent (`cutstate.h`). It writes nothing to the game and calls
no game function. Nothing is said to the server that the vote does not already say.

## Reader

- `verify` checks the six functions it depends on against the pinned bytes (behind the executable hash pin) and that the sequence
  bound test uses the sequence type and the component lookup the reader replicates. When they differ the reader is off, with one
  log line and a refusal in the mod's status.
- `read` follows the game's own component search by reads. A failed read is never a zero that looks like a value; `why` says
  what was not read.
- The `Tracker` holds the reading steady: the kind falls to none only after 300 ms without one, and the root is the last non-zero
  GUID of the cutscene (the root's resource is often not loaded in the first moments).
- With the root known, a real-time scene's identity for the cutscene vote is the root GUID's key (`IdSource::SequenceUuid`) in place of
  the labelled fallback (the story segment), so the key is the same on every game that plays it. Until the root is known the
  fallback waits 1.5 s beyond its usual settle time. A movie keeps its movie resource.

## Group view

The server hands out each player's `cutscene` entry (key, state). `GroupView` (`cutscene_game.h`) feeds `cutstate::Together`
with the players whose state is in, voted, waiting or skipping, by their key and when it was first heard. Two players are in the
same cutscene when they say the same key within 5 s of each other (a chain for N players). The info log says, when the shape
changes, how many other players are in this cutscene and how many in another, and the `CUTSTATE` log lines name the cutscene.

## Names

`cutnames.h` finds a root GUID in the runtime cut roots of `data/story/native/story_catalogue.hpp` (name, class, mission) and
else in the cutscene table. It also maps the vote's wire key back to a name for each kind, so one game can name the cutscene
another player is in.

## Limits

- The Cutscene bit is also set at the delivery terminal and the results screen, so this reader names scenes and groups players;
  it is not a presence gate (`isInCutsceneOrLoading` is unchanged).
- A cutscene whose root is never loaded is identified by the fallback, as before.

## Live checks

1. In a cutscene, `CUTSTATE` shows kind and a root GUID, and the name when it is in the tables. Expect a frame that rises toward the
   stop frame.
2. Two games watch the same cutscene: both log the same root GUID and `CUTVOTE identity=SequenceUuid` with the same id.
3. One game opens the pause menu or loads while the other stays in: the second one's log shows the other player in another cutscene or none.
4. In the private room, at the delivery terminal and on the results screen: kind none (or the screens as before), no CUTSTATE flicker.
5. Mutate: after a long cutscene ends, the kind falls to none within about 300 ms and the root is forgotten.

Live (2026-12-10, two games on one group server, the first order's hand-in and its cutscene chain): checks 1 and 2 hold. `CUTSTATE` gives the
kind, `root` with its GUID, the name and the story row (`sqCs00S00500_SequenceNode_Sequence (story, mission 10, row 5 cs00_s00500)`) and
`frame 1/10814`; both games log the same root GUID (`f2dc44f555ac42d5a43d58474feb9b2b`) for it, and their `CUTVOTE identity=sequence-uuid` ids
are equal for every scene of the chain (12 occurrences, one `movie-uuid`). Seen: the kind is `movie` for the first moments of a scene and
`cutscene` once the sequence is found; a scene's first line can say `root unknown (no sequence component)` (the sequence is not bound yet; the line was written once, so a root read a moment later was never logged: since 2026-12-10 a root that comes after the cutscene began gets its own line, `CUTSTATE cutscene no N root ...`, once per root);
the group line names the other player's scene (`1 other player(s) in this cutscene`, `1 in another`). The frame was read once per scene (the
line is written when the kind or the scene changes), so a rising frame is not shown in the log; read it from memory when it matters.
Not run: checks 3 to 5.

## Tests

`cutstate_test.cpp` (fake memory, 11 mutants), `cutnames_test.cpp` (2 mutants), `cutscene_game_test.cpp` (the root identity and the
together view), run by `make cutstate-test cutnames-test cutscene-game-test` in `mod/`.
