# Signs at once

Signs other players put up appear at once. Engineering reference. Paths are relative to the repository root; a file
name without a folder is in `mod/`. The server side: [Signs, at once](../server-api.md#notice-token-and-mod-endpoints)). Configuration keys: [configuration.md](../configuration.md). Status:
[STATUS.md](../../../STATUS.md); evidence: [docs/verification/mod.md](../../verification/mod.md).

Configuration: `group_signs` (off by default).

Signs (the game's signboards: warnings, directions, rest and speed signs and the rest of `EDSSignboardType`) are ordinary
uploads of kind `t` with the sign's kind in `st` and its comment in `c`; the game asks the server for other players'
signs only when it loads an area, and `…/coop/built` leaves them out, so in group play a sign another player put up would
stand at your next load of that area. With `group_signs` (needs `online_server`, `strand_token` and `game_thread`), the mod
reads `…/coop/signs` ([Signs, at once](../server-api.md#notice-token-and-mod-endpoints) with the notice token on a thread of its own, at the
server's pace (3 s), and once a second on the game thread:

- **Puts up** each sign it lacks within 2 km of the porter, nearest first, four at a time, through the game's own steps for
  a served sign (`game_offsets.md`, "Signs at once"): its phrases looked up in the game's tables (a phrase the tables lack
  refuses the sign, as the game does), its kind parsed from the name, a sign record with the server's id, the builder's
  user, the area, the place and the rotation, made by the sign manager, then each comment with its phrases, writer and
  likes. The manager refuses a sign within 10 m of one of the same kind (5 m of another kind, 15 m within one set of
  kinds), and in a place signs may not stand; such a sign is not tried again unless the server lists it moved. A sign
  that does not appear within 10 s is tried again, and given up after three tries. The mod stops at 120 other players'
  signs in the game (the game holds 150 and drops its oldest for a new one past that).
- **Takes down** a sign the server lists as removed, or a full read no longer lists: only another player's sign (Net)
  under that id, never the player's own or the game's.
- **Shows likes** again when the server lists a sign again with other likes (a like lists it again): its comments' likes
  and deleted flags, as a new answer does.

A sign the game was handed itself (its own area load) under the same id is left standing and gets the server's likes;
a later area load does not make it twice (the manager refuses a second sign at the same place). The log says `SIGNS on`,
`SIGNS read …`, `SIGNS put up ID kind K comments N at …`, `SIGNS refused ID: why`, `SIGNS taken down ID`, `SIGNS likes
ID: N` and `SIGNS given up: …`. Unknown until a live run: whether a sign made this way is drawn, shows its comment and
likes, and is saved; whether liking it in the game sends `sendLike` (the game keeps no online element for it); and whether
the player's own signs placed through the game's menu are uploaded. `groupsigns.h`; tests `groupsigns_test.cpp`
(mutants `PHRASES`, `EXP`, `FULL_KEEPS`, `REMOVED_KEPT`, `REMOVE_OWN`, `LIKES_STALE`, `FAR`, `RETRY_AT_ONCE`, `CAP`),
`test_signs_group.py` (the fake world through the real server; mutant build `fake-signs-token.so`), config mutant
`CONFIG_SIGNS`. Not in the launcher's group config yet.
