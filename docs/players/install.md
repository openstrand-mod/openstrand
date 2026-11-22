# Install, update and uninstall

How to install, update, repair or remove OpenStrand on Windows. For players. OpenStrand targets DEATH STRANDING
DIRECTOR'S CUT on PC (Steam, build 13300582) and is not affiliated with the game's developer or publisher. This
repository contains no game files.

The installer (`DeathStrandingCoop-Setup.exe`) and launcher (`deathstranding-coop.exe`, "Death Stranding Co-op") still
carry the project's earlier name. Engineering details of the install logic are in
[Installer and diagnostics exporter](../reference/installer.md).

## Requirements

- DEATH STRANDING DIRECTOR'S CUT on Steam (build 13300582, betas: None).
- 64-bit Windows 10 or 11.
- Steam running.

## Install with Setup

1. Download `DeathStrandingCoop-Setup.exe` and `DeathStrandingCoop-Setup.exe.sha256` from the
   [Releases page](https://github.com/TommoDotCommo/death-stranding-coop/releases).
2. Optional: check the hash in PowerShell with `Get-FileHash DeathStrandingCoop-Setup.exe` against the `.sha256` file.
3. Run `DeathStrandingCoop-Setup.exe`. Because the alpha is not code-signed, Windows SmartScreen may show "Windows
   protected your PC"; choose **More info**, then **Run anyway**.
4. Setup lists every copy of the game in your Steam libraries and verifies its build. Choose **Install**.

### What Setup changes

- **Game folder:** adds one file, `avrt.dll` (and its `.coop-receipt.json`), beside `ds.exe`. The game loads
  `avrt.dll` but does not ship one, so no game file is replaced.
- **Receipts:** every installed file has a `.coop-receipt.json` beside it, which Setup uses to recognise its own files
  on update, repair and uninstall.
- **Co-op data folder:** installs the launcher, OpenStrand server (`coop-world.exe`), mod (`mod.dll`) and package files
  under `%LOCALAPPDATA%\DeathStrandingCoop\`. Co-op saves, settings (`mod.json`, `launcher.ini`), player keys
  (`player.key`) and logs also live here; your ordinary Steam saves are never written.
- **Options:** a desktop shortcut and invite links (`deathstranding-coop://`) are enabled by default. The Windows
  Firewall rule for hosting is off by default and requests administrator permission once if enabled.

Starting the game directly from Steam without the launcher runs the unmodded game with OpenStrand off.

### Conflicts

Setup refuses to install if another mod's `avrt.dll` is already in the game folder (chain-loading is not supported).
Remove or rename that file, or uninstall the other mod, then run Setup again. Setup also refuses if the game is
running or is not build 13300582.

## Manual install (without Setup)

1. Download and extract `deathstranding-coop-<version>.zip`.
2. Run `deathstranding-coop.exe` from the extracted folder. The launcher runs the same install checks and installs
   `avrt.dll` and `mod.dll` while keeping the launcher in the folder where you extracted it.

## Update and repair

Download the new `DeathStrandingCoop-Setup.exe` and run it. One button shows the action needed:

- **Update:** installs the newer version over an earlier OpenStrand install. Everyone in a group needs the same
  version.
- **Repair:** restores missing files or writes missing `.coop-receipt.json` receipts.
- **Up to date:** all files match; choose **Play** to start the launcher.
- **Needs attention:** unsupported build, missing `ds.exe`, or a conflicting or modified file.

## Uninstall

1. Close the game and run `DeathStrandingCoop-Setup.exe`.
2. Choose **Uninstall**.

Setup removes `avrt.dll`, installed package files, the desktop shortcut, invite links and firewall rules. Files
modified after install and files from other programs are left untouched and listed. Co-op saves, settings and logs
remain in `%LOCALAPPDATA%\DeathStrandingCoop\`; delete that folder to remove them completely.

To remove only OpenStrand from the game folder from inside the launcher, choose **About**, **Remove co-op from the
game**.

## Scripted install and uninstall

Setup supports non-interactive commands:

```powershell
DeathStrandingCoop-Setup.exe status [--json] [<game folder>]
DeathStrandingCoop-Setup.exe install "<game folder>" --yes
DeathStrandingCoop-Setup.exe uninstall "<game folder>" --yes
```

Omit `<game folder>` in `status` to check every Steam install found. Exit codes: `0` done, `1` failed, `2` usage
error, `3` unsupported game build, `4` game running.
