# Signals of the players near

Downed, caught and calling players near this one. Engineering reference. Paths are relative to the repository root; a
file name without a folder is in `mod/`. The server side: [Pings and likes](../server-api.md#signals-pings-likes-quick-chat-rescue-carry-scans-races-struggle-assist). Configuration keys: [configuration.md](../configuration.md). Status:
[STATUS.md](../../../STATUS.md); evidence: [docs/verification/mod.md](../../verification/mod.md).

Configuration: `group_signals`, `group_shout` (off by default).

The partner path's "is down", "caught by BTs", "calls out", shout voice and vitals on the tag ("The partner is down or
caught", "Shout, scan and vitals for the partner") for every player near. With `"group_signals": true` in a group config
over the broadcast relay (the same rule as `group_pings`: `relay_mode` broadcast, `others`, `game_thread`,
`puppet_probe`, no `peer`; `groupsignals.h`):

- **No message of its own.** Every game already publishes its porter's presence flags Down, Caught and Call (`vitals.h`:
  raised after 0.4 s of the state, a call held 1.5 s) and Rest, and the server copies presence to every player near
  who is shown him. Nothing new travels, the server is unchanged, and no rate budget is shared with pings and likes.
- **The info log**, by name, for each player near (shown here, within 300 m): "Ann is down.", "Ann is back on his
  feet.", "Bob has been caught by BTs.", "Bob got free.", "Cee is calling out.". Each player's own edges: "up" and
  "free" only close a line that was told; caught and then down is one story ("free" is not told while he is down); a
  call at most once every 8 s per player. A player first seen while down is told down; one who goes out of reach is
  forgotten without a line; one in a private room or cutscene keeps his state and is told nothing until he is shown
  again. At most 12 lines a minute for everybody (an "up" or "free" is always told); this porter's own id never.
  The lines go through the notices' queue (`notice.h`: one line every 2.5 s, at most four waiting, the oldest dropped).
- **The tags** (with `partner_tag`): each player's blood and stamina after his name, "Ann  B90 S30 heavy unsteady", a
  new text at most every 2 s per player (`signals.h` label and LabelPacer). This porter's own are published in the
  presence bytes the core has for health and stamina (92 and 93, 255 when not sent; [wire-protocol.md](../wire-protocol.md)): a percent in
  bits 0..6 (127 when not read) and "carrying too much" / "off balance" in bit 7 (the partner path's `Is_Loading_Over`
  and `Unbalance_Rate` reads). They are read twice a second from the porter's status component (`S = *(entity +
  0x54e0)`: blood `S+0xc0` of `S+0xc4`, stamina `S+0x110` of `S+0x104`; `game_offsets.md`, "Blood, stamina and battery:
  the real values", live 2026-11-19), move only by 5 points or more (empty and full exactly), and a state counts after
  0.6 s. A game that cannot read them sends 255 and shows nothing. Only with `group_signals`: the partner path's
  presence is unchanged.
- **`group_shout`** (needs `group_signals`): a call that starts within 80 m plays a voice line from the caller's body
  here, with the partner path's voice call (`signals.h` VoiceApi: the game's "play this body's sentence", container
  `partner_shout_voice`, 0 by default; refused for an entity that is not the body class), at most once every 4 s per
  player and 12 a minute in all, only in play.
- **The bodies' poses** were there before: a player who is down lies in the collapse, one caught by BTs is dragged,
  one resting sits (`others.h` drive, from the same flags; `partner_poses`).
- **A marker on him** (2026-11-21, not run in a game): each player near (shown, within 300 m) who is down, else caught,
  has a HUD marker at his place for as long as his presence says so, gone the tick it ends (`groupsignals.h`
  helpMarks; `hudmarkers.h` attachHelp, a third set on the HUD markers' hook, installed with `group_signals` too). Kind
  0x98 like the far players' (any distance, pinned to the screen's edge), restyled with the game's MULE "fainted" icon
  (0x95) while he is down and "restrained" (0x96) while BTs hold him (`game_offsets.md`, "Markers on a player who is down
  or caught"). Log `SIGNALS help markers: N`; the fake world's status `group_help` (id, tag 0x4844 down / 0x4843 caught,
  place). Tests: `groupsignals_test.cpp`, mutants `GROUPSIGNALS_HELP_HIDDEN`, `_HELP_STAYS`, `_HELP_LOOK`;
  `hudmarkers_test.cpp`, mutant `HUDMARKERS_HELP_LOOK`; `test_signals_group.py` `help` (down at the two near, then caught,
  then none; nothing at home or far; the mutant build `fake-signals-group.so` fails it).

Log lines: `SIGNALS on (group play): ...`, `SIGNALS gauges published: health byte H stamina byte S`, `SIGNALS from ID:
LINE`, `SIGNALS tag ID: TEXT` (each change of a player's tag text), `SHOUT voiced on the body of ID, container N`, `SHOUT of ID not voiced: not in play|no body|voice unavailable|voice
not found yet`, `SHOUT voice on (group play)`. The fake world's status has `group_signals` (`on`, `told`, `dropped`,
`watched`, `voices`, `gauges`: the two bytes published, `voiced`: the players whose call was voiced).

Tests: `groupsignals_test.cpp` (the bytes, the sender's steps and hold, the status reader, the lines and voices of the
players near, the rate limits, the tags) with thirteen mutants (`GROUPSIGNALS_NOTHING`, `_HOLD`, `_STEP`, `_RATE`,
`_RATE_LIMIT`, `_ECHO`, `_RANGE`, `_HIDDEN`, `_UNPAIRED`, `_FREE_DOWN`, `_CALL_GAP`, `_SHOUT_RANGE`, `_FORGET`); the
config rule in `unit.cpp` (`CONFIG_GROUP_SIGNALS`); and `test_signals_group.py`: four fake-world games through the real
`openstrand-server` (the fake porter's state and call set by `mod_test_set_vitals` and `mod_test_set_call`): Ann's gauges on
her tag in Bob's game; Ann down and up, Bob caught and free, Cee calling, each told once and in order at the two others
near, never in the player's own game, nothing at the far player's; Cee's call voiced on her body at Ann's and Bob's;
the mutant build `fake-signals-group.so` (the others' flags never looked at) fails it. A second property puts a `coop-swarm --signals`
stand-in beside one game ([The relay](../server-api.md#relay-udp-protocol)): its down, up, caught, free and call told by its name in
order, its gauges on its tag ("Sam 1001  B80 S50"), its call voiced; the live smoke test uses the same stand-in.

Not run in a game. A live run must check: the lines in the info log of the others near (a real down and a real call:
the flags are live in the partner path), the gauges on the tag following a sprint and a fall, and whether the voice
line plays from another player's body (the partner path ran the call without a fault but nobody judged what was heard;
which container holds a call-out is not known). The Odradek scan for the players near is its own option (`group_scan`,
[Odradek scans in group play](odradek-scan.md)). Not built: a marker for a player who is down.
