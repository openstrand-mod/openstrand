# One hand-in for the whole group

Design for finishing a shared story order once: one player hands it in and it is finished for everyone who has it. For whoever
builds or reviews it. Status: In development, 2026-12-28. The points marked **live** were seen in the game that day, two copies
on one PC, orders 19 to 21; the points marked **check** still need it.

- [Goal](#goal)
- [What the game does at a hand-in](#what-the-game-does-at-a-hand-in)
- [What was seen](#what-was-seen)
- [Three kinds of orders](#three-kinds-of-orders)
- [What each game does](#what-each-game-does)
- [Choices](#choices)
- [Order of work](#order-of-work)

## Goal

Anna, Bob and Cy have the same order. Anna hands it in. Bob and Cy do not have to walk to the terminal and hand in the same
order again; their orders, likes, network and next orders are as if they had. Nobody loses a piece of the story by it.

Not a goal: writing story facts or order records by hand. Each game finishes its own order with its own functions.

## What the game does at a hand-in

1. The terminal builds a request (`0x33bd3b0`), evaluates it (`0x33b28e0`: the cargo is marked, the order's own program runs, the
   completion is queued) and posts it (`0x33b5ed0`).
2. It tells the game flow's mode 0 (`0x3413900(GF, 6, 0x40, 0)`). That mode has 40 steps and runs from the moment a player opens
   a terminal: it plays the talk scenes, the results page, the network connection and the calls, and ends with the terminal's
   leave. It sends its messages to the **current facility**, which exists only while a terminal is in use (`0x2c52fe0`).
3. The mission system completes the order: likes, porter grade, connection points, what the order opens.

`mod/delivery.h` runs 1 and 3 with no terminal, and ends the lists as the leave does. It does not run 2.

A facility's connection is one state in the network manager (`*(image+0x7bfdff0)`): 0 undiscovered, 1 not connected, 2 Bridges,
3 UCA. The game's scripts change it with `ChangeQpidStateById`, which ends in `0x2f45d90(manager, unit, state)`. An entry is
0x80 bytes: unit +0x8, state +0x4e, bandwidth level +0x68. The scenes also set that level to the player's stars at the place
(`0x2f45c30`); an order finished quietly gives the stars and not the level, so it is raised to this player's own stars.

## What was seen

| | Hand-in at the terminal | Chain without a terminal |
|---|---|---|
| Order completed, box ticked, cargo gone | yes | yes, from 700 m, with a menu open, and at the place (**live**) |
| Own likes and grade | yes | yes (**live**) |
| Saving works afterwards | yes | yes (**live**) |
| The order's own facts (`_progress`, `_destination_control`) | set | set (**live**) |
| Talk scene, call, results page | played | **not** played, not even at the terminal (**live**) |
| The shelter joins the network | yes | **no**, and opening the terminal later does not make up for it (**live**) |
| Counters (`DeliveryCount_storage`, `reward_success_count`, `common_term_played_qpid`) | raised | not raised (**live**) |

So the chain alone is not enough for a main order: a player finished that way keeps a shelter that never joins.

The chain and then the facility's state (`facility raise`) is enough for these three (**live**, orders 19 to 21): the terminal
shows the inhabitant and Bridges, Claim Materials, Recycle and Share Locker open, cargo there becomes free for delivery by
others, order 22 is on offer at the Craftsman, and all of it is still so after a save and a restart. Only the scenes are missing.

Many main orders have a single case. The case ledger shares orders with two or more, so the rule cannot rest on the ledger.

Earlier (2026-12-19): the scenes behind order 10 begin order 20. A player who missed them was stuck. A quiet finish is
therefore allowed only where nothing waits on a scene.

## Three kinds of orders

| Kind | What it is | How a friend's game finishes it |
|---|---|---|
| Plain | Nothing in the story waits on the hand-in's scenes | Quietly, at any distance: chain, connection, counters |
| Scenes | Its scenes start or open something | The friend hands in at the terminal, with every scene; the cargo is there for them |
| No hand-in | Reached, fought or started by walking | Left alone |

Which order is which is read from the game's data and kept as a list of ids. An order that is not on the list counts as
**Scenes**: unknown must never mean quiet.

## What each game does

1. A game that completes a shared story order through a terminal says so (event `orderdone`, keyed by the mission): about
   5 s after the order is completed, so that friends need not wait for the player to leave the terminal, and again, once the
   terminal and its scenes are over, with the facility's unit and state and the stars the story lets it give (`limit`).
   The server keeps the furthest state and limit ([server API](../reference/server-api.md#world-events)).
2. A game that hears it, with the rule on and the same order under way:
   - waits until the player is calm: no scene (its own or a followed one), menu, load, Game Over or open delivery;
   - **Plain**: with every case of the order in this world, runs the chain with them. With the cases the group shared only in
     part or not at all, marks each open unit row delivered and finishes the order as if a terminal took it, and removes what
     is here of the cases. Then it raises the facility's state to the group's, its star limit to the finisher's and its bandwidth
     to the player's own stars (never lowering, `mod/facilitynet.h`) and says "Anna handed in "Order": it is finished for you
     too.".
   - **Scenes**: the order stays open and is marked "Anna handed it in: come to the Elder to finish it". Going there is enough.
     A case the player does not have with them lies at the terminal as an arrived copy, as the case ledger does today for orders
     with two or more cases; an order with one case gets the same.
3. A case that is neither here nor known to the group stops the Plain way, and the player is asked to hand the order in.
4. The order's state is read back. If the chain refuses, nothing is changed and the player hands in as before.

A game never finishes an order it does not have, and never starts one.

Not done: starting the terminal's flow without the player. It needs the current facility, which exists only while the player
uses a terminal, and a hand-in by the player at the same place gives the same scenes with nothing forced.

## Choices

- The group: `story_finish` gets the value `one` beside `each` and `together`, as a server rule and a launcher choice.
- The player: finish plain orders at once wherever they are, or hand in every order themselves (for those who want every scene).

## Order of work

1. Done: a facility's state, read and raised (`mod/facilitynet.h`, lab command `facility list | raise UNIT STATE | level UNIT LEVEL`).
2. The list of orders from the game's data.
3. The rule as a game-free core with tests that fail on a broken version; the event on the server.
4. Arrived copies for orders with one case.
5. The glue, the texts, the option; then live with three copies: near, far, in a menu, in a scene, offline.
