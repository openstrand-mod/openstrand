# Contributing to OpenStrand

How to contribute code, documentation, game research and test results to OpenStrand, and the rules a contribution
must follow. For contributors and testers. The rules for coding agents and the full project rules are in
[AGENTS.md](AGENTS.md); behaviour in the project is covered by the [Code of Conduct](CODE_OF_CONDUCT.md); security
problems go privately to the [security policy](SECURITY.md), never into a public issue.

Questions and discussion: the [OpenStrand Discord](https://discord.gg/cXVDf3dfSt) (#dev-general, #story-mode, #post-story-and-strandbox).

- [What OpenStrand is made of](#what-openstrand-is-made-of)
- [Repository layout](#repository-layout)
- [Where to read what](#where-to-read-what)
- [Project rules](#project-rules)
- [Where the work is](#where-the-work-is)
- [Building and testing without the game](#building-and-testing-without-the-game)
- [Rules for code](#rules-for-code)
- [Documentation](#documentation)
- [Branches and pull requests](#branches-and-pull-requests)
- [What needs the game](#what-needs-the-game)
- [Contributing test results](#contributing-test-results)
- [Reverse-engineering contributions](#reverse-engineering-contributions)
- [Licensing and what may not be contributed](#licensing-and-what-may-not-be-contributed)
- [Good first issues](#good-first-issues)

## What OpenStrand is made of

OpenStrand has two modes of play and the foundation both stand on.

- **Story mode**: playing the game's story together. Two variants are open: a *shared playthrough*, where the
  players progress one story, and *side by side*, where each keeps their own save and they play through it together.
  Code: `mod/`, `core/`.
- **Post-story mode**: free open-world play apart from the story. Its main feature today is Strandbox, the in-game
  job editor: jobs, boss and MULE traps, convoys, races, hostile mode, any enemy spawned at will. Code: `mod/`,
  `world/`, `launcher/`.
- **Foundation**: the OpenStrand server and its relay, the OpenStrand link, the launcher, Setup and the player proxy.
  Code: `world/`, `launcher/`, `dist/`, `install/`, `redirect/`, `core/`.

Labels on issues and pull requests use the same three parts: `part:story`, `part:post-story`, `part:foundation`. The
terms are defined in [docs/GLOSSARY.md](docs/GLOSSARY.md); how the code fits together is in
[docs/contributing/architecture.md](docs/contributing/architecture.md). Another language for the launcher and the building view:
[docs/contributing/translating.md](docs/contributing/translating.md).

## Repository layout

| Folder | Contents |
|---|---|
| [`core/`](core/CORE.md) | Game-free presence core: handshake, snapshots, clocks, interpolation, reliable events |
| [`mod/`](mod/README.md) | The mod inside the game; reverse-engineering notes in [`mod/game_offsets.md`](mod/game_offsets.md) |
| [`world/`](world/README.md) | The OpenStrand server (`openstrand-server`): strand server and relay |
| [`launcher/`](launcher/README.md) | The Windows launcher: Play, Saves, Settings, More |
| [`install/`](install/README.md) | What goes where; the install logic shared by Setup and the launcher |
| [`dist/`](dist/README.md) | Setup and the diagnostics exporter |
| [`tools/`](tools/README.md) | Release script, status generator and the diagnostics reader |
| [`redirect/`](redirect/README.md) | The proxy DLL: save redirection, network and module policies |
| [`deploy/vps/`](deploy/vps/README.md) | Deploying the server to a rented Linux machine |
| [`vendor/`](vendor/monocypher/README.md) | Monocypher (CC0 or BSD-2-Clause), unchanged |

## Where to read what

| Document | For |
|---|---|
| [STATUS.md](STATUS.md) | Every feature's status and last live check |
| [docs/TASKS.md](docs/TASKS.md) | Open work: live tests, builds, research |
| [docs/VERIFICATION.md](docs/VERIFICATION.md) | The evidence for each status |
| [docs/contributing/](docs/contributing/) | Architecture, testing, translating |
| [docs/reference/](docs/reference/) | Configuration, protocols, server API, launcher, proxy, features |
| [docs/hosting/](docs/hosting/) | Running a server |
| [docs/releases/](docs/releases/) | The notes of each release |
| [docs/GLOSSARY.md](docs/GLOSSARY.md) | The terms used in this project |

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

## Where the work is

- [docs/TASKS.md](docs/TASKS.md): the list of open tasks for contributors and testers, by part, each with an id.
  Name the id in your pull request or test result.
- [STATUS.md](STATUS.md): the status of every feature (Supported, Experimental, In development, Planned, Legacy) and
  the date of its latest live check, by part.
- [docs/status/entities.md](docs/status/entities.md): the entity grid, every game entity a job or the Strandbox can
  spawn or place, and what works for it with several players (spawn, despawn, AI, targeting, paths, sync).
- [docs/status/story.md](docs/status/story.md): the story grid, which systems, orders, areas, bosses and cutscenes
  work in a shared playthrough and side by side.
- [docs/ROADMAP.md](docs/ROADMAP.md): direction and plans.
- Issues labelled `good first issue` or `help wanted`.

STATUS.md, docs/TASKS.md and the two grids are generated from the data files in `docs/status/` by
`tools/status.py`. Change the data file, run `make status`, and commit both; `make test` fails when they differ.

Before starting on something large, comment on its issue or open one, so that two people do not build the same thing.

## Building and testing without the game

The game is not needed to build OpenStrand or to run its tests. The supported build host is Linux.

On Debian or Ubuntu:

```sh
sudo apt-get install g++ mingw-w64 python3 make git
git clone https://github.com/cranebeaker/coop-anything.git    # next to your OpenStrand checkout
cd openstrand
make test    # every game-free test and mutant
make all     # the Windows binaries: proxy, mod, probes, launcher, server
```

The core's tests use the fuzzer of the [coop-anything](https://github.com/cranebeaker/coop-anything) playbook. The
Makefile finds a checkout named `coop-anything` next to this repository's main checkout; elsewhere, pass its absolute
path: `make test HUB=/path/to/coop-anything`.

`make test` runs five groups in turn, which can also be run on their own: `make test-base` (tools, common, proxy,
Setup), `test-core`, `test-mod`, `test-launcher` and `test-world`. It compiles and runs many mutant builds side by
side, one per CPU; on a machine with little memory, limit them with `MUTANT_JOBS=2`. A full run takes one to two hours
on a desktop PC, most of it in the mod's tests. Run the groups you changed while you work; a maintainer runs the whole
suite before merging. The Makefiles of `mod/`, `world/`, `launcher/` and `redirect/` compile through `tools/objcache.py`,
which keeps objects in `~/.cache` so a rebuild compiles only what changed, and notes beside each binary which files it
was made of (`build/X.d`): an edited header makes every binary old that read it. A rule there names its sources and no
headers, except one that is generated (`build/identity.h`, the tables of the languages). `make OBJCACHE= ...` compiles
directly, and everything each time.

Mutant runs have three more variables (details in `mod/mutants.py`). `MUTANT_OPT` is the optimisation flag of the
mutant compiles that go through `MacroBuilds` (default `-O0`: faster to compile, and the mutants only have to fail; the
normal builds keep their flags). `MUTANT_SAMPLE=0.2` runs a deterministic fifth of the mutants, chosen by name with
`MUTANT_SEED` (default 0); every mutant whose macro appears in a file changed against `MUTANT_BASE` (default
`origin/main`, with uncommitted and untracked files) and every mutant of a family whose `*_test` file changed always
runs, and each run prints how many ran and were skipped. Unset, all mutants run. Run the whole set before a release.

Some tests start Windows programs (the proxy fixture, crash recorder, import-table and module tests). They run under
WSL with Windows interop and are skipped elsewhere, so a plain Linux run does not cover them.

`make status-check` verifies that the generated documents match their data. `tools/release.sh VERSION` writes the release files into
`local/release/` and publishes nothing ([release.md](docs/reference/release.md)).

On Windows, MSYS2 with `mingw-w64-x86_64-gcc`, `make` and `python` builds `make all`. Run the test suites one folder at a
time there (`make -C world test`). Other compiler names can be set with `MINGW=...` and `WINDRES=...`.

## Rules for code

- **Every protection has a mutant.** A check that refuses bad input, guards a limit or keeps players apart gets a
  deliberately broken build (a macro named `MUTANT_*` or `MOD_MUTANT_*`) that its test must fail. A test that cannot
  fail proves nothing. Add new mutants to an existing runner or use `mod/mutants.py`, so they run side by side.
- **`make test` stays green**, and `make all` builds without warnings (the Makefiles use `-Werror`).
- **Wire identity.** Every source of `mod.dll` (the `SRC` of `mod/Makefile` and all they include) defines the identity two
  games compare. The build generates it into `mod/build/identity.h` (`mod/build_id.py`); it is not committed.
- **Network policy.** A co-op game does not contact the publisher's online service. Do not weaken
  `redirect/network_policy.h` or its defaults. The normal game with only the comfort switches is a start of its own
  that never loads the co-op mod ([comfort-mode.md](docs/design/comfort-mode.md)). A player may turn the service on for co-op: a new
  feature is then off in that mode (`mod/config.cpp` `serviceOnly`) unless it is shown that nothing goes out twice
  ([online-coop.md](docs/design/online-coop.md)).
- **No input through the desktop.** Live tests drive the game through the mod's `pad.script` and test commands, never
  through `SendInput` or focus changes.
- Report only checks that actually ran. Write "unknown" rather than guess.

The full list, with the reasons, is in [AGENTS.md](AGENTS.md).

## Documentation

Every Markdown file follows [docs/STYLE.md](docs/STYLE.md): the first paragraph says what the document is and who it
is for; facts and instructions only; the status terms and ISO dates; evidence of live runs in
[docs/VERIFICATION.md](docs/VERIFICATION.md), not in feature descriptions. Run the link check in
[STYLE.md](docs/STYLE.md#checklist) before committing. A change that alters behaviour updates the document that
describes it in the same pull request.

## Branches and pull requests

1. Fork the repository and create a branch from `main` (`fix/relay-timeout`, `feat/trap-options`, `docs/hosting`).
2. Keep a pull request to one subject. Commit messages start with the area: `Relay: ...`, `Launcher: ...`,
   `Docs: ...`.
3. Run the test groups your change touches (or all of `make test`), `make all` and the docs link check locally.
4. Open the pull request against `main` and fill in the template: the part, the checks you ran, any live evidence.
5. A maintainer runs `make test`, `make all` and the link check locally before merging. A GitHub Actions workflow
   for the same checks is in `.github/workflows/ci.yml`; it is turned off for now.
6. A maintainer reviews and merges. Work that needs a live check can merge with the status In development; its
   status changes once a maintainer or tester has verified it in the game.

## What needs the game

| You can verify without the game | Needs a live check |
|---|---|
| The core protocol, the relay envelope, the server and the OpenStrand link | Anything that reads or writes game memory for the first time |
| Launcher and Setup logic, the install layout, diagnostics redaction | New addresses, layouts or game functions |
| The proxy's network, file and module policies | What players see: bodies, animations, structures, enemies |
| The mod against fake memory and the fake world (`mod/fake_memory.h`) | Two PCs on real networks, long sessions, many players |
| Every mutant | Performance in the game |

A contributor without the game can build, test and submit everything in the left column. Changes in the right column
are verified by a maintainer in a disposable copy of the game or by testers with a release, and recorded in
[docs/VERIFICATION.md](docs/VERIFICATION.md). Say in the pull request what still needs a live check.

If you own the game and test live yourself: use a disposable copy of the game folder, never your real saves, keep the
network policy on `enforce`, and attach the evidence (values read from the process, the mod's log, the server's
records), not screenshots alone.

## Contributing test results

Testers report with the issue forms:

- **Test result**: one feature or task from [docs/TASKS.md](docs/TASKS.md) tried, with the version, the mode (story
  shared, story side by side, post-story, server hosting), the setup and the result (pass, partly, fail). Attach the
  diagnostics zip (`OpenStrand-diagnostics-<time>.zip`, from the launcher's **More**, **About and help**, **Send diagnostics**).
- **Bug report**: something broke. Press **F2** in the game when it happens, then attach the diagnostics zip.
- **Playtest report**: how a whole session went, including what worked.

A pass is as useful as a failure. The tester guide is [docs/players/testers.md](docs/players/testers.md).

## Reverse-engineering contributions

- [mod/game_offsets.md](mod/game_offsets.md) is the research record for the supported build: addresses, object
  layouts, game functions and the method. Every fact carries an evidence marker (static, live, **UNVERIFIED**,
  Unknown) as defined at the top of that file. About 240 source comments cite its section titles: change a title
  only together with the comments that cite it.
- [research/](research/) holds write-ups of open questions (for example multi-Sam targeting or spawning bosses)
  before they become code.
- Write addresses, layouts and method, not game content: no copied game code, assets, text or data.
- Static findings are welcome without the game. Mark them static or **UNVERIFIED** until a live run confirms them.

## Licensing and what may not be contributed

- OpenStrand is under the [MIT license](LICENSE). By submitting a contribution you agree that it is licensed under
  MIT, and you confirm that you have the right to submit it.
- No game files, assets, saves, logs, memory dumps or crash dumps, in commits, issues or pull requests. Diagnostics
  zips go only into issues, and only after you have looked inside.
- No code from GPL or other copyleft projects, including other mods and servers for the game, even with changes.
  Read their documentation, not their code, when you work on the same problem.
- Third-party code only under a licence compatible with MIT, kept unchanged in `vendor/` with its notice.
- No DRM bypass, Steam emulator or anything that avoids game ownership.

## Good first issues

Issues labelled `good first issue` are small and need no game. Typical ones:

- a guide that says something the launcher or the game no longer does;
- a missing game-free test or mutant for an existing check;
- launcher text, error messages and the tester guide;
- a server option that is documented but has no test.

Ask in the issue if anything is unclear.
