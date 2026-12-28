# The mod status screen

Design for an in-game screen that says what OpenStrand is doing in this game right now: whether it is connected and to
what, which features are on, what each of them changes in the game, and which ones are not working and why. Engineering
reference for contributors; the player-facing page comes with the feature. Status: Released in v0.3.7 (2026-12-06), Experimental.

- [Why](#why)
- [What the player sees](#what-the-player-sees)
- [Feature health](#feature-health)
- [Texts](#texts)
- [Drawing it](#drawing-it)
- [Also from the same health](#also-from-the-same-health)
- [Config](#config)
- [Tests](#tests)
- [Work, in order](#work-in-order)

## Why

Today a player only learns that a feature is off or broken from the launcher's options (what was asked for, not what
runs) or from the mod log. A feature that turns itself off during start-up says so in one log line and is otherwise
silent: on 2026-12-05 the story case ledger's order cargo creator refused itself for a whole session (another hook had
patched the function it checks), and every case a friend dropped quietly never appeared, with nothing on screen. The
status screen makes that visible to the player, to a tester's report and to the live checks.

## What the player sees

Where the overlay draws, F5 opens the **Mod status** page of the [group menu](../reference/features/group-menu.md) instead; what follows is the screen
without the menu.

A key (`status_key`, F5 by default) opens the screen during play; the same key turns the page, Escape or a fourth press
closes it. It is hidden during cutscenes and loading, like the group panel. Pages:

1. **Summary.** OpenStrand version and build; the server (name, address kind, ping, players online, the group); the play
   mode (shared story, side by side, post-story); the number of problems, in yellow when there are any ("2 problems: see
   the next page").
2. **Problems.** Every feature that is asked for but not working, one row each, in plain words: "Story cases: cannot
   make a friend's dropped case here (the game's cargo function differs). Cases still reach you when you take them." Then
   the features waiting for something ("Shared MULE loot: waiting for the server"). "No problems." when there are none.
3. **On in this game.** The features that run, grouped as in the launcher (Story, Cargo, Players, World, Server), each
   as its title and what it is doing now: "Story cases: 4 cases of Order No. 1 shared, 1 on the ground",
   "Case markers: 1 case marked, 1 map pin", "MULE loot: same item for the group (3 MULEs fixed)". Long groups go on to
   a second page.

Rows use the HUD text the group panel uses (the game's font and colours: white rows, yellow warnings, the game's own
button glyphs); about 12 rows a page at the panel's size.

## Feature health

One game-free module, `mod/modstatus.{h,cpp}`, holds a health entry per config key:

| State | Meaning | Example reason |
|---|---|---|
| `on` | asked for and running | |
| `off` | not asked for (config or launcher option) | |
| `waiting` | asked for, needs something first | no server, not in group play, no story order under way, the world not loaded |
| `unavailable` | asked for, refused to start | a game function's bytes differ, a hook could not be installed, a dependency is off |
| `failing` | running, but its recent actions fail | 36 case creations refused in the last 10 minutes |

Each entry has a reason (one short sentence), the time it changed, a "now" text (what it is doing, from the feature's
own counters) and a failure count over a sliding window. The runtime's existing `... unavailable: <why>` log sites
(about 170) call `health.unavailable(key, why)` next to the log line; the counters the status document already carries
(`group_cases.failed`, `vetoes`, ...) feed `failing`. Dependencies are declared once (case markers need the case ledger,
the hand-in card needs the story panel) so an `off` parent shows its children as `waiting: needs Story cases`.

## Texts

The titles and descriptions are the launcher's (`launcher/options_text.cpp`: key, title, description), so the game and
the launcher say the same thing. A generator writes `mod/featuretext.h` from that table (title, the first sentence of
the description, the group); a test fails when the two are out of step. The problem reasons are written for players
(what does not happen for them, and what still works), not as internal names; the log keeps the technical detail.

## Drawing it

Native, like the story panel: a `mod::hudtext::Panel` on the HUD tap (proven live: HUD text in the game font, button
glyphs, colour markup). No overlay. Known limit: the HUD is not drawn over the pause menu (five tries, 2026-12-05), so
the screen is a play-time screen. A short notice also goes to the game's own notice line once when a feature goes from
`on` or `waiting` to `unavailable` or `failing`: "OpenStrand: Story cases not working fully - F5 for details" (once per
feature and reason per session).

## Also from the same health

- **Status document:** a `health` object (key, state, reason, since, failures) in the mod's status export, so the live
  checks can assert that nothing they rely on is `unavailable` (the 2026-12-05 refusal would have failed the first run).
- **Bug report bundle:** the health table is written into the report the launcher packs.
- **Server dashboard (later):** each player's problem count with their presence, so a server owner sees who is degraded.

## Config

`status_screen` (on by default in every mode: it only shows when asked for, apart from the one-time notice) and
`status_key` (F5; 0 turns the key off). Launcher option text: "Mod status screen", status "New - please test".

## Tests

- `modstatus-test` (game-free): state changes and their order of precedence (`unavailable` beats `waiting`), the sliding
  failure window, dependencies, the notice once per reason, page building and row limits; mutants for each rule.
- `featuretext` sync test against the launcher's table.
- Fake-world test: a feature forced unavailable in the fake game shows on the Problems page rows and in `health`.
- Live: a kit check opens the screen in two games, takes a picture of each page and asserts `health` has no
  `unavailable` entry in a clean group session.

## Work, in order

1. `modstatus` module, `featuretext` generator and its sync test (game-free).
2. Wire the start-up `unavailable` sites and the failure counters of the story and cargo features first (case ledger,
   order cargo, world cargo, MULE cargo, story panel and cards, case markers), then the rest.
3. The panel and its pages, the key, the one-time notice; `health` in the status document.
4. Fake-world test, docs (player page, logs reference, launcher option), live check and pictures.
