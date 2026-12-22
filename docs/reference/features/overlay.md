# Drawing over the picture

What OpenStrand draws over the game's finished picture, and when. For players and contributors. Status: Experimental.

| Where | What | Code |
|---|---|---|
| The title screen | A card at the lower left: whose game this is, what Continue and New Game do now, who else waits there. A guest reads that Continue waits for the host. | `mod/cards.h` |
| A points match | The scoreboard at the top: your side first, the clock, the points to win; under it whether you hold the zone; in the middle the seconds until you play on, and who won. The run's caption is left out while it is drawn. | `mod/cards.h` |
| Building from the air | The [Strandbox](strandbox.md)'s screens. | `mod/creator.h` |

**Drawing over the game** in the launcher (**Settings**, **Group settings**, **Show every setting**; `overlay` in `mod.json`) turns all of it off; the game's own captions say the rest. It needs the game's DirectX 12 picture;
where it cannot draw, nothing is shown and the log says why (`OVERLAY`). The card is not shown over the title's lists and questions.

How it draws: `mod/overlay.h` (on the game's present thread, no waiting, no game memory read) and `mod/overlay_ui.cpp`. Pictures without the game:
`build/overlay-shot host|guest|match|out|won`. Tests: `cards-test`.
