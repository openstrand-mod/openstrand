# Pings and likes in group play

Pings and likes between players near each other. Engineering reference. Paths are relative to the repository root; a
file name without a folder is in `mod/`. The server side: [Pings and likes](../server-api.md#signals-pings-likes-quick-chat-rescue-carry-scans-races-struggle-assist)). Configuration keys: [configuration.md](../configuration.md). Status:
[STATUS.md](../../../STATUS.md); evidence: [docs/verification/mod.md](../../verification/mod.md).

Configuration: `group_pings` (off by default).

The partner's pings (map pins, "The partner on the map, and pings") and likes ("Likes for the partner") for many
players. With `"group_pings": true` in a group config over the broadcast relay (`grouppings.h`):

- **B** pings where this porter stands. The ping goes to the server as a SIGNAL ([Pings and
  likes](../wire-protocol.md#pings-and-likes)), which passes it to the players near who are shown him ([Pings and likes](../server-api.md#signals-pings-likes-quick-chat-rescue-carry-scans-races-struggle-assist). In each of
  their games it is a HUD marker at that place for 30 s, with the kind the far players' markers use (0x98: drawn at any
  distance and pinned to the screen's edge; `hudmarkers.h`, a second set on the same hook with ids of its own), and a
  line in the info log: "Ann pinged a place 120 m away." ("here" within 5 m). His own game shows his ping on his HUD
  too. A player's newer ping replaces his older one; at most 16 are shown, each (sender, serial) once.
- **B held** (0.5 s, 2026-11-21, not run in a game) pings **where the player looks** instead: while B is down the HUD
  markers' hook reads the camera the HUD projects with, with the game's own call (`hudmarkers.h` Camera;
  `game_offsets.md`, "Where the player looks"); the ray of the camera row that points at the porter meets the plane of
  his feet (the ground under the point is not read), at most 290 m from him (the server's 300 m, less a margin), else
  290 m along the ray's heading. No camera read (the hook not on, its call not found, a camera not near the porter): the
  ping goes where he stands. A tap is still the ping where he stands, now on release; one ping a second either way.
  Log: `PING sent at X,Y,Z (aimed: camera row R, D m from the porter[, at the limit])` or `(aimed, but ...: where the
  porter stands)`; status `group_pings.aimed`. Tests: `grouppings_test.cpp` (PingPress, aim), mutants
  `GROUPPINGS_HOLD`, `_AIM_AXIS`, `_AIM_REACH`; `test_pings_group.py` `aimed` (the fake HUD's camera set by
  `mod_test_set_camera`).
- **L** gives the nearest other player shown here within 25 m a like. The server passes it only to that player, while
  he is near the sender, is shown him and is within 50 m of him; his game gives his porter the like the game's own way,
  as the partner's (`likes.h`, the like counter popup; real, saved likes), and the info log says "Ann sent you a like.".
  At most one like every 1.5 s is sent; a game gives each (sender, serial) once, at most 3 a minute from one sender and
  10 a minute in all. With nobody near: "Nobody is near enough to like." and nothing is sent.
- Both keys work only in the world, outside a game event, and not while typing a chat line. At most one signal every
  500 ms and 20 a minute leave a game, which the server holds to as well. F1 lists both keys.

**Why the relay and not the server's events (`…/coop/events`).** The relay already knows who is near whom and who is
shown whom: a ping reaches exactly the players who can see its porter, a player's choice of whom he sees (`show_others`,
the server's cap) holds for pings and likes as for bodies, a like can be held to the players next to each other by the
server's own record of where they are, nothing is stored, no policy setting is added, and it arrives within a datagram's
time instead of the next two-second read. The events table keeps one value per kind and key and hands it to every
player on the server, which would have needed a target, a sender and a place it does not have, and would have told
every player on the server where someone stands.

Log lines: `PINGS on (group play): ...`, `PING sent at X,Y,Z`, `PING from NAME at X,Y,Z (D m)`, `PING not sent: ...`,
`HUD pings: N`, `HUD markers: N pings, HUD frames F records added A kept K` (every 10 s without `player_hud`: kept
counts the records the HUD's list took), `LIKE sent to NAME`, `LIKE received from NAME`, `LIKE from NAME dropped: not in play|too many|no likes
state`, `LIKE not sent: nobody within 25 m|...`. Places are in the core's axes (x, y up, z). The fake world's status has
`group_pings` (`on`, `pings_sent`, `pings_shown`, `likes_sent`, `likes_given`, `hud`: the ping markers published).

Tests: `grouppings_test.cpp` (pings once each, one per sender, for 30 s, at most 16, their ids; the like's target; the
likes given; the line), six mutants (`GROUPPINGS_IDS`, `_LIFE`, `_DEDUPE`, `_RANGE`, `_NEAREST`, `_GATE`); the config
rule in `unit.cpp` (`CONFIG_GROUP_PINGS`); the ping notice in `notice_test.cpp`; the F1 line in `help_test.cpp`; the wire
and the relay in `core/` and `world/`; and `test_pings_group.py`: four fake-world games through the real `openstrand-server`:
Ann's ping in her own HUD, in the HUD and info log of the two players near her and not of the far one, her like given to
the nearest (Bob) and not to Cee, the far player's like sent to nobody; the mutant build `fake-pings-group.so` (B sends
nothing) fails it.

Not run in a game. A live run must check: that the ping's marker shows at the place (the kind is the far players'
placeholder icon), that the info-log line and the like popup show, that B and L do nothing else in the game's default
keys (both were the partner path's keys, and L is live there), and that a ping from 300 m shows at the screen's edge.
A ping where the player looks: built (above), not run in a game; a live run must check which camera row the log names
and that the marker lands where the screen's centre was. Not built: gestures. Others' bodies mirror their
porters' animation controls in broadcast mode too, so a gesture the game plays on a porter may already show on his body
here; whether it does is unknown until a live run looks, and nothing plays one on a key.
Gestures are the next section.
