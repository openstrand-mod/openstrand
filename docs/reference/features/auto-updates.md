# Automatic updates

How the launcher finds, downloads and starts a newer OpenStrand Setup. Engineering reference. Paths are relative to the
repository root. The player's view: [Update and repair](../../players/install.md#update-and-repair). Status:
[STATUS.md](../../../STATUS.md#auto-updates).

- [What the launcher does](#what-the-launcher-does)
- [Settings](#settings)
- [Choosing a version](#choosing-a-version)
- [Download and checksum](#download-and-checksum)
- [What is sent](#what-is-sent)
- [Release script contract](#release-script-contract)
- [Code and tests](#code-and-tests)

## What the launcher does

1. At most once a day at start (and whenever the player chooses **More**, **About and help** → **Check for updates**) the launcher asks
   GitHub for the project's release list.
2. If a newer version is allowed by the settings, an automatic check asks once ("Download it now and run its Setup?").
   **No** leaves the offer on **More**, **About and help**: **Download and install** and **Skip this version** stay available.
3. **Download and install** fetches the release's `OpenStrand-Setup.exe.sha256`, then `OpenStrand-Setup.exe`, and
   starts the Setup only when the size and SHA-256 match. The launcher then closes; the player chooses **Update** in
   Setup ([installer.md](../installer.md)).

The launcher never installs without the player's answer, and never updates while any `ds.exe` is running or a lobby is
open (checked when the offer is accepted and again before the Setup starts). When the PC is offline, an automatic
check shows nothing and is not counted as a check; **Check for updates** says the release page was not reachable. A
launcher started for a lab copy (`--dev-direct`) or with `--prepare-only` does not check on its own.

## Settings

`launcher.ini`, section `[launcher]`; both switches are checkboxes on **More**, **About and help**.

| Key | Default | Meaning |
|---|---|---|
| `update_check` | `1` | The daily automatic check. `0` makes no request at all; **Check for updates** still works. |
| `update_prereleases` | `0` | Also offer versions with a pre-release part (below). |
| `update_last` | `0` | UTC seconds of the last answered check. Not changed by an offline failure. A time in the future counts as due. |
| `update_skipped` | empty | The tag chosen with **Skip this version**; the automatic check does not offer it. The button and **Check for updates** do. Changing the pre-release switch clears it. |

## Choosing a version

- The source is `https://api.github.com/repos/openstrand-mod/openstrand/releases?per_page=20`. The list is used, not
  `releases/latest`, because the latest endpoint hides releases that GitHub marks as pre-release, and every OpenStrand
  alpha release carries that mark (`tools/package.py` publishes with `--prerelease`).
- A tag is read as semver 2.0 with an optional leading `v`: `v0.3.0`, `0.4.0-rc.1`. Precedence follows semver: numbers
  compare numerically (0.10.0 is newer than 0.9.0), a pre-release is older than its release, and pre-release parts compare
  identifier by identifier. A tag that is not a version is ignored.
- A **pre-release** is a version with a pre-release part, not GitHub's flag. It is offered only with
  `update_prereleases`. A running launcher whose own version is a pre-release (for example `0.1.0-dev` or a
  `git describe` build) is older than the release it precedes, so it is offered that release.
- Only a version greater than the running one is offered: never an older one. Drafts are ignored. A release must carry both
  `OpenStrand-Setup.exe` (1 byte to 256 MiB) and `OpenStrand-Setup.exe.sha256` under its own
  `releases/download/<tag>/` path, and its page must be under the project's `releases/` path; otherwise it is ignored.

## Download and checksum

- The checksum file is one line in `sha256sum` format, `<64 hex>  OpenStrand-Setup.exe` (a `*` before the name or a
  bare hash is accepted; uppercase hex is lowered). Another name, two lines, a short hash or an HTML page is refused.
- The Setup body must equal the size the release lists and hash to the checksum. Anything else discards the bytes and
  starts nothing. The file is written to `%LOCALAPPDATA%\OpenStrand\update\OpenStrand-Setup-<tag>.exe` (earlier files
  there are removed first), hashed again from disk, then started with the shell's `open` verb.
- Trust: the checksum protects against a damaged or truncated download and a swapped asset, not against someone who can
  publish to the release page, since the checksum comes from the same page. The alpha Setup is not code-signed. A
  signature check against a key pinned in the launcher is not built.

## What is sent

The only requests are an HTTPS `GET` of the release list and, after an accepted offer, of the two assets of one release
(GitHub redirects the asset to its download host, https only). `update.h` refuses any other address
(`allowedUrl`). The request carries `User-Agent: OpenStrand-launcher` without a version, no cookies and no credentials.
No identifier, setting or player data is sent, and nothing is reported back. GitHub sees the player's IP address, as for any
download.

## Release script contract

`tools/release.sh` already publishes the two assets: `OpenStrand-Setup.exe` and `OpenStrand-Setup.exe.sha256`, the
latter written by `tools/package.py sha256` as one `sha256sum` line, and `PUBLISH-<version>.txt` uploads both.
`tools/test_release.py` asserts the file's exact line and that the publish command names both assets. The release tag is
the version the launcher compares.

## Code and tests

| File | Holds |
|---|---|
| `launcher/update.h`, `launcher/update.cpp` | Version parsing and precedence, the release list, the choice, due check, settings, checksum file, address allow-list, the check and the download over a `Fetch` function. Portable, no network. |
| `launcher/update_win.h` | The WinHTTP `Fetch` (timeouts 5 s connect, 15 s send, 20 s receive; a body over the allowed size fails) and the background thread. |
| `launcher/update_stage.h` | Versioned staging and a second checksum check against the saved file. |
| `launcher/main.cpp` | The **More**, **About and help** controls, the timer that collects the result, the offer dialog and starting the Setup. |
| `launcher/update_test.cpp` | The game-free test: `make -C launcher update-test`. |

The test covers versions (numeric order, pre-release order, invalid forms), the list (drafts, missing assets, foreign
addresses, a tag mismatch, size limits), the choice (opt-in, never older, skipped), the daily limit, settings, checksum
file forms, the address allow-list, the check (switch, day, offline, error answers, the exact one request) and the download
(wrong bytes, wrong size, bad or missing checksum, a foreign address never fetched). It also checks the versioned staging filename and verifies the staged file again. Twenty mutants must fail it:
`UPDATE_NUMERIC`, `UPDATE_SEMVER_PRE`, `UPDATE_TAG_PATH`, `UPDATE_URL_ANY`, `UPDATE_ASSET_CHOICE`, `UPDATE_DRAFT`,
`UPDATE_URL_TAG`, `UPDATE_OFF`, `UPDATE_DAILY`, `UPDATE_PRERELEASE_OPTIN`, `UPDATE_OLDER`, `UPDATE_HASH_NAME`,
`UPDATE_GAME`, `UPDATE_QUERY`, `UPDATE_OFFLINE_LOUD`, `UPDATE_SKIPPED`, `UPDATE_SIZE`, `UPDATE_HASH_SKIP`,
`UPDATE_STAGE_HASH`, `UPDATE_STAGE_NAME`.

The [Windows update-chain test](../release.md#windows-update-chain-test) feeds real release assets to the updater
through a local fixture, then runs the staged Setup extractor and the Setup install verb. WinHTTP, the desktop
confirmation and the shell launch of the Setup window need separate interactive checks.
