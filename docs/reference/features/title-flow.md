# Title flow

Test copies and players can reach a named save without menu input, skip the boot logos and wake a private room in the
lab; a group that plays one shared story gets the shared title flow by default (the host leads the title screen: the
guests' Continue/Load waits for the host, the host's Continue loads their games too, and the host's New Game asks them to
start New Game too). Engineering reference. Paths are relative to the repository root. Configuration:
[configuration.md](../configuration.md). The server side: [server-api.md](../server-api.md#world-events) (event kind
`titleflow`). Status: Experimental (the shared-story flow, live 2026-12-16), see [STATUS.md](../../../STATUS.md).

The title load `0x142624A70`, the boot-logo skip (splash page update), `WakeupPrivateRoomStateById` `0x1433CA730`, and
the title-wait / synchronized New Game design come from Stranded Together (TrollTaylor/stranded-together@937adbe,
`native/mod/quickstart.cpp`, `title_wait.cpp`, `newgame_together.cpp`, `room_together.cpp`), re-made for N-player server
authority. Credited in [CREDITS.md](../../../CREDITS.md).

Configuration (`title_flow` is on by default where the launcher writes `story_shared` (one shared story) and the game has
the server's notice token; a solo game, a group of own stories and a hand-written config without `story_shared` stay
unchanged; the test switches are off by default; the gate is on whenever `title_flow` is):

- `auto_load` (`"TYPE INDEX"`, empty off; paced like `auto_continue`)
- `skip_logos` (bool, false; needs `game_thread`)
- `title_flow` (bool, true with `story_shared`, `game_thread`, a valid `online_server` and `strand_token`, else false; `false`
  turns it off; `true` by hand needs `game_thread`, `online_server`, `strand_token`)
- `title_flow_apply` (bool, as `title_flow`; installs the Continue/Load gate detour on `0x142624A70` and applies released loads;
  on with `title_flow` since the live runs of 2026-12-11 and 2026-12-16, `false` coordinates without the detour; needs `title_flow`)
- `title_flow_session` (string, `""`; optional cohort name hashed to a 52-bit session key, empty uses default key `1`)

Lab verbs: `titleload TYPE INDEX`, `roomwake ID`, `titleflow status|observe [on|off]|adapter|launch [NONCE]|direct [NONCE]|ready [DIFF]|newgame [DIFF]|gate|allow [continue|any|TYPE INDEX]|cancel`.

## What it does

- **`auto_load`** calls the game's title load `0x142624A70(app, type, index)` with the static application object
  `image+0x7BE6330` (only while `GameModule` at `image+0x7BE6318` is null, matching `Application_sExportedContinueLastSave`
  `0x142642A00`) every 2 s from 5 s after start until the porter is in the world. With `auto_continue` also on, the named
  save goes alone: both requests at the title crashed the game while loading.
