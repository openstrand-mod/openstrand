# Ruined story packages

A ruined package of a main order does not end the order: Sam plays on, and any terminal gives a new package for it. Engineering reference. Paths are relative to the repository root. Configuration: [configuration.md](../configuration.md). Status: In development, see
[STATUS.md](../../../STATUS.md).

Configuration: `replace_ruined_cargo` (on; the launcher writes it only when it is off). It needs nothing else and works alone, in a group and with any kind of server.

## What it does

Without the mod: when the contents of a main order's package reach 0, the game says "Order failed" and the player loads the last save.

With it:

- **The package stays where it is**, ruined, on the porter's back or on the ground. The game's own lines say that the cargo is ruined and that the order lacks a package. One line of the mod says that the order goes on and where a new package comes from.
- **Any terminal gives a new one**, as soon as its menu opens and before it lists what can be handed in. A package the porter has with him is as new where it sits. One he left behind lies on free floor next to him.
- **In a group** the condition follows the package as always ([lost and shared cargo](group-cargo.md)). A friend's package is replaced by that friend, in their game.
- **What still ends the order**: a bomb (the Small Thermonuclear Weapon, the Antimatter Bomb), a person who is carried, and a voidout. Standard orders are as in the game.

To go back to the order's start instead, load the last save from the pause menu.

## How

The game's damage routine calls 0x33AEC00(mission system, record, 1, 0, hit) when the contents reach 0; it writes the package into the order's delivery table as destroyed, and the order's mission fails on it. A package that leaves the world (tar, below the ground) goes through
0x2C35670(record, reason, x), which damages it with the largest number there is and then runs the break routine. Both are detoured (`mod/ruinedcargo.cpp`): for a package of a main order under way the first call is left out, and the second only sets the condition to 0. Everything
else goes to the game unchanged.

The hooks run on the game's threads. They read the record they are given and a list of the main orders under way, which the game thread writes every second (`mod/mod_runtime_ruinedcargo.cpp`). The rules are in `ruinedcargo::kept`, the terminal's side in `ruinedcargo::Desk`: up to
20 looks from the moment the menu opens, each ruined package once in a visit.

An open terminal is a scene to the game (TerminalOperation with Cutscene), so the terminal's side does not wait for Sam to be in play (`ruinedcargo::moment`).

In the Xbox app's version the first routine is at 0x39575A0. The second is inlined in its callers there, which end in the break routine's front 0x2D8C070(record, reason): that one is detoured, and only the two reasons for leaving the world count.

The kind of damage of a voidout is 0x4B222BF4. The bytes at both entries are pinned; a build where they differ leaves the game as it is, and the status screen says so.

## Tests

`make -C mod ruinedcargo-test` (rules, what the hooks tell, the terminal, the pins) and its mutants.
