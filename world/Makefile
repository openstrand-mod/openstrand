.DEFAULT_GOAL := test
CXX ?= g++
# Debian names the POSIX-thread cross-compiler with a -posix suffix; MSYS2 has the plain name only.
MINGW ?= $(shell command -v x86_64-w64-mingw32-g++-posix >/dev/null 2>&1 && echo x86_64-w64-mingw32-g++-posix || echo x86_64-w64-mingw32-g++)
# Compiler launcher (../tools/objcache.py): each source becomes a cached object, so a rebuild compiles only what changed
# and a mutant build (-DMUTANT_X, -DMOD_MUTANT_X) only the files that mention its macro. OBJCACHE= compiles directly.
OBJCACHE ?= python3 -B $(abspath ../tools/objcache.py)
export OBJCACHE
override CXX := $(strip $(OBJCACHE) $(if $(OBJCACHE),--deps) $(CXX))
override MINGW := $(strip $(OBJCACHE) $(if $(OBJCACHE),--deps) $(MINGW))
FLAGS := -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -pthread
ifeq ($(COOP_RELEASE),1)
FLAGS += -DCOOP_RELEASE
endif
# The collection fuzzer runs under AddressSanitizer and UndefinedBehaviorSanitizer when the compiler has them.
SANITIZE ?= $(shell echo 'int main(){}' | $(CXX) -x c++ -fsanitize=address,undefined - -o /dev/null >/dev/null 2>&1 && echo -fsanitize=address,undefined)
WINFLAGS := $(FLAGS) -D_WIN32_WINNT=0x0602 -static-libgcc -static-libstdc++ -static -Wl,--no-insert-timestamp
build:
	mkdir -p build
build/world-test: world_test.cpp world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) world_test.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp -o $@
build/persist-test: persist_test.cpp persist.cpp persist.h dirty.h world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) persist_test.cpp persist.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp -o $@
build/policy-test: policy_test.cpp world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) policy_test.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp -o $@
build/curate-test: curate_test.cpp world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) curate_test.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp -o $@
# Roads paved together (README "Roads paved together"): the game's paver materials between players.
build/highway-test: highway_test.cpp world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) highway_test.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp -o $@
# Lost cargo (README "Lost cargo", lostcargo.h): the game's mission calls between players, and the mod's read.
build/lostcargo-test: lostcargo_test.cpp lostcargo.h front.cpp front.h $(API) $(LINK) world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) lostcargo_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO) -o $@
# Shared lockers (README "Shared lockers"): what players leave at a facility, through the game's own mission calls.
build/lockers-test: lockers_test.cpp lockers.h world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) lockers_test.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp -o $@
# Deliveries made together (README "Deliveries made together", together.h): the players near a delivery credited.
build/together-test: together_test.cpp together.h front.cpp front.h $(API) $(LINK) world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) together_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO) -o $@
# Wasted cargo (README "Wasted cargo", wasted.h): what one game wastes at a place, handed to the others asking there.
build/wasted-test: wasted_test.cpp wasted.h world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) wasted_test.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp -o $@
# Strand contracts (README "Strand contracts"): the game's setStrand and getRelationships, and who is handed first.
build/contracts-test: contracts_test.cpp contracts.h front.cpp front.h $(API) $(LINK) world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) contracts_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO) -o $@
# Porter profiles: what a game says of its player, handed to another that asks.
build/profiles-test: profiles_test.cpp profiles.h front.cpp front.h $(API) $(LINK) world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) profiles_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO) -o $@
# Everything built from world.h or world.cpp is built again when a store it includes changes (world.cpp includes the
# footpaths' logic, footpaths.h, and its part of the World, footpaths_world.h; world.h the together store, together.h).
build/world-test build/policy-test build/curate-test build/highway-test build/names-test build/link-test build/front-test build/api-test build/map-test build/serverworld-test build/chat-test build/built-test build/notices-test build/ban-test build/reports-test build/challenges-test build/collections-test build/keys-test build/openstrand-server build/openstrand-server-linux build/openstrand-server.exe build/lostcargo-test build/lockers-test build/signs-test build/handover-test build/timers-test build/story-events-test build/storyfacts-test build/orderdone-test build/footpaths-test build/structure-social-test build/pins-test build/dashboard-test build/stats-test build/together-test build/vehicles-test build/fast-timers-test build/rate-limits-test build/jobs-test: cutscenevote.h limits.h fast_timers.h lockers.h contracts.h lostcargo.h wasted.h handover.h reports.h footpaths.h footpaths_world.h rankings.h together.h storyfacts.h storyfacts_list.inc orderdone.h orderflags.h
# Builder names (README "Builder names"): display names, the label lookup gives, the home in exports.
build/names-test: names_test.cpp world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) names_test.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp -o $@
LINK := link.cpp link.h
build/link-test: link_test.cpp $(LINK) world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) link_test.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp -o $@
# Players' keys (identity.h): Ed25519 and SHA-512 from the vendored Monocypher (../vendor/monocypher).
MONO := ../vendor/monocypher/monocypher.c ../vendor/monocypher/monocypher-ed25519.c
KEYS := identity.cpp identity.h signatures.cpp signatures.h $(MONO) ../vendor/monocypher/monocypher.h ../vendor/monocypher/monocypher-ed25519.h
build/identity-test: identity_test.cpp $(KEYS) | build
	$(CXX) $(FLAGS) identity_test.cpp identity.cpp signatures.cpp $(MONO) -o $@
API := cases.h journal.h travel.cpp link_events.cpp link_events.h dashboard.cpp dashboard.h dashboard_editor.h api.cpp api.h voidouts.h pins.h handover.h relay.h presence.h ../core/relay.h ../core/broadcast.h $(KEYS)
build/world-test build/policy-test build/curate-test build/highway-test build/names-test build/link-test: cases.h
STORYSAVE_SRC = storysave_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO)
build/storysave-test: $(STORYSAVE_SRC) storysave.h storysave_format.h front.h world.h | build
	$(CXX) $(FLAGS) $(STORYSAVE_SRC) -o $@
