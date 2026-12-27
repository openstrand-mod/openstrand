# The normal game with only the comfort switches

Status: built; tried in test copies with the network closed, and once with the game's own online service (see [the record](../VERIFICATION.md#comfort)). The owner's decision, 2026-12-23:
a player can start the ordinary game, with its ordinary saves and its own online service, and have nothing of the mod but the comfort switches they chose
([I have played this before](../reference/features/veteran.md)).

## Why it needs a door of its own

A co-op copy may never reach the game's online service ([network_policy.h](../../redirect/network_policy.h)): it writes into the
game's memory, and what it writes (other players, shared cargo, spawned things) could be uploaded into the worlds of people who
never asked for it. That stays as it is. The comfort switches write nothing of that kind: they press a key the player could press,
set an option the game has, or leave out a picture. So the online service is open only while nothing else of the mod can run, and
that is checked where the network is opened, not only where the button is.

## What it is

- **In the launcher:** a start of its own beside Play online, Host, Join and Solo, with the comfort switches under it. It says that
  the game is online as usual, with the player's own saves, and that nothing of co-op is there.
- **Allowed:** exactly the keys on one list (`mod/comfort.h` `Keys`: the `skip_*` switches and `cargo_labels`), in a file of their own,
  `comfort.json`. Any other key in it, known to the mod or not, and nothing of OpenStrand runs.
- **Saves:** the player's own, read and written by the game alone. Nothing is redirected and OpenStrand opens no save file.
- **Online:** the game's own service, as without the mod. OpenStrand's part opens no connection: no relay, no server, no lookups.
- **In the game:** no F-keys, no command files, no overlay, no players, no jobs, no debug menu.

## Two libraries, two tickets

The co-op mod has every feature in one library, `mod.dll`. A list of what must stay off in it would have to be right for each feature that is
ever added. So the comfort switches are a library of their own, and what is not in it cannot run:

- **`comfort.dll`** (`mod/comfort_main.cpp`) has the steps of `mod/comfortstep.h` and what they read. `mod.dll` runs the same steps, so what is
  tried in co-op is tried here. It imports `kernel32`, `msvcrt` and `bcrypt` and nothing else; the build fails if it imports, exports or
  contains more (`mod/comfort_audit.py`).
- **Its start ticket** has four fields and the network policy `game`. The co-op ticket has twelve and the policy `enforce`. The proxy takes neither
  for the other (`redirect/startup_policy.h` `valid`, `valid_comfort`), so a start with the open network never reaches the redirect, `mod.json` or `mod.dll`, and a
  co-op start never has the network open. `mod.dll` itself still refuses to run unless the network is enforced.
- **The proxy** (`redirect/comfort_win.h`) installs no hook on such a start. It reads `comfort.json` with the same strict parser, loads
  `comfort.dll` from the data folder, looks at what it imports before it calls it, and writes what came of it to `comfort-status.txt`, which the launcher
  shows. Any doubt: the game runs as it is, with nothing of OpenStrand. That is safe here, unlike in co-op, because nothing has been changed by then.
- **In the game** `comfort.dll` changes one import of the game (`PeekMessageA`, the main loop's), checks that a call comes from the main loop and its thread,
  and runs at most every 50 ms. The first thing that is not as expected turns it off for the rest of the run.

## What it writes into the game

| Switch | What is written or called |
|---|---|
| No camera swing at BTs | the game's own option for it, and the two marks that the scene was seen |
| No tip cards | the game's own option for them (Tips Display), at never |
| Pages after a delivery | the results page's own auto-skip, and the confirmation of its last page |
| Loading screens | the press that "Resume Game" waits for |
| Skipped scenes | the game's own skip, asked for a scene that can be skipped |
| Labels on loaded cargo | a call in the HUD's code, so that records of loaded packages are left out of the list before it is drawn |

None of it is part of what the game sends to its service: no cargo, no structure, no like and no place in the world is touched.

## How it is checked

- Game-free: the list, keys refused one by one, both tickets against each other, the imports, each with a build that breaks it
  (`comfort-test`, `launcher-core-test`); seven real starts of a stand-in program on Windows (`avrt-proxy-test`).
- Live with the network closed: `dskit probe comfort`, `comfort.dll` beside a mod whose own switches are off.
- Live online, once, with the go of the account's owner: the game starts and plays as usual.

## What a player has to know

Playing online with any modification may be against the terms of the game or its service. The launcher says so once, before the
first such start. The game with nothing of the mod in it is always one click away: starting it from Steam.
