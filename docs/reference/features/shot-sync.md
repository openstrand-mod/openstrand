# Shot sync

Other players' gunfire seen on every screen, and the rules for a shot that reaches your own Sam. Config key `shot_sync` (default on; see
[configuration](../configuration.md)). Status: Experimental. See [STATUS.md](../../../STATUS.md) for open checks.

- [What it does](#what-it-does)
- [Why a replay is harmless](#why-a-replay-is-harmless)
- [Hostile damage on our Sam](#hostile-damage-on-our-sam)
- [Shots at other players](#shots-at-other-players)
- [Limits](#limits)
- [Code](#code)
- [Credit](#credit)

## What it does

Each game copies its own Sam's rounds at the game's bullet queue (a capture-only detour; nothing about the round changes), turns each into a
small record (the shooter's weapon, magazine, origin, direction, speed and the fields the game keeps), and sends it to the server as `SHOT`
([wire-protocol.md](../wire-protocol.md#shots-shot)). The server passes it on (`SHOTTED`) to the players near who are shown the sender. Each of
those games replays it with the game's own `CreateBullet` from the shooter's drawn body, so the tracer, the muzzle flash and the impacts show. Sam's records carry attack
0, which `CreateBullet` refuses, so the sender fills in the attack from the bullet category's table.

For many players there is one duplicate window, one rate cap (24 shots per 100 ms) and one queue per source, shots from a body farther than 250 m are
not replayed, and a tick replays at most 8, in turn across sources.

## Why a replay is harmless

A replay is visual only: the shooter's own game decides the damage to what it hit. So every hit a replay makes must be dropped before anything of
this world sees it:

- **Identity.** A replay's bullet is exactly one whose owner is the bullet system's dummy entity (every `CreateBullet` bullet's) AND whose attack
  reference is in a bounded set of references of our own replays, each kept while the bullet can fly (4 to 10 s). A bullet of the game's own whose
  reference was reused is never dropped. When the dummy is unknown nothing is replayed. The set never grows (2048 entries) and a replay that
  would push out a live entry is refused.
- **Drops.** `BulletDamageA` and `BulletDamageB` return before building any damage for a replay's hit; the BT reaction is skipped for a replay's
  hit; the hit processor marks a replay's bullet for that skip. Our own Sam's damage message is the one exception: it goes on to the Sam filter
  below.
- **Before a replay.** The category must be listed in the registry (an unlisted one makes the game read list[-1] under the bullet system's lock,
  and a fault there hangs the game); weapon and magazine ids must be listed or become none; attacks 0, 0x5F, 0x60 and above 0x18C are never replayed.
  There is no exception handling in this build, so these checks are the protection.

## Hostile damage on our Sam

A replay that hits our Sam reaches the Sam's `MsgDamage` handler (a detour on `0x271BC00` with observers and filters). Its filter drops the
message unless hostile mode is on here (config `hostile`, the server's policy and a hostile run) **and the server's rule `hostile_damage` is `full`**
with this player's consent covering it ([damage levels](jobs.md#damage-levels)). Under `stamina`, the default, every replayed hit on our Sam is
dropped and gunfire at another player costs nothing: the stamina path is the shove's, with its own serial and immunity, which a replayed bullet
does not have. Under `full` it keeps the hit with the amount capped at the server's `hostile_hit_cap` (default 100) per hit and `hostile_budget`
(default 150) per second, never while down, outside the world, or in the start and finish zones; the hit point must be our Sam's. Our game
decides and applies it. The game's own damage (MULEs, falls, the game's vehicles) is never touched.

Vehicle tackles (`VehicleTackle` 0x157 into slot +0x9E0, `VehicleTacklePlayer` 0x158 into +0xA00) have their slot and attack rules in
`mod/hostiledmg.h` and the slots are checked against the game's code. The emitter's ABI and its game-thread caller are resolved
(`0x2F8ABF0` takes only the vehicle pointer; `VehicleEntity::OnMsgEntityUpdate` is the sole caller and no lock covers it), but
automatic emission stays off until a live run proves the tackle's `MsgDamage` fields. A lab-only, one-shot bracket call
(`vehicletackle fire ID`) and its read-only acceptance observer (`vehicletackle arm ID`) are the path for that proof; the direct
`0x29934E0` call remains disabled.

What a landed round does (live, 2026-12-14): the damage message of a replayed rifle round reads amount 0 at the filter, so the filter lets it
through untouched (`landed with the game's own amount` in the `SHOTS` line, `last amount`), under the budget (a tenth of `hostile_hit_cap` each).
The game's own effect of that round then applies. Seven such rounds reached the victim in one run and their blood did not move; Stranded
Together's runs saw the same rounds cost stamina, which recharges. Whether a round costs blood at all is therefore unproven here. The
`hostile_hit_cap` cap cannot bound a round whose amount is 0.

Round blood (server rule `hostile_round_blood`, `0..1000`, default `0`; In development, not run live): when it is above 0 and a round with amount 0
lands on a player in an active `full` hostile run, their own game lowers their blood by that much on top of the game's own effect. The filter on
the game's damage thread only counts the blood (at most `hostile_hit_cap` a round, and all rounds together within `hostile_budget` a second); the game
thread then sets the blood through the game's own blood setter (the one group rescue uses), only while hostile mode, the opt-in and the `full` level
hold. The blood never goes below a fifth of their maximum: the game's own down threshold is not read, so the mod stays clear of it and the game's own
down rule is left as the game has it. A reading that is not a blood gauge changes nothing. Rounds that carry their own amount are capped as before and
take no extra blood. The log has `HOSTILE round blood: BEFORE -> AFTER (rounds took N)` for the first twelve changes. Unproven: that the setter's write
shows in the game's blood bar, and that a lowered value is not set back by the game.

**What a round costs is not decided here any more.** Since the shoot-outs ([shootout.md](../../design/shootout.md)) every shot says whom it was turned onto (`Shot::target`), and that player's own game judges it (`mod/shothit.h`): by where he really was, not by where the replayed bullet flew. `hostile_round_blood` above 0 is what every such round takes, whatever the weapon; the
filter on the replay's damage message goes on as above and adds no blood.

## Shots at other players

The game aims a round at the place its camera ray (the reticle) first hits and fires it from the muzzle toward there. The bodies drawn for
other players are clones of a Sam body with no collision shape the ray can meet (the capsule `mod/collide.h` adds does not meet bullets), so the
ray passes through the body and the round goes toward whatever lies behind: from the muzzle, below and left of the camera, that line passes
the chest 0.6 to 0.8 m off. In a hostile run with full damage, `mod/shotaim.*` re-aims our own Sam's round in the Enqueue capture, before the
game copies the record (so our round and the one we send fly the same line):

- The camera is the HUD's own (`mod/hudmarkers.h` `Camera`, one read a frame while wanted); its forward is the second row of the rotation, as for
  a body. The bodies are the drawn bodies (`others.h` `Bodies`) of the runners of this hostile race who are not finished or out, each as an axis
  from the root plus 0.1 m to the root plus 1.75 m.
- The camera ray must pass within 0.3 m of a body's axis, 1 to 120 m ahead of the camera. With several bodies on the ray, the nearest along it
  wins.
- The round is turned only when the game's own round met the camera ray more than 0.75 m beyond that body (it aimed past it) and followed the camera
  (within 0.5 m of the ray where they come nearest). A rock, an enemy or a vehicle the ray met in front still wins: the round is left alone. A
  turn of more than `hostile_aim_degrees` (default 45, 1 to 90; Stranded Together's rule used 20) is not made: the camera sits about 2 m behind the muzzle and
  beside it, so a body 4 m along the ray and 1.5 m beyond the muzzle needs about 31 degrees. The log gives the turn it would make and the limit. The round keeps its speed.
- Only while this player is in an active hostile run (opted in, running, in the world, up, outside the start and finish zones) and the server's
  `hostile_damage` is `full` ([damage levels](jobs.md#damage-levels)). Otherwise nothing is published and no round is bent, so ordinary play and
  co-op gunfire at enemies near a friend are never touched. The camera and bodies are used for 150 ms after they were published.
- The victim's game still decides ([Hostile damage on our Sam](#hostile-damage-on-our-sam)); friends are not told apart here, so
  `friendly_fire` does not cover gunfire.

Log: `SHOTAIM on: ...`, then for the first twelve rounds the rule acted on or declined, `SHOTAIM re-aimed at ID (the camera ray passes it at A m; the
game's round met it at B m, C m apart): turned D deg onto the body` (or `the game aimed nearer`, `not along the camera`, `too big a change`), for a round with no body on the camera ray (every fifth, the first twelve) `SHOTAIM not at a body: the nearest is ID, its axis M m from the camera ray (...)`, and
the counts in the 30 s `SHOTS` line (`on our Sam: landed ... not at him ... budget ...`, `aim re-aimed`, `not at a body`, `nearer`, `not along camera`, `too big`, `stale`, `no camera`). Unknown: the
camera row convention in this build (Stranded Together used the second row; a round that does not follow it logs `not along the camera`), the
height of a crouching or climbing body (its axis is a standing one), and whether the re-aimed round then hits the victim's own hit shape.

## Limits

- The lab reports capture and replay counters every 30 s. Allow one full reporting interval per copy.
  See [Shot capture and relay](../../VERIFICATION.md#shot-capture-and-relay) for live results.
- **Tracer alignment (D4).** The first eight shots of a session log `SHOTCAP` on the shooter (origin, direction, speed and the
  anchor from the drawn root) and the first eight replays log `SHOTR` on the receiver (the replayed origin, the drawn body root
  and its yaw, and the anchor carried). `tools/dskit/kit/shots_align.py SENDER_LOG RECEIVER_LOG` pairs them and checks that the
  replay origin is the drawn body root + the anchor in the body's yaw frame (the same `shotrules::fromYawFrame` call `prepare()`
  makes), within 1.5 m. The `held` smoke's `HELD_SHOTS=1` runs this check. A replay origin that is the shooter's real root while
  the drawn body stands elsewhere fails.
- **The hit filter on a replay that hits** needs a target on the line of fire in the receiver's game. `HELD_SHOTS=target` moves
  the receiver 2.5 m in front of the shooter's muzzle and fires again: their `on our Sam dropped` count must rise and their blood
  must not fall. Live 2026-12-13: five hits on their Sam dropped, blood 1000 of 1000 before and after. Hostile mode, which keeps
  such hits, has not run live.
- Our Sam's life layout is unknown, so there is no lethal floor: the 100 cap per hit and the budget are the only limits.
- Attack ids above 0x18C (one weapon's 0x191) are not replayed; the attack registry is not read.
- The replay starts at the shooter's drawn root plus the sent anchor (not a hand joint); the drawn body lags the real one.

## Code

`mod/shotrules.*` (pure rules, 25 mutants), `mod/shotsync.*` (the game side, tested on a fake game, 6 mutants), `mod/samdamage.*` (the Sam detour),
`mod/hostiledmg.*` (the damage rules, 8 mutants), `mod/shotaim.*` (the aim at other players' bodies, 5 mutants), `mod/detour.*` (the inline detour helper, tested on the game's real prologue bytes),
`mod/mod_runtime_shots.cpp` (the tick), `core/broadcast*` and `world/relay*` (the datagrams). Static address checks are in
[game_offsets.md](../../../mod/game_offsets.md).

## Credit

From Stranded Together (TrollTaylor/stranded-together@937adbe; the aim from @781ee2a): native/mod/shot_sync.cpp, shot_wire.hpp/.cpp, sam_damage.hpp/.cpp, partner_tackle.cpp,
tackle_rules.hpp/.cpp, docs/enemy-sync.md. Rewritten for N players with the same game build.
