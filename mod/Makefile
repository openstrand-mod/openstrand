.DEFAULT_GOAL := all
CXX ?= g++
# Debian names the POSIX-thread cross-compiler with a -posix suffix; MSYS2 has the plain name only.
MINGW ?= $(shell command -v x86_64-w64-mingw32-g++-posix >/dev/null 2>&1 && echo x86_64-w64-mingw32-g++-posix || echo x86_64-w64-mingw32-g++)
# Compiler launcher (../tools/objcache.py): each source becomes a cached object, so a rebuild compiles only what changed
# and a mutant build (-DMUTANT_X, -DMOD_MUTANT_X) only the files that mention its macro. OBJCACHE= compiles directly.
OBJCACHE ?= python3 -B $(abspath ../tools/objcache.py)
export OBJCACHE
override CXX := $(strip $(OBJCACHE) $(if $(OBJCACHE),--deps) $(CXX))
override MINGW := $(strip $(OBJCACHE) $(if $(OBJCACHE),--deps) $(MINGW))
# runtime_headers.h (every header runtime.h reads) precompiled once per flag set for the sources that start with it (the
# runtime parts and mod.cpp): the launcher rebuilds it when any header it reads changes. OBJCACHE_PCH= compiles without it.
OBJCACHE_PCH ?= runtime_headers.h
export OBJCACHE_PCH
FLAGS = -std=c++17 -O2 -Wall -Wextra -Wpedantic -pthread
ifeq ($(COOP_RELEASE),1)
FLAGS += -DCOOP_RELEASE
endif
WINFLAGS = $(FLAGS) -DMOD_IMAGE_STRICT -D_WIN32_WINNT=0x0602 -static-libgcc -static-libstdc++ -static -Wl,--no-insert-timestamp
# Windows builds of the tests: the fake images there are raw numbers, which only the mod's own build refuses (image.h)
WINTESTFLAGS = $(filter-out -DMOD_IMAGE_STRICT,$(WINFLAGS))
# spawners.cpp in parts (spawners_internal.h): the player part, and the lab-only verbs (spawners_lab.cpp) only in lab builds.
SPAWNERS_PLAYER = spawners.cpp spawners_mule.cpp spawners_human.cpp spawners_higgs.cpp spawners_native.cpp
SPAWNERS_PARTS = $(SPAWNERS_PLAYER) spawners_lab.cpp
# Headers are named nowhere: build/X.d tells make which ones a binary read (the end of this file), and build_id.py follows the
# includes. Only what has to be generated before the first compile is.
GENERATED = build/identity.h ../common/build/tongue_tables.inc
SRC = jobsaves.cpp acting.cpp walking.cpp strolls.cpp cues.cpp mod_runtime_picks.cpp talkview.cpp film.cpp mod_runtime_film.cpp mod_runtime_returns.cpp mod_runtime_party.cpp mod_runtime_people.cpp raid.cpp picks.cpp mod_runtime_raid.cpp motion.cpp mod_runtime_movers.cpp gamefile.cpp higgsready.cpp setupwatch.cpp mod_runtime_setup.cpp beast.cpp giant.cpp mod_runtime_giant.cpp train.cpp rig.cpp field.cpp leap.cpp machine.cpp truckworks.cpp mod_runtime_wild.cpp mod_runtime_beast.cpp sight.cpp silhouette.cpp mod_runtime_sight.cpp keyplace.cpp overlay_words.cpp ../common/tongue.cpp daylight.cpp worldlight.cpp ambience.cpp lamps.cpp routeguard.cpp strandsay.cpp comfortstep.cpp cargolabels.cpp mod_runtime_labels.cpp scenery.cpp mod_runtime_scenery.cpp tour.cpp rival.cpp areachange.cpp buildalong.cpp flow.cpp music.cpp mod_runtime_sky.cpp arena.cpp cards.cpp mod_runtime_cards.cpp finder.cpp mod_runtime_finder.cpp stageset.cpp overlay.cpp overlay_ui.cpp creator.cpp places.cpp mod_runtime_homes.cpp flycam.cpp flyedit.cpp mod_runtime_flycam.cpp answerguard.cpp achievements.cpp eos_achievements.cpp xbl_achievements.cpp mod_runtime_achievements.cpp catchercopy.cpp enemyattack.cpp bossmirror.cpp bossmirror_hook.cpp bossmirror_glue.cpp damageapply.cpp enemyhit_apply.cpp casemarkers.cpp bodypool.cpp hotload.cpp hotload_host.cpp spawnfront.cpp spawnwire.cpp trapwants.cpp bossfront.cpp bossplace.cpp trapsteer.cpp authority.cpp worldmules.cpp enemyanim.cpp muleengage.cpp enemyhit.cpp posehook.cpp mulehit.cpp enemypose.cpp animmsg.cpp groundz.cpp spotcheck.cpp moverclamp.cpp whaleclamp.cpp mulepool.cpp weaponslots.cpp spawnreg.cpp btareas.cpp muleat.cpp bossapi.cpp unitcensus.cpp godmode.cpp multiboss.cpp bosstrap.cpp humanload.cpp arenakinds.cpp arenaload.cpp arenaplan.cpp bossstate.cpp roomexit.cpp vehiclebody.cpp death_pose.cpp photo_mode.cpp quickchat.cpp colours.cpp carryplayer.cpp board.cpp roster.cpp together.cpp parked.cpp groupscan.cpp zipline_levels.cpp ziplines.cpp groupvoidouts.cpp travel.cpp spectate.cpp structure_social.cpp groupmarkers.cpp groupfootpaths.cpp groupsignals.cpp handover.cpp vehicleload.cpp lostcargo.cpp groupsupply.cpp groupwear.cpp groupsigns.cpp rescue.cpp bodylod.cpp groupreplay.cpp replayhooks.cpp grouporders.cpp storycases.cpp cutscenevote.cpp grouppings.cpp roadshare.cpp groupevents.cpp othervehicles.cpp recprobe.cpp livebuild.cpp serverworld.cpp mapicons.cpp hudmarkers.cpp reptrace.cpp repguard.cpp groupweather.cpp route.cpp jobs.cpp hostile.cpp jobaction.cpp jobrunner.cpp jobclient.cpp passers.cpp favours.cpp jobboard.cpp kits.cpp jobeditor.cpp buildmerge.cpp scenejob.cpp scene.cpp ../vendor/monocypher/monocypher.c ../vendor/monocypher/monocypher-ed25519.c testmode.cpp offer_strand.cpp received.cpp own_strand.cpp strand_notices.cpp others.cpp crowd.cpp fights.cpp storyboss.cpp ../core/broadcast_client.cpp mule_goal.cpp patrolpath.cpp enemy_poses.cpp enemypuppet.cpp enemypuppet_glue.cpp signals.cpp ui.cpp orderload.cpp carts.cpp labpins.cpp controls.cpp voidout.cpp passenger.cpp carry_place.cpp roads.cpp bts.cpp enemies.cpp orders.cpp ordernames.cpp story.cpp ../launcher/saves.cpp vitals.cpp online.cpp notice.cpp help.cpp dialog.cpp debugmenu.cpp commands.cpp serverinfo.cpp playerstats.cpp chat.cpp nametag.cpp likes.cpp cargo_stack.cpp weather.cpp ride.cpp environment.cpp join.cpp game_thread.cpp puppet.cpp double.cpp body.cpp gear.cpp pad.cpp cargo.cpp carry_visual.cpp marker.cpp structures.cpp vehicle.cpp discovery.cpp mod.cpp config.cpp providers.cpp pose.cpp ../core/core.cpp freebuild.cpp gestures.cpp writewatch.cpp mstate.cpp tarstructs.cpp labreads.cpp mod_runtime_spawn.cpp mod_runtime_registry.cpp mod_runtime_world.cpp mod_runtime_perceive.cpp perceive.cpp perceive_stim.cpp perceive_hook.cpp mod_runtime_presence.cpp mod_runtime_social.cpp mod_runtime_interface.cpp mod_runtime_events.cpp mod_runtime_replay.cpp mod_runtime_network.cpp mod_runtime_tick.cpp caseledger.cpp casecourier.cpp mod_runtime_cases.cpp pickuptarget.cpp $(SPAWNERS_PLAYER) actor_layout.cpp skeleton.cpp
SRC += cargo_snapshot.cpp
SRC += itemnames.cpp groupmenu.cpp mod_runtime_groupmenu.cpp askbox.cpp cardhands.cpp mod_runtime_askbox.cpp chatfeed.cpp mod_runtime_chat.cpp hudcards.cpp
SRC += shotrules.cpp shotaim.cpp shothit.cpp shotsync.cpp samdamage.cpp detour.cpp hostiledmg.cpp mod_runtime_shots.cpp
SRC += soundrules.cpp soundsync.cpp mod_runtime_sound.cpp
SRC += codepatch.cpp
# What a test or module that patches code links (codepatch.h on the hot-reload patch table).
CODEPATCH_LIB = codepatch.cpp hotload.cpp
SRC += bt_identity.cpp bt_authority.cpp bt_snapshot.cpp btworld.cpp mod_runtime_bts.cpp
SRC += storyfinish.cpp suitcolor.cpp ownlook.cpp mod_runtime_ownlook.cpp groupcleared.cpp ownwear.cpp
SRC += drivewire.cpp drivefollow.cpp drivenative.cpp mod_runtime_drive.cpp
HOSTFINISH_SRC = storyfinish_test.cpp storyfinish.cpp story.cpp ../launcher/saves.cpp orders.cpp discovery.cpp ../core/core.cpp
HOSTFINISH_MUTANTS = HOSTFINISH_BASELINE HOSTFINISH_OWN HOSTFINISH_QUIET HOSTFINISH_TIMELINE HOSTFINISH_LOADING HOSTFINISH_STALE HOSTFINISH_SETTLE HOSTFINISH_WAIT HOSTFINISH_OFFER_INSTANCE HOSTFINISH_LOOK HOSTFINISH_CLEAR1 HOSTFINISH_COVERED HOSTFINISH_NORESTORE HOSTFINISH_RESTORE_ANY HOSTFINISH_PENDING_PLAYTHROUGH HOSTFINISH_INACTIVE HOSTFINISH_NEWER HOSTFINISH_NIGHT HOSTFINISH_ROOM HOSTFINISH_ROOM_OLD HOSTFINISH_ACCOUNT HOSTFINISH_PUBLISHED HOSTFINISH_ANNOUNCED
build/hostfinish-test: $(HOSTFINISH_SRC) storyfinish.h story.h ../world/storyfinish_format.h | build
	$(CXX) $(FLAGS) $(HOSTFINISH_SRC) -o $@
hostfinish-test: build/hostfinish-test
	./build/hostfinish-test
	python3 -B mutants.py --sources "$(HOSTFINISH_SRC)" --prefix build/mutant-hostfinish- $(HOSTFINISH_MUTANTS)
test: hostfinish-test
.PHONY: hostfinish-test
SRC += groupbook.cpp
GROUPBOOK_SRC = groupbook_test.cpp groupbook.cpp storyfinish.cpp story.cpp ../launcher/saves.cpp orders.cpp discovery.cpp ../core/core.cpp
GROUPBOOK_MUTANTS = GROUPBOOK_BACK GROUPBOOK_EXTRA GROUPBOOK_AGAIN GROUPBOOK_CAPTURE GROUPBOOK_LINGER GROUPBOOK_LOOK GROUPBOOK_MIXED GROUPBOOK_NEWER GROUPBOOK_QUIET GROUPBOOK_SETTLE GROUPBOOK_SIDE GEARKEEPER_LINGER GEARKEEPER_SECOND GEARKEEPER_SETTLE GROUPBOOK_GEAR_PUSHED_OUT GROUPBOOK_CASES_WRITTEN_OVER GROUPBOOK_CASES_UNBOUNDED
build/groupbook-test: $(GROUPBOOK_SRC) groupbook.h storyfinish.h story.h ../world/groupstory_format.h | build
	$(CXX) $(FLAGS) $(GROUPBOOK_SRC) -o $@
groupbook-test: build/groupbook-test
	./build/groupbook-test
	python3 -B mutants.py --sources "$(GROUPBOOK_SRC)" --prefix build/mutant-groupbook- $(GROUPBOOK_MUTANTS)
test: groupbook-test
.PHONY: groupbook-test
hostfinish-transfer-test:
	$(MAKE) -C ../launcher hostfinish-test
.PHONY: hostfinish-transfer-test
SRC += cutscene.cpp cutscene_game.cpp cutscene_native.cpp mod_runtime_cutscene.cpp cutstate.cpp cutnames.cpp cutfollow.cpp cutwatch.cpp cutmove.cpp movefade.cpp missionsteps.cpp ordertimers.cpp mod_runtime_timers.cpp mod_runtime_follow.cpp storyfacts.cpp mod_runtime_facts.cpp
SRC += handin_gate.cpp handin_native.cpp mod_runtime_handin.cpp
SRC += delivery.cpp shelfmove.cpp facilitynet.cpp onehandin.cpp mod_runtime_onehandin.cpp
SRC += earlyfinish.cpp
SRC += animpose.cpp charfit.cpp charpose.cpp
SRC += mod_runtime_storystate.cpp
SRC += btprobe.cpp
SRC += corpse.cpp poles.cpp muletold.cpp baggagegate.cpp throwrules.cpp throwprops.cpp throwsend.cpp warshell.cpp mod_runtime_throwsend.cpp mod_runtime_warshells.cpp
SRC += worldlab.cpp mod_runtime_worldlab.cpp crystals.cpp
SRC += labverbs.cpp mod_runtime_lab.cpp
SRC += worldgen.cpp
SRC += worldpost.cpp
SRC += worldcargo.cpp
SRC += catchfeed.cpp
SRC += ruinedcargo.cpp mod_runtime_ruinedcargo.cpp
SRC += gazerhook.cpp
SRC += vehicletackle.cpp mod_runtime_vehicletackle.cpp
SRC += vehicleextra.cpp
SRC += huntertar.cpp hunts.cpp
SRC += mulecargo.cpp
MULECARGO_SRC = mulecargo_test.cpp mulecargo.cpp enemies.cpp discovery.cpp ../core/core.cpp
MULECARGO_MUTANTS = MULECARGO_DROP_IGNORED MULECARGO_AMBIGUOUS MULECARGO_LOCAL_ID MULECARGO_ORIGIN_IGNORED MULECARGO_CARRIED_NAME MULECARGO_CARRIER_PTR_IGNORED MULECARGO_POSITION_FALLBACK_IGNORED
MULECARGO_MUTANTS += MULECARGO_FIX_CLAIMED MULECARGO_FIX_AUTHORITY MULECARGO_FIX_SAME MULECARGO_FIX_DETACHED MULECARGO_REPLACE_DELETE_FIRST
MULECARGO_MUTANTS += MULECARGO_AMOUNT_NOT_ARMED MULECARGO_AMOUNT_UNKNOWN MULECARGO_AMOUNT_UNBOUNDED MULECARGO_AMOUNT_UNVALIDATED MULECARGO_AMOUNT_ALWAYS
build/mulecargo-test: $(MULECARGO_SRC) mulecargo.h cargo.h enemies.h | build
	$(CXX) $(FLAGS) $(MULECARGO_SRC) -o $@
mulecargo-test: build/mulecargo-test
	./build/mulecargo-test
	python3 -B mutants.py --sources "$(MULECARGO_SRC)" --prefix build/mutant-mulecargo- $(MULECARGO_MUTANTS) && echo KILLED $(words $(MULECARGO_MUTANTS)) MULE cargo mutants
.PHONY: mulecargo-test
test: mulecargo-test
# The order cargo creator's entry check (orderload.h): the game's bytes or the world-cargo veto's own entry patch.
ORDERLOAD_MUTANTS = ORDERLOAD_HOOK_REFUSED ORDERLOAD_HOOK_ANY ORDERLOAD_XBOX_BYTES
ORDERLOAD_SRC = orderload_test.cpp orderload.cpp discovery.cpp ../core/core.cpp
build/orderload-test: $(ORDERLOAD_SRC) orderload.h worldcargo.h fakexbox.h | build
	$(CXX) $(FLAGS) $(ORDERLOAD_SRC) -o $@
orderload-test: build/orderload-test
	./build/orderload-test
	python3 -B mutants.py --sources "$(ORDERLOAD_SRC)" --prefix build/mutant-orderload- $(ORDERLOAD_MUTANTS) && echo KILLED $(words $(ORDERLOAD_MUTANTS)) order cargo entry mutants
.PHONY: orderload-test
test: orderload-test
SRC += modstatus.cpp
MODSTATUS_SRC = modstatus_test.cpp modstatus.cpp hudtext.cpp
MODSTATUS_MUTANTS = MODSTATUS_NO_LOCK MODSTATUS_TITLE_FALLBACK MODSTATUS_NOTICE_ANY_CHANGE MODSTATUS_NOTICE_REPEATS MODSTATUS_WINDOW_FOREVER MODSTATUS_WINDOW_EDGE MODSTATUS_PARENT_IGNORED MODSTATUS_PARENT_FAILING_WAITS MODSTATUS_OFF_LAST MODSTATUS_FAILING_ONE MODSTATUS_WAITING_FIRST MODSTATUS_SINCE_ALWAYS MODSTATUS_HEADING_ORPHAN MODSTATUS_ROW_LIMIT MODSTATUS_NO_CONTINUED MODSTATUS_PAUSED_OK MODSTATUS_OPEN_LAST MODSTATUS_ESCAPE_IGNORED MODSTATUS_NO_CLOSE MODSTATUS_NO_YELLOW MODSTATUS_PING_ALWAYS MODSTATUS_REFUSE_OFF
build/modstatus-test: $(MODSTATUS_SRC) modstatus.h featuretext.h hudtext.h | build
	$(CXX) $(FLAGS) $(MODSTATUS_SRC) -o $@
modstatus-test: build/modstatus-test
	./build/modstatus-test
	python3 -B mutants.py --sources "$(MODSTATUS_SRC)" --prefix build/mutant-modstatus- $(MODSTATUS_MUTANTS) && echo KILLED $(words $(MODSTATUS_MUTANTS)) status screen health mutants
.PHONY: modstatus-test
test: modstatus-test
# Other players' looks (looks.h): the outfit read, the wire event, the sender's hold and the dressing of a body.
SRC += looks.cpp
LOOKS_SRC = looks_test.cpp looks.cpp gear.cpp puppet.cpp pose.cpp discovery.cpp
LOOKS_MUTANTS = LOOKS_PORTER_ONLY LOOKS_FLAGS LOOKS_RANGE LOOKS_STABLE LOOKS_SETTLE LOOKS_COLOUR_FORGET LOOKS_COLOUR_LIMIT LOOKS_FORGET LOOKS_HASH_CACHE
build/looks-test: $(LOOKS_SRC) looks.h gear.h puppet.h discovery.h | build
	$(CXX) $(FLAGS) $(LOOKS_SRC) -o $@
looks-test: build/looks-test
	./build/looks-test
	python3 -B mutants.py --sources "$(LOOKS_SRC)" --prefix build/mutant-looks- $(LOOKS_MUTANTS) && echo KILLED $(words $(LOOKS_MUTANTS)) looks mutants
.PHONY: looks-test
test: looks-test
# Looks on character bodies (charlooks.h, docs/design/character-choice.md stage 8): the skeleton type and hood read, what a
# body wears per fit row, the exo carrier's tree, parts and life, the name tag height; mod_runtime_charlooks.cpp drives them.
SRC += charlooks.cpp mod_runtime_charlooks.cpp
CHARLOOKS_SRC = charlooks_test.cpp charlooks.cpp looks.cpp gear.cpp puppet.cpp pose.cpp discovery.cpp ../common/characters.cpp
CHARLOOKS_MUTANTS = CHARLOOKS_CLASSIFY_LOOSE CHARLOOKS_HOOD_LOWERING CHARLOOKS_UNKNOWN_DROPS CHARLOOKS_COLOUR_KEPT CHARLOOKS_HOOD_SENT CHARLOOKS_HOOD_ANY CHARLOOKS_GLASSES_KEPT CHARLOOKS_TREE_LOOSE CHARLOOKS_HOOD_UNCHECKED CHARLOOKS_HEAVYSUB_LEFT CHARLOOKS_SIBLINGS_KEPT CHARLOOKS_REMOVE_POSED CHARLOOKS_NO_LINGER CHARLOOKS_SHOW_UNPOSED CHARLOOKS_TAG_ANY_HEAD CHARLOOKS_HEAD_LATEST CHARLOOKS_TAG_ON_SAM
build/charlooks-test: $(CHARLOOKS_SRC) charlooks.h looks.h entityspawn.h gear.h puppet.h discovery.h ../common/characters.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(CHARLOOKS_SRC) -o $@
charlooks-test: build/charlooks-test
	./build/charlooks-test
	python3 -B mutants.py --sources "$(CHARLOOKS_SRC)" --prefix build/mutant-charlooks- $(CHARLOOKS_MUTANTS) && echo KILLED $(words $(CHARLOOKS_MUTANTS)) charlooks mutants
.PHONY: charlooks-test
test: charlooks-test
# Other players' bodies as solid as a person (collide.h), the passenger's camera (ridecam.h) and the passenger save guard (saveguard.h).
SRC += collide.cpp ridecam.cpp saveguard.cpp rideprompt.cpp
COLLIDE_SRC = collide_test.cpp collide.cpp discovery.cpp
COLLIDE_MUTANTS = COLLIDE_FORGET COLLIDE_FAR COLLIDE_JUMP COLLIDE_LADDER COLLIDE_VEHICLE COLLIDE_FAST COLLIDE_ABOVE COLLIDE_NEAR COLLIDE_OVERLAP COLLIDE_SEPARATED COLLIDE_CAP COLLIDE_GONE COLLIDE_PLACE_FIRST COLLIDE_RETRY COLLIDE_XBOX_PINNED COLLIDE_XBOX_DISABLE_STAYS COLLIDE_XBOX_ENABLE_ANY_OWNER COLLIDE_XBOX_KEEP_ABSENT COLLIDE_ADD_DISABLED
build/collide-test: $(COLLIDE_SRC) collide.h discovery.h puppet.h gamelayout.h codepins.h codepatch.h fakexbox.h | build
	$(CXX) $(FLAGS) $(COLLIDE_SRC) -o $@
collide-test: build/collide-test
	./build/collide-test
	python3 -B mutants.py --sources "$(COLLIDE_SRC)" --prefix build/mutant-collide- $(COLLIDE_MUTANTS) && echo KILLED $(words $(COLLIDE_MUTANTS)) collide mutants
.PHONY: collide-test
test: collide-test
RIDECAM_SRC = ridecam_test.cpp ridecam.cpp discovery.cpp
RIDECAM_MUTANTS = RIDECAM_KINDS RIDECAM_SANE RIDECAM_LEAD RIDECAM_FRESH RIDECAM_STOP RIDECAM_CAST RIDECAM_PARENT_SORT RIDECAM_PARENT_ORDER RIDECAM_XBOX_TABLE
build/ridecam-test: $(RIDECAM_SRC) ridecam.h discovery.h puppet.h codepins.h codepatch.h fakexbox.h image.h | build
	$(CXX) $(FLAGS) $(RIDECAM_SRC) -o $@
ridecam-test: build/ridecam-test
	./build/ridecam-test
	python3 -B mutants.py --sources "$(RIDECAM_SRC)" --prefix build/mutant-ridecam- $(RIDECAM_MUTANTS) && echo KILLED $(words $(RIDECAM_MUTANTS)) ridecam mutants
.PHONY: ridecam-test
test: ridecam-test
SAVEGUARD_SRC = saveguard_test.cpp saveguard.cpp discovery.cpp
SAVEGUARD_MUTANTS = SAVEGUARD_BUSY SAVEGUARD_POSTLOAD SAVEGUARD_CAP
build/saveguard-test: $(SAVEGUARD_SRC) saveguard.h discovery.h codepins.h codepatch.h gamelayout.h | build
	$(CXX) $(FLAGS) $(SAVEGUARD_SRC) -o $@
saveguard-test: build/saveguard-test
	./build/saveguard-test
	python3 -B mutants.py --sources "$(SAVEGUARD_SRC)" --prefix build/mutant-saveguard- $(SAVEGUARD_MUTANTS) && echo KILLED $(words $(SAVEGUARD_MUTANTS)) saveguard mutants
.PHONY: saveguard-test
test: saveguard-test
# What other players hold in their hands (held.h): the item table, the hand read, the wire event, the sender and the props.
SRC += held.cpp entityspawn.cpp
# Other players drawn as the characters they chose (charbody.h, docs/design/character-choice.md stage 3): the table, the
# rules and the body lifecycle; mod_runtime_characters.cpp drives them from the presence tick.
SRC += ../common/ownkeys.cpp ../common/characters.cpp charbody.cpp charplan.cpp mod_runtime_characters.cpp
# The self view (selfview.h, docs/design/character-choice.md stage 9): the player sees themself as their own character;
# mod_runtime_selfview.cpp drives it after the other players' bodies.
SRC += selfview.cpp mod_runtime_selfview.cpp
# The figure of the cargo menu as the player's character (menufigure.h).
SRC += menufigure.cpp mod_runtime_menufigure.cpp
# Other players who ride, in the seat of the vehicle drawn here in every frame (rideseat.h).
SRC += rideseat.cpp
HELD_SRC = held_test.cpp held.cpp looks.cpp gear.cpp puppet.cpp pose.cpp discovery.cpp
HELD_MUTANTS = HELD_GUID_ORDER HELD_PROJECTILE HELD_LEFT_HAND HELD_ANY_CHILD HELD_HIDDEN HELD_RESERVED HELD_RANGE HELD_STABLE HELD_GAP HELD_CHANGE HELD_ALIVE HELD_LEAVE HELD_MIX HELD_ASSET_PATH HELD_ASSET_STAMP
build/held-test: $(HELD_SRC) held.h looks.h gear.h puppet.h discovery.h | build
	$(CXX) $(FLAGS) $(HELD_SRC) -o $@
tick-held-test:
	python3 -B test_tick_held.py
.PHONY: tick-held-test
test: tick-held-test
held-test: build/held-test
	./build/held-test
	python3 -B mutants.py --sources "$(HELD_SRC)" --prefix build/mutant-held- $(HELD_MUTANTS) && echo KILLED $(words $(HELD_MUTANTS)) held mutants
.PHONY: held-test
test: held-test
# How the gear on other players' bodies looks (gearlook.h): ArtPartsVariations, shader variables and the BB's pod light.
SRC += gearlook.cpp packlook.cpp mod_runtime_packlook.cpp
GEARLOOK_SRC = gearlook_test.cpp gearlook.cpp packlook.cpp charlooks.cpp looks.cpp ../common/characters.cpp gear.cpp puppet.cpp pose.cpp discovery.cpp
GEARLOOK_MUTANTS = GEARLOOK_IDLE_BLIND GEARLOOK_OWNER GEARLOOK_REMOVED_ENTRY GEARLOOK_EXCLUDE GEARLOOK_TIER_HYST GEARLOOK_PCT_STEP GEARLOOK_CREEP GEARLOOK_EXACT_REST GEARLOOK_FIGHT_GAME GEARLOOK_POD_LIGHT GEARLOOK_POD_REFERENCE GEARLOOK_ROOM GEARLOOK_MARK GEARLOOK_DECODE_DUP GEARLOOK_DECODE_RANGE GEARLOOK_STABLE GEARLOOK_REMOVE_UNRESOLVED GEARLOOK_EMPTY_STRIP GEARLOOK_SETTLE GEARLOOK_ONE_STEP GEARLOOK_FORGET GEARLOOK_PART_RANGE GEARLOOK_PART_COUNT
build/gearlook-test: $(GEARLOOK_SRC) gearlook.h gear.h puppet.h discovery.h ../common/hash.h | build
	$(CXX) $(FLAGS) $(GEARLOOK_SRC) -o $@
gearlook-test: build/gearlook-test
	./build/gearlook-test
	python3 -B mutants.py --sources "$(GEARLOOK_SRC)" --prefix build/mutant-gearlook- $(GEARLOOK_MUTANTS) && echo KILLED $(words $(GEARLOOK_MUTANTS)) gearlook mutants
.PHONY: gearlook-test
test: gearlook-test
# The backpack under its load, on the copies (packlook.h): the parts and the frame, and the events they go out in.
PACKLOOK_SRC = packlook_test.cpp packlook.cpp gearlook.cpp charlooks.cpp looks.cpp ../common/characters.cpp gear.cpp puppet.cpp pose.cpp discovery.cpp
PACKLOOK_MUTANTS = PACKLOOK_HIDDEN_DRAWN PACKLOOK_WEAPON_COUNTS PACKLOOK_STRETCH_UNSENT PACKLOOK_OTHER_MODEL PACKLOOK_FOLDED PACKLOOK_HARNESS_FIFTH PACKLOOK_HARNESS_STANDS GEARLOOK_PACK_HALF
build/packlook-test: $(PACKLOOK_SRC) packlook.h gearlook.h charlooks.h gear.h charfit.h enemypose.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(PACKLOOK_SRC) -o $@
packlook-test: build/packlook-test
	./build/packlook-test
	python3 -B mutants.py --sources "$(PACKLOOK_SRC)" --prefix build/mutant-packlook- $(PACKLOOK_MUTANTS) && echo KILLED $(words $(PACKLOOK_MUTANTS)) packlook mutants
.PHONY: packlook-test
test: packlook-test
SRC += promptlab.cpp hudrow.cpp handprompt.cpp
# The game's UI calls the player build uses (ui_native.h); the native-UI lab on top of them (uiprobe.h) is lab only.
SRC += ui_native.cpp
ifneq ($(COOP_RELEASE),1)
SRC += uiprobe.cpp spawners_lab.cpp
endif
SRC += storydialog.cpp storydialog_native.cpp
SRC += hudtext.cpp storypanel.cpp storycards.cpp mod_runtime_hudtext.cpp
EARLY_SRC = earlyfinish_test.cpp earlyfinish.cpp handin_gate.cpp
EARLY_MUTANTS = EARLY_REPLY_ANY EARLY_CAPTION EARLY_EXTRA EARLY_SUBSET EARLY_STORED EARLY_ARRIVED EARLY_UNKNOWN EARLY_STALE EARLY_REFUSED EARLY_NEEDED EARLY_WITHDRAW EARLY_SPAM EARLY_NONCE EARLY_PARTIAL EARLY_SCOPE EARLY_ALONE EARLY_TOKEN_EXPIRES EARLY_CONSUME EARLY_EPOCH EARLY_OWN EARLY_MALFORMED EARLY_REORDER_ASK EARLY_LONGER EARLY_REORDER_VOTE EARLY_ASK_LEASE EARLY_STRANGER EARLY_ONE_ANSWER EARLY_HOLD_EDGE EARLY_HOLD EARLY_VOTE_TARGET EARLY_VOTE_NONCE EARLY_RULE_CHANGE EARLY_ENDED EARLY_TOKEN_ENDED EARLY_TIMEOUT EARLY_SETTLE EARLY_IDLE EARLY_AGREE EARLY_REPEAT EARLY_DECLINE_PARSE EARLY_TAP EARLY_DECLINE_ENDS EARLY_DECLINE_ROW EARLY_WITHDRAW_KEY EARLY_LATER EARLY_WITHDRAW_ROW EARLY_DIALOG_BLOCKED EARLY_ANSWER_STALE
build/earlyfinish-test: $(EARLY_SRC) earlyfinish.h handin_gate.h groupevents.h orders.h ../world/storycases.h | build
	$(CXX) $(FLAGS) $(EARLY_SRC) -o $@
.PHONY: earlyfinish-test earlyfinish-windows-test
earlyfinish-test: build/earlyfinish-test
	./build/earlyfinish-test
	python3 -B mutants.py --sources "$(EARLY_SRC)" --prefix build/mutant-early- $(EARLY_MUTANTS)
earlyfinish-windows-test: | build
	$(MINGW) $(WINFLAGS) -c earlyfinish.cpp -o build/earlyfinish.win.o
	$(MINGW) $(WINFLAGS) -c mod_runtime_handin.cpp -o build/earlyfinish_handin.win.o
	$(MINGW) $(WINFLAGS) -c mod_runtime_replay.cpp -o build/earlyfinish_replay.win.o
	$(MINGW) $(WINFLAGS) -c mod_runtime_cutscene.cpp -o build/earlyfinish_cutscene.win.o
test: earlyfinish-test
HANDIN_SRC = handin_gate_test.cpp handin_gate.cpp
HANDIN_MUTANTS = HANDIN_BOUNDS HANDIN_UNKNOWN HANDIN_PARTIAL HANDIN_EARLY HANDIN_EARLY_ROWS HANDIN_ONCE HANDIN_BACK HANDIN_VTABLE HANDIN_RESTORE HANDIN_DESTRUCTOR HANDIN_THREAD HANDIN_FLOAT HANDIN_ORIGINAL HANDIN_OWNER HANDIN_UNIT_LAYOUT HANDIN_QUEUE_BOUNDS HANDIN_RESTORE_OWNER HANDIN_REENTRANT HANDIN_TRACE_PASS
build/handin-gate-test: $(HANDIN_SRC) handin_gate.h | build
	$(CXX) $(FLAGS) $(HANDIN_SRC) -o $@
.PHONY: handin-gate-test handin-windows-test handin-menu-test
handin-gate-test: build/handin-gate-test
	./build/handin-gate-test
	python3 -B mutants.py --sources "$(HANDIN_SRC)" --prefix build/mutant-handin- $(HANDIN_MUTANTS)
handin-menu-test: build/debugmenu-test
	./build/debugmenu-test
	python3 -B mutants.py --sources "$(DEBUGMENU_SRC)" --prefix build/mutant-handin-menu- HANDIN_MENU
handin-windows-test: | build
	$(MINGW) $(WINFLAGS) -c handin_gate.cpp -o build/handin_gate.win.o
	$(MINGW) $(WINFLAGS) -c handin_native.cpp -o build/handin_native.win.o
	$(MINGW) $(WINFLAGS) -c mod_runtime_handin.cpp -o build/mod_runtime_handin.win.o
	$(MINGW) $(WINFLAGS) -c mod_runtime_tick.cpp -o build/handin_runtime_tick.win.o
	$(MINGW) $(WINFLAGS) -c mod_runtime_network.cpp -o build/handin_runtime_network.win.o
	$(MINGW) $(WINFLAGS) -c mod_runtime_interface.cpp -o build/handin_runtime_interface.win.o
	$(MINGW) $(WINFLAGS) -c debugmenu.cpp -o build/handin_debugmenu.win.o
test: handin-gate-test handin-menu-test
CUTGAME_SRC = cutscene_game_test.cpp cutscene_game.cpp cutstate.cpp discovery.cpp
CUTGAME_MUTANTS = CUTGAME_DEMO_UNCHECKED CUTGAME_TOGETHER_IN CUTGAME_ROOT_IGNORED CUTGAME_ROOT_ZERO CUTGAME_PERSONAL CUTGAME_DECIDING CUTGAME_BUSY CUTGAME_CONTINUE CUTGAME_SCREEN CUTGAME_DOMAIN CUTGAME_SEGMENT CUTGAME_SETTLE CUTGAME_STORY CUTGAME_POLICY CUTGAME_PAGE CUTGAME_VIEW CUTGAME_VTABLE CUTGAME_RESTORE CUTGAME_REENTRANT CUTGAME_ORIGINAL CUTGAME_ALLOWED CUTGAME_BITS CUTGAME_REQUEST CUTGAME_TRIGGER_ID CUTGAME_TRIGGER_GATE CUTGAME_TRIGGER_TRIES CUTGAME_SKIP_TARGETS
build/cutscene-game-test: $(CUTGAME_SRC) cutscene_game.h cutstate.h | build
	$(CXX) $(FLAGS) $(CUTGAME_SRC) -o $@
.PHONY: cutscene-game-test
cutscene-game-test: build/cutscene-game-test
	./build/cutscene-game-test
	python3 -B mutants.py --sources "$(CUTGAME_SRC)" --prefix build/mutant-cutgame- $(CUTGAME_MUTANTS)
test: cutscene-game-test
CUTSCENE_SRC = cutscene_test.cpp cutscene.cpp ui.cpp discovery.cpp
CUTSCENE_MUTANTS = CUTSCENE_CLASS CUTSCENE_NAME CUTSCENE_BOUND CUTSCENE_STAMP CUTSCENE_OFF CUTSCENE_RATE CUTSCENE_HEARTBEAT CUTSCENE_COALESCE CUTSCENE_HANDLE CUTSCENE_STREAM CUTSCENE_CHILDREN CUTSCENE_ACTIVE CUTSCENE_GAP CUTSCENE_REQUEST CUTSCENE_OWNER CUTSCENE_BUDGET
build/cutscene-test: $(CUTSCENE_SRC) cutscene.h ui.h discovery.h | build
	$(CXX) $(FLAGS) $(CUTSCENE_SRC) -o $@
cutscene-test: build/cutscene-test
	./build/cutscene-test
	python3 -B mutants.py --sources "$(CUTSCENE_SRC)" --prefix build/mutant-cutscene- $(CUTSCENE_MUTANTS)
test: cutscene-test
CUTSTATE_SRC = cutstate_test.cpp cutstate.cpp discovery.cpp
CUTSTATE_MUTANTS = CUTSTATE_SEARCH CUTSTATE_RANGE CUTSTATE_ROOM CUTSTATE_LOADED CUTSTATE_DEBOUNCE CUTSTATE_ZERO CUTSTATE_ZEROLINK CUTSTATE_WINDOW CUTSTATE_FIRST CUTSTATE_STALE CUTSTATE_CHAIN CUTSTATE_ROOT_NEWS
build/cutstate-test: $(CUTSTATE_SRC) cutstate.h codepins.h discovery.h gamelayout.h | build
	$(CXX) $(FLAGS) $(CUTSTATE_SRC) -o $@
.PHONY: cutstate-test
cutstate-test: build/cutstate-test
	./build/cutstate-test
	python3 -B mutants.py --sources "$(CUTSTATE_SRC)" --prefix build/mutant-cutstate- $(CUTSTATE_MUTANTS)
test: cutstate-test
CUTFOLLOW_SRC = cutfollow_test.cpp cutfollow.cpp cutwatch.cpp discovery.cpp groupevents.cpp
CUTFOLLOW_MUTANTS = CUTFOLLOW_CHAIN CUTFOLLOW_BOSS CUTFOLLOW_WATCH_FIRST CUTFOLLOW_WATCH_EDGE CUTFOLLOW_WATCH_RUNNING CUTFOLLOW_PICK_TWO CUTFOLLOW_ENDED CUTFOLLOW_ONCE CUTFOLLOW_ROOT CUTFOLLOW_MOVIE CUTFOLLOW_GATE_WATCHED CUTFOLLOW_GATE_PLAYED CUTFOLLOW_GATE_AREA CUTFOLLOW_GATE_LOCALCUT CUTFOLLOW_GATE_ACTIVE CUTFOLLOW_GATE_NEAR CUTFOLLOW_SPACING CUTFOLLOW_RING CUTFOLLOW_RETAIN CUTFOLLOW_LEADERS CUTFOLLOW_TIMEOUT CUTFOLLOW_RESTORE CUTFOLLOW_BUSY CUTFOLLOW_COMPLETION CUTFOLLOW_COMPLETION_ANY CUTFOLLOW_COMPLETION_STALE CUTFOLLOW_COMPLETION_CONTEXT CUTFOLLOW_WORLD_BARRIER CUTFOLLOW_WORLD_CUTSCENE CUTFOLLOW_GATE_OWNBOSS
build/cutfollow-test: $(CUTFOLLOW_SRC) xboxpins_test.h fakexbox.h cutfollow.h cutwatch.h cutstate.h ui.h codepins.h discovery.h groupevents.h ../data/story/native/story_catalogue.hpp ../data/story/native/story_catalogue.inc | build
	$(CXX) $(FLAGS) $(CUTFOLLOW_SRC) -o $@
CUTFOLLOW_MUTANTS += CUTFOLLOW_GATE_ORDER CUTFOLLOW_GATE_ORDER_UNREAD CUTFOLLOW_ORDER_ANYROW CUTFOLLOW_ORDER_WIRE CUTFOLLOW_XBOX_BYTES CUTFOLLOW_RESTORE_STALE CUTFOLLOW_RESTORE_WORLD CUTFOLLOW_MODE_OFF CUTFOLLOW_MODE_NEAR CUTFOLLOW_MOVE_GUARD CUTFOLLOW_MOVE_SHORT CUTFOLLOW_TOLD CUTFOLLOW_BACK CUTFOLLOW_TRANSITION_WIRE CUTFOLLOW_TRANSITION_ACT CUTFOLLOW_TRANSITION_ANYROW
.PHONY: cutfollow-test
cutfollow-test: build/cutfollow-test
	./build/cutfollow-test
	python3 -B mutants.py --sources "$(CUTFOLLOW_SRC)" --prefix build/mutant-cutfollow- $(CUTFOLLOW_MUTANTS)
test: cutfollow-test
CUTMOVE_SRC = cutmove_test.cpp cutmove.cpp
CUTMOVE_MUTANTS = CUTMOVE_OFF CUTMOVE_RETRY CUTMOVE_WINDOW CUTMOVE_AREA CUTMOVE_DOWN CUTMOVE_FALL CUTMOVE_STAY CUTMOVE_BEGAN
build/cutmove-test: $(CUTMOVE_SRC) cutmove.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(CUTMOVE_SRC) -o $@
.PHONY: cutmove-test
cutmove-test: build/cutmove-test
	./build/cutmove-test
	python3 -B mutants.py --sources "$(CUTMOVE_SRC)" --prefix build/mutant-cutmove- $(CUTMOVE_MUTANTS)
test: cutmove-test

CUTWATCH_SRC = cutwatch_test.cpp cutwatch.cpp
CUTWATCH_MUTANTS = CUTWATCH_POLICY_STICKY CUTWATCH_POLICY_FLAP CUTWATCH_POLICY_AGE CUTWATCH_POLICY_OWN CUTWATCH_LENGTH_SHORTEST CUTWATCH_SHORT_UNKNOWN CUTWATCH_PASSAGE_LIFT CUTWATCH_GUARD_LEADER CUTWATCH_GUARD_AFTER CUTWATCH_AREA_WIRE
build/cutwatch-test: $(CUTWATCH_SRC) cutwatch.h ../world/json.h ../data/story/native/story_catalogue.hpp ../data/story/native/story_catalogue.inc ../common/test_support.h | build
	$(CXX) $(FLAGS) $(CUTWATCH_SRC) -o $@
.PHONY: cutwatch-test
cutwatch-test: build/cutwatch-test
	./build/cutwatch-test
	python3 -B mutants.py --sources "$(CUTWATCH_SRC)" --prefix build/mutant-cutwatch- $(CUTWATCH_MUTANTS)
test: cutwatch-test
MOVEFADE_SRC = movefade_test.cpp movefade.cpp discovery.cpp
MOVEFADE_MUTANTS = MOVEFADE_STACK MOVEFADE_OWN MOVEFADE_LAYER MOVEFADE_GIVEUP MOVEFADE_NOIN MOVEFADE_SETTLE MOVEFADE_XBOX_STEAM_RIPS MOVEFADE_XBOX_PINNED_TABLE MOVEFADE_XBOX_KEEP_ABSENT
build/movefade-test: $(MOVEFADE_SRC) movefade.h codepins.h fakexbox.h discovery.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(MOVEFADE_SRC) -o $@
.PHONY: movefade-test
movefade-test: build/movefade-test
	./build/movefade-test
	python3 -B mutants.py --sources "$(MOVEFADE_SRC)" --prefix build/mutant-movefade- $(MOVEFADE_MUTANTS)
test: movefade-test
STORYFACTS_SRC = storyfacts_test.cpp storyfacts.cpp cutfollow.cpp cutwatch.cpp discovery.cpp groupevents.cpp
STORYFACTS_MUTANTS = FACTS_AHEAD FACTS_REACH_SUB FACTS_REACH_OWN FACTS_RISING_ONLY FACTS_SUCCESS FACTS_FOLLOWED FACTS_SCENE_READER FACTS_FALLING FACTS_ECHO FACTS_SAY_FOLLOWED FACTS_FAR FACTS_SETTLED FACTS_WIRE FACTS_DIAG FACTS_MAPS FACTS_ABSENT_TWOWAY FACTS_STANDIN_RISING FACTS_STANDIN_SAVED FACTS_SUCSSES FACTS_MISSION_MULTI FACTS_MISSION_UNVERIFIED FACTS_MISSION_UNAVAILABLE FACTS_MISSION_DUPLICATE FACTS_MISSION_DETAIL FACTS_MISSION_CONFLICT FACTS_MISSION_UNKNOWN_STATE FACTS_EVIDENCE FACTS_GUID_UNREADABLE FACTS_LAB_RANGE FACTS_LAB_UNKNOWN
build/storyfacts-test: $(STORYFACTS_SRC) storyfacts.h orders.h gamelayout.h cutfollow.h cutstate.h codepins.h discovery.h groupevents.h ../world/storyfacts.h ../world/storyfacts_list.inc ../data/story/native/story_catalogue.hpp ../data/story/native/story_catalogue.inc | build
	$(CXX) $(FLAGS) $(STORYFACTS_SRC) -o $@
.PHONY: storyfacts-test
storyfacts-test: build/storyfacts-test
	./build/storyfacts-test
	python3 -B mutants.py --sources "$(STORYFACTS_SRC)" --prefix build/mutant-storyfacts- $(STORYFACTS_MUTANTS)
test: storyfacts-test
MISSIONSTEPS_SRC = missionsteps_test.cpp missionsteps.cpp discovery.cpp groupevents.cpp $(CODEPATCH_LIB)
MISSIONSTEPS_MUTANTS = MISSIONSTEPS_SAID MISSIONSTEPS_PENDING MISSIONSTEPS_RATE MISSIONSTEPS_SAID_BOUND MISSIONSTEPS_ENTRY
build/missionsteps-test: $(MISSIONSTEPS_SRC) missionsteps.h codepins.h discovery.h groupevents.h codepatch.h | build
	$(CXX) $(FLAGS) $(MISSIONSTEPS_SRC) -o $@
.PHONY: missionsteps-test
missionsteps-test: build/missionsteps-test
	./build/missionsteps-test
	python3 -B mutants.py --sources "$(MISSIONSTEPS_SRC)" --prefix build/mutant-missionsteps- $(MISSIONSTEPS_MUTANTS)
test: missionsteps-test
CUTNAMES_SRC = cutnames_test.cpp cutnames.cpp cutscene_game.cpp cutstate.cpp discovery.cpp cutscenevote.cpp groupevents.cpp
CUTNAMES_MUTANTS = CUTNAMES_KINDS CUTNAMES_CUTS
build/cutnames-test: $(CUTNAMES_SRC) cutnames.h cutstate.h cutscene_game.h cutscenevote.h ../data/story/native/story_catalogue.hpp ../data/story/native/story_catalogue.inc | build
	$(CXX) $(FLAGS) $(CUTNAMES_SRC) -o $@
.PHONY: cutnames-test
cutnames-test: build/cutnames-test
	./build/cutnames-test
	python3 -B mutants.py --sources "$(CUTNAMES_SRC)" --prefix build/mutant-cutnames- $(CUTNAMES_MUTANTS)
test: cutnames-test
ORDERTIMERS_SRC = ordertimers_test.cpp ordertimers.cpp discovery.cpp groupevents.cpp
ORDERTIMERS_MUTANTS = ORDERTIMERS_VTABLE ORDERTIMERS_IDLE ORDERTIMERS_NOCOUNT ORDERTIMERS_LEADER ORDERTIMERS_HOLD ORDERTIMERS_LIMIT ORDERTIMERS_AUTHORITY ORDERTIMERS_START_STATE ORDERTIMERS_START_ASK ORDERTIMERS_START_VTABLE ORDERTIMERS_START_SLOT
build/ordertimers-test: $(ORDERTIMERS_SRC) ordertimers.h groupevents.h | build
	$(CXX) $(FLAGS) $(ORDERTIMERS_SRC) -o $@
.PHONY: ordertimers-test
ordertimers-test: build/ordertimers-test
	./build/ordertimers-test
	python3 -B mutants.py --sources "$(ORDERTIMERS_SRC)" --prefix build/mutant-ordertimers- $(ORDERTIMERS_MUTANTS)
test: ordertimers-test
MISSIONSTART_SRC = missionstart_test.cpp missionstart.cpp discovery.cpp
MISSIONSTART_MUTANTS = MISSIONSTART_ALLOWLIST MISSIONSTART_RATE MISSIONSTART_BOUNDS MISSIONSTART_PINS MISSIONSTART_RING
build/missionstart-test: $(MISSIONSTART_SRC) missionstart.h gamelayout.h codepins.h discovery.h safecopy.h | build
	$(CXX) $(FLAGS) -pthread $(MISSIONSTART_SRC) -o $@
.PHONY: missionstart-test
missionstart-test: build/missionstart-test
	./build/missionstart-test
	python3 -B mutants.py --sources "$(MISSIONSTART_SRC)" --prefix build/mutant-missionstart- $(MISSIONSTART_MUTANTS)
test: missionstart-test
SRC += mod_runtime_storysmall.cpp ordergate.cpp orderhide.cpp orderstrip.cpp loginticket.cpp titleflow.cpp settingsmatch.cpp subrelay.cpp
SRC += missionstart.cpp
ORDERGATE_SRC = ordergate_test.cpp ordergate.cpp discovery.cpp groupevents.cpp $(CODEPATCH_LIB)
ORDERGATE_MUTANTS = ORDERGATE_OWN ORDERGATE_OFF ORDERGATE_STANDARD ORDERGATE_WIDE ORDERGATE_HELD ORDERGATE_MINE ORDERGATE_AGE ORDERGATE_RELEASE ORDERGATE_LOSER ORDERGATE_RENEW ORDERGATE_WIDE_ZERO ORDERGATE_WIDE_SUSPEND ORDERGATE_WIDE_EXTEND ORDERGATE_WIDE_CAP ORDERGATE_COUNT_STORY ORDERGATE_CLEAR ORDERGATE_REPEAT_ARGS ORDERGATE_REPEAT_MOVED ORDERGATE_REPEAT_HELD ORDERGATE_REPEAT_SETTLE ORDERFLAGS_STALE ORDERFLAGS_FIRST
build/ordergate-test: $(ORDERGATE_SRC) ordergate.h codepins.h discovery.h groupevents.h codepatch.h ../world/orderflags.h | build
	$(CXX) $(FLAGS) -pthread $(ORDERGATE_SRC) -o $@
.PHONY: ordergate-test
ordergate-test: build/ordergate-test
	./build/ordergate-test
	python3 -B mutants.py --sources "$(ORDERGATE_SRC)" --prefix build/mutant-ordergate- $(ORDERGATE_MUTANTS)
test: ordergate-test
build:
	mkdir -p $@
# The wire identity (build_id.py) is generated, never committed: rewritten only when a source of mod.dll changed, so only
# its readers recompile.
build/identity.h: FORCE | build
	python3 -B build_id.py
identity: build/identity.h
	python3 -B generate_discovery_signatures.py
	python3 ../core/build_id.py
all: identity build/puppet-test.exe build/mod.dll build/comfort.dll build/modfeat.dll build/mod_probe.exe build/coop-swarm.exe
# MOD_VERSION_RES: the release's VERSIONINFO resource object (tools/release.sh), empty otherwise.
# Dear ImGui (vendor/imgui) as one unit, for the overlay: the Windows build only.
build/overlay_imgui.o: overlay_imgui.cpp $(wildcard ../vendor/imgui/*) | build
	$(MINGW) $(WINFLAGS) -w -c overlay_imgui.cpp -o $@
../common/build/tongue_tables.inc: $(wildcard ../lang/*.tsv) ../tools/lang.py
	python3 -B ../tools/lang.py embed $@
build/mod.dll: $(SRC) $(GENERATED) build/overlay_imgui.o | build
	$(MINGW) $(WINFLAGS) -shared $(SRC) build/overlay_imgui.o $(MOD_VERSION_RES) -o $@ -lws2_32 -lbcrypt -lwinmm -ldxguid
# The reloadable feature module (modfeat.cpp; docs/design/hot-reload.md): lab only, never in the release archive
# (tools/release.sh packs mod.dll by name). MODFEAT_BUILD=TEXT names the build in its `FEAT ... build TEXT` lines.
MODFEAT_FLAGS = -std=c++17 -O2 -Wall -Wextra -Wpedantic -fvisibility=hidden
MODFEAT_WINFLAGS = $(MODFEAT_FLAGS) -DMOD_IMAGE_STRICT -D_WIN32_WINNT=0x0602 -static-libgcc -static-libstdc++ -static -Wl,--no-insert-timestamp
# The module holds the spawn registry while it is loaded (spawnfront.h) and runs the read-only unitcensus on its own reader.
MODFEAT_SRC = modfeat.cpp areachange.cpp devact.cpp actorcensus.cpp bodypool.cpp spawnfront.cpp spawnwire.cpp trapwants.cpp spawnreg.cpp bossfront.cpp bossplace.cpp bossapi.cpp $(SPAWNERS_PARTS) multiboss.cpp enemy_poses.cpp enemies.cpp unitcensus.cpp discovery.cpp ../core/core.cpp $(CODEPATCH_LIB)
build/modfeat.dll: $(MODFEAT_SRC) | build
	$(MINGW) $(MODFEAT_WINFLAGS) $(if $(MODFEAT_BUILD),'-DMODFEAT_BUILD="$(MODFEAT_BUILD)"') -shared $(MODFEAT_SRC) -o $@ -lbcrypt
# Game-free tests: the resident core (hotload_test.cpp, its mutants), then the host loading, reloading and unloading
# test builds of the module for real (hotload_host_test.cpp): with dlopen here, and as Windows DLLs through
# LoadLibrary/FreeLibrary when this runs in WSL with Windows interop (skipped elsewhere).
HOTLOAD_SRC = hotload_test.cpp hotload.cpp
HOTLOAD_HOST_SRC = hotload_host_test.cpp hotload_host.cpp hotload.cpp codepatch.cpp
HOTLOAD_MUTANTS = HOTLOAD_NAME_ANY HOTLOAD_OVERLAP HOTLOAD_EXPECT_IGNORED HOTLOAD_RESTORE_BLIND HOTLOAD_NO_RESTORE HOTLOAD_NO_REFSCAN HOTLOAD_SCHEMA_ANY HOTLOAD_DETACH_SKIPPED HOTLOAD_UNLOAD_UNVERIFIED HOTLOAD_REENTRANT HOTLOAD_STAGE_AFTER_DETACH HOTLOAD_DATA_UNBOUNDED
MODFEAT_SO = $(CXX) $(MODFEAT_FLAGS) -fPIC -fno-gnu-unique -shared -DMODFEAT_TEST
MODFEAT_TEST_DLL = $(MINGW) $(MODFEAT_WINFLAGS) -shared -DMODFEAT_TEST
build/hotload-test: $(HOTLOAD_SRC) hotload.h hotload_name.h | build
	$(CXX) $(FLAGS) $(HOTLOAD_SRC) -o $@
build/modfeat-test-a.so: $(MODFEAT_SRC) | build
	$(MODFEAT_SO) '-DMODFEAT_BUILD="A"' $(MODFEAT_SRC) -o $@
build/modfeat-test-b.so: $(MODFEAT_SRC) | build
	$(MODFEAT_SO) '-DMODFEAT_BUILD="B"' $(MODFEAT_SRC) -o $@
build/modfeat-test-badabi.so: $(MODFEAT_SRC) | build
	$(MODFEAT_SO) -DMODFEAT_TEST_BAD_ABI $(MODFEAT_SRC) -o $@
build/modfeat-test-noattach.so: $(MODFEAT_SRC) | build
	$(MODFEAT_SO) -DMODFEAT_TEST_NOATTACH $(MODFEAT_SRC) -o $@
build/modfeat-test-a.dll: $(MODFEAT_SRC) | build
	$(MODFEAT_TEST_DLL) '-DMODFEAT_BUILD="A"' $(MODFEAT_SRC) -o $@ -lbcrypt
build/modfeat-test-b.dll: $(MODFEAT_SRC) | build
	$(MODFEAT_TEST_DLL) '-DMODFEAT_BUILD="B"' $(MODFEAT_SRC) -o $@ -lbcrypt
build/modfeat-test-badabi.dll: $(MODFEAT_SRC) | build
	$(MODFEAT_TEST_DLL) -DMODFEAT_TEST_BAD_ABI $(MODFEAT_SRC) -o $@ -lbcrypt
build/modfeat-test-noattach.dll: $(MODFEAT_SRC) | build
	$(MODFEAT_TEST_DLL) -DMODFEAT_TEST_NOATTACH $(MODFEAT_SRC) -o $@ -lbcrypt
build/hotload-host-test: $(HOTLOAD_HOST_SRC) hotload.h hotload_host.h hotload_name.h modfeat_abi.h | build
	$(CXX) $(FLAGS) $(HOTLOAD_HOST_SRC) -o $@ -ldl
build/hotload-host-test.exe: $(HOTLOAD_HOST_SRC) hotload.h hotload_host.h hotload_name.h modfeat_abi.h | build
	$(MINGW) $(WINFLAGS) $(HOTLOAD_HOST_SRC) -o $@
HOTLOAD_SO = build/modfeat-test-a.so build/modfeat-test-b.so build/modfeat-test-badabi.so build/modfeat-test-noattach.so
HOTLOAD_DLL = build/modfeat-test-a.dll build/modfeat-test-b.dll build/modfeat-test-badabi.dll build/modfeat-test-noattach.dll
.PHONY: hotload-test hotload-windows-test
# The spawn registry held by the module across real reloads (hotload_spawn_test.cpp), and a module build that does not
# park the registry when it goes (MUTANT_MODFEAT_REGISTRY_NOT_PARKED: the test must fail on it).
HOTLOAD_SPAWN_SRC = hotload_spawn_test.cpp hotload_host.cpp hotload.cpp codepatch.cpp spawnfront.cpp spawnwire.cpp trapwants.cpp spawnreg.cpp bossfront.cpp bossplace.cpp bossapi.cpp $(SPAWNERS_PARTS) multiboss.cpp enemy_poses.cpp enemies.cpp discovery.cpp ../core/core.cpp bodypool.cpp
HOTLOAD_SPAWN_MUTANTS = HOTLOAD_NO_TAKEBACK SPAWNFRONT_STALE SPAWNFRONT_LEND_NOTHING BOSSFRONT_STALE BOSSFRONT_LEND_NOTHING
build/hotload-spawn-test: $(HOTLOAD_SPAWN_SRC) | build
	$(CXX) $(FLAGS) $(HOTLOAD_SPAWN_SRC) -o $@ -ldl
build/hotload-spawn-test.exe: $(HOTLOAD_SPAWN_SRC) | build
	$(MINGW) $(WINFLAGS) $(HOTLOAD_SPAWN_SRC) -o $@ -lbcrypt
NOTPARKED = build/mutant-modfeat-notparked
$(NOTPARKED)/modfeat-test-a.so $(NOTPARKED)/modfeat-test-b.so $(NOTPARKED)/modfeat-test-noattach.so: $(MODFEAT_SRC) | build
	mkdir -p $(NOTPARKED)
	$(MODFEAT_SO) -DMUTANT_MODFEAT_REGISTRY_NOT_PARKED $(if $(findstring noattach,$@),-DMODFEAT_TEST_NOATTACH,'-DMODFEAT_BUILD="$(if $(findstring -a.so,$@),A,B)"') $(MODFEAT_SRC) -o $@
# The module's own address mapping (modfeat.cpp placeOf): a module that adds a typed RVA to the load address raw, and one that
# accepts a place the build does not have; the host test must fail on each (only module a is rebuilt, the rest are copied).
HOTLOAD_HOST_MUTANTS = HOTLOAD_KEEP_STAGED HOTLOAD_ZERO_BASE HOTLOAD_BUILD_STEAM
MODFEAT_MAP_MUTANTS = RAW_RVA UNMAPPED_OK
build/mutant-modfeat-RAW_RVA/modfeat-test-a.so build/mutant-modfeat-UNMAPPED_OK/modfeat-test-a.so: $(MODFEAT_SRC) | build
	mkdir -p $(@D)
	$(MODFEAT_SO) -DMUTANT_MODFEAT_$(patsubst build/mutant-modfeat-%/modfeat-test-a.so,%,$@) '-DMODFEAT_BUILD="A"' $(MODFEAT_SRC) -o $@
hotload-test: build/hotload-test build/hotload-host-test $(HOTLOAD_SO) build/mutant-modfeat-RAW_RVA/modfeat-test-a.so build/mutant-modfeat-UNMAPPED_OK/modfeat-test-a.so build/modfeat.dll build/hotload-spawn-test $(NOTPARKED)/modfeat-test-a.so $(NOTPARKED)/modfeat-test-b.so $(NOTPARKED)/modfeat-test-noattach.so
	./build/hotload-test
	python3 -B mutants.py --sources "$(HOTLOAD_SRC)" --prefix build/mutant-hotload- $(HOTLOAD_MUTANTS) && echo KILLED $(words $(HOTLOAD_MUTANTS)) hotload mutants
	./build/hotload-host-test build/hotload-host build .so > build/hotload-host.log || { tail -20 build/hotload-host.log; exit 1; }
	tail -1 build/hotload-host.log
	python3 -B mutants.py --sources "$(HOTLOAD_HOST_SRC)" --args "build/hotload-host-mutant build .so" --prefix build/mutant-hotload-host- $(HOTLOAD_HOST_MUTANTS) && echo KILLED $(words $(HOTLOAD_HOST_MUTANTS)) hotload host mutants
	@for m in $(MODFEAT_MAP_MUTANTS); do d=build/mutant-modfeat-$$m; for n in b badabi noattach; do cp build/modfeat-test-$$n.so $$d/; done; \
	  if ./build/hotload-host-test build/hotload-host-$$m $$d .so > build/hotload-host-$$m.log 2>&1; then echo "SURVIVED MUTANT_MODFEAT_$$m"; exit 1; fi; echo "KILLED MUTANT_MODFEAT_$$m"; done
	./build/hotload-spawn-test build/hotload-spawn build .so > build/hotload-spawn.log || { tail -20 build/hotload-spawn.log; exit 1; }
	tail -1 build/hotload-spawn.log
	python3 -B mutants.py --sources "$(HOTLOAD_SPAWN_SRC)" --args "build/hotload-spawn-mutant build .so" --prefix build/mutant-hotload-spawn- $(HOTLOAD_SPAWN_MUTANTS) && echo KILLED $(words $(HOTLOAD_SPAWN_MUTANTS)) hotload spawn mutants
	@if ./build/hotload-spawn-test build/hotload-spawn-notparked $(NOTPARKED) .so > build/hotload-spawn-notparked.log 2>&1; then echo "SURVIVED MUTANT_MODFEAT_REGISTRY_NOT_PARKED"; exit 1; fi; echo KILLED MUTANT_MODFEAT_REGISTRY_NOT_PARKED
	$(MAKE) hotload-windows-test
hotload-windows-test: build/hotload-host-test.exe build/hotload-spawn-test.exe $(HOTLOAD_DLL)
	@if [ -x /mnt/c/Windows/System32/cmd.exe ]; then \
	  ./build/hotload-host-test.exe "$$(wslpath -w "$(CURDIR)/build/hotload-host-win")" "$$(wslpath -w "$(CURDIR)/build")" .dll > build/hotload-host-win.log 2>&1 || { tail -20 build/hotload-host-win.log; exit 1; }; \
	  echo "windows: $$(tail -1 build/hotload-host-win.log)"; \
	  ./build/hotload-spawn-test.exe "$$(wslpath -w "$(CURDIR)/build/hotload-spawn-win")" "$$(wslpath -w "$(CURDIR)/build")" .dll > build/hotload-spawn-win.log 2>&1 || { tail -20 build/hotload-spawn-win.log; exit 1; }; \
	  echo "windows: $$(tail -1 build/hotload-spawn-win.log)"; \
	else echo "SKIP hotload windows host test: no Windows interop"; fi
test: hotload-test
# Code and slot patches (codepatch.h): store forms, jump encoder, groups all or none, restore, the arena; the Windows
# backend on this process's own pages through interop; the audit that keeps page protection in codepatch.cpp.
CODEPATCH_SRC = codepatch_test.cpp $(CODEPATCH_LIB) discovery.cpp
CODEPATCH_MUTANTS = CODEPATCH_NEVER_ATOMIC CODEPATCH_REACH_UNCHECKED CODEPATCH_NO_ROLLBACK CODEPATCH_ALIGN_UNCHECKED CODEPATCH_ARENA_UNALIGNED CODEPATCH_RESTORE_ANY
build/codepatch-test: $(CODEPATCH_SRC) codepatch.h codepins.h discovery.h hotload.h | build
	$(CXX) $(FLAGS) $(CODEPATCH_SRC) -o $@
CODEPATCH_MUTANTS += CODEPATCH_COPY_UNGUARDED CODEPATCH_UNPATCH_FOREIGN CODEPINS_OWN_PATCH
build/codepatch-win-test.exe: codepatch_win_test.cpp codepatch.cpp hotload.cpp codepatch.h hotload.h | build
	$(MINGW) $(WINFLAGS) codepatch_win_test.cpp codepatch.cpp hotload.cpp -o $@
.PHONY: codepatch-test
codepatch-test: build/codepatch-test build/codepatch-win-test.exe
	./build/codepatch-test
	python3 -B mutants.py --sources "$(CODEPATCH_SRC)" --prefix build/mutant-codepatch- $(CODEPATCH_MUTANTS) && echo KILLED $(words $(CODEPATCH_MUTANTS)) code patch mutants
	@if [ -x /mnt/c/Windows/System32/cmd.exe ]; then ./build/codepatch-win-test.exe; else echo "SKIP codepatch windows test: no Windows interop"; fi
	python3 -B codepatch_audit.py
	python3 -B -m unittest -q test_codepatch_audit
test: codepatch-test
# The spawn registry across a reload, in one process (spawnfront_test.cpp): its wire form, and a registry lent to a module
# and reloaded every few steps behaving step for step like the resident's own.
SPAWNFRONT_SRC = spawnfront_test.cpp spawnfront.cpp spawnwire.cpp trapwants.cpp spawnreg.cpp
SPAWNFRONT_MUTANTS = SPAWNWIRE_TIMES_LOST SPAWNFRONT_STALE SPAWNFRONT_LEND_NOTHING TRAPWANTS_ANY_STATE
build/spawnfront-test: $(SPAWNFRONT_SRC) spawnfront.h spawnwire.h trapwants.h spawnreg.h spawnkinds.h trapopts.h assets.h modfeat_abi.h | build
	$(CXX) $(FLAGS) $(SPAWNFRONT_SRC) -o $@
.PHONY: spawnfront-test
spawnfront-test: build/spawnfront-test
	./build/spawnfront-test
	python3 -B mutants.py --sources "$(SPAWNFRONT_SRC)" --prefix build/mutant-spawnfront- $(SPAWNFRONT_MUTANTS) && echo KILLED $(words $(SPAWNFRONT_MUTANTS)) spawn front mutants
test: spawnfront-test
# The catcher bosses' Director across a reload (bossfront_test.cpp): its wire form, a Director lent to a module and
# reloaded every few steps, and a module holding the registry and the Director together, step for step like the resident.
BOSSFRONT_SRC = bossfront_test.cpp bossfront.cpp bossplace.cpp bossapi.cpp $(SPAWNERS_PARTS) multiboss.cpp spawnfront.cpp spawnwire.cpp trapwants.cpp spawnreg.cpp discovery.cpp ../core/core.cpp bodypool.cpp
BOSSFRONT_MUTANTS = BOSSFRONT_ASKED_LOST BOSSFRONT_STALE BOSSFRONT_LEND_NOTHING BOSSPLACE_DIVE_IGNORED
build/bossfront-test: $(BOSSFRONT_SRC) bossfront.h bossplace.h bossapi.h spawnfront.h spawnwire.h trapwants.h spawnreg.h spawnkinds.h trapopts.h assets.h modfeat_abi.h | build
	$(CXX) $(FLAGS) $(BOSSFRONT_SRC) -o $@
.PHONY: bossfront-test
bossfront-test: build/bossfront-test
	./build/bossfront-test
	python3 -B mutants.py --sources "$(BOSSFRONT_SRC)" --prefix build/mutant-bossfront- $(BOSSFRONT_MUTANTS) && echo KILLED $(words $(BOSSFRONT_MUTANTS)) boss front mutants
test: bossfront-test
build/mod_probe.exe: mod_probe.cpp mod.h timing.h | build
	$(MINGW) $(WINFLAGS) $< -o $@ -lwinmm
build/mod.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -fPIC -shared $(SRC) -o $@
build/mod_probe: mod_probe.cpp mod.h timing.h | build
	$(CXX) $(FLAGS) $< -o $@ -ldl
build/fake.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -fPIC -shared $(SRC) -o $@
build/fake-others-undressed.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_OTHERS_UNDRESSED -fPIC -shared $(SRC) -o $@
# F2 in group play kept to the player's own log (test_bugmark_group.py must fail on it).
build/fake-mark-group.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_MARK_GROUP -fPIC -shared $(SRC) -o $@
# A gesture requested during a game event (test_gestures.py must fail on it).
build/fake-gestures-event.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_GESTURES_EVENT -fPIC -shared $(SRC) -o $@
# The achievements rule that ignores a test copy (test_achievements_group.py must fail on it).
build/fake-achievements-testcopy.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_ACH_TESTCOPY_IGNORED -fPIC -shared $(SRC) -o $@
# Route challenges fed in the game's axes instead of the presence axes (test_route_world.py must fail on it).
build/fake-route-axes.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_ROUTE_AXES -fPIC -shared $(SRC) -o $@
# K at the start of a challenge asks for no start together (test_route_together.py must fail on it).
build/fake-route-together.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_ROUTE_TOGETHER -fPIC -shared $(SRC) -o $@
# Signs at once read without the notice token (test_signs_group.py must fail on it).
build/fake-signs-token.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_SIGNS_TOKEN -fPIC -shared $(SRC) -o $@
# B in group play sends nothing (test_pings_group.py must fail on it).
build/fake-pings-group.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_PINGS_GROUP -fPIC -shared $(SRC) -o $@
# The others' presence flags never looked at in group play (test_signals_group.py must fail on it).
build/fake-signals-group.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_SIGNALS_GROUP -fPIC -shared $(SRC) -o $@
# A load onto another player's vehicle counted without reading the record back (test_vehicleload_group.py must fail on it).
build/fake-vehicleload-group.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_VEHICLELOAD_GROUP -fPIC -shared $(SRC) -o $@
# H beside a vehicle gives a ledger case to the nearest player instead of loading it (test_vehicleload_group.py must fail on it).
build/fake-vehicleload-precedence.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_VEHICLELOAD_PRECEDENCE -fPIC -shared $(SRC) -o $@
# H in group play never takes the item out of the giver's load (test_handover_group.py must fail on it).
build/fake-handover-group.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_HANDOVER_GROUP -fPIC -shared $(SRC) -o $@
# The group story state is published once and never again; this game's own announcement counted twice (test_story_state_group.py must fail on each).
STORYSTATE_FAKES = build/fake-storystate-frozen.so build/fake-storystate-own-twice.so build/fake-storystate-order-as-player.so build/fake-storystate-no-by-name.so
build/fake-storystate-frozen.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_STORYSTATE_FROZEN -fPIC -shared $(SRC) -o $@
build/fake-storystate-own-twice.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_STORYSTATE_OWN_TWICE -fPIC -shared $(SRC) -o $@
build/fake-storystate-order-as-player.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_STORYSTATE_ORDER_AS_PLAYER -fPIC -shared $(SRC) -o $@
build/fake-storystate-no-by-name.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_STORYSTATE_NO_BY_NAME -fPIC -shared $(SRC) -o $@
# The group story display (test_storypanel_group.py must fail on each): text set at every HUD update, hidden rows never hidden, the
# panel shown in a cutscene, the strip shown under the held panel, the hand-in card drawn with no terminal menu.
STORYPANEL_FAKES = $(addprefix build/fake-storypanel-,diff.so hide.so facts.so strip-held.so cards.so)
build/fake-storypanel-diff.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_HUDTEXT_DIFF -fPIC -shared $(SRC) -o $@
build/fake-storypanel-hide.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_HUDTEXT_HIDE -fPIC -shared $(SRC) -o $@
build/fake-storypanel-facts.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_STORYPANEL_FACTS -fPIC -shared $(SRC) -o $@
build/fake-storypanel-strip-held.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_STORYPANEL_STRIP_HELD -fPIC -shared $(SRC) -o $@
build/fake-storypanel-cards.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_STORYCARDS_SHOWN -fPIC -shared $(SRC) -o $@
# The case ledger's Delete actions dropped: the loser's and the giver's copies stay (test_cases_group.py must fail on it).
build/fake-cases-no-delete.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_CASES_WIRE_NO_DELETE -fPIC -shared $(SRC) -o $@
# The case ledger's Move actions dropped: a pushed copy stays where it was pushed (test_cases_group.py must fail on it).
build/fake-cases-no-move.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_CASES_WIRE_NO_MOVE -fPIC -shared $(SRC) -o $@
# The case ledger reserves a crate on approach again: a porter standing at it blocks the other (test_cases_group.py near must fail on it).
build/fake-cases-reserve-near.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_CASELEDGER_RESERVE_NEAR -fPIC -shared $(SRC) -o $@
# The case ledger never writes the received condition or the initial material amount into the new record.
build/fake-cases-no-life.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_CASES_WIRE_NO_LIFE -fPIC -shared $(SRC) -o $@
build/fake-cases-no-amount.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_CASES_WIRE_NO_AMOUNT -fPIC -shared $(SRC) -o $@
# The case ledger's hand-over never sends the give (H on a ledger case does nothing; test_cases_group.py must fail on it).
build/fake-cases-no-give.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_CASES_WIRE_NO_GIVE -fPIC -shared $(SRC) -o $@
# The case ledger is never told the game made a carried case lost cargo (it says gone; test_cases_group.py must fail on it).
build/fake-cases-no-lose.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_CASES_WIRE_NO_LOSE -fPIC -shared $(SRC) -o $@
# A voidout of another player's crater (queued by the mod), any far crater, or no crater read at all (test_cases_group.py lose_voidout must fail on each).
build/fake-cases-voidout-remote.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_VOIDOUTLOST_REMOTE_COUNTS -fPIC -shared $(SRC) -o $@
build/fake-cases-voidout-far.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_VOIDOUTLOST_FAR -fPIC -shared $(SRC) -o $@
build/fake-cases-voidout-off.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_CASES_VOIDOUT_OFF -fPIC -shared $(SRC) -o $@
# The case ledger's Arrive actions dropped: the group's delivered unit never shows at the other porter's destination (test_cases_group.py must fail on it).
build/fake-cases-no-arrive.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_CASES_WIRE_NO_ARRIVE -fPIC -shared $(SRC) -o $@
# A heard poke does not make the courier read the feed (test_cases_group.py poke must fail on it).
build/fake-cases-poke-ignored.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_CASES_POKE_IGNORED -fPIC -shared $(SRC) -o $@
# A 200 answer sends no poke (test_cases_group.py poke must fail on it).
build/fake-cases-poke-not-sent.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_CASES_POKE_NOT_SENT -fPIC -shared $(SRC) -o $@
# A worn copy on the ground is written back up to the ledger's condition (test_cases_group.py must fail on it).
build/fake-cases-ground-life-up.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_CASELEDGER_GROUND_LIFE_UP -fPIC -shared $(SRC) -o $@
# Generated lost cargo never shared (the core's world matching switched off: test_cases_group.py world must fail on it).
build/fake-cases-world-off.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_CASELEDGER_WORLD_OFF -fPIC -shared $(SRC) -o $@
build/fake-cases-map-no-tag.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_CASES_MAP_NO_TAG -fPIC -shared $(SRC) -o $@
# An untouched generated item is sent to the ledger as if taken (test_cases_group.py world must fail on it).
build/fake-cases-world-untouched-sent.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_CASELEDGER_WORLD_UNTOUCHED_SENT -fPIC -shared $(SRC) -o $@
build/fake-cases-truck-porter.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_CASELEDGER_TRUCK_PORTER -fPIC -shared $(SRC) -o $@
# Blood given in group play costs the helper nothing (test_rescue_group.py must fail on it).
build/fake-rescue-group.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_RESCUE_GROUP -fPIC -shared $(SRC) -o $@
# A nearby helper's struggle assist acknowledges without changing progress.
build/fake-pull-free-group.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_PULL_FREE_GROUP -fPIC -shared $(SRC) -o $@
# Map markers shared: the partner path's fingerprinted pin is sent as the player's own (test_group_markers.py must fail on it).
build/fake-groupmarkers-stamped.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_GROUPMARKERS_STAMPED -fPIC -shared $(SRC) -o $@
# This porter's Odradek scan never sent in group play (test_scan_group.py must fail on it).
build/fake-scan-group.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_SCAN_GROUP -fPIC -shared $(SRC) -o $@
# A delivery made together never said to the server (test_together_group.py must fail on it).
build/fake-together-group.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_TOGETHER_GROUP -fPIC -shared $(SRC) -o $@
# The player list never given the players near (test_roster_group.py must fail on it).
build/fake-roster-group.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_ROSTER_GROUP -fPIC -shared $(SRC) -o $@
# No carry message is ever answered in group play (test_carry_group.py must fail on it).
build/fake-carry-group.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_CARRY_GROUP -fPIC -shared $(SRC) -o $@
# H shared with the hand-over always goes to the hand-over: a down player is never carried (test_carry_group.py route must fail on it).
build/fake-carry-route.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_CARRY_KEY_ROUTE -fPIC -shared $(SRC) -o $@
# Every player looked up as the roster's first: a ping drawn in another player's colour (test_colours_group.py must fail on it).
build/fake-colours-lookup.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_COLOURS_LOOKUP -fPIC -shared $(SRC) -o $@
# Strand notices with one protection taken out (test_strand_notices.py): told again for every answer, lines only in test
# mode, and reads by a game whose config does not ask for them.
build/fake-strand-once.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_STRAND_ONCE -fPIC -shared $(SRC) -o $@
build/fake-strand-gate.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_STRAND_GATE -fPIC -shared $(SRC) -o $@
build/fake-strand-off.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_STRAND_OFF -fPIC -shared $(SRC) -o $@
# Lost cargo notices (test_lostcargo.py): what was delivered before the game ran told as well.
build/fake-lost-first.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_LOSTCARGO_FIRST -fPIC -shared $(SRC) -o $@
# offer_strand without strand_notices: the token's reads tell the player nothing (the mutant tells their lines).
build/fake-offer-lines.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_OFFER_LINES -fPIC -shared $(SRC) -o $@
# Fights with visitors with one protection taken out (test_fights.py): a visitor that announces the fight it shows, the
# shown fight ended with a cleared sphere when the owner goes, and join_fights / host_fights ignored.
build/fake-fight-visitor-hosts.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_FIGHT_VISITOR_HOSTS -fPIC -shared $(SRC) -o $@
build/fake-fight-gone-clears.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_FIGHT_GONE_CLEARS -fPIC -shared $(SRC) -o $@
build/fake-fight-settings.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_FIGHT_SETTINGS -fPIC -shared $(SRC) -o $@
# The shown fight left running in the visitor's game when the visit ends without a clear.
build/fake-fight-copy-stays.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_FIGHT_COPY_STAYS -fPIC -shared $(SRC) -o $@
FIGHT_FAKES = build/fake-fight-visitor-hosts.so build/fake-fight-gone-clears.so build/fake-fight-copy-stays.so build/fake-fight-settings.so
# Story bosses together with one protection taken out (test_storyboss_group.py): group_bosses ignored, unknown boss
# type allowed, and mirrored health echoed back as local damage.
build/fake-storyboss-settings.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_STORYBOSS_SETTINGS -fPIC -shared $(SRC) -o $@
build/fake-storyboss-unknown.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_STORYBOSS_UNKNOWN_ALLOW -fPIC -shared $(SRC) -o $@
build/fake-storyboss-echo.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_STORYBOSS_ECHO -fPIC -shared $(SRC) -o $@
STORYBOSS_FAKES = build/fake-storyboss-settings.so build/fake-storyboss-unknown.so build/fake-storyboss-echo.so
# Test mode with one protection taken out (test_testmode.py): the gauges written in a game event, and no 5 s between sets.
build/fake-testmode-event.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_TESTMODE_EVENT -fPIC -shared $(SRC) -o $@
build/fake-testmode-rate.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_TESTMODE_RATE -fPIC -shared $(SRC) -o $@
build/fake-testmode-menu.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_TESTMODE_MENU_IGNORED -fPIC -shared $(SRC) -o $@
build/fake-serverinfo-base.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_SERVERINFO_BASE -fPIC -shared $(SRC) -o $@
build/fake-chat-keys.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_CHAT_KEYS -fPIC -shared $(SRC) -o $@
build/fake-quickchat.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_QUICKCHAT_SIGNAL -fPIC -shared $(SRC) -o $@
TESTMODE_FAKES = build/fake-testmode-event.so build/fake-testmode-rate.so build/fake-testmode-menu.so build/fake-serverinfo-base.so build/fake-chat-keys.so build/fake-quickchat.so
# A failing feature costs that feature only (test_feature_faults.py must fail on each): its exception left to end the
# tick, and a mod log write that throws.
build/fake-feature-uncontained.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_FEATURE_UNCONTAINED -fPIC -shared $(SRC) -o $@
build/fake-log-throws.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_LOG_THROWS -fPIC -shared $(SRC) -o $@
feature-faults-test: build/fake.so build/fake-feature-uncontained.so build/fake-log-throws.so
	python3 -B test_feature_faults.py
.PHONY: feature-faults-test
test: feature-faults-test
# A part whose game functions do not match the build goes off alone, the core still refuses (test_feature_off.py must fail on each).
FEATUREOFF_FAKES = build/fake-featureoff-no-core.so build/fake-featureoff-rows-run.so build/fake-featureoff-refuse-all.so
build/fake-featureoff-no-core.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_FEATUREOFF_NO_CORE -fPIC -shared $(SRC) -o $@
build/fake-featureoff-rows-run.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_FEATUREOFF_ROWS_RUN -fPIC -shared $(SRC) -o $@
build/fake-featureoff-refuse-all.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_FEATUREOFF_REFUSE_ALL -fPIC -shared $(SRC) -o $@
feature-off-test: build/fake.so $(FEATUREOFF_FAKES)
	python3 -B test_feature_off.py
.PHONY: feature-off-test
test: feature-off-test
# Every tick the Runtime declares is called from the tick table or another runtime part (a tick written but never added is a dead feature).
tick-calls-test:
	python3 -B test_tick_calls.py
.PHONY: tick-calls-test
test: tick-calls-test
# The mod log file (modlog.h): no disk flush per line, lines readable at once, lost lines counted and said; also built for
# Windows and run through WSL interop when there is one.
MODLOG_MUTANTS = MODLOG_FLUSH_EACH MODLOG_SILENT_LOSS
build/modlog-test: modlog_test.cpp modlog.h | build
	$(CXX) $(FLAGS) modlog_test.cpp -o $@
build/modlog-test.exe: modlog_test.cpp modlog.h | build
	$(MINGW) $(WINFLAGS) modlog_test.cpp -o $@
modlog-test: build/modlog-test
	./build/modlog-test
	python3 -B mutants.py --sources "modlog_test.cpp" --prefix build/mutant-modlog- $(MODLOG_MUTANTS) && echo KILLED $(words $(MODLOG_MUTANTS)) mod log mutants
ifeq ($(SKIP_WINDOWS_TESTS),1)
	@echo "modlog-test (Windows): skipped (SKIP_WINDOWS_TESTS=1)"
else
	$(MAKE) build/modlog-test.exe
	@./build/modlog-test.exe >/dev/null 2>&1; code=$$?; if test $$code -eq 126 -o $$code -eq 127; then echo "modlog-test (Windows): no Windows interop, built only"; exit 0; fi; ./build/modlog-test.exe
endif
.PHONY: modlog-test
test: modlog-test
# The fault-safe direct copy of game memory (safecopy.h, discovery.cpp's reader) and the Sampler's reads without heap; on
# Windows also the host reader over memory freed after its region was checked. The Windows mutants run only with interop.
SAFECOPY_SRC = safecopy_test.cpp discovery.cpp
SAFECOPY_MUTANTS = SAFECOPY_UNHANDLED SAMPLER_HEAP
SAFECOPY_WIN_MUTANTS = SAFECOPY_UNHANDLED SAFECOPY_GUARD_LOST
build/safecopy-test: $(SAFECOPY_SRC) safecopy.h safecopy.inc discovery.h | build
	$(CXX) $(FLAGS) $(SAFECOPY_SRC) -o $@
build/safecopy-test.exe: $(SAFECOPY_SRC) safecopy.h safecopy.inc discovery.h | build
	$(MINGW) $(WINTESTFLAGS) $(SAFECOPY_SRC) -o $@ -lbcrypt
safecopy-test: build/safecopy-test
	./build/safecopy-test
	python3 -B mutants.py --sources "$(SAFECOPY_SRC)" --prefix build/mutant-safecopy- $(SAFECOPY_MUTANTS) && echo KILLED $(words $(SAFECOPY_MUTANTS)) safe copy mutants
ifeq ($(SKIP_WINDOWS_TESTS),1)
	@echo "safecopy-test (Windows): skipped (SKIP_WINDOWS_TESTS=1)"
else
	$(MAKE) build/safecopy-test.exe
	@./build/safecopy-test.exe >/dev/null 2>&1; code=$$?; if test $$code -eq 126 -o $$code -eq 127; then echo "safecopy-test (Windows): no Windows interop, built only"; exit 0; fi; ./build/safecopy-test.exe
	@if ./build/safecopy-test.exe >/dev/null 2>&1; then for m in $(SAFECOPY_WIN_MUTANTS); do $(MINGW) $(WINTESTFLAGS) -DMUTANT_$$m $(SAFECOPY_SRC) -o build/mutant-safecopy-$$m.exe -lbcrypt || exit 1; \
	  if ./build/mutant-safecopy-$$m.exe >/dev/null 2>&1; then echo "SURVIVED $$m (Windows)"; exit 1; fi; done; echo "KILLED $(words $(SAFECOPY_WIN_MUTANTS)) safe copy mutants (Windows)"; fi
endif
.PHONY: safecopy-test
test: safecopy-test
# The image of a mapped build (image.h, builds.h; docs/design/epic.md): the run map, the known builds, moved rel32s in
# code pins, the game-thread stack and the proxy's host table.
IMAGE_SRC = image_test.cpp discovery.cpp
IMAGE_MUTANTS = DISPATCH_STACK_INVERSE IMAGE_NO_MAP IMAGE_NO_RANGE_END DISCOVERY_PINNED_SIGNATURES IMAGE_INVERSE_IDENTITY IMAGE_BUILD_PINNED_ORDER IMAGE_LOADED_NO_MAP BUILDS_ANY CODEPINS_ANY_DISPLACEMENT DISPATCH_HOST_STEAM_ONLY CODEHASH_ALL_SECTIONS
build/image-test: $(IMAGE_SRC) image.h builds.h buildmap_epic.h buildmap_xbox.h codehash.h codepins.h game_thread.h discovery.h discovery_signatures.h | build
	$(CXX) $(FLAGS) $(IMAGE_SRC) -o $@
image-test: build/image-test
	./build/image-test
	python3 -B mutants.py --sources "$(IMAGE_SRC)" --prefix build/mutant-image- $(IMAGE_MUTANTS) && echo KILLED $(words $(IMAGE_MUTANTS)) image mutants
.PHONY: image-test
test: image-test
# Pinned code addresses checked by their bytes (codepins.h) over fake memory.
CODEPINS_SRC = codepins_test.cpp discovery.cpp
CODEPINS_MUTANTS = CODEPINS_IGNORE_BYTES CODEPINS_EVERY_CALL CODEPINS_HELPER_ANY CODEPINS_TARGET_PLAIN_SUM CODEPINS_ANY_DISPLACEMENT CODEPINS_PARTIAL_ANY CODEPINS_IGNORE_BUILD_BYTES CODEPINS_ABSENT_USED IMAGE_ONLY_ANY_BUILD
build/codepins-test: $(CODEPINS_SRC) codepins.h discovery.h image.h | build
	$(CXX) $(FLAGS) $(CODEPINS_SRC) -o $@
codepins-test: build/codepins-test
	./build/codepins-test
	python3 -B mutants.py --sources "$(CODEPINS_SRC)" --prefix build/mutant-codepins- $(CODEPINS_MUTANTS) && echo KILLED $(words $(CODEPINS_MUTANTS)) code pin mutants
.PHONY: codepins-test
test: codepins-test
# Materials and repairs with the others' totals added instead of topped up (test_supply_group.py must fail on it).
build/fake-supply-adds.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_GROUPSUPPLY_ADDS -fPIC -shared $(SRC) -o $@
# Other players' vehicles (test_vehicles_group.py must fail on each): the rider never given the game's riding pose, and
# the others' vehicles not solid for a porter on foot.
build/fake-rider-stands.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_RIDER_STANDS -fPIC -shared $(SRC) -o $@
build/fake-vehicles-ghosts.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_OTHERS_VEHICLES_GHOSTS -fPIC -shared $(SRC) -o $@
build/fake-save-off-ignored.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_SAVE_OFF_IGNORED -fPIC -shared $(SRC) -o $@
build/fake-ridecam-never.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_RIDECAM_NEVER -fPIC -shared $(SRC) -o $@
build/fake-collision-never.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_COLLISION_NEVER -fPIC -shared $(SRC) -o $@
build/fake-setdown-lifted.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_SETDOWN_LIFTED -fPIC -shared $(SRC) -o $@
build/fake-riders-one-place.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_PASSENGER_SEAT_SHARED -fPIC -shared $(SRC) -o $@
build/fake-seat-stays-shared.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_SEAT_STAYS_SHARED -fPIC -shared $(SRC) -o $@
build/fake-rider-rests.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_PASSENGER_RISE_NEVER -fPIC -shared $(SRC) -o $@
VEHICLE_FAKES = build/fake-rider-rests.so build/fake-riders-one-place.so build/fake-seat-stays-shared.so build/fake-rider-stands.so build/fake-setdown-lifted.so build/fake-vehicles-ghosts.so build/fake-save-off-ignored.so build/fake-ridecam-never.so build/fake-collision-never.so build/fake-pause-flag.so
# Driven followers (test_drivefollow_group.py must fail on each): no body probe after spawn, dropping valid heard inputs
# before Follower::push, and keeping a mismatched-kind ydrive copy instead of removing it.
build/fake-drive-no-body-probe.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_DRIVE_NO_BODY_PROBE -fPIC -shared $(SRC) -o $@
build/fake-drive-drop-inputs.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_DRIVE_DROP_INPUTS -fPIC -shared $(SRC) -o $@
build/fake-drive-keep-mismatch.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_DRIVE_KEEP_MISMATCH -fPIC -shared $(SRC) -o $@
build/fake-drive-vitals-debug-only.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_VITALS_DEBUG_ONLY -fPIC -shared $(SRC) -o $@
# The world's MULEs with a slept copy forgotten when it is no longer followed (test_mules_world.py must fail on it).
build/fake-worldmules-forget.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_WORLDMULES_FORGET_SLEPT -fPIC -shared $(SRC) -o $@
# A returning copy refuses the still-active owner's unchanged epoch.
build/fake-worldmules-epoch.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_AUTHORITY_UNOWNED_EPOCH -fPIC -shared $(SRC) -o $@
# Timefall wear with any difference followed, not only one past the threshold (test_wear_group.py must fail on it).
build/fake-wear-threshold.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_GROUPWEAR_THRESHOLD -fPIC -shared $(SRC) -o $@
# Spectate mutants (test_spectate_group.py must fail on both): leaving the camera on a removed body, and leaving mod keys live while spectating.
build/fake-spectate-gone.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_SPECTATE_GONE -fPIC -shared $(SRC) -o $@
build/fake-spectate-keys.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_SPECTATE_KEYS -fPIC -shared $(SRC) -o $@
# Death pose and Photo Mode mutants (test_death_photo_group.py must fail on both).
build/fake-death-pose-off.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_DEATH_POSE_OFF -fPIC -shared $(SRC) -o $@
build/fake-photo-hides.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_PHOTO_HIDES -fPIC -shared $(SRC) -o $@
build/fake-pause-flag.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_PAUSE_FLAG -fPIC -shared $(SRC) -o $@
build/fake-pause-cutscene.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_PAUSE_CUTSCENE -fPIC -shared $(SRC) -o $@
# The real server (Linux build) for the broadcast fake-world test.
../world/build/openstrand-server: FORCE
	$(MAKE) -C ../world build/openstrand-server
FORCE:
build/unit: unit.cpp config.cpp providers.cpp pose.cpp discovery.cpp | build
	$(CXX) $(FLAGS) unit.cpp config.cpp providers.cpp pose.cpp discovery.cpp ../core/core.cpp -o $@
host: identity build/mod.so build/mod_probe build/unit
# Test targets that once ran only as prerequisites of the fake-world tests (each pytest-* now names its own inputs).
test: board-test footpaths-test route-test environment-test join-test vehicle-test game-thread-test discovery-test pose-test host
# The status screen (test_storypanel_group.py, property status, must fail on each): the strip left under it, a page after the last that does not close, Escape ignored, a warning without its colour.
STATUS_FAKES = $(addprefix build/fake-status-,strip.so noclose.so escape.so yellow.so)
build/fake-status-strip.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_STATUS_STRIP_SHOWN -fPIC -shared $(SRC) -o $@
build/fake-status-noclose.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_MODSTATUS_NO_CLOSE -fPIC -shared $(SRC) -o $@
build/fake-status-escape.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_MODSTATUS_ESCAPE_IGNORED -fPIC -shared $(SRC) -o $@
build/fake-status-yellow.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_MODSTATUS_NO_YELLOW -fPIC -shared $(SRC) -o $@
.PHONY: unit-test
unit-test: build/unit
	./build/unit
	@$(CXX) $(FLAGS) -DMUTANT_CONFIG_MARKER unit.cpp config.cpp providers.cpp pose.cpp discovery.cpp ../core/core.cpp -o build/unit-config-marker && if ./build/unit-config-marker >/dev/null 2>&1; then echo SURVIVED CONFIG_MARKER; exit 1; else echo KILLED MUTANT_CONFIG_MARKER; fi
	@$(CXX) $(FLAGS) -DMUTANT_CONFIG_SERVER_WORLD unit.cpp config.cpp providers.cpp pose.cpp discovery.cpp ../core/core.cpp -o build/unit-config-server-world && if ./build/unit-config-server-world >/dev/null 2>&1; then echo SURVIVED CONFIG_SERVER_WORLD; exit 1; else echo KILLED MUTANT_CONFIG_SERVER_WORLD; fi
	@$(CXX) $(FLAGS) -DMUTANT_PEER_ANY unit.cpp config.cpp providers.cpp pose.cpp discovery.cpp ../core/core.cpp -o build/unit-peer-any && if ./build/unit-peer-any >/dev/null 2>&1; then echo SURVIVED PEER_ANY; exit 1; else echo KILLED MUTANT_PEER_ANY; fi
	@$(CXX) $(FLAGS) -DMUTANT_CONFIG_BODY_METRES unit.cpp config.cpp providers.cpp pose.cpp discovery.cpp ../core/core.cpp -o build/unit-config-body-metres && if ./build/unit-config-body-metres >/dev/null 2>&1; then echo SURVIVED CONFIG_BODY_METRES; exit 1; else echo KILLED MUTANT_CONFIG_BODY_METRES; fi
	@$(CXX) $(FLAGS) -DMUTANT_CONFIG_OTHERS unit.cpp config.cpp providers.cpp pose.cpp discovery.cpp ../core/core.cpp -o build/unit-config-others && if ./build/unit-config-others >/dev/null 2>&1; then echo SURVIVED CONFIG_OTHERS; exit 1; else echo KILLED MUTANT_CONFIG_OTHERS; fi
	@$(CXX) $(FLAGS) -DMUTANT_CONFIG_RELAY_ADDRESS unit.cpp config.cpp providers.cpp pose.cpp discovery.cpp ../core/core.cpp -o build/unit-config-relay-address && if ./build/unit-config-relay-address >/dev/null 2>&1; then echo SURVIVED CONFIG_RELAY_ADDRESS; exit 1; else echo KILLED MUTANT_CONFIG_RELAY_ADDRESS; fi
	@$(CXX) $(FLAGS) -DMUTANT_CONFIG_RELAY_NEEDS unit.cpp config.cpp providers.cpp pose.cpp discovery.cpp ../core/core.cpp -o build/unit-config-relay-needs && if ./build/unit-config-relay-needs >/dev/null 2>&1; then echo SURVIVED CONFIG_RELAY_NEEDS; exit 1; else echo KILLED MUTANT_CONFIG_RELAY_NEEDS; fi
	python3 -B mutants.py --sources "unit.cpp config.cpp providers.cpp pose.cpp discovery.cpp ../core/core.cpp" --prefix build/mutant-unit- CONFIG_GROUP_MENU_KEY CONFIG_SERVICE_KEEPS CONFIG_PARTNER_SKELETON CONFIG_WORLD_CARGO_OFF CONFIG_WORLD_CARGO_ANYWHERE CONFIG_OTHERS_DEATH_POSE CONFIG_QUICK_CHAT CONFIG_GROUP_BOARD CONFIG_GROUP_CARRY CONFIG_PLAYER_COLOURS CONFIG_GROUP_VOIDOUTS CONFIG_TRAVEL CONFIG_SPECTATE CONFIG_GROUP_REPLAYS CONFIG_SERVER_ANY CONFIG_OTHERS_SHOW CONFIG_OTHERS_WEAPON CONFIG_OTHERS_LOOKS CONFIG_RELAY_MODE CONFIG_SHOW_OTHERS CONFIG_STRAND CONFIG_FIGHTS CONFIG_FIGHT_HANDOFF CONFIG_GROUP_BOSSES CONFIG_GROUP_BOSS_REPLAYS CONFIG_RECEIVED CONFIG_OFFER CONFIG_ROUTE CONFIG_TEST_KEYS CONFIG_TEST_DEFAULTS CONFIG_TEST_NEEDS CONFIG_CASE_LEDGER_OFF CONFIG_CASE_LEDGER_KILL CONFIG_CASE_LEDGER_ANYWHERE CONFIG_CASE_LEDGER_REFUSE CONFIG_STORY_CASES_DEFAULT CONFIG_OTHERS_VEHICLES CONFIG_RIDER_POSE CONFIG_VEHICLE_PUSH CONFIG_OTHERS_COLLISION CONFIG_RIDE_CAMERA CONFIG_SAVE_GUARD CONFIG_OTHERS_CARTS CONFIG_GROUP_ENEMIES CONFIG_GROUP_ENEMY_AUTHORITY CONFIG_GROUP_ENEMY_PERCEIVE CONFIG_GROUP_GAZER_AUTHORITY CONFIG_GROUP_ROADS CONFIG_GROUP_PINGS CONFIG_GESTURES CONFIG_GROUP_ZIPLINES CONFIG_PLAYER_STATS CONFIG_SOLO_PRESENCE CONFIG_BUILD_SOCIAL CONFIG_GROUP_MARKERS CONFIG_GROUP_FOOTPATHS CONFIG_GROUP_SIGNALS CONFIG_GROUP_HANDOVER CONFIG_LOST_CARGO CONFIG_GROUP_MATERIALS CONFIG_GROUP_WEAR CONFIG_GROUP_ORDERS CONFIG_STORY_CASES $(STORYCASES_CONFIG_MUTANTS) CONFIG_SIGNS CONFIG_GROUP_RESCUE CONFIG_GROUP_PULL_FREE CONFIG_HANDOVER_KEY_SHARED CONFIG_ROUTE_TOGETHER CONFIG_GROUP_LOAD CONFIG_GROUP_SCAN CONFIG_PARKED_VEHICLES CONFIG_GROUP_TOGETHER CONFIG_GROUP_ROSTER CONFIG_FAST_TIMERS CONFIG_JOBS_DEFAULT_ON CONFIG_STRANDBOX_DEFAULT_ON CONFIG_STRANDBOX_KEY_DEFAULT CONFIG_HOSTILE_DEFAULT_ON CONFIG_LAB_GODMODE CONFIG_ACHIEVEMENT_DEFAULT CONFIG_STORY_PANEL CONFIG_STORY_PANEL_KEY CONFIG_STATUS_KEY CONFIG_STORY_TIMERS CONFIG_VEHICLE_DRIVE_APPLY CONFIG_CATCH_FEED_DEFAULT CONFIG_OTHERS_HELD CONFIG_OTHERS_HELD_APPLY CONFIG_OTHERS_GEARLOOKS CONFIG_OTHERS_GEARLOOKS_APPLY CONFIG_TITLE_FLOW CONFIG_TITLE_FLOW_APPLY CONFIG_TITLE_FLOW_APPLY_DEFAULT CONFIG_STORY_FACTS_APPLY CONFIG_SUBTITLE_RELAY_APPLY CONFIG_TITLE_FLOW_NEWGAME_LAB CONFIG_THROW_PROPS_APPLY CONFIG_THROW_SEND CONFIG_TITLE_FLOW_SESSION CONFIG_GROUP_ENEMY_NATIVE_DAMAGE CONFIG_CUTSCENE_WATCH CONFIG_CUTSCENE_WATCH_RANGE CONFIG_CUTSCENE_MOVE CONFIG_HOSTILE_DAMAGE CONFIG_HOSTILE_AIM CONFIG_LOGIN_TICKET_OFF CONFIG_CHARACTER_DEFAULT CONFIG_CHARACTER_RANGE CONFIG_SELF_CHARACTER_OFF CONFIG_NATIVE_DAMAGE_DEFAULT CONFIG_CORPSE_APPLY_DEFAULT CONFIG_BAGGAGE_GATE_APPLY_DEFAULT CONFIG_WAR_SHELLS_DEFAULT CONFIG_FIGHTS_DEFAULT CONFIG_GROUP_BOSSES_DEFAULT CONFIG_HUMAN_BOSSES_DEFAULT CONFIG_TITLE_FLOW_DEFAULT CONFIG_WAR_SHELLS_DRAW_DEFAULT CONFIG_WAR_SHELLS_FREEZE_DEFAULT && echo KILLED the config mutants
test: unit-test
# Targets whose mutants nothing else reached (mutant_audit.py found them).
test: suitcolor-test cargo-test double-test retry-test ownlook-test recprobe-test
# Every mutant guard in the sources is run by `make test`, and the audit itself catches an unlisted one.
.PHONY: mutant-audit
mutant-audit:
	python3 -B mutant_audit.py
	python3 -B -m unittest -q test_mutant_audit
test: mutant-audit
# Raw game layout in the sources only goes down: name it in gamelayout.h / bt_layout.h (layout_audit.py).
.PHONY: layout-audit
layout-audit:
	python3 -B layout_audit.py
	python3 -B -m unittest -q test_layout_audit
test: layout-audit
.PHONY: all identity host test FORCE

build/vehicle-test: vehicle_test.cpp vehicle.cpp vehicle.h vehicleextra.cpp vehicleextra.h discovery.cpp fake_memory.h discovery_signatures.h localplayer.h gamelayout.h | build
	$(CXX) $(FLAGS) vehicle_test.cpp vehicle.cpp vehicleextra.cpp discovery.cpp -o $@
vehicle-test: build/vehicle-test
	./build/vehicle-test
	python3 -B test_vehicle_mutants.py
.PHONY: vehicle-test



build/discovery-test: discovery_test.cpp discovery.cpp discovery.h discovery_signatures.h localplayer.h gamelayout.h | build
	$(CXX) $(FLAGS) discovery_test.cpp discovery.cpp -o $@
discovery-test: build/discovery-test
	./build/discovery-test
	python3 -B test_discovery_mutants.py
.PHONY: discovery-test

build/pose-test: pose_test.cpp pose.cpp providers.cpp discovery.cpp ../core/core.cpp | build
	$(CXX) $(FLAGS) -DDS_TESTING pose_test.cpp pose.cpp providers.cpp discovery.cpp ../core/core.cpp -o $@
pose-test: build/pose-test
	./build/pose-test
	python3 -B test_pose_mutants.py
.PHONY: pose-test

build/game-thread-test: game_thread_test.cpp game_thread.cpp discovery.cpp game_thread.h codepins.h mod.h fake_memory.h | build
	$(CXX) $(FLAGS) game_thread_test.cpp game_thread.cpp discovery.cpp -o $@
build/puppet-test: puppet_test.cpp puppet.cpp pose.cpp discovery.cpp puppet.h codepins.h localplayer.h gamelayout.h | build
	$(CXX) $(FLAGS) puppet_test.cpp puppet.cpp pose.cpp discovery.cpp -o $@
build/double-test: double_test.cpp double.cpp puppet.cpp pose.cpp discovery.cpp double.h mulecargo.h controls.h puppet.h fake_memory.h localplayer.h gamelayout.h | build
	$(CXX) $(FLAGS) double_test.cpp double.cpp puppet.cpp pose.cpp discovery.cpp -o $@
double-test: build/double-test
	./build/double-test
	python3 -B mutants.py --sources "double_test.cpp double.cpp puppet.cpp pose.cpp discovery.cpp" --prefix build/mutant-double-guard- DOUBLE_GUARD DOUBLE_GUARD_LATE DOUBLE_GUARD_STAYS DOUBLE_GUARD_YIELD && echo KILLED 4 stand-in guard mutants
	python3 -B mutants.py --sources "double_test.cpp double.cpp puppet.cpp pose.cpp discovery.cpp" --prefix build/mutant-double-follow- DOUBLE_FOLLOW_LAG DOUBLE_FOLLOW_FLAGS && echo KILLED 2 follow mutants
.PHONY: double-test

build/retry-test: retry_test.cpp retry.h ../common/test_support.h | build
	$(CXX) $(FLAGS) retry_test.cpp -o $@
retry-test: build/retry-test
	./build/retry-test
	python3 -B mutants.py --sources "retry_test.cpp" --prefix build/mutant-retry- RETRY_CAP RETRY_WAIT RETRY_WORLD && echo KILLED 3 retry mutants
.PHONY: retry-test

build/suitcolor-test: suitcolor_test.cpp suitcolor.cpp suitcolor.h ../common/test_support.h | build
	$(CXX) $(FLAGS) suitcolor_test.cpp suitcolor.cpp -o $@
suitcolor-test: build/suitcolor-test
	./build/suitcolor-test
	python3 -B mutants.py --sources "suitcolor_test.cpp suitcolor.cpp" --prefix build/mutant-suit- $(SUIT_MUTANTS) && echo KILLED $(words $(SUIT_MUTANTS)) suit colour mutants
SUIT_MUTANTS = SUIT_ROOM_UNSEEN SUIT_BUSY SUIT_FIGHTS SUIT_YIELD_FOREVER SUIT_NOT_BACK SUIT_ROUNDS SUIT_WAS_LOST
.PHONY: suitcolor-test
build/ownlook-test: ownlook_test.cpp ownlook.cpp ownlook.h looks.h gamelayout.h discovery.h ../common/test_support.h | build
	$(CXX) $(FLAGS) ownlook_test.cpp ownlook.cpp -o $@
ownlook-test: build/ownlook-test
	./build/ownlook-test
	python3 -B mutants.py --sources "ownlook_test.cpp ownlook.cpp" --prefix build/mutant-ownlook- OWNLOOK_RANGE OWNLOOK_MISSING OWNLOOK_ORDER OWNLOOK_HOLD OWNLOOK_CAP OWNLOOK_READBACK OWNLOOK_TYPE OWNLOOK_BUSY OWNLOOK_OWN_WORLD OWNLOOK_STABLE OWNLOOK_UNKNOWN OWNLOOK_SAVE OWNLOOK_FILE OWNLOOK_ROUNDS OWNLOOK_GATE && echo KILLED 15 own look mutants
.PHONY: ownlook-test
build/structures-test: structures_test.cpp structures.cpp structures.h discovery.cpp | build
	$(CXX) $(FLAGS) structures_test.cpp structures.cpp discovery.cpp -o $@
structures-test: build/structures-test
	./build/structures-test
	python3 -B mutants.py --sources "structures_test.cpp structures.cpp discovery.cpp" --prefix build/mutant-structures- STRUCTURE_PAIR_RAW STRUCTURE_PAIR_XBOX && echo KILLED 2 structure table mutants
.PHONY: structures-test
test: structures-test
build/cargo-test: cargo_test.cpp cargo.cpp cargo.h discovery.cpp | build
	$(CXX) $(FLAGS) cargo_test.cpp cargo.cpp discovery.cpp -o $@
.PHONY: cargo-test
cargo-test: build/cargo-test
	./build/cargo-test
	python3 -B mutants.py --sources "cargo_test.cpp cargo.cpp discovery.cpp" --prefix build/mutant-cargo- CARGO_ORIGIN CARGO_UNKNOWN_KEPT CARGO_KNOWN_ALL CARGO_ITEM_HASH_MATERIALS CARGO_SNAPSHOT_EVERY CARGO_NO_ITEM_HASH CARGO_LOST_OWN && echo KILLED 7 cargo mutants
CARGOSNAPSHOT_SRC = cargo_snapshot_test.cpp cargo_snapshot.cpp cargo.cpp discovery.cpp
build/cargosnapshot-test: $(CARGOSNAPSHOT_SRC) cargo_snapshot.h cargo.h | build
	$(CXX) $(FLAGS) $(CARGOSNAPSHOT_SRC) -o $@
.PHONY: cargosnapshot-test
cargosnapshot-test: build/cargosnapshot-test
	./build/cargosnapshot-test
	python3 -B test_game_thread_mutants.py cargosnapshot
test: cargosnapshot-test
build/marker-test: marker_test.cpp marker.cpp marker.h discovery.cpp | build
	$(CXX) $(FLAGS) marker_test.cpp marker.cpp discovery.cpp -o $@
# The empty carrier's critical sections on Windows (WSL interop; skipped without it); the uninitialised mutant must fail.
gear-windows-test: gear_test.cpp gear.cpp gear.h puppet.cpp pose.cpp discovery.cpp | build
ifeq ($(SKIP_WINDOWS_TESTS),1)
	@echo "gear-windows-test: skipped (SKIP_WINDOWS_TESTS=1)"
else
	$(MINGW) $(WINTESTFLAGS) gear_test.cpp gear.cpp puppet.cpp pose.cpp discovery.cpp -o build/gear-test.exe -lbcrypt -lwinmm
	$(MINGW) $(WINTESTFLAGS) -DMUTANT_GEAR_LOCKS gear_test.cpp gear.cpp puppet.cpp pose.cpp discovery.cpp -o build/mutant-gear-locks.exe -lbcrypt -lwinmm
	@./build/gear-test.exe >/dev/null 2>&1; code=$$?; if test $$code -eq 126 -o $$code -eq 127; then echo "gear-windows-test: no Windows interop, skipped"; exit 0; fi; \
	 ./build/gear-test.exe || exit 1; \
	 ./build/mutant-gear-locks.exe >/dev/null 2>build/gear-locks.err; code=$$?; if test $$code -ne 1 || ! grep -q oracle build/gear-locks.err; then echo "SURVIVED GEAR_LOCKS (exit $$code)"; exit 1; fi; echo KILLED MUTANT_GEAR_LOCKS
endif
.PHONY: gear-windows-test
build/nametag-test: nametag_test.cpp nametag.cpp nametag.h discovery.cpp ../core/core.cpp | build
	$(CXX) $(FLAGS) nametag_test.cpp nametag.cpp discovery.cpp ../core/core.cpp -o $@
build/gestures-test: gestures_test.cpp gestures.cpp gestures.h controls.cpp controls.h discovery.cpp ../core/core.cpp | build
	$(CXX) $(FLAGS) gestures_test.cpp gestures.cpp controls.cpp discovery.cpp ../core/core.cpp -o $@
GESTURES_GROUP_SRC = gestures_group_test.cpp gestures.cpp controls.cpp discovery.cpp ../core/core.cpp ../core/broadcast_client.cpp ../world/relay.cpp
build/gestures-group-test: $(GESTURES_GROUP_SRC) gestures.h controls.h ../core/core.h ../core/broadcast.h ../core/broadcast_client.h ../world/relay.h | build
	$(CXX) $(FLAGS) $(GESTURES_GROUP_SRC) -o $@
gestures-test: build/gestures-test build/gestures-group-test
	./build/gestures-test
	python3 -B mutants.py --sources "gestures_test.cpp gestures.cpp controls.cpp discovery.cpp ../core/core.cpp" --prefix build/mutant-gestures- GESTURES_TABLE GESTURES_BUSY GESTURES_GAP GESTURES_MINUTE GESTURES_UNREAD GESTURES_SEEN GESTURES_WATCH_LATE CONTROLS_SHORT CONTROLS_ROSE CONTROLS_PULSE_HELD CONTROLS_BLEND_KINDS && echo KILLED 11 gestures mutants
	./build/gestures-group-test
	python3 -B mutants.py --sources "$(GESTURES_GROUP_SRC)" --prefix build/mutant-gestures-group- RELAY_BCAST_ANIMATION_FAR CONTROLS_SHORT CONTROLS_PULSE_HELD && echo KILLED 3 gestures group mutants
.PHONY: gestures-test
test: gestures-test
build/help-test: help_test.cpp help.cpp help.h discovery.cpp | build
	$(CXX) $(FLAGS) help_test.cpp help.cpp discovery.cpp -o $@
# Cargo handed to another player (handover.h), against the server's own decisions (../world/handover.h).
HANDOVER_SRC = handover_test.cpp handover.cpp nametag.cpp carry_visual.cpp discovery.cpp ../core/core.cpp
# Cargo loaded onto another player's vehicle (vehicleload.h), against the same server Store.
VEHICLELOAD_SRC = vehicleload_test.cpp vehicleload.cpp handover.cpp nametag.cpp carry_visual.cpp discovery.cpp ../core/core.cpp
VEHICLELOAD_MUTANTS = LOAD_REACH LOAD_BLIND LOAD_RECEIVED_EARLY LOAD_RELEASE_EARLY LOAD_ACCEPT_ANY LOAD_RIDDEN_ANY LOAD_SLOT_ZERO VLOAD_LOCK_THUNKS VLOAD_THUNK_ROWS
build/vehicleload-test: $(VEHICLELOAD_SRC) vehicleload.h handover.h ../world/handover.h ../world/json.h cargo.h carry_visual.h nametag.h | build
	$(CXX) $(FLAGS) -pthread $(VEHICLELOAD_SRC) -o $@
HANDOVER_MUTANTS = HANDOVER_ORDER HANDOVER_REACH HANDOVER_KEEP_VOID HANDOVER_RELEASE_EARLY HANDOVER_RECEIVED_BLIND HANDOVER_GIVE_AGAIN HANDOVER_EQUIPMENT_ANY HANDOVER_EQUIPMENT_HAND HANDOVER_GEAR_OTHER HANDOVER_GEAR_ADOPTED HANDOVER_GEAR_KIND_ZERO
build/handover-test: $(HANDOVER_SRC) handover.h ../world/handover.h ../world/json.h cargo.h carry_visual.h nametag.h | build
	$(CXX) $(FLAGS) -pthread $(HANDOVER_SRC) -o $@
# Lost cargo notices (lostcargo.h): the server's answer, the lines, the reader; three mutants.
build/lostcargo-test: lostcargo_test.cpp lostcargo.cpp lostcargo.h ../world/json.h | build
	$(CXX) $(FLAGS) -pthread lostcargo_test.cpp lostcargo.cpp -o $@
lostcargo-test: build/lostcargo-test
	./build/lostcargo-test
	python3 -B mutants.py --sources "lostcargo_test.cpp lostcargo.cpp" --prefix build/mutant-lostcargo- LOSTCARGO_PARSE LOSTCARGO_TWICE LOSTCARGO_FIRST && echo KILLED 3 lost cargo mutants
.PHONY: lostcargo-test
PARKED_SRC = parked_test.cpp parked.cpp vehicleextra.cpp discovery.cpp
build/parked-test: parked_test.cpp parked.cpp parked.h vehicleextra.cpp vehicleextra.h discovery.cpp ../world/json.h fakexbox.h codepins.h | build
	$(CXX) $(FLAGS) -pthread parked_test.cpp parked.cpp vehicleextra.cpp discovery.cpp -o $@
# The Xbox app's own request code: the mutant holds every build to the pinned build's bytes.
parked-test: build/parked-test
	./build/parked-test
	python3 -B mutants.py --sources "$(PARKED_SRC)" --prefix build/mutant-parked- PARKED_XBOX_BYTES && echo KILLED 1 parked mutant
.PHONY: parked-test
# The case ledger's mod core (caseledger.h; docs/design/case-ledger.md, phase 2).
CASELEDGER_SRC = caseledger_test.cpp caseledger.cpp worldpost.cpp discovery.cpp
CASELEDGER_MUTANTS = CASELEDGER_UNIT_OWN CASELEDGER_DELIVERED_OWN CASELEDGER_WALK_RULE CASELEDGER_LOSER_KEEPS CASELEDGER_ECHO CASELEDGER_HELLO_IGNORED CASELEDGER_NO_RESERVE CASELEDGER_RESERVE_NEAR CASELEDGER_VANISH_LOST CASELEDGER_AMOUNT_DROPPED CASELEDGER_VETO_ANYWHERE CASELEDGER_STAGED_TAKEN CASELEDGER_LIFE_HOLDER CASELEDGER_GROUND_LIFE_UP CASELEDGER_UNIT_BY_HASH CASELEDGER_UNIT_DELIVERED_KEPT CASELEDGER_ARRIVED_REPORTED CASELEDGER_TRUCK_PORTER CASELEDGER_LOCKER_UNREPORTED CASELEDGER_COMPLETED_UNDELIVERED CASELEDGER_SCENE_SILENT CASELEDGER_WORLD_LOAD_MISSED CASELEDGER_REF_PER_PROCESS CASELEDGER_WORLD_OFF CASELEDGER_WORLD_LOSER_KEEPS CASELEDGER_WORLD_REGEN_KEPT CASELEDGER_WORLD_UNTOUCHED_SENT CASELEDGER_WORLD_ROUND_IGNORED CASELEDGER_WORLD_STAGED_CLAIMED CASELEDGER_LIFE_WRITES_UNBOUNDED CASELEDGER_LIFE_ZERO_REPORTED
CASELEDGER_MUTANTS += CASELEDGER_MAP_RETIRED CASELEDGER_MAP_TAG CASELEDGER_ORIGIN_DROPPED CASELEDGER_ASIDE_BEFORE_ACK CASELEDGER_ASIDE_GEAR CASELEDGER_GEAR_BY_KIND_ONLY CASELEDGER_ASK_REPORTS CASELEDGER_ASK_TIMEOUT_NONE
CASELEDGER_MUTANTS += CASELEDGER_MULE_PORTER CASELEDGER_MULE_RESTOCK_KEPT CASELEDGER_MULE_STOLEN_IGNORED CASELEDGER_MULE_SHELF_IGNORED
CASELEDGER_MUTANTS += CASELEDGER_POST_LOCKER CASELEDGER_POST_IN_HELLO CASELEDGER_POST_UNMATCHED CASELEDGER_POST_KEPT_FROM_MULE CASELEDGER_POST_AS_SHELF CASELEDGER_POST_TAKE_SILENT CASELEDGER_POST_NOT_SHOWN
CASELEDGER_MUTANTS += CASELEDGER_CONTENTS_MADE_WHOLE CASELEDGER_STRAY_CRATE_GONE CASELEDGER_STRAY_MULE_STILL_THERE CASELEDGER_STRAY_AT_ONCE
CASELEDGER_MUTANTS += CASELEDGER_HOME_NEVER CASELEDGER_HOME_AT_ONCE CASELEDGER_HOME_IN_A_FIGHT CASELEDGER_MULE_TRUCK_VEHICLE CASELEDGER_MULE_TAKEN_BACK_DELETED CASELEDGER_INTO_POST_NEVER CASELEDGER_POST_COPY_STRAY CASELEDGER_HOME_EVERY_RUNNER
CASELEDGER_MUTANTS += CASELEDGER_MULE_GROUND_IGNORED
CASELEDGER_MUTANTS += CASELEDGER_LOAD_SCREEN_MISSED CASELEDGER_MULE_RULE
CASELEDGER_MUTANTS += CASELEDGER_MULE_FIX_REPORT CASELEDGER_MULE_FIX_REPLACE CASELEDGER_MULE_FIX_CATEGORY CASELEDGER_MULE_FIX_MANY CASELEDGER_MULE_FIX_AGAIN
CASELEDGER_MUTANTS += CASELEDGER_ACCOUNT_LATE
CASELEDGER_MUTANTS += CASELEDGER_ASIDE_KEPT CASELEDGER_ASKED_TWICE_SAID CASELEDGER_MINE_ANYONES CASELEDGER_MINE_GROUND_ALL CASELEDGER_LYING_UNASKED CASELEDGER_LYING_ANY_THING CASELEDGER_LYING_KEPT CASELEDGER_GIVEN_IS_HIS_OWN CASELEDGER_SAVED_CARRIED_UNSAID CASELEDGER_ENDED_UNSAID CASELEDGER_NEWEST_SAVE CASELEDGER_ENDED_STAYS
CASELEDGER_MUTANTS += CASELEDGER_LOCKER_UNNAMED CASELEDGER_OWN_ON_THE_BACK CASELEDGER_RESTORE_PLACES CASELEDGER_OWN_ONE_PLACE CASELEDGER_OWN_GIVEN CASELEDGER_GIVEN_AS_NEW CASELEDGER_OWN_UNDONE_FOLLOWED CASELEDGER_RECYCLED_KEPT CASELEDGER_LOCKER_MADE_TWICE CASELEDGER_OWN_ANY_SHELF CASELEDGER_LOCKER_ANY_SHELF
CASELEDGER_MUTANTS += CASELEDGER_MENU_DROP_LATE CASELEDGER_MENU_MAKE_LATE CASELEDGER_MENU_PLACE_KEPT CASELEDGER_MENU_ADOPTED_DROPPED CASELEDGER_MENU_TICK_ADOPTED
CASELEDGER_MUTANTS += CASELEDGER_MATERIALS_ONLY CASELEDGER_HELLO_UNBOUNDED CASELEDGER_WORLD_ITEM_MADE
CASELEDGER_MUTANTS += CASELEDGER_COMPLETED_ARRIVED_KEPT CASELEDGER_ARRIVE_STALE_ORDER CASELEDGER_DELETE_MISSION
CASELEDGER_MUTANTS += CASELEDGER_TAKE_RETRY_FLAT CASELEDGER_TAKE_REFUSED_SILENT CASELEDGER_TAKE_FAR_REPORTED
CASELEDGER_MUTANTS += CASELEDGER_MULE_TRUCK_ANY_VEHICLE CASELEDGER_MULE_THEFT_AUTHORITY_ONLY CASELEDGER_HOME_HOLDER_NOT_FIRST CASELEDGER_HOME_FROM_MULE CASELEDGER_ANSWER_CUT CASELEDGER_THEFT_FAR_FIRST CASELEDGER_LANDING_RETRY_DELETED CASELEDGER_LANDING_FAR_FIRST
CASELEDGER_MUTANTS += CASELEDGER_FOREIGN_CUSTODY_KEPT CASELEDGER_HOME_TRUCK_NEEDS_MULE CASELEDGER_HOME_TRUCK_BY_MULE
CASELEDGER_MUTANTS += CASELEDGER_RUN_ANYONES CASELEDGER_CRATE_WHEN_NEAR CASELEDGER_CRATE_ANY_NUMBER CASELEDGER_CRATE_KEPT_TWICE CASELEDGER_CRATE_SECOND_KEPT CASELEDGER_CRATE_COMING_DOUBLED CASELEDGER_CRATE_CARRIED_UNSAID CASELEDGER_CRATE_RUN_BEFORE
build/caseledger-test: $(CASELEDGER_SRC) caseledger.h mulecargo.h cargo.h orders.h worldcargo.h worldpost.h ../world/json.h ../world/cases.h | build
	$(CXX) $(FLAGS) $(CASELEDGER_SRC) -o $@
caseledger-test: build/caseledger-test
	./build/caseledger-test
	python3 -B mutants.py --sources "$(CASELEDGER_SRC)" --prefix build/mutant-caseledger- $(CASELEDGER_MUTANTS) && echo KILLED $(words $(CASELEDGER_MUTANTS)) case ledger mutants
.PHONY: caseledger-test
# The case ledger's courier (casecourier.h): readNow, the poke's read at once.
CASECOURIER_SRC = casecourier_test.cpp casecourier.cpp caseledger.cpp worldpost.cpp discovery.cpp
CASECOURIER_MUTANTS = CASECOURIER_READNOW_NOOP CASECOURIER_READNOW_BLOCKS CASECOURIER_OFF_IGNORED CASECOURIER_RECENTRE_NONE CASECOURIER_RUN_LATER CASECOURIER_RUN_NOT_WHOLE
build/casecourier-test: $(CASECOURIER_SRC) casecourier.h caseledger.h mulecargo.h cargo.h worldpost.h ../world/json.h | build
	$(CXX) $(FLAGS) -pthread $(CASECOURIER_SRC) -o $@
casecourier-test: build/casecourier-test
	./build/casecourier-test
	python3 -B mutants.py --sources "$(CASECOURIER_SRC)" --prefix build/mutant-casecourier- $(CASECOURIER_MUTANTS) && echo KILLED $(words $(CASECOURIER_MUTANTS)) case courier mutants
.PHONY: casecourier-test
# Lab commands that read and write one cargo record (recprobe.h; puppet.cargo rec / field): one mutant.
build/recprobe-test: recprobe_test.cpp recprobe.cpp recprobe.h | build
	$(CXX) $(FLAGS) recprobe_test.cpp recprobe.cpp -o $@
recprobe-test: build/recprobe-test
	./build/recprobe-test
	python3 -B mutants.py --sources "recprobe_test.cpp recprobe.cpp" --prefix build/mutant-recprobe- RECPROBE_BOUNDS && echo KILLED 1 recprobe mutant
.PHONY: recprobe-test
# The shared world cargo lab readers (worldlab.h; lab only): the census and its filters, the generator census, the counter, the W4 tag.
WORLDLAB_SRC = worldlab_test.cpp worldlab.cpp recprobe.cpp discovery.cpp cargo.cpp mulecargo.cpp enemies.cpp worldgen.cpp worldpost.cpp ../core/core.cpp
WORLDLAB_MUTANTS = WORLDLAB_FIT_STEAM_DISP WORLDLAB_RELEASE WORLDLAB_RADIUS WORLDLAB_STAMP WORLDLAB_ALLZERO WORLDLAB_OVERWRITE WORLDLAB_UNTAGANY WORLDLAB_DUPS WORLDLAB_POST_RADIUS WORLDLAB_MULEFIX_ZERO WORLDLAB_GATHER_ANYLOC WORLDLAB_TAKE_ANYCARRIER WORLDLAB_TAKE_NOFIT WORLDLAB_POSTCHECK_ANYSLOT
build/worldlab-test: $(WORLDLAB_SRC) fakexbox.h codepins.h worldlab.h recprobe.h discovery.h worldgen.h worldpost.h | build
	$(CXX) $(FLAGS) $(WORLDLAB_SRC) -o $@
worldlab-test: build/worldlab-test
	./build/worldlab-test
	python3 -B mutants.py --sources "$(WORLDLAB_SRC)" --prefix build/mutant-worldlab- $(WORLDLAB_MUTANTS) && echo KILLED $(words $(WORLDLAB_MUTANTS)) worldlab mutants
.PHONY: worldlab-test
test: worldlab-test
# Chiral crystals in the world (crystals.h; lab only, `wcargo crystals`): the collectible manager's entries, slots and entities.
CRYSTALS_SRC = crystals_test.cpp crystals.cpp discovery.cpp
CRYSTALS_MUTANTS = CRYSTALS_TYPES CRYSTALS_GONE CRYSTALS_SLOT_OWNER CRYSTALS_VTABLE CRYSTALS_RADIUS
build/crystals-test: $(CRYSTALS_SRC) crystals.h discovery.h | build
	$(CXX) $(FLAGS) $(CRYSTALS_SRC) -o $@
crystals-test: build/crystals-test
	./build/crystals-test
	python3 -B mutants.py --sources "$(CRYSTALS_SRC)" --prefix build/mutant-crystals- $(CRYSTALS_MUTANTS) && echo KILLED $(words $(CRYSTALS_MUTANTS)) crystals mutants
.PHONY: crystals-test
test: crystals-test
# The generator of each cargo record (worldgen.h): the slots, the history nodes, the marking of records.
WORLDGEN_SRC = worldgen_test.cpp worldgen.cpp discovery.cpp
WORLDGEN_MUTANTS = WORLDGEN_UID_FROM_INDEX WORLDGEN_SEED_DROPPED WORLDGEN_FIRST_NODE_ONLY WORLDGEN_FREED_PARTIAL WORLDGEN_UNLINK_SILENT
build/worldgen-test: $(WORLDGEN_SRC) worldgen.h cargo.h discovery.h | build
	$(CXX) $(FLAGS) $(WORLDGEN_SRC) -o $@
worldgen-test: build/worldgen-test
	./build/worldgen-test
	python3 -B mutants.py --sources "$(WORLDGEN_SRC)" --prefix build/mutant-worldgen- $(WORLDGEN_MUTANTS) && echo KILLED $(words $(WORLDGEN_MUTANTS)) worldgen mutants
.PHONY: worldgen-test
test: worldgen-test
# The MULE post reader (worldpost.h): the construction id from the local carrier id, the slot kind, the sentinel, the
# ledger carrier text that never uses the local id.
WORLDPOST_SRC = worldpost_test.cpp worldpost.cpp cargo.cpp discovery.cpp
WORLDPOST_MUTANTS = WORLDPOST_LOCAL_ID WORLDPOST_NO_SLOT WORLDPOST_SENTINEL WORLDPOST_ID_OFFSET WORLDPOST_SLOT_ANY WORLDPOST_POINT_ANY_CARRIER WORLDPOST_PLACE_NO_REMOVE WORLDPOST_PLACE_NOT_RESTORED
build/worldpost-test: $(WORLDPOST_SRC) worldpost.h cargo.h discovery.h | build
	$(CXX) $(FLAGS) $(WORLDPOST_SRC) -o $@
worldpost-test: build/worldpost-test
	./build/worldpost-test
	python3 -B mutants.py --sources "$(WORLDPOST_SRC)" --prefix build/mutant-worldpost- $(WORLDPOST_MUTANTS) && echo KILLED $(words $(WORLDPOST_MUTANTS)) world post mutants
.PHONY: worldpost-test
test: worldpost-test
WORLDCARGO_SRC = worldcargo_test.cpp worldcargo.cpp discovery.cpp
WORLDCARGO_MUTANTS = WORLDCARGO_VETO_OFF WORLDCARGO_CACHE_SCOPE WORLDCARGO_BYTES WORLDCARGO_GENERATOR_KEY WORLDCARGO_TAG WORLDCARGO_STOLEN_PINNED WORLDCARGO_CARRIER_PINNED
build/worldcargo-test: $(WORLDCARGO_SRC) worldcargo.h discovery.h fakexbox.h codepins.h | build
	$(CXX) $(FLAGS) $(WORLDCARGO_SRC) -o $@
worldcargo-test: build/worldcargo-test
	./build/worldcargo-test
	python3 -B mutants.py --sources "$(WORLDCARGO_SRC)" --prefix build/mutant-worldcargo- $(WORLDCARGO_MUTANTS)
test: worldcargo-test
.PHONY: worldcargo-test
# A ruined package of a main order (ruinedcargo.h): which cases, what the hooks tell, what a terminal gives.
RUINED_SRC = ruinedcargo_test.cpp ruinedcargo.cpp discovery.cpp
RUINED_MUTANTS = RUINED_MAINS_STAY RUINED_VOIDOUT RUINED_BOMB RUINED_PERSON RUINED_ANY_ORDER RUINED_LOOKS_FOREVER RUINED_WHOLE_TOO RUINED_FRIENDS_CASE RUINED_LEFT_THERE RUINED_TOLD_TWICE RUINED_DESK_IN_PLAY_ONLY RUINED_DESK_IN_ROOM
build/ruinedcargo-test: $(RUINED_SRC) fakexbox.h ruinedcargo.h cargo.h codepins.h discovery.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(RUINED_SRC) -o $@
ruinedcargo-test: build/ruinedcargo-test
	./build/ruinedcargo-test
	python3 -B mutants.py --sources "$(RUINED_SRC)" --prefix build/mutant-ruined- $(RUINED_MUTANTS) && echo KILLED $(words $(RUINED_MUTANTS)) ruined cargo mutants
test: ruinedcargo-test
.PHONY: ruinedcargo-test
# The catcher notify feed (catchfeed.h): hashes, ring, record reader, edge rules, pins.
CATCHFEED_SRC = catchfeed_test.cpp catchfeed.cpp discovery.cpp ../core/core.cpp
CATCHFEED_MUTANTS = CATCHFEED_XBOX_BYTES CATCHFEED_HASH_SWAPPED CATCHFEED_RING_LOSS_UNCOUNTED CATCHFEED_NO_RECENT CATCHFEED_PENDING_KEPT CATCHFEED_DUPLICATE_SPAWN CATCHFEED_SPAWN_UNCONFIRMED CATCHFEED_LATE_DROPPED CATCHFEED_RECORD_GONE_SILENT CATCHFEED_GONE_FORGETS_REASON CATCHFEED_PINS_UNCHECKED CATCHFEED_ENDED_RESPAWNS CATCHFEED_OUTCOME_STALE_RESPAWN CATCHFEED_ANNIHILATE_OVERRIDDEN CATCHFEED_PLAIN_GONE_DEFEATS CATCHFEED_OUTCOME_EXPIRE_KEPT
build/catchfeed-test: $(CATCHFEED_SRC) xboxpins_test.h fakexbox.h catchfeed.h bt_layout.h codepins.h discovery.h | build
	$(CXX) $(FLAGS) $(CATCHFEED_SRC) -o $@
catchfeed-test: build/catchfeed-test
	./build/catchfeed-test
	python3 -B mutants.py --sources "$(CATCHFEED_SRC)" --prefix build/mutant-catchfeed- $(CATCHFEED_MUTANTS) && echo KILLED $(words $(CATCHFEED_MUTANTS)) catchfeed mutants
test: catchfeed-test
.PHONY: catchfeed-test
# Hunter-manager tar list, crowd records, target hold and pins (huntertar.h, A5).
HUNTERTAR_SRC = huntertar_test.cpp huntertar.cpp discovery.cpp ../core/core.cpp
HUNTERTAR_MUTANTS = HUNTERTAR_CAP_OVERFLOW HUNTERTAR_REMOVE_NO_SHIFT HUNTERTAR_REALSAVE_ALLOW HUNTERTAR_DIST_UNCHECKED HUNTERTAR_INSIDE_MIN HUNTERTAR_CROWD_LOCAL_OFF HUNTERTAR_HOLD_NO_RESTORE HUNTERTAR_PINS_UNCHECKED
HUNTERTAR_MUTANTS += HUNTERTAR_SNAPSHOT_UNLOCKED HUNTERTAR_SNAPSHOT_COUNT_UNBOUNDED HUNTERTAR_HOLD_REBEGIN HUNTERTAR_HOLD_STALE_RESTORE HUNTERTAR_KIND_WIDE HUNTERTAR_TARGET_ANY HUNTERTAR_CROWD_CLASS_ANY
build/huntertar-test: $(HUNTERTAR_SRC) huntertar.h bt_layout.h codepins.h discovery.h | build
	$(CXX) $(FLAGS) $(HUNTERTAR_SRC) -o $@
huntertar-test: build/huntertar-test
	./build/huntertar-test
	python3 -B mutants.py --sources "$(HUNTERTAR_SRC)" --prefix build/mutant-huntertar- $(HUNTERTAR_MUTANTS) && echo KILLED $(words $(HUNTERTAR_MUTANTS)) huntertar mutants
test: huntertar-test
.PHONY: huntertar-test
# Another player's BT hunt in this game (hunts.h): what is said of one, and which of the others' are shown.
HUNTS_SRC = hunts_test.cpp hunts.cpp huntertar.cpp enemyhit.cpp enemyanim.cpp discovery.cpp
HUNTS_MUTANTS = HUNTS_LEAVING_SAID HUNTS_FOR_EVER HUNTS_FLICKER HUNTS_ALL
build/hunts-test: $(HUNTS_SRC) hunts.h huntertar.h enemyhit.h enemyanim.h bt_layout.h codepins.h discovery.h | build
	$(CXX) $(FLAGS) $(HUNTS_SRC) -o $@
hunts-test: build/hunts-test
	./build/hunts-test
	python3 -B mutants.py --sources "$(HUNTS_SRC)" --prefix build/mutant-hunts- $(HUNTS_MUTANTS) && echo KILLED $(words $(HUNTS_MUTANTS)) hunts mutants
test: hunts-test
.PHONY: hunts-test
# Gazer update detour (gazerhook.h, A7): lab death-edge observation and detour lifecycle.
GAZERHOOK_SRC = gazerhook_test.cpp gazerhook.cpp detour.cpp codepatch.cpp hotload.cpp discovery.cpp ../core/core.cpp
GAZERHOOK_MUTANTS = GAZERHOOK_EDGE_NAN GAZERHOOK_EDGE_ALREADY_DEAD GAZERHOOK_EDGE_INFINITY GAZERHOOK_GUARD_ALLOWS_REALIZED GAZERHOOK_GUARD_ALLOWS_DEAD_FLAG GAZERHOOK_GUARD_ALLOWS_INFINITY GAZERHOOK_STALE_ID_IGNORED GAZERHOOK_ID_UNCHECKED GAZERHOOK_KILLER_ZERO_FALLBACK GAZERHOOK_RING_LOSS_UNCOUNTED GAZERHOOK_PINS_UNCHECKED GAZERHOOK_TRAMPOLINE_SHORT GAZERHOOK_KILL_PATH GAZERHOOK_WORLD_CHANGE_KEEPS_ARMS GAZERHOOK_EPOCH_KEEPS_STALE
build/gazerhook-test: $(GAZERHOOK_SRC) gazerhook.h bt_layout.h codepatch.h codepins.h detour.h discovery.h | build
	$(CXX) $(FLAGS) $(GAZERHOOK_SRC) -o $@
gazerhook-test: build/gazerhook-test
	./build/gazerhook-test
	python3 -B mutants.py --sources "$(GAZERHOOK_SRC)" --prefix build/mutant-gazerhook- $(GAZERHOOK_MUTANTS) && echo KILLED $(words $(GAZERHOOK_MUTANTS)) gazerhook mutants
test: gazerhook-test
.PHONY: gazerhook-test
# Vehicle tackle damage for hostile mode (vehicletackle.h, F4).
VEHICLETACKLE_SRC = vehicletackle_test.cpp vehicletackle.cpp hostiledmg.cpp samdamage.cpp detour.cpp codepatch.cpp hotload.cpp discovery.cpp ../core/core.cpp
VEHICLETACKLE_MUTANTS = VEHICLETACKLE_HOSTILE_IGNORED VEHICLETACKLE_SPEED_GATE VEHICLETACKLE_RANGE_GATE VEHICLETACKLE_CARRIED_ALLOWED VEHICLETACKLE_LETHAL_UNCAPPED VEHICLETACKLE_REVERSE_SIGN VEHICLETACKLE_HOLDOFF_IGNORED VEHICLETACKLE_MULE_ATTACK_SWAPPED VEHICLETACKLE_PINS_UNCHECKED VEHICLETACKLE_THREAD_GATE VEHICLETACKLE_SESSION_GATE VEHICLETACKLE_SAFEZONE_IGNORED VEHICLETACKLE_ZERO_ID_ALLOWED VEHICLETACKLE_STALE_ID_ALLOWED VEHICLETACKLE_WORLD_NO_CLEAR VEHICLETACKLE_OWNERSHIP_NO_CLEAR VEHICLETACKLE_SAM_HOLDOFF_IGNORED VEHICLETACKLE_OWN_DAMAGE_DROPPED VEHICLETACKLE_UNREAD_ALLOWED VEHICLETACKLE_BRACKET_UNGATED VEHICLETACKLE_BRACKET_REPEAT VEHICLETACKLE_ACCEPT_UNGATED VEHICLETACKLE_ACCEPT_REPEAT
build/vehicletackle-test: $(VEHICLETACKLE_SRC) vehicletackle.h hostiledmg.h samdamage.h gamelayout.h codepins.h discovery.h | build
	$(CXX) $(FLAGS) $(VEHICLETACKLE_SRC) -o $@
vehicletackle-test: build/vehicletackle-test
	./build/vehicletackle-test
	python3 -B mutants.py --sources "$(VEHICLETACKLE_SRC)" --prefix build/mutant-vehicletackle- $(VEHICLETACKLE_MUTANTS) && echo KILLED $(words $(VEHICLETACKLE_MUTANTS)) vehicletackle mutants
test: vehicletackle-test
.PHONY: vehicletackle-test
# Smaller vehicle helpers and pins (vehicleextra.h, F5): battery, floating carriers, 150 m persistence, garage export.
VEHICLEEXTRA_SRC = vehicleextra_test.cpp vehicleextra.cpp discovery.cpp ../core/core.cpp
VEHICLEEXTRA_MUTANTS = VEHICLEEXTRA_BATTERY_CLAMP VEHICLEEXTRA_BATTERY_DELTA VEHICLEEXTRA_CART_ID_NO_MASK VEHICLEEXTRA_CHAIN_CYCLE VEHICLEEXTRA_HOLD_RIDE_IGNORED VEHICLEEXTRA_PERSIST_RANGE VEHICLEEXTRA_PINS_UNCHECKED VEHICLEEXTRA_PERSIST_NONSTRICT VEHICLEEXTRA_PERSIST_LIVE_IGNORED VEHICLEEXTRA_PERSIST_RELEASE_IGNORED VEHICLEEXTRA_PERSIST_SOURCE_ANY VEHICLEEXTRA_PERSIST_DRIVEN_IGNORED VEHICLEEXTRA_PERSIST_UNKNOWN_DROP VEHICLEEXTRA_CARRIER_ANY_SIGN VEHICLEEXTRA_CARRIER_NO_TYPE VEHICLEEXTRA_CARRIER_NO_ID VEHICLEEXTRA_GARAGE_NO_STATUS VEHICLEEXTRA_GARAGE_SLOT_SWAP VEHICLEEXTRA_GARAGE_NO_ACTOR_ID VEHICLEEXTRA_GARAGE_ANY_VTABLE VEHICLEEXTRA_GARAGE_NO_GUID VEHICLEEXTRA_GARAGE_COMPARE_ANY VEHICLEEXTRA_GARAGE_COMPARE_GUID_IGNORED
build/vehicleextra-test: $(VEHICLEEXTRA_SRC) vehicleextra.h codepins.h discovery.h gamelayout.h | build
	$(CXX) $(FLAGS) $(VEHICLEEXTRA_SRC) -o $@
vehicleextra-test: build/vehicleextra-test
	./build/vehicleextra-test
	python3 -B mutants.py --sources "$(VEHICLEEXTRA_SRC)" --prefix build/mutant-vehicleextra- $(VEHICLEEXTRA_MUTANTS) && echo KILLED $(words $(VEHICLEEXTRA_MUTANTS)) vehicleextra mutants
test: vehicleextra-test
.PHONY: vehicleextra-test
WORLDCARGO_FLOW_SRC = worldcargo_flow_test.cpp caseledger.cpp worldcargo.cpp worldpost.cpp discovery.cpp
build/worldcargo-flow-test: $(WORLDCARGO_FLOW_SRC) caseledger.h mulecargo.h worldcargo.h worldpost.h ../world/cases.h | build
	$(CXX) $(FLAGS) $(WORLDCARGO_FLOW_SRC) -o $@
worldcargo-flow-test: build/worldcargo-flow-test
	./build/worldcargo-flow-test
	python3 -B mutants.py --sources "$(WORLDCARGO_FLOW_SRC)" --prefix build/mutant-worldcargo-flow- WORLDCARGO_VETO_OFF CASELEDGER_MAP_TAG CASES_MAP_RETIRE
test: worldcargo-flow-test
.PHONY: worldcargo-flow-test
serverinfo-test: build/serverinfo-test
	./build/serverinfo-test
	python3 -B mutants.py --sources "serverinfo_test.cpp serverinfo.cpp playerstats.cpp dialog.cpp discovery.cpp" --prefix build/mutant-serverinfo- SERVERINFO_WARNINGS SERVERINFO_NAMES SERVERINFO_CONTROL SERVERINFO_EVENT SERVERINFO_WAIT SERVERINFO_PAGE
.PHONY: serverinfo-test
test: serverinfo-test
build/livebuild-test: livebuild_test.cpp livebuild.cpp livebuild.h structures.h ../world/json.h | build
	$(CXX) $(FLAGS) livebuild_test.cpp livebuild.cpp -o $@
# What this player built, said to the group's server by the mod (strandsay.h).
STRANDSAY_SRC = strandsay_test.cpp strandsay.cpp livebuild.cpp own_strand.cpp structures.cpp discovery.cpp config.cpp
build/strandsay-test: $(STRANDSAY_SRC) strandsay.h livebuild.h own_strand.h structures.h ../common/json.h | build
	$(CXX) $(FLAGS) $(STRANDSAY_SRC) -o $@
strandsay-test: build/strandsay-test
	./build/strandsay-test
	python3 -B mutants.py --sources "$(STRANDSAY_SRC)" --prefix build/mutant-strandsay- STRANDSAY_ANYONE STRANDSAY_ROTATION STRANDSAY_ROPE STRANDSAY_FAR STRANDSAY_ONE_LOOK STRANDSAY_HAMMER && echo KILLED 6 strandsay mutants
.PHONY: strandsay-test
test: strandsay-test
# Signs other players put up, at once (groupsigns.h): the answer, the plan and the reader of the game's sign list.
GROUPSIGNS_SRC = groupsigns_test.cpp groupsigns.cpp livebuild.cpp discovery.cpp
GROUPSIGNS_MUTANTS = GROUPSIGNS_CAP GROUPSIGNS_EXP GROUPSIGNS_FAR GROUPSIGNS_FULL_KEEPS GROUPSIGNS_LIKES_STALE GROUPSIGNS_PHRASES GROUPSIGNS_REMOVED_KEPT GROUPSIGNS_REMOVE_OWN GROUPSIGNS_RETRY_AT_ONCE GROUPSIGNS_SELF_ANY GROUPSIGNS_XBOX_AS_PINNED
build/groupsigns-test: $(GROUPSIGNS_SRC) groupsigns.h livebuild.h structures.h codepins.h image.h ../world/json.h | build
	$(CXX) $(FLAGS) $(GROUPSIGNS_SRC) -o $@
groupsigns-test: build/groupsigns-test
	./build/groupsigns-test
	python3 -B mutants.py --sources "$(GROUPSIGNS_SRC)" --prefix build/mutant-groupsigns- $(GROUPSIGNS_MUTANTS) && echo KILLED $(words $(GROUPSIGNS_MUTANTS)) groupsigns mutants
.PHONY: groupsigns-test
build/zipline-levels-test: zipline_levels_test.cpp zipline_levels.cpp zipline_levels.h ziplines.cpp ziplines.h groupevents.cpp groupevents.h own_strand.cpp own_strand.h structures.cpp structures.h discovery.cpp | build
	$(CXX) $(FLAGS) zipline_levels_test.cpp zipline_levels.cpp ziplines.cpp groupevents.cpp own_strand.cpp structures.cpp discovery.cpp -o $@
build/ziplines-test: ziplines_test.cpp ziplines.cpp ziplines.h own_strand.cpp own_strand.h structures.cpp structures.h discovery.cpp | build
	$(CXX) $(FLAGS) ziplines_test.cpp ziplines.cpp own_strand.cpp structures.cpp discovery.cpp -o $@
SERVERWORLD_SRC = serverworld_test.cpp serverworld.cpp discovery.cpp $(CODEPATCH_LIB)
SERVERWORLD_MUTANTS = SERVERWORLD_NOCHECK SERVERWORLD_PLAIN_REL SERVERWORLD_OTHER_SERVER SERVERWORLD_XBOX_AS_PINNED
build/serverworld-test: $(SERVERWORLD_SRC) serverworld.h ../world/idtag.h ../world/json.h codepatch.h codepatch_fake.h image.h | build
	$(CXX) $(FLAGS) -pthread $(SERVERWORLD_SRC) -o $@
serverworld-test: build/serverworld-test
	./build/serverworld-test
	python3 -B mutants.py --sources "$(SERVERWORLD_SRC)" --prefix build/mutant-serverworld- $(SERVERWORLD_MUTANTS) && echo KILLED $(words $(SERVERWORLD_MUTANTS)) server world mutants
.PHONY: serverworld-test
FREEBUILD_SRC = freebuild_test.cpp freebuild.cpp
FREEBUILD_MUTANTS = FREEBUILD_NOCHECK FREEBUILD_ROLLBACK FREEBUILD_PINNED_BYTES
build/freebuild-test: $(FREEBUILD_SRC) freebuild.h image.h | build
	$(CXX) $(FLAGS) $(FREEBUILD_SRC) -o $@
freebuild-test: build/freebuild-test
	./build/freebuild-test
	python3 -B mutants.py --sources "$(FREEBUILD_SRC)" --prefix build/mutant-freebuild- $(FREEBUILD_MUTANTS) && echo KILLED $(words $(FREEBUILD_MUTANTS)) free build mutants
.PHONY: freebuild-test
build/groupreplay-test: groupreplay_test.cpp groupreplay.cpp groupreplay.h | build
	$(CXX) $(FLAGS) groupreplay_test.cpp groupreplay.cpp -o $@
build/groupweather-test: groupweather_test.cpp groupweather.cpp groupweather.h | build
	$(CXX) $(FLAGS) groupweather_test.cpp groupweather.cpp -o $@
# The weather call's per-build shape (weather.h): the core's arguments and the Xbox app's pins.
build/weather-test: weather_test.cpp weather.cpp weather.h codepins.h fakexbox.h discovery.cpp discovery.h | build
	$(CXX) $(FLAGS) weather_test.cpp weather.cpp discovery.cpp ../core/core.cpp -o $@
.PHONY: weather-test
weather-test: build/weather-test
	./build/weather-test
	python3 -B mutants.py --sources "weather_test.cpp weather.cpp discovery.cpp ../core/core.cpp" --prefix build/mutant-weather- WEATHER_CLEAR_AS_RAIN WEATHER_XBOX_WRAPPERS && echo KILLED 2 weather mutants
test: weather-test
build/rescue-test: rescue_test.cpp rescue.cpp rescue.h vitals.cpp vitals.h nametag.cpp nametag.h discovery.cpp ../core/core.cpp | build
	$(CXX) $(FLAGS) rescue_test.cpp rescue.cpp vitals.cpp nametag.cpp discovery.cpp ../core/core.cpp -o $@
GROUPPINGS_SRC = grouppings_test.cpp grouppings.cpp hudmarkers.cpp cargolabels.cpp likes.cpp nametag.cpp mapicons.cpp serverinfo.cpp playerstats.cpp dialog.cpp discovery.cpp ../core/core.cpp
HUDMARKERS_SRC = hudmarkers_test.cpp hudmarkers.cpp cargolabels.cpp mapicons.cpp serverinfo.cpp playerstats.cpp dialog.cpp discovery.cpp
build/grouppings-test: grouppings_test.cpp grouppings.cpp grouppings.h hudmarkers.cpp cargolabels.cpp hudmarkers.h likes.cpp likes.h nametag.cpp nametag.h mapicons.cpp serverinfo.cpp playerstats.cpp dialog.cpp discovery.cpp ../core/core.cpp | build
	$(CXX) $(FLAGS) -pthread grouppings_test.cpp grouppings.cpp hudmarkers.cpp cargolabels.cpp likes.cpp nametag.cpp mapicons.cpp serverinfo.cpp playerstats.cpp dialog.cpp discovery.cpp ../core/core.cpp -o $@
build/hudmarkers-test: hudmarkers_test.cpp hudmarkers.cpp cargolabels.cpp hudmarkers.h xboxpins_test.h fakexbox.h codepins.h image.h buildmap_xbox.h mapicons.cpp mapicons.h serverinfo.cpp playerstats.cpp serverinfo.h playerstats.h dialog.cpp dialog.h ../world/json.h discovery.cpp | build
	$(CXX) $(FLAGS) -pthread hudmarkers_test.cpp hudmarkers.cpp cargolabels.cpp mapicons.cpp serverinfo.cpp playerstats.cpp dialog.cpp discovery.cpp -o $@
MAPICONS_SRC = mapicons_test.cpp mapicons.cpp serverinfo.cpp playerstats.cpp dialog.cpp discovery.cpp
MAPICONS_MUTANTS = MAPICONS_MANY MAPICONS_NAME MAPICONS_NO_REACH MAPICONS_OFF MAPICONS_PLACE MAPICONS_SELF MAPICONS_SPLIT MAPICONS_STUCK MAPICONS_WAIT
build/mapicons-test: $(MAPICONS_SRC) mapicons.h serverinfo.h playerstats.h dialog.h codepins.h image.h ../world/json.h | build
	$(CXX) $(FLAGS) -pthread $(MAPICONS_SRC) -o $@
mapicons-test: build/mapicons-test
	./build/mapicons-test
	python3 -B mutants.py --sources "$(MAPICONS_SRC)" --prefix build/mutant-mapicons- $(MAPICONS_MUTANTS) && echo KILLED $(words $(MAPICONS_MUTANTS)) mapicons mutants
.PHONY: mapicons-test
# Map markers shared (groupmarkers.h, config group_markers): own pins from the game's records, when they are said, the others' on the map.
build/groupmarkers-test: groupmarkers_test.cpp groupmarkers.cpp groupmarkers.h mapicons.cpp mapicons.h marker.cpp marker.h serverinfo.cpp playerstats.cpp serverinfo.h playerstats.h dialog.cpp dialog.h ../world/json.h discovery.cpp | build
	$(CXX) $(FLAGS) -pthread groupmarkers_test.cpp groupmarkers.cpp mapicons.cpp marker.cpp serverinfo.cpp playerstats.cpp dialog.cpp discovery.cpp -o $@
# Story case markers (casemarkers.h, config case_markers): the ground cases on the HUD and their pins on the map, game-free.
CASEMARKERS_SRC = casemarkers_test.cpp casemarkers.cpp
CASEMARKERS_MUTANTS = CASEMARKERS_RANGE CASEMARKERS_PIN_KEEP CASEMARKERS_LOG_EVERY CASEMARKERS_MINE
build/casemarkers-test: $(CASEMARKERS_SRC) casemarkers.h | build
	$(CXX) $(FLAGS) $(CASEMARKERS_SRC) -o $@
casemarkers-test: build/casemarkers-test
	./build/casemarkers-test
	python3 -B mutants.py --sources "$(CASEMARKERS_SRC)" --prefix build/mutant-casemarkers- $(CASEMARKERS_MUTANTS) && echo KILLED $(words $(CASEMARKERS_MUTANTS)) case marker mutants
.PHONY: casemarkers-test
build/chat-test: chat_test.cpp chat.cpp chat.h serverinfo.cpp playerstats.cpp serverinfo.h playerstats.h dialog.cpp dialog.h ../world/json.h discovery.cpp | build
	$(CXX) $(FLAGS) -pthread chat_test.cpp chat.cpp serverinfo.cpp playerstats.cpp dialog.cpp discovery.cpp -o $@
build/quickchat-test: quickchat_test.cpp quickchat.cpp quickchat.h | build
	$(CXX) $(FLAGS) quickchat_test.cpp quickchat.cpp -o $@
build/serverinfo-test: serverinfo_test.cpp serverinfo.cpp playerstats.cpp serverinfo.h playerstats.h dialog.cpp dialog.h ../world/json.h discovery.cpp | build
	$(CXX) $(FLAGS) serverinfo_test.cpp serverinfo.cpp playerstats.cpp dialog.cpp discovery.cpp -o $@
# The debug menu (F7) and the shared command path; double.cpp for the command files' own parser.
DEBUGMENU_SRC = debugmenu_test.cpp debugmenu.cpp commands.cpp config.cpp dialog.cpp double.cpp puppet.cpp pose.cpp discovery.cpp $(SPAWNERS_PARTS) bodypool.cpp multiboss.cpp spawnreg.cpp
build/debugmenu-test: $(DEBUGMENU_SRC) debugmenu.h commands.h config.h dialog.h double.h spawners.h spawnreg.h spawnkinds.h trapopts.h assets.h | build
	$(CXX) $(FLAGS) $(DEBUGMENU_SRC) -o $@
build/notice-test: notice_test.cpp notice.cpp notice.h nametag.cpp nametag.h discovery.cpp ../core/core.cpp | build
	$(CXX) $(FLAGS) notice_test.cpp notice.cpp nametag.cpp discovery.cpp ../core/core.cpp -o $@
NOTICE_MUTANTS = NOTICE_BOUND NOTICE_WORLD NOTICE_GAP NOTICE_LIKE_ICON NOTICE_STORY_BOUND NOTICE_STORY_MERGE NOTICE_STORY_PRIORITY NOTICE_STORY_WORLD NOTICE_STORY_EXPIRE NOTICE_STORY_LONG
notice-test: build/notice-test
	./build/notice-test
	python3 -B mutants.py --sources "notice_test.cpp notice.cpp nametag.cpp discovery.cpp ../core/core.cpp" --prefix build/mutant-notice- $(NOTICE_MUTANTS)
.PHONY: notice-test
build/strand-notices-test: strand_notices_test.cpp strand_notices.cpp strand_notices.h ../world/json.h ../common/http.h ../common/http_client.h ../core/api.h nametag.cpp nametag.h discovery.cpp ../core/core.cpp | build
	$(CXX) $(FLAGS) strand_notices_test.cpp strand_notices.cpp nametag.cpp discovery.cpp ../core/core.cpp -o $@
build/controls-test: controls_test.cpp controls.cpp controls.h discovery.cpp | build
	$(CXX) $(FLAGS) controls_test.cpp controls.cpp discovery.cpp -o $@
build/voidout-test: voidout_test.cpp voidout.cpp voidout.h discovery.cpp fakexbox.h codepins.h buildsel.h | build
	$(CXX) $(FLAGS) voidout_test.cpp voidout.cpp discovery.cpp -o $@

robustness-test: build/double-test build/voidout-test
	./build/double-test
	./build/voidout-test
	python3 -B test_game_thread_mutants.py double voidout
	python3 -B mutants.py --sources "voidout_test.cpp voidout.cpp discovery.cpp" --prefix build/mutant-voidout-xbox- VOIDOUT_GROW_PINNED VOIDOUT_GROW_COUNT && echo KILLED the voidout grow mutants
.PHONY: robustness-test

RIDEPROMPT_SRC = rideprompt_test.cpp rideprompt.cpp passenger.cpp collide.cpp discovery.cpp
build/rideprompt-test: $(RIDEPROMPT_SRC) rideprompt.h collide.h codepins.h fakexbox.h | build
	$(CXX) $(FLAGS) $(RIDEPROMPT_SRC) -o $@
rideprompt-test: build/rideprompt-test
	./build/rideprompt-test
	python3 -B mutants.py --sources "$(RIDEPROMPT_SRC)" --prefix build/mutant-rideprompt- RIDEPROMPT_STALE RIDEPROMPT_TARGET RIDEPROMPT_WHY RIDEPROMPT_BACKING RIDEPROMPT_FOLLOWER RIDEPROMPT_FOLLOWER_KIND RIDEPROMPT_FOLLOWER_ACTOR RIDEPROMPT_FOLLOWER_REACH RIDEPROMPT_HELD_GATE RIDEPROMPT_HELD_ENTITY RIDEPROMPT_XBOX_BYTES
.PHONY: rideprompt-test
test: rideprompt-test

PASSENGER_SRC = passenger_test.cpp passenger.cpp collide.cpp discovery.cpp
build/passenger-test: $(PASSENGER_SRC) passenger.h collide.h codepins.h fakexbox.h | build
	$(CXX) $(FLAGS) $(PASSENGER_SRC) -o $@
passenger-test: build/passenger-test
	./build/passenger-test
	python3 -B mutants.py --sources "$(PASSENGER_SRC)" --prefix build/mutant-passenger-xbox- PASSENGER_XBOX_PINNED PASSENGER_PACK_ANY_RIDE PASSENGER_PACK_ONCE PASSENGER_PACK_GAMES_BITS PASSENGER_PACK_STALE PASSENGER_XBOX_WRONG_TABLE PASSENGER_XBOX_UNCHECKED PASSENGER_ONE_PLACE PASSENGER_ROOF_FLAT PASSENGER_RISE_NEVER PASSENGER_RISE_FOREVER PASSENGER_RISE_ASLEEP PASSENGER_RISE_NODS PASSENGER_RISE_AT_ONCE PASSENGER_BOTH_MOVE PASSENGER_SEAT_SHARED PASSENGER_TOP_SITS PASSENGER_SOLID_STAYS PASSENGER_SOLID_PIECES PASSENGER_SOLID_NEVER_BACK PASSENGER_SOLID_ANY_BODY PASSENGER_SOLID_STALE PASSENGER_STILL_LEGS PASSENGER_STILL_LEGS_KEPT PASSENGER_STILL_FALLS PASSENGER_STILL_RESTS PASSENGER_STILL_WALKS PASSENGER_STILL_ONCE PASSENGER_STILL_GAMES_FLAGS PASSENGER_STILL_STALE PASSENGER_STILL_WALK_ALWAYS PASSENGER_AWAKE_STALE && echo KILLED the passenger Xbox, pack and seat mutants
.PHONY: passenger-test
test: passenger-test

build/place-test: carry_place_test.cpp carry_place.cpp carry_place.h carry_visual.h structures.cpp discovery.cpp | build
	$(CXX) $(FLAGS) carry_place_test.cpp carry_place.cpp structures.cpp discovery.cpp -o $@

build/roads-test: roads_test.cpp roads.cpp roads.h discovery.cpp | build
	$(CXX) $(FLAGS) roads_test.cpp roads.cpp discovery.cpp -o $@
# The player's own strand (own_strand.h): a reader not wired into the mod yet.
build/own-strand-test: own_strand_test.cpp own_strand.cpp own_strand.h structures.cpp structures.h discovery.cpp | build
	$(CXX) $(FLAGS) own_strand_test.cpp own_strand.cpp structures.cpp discovery.cpp -o $@
# Received structures built (received.h, config build_received): the decision and the scan over fake memory.
RECEIVED_SRC = received_test.cpp received.cpp own_strand.cpp structures.cpp discovery.cpp
RECEIVED_MUTANTS = RECEIVED_EARLY_OPTION RECEIVED_OPTION RECEIVED_SERVER RECEIVED_BUILT RECEIVED_PLAYER RECEIVED_SAVED RECEIVED_REMOVAL RECEIVED_ONLINE RECEIVED_ONCE RECEIVED_RECHECK RECEIVED_PLACEMENT RECEIVED_AREA RECEIVED_RANGE RECEIVED_HOLD RECEIVED_IDENTITY RECEIVED_AGAIN RECEIVED_READBACK RECEIVED_ROLLBACK RECEIVED_XBOX_PLACEMENT RECEIVED_XBOX_AS_PINNED
build/received-test: $(RECEIVED_SRC) received.h own_strand.h structures.h image.h | build
	$(CXX) $(FLAGS) $(RECEIVED_SRC) -o $@
received-test: build/received-test
	./build/received-test
	python3 -B mutants.py --sources "$(RECEIVED_SRC)" --prefix build/mutant-received- $(RECEIVED_MUTANTS) && echo KILLED $(words $(RECEIVED_MUTANTS)) received mutants
.PHONY: received-test

# Offering the existing strand to a server (offer_strand.h, config offer_strand): which records and how, one at a time, the
# game's code and uploader checked; and the game's body.
OFFERSTRAND_SRC = offer_strand_test.cpp offer_strand.cpp received.cpp own_strand.cpp structures.cpp discovery.cpp
OFFERSTRAND_MUTANTS = OFFER_SIGNATURE OFFER_IDENTITY OFFER_XBOX_BYTES
build/offer-strand-test: offer_strand_test.cpp offer_strand.cpp offer_strand.h codepins.h fakexbox.h received.cpp received.h own_strand.cpp own_strand.h structures.cpp structures.h discovery.cpp | build
	$(CXX) $(FLAGS) offer_strand_test.cpp offer_strand.cpp received.cpp own_strand.cpp structures.cpp discovery.cpp -o $@

build/carts-test: carts_test.cpp carts.cpp carts.h carry_place.cpp carry_place.h discovery.cpp | build
	$(CXX) $(FLAGS) carts_test.cpp carts.cpp carry_place.cpp discovery.cpp -o $@
build/pickuptarget-test: pickuptarget_test.cpp pickuptarget.cpp pickuptarget.h discovery.cpp | build
	$(CXX) $(FLAGS) pickuptarget_test.cpp pickuptarget.cpp discovery.cpp -o $@
.PHONY: pickuptarget-test
pickuptarget-test: build/pickuptarget-test
	./build/pickuptarget-test
build/bts-test: bts_test.cpp bts.cpp bts.h census.h discovery.cpp | build
	$(CXX) $(FLAGS) bts_test.cpp bts.cpp discovery.cpp -o $@
# The actor census (census.h, tickcensus.h) and the entity registry on it (entityreg.h): one cap, bad entries, the readers' forms, one build per tick, identities, world events, the listener's place.
CENSUS_SRC = census_test.cpp enemies.cpp bts.cpp groupscan.cpp signals.cpp nametag.cpp hudmarkers.cpp cargolabels.cpp carts.cpp carry_place.cpp discovery.cpp ../core/core.cpp
CENSUS_MUTANTS = CENSUS_CAP CENSUS_SPAN CENSUS_BYPOSITION TICKCENSUS_STALE TICKCENSUS_EVERY BTS_UUIDLESS GROUPSCAN_LISTID ENTITYREG_ANY_VERSION ENTITYREG_UNBOUNDED ENTITYREG_RAW_REF ENTITYREG_STALE_INDEX ENTITYREG_TRUST_ADDRESS
build/census-test: $(CENSUS_SRC) census.h tickcensus.h entityreg.h enemies.h bts.h groupscan.h carts.h | build
	$(CXX) $(FLAGS) $(CENSUS_SRC) -o $@
.PHONY: census-test
census-test: build/census-test
	./build/census-test
	python3 -B mutants.py --sources "$(CENSUS_SRC)" --prefix build/mutant-census- $(CENSUS_MUTANTS) && echo KILLED $(words $(CENSUS_MUTANTS)) census mutants
test: census-test

# The tick profiler (tickstages.h): each feature's call a stage of its own, values per tick, the costliest stage first.
TICKSTAGES_MUTANTS = TICKSTAGES_FULL_CALL TICKSTAGES_NO_RESUME TICKSTAGES_BY_NAME
build/tickstages-test: tickstages_test.cpp tickstages.h ../common/test_support.h | build
	$(CXX) $(FLAGS) tickstages_test.cpp -o $@
.PHONY: tickstages-test
tickstages-test: build/tickstages-test
	./build/tickstages-test
	python3 -B mutants.py --sources "tickstages_test.cpp" --prefix build/mutant-tickstages- $(TICKSTAGES_MUTANTS) && echo KILLED $(words $(TICKSTAGES_MUTANTS)) tickstages mutants
test: tickstages-test
# The driven follower's rules (drivefollow.h): the owner's stream with prediction, the controller over a simulated path, the snap rule, hand-over.
DRIVEFOLLOW_SRC = drivefollow_test.cpp drivefollow.cpp
DRIVEFOLLOW_MUTANTS = DRIVEFOLLOW_UNSEEN_OFF DRIVEFOLLOW_TRACK_ORDER DRIVEFOLLOW_EXTRAPOLATE_FOREVER DRIVEFOLLOW_INPUTS_STALE DRIVEFOLLOW_NO_BIAS_CLAMP DRIVEFOLLOW_NO_CORR_CLAMP DRIVEFOLLOW_CORR_SIGN DRIVEFOLLOW_NO_DV_CLAMP DRIVEFOLLOW_LAT_PUSH DRIVEFOLLOW_NO_YAW_CLAMP DRIVEFOLLOW_SNAP_ANGLE DRIVEFOLLOW_SNAP_STUCK DRIVEFOLLOW_CLEAR_PORTER DRIVEFOLLOW_CLEAR_VEHICLES DRIVEFOLLOW_NO_SETTLE DRIVEFOLLOW_LOCAL_DRIVES DRIVEFOLLOW_NO_HANDOVER DRIVEFOLLOW_NO_TRIM DRIVEFOLLOW_CHOOSE_FAR DRIVEFOLLOW_CHOOSE_NO_CAP DRIVEFOLLOW_CARRIED_STALL DRIVEFOLLOW_YAW_BEFORE_SIGN DRIVEFOLLOW_NO_REST DRIVEFOLLOW_ATTACH_NO_INPUTS DRIVEFOLLOW_WAIT_FOR_COPY DRIVEFOLLOW_READY_BLANK DRIVEFOLLOW_STAMP_NOW
build/drivefollow-test: $(DRIVEFOLLOW_SRC) drivefollow.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(DRIVEFOLLOW_SRC) -o $@
.PHONY: drivefollow-test
drivefollow-test: build/drivefollow-test
	./build/drivefollow-test
	python3 -B mutants.py --sources "$(DRIVEFOLLOW_SRC)" --prefix build/mutant-drivefollow- $(DRIVEFOLLOW_MUTANTS) && echo KILLED $(words $(DRIVEFOLLOW_MUTANTS)) driven follower mutants
test: drivefollow-test
# The payload of the DRIVE datagrams (drivewire.h): the owner's inputs and chassis velocities.
DRIVEWIRE_SRC = drivewire_test.cpp drivewire.cpp drivefollow.cpp
DRIVEWIRE_MUTANTS = DRIVEWIRE_SIZE DRIVEWIRE_VERSION DRIVEWIRE_INPUTS DRIVEWIRE_RANGE DRIVEWIRE_EXTRA DRIVEWIRE_PLAIN
build/drivewire-test: $(DRIVEWIRE_SRC) drivewire.h drivefollow.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(DRIVEWIRE_SRC) -o $@
.PHONY: drivewire-test
drivewire-test: build/drivewire-test
	./build/drivewire-test
	python3 -B mutants.py --sources "$(DRIVEWIRE_SRC)" --prefix build/mutant-drivewire- $(DRIVEWIRE_MUTANTS) && echo KILLED $(words $(DRIVEWIRE_MUTANTS)) drive payload mutants
test: drivewire-test
DRIVENATIVE_SRC = drivenative_test.cpp discovery.cpp
DRIVENATIVE_MUTANTS = DRIVE_STALE_NATIVE DRIVE_MODEL_UNCHECKED DRIVE_XBOX_AS_PINNED DRIVE_ENGINE_STATE DRIVE_ENGINE_FLAGS DRIVE_CONTROLLER_NO_ADDREF DRIVE_NPC_XBOX
build/drivenative-test: $(DRIVENATIVE_SRC) drivenative.h drivefollow.h drivepins.h codepins.h fakexbox.h image.h | build
	$(CXX) $(FLAGS) $(DRIVENATIVE_SRC) -o $@
.PHONY: drivenative-test
drivenative-test: build/drivenative-test
	./build/drivenative-test
	python3 -B mutants.py --sources "$(DRIVENATIVE_SRC)" --prefix build/mutant-drivenative- $(DRIVENATIVE_MUTANTS)
test: drivenative-test
# A feature whose game functions do not match the build goes off alone (featureoff.h, docs/design/feature-off.md).
FEATUREOFF_MUTANTS = FEATUREOFF_NO_CORE FEATUREOFF_NO_DEPENDENTS FEATUREOFF_REPEATS
build/featureoff-test: featureoff_test.cpp featureoff.h modstatus.cpp modstatus.h featuretext.h hudtext.cpp hudtext.h ../common/test_support.h | build
	$(CXX) $(FLAGS) featureoff_test.cpp modstatus.cpp hudtext.cpp -o $@
.PHONY: featureoff-test
featureoff-test: build/featureoff-test
	./build/featureoff-test
	python3 -B mutants.py --sources "featureoff_test.cpp modstatus.cpp hudtext.cpp" --prefix build/mutant-featureoff- $(FEATUREOFF_MUTANTS) && echo KILLED $(words $(FEATUREOFF_MUTANTS)) featureoff mutants
test: featureoff-test
# A feature's state held by the runtime but declared in its own header (featurestate.h): made once on first use, gone with the runtime.
FEATURESTATE_MUTANTS = FEATURESTATE_KEPT FEATURESTATE_EVERY_USE
build/featurestate-test: featurestate_test.cpp featurestate.h ../common/test_support.h | build
	$(CXX) $(FLAGS) featurestate_test.cpp -o $@
.PHONY: featurestate-test
featurestate-test: build/featurestate-test
	./build/featurestate-test
	python3 -B mutants.py --sources "featurestate_test.cpp" --prefix build/mutant-featurestate- $(FEATURESTATE_MUTANTS) && echo KILLED $(words $(FEATURESTATE_MUTANTS)) featurestate mutants
test: featurestate-test

# Shared BTs (bts.h): gazers, fights, catchers matched by key and kept at fixed places.
BTS_MUTANTS = BT_UNSEEN BT_ECHO BT_DYNAMIC BT_MASS BT_ALL_ALIVE BT_HEAL BT_KILL BT_HURT_ECHO BT_ORDINAL BT_SLOTS BT_CAUSE_LOST BT_HP_DYNAMIC BT_HP_SKIP BT_HP_NOISE BT_HP_GAP BT_HP_NEAR BT_HP_HOLD BT_HP_ZERO BT_HP_MUTE BT_HP_RAISE BT_HP_ADDS BT_HP_ECHO BT_HP_STALE BTS_PIN_STEAM_BYTES
bts-test: build/bts-test
	./build/bts-test
	python3 -B mutants.py --sources "bts_test.cpp bts.cpp discovery.cpp" --prefix build/mutant-bts- $(BTS_MUTANTS) && echo KILLED $(words $(BTS_MUTANTS)) BT mutants
game-thread-test: bts-test
.PHONY: bts-test
build/enemies-test: enemies_test.cpp enemies.cpp enemies.h census.h discovery.cpp | build
	$(CXX) $(FLAGS) enemies_test.cpp enemies.cpp discovery.cpp -o $@
# Shared MULE downs (enemies.h): the sync rules, and the mod's clones (one key for all) left out of them.
ENEMIES_MUTANTS = ENEMY_KIND ENEMY_CAMP_WARY ENEMY_CAMP_ECHO ENEMY_ECHO ENEMY_HASTY ENEMY_ALL_UP ENEMY_TWICE ENEMY_CAMP_TWICE ENEMY_CLONES ENEMY_CLONE_FLAG
enemies-test: build/enemies-test
	./build/enemies-test
	python3 -B mutants.py --sources "enemies_test.cpp enemies.cpp discovery.cpp" --prefix build/mutant-enemies- $(ENEMIES_MUTANTS) && echo KILLED $(words $(ENEMIES_MUTANTS)) enemies mutants
game-thread-test: enemies-test
.PHONY: enemies-test
# A dead MULE's corpse in group play (corpse.h): the sender's edges, the receiver's table, what this game does to its copy.
CORPSE_SRC = corpse_test.cpp corpse.cpp discovery.cpp
CORPSE_MUTANTS = CORPSE_VALUES CORPSE_UNLOADED CORPSE_ECHO CORPSE_GONE_HASTY CORPSE_STALE CORPSE_GONE_FINAL CORPSE_CARRIED_HERE CORPSE_LYING_DOWN CORPSE_PIN_STEAM_BYTES
build/corpse-test: $(CORPSE_SRC) corpse.h discovery.h | build
	$(CXX) $(FLAGS) $(CORPSE_SRC) -o $@
corpse-test: build/corpse-test
	./build/corpse-test
	python3 -B mutants.py --sources "$(CORPSE_SRC)" --prefix build/mutant-corpse- $(CORPSE_MUTANTS) && echo KILLED $(words $(CORPSE_MUTANTS)) corpse mutants
.PHONY: corpse-test
test: corpse-test
# The baggage can-move gate (baggagegate.h): the rule, the pins and the detour's bytes over a fake code space.
BAGGAGEGATE_SRC = baggagegate_test.cpp baggagegate.cpp codepatch.cpp hotload.cpp discovery.cpp
BAGGAGEGATE_MUTANTS = BAGGAGEGATE_POST BAGGAGEGATE_OFF BAGGAGEGATE_AUTHORITY BAGGAGEGATE_BACK BAGGAGEGATE_SPLIT_POST BAGGAGEGATE_XBOX_STORE BAGGAGEGATE_FORCED
build/baggagegate-test: $(BAGGAGEGATE_SRC) baggagegate.h codepatch.h codepatch_fake.h codepins.h discovery.h hotload.h fakexbox.h | build
	$(CXX) $(FLAGS) $(BAGGAGEGATE_SRC) -o $@
baggagegate-test: build/baggagegate-test
	./build/baggagegate-test
	python3 -B mutants.py --sources "$(BAGGAGEGATE_SRC)" --prefix build/mutant-baggagegate- $(BAGGAGEGATE_MUTANTS) && echo KILLED $(words $(BAGGAGEGATE_MUTANTS)) baggage gate mutants
.PHONY: baggagegate-test
test: baggagegate-test
# A camp's scan poles left silent (poles.h): the pins and the detour's bytes over a fake code space.
POLES_SRC = poles_test.cpp poles.cpp codepatch.cpp hotload.cpp discovery.cpp
POLES_MUTANTS = POLES_BACK
build/poles-test: $(POLES_SRC) poles.h buildsel.h codepatch.h codepatch_fake.h codepins.h discovery.h hotload.h fakexbox.h wrapguard.h | build
	$(CXX) $(FLAGS) $(POLES_SRC) -o $@
poles-test: build/poles-test
	./build/poles-test
	python3 -B mutants.py --sources "$(POLES_SRC)" --prefix build/mutant-poles- $(POLES_MUTANTS) && echo KILLED $(words $(POLES_MUTANTS)) scan pole mutant
.PHONY: poles-test
test: poles-test
# What the MULEs of the world come to know of a player they leave alone (muletold.h): the held notices, the pins and the detour's bytes.
MULETOLD_SRC = muletold_test.cpp muletold.cpp codepatch.cpp hotload.cpp discovery.cpp
MULETOLD_MUTANTS = MULETOLD_ONE_ENTRY MULETOLD_BACK MULETOLD_ANY_KIND MULETOLD_EVERY_STORE
build/muletold-test: $(MULETOLD_SRC) muletold.h codepatch.h codepatch_fake.h codepins.h discovery.h fakexbox.h hotload.h wrapguard.h | build
	$(CXX) $(FLAGS) $(MULETOLD_SRC) -o $@
muletold-test: build/muletold-test
	./build/muletold-test
	python3 -B mutants.py --sources "$(MULETOLD_SRC)" --prefix build/mutant-muletold- $(MULETOLD_MUTANTS) && echo KILLED $(words $(MULETOLD_MUTANTS)) mutants of what MULEs are told
.PHONY: muletold-test
test: muletold-test
# A carried case lost in a voidout (voidoutlost_rules.h): new local craters only, window, reach, once per case.
VOIDOUTLOST_SRC = voidoutlost_rules_test.cpp
VOIDOUTLOST_MUTANTS = VOIDOUTLOST_REMOTE_COUNTS VOIDOUTLOST_TWICE VOIDOUTLOST_FAR VOIDOUTLOST_WINDOW VOIDOUTLOST_HISTORY VOIDOUTLOST_MARGIN VOIDOUTLOST_LOAD VOIDOUTLOST_3D VOIDOUTLOST_WHY_DOWN VOIDOUTLOST_REPORT_TWICE
build/voidoutlost-rules-test: $(VOIDOUTLOST_SRC) voidoutlost_rules.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(VOIDOUTLOST_SRC) -o $@
voidoutlost-rules-test: build/voidoutlost-rules-test
	./build/voidoutlost-rules-test
	python3 -B mutants.py --sources "$(VOIDOUTLOST_SRC)" --prefix build/mutant-voidoutlost- $(VOIDOUTLOST_MUTANTS) && echo KILLED $(words $(VOIDOUTLOST_MUTANTS)) voidout lost cargo mutants
.PHONY: voidoutlost-rules-test
test: voidoutlost-rules-test
# Thrown items on the other screens and the war sections' shells (throwrules.h): the payload, the per-source table, whose hit, the launcher authority.
THROWRULES_SRC = throwrules_test.cpp throwrules.cpp
THROWRULES_MUTANTS = THROW_NAN THROW_IMPACT THROW_PUPPET THROW_PREDICT_CAP THROW_FAR THROW_DEDUPE THROW_STALE THROW_RETAIN THROW_TOMBSTONE THROW_UNKNOWN_OWNER THROW_SOURCE_IDLE THROW_CREDIT_AMBIGUOUS THROW_HOLD THROW_FREEZE_AUTH THROW_SHELL_ANY THROW_CHAN_MAGIC THROW_CHAN_TURN THROW_CHAN_CAP THROW_CHAN_SOURCE
build/throwrules-test: $(THROWRULES_SRC) throwrules.h | build
	$(CXX) $(FLAGS) $(THROWRULES_SRC) -o $@
throwrules-test: build/throwrules-test
	./build/throwrules-test
	python3 -B mutants.py --sources "$(THROWRULES_SRC)" --prefix build/mutant-throwrules- $(THROWRULES_MUTANTS) && echo KILLED $(words $(THROWRULES_MUTANTS)) throw rules mutants
.PHONY: throwrules-test
test: throwrules-test
# Receiver-only visual prop placement and cleanup for received throws (throwprops.h): exact pre-existing safe descriptors,
# fail-closed on unsupported resources (including WarShell), identity, range, lifespan, caps, cleanup, world change, code pin.
THROWPROPS_SRC = throwprops_test.cpp throwprops.cpp throwrules.cpp held.cpp discovery.cpp
THROWPROPS_MUTANTS = THROWPROP_OFF THROWPROP_WAR_GATE THROWPROP_BURST THROWPROP_BURST_END THROWPROP_SELF THROWPROP_UNSUPPORTED THROWPROP_ENDED THROWPROP_LIFESPAN THROWPROP_POSE THROWPROP_RANGE THROWPROP_CAP THROWPROP_ALIVE THROWPROP_PLACE_FAIL THROWPROP_CLEANUP THROWPROP_WORLD_CHANGE THROWPROP_LOAD_TIMEOUT THROWPROP_QUAT_FALLBACK
build/throwprops-test: $(THROWPROPS_SRC) throwprops.h throwrules.h held.h codepins.h discovery.h puppet.h throwsend.h warshell.h | build
	$(CXX) $(FLAGS) $(THROWPROPS_SRC) -o $@
throwprops-test: build/throwprops-test
	./build/throwprops-test
	python3 -B mutants.py --sources "$(THROWPROPS_SRC)" --prefix build/mutant-throwprops- $(THROWPROPS_MUTANTS) && echo KILLED $(words $(THROWPROPS_MUTANTS)) throw props mutants
.PHONY: throwprops-test
test: throwprops-test
# War shells (warshell.h): the fire's authoritative chain, the authority gate, the flight tracker, and the observation detour's
# pin and trampoline over a fake code space, with mutants.
WARSHELL_SRC = warshell_test.cpp warshell.cpp throwrules.cpp detour.cpp codepatch.cpp hotload.cpp discovery.cpp
WARSHELL_MUTANTS = WARSHELL_HOLD_OFF WARSHELL_HOLD_STALE WARSHELL_HOLD_SENDER WARSHELL_HOLD_RANGE WARSHELL_HOLD_LOCATOR WARSHELL_HOLD_TAG WARSHELL_OFF WARSHELL_TAG WARSHELL_BURST WARSHELL_EFFECT_VTABLE WARSHELL_LOOK_VTABLE WARSHELL_LAUNCHERS_CAP WARSHELL_ACTOR_VTABLE WARSHELL_UNIT_VTABLE WARSHELL_SHELL_VTABLE WARSHELL_FIELDS WARSHELL_AREA WARSHELL_AUTHORITY WARSHELL_RANGE WARSHELL_LIFECYCLE WARSHELL_CAP WARSHELL_QUEUE_CAP WARSHELL_TRAMPOLINE
build/warshell-test: $(WARSHELL_SRC) warshell.h codepatch.h codepatch_fake.h codepins.h detour.h discovery.h throwrules.h | build
	$(CXX) $(FLAGS) $(WARSHELL_SRC) -o $@
warshell-test: build/warshell-test
	./build/warshell-test
	python3 -B mutants.py --sources "$(WARSHELL_SRC)" --prefix build/mutant-warshell- $(WARSHELL_MUTANTS) && echo KILLED $(words $(WARSHELL_MUTANTS)) war shell mutants
.PHONY: warshell-test
test: warshell-test
# Player throwables (throwsend.h): the native ejector's chain, the own-authoritative gate, the flight tracker, and the
# observation detour's pin and trampoline over a fake code space, with mutants.
THROWSEND_SRC = throwsend_test.cpp throwsend.cpp throwrules.cpp detour.cpp codepatch.cpp hotload.cpp discovery.cpp
THROWSEND_MUTANTS = THROWSEND_OFF THROWSEND_ONLINE THROWSEND_SAM THROWSEND_OWN THROWSEND_KIND THROWSEND_RANGE THROWSEND_LIVE THROWSEND_VTABLE THROWSEND_THROWER THROWSEND_FIELDS THROWSEND_LIFECYCLE THROWSEND_CAP THROWSEND_QUEUE_CAP THROWSEND_TRAMPOLINE THROWSEND_XBOX_ENTRY
build/throwsend-test: $(THROWSEND_SRC) throwsend.h codepatch.h codepatch_fake.h codepins.h detour.h discovery.h throwrules.h fakexbox.h | build
	$(CXX) $(FLAGS) $(THROWSEND_SRC) -o $@
throwsend-test: build/throwsend-test
	./build/throwsend-test
	python3 -B mutants.py --sources "$(THROWSEND_SRC)" --prefix build/mutant-throwsend- $(THROWSEND_MUTANTS) && echo KILLED $(words $(THROWSEND_MUTANTS)) throw send mutants
.PHONY: throwsend-test
test: throwsend-test
ENEMYPOS_SRC = enemy_poses_test.cpp enemy_poses.cpp enemies.cpp discovery.cpp ../core/core.cpp
# Cheaper bodies far away (bodylod.h): the margins, the game's own values put back, hidden bodies as far players.
BODYLOD_SRC = bodylod_test.cpp bodylod.cpp
BODYLOD_MUTANTS = BODYLOD_FLAP BODYLOD_MARGIN BODYLOD_FORGET BODYLOD_UNKNOWN BODYLOD_DRAWN BODYLOD_LAB BODYLOD_SHADOW_FRESH BODYLOD_OWN BODYLOD_RESTORE BODYLOD_MINLOD_ALWAYS BODYLOD_MINLOD_NO_AGAIN
build/bodylod-test: $(BODYLOD_SRC) bodylod.h | build
	$(CXX) $(FLAGS) $(BODYLOD_SRC) -o $@
# Footpaths walked together in group play (groupfootpaths.h): the road manager's ask-again byte, the server's read.
FOOTPATHS_SRC = groupfootpaths_test.cpp groupfootpaths.cpp discovery.cpp ../core/core.cpp $(CODEPATCH_LIB)
build/groupfootpaths-test: $(FOOTPATHS_SRC) groupfootpaths.h fakexbox.h discovery.h ../world/json.h | build
	$(CXX) $(FLAGS) -pthread $(FOOTPATHS_SRC) -o $@
footpaths-test: build/groupfootpaths-test
	./build/groupfootpaths-test
	python3 -B mutants.py --sources "$(FOOTPATHS_SRC)" --prefix build/mutant-footpaths- GROUPFOOTPATHS_CODE GROUPFOOTPATHS_STATE GROUPFOOTPATHS_BUSY GROUPFOOTPATHS_FULL GROUPFOOTPATHS_COOLDOWN && echo KILLED 5 footpath mutants
.PHONY: footpaths-test
bodylod-test: build/bodylod-test
	./build/bodylod-test
	python3 -B mutants.py --sources "$(BODYLOD_SRC)" --prefix build/mutant-bodylod- $(BODYLOD_MUTANTS) && echo KILLED $(words $(BODYLOD_MUTANTS)) body detail mutants
.PHONY: bodylod-test
# A unit's pool of bodies (bodypool.h): free bodies destroyed, pending and stale ones waited for.
BODYPOOL_SRC = bodypool_test.cpp bodypool.cpp discovery.cpp ../core/core.cpp
BODYPOOL_MUTANTS = BODYPOOL_SERIAL_ROW BODYPOOL_UUID_ROW BODYPOOL_PENDING BODYPOOL_STALE BODYPOOL_KEEP_FREE BODYPOOL_VERIFY BODYPOOL_COMING BODYPOOL_SERIAL_FIXED BODYPOOL_SERIAL_UNCHECKED BODYPOOL_SERIAL_KEY BODYPOOL_SERIAL_ZERO BODYPOOL_PIN_STEAM_BYTES
build/bodypool-test: $(BODYPOOL_SRC) bodypool.h discovery.h | build
	$(CXX) $(FLAGS) $(BODYPOOL_SRC) -o $@
.PHONY: bodypool-test
bodypool-test: build/bodypool-test
	./build/bodypool-test
	python3 -B mutants.py --sources "$(BODYPOOL_SRC)" --prefix build/mutant-bodypool- $(BODYPOOL_MUTANTS) && echo KILLED $(words $(BODYPOOL_MUTANTS)) body pool mutants
test: bodypool-test
# Open-world spawner lab commands (spawners.h): catcherat, catcherat_move, catcherat_end, mulereinforce, mulerelease, catcherkeep, catcherkept, catcherfar, catcherfar_drop, humaninv, warriorat, warriorrelease, warriorkeep, warriorkept, warriorrestore, warriordrop, warriorbody.
HIGGS_SRC = higgs_test.cpp $(SPAWNERS_PARTS) bodypool.cpp multiboss.cpp discovery.cpp ../core/core.cpp
HIGGS_MUTANTS = HIGGS_LOCATOR_SET HIGGS_OWN_LOCATOR HIGGS_BODY_POOL HIGGS_LIFE_SCALE HIGGS_GROUND_RING HIGGS_GATE HIGGS_REPLAY HIGGS_WORLD HIGGS_POOL HIGGS_SAME HIGGS_ARRAY HIGGS_HOLD_OBJECT HIGGS_HOLD_REF HIGGS_BODY HIGGS_OWNED HIGGS_RELEASE HIGGS_DROP_LIVE HIGGS_UNLIST HIGGS_UUID HIGGS_RESTORE_REF HIGGS_RESTORE_SLOT HIGGS_PHASE HIGGS_ROOM HIGGS_POINTERS HIGGS_RING HIGGS_PINS HIGGS_FRESH HIGGS_WEAPON_AT HIGGS_WEAPON_AFTER HIGGS_WEAPON_KEEP HIGGS_WEAPON_RESTORE HIGGS_WEAPON_DROP HIGGS_STREAMED HIGGS_LOCATOR HIGGS_FALL HIGGS_LIFT HIGGS_SERIAL_FIXED HIGGS_SERIAL_UNCHECKED HIGGS_CLONE_POOL HIGGS_CLONE_DEFAULT HIGGS_CLONE_UUID HIGGS_CLONE_UNLIST HIGGS_CLONE_RELEASE HIGGS_CLONE_RANGE HIGGS_CLONE_PENDING HIGGS_CLONE_LIMIT HIGGS_HOLD_RING
build/higgs-test: $(HIGGS_SRC) spawners.h spawners_internal.h bodypool.h discovery.h | build
	$(CXX) $(FLAGS) $(HIGGS_SRC) -o $@
.PHONY: higgs-test
higgs-test: build/higgs-test
	./build/higgs-test
	python3 -B mutants.py --sources "$(HIGGS_SRC)" --prefix build/mutant-higgs- $(HIGGS_MUTANTS) && echo KILLED $(words $(HIGGS_MUTANTS)) Higgs mutants
test: higgs-test
SPAWNERS_SRC = spawners_test.cpp $(SPAWNERS_PARTS) bodypool.cpp multiboss.cpp discovery.cpp ../core/core.cpp
SPAWNERS_MUTANTS = SPAWNERS_LAB_ONLY WARRIOR_AT_SCAN SPAWNERS_PATH_GUARD SPAWNERS_GHOST_SOURCE SPAWNERS_GHOST_WORLD SPAWNERS_GHOST_ONE SPAWNERS_GHOST_LIVE WARRIOR_LEDGER WARRIOR_CAMP WARRIOR_INPUT WARRIOR_LIMIT WARRIOR_LAB WARRIOR_THREAD WARRIOR_LOADED WARRIOR_CLASS WARRIOR_TYPE WARRIOR_CONFIG WARRIOR_BODY WARRIOR_POOL WARRIOR_AMBIGUOUS WARRIOR_ROOM WARRIOR_NATIVE_ROOM WARRIOR_PATH WARRIOR_FORWARD WARRIOR_LOOKUP WARRIOR_OWNED WARRIOR_LISTS WARRIOR_RELEASE WARRIOR_WORLD WARRIOR_INVENTORY_LOOKUP SPAWNERS_RESTORE_RECEIPT SPAWNERS_RESTORE_MANAGERS SPAWNERS_RESTORE_BUSY SPAWNERS_RESTORE_ROOTS SPAWNERS_RESTORE_RECORD SPAWNERS_GATE SPAWNERS_ORDER SPAWNERS_RUNNING SPAWNERS_CLEARED SPAWNERS_OUTSIDE SPAWNERS_UNLOADED SPAWNERS_RESTORE SPAWNERS_TYPE SPAWNERS_END_MODE SPAWNERS_NULL_IDS SPAWNERS_FREE SPAWNERS_ROOM SPAWNERS_LISTS SPAWNERS_ROUTE SPAWNERS_HASH SPAWNERS_CAMP SPAWNERS_SPHERES SPAWNERS_USABLE SPAWNERS_FAR_BUSY SPAWNERS_FAR_INTACT SPAWNERS_FAR_RESTORE SPAWNERS_FAR_POINT SPAWNERS_FAR_UNLIST SPAWNERS_FAR_FIGHT SPAWNERS_KEEP_REF SPAWNERS_FAR_SCENE SPAWNERS_FAR_BOSS SPAWNERS_SCENE_VTABLE SPAWNERS_SCENE_FACT SPAWNERS_MISSION_RULE SPAWNERS_MISSION_REPLAY SPAWNERS_MISSION_CHECK SPAWNERS_KEEP_NEAR SPAWNERS_ARENA_REF SPAWNERS_ARENA_DROP SPAWNERS_RESTORE_HELD SPAWNERS_RESTORE_UNLIST SPAWNERS_FAR_BODY SPAWNERS_ARENA_BOSS SPAWNERS_TRAP_KEY SPAWNERS_CLEANUP_GATE SPAWNERS_NO_FIGHT_RAN SPAWNERS_END_ANY SPAWNERS_KEEP_WORLD SPAWNERS_MULES_LOAD SPAWNERS_MULES_ALL SPAWNERS_RESTORE_INTACT SPAWNERS_UNLIST_GUARD SPAWNERS_DROP_RESTORED SPAWNERS_DROP_FIGHT SPAWNERS_ARENA_SOURCE SPAWNERS_ARENA_DATA SPAWNERS_ARENA_PARAMETER SPAWNERS_ARENA_RELEASE SPAWNERS_ARENA_VERIFY SPAWNERS_ARENA_LINKS SPAWNERS_ARENA_ORDER SPAWNERS_FAR_RELEASED SPAWNERS_FAR_RECREATE SPAWNERS_AT_PARAMETER SPAWNERS_AT_ACTOR SPAWNERS_ARENA_PARAM_HOLD SPAWNERS_RESTORE_PARAMETER SPAWNERS_DROP_PARAMETER SPAWNERS_FAR_PARAMETER SPAWNERS_FAR_LINKS SPAWNERS_FAR_SET SPAWNERS_FAR_ACTOR SPAWNERS_END_KIND SPAWNERS_END_OURS SPAWNERS_END_RESOLVE SPAWNERS_END_VERIFY WARRIOR_KEEP_GATE WARRIOR_AT_KEPT WARRIOR_POINTERS WARRIOR_KEPT_INTACT WARRIOR_KEEP_MISSING WARRIOR_KEEP_REF WARRIOR_RESTORE_INTACT WARRIOR_RESTORE_UUID WARRIOR_RESTORE_RECEIPT WARRIOR_DROP_OWNED WARRIOR_DROP_LIVE WARRIOR_DROP_UNLIST WARRIOR_DROP_CHANGED WARRIOR_BODY_OWNED WARRIOR_BODY_ONCE WARRIOR_BODY_STREAM WARRIOR_LOWLOD WARRIOR_RESTORE_SLOTS WARRIOR_RESTORE_SLOT_REF WARRIOR_RESTORE_OTHER WARRIOR_RESTORE_UNHELD WARRIOR_RESTORE_HANDLE WARRIOR_RESTORE_LINK WARRIOR_RESTORE_LINK_ANY WARRIOR_DROP_SLOTS WARRIOR_RESTORE_NESTED WARRIOR_KEEP_NESTED WARRIOR_SLOT_ARRAY SPAWNERS_FAR_WORLD SPAWNERS_GIVEBACK_TYPE SPAWNERS_RESTORE_STALE SPAWNERS_RESTORE_TWIN SPAWNERS_FAR_BODY_OBJECT SPAWNERS_KEYED_ROOM SPAWNERS_KEYED_RECORD SPAWNERS_END_MANY SPAWNERS_END_ONE_OURS SPAWNERS_END_ONE_ALL SPAWNERS_KEYED_WORLD SPAWNERS_FAR_SHARED_MOVE SPAWNERS_FAR_STANDIN SPAWNERS_DROP_BUSY SPAWNERS_DROP_SHARED SPAWNERS_DROP_FIRST SPAWNERS_GIVEBACK_FIRST WARRIOR_WEAPON_CONFIG WARRIOR_WEAPON_ACTOR WARRIOR_WEAPON_SET WARRIOR_WEAPON_HOLD WARRIOR_WEAPON_BODY WARRIOR_WEAPON_TABLE WARRIOR_WEAPON_COMPLETE WARRIOR_WEAPON_ZERO WARRIOR_WEAPON_FORCED WARRIOR_WEAPON_KEEP_REF WARRIOR_WEAPON_REGISTER_TWICE WARRIOR_WEAPON_ENTITY WARRIOR_WEAPON_REGISTER_VERIFY WARRIOR_WEAPON_UNREGISTER WARRIOR_WEAPON_UNREGISTER_OURS WARRIOR_WEAPON_ENTITY_GUARD WARRIOR_WEAPON_DEFAULT WARRIOR_WEAPON_STREAM_LOADED WARRIOR_WEAPON_STREAM_CLOSE WARRIOR_WEAPON_STREAM_CLASS SPAWNERS_PATH_FOLLOW SPAWNERS_PATH_NEAR SPAWNERS_PATH_BACK SPAWNERS_PATH_STALE SPAWNERS_PATH_WORD SPAWNERS_PATH_KEEP SPAWNERS_PATH_PORTER SPAWNERS_PATH_BEYOND SPAWNERS_HOLD_GLOBAL SPAWNERS_HOLD_WORLD SPAWNERS_HOLD_RECORD SPAWNERS_HOLD_FREE SPAWNERS_HOLD_AGAIN SPAWNERS_FOLLOW_LINE WARRIOR_NODES_KEPT WARRIOR_NODES_FAR WARRIOR_OWN_PATH_BORROWS SPAWNERS_ROUTE_WRAP SPAWNERS_ROUTE_STAY SPAWNERS_PIN_BUILD SPAWNERS_PIN_STEAM_BYTES SPAWNERS_MISSION_RECORDS SPAWNERS_END_MESSAGE SPAWNERS_COLLECTION_REF SPAWNERS_COLLECTION_INDEX SPAWNERS_LOD_FLAG SPAWNERS_FIGHT_FIRST BUILDSEL_RECORDS_TABLE
build/spawners-test: $(SPAWNERS_SRC) spawners.h spawners_internal.h multiboss.h discovery.h buildsel.h codepins.h fakexbox.h xboxpins_test.h | build
	$(CXX) $(FLAGS) $(SPAWNERS_SRC) -o $@
.PHONY: spawners-test
spawners-test: build/spawners-test
	./build/spawners-test
	python3 -B mutants.py --sources "$(SPAWNERS_SRC)" --prefix build/mutant-spawners- $(SPAWNERS_MUTANTS) && echo KILLED $(words $(SPAWNERS_MUTANTS)) spawner mutants
test: spawners-test

# The replay hooks' sites per build (replayhooks.h).
REPLAYHOOKS_SRC = replayhooks_test.cpp replayhooks.cpp orders.cpp discovery.cpp
REPLAYHOOKS_MUTANTS = REPLAYHOOKS_XBOX_AS_PINNED REPLAYHOOKS_XBOX_TARGET REPLAYHOOKS_PAD REPLAYHOOKS_XBOX_EXIT
build/replayhooks-test: $(REPLAYHOOKS_SRC) replayhooks.h discovery.h fakexbox.h codepins.h | build
	$(CXX) $(FLAGS) $(REPLAYHOOKS_SRC) -o $@
.PHONY: replayhooks-test
replayhooks-test: build/replayhooks-test
	./build/replayhooks-test
	python3 -B mutants.py --sources "$(REPLAYHOOKS_SRC)" --prefix build/mutant-replayhooks- $(REPLAYHOOKS_MUTANTS) && echo KILLED $(words $(REPLAYHOOKS_MUTANTS)) replay hook mutants
test: replayhooks-test
# The lab natives' heads per build (labpins.h).
LABPINS_SRC = labpins_test.cpp labpins.cpp discovery.cpp
LABPINS_MUTANTS = LABPINS_PINNED
build/labpins-test: $(LABPINS_SRC) labpins.h discovery.h fakexbox.h codepins.h | build
	$(CXX) $(FLAGS) $(LABPINS_SRC) -o $@
.PHONY: labpins-test
labpins-test: build/labpins-test
	./build/labpins-test
	python3 -B mutants.py --sources "$(LABPINS_SRC)" --prefix build/mutant-labpins- $(LABPINS_MUTANTS) && echo KILLED $(words $(LABPINS_MUTANTS)) lab natives mutants
test: labpins-test
# Native room exit event, with one mutant for each gate and transaction protection.
ROOMEXIT_SRC = roomexit_test.cpp roomexit.cpp discovery.cpp
ROOMEXIT_MUTANTS = ROOMEXIT_XBOX_AS_PINNED ROOMEXIT_XBOX_QUEUE ROOMEXIT_XBOX_PREPARE ROOMEXIT_READ ROOMEXIT_LAB ROOMEXIT_THREAD ROOMEXIT_REPLAY ROOMEXIT_UI ROOMEXIT_RIDING ROOMEXIT_ROOM ROOMEXIT_ARENA ROOMEXIT_SIGNATURE ROOMEXIT_RECEIVER ROOMEXIT_IDLE ROOMEXIT_QUEUED ROOMEXIT_CONTROL ROOMEXIT_ORDER ROOMEXIT_PREPARED ROOMEXIT_LAYOUT ROOMEXIT_ACK ROOMEXIT_STAY ROOMEXIT_RESTORE_WORLD ROOMEXIT_DESTINATION ROOMEXIT_BOUNDS ROOMEXIT_FACILITY ROOMEXIT_RECORD_HASH ROOMEXIT_RECORD_UNKNOWN_HASH ROOMEXIT_RECORD_UNKNOWN_ID ROOMEXIT_RECORD_WAKE ROOMEXIT_LAND_ROOM ROOMEXIT_LAND_BUSY ROOMEXIT_LAND_LOADED ROOMEXIT_LAND_UI ROOMEXIT_LAND_ONCE ROOMEXIT_LAND_EXPIRE ROOMEXIT_LAND_LIFT ROOMEXIT_LOAD_ROOM ROOMEXIT_LOAD_ARENA ROOMEXIT_LOAD_SAVING ROOMEXIT_LOAD_SLOT
build/roomexit-test: $(ROOMEXIT_SRC) roomexit.h ui.h discovery.h localplayer.h gamelayout.h | build
	$(CXX) $(FLAGS) $(ROOMEXIT_SRC) -o $@
.PHONY: roomexit-test
roomexit-test: build/roomexit-test
	./build/roomexit-test
	python3 -B mutants.py --sources "$(ROOMEXIT_SRC)" --prefix build/mutant-roomexit- $(ROOMEXIT_MUTANTS) && echo KILLED $(words $(ROOMEXIT_MUTANTS)) room exit mutants
test: roomexit-test
# An actor's entity, reflected class names and an entity's AI state (actor_layout.h): one mutant for each check.
ACTOR_LAYOUT_SRC = actor_layout_test.cpp actor_layout.cpp discovery.cpp ../core/core.cpp
ACTOR_LAYOUT_MUTANTS = ACTOR_LAYOUT_NAME_CODE ACTOR_LAYOUT_ENTITY ACTOR_LAYOUT_COMPONENT
build/actor-layout-test: $(ACTOR_LAYOUT_SRC) actor_layout.h gamelayout.h discovery.h | build
	$(CXX) $(FLAGS) $(ACTOR_LAYOUT_SRC) -o $@
.PHONY: actor-layout-test
actor-layout-test: build/actor-layout-test
	./build/actor-layout-test
	python3 -B mutants.py --sources "$(ACTOR_LAYOUT_SRC)" --prefix build/mutant-actor-layout- $(ACTOR_LAYOUT_MUTANTS) && echo KILLED $(words $(ACTOR_LAYOUT_MUTANTS)) actor layout mutants
test: actor-layout-test
# The live matrix's state lines (mstate, mreset): the format, the lab lines, the timings and the reset's bookkeeping.
MSTATE_SRC = mstate_test.cpp mstate.cpp spawnreg.cpp
MSTATE_MUTANTS = MSTATE_GONE_MEMBERS MSTATE_DELTA_UNREAD MSTATE_STALLED_OURS MSTATE_SPACES MSTATE_UNREAD_ZERO MSTATE_PCT_INVERTED MSTATE_DIST_3D MSTATE_READY_COMING MSTATE_DESPAWN_REGISTRY MSTATE_PRELOAD_PARTIAL MSTATE_PARSE_STAMP MSTATE_ALL_GROUPS MSTATE_RESET_WORLD MSTATE_RESET_SPHERES MSTATE_RESET_PATHS MSTATE_RESET_UNSTABLE MSTATE_RESET_FOREVER MSTATE_AI_UNREAD_AWAKE MSTATE_TAG_ANY MSTATE_OVER_EVERY_TICK MSTATE_PATH_UNREAD MSTATE_NODE_UNREAD MSTATE_LEASHED_OURS MSTATE_ENGAGED_PLAN MSTATE_PUTS_UNREAD
build/mstate-test: $(MSTATE_SRC) mstate.h spawnreg.h spawnkinds.h trapopts.h assets.h | build
	$(CXX) $(FLAGS) $(MSTATE_SRC) -o $@
.PHONY: mstate-test
mstate-test: build/mstate-test
	./build/mstate-test
	python3 -B mutants.py --sources "$(MSTATE_SRC)" --prefix build/mutant-mstate- $(MSTATE_MUTANTS) && echo KILLED $(words $(MSTATE_MUTANTS)) mstate mutants
test: mstate-test
# Structures in a boss trap's tar (tar.structures sink|spare): which traps spare, the circles, the hook's answer, structstate.
TARSTRUCTS_SRC = tarstructs_test.cpp tarstructs.cpp mstate.cpp spawnreg.cpp discovery.cpp
TARSTRUCTS_MUTANTS = TARSTRUCTS_ANY_KIND TARSTRUCTS_DEFAULT_SINK TARSTRUCTS_OUTSIDE TARSTRUCTS_SINK_SPARED TARSTRUCTS_NO_LINGER TARSTRUCTS_TILT_ROW TARSTRUCTS_XBOX_SINK_SPARED TARSTRUCTS_XBOX_AS_PINNED TARSTRUCTS_XBOX_ANY_CALL
build/tarstructs-test: $(TARSTRUCTS_SRC) tarstructs.h mstate.h spawnreg.h spawnkinds.h trapopts.h assets.h discovery.h codepins.h image.h | build
	$(CXX) $(FLAGS) $(TARSTRUCTS_SRC) -o $@
.PHONY: tarstructs-test
tarstructs-test: build/tarstructs-test
	./build/tarstructs-test
	python3 -B mutants.py --sources "$(TARSTRUCTS_SRC)" --prefix build/mutant-tarstructs- $(TARSTRUCTS_MUTANTS) && echo KILLED $(words $(TARSTRUCTS_MUTANTS)) tarstructs mutants
test: tarstructs-test
# The Strandbox live matrix's lab reads and commands (killgroup, jobdoc, boardstate, memstate; lastrun is jobs-test's):
# the gate, the lines, killgroup against the registry, jobdoc over a draft, boardstate over the board, memstate's mark.
LABREADS_SRC = labreads_test.cpp labreads.cpp mstate.cpp spawnreg.cpp kits.cpp jobeditor.cpp buildmerge.cpp scenejob.cpp scene.cpp jobboard.cpp jobclient.cpp passers.cpp jobrunner.cpp hostile.cpp hostiledmg.cpp jobaction.cpp jobs.cpp raid.cpp picks.cpp ../common/characters.cpp route.cpp ../vendor/monocypher/monocypher.c ../vendor/monocypher/monocypher-ed25519.c
LABREADS_MUTANTS = LABREADS_RELEASE KILLGROUP_DESPAWN BOARDSTATE_MODE
build/labreads-test: $(LABREADS_SRC) labreads.h mstate.h spawnreg.h spawnkinds.h trapopts.h assets.h jobeditor.h jobboard.h jobclient.h jobs.h storyjobs.inc route.h ../world/json.h | build
	$(CXX) $(FLAGS) $(LABREADS_SRC) -o $@
.PHONY: labreads-test
labreads-test: build/labreads-test
	./build/labreads-test
	python3 -B mutants.py --sources "$(LABREADS_SRC)" --prefix build/mutant-labreads- $(LABREADS_MUTANTS) && echo KILLED $(words $(LABREADS_MUTANTS)) labreads mutants
test: labreads-test
# The lab interpreter's verb table (labverbs.h): each verb found once, an unknown verb refused, the first word decides.
LABVERBS_SRC = labverbs_test.cpp labverbs.cpp
LABVERBS_MUTANTS = LABVERBS_SECOND LABVERBS_PREFIX LABVERBS_UNKNOWN
build/labverbs-test: $(LABVERBS_SRC) labverbs.h spawners.h | build
	$(CXX) $(FLAGS) $(LABVERBS_SRC) -o $@
.PHONY: labverbs-test
labverbs-test: build/labverbs-test
	./build/labverbs-test
	python3 -B mutants.py --sources "$(LABVERBS_SRC)" --prefix build/mutant-labverbs- $(LABVERBS_MUTANTS) && echo KILLED $(words $(LABVERBS_MUTANTS)) labverbs mutants
test: labverbs-test
MULEGOAL_SRC = mule_goal_test.cpp mule_goal.cpp discovery.cpp ../core/core.cpp
build/mule-goal-test: $(MULEGOAL_SRC) mule_goal.h discovery.h | build
	$(CXX) $(FLAGS) $(MULEGOAL_SRC) -o $@
build/enemy-poses-test: $(ENEMYPOS_SRC) enemy_poses.h enemies.h ../core/core.h fakexbox.h codepins.h | build
	$(CXX) $(FLAGS) $(ENEMYPOS_SRC) -o $@
FIGHTS_SRC = fights_test.cpp fights.cpp bts.cpp discovery.cpp ../core/core.cpp ../core/broadcast_client.cpp ../world/relay.cpp
build/fights-test: $(FIGHTS_SRC) fights.h bts.h catchfeed.h ../core/broadcast.h ../core/broadcast_client.h ../world/relay.h | build
	$(CXX) $(FLAGS) $(FIGHTS_SRC) -o $@
STORYBOSS_SRC = storyboss_test.cpp storyboss.cpp config.cpp bts.cpp discovery.cpp ../core/core.cpp ../core/broadcast_client.cpp ../world/relay.cpp
STORYBOSS_MUTANTS = STORYBOSS_UNKNOWN_ALLOW STORYBOSS_KIND_MIX STORYBOSS_PLACED_CATCHER_ONLY STORYBOSS_GIANT_NEAREST_HUNTER STORYBOSS_NO_BOSS_JOINS STORYBOSS_REPLAY_HOSTS STORYBOSS_REPLAY_OFF STORYBOSS_REPLAY_READ STORYBOSS_HEAL STORYBOSS_KILL_ZERO STORYBOSS_ECHO STORYBOSS_DOUBLE STORYBOSS_MIRROR_RATE STORYBOSS_MIRROR_THRESHOLD STORYBOSS_NO_HANDOFF STORYBOSS_HANDOFF_FLAP STORYBOSS_NO_MERGE STORYBOSS_HIGGS_OFF STORYBOSS_CLIFF_OFF STORYBOSS_HUMAN_UNIT STORYBOSS_HUMAN_BOUNDS STORYBOSS_HUMAN_LIVE STORYBOSS_HUMAN_AMBIGUOUS STORYBOSS_HUMAN_HEALTH STORYBOSS_HUMAN_STALE STORYBOSS_HUMAN_WRITE_SAFE STORYBOSS_HUMAN_CONFIG STORYBOSS_HUMAN_RVA STORYBOSS_START_REFUSES STORYBOSS_HUMAN_START_REFUSES STORYBOSS_HUMAN_ACTOR STORYBOSS_HIGGS_PHASE STORYBOSS_HIGGS_PHASE_CHANGE STORYBOSS_TITAN_VTABLE STORYBOSS_TITAN_OWNER STORYBOSS_TITAN_STALE STORYBOSS_TITAN_WRITE_SAFE STORYBOSS_PHASE_MIX STORYBOSS_MISREAD_DROPS STORYBOSS_TITAN_ENTITY STORYBOSS_HIT_DUP STORYBOSS_HIT_UNGATED STORYBOSS_FINISH_OFF STORYBOSS_LIFE_ECHO STORYBOSS_FINISH_EXACT STORYBOSS_FINISH_NO_FLOOR STORYBOSS_CLOSE_NO_DEFEAT STORYBOSS_CATCH_DEFEAT_IGNORED STORYBOSS_CATCH_ID_UNCHECKED STORYBOSS_CATCH_PLAIN_GONE STORYBOSS_CATCH_ANNIHILATE_DEFEATS STORYBOSS_CATCH_HUMAN STORYBOSS_SCALE_OFF STORYBOSS_SCALE_VISITOR STORYBOSS_SCALE_IGNORE_CONFIG STORYBOSS_DEFEAT_REELECT STORYBOSS_CATCHER_HANDOFF STORYBOSS_ENDING_REFUSES STORYBOSS_PLACE_OFF STORYBOSS_CATCHER_FIXED_MARGIN STORYBOSS_HANDOFF_CAUGHT STORYBOSS_HANDOFF_ATTACK STORYBOSS_HUMAN_DEFEAT_DROPPED
STORYBOSS_MUTANTS += STORYBOSS_TAR_RANGE STORYBOSS_TAR_FAR STORYBOSS_HUNTER_REPEAT STORYBOSS_HUNTER_GATE STORYBOSS_TITAN_ATTACKER STORYBOSS_TITAN_BODY STORYBOSS_TITAN_HIT
STORYBOSS_MUTANTS += STORYBOSS_FLOOR_STUCK STORYBOSS_SETTLING_DROPS STORYBOSS_TITAN_PARTS STORYBOSS_HUNTER_ORDER STORYBOSS_HUNTER_SCOPE STORYBOSS_TITAN_FLOOR STORYBOSS_TITAN_ARENA_KIND STORYBOSS_TITAN_FRESH
STORYBOSS_MUTANTS += TITAN_DAMAGE_SCOPE TITAN_DAMAGE_TARGET TITAN_DAMAGE_ECHO TITAN_DAMAGE_SERIAL TITAN_DAMAGE_SMALL TITAN_DAMAGE_LATE TITAN_DAMAGE_STALE TITAN_DAMAGE_RATE
build/storyboss-test: $(STORYBOSS_SRC) storyboss.h titanfight.h catchfeed.h census.h config.h bts.h ui.h fake_memory.h ../core/broadcast.h ../core/broadcast_client.h ../world/relay.h | build
	$(CXX) $(FLAGS) $(STORYBOSS_SRC) -o $@
.PHONY: storyboss-test
storyboss-test: build/storyboss-test
	./build/storyboss-test
	python3 -B mutants.py --sources "$(STORYBOSS_SRC)" --prefix build/mutant-storyboss- $(STORYBOSS_MUTANTS) && echo KILLED $(words $(STORYBOSS_MUTANTS)) storyboss mutants
CROWD_SRC = crowd_test.cpp packlook.cpp charlooks.cpp crowd.cpp charwire.cpp ../common/characters.cpp held.cpp looks.cpp gearlook.cpp others.cpp double.cpp puppet.cpp pose.cpp providers.cpp controls.cpp nametag.cpp gear.cpp carry_visual.cpp carry_place.cpp cargo_stack.cpp discovery.cpp ../core/core.cpp ../core/broadcast_client.cpp ../world/relay.cpp
build/crowd-test: $(CROWD_SRC) crowd.h charwire.h looks.h others.h double.h puppet.h nametag.h gear.h carry_visual.h carry_place.h cargo_stack.h controls.h providers.h ../core/core.h ../core/broadcast.h ../core/broadcast_client.h ../world/relay.h | build
	$(CXX) $(FLAGS) $(CROWD_SRC) -o $@
OTHERS_SRC = others_test.cpp packlook.cpp charlooks.cpp crowd.cpp charwire.cpp ../common/characters.cpp held.cpp looks.cpp gearlook.cpp others.cpp double.cpp puppet.cpp pose.cpp providers.cpp controls.cpp nametag.cpp gear.cpp carry_visual.cpp carry_place.cpp cargo_stack.cpp discovery.cpp ../core/core.cpp ../core/broadcast_client.cpp ../world/relay.cpp
build/others-test: $(OTHERS_SRC) crowd.h ../core/broadcast.h ../core/broadcast_client.h ../world/relay.h others.h double.h puppet.h nametag.h gear.h carry_visual.h carry_place.h cargo_stack.h controls.h providers.h ../core/core.h | build
	$(CXX) $(FLAGS) $(OTHERS_SRC) -o $@
others-test: build/others-test
	./build/others-test
.PHONY: others-test
ORDERS_SRC = orders_test.cpp orders.cpp discovery.cpp
build/orders-test: orders_test.cpp orders.cpp orders.h discovery.cpp | build
	$(CXX) $(FLAGS) orders_test.cpp orders.cpp discovery.cpp -o $@
# A facility's connection to the network (facilitynet.h): the table, raising only, the setter's bytes; one mutant per protection.
FACILITYNET_SRC = facilitynet_test.cpp facilitynet.cpp discovery.cpp
FACILITYNET_MUTANTS = FACILITY_FREE_ENTRIES FACILITY_COUNT FACILITY_LOWERS FACILITY_FOLLOWS FACILITY_FIXED FACILITY_BELIEVES FACILITY_LEVEL_LOWERS FACILITY_LEVEL_UNCONNECTED FACILITY_STARS_FREE FACILITY_LIMIT_LOWERS
build/facilitynet-test: $(FACILITYNET_SRC) facilitynet.h codepins.h discovery.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(FACILITYNET_SRC) -o $@
facilitynet-test: build/facilitynet-test
	./build/facilitynet-test
	python3 -B mutants.py --sources "$(FACILITYNET_SRC)" --prefix build/mutant-facilitynet- $(FACILITYNET_MUTANTS) && echo KILLED $(words $(FACILITYNET_MUTANTS)) facility connection mutants
.PHONY: facilitynet-test

# One hand-in for the whole group (onehandin.h): games played against each other; one mutant per protection.
ONEHANDIN_SRC = onehandin_test.cpp onehandin.cpp
ONEHANDIN_MUTANTS = ONEHANDIN_UNKNOWN_QUIET ONEHANDIN_NO_BASELINE ONEHANDIN_ECHO ONEHANDIN_SAY_AT_ONCE ONEHANDIN_RAISES_ANY ONEHANDIN_MYSELF ONEHANDIN_NOT_CALM ONEHANDIN_NOT_TAKEN_BACK ONEHANDIN_NO_BANDWIDTH ONEHANDIN_NO_LIMIT ONEHANDIN_LIMIT_UNSAID ONEHANDIN_CHAIN_IN_PART ONEHANDIN_CONDITION_LOST ONEHANDIN_WAITS_FOR_LEAVE ONEHANDIN_LEFT_BARE
build/onehandin-test: $(ONEHANDIN_SRC) onehandin.h facilitynet.h groupevents.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(ONEHANDIN_SRC) -o $@
onehandin-test: build/onehandin-test
	./build/onehandin-test
	python3 -B mutants.py --sources "$(ONEHANDIN_SRC)" --prefix build/mutant-onehandin- $(ONEHANDIN_MUTANTS) && echo KILLED $(words $(ONEHANDIN_MUTANTS)) one hand-in mutants
.PHONY: onehandin-test

# The cargo menu's move (shelfmove.h): the classification, the policy, the pins and the post add's code; one mutant per protection.
SHELFMOVE_SRC = shelfmove_test.cpp shelfmove.cpp discovery.cpp
SHELFMOVE_MUTANTS = SHELFMOVE_DST SHELFMOVE_NO_STORE SHELFMOVE_UNDO SHELFMOVE_ALL SHELFMOVE_INDEX SHELFMOVE_MASK
build/shelfmove-test: $(SHELFMOVE_SRC) shelfmove.h codepins.h codepatch.h fakexbox.h | build
	$(CXX) $(FLAGS) $(SHELFMOVE_SRC) codepatch.cpp hotload.cpp -o $@
shelfmove-test: build/shelfmove-test
	./build/shelfmove-test
	python3 -B mutants.py --sources "$(SHELFMOVE_SRC) codepatch.cpp hotload.cpp" --prefix build/mutant-shelfmove- $(SHELFMOVE_MUTANTS) && echo KILLED $(words $(SHELFMOVE_MUTANTS)) cargo menu move mutants
.PHONY: shelfmove-test
# The terminal's delivery chain (delivery.h): the rules, the job over a fake mission system, the pins; one mutant per protection.
DELIVERY_SRC = delivery_test.cpp delivery.cpp orders.cpp cargo.cpp discovery.cpp
DELIVERY_MUTANTS = DELIVERY_ROWS_NO_SUCCESS DELIVERY_SLOT_BITS DELIVERY_COUNTS_THREE DELIVERY_COUNTS_IGNORED DELIVERY_OTHERS DELIVERY_ELSEWHERE DELIVERY_PARTIAL DELIVERY_HELD DELIVERY_MISSING DELIVERY_CHOOSE_ANY DELIVERY_SUCCESS_ALWAYS DELIVERY_SUCCESS_ZERO_REFUSED DELIVERY_LEAVE_FOREIGN DELIVERY_NO_LEAVE DELIVERY_DELETE_EARLY DELIVERY_NO_RESET DELIVERY_NOT_TAKEN DELIVERY_XBOX_PINNED_TABLE DELIVERY_LEAVE_HALF
build/delivery-test: $(DELIVERY_SRC) delivery.h orders.h cargo.h codepins.h fakexbox.h | build
	$(CXX) $(FLAGS) $(DELIVERY_SRC) -o $@
delivery-test: build/delivery-test
	./build/delivery-test
	python3 -B mutants.py --sources "$(DELIVERY_SRC)" --prefix build/mutant-delivery- $(DELIVERY_MUTANTS) && echo KILLED $(words $(DELIVERY_MUTANTS)) terminal delivery mutants
.PHONY: delivery-test
# The order names reader (ordernames.h): the number/category/state/result fields, the LocalizedTextResource scan and both
# encodings, the first member, the per-(mission, generation) cache and fail-closed reads; one mutant per protection.
ORDERNAMES_SRC = ordernames_test.cpp ordernames.cpp discovery.cpp
ORDERNAMES_MUTANTS = ORDERNAMES_VTABLE ORDERNAMES_FIRST ORDERNAMES_BOUND ORDERNAMES_UTF16 ORDERNAMES_CACHE ORDERNAMES_FAIL_OPEN ORDERNAMES_NUMBER ORDERNAMES_SCAN
build/ordernames-test: $(ORDERNAMES_SRC) ordernames.h discovery.h | build
	$(CXX) $(FLAGS) $(ORDERNAMES_SRC) -o $@
.PHONY: ordernames-test
ordernames-test: build/ordernames-test
	./build/ordernames-test
	python3 -B mutants.py --sources "$(ORDERNAMES_SRC)" --prefix build/mutant-ordernames- $(ORDERNAMES_MUTANTS) && echo KILLED $(words $(ORDERNAMES_MUTANTS)) order names mutants
test: ordernames-test
GUARD_SRC = guard_test.cpp discovery.cpp
build/guard-test: $(GUARD_SRC) guard_win.h fakexbox.h codepins.h | build
	$(CXX) $(FLAGS) $(GUARD_SRC) -o $@
TESTMODE_SRC = testmode_test.cpp testmode.cpp vitals.cpp discovery.cpp ../core/core.cpp
build/testmode-test: $(TESTMODE_SRC) testmode.h cargo.h vitals.h localplayer.h gamelayout.h | build
	$(CXX) $(FLAGS) $(TESTMODE_SRC) -o $@
build/vitals-test: vitals_test.cpp vitals.cpp vitals.h discovery.cpp ../core/core.cpp | build
	$(CXX) $(FLAGS) vitals_test.cpp vitals.cpp discovery.cpp ../core/core.cpp -o $@
build/online-test: online_test.cpp online.cpp online.h config.cpp discovery.cpp | build
	$(CXX) $(FLAGS) online_test.cpp online.cpp config.cpp discovery.cpp -o $@
build/signals-test: signals_test.cpp signals.cpp signals.h discovery.cpp ../core/core.cpp | build
	$(CXX) $(FLAGS) signals_test.cpp signals.cpp discovery.cpp ../core/core.cpp -o $@
# Odradek scans in group play (groupscan.h): when a scan is sent and what it carries, the others' shown, the readers.
GROUPSCAN_SRC = groupscan_test.cpp groupscan.cpp signals.cpp nametag.cpp hudmarkers.cpp cargolabels.cpp discovery.cpp ../core/core.cpp
GROUPSCAN_MUTANTS = GROUPSCAN_OWNER GROUPSCAN_STALE GROUPSCAN_LEARN GROUPSCAN_SETTLE GROUPSCAN_GAP GROUPSCAN_REACH GROUPSCAN_TWICE GROUPSCAN_ORDER GROUPSCAN_LIFE GROUPSCAN_OWN GROUPSCAN_DEDUPE GROUPSCAN_LOCAL GROUPSCAN_NEAR GROUPSCAN_LISTID
build/groupscan-test: $(GROUPSCAN_SRC) groupscan.h census.h signals.h nametag.h hudmarkers.h ../core/broadcast.h | build
	$(CXX) $(FLAGS) $(GROUPSCAN_SRC) -o $@
# Deliveries made together (together.h): who was near, which completions are said, the record reader, the credits told.
TOGETHER_SRC = together_test.cpp together.cpp orders.cpp nametag.cpp discovery.cpp ../core/core.cpp
TOGETHER_MUTANTS = GROUPTOGETHER_RANGE GROUPTOGETHER_WINDOW GROUPTOGETHER_STORY GROUPTOGETHER_PRIMED GROUPTOGETHER_SKIP GROUPTOGETHER_ALONE GROUPTOGETHER_STALE GROUPTOGETHER_TWICE
build/together-test: $(TOGETHER_SRC) together.h orders.h nametag.h ../world/json.h | build
	$(CXX) $(FLAGS) $(TOGETHER_SRC) -o $@
# Signals in group play (groupsignals.h): the gauges in presence, the lines and voices of the players near, the tags.
GROUPSIGNALS_SRC = groupsignals_test.cpp groupsignals.cpp signals.cpp discovery.cpp ../core/core.cpp
GROUPSIGNALS_MUTANTS = GROUPSIGNALS_NOTHING GROUPSIGNALS_HOLD GROUPSIGNALS_STEP GROUPSIGNALS_RATE GROUPSIGNALS_RATE_LIMIT GROUPSIGNALS_ECHO GROUPSIGNALS_RANGE GROUPSIGNALS_HIDDEN GROUPSIGNALS_UNPAIRED GROUPSIGNALS_FREE_DOWN GROUPSIGNALS_CALL_GAP GROUPSIGNALS_SHOUT_RANGE GROUPSIGNALS_FORGET GROUPSIGNALS_HELP_HIDDEN GROUPSIGNALS_HELP_STAYS GROUPSIGNALS_HELP_LOOK
build/groupsignals-test: $(GROUPSIGNALS_SRC) groupsignals.h signals.h notice.h testmode.h hudmarkers.h | build
	$(CXX) $(FLAGS) $(GROUPSIGNALS_SRC) -o $@
# The player list and the watch in group play (roster.h): rows, words, picking, the list's ticks.
ROSTER_SRC = roster_test.cpp roster.cpp
ROSTER_MUTANTS = ROSTER_FAR_AREA ROSTER_LOADING ROSTER_STATE_ORDER ROSTER_SELF ROSTER_TWICE ROSTER_AREA ROSTER_ORDER ROSTER_LIMIT ROSTER_DIRECTION ROSTER_PICK_PLACE ROSTER_EVENT ROSTER_RELEASE ROSTER_HIDE ROSTER_ESC ROSTER_GONE ROSTER_REFRESH ROSTER_PAGE_LIMIT ROSTER_PAGE_KEYS ROSTER_PICK_PAGE ROSTER_VIEW
build/roster-test: $(ROSTER_SRC) roster.h ../core/core.h | build
	$(CXX) $(FLAGS) $(ROSTER_SRC) -o $@
# Carrying another player in group play (carryplayer.h): whom, both games' links, the back place, the lines.
CARRYPLAYER_SRC = carryplayer_test.cpp carryplayer.cpp nametag.cpp discovery.cpp ../core/core.cpp
CARRYPLAYER_MUTANTS = CARRY_KEY_ROUTE CARRY_KEY_GREEDY CARRY_STATE CARRY_RANGE CARRY_BACK CARRY_END_ONCE CARRY_BUSY CARRY_SELF_STATE CARRY_ACCEPT_ANY CARRY_LATE_ACCEPT CARRY_END_ANY CARRY_STALE_HOLD CARRY_GONE CARRY_EVENT CARRY_HEARTBEAT CARRY_HOLD_LOST CARRY_OUTBOX
build/carryplayer-test: $(CARRYPLAYER_SRC) carryplayer.h nametag.h puppet.h | build
	$(CXX) $(FLAGS) $(CARRYPLAYER_SRC) -o $@
build/likes-test: likes_test.cpp likes.cpp likes.h discovery.cpp ../core/core.cpp | build
	$(CXX) $(FLAGS) likes_test.cpp likes.cpp discovery.cpp ../core/core.cpp -o $@
build/stack-test: cargo_stack_test.cpp cargo_stack.cpp cargo_stack.h puppet.cpp pose.cpp discovery.cpp | build
	$(CXX) $(FLAGS) cargo_stack_test.cpp cargo_stack.cpp puppet.cpp pose.cpp discovery.cpp -o $@
build/roadshare-test: roadshare_test.cpp roadshare.cpp roadshare.h roads.h discovery.cpp | build
	$(CXX) $(FLAGS) roadshare_test.cpp roadshare.cpp discovery.cpp -o $@
build/groupsupply-test: groupsupply_test.cpp groupsupply.cpp groupsupply.h groupevents.cpp groupevents.h own_strand.cpp own_strand.h structures.cpp discovery.cpp ../world/json.h | build
	$(CXX) $(FLAGS) -pthread groupsupply_test.cpp groupsupply.cpp groupevents.cpp own_strand.cpp structures.cpp discovery.cpp -o $@
GROUPEVENTS_MUTANTS = GROUPEVENTS_BOSSLIFE GROUPEVENTS_ORDERDONE_DATA
groupevents-mutants: build/groupevents-test
	python3 -B mutants.py --sources "groupevents_test.cpp groupevents.cpp" --prefix build/mutant-groupevents- $(GROUPEVENTS_MUTANTS) && echo KILLED $(words $(GROUPEVENTS_MUTANTS)) groupevents mutants
.PHONY: groupevents-mutants
test: groupevents-mutants
build/groupevents-test: groupevents_test.cpp groupevents.cpp groupevents.h ../world/json.h | build
	$(CXX) $(FLAGS) -pthread groupevents_test.cpp groupevents.cpp -o $@
build/grouporders-test: grouporders_test.cpp grouporders.cpp grouporders.h groupevents.cpp groupevents.h orders.h ../world/json.h | build
	$(CXX) $(FLAGS) -pthread grouporders_test.cpp grouporders.cpp groupevents.cpp -o $@
CUTSCENEVOTE_MUTANTS = CUTSCENE_EACH_BLIND CUTSCENE_INACTIVE CUTSCENE_POLICY_STICKY CUTSCENE_POLICY_FLAP CUTSCENE_POLICY_FALLBACK CUTSCENE_POLICY_AGE CUTSCENE_POLICY_OWN CUTSCENE_SETTINGS_CLAMP CUTSCENE_REPLAY CUTSCENE_REENTER CUTSCENE_VOTE_OUTSIDE CUTSCENE_WITHDRAW CUTSCENE_LOST CUTSCENE_READY_DEFAULT CUTSCENE_READY_LIMIT CUTSCENE_FLOOD CUTSCENE_EPOCH_OLD CUTSCENE_OWN CUTSCENE_PEERS CUTSCENE_GENERATION CUTSCENE_REORDER CUTSCENE_REPEAT CUTSCENE_TIMEOUT CUTSCENE_WINDOW CUTSCENE_MAJORITY_HALF CUTSCENE_HOST_ABSENT CUTSCENE_JOINER CUTSCENE_EXPIRE CUTSCENE_HOLD_RULE CUTSCENE_RETRY CUTSCENE_ALLOW_ALWAYS CUTSCENE_ALONE CUTSCENE_SAY_FLOOD CUTSCENE_CLOCK CUTSCENE_VOTEDAT
build/cutscenevote-test: cutscenevote_test.cpp cutscenevote.cpp cutscenevote.h ../world/cutscenevote.h groupevents.cpp groupevents.h ../world/json.h | build
	$(CXX) $(FLAGS) cutscenevote_test.cpp cutscenevote.cpp groupevents.cpp -o $@
.PHONY: cutscenevote-test
cutscenevote-test: build/cutscenevote-test
	./build/cutscenevote-test
	python3 -B mutants.py --sources "cutscenevote_test.cpp cutscenevote.cpp groupevents.cpp" --prefix build/mutant-cutscenevote- $(CUTSCENEVOTE_MUTANTS)
test: cutscenevote-test
.PHONY: cutscene-config-test
cutscene-config-test: build/unit
	./build/unit
	python3 -B mutants.py --sources "unit.cpp config.cpp providers.cpp pose.cpp discovery.cpp ../core/core.cpp" --prefix build/mutant-unit-cutscene- CONFIG_CUTSCENE_SKIP CONFIG_CUTSCENE_SECONDS CONFIG_CUTSCENE_WINDOW CONFIG_CUTSCENE_GROUP
test: cutscene-config-test
build/storycases-test: storycases_test.cpp storycases.cpp storycases.h ../world/storycases.h groupevents.cpp groupevents.h orders.h orderload.h ../world/json.h | build
	$(CXX) $(FLAGS) storycases_test.cpp storycases.cpp groupevents.cpp -o $@
STORYCASES_CONFIG_MUTANTS = CONFIG_STORY_FINISH CONFIG_STORY_HOST CONFIG_STORY_EARLY CONFIG_STORY_CASE_OPTIONS CONFIG_STORY_DIALOGS CONFIG_STORY_LEAD
STORY_FINISH_MUTANTS = STORYCASES_TIMED_ALONE STORY_FINISH_END STORY_FINISH_COUNTS STORY_FINISH_LOAD STORY_FINISH_ANNOUNCE STORY_FINISH_WITHDRAW STORY_FINISH_OWN STORY_FINISH_ALONE STORY_FINISH_POLICY STORY_FINISH_REORDER STORY_FINISH_LEASE STORY_FINISH_LATCH STORY_FINISH_META HOSTFINISH_CASES HOSTFINISH_OLD_SERVER HOSTFINISH_SAVE_OFF EARLY_POLICY EARLY_OTHERS_OWN EARLY_OTHERS_LEASE
STORY_POLICY_MUTANTS = STORY_POLICY_STICKY STORY_POLICY_FALLBACK STORY_POLICY_FLAP STORY_POLICY_AGE STORY_POLICY_ORDERS STORY_POLICY_OWN STORY_POLICY_LOG STORY_LEAD_POLICY
.PHONY: storycases-test storycases-config-test
storycases-test: build/storycases-test
	./build/storycases-test
	python3 -B mutants.py --sources "storycases_test.cpp storycases.cpp groupevents.cpp" --prefix build/mutant-storypolicy- $(STORY_POLICY_MUTANTS) $(STORY_FINISH_MUTANTS)
storycases-config-test: build/unit
	./build/unit
	python3 -B mutants.py --sources "unit.cpp config.cpp providers.cpp pose.cpp discovery.cpp ../core/core.cpp" --prefix build/mutant-unit- CONFIG_STORY_CASES $(STORYCASES_CONFIG_MUTANTS)
test: storycases-test
build/othervehicles-test: othervehicles_test.cpp othervehicles.cpp othervehicles.h passenger.cpp passenger.h collide.cpp ride.cpp ride.h providers.cpp pose.cpp discovery.cpp ../core/core.cpp | build
	$(CXX) $(FLAGS) othervehicles_test.cpp othervehicles.cpp passenger.cpp collide.cpp ride.cpp providers.cpp pose.cpp discovery.cpp ../core/core.cpp -o $@
RIDE_SRC = ride_test.cpp ride.cpp providers.cpp pose.cpp discovery.cpp ../core/core.cpp
RIDE_MUTANTS = RIDE_RECORD_PINNED RIDE_RECORD_FIELDS
build/ride-test: $(RIDE_SRC) ride.h codepins.h fakexbox.h | build
	$(CXX) $(FLAGS) $(RIDE_SRC) -o $@
ride-test: build/ride-test
	./build/ride-test
	python3 -B mutants.py --sources "$(RIDE_SRC)" --prefix build/mutant-ride- $(RIDE_MUTANTS) && echo KILLED $(words $(RIDE_MUTANTS)) ride mutants
.PHONY: ride-test
build/gear-test: gear_test.cpp gear.cpp gear.h puppet.cpp puppet.h pose.cpp discovery.cpp localplayer.h gamelayout.h | build
	$(CXX) $(FLAGS) gear_test.cpp gear.cpp puppet.cpp pose.cpp discovery.cpp -o $@
gear-test: build/gear-test
	./build/gear-test
.PHONY: gear-test
build/carry-visual-test: carry_visual_test.cpp carry_visual.cpp carry_visual.h discovery.cpp ../core/core.cpp ../core/core.h | build
	$(CXX) $(FLAGS) carry_visual_test.cpp carry_visual.cpp discovery.cpp ../core/core.cpp -o $@
UI_MUTANTS = UI_CARGO_MENU_ANY UI_ROOM_EXIT UI_TERMINAL_CUTSCENE UI_TEXT_BOUND UI_TEXT_CLASS UI_TEXT_NODES UI_MODAL_FIRST UI_FOCUS_PARENT UI_DEVICE_PAGE UI_XBOX_PAGES
build/ui-test: ui_test.cpp ui.cpp ui.h discovery.cpp | build
	$(CXX) $(FLAGS) ui_test.cpp ui.cpp discovery.cpp -o $@
ui-test: build/ui-test
	./build/ui-test
	python3 -B mutants.py --sources "ui_test.cpp ui.cpp discovery.cpp" --prefix build/mutant-ui- $(UI_MUTANTS) && echo KILLED $(words $(UI_MUTANTS)) ui mutants
.PHONY: ui-test
build/pad-test: pad_test.cpp pad.cpp pad.h ui.h | build
	$(CXX) $(FLAGS) pad_test.cpp pad.cpp -o $@
build/body-test: body_test.cpp body.cpp body.h discovery.cpp | build
	$(CXX) $(FLAGS) body_test.cpp body.cpp discovery.cpp -o $@
# The stand-ins' scripted walk (walk.h: coop-swarm's players, the stand-in record).
build/walk-test: walk_test.cpp walk.cpp walk.h standin.h ../core/core.h ../core/core.cpp | build
	$(CXX) $(FLAGS) walk_test.cpp walk.cpp ../core/core.cpp -o $@
build/auto-continue-test: auto_continue_test.cpp auto_continue.h | build
	$(CXX) $(FLAGS) auto_continue_test.cpp -o $@
# coop-swarm: many stand-in players for one relay (swarm.cpp; docs/reference/server-api.md, "Pairs mode").
# Broadcast mode (--mode broadcast): the broadcast client, and the name posted as the mod posts it (crowd.h, nametag.cpp);
# with --gear / --weapon / --cases also a gear set and a carry summary (standin.h; gear.cpp and carry_visual.cpp encode).
SWARM_SRC = swarm.cpp walk.cpp nametag.cpp gear.cpp puppet.cpp pose.cpp carry_visual.cpp discovery.cpp ../core/core.cpp ../core/broadcast_client.cpp
SWARM = $(SWARM_SRC) walk.h standin.h gear.h puppet.h carry_visual.h build/identity.h crowd.h nametag.h groupsignals.h signals.h notice.h ../core/core.h ../core/relay.h ../core/broadcast.h ../core/broadcast_client.h
build/coop-swarm: $(SWARM) | build
	$(CXX) $(FLAGS) $(SWARM_SRC) -o $@
build/coop-swarm.exe: $(SWARM) | build
	$(MINGW) $(WINFLAGS) $(SWARM_SRC) -o $@ -lws2_32 -lbcrypt -lwinmm
build/story-test: story_test.cpp story.cpp story.h ../launcher/saves.cpp ../launcher/saves.h ../launcher/saves_vectors.h discovery.cpp ../core/core.cpp ../core/core.h | build
	$(CXX) $(FLAGS) story_test.cpp story.cpp ../launcher/saves.cpp discovery.cpp ../core/core.cpp -o $@
# The native save and load requests' functions per build (the Xbox app's bytes, the inlined thunk and request).
STORY_SRC = story_test.cpp story.cpp ../launcher/saves.cpp discovery.cpp ../core/core.cpp
STORY_MUTANTS = STORY_STORE STORY_XBOX_AS_PINNED STORY_PINNED_ONLY_EVERYWHERE
.PHONY: story-test
story-test: build/story-test
	./build/story-test
	python3 -B mutants.py --sources "$(STORY_SRC)" --prefix build/mutant-story- $(STORY_MUTANTS) && echo KILLED $(words $(STORY_MUTANTS)) story mutants
test: story-test
# Route challenges (route.h, docs/reference/features/route-challenges.md): the core, the string's fuzzed parser, the
# track, and a mutant for every check.
ROUTE_MUTANTS = ROUTE_CASES ROUTE_CORNER ROUTE_CRC ROUTE_DUPLICATE ROUTE_FLAT ROUTE_FOOT ROUTE_GRACE ROUTE_GRACE_RESET ROUTE_JUMP ROUTE_NAME ROUTE_PADDING ROUTE_POINTS ROUTE_PROGRESS ROUTE_RANGE ROUTE_REACH ROUTE_READY ROUTE_RECORD_STEP ROUTE_SIMPLIFY ROUTE_SPEED ROUTE_START_CASES ROUTE_TELEPORT_FLAG ROUTE_TIME ROUTE_TRACK_CLAIM ROUTE_TRACK_ROUTE ROUTE_TRAILING ROUTE_VARINT ROUTE_VEHICLE ROUTE_WINDOW ROUTE_ZONES ROUTE_HOLD ROUTE_TOGETHER_CLAIM ROUTE_TRACK_MARK ROUTE_TRACK_FLAGS ROUTE_RESULT_MARK
build/route-test: route_test.cpp route.cpp route.h | build
	$(CXX) $(FLAGS) route_test.cpp route.cpp -o $@
route-test: build/route-test
	./build/route-test
	python3 -B mutants.py --sources "route_test.cpp route.cpp" --prefix build/mutant-route- $(ROUTE_MUTANTS) && echo KILLED 34 route mutants
.PHONY: route-test
# The game thread tests in parts, one target per group of test binaries and their mutants, so tools/test_par.py runs
# them side by side; the mutant sweep of test_game_thread_mutants.py runs as four shards (i/4). game-thread-test runs
# every part, and game-thread-test-parts (test_game_thread_parts.py) checks that no line runs in two parts, each
# part builds the binaries it runs, and the shards are all there once.
GAME_THREAD_PARTS = game-thread-test-1 game-thread-test-2 game-thread-test-3 game-thread-test-4 game-thread-test-5 game-thread-test-6 game-thread-test-7 game-thread-test-8 game-thread-test-9 game-thread-test-10 game-thread-test-11 game-thread-test-12 game-thread-test-13
.PHONY: $(GAME_THREAD_PARTS) game-thread-test-parts
game-thread-test-1: build/nametag-test
	./build/nametag-test
	$(MAKE) gear-windows-test
	python3 -B test_game_thread_mutants.py 1/4
game-thread-test-2: build/structures-test build/likes-test build/own-strand-test build/help-test build/groupweather-test build/othervehicles-test build/handover-test build/ziplines-test
	./build/structures-test
	./build/likes-test
	./build/own-strand-test
	./build/help-test
	python3 -B mutants.py --sources "help_test.cpp help.cpp discovery.cpp" --prefix build/mutant-help- HELP_ANY_TAG HELP_UNFOLDED HELP_NOT_RISEN HELP_EMPTY_GROUP && echo KILLED 4 help page mutants
	./build/groupweather-test
	./build/othervehicles-test
	$(MAKE) caseledger-test
	$(MAKE) casecourier-test
	./build/handover-test
	python3 -B mutants.py --sources "$(HANDOVER_SRC)" --prefix build/mutant-handover- $(HANDOVER_MUTANTS) && echo KILLED $(words $(HANDOVER_MUTANTS)) handover mutants
	./build/ziplines-test
	python3 -B mutants.py --sources "ziplines_test.cpp ziplines.cpp own_strand.cpp structures.cpp discovery.cpp" --prefix build/mutant-ziplines-xbox- ZIPLINES_XBOX_PINNED_CALLS && echo KILLED 1 zipline build mutant
game-thread-test-3: build/walk-test build/signals-test build/received-test build/debugmenu-test build/roster-test build/groupreplay-test build/vehicleload-test build/structure-social-test build/zipline-levels-test
	./build/walk-test
	./build/signals-test
	./build/received-test
	./build/debugmenu-test
	./build/roster-test
	python3 -B mutants.py --sources "$(ROSTER_SRC)" --prefix build/mutant-roster- $(ROSTER_MUTANTS) && echo KILLED 20 roster mutants
	./build/groupreplay-test
	./build/vehicleload-test
	python3 -B mutants.py --sources "$(VEHICLELOAD_SRC)" --prefix build/mutant-vehicleload- $(VEHICLELOAD_MUTANTS) && echo KILLED $(words $(VEHICLELOAD_MUTANTS)) vehicleload mutants
	$(MAKE) lostcargo-test
	./build/structure-social-test
	./build/zipline-levels-test
game-thread-test-4: build/story-test build/body-test build/online-test build/offer-strand-test build/crowd-test build/commands-test build/casemarkers-test build/roadshare-test build/serverworld-test
	./build/story-test
	./build/body-test
	./build/online-test
	./build/offer-strand-test
	python3 -B mutants.py --sources "$(OFFERSTRAND_SRC)" --prefix build/mutant-offerstrand- $(OFFERSTRAND_MUTANTS)
	./build/crowd-test
	$(MAKE) storyboss-test
	python3 -B mutants.py --sources "$(CROWD_SRC)" --prefix build/mutant-crowd- CROWD_NO_POSE CROWD_NO_CARTS CROWD_BLOB_LENGTH CROWD_BLOB_TYPE CROWD_BLOB_RANGE CROWD_WHOLE CROWD_EVENTS_OFF CROWD_SEND_OFF CROWD_MIX CROWD_CAP CROWD_LEFT CROWD_CARRY_LOST CROWD_CARRY_BACK CROWD_ROSE CROWD_GATED CROWD_LOOKS_OFF CROWD_LOOKS_RESEND CROWD_LOOKS_NEEDS_GEAR CROWD_HELD_OFF CROWD_HELD_SEND CROWD_GEARLOOKS_OFF CROWD_GEARLOOKS_SEND CROWD_HELD_BEFORE_GEARLOOKS CROWD_CHARACTER_DROPPED CROWD_CHARACTER_MIXED CROWD_NAME_ROSTER && echo KILLED 25 crowd mutants
	./build/commands-test
	./build/casemarkers-test
	python3 -B mutants.py --sources "$(CASEMARKERS_SRC)" --prefix build/mutant-casemarkers- $(CASEMARKERS_MUTANTS) && echo KILLED $(words $(CASEMARKERS_MUTANTS)) case markers mutants
	./build/roadshare-test
	./build/serverworld-test
game-thread-test-5: build/hudmarkers-test build/carryplayer-test build/groupevents-test build/freebuild-test
	python3 -B mutants.py --sources "$(ENEMYPOS_SRC)" --prefix build/mutant-enemypos- ENEMYPOS_VTABLE ENEMYPOS_LIVE ENEMYPOS_XBOX_CALL ENEMIES_RIDES && echo KILLED 4 MULE move mutants
	./build/hudmarkers-test
	python3 -B mutants.py --sources "$(HUDMARKERS_SRC)" --prefix build/mutant-hudmarkers- HUDMARKERS_HELP_LOOK HUDMARKERS_AIM_HOOK HUDMARKERS_STUB_PINNED HUDMARKERS_NO_REACH HUDMARKERS_CAMERA_CHAIN && echo KILLED 5 HUD markers mutants
	./build/carryplayer-test
	python3 -B mutants.py --sources "$(CARRYPLAYER_SRC)" --prefix build/mutant-carryplayer- $(CARRYPLAYER_MUTANTS) && echo KILLED 17 carry mutants
	./build/groupevents-test
	./build/freebuild-test
game-thread-test-6: build/game-thread-test build/ui-test build/auto-continue-test build/vitals-test build/bts-test build/pickuptarget-test build/serverinfo-test build/grouppings-test build/groupsupply-test build/strand-notices-test
	./build/game-thread-test
	./build/ui-test
	python3 -B mutants.py --sources "ui_test.cpp ui.cpp discovery.cpp" --prefix build/mutant-ui- $(UI_MUTANTS) && echo KILLED $(words $(UI_MUTANTS)) ui mutants
	./build/auto-continue-test
	python3 -B mutants.py --sources "auto_continue_test.cpp" --prefix build/mutant-autocontinue- AUTO_ONCE_IN_GAME AUTO_BESIDE_NAMED_LOAD && echo KILLED 2 auto continue mutants
	./build/vitals-test
	./build/bts-test
	./build/pickuptarget-test
	for m in PICKUPTARGET_ANY_HANDLER PICKUPTARGET_UNALIGNED; do $(CXX) $(FLAGS) -DMUTANT_$$m pickuptarget_test.cpp pickuptarget.cpp discovery.cpp -o build/mutant-pickuptarget && if ./build/mutant-pickuptarget >/dev/null 2>&1; then echo "SURVIVED $$m"; exit 1; else echo "KILLED $$m"; fi; done
	./build/serverinfo-test
	./build/grouppings-test
	python3 -B mutants.py --sources "$(GROUPPINGS_SRC)" --prefix build/mutant-grouppings- GROUPPINGS_HOLD GROUPPINGS_AIM_AXIS GROUPPINGS_AIM_REACH && echo KILLED 3 aimed ping mutants
	./build/groupsupply-test
	./build/strand-notices-test
game-thread-test-7: build/puppet-test build/carry-visual-test build/marker-test build/controls-test build/enemies-test build/bodylod-test build/chat-test build/groupsignals-test build/grouporders-test
	./build/puppet-test
	./build/carry-visual-test
	python3 -B mutants.py --sources "carry_visual_test.cpp carry_visual.cpp discovery.cpp ../core/core.cpp" --prefix build/mutant-carry- CARRY_ITEM CARRY_ITEM_OWN CARRY_OUTAGE CARRY_VTABLE && echo KILLED 4 carry mutants
	./build/marker-test
	./build/controls-test
	./build/enemies-test
	./build/bodylod-test
	python3 -B mutants.py --sources "$(BODYLOD_SRC)" --prefix build/mutant-bodylod-unit- $(BODYLOD_MUTANTS) && echo KILLED $(words $(BODYLOD_MUTANTS)) body detail mutants
	./build/chat-test
	python3 -B mutants.py --sources "chat_test.cpp chat.cpp serverinfo.cpp playerstats.cpp dialog.cpp discovery.cpp" --prefix build/mutant-chat- CHAT_ENTER_ENDS CHAT_ESC_TO_GAME && echo KILLED
	./build/groupsignals-test
	python3 -B mutants.py --sources "$(GROUPSIGNALS_SRC)" --prefix build/mutant-groupsignals- $(GROUPSIGNALS_MUTANTS) && echo KILLED 16 group signals mutants
	./build/grouporders-test
game-thread-test-8: build/double-test build/gear-test build/testmode-test build/voidout-test build/enemy-poses-test build/mule-goal-test build/quickchat-test build/rescue-test build/parked-test
	./build/double-test
	./build/gear-test
	python3 -B mutants.py --sources "gear_test.cpp gear.cpp puppet.cpp pose.cpp discovery.cpp" --prefix build/mutant-gear- GEAR_LOCAL_SIGN GEAR_SAM_LOCAL_NEGATED GEAR_SOURCE_ORDINAL && echo KILLED the gear local sign, Sam local and source ordinal mutants
	./build/testmode-test
	python3 -B mutants.py --sources "$(TESTMODE_SRC)" --prefix build/mutant-testmode- TESTMODE_SHARED_RECORD TESTMODE_FORGET TESTMODE_RATE TESTMODE_CAP TESTMODE_ABOVE TESTMODE_THREAD TESTMODE_EVENT TESTMODE_DEAD TESTMODE_OWNER TESTMODE_BATTERY_GATE TESTMODE_BATTERY_OWNER TESTMODE_BATTERY_CLEAR TESTMODE_CEILING && echo KILLED 13 test mode mutants
	./build/voidout-test
	./build/enemy-poses-test
	./build/mule-goal-test
	python3 -B mutants.py --sources "$(MULEGOAL_SRC)" --prefix build/mutant-mulegoal- MULEGOAL_COMPONENT MULEGOAL_CAPACITY MULEGOAL_KEY MULEGOAL_INDEX MULEGOAL_OFFSET MULEGOAL_NEAR MULEGOAL_DSCOMPONENT MULEGOAL_AGREE MULEGOAL_AI_VTABLE MULEGOAL_WALKING MULEGOAL_D_VTABLE MULEGOAL_WRITABLE MULEGOAL_SAME MULEGOAL_REACH MULEGOAL_RUNNING MULEGOAL_PENDING MULEGOAL_XBOX_SLEEP && echo KILLED 17 mule goal mutants
	./build/quickchat-test
	./build/rescue-test
	python3 -B mutants.py --sources "rescue_test.cpp rescue.cpp vitals.cpp nametag.cpp discovery.cpp ../core/core.cpp" --prefix build/mutant-pull-free- PULL_FREE_STATE PULL_FREE_OLD_CHAIN && echo KILLED 2 pull-free mutants
	./build/parked-test
game-thread-test-9: build/pad-test build/ride-test build/passenger-test build/place-test build/others-test build/guard-test build/mapicons-test build/groupscan-test build/livebuild-test
	./build/pad-test
	./build/ride-test
	./build/passenger-test
	python3 -B mutants.py --sources "$(PASSENGER_SRC)" --prefix build/mutant-passenger-save- PASSENGER_SAVE_OFF PASSENGER_MOVER_STALE PASSENGER_CAPSULE_STALE PASSENGER_EDGE PASSENGER_LANDED && echo KILLED the passenger save-guard, stale-mover and capsule mutants
	./build/place-test
	python3 -B mutants.py --sources "carry_place_test.cpp carry_place.cpp structures.cpp discovery.cpp" --prefix build/mutant-place- CARRY_ITEM CARRY_ITEM_OWN && echo KILLED 2 placed item mutants
	./build/others-test
	python3 -B mutants.py --sources "$(OTHERS_SRC)" --prefix build/mutant-others- OTHERS_NO_CHARACTER BODIES_ONE_NEW BODIES_EVENT_QUIET OTHERS_STALE BODIES_HIDE BODIES_REMOVE BODIES_WORLD_REMOVE BODIES_EVENT BODIES_CROWD_EVENT BODIES_ONCE BODIES_RATE BODIES_MIX OTHERS_LABEL_BODY OTHERS_LABEL_CHARACTER OTHERS_LABEL_NAME OTHERS_WEAR_BODY OTHERS_WEAR_MIX OTHERS_CARRY_LIMIT OTHERS_CARRY_NEAREST OTHERS_CARRY_FLAP OTHERS_CARRY_HIDDEN OTHERS_CARRY_PACK OTHERS_CARRY_MIX OTHERS_UNDRESS BODIES_BUDGET BODIES_ACQUIRE_BUDGET BODIES_RELOAD && echo KILLED 25 others mutants
	./build/guard-test
	python3 -B mutants.py --sources "$(GUARD_SRC)" --prefix build/mutant-guard- GUARD_XBOX_PINNED_PLACES GUARD_LEAVE_PINNED_REGISTER && echo KILLED 2 Xbox guard mutants
	./build/mapicons-test
	./build/groupscan-test
	python3 -B mutants.py --sources "$(GROUPSCAN_SRC)" --prefix build/mutant-groupscan- $(GROUPSCAN_MUTANTS) && echo KILLED $(words $(GROUPSCAN_MUTANTS)) group scan mutants
	./build/livebuild-test
game-thread-test-10: build/cargo-test build/stack-test build/roads-test build/carts-test build/orders-test build/delivery-test build/shelfmove-test build/facilitynet-test build/onehandin-test build/notice-test build/groupmarkers-test build/together-test build/groupsigns-test
	./build/cargo-test
	./build/stack-test
	./build/roads-test
	python3 -B mutants.py --sources "roads_test.cpp roads.cpp discovery.cpp" --prefix build/mutant-roads- ROAD_QUEUE_ANY_OBJECT ROAD_QUEUE_NO_COUNT ROAD_LEDGER_EMPTY ROAD_ROOM_FLOOR ROAD_HELD_OTHERS && echo KILLED 5 road mutants
	./build/carts-test
	for m in CARTS_SCAN_ALWAYS CARTS_VTABLE CARTS_ANY CARTS_ECHO CARTS_MANY CARTS_PLACE_KEPT_OLD CARTS_FORGET_KEEPS CARTS_WORLD_KEEPS CARTS_ANY_RECORD CARTS_CLAIM_ANYWHERE CARTS_TICKET_IS_ID CARTS_MENU_MOVES CARTS_CLOSE_MOVES CARTS_NO_SETTLE CARTS_ABSENT_GOES CARTS_SEND_PINNED; do $(CXX) $(FLAGS) -DMUTANT_$$m carts_test.cpp carts.cpp carry_place.cpp discovery.cpp -o build/carts-mutant && if ./build/carts-mutant >/dev/null 2>&1; then echo SURVIVED $$m; exit 1; else echo KILLED MUTANT_$$m; fi; done
	./build/orders-test
	python3 -B mutants.py --sources "$(ORDERS_SRC)" --prefix build/mutant-orders-finish- FINISH_PAGE FINISH_VARIANT FINISH_SIGNATURE FINISH_CATEGORY FINISH_STATE FINISH_INSTANCE FINISH_REMARK FINISH_BRANCH FINISH_UNITS FINISH_EXTRA ORDER_CARGO_KIND ORDER_EXTRA_NO_LIST FINISH_ORDER FINISH_ASK FINISH_MARK ORDER_XBOX_AS_PINNED ORDER_GOAL_FALLBACK ORDER_RECORD_ARGUMENT BUILDSEL_RECORDS_TABLE ORDER_FINISH_GRAPH_XBOX ORDER_GOAL_BYTES && echo KILLED 20 finish and Xbox mutants
	./build/delivery-test
	python3 -B mutants.py --sources "$(DELIVERY_SRC)" --prefix build/mutant-delivery- $(DELIVERY_MUTANTS) && echo KILLED $(words $(DELIVERY_MUTANTS)) terminal delivery mutants
	./build/shelfmove-test
	python3 -B mutants.py --sources "$(SHELFMOVE_SRC) codepatch.cpp hotload.cpp" --prefix build/mutant-shelfmove- $(SHELFMOVE_MUTANTS) && echo KILLED $(words $(SHELFMOVE_MUTANTS)) cargo menu move mutants
	./build/facilitynet-test
	python3 -B mutants.py --sources "$(FACILITYNET_SRC)" --prefix build/mutant-facilitynet- $(FACILITYNET_MUTANTS) && echo KILLED $(words $(FACILITYNET_MUTANTS)) facility connection mutants
	./build/onehandin-test
	python3 -B mutants.py --sources "$(ONEHANDIN_SRC)" --prefix build/mutant-onehandin- $(ONEHANDIN_MUTANTS) && echo KILLED $(words $(ONEHANDIN_MUTANTS)) one hand-in mutants
	./build/notice-test
	./build/groupmarkers-test
	./build/together-test
	python3 -B mutants.py --sources "$(TOGETHER_SRC)" --prefix build/mutant-together- $(TOGETHER_MUTANTS) && echo KILLED 8 deliveries together mutants
	./build/groupsigns-test
game-thread-test-11:
	python3 -B test_game_thread_mutants.py 2/4
game-thread-test-12:
	python3 -B test_game_thread_mutants.py 3/4
game-thread-test-13:
	python3 -B test_game_thread_mutants.py 4/4
game-thread-test-parts:
	python3 -B test_game_thread_parts.py Makefile
# game-thread-test runs every part (test-par runs them as units instead) and builds these as before (their own
# targets run them).
test: $(GAME_THREAD_PARTS) game-thread-test-parts
game-thread-test: $(GAME_THREAD_PARTS) game-thread-test-parts build/caseledger-test build/recprobe-test build/lostcargo-test build/fights-test build/storyboss-test build/gestures-test
.PHONY: game-thread-test

build/puppet-test.exe: puppet_test.cpp puppet.cpp pose.cpp discovery.cpp puppet.h codepins.h | build
	$(MINGW) $(WINFLAGS) puppet_test.cpp puppet.cpp pose.cpp discovery.cpp -o $@ -lbcrypt -lwinmm

# Join decisions and static read-only progress provider; no game or native move backend.
build/join-test: join_test.cpp join.cpp join.h codepins.h discovery.cpp ../core/core.cpp localplayer.h gamelayout.h | build
	$(CXX) $(FLAGS) join_test.cpp join.cpp discovery.cpp ../core/core.cpp -o $@
join-test: build/join-test
	./build/join-test
	python3 -B test_join_mutants.py
.PHONY: join-test

# Read-only environment provider and opt-in setter guards, game-free.
build/environment-test: environment_test.cpp environment.cpp discovery.cpp | build
	$(CXX) $(FLAGS) environment_test.cpp environment.cpp discovery.cpp -o $@
environment-test: build/environment-test
	./build/environment-test
	python3 -B test_environment_mutants.py
.PHONY: environment-test

# Native structure ownership, label likes, and the native history polling interval.
SOCIAL_SRC = structure_social_test.cpp structure_social.cpp discovery.cpp
SOCIAL_MUTANTS = SOCIAL_BIND SOCIAL_CODE SOCIAL_HALF SOCIAL_ID SOCIAL_LIKES SOCIAL_OWN SOCIAL_PACE SOCIAL_REPEAT SOCIAL_STALE SOCIAL_XBOX_STATE
build/structure-social-test: $(SOCIAL_SRC) structure_social.h codepins.h image.h | build
	$(CXX) $(FLAGS) $(SOCIAL_SRC) -o $@
structure-social-test: build/structure-social-test
	./build/structure-social-test
	python3 -B mutants.py --sources "$(SOCIAL_SRC)" --prefix build/mutant-social- $(SOCIAL_MUTANTS) && echo KILLED $(words $(SOCIAL_MUTANTS)) structure social mutants
.PHONY: structure-social-test

build/playerstats-test: playerstats_test.cpp playerstats.cpp playerstats.h serverinfo.cpp serverinfo.h dialog.cpp discovery.cpp | build
	$(CXX) $(FLAGS) playerstats_test.cpp playerstats.cpp serverinfo.cpp dialog.cpp discovery.cpp -o $@
playerstats-test: build/playerstats-test
	./build/playerstats-test
	python3 -B mutants.py --sources "playerstats_test.cpp playerstats.cpp serverinfo.cpp dialog.cpp discovery.cpp" --prefix build/mutant-playerstats- PLAYERSTATS_BOUND PLAYERSTATS_OWN PLAYERSTATS_UNITS PLAYERSTATS_EMPTY
.PHONY: playerstats-test
test: playerstats-test

TRAVEL_SOURCES := travel_test.cpp travel.cpp structures.cpp discovery.cpp serverinfo.cpp playerstats.cpp
build/travel-test: $(TRAVEL_SOURCES) travel.h serverinfo.h structures.h | build
	$(CXX) $(FLAGS) $(TRAVEL_SOURCES) -o $@
travel-test: build/travel-test
	./build/travel-test
	MUTANT_JOBS=$${MUTANT_JOBS:-2} python3 -B mutants.py --sources "$(TRAVEL_SOURCES)" --prefix build/mutant-travel- TRAVEL_LOCAL TRAVEL_BOUNDS TRAVEL_STRUCTURE TRAVEL_GRANT TRAVEL_MENU_EVENT TRAVEL_TABLE TRAVEL_POLL
.PHONY: travel-test
test: travel-test

SPECTATE_SOURCES := spectate_test.cpp spectate.cpp puppet.cpp pose.cpp discovery.cpp
SPECTATE_MUTANTS := SPECTATE_CAMERA_PARENT SPECTATE_CAMERA_UNIQUE SPECTATE_CAMERA_IDENTITY SPECTATE_OFFSET SPECTATE_PITCH SPECTATE_FINITE SPECTATE_SELF SPECTATE_TARGET_VISIBLE SPECTATE_NO_BODY SPECTATE_BODY_GONE SPECTATE_BODY_CHANGED SPECTATE_LOCAL_GATE SPECTATE_WORLD SPECTATE_ESC SPECTATE_RESTORE SPECTATE_INPUT SPECTATE_SWITCH_SAVE SPECTATE_STAMP SPECTATE_PARSE SPECTATE_FRAME SPECTATE_OVERRIDE SPECTATE_COMPONENT_RANGE SPECTATE_PUSH_TOP SPECTATE_COVERED SPECTATE_POP_FOREIGN SPECTATE_POP_GONE SPECTATE_POP_TWICE SPECTATE_POP_RELEASE SPECTATE_TEMPLATE_TOP SPECTATE_TEMPLATE_PARENT SPECTATE_THIRD_DS SPECTATE_REFUSAL_MARKER SPECTATE_RESOURCE_THIRD SPECTATE_FLYOVER_EMPTY SPECTATE_SCRIPT_LATCH
build/spectate-test: $(SPECTATE_SOURCES) spectate.h double.h puppet.h pose.h fake_memory.h localplayer.h gamelayout.h | build
	$(CXX) $(FLAGS) $(SPECTATE_SOURCES) -o $@
spectate-test: build/spectate-test
	./build/spectate-test
	python3 -B mutants.py --sources "$(SPECTATE_SOURCES)" --prefix build/mutant-spectate- $(SPECTATE_MUTANTS) && echo KILLED 35 spectate mutants
.PHONY: spectate-test
test: spectate-test

# Group voidouts: pure sync with a fake game, plus the real server in memory.
# Timefall wear kept in step (groupwear.h): what each game says of the structures near, and what it follows.
build/groupwear-test: groupwear_test.cpp groupwear.cpp groupwear.h groupsupply.cpp groupsupply.h groupevents.cpp groupevents.h own_strand.cpp own_strand.h structures.cpp discovery.cpp ../world/json.h | build
	$(CXX) $(FLAGS) -pthread groupwear_test.cpp groupwear.cpp groupsupply.cpp groupevents.cpp own_strand.cpp structures.cpp discovery.cpp -o $@
groupwear-test: build/groupwear-test
	./build/groupwear-test
	python3 -B mutants.py --sources "groupwear_test.cpp groupwear.cpp groupsupply.cpp groupevents.cpp own_strand.cpp structures.cpp discovery.cpp" --prefix build/mutant-groupwear- GROUPWEAR_GRACE GROUPWEAR_NEAR GROUPWEAR_READY GROUPWEAR_OWNER GROUPWEAR_CLAMP GROUPWEAR_THRESHOLD && echo KILLED 6 groupwear mutants
test: groupwear-test
.PHONY: groupwear-test
build/groupvoidouts-test: groupvoidouts_test.cpp groupvoidouts.cpp groupvoidouts.h voidout.cpp voidout.h groupevents.cpp groupevents.h discovery.cpp ../world/voidouts.h | build
	$(CXX) $(FLAGS) groupvoidouts_test.cpp groupvoidouts.cpp voidout.cpp groupevents.cpp discovery.cpp -o $@
groupvoidouts-test: build/groupvoidouts-test
	./build/groupvoidouts-test
test: groupvoidouts-test
.PHONY: groupvoidouts-test
# Delivery board: memory reader, on-change pacing, server response and its fake-world adapter.
build/board-test: board_test.cpp board.cpp board.h discovery.cpp ../world/board.h ../world/json.h | build
	$(CXX) $(FLAGS) board_test.cpp board.cpp discovery.cpp -o $@
build/fake-board-base.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMUTANT_BOARD_BASE -DMOD_FAKE_NETWORK -fPIC -shared $(SRC) -o $@
board-test: build/board-test
	./build/board-test
	python3 -B mutants.py --sources "board_test.cpp board.cpp discovery.cpp" --prefix build/mutant-board- BOARD_OWN_ORDERS BOARD_RATE BOARD_REPEAT BOARD_INACTIVE
.PHONY: board-test
COLOURS_SOURCES = colours_test.cpp colours.cpp nametag.cpp notice.cpp chat.cpp serverinfo.cpp playerstats.cpp dialog.cpp discovery.cpp ../core/core.cpp
build/colours-test: $(COLOURS_SOURCES) colours.h ../world/colours.h | build
	$(CXX) $(FLAGS) $(COLOURS_SOURCES) -o $@
colours-test: build/colours-test
	./build/colours-test
	python3 -B mutants.py --sources "$(COLOURS_SOURCES)" --prefix build/mutant-colours- COLOURS_LOOKUP COLOURS_PARSE COLOURS_TAG COLOURS_NOTICE COLOURS_LIST COLOURS_CHAT COLOURS_DESCRIBE
.PHONY: colours-test
test: colours-test

# The group fight fake-world mutants run side by side using mutants.parallel.
FIGHT_GROUP_FAKES = build/fake-fight-double.so build/fake-fight-no-handoff.so build/fake-fight-two-owners.so build/fake-fight-area-zero.so
$(FIGHT_GROUP_FAKES): build/fight-fakes.stamp
build/fight-fakes.stamp: $(SRC) $(GENERATED) build_fight_fakes.py build/fake.so
	python3 -B build_fight_fakes.py
	touch $@
fights-group-test: build/fake.so $(FIGHT_GROUP_FAKES) ../world/build/openstrand-server
	MUTANT_JOBS=$${MUTANT_JOBS:-2} python3 -B test_fights_group.py ../world/build/openstrand-server
.PHONY: fights-group-test
test: fights-group-test

fights-test: build/fights-test
	./build/fights-test
	python3 -B mutants.py --sources "$(FIGHTS_SRC)" --prefix build/mutant-fights- FIGHT_VISITOR_HOSTS FIGHT_OWN FIGHT_HEAL FIGHT_KILL FIGHT_ECHO FIGHT_DOUBLE FIGHT_KILL_CLAIM FIGHT_RELEASE FIGHT_GONE_CLEARS FIGHT_COPY_STAYS FIGHT_END_LOADING FIGHT_BOSS_OFFERED FIGHT_PENDING_HIT FIGHT_HANDOFF_RECEIPTS FIGHT_NO_HANDOFF FIGHT_TWO_OWNERS RELAY_FIGHT_REUSE FIGHT_AREA_ZERO FIGHT_SLOTS FIGHT_CLEAR_SAME_LOOK FIGHT_BRING_ONCE FIGHT_PHANTOM_COPY FIGHT_FINISH_OFF FIGHT_FINISH_NO_FLOOR FIGHT_CATCH_DEFEAT_IGNORED FIGHT_CATCH_ID_UNCHECKED FIGHT_CATCH_PLAIN_GONE FIGHT_CATCH_ANNIHILATE_WAITS FIGHT_BOSS_KEPT FIGHT_PLACES_OFF FIGHT_PLACES_LAST FIGHT_UNFOLLOW_OFF FIGHT_YIELD_OFF FIGHT_YIELD_DAMAGE_TWICE FIGHT_YIELD_KEPT FIGHT_NEAR_CAUGHT FIGHT_YIELD_CAUGHT FIGHT_NEAR_STALE FIGHT_YIELD_NO_MARGIN FIGHT_YIELD_NO_HOLD FIGHT_YIELD_DURING_ATTACK RELAY_YIELD_ANY RELAY_YIELD_DROPS BROADCAST_YIELD_DROPS FIGHT_TRANSFER_LETS_GO && echo KILLED 44 fights mutants
game-thread-test: fights-test
.PHONY: fights-test

# Death animation for other players (death_pose.h) and Photo Mode with others (photo_mode.h): pure tests + mutants.
DEATHPOSE_SRC = death_pose_test.cpp death_pose.cpp others.cpp double.cpp puppet.cpp pose.cpp providers.cpp controls.cpp nametag.cpp gear.cpp carry_visual.cpp carry_place.cpp cargo_stack.cpp discovery.cpp ../core/core.cpp
DEATHPOSE_MUTANTS = DEATHPOSE_AXES DEATHPOSE_LIFT DEATHPOSE_COLLAPSE_BIT DEATHPOSE_STAY_COLLAPSING DEATHPOSE_ANCHOR DEATHPOSE_RESPAWN_HIDE DEATHPOSE_RESPAWN_SHOW DEATHPOSE_FIRST_LYING DEATHPOSE_PRUNE DEATHPOSE_POSES_OFF DEATHPOSE_PRIVATE DEATHPOSE_PRIVATE_ANCHOR DEATHPOSE_RESIDUE
build/death-pose-test: $(DEATHPOSE_SRC) death_pose.h others.h double.h puppet.h | build
	$(CXX) $(FLAGS) $(DEATHPOSE_SRC) -o $@
death-pose-test: build/death-pose-test
	./build/death-pose-test
	python3 -B mutants.py --sources "$(DEATHPOSE_SRC)" --prefix build/mutant-deathpose- $(DEATHPOSE_MUTANTS) && echo KILLED 13 death pose mutants
test: death-pose-test
.PHONY: death-pose-test

PHOTOMODE_SRC = photo_mode_test.cpp photo_mode.cpp others.cpp ui.cpp double.cpp puppet.cpp pose.cpp providers.cpp controls.cpp nametag.cpp gear.cpp carry_visual.cpp carry_place.cpp cargo_stack.cpp discovery.cpp ../core/core.cpp
PHOTOMODE_MUTANTS = PHOTOMODE_PAGE PHOTOMODE_LOADING PHOTOMODE_FREEZE PHOTOMODE_KEEP_PAUSED PHOTOMODE_GRACE_KEEP PHOTOMODE_GRACE_EXPIRE PHOTOMODE_GRACE_FLAG PHOTOMODE_LOCAL_HOLD PHOTOMODE_UNDRESS PAUSE_FLAG PAUSE_CUTSCENE
build/photo-mode-test: $(PHOTOMODE_SRC) photo_mode.h others.h ui.h double.h puppet.h | build
	$(CXX) $(FLAGS) $(PHOTOMODE_SRC) -o $@
photo-mode-test: build/photo-mode-test
	./build/photo-mode-test
	python3 -B mutants.py --sources "$(PHOTOMODE_SRC)" --prefix build/mutant-photomode- $(PHOTOMODE_MUTANTS) && echo KILLED 11 photo mode mutants
test: photo-mode-test
.PHONY: photo-mode-test

# TEST-ONLY fast-timers mode (../docs/reference/fast-timers.md): default off, shrinks mod timers when enabled, refused
# in COOP_RELEASE.
FAST_TIMERS_SRC = fast_timers_test.cpp config.cpp strand_notices.cpp lostcargo.cpp serverworld.cpp chat.cpp serverinfo.cpp playerstats.cpp dialog.cpp mapicons.cpp colours.cpp board.cpp groupmarkers.cpp marker.cpp groupfootpaths.cpp groupevents.cpp groupsigns.cpp livebuild.cpp parked.cpp vehicleextra.cpp handover.cpp vehicleload.cpp together.cpp online.cpp offer_strand.cpp own_strand.cpp received.cpp structures.cpp groupwear.cpp groupsupply.cpp groupweather.cpp weather.cpp environment.cpp enemies.cpp fights.cpp bts.cpp storyboss.cpp ui.cpp groupreplay.cpp grouporders.cpp orders.cpp groupscan.cpp groupsignals.cpp signals.cpp rescue.cpp carryplayer.cpp testmode.cpp roster.cpp notice.cpp nametag.cpp discovery.cpp ../core/core.cpp ../core/broadcast_client.cpp $(CODEPATCH_LIB)
build/fast-timers-test: $(FAST_TIMERS_SRC) | build
	$(CXX) $(FLAGS) $(FAST_TIMERS_SRC) -o $@
fast-timers-test: build/fast-timers-test
	./build/fast-timers-test
	$(CXX) $(FLAGS) -DCOOP_RELEASE $(FAST_TIMERS_SRC) -o build/fast-timers-release-test && ./build/fast-timers-release-test
	$(CXX) $(FLAGS) -DCOOP_RELEASE unit.cpp config.cpp providers.cpp pose.cpp discovery.cpp ../core/core.cpp -o build/unit-release && ./build/unit-release
	@$(CXX) $(FLAGS) -DCOOP_RELEASE -DMUTANT_CONFIG_GODMODE_RELEASE unit.cpp config.cpp providers.cpp pose.cpp discovery.cpp ../core/core.cpp -o build/unit-release-godmode && if ./build/unit-release-godmode >/dev/null 2>&1; then echo SURVIVED CONFIG_GODMODE_RELEASE; exit 1; else echo KILLED MUTANT_CONFIG_GODMODE_RELEASE; fi
	@$(CXX) $(FLAGS) -DCOOP_RELEASE -DMUTANT_CONFIG_TITLE_FLOW_NEWGAME_RELEASE unit.cpp config.cpp providers.cpp pose.cpp discovery.cpp ../core/core.cpp -o build/unit-release-titleflow && if ./build/unit-release-titleflow >/dev/null 2>&1; then echo SURVIVED CONFIG_TITLE_FLOW_NEWGAME_RELEASE; exit 1; else echo KILLED MUTANT_CONFIG_TITLE_FLOW_NEWGAME_RELEASE; fi
	python3 -B mutants.py --sources "$(FAST_TIMERS_SRC)" --prefix build/mutant-fast-timers- FAST_TIMERS_DEFAULT_ON && echo KILLED 1 mod fast-timers mutant
test: fast-timers-test
.PHONY: fast-timers-test

# Jobs (jobs.h, jobaction.h, docs/reference/features/jobs.md): the format, the runner, the convoy's merge, the track's replay and the
# actions' gates, game-free; one mutant for every protection.
JOBS_SRC = jobs_test.cpp commands.cpp jobs.cpp raid.cpp picks.cpp ../common/characters.cpp hostile.cpp hostiledmg.cpp jobaction.cpp jobrunner.cpp jobclient.cpp passers.cpp jobboard.cpp route.cpp ../vendor/monocypher/monocypher.c ../vendor/monocypher/monocypher-ed25519.c
JOBS_MUTANTS = JOB_EVENT_OF_ONE_SIDE JOB_BOSS_ALONE JOB_NEAREST_NEITHER JOB_CARE_COUNTS JOB_CARE_FOR_EVER JOB_FACTION_SIDE JOB_CP_NAME JOB_LATE_HOSTS JOB_PENALTY_REFUSED JOB_MOST_NOT_FREE JOB_BROUGHT_TWICE JOB_BROUGHT_ANYONES JOB_TO_WHO_HAS_IT JOB_CONVOY_REPORTED JOB_EACH_TOGETHER JOB_CRATES_MIXED JOB_LOST_UNHAD JOB_POINTS_LAST JOB_QUEUE_PLAIN JOB_ROLLS_UNSAID JOB_GATE_TRACK JOB_PICK_TRACK JOB_PICK_BEFORE JOB_HELD_LOST JOB_NEAR_ANYWHERE JOB_OBJECT_NAME_RULES JOB_SPAWN_KIND_RATE JOB_POST_REFUSED_SILENT JOB_SPAWN_RESULT_ANY JOB_SPAWN_REFUSED_WAITS JOB_COMMAND_LINE_SHORT JOB_RESULT_STORM JOB_REPORT_5XX_DROPS JOB_BEATEN_VANISHES JOB_BEATEN_STANDS JOB_ROUTE_DROPPED TRAPOPT_FAMILY_ANY JOB_SPAWN_LIMIT JOB_SPAWN_BEHAVIOUR JOB_SPAWN_KEPT JOB_SPAWN_TIER JOB_ORDER_IGNORED JOB_ONCE_TWICE JOB_POLYGON_OPEN JOB_MERGE_DOUBLE JOB_TIER_IGNORED JOB_RAW_COMMAND JOB_SUSPEND_CHECKS JOB_TRAP_ANY_BOSS JOB_CLEANUP_SKIPPED JOB_POLICY_LOCAL JOB_POLICY_CONSENT JOB_REPORT_UNBATCHED JOB_REPORT_TEAM_ZERO JOB_DIGEST_RUNNER JOB_CAPTION_PILE JOB_REPLAY_EXACT JOB_REPLAY_START_EXACT JOB_REPORT_FREE_TOGETHER JOB_TRAP_STAGE_AFTER JOB_RUN_SERIAL JOB_TELOP_OWNER JOB_REPORT_ADDRESS JOB_WORKER_DROPS JOB_MEMBERS_ONLY JOB_ARENA_TRUST JOB_ARENA_BOUND JOB_COOP_SPAN JOB_TRAP_SELF_ONLY JOB_TRAP_COPY_ANYWHERE JOB_BOSS_TRAP_TWICE JOB_TRAP_COPY_KEPT JOB_ARENA_LIFE JOB_ARENA_UNGATED JOB_ARENA_VISIT JOB_TRAP_PER_FIGHT JOB_ARENA_ONE STORY_UNVERIFIED STORY_BOSS_NO_BEAT STORY_ORDER_NO_PROGRESS STORY_ANY_DETAIL JOBBOARD_UNUSABLE_LOADS HOSTILE_FLOOR HOSTILE_ANYONE HOSTILE_UNCONSENTED HOSTILE_MODE HOSTILE_SAFE_ZONE HOSTILE_ONCE HOSTILE_STUNLOCK HOSTILE_DEFAULT_ON HOSTILE_ACTION_RULE HOSTILE_TEAM_RULE HOSTILE_BOSS_ECHO HOSTILE_SCORE_RESET HOSTILE_BATTERY_STAMINA HOSTILE_WRITE_UNCHECKED HOSTILE_READBACK JOB_CLEARED_UNFIRED JOB_RUN_TRAP_STAGE JOB_TRAP_DEFEAT_STAGE JOB_TRAP_LIFE_SILENT JOB_TRAP_CLEARED_LOCAL JOB_TRAP_DESPAWN_LOCAL JOB_TRAP_DESPAWN_ECHO JOB_TRAP_SYNC_REPORTED JOB_GAMES_ANY LASTRUN_UNLOAD TRAPOPT_NAME_WORDS TRAPOPT_NAME_JSON TRAPOPT_SYNC_OWNER_DEFAULT JOB_STEER_OWNER_SELF JOB_CATCHFEED_DEFEAT_IGNORED JOB_CATCHFEED_ANNIHILATE_BEATS JOB_CATCHFEED_OUTCOME_KEPT JOB_MOVES_ALONE JOB_LAST_UNSAID
build/jobs-test: $(JOBS_SRC) commands.h jobs.h cargokinds.h vehiclekinds.h skykinds.h spawnkinds.h trapopts.h assets.h storyjobs.inc hostile.h testmode.h jobaction.h jobrunner.h jobclient.h jobboard.h route.h ../world/json.h | build
	$(CXX) $(FLAGS) $(JOBS_SRC) -o $@
jobs-test: build/jobs-test
	./build/jobs-test
	python3 -B mutants.py --sources "$(JOBS_SRC)" --prefix build/mutant-jobs- $(JOBS_MUTANTS) && echo KILLED $(words $(JOBS_MUTANTS)) jobs mutants
.PHONY: jobs-test
test: jobs-test
# Strandbox, the job editor (jobeditor.h): pages, pickers, edits checked by the job parser, the dry run's document in the
# runner; one mutant for every protection.
JOBEDITOR_SRC = commands.cpp jobeditor_test.cpp kits.cpp jobeditor.cpp buildmerge.cpp scenejob.cpp scene.cpp jobaction.cpp jobs.cpp raid.cpp picks.cpp ../common/characters.cpp route.cpp ../vendor/monocypher/monocypher.c ../vendor/monocypher/monocypher-ed25519.c
JOBEDITOR_MUTANTS = STRANDBOX_DRAG_STEPS STRANDBOX_LANDED_STEPS SCENEJOB_DANGLING STRANDBOX_OBJECT_LEFT STRANDBOX_SAVE_OVER STRANDBOX_AUTOSAVE_OVER COMMAND_ARGUMENTS_SPACES STRANDBOX_UNSETTLED STRANDBOX_SPAWN_ANY STRANDBOX_NO_CHECK STRANDBOX_SAVE_INVALID STRANDBOX_TRAP_ANY STRANDBOX_UNDO_KEEPS STRANDBOX_PUBLISH_ANY STRANDBOX_POLYGON_SAME STRANDBOX_POLYGON_LINE STRANDBOX_ARENA_ANY STRANDBOX_MANAGED_EDIT STRANDBOX_EVERY_ONCE STRANDBOX_STORY_PLACES STRANDBOX_ACTION_LAST STRANDBOX_DEFEAT_KEPT STRANDBOX_STAGES_REBUILT STRANDBOX_BAND_FLIPPED STRANDBOX_CORNER_QUANT STRANDBOX_CLEARED_SELF
build/jobeditor-test: $(JOBEDITOR_SRC) commands.h jobeditor.h jobaction.h jobs.h spawnkinds.h trapopts.h assets.h storyjobs.inc route.h ../world/json.h | build
	$(CXX) $(FLAGS) $(JOBEDITOR_SRC) -o $@
jobeditor-test: build/jobeditor-test
	./build/jobeditor-test
	python3 -B mutants.py --sources "$(JOBEDITOR_SRC)" --prefix build/mutant-jobeditor- $(JOBEDITOR_MUTANTS) && echo KILLED $(words $(JOBEDITOR_MUTANTS)) Strandbox mutants
.PHONY: jobeditor-test
test: jobeditor-test
# The Strandbox scene (scene.h): the editor's list of placed things and its undoable edits.
SCENE_SRC = scene_test.cpp scene.cpp route.cpp ../vendor/monocypher/monocypher.c
SCENE_MUTANTS = SCENE_UNDO_ORDER SCENE_ID_REUSED SCENE_TURN_IN_PLACE SCENE_COPY_SAME_GROUP SCENE_PICK_BEHIND
build/scene-test: $(SCENE_SRC) scene.h route.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(SCENE_SRC) -o $@
scene-test: build/scene-test
	./build/scene-test
	python3 -B mutants.py --sources "$(SCENE_SRC)" --prefix build/mutant-scene- $(SCENE_MUTANTS) && echo KILLED $(words $(SCENE_MUTANTS)) scene mutants
.PHONY: scene-test
test: scene-test
build/stageset-test: stageset_test.cpp stageset.cpp stageset.h | build
	$(CXX) $(FLAGS) stageset_test.cpp stageset.cpp -o $@
stageset-test: build/stageset-test
	./build/stageset-test
.PHONY: stageset-test
# The editor's screens as pictures, without the game: build/overlay-shot SCREEN BACKGROUND.ppm OUT.ppm FONTS/
build/overlay-shot: help.cpp help.h hudcards.cpp hudcards.h rowwords.h groupmenu.cpp groupmenu.h overlay_words.cpp ../common/tongue.cpp ../common/build/tongue_tables.inc arena.cpp arena.h cards.cpp cards.h finder.cpp finder.h overlay_shot.cpp overlay_shot.h overlay_ui.cpp overlay_ui.h overlay.cpp overlay.h creator.cpp places.cpp creator.h icons.h flyedit.cpp kits.cpp jobeditor.cpp buildmerge.cpp scenejob.cpp scene.cpp commands.cpp jobaction.cpp jobs.cpp raid.cpp picks.cpp ../common/characters.cpp route.cpp | build
	$(CXX) $(FLAGS) -DOVERLAY_SHOT -w overlay_shot.cpp help.cpp discovery.cpp chatfeed.cpp hudcards.cpp hudtext.cpp groupmenu.cpp overlay_words.cpp ../common/tongue.cpp arena.cpp cards.cpp finder.cpp jobclient.cpp passers.cpp jobrunner.cpp hostile.cpp hostiledmg.cpp overlay_ui.cpp overlay.cpp creator.cpp places.cpp flyedit.cpp kits.cpp jobeditor.cpp buildmerge.cpp scenejob.cpp scene.cpp commands.cpp jobaction.cpp jobs.cpp raid.cpp picks.cpp ../common/characters.cpp route.cpp ../vendor/monocypher/monocypher.c ../vendor/monocypher/monocypher-ed25519.c ../vendor/imgui/imgui.cpp ../vendor/imgui/imgui_draw.cpp ../vendor/imgui/imgui_tables.cpp ../vendor/imgui/imgui_widgets.cpp -o $@
test: stageset-test
# The game's own names of its items (itemnames.h).
ITEMNAMES_SRC = itemnames_test.cpp itemnames.cpp ordernames.cpp discovery.cpp
build/itemnames-test: $(ITEMNAMES_SRC) itemnames.h ordernames.h commands.h discovery.h | build
	$(CXX) $(FLAGS) $(ITEMNAMES_SRC) -o $@
itemnames-test: build/itemnames-test
	./build/itemnames-test
	python3 -B mutants.py --sources "$(ITEMNAMES_SRC)" --prefix build/mutant-itemnames- ITEMNAMES_ANY_TEXT ITEMNAMES_FREE_SLOTS ITEMNAMES_ANY_LIST ITEMNAMES_NOT_FOUND_ONES
.PHONY: itemnames-test
test: itemnames-test
# The group's menu (groupmenu.h): lists, previews, what is sent.
GROUPMENU_SRC = groupmenu_test.cpp groupmenu.cpp
build/groupmenu-test: $(GROUPMENU_SRC) groupmenu.h overlay.h icons.h ../world/json.h ../common/json.h ../world/groupstory_format.h ../world/storysave_format.h | build
	$(CXX) $(FLAGS) $(GROUPMENU_SRC) -o $@
groupmenu-test: build/groupmenu-test
	./build/groupmenu-test
	python3 -B mutants.py --sources "$(GROUPMENU_SRC)" --prefix build/mutant-groupmenu- GROUPMENU_HIMSELF GROUPMENU_PERSON_TWICE GROUPMENU_BROKEN_LAST GROUPMENU_VALUES_APART GROUPMENU_HOSTS_SETTING GROUPMENU_SETTING_NOW GROUPMENU_STALE GROUPMENU_LATE_CARD GROUPMENU_OLD GROUPMENU_OWN_DOING GROUPMENU_ASIDE_ALL GROUPMENU_NO_PREVIEW GROUPMENU_KEY_CLOSES_AND_SHOWS GROUPMENU_QUESTION_LATER GROUPMENU_ANY_ORDER
.PHONY: groupmenu-test
test: groupmenu-test
# The mod's questions on a card of the overlay (askbox.h, cardhands.h).
ASKBOX_SRC = askbox_test.cpp askbox.cpp cardhands.cpp storydialog.cpp dialog.cpp debugmenu.cpp commands.cpp discovery.cpp overlay.cpp overlay_words.cpp ../common/tongue.cpp ../common/ownkeys.cpp
build/askbox-test: $(ASKBOX_SRC) askbox.h cardhands.h storydialog.h dialog.h overlay.h ../common/build/tongue_tables.inc | build
	$(CXX) $(FLAGS) $(ASKBOX_SRC) -o $@
askbox-test: build/askbox-test
	./build/askbox-test
	python3 -B mutants.py --sources "$(ASKBOX_SRC)" --prefix build/mutant-askbox- ASKBOX_ANY_BRACKET ASKBOX_NO_QUIET ASKBOX_UNSEEN CARDHANDS_OPENING_PRESS CARDHANDS_LATE_POINTER
.PHONY: askbox-test
test: askbox-test
# The story's rows as cards of the overlay (hudcards.h).
HUDCARDS_SRC = hudcards_test.cpp hudcards.cpp hudtext.cpp
CHATFEED_SRC = chatfeed_test.cpp chatfeed.cpp
build/chatfeed-test: $(CHATFEED_SRC) chatfeed.h overlay.h | build
	$(CXX) $(FLAGS) $(CHATFEED_SRC) -o $@
chatfeed-test: build/chatfeed-test
	./build/chatfeed-test
	python3 -B mutants.py --sources "$(CHATFEED_SRC)" --prefix build/mutant-chatfeed- CHATFEED_STAYS
.PHONY: chatfeed-test
test: chatfeed-test
build/hudcards-test: $(HUDCARDS_SRC) hudcards.h hudtext.h hudcover.h overlay.h | build
	$(CXX) $(FLAGS) $(HUDCARDS_SRC) -o $@
hudcards-test: build/hudcards-test
	./build/hudcards-test
	python3 -B mutants.py --sources "$(HUDCARDS_SRC)" --prefix build/mutant-hudcards- HUDCARDS_MARKS
.PHONY: hudcards-test
test: hudcards-test
build/finder-test: finder_test.cpp finder.cpp finder.h overlay.h jobclient.cpp passers.cpp jobs.cpp raid.cpp picks.cpp ../common/characters.cpp route.cpp | build
	$(CXX) $(FLAGS) finder_test.cpp finder.cpp jobclient.cpp passers.cpp jobs.cpp raid.cpp picks.cpp ../common/characters.cpp route.cpp jobrunner.cpp jobaction.cpp hostile.cpp hostiledmg.cpp commands.cpp ../vendor/monocypher/monocypher.c ../vendor/monocypher/monocypher-ed25519.c -o $@
finder-test: build/finder-test
	./build/finder-test
	python3 -B mutants.py --sources "finder_test.cpp finder.cpp jobclient.cpp passers.cpp jobs.cpp raid.cpp picks.cpp ../common/characters.cpp route.cpp jobrunner.cpp jobaction.cpp hostile.cpp hostiledmg.cpp commands.cpp ../vendor/monocypher/monocypher.c ../vendor/monocypher/monocypher-ed25519.c" --prefix build/mutant-finder- LAND_EDGE GOAL_TOLD_AGAIN && echo KILLED 2 finder mutants
.PHONY: finder-test
test: finder-test
TOUR_SRC = tour_test.cpp tour.cpp flycam.cpp groundz.cpp discovery.cpp jobs.cpp raid.cpp picks.cpp ../common/characters.cpp route.cpp ../vendor/monocypher/monocypher.c ../vendor/monocypher/monocypher-ed25519.c
build/tour-test: $(TOUR_SRC) tour.h flycam.h jobs.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(TOUR_SRC) -o $@
tour-test: build/tour-test
	./build/tour-test
.PHONY: tour-test
test: tour-test
RIVAL_SRC = rival_test.cpp rival.cpp jobs.cpp raid.cpp picks.cpp ../common/characters.cpp route.cpp ../vendor/monocypher/monocypher.c ../vendor/monocypher/monocypher-ed25519.c
build/rival-test: $(RIVAL_SRC) rival.h jobs.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(RIVAL_SRC) -o $@
rival-test: build/rival-test
	./build/rival-test
.PHONY: rival-test
test: rival-test
# A route as something large goes along it (track.h).
build/track-test: track_test.cpp track.h ../common/test_support.h | build
	$(CXX) $(FLAGS) track_test.cpp -o $@
track-test: build/track-test
	./build/track-test
.PHONY: track-test
test: track-test
# What only goes on while somebody is with it (escort.h).
build/escort-test: escort_test.cpp escort.h track.h ../common/test_support.h | build
	$(CXX) $(FLAGS) escort_test.cpp -o $@
escort-test: build/escort-test
	./build/escort-test
.PHONY: escort-test
test: escort-test
# Portals: in at the one, out at the other (portals.h).
build/portals-test: portals_test.cpp portals.h ../common/test_support.h | build
	$(CXX) $(FLAGS) portals_test.cpp -o $@
portals-test: build/portals-test
	./build/portals-test
	python3 -B mutants.py --sources "portals_test.cpp" --prefix build/mutant-portals- PORTALS_FEET PORTALS_RIM PORTALS_CARRIED && echo KILLED 3 portal mutants
.PHONY: portals-test
test: portals-test
build/pain-test: pain_test.cpp pain.h | build
	$(CXX) $(FLAGS) pain_test.cpp -o $@
pain-test: build/pain-test
	./build/pain-test
	python3 -B mutants.py --sources "pain_test.cpp" --prefix build/mutant-pain- PAIN_ECHO && echo KILLED 1 pain mutant
.PHONY: pain-test
test: pain-test
TETHER_SRC = tether_test.cpp leap.cpp field.cpp
TETHER_MUTANTS = LEAP_NO_ROPE LEAP_ROPE_SLACK LEAP_EDGE_LOST
build/tether-test: $(TETHER_SRC) tether.h leap.h field.h forcekinds.h | build
	$(CXX) $(FLAGS) $(TETHER_SRC) -o $@
tether-test: build/tether-test
	./build/tether-test
	python3 -B mutants.py --sources "$(TETHER_SRC)" --prefix build/mutant-tether- $(TETHER_MUTANTS) && echo KILLED $(words $(TETHER_MUTANTS)) tether mutants
.PHONY: tether-test
test: tether-test
LEAP_SRC = leap_test.cpp leap.cpp field.cpp
LEAP_MUTANTS = LEAP_LONG_STRAND LEAP_LOOK_UP LEAP_DRAGS
build/leap-test: $(LEAP_SRC) leap.h field.h shove.h | build
	$(CXX) $(FLAGS) $(LEAP_SRC) -o $@
leap-test: build/leap-test
	./build/leap-test
	python3 -B mutants.py --sources "$(LEAP_SRC)" --prefix build/mutant-leap- $(LEAP_MUTANTS) && echo KILLED $(words $(LEAP_MUTANTS)) leap mutants
MACHINE_SRC = machine_test.cpp machine.cpp field.cpp
build/machine-test: $(MACHINE_SRC) machine.h field.h | build
	$(CXX) $(FLAGS) $(MACHINE_SRC) -o $@
machine-test: build/machine-test
	./build/machine-test
RIG_SRC = rig_test.cpp rig.cpp machine.cpp field.cpp
build/rig-test: $(RIG_SRC) rig.h machine.h field.h scenerykinds.h | build
	$(CXX) $(FLAGS) $(RIG_SRC) -o $@
rig-test: build/rig-test
	./build/rig-test
TRUCKWORKS_SRC = truckworks_test.cpp truckworks.cpp
build/truckworks-test: $(TRUCKWORKS_SRC) truckworks.h | build
	$(CXX) $(FLAGS) $(TRUCKWORKS_SRC) -o $@
truckworks-test: build/truckworks-test
	./build/truckworks-test
CHANGER_SRC = changer_test.cpp machine.cpp field.cpp
build/changer-test: $(CHANGER_SRC) changer.h machine.h field.h | build
	$(CXX) $(FLAGS) $(CHANGER_SRC) -o $@
changer-test: build/changer-test
	./build/changer-test
TRAIN_SRC = train_test.cpp train.cpp field.cpp
build/train-test: $(TRAIN_SRC) train.h field.h | build
	$(CXX) $(FLAGS) $(TRAIN_SRC) -o $@
train-test: build/train-test
	./build/train-test
BEAST_SRC = beast_test.cpp beast.cpp
build/beast-test: $(BEAST_SRC) beast.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(BEAST_SRC) -o $@
beast-test: build/beast-test
	./build/beast-test
GIANT_SRC = giant_test.cpp giant.cpp
build/giant-test: $(GIANT_SRC) giant.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(GIANT_SRC) -o $@
giant-test: build/giant-test
	./build/giant-test
.PHONY: leap-test machine-test truckworks-test rig-test train-test changer-test beast-test giant-test
test: leap-test machine-test truckworks-test rig-test train-test changer-test beast-test giant-test
HIGGSREADY_SRC = higgsready_test.cpp higgsready.cpp codepatch.cpp hotload.cpp discovery.cpp
build/higgsready-test: $(HIGGSREADY_SRC) higgsready.h bt_layout.h codepatch.h hotload.h gamelayout.h discovery.h wrapguard.h | build
	$(CXX) $(FLAGS) $(HIGGSREADY_SRC) -o $@
higgsready-test: build/higgsready-test
	./build/higgsready-test
	python3 -B mutants.py --sources "$(HIGGSREADY_SRC)" --prefix build/mutant-higgsready- HIGGSREADY_ANY && echo KILLED 1 higgsready mutant
.PHONY: higgsready-test
test: higgsready-test
SETUPWATCH_SRC = setupwatch_test.cpp setupwatch.cpp discovery.cpp
build/setupwatch-test: $(SETUPWATCH_SRC) setupwatch.h gamelayout.h discovery.h | build
	$(CXX) $(FLAGS) $(SETUPWATCH_SRC) -o $@
setupwatch-test: build/setupwatch-test
	./build/setupwatch-test
.PHONY: setupwatch-test
test: setupwatch-test
SIGHT_SRC = sight_test.cpp sight.cpp
build/sight-test: $(SIGHT_SRC) sight.h overlay.h groundz.h | build
	$(CXX) $(FLAGS) $(SIGHT_SRC) -o $@
sight-test: build/sight-test
	./build/sight-test
.PHONY: sight-test
test: sight-test
SILHOUETTE_SRC = silhouette_test.cpp silhouette.cpp carry_place.cpp discovery.cpp overlay.cpp overlay_words.cpp ../common/tongue.cpp
build/silhouette-test: $(SILHOUETTE_SRC) silhouette.h overlay.h carry_place.h puppet.h ../common/tongue.h ../common/build/tongue_tables.inc | build
	$(CXX) $(FLAGS) $(SILHOUETTE_SRC) -o $@
silhouette-test: build/silhouette-test
	./build/silhouette-test
.PHONY: silhouette-test
test: silhouette-test
ARENA_SRC = arena_test.cpp arena.cpp overlay.cpp overlay_words.cpp ../common/tongue.cpp cards.cpp jobs.cpp raid.cpp picks.cpp ../common/characters.cpp route.cpp ../vendor/monocypher/monocypher.c ../vendor/monocypher/monocypher-ed25519.c
build/arena-test: $(ARENA_SRC) arena.h cards.h icons.h jobs.h overlay.h ../common/tongue.h ../common/build/tongue_tables.inc | build
	$(CXX) $(FLAGS) $(ARENA_SRC) -o $@
ARENA_MUTANTS = ARENA_POINTER_BEHIND ARENA_POINTER_CARD ARENA_FLAME_STAYS
arena-test: build/arena-test
	./build/arena-test
	python3 -B mutants.py --sources "$(ARENA_SRC)" --prefix build/mutant-arena- $(ARENA_MUTANTS) && echo KILLED $(words $(ARENA_MUTANTS)) arena mutants
.PHONY: arena-test
test: arena-test
build/cards-test: cards_test.cpp cards.cpp cards.h overlay.h | build
	$(CXX) $(FLAGS) cards_test.cpp cards.cpp -o $@
cards-test: build/cards-test
	./build/cards-test
.PHONY: cards-test
test: cards-test
build/comeback-test: comeback_test.cpp comeback.h godmode.h | build
	$(CXX) $(FLAGS) comeback_test.cpp -o $@
comeback-test: build/comeback-test
	./build/comeback-test
.PHONY: comeback-test
test: comeback-test
# A job's crates stay out of every save (jobsaves.h).
JOBSAVES_SRC = jobsaves_test.cpp
JOBSAVES_MUTANTS = JOBSAVES_BY_PLACE
build/jobsaves-test: $(JOBSAVES_SRC) jobsaves.h gamelayout.h | build
	$(CXX) $(FLAGS) $(JOBSAVES_SRC) -o $@
jobsaves-test: build/jobsaves-test
	./build/jobsaves-test
	python3 -B mutants.py --sources "$(JOBSAVES_SRC)" --prefix build/mutant-jobsaves- $(JOBSAVES_MUTANTS) && echo KILLED $(words $(JOBSAVES_MUTANTS)) jobsaves mutants
.PHONY: jobsaves-test
test: jobsaves-test
CARGOSET_SRC = cargoset_test.cpp
CARGOSET_MUTANTS = CARGOSET_FALLEN_ANEW CARGOSET_HIS_OWN_KIND
build/cargoset-test: $(CARGOSET_SRC) cargoset.h | build
	$(CXX) $(FLAGS) $(CARGOSET_SRC) -o $@
cargoset-test: build/cargoset-test
	./build/cargoset-test
	python3 -B mutants.py --sources "$(CARGOSET_SRC)" --prefix build/mutant-cargoset- $(CARGOSET_MUTANTS) && echo KILLED $(words $(CARGOSET_MUTANTS)) cargoset mutants
.PHONY: cargoset-test
test: cargoset-test
# The crates of a job that everybody in its run shares (jobcrates.h): who makes one, and what the run is told of each.
JOBCRATES_SRC = jobcrates_test.cpp
JOBCRATES_MUTANTS = JOBCRATES_UNASKED JOBCRATES_MADE_AGAIN JOBCRATES_ALL_AT_ONCE JOBCRATES_HAD_FOR_GOOD JOBCRATES_WHILE_COUNTING
build/jobcrates-test: $(JOBCRATES_SRC) jobcrates.h cargoset.h caseledger.h cargo.h orders.h worldcargo.h jobs.h | build
	$(CXX) $(FLAGS) $(JOBCRATES_SRC) -o $@
jobcrates-test: build/jobcrates-test
	./build/jobcrates-test
	MUTANT_JOBS=2 python3 -B mutants.py --sources "$(JOBCRATES_SRC)" --prefix build/mutant-jobcrates- $(JOBCRATES_MUTANTS) && echo KILLED $(words $(JOBCRATES_MUTANTS)) jobcrates mutants
.PHONY: jobcrates-test
test: jobcrates-test
# What a player who knows the game goes through by itself (flow.h).
build/flow-test: flow_test.cpp flow.cpp flow.h | build
	$(CXX) $(FLAGS) flow_test.cpp flow.cpp -o $@
flow-test: build/flow-test
	./build/flow-test
# The game's songs (music.h): one at a time, faded, given back.
# The normal game with only the comfort switches (docs/design/comfort-mode.md): the rules of its file, and comfort.dll, which has
# these switches and nothing else (what is linked in but never called is dropped; comfort_audit.py looks at what is left).
COMFORT_TEST_SRC = comfort_test.cpp comfort.cpp flow.cpp cargolabels.cpp
COMFORT_MUTANTS = COMFORT_OTHER_KEYS COMFORT_TWICE COMFORT_TYPE
build/comfort-test: $(COMFORT_TEST_SRC) comfort.h flow.h cargolabels.h ../common/json.h | build
	$(CXX) $(FLAGS) $(COMFORT_TEST_SRC) -o $@
comfort-test: build/comfort-test
	./build/comfort-test
	python3 -B mutants.py --sources "$(COMFORT_TEST_SRC)" --prefix build/mutant-comfort- $(COMFORT_MUTANTS)
	python3 -B comfort_audit.py --self-test
.PHONY: comfort-test
test: comfort-test
COMFORT_SRC = comfort_main.cpp comfort.cpp comfortstep.cpp flow.cpp cargolabels.cpp areachange.cpp cutscene.cpp cutscene_game.cpp cutscene_native.cpp cutstate.cpp hudmarkers.cpp cargo.cpp cargo_snapshot.cpp mule_goal.cpp ui.cpp game_thread.cpp discovery.cpp $(CODEPATCH_LIB)
build/comfort.dll: $(COMFORT_SRC) comfort.h comfort_audit.py | build
	$(MINGW) $(WINFLAGS) -ffunction-sections -fdata-sections -Wl,--gc-sections -shared $(COMFORT_SRC) $(COMFORT_VERSION_RES) -o $@ -lbcrypt
	python3 -B comfort_audit.py $@
# Fewer labels over loaded cargo (cargolabels.h).
build/cargolabels-test: cargolabels_test.cpp cargolabels.cpp cargolabels.h | build
	$(CXX) $(FLAGS) cargolabels_test.cpp cargolabels.cpp -o $@
cargolabels-test: build/cargolabels-test
	./build/cargolabels-test
.PHONY: cargolabels-test
test: cargolabels-test
# The game's own scenery at will: what is wanted against what stands (scenery.h).
build/scenery-test: scenery_test.cpp scenery.cpp gamefile.cpp gamefile.h scenery.h entityspawn.h | build
	$(CXX) $(FLAGS) scenery_test.cpp scenery.cpp gamefile.cpp -o $@
scenery-test: build/scenery-test
	./build/scenery-test
.PHONY: scenery-test
test: scenery-test
build/music-test: music_test.cpp music.cpp music.h discovery.cpp | build
	$(CXX) $(FLAGS) music_test.cpp music.cpp discovery.cpp -o $@
music-test: build/music-test
	./build/music-test
.PHONY: music-test
test: music-test
# Several players building one job through the server's rooms (buildalong.h, ../world/buildrooms.h).
BUILDALONG_SRC = buildalong_test.cpp buildalong.cpp jobclient.cpp passers.cpp jobrunner.cpp hostile.cpp hostiledmg.cpp commands.cpp kits.cpp jobeditor.cpp buildmerge.cpp scenejob.cpp scene.cpp jobaction.cpp jobs.cpp raid.cpp picks.cpp ../common/characters.cpp route.cpp ../vendor/monocypher/monocypher.c ../vendor/monocypher/monocypher-ed25519.c
build/buildalong-test: $(BUILDALONG_SRC) buildalong.h buildmerge.h jobeditor.h scenejob.h scene.h jobs.h jobclient.h ../world/buildrooms.h ../world/json.h | build
	$(CXX) $(FLAGS) $(BUILDALONG_SRC) -pthread -o $@
buildalong-test: build/buildalong-test
	./build/buildalong-test
.PHONY: buildalong-test
test: buildalong-test
.PHONY: flow-test
test: flow-test
# Building from the air (flyedit.h): the free camera's buttons as edits, against the real draft.
FLYEDIT_SRC = flyedit_test.cpp leap.cpp field.cpp flyedit.cpp creator.cpp places.cpp kits.cpp jobeditor.cpp buildmerge.cpp scenejob.cpp scene.cpp commands.cpp jobaction.cpp jobs.cpp raid.cpp picks.cpp ../common/characters.cpp route.cpp ../vendor/monocypher/monocypher.c ../vendor/monocypher/monocypher-ed25519.c
FLYEDIT_MUTANTS = SCENEJOB_ONLY_ONE FLYEDIT_HELD_COUNTS FLYEDIT_CLICK_DRAGS FLYEDIT_DRAG_OPEN FLYEDIT_WHOLE_WAITS FLYEDIT_ROOM_NONE FLYEDIT_ROOM_BUILT FLYEDIT_ROOM_SIGHT FLYEDIT_WISH_STAYS
build/flyedit-test: $(FLYEDIT_SRC) leap.h strandbot.h creator.h icons.h overlay.h flyedit.h jobeditor.h scenejob.h scene.h jobs.h route.h | build
	$(CXX) $(FLAGS) $(FLYEDIT_SRC) -o $@
flyedit-test: build/flyedit-test
	./build/flyedit-test
	python3 -B mutants.py --sources "$(FLYEDIT_SRC)" --prefix build/mutant-flyedit- $(FLYEDIT_MUTANTS) && echo KILLED $(words $(FLYEDIT_MUTANTS)) flyedit mutants
.PHONY: flyedit-test
test: flyedit-test
# Several bosses at once (multiboss.h): the census of fight records and catcher units, the rules for one more fight and
# for giving back the first fight's data; one mutant per rule.
MULTIBOSS_SRC = multiboss_test.cpp multiboss.cpp discovery.cpp
MULTIBOSS_MUTANTS = MULTIBOSS_ODD_UNIT MULTIBOSS_PARAMETER MULTIBOSS_LIMIT MULTIBOSS_ENDED MULTIBOSS_FIRST MULTIBOSS_WHALE MULTIBOSS_POOL MULTIBOSS_FIRST_DATA MULTIBOSS_BUSY MULTIBOSS_ENTITIES MULTIBOSS_MIND_OWNER MULTIBOSS_CAP_MAX MULTIBOSS_CAP_LAB MULTIBOSS_CAP_RANGE MULTIBOSS_CAP_WORLD MULTIBOSS_HELPER_ENTITY MULTIBOSS_HELPER_TYPE
build/multiboss-test: $(MULTIBOSS_SRC) multiboss.h discovery.h | build
	$(CXX) $(FLAGS) $(MULTIBOSS_SRC) -o $@
multiboss-test: build/multiboss-test
	./build/multiboss-test
	python3 -B mutants.py --sources "$(MULTIBOSS_SRC)" --prefix build/mutant-multiboss- $(MULTIBOSS_MUTANTS) && echo KILLED $(words $(MULTIBOSS_MUTANTS)) multiboss mutants
.PHONY: multiboss-test
test: multiboss-test
# Titan and whale traps (bosstrap.h): the driver of the arena load and the far fight on its sandbox; one mutant per
# protection (steps in a load, the old world's fight released, the release order, a refused step skipped, no release,
# the boss's win before the Game Over shows, the world taken back before it settled, a titan's fight left to the load
# after its Game Over, that end asked once a load began, a titan's entity taken out while it is not in the world or a
# child of it is gone already, an entity another active fight names, and for the lab's titans in a Game Over: a load
# begun or another porter, no Game Over shown, a job driver's fight, another boss).
BOSSTRAP_SRC = bosstrap_test.cpp bosstrap.cpp discovery.cpp
BOSSTRAP_MUTANTS = BOSSTRAP_LOADING BOSSTRAP_WORLD BOSSTRAP_ORDER BOSSTRAP_SKIP BOSSTRAP_RELEASE BOSSTRAP_LOST BOSSTRAP_SETTLE BOSSTRAP_DYING BOSSTRAP_DYING_LOADING BOSSTRAP_LEAVE_WORLD BOSSTRAP_LEAVE_CHILDREN BOSSTRAP_TAKE_SHARED BOSSTRAP_LAB_STANDING BOSSTRAP_LAB_OVER BOSSTRAP_LAB_DRIVER BOSSTRAP_LAB_TITAN BOSSTRAP_PIN_BYTES BOSSTRAP_PIN_WORLD BOSSTRAP_BODY_TITAN BOSSTRAP_XBOX_BYTES
build/bosstrap-test: $(BOSSTRAP_SRC) bosstrap.h buildsel.h | build
	$(CXX) $(FLAGS) $(BOSSTRAP_SRC) -o $@
bosstrap-test: build/bosstrap-test
	./build/bosstrap-test
	python3 -B mutants.py --sources "$(BOSSTRAP_SRC)" --prefix build/mutant-bosstrap- $(BOSSTRAP_MUTANTS) && echo KILLED $(words $(BOSSTRAP_MUTANTS)) boss trap mutants
.PHONY: bosstrap-test
test: bosstrap-test
# Jobs in the fake world through the real server (test_jobs_world.py), and its mutants: nothing of a job reaches the relay;
# a convoy member's boss trap cleanup without a shown fight; that cleanup refused for the fight a visitor shows; a titan
# trap's fight offered to visitors; a run ended by the boss's win taken for a give-back in this world.
build/fake-job-signals.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_JOB_SIGNALS -fPIC -shared $(SRC) -o $@
build/fake-job-visit-ungated.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_JOB_VISIT_UNGATED -fPIC -shared $(SRC) -o $@
build/fake-job-visit-end-refused.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_VISIT_END_REFUSED -fPIC -shared $(SRC) -o $@
build/fake-arena-trap-offered.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_ARENA_TRAP_OFFERED -fPIC -shared $(SRC) -o $@
build/fake-hostile-battery-stamina.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMUTANT_HOSTILE_BATTERY_STAMINA -fPIC -shared $(SRC) -o $@
build/fake-arena-lost.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_ARENA_LOST -fPIC -shared $(SRC) -o $@
# One target per property and per mutant (jobs-world-PROPERTY, jobs-world-mutant-NAME), so a parallel run spreads the
# ~7 minutes of the whole test; jobs-world-test is all of them.
JOBS_WORLD_PROPERTIES = teams convoy all arena traps server story hostile bosstraps twoboss
JOBS_WORLD_MUTANTS = job-signals arena-trap-offered arena-lost job-visit-ungated job-visit-end-refused hostile-battery-stamina
JOBS_WORLD_PARTS = $(JOBS_WORLD_PROPERTIES:%=jobs-world-%) $(JOBS_WORLD_MUTANTS:%=jobs-world-mutant-%)
$(JOBS_WORLD_PROPERTIES:%=jobs-world-%): jobs-world-%: build/fake.so ../world/build/openstrand-server
	python3 -B test_jobs_world.py ../world/build/openstrand-server $*
$(JOBS_WORLD_MUTANTS:%=jobs-world-mutant-%): jobs-world-mutant-%: build/fake-%.so ../world/build/openstrand-server
	python3 -B test_jobs_world.py ../world/build/openstrand-server mutant fake-$*.so
jobs-world-test: $(JOBS_WORLD_PARTS)
.PHONY: jobs-world-test $(JOBS_WORLD_PARTS)
test: $(JOBS_WORLD_PARTS)
# Hostile mode alone in the fake world (the property `hostile` and its mutant: a battery drain that takes stamina).
hostile-world-test: build/fake.so build/fake-hostile-battery-stamina.so ../world/build/openstrand-server
	python3 -B test_jobs_world.py ../world/build/openstrand-server build/fake.so hostile
	python3 -B test_jobs_world.py ../world/build/openstrand-server mutant fake-hostile-battery-stamina.so
.PHONY: hostile-world-test
# Strandbox in the fake world through the real server (test_strandbox_world.py), and its mutants: the editor whatever the
# config says; its key only beside the debug menu.
build/fake-strandbox-ungated.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_STRANDBOX_UNGATED -fPIC -shared $(SRC) -o $@
build/fake-strandbox-key-menu.so: $(SRC) $(GENERATED) | build
	$(CXX) $(FLAGS) -DMOD_FAKE_NETWORK -DMOD_MUTANT_STRANDBOX_KEY_MENU -fPIC -shared $(SRC) -o $@
strandbox-world-test: build/fake.so build/fake-strandbox-ungated.so build/fake-strandbox-key-menu.so ../world/build/openstrand-server
	python3 -B test_strandbox_world.py ../world/build/openstrand-server
.PHONY: strandbox-world-test
test: strandbox-world-test
# New debug actions use fake native callbacks and read-only fake catalogue/facility memory.
build/commands-test: commands_test.cpp commands.cpp commands.h | build
	$(CXX) $(FLAGS) commands_test.cpp commands.cpp -o $@
.PHONY: debug-actions-test
debug-actions-test: build/commands-test build/debugmenu-test
	./build/commands-test
	./build/debugmenu-test
	MUTANT_JOBS=3 python3 -B test_game_thread_mutants.py debugactions

# Experimental actor-backed vehicle body promotion, game-free fake-memory sequence and protection mutants.
VEHICLEBODY_SRC = vehiclebody_test.cpp vehiclebody.cpp discovery.cpp ../core/core.cpp
VEHICLEBODY_MUTANTS = VBODY_PROMOTE_LIVE VBODY_PROMOTE_PINNED VBODY_CALLS VBODY_BOUNDS VBODY_GATE VBODY_READ VBODY_SIGNATURE VBODY_CLASS VBODY_MEMBER VBODY_IDENTITY VBODY_CONTEXT VBODY_STATE VBODY_DIAGNOSTICS VBODY_PLACE VBODY_RESOURCE VBODY_SCENE VBODY_CREATE VBODY_READBACK VBODY_PERIOD VBODY_OWNED VBODY_ONCE VBODY_DEADLINE
build/vehiclebody-test: $(VEHICLEBODY_SRC) vehiclebody.h parked.h discovery.h | build
	$(CXX) $(FLAGS) $(VEHICLEBODY_SRC) -o $@
.PHONY: vehiclebody-test
vehiclebody-test: build/vehiclebody-test
	./build/vehiclebody-test
	MUTANT_JOBS=3 python3 -B mutants.py --sources "$(VEHICLEBODY_SRC)" --prefix build/mutant-vehiclebody- $(VEHICLEBODY_MUTANTS)
test: vehiclebody-test

# Lab write watch (writewatch.h): DR7/DR6 encoding, merge with other users, slots, aggregation, limits, sweeps.
WRITEWATCH_SRC = writewatch_test.cpp writewatch.cpp discovery.cpp ../core/core.cpp
WRITEWATCH_MUTANTS = WRITEWATCH_LEN WRITEWATCH_ENABLE WRITEWATCH_RW WRITEWATCH_BS WRITEWATCH_DR6 WRITEWATCH_FOREIGN WRITEWATCH_DISARM WRITEWATCH_RF WRITEWATCH_STAMP WRITEWATCH_EXEC_LEN WRITEWATCH_DEREF WRITEWATCH_USER WRITEWATCH_ALIGN WRITEWATCH_LAB WRITEWATCH_RELEASE WRITEWATCH_IDLE WRITEWATCH_LIMIT WRITEWATCH_SHADOW WRITEWATCH_KEY WRITEWATCH_ROWS WRITEWATCH_DUP WRITEWATCH_SLOTS WRITEWATCH_CLEAR WRITEWATCH_TIMEOUT WRITEWATCH_HITS WRITEWATCH_RATE WRITEWATCH_SWEEP WRITEWATCH_SETTLED WRITEWATCH_GAZER_STATE WRITEWATCH_STALE WRITEWATCH_ORDER WRITEWATCH_SELFTEST_TYPE WRITEWATCH_VERDICT WRITEWATCH_RW_READ WRITEWATCH_LAST
build/writewatch-test: $(WRITEWATCH_SRC) writewatch.h btareas.h discovery.h | build
	$(CXX) $(FLAGS) $(WRITEWATCH_SRC) -o $@
.PHONY: writewatch-test
writewatch-test: build/writewatch-test
	./build/writewatch-test
	python3 -B mutants.py --sources "$(WRITEWATCH_SRC)" --prefix build/mutant-writewatch- $(WRITEWATCH_MUTANTS) && echo KILLED $(words $(WRITEWATCH_MUTANTS)) writewatch mutants
test: writewatch-test

# Read-only census of the world's actor units, catcher records and territories, with the files they came from.
UNITCENSUS_SRC = unitcensus_test.cpp unitcensus.cpp discovery.cpp ../core/core.cpp
UNITCENSUS_MUTANTS = UNITCENSUS_STAMP UNITCENSUS_LINES UNITCENSUS_LAB UNITCENSUS_THREAD UNITCENSUS_WORLD UNITCENSUS_GETTER UNITCENSUS_RANGE UNITCENSUS_POOLCAP UNITCENSUS_UNITCAP UNITCENSUS_SCANCAP UNITCENSUS_OUTPUT UNITCENSUS_SCENES UNITCENSUS_UUID
build/unitcensus-test: $(UNITCENSUS_SRC) unitcensus.h discovery.h | build
	$(CXX) $(FLAGS) $(UNITCENSUS_SRC) -o $@
.PHONY: unitcensus-test
unitcensus-test: build/unitcensus-test
	./build/unitcensus-test
	python3 -B mutants.py --sources "$(UNITCENSUS_SRC)" --prefix build/mutant-unitcensus- $(UNITCENSUS_MUTANTS) && echo KILLED $(words $(UNITCENSUS_MUTANTS)) unitcensus mutants
test: unitcensus-test

# Replay-independent lab boss diagnostics and owned far-boss health probe.
BOSSSTATE_SRC = bossstate_test.cpp bossstate.cpp multiboss.cpp discovery.cpp ../core/core.cpp
BOSSSTATE_MUTANTS = BOSSSTATE_XBOX_BYTES BOSSSTATE_STAMP BOSSSTATE_ARITY BOSSSTATE_RANGE BOSSSTATE_LAB BOSSSTATE_THREAD BOSSSTATE_WORLD BOSSSTATE_BOUNDS BOSSSTATE_ACTIVE BOSSSTATE_CLASS BOSSSTATE_OWNER BOSSSTATE_LIFE BOSSSTATE_POSITION BOSSSTATE_BLOOD BOSSSTATE_OWNED BOSSSTATE_RECORD BOSSSTATE_PINS BOSSSTATE_FLOOR BOSSSTATE_STALE
build/bossstate-test: $(BOSSSTATE_SRC) xboxpins_test.h fakexbox.h bossstate.h census.h multiboss.h discovery.h | build
	$(CXX) $(FLAGS) $(BOSSSTATE_SRC) -o $@
.PHONY: bossstate-test
bossstate-test: build/bossstate-test
	./build/bossstate-test
	python3 -B mutants.py --sources "$(BOSSSTATE_SRC)" --prefix build/mutant-bossstate- $(BOSSSTATE_MUTANTS) && echo KILLED $(words $(BOSSSTATE_MUTANTS)) bossstate mutants
test: bossstate-test

# Lab invulnerability for the porter (godmode.h): the engine's own no-damage flags and god mode held, a BT drag let go.
GODMODE_SRC = godmode_test.cpp godmode.cpp rescue.cpp vitals.cpp nametag.cpp discovery.cpp ../core/core.cpp
GODMODE_MUTANTS = GODMODE_SPARE GODMODE_STAMP GODMODE_LAB GODMODE_THREAD GODMODE_LOADED GODMODE_PINS GODMODE_PORTER GODMODE_PARAMS GODMODE_LINK GODMODE_GOD_RANGE GODMODE_HOLD GODMODE_WORLD GODMODE_KEEP GODMODE_GOD_RESTORE GODMODE_REFILL_ZERO GODMODE_RELEASE_GUARD GODMODE_LETGO_CHAIN GODMODE_LETGO_HANDLE GODMODE_LETGO_GUARD GODMODE_STAY GODMODE_PATCH_CHECK GODMODE_PATCH_RESTORE GODMODE_XBOX_EAT GODMODE_XBOX_PATCH
build/godmode-test: $(GODMODE_SRC) godmode.h rescue.h vitals.h fakexbox.h codepins.h discovery.h | build
	$(CXX) $(FLAGS) $(GODMODE_SRC) -o $@
.PHONY: godmode-test
godmode-test: build/godmode-test
	./build/godmode-test
	python3 -B mutants.py --sources "$(GODMODE_SRC)" --prefix build/mutant-godmode- $(GODMODE_MUTANTS) && echo KILLED $(words $(GODMODE_MUTANTS)) godmode mutants
test: godmode-test

# Lab area change (areachange.h): the request gate, the pinned code, the loading screen's Accept and its settle rule.
AREACHANGE_SRC = areachange_test.cpp areachange.cpp discovery.cpp ../core/core.cpp
AREACHANGE_MUTANTS = AREACHANGE_RANGE AREACHANGE_TARGET AREACHANGE_SESSION AREACHANGE_SAME AREACHANGE_PENDING AREACHANGE_GS AREACHANGE_BUSY AREACHANGE_SETTLED AREACHANGE_ACCEPT_STATE AREACHANGE_ACCEPT_SHOWN AREACHANGE_ACCEPT_PENDING AREACHANGE_HOLD_KEEP AREACHANGE_SETTLE AREACHANGE_PINS AREACHANGE_TO AREACHANGE_LOADBUSY AREACHANGE_ONCE AREACHANGE_NOACCEPT AREACHANGE_MANUAL_HOLD AREACHANGE_ARRIVE_BITS AREACHANGE_ARRIVE_SCREEN AREACHANGE_STAND AREACHANGE_RIP_ANY_MODRM AREACHANGE_XBOX_PINNED_TABLE AREACHANGE_STEPS_VALID AREACHANGE_STEPS_BUSY AREACHANGE_STEPS_STATE
build/areachange-test: $(AREACHANGE_SRC) areachange.h codepins.h discovery.h fakexbox.h | build
	$(CXX) $(FLAGS) $(AREACHANGE_SRC) -o $@
.PHONY: areachange-test
areachange-test: build/areachange-test
	./build/areachange-test
	python3 -B mutants.py --sources "$(AREACHANGE_SRC)" --prefix build/mutant-areachange- $(AREACHANGE_MUTANTS) && echo KILLED $(words $(AREACHANGE_MUTANTS)) areachange mutants
test: areachange-test
# The achievements rule and the ISteamUserStats012 hook (achievements.h): what holds the game's achievements and stats back,
# the vtable patched through the patch table in a fake process, every call through the patched slots.
ACHIEVEMENTS_SRC = achievements_test.cpp achievements.cpp $(CODEPATCH_LIB)
ACHIEVEMENTS_MUTANTS = ACH_HOLD_NO_TAINT ACH_HOLD_STICKS ACH_NO_TAINT ACH_COUNTERS_IGNORED ACH_PASS_ALWAYS ACH_NO_LINE ACH_STAT_PASSES ACH_STORE_PASSES ACH_SLOT_PROGRESS
build/achievements-test: $(ACHIEVEMENTS_SRC) achievements.h codepatch.h codepatch_fake.h codepins.h hotload.h | build
	$(CXX) $(FLAGS) $(ACHIEVEMENTS_SRC) -o $@
.PHONY: achievements-test
achievements-test: build/achievements-test
	./build/achievements-test
	python3 -B mutants.py --sources "$(ACHIEVEMENTS_SRC)" --prefix build/mutant-achievements- $(ACHIEVEMENTS_MUTANTS) && echo KILLED $(words $(ACHIEVEMENTS_MUTANTS)) achievements mutants
test: achievements-test

# The Epic copy's achievements guard (eos_achievements.h): the same rule on the two EOS imports, found by name in the
# import table, patched through the patch table in a fake process, every call through the patched slots.
EOSACH_SRC = eos_achievements_test.cpp eos_achievements.cpp achievements.cpp $(CODEPATCH_LIB)
EOSACH_MUTANTS = EOSACH_ANY_DLL EOSACH_STATS_UNHOOKED EOSACH_PASS_ALWAYS EOSACH_BLOCK_FORWARDS EOSACH_BLOCK_AT_ONCE
build/eosach-test: $(EOSACH_SRC) eos_achievements.h achievements.h codepatch.h codepatch_fake.h hotload.h | build
	$(CXX) $(FLAGS) $(EOSACH_SRC) -o $@
.PHONY: eosach-test
eosach-test: build/eosach-test
	./build/eosach-test
	python3 -B mutants.py --sources "$(EOSACH_SRC)" --prefix build/mutant-eosach- $(EOSACH_MUTANTS) && echo KILLED $(words $(EOSACH_MUTANTS)) eosach mutants
test: eosach-test

# The Xbox copy's achievements guard (xbl_achievements.h): the same rule on the TrophySystem worker's one Xbox Live call,
# checked by the Xbox build's own bytes and targets in a fake image, patched through the patch table; a held-back call
# never reaches the library and ends the worker's wait at once.
XBLACH_SRC = xbl_achievements_test.cpp xbl_achievements.cpp achievements.cpp $(CODEPATCH_LIB)
XBLACH_MUTANTS = XBLACH_NO_PINS XBLACH_ANY_FLAG XBLACH_PASS_ALWAYS XBLACH_BLOCK_FORWARDS XBLACH_NO_FLAG
build/xblach-test: $(XBLACH_SRC) xbl_achievements.h achievements.h codepatch.h codepatch_fake.h hotload.h | build
	$(CXX) $(FLAGS) $(XBLACH_SRC) -o $@
.PHONY: xblach-test
xblach-test: build/xblach-test
	./build/xblach-test
	python3 -B mutants.py --sources "$(XBLACH_SRC)" --prefix build/mutant-xblach- $(XBLACH_MUTANTS) && echo KILLED $(words $(XBLACH_MUTANTS)) xblach mutants
test: xblach-test

# Lab dev actions (devact.h): faint, Game Over, boots' life, a ground goto and a place by structure behind the lab gate, each
# call pinned by its bytes, with the goto and landing rules and the fall watch.
DEVACT_SRC = devact_test.cpp devact.cpp discovery.cpp ../core/core.cpp
DEVACT_MUTANTS = DEVACT_REASON DEVACT_PERCENT DEVACT_PLACE_AGAIN DEVACT_STILL DEVACT_JUMP DEVACT_WATCH_DROP DEVACT_STAND DEVACT_ASLEEP DEVACT_GS DEVACT_SETTLED DEVACT_PINS DEVACT_GAP DEVACT_TARGET DEVACT_LAB DEVACT_THREAD DEVACT_NEXT DEVACT_BACK DEVACT_RUNNING DEVACT_WORN DEVACT_WAKE DEVACT_FLOW DEVACT_OFF DEVACT_XBOX_TARGET DEVACT_XBOX_RATE
build/devact-test: $(DEVACT_SRC) devact.h areachange.h codepins.h discovery.h buildsel.h fakexbox.h | build
	$(CXX) $(FLAGS) $(DEVACT_SRC) -o $@
.PHONY: devact-test
devact-test: build/devact-test
	./build/devact-test
	python3 -B mutants.py --sources "$(DEVACT_SRC)" --prefix build/mutant-devact- $(DEVACT_MUTANTS) && echo KILLED $(words $(DEVACT_MUTANTS)) devact mutants
test: devact-test

# Actor census (actorcensus.h): bots, carts, cargo and enemies keyed without actor ids, with a CRC per kind, read-only.
ACTORCENSUS_SRC = actorcensus_test.cpp actorcensus.cpp discovery.cpp ../core/core.cpp
ACTORCENSUS_MUTANTS = ACTORCENSUS_DUP ACTORCENSUS_KINDS ACTORCENSUS_PINS ACTORCENSUS_HELD ACTORCENSUS_GUIDZERO ACTORCENSUS_GATE ACTORCENSUS_INUSE ACTORCENSUS_CLASS ACTORCENSUS_RADIUS ACTORCENSUS_CARGOUSE ACTORCENSUS_GETTER
build/actorcensus-test: $(ACTORCENSUS_SRC) actorcensus.h codepins.h discovery.h | build
	$(CXX) $(FLAGS) $(ACTORCENSUS_SRC) -o $@
.PHONY: actorcensus-test
actorcensus-test: build/actorcensus-test
	./build/actorcensus-test
	python3 -B mutants.py --sources "$(ACTORCENSUS_SRC)" --prefix build/mutant-actorcensus- $(ACTORCENSUS_MUTANTS) && echo KILLED $(words $(ACTORCENSUS_MUTANTS)) actorcensus mutants
test: actorcensus-test

# Read-only mission/scene-reference inventory; one mutant per protection.
REPTRACE_SRC = reptrace_test.cpp reptrace.cpp discovery.cpp
REPTRACE_MUTANTS = REPTRACE_XBOX
build/reptrace-test: $(REPTRACE_SRC) reptrace.h buildsel.h discovery.h | build
	$(CXX) $(FLAGS) $(REPTRACE_SRC) -o $@
reptrace-test: build/reptrace-test
	./build/reptrace-test
	python3 -B mutants.py --sources "$(REPTRACE_SRC)" --prefix build/mutant-reptrace- $(REPTRACE_MUTANTS) && echo KILLED $(words $(REPTRACE_MUTANTS)) rep trace mutants
.PHONY: reptrace-test
REPGUARD_SRC = repguard_test.cpp repguard.cpp discovery.cpp
REPGUARD_MUTANTS = REPGUARD_PIN_STEAM_BYTES REPGUARD_XBOX_STUB REPGUARD_PAD
build/repguard-test: $(REPGUARD_SRC) repguard.h buildsel.h codepins.h discovery.h | build
	$(CXX) $(FLAGS) $(REPGUARD_SRC) -o $@
repguard-test: build/repguard-test
	./build/repguard-test
	python3 -B mutants.py --sources "$(REPGUARD_SRC)" --prefix build/mutant-repguard- $(REPGUARD_MUTANTS) && echo KILLED $(words $(REPGUARD_MUTANTS)) rep guard mutants
.PHONY: repguard-test
test: reptrace-test repguard-test
GROUPCLEARED_SRC = groupcleared_test.cpp groupcleared.cpp groupevents.cpp discovery.cpp
GROUPCLEARED_MUTANTS = GROUPCLEARED_PAYLOAD GROUPCLEARED_LOAD GROUPCLEARED_START GROUPCLEARED_QUIET_SAY GROUPCLEARED_QUIET_APPLY GROUPCLEARED_RULE GROUPCLEARED_AREA GROUPCLEARED_ELAPSED GROUPCLEARED_EXPIRED GROUPCLEARED_TWICE GROUPCLEARED_RETRY GROUPCLEARED_ECHO GROUPCLEARED_BOUNDS GROUPCLEARED_NO_ROOM GROUPCLEARED_READBACK
build/groupcleared-test: $(GROUPCLEARED_SRC) groupcleared.h groupevents.h bt_layout.h discovery.h ../world/clearedareas.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(GROUPCLEARED_SRC) -o $@
groupcleared-test: build/groupcleared-test
	./build/groupcleared-test
	python3 -B mutants.py --sources "$(GROUPCLEARED_SRC)" --prefix build/mutant-groupcleared- $(GROUPCLEARED_MUTANTS) && echo KILLED $(words $(GROUPCLEARED_MUTANTS)) group cleared mutants
.PHONY: groupcleared-test
test: groupcleared-test
OWNWEAR_SRC = ownwear_test.cpp ownwear.cpp
OWNWEAR_MUTANTS = OWNWEAR_BUDGET OWNWEAR_TRANSITION OWNWEAR_FOLLOW OWNWEAR_CHANGE OWNWEAR_SETTLED
build/ownwear-test: $(OWNWEAR_SRC) ownwear.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(OWNWEAR_SRC) -o $@
ownwear-test: build/ownwear-test
	./build/ownwear-test
	python3 -B mutants.py --sources "$(OWNWEAR_SRC)" --prefix build/mutant-ownwear- $(OWNWEAR_MUTANTS) && echo KILLED $(words $(OWNWEAR_MUTANTS)) own wear mutants
.PHONY: ownwear-test
test: ownwear-test
# Where a line of Chinese, Japanese or Korean ends (widelines.h).
build/widelines-test: widelines_test.cpp widelines.h ../common/utf8.h ../common/test_support.h | build
	$(CXX) $(FLAGS) widelines_test.cpp -o $@
widelines-test: build/widelines-test
	./build/widelines-test
.PHONY: widelines-test
test: widelines-test
# Keys by their place on the player's keyboard (keyplace.h).
build/keyplace-test: keyplace_test.cpp keyplace.h ../common/test_support.h | build
	$(CXX) $(FLAGS) keyplace_test.cpp -o $@
keyplace-test: build/keyplace-test
	./build/keyplace-test
.PHONY: keyplace-test
test: keyplace-test
# Somebody has come to the server (arrivals.h).
build/arrivals-test: arrivals_test.cpp arrivals.h ../common/test_support.h | build
	$(CXX) $(FLAGS) arrivals_test.cpp -o $@
arrivals-test: build/arrivals-test
	./build/arrivals-test
	python3 -B mutants.py --sources "arrivals_test.cpp" --prefix build/mutant-arrivals- ARRIVALS_SILENCED ARRIVALS_CROWD && echo KILLED 2 arrivals mutants
.PHONY: arrivals-test
test: arrivals-test
# The first visits to a server (welcome.h).
build/welcome-test: welcome_test.cpp welcome.h ../common/test_support.h | build
	$(CXX) $(FLAGS) welcome_test.cpp -o $@
welcome-test: build/welcome-test
	./build/welcome-test
	python3 -B mutants.py --sources "welcome_test.cpp" --prefix build/mutant-welcome- WELCOME_ALWAYS && echo KILLED 1 welcome mutant
.PHONY: welcome-test
test: welcome-test
# Players one does not want to hear (quietlist.h).
build/quietlist-test: quietlist_test.cpp quietlist.h ../common/utf8.h ../common/test_support.h | build
	$(CXX) $(FLAGS) quietlist_test.cpp -o $@
quietlist-test: build/quietlist-test
	./build/quietlist-test
.PHONY: quietlist-test
test: quietlist-test
# A short press between two looks at the keyboard (keytaps.h).
build/keytaps-test: keytaps_test.cpp keytaps.h ../common/test_support.h | build
	$(CXX) $(FLAGS) keytaps_test.cpp -o $@ -pthread
keytaps-test: build/keytaps-test
	./build/keytaps-test
	python3 -B mutants.py --sources "keytaps_test.cpp" --prefix build/mutant-keytaps- KEYTAPS_REPEATS KEYTAPS_LATE && echo KILLED the 2 key tap mutants
.PHONY: keytaps-test
test: keytaps-test
# The first flights of a new builder (firststeps.h).
build/firststeps-test: firststeps_test.cpp firststeps.h ../common/test_support.h | build
	$(CXX) $(FLAGS) firststeps_test.cpp -o $@
firststeps-test: build/firststeps-test
	./build/firststeps-test
	python3 -B mutants.py --sources "firststeps_test.cpp" --prefix build/mutant-firststeps- FIRSTSTEPS_ALWAYS && echo KILLED 1 first steps mutant
.PHONY: firststeps-test
test: firststeps-test
build/hudcover-test: hudcover_test.cpp hudcover.h | build
	$(CXX) $(FLAGS) hudcover_test.cpp -o $@
hudcover-test: build/hudcover-test
	./build/hudcover-test
	python3 -B mutants.py --sources "hudcover_test.cpp" --prefix build/mutant-hudcover- HUDCOVER_STAYS && echo KILLED 1 hudcover mutant
build/rowwords-test: rowwords_test.cpp rowwords.h hudcover.h hudtext.cpp hudtext.h ../common/tongue.cpp ../common/tongue.h ../common/build/tongue_tables.inc | build
	$(CXX) $(FLAGS) rowwords_test.cpp hudtext.cpp ../common/tongue.cpp -o $@
rowwords-test: build/rowwords-test
	./build/rowwords-test
	python3 -B mutants.py --sources "rowwords_test.cpp hudtext.cpp ../common/tongue.cpp" --prefix build/mutant-rowwords- ROWWORDS_NUMBERS ROWWORDS_LIST ROWWORDS_BEHIND && echo KILLED 3 rowwords mutants
.PHONY: rowwords-test
test: rowwords-test
.PHONY: hudcover-test
test: hudcover-test
WORLDLIGHT_SRC = worldlight_test.cpp worldlight.cpp codepatch.cpp hotload.cpp discovery.cpp
build/worldlight-test: $(WORLDLIGHT_SRC) worldlight.h codepins.h discovery.h timing.h | build
	$(CXX) $(FLAGS) $(WORLDLIGHT_SRC) -o $@
worldlight-test: build/worldlight-test
	./build/worldlight-test
.PHONY: worldlight-test
test: worldlight-test
# How people of a job stand and gesture (acting.h, docs/design/people.md).
ACTING_SRC = acting_test.cpp acting.cpp
ACTING_MUTANTS = ACTING_STIFF ACTING_FEET_SLIDE ACTING_LOOKS_BEHIND ACTING_TWO_RIGHT_HANDS ACTING_STANDS_TALL
build/acting-test: $(ACTING_SRC) acting.h personkinds.h charfit.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(ACTING_SRC) -o $@
acting-test: build/acting-test
	./build/acting-test
	python3 -B mutants.py --sources "$(ACTING_SRC)" --prefix build/mutant-acting- $(ACTING_MUTANTS) && echo KILLED $(words $(ACTING_MUTANTS)) acting mutants
.PHONY: acting-test
test: acting-test
# How they walk, and where they go: about, along a route, or with whoever leads them (walking.h, strolls.h).
WALKING_SRC = walking_test.cpp walking.cpp acting.cpp
WALKING_MUTANTS = WALKING_FEET_SLIDE WALKING_ANY_FACING
build/walking-test: $(WALKING_SRC) walking.h acting.h personkinds.h charfit.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(WALKING_SRC) -o $@
walking-test: build/walking-test
	./build/walking-test
	python3 -B mutants.py --sources "$(WALKING_SRC)" --prefix build/mutant-walking- $(WALKING_MUTANTS) && echo KILLED $(words $(WALKING_MUTANTS)) walking mutants
.PHONY: walking-test
test: walking-test
STROLLS_SRC = strolls_test.cpp strolls.cpp walking.cpp acting.cpp
STROLLS_MUTANTS = STROLLS_THROUGH_WALLS STROLLS_DRIFT STROLLS_STRAIGHT_ON
build/strolls-test: $(STROLLS_SRC) strolls.h walkkinds.h walking.h acting.h personkinds.h charfit.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(STROLLS_SRC) -o $@
strolls-test: build/strolls-test
	./build/strolls-test
	python3 -B mutants.py --sources "$(STROLLS_SRC)" --prefix build/mutant-strolls- $(STROLLS_MUTANTS) && echo KILLED $(words $(STROLLS_MUTANTS)) strolls mutants
.PHONY: strolls-test
test: strolls-test
# People on the way (passers.h): what of a walk becomes a path, who walks on one, and that every game sees them at the same place.
PASSERS_SRC = passers_test.cpp passers.cpp favours.cpp strolls.cpp jobs.cpp raid.cpp picks.cpp ../common/characters.cpp route.cpp ../vendor/monocypher/monocypher.c ../vendor/monocypher/monocypher-ed25519.c
PASSERS_MUTANTS = PASSERS_CLIFF PASSERS_ROUND FAVOURS_ANYWHERE FAVOURS_TWICE
build/passers-test: $(PASSERS_SRC) passers.h favours.h cargokinds.h strolls.h walkkinds.h jobs.h personkinds.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(PASSERS_SRC) -o $@
passers-test: build/passers-test
	./build/passers-test
	python3 -B mutants.py --sources "$(PASSERS_SRC)" --prefix build/mutant-passers- $(PASSERS_MUTANTS) && echo KILLED $(words $(PASSERS_MUTANTS)) passers mutants
.PHONY: passers-test
test: passers-test
# A conversation with one of them: what is written when, the answers, where the camera stands (talkview.h).
TALKVIEW_SRC = talkview_test.cpp talkview.cpp flycam.cpp
TALKVIEW_MUTANTS = TALKVIEW_DEAF TALKVIEW_HURRY TALKVIEW_IN_THE_WAY TALKVIEW_BEHIND_A_ROCK TALKVIEW_THEIR_BACK
build/talkview-test: $(TALKVIEW_SRC) talkview.h flycam.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(TALKVIEW_SRC) -o $@
talkview-test: build/talkview-test
	./build/talkview-test
	python3 -B mutants.py --sources "$(TALKVIEW_SRC)" --prefix build/mutant-talkview- $(TALKVIEW_MUTANTS) && echo KILLED $(words $(TALKVIEW_MUTANTS)) talkview mutants
.PHONY: talkview-test
test: talkview-test
# What the cameras of a job show, from the first moment to the last (film.h, docs/design/film.md).
FILM_SRC = film_test.cpp film.cpp flycam.cpp
FILM_MUTANTS = FILM_THROUGH_WALLS FILM_SKIP_LATER FILM_HERO_IN_A_WALL
build/film-test: $(FILM_SRC) film.h shotkinds.h flycam.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(FILM_SRC) -o $@
film-test: build/film-test
	./build/film-test
	python3 -B mutants.py --sources "$(FILM_SRC)" --prefix build/mutant-film- $(FILM_MUTANTS) && echo KILLED $(words $(FILM_MUTANTS)) film mutants
.PHONY: film-test
test: film-test
# Whoever falls is back at the last checkpoint (returns.h).
RETURNS_MUTANTS = RETURNS_ANY_DROP
build/returns-test: returns_test.cpp returns.h ../common/test_support.h | build
	$(CXX) $(FLAGS) returns_test.cpp -o $@
returns-test: build/returns-test
	./build/returns-test
	python3 -B mutants.py --sources "returns_test.cpp" --prefix build/mutant-returns- $(RETURNS_MUTANTS) && echo KILLED $(words $(RETURNS_MUTANTS)) returns mutants
.PHONY: returns-test
test: returns-test
# What lies about to be picked up: who has it, what the others hear (picks.h, docs/design/picks.md).
PICKS_SRC = picks_test.cpp picks.cpp
PICKS_MUTANTS = PICKS_COUNT_TWICE PICKS_OLD_WORDS PICKS_SAID_ONCE
build/picks-test: $(PICKS_SRC) picks.h pickkinds.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(PICKS_SRC) -o $@
picks-test: build/picks-test
	./build/picks-test
	python3 -B mutants.py --sources "$(PICKS_SRC)" --prefix build/mutant-picks- $(PICKS_MUTANTS) && echo KILLED $(words $(PICKS_MUTANTS)) picks mutants
.PHONY: picks-test
test: picks-test
RAID_SRC = raid_test.cpp raid.cpp
RAID_MUTANTS = RAID_NEVER_DROPS RAID_TWO_AT_ONCE RAID_BOTH_HAVE_IT RAID_WAITS_FOR_THE_DEAD RAID_DROPS_IN_THE_BASE
build/raid-test: $(RAID_SRC) raid.h | build
	$(CXX) $(FLAGS) $(RAID_SRC) -o $@
raid-test: build/raid-test
	./build/raid-test
	python3 -B mutants.py --sources "$(RAID_SRC)" --prefix build/mutant-raid- $(RAID_MUTANTS) && echo KILLED $(words $(RAID_MUTANTS)) raid mutants
.PHONY: raid-test
test: raid-test
MOTION_SRC = motion_test.cpp motion.cpp scenery.cpp gamefile.cpp
build/motion-test: $(MOTION_SRC) motion.h movekinds.h escort.h track.h scenery.h gamefile.h entityspawn.h puppet.h | build
	$(CXX) $(FLAGS) $(MOTION_SRC) -o $@
MOTION_MUTANTS = MOTION_NO_LAND MOTION_TOLD_TWICE MOTION_JERK MOTION_NO_REST MOTION_TOLD_JUMPS MOTION_LEANS MOTION_LIFT_BUMPS MOTION_NEVER_THROWN MOTION_SLEEPS MOTION_LAGS
motion-test: build/motion-test
	./build/motion-test
	python3 -B mutants.py --sources "$(MOTION_SRC)" --prefix build/mutant-motion- $(MOTION_MUTANTS) && echo KILLED $(words $(MOTION_MUTANTS)) motion mutants
.PHONY: motion-test
test: motion-test
# The short sounds of a job (cues.h).
CUES_SRC = cues_test.cpp cues.cpp gamefile.cpp music.cpp discovery.cpp
CUES_MUTANTS = CUES_CUT CUES_KEPT
build/cues-test: $(CUES_SRC) cues.h gamefile.h music.h codepins.h discovery.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(CUES_SRC) -o $@
cues-test: build/cues-test
	./build/cues-test
	python3 -B mutants.py --sources "$(CUES_SRC)" --prefix build/mutant-cues- $(CUES_MUTANTS) && echo KILLED $(words $(CUES_MUTANTS)) cues mutants
.PHONY: cues-test
test: cues-test
LAMPS_SRC = lamps_test.cpp lamps.cpp gamefile.cpp discovery.cpp
LAMPS_MUTANTS = SCENERY_COPY_LOST
build/lamps-test: $(LAMPS_SRC) lamps.h lampkinds.h lightkinds.h scenerykinds.h scenerykinds_data.h codepins.h puppet.h discovery.h | build
	$(CXX) $(FLAGS) $(LAMPS_SRC) -o $@
lamps-test: build/lamps-test
	./build/lamps-test
	python3 -B mutants.py --sources "$(LAMPS_SRC)" --prefix build/mutant-lamps- $(LAMPS_MUTANTS) && echo KILLED $(words $(LAMPS_MUTANTS)) lamps mutants
.PHONY: lamps-test
test: lamps-test
AMBIENCE_SRC = ambience_test.cpp ambience.cpp discovery.cpp
build/ambience-test: $(AMBIENCE_SRC) ambience.h codepins.h detour.h wrapguard.h discovery.h | build
	$(CXX) $(FLAGS) $(AMBIENCE_SRC) -o $@
ambience-test: build/ambience-test
	./build/ambience-test
.PHONY: ambience-test
test: ambience-test
DAYLIGHT_SRC = daylight_test.cpp daylight.cpp discovery.cpp
DAYLIGHT_MUTANTS = DAYLIGHT_ANYTHING DAYLIGHT_OLD_WORLD DAYLIGHT_WRONG_WORLD
build/daylight-test: $(DAYLIGHT_SRC) daylight.h discovery.h gamelayout.h | build
	$(CXX) $(FLAGS) $(DAYLIGHT_SRC) -o $@
daylight-test: build/daylight-test
	./build/daylight-test
	python3 -B mutants.py --sources "$(DAYLIGHT_SRC)" --prefix build/mutant-daylight- $(DAYLIGHT_MUTANTS) && echo KILLED $(words $(DAYLIGHT_MUTANTS)) daylight mutants
.PHONY: daylight-test
test: daylight-test
ROUTEGUARD_SRC = routeguard_test.cpp routeguard.cpp detour.cpp $(CODEPATCH_LIB) discovery.cpp
ROUTEGUARD_MUTANTS = ROUTEGUARD_UNCUT ROUTEGUARD_KEEPS ROUTEGUARD_OPEN ROUTEGUARD_ODD
build/routeguard-test: $(ROUTEGUARD_SRC) routeguard.h detour.h codepatch.h wrapguard.h discovery.h | build
	$(CXX) $(FLAGS) $(ROUTEGUARD_SRC) -o $@
routeguard-test: build/routeguard-test
	./build/routeguard-test
	python3 -B mutants.py --sources "$(ROUTEGUARD_SRC)" --prefix build/mutant-routeguard- $(ROUTEGUARD_MUTANTS) && echo KILLED $(words $(ROUTEGUARD_MUTANTS)) route guard mutants
.PHONY: routeguard-test
test: routeguard-test
ANSWERGUARD_SRC = answerguard_test.cpp answerguard.cpp discovery.cpp
ANSWERGUARD_MUTANTS = ANSWERGUARD_NEVER ANSWERGUARD_SKIP ANSWERGUARD_SLOT
build/answerguard-test: $(ANSWERGUARD_SRC) answerguard.h gamelayout.h codepins.h codepatch.h wrapguard.h xboxpins_test.h fakexbox.h discovery.h | build
	$(CXX) $(FLAGS) $(ANSWERGUARD_SRC) -o $@
answerguard-test: build/answerguard-test
	./build/answerguard-test
	python3 -B mutants.py --sources "$(ANSWERGUARD_SRC)" --prefix build/mutant-answerguard- $(ANSWERGUARD_MUTANTS) && echo KILLED $(words $(ANSWERGUARD_MUTANTS)) answer guard mutants
.PHONY: answerguard-test
test: answerguard-test
ARENAPLAN_SRC = arenaplan_test.cpp arenaplan.cpp discovery.cpp
ARENAPLAN_MUTANTS = BUILDSEL_RECORDS_TABLE ARENAPLAN_STAMP ARENAPLAN_LAB ARENAPLAN_THREAD ARENAPLAN_LOADED ARENAPLAN_PIN ARENAPLAN_READ ARENAPLAN_CLASS ARENAPLAN_ID ARENAPLAN_SCENE ARENAPLAN_FACT ARENAPLAN_SNAPSHOT ARENAPLAN_PIN_STEAM_BYTES
build/arenaplan-test: $(ARENAPLAN_SRC) arenaplan.h buildsel.h discovery.h | build
	$(CXX) $(FLAGS) $(ARENAPLAN_SRC) -o $@
arenaplan-test: build/arenaplan-test
	./build/arenaplan-test
	python3 -B mutants.py --sources "$(ARENAPLAN_SRC)" --prefix build/mutant-arenaplan- $(ARENAPLAN_MUTANTS) && echo KILLED $(words $(ARENAPLAN_MUTANTS)) arena plan mutants
.PHONY: arenaplan-test
test: arenaplan-test

# Titans and whales at will (bossapi.h): the Director against a fake executor, the whale controller fix on fake memory.
BOSSAPI_SRC = bossapi_test.cpp bossapi.cpp $(SPAWNERS_PARTS) bodypool.cpp multiboss.cpp discovery.cpp ../core/core.cpp
BOSSAPI_MUTANTS = BOSSAPI_KEY_REUSE BOSSAPI_ENDED_GROW BOSSAPI_HOLD_KEEPS BOSSAPI_FOG_KEEP BOSSAPI_FOG_ANY BOSSAPI_POOL_EXACT BOSSAPI_QUEUED_ALIVE BOSSAPI_SPHERE_ANY BOSSAPI_SPHERE_FOREVER BOSSAPI_TRACE_VERDICT BOSSAPI_ENDED_KEPT BOSSAPI_RELEASE_FOREVER BOSSAPI_GAME_OVER BOSSAPI_WHALE_HOLD BOSSAPI_CATCHER_PATH BOSSAPI_GHOST_ONE BOSSAPI_LIMIT BOSSAPI_STALE BOSSAPI_RELOAD_BUSY BOSSAPI_WHALE_ORDER BOSSAPI_WORLD BOSSAPI_CONTROLLER_ONE BOSSAPI_PENDING BOSSAPI_FIX_CLASS BOSSAPI_ANCHOR_REARM BOSSAPI_ANCHOR_RELEASE BOSSAPI_ANCHOR_TYPE BOSSAPI_ANCHOR_PIN BOSSAPI_PIN_STEAM_BYTES BOSSAPI_ANCHOR_VERIFY BOSSAPI_CATCHER_HOLD BOSSAPI_HOLD_LOG_ONCE BOSSAPI_PLACE_PIN BOSSAPI_ROUTE_KIND BOSSAPI_GHOST_HOLD BOSSAPI_TERRITORY BOSSAPI_PUT_BACK BOSSAPI_NO_LINGER BOSSAPI_ONE_RELEASE BOSSAPI_REFUSE_SILENT BOSSAPI_ROUTE_OPEN BOSSAPI_MERCY_GOD BOSSAPI_PATCH_BLIND BOSSOPT_TYPE BOSSOPT_LIFE BOSSOPT_EVENT_RAIN BOSSOPT_KINDS
build/bossapi-test: $(BOSSAPI_SRC) bossapi.h spawners.h multiboss.h discovery.h | build
	$(CXX) $(FLAGS) $(BOSSAPI_SRC) -o $@
bossapi-test: build/bossapi-test
	./build/bossapi-test
	python3 -B mutants.py --sources "$(BOSSAPI_SRC)" --prefix build/mutant-bossapi- $(BOSSAPI_MUTANTS) && echo KILLED $(words $(BOSSAPI_MUTANTS)) boss API mutants
.PHONY: bossapi-test
test: bossapi-test

# Trap members in the same place (trapsteer.h): three games of a convoy without a game; the owner's members followed.
TRAPSTEER_SRC = trapsteer_test.cpp trapsteer.cpp ../core/core.cpp
TRAPSTEER_MUTANTS = TRAPSTEER_NO_TURNS TRAPSTEER_ANY_SOURCE TRAPSTEER_STALE_MOVES TRAPSTEER_NEVER_SNAP TRAPSTEER_MEMBER_IGNORED TRAPSTEER_WORLD_DROPPED
build/trapsteer-test: $(TRAPSTEER_SRC) trapsteer.h authority.h ../core/broadcast.h ../core/broadcast_client.h | build
	$(CXX) $(FLAGS) $(TRAPSTEER_SRC) -o $@
trapsteer-test: build/trapsteer-test
	./build/trapsteer-test
	python3 -B mutants.py --sources "$(TRAPSTEER_SRC)" --prefix build/mutant-trapsteer- $(TRAPSTEER_MUTANTS) && echo KILLED $(words $(TRAPSTEER_MUTANTS)) trap steering mutants
.PHONY: trapsteer-test
test: trapsteer-test
# The animation network's events of an enemy's owner copy (animmsg.h): their block encoding (the vtable wraps are live only).
ANIMMSG_SRC = animmsg_test.cpp animmsg.cpp
ANIMMSG_MUTANTS = ANIMMSG_ANY_KIND
build/animmsg-test: $(ANIMMSG_SRC) animmsg.h | build
	$(CXX) $(FLAGS) $(ANIMMSG_SRC) -o $@
animmsg-test: build/animmsg-test
	./build/animmsg-test
	python3 -B mutants.py --sources "$(ANIMMSG_SRC)" --prefix build/mutant-animmsg- $(ANIMMSG_MUTANTS) && echo KILLED $(words $(ANIMMSG_MUTANTS)) animation message mutants
.PHONY: animmsg-test
test: animmsg-test
# The final-pose hook (posehook.h): the pose found in a message, the entity's pose handlers, and the lock-free
# Originals table. POSEHOOK_TEST turns on the deterministic publish-order trace; it is only for this game-free test.
POSEHOOK_SRC = posehook_test.cpp posehook.cpp
POSEHOOK_MUTANTS = POSEHOOK_ANY_BLOCK POSEHOOK_ANY_RANGE POSEHOOK_OBJECT_FIRST POSEHOOK_FIRST_BLOCK POSEHOOK_KEEP_FLAG POSEHOOK_OFF_FORGETS POSEHOOK_TOMB_STOPS POSEHOOK_NO_REAP POSEHOOK_REAP_EARLY POSEHOOK_TRUST_KEY POSEHOOK_FORGET_BUSY POSEHOOK_ATTACH_UNPROVEN WRAPGUARD_NO_WAIT
build/posehook-test: $(POSEHOOK_SRC) posehook.h | build
	$(CXX) $(FLAGS) -DPOSEHOOK_TEST $(POSEHOOK_SRC) -o $@
posehook-test: build/posehook-test
	./build/posehook-test
	python3 -B mutants.py --sources "$(POSEHOOK_SRC)" --prefix build/mutant-posehook- $(POSEHOOK_MUTANTS) && echo KILLED $(words $(POSEHOOK_MUTANTS)) pose hook mutants
.PHONY: posehook-test
test: posehook-test
# An enemy's animation controls (enemyanim.h): the owner's samples, the payload and the receiver's write plan; also built
# for Windows (the compiler the mod uses) and run through WSL interop when there is one.
ENEMYANIM_SRC = enemyanim_test.cpp enemyanim.cpp discovery.cpp
ENEMYANIM_MUTANTS = ENEMYANIM_QUICK_AIM ENEMYANIM_FULL_NEVER ENEMYANIM_ROSE_LOST ENEMYANIM_KIND_FROM_SAMPLE ENEMYANIM_VEC_PARTIAL ENEMYANIM_NO_PULSE ENEMYANIM_DECODE_LOOSE ENEMYANIM_BUDGET ENEMYANIM_HEADING ENEMYANIM_AIM_LOST ENEMYANIM_BLOCKS_LOST ENEMYANIM_STALE_ENTITY ENEMYANIM_STALE_MANAGER ENEMYANIM_STALE_WEAPON ENEMYANIM_STALE_AIM ENEMYANIM_STALE_TICK
build/enemyanim-test: $(ENEMYANIM_SRC) enemyanim.h discovery.h | build
	$(CXX) $(FLAGS) $(ENEMYANIM_SRC) -o $@
build/enemyanim-test.exe: $(ENEMYANIM_SRC) enemyanim.h | build
	$(MINGW) $(WINTESTFLAGS) $(ENEMYANIM_SRC) -o $@ -lbcrypt
enemyanim-test: build/enemyanim-test
	./build/enemyanim-test
	python3 -B mutants.py --sources "$(ENEMYANIM_SRC)" --prefix build/mutant-enemyanim- $(ENEMYANIM_MUTANTS) && echo KILLED $(words $(ENEMYANIM_MUTANTS)) enemy animation mutants
ifeq ($(SKIP_WINDOWS_TESTS),1)
	@echo "enemyanim-test (Windows): skipped (SKIP_WINDOWS_TESTS=1)"
else
	$(MAKE) build/enemyanim-test.exe
	@./build/enemyanim-test.exe >/dev/null 2>&1; code=$$?; if test $$code -eq 126 -o $$code -eq 127; then echo "enemyanim-test (Windows): no Windows interop, built only"; exit 0; fi; ./build/enemyanim-test.exe
endif
.PHONY: enemyanim-test
test: enemyanim-test
# A MULE that notices a Sam (muleengage.h): the state read from the fields, the notice struct, the sight rule, the keep-alive, the
# pinned calls on fake memory; also built for Windows (the compiler the mod uses) and run through WSL interop when there is one.
MULEENGAGE_SRC = muleengage_test.cpp muleengage.cpp discovery.cpp
MULEENGAGE_MUTANTS = MULEENGAGE_KNOWN_ACTIVE MULEENGAGE_BYTE MULEENGAGE_DOWN MULEENGAGE_PHASE MULEENGAGE_COMBAT MULEENGAGE_FLAGS MULEENGAGE_HEAR_CROUCH MULEENGAGE_LOS MULEENGAGE_CONE MULEENGAGE_FADE MULEENGAGE_LOSE_NEAR MULEENGAGE_TERRAIN MULEENGAGE_KICK MULEENGAGE_PERIOD MULEENGAGE_THREAT MULEENGAGE_SUSPICIOUS MULEENGAGE_PIN MULEENGAGE_VTABLE MULEENGAGE_PORTER_DOWN MULEENGAGE_INSTANT MULEENGAGE_ALERT MULEENGAGE_HIT MULEENGAGE_SEES MULEENGAGE_CALM_POKE MULEENGAGE_PARSE_RANGE MULEENGAGE_DROP_ID MULEENGAGE_XBOX_WALK
build/muleengage-test: $(MULEENGAGE_SRC) muleengage.h discovery.h | build
	$(CXX) $(FLAGS) $(MULEENGAGE_SRC) -o $@
build/muleengage-test.exe: $(MULEENGAGE_SRC) muleengage.h | build
	$(MINGW) $(WINTESTFLAGS) $(MULEENGAGE_SRC) -o $@ -lbcrypt
muleengage-test: build/muleengage-test
	./build/muleengage-test
	python3 -B mutants.py --sources "$(MULEENGAGE_SRC)" --prefix build/mutant-muleengage- $(MULEENGAGE_MUTANTS) && echo KILLED $(words $(MULEENGAGE_MUTANTS)) mule engagement mutants
ifeq ($(SKIP_WINDOWS_TESTS),1)
	@echo "muleengage-test (Windows): skipped (SKIP_WINDOWS_TESTS=1)"
else
	$(MAKE) build/muleengage-test.exe
	@./build/muleengage-test.exe >/dev/null 2>&1; code=$$?; if test $$code -eq 126 -o $$code -eq 127; then echo "muleengage-test (Windows): no Windows interop, built only"; exit 0; fi; ./build/muleengage-test.exe
endif
.PHONY: muleengage-test
test: muleengage-test
# Enemies that perceive every Sam (perceive.h, perceive_stim.h, perceive_hook.h; D3 stage 1): whose body gets a stimulus, the
# stimulus's velocity, the target pick, the bucket plan, the stimulus driver on a fake pool (the two-step release, the destroy
# guard), the sensor result's bucket on fake memory and the pinned calls; also built for Windows (the detours compile there).
PERCEIVE_SRC = perceive_test.cpp perceive.cpp perceive_stim.cpp perceive_hook.cpp discovery.cpp $(CODEPATCH_LIB)
PERCEIVE_MUTANTS = PERCEIVE_CALM_OWN PERCEIVE_SETTLE_ALWAYS PERCEIVE_PIN_STEAM_BYTES PERCEIVE_CHANNEL_UNCHECKED PERCEIVE_SOFT_HARD PERCEIVE_SHOWN PERCEIVE_DOWN PERCEIVE_CUTSCENE PERCEIVE_SAFE PERCEIVE_RADIUS_KEEP PERCEIVE_SOFT_NOWAIT PERCEIVE_CAP PERCEIVE_RETRY PERCEIVE_JUMP PERCEIVE_SPEED PERCEIVE_HEIGHT PERCEIVE_PICK_THREAT PERCEIVE_PICK_UNABLE PERCEIVE_PICK_FRESH PERCEIVE_PICK_HIT_HOLD PERCEIVE_PICK_STICKY PERCEIVE_PICK_MINKEEP PERCEIVE_PICK_HYSTERESIS PERCEIVE_BUCKET_BLOCKED PERCEIVE_BUCKET_FRONT PERCEIVE_BUCKET_NOHOLD PERCEIVE_STIM_QUIET PERCEIVE_STIM_LIFE PERCEIVE_STIM_PARKCHECK PERCEIVE_STIM_COPIES PERCEIVE_STIM_OFF_RESET PERCEIVE_STIM_OWNS PERCEIVE_STIM_AGENT PERCEIVE_SENSOR_DUMP
build/perceive-test: $(PERCEIVE_SRC) perceive.h perceive_stim.h perceive_hook.h authority.h discovery.h codepatch.h codepins.h wrapguard.h | build
	$(CXX) $(FLAGS) $(PERCEIVE_SRC) -o $@
build/perceive-test.exe: $(PERCEIVE_SRC) perceive.h perceive_stim.h perceive_hook.h | build
	$(MINGW) $(WINTESTFLAGS) $(PERCEIVE_SRC) -o $@ -lbcrypt
perceive-test: build/perceive-test
	./build/perceive-test
	python3 -B mutants.py --sources "$(PERCEIVE_SRC)" --prefix build/mutant-perceive- $(PERCEIVE_MUTANTS) && echo KILLED $(words $(PERCEIVE_MUTANTS)) perception mutants
ifeq ($(SKIP_WINDOWS_TESTS),1)
	@echo "perceive-test (Windows): skipped (SKIP_WINDOWS_TESTS=1)"
else
	$(MAKE) build/perceive-test.exe
	@./build/perceive-test.exe >/dev/null 2>&1; code=$$?; if test $$code -eq 126 -o $$code -eq 127; then echo "perceive-test (Windows): no Windows interop, built only"; exit 0; fi; ./build/perceive-test.exe
endif
.PHONY: perceive-test
test: perceive-test
# Hits on an enemy's copy, forwarded to its authority, and the authority's conditions back (enemyhit.h), with the ACT
# container that carries them beside the animation samples; also built for Windows and run through WSL interop when there is one.
ENEMYHIT_SRC = enemyhit_test.cpp enemyhit.cpp enemyanim.cpp discovery.cpp
ENEMYHIT_MUTANTS = ENEMYHIT_LEGACY ENEMYHIT_UNKNOWN ENEMYHIT_BUDGET ENEMYHIT_RANGE ENEMYHIT_NO_RESEND ENEMYHIT_RESEND_EARLY ENEMYHIT_NO_EXPIRE ENEMYHIT_NO_ACK ENEMYHIT_MERGE_KIND ENEMYHIT_MERGE_SENT ENEMYHIT_NO_DEDUPE ENEMYHIT_ACK_NOT_MINE ENEMYHIT_NO_REACK ENEMYHIT_SEQ_ORDER ENEMYHIT_NO_FORGET ENEMYHIT_NO_SETTLE ENEMYHIT_NO_HEARD ENEMYHIT_ACK_ONCE ENEMYHIT_SAY_ONLY_CHANGES ENEMYHIT_UP_DEAD ENEMYHIT_ANY_AUTHORITY ENEMYHIT_REV_PLAIN ENEMYHIT_NO_GRACE ENEMYHIT_IN_FLIGHT ENEMYHIT_POINTS_CLAMP ENEMYHIT_MERGE_THREAT ENEMYHIT_THREAT_FOREVER ENEMYHIT_THREAT_APPLIED ENEMYHIT_WITNESS_TWICE ENEMYHIT_ABLE_RANGE ENEMYHIT_PARSE_RANGE ENEMYHIT_DETECT_DOWN ENEMYHIT_DETECT_NOISE ENEMYHIT_PLAN_RAISE ENEMYHIT_CARRY_RAISE ENEMYHIT_LAST_WORD_GATED ENEMYHIT_LAST_WORD_FOREVER ENEMYHIT_FOLLOW_DOWN ENEMYHIT_FOLLOW_FLOOR ENEMYHIT_FOLLOW_CLAMP ENEMYHIT_FOLLOW_TOLERANCE ENEMYHIT_FOLLOW_PIN ENEMYHIT_POSES_BUDGET ENEMYHIT_ENGAGED_RANGE ENEMYHIT_ENGAGED_LOST ENEMYHIT_ENGAGED_REV ENEMYHIT_HITS_BYTES ENEMYHIT_MERGE_NATIVE ENEMYHIT_PENDING_BYTES ENEMYHIT_NATIVE_VALID ENEMYHIT_NATIVE_ALWAYS ENEMYHIT_ACK_ANY_SOURCE ENEMYHIT_HEARD_ANY_SOURCE ENEMYHIT_HEARD_ANY_TARGET ENEMYHIT_PEERS_UNBOUNDED ENEMYHIT_NO_OBSERVE ENEMYHIT_NO_RECHECK ENEMYHIT_NO_ADMIT ENEMYHIT_ADMIT_STRANGER ENEMYHIT_ADMIT_FAR ENEMYHIT_ADMIT_UNPLACED ENEMYHIT_ADMIT_AMOUNT ENEMYHIT_ADMIT_DOWN ENEMYHIT_ADMIT_RATE
build/enemyhit-test: $(ENEMYHIT_SRC) enemyhit.h enemyanim.h enemies.h discovery.h | build
	$(CXX) $(FLAGS) $(ENEMYHIT_SRC) -o $@
build/enemyhit-test.exe: $(ENEMYHIT_SRC) enemyhit.h enemyanim.h enemies.h | build
	$(MINGW) $(WINFLAGS) $(ENEMYHIT_SRC) -o $@ -lbcrypt
enemyhit-test: build/enemyhit-test
	./build/enemyhit-test
	python3 -B mutants.py --sources "$(ENEMYHIT_SRC)" --prefix build/mutant-enemyhit- $(ENEMYHIT_MUTANTS) && echo KILLED $(words $(ENEMYHIT_MUTANTS)) enemy hit mutants
ifeq ($(SKIP_WINDOWS_TESTS),1)
	@echo "enemyhit-test (Windows): skipped (SKIP_WINDOWS_TESTS=1)"
else
	$(MAKE) build/enemyhit-test.exe
	@./build/enemyhit-test.exe >/dev/null 2>&1; code=$$?; if test $$code -eq 126 -o $$code -eq 127; then echo "enemyhit-test (Windows): no Windows interop, built only"; exit 0; fi; ./build/enemyhit-test.exe
endif
.PHONY: enemyhit-test
test: enemyhit-test
# The game's own damage record on a MULE, captured on puppets and replayed on the authority (mulehit.h): record, validation,
# attack classes, wire form, attribution, watch set, ring, gate and pins (the vtable wraps and the replay are Windows-only and
# live-checked); also built for Windows and run through WSL interop when there is one.
MULEHIT_SRC = mulehit_test.cpp mulehit.cpp enemyhit.cpp enemyanim.cpp discovery.cpp $(CODEPATCH_LIB)
MULEHIT_MUTANTS = MULEHIT_PIN_BYTES MULEHIT_PIN_SLOTS MULEHIT_CLASS_ALL MULEHIT_VALID_AMOUNT MULEHIT_VALID_JOINT MULEHIT_VALID_ID MULEHIT_ATTRIBUTE_RAW MULEHIT_TAKES_UNKNOWN MULEHIT_NO_ALLOW MULEHIT_CAPTURE_REJECTED MULEHIT_NO_REPEAT MULEHIT_ACCEPT MULEHIT_SILENCE_ALL MULEHIT_WATCH_SPLIT MULEHIT_ALLOW_SPLIT MULEHIT_RING_OVERWRITE MULEHIT_FROMHIT_NO_LIFE MULEHIT_ECHO_SYNTHETIC MULEHIT_NO_TIED_FLAG
build/mulehit-test: $(MULEHIT_SRC) mulehit.h enemyhit.h enemyrelay_rules.h enemyanim.h enemies.h discovery.h | build
	$(CXX) $(FLAGS) $(MULEHIT_SRC) -o $@
build/mulehit-test.exe: $(MULEHIT_SRC) mulehit.h enemyhit.h enemyrelay_rules.h enemyanim.h enemies.h | build
	$(MINGW) $(WINTESTFLAGS) $(MULEHIT_SRC) -o $@ -lbcrypt
mulehit-test: build/mulehit-test
	./build/mulehit-test
	python3 -B mutants.py --sources "$(MULEHIT_SRC)" --prefix build/mutant-mulehit- $(MULEHIT_MUTANTS) && echo KILLED $(words $(MULEHIT_MUTANTS)) native hit mutants
ifeq ($(SKIP_WINDOWS_TESTS),1)
	@echo "mulehit-test (Windows): skipped (SKIP_WINDOWS_TESTS=1)"
else
	$(MAKE) build/mulehit-test.exe
	@./build/mulehit-test.exe >/dev/null 2>&1; code=$$?; if test $$code -eq 126 -o $$code -eq 127; then echo "mulehit-test (Windows): no Windows interop, built only"; exit 0; fi; ./build/mulehit-test.exe
endif
.PHONY: mulehit-test
test: mulehit-test
# Shots in group play, the pure rules (shotrules.h): the payload and its strict decoder, the replayable attacks and categories, the bounded
# replay set and the identity checks that tell a replay's bullet from the game's own, dedupe, rate cap, fair queue, admission and the anchor.
SHOTRULES_SRC = shotrules_test.cpp shotrules.cpp
SHOTRULES_MUTANTS = SHOTRULES_RATE SHOTRULES_ATTACK_ZERO SHOTRULES_ATTACK_ENTITY SHOTRULES_ATTACK_UNLISTED SHOTRULES_D1_MASK SHOTRULES_CATEGORY SHOTRULES_DECODE_VERSION SHOTRULES_DECODE_RESERVED SHOTRULES_DECODE_VALID SHOTRULES_SET_TTL SHOTRULES_SET_ROOM SHOTRULES_SET_OFFSET SHOTRULES_REPLAY_HIT_DUMMY SHOTRULES_DUMMY_UNKNOWN SHOTRULES_BULLET_OWN SHOTRULES_BULLET_SAM SHOTRULES_DEDUPE_WINDOW SHOTRULES_DEDUPE_REPEAT SHOTRULES_PENDING_FAIR SHOTRULES_ADMIT_DUMMY SHOTRULES_ADMIT_BODY SHOTRULES_ADMIT_INTEREST SHOTRULES_ADMIT_ORIGIN SHOTRULES_ADMIT_SPEED SHOTRULES_ANCHOR_CLAMP
build/shotrules-test: $(SHOTRULES_SRC) shotrules.h ../core/broadcast.h | build
	$(CXX) $(FLAGS) $(SHOTRULES_SRC) -o $@
shotrules-test: build/shotrules-test
	./build/shotrules-test
	python3 -B mutants.py --sources "$(SHOTRULES_SRC)" --prefix build/mutant-shotrules- $(SHOTRULES_MUTANTS) && echo KILLED $(words $(SHOTRULES_MUTANTS)) shot rule mutants
.PHONY: shotrules-test
test: shotrules-test
# An enemy's final skeleton pose streamed to the puppets (enemypose.h): quaternion codec, wire, encoder, player, the
# lock-free board for the animation threads, the apply helper and ACT section 5; also built for Windows and run through WSL
# interop when there is one. `make enemypose-tsan` runs the same test under ThreadSanitizer when the compiler has it (not
# part of `make test`).
ENEMYPOSE_SRC = enemypose_test.cpp enemypose.cpp enemyhit.cpp enemyanim.cpp discovery.cpp
ENEMYPOSE_MUTANTS = ENEMYPOSE_SLERP_LONG ENEMYPOSE_NO_LARGEST ENEMYPOSE_NO_SIGN ENEMYPOSE_DECODE_PAD ENEMYPOSE_NO_IGNORE ENEMYPOSE_NO_FULL ENEMYPOSE_NO_DELTA ENEMYPOSE_NO_PRIORITY ENEMYPOSE_NO_ROUNDROBIN ENEMYPOSE_BUDGET ENEMYPOSE_NO_ROOM ENEMYPOSE_NO_RESEND ENEMYPOSE_NO_AUTHORITY ENEMYPOSE_NO_FULL_GATE ENEMYPOSE_NO_SEQ ENEMYPOSE_TIME_PLAIN ENEMYPOSE_NO_TIME ENEMYPOSE_NO_DELAY ENEMYPOSE_EXTRAP ENEMYPOSE_NO_FADE_OUT ENEMYPOSE_NO_FADE_IN ENEMYPOSE_BOARD_ODD ENEMYPOSE_BOARD_NO_SEQ ENEMYPOSE_APPLY_COUNT ENEMYPOSE_APPLY_ROOT ENEMYPOSE_APPLY_NO_VALIDATE ENEMYHIT_POSES_BUDGET ENEMYPOSE_APPLY_HEAP ENEMYPOSE_CACHE_STALE ENEMYPOSE_PART_SAME_KEY ENEMYPOSE_PART_AT_ZERO
build/enemypose-test: $(ENEMYPOSE_SRC) enemypose.h enemyhit.h enemyanim.h enemies.h discovery.h | build
	$(CXX) $(FLAGS) $(ENEMYPOSE_SRC) -o $@
build/enemypose-test.exe: $(ENEMYPOSE_SRC) enemypose.h enemyhit.h enemyanim.h enemies.h | build
	$(MINGW) $(WINFLAGS) $(ENEMYPOSE_SRC) -o $@ -lbcrypt
enemypose-test: build/enemypose-test
	./build/enemypose-test
	python3 -B mutants.py --sources "$(ENEMYPOSE_SRC)" --prefix build/mutant-enemypose- $(ENEMYPOSE_MUTANTS) && echo KILLED $(words $(ENEMYPOSE_MUTANTS)) enemy pose mutants
ifeq ($(SKIP_WINDOWS_TESTS),1)
	@echo "enemypose-test (Windows): skipped (SKIP_WINDOWS_TESTS=1)"
else
	$(MAKE) build/enemypose-test.exe
	@./build/enemypose-test.exe >/dev/null 2>&1; code=$$?; if test $$code -eq 126 -o $$code -eq 127; then echo "enemypose-test (Windows): no Windows interop, built only"; exit 0; fi; ./build/enemypose-test.exe
endif
build/enemypose-test-tsan: $(ENEMYPOSE_SRC) enemypose.h enemyhit.h enemyanim.h enemies.h discovery.h | build
	$(CXX) $(FLAGS) -O1 -g -fsanitize=thread $(ENEMYPOSE_SRC) -o $@
enemypose-tsan: build/enemypose-test-tsan
	setarch $$(uname -m) -R ./build/enemypose-test-tsan || ./build/enemypose-test-tsan
.PHONY: enemypose-test enemypose-tsan
test: enemypose-test

# A player's final skeleton pose in their animation sample (skeleton.h): wire, budget, blend, fade, the snapshot, and the
# way end to end through the core's animation payload and the board's apply helper.
SKELETON_SRC = skeleton_test.cpp skeleton.cpp enemypose.cpp ../core/core.cpp
SKELETON_MUTANTS = SKELETON_DECODE_SHAPE SKELETON_DECODE_PAD SKELETON_DECODE_LENGTH SKELETON_DECODE_HIPS SKELETON_BUDGET SKELETON_BLEND_LONG SKELETON_NO_HOLD SKELETON_NO_FADE SKELETON_SNAPSHOT_ROOT
build/skeleton-test: $(SKELETON_SRC) skeleton.h enemypose.h ../core/core.h | build
	$(CXX) $(FLAGS) $(SKELETON_SRC) -o $@
skeleton-test: build/skeleton-test
	./build/skeleton-test
	python3 -B mutants.py --sources "$(SKELETON_SRC)" --prefix build/mutant-skeleton- $(SKELETON_MUTANTS) && echo KILLED $(words $(SKELETON_MUTANTS)) skeleton mutants
.PHONY: skeleton-test
test: skeleton-test

# The retargeting maths of character bodies (charfit.h): latch, fit (hips ratio, leg check, clamp), pose write.
CHARFIT_SRC = charfit_test.cpp charfit.cpp
CHARFIT_MUTANTS = CHARFIT_LEG_CHECK_OFF CHARFIT_NO_CLAMP CHARFIT_ROOT_WRITTEN CHARFIT_SCALE_WRITTEN CHARFIT_HIPS_UNSCALED CHARFIT_LATCH_ONE_FRAME CHARFIT_ARM_SPREAD_OFF CHARFIT_ARM_SPREAD_ANY CHARFIT_ARM_SPREAD_SIDE
build/charfit-test: $(CHARFIT_SRC) charfit.h skeleton.h enemypose.h | build
	$(CXX) $(FLAGS) $(CHARFIT_SRC) skeleton.cpp enemypose.cpp ../core/core.cpp -o $@
charfit-test: build/charfit-test
	./build/charfit-test
	python3 -B mutants.py --sources "$(CHARFIT_SRC)" --prefix build/mutant-charfit- $(CHARFIT_MUTANTS) && echo KILLED $(words $(CHARFIT_MUTANTS)) charfit mutants
.PHONY: charfit-test
test: charfit-test

# The SkinnedModel animate hook (animpose.h): the detour writes only registered, checked models; removal drains; forced
# updates only when stale and awake; the install refuses a changed pin.
ANIMPOSE_SRC = animpose_test.cpp animpose.cpp skeleton.cpp enemypose.cpp charfit.cpp codepatch.cpp hotload.cpp discovery.cpp ../core/core.cpp
ANIMPOSE_MUTANTS = ANIMPOSE_SETTERS_UNCHECKED ANIMPOSE_NO_VTABLE_CHECK ANIMPOSE_NO_ENTITY_CHECK ANIMPOSE_WRITES_UNREGISTERED ANIMPOSE_REMOVE_NO_DRAIN ANIMPOSE_FORCE_WHILE_ASLEEP ANIMPOSE_HIPS_UNSCALED ANIMPOSE_NO_PIN ANIMPOSE_ARM_SPREAD_DROPPED ANIMPOSE_ENTRY_PINNED_LENGTH ANIMPOSE_SIZE_UNCHECKED
build/animpose-test: $(ANIMPOSE_SRC) fakexbox.h animpose.h charfit.h skeleton.h enemypose.h codepatch.h codepatch_fake.h codepins.h | build
	$(CXX) $(FLAGS) $(ANIMPOSE_SRC) -o $@
animpose-test: build/animpose-test
	./build/animpose-test
	python3 -B mutants.py --sources "$(ANIMPOSE_SRC)" --prefix build/mutant-animpose- $(ANIMPOSE_MUTANTS) && echo KILLED $(words $(ANIMPOSE_MUTANTS)) animpose mutants
.PHONY: animpose-test
test: animpose-test

# Poses on character bodies (charpose.h, docs/design/character-choice.md stage 4b): the pose goes to the character body, identity
# for a body on Sam's skeleton, latch then fit for any other, unposed with one log line when the latch fails, out of the hook
# when the body goes.
CHARPOSE_SRC = charpose_test.cpp charpose.cpp animpose.cpp skeleton.cpp enemypose.cpp charfit.cpp codepatch.cpp hotload.cpp discovery.cpp ../core/core.cpp
CHARPOSE_MUTANTS = CHARPOSE_WRONG_ENTITY CHARPOSE_NOT_REMOVED CHARPOSE_IDENTITY_SKIPPED CHARPOSE_LATCH_IGNORED CHARPOSE_FAIL_LOG_REPEATS CHARPOSE_WAIT_NOT_LOGGED CHARPOSE_ARM_SPREAD_DROPPED
build/charpose-test: $(CHARPOSE_SRC) charpose.h animpose.h charfit.h skeleton.h enemypose.h codepatch.h codepatch_fake.h codepins.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(CHARPOSE_SRC) -o $@
charpose-test: build/charpose-test
	./build/charpose-test
	python3 -B mutants.py --sources "$(CHARPOSE_SRC)" --prefix build/mutant-charpose- $(CHARPOSE_MUTANTS) && echo KILLED $(words $(CHARPOSE_MUTANTS)) charpose mutants
.PHONY: charpose-test
test: charpose-test

# Gear on character bodies (chargear.h, docs/design/character-choice.md stage 7): where each of Sam's gear pieces hangs on a
# character body (its own helper, Sam's joint with Sam's matrix, or nowhere), the model read, which body wears the gear, and
# gear.h's mirrors following the body that is shown.
SRC += chargear.cpp mod_runtime_chargear.cpp
CHARGEAR_SRC = chargear_test.cpp chargear.cpp gear.cpp ../common/characters.cpp puppet.cpp pose.cpp discovery.cpp
CHARGEAR_MUTANTS = CHARGEAR_HIP_COUNTS CHARGEAR_SAM_BOOTS CHARGEAR_UNSOLID_SKIP CHARGEAR_UNSOLID_ONCE CHARGEAR_POD_HIDDEN CHARGEAR_SELF_STANDING_ONLY CHARGEAR_SELF_WAIT_SAME_BODY CHARGEAR_SELF_WAIT_AGAIN CHARGEAR_SELF_WAIT_FOREVER CHARGEAR_SELF_WAIT_UNWANTED CHARGEAR_SELF_NO_WAIT GEAR_PLANNED_ALWAYS CHARGEAR_SELF_PACK_ALWAYS CHARGEAR_SELF_NO_RESTORE CHARGEAR_SELF_RESTORE_ALL CHARGEAR_SELF_NO_REHIDE CHARGEAR_SELF_HIDE_UNWORN CHARGEAR_READ_UNCHECKED CHARGEAR_FIT_IGNORED CHARGEAR_OWN_ANY CHARGEAR_JOINT_INDEX CHARGEAR_NO_LOCAL CHARGEAR_SAM_WHILE_SHOWN CHARGEAR_LOADING_SAM CHARGEAR_NEAREST_FIRST CHAR_GEAR_FIT_IGNORED GEAR_PLACE_MISSING_MADE GEAR_PLACE_IGNORED GEAR_BODY_KEPT GEAR_JOINT_LOCAL_NEGATED CHARGEAR_SCALE_UNSET GEAR_OWN_RAW GEAR_OFFSET_SCALE
build/chargear-test: $(CHARGEAR_SRC) chargear.h gear.h ../common/characters.h puppet.h discovery.h gamelayout.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(CHARGEAR_SRC) -o $@
chargear-test: build/chargear-test
	./build/chargear-test
	python3 -B mutants.py --sources "$(CHARGEAR_SRC)" --prefix build/mutant-chargear- $(CHARGEAR_MUTANTS) && echo KILLED $(words $(CHARGEAR_MUTANTS)) character gear mutants
.PHONY: chargear-test
test: chargear-test

# Pure BT identity, perception arbitration and ACT section 7. No runtime binding.
BT_IDENTITY_SRC = bt_identity_test.cpp bt_identity.cpp
BT_IDENTITY_MUTANTS = BT_ID_TRUNCATE BT_ID_REVISION BT_ID_COLLISION BT_ID_ABSENT_DEAD BT_ID_KEY BT_ID_VALID BT_ID_PEER
build/bt-identity-test: $(BT_IDENTITY_SRC) bt_identity.h | build
	$(CXX) $(FLAGS) $(BT_IDENTITY_SRC) -o $@
build/bt-identity-test.exe: $(BT_IDENTITY_SRC) bt_identity.h | build
	$(MINGW) $(WINFLAGS) $(BT_IDENTITY_SRC) -o $@
bt-identity-test: build/bt-identity-test
	./build/bt-identity-test
	python3 -B mutants.py --sources "$(BT_IDENTITY_SRC)" --prefix build/mutant-bt-identity- $(BT_IDENTITY_MUTANTS) && echo KILLED $(words $(BT_IDENTITY_MUTANTS)) BT identity mutants
ifeq ($(SKIP_WINDOWS_TESTS),1)
	@echo "bt-identity-test (Windows): skipped (SKIP_WINDOWS_TESTS=1)"
else
	$(MAKE) build/bt-identity-test.exe
	@./build/bt-identity-test.exe >/dev/null 2>&1; code=$$?; if test $$code -eq 126 -o $$code -eq 127; then echo "bt-identity-test (Windows): no Windows interop, built only"; exit 0; fi; ./build/bt-identity-test.exe
endif
# The enemy keys (enemy_key.h) and the five names that use them: the keys they gave before (the wire format).
ENEMYKEY_SRC = enemy_key_test.cpp enemies.cpp bts.cpp groupscan.cpp signals.cpp nametag.cpp hudmarkers.cpp cargolabels.cpp worldmules.cpp authority.cpp trapsteer.cpp enemyanim.cpp bt_identity.cpp discovery.cpp ../core/core.cpp
ENEMYKEY_MUTANTS = ENEMYKEY_PREFIX_SHORT ENEMYKEY_NO_FOLD
build/enemy-key-test: $(ENEMYKEY_SRC) enemy_key.h enemies.h bts.h groupscan.h worldmules.h bt_identity.h trapsteer.h | build
	$(CXX) $(FLAGS) $(ENEMYKEY_SRC) -o $@
.PHONY: enemy-key-test
enemy-key-test: build/enemy-key-test
	./build/enemy-key-test
	python3 -B mutants.py --sources "$(ENEMYKEY_SRC)" --prefix build/mutant-enemy-key- $(ENEMYKEY_MUTANTS) && echo KILLED $(words $(ENEMYKEY_MUTANTS)) enemy key mutants
test: enemy-key-test
BT_AUTHORITY_SRC = bt_authority_test.cpp bt_authority.cpp bt_identity.cpp authority.cpp
BT_AUTHORITY_MUTANTS = BT_AUTH_UNHELD BT_AUTH_SIGHT BT_AUTH_IDLE BT_AUTH_GRAB BT_AUTH_GRAB_HEARD BT_AUTH_UNABLE BT_AUTH_VOLUME AUTHORITY_EPOCH_IGNORED AUTHORITY_TIE_HIGHEST AUTHORITY_NEVER_STALE AUTHORITY_NO_HYSTERESIS AUTHORITY_NO_HOLD AUTHORITY_NO_MINKEEP AUTHORITY_THREAT_NONE AUTHORITY_THREAT_SLOW_HOLD
build/bt-authority-test: $(BT_AUTHORITY_SRC) bt_authority.h bt_identity.h authority.h | build
	$(CXX) $(FLAGS) $(BT_AUTHORITY_SRC) -o $@
build/bt-authority-test.exe: $(BT_AUTHORITY_SRC) bt_authority.h bt_identity.h authority.h | build
	$(MINGW) $(WINFLAGS) $(BT_AUTHORITY_SRC) -o $@
bt-authority-test: build/bt-authority-test
	./build/bt-authority-test
	python3 -B mutants.py --sources "$(BT_AUTHORITY_SRC)" --prefix build/mutant-bt-authority- $(BT_AUTHORITY_MUTANTS) && echo KILLED $(words $(BT_AUTHORITY_MUTANTS)) BT authority mutants
ifeq ($(SKIP_WINDOWS_TESTS),1)
	@echo "bt-authority-test (Windows): skipped (SKIP_WINDOWS_TESTS=1)"
else
	$(MAKE) build/bt-authority-test.exe
	@./build/bt-authority-test.exe >/dev/null 2>&1; code=$$?; if test $$code -eq 126 -o $$code -eq 127; then echo "bt-authority-test (Windows): no Windows interop, built only"; exit 0; fi; ./build/bt-authority-test.exe
endif
BT_SNAPSHOT_SRC = bt_snapshot_test.cpp bt_snapshot.cpp bt_identity.cpp authority.cpp enemyhit.cpp enemyanim.cpp discovery.cpp
BT_SNAPSHOT_MUTANTS = BT_SNAP_VALID BT_SNAP_DUP_KEYS BT_SNAP_AUTHORITY BT_SNAP_ORDER BT_SNAP_DELAY BT_SNAP_BUDGET BT_SNAP_PRIORITY BT_SNAP_LOSS BT_SNAP_KIND BT_SNAP_STALE BT_SNAP_HEADING BT_ACT_BUDGET BT_ACT_DUPLICATE
build/bt-snapshot-test: $(BT_SNAPSHOT_SRC) bt_snapshot.h bt_identity.h authority.h enemyhit.h enemyanim.h discovery.h | build
	$(CXX) $(FLAGS) $(BT_SNAPSHOT_SRC) -o $@
build/bt-snapshot-test.exe: $(BT_SNAPSHOT_SRC) bt_snapshot.h bt_identity.h authority.h enemyhit.h enemyanim.h discovery.h | build
	$(MINGW) $(WINFLAGS) $(BT_SNAPSHOT_SRC) -o $@ -lbcrypt
bt-snapshot-test: build/bt-snapshot-test
	./build/bt-snapshot-test
	python3 -B mutants.py --sources "$(BT_SNAPSHOT_SRC)" --prefix build/mutant-bt-snapshot- $(BT_SNAPSHOT_MUTANTS) && echo KILLED $(words $(BT_SNAPSHOT_MUTANTS)) BT snapshot mutants
ifeq ($(SKIP_WINDOWS_TESTS),1)
	@echo "bt-snapshot-test (Windows): skipped (SKIP_WINDOWS_TESTS=1)"
else
	$(MAKE) build/bt-snapshot-test.exe
	@./build/bt-snapshot-test.exe >/dev/null 2>&1; code=$$?; if test $$code -eq 126 -o $$code -eq 127; then echo "bt-snapshot-test (Windows): no Windows interop, built only"; exit 0; fi; ./build/bt-snapshot-test.exe
endif
.PHONY: bt-identity-test bt-authority-test bt-snapshot-test
test: bt-identity-test bt-authority-test bt-snapshot-test
# One hit through the game's own damage path (damageapply.h), over a fake memory.
DAMAGEAPPLY_SRC = damageapply_test.cpp damageapply.cpp discovery.cpp
DAMAGEAPPLY_MUTANTS = DAMAGE_XBOX_BYTES DAMAGE_RECEIVER DAMAGE_SERIAL DAMAGE_CREDIT FINISH_FOREVER
build/damageapply-test: $(DAMAGEAPPLY_SRC) xboxpins_test.h fakexbox.h damageapply.h boss_layout.h codepins.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(DAMAGEAPPLY_SRC) -o $@
DAMAGEAPPLY_MUTANTS += FINISH_OLD_WORLD FINISH_STALE_ENTITY
damageapply-test: build/damageapply-test
	./build/damageapply-test
	python3 -B mutants.py --sources "$(DAMAGEAPPLY_SRC)" --prefix build/mutant-damageapply- $(DAMAGEAPPLY_MUTANTS) && echo KILLED $(words $(DAMAGEAPPLY_MUTANTS)) damage apply mutants
.PHONY: damageapply-test
test: damageapply-test
# The boss copy engine (bossmirror.h) over a fake copy.
CATCHERCOPY_SRC = catchercopy_test.cpp catchercopy.cpp
CATCHERCOPY_MUTANTS = CATCHERCOPY_KEEP_LOST CATCHERCOPY_ANY_DISTANCE CATCHERCOPY_TAKE_ASLEEP CATCHERCOPY_NO_RESLEEP CATCHERCOPY_NO_RISE CATCHERCOPY_POSEKEY_OWNERLESS
build/catchercopy-test: $(CATCHERCOPY_SRC) catchercopy.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(CATCHERCOPY_SRC) -o $@
catchercopy-test: build/catchercopy-test
	./build/catchercopy-test
	python3 -B mutants.py --sources "$(CATCHERCOPY_SRC)" --prefix build/mutant-catchercopy- $(CATCHERCOPY_MUTANTS) && echo KILLED $(words $(CATCHERCOPY_MUTANTS)) catcher copy mutants
test: catchercopy-test
.PHONY: catchercopy-test
# A catcher attacking (enemyattack.h): its animation records, the lock that keeps the fight in its game.
ENEMYATTACK_SRC = enemyattack_test.cpp enemyattack.cpp
ENEMYATTACK_MUTANTS = ENEMYATTACK_BOOLS_ONLY ENEMYATTACK_ALWAYS_CAPPED ENEMYATTACK_NO_TAIL ENEMYATTACK_NO_CLOSE ENEMYATTACK_NO_CHARGE ENEMYATTACK_STORY_AS_BT ENEMYATTACK_NO_CAP
build/enemyattack-test: $(ENEMYATTACK_SRC) enemyattack.h | build
	$(CXX) $(FLAGS) $(ENEMYATTACK_SRC) -o $@
enemyattack-test: build/enemyattack-test
	./build/enemyattack-test
	python3 -B mutants.py --sources "$(ENEMYATTACK_SRC)" --prefix build/mutant-enemyattack- $(ENEMYATTACK_MUTANTS) && echo KILLED $(words $(ENEMYATTACK_MUTANTS)) enemy attack mutants
test: enemyattack-test
.PHONY: enemyattack-test
BOSSMIRROR_SRC = bossmirror_test.cpp bossmirror.cpp storyboss.cpp bts.cpp config.cpp discovery.cpp ../core/core.cpp ../core/broadcast_client.cpp ../world/relay.cpp
BOSSMIRROR_MUTANTS = BOSSMIRROR_XBOX_BYTES BOSSMIRROR_MSG_RCX MIRROR_ENGINE_NO_FREEZE_CHECK MIRROR_ENGINE_LIFE_ZERO MIRROR_ENGINE_GAUGE_REPEAT MIRROR_ENGINE_HIDE_ALWAYS MIRROR_ENGINE_DEFEAT_LIFE MIRROR_PHASE_FOLLOW
build/bossmirror-test: $(BOSSMIRROR_SRC) xboxpins_test.h fakexbox.h bossmirror.h bossmirror_rules.h boss_layout.h storyboss.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(BOSSMIRROR_SRC) -o $@
bossmirror-test: build/bossmirror-test
	./build/bossmirror-test
	python3 -B mutants.py --sources "$(BOSSMIRROR_SRC)" --prefix build/mutant-bossmirror- $(BOSSMIRROR_MUTANTS) && echo KILLED $(words $(BOSSMIRROR_MUTANTS)) boss mirror mutants
.PHONY: bossmirror-test
test: bossmirror-test
# The story boss copy's pure rules (bossmirror_rules.h): freeze, place, hold, release, defeat hold, gauge, hit gates.
BOSSMIRROR_RULES_SRC = bossmirror_rules_test.cpp
BOSSMIRROR_RULES_MUTANTS = MIRROR_BAND MIRROR_CLAMP MIRROR_RATE MIRROR_ATTACK MIRROR_LETHAL MIRROR_SCALE MIRROR_SCALE_CLAMP MIRROR_POINT MIRROR_COPY_DEFEAT_LIFE MIRROR_PHASE_FOLLOW MIRROR_FINISH MIRROR_COPY_FINISH MIRROR_HOLD_ANY
build/bossmirror-rules-test: $(BOSSMIRROR_RULES_SRC) bossmirror_rules.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(BOSSMIRROR_RULES_SRC) -o $@
bossmirror-rules-test: build/bossmirror-rules-test
	./build/bossmirror-rules-test
	python3 -B mutants.py --sources "$(BOSSMIRROR_RULES_SRC)" --prefix build/mutant-bossmirror-rules- $(BOSSMIRROR_RULES_MUTANTS) && echo KILLED $(words $(BOSSMIRROR_RULES_MUTANTS)) boss mirror rules mutants
.PHONY: bossmirror-rules-test
test: bossmirror-rules-test
# A4 native boss applier scaling fake oracle (bossmirror_hook.h, bossmirror_glue.h, storyboss.h): Cliff and Higgs applier detours.
BOSSMIRROR_HOOK_SRC = bossmirror_hook_test.cpp bossmirror_hook.cpp bossmirror_glue.cpp catchercopy.cpp enemyattack.cpp bossapi.cpp $(SPAWNERS_PARTS) bodypool.cpp multiboss.cpp btprobe.cpp spawnreg.cpp spawnwire.cpp humanload.cpp arenakinds.cpp arenaload.cpp arenaplan.cpp enemyanim.cpp actor_layout.cpp mule_goal.cpp mstate.cpp posehook.cpp bossmirror.cpp damageapply.cpp storyboss.cpp bts.cpp config.cpp providers.cpp discovery.cpp ../core/core.cpp ../core/broadcast_client.cpp ../world/relay.cpp
BOSSMIRROR_HOOK_SRC += cutfollow.cpp cutwatch.cpp groupevents.cpp
BOSSMIRROR_HOOK_MUTANTS = BOSSMIRROR_HOOK_XBOX_BYTES APPLIER_NO_SCALE APPLIER_SCALE_SPECIAL APPLIER_ANY_TARGET APPLIER_SCALE_WATCHED APPLIER_READ_RAW MIRROR_SCALE_CLAMP STORYBOSS_SCALE_OFF STORYBOSS_SCALE_VISITOR STORYBOSS_SCALE_IGNORE_CONFIG
build/bossmirror-hook-test: $(BOSSMIRROR_HOOK_SRC) xboxpins_test.h fakexbox.h bossmirror_hook.h bossmirror_glue.h bossmirror.h bossmirror_rules.h boss_layout.h damageapply.h storyboss.h codepins.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(BOSSMIRROR_HOOK_SRC) -o $@
BOSSMIRROR_HOOK_MUTANTS += FINISH_CATCHER_IDENTITY TITAN_NULL_CONTEXT TITAN_UNSET_PART APPLIER_FINISH APPLIER_CAPTURE_KIND
BOSSMIRROR_HOOK_MUTANTS += APPLIER_RETRY APPLIER_LATE APPLIER_STALE APPLIER_MERGE APPLIER_UNBOUNDED
BOSSMIRROR_HOOK_MUTANTS += APPLIER_ROLE APPLIER_LETHAL APPLIER_STAMP
bossmirror-hook-test: build/bossmirror-hook-test
	./build/bossmirror-hook-test
	python3 -B mutants.py --sources "$(BOSSMIRROR_HOOK_SRC)" --prefix build/mutant-bossmirror-hook- $(BOSSMIRROR_HOOK_MUTANTS) && echo KILLED $(words $(BOSSMIRROR_HOOK_MUTANTS)) boss mirror hook mutants
.PHONY: bossmirror-hook-test
test: bossmirror-hook-test
# Dynamic authority over trap members (authority.h): three games without a game; the engaged Sam's game owns a member.
AUTHORITY_SRC = authority_test.cpp authority.cpp
AUTHORITY_MUTANTS = AUTHORITY_ATTACK_TAKEN AUTHORITY_VIEW_NARROW AUTHORITY_MUTE_RANGE AUTHORITY_FIRST_REACH AUTHORITY_SLIDE_SNAPS AUTHORITY_LEFT_ANY AUTHORITY_EPOCH_IGNORED AUTHORITY_TIE_HIGHEST AUTHORITY_NEVER_STALE AUTHORITY_FAR_TAKES AUTHORITY_NO_HYSTERESIS AUTHORITY_NO_HOLD AUTHORITY_PUPPET_JUMP AUTHORITY_UNSEEN_TAKES AUTHORITY_UNABLE_CANDIDATE AUTHORITY_UNABLE_STAYS AUTHORITY_THREAT_NONE AUTHORITY_THREAT_NO_DECAY AUTHORITY_THREAT_NO_CAP AUTHORITY_THREAT_NO_REACH AUTHORITY_THREAT_SLOW_HOLD AUTHORITY_NO_MINKEEP AUTHORITY_MINKEEP_ALL AUTHORITY_NO_SPREAD AUTHORITY_SPREAD_UNCAPPED AUTHORITY_FIRST_HOLD AUTHORITY_ABLE_PARSE AUTHORITY_FLAGS AUTHORITY_ANY_SOURCE AUTHORITY_RESPAWN_KEEPS AUTHORITY_KEEP_FORGETS_EPOCH AUTHORITY_UNOWNED_EPOCH AUTHORITY_SILENT_KEEPS
build/authority-test: $(AUTHORITY_SRC) authority.h ../core/core.h | build
	$(CXX) $(FLAGS) $(AUTHORITY_SRC) -o $@
authority-test: build/authority-test
	./build/authority-test
	python3 -B mutants.py --sources "$(AUTHORITY_SRC)" --prefix build/mutant-authority- $(AUTHORITY_MUTANTS) && echo KILLED $(words $(AUTHORITY_MUTANTS)) authority mutants
.PHONY: authority-test
test: authority-test
# A camp's say in who holds its members (authority_camp.h): spread-scaled distances, alert, hold, flap guard, pause keep.
AUTHORITY_CAMP_SRC = authority_camp_test.cpp authority.cpp
AUTHORITY_CAMP_MUTANTS = CAMP_NO_R_CLAMP CAMP_UNKNOWN_CALM CAMP_UNLOADED_PHASE CAMP_DOWN_ALERTS CAMP_NO_PAUSE CAMP_NO_FLIP CAMP_NO_HOLD CAMP_NO_ALERT CAMP_NO_DOWN_HOLD CAMP_FLAT_MARGIN AUTHORITY_CAMP_OWN_PLACE AUTHORITY_CAMP_FIXED_ENGAGE AUTHORITY_CAMP_FIXED_MARGIN AUTHORITY_CAMP_PAUSE_STALE AUTHORITY_CAMP_NO_BLOCK AUTHORITY_CAMP_FIXED_KEEP
build/authority-camp-test: $(AUTHORITY_CAMP_SRC) authority_camp.h authority.h | build
	$(CXX) $(FLAGS) $(AUTHORITY_CAMP_SRC) -o $@
authority-camp-test: build/authority-camp-test
	./build/authority-camp-test
	python3 -B mutants.py --sources "$(AUTHORITY_CAMP_SRC)" --prefix build/mutant-authority-camp- $(AUTHORITY_CAMP_MUTANTS) && echo KILLED $(words $(AUTHORITY_CAMP_MUTANTS)) authority camp mutants
.PHONY: authority-camp-test
test: authority-camp-test
# The enemy puppets: the pure rules (entry refusals, lease, cutscene hold, weapon flag, slot book, far placement), then the engine over fake copies.
ENEMYSEP_SRC = enemysep_test.cpp
ENEMYSEP_MUTANTS = SEP_LEVEL SEP_CLEAR SEP_COINCIDE SEP_DOWN SEP_ASLEEP SEP_HELD
build/enemysep-test: $(ENEMYSEP_SRC) enemysep.h | build
	$(CXX) $(FLAGS) $(ENEMYSEP_SRC) -o $@
enemysep-test: build/enemysep-test
	./build/enemysep-test
	python3 -B mutants.py --sources "$(ENEMYSEP_SRC)" --prefix build/mutant-enemysep- $(ENEMYSEP_MUTANTS) && echo KILLED $(words $(ENEMYSEP_MUTANTS)) enemy separation mutants
.PHONY: enemysep-test
ENEMYPUPPET_RULES_SRC = enemypuppet_rules_test.cpp
ENEMYPUPPET_RULES_MUTANTS = PUPPET_DEAD PUPPET_HIDDEN PUPPET_HELD PUPPET_FORGET PUPPET_DEAD_RELEASE PUPPET_CUT_AFTER PUPPET_WEAPON_DOWN SLOTS_NO_HYST PUPPET_PRIORITY
build/enemypuppet-rules-test: $(ENEMYPUPPET_RULES_SRC) enemypuppet_rules.h bossmirror_rules.h | build
	$(CXX) $(FLAGS) $(ENEMYPUPPET_RULES_SRC) -o $@
enemypuppet-rules-test: build/enemypuppet-rules-test
	./build/enemypuppet-rules-test
	python3 -B mutants.py --sources "$(ENEMYPUPPET_RULES_SRC)" --prefix build/mutant-enemypuppet-rules- $(ENEMYPUPPET_RULES_MUTANTS) && echo KILLED $(words $(ENEMYPUPPET_RULES_MUTANTS)) enemy puppet rules mutants
ENEMYPUPPET_SRC = enemypuppet_test.cpp enemypuppet.cpp enemy_poses.cpp enemies.cpp discovery.cpp ../core/core.cpp
ENEMYPUPPET_MUTANTS = PUPPET_ENGINE_REQUIRED PUPPET_ENGINE_NO_VERIFY PUPPET_ENGINE_ORIGINAL PUPPET_ENGINE_NO_UNHIDE PUPPET_FORGET PUPPET_DEAD_RELEASE PUPPET_HELD PUPPET_CUT_AFTER MIRROR_BAND
build/enemypuppet-test: $(ENEMYPUPPET_SRC) enemypuppet.h enemypuppet_rules.h enemypuppet_layout.h bossmirror_rules.h | build
	$(CXX) $(FLAGS) $(ENEMYPUPPET_SRC) -o $@
enemypuppet-test: build/enemypuppet-test
	./build/enemypuppet-test
	python3 -B mutants.py --sources "$(ENEMYPUPPET_SRC)" --prefix build/mutant-enemypuppet- $(ENEMYPUPPET_MUTANTS) && echo KILLED $(words $(ENEMYPUPPET_MUTANTS)) enemy puppet mutants
.PHONY: enemypuppet-rules-test enemypuppet-test
test: enemypuppet-rules-test enemypuppet-test enemysep-test
ENEMYPUPPET_GLUE_SRC = enemypuppet_glue_test.cpp enemypuppet_glue.cpp enemypuppet.cpp enemy_poses.cpp enemies.cpp discovery.cpp ../core/core.cpp
ENEMYPUPPET_GLUE_MUTANTS = GLUE_EARLY_ERASE
build/enemypuppet-glue-test: $(ENEMYPUPPET_GLUE_SRC) enemypuppet_glue.h enemypuppet.h enemypuppet_rules.h | build
	$(CXX) $(FLAGS) $(ENEMYPUPPET_GLUE_SRC) -o $@
enemypuppet-glue-test: build/enemypuppet-glue-test
	./build/enemypuppet-glue-test
	python3 -B mutants.py --sources "$(ENEMYPUPPET_GLUE_SRC)" --prefix build/mutant-enemypuppet-glue- $(ENEMYPUPPET_GLUE_MUTANTS) && echo KILLED $(words $(ENEMYPUPPET_GLUE_MUTANTS)) enemy puppet glue mutants
.PHONY: enemypuppet-glue-test
test: enemypuppet-glue-test
# The relay rules of a hit on an enemy puppet: which handler catches it, the serial dedupe window, synthetic prefixes, attack guards and the tie gauge fill.
ENEMYRELAY_SRC = enemyrelay_rules_test.cpp
ENEMYRELAY_MUTANTS = RELAY_NO_DEDUPE RELAY_NO_CLAMP RELAY_NO_HOLD RELAY_NO_SYNTHETIC RELAY_UNSAFE_ATTACK
build/enemyrelay-rules-test: $(ENEMYRELAY_SRC) enemyrelay_rules.h | build
	$(CXX) $(FLAGS) $(ENEMYRELAY_SRC) -o $@
enemyrelay-rules-test: build/enemyrelay-rules-test
	./build/enemyrelay-rules-test
	python3 -B mutants.py --sources "$(ENEMYRELAY_SRC)" --prefix build/mutant-enemyrelay- $(ENEMYRELAY_MUTANTS) && echo KILLED $(words $(ENEMYRELAY_MUTANTS)) enemy relay mutants
.PHONY: enemyrelay-rules-test
test: enemyrelay-rules-test
# Native hit apply for shared human enemies / MULEs (enemyhit_apply.h, D2): authority, stale, target, echo, dedupe, DamageInfo 0x5C apply and restrain hold.
ENEMYHIT_APPLY_SRC = enemyhit_apply_test.cpp enemyhit_apply.cpp damageapply.cpp mulehit.cpp enemyhit.cpp enemyanim.cpp mule_goal.cpp actor_layout.cpp discovery.cpp codepatch.cpp hotload.cpp
ENEMYHIT_APPLY_MUTANTS = HITAPPLY_NO_AUTH HITAPPLY_NO_STALE HITAPPLY_NO_TARGET HITAPPLY_NO_ECHO HITAPPLY_IGNORE_GUARD HITAPPLY_NO_DEDUPE HITAPPLY_RESTRAIN_UNGUARDED HITAPPLY_NO_HOLD_TRACK HITAPPLY_NO_SNAP HITAPPLY_WRONG_PREFIX HITAPPLY_LOCAL_CREDIT
build/enemyhit-apply-test: $(ENEMYHIT_APPLY_SRC) enemyhit_apply.h enemyrelay_rules.h damageapply.h mulehit.h boss_layout.h actor_layout.h mule_goal.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(ENEMYHIT_APPLY_SRC) -o $@
enemyhit-apply-test: build/enemyhit-apply-test
	./build/enemyhit-apply-test
	python3 -B mutants.py --sources "$(ENEMYHIT_APPLY_SRC)" --prefix build/mutant-enemyhit-apply- $(ENEMYHIT_APPLY_MUTANTS) && echo KILLED $(words $(ENEMYHIT_APPLY_MUTANTS)) enemy hit apply mutants
.PHONY: enemyhit-apply-test
test: enemyhit-apply-test
# The world's camp MULEs under the authority and puppets scheme (worldmules.h): keys, which MULEs a game follows, what it
# wakes when it stops, three games running a camp's MULEs one each; on Windows (WSL interop) the same test as an exe.
WORLDMULES_SRC = worldmules_test.cpp worldmules.cpp authority.cpp trapsteer.cpp enemyanim.cpp enemies.cpp discovery.cpp ../core/core.cpp
WORLDMULES_MUTANTS = WORLDMULES_CLONES WORLDMULES_REMOTE_SELF WORLDMULES_HEARD_FOREVER WORLDMULES_LEFT_STAYS WORLDMULES_NO_GRACE WORLDMULES_NO_OTHER_KEEP WORLDMULES_ALONE WORLDMULES_NO_BODY WORLDMULES_RIDERS WORLDMULES_NO_KEEP WORLDMULES_NO_CAP WORLDMULES_RELEASE_TRACKED WORLDMULES_FORGET_SLEPT WORLDMULES_WAKE_ANY WORLDMULES_CLAIM_BODILESS
build/worldmules-test: $(WORLDMULES_SRC) worldmules.h trapsteer.h authority.h enemies.h enemyanim.h ../core/broadcast.h | build
	$(CXX) $(FLAGS) $(WORLDMULES_SRC) -o $@
worldmules-test: build/worldmules-test
	./build/worldmules-test
	python3 -B mutants.py --sources "$(WORLDMULES_SRC)" --prefix build/mutant-worldmules- $(WORLDMULES_MUTANTS) && echo KILLED $(words $(WORLDMULES_MUTANTS)) world MULE mutants
ifeq ($(SKIP_WINDOWS_TESTS),1)
	@echo "worldmules windows test: skipped (SKIP_WINDOWS_TESTS=1)"
else
	$(MINGW) $(WINFLAGS) $(WORLDMULES_SRC) -o build/worldmules-test.exe -lws2_32 -lbcrypt
	@./build/worldmules-test.exe >/dev/null 2>&1; code=$$?; if test $$code -eq 126 -o $$code -eq 127; then echo "worldmules windows test: no Windows interop, skipped"; exit 0; fi; \
	 ./build/worldmules-test.exe || exit 1
endif
.PHONY: worldmules-test
test: worldmules-test
# The world's gazers under the authority and puppets scheme (btworld.h): keys, which gazers a game follows, a Sam's observation,
# what a game wakes when it stops, the hits, two games sharing one gazer; on Windows (WSL interop) the same test as an exe.
BTWORLD_SRC = btworld_test.cpp btworld.cpp bt_authority.cpp bt_identity.cpp worldmules.cpp authority.cpp trapsteer.cpp enemyanim.cpp enemies.cpp discovery.cpp ../core/core.cpp
BTWORLD_MUTANTS = BTWORLD_CHURN BTWORLD_ALONE BTWORLD_DEAD BTWORLD_NO_BODY BTWORLD_NO_KEEP BTWORLD_REMOTE_SELF BTWORLD_NO_CAP BTWORLD_TELEPORT BTWORLD_SPEED_STALE BTWORLD_CAUGHT BTWORLD_BREATH
build/btworld-test: $(BTWORLD_SRC) btworld.h bt_authority.h bt_identity.h worldmules.h trapsteer.h authority.h bts.h enemies.h enemyanim.h ../core/broadcast.h | build
	$(CXX) $(FLAGS) $(BTWORLD_SRC) -o $@
btworld-test: build/btworld-test
	./build/btworld-test
	python3 -B mutants.py --sources "$(BTWORLD_SRC)" --prefix build/mutant-btworld- $(BTWORLD_MUTANTS) && echo KILLED $(words $(BTWORLD_MUTANTS)) world gazer mutants
ifeq ($(SKIP_WINDOWS_TESTS),1)
	@echo "btworld windows test: skipped (SKIP_WINDOWS_TESTS=1)"
else
	$(MINGW) $(WINFLAGS) $(BTWORLD_SRC) -o build/btworld-test.exe -lws2_32 -lbcrypt
	@./build/btworld-test.exe >/dev/null 2>&1; code=$$?; if test $$code -eq 126 -o $$code -eq 127; then echo "btworld windows test: no Windows interop, skipped"; exit 0; fi; \
	 ./build/btworld-test.exe || exit 1
endif
.PHONY: btworld-test
test: btworld-test
# The spawn registry (spawnreg.h, spawnkinds.h): every boss and enemy placed at will through one front door, against
# fake spawners; its kinds table against the spawners' own tables; one mutant per protection.
# The ground under a point (groundz.h): the physics query's pick, the lab line.
GROUNDZ_SRC = groundz_test.cpp groundz.cpp discovery.cpp
GROUNDZ_MUTANTS = GROUNDZ_ABOVE GROUNDZ_LOWEST GROUNDZ_ANY_QUERY RAY_FARTHEST GROUNDZ_ROOF GROUNDZ_IN_ROCK GROUNDZ_HILL GROUNDZ_LAND_ANY GROUNDZ_LAY_STEP GROUNDZ_LAY_WALL GROUNDZ_LAY_FIRST_PART GROUNDZ_LAY_NO_ROOM
build/groundz-test: $(GROUNDZ_SRC) groundz.h fakexbox.h codepins.h discovery.h | build
	$(CXX) $(FLAGS) $(GROUNDZ_SRC) -o $@
groundz-test: build/groundz-test
	./build/groundz-test
	MUTANT_JOBS=3 python3 -B mutants.py --sources "$(GROUNDZ_SRC)" --prefix build/mutant-groundz- $(GROUNDZ_MUTANTS) && echo KILLED $(words $(GROUNDZ_MUTANTS)) groundz mutants
.PHONY: groundz-test
test: groundz-test
# Is a placement point standable (spotcheck.h): under the ground, inside a rock or a wall, the nudge, against a fake world.
SPOTCHECK_SRC = spotcheck_test.cpp spotcheck.cpp groundz.cpp discovery.cpp
SPOTCHECK_MUTANTS = SPOTCHECK_SUPPORT_ANY SPOTCHECK_UP_IGNORED SPOTCHECK_ANY_CLOSED SPOTCHECK_NUDGE_FARTHEST SPOTCHECK_NUDGE_UNJUDGED SPOTCHECK_NUDGE_ONTOP
build/spotcheck-test: $(SPOTCHECK_SRC) spotcheck.h groundz.h discovery.h | build
	$(CXX) $(FLAGS) $(SPOTCHECK_SRC) -o $@
spotcheck-test: build/spotcheck-test
	./build/spotcheck-test
	MUTANT_JOBS=3 python3 -B mutants.py --sources "$(SPOTCHECK_SRC)" --prefix build/mutant-spotcheck- $(SPOTCHECK_MUTANTS) && echo KILLED $(words $(SPOTCHECK_MUTANTS)) spotcheck mutants
.PHONY: spotcheck-test
test: spotcheck-test

# The editor's free camera (flycam.h), research probe: flight, the view's transform, the aim's nearest hit, the lab line.
FLYCAM_SRC = flycam_test.cpp flycam.cpp discovery.cpp
FLYCAM_MUTANTS = FLYCAM_PITCH FLYCAM_LONG_STEP FLYCAM_FARTHEST FLYCAM_STAMP
build/flycam-test: $(FLYCAM_SRC) flycam.h discovery.h | build
	$(CXX) $(FLAGS) $(FLYCAM_SRC) -o $@
flycam-test: build/flycam-test
	./build/flycam-test
	MUTANT_JOBS=3 python3 -B mutants.py --sources "$(FLYCAM_SRC)" --prefix build/mutant-flycam- $(FLYCAM_MUTANTS) && echo KILLED $(words $(FLYCAM_MUTANTS)) flycam mutants
.PHONY: flycam-test
test: flycam-test
SPAWNREG_SRC = spawnreg_test.cpp spawnreg.cpp spawnwire.cpp bossapi.cpp humanload.cpp arenakinds.cpp arenaload.cpp arenaplan.cpp $(SPAWNERS_PARTS) bodypool.cpp multiboss.cpp discovery.cpp ../core/core.cpp
SPAWNREG_MUTANTS = SPAWNREG_STOOD_ON SPAWNREG_HOME_LOOP SPAWNREG_WALKER_PUT SPAWNREG_SOON_SLOW SPAWNREG_ROUTE_EMPTY SPAWNREG_PATROL_STUCK TRAPOPT_UNBUILT_RUNS SPAWNREG_GROUND_CENTRE SPAWNREG_HOLD_POOL SPAWNREG_RELEASE_ONE SPAWNREG_Z_REQUIRED SPAWNREG_LEASH_ANY SPAWNREG_NO_LINGER SPAWNREG_ALIVE_UNCHECKED SPAWNREG_COMING_GONE SPAWNREG_WAIT_WHY SPAWNREG_FORCE_ANY SPAWNREG_WATCH_FIRST SPAWNREG_GAME_OVER SPAWNREG_RELEASE_FOREVER SPAWNREG_RELEASE_ALL SPAWNREG_POOL_EXACT SPAWNREG_REFUSED_RUNS SPAWNREG_BEHAVIOUR SPAWNREG_LIMIT SPAWNREG_HIGGS_NONLAB SPAWNREG_STALE SPAWNREG_RELOAD_BUSY SPAWNREG_WORLD SPAWNREG_LIFETIME_IGNORED SPAWNREG_RESPAWN_NOW SPAWNREG_WAVES_AT_ONCE SPAWNREG_CLEARED_RELEASED SPAWNREG_REFUSED_GONE TRAPOPT_ROUTE_KIND SPAWNREG_LIFE_ONLY SPAWNREG_STUCK_STANDS SPAWNREG_LIFE_IGNORED SPAWNREG_LIFE_ANY LIFE_DOWN_STANDS LIFE_UNKNOWN_FALLEN LIFE_DEAD_OPTION_IGNORED LIFE_GAZER_FLAG_ONLY LIFE_UNSEEN_REMOVED SPAWNWIRE_LIFE_LOST SPAWNREG_NUDGE_KEPT SPAWNREG_PUT_FIRST SPAWNREG_NEVER_NUDGED SPAWNREG_FORGET_DESPAWNS SPAWNREG_NO_COMEBACK SPAWNREG_ROUTE_NUDGED
build/spawnreg-test: $(SPAWNREG_SRC) spawnreg.h spawnwire.h spawnkinds.h trapopts.h assets.h bossapi.h humanload.h arenakinds.h | build
	$(CXX) $(FLAGS) $(SPAWNREG_SRC) -o $@
spawnreg-test: build/spawnreg-test
	./build/spawnreg-test
	python3 -B mutants.py --sources "$(SPAWNREG_SRC)" --prefix build/mutant-spawnreg- $(SPAWNREG_MUTANTS) && echo KILLED $(words $(SPAWNREG_MUTANTS)) spawn registry mutants
.PHONY: spawnreg-test
test: spawnreg-test

# Higgs and the WW1 soldiers streamed by Location (humanload.h, fake memory); one mutant per protection.
HUMANLOAD_SRC = arenakinds.cpp humanload_test.cpp humanload.cpp arenaload.cpp arenaplan.cpp $(SPAWNERS_PARTS) bodypool.cpp multiboss.cpp discovery.cpp ../core/core.cpp
HUMANLOAD_MUTANTS = HUMANLOAD_INIT_THUNK HUMANLOAD_CLIFF_SET HUMANLOAD_ACTOR_SET HUMANLOAD_CLIFF_BODIES HUMANLOAD_CLIFF_OWN_LOCATOR HUMANLOAD_ACTOR_BODIES HUMANLOAD_SHARERS_NONE HUMANLOAD_ACTOR_GROUND HUMANLOAD_SHARE_ANY HUMANLOAD_SHARED_GONE HUMANLOAD_BUSY_ANY HUMANLOAD_PIN HUMANLOAD_ENTRY HUMANLOAD_GATE HUMANLOAD_ONCE HUMANLOAD_UNIT HUMANLOAD_LINKED HUMANLOAD_STALE HUMANLOAD_UNIQUE HUMANLOAD_UNREGISTER HUMANLOAD_WORLD HUMANLOAD_COMPLETE HUMANLOAD_POOL_VERIFY HUMANLOAD_LISTED HUMANLOAD_BUSY HUMANLOAD_LIVE WARRIOR_STREAMED HUMANLOAD_NESTING HUMANLOAD_CLIFF_LOCATOR HUMANLOAD_CLIFF_CHECK HUMANLOAD_CLIFF_ROOM HUMANLOAD_CLIFF_VERIFY HUMANLOAD_CLIFF_OWNED HUMANLOAD_CLIFF_WORLD HUMANLOAD_ACTOR_LOCATOR HUMANLOAD_ACTOR_CHECK HUMANLOAD_ACTOR_ROOM HUMANLOAD_ACTOR_VERIFY HUMANLOAD_ACTOR_PLACE HUMANLOAD_ACTOR_OWNED HUMANLOAD_ACTOR_WORLD HUMANLOAD_STANDIN_TEMPLATE HUMANLOAD_STANDIN_ENTITY HUMANLOAD_GUN_LOCATOR HUMANLOAD_BODILESS HUMANLOAD_CLIFF_PREFER HUMANLOAD_GUN_WEAPON HUMANLOAD_CLIFF_WEAPONS HUMANLOAD_SCENE_LIVE HUMANLOAD_SHELL HUMANLOAD_BODY HUMANLOAD_BODY_CHOICE HUMANLOAD_RESIDENT HUMANLOAD_POOL_KEEP HUMANLOAD_DEEP_ARRAY HUMANLOAD_RESOURCE_ORDER HUMANLOAD_ID_RANGE HUMANLOAD_HIGGS_POOL HUMANLOAD_CLIFF_SERIAL HUMANLOAD_ACTOR_SERIAL
build/humanload-test: $(HUMANLOAD_SRC) bodypool.h humanload.h arenaload.h arenaplan.h spawners.h discovery.h | build
	$(CXX) $(FLAGS) $(HUMANLOAD_SRC) -o $@
humanload-test: build/humanload-test
	./build/humanload-test
	python3 -B mutants.py --sources "$(HUMANLOAD_SRC)" --prefix build/mutant-humanload- $(HUMANLOAD_MUTANTS) && echo KILLED $(words $(HUMANLOAD_MUTANTS)) human load mutants
.PHONY: humanload-test
test: humanload-test

# The scene tree probe and the arena load in the open world (fake memory); one mutant per protection.
ARENALOAD_SRC = arenaload_test.cpp arenaload.cpp arenakinds.cpp arenaplan.cpp discovery.cpp
ARENALOAD_MUTANTS = ARENALOAD_STAMP ARENALOAD_LAB ARENALOAD_THREAD ARENALOAD_LOADED ARENALOAD_PIN ARENALOAD_CLASS ARENALOAD_ONCE ARENALOAD_MANAGER ARENALOAD_UNIQUE ARENALOAD_UNLOADED ARENALOAD_PARENT ARENALOAD_FORCED ARENALOAD_FORCEUNLOAD ARENALOAD_LISTED ARENALOAD_MATCH ARENALOAD_AREA ARENALOAD_SNAPSHOT ARENALOAD_SAME ARENALOAD_COMPLETE ARENALOAD_BUSY ARENALOAD_FOREIGN ARENALOAD_UNDO ARENALOAD_STREAMCLASS ARENALOAD_STREAMDOWN ARENALOAD_REGISTERED ARENALOAD_CLEAN ARENALOAD_LINKED ARENALOAD_STREAMONCE ARENALOAD_STREAMLISTED ARENALOAD_STALE ARENALOAD_COLLECTION ARENALOAD_TWIN ARENALOAD_RECORD ARENALOAD_STREAMBUSY ARENALOAD_KEPT ARENALOAD_STALEUNLOAD ARENALOAD_STREAMFOREIGN ARENALOAD_TEMPLATE ARENALOAD_TEMPLATEONE ARENALOAD_ENTRYGONE ARENALOAD_POOL_UNIT ARENALOAD_POOL_VERIFY ARENALOAD_POOL_RESTORE ARENALOAD_FIRST ARENALOAD_POOL_ENTITIES ARENALOAD_POOL_LIMIT
build/arenaload-test: $(ARENALOAD_SRC) arenaload.h arenakinds.h arenaplan.h discovery.h | build
	$(CXX) $(FLAGS) $(ARENALOAD_SRC) -o $@
arenaload-test: build/arenaload-test
	./build/arenaload-test
	python3 -B mutants.py --sources "$(ARENALOAD_SRC)" --prefix build/mutant-arenaload- $(ARENALOAD_MUTANTS) && echo KILLED $(words $(ARENALOAD_MUTANTS)) arena load mutants
.PHONY: arenaload-test
test: arenaload-test

MULEAT_SRC = muleat_test.cpp muleat.cpp $(SPAWNERS_PARTS) bodypool.cpp multiboss.cpp discovery.cpp ../core/core.cpp
build/muleat-test: $(MULEAT_SRC) muleat.h spawners.h | build
	$(CXX) $(FLAGS) $(MULEAT_SRC) -o $@
muleat-test: build/muleat-test muleat-kept-mutants
	./build/muleat-test
muleat-kept-mutants: build/muleat-test
	python3 -B mutants.py --sources "$(MULEAT_SRC)" --prefix build/mutant-muleat- MULEAT_KEPT MULEAT_KEPT_PIN MULEAT_KEPT_OWNER MULEAT_KEPT_STEAM_TABLE MULEAT_PIN_STEAM_BYTES
muleat-mutants: build/muleat-test
	python3 -B mutants.py --sources "$(MULEAT_SRC)" --prefix build/mutant-muleat- MULEAT_STEAL MULEAT_FACING MULEAT_GROUND MULEAT_LAB MULEAT_GATE MULEAT_INPUT MULEAT_CLASS MULEAT_PIN MULEAT_STREAM MULEAT_READY MULEAT_POINTERS MULEAT_CAPACITY MULEAT_OWNED MULEAT_RELEASE MULEAT_DROP MULEAT_WORLD MULEAT_LEDGER MULEAT_ORIGINAL MULEAT_PARK MULEAT_SLOTS MULEAT_FIT_CLAMP MULEAT_ACTORPOOL MULEAT_FRIENDLY_CLONE MULEAT_SAMEWORLD
.PHONY: muleat-test muleat-mutants muleat-kept-mutants
test: muleat-test muleat-mutants

# Ordinary BTs in the open world (btareas.h): inventory, rain over a BT area, single BTs (null-locator setups), the gazer R+0x24 raise, world-change cleanup.
BTAREAS_SRC = btareas_test.cpp btareas.cpp weather.cpp discovery.cpp
BTAREAS_MUTANTS = BTAREA_HANDS_AREA BTAREA_HUNT_ANY BTAREA_HANDS_ATTACH BTAREA_HANDS_ONE BTAREA_STAMP BTAREA_BOUNDS BTAREA_LAB BTAREA_THREAD BTAREA_LOADED BTAREA_WORLD_GATE BTAREA_PINS BTAREA_CLEARED BTAREA_ONCE BTAREA_MOVE_GATE BTAREA_SETUP BTAREA_STRAY BTAREA_ENTITY_RAISE BTAREA_WORLD_RESET BTAREA_RENEW BTAREA_HANDS_REFUSE BTAREA_UNIT_SLOT BTAREA_BODY_STREAM BTAREA_DERIVED_SCENE BTAREA_POOL_VERIFY BTAREA_RELEASE_VERIFY
build/btareas-test: $(BTAREAS_SRC) btareas.h discovery.h | build
	$(CXX) $(FLAGS) $(BTAREAS_SRC) -o $@
btareas-test: build/btareas-test
	./build/btareas-test
	MUTANT_JOBS=3 python3 -B mutants.py --sources "$(BTAREAS_SRC)" --prefix build/mutant-btareas- $(BTAREAS_MUTANTS) && echo KILLED $(words $(BTAREAS_MUTANTS)) btareas mutants
.PHONY: btareas-test
test: btareas-test

# Generalized catcher arena kinds table and read-only `catcherloc` discovery; one mutant per protection.
ARENAKINDS_SRC = arenakinds_test.cpp arenakinds.cpp arenaload.cpp arenaplan.cpp discovery.cpp
ARENAKINDS_MUTANTS = ARENAKINDS_STAMP ARENAKINDS_LAB ARENAKINDS_THREAD ARENAKINDS_LOADED ARENAKINDS_TYPE ARENAKINDS_UNKNOWN_LOC ARENAKINDS_DERIVED ARENAKINDS_BOUNDS ARENAKINDS_MANAGERS
build/arenakinds-test: $(ARENAKINDS_SRC) arenakinds.h arenaload.h arenaplan.h discovery.h | build
	$(CXX) $(FLAGS) $(ARENAKINDS_SRC) -o $@
arenakinds-test: build/arenakinds-test
	./build/arenakinds-test
	python3 -B mutants.py --sources "$(ARENAKINDS_SRC)" --prefix build/mutant-arenakinds- $(ARENAKINDS_MUTANTS) && echo KILLED $(words $(ARENAKINDS_MUTANTS)) arena kinds mutants
.PHONY: arenakinds-test
test: arenakinds-test

# The weapon slot overflow pool (weaponslots.h): the pool, the byte checks, the thunk; one mutant per protection.
WEAPONSLOTS_SRC = weaponslots_test.cpp weaponslots.cpp discovery.cpp
WEAPONSLOTS_MUTANTS = WEAPONSLOTS_BYTES WEAPONSLOTS_THUNK WEAPONSLOTS_FREEID WEAPONSLOTS_INLINE WEAPONSLOTS_RELEASE WEAPONSLOTS_XBOX_AS_PINNED WEAPONSLOTS_DESTROY_PINS WEAPONSLOTS_DESTROY_AMMO
build/weaponslots-test: $(WEAPONSLOTS_SRC) weaponslots.h discovery.h fakexbox.h | build
	$(CXX) $(FLAGS) $(WEAPONSLOTS_SRC) -o $@
weaponslots-test: build/weaponslots-test
	./build/weaponslots-test
	python3 -B mutants.py --sources "$(WEAPONSLOTS_SRC)" --prefix build/mutant-weaponslots- $(WEAPONSLOTS_MUTANTS) && echo KILLED $(words $(WEAPONSLOTS_MUTANTS)) weapon slot mutants
.PHONY: weaponslots-test
test: weaponslots-test

# The MULE manager's actor pool at start-up (mulepool.h): the clamp, the byte and timing checks; one mutant each.
MULEPOOL_SRC = mulepool_test.cpp mulepool.cpp discovery.cpp
MULEPOOL_MUTANTS = MULEPOOL_CLAMP MULEPOOL_BYTES MULEPOOL_EARLY MULEPOOL_XBOX_PINS
build/mulepool-test: $(MULEPOOL_SRC) mulepool.h fakexbox.h codepins.h discovery.h | build
	$(CXX) $(FLAGS) $(MULEPOOL_SRC) -o $@
mulepool-test: build/mulepool-test
	./build/mulepool-test
	python3 -B mutants.py --sources "$(MULEPOOL_SRC)" --prefix build/mutant-mulepool- $(MULEPOOL_MUTANTS) && echo KILLED $(words $(MULEPOOL_MUTANTS)) mule pool mutants
.PHONY: mulepool-test
test: mulepool-test

# The held whale's mover clamp (whaleclamp.h): the clamp, the table, the site checks, the thunk.
WHALECLAMP_SRC = whaleclamp_test.cpp whaleclamp.cpp discovery.cpp $(CODEPATCH_LIB)
WHALECLAMP_MUTANTS = WHALECLAMP_LOOKUP WHALECLAMP_MATH WHALECLAMP_BYTES WHALECLAMP_XBOX_REGS CODEPATCH_NO_ROLLBACK
build/whaleclamp-test: $(WHALECLAMP_SRC) whaleclamp.h discovery.h codepatch.h codepatch_fake.h buildsel.h | build
	$(CXX) $(FLAGS) $(WHALECLAMP_SRC) -o $@
whaleclamp-test: build/whaleclamp-test
	./build/whaleclamp-test
	python3 -B mutants.py --sources "$(WHALECLAMP_SRC)" --prefix build/mutant-whaleclamp- $(WHALECLAMP_MUTANTS) && echo KILLED $(words $(WHALECLAMP_MUTANTS)) whale clamp mutants
.PHONY: whaleclamp-test
test: whaleclamp-test

# The held catchers' mover clamp (moverclamp.h): the clamp, the table, the mover check, the site checks, the thunk.
MOVERCLAMP_SRC = moverclamp_test.cpp moverclamp.cpp discovery.cpp $(CODEPATCH_LIB)
MOVERCLAMP_MUTANTS = MOVERCLAMP_LOOKUP MOVERCLAMP_MATH MOVERCLAMP_BYTES MOVERCLAMP_MOVER MOVERCLAMP_ACTOR MOVERCLAMP_SLOT MOVERCLAMP_CLASS CODEPATCH_NO_ROLLBACK MOVERCLAMP_PIN_STEAM_BYTES MOVERCLAMP_XBOX_REGS
build/moverclamp-test: $(MOVERCLAMP_SRC) moverclamp.h discovery.h codepatch.h codepatch_fake.h | build
	$(CXX) $(FLAGS) $(MOVERCLAMP_SRC) -o $@
moverclamp-test: build/moverclamp-test
	./build/moverclamp-test
	python3 -B mutants.py --sources "$(MOVERCLAMP_SRC)" --prefix build/mutant-moverclamp- $(MOVERCLAMP_MUTANTS) && echo KILLED $(words $(MOVERCLAMP_MUTANTS)) mover clamp mutants
.PHONY: moverclamp-test
test: moverclamp-test

# Mod-owned DSPatrolPath registration, runtime path switching, safe teardown and readback (patrolpath.h; lab-gated).
PATROLPATH_SRC = patrolpath_test.cpp patrolpath.cpp spawnreg.cpp discovery.cpp
PATROLPATH_MUTANTS = PATROLPATH_LONG_LEG PATROLPATH_MSGDTOR_RCX PATROLPATH_MSGDTOR_BYTES PATROLPATH_PINS_STEAM_BYTES PATROLPATH_UNCLAIM_ERASE_MISSING PATROLPATH_ANY_TYPE PATROLPATH_TEARDOWN_ALLOW PATROLPATH_DEFER_ALLOW PATROLPATH_RELEASE_ALLOW PATROLPATH_LAB_ALLOW PATROLPATH_THREAD_ALLOW PATROLPATH_LOADED_ALLOW PATROLPATH_IGNORE_COMP PATROLPATH_COUNT_ALL_TYPES PATROLPATH_VISIT_INITIAL PATROLPATH_WORLD_KEEP PATROLPATH_MIN_NODES PATROLPATH_ZERO_REF PATROLPATH_NO_VERIFY_REG PATROLPATH_NO_SWITCH PATROLPATH_NO_DETACH PATROLPATH_FREE_WHILE_HELD PATROLPATH_NO_CACHE_CLEAR PATROLPATH_LEAK_REF PATROLPATH_CACHE_AFTER_FREE PATROLPATH_LABEL_ALWAYS_OURS PATROLPATH_DISCARD_BUSY PATROLPATH_DETACH_LIVE_ONLY PATROLPATH_DETACH_ANY PATROLPATH_NO_CACHE_REFILL PATROLPATH_UNCLAIM_ALWAYS PATROLPATH_STALL_EARLY PATROLPATH_STEER_UNCOUNTED PATROLPATH_VISIT_DOUBLE PATROLPATH_STALL_COUNTS_STEERED PATROLPATH_ENGAGE_IGNORED PATROLPATH_LEASH_NEVER PATROLPATH_LEASH_NO_HYSTERESIS PATROLPATH_STEER_FROM_ZERO PATROLPATH_UNREAD_WAITS PATROLPATH_STEERED_NATIVE_READ
build/patrolpath-test: $(PATROLPATH_SRC) patrolpath.h spawnreg.h spawnkinds.h trapopts.h assets.h discovery.h | build
	$(CXX) $(FLAGS) $(PATROLPATH_SRC) -o $@
patrolpath-test: build/patrolpath-test
	./build/patrolpath-test
	python3 -B mutants.py --sources "$(PATROLPATH_SRC)" --prefix build/mutant-patrolpath- $(PATROLPATH_MUTANTS) && echo KILLED $(words $(PATROLPATH_MUTANTS)) patrol path mutants
.PHONY: patrolpath-test
test: patrolpath-test
# The tool and fake-world tests: one target each, so `make -j` runs them side by side with each other and with the
# other suites (each test starts its servers on free ports and keeps its files in a temporary folder). They come last
# so the long suites above start first. A new test is one more line here.
# Each pytest-NAME needs only what it uses: the built files on its command line (the server, the swarm tool) and, from
# its scripts, build/X for every fake build they name (fake.so, fake-*.so) and build/coop-swarm. A new mutant .so named
# in a script is a prerequisite with no second list here; it needs only its build rule.
PYTEST_REFS := $(shell grep -oH -e 'fake[-a-z0-9]*\.so' -e 'build/coop-swarm' test_*.py /dev/null | sort -u)
pytest_scripts = $(wildcard $(addsuffix .py,$(basename $(filter test_%,$(1)))))
pytest_inputs = $(sort $(filter ../world/build/% build/%,$(1)) $(foreach s,$(call pytest_scripts,$(1)),$(addprefix build/,$(patsubst build/%,%,$(patsubst $(s):%,%,$(filter $(s):%,$(PYTEST_REFS)))))))
define world_test
.PHONY: pytest-$(1)
pytest-$(1): $(call pytest_inputs,$(2))
	python3 -B $(2)
test: pytest-$(1)
endef
$(eval $(call world_test,probe,test_probe.py))
$(eval $(call world_test,build_id,-m unittest -q test_build_id))
$(eval $(call world_test,diag,test_diag.py))
$(eval $(call world_test,unittest,-m unittest -q test_game_thread_api test_probe_puppet test_actor_resources test_actor_reader_windows))
$(eval $(call world_test,actor_resource_mutants,test_actor_resource_mutants.py))
$(eval $(call world_test,others_broadcast,test_others_broadcast.py ../world/build/openstrand-server build/coop-swarm))
$(eval $(call world_test,bugmark_group,test_bugmark_group.py ../world/build/openstrand-server build/coop-swarm))
$(eval $(call world_test,pings_group,test_pings_group.py ../world/build/openstrand-server))
$(eval $(call world_test,signals_group,test_signals_group.py ../world/build/openstrand-server))
$(eval $(call world_test,handover_group,test_handover_group.py ../world/build/openstrand-server))
# The case ledger test in parts (PARTS in test_cases_group.py, each runs its properties and mutant runs side by side):
# one target each, so test-par runs them side by side; pytest-cases_group runs every part.
CASES_GROUP_PARTS = ground poke_move life amount_map reload give_lose lose_voidout story world_take world_race
.PHONY: pytest-cases_group $(CASES_GROUP_PARTS:%=pytest-cases_group-%) pytest-cases_group-parts
$(CASES_GROUP_PARTS:%=pytest-cases_group-%): pytest-cases_group-%: $(call pytest_inputs,test_cases_group.py ../world/build/openstrand-server)
	python3 -B test_cases_group.py ../world/build/openstrand-server --part $*
pytest-cases_group-parts:
	python3 -B test_cases_group.py --check-parts "$(CASES_GROUP_PARTS)"
pytest-cases_group: pytest-cases_group-parts $(CASES_GROUP_PARTS:%=pytest-cases_group-%)
test: pytest-cases_group-parts $(CASES_GROUP_PARTS:%=pytest-cases_group-%)
$(eval $(call world_test,story_state_group,test_story_state_group.py ../world/build/openstrand-server))
$(eval $(call world_test,storypanel_group,test_storypanel_group.py ../world/build/openstrand-server))
$(eval $(call world_test,vehicleload_group,test_vehicleload_group.py ../world/build/openstrand-server))
$(eval $(call world_test,signs_group,test_signs_group.py ../world/build/openstrand-server))
$(eval $(call world_test,rescue_group,test_rescue_group.py ../world/build/openstrand-server))
$(eval $(call world_test,pull_free_group,test_pull_free_group.py ../world/build/openstrand-server))
$(eval $(call world_test,scan_group,test_scan_group.py ../world/build/openstrand-server))
$(eval $(call world_test,together_group,test_together_group.py ../world/build/openstrand-server))
$(eval $(call world_test,roster_group,test_roster_group.py ../world/build/openstrand-server))
$(eval $(call world_test,carry_group,test_carry_group.py ../world/build/openstrand-server))
$(eval $(call world_test,colours_group,test_colours_group.py ../world/build/openstrand-server))
$(eval $(call world_test,vehicles_group,test_vehicles_group.py ../world/build/openstrand-server))
$(eval $(call world_test,drivefollow_group,test_drivefollow_group.py ../world/build/openstrand-server))
$(eval $(call world_test,route_world,test_route_world.py))
$(eval $(call world_test,route_together,test_route_together.py ../world/build/openstrand-server))
$(eval $(call world_test,strand_notices,test_strand_notices.py ../world/build/openstrand-server))
$(eval $(call world_test,lostcargo,test_lostcargo.py ../world/build/openstrand-server))
$(eval $(call world_test,fights,test_fights.py ../world/build/openstrand-server))
$(eval $(call world_test,storyboss_group,test_storyboss_group.py ../world/build/openstrand-server))
$(eval $(call world_test,testmode,test_testmode.py))
$(eval $(call world_test,gestures,test_gestures.py))
$(eval $(call world_test,achievements_group,test_achievements_group.py))
$(eval $(call world_test,board,test_board.py))
$(eval $(call world_test,serverinfo,test_serverinfo.py))
$(eval $(call world_test,chat,test_chat.py ../world/build/openstrand-server))
$(eval $(call world_test,supply_group,test_supply_group.py ../world/build/openstrand-server))
$(eval $(call world_test,mules_world,test_mules_world.py ../world/build/openstrand-server))
$(eval $(call world_test,wear_group,test_wear_group.py ../world/build/openstrand-server))
$(eval $(call world_test,ziplines_world,test_ziplines_world.py ../world/build/openstrand-server))
$(eval $(call world_test,quickchat,test_quickchat.py ../world/build/openstrand-server))
$(eval $(call world_test,map,test_map.py ../world/build/openstrand-server build/coop-swarm))
$(eval $(call world_test,footpaths,test_footpaths.py ../world/build/openstrand-server))
$(eval $(call world_test,group_markers,test_group_markers.py ../world/build/openstrand-server))
$(eval $(call world_test,parked_group,test_parked_group.py ../world/build/openstrand-server))
$(eval $(call world_test,spectate_group,test_spectate_group.py ../world/build/openstrand-server))
$(eval $(call world_test,death_photo_group,test_death_photo_group.py ../world/build/openstrand-server))

# Shared story checkpoint storage and portable client; no game process.
storysave-test:
	$(MAKE) -C ../world storysave-test
	$(MAKE) -C ../launcher storysave-test storysave-socket-test
.PHONY: storysave-test

# The interaction-prompt lab verb (promptlab.h; lab only): the parser, the 0x40-byte input block, the pins, register/move/clear/
# dump/follow against a fake player system, the refusals and the world change; one mutant per protection.
PROMPTLAB_SRC = promptlab_test.cpp promptlab.cpp hudrow.cpp discovery.cpp ../core/core.cpp $(CODEPATCH_LIB) ../common/ownkeys.cpp
PROMPTLAB_MUTANTS = PROMPTLAB_GATE PROMPTLAB_PINS PROMPTLAB_BLOCK_ANGLE PROMPTLAB_ANGLE PROMPTLAB_RANGE PROMPTLAB_MAX PROMPTLAB_FOREIGN PROMPTLAB_WORLD PROMPTLAB_GAME PROMPTLAB_SPECIAL PROMPTLAB_SLOT PROMPTLAB_LABEL PROMPTLAB_LIMIT PROMPTLAB_HEADING PROMPTLAB_WRAP PROMPTLAB_ARB PROMPTLAB_PROJECT_PIN PROMPTLAB_UNKNOWN PROMPTLAB_ROW_RANGE PROMPTLAB_ROW_LABEL PROMPTLAB_ROW_FUNCTION PROMPTLAB_ROW_OWN PROMPTLAB_ROW_FULL PROMPTLAB_ROW_PLANAR PROMPTLAB_ROW_RANGE_TEST PROMPTLAB_ROW_FACING PROMPTLAB_ROW_TOKEN PROMPTLAB_ROW_SPECIAL PROMPTLAB_ROW_DEVICE PROMPTLAB_ROW_SOURCE PROMPTLAB_ROW_SITE
PROMPTLAB_MUTANTS += PROMPTLAB_TEXT_UTF16 PROMPTLAB_KEY_DOMAIN PROMPTLAB_KEY_CHANGED PROMPTLAB_RENDER_PIN PROMPTLAB_RENDER_OWN PROMPTLAB_RENDER_SOURCE PROMPTLAB_RENDER_MODE PROMPTLAB_RENDER_TYPE PROMPTLAB_RENDER_STRING PROMPTLAB_RENDER_TEXT PROMPTLAB_RENDER_RESTORE PROMPTLAB_RENDER_TABLE PROMPTLAB_RENDER_LOADED
PROMPTLAB_MUTANTS += PROMPTLAB_KEY_TAG PROMPTLAB_KEY_REPORT_ONCE PROMPTLAB_ROWS_CAPACITY PROMPTLAB_ROWS_ORDER PROMPTLAB_ROWS_DISTINCT PROMPTLAB_ROWS_OFF PROMPTLAB_ROWS_TEXT
PROMPTLAB_MUTANTS += PROMPTLAB_KEY_RELEASE PROMPTLAB_KEY_EPOCH PROMPTLAB_KEY_RESOURCE_BOUND PROMPTLAB_KEY_PENDING
PROMPTLAB_MUTANTS += PROMPTLAB_KEY_MATCH PROMPTLAB_KEY_REFERENCE PROMPTLAB_KEY_ONCE PROMPTLAB_KEY_EXTRA
PROMPTLAB_MUTANTS += PROMPTLAB_KEY_DUPLICATE PROMPTLAB_KEY_ALLOC HANDPROMPT_XBOX_ROWS_STEAM XBOXKEYS_EMPTY_REFERENCE XBOXKEYS_NO_STOP XBOXKEYS_KEPT XBOXKEYS_LEAK XBOXKEYS_HELP_AT
PROMPTLAB_MUTANTS += PROMPTLAB_KEY_REPORT_READY HANDPROMPT_ACTION_VTABLE PROMPTLAB_PRODUCER_STEAM_BYTES
PROMPTLAB_MUTANTS += PROMPTLAB_GLYPH_DEFAULT PROMPTLAB_GLYPH_OWN PROMPTLAB_GLYPH_IDENTITY PROMPTLAB_GLYPH_CHANGED PROMPTLAB_GLYPH_FINITE PROMPTLAB_GLYPH_SHARED PROMPTLAB_GLYPH_HIDE PROMPTLAB_GLYPH_SECOND PROMPTLAB_GLYPH_RESTORE PROMPTLAB_ROW_REMIND
build/promptlab-test: $(PROMPTLAB_SRC) promptlab.h hudrow.h discovery.h fakexbox.h xboxpins_test.h | build
	$(CXX) $(FLAGS) $(PROMPTLAB_SRC) -o $@
.PHONY: promptlab-test
promptlab-test: build/promptlab-test
	./build/promptlab-test
	python3 -B mutants.py --sources "$(PROMPTLAB_SRC)" --prefix build/mutant-promptlab- $(PROMPTLAB_MUTANTS) && echo KILLED $(words $(PROMPTLAB_MUTANTS)) promptlab mutants
test: promptlab-test

# The native-UI lab verb (uiprobe.h; lab only): the parser, the text conversion, the pins, the operation-guide resource image,
# the readers, the timer's life against a fake TimerHUD, the tracker set's element check, the bit diff and the scan.
UIPROBE_SRC = uiprobe_test.cpp uiprobe.cpp ui_native.cpp discovery.cpp ../core/core.cpp
UIPROBE_MUTANTS = UIPROBE_GATE UIPROBE_PINS UIPROBE_TEXT UIPROBE_REFCOUNT UIPROBE_TEXTLEN UIPROBE_LISTED UIPROBE_WORLD UIPROBE_TRACKER_VTABLE UIPROBE_DS_CHECK UIPROBE_NODES UIPROBE_DIFF UIPROBE_SCAN_ALIGN UIPROBE_CANVAS UIPROBE_STOCK UIPROBE_HUDCYCLE UIPROBE_HUDREMOVE UIPROBE_BRIDGE_RESTORE UIPROBE_DIALOG_RESTORE UIPROBE_LOCK_END UIPROBE_FADE UIPROBE_FIELDDIFF UIPROBE_FADERATE UIPROBE_CLONE_REMOVE UIPROBE_CONTROL UIPROBE_TIMER_HOLD UINATIVE_ABSENT_CHECKED
build/uiprobe-test: $(UIPROBE_SRC) uiprobe.h ui_native.h discovery.h localplayer.h gamelayout.h fakexbox.h xboxpins_test.h | build
	$(CXX) $(FLAGS) $(UIPROBE_SRC) -o $@
.PHONY: uiprobe-test
uiprobe-test: build/uiprobe-test
	./build/uiprobe-test
	python3 -B mutants.py --sources "$(UIPROBE_SRC)" --prefix build/mutant-uiprobe- $(UIPROBE_MUTANTS) && echo KILLED $(words $(UIPROBE_MUTANTS)) uiprobe mutants
test: uiprobe-test
# The decision dialogs (storydialog.h): the open/queue/answer/close core and the controls hold with a fake port.
# The game's UI calls the player build uses (ui_native.h): its pins, the HUD readers (draw roots, the text in our own layer, a
# text resource by its style) on fake memory.
UI_NATIVE_SRC = ui_native_test.cpp ui_native.cpp discovery.cpp ../core/core.cpp
UI_NATIVE_MUTANTS = UINATIVE_PIN_BYTES UINATIVE_STYLE_ANY UINATIVE_TEXT_ROOT UINATIVE_LISTED UINATIVE_TRACKER_STALE UINATIVE_TRACKER_WIDE UINATIVE_TRACKER_ANY UINATIVE_ABSENT_CHECKED UINATIVE_LAYER_SWAP UINATIVE_BUILD_ANY UINATIVE_XBOX_PINS_ANY
build/ui-native-test: $(UI_NATIVE_SRC) ui_native.h discovery.h localplayer.h gamelayout.h ../common/test_support.h xboxpins_test.h fakexbox.h codepins.h | build
	$(CXX) $(FLAGS) $(UI_NATIVE_SRC) -o $@
.PHONY: ui-native-test
ui-native-test: build/ui-native-test
	./build/ui-native-test
	python3 -B mutants.py --sources "$(UI_NATIVE_SRC)" --prefix build/mutant-ui-native- $(UI_NATIVE_MUTANTS) && echo KILLED $(words $(UI_NATIVE_MUTANTS)) ui_native mutants
test: ui-native-test

# The joiner's question dialog (joinerask.h): the words, the safe answer last, each button to its answer, later and timeout.
SRC += joinerask.cpp
JOINERASK_SRC = joinerask_test.cpp joinerask.cpp caseledger.cpp worldpost.cpp discovery.cpp storydialog.cpp dialog.cpp
JOINERASK_MUTANTS = JOINERASK_ROWS JOINERASK_IDLE_ROW JOINERASK_TWICE
build/joinerask-test: $(JOINERASK_SRC) joinerask.h caseledger.h storydialog.h | build
	$(CXX) $(FLAGS) $(JOINERASK_SRC) -o $@
.PHONY: joinerask-test
joinerask-test: build/joinerask-test
	./build/joinerask-test
	python3 -B mutants.py --sources "$(JOINERASK_SRC)" --prefix build/mutant-joinerask- $(JOINERASK_MUTANTS) && echo KILLED $(words $(JOINERASK_MUTANTS)) joinerask mutants
test: joinerask-test

STORYDIALOG_SRC = storydialog_test.cpp storydialog.cpp dialog.cpp discovery.cpp
STORYDIALOG_MUTANTS = STORYDIALOG_WORDS STORYDIALOG_ENV STORYDIALOG_MENU STORYDIALOG_RESTORE STORYDIALOG_ROW STORYDIALOG_INTERRUPT STORYDIALOG_LATER STORYDIALOG_STALE STORYDIALOG_TIMEOUT STORYDIALOG_RETITLE STORYDIALOG_PRIORITY STORYDIALOG_NO_HOLD
build/storydialog-test: $(STORYDIALOG_SRC) storydialog.h dialog.h | build
	$(CXX) $(FLAGS) $(STORYDIALOG_SRC) -o $@
.PHONY: storydialog-test storydialog-windows-test
storydialog-test: build/storydialog-test
	./build/storydialog-test
	python3 -B mutants.py --sources "$(STORYDIALOG_SRC)" --prefix build/mutant-storydialog- $(STORYDIALOG_MUTANTS) && echo KILLED $(words $(STORYDIALOG_MUTANTS)) storydialog mutants
storydialog-windows-test: | build
	$(MINGW) $(WINFLAGS) -c storydialog_native.cpp -o build/storydialog_native.win.o
test: storydialog-test

# The group story display (hudtext.h, storypanel.h): the HUD text layer against a recording backend (layout, escaping, diffing,
# rebuild on a new canvas) and the rows of the order strip and the group panel from the golden group story states.
HUDTEXT_SRC = hudtext_test.cpp hudtext.cpp
HUDTEXT_MUTANTS = HUDTEXT_PLACED HUDTEXT_ROWPOS HUDTEXT_ESCAPE HUDTEXT_CUT HUDTEXT_REBUILD HUDTEXT_GONE HUDTEXT_HIDE HUDTEXT_CAP HUDTEXT_DIFF HUDTEXT_ORDER HUDTEXT_ALIGN
build/hudtext-test: $(HUDTEXT_SRC) hudtext.h ui_native.h discovery.h | build
	$(CXX) $(FLAGS) $(HUDTEXT_SRC) -o $@
.PHONY: hudtext-test
hudtext-test: build/hudtext-test
	./build/hudtext-test
	python3 -B mutants.py --sources "$(HUDTEXT_SRC)" --prefix build/mutant-hudtext- $(HUDTEXT_MUTANTS) && echo KILLED $(words $(HUDTEXT_MUTANTS)) hudtext mutants
test: hudtext-test
STORYPANEL_SRC = storypanel_test.cpp storypanel.cpp hudtext.cpp
STORYPANEL_MUTANTS = STORYPANEL_ROOMY STORYPANEL_SINGLE STORYPANEL_TITLE STORYPANEL_FACTS STORYPANEL_COUNTDOWN STORYPANEL_YOU STORYPANEL_PICKUP STORYPANEL_BY_ITSELF STORYPANEL_PICK_UP_UNSAID STORYPANEL_TRACKER STORYPANEL_ORDER STORYPANEL_OPTIONS STORYPANEL_STRIP_HELD STORYPANEL_PAUSE STORYPANEL_QUESTION STORYPANEL_PERMIT HUDTEXT_ESCAPE
build/storypanel-test: $(STORYPANEL_SRC) storypanel.h hudtext.h ui_native.h ../world/json.h ../world/testdata/storystate/shared_order_each.json | build
	$(CXX) $(FLAGS) $(STORYPANEL_SRC) -o $@
.PHONY: storypanel-test
storypanel-test: build/storypanel-test
	./build/storypanel-test
	python3 -B mutants.py --sources "$(STORYPANEL_SRC)" --prefix build/mutant-storypanel- $(STORYPANEL_MUTANTS) && echo KILLED $(words $(STORYPANEL_MUTANTS)) storypanel mutants
test: storypanel-test

# The two cards of the story display (storycards.h): the hand-in card and the cutscene vote card from the golden states.
STORYCARDS_SRC = storycards_test.cpp storycards.cpp storypanel.cpp hudtext.cpp
STORYCARDS_MUTANTS = STORYCARDS_PARTIAL STORYCARDS_EARLY_WORD STORYCARDS_BOX STORYCARDS_ELSEWHERE STORYCARDS_PICK_UP STORYCARDS_EVERY_PAGE STORYCARDS_ALONE STORYCARDS_FRIENDS STORYCARDS_RULE STORYCARDS_NEEDED STORYCARDS_DECIDED STORYCARDS_SHOWN STORYCARDS_SWITCH STORYCARDS_EVENT STORYCARDS_ORDER HUDTEXT_ESCAPE
build/storycards-test: $(STORYCARDS_SRC) storycards.h storypanel.h hudtext.h ui_native.h ../world/json.h ../world/testdata/storystate/terminal_ask.json ../world/testdata/storystate/live_terminal_ask.json | build
	$(CXX) $(FLAGS) $(STORYCARDS_SRC) -o $@
.PHONY: storycards-test
storycards-test: build/storycards-test
	./build/storycards-test
	python3 -B mutants.py --sources "$(STORYCARDS_SRC)" --prefix build/mutant-storycards- $(STORYCARDS_MUTANTS) && echo KILLED $(words $(STORYCARDS_MUTANTS)) storycards mutants
test: storycards-test

HANDPROMPT_SRC = handprompt_test.cpp handprompt.cpp ../common/ownkeys.cpp hudrow.cpp handover.cpp nametag.cpp carry_visual.cpp discovery.cpp ../core/core.cpp config.cpp $(CODEPATCH_LIB)
HANDPROMPT_MUTANTS = HANDPROMPT_INPUT HANDPROMPT_OWNER HANDPROMPT_HEADING HANDPROMPT_STOP HANDPROMPT_WORLD HANDPROMPT_REMIND HANDPROMPT_SOURCE HANDPROMPT_PAIR HANDPROMPT_ATOMIC HANDPROMPT_PRIORITY HANDPROMPT_WAIT HANDPROMPT_CONFIG
HANDPROMPT_MUTANTS += HANDPROMPT_COUNT
HANDPROMPT_MUTANTS += HANDPROMPT_COUNT_BOUND HANDPROMPT_INPUT_TYPE
HANDPROMPT_MUTANTS += CODEPATCH_NO_ROLLBACK HANDPROMPT_QWERTY HANDPROMPT_ACTION_VTABLE
build/handprompt-test: $(HANDPROMPT_SRC) handprompt.h hudrow.h fakexbox.h codepatch.h codepatch_fake.h handover.h config.h cargo.h carry_visual.h nametag.h discovery.h ../world/json.h | build
	$(CXX) $(FLAGS) $(HANDPROMPT_SRC) -o $@
.PHONY: handprompt-test handover-test
handprompt-test: build/handprompt-test
	./build/handprompt-test
	python3 -B mutants.py --sources "$(HANDPROMPT_SRC)" --prefix build/mutant-handprompt- $(HANDPROMPT_MUTANTS) && echo KILLED $(words $(HANDPROMPT_MUTANTS)) handprompt mutants
handover-test: build/handover-test
	./build/handover-test
	python3 -B mutants.py --sources "$(HANDOVER_SRC)" --prefix build/mutant-handover- $(HANDOVER_MUTANTS)
test: handprompt-test

# The BT lab probe (btprobe.h; lab only): the near list, the AI sleep chain, the pause pins, placement and its undo, the hold,
# the pose table and the copy on fake memory, one mutant per protection.
BTPROBE_SRC = btprobe_test.cpp btprobe.cpp spawnreg.cpp bts.cpp enemyanim.cpp actor_layout.cpp mule_goal.cpp mstate.cpp posehook.cpp discovery.cpp ../core/core.cpp
BTPROBE_MUTANTS = BTPROBE_GATE BTPROBE_NEAR BTPROBE_AI_CLASS BTPROBE_AGREE BTPROBE_OWNER BTPROBE_PINS BTPROBE_UNDO BTPROBE_RANGE BTPROBE_STALE BTPROBE_BEND BTPROBE_COPY_COUNT BTPROBE_COPY_JOINTS BTPROBE_PIN_STEAM_BYTES
build/btprobe-test: $(BTPROBE_SRC) btprobe.h bossapi.h bts.h actor_layout.h mule_goal.h mstate.h posehook.h enemyanim.h moverclamp.h discovery.h | build
	$(CXX) $(FLAGS) $(BTPROBE_SRC) -o $@
.PHONY: btprobe-test
btprobe-test: build/btprobe-test
	./build/btprobe-test
	python3 -B mutants.py --sources "$(BTPROBE_SRC)" --prefix build/mutant-btprobe- $(BTPROBE_MUTANTS) && echo KILLED $(words $(BTPROBE_MUTANTS)) btprobe mutants
test: btprobe-test

ORDERHIDE_SRC = orderhide_test.cpp orderhide.cpp orders.cpp discovery.cpp groupevents.cpp $(CODEPATCH_LIB)
ORDERHIDE_MUTANTS = ORDERHIDE_MAIN ORDERHIDE_ECHO ORDERHIDE_STALE ORDERHIDE_RETRY ORDERHIDE_SOLO ORDERHIDE_SOLO_SAY ORDERFLAGS_LATEST
build/orderhide-test: $(ORDERHIDE_SRC) orderhide.h orders.h groupevents.h ../world/orderflags.h | build
	$(CXX) $(FLAGS) -pthread $(ORDERHIDE_SRC) -o $@
.PHONY: orderhide-test
orderhide-test: build/orderhide-test
	./build/orderhide-test
	python3 -B mutants.py --sources "$(ORDERHIDE_SRC)" --prefix build/mutant-orderhide- $(ORDERHIDE_MUTANTS)
test: orderhide-test

LOGINTICKET_SRC = loginticket_test.cpp loginticket.cpp
LOGINTICKET_MUTANTS = LOGINTICKET_UNREADABLE LOGINTICKET_UNKNOWN_OWN LOGINTICKET_STATE LOGINTICKET_HANDLE
build/loginticket-test: $(LOGINTICKET_SRC) loginticket.h gamelayout.h | build
	$(CXX) $(FLAGS) $(LOGINTICKET_SRC) -o $@
.PHONY: loginticket-test
loginticket-test: build/loginticket-test
	./build/loginticket-test
	python3 -B mutants.py --sources "$(LOGINTICKET_SRC)" --prefix build/mutant-loginticket- $(LOGINTICKET_MUTANTS)
test: loginticket-test

ORDERSTRIP_SRC = orderstrip_test.cpp orderstrip.cpp
ORDERSTRIP_MUTANTS = ORDERSTRIP_ENDED ORDERSTRIP_UNREAD ORDERSTRIP_BEFORE ORDERSTRIP_KEEP_FIRST ORDERSTRIP_NO_BLOCK
build/orderstrip-test: $(ORDERSTRIP_SRC) orderstrip.h | build
	$(CXX) $(FLAGS) $(ORDERSTRIP_SRC) -o $@
.PHONY: orderstrip-test
orderstrip-test: build/orderstrip-test
	./build/orderstrip-test
	python3 -B mutants.py --sources "$(ORDERSTRIP_SRC)" --prefix build/mutant-orderstrip- $(ORDERSTRIP_MUTANTS)
test: orderstrip-test

STORYMODE_SRC = storymode_test.cpp storycases.cpp groupevents.cpp
STORYMODE_MUTANTS = STORYMODE_LAUNCHER STORYMODE_SERVER
build/storymode-test: $(STORYMODE_SRC) storymode.h storycases.h ../world/storycases.h groupevents.h orders.h | build
	$(CXX) $(FLAGS) $(STORYMODE_SRC) -o $@
.PHONY: storymode-test
storymode-test: build/storymode-test
	./build/storymode-test
	python3 -B mutants.py --sources "$(STORYMODE_SRC)" --prefix build/mutant-storymode- $(STORYMODE_MUTANTS)
test: storymode-test

STORYSMALL_SRC = storysmall_test.cpp titleflow.cpp settingsmatch.cpp subrelay.cpp groupevents.cpp discovery.cpp $(CODEPATCH_LIB)
STORYSMALL_MUTANTS = LOGIN_LEFT_OFF TITLEFLOW_ENABLED TITLEFLOW_SKIP_STATE0 TITLEFLOW_SKIP_ANY_NEXT TITLEFLOW_SKIP_DIALOG TITLEFLOW_SPLASH_SLOT TITLEFLOW_SPLASH_PIN TITLEFLOW_GATE_OWN TITLEFLOW_GATE_OFF TITLEFLOW_GATE_WORLD TITLEFLOW_GATE_HOLD TITLEFLOW_GATE_NEWGAME TITLEFLOW_GATE_SLOT TITLEFLOW_FOREIGN TITLEFLOW_STALE_AGE TITLEFLOW_STALE_NONCE TITLEFLOW_NONLEADER TITLEFLOW_IN_WORLD TITLEFLOW_IDEMPOTENT TITLEFLOW_READY_REQ TITLEFLOW_CANCEL_STALE TITLEFLOW_EPOCH TITLEFLOW_NEWGAME_PIN TITLEFLOW_OBSERVE TITLEFLOW_NEWGAME_OBSERVE TITLEFLOW_NEWGAME_FLOW TITLEFLOW_NEWGAME_LOCK TITLEFLOW_NG_RELEASE TITLEFLOW_NG_OPTIN TITLEFLOW_NG_NO_AUTO TITLEFLOW_NG_PHASE TITLEFLOW_NG_READY TITLEFLOW_NG_NONCE TITLEFLOW_NG_DUPLICATE TITLEFLOW_NG_DIFFICULTY TITLEFLOW_NG_STALE TITLEFLOW_NG_PANEL TITLEFLOW_NG_TITLE_STATE TITLEFLOW_NG_START_IDLE TITLEFLOW_NG_STALE_LOCK TITLEFLOW_NG_DIFF_MATCH TITLEFLOW_NG_INPUT_LOCK TITLEFLOW_NG_PROOF TITLEFLOW_NG_LAB_PROOF TITLEFLOW_NG_LAB_ONCE TITLEFLOW_OWNER_STICKY TITLEFLOW_AUTO_NONLEADER TITLEFLOW_HOST_LOAD_SILENT TITLEFLOW_OFFTITLE_SILENT TITLEFLOW_LOAD_TWICE TITLEFLOW_HOST_NEWGAME_SILENT TITLEFLOW_NEWGAME_ANY_LOAD TITLEFLOW_NEWGAME_HOLD_FOREVER TITLEFLOW_PASS_UNRECORDED TITLEFLOW_NEWGAME_WAITS_WORLD SETTINGSMATCH_SAME SETTINGSMATCH_RENEW SUBRELAY_LOCAL SUBRELAY_REPEAT SUBRELAY_STALE SUBRELAY_LOCAL_LATE SUBRELAY_EXPIRE SUBRELAY_OWN_TALK SUBRELAY_LEAVE SUBRELAY_FAR SUBRELAY_HEARD
build/storysmall-test: $(STORYSMALL_SRC) discovery.h codepatch.h codepatch_fake.h codepins.h titleflow.h settingsmatch.h subrelay.h groupevents.h ui.h ../world/orderflags.h ../common/hash.h | build
	$(CXX) $(FLAGS) -pthread $(STORYSMALL_SRC) -o $@
.PHONY: storysmall-test
storysmall-test: build/storysmall-test
	./build/storysmall-test
	python3 -B mutants.py --sources "$(STORYSMALL_SRC)" --prefix build/mutant-storysmall- $(STORYSMALL_MUTANTS)
test: storysmall-test

# The Sam damage detour's pure side and hostile mode's damage rules (samdamage.h, hostiledmg.h, detour.h).
SAMDAMAGE_SRC = samdamage_test.cpp samdamage.cpp detour.cpp hostiledmg.cpp codepatch.cpp hotload.cpp
SAMDAMAGE_MUTANTS = DETOUR_IGNORE_BUILD DETOUR_LATE HOSTILEDMG_CAP HOSTILEDMG_BUDGET HOSTILEDMG_REPLAY_KEPT HOSTILEDMG_OFF HOSTILEDMG_SAFE_ZONE HOSTILEDMG_LEVEL HOSTILEDMG_CONSENT HOSTILEDMG_SETTINGS HOSTILEDMG_NO_AMOUNT HOSTILEDMG_ROUND_BLOOD HOSTILEDMG_BLOOD_FLOOR
build/samdamage-test: $(SAMDAMAGE_SRC) samdamage.h hostiledmg.h detour.h codepatch.h codepatch_fake.h | build
	$(CXX) $(FLAGS) $(SAMDAMAGE_SRC) -o $@
samdamage-test: build/samdamage-test
	./build/samdamage-test
	python3 -B mutants.py --sources "$(SAMDAMAGE_SRC)" --prefix build/mutant-samdamage- $(SAMDAMAGE_MUTANTS) && echo KILLED $(words $(SAMDAMAGE_MUTANTS)) Sam damage mutants
.PHONY: samdamage-test
test: samdamage-test

# The aim at other players' bodies (shotaim.h): the rule, its gate and the camera's forward.
SHOTHIT_SRC = shothit_test.cpp shothit.cpp hostiledmg.cpp
SHOTHIT_MUTANTS = SHOTHIT_BASE SHOTHIT_MUZZLE SHOTHIT_BESIDE SHOTHIT_WALL
build/shothit-test: $(SHOTHIT_SRC) shothit.h hostiledmg.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(SHOTHIT_SRC) -o $@
shothit-test: build/shothit-test
	./build/shothit-test
	python3 -B mutants.py --sources "$(SHOTHIT_SRC)" --prefix build/mutant-shothit- $(SHOTHIT_MUTANTS) && echo KILLED $(words $(SHOTHIT_MUTANTS)) shot hit mutants
.PHONY: shothit-test
test: shothit-test
SHOTAIM_SRC = shotaim_test.cpp shotaim.cpp hostiledmg.cpp
SHOTAIM_MUTANTS = SHOTAIM_ONLY_TURNED SHOTAIM_ALWAYS SHOTAIM_FIRST SHOTAIM_NOT_RAY SHOTAIM_NEARER SHOTAIM_ANGLE SHOTAIM_MUZZLE
build/shotaim-test: $(SHOTAIM_SRC) shotaim.h hostiledmg.h | build
	$(CXX) $(FLAGS) $(SHOTAIM_SRC) -o $@
shotaim-test: build/shotaim-test
	./build/shotaim-test
	python3 -B mutants.py --sources "$(SHOTAIM_SRC)" --prefix build/mutant-shotaim- $(SHOTAIM_MUTANTS) && echo KILLED $(words $(SHOTAIM_MUTANTS)) shot aim mutants
.PHONY: shotaim-test
test: shotaim-test

# Shots in group play, the game side's pure part (shotsync.h) on a fake game.
SHOTSYNC_SRC = shotsync_test.cpp shotsync.cpp shotaim.cpp shotrules.cpp samdamage.cpp detour.cpp hostiledmg.cpp codepatch.cpp hotload.cpp
SHOTSYNC_MUTANTS = SHOTSYNC_OWNER SHOTSYNC_OWNER_ADDRESS SHOTSYNC_REFS SHOTSYNC_ATTACK_LISTED SHOTSYNC_CATEGORY SHOTSYNC_ATTACK_ZERO SHOTSYNC_SAM_REPLAY SHOTSYNC_UNREAD SHOTSYNC_AIM_STALE SHOTSYNC_AIM_UNWRITTEN SHOTSYNC_XBOX_SYSTEM
build/shotsync-test: $(SHOTSYNC_SRC) shotsync.h shotrules.h samdamage.h hostiledmg.h detour.h buildsel.h | build
	$(CXX) $(FLAGS) $(SHOTSYNC_SRC) -o $@
shotsync-test: build/shotsync-test
	./build/shotsync-test
	python3 -B mutants.py --sources "$(SHOTSYNC_SRC)" --prefix build/mutant-shotsync- $(SHOTSYNC_MUTANTS) && echo KILLED $(words $(SHOTSYNC_MUTANTS)) shot sync mutants
.PHONY: shotsync-test
test: shotsync-test

# Sound and voice from other players' bodies, the pure rules (soundrules.h): the payload and its strict decoder, the event lists, the
# ownership classes, places, the send bucket and repeat suppressor, the receive verdict, the fair queue, the playing tracker, the pool.
SOUNDRULES_SRC = soundrules_test.cpp soundrules.cpp
SOUNDRULES_MUTANTS = SOUNDRULES_DECODE_BARE_EVENT SOUNDRULES_DECODE_VERSION SOUNDRULES_DECODE_RESERVED SOUNDRULES_DECODE_VALID SOUNDRULES_DECODE_LENGTH SOUNDRULES_DENY SOUNDRULES_BB SOUNDRULES_EMITTER SOUNDRULES_PLACE_CLAMP SOUNDRULES_RATE SOUNDRULES_REPEAT SOUNDRULES_GATE SOUNDRULES_FAR SOUNDRULES_LATE SOUNDRULES_ALLOW SOUNDRULES_VOICE_GATE SOUNDRULES_TALK_OWNER SOUNDRULES_SOURCES SOUNDRULES_QUEUE_CAP SOUNDRULES_FAIR SOUNDRULES_PLAYING_CAP SOUNDRULES_STOP_AFTER SOUNDRULES_VOICE_DEDUPE
build/soundrules-test: $(SOUNDRULES_SRC) soundrules.h ../core/broadcast.h | build
	$(CXX) $(FLAGS) $(SOUNDRULES_SRC) -o $@
soundrules-test: build/soundrules-test
	./build/soundrules-test
	python3 -B mutants.py --sources "$(SOUNDRULES_SRC)" --prefix build/mutant-soundrules- $(SOUNDRULES_MUTANTS) && echo KILLED $(words $(SOUNDRULES_MUTANTS)) sound rule mutants
.PHONY: soundrules-test
test: soundrules-test

# Sound and voice, the game side's pure parts over a fake byte map (the hooks are Windows-only): the ring, RTTI and pose reads, the owner chain, the talk and sentence reads, capture and receive.
SOUNDSYNC_SRC = soundsync_test.cpp soundsync.cpp soundrules.cpp
SOUNDSYNC_MUTANTS = SOUNDSYNC_RING_LAP SOUNDSYNC_RTTI_SHAPE SOUNDSYNC_JOINT_FAR SOUNDSYNC_ROOT_TORN SOUNDSYNC_OWNER_CHAIN SOUNDSYNC_SENTENCE_TYPE SOUNDSYNC_FAR_OFF SOUNDSYNC_NO_PID SOUNDSYNC_SEND_GATE SOUNDSYNC_LEARN SOUNDSYNC_VOICE_RATE SOUNDSYNC_SOURCE_RATE SOUNDSYNC_RECV_GATE_STOP SOUNDSYNC_VOICE_DEDUPE SOUNDSYNC_GONE_POOL SOUNDSYNC_POOL_ECHO SOUNDSYNC_REPLAY_GUARD
build/soundsync-test: $(SOUNDSYNC_SRC) soundsync.h soundrules.h detour.h | build
	$(CXX) $(FLAGS) $(SOUNDSYNC_SRC) -o $@
soundsync-test: build/soundsync-test
	./build/soundsync-test
	python3 -B mutants.py --sources "$(SOUNDSYNC_SRC)" --prefix build/mutant-soundsync- $(SOUNDSYNC_MUTANTS) && echo KILLED $(words $(SOUNDSYNC_MUTANTS)) sound sync mutants
.PHONY: soundsync-test
test: soundsync-test

# The life of a character body on another player (charbody.h, entityspawn.h): load clock, validation, collision, placement,
# teardown in every state, the ladder, the world change and the fall back to the Sam body.
CHARBODY_SRC = charbody_test.cpp charbody.cpp ../common/characters.cpp
CHARBODY_MUTANTS = CHARBODY_NO_VALIDATE CHARBODY_COLLISION_ON CHARBODY_LEAK_ON_REMOVE CHARBODY_DOUBLE_RELEASE CHARBODY_TIMEOUT_COUNTS_PAUSE CHARBODY_NO_FALLBACK CHARPOSE_DETACH_SKIPPED CHARBODY_REFUSAL_SESSION CHARBODY_FOLLOW_HIDDEN CHARBODY_FOLLOW_DEAD
build/charbody-test: $(CHARBODY_SRC) charbody.h entityspawn.h character_rules.h ../common/characters.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(CHARBODY_SRC) -o $@
charbody-test: build/charbody-test
	./build/charbody-test
	python3 -B mutants.py --sources "$(CHARBODY_SRC)" --prefix build/mutant-charbody- $(CHARBODY_MUTANTS) && echo KILLED $(words $(CHARBODY_MUTANTS)) charbody mutants
.PHONY: charbody-test
test: charbody-test

# Which character each player is drawn as (character_rules.h, docs/design/character-choice.md): own pick, receiver
# decision, debounce, budget with hysteresis and hold, retry ladder.
CHARACTER_RULES_SRC = character_rules_test.cpp ../common/characters.cpp
CHARACTER_RULES_MUTANTS = CHAR_OWN_RULE_IGNORED CHAR_NOT_OFFERED_SHOWN CHAR_RULE_IGNORED CHAR_FIRST_ID_WAITS CHAR_DEBOUNCE_OFF CHAR_BUDGET_FLAP CHAR_NO_HOLD CHAR_TIE_RANDOM CHAR_BODIES_OFF CHAR_KINDS_OFF CHAR_RETRY_UNBOUNDED
build/character-rules-test: $(CHARACTER_RULES_SRC) character_rules.h ../common/characters.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(CHARACTER_RULES_SRC) -o $@
character-rules-test: build/character-rules-test
	./build/character-rules-test
	python3 -B mutants.py --sources "$(CHARACTER_RULES_SRC)" --prefix build/mutant-character-rules- $(CHARACTER_RULES_MUTANTS) && echo KILLED $(words $(CHARACTER_RULES_MUTANTS)) character rules mutants
.PHONY: character-rules-test
test: character-rules-test

# Who is drawn as which character on this game (charplan.h driving charbody.h, docs/design/character-choice.md stage 5): the
# budget with 20 fake players (and the log saying which limit left a player as Sam), a cutscene, show_characters, the server rule on
# the receiver, the retry ladder and the load clock.
CHARPLAN_SRC = charplan_test.cpp charplan.cpp charbody.cpp ../common/characters.cpp
CHARPLAN_MUTANTS = CHARACTERS_MENU_TAKES_BODIES CHARACTERS_BUDGET_OFF CHARACTERS_KINDS_OFF CHARACTERS_CUTSCENE_KEEPS_BODY CHARACTERS_RETRY_NEVER CHARACTERS_SHOW_OFF_IGNORED CHARACTERS_RULE_ON_RECEIVER_IGNORED CHARPLAN_LIMIT_UNSAID
build/charplan-test: $(CHARPLAN_SRC) charplan.h charbody.h entityspawn.h character_rules.h ../common/characters.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(CHARPLAN_SRC) -o $@
charplan-test: build/charplan-test
	./build/charplan-test
	python3 -B mutants.py --sources "$(CHARPLAN_SRC)" --prefix build/mutant-charplan- $(CHARPLAN_MUTANTS) && echo KILLED $(words $(CHARPLAN_MUTANTS)) charplan mutants
.PHONY: charplan-test
test: charplan-test
# The self view's rules (selfview.h, docs/design/character-choice.md stage 9): who gets a self body, Sam in a load, the private
# room, a cutscene, the clothes change and when the game hides him, the hold, the body's readiness, the mask's order and repair,
# the throw guard.
SELFVIEW_SRC = selfview_test.cpp selfview.cpp ../common/characters.cpp
SELFVIEW_MUTANTS = SELFVIEW_MENU_ANY SELFVIEW_EVENT_FORGETS SELFVIEW_SAM_GETS_BODY SELFVIEW_LOAD_SHOWS SELFVIEW_ROOM_SHOWS SELFVIEW_CUTSCENE_SHOWS SELFVIEW_SCENE_SHOWS SELFVIEW_TERMINAL_IS_SCENE SELFVIEW_UNKNOWN_OPEN SELFVIEW_CLOTHES_SHOWS SELFVIEW_NO_HOLD SELFVIEW_TRIP_NEVER_SESSION SELFVIEW_READY_UNPOSED SELFVIEW_MASK_BEFORE_BODY SELFVIEW_NO_REPAIR SELFTHROW_NO_SHAKE SELFTHROW_NO_DRAG SELFTHROW_NO_LIFT SELFTHROW_ONE_WINDOW SELFTHROW_JUDGES_EXCLUDED SELFVIEW_CAMERA_NEVER_NEAR SELFVIEW_CAMERA_NO_HYSTERESIS SELFVIEW_FRAME_NEVER SELFVIEW_FRAME_UNARMED SELFVIEW_FRAME_PAUSED SELFVIEW_FRAME_OLD_WORLD SELFVIEW_FRAME_STALE
build/selfview-test: $(SELFVIEW_SRC) selfview.h discovery.h ../common/characters.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(SELFVIEW_SRC) -o $@
selfview-test: build/selfview-test
	./build/selfview-test
	python3 -B mutants.py --sources "$(SELFVIEW_SRC)" --prefix build/mutant-selfview- $(SELFVIEW_MUTANTS) && echo KILLED $(words $(SELFVIEW_MUTANTS)) selfview mutants
.PHONY: selfview-test
test: selfview-test
# The figure of the cargo menu (menufigure.h): the scene as read, when the figure stands, hiding its parts and giving them back.
MENUFIGURE_SRC = menufigure_test.cpp menufigure.cpp discovery.cpp
MENUFIGURE_MUTANTS = MENUFIGURE_PREVIEW MENUFIGURE_ASLEEP MENUFIGURE_OTHER_MODEL MENUFIGURE_NOT_BACK
build/menufigure-test: $(MENUFIGURE_SRC) menufigure.h charlooks.h gamelayout.h discovery.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(MENUFIGURE_SRC) -o $@
menufigure-test: build/menufigure-test
	./build/menufigure-test
	python3 -B mutants.py --sources "$(MENUFIGURE_SRC)" --prefix build/mutant-menufigure- $(MENUFIGURE_MUTANTS) && echo KILLED $(words $(MENUFIGURE_MUTANTS)) menufigure mutants
.PHONY: menufigure-test
test: menufigure-test
# Another player's character between the ticks (glide.h): even steps in every frame at 24 to 144 frames a second, a teleport shown at
# once, nothing guessed past the newest place, a delay that never stops or turns back the time shown, a turn that stays a rotation.
GLIDE_MUTANTS = GLIDE_STEPS GLIDE_FLIES GLIDE_DELAY_LEAPS
build/glide-test: glide_test.cpp glide.h puppet.h ../common/test_support.h | build
	$(CXX) $(FLAGS) glide_test.cpp -o $@
glide-test: build/glide-test
	./build/glide-test
	python3 -B mutants.py --sources "glide_test.cpp" --prefix build/mutant-glide- $(GLIDE_MUTANTS) && echo KILLED $(words $(GLIDE_MUTANTS)) glide mutants
.PHONY: glide-test
test: glide-test
# A rider in the seat of the vehicle drawn here (rideseat.h): a seat along the vehicle's own axes on a slope, a driver's seat from his
# own sample, one frame ahead, a passenger's seat found along the vehicle's path (between frames too), nobody matched far off.
RIDESEAT_MUTANTS = RIDESEAT_NO_AHEAD RIDESEAT_LAST_STEP RIDESEAT_FRAMES_ONLY RIDESEAT_ANY_DISTANCE RIDESEAT_ANY_HEIGHT RIDESEAT_NO_LOCK RIDESEAT_NO_JUMP RIDESEAT_ENTITY_POSE
build/rideseat-test: rideseat_test.cpp rideseat.cpp rideseat.h puppet.h ../common/test_support.h | build
	$(CXX) $(FLAGS) rideseat_test.cpp rideseat.cpp -o $@
rideseat-test: build/rideseat-test
	./build/rideseat-test
	python3 -B mutants.py --sources "rideseat_test.cpp rideseat.cpp" --prefix build/mutant-rideseat- $(RIDESEAT_MUTANTS) && echo KILLED $(words $(RIDESEAT_MUTANTS)) rideseat mutants
.PHONY: rideseat-test
test: rideseat-test

# The character pick on the wire (charwire.h, docs/design/character-choice.md section 3.2): the event first in the Gear blob.
SRC += charwire.cpp
CHARWIRE_SRC = charwire_test.cpp packlook.cpp charlooks.cpp charwire.cpp ../common/characters.cpp gear.cpp looks.cpp held.cpp gearlook.cpp puppet.cpp pose.cpp discovery.cpp ../core/core.cpp
CHARWIRE_MUTANTS = CHARWIRE_MARK_COLLIDES CHARWIRE_VERSION_ANY CHARWIRE_ID_RANGE
build/charwire-test: $(CHARWIRE_SRC) charwire.h gear.h looks.h held.h gearlook.h ../common/characters.h ../common/test_support.h | build
	$(CXX) $(FLAGS) $(CHARWIRE_SRC) -o $@
charwire-test: build/charwire-test
	./build/charwire-test
	python3 -B mutants.py --sources "$(CHARWIRE_SRC)" --prefix build/mutant-charwire- $(CHARWIRE_MUTANTS) && echo KILLED $(words $(CHARWIRE_MUTANTS)) charwire mutants
.PHONY: charwire-test
test: charwire-test

# What each binary was really made of (tools/objcache.py --deps writes build/X.d beside build/X): an edited header makes every
# binary old that read it, whether or not its rule above names it.
DEPS := $(if $(OBJCACHE),$(wildcard build/*.d build/*/*.d))
$(DEPS): ;
# One without such a file tells nothing about its headers and is made again: once, or every time with OBJCACHE= (which writes none).
$(filter-out $(DEPS:.d=) build/mutant-%,$(wildcard build/*-test build/*.dll build/*.so build/*.exe build/*.o)): FORCE
-include $(DEPS)
