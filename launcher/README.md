# launcher: Windows launcher (`openstrand.exe`)

Native Win32/C++17 launcher for OpenStrand: Play, Saves, Challenges, Jobs, Settings and About tabs, group server hosting and
joining, player keys, Server owner controls, test saves, proximity voice chat, diagnostics export and Setup install
logic. For contributors.

## Build and test

```sh
make -C launcher all
make -C launcher test
make -C launcher voice-test
make -C launcher challenges-test
make -C launcher jobboard-test
make -C launcher update-test
make -C launcher publiclist-test
make -C launcher padnav-test
make -C launcher theme-test
make -C launcher options-text-test
make -C launcher ids-test
make -C launcher owner-rules-test
make -C launcher playthroughs-test
make -C launcher playflow-test
make -C launcher settings-test
make -C launcher crashcard-test
```

## What main.cpp holds, and what is portable

`main.cpp` is the window program (Windows only). The parts that need no window live beside it and are tested on Linux:
`settings.h` (the scalar values of launcher.ini kept in one `Values` object, the pairs written, a save that never
rewrites an unreadable file, tested by `settings-test`), `diagnose.h` (the diagnostics header and the exporter's command line),
`crashcard.h` (which files show that the game crashed, the newest one and whether the player has been told: the crash notice on **Play**, tested by `crashcard-test`), and `swallow.h`: a failure the launcher carries on after (an empty catch, an ignored result) calls `logSwallow(where, e)`
and leaves one line in the launcher's log ("<where> failed (carried on): ..."; the same failure at the same place is written once).
The window program points the sink at its log when it opens it.

## The drawn face

What the player sees is drawn by Dear ImGui with Direct3D 11 in one window. It has no logic of its own:

- `face.h`, `face.cpp`: what is drawn, from a `Scene` (the page, windows over it, a question, the home screen, the screen while the
  game runs) to a list of `Act`s (a click, typed text, a choice). No Windows header: `make build/face-shot` builds a program that
  draws the same screens into a picture on Linux (`build/face-shot home OUT.ppm FONTS/`).
- `face_win.h`, `face_win.cpp`: the window, the device, the controller and the frame timer. Slow frames behind other windows, and four
  a second while the game runs.
- `main.cpp`: `faceScene()` reads the launcher's controls and `faceDid()` does to them what the player did. The window with the controls
  stays hidden and holds every text, choice and rule, so a new option still is one `control(...)` and one `place(...)`. `say(...)` asks and
  tells in place of `MessageBoxW`; `focusOn(...)` in place of `SetFocus`.
- `setup_window.h`: Setup's window (`--setup window`), see [the installer](../docs/reference/installer.md).

`--classic`, a screen reader, Windows' high-contrast mode, or a PC without Direct3D 11 show the controls themselves, as below.

## Look of the controls

The launcher is dark and uses the project's brand colours (the join page's tokens, `docs/join/index.html`). `theme.h` and
`theme.cpp` hold the portable part: the palette (dark, light, and the system colours in Windows' high-contrast mode),
the contrast helper, the spacing and type scale, the DPI arithmetic and the reading of a status sentence as an error,
a caution or a result. `theme_win.h` draws with them: the dark title bar (DWM, where Windows has it), the fonts at the
window's DPI, the colours of text, edits and lists (`WM_CTLCOLOR*`), buttons and options (`NM_CUSTOMDRAW`: the controls
keep their own text, state and ids, so screen readers and automation read what they read before), list and drop-down
rows (owner draw with the strings kept), the tab strip, the header band with the logo (a PNG resource drawn with GDI+),
the scroll bar of a page taller than the window and the frames around fields. `theme-test` checks the brand tokens, the
contrast of every text and background pair (4.5:1, 3:1 for disabled text) in all three palettes, the scale arithmetic
and the status tones, and kills 8 mutants. The app icon is `assets/openstrand.ico`, built from `docs/assets/openstrand-icon.png`
by `python3 tools/make_icon.py` (`--check` for a stale file); Setup carries the same icon.

