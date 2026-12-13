# Shot sync

Other players' gunfire seen on every screen, and the rules for a shot that reaches your own Sam. Config key `shot_sync` (default on; see
[configuration](../configuration.md)). Status: Experimental. See [STATUS.md](../../../STATUS.md) for open checks.

- [What it does](#what-it-does)
- [Why a replay is harmless](#why-a-replay-is-harmless)
- [Hostile damage on our Sam](#hostile-damage-on-our-sam)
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
  the receiver 2.5 m in front of the shooter's muzzle and fires again: his `on our Sam dropped` count must rise and his blood
  must not fall. Live 2026-12-13: five hits on his Sam dropped, blood 1000 of 1000 before and after. Hostile mode, which keeps
  such hits, has not run live.
- Our Sam's life layout is unknown, so there is no lethal floor: the 100 cap per hit and the budget are the only limits.
- Attack ids above 0x18C (one weapon's 0x191) are not replayed; the attack registry is not read.
- The replay starts at the shooter's drawn root plus the sent anchor (not a hand joint); the drawn body lags the real one.

## Code

`mod/shotrules.*` (pure rules, 25 mutants), `mod/shotsync.*` (the game side, tested on a fake game, 6 mutants), `mod/samdamage.*` (the Sam detour),
`mod/hostiledmg.*` (the damage rules, 5 mutants), `mod/detour.*` (the inline detour helper, tested on the game's real prologue bytes),
`mod/mod_runtime_shots.cpp` (the tick), `core/broadcast*` and `world/relay*` (the datagrams). Static address checks are in
[game_offsets.md](../../../mod/game_offsets.md).

## Credit

From Stranded Together (TrollTaylor/stranded-together@937adbe): native/mod/shot_sync.cpp, shot_wire.hpp/.cpp, sam_damage.hpp/.cpp, partner_tackle.cpp,
tackle_rules.hpp/.cpp, docs/enemy-sync.md. Rewritten for N players with the same game build.
