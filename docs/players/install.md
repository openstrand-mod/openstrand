# Install, update and uninstall

How to install, update, repair or remove OpenStrand on Windows. For players. OpenStrand targets DEATH STRANDING
DIRECTOR'S CUT on PC (Steam, build 13300582) and is not affiliated with the game's developer or publisher. This
repository contains no game files.

**Never used a mod before?** [Your first time](first-time.md) is the short way: from the download to standing next to your
friend, step by step.

The installer is `OpenStrand-Setup.exe` and the launcher `openstrand.exe`. Engineering details of the install logic
are in [Installer and diagnostics exporter](../reference/installer.md). What it does on your PC, why Windows warns and how
to check it yourself: [Is OpenStrand safe?](safety.md)

- [Requirements](#requirements)
- [Install with Setup](#install-with-setup)
- [Manual install (without Setup)](#manual-install-without-setup)
- [Update and repair](#update-and-repair)
- [Uninstall](#uninstall)
- [Scripted install and uninstall](#scripted-install-and-uninstall)
- [Renamed from Death Stranding Co-op](#renamed-from-death-stranding-co-op)

## Requirements

- DEATH STRANDING DIRECTOR'S CUT on Steam (build 13300582, betas: None). Experimental: the Epic Games Store copy of the
  same version, or the Xbox app's PC Game Pass copy (1.4.1961.0).
- 64-bit Windows 10 or 11.
- Steam running (for an Epic or Xbox copy, its own launcher, signed in).

## Install with Setup

1. Download `OpenStrand-Setup.exe` and `OpenStrand-Setup.exe.sha256` from the
   [Releases page](https://github.com/openstrand-mod/openstrand/releases).
2. Optional: check the hash in PowerShell with `Get-FileHash OpenStrand-Setup.exe` against the `.sha256` file.
3. Run `OpenStrand-Setup.exe`. Because the alpha is not code-signed, Windows SmartScreen may show "Windows
   protected your PC"; choose **More info**, then **Run anyway**.
4. Setup lists every copy of the game it finds (Steam, Epic Games Store, Xbox app) and verifies its build. Choose **Install**.

### What Setup changes

- **Game folder:** adds one file, `avrt.dll` (and its `.coop-receipt.json`), beside `ds.exe`. The game loads
  `avrt.dll` but does not ship one, so no game file is replaced.
- **Receipts:** every installed file has a `.coop-receipt.json` beside it, which Setup uses to recognise its own files
  on update, repair and uninstall.
- **Co-op data folder:** installs the launcher, OpenStrand server (`openstrand-server.exe`), mod (`mod.dll`) and package files
  under `%LOCALAPPDATA%\OpenStrand\`. Co-op saves, settings (`mod.json`, `launcher.ini`), player keys
  (`player.key`) and logs also live here; your ordinary Steam saves are never written.
- **Options:** a desktop shortcut and invite links (`openstrand://`) are enabled by default. The Windows
  Firewall rule for hosting is off by default and requests administrator permission once if enabled.

Starting the game directly from Steam without the launcher runs the unmodded game with OpenStrand off.

### Conflicts

Setup refuses to install if another mod's `avrt.dll` is already in the game folder (chain-loading is not supported).
Remove or rename that file, or uninstall the other mod, then run Setup again. Setup also refuses if the game is
running or its build is not a supported one ([Requirements](#requirements)).

## Manual install (without Setup)

1. Download and extract `openstrand-<version>.zip`.
2. Run `openstrand.exe` from the extracted folder. The launcher runs the same install checks and installs
   `avrt.dll` and `mod.dll` while keeping the launcher in the folder where you extracted it.

## Update and repair

The launcher checks the [Releases page](https://github.com/openstrand-mod/openstrand/releases) for a newer version once
a day. When there is one it asks before doing anything; **Yes** downloads the new Setup, checks that the file is the one
we published, starts it and closes the launcher. Choose **Update** there: your co-op saves and settings stay. It never
updates while the game runs and sends nothing about you. In the launcher, **More**, **About and help** has **Check for updates** and two checkboxes: the
daily check, and pre-releases (off by default). Details: [Automatic updates](../reference/features/auto-updates.md).

To update by hand, download the new `OpenStrand-Setup.exe` and run it. One button shows the action needed:

- **Update:** installs the newer version over an earlier OpenStrand install. Everyone in a group needs the same
  version.
- **Repair:** restores missing files or writes missing `.coop-receipt.json` receipts.
- **Up to date:** all files match; choose **Open OpenStrand** to start the launcher.
- **Needs attention:** unsupported build, missing `ds.exe`, or a conflicting or modified file.

## Uninstall

1. Close the game and run `OpenStrand-Setup.exe`.
2. Choose **Remove OpenStrand**.

Setup removes `avrt.dll`, installed package files, the desktop shortcut, invite links and firewall rules. Files
modified after install and files from other programs are left untouched and listed. Co-op saves, settings and logs
remain in `%LOCALAPPDATA%\OpenStrand\`; delete that folder to remove them completely.

To remove only OpenStrand from the game folder from inside the launcher, choose **More**, **About and help**, **Remove OpenStrand from the
game**.

## Scripted install and uninstall

Setup supports non-interactive commands:

```powershell
OpenStrand-Setup.exe status [--json] [<game folder>]
OpenStrand-Setup.exe install "<game folder>" --yes
OpenStrand-Setup.exe uninstall "<game folder>" --yes
```

Omit `<game folder>` in `status` to check every copy of the game found. Exit codes: `0` done, `1` failed, `2` usage
error, `3` unsupported game build, `4` game running.

## Renamed from Death Stranding Co-op

Until 2026-11 OpenStrand was called Death Stranding Co-op. An install from then moves to the new names by itself, the
first time the new Setup or launcher runs. Nothing needs to be done by hand, and no co-op save is lost.

| Before | Now |
|---|---|
| `DeathStrandingCoop-Setup.exe` | `OpenStrand-Setup.exe` |
| `deathstranding-coop.exe` (the launcher) | `openstrand.exe` |
| `coop-world.exe` (the server) | `openstrand-server.exe` |
| `%LOCALAPPDATA%\DeathStrandingCoop\` | `%LOCALAPPDATA%\OpenStrand\` |
| Desktop shortcut **Death Stranding Co-op** | **OpenStrand** |
| `deathstranding-coop://` invite links | `openstrand://` (old links still open the launcher) |
| `deathstranding-coop-test-saves-<version>.zip` | `openstrand-test-saves-<version>.zip` (both are found) |

- **Data folder:** the co-op saves, settings, player key and logs move to `%LOCALAPPDATA%\OpenStrand\`. The move
  waits until the game, the old launcher and its server are closed; the launcher says so and changes nothing until
  then. A file that exists in both folders stays in `%LOCALAPPDATA%\DeathStrandingCoop\` and the launcher lists it:
  nothing is deleted or overwritten.
- **Update:** Setup replaces the old launcher and server with the new ones, and takes over the old desktop shortcut,
  invite links and firewall rules under the new names.
- **Uninstall:** Setup also removes an install made under the old name.
- Invites (`DSG-...`) and group keys stay valid.

