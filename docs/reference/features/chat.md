# Text chat

Typed and quick chat through the OpenStrand server. Engineering reference. Paths are relative to the repository root;
a file name without a folder is in `mod/`. The server side: [Text chat](../server-api.md#chat-map-pins-travel-board-colours-and-statistics)). Configuration keys: [configuration.md](../configuration.md). Status:
[STATUS.md](../../../STATUS.md); evidence: [docs/verification/mod.md](../../verification/mod.md).

## Text chat

Configuration: `chat` (off by default; the launcher turns it on for group play).

**Y** or **Enter** in the world starts a line (Enter not just after a list or a dialogue took one, `chat::EnterQuietMs`). **Enter** sends it, **Esc** drops it, and a
game event, a menu or a dialogue ends typing. The Esc that ends a line does not reach the game. Lines go to everyone on the server and are shown as
"Name: text", the sender's own included (so seeing it means the server has it). A game sees only what is said after it joined.

### On the screen

The overlay draws the chat (`chatfeed.h`, `mod_runtime_chat.cpp`): the lines at the left, the newest at the bottom, each for 14 s. While you type, a box
with your line stands under them, and up to nine lines are there (five otherwise). Where the overlay cannot draw, what is typed is on the game's common
telop and the lines come in the game's info log; the same while the Strandbox flight or a covered game display has the picture, and, for the rest of the
session, after 4 s with a line to show and nothing drawn.

While typing, a message hook on the game's window thread takes every key press (raw input and the window messages) away from
the game and turns it into text with the player's keyboard layout; dead keys are not combined. Key releases still reach the
game, so a key held when typing began does not stay down. The mod's own keys do nothing while typing.

The lines travel over HTTP on a thread of their own: `GET`/`POST .../coop/chat` with the `strand_token`
([Text chat](../server-api.md#chat-map-pins-travel-board-colours-and-statistics), read every 2 s, or up to every 10 s when the server asks in a crowd. A line refused is told in the info log (too many lines, chat off). On a
server whose rules say `chat` off, Y only says so. Requires `online_server` and `strand_token`. `chat.h`; `mod_status` has `chat`
(`ready`, `on`, `typing`, `reads`, `sent`, `refused`, `received`). Each change of the line hides the caption and shows it
again in one tick; shown over itself the game would fade the old one out first. The lab's `puppet.chat` takes `open`, `type WORD` (`_` for a
space), `enter` and `esc`, each with the run stamp.

## Quick chat in group play

Configuration: `quick_chat` (off by default; the launcher turns it on unless its box is off).

A quick-chat wheel of eight fixed lines for players without a keyboard in the moment (`quickchat.h`; requires `chat`):
**Ready**, **Wait for me**, **Over here**, **Hello**, **Thanks**, **Need cargo help**, **BTs here**, and
**Follow me**.

- **Hold X** (Y is already taken by text chat; X is free in the game's recorded default bindings and in the mod, checked
  against `keyFree` and refused in `testKeyRefused`) opens the wheel: drawn over the game (`overlay.h` `Wheel`), or as a list in the game's own caption
  where nothing can be drawn over it. Not while the job finder, a menu or the building view has the keys.
- **Pick a line** by moving the mouse, tilting the right stick (read through the game's already-loaded `xinput1_4.dll`),
  or pressing **1** to **8** (keys 1–8 and Esc are swallowed on Windows while the wheel is open so 1–5 do not open the game's
  tool wheel and Esc does not open the pause menu; pure mouse motion is also swallowed so the camera stays still).
- **Release X** sends the highlighted line through the existing text chat path (`POST .../coop/chat`, so it appears in
  the info log as `"Name: line"`) and, in broadcast group play, sends a ping-like relay signal
  (`SignalKind::QuickChat`, [Pings and likes](../wire-protocol.md#pings-and-likes)) to the players near who are shown this porter so it
  also shows over the sender's head on their name tag (`"Name: line"`) for 5 s (`BubbleMs`).
- Releasing X with nothing picked, pressing **Esc**, or entering a game event, menu, dialogue or text chat cancels
  without sending. At most one quick-chat send per second locally; the server's chat and relay signal rate limits also
  apply. With the rule `chat=quick` (the `public` preset) these lines are all a server takes; the main server takes both (`chat=on`); with `chat=off` holding X only tells the player. F1 lists `X (hold)  Quick chat`.

Log lines: `QUICKCHAT on: hold X (Y is text chat)`, `QUICKCHAT opened`, `QUICKCHAT closed`, `QUICKCHAT sent: LINE`,
`QUICKCHAT from NAME: LINE`, `QUICKCHAT held: cooldown`, `QUICKCHAT signal not sent: ...`. `mod_status` has
`quick_chat` (`on`, `open`, `selected`, `sent`, `signals_sent`, `signals_shown`, `active_bubbles`).

Tests: `quickchat_test.cpp` (lines, tag formatting, octants and deadzone, mouse/stick/1–8 picks, instant redraw,
cooldown, Esc/event/neutral cancel, 5 s name-tag bubbles and dedupe) with twelve mutants in `test_game_thread_mutants.py`
(`QUICKCHAT_EVENT`, `_CANCEL`, `_DIGIT`, `_MOUSE`, `_STICK`, `_DEADZONE`, `_COOLDOWN`, `_REDRAW`, `_RANGE`, `_DEDUPE`,
`_EXPIRE`, `_FORGET`); the config rule and `testKeyRefused(0x58)` in `unit.cpp` (`CONFIG_QUICK_CHAT`); the F1 line in
`help_test.cpp`; the wire and relay in `core/tests/broadcast.cpp` and `world/broadcast_test.cpp`; and `test_quickchat.py`
(four fake-world games through the real `openstrand-server`: 1–8 and mouse picks reach everyone's info log and nearby players'
name tags for 5 s, then expire back to plain names, nothing on the far player's tag, Esc and neutral release send
nothing, `chat=off` refuses and tells; the mutant `fake-quickchat.so` fails it).

Seen live on 2026-12-24 with two copies ([verification](../../VERIFICATION.md#strangers)): the wheel, the line in both games in each player's own language, and its bubble. Not seen live: a controller's stick.