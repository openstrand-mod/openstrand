# Carrying another player

Carrying a downed or caught player. Engineering reference. Paths are relative to the repository root; a file name
without a folder is in `mod/`. Configuration keys: [configuration.md](../configuration.md). Status:
[STATUS.md](../../../STATUS.md); evidence: [docs/verification/mod.md](../../verification/mod.md).

Configuration: `group_carry` (off by default).

A player who is down or caught by BTs can be carried by another. With `"group_carry": true` in a group config over the
broadcast relay (the same rule as `group_pings`: `relay_mode` broadcast, `others`, `game_thread`, `puppet_probe`, no
`peer`; `carryplayer.h`):

- **The key** is H (the hand-over key of "Handing cargo over"). Pressed within 3 m of a player shown here whose presence
  says Down or Caught (`vitals.h`, the flags every game already sends), on foot, in play, not down himself, it asks to
  carry the nearest such player. Pressed again while carrying, it sets him down; pressed by the carried player, he gets
  down. With nobody down near: "Nobody near you is down or caught."
- **Both games agree** through the relay's SIGNAL (kinds 73..76, [Pings and likes](../wire-protocol.md#pings-and-likes)): Ask (73) from the
  carrier, Accept (74) from the carried player's game, End (75) from either side (its serial's high byte says why: got
  down, set down, lost, not down, busy, game event, gone, no answer), Hold (76) from the carrier every 8 s. The carried
  game accepts only while its own porter is down or caught by its own reading, in play, on foot, not riding along and
  with the hold available; anything else is answered with an End (not down, busy). An ask with no answer is over after
  5 s; an accept that comes late or for another ask is answered with an End, so nobody stays held at a back nobody
  carries. Each End is sent twice, 1 s apart. Either side ends it by itself when the other is not shown for 3 s or a game
  event starts here; a carried player who hears no Hold for 20 s gets down, and one who hears a Hold for a carry he is
  not in answers End (a lost End heals within 8 s). Sends share the client's rate with pings and likes (one every
  500 ms, 20 a minute); what the rate holds back waits in a small outbox (8, dropped after 5 s).
- **The carried player's game** holds his porter at the carrier's back with the passenger code's hold at a place
  (`passenger.h` Api `hold`/`move`, the game's player-mover "follow" mode, `game_offsets.md` "Riding along"): 0.35 m behind
  the carrier and 0.25 m up, facing as he does (`carryplayer::backPlace`, from where the carrier's body is drawn here,
  `double.h` fromState), moved every tick and every frame. Let go (`release`) where he hangs when it ends. His own
  presence then says he is at the carrier's back, so every other game draws him there.
- **The carrier's game** draws the carried player's body at its own porter's back (`carryplayer::backState`, from this
  porter's own state, so it does not lag a round trip), in the pose his presence says (down: the collapse, caught: the
  drag). Attaching that body to the porter's body-bag helper is the live experiment below.
- **The info log**, by name: "You are carrying Ann.", "Bob is carrying you. Press H to get down.", "You set Ann down.",
  "Ann set you down.", "You got down.", "Bob got down.", "Ann is not down.", "Ann cannot be carried now.", "Ann did not
  answer.", "You are no longer carrying Ann.", "Bob is no longer carrying you.", "You cannot carry anyone now."

Log lines: `CARRY on (group play): ...`, `CARRY asked to carry ID (carry N)`, `CARRY carried by ID`, `CARRY carrying ID`,
`CARRY held at the back of ID at X,Y,Z`, `CARRY let go at X,Y,Z`, `CARRY hold refused by the game: getting down`, `CARRY the
carrier is not drawn here: getting down`, `CARRY the game no longer holds this porter: getting down` (its moves refused
ten ticks running), `CARRY ended (WHY) with ID as ROLE`, `CARRY ended by ID (WHY) as ROLE`, `CARRY sent
kind K to ID serial S` (not the holds), `CARRY told: LINE`, `CARRY hold ready` / `CARRY hold unavailable: ...`. The status
has `group_carry` (`on`, `role`, `other`, `asked`, `carried`, `been_carried`, `ended`, `refused`, `dropped`, `sends_held`,
`told`, `held`, `moves`, `body_placed`, `held_at`: where this porter is held, game axes; `body_at`: where the carried body is
drawn, State axes).

