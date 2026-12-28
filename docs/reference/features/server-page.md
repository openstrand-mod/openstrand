# The server page

The server, its players and its rules on the game's common dialogue (P). Engineering reference. Paths are relative to
the repository root; a file name without a folder is in `mod/`. The server side: [Server
policy](../../hosting/server-rules.md), [Player statistics](../../hosting/administration.md#player-statistics). Configuration keys: [configuration.md](../configuration.md). Status:
[STATUS.md](../../../STATUS.md); evidence: [docs/verification/mod.md](../../verification/mod.md).

## The server page

Configuration: `server_info` (off by default; the launcher turns it on).

With the [group menu](group-menu.md) (the default where the overlay draws), **P** opens its **Players** page, which has the players, the deliveries under
way, the server's name, its statistics and its rules. What follows describes the pages shown without the menu.

P in the world opens the game's common dialogue: the server's display name and preset, how many players are connected
now and their names (at most 12, then "and N more"), who is near this porter, then the server's rules in plain words, five
to a page (**Next page**, **Close**, Esc). The page is read when the key is pressed, from `GET .../coop/policy` under the
prefix of `online_server`, on a thread of its own, waiting at most 3 s; if nothing comes it opens and says the server did not
answer. A server older than this page does not report who is connected: the page then gives the number of players it knows.
Text from the server is stripped of control characters. The key is not taken
when the config gives P to another feature. `serverinfo.h`; `mod_status` has `server_info` (`ready`, `open`, `opens`, `page`,
`pages`, `answered`).

## Players on the server page

`player_stats` (off by default; on in the launcher's group play with a notice token; needs `online_server` and
`strand_token`) adds the server's leaderboards to the server page: press **P** in the world and choose **Next page**
past the server's rules. With the server's rule `stats=everyone` there is a **Players N of M** page for each statistic
somebody has counted: the top five (this porter marked "(you)") and a **You** line with their rank, also when they are not
in the top five. With `stats=own` (the solo and public presets) the pages say other players' statistics are private
and list only their own totals, eight to a page. Distances are shown in metres or kilometres, time in minutes or hours.
A server from before statistics, or no answer from its route, leaves the server page as it was.

The mod reads `GET …/coop/stats` with its notice token right after the policy, both within the page's three seconds
(`serverinfo.h`, `WaitMs`), each time P is pressed. The totals are what this server accepted from the games since it
had statistics, not a save's whole history ([Player statistics](../../hosting/administration.md#player-statistics), has what is counted and what is
not). With `player_stats` the broadcast client also sends this porter's presence to the relay twice a second while
nobody is near (`core/CORE.md`, `ClientConfig::soloPresence`; no animation), so distance and time count when they play
alone; without it nothing is sent alone.

`playerstats.h` is the pure layout: text from the server cleaned and cut (names 24 characters, labels 48), at most 16
statistics and five leaders each, an answer over 64 KiB or of another format dropped. Tests: `playerstats_test.cpp`
(mutants `PLAYERSTATS_BOUND`, `OWN`, `UNITS`, `EMPTY`), the config in `unit.cpp` (mutant `CONFIG_PLAYER_STATS`), and
`test_serverinfo.py`, where a fake game reads the Players page from a fake server. Built and tested without a game;
not run live.
