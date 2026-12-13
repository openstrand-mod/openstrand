# Hostile mode: punches, kicks, tackles, thrown cargo and blasts between players

Design for hits between players beyond gunfire and the shove, for any number of players in a hostile race. Engineering
reference, for contributors. Status: Planned (2026-12-13). Nothing in this document is built; the section
[What the atlas confirms](#what-the-atlas-confirms) says why the first part is not built yet. Game addresses are RVAs in
`ds.exe` build 13300582.

- [What exists](#what-exists)
- [The model](#the-model)
- [Per-victim consent and the two damage levels](#per-victim-consent-and-the-two-damage-levels)
- [Kinds of hit](#kinds-of-hit)
- [The wire](#the-wire)
- [What the atlas confirms](#what-the-atlas-confirms)
- [Order of work](#order-of-work)

## What exists

- The shove and the battery drain (`HostileHit`, `HostileBattery`, `core/broadcast.h`): the shover's game names the nearest
  rival within 3 m, the server relays to that runner only, the runner's game decides ([Hostile mode](../reference/features/jobs.md#hostile-mode))
  and drains stamina.
- Gunfire ([Shot sync](../reference/features/shot-sync.md)): rounds fired by other players are replayed in each game and,
  under the server rule `hostile_damage=full`, may lower the victim's blood within the caps. Gunfire is not covered by
  `friendly_fire`; under `hostile_damage=stamina` replayed rounds are dropped and cost nothing.

## The model

The victim's game decides and applies, as for the shove. The attacker's game only reports that its own Sam's strike
reached a body it draws for another player; it never changes another player's state.

1. The attacker's game catches its own Sam's melee attack queries (the game asks a physics query for each punch, kick,
   tackle) and tests them against a human-sized capsule at each drawn body of a rival in the same hostile run.
2. A hit goes to the server as a targeted signal naming that one victim. Servers never broadcast it.
3. The server passes it under the rules of `HostileHit`: policy `hostile` on, both in the same hostile convoy and job, near,
   shown, within reach, the job's `pvp` rules list the action, friends only under `friendly_fire`, its own rate.
4. The victim's game runs the same gate as for a shove (both opted in, hostile run, running, not in a safe zone, in the
   world, not down, a repeat of the same serial lands nothing, immunity after a landed hit) plus a dodge test: the victim is
   more than 4 m from the reported place, so the hit is refused.
5. The effect is the game's own for that attack, applied to the victim's Sam only, with the rival as the attack's owner.

## Per-victim consent and the two damage levels

Consent is the victim's alone, per server level. A hit on a player who did not opt in, or opted in at `stamina` while the
server runs `full`, is refused by their own game (`covers`, `mod/hostiledmg.h`) and never reaches their gauges, however many
other players take part. There is no list of who may hit whom beyond the convoy: every runner of a hostile convoy who
opted in can be hit by every other, and each victim's game keeps its own immunity, repeat window and budget.

- Under `stamina`: a hit costs stamina through the shove path (share of the maximum, a floor, immunity).
- Under `full`: the game's own effect of the attack applies within `hostile_hit_cap` and `hostile_budget`. Punches and
  tackles are stun attacks in the game: their effect is stamina, so they cost stamina at both levels. Blast and thrown cargo
  carry blood damage, which `full` applies within the caps.

## Kinds of hit

| Kind | Capture | Effect | Status |
| --- | --- | --- | --- |
| Punch, kick (attack ids 0x117 to 0x119, 0x11D to 0x11F, 0x124 to 0x129) | The attacker's attack queries (sphere and capsule) against the victim body | Stamina (the game's stun effect) | Planned, first |
| Tackle (0x10B) | The same queries | Stamina | Design only |
| Thrown or swung cargo (0x104 to 0x106) | The hit on the drawn body | Blood at `full`, stamina at `stamina` | Design only |
| Blasts | The hit on the drawn body | Blood at `full`, within the caps | Design only |
| Body contact (0x15E), aim target (0x180) | Never | None | Never relayed |

## The wire

A new targeted signal kind (next free value after `HostileBattery` 118) with the shove's serial (convoy and sequence), the
reported place, and the attack class. It is bounded: the serial is validated as for `HostileHit`, the place is within the
position range, the class is one of the kinds above, and the sender's rate is the hostile rate with a limiter (one report for
the same attack within 300 ms refused, three a second). Older servers refuse an unknown kind as out of range; older mods
ignore it. The job's `pvp.actions` list gains the new action name; a job without rules allows the shove only, so strikes stay
off for it.

## What the atlas confirms

Checked against the reverse-engineering atlas on 2026-12-13:

- The attack sphere query starts at `0x29934e0` and the attack capsule query at `0x298a3f0`. Both function entries match the
  reference mod's byte checks; their prologues are free of instruction-relative operands, so a 14-byte detour fits.
- The attack context's owner at `+0x68` and attack id at `+0x12C` are not confirmed: neither query reads them in its own
  body, and the atlas has no layout for the context. These two fields are the whole classifier (which Sam, which attack), so
  the capture is not built.
- The effect call (the game's own damage path) exists in the mod as `damageapply`, "static only" in its own header.

Needed before building: one read-only lab capture of a punch (the log of a query's context owner and attack id while a Sam
punches a drawn body, with no change to the game), confirming the two fields and that a punch at 0.8 m reaches a query.

## Order of work

1. Confirm the context fields with the read-only capture above.
2. Pure rules and tests: attack class, capsule gap, limiter, victim dodge test, with mutants.
3. The wire kind, relay rule and the job rule; tests and mutants as for `HostileHit`.
4. The detours and the victim apply; a lab verb that strikes the other body and prints both sides' stamina.
5. Tackles, cargo and blasts, each behind its own check.
