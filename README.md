# OpenStrand

OpenStrand is a co-op and shared-world mod for DEATH STRANDING DIRECTOR'S CUT on PC (Steam, build 13300582). Each
player keeps their own save and story. Players who meet in the world see each other and play together. An
OpenStrand server, run by the players themselves, shares what everyone builds.

**Status: closed alpha.** The current release is
[`v0.1.0-alpha.1`](https://github.com/TommoDotCommo/death-stranding-coop/releases/tag/v0.1.0-alpha.1) (2026-11-18).
The state of every feature is in [STATUS.md](STATUS.md).

This repository contains only original mod code: no game files, assets or saves. You need your own copy of the
game. OpenStrand is a fan project and is not affiliated with or endorsed by the game's developer or publisher.

**Names.** OpenStrand is the new name of the project. Some programs keep their earlier names until a later release:
the installer `DeathStrandingCoop-Setup.exe`, the launcher `deathstranding-coop.exe` (shown as "Death Stranding
Co-op"), and the OpenStrand server program `coop-world`.

## Contents

- [Features](#features)
- [Quick start](#quick-start)
- [Keys in the game](#keys-in-the-game)
- [Install, update and uninstall](#install-update-and-uninstall)
- [Test saves](#test-saves)
- [Known issues](#known-issues)
- [Reporting a bug](#reporting-a-bug)
- [Privacy](#privacy)
- [Hosting a server](#hosting-a-server)
- [Building from source](#building-from-source)
- [Repository layout](#repository-layout)
- [Documentation](#documentation)
- [Project rules](#project-rules)
- [License](#license)

## Features

Status terms are defined in [STATUS.md](STATUS.md); each feature's row there links to its evidence.

| Feature | Status |
|---|---|
| Other players near you, drawn as Sam with their movement, poses, name, gear and carried cargo | Supported |
| Many players on one server (one game has shown 16 others) | Supported |
| Other players' vehicles and floating carriers; riding along | Supported |
| Other players on the map; text chat; the server page in the game | Supported |
| Structures built by others appear in your world at once, and go when removed | Supported |
| Your existing structures offered to the server; notices about your own builds | Supported |
| Roads paved together; cargo set down for others; MULEs and timefall shared | Supported |
| Handing cargo over; pings and likes; watching another player | Experimental |
| BT catcher fights and BT story bosses fought together | Experimental |
| Route challenges; collections of structures (`DSK1-` strings) | Experimental |
| Server rules, player keys, the OpenStrand link between servers | Experimental (keys: Supported) |
| Signs, lost cargo, lockers, quick chat, voice chat, gestures, rescue, races | In development |
| [Jobs](docs/players/jobs.md) as convoys and races, [Strandbox](docs/players/strandbox.md) (the job editor), catcher and MULE traps | Experimental |
| Story jobs, in-game and launcher job boards, hostile mode | Experimental |

The first version, a two-player link that shares one playthrough, remains available as opt-in settings and is no
longer developed ([STATUS.md](STATUS.md#two-player-link-legacy)).

## Quick start

Requirements: DEATH STRANDING DIRECTOR'S CUT on Steam, build 13300582 (betas: None); 64-bit Windows 10 or 11; Steam
running.

1. Download `DeathStrandingCoop-Setup.exe` from the
   [Releases page](https://github.com/TommoDotCommo/death-stranding-coop/releases) and run it. Choose **Install**.
2. Start **Death Stranding Co-op** from the desktop shortcut and set your name. Use a nickname.
3. To join a server: **Play**, **Join a friend**, paste the group invite (`DSG-...`), **Join group**.
4. To host one: **Settings**, turn on **Group server**; then **Play**, **Host a game**, **Start group server and
   play**. Send the `DSG-...` invite shown there to your players.

Testers of the closed alpha: follow [docs/players/testers.md](docs/players/testers.md).

## Keys in the game

Hold **F1** in the game for the keys enabled in your session.

| Key | Action |
|---|---|
| P | Server page: the server, who is online and near, its rules |
| Y | Text chat, where the server allows it |
| B / L | Ping where you stand (hold B: where you look) / like the nearest player |
| J | Ride along on another player's vehicle or carrier |
| H | Hand the cargo you hold to the player next to you; take an offer |
| K | Record a route for a route challenge |
| F2 | Mark a problem in the logs for a bug report |

Features still in development add keys when the launcher setting **New group-play features** is on: hold X (quick
chat), N (give blood to a downed player), hold O (player list), NumPad 1-5 (gestures). The game's own controls cover
signs, lockers, materials and repairs.

## Install, update and uninstall

Setup adds one file to the game folder, `avrt.dll`, which the game loads but does not ship, so no game file is
replaced. The launcher, the mod, co-op saves, settings and logs go to `%LOCALAPPDATA%\DeathStrandingCoop`. Starting the
game from Steam without the launcher plays it as before, with OpenStrand off. Run Setup again to update, repair or
uninstall; everyone in a group needs the same version. Details, including SmartScreen, conflicts with other mods and
scripted installs: [docs/players/install.md](docs/players/install.md).

## Test saves

Test saves start you at a chosen point of the story. They are a separate download beside each release
(`deathstranding-coop-test-saves-<version>.zip`) and are never in this repository. In the launcher: **Saves**, **Get
test saves...**, then **Use this test save**. Your previous co-op saves move to a backup folder; your ordinary saves are
never touched. Details: [docs/players/test-saves.md](docs/players/test-saves.md).

## Known issues

- In `v0.1.0-alpha.1`, players on a server are shown without their gear or carried cargo, and an Odradek arm can
  float near you when another player arrives or leaves view. Both are fixed for the next release.
- Players in different homes have not played together yet. Two PCs in one home have, through a rented server.
- Received structures skip the game's spacing and area checks, so they can overlap something in your world. The
  server keeps the objects it hands out 20 m apart.
- A structure removed from the server stays in a running game until its area loads again.
- The game accepts only a limited number of objects of each kind per area (for example 5 cairns at Lake Knot); the
  server chooses which.
- Server traffic is not encrypted. Play on a LAN, a VPN or a server you trust.
- Only build 13300582 is supported; other builds are refused.
- The alpha's binaries are not code-signed; SmartScreen and some antivirus programs warn.

## Reporting a bug

1. Press **F2** in the game when something goes wrong. This marks the moment in the logs.
2. In the launcher, **About**, **Send diagnostics**. This saves
   `DeathStrandingCoop-diagnostics-<time>.zip` on your Desktop, with user and computer names, addresses and Steam ids
   removed. Check its contents before you send it.
3. Open an issue with the [bug form](https://github.com/TommoDotCommo/death-stranding-coop/issues/new/choose) and
   attach the zip.

What the zip contains and how to read it: [docs/players/troubleshooting.md](docs/players/troubleshooting.md).

## Privacy

OpenStrand has no telemetry and sends nothing to its author. While it runs, the game talks only to the server you
choose and to the players in your session; the publisher's online service is blocked. Setup makes no network
connection. Diagnostics leave your PC only when you send them.

## Hosting a server

The OpenStrand server (`coop-world`) has two parts on one port (49100 by default): the strand server (HTTP), which
shares structures, likes, roads and the other shared-world data, and the relay (UDP), which carries the real-time
presence of players who are near each other.

- **From the launcher.** Turn on **Group server** in Settings and choose **Start group server and play**. Windows
  Firewall must allow `coop-world.exe` to receive on the server's port, TCP and UDP
  ([docs/hosting/group-server.md](docs/hosting/group-server.md)).
- **On a rented Linux server.** Follow [docs/hosting/rented-server.md](docs/hosting/rented-server.md).
- **Rules, player keys, the OpenStrand link and administration.** See
  [docs/hosting/server-rules.md](docs/hosting/server-rules.md),
  [docs/hosting/openstrand-link.md](docs/hosting/openstrand-link.md) and
  [docs/hosting/administration.md](docs/hosting/administration.md).
- **By hand.** A `mod.json` without `peer`, with `server`, `relay`, `relay_key`, `player_id`, `others` and
  `online_server`, and the server's address in the proxy's `COOP_NETWORK_PEERS`
  ([A group config](docs/reference/configuration.md#a-group-config-no-partner)).

## Building from source

Requires `g++`, the MinGW-w64 cross-compiler, Python 3, and a checkout of the
[coop-anything](https://github.com/cranebeaker/coop-anything) playbook for its fuzzer (`HUB=<path>`). No game is
needed.

```sh
make test                          # every game-free test and mutant
make all                           # Windows binaries (proxy, mod, probes)
tools/release.sh v0.1.0-alpha.1    # release files into local/release/; publishes nothing
```

The supported build host is Linux. On Windows, MSYS2 (`mingw-w64-x86_64-gcc`, `make`, `python`) builds `make all`;
run the test suites one directory at a time there (`make -C redirect portable-test` needs `rg` on `PATH`). Other
compiler names can be set with `MINGW=...` and `WINDRES=...`.

The Makefiles compile through `tools/objcache.py`: each source becomes an object kept in a cache shared by every
checkout (`~/.cache/death-stranding-coop/objcache`), so a rebuild compiles only the sources that changed, the sources
of one command compile side by side, and a mutant build (`-DMUTANT_X`, `-DMOD_MUTANT_X`) compiles only the sources that
mention its macro and links the rest from the normal build's objects. The binaries are byte for byte those of the
direct command (`python3 -B tools/test_objcache.py --tree` checks real targets). `make OBJCACHE= ...` compiles
directly; `OBJCACHE_SLOTS` caps how many compilers run at once on the machine (default: half the CPUs).

## Repository layout

| Folder | Contents |
|---|---|
| [`core/`](core/CORE.md) | Game-free presence core: handshake, snapshots, clocks, interpolation, reliable events |
| [`mod/`](mod/README.md) | The mod inside the game; reverse-engineering notes in [`mod/game_offsets.md`](mod/game_offsets.md) |
| [`world/`](world/README.md) | The OpenStrand server (`coop-world`): strand server and relay |
| [`launcher/`](launcher/README.md) | The Windows launcher: Play, Saves, Challenges, Settings, About |
| [`install/`](install/README.md) | What goes where; the install logic shared by Setup and the launcher |
| [`dist/`](dist/README.md) | Setup and the diagnostics exporter |
| [`tools/`](tools/README.md) | Release script and the diagnostics reader |
| [`redirect/`](redirect/README.md) | The proxy DLL: save redirection, network and module policies |
| [`deploy/vps/`](deploy/vps/README.md) | Deploying the server to a rented Linux machine |
| [`vendor/`](vendor/monocypher/README.md) | Monocypher (CC0 or BSD-2-Clause), unchanged |

## Documentation

| Document | For |
|---|---|
| [STATUS.md](STATUS.md) | Every feature's status and last live check |
| [CHANGELOG.md](CHANGELOG.md) | Changes per release; full notes in [docs/releases/](docs/releases/) |
| [docs/players/testers.md](docs/players/testers.md) | Alpha testers: install, join, report, stay safe |
| [docs/players/](docs/players/) | Players: install, launcher, test saves, voice, route challenges, collections, jobs, Strandbox, troubleshooting |
| [docs/hosting/](docs/hosting/) | Server hosts: group server, rented server, rules, OpenStrand link, administration |
| [docs/contributing/](docs/contributing/) | Contributors: architecture and testing |
| [docs/reference/](docs/reference/) | Engineering reference: configuration, protocols, server API, launcher, proxy, features |
| [docs/ROADMAP.md](docs/ROADMAP.md) | What is planned |
| [docs/GLOSSARY.md](docs/GLOSSARY.md) | The terms used in this project |
| [docs/VERIFICATION.md](docs/VERIFICATION.md) | Evidence for each status |
| [docs/STYLE.md](docs/STYLE.md) | How documentation in this repository is written |

## Project rules

- Your own legitimately owned copy only. Nothing bypasses Steam ownership or any protection.
- Modded games never contact the publisher's online service (`redirect/network_policy.h`). A server run by the
  players, on loopback or a listed address, is allowed.
- Development uses disposable test copies, never real saves. Players install with Setup; co-op saves stay apart from
  ordinary saves.
- No game files in this repository. Research notes describe addresses and layouts, not game content.

Built with the [coop-anything](https://github.com/cranebeaker/coop-anything) playbook.

## License

[MIT](LICENSE). DEATH STRANDING is a trademark of its owners. This project is not affiliated with or endorsed by
them.
