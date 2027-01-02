<h1 align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/assets/openstrand-header-dark.webp">
    <img alt="OpenStrand: porters cross a green, rocky valley to a walled city by the sea" src="docs/assets/openstrand-header-light.webp" width="100%">
  </picture>
</h1>

<p align="center"><b>Co-op and shared-world play for DEATH STRANDING DIRECTOR'S CUT on PC</b></p>

<p align="center">
  <a href="https://discord.gg/cXVDf3dfSt"><img alt="Discord" src="https://img.shields.io/discord/1576062528205758557?label=discord&logo=discord&logoColor=white&labelColor=1d1f1c&color=475d2a"></a>
  <a href="https://github.com/openstrand-mod/openstrand/releases"><img alt="Latest release" src="https://img.shields.io/github/v/release/openstrand-mod/openstrand?include_prereleases&label=release&labelColor=1d1f1c&color=ceaa50"></a>
  <a href="https://github.com/openstrand-mod/openstrand/releases"><img alt="Downloads" src="https://img.shields.io/github/downloads/openstrand-mod/openstrand/total?label=downloads&labelColor=1d1f1c&color=475d2a"></a>
  <a href="https://github.com/openstrand-mod/openstrand/stargazers"><img alt="Stars" src="https://img.shields.io/github/stars/openstrand-mod/openstrand?label=stars&labelColor=1d1f1c&color=805c2f&style=flat"></a>
  <a href="LICENSE"><img alt="License: MIT" src="https://img.shields.io/github/license/openstrand-mod/openstrand?labelColor=1d1f1c&color=805c2f"></a>
  <br>
  <img alt="Game: DEATH STRANDING DIRECTOR'S CUT" src="https://img.shields.io/badge/game-DEATH%20STRANDING%20DIRECTOR%27S%20CUT-1d1f1c">
  <img alt="Platform: Windows, Steam" src="https://img.shields.io/badge/platform-Windows%20%C2%B7%20Steam-1d1f1c">
</p>

<p align="center">
  <a href="https://github.com/openstrand-mod/openstrand/releases/tag/v0.12.0">Download</a> ·
  <a href="docs/players/safety.md">Is it safe?</a> ·
  <a href="docs/players/testers.md">Help test</a> ·
  <a href="CONTRIBUTING.md">Contribute</a> ·
  <a href="https://discord.gg/cXVDf3dfSt">Discord</a>
</p>

