# Verification: installer, release, tools, rented server, routes, collections and debug menu

Dated test evidence, mutant coverage and open checks moved from installer, release, diagnostics, VPS, route challenge,
collection, debug menu and release-notes documentation. For contributors and maintainers. The main verification log is
[VERIFICATION.md](../VERIFICATION.md).

- [Installer and release packaging](#installer-and-release-packaging)
- [Diagnostics exporter, reader and test saves](#diagnostics-exporter-reader-and-test-saves)
- [Rented Linux server](#rented-linux-server)
- [Route challenges](#route-challenges)
- [Collections](#collections)
- [Spawn by resource path and GUID](#spawn-by-resource-path-and-guid)
- [Debug menu](#debug-menu)
- [Release v0.1.0-alpha.1](#release-v010-alpha1)
- [Release v0.1.1-alpha.1](#release-v011-alpha1)

## Installer and release packaging

- **Game-free, Linux (`make -C launcher test`, `make -C dist test`).**
  - [`launcher/install_test.cpp`](../../launcher/install_test.cpp) tests fake game, package and data folders: all states
    and button labels, `.coop-receipt.json` beside every file, install leaving the game folder byte-for-byte unchanged
    apart from `avrt.dll`, update removing a dropped file, repair, interrupted update recovery, rollback after partial
    failure, damaged package refusal, symlink/junction folder handling, escaping manifest path refusal, uninstall
    preserving changed files, foreign files and co-op data, manual and mod-manager installs, undeletable file handling,
    launcher portable layout, `libraryfolders.vdf` in both current and old formats with escapes, `appmanifest` parsing
    and deduplication. Seventeen `MUTANT_INSTALL_*` mutants in `launcher/test_mutants.py` must fail it.
  - [`dist/test_dist.py`](../../dist/test_dist.py) covers Setup's C core and embedded payload container (4 mutants).
  - [`tools/test_release.py`](../../tools/test_release.py) runs `tools/release.sh` end to end on stand-in binaries
    (`RELEASE_PREBUILT`) and verifies `tools/check_release_package.py` refuses six tampered variants (wrong zip
    checksum, damaged embedded payload, stale Setup script, mismatched manifest, extra file in zip, changed proxy).
  - PowerShell scripts parse cleanly in Windows PowerShell 5.1.
- **Game-free, Windows (`tools/test_setup_windows.ps1`).** Verified single-file Setup `/extract`, launcher `--setup`
  verbs on fake folders, and `status`/`install` through both Setup forms returning exact exit codes for missing
  `ds.exe` (1), wrong build (3), missing `--yes` (2) and unknown verb (2) without writing files. Found and fixed a bug
  where the verb script dropped the verb.
- **2026-12-10, Windows update chain.** The [release check](../reference/release.md#windows-update-chain-test)
  rejected a bad candidate checksum, then upgraded a previous Setup installation to a freshly built candidate
  using the local feed. The installed launcher reported `up-to-date`. File hashes and receipts matched the
  candidate manifest, and the game executable, settings, player key and playthrough fixture kept their hashes.
  Ran the check with both the current updater and the v0.2.3 updater source linked into the probe.
- **Not verified:** Setup's elevated administrator prompt for the firewall option on a non-elevated Windows user (on an
  already-elevated user, ticking added inbound rules for the game, launcher and server on Private and Public networks,
  and unticking removed them), the `deathstranding-coop://` invite-link registration option, and SmartScreen's exact
  wording on a PC that downloaded Setup from GitHub.

## Epic Games Store copy

Design and the full result: [design/epic.md](../design/epic.md#live-result).

**2026-12-16, game-free.** `tools/buildmap.py --check mod/buildmap_epic.h` with both executables (build 4027081.179):
280 of 285 code pins have the same bytes in both builds through the map; the five others (Steam login ticket, rescue
pull) are unmapped and report "has no place in this game build (epic)". All six discovery signatures match once in
each executable. Tests: `make -C mod image-test` (7 mutants), the launcher's `install-test` (Epic discovery,
`EPIC_FIRST`, `EPIC_ANY_APP`). Result: passed.

**2026-12-16, live, one Epic copy, started by Legendary with the ownership token.** The proxy loaded into
`DeathStranding.exe` and redirected its folders (save folder `AppData\LocalLow\KojimaProductions\DeathStrandingDC\<Epic
account id>`). The game then retried `getaddrinfo api.epicgames.dev`, which the proxy's network policy refused. In two
runs (150 s and 240 s) it never loaded its renderer, opened no window and played no audio, so the mod (started on
the game's first audio call) never started. Read from the proxy's log; pictures found no window. Result: failed at
the Epic sign-in. Unknown: everything after the sign-in (build recognised in the game, joining a group, seeing a
Steam player).

**2026-12-16, live, one Epic copy, after the sign-in host list and the merged account and byte-check branches.** Solo start
through Legendary to the title screen: the mod logged `GAME build epic (mapped onto the pinned build, 9323 runs)`, the
Steam login guard's off line, `ACHIEVEMENTS guard ON (Epic)` on the two EOS import slots and `STORYPANEL on` (it had
refused on a hand-made byte check before). `connect.epicgames.dev` stayed refused and the game went on, so it is not
listed. Result: passed.

**2026-12-16, live, Epic copy and Steam copy in one group (`dskit smoke epicgroup`).** The kit's Steam copy hosted with
the checkout's server on loopback; the launcher wrote both configurations (`--group-host`, `--group-join`); the Epic copy
started through Legendary with the kit's isolation (enforced network, loopback only) and the Steam copy's profile and
checkpoint re-signed for its `epic_<id>` save user. Checks read from both processes: build recognised, login guard
off, achievements guard on, both in the world, both online on the relay, each shows and labels the other, both signed in
to the shared world (2 players), no fault records, the Steam copy's saves unchanged. Pictures: each Sam sees the other
with its name and the Hand Over Cargo prompt. Off on the Epic copy with their reason: the rescue pull ("pull progress
(0x287fd96) has no place in this game build (epic)") and the double's construction request. Result: passed (one PC,
two stores). Unknown: an Epic player on another PC and network, Epic hosting, the shared story save between a Steam and
an Epic account, the Epic launcher's own start.

**2026-12-17, game-free: the rescue pull and the double's construction request mapped.** The generator, rerun unchanged
on the same executables and code databases, gave the checked-in map byte for byte; with its new gap rule
([design](../design/epic.md#the-build-map), step 3) it gave 10,425 runs, every run of the old map unchanged and 1,102
gaps added, each re-checked against the final map (every differing byte a displacement reaching the same place).
`--check`: 282 of 285 code pins the same in both builds, the three others the Steam login ticket. The drag routine, both
pull pins and the type-to-id-kind call were checked one by one: instructions, jump tables, references and bytes
([evidence](../design/epic.md#mapped-later)). Tests: `make -C mod image-test` (it now requires the four places; it fails
on the old map), `codepins-test`, `rescue-test` with the two pull-free mutants, `double-test`, `godmode-test`,
`tools/test_buildmap.py` (the gap rule on fake images: a displacement reaching elsewhere, a contradicting reference,
another shift and a missing image-base run each refuse the gap). Result: passed. Not yet run: both features in a live
Epic game.

**2026-12-17, live, the Epic copy in one kit copy's place (`DS_EPIC_SLOT=0` or `1`), with the other a Steam kit copy.**
The kit launches, stops and drives the Epic copy through Legendary (`tools/dskit/kit/epiccopy.py`), and its readers
move their RVAs through the build map (`imagemap.py`). Final build: every smoke passed with the Epic copy in each role.
- `pullfree`: Steam frees Epic and Epic frees Steam. The caught copy's drag state, read from its process, turns
  eligible. Its progress goes 0 to 25 of 100 when the helper presses, and the game releases it (`Is_Drag`/`Caught`
  clear, native handle invalid). No blood moves.
- `livebuild`: the Epic copy as builder (its construction request builds a generator that reaches the Steam game) and
  as receiver (the stand-in's shelter and three anchors, and the Steam host's generator, each built once and
  standing, the shelter gone when removed).
- `epicgroup`: passed, with no fault records on the Epic copy.

The earlier runs found two mod faults on the Epic copy:
- The game hung after every held-back EOS unlock: four runs, a hang record each time. Thread stacks showed the
  game's completion callback, called by EOS from inside the guard's detour, waiting on a lock. Fixed: the empty call
  goes from the next `EOS_Platform_Tick`. Live: three held-back unlocks in one run with no fault.
- Received shelters were rebuilt three times. The build map's inverse missed out-of-order runs. Fixed in `image.h`,
  and `structures.cpp` now compares through the map.

Tests: `make -C mod image-test` (8 mutants, the inverse checked on every run of the real map), `structures-test`
(new, its mutant), `eosach-test` (5 mutants), `codepins-test`, `double-test`, `godmode-test`, `rescue-test` with the
pull-free mutants, `game-thread-test-2`, and the kit's `test_imagemap.py`, `test_epiccopy.py`, `test_group_smoke.py`
and `test_reader_imports.py`. Result: passed. Unknown: an unblocked Epic achievement in ordinary play (Epic's
Connect sign-in is refused by the network policy; whether EOS then answers inside the call too is not known), and
the Epic copy on another PC.

## Xbox app copy

Design and where the port stands (offered to players since v0.4.3, experimental): [design/xbox.md](../design/xbox.md#where-it-stands).

**2026-12-17, game-free.** The Xbox app's `ds.exe` read back from the running game: `tools/buildmap.py` pairs 43,672
functions; `--check` places 7 of the mod's 477 code pins (1 differs, 470 unmapped) and leaves out 1,312 of 1,402
address literals; 3 of the 6 start-up signatures are found. Result: no map; the Xbox copy is refused. Tests: the
launcher's `install-test` (Xbox discovery, `.GamingRoot`, package version; mutants `XBOX_ANY_PACKAGE`,
`XBOX_ANY_FOLDER`, `XBOX_ANY_PACKAGE_NAME`), the proxy's `portable-test` (`ALIAS_OFF`, `ALIAS_PREFIX`,
`MODULE_PACKAGE_NONE`, `MODULE_PACKAGE_WIDE`), `unicode-test` (`PACKAGE_ANY_BUILD`; a real ticket on Windows),
`avrt-proxy-test`, `make -C mod image-test` (`CODEHASH_ALL_SECTIONS`), `tools/test_buildmap.py`. Result: passed.

**2026-12-17, live, the Xbox copy alone, started through the shell, no proxy.** It ran from its WindowsApps package
path (a junction to the install folder), loaded its own DLLs and the C++ runtime framework through WindowsApps, and
wrote its saves under `Packages\<family>\SystemAppData\xgs`; Gaming Services copied them to `wgs` after the game was
stopped. Result: as described in the design.

**2026-12-17, live, the proxy beside the Xbox `ds.exe` with a valid start ticket (kit `xboxgroup`, `DS_XBOX_SOLO=1`).**
First run (xb2): the game ended a second after its start, the proxy's log made but empty, and the Xbox app showed "The
game has crashed. Error code: (0x7d)" (125, the proxy's exit code): the proxy's start-up read of the probe's config
threw. After the fix (the read keeps its default; a packaged build the mod does not run in plays as the plain game)
xb3: ticket taken, no proxy log, the game at its title screen after 90 s (picture), the Xbox saves (`wgs`, `xgs`,
GameSave: 18 files) byte for byte as before. Result: passed. Unknown: the proxy's package aliases and module rules in
a running Xbox game (they act only once the mod has a map for this build), group play, Xbox Live, achievements.
**2026-12-17, live, the mod in the Xbox copy (kit `xboxgroup`, `DS_XBOX_SOLO=1`, the map from `tools/structmap.py`).**
xp1: the game ended a second after its start, the mod never loaded: the proxy refused `System32\xgameruntime.dll`,
which a packaged game opens through Gaming Services' package (its final path differs). After `bound_system_module`,
xp2 and xp3: ticket taken, `GAME build xbox (mapped onto the pinned build, 94150 runs)` (code hash and start-up
signatures passed), the MULE pool left at 256 (its pin differs), then `mod_init` refused: "puppet functions: actor
resource (0x2362ba0) has no place in this game build (xbox)" (logged by the proxy since xp3), and the proxy ended the
game as for any required mod that fails. Xbox Live: `achievements.xboxlive.com` passed as a store host, the game's own
`clientconfig.api.wwsga.me` refused. Every start: the Xbox saves (18 files) byte for byte as before, the launch helper
and the crash dialog of that start closed. Result: the build is named and its start-up checks pass; the mod does not
start yet. Unknown: every feature in the Xbox game.
**2026-12-19, live, a Steam copy as player 1 and the Xbox copy as player 2 (kits `xboxgroup`, `fights2`, `orders`,
`groupenemies`, `groupbt`, `handprompt`, `travel`, `parked`; build map of 821 pins, 0 differing, 1 unresolved).**
Passed: the group (both in one world, names, cargo claims; the Steam player's claimed cases leave the Xbox player's load
instead of doubling), the shared catcher fight with its hand-over, story orders, MULE camps, BTs and timefall, the hand
prompt (the keycap picture was missing on the Xbox build and is ported), and group travel. Parked vehicles: every feature
check passed (the Xbox player got into the host's truck and drove it); the run as a whole was marked failed by one
wrongly worded test check, since corrected; a later run failed on the Steam side (the host's walk to the truck ended
stuck, so nothing Xbox was tested), and the whole run has not been seen passing. Scripted input in the Xbox copy runs
through the kit's `testpad-avrt.dll` test proxy. The Xbox account's real saves were byte for byte as before each
launch checked. The lab command `finish N` is refused on this build (the graph-event function is folded into its
caller); `finish N+1000000000` works; players are not affected.
Unknown: the body guard, the private-room exit command, achievements reaching Xbox Live in co-op.

**2026-12-19, live, the same pair (kits `vehicles`, `livebuild`, `zipline`, `caseledger`; `freebuild` with the Xbox copy
as player 1).** Passed: the Steam player's truck shown, followed and ridden by the Xbox player; structures of the server's
other players and a generator the Steam player built standing in the Xbox game, and gone once removed; ziplines linked in
both games; a case put down by the Steam player shown once in the Xbox game, picked up and carried there, with no second
copy; a generator built by the Xbox player with free building, still standing a minute later. The first building runs
failed on a fault of the port: no structure was recognised, since a record's two class pointers lie at another distance
for each class on this build (`mod::structures::classPair`; mutants `STRUCTURE_PAIR_RAW`, `STRUCTURE_PAIR_XBOX`).
Later the same night, also passed: `parked` as a whole (the Xbox player drove the Steam player's truck 46 m), `travel` again,
`titleflow` (it first failed: the menu's page table starts at `+0x1f8` on this build, `+0x1e8` on Steam's, so the title screen
was never recognised; `ui::pageTable`, mutant `UI_XBOX_PAGES`), and `strand` with the Xbox copy as player 1 (two structures of
other players built, 26 of its own uploaded).
Unknown: the Xbox player's own truck on the Steam player's screen, and structures the Xbox player builds shown to others.

**The player's way in on the Xbox copy (2026-12-20, a v0.4.3 candidate).** Passed, twice: Setup found the Xbox app's copy,
installed into it, said so in its status and uninstalled again (the game's folder as before); the launcher's Play solo
started the game through the Xbox app in 8 to 12 seconds; the mod's log named the build `xbox` and the achievement guard
was on; a player without saves reached the title screen with New Game.

## Diagnostics exporter, reader and test saves

- **Game-free, Linux (`make test`).**
  - `python3 -B tools/test_diag.py`: covers text and same-length binary masking (sharing `dist/diag-rules.json` via
    `tools/diag_rules.py`), parallel protection mutants via `mod/mutants.py`, manifest tampering, byte budgets, chain
    damage, crash summaries, linker-map symbol resolution and `BUGMARK` alignment.
  - `python3 -B tools/test_make_test_saves.py`: tests against synthetic saves in `launcher/saves_vectors.h`
    (re-signing matches launcher vectors byte-for-byte, the bytes after a block's last whole 8-byte word for every
    tail length after an odd and an even number of words), `tools/pack_repairs.py`, pack manifest, every refusal
    (`profile.dat`, extra files/folders, links, unlisted sets, non-checkpoints), `build_test_saves.sh`, and parallel
    mutants via `mod/mutants.py` (save folder names, checkpoint-only folders, checkpoint check, stray files,
    placeholder account, manifest hashes, the key restarted for the last bytes).
- **Game-free, Windows (`python tools/test_diag.py --powershell`, optional `--powershell pwsh`).** Runs `dist/diag.ps1`
  with `-Fixture` against synthetic files: verifies both log locations (`logs\` and `redirect-data\`), UTF-16
  conversion, newest-first byte budget including oversized dumps, dump size preservation, shared redaction rules,
  pre-redaction chain results and every manifest SHA-256. Fixed during alpha testing: Steam account numbers were not
  redacted, and one redaction rule was quadratic (minutes on a 1 MB log, reduced to seconds).
- **Not verified:** real Windows hardware/network/WER/Defender/firewall queries (skipped by `-Fixture`), **More**, **About and help** →
  **Send diagnostics** Explorer selection across diverse Windows setups, and an actual game crash producing a real
  minidump parsed by `tools/diag_report.py`.

## Rented Linux server

- **2026-11-17, game-free (`make -C deploy/vps check`).** Built static Linux `coop-world`, `coop-swarm` and
  `build/vps-invite`; checked shell syntax of all four scripts; ran `deploy/vps/test_vps.py` against the Linux
  `coop-world` on loopback with the exact command line written by `install.sh` (only bind address, port and data path
  substituted), testing launcher, game and owner admin flows. The unit passed `systemd-analyze verify` locally.
  Underlying per-address rate limits and kick/ban protections verified with mutants in `make -C world test`.
- **2026-11-18, live, two PCs on one home network through a rented Ubuntu 24.04 server (1 GB RAM).** Deployed with
  `deploy/vps/deploy.sh` and `--fail2ban yes` in a single run (Public rules, identity keys, ufw, fail2ban). Both PCs,
  installed through Setup, joined via the printed `DSG-` group invite in the launcher, met through the relay over the
  internet (24 ms round trip), were named on the server by their launcher names, and an **F2** mark reached the server
  log. Repeated with the final `v0.1.0-alpha.1` build.
- **Not verified:** players connecting from different homes behind separate routers; `shellcheck` was not installed on
  the machine where the scripts were originally written.

## Route challenges

- **2026-11-18, game-free (`make test`).**
  - `mod/route_test.cpp` (`make -C mod route-test`): geometry (slopes, corners, zones), checker states and left/right
    notices, grace, time limit, vehicles, cases, teleports and speed, progress on loops and hairpins, simplification
    and recording, `DSR1` encode/decode, fuzzed parser (random strings, every truncation, every single-character
    change, random byte edits with valid CRC) and crafted byte tests for non-CRC checks, `DST1` track and `verify`,
    plus 34 `MUTANT_ROUTE_*` mutants (34 since 2026-11-29; the test-mode mark is covered in the entry of that date).
  - `mod/test_route_world.py`: real mod (`fake.so`) in fake world; **K** via pad script records a 60 m walk over a hill
    and writes log + `routes/recorded-*.txt`; running that string finishes 300 m above recorded heights and 2 m aside,
    fails as `left the corridor` at 15 m aside, fails as `teleported` on a 35 m jump, and refuses damaged strings;
    mutant `fake-route-axes.so` (game z-up axes) fails the test.
  - `mod/unit.cpp`: `route` and `route_record_key` config checks (format, provider, **F2** and co-op keys refused,
    8192-byte cap with maximum route), mutant `CONFIG_ROUTE`.
  - `world/challenges_test.cpp`: publish, list, damaged/duplicate refusal, bad bodies, track replay, best time kept,
    teleport/edited-time/wrong-challenge refusal, policy (`nobody`, `owner`, `members`), identity keys/signatures, ban,
    limits, author/owner removal, save/restore; 6 `CHALLENGE_*` mutants (8 from 2026-11-29).
  - `world/test_challenges.py`: real `coop-world` over HTTP using an independent Python `DSR1`/`DST1` encoder: publish,
    list, valid run counted, teleport refused, persistence across restart.
  - `launcher/challenges_test.cpp`: reading recordings/results from routes folder, paste canonicalisation, rule
    editing, `launcher.ini` and game config generation, server list/publish/submit over stand-in transport; 3 mutants (4 from 2026-11-29).
- **2026-11-29, game-free (test-mode marks).**
  - `mod/route_test.cpp` (`testMark`): a marked track is `DST1` format 2 with a flags byte, an unmarked one stays format 1,
    both replay the same, an unknown flag or format 3 is refused, the result file carries `"test_mode":true` only for a
    marked run and is otherwise byte for byte as before (mutants `ROUTE_TRACK_MARK`, `ROUTE_TRACK_FLAGS`,
    `ROUTE_RESULT_MARK`).
  - `world/challenges_test.cpp` (`testMode`): marked runs are replayed (teleport and edited time refused), land on the
    test-mode board and count, never on the normal board, one player may be on both, saved and restored; a challenge
    saved before has empty test boards (mutants `CHALLENGE_TEST_BOARD`, `CHALLENGE_TEST_SAVED`);
    `world/test_challenges.py` still passes.
  - `launcher/challenges_test.cpp`: a result is test mode by its file or by its track, older files are normal, the
    server's test board and the answer's `test_mode` are read (mutant `CHALLENGES_TEST_MARK`).
  - Not run: a game in test mode finishing a challenge (live check open in [STATUS.md](../../STATUS.md#route-test-mode-marks)).
- **2026-11-18, live, one real game, Episode 1 save, driven by pad script.**
  - Pressed **K**, walked 57 m with a right turn, pressed **K**: logged `ROUTE recorded 3 points, 57 m: DSR1-...` and
    wrote `redirect-data\mod\routes\recorded-*.txt`.
  - Ran the same walk as a challenge: reached `ready`, started, finished in `0:11.3`, wrote result line and JSON file.
  - Turned left after 3 s: `"Leaving the corridor: 5 s. Corridor: 1 m to your right."` (confirming left/right
    handedness), then `"failed: left the corridor"` and result file.
  - Fixed during live run: early runs finished a 26 m route 1.4 s after leaving the start zone going the wrong way
    (progress check previously subtracted the 60 m lookahead window; changed to 2 m `FinishSlack`), and route files
    failed to write beside logs because that path was outside proxy write rules (moved beside `mod.json`).
- **2026-11-21, game-free (starting together, `route_together`).**
  - `mod/route_test.cpp` (`together`): hold until countdown moment, leaving start early starts nothing, clock from
    moment, away porter notified and free to start alone, running attempt not held, countdown lines, longer claim
    accepted and shorter refused (mutants `ROUTE_HOLD`, `ROUTE_TOGETHER_CLAIM`).
  - `mod/test_route_together.py`: four real-mod copies in fake world through real `coop-world`: starter presses **K**,
    two nearby players on same challenge count down and start within 300 ms, waiting 3 s at start costs 3 s, player on
    different challenge ignores, player 300 m away receives nothing, both results count on board; mutant
    `fake-route-together.so` fails.
  - `world/broadcast_test.cpp` (`raceRelay`): `RaceGo` to starter and nearby shown players within 100 m, 10 s cooldown,
    distant start and client-spoofed `RaceGo` refused, client accepts own answer (mutants `RELAY_RACE_EVERY`,
    `RELAY_RACE_REACH`, `BCAST_CLIENT_RACE_OWN`).
  - `mod/unit.cpp`: `route_together` off by default, group play with **K** only (mutant `CONFIG_ROUTE_TOGETHER`).
- **Not verified live:** launcher **Challenges** tab rendered on screen, publishing and board submission from a real
  game, starting together in real games, vehicle rule enforcement, long routes over hills, loading screens and fast
  travel during a run.

## Collections

- **2026-11-18, game-free (`make test`).**
  - `world/collection_test.cpp`: `DSK1` round trip (all optional fields, lowercase, wrapped, no dashes, `I`/`L`/`O`),
    chat extraction, description, refusals (bad prefix/version/flags/CRC, 201 structures, offset > 2 km, out-of-order
    blocks, trailing byte, overlong varint, stray bits, > 16384 chars), rotation; 3000-round ASan/UBSan fuzzer; mutants
    `COLLECTION_CRC`, `_VERSION`, `_COUNT`, `_RANGE`, `_ORDER`, `_TRAILING`, `_SIZE`, `_CANONICAL`, `_TURN_SIGN`.
  - `world/collections_test.cpp`: HTTP `collection` and `import` (own objects only, original place deduplication on
    same server vs import on second server, importer and third player both receive collection builder ID, `lookup`
    returns `"Bob · collection"` and trims long names cleanly, likes in owner's history, withdrawal, `world.json`
    preserves `creator`, near/stale spot, **Here** rotated 90 degrees and area lookup with 409 fallback, `import`
    policy, per-player limit and unshared imports handed to owner only, `import_cost`, `spread`, hard cap, malformed
    input, identity-key auth); mutants `COLLECTION_CREATOR_SELF`, `_UNSHARED_HIDDEN`, `_LOOKUP_NAME`, `_OWNER_LOST`,
    `_OTHERS`, `_IMPORT_ANYONE`, `_NO_TURN`, `_CAP`, `_SPREAD`, `_SAVE_LOST`, `_SPOT_AXES`.
  - `world/relay_test.cpp` and `world/broadcast_test.cpp`: relay spot reporting (~1 s, never without position, facing
    once another player is near); mutants `RELAY_SPOT_NO_POSITION`, `RELAY_SPOT_YAW`.
  - `world/test_collections.py`: built server over real sockets with stand-in games collecting and importing at
    original place and **Here**, verifying collection builder ID and `lookup` name; fails under
    `MUTANT_COLLECTION_CREATOR_SELF`.
  - `launcher/core_test.cpp` and `launcher/test_collections.py`: paste and `.dsk` file validation, non-overwriting file
    save, launcher HTTP calls against built server, modified string refused before sending (mutant
    `LAUNCHER_COLLECTION_UNCHECKED`).
- **2026-11-18, live, one real game, Episode 3 save, across two servers.**
  - Run 1 (commit `7334bb1`, before collection-builder split): a 30 m bridge and a rain shelter collected from server A
    and imported at original place on server B (`imported: 2`). Importer's game (`build_received` on) received both
    with its own player ID, placed them in its own-objects list with state 4 (`Fail`) and did not build them; neither
    was deleted nor re-uploaded.
  - Run 2 (commit `64a5536`, with collection-builder split): same scenario; importer's game placed both in its
    other-players list (`Activated`) and built both; still standing 1 minute later; nothing deleted, no copy uploaded,
    no fault, saves unchanged.
- **Not verified live:** (1) importer's game displaying `"<Name> · collection"` on screen, (2) a second game building
  imported structures at original place, (3) importing **Here** (moved and rotated to player heading), (4) a bridge and
  climbing rope rotated 90 degrees, (5) likes on an imported structure (from importer and another player) in like
  history, and (6) launcher collection windows on screen.

## Spawn by resource path and GUID

- **2026-12-10, disposable game copy.** The [lab command](../../mod/README.md#spawn-by-resource-path-and-guid)
  loaded and realized a BB pod from its virtual path and entity resource GUID. Its removal changed the entity's
  in-world flag, and the real-save hashes matched after the copy stopped. The held-item and lab-verb suites
  passed, including 18 mutants.

## Debug menu

- **2026-11-22, game-free (`make -C mod game-thread-test`, `mod/test_testmode.py`).**
  - `mod/debugmenu_test.cpp`: startup gate (off by default, enabled by `debug_menu` or `test_mode`, refused without
    `game_thread`, **F7** refused as test-mode key), shared inbox (`mod/commands.h` ordering, peek, 10 s expiry, 16-item
    cap, handler parsing), catalogue integrity (unique IDs, command file targets, not-yet reasons, toggles refusing
    without test mode), navigation (wrap, back/close, state persistence, auto-close on game event), numeric parameters
    (porter start position, 1-step/10-step/bounds, packed values such as `catcher 100+N` and `replaycode CODE+256`),
    refusals posting nothing, toggles, key presses, log window, 1 s status rate limit, unready HUD, pad edges/chord,
    `puppet.menu`. Mutants in `test_game_thread_mutants.py`: `DEBUGMENU_DEFAULT_ON`, `DEBUGMENU_NOT_YET_RUNS`,
    `DEBUGMENU_OFF_RUNS`, `DEBUGMENU_EVENT_OPEN`, `COMMANDS_KEEP`.
  - `mod/test_testmode.py` (`panel`, fake world, real mod): **F7** via pad script opens menu, `puppet.menu run diag.ui`
    reaches `puppet.ui`, not-yet entry posts nothing, disabled without `debug_menu`.
- **2026-11-22, live, two copies in group play.**
  - Passed: **F7**, real arrow keys, **Enter** and **Esc**; common telop showed all 11 categories, status line and log
    uncut; timed rain, UI state line, catcher, MULE knockout, **B** ping via key-press path, and MULE-spawn refusal
    (posting nothing) all worked.
  - Failed and fixed since (not re-run live): `move.by` posted `goto` without moving (`goto` previously required
    `ride on` or passenger key to initialise teleport; now initialises itself), `peer` had no target in group play
    (now targets nearest other player, 2 m to their right), and pad script D-pad/chord did not reach the menu (now
    reads running pad script buttons as well as the real pad).
- **2026-11-23, live.** `move.by` and `peer` pass. The teleport also lifted the porter onto a distribution
  centre's roof, 19.3 m up (handled since: [Teleports and height](../reference/debug-menu.md#teleports-and-height);
  not run again).
- **2026-11-23, game-free (`make -C mod -j3 debug-actions-test`).** The `puppet.debug` actions: the parser, fake native
  callbacks, the in-room replay gates (outside the room, the entry cutscene, the figures view, a waiting code dropped on
  leaving, the time limit or a changed porter) and fake catalogue memory, with the menu tests and the `debugactions`
  mutants of `test_game_thread_mutants.py` (19). The real runtime's gauge writes and the equivalence of file and menu:
  `python3 mod/test_testmode.py mod/build/fake.so debug_actions`; the `panel` property checks the **F7** path.
- **2026-11-23, live.** Blood, stamina and battery, the six material crates and the teleport height work. A
  blood value asked before the setter's check was done was refused (now set when the check is done). Truck and trike
  requests: in the first run both vehicles stood 0.04 m from the asked spot but the id route found neither, so the mod
  timed out (now found as the unit's new actor at the asked spot). In the second run the request's actor stood exactly
  at the asked spot, 8 m ahead, the unit one actor more, but no entity came and the pictures show no vehicle there:
  the request makes an actor, not a vehicle. Result: vehicle spawning does not work.
- **2026-11-23, initial body probe (reported check).** Both vehicles refused before creation with LOD 0, null
  entity/reference and source `0x20001000`. The combined refusal did not identify the individual blocking fields;
  their exact values remain unknown. Static inspection identified the normal pending spawn record at `actor+0x140`;
  the guard now accepts only the matching unbound record and reports each context field and offset.
- **2026-11-23, live (reported check).** After the vehicle body integration, the debug truck and bike spawn with
  bodies. The body creator `0x2f68b70` and LOD promotion `0x22f6e90` return with LOD 2 and the entity linked. The truck
  is drawn about 8 m ahead with the game's **Open Cargo Menu** and **Dispose of Vehicle** prompts. Result: partly
  verified; driving has not been checked. This supersedes the actor-only spawning failure above.
- **2026-11-23, game-free (vehicle body integration).** `make -j3 all` builds the Windows binaries. The
  `vehiclebody-test` target passes its fake-memory sequence and kills all 20 `VBODY_*` mutants. `parked-test`,
  `commands-test`, `debugmenu-test` and `unit` pass. The `parked`, `debugactions`, `debugmenu` and `commands` families
  in `test_game_thread_mutants.py` kill all 44 mutants. The Markdown link check finds no broken links.
- **2026-11-23, live (reported check), two copies.** The debug menu, with a spawned vehicle driven. Result: passed.
  This replaces the driving limit of the earlier body probe; persistence and save independence remain unverified.
- **Not verified live:** real physical gamepad navigation and both-sticks chord; `porter.material` pickup credit;
  `cargo.bytype` with other keys; `bosses.replay_here` through the menu adapter; vehicle persistence and save
  independence.

## Release v0.1.0-alpha.1

- **2026-11-17/18, live, two PCs, separate Steam accounts, real Steam installs over Tailscale (player path).**
  - **Setup:** on a clean Windows user, discovered Steam library, verified build 13300582, installed (`avrt.dll` and
    receipt in game folder; launcher, server and mod in `%LOCALAPPDATA%\DeathStrandingCoop\app\` with receipts; desktop
    shortcut), opened launcher via **Play**; `install <folder> --yes` and `status --json` verbs ran on the second PC;
    **Uninstall** from Setup window restored the game folder to its prior state.
  - **Solo:** **Play solo** launched via Steam; proxy consumed launcher ticket and started mod; publisher service
    blocked.
  - **Two-player lobby:** **Open lobby**, invite pasted by guest, **Ready**, host save sent and re-signed for guest,
    **Start game** launched both copies; link round trip 14–51 ms; both games showed partner body with outfit, gear,
    carried cases and name tag (body position in memory matched partner position).
  - **Group play:** `coop-world` with Public rules, player keys and per-address limits on a Linux host over Tailscale;
    both launchers joined via `DSG-` invite, displayed rules, obtained tickets/relay tokens; both games signed in and
    saw each other through the relay.
  - **Test saves:** `--use-test-save` and **Saves** tab loaded the Episode 3 Lake Knot save on **Continue**.
  - **Diagnostics and crash recorder:** `--diagnostics-zip` ran on a player PC; Windows exporter fixture and crash
    recorder fixture (dump, marker and 4 crash mutants) passed.
  - **F2 in group play:** one **F2** press wrote the mark to the pressing game's log, the nearby player's log
    (`BUGMARK n from <name>` with flight file) and the server log (`bugmark n from <player> (<name>)`) through the
    relay.
- **2026-11-18, live, one real game per alpha feature.**
  - **Test mode:** **U** dropped all six material crates (verified in game cargo records). Note: stamina and blood
    staying full during a 25 s sprint proved inconclusive and was later found broken in `v0.1.0-alpha.1` (2026-11-19:
    writes went to copies overwritten by the game; fixed for `v0.1.1-alpha.1`).
  - **Route challenges and collections:** see [Route challenges](#route-challenges) and [Collections](#collections)
    above.
- **2026-11-18, live, rented server over internet:** see [Rented Linux server](#rented-linux-server).
- **2026-11-18, live, two real games (post-release fixes for `v0.1.1-alpha.1`):** enabled `others_gear` and
  `others_carry` (nearest 4) in group config, and hid made body's Odradek arm and harmonica when parked/hidden.

## Release v0.1.1-alpha.1

- **Game-free:** mod, server and launcher test suites and all mutants passed.
- **2026-11-19 and 2026-11-20, live, two copies on one PC on one server:** verified live structure builds/removals,
  server-only world, dropped cargo, free build, world enemies (MULEs and alerted camps), timefall, structure levels,
  roads, vehicles shown and riding along, floating carriers shown and ridden, towing, orders together, pings and likes,
  far players on HUD, text chat, players on map and the server page.
- **2026-11-20, live, two copies on release code:** verified pings and likes (like arrives, ping shown on HUD), both
  games launched from launcher-generated group configs (host and joiner seeing each other), and 32 bodies nearby with
  the new LOD defaults (59–78 fps vs 43 fps previously on the test PC).
- **Not verified for `v0.1.1-alpha.1`:** two PCs over the internet with this build, more than two real games at once
  (additional players were stand-ins), and destroyed gazers and orders together launched via the launcher's group join
  (both ran with test configs).
