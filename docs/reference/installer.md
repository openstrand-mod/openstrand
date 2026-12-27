# Installer and diagnostics exporter

Engineering reference for OpenStrand's shared install logic, Setup (`OpenStrand-Setup.exe`) and the
diagnostics exporter (`dist/diag.ps1`). For contributors and maintainers. Player install instructions are in
[Install, update and uninstall](../players/install.md); release packaging is in [Release packaging and tools](release.md).

- [Shared install logic](#shared-install-logic)
- [What goes where](#what-goes-where)
- [States and button behaviour](#states-and-button-behaviour)
- [Finding the game](#finding-the-game)
- [Setup verbs](#setup-verbs)
- [Moving an install from the earlier name](#moving-an-install-from-the-earlier-name)
- [Diagnostics exporter](#diagnostics-exporter)
- [Tests](#tests)

## Shared install logic

Setup (`dist/`) and the launcher (`openstrand.exe`) install, update, repair and uninstall OpenStrand with the
same code: [`launcher/install.h`](../../launcher/install.h) and [`launcher/install.cpp`](../../launcher/install.cpp).
It is portable C++17 using `std::filesystem` with no Windows API calls, so it builds and runs its tests on Linux. It
follows the co-op mod standard (rules G1, G2 and J1 to J10).

Setup's window is the launcher's: `OpenStrand-Setup.exe` unpacks the package and starts `openstrand.exe --setup window`
([`launcher/setup_window.h`](../../launcher/setup_window.h), drawn by `launcher/face.h`). It lists every copy of the game it
finds (Steam, Epic Games Store, Xbox app), one large button installs, updates or repairs, an update takes every copy that
needs it, and three switches set the desktop shortcut, invite links and firewall rules. Work runs beside the window, which
cannot be closed in the middle of an install. On a PC that cannot draw it, `dist/installer-gui.ps1` opens instead. With
`--data-dir <folder>` and `--game-dir <folder>` (tests) it looks at those game folders only and changes no Windows setting.

The plain window (`dist/installer-gui.ps1`) and command-line verbs (`dist/openstrand-setup.ps1`) call
`openstrand.exe --setup ...` from the package and present its output; they make no file decisions of their
own. This replaced the launcher's earlier `setupInstall` and retired the Python installer (`coop_install.py`,
`make_package.py`) so there is one install implementation, one test suite and one set of mutants. PowerShell handles
only Windows-only actions outside file management: the desktop shortcut, the Windows Firewall rule and invite-link
registration (which invokes the launcher's `--register-protocol`).

## What goes where

- `avrt.dll` (player proxy)
  - Destination: Game folder, beside `ds.exe`
  - Purpose: `ds.exe` imports `AVRT.dll` and does not ship one, so adding it replaces no game file. Steam's verify and
    updates leave it alone. Without a valid launcher ticket it forwards to Windows' `avrt.dll` (co-op off).
- `mod.dll`
  - Destination: `%LOCALAPPDATA%\OpenStrand\redirect-data\mod\`
  - Purpose: Location from which the player proxy loads the mod.
- Launcher and package
  - Destination: `%LOCALAPPDATA%\OpenStrand\app\`
  - Purpose: `openstrand.exe`, `openstrand-server.exe`, a copy of `avrt.dll` and `redirect-data\mod\mod.dll` (the
    reference package the installed launcher compares the game against), `coop-mod.json`, README and licences. Written
    by Setup only; the launcher's own install window leaves its folder where extracted.
- `<file>.coop-receipt.json`
  - Destination: Beside every installed file
  - Purpose: `{"schema":1,"id","version","installed","pending"}`: SHA-256 installed by Setup and, during replacement,
    the target SHA-256.

`coop-mod.json` ([`tools/mod_manifest.py`](../../tools/mod_manifest.py), standard J5) lists every installed file with
its root (`game` or `data`), relative path, SHA-256 and size. A `data` path starting with `app/` refers to the
launcher's folder and is sourced from the package file without the `app/` prefix. The supported `ds.exe` build is the
pinned SHA-256 in [`mod/discovery_options.h`](../../mod/discovery_options.h), shared by Setup, the launcher and the
mod.

Co-op saves, settings (`mod.json`, `launcher.ini`), player keys (`player.key`) and logs live in
`%LOCALAPPDATA%\OpenStrand\` and are never part of an install or an uninstall.

## States and button behaviour

| State (`status --json`) | Button | Condition |
|---|---|---|
| `not-a-game-folder` | Needs attention | No `ds.exe` in the folder. |
| `unsupported-build` | Needs attention | `ds.exe` is not build 13300582 (exit 3). |
| `not-installed` | Install | None of the manifest files is present. |
| `update-available` | Update | A file matches an earlier Setup receipt, is an older unreceipted OpenStrand proxy (identified by its marker text), or a receipt names another version. |
| `needs-repair` | Repair | A file is missing, or the expected files are present without receipts (copied by hand; Repair writes receipts). |
| `installed-by-mod-manager` | Up to date | Expected files are present without receipts and hard-linked (mod manager deployment); Setup leaves them alone. |
| `conflict` | Needs attention | Another program's file with the same name (such as another mod's `avrt.dll`), or a file modified since Setup installed it; never replaced or removed. |
| `up-to-date` | Up to date (then Play) | Every file matches the package with a receipt of this version. |

### Install and uninstall rules

- **Atomic install.** Co-op data files are written first, the player proxy last. Before each file is placed, its receipt
  is written with the `pending` hash; the file is staged, verified and moved into place; then the receipt is completed.
  A partial failure rolls back every file and receipt. A file installed by an earlier version that the new version no
  longer ships is removed if unchanged. Install refuses a running game (exit 4), an unsupported build (exit 3) and a
  damaged package.
- **Safe uninstall.** Uninstall removes every file whose receipt still matches it (regardless of which version installed
  it) and unreceipted OpenStrand files. It keeps files changed since install (listed, exit 1) and foreign files
  (listed). It removes `app\` when empty and removes nothing else in the co-op data folder. Setup's uninstall also
  removes the desktop shortcut, invite-link registration and Windows Firewall rules.
- **No chain-loading (J3).** `redirect/` has no chain loader (`avrt.chain.dll`), so `coop-mod.json` sets
  `"chain_file": null`. If another `avrt.dll` is present, Setup refuses with:
  "The game folder already has an avrt.dll that is not from OpenStrand (another mod's file?). The OpenStrand proxy cannot
  load another avrt.dll after itself, so Setup changes nothing. Remove or rename that file (or uninstall the other mod),
  then run Setup again."

## Finding the game

`findGames` discovers game installations by reading:

1. Every Steam root in the Windows registry (HKCU `SteamPath`, and HKLM `InstallPath` in both registry views).
2. Each root's `steamapps/libraryfolders.vdf` (both current and legacy formats) and `config/libraryfolders.vdf`.
3. `steamapps/appmanifest_1850570.acf` in each library, whose `installdir` names the folder under `steamapps/common`.
4. Steam's uninstall registry entry for app 1850570.

Only folders containing `ds.exe` are kept, each listed once.

## Setup verbs

Standard J9 command-line verbs:

```sh
openstrand.exe --setup status [--json] [<game folder>]   # omit folder to list every install found
openstrand.exe --setup install <game folder> --yes
openstrand.exe --setup uninstall <game folder> --yes
```

`OpenStrand-Setup.exe status|install|uninstall ...` forwards the same arguments through
`dist/openstrand-setup.ps1`, which also removes optional desktop integration (shortcut, invite links, firewall
rules) on uninstall. `openstrand-setup.ps1 options <game folder> [shortcut=on|off invites=on|off firewall=on|off]` is the
window's own step for the three switches: without choices it prints them as JSON.

Exit codes: `0` done, `1` failed, `2` usage error, `3` unsupported game build, `4` game running. `--data-dir <folder>`
overrides the co-op data folder for tests only.

## Moving an install from the earlier name

Until 2026-11 the project was Death Stranding Co-op: data folder `%LOCALAPPDATA%\DeathStrandingCoop`, launcher
`deathstranding-coop.exe`, server `coop-world.exe`, receipt id `death-stranding-coop`. The player's steps are in
[install.md](../players/install.md#renamed-from-death-stranding-co-op).

- **Data folder** (`install::migrateData`, [`launcher/install.h`](../../launcher/install.h)): the launcher runs it at
  every start (not with `--dev-direct` or `--data-dir`), before it opens a log or the setup verbs read the data folder.
  No old folder: nothing to do. The old or the new folder is a link or not a folder: refused, nothing changed. The game
  (`ds.exe`), `deathstranding-coop.exe` or `coop-world.exe` running: nothing changed, the window says what to close and
  exits; `--setup install|uninstall` exit `4`. No new folder: one rename. Both folders: every entry the new folder
  lacks is moved in, folders present in both are merged the same way, and a file present in both stays in the old
  folder and is listed. Nothing is deleted or overwritten; a later start carries on where this one stopped.
- **Setup** (`dist/installer.c`): the single-file Setup renames the old folder to the new one before it makes its
  working folder there, when the new folder does not exist yet and none of those programs runs; otherwise the
  launcher's merge does it.
- **Receipts:** a receipt with the id `death-stranding-coop` is this mod's. Update replaces the old install and
  removes `app/deathstranding-coop.exe` and `app/coop-world.exe` with the other files the new version no longer
  ships; Uninstall removes an old install like a new one.
- **Desktop integration** (`dist/install-state.ps1`): an option the old install had on (shortcut
  `Death Stranding Co-op.lnk`, the `deathstranding-coop` URL key, the firewall rules `Death Stranding Co-op (...)`)
  reads as on, so Update re-creates it under the new name and removes the old one; Uninstall removes both. The
  launcher registers `deathstranding-coop://` beside `openstrand://`, so old invite links open it. The `install` verb
  takes over the shortcut and invite links; firewall rules need the window's administrator step.

## Diagnostics exporter

`dist/diag.ps1` and `dist/diag-rules.json` are embedded as resources in `openstrand.exe`. Choosing **More**, **About and help** →
**Send diagnostics** or running `openstrand.exe --diagnostics-zip` executes that matching copy in hidden
Windows PowerShell, writes `Desktop\OpenStrand-diagnostics-<UTC>.zip` and selects it in Explorer. Nothing is
uploaded. PowerShell was chosen to reuse the MDK2 and Witness co-op diagnostics design and Windows' built-in hardware,
WER, Defender and firewall queries without adding a runtime dependency. `--diagnostics` writes only the bounded
plain-text report.

### Collected files and limits

- **Included:** the plain-text report, masked launcher and mod configs, new `logs\` runs, legacy `redirect-data\` mod,
  proxy, presence and crash files, `system.txt`, `network.txt`, a hashed listing of mod files in the game folder and the
  game's own crash report (`error.txt` beside `ds.exe`, at most 1 MB, masked like the logs, stored as `game/error.txt`).
  A `.dmp` the game itself wrote beside `ds.exe` is listed in `game-folder.txt` and not packed.
- **Excluded:** game files, saves, player keys (`player.key`) and the world database (`world.json`).
- **Safety and errors:** active files are opened with sharing enabled; reparse-point log files are skipped. Missing or
  denied system queries are recorded as unavailable or noted in `manifest.json`.
- **Size cap:** `-MaxLogMB` (default `60`) limits **input log and dump bytes together**, ordered by newest modification
  time first. Any file that does not fit is omitted with a note in `manifest.json`; crash dumps cannot override this
  cap.

### Redaction and integrity

- Legacy UTF-16 logs are converted to UTF-8.
- User names, profile paths, every IPv4 address, MAC addresses, Steam IDs (including `steam_<id>`), email addresses,
  invite codes and secrets are masked before zipping. IPv4 addresses receive stable `ip-N` tokens within a bundle; the
  raw mapping is never exported. Known config secrets are masked wherever they recur.
- Minidump substitutions preserve byte length and offsets for both ASCII and UTF-16LE strings. Dumps may still contain
  other process memory.
- `manifest.json` records size and SHA-256 for every other file in the zip, including `README.txt` (self-hashing is
  impossible). It also records FNV-1a/32 chain check results computed on the original logs before redaction, using the
  `<n> <utc ms> <chain hex8> <text>` format (sequence starting at 0; a final incomplete line is allowed; legacy files
  without chains are marked `not-present`). The manifest is integrity evidence, not a cryptographic signature.

### Manual invocation

Place `diag-rules.json` beside `diag.ps1`:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File diag.ps1 -GameDir "<game folder>" -ReportFile "<text report>"
```

Optional switches: `-DataDir`, `-OutDir`, `-ResultFile`, `-MaxLogMB`, `-NoOpen`.

- `-ResultFile` uses the UTF-8 protocol `OK <zip path>` or `ERR <reason>`.
- `-Fixture` skips hardware and network queries for game-free Windows tests while keeping all privacy rules enabled. The
  launcher never passes `-Fixture`.
- If export takes longer than 2 minutes, the launcher reports that it is still working and leaves temporary exporter
  resources under the co-op data folder so the running script can finish; inspect the Desktop for its output.

Adapted from the MIT-compatible MDK2 and Witness co-op diagnostics designs.

## Tests

- `make -C launcher test`: runs [`launcher/install_test.cpp`](../../launcher/install_test.cpp) on fake game, package
  and data folders, plus 23 `MUTANT_INSTALL_*` mutants (`launcher/test_mutants.py`), among them the move from the
  earlier name: a link followed, the running check ignored, folders not merged, a file overwritten, the old folder
  dropped, and an old receipt refused.
- `make -C dist test`: tests Setup's C core and release tools ([`dist/test_dist.py`](../../dist/test_dist.py),
  [`tools/test_release.py`](../../tools/test_release.py)).

Test coverage details and Windows verification status are recorded in
[Verification: tools and releases](../verification/tools.md#installer-and-release-packaging).
