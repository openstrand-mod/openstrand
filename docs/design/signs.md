# Signs

Words that stand in the world, written by whoever builds a job. For contributors. Status: Experimental, since v0.9.0; what was seen of it: [VERIFICATION](../VERIFICATION.md#signs-in-a-job).

## What it is for whoever builds

1. Take **Sign** from the shelf **The job**, place it and write what it says.
2. It floats over that place as letters of light. In its settings: another look (a board, an arrow), its colour, how large the letters are, how high it hangs, and whether it turns to whoever reads it or stands as you placed it.
3. A `|` in the text begins a new line, up to three.

A name over a gate, "This way" at a fork, the rules of a match at its start, a joke on a wall.

## What it is for whoever plays

It is there from the moment the job is loaded, as large in the picture as a thing of its size would be, and gone behind a hill, a house or a person. Nothing touches it.

## In the document

```json
{"id": "o7", "asset": "sign", "at": [1140, 171.5, 250], "text": "Down here|and mind the tar", "lift": 25, "size": 6, "tint": "red", "look": "board", "yaw": 90}
```

- `at` is the ground under it, `lift` how many decimetres over it the lowest line begins (25, left out; 0 to 2000).
- `text`: 1 to 80 characters, `|` between lines, three at most.
- `size`: how high a letter is, in decimetres (5, left out; 1 to 100).
- `tint`: `blue` (left out), `white`, `gold`, `green`, `red`, `violet`.
- `look`: `light` (left out: letters of light), `board` (a dark board behind them), `arrow` (three arrowheads under them that run towards `yaw`).
- `yaw`: with it, it stands and shows its front that way; without it, it turns to whoever looks. An arrow always has one.
- At most 100 in a job. Such a job is format 6.

## News on a sign

Seven words in square brackets are replaced by what is true right now, in the language of whoever reads the sign: `[next event]` (its name, and when it starts), `[porters of the week]` (the first two), `[the sides]` (the points of each [side](../reference/features/factions.md) this week), `[the crews]` (the first three [crews](../reference/features/crews.md) of the week) `[players here]` (how many are on the server) and `[the goal]` (how far everybody is with the [goal of the week](../reference/features/porter-level.md#the-goal-of-the-week)). They work wherever a sign does; without a server, or
with nothing to tell, the sign says so. The text around them stays: `Next up:|[next event]`. The words are `signkinds::Live`; `Finder::board` answers from what the list on F11 already knows, so a sign asks the server for nothing.

## How it is drawn

By the picture over the game (`overlay.h` `Sign`), as every ring and label: each letter is a piece of the font's picture on a plane in the world, so it gets smaller, leans and turns as a thing there does. Behind a person it stops at their outline (`Cover`), behind the land and houses it is not
there (`sight.h`). From far away it fades: a letter that would be less than 5 pixels high is not drawn.

## Code

`mod/signkinds.h` the words of the document and its limits; `mod/signart.h` how one becomes a thing of the picture; `mod/overlay_ui.cpp` `World::sign` draws it. `mod/arena.cpp` `signs` puts those of a run into the picture (from the moment the job is loaded), `mod/creator.cpp` those of a draft and the
one in the hand. In the scene (`scene.h`) a sign is a `Kind::Sign` with the options `words`, `look`, `tint`, `letters` and `stands`; the edit lines are `put sign X Y Z [YAW]`, `set look|tint|letters|lift|stands`, and `write TEXT` with one chosen. What it says is translated whole, bars and all, when it is a
sentence of ours (the ready jobs); what a player wrote stays as it is.
