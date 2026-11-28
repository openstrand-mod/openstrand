.PHONY: test all test-base test-core test-mod test-launcher test-world status status-check
# One group at a time, in this order, even under make -j (each group runs its mutants side by side already).
.NOTPARALLEL:
# Game-free: the presence core (simulator, fuzzer, mutants), the mod adapter and every proxy protection with its mutant.
# CI runs each group below as its own job (.github/workflows/ci.yml) and splits the mod's tests with SHARD=i/n.
test: test-base test-core test-mod test-launcher test-world
test-base:
	python3 -B tools/test_status.py
	$(MAKE) status-check
	python3 -B tools/test_diag.py
	python3 -B tools/test_objcache.py
	$(MAKE) -C common test
	python3 -B tools/test_make_test_saves.py
	cd mod && python3 -B -m unittest -q test_find_message_calls
	$(MAKE) -C mod discovery-test
	$(MAKE) -C redirect test
	$(MAKE) -C dist test           # Setup's core with its mutants, release.sh on stand-in binaries
	cd mod && python3 -B -m unittest -q test_analyse_presence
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
