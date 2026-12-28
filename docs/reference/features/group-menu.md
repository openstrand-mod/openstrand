# The group menu

One menu in the game for what a group shares: what happened while a player was away, their cargo and who has it, what can be taken back, who is
here and what the mod does. For players
and hosts; the reasons and what is still to come are in the [design](../../design/group-menu.md). Status: [STATUS.md](../../../STATUS.md).

## Open it

Press **F4**. It opens at the press; F4 is not held. **P** and **O** open it on **Players**, **F5** on **Mod status**. The same key or **Esc** closes it; the
key of another page turns to that page. On a controller, press **both sticks**; where Strandbox is on too, a tap is this menu and holding them is
Strandbox. While the menu is open the game takes no key and no button. Arrow keys, mouse or controller choose a page and a row; the right side says
what is known about the row and what can be done with it.

The menu needs **Drawing over the game**. **While you were away**, **Cargo** and **History** need a group: a server that shares cargo or the story, and
the key of **Story orders on screen** (or `group_menu_key`). Without a group the menu opens with **Players**, **Settings** and **Mod status** only, from
**P**, **O**, **F5** or the sticks. It does not open in a cutscene, at a terminal, in the pause menu, or while Sam is down.

| Page | What it shows |
|---|---|
| **While you were away** | What friends, MULEs and accidents did with your cargo, what came back to you, and how far the group's story got |
| **Cargo** | Your things by place: waiting for you, with you, in your vehicle, in your private lockers, with others, lying out there, taken by MULEs. Order cargo has the order's name |
| **Story** | The orders under way: how much is delivered, who is on them, who has the cases, how far the destination is. A question whether to finish an order early stands at the top and can be answered here |
| **Players** | Players near you and on this server, with distance and direction or "In another region", and what each is doing; the deliveries under way, by the order's name, with who is on each; the server's name, its statistics and its rules |
| **History** | Everything of the last days, newest first, and the way back to your own save after you went along with the group |
| **Settings** | The launcher's switches for comfort, for you, and for the whole group. The right side says whether a change counts now or from the next start on. What the host decides is shown to friends, too, but only the host can change it |
| **Mod status** | The version, how you play and the server with its ping; what does not work, what waits for something, and what is on ([status screen](status-screen.md)) |

## What can be done

- **Fetch** a thing that waits, or all of them. The question says how heavy they are first. The old key **F9** still fetches everything at once.
- **Put it back**: something fetched by mistake waits for you again, for as long as it is yours.
- **Take it back**: something you used up, broke, recycled or lost by mistake waits for you once more, in the condition it had, also when it was a friend's: then give it
  back to them. Whoever did it can do this, up to seven days, once, and only where the server's rule `cargo_undo` allows it: on for friends, off on a server that is open to everybody, because it makes something out of nothing.
- **Go along** with the group's story at your next start, or stay on your own save: the page **Story** says first which orders are then finished and which are to be done again.
- **Go back to my own save** on the page **History**, after you went along. The save you leave is kept, too.
- **Show me the way** to a thing, a destination or a player in the part of the map where you are. It ends when you have the thing or the player is gone.
- **Go to them**, on **Players**, where the server allows [travel](travel.md).
- **Watch them**, on **Players**, for a player near you, with [watching](spectate.md) on. **Esc** comes back.

A finished delivery cannot be taken back: the order is done in somebody's game.

## The card after a start

When something happened while you were away, a card says so once, a few seconds after the game is calm. It has up to five lines and the key for the rest.

## Turn it off

Launcher, **Settings**, **Group settings**: **Group menu** (`group_menu`) and **What happened while I was away** (`group_menu_news`). `group_menu_key` gives the menu a key of
its own; see [configuration](../configuration.md).

Without the menu (turned off, or where the overlay cannot draw), holding F4 shows the [group panel](story-panel.md), P the [server page](server-page.md),
O the [player list](roster.md), F5 the [status screen](status-screen.md) as game text, and F9 fetches what waits.

## For contributors

`mod/groupmenu.h` has the pages, rows and previews as plain data, `overlay_ui.cpp` draws them, `mod_runtime_groupmenu.cpp` reads the game, the server and the
keys. Names of items are the game's own, in the player's language (`itemnames.h`). The server's part is `world/journal.h`: `GET` and `POST /coop/journal`. An order
with a single case is none of the server's: only the player's own game can say where that case lies, so the menu asks it (`caseledger.h`, `Core::Mine::Ground`).

Tests: `groupmenu_test.cpp`, `itemnames_test.cpp`, `caseledger_test.cpp`, `world/journal_test.cpp`; pictures of every page with `overlay_shot`.