storysave-test: build/storysave-test
	./build/storysave-test
storysave-mutants:
	python3 -B test_mutants.py storysave_test.cpp
.PHONY: storysave-test storysave-mutants
test: storysave-test
JOURNAL_SRC = journal_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO)
build/journal-test: $(JOURNAL_SRC) journal.h cases.h front.h world.h | build
	$(CXX) $(FLAGS) $(JOURNAL_SRC) -o $@
journal-test: build/journal-test
	./build/journal-test
journal-mutants:
	python3 -B test_mutants.py journal_test.cpp
.PHONY: journal-test journal-mutants
test: journal-test
GROUPSTORY_SRC = groupstory_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO)
build/groupstory-test: $(GROUPSTORY_SRC) groupstory.h groupstory_format.h storysave.h storysave_format.h front.h world.h | build
	$(CXX) $(FLAGS) $(GROUPSTORY_SRC) -o $@
groupstory-test: build/groupstory-test
	./build/groupstory-test
groupstory-mutants:
	python3 -B test_mutants.py groupstory_test.cpp
.PHONY: groupstory-test groupstory-mutants
test: groupstory-test
STORYCASES_SRC = storycases_test.cpp ../mod/storycases.cpp ../mod/earlyfinish.cpp ../mod/storydialog.cpp ../mod/dialog.cpp ../mod/discovery.cpp ../mod/handin_gate.cpp ../mod/groupevents.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO)
build/storycases-test: $(STORYCASES_SRC) storycases.h world.h ../mod/storycases.h ../mod/earlyfinish.h ../mod/storydialog.h ../mod/dialog.h ../mod/handin_gate.h ../mod/groupevents.h | build
	$(CXX) $(FLAGS) $(STORYCASES_SRC) -o $@
.PHONY: storycases-test
storycases-test: build/storycases-test
	./build/storycases-test
test: storycases-test
# The group story state (storystate.h, ../docs/design/group-story-state.md): golden documents (testdata/storystate),
# blockers, options, deadlines, replay frames. STORYSTATE_WRITE=1 ./build/storystate-test writes the goldens again.
STORYSTATE_SRC = storystate_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO)
build/storystate-test: $(STORYSTATE_SRC) storystate.h storycases.h cutscenevote.h cases.h front.h world.h ../common/json.h | build
	$(CXX) $(FLAGS) $(STORYSTATE_SRC) -o $@
storystate-test: build/storystate-test
	./build/storystate-test
storystate-mutants:
	python3 -B test_mutants.py storystate_test.cpp
.PHONY: storystate-test storystate-mutants
test: storystate-test
CUTSCENE_SRC = cutscenevote_test.cpp ../mod/cutscenevote.cpp ../mod/groupevents.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO)
build/cutscenevote-test: $(CUTSCENE_SRC) cutscenevote.h world.h ../mod/cutscenevote.h ../mod/groupevents.h | build
	$(CXX) $(FLAGS) $(CUTSCENE_SRC) -o $@
.PHONY: cutscenevote-test
cutscenevote-test: build/cutscenevote-test
	./build/cutscenevote-test
test: cutscenevote-test
RATE_LIMIT_SOURCES := rate_limits_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO)
build/rate-limits-test: $(RATE_LIMIT_SOURCES) limits.h front.h world.h $(API) collection.h | build
	$(CXX) $(FLAGS) $(RATE_LIMIT_SOURCES) -o $@
rate-limits-test: build/rate-limits-test
	./build/rate-limits-test
	python3 -B test_mutants.py rate_limits_test.cpp
.PHONY: rate-limits-test
rate-limits-socket-test: build/openstrand-server
	python3 -B test_rate_limits.py build/openstrand-server
.PHONY: rate-limits-socket-test
test: rate-limits-test rate-limits-socket-test
build/front-test: front_test.cpp front.cpp front.h $(API) $(LINK) world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) front_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO) -o $@
build/api-test: api_test.cpp front.cpp front.h $(API) $(LINK) world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) api_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO) -o $@
# What the game is told (README "What the game is told"): the notice token and the mod's read.
build/map-test: map_test.cpp front.cpp front.h $(API) $(LINK) world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) map_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO) -o $@
# Map markers shared (README "Map markers shared"): the pins each game says and the others read (pins.h).
build/pins-test: pins_test.cpp pins.h front.cpp front.h $(API) $(LINK) world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) pins_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO) -o $@
build/serverworld-test: serverworld_test.cpp idtag.h front.cpp front.h $(API) $(LINK) world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) serverworld_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO) -o $@
build/chat-test: chat_test.cpp front.cpp front.h $(API) $(LINK) world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) chat_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO) -o $@
build/built-test: built_test.cpp front.cpp front.h $(API) $(LINK) world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h idtag.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) built_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO) -o $@
# Signs, at once (README "Signs, at once"): the signs other players put up, read while the game plays.
build/signs-test: signs_test.cpp front.cpp front.h $(API) $(LINK) world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) signs_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO) -o $@
build/notices-test: notices_test.cpp front.cpp front.h $(API) $(LINK) world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) notices_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO) -o $@
# Cargo handed from one player to another (README "Cargo handed over"): the server decides each step.
build/story-events-test: story_events_test.cpp front.cpp front.h $(API) $(LINK) world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) story_events_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO) -o $@
build/storyfacts-test: storyfacts_test.cpp storyfacts.h storyfacts_list.inc front.cpp front.h $(API) $(LINK) world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) storyfacts_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO) -o $@
build/orderdone-test: orderdone_test.cpp orderdone.h front.cpp front.h $(API) $(LINK) world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) orderdone_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO) -o $@
build/timers-test: timers_test.cpp front.cpp front.h $(API) $(LINK) world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) timers_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO) -o $@
build/handover-test: handover_test.cpp front.cpp front.h $(API) $(LINK) world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) handover_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO) -o $@
CASES_SRC := cases_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO)
build/cases-test: $(CASES_SRC) cases.h front.h $(API) $(LINK) world.h ../common/json.h | build
	$(CXX) $(FLAGS) $(CASES_SRC) -o $@
