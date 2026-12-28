# The F1 page

The co-op keys, while F1 is held. Engineering reference. Paths are relative to the repository root; a file
name without a folder is in `mod/`. Configuration keys: [configuration.md](../configuration.md). Status:
[STATUS.md](../../../STATUS.md); evidence: [docs/verification/mod.md](../../verification/mod.md).

Configuration: `help_page` (off by default; the launcher turns it on).

While F1 is held in the world a card of the [overlay](overlay.md) lists the co-op keys that do something in this session, in groups (**Your group**,
**Next to a friend**, **Talk**, **The mod**; `help.cpp` `groups()`). Where the overlay cannot draw, the game's common telop (the caption its HUD draws)
lists them. It goes on release, or when a game event starts, and comes back if the key is still held after it. No
menu page opens and no input is taken from the game. `help.h`, `game_offsets.md`, "Common telop". The lab's `puppet.help`
takes `at <pivot> <x> <y> <stamp>`, `show <stamp>` and `hide <stamp>`. Showing it ends any caption of the game's on the screen.

In group play it lists **B** (ping; held: where you look), **L** (like the nearest player), **H** (hand the cargo you
hold to the player next to you; with `group_carry` also carry a down or caught player, with `group_load` also load
another player's vehicle), **N** (give blood to a nearby player who is down or caught by BTs), **X** held (quick chat),
**NumPad 1-5** (gestures) and **O** held with **[** and **]** (the player list and watching), each only with its feature
enabled. H follows `handover_key` and is omitted when that key is unavailable, as N is for rescue. Signals, signs, lost cargo,
shared lockers and structure materials use the game's own controls or run automatically, so have no extra co-op key
([playing together](../../../README.md#keys-in-the-game)). The new hand-over and rescue wording is built and
tested without a game; not run live. `help_test.cpp` checks each group key independently, together and disabled, and
the configured hand-over key, and the carry, load and player-list lines; the help mutant family checks missing lines
and lines shown when disabled.
