.DEFAULT_GOAL := test
# The coop-anything playbook (https://github.com/cranebeaker/coop-anything), for its fuzzer. Default: a checkout named
# coop-anything next to this repository's main checkout (worktrees share it). CI and other layouts pass HUB=<path>.
HUB_NEXT_TO := $(dir $(shell git -C .. rev-parse --path-format=absolute --git-common-dir 2>/dev/null))
HUB ?= $(abspath $(if $(HUB_NEXT_TO),$(HUB_NEXT_TO)..,../..)/coop-anything)
CXX ?= g++
MINGW ?= x86_64-w64-mingw32-g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror
FUZZ := $(HUB)/tools/fuzz
BUILD := build

$(BUILD):
	mkdir -p $@
$(FUZZ)/%:
	@echo "core: $@ is missing. Clone https://github.com/cranebeaker/coop-anything and pass HUB=<path to it>." >&2; exit 1
$(BUILD)/core.o $(BUILD)/tests $(BUILD)/core-win64.o: ../common/hash.h   # the wire checksum
$(BUILD)/core.o: core.cpp core.h build_id.h | $(BUILD)
	$(CXX) $(CXXFLAGS) -c core.cpp -o $@
$(BUILD)/net.o: $(FUZZ)/src/net.cpp $(FUZZ)/include/coopfuzz/net.h $(FUZZ)/include/coopfuzz/rng.h | $(BUILD)
	$(CXX) $(CXXFLAGS) -I$(FUZZ)/include -c $< -o $@
$(BUILD)/tests: tests/test.cpp core.cpp core.h build_id.h $(BUILD)/net.o | $(BUILD)
	$(CXX) $(CXXFLAGS) -DDS_TESTING -I$(FUZZ)/include tests/test.cpp core.cpp $(BUILD)/net.o -o $@
# The core's own tests (core-test), then the mod's host tests, which build on the core.
test: core-test
	$(MAKE) -C ../mod test
core-test: check-build $(BUILD)/core.o $(BUILD)/tests environment-test animation-test enemies-test relay-test seal-test keyschedule-test handshake-test session-test dispatch-test sealed-client-test broadcast-test netstats-test
	python3 tests/run.py $(BUILD)/tests
$(BUILD)/core-win64.o: core.cpp core.h build_id.h | $(BUILD)
	$(MINGW) $(CXXFLAGS) -c core.cpp -o $@
mingw: check-build $(BUILD)/core-win64.o
sanitize: check-build | $(BUILD)
	$(CXX) -std=c++17 -O1 -g -Wall -Wextra -DDS_TESTING -fsanitize=address,undefined -fno-omit-frame-pointer -I$(FUZZ)/include tests/test.cpp core.cpp $(FUZZ)/src/net.cpp -o $(BUILD)/tests-sanitize
	python3 tests/run.py $(BUILD)/tests-sanitize
clean:
	rm -rf $(BUILD)
check-build:
	python3 build_id.py
.PHONY: test core-test mingw sanitize clean check-build

$(BUILD)/environment-tests: tests/environment.cpp core.cpp core.h build_id.h $(BUILD)/net.o | $(BUILD)
	$(CXX) $(CXXFLAGS) -DDS_TESTING -I$(FUZZ)/include tests/environment.cpp core.cpp $(BUILD)/net.o -o $@
environment-test: $(BUILD)/environment-tests
	python3 tests/environment_run.py $(BUILD)/environment-tests
.PHONY: environment-test

$(BUILD)/animation-tests: tests/animation.cpp core.cpp core.h build_id.h $(BUILD)/net.o | $(BUILD)
	$(CXX) $(CXXFLAGS) -DDS_TESTING -I$(FUZZ)/include tests/animation.cpp core.cpp $(BUILD)/net.o -o $@
animation-test: $(BUILD)/animation-tests
	python3 tests/environment_run.py $(BUILD)/animation-tests animationRange animationPose
.PHONY: animation-test

$(BUILD)/enemies-tests: tests/enemies.cpp core.cpp core.h build_id.h $(BUILD)/net.o | $(BUILD)
	$(CXX) $(CXXFLAGS) -DDS_TESTING -I$(FUZZ)/include tests/enemies.cpp core.cpp $(BUILD)/net.o -o $@
enemies-test: $(BUILD)/enemies-tests
	python3 tests/environment_run.py $(BUILD)/enemies-tests enemiesRange
.PHONY: enemies-test

# The relay envelope (relay.h, header only), with a mutant for every refusal.
$(BUILD)/relay-tests: tests/relay.cpp relay.h | $(BUILD)
	$(CXX) $(CXXFLAGS) tests/relay.cpp -o $@
