# Odradek scans in group play

Scans shared with the players near. Engineering reference. Paths are relative to the repository root; a file name
without a folder is in `mod/`. Configuration keys: [configuration.md](../configuration.md). Status:
[STATUS.md](../../../STATUS.md); evidence: [docs/verification/mod.md](../../verification/mod.md).

Configuration: `group_scan` (off by default).

With `"group_scan": true` in a group config (it needs the same as `group_pings`: `relay_mode` broadcast, `others`,
`game_thread`, `puppet_probe`, no `peer`), this porter's Odradek scan goes to the players near him, and theirs come to
him (`groupscan.h`; `game_offsets.md`, "Odradek scan"; the wire: `core/broadcast.h`, a SIGNAL of kind 69 with its
marks; the server: [Pings and likes](../server-api.md#signals-pings-likes-quick-chat-rescue-carry-scans-races-struggle-assist)). The launcher writes the key when it is chosen on Group settings (with other players shown).

- **Sending.** The mod reads the porter's scan counter (read-only, ten times a second; the same counter as
  `partner_scan`). When it goes up (never the first value seen, nor after an unreadable or lower one), it waits 3 s for
  the scan's wave to spread, then reads what the scan found: the BTs it revealed (the porter's Odradek reaction points
  the pulse reached, each an actor of the gazer unit, sent by its locator UUID, which is the same in every game) and the
  cargo lying in the world within the scanner's range (the range the game wrote at the pulse, 100 m when unreadable;
  which cargo the game itself marked is not read). At most 32 marks, BTs first, each kind nearest first, none beyond the
  range and 50 m; at most one scan every 4 s, under the relay's signal rate (one every 500 ms, 20 a minute, pings and
  likes included). The place sent is where the porter stood when the pulse fired.
- **Receiving.** A scan from a player near who is shown here is told once in the info log: "Ann scanned: 2 BTs, 5
  cargo near you." (within the scan's range and 60 m), "Ann scanned 240 m away: 1 BT.", "Ann scanned: nothing found.";
  its marks go on the HUD for 20 s with the pings (one scan per sender, his newer replacing his older, at most four
  senders), a BT at the place of the same BT in this game when it is loaded (found by its UUID), else where the
  sender's game had it; cargo where it lay in his game. The game's own reveal (the BT drawn, terrain colours) is not
  done: statically it is two calls whose arguments are only partly read, and the live experiment that would settle it
  is written in `game_offsets.md` ("Showing a scan from code").

Log lines: `SCAN on (group play): ...`, `SCAN sent: B BTs, C cargo, range R m, pulse N`, `SCAN not sent: offline|(the
signals' rate ...)`, `SCAN from NAME at X,Y,Z: B BTs, C cargo, range R m (D m away)` (the core's axes, y up), `HUD scan
marks: N`. The status has `group_scan` (`on`, `sent`, `told`, `shown`, `hud_marks`, `last_sent`: `bts`, `cargo`,
`range`); the marks themselves are in `group_pings.hud`.

Tests: `groupscan_test.cpp` (when a scan is read and sent, the marks chosen, the others' scans shown and told, the line,
and the readers over a sparse fake memory: the reaction points of one pulse, the range, the gazer unit's actors), 13
mutants (`GROUPSCAN_OWNER`, `_STALE`, `_LEARN`, `_SETTLE`, `_GAP`, `_REACH`, `_TWICE`, `_ORDER`, `_LIFE`, `_OWN`,
`_DEDUPE`, `_LOCAL`, `_NEAR`); the config rule in `unit.cpp` (`CONFIG_GROUP_SCAN`); the wire and the client in
`core/tests/broadcast.cpp` (`BCAST_WIRE_SCAN`, `BCAST_CLIENT_SCAN_APART`); the relay in `world/broadcast_test.cpp`
(`RELAY_SCAN_LIKE`); and `test_scan_group.py`: four fake-world games through the real `openstrand-server` (the fake porter's
scan given through `mod_test_scan`): Ann's scan sent once with the BT beyond her range left out, told and shown on the
HUD of the two players near her at the places her game had them, nothing at the far player's or on her own HUD; the
mutant build `fake-scan-group.so` (her scan read, never sent) fails it.

Not run in a game. A live run (two copies, `group_scan` on both, a BT area in timefall, Episode 3 save) must check, in
the scanner's log: `SCAN sent` after each scan with a BT count matching the BTs the game showed (and 0 BTs outside BT
areas), the range the game wrote (`range R m`; 100 means it was not read); in the other copy's log `SCAN from`, the info
log's line, and HUD marks where the BTs float in that copy (`HUD scan marks: N`; read the marks from `group_pings.hud`
and compare with the BTs' places from the actor manager). Unknown: whether `+0x2d` of a reaction point stays set for
the whole wave (the mod reads 3 s after the pulse), how long the game's own marks last, and how many cargo records lie
within a scan's range in a busy area (32 marks at most go).