cases-test: build/cases-test
	./build/cases-test
	python3 -B test_mutants.py cases_test.cpp
.PHONY: cases-test
# Footpaths walked together (README "Footpaths walked together"): the game's roads stored, chosen, faded and served.
build/footpaths-test: footpaths_test.cpp front.cpp front.h $(API) $(LINK) world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) footpaths_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO) -o $@
# Vehicles left for the others (README "Vehicles left for the others").
build/vehicles-test: vehicles_test.cpp front.cpp front.h $(API) $(LINK) world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h idtag.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) vehicles_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO) -o $@
# Kick and ban (README "Kick and ban"): the owner's calls end a player's sessions and passes; a ban refuses new ones.
build/ban-test: ban_test.cpp front.cpp front.h $(API) $(LINK) world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) ban_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO) -o $@
build/reports-test: reports_test.cpp front.cpp front.h $(API) $(LINK) world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) reports_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO) -o $@
# Route challenges (challenges.h, ../docs/reference/features/route-challenges.md "Server API"): the store, the API
# through the Front's hook, and
# the mod's own route core (../mod/route.*) that replays a run before it counts; a mutant for every check.
CHALLENGES := challenges.cpp challenges.h ../mod/route.cpp ../mod/route.h
CHALLENGE_SOURCES := challenges_test.cpp challenges.cpp ../mod/route.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO)
build/challenges-test: challenges_test.cpp $(CHALLENGES) front.cpp front.h $(API) $(LINK) world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) $(CHALLENGE_SOURCES) -o $@
challenges-test: build/challenges-test
	./build/challenges-test
	python3 -B ../mod/mutants.py --sources "$(CHALLENGE_SOURCES)" --prefix build/mutant-challenge- CHALLENGE_LIMITS CHALLENGE_SAME CHALLENGE_VERIFY CHALLENGE_BEST CHALLENGE_UNSIGNED CHALLENGE_POLICY CHALLENGE_TEST_BOARD CHALLENGE_TEST_SAVED && echo KILLED 8 challenge mutants
.PHONY: challenges-test
# Limits per address (README "Limits per address"): connections, request rate, blocks after wrong guesses.
build/limits-test: limits_test.cpp limits.h | build
	$(CXX) $(FLAGS) limits_test.cpp -o $@
# Collections (../docs/reference/features/collections.md): the DSK string and its fuzzer (with the sanitizers), and
# the server's calls.
build/collection-test: collection_test.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) $(SANITIZE) -g collection_test.cpp collection.cpp -o $@
build/collections-test: collections_test.cpp front.cpp front.h $(API) $(LINK) world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) collections_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO) -o $@
build/keys-test: keys_test.cpp front.cpp front.h $(API) $(LINK) world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h $(RELAY) | build
	$(CXX) $(FLAGS) keys_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp relay.cpp ../core/broadcast_client.cpp ../core/core.cpp $(MONO) -o $@
RELAY := relay.cpp relay.h fast_timers.h voice.h ../launcher/voice_wire.h presence.h ../core/relay.h ../core/broadcast.h
build/relay-test: relay_test.cpp $(RELAY) ../core/broadcast_client.cpp ../core/broadcast_client.h ../core/core.cpp ../core/core.h ../core/build_id.h | build
	$(CXX) $(FLAGS) relay_test.cpp relay.cpp ../core/broadcast_client.cpp ../core/core.cpp -o $@
# The opt-in version 4 adapter (sealed.h) over the core dispatcher and the relay: an injected clock, RNG, credential
# validator and transport; no socket and no game. The socket fixture below reuses the same client/server sources.
SEALED := sealed.h ../core/dispatch.h ../core/sealed_client.h ../core/sealed_broadcast.h ../core/session.h ../core/handshake.h ../core/keyschedule.h ../core/seal.h
SEALED_TEST_SOURCES := relay.cpp ../core/broadcast_client.cpp ../core/core.cpp ../vendor/monocypher/monocypher.c
SEALED_TEST_DEPS := sealed_test_util.h $(SEALED) $(RELAY) ../core/core.h ../core/core.cpp ../core/broadcast_client.cpp ../core/broadcast_client.h ../vendor/monocypher/monocypher.c
build/sealed-test: sealed_test.cpp $(SEALED_TEST_DEPS) | build
	$(CXX) $(FLAGS) sealed_test.cpp $(SEALED_TEST_SOURCES) -o $@
# The same clients and adapter over real loopback UDP sockets: two sealed peers establish and relay presence through
# the relay's opt-in seams, while a legacy plaintext listener still works on the same socket. No server default selects
# the seams and this fixture adds no flag; see docs/contributing/testing.md.
build/sealed-socket-test: sealed_socket_test.cpp $(SEALED_TEST_DEPS) | build
	$(CXX) $(FLAGS) sealed_socket_test.cpp $(SEALED_TEST_SOURCES) -o $@
# Run this executable on Windows to exercise the same fixture with Winsock.
build/sealed-socket-test.exe: sealed_socket_test.cpp $(SEALED_TEST_DEPS) | build
	$(MINGW) $(WINFLAGS) sealed_socket_test.cpp $(SEALED_TEST_SOURCES) -o $@ -lws2_32
# The broadcast mode against the real player's side (core/broadcast_client.*), which needs the presence core.
PLAYER := ../core/broadcast_client.cpp ../core/broadcast_client.h ../core/core.cpp ../core/core.h ../core/build_id.h
build/broadcast-test: broadcast_test.cpp $(RELAY) $(PLAYER) | build
	$(CXX) $(FLAGS) broadcast_test.cpp relay.cpp ../core/broadcast_client.cpp ../core/core.cpp -o $@
