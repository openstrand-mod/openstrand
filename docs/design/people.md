# People in a job

Somebody who stands there, calls out to you, tells you what happened and asks you something. What you answer can open a gate, bring enemies, change the light or end the job. For contributors. Status: Experimental, since v0.9.0; what was seen of it: [VERIFICATION](../VERIFICATION.md#people).

## What it is for the player

1. Take somebody from the shelf **People** in the [Strandbox](../players/strandbox.md) and put them down: a prepper, a doctor, a guard, somebody from the story.
2. Give them a **Pose**: standing, arms folded, leaning, sitting on a crate, waving. **Turns to you** lets them look at whoever comes near.
3. Write what they say, line by line, and up to three **Answers**. **Calls out** is what one reads over them from afar.
4. Link them with an area's enemies, a gate or whatever else can be told: it happens when somebody has heard them out, or when somebody gives that one answer.
5. **Has to be talked to** makes it part of the job.

Whoever plays walks up to them and presses **J** (Y on a controller). The camera goes to the one who speaks, the line is written as it is spoken, and the answers stand under it.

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
- **They are afraid** (`Runtime::peopleFears`, `Gait::duck`): with an enemy who is up within 13 m, or a boss within 45 m, they go down on bent knees with their hands on their head; with a BT within 14 m they crouch and hold a hand over their mouth. Whoever walks goes on in a crouch, whoever sits or kneels stays as they are and moves only their arms. Their eyes are on what they are afraid of. Soldiers, Demens, Cliff and Higgs do not mind, guards only BTs (`personkinds::brave`). Every game decides it by what it sees: it is about how they stand, never where. To talk they come up.

A pose is about thirty numbers in `ask()`. A new one is a new line in `personkinds.h` and a new case there.

## Talking

The nearest one who has something to say, within 2.6 m. The rules are in `mod/talkview.h` (pure):

- **The camera** of the mod's own (the one of the flights, `flycam.h`) goes in three quarters of a second from the game's view to a place beside the line from the face to Sam's head: about 2 m away, never with him in between or with something solid before it, higher for somebody who sits or lies, and over a rock or a crate that would hide all but their eyes. It has a longer lens (42 degrees across) and the ground far behind the face is not sharp
  (`CameraEntity` FOV and its near and far distances, written to the mod's own camera only). While they speak it comes a little nearer. If there is no room for it, or the overlay does not draw, the game's own dialogue (`mod/dialog.h`) is used instead.
- **The words** are written 46 letters a second (19 of Japanese, Chinese or Korean), with a short rest after a comma and a longer one after a sentence. The key writes all of it at once, and again goes on. The answers appear when the question is there.
- **Keys:** Enter, Space, the talk key, the left mouse button or A go on and answer; Up and Down or the stick choose, 1 to 3 answer at once; Esc, Backspace, the right button or B walk away, which is no answer. Meanwhile the game hears none of them, and Sam stands still.
- They use their hands while they speak and nod at an answer.
- It ends at once when Sam is hurt, the run ends or the person is gone.

**Once and for all.** An answer that brought enemies, ended the job or went on to another stage is final (`Runner::says`): after it they tell what they told before, without the question. One that only showed a message, changed the light or moved a piece can be given again, and so can another one. So a "not now" can become a "yes", and somebody at a lift can be asked every time.

What people in the ready jobs say is in English in the document and in the language tables, so everybody reads it in the language of their game.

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

## Walking

Three ways, `walks` in the document (`mod/walkkinds.h`):

```json
{"id": "p1", "...": "...", "walks": {"as": "about", "within": 8}}
{"id": "p2", "...": "...", "walks": {"as": "route", "path": "r1", "pace": "hurry", "wait": 5, "told": true, "answer": 1}}
{"id": "p3", "...": "...", "walks": {"as": "along", "answer": 1}}
```

- **`about`**: around their place, no further than `within` metres (2 to 60). **`route`**: along one of the job's `paths`, as its `mode` says (round again, back, or once), with `wait` seconds of rest at each end. **`along`**: with whoever talked to them.
- `pace` is `walk` (1.35 m/s), `hurry` (2.1) or `run` (3.9). With `told` they set out only once they were heard out, with `answer` only with that one. Whoever comes along is always told.
- `"guides": true`, for whoever is told to walk a route: they wait for the one who sent them, and hurry with them.
- `"shine": "warm"` on any person is a light they carry (the colours of `mod/lampkinds.h`; the light itself is [one of the mod's own](world-light.md), moved with them).
- The objective `{"bring": "p3", "to": "finish"}` (or a checkpoint) is done once they are there. The condition `{"arrived": "p2"}` comes true then too, or, for somebody the job wants nowhere, at the end of a route that is walked once. A job is refused if their way never comes to that place.

**Where they are** is `mod/strolls.h`. On the first two ways it goes by the time since they set out and by nothing else, so every game has them at the same place without a word on the wire: a ghost goes along the way at an even pace, and they go after it, a little quicker when they are late.
**A guide** stops that time: 0 while whoever sent them is more than 13 m behind (until 6 m), up to four times as quick while that one is on their heels (`Guide::rate`). Every game does it by what it sees; when it adds up to more than three seconds, the game of the one who is led tells the others how long they have been on the way.
Whoever comes along follows the trail the player left, never the straight line, so not through a wall he went round. The quicker he is, the more room they leave. If he comes back past them they turn round too, as long as nothing is between (`Trail::shorten`). If he flew, drove or leapt where nobody can walk, they wait until he takes his time again and then come from where he does not look (`Left`).
When the player who leads them drives a truck or a trike, slowly and near them, they take the first free of the places other players ride along in ([passenger.h](../../mod/passenger.h)): the seat in the cab, the back of the truck, and on a trike one behind the driver. They sit there in every frame where that seat is drawn (`Runtime::peopleSeats`), and get out beside the vehicle when he does.

**How it looks** is `mod/walking.h`, by rules like the poses. A foot that is down stays where it is on the ground until it is lifted; where it comes down next is worked out from where the body will be by then, and the ground there is asked for once per step. The pelvis goes up and down, the arms swing against the legs, heels are lifted before the toes, and with more speed it becomes a run with both feet off the ground.
They get up first from a seat, the ground, a knee or their back (`Gait::up`), turn before they go, slow down before they stop, and take the last steps to stand as they should. Over an edge they fall, no quicker than anybody; up to 4 m they climb.
**Round what is in the way** (`Detour`): a look ahead four times a second, over steps and slopes, for a wall, a crate, a rock or an edge; then along it on one side until the straight way is free. After 14 seconds without a way round they go through. Whoever comes along needs none of it: the player went there before them.

**Who says that somebody is there:** the game of the player who leads them, or of the first of those who play; the others only when that one says nothing for three seconds. Three events tell the rest: `talk` (whoever is told goes), `lead` (21: with whom somebody goes from now on, or that they wait) and `arrived` (22). Whoever joins later hears them all, and for how long somebody has been on the way (the high nine bits of `lead`, in twos of seconds).
