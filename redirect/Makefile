CXX = x86_64-w64-mingw32-g++
# Compiler launcher (../tools/objcache.py): each source becomes a cached object, so a rebuild compiles only what changed
# and a mutant build (-DMUTANT_X, -DMOD_MUTANT_X) only the files that mention its macro. OBJCACHE= compiles directly.
OBJCACHE ?= python3 -B $(abspath ../tools/objcache.py)
export OBJCACHE
override CXX := $(strip $(OBJCACHE) $(if $(OBJCACHE),--deps) $(CXX))
# The host (Linux) tests through the launcher too.
HOSTCXX := $(strip $(OBJCACHE) $(if $(OBJCACHE),--deps) g++)
FLAGS = -std=c++17 -O2 -Wall -Wextra -D_WIN32_WINNT=0x0602 -static-libgcc -static-libstdc++ -static -Wl,--no-insert-timestamp
ifeq ($(COOP_RELEASE),1)
FLAGS += -DCOOP_RELEASE
endif
# -static: MSYS2's toolchain otherwise links libwinpthread-1.dll dynamically and the binaries fail to start (0xC000007B).
LIBS = -lshell32 -lole32 -luuid -lws2_32 -lwinhttp -lbcrypt -lwinmm
PROXY_SRC = path_map.cpp module_policy.cpp audit_throttle.cpp objects.cpp network_policy.cpp game_service.cpp steam_private.cpp crash_record.cpp test_run.cpp redirect.cpp proxy.cpp ../mod/config.cpp ../mod/comfort.cpp ../mod/flow.cpp ../mod/cargolabels.cpp
PROXY_DEPS = game_service.h steam_private.h ../common/crash_rules.h ../common/fileio.h feature_module.h ../mod/hotload_name.h ../common/diag_log.h ../common/crash_handler.h $(PROXY_SRC) ../mod/config.h redirect.h startup_policy.h release_startup_win.h comfort_win.h ../mod/comfort.h package_win.h hook_list.h module_policy.h audit_throttle.h objects.h network_policy.h thread_trace.h virtual_pad.h virtual_kbm.h frame_cap.h api_lease.h iat_patch.h module_hold.h crash_record.h test_run.h ../mod/game_thread.h ../mod/build_stamps.h ../mod/mod.h
all: build/thread_trace_probe_module.dll build/thread_trace_probe.exe build/d3dcompiler_47.dll build/avrt.dll build/mutant-avrt-forward-broken.dll build/mutant-missing-config-closes.dll build/proxy_fixture.exe build/redirect_probe.exe build/redirect_probe_module.dll build/hooks-disabled.dll build/mutant-queries-unmapped.dll build/mutant-find-unmapped.dll build/mutant-attributes-unmapped.dll build/mutant-net-unhooked.dll build/net_probe.exe build/pad_probe.exe build/research-crash-fault.dll
build:
	mkdir -p build
build/d3dcompiler_47.dll: $(PROXY_DEPS) d3dcompiler_47.def | build
	$(CXX) $(FLAGS) -shared $(PROXY_SRC) d3dcompiler_47.def -o $@ $(LIBS)
AVRT_DEPS = $(PROXY_DEPS) avrt.def avrt_stubs.inc
# Proxy named after a system DLL the game imports but does not ship: installs without replacing a game file.
# AVRT_VERSION_RES: the release's VERSIONINFO resource object (tools/release.sh), empty otherwise.
build/avrt.dll: $(AVRT_DEPS) | build
	$(CXX) $(FLAGS) -DCOOP_PROXY_AVRT -shared $(PROXY_SRC) avrt.def $(AVRT_VERSION_RES) -o $@ $(LIBS)
# The kit's, for the Xbox app's copy (tools/dskit/kit/xboxcopy.py): the player proxy with the scripted gamepad. Never released.
build/testpad-avrt.dll: $(AVRT_DEPS) | build
	$(CXX) $(FLAGS) -DCOOP_PROXY_AVRT -DCOOP_TEST_PAD -shared $(PROXY_SRC) avrt.def -o $@ $(LIBS)