# Fights with visitors: the fight channel against real players' sides.
build/fight-test: fight_test.cpp $(RELAY) $(PLAYER) | build
	$(CXX) $(FLAGS) fight_test.cpp relay.cpp ../core/broadcast_client.cpp ../core/core.cpp -o $@
# Linked servers' presence: two and three relays in memory with real players' sides.
build/presence-test: presence_test.cpp presence_net.h $(RELAY) $(PLAYER) | build
	$(CXX) $(FLAGS) presence_test.cpp relay.cpp ../core/broadcast_client.cpp ../core/core.cpp -o $@
# Pings and likes across a link (README "Pings and likes across a link"): on presence_net.h's network in memory.
build/link-signals-test: link_signals_test.cpp presence_net.h $(RELAY) $(PLAYER) | build
	$(CXX) $(FLAGS) link_signals_test.cpp relay.cpp ../core/broadcast_client.cpp ../core/core.cpp -o $@
# Presence links added while running (a region's servers found through the directory): on presence_net.h's network in memory.
build/region-link-test: region_link_test.cpp presence_net.h $(RELAY) $(PLAYER) | build
	$(CXX) $(FLAGS) region_link_test.cpp relay.cpp ../core/broadcast_client.cpp ../core/core.cpp -o $@
JOB_SOURCES := jobs.cpp crews.cpp job_document.cpp ../mod/jobs.cpp ../mod/raid.cpp ../mod/picks.cpp ../mod/route.cpp
JOBS := jobs.cpp jobs.h crews.cpp crews.h job_document.cpp ../mod/jobs.cpp ../mod/raid.cpp ../mod/picks.cpp ../mod/jobs.h ../mod/spawnkinds.h ../mod/trapopts.h ../mod/assets.h ../mod/storyjobs.inc ../mod/route.cpp ../mod/route.h
DIRECTORY := ../directory/protocol.cpp ../directory/protocol.h ../directory/http.cpp ../directory/http.h
SERVER := $(DIRECTORY) voice.cpp voice.h ../launcher/voice_wire.h ../common/diag_log.h ../common/crash_handler.h ../common/crash_rules.h main.cpp front.cpp front.h limits.h $(API) $(LINK) world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h $(RELAY) $(CHALLENGES) $(JOBS) passers.cpp passers.h ../mod/passers.cpp ../mod/passers.h places.cpp places.h ../mod/places.cpp ../mod/places.h
SERVER += groupstory.h groupstory_format.h storysave.h storysave_format.h persist.cpp persist.h dirty.h
SERVER_SOURCES := ../directory/protocol.cpp ../directory/http.cpp main.cpp persist.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp relay.cpp voice.cpp identity.cpp signatures.cpp challenges.cpp jobs.cpp crews.cpp job_document.cpp passers.cpp ../mod/passers.cpp places.cpp ../mod/places.cpp ../mod/jobs.cpp ../mod/raid.cpp ../mod/picks.cpp ../mod/route.cpp $(MONO)
ZIPLINES := ../mod/zipline_levels.cpp ../mod/ziplines.cpp ../mod/groupevents.cpp ../mod/own_strand.cpp ../mod/structures.cpp ../mod/discovery.cpp
build/ziplines-test: ziplines_test.cpp $(ZIPLINES) ../mod/zipline_levels.h ../mod/ziplines.h ../mod/ziplines_fixture.h ../mod/groupevents.h ../mod/own_strand.h ../mod/structures.h ../mod/discovery.h front.cpp front.h $(API) $(LINK) world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) ziplines_test.cpp $(ZIPLINES) front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO) -o $@
build/openstrand-server: $(SERVER) | build
	$(CXX) $(FLAGS) $(SERVER_SOURCES) -o $@
# The server for a rented Linux machine (../deploy/vps/README.md): x86_64, linked statically so it needs nothing of
# the machine's libraries and runs on any recent Debian or Ubuntu. Built on the development PC, copied by deploy.sh.
build/openstrand-server-linux: $(SERVER) | build
	$(CXX) $(FLAGS) -static -static-libgcc -static-libstdc++ $(SERVER_SOURCES) -o $@
linux: build/openstrand-server-linux
# WORLD_VERSION_RES: the release's VERSIONINFO resource object (tools/release.sh), empty otherwise.
build/openstrand-server.exe: $(SERVER) | build
	$(MINGW) $(WINFLAGS) $(SERVER_SOURCES) $(WORLD_VERSION_RES) -o $@ -lws2_32 -lbcrypt
# The swarm of stand-in players (mod/swarm.cpp) talks to the built server over real sockets.
../mod/build/coop-swarm: FORCE
	$(MAKE) -C ../mod build/coop-swarm
# Group features together on one accelerated clock. Long workload is opt-in; test runs ten players briefly.
SWARM_SOURCES := swarm_test.cpp swarm.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp relay.cpp ../core/core.cpp identity.cpp signatures.cpp $(MONO)
build/swarm-test: swarm.h $(SWARM_SOURCES) $(SERVER) ../core/core.h ../core/build_id.h | build
	$(CXX) $(FLAGS) $(SWARM_SOURCES) -o $@
# README "Many players at once": 30 stand-ins for three simulated minutes, once per seed.
SWARM_SEEDS ?= 713 1 2
swarm-test: build/swarm-test
	for seed in $(SWARM_SEEDS); do ./build/swarm-test --seed $$seed $(SWARM_ARGS) || exit 1; done
# Two full runs at once under make -j2, for recording a repeatable calibration under shared CPU load.
swarm-measure: swarm-measure-1 swarm-measure-2
swarm-measure-1 swarm-measure-2: build/swarm-test
	./build/swarm-test --measure
.PHONY: swarm-test swarm-measure swarm-measure-1 swarm-measure-2
FORCE:
build/link-events-test: link_events_test.cpp front.cpp front.h $(API) $(LINK) world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) link_events_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO) -o $@

