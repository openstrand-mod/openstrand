# Architecture

How the mod library, its loader and its transport fit together. For contributors.

## The mod library (`mod.dll`)

This implements the adapter, not a playable mod. `mod.dll` exposes the C ABI in
`mod.h`: `mod_init(absolute_config_path)`, `mod_tick(seconds)`, `mod_shutdown`,
`mod_status` and `mod_last_error`. Init/shutdown must run outside the Windows
loader lock. Call tick on one game thread; it reads/applies providers there. A
cache under a mutex separates that thread from the network worker, which calls Core receive/tick. The game thread samples Core frame at the
actual apply time under the same mutex. Shutdown joins that worker before freeing sockets,
providers or the DLL. Call shutdown explicitly before unloading; no detach work,
file IO or threads are started by a custom DllMain. The Runtime has no static
destructor; explicit shutdown performs cleanup, and process exit uses OS reclamation. Never unload while a caller
is inside the API. `mod_last_error` returns a per-calling-thread copy valid until
its next call. One instance per loaded DLL; double init is an error.

## Transport and providers

The Winsock transport binds loopback only, nonblocking, with a 64-datagram budget
per iteration and a bounded 256-entry receive-delay queue. It filters both source
IP and port, rejects truncated/oversized packets and counts drops. This research
skeleton only permits numeric `127.0.0.1`; remote machines/authentication are later
work. Ports are `ds::portForSlot(slot) = 49000 + slot` (0..15), for the
retired two-player link and the standalone probe; no port is configured separately. No game slot allocation or
research gate is enabled. Slot numbers here select **standalone probe ports**.
Socket, bind, thread and log errors are explicit failures, never dummy success.

`SyntheticProvider` uses a deterministic 6-second horizontal figure eight, with
analytic velocity, yaw and three animation IDs/phases. All processes on one host
use the same boot-relative monotonic epoch (QueryPerformanceCounter on Windows). `GameProvider` reads the local player's pose through guarded copies (see [Pose exchange](../reference/features/presence.md#pose-exchange)); it never writes game memory and creates no actor.
There is no game-thread hook. `game_offsets.md` describes the signature seam.

## Loading by the proxy and the source identity

The optional proxy bootstrap is reached on the first D3DCreateBlob/D3DReflect
call, after the Windows loader returns. All 29 names/ordinals are preserved; the
other 27 exports stay forwarded. It reads this config; missing config skips with
an audit record. Malformed config fails closed (exit 125). With required=true,
missing DLL, missing exports or an init failure (a hash mismatch, a signature scan failure, a socket error) exits 125
with `REQUIRED mod failed to load/start; provider or hook unavailable`. Optional
failure is audited. Synthetic mode is for probes only. Game mode cannot claim a
hook exists. The first compiler call must not be made under a loader lock.

The bootstrap has one narrowly scoped, trusted-library loader exception:
`redirect-data/mod/mod.dll`, whose CRT startup must perform no mod IO or thread
creation. Socket/entropy/timer DLLs are preloaded through proxy static imports; C++ and
winpthread are linked statically into the mod. The mod's IAT is patched before
mod_init. The general dynamic-module refusal and all file write/reparse/link
rules remain unchanged. This is not a sandbox for arbitrary third-party DLLs;
DllMain code precedes IAT patching. Only deploy this reviewed artifact. The
original private compiler DLL is also loaded from beside the proxy, and patched
before invoking its export. Driver/native API coverage limits from the redirect
README still apply. No real-game compatibility or loader-lock proof is claimed.

`build/identity.h` holds a SHA-256/128 manifest over every source of `mod.dll` (the
Makefile's `SRC` and every file they include, core included). `build_id.py` generates it at build time;
it is not committed, and is rewritten only when a source changed. The adapter
puts this complete hash on wire and verifies it before translating to the core's
unchanged hash. Checksum failures are preserved. Compiler flags are not in this
source identity: mutant builds deliberately retain identity so only their intended
protection differs. Never deploy mutants as production.
