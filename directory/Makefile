.DEFAULT_GOAL := all
CXX ?= g++
OBJCACHE ?= python3 -B $(abspath ../tools/objcache.py)
export OBJCACHE
override CXX := $(strip $(OBJCACHE) $(CXX))
FLAGS := -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -pthread
MONO := ../vendor/monocypher/monocypher.c ../vendor/monocypher/monocypher-ed25519.c
CRYPTO := ../world/identity.cpp ../world/signatures.cpp $(MONO)
HEADERS := protocol.h http.h ../world/identity.h ../world/signatures.h ../common/json.h ../common/utf8.h ../common/http.h ../common/http_client.h ../core/api.h ../world/limits.h
SOURCES := protocol_test.cpp protocol.cpp $(CRYPTO)
build:
	mkdir -p build
build/openstrand-directory: main.cpp protocol.cpp http.cpp $(CRYPTO) $(HEADERS) | build
	$(CXX) $(FLAGS) main.cpp protocol.cpp http.cpp $(CRYPTO) -o $@
build/protocol-test: $(SOURCES) $(HEADERS) | build
	$(CXX) $(FLAGS) $(SOURCES) -o $@
all: build/openstrand-directory
directory-test: build/protocol-test
	./build/protocol-test
	python3 -B ../mod/mutants.py --sources "$(SOURCES)" --prefix build/mutant-directory- SIGN_NO_VERIFY SIGN_REPLAY SIGN_WINDOW DIRECTORY_UNSIGNED DIRECTORY_EXPIRY DIRECTORY_ANSWER DIRECTORY_ADDRESS DIRECTORY_RATE DIRECTORY_PUBLIC DIRECTORY_SCHEMA DIRECTORY_OWNER DIRECTORY_PLACE_REGION DIRECTORY_PLACE_VERSION DIRECTORY_PLACE_FULL DIRECTORY_PLACE_LEAST DIRECTORY_PLACE_TIE DIRECTORY_PLACE_HYSTERESIS DIRECTORY_PLACE_RESERVE DIRECTORY_PLACE_HOLD DIRECTORY_GROUP
	@if command -v node >/dev/null 2>&1; then node test_site.js; else echo "node not found: directory site tests skipped"; fi
socket-test: build/openstrand-directory
	$(MAKE) -C ../world build/openstrand-server   # the server under test, never a stale one
	python3 -B test_socket.py build/openstrand-directory ../world/build/openstrand-server
	python3 -B test_region.py build/openstrand-directory ../world/build/openstrand-server
test: directory-test socket-test
clean:
	rm -rf build
.PHONY: all directory-test socket-test test clean
