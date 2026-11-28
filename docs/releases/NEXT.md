# OpenStrand <version> (closed alpha)

Release notes for the next closed alpha of OpenStrand, in preparation: the version number and date are not set, and
this file is renamed to `<version>.md` when they are. For players and testers. The project was called Death Stranding
Co-op until 2026-11; this is the first release under the name OpenStrand. Install, join and reporting instructions are
in [Testing OpenStrand](../players/testers.md); the full list of changes is in the
[changelog](../../CHANGELOG.md#unreleased).

Requirements: DEATH STRANDING DIRECTOR'S CUT on Steam (build 13300582) and 64-bit Windows 10 or 11.

## Updating from Death Stranding Co-op

The new Setup moves an install made under the old name to the new names. Nothing needs to be done by hand, and no
co-op save is lost. This has not yet run on Windows or in the game (status In development).

1. Close the game, the old launcher (`deathstranding-coop.exe`) and its server (`coop-world.exe`).
2. Run `OpenStrand-Setup.exe` and choose **Update**.

| Before | Now |
|---|---|
| `DeathStrandingCoop-Setup.exe` | `OpenStrand-Setup.exe` |
| `deathstranding-coop.exe` (the launcher) | `openstrand.exe` |
| `coop-world.exe` (the server) | `openstrand-server.exe` |
| `%LOCALAPPDATA%\DeathStrandingCoop\` | `%LOCALAPPDATA%\OpenStrand\` |
| Desktop shortcut **Death Stranding Co-op** | **OpenStrand** |
| `deathstranding-coop://` invite links | `openstrand://` (old links still open the launcher) |

- **Setup Update** removes the old launcher and server and moves the desktop shortcut, the invite link keys and the
  firewall rules to the new names.
- **The launcher** moves the old data folder (co-op saves, settings, player key, logs) on its first start. It waits
  until the game and the old programs are closed, never deletes or overwrites a file, and lists any file that exists
  in both folders.
- **Rented servers:** the `deploy/vps` install takes over a `coop-world` install and keeps its world, keys and invite.
- Invites (`DSG-...`) and group keys stay valid.

More: [Renamed from Death Stranding Co-op](../players/install.md#renamed-from-death-stranding-co-op). If the move
fails, report it with **About**, **Send diagnostics** and the [bug form](https://github.com/openstrand-mod/openstrand/issues/new/choose).

## Downloads

| File | Description |
|---|---|
| `OpenStrand-Setup.exe` (+ `.sha256`) | Single-file Setup installer. Not code-signed; in Windows SmartScreen choose **More info**, then **Run anyway**. |
| `openstrand-<version>.zip` (+ `.sha256`) | Portable zip for manual install (run `openstrand.exe` from the extracted folder). |
| `openstrand-test-saves-<version>.zip` (+ `.sha256`) | Optional test saves (Episode 1 start, Episode 3 at Lake Knot, 100% set). Built only when the saves are at hand. |

- **`openstrand-test-saves-<version>.zip`**: place the zip beside `openstrand.exe`, then choose **Saves**,
  **Use this test save**; each save is signed for your Steam account. The launcher repairs damaged checkpoints of
  the earlier test saves at each start ([details](../players/test-saves.md#test-saves-the-game-called-corrupted)).

## What is new

Status terms as in [STATUS.md](../../STATUS.md); a feature In development is not yet verified in the real game. The
changelog lists every change; this is the summary.

In group play on an OpenStrand server (each feature is governed by server rules shown in the launcher before joining):

- **Live structure sync:** structures built by other players (including generators) appear in your world within seconds
  and disappear when dismantled.
- **Server-only world (`world` rule, Public servers):** structures from your own save are hidden while playing on the
  server and return when you play without it; server structures are not written into your save.
- **Cargo set down (`cargo` rule):** cargo dropped by one player lies in other players' worlds until picked up; the
  first to pick it up keeps it.
- **Free build (`free_build` rule, off unless the server enables it):** disables the game's placement restrictions.
- **Communication and interface:** text chat (**Y**), other players on the game map, the server page (**P**), hold
  **F1** for the enabled co-op keys, **F3** for test mode's switches (blood, stamina and the porter's battery now stay
  full), pings (**B**), likes (**L**) and HUD markers for far players.
- **Other players:** gear, carried cargo, vehicles and floating carriers are shown; press **J** next to a moving
  vehicle or carrier to ride along; while driving, press **J** to hook the nearest floating carrier within 8 m, and
  again to detach it.
- **Shared enemies and timefall (`enemies` rule):** downed MULEs, alerted camps and destroyed gazers propagate
  across players; timefall active for one player falls for nearby players.
- **Shared upgrades, roads and orders:** upgrading another player's structure raises its level for everyone; road
  paver contributions apply in full; players within 30 m taking the same standard order at one terminal deliver it
  together.
- **Crowd scaling:** **Other players drawn** in **Settings** (0 to 32, default 15).
- **Server capacity:** up to 65536 player accounts and 1024 concurrent players.

Also new since `v0.1.0-alpha.1`:

- **Jobs, Strandbox and hostile mode (Experimental):** pieces of play started at will, run alone, as a convoy or as a
  race, with a job board in the game and in the launcher's **Jobs** tab, the in-game job editor (**F6**), traps in
  the open world and opt-in hostile races ([Jobs](../players/jobs.md), [Strandbox](../players/strandbox.md)).
- **Story bosses together (Experimental):** the six Boss Battle bosses fought by players in the same fight
  (`group_bosses`, off by default).
- **Debug menu (Experimental), F7:** in test mode or with `debug_menu`.
- **Group play and shared world (In development):** handing and loading cargo, quick chat, proximity voice chat,
  gestures, shared scans, travelling to another player, shared lockers, footpaths, strand contracts and more. The
  launcher setting **New group-play features** (off by default) turns on those not yet verified.
- **Fixed:** graphics settings no longer reset on every launch; overlays and capture tools (such as Discord) no
  longer close the game; floating Odradek arms when players arrive or leave view; test saves the game called
  corrupted (36 of the 63 checkpoints of the 100% set in `v0.1.0-alpha.1`).

## Known issues

- Two players picking up the same dropped crate within the same 3 s window each keep a copy.
- On a server-only world, cargo you set down is saved in your save (structures are not).
- Structures built by other players skip the game's spacing checks and may overlap existing structures.
- Materials contributed to another player's structure below a full level upgrade are not shared (completed level
  upgrades are shared).
- Riding along: a porter more than 20 m from a vehicle cannot board; rider position can lag on a fast-moving vehicle.
- Boss Battle replays together are not included in this release.
- Only Steam build 13300582 is supported; another mod's `avrt.dll` blocks installation.
- Server traffic is not encrypted; play on a LAN, a VPN or a server you trust.
- Updating is manual: run the new Setup installer.
- The move from Death Stranding Co-op has not yet run on Windows or in the game.

## Reporting a bug

Press **F2** in the game, export diagnostics via **About**, **Send diagnostics**, inspect the zip if you wish, and
attach it to the [bug form](https://github.com/openstrand-mod/openstrand/issues/new/choose). Questions and test
invites: the [Discord](https://discord.gg/cXVDf3dfSt).
