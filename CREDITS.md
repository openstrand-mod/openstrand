# Credits

Acknowledgements for work that OpenStrand reuses. For players, contributors and anyone who wants to know where a part
comes from. OpenStrand's own code is under the [MIT licence](LICENSE).

## Stranded Together

[Stranded Together](https://github.com/TrollTaylor/stranded-together) is a DEATH STRANDING co-op mod by TrollTaylor. Its
author gave permission to reuse their work in OpenStrand. Thank you. Their repository is under
the GNU GPLv3 since 2026-12-14; the author's permission covers all of their code, so what is used here is under OpenStrand's MIT licence. This page is
the record of what OpenStrand took. Each item names the commit it was taken from (`937adbe`, release v1.0.5, `781ee2a`, release v1.0.9, `89858fc`, a later commit, `05c5d18`, v1.0.15, or `316aa91`, v1.0.18). Their
launcher says it builds on [Diamond Dogs Together](https://github.com/TrollTaylor/diamond-dogs-together), a co-op mod for
another game by the same author; the launcher items marked "launcher core" below come from those parts.

Kinds: code (ported or adapted source), design (a mechanism or rule set rebuilt for many players), research (game
addresses, layouts and call sequences, checked against this build), data (tables), test (a test idea). Rewritten for
server authority and any number of players unless the row says otherwise.

### Steam connection

| What | Their source (path@commit) | In OpenStrand |
|---|---|---|
| research: how the newer Steam networking interfaces are reached through the game's own `steam_api64.dll`, their function places and the layouts of the identity and message | `native/include/stcoop/steam_net_abi.hpp@f3d3242` | [`launcher/steamlink_win.h`](launcher/steamlink_win.h) |

### Story bosses

| What | Their source (path@commit) | In OpenStrand |
|---|---|---|
| code, design: the boss copy rules (profile, guest step, refreeze gate, defeat hold, gauge, hidden follow, placing band) | `native/mod/boss_share_rules.hpp`, `enemy_rules.hpp@937adbe` | [`mod/bossmirror_rules.h`](mod/bossmirror_rules.h), [`mod/bossmirror.cpp`](mod/bossmirror.cpp), [The shared boss copy](docs/reference/features/story-bosses.md) |
| research: freeze, place, hide, life and gauge addresses and fields of the boss copy; the Cliff and Higgs applier entries | `native/mod/boss_share.cpp`, `enemy_sync.cpp`, `enemy_combat.cpp`, `boss_buff.cpp@937adbe` | [`mod/boss_layout.h`](mod/boss_layout.h), [`mod/bossmirror_hook.cpp`](mod/bossmirror_hook.cpp), [`mod/game_offsets.md`](mod/game_offsets.md) |
| design, code: the hit gates for a visitor's hit (rate, range, attack list, phase and immune bits, lethal room) and the game's own damage path (attack context, parameter block, hit receiver) | `native/mod/boss_share_rules.hpp`, `enemy_rules.hpp`, `enemy_combat.cpp@937adbe` | [`mod/damageapply.cpp`](mod/damageapply.cpp), [`mod/storyboss.cpp`](mod/storyboss.cpp) |
| design, code: the catcher finish (a hematic hit through the game's death path, no owner) | `native/mod/bt_catlink.cpp`, `bt_catlink_rules.hpp@937adbe` | [`mod/damageapply.cpp`](mod/damageapply.cpp), [`mod/fights.cpp`](mod/fights.cpp) |
| test: cases for the boss copy rules, informed by their tests (not copied) | `tests/boss_share_rules_tests.cpp@937adbe` | [`mod/bossmirror_rules_test.cpp`](mod/bossmirror_rules_test.cpp), [`mod/damageapply_test.cpp`](mod/damageapply_test.cpp) |
| research, code: the catcher notification hook, record lookup and bounded notification queue | `native/mod/bt_catcher.cpp`, `bt_catcher_rules.hpp`, `bt_probe_r31.cpp@937adbe` | [`mod/catchfeed.h`](mod/catchfeed.h) |
| research, design: gazer update hook and death-edge observation | `native/mod/bt_world.cpp`, `bt_rules.hpp@937adbe` | [`mod/gazerhook.h`](mod/gazerhook.h) |
| research, design: hunter tar and crowd layouts, hunt entry and bounded observation | `native/mod/bt_tar.cpp`, `bt_hunt.cpp@937adbe` | [`mod/huntertar.h`](mod/huntertar.h) |

### Human enemies

| What | Their source (path@commit) | In OpenStrand |
|---|---|---|
| design, code: camp ownership rules (spread-scaled margins, no hand-over in caution or alert, the 15 s hold, flap guard, pause keep, unloaded camps by distance) | `native/mod/enemy_rules.hpp@937adbe` | [`mod/authority_camp.h`](mod/authority_camp.h), [Enemies](docs/reference/features/enemies.md) |
| design, code, research: frozen, placed and released MULE copies; entry, lease and cutscene-hold rules | `native/mod/enemy_rules.hpp`, `enemy_sync.cpp@937adbe` | [`mod/enemypuppet_rules.h`](mod/enemypuppet_rules.h), [`mod/enemypuppet.cpp`](mod/enemypuppet.cpp), [`mod/enemypuppet_layout.h`](mod/enemypuppet_layout.h) |
| research, code, design: the MULE hit handler, serial dedupe, synthetic-serial echo guard, native DamageInfo hit apply (0x5C) and restrain tie-gauge fill/hold | `native/mod/enemy_combat.cpp`, `enemy_rules.hpp@937adbe` | [`mod/enemyrelay_rules.h`](mod/enemyrelay_rules.h), [`mod/enemyhit_apply.h`](mod/enemyhit_apply.h), [`mod/enemyhit_apply.cpp`](mod/enemyhit_apply.cpp), [`mod/enemyhit_apply_test.cpp`](mod/enemyhit_apply_test.cpp), [`mod/damageapply.cpp`](mod/damageapply.cpp), [`mod/mulehit.cpp`](mod/mulehit.cpp) |
| research, code, design: creating player perception stimuli, guarding their removal, and reading sensor results | `native/mod/enemy_stim_core.hpp`, `entity_remove_hook.cpp`, `enemy_sense_hooks.cpp`, `enemy_target.cpp`, `enemy_target_rules.hpp`, `docs/enemy-sync.md@937adbe` | [`mod/mod_runtime_perceive.cpp`](mod/mod_runtime_perceive.cpp), [`mod/game_offsets.md`](mod/game_offsets.md) |
| design, code: the MULE vitals (send on a step of 5 or more at most every 200 ms, the copy's write clamped to [1, max] within 0.5, never on a down or sleeping copy or a warrior component) | `native/mod/enemy_combat.cpp`, `enemy_rules.hpp@781ee2a` | [`mod/enemyhit.h`](mod/enemyhit.h), [Enemies](docs/reference/features/enemies.md#the-same-mule-health-on-every-screen-group_enemy_vitals) |
| design, code: a gazer's lowered health shared (a drop of 2 % at most every 200 ms, applied only lower and never to 0, the writer's own write not echoed) | `native/mod/bt_sync.cpp`, `bt_rules.hpp@781ee2a` | [`mod/bts.h`](mod/bts.h), [Enemies](docs/reference/features/enemies.md#a-gazer-another-player-hurt-group_gazer_health) |
| research, design: corpse state and leases, MULE corpse cleanup and the baggage move gate | `native/mod/enemy_rules.hpp`, `enemy_sync.cpp`, `mule_theft.cpp`, `mule_theft_rules.hpp@937adbe` | [`mod/corpse.h`](mod/corpse.h), [`mod/baggagegate.h`](mod/baggagegate.h) |
| research, design: what the mod refuses while a cargo menu puts pieces back (the force flag, the crash at a row with no slot), and a lost package's own order that is no order's cargo | `native/mod/cargo_rules.hpp` (`MayRefuse`), `lost_take_rules.hpp` (`OrderBlocksHold`)`@316aa91` | [`mod/baggagegate.h`](mod/baggagegate.h), [`mod/cargo.cpp`](mod/cargo.cpp) |
| design, code: a followed MULE copy kept 0.6 m off the local Sam's body (issue #30: standing, conscious copies, same level, ahead of the Sam's facing when they coincide) | `native/mod/enemy_rules.hpp@781ee2a` (`Separate`, `SeparateApplies`), `tests/enemy_rules_tests.cpp` (`TestSeparate`, informed, not copied) | [`mod/enemysep.h`](mod/enemysep.h), [`mod/enemysep_test.cpp`](mod/enemysep_test.cpp) |

### Story: cutscenes, orders and facts

| What | Their source (path@commit) | In OpenStrand |
|---|---|---|
| data: cutscene, demo scene, cut root, movie and mirror fact tables (names and GUIDs), the hand review of the demo rows, named places and the map from changed files to test areas | `tools/testenv/{cutscenes,demo-scenes,cut-roots,movies,mirror-facts,demo-review,places,test-areas}.txt@937adbe` | [`data/story/`](data/story/README.md) |
| code: the story catalogue as C++ rows and its header | `native/mod/story_catalogue.{inc,hpp}@937adbe` | [`data/story/native/`](data/story/native) |
| research, design: the cutscene state reader (game-state kind, sequence root, frame, stop frame) and the "same cut within 5 s" rule | `native/mod/scene_sync.cpp`, `scene_rules.hpp@937adbe` | [`mod/cutstate.h`](mod/cutstate.h), [`mod/cutnames.h`](mod/cutnames.h), [Cutscene state](docs/reference/features/cutscene-state.md) |
| research, design: mission event timers (layout, addresses, the idea of holding a follower's count end) | `native/mod/order_timers.cpp`, `order_rules.hpp@937adbe` | [`mod/ordertimers.h`](mod/ordertimers.h), [Order timers](docs/reference/features/order-timers.md) |
| research, design: the cutscene follow (play-fact polling, the plan and its binding to the cutscene that begins, the follow gate and the pull) | `native/mod/cut_follow.cpp`, `story_jump.cpp`, `scene_rules.hpp@937adbe` | [`mod/cutfollow.h`](mod/cutfollow.h), [Cutscene follow](docs/reference/features/cutscene-follow.md) |
| research, design: the mission handler's address, the entry-to-mission walk of the graph service and the (mission, message) step stream | `native/mod/mission_watch.cpp`, `mission_rules.hpp@937adbe` | [`mod/missionsteps.h`](mod/missionsteps.h), [Mission steps](docs/reference/features/story-steps.md) |
| design, research: the story fact mirror rules (refuse, defer, set; success-fact test; 8 sets per tick; falling edges deferred while a scene reads the fact) and the fact get and set addresses | `native/mod/cut_mirror_rules.hpp`, `cut_mirror.cpp`, `cut_diff.cpp`, `story_jump.cpp@937adbe` | [`mod/storyfacts.h`](mod/storyfacts.h), [Story facts](docs/reference/features/story-facts.md) |
| research, design: order start and success interception, the order lock (rebuilt as a server claim) and the lock after a followed cutscene | `native/mod/story_lock.cpp`, `cut_diff.cpp@937adbe` | [`mod/ordergate.h`](mod/ordergate.h), [Order gate](docs/reference/features/order-gate.md) |
| research, design: the order hide getter, setter and refresh | `native/mod/order_relay.cpp@937adbe` | [`mod/orderhide.h`](mod/orderhide.h), [Order hide](docs/reference/features/order-hide.md) |
| research, design: the title load, splash skip, title-wait and synchronized New Game concepts (re-made for N-player server authority) | `native/mod/quickstart.cpp`, `title_wait.cpp`, `newgame_together.cpp@937adbe` | [`mod/titleflow.h`](mod/titleflow.h), [`world/orderflags.h`](world/orderflags.h), [Title flow](docs/reference/features/title-flow.md) |
| research, design: the subtitle request and remove calls, a relayed line taken down after 15 s when its remove never comes, the difficulty match, the private room wake | `native/mod/sub_relay.cpp`, `partner_voice.cpp`, `settings_match.cpp`, `room_together.cpp@937adbe` | [`mod/subrelay.h`](mod/subrelay.h), [`mod/settingsmatch.h`](mod/settingsmatch.h), [Subtitle relay](docs/reference/features/subtitle-relay.md), [Setting match](docs/reference/features/setting-match.md) |
| research, design: area change (RequestAreaChange, the arrival state, the loading-screen Accept and its settle time) | `native/mod/story_jump.cpp`, `scene_sync.cpp@937adbe` | [`mod/areachange.h`](mod/areachange.h), [`mod/game_offsets.md`](mod/game_offsets.md) |
| research, design, code: a broken order route in the save (the cause of the crash at `ds.exe+0x3409feb`, the recorder's lists, the rule that mends them before the game numbers them again) | `native/mod/delivery_route.cpp`, `delivery_route_rules.hpp`, `docs/coop-session.md@361fd9f4` | [`mod/routeguard.h`](mod/routeguard.h) |

### Cargo and deliveries

| What | Their source (path@commit) | In OpenStrand |
|---|---|---|
| research, design: the terminal's delivery chain, the call order, the request, entry and piece layouts, the save-drop lists, the deferred-success and held-delivery rules | `native/mod/delivery.cpp`, `delivery_rules.hpp`, `save_guard.cpp@937adbe` | [`mod/delivery.h`](mod/delivery.h), [Group cargo](docs/reference/features/group-cargo.md) |
| research: the cargo menu's move contract, carrier and slot enums, the MULE post add call | `native/mod/store_guard.cpp`, `store_guard_rules.hpp`, `mule_theft.hpp`, `mule_theft.cpp@937adbe` | [`mod/shelfmove.h`](mod/shelfmove.h) |

### How other players look and move

| What | Their source (path@commit) | In OpenStrand |
|---|---|---|
| research, design, data: the suit colour call, cap and glasses bytes, the exo variation path, the timing and colour rules, the head item resource GUIDs and accessory tags | `native/mod/partner_outfit.cpp`, `partner_outfit.hpp`, `suit_colour*.hpp`, `partner_gear.cpp`, `gear_look.cpp`, `docs/real-partner-body.md@937adbe` | [`mod/looks.h`](mod/looks.h), [`mod/game_offsets.md`](mod/game_offsets.md) |
| research, design: the baby and pod structure, the head item and local matrix layout, the frame lag lesson behind the baby-in-the-pod fix | `native/mod/partner_gear.cpp`, `gear_extrap.hpp`, `docs/real-partner-body.md@937adbe` | [`mod/gear.cpp`](mod/gear.cpp), [`mod/game_offsets.md`](mod/game_offsets.md) |
| design, research: player collision (the capsule on near bodies, its height and gating numbers) | `native/mod/partner_collision.{hpp,cpp}`, `docs/real-partner-body.md@937adbe` | [`mod/collide.h`](mod/collide.h) |
| design, research: the passenger ride camera (camera mode fields and filter detours) | `native/mod/ride_camera.{hpp,cpp}`, `docs/real-partner-body.md@937adbe` | [`mod/ridecam.h`](mod/ridecam.h) |
| design, research: the passenger save guard (save path and kick hold) | `native/mod/save_guard.{hpp,cpp}`, `ride_wire`, `docs/real-partner-body.md@937adbe` | [`mod/saveguard.h`](mod/saveguard.h) |
| research, data, design: sound event and dialogue replay on other players' bodies, emitter ownership and event limits | `native/mod/partner_sound.cpp`, `partner_voice.cpp`, `self_voice.cpp`, `real_body.cpp@937adbe` | [`mod/soundsync.h`](mod/soundsync.h), [`mod/soundrules.h`](mod/soundrules.h) |
| research, code: hand classification, weapon-to-prop mapping and the film-prop spawner and teardown sequence | `native/mod/partner_gear.cpp`, `held_rules.hpp`, `held_items.cpp`, `partner_holo.cpp`, `real_body.cpp`, `docs/real-partner-body.md@937adbe` | [`mod/held.h`](mod/held.h) |
| research, code, design, test: gear variations and shader variables, BB stress tiers and pod lights, and gear wire test cases | `native/mod/gear_look.cpp`, `gear_look.hpp`, `bb_state.cpp`, `bb_rules.hpp`, `docs/real-partner-body.md@937adbe` | [`mod/gearlook.h`](mod/gearlook.h), [`mod/gearlook_test.cpp`](mod/gearlook_test.cpp) |
| design and reverse engineering: spawn an entity by virtual path and GUID at streaming priority zero | `native/mod/real_body.cpp@937adbe` (`BeginByPathGuid`) | [Spawn by resource path and GUID](mod/README.md#spawn-by-resource-path-and-guid) |
| data: the character table (86 rows: ids, keys, labels, resource paths, GUIDs, flags) and which characters draw outside their cutscene | `native/mod/body_table.{hpp,cpp}`, `docs/real-partner-body.md`, `docs/game-data-index.md@781ee2a` | [`common/characters.cpp`](common/characters.cpp) |
| research, design, code: the body fitting (the latch of the body's own pose, pelvis and leg ratios, the 8 percent rule, recorded ratios for the first 16 characters) | `native/mod/real_body.cpp`, `body_fit.hpp@781ee2a` | [`mod/charfit.h`](mod/charfit.h) |
| design: gear on a character body follows that body's joints (the idea and which pieces need it; OpenStrand hangs each copy on the joint by its name with Sam's helper offset, where theirs places it every frame) | `native/mod/partner_gear.{hpp,cpp}`, `real_body.cpp` (gear placement), `docs/real-partner-body.md` sections 12, 13, 26, 39 `@89858fc` | [`mod/chargear.h`](mod/chargear.h) |
| research, code, design: the animate hook (a hook on the game's model animation that runs the original, then writes the pose; its byte checks, pose layout and forced update) | `native/mod/real_body.cpp@781ee2a` | [`mod/charpose.cpp`](mod/charpose.cpp), [`mod/skeleton.h`](mod/skeleton.h) |
| research, design: looks on a character body: the exo carrier (a hidden `demo_sam_clean` body that shows only the skeleton pieces and the raised hood, posed as the body, shown after its tint or 2 s and three pose writes, gone 10 s after it is not wanted), the skeleton types' mesh keys and the porter suit's part indices and parents, the hood state values, types and parts, the hood only on porter suits, the head cover rows (OpenStrand reads the skeleton type from the inventory update's reason-5 bits, sends it in the looks event, poses the carrier through the body's own animate-hook registration and draws the hood without the unfold) | `native/mod/exo_parts.hpp`, `body_fit.hpp`, `partner_gear.cpp` (`ExoTree`), `docs/real-partner-body.md` sections 32, 37, 48, 50 `@89858fc` | [`mod/charlooks.h`](mod/charlooks.h) |
| research, design, test: the self view (the local Sam hidden through reason 63 of the mesh controller's global part mask, shown again only once the body is posed and repaired when a clear was lost; Sam in a load, the private room, the clothes change (the streaming component's state and variants) and a cutscene with a hold after it; the throw guard's motion windows and thresholds; test ideas, not copied) | `native/mod/real_body.cpp`, `room_outfit_rules.hpp`, `self_throw_rules.hpp`, `tests/self_throw_rules_tests.cpp`, `docs/real-partner-body.md` sections 8, 33, 34, 43, 54`@781ee2a` | [`mod/selfview.h`](mod/selfview.h), [`mod/mod_runtime_selfview.cpp`](mod/mod_runtime_selfview.cpp), [`mod/game_offsets.md`](mod/game_offsets.md) section "Self view" |
| research, design: the cargo menu's figure (the work object, its states and kinds, which top parts to hide) and the backpack under its load (parts, joints, cover and pouches) | `docs/real-partner-body.md` sections 13 and 15, `native/mod/menu_figure.cpp@f3d3242` | [`mod/menufigure.h`](mod/menufigure.h), [`mod/packlook.h`](mod/packlook.h) |
| design, code, research: a player's own look kept across a start from another player's save (the accessory list and outfit bytes of the inventory, the remembered look per player, the restore once the world has settled with rounds and held fields, accessories the save does not list never forced) | `native/mod/guest_cosmetics.cpp`, `guest_cosmetics.hpp`, `cosmetics_rules.hpp@781ee2a` | [`mod/ownlook.h`](mod/ownlook.h), [`mod/ownlook.cpp`](mod/ownlook.cpp), [`mod/ownlook_test.cpp`](mod/ownlook_test.cpp) |

### Gunfire and damage between players

| What | Their source (path@commit) | In OpenStrand |
|---|---|---|
| research, design, code: other players' shots replayed on every screen (the wire payload, the allowed attacks and categories, the bounded replay set and identity checks, capture and replay through the game's bullet creation, the hit drops) | `native/mod/shot_sync.cpp`, `shot_wire.*`, `docs/enemy-sync.md@937adbe` | [`mod/shotrules.h`](mod/shotrules.h), [`mod/shotsync.h`](mod/shotsync.h), [Shot sync](docs/reference/features/shot-sync.md) |
| design, code: re-aiming our own round at a body the camera ray passes when the game's round went past it (the aim rule and its bounds), for any number of bodies and only in a hostile run with full damage | `native/mod/shot_wire.hpp` (`PartnerAimRule`), `shot_sync.cpp` (`PartnerAimRecord`, `PartnerAimTick`), `docs/coop-session.md` "The partner aim"@781ee2a | [`mod/shotaim.h`](mod/shotaim.h), [`mod/shotsync.cpp`](mod/shotsync.cpp), [Shot sync](docs/reference/features/shot-sync.md#shots-at-other-players) |
| research, design: victim-decides damage on the local Sam for hostile mode (the damage message filter, the damage rules, tackle slots) | `native/mod/sam_damage.*`, `partner_tackle.cpp`, `tackle_rules.*@937adbe` | [`mod/samdamage.h`](mod/samdamage.h), [`mod/hostiledmg.h`](mod/hostiledmg.h), [`mod/detour.h`](mod/detour.h) |
| research, design: throwable and war shell hooks, weapon kinds, replay payload and launcher authority rules; the idea of drawing a received war shell with the grenade prop as a stand-in (our receiver puts the shell's own effects on it) | `native/mod/throw_sync.cpp`, `throw_rules.hpp`, `war_gimmicks.cpp`, `war_rules.hpp`, `docs/enemy-sync.md@937adbe` | [`mod/throwrules.h`](mod/throwrules.h), [`mod/throwsend.h`](mod/throwsend.h), [`mod/throwprops.h`](mod/throwprops.h), [`mod/game_offsets.md`](mod/game_offsets.md) |

### Vehicles

| What | Their source (path@commit) | In OpenStrand |
|---|---|---|
| research, code, design, test: the remote drive controller, input and chassis velocity, interpolation and handover rules, and simulated-path checks | `native/mod/vehicle_wire.*`, `vehicle_drive.cpp`, `vehicle_share.cpp`, `docs/real-partner-body.md@937adbe` | [`mod/drivefollow.h`](mod/drivefollow.h), [`mod/drivenative.h`](mod/drivenative.h), [`mod/drivewire.h`](mod/drivewire.h) |
| research, design: vehicle action prompt, seated carry and capsule release | `native/mod/ride_together.cpp@937adbe` | [`mod/rideprompt.h`](mod/rideprompt.h), [`mod/passenger.h`](mod/passenger.h) |
| research, design: vehicle tackle pins, damage limits and reverse tackling geometry | `native/mod/tackle_rules.hpp`, `partner_tackle.cpp@937adbe` | [`mod/vehicletackle.h`](mod/vehicletackle.h) |
| research, design: vehicle battery, carrier chain, persistence radius, garage and MULE truck layouts | `native/mod/carrier_rules.hpp`, `carrier_share.cpp`, `truck_v3.cpp`, `vehicle_drive.cpp@937adbe` | [`mod/vehicleextra.h`](mod/vehicleextra.h), [`mod/game_offsets.md`](mod/game_offsets.md#smaller-vehicle-items-and-mule-trucks-f5-static) |

### Launcher, network and installation

| What | Their source (path@commit) | In OpenStrand |
|---|---|---|
| code, design (launcher core): the crash evidence rule, the once-per-crash card with Collect logs and Dismiss, and the game's `error.txt` in the log collector | `native/launcher/core/core_install.cpp`, `core_model.cpp`, `tools/launcher/Collect-Logs.ps1@937adbe` | [`launcher/crashcard.h`](launcher/crashcard.h), [`dist/diag.ps1`](dist/diag.ps1) |
| design: per-channel link rates, a 10 s stats line, plain-word refusals and the "connecting too long" checklist | `native/mod/net_stats_rules.hpp@937adbe` | [`core/netstats.h`](core/netstats.h), [Link statistics](docs/reference/features/link-stats.md) |
| design (idea only, launcher core): save backups kept by sequence, only our own marked folders removed | `native/launcher/core/core_sandbox.cpp@937adbe` (BackupHostSaves) | [`launcher/backups.h`](launcher/backups.h) |
| design (studied, no code taken): crash dumps written as `.partial` then renamed, no dump for faults while the process exits | `native/mod/seh_guard.cpp`, `crash_dump.cpp@937adbe` | [`common/crash_rules.h`](common/crash_rules.h), [`docs/reference/proxy.md`](docs/reference/proxy.md) |
| code, design: Steam achievements and stats through the Steam user stats vtable hook (SetAchievement, SetStat, StoreStats) | `native/mod/steam_stats.cpp`, `steam_stats_rules.hpp@937adbe` | [`mod/achievements.h`](mod/achievements.h), [Achievements](docs/reference/features/achievements.md) |
| test idea: upgrade a previous installation with the candidate package and verify its installed files | `tools/Test-Package.ps1@937adbe` | [Windows update-chain test](docs/reference/release.md#windows-update-chain-test) |

### Test copies and live tests

| What | Their source (path@commit) | In OpenStrand |
|---|---|---|
| code, research: the audio mute for test copies, the process exit tracer and the early `_exit(0)` landmine | `native/mod/automation.cpp@937adbe` | [`mod/game_offsets.md`](mod/game_offsets.md), [`docs/reference/proxy.md`](docs/reference/proxy.md) |
| design: the smoke test selector (a diff mapped to areas, a greedy cover by cost, the run stamp, the meta-check) | `tools/testenv/Select-Scenarios.ps1`, `Test-SelectScenarios.ps1`, `test-areas.txt@937adbe` | [`tools/dskit/kit/smokeselect.py`](tools/dskit/kit/smokeselect.py) |
| code: actor census, comparison across game copies and debug actions for damage, boots and placement | `native/mod/actor_census.cpp`, `actor_census.hpp`, `actor_census_rules.hpp`, `dev_tools.cpp`, `dev_rules.hpp`, `rescue_rules.hpp`, `tools/testenv/actor-census-compare.py@937adbe` | [`mod/actorcensus.h`](mod/actorcensus.h), [`mod/devact.h`](mod/devact.h), [`tools/dskit/kit/actorcompare.py`](tools/dskit/kit/actorcompare.py) |
| research, data: the Port Knot City arrival point and cutscene scene tables used to identify the Order 16 trigger | `tools/testenv/{demo-scenes,demo-review,mirror-facts}.txt`, `docs/coop-session.md`, `native/mod/story_rules.hpp@937adbe` | [`tools/dskit/kit/story-recipes.json`](tools/dskit/kit/story-recipes.json) |

### Research notes

| What | Their source (path@commit) | In OpenStrand |
|---|---|---|
| research: Wwise exports, Sam's voice path, sentence replay, event mirroring, the Hey call | `docs/audio-research.md`, `native/mod/partner_sound.cpp`, `partner_voice.cpp`, `docs/coop-session.md@937adbe` | [`research/audio.md`](research/audio.md) |
| research, data: the shared 77-joint skeleton, the MULE networks, Sam's resource split, the cloned-player fault extras, the sleep gate | `docs/game-data-index.md`, `character-catalog.md`, `reverse-engineering.md@937adbe` | [`research/human-bodies.md`](research/human-bodies.md) |
| research: the Stranded Together addresses of batch 1 (shared boss, story state, area change, timers, delivery), checked statically against this build | `native/mod/*.cpp@937adbe` | [`mod/game_offsets.md`](mod/game_offsets.md), section "Stranded Together addresses (batch 1, static)" |
| research and design: Higgs's phase byte (`+0x154`: 3 is a one-update reset to the script's initial phase, not a fight phase; the tar phase is phase 2; his applier's kind-6 entry kills only in phase 2), and their shared Higgs's rule of reading the host's phase for the copy's max life while never calling SetPhase or ending the visitor's fight; checked in our atlas, no code taken | `docs/enemy-sync.md`, `native/mod/boss_share.cpp` (`GuestLife`), `native/mod/boss_buff.cpp@05c5d18` | [`mod/game_offsets.md`](mod/game_offsets.md), "How Higgs's phases work" |
| research and idea: the inventory byte that hides the pack (`+0x4c7c`), used for a passenger in a truck's cab; checked against this build, no code taken | `docs/real-partner-body.md@97fc514` | [`mod/passenger.h`](mod/passenger.h) `PackFlags` |
| idea: cargo set down in the cargo menu is shown to the others before the menu closes; no code taken | `native/mod/*.cpp@97fc514` | [`mod/caseledger.cpp`](mod/caseledger.cpp) `menuDown` |
| research: the numbering of Sam's eight body variants (suit, private room clothes, MULE, CDT, naked, casual, beach, skeleton only) and the streaming control's state, worn and wanted bytes, checked against the control's update in this build | `native/mod/room_outfit_rules.hpp@89858fc` | [`mod/double.h`](mod/double.h) (`BodyVariant`, the BODY variant rows) |
| design: a body that failed to load or to pass its checks is given up only until a new area loads, not for the whole session | release notes v1.0.9 (`781ee2a`), `native/mod/body_chain_rules.hpp@89858fc` | [`mod/charbody.cpp`](mod/charbody.cpp) (a refusal ends with its world) |
| design, code, addresses: the shortest cutscene that moves a player and the private-room move guard (`CutShort`, `MoveGuardWhy`), the cutscene lengths and room passages (`story_catalogue.hpp`), the game's own screen fade over a move (`move_fade.cpp`: FadeOutScreen, FadeInScreen, the fade state and its pins) | `native/mod/scene_rules.hpp`, `story_catalogue.hpp`, `move_fade.cpp@781ee2a` | [`mod/cutwatch.h`](mod/cutwatch.h), [`mod/movefade.h`](mod/movefade.h), [Cutscene follow](docs/reference/features/cutscene-follow.md#watching-together) |
| design: how far a followed cutscene reaches (a pull from a limited distance, 120 m by default), the player left behind told in one line that a friend is in a cutscene and that play goes on, and the move taken back when the cutscene never begins here, with a check that Sam landed at the height asked for (the choice off, near or anywhere, the compass wording of the line, the fall check and the retry at the friend's exact point are ours) | `native/mod/config.hpp` (`cut_pull_max_m`), `native/mod/scene_rules.hpp` (`CutPullStep`, `CutPullWatch`, `LandedOk`), `native/mod/scene_sync.hpp`, `loc_rules.hpp@781ee2a` | [`mod/cutwatch.h`](mod/cutwatch.h), [`mod/cutwatch.cpp`](mod/cutwatch.cpp), [`mod/cutmove.h`](mod/cutmove.h), [Cutscene follow](docs/reference/features/cutscene-follow.md#watching-together) |
| design: another player's body that failed to load or be placed is tried again later instead of never, with growing waits and a fresh start in a new world (the idea of their `body_recover` climb back, 60 s, 120 s, then 300 s; the waits here of 5, 30, 60, 120 and 300 s of played time, the early try after a reload and the use for both the body's creation and its placement are ours) | `native/mod/body_chain_rules.hpp`, `real_body.hpp`, `partner_holo.cpp`, `docs/real-partner-body.md` section 53@781ee2a | [`mod/retry.h`](mod/retry.h), [`mod/double.h`](mod/double.h), [`mod/others.h`](mod/others.h) |
| design: a replayed round that hits another player's Sam is judged by the victim's game, and a hit that carries no amount lands with the game's own amount (their friendly fire rule; the server's `hostile_damage` levels, `hostile_hit_cap`, `hostile_budget`, `hostile_round_blood` with its blood floor, and the wider aim limit of `hostile_aim_degrees`, 45 degrees where theirs is 20, are ours) | `native/mod/friendly_fire.hpp`, `ff_rules.hpp`, `shot_sync.cpp`, `enemy_rules.hpp` (`ReplayPolicy`)`@781ee2a` | [`mod/hostiledmg.h`](mod/hostiledmg.h), [`mod/hostiledmg.cpp`](mod/hostiledmg.cpp), [`mod/samdamage.h`](mod/samdamage.h), [Shot sync](docs/reference/features/shot-sync.md#shots-at-other-players) |
| the check after a delete of an order's cargo: state before, read 3 s later, running to not running with nobody finishing it means the delete broke the order, so that order's copies are left alone for the session (idea and rule; re-made for the case ledger) | `native/mod/cargo_rules.hpp` (`StripBroke`), `native/mod/cargo_strip.cpp@781ee2a` | `mod/orderstrip.*`, [`docs/reference/features/group-cargo.md`](docs/reference/features/group-cargo.md) |
| idea: the player's own gear drawn on the self view's character (their self view keeps Sam's real gear on his hidden skeleton and later fits it to the character; ours puts copies of the gear on the character's joints, hides the porter's own pieces that have a copy, and draws the cases on the backpack copy; the idea only, our own mechanism) | `docs/real-partner-body.md` sections 12 and 16`@89858fc` | [`mod/chargear.h`](mod/chargear.h), [`mod/mod_runtime_chargear.cpp`](mod/mod_runtime_chargear.cpp) |
| the Steam sign-in guard: the handler of the ticket answer runs only in login state 2 with the answer's own handle (their issue 32; rule, addresses and detour re-made) | `native/mod/online_gate.cpp`, `native/mod/world_rules.hpp` (`TicketCheck`)`@781ee2a` | `mod/loginticket.*`, [`docs/reference/features/login-ticket-guard.md`](docs/reference/features/login-ticket-guard.md), [`mod/game_offsets.md`](mod/game_offsets.md) "Steam login ticket guard" |

Items are added here in the commit that adds them.
