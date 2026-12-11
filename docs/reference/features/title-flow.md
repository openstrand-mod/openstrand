# Title flow

Test copies and players can reach a named save without menu input, skip the boot logos, wake a private room in the lab,
and opt into synchronized shared-playthrough title flow (synchronized New Game coordination and Continue/Load gating on
the title screen). Engineering reference. Paths are relative to the repository root. Configuration:
[configuration.md](../configuration.md). The server side: [server-api.md](../server-api.md#world-events) (event kind
`titleflow`). Status: In development, see [STATUS.md](../../../STATUS.md).

The title load `0x142624A70`, the boot-logo skip (splash page update), `WakeupPrivateRoomStateById` `0x1433CA730`, and
the title-wait / synchronized New Game design come from Stranded Together (TrollTaylor/stranded-together@937adbe,
`native/mod/quickstart.cpp`, `title_wait.cpp`, `newgame_together.cpp`, `room_together.cpp`), re-made for N-player server
authority. Credited in [CREDITS.md](../../../CREDITS.md).

Configuration (all off by default so the existing launcher, title menu and per-player saves stay unchanged unless
opted in):

- `auto_load` (`"TYPE INDEX"`, empty off; paced like `auto_continue`)
- `skip_logos` (bool, false; needs `game_thread`)
- `title_flow` (bool, false; opt-in shared-playthrough title coordination; needs `game_thread`, `online_server`, `strand_token`)
- `title_flow_apply` (bool, false; installs the Continue/Load gate detour on `0x142624A70` and applies released loads; needs `title_flow`)
- `title_flow_session` (string, `""`; optional cohort name hashed to a 52-bit session key, empty uses default key `1`)

Lab verbs: `titleload TYPE INDEX`, `roomwake ID`, `titleflow status|observe [on|off]|ready [DIFF]|newgame [DIFF]|gate|allow [continue|any|TYPE INDEX]|cancel`.

## What it does

- **`auto_load`** calls the game's title load `0x142624A70(app, type, index)` with the static application object
  `image+0x7BE6330` (only while `GameModule` at `image+0x7BE6318` is null, matching `Application_sExportedContinueLastSave`
  `0x142642A00`) every 2 s from 5 s after start until the porter is in the world.
- **`skip_logos`** patches the splash page's update (vtable `0x3E94988` slot 14): in its first update (state 0, next 1,
  no settings-reset dialog) it does the game's own skip (`SetFocus` `0x141B4E7D0`, `PageFinished` `0x141B1EB60`) once.
