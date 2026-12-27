# Group story save

Design for a story save that belongs to the group instead of the host. For whoever builds or reviews it. Status: In development,
2026-12-27. Written against `3960fec5`, then corrected after the code was read again for phase 0 ([what the code says](#what-the-code-says)).
Points marked **check** still need the game.

## Goal

One player goes offline. The other keeps playing and finishes orders 19 and 20. When the first player next starts the game,
the launcher says so and offers to continue from there. It works in both directions: the host can catch up with a friend, not
only a friend with the host.

What the player sees at the start of a shared story:

> **Your group is further on.** Anna finished 2 orders while you were away: *(order names)*.
> **Catch up**: continue from there. Your own save is kept and can be put back.
> **Not this time**: continue from your own save. You are asked again next time.

Not goals: merging two saves, swapping the save while the game runs, or completing orders by writing story facts. Facts written
ahead of a game's own story made it skip scenes and orders (the "own story first" rule), so catching up always means loading a
whole save.

## What exists and what is missing

| Part | Today | Needed |
|---|---|---|
| Store (`world/storysave.h`) | Newest save and two before it; only the owner's key publishes | Any trusted player publishes |
| Sharing (`beginSharing`, `launcher/main.cpp`) | Runs only for the host | Runs for every player of the shared story |
| Join decision (`playthroughs::decide`, `playflow::planJoin`) | Compares play time; under `host_first`, once a host save was taken, always keeps the player's own | Compares completed orders, at every start |
| Host start | Never looks for a newer save | Same check as a joiner |
| Capture after an order (`mod/storyfinish.*`) | Built for the publishing host, behind the unoffered `story_finish="host"` | Same capture for every player; no `story_finish` rule involved |
| Replace, history, undo (`Store::takeHostSave`, `undo`) | Built | Reused |
| Own look (`keep_own_look`) | Built | Must also be switched on for a host who catches up |
| Uploader's cargo put aside (`joiner_cargo`) | Built; its document says not yet run in a game | Must also work for a host, and from any uploader |
| The player's own gear and locker | Stay behind in the replaced save | New, see "Keeping your own things" |

## Which save is ahead

Compare the **sets of completed main story orders**. Play time, dates and upload order are never used: someone who stood still
for an hour is not ahead.

| Group's set against mine | Meaning | Result |
|---|---|---|
| Same | Same point in the story | Keep mine, say nothing |
| Contains mine and more | The group is ahead | Offer to catch up |
| Is contained in mine | I am ahead | Keep mine and publish it |
| Each has an order the other lacks | A split | See "Splits" |
| Either is unknown | Cannot compare | Keep mine, say why; never replace |

This needs no record of which save descends from which. A descent rule would call ordinary co-op a split: two players online
together both save from the same starting point all evening.

It also makes splits rare. If both players finish order 18 separately, their sets are equal. A split needs orders that can be
done in either order. Of the 48 main orders those are 7 and 8, then 19, 20 and the pair 21 and 22, which all open after 18, and 58 beside
59 to 61; a few later ones open by a story fact and are not known yet. Two people who play apart after order 18 will therefore meet a split often
enough that it has to be a normal, friendly question and not an error.

`storyfinish::Coverage` cannot carry this as it is. It holds at most 32 orders in 1024 bytes and, as read, only completions seen
since the mod's baseline. Add a new document (format 2) with the **full** set of completed main orders, for at most 96
orders, and the store the save came from (Steam, Epic, Xbox) for the record. Take it from two agreeing looks at the order
table, as the baseline does now, and bind it to the SHA-256 of the exact save file.

Side orders do not count. A catch-up can therefore lose side orders that only the player had done; the question must say so
when it applies.

## Store and API

Use a **separate store**, `<world-file>.group-story`, not the existing `.story-save`. Reasons:

- The host's launcher uploads its newest save at game start and every two minutes. A host who returns with an old save would
  push a friend's newer one out of a three-save store within minutes. Released launchers will keep doing this.
- The existing reader refuses a file with another format or more than three saves, so extending it would break going back to an
  older server.

Contents: `epoch`, the current group save, the two before it, and at most one split candidate. Per save: generation, size,
SHA-256, title, time, uploader's account and name, and the order set. The server never parses the save itself. Keep the
16 MiB limit per save, atomic replacement and failing closed on a damaged file. The store has a limit of its own, four saves and their
heads. It must not copy the check of `.story-save`, which adds the world file and stops at `MaxWorldFileBytes`: a big world would leave no room.

| Call | Who | Does |
|---|---|---|
| `GET /coop/group-story` | Whoever may read the story save today | Metadata of the current save and any split, `epoch`, `next_generation` |
| `GET /coop/group-story-range` | Same | Bytes of a named generation |
| `POST /coop/group-story` `begin`, `chunk` | Signed by a player the rule allows | Upload; the server gives the generation when the save is whole |
| `POST /coop/owner/group-story` `choose` | Owner | Settles a split: the current save or the candidate |
| `POST /coop/owner/group-story` `rollback`, `remove` | Owner | Goes to another kept save, or empties the store. The saves not chosen, by `choose` too, stay in the list as long as there is room, so a wrong choice is taken back the same way |

Server rules on upload:

1. The server compares the order sets itself, at `begin` and again at commit. Ahead: becomes current. Same or behind: refused with
   a clear reason, nothing changes. Split: kept as the candidate, current unchanged.
2. Uploads are staged per player, with a small cap on simultaneous uploads and on staged memory. Today there is one staging slot;
   two players finishing an order together would keep cancelling each other.
3. An upload names the `epoch` it played from. `rollback` raises the epoch, so a launcher still holding the abandoned progress
   cannot put it straight back. That player is asked to take the group's save or stay on their own.
4. Every upload is signed, also under `identity=none`. Banned players are refused. Upload count per player and hour is limited.
5. The order set is the uploader's claim. The server can bound it and check the ids' form, not prove it. History, the uploader's
   name in the question and `rollback` are the protection.

New rule `group_story`: `off`, `owner`, `members`, `everyone` (who may publish). It has effect only with `story_save=on` and one
shared story, never with "Each our own story" or the Own pace style. `off` in Solo archive and Public. A server that does not
advertise it in `/coop/policy` gets exactly today's behaviour, as does an older launcher.

## Playing ahead

1. A main order becomes completed. The mod waits for quiet, captures a save and writes the manifest (`storyfinish` code).
2. The launcher uploads that file with its order set. Only saves captured after an order are published, not every autosave: the
   order's cargo has been handed in, so less cargo has to be sorted out later.
3. Two players online together both capture. The first upload wins; the second is "same" and is refused quietly.
4. If the server cannot be reached, the capture stays on disk and is uploaded at the next contact, also after a restart.

**When the server runs on the host's PC**, that PC being off is the very case this feature is for, and two things follow:

- A join to a server that does not answer offers to play on alone (`playAway` in `launcher/main.cpp`, `gf::awayStory` and `gf::awayQuestion`):
  the group's shared playthrough is made the active one and the game starts without a server. It is offered only when that playthrough
  exists here. If the server took this player's saves at the last contact (`group_publish` in the playthrough) and the player offers
  their story, the mod captures a save after each main order as in a session. Otherwise the question says that the orders stay the player's own.
- While the launcher is open it asks the invite's addresses once a minute, also after the game was closed. When the server answers, the
  capture is uploaded and the game says that the server is back. Otherwise the next join uploads it.
- Playing on alone, the player's game does not see the ledger: cargo and buildings of the others come back in step at the next join.
- When the host starts, their server has only just started and cannot know what the friend did. The friend's launcher keeps offering its capture while
  it is open. When it arrives, the host is told in the game and in the launcher, and the question comes at the host's next start or at
  once with **Restart now**. A rented or always-on server needs none of this.

The host's ordinary sharing stays as it is and still serves a player's first join. On a first join, use the group save if it is
ahead of the host's save.

## Catching up

At each start of a shared story, for joiner and host alike, before the game's config is written:

1. Read the group metadata and compare it with the player's own order set.
2. If the group is ahead, ask. "Not this time" changes nothing and is not remembered. After a split or a step back by the owner, **Stay on my own
   save** is remembered for that save of the group: the next question comes when the group has got further. Undo also puts back which state of the
   group the story belongs to, so that a story the owner did not choose never goes up as a new split.
3. Download and verify, then replace through the existing transaction. A failed or cancelled download changes nothing. The old set
   goes to history, and Undo puts it back.
4. Write the "this is another player's save" values for this start (`joiner_origin`, `joiner_generation`, `look_from_other`).
   Generations of the two stores must not collide in the server's first-hello markers: prefix them.
5. The first `hello` reconciles story cargo; the ledger wins over what the save brings, as after any reload.

Each player has two switches of their own in the launcher, both on: **Tell me when the group is further on** (off: never asked, their own save
goes on) and **Offer my story to the group** (off: their saves stay on their PC), and the choice **My gear when I go on from another save**. The server's rule `group_story` is the owner's switch for everyone.

`story_start=mine` never asks. `host_always` keeps its meaning (the host's save every time) and does not use the group save.
`players`, `host_first` and `ask` use the question above.

For the host the question belongs in the start's ready step, once their own server answers, and the values above are worked out after it: today they are
read before the server starts, and a host's playthrough is not found by the join's search for a shared one.

After Undo the player is behind again and will be asked again at the next start. That is intended.

## Keeping your own things

The downloaded save is the other player's whole game. Without extra work the player who catches up gets that player's
backpack, private locker, materials, weapons, likes and porter grade, and loses their own.

| Thing | Plan |
|---|---|
| Look | `keep_own_look` |
| Uploader's loose cargo | Put aside by `joiner_cargo`: untagged items only, gear is kept by default, at most 200 items, by rule or question |
| The player's own carried gear and private lockers | Recorded with each of the player's own saves, given back after the catch-up where they were |
| Uploader's gear and lockers | Put aside, or both players end up with copies |
| Story unlocks (gear, recipes, regions) | Come with the save; correct, they belong to the story point |
| Likes, porter grade, side-order record | The uploader's in version 1; the question says so |
| Structures | A host-save take does nothing about them today. The uploader's own arrive as the player's own. The player's own exist only on the server, which does not hand them back to their builder under `world=save`. After a catch-up the server has to hand a player their own builds too. **Check** in the game what happens to an uploader's build that is in the save and also comes from the server |

**What is noted.** The mod notes, with each save the game writes, which things on the player, in their private lockers, on their vehicles and in
their private room are their own: type, condition, amount, place, and for what they wear the place on the body. The game takes these things when it
starts to write, and the file shows seconds later, so what the player had just before the writing counts. The last four saves of every playthrough
have a record (`story-group-gear.json`, by the save's SHA-256). The record is also written when a save begins (`story-group-gear-now.json`), for a
game that is closed at once. Story cargo and what the world placed are left out: they are not the player's own. A thing that is a case of the
ledger already (after an earlier catch-up it all is) is noted with the case's id: the ledger says who has it now and makes it again, the record only
says where on the body it belongs. Without a server the shared cases cannot be told apart; the record says so (`apart` false), and the server counts the ones it has.

**What is owed.** When another player's save takes the place of the player's, the launcher writes down in the playthrough's folder
(`own-things.json`) what that save held: a *take*, with an id of its own. At every start it tells the game which take it plays from and which takes
were undone (`story-group-own.json`), and the game's first `hello` hands that to the server. The server carries a take out **once** per account:

- What both saves have in the same place stays, as worn as the player's own.
- What only the player had is made for them as cases of theirs, on the same place of the body or in the locker of the same facility. A facility that
  the other save does not have: the nearest locker.
- What only the other player had is put aside. **F9** gives it to the player, as with the host's cargo.
- What was on a vehicle or in the private room has no place in the other save and waits for **F9** too.
- **F9** puts what lay in a locker back into that locker and gear back to its place on the body; the rest goes on the player's back.

Things for the body are made at the player's feet and then put into their place with the game's own calls, because the game's own way to give Sam an
item only knows cargo (live: boots ended nowhere). With no room at that place they go on his back, with no room there either they lie at his feet.

The game deletes and makes things only after the server has stored its answer, so a lost answer or a crash repeats the same result. While the save is
still the one that was put in place (compared by SHA-256), every load repeats it, because the other player's things are in that save each time. Once
the game has saved, nothing is put aside any more. The launcher strikes a take out when the game reports that the server has settled it.

**Undo** puts the player's save back with their things in it, so the server ends what it made for that take and what waits from it; what the player
gave to a friend meanwhile stays the friend's. A second catch-up before anybody played the first takes the things over from the first.

**The choice.** `story_take_gear` in the launcher: `own` (as above), `both` (nothing is put aside), `save` (the player plays with what the other save
has, their own waits for **F9**). The question before a catch-up says what becomes of the gear and how many things it is. Without a record, on a server
that does not share cargo, or on an older server nothing can be given back; the question then says that the gear stays in the player's own save.

**Found by probing the game (2026-12-27).** A record can be put into any slot of a facility's private locker and onto the clip, the pouches and the
back with the game's own calls, also at a facility 1.5 km away. It shows in the game's own Private Locker page and is there after a save and a
restart. A slot refuses what does not fit, and the thing goes back to where it was.

## Splits

Never replace anything automatically. The current group save stays, the other is kept as the candidate and both players see:

> **Your group's story has split.** Anna finished *(orders)*; Ben finished *(orders)*. The group continues from one of them.

The owner picks one, which raises the epoch; everyone else is then offered it. The other save stays in its owner's history.
A further split while one is open replaces only that same player's candidate; otherwise it is refused and stays on their PC.

In the launcher (`launcher/groupflow.h`: `ownerRows`, `ownerText`, `splitQuestion`) the owner meets it in two places:

- **At their own start**, before their story is compared with the group's: who finished what, one button for each of the two
  saves, and **Decide later**, which has the focus, so that a quick Enter chooses nothing for the group.
- **Server owner**, **Group's story**: the group's save, the other side of a split and the saves kept from before. **The group
  goes on from this save...** settles a split or goes back; **Empty the group's story...** removes them all. Both say
  what is then still to do for the group, and both ask first. The tile's name says when there is a split.

The other players' line under **Play** says that whoever runs the server chooses; the owner's says where. A start without a window
takes `--group-split group` or `other`; without it the split stays open.

## Safety and privacy

- A save now comes from any trusted player, not just the host, so it is untrusted input to the launcher and the game. Keep all
  current container, size and hash checks, the fixed staging path and the re-signing for the receiver's account.
- A save contains its uploader's platform account id. Today that concerns the host; now it concerns every publisher. Say it once
  where publishing is switched on.
- No save bytes, order sets or account ids in logs or on the dashboard.

## Order of work

Each phase is useful to stop after and has its own tests.

0. **Probes** in disposable copies: does the captured save after a real order load correctly in another account's game (the
   current document says this is unverified); full order set and its size; which main orders can be swapped; read and give back
   own gear and locker; structures after a take. Record results before building on them.
1. **Server**: store, rule, calls, set comparison, epochs, per-player staging.
2. **Launcher and mod**: capture for every player, upload, comparison, the question, the host's start.
3. **Server away**: play ahead and upload later.
4. **Own things**: gear record and give-back, uploader's gear put aside.
5. **Splits and rollback** in the launcher.

Do not offer the feature to players before phase 4 or its fallback wording is in place. The idea that one hand-in completes the
order for everyone is a separate change and comes after this.

## Tests

Without the game, each protection with a mutant that must fail:

- Comparison: same, ahead, behind, split, unknown; longer play time with fewer orders is never ahead.
- A returning host with an old save, on the new and on a released launcher, never displaces the group save.
- Two players uploading at once; an interrupted upload; a server restart mid-upload; a full disk; a damaged store.
- Refused: unsigned, banned, not allowed by the rule, wrong epoch, oversized set or save.
- Rollback followed by the ahead player's launcher starting again.
- Catch-up stopped at every step of the transaction; Undo; gear given back exactly once.
- Old launcher with new server and new launcher with old server behave as today.

In the game, with separate copies and accounts:

1. A and B play together, A stops, B finishes an order, A starts and catches up: right order next, no duplicate cargo, own look and gear.
2. The same with A as the host.
3. The same with the server off while B plays.
4. Both then finish the next order together.
5. A third player, two orders behind, catches up in one step.
6. "Not this time", then catching up at a later start; then Undo.

Baselines from the story playthrough at two neighbouring orders give 1, 2 and 5 their starting points without replaying.

### Seen in the game

Three copies with an account each, the real launcher and server, 2026-12-27 and 2026-12-28:

- Test 4: order 38 (nine cases) from the bomb in the tar lake to South Knot City. The first hands in, the other two pick up their copies at the
  terminal and hand in after that. All three record 24 main orders; the server keeps one save of that point, and the next starts ask nothing.
- Tests 2 and 5: the owner's own copy, several orders behind, catches up in one step from another player's save and keeps its own gear and lockers.
- Test 3 and a split: with the server away one player finishes order 19 and another order 20. At their next starts the first save goes up, the
  second as the other side of a split. The owner picks a side in the launcher; the player on the other side is asked, may stay, and is asked again once
  the group has finished something more. Undo puts back what the story belonged to, and the offer comes again.
- The owner's list in the launcher: back to an older save, forward again, and emptying the group's story. The next player's save then starts it anew.
- A game cut off after the player's things were given back and before the first save: the next start makes the same things again in the same
  places, none twice.
- Test 6: catching up and Undo at the next start, before that game was ever started: the earlier save is back, and the offer comes again.
- Found on the way: a copy could lie under the hatch of the terminal's cargo lift ([case-ledger.md](case-ledger.md)); a far friend's cases were
  called missing; the display lay over the game's own order list after a load.

## What the code says

Read on 2026-12-27; nothing here was run.

- 82 story orders, 48 of them main (`mod/orders.h`, detail 0). Ids stay under 1,000.
- `storyfinish::Coverage`: 32 orders, 1,024 bytes, side orders included, only completions seen since the baseline.
- Only a host captures: `mod/storyfinish.cpp`, the condition around `finish=="host"` in `mod_runtime_events.cpp`, and the owner check of the launcher's
  finish flow. For a player it is enough to let the capture run without them; the hand-in rule of `story_finish` stays as it is.
- The save store keeps three saves and one upload at a time; a newer `begin` throws the older one away.
- A saved game carries the player's account and no edition. Steam saves have been loaded in the Xbox copy; nothing is known of the other direction.
- `takeHostSave` works for any playthrough. Only the launcher's flow keeps a host from it.

## Owner decisions

Decided by the owner on 2026-12-27, all as recommended.

| Question | Decision |
|---|---|
| Who may publish in a Friends server? | `everyone` with the invite. With `members` the feature silently does nothing until the host marks people |
| Ask, or catch up automatically? | Ask |
| Who settles a split? | The owner, not a vote |
| Likes and porter grade after catching up | Take the uploader's in version 1, and say so |
| What if a player does not want it? | Whatever not everyone would want is an option: a rule for the server, a switch for each player |
| Release before the player's own gear is kept? | No, unless phase 0 shows it cannot be done |