# The proxy's lease on the mod's API (api_lease.h).
build/api-lease-test: api_lease_test.cpp api_lease.h | build
	$(HOSTCXX) -std=c++17 -O2 -Wall -Wextra -Werror -pthread $< -o $@
api-lease-test: build/api-lease-test
	./build/api-lease-test
	python3 -B ../mod/mutants.py --sources "api_lease_test.cpp" --prefix build/mutant-api-lease- API_NO_LEASE && echo KILLED 1 API lease mutant
.PHONY: api-lease-test
test: api-lease-test
# The hooks' re-entry guard (hook_guard.h): a hook that faults and a handler that calls it again must not recurse.
build/hook-guard-test: hook_guard_test.cpp hook_guard.h | build
	$(HOSTCXX) -std=c++17 -O2 -Wall -Wextra -Werror -pthread $< -o $@
hook-guard-test: build/hook-guard-test
	./build/hook-guard-test
	python3 -B ../mod/mutants.py --sources "hook_guard_test.cpp" --prefix build/mutant-hook-guard- HOOK_GUARD_OFF && echo KILLED 1 hook guard mutant
.PHONY: hook-guard-test
test: hook-guard-test
# The lab proxy's trust in this process's staged feature modules (feature_module.h; docs/design/hot-reload.md).
build/feature-module-test: feature_module_test.cpp feature_module.h ../mod/hotload_name.h | build
	$(HOSTCXX) -std=c++17 -O2 -Wall -Wextra -Werror $< -o $@
.PHONY: feature-module-test
feature-module-test: build/feature-module-test
	./build/feature-module-test
	python3 -B ../mod/mutants.py --sources "feature_module_test.cpp" --prefix build/mutant-feature-module- FEATURE_MODULE_PLAYER FEATURE_MODULE_ANY_FOLDER FEATURE_MODULE_ANY_PROCESS && echo KILLED 3 feature module mutants
test: feature-module-test
build/mutant-avrt-forward-broken.dll: $(AVRT_DEPS) | build
	$(CXX) $(FLAGS) -DCOOP_PROXY_AVRT -DMUTANT_FORWARD_BROKEN -shared $(PROXY_SRC) avrt.def -o $@ $(LIBS)
build/mutant-missing-config-closes.dll: $(AVRT_DEPS) | build
	$(CXX) $(FLAGS) -DCOOP_PROXY_AVRT -DMUTANT_MISSING_CONFIG_CLOSES -shared $(PROXY_SRC) avrt.def -o $@ $(LIBS)
build/proxy_fixture.exe: proxy_fixture.cpp | build
	$(CXX) $(FLAGS) $< -o $@ -lavrt -lole32 -luuid
# Research only (never the default proxy): the crash recorder's stamp-guarded forced fault (crash_record.cpp).
build/research-crash-fault.dll: $(PROXY_DEPS) d3dcompiler_47.def | build
	$(CXX) $(FLAGS) -DCRASH_RECORD_RESEARCH -shared $(PROXY_SRC) d3dcompiler_47.def -o $@ $(LIBS)
build/hooks-disabled.dll: $(PROXY_DEPS) | build
	$(CXX) $(FLAGS) -DMUTANT_HOOKS_DISABLED -shared $(PROXY_SRC) -o $@ $(LIBS)
build/mutant-queries-unmapped.dll: $(PROXY_DEPS) | build
	$(CXX) $(FLAGS) -DMUTANT_QUERY_READS -shared $(PROXY_SRC) -o $@ $(LIBS)
build/mutant-find-unmapped.dll: $(PROXY_DEPS) | build
	$(CXX) $(FLAGS) -DMUTANT_NO_FIND -shared $(PROXY_SRC) -o $@ $(LIBS)
