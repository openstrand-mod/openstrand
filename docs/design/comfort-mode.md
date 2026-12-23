# The normal game with only the comfort switches

Status: designed, not built. The owner's decision, 2026-12-23: a player can start the ordinary game, with its ordinary saves and
its own online service, and have nothing of the mod but the comfort switches they chose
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
- **Allowed:** exactly the keys on one list (`comfort_keys`: the `skip_*` switches, the cargo labels, the log). Any other key in
  `mod.json`, known or not, and the start is refused.
- **Saves:** the player's own, read and written by the game alone. Nothing is redirected and the mod opens no save file.
- **Online:** the game's own service, as without the mod. The mod itself opens no connection: no relay, no server, no lookups.
- **In the game:** no F-keys, no command files, no overlay, no players, no jobs, no debug menu. The title screen shows one line:
  which switches are on.

## The two locks

1. **The proxy** opens the network only for a start ticket that asks for it (`COOP_NETWORK_POLICY=game`), and only after it has read
   `mod.json` itself and found no key outside the list. Every doubt (an unreadable file, an unknown key, a second value, a lab
   environment, a listed peer) ends the start with the reason; it never falls back to co-op with an open network.
2. **The mod** has a comfort runtime of its own: the game-thread tick with the comfort step and nothing else. The other features are
   not switched off in it, they are not made. A config with `comfort` and any feature is refused by the parser.

Both use one pure function (`mod/comfort.h`), with mutants for each way past it.

## To be checked before it is offered

- Game-free: the list, every known key refused one by one, both locks with one of them broken, tickets of every other kind keeping
  `enforce`.
- Live with the network closed: only the comfort step ticks; no writes other than the listed ones; saves untouched by the mod.
- Live online, once, with the owner's go: the game signs in and plays as usual.
- The texts that say "never contacts the publisher's online service" (README, the rules, the player guide) say what is true then:
  co-op never does; the comfort start is the ordinary game.

## What a player has to know

Playing online with any modification may be against the terms of the game or its service. The launcher says so once, before the
first such start. The game with nothing of the mod in it is always one click away: starting it from Steam.
