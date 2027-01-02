# The group menu

Design for one in-game menu for everything a group shares: what happened while a player was away, the cargo, the story, what can be taken back, and
the settings. Engineering reference, for contributors. Status: In development (2026-12-28), released in v0.12.0.

- [Why](#why)
- [What the player sees](#what-the-player-sees)
- [Before and after](#before-and-after)
- [What can be taken back](#what-can-be-taken-back)
- [The server's part](#the-servers-part)
- [The mod's part](#the-mods-part)
- [Switches](#switches)
- [Tests](#tests)
- [Phases](#phases)

## Why

The mod tells a group things in many places: a held text panel (`story_panel_key`), text pages of keys and of the mod's health, lines in the game's
notices, a question box with three buttons about cargo, and **F9**, which puts everything that waits on the player's back without saying what it is.
Each line is gone after a few seconds. Who comes back after a week finds a different world and nobody who tells them why.

What the game itself shows stays the game's: labels on cargo, markers on the map, the strip under the order list, prompts at a hand-over, terminals.

## What the player sees

One press of a key opens the menu, the same key or Escape closes it. Mouse, keyboard and controller work on every page, as in the catalogue. The left side has the
pages, the middle a list, the right side what is known about the chosen row and what can be done with it.

| Page | List | Actions |
|---|---|---|
| **While you were away** | What happened since the player was here last, newest first, under *Story*, *Your cargo*, *Your gear*: "Ann finished order 20", "Ben delivered 3 of your cases (order 38)", "A MULE took Ceramics from you", "Your gear is back: 5 with you, 11 in lockers" | Look at it on another page; take it back where that is possible |
| **Cargo** | The player's things by place: *Waiting for you*, *With you*, *In your lockers*, *With others*, *Lying out there*, *Lost* | Fetch one or all, put back, mark on the map |
| **Story** | The orders under way with their cases and who has them; who stands where in the story; open questions with the time left | Answer a question; go along with the group at the next start |
| **Players** | Who is near and on the server, the deliveries under way, the server's name, statistics and rules | Show the way, go to them (where travel is allowed), watch |
| **History** | The last things that happened to the player's cargo and story, and the saves the group kept | Take back; back to the own save at the next start |
| **Settings** | The switches of what is on the screen and what is shared, as in the launcher | Change; what needs a restart says so |
| **Mod status** | What does not work, what waits, what is on | none |

The page **While you were away** opens by itself once after a start if something happened, as a card with at most five lines and the key for the rest. It
never opens over a cutscene, a fight or a loading screen.

## Before and after

No action happens at once if it moves cargo or changes the story. The right side first says what it would do, from the same data the server decides with:

- Fetching: how many things, how heavy they are, which go on the back, which into which locker, and what will not fit.
- Going along with the group at the next start: which orders are then finished, what becomes of the player's gear, whose likes count.
- Back to the own save: which orders are then open again, which things go back.

**Enter** on the preview does it. The server checks everything again: a preview is never a promise about something that changed meanwhile.

## What can be taken back

| What | How | Until |
|---|---|---|
| Things fetched by mistake | They wait again (`aside`) | they are no longer the player's |
| A case the player recycled, used up, broke or lost, his own or another's | It waits for him with the condition it had | seven days; once; rule `cargo_undo`; no longer when he has it again from an older save |
| Going along with the group | The own save at the next start, as the launcher does it | a save has been kept in the history |
| A delivery | Not possible: the order is finished in somebody's game | |

Taking a used thing back makes something out of nothing. Friends who lose cargo to a fault want that; strangers would copy cargo with it. So it is a
rule of the server: on for a server between friends, off for one that is open to everybody.

## The server's part

A **journal** beside the ledger (`world/journal.h`): what happened, to whose things, by whom. The ledger forgets a delivered case after ten minutes; the
journal keeps the line. Events of the same kind by the same player with the same item within ten minutes are one line with a count. At most 4,000 lines
a world and 300 a player, the oldest go first. It is saved in the world file.

| Kind | Said when | Whose |
|---|---|---|
| `taken` | another player takes the player's case from the ground | the case's owner |
| `delivered` | another player hands it in | the owner |
| `given` | a player gives a case to another | who gets it |
| `stolen` | a MULE takes it | the owner |
| `dropped` | it was put down because the player was away too long | the owner |
| `lost`, `gone` | a voidout; broken, used up or recycled | the owner |
| `gear` | a catch-up was settled: how many things were kept, made and wait | the player |
| `fetched` | what waited was given back | the player |
| `story` | the group's save got further, with the orders | everybody |
| `moved` | the owner went back to another save, or chose a side | everybody |

`GET /coop/journal?since=N` answers the player's lines after `N`, what they had seen last, and what waits for them, item by item.
`POST /coop/journal` takes `seen` (up to which line) and `undo` (one line). `restore` of the ledger takes a batch and a list of items, for one thing at
a time, and `aside` puts fetched things back.

Nobody reads another player's lines. A line never holds an account id, only the name a player has on that server.

## The mod's part

`mod/groupmenu.h`: pages, rows, keys and previews from plain data, without the game and without a clock of its own. `overlay::Menu` is what is drawn
(`overlay_ui.cpp`, and as a picture by `overlay_shot`). `mod_runtime_groupmenu.cpp` reads the game, the server and the keys. Item names are the game's
own, in the player's language, from the game's item list.

Where the overlay cannot draw, the held panel, the game's question dialogue and pages, and **F9** stay as they are.

## Switches

- `group_menu` (launcher: *Group menu*), on by default; off: the held panel and the game-text pages.
- `group_menu_key`, by default `story_panel_key` (F4), pressed. The player list's P and O and the status screen's F5 open their pages. On a controller both sticks: a tap; held (350 ms) they are Strandbox's where it is on.
- Without a group (no server that shares cargo or the story) only *Players*, *Settings* and *Mod status* are there.
- While the menu is open it holds the game's own input lock on the player's controls, as the dialogues do, and gives it back once
  nothing has been pressed for a moment: the B that closes the menu does nothing in the game.
- `group_menu_news`: the card after a start.
- Rule `cargo_undo`: `on` or `off`.

## The page Settings

The launcher writes `menu-settings.json` beside the game's settings at every start: the choices a player may change in the game, with their names, their texts and which of them the
host decides (`launcher/advice.h`, `forMenu`; format in `world/menusettings_format.h`). The menu shows them in three parts: *Comfort*, *Only for you*, *For the whole group*.
A choice goes into `menu-wishes.json`; the launcher takes it over into its own settings while the game runs or at its next start, so both always show the same. What the
game can change while it runs counts at once (`countsNow` in `mod/groupmenu.cpp`); every other choice says *From the next start on*. A joiner sees the host's choices and cannot change them. The menu's own switch and the drawing are not in the list: turning them off there would take the page away.

## Tests

Without the game, each with a mutant that must fail: lines of the same kind become one, another player's line is never sent, the caps, a world file
from before the journal, an undo that is asked twice, one after seven days, one on a server with the rule off, `aside` of something that is no longer
the player's; pages, keys and previews; every page as a picture in every language.

In the game, three copies: one player away, the other two deliver, steal and lose their cargo; the first starts again and finds every line; fetch one
thing, put it back, fetch all; take back a recycled case; each page with a controller.

## Phases

1. The journal, the list of what waits, fetching single things, `aside`, `undo`.
2. The menu's pages and pictures.
3. In the game: *While you were away* and *Cargo*.
4. *Story* (built: the page reads the story state document, and answers an early-finish question through `earlyfinish::Finish::reply`), *History* with the launcher's part, then *Settings* (built, see below), *Players* and *Mod status* (built). The hand-in card and the votes are cards of the overlay beside the menu (built).
