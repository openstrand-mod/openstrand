# Two-player link

The legacy two-player link: a partner over a direct connection, and everything it shares. Kept working as opt-in
settings, no new development; group play on an OpenStrand server replaces it. Engineering reference. Paths are
relative to the repository root; a file name without a folder is in `mod/`. Configuration keys:
[configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

- [The partner from the start](#the-partner-from-the-start)
- [The partner's gear](#the-partners-gear)
- [What the partner carries](#what-the-partner-carries)
- [The partner's name over his body](#the-partners-name-over-his-body)
- [Riding along on the partner's truck](#riding-along-on-the-partners-truck)
- [Likes for the partner](#likes-for-the-partner)
- [Shout, scan and vitals for the partner](#shout-scan-and-vitals-for-the-partner)
- [The partner is down or caught](#the-partner-is-down-or-caught)
- [Shared MULEs, BTs, orders and roads](#shared-mules-bts-orders-and-roads)
- [MULE test commands](#mule-test-commands)
- [Story within a session](#story-within-a-session)
- [Shared time, rain and environment](#shared-time-rain-and-environment)

## The partner from the start

Configuration: `partner`.

`"partner": "own"` (or `"peer"`) in `mod.json` shows the partner from the start, as the `puppet.double` command `own` /
`peer` would, with no command: `own` draws a Sam the mod makes (the resident double until it exists), `peer` borrows the
game's resident double. It requires `puppet_probe` and an explicit role; the default is `"off"`. The log says
`DOUBLE start mode own (config)`. The launcher writes `partner:"own"` and `partner_gear:true` with the game-thread hook
for every co-op session (`launcher/README.md`). Live (2026-11-08): two copies started that way, with no command, each
made its body, drew the other porter at the other's place and copied the gear; no fault in the crash recorder. A return to
the title screen and Continue in that setup made a new body with its gear in the new world (the old pieces were
forgotten, not touched).

`"partner_marker": true` (requires `puppet_probe`) arms the map markers from the start, as `puppet.marker` `on` would,
but binds no ping key (whether V is free in the game's default keys is unverified): the partner's pin follows them on
the map and the partner's pings arrive. The launcher writes it too. Live, two copies: `MARKER on (config), no ping key`
and each placed the other's pin at the other porter's position.

## The partner's gear

Configuration: `partner_gear` (off by default).

With `"partner_gear": true` in `mod.json` (requires the game provider), or the command `puppet.gear` `on <stamp>`, the
body the mod makes for the partner in `own` mode wears the porter's visible gear: in the Episode 1 test save the
backpack (with its pouches, rain cover and cylinder) and the wrist cuff. The mod reads the porter's direct children,
copies each visible plain gear piece and the backpack from its own game resource, and attaches the copy to the body at
the same helper with the game's attach call (`gear.h`; the evidence is in `game_offsets.md`, "Gear on the partner
body"). A copied backpack gets an empty cargo carrier the mod owns, without which the game's backpack update faults.
The porter's visible gear is read every second while the body shows; the copies are made once the same set has been
seen three times in a row, and a different set seen three times in a row replaces them (right after a load the game
briefly shows gear it then hides: 15 pieces, then 2). The copies are hidden whenever the body is,
removed with `off <stamp>`, when `own` mode ends or when the body changes,
and forgotten (never touched) when a new world loads. Each side also sends what its porter shows (CARGO events of type
7: each piece as its helper's hash and its place among the porter's pieces with that helper), and the partner's body
wears that set, copied from the matching pieces of the local porter, shown or hidden; until a set arrives, the local
porter's visible gear is used. Live, two copies: `GEAR the partner shows 2 pieces` on both. Carried cargo is not drawn.

The outfit goes with it (`outfit.h`): each side sends its porter's enabled art parts (hood, caps, suit pieces: one CARGO
event of type 8, a 52-bit mask in this build), and the partner's body switches the parts that differ with the game's own
part worker, at most four a second, while the body is shown; part 20 (a cable part that drew stretched polygons on a
made body) is never switched. The body is dressed from the resident double, whose parts are not the porter's: live, 3
of 52 differed, `OUTFIT switched 3 of 3 parts on the body`, and afterwards each body's mask equalled the other porter's.
Both senders wait until a load has been over for 8 s, because right after one the porter shows gear he then hides. The resident double (`peer` mode) is never given gear.
Log lines start with `GEAR`. Tests: `gear_test.cpp` (the porter's tree in fake memory, the plan, the mirror in a fake
world, the empty carrier and its slot lookup; six mutants in `test_game_thread_mutants.py`) and `make
gear-windows-test` (the carrier's critical sections on Windows, with an uninitialised mutant).

## What the partner carries

Configuration: `carry_visual` (off by default).

With `"carry_visual": true` in `mod.json` (requires the game provider), the mod reads what its porter carries four
times a second, read-only (`carry_visual.h`; the layout is in `game_offsets.md`, "Carried cargo"), and logs it on every
change: `CARRY porter carries 2 entries; 125983117 BackPack stack 0 level 0 x2; ...`. In partner mode (`peer` or `own`)
it sends that summary to the partner as CARGO events of type 6 (at most 16 entries: item, slot, stack, level, count),
once it has been the same for 0.5 s, at most once a second, and again after every reconnection. The partner's mod
keeps the latest complete summary and logs `CARRY partner shows ...` (or `shows nothing` after a put-down or a
disconnection). It never creates, moves or deletes cargo: a cargo record held by the partner body would be the game's
real cargo, counted as this porter's. Instead the partner body shows what the partner carries on the backpack as plain
cases (`cargo_stack.h`): one of the game's cargo case meshes per item (at most 12), each item's own carried-case model
and appearance (its definition found by the item id; the record's variant bit travels in the summary; a plain case for
anything else; packaged weapons and construction machines in the cases the game draws for them; body bags and carts never), with no record, carrier or collision, packed in two
columns by size on the copy of the backpack the body wears (or on the body without one), moved every tick, removed when the summary shrinks, the body hides or a game event starts, and
forgotten without a call when the world is replaced (`STACK N cases on the partner`, `STACK N cases removed`). Lab
commands in `puppet.ride`: `stack N` draws N cases whatever the partner carries, `stack auto` returns to the summary,
`stack off` draws none, `stack at OX OY OZ UX UY UZ` (offset and stacking direction) and `stack across AX AY AZ
COLUMNS` move them (anchor axes right, forward, up, in metres). Tests: `cargo_stack_test.cpp` (fake engine; mutants
EXTRA, LEAK and COLUMN) and the variant check in `carry_visual_test.cpp` (mutant VARIANT). `coop-partner --carry SPEC` plays the partner's side: SPEC is `hash[:slot[:count]],...` (slots 1 BackPack,
6 LeftHand, 7 RightHand; `none` for nothing); `--carry-drop-after S` puts it all down S seconds after connecting; what the
game's porter carries is printed as `CARRY the porter carries ...`. Tests: `carry_visual_test.cpp` (fake memory, two
copies through the real core with loss and an outage, seven mutants in `test_game_thread_mutants.py`) and
`test_partner_carry.py` (two stand-ins on loopback, one restarted).

## The partner's name over his body

Configuration: `partner_tag` (off by default).

With `"partner_tag": true` (requires `puppet_probe`) the partner body shows the partner's name (their `nickname`, which
the launcher writes from the name each player types) above its head, in the game's own hologram-name label
(`nametag.h`). Each mod sends its own nickname to the partner on every connection as CARGO events of type 10 (UTF-8 in
9-byte chunks, at most 36 bytes); until a name arrives the label reads "Partner". The label is one of the game's
hologram-name records, which the mod allocates, registers with the game's record list (0x307e170) and moves every tick;
the game's HUD projects and draws the nearest few. It goes when the body hides, a game event starts or the partner
leaves (the record is unregistered with 0x3081db0 and freed); when the world is replaced it is unregistered only if the
game's record list is still the one it joined (otherwise left alone, never freed). Log lines start with `TAG`. `puppet.ride` "tag on" / "tag off" shows it without the config. Tests:
`nametag_test.cpp` (mutants MARKUP, STILL and ORDER); live, two copies: each showed the other's nickname over the
partner body, and the label went when the other copy closed. The launcher's play setup turns it on.

**Other players' names (built, not run live).** With the same setting every other player's body (`others`, below)
gets a label of its own with the name that player sent, "Porter" until one has arrived. All labels are one set
(`nametag::Tags`): key 0 is the partner, a player id another player; each is a record of its own, made through the
same three calls only after its body exists, moved to 2.1 m above that body every tick, removed when the body hides
(a stale player, a private room, a game event here), when the player leaves, and handed back when the world is
replaced. No new game call or address is used: per body it is exactly what the partner's label does, and the native
side already kept its records in a table. The game's HUD presents three hologram names at a time, the nearest by its
own sort (`game_offsets.md`, "hologram-name records"), and how many records its list takes has only been seen with
the one partner label. So the mod registers at most four records at once (`LabelsAtOnce`): the partner's, then those
of the other players nearest this porter, a body keeping its label until another is 2 m nearer; among many players
the names appear as the porter comes near them. The lab command `tag all` in `puppet.ride` lifts the limit (a record
for every shown body) and `tag near` puts it back; neither path has run live. Log lines read `TAG player <id> shown`.
Tests: `nametag_test.cpp` (mutants TAGS_KEEP, TAGS_MIX, TAGS_BODY, TAGS_EVENT, TAGS_FORGET, TAGS_LIMIT, TAGS_NEAREST,
TAGS_FLAP, TAGS_FIRST), `others_test.cpp` `labelling` (OTHERS_LABEL_BODY, OTHERS_LABEL_NAME) and the fake world
(`test_others_partner.py`).

## Riding along on the partner's truck

Configuration: `passenger_key`, with `partner_vehicle`.

When the partner drives a truck, standing next to it (4.5 m) and pressing **J** holds this porter on the truck's side;
J again lets go. He is also let go by himself when the partner gets out or leaves, a game event starts or the link
drops, and is set down on the ground beside the truck. It uses the game's own "follow a helper" mode of the player
mover (`passenger.h`; game_offsets.md, "Riding along"): the partner stays the only driver and nothing is saved.
While he rides, his samples carry the passenger flag and no speed: the driver's game seats his body in the cab beside
the driver, in the riding pose, on its own truck where that truck is now (held against the truck's side, the body
pushed the real truck over: live), so it neither trails behind by the link delay nor pushes.
Not riding, a porter who walks into the partner's truck is kept out of its box (the display truck has no collision
of its own). `"passenger_key": N` sets another virtual-key code, 0 turns it off (and the keep-out with it). Log lines start with `PASSENGER`. Whether J is
free in the game's default keys is not checked. Lab test: `puppet.ride passenger on HELPER [parent]` / `off` on the
mod's own lead truck. Tests: `passenger_test.cpp` (mutants FAR and STAY).

## Likes for the partner

Configuration: `partner_likes` (off by default).

With `"partner_likes": true` (requires `puppet_probe`) pressing **L** (free in the game's default keys) while the partner
is connected and no game event runs sends the partner one like, at most one per 1.5 s (`likes.h`, a CARGO event of
type 9). The partner's mod gives its porter that like the game's own way, `DSLikeCommand_sReceiveLike` with reason
Other and no sender, which shows the game's like counter popup; it gives at most one a second and ten a minute whatever
arrives. These are the game's real likes: they are saved and count toward the porter's evaluation and the like trophies,
which is why the feature is off unless asked for. Log lines start with `LIKE` (`sent to the partner`, `received from the
partner`, `dropped: ...`). Tests: `likes_test.cpp` (mutants GAP and CAP); live, two copies: one L press raised the
other porter's likes by one with the counter popup.

## Shout, scan and vitals for the partner

Configuration: `partner_shout`, `partner_scan`, `partner_vitals` (off by default).

Three small things that make the partner feel alive from a distance (`signals.h`; `game_offsets.md`, "Shout, scan and
vitals for the partner"). Each key requires `puppet_probe`, covers both directions (what this porter does is sent,
what the partner does is shown), and should be set by both players. Run live with one copy and the stand-in
partner (2026-11-15): the scan counter, the call-out, the tag, the scan notice, one scan and one shout sent, and the
voice and pulse calls without a fault; what the voice lines sound like and whether the pulse shows has not been
judged, and two real copies have not been run.

- `"partner_shout": true`: when this porter calls out (the game's shout key), the partner gets one event (CARGO type
  19, delivered exactly once; at most one a second), and his game asks the partner body for a voice line from its
  head with the game's own function for that body class (`0x273bb10`), sentence container `partner_shout_voice`
  (0..15, default 0). Which container suits a shout is not known: `puppet.ride` `voice N` plays container N alone.
  The shout pose itself comes with the mirrored animation controls. Log: `SHOUT sent to the partner`, `SHOUT voice
  asked on the partner body, container N`.
- `"partner_scan": "notice"`: this porter's Odradek scan (his scan counter going up, read-only) is one event of the
  same type; the partner reads "<name> scanned the area." in the info log (with `notices`), at most once every 20 s.
  `"pulse"` also writes the game's scanner pulse variables at the partner body (an experiment: it may draw nothing);
  `puppet.ride` `pulse` tries that alone. Log: `SCAN counter read`, `SCAN sent to the partner`, `SCAN the partner
  scanned`, `SCAN pulse variables written, slot N`.
- `"partner_vitals": true` (with `partner_tag`): the porter's blood and stamina (percent, in steps of 5) and whether he
  is overloaded or off balance go to the partner as three bytes (CARGO type 21) on every connection and then only
  when what would be shown changes, never more often than every 2 s; the name tag reads `Name  B90 S60 heavy
  unsteady`, its text changing at most every 2 s. The first status pair is taken for blood and the second for
  stamina: live, the second fell steadily in a sprint and a 12 m drop took the first from 1.00 to 0.82
  (`game_offsets.md`); `puppet.ride` `vitals` logs this porter's raw readings (`SIGNAL test: ...`).

A receiver shows at most one shout and one scan every 1.5 s and twenty of each a minute, whatever arrives. The stand-in
partner can play the other side: `--shout-every S`, `--scan-every S`, `--vitals BLOOD STAMINA BITS`. Tests:
`signals_test.cpp` (mutants KIND, SHOUT_HELD, SCAN_LEARN, SCAN_GAP, RECEIVE_GAP, SCAN_OWNER, VITALS_RANGE, INFO_OWNER,
INFO_RANGE, STATE_HOLD, STEP, VITALS_CHANGED, VITALS_GAP, LABEL_GAP) and the scan notice in `notice_test.cpp` (SCAN_GAP).

## The partner is down or caught

`vitals.h`, with `notices`.

Every tenth of a second the mod reads, read-only, whether its porter is dead (the entity's dead bit or the animation
control `Is_Dead`) or held by BTs (`Is_Drag`, `Int_Is_GazerCatch`), with the game's own predicate for a control byte
(`game_offsets.md`, "Death, BTs and voidouts for the partner"). A state that lasts 0.4 s sets the presence flag Down
or Caught (dead wins); it is dropped a second after the state ends. A porter that cannot be read is unknown, never
dead. With `notices` the partner's info log tells it once when it starts and once when it is over ("is down", "is
back on his feet", "has been caught by BTs", "got free"). The log line `VITALS known= dead= caught= crouch=` appears
on every change. While the partner is down his body is laid on its back where he fell (`puppet.h` `laidDown`: the body's transform, lifted 18 cm; the game's own death controls do not move the body) and stands again when he is up; the log says `BODY laid down` / `BODY upright again`. The stand-in partner reports the states with `--down ON OFF` and `--caught ON OFF`.
A call-out (the shout key) is read the same way from two upper-body animation values and sent as the presence flag
Call, kept for 1.5 s so a short call still arrives; with `notices` the partner reads "is calling out" (once per call,
at most every 8 s). The log says `CALL the porter calls out` / `CALL over`.
Game-free: `vitals_test.cpp` (five mutants), the notices in `notice_test.cpp` (three more mutants), the flags in the
core's tests.

## Shared MULEs, BTs, orders and roads

Configuration: `share_enemies`, `share_orders`, `share_order_units`, `share_roads` (off by default).

Each game keeps simulating its own world; these settings share the outcome of what a player does in it. They need
`game_thread` and a partner; the launcher's play setup turns the first two on.

- `"share_enemies": true` (`enemies.h`): a MULE one player puts down (knocked out, fainted, asleep, dead) is put
  down in the partner's game with the game's own defeat function, and a camp that comes to know someone is there is
  alarmed in the partner's game. MULEs are matched by the UUID of their locator, which is the same in every game.
  A voidout's crater is shared too (`voidout.h`): the crater a voidout leaves in one world is added to the other's
  list of craters the way the game queues one, already activated, so the hole and its floating debris appear without
  the blast's effects; it is saved with the world like the game's own.
  Where MULEs are and who they chase is not shared. On joining, the MULEs that are down and the BTs that are
  destroyed in each player's world are applied in the other's too.
  The same setting shares BTs (`bts.h`): a BT area is active for both players through the shared rain
  (`share_environment`); a BT one player destroys is gone in the partner's game; when one player is pulled into a
  boss fight, it starts for a partner within 300 m (and for one who comes near while it runs); and when either
  player's fight ends with the area cleared, the partner's ends the same way. The two games' bosses share one health
  bar: the life a player takes off its own boss is taken off the partner's (in percent of full life, so different
  difficulties compare). The mod never takes a boss to zero itself: the game only lets a boss die on a real hit, so
  the player who lands the last hit sees the death and the partner's fight ends with the cleared area. Each game
  still runs its own BTs: where they drift, whom they notice and what the boss does is not shared. For more than
  two players, where one game owns the fight and the others visit it, see [Fights with visitors](fights.md#fights-with-visitors).
- `"share_roads": true` (`roads.h`; on in the launcher's setup): what a player delivers to an auto-paver is counted
  at the partner's paver as delivered by others, through the game's own routine for online contributions, and a road
  one player completes is completed for the partner, so both see it built. Pavers are matched by the game's own
  construction id. On joining (and after a save is loaded) each player's game also tells the other all its pavers
  hold and which roads are built, and each paver is topped up to the larger of the two: both worlds end up with the
  roads of either, and they stay in the save. The partner's cargo is not touched and the partner gets no likes.
- Structure upgrades need no setting (they go with shared structures): a structure that reaches a higher level in one
  game, the builder's own or the partner's copy of it, is raised to that level in the other (`structures.h`,
  `LevelSync`). The other game needs the game's own build time for the level-up (about a minute). Materials are
  shared as they are delivered (`MaterialSync`): what one player puts into a structure, his own or the partner's
  copy, counts in the other game as delivered by others. A climbing rope keeps its line and a bridge its angle: each
  travels as one more event just before its structure (`structures.h` `packKind`); a rope whose line did not come
  gets the game's own 30 m along x, never a line of zero.
- `"share_saved_structures": true` (`structures.h`; on in the launcher's setup): on joining, and after a save is
  loaded, the structures a player's save already has are built in the partner's world too, as the game's structures
  of other players; the partner skips those that already stand there. Without it only structures built while the
  two play together are shared.
- `"share_orders": true` (`orders.h`): a standard order (the repeatable deliveries and collections) one player takes
  on, completes or gives up does the same in the partner's game, through the game's own mission requests. Main and
  sub orders are never shared. Each game has its own cargo for the order; whoever hands it in completes it for both.
- `"share_order_units": true` (with `share_orders`; also on in the launcher's setup): a cargo unit one player hands
  in is delivered in the partner's game too and the partner's copy of that cargo is removed, so two players can
  each carry part of an order.

Log lines: `ENEMY ...`, `ORDER ...`. Test commands in `puppet.cargo` (lab only): `mule <kind>`,
`order <id>`, `unit <id*10+n>`, `unitlose <id*10+n>`; in `puppet.ride`: `place X Y Z HEADING`.

## MULE test commands

Lab only, in `puppet.cargo`; no configuration key. The two-player MULE position sync (`share_enemy_positions`,
`enemy_position_pull`, `enemy_position_goal`) was removed in 0.3.5; group play keeps `group_enemy_positions` and
`group_enemy_authority`.

- `muleat <n> <stamp>` (read-only: the n nearest MULEs with key, id, LOD, state, position, heading, distance) and
  `mulemove <cm> <stamp>` (the nearest standing MULE moved that many centimetres east with the same native call, then
  read back: `MULEPOS test: key K lod L D m away, from ... asked ... now ... moved`).

Two more commands look at a MULE's movement goal (`mule_goal.h`; `game_offsets.md`, "What gives a MULE its goal"):

- `mulegoal <n> <stamp>` (read-only, guarded reads, nothing called): a header `MULEGOAL test: M MULEs with a body, N
  shown, porter at X,Y,Z`, then for each of the n nearest MULEs with a body (at most 12) one line
  `MULEGOAL test: key K id I life S at X,Y,Z dist D` followed by the chain fields, always in this order:
  `entity E component C componentvt V ai50 A ai80 A agree yes|no aivt V state B walk yes|no goal G dest9e0 X,Y,Z
  dest850 X,Y,Z d D dvt V index I request R forced X,Y,Z flags32 F flags8 F parent P [parentvt V]` (the parent is
  the entity the MULE hangs under: 0, or a rider's truck). Addresses and flags are hexadecimal
  without a prefix; a vtable is `image+OFFSET` when it lies in the game's image; a link that could not be read, and
  everything behind it, is the word `unreadable`. `component 0` = no AI component, `walk no goal 0` = the body-goal
  table holds no walk goal now.
- `mulegoto <cm> <stamp>` (a checked write of three doubles and one bit; no call): the nearest standing MULE with a
  body that walks (a walk goal whose destination is over 1 m from it), 6 m or more from the porter, gets a forced
  destination `cm` centimetres (at most 5000) east of its own destination. `mulegoto <cm+1000000> <stamp>` repeats the
  write every tick for 5 s; `mulegoto <cm+2000000> <stamp>` writes once for the nearest MULE that stands at its walk
  goal and watches it for 20 s (does a standing MULE take it when it next walks? not answered yet). Lines: `MULEGOAL test: forced before key K cm C repeat 0|1 to X,Y,Z at X,Y,Z dist D` +
  chain fields; `MULEGOAL test: forced after key K result written` (or `result REFUSED: reason`) + chain fields; then
  twice a second, until 3 s after the last write, `MULEGOAL test: forced watch key K phase writing|after writes W
  refusals R last ok|reason at X,Y,Z` + chain fields; at the end `MULEGOAL test: forced end key K writes W refusals R
  last ok|reason`. Nothing is written, and `MULEGOAL test: forced refused: reason` is logged, when the offset is over
  5000, an earlier `mulegoto` is still watched, or none of the 12 nearest standing MULEs passes every check: a
  `DSAIIndividualComponent` (image+0x3dca218), the AI the same by both of its pointers and a `DSAIIndividual`
  (image+0x3e11880), the AI running (its state byte 0), a walk goal with both destinations equal and finite, the request owner's vtable in the image's
  data, the request index 0 to 31, and plain committed read-write memory from the owner to the end of the request.
  Each repeated write reads and checks the chain again and stops (`last reason`) when an object changed.

Game-free test: `mod/mule_goal_test.cpp` (the chain on fake memory, every broken link, the write and its refusals, the wait for a destination not yet taken; 16
mutants).

Game-free test: `mod/mule_goal_test.cpp` (the chain on fake memory, every broken link, the write and its refusals, the wait for a destination not yet taken; 16
mutants).

## Story within a session

The story save and load machinery stays: a guest who joins through the launcher starts from the host's checkpoint,
and the story finish and the story cases work as described in [Story bosses](story-bosses.md) and [Group
orders](group-orders.md). The in-session catch-up (`story_resync`, `story_key`) and the sharing of the host's main and
sub orders (`share_story_orders`) were removed in 0.3.5; [the keys](../configuration.md#retired-keys) are accepted and
ignored. Research and addresses: `game_offsets.md`, "Saving and loading on request" and "Story orders".

Log lines start with `STORY`. Lab commands, file `puppet.story` in the mod folder (stamp-guarded like the others;
they need `puppet_probe` on, and each makes one call alone): `state 0 <stamp>` (the game's save state and the
newest checkpoint), `watch <seconds> <stamp>` (that twice a second), `save 1 <stamp>` (ask the game for a
checkpoint), `load <type*100+slot> <stamp>` (ask the game to load a save: `100` = `manualsave0`, `400` = `autosave0`).

## Shared time, rain and environment

Opt-in.

With `share_environment:"host"` (or `"rain"`, the same without ever applying the host's hour) the host's time sample also carries its rain condition (`ds::Environment::rain`), and
a guest places the game's own local rain or clear influence around the host when its world disagrees there
(`weather.h`; `WEATHER ...` log lines). `coop-partner --environment-time H --weather V` plays such a host (V: the map
condition, lower is wetter; -1.8 heavy rain, 1.5 clear).

### Time and environment research

`share_environment` accepts `"off"` (default) or `"host"`. Host mode requires
`provider:"game"`, `game_thread:true`, `self_tick:false`, `required:true`,
`puppet_probe:true` and an explicit `role:"host"` or `role:"guest"` (the existing
`client` alias also works). It uses the existing verified game-thread callback,
whose gate requires enforced networking. Normal loaded gameplay, readable local
state, no event/cutscene and no private-room double use are required. The explicit
role determines authority; slot ordering is insufficient for this feature.

The host reads time and sends an optional environment sample at most every 30 s.
An opted-in guest accepts only a fresh authenticated host sample, independently
reads its own time, checks both complete setter instruction spans and calls the
native `Game_SetTimeOfDay` on that callback at most every 30 s. Reconnects cannot
shorten either rate limit. Changes within 36 s of circular time drift are skipped.
No direct memory writes are used. The native day counter can advance when the
clock is corrected backwards; quest/save effects remain unknown. This feature
is research-only and **does not yet synchronize rain/timefall**, day count or
cycle enablement/rate. Weather determinism and a safe complete setter contract
remain unknown; see `game_offsets.md`, "Time of day and weather".

A read-only stamped command works with either ordinary game ticking mode and
with sharing off. As in [Live test commands](../../contributing/testing.md#live-test-commands-per-process-stamp-guarded), write exactly this line to the
per-copy `puppet.environment` file beside `mod.json`:

```text
read <run stamp>
```

A stale or malformed command logs `ENVIRONMENT ignored command ...` and does not
request a sample. For example, using native Windows Python and the current
log stem as the stamp (write LF exactly):

```sh
python -c "from pathlib import Path; p=Path(r'<copy>/redirect-data/mod/puppet.environment'); t=p.with_name(p.name+'.tmp'); t.write_bytes(b'read <run stamp>\n'); t.replace(p)"
```

The `ENVIRONMENT {json}` row exposes `available`, `hour`, `cycle`,
`weather_available`, `forecast_time`, `rain_from_map` and refusal reasons.
Unavailable values are null. `rain_from_map` is a signed native map sample, not
a rain percentage; its relation to visible rain/timefall is unverified.
Time and weather are independent guarded observations and are not atomic.
Sharing mode also logs one read per second during eligible gameplay.

One-copy live experiment for an authorized operator (not run for this change):

1. Rebuild/deploy matching proxy, mod and partner binaries; config parser changes
   require a fresh proxy and the normal fresh game-free proxy probes. Retain
   instance save isolation, executable pin, enforced networking and the reviewed
   thread trace setup. Hash original saves before/after and after the settle
   period. Configure the game copy with role guest and `share_environment:"host"`
   plus the required keys above. This callback needs `puppet_probe` observations;
   no double-borrow or body-creation command is needed for time synchronization.
2. In ordinary outdoor gameplay, send `read <stamp>` to `puppet.environment` and
   independently query application/time pointers and `float T+0x20` with a
   read-only process handle. Capture the current sky from the copy. Select a
   fixed hour clearly different from the observed value (21.25 in the example).
3. Run the stand-in on the opposite slots, with the same session as the game:

   ```sh
   coop-partner.exe --slot 1 --peer-slot 0 --role host --session <session> --follow --environment-time 21.25 --seconds 90
   ```

   Adjust slots to the copy's actual config. Expected: stand-in
   `ENVIRONMENT sent fixed hour=21.250000 weather=unknown`; mod
   `ENVIRONMENT host sync enabled: time only; weather setter unavailable`, then
   `ENVIRONMENT applied hour=21.250000 previous=... weather=unknown (time only)`.
   Allow up to 32 s after connection: a first sample can arrive before clock
   estimation and be refused. Independently re-read the time field, compare the
   next environment row and capture the sky at the same location and camera.
4. Continue for 90 s. Assert that the callback continues, input moves the porter
   (independently read positions), and native applies are at least 30 s apart.
   Repeat with a contrasting fixed hour, and repeat once with sharing off: off
   must produce no apply. Logs/screenshots alone do not prove responsiveness or
   state transfer. A signature/local-state refusal, a field that does not change,
   a persistent lighting override, a crash/hang, an apply while gated, or a change
   with sharing off fails or leaves the visual result inconclusive. Rain need not
   change and is not a success criterion for this time-only experiment.

Two real copies are needed later to verify changing host time at the same place;
the fixed stand-in tests the guest setter, not host sampling or matching weather.
Game-free checks: `make -C mod environment-test` (fake memory, guards/mutants,
fixed-time parser/CLI refusals), `make -C core environment-test` (protocol fuzz/mutants).
`make -C mod environment-udp-test` is an additional 33 s two-stand-in wire smoke;
it requires permission to create/bind local UDP sockets and fails if that is denied.
