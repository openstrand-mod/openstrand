# Strand server client

How the game signs in to the players' own server, and the features built on it: shared lockers, received structures,
the player's own strand and offering it. Engineering reference. Paths are relative to the repository root; a file name
without a folder is in `mod/`. The server side: [What it speaks](../server-api.md#game-gateway-http-api), [An
object's own id](../server-api.md#an-objects-own-id), [Shared
lockers](../server-api.md#shared-lockers), [Identity](../server-api.md#identity-keys-and-request-signing).
Configuration keys: [configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

- [Shared lockers](#shared-lockers)
- [Received structures built](#received-structures-built)
- [The player's own strand](#the-players-own-strand)
- [Offering your existing strand](#offering-your-existing-strand)

Configuration: `online_server` (off by default).

`"online_server": "http://ADDRESS:PORT/path"` (game provider and `game_thread`) connects the game's own online layer to
a server the players run (`world/README.md`). The address is numeric and loopback, the partner's (`peer`) or the
listed `server` ([A group config](../configuration.md#a-group-config-no-partner)); anything else is refused when the config is read, and the proxy's network policy would refuse the connection anyway.
The mod then does three things in the game (`online.h`; addresses in `game_offsets.md`, "Sign-in"):

- points the game's sign-in address string at the server;
- replaces the two functions every gateway body passes through with a pass-through, so bodies are plain JSON instead
  of being encrypted under a key of the publisher's service;
- asks the game's login task to sign in while it is idle (at most five times, 30 s apart): the title menu's login
  message, which makes that call in a normal game, never arrives in a modded copy;
- puts a signed-in game back to signed in when a Steam ticket answer that is not its own knocked its finished login
  task back to step 3 (at most 16 times): the game takes any ticket answer that reaches it as its own, and a second
  game on the same Steam account (two copies on one PC) asking for its ticket left the first one signed out for good,
  so it made no mission, object or like call again (live 2026-11-21, every two-copy run; `game_offsets.md`, "Sign-in").

The log says `ONLINE server …`, `ONLINE sign-in asked`, `ONLINE login task knocked back to step 3 …: signed in again`
and each change of the login task, with `(signed in)` at the end. Game-free tests: the address rules, the asking and
the putting back, eight mutants (`online_test.cpp`).

## Shared lockers

The game's own, through the server.

What a player leaves in a facility's shared locker reaches the other players at that facility through the game's own
mission calls, which a signed-in game makes by itself: `addMissions` when cargo is left, `findMissions` when the porter
arrives at a place (not when it walks about inside one) and every ten minutes, `setMissionProgress` when it is taken (`game_offsets.md`, "Shared lockers
through the server"). `openstrand-server` answers them ([Shared lockers](../server-api.md#shared-lockers); its rule `lockers`), and the
game itself puts a handed mission into that facility's shared locker. The mod adds no key and no code for it: group play
already signs the game in (`online_server`). Cargo in a locker is in a carrier, not in the world, so the case ledger never
shares it as cargo set down. If a live run shows that the game does not do one of these steps by itself, the mod would
have to fill the locker from the server's list with the game's own routine; that is not built.

## Received structures built

Configuration: `build_received` (off by default).

Every shelter served in early runs had been placed about 40 m under the ground (a height taken from cairns, not
from the ground there), and the game's floor check removes such a structure. A real build is uploaded at its real
height.

A received shelter is told to recheck its floor about a second after it is made (bridges never are), and then meets
the area check the game runs on other players' structures (not inside an unconstructable or a construction-offline
area) and its floor check (`game_offsets.md`, "Why received rain shelters are removed"). The request change therefore
also marks the area check done, as the save's received structures have it.

The game makes another player's structure from the server's answer as a pending Net record and then holds it back:
a bridge, safe house or jump stand is built only while the porter is at least 1 km from it, and every received
structure must pass the game's placement check, which (read statically) holds other players' structures to a wider
spacing than the porter's own. Live (2026-11-17, `game_offsets.md`, "Received structures built"): a served 30 m bridge stayed unbuilt
with the porter 9 m and 1378 m from it, and served rain shelters were taken down within 1 to 3 s.

With `"build_received": true` (needs `online_server`) the mod does two things:

- **The request change** (from the first frame; `game_offsets.md`, "Received structures kept from their first
  frame"). Right after it points the game's sign-in address at the server, before it asks the game to sign in, the
  mod changes two bytes of the game's code that builds a request for each object of a server's answer: the request
  then keeps the defaults that make the record skip the range test (object `+0xaa` 0x10) and the placement check (no
  0x20), and says the area check is done (object `+0xaf` 0x20). The record is made with those flags and built in the
  frame it is made, like the save's received structures, and when the game later rechecks its floor only the floor
  check runs. Needed because the game makes, walks and refuses a received rain shelter inside one frame, before any
  tick of the mod; the area check is what most likely took received shelters down after that (medium, static). The mod checks the code is this build's before it writes (the builder's first bytes and the 0x28
  bytes around the two), reads it back, puts it back if a write fails, and leaves it so for the run (answers only come
  from the server the config names). Only requests built from an answer are affected: the porter's builds, the save,
  the mod's copies of a partner's structures and roads come from other code.
- **The scan.** While the game is signed in to that server, the mod looks at the construction records on the game
  thread at every tick (at most 20 times a second) and, for each record the game has just made from that server's
  answer, writes one byte: object `+0xaa` gets 0x10 (skip the range test) and loses 0x20 (skip the placement check).
  The game then builds it itself. With the request change in place it finds nothing to do; it does the work alone when
  the code differs. Live with the mod (2026-11-17, before the request change): the scan caught a served 30 m bridge
  in state 0 and the game built it at once (state 2), unloaded it at 1.3 km and built it again on the way back; it
  never saw a served rain shelter.

**The trade-off.** The game's own placement check is skipped for received structures, so one may overlap a structure
in your world: one of yours, one of the game's, or one another player built that your save already has. The area check
is skipped too, so one may stand where the game keeps other players' structures out (an unconstructable or
construction-offline area, such as around a facility); the save's received structures already may. The floor check is
kept: a structure served where there is no floor is still taken down, or moved onto the floor. The server
already spreads what it hands a game: two objects of one kind in one answer are at least `spread` metres apart (20
by default; [Which objects a game is handed](../../hosting/server-rules.md#which-objects-a-game-receives)). It cannot know what stands in your world.

What the scan changes: only records owned by another player (Net), in state 0, with `+0xaa` 0x20 set and 0x10 clear, not
marked for removal (`+0xaa` 0x40, `+0xab` bit 0) and with an online id. Left alone: the porter's own (Player) and the
game's (Stage) records, the records of the save (they carry 0x10 already), what the game has refused or built, and
the Net copies the mod makes of a partner's structures (no online id). Each record once, by record id and online id.
The two flag bytes are read again just before the write, and nothing is written if they changed. Nothing without
the option, without `online_server` or before the game is signed in.

Log: `RECEIVED answer requests changed: ...` once (or `already changed`, or `not changed: the game's code differs` /
`a write failed`, then `(the scan alone)`), `RECEIVED on` (and `RECEIVED off` when the sign-in goes), one `RECEIVED
building <kind> <online id> (range and placement checks skipped): record N, type T, +0xaa 20 -> 10` per record the
scan changes, and `RECEIVED first scan: X ms` once. `mod_status` has `"received_structures": {on, answers, built,
skipped}` (answers: `patched`, `already`, `differs`, `failed` or `off`; skipped: chosen, then not written because the
bytes had changed or the write failed).

Cost: each tick copies the used part of the construction table once (0x710 bytes a slot, from the top slot down to the
lowest slot on the manager's object list, which fills from the top: 225 structures in the top slots are about 0.4 MB,
the whole pool of 3,140 slots 5.7 MB;
the copy the structure sync makes every 500 ms), reads 0x18 bytes of each record in state 0 and the online id of each candidate. Not
measured in a game; the tick profiler logs the stage `received` when it takes over 1 ms. The request change costs
nothing per frame.

Not known yet: whether a served rain shelter stands with the request change (the live check: a bridge and a shelter
served with the option, both records in state 2, the shelter's `+0xaf` 0x24, both still there after several minutes,
no `RECEIVED building` line; if the shelter still goes, the floor check is next); whether a structure built this way
stays after a load; what the game does with one that overlaps.

Tests: `received_test.cpp` over a fake process memory (the scan, what is changed and left alone, the one byte, once
per record, a slot reused for another object, the bytes changed between the scan and the write, a failed write; the
request change: the two bytes and nothing else, what the builder's stores then do to a request, run from the bytes
themselves, the area check marked done, already changed, code that differs, a failed or silent write put back),
mutants OPTION, SERVER, BUILT, PLAYER, SAVED, REMOVAL, ONLINE, ONCE, RECHECK and EARLY_OPTION, PLACEMENT, AREA (the
earlier change, which left the area check to run), RANGE, HOLD, IDENTITY, AGAIN, READBACK,
ROLLBACK (`test_game_thread_mutants.py received`); the config in `unit.cpp` (mutant CONFIG_RECEIVED).

## The player's own strand

`own_strand.h`: a reader, not wired into the mod.

A read-only reader for what in a game's memory is the player's own (the launcher's "My strand" and a live probe;
`game_offsets.md`, "The player's own strand"): construction records whose owner byte says Player variant (built in
this save, or handed back by a server as his), and online objects whose creator is the signed-in player (the
game's user id 1, filed in an area's second list), joined by online id into one list with the server's letter, the
area, the position and the level. Likes are not read from the game (where it keeps them is unknown); a server's
counts are merged in by online id. Static research only: nothing of it has been read from a running game yet. Its
structure reader also gives each object's flag bytes (`+0xa8..+0xab`) and can skip records early; `build_received`
scans with it (above). Game-free: `own_strand_test.cpp` over a fake process memory, eleven mutants (family `own` in
`test_game_thread_mutants.py`).

## Offering your existing strand

Configuration: `offer_strand` (off by default).

The structures a save already holds were built before this server: some never reached any server (no online id),
some have an id from the original online service. The owner's decision (2026-11-17): offering them is an option.
The player says whether his older strand may be offered to a server (`offer_old` in the launcher, kept by the server:
[The players' choices](../../hosting/server-rules.md#player-choices)); this option lets his game act on it. The launcher turns it on in
every group config that has a notice token, so his choice on that server alone decides (`launcher/README.md`).

What is live and what is not:

- **Live (2026-11-17, one game, Episode 3 save, signed in to `openstrand-server`):** the game's own retry. With the porter
  teleported within 15 m of one of the save's own 30 m bridges with no online id, the game sent `createObject` by
  itself within 40 s; the server stored it and the record then held the server's id (`game_offsets.md`, "Offering the
  player's existing strand"). The save had 30 own records, about half with an id of the original service.
- **Not live:** the mod calling the game for it. Everything below is built and tested without a game.

With `"offer_strand": true` (needs `online_server` and `strand_token`, the notice token the launcher takes) the mod
reads the server's word on the player's older strand with that token (`offer_old` in the answer of `/coop/notices`,
[Strand notices](strand-notices.md)). While the game is signed in to the server the config names and that word is `yes`, it waits
20 s (the game's own area requests and uploads first) and then, on the game thread and only while the porter is in play
(not loading, not in a cutscene or event):

1. reads the construction records the porter built (owner byte 1, built: `own_strand::readStructures`);
2. keeps those the game uploads (`offer_strand::plan`: not refused by the game, `+0xab` bit 7; a kind with a server
   letter); an id of the original service only when the server keeps it (the kind's letter in lower case and 12
   letters or digits: some of that service's ids start with a capital letter, and are left out);
3. asks the game for one of them: no online id, `0x2c9ed40(object)`, the very call the game's own retry makes (it
   queues the game's `createObject` and sets the record's retry timer to 120 s); an id of the original service, the
   uploader's slot `0x68` (`0x3484f80`), the game's re-create (its body and `"id"`), which the server keeps under that
   id ([An object's own id](../server-api.md#an-objects-own-id));
4. waits for that one: done when the record has its online id (uploaded), when the game no longer has it in its queue
   or in flight (the uploader's lists at `+0x58`/`+0x68`, `+0x78`/`+0x88`: refused, or for a re-create sent), when the
   record is gone, or after a minute; then 1 s, and the next.

Each record is asked for once per run, whatever came of it. Nothing without the option, without `online_server`,
before the game is signed in, or without the server's yes (a server that does not say, or a token it refused, is
no); when any of that goes, nothing more is asked (the one asked last stays in the game's queue). What is uploaded
goes through the server's policy as any upload: shared, held, kept or waiting, and with `strand_notices` the player is
told as for a new build.

Calls into the game, checked: before the first one, the code of `0x2c9ed40` (all 44 bytes: it reads the uploader
through the pointer at `0x4df9df0`, calls slot `0x28`, sets `+0x518`) and the first 40 bytes of `0x3484f80` must each
be found exactly once in the image, at those addresses, or the option logs `OFFER unavailable` and does nothing.
Before every call the uploader is found as the game's call finds it (`[[image+0x4df9df0]]`, that pointer being
`image+0x7c18670`) and must have its class (`0x3edecc8`) with `0x3485040` in slot `0x28` and `0x3484f80` in slot
`0x68`; otherwise nothing is called (`OFFER stopped`). The object passed is a record of this tick's scan.

Log: `OFFER on` / `OFFER off`, `OFFER N own structures to upload, M to send again with their ids, K left out`, one
`OFFER asked the game to upload <kind> record N (on no server)` (or `to send again <kind> <id> ...`) per record, then
one of `uploaded, the server's id is in the record`, `sent again with its id`, `answered without an id`, `the game did
not queue it`, `gone before an answer`, `no answer within a minute`; `OFFER nothing more to offer: ...` at the end.
`mod_status` has `"offer_strand": {on, asked, uploaded, sent_again, refused, no_answer, not_queued, gone, left_out,
stopped}` and `"strand": {..., offer_old}`.

The body is the game's own, so it carries what the record has from the original service: the like count (`lp`),
`tags` (`ps4`) and in `mt` the accounts of the players who delivered materials. The server takes the accounts out
([An object's own id](../server-api.md#an-objects-own-id)). The game-free `body` below makes the same body from memory for a mod
that would not call the game; it is not used.

A live run must check first: the log's `OFFER the game's upload call and re-create queue are this build's`; after the
20 s, one `asked` line and, within seconds, its `uploaded` line with the server storing the object under that player
(`openstrand-server`'s log: `object ... type ... by ...`); that the game keeps running and the porter's world is unchanged;
then the records one by one (about 15 without an id on the Episode 3 save) and the re-creates (the server's log shows
the original id kept); and `mod_status` `offer_strand` against the log.

Not known yet: whether the game's queue processor runs the upload of a record far from the porter (its retry only
fires within 15 m; the queue itself has no distance test, read statically); whether a re-create is answered as the
server answers it (the game ignores the answer's id); whether the uploader's in-flight pointer is cleared after every
answer (read statically at `0x34892b2` and `0x3488216`; if not, each one waits the minute).

Also here, game-free and not used by the mod: `read` takes the fields from a construction object; `body` makes the body
the game would send (map cell from `cell`, angles from `angles`, the f32 arithmetic of the game), not for climbing
ropes, and without `mt`, `rmt`, `tags` and `ci`.

Tests: `offer_strand_test.cpp` over a fake process memory and a scripted game: which records and how; the settle
wait; one at a time; uploaded when the id comes, sent again when the re-create leaves the queue; nothing more, then a
new record found at the next look and none asked twice; refused, not queued, a minute without an answer, gone; off
and on again; nothing read or asked out of play; a call that is not made stops it; the code (found once at its address, twice, elsewhere, a changed
slot, a changed callee); the uploader (its pointer, class and both slots); the queues (listed, in flight, neither, a
count that is none); and the body. Mutants (family `offer` in `test_game_thread_mutants.py`): OWNER, PENDING, HELD,
SHAPE, CLAMP, POLE, FLOAT, BRIDGE, OPTION, SIGNED, YES, KEPT, SETTLE, TIMEOUT, PACE, ONCE, SIGNATURE, IDENTITY, READY. The
config in `unit.cpp` (mutant CONFIG_OFFER); the server's word read through the real server in `test_strand_notices.py`
(above).