- **`skip_logos`** patches the splash page's update (vtable `0x3E94988` slot 14, pinned to `vfunc_14`
  `0x3278770` and its prologue): in the pre-logo step (state 0 and next 1 from the page's `OnPageOn`, or state 1 and
  next 1 when the game ran its first update before the slot was patched; no settings-reset dialog) it does the game's
  own skip (`SetFocus` `0x141B4E7D0`, `PageFinished` `0x141B1EB60`) once. It never acts in the dialog (`2`) or logo
  (`3`, `5`, `6`, `7`) states. The slot is patched at startup (`Runtime::init`, before the game's first frame) so state 0
  is caught; installing from the first game-thread tick runs after that frame's UI update and is always at least one
  update late. A refused startup install is retried on the first game-thread tick.
- **`roomwake ID`** calls `0x1433CA730`: it finds the construction record by id (`0x2C57350`, the manager's id hash
  first and its list only on a miss), sets the record's `+0xA8` bit 1 (the wake bit), and calls `0x3411C30`. That call
  starts private-room flow mode 1 only while the mode record (`*(GF+0x10)+8`) is inactive; in a settled room mode 1 is
  already active, so the call is idempotent for the flow and only the wake bit can change. An observable flow start
  therefore needs mode 1 to be inactive, and from the open world the room still does not load (that needs the area
  change). Read-only `roomexit_state` reports the exact record lookup, the `+0xA8` wake bit and mode 1 so an
  already-awake idempotent call is distinguishable from a real wake.
- **`title_flow` and `title_flow_apply`** coordinate players on the title screen (`TitleMenu`, `SaveDataLoadMenu`, and
  in-title confirmation dialogs) through `/coop/events` kind `titleflow` (`world/orderflags.h`):
  - **Server rules:** gated by `story_save=on` and `cargo=on` (off on `public` and `solo` presets); when the server has
    an owner, only the host's game may post leader phases (`StartNewGame`, `GateLoad`, `AllowLoad`): the game signed in
    with the owner key, or on a server without player keys the account `--host-account` names; monotonic nonce check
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

## The default player flow (shared story)

Owner decision 2026-12-16: the shared story groups get the title flow by default, with nothing to press beyond the
game's own title menu. The host is the server's owner (the launcher's hosted server; on a server without an owner no
game leads and nothing is gated). A server without player keys (the Friends preset the launcher starts by default) knows
each game by the account it signs in with, not by the owner key, so the host's launcher also names his game there:
`--host-account` with the Steam account the game signs in as, or `pN` (its player number) for an Epic copy. That game
leads; under player keys the owner key alone decides, as before. (Before v0.4.3 the launcher passed only `--owner`, so
on its default server no game led and each guest loaded its own save.) In `mod/titleflow.cpp` (`Coordinator::step`, `Coordinator::titleLoadSeen`):

- **Guests wait for the host on the title.** While the host's game is on the title (its fresh `titleflow` entry is not
  `Idle`), a guest's Continue or Load is refused (`TITLEFLOW refused title load slot ..: waiting for the host to release
  Continue/Load`). Continue is refused before the title fades (`0x32778f0`; the log says `Continue is held before the title fades`), so
  the menu stays; refused only at the load, as on the Xbox app, the screen stays black until the host continues. A card on the title says
  what to wait for ([overlay](overlay.md)). A guest whose host is in the world, or whose host entry expired (60 s), is free. (Before 2026-12-16 a
  guest that had once heard the owner stayed gated for good.)
- **The host's Continue/Load releases the guests.** The gate records each title load it lets through; the host's own
  load becomes `AllowLoad` (`TITLEFLOW the host loads slot 15 255: the guests are released (nonce N, their games
  continue too)`): the guests' games load their own Continue save (`synchronized load nonce N slot 15 255: asked the game
  to load`). A host's Load of another slot releases the guests to pick their own save. The host's game never re-loads
  itself, and a guest that already loaded is not loaded twice (two title loads at once crashed the game before). The
  release is said through the host's loading screen and withdrawn (`Idle`) once the host is in the world.
- **The host's New Game holds the guests.** A host whose game left the title without any title load and whose world
  module is up (`GameModule` non-null, about 1.5 s after the native accept, long before the opening cutscenes end and the
  porter is in the world) started a New Game: it says `StartNewGame` (difficulty 2) for 5 minutes (`NewGameHoldMs`), and the guests' Continue/Load is
  refused (`synchronized New Game is active`; the guest's log says `Continue/Load gated: start New Game too (or ready, or
  the host cancels)`), so each guest presses New Game on its own title. The mod starts no New Game itself (the native
  dispatch stays the lab's `title_flow_newgame_lab`). After the hold the host's entry goes `Idle` and the guests are free.
- **A New Game together has a playthrough for the joiner too.** When the host plays the shared story but has no save on the server
  yet, a first-time joiner no longer keeps their own story: the host's launcher says its play style to the server (`shared_story`,
  the story save's `host_shared`), and the joiner's launcher makes the group's playthrough for this server empty and plays it
  (`story_shared` on in the joiner's game, so both title flows run). The host's first upload is that same story: a joiner who
  played in it continues their own save, one who did not takes the host's save as before. With the host on "Each our own story", or
  a start rule of "my own always", the joiner keeps their own story as before.
- **Live (2026-12-16):** both parts passed on the default config of a shared story (`dskit smoke titleflow` and
  `TITLEFLOW_NEWGAME_TOGETHER=1`; [the verification log](../../VERIFICATION.md#shared-title-screen-continue-and-load-gate)).
- **Switches:** `title_flow:false` turns it all off; `title_flow_apply:false` keeps the coordination without the gate.
  The lab verbs (`titleflow gate|allow|newgame|ready|cancel`) still work.

## Not yet

- The splash-skip startup sequence and private-room wake await verification.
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
  reports `ng_instance=0` and a short reason.
  The exact pre-accept read on the text-size panel (2026-12-11) is start type `[this+0x130] = -1`, difficulty byte
  `[this+0x131] = 2` (Normal), nonzero cue `[this+0x110]` and fade callback `[[this+0x50]+0xD0]`, and a known-clear
  input lock. The sentinel is pinned statically: both `DSUITitleMenuFunction::ctor_impl` (`0x326F220`) and the title
  page init (vfunc_13 `0x3278430`) write the word `0x02FF` at `+0x130` (`0xFF` = -1 and `0x02` = Normal), and
  `newGamePinsDiffer` checks both instructions. `newGamePreAcceptStartType` accepts only -1 as
  pre-accept and refuses start type 1 (the accept) or 3 (another flow). The accept latch is per title instance: an
  `ng_lock_seen=1` left over from an earlier title instance does not block (`newGameAcceptAlreadyLatched`).
  The same opt-in callback observes a normal native New Game accept and flow completion without calling or replaying
  the start: on every Update it reads four fixed fields of the live title instance (`[this]`, `[this+0x130]`, `[this+0xa0]`,
  `[this+0x50]`) and latches the first start type 1 on the pinned title vtable (`titleflow::latchNewGameAccept`). The
  next `titleflow status` then reports `ng_accept=1 ng_accept_this=0x... ng_start_type=1 ng_fade=0x... ng_fade_owner=0x...
  ng_same_instance=1`, the input-lock flag the accept took (`ng_lock=0|1|?` for a read taken during that status, and the
  latch `ng_lock_seen=0|1`), and, once the flow end has started the world module, `ng_world=1 ng_flow_ms=...`.
  The flag is bit 3 (value 8) of `[*(U+game::UIHub::InputLock)+game::UIHub::InputLockFlags]` with
  `U = *(image+game::UIHub::Slot)` (`0x7C00128`): `0x3279DD0` calls `0x300E240(U, 0x63ED7512)`, whose body `0x300E320`
  sets that bit, and the flow end's `0x300E270` clears it. The opt-in Update callback samples it on each title Update
  while `GameModule` is still null and latches a held read; the status read alone is not enough, because a status request
  that arrives after the flow end sees the world module and can no longer reach the (by then released) lock. The latch
  therefore survives the title-to-world transition (`titleflow::latchNewGameLock`). A start type 3 (another flow) and a
  normal Continue never latch. The normal launch path (`titleflow launch`) and automatic synchronized New Game stay
  fail-closed at `RuntimeProofMissing` (`NewGameRuntimeProofVerified` remains false). The explicit one-shot lab verb
  `titleflow direct [NONCE]` is the only path that may call `0x3279DD0` while that proof is missing: it requires the
  disposable `title_flow_newgame_lab` opt-in, an explicit matching nonce in an active `StartNewGame` directive, local
  readiness, the text-size panel, the pinned build, a current observed instance, the -1/0 pre-accept start type, the
  coordinated difficulty byte, nonzero cue/fade and a known-clear input lock, and runs at most once per process.
  `titleflow.cpp` calls it through a MinGW one-shot vectored-exception trampoline (MinGW has no `__try`): a
  first-chance fault inside the game image restores the saved frame and returns to the caller instead of the game's
  crash handler. A fault can leave partial New Game state (for example the input lock still held), so a lab copy that
  takes one should be stopped, not reused. Built and cross-compiled; not yet run live. Automatic and release dispatch
  stay disabled, and the
  read-only observation does not rely on the guard (the Update dispatcher's own dereference of `this`, fixed reads of
  that live object, and the fault-safe sampler for the UI hub's lock flag are the only reads). Players start New Game on
  the title screen once coordinated. Addresses and reasoning: [game_offsets.md](../../../mod/game_offsets.md).
  `TITLEFLOW_NEWGAME_PAIRED=1` (with `TITLEFLOW_NEWGAME=1`, never together with `..._DIRECT`) is the separate paired
  acceptance of this explicit path: both copies walk the same staged panels to their own text-size panel at the same
  difficulty byte; the leader directs the nonce, the unready guest's direct call is refused (`local_not_ready`), the
  guest readies explicitly for the same nonce, then each copy spends one bounded direct call (a second same-nonce call
  is refused) and reports its own accept, input lock and world; neither copy sends the fifth Enter. Automatic and
  release dispatch stay off; the mode is lab-only.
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
- **Two-copy native New Game accept/flow recipe (opt-in, read-only; no automatic entry):** `TITLEFLOW_NEWGAME=1 dskit
  smoke titleflow TAG`: the smoke arms `titleflow observe on` on both copies on the title, then walks the game's own
  New Game panels on s0 through `pad.script` one input at a time. After every input it reads the actual UI state (page,
  focused row and text, open dialog), records it in `newgame_stages`, and sends the next input only when the screen is
  the next stage of the static panel path: title row -> "start a new game?" dialog -> its OK -> difficulty list ->
  difficulty accept -> the difficulty's confirm OK -> text-size list -> text-size accept. That order is the partner's
  `NgtTitleStep` (`none`, `dialog`, `difficulty`, `confirm`, `text_size`, `starting`) and OpenStrand's pinned
  `0x327B4A0` / `0x327A370` / `0x327B0D0` / `0x3279DA0` / `0x3279DD0` path: the difficulty accept opens a second
  (difficulty) confirm dialog, so there are five ENTERs after the DOWN (the row and four more). The earlier four-ENTER script did not observe native accept. It did not capture the final UI panel. The default row is 1 (rows `Title_Continue`, `Title_NewGame`, `Title_LoadGame`;
  `TITLEFLOW_NEWGAME_ROW` overrides it). A dialog that opens focused on Cancel/No is moved with
  `TITLEFLOW_NEWGAME_DIALOG_KEY` (default LEFT; `TITLEFLOW_NEWGAME_DIALOG_TRIES` bounds it). An unrecognized focus,
  stage or screen fails closed before the next input, and `newgame_last_observation` plus `newgame_last_status` keep
  the last screen/status on any timeout (`TITLEFLOW_NEWGAME_STEP_SECONDS`, default 25). Expect on s0 `ng_accept=1
  ng_accept_this=<the title instance seen before the press> ng_start_type=1 ng_fade=0x... ng_fade_owner=0x...
  ng_same_instance=1`, `ng_lock_seen=1` (the callback latches it while the title is still up, so it is also reported
  once the world has started), then `ng_world=1 ng_flow_ms=...`; s1, which presses nothing, reports `ng_accept=0` and
  stays on the title; both `titleflow observe off`. The manual variant is
  the same: arm the observation on both, walk one input at a time with `pad.script`, read `puppet.ui state` and
  `titleflow status` after each transition, and disarm. The panel order and the row are static RE only (not yet run
  live); if a stage fails closed, the saved `newgame_last_observation` names the screen to tune. The default Continue
  gate is unchanged.

`TITLEFLOW_NEWGAME_PREFLIGHT=1` adds a read-only check to the staged manual New Game. Once the text-size
panel is open, the smoke records the native start state, difficulty byte, cue, fade callback and input
lock before pressing Enter, and requires the documented pre-accept state: start type -1 (the pinned
constructor/page-init sentinel), a Normal/coordinated difficulty byte, nonzero cue/fade callbacks and a
known-clear input lock. The separate `ng_lock_seen` latch is historical evidence and is never treated as a
started flow. The synchronized launch adapter stays disabled pending live direct-call evidence; `titleflow
direct [NONCE]` is the explicit one-shot lab path that collects it.

`TITLEFLOW_NEWGAME_PAIRED=1 dskit smoke titleflow TAG` is the paired version (never with
`TITLEFLOW_NEWGAME_DIRECT=1`): every copy arms `titleflow observe on` and walks its own panels to the text-size
screen with the same staged inputs and the same difficulty byte. The host then logs the leader directive
(`titleflow newgame DIFF`); the guest hears `directive=start_newgame#N` but is unready, and its `titleflow direct N`
is refused `local_not_ready` without spending its one-shot proof. The guest sends `titleflow ready DIFF`, which adopts
the leader's nonce, and each copy then sends `titleflow direct N` once (the guest first, while the host's directive is
still local). Each copy's own status must report `ng_accept=1 ng_start_type=1`, the title instance observed before the
walk, `ng_lock_seen=1` and `ng_world=1 ng_flow_ms=...`; a second `titleflow direct N` on either copy is refused
(`lab_proof_used`), and neither copy sends the fifth Enter. Automatic and release dispatch remain off.

