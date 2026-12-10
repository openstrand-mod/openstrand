# tools

Release packaging, test-save pack builder and diagnostics reader scripts for OpenStrand. For contributors and
maintainers.

- Release packaging: `release.sh`, `package.py`, `payload.py`, `mod_manifest.py`, `versioninfo.py`,
  `check_release_package.py`.
- Test saves builder: `make_test_saves.py`, `build_test_saves.sh`; `pack_repairs.py` (the launcher's table of
  checkpoints a released pack shipped damaged).
- Diagnostics reader: `diag_report.py`, `diag_rules.py`, `map_symbols.py`, `minidump.py`.
- Group story state: `story_state.py` records a server's `GET .../coop/story-state` documents and replays a recorded
  file as that endpoint ([design](../docs/design/group-story-state.md#replay-and-recording)).
- Runtime split: `split_mod.py` extracts the feature translation units from an unsplit `mod/mod.cpp` (a branch made before the split);
  [mod build instructions](../mod/README.md#build-and-test) describe reapplication to another branch.

## Build and test

```sh
tools/release.sh <version>               # build release files into local/release/ (publishes nothing)
python3 -B tools/test_diag.py            # diagnostics reader and redaction mutants (also in make test)
python3 -B tools/test_make_test_saves.py # test-save pack builder and mutants (also in make test)
python3 -B tools/test_release.py         # end-to-end release.sh check on stand-in binaries
python3 -B tools/test_split_mod.py       # runtime extraction and branch-edit reapplication
python3 -B tools/test_story_state.py     # story state replay server and recorder (also in make test)
python3 -B tools/test_featuretext.py     # mod/featuretext.h is in step with the launcher's option table (also in make test)
python3 tools/featuretext.py             # regenerate mod/featuretext.h after a change to launcher/options_text.cpp
```

On Windows (game-free): `python tools/test_diag.py --powershell`, `tools/test_setup_windows.ps1` and the
[update-chain release test](../docs/reference/release.md#windows-update-chain-test).

## Documentation

- Release build, test saves and diagnostics reader reference: [docs/reference/release.md](../docs/reference/release.md)
- Player troubleshooting and diagnostics overview: [docs/players/troubleshooting.md](../docs/players/troubleshooting.md)
- Verification records: [docs/verification/tools.md](../docs/verification/tools.md#diagnostics-exporter-reader-and-test-saves)
