# Helping a downed or caught player

Blood for a downed or caught player, and help to struggle free. Engineering reference. Paths are relative to the
repository root; a file name without a folder is in `mod/`. The server side: [BT struggle assistance
signals](../server-api.md#signals-pings-likes-quick-chat-rescue-carry-scans-races-struggle-assist). Configuration keys:
[configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

- [Blood for a downed or caught player](#blood-for-a-downed-or-caught-player)
- [Helping a caught player struggle free](#helping-a-caught-player-struggle-free)

## Blood for a downed or caught player

Configuration: `group_rescue` (off by default).

A player near another who is down (dead or collapsed) or caught by BTs can give them blood from their own: a transfusion,
like the game's blood bags. With `"group_rescue": true` in a group config over the broadcast relay (`rescue.h`):

- **N**, within 3 m of a player shown here whose presence says Down or Caught (the flags every porter sends,
  `vitals.h`), offers them a quarter of this porter's maximum blood. The helper needs at least half their blood, and one
  offer every 3 s leaves their game. The offer is a SIGNAL of kind BloodGive (61) naming that player; the server passes it
  only to them, while they are near the helper, shown them and within 8 m of them by the server's own record
  ([Pings and likes](../server-api.md#signals-pings-likes-quick-chat-rescue-carry-scans-races-struggle-assist)).
- The helped player's game decides by its own reading, not the helper's: it gives the blood only while its porter is
  down or caught (the lasting presence flags), at most one transfusion in 10 s from anyone (never stacking: a second
  helper is refused), each (sender, serial) once and at most 3 a minute from one helper. It sets their blood with the
  game's own blood setter (`0x27400f0`, checked by its signature before the first use, on the game thread), never above
  their maximum, and its info log says "Ann gave you blood (25%).". It then answers with BloodGiven (62) naming the helper,
  the share given in the serial's high byte.
- Only that answer costs the helper: their game takes the same share of their maximum with the same setter, never leaving
  them below a quarter, and their info log says "You gave Bob blood (25%).". An answer that matches no offer of their in the
  last 15 s costs nothing, so nobody can drain a player's blood by sending answers. With nobody down or caught within
  3 m: "Nobody near you is down or caught." and nothing is sent.
- The key works only in the world, outside a game event, and not while typing a chat line; signals share the rate of
  pings and likes (one every 500 ms, 20 a minute) at both ends. F1 lists the key.

**Helping the BT struggle** is a separate opt-in `group_pull_free` (below). It adds bounded native progress;
instant escape and a direct terminal escape call remain unverified.

**What blood does for a downed porter is unknown.** A dead porter's death state runs on whatever their blood reads; a
porter knocked out by MULEs or held by BTs may keep the blood and get up with it, or the game may set it again. The live
check below finds out.

Log lines: `RESCUE on (group play): ...`, `RESCUE blood setter found` / `RESCUE unavailable: WHY`, `RESCUE blood offered
to NAME`, `RESCUE not offered: nobody down or caught within 3 m|at most one every 3 s|this porter has less than half their
blood|...`, `RESCUE blood from NAME: P% (V -> W of M)`, `RESCUE blood from NAME refused: this porter is neither down nor
caught|one transfusion every 10 s|a repeat|at most 3 a minute from one player|blood full`, `RESCUE blood from NAME
dropped: not in play|blood unavailable|...`, `RESCUE blood given to NAME (P%), this porter's blood V -> W of M`,
`RESCUE answer from NAME ignored: nothing asked`. The fake world's status has `group_rescue` (`on`, `asked`, `given`,
`received`, `refused`).

Tests: `rescue_test.cpp` (the key's target, the helper's offers and the answers that cost them, the helped player's
gate, both gauges, the answer's serial, the lines), eight mutants (`RESCUE_STATE`, `_RANGE`, `_ANSWER_ANY`, `_DEDUPE`,
`_SELF_STATE`, `_STACK`, `_CAP`, `_FLOOR`); the config rule in `unit.cpp` (`CONFIG_GROUP_RESCUE`); the F1 line in
`help_test.cpp`; the wire in
`core/tests/broadcast.cpp` and the server's reach in `world/broadcast_test.cpp` (`RELAY_RESCUE_REACH`); and
`test_rescue_group.py`: four fake-world games through the real `openstrand-server`: Bob down with a quarter of their blood is
given a quarter by Ann (both info logs), Ann pays a quarter, Cee's offer a second later is refused by Bob's game and
costs them nothing, the far player's N sends nothing; the mutant build `fake-rescue-group.so` (the helper pays nothing)
fails it.

Not run in a game; the launcher turns it on with its box on Group settings (**Blood for a player who is down**). A live run must check: that N does nothing else in the game's
default keys; that the setter raises a caught porter's blood (read back from `S+0xc0`) without disturbing the drag;
what a transfusion does for a porter who is down (their blood read during and after the death or knock-out, and whether
they get up sooner); and that the helper's blood falls by the share.

## Helping a caught player struggle free

Configuration: `group_pull_free` (off by default).

With `"group_pull_free": true` in a broadcast group config (`others`, `game_thread` and `puppet_probe` required),
**N** within 3 m of a shown caught player asks their game to assist their BT struggle. The receiver checks its own
porter's active drag and exact native phase. When eligible, it adds at most one native kick's progress, capped at
25% of the native release threshold and never beyond it. The game performs its own release animation and cleanup.
An acknowledgement means progress was added; it does not claim the player escaped. Pulling consumes no blood and
needs no minimum helper blood. One request every 3 seconds; at most one accepted assist every 10 seconds across
all helpers (shared with blood transfusions), with rescue's duplicate and per-sender limits.

When both players also enable `group_rescue`, N requests blood as a fallback if the helper has at least half their
blood and the receiver has no eligible struggle. The receiver gives blood only if its own porter is down or caught,
and the existing answer charges the helper. A refused cooldown during an eligible struggle never falls through to
blood. With only `group_pull_free`, an inactive struggle is refused and no blood is given. With only
`group_rescue`, N keeps its previous behavior. Both settings default off; there is no new key.

The SIGNAL kinds are 125 PullFree (assist only), 126 PullHelped (progress acknowledged), and 127 PullOrBlood
(assist first, blood fallback allowed). The relay checks both request kinds against its own player positions and
8 m rescue reach (`RELAY_RESCUE_REACH`), the same group/build/near/shown rules as blood, and the existing signal
limits. An answer is targeted back under the existing answer reach. Values 128 and 129 remain unused.

The implementation writes only the caught porter's struggle accumulator. It never forces a phase, clears an
animation/caught flag or target, advances a timer, ends a catcher fight, or calls the cord-cutting interaction.
The read-only research, exact addresses, rejected shortcuts and remaining input/cleanup unknowns are in
`game_offsets.md`, "Assisting the BT struggle". Both the native increment and threshold-test signatures must match
uniquely before the feature is available. An unavailable or changed drag is refused. As this touches game memory,
its live behavior remains unverified even though the synthetic checks exercise the memory layout.

Evidence exposed by the mod: `PULL struggle path found`, `PULL unavailable: WHY`, `PULL offered to NAME`,
`PULL progress from NAME: V -> W of M (release left to the game)`, refusal lines, and `PULL helped NAME: struggle
progress accepted; release unconfirmed`. F1 lists N. Fake-world status `group_pull_free` counts `asked`, `received`
and `helped`; `mod_test_struggle_progress` exposes the synthetic progress independently from those counters.
`rescue_test.cpp` checks the native memory guard and exact write on the live chain, with `PULL_FREE_STATE` and
`PULL_FREE_OLD_CHAIN` (the first chain through `E+0x54c8`, which never found the drag live); config uses
`CONFIG_GROUP_PULL_FREE`; `test_pull_free_group.py` checks the real relay and N routing with a no-write mutant
`fake-pull-free-group.so` that must fail. Executing that socket test needs loopback socket permission.

Live smoke specification (not executed):

1. Use two disposable copies with the Episode 3 28-hour save, identical rebuilt mod/proxy files and wire identity,
   group play on a loopback `openstrand-server`, enforced network policy, and both options enabled. Keep test-mode blood
   refills off. Drive both copies through their stamped `pad.script` files.
2. Let Bob be caught naturally in a BT area. Read their porter entity E, its controller C=`*(E+0x5460)`, the player
   state P=`*(C+0x54a0)` (not `*(E+0x54c8)`, which is the inventory), T=`*(P+0x8a0)` and D=`*(T+0x38)`. Establish the
   vtables and back links (`T+0x28` is C, `T+0x30` is E, D is `*(E+0x54c0)`), current/requested sub-state 4, active bit,
   phase 3 (a read-only probe of 2026-11-22 saw phase 3 for about 2.8 s of a 6.4 s catch), and read
   `T+0x3c8`, `D+0x1144`, `D+0x1160`, `T+0x2c8`. Record the drag context
   C=`*(T+0xd8)+0x4a0`, its handle `+0xc` and tracked target `+0x18`.
3. Walk Ann within 3 m by process positions, press N, and correlate the receiver's `PULL progress` line with an
   increased `T+0x3c8`, bounded by the recorded native increment/quarter-threshold. Neither blood gauge should
   change from an assist. Repeat within 10 seconds and from beyond 3 m; neither should add progress. With enough
   native struggle plus later assists to reach the threshold, observe the game's phase 12/13 sequence and eventual
   clearing of `Is_Drag`/Caught and invalidation of C's handle/target through the normal exit. A progress log alone
   is not a pass for release; no voidout, forced boss clear or lingering drag attachment is allowed.
4. With a caught porter outside the eligible phase and low blood, N should use `RESCUE blood` instead and charge
   the helper once. Disable `group_pull_free` and check blood-only behavior; disable `group_rescue` and check that
   an inactive struggle receives no blood. Return to ordinary movement and inspect process state for normal control.