## Tests

- `mod/storysmall_test.cpp` (`make -C mod storysmall-test` with 43 mutants: spec parse, splash decision, title UI
  classification, Continue/Load gate decisions, `0x142624A70` detour trampoline/restore on fake memory, N-player
  coordinator idempotency, stale/foreign/non-leader/in-world guards, server-epoch reset, native New Game candidate
  pin/readiness and fail-closed, the title menu Update vtable/prologue pin plus the observation's pinned-build,
  title-context and current-lifetime checks, the -1 start-type sentinel pins and the pre-accept idle classifier, the
  per-instance accept latch (a stale `ng_lock_seen` never blocks), and the native New Game accept/flow observation: the
  start type 1 latch on the pinned instance, first-wins, the instance/vtable guard, the input-lock field
  (`[*(U+0x158)+0x20]` bit 3) and its latch that must survive the title-to-world transition, the flow's world and
  elapsed-time verdict, and the appended status tokens; the explicit one-shot lab dispatch: the proof-gate bypass is
  lab-only, release/opt-in/automatic/nonce/readiness/pin/panel/title-state/difficulty/lock guards still refuse, and the
  adapter spends exactly one explicit call per process).
- `world/story_events_test.cpp` (`make -C world build/story-events-test` and `world/test_mutants.py story_events_test.cpp`
  with 12 `TITLEFLOW_*` server mutants).
