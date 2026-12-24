# The light of a job

A job that plays at night, in the red of an alarm, in the gold of an evening: how it is made, and what is known about it. For contributors. Status: In development, not in a release, not offered in the Strandbox yet.

## What it is for the player

1. Choose a light for the job in the [Strandbox](../players/strandbox.md): **Night** and others. The world turns dark while you look at it, so you see what you choose.
2. Or let it change on the way: at an area, at a checkpoint, when the boss comes.
3. Everyone in the job sees it, each in their own game. When the job is over, the light is the game's own again.

The game's own signs, its texts and the cards of the mod keep their colours: only the world changes.

## Why it is not the time of day

The game has a clock, and the mod can hold it at an hour (`mod/daylight.h`). It changes nothing worth offering: the open world has one light whatever the hour says. Seen 2026-12-23: hours 0 to 3 a little darker, all others like noon.

## How it is made

Two things, together or alone:

- **How much light there is** (`mod/ambience.h`). The game blends its light cycles, the hour's and the weather's, into one state for every frame: sun, sky, clouds, what they throw back. That one function is wrapped, and each cycle's share of the light is taken times an amount.
  Nothing else in the state is touched, and no resource of the game. Lamps, signs, headlights and the glow of things are not part of it: in a dark world they stand out as they would at night.
- **How the picture looks** (`mod/worldlight.h`). The game lays effects over the finished picture of the world, for its fades and its scenes. One more in that list is the mod's: so many stops darker or brighter, and a colour over it. The list asks for its weight in every frame, and there the fade is worked out.

Both stay in the game for as long as it runs and do nothing while no job has a light. Places in the game: [game_offsets.md](../../mod/game_offsets.md#the-picture-of-the-world).

## What a job says

An action like a song: `{"light": {"to": "night", "seconds": 4}}`, at the start of a stage, at an area, at a checkpoint, for whoever comes or for the whole convoy. A job with one is of format 6. The names are `mod/lightkinds.h`; a server and the browser's editor check only that it is a name,
so a light can be added without a new server. A game that does not know the name shows its own light.

In the Strandbox the lights are cards of their own shelf that are not placed: taking one sets the light of the whole job, or from the chosen area or checkpoint on. While the player stays on a card, and while a job with a light is being built, the world shows it.

## What is open

| Question | State |
|---|---|
| Which of the world's lights matter, and how little of them is a good night | To be tried in the game |
| What the colour of the picture's edge does when it covers all of it | To be tried in the game |
| Colours beyond a tint: black and white, old film (the game's pictures of colours, 32 to a side) | Found, not tried |
| Lamps that shine: street lamps, fires and coloured lights to place, which a night asks for | How the game makes one was found ([game_offsets.md](../../mod/game_offsets.md#lights-at-will)), not tried |
| Stars, a moon, an aurora: the game's engine has a place for each | Not known whether this game fills them |
| Xbox app version: the picture's effect was looked up; how much light there is was not | Open |
