# Gestures

The game's in-game gestures on keys, seen by the other players. Engineering reference. Paths are relative to the
repository root; a file name without a folder is in `mod/`. Configuration keys:
[configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

Configuration: `gestures` (off by default).

The game has no gesture menu outdoors (its key functions, `EDSFunction`, have none; the private room has its own four
buttons). Its in-game gestures are a player action of their own, `InGameGesture`, which the game's scripts start with a
player message (the script export `SendDSPlayerMessage`). With `"gestures": true` (requires `game_thread`,
`puppet_probe` and `partner_animation`) the keys **NumPad 1-5** send this porter one of those messages, the export's own
way, on the game thread (`gestures.h`; `game_offsets.md`, "Gestures"):

| Key | Message (name hash) | Argument | The game's request | `InGameGesture_Type` it sets |
|---|---|---|---|---|
| NumPad 1 | `0x26c38479` | 0 | 7 | 4 |
| NumPad 2 | `0x46fe4b26` | 0 | 6, variant 0 | 3 (`Temporary_Float0` 0) |
| NumPad 3 | `0x46fe4b26` | 1 | 6, variant 1 | 3 (`Temporary_Float0` 1) |
| NumPad 4 | `0x46fe4b26` | 2 | 6, variant 2 | 3 (`Temporary_Float0` 2) |
| NumPad 5 | `0x42b1876c` | 0 | 5 | not known statically |

What each one looks like is not known: the message names are not in the executable, and only a live run can name them
(the F1 page says "NumPad 1-5  Gestures" until then). Statically, request 7 holds its pose until a cancel input or 15 s,
and requests 5 and 6 also set two camera fields of the porter's (local only).

Nothing else is written: the porter plays the gesture with his own animation network, and the controls every player
already mirrors (`partner_animation`; the section on the partner's animation above) carry it: `Is_InGameGesture` (held),
`InGameGesture_Type` (stepped, never blended) and the entry's one-frame pulses `Action_Rewind` and `Action_Rewind_Long`
(kept as "rose" bits between sends, and merged across skipped samples in broadcast mode). So the partner's body and every
other player's body (within the server's animation distance) play it. A press is refused while this porter is not in
play (loading, cutscene, game event), while his controls cannot be read, or while they show him busy (riding, in the air,
down or caught, resting, in a private room, already gesturing, hit, dodging, picking up, using something, holding a gun,
drinking, playing the harmonica); and beyond one request every 2 s and ten a minute. The game's own action rules decide
the rest.

Log lines: `GESTURES on: NumPad 1-5 ...`, `GESTURES the game's gesture messages found` (or `unavailable: ...`),
`GESTURE N asked (message 0x..., argument A, request K)`, `GESTURE N refused: ...`, and the watch's
`GESTURE N played after T ms: InGameGesture_Type X, Temporary_Float0 Y` or `GESTURE N not played within 2000 ms`; and
for another player's gesture as his sample arrives (in group play), `GESTURE seen from NAME: InGameGesture_Type X (body
0x...)`. The status has `gestures` (`on`, `asked`, `refused`, `played`, `not_played`, `last_type`, `seen`).

Tests: `gestures_test.cpp` (the keys and messages, the busy porter, the pace, the watch, and a gesture through the mirror:
the frames of the gesture action's entry gathered and planned for a body, a short one between two sends, the type never
blended; another player's gesture seen once; a late observation cannot count as played), eleven mutants (`GESTURES_TABLE`,
`_BUSY`, `_GAP`, `_MINUTE`, `_UNREAD`, `_SEEN`, `_WATCH_LATE`, and the mirror's `CONTROLS_SHORT`, `_ROSE`,
`_PULSE_HELD`, `_BLEND_KINDS`); `gestures_group_test.cpp` sends gathered controls through the real broadcast clients and
relay in memory, on independent clocks: two nearby receivers get the flag, type, variant and entry once, including
when a receiving tick skips the complete gesture; a receiver at 100 m still gets presence and no animation. Three
mutants (`RELAY_BCAST_ANIMATION_FAR`, `CONTROLS_SHORT`, `CONTROLS_PULSE_HELD`) must fail it.
`make -j2 gestures-test` runs these tests and mutants (`MUTANT_JOBS=2` limits mutant builds too).
The config rule in `unit.cpp` (`CONFIG_GESTURES`); the F1 line in `help_test.cpp`; `test_gestures.py`: the
fake world's porter (the message recorded, the gesture played for 1.2 s): NumPad 1 asked and played with type 4, NumPad 2
refused while gesturing, NumPad 3 asked and played with type 3, none during a game event, nothing without the key; the
mutant build `fake-gestures-event.so` (asks during a game event) fails it.

Not run in a game. A live run must check: that each key starts the gesture action (the watch's line with its type), what
each one looks like and that it ends (by itself, or when the player moves), that nothing else changes (no camera left
moved, no game state), and that the other game's body plays it (its `Is_InGameGesture` and `InGameGesture_Type` read
back). Not in the launcher's group config until a live run has named them.

For the live check, deploy the same rebuilt mod and proxy to both copies; enable `gestures`, `game_thread`,
`puppet_probe` and `partner_animation` in both, with `relay_mode` `broadcast` and `others` on. Stand outdoors within
10 m of each other, with no vehicle, weapon or other action active. Drive the sender through its stamped `pad.script`:
`key x61 250` (NumPad 1); repeat separately for `x62` through `x65` after the porter has finished the previous gesture
and at least 2 s have passed. Read the sender's `GESTURE N asked` and watch result, and the receiver's `GESTURE seen
from NAME` line for the body's address. Read back that body's animation records: `Is_InGameGesture`,
`InGameGesture_Type` and `Temporary_Float0` should match the sender at the receiver's presence delay, and the flag must
clear on both after cancellation or completion. Record each pose's appearance and any camera change. Repeat a key
while gesturing (refused), during a cutscene (refused), and with the option off (no requests). Walk the receiver beyond
the server's animation distance (50 m by default): no new gesture animation should arrive there. A received log line
alone does not establish that the body's network played it.
