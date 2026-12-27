# Subtitle relay

A followed cutscene or talk shows its subtitles in the game that plays it; the relay shows them in the group's other games too. Engineering reference. Paths are relative to the repository root. Configuration: [configuration.md](../configuration.md). The
server side: [server-api.md](../server-api.md#world-events) (kind `subtitle`). Status: In development, see [STATUS.md](../../../STATUS.md).
The request 0x14361A6C0, remove 0x143618BA0, the text resource layout and the owner path come from Stranded Together (TrollTaylor/stranded-together@937adbe, `native/mod/sub_relay.cpp`, `sub_rules.hpp`, `partner_voice.cpp`), re-made for many players. Credited in [CREDITS.md](../../../CREDITS.md).

Configuration: `subtitle_relay` (on; needs the notice token), `subtitle_relay_apply` (on with `subtitle_relay` since the live run of
2026-12-16; `false` only says this game's lines).

## What it does

The mod patches the subtitle owner's vtable slots (0x3F15240 request, 0x3F15248 remove) to a stub that records the call and then calls the game's function; the lines (text, speaker, mode, two words, a 52-bit hash of the 16-byte key) are said as `subtitle` events (at most 4 per tick). With `subtitle_relay_apply`, a line heard from another player is shown by calling the request with a fake LocalizedTextResource (pool of 32, reference count 0x100000 so the game never frees it); the owner is `[player 0 + 0xD0]`. A line this game plays itself is not shown twice; a relayed remove removes it. Only the sender's text is shown, never run.

The game's subtitle HUD (`DSUISubtitlesHUDLogic`: show `0x30c09f0`, remove `0x30d48e0`) copies the text and keeps the line,
keyed by its 16 bytes, until a remove names that key; the fake resource is not kept. So the mod also takes a relayed line
down itself: after 15 s when its sender's remove never came (a lost event, a player who left; the length follows Stranded
Together's relay), and it forgets the relayed lines when this game leaves the world. A line heard 8 s or more after it was
said is not shown. While this game has lines of its own up, and for 8 s after the last one,
no friend's line is shown, and one that is up is taken down.
None comes up in a scene, a menu or a load of this game's own either. A line that was up here, this game's own or a
friend's copy, is not shown again for ten minutes: every player of a group gets the same radio call when they take the same order.
A line said by a player known to be more than 60 m away (the player list's distance) is not shown: it is for those around them.

The relayed lines stay known while a menu or a load is on, so their remove or the 15 s still take them down. Until v0.11.1 they
were forgotten there, and a line that was up when the map or the pause menu opened stood on the screen for good (live 2026-12-27).

## Not yet

Run live once (2026-12-16, two copies on one PC, a short line said at rest; [VERIFICATION](../../VERIFICATION.md#difficulty-relay-and-subtitle-observation)); a followed cutscene and a talk with many lines are not yet run. Calls that reach the request by a direct call and not by the vtable are not captured. Flashback movies (PlayMovie) are not touched.

## Live checks

Two games, `subtitle_relay_apply` on in the second. A talk with subtitles in the first: `SUBRELAY on`, the lines appear in the second once each and go when the first removes them. Check the first game is unaffected with the patch on and that the second shows nothing when no owner exists yet (loading).

- **Bounded observe-only evidence (dskit):** `dskit smoke settingmatch TAG` runs with `subtitle_relay` on and
  `subtitle_relay_apply` off in both copies. It observes any native cutscene or talk the loaded save plays; it does not
  drive a story path, open a room or record movie facts. With apply off the receiver logs
  `SUBRELAY would show (subtitle_relay_apply is off): TEXT` and must log no `SUBRELAY NAME shown: TEXT` line. The report
  keeps the server's `subtitle` show events (line key, text, speaker, the four words, the other player's party, name and
  age), the would-show lines and the shown lines, and records the exact gap to native replay (the captured native lines
  minus the lines replayed through the game's request; zero with apply off). When no native subtitle is captured in the
  bounded window, the item is skipped with that exact missing proof; the replay path is not claimed.
- **Bounded playback evidence (dskit):** `SETTINGMATCH_SUBTITLE=playback dskit smoke settingmatch TAG` turns
  `subtitle_relay_apply` on in both copies. The readiness line must say the group's subtitles are shown here; each
  replayed line must match the text of one of the other player's own `subtitle` events in that copy's view (never a
  line it played locally or a synthesized text) and appear once. A scene both games play locally is suppressed by the
  relay, so a window with no replayed line is a skip naming that proof, and one with no native line at all is a skip
  naming the save's missing cutscene/talk.

## Tests

`mod/storysmall_test.cpp` (hash, codec, repeat and local suppression; `make -C mod storysmall-test` with mutants), `world/story_events_test.cpp` (validation, limits).
