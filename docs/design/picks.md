# Things to pick up

Crystals to collect, and things that make whoever goes through them quicker, larger or unhurt for a while. For contributors. Status: Experimental, since v0.9.0; what was seen of it: [VERIFICATION](../VERIFICATION.md#pick-ups).

## What it is for whoever builds

1. Take one from the shelf **Pick-ups** and place it: it floats where a hand would reach it. Place a few in a row, and people follow them.
2. **Crystals** have a colour. Those of one colour belong together: link one of them with a gate, enemies or a camera, and that happens once all of that colour are collected.
3. A job with crystals is done once they are all collected. The rules say how many are enough, or that none has to be (row **Crystals to collect**).
4. In a match a crystal is worth points (**Worth**), and it can be there again after a while (**Comes back after**).
5. Power-ups: **Big leaps**, **Fast feet**, **Shield**, **Blood**, **Giant**, and a **Surprise** that is another one of them each time.

## What it is for whoever plays

Nobody presses anything: go, drive or fly through it. What one has and for how long is shown under the middle of the picture. Who is down, or in the Seam, has nothing of it any more.

| Played as | Who has what |
|---|---|
| A convoy | What one takes is gone for all of them and counts for all; what it gives is for the one who took it |
| A race | Everyone has their own, as if nobody else were there. A power-up can be **for whoever is first** |
| A match | Whoever is there first has it, and the points |

Where the nearest crystal is, nobody is told; how far it is, is.

## In the document

```json
{"id": "o4", "asset": "pick:crystal", "at": [1140, 171.5, 250], "lift": 30, "back": 20, "worth": 10, "tint": "red"}
{"id": "o5", "asset": "pick:leap", "at": [1152, 171.5, 250], "back": 30, "first": true}
```

- Assets: `pick:crystal`, `pick:leap`, `pick:speed`, `pick:shield`, `pick:blood`, `pick:giant`, `pick:surprise`. `at` is the ground under it, `lift` how many decimetres it floats over it (11, left out; 0 to 2000).
- `back`: seconds until it is there again, 0 never; without it the kind's own (a crystal never, leaps, speed and surprises 20, shield and blood 30, giant 45).
- A crystal has a `tint` (`gold`, left out, `blue`, `green`, `red`, `violet`, `white`) and is `worth` 1 to 100 points in a match (5). Anything else can be for whoever is `first` in a race.
- An objective `{"collect": "red", "count": 5}`: so many crystals of that colour, or of `any`; 0 all of them.
- A trigger's condition `{"crystals": "red", "count": 0}`: once so many are collected; `{"picked": "o5"}`: when somebody takes this one thing.
- At most 300 in a job. Such a job is format 6.

## What the others hear

A player may send two signals a second in all, and a row of crystals is taken quicker than that. So a signal does not say "he took this one": it says of eleven things at a time, for each, whether he has taken it an odd or an even number of times (`picks.h`). A word that is lost is made good by the next one, each is said once more some seconds later, and somebody who comes later is told everything with the last word of each eleven.

Every game sees for its own player what he goes through, and nobody is asked: two who take the same thing in the same moment both have what it gives, and for the job it counts once. In a match both have its points then: for the second or so until each has heard of the other, neither was later.

## The referee

The track of a run has a place where each crystal was taken, so the server's replay of a race finds the same ones ([jobs](../reference/features/jobs.md)): a run past one of them is not finished.

## Code

`mod/pickkinds.h` the words of the document; `mod/picks.h` (pure) what is there, who took it, what the others hear; `mod/jobs.cpp` the document and the run (`Runner::picking`); `mod/mod_runtime_picks.cpp` what it does to Sam and how it looks.
