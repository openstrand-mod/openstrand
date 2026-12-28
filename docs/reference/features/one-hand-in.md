# One hand-in for everyone

When one player hands in a story order, it is finished for everyone who has it, wherever they are. Engineering reference. Paths are relative to the repository root. Configuration: [configuration.md](../configuration.md). Status: Experimental, see
[STATUS.md](../../../STATUS.md). Why it is built this way: [design](../../design/one-hand-in.md).

Configuration: `story_finish` = `one` (a server's rule or each player's own choice; needs shared story cargo) and `story_finish_myself` (off; the launcher writes it only when it is on).

## What it does

- **The one who hands in** plays the terminal's scenes as always. When they are over, the group is told.
- **Everyone else who has the order** gets it finished in their own game: likes, blueprints, stars and the next orders as after a hand-in of their own, the package leaves the back, and the shelter joins the network. A line says who handed in what. It happens in the world only: a scene, a menu, a
  load, a Game Over or an open terminal is waited out; a sleeping Sam is no obstacle.
- **Whoever is away** gets it when they come back.
- **Orders with scenes of their own** wait for each player at the terminal. A line says so.
- **Hand in story orders myself** (`story_finish_myself`): nothing is finished for this player. Their own hand-in still counts for the others.
- **An older save.** Someone who goes back to a save from before their own hand-in takes the message back, or the order would finish itself again for everyone who goes back with them.

## How

| Part | Does |
| --- | --- |
| `mod/onehandin.*` | The rules, without the game: what to say, which order to finish, which shelter to raise, what to tell. One order at a time, 3 s after the last thing in the way, three tries, then the player is asked to hand it in |
| `mod/delivery.*` | Finishes one order through the terminal's own steps, at any distance |
| `mod/facilitynet.*` | The shelter: its connection up to the state it has in the finisher's game, its bandwidth up to this player's own stars there. Never lowered |
| `mod/mod_runtime_onehandin.cpp` | The picture of this game once a second, and the calls |
| `world/orderdone.h`, `world/api.cpp` | The event `orderdone`: who handed in which order first, and the shelter's state. Kept 90 days, saved with the world as `orders_done` ([server API](../server-api.md)) |

`quietOrders()` in `mod/onehandin.cpp` lists the orders that can be finished without their scenes. Each one was compared with a normal hand-in in the running game: story facts, likes, blueprints, the shelter, the orders that follow. Every other order is handed in by each player.

In the Xbox app's version the two functions that connect a shelter are not located: every player hands in their own orders there, and the status screen says so.

## Tests

`make -C mod onehandin-test facilitynet-test groupevents-test`, `make -C world orderdone-test`, each with its mutants.
