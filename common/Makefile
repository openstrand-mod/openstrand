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
	python3 -B ../mod/mutants.py --sources "shared_test.cpp" --prefix build/mutant-shared- JSON_QUOTE HTTP_LOOSE_LINE HTTP_DUPLICATE HTTP_LENGTH_DIGITS HTTP_CLIENT_DEADLINE UTF8_CONTROLS UTF8_OVERLONG UTF8_CUT FILE_SIZE FILE_UNCHECKED FILE_REMOVE_FIRST
.PHONY: shared-test
test: build/diag-test windows-test shared-test
	./build/diag-test
	python3 -B ../mod/mutants.py --sources "diag_test.cpp ../mod/config.cpp ../core/core.cpp" --prefix build/mutant- DIAG_CHAIN DIAG_REDACT DIAG_PRUNE_CRASH DIAG_PRUNE_ORDER DIAG_PRUNE_SCOPE DIAG_PRUNE_ACTIVE DIAG_CAP DIAG_FLIGHT DIAG_FLIGHT_CAP DIAG_EXCLUSIVE DIAG_PATH DIAG_CLEAN DIAG_REPEAT DIAG_CONFIG DIAG_HOST DIAG_KEY
windows-test: | build
	python3 -B test_windows.py
.PHONY: test windows-test
