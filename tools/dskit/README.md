# dskit: two copies of the game on one PC

The live test kit of OpenStrand: scripts that make disposable copies of DEATH STRANDING DIRECTOR'S CUT (PC, Steam build
13300582) on one Windows PC, start two or three of them with the mod, drive them without touching the desktop, read what
the mod and the game did from logs and process memory, and judge it. For mod developers and contributors. It contains
no game files; every copy is made from your own installation. Most tests of the repository need no game and no
kit: see [docs/contributing/testing.md](../../docs/contributing/testing.md).

- [What the kit is](#what-the-kit-is)
- [Requirements](#requirements)
- [One-time setup](#one-time-setup)
- [Safety rules](#safety-rules)
- [The loop for one feature](#the-loop-for-one-feature)
- [Commands](#commands)
- [Driving a copy](#driving-a-copy)
- [Regressions (smokes)](#regressions-smokes)
- [Choosing the smokes for a change](#choosing-the-smokes-for-a-change)
- [Probes](#probes)
- [Warm sessions and hot reload](#warm-sessions-and-hot-reload)
- [Fast timers](#fast-timers)
- [Three copies (trio)](#three-copies-trio)
- [Story drivers](#story-drivers)
- [Reading state: readers and records](#reading-state-readers-and-records)
- [Character tour](#character-tour)
- [Reverse-engineering tools](#reverse-engineering-tools)
- [The one-scenario harness (live/)](#the-one-scenario-harness-live)
- [Game-free tests of the kit](#game-free-tests-of-the-kit)
- [Gotchas](#gotchas)
- [Topic pages](#topic-pages)

## Topic pages

| Page | Covers |
|---|---|
| [docs/group-smokes.md](docs/group-smokes.md) | What each group feature smoke asserts and how to run it; `bosses`, `mulesam`, `cutvote`, the case ledger smokes, the live-proof backlog |
| [docs/bts-carts.md](docs/bts-carts.md) | The one-copy spawner, job, vehicle and editor smokes; held arenas, warriors and Higgs in `bosses`; the weapon wheel and floating carriers |
| [docs/story.md](docs/story.md) | The story playthrough driver `storyplay.py`; the world cargo live session 1 (`worldcargo_live1.py`) |
| [docs/probes.md](docs/probes.md) | How a probe runs; `showcase`, `census`, the live matrix, the deploy guard; group play and server smokes; exact placement |
| [docs/warm-and-fast.md](docs/warm-and-fast.md) | Warm sessions, stages, warm probes, hot reload, fast timers, fast source verify |
| [docs/re-atlas.md](docs/re-atlas.md) | The static research tools on `ds.exe` |

## What the kit is

| Part | Where | What it does |
|---|---|---|
| Settings | `dsconfig.py`, `dskit.example.json` | Where the copies, Steam, Windows Python and the kit's state are: the one place paths come from |
| Entry point | `kit/dskit` | `dskit build`, `deploy`, `smoke`, `probe`, `warm`, `trio`, `prepush`, `status`; any other tool by name |
| Copy preparation | `prepare_instances.py`, `deploy_redirect.py`, `snapshot_saves.py`, `launch_instance.py`, `stop_instance.py` | Make a copy, put the lab proxy and the mod in it, start and stop it by identity, compare the real saves |
| One-copy driver | `kit/ds.py` | Launch, wait for a log line, read the log, take a picture, press keys, send mod commands, stop |
| Regressions | `kit/*_smoke.py` | One scenario each; a JSON report; exit 0 only on pass |
| Probes | `kit/probe_*.py`, `kit/probekit.py`, `kit/matrix.py` | Reads and first calls of a new feature, many checks in one launch |
| Sessions | `kit/warm.py`, `kit/trio.py`, `kit/reload.py` | Keep copies running between runs; three copies; swap the feature module in a running game |
| Readers | `kit/*_read.py`, `kit/memread.py` and others | Read a running game's memory: records, entities, progress, boss parts |
| RE tools | `kit/re/`, `kit/pe.py`, `kit/xref.c` | Static research on `ds.exe`: code database, reflection data |
| Harness | `live/` | One scenario with detectors for crash, hang, stall and error dialog |
| Tests | `tests/`, `kit/runtests.py` | Game-free tests of the kit itself |

Terms: the copies are `s0`, `s1` and `s2` (host first). The *lab proxy* is `d3dcompiler_47.dll` in a copy, see
[GLOSSARY.md](../../docs/GLOSSARY.md#lab-proxy) and [docs/reference/proxy.md](../../docs/reference/proxy.md). A *tag* names
one run; evidence goes to a folder named from the tag.

## Requirements

| Requirement | Detail |
|---|---|
| Windows PC | The game installed through Steam, owned, build 13300582, with space for one full copy of the game folder per copy (the large archives are hard-linked, the executable and DLLs are copied) |
| WSL | Python 3, and the repository's build toolchain for the mod, the proxy and the server: see [Building from source](../../README.md#building-from-source) and [Reproduce in the sandbox](../../docs/contributing/testing.md#reproduce-in-the-sandbox) |
| Native Windows Python | A `python.exe` (Python 3) for the readers that call Win32 directly; its path is the `windows_python` setting |
| Memory | Enough RAM and GPU to run the game twice at once (three times for [trio](#three-copies-trio)) |
| Steam | Running and signed in with the account that owns the game |

The kit runs from WSL and reaches the Windows side through `/mnt/c`. Nothing in it needs the desktop: input reaches a
copy whether or not its window has the focus.

## One-time setup

1. **Settings file.** Copy `tools/dskit/dskit.example.json` to `~/.config/openstrand-dskit/dskit.json` (or point
   `DSKIT_CONFIG` at it) and change what differs on this PC. Every key is optional.

   | Key | Default | Meaning |
   |---|---|---|
   | `copies` | `C:\OpenStrandTest\deathstranding` | Windows folder holding the copies `s0`, `s1`, `s2` |
   | `run_root` | `run` beside `copies` | Windows folder for per-run files (pids, pictures, server folders) |
   | `steam_root` | `C:\Program Files (x86)\Steam` | Steam folder |
   | `steam_account` | empty | Digits of your Steam `userdata` folder; set it to include the game's Steam Cloud folder in the save snapshot |
   | `local_appdata` | asked from Windows once | `%LOCALAPPDATA%` |
   | `windows_python` | `C:\Python311\python.exe` | A native Windows Python |
   | `state` | `~/.local/state/openstrand-dskit` | Linux folder for baselines, evidence and locks |
   | `live_lock` | `live.lock` in `state` | The lock that allows one live run on the copies at a time |
   | `evidence` | `runs` in `state` | Each run's evidence (`<session>-live/`) and save baseline; a real folder, not a link |

   `python3 tools/dskit/dsconfig.py` prints what the kit resolved. `DSKIT_SESSION` names the evidence of a run
   (default `local`).
2. **The mod checkout.** The kit tests the checkout it lives in. `DS_MOD=/path/to/checkout` selects another one; the
   checkout is also the current directory's git root when you start `dskit` inside it.
3. **Link the entry point:** `ln -s "$PWD/tools/dskit/kit/dskit" ~/.local/bin/dskit`.
4. **Make the copies.** `prepare_instances.py --slot N --dry-run` plans copy `sN` without running any program and
   prints the commands to review; run them on Windows, then `--verify-plan` checks the result against the plan.
   `prepare_instances.py --verify COPY --peer-instance OTHER` checks a copy later. A copy holds private copies of
   the executable and DLLs and hard links to the large archives; a game write through a link would change the real
   installation, so every run verifies the links, sizes and hashes again. `identify_build.py` confirms the Steam build
   against the pinned one in `profile.json`; a different build needs re-pinning, never an automatic pin.
5. **Network policy and firewall.** The lab proxy's network policy allows connections to loopback and to the peers in
   each copy's configuration, nothing else. `firewall_block.py install` adds a Windows Firewall outbound
   rule for the copies' `ds.exe` (one elevation prompt); `firewall_block.py check` and `control` run the fixture that
   shows the rule, not the proxy, refuses an outside connection.
6. **Save baselines from your own saves.** A baseline is a folder `<state>/save-baselines/NAME/` of checkpoint folders
   (`autosaveN`, `manualsaveN`, `quicksaveN`). The smokes name the baselines they expect: `ep1` (a new game's start,
   one per copy as `sN-ep1-DATE`) and `ep3-28h` (a save in Episode 3). Make them by copying checkpoint folders from your own
   save folder and re-signing them for the copy's account id: `dsresign.py resign IN OUT USER_ID`; `dsresign.py
   check FILE` says whether the game will take a file. `dskit trio snapshot NAME` makes a baseline from a running
   copy. `dskit savebase.py SLOT NAME` puts a baseline into a copy; `dskit savebase.py status` lists them.
7. **Check.** `dskit init` writes the save baseline of the real folders and prints the copies' state; `dskit status`
   shows running games, the lock, and the hashes deployed against the hashes built.

## Safety rules

- The real installation is never a test copy. Only a copy's `ds.exe` blocks a deploy; the real game may run beside the
  kit. The real installation may carry OpenStrand's player proxy (`avrt.dll` and its receipt); every other new file
  there stops the checks.
- Saves are redirected into each copy. The lab proxy maps every save, settings and profile path of the real folders to
  the copy's `redirect-data`; writes outside the copy are refused. `dskit init` snapshots the real folders and every
  run compares them after it stops: a change is reported as a warning in the report.
- Modded copies stay off the publisher's online service. The network policy and the firewall rule above keep them to
  loopback and the listed peers. The mod's own servers (`openstrand-server`) run on loopback.
- A copy starts only through `launch_instance.py` (suspended, with a private `steam_appid.txt`), and stops only by
  recorded process id, creation time and image: no kill by process name.
- No game files or saves go into the repository. Evidence folders can hold account names and tickets: do not publish them.

## The loop for one feature

1. Write the game-free test and the code in the checkout; `make test` stays green (mutants included).
2. `dskit deploy TAG` builds the Windows binaries and puts `mod.dll` into the stopped copies. When the built proxy
   differs from the deployed one (any change under `redirect/`, or to `mod/config.*`, which the proxy embeds) it deploys
   the proxy too and reruns the probes of each copy. The build (`make -j3 all`; `DSKIT_BUILD_JOBS` changes the 3) runs
   before the live lock is taken and is skipped when the sources and built binaries match the last successful build
   (`DSKIT_REBUILD=1` builds anyway). The last line prints the hashes and the seconds of build, proxy and mod copy.
3. Start two copies in group play and drive them (see [Driving a copy](#driving-a-copy)): `dskit warm up TAG [--config JSON]`
   (a server and both copies, kept running), `dskit ds SLOT TAG log 200`, `dskit ds SLOT TAG shot NAME`,
   `dskit ds SLOT TAG pad 'tap E'`, `dskit ds SLOT TAG cmd FILE VERB..`, then `dskit warm down`. The two-player link and its
   `start2`/`stop2` scripts were retired with it; other Sams beside one porter are the mod's lab crowd (`ds.py SLOT TAG crowd N`,
   `probekit.crowd(N)`, `LABCMD_CROWD`: `puppet.double crowd N`, bodies in rings 2 m apart, no server).
4. Read the state: the mod log (`ds.py log`), the presence log, the readers of [Reading state](#reading-state-readers-and-records).
5. Add the feature to a regression: a new `*_smoke.py` (or a check in an existing one) that reads state from the
   processes or the mod log, registered in the `SMOKE` table of `kit/dskit`.
6. `dskit prepush TAG` runs `make test-par` (skipped when this tree already passed), deploys and runs the default regressions. Publish only on `prepush: PASS`.

A tag names one run and is used once: a launch, a smoke or a probe refuses a tag whose evidence exists (exit 2).
Evidence goes to `<state>/runs/<session>-live/`, the real-save snapshot to `<state>/runs/<session>-save-before.json`.

## Commands

`dskit` takes the checkout from `DS_MOD`, else from the current directory.

| Command | Does |
|---|---|
| `dskit init` | Evidence folder, real-save snapshot, state of copies, baselines and deployment |
| `dskit status` | Running copies, the lock holder, warm session, baselines, deployed against built hashes |
| `dskit build` | The Windows binaries of the checkout (`make all`) |
| `dskit deploy TAG` | Build, then `mod.dll` (and the proxy when it differs) into the stopped copies |
| `dskit smoke NAME TAG` | One regression; report in `<evidence>/smoke-TAG-NAME.json`, exit 0 only on pass |
| `dskit smoke NAME TAG --dry` | The plan of a group feature smoke, without a game, a lock or Windows (also `--help`, `--plan`) |
| `dskit smoke NAME TAG --warm [--from STAGE] [--soft\|--strict]` | A group smoke on a warm session |
| `dskit prepush TAG [NAME..]` | `make test-par` (skipped when this tree already passed), deploy, then the regressions (default: the list in [Regressions](#regressions-smokes) marked default) |
| `dskit repeat N TAG [NAME..]` | Every regression N times with what is deployed: pass counts show flaky checks |
| `dskit probe NAME TAG [--steps a,b] [--dry]` | A one-copy probe; `dskit probe NAME --list` lists its steps |
| `dskit probe NAME TAG --keep \| --warm [--reset 'LINE;..']` | Leave the copy running, or probe on the kept copy |
| `dskit warm up TAG [--for NAME,..] [--baseline ARGS] [--config-features K,..] [--config JSON] [--config-s0 JSON] [--config-s1 JSON] [--idle MIN]` | Two copies and a server left running |
| `dskit warm status \| relaunch [--for NAME,..] [--deploy TAG] \| down` | Inspect, restart from the save, or end a warm session |
| `dskit reload SLOT TAG [--no-build] [--timeout S]` | Swap the feature module into a running copy |
| `dskit trio deploy TAG \| up TAG [..] \| status \| down \| snapshot NAME [--slot N]` | Three copies in group play |
| `dskit backlog [--only REGEX] [--dry] TAG` | Every smoke and probe listed in `kit/backlog.json`, one unattended batch (`--dry` plans and times it) |
| `dskit select [--base REF] [--explain] [--no-reuse]` \| `dskit select check` | The smokes a change needs and the ones already passed on this build (no game, no session); the meta-check of the area map |
| `dskit TOOL ARG..` | Any tool of `kit/` by name: `ds`, `walkto.py`, `savebase.py`, `memread.py` ... |
| `--fast` (any command) | Test-only fast timers, see [Fast timers](#fast-timers) |

Live commands hold one lock (`live_lock`) for the whole machine: a second caller exits with 3 (BUSY) and prints the
holder. Nothing waits. A copy started by hand with `ds.py launch` does not take the lock: check `dskit status` first.

| Environment | Effect |
|---|---|
| `DS_MOD` | The checkout under test |
| `DSKIT_CONFIG`, `DSKIT_SESSION` | Settings file; name of the run's evidence |
| `DSKIT_BUILD_JOBS`, `DSKIT_REBUILD`, `DSKIT_NO_BUILD` | Compile jobs (3); build anyway; use the binaries as they are |
| `DSKIT_SMOKE_TIMEOUT`, `DSKIT_PROBE_TIMEOUT` | Seconds a smoke or probe may run (defaults: 1500; 2700 for group smokes and probes) |
| `DSKIT_PROBE_DEPLOY=refuse\|asis` | A probe refuses a stale copy, or runs what is deployed (default: deploy first) |
| `DSKIT_SOFT`, `DSKIT_WARM`, `DSKIT_FAST` | Soft requires; warm mode; fast timers |
| `DSKIT_ADD_CONFIG` | A JSON object of mod.json keys added to every copy at launch; a key the smoke wrote itself keeps its value (`kit/addconfig.py`) |
| `DSKIT_PLAYER` | `1`: every copy also gets what a player has switched on, as the launcher wrote it in the last `dskit smoke mainserver` (`kit/addconfig.py`): a smoke turns on what it is about, a player runs with everything |
| `DSKIT_SETTLE` | Seconds to wait for late writes before comparing real saves (0) |
| `DS_BACKGROUND_FPS` | Frame cap of a copy without the focus (`0` removes it) |
| `DS_AUDIO_RECORD` | `1`: a silenced copy keeps what it would have played as `audio.wav` (mono) next to the proxy's audit log |
| `DS_TEST_QUIET` | `1` (default): every copy starts with `COOP_MUTE_AUDIO=1` (its audio is flagged silent) and `COOP_EXIT_TRACE=1` (how it ends is written to the proxy's audit log as `EXIT_TRACE`, with the caller's stack); `0` leaves both off, for hearing a copy |

## Driving a copy

`kit/ds.py SLOT TAG VERB..` (`dskit ds ...`) drives one copy.

| Verb | Does |
|---|---|
| `launch`, `stop` | Start the copy under TAG; stop only the recorded process |
| `wait TEXT SECONDS` | Wait for a mod log line (`AUTO in game`: the world is loaded) |
| `log N` | The last N lines of the copy's mod log |
| `shot NAME` | A picture of the copy's window, also when it has no focus (`<evidence>/TAG-NAME.png`) |
| `pad LINE..` | Write a `pad.script`: `key W+SHIFT 1500`, `mouse 800 0 400`, `tap E`, `click L`, `wait 500`, `waitui STATE MS`, `key W 8000 until near X Y M`, `wait 15000 until still 800`, `until carried HASH N` (grammar in `mod/pad.h`) |
| `keys STEP..` | The older step syntax `tap:KEY[:ms] hold:KEY:ms wait:ms look:dx:dy click:L`, translated to a pad script |
| `cmd FILE VERB..` | One mod command file (for example `puppet.cargo`, `puppet.ride`); the answer lines are printed |
| `double crowd N`, `alive` | The lab's stand-in crowd of N more Sams around the porter; whether the process is alive |

Input needs no desktop. The proxy feeds scripted keyboard and mouse input to the game as raw input on its own game thread
(`redirect/virtual_kbm.h`), so two copies are driven at once and your keyboard and mouse are left alone. The selection
wheels read the pointer, not raw motion: while a script holds a key the proxy tells the game the pointer is in the middle
of the window, pushed the way the scripted mouse moves (`key 1 900 mouse -3000 -1700`, then the release). `DS_REAL_KEYS=1`
forces real `SendInput` (needs the focus; only for steps with no scripted form). The game's keys are in the copy's
`profile/bindings.cfg`; the keys left free for the mod include B, H, J, K, L, M, N, O, P, U, X and Y.

Other drivers:

| Tool | Does |
|---|---|
| `walkto.py SLOT TAG X Y [TOL] [FACE]` | Walk the porter to a game-axis point by feedback from the presence log |
| `totruck.sh`, `parts_off.sh`, `cargo_cmd.sh` | Scenario scripts for vehicles, body parts and cargo; each source `kitenv.sh` |
| `throttle.py`, `pausepid.py` | Give the focused copy the whole GPU; pause a process |
| `shot.py`, `pngcrop.py`, `montage.py`, `linediff.cpp`, `dark.py`, `region.py` | Window capture, crop, contact sheets, pixel difference, share of dark or white pixels in a picture area |
| `fg.py get\|set HWND` | The foreground window; hand the focus back |
| `avrt_check.sh TAG` | Switch one copy to the release proxy layout (`avrt.dll`), probe, launch, check the proxy log, switch back |
| `launcher_ui.py`, `launcherpair.py` | Drive the real launcher window by window messages, no focus |

## Regressions (smokes)

`dskit smoke NAME TAG` runs one regression and writes `<evidence>/smoke-TAG-NAME.json` with every check; exit 0 only when
all pass. The default of `dskit prepush` is `input online shared exchange ui group smooth launchergroup` (`dskit repeat` runs the same without `ui`). Smokes of group play use two copies, their own
loopback `openstrand-server` and a named baseline.

Group feature smokes also answer `dskit smoke NAME TAG --dry` (the config, the calls, the assertions and the ending as
JSON, nothing launched). Their default timeout is 45 minutes. What each asserts and how it runs:
[docs/group-smokes.md](docs/group-smokes.md). The one-copy smokes that spawn enemies, run jobs, drive vehicles and test the
editor: [docs/bts-carts.md](docs/bts-carts.md).

### Input, the checkout's own server and group play

| Smoke | Checks |
|---|---|
| `input` (default) | Scripted keyboard and mouse input without the window focus |
| `online` (default) | The game signs in to the checkout's own server on loopback |
| `shared` (default) | A structure another player built is shown in the game's own list |
| `exchange` (default) | A bridge built in one copy stands in the other |
| `extramod` | The player's extra modules file |
| `serverworld`, `livebuild`, `freebuild`, `levels`, `grouproads` | A world that is the server's; builds, free build, structure levels, roads paved together |
| `vehicles`, `garagenative`, `carts`, `tow`, `groupenemies`, `rain`, `groupbt`, `pings`, `signals`, `orders` | Vehicles, the game's own garage store/retrieve, carriers, MULEs, rain, BTs, pings and likes, signals, orders taken together |
| `group`, `broadcast`, `linked`, `fight`, `strand`, `collection`, `launchergroup` | Group play on the server's relay; broadcast mode; two linked servers; fights with visitors; the strand server; collections; the configuration the launcher writes for group play |
| `loadtest`, `bodyperf`, `bodies`, `reptrace`, `upgrade`, `replay` | Load with many stand-ins or structures; body cost; upgrade and boss replay probes |

### Group features

All use two copies, a loopback server with friends rules and baseline `ep3-28h` unless the docstring says otherwise.

| Smoke | Checks |
|---|---|
| `handover`, `groupload`, `groupcarry` | A carried case changes hands once; a case loaded onto another player's truck; carrying a downed player |
| `lockers`, `lostcargo`, `wasted`, `supply` (and the exploratory `lostsource`: which actions make the game itself report lost cargo) | Shared lockers, lost cargo, wasted cargo, materials and repairs reach both games once |
| `mappins`, `playermap`, `playerhud` | Map pins; other players on the map; far players as HUD markers |
| `parked`, `vehicles2`, `vehdrive`, `vehfollow` | A parked truck; a rider seated in and kept out of a vehicle (optional native Use Vehicle staging and the visitor-only `ride_camera`/`save_guard` acceptance); a truck and a bike from the debug menu; a real follower of a remote driver's vehicle |
| `held` | Receiver-only acceptance of held items on other bodies (`others_held_apply`): the sender draws the anti-BT handgun with the exact weapon-wheel pad, the receiver's HELD lines are the transport readback and `held_read.py` names the film prop on `MTP_R_Hand_a` near the verified hand helper; the apply-off copy draws nothing, cleanup removes the prop, and a tool with no film prop is reported, never substituted |
| `looks` | Two copies wearing distinct equipped cap/glasses colours (`others_looks`, E1) apply distinct, persistent receiver head-item values without memory mutation; missing or identical setups skip cleanly |
| `bodyrecover` | Another player's body that fails to be placed or made comes back by itself (`puppet.double failplace N` / `failcreate N` on s0): the status (`others.shown`, `troubled`) and the body entity read from memory say it is gone and back, the log says each once with the 5 s wait, and a pause menu of 14 s does not run the wait; `BODYRECOVER_LONG=1` adds the 30 s second wait. A cold run |
| `gazerhp` | A gazer hurt in one game (`gazerhp hurt 30`) loses the same share in the other game, read with `gazerhp read` by gazer key in both: the value follows within 6 s, never rises, is not counted twice with `group_gazer_authority` (both restarted with it), and stays with `group_gazer_health` false in s1 (control). A cold run |
| `ownlook` | A joiner keeps their own look (`keep_own_look`, `look_player`, `look_from_other`): s1 starts three times (own save, from another player's save with a remembered look that differs, `keep_own_look` off), the inventory's outfit bytes and cosmetic worn flags read with `looks_read.py accessories` and compared with the file and the save's look; a picture before and after is compared softly. A cold run |
| `smooth` | Players drawn as other characters move in every frame: both copies run in circles (Fragile and Deadman, with cargo) while the places of the own character, the other player's, their backpacks and their cases are read from memory thousands of times a second. Each must move in at least 90 % of the frames, the own one at most 2.5 frames behind Sam, and Sam's own backpack must be hidden again in every frame. A copy under 40 frames a second fails as `too slow to tell`: the mod's tick alone (about 20 a second) looks smooth there. In the default `dskit prepush` list. |
| `gearlooks` | Two-copy native gear appearance acceptance (`others_gearlooks`, E7): apply off by default runs a bounded passive inventory/reference comparison of worn gear ArtParts variations, receiver `resourcesOf` pools, live shader variables and BB inside vs bottom light tables (`looks_read.py gearlooks`/`bbwatch`); opt-in `GEARLOOKS_APPLY=1` verifies receiver ArtParts variations and internal `LightColor`/`LightIntensity` (keeping `BottomLight*` untouched) and names exact missing inputs or baselines if a physical stress change cannot be verified |
| `orderhide` | Two games with the validated standard order `0x372d7` under way: the leader hides and shows it through the native `SetShown` setter, the visitor's follow calls the same setter and the hidden bit is read back in both processes; the server hands the change only to the other game, a bad orderhide is refused, and an absent order or setter is a read-only capture and a skip |
| `ordertimers` | Two games in the same timed order: both mission event timers, the follower set to the leader through its `SetCurTime`, the server's admission, 1 s tolerance and no premature end; an unavailable timed baseline or a timer whose native countdown never started is a read-only census and a skip. `ORDERTIMERS_START=native` opts into a guarded native terminal acceptance of the exact Order 38 at Lake Knot City on ep3-28h: the delivery point and its approach side come from the game's own data, a bounded observed walk-in search records every stance it tried, a monotonic scan detects the order list's wrap, pages the Mission page's tabs and scans each list once, and names a missing order instead of scrolling to a timeout. `ORDERTIMERS_START_TIMER=lab` opts into the lab-only `timerstart` verb: when both copies hold the timer at StandBy, it calls the timer's own Start virtual (the entry `StartMissionEventTimer` uses) on s0, then s1, and the report says `native_trigger: false` so the run proves the sync, not the native trigger |
| `rescue`, `pullfree`, `deathphoto`, `spectate` | Transfusion; capture struggle assist; Photo Mode with bodies; watching another player |
| `signs`, `zipline`, `gestures`, `buildsocial` | Served signs; ziplines linking both ways; gestures; builder names and likes |
| `together`, `grouptogether`, `groupscan`, `groupfootpaths`, `groupvoidouts` | Route challenge together; deliveries together; scans; footpaths; void-outs |
| `contracts`, `groupextras`, `travel`, `serverrules`, `dashboard`, `bugmarks`, `playerkeys`, `playerstats`, `routepub`, `crowd` | Strand contracts; chat, colours and board; travel to a player; public rules; the live dashboard; F2 marks in diagnostics; player-key sign-in; statistics; published routes; stand-in crowds |
| `fights2`, `bosses`, `mulesam`, `spawnfar` | One catcher fight with hand-off; story bosses together; one authority MULE; a fight far from every BT area |
| `hostile`, `jobconvoy`, `convoytraps`, `jobs`, `strandbox`, `launcherjobs` | Hostile mode; a convoy job; its spawn traps; the mod's jobs; the editor; the launcher's Jobs tab |
| `cutvote`, `caseledger`, `storyledger`, `ledgerstorage`, `shelfmoves`, `ledgerplaces`, `ledgerdeath`, `voidoutcargo`, `handprompt` | Skipping a cutscene together; the case ledger on the ground, in storage, through the cargo menu's refused/allowed move, on a cart, in the private room, through a death; the native hand-over prompt |
| `cutvote`, `caseledger`, `storyledger`, `ledgerstorage`, `shelfmoves`, `ledgerplaces`, `ledgerdeath`, `mulesteal`, `handprompt` | Skipping a cutscene together; the case ledger on the ground, in storage, through the cargo menu's refused/allowed move, on a cart, in the private room, through a death, through a MULE's theft and delivery to its post; the native hand-over prompt |
| `cutvote`, `caseledger`, `storyledger`, `ledgerstorage`, `shelfmoves`, `ledgerplaces`, `ledgerdeath`, `joinercargo`, `handprompt` | Skipping a cutscene together; the case ledger on the ground, in storage, through the cargo menu's refused/allowed move, on a cart, in the private room, through a death; the native hand-over prompt |
| `deliver` | The terminal's delivery chain with no terminal: the ledger's arrived copies complete the order, the cargo is deleted, the six save-gate lists end below 1 and the real saves are unchanged |
| `settingmatch` | The group's difficulty match (read-only native read): different values warn both ways and relay each copy's fresh token-authenticated `setting` event; equal values relay the same with no warning; the difficulty and its whole source are unchanged and no refusal is logged; a bounded observe-only subtitle capture uses apply off and records the exact gap to native replay, or names the missing native cutscene/talk proof |
| `titleflow` | The shared-story title flow on the default config (`story_shared`, no `title_flow` key; owned keys server): both logs show `TITLEFLOW on:` and the gate installed, the host is leader and the guest sees the owner; the guest's pad Continue is refused while the host is on the title, then the host's own pad Continue (no lab verb) logs the release, the guest's synchronized load follows with the same nonce and both copies reach the world. `TITLEFLOW_LAUNCHER=1` runs that default scenario on the group the real launchers make (kit/keylessgroup.py): s0's launcher hosts (`--group-host --dev-host-server`: the launcher starts its DEFAULT server, Friends preset without player keys, naming the host's game by its Steam account with `--host-account`) and s1 joins it for the first time; checked before the games start: the server's command line and rules, both sign-ins, `story_shared` in both configs and the joiner's new shared playthrough; then the server's players and the host's leadership. `TITLEFLOW_RELEASE=lab-continue\|lab-any` keeps the lab-verb release. `TITLEFLOW_NEWGAME_TOGETHER=1`: the host's native New Game (staged panels, native Enter) holds the guest's Continue/Load (`synchronized New Game is active`, guest directive) until the guest walks its own native panels and starts its own New Game. `TITLEFLOW_OBSERVE=1` adds the title-instance observation; `TITLEFLOW_NEWGAME=1` walks the game's New Game panels one input at a time (reading the screen/focus after each and failing closed on an unknown stage) to observe the native accept, input lock and world start (read-only, no automatic entry) |
| `ordergate` | The order gate on the C1 Port Knot order (native 120, display 14; default `ORDERGATE_MODE=lease`): the guest `pad.script` load refused on the title, one copy claims the shared order and the other follows, the stopped holder lease expires to the follower, and apply off shows the detours absent. `ORDERGATE_MODE=wide` reuses the `order16` recipe and follower staging on `story-25-order15-done` to check the followed-cutscene wide lock and native story-order suppression (`ORDERGATE_APPLY=on` vs `off`), or skips with guarded diagnostics naming the missing checkpoint state |

### The Epic Games Store copy in one copy's place

`epicgroup` joins an Epic copy to the Steam copy s0 through the launcher. To run another two-copy smoke with the Epic copy
in s0's or s1's place, set `DS_EPIC_SLOT=0` or `1` with epicgroup's three settings (`DS_EPIC_GAME`, `DS_EPIC_DATA`,
`DS_EPIC_START`; `kit/epiccopy.py`): `ds.py` starts it through `DS_EPIC_START` with a kit copy's isolation environment
and records its identity, so `alive`, `pad`, `cmd`, `wait` and `stop` work as for a kit copy; `savebase.py` gives its
account the baseline's checkpoints re-signed for its `epic_<id>` user; the smokes find its mod folder through
`epiccopy.folder()`, and it is not source-verified (it is no kit copy). `dskit epiccopy.py init 0` once gives its
mod.json s0's kit settings. The memory readers `groupstate.py` (and `group_play_read.py`), `bt.py`, `world_records.py`
and `rope_line.py` add their Steam RVAs through the mod's build map on `DeathStranding.exe` (`kit/imagemap.py`), so
their reads are the same places in either build. Used so far with `pullfree` and `livebuild`
([design](../../docs/design/epic.md)).

### The Xbox app's copy in one copy's place

`DS_XBOX_SLOT=0` or `1` with xboxgroup's two settings (`DS_XBOX_GAME`, `DS_XBOX_DATA`; `kit/xboxcopy.py`) puts the
Xbox app's copy in that copy's place the same way. The Xbox app starts its copy itself, so `ds.py launch` writes the
proxy's start ticket (a kit copy's isolation for the data folder, the release proxy's keys only) and starts the package
through the shell; `alive`, `cmd`, `wait` and `stop` work as for a kit copy, and `stop` also closes the Xbox app's
crash dialog and the launch helper of that start and compares the Xbox account's real saves (the package's
`SystemAppData` and the `GameSave` folders) with their hash at the launch. A ticket cannot switch on the proxy's
virtual pad, so the player proxy (`avrt.dll`) gives this copy none: `dskit xboxcopy.py init 0` gives its mod.json s0's
kit settings with `auto_continue` (it loads its save by itself) and no `virtual_pad`, and smokes drive it by lab lines.
For scripted input (`pad.script`: keys, mouse and gamepad, as in a kit copy) build the kit's test proxy with
`make -C redirect build/testpad-avrt.dll` (`avrt.dll` plus `-DCOOP_TEST_PAD`, which has a valid start ticket also set
`COOP_VIRTUAL_PAD`) and set `virtual_pad` in the copy's mod.json: `launch` then puts `testpad-avrt.dll` beside `ds.exe`
as its `avrt.dll` instead of the release one (the player proxy when the test proxy is not built or `virtual_pad` is
off). `testpad-avrt.dll` is for the kit only: it is not built by the release, never shipped, and never goes into a
player's game folder. The memory
readers move their RVAs through `mod/buildmap_xbox.h` on the package's `ds.exe` (`kit/imagemap.py`)
([design](../../docs/design/xbox.md)).

### One copy, reads before writes

| Smoke | Checks |
|---|---|
| `ui` (default) | In-game pages in group play; gauges and dialogue read from game memory |
| `debugmenu`, `spawnprobe`, `spawntest` | The in-game debug menu; what an open-world spawner finds; the mod's spawner commands |
| `obstacles` | The mod's `ray` and `spotcheck` lines at a real rock, and an obstacle-aware walk into it (`obstacle_walk.py`) |

## Choosing the smokes for a change

`dskit select` lists the fewest smokes that cover what a change touched, and leaves out a smoke that already passed on the
same build. It runs without a game, a lock or a session.

```sh
dskit select                      # the merge base with origin/main against the working tree and untracked files
dskit select --base v0.3.7 --explain   # why: each file's areas, each area's smoke and the next cheapest choices
dskit select --range A..B --no-reuse   # two revisions; ignore earlier passes
```

- **Areas.** `kit/smoke-areas.txt` maps files to areas and says which areas each smoke covers. The first plain glob a path
  matches gives its areas; a `~regex` line adds areas when a changed line matches (config keys name their feature). A
  smoke's own script (`kit/NAME_smoke.py`) touches the areas that smoke covers. Files in a `no-run` area (documents,
  game-free tests, tooling no smoke drives) need no live run; an `implicit` area is covered by any run; `select: probe`
  smokes are never chosen.
- **Cover.** Until every touched area is covered the cheapest smoke per newly covered area is taken (ties: the smoke that
  names fewer areas, then the name). A smoke costs the seconds of its newest report, else its `seconds:` in the map, else
  the backlog's default; a smoke whose script the change touched costs half. The output is one `dskit smoke` line per smoke.
- **Reuse.** Every `dskit smoke` run writes `smoke-TAG-NAME.stamp.json` beside its report: exit code, SHA-256 of the built
  `mod.dll`, `modfeat.dll`, proxy, server and swarm binaries, whether both copies held that `mod.dll`, the arguments, the
  spec, a digest of the smoke's script with every kit module it imports, and the names and values of environment variables
  those scripts read (the kit's own paths and `DSKIT_*` except `DSKIT_FAST` are left out). `select` looks in the configured
  evidence folder and lists a smoke as `reused` when its newest
  stamp passed with the same values as the build and scripts now (so run `dskit build` first). A run with other arguments,
  `--warm` included, never matches.
- **Check.** `dskit select check` fails when a SMOKE name has no `smoke` line (it names no coverage), a line names no SMOKE
  entry, a smoke's script is missing, an area no choosable smoke covers, or a tracked file matches no rule. Run it after
  adding a smoke or a source file. `tests/test_smokeselect.py` runs it against this checkout.

The design follows Stranded Together's `Select-Scenarios.ps1` and `test-areas.txt` (TrollTaylor/stranded-together@937adbe).

## Probes

A probe is not a regression: it automates the one-copy steps of a feature's live checklist, reads before anything
writes, each new native call once and alone, and records what the mod logged. `dskit probe NAME TAG` runs
`kit/probe_NAME.py` under the live lock; the probes are `ui labcmd showcase census matrix huntertar`. `--list` prints a probe's steps, `--dry` every `ds.py` call and the config without launching. Details, `showcase`,
`census` and the matrix grammar: [docs/probes.md](docs/probes.md).

- Report `<evidence>/probe-TAG-NAME.json`, written after every record, and `probe-TAG-NAME.log`. A record has `step`,
  `command`, the log `lines`, a `verdict` (`ok`, `unexpected`, `no line`, `skipped`), `native` and `faults`.
- A probe stops at the first fault record, `STALL` line, dead game or native call that did not answer `ok`. A read that
  shows something other than the checklist expects is `unexpected` and the run goes on: that line is the finding.
- The deploy guard (`deployguard.py`) compares the deployed `mod.dll` and proxy with the checkout's build and deploys first
  when they differ (`DSKIT_PROBE_DEPLOY`).
- `probe matrix TAG` runs every row of the matrix files in one launch and prints a table of PASS, FAIL, ERROR, SKIP and
  NOT RUN. A row is `{id, setup, wait_s, asserts: [{read, expect}], cleanup}`; before each row `mreset` returns every
  registry group and waits until the world is clean. The grammar and options (`MATRIX_ONLY`, `MATRIX_FILE`) are in
  `matrix.py` and `probe_matrix.py`.
- `probe labcmd` sends the `LABCMD` lines (`spawn mule 2 1160 300;sleep 20`) through the mod's lab commands;
  `probe showcase` places one scene of every boss and enemy kind with stand-ins around it; `probe census` reads the
  game's unit census at several stops with `spawners_read.py`.

## Warm sessions and hot reload

A cold run pays the launch, the load and the standard ending every time. A warm session keeps the copies running.

```sh
export BOSSES_REPLAY=287
dskit warm up w1 --for bosses            # a server and both copies, configured for the smoke
dskit smoke bosses b1 --warm             # attach, reset to the world, run the stages; no launch, no ending
dskit smoke bosses b2 --warm --from hits # only the stage that failed, the earlier stages' results kept
dskit warm relaunch --deploy d2          # fresh games from their save, same server, a new build
dskit warm down                          # the standard ending once; the lock is free again
```

- `warm up` takes the live lock and hands it to a holder process until `warm down`; any other live command is BUSY. After
  `--idle` minutes (30) without a run the holder ends the session. A warm run takes a use lock of its own.
- The mod reads `mod.json` once, at launch. A smoke that needs a key or value the session's games lack, another baseline,
  server arguments or rankings is refused before it touches anything; `warm relaunch --for NAME` keeps the server.
- Smokes built on `group_live.Live` have stages (`live.run_stages`), reported as `stages.NAME`; `--from STAGE` takes the
  earlier stages' values from the last report. A *soft require* records a failed non-essential check and goes on (default
  in a warm run; `--strict` turns it off), so one run finds every independent problem.
- Between runs `reset_to_world()` presses Esc out of menus and waits out loads and cutscenes. Positions, carried cargo,
  vehicles and a sitting porter stay as the last run left them: a smoke whose start needs a clean state declares its first
  stage `fresh`.
- `dskit probe NAME TAG --keep` leaves the copy running as a warm probe session and `--warm` probes on it (`labcmd` only).
  Each warm probe pays only its commands.

The session file, what leaks between smokes, the refusals and the timings: [docs/warm-and-fast.md](docs/warm-and-fast.md).

**Hot reload.** `dskit reload SLOT TAG` swaps the mod's reloadable feature module (`modfeat.dll`) into a copy that is
already running, in seconds ([design](../../docs/design/hot-reload.md)). It builds the module with a fresh build text
(skipped when sources and the last staged build match), copies it as `modfeat-BUILD.dll`, sends `reload` and waits for
`FEAT loaded|reloaded` in the mod log, then checks that the game is alive and wrote no new crash record. Exit 0 on pass,
1 on a failed reload or a dead game, 2 on usage or a copy that is not running. `--no-build` sends what is built. TAG is
the copy's launch tag (`dskit warm status` shows it). Only code in the feature module reloads; a change to `mod.dll`
needs a relaunch. The copy needs `puppet_probe`. Speed and the module's verbs:
[docs/warm-and-fast.md](docs/warm-and-fast.md#hot-reload-of-the-feature-module).

## Fast timers

`--fast` (or `DSKIT_FAST=1`) on `smoke`, `probe` and `warm up` runs the test-only fast timers of the mod and the server
([reference](../../docs/reference/fast-timers.md)): `"test_fast_timers": true` in the copies' `mod.json` and
`--test-fast-timers` on every `openstrand-server` the run starts. Polling waits end sooner; fixed sleeps stay.
`fast.py preflight` refuses a run when the checkout's config, built `mod.dll` or server, or the `mod.dll` deployed in the
copies does not know the switch. The report carries `fast_timers`. A smoke whose assertion depends on a real clock is
refused (`fast.CONFLICTS`; `DSKIT_FAST_FORCE=1` runs it anyway). Which waits get faster:
[docs/warm-and-fast.md](docs/warm-and-fast.md#fast-timers).

## Three copies (trio)

`dskit trio` drives `s0` (host), `s1` and `s2` in group play on one server with the broadcast relay, for whole-story play.

```sh
dskit trio deploy TAG                                  # mod.dll, and the proxy with fresh probes when it differs
dskit trio up TAG [--baseline NAME [--only SAVE] [--per-slot]] [--config JSON] [--server-args 'ARGS'] [--world FILE] [--keep-on-fail]
dskit trio status
dskit trio down
dskit trio snapshot NAME [--slot N] [--note TEXT]
```

- `up` takes the live lock and hands it to a holder until `down`. It restores the clean configs, puts the same baseline
  (default `ep3-28h`) on every copy, starts the server and three configs, launches the copies one after the other and waits
  until each shows the other two. A failed `up` ends what it started.
- `down` stops only the recorded games and the server, restores every config and baseline, verifies each copy against the
  other two and reads the crash records of every launch (`trio-TAG-down.json`).
- `snapshot` copies the `autosave`, `manualsave` and `quicksave` folders of a running copy into
  `<state>/save-baselines/story-NAME/` when the files did not change during the copy; a name is never overwritten.
- `snapshot --slot 0` of a running trio also keeps the server's `world.json` as `server-world.json`; `up --baseline` starts the
  server from it (`--world FILE` names another), so the group's shared state (the case ledger) survives. `--per-slot` gives
  copy N > 0 the baseline `NAME-sN` (the per-game snapshots).
- `TRIO_SLOTS=0,1` brings up two copies the same way.

## Story drivers

| Tool | Does |
|---|---|
| `storydrive.py SLOT TAG VERB` | Takes a running copy through the story from its own mod log: `skip`, `orders`, `goto`, `start`, `success`, `giveup`, `interact`, `watch`, `wait`, `step FILE` |
| `missions.py` | Orders with their state |
| `storyplay.py TAG VERB` | Drives a running trio through orders in all three games: terminals, pick-ups, hand-ins, recycling, fabricating, catchers ([docs/story.md](docs/story.md#story-playthrough-driver)) |
| `chartour.py TAG [--keys a,b] [--from KEY] [--dwell S] [--shots] [--front D[,SIDE]]` | The character tour of stage 6 ([docs/design/character-choice.md](../../docs/design/character-choice.md)): on a warm pair, spawns every body of `common/characters.cpp` in turn on slot 0 (`puppet.character`, needs `puppet_probe`), records spawn time, validation, joints, layout, handlers, physics, memory, latch ratio and poses, clears with `sam`, stops at the first dead game; JSON and markdown record in the notes folder |
| `charlook.py TAG KEY [--front D[,SIDE]] [--turn DEG] [--pose NAME=LINE;LINE..].. [--keep]` | One character body up close: forces KEY on slot 0, puts slot 1 in front of slot 0's camera, and per pose (a pad script run on slot 1) reads the body's joints with `charjoints.py` (native, read-only: each joint's model-space position and axes by name), photographs it (`charlook-KEY-POSE`) and records where the hands stand against the chest; back to Sam unless `--keep` |
| `walkin.py`, `gazerbody.py`, `camyaw.py` | On-foot walk into a circle, a gazer throw, the camera's heading; they import `storyplay.py` |

`storydrive.py` prints JSON per verb and exits 0 (done), 1 (failed or timed out), 2 (usage), 3 (the game crashed, exited
or shows an error dialog) or 4 (stuck on an unrecognised UI state). It never presses an unrecognised state; teach it one
with `--rules FILE` (`[{"match": "ui_result_menu_view", "pad": ["tap ENTER", "wait 1500"]}]`). Every wait runs the crash
oracle: `ds.py alive`, this process's own crash log (a `CRASH` line fails; `HANG` alone is reported), and an error dialog.
Nothing here completes an order by request except `start`, `success` and `giveup`, which send the mod's queued order
requests.

## Reading state: readers and records

The readers read a running copy's memory and print JSON or lines; they change nothing. The Windows ones run on the native
Windows Python in isolated mode (`$WINPY -I tool.py PID`): isolated mode leaves the script's folder off `sys.path`, so a
reader that imports a kit module puts its folder there itself. Most tools start with a usage line; a few small ones (`padmem.py`, `findval.py`, `strat.py`) only take `PID` and hex arguments. Offsets are for build
13300582 and documented in [mod/game_offsets.md](../../mod/game_offsets.md).

| Tool | Reads |
|---|---|
| `memread.py`, `modbase.py`, `strat.py`, `padmem.py`, `findval.py`, `findref.py`, `findpos.py`, `findx.py`, `findcargo.py`, `meshscan.py` | Raw memory, a module's base address, values, references, positions, cargo and meshes |
| `ent.py`, `actors.py`, `comps.py`, `compcmp.py`, `children.py`, `gear.py`, `joints.py`, `anim.py`, `parts.py`, `part20.py`, `partsx.py`, `facial.py`, `partnames.py`, `partmask.py`, `parthash.py` (with a file of part-name hashes you make from your own copy: `CRC32 name` per line) | The porter's entity, the actor manager, components, attached children, skeleton joints, animation controls, body parts |
| `records.py`, `recdump.py`, `conrec.py`, `contable.py`, `conwatch.py`, `world_records.py`, `zipline_records.py` | Construction records, structure tables, ziplines |
| `carrydump.py`, `cargo.py`, `cargomodel.py`, `stacks.py`, `listitems.py`, `lockers_read.py` | Carrier slots and cases, cargo stacks, item lists, shared lockers |
| `online.py`, `syncobj.py`, `infolog.py`, `ui_game.py`, `dialog.py`, `likes.py` | The online manager and its objects, the info log, gauges and dialogue, error dialogs, like counters |
| `shelfpreflight.py [--mod CHECKOUT] [--exe DS.EXE]` | The cargo menu's move preflight: the pinned RVAs and byte sequences of `shelfmove.*`, the lab verb, the ledger's shelf/post mapping and the verified pads, read from the sources and (with `--exe`) from a disposable copy's `ds.exe`; launches and writes nothing |
| `garage_accept.py --dry\|pins\|capture\|compare` | Native garage persistence, read-only: the parking manager `[image+0x7bf5798]` (status `+0xc0`, state `+0xc8`, lift actor `+0x460`, storing actor `+0x470`, each body `*(actor+0x68)-0x20`) and the vehicle census, with the exact vehicle compared by its nonzero GUID else its live GameActor id. `pins` checks `vehicleextra`'s garage pin bytes in a disposable copy's `ds.exe`; `capture PID BASE OUT.json` writes the state and census; `compare BEFORE.json AFTER.json [--expect same\|stored\|retrieved]` exits 0 pass, 1 different, 2 unknown. The terminal store/retrieve pad route is not established, so no native function is called and `--dry` says so |
| `garage_native.py --dry` | The bounded, cold, disposable native-garage store/retrieve recipe built on `garage_accept.py`: the ep3-28h garage truck, the confirmed Lake Knot terminal stance and the terminal `Garage` row, a required `Vehicle` sub-page identity, exact-row-only selection (no substring or fixed index), exact-dialog-only confirmation, and before/after exact receipts (`lift -> storing`, `storing -> lift`). Unpinned Vehicle labels are a bounded read-only discovery and a skip; residual or unknown garage state is never a pass. `--dry` prints the setup, guards, source pins and pure self-checks; it calls no game function and writes no memory |
| `garage_read.py PID [BASE]` | The native Windows Python half of the `garagenative` smoke: `garage_accept.win_reader`'s read-only parking-manager state and bounded vehicle census for a running copy, printed as one `garage-accept-1` JSON document. No game function is called |
| `garagenative_smoke.py` | The one-copy live entry point of `garage_native.py` (`dskit smoke garagenative TAG`, cold `ep3-28h`, no server): with no `GARAGE_NATIVE_STORE_LABEL` it reads the `Vehicle` rows, records them in `discovery.vehicle_rows` and ends as a documented skip; with the store and retrieve labels it stores then retrieves and passes only on both exact `garage_accept` receipts. It owns the launch, the config and the standard ending |
| `spawners_read.py`, `bossdata_read.py`, `bossprobe_read.py`, `group_features_read.py`, `group_play_read.py`, `vehicles2_read.py`, `vehfollow_read.py`, `ordertimers_read.py`, `orderhide_read.py`, `settingmatch_read.py` | Spawner classes and patrol paths, boss and catcher parts, group feature state, camera stacks, rider and vehicle poses, paired host/follower poses, mission event timers, order states and an order's unit/cargo rows |
| `bt.py PID [all]` | BT state: gazer and catcher managers, fight records (`all`: every live gazer, not the 8 near ones) |
| `progress_read.py PID`, `progress_read.py compare PID PID PID` | Every facility's connection level with its points, floor, cap and level cap, the porter's likes and grade totals, and the chiral crystals and other material crates carried; `compare` prints three copies side by side and ends with the differences. Pinned build only; its facility-material section (terminal carriers, slots 19..22) is best effort |
| `held_read.py PID props BODY` | The per-hand film props of another player's body (the E5 held items): every direct child whose resource path is `ds/entities/cinematics/`, with its hand from the mover's `MTP_*_Hand_*` helper, visibility, world position, distance from the body and local offset from the verified helper (read-only) |
| `looks_read.py PID porter`, `looks_read.py PID body ADDR`, `looks_read.py PID heads ADDR\|porter`, `looks_read.py PID bb [PORTER]`, `looks_read.py PID bbwatch SECONDS [PORTER]`, `looks_read.py PID snapshot [BODY]`, `looks_read.py PID gear [BODY\|porter]`, `looks_read.py PID gearlooks [BODY]`, `looks_read.py PID pose [BODY\|porter]`, `looks_read.py PID accessories` | The porter's outfit bytes, exos index and body variant; a body's suit-colour shader entry and variation components; a body's or local porter's depth-one head-item children with each component's resource name, cached or computed CRC32C tag, cap/glasses role, live `ArtPartsShaderVariableComponent` entries and applied `ArtPartsVariation` components; the BB's stress and the pod's light shader variables in both the porter's visual table (where the game's stress update writes `LightColor`/`LightIntensity`) and the pod's ArtParts (the mod's accessor), keeping the stress-driven inside light (`LightColor`/`LightIntensity`) apart from the static bottom light (`BottomLightColor`/`BottomLightIntensity`), with `bbwatch` sampling both while the stress changes; a single read-only combined `snapshot` for E1; and `gear`/`gearlooks` for E7 (every direct gear child's entity/mover class, helper, ordinal, worn index, pod flag, applied variations, `resourcesOf` held variation GUID ids, live shader variables and pod inside vs static bottom light candidates); `pose`: each helper piece's pose in the body's frame, its mover's local matrix and identity flag, and the second piece on a helper (the baby on `HLP_Bbp`) in the first one's frame, to set a copy against the porter's own piece whichever way the bodies face. `heads` computes the tag when the game's cache is still -1, so a fresh copy is not mistaken for a missing (or unrecognised) head item. The live recipe for other players' cap/glasses, and what the special outfit byte values mean, are in its docstring. `set` (lab only) writes the porter's bytes |
| `objectives.py PID [mission=0x7f] [fact=NAME ..]`, `rope_line.py PID ONLINE_ID DX DY DZ` | An order's objective state and facts; a climbing rope's line in a construction object (disposable copy only) |
| `dropcache.py DIR..` | Drops the host's cached pages of every file under DIR (Linux side; after a big read of game files) |
| `threads.py`, `stacks.py`, `hot.py`, `pausepid.py` | Hang diagnosis: every thread's RIP and stack, where the window thread spends its time |
| `enemypose.py` | Pose comparison of one enemy between two copies' mod logs (per joint angle at the best lag) |
| `dsresign.py` | Save encryption and user-id rewrite: `info`, `resign`, `check`, `repair`. A port of the format logic of an MIT-licensed save re-signer named in its docstring |
| `apd.py`, `chain.py` | Differing qwords of two art-part components; follow qword chains (`b+7bfecc0 *,38 *,80`) |
| `terminalgear.py`, `group_play_route.py` | Game-free helpers of two smokes: the gear rule of the terminal smoke; a small DSR1 route encoder |

## Character tour

`dskit chartour TAG [--keys a,b] [--from KEY] [--dwell S] [--poses-wait S] [--timeout S] [--shots] [--front D[,SIDE]] [--dry]` runs on a warm pair (`dskit warm up`;
TAG is the launch tag `dskit warm status` shows; the games need `puppet_probe` in the mod config). For each key of the character table
(Sam's row clears and is skipped) it writes `character all KEY` to `puppet.character` on slot 0, reads only the mod log lines after the
command, waits for the validation line (`--timeout`, default 90 s), the pose latch (`--dwell`, default 8 s) and the `CHARACTER poses:` line
(written every 30 s; `--poses-wait`, default 32 s, 0 skips it), takes a picture with `--shots`, clears with `sam`, waits for `removed` and asks
both games `alive`. It stops at the first dead game and names the key. After a crash, relaunch the pair and run again with the new TAG and
`--from KEY` (the key after the one that died, or the same key to try it once more): the rows of the earlier run stay in the record.
`--dry` prints the keys and asks no game. `--front D[,SIDE]` takes close-ups from the front instead (pictures `chartour-KEY-front`):
before each picture slot 1's porter is put D metres along slot 0's camera view (SIDE metres to its right) on slot 0's ground,
facing the camera (`puppet.ride place`; the camera from `camyaw.py`, the ground from slot 0's presence log), and the body is
given 3 s to follow; the record keeps where it was put (`placed`). Use it to look at a body's hands, face and name tag
(`partner_tag` on in the pair's config), for example `--front 3.5,0.8`.

The record is `<notes>-chartour-TAG.json` and `.md` beside the other live notes, rewritten after every key: key, label, spawned ms,
validation, joints, layout the same as Sam's (names match and layout `bc98a3ec`, `--sam-layout` to change), MsgModifyAnimatedPose handlers,
physics instances, memory delta, latch ratio, poses written and refused, with `others_gear` on in the pair the gear on the body
(stage 7: pieces made, pieces with no place, the largest `GEARFIT` distance of a copy from this porter's own piece), and a verdict: `ok`, `refused` (validation, load or latch failed),
`timeout` (no validation line) or `crash`. The game-free test is `tests/test_chartour.py` (fake logs).

## Reverse-engineering tools

All of them work on your own copy of `ds.exe`; no game data is stored in the repository. Build the data once per
pinned build.

| Tool | Does |
|---|---|
| `kit/re/codedb.py [IMAGE] [--db OUT]` | Builds a SQLite database of the executable: functions, calls, rip-relative references, strings, vtables, jump tables, memory operands (about 235 MB, 18 s) |
| `kit/re/rtti_dump.py` | Dumps the game's reflection data: all types with size, bases, members, enums, handlers, constructors, vtables |
| `kit/re/names.py` | Joins both: names for functions and vtables (run after `codedb.py` or `rtti_dump.py`) |
| `kit/re/code.py CMD` | Queries: `func`, `callers`, `callees`, `refs`, `str`, `vslot`, `vtable`, `disp`, `dis`, `vcall`, `jtab`, `path`, `imm`, `name`, `who`, `info` |
| `kit/re/re.py CMD` | Queries of the reflection data: `type`, `field-at`, `find`, `enum`, `derived`, `desc` |
| `kit/re/depth.py inventory \| score` | Every game address and member offset the mod and the kit hard-code, resolved through the databases and grouped by subsystem (`kit/re/subsystems.json`), with duplicates and a draft score table (touch, rediscovery, upcoming work, map state); static, a few seconds |
| `dis.sh START END`, `callers.py RVA..`, `xref.c`, `pe.py`, `vtname.py`, `otgc.py [PREFIX]` | Static helpers without the database: objdump of an RVA range, call sites, references, strings, class names, reflected classes |

The databases are written under `<state>`. Never put `kit/re` on `sys.path`: `re.py` would shadow the standard `re`.
`xref.c` reads the executable named by `DS_EXE`. Details of the code database, the reflection data, the names and the depth review:
[docs/re-atlas.md](docs/re-atlas.md).

## The one-scenario harness (live/)

`python3 tools/dskit/live/run.py SCENARIO --tag TAG` runs one scenario (`keys`, `idle`)
with one lifecycle: the save snapshot before the launch, launch and stop by identity, a snapshot after the stop and after
a settle wait, and `verify_sources` for every copy. Options: `--mod DLL`, `--proxy DLL`, `--slots 0,1`, `--watch-s N`,
`--env K=V`, `--steps FILE`, `--allow-focus`,
`--settle-s 30`.

- Output: `<evidence>/TAG/verdict.json`, the run files, the mod log, presence and pictures.
- Verdict: `{scenario, tag, pass, checks{}, crash, hang, stall, saves_unchanged, slots_verify, durations, artifacts[]}`.
  A run passes only when every check is true, every required check of the scenario exists, no detector fired and every
  copy verifies. Exit 0 on pass, 1 when it ran and failed, 2 when refused before the launch.
- Detectors run about every 2.5 s: the game's error dialog, a Not Responding window (two polls), the mod's `STALL` line,
  process exit. On any, the dialog text, module map, stacks and a picture are saved and the run ends normally.
- Keyboard steps need the copy's window in the foreground. A Windows Firewall prompt in the foreground gets its Cancel
  pressed (cancel blocks) and is recorded; any other foreground refuses the input. `focus` steps need `--allow-focus`.
- `--proxy` selects the layout from the DLL's name: `d3dcompiler_47.dll` (the lab proxy; renames the game's DLL) or
  `avrt.dll` (the release layout: the game's own DLL stays, beside a private `avrt.dll`).

## Game-free tests of the kit

```sh
python3 tools/dskit/kit/runtests.py
```

runs every `tests/test_*.py` of the kit in parallel worker processes, one per `TestCase` class, longest first, each with
its own `TMPDIR`; the tests use no real ports and no game. It prints failures with tracebacks, then the slowest tests, and
exits 1 on any failure.

| Option | Effect |
|---|---|
| `-j N` | Workers (default 6) |
| `-k PATTERN` | Only tests whose id contains the text or matches an fnmatch pattern |
| `--changed [REF]` | Only the tests the changed files can affect (against REF, default `main`); anything it cannot place runs everything |
| `--list` | The units with their last durations |

`--changed` maps `kit/X.py` to the tests that mention `X` or anything importing it; notes are ignored.

Shared pieces the tests keep in line:

- `kit/smokelib.py` is the one helper library of the smokes and probes: `ds = smokelib.ds_runner(lambda: tag)` (or `slot=0` for a
  one-copy smoke), `until = smokelib.until_every(2)` or the adaptive `smokelib.until`, `run = smokelib.run_reader(EV, lambda: tag)`,
  `log = smokelib.Logs(run)`, `win = smokelib.win`. `Logs` reads the mod log incrementally (a cursor over the appended bytes; a
  truncated or replaced log is read again whole), which matters for 25-36 MB logs over `/mnt/c`. `tests/test_smokelib.py` fails
  when a smoke defines its own `ds`, `until`, `log` or `win`, or repeats the `DS_EXTRA_ENV` line.
- `kit/modref.py`: the mod checkout the game-free tools and tests read: `$DS_MOD`, else the checkout the kit is in (`kitenv.W`).
  `backlog.py check`, `re/depth.py` and the tests that read `mod/config.cpp`, `mod/debugmenu.cpp` or `docs/status/features.toml` use it.
- `dllstore.py`: a deploy does not copy the replaced `mod.dll` or proxy next to the run's evidence. Each distinct DLL is stored once
  as `<state>/dll-store/<sha256[:16]>.dll` (`$DS_DLL_STORE` overrides) and the run folder keeps `<name>.dll.ref`
  (`{"sha256", "size", "store"}`); `dllstore.resolve(path)` returns the real file. `python3 tools/dskit/dllstore.py migrate
  [--apply] [--notes DIR]` folds old copies in (a manifest first, byte-identical files only).
- `kit/testskip.py MOD_CHECKOUT`: `dskit prepush` skips `make test-par` when every suite already has a recorded pass for the
  exact tree (`tools/test_cache.py plan`); it exits 1 when anything differs.

One module runs with `cd tools/dskit/tests && python3 -B -m unittest test_NAME`. The tests set their own settings: a
temporary `DSKIT_CONFIG` with a temporary state folder, never the one of this PC. Tests that need your baselines skip
when there are none (`DSKIT_SAVE_BASELINES` points at another folder).

## Gotchas

Technical facts about the game and the kit that cost a run each.

- A copy's clean `mod.json` is kept in `<state>/slot-config/sN-mod.json`. Every `dskit` run puts it back first when an
  earlier run left the copy's config changed; to change the clean config on purpose, edit that file.
- Never rebuild binaries while a regression runs: it launches what is on disk at that moment. A regression reads the
  kit's Python files when it starts each tool, so a kit edit mid-run takes effect mid-run.
- After a failed proxy probe a second `dskit deploy` prints "deployed" because the files are in place, but
  `.ds-probe.json` is stale and every launch fails with "matching successful probe required": compare its
  `proxy_sha256` with the deployed DLL. `dskit deploy | tail` hides a failed build; check that the "deployed mod" hash changed.
- A tag prefix must be unique in the `SMOKE` table; a hand-run tool needs a tag no prefix can make, or it reads an old
  run's log.
- `[WinError 31]` from the stop helper means the process already exited (a finished game's process object lives on while a
  handle is held); `stop` reports `already exited` and still checks saves and sources.
- A game that hangs: run with `COOP_CRASH_RECORD=2` (the kit's default) and read the newest `redirect-data/crash-*.log`.
- Walking runs write autosaves into the copy and move its start: `dskit savebase.py status`, and
  `dskit savebase.py s0 ep1` puts a baseline back (regressions do this themselves).
- A porter standing inside an enemy camp is attacked and wakes at the nearest knot: stand 60 m or more away. An idle
  porter sits down to rest after a few minutes; `tap C` stands them up, but a C for a standing porter crouches them.
- `openstrand-server` keeps one session per player: the game's own sign-in ends the session a smoke obtained for that
  account before launch. A smoke that calls the server as a game's player reads the current token from the server's
  `world.json`.
- Signed in is the login task's step 7 (`*(image+0x7c16740)`, step byte `+0x38`); the second copy's Steam ticket answer can
  knock the first copy's login task back to step 3 until the mod puts step 7 back, so the copies launch one after the
  other (`DSKIT_PARALLEL_LAUNCH=1` launches both at once for configurations where the games do not both sign in).
- Config strings are printable ASCII only. A new `CARGO` event type needs the core's `CargoTypeMax` raised, or the ordered
  cargo stream stalls. A change to a file in `mod/build_id.py`'s list changes the wire identity: run
  `python3 mod/build_id.py --write`, and use stand-ins (`coop-swarm.exe`) from the same build.
- A Windows executable started from a script keeps the caller's pipe open: start it with `setsid nohup ... < /dev/null`.
- A native reader started through `$WINPY` runs in isolated mode and does not see its own folder; stat-heavy tools are slow
  on the Windows drive from WSL (about 2 ms a file), so the kit reads one run's own log by name and not the newest of a folder.
- In shell, never `export A=x B=$A` on one line: `B` expands empty.