Tests: `carryplayer_test.cpp` (whom the key asks, both games' links on a lossless and a lossy wire, every way a carry
ends, the outbox, the place at the back in both axes, the lines) with seventeen mutants (`CARRY_KEY_ROUTE`, `CARRY_KEY_GREEDY`, `CARRY_STATE`, `_RANGE`, `_BACK`,
`_END_ONCE`, `_BUSY`, `_SELF_STATE`, `_ACCEPT_ANY`, `_LATE_ACCEPT`, `_END_ANY`, `_STALE_HOLD`, `_GONE`, `_EVENT`,
`_HEARTBEAT`, `_HOLD_LOST`, `_OUTBOX`); the config rule in `unit.cpp` (`CONFIG_GROUP_CARRY`); the wire's kinds in
`core/tests/broadcast.cpp`, the relay's reach in `world/broadcast_test.cpp` (`RELAY_CARRY_REACH`); and
`test_carry_group.py`: three fake-world games through the real `openstrand-server`: Bob down 1 m from Ann, Ann's H holds Bob at
her back in his game (`held_at` 0.35 m behind, 0.25 m up) and draws his body there in hers (`body_at`), Bob's H gets him
down, Ann carries him again and sets him down, every line told once in the right game, Cee 6 m away asks nobody; the
mutant build `fake-carry-group.so` (no carry message answered) fails it.

**H shared with the hand-over.** With `group_handover` also on and its `handover_key` left at H, each press is read once,
before either feature's tick, and given to exactly one of them (`carryplayer::keyOwner`, mod.cpp `routeHandKey`): to
carrying while a carry goes on here (asking, carrying or carried: H again ends it) or while a player shown within 3 m is
down or caught; to the hand-over otherwise (it then offers or takes cargo as before, and carrying says nothing). Log line
`KEY H to carry` / `KEY H to hand-over`; status `group_carry.key_to_carry` and `key_to_handover`. With another
`handover_key` the two keys are separate and each feature reads its own. Tests: `carryplayer_test.cpp` (mutants
`CARRY_KEY_ROUTE`: the hand-over takes every press; `CARRY_KEY_GREEDY`: carrying takes every press) and the `route`
property of `test_carry_group.py` (both features on, Ann holding a crate: Bob down 1 m away, her H carries him and offers
nothing, her next H sets him down; Bob up, her H offers him the crate and asks nobody to be carried), which the mutant
build `fake-carry-route.so` fails.

Not run in a game. The launcher writes the key when it is chosen on Group settings (with other players shown).

The live check (two copies, group play with `group_carry`, both porters on foot a few metres apart):
1. Make B down (a long fall) or caught (a BT area); read B's presence flags in A's log (`SIGNALS`, with `group_signals`) or
   `vitalsFlags`. A walks within 3 m and presses H. Expect in A's log `CARRY carrying B`, in B's `CARRY held at the back
   of A at X,Y,Z`.
2. Read B's porter from the process every second while A walks 30 m and turns: its position against A's (0.35 m behind,
   0.25 m up along A's facing), its mover's state byte (`porter+0xb0` then `+0x720`: 2 held) and place flag (`+0x7b8`: 1).
   The main unknown: whether the game's dead, collapsed or dragged state lets the mover hold him at all (HumanoidDeadState
   may own the mover; the BTs' drag may fight the hold), and whether "down" puts B's game into its own death sequence (a game
   event here: the carry ends at once with "game event").
3. In A's game read B's drawn body: at A's back, in which pose; judge it on screen.
4. B presses H: `CARRY let go`, mover state back to 0 (through 3), B lands on the ground; A told "B got down.". Carry
   again; A presses H: B let go and told "A set you down.". Carry again and start a cutscene at A: B let go.
5. Tune `BackBehind`/`BackUp` from what step 2 and 3 show.
