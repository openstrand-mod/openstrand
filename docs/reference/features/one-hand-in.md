# One hand-in for everyone

When one player hands in a story order, it is finished for everyone who has it, wherever they are. Engineering reference. Paths are relative to the repository root. Configuration: [configuration.md](../configuration.md). Status: Experimental, see
[STATUS.md](../../../STATUS.md). Why it is built this way: [design](../../design/one-hand-in.md).

Configuration: `story_finish` = `one` (a server's rule or each player's own choice; needs shared story cargo) and `story_finish_myself` (off; the launcher writes it only when it is on).

## What it does

- **The one who hands in** plays the terminal's scenes as always. The group is told about 5 s after the order is completed, or 2 s after that player is
  back in the world if that comes first. The place's new state follows when the player has left the terminal and its scenes.
- **Everyone else who has the order** gets it finished in their own game: likes, blueprints, stars and the next orders as after a hand-in of their own, the package leaves the back, the shelter joins the network and gives as many stars as the story lets it give the one who handed in. A line says who handed in what. It happens in the world only: a scene, a menu, a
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
| `mod/facilitynet.*` | The shelter: its connection up to the state it has in the finisher's game, the stars it may give up to the finisher's, its bandwidth up to this player's own stars there. Never lowered |
| `mod/mod_runtime_onehandin.cpp` | The picture of this game once a second, and the calls |
| `world/orderdone.h`, `world/api.cpp` | The event `orderdone`: who handed in which order first, the shelter's state and star limit. Kept 90 days, saved with the world as `orders_done` ([server API](../server-api.md#world-events)) |

## Two ways an order is finished

`planFinish` (`mod/onehandin.cpp`) chooses:

| This game has | How |
|---|---|
| Every case of the order, none delivered | The terminal's own steps take them (`mod/delivery.*`) |
| Only part of the cases or none, and the group shares them | Each open unit row is marked delivered with the condition the case had (`Runtime::OneHandinState::byRows`), the order is finished as if a terminal took it (`orders.h`, `finishOrder`), and what is here of the cases goes. A case the group never brought counts as arrived empty. Refused: the rows are put back |
| A case that is neither here nor known to the group | Nothing is finished |

A failed try is repeated 20 s later, three times in all; then the player is asked to hand the order in. A game that ended before it said the place's state
says it when it next sees its own entry without one.

`quietOrders()` in `mod/onehandin.cpp` lists the orders that can be finished without their scenes. Each one was compared with a normal hand-in in the running game: story facts, likes, blueprints, the shelter, the orders that follow. Every other order is handed in by each player.

In the Xbox app's version the two functions that connect a shelter are not located: every player hands in their own orders there, and the status screen says so.

## Tests

`make -C mod onehandin-test facilitynet-test groupevents-test`, `make -C world orderdone-test`, each with its mutants.
