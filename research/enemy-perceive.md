# Enemies that perceive every Sam: stage 1

Engineering reference for contributors. Build 13300582; written 2026-12-10 from static reading, nothing run in the game.
Follows [enemy-perception.md](enemy-perception.md) (the nine hypotheses) and the "redirect, live" sections of
[multi-sam-authority.md](multi-sam-authority.md). The mechanism is Stranded Together's (TrollTaylor, pinned `937adbe`,
with their permission); addresses and verdicts are in
[game_offsets.md](../mod/game_offsets.md#enemy-perception-of-another-players-body-stranded-together-d3-stage-1-static).

## Why this and not the earlier routes

The routes tried live and removed (lookup redirects, the id stand-in, the visual-filter gate, the notice swap) all ended at the same
place: with the porter's perception intact, an enemy in this game fights this game's porter. They never gave the sensor a second player.
The partner's finding is the missing piece: a stimulus for the other body's agent made with the game's own create call, this game's
porter's resource and the local player's id passes the classifier (`0x2e5fa40` only asks for the player type and the local player's
flags), so the player channel holds a record for the body.

## What main does and what stage 1 adds

| | Main | Stage 1 |
|---|---|---|
| Who runs a camp or trap member | the game of the Sam it engages (`authority.h`), others show an asleep copy | unchanged |
| What an awake member perceives | this game's porter (the sensor) or the porter by the mod's notice (`muleengage.h`) | the porter and every other player's drawn body with a stimulus |
| Which player an awake member attends to | the only one it can see | a pick among all of them (`perceive.h` Picker; sensor result's first record) |
| What it then aims at, turns to, walks to | this game's porter | unchanged (stage 2: CanShoot `0x2ec6c30`, the turn task `0x2f088a0`/`0x2f0e540`, the range check `0x2f06270`, the move task `0x2f0f290`, SetTargetActor `0x2bc0880`) |
| Hits on a body | none | the authority table's threat and last-hit time of each player feed the pick (one figure per player); the hit relay itself is stage 2 |

## Choices

- **Per-body records, N players.** The partner has one remote body; here each other player is a record (`Tracker`) with a stimulus
  slot, capped at 8 for the pool (512 nodes, shared). Eligibility is a pure rule: shown (their body is drawn), live body, able, not in a
  cutscene or safe zone, fresh pose, a realized awake enemy within 300 m.
- **The pick reuses the authority's measure** (nearest with 8 m hysteresis, threat points worth 10 m, a 2.5 s keep) instead of a second
  rule, so the game that runs a member and the member's attention agree. A player the authority may not fight (`ableOfFlags`, a cutscene,
  a safe zone, a body not shown) is never picked and their record is never first.
- **Release in two steps, guarded on removal.** Kept from the partner's probe (their review rounds on thread safety are in
  `docs/enemy-sync.md` section 16.2): invisible first, removed two ticks later only while it is still the invisible node the mod made; a
  `RemoveEntityNow` detour does the first step on any thread; the remove waits while the guard is writing. Not ported yet: the
  classifier refusal of the dead agent and the worker re-check of the body's flags (the node is invisible and "no actor" before the free,
  which the classifier rejects before it reads the agent).
- **Reads are fault-safe, calls are not.** The mod has no structured exception handling in g++: reads go through the sampler; calls are
  made only after the pins and ownership checks. That is the residual risk behind the two `_apply` keys.

## Live checks

In [VERIFICATION.md](../docs/VERIFICATION.md#enemies-that-perceive-every-sam-group_enemy_perceive). The questions: is the resource at
`Sam+0x58 -> +0x3b0`, does the classifier take the node for a MULE and a soldier, does the player channel hold two records, does the
swap decide the notice, does the guard hold on a world change, what do the detours cost.