relay-test: $(BUILD)/relay-tests
	./$(BUILD)/relay-tests
	python3 -B ../mod/mutants.py --sources tests/relay.cpp --prefix $(BUILD)/mutant- RELAY_WIRE_VERSION RELAY_WIRE_LENGTH RELAY_WIRE_RANGE RELAY_WIRE_TEXT
	@echo relay mutants killed: 4
.PHONY: relay-test

# The sealed envelope's framing and replay window (seal.h, the transport-security design on the design/st-transport branch): the layout of every
# kind, truncation and extension, each header field, the Appendix A window table with its exact reasons, the check ->
# authenticate -> mark order, and reordering against a simple set. The tag's meaning is the caller's (AEAD is a later
# stage), so a changed body is still a well-formed frame; each refusal above has a mutant.
$(BUILD)/seal-tests: tests/seal.cpp seal.h | $(BUILD)
	$(CXX) $(CXXFLAGS) tests/seal.cpp -o $@
seal-test: $(BUILD)/seal-tests
	./$(BUILD)/seal-tests
	python3 -B ../mod/mutants.py --sources tests/seal.cpp --prefix $(BUILD)/mutant- SEAL_MAGIC SEAL_VERSION SEAL_KIND SEAL_FLAGS SEAL_TRUNCATE SEAL_OVERSIZE SEAL_COUNTER_ZERO SEAL_COUNTER_LIMIT SEAL_HANDSHAKE_COUNTER SEAL_WINDOW_NONE SEAL_WINDOW_EDGE SEAL_WINDOW_CLEAR SEAL_WINDOW_DUPLICATE SEAL_WINDOW_MARK_FIRST
	@echo seal mutants killed: 14
.PHONY: seal-test

# The NK handshake's X25519/transcript key schedule (keyschedule.h, the transport-security design on the
# design/st-transport branch): the Appendix A primitives and handshake through both roles, all-zero and low-order
# points, wrong headers, ciphertext sizes, keys and phases, the wiping of secret intermediates, and mutants.
KEYSCHEDULE_SRC := tests/keyschedule.cpp ../vendor/monocypher/monocypher.c
$(BUILD)/keyschedule-tests: $(KEYSCHEDULE_SRC) keyschedule.h seal.h ../vendor/monocypher/monocypher.h | $(BUILD)
	$(CXX) $(CXXFLAGS) $(KEYSCHEDULE_SRC) -o $@
keyschedule-test: $(BUILD)/keyschedule-tests
	./$(BUILD)/keyschedule-tests
	python3 -B ../mod/mutants.py --sources "$(KEYSCHEDULE_SRC)" --prefix $(BUILD)/mutant-ks- HS_ZERO_SHARED HS_KEYS_SWAPPED HS_HEADER HS_SIZE HS_PHASE HS_NO_HEADER HS_NO_CIPHERTEXT
	@echo keyschedule mutants killed: 7
.PHONY: keyschedule-test

# The NK handshake's fixed P1/P2 plaintexts and authenticated INIT/REPLY seal/open (handshake.h, the
# transport-security design on the design/st-transport branch): the Appendix A P1/P2, c1, c2 and first DATA
# datagram, the full handshake through both roles, every ciphertext byte tampered, wrong sizes/phases/encodings,
# the nonce counter and associated data, bounded lengths and secret wiping.
HANDSHAKE_SRC := tests/handshake.cpp ../vendor/monocypher/monocypher.c
$(BUILD)/handshake-tests: $(HANDSHAKE_SRC) handshake.h keyschedule.h seal.h ../vendor/monocypher/monocypher.h | $(BUILD)
	$(CXX) $(CXXFLAGS) $(HANDSHAKE_SRC) -o $@
handshake-test: $(BUILD)/handshake-tests
	./$(BUILD)/handshake-tests
	python3 -B ../mod/mutants.py --sources "$(HANDSHAKE_SRC)" --prefix $(BUILD)/mutant-hs- HS_AUTH_SKIP HS_NO_WIPE_ON_FAIL HS_NONCE_COUNTER HS_AAD_NONE HS_P1_SIZE HS_P1_PADDING HS_P1_ROLE HS_P2_SIZE HS_P2_PADDING HS_OPEN_ADVANCE_ON_FAIL HS_CIPHER_SIZE HS_NO_P1_WIPE
	@echo handshake mutants killed: 12
.PHONY: handshake-test

