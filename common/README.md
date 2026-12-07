# Shared code

The helpers every tree (the server in `world/`, the directory, the launcher, the mod and the proxy) includes from
here, each in one place. Header-only, so a tree needs no new build step to use them:

| Header | What |
|---|---|
| `json.h` | The JSON value and strict parser; `json::quote` writes a JSON string by hand |
| `http.h` | HTTP/1.1 framing: request heads (servers), answers (clients), Content-Length, request and answer texts |
| `http_client.h` | The blocking client: one request per connection, bounded in time and size, read through `http.h` |
| `hash.h` | FNV-1a 64 and 32 (`Fnv64ShortBasis` is the basis of keys already on the wire), the base-62 digits |
| `utf8.h` | `unicode::valid`, `validText` (no control characters), `cut` (never splits a character), conversions |
| `fileio.h` | `common::replaceFile`: write, flush to the disk, move over the old file in one step |
| `random.h` | The system's random generator (`osRandom`, `random64`, `randomHex`) |
| `test_support.h` | For the game-free tests of every tree: `CHECK` (counts a failure in `failures`), `REQUIRE` (throws), `REQUIRE_EXIT`, the message forms `check_msg`, `require_msg`, `require_exit_msg`, `testsup::write_file`, `TempDir`, `put_le` and the fake process memory `testsup::Memory` |

The API's paths and shared field names are in [../core/api.h](../core/api.h). `world/json.h` forwards to `json.h`
for the mod's sources that still include it there. `make -C common shared-test` runs `shared_test.cpp`, its mutants
and `../tools/check_shared.py`, which fails when a file outside these headers holds a new copy of a helper, or a test defines its own
`CHECK`, failure counter, `check` function, file writer, includes another test's `.cpp`, or (Python) defines its own
fake-world or server harness or imports another test module (budgets in the script only go down).

# Shared diagnostics

`diag_log.h` is the header-only UTF-8 logger used by the mod, proxy, launcher
and world server. Windows runs write to
`%LOCALAPPDATA%\OpenStrand\logs\`; Linux servers use
`$XDG_STATE_HOME/OpenStrand/logs`, or `~/.local/state/OpenStrand/logs`.

Names are `<UTC yyyymmdd-hhmmss>_<component>_p<pid>.log`. Lines are
`<sequence> <UTC milliseconds> <chain hex8> <text>`. The chain starts at
2166136261 and continues FNV-1a/32 over `<sequence> <UTC milliseconds> <text>`
without a newline. This detects accidental edits, not forgery. Text stays raw;
only embedded line breaks become spaces. Redaction belongs to diagnostics export.

`max_log_mb` defaults to 200 and accepts 5–2000. Startup prunes the oldest
recognized files first. Runs with `.crash` markers and active log handles are
kept, so retained crashes may exceed the folder budget. A running log stops
accepting ordinary lines at its own cap, reserving space for the clean exit.
The mod and player proxy read the key from `mod.json`; the launcher reads
`[launcher] max_log_mb` in its settings; the server accepts `--max-log-mb`.

F2 writes `BUGMARK <number>` and `<stem>.flight-<number>.txt` from the previous
60 seconds of presence, link and state observations. The memory ring has an
8 MiB safety bound, and each flight file is capped too. A held F2 fires once.
Reliable event type 24 carries marks to a connected partner; receivers do not
echo them. Both players need the same build identity. In group play the mark
goes through the server to the players near (`../mod/README.md`, "F2 bug
marks"); their games write `BUGMARK <number> from <name>` and a flight file of
their own. The proxy's host callback takes that name, so the binder export is
`mod_diag_bind2` (`diag::HostBind`): a proxy and a mod of different layouts do
not bind, and the mod then logs on its own.

Player crashes create `<stem>.crash` and a small `MiniDumpNormal` `.dmp`.
Only unhandled exceptions create crash markers; previous filters still run.
The dump thread has a two-second wait bound. Fail-fast and forced termination
can bypass unhandled filters. Linux has logging but no Windows crash recorder.

The proxy hosts mod diagnostic IO through fixed-purpose callbacks so save
redirection cannot move the logs or widen the game's file permissions.

Legacy mod logs, presence JSONL and proxy audit/crash files are still written
at their original locations for existing tools. The player proxy additionally
writes UTF-8 here; its legacy audit remains UTF-16LE.

Run `make -C common test` (also part of `make test`) for portable logging,
flight, pruning and cap checks and parallel protection mutants.
