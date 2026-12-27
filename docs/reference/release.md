# Release packaging and tools

Engineering reference for building OpenStrand releases, packaging test saves and reading diagnostics bundles (`tools/`).
For contributors and maintainers. The install core and diagnostics exporter are documented in
[Installer and diagnostics exporter](installer.md).

- [Release build](#release-build)
- [Test saves pack](#test-saves-pack)
- [Diagnostics reader](#diagnostics-reader)
- [Tests](#tests)
- [Windows update-chain test](#windows-update-chain-test)

## Release build

`tools/release.sh <version>` builds and packages a release into `local/release/` (ignored by git) and publishes
nothing:

1. Runs `make all` with `<version>` embedded in every binary's `VERSIONINFO` (`tools/versioninfo.py`) and in the
   launcher's **More**, **About and help** page.
2. If `SIGN_CMD` is set, signs every `.exe` and `.dll` before hashing and embedding.
3. Stages the package with `tools/package.py` and generates `coop-mod.json` (`tools/mod_manifest.py`).
4. Builds both the payload-less Setup included inside `openstrand-<version>.zip` and the standalone single-file
   `OpenStrand-Setup.exe` with the package embedded (`tools/payload.py`; the executable verifies the embedded
   payload's SHA-256 before unpacking it).
5. If `TEST_SAVES_DIR` is set, runs `tools/build_test_saves.sh` to build the test saves asset.
6. Writes `.sha256` checksum files, `NEXUS-<version>.txt` and `PUBLISH-<version>.txt` (containing the
   `gh release create --prerelease` command with `--notes-file docs/releases/<version>.md`; never executed
   automatically).
7. Verifies the output with `tools/check_release_package.py`.

The launcher's update check downloads `OpenStrand-Setup.exe` and `OpenStrand-Setup.exe.sha256` from the release
([Automatic updates](features/auto-updates.md)). Publish both under exactly those names, and use a tag that is a
version (`v0.3.0`, `v0.4.0-rc.1`; a tag with a pre-release part is offered only to players who opt in).

The notes of the next release are written ahead in `docs/releases/NEXT.md` (none is open right after a release). Before running the build, rename it to
`docs/releases/<version>.md` (`git mv`), replace its `<version>` placeholders and fix the links to it
(`grep -rn "releases/NEXT.md" .`); `tools/package.py` and `tools/test_release.py` expect that name. Start a new
`NEXT.md` after the release.

**The web page behind invites and job links** is `docs/join/index.html`; GitHub Pages shows the copy on the branch `gh-pages` (`join/index.html`). When it changed, copy it there with the release.

**What is new.** Before a new minor version (`x.y.0`) write its points in `launcher/whatsnew.cpp`: the version in `of()`, three to seven points a player
notices, each a short title and one or two sentences, and the same lines in `lang/keys.txt` for the translators. The launcher shows them once
after the update and any time under **More**; `tools/release.sh` stops while they are still those of the version before. A patch (`x.y.1`) keeps them.

## Test saves pack

Test saves are distributed as a separate release asset (`openstrand-test-saves-<version>.zip`) and are never
committed to git.

```sh
python3 tools/make_test_saves.py SETS_DIR openstrand-test-saves-<version>.zip --version <version>
TEST_SAVES_DIR=SETS_DIR tools/build_test_saves.sh [OUT_DIR]
python3 -B tools/test_make_test_saves.py
```

- **Input directory (`SETS_DIR`).** Must live outside the repository (`build_test_saves.sh` refuses a path inside it).
  It contains `sets.json` (`{"sets":[{"id","title","description","episode","play_time","source","continue"}]}`;
  `continue` is the folder **Continue** loads, defaulting to the newest) and one subdirectory per set id containing
  checkpoint folders (`autosaveN`, `manualsaveN`, `quicksaveN`), each holding `checkpoint.dat` and nothing else.
- **Refusals.** Any `profile.dat`, extra file or folder, symlink, folder not listed in `sets.json`, or non-checkpoint
  file is refused and nothing is written.
- **Re-signing.** Every checkpoint is re-signed for the placeholder Steam account `steam_76561197960265728` so the
  asset contains no player's Steam account and no leftover bytes in size fields. The launcher re-signs each save for
  the player's own Steam account when selected.
- **Damaged checkpoints in a released pack.** Until 2026-11-24 the re-sign encrypted a block's last `n % 8` bytes
  with the wrong half of the key ([launcher.md](launcher.md#test-saves-pack-format-and-cli)). A source checkpoint
  that had been re-signed from an id of another length ends in up to 7 wrong bytes, and so does its pack file. After
  rebuilding a released pack from repaired sources, list the changed checkpoints for the launcher:
  `python3 tools/pack_repairs.py OLD.zip NEW.zip > launcher/testsaves_repairs.inc` (it refuses any difference before
  a file's last 7 bytes).
- **Determinism.** The zip stores entries uncompressed, in a fixed order with fixed timestamps, so identical inputs
  produce byte-identical archives. The pack format and launcher checks are in
  [`launcher/testsaves.h`](../../launcher/testsaves.h) and [launcher.md](launcher.md#test-saves-pack-format-and-cli).
- **`build_test_saves.sh`.** Reads the version from `VERSION` or `git describe` (stripping a leading `v`), writes the
  zip and its `.sha256` to `OUT_DIR` (default `build/release`), and is invoked by `tools/release.sh` when
  `TEST_SAVES_DIR` is set.

## The save for Play online

`openstrand-online-save-1.dat` is one checkpoint of the community 100% set, re-signed for the placeholder account like the test saves. The launcher asks for it at
the release named in `launcher/onlinesave.cpp` (`TheFile`: name, tag, SHA-256, size), so it must be an asset of that release. It is never committed to git, and later
releases do not need it again. For another file: a new number in the name, and the new tag, hash and size there.

## Diagnostics reader

`tools/diag_report.py` inspects diagnostics zips exported by `dist/diag.ps1` (or trusted raw log directories).

```sh
python3 tools/diag_report.py host.zip guest.zip --timeline merged.txt --align
python3 tools/diag_report.py player.zip --map matching.map --dll matching.dll --module avrt.dll
python3 tools/diag_report.py logs --raw --json
python3 -B tools/test_diag.py
```

- **In-memory verification.** Archives are opened in memory without extracting to disk (default cap 1 GiB uncompressed
  across all entries in one zip). Every `manifest.json` entry is verified and pre-redaction log chain results are
  reported. Raw directories (`--raw`) are intended only for trusted local logs.
- **Timelines and BUGMARK alignment.** Timestamped logs from multiple players are merged, preserving full bundle and
  component names (input basenames must be distinct). Legacy logs without UTC timestamps are listed and retained without
  inventing timestamps. Repeated or missing `BUGMARK` numbers are never silently aligned; with `--align`, unique shared
  numbers estimate clock offset relative to the first input (this estimate includes network delay or differences in when
  players pressed **F2**).
- **Crashes and symbol mapping.** Summaries include exception codes, module offsets, flight files and minidump module
  and stack pointers when present. Optional GNU linker-map symbols (`--map`, `--dll`, `--module`) resolve addresses for
  the matching module. A supplied DLL with a different timestamp blocks symbol mapping; use the map and DLL from the
  exact crashed build. Game addresses remain module offsets unless matching symbols are supplied. `tools/map_symbols.py`
  and `tools/minidump.py` are adapted from the MIT-compatible Witness and MDK2 tools.
- **Exit codes.** `0` read cleanly, `1` manifest, chain or collection problem, `2` unreadable or malformed input.
- **Shared redaction rules.** `tools/diag_rules.py` consumes the same `dist/diag-rules.json` table as `dist/diag.ps1`.

## Tests

- `python3 -B tools/test_release.py`: runs `tools/release.sh` end to end on stand-in binaries (`RELEASE_PREBUILT`) and
  verifies `tools/check_release_package.py` refuses tampered zips, checksums, embedded payloads, scripts, manifests,
  extra files and modified proxies.
- `make -C launcher update-test`: the launcher's update check (versions, release list, checksum, download) and its
  mutants, without a network.
- `make -C launcher padnav-test`: the launcher's controller navigation core and its mutants, without a window or pad.
- `tools/test_setup_windows.ps1` (optional, Windows, game-free): tests `/extract` and Setup verbs on fake folders and
  cleans up after itself.
- `python3 -B tools/test_make_test_saves.py`: tests against the synthetic saves in `launcher/saves_vectors.h`
  (re-signing matches launcher vectors, pack and manifest, every refusal, release script integration, and parallel
  mutants via `mod/mutants.py`).
- `python3 -B tools/test_diag.py` (in `make test`): tests text and same-length binary masking, parallel protection
  mutants via `mod/mutants.py`, manifest tampering, byte budgets, chain damage, crashes, symbol mapping and marker
  alignment.
- `python tools/test_diag.py --powershell` (Windows, game-free; `--powershell pwsh` for PowerShell 7): runs the real
  `dist/diag.ps1` exporter against synthetic files (both log locations, UTF-16 conversion, newest-first byte budget
  including oversized dumps, dump length preservation, shared redaction rules, pre-redaction chain results and manifest
  hashes).

Verification results and remaining Windows checks are recorded in
[Verification: tools and releases](../verification/tools.md).

## Windows update-chain test

Build the probe with MinGW and run the script on Windows PowerShell 5.1. Supply two single-file Setup executables,
the newer Setup's adjacent `.sha256` file, its release tag and a `ds.exe` for the pinned game build. The script copies
the executable into a temporary folder for the installer's build check. It runs Setup and its headless launcher
verbs with a separate co-op data folder.

```sh
make -C launcher build/update-chain-probe.exe
```

```powershell
powershell -NoProfile -File tools/test_update_chain_windows.ps1 -OldSetup $oldSetup -NewSetup $newSetup -NewVersion $newTag -GameExe $gameExe
```

The probe reads the installed version, then uses the update check and download functions with local release
responses. The test checks bad-checksum refusal, the staged Setup's payload extraction, recognition of the previous
install, the new file hashes and receipts, and preservation of the game executable, settings, player key and
playthrough fixture. For testing a particular revision of the updater, pass its `launcher/update.cpp` as
`UPDATE_CHAIN_UPDATER` when building the probe. Use a fresh probe build when changing revisions.
