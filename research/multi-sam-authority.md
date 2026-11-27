# Enemies in several games: one awake copy, the rest puppets

Engineering note for contributors working on trap members in a convoy (several Sams in several games). Status:
**In development**, 2026-11-27. The feature description is in
[jobs.md, Authority](../docs/reference/features/jobs.md#authority-the-engaged-sams-game-owns-a-member); this note
records why it is built this way and what is not known.

- [Why not one owner](#why-not-one-owner)
- [The design](#the-design)
- [Measured](#measured)
- [Unknown](#unknown)

## Why not one owner

Enemy AI targets only this game's porter: targeting is the perception pipeline plus many hardcoded local-player
lookups, and an `AlertForEntity` message for another body is queued on a MULE's AI and drained without its handler
running ([multi-sam-targeting.md](multi-sam-targeting.md), [write-watch.md](write-watch.md)). With one owner per trap
(`mod/trapsteer.h`) every other game's copy keeps its own AI, chases its own Sam, and is pulled back by the steering:
a follower copy drifted to its own porter and was put back at 12 m. The AI is not fought: a member's copy thinks in
one game only.

## The design

The member's authority is the game whose Sam it engages (nearest, with hysteresis and a hold), so the authority's copy
chasing its own porter is right by construction. Every other copy is a puppet: AI asleep, placed toward the
authority's place in small steps. A hand-over wakes the new authority's copy where the puppet stood. Agreement comes
from the same rule in every game plus an 8-bit epoch in the STEER pose key; only the winning game claims, so a
disagreement only delays a hand-over. Code: `mod/authority.h` (pure), `mod/mod.cpp` (`tickTrapSteer`, `leashGroups`,
`tickPuppets`, `runAuthority`).

## Measured

One copy, 2026-11-27: a MULE asleep by `aware` `calm` was moved 10 m in ten 1 m steps by the MULE actor's teleport (the
`mulemove` placement), followed the ground height, stayed asleep and stayed put 8 s afterwards 23 m from the porter. A
calm MULE woken by `move.engage` then behaved like a MULE that never slept.

## Unknown

- Whether a puppet moved every 50 ms (0.6 m steps) animates as walking or slides in its idle pose.
- The yaw convention for a MULE's basis: the puppet uses double.h `fromState`'s (forward along the walk if the MULE's
  model faces local +y, as the Sam double's does).
- Whether a woken copy picks its own porter up at once after a hand-over, or idles until its perception notices him.
- How other players' porters' positions (the shown bodies, about 120 ms behind) differ between games near the 8 m
  margin; the epoch settles a disagreement, but how often it happens is not measured.
- Soldiers and Demens were not measured asleep and moved.


## A puppet that walks: switching off what it perceives (2026-11-27, in progress)

An asleep puppet slides in its standing pose. Forcing its locomotion variables (`Move`, `Speed` on its animation
manager) while it sleeps left it reading down (the group then counted beaten), so the walk has to come from the
game's own movement on an awake copy that does not perceive its local Sam. The visual sensor's filter `0x2e5fa40`
(called only from the sensor's virtual `0x2e4f220`, at `0x2e4f39f`) takes as its third argument a list
(`{int count; T** items}`, each item's first dword an id) and lets a stimulus of the player through only when the
list holds id 1 (`0x2521960(_, list, 1)`); cargo is id 4 and MULEs id 8. Live, one MULE: the filter ran with `rsi`
its AI + `0x3ac0` and the list `r8` at a heap address of its own, while another AI's call had another list. Next:
whether the list belongs to one MULE or to its kind (two MULEs, read the list), then a puppet whose list lacks ids 1
and 4 (a copy of it when it is shared), awake, steered by the forced destination; the aural sensor
(`AIManager + 0x563e8`) and the notices MULE code adds itself (`0x2ea05a0`) are the other ways it notices.