# One target per test (wtest-NAME) so `make -j` and tools/test_par.py can run them side by side; `test` has no recipe,
# so tools/make_shard.py can split it too. Each target builds what it runs. Add a test with $(eval $(call wtest,NAME,PREREQS,COMMAND)).
define wtest
.PHONY: wtest-$(1)
wtest-$(1): $(2)
	$(3)
test: wtest-$(1)
endef
$(eval $(call wtest,swarm-test,build/swarm-test,./build/swarm-test --players 10 --seconds 20))
$(eval $(call wtest,ziplines-test,build/ziplines-test,./build/ziplines-test))
$(eval $(call wtest,dashboard-test,build/dashboard-test,./build/dashboard-test))
$(eval $(call wtest,identity-test,build/identity-test,./build/identity-test))
$(eval $(call wtest,collection-test,build/collection-test,./build/collection-test 3000))
$(eval $(call wtest,collections-test,build/collections-test,./build/collections-test))
$(eval $(call wtest,world-test,build/world-test,./build/world-test))
$(eval $(call wtest,persist-test,build/persist-test,./build/persist-test))
$(eval $(call wtest,policy-test,build/policy-test,./build/policy-test))
$(eval $(call wtest,curate-test,build/curate-test,./build/curate-test))
$(eval $(call wtest,highway-test,build/highway-test,./build/highway-test))
$(eval $(call wtest,lostcargo-test,build/lostcargo-test,./build/lostcargo-test))
$(eval $(call wtest,wasted-test,build/wasted-test,./build/wasted-test))
$(eval $(call wtest,lockers-test,build/lockers-test,./build/lockers-test))
$(eval $(call wtest,together-test,build/together-test,./build/together-test))
$(eval $(call wtest,contracts-test,build/contracts-test,./build/contracts-test))
$(eval $(call wtest,profiles-test,build/profiles-test,./build/profiles-test))
$(eval $(call wtest,names-test,build/names-test,./build/names-test))
$(eval $(call wtest,link-test,build/link-test,./build/link-test))
$(eval $(call wtest,front-test,build/front-test,./build/front-test))
$(eval $(call wtest,api-test,build/api-test,./build/api-test))
$(eval $(call wtest,chat-test,build/chat-test,./build/chat-test))
$(eval $(call wtest,map-test,build/map-test,./build/map-test))
$(eval $(call wtest,pins-test,build/pins-test,./build/pins-test))
$(eval $(call wtest,serverworld-test,build/serverworld-test,./build/serverworld-test))
$(eval $(call wtest,notices-test,build/notices-test,./build/notices-test))
$(eval $(call wtest,built-test,build/built-test,./build/built-test))
$(eval $(call wtest,handover-test,build/handover-test,./build/handover-test))
$(eval $(call wtest,timers-test,build/timers-test,./build/timers-test))
$(eval $(call wtest,story-events-test,build/story-events-test,./build/story-events-test))
$(eval $(call wtest,storyfacts-test,build/storyfacts-test,./build/storyfacts-test))
$(eval $(call wtest,orderdone-test,build/orderdone-test,./build/orderdone-test))
$(eval $(call wtest,cases-test,build/cases-test,$(MAKE) cases-test))
$(eval $(call wtest,signs-test,build/signs-test,./build/signs-test))
$(eval $(call wtest,structure-social-test,build/structure-social-test,./build/structure-social-test))
$(eval $(call wtest,vehicles-test,build/vehicles-test,./build/vehicles-test))
$(eval $(call wtest,ban-test,build/ban-test,./build/ban-test))
$(eval $(call wtest,reports-test,build/reports-test,./build/reports-test))
$(eval $(call wtest,footpaths-test,build/footpaths-test,./build/footpaths-test))
$(eval $(call wtest,challenges-test,build/challenges-test,$(MAKE) challenges-test))
$(eval $(call wtest,jobs-test,build/jobs-test,./build/jobs-test))
$(eval $(call wtest,places-test,build/places-test,./build/places-test))
$(eval $(call wtest,passers-test,build/passers-test,./build/passers-test))
$(eval $(call wtest,limits-test,build/limits-test,./build/limits-test))
$(eval $(call wtest,keys-test,build/keys-test,./build/keys-test))
$(eval $(call wtest,relay-test,build/relay-test,./build/relay-test))
$(eval $(call wtest,sealed-test,build/sealed-test,./build/sealed-test))
$(eval $(call wtest,sealed-socket-test,build/sealed-socket-test,./build/sealed-socket-test))
$(eval $(call wtest,broadcast-test,build/broadcast-test,./build/broadcast-test))
$(eval $(call wtest,fight-test,build/fight-test,./build/fight-test))
$(eval $(call wtest,presence-test,build/presence-test,./build/presence-test))
$(eval $(call wtest,test-dashboard,build/openstrand-server,python3 -B test_dashboard.py build/openstrand-server))
$(eval $(call wtest,dashboard-ui,,@if command -v node >/dev/null 2>&1; then node test_dashboard_ui.js; else echo "node not found: dashboard page logic check skipped"; fi))
$(eval $(call wtest,job-editor,build/job_editor_vectors.json,@if command -v node >/dev/null 2>&1; then node test_job_editor.js build/job_editor_vectors.json; else echo "node not found: the job editor's page logic check skipped"; fi))
$(eval $(call wtest,link-events-test,build/link-events-test,./build/link-events-test))
$(eval $(call wtest,link-signals-test,build/link-signals-test,./build/link-signals-test))
$(eval $(call wtest,region-link-test,build/region-link-test,./build/region-link-test))
$(eval $(call wtest,test-server,build/openstrand-server,python3 -B test_server.py build/openstrand-server))
$(eval $(call wtest,test-link,build/openstrand-server,python3 -B test_link.py build/openstrand-server))
$(eval $(call wtest,test-names,build/openstrand-server,python3 -B test_names.py build/openstrand-server))
$(eval $(call wtest,test-relay,build/openstrand-server ../mod/build/coop-swarm,python3 -B test_relay.py build/openstrand-server ../mod/build/coop-swarm))
$(eval $(call wtest,test-broadcast,build/openstrand-server ../mod/build/coop-swarm,python3 -B test_broadcast.py build/openstrand-server ../mod/build/coop-swarm))
$(eval $(call wtest,test-presence,build/openstrand-server ../mod/build/coop-swarm,python3 -B test_presence.py build/openstrand-server ../mod/build/coop-swarm))
$(eval $(call wtest,test-link-events,build/openstrand-server ../mod/build/coop-swarm,python3 -B test_link_events.py build/openstrand-server ../mod/build/coop-swarm))
$(eval $(call wtest,test-limits,build/openstrand-server,python3 -B test_limits.py build/openstrand-server))
$(eval $(call wtest,test-challenges,build/openstrand-server,python3 -B test_challenges.py build/openstrand-server))
$(eval $(call wtest,test-jobs,build/openstrand-server,python3 -B test_jobs.py build/openstrand-server))
$(eval $(call wtest,test-collections,build/openstrand-server,python3 -B test_collections.py build/openstrand-server))
$(eval $(call wtest,test-travel,build/openstrand-server,python3 -B test_travel.py build/openstrand-server))
$(eval $(call wtest,test-contracts,build/openstrand-server,python3 -B test_contracts.py build/openstrand-server))
# Eight shards of the flat mutant list (test_mutants.py i/8): a slice of every family each, about equally long.
$(eval $(call wtest,test-mutants-1,,python3 -B test_mutants.py 1/8))
$(eval $(call wtest,test-mutants-2,,python3 -B test_mutants.py 2/8))
$(eval $(call wtest,test-mutants-3,,python3 -B test_mutants.py 3/8))
$(eval $(call wtest,test-mutants-4,,python3 -B test_mutants.py 4/8))
$(eval $(call wtest,test-mutants-5,,python3 -B test_mutants.py 5/8))
$(eval $(call wtest,test-mutants-6,,python3 -B test_mutants.py 6/8))
$(eval $(call wtest,test-mutants-7,,python3 -B test_mutants.py 7/8))
$(eval $(call wtest,test-mutants-8,,python3 -B test_mutants.py 8/8))
test: board-test
all: build/openstrand-server.exe
clean:
	rm -rf build
