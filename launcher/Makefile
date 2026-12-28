CXX = x86_64-w64-mingw32-g++
# Compiler launcher (../tools/objcache.py): each source becomes a cached object, so a rebuild compiles only what changed
# and a mutant build (-DMUTANT_X, -DMOD_MUTANT_X) only the files that mention its macro. OBJCACHE= compiles directly.
OBJCACHE ?= python3 -B $(abspath ../tools/objcache.py)
export OBJCACHE
override CXX := $(strip $(OBJCACHE) $(if $(OBJCACHE),--deps) $(CXX))
# The host (Linux) tests through the launcher too.
HOSTCXX := $(strip $(OBJCACHE) $(if $(OBJCACHE),--deps) g++)
# MSYS2 ships the resource compiler as plain windres.
WINDRES ?= $(shell command -v x86_64-w64-mingw32-windres >/dev/null 2>&1 && echo x86_64-w64-mingw32-windres || echo windres)
FLAGS = -std=c++17 -O2 -Wall -Wextra -D_WIN32_WINNT=0x0602 -static-libgcc -static-libstdc++ -static -Wl,--no-insert-timestamp
# -static: MSYS2's toolchain otherwise links libwinpthread-1.dll dynamically and the binaries fail to start (0xC000007B).
# Players' keys: ../world/identity.* on the vendored Monocypher (../vendor/monocypher).
SRC = update.cpp publiclist.cpp jobs.cpp ../mod/jobs.cpp ../mod/raid.cpp ../mod/picks.cpp ../mod/route.cpp core.cpp group_features.cpp install.cpp strand.cpp owner.cpp saves.cpp testsaves.cpp ../mod/config.cpp ../redirect/path_map.cpp ../world/identity.cpp ../world/collection.cpp ../vendor/monocypher/monocypher.c ../vendor/monocypher/monocypher-ed25519.c
SRC += storysave.cpp advice.cpp ../common/characters.cpp ../common/ownkeys.cpp
SRC += playthroughs.cpp playflow.cpp groupflow.cpp ownthings.cpp onlinesave.cpp
SRC += whatsnew.cpp finishflow.cpp settings.cpp diagnose.cpp crashcard.cpp backups.cpp ../mod/comfort.cpp ../mod/flow.cpp ../mod/cargolabels.cpp
# The release version (tools/release.sh passes the tag): the About page and the VERSIONINFO resource.
VERSION ?= 0.1.0-dev
all: build/openstrand.exe build/net-fixture.exe
build:
	mkdir -p build
build/version.rc: FORCE | build
	python3 -B ../tools/versioninfo.py "$(VERSION)" openstrand.exe "OpenStrand launcher" $@