build/mutant-attributes-unmapped.dll: $(PROXY_DEPS) | build
	$(CXX) $(FLAGS) -DMUTANT_NO_ATTRIBUTES -shared $(PROXY_SRC) -o $@ $(LIBS)
build/mutant-net-unhooked.dll: $(PROXY_DEPS) | build
	$(CXX) $(FLAGS) -DMUTANT_NET_UNHOOKED -shared $(PROXY_SRC) -o $@ $(LIBS)
build/net_probe.exe: net_probe.cpp | build
	$(CXX) $(FLAGS) -municode $< -o $@ $(LIBS)
build/redirect_probe.exe: redirect_probe.cpp | build
	$(CXX) $(FLAGS) -municode $< -o $@ $(LIBS)
build/redirect_probe_module.dll: redirect_probe.cpp | build
	$(CXX) $(FLAGS) -DPROBE_LIBRARY -shared $< -o $@ $(LIBS)
build/thread-trace-test: thread_trace_test.cpp thread_trace.h | build
	$(HOSTCXX) -std=c++17 -O2 -Wall -Wextra -Werror -pthread $< -o $@
thread-trace-test: build/thread-trace-test
	./build/thread-trace-test
	@for mutant in TRACE_DEPTH TRACE_RATE TRACE_CAP TRACE_PUBLISH; do \
	 $(HOSTCXX) -std=c++17 -O2 -pthread -DMUTANT_$$mutant thread_trace_test.cpp -o build/mutant-$$mutant || exit 1; \
	 ./build/mutant-$$mutant >build/mutant-$$mutant.log 2>&1; code=$$?; \
	 if test $$code -ne 1 || ! grep -q 'trace oracle' build/mutant-$$mutant.log; then echo "SURVIVED or crashed $$mutant ($$code)"; exit 1; fi; done
	python3 -B -m unittest -q test_read_thread_trace
.PHONY: thread-trace-test
# Native Windows (WSL interop): concurrent import writes on one page; the unlocked mutant must fault.
iat-race-test: iat_patch.h iat_race_test.cpp | build
	$(CXX) $(FLAGS) iat_race_test.cpp -o build/iat-race-test.exe
	$(CXX) $(FLAGS) -DMUTANT_IAT_UNLOCKED iat_race_test.cpp -o build/mutant-iat-unlocked.exe
	@./build/iat-race-test.exe >/dev/null 2>&1; code=$$?; if test $$code -eq 126 -o $$code -eq 127; then echo "iat-race-test: no Windows interop, skipped"; exit 0; fi; \
	 ./build/iat-race-test.exe || exit 1; \
	 for i in 1 2 3; do ./build/mutant-iat-unlocked.exe >/dev/null 2>&1; code=$$?; \
	 if test $$code -ne 3 -a $$code -ne 1; then echo "SURVIVED IAT_UNLOCKED (exit $$code, run $$i)"; exit 1; fi; done
.PHONY: iat-race-test
# Native Windows (WSL interop): a DLL is loaded and freed in a loop while toolhelp snapshots are walked the way
# patch_all walks them. The run must see listed modules gone before the read; the unheld mutant must fault on one.
module-hold-test: module_hold.h module_hold_test.cpp | build
	$(CXX) $(FLAGS) -DHOLD_TEST_LIBRARY -shared module_hold_test.cpp -o build/module_hold_test_module.dll
	$(CXX) $(FLAGS) module_hold_test.cpp -o build/module-hold-test.exe
	$(CXX) $(FLAGS) -DMUTANT_MODULE_UNHELD module_hold_test.cpp -o build/mutant-module-unheld.exe
	@./build/module-hold-test.exe --interop-check >/dev/null 2>&1; code=$$?; if test $$code -eq 126 -o $$code -eq 127; then echo "module-hold-test: no Windows interop, skipped"; exit 0; fi; \
	 ./build/module-hold-test.exe || exit 1; \
	 ./build/mutant-module-unheld.exe >/dev/null 2>build/mutant-module-unheld.log; code=$$?; \
	 if test $$code -ne 3 -a $$code -ne 4; then echo "SURVIVED MODULE_UNHELD (exit $$code)"; cat build/mutant-module-unheld.log; exit 1; fi