.PHONY: test all clean linux FORCE

directory-test:
	$(MAKE) -C ../directory directory-test
directory-socket-test: build/openstrand-server
	$(MAKE) -C ../directory socket-test
test: directory-test directory-socket-test
.PHONY: directory-test directory-socket-test

build/structure-social-test: structure_social_test.cpp world.cpp ../common/characters.cpp stats.cpp stats.h world.h api.cpp $(API) $(LINK) collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) structure_social_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO) -o $@

STATS_SOURCES := stats_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO)
build/stats-test: $(STATS_SOURCES) stats.h world.h front.h | build
	$(CXX) $(FLAGS) $(STATS_SOURCES) -o $@
stats-test: build/stats-test
	./build/stats-test
	python3 -B ../mod/mutants.py --sources "$(STATS_SOURCES)" --prefix build/mutant-stats- STATS_TOKEN STATS_PRIVACY STATS_REPLAY STATS_SATURATE STATS_TRAVEL_GAP STATS_TELEPORT STATS_SAVE
.PHONY: stats-test
test: stats-test

DASHBOARD_SOURCES := dashboard_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO)
build/dashboard-test: dashboard_test.cpp front.cpp front.h $(API) $(LINK) world.cpp ../common/characters.cpp stats.cpp stats.h world.h ../common/json.h collections.cpp collection.cpp collection.h | build
	$(CXX) $(FLAGS) $(DASHBOARD_SOURCES) -o $@

build/voice-test: voice_test.cpp voice.cpp voice.h relay.cpp relay.h ../launcher/voice_wire.h | build
	$(CXX) $(FLAGS) voice_test.cpp voice.cpp relay.cpp -o $@
voice-test: build/voice-test
	./build/voice-test
	python3 -B ../mod/mutants.py --sources "voice_test.cpp voice.cpp relay.cpp" --prefix build/mutant-voice- VOICE_RADIUS VOICE_ECHO VOICE_STALE VOICE_AUTH VOICE_RATE VOICE_HIDDEN VOICE_POLICY VOICE_POSITION VOICE_EPOCH VOICE_ENDPOINT && echo KILLED 10 voice relay mutants
voice-socket-test: build/openstrand-server
	python3 -B test_voice.py build/openstrand-server
test: voice-test voice-socket-test
.PHONY: voice-test voice-socket-test

TRAVEL_SOURCES := travel_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO)
build/travel-test: $(TRAVEL_SOURCES) $(API) stats.h world.h front.h | build
	$(CXX) $(FLAGS) $(TRAVEL_SOURCES) -o $@
travel-test: build/travel-test
	./build/travel-test
	MUTANT_JOBS=$${MUTANT_JOBS:-2} python3 -B ../mod/mutants.py --sources "$(TRAVEL_SOURCES)" --prefix build/mutant-travel- TRAVEL_TOKEN TRAVEL_POLICY TRAVEL_FRESH TRAVEL_STATE TRAVEL_AREA TRAVEL_FRIENDS TRAVEL_COOLDOWN TRAVEL_KEYS_OFF
.PHONY: travel-test
test: travel-test

CLEARED_SOURCES = clearedareas_test.cpp ../mod/groupcleared.cpp ../mod/groupevents.cpp ../mod/discovery.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO)
build/clearedareas-test: $(CLEARED_SOURCES) $(API) stats.h clearedareas.h world.h ../mod/groupcleared.h ../mod/groupevents.h | build
	$(CXX) $(FLAGS) $(CLEARED_SOURCES) -o $@
