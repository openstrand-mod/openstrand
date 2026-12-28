# Drawing over the picture

What OpenStrand draws over the game's finished picture, and when. For players and contributors. Status: Experimental.

| Where | What | Code |
|---|---|---|
| The title screen | A card at the lower left: whose game this is, what Continue and New Game do now, who else waits there. A guest reads that Continue waits for the host. | `mod/cards.h` |
| Any job while it is played | Its places in the world (`mod/arena.h`): a ring with a glow for each capture zone in the colour of who holds it, with its name and state; the next checkpoint or finish under a light, and while it is out of the picture an arrow at the edge that points there, with its name and the metres (`overlay::pointer`); before the start, the start. From 700 m on |
| Any other job | The clock at the top with the best time, what to do now and how far, the place in a race, the checkpoints done; at each checkpoint how far ahead of the best run or behind; at the end the time |
| A server's job for the first time | The camera flies along it once ([below](#the-flight-along-a-job)) |
| The best run | A light that runs the best run beside you, with its player's name ([jobs.md](jobs.md#the-best-run-to-run-against)) |
| A points match | The scoreboard at the top: your side first, the clock, the points to win; under it whether you hold the zone; in the middle the seconds until you play on, and who won. The run's caption is left out while it is drawn. | `mod/cards.h` |
| Building from the air | The [Strandbox](strandbox.md)'s screens. | `mod/creator.h` |
| A question to you | A card with the question and its answers ([below](#questions)) | `mod/askbox.h` |
| A shared story order | The story strip, the hand-in card, the cutscene vote card and the wait for a group's yes ([below](#story-cards)) | `mod/hudcards.h` |
| In play | The chat lines and the typing box ([chat](chat.md#on-the-screen)) | `mod/chatfeed.h` |
| F4, P, O, F5 | The [group menu](group-menu.md), and once after a start the card with what happened while you were away | `mod/groupmenu.h` |
| F1 held | The keys page ([The F1 page](help-page.md)) | `mod/help.cpp` |
| Watching a friend | A line at the top with **Stop watching** and **Esc** ([watching](spectate.md)) | `mod/mod_runtime_cards.cpp` |
| X held | The quick chat wheel ([quick chat](chat.md#quick-chat-in-group-play)) | `mod/quickchat.h` |

**Drawing over the game** in the launcher (**Settings**, **Group settings**, **Show every setting**; `overlay` in `mod.json`) turns all of it off; the game's own captions, text and dialogues say the rest. It needs the game's DirectX 12 picture;
where it cannot draw, nothing is shown and the log says why (`OVERLAY`). The card is not shown over the title's lists and questions.

How it draws: `mod/overlay.h` (on the game's present thread, no waiting, no game memory read) and `mod/overlay_ui.cpp`. Pictures without the game:
`build/overlay-shot host|guest|match|out|won`. Tests: `cards-test`.

## Questions

A question that the mod would put on the game's common dialogue comes on a card: its own pages (test mode, travel and
the like) and the story's questions (finishing an order early, cargo from a friend's save). The card shows what it is
about, the question, the answers numbered, and the seconds left where there is a limit.

| Input | Choose | Answer | Not now |
|---|---|---|---|
| Keyboard | Arrow keys | **Enter**, or the answer's number | **Esc** or **Backspace** |
| Mouse | Point at an answer | Click | none |
| Controller | D-pad | **A** | **B** |

Nothing answers for 0.45 s after the card appears. While it is up the game takes no key and no button. It waits while
Sam is not free to answer: in a scene, the pause menu, photo mode, at a terminal, while down or caught, or while another
screen of the mod is open. A card that is not drawn for 2 s where it should be is closed, and the game's dialogue asks
instead for the next 5 minutes.

## Story cards

What [Story orders on screen](story-panel.md) has to say, as cards:

| Card | Where |
|---|---|
| Story strip: the order, its cases and what matters now | Top left |
| Hand-in card, at a terminal | Right edge |
| Cutscene vote card | Top right |
| A group's vote on finishing an order early | Top right, when no cutscene vote is there |

With cards to show and nothing drawn for 4 s, the game's text elements take over for the rest of the session.

## Where the overlay cannot draw

`mod::overlay::trouble()` says why it cannot (empty when it can). Then the mod uses the game's own elements: its common
dialogue for questions, its HUD text for the story strip, panel and cards, its captions for the keys page, the watching
line, the typed chat line and the player list, and the message log for chat lines. There is no group menu. With
`overlay` off the same applies.

## What stands in front

The overlay is drawn over the finished picture, so what stands in front of a ring has to be left out of it. Two rules, while building and while playing:

- **People.** A ring, a wall of light, a line or the best run's light stops at the outline of Sam, his cargo, the other players and the people of the camps near the camera (the nearest ten within 60 m). `mod/silhouette.h` makes
  the outline from the joints of the pose the game has now and from where each case sits; it is read in the same moment as the camera, every frame. `overlay.h` (`Cover`) cuts what is drawn.
- **Hills, rocks and houses.** What lies behind them is drawn faint (24 %), not left out: you have to find it, and to build there. `mod/sight.h` asks the game's own ray, 12 places a tick (about 50 us each), up to 450 m. The light over the next
  checkpoint is not dimmed: it is there to be seen past a hill.

Names, distances and signs stay on top, as the game's own do. Vehicles, structures and grass do not cut anything yet: a truck counts only where the ray meets it.

In a lab copy `outline on STAMP` (the flight's command file) draws the outlines and says where each case sits. Tests: `silhouette-test`, `sight-test`; live: `dskit probe strandfly TAG --steps cover`.

## The flight along a job

When a player stands at the start of a server's job he has not played in this session, the camera leaves Sam, follows the way of the job past every checkpoint, zone and piece of cargo to
its end and comes back, in 7 to 20 s. The places are marked and the job's name stands low on the left. Any key or button ends it, so does the countdown when somebody starts, and so does
harm to Sam. It comes only once he stands still for a moment with nothing pressed, and never for a draft. `job_tour: false` turns it off.

`mod/tour.h` works the way out (pure, `tour_test.cpp`): a curve through the places on the ground, the camera 21 m over it and 34 m behind, its turns evened out to 1.5 radians a second at
most, 62 m a second on the straight. It is the camera of the [Strandbox flight](strandbox.md) with nothing else of it: the world stays loaded around Sam, so what lies further than 1.2 km
from the start is left out.