- **`roomwake ID`** calls `0x1433CA730` (sets the room record's wake bit and starts its flow); from the open world it
  does not load the room (that needs the area change).
- **`title_flow` and `title_flow_apply`** coordinate players on the title screen (`TitleMenu`, `SaveDataLoadMenu`, and
  in-title confirmation dialogs) through `/coop/events` kind `titleflow` (`world/orderflags.h`):
  - **Server rules:** gated by `story_save=on` and `cargo=on` (off on `public` and `solo` presets); when the server has
    an owner, only the owner may post leader phases (`StartNewGame`, `GateLoad`, `AllowLoad`); monotonic nonce check
    rejects stale replays (`409`); identical repeats refresh expiry (`60 s`) idempotently; kick/ban clears entries. A
    change of the server's process epoch (a restart) makes each game forget the peers, the owner it had seen and its
    local title phase, then start the flow again under the same opt-in and session key.
  - **Continue/Load gating:** with `title_flow_apply`, a 6-byte `Rel5` detour on `0x142624A70` (`push rsi; push r12;
    push r15`, pinned) checks `titleflow::checkLoad`. Mod-initiated loads (`auto_load`, `titleload`, authorized group
    loads) pass via thread-local `Bypass`. A refused load returns `0` and an accepted one passes the game's own `1` back
    (the application's continue path at `0x14262C0C0` clears its waiting state on `0`). Outside `title_flow` or once in
    the world, Continue/Load is never blocked.
    While the host holds `GateLoad`, is waiting on an owned server, or has armed `StartNewGame`, guests' Continue/Load is
    refused. When the host posts `AllowLoad`, guests may load either freely (`any`) or the pinned slot (`continue` =
    `(15, 255)` or `TYPE INDEX`), firing at most once per nonce.
  - **Synchronized New Game:** players opt in with `ReadyNewGame` and difficulty `0..4`; the host commits `StartNewGame`
    with a monotonic nonce. Unreadied guests have Continue/Load gated and do not start New Game until they ready.
    Foreign session keys, stale ages (`>= 60 s`), older nonces/stamps, non-leader commands on an owned server, and any
    events after cancel or entering the world are ignored.

## Not yet

- The named-save and splash-skip startup sequence and private-room wake await verification.
- **Native New Game path pinned, automatic entry not enabled:** build 13300582's New Game start is
  `DSUITitleMenuFunction::OnPressAcceptFontSize` (`0x3279DD0`): it queues the start cue `0x3284870` and the root fade
  `0x1B56940`, sets start type `+0x130` = 1, takes the input lock `0x63ED7512`, writes the profile difficulty (type 6)
  and saves the settings. The fade's end runs `DSUITitleMenuFunction::OnStartGameFlowImpl` (script thunk `0x3268FB0`,
  body `0x327B1A0`; RTTI: a method with no arguments), whose New Game branch writes the starting area `"_l000_area00"`
  (`0x32CC050`) and starts the `"ds_world"` asset (`0x3669400`, while `GameModule` is null). This is the narrowed path in
  the partner's `native/mod/title_wait.cpp`, not the New Game button `OnNewGame` (`0x32799F0`, which only opens the
  confirm dialog). `titleflow::newGamePinsDiffer` reads and checks the start, its seven direct call/jump targets, the
  flow end and both calls of its New Game branch (read-only); `titleflow::newGameTitleReady` checks the title-load guard;
  `titleflow status` reports `ng_candidate` and `ng_title_ready`. The live `DSUITitleMenuFunction` instance (`this`) is
  observed only by the opt-in lab verb `titleflow observe on`: it patches the title menu Update's one vtable slot
  (`DSUITitleMenuFunction` vtable `0x3E94BE8` slot 14, `0x3278AB0`) to a stub that records the instance and forwards
  the original call unchanged, calls nothing else, and is never installed by default (`titleflow observe off` restores
  the slot). `titleflow status` reports `ng_instance=1` (address, tick count and age) only while the pinned build (the
  Update prologue and the New Game candidate pins), the title menu context (`GameModule` null and the title page up) and
  a current Update (the recorded pointer still carries the title vtable and updated within 2 s) all hold; otherwise it
  reports `ng_instance=0` and a short reason. `startNewGameNative` still fails closed with the exact missing evidence:
  there is no live call evidence yet (start New Game on the title screen with the observation armed), so automatic
  entry stays off. The partner's MSVC `__try/__except` fault guard has no MinGW equivalent; the observation does not
  rely on it (the existing fault-safe sampler and the vtable dispatcher's own dereference are the only reads), and a
  half-run New Game sequence would still need another guard. Players start New Game on the title screen once
  coordinated. Addresses and reasoning: [game_offsets.md](../../../mod/game_offsets.md).
- The flashback-movie skip is not written.

## Live checks

See [the verification log](../../VERIFICATION.md#shared-title-screen-continue-and-load-gate) for the Continue/Load result.

- A test copy with `auto_load` `0 0` and `skip_logos` true: the log shows `TITLE boot-logo skip installed`, no logos,
  `TITLE auto_load: asked`, and the world. Then `roomwake` with a known private room id and read the log and game state.
- Two test copies on a friends server (`story_save=on`, `cargo=on`) with `title_flow` and `title_flow_apply` true:
  verify `TITLEFLOW Continue/Load gate detour installed`, guest Continue/Load blocked while host holds `titleflow gate`,
  and released once host sends `titleflow allow continue`.
- **Two-copy read-only title menu instance recipe (no input, no New Game):** one kit live session (its live lock is
  machine-wide), the build deployed to both disposable copies, both launched to the title (`auto_continue` off,
  `auto_load` empty; `title_flow` may be on or off). On each copy
  `dskit ds SLOT TAG cmd puppet.cargo titleflow observe on`, then after one frame
  `dskit ds SLOT TAG cmd puppet.cargo titleflow status` (or bare `titleflow observe`): expect `ng_observe=1
  ng_instance=1 ng_this=0x... ng_ticks>0` while the mod's UI line shows page 8 `TitleMenu`, and `ng_instance=0` with a
  reason after the title is left. Finish with `titleflow observe off` and `dskit ds SLOT TAG stop`. The recipe sends no
  `pad.script` input and starts no New Game; arming the observation patches only the one Update vtable slot (restored
  by `observe off`), and the stub records the instance and forwards the original Update so the game continues normally.
  `TITLEFLOW_OBSERVE=1 dskit smoke titleflow TAG` checks both title instances, guest invalidation after
  Continue and disarming on both copies.

## Tests

- `mod/storysmall_test.cpp` (`make -C mod storysmall-test` with 21 mutants: spec parse, splash decision, title UI
  classification, Continue/Load gate decisions, `0x142624A70` detour trampoline/restore on fake memory, N-player
  coordinator idempotency, stale/foreign/non-leader/in-world guards, server-epoch reset, native New Game candidate
  pin/readiness and fail-closed, and the title menu Update vtable/prologue pin plus the observation's pinned-build,
  title-context and current-lifetime checks).
- `world/story_events_test.cpp` (`make -C world build/story-events-test` and `world/test_mutants.py story_events_test.cpp`
  with 12 `TITLEFLOW_*` server mutants).
- `mod/groupevents_test.cpp`, `mod/labverbs_test.cpp`, `mod/unit.cpp` (`CONFIG_TITLE_FLOW*` mutants).
- `dskit smoke titleflow TAG` (`tools/dskit/kit/titleflow_smoke.py`; plan: `dskit smoke titleflow TAG --dry`): two
  copies on the title screen, a friends server with `story_save=on` and `cargo=on`, both with `title_flow` and
  `title_flow_apply` on; the guest's Continue through `pad.script` refused while the host holds `titleflow gate`, then
  the world after `titleflow allow continue` (`TITLEFLOW_RELEASE=any` instead releases the guest's own second
  `pad.script` Continue). Its `--dry` plan and fake-game tests are game-free. See the [live checks](#live-checks) for the two-copy result.
