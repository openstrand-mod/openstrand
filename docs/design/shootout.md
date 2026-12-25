# Shoot-outs

Players who shoot each other in a match: two sides, a base each, weapons that lie there for everyone, and points for whoever knocks somebody out. For contributors. Status: Experimental, since v0.9.0; what was seen of it: [VERIFICATION](../VERIFICATION.md#shootout). Nobody can be hurt by another player outside a
job that says so, and nobody is in such a job without having been told first.

## What it is for the player

1. Take **Shoot-out** from **Begin with** in the [Strandbox](../players/strandbox.md), or set **Played as** to **A shoot-out** in any match of your own.
2. Place a **Base** for each side. Its side begins there, comes back there after a knock-out, and nobody of that side is hurt in it.
3. Place weapons from **Arms** in the bases or between them, blood bags where they have to be fetched, and cover.
4. Whoever chooses the job in **F11** reads that players shoot each other in it before they join.

A round that hits takes blood. At the end of it he is knocked out: whoever hit him last has the points, and he stands in his base again a few seconds later. Nothing of it is a death: no voidout, no Seam, no cargo lost.

## Who decides whether a round has hit

The game's own bullets cannot tell. The bodies drawn for other players have no shape a bullet meets, and by the time a round is replayed in the other game he stands somewhere else (0.5 to 1 m at a run).

- **The shooter's game** already turns a round onto the body its camera ray passes (`mod/shotaim.h`). It now writes with the round whom it was turned onto (`Shot::target`). It never says that it hit.
- **The game of the one who is hit** takes such a round as a claim (`mod/shothit.h`) and judges it: the shooter plays the same run and is of another side; both are out of the bases of their own side; the way of the round comes near a place where he really was within the last moments (his own places are kept for 0.8 s, so whoever aimed well at what they saw has hit);
  nothing of the world stands between; the weapon is one that shoots, and no faster than it can.
- What it costs is a number for each kind of weapon, within the server's limits for one hit and for a second (`hostile_hit_cap`, `hostile_budget`). His own game takes it from his blood with the game's own setter.

So a modified game can claim no more than rounds that would have hit, and never faster than the budget.

## Who may be shot

| Rule of the server `hostile_damage` | What it means |
|---|---|
| `job` (the default) | What the job says. A job says it with the action `shoot` in `pvp`, and whoever loads it has been told |
| `stamina` | Nobody is shot. A shoot-out cannot be played there |
| `full` | In every hostile race, whatever the job says |

What a player agreed to stays the measure: a job without `shoot` never costs blood, whatever others send, and leaving the job ends it.

## A knock-out

The match keeps him from dying (`mod/comeback.h`): blood at the floor is the knock-out. His game tells the run so and by whom (job event 17: the sender is out, the argument says who hit him last, 0 for nobody). The shooter's game gives its player the points; every game shows the line.
He is kept in his base, unhurt, until his seconds are over and for two seconds more.

## Bases

An area with a `side` (1 to 4) is a base. When the countdown ends, everyone of that side is set down in it; so they are after a knock-out. Without bases both happen at the start, as before. No base scores, and none can be a capture zone.

## What is there already

| Part | State |
|---|---|
| Shots captured, sent, replayed with muzzle flash and tracer (`mod/shotsync.h`) | Live since v0.4 |
| Rounds turned onto drawn bodies (`mod/shotaim.h`) | Live; whom they were turned onto is not told yet |
| Weapons that lie there for everyone (`mod/cargokinds.h`) | Live with two copies |
| Sides, points, zones, knocked out and back (`mod/jobs.h`, `mod/comeback.h`) | Live |
| Taking blood by the game's own setter | Live (a giant's feet, a monster's blow) |
| The claim, the event, bases, the setting, the ready job | To build |
