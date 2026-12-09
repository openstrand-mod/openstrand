# Voidout craters in group play

Voidout craters shared through the server. Engineering reference. Paths are relative to the repository root; a file
name without a folder is in `mod/`. The server side: [Voidout crater
events](../server-api.md#world-events). Configuration keys:
[configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

Configuration: `group_voidouts`.

Built and tested without a game; not run live. `"group_voidouts": true` opts into sharing new voidout craters
through the strand server's world events, independently of `group_enemies`. It requires group play,
`online_server`, `strand_token`, `game_thread` and `puppet_probe`; the server's `enemies` rule must be on. The
token must be the server's alphanumeric notice token; other notice options may stay off. The launcher writes
it when it is chosen on Group settings (with the notice token).

Every second the mod reads the game's crater table. The first read learns its history; subsequent new craters go
to `…/coop/events` as kind `voidout`. The server keeps their position, radius, yaw, area and disabled bit in its
world file across restarts. A receiving game waits until gameplay and the matching area are loaded, then uses the
same checked crater queue writer (`voidout.h`): the game materializes the crater and
rebakes the terrain, without applying the voidout blast to nearby things. A refused add is tried again. Craters
within 5 m in the same area, including local pending craters and this tick's additions, are not placed twice; received crater ids
are excluded from outgoing news. Loading another world discards those local ids and rechecks retained geometry.

For a received crater queued within 1 km and within two minutes of the event, the game's info log says
“Ann voided out nearby.” using the server's player name. Old terrain history and distant craters are silent.
Healing as the story advances is still each game's own: there is no shared healing event or verified wall-clock
lifetime, so server history has no time expiry and may place a healed crater again after reloading a save.

Game-free checks: `groupvoidouts_test.cpp`, eleven `GROUPVOIDOUTS_*` mutants, config mutant
`CONFIG_GROUP_VOIDOUTS`; `world/voidouts_test.cpp` drives three fake games through the real server's HTTP
handler (no sockets) and checks persistence, geometry, no echoes and the enemies rule. The native writer's memory,
identity and writable-region guards remain covered by `voidout_test.cpp` and its existing mutants.
For a Linux-only test run, `MUTANT_JOBS=2 make -j2 test SKIP_WINDOWS_TESTS=1` skips the optional Windows gear
fixture; all Linux tests and mutants still run.

Live checklist for the supported build, all games on the same server and mod build:

1. Enable `group_voidouts` on three group configs with `enemies=on`; wait for the world to load. Issue `voidout 0`
   through each game's stamped `puppet.cargo` command file and record the crater records and counters.
2. In one game issue `voidout 1030` (a 30 m crater 70 m ahead, treated as locally created). Read `VOIDOUTSRV` in its
   mod log and `voidout 0` in all games. Each receiver must acquire exactly one active crater at the sender's
   coordinates, radius, yaw and area; the sender's count must not grow. Read the game processes' crater records
   as well as the logs; inspect terrain and collision at the location. Nearby receivers should show the named line.
3. Watch the strand server for `setMissionProgress` from each receiving game in the ten seconds after a received crater
   (its Failed or Missing states would be lost cargo in the crater; the request never reaches a story order). The static
   reading found no path from the crater code to that request: [game_offsets.md](../../../mod/game_offsets.md#the-catcher-notify-feed-and-the-craters-server-write-stranded-together-static).
4. Repeat reads for ten seconds and reload a receiving save: no duplicate records or return POSTs. Restart the
   server with its world file, join a fresh receiving game, and verify it gets the same crater once. A receiver in
   another area must wait until that area is loaded. Repeat with the option off, then with `enemies=off`: no writes.
5. Cause a real BT voidout through `pad.script`; repeat the record comparisons after respawn. Confirm ordinary
   play continues and no fault or stalled game-thread record appears. Real-voidout detection, terrain/collision,
   save/reload behavior and the named HUD line remain unverified live for this group path.
