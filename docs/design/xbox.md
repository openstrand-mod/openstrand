# Xbox app copy

Design for running OpenStrand in the Xbox app (PC Game Pass, Microsoft Store) copy of DEATH STRANDING DIRECTOR'S
CUT. Engineering reference for contributors who touch the build check, the launcher's game folders, the start path or
the proxy's rules. It builds on [the Epic Games Store copy](epic.md): read that first for the build map. The
repository contains no game files.

- [The package](#the-package)
- [How the mod knows the build](#how-the-mod-knows-the-build)
- [The build](#the-build)
- [Launcher](#launcher)
- [Proxy](#proxy)
- [Saves](#saves)
- [Store-only parts](#store-only-parts)
- [A player's Xbox copy today](#a-players-xbox-copy-today)
- [Where it stands](#where-it-stands)

## The package

The Xbox app installs the game as a Microsoft Store (GDK) package, `KOJIMAPRODUCTIONSCo.Ltd.DSDC` (family
`KOJIMAPRODUCTIONSCo.Ltd.DSDC_98qq2hk7wynyj`, title id `60C7C4ED`), into a folder the player chose:
`<drive>\XboxGames\DSDC\Content` by default. Windows registers the package at
`%ProgramFiles%\WindowsApps\KOJIMAPRODUCTIONSCo.Ltd.DSDC_<version>_x64__98qq2hk7wynyj`, a junction to that folder.

| | Steam `ds.exe` | Xbox app `ds.exe` |
|---|---|---|
| Folder | `steamapps\common\DEATH STRANDING DIRECTORS CUT` | `<drive>\XboxGames\DSDC\Content`, beside `appxmanifest.xml` and `MicrosoftGame.Config` |
| Data files | `data\*.bin` | `packed_GDK\*.bin`: the same names, other sizes |
| On disk | a plain file | encrypted (`$KERNEL.GAMING.ENCRYPTED` extended attribute): no other process reads it; the started game runs it |
| Started by | Steam | the Xbox app: the package's application (`GameLaunchHelper.exe`, id `SubmissionMaster`) starts `ds.exe` |
| Package version | | 1.4.1961.0 |

The other files of the folder are plain and the folder is writable by the player (the Xbox app's mod support, on by
default since 2022 for GDK games): the proxy (`avrt.dll`) goes beside `ds.exe` as on Steam.

## How the mod knows the build

Steam and Epic name a build by the SHA-256 of the executable file (`builds.h` `identify`). The Xbox copy's file is
encrypted on disk, so no hash of the file can be known in advance. Its code as loaded names it instead
(`codehash.h`): SHA-256 over each executable section's VirtualSize bytes, in the order of the section table. The
code sections hold no relocations (every absolute address is in `.rdata` or `.data`), so the hash is the same at every
load address, and the mod takes it before it patches anything.

`openHostSampler` (`discovery.cpp`) hashes the file first, as before. When the file cannot be read, or its hash names
no build, it hashes the loaded code and asks `identify` again. The generated map header of the Xbox build holds that
code hash where Epic's holds a file hash; the rest (the map, `scan()`'s refusal of an unknown build) is unchanged.

The launcher and Setup cannot read the file either. They know the Xbox build by its package: name and version from
`appxmanifest.xml` (`KOJIMAPRODUCTIONSCo.Ltd.DSDC_1.4.1961.0`), listed in `coop-mod.json` under the build. A new
version of the package is refused as unsupported until a map is made for it; the mod checks the code itself in any
case. The supported package is `builds.h`'s `XboxPackage`; it names none until the mod's features are verified on the Xbox
build (next section), so the launcher refuses the Xbox copy with a message that says so, and Setup lists no Xbox build.
A test start (`--dev-direct`) accepts the package the map is made from (`XboxMappedPackage`).

## The build

The Xbox app's `ds.exe` (package 1.4.1961.0; PE TimeDateStamp `0x698aa5db`, 2026-02-10; SizeOfImage `0x86e0000`) is
not the Steam build relinked, as the Epic one is: it is another compile of the game, two years after the Steam build
(`0x65b642b2`, 2024-01-28). Read from the running game (the code sections hold no relocations, so the image read back
and moved to its preferred base is the file's code):

| | Steam | Xbox app |
|---|---|---|
| Functions (`.pdata`) | 247,846 | 230,400 |
| `.text` | 62.1 MB | 65.1 MB |
| Functions with the same bytes once displacements are masked | | about 69,700 |
| Functions paired by structure (`tools/structmap.py`) | | 111,204 (82,604 high confidence) |
| Code pins of `mod/` in `buildmap_xbox.h` (`buildmap.py --check`) | 821 | 760 placed and holding (258 the same bytes, 502 with the Xbox build's own), 61 absent by design, none differing; 1 unresolved (the game-thread dispatch frame call, known) |
| Raw byte checks outside the pin tables (`buildmap.py --check` names each with its file and line) | | 19 |
| Address literals of `mod/` the map leaves out | | 121 of 1,472 (code inlined there, places of one build only) |
| Start-up signatures (`discovery_signatures.h`) found once | 6 | 6 (3 with their own bytes) |

The code generation differs, not only the layout: the same function (WorldNode's orientation matrix) takes its node in
`rdx` in one build and `rcx` in the other, prologues save other registers, small functions are inlined in one and
called in the other, so no byte check of the Steam build's patch sites can carry over by bytes alone.

`tools/structmap.py` matches the two compiles by structure and writes the map. Anchors: the byte pairs of
`buildmap.py`, the Decima RTTI of both (constructors, destructors, script methods, message handlers, vtables, the
exported functions by their name strings, through a one-jump thunk where one build has it or with a callee inlined), strings referenced once in
each, imports, the same code (displacements masked) found once elsewhere, and a few pairs read by hand
(`structmap_xbox_hints.json`, each with its reason). From there it propagates: two paired functions' calls and
references aligned in order, an unpaired stretch between two agreeing neighbours paired position by position (or one
unpaired call each side when inlining changed the count), single unpaired callers, vtable slots; then similarity
(calls, callers, data, constants, member displacements, size) and, for the functions the mod names, a wider search
scored half by similarity and half by instruction alignment. A pair two candidates claim is left out. Inside each pinned
function it aligns the instructions by shape (registers and frame slots may differ; displacements, immediates and
targets through the map may not) and places every pin with a verdict: `same`, `regs`, `entry` (a function's first
bytes, its prologue compiled otherwise), `partial`, `differs` or `unplaced`. The header (`buildmap_xbox.h`) holds the
PE headers, every function start the mod names and their callees, the aligned instructions of every pinned function,
the data and vtables the mod names, and a build-side order (`Map.byBuild`) because the two sides are not in the same
order. Its identity is the code hash (`codehash.h`).

The mod checks each pin's bytes through the map as for Epic, so every pin that differs keeps its feature off with the
reason "differs from the pinned build", and every pin the map leaves out keeps it off with "has no place in this game
build". A pin that refuses turns only its feature off; the mod keeps running with the rest (`docs/design/feature-off.md`), and only
the core (the code hash, the start-up signatures, the game-thread dispatch) refuses the mod. The start-up signatures have an Xbox list of their own (the same names, references and order); the main-loop
dispatch (`game_thread.h` `XboxHost`) and its sites are the pinned ones through the map, each checked by
`image_test.cpp`. Porting a feature means reading its differing pins in the Xbox code and giving the mod the Xbox
bytes or offsets; the matcher's per-pin report lists them per source file.

Porting a pin has two halves, and each has one home:

- Its place is always the map's. A function the matcher left out is paired by hand in
  `tools/structmap_xbox_hints.json` (`pairs`, for `structmap.py match --hints`); a single instruction whose shape
  changed, or data no reference pairs, is a `site` there (`{pinned, build, size, why}`, for `structmap.py port
  --hints`), a run that wins over the aligner's. Each entry says what proves it, read in both builds.
- Its bytes: where the Xbox code at that place does the same thing in other bytes, the pin names them beside the
  pinned ones, `{"name",rva,{pinned bytes},{{"xbox",{Xbox bytes}}}}` (`codepins.h` `Pin::builds`). The mod compares
  the bytes of the build whose map has that name, as they are (no moved displacement is taken in them: a rel32 there is
  either written out or `-1`); the pinned build never reads them. `buildmap.py --check` and `structmap.py port` read
  them too (verdict `own`).

`mod/buildmap_xbox.h` is generated: `structmap.py match --resume <map> --hints tools/structmap_xbox_hints.json
--similar-rounds 0`, then `structmap.py port --map <that> --hints tools/structmap_xbox_hints.json --name xbox --title
"Xbox app's ds.exe (package 1.4.1961.0)" --signatures --header mod/buildmap_xbox.h`. Two branches that both add
hints merge the hints file and regenerate the header; the header is never merged by hand.

What the byte checks cannot see, and how it is checked instead:

- Data places carry no bytes to compare. Each is voted on by the paired functions that use it, and each vtable is checked
  slot by slot: its functions must be the pairs of the pinned table's. Two arrays used by the same functions tie in a vote;
  the order of use and the entry size in each one's destructor settle it (the MULE reinforcement lists were one apart).
- The same function can take its arguments otherwise: the mission record lookup takes the mission system there, not its
  record table (`buildsel.h` `missionRecordsThis`). A call is enabled only after its registers are compared in both builds.
- A return address maps back to a pinned address ambiguously: compare `address == base + RVA`, never `address - base`.
- Work the Xbox build has inlined has no function to call; the mod does the same work itself (`spawners_native.cpp`
  `collectionAdd`, `fightById`, `lodFinishXbox`; `hudrow.cpp` `row`).
- Places only the Xbox build has are written as `image::BuildOnly{"xbox",...}`; the checker reads them from the source.

Member offsets: of the 120 the mod uses that the RTTI describes, none differ; of the displacements in the aligned
instructions of the pinned functions (about 8,000), the few that differ are another base register (a sub-object
pointer) or alignment noise, but each feature's port has to confirm its own.

## Launcher

`install.h` knows a third store, `Store::Xbox`: a folder with `ds.exe` beside an `appxmanifest.xml` that names the
package `KOJIMAPRODUCTIONSCo.Ltd.DSDC`. A folder with only one of them, or another package's manifest, is not the Xbox
copy. The launcher finds the copy without the Xbox app's help: each fixed drive's `.GamingRoot` file (`RGBX`, a count,
then the UTF-16 folder names relative to the drive) lists the drive's Xbox app folders, and each `<folder>\*\Content`
that is the Xbox copy is offered after Steam's and Epic's.

Starting the copy (`launch_win.h`): the Xbox app starts its own copy, through the shell
(`shell:AppsFolder\KOJIMAPRODUCTIONSCo.Ltd.DSDC_98qq2hk7wynyj!SubmissionMaster`), which signs the player in and checks
the licence. Nothing the launcher puts in its environment reaches the game, so the proxy is told only by the start
ticket, which the launcher always writes to `%LOCALAPPDATA%\OpenStrand\launcher-session.ini`, where the proxy reads it
(also for a lab copy with its own data folder). The ticket names `Content\ds.exe`; the running game sees itself at its
package path, which the proxy reads as the install folder (below), so the two agree. The game folder itself is the
folder nothing may be written into (`protectedRoot`), and the copy counts as running when a `ds.exe` runs from it under
either name.

Setup and the launcher compare the package version with the one `coop-mod.json` lists for the Xbox build; another
version is refused with a message that names the supported one.

## Proxy

A packaged game runs from its package path, `C:\Program Files\WindowsApps\<package full name>`, a junction to the
install folder. Every file the game opens and every DLL it loads goes through that junction, and the proxy refuses any
path with a reparse point in it (`safe_tree`, `module_evidence`), so as it was the proxy would have refused the game's
own files. `package_win.h` asks Windows for the process's packages (`GetCurrentPackageInfo`: the game's own and the
frameworks it depends on, such as `Microsoft.VCLibs.140.00.UWPDesktop`). A package path that is a junction, in a folder
without reparse points, whose target has none either, becomes an alias: the proxy reads every path under it as the
same path under the install folder (`unalias`, `redirect.h`), before every rule and check, so the game folder has one
name. The package folders are admitted for modules (`module_policy.h` `packages`), with the same evidence as any other
module; the rest of WindowsApps is not. A process without a package (Steam, Epic, the lab) has no aliases and no
package folders, so nothing changes for it.

## Saves

The game keeps its saves with the Xbox app's cloud saves: it writes plain files to
`%LOCALAPPDATA%\Packages\KOJIMAPRODUCTIONSCo.Ltd.DSDC_98qq2hk7wynyj\SystemAppData\xgs\<user>_<title>\<container>\`
(`profile\profile.dat`, `autosave0`..., `manualsave3`...: the Steam folder's layout), and Gaming Services copies
them into the cloud store `...\SystemAppData\wgs` and up after the game ends (seen: `wgs` written 11 s after the game
was stopped). The save user string is `ms_<32 hex digits>`. If the game writes `xgs` with ordinary file calls, as
the layout suggests, the proxy's LocalAppData root moves those writes into the copy's data folder and nothing the
modded game saves reaches `xgs`, `wgs` or the cloud. The game asks the Gaming Runtime only for the folder (its
save-folder code checks the answer holds `SystemAppData` and offers the "saved data on the network is different"
choice); `profile.dat` and the save slots are then opened by name with `CreateFileW` and friends, which the proxy
hooks in every module's imports (also `DeleteFileW`, `MoveFileExW`, `CopyFileW`, the directory and attribute calls,
and the C runtime's `remove`). Seen live: the Xbox copy's saves land in the copy's data folder.

The launcher's save tools (Copy my saves, playthroughs, the host's story save, test saves) know this layout
(`launcher/saves.h` `Store::Xbox`). The account folder's name (`<16 hex digits>_<32 hex digits>`) does not give the save
user, so the launcher reads it from the folder's `profile.dat`; before the game's first start there is no account, and the
launcher says so. A save is signed for that user like a Steam or Epic one: the live runs load a Steam copy's saves this
way. The mod finds the story's save folder by the running build's store (`mod/story.h` `account`). A report from
the launcher hides the folder name and the save user. Not yet seen live: a join that takes the host's story save through
the launcher.

## Store-only parts

- Sign-in: the Xbox app signs the player in before the game starts (Gaming Services, outside the game); the Steam
  login ticket guard stands down for any mapped build, as for Epic.
- Sign-in to a group's server: the game's login task first asks Xbox Live for a token made for the sign-in address (its
  virtual function at +0x50). Xbox Live makes none for a private address, and the game then says "Offline Mode, error
  10000". The group's server needs none, as the launcher's address names the player, so while the game is pointed at a
  group's server that step is done without one (`online.cpp` `skipToken`). On a server without keys the launcher puts the player's
  own name in that address, as for the Epic copy (`launcher/core.h` `noSteam`). A player's Xbox Live token is never made for,
  or sent to, a group's server.
- Achievements: Xbox achievements are written by the game's own Xbox Live call (the TrophySystem worker's
  `XblAchievementsUpdateAchievementForTitleIdAsync`), which reaches Xbox Live by name (Network, below). The mod's
  achievement rule (allowed in co-op, held in Strandbox and test copies) holds it at that call site
  (`xbl_achievements.h`; [achievements](../reference/features/achievements.md)): a held-back call never reaches the
  library and ends the worker's wait at once.

A packaged game also sees some System32 files bound by Windows to another package: in the Xbox app's game,
`System32\xgameruntime.dll` (the Gaming Runtime, which the game needs to start) opens as the same file name in
`WindowsApps\Microsoft.GamingServices_<version>_x64__8wekyb3d8bbwe`, so its final path differs from its name and the
proxy's evidence check refused it: the game ended a second after its start (live 2026-12-17). For a packaged game only,
that final path, the same file name directly in a Gaming Services package folder, without reparse points on its way,
now confirms the System32 file (`module_policy.h` `bound_system_module`); nothing else is read as bound.

Network: the Xbox app's game signs in to Xbox Live and reads its achievements through XCurl inside the game process.
By the owner's decision (2026-12-17) the Xbox executable (`store_of`, by its PE stamp) reaches any host name under
`xboxlive.com` and the addresses its resolver returned for them, as the Epic executable reaches its sign-in host. The
game's own online service stays refused.

## A player's Xbox copy today

Until its features are verified the Xbox copy is not offered:

- Setup lists no Xbox build, so it does not install into the Xbox folder (its message says the Xbox copy is not
  supported yet); the launcher refuses to start it with the same words (`builds.h` `XboxPackage` is empty).
- If the proxy is there anyway (put by hand) and a valid ticket names the Xbox `ds.exe`, the proxy now runs the mod for
  this build (`startup_policy.h` `unsupported_package` admits its stamp). Another package version is still a packaged
  executable the mod does not know, and the proxy stands down for it. Without a ticket it stands down as for any copy.

The live probe of 2026-12-17 (unit xb2) ended the Xbox game a second after its start: the proxy read the release
config for its log size before anything else and the parser's exception (the probe's own config lacked `session`)
escaped `install_redirect`, which ends a process without a word. The Xbox app then shows "The game has crashed.
Error code: (0x7d)": 0x7d is 125, the exit code the proxy ends a game with, so that dialog after a start with the
proxy points at the proxy's log. That read now keeps the default size; the config is
refused by `bootstrap_mod`, with its reason in the log, as for every copy.

## Where it stands

2026-12-19, live: a Steam copy as player 1 and the Xbox app's copy as player 2. These passed:

- the group: both in one world, names, cargo claims. Both reach the world, come online on the relay, show and label each
  other, and sign in to the shared world as two players; the cases the Steam player had claimed leave the Xbox player's
  load instead of doubling;
- the shared catcher fight, with the hand-over;
- story orders;
- MULE camps;
- BTs and timefall;
- the hand prompt (the keycap picture is ported);
- group travel;
- vehicles: the Steam player's truck shown and driven on the Xbox player's screen, with the Xbox player riding along;
- shared cargo: a case the Steam player put down is shown once to the Xbox player, who picks it up and carries it;
- building: what the Steam player and the server's other players build stands in the Xbox game and goes when it is
  removed; ziplines link in both games; and, with the Xbox copy as player 1, free building;
- parked vehicles: the Xbox player gets into the truck the Steam player left and drives it away;
- the title screen: both games wait there for the shared story together;
- with the Xbox copy as player 1, the strand server: other players' structures stand in its world, and its own are offered.

The creation callback guard, the achievements guard and the network policy are on. In these runs the Xbox account's real
saves stayed byte for byte as before. Alone, the Xbox copy ran at about 146 frames a second with the mod.

The first live building runs showed a fault of the port, since corrected: no structure was recognised on the Xbox copy,
because the two class pointers of a structure's record lie at another distance from each other there, for each class. The
first title screen run showed another: the menu's table of pages starts 16 bytes later on this build (`ui::pageTable`), so
every page was taken for the one two places on, and the mod never knew the title screen.

Not yet seen live: joining a shared story through the launcher with the host's save, the body guard, and achievements
reaching Xbox Live in co-op.

Still unseen: the body guard, the private-room exit command (ported in code, with game-free tests), and achievements
reaching Xbox Live in co-op.

Known limit: the lab command `finish N` is refused on this build, because the compiler folded the graph-event function
into its caller; `finish N+1000000000` works. Players are not affected.

Live checks are in [verification/tools.md](../verification/tools.md#xbox-app-copy).