# The authenticated DATA datagram and its session replay window (session.h, the transport-security design on the
# design/st-transport branch): the Appendix A first DATA datagram through a session established from the full NK
# handshake, direction and session-index binding, strict inner and frame lengths, nonce/counter limits and no reuse,
# the replay window and reordering, authenticate before the window moves, every byte flipped and one-byte cuts and
# extensions refused, the header as associated data, refusals before the tag, and an unestablished session.
SESSION_SRC := tests/session.cpp ../vendor/monocypher/monocypher.c
$(BUILD)/session-tests: $(SESSION_SRC) session.h handshake.h keyschedule.h seal.h ../vendor/monocypher/monocypher.h | $(BUILD)
	$(CXX) $(CXXFLAGS) $(SESSION_SRC) -o $@
session-test: $(BUILD)/session-tests
	./$(BUILD)/session-tests
	python3 -B ../mod/mutants.py --sources "$(SESSION_SRC)" --prefix $(BUILD)/mutant-sd- SEALED_READY SEALED_LENGTH SEALED_KIND SEALED_INDEX SEALED_DIRECTION SEALED_AAD_NONE SEALED_COUNTER SEALED_NONCE_REUSE SEALED_REPLAY_NONE SEALED_REPLAY_MARK_FIRST
	@echo session mutants killed: 10
.PHONY: session-test

# The server side of the version 4 sealed transport, without a socket (dispatch.h, the transport-security design on the
# design/st-transport branch): the Appendix A handshake and first DATA datagram through the dispatcher byte for byte,
# the INIT/REPLY/DATA lifecycle with the injected clock, randomness and credential validator, authentication before
# the peer identity, the clock window and its REFUSE, the bounded client-key cache, malformed/stale inputs, one session
# per player, the bounded table, the pending and live timers, DATA replay/reordering/lock-out and the source address
# reported without a roaming decision. Each protection has a mutant.
DISPATCH := tests/dispatch.cpp ../vendor/monocypher/monocypher.c
$(BUILD)/dispatch-tests: $(DISPATCH) dispatch.h session.h handshake.h keyschedule.h seal.h ../vendor/monocypher/monocypher.h | $(BUILD)
	$(CXX) $(CXXFLAGS) $(DISPATCH) -o $@
dispatch-test: $(BUILD)/dispatch-tests
	./$(BUILD)/dispatch-tests
	python3 -B ../mod/mutants.py --sources "$(DISPATCH)" --prefix $(BUILD)/mutant-dp- DISPATCH_PARSE DISPATCH_KIND DISPATCH_CLOCK DISPATCH_CLOCK_FUTURE DISPATCH_CACHE DISPATCH_CACHE_FIRST DISPATCH_CACHE_EXPIRY DISPATCH_TOKEN DISPATCH_VALIDATE_BEFORE_AUTH DISPATCH_PLAYER_ZERO DISPATCH_INIT_INDEX_ZERO DISPATCH_DATA_AUTH DISPATCH_SESSION_CAP DISPATCH_DUPLICATE DISPATCH_PENDING_TTL DISPATCH_LIVE_TTL DISPATCH_LIVE_ON_DATA DISPATCH_INDEX_ZERO DISPATCH_REFUSE_TIME DISPATCH_REPLY_INDEX DISPATCH_SEND_NO_SESSION DISPATCH_SEND_ADDRESS DISPATCH_SEND_PLAINTEXT DISPATCH_SEND_FAIL_PLAINTEXT
	@echo dispatch mutants killed: 24
.PHONY: dispatch-test

# The client side of the version 4 sealed transport, without a socket (sealed_client.h), tested against the real server
# dispatcher oracle (dispatch.h): Appendix A INIT/REPLY/DATA byte for byte, injected clock/random/keySource/validateP2
# and send/deliver hooks, bounded pending retries with fresh indexes and ephemeral keys, REFUSE handling and forged
# REFUSE resistance, stale address and index refusal, replay and forged-counter lockout refusal, plaintext refusal,
# never falling back to plaintext, session silence/lifetime expiry, and close(). Each protection has a mutant.
SEALED_CLIENT := tests/sealed_client.cpp ../vendor/monocypher/monocypher.c
$(BUILD)/sealed-client-tests: $(SEALED_CLIENT) sealed_client.h dispatch.h broadcast.h relay.h session.h handshake.h keyschedule.h seal.h ../vendor/monocypher/monocypher.h | $(BUILD)
	$(CXX) $(CXXFLAGS) $(SEALED_CLIENT) -o $@
