# A camera in a job

The camp from above before one goes in, the gate that opens far away, the boss as it comes: for some seconds the picture is what the builder saw, with words under it. For contributors. Status: Experimental, since v0.9.0; what was seen of it: [VERIFICATION](../VERIFICATION.md#cameras).

## What it is for whoever builds

1. Fly to where it looks good, take **Camera** from the shelf **The job** and place it: it stands where you are and sees what you see.
2. **How long** it shows it, **How it moves** (slowly nearer, still, back, to the left, to the right, up, or round what it looks at), how much it sees (**Lens**: wide, normal, long) and the **Words** under the picture. **Show it** plays it at once. **From here instead** takes your view now.
3. Link it like everything else: with an area, a checkpoint, enemies that were beaten, or with what somebody was told ([people.md](people.md)). Several cameras linked with one thing are shown one after the other, in the order they were placed: a scene.
4. A camera that nothing is linked with belongs to **the opening**: whoever stands at the start of the job for the first time sees those instead of the flight along the way ([overlay](../reference/features/overlay.md)).

## What it is for whoever plays

The picture goes dark for a moment, two dark edges come in, and there it is. Sam stands still meanwhile, the game's display is away, and any key ends it. It never takes the picture from somebody who

- drives or is carried,
- is hurt while it is shown (then he is back at once),
- is further than 500 m away from where the camera stands (the world is not loaded there).

Only whoever set it off sees it. What happens in every game (enemies beaten in a convoy, the opening) is seen by everybody in his own.

The run goes on while it is shown, and so does its clock.

## In the document

```json
{"id": "k1", "asset": "camera", "at": [1140, 171.5, 250], "yaw": 340, "tilt": -14, "seconds": 5, "move": "nearer", "lens": "normal", "text": "Their camp. Six of them, at least."}
```

- `at` is where the camera itself is (its height is not the ground's), `yaw` where it looks from north toward east, `tilt` how far up (-89 to 89 degrees).
- `seconds` 2 to 20 (5), `move` one of `nearer` (left out), `still`, `back`, `left`, `right`, `up`, `round`, `lens` `wide`, `normal` (left out) or `long`, `text` up to 160 characters.
- An action `{"show": ["k1", "k2"], "where": "self"}` shows them one after the other. An object that no action shows is part of the opening.
- At most 40 in a job. Such a job is format 6.

## Code

`mod/film.h` (pure): the views of one camera from its first moment to its last, a scene of several, when it is dark. `mod/shotkinds.h`: the words of the document. `mod/mod_runtime_film.cpp`: holds the camera (`flycam.h`, as the flight along a job and a talk do), the keys and what is drawn (`overlay.h` `Film`).
