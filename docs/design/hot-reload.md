# Hot reload of feature code

Design of reloading the mod's feature code inside a running game, so that a change to lab and
[Strandbox](../players/strandbox.md) code is tried in about 30 s instead of a game restart and a save load (about
5 min). Engineering reference for contributors working on the mod. Status: **Experimental** (2026-11-26): the
resident loader, its patch and hand-over tables, module ABI 3 with the resident's typed services, and the reloadable
module holding the lab-command layer, the spawn registry (with its trap-option parsing, lifetimes, waves and respawns),
the catcher bosses' Director, the boss options' policy and `unitcensus` are built; reloads have run in a game ([Verification](../VERIFICATION.md#hot-reload-of-feature-code-reload-the-feature-module-lab)). Lab
builds only; the player build does not load a feature module and runs the same registry and Director code linked into `mod.dll`.
The repository contains no game files.

- [Goal and limits](#goal-and-limits)
- [How the mod is loaded today](#how-the-mod-is-loaded-today)
- [The split](#the-split)
- [The module boundary](#the-module-boundary)
- [The reload protocol](#the-reload-protocol)
- [File names and the proxy](#file-names-and-the-proxy)
- [What survives a reload](#what-survives-a-reload)
- [What reloads today](#what-reloads-today)
- [The spawn registry across a reload](#the-spawn-registry-across-a-reload)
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
- Only code inside the feature module reloads. Everything else in `mod.dll` stays as it is until the game restarts:
  today the module holds the lab-command layer, the spawn registry, the catcher bosses' Director and the boss options'
  policy
  ([what reloads today](#what-reloads-today)); [moving features into the module](#moving-features-into-the-module) is
  the plan for the rest of the Strandbox code.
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

An earlier test-only reload of the whole `mod.dll` through the proxy refused `puppet_probe` and `online_server`, because
many of the mod's patches jump into `mod.dll` and are never removed ([inventory](#inventory-of-what-the-mod-installs-and-owns)).
The lab commands need `puppet_probe`, so that path could not serve Strandbox work; it was removed on 2026-12-07. This
design keeps `mod.dll` loaded and reloads a second, smaller module beside it.

## The split

```text
 game ──main loop──> proxy (resident, never reloaded)
                       │ mod_game_thread_tick (game thread)
                       v
                     mod.dll (resident, never reloaded)
                       │  game-thread entry, command dispatch, every existing feature,
                       │  hotload::Host: loader, PatchTable, HandOver, reload Machine
                       │
                       │  modfeat_* C ABI 3 (modfeat_abi.h)    host->log/post/read/write/patch/
                       v                                       unpatch/park/claim/park_data/claim_data,
                     modfeat-<stamp>-<n>.dll (reloadable)      services: world, spawners, weapon slots, boss Exec
                        the lab-command layer (`feat ...`), the spawn registry and the Director (lent), the boss
                        options' policy, unitcensus
```

| Part | Owns | Reloaded |
|---|---|---|
| Proxy | Policies, the game-thread hook, loading `mod.dll` | Never |
| `mod.dll` (resident) | Command files and dispatch, the families' spawners and every other feature with its patches, the loader ([hotload_host.h](../../mod/hotload_host.h)), its own copy of the registry ([spawnfront.h](../../mod/spawnfront.h)) | Never |
| Feature module ([modfeat.cpp](../../mod/modfeat.cpp)) | Its own verbs and state; the spawn registry while it is lent; game patches only through the resident's patch table | On `reload` |

## The module boundary

The C ABI is [modfeat_abi.h](../../mod/modfeat_abi.h), ABI number 2. A module exports seven functions:
`modfeat_describe` (name, build, ABI number), `modfeat_attach(host)`, `modfeat_command("VERB ARGS")`,
`modfeat_tick(now_ms)`, `modfeat_quiesce()`, `modfeat_detach()` and `modfeat_call(service, bytes)` (a service the module
offers the resident, such as `spawnreg.place` while it holds the registry). The host table gives it `log`, `post` (a
lab command for any command file, stamped by the host), guarded `read` and `write` of game memory, `patch`/`unpatch`
(through the resident's patch table), `park`/`claim` and `park_data`/`claim_data` (the hand-over), `now_ms`, and
`services`, the resident's typed service table (version 1):

| Service | What the resident does for the module |
|---|---|
| `world` | The world as the resident's own lab gate reads it: lab, game thread, settled, the porter and their place |
| `spawner_has`, `spawner` | One call of a family's spawner of the spawn registry (load, loaded, unload, place, alive, coming, release, refused) on a group in the registry's wire form ([spawnwire.h](../../mod/spawnwire.h)); a failure comes back as the spawner's text |
| `weapon_slots`, `slots_text` | The weapon-slot count and the census line about them |
| `boss` | One call of the Director's executor (`bossapi.h` Exec: arena load, loaded, unload, the keyed far fight, its entity, fighting, end, whale fix, hold and its check) during the Director step the resident asked of the module ([bossfront.h](../../mod/bossfront.h)) |

The module decides; the resident's guarded native code acts. A request or reply that does not read is refused, never
half-used.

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
| The spawn registry's groups, loads and holds | Lent to the module; parked as kind `spawnreg` (one data entry, [spawnwire.h](../../mod/spawnwire.h) schema 1) | Claimed by the next module; the groups' keys, members and the actors the spawners own never move |
| The catcher bosses' Director: its bosses, arena loads and holds | Lent to the module; parked as kind `bossapi` (one data entry, schema 1) | Claimed by the next module; the fights, their entities and the clamps never move |
| Everything else in `mod.dll` (every other feature) | Resident | Untouched |
| Command files and the inbox | Resident | Untouched; a module's posted lines stay queued |
| Patch table | Resident | The module's patches are put back; the new module patches again in `attach` |
| Hand-over | Resident | Parked entries wait until a module claims them (kind and exact schema) |
| The module's own statics and heap objects | Module | Gone; only what it parked comes back |

A hand-over entry is `kind` (1 to 31 of `a-z0-9_`), `schema`, `key`, four 64-bit words, a text of at most 255
printable characters and (ABI 2) data bytes of at most 16 MiB; at most 1024 entries and 64 MiB of data. A module that changes what its words mean bumps the schema; the old
entries then stay for a module that knows them, and the loader logs them as `FEAT unclaimed ...` after each load.
Example: the module's timers park as kind `timer`, schema 1, key = timer id, words = due time, interval, posts left,
text = the command.

## What reloads today

| Code in the module | Lab lines or callers | Stays resident |
|---|---|---|
| The lab-command layer ([modfeat.cpp](../../mod/modfeat.cpp)) | `feat ...` | The loader's `reload`, `featunload`, `featstatus` |
| The spawn registry ([spawnreg.cpp](../../mod/spawnreg.cpp)): placement checks, the trap options' checks (`trapopts.h` check and unbuilt), streaming and pools, pacing, lifetimes (`until.*`), respawns, waves, releases and their retries, Game Over and world changes, holds and preloads, the census, the timing lines | `spawn`, `spawned`, `despawn`, `spawnpreload`, `spawnmode`, `mreset`, a job's spawn traps; every tick's step | The families' spawners (bossapi's Director, humanload, muleat, btareas) and everything they own |
| The spawn line's parser (`spawnreg::parse` with the trap options' words, `trapopts.h`) | `spawn ... NAME=VALUE` | The same parser for jobs, the server and the launcher (`jobs.cpp`) |
| The boss options' policy ([trapwants.h](../../mod/trapwants.h)): which groups want weather off, mercy, no quad reinforcements | The boss option tick (`tickPlacedSpheres`) | The writes (scene fog, the eat branch, the quad parameter) |
| The catcher bosses' Director ([bossapi.cpp](../../mod/bossapi.cpp)): queueing, the arenas' pools and give-back, the whale order and fix, holds and their re-arming, releases, world changes, the census; and the registry's boss family ([bossplace.h](../../mod/bossplace.h): a group's trap options as the Director's placement) | `bossplace`, `bossrelease`, `bosses`, `spawn` of a boss kind; every tick's boss step | The Director's executor (arena loads, keyed far fights, ends and drops), the clamps, the traces and the boss option writes |
| `unitcensus` on the module's own reader ([unitcensus.cpp](../../mod/unitcensus.cpp)) | `unitcensus ...` | The resident's `unitcensus` (used when no module is loaded) |
| The area change ([areachange.h](../../mod/areachange.h)): the area manager read, the game's own `RequestAreaChange` asked on the game thread behind a gate, the loading screen's Accept pressed after its settle rule; the module's own pinned calls into the game (no resident service) | `areachange state\|go AREA\|accept\|stop` | Nothing (a running `go` is dropped with the module; the game's own change goes on) |
| Dev actions ([devact.h](../../mod/devact.h)): the game's own faint, Game Over and boots' life as pinned calls (each refuses unless a lab build, settled, on the game thread), a ground goto and a place by structure through `puppet.ride goto\|place` with a settle and fall watch | `devact state\|faint\|gameover\|boots\|goto\|place\|stop` | Nothing (a running goto or place is dropped; Sam stays where he is) |
| Actor census ([actorcensus.h](../../mod/actorcensus.h)): bots, carts, world cargo and enemies read from the actor and baggage managers, keyed without actor ids with a CRC per kind, for comparing the games of a trio | `actorcensus [kinds=N] [radius=M] [tag=T] [nolines]` | Nothing (read-only) |

Not moved yet, and why (the [order](#moving-features-into-the-module) continues with them):

- `bossstate`: `bossstate hit` writes, and the resident's tick samples the boss state for the status file.
- `mstate`, `mreset`'s reads: each row reads the actors the families' spawners own (`warriorMade`, `spawnMules`,
  `spawnMade`), resident objects with no typed read service yet. `mreset`'s release already goes through the module.
- `writewatch`: hardware debug registers on every game thread and their exception handler; a module may own neither
  (no threads, no exception handlers), so it stays resident for good.
- The walking kinds' movement and awareness (`leashGroups`: hold, route, follow, aware, speed, life): policy and game
  writes are still interleaved in one resident loop; the other families' option translation (soldiers, Higgs, MULEs,
  gazers) stays in the resident's spawners.

## The spawn registry across a reload

[spawnfront.h](../../mod/spawnfront.h): the resident keeps its `Registry` with the families' spawners and lends the
registry itself to the module.

- **Front door** (resident). Every place, release, step, preload, hold, census and spawn-line parse of the resident's
  glue goes through `Front`: to the module while it holds the registry (`modfeat_call("spawnreg.*")`), to the resident's
  own `Registry` otherwise. Each answer carries the registry's state; the resident's `Registry` is restored from it, so
  the resident's readers (jobs' trap states, trap steering, `mstate`, the boss option tick) read the same groups either
  way. A failed call is logged once (`SPAWNREG the feature module did not answer ...`) and refused; a spawner's
  exception comes back as the same exception (`SPAWNREG step unavailable: ...`).
- **Lend and take back** (hotload_host.h `beforeChange`/`afterChange`, around `reload` and `featunload`). Before the
  change the resident parks its state (kind `spawnreg`, schema 1) when it holds the registry; the new module claims it
  in `modfeat_attach` with the resident's spawners (`spawner_has`, `spawner`). After the change, a state nobody claimed
  (no module, a refused attach, another schema) is taken back and the resident runs the registry
  (`SPAWNREG the resident runs the spawn registry again`); a loaded module is lent it only when it answers
  `spawnreg.holds` (`SPAWNREG lent to the feature module (N live group(s))`).
- **Held** (module). The module's `Registry` calls the resident's spawners for every load, place, alive, coming,
  release and refused, and parks its state again in `modfeat_detach` (refusing to detach when the hand-over refuses).
- The groups' keys, members and the actors the spawners own never move: a reload calls no spawner, places nothing again
  and releases nothing. The wire form ([spawnwire.h](../../mod/spawnwire.h)) round-trips the state exactly; a change of
  its layout bumps the schema.

In the player and release builds there is no module: `Front` calls the resident's `Registry` directly, the same code.

The catcher bosses' Director goes the same way ([bossfront.h](../../mod/bossfront.h), kind `bossapi`): its front door
lends it with the registry, the module's Director step calls the resident's executor of that tick (`boss`), and the
resident's `Director` is restored from every answer for its readers (the clamps, the traces, the boss option tick,
`mstate`). A module holding both places the registry's boss groups on its own Director (bossplace.h, the same
translation of the trap options the resident uses), never through the resident, so a module call never makes another;
its registry answers carry the Director's state with them.

## Inventory of what the mod installs and owns

Read from the source on 2026-11-25, to decide what can move into a reloadable module. RVAs and lines are in the files
named. "Into the DLL" means the patched bytes jump to, call or point at code or data inside `mod.dll`.

### Code and byte patches

| Patch | Installed | Into the DLL | Undone |
|---|---|---|---|
| `online` gateway detours (two 12-byte jumps) and the auth data slot | Once, with `online_server` | Yes (code; heap buffer) | No |
| `repguard` handler jump and pad stub | Once, `body_rep_guard` | Yes | No |
| `answerguard` two slots of the online answer reader's handler table | Once at start-up, `answer_guard` | Yes | No |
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

## What stays resident

Never reloadable, for as long as the process runs:

- The proxy and its game-thread hook, `mod_pad` and the command files' dispatch.
- Start-up patches that cannot be undone: the MULE actor pool size.
- Patches whose undo is unsafe while the game runs, or which hold memory the game keeps: the weapon-slot overflow
  allocator, the whale and mover clamps' thunks, the empty-path guard, the online gateway and its data slot, the
  server-world gates, the received/free-build/history byte patches, the HUD and map hooks, the replay hooks.
- The vectored exception handler and the window hooks; the lab write watch (`writewatch`: debug registers on every
  game thread).
- The loader itself, its patch table and its hand-over.
- The families' spawners and the objects they own (step 5 lends the registry, not its spawners).

A feature that needs one of these calls it through the host table instead of owning it.

## Moving features into the module

In order; each step keeps the previous ones working and adds what the next needs. Each moved feature gets its
hand-over kinds and a test that reloads it with objects alive.

1. **Done: the loader and the lab-command layer.** Patch table, hand-over, the reload machine, the versioned names,
   the lab proxy's trust, `reload`, `featunload`, `featstatus`, and the `feat` verbs.
2. **In part (2026-11-25): read-only lab diagnostics.** `unitcensus` runs in the module on its own reader
   (`host->read`) with the resident's gate (`world`); `spawned` and `bosses` are the censuses of the lent registry and
   Director. The resident keeps its verbs for when no module is loaded. `bossstate` and `mstate` stay resident ([why](#what-reloads-today)).
3. **Done (2026-11-25): resident service table** (ABI 2, services version 1): `world`, the registry's spawners by
   family and op, weapon slots; data hand-over; `modfeat_call` for the module's services. Not yet: ground height, the
   trap-option writers.
4. **In part (2026-11-25): trap options.** The spawn line's trap-option words, the place checks (`check`, `unbuilt`),
   lifetimes, respawns and waves run in the module with the registry; the boss option tick's policy (weather, mercy,
   quad reinforcements: [trapwants.h](../../mod/trapwants.h)) is answered by the module, the writes stay resident. Not
   yet: `leashGroups` and the boss backend's option translation.
5. **Done (2026-11-25): the spawn registry** ([above](#the-spawn-registry-across-a-reload)). Its state parks whole as
   one data entry of kind `spawnreg` instead of one entry per group; its spawners stay resident. A reload keeps every
   spawned enemy and boss.
6. **In part (2026-11-25): catcher bosses.** The Director is lent like the registry (its state parked whole as kind
   `bossapi`, its `Exec` the resident's `boss` service); the registry's boss family and its option translation
   (bossplace.h) run in the module with it. The clamps stay resident. Not built: the redirectable detours below; no
   module code is reached from game bytes yet, so nothing needs them. Redirectable
   detours replace re-patching: the resident allocates a thunk page outside any module image whose jump goes through
   a slot table; the module sets a slot to its handler in `attach`, and the resident sets it back to the game's
   original target before the module is detached. Game bytes then never point into a module.
7. **Memory the game holds**: arena slots, the far stand-in record and similar move from DLL statics to blocks the
   resident allocates and lends through the host table, so they survive any module.

## Tests

Game-free, in `make -C mod hotload-test` and `make -C mod spawnfront-test` (both part of `make test`):

- [hotload_test.cpp](../../mod/hotload_test.cpp): the patch table (install with expected bytes, no overlap, restore
  only the module's own bytes, conflicts left alone), the reference scan, the hand-over (kinds, schemas, limits, data
  bytes and their bounds), the file names, and every path of the reload machine on a fake module backend. Twelve
  mutants, each killed.
- [hotload_host_test.cpp](../../mod/hotload_host_test.cpp): the resident host with the real loader and four test
  builds of the module (builds A and B, another ABI, one that refuses to attach): 22 loads and 20 reloads while a
  timer posts commands and the module has a jump into its own code patched into a buffer of the test process; the
  patch is put back before each unload, the old image is gone, the timer keeps its count, a refused build keeps the
  old module, a refused attach leaves the timer for the next module, `featunload` restores everything, and staged
  copies of earlier processes are swept (mutant `HOTLOAD_KEEP_STAGED`). It runs with `dlopen` on Linux and, when WSL
  can start Windows programs, as Windows DLLs through `LoadLibrary`/`FreeLibrary` (`make -C mod hotload-windows-test`).
- [hotload_spawn_test.cpp](../../mod/hotload_spawn_test.cpp): the spawn registry held by real module builds: a
  resident (the real host and loader, its own registry on fake spawners, the front door) places groups, lends the
  registry and the Director, and reloads the module 20 times while the groups (two titans on the Director among them)
  live, a patch jumps into the module, and groups are
  stepped, placed, listed and despawned through the module; then a module that refuses to attach (the resident takes the
  registry back) and an unload. Every reload leaves the registry's state byte for byte as it was and calls no spawner;
  every group is placed once and released once, each titan asked once and ended once. Linux and Windows DLLs like the
  host test. Mutants: the take-back hook skipped (`HOTLOAD_NO_TAKEBACK`), the resident's copies not refreshed
  (`SPAWNFRONT_STALE`, `BOSSFRONT_STALE`), nothing lent (`SPAWNFRONT_LEND_NOTHING`, `BOSSFRONT_LEND_NOTHING`), and
  module builds that do not park the registry (`MODFEAT_REGISTRY_NOT_PARKED`).
- [bossfront_test.cpp](../../mod/bossfront_test.cpp): the Director's wire form round-trips; a Director lent to a
  module reloaded every few steps behaves step for step like the resident's own through 260 steps (the same bosses,
  loads, executor calls and log through holds, whales, releases, an ended fight, a Game Over, an executor that throws
  and an unload in between); and a module holding the registry and the Director together, its boss groups on its own
  Director, behaves like the resident's pair. Mutants `BOSSFRONT_ASKED_LOST`, `BOSSFRONT_STALE`,
  `BOSSFRONT_LEND_NOTHING`, `BOSSPLACE_DIVE_IGNORED`.
- [spawnfront_test.cpp](../../mod/spawnfront_test.cpp): in one process, the wire form round-trips a registry exactly
  (and refuses cut or foreign bytes), and a registry lent to a module that is reloaded every few steps behaves step for
  step like the resident's own through 320 steps: the same keys, states, notes, census, spawner calls, boss-option
  policy and parse results through placing, streaming, lifetimes, respawns, waves, releases, a Game Over, spawn-mode
  holds, a spawner that throws and an unload in between. Mutants `SPAWNWIRE_TIMES_LOST`, `SPAWNFRONT_STALE`,
  `SPAWNFRONT_LEND_NOTHING`, `TRAPWANTS_ANY_STATE`.
- [redirect/feature_module_test.cpp](../../redirect/feature_module_test.cpp): the lab proxy trusts only this
  process's staged copies in its mod folder, and the player proxy none. Three mutants.

## Live check

Not run yet. In a lab copy with `puppet_probe` on, in the open world:

1. `reload` loads `modfeat.dll`: `FEAT loaded generation 1`. `feat ver` prints the build and the greeting.
2. Change the greeting in `modfeat.cpp`, build `modfeat.dll`, copy it into the mod folder under a new name, send
   `reload NAME`: `FEAT reloaded generation 2`; `feat ver` prints the new greeting.
3. `feat every 5 3 spawned` posts `spawned` three times, five seconds apart; reload in between: the posts continue.
4. Spawn groups before the first `reload` (the resident holds the registry), then `reload`: the log has
   `SPAWNREG lent to the feature module (N live group(s))` and `labfeat attached: ... the spawn registry with N
   group(s)`; `spawned` and `mstate` list the same keys and members after every reload.
5. Change a trap option's log text in the module's code (the lifetime line of `until.seconds` in `spawnreg.cpp`), build
   and reload; a group placed with `until.seconds=20` writes the new text when it is given back.
6. `despawn KEY` of a group placed before the reloads gives it back (`despawned in N ms`), its actors gone. A titan
   group placed before the reloads (`spawn titan 1 ...`) still fights after them (`bosses`: the same key, `fighting`,
   the same entity) and its despawn ends it (`BOSSAPI KEY titan despawned in N ms`).
7. Ten reloads in a row without a fault record; `featstatus` shows the last generation, no patches, an empty
   hand-over; `featunload` hands the registry back (`SPAWNREG the resident runs the spawn registry again`) with the
   same groups.

## Open questions

- Unknown: whether the game or a driver takes a reference on a module the mod loads (the unload check would then
  report `unload-pinned`).
- Unknown: whether the static MinGW runtime in a module registers anything process-wide at load (TLS callbacks); the
  Windows host test unloads the module 21 times and checks that the image left the process each time, without a
  game.
- Unknown: the reload's time on the game thread in a game copy (copy and load of a 3.8 MB DLL; about 100 ms each in
  the Windows host test over a network path).
- Unknown: the cost of the lent registry and Director in a game copy: every step and every call carries the whole
  state across the boundary (some kilobytes for tens of groups); not measured live.

## The module on a mapped build (ABI 3, 2026-12-19)

The host hands the module the game's real load address on every build (`image_base`) and the build's name (`build`: "steam",
"epic", "xbox"). The module picks that build's map from its own copy of `builds.h` and forms every address through it
(`ImageBase::at`), as the resident does; its samplers, the areachange and devact calls and `feat peek` / `feat patch` all
use it. `feat peek|patch RVA` takes a **Steam RVA** (the number every source and the research record uses), mapped to the
running build; a raw offset of another build is not accepted. An RVA the build has no place for, or a range that runs over a
gap of the map, is refused with a line and never read, called or patched. A build name the module has no map for leaves
every verb that needs an address refused. Host and module are built together: an ABI change needs no compatibility.