PORTMAP_SRC = portmap.cpp reach.cpp steamlink.cpp
OPTIONS_SRC = options_text.cpp owner_rules.cpp
VOICE_SRC = voice.cpp voice_client.cpp
# The drawn face: Dear ImGui as one unit, its window, and what it draws (face.h). face-shot: its screens as pictures, without Windows.
FACE_FLAGS = -std=c++17 -O2 -w -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 -DNOMINMAX
build/face_imgui.o: face_imgui.cpp $(wildcard ../vendor/imgui/*) | build
	$(CXX) $(FACE_FLAGS) -c face_imgui.cpp -o $@
build/face_win.o: face_win.cpp face_win.h face.h $(wildcard ../vendor/imgui/*.h) | build
	$(CXX) $(FACE_FLAGS) -c face_win.cpp -o $@
build/face_words.o: face_words.cpp face.h ../common/tongue.h | build
	$(CXX) $(FACE_FLAGS) -c face_words.cpp -o $@
../common/build/tongue_tables.inc: $(wildcard ../lang/*.tsv) ../tools/lang.py
	python3 -B ../tools/lang.py embed $@
build/tongue.o: ../common/tongue.cpp ../common/tongue.h ../common/build/tongue_tables.inc | build
	$(CXX) $(FACE_FLAGS) -c ../common/tongue.cpp -o $@
build/face.o: face.cpp face.h ../mod/widefonts.h ../mod/widelines.h ../common/tongue.h $(wildcard ../vendor/imgui/*.h) | build
	$(CXX) $(FACE_FLAGS) -c face.cpp -o $@
FACE_OBJ = build/face.o build/face_win.o build/face_imgui.o build/face_words.o build/tongue.o
build/face-shot: face_shot.cpp face.cpp face_words.cpp face.h startwatch.h ../mod/overlay_shot.h ../common/tongue.cpp ../common/build/tongue_tables.inc | build
	$(HOSTCXX) -std=c++17 -O2 -w face_shot.cpp face.cpp face_words.cpp ../common/tongue.cpp ../vendor/imgui/imgui.cpp ../vendor/imgui/imgui_draw.cpp ../vendor/imgui/imgui_tables.cpp ../vendor/imgui/imgui_widgets.cpp -o $@
build/openstrand.exe: $(FACE_OBJ) face_win.h face.h main.cpp padnav.cpp theme.cpp $(SRC) $(CHALLENGE_SRC) $(VOICE_SRC) $(PORTMAP_SRC) $(OPTIONS_SRC) options_text.h portmap.h reach.h steamlink.h steamlink_win.h portmap_win.h voice_wasapi_win.cpp challenges.h ../mod/route.h launcher.rc launcher.manifest assets/openstrand.ico ../docs/assets/openstrand-logo-white.png ../docs/assets/openstrand-logo-dark.png build/version.rc ../dist/diag.ps1 ../dist/diag-rules.json ../mod/build/identity.h | build
	$(WINDRES) launcher.rc -o build/launcher-res.o
	$(CXX) $(FLAGS) -DCOOP_VERSION='"$(VERSION)"' -municode -mwindows main.cpp padnav.cpp theme.cpp $(SRC) $(CHALLENGE_SRC) $(VOICE_SRC) $(PORTMAP_SRC) $(OPTIONS_SRC) voice_wasapi_win.cpp $(FACE_OBJ) build/launcher-res.o -o $@ -lwinmm -ld3d11 -ldxgi -ld3dcompiler_47 -ldwmapi -limm32 -lcomctl32 -lgdiplus -lcomdlg32 -lshell32 -lole32 -loleaut32 -luuid -lws2_32 -liphlpapi -lbcrypt -lwinhttp
build/core-test: core_test.cpp $(SRC) ../world/signatures.cpp ../world/signatures.h | build
	$(HOSTCXX) -std=c++17 -O2 -Wall -Wextra -Werror core_test.cpp $(SRC) ../world/signatures.cpp -o $@
# The install core shared with Setup (install.h), in fake folders.
build/install-test: install_test.cpp install.cpp install.h ../dist/sha256.h ../common/json.h ../common/fileio.h | build
	$(HOSTCXX) -std=c++17 -O2 -Wall -Wextra -Werror install_test.cpp install.cpp -o $@
build/invite-test: vendor/tests/coop_invite_test.c vendor/coop_invite.h | build
	cc -std=c99 -O1 -g -Wall -Wextra -Ivendor $< -o $@
build/saves-test: saves_test.cpp saves_vectors.h $(SRC) | build
	$(HOSTCXX) -std=c++17 -O2 -Wall -Wextra -Werror saves_test.cpp $(SRC) -o $@
build/testsaves-test: testsaves_test.cpp saves_vectors.h $(SRC) | build
	$(HOSTCXX) -std=c++17 -O2 -Wall -Wextra -Werror testsaves_test.cpp $(SRC) -o $@
# The Challenges tab without its window (challenges.h, ../docs/reference/features/route-challenges.md "Launcher
# integration"), with the mod's route core.
CHALLENGE_SRC = challenges.cpp
build/challenges-test: challenges_test.cpp challenges.h $(CHALLENGE_SRC) ../mod/route.h $(SRC) | build
	$(HOSTCXX) -std=c++17 -O2 -Wall -Wextra -Werror challenges_test.cpp $(CHALLENGE_SRC) $(SRC) ../world/signatures.cpp -o $@
challenges-test: build/challenges-test
	./build/challenges-test
	python3 -B ../mod/mutants.py --sources "challenges_test.cpp $(CHALLENGE_SRC) $(SRC) ../world/signatures.cpp" --prefix build/mutant-challenges- CHALLENGES_EDIT_POINTS CHALLENGES_SEND_FAILED CONFIG_ROUTE_DROPPED CHALLENGES_TEST_MARK && echo KILLED 4 launcher challenge mutants
.PHONY: challenges-test
# Job publishing credentials: opt-in host/join preparation, generated config and diagnostics, without a game.
JOBS_TEST_SRC = jobs_test.cpp $(SRC) ../world/signatures.cpp
build/jobs-test: $(JOBS_TEST_SRC) | build
	$(HOSTCXX) -std=c++17 -O2 -Wall -Wextra -Werror $(JOBS_TEST_SRC) -o $@
jobs-test: build/jobs-test
	./build/jobs-test
	python3 -B ../mod/mutants.py --sources "$(JOBS_TEST_SRC)" --prefix build/mutant-jobs- JOB_TOKEN_OPTIN JOB_TOKEN_FETCH_OPTIN JOB_TOKEN_SCOPE DIAG_JOB_TOKEN JOB_STRANDBOX_KEY_UNWRITTEN JOB_TOKEN_OPEN_HOST && echo KILLED 6 launcher jobs mutants
test: jobs-test
.PHONY: jobs-test
# Group play over real sockets: the launcher's server command line with the built server and stand-in players.
../world/build/openstrand-server: FORCE
	$(MAKE) -C ../world build/openstrand-server
../mod/build/coop-swarm: FORCE
	$(MAKE) -C ../mod build/coop-swarm
# The mod's wire identity (net_win.h shows it on About), generated by ../mod/build_id.py.
../mod/build/identity.h: FORCE
	$(MAKE) -C ../mod build/identity.h
FORCE:
# The tests that used to be one recipe of `test`: one target each, so tools/test_par.py runs them side by side. `test`
# itself has no recipe (tools/make_shard.py lists its prerequisites). Files they share are built by the rules above.
LAUNCHER_PARTS = launcher-core-test challenges-test launcher-testsaves-test launcher-group-test launcher-identity-test launcher-owner-test launcher-collections-test launcher-invite-test
launcher-core-test: build/core-test build/install-test build/saves-test
	python3 -B test_core.py
launcher-testsaves-test: build/testsaves-test
	python3 -B test_testsaves.py build/testsaves-test
launcher-group-test: build/core-test ../world/build/openstrand-server ../mod/build/coop-swarm
	python3 -B test_group.py build/core-test ../world/build/openstrand-server ../mod/build/coop-swarm
launcher-identity-test: build/core-test ../world/build/openstrand-server
	python3 -B test_identity.py build/core-test ../world/build/openstrand-server
launcher-owner-test: build/core-test ../world/build/openstrand-server
	python3 -B test_owner.py build/core-test ../world/build/openstrand-server
launcher-collections-test: build/core-test ../world/build/openstrand-server
	python3 -B test_collections.py build/core-test ../world/build/openstrand-server
launcher-invite-test: build/invite-test
	./build/invite-test 20000
# The mutants of core_test, the socket tests, the install core, saves, test saves and the invite header: one target per
# stage of test_mutants.py (STAGE as its argument; no argument runs every stage in order).
LAUNCHER_MUTANT_STAGES = core group identity owner collections install saves testsaves invite
LAUNCHER_MUTANT_PARTS = $(LAUNCHER_MUTANT_STAGES:%=launcher-mutants-%)
$(LAUNCHER_MUTANT_PARTS): launcher-mutants-%: ../world/build/openstrand-server ../mod/build/coop-swarm
	python3 -B test_mutants.py $*
launcher-mutants-test: $(LAUNCHER_MUTANT_PARTS)
test: $(LAUNCHER_PARTS) $(LAUNCHER_MUTANT_PARTS)
.PHONY: all test FORCE $(LAUNCHER_PARTS) $(LAUNCHER_MUTANT_PARTS) launcher-mutants-test

STORYSAVE_SRC = storysave_test.cpp $(SRC) ../world/front.cpp ../world/dashboard.cpp ../world/travel.cpp ../world/api.cpp ../world/link_events.cpp ../world/link.cpp ../world/world.cpp ../world/stats.cpp ../world/collections.cpp ../world/signatures.cpp
build/storysave-test: $(STORYSAVE_SRC) ../world/storysave.h ../world/front.h ../world/world.h saves_vectors.h | build
	$(HOSTCXX) -std=c++17 -O2 -Wall -Wextra -Werror -pthread $(STORYSAVE_SRC) -o $@
storysave-test: build/storysave-test
	./build/storysave-test
storysave-mutants:
	python3 -B ../mod/mutants.py --sources "$(STORYSAVE_SRC)" --prefix build/mutant-storysave- STORYCLIENT_HASH STORYCLIENT_CHANGED STORYCLIENT_CHECKPOINT STORYCLIENT_STALE STORYCLIENT_STABLE STORYCLIENT_INTERVAL STORYCLIENT_RETRY STORYCLIENT_RESUME STORYCLIENT_STYLE $(HOSTFINISH_TRANSFER_MUTANTS)
HOSTFINISH_TRANSFER_MUTANTS = HOSTFINISH_COVERAGE_BOUND HOSTFINISH_COVERED_KEEP HOSTFINISH_FORGET HOSTFINISH_COVERAGE HOSTFINISH_INSTANCE HOSTFINISH_EXACT_HASH HOSTFINISH_OLD HOSTFINISH_PLAYTHROUGH HOSTFINISH_READBACK HOSTFINISH_START_OWN HOSTFINISH_PUBLISHER HOSTFINISH_NEXT HOSTFINISH_TAKEN HOSTFINISH_DECLINE HOSTFINISH_INSTEAD_ANY HOSTFINISH_RECORD_UNCOVERED HOSTFINISH_PART HOSTFINISH_STAGED_HASH HOSTFINISH_SETTLE_COVERED HOSTFINISH_BLOCK HOSTFINISH_FORGET_LAUNCH HOSTFINISH_EPIC_USER
hostfinish-test: storysave-test
	python3 -B ../mod/mutants.py --sources "$(STORYSAVE_SRC)" --prefix build/mutant-hostfinish- $(HOSTFINISH_TRANSFER_MUTANTS)
.PHONY: hostfinish-test
GROUPFLOW_SRC = $(STORYSAVE_SRC:storysave_test.cpp=groupflow_test.cpp)
GROUPFLOW_MUTANTS = GROUPBOOK_WISH_ANY GROUPFLOW_TAKEN_BY GROUPFLOW_CASES_DROPPED GROUPFLOW_AWAY_ANY GROUPFLOW_AWAY_PROMISE GROUPFLOW_DECLINED GROUPFLOW_EMPTIED GROUPFLOW_EPOCH GROUPFLOW_FIRST GROUPFLOW_LOST GROUPFLOW_NEWEST GROUPFLOW_NOTED GROUPFLOW_OFFER GROUPFLOW_OWNER_SPLIT GROUPFLOW_REFUSED GROUPFLOW_RESTART GROUPFLOW_UNKNOWN GROUPFLOW_UNSIGNED
build/groupflow-test: $(GROUPFLOW_SRC) groupflow.h storysave.h ../world/groupstory.h ../world/groupstory_format.h ../world/front.h ../world/world.h saves_vectors.h | build
	$(HOSTCXX) -std=c++17 -O2 -Wall -Wextra -Werror -pthread $(GROUPFLOW_SRC) -o $@
groupflow-test: build/groupflow-test
	./build/groupflow-test
	python3 -B ../mod/mutants.py --sources "$(GROUPFLOW_SRC)" --prefix build/mutant-groupflow- $(GROUPFLOW_MUTANTS)
OWNTHINGS_SRC = $(STORYSAVE_SRC:storysave_test.cpp=ownthings_test.cpp)
OWNTHINGS_MUTANTS = OWNTHINGS_ANY_RECORD OWNTHINGS_OTHER_SERVER OWNTHINGS_REPLACED_TWICE OWNTHINGS_UNDO_KEPT OWNTHINGS_UNPLAYED
build/ownthings-test: $(OWNTHINGS_SRC) ownthings.h playthroughs.h ../world/groupstory_format.h saves_vectors.h | build
	$(HOSTCXX) -std=c++17 -O2 -Wall -Wextra -Werror -pthread $(OWNTHINGS_SRC) -o $@
ownthings-test: build/ownthings-test
	./build/ownthings-test
	python3 -B ../mod/mutants.py --sources "$(OWNTHINGS_SRC)" --prefix build/mutant-ownthings- $(OWNTHINGS_MUTANTS)
.PHONY: ownthings-test
test: ownthings-test
.PHONY: groupflow-test
test: groupflow-test
storysave-socket-test: build/storysave-test ../world/build/openstrand-server
	python3 -B test_storysave.py ../world/build/openstrand-server build/storysave-test
.PHONY: storysave-test storysave-mutants storysave-socket-test
test: storysave-test storysave-mutants storysave-socket-test

build/net-fixture.exe: net_fixture.cpp net_win.h adapters_win.h $(SRC) ../mod/build/identity.h | build
	$(CXX) $(FLAGS) net_fixture.cpp $(SRC) -o $@ -lws2_32 -liphlpapi -lbcrypt

# Proximity voice: pure codec, PTT/VAD, anti-aliased resampler, clock sync, bounded jitter/mixing,
# MinGW cross-compilation of the WASAPI adapter, mutants and real-socket loopback test against openstrand-server.
build/voice-test: voice_test.cpp voice.cpp voice.h voice_wire.h ../vendor/g711/g711.h | build
	$(HOSTCXX) -std=c++17 -O2 -Wall -Wextra -Werror voice_test.cpp voice.cpp -o $@
build/voice-client-test: voice_client_test.cpp $(VOICE_SRC) voice.h voice_wire.h voice_client.h ../vendor/g711/g711.h | build
	$(HOSTCXX) -std=c++17 -O2 -Wall -Wextra -Werror voice_client_test.cpp $(VOICE_SRC) -o $@
build/voice.o: voice.cpp voice.h voice_wire.h ../vendor/g711/g711.h | build
	$(CXX) $(FLAGS) -Werror -c voice.cpp -o $@
build/voice_client.o: voice_client.cpp voice_client.h voice.h voice_wire.h ../vendor/g711/g711.h | build
	$(CXX) $(FLAGS) -Werror -c voice_client.cpp -o $@
build/voice_wasapi_win.o: voice_wasapi_win.cpp voice_wasapi_win.h voice_client.h voice.h voice_wire.h | build
	$(CXX) $(FLAGS) -Werror -c voice_wasapi_win.cpp -o $@
voice-test: build/voice-test build/voice-client-test build/voice.o build/voice_client.o build/voice_wasapi_win.o ../world/build/openstrand-server
	./build/voice-test
	./build/voice-client-test
	python3 -B test_voice_client.py build/voice-client-test ../world/build/openstrand-server
	python3 -B ../mod/mutants.py --sources "voice_test.cpp voice.cpp" --prefix build/mutant-voice- VOICE_JITTER_STALE VOICE_JITTER_CAP VOICE_JITTER_REPLAY VOICE_MUTE VOICE_WIRE_LENGTH && echo KILLED 5 voice launcher mutants
	python3 -B ../mod/mutants.py --sources "voice_client_test.cpp voice_client.cpp voice.cpp" --prefix build/mutant-voice-client- VOICE_OPTIN VOICE_SERVER_OFF VOICE_SETTINGS_DEFAULT VOICE_ANTIALIAS VOICE_RESET_BACKLOG VOICE_CLIENT_SOURCE VOICE_CLIENT_TIMEOUT VOICE_VOLUME VOICE_RENDER_UNDERRUN && echo KILLED 9 voice client mutants
test: voice-test
.PHONY: voice-test

# Jobs tab: shared DSJ1 reader, signed/token server calls, policy and queue protections.
JOBBOARD_TEST_SRC = jobboard_test.cpp $(SRC) ../world/signatures.cpp
build/jobboard-test: $(JOBBOARD_TEST_SRC) | build
	$(HOSTCXX) -std=c++17 -O2 -Wall -Wextra -Werror $(JOBBOARD_TEST_SRC) -o $@
jobboard-unit-test: build/jobboard-test
	./build/jobboard-test
	python3 -B ../mod/mutants.py --sources "$(JOBBOARD_TEST_SRC)" --prefix build/mutant-jobboard- JOBS_POLICY_TIER JOBS_POLICY_SAVES JOBS_POLICY_FALLBACK JOBS_POLICY_HOSTILE JOBS_DAMAGE_ASK_AGAIN JOBS_MODE JOBS_PASTE_CHECK JOBS_LIST_CHECK JOBS_DETAIL_CHECK JOBS_LIKE_REPLY JOBS_QUEUE_SERVER JOBS_QUEUE_DROPPED JOBS_QUEUE_OPTIN JOBS_FILTER JOBS_LIKE_AUTH JOBS_QUEUE_CONSUME && echo KILLED 15 launcher job board mutants
jobboard-socket-test: build/jobboard-test ../world/build/openstrand-server
	python3 -B test_jobboard.py build/jobboard-test ../world/build/openstrand-server
jobboard-test: jobboard-unit-test jobboard-socket-test
test: jobboard-test
.PHONY: jobboard-test jobboard-unit-test jobboard-socket-test

# Update check: versions, the release list, the choice, the checksum and the download over a stand-in network.
UPDATE_TEST_SRC = update_test.cpp update.cpp
build/update-test: $(UPDATE_TEST_SRC) update.h update_stage.h ../dist/sha256.h ../common/json.h | build
	$(HOSTCXX) -std=c++17 -O2 -Wall -Wextra -Werror $(UPDATE_TEST_SRC) -o $@
update-test: build/update-test
	./build/update-test
	python3 -B ../mod/mutants.py --sources "$(UPDATE_TEST_SRC)" --prefix build/mutant-update- UPDATE_NUMERIC UPDATE_SEMVER_PRE UPDATE_TAG_PATH UPDATE_URL_ANY UPDATE_ASSET_CHOICE UPDATE_DRAFT UPDATE_URL_TAG UPDATE_OFF UPDATE_DAILY UPDATE_PRERELEASE_OPTIN UPDATE_OLDER UPDATE_HASH_NAME UPDATE_GAME UPDATE_QUERY UPDATE_OFFLINE_LOUD UPDATE_SKIPPED UPDATE_SIZE UPDATE_HASH_SKIP UPDATE_STAGE_HASH UPDATE_STAGE_NAME && echo KILLED 20 launcher update mutants
test: update-test
.PHONY: update-test

# The offline updater probe for tools/test_update_chain_windows.ps1.
UPDATE_CHAIN_UPDATER ?= update.cpp
build/update-chain-probe.exe: update_chain_probe.cpp $(UPDATE_CHAIN_UPDATER) update.h update_stage.h install.cpp install.h ../common/fileio.h | build
	$(CXX) $(FLAGS) -municode update_chain_probe.cpp $(UPDATE_CHAIN_UPDATER) install.cpp -o $@

# Controller navigation: the pad mapping and repeat timing, page order, focus movement, what each button does in each
# scene and the on-screen keyboard, without a window or a pad (padnav.h).
PADNAV_TEST_SRC = padnav_test.cpp padnav.cpp
build/padnav-test: $(PADNAV_TEST_SRC) padnav.h | build
	$(HOSTCXX) -std=c++17 -O2 -Wall -Wextra -Werror $(PADNAV_TEST_SRC) -o $@
padnav-test: build/padnav-test
	./build/padnav-test
	python3 -B ../mod/mutants.py --sources "$(PADNAV_TEST_SRC)" --prefix build/mutant-padnav- PADNAV_DISCONNECT PADNAV_HYSTERESIS PADNAV_DEADZONE PADNAV_HELD_BUTTON PADNAV_FRESH PADNAV_FIRST_DELAY PADNAV_NO_WRAP PADNAV_FOCUS_BEHIND PADNAV_FOCUS_TIER PADNAV_LIST_EDGE PADNAV_BACK_COMBO PADNAV_DIALOG_BACK PADNAV_PAGES_BEHIND PADNAV_START PADNAV_OSK_LIMIT PADNAV_OSK_UTF8 PADNAV_OSK_PASTE PADNAV_LOSS PADNAV_JOIN_LIST PADNAV_FOCUS_EDGE && echo KILLED 20 launcher pad navigation mutants
test: padnav-test
.PHONY: padnav-test

# The launcher's look: palette, contrast of every text and background pair, the spacing and type scale and the DPI
# arithmetic, without a window (theme.h; theme_win.h draws with these values).
THEME_TEST_SRC = theme_test.cpp theme.cpp
build/theme-test: $(THEME_TEST_SRC) theme.h | build
	$(HOSTCXX) -std=c++17 -O2 -Wall -Wextra -Werror $(THEME_TEST_SRC) -o $@
theme-test: build/theme-test
	./build/theme-test
	python3 -B ../mod/mutants.py --sources "$(THEME_TEST_SRC)" --prefix build/mutant-theme- THEME_LUMINANCE THEME_ACCENT THEME_DIM THEME_PRESSED THEME_SCALE_TRUNCATE THEME_DPI_GUARD THEME_TONE THEME_STATES && echo KILLED 8 launcher theme mutants
test: theme-test
.PHONY: theme-test

# No two controls of the launcher window share a dialog id (read from main.cpp), with mutants that must clash.
ids-test:
	python3 -B test_ids.py main.cpp
test: ids-test
.PHONY: ids-test

# The server owner's rule words (owner_rules.h) against the server's own policy code (../world/world.cpp setPolicy): a rule with
# no name or explanation, other allowed values or another range fail it.
OWNER_RULES_SRC = owner_rules_test.cpp owner_rules.cpp
OWNER_RULES_ARGS = ../world/world.cpp ../world/world.h ../world/footpaths.h
build/owner-rules-test: $(OWNER_RULES_SRC) owner_rules.h | build
	$(HOSTCXX) -std=c++17 -O2 -Wall -Wextra -Werror $(OWNER_RULES_SRC) -o $@
owner-rules-test: build/owner-rules-test
	./build/owner-rules-test $(OWNER_RULES_ARGS)
	python3 -B ../mod/mutants.py --sources "$(OWNER_RULES_SRC)" --prefix build/mutant-ownerrules- OWNERRULES_MISSING OWNERRULES_CHOICE OWNERRULES_RANGE OWNERRULES_WARNING OWNERRULES_STORY OWNERRULES_CUTSCENE OWNERRULES_TRIED_WORDS OWNERRULES_CHARACTERS_MISSING OWNERRULES_FINISH_HOST --args "$(OWNER_RULES_ARGS)" && echo KILLED 9 owner rule mutants
test: owner-rules-test
.PHONY: owner-rules-test

# Router port mapping: addresses, SSDP, the IGD description, SOAP, NAT-PMP and PCP packets and the open / renew / close
# cycle against fake routers (../docs/reference/features/port-mapping.md).
PORTMAP_TEST_SRC = portmap_test.cpp portmap.cpp
build/portmap-test: $(PORTMAP_TEST_SRC) portmap.h vendor/coop_invite.h | build
	$(HOSTCXX) -std=c++17 -O2 -Wall -Wextra -Werror $(PORTMAP_TEST_SRC) -o $@
portmap-test: build/portmap-test
	./build/portmap-test
	python3 -B ../mod/mutants.py --sources "$(PORTMAP_TEST_SRC)" --prefix build/mutant-portmap- PORTMAP_SOAP_ESCAPE PORTMAP_CGNAT_PUBLIC PORTMAP_SSDP_SPOOF PORTMAP_CONTROL_HOST PORTMAP_PORTS PORTMAP_LEASE_PERMANENT PORTMAP_NO_UDP PORTMAP_PMP_RESULT PORTMAP_EXT_PORT PORTMAP_PCP_NONCE PORTMAP_CLIENT_ADDR PORTMAP_725_FALLBACK PORTMAP_PCP_FALLBACK PORTMAP_RENEW_NOOP PORTMAP_NO_CLOSE PORTMAP_NO_PERSIST PORTMAP_OPTIN PORTMAP_ROUTE_ORDER && echo KILLED 18 launcher port-mapping mutants
test: portmap-test
REACH_SRC = reach_test.cpp reach.cpp
build/reach-test: $(REACH_SRC) reach.h vendor/coop_invite.h ../common/test_support.h | build
	$(HOSTCXX) -std=c++17 -O2 -Wall -Wextra -Werror $(REACH_SRC) -o $@
reach-test: build/reach-test
	./build/reach-test
	python3 -B ../mod/mutants.py --sources "$(REACH_SRC)" --prefix build/mutant-reach- REACH_VPN REACH_ALWAYS_FIREWALL REACH_STEAM_UNSAID REACH_OWN_ASKED
test: reach-test
.PHONY: reach-test
STEAMLINK_SRC = steamlink_test.cpp steamlink.cpp
build/steamlink-test: $(STEAMLINK_SRC) steamlink.h ../common/http_client.h ../common/test_support.h ../dist/sha256.h | build
	$(HOSTCXX) -std=c++17 -O2 -Wall -Wextra -Werror $(STEAMLINK_SRC) -pthread -o $@
steamlink-test: build/steamlink-test
	./build/steamlink-test
	python3 -B ../mod/mutants.py --sources "$(STEAMLINK_SRC) -pthread" --prefix build/mutant-steamlink- LINK_ANYBODY LINK_NO_CREDIT
test: steamlink-test
.PHONY: steamlink-test
.PHONY: portmap-test

# Public servers list: the directory address, the list and its validation (checked against the directory's own check),
# the ping, the order and the join, without a window; then over real sockets against a running directory and server.
PUBLIST_TEST_SRC = publiclist_test.cpp $(SRC) ../world/signatures.cpp ../directory/protocol.cpp
build/publiclist-test: $(PUBLIST_TEST_SRC) ../directory/protocol.h | build
	$(HOSTCXX) -std=c++17 -O2 -Wall -Wextra -Werror -pthread $(PUBLIST_TEST_SRC) -o $@
publiclist-unit-test: build/publiclist-test
	./build/publiclist-test
	python3 -B ../mod/mutants.py --sources "$(PUBLIST_TEST_SRC)" --prefix build/mutant-publist- PUBLIST_ADDRESS PUBLIST_TEXT PUBLIST_PUBLIC_ADDRESS PUBLIST_SCHEMA PUBLIST_FORMAT PUBLIST_ROWS PUBLIST_EXPIRED PUBLIST_DUPLICATE PUBLIST_PING_ID PUBLIST_PING_CLOCK PUBLIST_PING_DEADLINE PUBLIST_SORT PUBLIST_UNREACHED PUBLIST_FULL PUBLIST_JOIN_ONLY PUBLIST_JOIN_PORT PUBLIST_JOIN_RELAY PUBLIST_JOIN_PREFIX PUBLIST_PLACE_URL PUBLIST_PLACE_FORMAT PUBLIST_PLACE_ANSWER PUBLIST_PLACE_ROW PUBLIST_PLACE_EXPIRED PUBLIST_PLACE_REGION PUBLIST_PLACE_VERSION PUBLIST_PLACE_PING PUBLIST_REGIONS PUBLIST_REGION_NEAREST && echo KILLED 28 launcher public servers list mutants
../directory/build/openstrand-directory: FORCE
	$(MAKE) -C ../directory build/openstrand-directory
publiclist-socket-test: build/publiclist-test ../directory/build/openstrand-directory ../world/build/openstrand-server
	python3 -B test_publiclist.py build/publiclist-test ../directory/build/openstrand-directory ../world/build/openstrand-server
publiclist-test: publiclist-unit-test publiclist-socket-test
test: publiclist-test
.PHONY: publiclist-test publiclist-unit-test publiclist-socket-test

# The option text: every control of the launcher window and every launcher.ini key has a plain explanation
# (options_text.h, ../docs/reference/launcher-options.md), read from main.cpp as text, and the explanations follow the
# documentation style.
OPTIONS_TEST_SRC = options_text_test.cpp options_text.cpp voice_client.cpp voice.cpp challenges.cpp $(SRC) ../world/signatures.cpp
build/options-text-test: $(OPTIONS_TEST_SRC) options_text.h group_features.h main.cpp ../mod/build/identity.h | build
	$(HOSTCXX) -std=c++17 -O2 -Wall -Wextra -Werror $(OPTIONS_TEST_SRC) -o $@
options-text-test: build/options-text-test
	./build/options-text-test main.cpp
	python3 -B ../mod/mutants.py --sources "$(OPTIONS_TEST_SRC)" --prefix build/mutant-options- OPTIONS_TABLE_SHORT OPTIONS_NO_STATUS OPTIONS_NO_WHO OPTIONS_NO_WHEN OPTIONS_EMPTY_TEXT OPTIONS_JARGON OPTIONS_LONG OPTIONS_MISSING_INI OPTIONS_MISSING_CONTROL OPTIONS_STORY_STATUS OPTIONS_STORY_WHO OPTIONS_STORY_HOST OPTIONS_NEW_PLAIN OPTIONS_SHARED_NEW OPTIONS_SCAN_NO_MISSING OPTIONS_TRIED_WORDS OPTIONS_GROUP_LOAD_NEEDS OPTIONS_BUILT_LABELLED OPTIONS_BADGE_WORDS OPTIONS_STORY_NEEDS OPTIONS_FINISH_HOST --args "main.cpp" && echo KILLED 22 launcher option text mutants
test: options-text-test
.PHONY: options-text-test

# The recommendations (advice.h): play styles, recommended values and the consequence of every value.
ADVICE_TEST_SRC = advice_test.cpp options_text.cpp $(SRC) ../world/signatures.cpp
build/advice-test: $(ADVICE_TEST_SRC) advice.h options_text.h group_features.h | build
	$(HOSTCXX) -std=c++17 -O2 -Wall -Wextra -Werror $(ADVICE_TEST_SRC) -o $@
advice-test: build/advice-test
	./build/advice-test
	python3 -B ../mod/mutants.py --sources "$(ADVICE_TEST_SRC)" --prefix build/mutant-advice- ADVICE_UNFINISHED ADVICE_NO_MARK ADVICE_FRESH ADVICE_FOLLOW_ALL ADVICE_FOLLOW_OWN ADVICE_LEAD ADVICE_FINISH_HOST ADVICE_WISH_HOSTS && echo KILLED 8 launcher advice mutants
test: advice-test
.PHONY: advice-test

# Playthroughs (playthroughs.h, ../docs/reference/launcher.md "Playthroughs"): the save sets of each story, switched
# under a journal, in a temporary tree with a file system that fails at every operation. Links only the save code.
PLAYTHROUGHS_TEST_SRC = playthroughs_test.cpp playthroughs.cpp saves.cpp
PLAYTHROUGHS_MUTANTS = PT_XBOX_TAKEN PT_COPY_VERIFY PT_DECIDE_SILENT PT_DECIDE_UNKNOWN PT_DELETE_ACTIVE PT_DELETE_REMOVE PT_FULL_STOP PT_GAME_RUNNING PT_HISTORY_EMPTY PT_ID_PATH PT_ID_VALID PT_INDEX_LOST PT_INDEX_NEWER PT_JOURNAL_PATH PT_LINKED PT_LINKED_PARENT PT_MIGRATE_MOVES PT_NO_PROGRESS PT_OVERWRITE PT_STALE_KEEP PT_PLAYTIME_LOOSE PT_PROFILE_MOVED PT_PRUNE_ALL PT_PRUNE_NONE PT_SWALLOW_SILENT PT_ROLLBACK_SKIP PT_TAKE_HISTORY PT_TAKE_IDEMPOTENT PT_TAKE_RESIGN PT_TAKE_VALIDATE PT_TAKE_READBACK PT_UNDO_LOSS PT_UNDO_NOOP PT_UNKNOWN_FIELDS PT_HOSTCOPY_PLAYED PT_GENERATION_PLAYED PT_EPIC_TREE PT_EPIC_TAKEN PT_EPIC_FOLDERS
build/playthroughs-test: $(PLAYTHROUGHS_TEST_SRC) playthroughs.h saves.h saves_vectors.h ../common/json.h | build
	$(HOSTCXX) -std=c++17 -O2 -Wall -Wextra -Werror $(PLAYTHROUGHS_TEST_SRC) -o $@
playthroughs-test: build/playthroughs-test
	./build/playthroughs-test
	python3 -B ../mod/mutants.py --sources "$(PLAYTHROUGHS_TEST_SRC)" --prefix build/mutant-playthroughs- $(PLAYTHROUGHS_MUTANTS) && echo KILLED $(words $(PLAYTHROUGHS_MUTANTS)) launcher playthroughs mutants
test: playthroughs-test
.PHONY: playthroughs-test

# The save for Play online (onlinesave.h), against the real playthrough store.
ONLINESAVE_TEST_SRC = onlinesave_test.cpp $(SRC)
ONLINESAVE_MUTANTS = ONLINESAVE_FIRST ONLINESAVE_AGAIN ONLINESAVE_CHOSEN ONLINESAVE_FORGETS ONLINESAVE_LEFT ONLINESAVE_ANY_FILE
build/onlinesave-test: $(ONLINESAVE_TEST_SRC) onlinesave.h playthroughs.h saves_vectors.h | build
	$(HOSTCXX) -std=c++17 -O2 -Wall -Wextra -Werror $(ONLINESAVE_TEST_SRC) -o $@
onlinesave-test: build/onlinesave-test
	./build/onlinesave-test
	python3 -B ../mod/mutants.py --sources "$(ONLINESAVE_TEST_SRC)" --prefix build/mutant-onlinesave- $(ONLINESAVE_MUTANTS) && echo KILLED $(words $(ONLINESAVE_MUTANTS)) launcher online save mutants
test: onlinesave-test
.PHONY: onlinesave-test

# The Play page's rules (playflow.h, ../docs/reference/launcher.md "Playthroughs on the Play page"): what Host starts and
# the migration of the earlier check box, which save a join uses (against the real playthrough store), the words, and what
# the host shares (against the server's own code), without a window.
PLAYFLOW_TEST_SRC = playflow_test.cpp $(SRC) ../world/front.cpp ../world/dashboard.cpp ../world/travel.cpp ../world/api.cpp ../world/link_events.cpp ../world/link.cpp ../world/world.cpp ../world/stats.cpp ../world/collections.cpp ../world/signatures.cpp
PLAYFLOW_MUTANTS = PLAYFLOW_SERVICE_AGAIN PLAYFLOW_SERVICE_STAYS PLAYFLOW_JOINER_SERVER PLAYFLOW_JOINER_MINE PLAYFLOW_SHARED PLAYFLOW_AHEAD PLAYFLOW_RULE PLAYFLOW_OFFER PLAYFLOW_RULE_OFF PLAYFLOW_SERVER PLAYFLOW_BLOCKER PLAYFLOW_PLAYING PLAYFLOW_NOSAVE PLAYFLOW_NAME_USED PLAYFLOW_SPOOF PLAYFLOW_SPOOF_FIND STORYCLIENT_INTERVAL PLAYFLOW_HOST_COVERAGE PLAYFLOW_HOST_OLD PLAYFLOW_NEWTOGETHER PLAYFLOW_TOGETHER_KEPT
build/playflow-test: $(PLAYFLOW_TEST_SRC) ../world/storysave.h ../world/front.h ../world/world.h saves_vectors.h | build
	$(HOSTCXX) -std=c++17 -O2 -Wall -Wextra -Werror -pthread $(PLAYFLOW_TEST_SRC) -o $@
playflow-test: build/playflow-test
	./build/playflow-test
	python3 -B ../mod/mutants.py --sources "$(PLAYFLOW_TEST_SRC)" --prefix build/mutant-playflow- $(PLAYFLOW_MUTANTS) && echo KILLED $(words $(PLAYFLOW_MUTANTS)) launcher playflow mutants
test: playflow-test
.PHONY: playflow-test

# What became of pressing Play (startwatch.h).
build/startwatch-test: startwatch_test.cpp startwatch.h ../common/test_support.h | build
	$(HOSTCXX) -std=c++17 -O2 -Wall -Wextra -Werror startwatch_test.cpp -o $@
startwatch-test: build/startwatch-test
	./build/startwatch-test
test: startwatch-test
.PHONY: startwatch-test
# What a new version brought (whatsnew.h).
build/whatsnew-test: whatsnew_test.cpp whatsnew.cpp whatsnew.h ../common/test_support.h | build
	$(HOSTCXX) -std=c++17 -O2 -Wall -Wextra -Werror whatsnew_test.cpp whatsnew.cpp -o $@
whatsnew-test: build/whatsnew-test
	./build/whatsnew-test
	python3 -B ../mod/mutants.py --sources "whatsnew_test.cpp whatsnew.cpp" --prefix build/mutant-whatsnew- WHATSNEW_FRESH && echo KILLED 1 what-is-new mutant
test: whatsnew-test
.PHONY: whatsnew-test

# The launcher.ini save, the diagnostics header and exporter command and the swallowed-failure log line (settings.h, diagnose.h,
# swallow.h), moved out of main.cpp so they run without a window.
SETTINGS_TEST_SRC = settings_test.cpp $(SRC) ../world/signatures.cpp
SETTINGS_MUTANTS = SETTINGS_LINEBREAK SETTINGS_UNREADABLE DIAG_QUOTE_SLASHES DIAG_HEADER_RUNNING DIAG_NO_GAMEDIR SWALLOW_REPEAT SWALLOW_NO_CLEAR
build/settings-test: $(SETTINGS_TEST_SRC) | build
	$(HOSTCXX) -std=c++17 -O2 -Wall -Wextra -Werror $(SETTINGS_TEST_SRC) -o $@
settings-test: build/settings-test
	./build/settings-test
	python3 -B ../mod/mutants.py --sources "$(SETTINGS_TEST_SRC)" --prefix build/mutant-settings- $(SETTINGS_MUTANTS) && echo KILLED $(words $(SETTINGS_MUTANTS)) launcher settings mutants
test: settings-test
.PHONY: settings-test

# The crash card's decision (crashcard.h): which files are evidence of a game crash, which is newest, whether the player is told.
CRASHCARD_TEST_SRC = crashcard_test.cpp crashcard.cpp
CRASHCARD_MUTANTS = CRASHCARD_TEST_FILES CRASHCARD_EMPTY CRASHCARD_SEEN CRASHCARD_RUNNING CRASHCARD_STALE CRASHCARD_ANY_COMPONENT CRASHCARD_ERROR_ANYWHERE CRASHCARD_OLDEST CRASHCARD_UTC CRASHCARD_REFUSED_REPEATS
build/crashcard-test: $(CRASHCARD_TEST_SRC) crashcard.h | build
	$(HOSTCXX) -std=c++17 -O2 -Wall -Wextra -Werror $(CRASHCARD_TEST_SRC) -o $@
crashcard-test: build/crashcard-test
	./build/crashcard-test
	python3 -B ../mod/mutants.py --sources "$(CRASHCARD_TEST_SRC)" --prefix build/mutant-crashcard- $(CRASHCARD_MUTANTS) && echo KILLED $(words $(CRASHCARD_MUTANTS)) launcher crashcard mutants
test: crashcard-test
.PHONY: crashcard-test
# The Back up button's folders: the marker, the sequence number, what is removed and what never is, a failed copy and links
# (backups.h), with 8 mutants.
BACKUPS_TEST_SRC = backups_test.cpp backups.cpp
build/backups-test: $(BACKUPS_TEST_SRC) backups.h ../common/fileio.h ../common/json.h ../common/test_support.h | build
	$(HOSTCXX) -std=c++17 -O2 -Wall -Wextra -Werror $(BACKUPS_TEST_SRC) -o $@
backups-test: build/backups-test
	./build/backups-test
	python3 -B ../mod/mutants.py --sources "$(BACKUPS_TEST_SRC)" --prefix build/mutant-backups- BACKUPS_SEQ BACKUPS_UNMARKED BACKUPS_LINK BACKUPS_CLOCK BACKUPS_KEEP_FLOOR BACKUPS_KEEP_OFF BACKUPS_NO_RENAME BACKUPS_KEEP_PARTIAL BACKUPS_EPIC_TREE
test: backups-test
.PHONY: backups-test

# What each binary was really made of (tools/objcache.py --deps writes build/X.d beside build/X): an edited header makes every
# binary old that read it, whether or not its rule above names it.
DEPS := $(if $(OBJCACHE),$(wildcard build/*.d build/*/*.d))
$(DEPS): ;
# One without such a file tells nothing about its headers and is made again: once, or every time with OBJCACHE= (which writes none).
$(filter-out $(DEPS:.d=) build/mutant-%,$(wildcard build/*-test build/*.dll build/*.so build/*.exe build/*.o)): FORCE
-include $(DEPS)
