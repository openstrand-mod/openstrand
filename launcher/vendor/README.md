# Vendored co-op reference

Copied from [TommoDotCommo/coop-mod-kit](https://github.com/TommoDotCommo/coop-mod-kit)
at commit `edf48385b7929636c0c72a263586374bbe831716` (MIT; see LICENSE).

`coop_invite.h` has one intentional extension to `ci_game_at`: prefix `DS`, product
`Death Stranding`, probe id `DSDC`, and a second prefix `DSG` for the same game: an
invite to a group's server (launcher README, "A group on one server"). The payload
format, codec and recognizer are unchanged. The launcher compiles and runs the
portable invite tests directly; its extra tests exercise the new game's entry.

Only the invite header and its tests are kept. The kit's LAN discovery headers
(`coop_discover.h`, `coop_discover_win.h`), the profile table and their tests were
removed with the two-player lobby they served; the launcher lists its own network
adapters in `launcher/adapters_win.h`. `tests/coop_fake_tailscale.c` stays as a
copy of the kit's test helper.
`docs/join/index.html` derives from the same kit commit and adds the DS scheme.
Future kit updates must preserve that small game-table extension or upstream it.
