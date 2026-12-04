# Story orders on screen

The order strip and the group panel: what a shared story order is waiting for, drawn with the game's own text. Engineering
reference. Paths are relative to the repository root; a file name without a folder is in `mod/`. The data it shows:
[group story state](../../design/group-story-state.md). Configuration keys: [configuration.md](../configuration.md). Status:
[STATUS.md](../../../STATUS.md); evidence: [docs/VERIFICATION.md](../../VERIFICATION.md#the-group-story-display-story_panel).

Configuration: `story_panel` (off by default; the launcher turns it on in group play), `story_panel_key` (F4).

Requires `game_thread` and no `peer` (group play). Nothing is drawn by the mod itself: every row is a text element of the
game's HUD, in the game's font, with the game's own button glyph (`<ds-ficon name=actc_Decide>` follows the player's
binding and device) and one named colour. There is no overlay and no window of its own.

## What is shown

- **The order strip** (`storypanel.h`): up to three lines top-left, under the game's order tracker (the game's mission name
  and to-dos end near y 200 of the 1080p canvas; the strip starts at y 232). It is there while a shared order of this game
  has something pending, and gone when nothing is: line 1 names the order and counts its cases and the delivered ones; line 2
  has one letter in brackets for each case (`[Y]` on your back, a friend's initial, `[g]` on the ground, `[s]` stored,
  `[+]` delivered, `[x]` lost) and the count by holder; line 3 is the one thing that matters most now, in this order: a
  question open (with its countdown; "hold F10 to agree" when it is yours to answer), the permission to confirm again, who the
  group waits for at the destination ("2 of 3 there, waiting for Bob"), "Everyone is here", what is missing and who holds it.