Pages are laid out in logical pixels (96 DPI) as a column of rows (`layoutPlay` and its siblings in `main.cpp`); `place`
scales them, scrolls a page that is taller than the window and keeps each field inside its frame. A new option is a
`control(page,id,...)` in `buildControls` and one `place(...)` row in its page's layout function: a taller page scrolls.
One primary button per page (`ui::role(child(id),ui::Role::Primary)`); `setHelpText` fills the strip at the foot of the page.
The manifest (`launcher.manifest`) asks for Common Controls 6 and per-monitor DPI. A test copy (`--dev-direct`) reads `OPENSTRAND_UI_DPI`
(for example 144), `OPENSTRAND_UI_HIGH_CONTRAST=1` and `--ui-preview NAME` (a pop-up or page state without a server).

## Server owner window

The window has two sections. **Players and waiting** lists the players and what waits for the owner. **Rules** lists every rule of
the server by topic (`owner_rules.h`, `owner_rules.cpp`): a readable name, the value in words and the server's own key quietly at
the end; selecting one shows what it does, what each allowed value means, the preset's value and any warning, and the field that
fits it (a drop-down for fixed choices, a number with its range, text for a rule this launcher has no words for). A preset is
chosen from a drop-down with a sentence on what it does and is confirmed before it replaces the rules. `owner-rules-test` reads the
server's policy code (`world/world.cpp`, `setPolicy`) and fails when a rule has no name and explanation here or the allowed
values or range differ, and kills 4 mutants. The calls and their format are `owner.h`'s, unchanged.

## Updates