- `mod/groupevents_test.cpp`, `mod/labverbs_test.cpp`, `mod/unit.cpp` (`CONFIG_TITLE_FLOW*` mutants).
- `dskit smoke titleflow TAG` (`tools/dskit/kit/titleflow_smoke.py`; plan: `dskit smoke titleflow TAG --dry`): two
  copies on the title screen, a friends server with `story_save=on` and `cargo=on`, both with `title_flow` and
  `title_flow_apply` on; the guest's Continue through `pad.script` refused while the host holds `titleflow gate`, then
  the world after `titleflow allow continue` (`TITLEFLOW_RELEASE=any` instead releases the guest's own second
  `pad.script` Continue). `TITLEFLOW_NEWGAME=1` is the opt-in staged normal-New-Game observation mode (see the live
  checks; `TITLEFLOW_NEWGAME_ROW` selects the row and the smoke reads the screen after each input).
  `TITLEFLOW_NEWGAME_PAIRED=1` is the separate two-copy paired direct acceptance. The pure reader and
  stage classifier is `tools/dskit/kit/titleflow_ui.py`; its `--dry` plan and fake-game tests are game-free. The
  fake-game staged scenario and its mutants (an unknown stage stops before the next input, an unknown dialog focus, a
  missing accept with the last observation saved, another instance, no input lock, no world) live in
  `tools/dskit/tests/test_titleflow_smoke.py`; the paired scenario adds both panels and their matching difficulty, the
  unready refusal, the explicit Ready on the leader's nonce, one bounded direct call per copy, both worlds, and no
  fifth Enter. See the [live checks](#live-checks) for the two-copy results.
