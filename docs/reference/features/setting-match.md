# Setting match

Players in one story with different difficulty see an order play differently; each game says its difficulty and warns when the group differs. Nobody is refused and nothing is changed. Engineering reference. Paths are relative to the repository root. Configuration: [configuration.md](../configuration.md). The
server side: [server-api.md](../server-api.md#world-events) (kind `setting`). Status: In development, see [STATUS.md](../../../STATUS.md).
The idea and the difficulty read come from Stranded Together (TrollTaylor/stranded-together@937adbe, `native/mod/settings_match.cpp`), re-made as a warning for many players. Credited in [CREDITS.md](../../../CREDITS.md).

Configuration: `setting_match` (on; needs the notice token).

## What it does

Every 5 s the difficulty is read from memory as the game's getter 0x142E1EF10 gives it (forced value at `[0x147BF83C0]+0x614/+0x615`, else the profile byte 6; 0..4, else 2) and said (`setting`, key 1) when it changes and every 30 s (`SettingRenewSeconds`). A difference with another player is logged once per change (`SETTINGS ...`).

## Not yet

The read has not been run in a game. Only difficulty (setting 1) exists; other ids are accepted by the server up to 15.

## Live checks

Two games on different difficulty: each logs `SETTINGS setting 1 differs in the group (here N): NAME=M` within 10 s and plays on. Same difficulty: no line.

- **Focused two-copy acceptance (dskit):** `dskit smoke settingmatch TAG` loads one test save in both copies with
  `setting_match` on, one loopback server with friends rules, and reads the native difficulty from each process with the
  new read-only `settingmatch_read.py` (the forced override at `[0x147BF83C0]+0x614/+0x615`, else the profile byte table
  at `[0x147BE6A48]+0x300`, byte 6; no write of any kind). The default run drives no menu: it uses two saves whose
  native difficulty already differs.
  - **Different values** (`SETTINGMATCH_MODE=different`, or automatic when the reads differ): each log must contain
    `SETTINGS setting 1 differs in the group (here N): NAME=M (a warning only: nobody is refused)` naming the other
    copy and its value, with `N` this copy's own value; each token-authenticated `GET /coop/events` answer must carry
    the other player's fresh `setting` event (kind `setting`, key 1, the other value, that player's party and name,
    `own` false). A run that cannot obtain different native values records a read-only capture and skips with the exact
    missing proof: two saves whose native difficulty differs (`SETTINGMATCH_SAVE` with `--per-slot` and expected values)
    or one of the opt-in staging routes below.
  - **Opt-in native New Game route** (`SETTINGMATCH_STAGE=newgame`): both copies boot to the title and walk the game's
    own New Game panels, one observed panel at a time. The focused difficulty option must be an exact label; the run
    chooses Normal on s0 and Hard on s1 by default (`SETTINGMATCH_NEWGAME_TARGET_S0`/`_S1` change that), moves in
    bounded steps and re-reads the focused option after every input, then accepts only when the exact target is focused.
    `settingmatch_read.py` must then read the profile difficulty the native accept wrote, equal to the selected label
    and from the profile source; the normal different-value warning and event checks run on those actual values. An
    unpinned difficulty panel/focus, an unmoved or wrapping list, a missing text-size panel or world, or a read that is
    not the selected target ends as a documented skip naming the exact reason.
  - **Opt-in pause/Cuff Links route** (`SETTINGMATCH_STAGE=ui`): changes one copy through exact
    `System` -> `Options` -> `Game Settings` -> `Game Difficulty` labels and a safe confirm, then re-reads both copies.
    It fails closed as a documented skip if a label, dialog or the profile readback is missing.
  - **Same value control** (`SETTINGMATCH_MODE=same`, or automatic when the reads are equal): both games still relay
    their `setting` events and each receives the other's fresh event, but neither log may contain a `SETTINGS ...
    differs` line for the bounded observation window.
  - **No gameplay mutation by the feature:** the difficulty and its whole read source (forced flag/value or the profile
    byte) must be unchanged before and after the observation, no `SETTINGS` refusal line may exist, both games stay
    alive, and the standard ending compares the real saves and verifies both copies. The mod only reads memory and posts
    events; the only difficulty write is the game's own native New Game accept in the opt-in route, never a kit memory
    write or a setting injection.

## Tests

`mod/storysmall_test.cpp` (book, warning once per change, bad events), `world/story_events_test.cpp`. Kit:
`dskit smoke settingmatch TAG --dry` (the plan; game-free) and `tools/dskit/tests/test_settingmatch_smoke.py` (the plan,
parsers, read-only difficulty decoder, fake two-copy run and mutants).