- **The group panel**: while `story_panel_key` is held (F4 by default; O is the player list's, `PgUp`, `PgDn`, `[`, `]`,
  H, J, K, F10 and F11 are refused), up to 24 rows at the same corner (the strip is not shown meanwhile): the server and
  load state, then for each of at most two shared orders (the one nearest to finishing first) its destination, one row for
  every case (up to eight) with who has it, the players on the order and whether each is at the destination, the open
  question with who agreed and who is still to answer, what is blocking; then the rules in force, and "You can:" with what
  the group can do to proceed, each with the confirm glyph where the game's confirm at the terminal applies. It is drawn
  over the pause menu (the HUD's second draw layer) so it can be read there.
- **Where a case is** comes from the case ledger (who holds it, or ground, delivered, stored). A distance is not shown:
  the story state holds no positions yet.
- **Colour** is one named style (`yellow`), used on the words that need attention and never alone; every state also has its
  letters or words.
- **Hidden** in cutscenes, while loading, in photo mode and when the porter is down or caught; the panel is not hidden by
  the pause menu, the strip is. Player-typed names are escaped (`<` becomes `&lt;`), cut to 16 characters.

## How it is drawn

`hudtext.h` is the layer over the technique the native-UI probe proved (`uiprobe.h`): a row is a `HUDText` made with the
game's element factory from a resource that borrows the info log's typeface and style, listed as a top-level draw item of
the HUD canvas (layer 0 for the strip, layer 1 for the panel), hidden then shown so its fade is 1, its text set through the
game's setter. Rows are made once and reused; text is set only when it changed; a hidden row is hidden once. A new HUD canvas
(the manager's pointer changed) rebuilds every row without a call on the old elements; an element the game took out of its
draw-root list is made again.

**Where an element sits.** The game's layout (`0x37036d0`) gives an element with no parent an identity transform and ignores
its position and anchor; the first live run (every row at the top-left edge) showed exactly that. So the native layer wraps the
text in a layer of our own (a `HUDLayerResource` whose one child is the text); the layer is the draw root, the text is placed
inside it. A lab verb, `uiprobe hud boxed off`, makes the bare parentless text again to compare, and `hud set pos= snap=
units= dirty=` on the element logs `parent` and the transform's translation.

**One element per block, not per row.** A line break (`<br>`) is proven and a second element's position was not, so the text is
drawn in blocks: lines joined with `<br>` in one element of at most 240 characters with its markup (the wrap test drew about 250
before the game cut the text). Until the first block is seen placed (its layout transform is no longer the identity) there is
one block: as many whole rows as fit, the rest left out. Once it is placed, the panel uses up to eight blocks of three rows,
block b at y + b*3*LineHeight. The strip is one block.

**Size, spacing and look.** The text is 14 (the game's HUD text is 11 to 16; the first live run at 26 was about twice the
order tracker's), the line height 24 canvas pixels (lines joined with `<br>` are about 1.7 times the size, measured live), both constants at the top of
`mod_runtime_hudtext.cpp`. The text borrows the typeface and style of the order tracker's text (style `dropshadow`, found in the canvas; the info log's text is
`normal`, and its background element has the same style, so it is no plate); the log says which look it got
(`STORYPANEL text look`, with the styles the canvas has when no `dropshadow` text is found). There is no plate element.

**Over the pause menu.** The panel is on the HUD's second draw layer (drawn after the menus) and the HUD update runs in the pause menu. The game's stopping-event test is true there too, which the mod's cutscene fact took for a cutscene; `storypanel::cutsceneFact` now excludes a plain pause (`photomode::pausedOnly`: no cutscene, loading, knot space, private room or death), so the held panel shows over the pause menu and the strip is hidden. The first live run with it showed the panel dimmed and under the menu's entries, so when the pause starts or ends, seen inside the HUD update (the mod's tick does not run while the menu is open; the log line is `STORYPANEL pause seen in the HUD update`), the panel is taken out of the draw list and added again (`Panel::replace`: a new add while the menu is open is what the probe's PostMenu step did), and held over the pause menu it sits lower (y 580) so it does not cover the menu's list. Each element is now made on layer 0 and moved to layer 1 (what the probe's PostMenu step did). If a live run still shows the panel dimmed under the menu, set `PanelOverMenu` to false in `mod/mod_runtime_hudtext.cpp`: the panel and the strip are then shown in play only. A log line `STORYPANEL facts ...` is written when the key or the pause changes.

The game thread decides the rows (`mod_runtime_hudtext.cpp`, at most five times a second, at once when a fact changes) and
hands them over; the elements are only touched inside the HUD update, through the probe's hook on the info log's pre-update
(`uiprobe::hudTapOn`), as the game itself changes its HUD. Module unload hides the rows and takes the tap out first.

## Lab and status

- `mod_status` has `story_panel`: `on`, `up`, `key`, `taps` (HUD updates seen), and for `strip` and `panel` the rows now
  shown (markup as written) and the counts (`made`, `sets`, `shows`, `hides`, `rebuilds`, `gone`, `refused`, and `multi`: 1 once the first block was seen placed and the panel uses its blocks).
- With `puppet_probe`, `puppet.storyview replay FILE` feeds recorded frames (the goldens in `world/testdata/storystate/`,
  as JSON Lines); the strip and the panel then show them. In a fake build the panels are applied from the tick and
  `story_panel` lists the rows the game would draw.
- A line `STORYPANEL on` or `STORYPANEL unavailable: WHY` is logged at start.

## Not known

Live: whether the layer parent places the text (the check below reads the transform), how it reads at 1080p and 1440p, whether the strip overlaps the order tracker, what the HUD update does in cutscenes
and loading (the rows are hidden by the next HUD update, so a HUD that does not update keeps them), and what a hot reload does
to the elements.

## Live check

One copy of the game is enough: the display reads the mod's group story state, and a recorded state replaces it.

1. Start one game in group play with `story_panel` on (the launcher's default) and `puppet_probe` for the lab's command
   files; load a save, stand in the open world.
2. Copy `world/testdata/storystate/panel_live.jsonl` beside `mod.json`, then write the stamped lab command
   `puppet.storyview` with `replay panel_live.jsonl` (the file is JSON Lines, five recorded states 20 s apart, shown from
   the moment of the command). `live 1` ends the replay.
3. Look and hold F4 in each state. Expect, top-left under the order tracker:
   - 0 to 20 s (`shared_order_each`): the strip `Main order: 4 cases, 1 delivered`, `[Y][B][g][+]` with `You 1, Bob 1, on the
     ground 1, delivered 1`, and `Missing 2 cases: Bob holds 1, 1 on the ground` with the first words in yellow. Held F4: the
     strip is replaced by the panel with the four cases and their places, the two players, the rules and "You can: Hand in
     at the terminal" followed by your own confirm button.
   - 20 to 40 s (`together_waiting`): `Meet at the destination: 2 of 3 there, waiting for Bob`.
   - 40 to 60 s (`early_question_to_me`): `Bob asks to finish early: hold F10 to agree, 50 s` (the countdown is the recorded
     one and does not run in a replay).
   - 60 to 80 s (`early_permit`): `The group agreed: confirm at the terminal again`, the button glyph, `100 s`.
   - after 80 s (`solo_no_order`): no strip; held F4 shows `No shared story order.`
4. Also check: F4 held with the pause menu open (the panel stays), a cutscene or loading screen (nothing drawn), photo mode,
   the strip's position against the order tracker with three to-dos, and a name with `<` in it (shown as typed).
   `mod_status` `story_panel` lists the rows the mod set and `taps` (HUD updates seen); a screenshot should show the same
   text in the game's font.
