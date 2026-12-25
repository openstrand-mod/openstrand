# The light of a job

A job that plays at night, in the red of an alarm, in the gold of an evening, and lamps that shine in it: how it is made, and what is known about it. For contributors. Status: Experimental, since v0.9.0; what was seen of it: [VERIFICATION](../VERIFICATION.md#night). In v0.9.0 the lamps that stand in a job stayed dark; they shine from v0.10.0 on.

## What it is for the player

See [The light](../players/strandbox.md#the-light) in the player's guide: seven lights on a shelf of their own, for the whole job or from a place on, and lamps among the scenery that shine.

## Why it is not the time of day

The game has a clock, and the mod can hold it at an hour (`mod/daylight.h`). It changes nothing worth offering: the open world has one light whatever the hour says. Seen 2026-12-23: hours 0 to 3 a little darker, all others like noon.

## How it is made

Three things, together or alone:

- **How much light there is, and its colour** (`mod/ambience.h`). The game blends its light cycles, the hour's and the weather's, into one state for every frame. That one function is wrapped. One number of the state is the sun as it is before the air scatters it, in red, green and blue:
  sky, clouds, mist and the light on the ground all follow it, each in its share. Taken times 0.03 it is a night, taken times three different factors it is a red or a golden day, and nothing looks painted over. The light on the ground can be raised beside it (`ground`): a dark sky, and one still sees the way.
  In the same state stand the height and the side of the sun, which the game reads in every frame: at 6 degrees it is an evening with long shadows and a golden sky, at 4 below the horizon the world is black, and only what shines by itself is seen.
  No resource of the game is touched. Strands, signs, headlights and lamps are not part of it and stand out.
- **How the picture looks** (`mod/worldlight.h`). The game lays effects over the finished picture of the world, for its fades and its scenes. One more in that list is the mod's: so many stops brighter or darker, and a film of one colour over all of it. The list asks for its weight in every frame, and there the fade
  is worked out.
- **Lamps** (`mod/lamps.h`, `mod/lampkinds.h`). The game's own light nodes, points without shadows, one for each head of a lamp of the scenery; where on the piece it is follows from the piece's size. What draws them is taken from the plainest light file of the game. By full daylight they have a fifth of their strength.

The first two stay in the game for as long as it runs and do nothing while no job has a light. Places in the game: [game_offsets.md](../../mod/game_offsets.md#the-picture-of-the-world).

## What a job says

An action like a song: `{"light": {"to": "night", "seconds": 4}}`, at the start of a stage, at an area, at a checkpoint, for whoever comes or for the whole convoy. A piece of scenery may have `"shine"`: a colour by name, or `off`; without it a lamp shines and nothing else does. A job with one of these is of format 6.
The names are in `mod/lightkinds.h` and `mod/lampkinds.h`; a server and the browser's editor check only that it is a name, so a light can be added without a new server. A game that does not know the name shows its own light, or the lamp's own colour.

In the Strandbox the lights are cards of their own shelf that are not placed: taking one sets the light of the whole job, or from the chosen area or checkpoint on. While the player stays on a card, and while a job with a light is being built, the world shows it.

## What was tried

| | |
|---|---|
| A film of colour alone, without less daylight | Looks like coloured fog: dark things get brighter. Kept for a hint of it (Alarm) |
| Fewer stops alone | Lamps and signs get as dark as the ground they stand on |
| All the numbers of the day's light at once | The ground is taken twice, by the sun and by its own scale, and turns black under a sky that is still bright |
| A lamp made without what draws it | The game ends in the next frame |

## What is open

| Question | State |
|---|---|
| Colours beyond the light: black and white, old film (the game's pictures of colours, 32 to a side) | Found, not tried |
| Shadows from lamps, light that flickers, beams | The game has all three; not tried |
| Stars, a moon, an aurora: the game's engine has a place for each | Not known whether this game fills them |
| Xbox app version | The picture's effect, the day's light and the sun's place were found in its executable, and their first bytes are checked before anything is changed; not seen there. Lamps do not shine there |