clearedareas-test: build/clearedareas-test
	./build/clearedareas-test
test: clearedareas-test
.PHONY: clearedareas-test

VOIDOUT_SOURCES = voidouts_test.cpp ../mod/groupvoidouts.cpp ../mod/groupevents.cpp ../mod/voidout.cpp ../mod/discovery.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO)
build/voidouts-test: $(VOIDOUT_SOURCES) $(API) stats.h voidouts.h world.h ../mod/groupvoidouts.h ../mod/groupevents.h ../mod/voidout.h | build
	$(CXX) $(FLAGS) $(VOIDOUT_SOURCES) -o $@
voidouts-test: build/voidouts-test
	./build/voidouts-test
test: voidouts-test
.PHONY: voidouts-test

$(addprefix build/,world-test policy-test curate-test highway-test names-test link-test): voidouts.h
BOARD_SOURCES = board_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO)
build/board-test: $(BOARD_SOURCES) board.h world.h front.h ../common/json.h | build
	$(CXX) $(FLAGS) $(BOARD_SOURCES) -o $@
board-test: build/board-test
	./build/board-test
	python3 -B ../mod/mutants.py --sources "$(BOARD_SOURCES)" --prefix build/mutant-board- BOARD_OTHERS BOARD_OFF BOARD_FOREVER BOARD_TOKEN
.PHONY: board-test
COLOURS_SOURCES = colours_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO)
build/colours-test: $(COLOURS_SOURCES) world.h colours.h | build
	$(CXX) $(FLAGS) $(COLOURS_SOURCES) -o $@
colours-test: build/colours-test
	./build/colours-test
	python3 -B ../mod/mutants.py --sources "$(COLOURS_SOURCES)" --prefix build/mutant-colours- COLOURS_JOIN COLOURS_CHOICE COLOURS_SAVE COLOURS_TOKEN COLOURS_STALE COLOURS_UNIQUE
.PHONY: colours-test
test: colours-test

build/world-test build/policy-test build/curate-test build/highway-test build/names-test build/link-test build/front-test build/api-test build/map-test build/serverworld-test build/chat-test build/built-test build/notices-test build/ban-test build/reports-test build/challenges-test build/collections-test build/keys-test build/openstrand-server build/openstrand-server-linux build/openstrand-server.exe: colours.h

FIGHT_LINK_SOURCES = fight_link_test.cpp relay.cpp ../core/broadcast_client.cpp ../core/core.cpp ../mod/fights.cpp ../mod/bts.cpp ../mod/discovery.cpp
build/fight-link-test: $(FIGHT_LINK_SOURCES) presence_net.h $(RELAY) $(PLAYER) ../mod/fights.h | build
	$(CXX) $(FLAGS) $(FIGHT_LINK_SOURCES) -o $@
fight-link-test: build/fight-link-test
	./build/fight-link-test
	MUTANT_JOBS=$${MUTANT_JOBS:-2} python3 -B ../mod/mutants.py --sources "$(FIGHT_LINK_SOURCES)" --prefix build/mutant-linked-fight- LINK_FIGHT_SEND_OFF LINK_FIGHT_TAKE_OFF LINK_FIGHT_SOURCE LINK_FIGHT_DEMOTE LINK_FIGHT_RETRY LINK_FIGHT_CLOSE RELAY_FIGHT_HANDOFF RELAY_FIGHT_TWO_OWNERS
.PHONY: fight-link-test
test: fight-link-test

# The game's leaderboards (README "Rankings", rankings.h): its six ranking calls, the ranks, the boards with names.
RANKINGS_SOURCES := rankings_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO)
build/rankings-test: $(RANKINGS_SOURCES) $(API) rankings.h stats.h world.h front.h ../common/json.h | build
	$(CXX) $(FLAGS) $(RANKINGS_SOURCES) -o $@
rankings-test: build/rankings-test
	./build/rankings-test
	MUTANT_JOBS=$${MUTANT_JOBS:-2} python3 -B ../mod/mutants.py --sources "$(RANKINGS_SOURCES)" --prefix build/mutant-ranking- RANKING_SEASON RANKING_SECONDS RANKING_BEST RANKING_ORDER RANKING_OWN RANKING_SAVE RANKING_POLICY RANKING_NAMES RANKING_MEDALS_EMPTY && echo KILLED 8 ranking mutants
rankings-socket-test: build/openstrand-server
	python3 -B test_rankings.py build/openstrand-server
test: rankings-test rankings-socket-test
.PHONY: rankings-test rankings-socket-test

# TEST-ONLY fast-timers mode (../docs/reference/fast-timers.md): off by default, shrinks server timers when enabled,
# refused in COOP_RELEASE.
FAST_TIMERS_SOURCES := fast_timers_test.cpp front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp relay.cpp $(MONO)
build/fast-timers-test: $(FAST_TIMERS_SOURCES) fast_timers.h $(API) $(LINK) $(RELAY) world.h front.h ../common/json.h | build
	$(CXX) $(FLAGS) $(FAST_TIMERS_SOURCES) -o $@
fast-timers-test: build/fast-timers-test
	./build/fast-timers-test
	$(CXX) $(FLAGS) -DCOOP_RELEASE $(FAST_TIMERS_SOURCES) -o build/fast-timers-release-test && ./build/fast-timers-release-test
	python3 -B ../mod/mutants.py --sources "$(FAST_TIMERS_SOURCES)" --prefix build/mutant-fast-timers- WORLD_FAST_TIMERS_DEFAULT_ON && echo KILLED 1 world fast-timers mutant
test: fast-timers-test
.PHONY: fast-timers-test

