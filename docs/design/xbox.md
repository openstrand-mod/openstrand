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
case. The supported package is the map header's `XboxPackage` (`tools/buildmap.py --package`); `builds.h` names none
today (next section), so the launcher refuses the Xbox copy with a message that says so, and Setup lists no Xbox build.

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
| Functions the aligner pairs, byte-checked (`tools/buildmap.py`) | | 43,672 |
| Code pins of `mod/` placed by that map (`--check`) | 477 | 7 (1 differs, 470 unmapped) |
| Address literals of `mod/` the map leaves out | | 1,312 of 1,402 |
| Start-up signatures (`discovery_signatures.h`) found once | 6 | 3 |

The code generation differs, not only the layout: the same function (WorldNode's orientation matrix) stores through a
frame register in one build and through `rsp` in the other, so no byte check of the Steam build's patch sites holds.
The map is therefore not committed: with it the mod would name the build and then refuse at its start-up signatures.
What the Xbox build needs is its own port: functions matched by structure rather than by bytes, then each pin and
patch site checked by hand. Strings alone do not carry it: the 470 unplaced pins sit in 362 functions, of which 11
reference a string (5 of those match one Xbox function by their strings), so the matching has to come from the call
graph and vtable slots outward from what does match. Its message loop is an example: Steam's `PeekMessageA`
call returns to `0x1a19387`, the Xbox build's to `0x1a7a107`.

`tools/buildmap.py` gained what this needed and keeps it: an aligner that anchors on functions unique to both builds
(`matching_blocks`; SequenceMatcher on the whole lists did not finish in 30 minutes on these two), `--identity code`
and `--package`.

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
modded game saves reaches `xgs`, `wgs` or the cloud; that is not yet seen live (the mod does not run in this build). The launcher's save tools (Copy my saves,
backups, the shared story save) know Steam's and Epic's layouts only.

## Store-only parts

- Sign-in: the Xbox app signs the player in before the game starts (Gaming Services, outside the game); the Steam
  login ticket guard stands down for any mapped build, as for Epic.
- Network: the game reaches Xbox Live itself (its code holds `*.xboxlive.com` services: real-time activity, session
  directory, social), through `XCurl.dll` in the game folder. The proxy's network policy refuses those hosts as it
  refuses every host but the group's; whether the Xbox copy should reach them (as the Epic copy reaches its sign-in
  host) is the owner's decision.
- Achievements: Xbox achievements are written by the game's own Xbox Live calls, which the network policy refuses, so
  none unlock in a modded game while those hosts are refused. The mod's achievement rule (allowed in co-op, held in
  Strandbox and test copies) has no hook in this build yet.

## A player's Xbox copy today

While no map exists the Xbox copy must stay the plain game, never a game that ends:

- Setup lists no Xbox build, so it does not install into the Xbox folder (its message says the Xbox copy is not
  supported yet); the launcher refuses to start it with the same words.
- If the proxy is there anyway (put by hand) and a valid ticket names the Xbox `ds.exe`, the proxy stands down for a
  packaged executable that is neither the Steam nor the Epic build (`startup_policy.h` `unsupported_package`) and the
  plain game runs. Without a ticket it stands down as for any copy.

The live probe of 2026-12-17 (unit xb2) ended the Xbox game a second after its start: the proxy read the release
config for its log size before anything else and the parser's exception (the probe's own config lacked `session`)
escaped `install_redirect`, which ends a process without a word. The Xbox app then shows "The game has crashed.
Error code: (0x7d)": 0x7d is 125, the exit code the proxy ends a game with, so that dialog after a start with the
proxy points at the proxy's log. That read now keeps the default size; the config is
refused by `bootstrap_mod`, with its reason in the log, as for every copy.

## Where it stands

2026-12-17: the launcher finds the Xbox copy and starts it through the Xbox app; the proxy reads the package path as
the install folder and admits the package's own modules; the mod can name a build by its code. The build itself is
not supported: see The build. Seen live: the proxy beside the Xbox `ds.exe` with a valid ticket stands down and the
plain game reaches its title screen, its saves untouched. Not yet seen live: the package aliases and module rules in a
running game (they act once a map exists), group play, Xbox Live and achievements. Live checks are in [verification/tools.md](../verification/tools.md#xbox-app-copy).
