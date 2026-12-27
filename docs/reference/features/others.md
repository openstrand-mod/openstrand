# Other players

The bodies of other players: presence, the broadcast relay mode, gear, carried cases and distance. Engineering
reference. Other players reach this game only through the server's broadcast relay mode. Paths are relative to the repository root; a file name without a folder is in `mod/`. The server side: [The
relay (`--relay-port`)](../server-api.md#relay-udp-protocol), [Broadcast mode
(`--broadcast-*`)](../server-api.md#broadcast-mode), [How many players one player
sees](../server-api.md#near-cap-selection-and-viewer-choice), [Presence across linked servers
(`--link-presence`)](../../hosting/openstrand-link.md#presence-across-linked-servers).
Configuration keys: [configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

- [The broadcast mode](#the-broadcast-mode)
- [Other players' gear and carried cases](#other-players-gear-and-carried-cases)
- [Gear looks and the BB pod light](#gear-looks-and-the-bb-pod-light)
- [Other players' skeletons](#other-players-skeletons)
- [Bodies far away](#bodies-far-away)

Configuration: `others` (off by default).

The transport is the relay of the players' own server (`core/relay.h`, [The relay](../server-api.md#relay-udp-protocol)). Config:
`"relay": "ADDRESS:PORT"` (numeric IPv4, on loopback or at the listed `server`; "Group
play" above), `"relay_key"` (the group's key,
letters, digits, `-` and `_`) and `"player_id"` (this player's number on the relay, not 0); they require `others`.
The mod opens a second UDP socket connected to that address, reports this porter's position (none while loading or
in a cutscene), and feeds the server's updates to `Crowd` ([The broadcast mode](#the-broadcast-mode)). The relay's
only mode is the broadcast mode (the pairs mode was removed in 0.3.5). The log says `RELAY online (broadcast)` and the
lines listed there.

The mod can hold up to `"others": N` remote players (0..32, default 0; requires
`puppet_probe`), **presence only**. Each one has

- a 64-bit id, given by the server;
- the interpolated pose with speed and flags, and the animation samples (kind 10) when they arrive;
- the name it sends (its `nickname`, as the core's name events), kept and logged; with
  `partner_tag` it is drawn over that player's body;
  names of players in one spot stand one above the other (`nametag::stack`);
- a body of its own (`OwnBody`) and driven every game-thread tick by its own
  `Double` to that player's pose with that player's animation sample.

A body is hidden (asleep and invisible where it stands, still the mod's) while its player is not connected, is stale
(the core's rule: no pose for 1.5 s), is in a private room or cutscene, or while this game is in a game event or
loading. Hiding a made body does not hide what it brings with it: its Odradek arm and harmonica stayed shown and awake
in the air (live 2026-11-18, a tester's report), so they are hidden and put to sleep with it and put back when it shows
(`OwnParts`, `double.h`). It is removed when the player leaves. After a load every body is made again in the new world, one every
300 ms. A player who is down lies in the collapse pose, one caught by BTs in the drag pose, and a rider sits in the
riding pose without a vehicle.

Nothing that changes the world exists for others: no cargo put down or picked up, structures, enemies, orders,
story, time or rain, vehicles or carts, no map pin and no notices. The one exception, opt-in, is a catcher fight one game owns and others visit ([Fights with visitors](fights.md#fights-with-visitors)). What is only shown can be turned on: the gear each
player wears and the cases each player carries (`others_gear`, `others_carry`, the next section). Otherwise what this
porter sends them is their pose, their name and their animation controls (not what they hold, their wheels or their carts). With `others` at 0,
or with no relay configured, no body exists and nothing is sent.

## The broadcast mode

Configuration: `relay_mode` (optional; accepted only with the value `"broadcast"`).

The players reach each other through the server's broadcast mode (envelope
version 2: `core/broadcast.h` and `core/broadcast_client.h`; the server's side is `world/relay.h`). The mod runs no session
per player: `Crowd` (`crowd.h`) holds one `ds::broadcast::Client`, which publishes this porter's pose and animation
controls once a tick to the server, and the server copies every update to each player near (every update within its
full distance, fewer beyond it, animation only within its animation distance), several players' updates to one
datagram, on the server's clock. What a player only shows of themselves is state the server keeps, one blob per kind:
the name, the worn set, the carry summary and the carried cases' places, each blob one complete output of the same
senders (`nametag.h`, `gear.h` WornSender, `carry_visual.h` Sender, `carry_place.h` Sender), its
events written as the core's CARGO fields (`crowd.h` has the layout). The server hands it to a player who comes
near, to everybody near when it changes, and again to one who sees they missed a version.

`Crowd` is an `others::Players` (`others.h` holds the bodies, labels, wearers and carriers). It handles: the most players (`others`), who is taken when that many are near and who waits, the
accepted kinds (the name always, gear with `others_gear`, carried cases and places with `others_carry`; blobs of a kind
that is off are dropped and counted in `dropped_events`), what this porter sends (nothing of gear or cases without the
setting; the controls only), a blob shown only on its own player's body, a hidden body for a player who is stale, in a
private room or cutscene, or while this game is in a game event or loading. Further:

- a player is connected while their presence arrives (a sample taken within the last 3 s; standing still they are sent
  twice a second); there is no handshake and no session number;
- what a player carried is forgotten when they go quiet and taken again from the server's copy when they are heard again
  (nothing is resent: the server holds it); worn gear and the name stay;
- a blob is taken only whole: every event of its kind's type, and the kind's receiver completing its set exactly
  at the last event; anything else is refused and counted as malformed;
- the game's datagrams to the server do not grow with the players near it;
- every check of a player's presence (the core's decoder for every value, order, freshness, impossible motion,
  one teleport in five seconds) is made per source by the client, and the source of every update is the server's own
  record of who sent it.

The server shows a player at most a number of the players near them (its `near_cap`, 32 on a friends server and 16 on
a public one; [How many players one player sees](../server-api.md#near-cap-selection-and-viewer-choice)): their friends first, then the nearest, kept while
they stay about as near. Those are the players their roster has, and nothing of the others near reaches the game, so the
mod's own `others` (at most 32) chooses among what the server sends. `"show_others": "friends"` or `"nobody"` asks the
server for fewer (the launcher's choice on the server comes first). Built and tested without a game (2026-11-17).

Players of a linked server ([Presence across linked servers](../../hosting/openstrand-link.md#presence-across-linked-servers)) arrive as ordinary broadcast
players and need nothing here: the server gives each an id of its own, keeps their build, and puts their home server
into their name state (`Bea · north`, at most 24 characters), so their label shows it. Built and tested without a game
(2026-11-17), with `coop-swarm` stand-ins on two linked servers; no game has seen one. Their pings and likes (when
both servers' link says `--link-signals yes`) and the world events of their server (`--link-events-*`) arrive the same
way, through the relay and `…/coop/events`, and need no setting in `mod.json` either ([Pings and
likes across a link](../../hosting/openstrand-link.md#pings-likes-and-fights-across-linked-servers) and "World events across a link"; built without a game, 2026-11-21).

The log says `OTHERS ready (broadcast)`, `RELAY online (broadcast)`, `RELAY refused this player: the server wants
another build`, and every 10 s `RELAY broadcast online near N taken N in .. (.. bytes) out .. (.. bytes) frames ..
accepted .. refused .. unknown .. malformed .. fetches .. clock offset .. ms rtt .. ms` (and `near with another
build N` when the server sees players of another build where this porter is). `mod_status` `"others"` has `"mode"`.
In the fake world the test is the relay socket: `mod_test_relay_drain` gives the client's next datagram for the
server, `mod_test_relay_deliver` hands it one from the server.

Tests: `crowd_test.cpp` (three Crowds and a bare client through the real server, `world/relay.cpp`, in memory, each on
a clock of its own: blobs, names, gear and cases with and without the settings, the cap, a player who goes quiet and
comes back, pulses, whole sets) with 13 mutants (CROWD_BLOB_LENGTH, _TYPE, _RANGE, _WHOLE, _EVENTS_OFF, _SEND_OFF,
_MIX, _CAP, _LEFT, _CARRY_LOST, _CARRY_BACK, _ROSE, _GATED); `test_others_broadcast.py` (three copies of the fake
world in group configs, each with a UDP socket to the real `openstrand-server`, and three `coop-swarm --mode broadcast`
stand-ins: bodies made and shown, the names over them, the stand-ins' too, gear and cases with the settings and none
without, a player leaving and coming back, the stand-ins leaving, this game's traffic) and its mutant
`fake-others-undressed.so` (a body removed while it still wears gear copies); `unit.cpp` for the config keys with the
mutants CONFIG_RELAY_MODE (`relay_mode`: broadcast accepted, pairs and any other value refused) and CONFIG_SHOW_OTHERS
(`show_others`: its three values, four that are none, refused without a relay).

The launcher's group configs use the broadcast mode.

## Other players' gear and carried cases

Configuration: `others_gear`, `others_carry` (on in the launcher's group play).

`"others_gear": true` (requires `others` and the game provider; default false) copies onto every other player's body
the gear that player wears.
`"others_carry": N` (0..32, default 0; requires `others_gear`, since the cases hang on the copy of the backpack) also
draws the carried cases of the N nearest other players.

- **What travels.** The server's blobs carry reliable events: type
  7 (the worn set, `gear.h` WornSender: once it has held for 5 s, on every new connection), type 6 (the carry summary,
  `carry_visual.h`) and type 16 (where each case sits, `carry_place.h`). `Crowd` keeps them per player: a set from
  one player is only ever shown on that player's body. With the setting off they are not sent and, arriving, are
  dropped and counted in `dropped_events`. Accepted from others, exactly:
  10 always; 7 with `others_gear`; 6 and 16 with `others_carry`. Never: cargo put down or picked up, structures,
  enemies, orders, vehicles, story, the cart's cases (18), the outfit, likes, or any other type. What a player
  carried is forgotten when they go quiet (it is taken again from the server's copy when they are heard again); what a player wears stays until a
  new set arrives.
- **Gear (`gear.h`, `Mirrors`).** One `Mirror` per body in a keyed set, by the player's id, sharing one injected `Api` as the name labels share
  `nametag::Tags`. Per body: copies made from this porter's matching pieces only after the body exists and its place can
  be read, hidden whenever the body is hidden (a stale player, a private room, a game event here), removed when the
  player leaves, forgotten (never touched) when the world is replaced. Another player has a save of their own, so
  nothing is made for them until their set has arrived. When a
  player leaves, their copies are removed one tick before their body (`others::undress`). The game is asked for at most 2
  new copies a game-thread tick over all bodies (30 players arriving at once once held the game
  thread for 5 s before bodies were made one a tick), and this porter's gear is read about once a second for all
  other bodies together instead of once per body.
- **Carried cases (`cargo_stack.h`, `Stacks`).** One `Stack` per body, the same shared `Api` and the same budget: at
  most 2 new case meshes a tick over all bodies. Of the other players only those who are
  connected and visible, whose body wears a copy of the backpack and who carry something are candidates; the
  `others_carry` nearest of them get their cases (a full backpack is up to 24 meshes), and one who has them keeps
  them until another is 2 m nearer (`others::Nearest`, the same rule as the name labels). With measured places a
  case goes exactly there on the backpack copy (hips and arms too), otherwise the summary's backpack cases are stacked
  by the layout. A hidden body or an unreadable backpack copy has none; a game event here: nobody.

Log lines: `GEAR player <id> ...`, `STACK player <id> ...`, `OTHERS player <id> shows N pieces of gear` / `carries N
entries`, and `GEAR N events of this porter's ... -> other players`. `mod_status` has `"gear_shown"` (`pieces`, `by`
key, `sets` taken) and `"cases_shown"` (`cases`, `by` key, `sets` taken, `dropped_events`).

### Dressed stand-ins (lab)

**In development, 2026-11-24.**

`coop-swarm --mode broadcast --gear [--weapon] [--cases N|MIN-MAX|varied] [--case-items ID,...]` makes its stand-ins
post what a porter's game posts (`mod/standin.h`, each choice from the player's id, the same every run): a gear set
with the backpack and, on about half, the wrist cuff; with `--cases` a carry summary of that many cases on the back
(`varied`: 2..5), each the small resins crate or an id no item has (drawn as the plain medium case); one `SWARM
dressed id=... pieces=... weapon=... cases=...` line per stand-in. A game with `others_gear` copies its own porter's
matching pieces onto each stand-in's body, and with `others_carry` N draws the cases of the N nearest (up to 32,
so a crowd of stand-ins all carry something; each case is one mesh, at most 2 made a tick).

#### A weapon in a stand-in's hand (lab)

With `--weapon` the set also names a weapon (`@weapon` and an ordinal). A game with `others_weapon` hangs a copy of one of its own porter's weapon entities (the ordinal modulo how many they have; none: a
`GEAR a player shows a weapon, and this porter has none to copy it from` line) on the body: `hand` at `HLP_R_Hand`,
`holster` where the porter's own weapon hangs, or any helper `HLP_...`. The lab command `weapon hand|holster|HLP_...
<stamp>` in `puppet.gear` moves it while the game runs (only the weapon's copy is replaced). The copy is one of the
body's gear copies: hidden with the body, removed one tick before the body, forgotten at a new world. Research and
open questions: [game_offsets.md, "A weapon on another player's body"](../../../mod/game_offsets.md#a-weapon-on-another-players-body).
Not for real players yet: a copied weapon entity belongs to no weapon slot, and whether that is safe is unknown
until a live run without fault records.

A live run with several real players at once must look at:

- the game thread's tick time and the `STACK slow` lines while many bodies get their copies and cases;
- the culling guard (`GUARD the culling job met a drawable ...`) and fault records, with many attached copies on
  bodies that hide, show and are removed (a cuff copy replaced at a terminal once left a drawable in
  the culling tree);
- the end-of-tick flush of deferred rep calls covers only this porter's own bodies (`REP` lines): whether attaching copies
  to other bodies leaves calls waiting on those bodies' queues is unknown (the comment `SEAM others_gear` in
  `mod.cpp`);
- every backpack copy gets an empty cargo carrier of the mod's own, kept for the life of the process (about 8.5 kB
  each): watch the memory over many arrivals and departures;
- that a body is never removed with copies still attached (the undress order), and that a world reload with others
  near leaves nothing behind;
- that each body shows its own player's gear and cases and not this porter's (another save, other gear).

Tests: `gear_test.cpp` (the set: budget, keys that leave, mixing, unreadable places, one shared reading, the
no-local rule; mutants GEAR_SET_BUDGET, SET_KEEP, SET_MIX, SET_SITE, SET_READS, SET_LOCAL), `cargo_stack_test.cpp`
(STACK_SET_BUDGET, SET_KEEP, SET_MIX, SET_FORGET), `others_test.cpp` `wearing`, `undressing`, `carrying` and `kinds`
(OTHERS_EVENTS_OFF, OTHERS_EVENTS_MIX, OTHERS_WEAR_BODY, OTHERS_WEAR_MIX, OTHERS_CARRY_LOST, OTHERS_CARRY_LIMIT,
OTHERS_CARRY_NEAREST, OTHERS_CARRY_FLAP, OTHERS_CARRY_HIDDEN, OTHERS_CARRY_PACK, OTHERS_CARRY_MIX, OTHERS_UNDRESS,
OTHERS_PLACE_FRESH), the config in `unit.cpp` (CONFIG_OTHERS_SHOW), and the fake world (`test_others_broadcast.py` (dressed stand-ins: each body with its own gear, the nearest carrier's cases, a player
without the settings taking nothing, a game event, players leaving and coming back; mutant library
`fake-others-undressed.so`).

Limits to know before running it live:

- A player over the limit is not shown; it is remembered and taken when somebody leaves.
- Bodies exist only in the Windows build; on other builds the players run without bodies.
- Whether many bodies each with a different animation hold as well as the crowd's 80 with one animation, and how they
  behave on uneven ground, are unknown until it runs.

Tests: `others_test.cpp` with a fake world of bodies and several players' Crowds on independent clocks, through the
real server (`world/relay.cpp`) in memory: several enter, walk, go stale, drop out and come back, leave and return; the
limit; animation samples and one-frame pulses per receiver; a new world. Mutants (`mutants.py`): OTHERS_STALE,
BODIES_HIDE, BODIES_REMOVE, BODIES_ONCE, BODIES_RATE, BODIES_MIX, and for the labels OTHERS_LABEL_BODY and
OTHERS_LABEL_NAME; and CONFIG_OTHERS in the unit test.

`mod_status` has
`"others": {on, near, connected, bodies, shown, sent, received, accepted, refused, unknown, malformed, mode}`
(`"mode"` prints `"broadcast"`) and `"labels_shown"` in every build.

## Gear looks and the BB pod light

Configuration: `others_gearlooks`, `others_gearlooks_apply` (both on in the launcher's group play).

The gear copies on another player's body are made from this porter's own pieces, so a gold backpack, the rain cover's level, a
shield's or a case's colours and the pod's light would show this player's state, not that player's. With `"others_gearlooks": true`
(requires `others_gear`) each game also sends, for every piece of gear its porter shows, the applied ArtPartsVariations (as the id
of the variation's GUID) and the live shader variables (hash, part, up to four values as half floats), and its BB's stress and pod
state. The events ride in front of the gear set in the same blob (`gearlook.h`; wire in the protocol reference), so there is
no new state kind and an older game ignores nothing but the extra events it cannot read whole.

- **Receiving.** With `"others_gearlooks_apply": true` a copy's variations are made equal to the wanted ones (the game's own add and
  remove calls; the resource of a variation is found among those this game already holds for the matching piece, nothing is
  loaded; one that is not held is left out and said) and each shader variable is added or set. A piece the sender said nothing
  about is left as it is. One change per body every 250 ms, after the piece's looks have held 0.5 s; every 2 s a piece is read back
  and set again if the game changed it. Without the apply key only what would be done is logged (`GEARLOOK player N shows ...`).
- **The BB.** The stress in percent (steps of 5) becomes a tier (calm below 35, uneasy from 35, stressed from 70, with 5 points of
  hysteresis; not working when the pod is blacked out) and the tier a light colour and intensity on the pod's copy. The
  stress-driven inside light is `0x4358C509` (`EDSBBPodShaderFloat3Type.LightColor`) and `0x381EB25B`
  (`EDSBBPodShaderFloat1Type.LightIntensity`); the pair `0x0978E0A1`/`0x2B11751D` is the pod's static bottom light
  (`BottomLightColor`/`BottomLightIntensity`, from the inventory resource's display colour), not its stress light
  (game_offsets.md, "Gear looks and the BB pod light"). The game writes its own stress light into the porter's visual table,
  while the mod writes the pod copy's ArtParts; whether the copy shows it is still unknown live. `dskit looks_read.py PID bb`
  (or `bbwatch SECONDS`) reads the stress and both candidate pairs from both tables on a running copy.
- **Limits.** At most 3 variations and 6 variables per piece, and what fits in the blob's 40 events behind the gear set (the BB
  first); the rest is left out. Not yet: variations the receiving game holds only in the accessory table, the item infos or the
  backpack and baggage configurations (the receiver looks through its own piece, its copy and its porter).

A live check of a real applied change (`dskit smoke gearlooks TAG`) needs two same-facility checkpoints whose worn
gear differs (backpack paint, rain cover level or shield variation) for the ArtParts part, and two distinct physical BB
stress tiers or a validated `GEARLOOKS_STRESS_PAD` for the pod light. The shared `ep3-28h` baseline has identical worn
gear, so a single-baseline run reports the exact missing pair instead of claiming a change. The first candidate pair is
`story-24-order15-taken` and `story-25-order15-done`. They start too far apart to see each other, so a run with two
checkpoints first moves both players to the same open ground of map area 100.
## Other players' skeletons

Configuration: `partner_skeleton` (on by default; off without `partner_animation`). Status: In development (built and
tested without the game; not yet verified in the real game).

The animation controls move a body the way the game's network turns them into a pose, which is close but not the
porter's own pose: the game's IK, aim and the rest of its changes after the network are not in the controls. With
`partner_skeleton` each game also sends its porter's whole final skeleton pose, and the other games write it over the
joints of their body (`skeleton.h`).

- **What is read.** The porter's model's current pose record (the same record the enemy pose stream reads,
  [game_offsets.md "final pose destination"](../../../mod/game_offsets.md)): every joint's local rotation and the hips'
  translation, after the game's network, IK and the rest of its own changes. The root (joint 0) and the mount points
  (`MTP_` joints, no mesh) are never sent; the fingers (`_H_` joints) only while the sample has room.
- **What travels.** One whole keyframe in each animation sample (at most every 50 ms): the layout (FNV-1a of the joint
  names), the joint count, the hips joint and translation (0.5 mm) and, per joint sent, a 32-bit smallest-three
  quaternion (within 0.35 degrees). It is the sample's last part (core `Animation::pose`, 1..1024 bytes); the server
  passes it on unread. The sample stays within the server's 1100 bytes: what the controls and carts leave is the pose's
  budget, and a sample with no room for the pose's joints goes without it. A 77-joint pose is 329 bytes.
- **What is shown.** The body shows the sample due at the presence's own presentation time, blended towards the next
  one, so the pose and the position stay in step. A pose whose layout differs from the body's skeleton is not used
  (`SKELETON player N's pose does not fit their body here`, once per player); the body then moves by its controls alone.
  The pose is written by the body's pose handlers on the game's animation workers ([posehook.h](../../../mod/posehook.h)),
  from a board of its own, as the enemy pose stream writes a puppet's. It fades in over 150 ms, holds the last pose
  300 ms when samples stop, then fades back to the body's own animation over 250 ms. Photo Mode keeps the pose shown.
- **Bodies without pose handlers.** The game's resident double has none, so for it the pose is written inside one detour
  on the game's SkinnedModel animate function ([animpose.h](../../../mod/animpose.h)): after the game poses a registered
  body, the detour writes the pose over its local joints (rotations of the joints the pose sets, the hips scaled by the
  body's fit ratio) and runs the game's own model-matrix and bounds steps for it. It is installed once at start-up when
  `partner_skeleton` is on (`skeleton_backend` auto or animate), after every pinned byte matches this build; on any
  difference it stays out (`SKELETON animate hook not installed: ...`) and the bodies keep their controls. A body the
  game stops animating is updated by the mod after `character_force_ms`, only while the porter is awake. The table
  holds `animpose_slots` bodies; more keep their controls. Ported with permission from Stranded Together.
- **Log.** `SKELETON this porter's pose goes out: N joints (layout ...)` once per skeleton; every 30 s `SKELETON poses
  sent ... shown ... mismatched ... refused ...` (with the hook up it ends with `animate: bodies, writes, refused by check, forced, game updates, table full`). Lab: `skeleton_log` adds `SKELPOSE` lines (this porter's and each
  body's joint rotations every 200 ms) and the command file `puppet.skeleton off|on` (with the run stamp) makes the
  bodies show their controls alone or their poses again.

## Bodies far away

Configuration: `body_detail_metres` (default 30), `body_hide_metres` (default 0 = off).

A body far away is small on screen, so what it costs is not worth it: with 32 bodies within 12 m, shadows off gave
4..8 fps and the cloth simulation off 2..4; hidden bodies are nearly free (STATUS.md, "What many players cost").
Each other player's body (not the lab's crowd) is therefore drawn without its shadow and without
its cloth simulation beyond `body_detail_metres` from this porter, and hidden (asleep, as a stale player's) beyond
`body_hide_metres` when that is set (`bodylod.h`). Each changes back only 5 m inside its distance (half the distance
when that is under 10 m), so a body walking along the boundary does not flip every tick. When this porter's place is
not known (loading) every body keeps what it has. A body that comes near again casts its shadow again and gets the
game's own cloth value back, read from that body before anything was set (no read that makes sense, 0..100: its
cloth is left alone). The calls are the game's own: `Entity_ExportedSetShadowCastingEnabled` (0x234cfa0, the body
and its children) and `SkinnedModel_ExportedSetPBDMaxDistanceMultiplier` (0x239f5a0 with 0, on the skinned model at
entity+0xb8; the value at +0x384), used only after their first bytes matched once per image; otherwise the log says
`PERF body rate, shadow and cloth calls unavailable` and far bodies keep both. A body hidden for its distance is a far
player on the HUD (`player_hud`): only the bodies that are drawn keep the HUD's marker away. Hiding is off by default
because the HUD markers already show far players and a hidden body's player still sends their updates. 0 turns either
off; both are 0..10000. The log says `BODIES N, beyond 30 m without shadow and cloth R, hidden beyond 0 m H` when the
numbers change (at most every 10 s).

The lab's switches (`puppet.cargo` commands, described in `mod.cpp` above `perfBodies`) stay for experiments and come first: `perfshadow 0|1` and
`perfpbd P` (percent) for the bodies beyond `perffar M` (0: every body; 9 and 999 give the policy back), `perfhide M`
instead of `body_hide_metres`, and `perfrate R`, `perfminlod N`, which the policy does not use (they changed nothing).

Tests: `bodylod_test.cpp` (the margins, a body walking out and back, hiding, this porter not known, a player who
left and came back, the HUD's drawn set without the hidden, the lab's switches first, the calls for one entity: none
for a fresh near body, the game's own cloth value put back, an unreadable or senseless one never set) with 9 mutants
(BODYLOD_FLAP, _MARGIN, _FORGET, _UNKNOWN, _DRAWN, _LAB, _SHADOW_FRESH, _OWN, _RESTORE); `unit.cpp` for the keys with
CONFIG_BODY_METRES.