.PHONY: module-hold-test
# Native Windows (WSL interop): the avrt.dll proxy loads first, forwards, initialises the redirect; two negative controls
# (no proxy, and a mutant with broken forwarding) must fail the same fixture.
# Exit trace and audio mute (test_run.h): a proxy that traces nothing, and one that never puts its hook in place.
TESTRUN_MUTANTS = build/mutant-testrun-no-trace.dll build/mutant-testrun-no-patch.dll
build/mutant-testrun-no-trace.dll: $(AVRT_DEPS) | build
	$(CXX) $(FLAGS) -DCOOP_PROXY_AVRT -DMUTANT_TESTRUN_NO_TRACE -shared $(PROXY_SRC) avrt.def -o $@ $(LIBS)
build/mutant-testrun-no-patch.dll: $(AVRT_DEPS) | build
	$(CXX) $(FLAGS) -DCOOP_PROXY_AVRT -DMUTANT_TESTRUN_NO_PATCH -shared $(PROXY_SRC) avrt.def -o $@ $(LIBS)
# The starts of the normal game (comfort_win.h) run with the library they load, ../mod/build/comfort.dll.
../mod/build/comfort.dll: FORCE
	$(MAKE) -C ../mod build/comfort.dll
FORCE:
avrt-proxy-test: build/avrt.dll build/mutant-avrt-forward-broken.dll build/proxy_fixture.exe $(TESTRUN_MUTANTS) ../mod/build/comfort.dll
	python3 -B -m unittest -q test_gen_proxy_stubs test_exit_safe
	@./build/proxy_fixture.exe >/dev/null 2>&1; code=$$?; if test $$code -eq 126 -o $$code -eq 127; then echo "avrt-proxy-test: no Windows interop, skipped"; exit 0; fi; \
	 w=$$(wslpath "$$(cmd.exe /c 'echo %TEMP%' 2>/dev/null | tr -d '\r')") && \
	 python3 -B test_proxy_windows.py --work-dir "$$w" --fixture build/proxy_fixture.exe --proxy build/avrt.dll --mutant build/mutant-avrt-forward-broken.dll --comfort ../mod/build/comfort.dll --test-run-mutants $(TESTRUN_MUTANTS) >build/avrt-proxy-test.log || { cat build/avrt-proxy-test.log; exit 1; }
.PHONY: avrt-proxy-test
# What a co-op start may ask of the game's own online service (game_service.h), through the real proxy and Windows' own HTTP client.
build/mutant-service-all-calls.dll: $(AVRT_DEPS) | build
	$(CXX) $(FLAGS) -DCOOP_PROXY_AVRT -DMUTANT_SERVICE_ALL_CALLS -shared $(PROXY_SRC) avrt.def -o $@ $(LIBS)
service-proxy-test: build/avrt.dll build/net_probe.exe build/mutant-service-all-calls.dll
	@./build/net_probe.exe >/dev/null 2>&1; code=$$?; if test $$code -eq 126 -o $$code -eq 127; then echo "service-proxy-test: no Windows interop, skipped"; exit 0; fi; \
	 w=$$(wslpath "$$(cmd.exe /c 'echo %TEMP%' 2>/dev/null | tr -d '\r')") && \
	 python3 -B test_service_windows.py --work-dir "$$w" --probe build/net_probe.exe --proxy build/avrt.dll --mutant build/mutant-service-all-calls.dll
