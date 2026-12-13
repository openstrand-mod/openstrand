# What others build, at once

Structures other players build appear at once, with builder names and likes. Engineering reference. Paths are relative
to the repository root; a file name without a folder is in `mod/`. The server side: [What others build, at
once](../server-api.md#notice-token-and-mod-endpoints), [Builder names](../../hosting/openstrand-link.md#builder-names-across-linked-servers). Configuration keys: [configuration.md](../configuration.md). Status:
[STATUS.md](../../../STATUS.md); evidence: [docs/verification/mod.md](../../verification/mod.md).

## What others build, at once

Configuration: with `build_received`.

The game asks the server for other players' structures only when it loads an area, and only for some kinds, so in group
play what another player builds would appear at your next load of that area, or never (a generator). With
`build_received`, with the notice token (whether or not the game's own sign-in holds), the mod reads `…/coop/built` ([What
others build, at once](../server-api.md#notice-token-and-mod-endpoints)) with the notice token on a thread of its own, at the server's pace (3 s), and once a second on
the game thread asks the game's construction queue for each structure it lacks within 2 km of the porter, nearest
first, four at a time: the Net variant at the server's place and rotation, with the server's online id on the record and
the area check counted as done, as received structures are made (`received.h`), and the per-kind data the game's own
builder takes from the server's record: a climbing rope's line (`ri`; without it the game's 30 m along x) and a
bridge's, chiral bridge's or jump stand's angle (`bi`; without it flat). A structure already there with that
online id (the game's own copy, or the player's) is left alone. One that does not appear within 10 s, or that the game
takes down again within 30 s of the ask (a jump stand at a near-flat angle), is asked again, and given up after three
asks. What the server lists as removed, or what a full read no longer lists, is taken down:
the Net copies only, a 3 m box around it. Under a world that is the server's the copies carry this server's id, so they
stand, the save leaves them out, and the next load builds them again.

The log says `LIVEBUILD on`, `LIVEBUILD read …`, `LIVEBUILD built ID type T record R at …`, `LIVEBUILD removed …` and
`LIVEBUILD given up: …`. The game's own `findQpidObjects` does not look for an online id before it builds, so when it
later serves a structure the mod built, the game holds it twice (`LIVEBUILD records with one online id twice`): the
mod's copy is then taken down, exactly that record (its online id emptied first, so the game's copy keeps its online
element), and the game's copy stays (`LIVEBUILD ID stands twice …: this mod's record R taken down`). Not covered:
upgrades and materials put into another player's structure (names and likes: `build_social`, next section).
`livebuild.h`; tests `livebuild_test.cpp`, mutants `BRIDGE`, `ROTATION`, `FULL_KEEPS`, `REMOVED_KEPT`, `REMOVE_OWN`,
`FAR`, `RETRY_AT_ONCE`, `ROPE_ZERO`, `ROPE_AXES`, `ROPE_UNREAD`, `REMOVING_STANDS`, `ANGLE_SCALE`, `ANGLE_UNREAD`,
`TWICE_KEPT`, `TWICE_ID_KEPT`.

## Builder names and likes on received structures

Configuration: `build_social` (off by default).

The game's own copies of other players' structures show the builder's name and likes on their hologram; the copies
`build_received` makes at once had neither, as the game makes them with an online id and no creator. With
`build_social` (needs `build_received`; the launcher writes both), on the game thread at the live build's step (once a
second), for each copy the server listed: the mod checks the record again (a Net copy, built or under construction,
the same record id and exactly the server's online id; never the player's own or the game's), gives it the server's
builder (`c`, the game's own user lookup, the same as for a structure the game asks for itself) with the name the
server says (`builder_name`: the player's name, "Name · Home" for a linked server's, "Name · collection"), makes the
game's like record for it, and sets its like total to the server's `lp`. Each copy is done once and again only when
the server's name or likes change or the game rebuilt the record (a load), so a quiet world makes no calls.
[What others build, at once](../server-api.md#notice-token-and-mod-endpoints): a like changes the object's version, so the next read (3 s) brings
the new count to every game.

Likes given to a player's structures reach them through the game's own path: the server keeps each like in their like
history and their game asks for it (`getLikeHistory`), awards it with the counter popup and writes the named "received
likes" line in the info log, as with the official servers. The game asks at a pace from its settings; with
`build_social` the mod changes that one instruction, before the game signs in, to every 3 s (`game_offsets.md`,
"Builder names and likes on live-built copies"; ten bytes compared first, and put back if a write stops part way). The award is the game's own, so it is
never counted twice and their save keeps it.

The log says `STRUCTURE SOCIAL native like history every 3 s`, `STRUCTURE SOCIAL native builder names and likes on`,
`STRUCTURE SOCIAL ID record R builder C "NAME" likes N user U key K` when one is given or its likes change, and
`STRUCTURE SOCIAL not applied to ID …` once per copy refused. Not covered: the likes of a copy that is the game's own
(it reads those from the server itself), and likes when the game's own sign-in is down (the history is read by the
game's online code; the copies and their names do not need it). `structure_social.h`; tests
`structure_social_test.cpp` (the identity checks, the memo, the instruction change interpreted), the `livebuild_test.cpp`
answer, mutants `CODE`, `PACE`, `HALF`, `OWN`, `ID`, `BIND`, `LIKES`, `STALE`, `REPEAT`, `PARSE` and the config mutant
`CONFIG_BUILD_SOCIAL`.
