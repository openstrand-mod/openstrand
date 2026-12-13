# Death animation for other players

How other players' bodies show a death and respawn. Engineering reference. Paths are relative to the repository root;
a file name without a folder is in `mod/`. Configuration keys: [configuration.md](../configuration.md). Status:
[STATUS.md](../../../STATUS.md); evidence: [docs/verification/mod.md](../../verification/mod.md).

Configuration: `others_death_pose`.

Built and tested without a game; the first live run (2026-11-22) showed no death (below, fixed since; not run live
again). `"others_death_pose": true` opts into a staged death, lying, and
respawn transition for other players' shown bodies in group play (requires `puppet_probe` and `others`;
off by default; the launcher writes it when it is chosen on Group settings). No new wire kinds are used: it reacts to the existing `ds::Down`
presence flag.

Without `others_death_pose`, a downed player's body snaps onto its back in a single frame with `Temporary_Bool0 = 1`
already set (skipping the game's collapse sub-state) and snaps upright as soon as `ds::Down` clears. With
`others_death_pose`, `mod/death_pose.h` (`Tracker`) drives each downed player through:

1. **Collapsing** (`CollapseDelayMs = 300` hold, then `CollapseMs = 1200` ease-in pitch via `laidProgress`): locks the
   collapse anchor at the last upright transform and drives `DeadPoseBit | DeadCollapseBit` (`1u<<28`, internal only)
   so `Double::drive()` sets `Is_Dead = 1, Temporary_Bool0 = 0` with a single `Action_Rewind` pulse.
2. **Lying**: clears `DeadCollapseBit` so `Double::drive()` sets `Temporary_Bool0 = 1` without a second rewind,
   holding the body flat at the locked collapse anchor (ignoring drift while down). A player first seen already dead
   starts directly in `Lying`.
3. **Respawning**: when `ds::Down` clears, hides the body (`goal = nullptr`) for `RespawnHideMs = 500` ms (counting
   any time already hidden in the Seam), then shows the body upright at the player's live position.

A real death is a game event on the dying player's side (their death camera, then the Seam), and every game marks its
presence `ds::PrivateRoom` during an event, which hides them from the others; their `ds::Down` (`vitals.h`, raised after
0.4 s of the dead state) arrives only after that. In a live run with two real copies (2026-11-22) the watcher therefore
never saw them visible and down at once and logged no `DEATH` line. So a player who is hidden here but still connected
and whose presence says `ds::Down` is dying in their own event (`deathpose::privateDown`): if they were seen alive within
`SeenRecentMs = 10000`, the collapse starts where they were last seen, or at their presence's spot when that is within
`NearMetres = 10` horizontally (a fall ends below the last sighting), and the body lies there until `ds::Down` clears,
however far their presence goes in the Seam. When it clears while they are still in their event (the respawn cutscene), the
body goes to Respawning (hidden) and comes back upright when they are seen again. A player whose link is lost while dead
goes to `hidden_dead`. Nothing is shown while the watcher's own game loads or plays a cutscene.

Back alive, the body mirrors the player's own animation controls again, and their own porter keeps the dead state's
`Temporary_Bool0` held after a respawn (live 2026-11-22: the body came back alive with it set). That control is masked
out of their mirrored sample after a death until their sample shows it released; from then on it is mirrored as sent. The
mod's own pose writes (`Is_Dead`, `Temporary_Bool0`) are cleared whenever the body is hidden or released.

The dying player needs no setting beyond group play: `ds::Down` is in every porter's presence (`vitals.h`, read with
`game_thread` and `puppet_probe`); `group_signals` is not involved. Only the watcher needs
`others_death_pose` (and `partner_poses` for the game's dead pose on the body).

Logs `DEATH player <id> collapsing|lying|hidden_dead|respawning|alive`; `mod_status` reports `death_pose`
(`on`, `collapses`, `respawns`, `stages`).

Game-free checks: `death_pose_test.cpp` (13 `DEATHPOSE_*` mutants; `DEATHPOSE_PRIVATE` ignores a death in the player's
own event, `DEATHPOSE_PRIVATE_ANCHOR` lays the body at their Seam position, `DEATHPOSE_RESIDUE` mirrors the left-over
`Temporary_Bool0`), `unit.cpp` (`CONFIG_OTHERS_DEATH_POSE`), and
`test_death_photo_group.py` through the real `openstrand-server` (with mutant `fake-death-pose-off.so`; its `death_in_event`
property starts the dying game's event before its `ds::Down`, as live, and fails on a build without `privateDown`). Unknown until a live
run: how `DSPlayerAKukanEntity` animates `Is_Dead = 1, Temporary_Bool0 = 0` + `Action_Rewind` without a ragdoll
component, and whether `laidProgress`'s pitch/lift aligns cleanly with that clip on sloped ground.