.PHONY: service-proxy-test
test: service-proxy-test
# What the players' own server receives of a player's Steam account (steam_private.h), read from the wire.
build/mutant-steam-ticket.dll: $(AVRT_DEPS) | build
	$(CXX) $(FLAGS) -DCOOP_PROXY_AVRT -DMUTANT_STEAM_TICKET_SENT -shared $(PROXY_SRC) avrt.def -o $@ $(LIBS)
build/mutant-steam-friends.dll: $(AVRT_DEPS) | build
	$(CXX) $(FLAGS) -DCOOP_PROXY_AVRT -DMUTANT_STEAM_FRIENDS_SENT -shared $(PROXY_SRC) avrt.def -o $@ $(LIBS)
steam-proxy-test: build/avrt.dll build/net_probe.exe build/mutant-steam-ticket.dll build/mutant-steam-friends.dll
	@./build/net_probe.exe >/dev/null 2>&1; code=$$?; if test $$code -eq 126 -o $$code -eq 127; then echo "steam-proxy-test: no Windows interop, skipped"; exit 0; fi; \
	 w=$$(wslpath "$$(cmd.exe /c 'echo %TEMP%' 2>/dev/null | tr -d '\r')") && \
	 python3 -B test_steam_windows.py --work-dir "$$w" --probe build/net_probe.exe --proxy build/avrt.dll --mutant build/mutant-steam-ticket.dll --mutant build/mutant-steam-friends.dll
.PHONY: steam-proxy-test
test: steam-proxy-test
# By hand, never in a suite: one request to a public host in the service's place, to see that Windows' own name lookup and connection work behind the hooks.
build/service-outside.dll: $(AVRT_DEPS) | build
	$(CXX) $(FLAGS) -DCOOP_PROXY_AVRT '-DSERVICE_PROBE_TAIL=L".example.com"' -shared $(PROXY_SRC) avrt.def -o $@ $(LIBS)
service-outside-probe: build/service-outside.dll build/net_probe.exe
	w=$$(wslpath "$$(cmd.exe /c 'echo %TEMP%' 2>/dev/null | tr -d '\r')") && python3 -B test_service_windows.py --work-dir "$$w" --probe build/net_probe.exe --proxy build/service-outside.dll --outside www.example.com
.PHONY: service-outside-probe
# Crash and hang recorder (crash_record.h). Host: the pure rules and 3 mutants. Native Windows (WSL interop, no game):
# the fixture exe drives off / handled / handled-dump / unhandled / exit-fault / hang / research (the default build must ignore
# the research command; the research build must record a recovered fault); 6 mutant builds must fail the driver.
CRASH_PROBE_DEPS = crash_record.h crash_record.cpp crash_record_probe.cpp ../common/crash_rules.h ../common/fileio.h
build/crash_record_probe.exe: $(CRASH_PROBE_DEPS) | build
	$(CXX) $(FLAGS) -municode crash_record_probe.cpp crash_record.cpp -o $@
build/crash_record_probe_research.exe: $(CRASH_PROBE_DEPS) | build
	$(CXX) $(FLAGS) -DCRASH_RECORD_RESEARCH -municode crash_record_probe.cpp crash_record.cpp -o $@
build/mutant-crash-%.exe: $(CRASH_PROBE_DEPS) | build
	$(CXX) $(FLAGS) -DMUTANT_CRASH_$* -municode crash_record_probe.cpp crash_record.cpp -o $@
