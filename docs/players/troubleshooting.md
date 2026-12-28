# Troubleshooting and bug reports

How to mark a bug in the game, export a diagnostics bundle and inspect its contents. For players and testers. Known
issues for the current alpha are listed in [README.md](../../README.md#known-issues) and
[Testing OpenStrand](testers.md); engineering details of the exporter and reader are in
[Installer and diagnostics exporter](../reference/installer.md#diagnostics-exporter) and
[Release packaging and tools](../reference/release.md#diagnostics-reader).

Something does not work the very first time? The table at the end of [Your first time](first-time.md#when-something-does-not-work) has the usual causes.

## Mark a problem and export diagnostics

Before you export: press **F5** in the game. The mod status screen lists every feature that is asked for but not
working, with the reason ([status screen](../reference/features/status-screen.md)). A screenshot of it helps a report.

1. Press **F2** in the game when a problem happens. This writes a numbered `BUGMARK` line into your log, saves the
   previous 60 s in a flight file, and (in group play) sends the same mark number to nearby players and the server log.
   One press every 2 s counts, up to 30 per hour.
2. In the launcher, open **More**, **About and help**, **Send diagnostics** (or run `openstrand.exe --diagnostics-zip`).
3. Wait for the zip to finish (if it takes longer than 2 minutes, the launcher reports that it is still working; check
   your Desktop once it completes). The launcher saves `Desktop\OpenStrand-diagnostics-<UTC>.zip` and selects
   it in Explorer. Nothing is uploaded automatically.
4. Review the zip if you wish, then attach it to a report using the
   [bug form](https://github.com/openstrand-mod/openstrand/issues/new/choose), stating what you did, what you
   expected and what happened.

After the game crashed, the launcher's **Play** page shows a notice with **Send diagnostics** (the same zip) and
**Dismiss**. It shows once for each crash and not while the game runs. The zip then holds the game's own crash report
(`error.txt`) too.

### What the diagnostics zip contains

- The plain-text diagnostics report, masked `launcher.ini` and `mod.json`, recent mod/proxy/presence/crash logs (up to
  60 MB of input logs and dumps, newest first), `system.txt`, `network.txt`, a hashed listing of mod files in the game
  folder, the game's crash report (`error.txt`, if the game wrote one), and `manifest.json` (hashes and pre-redaction log integrity checks).
- **Never included:** game files, saves, your `player.key` or `world.json`.
- **Redacted before zipping:** Windows user and computer names, profile paths, IPv4 addresses (replaced with stable
  `ip-N` tokens), MAC addresses, Steam IDs, email addresses, invite codes and secrets. Crash minidumps have matching
  strings masked in place, but may still contain other process memory; share crash dumps only with people you trust.

## Inspecting diagnostics zips

Contributors and server hosts can inspect one or more diagnostics zips without extracting them using
`tools/diag_report.py` (Python 3):

```sh
python3 tools/diag_report.py host.zip guest.zip --timeline merged.txt --align
python3 tools/diag_report.py player.zip --map matching.map --dll matching.dll --module avrt.dll
python3 tools/diag_report.py logs --raw --json
```

- Verifies every `manifest.json` hash and reports pre-redaction log chain integrity.
- Merges timestamped logs from multiple players into one timeline; `--align` aligns timelines using unique shared
  **F2** `BUGMARK` numbers.
- Summarises crash exception codes, module offsets, flight files and minidump stacks (with optional matching linker map
  and DLL symbols).
- Exit codes: `0` clean, `1` manifest, chain or collection problem, `2` unreadable or malformed input.

Full reader options and limits are in [Release packaging and tools](../reference/release.md#diagnostics-reader).

## You pressed Play and nothing comes, or the game is the ordinary one

The launcher watches what becomes of a start and says so on **Play**:

- **Steam has not started the game yet.** Look at Steam's own window: it may be updating the game, copying saves from the cloud, or asking you something (the first start with OpenStrand asks whether the game may be started
  with its options).
- **The game took more than two minutes to start.** A start is good for two minutes; after that the game is the ordinary one, with your own saves and without OpenStrand. Close it and press **Play** again: now it starts at once.
- **The game runs, but without OpenStrand.** Close it and press **Play** again. If it stays so, a virus scanner may have taken OpenStrand's file out of the game's folder; Setup puts it back.

## "The group's server did not answer" when you join

Most often the invite holds only the address of the host's home network, and you are somewhere else. The launcher says so when it can tell. Do you both have the game on Steam? Then the host
ticks **Friends can join through Steam** on **Host a game**, starts, and sends a new invite. Otherwise the host needs to
send a new invite after one of the steps in [Playing with friends who are not in your home](friends-elsewhere.md).

## The game cannot reach the server

While the game runs, **Play** shows why the server refused you (full, your player number already signed in from another game, or a
different version) in plain words. When the game has been trying to connect for 60 seconds or more, it shows a short checklist: a
fresh invite, the host's server and firewall, port forwarding or a VPN, your own firewall, and Play solo to tell the server from the
game. The game's log has a `NET stats` line every 10 seconds with the link's speed in each direction. Details:
[link statistics](../reference/features/link-stats.md).

## The launcher cannot move the data folder

The first start after the rename from Death Stranding Co-op moves `%LOCALAPPDATA%\DeathStrandingCoop\` to
`%LOCALAPPDATA%\OpenStrand\` ([install.md](install.md#renamed-from-death-stranding-co-op)).

- "cannot while the game, the earlier co-op launcher or its server is running": close `ds.exe`,
  `deathstranding-coop.exe` and `coop-world.exe` (Task Manager), then start the launcher again.
- "These stayed in `%LOCALAPPDATA%\DeathStrandingCoop`": those files exist in both folders. The launcher kept the
  ones in `%LOCALAPPDATA%\OpenStrand\`; compare the two and move what you need by hand.
- "is a link or not a folder": the launcher does not follow links. Move the contents by hand.

## Other programs in the game

Overlays, capture tools and antivirus software that inject DLLs into `ds.exe` are recorded in the proxy's audit log
and held to OpenStrand's file and network limits. They no longer close the game, though an overlay
may not work fully. The hooks of Medal, OBS and Streamlabs game capture, and RivaTuner (MSI Afterburner) are allowed by name in
their install folders. If the game misbehaves with one running, test without it and mention it in your bug report.
