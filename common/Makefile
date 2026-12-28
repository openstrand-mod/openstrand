.DEFAULT_GOAL := test
CXX ?= g++
FLAGS = -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -pthread
build:
	mkdir -p build
build/diag-test: diag_test.cpp diag_log.h ../mod/bugmark.h ../mod/config.cpp ../mod/config.h ../core/core.cpp ../core/core.h ../core/build_id.h | build
	$(CXX) $(FLAGS) diag_test.cpp ../mod/config.cpp ../core/core.cpp -o $@
# The shared helpers (README "Shared code"): HTTP framing and client, FNV-1a, UTF-8, JSON quoting, the atomic file
# write, the random generator, the API names (../core/api.h), and the check that each exists once (../tools/check_shared.py).
SHARED_HEADERS := http.h http_client.h hash.h json.h utf8.h fileio.h random.h win_include.h ../core/api.h
build/shared-test: shared_test.cpp $(SHARED_HEADERS) | build
	$(CXX) $(FLAGS) shared_test.cpp -o $@
shared-test: build/shared-test
	./build/shared-test
	python3 -B ../tools/check_shared.py
	python3 -B ../mod/mutants.py --sources "shared_test.cpp" --prefix build/mutant-shared- JSON_QUOTE HTTP_LOOSE_LINE HTTP_DUPLICATE HTTP_LENGTH_DIGITS HTTP_CLIENT_DEADLINE UTF8_CONTROLS UTF8_OVERLONG UTF8_CUT UTF8_PLAYER FILE_SIZE FILE_UNCHECKED FILE_REMOVE_FIRST FILE_NO_RETRY
.PHONY: shared-test
# The rules both crash recorders share (crash_rules.h): the unfinished dump's name and the exit rule, with 2 mutants.
build/crash-rules-test: crash_rules_test.cpp crash_rules.h test_support.h | build
	$(CXX) $(FLAGS) crash_rules_test.cpp -o $@
crash-rules-test: build/crash-rules-test
	./build/crash-rules-test
	python3 -B ../mod/mutants.py --sources "crash_rules_test.cpp" --prefix build/mutant-crash-rules- CRASH_PARTIAL_PLAIN CRASH_EXIT_RECORDS
.PHONY: crash-rules-test
# The player's language (tongue.h), and every table in ../lang against the list of lines.
build/tongue-test: tongue_test.cpp tongue.cpp tongue.h | build
	$(CXX) $(FLAGS) -DTONGUE_NO_TABLES tongue_test.cpp tongue.cpp -o $@
tongue-test: build/tongue-test
	./build/tongue-test ../lang/*.tsv
	python3 -B ../mod/mutants.py --sources="-DTONGUE_NO_TABLES tongue_test.cpp tongue.cpp" --prefix build/mutant-tongue- TONGUE_CELLS_UNFINISHED && echo KILLED 1 tongue mutant
	python3 -B ../tools/lang.py check
.PHONY: tongue-test
# The player's own keys (ownkeys.h), with 3 mutants.
build/ownkeys-test: ownkeys_test.cpp ownkeys.cpp ownkeys.h test_support.h | build
	$(CXX) $(FLAGS) ownkeys_test.cpp ownkeys.cpp -o $@
ownkeys-test: build/ownkeys-test
	./build/ownkeys-test
	python3 -B ../mod/mutants.py --sources "ownkeys_test.cpp ownkeys.cpp" --prefix build/mutant-ownkeys- OWNKEYS_ANY_LETTER OWNKEYS_NO_EXCHANGE OWNKEYS_ANY_DIGIT && echo KILLED 3 own keys mutants
.PHONY: ownkeys-test
# The character table and the server rule's grammar (characters.h), with 6 mutants.
CHARACTERS_MUTANTS = CHAR_ID_REUSED CHAR_KEY_CASE CHAR_GUID_ORDER CHAR_LIST_UNKNOWN_OK CHAR_LIST_DUP CHAR_SAM_REFUSED CHAR_ARM_SPREAD_IGNORED
build/characters-test: characters_test.cpp characters.cpp characters.h test_support.h | build
	$(CXX) $(FLAGS) characters_test.cpp characters.cpp -o $@
characters-test: build/characters-test
	./build/characters-test
	python3 -B ../mod/mutants.py --sources "characters_test.cpp characters.cpp" --prefix build/mutant-characters- $(CHARACTERS_MUTANTS) && echo KILLED $(words $(CHARACTERS_MUTANTS)) character table mutants
.PHONY: characters-test
test: tongue-test ownkeys-test build/diag-test windows-test shared-test crash-rules-test characters-test
	./build/diag-test
	python3 -B ../mod/mutants.py --sources "diag_test.cpp ../mod/config.cpp ../core/core.cpp" --prefix build/mutant- DIAG_CHAIN DIAG_REDACT DIAG_PRUNE_CRASH DIAG_PRUNE_ORDER DIAG_PRUNE_SCOPE DIAG_PRUNE_ACTIVE DIAG_CAP DIAG_FLIGHT DIAG_FLIGHT_CAP DIAG_EXCLUSIVE DIAG_PATH DIAG_CLEAN DIAG_REPEAT DIAG_CONFIG DIAG_HOST DIAG_KEY
windows-test: | build
	python3 -B test_windows.py
.PHONY: test windows-test
