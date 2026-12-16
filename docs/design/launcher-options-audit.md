# Launcher options audit (v0.4.2)

An audit of every player-facing setting of the launcher for v0.4.2: what it does in the mod today, its default, and whether
it stays. For contributors and maintainers. Rule (owner, 2026-12-16): an option that a newer feature does better, or that has
no effect, is taken out; a real player choice stays. The per-option text is in `launcher/options_text.cpp`, the full key
audit in [launcher options](../reference/launcher-options.md).

Verdicts: **KEEP** (a real player choice), **REMOVE-SUPERSEDED** (a newer feature does the job), **REMOVE-USELESS** (no
effect, a lab knob or a duplicate), **MERGE** (two options that are one), **OWNER DECISION** (removing it changes what
players can do; not done).

## Removed and merged

| Option (`launcher.ini` key) | Default before | What it did in the mod | Verdict |
|---|---|---|---|
| Fights carry on when a player leaves (`fight_handoff`) | off | Hands a catcher fight to another player in it when its owner leaves. The mod turns hand-off on whenever `group_boss_mirror` is on (`mod_runtime_events.cpp`: `handoff=fight_handoff\|\|group_boss_mirror`), and the mirror is on by default: the box changed nothing. | REMOVE-SUPERSEDED by the one-catcher fights of the shared story bosses (`group_boss_mirror`, on). Launcher row, field and text removed; the mod key stays for the lab (it matters only with `group_boss_mirror` off; `fights2` smoke). |
| Boss Battle replays together (`group_replays`) + Story boss on demand (`group_boss_replays`) | both off | `group_replays` starts a private-room Boss Battle replay in the others' rooms and shares one boss life; `group_boss_replays` (needs story bosses) makes that replay one shared story boss (`storyboss.h`), which then owns the life (`groupreplay` stops sharing it). | MERGE into **Boss Battle replays together**: one box writes `group_replays`, and `group_boss_replays` with it while story bosses together are on. Both mod keys stay (the replay start and the boss are separate modules; the old life share is the fallback with story bosses off). |
| Show advanced settings (`show_advanced`) + Show every setting (`show_all_settings`) | both off | Launcher only: one hid four Settings rows (port, publishing jobs, rules of a new world, invite links), the other the group settings under the play style. | MERGE into **Show every setting** (`show_all_settings`): one switch, a box on both pages. `show_advanced` is no longer read or written (an old file's line is ignored). |

Also fixed: the key pickers called F9 "the story catch-up of a two-player lobby" (retired after 0.3.7); F9 now gives back
put-aside cargo (`joiner_restore_key`), and the warning says so.

## Owner decisions

| Option | Why it is not removed here |
|---|---|
| Offer my fights (`host_fights`) + Join offered fights (`join_fights`) | One catcher entity makes them one feature, like Story bosses together; merging takes away the one-sided choice (let friends into my fights without joining theirs). |
| Waiting for votes (`cutscene_vote_seconds`), Players in a cutscene together (`cutscene_window_seconds`) | Timing knobs with tested defaults; their siblings (`cutscene_watch_metres`, `cutscene_short_seconds`) are file only already. Moving them to file only hides a group choice. |
| Finish story orders: "the host hands in" (`story_finish=host`) | Not ready (the text says so) and close to the Shared story start from the host's save; removing the value drops a planned way to play. |
| Shouts (`group_shout`) into Signals of players near (`group_signals`) | Shouts are the voiced half of a call that signals already report; a player may want silent signals. |

## Kept

| Option (key) | Default | What it does | Verdict |
|---|---|---|---|
| Your name (`name`), Game folder (`game`), Game port (`port`) | Porter / found / 49000 | Name tag, the game the launcher starts, the hosted ports | KEEP |
| Last mode (`choice`), Shared story / Each our own story (`host_story`), List address (`directory`) | host / shared / none | Play page choices | KEEP |
| Other players shown (`others_drawn`) | 15 | The mod's `others`: how many nearest players are full bodies; 0 turns every body feature off | KEEP: a count, not a distance; the body distances and Show other players as their characters do other jobs |
| Simple characters beyond (`body_detail_metres`), Hidden characters beyond (`body_hide_metres`) | 30 m / never | Shadows and cloth off, or the body hidden, past a distance | KEEP (frame rate on a weak PC) |
| Build other players' structures (`build_received`) | on | Builds received structures past the game's spacing checks; ziplines need it | KEEP |
| Open my router's port (`port_mapping`), Publish jobs from Strandbox (`publish_jobs`), Rules of a new group world (`group_policy`), Open invite links here | off / off / friends | Hosting and the modes in development | KEEP |
| Proximity voice and its four settings (`voice_*`) | off | Voice chat | KEEP |
| Play styles: Story with friends, Stay together, Own pace; Use the recommended settings | Story | Set every group choice at once | KEEP: three different ways to play |
| Everyone uses my choices (`style_for_all`) | on | The host's style for everyone who joins | KEEP |
| Finish story orders (`story_finish`), Leading story orders (`story_lead`), Finishing early (`story_early_finish`) | each / each / ask | The shared story's order rules | KEEP |
| Questions as dialogs (`story_dialogs`, file only) | on | Early-finish questions as the game's own dialogs | KEEP: the off switch of an Experimental feature, already out of sight |
| Skipping cutscenes (`cutscene_skip`), Watching a friend's cutscene (`cutscene_watch`) and its two file-only numbers | majority / auto | Skip votes; following a friend's cutscene | KEEP: different jobs (skip vs watch) |
| Quick chat wheel (`quick_chat`), Gestures (`gestures`), Shouts (`group_shout`) | on | Eight fixed lines (X); number-pad gestures; a call voiced on the caller's body | KEEP: text, animation and voice, no overlap |
| Player list (`group_roster`), Watch other players' deliveries (`spectate`) | on | O list; watching a friend's view | KEEP |
| Help struggle free, Carry, Blood, Load onto a vehicle (`group_pull_free`, `group_carry`, `group_rescue`, `group_load`) | on | Four helping actions | KEEP |
| Map pins, delivery board, Odradek scans, seated riders (`group_markers`, `group_board`, `group_scan`, `rider_pose`) | on / on / off (Unfinished) / on | Seeing each other | KEEP |
| Vehicles left, solid vehicles, ziplines, footpaths, wear, voidouts (`parked_vehicles`, `vehicle_push`, `group_ziplines`, `group_footpaths`, `group_wear`, `group_voidouts`) | on | The shared world | KEEP |
| MULEs react to every Sam (`group_enemy_authority`), Story bosses together (`group_bosses`), Offer my fights, Join offered fights | on | Enemies and fights together | KEEP (fights: see owner decisions) |
| Signals (`group_signals`), Lost cargo notices (`lost_cargo_notices`) | on | Down/caught/calling players named; a notice when someone delivers cargo you lost | KEEP: lost cargo notices read the game's own lost-cargo missions, which the world cargo ledger leaves to the game ([world cargo](world-cargo.md)) |
| Materials and repairs, Signs at once (`group_materials`, `group_signs`) | on | Shared structures | KEEP |
| Story orders on screen (`story_panel`), Story cases on the map (`case_markers`), Mod status screen (`status_screen`) | on | Story strip and F4 panel; case markers; F5 screen | KEEP |
| Keep my own look in the host's save (`keep_own_look`) | on | Puts the player's own glasses, cap, suit colour and hats back into their Sam after the host's save loads | KEEP: character choice draws a chosen body; this keeps the inventory look, which Sam players and the others' view of them use |
| My character (`my_character`), Show other players as their characters (`show_characters`), See myself as my character (`self_character`), Host's cargo in my game (`joiner_cargo`) | Sam / on / on / ask | Character choice and joiner cargo | KEEP |
| Keys: route (`route_record_key`), hand-over (`handover_key`), Strandbox (`strandbox_key`), job board (`job_board_key`), shove (`hostile_key`) | K / H / F6 / off / off | Keys of features that exist | KEEP: no key belongs to a removed feature |
| Updates (`update_check`, `update_prereleases`, `update_skipped`) | on / off | The About page | KEEP |
| Bookkeeping keys (`group_secret`, `player_id`, `defaults_version`, `crash_seen_ms`, `style_was_set`, `update_last`, `max_log_mb`, `challenge`, `queued_job*`) | | No control; the launcher's memory | KEEP |

## Where this work stopped (2026-12-16, paused by the owner)

Done: the audit above; the three removals and merges and the F9 text, each with its tests; the launcher's core, option-text,
advice, settings and ids checks, the core launcher mutants up to the known failure below, the mod's unit and status-screen
tests, `make status-check`, the mod's mutant and layout audits, the Windows mod and launcher builds; the Settings and Group
settings pages photographed (no game) with the shared Show every setting box; `launchergroup` passed live on this build.

Left: the launcher's group-stage mutants and `launcher-group-test` (not run after the core stage stopped). The core stage
stops at `CHOICES_HUMAN_BOSSES`, which survives on the base commit too (the mod now turns the human bosses on with
`group_bosses`, so dropping the launcher's explicit `group_boss_higgs`/`group_boss_cliff` changes nothing it can see): not
caused by this branch; it needs its own fix (drop the redundant writes and the mutant, or test the written text). The owner
decisions above are open.
