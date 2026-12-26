#pragma once
// Hits on an enemy's copy, sent to the enemy's authority (docs/reference/features/jobs.md "Authority: the engaged Sam's
// game owns a member"). A member is awake in one game (its authority) and asleep in every other. A player who hits the
// asleep copy in his game is not hitting the enemy that thinks: the hit goes to the authority's game, which applies it to
// the real enemy. The relay's ACT channel carries it: one opaque payload (at most PayloadMax bytes) per player every
// 50 ms, broadcast to the players nearby, which may be lost, duplicated and reordered. So a hit is resent until the
// authority acks it, applied once per (sender, seq), and the authority says each of its members' condition (up, or down
// with the kind, and its life) back to the copies.
//
// One ACT payload carries all of it (enemyact): the enemy animation samples (enemyanim.h), hits, acks and conditions.
// Wire, container version 1: [u8 0x41][sections]; a section is [u8 id][u16 length][bytes], ids 1 Anim (an enemyanim
// payload), 2 Hits, 3 Acks, 4 Conditions, 5 Poses (opaque bytes here: enemypose.h entries), 6 Able ([u8 0|1]: whether the sender's Sam can be fought, for the games that cannot
// read it from his presence flags), 7 BtStates (opaque bytes: bt_snapshot.h); an unknown id is skipped, a known id twice is malformed. A payload whose first
// byte is below 0x40 is a plain enemyanim payload (enemyanim::Version is 1..15): it decodes as an Anim section alone.
//   Hits [u8 n 1..16] n x (u56 key | u16 seq | f32 life | f32 stamina | u8 kind | u8 condition | i16 direction | u8 flags |
//   u32 age ms [| native, 48 bytes, when flags has FlagNative]). A native hit also carries the game's own damage record
//   (mulehit.h) in wire form: u16 attack id | i16 joint | f32 reaction | f32 conscious | 3 x i32 position in cm | 3 x i16 normal
//   | 3 x i16 impulse direction | f32 impulse magnitude | u64 attack flag; the authority replays it natively. A hit is 26 bytes,
//   a native one 74; the section is at most HitsBytesMax (450) bytes, so a payload carries at most 16 plain or 6 native hits
//   (Sender::pending cuts the list, the rest waits for the next payload). Acks [u8 n 1..16] n x (u64 toPlayer | u56 key | u16 seq). Conditions [u8 n 1..32] n x (u56 key |
//   u8 condition | u16 life permille | u16 stamina permille | u8 rev | u8 engaged). Little endian.
// Hits, acks, conditions and whole BT states are encoded first; the animation samples get the rest of the budget, and the poses
// what the animation leaves (poseRoom tells the pose encoder how much).
//
// Pure: no game, socket or clock (the caller passes ms).
#include "enemies.h"
#include "enemyanim.h"
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <vector>
namespace mod::enemyhit {
constexpr uint64_t KeyMax=enemyanim::KeyMax;
constexpr size_t HitsMax=16,AcksMax=16,SaysMax=32,PendingMax=64,SeenMax=256;
constexpr uint64_t ResendMs=150,ExpireMs=3000,MergeMs=100,ForgetMs=60000,AckKeepMs=1000,SayEveryMs=500,GraceMs=400,
    SettleMs=800,HeardMaxAgeMs=3000,LastWordMaxMs=60000;
constexpr float LifeMax=100000;
constexpr size_t PeersMax=64,ElsewhereMax=512;   // senders the receiver remembers; acks heard from other games it remembers
constexpr uint32_t AgeMax=60000;
constexpr uint8_t FlagTied=1,FlagHeavy=2,FlagThreatOnly=4,FlagNative=8;   // tied (a strand), heavy blow, threat only, carries a native record
constexpr size_t PlainHitBytes=7+2+4+4+1+1+2+1+4,NativeBytes=2+2+4+4+12+6+6+4+8,HitsBytesMax=450;   // 26, 48; the Hits section's most (its count byte included)
constexpr int JointMax=511;
// FlagThreatOnly: the member's authority hit its own awake copy; it tells the other games how much threat that was and is
// never applied to a life (Receiver::take skips it, Receiver::witness counts it), sent ThreatSends times, not until acked.
constexpr unsigned ThreatSends=3;
// The game's damage record in wire form (mulehit.h converts): position in cm, normal and impulse direction as unit
// vectors x 32767, the impulse's length apart.
struct Native {
    uint16_t attackId=0;int16_t joint=-1;float reaction=0,conscious=0;int32_t posCm[3]{};int16_t normal[3]{},impulse[3]{};float impulseMag=0;uint64_t attackFlag=0;
    bool operator==(const Native&) const;
};
struct Hit {
    uint64_t key=0;          // the member (bare key, 1..KeyMax)
    uint16_t seq=0;          // per sender, wraps; assigned by Sender::add
    float life=0,stamina=0;  // points lost in the sender's game, 0..LifeMax
    uint8_t kind=0;          // the damage type, opaque here
    uint8_t condition=enemies::Up;   // what the sender's copy reached natively: Knocked, Fainted, Asleep, Dead or Up
    int16_t direction=0;     // heading of the blow, radians x 32767 / pi (not -32768)
    uint8_t flags=0;         // FlagTied, FlagHeavy
    uint32_t ageMs=0;        // how long ago it landed (set by Sender::pending)
    Native native;           // meaningful when flags has FlagNative
    bool operator==(const Hit&) const;
};
struct Ack { uint64_t toPlayer=0,key=0;uint16_t seq=0; bool operator==(const Ack&) const; };
// A member's condition as its authority says it: life and stamina in permille of the full amount, rev a counter (wraps),
// engaged what its mind is doing (muleengage.h State: 0 calm, 1 suspicious, 2 fighting), so that the game that takes the
// member over at a hand-over knows whether to go on fighting its Sam.
struct Say { uint64_t key=0;uint8_t condition=enemies::Up;uint16_t life=1000,stamina=1000;uint8_t rev=0,engaged=0; bool operator==(const Say&) const; };
constexpr uint8_t EngagedMax=2;
bool valid(const Hit&);   // the ranges above and the wire carries; seq is free
size_t wireBytes(const Hit&);   // PlainHitBytes, plus NativeBytes with FlagNative
bool valid(const Ack&);
bool valid(const Say&);
// What a hit is worth to the authority's threat table, 0.5..4: the life it took, more when heavy or tied.
double points(const Hit&);
}
namespace mod::enemyact {
using mod::enemyhit::Hit;using mod::enemyhit::Ack;using mod::enemyhit::Say;
constexpr uint8_t Magic=0x41;   // 0x40 | container version 1
constexpr uint8_t SectionAnim=1,SectionHits=2,SectionAcks=3,SectionConditions=4,SectionPoses=5,SectionAble=6,SectionBtStates=7,SectionHunt=8;
constexpr size_t HuntBytesMax=32;
// able: -1 not said, else 0 or 1.
struct Payload { std::vector<enemyanim::Sample> anim;std::vector<Hit> hits;std::vector<Ack> acks;std::vector<Say> says;std::vector<uint8_t> poses;int8_t able=-1;std::vector<uint8_t> btStates,hunt; };   // hunt: the BT hunt this player is in (hunts.h Said), opaque here and sent first
// The payload bytes within budget (at most enemyanim::PayloadMax): hits and acks whole (a list beyond its limit, an
// invalid entry or a budget they do not fit is std::invalid_argument), then as many conditions as fit, then the animation
// samples (whole ones, in order) in what is left. btStates (opaque, whole or left out) after conditions, before anim.
// Empty when there is nothing to send. poses (opaque, whole or
// left out) after them. *saysSent: how many conditions fit.
std::vector<uint8_t> encodeAct(const Payload&,size_t budget=enemyanim::PayloadMax,size_t* saysSent=nullptr);
// How many bytes of poses fit beside everything else of the payload (its poses ignored) within budget: 0 when none.
size_t poseRoom(const Payload&,size_t budget=enemyanim::PayloadMax);
// How many bytes of BT states fit after hits/acks/able/conditions, before anim/poses (its btStates ignored).
size_t btStateRoom(const Payload&,size_t budget=enemyanim::PayloadMax);
// The payload, or nullopt for anything malformed (truncated, trailing bytes, a section out of range or twice, an invalid
// entry, an animation section that does not decode, a container version other than 1 at or above 0x40).
std::optional<Payload> decodeAct(const uint8_t*,size_t);
}
namespace mod::enemyhit {
struct SenderCounters { uint64_t added=0,merged=0,rejected=0,sent=0,acked=0,expired=0,dropped=0; };
// The game that hit the copy: keeps each hit until the authority acks it.
class Sender {
public:
    explicit Sender(uint16_t firstSeq=0):next_(firstSeq){}
    // Queues a hit (its seq is assigned): the seq, or nullopt for an invalid hit. A hit on the same member with the same
    // kind within MergeMs of an earlier one that was not sent yet is added to it (life, stamina, flags; the later
    // condition and direction win) and has that one's seq; a native hit is never merged. At most PendingMax are kept; the oldest is dropped.
    std::optional<uint16_t> add(const Hit&,uint64_t now);
    // The hits for the next payload, oldest first, at most HitsMax and HitsBytesMax bytes (a hit that does not fit waits): those never sent and those last sent ResendMs ago; a
    // hit older than ExpireMs is dropped first. Sets ageMs.
    std::vector<Hit> pending(uint64_t now);
    // `from` acked (key, seq): stops resending it. True when it was pending. Only the member's authority counts (authority(from,key):
    // its current one or one that held it a few seconds ago); an ack from anyone else is ignored (a third game must not stop
    // another player's hit from being resent).
    bool ack(uint64_t from,uint64_t key,uint16_t seq,const std::function<bool(uint64_t from,uint64_t key)>& authority);
    // Whether a hit on that member is still unacked (the caller does not let the authority's older word undo its copy).
    // A hit on a member that became ours (a hand-over) is never sent: the caller feeds it to its own Receiver as if from
    // itself (and its acks back to ack()), so the settle rule and heard() make it apply once.
    bool inFlight(uint64_t key) const;
    size_t size() const {return q_.size();}
    const SenderCounters& counters() const {return c_;}
private:
    struct Entry { Hit hit;uint64_t addedAt=0,sentAt=0;bool sent=false;unsigned sends=0; };
    std::deque<Entry> q_;uint16_t next_;SenderCounters c_;
};
struct Applied { uint64_t from=0;Hit hit; };
struct ReceiverCounters { uint64_t taken=0,applied=0,duplicates=0,notMine=0,settling=0,forgotten=0,threatOnly=0,witnessed=0; };
// The authority's side: each (sender, seq) is applied once, and acked until the sender stops.
class Receiver {
public:
    // The hits to apply now, in order. A hit seen before (by take, or by heard) is not applied and is acked again. A hit on
    // a member that is not ours is neither applied nor acked (the sender keeps resending, so a hand-over in between still
    // delivers). A hit on a member we gained (gained()) less than SettleMs ago waits as well. Forgets a sender silent for
    // ForgetMs.
    // Each hit's member is also noted for observe() (a member that is ours now and was not before settles at once, whichever
    // came first, the hit or the tick's own look). admit(hit) is asked for a hit that would be applied: false refuses it (not
    // remembered and not acked: the sender resends, and a later try may pass).
    std::vector<Applied> take(uint64_t from,const std::vector<Hit>&,const std::function<bool(uint64_t)>& isMine,uint64_t now,
                              const std::function<bool(const Hit&)>& admit={});
    // Every game's view of a hit it may not own: each (sender, seq) once, for the threat table (any flag, any member); never
    // acked, never applied. A game that sent the hit does not hear itself.
    std::vector<Applied> witness(uint64_t from,const std::vector<Hit>&,uint64_t now);
    // The acks for the next payload (at most AcksMax, newest first): each is repeated for AckKeepMs.
    std::vector<Ack> acks(uint64_t now);
    // Acks `from` sent: those hits are applied there, so this game never applies them (it may become the authority). An ack counts
    // only when from is the member's authority now or just was (authority(from,key)) and its recipient is a player of the
    // roster (player(id)); the table of senders stays bounded (PeersMax, the longest silent go first).
    void heard(uint64_t from,const std::vector<Ack>&,const std::function<bool(uint64_t from,uint64_t key)>& authority,const std::function<bool(uint64_t)>& player,uint64_t now);
    // Whether an ack for this hit (sender, member, seq) was heard from another game: a hit queued for applying is dropped then.
    bool acknowledged(uint64_t sender,uint64_t key,uint16_t seq) const;
    // The member's ownership as the caller sees it now: becoming ours (it was not at the last look) is gained().
    void observe(uint64_t key,bool mine,uint64_t now);
    // The member became ours by a hand-over: until SettleMs has passed its hits wait for the old authority's acks.
    void gained(uint64_t key,uint64_t now);
    size_t senders() const {return peers_.size();}
    const ReceiverCounters& counters() const {return c_;}
private:
    struct Peer { std::deque<uint16_t> order;std::set<uint16_t> seen;uint64_t last=0; };
    std::map<uint64_t,Peer> witnessed_;
    struct Owed { Ack ack;uint64_t at=0;bool sent=false; };
    bool seen(const Peer&,uint16_t) const;
    void remember(Peer&,uint16_t);
    void owe(const Ack&,uint64_t now);
    void prune(uint64_t now,uint64_t keep);
    std::map<uint64_t,Peer> peers_;std::vector<Owed> owed_;std::map<uint64_t,uint64_t> gained_;ReceiverCounters c_;
    std::map<uint64_t,bool> wasMine_;
    std::set<std::tuple<uint64_t,uint64_t,uint16_t>> elsewhere_;std::deque<std::tuple<uint64_t,uint64_t,uint16_t>> elsewhereOrder_;
};
// Who may hit what. A hit reaches the authority from any game on the relay; before it is applied the sender must be a known player
// who could have struck the member (his last known place within ReachM of it; no known place: he must be on the relay's nearby
// roster), the amounts are within AmountCap, a down condition comes with damage or a native record, and at most PerSecondMax
// hits of one sender are applied a second. Generous on purpose: a friend is never hindered, a stranger or a forged hit is.
constexpr double ReachM=300;constexpr float AmountCap=5000;constexpr size_t PerSecondMax=60;
struct Origin {bool known=false,placeKnown=false,nearby=false;double metres=0;};   // metres: the sender's last known place to the member
enum class Refused : uint8_t { None, Stranger, Far, Unplaced, Amount, Down, Rate };
struct AdmitCounters {uint64_t admitted=0,stranger=0,distant=0,unplaced=0,amount=0,down=0,rate=0;uint64_t refused() const {return stranger+distant+unplaced+amount+down+rate;}};
const char* name(Refused);
class Admission {
public:
    // Who and how much (no rate, no down check): for what only feeds the threat table.
    Refused screen(const Hit&,const Origin&) const;
    // Everything; an admitted hit counts against the sender's second. Counts what it refuses.
    Refused admit(uint64_t from,const Hit&,const Origin&,uint64_t now);
    const AdmitCounters& counters() const {return c_;}
private:
    std::map<uint64_t,std::deque<uint64_t>> times_;AdmitCounters c_;
};
// The authority's side of conditions: what to say about each of its members.
class Speaker {
public:
    // The member's condition now; rev advances when it differs from the last set. life, stamina: permille (clamped).
    void set(uint64_t key,uint8_t condition,uint16_t life,uint16_t stamina);
    // The member's engagement (0..EngagedMax, larger is kept at EngagedMax); rev advances when it differs from the last set.
    void engaged(uint64_t key,uint8_t engaged);
    void forget(uint64_t key);
    // The conditions to send: those changed since last said and those last said SayEveryMs ago (changed first, then the
    // oldest said), at most max; marks them said.
    std::vector<Say> due(uint64_t now,size_t max=SaysMax);
private:
    struct Entry { Say say;uint64_t saidAt=0;bool dirty=true; };
    std::map<uint64_t,Entry> m_;
};
// What a puppet does about a heard condition.
struct Action { enum Kind : uint8_t { None, Down, Up } kind=None;uint8_t down=enemies::Knocked; bool operator==(const Action&) const; };
// What the puppet should do now (no grace): Down(kind) when it is up (or not dead and the authority says dead) and the
// authority says down; Up when it is down, not dead, and the authority says up; never Up for a Dead, and no change of kind
// between knocked, fainted and asleep.
Action wanted(uint8_t local,uint8_t heard);
struct Heard { uint64_t from=0;Say say;uint64_t at=0; };
// The receiving side: the latest condition of each member from its current authority.
class Conditions {
public:
    // from said these. A condition is kept only when from is the member's authority now (authorityOf(key)); from another
    // authority than the kept one it replaces it; from the same, only when rev is newer (serial arithmetic) or equal (it
    // refreshes the time).
    void hear(uint64_t from,const std::vector<Say>&,const std::function<uint64_t(uint64_t)>& authorityOf,uint64_t now);
    std::optional<Heard> latest(uint64_t key,uint64_t now) const;   // not older than HeardMaxAgeMs
    // The authority's last word, for a hand-over: a silent authority is given up (authority.h StaleMs) as its word expires
    // (HeardMaxAgeMs), and the member that takes over still starts from it. Kept until the next authority speaks (it replaces it),
    // forget() (used, the member gone, a reset) or LastWordMaxMs. Only carryPools reads it: decide() and the rest act on latest().
    std::optional<Heard> lastWord(uint64_t key,uint64_t now) const;
    // wanted() once the difference has lasted GraceMs (the puppet's own animation finishes); never Up while a hit of ours
    // on the member is in flight (hitsInFlight).
    Action decide(uint64_t key,uint8_t local,uint64_t now,bool hitsInFlight=false);
    void forget(uint64_t key);
private:
    struct Entry { Heard h;uint64_t since=0;bool differs=false;uint8_t differsFor=0; };
    std::map<uint64_t,Entry> m_;
};
}
namespace mod::enemyhit {
// Lab: `enemyhit tag K member M LIFE STAMINA KIND [COND] STAMP`: this game's player hit its copy of member M of trap tag K
// (LIFE, STAMINA lost; KIND the damage kind 0..255; COND up|knocked|fainted|asleep|dead, default up). It takes the same
// path as a detected hit. A trailing `attack HEX` (an attack id 1..ffff, for example 117 for a fist) makes it a native hit: the game's
// own record of that attack (joint -1, the impulse toward the member).
struct Ask {uint32_t tag=0;unsigned member=0;float life=0,stamina=0;uint8_t kind=0,condition=enemies::Up;int32_t attack=-1;};
std::optional<Ask> parse(const std::string&,const std::string& stamp);
const char* conditionName(uint8_t);   // up, knocked, fainted, asleep, dead, "?"
}
namespace mod::enemyhit {
// Detecting a hit on a copy by polling its life, stamina and condition (the game thread reads them each tick). Seen is what
// the last poll read; a drop beyond DropMin in life or stamina, or a change from up to down, is one hit (the amounts lost, the
// condition reached); a rise (the game's regeneration, a write back) only moves Seen. The first poll learns.
constexpr float DropMin=0.01f,Epsilon=0.5f;
struct Seen {bool primed=false;float life=0,stamina=0;uint8_t condition=enemies::Up;};
std::optional<Hit> detect(Seen&,uint64_t key,float life,float stamina,uint8_t condition);
// What the authority does with a hit on its copy now at (life, stamina): the lowered values (never raised, never below
// Epsilon unless that is where it was), and a defeat when the hit's condition is down or its life or stamina reaches 0:
// Dead for life, Knocked for stamina, else the hit's own down condition.
struct Plan {float life=0,stamina=0;bool defeat=false;uint8_t kind=enemies::Knocked;};
Plan plan(float life,float stamina,const Hit&);
// The permille of full (0..1000) a life or stamina stands at; full <= 0: 1000.
uint16_t permille(float value,float full);
// A game that takes a member over (a hand-over) wakes its own copy, which as a puppet took no blow: its pools are still
// what they were, while the old authority's copy has lost what the hits took. The new authority's copy starts from what
// the old authority last said (life and stamina in permille of the copy's own full amounts): lowered, never raised,
// never below Epsilon unless it was (the condition says the defeat, not the pools). changed: a pool moves.
struct Carry {float life=0,stamina=0;bool changed=false;};
Carry carried(float life,float full,float stamina,float fullStamina,const Say& said);
// A copy this game follows (not its authority's) while its authority fights: the authority's word on its life and stamina is
// written into the copy's pools so that every screen shows the same health (Stranded Together's VITALS: plain stores, clamped
// to [FollowFloor, full], a field within FollowTolerance left alone). Not written when the copy here is down, asleep or dead,
// when the authority says it is down or its life or stamina is at the floor (that is the condition's, not the pools'), or when a
// full amount is unknown. Unlike carried(), the word may raise a pool (the authority's regeneration).
constexpr float FollowFloor=1.0f,FollowTolerance=0.5f;
struct Follow {float life=0,stamina=0;bool write=false;};
Follow follow(const Say& said,uint8_t localCondition,float life,float full,float stamina,float fullStamina);
// Whether the writes take: a write that reads back unlike what was written FollowStuckMax times in a row turns the feature off
// (the pools are not where the layout says), a write that reads back right clears the count. Off stays off.
constexpr unsigned FollowStuckMax=3;
class FollowPin {
public:
    void note(bool took);
    bool off() const {return off_;}
private:
    unsigned stuck_=0;bool off_=false;
};
}
