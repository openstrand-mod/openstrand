# Drawing over the picture

What OpenStrand draws over the game's finished picture, and when. For players and contributors. Status: Experimental.

| Where | What | Code |
|---|---|---|
| The title screen | A card at the lower left: whose game this is, what Continue and New Game do now, who else waits there. A guest reads that Continue waits for the host. | `mod/cards.h` |
| Any job while it is played | Its places in the world (`mod/arena.h`): a ring with a glow for each capture zone in the colour of who holds it, with its name and state; the next checkpoint or finish under a light; before the start, the start. From 700 m on |
| Any other job | The clock at the top with the best time, what to do now and how far, the place in a race, the checkpoints done; at each checkpoint how far ahead of the best run or behind; at the end the time |
| The best run | A light that runs the best run beside you, with its player's name ([jobs.md](jobs.md#the-best-run-to-run-against)) |
| A points match | The scoreboard at the top: your side first, the clock, the points to win; under it whether you hold the zone; in the middle the seconds until you play on, and who won. The run's caption is left out while it is drawn. | `mod/cards.h` |
| Building from the air | The [Strandbox](strandbox.md)'s screens. | `mod/creator.h` |

**Drawing over the game** in the launcher (**Settings**, **Group settings**, **Show every setting**; `overlay` in `mod.json`) turns all of it off; the game's own captions say the rest. It needs the game's DirectX 12 picture;
where it cannot draw, nothing is shown and the log says why (`OVERLAY`). The card is not shown over the title's lists and questions.

How it draws: `mod/overlay.h` (on the game's present thread, no waiting, no game memory read) and `mod/overlay_ui.cpp`. Pictures without the game:
`build/overlay-shot host|guest|match|out|won`. Tests: `cards-test`.
