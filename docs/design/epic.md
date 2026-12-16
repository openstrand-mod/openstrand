# Epic Games Store copy

Design for running OpenStrand in the Epic Games Store copy of DEATH STRANDING DIRECTOR'S CUT. Engineering reference
for contributors who touch game addresses, the build check, the launcher's game folders or the start path. The
repository contains no game files.

- [The two executables](#the-two-executables)
- [How the mod finds game code](#how-the-mod-finds-game-code)
- [The build map](#the-build-map)
- [Addresses in the source](#addresses-in-the-source)
- [What the map leaves out](#what-the-map-leaves-out)
- [Launcher](#launcher)
- [Steam-only parts](#steam-only-parts)
- [Open items](#open-items)

## The two executables

Both stores ship the same game build (4027081.179) and the same data files. Only the executable differs: Steam's
`ds.exe` and Epic's `DeathStranding.exe`, and Epic adds `EOSSDK-Win64-Shipping.dll`.

| | Steam `ds.exe` | Epic `DeathStranding.exe` |
|---|---|---|
| SHA-256 | `9d5306d7…edd2b` (the pinned build) | `61482126…c37be` |
| Sections | 7 | 7, the same names; `.text` is 0x1c80 bytes longer |
| Functions (`.pdata`) | 155,834 | 155,834 |
| Imports | `AVRT.dll` (the proxy's), `steam_api64.dll` loaded at run time | the same `AVRT.dll` imports; `EOSSDK-Win64-Shipping.dll` imported |
| Save user | `steam_<64-bit id>` | `epic_<account id>` |

The code is the same code linked a second time: functions keep their order and length. A store's online code (Steam
stats and login ticket, the Epic Online Services sign-in) differs and moves everything after it. Of 247,846
functions (with the leaf functions `.pdata` does not list), 244,832 pair up with bytes equal except for rel32
displacements; the references between them agree (607,699 call and data targets, 196 against, which are folded
duplicates). There is no extra protection section in either executable.

## How the mod finds game code

Every game address in the source is a Steam `ds.exe` RVA: constants beside the code that uses them, code pin tables
(`codepins.h`, the bytes expected at each address), the six start-up signatures (`discovery_signatures.h`) and the
hash pin (`discovery_options.h` `PinnedHash`, which `scan()` requires).

Writing a second set of constants for Epic would double over 1,300 addresses. Instead the image base the mod adds
them to (`image.h` `Base`) carries a map of the running build: `base + rva` moves a pinned RVA to its place in this
build, and `address - base` gives the pinned RVA back. On Steam there is no map and both are plain arithmetic. So
every feature stays written against one executable, and the Epic copy needs no feature code of its own.

- `builds.h` `identify(sha256)`: the pinned build (no map) or a mapped build (its map); anything else is unknown and
  `scan()` refuses it as before.
- An address the map does not hold becomes an unmapped value (bit 63 set): never readable, never equal to a game
  pointer. A code pin there fails with "has no place in this game build (epic)", so the feature that needs it stays off
  with that reason in its health and on the status screen. Nothing guesses.
- Code pins: on a mapped build a byte may differ only as a rel32 displacement that reaches the same place through the
  map (`codepins.h` `movedDisplacement`). Any other difference stays a refusal.
- Under `MOD_IMAGE_STRICT` (the `mod.dll` and feature module builds) `Base` does not convert from an integer, so code
  that mixes a raw address into an RVA sum does not compile. Game-free tests keep plain integers as fake bases.

## The build map

`tools/buildmap.py` generates `mod/buildmap_<name>.h` from both executables and their code databases (the RE kit's
`codedb.py`). It is run once per build and checked in; the game files are not.

1. Align functions in order by (length, instruction count); keep a pair only when its bytes are equal except for rel32
   displacements.
2. Validate pairs by the reference graph: a function whose callers and references all disagree, or a block of fewer than
   three with no reference that agrees, is dropped.
3. Code runs: consecutive pairs with the same offset become one run. Gaps between two proven neighbours are aligned
   instruction by instruction (`objdump`, rip-relative targets compared as one token); at least 80% of the
   instructions must match in blocks of four or more, else the gap stays out.
4. Data runs: points from consistent references, vtables paired by their mapped slots, and pointer slots paired by a
   unique pointer to a mapped function or to a string both builds hold once. Runs of one offset grow while the bytes are
   equal (image pointers compared through the code map).
5. `--check HEADER` verifies every code pin of `mod/` in both executables through the map (displacements as above) and
   lists every address literal the map leaves out.

For the Epic build: 9,588 runs (about 270 KB of header); every code pin the map places has the same bytes in both
builds, and all six signatures match once in each executable.

## Addresses in the source

Nothing changes for contributors: keep writing Steam RVAs. Rules that matter:

- Add an RVA to `s.base` (an `ImageBase`), never to a raw `uint64_t` copy of it. A global's address goes through
  `base + rva` before it is read.
- An upper bound of the image is `base.address() + size`; comparisons with game pointers (`p >= base`) use the load
  address.
- An atomic or a C callback that must hold the base stores `base.address()` and gets the `Base` back with
  `image::loaded(at)`.
- After adding addresses, run `tools/buildmap.py --check mod/buildmap_epic.h` with both executables; an address it
  reports unmapped is off on the Epic copy.

## What the map leaves out

Unmapped on purpose, because the Epic executable has no such code: the Steam stats hook (`achievements`), the Steam
login ticket guard (`loginticket`) and the Steam login manager layout. A few addresses fall in functions whose code
differs between the builds; those features report "has no place in this game build (epic)" until the map holds them
(see [open items](#open-items)).

## Launcher

- Game folders: Steam's libraries as before, plus the Epic Games Launcher's manifests
  (`%ProgramData%\Epic\EpicGamesLauncher\Data\Manifests\*.item`: `AppName`, `InstallLocation`) and Legendary's
  `installed.json`. A folder holding `DeathStranding.exe` is an Epic copy; one holding both executables is Steam's.
- The installer copies the same proxy and mod into either folder; the package manifest lists both builds.
- Start: the Epic copy starts through `com.epicgames.launcher://apps/<namespace>%3A<item>%3A<app>?action=launch&silent=true`,
  so the Epic launcher signs the player in and hands the game its ownership token. The proxy's start ticket names
  the executable that is started, so it works for either.
- The proxy's protected root (no game write lands there) is Steam's folder when the PC has Steam, else the Epic Games
  folder.

## Steam-only parts

| Part | On the Epic copy |
|---|---|
| Achievements guard (Steam stats) | Off: "no Steam stats in this build"; the game's own Epic achievements run as without the mod. |
| Login ticket guard | Off with its reason; it guards a Steam call that the Epic build does not make. |
| Saves folder and save user | The Epic copy's folder and `epic_<id>` user; see open items. |
| Steam account in the launcher | Not needed to start or join; the features that read Steam's account say so. |

## Open items

- The Epic account in the launcher (save folder, shared story saves, test saves, playthroughs): the launcher's
  account is Steam's 32-bit number today.
- Addresses still unmapped in functions whose code differs between the builds: listed by `--check`.
- The Epic Online Services overlay is a module outside the game folder; the proxy's module policy may refuse it
  (the overlay only; the game runs without it).
