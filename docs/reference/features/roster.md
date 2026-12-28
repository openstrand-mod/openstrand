# The player list

The players on the server, held on O. Engineering reference. Paths are relative to the repository root; a file name
without a folder is in `mod/`. The server side: [Players on the map](../server-api.md#chat-map-pins-travel-board-colours-and-statistics). Configuration keys: [configuration.md](../configuration.md). Status:
[STATUS.md](../../../STATUS.md); evidence: [docs/verification/mod.md](../../verification/mod.md).

Configuration: `group_roster` (off by default).

With the [group menu](group-menu.md) (the default where the overlay draws), O opens its **Players** page at a press: the players near you and on the
server, **Show me the way**, **Go to them** where the server allows travel, **Watch them**. What follows describes the list shown without the menu.

The co-op standard's player list and spectating, as far as this game allows (`roster.h`). With `"group_roster": true`
in a group config over the broadcast relay (the rule of `group_pings`: `others`, `game_thread`,
`puppet_probe`):

- **Hold O** (not the standard's Tab: the game binds Tab to its cuff links, and the mod cannot keep a key from the
  game; O is free in the recorded default bindings, `game_offsets.md` "Keys"). While the porter is in the world and no
  game event runs, the game's common telop (the caption F1's page uses, `help.h`) shows "Players: N · ping P ms" (P:
  this game's round trip to the server) and at most 32 players, eight rows per page, then "and N more":
  `   Bob  320 m NE  riding`. Near players come first, nearest first (the relay's players near, `others.h` and
  `crowd.h`); then the far ones from the server's map list (`mapicons.h`, needs `online_server`, `strand_token` and
  the server's rule `map` on; independent of `player_map`), nearest first, those in another area of the map as
  "another region", those without a place last.
  This porter is never listed, and a near player's map entry is left out. States, the first that applies: loading (their
  presence does not arrive), in private room, down, caught by BTs, riding. A player straight above or below shows only
  their distance; within 5 m, "here". Names are cut to 16 characters. **PgUp/PgDn** change the page, wrapping;
  picking a player also opens their page. The caption stays short at 720p; its actual readability still needs a live check.
