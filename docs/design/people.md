# People in a job

Somebody who stands there, calls out to you, tells you what happened and asks you something. What you answer can open a gate, bring enemies, change the light or end the job. For contributors. Status: In development, not in a release.

## What it is for the player

1. Take somebody from the shelf **People** in the [Strandbox](../players/strandbox.md) and put them down: a prepper, a doctor, a guard, somebody from the story.
2. Give them a **Pose**: standing, arms folded, leaning, sitting on a crate, waving. **Turns to you** lets them look at whoever comes near.
3. Write what they say, line by line, and up to three **Answers**. **Calls out** is what one reads over them from afar.
4. Link them with an area's enemies, a gate or whatever else can be told: it happens when somebody has heard them out, or when somebody gives that one answer.
5. **Has to be talked to** makes it part of the job.

Whoever plays walks up to them and presses **J** (Y on a controller). They speak in the game's own dialogue, so it works with keyboard and controller.

## Whose body it is

One of those that players can appear as (`common/characters.h`, [character-choice.md](character-choice.md)): the game's own cutscene actors, more than 80, all on the skeleton Sam has. A job names one by its key, `person:prepper`. Left out are Sam himself, who is whoever plays, the bodies with nothing on, and the child.
`charbody.h` makes, checks and removes them, as it does for a player's character; `charpose.h` latches the body's own bones and puts it into the animate hook. Nothing touches them and nothing hurts them.

No more than 24 stand at once, of 10 different looks, the nearest first, within 160 m. A job holds 40.

## How they move

These bodies have no movements of their own, and none of the game's may be in this repository. So a pose is made by rules, in the frame it is needed (`mod/acting.h`, pure):

- A pose says where the hips are, where each hand and foot goes, which way palms, elbows and knees point, and how the back bends. Two bones to a point is simple geometry, so the hand of a tall body and that of a small one reach the same brow, and feet stand on the ground.
- On top of it everybody breathes, shifts their weight and moves their head a little, each in their own time (`seed`).
- **They look at you:** eyes, then neck, then a little of the back, no further than a neck goes, no quicker than a head turns. Not at somebody behind them.
- While they speak to you they use their hands.

A pose is about thirty numbers in `ask()`. A new one is a new line in `personkinds.h` and a new case there.

## Talking

The nearest one who has something to say, within 2.6 m. The dialogue is the game's own (`mod/dialog.h`): the line, **Go on**, and at the last line the answers, or **Goodbye**. Walking away from it is no answer.

Whoever heard somebody out tells the others (job event 19, `talk`: the low six bits are which of the job's people, the next two the answer, 0 for none). So in a convoy one talks and it counts for everybody; in a race everyone talks for themselves.

## In the document

```json
{"id": "p1", "asset": "person:prepper", "at": [1145, 149, 295], "yaw": 180, "pose": "folded", "name": "Old Marta",
 "talk": {"lines": ["You made it.", "The bridge is out. Will you go round?"], "answers": ["I will", "Not today"], "call": "Over here!"}}
```

- `pose` left out is standing; `"looks": false` is for somebody who does not turn to you; `lift` (decimetres) puts them on a crate.
- A trigger's `{"talk": "p1"}` comes true when somebody has heard them out, `{"talk": "p1", "answer": 2}` when they gave that answer. It may be one of several conditions.
- An objective `{"talk": "p1"}` is done when they have been heard out.
- Up to 8 lines of 240 characters, 3 answers of 48, a call of 60. Such a job is format 6.
