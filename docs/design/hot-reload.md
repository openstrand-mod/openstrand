# Hot reload of feature code

Design of reloading the mod's feature code inside a running game, so that a change to lab and
[Strandbox](../players/strandbox.md) code is tried in about 30 s instead of a game restart and a save load (about
5 min). Engineering reference for contributors working on the mod. Status: **In development** (2026-11-25): the
resident loader, its patch and hand-over tables and the reloadable lab-command layer are built and tested without the
game; nothing of it has run in a game. Lab builds only; the player build does not load a feature module. The
repository contains no game files.

- [Goal and limits](#goal-and-limits)
- [How the mod is loaded today](#how-the-mod-is-loaded-today)
- [The split](#the-split)
- [The module boundary](#the-module-boundary)
- [The reload protocol](#the-reload-protocol)
- [File names and the proxy](#file-names-and-the-proxy)
- [What survives a reload](#what-survives-a-reload)
- [Inventory of what the mod installs and owns](#inventory-of-what-the-mod-installs-and-owns)
- [What stays resident](#what-stays-resident)
- [Moving features into the module](#moving-features-into-the-module)
- [Tests](#tests)
- [Live check](#live-check)
- [Open questions](#open-questions)

## Goal and limits

Goal: edit feature code, build one small DLL, and have the running game use it within seconds, with the enemies,
bosses and timers the old code made still there.

Limits:

- Lab builds only: the module is loaded on the lab command `reload` (a `puppet.cargo` line, which needs
  `puppet_probe`). `COOP_RELEASE` builds compile the command out; the player proxy never trusts a feature module.
- Only code inside the feature module reloads. Everything else in `mod.dll` (every feature built so far) stays as it
  is until the game restarts. [Moving features into the module](#moving-features-into-the-module) is the plan for
  the Strandbox code.
- A change to `mod.dll`, the proxy, `mod.json` or the module ABI ([modfeat_abi.h](../../mod/modfeat_abi.h)) still
  needs a restart.

## How the mod is loaded today

1. The proxy (`avrt.dll` for players, `d3dcompiler_47.dll` in lab copies; [redirect/](../../redirect/README.md))
   is loaded by the game. On the first compiler call, outside the loader lock, it reads `mod.json` and loads
   `redirect-data/mod/mod.dll`, its one trusted module, patches the mod's import table (file, network and module
   policies) and calls `mod_init` ([architecture](../contributing/architecture.md)).
2. The game-thread hook belongs to the proxy: it wraps the main loop's message pump at reviewed call sites
   (`mod/game_thread.h`, `PinnedSites`) and calls `mod_game_thread_tick` (at most every 50 ms) and
   `mod_game_thread_frame` (every frame) on the game thread; `mod_pad` from the input thread. The mod checks the
   caller, thread, depth and stack before it runs (`dispatch::Gate`, `frameStack`).
3. Lab commands are one-line files `puppet.<name>` in the mod folder (`VERB ARGS STAMP`, the stamp is the run's
   `<pid>-<creation time>`). The tick takes one `puppet.cargo` line per tick (`Runtime::takeCommand`, the debug
   menu's inbox first) and offers it to a chain of parsers in `Runtime::tickOnce`.
4. Every feature lives in one `Runtime` object in `mod.cpp`, with its game patches in their own files.

An earlier test-only reload of the whole `mod.dll` exists in the proxy
([testing](../contributing/testing.md#hot-reload-test-only), `COOP_TEST_HOT_RELOAD`). It refuses `puppet_probe` and
`online_server`, because many of the mod's patches jump into `mod.dll` and are never removed
([inventory](#inventory-of-what-the-mod-installs-and-owns)). The lab commands need `puppet_probe`, so that path cannot
serve Strandbox work. This design keeps `mod.dll` loaded and reloads a second, smaller module beside it.

## The split

```text
 game ──main loop──> proxy (resident, never reloaded)
                       │ mod_game_thread_tick (game thread)
                       v
                     mod.dll (resident, never reloaded)
                       │  game-thread entry, command dispatch, every existing feature,
                       │  hotload::Host: loader, PatchTable, HandOver, reload Machine
                       │
                       │  modfeat_* C ABI (modfeat_abi.h)      host->log/post/read/write/
                       v                                       patch/unpatch/park/claim
                     modfeat-<stamp>-<n>.dll (reloadable)  ───────────────┘
                        the lab-command layer (`feat ...` verbs), later the Strandbox code
```

| Part | Owns | Reloaded |
|---|---|---|
| Proxy | Policies, the game-thread hook, loading `mod.dll` | Never |
| `mod.dll` (resident) | Command files and dispatch, every existing feature and its patches, the loader ([hotload_host.h](../../mod/hotload_host.h)) | Never |
| Feature module ([modfeat.cpp](../../mod/modfeat.cpp)) | Its own verbs and state; game patches only through the resident's patch table | On `reload` |

## The module boundary

The C ABI is [modfeat_abi.h](../../mod/modfeat_abi.h). A module exports six functions: `modfeat_describe` (name,
build, ABI number), `modfeat_attach(host)`, `modfeat_command("VERB ARGS")`, `modfeat_tick(now_ms)`,
`modfeat_quiesce()` and `modfeat_detach()`. The host table gives it `log`, `post` (a lab command for any command
file, stamped by the host), guarded `read` and `write` of game memory, `patch`/`unpatch` (through the resident's
patch table), `park`/`claim` (the hand-over) and `now_ms`.

Rules, checked where the loader can:

- Every call comes from the resident's tick on the game thread; never two at once, never from another thread.
- No threads, no window hooks, no exception handlers, no callbacks handed to the game except through `host->patch`.
- No exception crosses the boundary (every export catches everything); only C types cross it. Each DLL links its own
  static C++ runtime; both allocate from the process's `msvcrt.dll` heap.
- Nothing parked points into the module (no function pointers, no addresses of its statics or objects).
- A module that refuses `attach` or `detach` holds nothing it has not released or parked.

The resident offers every `puppet.cargo` line (stamp checked and removed) to the loaded module before its own
parsers; a line the module takes (returns 1 or -1) reaches no other handler. The module's verbs today all start with
`feat` (listed in [modfeat.cpp](../../mod/modfeat.cpp)): `feat ver`, `feat after`, `feat every`, `feat timers`,
`feat cancel`, `feat peek`, `feat patch`, `feat unpatch`.

## The reload protocol

`reload [NAME]` (`puppet.cargo`; NAME defaults to `modfeat.dll`, a plain file name in the mod folder) runs in the
command stage of the game-thread tick, between two module calls: the safe point. The order
([hotload.h](../../mod/hotload.h) `Machine::reload`):

1. **Stage** the candidate while the old module still runs: copy NAME to `modfeat-<stamp>-<n>.dll`, load it,
   resolve the six exports, check `modfeat_describe` (ABI number and struct size). A failure here leaves the old
   module running untouched.
2. **Quiesce**: the old module says it is at a safe point (`modfeat_quiesce`); otherwise the reload is refused as
   busy and the old one runs on.
3. **Detach**: the old module releases or parks everything (`modfeat_detach`). If it refuses, it runs on. From here
   it is never called again.
4. **Put patches back**: every patch the module made through the table is restored, newest first, each only where
   the game still has the module's bytes. A patch someone else overwrote since is left alone, and the reload stops in
   the Failed phase (below).
5. **Check references**: no patch still in the table may reach into the old image (an 8-byte address inside it, or
   an `E8`/`E9` rel32 target inside it). One that does stops the reload in the Failed phase.
6. **Unload** the old image and check that it left the process (`GetModuleHandleExW` by address finds nothing),
   then delete its staged copy.
7. **Attach** the candidate: it gets the host table and claims what it understands from the hand-over. If it
   refuses, its patches are put back, it is unloaded, and no module is loaded (the hand-over keeps the old one's
   entries for the next).
8. Delete staged copies that are no longer loaded (earlier generations, earlier processes).

| Result line (prefix `FEAT`) | Phase after | Old module |
|---|---|---|
| `loaded` / `reloaded generation N FILE (NAME build B) in T ms; ...` | Running | Gone (reloaded) |
| `reload failed: stage-failed`, `busy`, `detach-refused` | Running | Runs on |
| `reload failed: attach-failed`, `unload-pinned` | Empty | Gone (unload-pinned: still mapped, never called) |
| `reload failed: restore-conflict`, `still-referenced` | Failed | Stays loaded, never called again; a restart clears it |
| `reload failed: refused` | Unchanged | Asked from inside a module call, or Failed |

`featunload` runs steps 2 to 6 and 8. `featstatus` prints the phase, generation, module, patch count and hand-over
size. Empty is a safe state: the resident mod runs exactly as without a module.

## File names and the proxy

A loaded DLL is locked on Windows, so the loader never loads the file a build writes. It copies it to
`modfeat-<stamp>-<n>.dll` in the mod folder, where `<stamp>` is the process's run stamp (`<pid>-<16 hex digits>`)
and `<n>` counts loads in this process ([hotload_name.h](../../mod/hotload_name.h)). A build can overwrite
`modfeat.dll` at any time, or write a new name and ask `reload NAME`.

The proxy refuses unknown modules (strict policy ends the process). The lab proxy trusts exactly this process's
staged copies in its own mod folder ([redirect/feature_module.h](../../redirect/feature_module.h)): the same folder,
the staged name pattern, its own stamp. The player proxy (`COOP_PROXY_AVRT`) and release builds do not. The module's
imports are patched like those of `mod.dll`, so its file and network calls pass the same policies.

## What survives a reload

| State | Where it lives | Across a reload |
|---|---|---|
| Everything in `mod.dll` (spawn registry, bosses, every feature) | Resident | Untouched |
| Command files and the inbox | Resident | Untouched; a module's posted lines stay queued |
| Patch table | Resident | The module's patches are put back; the new module patches again in `attach` |
| Hand-over | Resident | Parked entries wait until a module claims them (kind and exact schema) |
| The module's own statics and heap objects | Module | Gone; only what it parked comes back |

A hand-over entry is `kind` (1 to 31 of `a-z0-9_`), `schema`, `key`, four 64-bit words and a text of at most 255
printable characters; at most 1024 entries. A module that changes what its words mean bumps the schema; the old
entries then stay for a module that knows them, and the loader logs them as `FEAT unclaimed ...` after each load.
Example: the module's timers park as kind `timer`, schema 1, key = timer id, words = due time, interval, posts left,
text = the command.

## Inventory of what the mod installs and owns

Read from the source on 2026-11-25, to decide what can move into a reloadable module. RVAs and lines are in the files
named. "Into the DLL" means the patched bytes jump to, call or point at code or data inside `mod.dll`.

### Code and byte patches

| Patch | Installed | Into the DLL | Undone |
|---|---|---|---|
| `online` gateway detours (two 12-byte jumps) and the auth data slot | Once, with `online_server` | Yes (code; heap buffer) | No |
| `repguard` handler jump and pad stub | Once, `body_rep_guard` | Yes | No |
| `reptrace` call redirects and a replaced function | Lab `reptrace 1` | Yes | No |
| `replayhooks` four call redirects | `group_replays` or lab `replaylog` | Yes | No |
| `hudmarkers` sort call redirect | Once in the world | Yes | No |
| `mapicons` two call redirects | `player_map`, map pins | Yes | No |
| `serverworld` gate, load and save redirects | Once, online setup | Yes | No |
| `weaponslots` allocator jump and overflow thunk | On demand (MULEs, busy spawn registry) | Yes (thunk outside the image calls into it) | At shutdown; thunk page kept |
| `whaleclamp` site and pad, thunk | A held whale | Yes (thunk) | At shutdown; thunk page kept |
| `moverclamp` three sites and pads, thunks, one catcher vtable slot | Held catchers or whale | Yes (thunks, vtable entry) | At shutdown; thunk page kept |
| `godmode` branch (`je` to `jmp`) | Lab `godmode`, trap option `mercy` | No | When it goes off; not at shutdown |
| `spawners` empty-path guard (call to a stub outside the image) | Lab `ghostkeep` | No | Never |
| `mulepool` MULE actor pool size | Start-up, before the managers exist | No | Cannot be |
| `received` answer offsets, `freebuild` rule bytes, `structure_social` history | Once, online setup | No | No |

### Callbacks, threads and memory the game holds

- Vectored exception handler (`guard_win.h`, the native body guard): installed once, never removed.
- Window message hooks (`chat`, `quickchat`, `spectate`): removed at shutdown, except the job board's and
  Strandbox's key capture while those pages are open.
- Threads: the network worker and self-tick thread, about 20 `std::async` jobs and about 20 helper objects with their
  own thread (server links, couriers, pollers). All joined at shutdown; none is a lab-feature thread.
- Memory inside the DLL image that the game points at: arena load slots (`arenaload.cpp`), a far fight's stand-in
  record (`spawners.cpp`), the dialogue answer object and its table (`dialog.cpp`), and function-local statics read
  by patched code (`hudmarkers`, `mapicons`, `serverworld`).
- Heap memory the game points at: the `life` trap option's unit-config copies (`Runtime::lifeConfigs`), the online
  auth buffer, streaming storage of `humanload` and `muleat` (never freed by design).

### Game objects the lab features own

| Owner (`Runtime`) | Finds the object by | Released by | Plain data |
|---|---|---|---|
| Spawn registry (`spawnreg`) | Group key, placement, state, member ids | `despawn`, owner release | Yes; its backends are closures over the runtime |
| Boss director (`bossapi`) | Boss key, kind, entity, route, state | `bossrelease`, catcher end and drop | Yes |
| Spawners (`spawners`: catchers, warriors, Higgs, far fights) | Actor ids, territories, engine references | The family's release and drop verbs | Mostly; the far stand-in record is in the DLL image |
| Arena loads (`arenaload`) | Manager, entry, territory, ids | `arenaunload` | No: the slots are in the DLL image |
| MULE and human loads (`muleat`, `humanload`) | Resources, units, actors, locators | Their release and drop verbs | Yes; their storage is heap kept for the process |
| BT areas (`btareas`) | Area, owned actors | `btrelease`, `btarea_drop` | Mostly; the rain owner key is an address in the runtime |
| Bodies (`others`, `double`, `puppet`) | Entity addresses | Body removal | Yes |
| Targeting (`multitarget`) | Entity snapshots | Nothing to release | Yes |

## What stays resident

Never reloadable, for as long as the process runs:

- The proxy and its game-thread hook, `mod_pad` and the command files' dispatch.
- Start-up patches that cannot be undone: the MULE actor pool size.
- Patches whose undo is unsafe while the game runs, or which hold memory the game keeps: the weapon-slot overflow
  allocator, the whale and mover clamps' thunks, the empty-path guard, the online gateway and its data slot, the
  server-world gates, the received/free-build/history byte patches, the HUD and map hooks, the replay hooks.
- The vectored exception handler and the window hooks.
- The loader itself, its patch table and its hand-over.

A feature that needs one of these calls it through the host table instead of owning it.

## Moving features into the module

In order; each step keeps the previous ones working and adds what the next needs. Each moved feature gets its
hand-over kinds and a test that reloads it with objects alive.

1. **Done (this design): the loader and the lab-command layer.** Patch table, hand-over, the reload machine, the
   versioned names, the lab proxy's trust, `reload`, `featunload`, `featstatus`, and the `feat` verbs.
2. **Read-only lab diagnostics**: `targetinfo`, the `aitarget` watch, `spawned` and `bosses` listings, `bossstate`,
   `unitcensus`. They only read game memory (`host->read`); moving them needs no hand-over. The resident keeps a
   fallback until the module handles the verb.
3. **Resident service table, version 2**: typed calls the module makes into the resident for the native actions the
   Strandbox code needs (spawn and release by family, the trap-option writers, ground height, the porter's pose), so
   the module decides and the resident acts. Plain C structs only; a new ABI number.
4. **Trap options** (`trapopts.h` interpretation, `leashGroups`, the boss option tick): the policy moves into the
   module, the writers stay resident behind step 3.
5. **Spawn registry front door** (`spawnreg`): the registry's groups park as kind `spawn_group` (key, family,
   placement, state, up to four member ids per entry, more entries per group when needed); its backends stay
   resident. A reload keeps every spawned enemy and boss.
6. **Catcher bosses** (`bossapi` director): boss records park as `boss`; the clamps stay resident. Redirectable
   detours replace re-patching: the resident allocates a thunk page outside any module image whose jump goes through
   a slot table; the module sets a slot to its handler in `attach`, and the resident sets it back to the game's
   original target before the module is detached. Game bytes then never point into a module.
7. **Memory the game holds**: arena slots, the far stand-in record and similar move from DLL statics to blocks the
   resident allocates and lends through the host table, so they survive any module.
8. **Multi-target targeting** (`multitarget` `aitarget`): its watch state parks as `aitarget`.

## Tests

Game-free, in `make -C mod hotload-test` (part of `make test`):

- [hotload_test.cpp](../../mod/hotload_test.cpp): the patch table (install with expected bytes, no overlap, restore
  only the module's own bytes, conflicts left alone), the reference scan, the hand-over (kinds, schemas, limits), the
  file names, and every path of the reload machine on a fake module backend. Eleven mutants, each killed.
- [hotload_host_test.cpp](../../mod/hotload_host_test.cpp): the resident host with the real loader and four test
  builds of the module (builds A and B, another ABI, one that refuses to attach): 22 loads and 20 reloads while a
  timer posts commands and the module has a jump into its own code patched into a buffer of the test process; the
  patch is put back before each unload, the old image is gone, the timer keeps its count, a refused build keeps the
  old module, a refused attach leaves the timer for the next module, `featunload` restores everything, and staged
  copies of earlier processes are swept (mutant `HOTLOAD_KEEP_STAGED`). It runs with `dlopen` on Linux and, when WSL
  can start Windows programs, as Windows DLLs through `LoadLibrary`/`FreeLibrary` (`make -C mod hotload-windows-test`).
- [redirect/feature_module_test.cpp](../../redirect/feature_module_test.cpp): the lab proxy trusts only this
  process's staged copies in its mod folder, and the player proxy none. Three mutants.

## Live check

Not run yet. In a lab copy with `puppet_probe` on, in the open world:

1. `reload` loads `modfeat.dll`: `FEAT loaded generation 1`. `feat ver` prints the build and the greeting.
2. Change the greeting in `modfeat.cpp`, build `modfeat.dll`, copy it into the mod folder under a new name, send
   `reload NAME`: `FEAT reloaded generation 2`; `feat ver` prints the new greeting.
3. `feat every 5 3 spawned` posts `spawned` three times, five seconds apart; reload in between: the posts continue.
4. Spawn and despawn through the resident (`spawn`, `despawn`) work before and after reloads.
5. Ten reloads in a row without a fault record; `featstatus` shows the last generation and no patches.

## Open questions

- Unknown: whether the game or a driver takes a reference on a module the mod loads (the unload check would then
  report `unload-pinned`).
- Unknown: whether the static MinGW runtime in a module registers anything process-wide at load (TLS callbacks); the
  Windows host test unloads the module 21 times and checks that the image left the process each time, without a
  game.
- Unknown: the reload's time on the game thread in a game copy (copy and load of a 2.8 MB DLL; about 100 ms each in
  the Windows host test over a network path).