sealed-client-test: $(BUILD)/sealed-client-tests
	./$(BUILD)/sealed-client-tests
	python3 -B ../mod/mutants.py --sources "$(SEALED_CLIENT)" --prefix $(BUILD)/mutant-sc- CLIENT_ADDRESS CLIENT_CLOSE CLIENT_DATA_AUTH CLIENT_DATA_REPLAY CLIENT_INDEX_ZERO CLIENT_INNER_ENVELOPE CLIENT_KEY_SOURCE CLIENT_KIND CLIENT_LIFETIME CLIENT_PARSE CLIENT_PENDING_TIMEOUT CLIENT_PLAINTEXT_IN CLIENT_REFUSE_INDEX CLIENT_REFUSE_STATE CLIENT_REPLY_CORRUPT_PENDING CLIENT_REPLY_INDEX CLIENT_REPLY_STATE CLIENT_RETRY_CAP CLIENT_RETRY_FRESH CLIENT_SEND_FAIL_PLAINTEXT CLIENT_SEND_NOT_LIVE CLIENT_SEND_PLAINTEXT CLIENT_SERVER_INDEX_ZERO CLIENT_SESSION_TIMEOUT CLIENT_VALIDATE_BEFORE_AUTH CLIENT_VALIDATE_P2
	@echo sealed-client mutants killed: 26
.PHONY: sealed-client-test

# The broadcast envelope (broadcast.h, envelope version 2) and the player's side of it (broadcast_client.*): every
# refusal and every check the player's side makes per source, each with a mutant.
BROADCAST := tests/broadcast.cpp broadcast_client.cpp core.cpp
$(BUILD)/broadcast-tests: $(BROADCAST) broadcast_client.h broadcast.h relay.h core.h build_id.h | $(BUILD)
	$(CXX) $(CXXFLAGS) $(BROADCAST) -o $@
broadcast-test: $(BUILD)/broadcast-tests
	./$(BUILD)/broadcast-tests
	python3 -B ../mod/mutants.py --sources "$(BROADCAST)" --prefix $(BUILD)/mutant- BCAST_WIRE_VERSION BCAST_WIRE_LENGTH BCAST_WIRE_RANGE BCAST_WIRE_FRAME BCAST_CLIENT_STRANGER BCAST_CLIENT_ORDER BCAST_CLIENT_CLOCK BCAST_CLIENT_GAP BCAST_CLIENT_STALE_STATE BCAST_CLIENT_TELEPORT BCAST_CLIENT_SPEED BCAST_CLIENT_REBASE BCAST_CLIENT_RESEND BCAST_CLIENT_DELAY BCAST_CLIENT_ROSE BCAST_CLIENT_STREAM BCAST_CLIENT_JUMP BCAST_WIRE_SHOW BCAST_WIRE_FIGHT BCAST_CLIENT_FIGHT_SOURCE BCAST_CLIENT_FIGHT_ORDER BCAST_WIRE_MARK BCAST_CLIENT_MARK_RATE BCAST_CLIENT_MARK_STRANGER BCAST_WIRE_SIGNAL BCAST_CLIENT_SIGNAL_RATE BCAST_CLIENT_SIGNAL_TARGET BCAST_WIRE_SCAN BCAST_CLIENT_SCAN_APART BCAST_STATS_ALONE BCAST_WIRE_STEER BCAST_CLIENT_STEER_RATE BCAST_CLIENT_STEER_STRANGER BCAST_WIRE_JOB BCAST_CLIENT_JOB_RATE BCAST_WIRE_ACT BCAST_CLIENT_ACT_RATE BCAST_CLIENT_ACT_ORDER BCAST_CLIENT_SHOT_RATE BCAST_CLIENT_SHOT_ORDER BCAST_CLIENT_SOUND_RATE BCAST_CLIENT_SOUND_ORDER BCAST_CLIENT_DRIVE_RATE BCAST_CLIENT_DRIVE_ORDER
	@echo broadcast mutants killed: 42
.PHONY: broadcast-test

# The link's diagnostics (netstats.h, header only): rates, the stats line, the refusals in plain words, the file the game
# writes for the launcher and the checklist after 60 s, each with a mutant.
$(BUILD)/netstats-tests: tests/netstats.cpp netstats.h broadcast.h relay.h | $(BUILD)
	$(CXX) $(CXXFLAGS) tests/netstats.cpp -o $@
netstats-test: $(BUILD)/netstats-tests
	./$(BUILD)/netstats-tests
	python3 -B ../mod/mutants.py --sources tests/netstats.cpp --prefix $(BUILD)/mutant-netstats- NETSTATS_REST NETSTATS_WRAP NETSTATS_STALE NETSTATS_REFUSAL NETSTATS_PARSE NETSTATS_SLOW NETSTATS_IN_USE_AT_ONCE
	@echo netstats mutants killed: 7
.PHONY: netstats-test
