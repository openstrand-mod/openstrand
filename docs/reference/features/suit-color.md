# The colour of Sam's suit

The player chooses the colour of Sam's suit in the launcher or in the group menu, among all 17 of the private room, also those the save has not earned yet. Engineering reference. Paths are relative to the repository root. Configuration: [configuration.md](../configuration.md). Status: In development, see
[STATUS.md](../../../STATUS.md).

Configuration: `suit_color`: `"game"` (the default: as the save has it) or `"0"` to `"16"`. The launcher writes it only when a colour is chosen. It needs nothing else and works alone, in a group and with any kind of server.

## What it does

- **A colour is chosen**: some seconds after the world is there, Sam wears it. Friends see it too ([others.md](others.md)): the game's own value changes, and that is what is sent.
- **Changed in the group menu**: at once, while the game runs.
- **"As chosen in the private room" again**: the colour the save had before comes back.
- **A colour picked in the private room afterwards** stays, until another one is chosen in the launcher or the group menu.
- A player who is drawn as another [character](../../design/character-choice.md) keeps that character's clothes. Sam's other clothes (casual, private room, MULE suit) are characters: **My character**.

## The colours

The names and their order are the game's own (the menu's `SuitsColorList`, read live 2026-12-28).

| | | | |
| --- | --- | --- | --- |
| 0 SDT Blue | 1 CDT Orange | 2 Medic Red | 3 Security Black |
| 4 Engineer Ivory | 5 Porter White | 6 MULE Brown | 7 MULE Purple |
| 8 MULE Violet | 9 MULE Yellow | 10 MULE Red | 11 MULE Gray |
| 12 Terrorist Green | 13 Fragile Blue | 14 BB Pink | 15 Silver |
| 16 Gold | | | |

## How

One byte of the porter's inventory holds the colour (+0x4BE1). The game's inventory update (0x27EEC30) puts it on the suit as long as Sam is in play: 0 to 14 as the shader variable, 15 and 16 as another variation of the suit. The mod writes that byte and nothing else, through the same
gate and after the same checks of the game's code as [the own look](own-look.md) (`mod/mod_runtime_ownlook.cpp`). Nothing is written in a menu, an event or a load.

The byte is saved with the game. What was there before stands in `suit-color-<account>.txt` in the mod's story folder, written before the byte is changed. The rules are `suitcolor::Keeper` (`mod/suitcolor.cpp`).

## Tests

`make -C mod suitcolor-test` and its mutants.