`update.h` and `update.cpp` hold the update check: version precedence, the release list, the choice, the daily limit,
the checksum file and the download over a `Fetch` function. `update_win.h` supplies the WinHTTP `Fetch` and the
background thread; `main.cpp` binds them to the **About** controls. `update-test` runs without a network and kills 20
mutants. The [Windows update-chain test](../docs/reference/release.md#windows-update-chain-test) exercises release assets
and Setup together. See [Automatic updates](../docs/reference/features/auto-updates.md).

## Public servers list

`publiclist.h` and `publiclist.cpp` hold the portable core: the directory address setting, the list and its validation
(the directory's own limits), the ping, the order and the join session. `publiclist_win.h` supplies the WinHTTP request
and the parallel pings; `main.cpp` binds them to the **Public servers** choice on **Play**. `Session::listed` carries a
listed server's ports and prefix through `worldPort`, `relayPort` and `worldPrefix`. `publiclist-test` runs without a
network, checks the row rules against `directory/protocol.cpp` and kills 18 mutants; `publiclist-socket-test` runs a
real directory and server. See [Public servers list](../docs/reference/features/public-servers-list.md).

## Controller navigation

`padnav.h` and `padnav.cpp` hold the portable core: the pad mapping and repeat timing, the page order, the focus
movement over control rectangles, what each button does in each scene and the on-screen keyboard. `padnav_win.h`
(XInput loaded by name, control queries, the focus frame) and the `pad*` functions in `main.cpp` are the thin Windows
glue, compiled with the launcher and not run by any automated test. `padnav-test` runs without a window and kills 17
mutants. See [Controller navigation](../docs/reference/features/launcher-controller.md).

## Jobs tab

`jobs.h` and `jobs.cpp` hold the server calls, shared `mod/jobs.*` DSJ1 validation, policy gates and next-launch queue.
`main.cpp` binds them to the Jobs controls. The server supplies rule summaries and accepts idempotent like/unlike
requests. Browsing does not request publishing permission; a queued job requests a run-only token unless publishing
is separately enabled. The launcher reuses the running game's token when browsing a server without player keys.

The queue is kept in `launcher.ini`, tied to the server id, and checked against freshly read rules before launch.
The existing mod config `jobs` (off by default), `job` and `job_mode` load the selected paste string once at startup.
A successful group launch clears the launcher queue; a failed launch keeps it. Solo launches leave it
queued. Queuing loads a job; it does not start a run. See [Jobs](../docs/players/jobs.md#launcher-jobs-tab).

`jobboard-test` covers the core, real server sockets and one mutant for each new protection. Live acceptance must
show tab navigation, clipboard import/copy, sorting and filtering, persistent likes and unlike after refresh, hidden
forbidden modes with a reason, and one queued job loaded on the next group launch but absent from the following one.

## Play page and playthroughs

`playflow.h` and `playflow.cpp` hold the portable rules of the Play page: what **Host a game** starts (an earlier launcher.ini
that chose the retired two-player lobby, or wrote `group`, is read as any other and its keys are left in the file), which save a join uses, the words, and what a shared-story host sends. The
Playthroughs window and the join and share glue are in `main.cpp` (`playthroughsView`, `joinStory`, `downloadStory`,
`shareTick`). `playthroughs.h` is the store. `playflow-test` runs against the real store and the server's own code and
kills 11 mutants. See [Playthroughs on the Play page](../docs/reference/launcher.md#playthroughs-on-the-play-page).

## Documentation

- **Players:** [Using the launcher](../docs/players/launcher.md), [Co-op saves and test saves](../docs/players/test-saves.md),
  [Proximity voice chat](../docs/players/voice.md).
- **Engineering reference:** [Launcher reference](../docs/reference/launcher.md),
  [Proximity voice chat reference](../docs/reference/voice.md),
  [Shared diagnostics](../common/README.md).
- **Verification:** [Core, launcher, voice and proxy verification](../docs/verification/launcher-proxy.md#launcher).

## Where sections moved

Source comments cite section titles of this file's earlier version:

| Former section | Now in |
|---|---|
| <a id="play"></a>Play (the two-player lobby is retired: Host a game, Join a friend, Public servers, Play solo) | [launcher.md](../docs/reference/launcher.md#generated-config-and-solo-play) |
| <a id="shared-world"></a>Shared world (retired with the two-player lobby; a group server hosts the world) | [launcher.md](../docs/reference/launcher.md#generated-config-and-solo-play) |
| <a id="a-group-on-one-server"></a>A group on one server | [launcher.md](../docs/reference/launcher.md#group-play-on-an-openstrand-server) |
| <a id="player-keys"></a>Player keys | [launcher.md](../docs/reference/launcher.md#group-invite-dsg--player-id-and-player-keys) |
| <a id="server-owner"></a>Server owner | [launcher.md](../docs/reference/launcher.md#server-owner-window-and-headless-cli-ownerh-ownercpp) |
| <a id="your-colour"></a>Your colour (removed) | [launcher.md](../docs/reference/launcher.md#choices-my-strand-who-i-see-and-collections) |
| <a id="challenges"></a>Challenges | [launcher.md](../docs/reference/launcher.md#challenges-tab) |
| <a id="diagnostics-for-a-bug-report"></a>Diagnostics for a bug report | [launcher.md](../docs/reference/launcher.md#diagnostics-and-session-logs) |
| <a id="session-diagnostics"></a>Session diagnostics | [launcher.md](../docs/reference/launcher.md#diagnostics-and-session-logs) |
| <a id="setup"></a>Setup | [launcher.md](../docs/reference/launcher.md#setup-integration) |
| <a id="steam-and-data"></a>Steam and data | [launcher.md](../docs/reference/launcher.md#steam-launch-launcher-ticket-and-data-layout) |
| <a id="test-saves"></a>Test saves | [launcher.md](../docs/reference/launcher.md#test-saves-pack-format-and-cli) |
| <a id="game-free-checks"></a>Game-free checks | [testing.md](../docs/contributing/testing.md#launcher-launcher) |
| <a id="live-check-operator-only"></a>LIVE CHECK | [launcher.md](../docs/reference/launcher.md#live-check-procedure) |
| <a id="first-live-run-of-the-steam-path-2026-11-17"></a>First live run of the Steam path | [launcher-proxy.md](../docs/verification/launcher-proxy.md#first-live-run-of-the-steam-player-path) |
| <a id="remaining-standard-work"></a>Remaining standard work | [launcher.md](../docs/reference/launcher.md#remaining-standard-work) |
| <a id="proximity-voice-chat-group-play-opt-in"></a>Proximity voice chat | [voice.md](../docs/reference/voice.md) |
