.PHONY: test all test-base test-core test-mod test-launcher test-world status status-check test-par test-changed test-quick
# One group at a time, in this order, even under make -j (each group runs its mutants side by side already).
.NOTPARALLEL:
# Game-free: the presence core (simulator, fuzzer, mutants), the mod adapter and every proxy protection with its mutant.
# CI runs each group below as its own job (.github/workflows/ci.yml) and splits the mod's tests with SHARD=i/n.
test: test-base test-core test-mod test-launcher test-world
test-base: base-status base-status-check base-featuretext base-diag base-objcache base-common base-testsaves base-findcalls base-discovery base-redirect base-dist base-presence base-dskit base-storydata
# One target per step so tools/test_par.py can run them side by side (this Makefile stays .NOTPARALLEL for a plain make -j).
.PHONY: base-status base-status-check base-featuretext base-diag base-objcache base-common base-testsaves base-findcalls base-discovery base-redirect base-dist base-presence base-dskit base-storydata
base-status:
	python3 -B tools/test_status.py
	python3 -B tools/release_notes_links.py
	python3 -B tools/test_check_doc_links.py
	python3 -B tools/check_doc_links.py
base-status-check:
	$(MAKE) status-check
base-featuretext:
	python3 -B tools/test_featuretext.py
base-diag:
	python3 -B tools/test_diag.py
base-objcache:
	python3 -B tools/test_objcache.py
	python3 -B tools/test_test_cache.py
	python3 -B tools/test_testports.py
	python3 -B tools/test_story_state.py
	python3 -B tools/test_buildmap_pins.py
	python3 -B tools/test_buildmap.py
	python3 -B tools/test_structmap.py
base-common:
	$(MAKE) -C common test
base-testsaves:
	python3 -B tools/test_make_test_saves.py
base-findcalls:
	cd mod && python3 -B -m unittest -q test_find_message_calls
	cd mod && python3 -B -m unittest -q test_mutants_select
	cd mod && python3 -B -m unittest -q test_tick_calls
base-discovery:
	$(MAKE) -C mod discovery-test
base-redirect:
	$(MAKE) -C redirect test
base-dist:
	$(MAKE) -C dist test           # Setup's core with its mutants, release.sh on stand-in binaries
base-presence:
	cd mod && python3 -B -m unittest -q test_analyse_presence
base-dskit:
	python3 -B tools/dskit/kit/runtests.py -j 2   # the live-test kit's game-free tests (tools/dskit/README.md)
base-storydata:
	python3 -B tools/test_story_data.py   # data/story: the format check with its mutants (data/story/README.md)
test-core:
	$(MAKE) -C core core-test
# The mod's host tests; SHARD=2/4 runs the second of four parts (tools/make_shard.py).
test-mod:
	@if [ -n "$(SHARD)" ]; then targets=$$(python3 -B tools/make_shard.py mod test $(SHARD)) || exit 1; \
	 else targets=test; fi; echo "make -C mod $$targets"; $(MAKE) -C mod $$targets
test-launcher:
	$(MAKE) -C launcher test
test-world:
	$(MAKE) -C world test
# The same tests side by side (tools/test_par.py; docs/VERIFICATION.md "Running the game-free tests fast"):
#   make test-par JOBS=3        every unit, JOBS at a time, shared files built once, one summary
#   make test-changed           only the suites whose inputs changed since they last passed (FORCE=1 runs all)
#   make test-quick             test-changed with MUTANT_SAMPLE=0.2
# TEST_WRAP="cmd args" puts a command in front of every build and unit (for example a limiter of heavy jobs).
JOBS ?= 3
test-par:
	python3 -B tools/test_par.py --jobs $(JOBS)
test-changed:
	python3 -B tools/test_par.py --jobs $(JOBS) --changed
test-quick:
	MUTANT_SAMPLE=$(or $(MUTANT_SAMPLE),0.2) python3 -B tools/test_par.py --jobs $(JOBS) --changed
# STATUS.md, docs/TASKS.md and the grids in docs/status/, generated from docs/status/*.toml.
status:
	python3 -B tools/status.py
status-check:
	python3 -B tools/status.py --check
# Windows binaries (MinGW): the proxy, the mod, the probes and the mutant DLLs.
all:
	$(MAKE) -C mod all
	$(MAKE) -C redirect all
	$(MAKE) -C launcher all
	$(MAKE) -C world all