Play DEATH STRANDING with others: see them in your world, carry each other's cargo, fight bosses side by side, go
through the story together, and build and race your own jobs. Free, for PC (Steam, build 13300582; the Epic Games Store
copy of the same version; or, experimental, the Xbox app's PC Game Pass copy, 1.4.1961.0).

<p align="center"><img alt="The launcher: Play online, Host a game, Join a friend, Play solo, The normal game" src="docs/assets/launcher.png" width="720"></p>

- **Play online.** One button joins the main server, no invite needed. **F11** finds matches, deliveries and fights with
  whoever is there. Begin with the whole map open, or with your own save. Your level, side, crew and home stay on the server: [the world online](docs/players/online-world.md).
- **Play the story with friends.** One of you hosts from the launcher and sends an invite. Everyone plays the same story:
  its orders, cargo, bosses and cutscenes are shared.
- **Build your own jobs.** Press **F6**, fly over the world and place anything: ruins, camps, enemies, bosses, weapons, vehicles,
  weather, songs. Try it at once, publish it, and others race your best time. That is the [Strandbox](docs/players/strandbox.md); [job recipes](docs/players/job-recipes.md) has ideas to begin with.
- **Leave the rules of the world behind.** Leap a kilometre, fly a truck with jets and wings, ride the titan or the whale, be the giant everybody runs from, or race through gates in the sky
  while the ground turns to tar: [the wild things](docs/players/strandbox.md#the-wild-things).
- **Or keep the normal game**, online as usual, with only the comfort switches you like, such as skipping scenes you
  know and the key press after a loading screen.
- **In your language:** English, Deutsch, Français, Español, Português (Brasil), Русский, 日本語, 한국어, 简体中文. First translations;
  [corrections](docs/contributing/translating.md) are welcome.

New here? [Is it safe?](docs/players/safety.md) says what it changes on your PC, what it sends, why Windows warns and how to check that
yourself. Then: [Quick start](#quick-start).

**Status: alpha.** The current release is
[`v0.12.0`](https://github.com/openstrand-mod/openstrand/releases/tag/v0.12.0) (2026-12-29). Expect bugs,
crashes and unfinished features. [STATUS.md](STATUS.md) says what works, what is experimental and when each feature
was last checked in the real game.

This repository contains only original mod code: no game files, assets or saves. You need your own copy of the game.
OpenStrand is a fan project and is not affiliated with or endorsed by the game's developer or publisher.

## Where to go

| I want to... | Go to |
|---|---|
| Play it | [Quick start](#quick-start) |
| Play with friends in other homes (through Steam, router, Tailscale) | [Friends who are not in your home](docs/players/friends-elsewhere.md) |
| Know whether it is safe | [Is OpenStrand safe?](docs/players/safety.md) |
| Read it in my language, or correct a line | [Translating](docs/contributing/translating.md) |
| Help test | [Help test](#help-test) |
| Contribute code | [Contribute](#contribute) |
| Host a server | [Hosting a server](#hosting-a-server) |
| Report a bug | [Reporting a bug](#reporting-a-bug) |
| Ask a question or talk to the team | [Discord](https://discord.gg/cXVDf3dfSt) |
| See what works | [STATUS.md](STATUS.md) |
| Report a security problem | [SECURITY.md](SECURITY.md) |

## Contents

- [What OpenStrand is](#what-openstrand-is)
- [What works today](#what-works-today)
- [Quick start](#quick-start)
- [Help test](#help-test)
- [Contribute](#contribute)
- [Keys in the game](#keys-in-the-game)
- [Handing cargo over in group play](#handing-cargo-over-in-group-play)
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
- [Community and security](#community-and-security)
- [License](#license)

## What OpenStrand is

OpenStrand has two main parts and a foundation under both. [STATUS.md](STATUS.md) and the
[task list](docs/TASKS.md) group features by how far they are: new and to test, working, in development, legacy.

| Part | What it is |
|---|---|
| Story mode | Playing the game's story together. Two variants stay open: a **shared playthrough** (one story, progressed together) and **side by side** (each player keeps their own save and story, and they play together in one world). |
| Post-story mode | Free open-world play apart from the story: [jobs](docs/players/jobs.md), the [Strandbox](docs/players/strandbox.md) editor, traps, convoys, races and hostile mode. |
| Foundation | The launcher, Setup, the OpenStrand server, the proxy and the network. Both parts use it. |

Playing together, in either part, means seeing other players as Sam, chat, pings, handing cargo over, vehicles and a
shared world of structures, roads and cargo. An OpenStrand server shares this between the players connected to it.
Co-op does not use the publisher's online service, unless you turn that on for yourself ([Stay on the game's own online
service](docs/players/launcher.md#staying-on-the-games-own-online-service), new). **The normal game**, a start of its own, is the
ordinary game with your own saves and its own online service, and only the comfort switches you choose. Terms: [GLOSSARY.md](docs/GLOSSARY.md).

## What works today

[STATUS.md](STATUS.md) shows every feature in one of four groups and defines the status terms (Supported,
Experimental, In development, Planned). Most live checks used two or three copies of the game on one PC; the main
paths also ran on two PCs through a rented server (2026-11-18), and the cargo ledger on two PCs over Tailscale
(2026-12-03).

- **New — please test: the story together.** One of you hosts (**Host a game**), everybody else joins, and you play one story: the same cargo, handed over,
  dropped, lost to MULEs and found again; orders handed in together; cutscenes, fights and bosses side by side; helping each other up. Tap **F4** for the
  group menu, press **F5** to see what works and what does not. What to try, step by step: [docs/TASKS.md](docs/TASKS.md).
- **New — please test: the main server.** **Play online** in the launcher joins it without an invite, with a ready-made save that has everything unlocked or with your own.
  **F11** finds [something to play](docs/reference/features/job-finder.md) there with whoever is on: points matches, deliveries and
  fights. **F6** builds your own from the air ([Strandbox](docs/players/strandbox.md)), and a link shares it.
- **Working.** Seeing other players as Sam with movement, poses, name, gear and carried cargo, vehicles, the map, text
  chat, structures built by others, roads and server rules are Supported. Several others (one run showed 16) can be on
  one server.
- **In development, not ready for testing.** Voice, the server directory, linked servers. Built or planned and kept; do not test or report them yet. The
  [Strandbox entity grid](docs/status/entities.md) shows what each kind of enemy, boss and object can do.
- **Retired.** The two-player direct lobby and its partner and `share_*` link keys were retired on 2026-12-07. Play with
  friends on a group server ([launcher guide](docs/players/launcher.md)).
- **Not built.** Encryption of server traffic and moderation are open ([roadmap](docs/ROADMAP.md#before-a-public-release)).

The story grid shows how far each piece of the story works: [docs/status/story.md](docs/status/story.md).

Per feature: [STATUS.md](STATUS.md). Open work, with test steps: [docs/TASKS.md](docs/TASKS.md). Evidence behind each
status: [docs/VERIFICATION.md](docs/VERIFICATION.md). Plans: [docs/ROADMAP.md](docs/ROADMAP.md).

## Quick start

**Never used a mod before? [Your first time](docs/players/first-time.md) goes from the download to standing next to your friend, step by step.** The
launcher shows the same steps under **First time here?** and with **F1**.

You need DEATH STRANDING DIRECTOR'S CUT on a 64-bit Windows 10 or 11 PC: the current Steam version, or (both experimental) the Epic Games Store or the
Xbox app's PC Game Pass version. Everyone needs their own copy of the game.

1. Download `OpenStrand-Setup.exe` from the
   [Releases page](https://github.com/openstrand-mod/openstrand/releases) and run it. Choose **Install**.
2. Start **OpenStrand** from its icon on your desktop and type the name your friends should see.
3. One of you hosts: **Host a game**, **Copy invite**, send it to your friends, **Start the shared story**. The launcher asks whether to bring your own
   progress along; your normal saves are never changed.
4. Everyone else joins once the host's game is running: **Join a friend**, paste the invite, **Join**.
5. Friends in other homes? When you all have the game on Steam, the invite works as it is. Otherwise they need one more step: your router or Tailscale. [Playing with friends who are not in your home](docs/players/friends-elsewhere.md).

Setup, the launcher and the mod are not code-signed yet, so SmartScreen warns on first run
([why, and how to check the download](docs/players/safety.md)).

## Help test

Anyone can download the alpha and test it. Testing is the most useful contribution while features are still
unverified in the real game.

1. Read [docs/players/testers.md](docs/players/testers.md): install, join, report, stay safe.
2. Install the [latest release](https://github.com/openstrand-mod/openstrand/releases). Optional: the
   [test saves](#test-saves) start you at a chosen point of the story.
3. Pick a test from **New — please test** in [docs/TASKS.md](docs/TASKS.md): story co-op on a group server first.
   Each lists its setup, steps and expected result. Features under **In development — not ready for testing** are not
   tested yet.
4. Report what happened, also when it worked, with the
   [Test result form](https://github.com/openstrand-mod/openstrand/issues/new?template=test-result.yml). Report
   anything that broke as a [bug](#reporting-a-bug).
5. Find someone to test with in **#looking-for-group** on the [Discord](https://discord.gg/cXVDf3dfSt); the
   [tester guide](docs/players/testers.md) explains group servers.

## Contribute

Code, documentation, research and tests are welcome. Start with [CONTRIBUTING.md](CONTRIBUTING.md).

- Open work is listed per feature in [docs/TASKS.md](docs/TASKS.md): builds, research, design and polish. Open an
  issue that names the task before you start, so work is not done twice.
- Build and test: [Building from source](#building-from-source) and
  [docs/contributing/testing.md](docs/contributing/testing.md). Most tests need no game.
- How the parts fit together: [docs/contributing/architecture.md](docs/contributing/architecture.md). Rules for
  contributors and coding agents: [AGENTS.md](AGENTS.md).
- Writing documentation: [docs/STYLE.md](docs/STYLE.md).
- Ideas: the [feature request form](https://github.com/openstrand-mod/openstrand/issues/new?template=feature-request.yml).
- Behaviour in the project: [CODE_OF_CONDUCT.md](CODE_OF_CONDUCT.md).

## Keys in the game

Hold **F1** in the game for the keys enabled in your session.

| Key | Action |
|---|---|
| F4 | Group menu: what happened while you were away, cargo, story, players, history, settings, mod status |
| P | The group menu's **Players** page: the server, who is online and near, its rules |
| F5 | What works and what does not |
| Y or Enter | Text chat, where the server allows it |
| X (hold) | Quick chat: eight ready lines, which everyone reads in the language of their own game |
| B or middle mouse button / L | Ping where you stand (hold: where you look) / like the nearest player |
| J | Ride along on another player's vehicle or carrier |
| H | Hand the cargo you hold to the player next to you; take an offer |
| F10 (hold) | Agree to a question of your group (1 s), or skip a cutscene for yourself alone (3 s) |
| F2 | Mark a problem in the logs for a bug report |

Features still being tested add keys when their box on **Group settings** is ticked: N (give blood to a downed player), O (player
list), NumPad 1-5 (gestures). The game's own controls cover
signs, lockers, materials and repairs.

## Handing cargo over in group play

In group play, **H** offers eligible carried cargo to the nearest player within 4 m.
That player's **H** takes it; the giver's **H** takes an open offer back.

On keyboard/mouse, the action HUD shows the player's name above **H Hand Over Cargo**, **Offered to NAME** above
**H Take Back**, or **From NAME** above **H Take Cargo**. It shows no hand-over rows when H has no hand-over action
or belongs to carrying a player or loading a vehicle. The info-log notices remain on every input device.
`handover_prompt` is on by default with `group_handover`; it can be turned off separately. The HUD prompt requires
the default H binding. [Cargo rules and limits](docs/reference/features/cargo-handover.md#handing-cargo-over-in-group-play).

Cargo set down, picked up, handed over and story cargo go through the server's case ledger, on by default in group play:
each case is in one porter's hands at a time, and the take is the claim. `"case_ledger":false` in the game's config
shares no cargo.

## Install, update and uninstall

Setup adds one file to the game folder, `avrt.dll`, which the game loads but does not ship, so no game file is
replaced. The launcher, the mod, co-op saves, settings and logs go to `%LOCALAPPDATA%\OpenStrand`. Starting the
game from Steam without the launcher plays it as before, with OpenStrand off. Run Setup again to update, repair or
uninstall; everyone in a group needs the same version.

Details, including SmartScreen, conflicts with other mods and scripted installs:
[docs/players/install.md](docs/players/install.md). The project was called Death Stranding Co-op until 2026-11;
[what moved when it was renamed](docs/players/install.md#renamed-from-death-stranding-co-op).

## Test saves

Test saves start you at a chosen point of the story. They are a separate download beside each release
(`openstrand-test-saves-<version>.zip`) and are never in this repository. They are installed from the launcher's
command line. Your ordinary saves are never touched.
Details: [docs/players/test-saves.md](docs/players/test-saves.md).

## Known issues

- Updating from Death Stranding Co-op (`v0.1.0-alpha.1`) to OpenStrand moves the install to the new names; this has
  not yet been tried on a real PC ([release notes](docs/releases/v0.2.0.md#updating-from-death-stranding-co-op)).
- Players in different homes have been on the main server together (since 2026-12-23), but no longer session of theirs has been
  looked at yet. Two PCs in one home have played through a rented server.
- Received structures skip the game's spacing and area checks, so they can overlap something in your world. The
  server keeps the objects it hands out 20 m apart.
- A structure removed from the server stays in a running game until its area loads again.
- The game accepts only a limited number of objects of each kind per area (for example 5 cairns at Lake Knot); the
  server chooses which.
- The Medal, OBS (and Streamlabs) and RivaTuner (MSI Afterburner) overlays and capture hooks are allowed but have not
  been tried in the game. Discord's overlay hook has been (only the hook file).
- Server traffic is not encrypted. Play on a LAN, a VPN or a server you trust.
- Only build 13300582 is supported; other builds are refused.
- The alpha's binaries are not code-signed; SmartScreen and some antivirus programs warn.

More: [STATUS.md](STATUS.md#known-gaps) and [docs/players/troubleshooting.md](docs/players/troubleshooting.md).

## Reporting a bug

1. Press **F2** in the game when something goes wrong. This marks the moment in the logs.
2. In the launcher, **More**, **About and help**, **Send diagnostics**. This saves
   `OpenStrand-diagnostics-<time>.zip` on your Desktop, with user and computer names, addresses and Steam ids
   removed. Check its contents before you send it.
3. Open an issue with the [bug form](https://github.com/openstrand-mod/openstrand/issues/new?template=bug.yml) and
   attach the zip.

What the zip contains and how to read it: [docs/players/troubleshooting.md](docs/players/troubleshooting.md).
Security problems go to [SECURITY.md](SECURITY.md), not to a public issue.

## Privacy

OpenStrand has no telemetry and sends nothing to its authors. In co-op the game talks only to the server you choose and
to the players in your session; the publisher's online service is blocked, unless you turned on **Stay on the game's own online
service**: then your game signs in to it with your account, and only the calls on [one list](docs/design/online-coop.md#what-goes-out) pass. **The normal game** is the game as you
bought it: it uses its own online service and your own saves, and OpenStrand's part in it opens no connection. Setup
makes no network connection. Diagnostics leave your PC only when you send them.

## Hosting a server

The OpenStrand server (`openstrand-server`) has two parts on one port (49100 by default): the strand server (HTTP),
which shares structures, likes, roads and the other shared-world data, and the relay (UDP), which carries the
real-time presence of players who are near each other.

- **From the launcher.** In **Play**, choose **Host a game** and then **Start the shared story**. Windows
  Firewall must allow `openstrand-server.exe` to receive on the server's port, TCP and UDP
  ([docs/hosting/group-server.md](docs/hosting/group-server.md)).
- **On a rented Linux server.** [docs/hosting/rented-server.md](docs/hosting/rented-server.md).
- **Rules, player keys, the OpenStrand link and administration.**
  [server rules](docs/hosting/server-rules.md), [OpenStrand link](docs/hosting/openstrand-link.md),
  [administration](docs/hosting/administration.md).
- **By hand.** [A group config](docs/reference/configuration.md#a-group-config-no-partner).

## Building from source

Requires `g++`, the MinGW-w64 cross-compiler, Python 3, and a checkout of the
[coop-anything](https://github.com/cranebeaker/coop-anything) playbook for its fuzzer (`HUB=<path>`). No game is
needed.

```sh
make test                          # every game-free test and mutant
make all                           # Windows binaries (proxy, mod, probes)
tools/release.sh v0.12.0           # release files into local/release/; publishes nothing
```

The supported build host is Linux. On Windows, MSYS2 (`mingw-w64-x86_64-gcc`, `make`, `python`) builds `make all`;
run the test suites one directory at a time there. Other
compiler names can be set with `MINGW=...` and `WINDRES=...`. Compiler caching and the rest of the build:
[AGENTS.md](AGENTS.md) and [docs/contributing/testing.md](docs/contributing/testing.md).

`make status-check` verifies that [STATUS.md](STATUS.md), [docs/TASKS.md](docs/TASKS.md) and the grids match their
sources in [docs/status/](docs/status/README.md).

## Repository layout

| Folder | Contents |
|---|---|
| [`core/`](core/CORE.md) | Game-free presence core: handshake, snapshots, clocks, interpolation, reliable events |
| [`mod/`](mod/README.md) | The mod inside the game; reverse-engineering notes in [`mod/game_offsets.md`](mod/game_offsets.md) |
| [`world/`](world/README.md) | The OpenStrand server (`openstrand-server`): strand server and relay |
| [`launcher/`](launcher/README.md) | The Windows launcher: Play, Saves, Challenges, Settings, About |
| [`install/`](install/README.md) | What goes where; the install logic shared by Setup and the launcher |
| [`dist/`](dist/README.md) | Setup and the diagnostics exporter |
| [`tools/`](tools/README.md) | Release script, status generator and the diagnostics reader |
| [`redirect/`](redirect/README.md) | The proxy DLL: save redirection, network and module policies |
| [`deploy/vps/`](deploy/vps/README.md) | Deploying the server to a rented Linux machine |
| [`vendor/`](vendor/monocypher/README.md) | Monocypher (CC0 or BSD-2-Clause), unchanged |

## Documentation

| Document | For |
|---|---|
| [STATUS.md](STATUS.md) | Every feature's status and last live check |
| [docs/TASKS.md](docs/TASKS.md) | Open work: live tests, builds, research |
| [Strandbox entity grid](docs/status/entities.md), [story grid](docs/status/story.md) | What works for each enemy, boss and story piece |
| [CHANGELOG.md](CHANGELOG.md) | Changes per release; full notes in [docs/releases/](docs/releases/) |
| [docs/players/friends-elsewhere.md](docs/players/friends-elsewhere.md) | Hosting for friends in other homes: through Steam, router, Tailscale, port forwarding |
| [docs/players/safety.md](docs/players/safety.md) | Before installing: what it changes and sends, why Windows warns, how to check it |
| [docs/players/testers.md](docs/players/testers.md) | Testers: install, join, report, stay safe |
| [docs/players/](docs/players/) | Players: install, launcher, test saves, voice, collections, jobs, Strandbox, troubleshooting |
| [docs/hosting/](docs/hosting/) | Server hosts: group server, rented server, rules, OpenStrand link, administration |
| [docs/contributing/](docs/contributing/) | Contributors: architecture and testing |
| [docs/reference/](docs/reference/) | Engineering reference: configuration, protocols, server API, launcher, proxy, features |
| [docs/ROADMAP.md](docs/ROADMAP.md) | What is planned |
| [docs/GLOSSARY.md](docs/GLOSSARY.md) | The terms used in this project |
| [docs/VERIFICATION.md](docs/VERIFICATION.md) | Evidence for each status |
| [docs/STYLE.md](docs/STYLE.md) | How documentation in this repository is written |

## Project rules

- Your own legitimately owned copy only. Nothing bypasses Steam ownership or any protection.
- Co-op games do not contact the publisher's online service (`redirect/network_policy.h`). A server run by the
  players, on loopback or a listed address, is allowed. Two exceptions: the normal game, where only the comfort switches
  run ([comfort-mode.md](docs/design/comfort-mode.md)), and a player who turned the service on for themselves, under a list of calls and with
  everything off that would send something twice or distort it ([online-coop.md](docs/design/online-coop.md)).
- Development uses disposable test copies, never real saves. Players install with Setup; co-op saves stay apart from
  ordinary saves.
- No game files in this repository. Research notes describe addresses and layouts, not game content.

Built with the [coop-anything](https://github.com/cranebeaker/coop-anything) playbook.

## Community and security

- Chat, questions and finding other testers: [Discord](https://discord.gg/cXVDf3dfSt).
- Bugs, test results and feature requests: [GitHub issues](https://github.com/openstrand-mod/openstrand/issues/new/choose).
- Vulnerabilities: [SECURITY.md](SECURITY.md).
- Conduct: [CODE_OF_CONDUCT.md](CODE_OF_CONDUCT.md).

## License

[MIT](LICENSE). DEATH STRANDING is a trademark of its owners. This project is not affiliated with or endorsed by
them.

[CREDITS.md](CREDITS.md) lists the work of other projects that OpenStrand reuses, with thanks.