- **Watch: ] and [** (while O is held) pick the next or previous player with a known place in this region, wrapping.
  Their row gets "> ", a line under the list says where they are ("Watching Bob: 320 m north-east"), their name tag reads
  ">> Bob <<" (with `partner_tag`), and a marker stands at their place, independently of `player_hud` and `group_pings`
  (the pings' set and look, `hudmarkers.h`). **Esc** stops watching (the game opens its pause menu too; whether the
  mod sees the menu as a game event and hides the list is a live check); letting go of O, a game event, or the player
  leaving or losing their place stops it as well.
- **The camera stays with the porter.** The game's camera exports only turn the porter's own camera (heading, pitch, a
  world position to keep in view); nothing makes it follow another body (`game_offsets.md`, "Watching another
  player", with the live experiment for a camera turn).
- **Drawing.** A key's change is drawn within 0.5 s; distances and the ping alone at most every 2 s, each draw the
  caption shown anew (its earlier text hidden first). F1 takes priority while held; the roster and its watch return
  closed, and O shows a fresh list when F1 is released. Chat typing and common dialogues also hide the roster.
  Lab: `puppet.roster` takes `at PIVOT X Y STAMP` to place the list (1920 x 1080 coordinates,
  default 0, 140, 120), as `puppet.help` does for F1.
- **Ping per player is not shown**: the relay carries no player's round trip. The title's ping is this game's to the
  server; a per-player value needs the server to report each player's round trip (a later change of the relay).
  Far players' state is unknown: `/coop/map` carries position and area only. A loading player without a position may
  disappear from both sources; this is a presence list, not a complete account list. Server map policy and visibility
  choices remain enforced, and linked servers' far players are not included.

Log lines: `ROSTER on (group play): hold O for the players, [ and ] watch one` (or `ROSTER off: O is another key of
this game's config`), `ROSTER shown: N players`, `ROSTER watching ID (NAME)`, `ROSTER nobody to watch: ...`, `ROSTER
watch off: Esc|released|a game event or menu|the player is gone|their place is not known here|closed`, `ROSTER hidden`,
`ROSTER at P X Y`, `ROSTER unavailable: ...`. The status has `group_roster` (`on`, `shown`, `watching`, `rows`, `left`,
`page` (zero based), `opens`, `draws`, `picks`, `stops`, `title` and `body` as lines, `mark`: the watched player's HUD mark, and in the fake
world `telop_up`).

Tests: `roster_test.cpp` (the rows' order, self and a near player's map entry left out, areas, states, the limit, the
words, picking, the list's ticks: shown while held and allowed, the redraw pace, Esc, release, a game event, a player
gone, the HUD not ready, eight-row pages and page keys) with eighteen mutants (`ROSTER_LOADING`, `_STATE_ORDER`,
`_SELF`, `_TWICE`, `_AREA`, `_ORDER`,
`_LIMIT`, `_DIRECTION`, `_PICK_PLACE`, `_EVENT`, `_RELEASE`, `_HIDE`, `_ESC`, `_GONE`, `_REFRESH`,
`_PAGE_LIMIT`, `_PAGE_KEYS`, `_PICK_PAGE`); the config rule in
`unit.cpp` (`CONFIG_GROUP_ROSTER`); and `test_roster_group.py`: four fake-world games through the real `openstrand-server`
(relay and map list). Ann holds O (a pad script): her list has Bob (30 m east, down), Cee (40 m north) and Dee (only on
the map, 2970 m above: "3.0 km"), never herself; ] watches Bob (their row, the watch line, ">> Bob <<" on their tag, the HUD
mark at their place without `player_hud` or `group_pings`), ] again Cee, [ returns to Bob, Esc stops it,
then a new watch stops on release; nobody else's list opens and Dee has the option off. Far players appear without
`player_map`. A second pad script checks F1 priority and return to O. The mutant build
`fake-roster-group.so` (the list never given the players near) must fail it. The server-backed test and its mutant
have not been run for this change; the pure tests and their eighteen mutants are game-free checks.

Not run in a game. A live run must check: that the eight-row pages (up to 32 players) stay readable at 1280 x 720
(and where to place them), that showing it anew every 2 s does not flicker or stack, that O, [ and ], PgUp/PgDn reach
the mod and nothing in the game, that F1 cleanly takes and releases the caption, the watched player's marker on the
HUD, and which way north is on the map (the rows take +x east and +z of the core's axes as north).

Operator steps (disposable copies, enforced networking, matching rebuilt proxy and mod, fresh isolation/module/network
probes before launch, `virtual_pad` enabled for the lab script):

1. Enable `group_roster` in a broadcast group config. Keep `player_map`, `player_hud` and `group_pings` off for the
   first check, with a valid `online_server` and `strand_token`; the server needs its `map` rule on. Place one other
   player 30 m east, a second 40 m north, and a third beyond the relay range. Have the first report down, caught,
   riding, private room and loading in separate phases. Read `group_roster.rows` and its text via `mod_status`.
2. At 1280x720, drive `pad.script` for this process stamp: `key O 2000`, `key O+xDD 1000`, `key O 1000`,
   `key O+xDD 1000`, `key O 1000`, `key O+xDB 1000`, `key O 1000`, `key O+ESC 1000`, `key O 1000`, `wait 1000`.
   Read `shown`, `watching`, `body`, `picks`, `stops`, the published `group_pings.hud` board and name tags. Check
   direction/distance against process poses; release must remove both caption and marker. Capture the caption to
   inspect clipping, wrapping and redraw flicker. The porter's camera must stay unchanged.
3. Repeat with 32 listed players. While holding O, send `key O+x22 1000` (PgDn), release back to `key O 1000`,
   repeat through all four pages, then `key O+x21 1000` (PgUp). Inspect each eight-row page. Hold O+F1, then O alone:
   the help page must take priority and return a fresh roster. Test a game event while watching; the marker and
   caption must disappear. Finally repeat with the server's `map` rule off: far rows must be absent.
