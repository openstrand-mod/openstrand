# Other players

The bodies of other players: presence, the broadcast relay mode, gear, carried cases and distance. Engineering
reference. Paths are relative to the repository root; a file name without a folder is in `mod/`. The server side: [The
relay (`--relay-port`)](../server-api.md#relay-udp-protocol), [Broadcast mode
(`--broadcast-*`)](../server-api.md#broadcast-mode), [How many players one player
sees](../server-api.md#near-cap-selection-and-viewer-choice), [Presence across linked servers
(`--link-presence`)](../../hosting/openstrand-link.md#presence-across-linked-servers).
Configuration keys: [configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

- [The broadcast mode](#the-broadcast-mode)
- [Other players' gear and carried cases](#other-players-gear-and-carried-cases)
- [Bodies far away](#bodies-far-away)

Configuration: `others` (off by default).

The transport is the relay of the players' own server (`core/relay.h`, [The relay](../server-api.md#relay-udp-protocol)). Config:
`"relay": "ADDRESS:PORT"` (numeric IPv4, on loopback, at the partner's address or at the listed `server`; "Group
play" above), `"relay_key"` (the group's key,
letters, digits, `-` and `_`) and `"player_id"` (this player's number on the relay, not 0); they require `others`.
The mod opens a second UDP socket connected to that address, reports this porter's position (none while loading or
in a cutscene), and feeds who is near and their datagrams to the sessions below. The log says `RELAY online`,
`RELAY offline: everybody near has left`, and every 10 s `RELAY online near N in .. out .. accepted .. refused ..`.
That is the relay's pairs mode (`"relay_mode": "pairs"`, the default); the broadcast mode is the next section but one.


Besides the one partner the mod can hold up to `"others": N` more remote players (0..32, default 0; requires
`puppet_probe`), **presence only**. Each one has

- a 64-bit id, given by whatever carries the datagrams;
- a presence-core session of its own ([Several peers](../wire-protocol.md#several-peers)): handshake, clock mapping, the interpolated
  pose with speed and flags, the adaptive presentation delay, and the animation samples (kind 10) when they arrive;
- the name it sends (its `nickname`, as the core's name events), kept with the session and logged; with
  `partner_tag` it is drawn over that player's body (the section on the partner's name, above);
- a body of its own, made like the partner's own body (`OwnBody`) and driven every game-thread tick by its own
  `Double` to that player's pose with that player's animation sample.

A body is hidden (asleep and invisible where it stands, still the mod's) while its player is not connected, is stale
(the core's rule: no pose for 1.5 s), is in a private room or cutscene, or while this game is in a game event or
loading. Hiding a made body does not hide what it brings with it: its Odradek arm and harmonica stayed shown and awake
in the air (live 2026-11-18, a tester's report), so they are hidden and put to sleep with it and put back when it shows
(`OwnParts`, `double.h`; the partner's own body too). It is removed when the player leaves. After a load every body is made again in the new world, one every
300 ms. A player who is down lies in the collapse pose, one caught by BTs in the drag pose, and a rider sits in the
riding pose without a vehicle (as the partner does without `partner_vehicle`).

Nothing that changes the world exists for others: no cargo put down or picked up, structures, enemies, orders,
story, time or rain, vehicles or carts, no map pin and no notices. The one exception, opt-in and in broadcast mode
only, is a catcher fight one game owns and others visit ([Fights with visitors](fights.md#fights-with-visitors)). What is only shown can be turned on: the gear each
player wears and the cases each player carries (`others_gear`, `others_carry`, the next section). Otherwise what this
porter sends them is his pose, his name and his animation controls (not what he holds, his wheels or his carts). The
partner path is not touched by any of it: with `others` at 0, or with no relay configured, no session exists and
nothing is sent.

## The broadcast mode

Configuration: `relay_mode`.

With `"relay_mode": "broadcast"` the same players reach each other through the server's broadcast mode (envelope
version 2: `core/broadcast.h` and `core/broadcast_client.h`; the server's side is `world/relay.h`). The mod then runs no session
per player: `Crowd` (`crowd.h`) holds one `ds::broadcast::Client`, which publishes this porter's pose and animation
controls once a tick to the server, and the server copies every update to each player near (every update within its
full distance, fewer beyond it, animation only within its animation distance), several players' updates to one
datagram, on the server's clock. What a player only shows of himself is state the server keeps, one blob per kind:
the name, the worn set, the carry summary and the carried cases' places, each blob one complete output of the same
senders the pairs mode uses (`nametag.h`, `gear.h` WornSender, `carry_visual.h` Sender, `carry_place.h` Sender), its
events written as the core's CARGO fields (`crowd.h` has the layout). The server hands it to a player who comes
near, to everybody near when it changes, and again to one who sees he missed a version.

`Crowd` and `Others` are both `others::Players`, so bodies, poses, name labels, gear and cases are the same code in
both modes. What is the same: the most players (`others`), who is taken when that many are near and who waits, the
accepted kinds (the name always, gear with `others_gear`, carried cases and places with `others_carry`; blobs of a kind
that is off are dropped and counted in `dropped_events`), what this porter sends (nothing of gear or cases without the
setting; the controls only), a blob shown only on its own player's body, a hidden body for a player who is stale, in a
private room or cutscene, or while this game is in a game event or loading. What differs:

- a player is connected while his presence arrives (a sample taken within the last 3 s; standing still he is sent
  twice a second) instead of while a core session is up; there is no handshake and no pair session number;
- what a player carried is forgotten when he goes quiet and taken again from the server's copy when he is heard again
  (nothing is resent: the server holds it); worn gear and the name stay;
- a blob is taken only whole: every event of its kind's type, and the kind's receiver completing its set exactly
  at the last event; anything else is refused and counted as malformed;
- the game's datagrams to the server do not grow with the players near it (pairs: a session's worth for each);
- every other check of a session's presence (the core's decoder for every value, order, freshness, impossible motion,
  one teleport in five seconds) is made per source by the client, and the source of every update is the server's own
  record of who sent it.

The server shows a player at most a number of the players near him (its `near_cap`, 32 on a friends server and 16 on
a public one; [How many players one player sees](../server-api.md#near-cap-selection-and-viewer-choice)): his friends first, then the nearest, kept while
they stay about as near. Those are the players his roster has, and nothing of the others near reaches the game, so the
mod's own `others` (at most 32) chooses among what the server sends. `"show_others": "friends"` or `"nobody"` asks the
server for fewer (the launcher's choice on the server comes first). Built and tested without a game (2026-11-17).

Players of a linked server ([Presence across linked servers](../../hosting/openstrand-link.md#presence-across-linked-servers)) arrive as ordinary broadcast
players and need nothing here: the server gives each an id of its own, keeps his build, and puts his home server
into his name state (`Bea · north`, at most 24 characters), so his label shows it. Built and tested without a game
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
`fake-relay-mode.so` (the setting ignored); `unit.cpp` for the config keys with the mutants CONFIG_RELAY_MODE and
CONFIG_SHOW_OTHERS (`show_others`: its three values, four that are none, refused in pairs and without a relay).

The launcher's group configs use the broadcast mode.

## Other players' gear and carried cases

Configuration: `others_gear`, `others_carry` (on in the launcher's group play).

`"others_gear": true` (requires `others` and the game provider; default false) copies onto every other player's body
the gear that player wears, as the partner's gear is copied onto the partner's body (`partner_gear`, below).
`"others_carry": N` (0..8, 0..32 outside release builds, default 0; requires `others_gear`, since the cases hang on the copy of the backpack) also
draws the carried cases of the N nearest other players, as `carry_visual` draws the partner's.

- **What travels.** Each pair's own presence-core session carries the same reliable events the partner path uses: type
  7 (the worn set, `gear.h` WornSender: once it has held for 5 s, on every new connection), type 6 (the carry summary,
  `carry_visual.h`) and type 16 (where each case sits, `carry_place.h`). `Others` keeps them per player: a set from
  one player is only ever shown on that player's body. With the setting off they are not sent and, arriving, are
  acknowledged and dropped like every other type ([Several peers](../wire-protocol.md#several-peers)). Accepted from others, exactly:
  10 always; 7 with `others_gear`; 6 and 16 with `others_carry`. Never: cargo put down or picked up, structures,
  enemies, orders, vehicles, story, the cart's cases (18), the outfit, likes, or any other type. What a player
  carried is forgotten when that session drops (it is sent again on connecting); what a player wears stays until a
  new set arrives.
- **Gear (`gear.h`, `Mirrors`).** One `Mirror` per body in a keyed set, key 0 the partner and a player's id another
  player, sharing one injected `Api` as the name labels share `nametag::Tags`. Per body it does exactly what the
  partner's mirror does: copies made from this porter's matching pieces only after the body exists and its place can
  be read, hidden whenever the body is hidden (a stale player, a private room, a game event here), removed when the
  player leaves, forgotten (never touched) when the world is replaced. Another player has a save of his own, so
  nothing is made for him until his set has arrived (the partner still falls back to what this porter shows). When a
  player leaves, his copies are removed one tick before his body (`others::undress`). The game is asked for at most 2
  new copies a game-thread tick over all bodies, the partner's first (30 players arriving at once once held the game
  thread for 5 s before bodies were made one a tick), and this porter's gear is read about once a second for all
  other bodies together instead of once per body.
- **Carried cases (`cargo_stack.h`, `Stacks`).** One `Stack` per body, the same shared `Api` and the same budget: at
  most 2 new case meshes a tick over all bodies, the partner's first. Of the other players only those who are
  connected and visible, whose body wears a copy of the backpack and who carry something are candidates; the
  `others_carry` nearest of them get their cases (a full backpack is up to 24 meshes), and one who has them keeps
  them until another is 2 m nearer (`others::Nearest`, the same rule as the name labels). With measured places a
  case goes exactly there on the backpack copy (hips and arms too), otherwise the summary's backpack cases are stacked
  by the layout. A hidden body or an unreadable backpack copy has none; a game event here: nobody.
- **The partner path** is the same code with key 0 listed first: with `others_gear` off and `others_carry` 0 it makes,
  sends and draws exactly what it did with the single mirror and stack, and no new game call or address is used for
  anybody.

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
matching pieces onto each stand-in's body, and with `others_carry` N draws the cases of the N nearest (up to 32
outside release builds, so a crowd of stand-ins all carry something; each case is one mesh, at most 2 made a tick).

#### A weapon in a stand-in's hand (lab)

With `--weapon` the set also names a weapon (`@weapon` and an ordinal). A lab game with `others_weapon` (refused in a
release build) hangs a copy of one of its own porter's weapon entities (the ordinal modulo how many he has; none: a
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
  bodies that hide, show and are removed (the partner's cuff copy replaced at a terminal once left a drawable in
  the culling tree);
- the end-of-tick flush of deferred rep calls covers only the partner's body (`REP` lines): whether attaching copies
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
OTHERS_PLACE_FRESH), the config in `unit.cpp` (CONFIG_OTHERS_SHOW), and the fake world (`test_others_partner.py`
`dressed`: the partner and three other players, each body with its own gear, the nearest carrier's cases, a player
without the settings taking nothing, a game event, players leaving and coming back; mutant library
`fake-others-undressed.so`).

**The seam to the transport.** `others.h` talks to a `Link`:

```cpp
struct Link {std::function<void(uint64_t to,const uint8_t* data,size_t size)> send;};
class Others {
    bool entered(uint64_t id,uint64_t nowMs);          // that player is near
    void left(uint64_t id,uint64_t nowMs);             // no longer
    ds::Error received(uint64_t from,const uint8_t* data,size_t size,uint64_t nowMs);
    void local(const Local&);                          // this porter, once per game-thread tick
    void tick(uint64_t nowMs);                         // handshakes, pings, presence, names
    bool animation(const ds::Animation&,uint64_t nowMs);
    std::vector<Shown> frame(uint64_t nowMs);          // everybody as shown now
    void clear(uint64_t nowMs);                        // everybody leaves
};
```

Times are the mod's monotonic milliseconds, the clock the core uses. Every call must come from one thread at a time.
In `mod.cpp` the seam is marked `SEAM`: `othersStart(self, link)`, `othersEntered`, `othersLeft`, `othersReceived`
and `othersStop`, called under the runtime lock: by the relay code from the network thread, where the partner's
socket is polled, and in the fake world by the test. Without `relay` nothing calls them, so `others` alone starts
nothing. `MemoryHub` in `others.h` is a link in memory for tests.

Limits to know before running it live:

- A player over the limit is not shown; it is remembered and taken when somebody leaves.
- Every pair has its own session, so this porter's upstream grows with the number of others (CORE.md).
- Bodies exist only in the Windows build; on other builds the sessions run without bodies.
- Whether many bodies each with a different animation hold as well as the crowd's 80 with one animation, how they
  behave on uneven ground, and the cost of N sessions on the network thread are unknown until it runs.

Tests: `others_test.cpp` with a fake world of bodies and several players on independent clocks over a link with
delay and loss: several enter, walk, go stale, drop out and come back, leave and return; the limit; a datagram of one
player given as another's; an unknown id; another build; a jump; animation samples and one-frame pulses per receiver;
a new world; a plain core as the peer. Mutants (`mutants.py`, 15): OTHERS_CAP, OTHERS_UNKNOWN, OTHERS_BUILD,
OTHERS_SELF, OTHERS_LEFT, OTHERS_ROLE, OTHERS_PAIR, OTHERS_STICKY, OTHERS_KINDS, OTHERS_STALE, BODIES_HIDE,
BODIES_REMOVE, BODIES_ONCE, BODIES_RATE, BODIES_MIX, and for the labels OTHERS_LABEL_BODY and OTHERS_LABEL_NAME; and
CONFIG_OTHERS in the unit test.

**The partner and others at once (fake world).** `test_others_partner.py` runs the real mod four times in one
process (`build/fake.so`: fake game memory with a partner body and up to eight other bodies, a fake label list, and
datagrams handed over by the test): A and B are partners over the two-player link, and the test is the relay between
A and the other players C and D (`mod_test_others_roster`, `mod_test_others_deliver`, `mod_test_others_drain`, test
exports of the fake build only). It shows: the partner connects and gets his body and name first; C and D come near
and each gets a session, a body and a label over that body; the partner link refuses nothing and loses nothing while
they are there, leave and come back; a game event hides every label; A's partner socket saw exactly the datagrams B
sent and A's sessions exactly the ones the relay carried; one of C's datagrams given to the partner's socket is
refused as another session, and one of B's given to the others as C's, D's or a stranger's is refused or dropped;
and with `others` set but no `relay` there is no session, no body, no datagram and no log line (the gear and cases
are the `dressed` property, above). Three mutant builds must fail it (`test_others_partner_mutants.py`):
`fake-others-to-partner.so` (a datagram of another player also handed to the partner's core),
`fake-others-no-relay.so` (sessions started without a relay) and `fake-others-undressed.so` (a body removed while it
still wears gear copies). `mod_status` now has
`"others": {on, near, connected, bodies, shown, sent, received, accepted, refused, unknown, malformed}` and
`"labels_shown"` in every build.

## Bodies far away

Configuration: `body_detail_metres` (default 30), `body_hide_metres` (default 0 = off).

A body far away is small on screen, so what it costs is not worth it: with 32 bodies within 12 m, shadows off gave
4..8 fps and the cloth simulation off 2..4; hidden bodies are nearly free (STATUS.md, "What many players cost").
Each other player's body (not the partner's, not the lab's crowd) is therefore drawn without its shadow and without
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
because the HUD markers already show far players and a hidden body's player still costs his session. 0 turns either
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
