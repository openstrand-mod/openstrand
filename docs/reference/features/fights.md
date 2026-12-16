# Fights with visitors

BT fights shared with visiting players, and the hand-off between owners. Engineering reference. Paths are relative to
the repository root; a file name without a folder is in `mod/`. The server side: [The fight channel
(`--fight-visitors`)](../server-api.md#fight-channel), [Fights across a direct link
(`--link-fights`)](../server-api.md#link-fights-and-hand-off---link-fights).
Configuration keys: [configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

- [Fights with visitors](#fights-with-visitors)
- [Several fight visitors and ownership hand-off](#several-fight-visitors-and-ownership-hand-off)

## Fights with visitors

Configuration: `host_fights`, `join_fights`.

The owner's decision: each player plays their own save and story, and in a boss fight **one game owns the fight** while
other players join it as **visitors**. This is the first step, for the catcher fight of a BT area, over the relay's
broadcast mode: the fight channel ([Fight channel](../wire-protocol.md#fight-channel); [The fight channel](../server-api.md#fight-channel)) and
`fights.h`. Config (both on by default in group play since 2026-12-16, owner's decision: true with the relay, the game
provider and `game_thread`, which they need; each `false` turns its half off): `host_fights` offers a catcher fight that
starts in this game to the players near; `join_fights` joins a fight this game is offered (always, for now; a prompt
later).

### Who owns what

The owner's game decides the fight; a visitor's game shows a copy of it (next part). Not carried over to a visitor:
MULEs down, camp alarms, voidout craters and MULE positions (they are the world's, not the fight's) and the weather
(the copy runs in the visitor's own weather: research below).

### Who decides, what a visitor shows and sends

- **The owner** is authoritative. Its game runs the fight; only its own catcher manager says whether a fight runs,
  how much life each catcher has and how it ended. It posts that state (format 1: phase running, cleared or lost, and
  each catcher's life in hundredths of a percent); a visitor's report is a request it checks against its own fight.
  When its fight ends it posts the end for a second and closes the fight.
- **A visitor's game** shows the owner's fight with its own catcher fight (the shown copy): started by the catcher
  command when the owner's state says the fight runs, its catchers' life taken down to the owner's, ended with the
  cleared command when the owner's state says cleared, or sent back without a cleared area when the visit ends
  without a clear. Where the visitor's gazers are, and what their BTs do, is their game's.
- **One catcher** (`group_boss_mirror`, on by default; `catchercopy.h`, glue in `bossmirror_glue.cpp`). Right before
  each state the owner posts each catcher's place (format 113: the catcher's key, position in centimetres in core axes,
  yaw, velocity; 28 bytes a catcher). The state goes last because the server keeps the owner's latest post for a
  joiner and a hand-off. In the visitor's game each catcher of the shown copy is matched to the owner's by its key
  (one on each side is the same catcher whatever its key), and once it has risen (12 s after it was first seen, or once
  it moved 2 m: put to sleep before it rises it is never drawn) put to sleep and placed at the owner's every tick, led by
  the velocity for the message's age, exactly as the story catcher's copy (`story-bosses.md`). A visitor's hit on the
  asleep copy is their damage as before. The copy is woken when the visit ends, when no place arrived for 3 s, before
  the cleared command and before it is sent back. A build without this takes the place post for a malformed state and
  drops it; its copy hunts its own Sam as before.
- **The catcher runs in the game of the Sam it engages** (with `group_boss_mirror`, which turns `fight_handoff` on).
  A visitor whose copy follows tells the owner, four times a second, how far their porter is from the nearest of the
  owner's catchers and whether they can take the fight (in play, alive, not caught; format 114: flags, distance in
  decimetres). When a visitor is nearer than the owner's porter by the margin (a quarter of the owner's distance, at
  least 3 m and at most 15 m) for 1.5 s, the owner asks the server to hand the fight over (`JOIN` op 3, yield,
  `wire-protocol.md`): never while the owner's porter is caught (or in the game's Annihilation state: a catcher's grab) or
  dead, nor within 5 s of becoming the owner, nor while the owner's catcher attacks (`enemyattack.h`). An attack is the
  catcher within 10 m of the owner's porter or charging at it (closing faster than 7 m/s from within 30 m; live, each
  attack is a charge from about 21 m to 3 m at about 12 m/s, then it circles at 3 to 7 m and goes again; hunting, it
  walks at about 3.5 m/s), or an attack record of its animation set (Squat, Jump, Rush, Annihilation and the others), and
  it holds 2.5 s after the last sight: the catcher hunts in any game, but an attack begun ends where it began, and the
  1.5 s hold starts again after it. The
  server makes that visitor the owner with the owner's latest state, exactly as for an owner who leaves, and keeps the
  old owner in the fight as a visitor. The new owner's catcher wakes where it stood and hunts and catches that porter as
  the game's own catcher does; the old owner's catcher goes to sleep and follows it, a copy from then on. There is one
  catcher: when the fight ends without a clear (it voided its owner out, the owner got away) it ends in every game, the
  old owner's too (sent back); woken there it would catch that porter next (live: it did). A visitor keeps following
  the catcher where it last was through a hand-over between two others, until the new owner's places come. A
  hand-over not answered within 3 s is given up (5 s before the next); after three in a row (an older server drops the
  op) the owner stops asking for that fight. An older build drops the distance post as a malformed report.
- **Every game shows the catcher's own movements** (with `group_boss_mirror`; `catchercopy::poseKey`). The owner's
  catcher's skeleton (133 joints) rides the enemy pose stream (`enemypose.h`, the ACT payload the MULEs' and gazers'
  poses use) under a key made from the owner's player id and the catcher's key, and each visitor's asleep copy shows it.
  A skeleton larger than one entry carries (256 joints; the story catcher has 342) goes as parts of at most 256 joints,
  each an ordinary member of the stream under its own key (`enemypose::partsOf`), merged into one pose by the visitor:
  its pose handlers are wrapped and the owner's joint rotations written on every frame, about 80 ms behind (live: the
  copies within 2 to 4 degrees of the owner's catcher over all its joints). A pose under that key is taken only from the
  owner. The stream runs for a catcher fight even with the enemies' own settings off. The story catcher (`story-bosses.md`)
  is shown the same way. A copy whose actor does not own its entity is never wrapped: its handlers could not be given back
  safely when the visit ends (`posehook::provable`).
- **Where the copy is brought.** The game starts a catcher fight only for a place inside a BT territory, and the
  catcher command uses this porter's place. A visitor near the owner but outside the territory (live: 164 and 170 m
  from the centre of a territory of radius 160, the owner at 132 m) got no copy. The copy is therefore brought at the
  owner's place, the place the fight was announced with, with the command's own checks and start (`bts::nativeBring`,
  `game_offsets.md` "A shown fight brought at the owner's place"); without it the command 0 is used. When nothing
  starts (a fight already runs here, a cleared sphere, no territory) it is asked again every 2 s while the visit lasts,
  and the log says why once. A fight that came up within 3 s of a request is the copy.
- **A copy that never ran** is not a copy: when the shown fight is not running at the end of a visit, nothing is sent
  back and this game's own fights are hosted as usual.
- **A kill's cleared area comes late.** The owner's game writes its cleared sphere a few seconds after its catcher's
  life reaches zero (the death animation). A fight that ends with every catcher at 1% or less waits up to 10 s for the
  sphere before it is reported; with no sphere by then it is lost.
- **A visitor sends** (format 1, all counted since they joined): the life their own hits took off each catcher of their copy,
  whether their hit killed it, how often they were caught (`vitals.h`; logged by the owner, nothing else yet), and the
  gazers destroyed in their world (at most 16).
- **A visitor never** announces a fight (not the one they show, and not that copy after their visit), never applies
  another visitor's report (the server sends them none, their client takes none), never destroys a gazer, and writes
  nothing in their world but the shown copy's start, its catchers' life (down only, never below the floor) and the
  cleared end of a fight the owner cleared or the return of its shown copy when the visit ends without a clear.

### How a visit ends

| End | The visitor's game |
|---|---|
| The owner's fight is cleared (state "cleared") | The copy ends with the cleared command (a cleared sphere is left in their world: research below); the visit ends |
| The owner's fight is lost (state "lost": they got away, died or voided out) | The copy is sent back with no cleared area left (the catcher command 1, then the new cleared sphere is taken out for 60 s), at the first look with the porter in play; a copy that ended by itself is left alone. The visit ends |
| With hand-off off: the owner closes the fight, leaves the server, goes silent for 3 s or their game restarts (STATUS Closed or Gone) | The same: the copy is sent back; their game's own state is what it has |
| The visitor goes more than 50 m beyond the fight's radius (Released), asks to leave, or their relay goes offline | The same |
| Their copy ends by their own hit (killed) or they get away from it | They stay a visitor until the owner's fight ends; no second copy is started in that visit |

Nothing of a visit is written into the visitor's save that changes their story: no gazer, MULE, order or story state,
and their own fights are never touched (next part). What the copy itself leaves (a catcher record while it runs, a
cleared sphere after a cleared end) is the game's own BT-area state; whether it is saved is research below.

### When a visitor's own story has the same boss

Not decided (the owner's call). Today's rules keep both choices open: a game that runs a fight of its own takes no
offer (its own comes first; counted as `own_first`); a fight of the visitor's own that starts while they visit, before
the copy, ends their visit before anything is written to it; the server lets a player be the owner of one fight or the
visitor of one, never both (a visitor whose game opens a fight leaves the one they visit). So the visitor's own boss
state is untouched and they see the owner's fight only while visiting. Shared progress (the owner's clear counting in
the visitor's story, or a visitor's own boss joined as one fight) would be a later setting on top of this: the channel
carries kind and place, so a story boss could be recognised as "the same" once its kind is known.

### Why the channel carries states and cumulative reports

The broadcast mode has no core session per pair, and building one per owner and visitor would be costly. The fight
channel carries versioned latest-wins data, like the shown state: the owner's posts are whole states (a lost one is
replaced 250 ms later, a visitor who joins late gets the latest at once), and a visitor's reports are cumulative counts
(applied as differences, so a lost, repeated or late report changes nothing, and the next one repairs a loss). The
server and both clients take each source's versions only forward.

Log lines: `FIGHT ready`, `FIGHT a catcher fight runs here: offered ...`, `FIGHT N visitors`, `FIGHT visitor X took
N % off catcher ...`, `FIGHT visitor X landed the last hit ...` (or `... not taken`), `FIGHT joining the fight of
player X`, `FIGHT visiting ...`, `FIGHT the owner's fight runs: a catcher fight is started here to show it`, `FIGHT the
visit ends (why): ...`, `FIGHT the fight shown here is sent back (why): no cleared area is left`, `FIGHT a fight is
offered, but this game runs one of its own: not joined`, `FIGHT the server takes no fights`. `mod_status` has `"fights"` (`role`, `owner`, `fight`, `joined`,
`shown`, `visitors`, and counts: `hosted`, `visits`, `released`, `states`, `reports`, `states_taken`,
`reports_taken`, `damage_applied`, `gazers_applied`, `kills_taken`, `kills_refused`, `own_first`, `commands`,
`writes`, `sent_back`); the fake build also `"fake_bts"` (its catcher manager, gazers, and every command and write the mod made).

Tests: `fights_test.cpp` (game-free: every player a `Fights` over a real broadcast client and a `Sandbox`, a game
without the game, through the real server in memory: one owner and nine visitors with a tenth refused for the cap, a
player without `join_fights` and one beyond the fight untouched; one health bar both ways; three visitors hitting at
once; a visitor whose reports are lost for two seconds (no heal, their damage arrives with the next); a gazer; a kill
claim refused, then the last hit taken; the owner leaving; a visitor that also hosts; a game with its own fight; the
floor; a visitor released out of reach who joins the same fight again (nothing counted twice); the formats) with 9 mutants (FIGHT_VISITOR_HOSTS, FIGHT_OWN, FIGHT_HEAL, FIGHT_KILL, FIGHT_ECHO, FIGHT_DOUBLE,
FIGHT_KILL_CLAIM, FIGHT_RELEASE, FIGHT_GONE_CLEARS); `test_fights.py` (five copies of the real mod in the fake world,
each with a UDP socket to the real `openstrand-server --fight-visitors 2`: the fight offered and joined by two, each showing
it, a visitor that also hosts never announcing it, one health bar, a gazer, the cap leaving a third out, a game with a
fight of its own and one without the settings untouched, the owner's game going away and both visitors released with
nothing more written) and its mutant builds `fake-fight-visitor-hosts.so`, `fake-fight-gone-clears.so`,
`fake-fight-settings.so`; the config in `unit.cpp` (CONFIG_FIGHTS). The server's rules have their own tests and mutants
(`world/fight_test.cpp`), and the client's (`core/tests/broadcast.cpp`).

### What a live run must check

Live results are in [Verification](../../VERIFICATION.md#fights-with-visitors). Remaining checks and earlier
observations:

- whether the catcher command (0) starts a fight in a visitor's game where their own world has no active BT area (no
  rain there, a cleared sphere, another episode's map state); live it started one "with no fight running and outside
  every cleared sphere" (`game_offsets.md`, "BTs: what destroys a gazer, and the catcher command live"), always
  where the area was active through shared rain. Live 2026-11-17 (second run): with rain at the owner's game only and
  no active area at the visitor's, the visitor's copy started, took hits both ways and ended cleared like the first
  run; their cleared spheres stayed 0 (the owner's went to 1). Other episodes and a visitor inside a cleared sphere are
  still not looked at;
- which catcher the visitor's game brings (its type, `+0x28`) and whether it matches the owner's (the life is shared by
  place: each game keeps each of its catchers, by record id, at the place it was first seen at in the manager's record
  order, and a catcher not read at one look leaves a gap rather than moving the others; a fight with several catchers,
  or of different types, is not checked);
- the place: the owner's fight is placed where its porter stood when it started, and offered within 300 m of that
  (in the relay's axes); whether a fight's tar area moves away from that point is unknown;
- whether a cleared sphere left by the cleared command in a visitor's world (saved, a countdown from 300) matters to
  their own story, and whether anything of a copy sent back when the visit ends without a clear is saved;
- a visitor's own boss fight starting while they visit, at the same moment as the copy (the two cannot be told apart
  today: a fight that rises after the copy's command is taken for the copy);
- story bosses (scripted fights, not BT-area catchers): not recognised; the kind field has only the catcher;
- the visitor's hit converted to percent on their difficulty and taken off the owner's catcher on the owner's: the
  percent compares across difficulties, but a hit's percent differs between two
  difficulties;
- the delay: a visitor's hit reaches the owner and comes back as the owner's life within about 0.3 to 0.5 s on a LAN
  (one report interval, one state interval, two trips); how that looks with ten players is unknown;
- gazers destroyed by visitors in the owner's world, reported at most 16 per visit;
- `vitals.h` caught and dead read in a visitor's game while their copy runs, and what being caught does to a visit (their
  game may start a catcher fight of its own: the copy is then that fight);
- the cost: five looks a second at the catcher manager (and the gazers while owning or visiting), on the game thread.

## Several fight visitors and ownership hand-off

Configuration: `fight_handoff`.

`host_fights` and `join_fights` also support several simultaneous visitors: each visitor's cumulative damage has its
own high-water mark, and a new visitor receives the current health immediately. Hits observed between two owner
updates are counted before applying the next update, so that update cannot hide a visitor's hit.

`"fight_handoff": true` is an additional opt-in, off by default, requiring `host_fights` or `join_fights` (on in group
play by default). The launcher has no box for it (v0.4.2): `group_boss_mirror`, on by default, turns it on, so it matters only
in a hand-written configuration with the mirror off. An owner
with it publishes a committed health snapshot with the damage totals already accepted. A visitor with it allows the
relay to promote their running copy when the owner leaves or stops keeping the fight. Other joined visitors follow
the new owner even when they have not opted into taking ownership themselves. The relay chooses the eligible
visitor nearest the fight's place, breaking equal distances by relay id. It gives every participant the same new
owner and fight id, retries the transfer until acknowledged, and refuses the old owner's delayed keeps. The successor
imports the committed totals before accepting repeated reports, including their own outstanding hits. A visitor whose
copy has ended, who is unavailable, dead, or fighting a story boss does not offer to take ownership. Explicit closes
and cleared/lost fights still end normally. Without an eligible successor the existing release behavior applies.

The snapshot ledger uses opaque visit tokens, so two linked servers can have identical player ids. It fits in one
bounded datagram; a ledger too large for that (over 32 historical reporting visitors or over 1076 bytes) disables
hand-off for that snapshot while ordinary sharing continues. Two through eight simultaneous visitors with eight
catchers fit. Visitors keep their cumulative totals when the owner changes; they never start a second copy for the
transfer. A promoted copy becomes authoritative: importing the committed snapshot can correct its predicted health
before its own uncommitted hits are applied. Story bosses remain excluded.

For a direct link between two servers, enable `--link-fights yes` alongside `--link-presence yes` on both ends
(`world/README.md`). Existing host/join settings authorize fights across that link; hand-off remains the separate
opt-in above. The original owner's relay coordinates the whole fight even after a visitor on the other server
becomes owner. A broken link releases that server's participants and revokes its proxy owner's role; it never elects
an independent owner. A stopped coordinating server releases the remote participants instead of migrating authority
to another server. Fight participants are not forwarded through a third server.

Game-free checks: `fights_test.cpp` runs two through eight visitors, cumulative retries, a late join, outstanding
successor damage and consecutive transfers. `test_fights_group.py` runs one owner, four visitors and a late join
through the real `openstrand-server`, both on one relay and across two linked servers with colliding ids; mutant shared
libraries double damage, lose the hand-off, and create two owners. `world/fight_link_test.cpp` checks the same
production fight logic on linked relays with separate clocks, both link policy switches and link loss.
The in-memory scenarios also cover a former owner taking over an unrelated fight: the relay skips any fight id
already fenced for that successor. The real-server fake-world scenarios pass (2026-11-22), and their three mutant
shared libraries fail them.
Run the fight simulation and its protection mutants with `make fights-test`, or the real-server scenarios with
`make fights-group-test`.

Live smoke specification (not run for this change): start two disposable copies on the Episode 3 28-hour save, in
group play on loopback `openstrand-server`, with enforced networking, identical rebuilt proxies/mods and wire identity,
`host_fights`, `join_fights` and `fight_handoff` enabled. Use `pad.script` and catcher test commands to bring both
porters within 300 m of one catcher fight. Read the catcher manager's active count and each catcher's component life
(`game_offsets.md`, "Catcher life"), cleared spheres, and `mod_status.fights` from each process. Start the owner's
fight; assert one owner, one joined visitor, one shown copy and equal health. Hit from each copy and assert each
health reduction appears once in both processes. Leave the owner; assert the visitor becomes owner under a new fight
id, retains health and clears no sphere on transfer; its next real hit must still work. Check `FIGHT hand-off` log
lines against those process reads. Repeat on two loopback servers with a direct presence/fights link, then interrupt
the link and assert the remote proxy owner releases ownership. A multi-visitor live extension needs at least three
real copies: position visitors at distinct measured distances, repeat with 2..8 visitors, reconnect one mid-fight,
assert all health bars converge, the nearest eligible visitor alone succeeds, and repeated reports change no life.
The two-copy smoke cannot establish the behavior of several real visitors or what a visit leaves in a saved game.
