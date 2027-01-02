# Character choice: each player picks the body the others see

**Status: built; Experimental in parts, see [STATUS.md](../../STATUS.md).** Each player chooses a character (Sam, Fragile, the porter, Die-Hardman, ...). Every other
player's game then draws that player as the chosen character instead of as Sam. The bodies are the game's own cutscene
actors, loaded by path and GUID and posed with the sender's real skeleton. Any number of players, each with their own pick.

The idea, the body list and the way a cutscene actor is loaded and posed come from the partner mod Stranded Together
(TrollTaylor/stranded-together@781ee2a), used with the author's permission; [CREDITS.md](../../CREDITS.md) is the record and
section 6 lists what each stage draws on. Addresses are RVAs (the partner's virtual address minus `0x140000000`; same game
build 13300582) and are marked **checked** (addresses checked against our code atlas: same function, same role) or
**partner, unverified** (taken from their notes, not re-derived here). Our own record is
[game_offsets.md](../../mod/game_offsets.md).

- [1. What the partner does](#1-what-the-partner-does)
- [2. What OpenStrand has today and the gap](#2-what-openstrand-has-today-and-the-gap)
- [3. Design for OpenStrand](#3-design-for-openstrand)
- [4. Staged build plan](#4-staged-build-plan)
- [5. Risks and open questions](#5-risks-and-open-questions)
- [6. Credit rows](#6-credit-rows)

## 1. What the partner does

### 1.1 Mechanism

**The body.** A character is one of the game's cutscene actors, a `DSControlledEntity` named by a path under
`ds/entities/cinematics/demo_*` and a GUID. Their table (`native/mod/body_table.{hpp,cpp}`) has 86 rows with append-only
numeric ids (the wire value), a key, a label, path, GUID, an `offered` flag (set only after a hidden run showed the body
spawned, validated and posed) and flags (`kSamSkeleton`: the body uses Sam's own Skeleton object; `kRecommended`: the
launcher's top group). 80 of the 86 are offered. Five draw nothing (wet, tar, particle and gold materials need the
cutscene's own effect) and one was never toured.

**Spawning** (`real_body.cpp` `BeginByPathGuid`, `partner_holo.cpp` `SpawnBeginField`). The game's own spawner is built from a
fake streaming reference: a temporary proxy holds the path string and the GUID, the spawner's constructor copies it, and the
copy registers path and GUID with the streaming manager. Then `StartSpawner`, poll the spawner's ready flags, `Realize`.
The streaming priority in the reference must be 0 (priority 7 made every spawn come back "loaded and cancelled"). The manager
is taken from the local player's own resource reference and its vtable is checked. After realize the body is checked
(resource is a `DSControlledEntityResource`, the entity is not a Humanoid or player, it has a SkinnedModel, 77 joints,
skeleton layout `BE39C83F`, the same 77 joint names in the same order as Sam) and refused if it has any AI, controller or
player component. Loads took 0.01 to 3 s. Removal waits until no animate hook is inside the body, then removes the entity
and releases the spawner.

**Posing** (`real_body.cpp` `Detour`, `ApplyBody`). A MinHook on the SkinnedModel animate function runs the original, then, for
the partner's model, writes the sender's local joint rotations over the body's pose with `WriteProcessMemory`, and calls the
game's own model-matrix and bounds functions as the original's tail does. Translations come from the body, not the sender:
the first ten plausible frames of the body's own pose are latched as its bind pose; the pelvis translation is the sender's
times a ratio (the body's rest pelvis length over Sam's); a leg check (thigh plus shin against Sam's 0.829 m) overrides the
ratio when the two differ by more than 8 percent (Heartman's first frames were a seated pose and sank his feet). A body
that uses Sam's own Skeleton object (Sam, the porter, the guard, the medic, the MULE Sam) is never scaled. Cutscene bodies
are not updated by the game for long stretches, so their tick forces the model update when the game has not updated the body
in 100 ms, and raises the body's update frequency to 240 Hz with the game's own setter, so the pose moves every frame.
Interpolation between received frames happens inside the animate hook at the moment the game updates the body.

**Choice and wire** (`body_choice.{hpp,cpp}`, section 5 of their doc). `my_character` is a key; it travels as the `body_id`
byte of every STJ1 joint frame (497 bytes for 77 joints, 30 Hz, 565 bytes per datagram, 17 KB/s each way). A receiver shows
the peer's id if the body is offered, else Sam. A change of the peer's id respawns the body only after it has been stable for
30 frames (about 1 s); the first id is taken at once. A peer that sends no joint frames is shown as a hologram after 3 s.
Cutscenes always show Sam on both screens: the body is removed when Sam goes to sleep (load, cutscene, knot space).
`room_outfit_rules.hpp` decides when the game is changing Sam's clothes.

**What rides on the body** (for scope only; each is its own large piece in their work). Gear entities copied by resource and
placed on the body's joints (section 12), backpack parts and colours (13), Sam's head items with one offset row per body
(`body_fit.hpp`: head offsets, Odradek anchor joint 35 or 5, "hoodless", own boots or scaled feet, `cover`: the body's own
mesh hides Sam's cap and glasses; rows for 80 bodies, tuned only for Fragile), the exoskeleton on a non-Sam body through a
second hidden Sam body that shows only the skeleton pieces (section 32, `exo_parts.hpp`, 41), the rain hood only on porter
suits (37, 50, `hood_fold.*`), suit colour and outfit (9, 27), held items (31), name tags (10), player collision capsule (11)
and re-aimed shots at a body that has no hit shapes (55).

**The self view** (section 8, 15, 16, 33, 34, 38, 43, 54). The player also sees themself as the character: the local Sam is
hidden through the mesh controller's global part mask (reason 63), a body is spawned and placed on Sam's world every frame
and posed from Sam's capture of the frame before; Sam's gear keeps drawing on his invisible skeleton. This needed the most
repair: the private room's black screen, a hidden Sam's paint wait, the clothes change, and in round 13 the body's physics
threw Sam into the air (a reported death loop), fixed by switching the body's collision off at realize plus a "throw guard"
(`self_throw_rules.hpp`: shake, drag and lift detectors over Sam's own motion).

**Robustness work** (section 53, `body_chain_rules.hpp`). A body chain real, hologram, marker, echo; load clocks that stop
while this game is paused; a refused body is not retried until a new world; a climb back to the real body after 60, 120, then
300 s, at most 5 times a world; no hologram while the peer's game is stopped.

### 1.2 Evidence they recorded

Hidden runs on `-SeedSaves complete-100`, exit 0, saves unchanged. Their own run ids:

| What | Run |
|---|---|
| Sam and Fragile, Die-Hardman, Cliff each load, are textured and mirror Sam's pose | `20261116-184029`, `-184259` |
| every id 1-16 loads in 0.01-0.10 s, stands in Sam's idle, feet on the floor | `20261116-200116-real-body-tour-all` |
| two games over loopback: guest sees host as Sam walking, host sees guest as Fragile (and Cliff) running; 300 of 300 joint frames per 10 s; rejects 0 | `20261116-202426`, `-193649` |
| a peer with no joint frames shows the hologram | `20261116-193451` |
| ids 17-86: every one streams, validates, latches (ratios 0.975 to 1.060, Sam's skeleton 1.000, child 0.750) | `20261209-092405-real-body-tour-new` |
| host Fragile, guest Sam, then both Fragile, with textures both ways | `20261207-165221`, `-165416` |
| pose smoothness above 60 fps (update frequency 240 Hz plus interpolation: repeats 45 percent to 0, jerk 1.8 to 0.15) | `20261117-144357`, `-154136` |
| the self body's collision threw Sam; the fix; the guard trips only on bad bodies | `20261212-001655`, `-004656`, `-022711` |
| hologram or marker stuck on the guest: the fixes | `20261211-233542`, `-022935` |

Not proven by them: two PCs over a real network, a pause longer than 3 s, a body change mid-session in a live run (unit tests
only), ids other than 1, 3, 5 (and 16) as the partner over the link, a close-up check of each body's head and Odradek fit,
memory or streaming cost per body (not recorded), and more than two players with different characters on one screen (their
third player body has no gear or outfit).

### 1.3 Addresses

All are RVAs. "checked" means the code atlas agrees on the function and its role; the note says how.

| RVA | Role (partner) | Mark | Note |
|---|---|---|---|
| `0x190AA00`, `0x190AD20` | game String constructor, destructor | checked | also pinned in `held.cpp`; atlas names the destructor `AssetPath::dtor_impl` |
| `0x2380870` | CreateSpawner | checked | pinned in `held.h`; function bounds and prologue agree |
| `0x237DF80` | StartSpawner | checked | pinned in `held.h` |
| `0x2375BA0` | Realize | checked | pinned in `held.h`; 50 callers |
| `0x1DE3F30`, `0x1DDB460` | streaming register, reference copy | checked | game_offsets "bytes match" |
| `0x236D163` | the spawner constructor's call of the reference copy | checked | atlas: `lea rcx,[rbx+0x188]; call 0x1ddb460` |
| `0x3C1DEC8` | streaming manager vtable | checked | game_offsets; used as an identity check in `held.h` |
| `0x3D07FA8` | spawner vtable | checked | game_offsets |
| `0x2379340` | spawner load step (priority 0 rule) | partner, unverified | the function exists and calls the streaming helpers; "priority 0 or the spawn is cancelled" is the partner's finding and is in game_offsets as theirs; no live run of ours |
| `0x23AA540` | SkinnedModel animate | checked | callers: the update handler `0x23A6670` and the forced update `0x239D890` only; its tail calls `0x1D8AA20` and `0x1D8A660` |
| `0x23AA83A` | animate's tail (model matrices at +3, bounds at +0x22) | checked | atlas: `call 0x1d8aa20` at `0x23aa83d`, `call 0x1d8a660` at `0x23aa85c` |
| `0x23A6670` | the model's update handler (animate, then cloth) | checked | calls `0x23AA540` then `0x23AA0F0` |
| `0x23AA0F0` | cloth step | checked | called right after animate |
| `0x1D8AA20`, `0x1D8A660` | model matrices, bounds | checked | position in the tail; role from the partner |
| `0x239D890` | forced model update | checked | callers include the four sites the partner names (`0x2495833`, `0x2F115FC`, `0x2F13938`, `0x36334D2`) |
| `0x3D0ADB8` | SkinnedModel vtable | checked | atlas `vtbl<SkinnedModel>`; game_offsets already has it from the same source |
| SkinnedModel `+0x48 entity, +0x170 Pose[2] (0x70 each), +0x250 index`; Pose `+0x20 skeleton, +0x30 joints (0x30 each)` | pose layout | checked | game_offsets "final pose destination" has the same arithmetic (`M+0x190+0x70k`, `M+0x1a0+0x70k`) |
| Skeleton `+0x20 count, +0x28 joints, +0x70 layout hash` | | partner, unverified | the count is used by game_offsets; the joint array and hash are not |
| `0x235F5A0` | `Entity::SetUpdateFrequency` (+0x204 under the SRW lock `0x147BC4828`, regroup `0x23FC0E0` on World `+0x130`) | checked | decompiled here; callers include `0x2CBF860` (cargo) and `0x3740100` (player) as the partner says |
| `0x234A530` | entity collision on or off (flag bit 14 of `+0x88`) | checked | decompiled: toggles bit 14 and sends `MsgDestroyCollisionVolume`; the partner's per-call vtable-slot check is theirs |
| `0x26D9120` | mesh controller apply (per part 1..88) | checked (role) | 89-step loop over the part masks; the formula and the byte-check sites inside it are the partner's |
| `0x26B4D80` | SetPartVisible (reason, mask words) | checked (role) | reason 29 writes `+0x8D8`/`+0xE68`, part 0 the word at `+0x338`; which word reason 63 uses for the self view is partner, unverified |
| `0x22B2770` | art part setter | checked (role) | indexes the art-parts table at `+0x108`; used by the exo carrier and part mirroring, later stages only |
| `0x2361EA0`, `0x234CEB0`, `0x2361E90` | set transform, attach with helper, set visible | checked | pinned in `held.h` |
| `0x147BC4E70`, `0x147AE90E0`, `0x1427C4880`, `0x14234D7A9`, `0x14234DA87`, `0x142711B40`, `0x1427313D4`, `0x1427F0B43`, `0x1423A7773`, `0x1424B3EF0`, `0x14195DF70`, `0x14236CFC0`, `0x1426A0DE0`, `0x1426C16D0`, `0x1426C1770`, `0x1426B4E40` | globals and sites used by the self view, gear and byte checks | partner, unverified | not needed before stages 7 to 9; each is checked in the stage that uses it |

## 2. What OpenStrand has today and the gap

**Other players' bodies today.** `mod/others.h` `Bodies` holds one `Body` per other player (key = the server's player id). A
`Body` is an `OwnBody` (a Sam made through the game's common entity creator from the resident double's resource,
`mod/body.h`, `mod/puppet.cpp`) driven by a `Double` (`mod/double.h`): placed and posed each tick from the player's presence,
their animation controls (`mod/controls.h`) feeding the game's own animation network, plus riding, death and drag poses.
`Bodies::drive` makes at most one new entity every `MakeEveryMs` and waits `QuietTicks` after an event (issue #10: a remake
too soon crashed). Gear (`mod/gear.h`), looks (`mod/looks.h`: suit colour, exos, cap, glasses), held items (`mod/held.h`),
carried cases, a collision capsule per body (`others_collision`) and name tags all hang on that body. `mod/bodylod.h` takes
shadows and cloth away from far bodies (`body_detail_metres`, default 30) and can hide them (`body_hide_metres`).

**How per-player look data travels.** Each game reads its own look (`looks::read`: the six outfit bytes and the exos index),
the sender (`looks::Sender`) encodes it as a CARGO event of type 7 with a mark in the ref (`1<<32` looks, `2<<32` held,
`3<<32` to `5<<32` gear looks), and `mod/crowd.cpp` posts the events as one blob of the Gear kind to the server's broadcast
relay. The server keeps one blob per player and kind, hands it to players who come near, and forwards changes. It never
reads the blob (`core/broadcast.h`: "State payloads are the adapter's"). The receiver (`Crowd::take`) unpacks the events into
`others::Shown` (`outfit`, `held`, `gearLooks`, `worn`) and the body draws them. A setting of the player's own that is
written by the launcher (`keep_own_look`, `look_player`, `look_from_other`) follows launcher, mod config
(`launcher/group_features.cpp`, `mod/config.cpp`), mod; a server rule follows owner window (`launcher/owner_rules.cpp`),
server policy (`world/world.cpp` `setPolicy`, `world/api.cpp` sentences), the launcher at Play, `mod.json`.

**Spawning an arbitrary entity.** `mod/held.h` is the game's cinematic-prop spawner (CreateSpawner, StartSpawner, Realize),
made for hand props and the thrown-prop copies: `Api` (`begin`, `poll`, `attach`, `visible`, `end`, `alive`), `Poll`,
`teardownPlan`, `AssetSpawn` (any path and GUID), `Hangers` (several bodies, one new prop per tick). The addresses are pinned
and byte-checked. Status: Experimental; the held-item descriptors were replicated live on 2026-12-10, but prop rendering ran
with `others_held_apply` off, so **the spawn route has not run in one of our games**.

**Skeleton sync (parked).** Branch `feat/skelsync`, commit `1ff6b99e`, not merged. It adds `mod/skeleton.{h,cpp}`: the
porter's final model pose (after the animation network, IK and the rest) packed as one whole keyframe per animation sample
(layout hash, hips translation at 0.5 mm, a bitmap of joints, a 32-bit smallest-three quaternion per joint; 329 bytes for 77
joints, at most every 50 ms), carried as the last part of the core's `Animation::pose` (1..1024 bytes, opaque to the core and
server, inside the server's 1100-byte sample). The receiver blends the sample due at the presence time to the next, fades in
over 150 ms, holds 300 ms, fades out over 250 ms, and writes the rotations over the body's joints from the body's pose
handlers (`mod/posehook.h`: the per-entity wrap of the game's `MsgModifyAnimatedPose` handlers, running on the animation
workers). Root and mount joints are never written. A layout the body does not share is left out. 9 skeleton tests and a crowd
mutant exist; it has never run in a game.

*Merge check* (a scratch copy of this branch, `cherry-pick --no-commit 1ff6b99e`): the code merges, with **7 files in
conflict, 13 hunks, all textual**: `mod/Makefile` (3 hunks: the source and header lists and two mutant lists, each side added
words), `mod/config.cpp` (1: the retired-keys list), `mod/crowd_test.cpp` (1: the mutant list), `mod/mod_runtime_presence.cpp`
(1: the drive call now reads `othersState->othersPlan.wants` in main; the skeleton line belongs after it), and the three
documents `STATUS.md`, `docs/TASKS.md`, `docs/reference/features/others.md`. `mod/mod_runtime_registry.cpp`, `mod/runtime.h`,
`mod/crowd.*`, `mod/config.h`, `mod/unit.cpp` and `core/*` auto-merge. One semantic follow-up: the branch's registry glue
names the old `othersPlan` location, so it needs a compile pass against main. Estimate: one day including a full game-free
run.

**The gap.**

1. No choice: every other player is drawn as Sam (a clone of the double). No setting, wire event, rule or launcher control.
2. No way to draw a non-Sam body as a player: the made body is always a Sam with the porter's animation network. A cutscene
   actor has no animation network, so it must be posed joint by joint, which needs skeleton sync and a pose write on a model
   the game does not update by itself.
3. Retargeting: skeleton sync copies rotations to a body of the same joint layout; bodies with other bone lengths need the
   bind-pose translations and a hips scale (nothing for this exists).
4. Many different bodies on one screen, each with a memory and streaming cost nobody has measured.
5. Rules: no server rule, no per-viewer limit, no fallback ladder for a body that does not load.

## 3. Design for OpenStrand

### 3.1 Principles

- Sam is the default and the fallback. A player who picks Sam, or whose pick is refused, unknown, not loaded yet or over the
  viewer's budget, is drawn by today's path (the Sam double clone) and nothing changes for them. A character body that fails
  never leaves a player without a body.
- Everything the partner fixed becomes a setting with a recommended default (3.9). Nothing here refuses a pick except the
  server owner's own rule and a body that is proven not to draw (the `offered` flag, which is data, not a limit).
- Any number of players: each game sends one character id and, only if that id is not Sam, its pose; each viewer decides
  per player from what it receives. No host, no pairing, no per-pair state.
- Cutscenes and the private room keep showing Sam. The game's own cutscene hides other players' bodies already; a character
  body is also removed while this game is in a cutscene or event, so no running sequence can bind a `demo_*` entity we made.
- The self view is a later stage with its own setting (3.8).

### 3.2 Data flow

```
launcher "My character" (default Sam)         server owner rule `characters` (default: every offered one)
        |  writes my_character                          |  read at Play, written as characters (the allowed set)
        v                                               v
                  mod config (my_character, characters, character_* settings)
                                   |
        own pick = choose(my_character, allowed)   -- never refused when it is Sam
                                   |
   +-------------------------------+-----------------------------+
   |                                                             |
character event (type 7, mark 6<<32, id)            skeleton pose in the animation sample
in the Gear blob (reliable state, versioned)        (only while own character is not Sam, or partner_skeleton is on)
   |                                                             |
               server broadcast relay (passes both on unread; near-cap and distance rules apply)
   |                                                             |
Crowd::take -> Shown.character                      Crowd animation -> AnimationShown.pose
                                   |
        viewer rule: allowed? offered? show_characters? within budget and distance? stable for character_stable_ms?
                                   |
          yes -> CharacterBody (spawn by path+GUID, validate, pose, place)      no -> Sam double as today
                                   |
                      lost, refused or timed out -> back to the Sam double (retry ladder)
```

**The pick travels with the presence, not with a session.** The id is a state event, so the server hands it to every player who
comes near and again when it changes, exactly like the looks and held events. A late joiner, a returner and a player who
walks into range all get it without any resend. The pose is separate and live.

**Why a Gear-blob event and not a new state kind.** `ds::broadcast::StateKinds` is 4 and every server and client knows it;
a fifth kind changes both ends. The looks, held and gear-look events already ride the Gear blob, which the server passes on
unread, so an old server keeps working and an old client ignores the event (the gear receiver skips unmarked events). The
blob has room: one event of 27 bytes, 40 events at most today.

**Wire (new, `mod/charwire.{h,cpp}`).** One CARGO event: type 7, `item` = id (u8) | 1<<8 (event version), `ref` = `6<<32`
(next free mark after `5<<32`; a test asserts the marks never collide). Sent first in the blob. An id outside the table, id 0,
a wrong version or a ref that is not the mark is ignored (the viewer draws Sam). Ids are the partner's ids, append only
(1 sam, 2 porter, 3 fragile, ... 86 soldier_afghan). The wire carries no key and no name.

**Where the server rule is enforced.** The server cannot read the blob, so the rule is enforced at both ends of every game:
the sender falls back to Sam when its own pick is not allowed, and every receiver shows Sam for any id the rule does not
allow, so a modified client cannot force a banned body on others who run the real mod. The rule reaches the mod the way
`free_build` does: the launcher reads the server's policy at Play and writes `characters` into `mod.json`; a change of the
rule applies at the next start (stated in the owner window, like its siblings).

### 3.3 The body table and what we offer first

`common/characters.{h,cpp}` (pure data, compiled by the mod, the launcher and the server tests; no Windows includes): id, key,
label, path, GUID text, `offered`, flags (`kSamSkeleton`, `kRecommended`), a fit row. It starts as the partner's 86 rows
(their ids, keys, paths and GUIDs, which are game data) with **our own `offered` flags**. A body is offered only after our
live tour (stage 6) shows it spawned, validated and posed in our games; until then it is `offered=false`, which every layer
treats as Sam.

| Batch | Ids | When offered |
|---|---|---|
| Recommended | 1 Sam (porter suit), 2 Porter, 16 Fragile (porter suit) | after stage 4's check; the launcher's top group, the partner's own recommendation |
| Story characters | 3 Fragile, 4 Die-Hardman, 5 Cliff, 6-15 (porter without suit, Deadman, Heartman, Mama, Lockne, Amelie, Higgs, guard, medic, Sam in the MULE suit) | after stage 6's tour; the partner's tours cover all sixteen, but only 1, 3, 5 and 16 were seen as the partner over a link |
| All characters (experimental) | 17-86 less the six the partner left out (20, 21, 38, 43, 45 draw nothing; 68 untested) | after stage 6's tour, per body; each keeps its own flag |

Labels are the partner's wording ("Cliff (Vietnam war, tar)"), sorted by character then outfit under the "All characters"
heading. A launcher picker lists only offered ids that the server's rule allows; the rest are shown greyed with the reason.

**Fit row** (the partner's `body_fit.hpp`, rebuilt as data in the same file): `pelvis_ratio`, `leg_ratio` (seed values from
their latch lines for ids 1-16: Fragile 0.957/0.990, Fragile suit 0.975/0.990, Die-Hardman 1.060/1.073, Cliff 1.060/1.049, Higgs
1.060/1.049, Deadman 0.986/0.964, Mama and Lockne 0.995/1.022, Amelie 0.975/0.991, Heartman 0.619/1.049, Sam-skeleton bodies
1.000; for 17-86 stage 6 records ours), `own_skeleton` (not `kSamSkeleton`), `tag_height` (the name tag's lift over the head:
Fragile and the child are lower), and for later stages `cover`, `odra`, `porter_suit`, `feet`. The ratios are checked against
the live latch at run time, not trusted.

### 3.4 Spawning

`mod/charbody.{h,cpp}` (pure rules, the same `Api` shape as `held.h`: `begin`, `poll`, `validate`, `place`, `end`, `alive`,
`forgetWorld`; the native side reuses `held.cpp`'s pinned spawner calls by moving them into one shared `spawner` unit rather
than copying them). One `CharacterBody` per shown player, owned by the existing per-player `Body` as an alternate drawn form:

1. The wanted form changes from Sam to character id X for player P (3.7 rules). The Sam body stays made and parked (asleep,
   hidden, its parts hidden with it, as `Double::parts` does today) so going back is instant; only its drawing is off. Its
   gear copies follow whichever body is shown (stage 7).
2. `begin`: refused unless this game is not stopped (pause menu, load, cutscene, event: the same gate `Bodies` uses) and the
   per-tick heavy budget allows; the spawner is made from the table's path and GUID with priority 0, the body is created away
   from every player (60 m below the porter, as the partner does) so a half-made body is never seen, with its **collision off**
   (checked entity switch `0x234A530`, the partner's round-13 lesson: a body that keeps its physics shapes can push a player
   standing in it; our collision capsule for other players is separate and stays, `others_collision`).
3. `poll` with a timeout (`character_load_ms`, default 20000, not counting time this game was stopped). Realize.
4. `validate` (all must hold, else refuse this id for this world): resource is a `DSControlledEntityResource` with the table's
   GUID; the entity has no AI, controller or player component and is not a Humanoid or player entity; `[e+0xB8]` is a
   SkinnedModel (vtable `0x3D0ADB8`, back pointer to the entity); its skeleton has 77 joints and the layout our skeleton sync
   expects (its own FNV-1a hash over the joint names, the same function `skeleton.h` uses) and the names match Sam's in
   order. A body with another layout is refused, with one log line, never posed wrongly.
5. Latch the bind pose and fit (3.6), set the update frequency (3.5), then show: place at the player's position, set visible,
   hide the Sam body. The first show waits for the first usable pose (`character_pose_wait_ms`, default 3000) so a bind-pose
   body is never seen; if no pose comes, the player stays Sam.
6. Lifetime. A body is removed (the `held::teardownPlan` steps: remove the entity if realized, cancel the load otherwise,
   release the spawner only when safe, leak rather than free an entity the game may still hold) when its player leaves, their
   pick changes (after the debounce), the setting or rule turns off, the budget drops them, this game starts a cutscene or
   event or a load (everything is forgotten without native calls on a new world), or the game removes echoes. After an event
   the remake waits `QuietTicks` like every other body.
7. Failure ladder. A load that fails or times out refuses that id for this world and the player stays Sam; after
   `character_retry_s` (default `60,120,300`) the id is tried again, at most `character_retries` (default 5) times a world,
   and at once after a new world or when the player picks again. These are the partner's numbers made settings. A body that
   loaded but cannot be used (validation, a fault in the pose write) stays refused until a new world (2026-12-16: it was the
   whole session; a check read while the body was still streaming in would have left the player as Sam until the game was
   restarted).

A body costs a load and nothing else when two players pick the same character: the streaming manager reference-counts the
model, so the second entity shares the resource set and adds its own instance only (this is inferred, not measured; stage 6
measures it).

### 3.5 Posing: skeleton sync plus a pose write the body accepts

**Sender.** Skeleton sync as parked, with one rule change: it runs when `partner_skeleton` is on **or** the own character is
not Sam. A Sam-only server therefore sends no extra bytes from players who kept Sam (the default), and a character player
sends 329 bytes per 50 ms in the animation sample (6.6 KB/s, about 40 percent of the partner's per-direction rate), only inside the
server's animation distance (the server forwards animation only to players near). The sample's pose already carries what a
cutscene actor needs and the double's controls cannot: IK, aim, cover, riding, the death and drag poses, because it is the
sender's final pose. The root and mount joints are not sent, so placement stays the presence transform's job.

**Receiver.** For a character body the pose is written, never the animation network (a cutscene actor has none). The write
sits behind one interface with two backends, chosen in stage 4:

- **A. Our `posehook` wrap** (per entity, already written for enemy puppets): wrap the body's `MsgModifyAnimatedPose`
  handlers and write the blended rotations in the callback, with the body's own board. Preferred: no global hook.
  *Unknown:* whether a spawned cutscene actor has such handlers and receives the message at all (the partner's body is posed
  after animate, and the game updates cutscene bodies rarely). Stage 3's live check logs the handler count of each body.
- **B. The partner's route**: a MinHook on SkinnedModel animate (`0x23AA540`, checked) with the byte checks it needs (prologue,
  tail, the two call targets, vtable), a detour that calls the original, then for our bodies writes rotations over the pose
  being made (state 4, 77 joints of 0x30 bytes, 77 matrices of 0x40) and calls `0x1D8AA20` and `0x1D8A660` as the original's
  tail does, with `WriteProcessMemory` so a bad page fails instead of faulting. It is proven by the partner over many runs.
  A global hook on one function that runs for every model: a detour that compares an atomic and returns for models that are
  not ours, no logging, no allocation.

Either backend gets the same inputs from `skeleton.h`: the pose blended between the two samples due at the presentation time,
the fade weights, the layout check. Then the **drive**: the body must be updated every frame to show motion. Raise its update
frequency to 240 Hz with the game's own setter (`0x235F5A0`, checked; called on our own entities only, from the game thread,
at most 8 tries per body), and force the model update (`0x239D890`, checked) every tick when the game has not updated the
body in `character_force_ms` (default 100). The partner measured: without the boost the body was posed 60 times a second
whatever the frame rate and 45 percent of frames repeated at 110 fps. Our blend already interpolates between samples, so no
interpolation is needed inside the hook.

**Not updated while hidden.** A hidden or far body gets no forced update (the partner counted 293 wasted forced updates in one
reload).

### 3.6 Retargeting for non-Sam rigs

All 80 offered bodies share Sam's 77 joint names in the same order, so rotations map by index; bone lengths differ. The rule:

- **Rotations:** the sender's local rotations, as sent, for every joint set in the sample. A joint not set keeps the body's
  own value.
- **Translations:** the body's own bind-pose translations, latched from the pose buffer's first plausible frames before any of
  our writes (the partner latches ten; ours latches until two consecutive frames agree within 1 mm, at most 30, setting
  `character_latch_frames`, default 10). A body on Sam's own Skeleton object has Sam's translations and needs no latch.
  *Open:* whether the Skeleton resource holds a reference pose we could read instead of the latch; the partner did not look and
  the latch's one failure (Heartman) is covered by the leg check below.
- **Hips:** the sample's hips translation, scaled by `pelvis_ratio` (body bind pelvis length over Sam's), where the ratio is
  taken from the fit row and checked against the live latch; when the pelvis and leg ratios differ by more than 8 percent the
  leg ratio is used (Heartman). The ratio is clamped to 0.75..1.25 (the child body sits at the clamp, 0.75, and its feet may be
  a little off on slopes: stated, not fixed).
- **Root** (joint 0) is never written: the entity transform from presence places the body.
- **Scale** is never written. Feet are not scaled to Sam's boots in the first stages (the body keeps its own shoes).
- A female or child body plays Sam's motion on its own proportions: stated limitation, same as the partner's.
- **Arms of a wide body:** a body whose torso is much wider than Sam's turns both upper arms out about their own z by its
  fit row's `arm_spread_deg` (Deadman's five bodies 14 degrees, every other body 0), else Sam's arm angles lay its hands
  against its jacket (a tester saw Deadman without hands; [VERIFICATION.md](../VERIFICATION.md#deadmans-hands)).

The pure part (`mod/charfit.{h,cpp}`) takes the latched local translations, Sam's reference lengths, a fit row and the sample,
and returns the joint writes; tests use the partner's recorded ratios as fixtures, and mutants break the leg check, the clamp
and the root rule.

### 3.7 Who is shown as what: the viewer's rules

`mod/character_rules.h` (pure). For each other player, each tick:

1. `wanted id` = the player's character event if it is a known offered id the server rule allows and `show_characters` is on,
   else Sam.
2. **Stability.** A change of the wanted id takes effect after it has held for `character_stable_ms` (default 1000, the
   partner's 30 frames); the first id is taken at once; going back to the shown id restarts the count, so a player flapping
   between two picks never respawns the body.
3. **Budget and distance.** The nearest `character_bodies` players whose wanted id is not Sam and who are within
   `character_metres` get their body; the rest keep Sam. Defaults 8 bodies and 80 m (3.9; to be set from stage 6's
   measurement). Selection uses a margin like `bodylod` (a player who has a body keeps it until they are more than 5 m past the
   boundary or another is clearly nearer, and a body is never dropped within `character_hold_s`, default 10 s, of its show), so
   people walking near the boundary do not respawn. A tie breaks on the lower player id, so every game picks the same.
   `character_kinds` (default 4, 0 = no limit) additionally limits the number of different characters loaded at once (a
   second player with a character already loaded costs less).
4. **Hidden players.** A player who is stale, in a private room or a cutscene, or while this game is in an event or load, is
   hidden by today's rule; their character body is hidden and not driven, and removed after `character_hide_s` (default 30).
5. Far bodies get the same shadow and cloth reduction as Sam bodies (`bodylod` works on any entity: the shadow call and the
   skinned model's cloth multiplier).

### 3.8 The self view (stage 9, own setting)

**Status: built and checked live (2026-12-16, on the merged v0.4.1 build).** `self_character` (default **on**, launcher: "See myself as my character",
Me group, under Show other players as their characters): a player who picked a character other than Sam also sees themself as
it. Code: [`mod/selfview.h`](../../mod/selfview.h) (the pure rules and the pinned game side) and
[`mod/mod_runtime_selfview.cpp`](../../mod/mod_runtime_selfview.cpp) (the tick after the other players' bodies).

- **Hiding Sam.** The local Sam stays the player; only his own meshes are hidden, through bit 63 of the mesh controller's
  part-0 word (`DSPlayerEntity + 0xA60`, word `+0x348`), which SetPartVisible (`0x26B4D80`) never writes and ApplyMeshControl
  (`0x26D9120`, test at `0x26D91EF`) reads as a global condition. Checked as roles in the atlas
  ([game_offsets.md](../../mod/game_offsets.md#self-view-hiding-the-own-sam-from-stranded-together)). Sam's gear is not part of
  his model and keeps drawing on his skeleton. Every write checks the porter's vtable, the controller's back pointer and the
  memory, and uses an interlocked operation.
- **The body.** A second `charbody` Bodies (one slot) makes the own pick 60 m under Sam with its collision off and checked,
  keeps it there, visible, while `charpose` latches and fits it, then places it on Sam every tick. Its pose is Sam's own pose
  record of the frame before, published on the board the animate hook reads (the hook is now installed by its first caller,
  so this works in solo play too).
- **Between the ticks.** The tick runs about 20 times a second; the game draws many more frames, and Sam, his gear and the camera
  move in each of them. Until 2026-12-21 the body, its pose, the hiding of Sam's own pieces and the cargo cases were done in the tick
  only, so above 20 frames a second the character jerked, and Sam's own pack (shown again by the game every frame) was drawn smoothly
  beside it. Now `Runtime::selfViewFrame` does those four things in every game frame between two ticks (`mod_game_thread_frame`). It
  decides nothing: the tick arms it while the body stands in, and a new world, Photo Mode or a tick that stopped coming leaves the body
  to the next tick (`selfview::frameFollows`). The cases follow where the pack copy will be, not where the last frame left it. The
  body's update rate is raised to the game's 240 Hz step (3.5) so that its pose is made in every frame. The stats line counts the
  frames and how far the body was from Sam in them.
- **Other players' bodies between the ticks.** They had the same fault: placed and posed in the tick only. Each tick now puts the player's place and pose on a line, and `Runtime::charactersFrame` shows every body a
  little in the past of it in every game frame ([`mod/glide.h`](../../mod/glide.h): a little more than the longest of the last ticks'
  distances, 55 to 120 ms), between two places the ticks really gave; the exo carrier and the cargo cases go along. A teleport (over
  5 m in a tick) is shown at once. A carried player has no line: the body stays placed in the tick with what carries it.
- **Other players drawn as Sam, too.** The game's double goes to its mover target in the frame after it is set, so a target set only by
  the tick moved it in the same steps (live 2026-12-21: 16 moves a second at 58 frames a second, 17 m away). `Runtime::othersGlide`
  puts each goal on the same kind of line before the tick drives the body, and `Runtime::othersFrame` sets the mover target in every
  frame between (`Double::follow`, which does nothing unless the double is still driven by the mod). The tick's check that the game has
  not taken the double back accepts the target of one frame before as well, since the game may draw a frame behind. The double is
  updated by the game at 60 Hz; it is raised to the 240 Hz step like the character bodies.
- **Riders** ([`mod/rideseat.h`](../../mod/rideseat.h), 2026-12-21). A player in a vehicle was left to the tick: his place is his own
  game's, 150 to 500 ms old, while the vehicle under him here moves in every frame. Live before: in the driver's game the passenger was
  5 to 7 m behind the truck, in the passenger's game the driver 1.8 to 2 m ahead of his seat, both moved 16 times a second. Now
  `Runtime::ridersFrame` reads every vehicle that can carry a rider here (this porter's own, the driven followers, the display
  vehicles) in every frame, and a rider's body is put in the seat of the vehicle as drawn: a driver where his own sample says he sits
  in his vehicle, a passenger in the seat that the vehicle's path of the last 2.5 s brings nearest to the place he sent, at his height
  (within 0.4 m: the roof is 0.8 m or more above the cab), and that seat is kept for the ride once he was within 25 cm of it
  (`rideseat::Seating`; a rider keeps one place from getting on to getting off). Matched afresh from every late sample, a passenger
  in the cab was put on the third roof row for seconds while the truck drove a curve (live 2026-12-21): a roof place passes within a
  metre of where the cab was a moment before. A vehicle's path starts again after a jump (a teleport), and one that is not read for
  500 ms is dropped with its riders' seats. A Sam body goes to its mover target a frame later, after that frame's vehicle physics, so its target is led along
  the vehicle's velocity over the last 80 ms by the frame interval (at most 50 ms; Stranded Together leads its riders the same way).
  Led by the last frame's own step instead, the driver slid 0.5 m to and fro, as the physics moves the truck 1 or 2 steps in a frame.
  The `RIDERS seat as drawn` log line measures the body against the seat it was given, as each frame draws the vehicle; it cannot
  see a wrong seat, so a second line measures how near each passenger's samples come to the path of the seat he has. While the
  truck drives, his samples are mostly over a metre from it (the passenger's game draws its own copy of the truck, which strays
  from the driver's): the seat is found when he gets on, with the truck standing, and kept. For a character body (placed at once,
  not a frame later) the line measures a frame of the vehicle's travel, not what is drawn. Live after, at 11 m/s, against the true
  cab seat: the passenger in the driver's game 7 to 8 cm (median), no frame over 0.5 m in 12 s of circles.
  No seat found (no vehicle here near him): the tick places him as before.
- **The check.** `dskit smoke smooth` counts the movements of all of this against the frames drawn, in both copies, and is in the
  default `dskit prepush` list. One copy plays as Fragile and the other as plain Sam, so it sees its own character, a character and a
  Sam body. It fails a copy under 40 frames a second, where the fault cannot be seen.
- **Order.** The bit goes on only after the body stands in (live, on Sam, a hook write since its registration and writes
  within 250 ms); it is cleared first whenever the body stops standing in; a bit found with no body is cleared (the partner's
  repair of a lost clear).
- **Plain Sam.** (A terminal is no cutscene here, see below.) In a load (`Loading`, `AreaChanging`, `FastTravel`, `WaitCloseLoadingScreen`, `Setup`,
  `DirectIntoPrivateRoom`), the private room, a cutscene (`Cutscene`, `Movie`, `InGameCutscene`, `InGameActing`, the knot
  space, Heartman's room, the onsen, the staff roll) and a game over the body is taken away and made again after charbody's
  quiet time; while the game changes his clothes (the streaming component busy), hides him itself, or the game state does
  not read, it is only hidden. After each, a hold of 1 s (0.5 s after the clothes change) so a camera cut never flashes it.
  The pause menus and Photo Mode keep the last decision. The game's own stopping-event test is not used: it also holds for
  the weapon wheel, a radio call and terminals, where the body simply stays on Sam. Vehicles, ladders and ropes keep the body.
  A terminal sets `TerminalOperation` together with `Cutscene` while the porter still stands there and is drawn; that pair alone is not counted as a
  cutscene (`selfview::inScene`, 2026-12-28; before it Sam was seen at every terminal).
- **Throw guard.** Sam's position is judged in 1 s windows while the body stands in (shake, drag, lift; the partner's
  thresholds); riding, his capsule out of the world, a teleport or a frozen tick make a window not judged. Two bad windows
  take the body away for this world, a second trip for the session; the log says `SELFVIEW Sam is being thrown`.
- **The camera inside the body.** The game fades its own Sam when the camera comes very close (against a wall); the body has
  no such fade. While the HUD's camera is within 0.5 m of Sam's upright line (0.7 m to count as far again) the body is
  moved under the ground, still posed, and the bit stays on, so nothing is drawn there (`camera inside` in the stats).
- **Cargo menu figure.** Built 2026-12-28 after the partner's section 15 (`menufigure.*`, `mod_runtime_menufigure.cpp`). The figure is an entity of its own
  (work object `0x7be79b0`, figure at `+58`). While it stands for this porter a second character body takes its place and pose, and only its own
  meshes are hidden (its top parts, given back when the menu closes): backpack, boots and cases there stay the game's. The previews of the private room (kinds 6 and 7) show Sam's own clothes and stay his.
- **Friends through my own menus.** A friend's character is kept, hidden, while I am in the pause or cargo menu, and shown again the tick it closes
  (`charplan`). Their gear is kept too, but only in a menu that is nothing else than the cargo menu (`selfview::onlyCargoMenu`): a terminal, scene, room
  or load can change this porter's clothes and with them what the copies were made from (crash of 2026-11-30). After a terminal it is made again after 1.2 s
  instead of 8 (`selfview::CalmEvent`): whoever only stood at a terminal wears what they wore before.
- **The pack under its load.** The game shows other parts and joints of the backpack when it is loaded (cover, straps, the frame pulled out). A copy was
  always the empty pack. `packlook.*` reads the porter's own pack (which pieces and parts show, how far the frame is out), sends it with the gear's looks,
  and sets the copies so, in every frame for the pieces the game keeps hiding.
- **Boots.** Sam's boots are an entity of their own and hung on no helper, so they were drawn over the character's. `chargear::ownPieces` hides them with
  the rest of the porter's own pieces.
- **Own gear on the self body.** Built 2026-12-16 (`character_gear` and `self_character`, no new key). While the body stands in for Sam, `tickGear`
  lists a wearer under `SelfGearKey` on `selfBodyOf()`; gear.h copies the porter's own pieces onto it with the pick's places and fit (stage 7), the
  cases of the porter's own cargo go on the backpack copy (cargo_stack.h, read through `tickCarry`), and the porter's own pieces that have a copy are
  hidden (`chargear::SourceHider`) and shown again the tick the body stops standing in, the camera goes inside the body, or the cargo menu moves them.
  The backpack stays the porter's own when the cases cannot be drawn. Checked live (see VERIFICATION.md): the copies sit on the joints within 12 mm;
  the game shows the hidden pieces again every tick, so they are hidden again each tick. The BB pod (and the baby) follow Sam's pod part, so the game hides
  them under the self view's part mask; their nodes count as worn while the self body stands in (`chargear::podFollowsMask`), and the pod now shows on
  the self body (6 copies). Hiding again costs about 2 to 11 us a tick (worst tick about 1.3 ms). The pack beside the torso after a clothes change
  (found 2026-12-17): the wearer was listed only while the body stood in, so a clothes change (body hidden, Sam shown) or the camera inside the body
  took the copies off; when the body stood in again a new mirror waited for a stable plan (about 4 s) and meanwhile the porter's own pack drew on his
  hidden skeleton, which a character's shape does not fill. Now the copies stay on the body while charbody keeps it live (`chargear::selfGearBody`:
  standing in, latching, under the ground with the camera inside, or hidden; they follow its visibility), only the hiding of the porter's own pieces
  follows standing in, and the pod rule follows our bit on the mask. A new body's first stand-in (after a load or a new pick) waits, latched under
  the ground with Sam shown, until its copies are made (`chargear::SelfWait`, at most 12 s, logged as `CHARGEAR own gear: the self body waited`).
- **The own gear is not solid** (found 2026-12-21). Each copy is the porter's own piece made again from its resource and brings that piece's
  collision; on the self body it stands where the porter stands and shoved him. A player drawn as Deadman or Fragile who stood still on open
  ground slid 28 m in 16 s (the public build too); with `character_gear` off, or as Sam, 0 m. Every 250 ms while the copies are wanted, each
  entity worn on the self body (`gear::snapshot`) that reads solid is switched off with the game's own switch (`chargear::SelfUnsolid`,
  `passenger::nativeSolid`: Entity::SetCollisionEnabled, as for a rider's body); logged once as `CHARGEAR own gear: N pieces on the self body made
  not solid`. Live with the fix: 13 pieces switched, 0 unread, 0 m in 20 s.
- **Other players' characters are solid, their gear is not** (found 2026-12-28). The capsule of `others_collision` ([`collide.h`](../../mod/collide.h)) was refused on every
  character body: `Enable` and `Configure` add a capsule to the world only while the owner's collision flag (`+0x88` bit 14) is set, and charbody clears that for good. The
  mod now makes the last call itself (`AddRemoveWorld`) for a `DSControlledEntity`. What other players wear is switched off like the own gear (`othersGearUnsolid`): their
  bodies stop the porter, not their packs.
### 3.9 Settings

Player settings go in `mod.json` through the launcher; the server rule is the owner's. Defaults are recommendations; none of
the numbers is a refusal.

| Setting | Where | Default | What |
|---|---|---|---|
| `my_character` | launcher "My character" (Me group) | `sam` | the character others see; the key from the table; an unknown, not offered or not allowed key is sent as Sam with one log line and a note in the launcher |
| `characters` | server rule (owner window, group Other) | `all` | which characters players may use: `all` (every offered), `recommended`, `sam` (nobody changes), or a list of keys (`sam,porter,fragile_suit`); Sam is always allowed |
| `show_characters` | launcher (Me group) | on | see other players as the characters they chose; off draws everybody as Sam (for a weak PC) |
| `character_bodies` | mod config | 8 | how many other players are drawn as characters at once; the nearest are; 0 = no limit |
| `character_kinds` | mod config | 4 | how many different characters are loaded at once; 0 = no limit |
| `character_metres` | mod config | 80 | beyond this a character player is drawn as Sam; 0 = no limit |
| `character_hold_s` | mod config | 10 | a body is not dropped for the budget sooner than this after it was shown |
| `character_stable_ms` | mod config | 1000 | a changed pick takes effect after this long |
| `character_load_ms` | mod config | 20000 | a load that takes longer is given up (time this game is stopped does not count) |
| `character_retries` | mod config | 5 | tries a world for a failed id; 0 = never retry |
| `character_retry_s` | mod config | `60,120,300` | the waits between tries |
| `character_pose_wait_ms` | mod config | 3000 | how long a body waits for its first pose before the player stays Sam |
| `character_force_ms` | mod config | 100 | forced model update when the game has not updated the body this long |
| `character_latch_frames` | mod config | 10 | frames of the body's own pose latched as its bind pose |
| `character_hide_s` | mod config | 30 | a hidden player's character body is removed after this long |
| `self_character` | launcher (Me group, stage 9) | on | see yourself as your character (3.8) |
| `character_gear`, `character_looks` | mod config (stages 7, 8) | on | gear and look copies on character bodies |

The launcher shows the first three and `self_character`; the rest are mod config for people who tune. The server's policy text for the rule
(`world/api.cpp`) reads: "Characters: players may appear as any offered character." / "Characters: players may appear as
Sam, Fragile (porter suit) and Porter." / "Characters: everybody appears as Sam." / "Characters: players may appear as: ...".

## 4. Staged build plan

Each stage is sized for one person. Effort is working days including tests and review. Shared hot files (`mod/config.cpp`,
`mod/config.h`, `mod/unit.cpp`, `mod/Makefile`, `mod/runtime.h`, `mod/mod_runtime_registry.cpp`) are touched only where stated:
stage 2a owns every character setting in the config; stage 3 adds one glue file, `mod/mod_runtime_characters.cpp`, with its
Makefile and `runtime.h` lines, and later stages work inside `mod/charbody.*`, `mod/charpose.*` and that glue file.

| Stage | Name | Days | Depends on | Can run in parallel with |
|---|---|---|---|---|
| 0 | Merge skeleton sync | 1 | none | 1, 2b, 4a |
| 1 | Table and rules (pure) | 2 | none (header frozen after half a day) | 0, 2b, 4a |
| 2a | Wire, config, crowd | 2 | 1 (header) | 2b, 2c, 3, 4a, 5 |
| 2b | Server rule and owner window | 1.5 | 1 (header) | everything |
| 2c | Launcher "My character" | 2 | 1, 2b (rule text) | 2a, 3, 4a, 5 |
| 3 | Spawn, validate, remove, place | 3 | 1; live check needs 2a and 2c's config | 2a, 2b, 4a, 5 |
| 4a | Retarget math (pure) | 1.5 | 1 (fit row) | everything |
| 4b | Pose write and drive | 3.5 | 0, 3, 4a | 5, 2c |
| 5 | Budget, ladder, cutscene rules (glue) | 2 | 1, 2a, 3 | 4b |
| 6 | Tour, measure, offer | 2 | 4b, 5 | none (serial live work) |
| 7 | Gear on character bodies | 4 | 6 | 8 |
| 8 | Looks, hood, head cover, exo carrier | 3 | 6 | 7 |
| 9 | Self view | 8 to 12 | 6, 7, 8 | none |

Total to the first usable release (stages 0 to 6): about 17 days of work, about 9 elapsed days with three people working side by side.
Each stage names one live check and what the games must show.

### Stage 0: Merge skeleton sync (1 day)

- Files: `mod/skeleton.{h,cpp}`, `mod/skeleton_test.cpp`, `core/core.{h,cpp}`, `core/tests/animation.cpp`, `mod/crowd.*`,
  `mod/config.{h,cpp}`, `mod/unit.cpp`, `mod/mod_runtime_registry.cpp`, `mod/mod_runtime_presence.cpp`,
  `mod/mod_runtime_tick.cpp`, `mod/runtime.h`, `mod/runtime_enemyanim.h`, `mod/Makefile`, docs.
- Work: apply `1ff6b99e` on current main; resolve the seven textual conflicts (section 2); fix the `othersPlan` move; keep its
  default (`partner_skeleton` on) until stage 4 changes the sender rule. The owner decides whether the merge is published
  before character choice; the merge itself is local.
- Game-free: the 9 skeleton tests, the crowd tests with its `CROWD_NO_POSE` mutant, the core animation test, the config
  mutant `CONFIG_PARTNER_SKELETON`, then the repository's full game-free run.
- Live check (two games): both on a group server, partner A runs, jumps, crouches and gets on a bike; B's log shows
  `SKELETON poses sent` equal to A's count, `mismatched 0`, and B's Sam body shows A's pose (lab `skeleton_log` rotations of
  the body within 1 degree of A's own pose record).

### Stage 1: Table and rules (2 days)

- Files: `common/characters.{h,cpp}` (table, fit rows, parse and format of a key list), `common/characters_test.cpp`,
  `mod/character_rules.{h}` and `mod/character_rules_test.cpp` (own pick, allowed set, receiver decision, debounce,
  budget and kinds selection with hysteresis, retry ladder), `common/Makefile`, `mod/Makefile` test lines only.
- Game-free: unique ids and keys, ids stable (a golden list of the first 86), GUID text well formed, path prefix,
  `offered` implies a path, Sam always allowed, list grammar (unknown key refused, duplicates, case), every receiver
  decision (not offered, not allowed, `show_characters` off, no event yet, flapping id never respawns, first id at once),
  budget stable under walking, same pick on all games by id tie-break, retry delays.
- Mutants: `CHAR_ID_REUSED`, `CHAR_NOT_OFFERED_SHOWN`, `CHAR_RULE_IGNORED`, `CHAR_SAM_REFUSED`, `CHAR_DEBOUNCE_OFF`,
  `CHAR_FIRST_ID_WAITS`, `CHAR_BUDGET_FLAP`, `CHAR_TIE_RANDOM`, `CHAR_RETRY_UNBOUNDED`.
- Live check: none of its own (pure); stage 3's check exercises the table.

### Stage 2a: Wire, config, crowd (2 days)

- Files: `mod/charwire.{h,cpp}`, `mod/charwire_test.cpp`, `mod/crowd.{h,cpp}` and `mod/crowd_test.cpp` (the event first in the
  Gear blob; a `Shown.character` for each player), `mod/others.h` (`Shown`), `mod/config.{h,cpp}`, `mod/unit.cpp` (every
  setting of 3.9, validation ranges, defaults), `mod/mod_runtime_presence.cpp` (read own pick, give the sender).
- Game-free: encode and decode round trip; every malformed form ignored (wrong mark, version, id 0, id 87, missing item);
  the event never reaches the gear receiver as a piece of gear; three `Crowd`s through the real relay in memory, each with its
  own pick, each seeing the other two; a late joiner gets it from the server's copy; the server passes it unread (old server
  fixture); config defaults and ranges.
- Mutants: `CHARWIRE_MARK_COLLIDES`, `CHARWIRE_VERSION_ANY`, `CHARWIRE_ID_RANGE`, `CROWD_CHARACTER_DROPPED`,
  `CROWD_CHARACTER_MIXED` (player A's id shown for B), `CONFIG_CHARACTER_DEFAULT`, `CONFIG_CHARACTER_RANGE`.
- Live check (two games): A has `my_character` fragile, B sam, on a group server: B's log says `CHARACTER player A: fragile
  (id 3)` within 2 s of A's join and again after B reloads; A's log says `CHARACTER player B: sam`; no body changes yet.

### Stage 2b: Server rule and owner window (1.5 days)

- Files: `world/world.{h,cpp}` (`characters` in `setPolicy` and the policy items; validated through the table), `world/api.cpp`
  (sentences), `world/policy_test.cpp`, `launcher/owner_rules.cpp` and `owner_rules_test.cpp` (a Text rule in group Other with
  the four forms explained), `launcher/playflow.*` (write `characters` into `mod.json` from the policy answer), presets
  (friends, solo, public: all default `all`), docs `docs/reference/server-api.md`.
- Game-free: the rule parses and rejects unknown keys; a list keeps Sam; policy answer carries it; the owner table and the
  server code agree (the existing test that fails when they differ); the launcher writes the allowed set and none when `all`.
- Mutants: `OWNERRULES_CHARACTERS_MISSING`, `POLICY_CHARACTERS_ANY`, `POLICY_CHARACTERS_NO_SAM`, `PLAYFLOW_CHARACTERS_DROPPED`.
- Live check: none with a game. Start `openstrand-server`, set `characters` to a list, read the policy answer and check the
  rule and sentence; the in-game effect is stage 2c's.

### Stage 2c: Launcher "My character" (2 days)

- Files: `launcher/main.cpp` (a drop-down in the Me group: "Recommended" then "All characters (experimental)" sorted by name;
  entries not offered or not allowed greyed with the reason; a note: "Others see you as this character. You still see
  yourself as Sam."), `launcher/core.{h,cpp}` (config writes `my_character`, `show_characters`), `launcher/group_features.*`,
  `launcher/options_text.cpp`, `launcher/advice.cpp` (personal: never the host's style), `launcher/core_test.cpp`.
- Game-free: `config()` writes `my_character` only when not Sam; an unknown or disallowed saved pick falls back to Sam and says
  so; the list shown is exactly the offered, allowed set; the option text and advice tests; the launcher's mutants.
- Mutants: `LAUNCHER_CHARACTER_UNOFFERED`, `LAUNCHER_CHARACTER_DISALLOWED`, `LAUNCHER_CHARACTER_ALWAYS_WRITTEN`.
- Live check: the launcher window, driven as the existing launcher checks do, picks Fragile, starts a group game; the game's
  log shows `my_character fragile` and, on the second game, stage 2a's line.

### Stage 3: Spawn, validate, remove, place (3 days)

- Files: a new `mod/entityspawn.{h,cpp}` (the pinned calls moved out of `held.cpp`; `held.h` keeps its names), `mod/charbody.{h,cpp}`,
  `mod/charbody_test.cpp` (the lifecycle against a fake `Api`: begin, poll, timeout, validate, refuse, teardown plan in every
  state), `mod/mod_runtime_characters.cpp` (glue), `mod/runtime.h`, `mod/Makefile`, `mod/fake_memory.h` fixtures.
- Work: stage 3 shows the body at the player's position **unposed** (its own bind pose, a T or A pose) and hides the Sam body.
  It also logs, per body, the handler count for `MsgModifyAnimatedPose` (decides stage 4's backend), the realize census
  (physics instances), load time, and the process's private memory before and after.
- Game-free: every `Api` outcome; a body that fails validation is refused for the world; world change forgets without native
  calls; teardown for each realized/alive/loaded combination (the `held` table); timeout ignores stopped time.
- Mutants: `CHARBODY_NO_VALIDATE`, `CHARBODY_COLLISION_ON`, `CHARBODY_LEAK_ON_REMOVE`, `CHARBODY_DOUBLE_RELEASE`,
  `CHARBODY_TIMEOUT_COUNTS_PAUSE`, `CHARBODY_NO_FALLBACK` (a failed load leaves the player without a body).
- Live check (two games): A as `fragile_suit` standing, then walking; B sees a solid Fragile body at A's place following A's
  position (unposed), the Sam body parked, `[CHARACTER] spawned ... in N ms`, validation passed, 0 physics instances.
  Then A picks an id whose table row carries a deliberately wrong GUID (a test build): B keeps A as Sam and logs the
  refusal, and A's own screen is unchanged.
- Built (game-free parts tested; the live check is still to do): `entityspawn.*` holds the spawner calls (`held.h` forwards to it),
  `charbody.*` the lifecycle and the native checks, `mod_runtime_characters.cpp` the glue behind the presence tick. Until the
  character event and the config keys are merged, nobody is wanted as anything but Sam (the two reads at the top of the glue are
  the merge point) and the lab forces a character: write `character <player id | all> <key> <run stamp>` into `puppet.character`
  (key `off` or `sam` clears it). The log carries `CHARACTER begun`, `spawned <key> for player <id> in N ms`, `validation`,
  `census` (the `MsgModifyAnimatedPose` handler count and the physics instances), `memory` (private memory before and after),
  `removed`, `refused`.

### Stage 4a: Retarget math (1.5 days)

- Files: `mod/charfit.{h,cpp}`, `mod/charfit_test.cpp`.
- Game-free: the fit from latched translations; pelvis ratio, leg check (Heartman fixture), clamp, root untouched, scale
  untouched, a joint not set keeps the body's value, hemisphere handling, NaN rejected, 77 joints; partner's recorded
  ratios as fixtures (credit in the test header).
- Mutants: `CHARFIT_LEG_CHECK_OFF`, `CHARFIT_NO_CLAMP`, `CHARFIT_ROOT_WRITTEN`, `CHARFIT_SCALE_WRITTEN`, `CHARFIT_HIPS_UNSCALED`,
  `CHARFIT_LATCH_ONE_FRAME`.
- Live check: none of its own; stage 4b's.

### Stage 4b: Pose write and drive (3.5 days)

- Files: `mod/charpose.{h,cpp}` (both backends behind one interface: `posehook` wrap and the animate hook; the byte checks),
  `mod/charpose_test.cpp`, `mod/posehook.{h,cpp}` only if the cutscene body needs an extension, `mod/skeleton.*` (sender rule:
  runs when own character is not Sam), `mod/mod_runtime_characters.cpp`, game-free fixtures in `mod/fake_memory.h`.
- Work: choose the backend from stage 3's handler logs; install the hook only when `my_character` or a viewed character
  needs it (never mid-game, the partner's rule; the setting `character_pose_hook` auto/on/off, default auto); drive
  (update frequency, forced update, not while hidden); the first pose gates the show.
- Game-free: every byte check refuses a changed byte (mutant per site), a torn read is skipped, a pose of another layout
  refused, fade in, hold and out through the real `skeleton.h`, forced-update only when stale, no write to a body that is
  hidden, removal drains the hook before the entity goes (a fake animate caller).
- Mutants: `CHARPOSE_NO_BYTE_CHECK`, `CHARPOSE_WRITES_FOREIGN_MODEL`, `CHARPOSE_REMOVE_BEFORE_DRAIN`, `CHARPOSE_FORCE_WHILE_HIDDEN`,
  `CHARPOSE_LAYOUT_ANY`, `CHARPOSE_SENDS_WHEN_SAM`.
- Live check (two games): A as Fragile (suit) walks, runs, jumps, crouches, rides a bike; B sees a Fragile body doing the same
  motion with feet on the ground, no bind-pose frame at the show, and the log's `[pose]` counters show writes with zero
  rejected or torn; with A switched to Sam the second game's body is the Sam double again after 1 s.

### Stage 5: Budget, ladder, cutscene rules (2 days)

- Files: `mod/mod_runtime_characters.cpp`, `mod/character_rules.*` (wiring), `mod/bodylod.*` (reduction applied to character
  bodies), `mod/mod_runtime_presence.cpp` (hide rules, event gate), docs.
- Work: the budget and kinds selection, hold time, hidden removal, cutscene and event removal with the `QuietTicks` remake
  rule, the retry ladder on a failed body, the stopped-time clock, `show_characters` off, the server rule on the receiving
  side, a world change.
- Game-free: with 20 fake players of 6 characters, the budget picks the nearest 8 and at most 4 kinds, the same on every
  game; no flapping on a boundary walk; a cutscene removes every body and the remake waits; a refused id comes back on the
  ladder and then stops at `character_retries`.
- Mutants: `CHARACTERS_BUDGET_OFF`, `CHARACTERS_KINDS_OFF`, `CHARACTERS_CUTSCENE_KEEPS_BODY`, `CHARACTERS_RETRY_NEVER`,
  `CHARACTERS_SHOW_OFF_IGNORED`, `CHARACTERS_RULE_ON_RECEIVER_IGNORED`.
- Live check (three games, one PC if the machine allows it, else two plus a stand-in that posts presence and the character
  event): each of three picks a different character; each screen shows the other two as theirs with the right limit
  (`character_bodies` set to 1 for the test: the nearer is a character, the farther Sam); one starts a cutscene and the
  others still show them as Sam-or-hidden as before.

### Stage 6: Tour, measure, offer (2 days)

- Files: `common/characters.cpp` (`offered` flags, ratios for 17-86), `docs/reference/features/characters.md` (the player
  and engineering reference), `docs/design/character-choice.md` (status), `STATUS.md`, `docs/TASKS.md`.
- Work: spawn every table body in turn near one player (lab command), record load time, validation, latch ratios, physics
  instances, process private memory and the graphics memory of the first body, the second instance of the same body and the
  Nth distinct body; fix the three numbers `character_bodies`, `character_kinds`, `character_metres` from the measurement;
  set `offered` per body; list bodies that draw nothing as unoffered.
- Game-free: the table tests (offered ids have ratios inside the clamp), golden list.
- Live check (two games): the tour runs on one game while the other watches one of each offered batch posed; the numbers are
  written into the stage's record.

- Tool: `dskit chartour TAG` (`tools/dskit/kit/chartour.py`, README "Character tour") spawns every table body in turn on a warm
  pair and writes the record (spawn time, validation, joints, layout, handlers, physics, memory, latch ratio, poses, verdict) as JSON and
  a markdown table; it changes no `offered` flag, that follows from the record.

### Stages 7 to 9 (later, outlined)

- **7 Gear on character bodies (4 days). Built 2026-12-16, verified live (two copies on one PC).** `mod/gear.*` copies
  attach to the character body (backpack with its cases, pouches, weapons on the backpack, hip crate, the BB pod). The
  partner places each gear entity on the body's joints in its animate hook with a pose relative to a joint (their sections
  12, 13, 26, 39). Ours lets the game do it (`mod/chargear.*`, [game_offsets.md](../../mod/game_offsets.md) "Helpers on a
  character body"): the game's helper lookup falls back to a skeleton joint of that name, so each copy is attached to the
  joint Sam's helper is on, by the joint's name, with Sam's helper matrix as its local matrix; the body's own helper of the
  same name on the same joint wins; a helper the porter's model does not place on a joint of its skeleton (the cuff) is
  measured from this porter's own piece on its nearest joint. The copies follow the body that is shown (none while a
  character body is being made), come off a character body before its entity goes, and the carried cases go with it. A
  fit column (`characters::gearFitFor`, the child 0.75) scales Sam's offsets. Config `character_gear` (default on); lab line
  `GEARFIT` (with `puppet_probe`), and `dskit chartour` records it per body.
  Live check (2026-12-16, the other player as Die-Hardman and as Fragile with a loaded backpack): every piece on its joint
  (backpack with ten cases, hip racks, pod with the baby, ammo pouch, the cuff measured onto the right hand), each copy 0 mm
  from where the same piece stands on that joint of the watching game's porter while standing, moving with the body while
  it walked; pick switches (Die-Hardman, Fragile, Sam) and a terminal event on the watching game (body away and back) moved
  the copies without a fault. Later live runs (child, bodies with helpers of their own, a terminal event and the private room's load): the baby on a body's own helper was 322 mm off (the game-local negation) and the child's baby 40 mm (offset unscaled), both fixed; open: after the room's load the baby's own offset was once not read (161 mm off); held props
  (`others_held`, off by default) still hang on the hidden Sam body; the name tag is not drawn over a character body
  (stage 8's tag height). Found on the way: a piece with an offset of its own from its helper (the baby in the pod) needs
  that offset as it is; gear.h gives a Sam double's copy the negated one (`gameLocal`), which on a character body put the
  baby 160 mm on the wrong side of the pod's helper. A Sam double's baby is likely mirrored the same way, which would
  explain the BB seen floating outside the pod on other players' Sams; not changed here (it needs its own live check).
  Done 2026-12-16 for Sam doubles (`samLocal`, the offset as it is): read live, the copy's baby stood within 1 mm of where the
  porter's stands in its pod, in both games; see VERIFICATION.md, "Other players' Sams: the baby in the pod".
- **8 Looks, hood, head cover, exo carrier (3 days).** `mod/looks.*` suit colour and exos tint on bodies that wear the porter
  suit (`porter_suit` ids 1, 2, 15, 16, 23, 46, 52, 53), the rain hood only on those, `cover` rows (porter, guard, security,
  Demens, soldiers, Die-Hardman, Higgs hide Sam's cap and glasses), the exoskeleton on a body with its own skeleton through a
  hidden Sam body that shows only the skeleton pieces (the partner's carrier), name tag height. Live check: A as Fragile in
  the rain with a speed skeleton; B sees her suit colour, no hood on a non-suit body, the skeleton pieces on her legs.
  Status (2026-12-16): built (`mod/charlooks.*`, `mod/mod_runtime_charlooks.cpp`, setting `character_looks`, default on)
  and run live on two copies on one PC indoors (record in [VERIFICATION.md](../VERIFICATION.md#character-looks)): the
  sender reads its skeleton type and hood and sends them with its looks; the carrier is checked (its part tree) and shows
  only the pieces of the type, followed through type changes; the hood shows on Fragile and not on Die-Hardman or Deadman;
  Die-Hardman's covered head drops what hangs on Sam's head helper; tags stand 0.4 m over each body's head joint; the
  carrier and body go at an event and come back after it, and go when the player turns back into Sam. Not yet seen: the
  hood raised by real rain (indoors, a lab stand-in raised it), the exos tint on the carrier (the sender wore no tint), the
  suit colour visibly changing Fragile's suit, and a story load with a carrier up. Seen later (2026-12-16): real rain raising the hood, the exos tint on the carrier, the carrier coming back after the private room's load; the suit colour shows only on the raised hood (the body's suit does not change).
  Suit colour, 2026-12-17: the character models do not read the game's suit colour variable (0x2967E719): set and read back on Fragile's porter
  suit, the Bridges porter and Sam's MULE suit, none changed, while the game's own Sam and a Sam double turned red all over; only Sam's porter-suit
  parts read it, among them the carrier's raised hood. So no character body takes the colour and the carrier's hood takes the body's (none):
  the hood now matches the suit under it (`charlooks::Plan::hoodSuit`).
  Tags, 2026-12-16 (tester reports of v0.4.0: names missing at times, Deadman without hands): the tag stands on the
  character body whatever `character_looks` says (`charlooks::tagBody`; v0.4.0 put it on the hidden Sam body, so no name
  was drawn over any character); the HUD's three names go to players' bodies before cases on the ground
  (`nametag::LabelsAtOnce` 3, body-less labels after bodies); a tag refused three times is asked for again when next
  shown. Live: 17 characters in front close-ups (`dskit chartour --front`), each with its name and its hands drawn; the
  Deadman report was not reproduced ([VERIFICATION.md](../VERIFICATION.md#names-over-character-bodies)). Found
  2026-12-17: his suit's black gloves lie against his black jacket on Sam's arm angles; his bodies now turn the arms out
  (3.6, [VERIFICATION.md](../VERIFICATION.md#deadmans-hands)).
- **9 Self view (8 to 12 days).** Built 2026-12-16 (3.8): hide Sam and place the body, the private room, loads and cutscenes, the
  clothes change, collision off and the throw guard; the cargo menu figure since 2026-12-28; gear is stage 7's (the seam in 3.8).
  Live (merged build): walking, running, a bike ride, a real private room entry and exit (cutscene and load: plain Sam),
  the camera against a wall (the body goes under the ground), the second game unchanged, never thrown; a clothes change
  outside a load not yet seen. The plan was: own setting, default off, own stages: hide Sam and place the body (3), the private
  room, clothes change, loads and cutscenes (3), collision-off and the throw guard (2), cargo menu figure (2), the gear
  already shown from stage 7 (1). Live check: one game with `self_character` on rides a bike, enters the private room and a
  cutscene, and is never thrown; the second game's screen is unchanged.

## 5. Risks and open questions

1. **The pose write on a cutscene actor (the biggest risk).** The partner's route is proven but is a global hook on the animate
   function; ours (posehook) is the safer route and works for enemy puppets, but it is unknown whether a spawned cutscene
   actor has the `MsgModifyAnimatedPose` handlers and receives the message when the game rarely updates it. Stage 3 measures
   it; stage 4b has both backends and the cost of falling back to the hook is about a day. If both fail the design falls
   back to the Sam double for everyone (no character choice) and nothing else is harmed.
2. **Our spawner has not run live.** The held-prop and thrown-prop spawns were never run in one of our games (their apply
   settings are off). Stage 3's live check is the first proof; the partner's code is evidence for the route, not for our port.
   The streaming priority rule (`0x2379340`) is theirs only.
3. **Memory and streaming per body.** Never measured by anyone. A character is a full model with textures and cloth. The
   defaults (8 bodies, 4 kinds, 80 m) are guesses to be replaced by stage 6's numbers; `show_characters` off is the safety valve.
   Game stalls on a first load of each body (up to 3 s in the partner's runs, off the game thread in the streamer) must not
   hitch the game: one spawn per tick and not while this game is loading.
4. **Many bodies updated at 240 Hz.** Each live character body costs an update every frame. The partner has two bodies; with
   8 the cost is unknown. `character_force_ms` and the update frequency are settings; the frequency boost can be lowered per
   body beyond some distance (open).
5. **Cutscene entities bound by a running sequence.** Unknown whether a `demo_*` body we made can be bound by a sequence that
   uses the same body. The rule (no spawn during a cutscene or event, remove at their start) is the cheap guard; the live
   check in stage 5 must include a story cutscene.
6. **Gear without a gear anchor.** Until stage 7 a character player has no backpack, weapons or pod on the others' screens
   (stage 7, built 2026-12-16: the gear hangs on the body's joints).
   The first release offers characters with this limit stated plainly in the launcher text; it is a real visual loss, and
   the reason the Recommended group is small at first.
7. **Hostile mode and aimed shots.** Only the Sam body has physics hit shapes (17 of 63 parts); Fragile has none, so a shot
   at a character body flies through it (partner section 55). `hostile` and the group's shot sync must be checked against a
   character body before the first release that has both; if needed re-aim onto the body the way the partner does.
8. **Cutscenes keep Sam.** In our game other players' bodies are hidden while this game is in a cutscene, and a player in a
   cutscene is hidden for the others, so nobody sees a character there and nothing new is needed. If a later feature shows
   players inside a shared cutscene (the partner's two-player case), it must show Sam; this design does not change that.
9. **Bodies that draw nothing.** Five wet, tar, particle and gold bodies; they stay unoffered. Other bodies may show a
   material problem in our game that theirs did not; stage 6 offers per body.
10. **Skeleton sync is unproven live and unpublished.** It has never run in a game; stage 0's check is its first. It is parked
    on the owner's decision; character choice cannot ship without publishing it.
11. **Reference pose.** The bind pose is latched from the first frames of a body; a bad latch (Heartman) was caught by the leg
    check only because the partner found it by eye. Reading the Skeleton resource's own reference pose would remove the
    guess; not researched.
12. **Server rule is enforced by the clients.** The server cannot read the blob. A modified client can still send a banned id;
    every honest receiver draws Sam for it, but nothing stops a modified receiver. This matches every other look rule here
    and is stated in the owner window.
13. **Head height and name tags** differ per body (Fragile, the child); the tag lift is a fit column, not measured.
14. **A body change mid-session** (a pick changed while others watch) is covered by the debounce and the lifecycle tests; the
    partner proved it in unit tests only and nothing of ours has run it. Stage 5's live check includes one change.

## 6. Credit rows

Each stage draws on the partner's files at 781ee2a (the code, design and research are theirs; ours is rewritten for the
server's relay and any number of players). Their `docs/real-partner-body.md` section numbers are given.

| Our stage and files | Partner path | What is taken | Kind |
|---|---|---|---|
| 1: `common/characters.{h,cpp}` | `native/mod/body_table.{hpp,cpp}`; `docs/real-partner-body.md` 2, 48; `docs/game-data-index.md` | the 86 rows (ids, keys, labels, paths, GUIDs, flags) and their `offered` evidence as a starting list | data, research |
| 1: `mod/character_rules.h` | `native/mod/body_choice.{hpp,cpp}`; 5 | own and partner choice, debounce (30 frames), Sam for an unknown or unoffered id, the host-or-guest-free rule | design, code |
| 1: retry ladder | `native/mod/body_chain_rules.hpp`; 53 | the load clock that stops while the game is stopped, refusal until a new world, the climb back (60, 120, 300 s, 5 tries) as settings | design |
| 2a: `mod/charwire.*` | `native/mod/pose_wire.{hpp,cpp}`; 4, 5 | the idea of carrying the body id with the presence; our wire is rebuilt on the Gear blob | design |
| 2b, 2c | `native/launcher/launcher_model.hpp`, `core/core_model.cpp`, `core/core_text.cpp` | the picker's two groups ("Recommended", "All characters (experimental)") and notes | design |
| 3: `mod/entityspawn.*`, `mod/charbody.*` | `native/mod/real_body.cpp` (`BeginByPathGuid`, `ResolveSpawn`, `Validate`, `Teardown`), `partner_holo.cpp` (`SpawnBeginField`, `SpawnPoll`); 2, 2.1, 3.4 | the fake reference and proxy, priority 0, the validation list, the removal order | research, design |
| 3: collision off | `real_body.cpp`, `native/mod/self_throw_rules.hpp`; 54 | the body spawns away with its collision off and why | research |
| 4a: `mod/charfit.*` | `native/mod/real_body.cpp` (`FinishLatch`, `LatchFromOwn`, `HipsT`), `body_fit.hpp`; 3.2 steps 3 and 4, 48 | the latch, pelvis and leg ratios, the 8 percent rule, the clamp, recorded ratios for ids 1-16 | research, design, test data |
| 4b: `mod/charpose.*`, sender rule | `real_body.cpp` (`Detour`, `ApplyBody`, `CheckHookSites`, `InstallHook`); 3.1 to 3.5 | the animate hook, the byte checks, the pose layout, the forced update, the update frequency setter and the smoothness evidence | research, design |
| 4b: pose layout | `real_body.cpp`; 3.1 | SkinnedModel, Pose and Skeleton offsets | research |
| 5: budget and cutscene rules | `native/mod/room_outfit_rules.hpp`; 43, 51 | cutscene and event gates, the body removed when Sam sleeps, per-player bodies beyond the first | design |
| 7: gear | `native/mod/partner_gear.{hpp,cpp}`, `gear_look.*`; 12, 13, 26, 39 | what the game draws on Sam, the mirror policy, placement on joints | research, design |
| 8: looks, hood, cover, exo | `partner_outfit.cpp`, `hood_fold.*`, `exo_parts.hpp`, `body_fit.hpp`; 9, 27, 32, 37, 48, 49, 50 | the porter-suit ids, the cover rows, the exo carrier, the hood rule | research, design |
| 9: self view | `real_body.cpp` (`SelfTick`), `self_throw_rules.hpp`, `room_outfit_rules.hpp`; 8, 15, 16, 33, 34, 38, 43, 54 | the hide through the mesh controller, follow, the private room and clothes-change rules, the throw guard | research, design |
| all stages: tests | `tests/body_choice_tests.cpp`, `body_fit_tests.cpp`, `body_chain_rules_tests.cpp`, `self_throw_rules_tests.cpp`, `exo_parts_tests.cpp` | test ideas, not copied | test |

Our CREDITS.md gets one row per stage when the stage is merged, naming the files above.
