# Steal the crate

Two to four sides, a base each, and in every base a crate that the others want. For contributors. Status: Experimental, since v0.9.0; what was seen of it: [VERIFICATION](../VERIFICATION.md#crates).

## What it is for the player

1. Take **Steal the crate** from **Begin with** in the [Strandbox](../players/strandbox.md), or set **Crates to steal** in any match with teams and a base for each side.
2. Walk into the base of another side and up to its crate, and you have it. It floats over your head in the light of its side, and everybody sees where you are.
3. Bring it into a base of your own side, on foot: it is worth as many points as the job says.
4. Whoever is knocked out, dies, gets into a vehicle or goes to their room with one loses it there. One of its own side sends it home by touching it, one of another side takes it up again, and after 30 seconds it goes home by itself.

It goes with everything a match has: weapons ([shoot-outs](shootout.md)), capture zones, checkpoints, leaps, the light, scenery that moves.

## Who decides who has it

Nobody is asked and nobody waits. Every game decides for its own player and tells the others (`mod/raid.h`, pure):

| What | Who says it | What the others do |
|---|---|---|
| He took it | The one who took it, and again every 5 s while he has it | It is over his head. Whoever came later knows it after 5 s at most |
| He lost it | The one who had it | It lies where this game sees him |
| It is home again | One of its own side who touched it | It is at home |
| He brought it home | The one who did | It is at home again; his points come with the points he always tells |

- **Two of one side at the same moment** (within 1.5 s): everyone gives it to the one with the smaller player number.
- **Somebody whose game has ended** says nothing any more: after 16 s without a word his crate lies where he was seen last. Whoever leaves the match drops it at once.
- After 30 s on the ground every game sends it home by its own clock.

On the wire it is the job event 18, `raid`: the low two bits are whose crate it is, the next two what he did (took, lost, sent home, brought). No new message, no new limit.

## What is seen

- **The crate** is a piece of the game's own scenery, a green lock box drawn half its size, with a lamp of its side's colour in it (`mod/lamps.h`). Nothing touches it. At home and where it lies it turns slowly half a metre over the ground; its carrier has it over his head, put there in every frame.
- **Its place** is written over it, with who has it and how far it is, and a light stands over one that is not at home. In a shoot-out nobody is told where the others are; whoever carries a crate is the exception.
- **The scoreboard** has a small crate beside each side's points: there, or gone. Under it stands what to do: whose crate is nearest, or that he has one and where to.

## A base shelters its own side

Nobody is hurt in a base ([shoot-outs](shootout.md)). Since there is something to take in it, that holds for its own side only: whoever is in the base of the others can be hit there. Rounds out of a base still do nothing, so its defenders have to step out of it.

## In the document

`{"points": {"to": 200, "teams": 2, "crate": 50}}`: `crate` is what one is worth, 10 to 500; without it, or with 0, there are none. It needs `teams` and an area with `side` for every one of them, and makes the job format 6.
