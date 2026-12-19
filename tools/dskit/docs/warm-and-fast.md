# dskit: warm sessions, warm probes, feature reload, fast timers, fast verify

For mod developers: how the kit keeps game copies running between runs, reloads the mod's feature module into a running
copy, runs the test-only fast timers, and verifies the copies quickly. Part of the dskit documentation (index:
[README](../README.md#warm-sessions-and-hot-reload)). Paths are relative to `tools/dskit`.

- [Warm sessions](#warm-sessions)
- [Stages and soft requires](#stages-and-soft-requires)
- [Faster waits and launches](#faster-waits-and-launches)
- [Warm probes](#warm-probes)
- [Hot reload of the feature module](#hot-reload-of-the-feature-module)
- [Fast timers](#fast-timers)
- [Fast source verify](#fast-source-verify)

## Warm sessions

A cold smoke pays the setup, the launch of both copies one after the other, the load to the world and the standard ending
every time. For the `bosses` smoke that is a setup of about 30 s, a second copy launched about 33 s after the first, about
94 s to the world, the feature itself about 2.5 minutes and the ending about 2 minutes 20 s. A failure costs a whole rerun.
A warm session keeps the copies running. It works for the smokes built on `group_live.Live` (`WARM_SMOKES` in `kit/dskit`:
`bosses fights2 wasted contracts groupextras groupload convoytraps mulesam`). `wasted` refuses warm, because it seeds the
server before the launch.

The loop (`BOSSES_REPLAY` must be set for `warm up` too: it decides the save and the config):

```sh
export BOSSES_REPLAY=287
dskit warm up w1 --for bosses                 # a server and both copies on autosave6, configs for bosses (--keep-on-fail)
dskit smoke bosses b1 --warm                  # attach, reset_to_world, the stages; no setup, launch or ending
dskit smoke bosses b2 --warm --from hits      # after a failure in hits: only that stage, the earlier ones kept
dskit warm relaunch                           # the games fresh from their save again, same server (about 2 min)
dskit warm relaunch --deploy d2               # ... with a new mod build (built while they still run)
dskit warm down                               # the standard ending once; the live lock is free again
```

A warm full run costs the feature's work plus about 10 s (attach: two alive checks and the reset's UI reads; end: two alive
checks and the crash logs). `warm up` is paid once, and so is `warm down` (the stops of both slots at once, with the 30 s
save settle beside the slot verifies).

**The holder.** `dskit warm up TAG` takes the live lock and hands it to a small holder process (`warm.py hold`) that keeps
it until `warm down`. Any other live command gets BUSY (exit 3) with the holder text (`SESSION warm session TAG (N smokes, up
since .., idle down at ..; dskit warm down frees it)`, also in `dskit status`). After `--idle` minutes (default 30) with no
smoke using the session, the holder runs `warm down` itself. A warm smoke takes the session's use lock
(`<state>/warm/use.lock`): a second one at the same time is BUSY, the idle timeout never ends a session in use, and `warm
down` is BUSY while a smoke runs.

**The session file** (`<state>/warm/session.json`, archived as `session-TAG.json` at down) records the games' run
tags and every launch (all stopped at down), the server's port, key and run folder, the tokens, the clean configs, the
baseline, the server arguments and the config each slot got (`deltas`: what the smokes' `configure()` change).

- A failed `warm up` takes a picture of both screens (`TAG-warm-fail.png`, report `pictures` with each game's last UI line)
  and makes the standard ending. With `--keep-on-fail` it leaves the games running as a `broken` session instead (the holder
  keeps the lock; no smoke runs on it): look, then `dskit warm relaunch` or `dskit warm down`.
- What the session serves: `--for NAME,..` asks each smoke (its `setup()` run with `DSKIT_WARM_PROBE`: it writes its
  baseline, server arguments, rankings and config changes and exits before anything is started), merged; conflicts are
  refused. `--config-features KEY,..`, `--config JSON`, `--baseline 'ARGS'`, `--server-args 'ARGS'` and `--rankings` add or
  override; `--config-s0 JSON` and `--config-s1 JSON` set keys for one copy only, over `--config` (for example the self view
  on in s0 and off in s1). The server runs on 47945 (relay 47946) with key `warmwuTAG`; the games' tag is `wuTAGa` (`b`, `c`.. after each
  relaunch).
- The mod reads `mod.json` once, at launch: there is no runtime config path. A smoke whose `configure()` sets a key or value
  the session's games lack, or that wants another baseline, server arguments or rankings, is refused before it touches
  anything (`warm session refused: ...` names each key and the command: `dskit warm relaunch --for NAME` keeps the server;
  other server arguments need down and up). Keys the session has and the smoke does not set are allowed and listed in the
  report (`warm.extra_config`). A smoke or mode that launches the games itself (the bosses campaign and map modes, one launch
  per checkpoint or code) or seeds the server before the launch cannot run warm.
- Between smokes, `reset_to_world()` presses Esc while a menu, pause or the terminal is up and waits while a cutscene or load
  runs, then a 1.5 s settle (`warm.reset` in the report, `warm_reset_sN` soft), unless the run resumes a stage. At the end only
  the between-smokes check runs (`warm_alive_sN`, `warm_no_fault_records_sN`): the configs stay, nothing is stopped, and the
  real saves are compared once at `warm down`.
- **What leaks from one smoke to the next.** Each smoke's log checks that must be its own use `live.since(slot)` (the log from
  where it stood at attach; a resumed run keeps its first attempt's mark); `live.log` stays the whole log (once-per-process
  lines such as `STORYBOSS ready` are only there). The server's world (`world.json`, `events.log`, `calls.log`) is shared by
  every smoke of the session, so a smoke that counts records or trace lines from the start sees the earlier smokes'. Positions,
  carried cargo, vehicles, a sitting Sam (C toggles it; the reset does not stand them up) and the saves' autosaves stay as the
  last smoke left them. A smoke whose start needs the save's state declares its first stage `fresh` or runs after
  `dskit warm relaunch`.
- Risks: a warm run trusts the previous smoke's games, so a smoke that leaves state the reset does not undo (Sam sitting,
  cargo, a vehicle) can fail the next one. The holder is a WSL process: if WSL restarts, the lock is freed while the games
  still run (`warm check` then says the holder is gone; `dskit warm down` takes the lock and ends them). A relaunch that fails
  leaves the session `broken` (`warm down` ends it).
- `warm down` writes `<evidence>/warm-TAG-down.json` with every ending check (stop, configs restored, no fault records, saves,
  verifies, `ep1`); an idle end has `"auto": true`.

## Stages and soft requires

**Stages** (`live.run_stages([(name, fn), ..], fresh=(..))`, or `with live.stage(name):` for recording only). Each stage is
reported (`stages.NAME`: result, seconds, its checks); an exception names `failed_stage`. In a warm run the games stay up,
and `dskit smoke NAME TAG2 --warm --from STAGE` reruns from there: the earlier stages' values and checks come from the last
report of NAME in this warm session (`warm/last-NAME.json`, written at the end of every warm run that ran a stage) and count
again in the verdict. Refused: `--from` without `--warm`, an unknown stage, a stage after the one that failed last time,
another warm session or mode. A full warm run whose first stage is `fresh` refuses games an earlier smoke used
(`dskit warm relaunch`, or `--from FIRST` when you know they stand where it starts). The stages of `bosses`: replay mode
`room` (fresh), `replay_start`, `roles`, `hits`; campaign `candidates`, `roles`, `hits`.

**Soft requires** (`live.require(name, value, essential=False)`). With `--soft` (`DSKIT_SOFT=1`; the default in a warm run;
`--strict` or `DSKIT_SOFT=0` turn it off) a failed non-essential require is recorded (`soft_failures`) and the run goes on, so
one run finds every independent problem; the verdict still fails. Essential (blocking) requires stop the run: what the next
steps cannot do without. In `bosses` the blocking ones are `room_entered_both`, `replay_catchers_both` or `boss_battle_both`,
`one_owner_one_visitor` (the hits need the owner) and `equal_initial_health` (the expected lives start there); the soft ones
are `replay_fact_12_both` or `campaign_not_replay_both`, and `hit_converged_sN`. The setup's requires (`server_listening`,
`in_world_sN`, `both_shown`, `warm_alive`) stay blocking. `--dry` lists `stages` and `soft_requires`; with `--warm` also what
the warm run attaches to, runs and keeps (`--from` too).

## Setup or feature: what a failure says

A failed report has `failure`: `setup` when only checks of the setup failed (the launch, or a stage named in
`live.run_stages(.., setup=('setup', 'crate'))`), so the feature was not judged; `feature` in every other case, a crash during
the setup included. The exit code is 1 for both.

`live.ready(NAME, SLOT, at=[X, Y, Z])` requires a Sam a step can start from: in the world with nothing open, not dead or caught, near
the place and standing still. It replaces a fixed sleep after a placement; `ready.NAME` in the report has the seconds and, on a
failure, the last value seen.

Test a mechanism and a natural trigger apart. The default run of a smoke makes the event happen (the game's own call, an exact
placement) and judges what the mod does with it. A run that waits for the game's AI to act is a chance: give it its own setting, run it
several times and report how often it acted.

## Faster waits and launches

- `group_live.until(pred, secs)` without a step asks a cheap predicate (a log read) again after 0.25 s and an expensive one (a
  native reader, a `ds` call) after about as long as it took (at most 2 s). An explicit step is kept.
- `live.wait_ui(slot, predicate, secs)` returns at the first `UI state:` line the predicate accepts: one line on request, then
  only the new part of the mod log (the mod logs every change four times a second with `virtual_pad`).
- The `bosses` pad scripts end their last wait with the mod's `waitui STATE MS` (the terminal open, the load after the room's
  OK, a cutscene or loading screen gone). It waits at most the same time but is over as soon as the game shows the state;
  `PAD script FAILED` then means "not within MS", read as before. `BOSSES_WAITUI=0` puts the fixed waits back. Both copies
  enter the private room and go through the replay's load at the same time.
- `Live.setup` launches the copies one after the other (s1, then s0 once s1 says `AUTO in game`). `DSKIT_PARALLEL_LAUNCH=1`
  launches and loads both at once, only for configs where the games do not both sign in to a server. With both signing in at
  once, s1 takes a Steam ticket answer meant for s0 while still on its loading screen (`ONLINE login task state 6 ... sign-in
  asked`, then signs in again), stays at `UI state: paused flags=Setup+SystemPause page=7:ui_loading_screen_menu_view` and
  never plays, so `both_shown` fails: its `AUTO in game` came at 10 s, before the load ended. One after the other, the second
  sign-in knocks the first game back only once it plays, which the mod puts right (one `knocked back` line in s1).
- The standard ending stops the two slots at once (one slot's launches newest first) and runs the real-save compare with its
  settle wait beside both slots' verify, then both `ep1` restores. `DSKIT_SERIAL=1` runs everything one after the other. The
  checks are reported in the same order either way.

## Warm probes

A cold `dskit probe` pays savebase and config, the launch and load, and the standard ending every time. A `labcmd` probe of 11
commands took 321 s: about 30 s before the launch, about 100 s launch and load, about 60 s of commands and 125 s for the
ending (stop, the 30 s save settle, both verifies, `ep1`). A warm probe pays only the commands, plus about 10 s (alive, crash
log, one UI read, the reset).

```sh
LABCMD='spawn mule 2 1160 300;sleep 20'  dskit probe labcmd p1 --keep      # cold run; s0 stays up afterwards
LABCMD='spawn mule 2 1160 300;sleep 20'  dskit probe labcmd p2 --warm      # on the kept game: Esc out, reset, commands
LABCMD='...' dskit probe labcmd p3 --warm --reset 'mreset'       # another reset for this run (none: no reset)
dskit warm status                                                # warm .. probe game s0 p1-labcmd, N probes
dskit warm down                                                  # the standard ending once, the lock free
```

- **`--keep [--idle MIN]`**: the cold run as before, but at its end, when the game is in the world, alive and wrote no CRASH or
  HANG record, it stays up as a warm session of kind `probe` (`<state>/warm/session.json`: the game's run tag, the baseline,
  the config the probe added, s0's clean config and s1's for `warm down`). dskit's live lock (its open fd, `DSKIT_LIVE_FD=9`;
  `locked()` leaves the new holder text alone) goes to `warm.py`'s holder, exactly as for `warm up`: other live commands get BUSY
  (exit 3) with `SESSION warm probe session TAG (N probes, ..)`. After `--idle` minutes (default 30) with no probe the holder
  runs `warm down` itself. A dead or faulted game, or an interrupted run, is not kept: the standard ending runs as for a cold
  probe. `--keep` is refused while any warm session is up.
- **`--warm`** (also `DSKIT_WARM=1`): no savebase, config, launch, stop or ending. It takes the session's use lock (BUSY, exit
  3, while another probe or smoke uses it) and checks the session is up and held. Then: `back in the world` (the mod's `UI
  state:`; Esc while a menu or pause is up, a wait while a load or cutscene runs), the reset hook (step `reset`), the steps; at
  the end the between-probes check (alive, no new CRASH or HANG record in the game's crash log). A game that died or faulted
  marks the session `broken`: later warm probes refuse, and `dskit warm down` ends it.
- Report: `mode: warm`, and `warm` (session, launch_tag, reset, extra_config, fault_records_before, status_after).
  `saves_unchanged` and `verify_sN` are read at `dskit warm down`. Pictures: `LAUNCH-TAG-NAME-PIC.png` (for example
  `p1-labcmd-p2-labcmd-end.png`). A refused or BUSY run removes its `.log`, so the tag stays free.
- **Refused** (exit 2, nothing sent): a probe without a warm mode (`Probe(..., warm=True)`; today only `labcmd`: the others'
  steps assume a fresh load); another baseline than the kept game's; a config key the probe sets that the game lacks or has with
  another value, or a key the probe removes that the game has (keys the game has and the probe does not set are fine and
  listed as `warm.extra_config`); fast timers asked of a game without them. The message gives the way out: `dskit warm
  down`, then `dskit probe NAME TAG --keep`. A probe may also run on a group warm session's s0 when its config fits (`labcmd`
  sets only `puppet_probe`, which group configs have).
- **The reset hook** is generic: `Probe(reset=[LINE, ..])` or a function of the probe; `--reset 'LINE;LINE'` or `PROBE_RESET`
  replace it, `none` turns it off. A LINE is a lab line (`probekit.lab_line`, `LABCMD`'s syntax): `VERB ARG..` to
  `puppet.cargo`, `FILE.VERB ARG..`, `ride goto X Y Z`, `pad A|B`, `sleep S` or `shot NAME`. Each is recorded with the
  lab-prefixed lines it got and never ends the run. The `labcmd` reset is `despawn all` (the spawn registry gives every group
  back), then its own `LABCMD_AT` goto; with the mod's `mreset` use `--reset mreset`. Not undone by `despawn all`: god mode,
  crowd stand-ins (`puppet.double crowd 0`), weather, a sitting Sam, cargo.

## Hot reload of the feature module

`dskit reload SLOT TAG` swaps the mod's reloadable feature module (`mod/modfeat.cpp`, [design](../../../docs/design/hot-reload.md))
into a copy that is already running, in seconds instead of a relaunch (a cold relaunch takes about 5 minutes). Only the
feature module reloads; a change to `mod.dll` needs a relaunch.

- It builds `mod/build/modfeat.dll` with a fresh build text (`kYYYYmmdd-HHMMSS`). The build is skipped when the module's
  sources (`MODFEAT_SRC`, headers, `mod/Makefile`) and `mod/build/modfeat.dll` match the last staged build stamp
  (`mod/build/.modfeat-stamp.json`; `DSKIT_REBUILD=1` forces a rebuild).
- It copies the module into the copy's mod folder as `modfeat-<build>.dll`, writes `puppet.cargo` (`reload
  modfeat-<build>.dll <stamp>`) directly, polls only the newly appended bytes of the mod log every 0.1 s for `FEAT
  loaded|reloaded ... build <build>`, and performs one alive and crash-log fault check at the end.
- Exit 0 on pass; 1 on `FEAT reload failed`, no answer, a dead game or a new CRASH or HANG record; 2 on usage or a copy that
  is not running. `--no-build` sends what is built; `--timeout S` (30).
- One JSON line per reload goes to `<evidence>/reload-TAG-sSLOT.jsonl`, with `steps` (start, hash, make, stage, send, answer,
  alive, faults, total, seconds each); the result line prints them.
- No launch, deploy or lock: it works on a probe's or a warm session's copy. TAG is that copy's launch tag (`kp4-labcmd` for
  `dskit probe labcmd kp4`; `dskit warm status` shows it), not a new tag. The copy needs `puppet_probe`, and `mod.dll` plus
  the lab proxy built from a checkout with the feature module (deploy them first).
- The module's own verbs: `feat ver`, `feat after S CMD`, `feat every S N CMD`, `feat timers`, `feat cancel`, `feat peek`,
  `feat patch`. The loader's: `reload [NAME]`, `featunload`, `featstatus`.

**Speed.** A kept copy reloaded in 3.5 s (make 2.5 s, stage 0.4, send 0.1, answer 0.2; the mod: `FEAT loaded` in 127 ms);
`--no-build` took 0.9 s, and unchanged sources after a touch 1.0 s (build skipped). Where time went before, measured
game-free:

- The end fault check globbed and stat-ed every `crash-*.log` of s0's data folder (1911 files over the Windows drive: 6.5 s).
  It now reads only this run's `crash-<stamp>.log` from its size before the command (0.01 s).
- The build passed a fresh `MODFEAT_BUILD` text in the compiler flag, so the object cache (`tools/objcache.py`) missed all 16
  of the module's objects every time (12-15 s; `spawners.cpp` alone 11-13 s). The module is now built with a fixed
  placeholder text (`reload.PLACEHOLDER`, 16 bytes) and each staged copy gets a fresh `kYYYYmmdd-HHMMSS` written over it. The
  stage is refused, and the old build used, when the placeholder is not in the DLL whole and alone.
- Measured: unchanged sources 0.05 s (skipped), `modfeat.cpp` edited 2.5 s, `bossapi.cpp` 3.0 s, `spawners.cpp` 12.3 s (that
  one file's compile); `--no-build` against a fake copy on the Windows drive 0.77 s (stage 0.38: the profile's
  protected-path check and the 5 MB copy; send 0.13; answer 0.11 with a 16 ms fake tick; alive 0.10; faults 0.01).

Tests: `tests/test_reload_kit.py`.

## Fast timers

`dskit smoke NAME TAG --fast` (or `DSKIT_FAST=1`), `dskit warm up TAG --fast` and `dskit probe NAME TAG --fast` run the
test-only fast timers of the mod checkout ([reference](../../../docs/reference/fast-timers.md): `"test_fast_timers": true` in
`mod.json`, `openstrand-server --test-fast-timers`; off by default; release builds refuse both). Polling waits end sooner;
fixed sleeps stay. `fast.py`:

- **Config.** `ds.py`'s `launch` puts the key in the copy's `mod.json` (the mod reads it once, at launch). `group_live` smokes
  also write it in their configs, so a warm session's `deltas` carry it. After the run dskit takes a key left alone in a
  `mod.json` out again (`fast.py restore`: only when it is the only difference from the clean config).
- **Server.** Every `openstrand-server` the run starts gets `--test-fast-timers`: `group_live` (`server_args`; `fast_server_on`
  requires the server's `TEST-ONLY --test-fast-timers enabled` line), `Runtime.spawn`, and every other smoke's start of
  `openstrand-server.exe` through `kitenv` (`fast.install()`, only with `DSKIT_FAST=1`).
- **Preflight.** `fast.py preflight` refuses (exit 2) when the checkout's `config.cpp`, its built `mod.dll` or
  `openstrand-server.exe`, or the `mod.dll` deployed in s0 and s1 does not know the switch (an older mod would refuse the
  unknown key).
- **Report.** `fast_timers` (`on`, the key and flag, `timers`: what gets faster for this smoke, `conflict`) in the JSON report
  (`group_live` smokes set it themselves; dskit stamps the others, or prints `FAST_TIMERS {..}` when the output has no JSON).
  The PASS or FAIL line says `(fast timers)`; `--dry` shows it.
- **Warm.** `warm up --fast` records `fast` in the session (`dskit warm status`: FAST TIMERS). A relaunch stays fast. A smoke
  asking `--fast` of a session without it is refused (server arguments); a plain smoke on a fast session is reported fast.
- **Refused** (`fast.CONFLICTS`; `DSKIT_FAST_FORCE=1` runs it anyway): `rescue`, whose `second_refused` asserts the 10 s
  one-transfusion window (1 s with fast timers).

What gets faster (`fast.TIMERS`; waits that poll end sooner, fixed sleeps stay):

| Smoke | Change |
|---|---|
| `groupextras` | The delivery board's GET every 10 s becomes 0.2 s (`board_answers` at its first look); chat and colours |
| `together` | `route.together` asks; the countdown and native rankings are unchanged |
| `lostcargo` | The lost cargo poll, 10 s to 0.2 s |
| `contracts` | Strand notices, 5 s to 0.2 s |
| `mappins` | Refresh, 20 s to 2 s |
| `supply` | Settle, 10 s to 1 s (its fixed 10, 12 and 20 s sleeps stay) |
| `wasted` | Wear refresh 20 s to 1 s, grace 60 s to 2 s |
| `groupcarry` | A carry is lost after 3 s instead of 20 s |
| `linked` | A full exchange every 10 s instead of 600 s |
| `signals`, `pings` | Call-out gaps, 8 s to 1 s |
| `fights2`, `bosses` | Hand-off and rejoin waits |
| `signs`, `parked`, `handover`, `groupload`, `zipline`, `livebuild`, `groupenemies`, `levels`, `rain`, `serverworld`, `orders`, `groupbt`, `ui`, `strand`, `online`, `debugmenu` | Their polling waits |

Unchanged, because they are game clocks: the lockers find clock (`findMissions` every 600 and 1200 s, so `lockers` still
needs `arrive_again`), the paver request (`grouproads`' `gave` waits up to 300 s as before), rankings (300 s), the strand
contract send and update, and wasted cargo requests. Test: `tests/test_fastkit.py`.

## Fast source verify

`verify_sources` used to take about 25 s per call: 158 files over the 9p drive mount, about 2 ms per stat, 8,980 stats and 3.5
s of hashing. It now takes 3 to 4 s:

- Each file is stat-ed once (the source by the inventory walk, instance files by one `lstat`). The identity test compares
  `st_dev` and `st_ino` of those stats, as `samefile` does.
- The stats and the hashing of the pinned files run in threads and overlap. Loop-invariant `safe_destination` calls moved out
  of the per-file loop, and a linked instance file is not hashed again (same inode as the source, whose hash is compared to the
  pin).
- Every check stays: the hash of every pinned file (so a same-size write through a link with the mtime put back still fails),
  link counts, inode and device, private copies hashed, and the redirect deployment.
- No hash cache across runs: metadata cannot prove a same-size write. A native Windows Python stats 40 times faster, but its
  inodes are not shown to equal WSL's, so the kit does not use it.

`prepare_instances.py --verify-group S0 --verify-group S1` (or `verify_group(states, profile)`) verifies the pair with one
shared source scan. The group smokes' ending does the same, and `deploy-mod` verifies the pair once before touching either. The
other smokes' per-slot `--verify` loops still work and are just faster. `DSKIT_SETTLE` defaults to 0.

The ending's stops run at once and are identity-only (`ds.py stop --defer-verification`): the grouped source scan and the
real-save compare run once after every copy has stopped, so a teardown never runs two installation scans concurrently (a 1 MiB
digest could fail with Errno 12 while two games exited). A standalone `ds.py stop` still verifies and compares in the stop.
If the grouped scan itself fails, the per-copy fallback then runs one copy at a time, so the failure stays attributable
instead of repeating the concurrent scans that failed together in the F1 turnpark run (both verifies false while the copies
and real saves were unchanged). Test: `tests/test_fastkit.py` (`test_a_failed_grouped_verify_falls_back_to_one_scan_at_a_time`).
