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
| Save folder | `%LOCALAPPDATA%\KojimaProductions\DeathStrandingDC\<32-bit account>` | `%USERPROFILE%\AppData\LocalLow\KojimaProductions\DeathStrandingDC\<Epic account id, 32 hex digits>` |
| Store sign-in | the Steam client, in another process | Epic Online Services inside the game process: the Epic launcher passes an exchange code on the command line, and the game signs in over HTTPS (`api.epicgames.dev`) |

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
   instructions must match in blocks of four or more. A gap function of the same length that every agreeing caller
   reaches at the candidate's start is taken whole (an inline jump table disassembles as noise). Code left between
   two runs of the same offset that is as long in both builds (several functions in one gap, or a block too short to
   confirm) is taken whole at that offset when every byte that differs is a 4-byte displacement reaching the same
   place through the map (a rel32, or a jump table's image-relative constant) and no reference from a proven function
   into it disagrees. Otherwise the gap stays out.
4. Data runs: points from consistent references, vtables paired by their mapped slots, and pointer slots paired by a
   unique pointer to a mapped function or to a string both builds hold once. Runs of one offset grow while the bytes are
   equal (image pointers compared through the code map).
5. `--check HEADER` verifies every code pin of `mod/` in both executables through the map (displacements as above) and
   lists every address literal the map leaves out.

For the Epic build: 10,425 runs (1,102 of them from the gap rule of step 3, 268,789 bytes of code; 33 gaps a proven
reference contradicts and 268 with a difference no displacement explains stay out); 282 of the 285 code pins have the
same bytes in both builds (the other three are the Steam login ticket, below), and all six signatures match once in each
executable.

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
- Check game bytes with `codepins.h`, never with a raw read and `memcmp`: `codepins::differs(s, name, rva, bytes)`
  for a hand-made check (a rel32 that the map moves still passes, also one the pin cuts short at its end; an
  unmapped RVA says "has no place in this game build"). Compare a call, jump or rip-relative target with
  `codepins::reaches(s, name, rva, relOff, len, target)` or `codepins::direct(s, name, rva, opcode, target)`, and
  decode one with `codepins::target`: the rel32 counts from where the instruction is in the running build.
- Write a rel32 from addresses (`codepatch::rel32(base + site + 5, base + stub)`), never from the difference of two
  RVAs: two runs of the map can move by different amounts.
- Left raw on purpose: `0xcc` padding checks (they must see the mod's own earlier patch, so a second install is
  refused), bytes a detour copies into its trampoline (copied exactly), and the in-process crash guard's read.

## What the map leaves out

Unmapped on purpose, because the Epic executable has no such code: the Steam stats hook (`achievements`), the Steam
login ticket guard (`loginticket`) and the Steam login manager layout. A few addresses fall in code or data the map
does not prove yet; those features report "has no place in this game build (epic)" until the map holds them (see
[open items](#open-items)). The rescue pull and the double's construction request were among them until the gap rule
(step 3) placed their functions: [Mapped later](#mapped-later).

Data the map moves but whose layout it does not keep: the two class pointers at the start of a construction record
are 0x10 apart in the pinned build, but the Epic image lays some classes' tables out differently (the rain shelter's
second pointer is 0x30 after its first, `0x3ddd058`/`0x3ddd088`, which are `0x3ddb098`/`0x3ddb0a8` in the pinned
build). `structures.cpp` compares the pair through the map; with the raw distance the Epic copy did not see shelters
other players built, and built them again (live 2026-12-17).

### Mapped later

Two features were off on the Epic copy until the gap rule (2026-12-17): their functions sit in gaps the alignment left
out (a function with a switch whose neighbours' instruction counts differ, a jump table the code database splits into
pieces). Each address below is the Steam RVA and its place in `DeathStranding.exe`.

| Feature | What it needs | Evidence |
|---|---|---|
| Help struggle free (`rescue.cpp` `nativePullApi`, `struggle`) | The drag routine `0x287f250` -> `0x2881fc0` (compared with the routine pointer at drag state +0x130); its pins "pull release test" `0x287fd26` -> `0x2882a96` and "pull progress" `0x287fd96` -> `0x2882b06`. Mapped before: the drag state vtable `0x3d841f8`, the porter, controller and player state vtables and the blood setter `0x27400f0` (its pin passes). | The gap `0x287f1fb`..`0x2881a10` lies between two runs moved by `0x2d70` and is as long in both builds. The routine (1,919 instructions to its first jump table) has every instruction at the same offset with the same length and text; the 430 operands that differ each reach the same place through the map. Its two jump tables (40 cases) give the same case targets. Its one reference, slot 4 of the vtable at `0x4bd1420`, maps to `0x4bd3400`, which holds `0x2881fc0`. Both pins have the same bytes at their new places. |
| The double's construction request (`double.cpp` `queueConstruct`) | The type-to-id-kind call `0x2ccf1d0` -> `0x2cd1f40`. Mapped before, each passing its byte check: the request constructor and destructor, the word at request +2, the new id, the queue push, the string copy, the area id call and the two globals (construction manager, game module). | The gap `0x2ccf149`..`0x2ccf430` lies between two runs moved by `0x2d70`, as long in both builds. 14 instructions, the same lengths and text; the image-base `lea` and the two table offsets differ, each the same place through the map; its jump table's 46 cases match; all nine callers sit at their mapped places and call `0x2cd1f40`. Its 16 checked bytes pass the `codepins` rule (the `lea` reaches the image base in both). |

No feature code changed: both features check their bytes as before, and the map now gives the checks a place. The same
rule placed the developer actions' faint state (`devact`, lab builds only). `make -C mod image-test` requires these four
places in the Epic map.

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
| Achievements guard | The same rule on the Epic path: `mod/eos_achievements.h` swaps the game's import slots of `EOS_Achievements_UnlockAchievements` and `EOS_Stats_IngestStat` (each called through its slot, checked in the executable) and, while the guard blocks, sends EOS the call with nothing in it from the game's next `EOS_Platform_Tick` (a third slot), after the real tick. Sent inside the game's own call (until 2026-12-17), EOS answered at once and the game's completion callback waited on a lock its caller held: the Epic copy hung after every held-back unlock ([live result](#live-result)). |
| Login ticket guard | Off with its reason; it guards a Steam call that the Epic build does not make. |
| Saves folder and save user | The launcher's account is a store-aware `Account` (`launcher/saves.h`): the Epic copy's folder is `redirect-data\locallow\...\<id>` (real profile: LocalLow) and the save user is `epic_<id>`, seen in the Epic copy's profile. The id is the newest 32-hex folder the game made under DeathStrandingDC (co-op tree first, then the real LocalLow); no Epic launcher file is read. Copying saves, test saves, playthroughs, shared story saves and backups use it. |
| Steam account in the launcher | Not needed to start or join; the features that read Steam's account say so. |

## Open items

- The Epic account in the launcher is done game-free (see the saves row above). Not yet seen live: a join with shared story saves on the Epic copy. A server that does not take keys (the Friends preset a host's launcher starts) knows a Steam player by the Steam account the game signs in with, which the Epic copy has none of: until v0.4.3 an Epic host, or an Epic player joining from another PC, got the game's error 50000 and went on in offline mode. The launcher now names the Epic copy's game by its player number there (`/k/pN`, as a joiner on the host's PC is named), and an Epic host's launcher names that account to its own server as the host's game (`--host-account pN`); a server that takes keys names it by its ticket as before. The mod's `look_player` stays Steam-only (0 for Epic).
- Addresses still unmapped: listed by `--check` (besides the Steam-only ones: a BT probe's knowledge update
  `0x29a84c0` and its vtable `0x3da6648`, the patrol path constructor `0x2b6d600`, and the data at `0x623267b`,
  `0x63949d3` and `0x782598d`). On the Epic copy the features behind them refuse with their reason.
- The Epic Online Services overlay is a module outside the game folder; the proxy's module policy refuses it (seen
  live; the overlay only).
- The Epic sign-in: by the owner's decision (2026-12-16) the Epic copy may reach Epic's own sign-in hosts, listed by
  name in one place (`redirect/network_policy.cpp`, `store_signin_hosts`), on that executable only.

## Live result

First start of the Epic copy with the proxy and the mod (2026-12-16; Legendary started it with the ownership token):

- The proxy loads into `DeathStranding.exe` and redirects the game's folders. The save folder is
  `AppData\LocalLow\KojimaProductions\DeathStrandingDC\<Epic account id>`.
- The game loads `EOSSDK-Win64-Shipping.dll`, then resolves `api.epicgames.dev` again and again. The proxy's enforced
  network policy refuses it, as it refuses every host that is not the group's server. The game never loads its
  renderer (`dxgi`, `d3d12`), opens no window and plays no sound within four minutes. The proxy starts the mod on the
  game's first audio call, so the mod never starts. The Steam copy loads its renderer right after the same point.
- So the Epic copy signs in with Epic Online Services inside the game process before it starts, and does not start
  without that sign-in. The Steam copy's sign-in happens in the Steam client, outside the game, which is why the
  policy never had to admit a store. The release launcher sets the policy to `enforce` with the group's server as
  the only peer, so every Epic player would see the same hang.

The owner then decided that the Epic copy, and only it, may reach Epic's own sign-in and ownership hosts, listed by
name. With `api.epicgames.dev` listed (2026-12-16, second session):

- The proxy logs `NETWORK enforce peers=0 store=epic sign-in hosts=1`, lets the game resolve and connect to
  `api.epicgames.dev` (`NET_STORE ... learned 2 address(es)`), and still refuses the game's own service
  (`clientconfig.api.wwsga.me`) and everything else.
- EOS then asks for `connect.epicgames.dev` (EOS Connect), which stays refused; the game goes on without it.
- The game loads its renderer and reaches the title screen; the mod starts and logs `GAME build epic (mapped onto
  the pinned build, 9323 runs)` and `LOGIN Steam ticket guard off: the epic copy signs in without a Steam ticket`.
  On a new Epic account the title screen first shows 505 Games' telemetry consent dialog.
- One feature refused on the Epic copy: `STORYPANEL unavailable: OnDecide thunk (0x30d57b0) differs from build
  13300582`, because its byte check compares by hand instead of through `codepins` (displacements moved by the map).

The rescue pull and the double's construction request with the Epic copy in one kit copy's place (`DS_EPIC_SLOT`,
2026-12-17; [verification](../verification/tools.md#epic-games-store-copy)):

- The Epic copy logs `GAME build epic (mapped onto the pinned build, 10425 runs)`, `PULL on`, `PULL struggle path
  found` and `LIVEBUILD on`; no "unavailable" line for the pull or the construction request.
- Help struggle free in both directions (`dskit smoke pullfree`): the caught copy's drag state, read from its process
  through the map, turns eligible, its progress goes 0 to 25 when the helper presses, and the game releases it.
- The double's construction: the Epic copy builds a generator through its own construction request, uploaded and
  standing in the Steam game; as receiver it builds the stand-in's shelter and climbing anchors (`LIVEBUILD`), each
  once, standing, taken down when the server removes them, and the Steam host's generator.
- Two faults found on the way, both of the mod on the Epic copy:
  - The achievements guard held an unlock back by sending EOS an empty call from inside the game's call. EOS
    answered at once, and the game's completion callback (Epic-only code) waited on a lock its caller held. The
    game hung right after every held-back unlock (four runs, the crash recorder's hang record each time). The guard
    now sends that call from the game's next `EOS_Platform_Tick`.
  - Shelters other players built were built again and again, then given up. The build map's inverse searched the
    build side in pinned order, but 1,892 runs are out of that order there, so `address - base` failed for them.
    Among them were the rain shelter's class pointers, and the structure reader dropped those records. The inverse
    now has its own build-side order, and the reader compares the pair through the map.

## Where the work stands (2026-12-17)

Done: the build map and the mod and proxy on it; the launcher finding, installing and starting the Epic copy; the
Epic sign-in host list; the launcher's Epic account (`epic_<id>`); every hand-made byte check through `codepins`; the
achievements guard on the EOS imports. Live: a solo start to the title (`ACHIEVEMENTS guard ON (Epic)`, story panel
on) and `dskit smoke epicgroup` with a Steam host passed ([verification](../verification/tools.md#epic-games-store-copy)).
The rescue pull and the double's construction request work live with the Epic copy beside a Steam copy, each in both
roles ([live result](#live-result)).

Two PCs, two stores (2026-12-17, live): the Epic copy hosted with the launcher's `--group-host` and its default Friends
preset, and a Steam copy on another PC joined with `--group-join` over the network. On the v0.4.2 launcher the Epic
host's game could not sign in (error 50000, offline mode) and the server listed only the Steam player. With the
launcher naming the Epic copy (`/k/pN`), the same run passed: both games signed in (the server's world listed two
players), each saw and labelled the other, each drew the other as the character he chose (validated, posed, dressed,
hands clear of the jacket), and cargo hand-over was on in both. The same run with a Steam copy in place of the Epic
one passed too (the control).

Left: the feature module's raw image-base sums (lab only), an Epic player joining from another PC (the launcher names
it as it names the host; not seen live), a cargo hand-over driven to the end with an Epic player, a shared story save
between a Steam and an Epic account, and an unblocked Epic achievement in ordinary play (not run: it would unlock on a
real account).
