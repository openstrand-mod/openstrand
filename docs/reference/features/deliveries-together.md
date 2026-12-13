# Deliveries made together

Deliveries completed with players near, credited through the server. Engineering reference. Paths are relative to the
repository root; a file name without a folder is in `mod/`. The server side: [Deliveries made
together](../server-api.md#cargo-vehicles-hand-overs-and-deliveries). Configuration keys:
[configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

Configuration: `group_together` (off by default; the server's rule `together`).

When a porter completes an order while other players are near them, they are credited (`together.h`;
[Deliveries made together](../server-api.md#cargo-vehicles-hand-overs-and-deliveries)):

- **What counts.** A standard order (a delivery or a collection, premium or not) this porter completes in their own game:
  seen under way at one look (once a second) and completed at the next (`game_offsets.md`, "Deliveries made together").
  Never a main or sub order (the story), an order the mod itself completed by request for a party (`group_orders`: the
  member who handed it in is the porter), one already completed when the game loaded, or one completed with nobody near.
- **Who was near.** The other players shown here (the broadcast relay) within 30 m of this porter at some time in the
  last minute: beside them at the terminal, or riding with them on the way. At most 16.
- **Said to the server** with the notice token: the order, its number (the resource's `+0x40`), its cases (the order's
  unit rows seen while it was under way), whether it is premium (the record's `+0x30` bit 9), where they stood (game
  axes) and the helpers' relay ids. The server credits only those its own record of the relay's places puts near, once
  per delivery, and gives each the likes in their like history (type `together`).
- **Told.** Each game reads its own credits every 5 s and tells each once in the info log: "Delivered together with
  Ann: order no. 414, 3 cases. 3 likes." (with the others credited for it after her name). On the first read only those
  of the last five minutes (older ones are in the like history already). The porter is told who was credited:
  "Delivered together with Bob and Cee: they are credited."
- **Nothing in the game is written.** No order record, order stat or save of the helper is changed and no order is made
  for them: the likes reach their game through its own like history, which the game reads once a sign-in, about a minute
  after it (`game_offsets.md`, "Sign-in and the online protocol"). Whether the game counts or shows an entry of that
  history whose object is not one of its world's objects is unknown until a live run.

Log lines: `TOGETHER on (group play): ...`, `TOGETHER order ID (no. N) completed here: C cases[, premium], K near:
said` (or `nobody near: not said`, `by the mod's request for a party: not said`), `TOGETHER the server credited N near,
refused M`, `TOGETHER the server refused a delivery: status S (...)`, `TOGETHER credited: delivered with NAME, order ID,
C cases, L likes`, `TOGETHER the server's rule together is off: ...`. The fake world's status has `group_together`
(`on`, `said`, `credited`: helpers the server credited for this porter, `heard`: credits told here, `near`: players
near in the last minute).

Tests: `together_test.cpp` (who is near and for how long, which completions are said, the record reader, credits told
once and fresh, the lines, the server's answers) with eight mutants (`GROUPTOGETHER_RANGE`, `_WINDOW`, `_STORY`,
`_PRIMED`, `_SKIP`, `_ALONE`, `_STALE`, `_TWICE`); the config rule in `unit.cpp` (`CONFIG_GROUP_TOGETHER`); the server in
`world/together_test.cpp`; and `test_together_group.py`: four fake-world games through the real `openstrand-server` (the
fake porter's order set by `mod_test_set_order`): Ann completes order no. 414 with Bob and Cee near and Dee 3 km away;
Bob and Cee told once by name, Ann told who was credited, Dee nothing, Bob's like history on the server holds Ann's
three likes of type `together`; Dee's own delivery with nobody near is not said. The mutant build
`fake-together-group.so` (a delivery never said) fails it.

Not run in a game. A live run must check: that a hand-in at a terminal reads as described (state 16 or result 4 at the
look after it was under way), the number and premium bit while it is under way, the info-log lines at the helpers, and
what the helper's game does with the like-history entry after their next sign-in (shown, counted, ignored). Not built: a
grade (not found statically), a helper's own order stats (never faked), and crediting a party member far away.