CRASH_WINDOWS_MUTANTS = UNINSTALLED BEHIND NO_CHAIN HANG_SELF EXIT_RECORDS NO_RENAME
crash-record-test: crash_record_test.cpp test_crash_record_windows.py build/crash_record_probe.exe build/crash_record_probe_research.exe $(CRASH_WINDOWS_MUTANTS:%=build/mutant-crash-%.exe) | build
	$(HOSTCXX) -std=c++17 -Wall -Wextra -Werror crash_record_test.cpp -o build/crash-record-test
	./build/crash-record-test
	@python3 -B ../mod/mutants.py --sources "crash_record_test.cpp" CRASH_NO_DEDUPE CRASH_NO_CAP CRASH_FIND_EDGE
	@./build/crash_record_probe.exe --interop-check >/dev/null 2>&1; code=$$?; if test $$code -eq 126 -o $$code -eq 127; then echo "crash-record-test: no Windows interop, Windows part skipped"; exit 0; fi; \
	 test $$code -eq 0 || { echo "crash-record-test: probe does not start ($$code)"; exit 1; }; \
	 python3 -B test_crash_record_windows.py --exe build/crash_record_probe.exe --work build/crash-fixture || exit 1; \
	 python3 -B test_crash_record_windows.py --exe build/crash_record_probe_research.exe --research --case research --work build/crash-fixture-research || exit 1; \
	 for mutant in $(CRASH_WINDOWS_MUTANTS); do \
	 if python3 -B -u test_crash_record_windows.py --exe build/mutant-crash-$$mutant.exe --work build/crash-fixture-mutant >build/mutant-crash-$$mutant.log 2>&1; then echo "SURVIVED CRASH_$$mutant"; exit 1; fi; done
.PHONY: crash-record-test
# Unicode folders (a player's C:\Users\José, a game in D:\Spiele\Ä): the UTF-8 codec (../common/utf8.h), canonical() with
# such names and the start ticket's text (unicode_test.cpp). Host: the portable rules and 6 mutants. Native Windows (WSL
# interop): the system's case table against CompareStringOrdinal for every unit, the codec against Windows' UTF-8, NTFS,
# and a real ticket taken by release_redirect_enabled() in a folder named in four scripts; 2 mutant builds must fail it.
UNICODE_DEPS = unicode_test.cpp path_map.cpp redirect.h startup_policy.h release_startup_win.h package_win.h ../mod/build_stamps.h ../common/utf8.h
unicode-test: $(UNICODE_DEPS) | build
	$(HOSTCXX) -std=c++17 -Wall -Wextra -Werror unicode_test.cpp path_map.cpp -o build/unicode-test
	./build/unicode-test
	@python3 -B ../mod/mutants.py --sources "path_map.cpp unicode_test.cpp" --prefix build/mutant-unicode- UNICODE_FOLD UNICODE_DEVICE UNICODE_SURROGATE UNICODE_LENIENT TICKET_LATIN1 TICKET_ANY_BYTES PACKAGE_ANY_BUILD && echo KILLED 7 unicode mutants
	$(CXX) $(FLAGS) -Werror -DCOOP_PROXY_AVRT unicode_test.cpp path_map.cpp -o build/unicode-test.exe
	$(CXX) $(FLAGS) -DCOOP_PROXY_AVRT -DMUTANT_UNICODE_FOLD unicode_test.cpp path_map.cpp -o build/mutant-unicode-fold.exe
	$(CXX) $(FLAGS) -DCOOP_PROXY_AVRT -DMUTANT_TICKET_LATIN1 unicode_test.cpp path_map.cpp -o build/mutant-unicode-ticket-latin1.exe
	@./build/unicode-test.exe --interop-check >/dev/null 2>&1; code=$$?; if test $$code -eq 126 -o $$code -eq 127; then echo "unicode-test: no Windows interop, Windows part skipped"; exit 0; fi; \
	 test $$code -eq 0 || { echo "unicode-test: the Windows test does not start ($$code)"; exit 1; }; \
	 ./build/unicode-test.exe || exit 1; \
	 for m in fold ticket-latin1; do if ./build/mutant-unicode-$$m.exe >build/mutant-unicode-$$m.log 2>&1; then echo "SURVIVED Windows unicode $$m"; exit 1; fi; done; echo "KILLED 2 Windows unicode mutants"
