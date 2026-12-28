# Story orders on screen

The story strip, the hand-in card and the vote card: what a shared story order is waiting for. Engineering
reference. Paths are relative to the repository root; a file name without a folder is in `mod/`. The data it shows:
[group story state](../../design/group-story-state.md). Configuration keys: [configuration.md](../configuration.md). Status:
[STATUS.md](../../../STATUS.md); evidence: [docs/VERIFICATION.md](../../VERIFICATION.md#the-group-story-display-story_panel).

Configuration: `story_panel` (off by default; the launcher turns it on in group play), `story_panel_key` (F4: the
[group menu](group-menu.md)'s key, and the held group panel where there is no menu), `story_card_terminal` and
`story_card_cutscene` (both on with the display; they exist so a live run can turn one card off).

Requires `game_thread`. The strip and the two cards are drawn by the [overlay](overlay.md#story-cards)
(`hudcards.h`: the rows of `storypanel.h` and `storycards.h` as cards, without the game's button glyph, with the case
marks as small icons). Where the overlay cannot draw, every row is a text element of the game's HUD, in the game's
font, with the game's own button glyph (`<ds-ficon name=actc_Decide>` follows the player's binding and device) and one
named colour ([How it is drawn as game text](#how-it-is-drawn-as-game-text)).

The group panel is shown only where there is no group menu: `group_menu` off, or an overlay that cannot draw. It is
always game text. The menu's **Story** page has what it says.

## What is shown

- **The order strip** (`storypanel.h`): up to three lines top left. As game text it stands under the game's order
  tracker (the game's mission name and to-dos end near y 270 of the 1080p canvas with one to-do; the strip starts at
  y 330, below a second one). Card or text, it waits while the game's own list of orders is on screen (with three orders under way that list reaches y 430 and stays for half a minute after
  they are taken; `uinative::trackerShown` reads the tracker's own state). Otherwise it is there while a shared order of this game
  has something pending, and gone when nothing is: line 1 names the order and counts its cases and the delivered ones; line 2
  has one letter in brackets for each case (`[Y]` on your back, a friend's initial, `[g]` on the ground, `[s]` stored,
  `[+]` delivered, `[x]` lost) and the count by holder; line 3 is the one thing that matters most now, in this order: a
  question open (with its countdown; "hold F10 to agree" when it is yours to answer), the permission to confirm again, who the
  group waits for at the destination ("2 of 3 there, waiting for Bob"), "Everyone is here", what is still to be picked up and what is lost (a friend's cases are on line 2, not here).
- **The group panel** (only without the group menu): while `story_panel_key` is held (F4 by default; O is the player list's, `PgUp`, `PgDn`, `[`, `]`,
  H, J, K, F10 and F11 are refused), up to 24 rows at the same corner (the strip is not shown meanwhile): the server and
  load state, then for each of at most two shared orders (the one nearest to finishing first) its destination, one row for
  every case (up to eight) with who has it, the players on the order and whether each is at the destination, the open
  question with who agreed and who is still to answer, what is blocking; then the rules in force, and "You can:" with what
  the group can do to proceed, each with the confirm glyph where the game's confirm at the terminal applies. It is drawn
  in play only (see below for the pause menu).
- **Where a case is** comes from the case ledger (who holds it, or ground, delivered, stored). A distance is not shown:
  the story state holds no positions yet.
- **Colour** is one named style (`yellow`), used on the words that need attention and never alone; every state also has its
  letters or words.
- **Hidden** in cutscenes, while loading, in photo mode, in the pause menu and when the porter is down or caught. Player-typed names are escaped (`<` becomes `&lt;`), cut to 16 characters.

## How it is drawn as game text

`hudtext.h` is the layer over the technique the native-UI probe proved (the game's calls are `ui_native.h`, in the player
build; the probe, `uiprobe.h`, is lab only): a row is a `HUDText` made with the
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

**One element per row.** Each row is its own text element, row i at y + i*34 canvas pixels (`RowStep` in `mod_runtime_hudtext.cpp`; up to 24 rows
for the panel, 3 for the strip), so the spacing is exact and even and every element stays under the 150 characters one element draws.
`<br>`-joined blocks (several lines in one element) were tried live: lines inside a block were about 33 canvas pixels apart, the
block step was a guess, and blocks collided. `Place::blocks` and the block code in `hudtext.cpp` remain, tested and unused.

**Size and look.** The text is 14 (the game's HUD text is 11 to 16; the first live run at 26 was about twice the order tracker's), the row step 34, both constants at the top of `mod_runtime_hudtext.cpp`. The text borrows the typeface and style of the order tracker's text (style `dropshadow`, found in the canvas; the info log's text is
`normal`, and its background element has the same style, so it is no plate); the log says which look it got
(`STORYPANEL text look`, with the styles the canvas has when no `dropshadow` text is found). There is no plate element.

**Not over the pause menu.** Drawn on the HUD's second draw layer, the panel still came out dimmed and sliced under the pause menu's backdrop in every live try (added early, added again when the pause starts, made on layer 0 and moved to layer 1). So the strip and the panel are shown in play only: `storypanel::panelShown` is false while the pause menu is open (`Facts::paused`), as the strip's is. The log line `STORYPANEL facts ...` is written when the key or the pause changes.

The game thread decides the rows (`mod_runtime_hudtext.cpp`, at most five times a second, at once when a fact changes) and
hands them over; the elements are only touched inside the HUD update, through a tap on the info log's pre-update
(`uinative::hudTapOn`), as the game itself changes its HUD. Module unload hides the rows and takes the tap out first.

## The two cards

Both are built by `storycards.h` from the same document and a few facts. The overlay draws the hand-in card at the
right edge (further down on the page with the cargo pictures) and the vote card at the top right. As game text both
stand right of centre (left aligned from x 1180 of the 1920 canvas, 56 characters in 680 pixels, layer 1), the hand-in
card from y 584: under the terminal's own person and order block and its cargo pictures, above its usable materials.

- **The hand-in card** is drawn while the terminal's menu is open (`ui::terminalOpen`: the game's `TerminalOperation` flags, not
  while paused, loading or in a cutscene) on one of the two pages where cargo is handed in
  (`ui::handInPage`: the terminal's first page and the summary of what is handed in; the other pages are full), and an order that others have
  too is under way (the one with something pending first). It is not drawn when nobody else has the order.
  Only an order that is handed in within 100 m of the porter gets it (`storycards::elsewhere`): at the terminal where it was taken the card
  would ask for its cases. An order whose destination is not known counts as here. While a box of the game is open on the
  page (`ui::dialogOpen`: a question, a tutorial) the card waits, because both stand in the same place.
  The game's "an event stops the game" test is true at the terminal's menu and is not asked. Rows: the order's title; what is
  on your back (case numbers); what friends delivered and who delivered it (when they have); what is missing and where each case is (a
  friend's name, the ground, stored, lost); and what Confirm will do under the group's rule, with your own confirm
  glyph: `allow` finishes for you and friends keep theirs, `ask` asks the others (their names and 60 s) and then confirm
  again, `all` will not finish and a partial delivery is possible.
  While you have asked, it says so with the answers so far; when the group agreed, it says to confirm again within the
  time left. With nothing missing it says that Confirm hands in everything.

```text
HAND-IN: Main order
On your back: 2 (cases 1, 2)
Friends delivered: 1 (case 5 by Cy)
Missing: 2 (case 3 Bob, case 4 ground)
Confirm <glyph> asks Bob and Cy (60 s).
Then confirm again.
```

- **The vote card** is drawn at the top while a group cutscene vote runs (the vote's own scene, with more than one
  player in it, not the game's cutscene flag). Rows: `SKIP?  2 of 3 voted . 2 needed . 38 s` (the clock runs from your own
  vote only), who voted, and the keys: the game's skip button votes, holding F10 for 3 s skips just for you. With the `host`
  rule and the host in the cutscene it says `The host decides (Ann)`; without the host it counts like `majority` and says so.
  When your game's vote is decided it shows `Skipping for everyone` for 1.5 s and then nothing.

```text
SKIP?  2 of 3 voted . 2 needed . 38 s
Voted: you and Bob . 1 waiting
You voted . Hold F10 3 s = skip just for you
```

Everything else stays hidden in cutscenes. Whether the HUD draws over the terminal's menu and over a cutscene movie is not
known: `story_card_terminal` and `story_card_cutscene` turn each card off, the log line `STORYPANEL cards terminal=...` is
written when the terminal or vote fact or the reason changes (`hand=shown` or why it is not: `no-terminal`, `paused`, `no-shared-order`, `switch-off` ...; the same for `vote=`), and `mod_status` `story_panel` has
`facts.terminal`, `facts.vote_scene`, `cards` and the rows of `hand` and `vote`. The terminal fact does not tell a delivery
terminal from another one, and it does not know which order the terminal shows: the card is about the first shared order with
something pending, else the first one under way.

## Lab and status

With the overlay, `mod_status` lists no rows for the strip and the cards (they go to the overlay, log line `CARD story`);
the rows below are what the game text shows.

- `mod_status` has `story_panel`: `on`, `up`, `key`, `taps` (HUD updates seen), and for `strip` and `panel` the rows now
  shown (markup as written) and the counts (`made`, `sets`, `shows`, `hides`, `rebuilds`, `gone`, `refused`, and `multi`: 1 once the first block was seen placed and the panel uses its blocks).
- With `puppet_probe`, `puppet.storyview replay FILE` feeds recorded frames (the goldens in `world/testdata/storystate/`,
  as JSON Lines); the strip and the panel then show them. In a fake build the panels are applied from the tick and
  `story_panel` lists the rows the game would draw.
- A line `STORYPANEL on` or `STORYPANEL unavailable: WHY` is logged at start.

## Not known

Live: whether the layer parent places the text (the check below reads the transform), how it reads at 1080p and 1440p, whether the strip overlaps the order tracker, whether the cards are drawn over the terminal's menu and over a cutscene movie (and where on the screen they sit), whether a vote's clock and names arrive as the card expects (the server's cutscene events may carry no names: then `a friend`), what the HUD update does in cutscenes
and loading (the rows are hidden by the next HUD update, so a HUD that does not update keeps them), and what a hot reload does
to the elements.

## Live check

One copy of the game is enough: the display reads the mod's group story state, and a recorded state replaces it.

1. Start one game in group play with `story_panel` on (the launcher's default) and `puppet_probe` for the lab's command
   files; load a save, stand in the open world.
2. Copy `world/testdata/storystate/panel_live.jsonl` beside `mod.json`, then write the stamped lab command
   `puppet.storyview` with `replay panel_live.jsonl` (the file is JSON Lines, five recorded states 20 s apart, shown from
   the moment of the command). `live 1` ends the replay.
3. With `group_menu` off, look and hold F4 in each state. Expect, at the top left:
   - 0 to 20 s (`shared_order_each`): the strip `Main order: 4 cases, 1 delivered`, `[Y][B][g][+]` with `You 1, Bob 1, on the
     ground 1, delivered 1`, and `Still to pick up: 1 case` in yellow (Bob's case is on its way, so it is not named here). Held F4: the
     strip is replaced by the panel with the four cases and their places, the two players, the rules and "You can: Hand in
     at the terminal" followed by your own confirm button.
   - 20 to 40 s (`together_waiting`): `Meet at the destination: 2 of 3 there, waiting for Bob`.
   - 40 to 60 s (`early_question_to_me`): `Bob asks to finish early: hold F10 to agree, 50 s` (the countdown is the recorded
     one and does not run in a replay).
   - 60 to 80 s (`early_permit`): `The group agreed: confirm at the terminal again`, the button glyph, `100 s`.
   - after 80 s (`solo_no_order`): no strip; held F4 shows `No shared story order.`
4. Also check: F4 held with the pause menu open (nothing drawn), a cutscene or loading screen (nothing drawn), photo mode,
   the strip's position against the order tracker with three to-dos, and a name with `<` in it (shown as typed).
5. The cards: open a terminal's menu with a shared order pending (a recorded state `terminal_ask` shows the ask rule) and
   look right of the list for the hand-in card; in a group cutscene with a vote look top right for the vote card. If one is
   not drawn, the log line `STORYPANEL cards` says whether the mod meant to draw it; start again with its switch off to
   compare.
   `mod_status` `story_panel` lists the rows the mod set and `taps` (HUD updates seen); a screenshot should show the same
   text in the game's font.