# Jobs (jobs.h, ../docs/reference/features/jobs.md "The server"): the store, the API, the referee; the document, the digest and the
# track's replay are the mod's own pure core (../mod/jobs.*), so the server never reads a job differently from a game.
JOBS_TEST_SOURCES := jobs_test.cpp $(JOB_SOURCES) front.cpp dashboard.cpp travel.cpp api.cpp link_events.cpp link.cpp world.cpp ../common/characters.cpp stats.cpp collections.cpp collection.cpp identity.cpp signatures.cpp $(MONO)
build/jobs-test: $(JOBS_TEST_SOURCES) $(JOBS) front.h $(API) $(LINK) world.h stats.h ../common/json.h collection.h | build
	$(CXX) $(FLAGS) $(JOBS_TEST_SOURCES) -o $@
jobs-test: build/jobs-test
	./build/jobs-test
# The places that stay in the world (places.h): homes and the hub.
PLACES_TEST_SOURCES := places_test.cpp places.cpp ../mod/places.cpp $(filter-out jobs_test.cpp,$(JOBS_TEST_SOURCES))
build/places-test: $(PLACES_TEST_SOURCES) $(JOBS) places.h ../mod/places.h front.h $(API) $(LINK) world.h stats.h ../common/json.h collection.h | build
	$(CXX) $(FLAGS) $(PLACES_TEST_SOURCES) -o $@
places-test: build/places-test
	./build/places-test
.PHONY: places-test
# The paths people walk on (passers.h).
PASSERS_TEST_SOURCES := passers_test.cpp passers.cpp ../mod/passers.cpp $(filter-out jobs_test.cpp,$(JOBS_TEST_SOURCES))
build/passers-test: $(PASSERS_TEST_SOURCES) $(JOBS) passers.h ../mod/passers.h front.h $(API) $(LINK) world.h stats.h ../common/json.h collection.h | build
	$(CXX) $(FLAGS) $(PASSERS_TEST_SOURCES) -o $@
passers-test: build/passers-test
	./build/passers-test
.PHONY: passers-test
# The jobs mutants alone (test_mutants.py runs them with every other family in `make test`).
jobs-mutants:
	python3 -B test_mutants.py jobs_test.cpp
jobs-socket-test: build/openstrand-server
	python3 -B test_jobs.py build/openstrand-server
.PHONY: jobs-test jobs-mutants jobs-socket-test

# Focused coverage for the job-like endpoint's optional, strictly boolean liked state.
jobs-likes-test: build/jobs-test
	./build/jobs-test
	python3 -B ../mod/mutants.py --sources "$(JOBS_TEST_SOURCES)" --prefix build/mutant-job-likes- JOB_UNLIKE JOB_LIKE_TYPE JOB_BUILD_POLICY && echo KILLED 3 job like and building mutants
.PHONY: jobs-likes-test

# Focused hostile job protections, without the unrelated server mutant families.
hostile-test: build/jobs-test build/broadcast-test
	./build/jobs-test
	./build/broadcast-test
	python3 -B ../mod/mutants.py --sources "$(JOBS_TEST_SOURCES)" --prefix build/mutant-hostile-jobs- JOB_HOSTILE_POLICY JOB_HOSTILE_ALONE JOB_SCORE_BOUNDS JOB_HOSTILE_RULES
	python3 -B ../mod/mutants.py --sources "broadcast_test.cpp relay.cpp ../core/broadcast_client.cpp ../core/core.cpp" --prefix build/mutant-hostile-relay- RELAY_HOSTILE_POLICY RELAY_HOSTILE_RATE RELAY_HOSTILE_CONVOY RELAY_HOSTILE_REACH RELAY_HOSTILE_FRIENDS RELAY_HOSTILE_ACTION
.PHONY: hostile-test

# Cases changed (kind 80, the case ledger's poke): the relay's fan-out and rate, with their mutants.
casepoke-test: build/broadcast-test
	./build/broadcast-test
	python3 -B ../mod/mutants.py --sources "broadcast_test.cpp relay.cpp ../core/broadcast_client.cpp ../core/core.cpp" --prefix build/mutant-casepoke- RELAY_POKE_RATE RELAY_POKE_HIDDEN RELAY_POKE_REACH BCAST_CLIENT_POKE_RATE && echo KILLED 4 case poke mutants
.PHONY: casepoke-test

# The web job editor of the dashboard (dashboard_editor.h, ../docs/reference/features/jobs.md "The web job editor"): the browser token
# publishes a job (and does nothing else in the job API); the editor's JavaScript port of the job code is held to the answers of
# the C++ code itself (job_vectors.cpp writes them for the cases of job_vectors.py), with its own mutants.
build/job-vectors: job_vectors.cpp $(JOBS) ../common/json.h | build
	$(CXX) $(FLAGS) job_vectors.cpp ../mod/jobs.cpp ../mod/raid.cpp ../mod/picks.cpp ../common/characters.cpp ../mod/route.cpp $(MONO) -o $@
build/job_editor_vectors.json: build/job-vectors job_vectors.py
	python3 -B job_vectors.py build/job-vectors $@
job-editor-test: build/jobs-test build/job_editor_vectors.json
	./build/jobs-test
	@if command -v node >/dev/null 2>&1; then node test_job_editor.js build/job_editor_vectors.json; else echo "node not found: the job editor's page logic check skipped"; fi
	python3 -B ../mod/mutants.py --sources "$(JOBS_TEST_SOURCES)" --prefix build/mutant-job-editor- JOB_DASH_ANY JOB_DASH_EXPIRED JOB_DASH_OFF JOB_DASH_POLICY && echo KILLED 4 job editor mutants
.PHONY: job-editor-test

# What each binary was really made of (tools/objcache.py --deps writes build/X.d beside build/X): an edited header makes every
# binary old that read it, whether or not its rule above names it.
DEPS := $(if $(OBJCACHE),$(wildcard build/*.d build/*/*.d))
$(DEPS): ;
# One without such a file tells nothing about its headers and is made again: once, or every time with OBJCACHE= (which writes none).
$(filter-out $(DEPS:.d=) build/mutant-%,$(wildcard build/*-test build/*.dll build/*.so build/*.exe build/*.o)): FORCE
-include $(DEPS)