.PHONY: unicode-test
test: thread-trace-test iat-race-test module-hold-test avrt-proxy-test crash-record-test portable-test unicode-test
portable-test: thread-trace-test | build
	$(HOSTCXX) -std=c++17 -Wall -Wextra -Werror game_service.cpp game_service_test.cpp -o build/game-service-test
	./build/game-service-test
	@python3 -B ../mod/mutants.py --sources "game_service.cpp game_service_test.cpp" SERVICE_HOST_LOOSE SERVICE_AUTH_ANYWHERE SERVICE_UNKNOWN_PASSES SERVICE_LOOPBACK_OPENS SERVICE_PLAIN SERVICE_ALL_CALLS
	$(HOSTCXX) -std=c++17 -Wall -Wextra -Werror steam_private.cpp steam_private_test.cpp -o build/steam-private-test
	./build/steam-private-test
	@python3 -B ../mod/mutants.py --sources "steam_private.cpp steam_private_test.cpp" STEAM_TICKET_SENT STEAM_TOKEN_KEPT STEAM_ID_ALWAYS STEAM_FRIENDS_SENT
	$(HOSTCXX) -std=c++17 -Wall -Wextra -Werror network_policy.cpp game_service.cpp network_test.cpp -o build/network-test
	./build/network-test
	@python3 -B ../mod/mutants.py --sources "network_policy.cpp game_service.cpp network_test.cpp" NET_SERVICE_ALWAYS NET_ALLOW_ALL NET_EXACT_LOOPBACK NET_NO_PEERS NET_ANY_V6 NET_MAPPED_LOCAL NET_NAME_PREFIX NET_NEVER_REFUSE NET_REFUSE_LOG_ONLY NET_PEER_LOOPBACK_LISTED NET_SERVER_UNLISTED NET_STORE_ANY_BUILD NET_STORE_SUFFIX NET_STORE_ANY_ADDRESS NET_STORE_LEARN_ANY NET_STORE_FROM_PEERS NET_STORE_XBOX_NONE NET_STORE_XBOX_LOOSE
	$(HOSTCXX) -std=c++17 -Wall -Wextra -Werror objects.cpp objects_test.cpp -o build/objects-test
	./build/objects-test
	@python3 -B ../mod/mutants.py --sources "objects.cpp objects_test.cpp" OBJECT_NONE OBJECT_ALL OBJECT_CASE OBJECT_PREFIX
	$(HOSTCXX) -std=c++17 -Wall -Wextra -Werror path_map.cpp module_policy.cpp module_test.cpp -o build/module-test
	./build/module-test module_fixture.txt
	@python3 -B ../mod/mutants.py --sources "path_map.cpp module_policy.cpp module_test.cpp" --args "module_fixture.txt" MODULE_NOTICED_ENDS MODULE_CLOSED_OPEN MODULE_LOADED_GOES_ON MODULE_FOREIGN_UNPATCHED MODULE_DISCORD MODULE_ALL MODULE_ROOT MODULE_PATCH MODULE_DEFENDER MODULE_REQUEST MODULE_FLAGS MODULE_NO_PREFIX MODULE_ANY_PREFIX MODULE_DOUBLED MODULE_DOUBLED_ANY MODULE_REASON MODULE_RELEASE_ROOT MODULE_RELEASE_WIDE MODULE_STEAM_APPS_NONE MODULE_REFUSED_STAYS MODULE_STRICT_GOES_ON MODULE_EXTRA_ANY MODULE_EXTRA_FOLDER MODULE_EXTRA_NOT_DLL MODULE_OVERLAY MODULE_PACKAGE_NONE MODULE_PACKAGE_WIDE MODULE_BOUND_OFF MODULE_BOUND_UNPACKAGED MODULE_BOUND_ANY_PACKAGE MODULE_BOUND_DEEP ALIAS_OFF
	$(HOSTCXX) -std=c++17 -Wall -Wextra -Werror path_map.cpp path_test.cpp -o build/path-test
	./build/path-test
	@python3 -B ../mod/mutants.py --sources "path_map.cpp path_test.cpp" GAMEFILE_OFF GAMEFILE_FOLDER GAMEFILE_QUERY DENY ROOT CASE TRAVERSAL PREFIX DEVICE NVROOT REPARSE QUERY_READS QUERY_ROOT0 FIND SUFFIX HEX XUSB_OFF XUSB_ANY_INTERFACE XUSB_ANY_HEAD XUSB_SUFFIX SETTINGS_ANY_KEY SETTINGS_KEPT ALIAS_OFF ALIAS_PREFIX
	$(HOSTCXX) -std=c++17 -Wall -Wextra -Werror hook_list_test.cpp -o build/hook-list-test
	./build/hook-list-test
	@python3 -B ../mod/mutants.py --sources "hook_list_test.cpp" --prefix build/mutant-hooks- NO_FIND NO_ATTRIBUTES
	$(HOSTCXX) -std=c++17 -Wall -Wextra -Werror pad_test.cpp -o build/pad-test
	./build/pad-test
	@python3 -B ../mod/mutants.py --sources "pad_test.cpp" PAD_ANY_NAME PAD_ANY_MODULE PAD_ALL_USERS PAD_STATIC_PACKET
	$(HOSTCXX) -std=c++17 -Wall -Wextra -Werror kbm_test.cpp -o build/kbm-test
	./build/kbm-test
	@python3 -B ../mod/mutants.py --sources "kbm_test.cpp" KBM_ANY_HANDLE KBM_ALWAYS_FOREGROUND KBM_ANY_CALLER KBM_NO_RELEASE KBM_CURSOR_ALWAYS KBM_CURSOR_FLAT KBM_WHEEL_SIGN KBM_WHEEL_REPEAT KBM_POINT_IGNORED KBM_POINT_SCALE KBM_POINT_NO_SETTLE KBM_POINT_NO_LINGER
	$(HOSTCXX) -std=c++17 -Wall -Wextra -Werror frame_cap_test.cpp -o build/frame-cap-test
	./build/frame-cap-test
	@python3 -B ../mod/mutants.py --sources "frame_cap_test.cpp" CAP_FOCUSED CAP_BURST
	$(HOSTCXX) -std=c++17 -Wall -Wextra -Werror test_run_test.cpp -o build/test-run-test
	./build/test-run-test
	@python3 -B ../mod/mutants.py --sources "test_run_test.cpp" TESTRUN_FLAGS_KEPT TESTRUN_NO_SITES TESTRUN_PARSE_ANY TESTRUN_NO_CAP TESTRUN_NO_GHIDRA
	$(HOSTCXX) -std=c++17 -Wall -Wextra -Werror audit_throttle.cpp audit_test.cpp -o build/audit-test
	./build/audit-test
	@python3 -B ../mod/mutants.py --sources "audit_throttle.cpp audit_test.cpp" NO_DEDUP NO_RATE
.PHONY: all test portable-test

build/thread_trace_probe.exe: thread_trace_probe.cpp | build
	$(CXX) $(FLAGS) -municode $< -o $@ -luser32

build/thread_trace_probe_module.dll: thread_trace_probe_module.cpp | build
	$(CXX) $(FLAGS) -shared $< -o $@ -luser32

build/pad_probe.exe: pad_probe.cpp | build
	$(CXX) $(FLAGS) -municode $< -o $@

# What each binary was really made of (tools/objcache.py --deps writes build/X.d beside build/X): an edited header makes every
# binary old that read it, whether or not its rule above names it.
DEPS := $(if $(OBJCACHE),$(wildcard build/*.d build/*/*.d))
$(DEPS): ;
# One without such a file tells nothing about its headers and is made again: once, or every time with OBJCACHE= (which writes none).
$(filter-out $(DEPS:.d=) build/mutant-%,$(wildcard build/*-test build/*.dll build/*.so build/*.exe build/*.o)): FORCE
-include $(DEPS)
