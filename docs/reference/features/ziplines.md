# Zipline networks across players

Ziplines of different players linked into one network. Engineering reference. Paths are relative to the repository
root; a file name without a folder is in `mod/`. The server side: [Zipline networks across
players](../server-api.md#world-events). Configuration keys:
[configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

Configuration: `group_ziplines` (off by default).

In the game a zipline joins every zipline within its reach, other players' included, so the late game's networks
span players. Read statically (`game_offsets.md`, "Ziplines: how the game links them"): **a link is not data**. No
server message carries one (the upload and the answer hold a zipline's place, rotation and kind only), and nothing of
it is a record of its own. Each game links a zipline when the zipline is made: its construction queue calls the
zipline's set-up, which asks the construction manager for every zipline of the same world closer than the reach
(`PassableRadiusLv2` of the zipline's config; its value in the game's data was not read), whoever
built either and whatever state it is in, and puts each into the other's list both ways (weak handles, so a zipline
that goes leaves a null entry, which the game skips). Taking a zipline down removes it from every list it is in. So:

- **Others' ziplines can be linked to and ridden across** as soon as they stand in this game: `build_received` makes
  them as the game's own Net ziplines, the variant it makes for other players' (live for other kinds; not for a
  zipline yet), and the game links them like any other.
- **A link one player makes between his zipline and another's reaches the others** without being sent: every game
  that holds both ziplines links them itself. What has to travel is the ziplines (livebuild, at once) and their levels,
  because the reach follows the level.
- **Removing one end breaks the link everywhere**: the server lists it as removed, each game's livebuild takes its copy
  down, and the game's own removal takes it out of every list.

What `group_ziplines` adds, on the game thread every 5 s (`ziplines.h`):

- It reads every zipline (both class pointers checked: `DSZiplineConstructionPoint`) with its list, and checks them
  against the game's rule: two standing ziplines of one world closer than the reach of both must be linked both ways
  (one end made while the other's record was not in the table yet is the case the game misses), and none may stay
  linked to a zipline that does not stand. The second matters under a world that is the server's (`server_world`):
  the save's own ziplines are kept in state 0, and the game's range query looks at no state, so a server zipline built
  next to one of them is linked to a zipline nobody can see.
- What it finds at two checks running it repairs with the game's own pieces of its link routine, the ones the
  zipline's set-up and removal call (weak handle, the list's append, release and move; each checked by its first bytes
  and by the call sites in the zipline's own code before first use): at most eight a step, a pair at most three times.
- This player's own ziplines on the server (owner 1, level 2 and up) are said once per level to `…/coop/events` as
  `level` (key the hash of the online id, as structure levels are), so the others' games raise their copies with the
  game's own routine, independently of `group_enemies`, and the zipline reaches
  as far there. A level reached before this session is said too; a copy's level is never said by a game that does not
  own the zipline.
- Received levels are kept until the matching Net zipline streams in, including through a load or game event. Only
  levels 2 and 3 can raise a standing Net zipline; a save's own zipline and a newer local level stay as they are.
  At most eight upgrades are asked per check, each target at most three times until it changes or leaves the table.

Nothing new on the server: links are each game's, and levels use the world events it already keeps (30 days). The log
says `ZIPLINES on`, a line `ZIPLINES N here (… this player's, … other players'), L links (C between players), M
missing, G to ziplines not standing` when it changes, `ZIPLINES repaired: …`, `ZIPLINES ID is level N here -> server`;
the lab command `puppet.zipline` with `links STAMP` lists every zipline (`ZIPLINE …`). Tests: `ziplines_test.cpp` (a
fake construction table), `zipline_levels_test.cpp` (late arrivals, ownership, level bounds and retries), and
`test_ziplines_world.py` (three fake games through the real server with enemies off, late copies, the game-event gate,
no echo, reciprocal links and removal). Mutants: the `ziplines` and `ziplevel` families in
`test_game_thread_mutants.py`, plus the config's `CONFIG_GROUP_ZIPLINES`. Not run in a game: whether a Net zipline built by
livebuild is linked and ridden (the set-up call is read statically), the repair calls, and riding across.

Live check for an operator (not run):

1. Use two disposable copies on the supported build with the same mod wire identity and enforced network policy.
   Join the same private server on separate saves with ziplines unlocked. Add `group_ziplines: true` to both configs
   with `build_received`, `strand_token`, `game_thread` and `puppet_probe`; omit `peer`. Leave `group_enemies` off and
   set the server's `enemies` rule off. The launcher writes `group_ziplines` when it is chosen on Group settings (with the notice token and received structures).
2. Through each copy's `pad.script`, build one zipline per player in the same area within 200 m of the other.
   Write `links STAMP` to each process's `puppet.zipline` (`STAMP` is its run stamp). Read the actual construction
   table and weak-handle lists in both processes: type 22 for its own, 23 for a Net copy; both class pointers as in
   `game_offsets.md`; state 1, 2 or 4; equal world words; reciprocal record pointers at object `+0x528`. The `ZIPLINE`
   lines report those same fields. Within two checks (up to 10 s), expect no missing links or links to inactive targets.
3. Upgrade one player's zipline to level 2, then 3, through its menu and `pad.script`. Read record `+0x6c` in both
   games and the server's `level` event: the Net copy must reach that level, with one announcement per owned level
   and no echoed announcement. Keep the receiver away until after the announcement, then load the area: it must
   still receive the level. Repeat after restarting the receiver. Keep a save's own inactive zipline nearby under
   `server_world`; a standing zipline must have no link to it after two checks.
4. Drive each player onto the other player's zipline through `pad.script`, select the other endpoint and ride both
   ways. Read the player's position from each process before and after: it must travel from one endpoint to the
   other. Read `PassableRadius` and `PassableRadiusLv2` at config `+0x4a8` and `+0x4ac`; add an endpoint between
   those distances and verify that upgrading to level 2 permits the longer ride. Native collision/visibility checks may still refuse a link:
   whether these repair calls alone make every geometric connection rideable is unknown.
5. Dismantle one endpoint through its menu. Read its removal on the server, its disappearance from both construction
   tables and the surviving endpoint's weak-handle list: neither game may retain a live handle to the removed end.
   Load the saves without the server's world afterwards to verify their original ziplines are present again.
