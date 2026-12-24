# Mod log lines for diagnosis

Reference for contributors and testers who read a run's logs to find out what went wrong. It lists the lines the mod and the
proxy write for failures and for decisions that would otherwise be silent. Where the logs are and how they are chained:
[Player diagnostics and logs](proxy.md#player-diagnostics-and-logs). The audit log (`redirect-data\redirect-<pid>-<start>.log`)
holds the proxy's records; the mod log holds the lines below that start with a feature word.

- [Start-up](#start-up)
- [Map area](#map-area)
- [Story orders](#story-orders)
- [Case ledger](#case-ledger)
- [Server requests](#server-requests)
- [Failures that repeat](#failures-that-repeat)
- [Crash evidence](#crash-evidence)

## Start-up

| Line | Meaning |
|---|---|
| `MOD_CONFIG_REFUSED<TAB>path<TAB>reason` (audit log) | The mod config at `path` was refused, or the bootstrap threw; `reason` is the exception's text. The game stops with `redirect: invalid mod config or mod bootstrap exception`. |
| `MOD_INIT_FAILED`, `MOD_FAILED` (audit log) | The mod library did not load or start; with `required` the game stops. |

## Map area

| Line | Meaning |
|---|---|
| `MAP area N` | The game's map area became N (once per change). |
| `MAP area unknown: the game reports area 0 here ...` | Once, when the porter is in the world and the area reads 0 (Episode 1 always does). |

## A load that does not end

After a load the game is in its set-up until about a dozen things hold at once. The mod looks at them (`mod/setupwatch.h`).

| Line | Meaning |
|---|---|
| `SETUP still on after N s, the game waits for: ...` | The set-up lasts longer than 8 s; every 15 s, later every two minutes, what is still missing: the player's own state, cargo or structures still being made, an actor unit that is not ready (its table names its class), scenes, order changes. The player sees a still picture meanwhile. |
| `SETUP over after N s` | It ended after all. |
| `HIGGSREADY his unit, loaded ahead, no longer keeps a world from being set up` | Once per game: Higgs's files were loaded for a job or the Strandbox, and his unit answers that it is ready (`mod/higgsready.h`). `HIGGSREADY not here: ...` says why it could not be done. |

## Story orders

| Line | Meaning |
|---|---|
| `STORYCASES order M no longer under way: <why>` | The order left the orders the mod shares: `completed`, `given up or failed (state S result R)`, `a load`, `it is gone from the order list`, or `no longer shared` (fewer than two cases, several goal points, or sharing off). |
| `STORYCASES orders no longer under way: a load (the porter changed); orders ...` | The porter's entity changed (a load): the orders under way are dropped from the mod's view. |
| `STORYCASES save account not found yet ...`, `STORYCASES order goal points unreadable ...`, `STORYCASES server policy read failed: status S ...` | Why story case sharing is waiting. At most one line a minute for each. |

## Case ledger

Lines start with `CASES`. The core's own decisions are logged once, not per tick.

| Line | Meaning |
|---|---|
| `hello applied: N carried items asked, keep K, remove R, adopt A` | The server's answer to the hello, as counts. A hello the server did not accept says so. |
| `a load was detected (N records ...): mappings dropped, hello follows` | The game loaded; the core asks the ledger again. Three signals: most records with new slot handles, a new porter entity, or a loading screen the game showed (the same save loaded twice in a row changes neither of the first two). |
| `unit <id> delivered because its order M completed here ...` | A carried unit was delivered because its order completed in this game. |
| `unit <id> arrived copy not made: <reason>` | Once per unit and reason (no destination known, the porter is N m away from the destination, cooldown). Not said when the order is not under way here. |
| `<id> <action> N times in S s` | `life written`, `moved`, `veto set` or `deleted` for the same case five times in 60 s (said at the fifth, and the window's total if it ran on). Two sides disagree about the case. |
| `world cargo g<G>.<S> taken from its generator: claimed (record I, item X)` | A generated lost-cargo item reached this porter's back and was reported (the claim). |
| `world cargo w<GUID> taken from the map: claimed (record I, item X)`, `world cargo m<MULE>.<K> taken from its MULE: claimed (...)` | The same for a map-placed item and for a MULE's loot round (`<MULE>` is its locator UUID, `<K>` the round). |
| `MULECARGO fix report m<MULE>.<K> item X amount A` | This MULE's authority is reporting the chosen item for an untouched round. This is not a claim. |
| `MULECARGO fix skipped <uuid>: N carried category 4 records (the round names one)` | Once per MULE: the MULE does not carry exactly one category 4 record, so nothing is reported or replaced. Category 5, 16 and other records are never reported or replaced. |
| `MULECARGO fix: the game rolled again m<uuid>.K (item X); not replaced again` | Once per round: after a replacement the game rolled a different record for the same round; it is left alone (one replacement per round per session). |
| `MULECARGO fix replaced <uuid> round K: item OLD -> NEW (handle 0xH); the ledger's amount A follows once the new record shows` | The local carried roll was replaced by the fixed item through the game's own MULE fill call; the handle is non-zero, meaning queued. The new record appears within a tick or two, and the ledger's amount is then written to it (next rows). |
| `MULECARGO fix amount set m<uuid>.K: record I OLD -> NEW (read back, handle 0xH)` | The new record was found by its handle (item hash, category 4 and carrier all matching the created one) and its amount (f32 at +0x100) was written and read back. `... NEW not confirmed (...)` means the write was refused or the read back differs. |
| `MULECARGO fix amount <uuid> round K: record already holds A; left alone` / `the ledger gave no usable amount (A); the item's default stays` | The new record already had the ledger's amount, or the ledger amount was 0, negative or not finite: nothing written. |
| `MULECARGO fix amount <uuid> round K: the record under handle 0xH is not the one created (...); nothing written` / `no record under handle 0xH after 8 ticks; nothing written, the item's default stays` | The record under the handle has another item, category or carrier, or none showed within 8 ticks: the amount stays the item's default. |
| `MULECARGO fix <uuid> round K: ... record kept` / `... nothing replaced` / `... deleted but the game queued no NEW ...` | The chosen item is not an ordinary catalogue item here, the MULE's carrier was not found, or the local record moved: nothing was deleted. The last form means the old roll was deleted and the game queued nothing (full quota or a load gate); the game's restock rolls again. Attempts use the ledger retry interval. |
| `MULECARGO fix replacement unavailable: <why>; record kept` | Once per run: a byte signature of the game's catalogue lookup, record delete or MULE fill call did not match, so replacement stays off. |
| `world cargo g<G>.<S> copy deleted (record I, item X): the ledger has it <where> ...` | This game's copy of a claimed round was deleted (again each time the game makes it). |
| `world cargo g<G>.<S> claim lost: ...` | Another game claimed the item first; this porter's copy goes and they are told. |
| `WCARGO generated record I handle H ...`, `... moved: loc A -> B`, `... unlinked: ...`, `... freed ...`, `generator U seed A -> B ...` | What the game does to generator-made records (`share_world_cargo`): first seen, picked up or set down, the generator letting go of one that still exists, freed, and the same round or the next made again. For the live check ([group-cargo.md](features/group-cargo.md#generated-lost-cargo-share_world_cargo)). At most 400 lines per run. `WCARGO generators unavailable: WHY` says once why generated cargo stays per game. |
| `WCARGO row=mulefix when=now|later uuid=U i=I handle=0xH hash=X loc=L carrier=C amount=A cat=T` and `... records=N` | Lab only (`wcargo mulefix UUID HASH [AMOUNT] STAMP`, puppet_probe): the category 4/5 records of that MULE after a forced replacement, once at once and once about 2 s later. The forced replacement itself logs the `MULECARGO fix ...` lines above; `WCARGO mulefix: no carried category 4/5 record for MULE U` when the MULE carries none. |
| `WCARGO row=gather i=N uuid=U actor=A before: handle=H loc=1 carrier=0 cid=C slot90=P hash=X cat=K mule_flags=F` then `... after: ... loc=2 carrier=8 ... native=true result=on the MULE (location 2, carrier 8)` | Lab only (`wcargo gather UUID INDEX STAMP`, the C8 check, game thread): the record before and after the game's own MULE pickup call (the MULE actor's take-baggage method). `refused: WHY` says why nothing was called (not lying in the world, no live standing MULE with that UUID, the native's bytes differ from the pinned image, not on the game thread). `result=not taken` is the game declining (the MULE's carrier slots do not accept the record). |
| `WCARGO row=take i=N before: handle=H loc=2 carrier=9 cid=C slot90=P slot_carrier=Q hash=X cat=K post_slot_type=T porter_carrier=A porter_slot=B` then `... after: ... loc=2 carrier=1 ... native=true restored=... result=on the porter (location 2, carrier 1, back slot)` | Lab only (`wcargo take INDEX STAMP`, the C10 check, game thread): the record of a MULE post (a `row=post i=` of `wcargo posts`) before and after the game's own remove and add calls onto the porter's back (BackPack slot), after the game's fit test. `refused: WHY` says why nothing was called (not on a type 9 carrier, the post's slot unreadable, the porter's back slot not found, the case does not fit, the natives' bytes differ from the pinned image, not on the game thread). `result=not taken` is the game declining; a record the add left on no carrier is put back on its post slot (`restore_add=`, `restored=yes`). |
| `WCARGO row=crystal i=N at=X,Y,Z d=D size=S|M|L kind=placed|fixed|drop type=T amount=LO..HI slot=K vtable=0xV entity=crystal|other|none [estate=E spot=X,Y,Z] target=0|1 id=0xI flags=0xF` then `WCARGO row=end crystals=N shown=M radius=R|all centre=X,Y,Z|? realized=... gone=... entries=... odd=... unreadable=... target=I|none` | Lab only (`wcargo crystals [near R] STAMP`, puppet_probe, read only): the chiral crystals the game's collectible manager holds in the world, nearest first. `at=` is the crystal entity's place when one stands there (`entity=crystal`), else the collectible's, in the coordinates `puppet.ride place` takes; `amount=` is the range a pick-up rolls in (the amount is not stored); `target=1` is the one being picked up. `crystals unavailable: WHY` when the manager cannot be read; `refused: porter unknown` for `near R` without a pose. |
| `CASEMARK pin added KEY "Order N case K (ground)" at x,y,z`, `CASEMARK pin removed KEY` | Story case markers (`case_markers`): a map pin for a case of a shared order lying on the ground was added or removed (taken, delivered or gone). Logged once per change. |
| `CASEMARK marks N: "Case K . dropped by NAME" at x,y,z; ...` | The ground cases within 300 m that get a HUD marker, with their labels; `CASEMARK marks 0` when none are left. Logged when the set or a label changes, places to the metre. |

## Server requests

| Line | Meaning |
|---|---|
| `SERVER <METHOD> <path> -> status S (N times): <body>` or `-> no answer (N times)` | Every answer from the strand server that was not 2xx, whoever sent it. The path has no query and no token. At most one line a minute for each method, path and status. |

## Failures that repeat

A failure that is caught and tried again on the next tick writes one line a minute at most:

| Line | Meaning |
|---|---|
| `BOSSSTATE read failed ...`, `BOSSSTATE life read failed ...` | The boss actor table could not be read. |
| `BOSS fight list unreadable ...` | The fight list could not be read. |
| `MULEAT soldier pacing unavailable ...`, `SPAWN far-world call unavailable ...`, `RIDE teleport call unavailable ...`, `ENEMY camp alert call unavailable ...` | A native call was not found; the feature runs without it. |

Not logged on purpose: a story-finish file that does not exist yet, the game thread's "busy, asked again next tick" return, and
calls that run once and already say why they failed.

## Crash evidence

The launcher tells the player about a crash of the game when one of these exists (rules in [launcher.md](launcher.md#diagnostics-and-session-logs)),
and the diagnostics zip collects them:

| File | Written by | Meaning |
|---|---|---|
| `logs\<time>_game_p<pid>.crash`, `logs\<time>_proxy_p<pid>.crash` | the proxy | Marker: an unhandled exception ended that process. |
| `logs\<time>_game_p<pid>.dmp`, `logs\<time>_proxy_p<pid>.dmp` | the proxy | Small minidump written with the marker. |
| `redirect-data\crash-*.dmp` | the proxy (lab crash recording) | Legacy minidump. |
| `<game folder>\error.txt` | the game's own crash reporter | The game's report of the fault, with registers and modules. Included in the zip as `game/error.txt`. |

The launcher ignores empty files and names with a `test` part. The launcher's session log has `crash_notice=shown newest=<UTC ms>`
when the notice appears and `crash_notice=acknowledged seen=<UTC ms>` when it is dismissed or the zip is saved.
