# Story and world cargo sessions

Topic page of the [dskit README](../README.md) for mod developers: the story playthrough driver `storyplay.py` and the
world cargo live session. The three-copy mode and `storydrive.py` are in the README sections "Three copies (trio)" and
"Story drivers".

- [Story playthrough driver](#story-playthrough-driver)
- [World cargo live session 1](#world-cargo-live-session-1)

## Story playthrough driver

`storyplay.py TAG VERB [ARGS]` drives a running trio (`dskit trio up`; TAG is the trio's tag, the launch tag is `TAGa`)
through story orders in all three games at once. Input goes through `ds.py` (`pad.script`, keys); each game is read from its
own mod log. Nothing in it completes an order by request.

| Verb | Does |
|---|---|
| `ui`, `esc`, `leave`, `shot NAME` | The UI state line of every game; Escape five times; every game out of the private room; a picture of every game |
| `orders [SLOT]`, `goals [SLOT]` | The main orders with a state (through `storydrive.py`); the destinations the game offers |
| `skip [SECONDS]` | `storydrive.py skip` in every game at once (cutscenes, dialogs, loading), default 300 s |
| `stance SLOT X Y Z NAME` | Rings around a terminal's goal point until F opens it; the place is kept in `<state>/story-stances.json` |
| `take SLOT NAME COUNT [ASIDE..]`, `posttake SLOT NAME [ROWS]` | Takes the first COUNT orders of the list at stance NAME (the porters in ASIDE are moved off); takes the first ROWS items of the MULE post onto the back |
| `pickup SLOT HASH`, `deliver SLOT NAME [ASIDE..]` | Picks up the ground record with item hash HASH; hands in the carried order cargo at a terminal |
| `travel SLOT NAME` | Test travel to stance NAME, dropped in from 20 m above |
| `recycle SLOT NAME`, `fabricate SLOT NAME ITEM COUNT` | Recycles all carried chiral crystals; fabricates COUNT of ITEM and puts every case on the back |
| `equip SLOT DX DY [PAGE_TURNS]` | Weapon wheel: pushes the pointer DX DY and equips |
| `catcher SLOT [MAX_THROWS]` | Hematic grenades at the nearest catcher until its life is 0 (`btprobe`) |
| `crystal SLOT X Y Z` | Collects the chiral crystal at X Y Z (a `wcargo crystals` row) |
| `area SLOT VERB [ARGS]` | The game's own area change in one game (`areachange.py`): `state`, `go AREA [noaccept]`, `accept`, `stop` |
| `cutwatch_place.py TAG SLOT near\|far\|room\|status [--metres M]` (run from `kit/`) | Places the second copy for the watching choices of a cutscene: 20 m from the leader's last plan (`near`), M + 80 m (`far`, M default 120), or in the private room (`room`); `status` prints the follower's `cutwatch` answer (mode, server rule, guard, fade). The leader's plan line gives the place |
| `areas AREA [noaccept] [--slots 0,1,2]` | The area change in every listed game at once (`storysteps.py`) |
| `trigger NAME [--slot N] [--followers 1,2] [--skip] [--dry]`, `recipes`, `show NAME` | A recipe of `kit/story-recipes.json`: teleport to the arrival, wait for the load fact, place Sam in the trigger volume, wait on a fact (`trigger order16`: the Port KC arrival cutscene) |
| `steps FILE [--slot N]` | Steps from a JSON file: `facts`, `expect_fact`, `wait_fact`, `area`, `place`, `hold`, `walk_in_trigger`, `cutscene_wait`, `skip`, `note` |
| `cutscene watch [S] \| wait begin\|end [S] \| skip SLOT [MS]` | Cutscene state of every game, waits, the skip key held (F10, 3.5 s) |
| `devact SLOT VERB [ARGS]` | Lab dev actions (`devact.py`): `faint`, `gameover`, `boots`, `goto`, `place`, `state`, `stop` |
| `census [SLOTS] [--kinds N] [--min-rate R]` | The actor census of every game and the match rates between them (`actorcensus.py`, `actorcompare.py`) |
| `cmd SLOT WORDS..` | One mod command (`ds.py cmd`), the answer lines printed |

`areachange.py TAG SLOT state|go AREA|accept|stop|watch SECONDS` drives the mod's `areachange` verb (the reloadable feature module, lab builds: `dskit reload SLOT LAUNCHTAG` first; [design](../../../mod/areachange.h)). `go` asks the game for another area through its own request on the game thread when the world gate is clear, logs every change of the area manager and the game state words, presses the loading screen's Accept once it has waited 2.5 s, and prints one JSON object (`outcome` arrived, timed out, refused or no answer; the state before and after). A teleport leaves the area manager where it was, so a story point whose scenes stream only in their own area needs this after the teleport.

Helpers that import it: `walkin.py TAG SLOT PID X Y R [here|FROMX,FROMY]` walks Sam into a circle on foot and prints the
objective facts before and after; `gazerbody.py TAG SLOT PID [DIST] [LMB..]` holds a materialised gazer, aims the camera and
throws; `camyaw.py PID` prints the camera's position and headings. `objectives.py PID [mission=0x7f] [fact=NAME ..]`
(Windows, read-only) prints an order's objective state and facts; `rope_line.py PID ONLINE_ID DX DY DZ` (Windows, read-only,
disposable copy) reads a climbing rope's line from a construction object (used by `livebuild`).
`storydrive.py` also recognises the result page, tutorial pages, the facility-joined and hand-over summaries and the order
reward screen.

## World cargo live session 1

Phase 0 of the shared world cargo design ([docs/design/world-cargo.md](../../../docs/design/world-cargo.md)): the mod's
read-only `wcargo` test verbs ([mod/worldlab.h](../../../mod/worldlab.h), and `rec` extended with `guid`, `cat`, `unit`,
`c4`, `o88`, `f0`, `f4`, `fc`, `nm`, `item34`) and `worldcargo_live1.py`, which sends them to both copies and prints the
W0, W1, G0 and C1 verdicts. All verbs need `puppet_probe` (a disposable copy) and are refused in a release build.

```sh
TRIO_SLOTS=0,1 dskit trio deploy TAG              # the mod.dll of the checkout under test (DS_MOD) into s0 s1
TRIO_SLOTS=0,1 dskit trio up TAG --baseline ep1 --only quicksave1
dskit worldcargo_live1.py TAG w0 | w1 | g0 | c1 before ...      # the run tags come from the trio session; --run-tag overrides
dskit worldcargo_live1.py TAG send 0 wcargo census used near 30     # any verb by hand: SLOT then the line; the answer lines print
TRIO_SLOTS=0,1 dskit trio down
```

Raw verbs (each a line of `puppet.cargo`, the stamp added by `ds.py cmd`): `rec N`; `wcargo census guid|used [near R | at R X Y Z]`;
`wcargo census find GUID32`; `wcargo gen [all]`; `wcargo counter`; `wcargo tag N GUID32`; `wcargo untag N`. Existing: `delete N`
(DeleteBaggage by record index), `create HASH` (a crate 2 m behind the porter), `groundz X Y`, `puppet.ride place|goto`,
`puppet.story save 1|load N`. Rows in the log start `WCARGO row=rec|gen|node|counter|tag|untag|end`; the closing `row=end` line holds
the counts and digests.

| Step | Do | Look for (log, from the mod's `WCARGO` lines) | Verdict |
|---|---|---|---|
| W0 | `w0` | `row=rec` lines of `census used` with `loc=1 guid=none cat=1\|2` and `mission=0x...` (the scattered units 2 and 3) | PASS: at least two such records |
| W1 | `w1` (`census guid` in both) | `row=end ... guid=N dup_guids=D guid_hash_digest guid_place_digest`; rows by `guid`: same `hash`, `at` within 1 cm | PASS: the sets, hashes and places equal (digests equal too). `NO_GUIDS`: map items carry none (the design falls back to hash + place). `GUIDS_DIFFER`/`PARTIAL`: read the `only_a`/`only_b`/`hash_differs`/`moved` lists |
| G0 | `g0` (`gen all` in both) | `row=gen slot= uid= ruid= period= seed= flags= nodes= time=`, `row=node ... rec=INDEX`, end: `sorted=yes uid_seed_digest multi_node rec_found rec_missing node_mismatch` | PASS: sorted, `uid_seed_digest` equal, no `multi_node`; also a node `rec=` that is not `none` finds a generated item's handle in a node |
| C1 | `c1 before` now, `c1 after` after W5's load | `row=counter ... counter=N timebase=T next_id=0x...` | SAVED: counter not lower after the load; RESET: back to a start value |
| W2 | `pick 0 E` (the GUID of an item near s0 from W1's rows), `away 0`, `back 0`, `find 0 E` | one `row=rec` with `guid=E` (`loc=2`, carried), `end shown=1`, `n=1` | PASS: one record. Two: the game made it again |
| W5 | with E still carried: `save 0`, wait for `STORY watch` to settle, then the title and Continue by hand (`puppet.story load N` loads in the world; N from `send 0 puppet.story state 0`), `find 0 E`, `c1 after` | `row=rec` with the same `guid=E` and `handle=`, `shown=1` | PASS: unchanged, one record |
| W3 | `delete 1 F`, `away 1`, `back 1`, `find 1 F`; again after `save 1`, title, Continue | `shown=1` with `loc=1` at the kept place = respawn; `shown=0` = the game keeps a used list | the design needs the answer either way (respawn: the ledger keeps it out) |
| W4 | `delete 1 X`, `crate 1 HASH --guid X` (creates the crate 20 m from X's place and tags it: `row=tag ... now=<X> result=written`), `away 1`, `back 1`, `find 1 X`; then `crate 1 HASH --guid X --untag`, `delete` the crate by index (`send 1 delete N`), `away 1`, `back 1`, `find 1 X` | while tagged: `find` shows only the crate (`n=1`, `hash` the crate's); after the delete: X back at its place | PASS: X absent while the crate lives, back after it is deleted |

`away` reads the porter's place from the presence log, asks `groundz` for the height 3 km east and `goto`es 25 m above it (goto
snaps to terrain and can set a porter on a roof, so never use it to come back); `back` uses `puppet.ride place` with the kept x y z
heading. A porter that sat down is woken with `tap C` twice. W4's crate and W3's delete are seen by the case ledger when it is on
(`CASES` lines): leave `case_ledger` as the trio config has it, or run these steps on s1 only and read s0's `find` afterwards.
W4's tag is refused unless the record is a kind 7 item in the world with no mission and no GUID; untag only works on a record this
copy tagged (same handle). The mod answers `WCARGO refused: ...` for a release build or a copy without `puppet_probe`.
