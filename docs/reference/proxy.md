# Loader proxy

The DLL proxy (`redirect/`) that isolates each modded copy of DEATH STRANDING DIRECTOR'S CUT (PC: Steam build
13300582; the Epic Games Store and Xbox app copies are experimental): save redirection, module allowlist, graphics settings isolation, kernel object isolation, network
enforcement, message-thread observation, crash/hang recording, scripted input and player diagnostics. For contributors
working on the player proxy (`avrt.dll`) or lab proxy (`d3dcompiler_47.dll`). For live evidence, see
[docs/verification/launcher-proxy.md](../verification/launcher-proxy.md#proxy-and-isolation).

- [How the proxy isolates a copy](#how-the-proxy-isolates-a-copy)
- [Player proxy startup (`avrt.dll`)](#player-proxy-startup-avrtdll)
- [Why `avrt.dll` and how exports forward](#why-avrtdll-and-how-exports-forward)
- [Environment configuration](#environment-configuration)
- [Message-thread observer and game-thread dispatch](#message-thread-observer-and-game-thread-dispatch)
- [Crash and hang recorder](#crash-and-hang-recorder)
- [Virtual gamepad and scripted keyboard and mouse](#virtual-gamepad-and-scripted-keyboard-and-mouse)
- [Player diagnostics and logs](#player-diagnostics-and-logs)
- [Known gaps](#known-gaps)
- [Build and game-free tests](#build-and-game-free-tests)

## How the proxy isolates a copy

The game imports both `d3dcompiler_47.dll` and `avrt.dll` statically, so a proxy DLL placed beside `ds.exe` loads
before any game code executes. The lab proxy (`d3dcompiler_47.dll`, used only in disposable test copies) forwards every
compiler export to the renamed original (`d3dcompiler_47_original.dll`). The player proxy (`avrt.dll`, installed by
Setup and the launcher) replaces no game file and forwards to System32's `avrt.dll`.

When active, the proxy patches the import address tables (IATs) of every loaded module before game code runs:

- **Save and settings redirection (`path_map.cpp`):** known-folder and environment lookups (`LocalAppData`, `Roaming`,
  `Documents`, `Saved Games`, profile), file creation, deletion, moves, attribute queries, enumeration and free-space
  queries under real save roots are remapped into the copy's `redirect-data` folder. Real saves are never read or
  written; writes outside the copy are refused. Device namespaces are refused except input HID interfaces
  (`\\?\hid#...#{4d1e55b2-...}`) and XInput XUSB interfaces (`...#{ec87f1e3-...}`, under `hid#` for Bluetooth or `usb#`
  for wired controllers), which pass through untouched.
- **Module policy (`module_policy.h`, `.ds-module-policy.json`):** `strict` (default in lab environments), `allowlist`
  (players), `allowlist-closed` (test copies) or `log-only` (research only).
  - `allowlist` admits the copy's own folder (and exact executable directory), System32, Steam client libraries,
    Windows Defender's in-process scanner, and Discord's 64-bit overlay/clips hook (`DiscordHook64.dll` and its SDK,
    restricted to `%LOCALAPPDATA%\Discord*\app-*\modules\discord_hook-*\discord_hook\<hex>`), and the overlay and
    capture hooks `graphics-hook64.dll` (OBS, Streamlabs), `rtsshooks64.dll` (RivaTuner Statistics Server) and
    `medal-hook64.dll` (Medal; also `medal*.dll` in a top-level `medal` folder) by exact name under ProgramData,
    Program Files, Program Files (x86) or `%LOCALAPPDATA%`, never inside a Steam library (`steamapps`).
  - Other Steam apps' own files: anything inside `<library>\steamapps\common\<app>\` of the game's own Steam
    library (when the game folder is `<library>\steamapps\common\<game>`) or of Steam's install folder (the owner's call,
    2026-12-16: a frame limiter installed as a Steam app put a `dxgi.dll` in the game folder that loads its
    `framepacer.dll` from its own app folder; refused, it crashed the game). Not `steamapps\common` itself, not other
    `steamapps` folders (workshop, downloads), and not libraries other than those two.
  - Under `allowlist`, a refused load request is denied cleanly (`error=5`, audited as `MODULE_REFUSE` and
    `MODULE_LOAD_FAILED`) so the game continues without it (for example, third-party input methods). A module noticed
    only after it is already loaded (injected antivirus, overlays, capture tools or loader-pulled dependencies) has
    already executed, so it is logged as `MODULE_FOREIGN`, its imports are patched with file and network hooks, and the
    game continues; anything it later tries to load remains subject to the allowlist.
  - Repeated separators in a requested drive path count as one, as in Windows (`module_request_path`): the Intel driver
    32.0.101.9175 asks for its `igxess2.dll` this way. `.` and `..` components stay refused. A refused request's
    `MODULE_REFUSE` record says `why=`: path form not accepted, file not confirmed, or not on the list.
  - Under `allowlist-closed`, a noticed foreign module terminates the process (`MODULE_REFUSE`).
  - **Per-copy extra modules (`extra-modules.txt`):** placed beside `redirect-data` (the data folder). One full plain
    ASCII path to an exact `.dll` file per line, `#` for comments, any number of entries. No folders or wildcards. Each
    entry is audited at startup (`MODULE_EXTRA`); an unreadable or malformed file refuses startup. The exact path to
    add appears in the `MODULE_REFUSE` log record. Listed modules run inside the game with the game's privileges while
    remaining subject to the network policy.
  - **The feature module (lab proxy only):** under every mode the lab proxy (`d3dcompiler_47.dll`) trusts this
    process's staged copies of the reloadable feature module, `redirect-data\mod\modfeat-<run stamp>-<n>.dll`, as it
    trusts `mod.dll` (`feature_module.h`; [hot reload design](../design/hot-reload.md#file-names-and-the-proxy)). The
    player proxy and release builds do not.
- **Graphics settings isolation (`repair_settings` in `redirect.h`):** `ds.exe` writes `settings.cfg` beside the
  executable, where nothing may be changed, so the settings were lost at every exit. The proxy redirects that file to
  `redirect-data\settings.cfg`, seeding it from the game folder's copy on first run if present. At startup, negative
  upscaler values (`amd_fsr*`, `nvidia_*`, `intel_xess*`) are rewritten to `0` because the game writes
  `"nvidia_dlss_quality" "-1"` when DLSS was never set, then rejects the entire file on the next launch and uses its
  defaults.
- **Per-copy kernel objects (`objects.h`):** listed named kernel objects (such as the game's single-instance mutex)
  receive a per-copy suffix so two copies can run side by side.
- **The player's Steam account (`steam_private.h`):** a request over plain HTTP (the players' own server) never carries the
  game's Steam session ticket. Where the address names the player (`/t/TICKET`, `/k/NAME`), `code=` goes out as `00`; else as the
  ticket's first 20 bytes with the token blanked, from which the server reads the Steam id. The Steam ids in `reverseLookup` are blanked
  where the address names the player. HTTPS requests (the game's own service) are not touched. Log lines: `STEAM_PRIVATE`.
- **Network policy (`network_policy.h`):** defaults to `enforce`. Only loopback and explicitly listed IPv4 addresses
  (`COOP_NETWORK_PEERS`: the OpenStrand server) are reachable. All other sockets, DNS lookups and
  WinHTTP connections fail as if offline, keeping the modded game off the publisher's online service. `log-only`
  records without refusing and is for read-only discovery runs only; never run memory-writing features under `log-only`.
- **Module snapshot safety (`module_hold.h`):** toolhelp module snapshots retry on `ERROR_BAD_LENGTH` (concurrent
  module load race); other failures abort with the error code. Each listed module is pinned with a reference while its
  IAT is patched, and any module already unloaded is skipped with `MODULE_GONE`.
- **Audit log:** writes `redirect-<pid>-<process start>.log` (UTF-16LE, `KIND<TAB>from<TAB>to`) with repeated records
  deduplicated and counted (`audit_throttle.h`).
- **Mod bootstrap:** starts `redirect-data\mod\mod.dll` (configured by `redirect-data\mod\mod.json`) after the OS
  loader returns, never inside `DllMain`. A refused config or any other exception of the bootstrap writes
  `MOD_CONFIG_REFUSED<TAB><path of mod.json><TAB><the exact reason>` to the audit log before the process ends (for
  example `relay requires others`); the final `redirect: invalid mod config or mod bootstrap exception` line
  follows it. The reason is the parser's own text (`mod/config.cpp`); more lines for diagnosis: [logs.md](logs.md).

## Player proxy startup (`avrt.dll`)

Without an explicit `COOP_*` isolation environment or a valid single-use launcher ticket, `avrt.dll` installs no hooks
and acts as a pure System32 `avrt.dll` pass-through: co-op off, no save redirection, no mod load, no runtime files
written, and one debugger/stderr line (`co-op: off ... system DLL pass-through`). Expired, malformed and wrong-copy
tickets also pass through cleanly.

Before launching the game through Steam, the [launcher](launcher.md) writes
`%LOCALAPPDATA%\OpenStrand\launcher-session.ini`, binding all isolation roots and enforced policies to one
executable path for 120 seconds. `avrt.dll` reads and deletes (consumes) the ticket before installing any hook
(`release_startup_win.h`, `startup_policy.h`):

- Only this validated ticket path permits the co-op data tree to live inside `LocalAppData`; save opens, attribute
  queries and directory enumeration exclude that tree first to prevent recursive remapping.
- The module allowlist separately admits the exact executable directory (with path/reparse verification) because the
  data folder lives outside the game folder on player installs and on `--dev-direct` runs with `--data-dir`. Adjacent
  game folders remain refused (covered by two module-policy mutants).
- Any explicit `COOP_*` environment selects the fail-closed lab path (including incomplete environments).
  `d3dcompiler_47.dll` always uses the fail-closed lab path and exits with code `125` if configuration is missing.
- Neither path weakens the network policy.

### Unicode folders

A player's folders may have any name (`C:\Users\José`, `D:\Spiele\Ä`, Greek, Cyrillic or CJK names). The narrow
encoding between the launcher, the proxy and the mod is UTF-8 (`common/utf8.h`, strict like
`MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS)`): the ticket's values, the environment a `--dev-direct` launch
sets, and the config path the proxy passes to `mod_init`. Every Win32 call takes the wide path.

`canonical()` (`path_map.cpp`) keeps such names and folds their case the way Windows compares file names: each UTF-16
unit by the system's simple uppercase (`LCMapStringEx`, invariant locale), kept as its lowercase when that maps back.
No Unicode normalisation is applied, as on NTFS. Control characters, unpaired surrogates and `COM`/`LPT` with a
superscript digit (device names to Windows) are refused. ANSI queries that map into the copy are answered by the wide
API, because the ANSI code page may not spell the copy's path. `redirect/unicode_test.cpp` checks the case table
against `CompareStringOrdinal` for every unit, the codec against Windows' UTF-8, NTFS, and a real ticket in a folder
named in four scripts (`make -C redirect unicode-test`); `test_proxy_windows.py` runs the proxy from such a folder.

## Why `avrt.dll` and how exports forward

`d3dcompiler_47.dll` is shipped by the game, so proxying it requires renaming the original file, which Steam updates or
file verification restore. `ds.exe` (Steam build 13300582) also imports `AVRT.dll` statically without shipping a local
copy, so placing `avrt.dll` beside `ds.exe` replaces no game file.

Evaluation of static import candidates against `ds.exe` build 13300582 and Windows 11 System32:

| Candidate | Finding |
|---|---|
| `GDI32`, `KERNEL32`, `OLEAUT32`, `SETUPAPI`, `SHELL32`, `USER32`, `WS2_32` | KnownDLLs: always from System32. |

- **KnownDLLs** are always resolved from System32 and cannot be proxied from the game folder.
- **`WINHTTP`, `bcrypt`:** the proxy imports both (network hooks and entropy), so a proxy of that name would import
  itself; `WINHTTP` is also what the network policy hooks (15 imports).
- **`USP10`:** 44 exports, several forwarded to GDI32; used by the UI text shaper, which runs late, and also imported
  by system DLLs.
- **`AVRT`:** 20 named exports, no forwarders, no data exports. `ds.exe` imports 2 of them
  (`AvSetMmThreadCharacteristicsA`, `AvRevertMmThreadCharacteristics`) from one function that looks like an audio
  render thread (no direct callers found, so when it first runs is unknown). Not touched by the network policy; no
  common mod loader uses this name (not exhaustively searched).
| `WINHTTP`, `bcrypt` | Not shipped, but the proxy imports both itself (self-import). |
| `USP10` | Not shipped; forwards to GDI32; loaded late; imported by system DLLs. |
| `AVRT` | Not shipped; no self-import; chosen (below). |

**Load order and jump stubs:** `DllMain` installs redirection during static import initialisation before game code
runs. The mod starts after loader return on the first call to any forwarded export (`D3DCreateBlob` or `D3DReflect` for
`d3dcompiler_47.dll`). Because `.def` forwarders cannot specify full paths, `redirect/gen_proxy_stubs.py` generates
`avrt.def` and `avrt_stubs.inc` from System32's `avrt.dll` export table as jump stubs. The first call loads System32's
`avrt.dll` by full path, verifies it did not bind back to the proxy, patches its imports, caches the target address and
jumps with caller arguments intact. `test_gen_proxy_stubs.py` verifies the committed files still match System32's
exports.

## Environment configuration

Used by the lab proxy (`d3dcompiler_47.dll`) and explicit `COOP_*` runs. Use the lab proxy only in disposable test
copies, never in a real Steam install; disable Steam Cloud while testing because the Steam client syncs outside the
game process.

| Variable | Default / values and meaning |
|---|---|
| `COOP_REDIRECT_INSTANCE` | Copy's `redirect-data` folder; all redirected writes land here. |
| `COOP_MODULE_INSTANCE` | Copy's root folder (parent of `redirect-data`). |
| `COOP_REDIRECT_STEAM` | Steam install folder (writes refused, Steam client DLLs admitted). |
| `COOP_REAL_LOCAL`, `COOP_REAL_ROAMING`, `COOP_REAL_DOCUMENTS`, `COOP_REAL_SAVEDGAMES` | Real Windows user folders to redirect. |
| `COOP_MODULE_POLICY` | `strict` (default), `allowlist`, `allowlist-closed`, or `log-only`. |
| `COOP_ISOLATE_OBJECTS` | `name\|name` list of named kernel objects to suffix per copy. |
| `COOP_NETWORK_POLICY` | `enforce` (default) or `log-only`. |
| `COOP_NETWORK_PEERS` | `a.b.c.d\|...` allowed numeric IPv4 addresses (at most 16); see below. |
| `COOP_THREAD_TRACE` | Absent/`0` off; `1` the message-thread observer (needs `enforce`). |
| `COOP_VIRTUAL_PAD` | Absent/`0` off; `1` scripted pad, keyboard and mouse; see below. |
| `COOP_BACKGROUND_FPS` | Absent/`0` off; `1`–`240` frame cap for an unfocused copy; see below. |
| `COOP_MUTE_AUDIO` | Absent/`0` off; `1` the game's audio is flagged silent (test copies only); see below. |
| `COOP_EXIT_TRACE` | Absent/`0` off; `1` the process's own end is written to the audit log with the caller's stack (test copies only); see below. |
| `COOP_CRASH_RECORD` | Absent/`0` off; `1` crash and hang recorder; `2` also a minidump at the first fault. |
| `COOP_CRASH_HANG_SECONDS` | Default `15`; `0` no hang notes; `1`–`600` seconds; see below. |

- **`COOP_NETWORK_PEERS`:** a `mod.json` `server` that is neither loopback nor in this list refuses startup
  (`redirect: the mod config's server is not in COOP_NETWORK_PEERS`): the config never widens the list.
- **`COOP_THREAD_TRACE`:** requires `enforce` networking; values other than absent, `0` and `1` refuse startup.
- **`COOP_VIRTUAL_PAD`:** `1` wraps by-name `XInputGetState` in `xinput1_4.dll` and, with `COOP_THREAD_TRACE=1`,
  feeds scripted keyboard and mouse raw input on the game thread. Requires `enforce`, the mod, and `virtual_pad` in
  `mod.json`; a mismatch refuses startup.
- **`COOP_BACKGROUND_FPS`:** for two copies on one PC, holds the game thread of the copy whose window is not in the
  foreground in the frame's empty `PeekMessage` until `1/n` s has elapsed since its previous frame (requires
  `COOP_THREAD_TRACE=1`). The copy in front and the mod's network worker are never held.
- **`COOP_MUTE_AUDIO`:** a short-lived thread of the proxy makes a render client on the default audio endpoint and puts
  a hook in the shared `IAudioRenderClient::ReleaseBuffer` slot, so every buffer the game hands to WASAPI (Wwise ends
  there) carries `AUDCLNT_BUFFERFLAGS_SILENT`. Nothing is persisted (no volume-mixer change). The audit log records
  `AUDIO_MUTE` (`muted` or `not muted` with the reason, then `first buffer silenced` when the game's own audio went
  through the hook, or `no buffer in 60 s`). Other values refuse startup. Three copies on one PC otherwise play three
  soundtracks. The idea and the method are from Stranded Together (TrollTaylor/stranded-together, `native/mod/automation.cpp`).
- **`COOP_EXIT_TRACE`:** `ExitProcess` and `TerminateProcess` of the process itself write one `EXIT_TRACE` record before
  they run: the exit code, the thread and up to 28 stack frames as `module+offset` (`ds.exe` also as the address Ghidra
  shows, with the name of a known exit site, for example the d3d12 early-load `_exit(0)` in
  [game_offsets.md](../../mod/game_offsets.md)). A copy that ends without a crash or a dialog is then explained.
  A direct system call that ends the process is not seen. Other values refuse startup.
- Live (2026-12-10, test copies started by the dskit): `AUDIO_MUTE muted` then `first buffer silenced` in every copy, a few seconds into the
  title; the owner's speakers stayed quiet. `EXIT_TRACE process end` was written when a copy was closed through its window (`ExitProcess(0)` on the
  game thread from `ds.exe+0x1a12a4e`, stack `D3DCOMPILER_47.dll+0x11b36 ucrtbase ds.exe+0x1a12a4e ds.exe+0x18ea0c0 ds.exe+0x3b0405e`); a copy
  ended from outside by the dskit (`TerminateProcess` by another process) writes none, as documented.
- **Player sessions** ignore both switches and say so in the audit log (`TEST_RUN`). The dskit sets both for every
  disposable copy it starts (`DS_TEST_QUIET=0` leaves them off).
- **`COOP_CRASH_RECORD`:** other values refuse startup.
- **`COOP_CRASH_HANG_SECONDS`:** seconds without the main thread's message pump before a hang note (requires
  `COOP_THREAD_TRACE=1`, which provides the heartbeat).

## Message-thread observer and game-thread dispatch

Setting `COOP_THREAD_TRACE=1` (or launching with a valid player launcher ticket) hooks the main executable's
`PeekMessageA` and `GetMessageA` IAT slots (`thread_trace.h`). It requires `enforce` networking and both imports in the
main executable; dynamic lookups and other modules are untouched, and the observer stays loaded for process lifetime.

- **Observation mode:** writes only to proxy-owned memory; never calls game functions, inspects `MSG` payloads, or
  dereferences game objects. Each sampled call publishes separate entry and return records containing thread ID,
  monotonic ms, API, caller address, nesting depth, signed return value and up to 16 native stack frames (no symbol
  lookup). The ring holds 2,048 records across 64 thread slots. Each thread/API samples its first 4 calls, then at most
  1 per second (with a separate allowance for nested calls). Contention or saturation drops pairs and increments a
  counter without blocking or overwriting. No log writes or heap allocations happen in the hooks.
- **External reader (`redirect/read_thread_trace.py`):** run from native Windows Python against the audit log's
  `THREAD_TRACE` record while the process is alive:

```sh
python redirect/read_thread_trace.py --log "<instance>/redirect-data/redirect-<pid>-<start>.log"
```

  The reader checks process creation time, requests only `PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ`,
  validates ABI/process identity, double-reads append-only records to flag incomplete entries, computes host-image RVAs
  for comparison with `mod/game_offsets.md`, and never injects threads, suspends or writes to the process. An entry
  without a return can indicate a blocking `GetMessageA` call, not a dead thread. A recorded stack alone does not prove
  a safe mutation phase (nested dispatch, running jobs and reused thread IDs must be accounted for separately).
- **Game-thread dispatch seam:** only when `mod.json` selects `game_thread: true`, the observer hooks also call the
  mod's `mod_game_thread_tick` export, the reviewed dispatch seam described in
  [presence.md](features/presence.md#game-thread-dispatch-and-the-one-shot-actor-probe) (requires `enforce` networking;
  audited as `GAME_THREAD_ARMED`). Otherwise the observer only observes. A failed callback disarms the pointer and fails
  closed. Every call into the mod holds a lease on its API (`api_lease.h`).

## Crash and hang recorder

`COOP_CRASH_RECORD=1` (or `2`) writes `redirect-data\crash-<pid>-<process start>.log` (UTF-16LE, tab-separated, named
in the audit log's `CRASH_RECORD` line; `crash_record.h`). Because the game's own error dialog omits module base
addresses, every fault and stack frame is recorded as `module+0xoffset`:

- `CRASH\tfirst chance ... at <module>+0x<offset>\ttid=...` and `CRASH_STACK` (up to 32 frames unwound from exception
  context via `.pdata`). Recorded codes: access violation, in-page error, illegal/privileged instruction, stack
  overflow, integer divide by zero, heap corruption (`0xc0000374`) and fail-fast (`0xc0000409`, though Windows usually
  terminates before handlers run). "First chance" means the fault was seen before anything handled it: the process
  may well continue. Each distinct fault address is recorded once with repeat counts, capped at 32 addresses and
  1 MiB file size.
- `CRASH\tunhandled ...` and stack from the unhandled-exception filter.
- `CRASH_MODULE\t<name>\tbase=... size=...`: module map written at startup and again on first fault.
- `CRASH_DUMP`: `crash-<pid>-<process start>.dmp` small minidump (stacks, threads, module list) written on unhandled
  fault (or first fault at level `2`). Loads `C:\Windows\System32\dbghelp.dll` by full path on the recorder thread
  through the module policy (`allowlist` and `log-only` admit it; `strict` refuses it and logs `CRASH_DUMP_READY\toff`).
  The dump is written as `<name>.dmp.partial` and renamed when complete, so a writer cut off half way leaves no `.dmp`
  that the launcher's crash card or a diagnostics export could take for a crash. The player's own recorder
  (`common/crash_handler.h`, the launcher and the server) does the same.
- `HANG` / `HANG_STACK` / `HANG_END`: if the main-thread message pump stops for `COOP_CRASH_HANG_SECONDS` (default
  15 s, excluding blocking `GetMessage` waits; requires `COOP_THREAD_TRACE=1`), suspends the main thread briefly to
  record its stack once per process; `HANG_END` is written when it pumps again.

A fault while the process exits (ntdll's `RtlDllShutdownInProgress` is true: the other threads are ended and the DLL
detach runs) is neither recorded nor dumped and the unhandled filter makes no crash marker: the recorder's threads are gone
and waiting for them would hold the exit up. The game itself faults in its DLL detach and ntdll takes the fault, so the
process still ends normally. The recorder only counts such faults (`exit_fault_count()`). The rules are in
`common/crash_rules.h`.

The proxy's hooks stay in other modules' import tables until the process ends, so what they read is never destroyed
(`forever<>` in `redirect/redirect.cpp`, pinned by `test_exit_safe.py`). The `GetProcAddress` hook also passes a call
straight to the real API when this thread is already inside the hook (a fault handler of the game that looks a function
up while the hook itself faulted) or while the process ends (`redirect/hook_guard.h`, `make -C redirect hook-guard-test`).
Tester records from 2026-11 showed the failure without these: ws2_32's exit cleanup called the hook after the proxy's
hook list was destroyed, and the game's fault handler called it again until the stack ran out.

The recorder never alters exception outcomes: its vectored handler always returns continue-search, and the game's own
unhandled filter still runs afterwards. Because the game registers its own first-position vectored handler and
unhandled filter after proxy load, the proxy hooks `AddVectoredExceptionHandler` and `SetUnhandledExceptionFilter` in
the IATs to stay in front. Inside handlers it performs no allocations, takes no locks the faulting thread could hold
(no heap, loader, CRT formatting or audit lock), and reads foreign memory only through `ReadProcessMemory` on itself.

**Why there is no detour of the game's crash reporter.** The game registers a first vectored handler at boot
(`0x141A19B30`, registered at `0x141A16E7E` and `0x141A186D4`) that reports every first-chance access violation, even
one that code of the mod would handle itself, and shows its own dialog. A mod built with MSVC could cover reads with
`__try`/`__except` and detour that handler to let such faults pass. OpenStrand is built with MinGW `g++`, which has no
`__try`. Its guarded reads and the few faults it answers are vectored handlers of its own (`mod/safecopy.h`,
`mod/guard_win.h`), registered first after the game's, which resolve the fault and continue execution before the game's
handler sees it (the guard of `mod/guard_win.h` ran without the game's dialog in live runs; the order is not checked by a
test). A detour would have no caller, so none is installed. Revisit it if a part of the mod is ever built with `__try`
scopes. The handler's prologue and its registration match this build (from Stranded Together,
`native/mod/seh_guard.cpp@937adbe`; [game_offsets.md](../../mod/game_offsets.md#the-games-crash-reporter)).

**Research-only fault trigger:** `make -C redirect build/research-crash-fault.dll` (never part of default or release
builds) polls `redirect-data\crash.fault` once per second for stamp-guarded commands `divide <pid>-<start>` (recovered
divide-by-zero on a worker thread) or `access <pid>-<start>` (null write crash on a worker thread).

## Virtual gamepad and scripted keyboard and mouse

### Virtual gamepad (`virtual_pad.h`)

When `COOP_VIRTUAL_PAD=1`, the proxy wraps by-name `XInputGetState` lookups on `xinput1_4.dll` only (never ordinals or
other modules). The wrapper calls the real function first; for user 0, while the mod's `mod_pad` export reports an
active script, it substitutes scripted gamepad state and increments the packet number on change. Other users and
`XInputSetState` pass through untouched.

The pure rules are pinned by `pad_test.cpp` and its four mutants. In the real game, `ds.exe` resolves the wrapper but
never polls it. The game keeps four pad slots, each with its own backends (XInput, Windows.Gaming.Input, ...). A slot's
current type is at device+28 and its index at device+6c; the XInput backend holds the `XInputGetState` pointer at
+16818. On the test PC, slot 0 is type 4 (Windows.Gaming.Input, the connected controller) and slots 1-3 are
unassigned. XInput detection runs only for unassigned or type-4 slots, and the wrapper answers only user 0, so it is
never asked. Live tests therefore use scripted keyboard and mouse input.

### Scripted keyboard and mouse (`virtual_kbm.h`)

With `COOP_VIRTUAL_PAD=1` and `COOP_THREAD_TRACE=1`, `pad.script` steps (`key`, `tap`, `mouse`, `click`, `point` in
`mod/pad.h`) feed raw input directly on the game thread without `SendInput`, focus changes or desktop cursor motion:

- `ds.exe` reads keyboard and mouse only via raw input (`WM_INPUT` -> `GetRawInputData`), polled by `PeekMessageA`
  (no-remove) then `GetMessageA` in its main loop.
- On the game thread in that loop only (checked by caller address): empty `PeekMessageA` queries `mod_pad` and queues
  raw events (key edges; one mouse delta per frame capped at 100 ms of travel with fractional carry; full release on
  script end). While queued, `PeekMessageA` answers yes and `GetMessageA` returns a `WM_INPUT` with a synthetic handle
  handled only by the proxy's `GetRawInputData` wrapper (all real handles pass to Windows).
- The game's inactive-window "disabled" byte on keyboard/mouse objects is cleared during dispatch of each synthetic
  event and restored before the next `PeekMessageA` returns.
- While scripted keys or buttons are held, the single `GetForegroundWindow` call site (checked by return address) that
  clears unfocused keys receives the game's window handle; all other callers still see real focus, preserving cursor
  clipping and centring.
- **Pointer and menus:** the game reads pointer position through `GetCursorPos` (`0x1a17f70` + `ScreenToClient`). While
  any scripted input is held, the wrapper returns the window centre offset by a third of window height in the scripted
  mouse direction. A `point X Y MS [KEYS]` step returns client-area fractions `(X, Y)` whether or not keys are held,
  waiting 4 frames before pressing a button (hover settle) and holding the pointer 4 frames after release (linger) so
  menu widgets register clicks; no `WM_LBUTTONDOWN` is posted because menus read buttons from raw input.
- With no point step and nothing held, Windows answers `GetCursorPos`.
- The extra IAT hooks are patched only in the main executable and only when `COOP_VIRTUAL_PAD=1`; missing imports
  refuse startup.

`kbm_test.cpp` pins the logic with mutants (any handle answered, foreground answered when nothing is held, foreground
answered to any caller, keys not released when the script ends, among others).

## Player diagnostics and logs

A player session started with a launcher ticket writes UTF-8 sequence-numbered, FNV-1a-chained logs to
`%LOCALAPPDATA%\OpenStrand\logs\` alongside the legacy UTF-16LE audit and crash logs in `redirect-data\`.
Player crash recording activates automatically without `COOP_CRASH_RECORD`: an unhandled exception marks the proxy and
game logs crashed (`.crash`) and writes a small `MiniDumpNormal` `.dmp` under the proxy log stem while keeping the
existing exception-filter chain intact. Lab `COOP_CRASH_RECORD` switches keep their existing behaviour. See
[common/README.md](../../common/README.md) for log line format, chain calculation, `max_log_mb` retention and
`mod_diag_bind2`.

## Known gaps

- Direct `ntdll` file calls (`NtCreateFile`, `NtQueryAttributesFile`) bypass IAT hooks (`redirect/hook_list.h`).
- Direct NT/AFD network calls, Winsock extensions other than `ConnectEx` and `WSASendMsg`, and sockets in other
  processes are not covered. An outbound Windows Firewall block on a test copy's `ds.exe` provides an independent
  second layer (check with TCP; blocked UDP drops silently).
- `DllMain` and TLS callbacks of late-loaded modules execute before their IATs are patched.
- A same-size write with restored timestamps into a hard-linked game archive would not be detected by metadata checks.

## Build and game-free tests

```sh
make -C redirect all test
make -C redirect build/avrt.dll
```

- `steam-proxy-test`: the real proxy and Windows' own HTTP client against a stand-in that reads the bytes from the wire (`steam_private.h`; 2 mutant DLLs).
- `portable-test`: host tests and parallel mutants for `steam_private` (4 mutants), `network_policy` (10), `objects` (4), `module_policy`
  (20), `path_map` (22), `hook_list` (2), `virtual_pad` (4), `virtual_kbm` (12), `frame_cap` (2), `audit_throttle` (2),
  `api_lease` (1) and `thread_trace` (4 + `test_read_thread_trace`).
- `all`: builds `d3dcompiler_47.dll`, `avrt.dll`, `research-crash-fault.dll`, probes (`redirect_probe.exe`,
  `net_probe.exe`, `pad_probe.exe`, `thread_trace_probe.exe`, `proxy_fixture.exe`) and mutant DLLs
  (`hooks-disabled.dll`, `mutant-*-unmapped.dll`, `mutant-net-unhooked.dll`, `mutant-avrt-forward-broken.dll`,
  `mutant-missing-config-closes.dll`).
- Native Windows / WSL interop targets (no game launched):
  - `make -C redirect avrt-proxy-test`: verifies `test_gen_proxy_stubs`, proxy-first binding, stack-arg forwarding,
    redirection, mod bootstrap, and failure on missing proxy or `mutant-avrt-forward-broken.dll`.
  - `make -C redirect crash-record-test`: 3 host mutants plus `crash_record_probe.exe` (off, handled dedupe, 40-fault
    cap at 32, level-2 dump, unhandled filter chaining, hang stack, research fault) and 4 Windows mutants
    (`UNINSTALLED`, `BEHIND`, `NO_CHAIN`, `HANG_SELF`).
  - `make -C redirect iat-race-test` and `make -C redirect module-hold-test`: concurrency stress tests and mutants.
  - `python redirect/test_thread_trace_windows.py` and `test_thread_trace_windows_mutants.py`: observer Windows probe
    and scope/network mutants.
  - `python redirect/test_pad_windows.py`: virtual pad fixture (player 1 scripted, player 2 untouched, real pad
    restored, invalid options refused).
  - `python redirect/test_passthrough_windows.py`: release `avrt.dll` pass-through vs
    `mutant-missing-config-closes.dll`.
