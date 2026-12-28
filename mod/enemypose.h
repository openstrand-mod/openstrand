#pragma once
// An enemy's final skeleton pose, streamed from its authority to the puppets (docs/reference/features/jobs.md "Authority:
// the engaged Sam's game owns a member"). The animation records (enemyanim.h) make a puppet's skeleton right to a degree
// or two; this carries the joints' rotations themselves so the puppets show the authority's pose: the ACT container
// (enemyhit.h) has them as section 5, opaque bytes to it, in what the animation samples leave of the budget.
//
// The authority's Encoder keeps the latest Pose of each member and, per payload, picks the members to send (the oldest
// sent first, nearer ones weighted) and per member the joints that moved more than DeltaDeg from the last value it
// SENT; a full entry (all joints it may send) goes out for a member's first send, after a layout change and at least
// every FullMs, and a joint that moved is sent again in the next ResendEntries entries, so a lost packet leaves a joint
// stale for FullMs at most. The puppets' Player takes the entries (the caller checks the sender is the member's
// authority), drops old and duplicate ones, shows nothing before a full entry, and gives each frame the pose between the
// two states around "now - delay" on the authority's clock, with a weight that fades in at first use and out when the
// stream stops, so a hand-over or a loss blends with the local animation. The Board publishes the result to the game's
// animation worker threads without locks (one writer, many readers), and applyTo writes it onto a joint array.
//
// Wire (the section's bytes): entries one after another, each: u56 key | u32 layout | u8 joints-1 | u8 seq | u16 tLow (ms
// of the authority's clock) | u8 flags (bit 0 full) | 3 x i16 hips (0.5 mm) | u8 hipsJoint | joint bitmap
// ceil(joints/8) bytes (bit j%8 of byte j/8; no bits past joints) | per set joint a u32 smallest-three quaternion
// (2 bits: the index of the largest component, then 3 x 10 bits). Little endian.
//
// Pure: no game, socket or clock (the caller passes ms).
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <vector>
namespace mod::enemypose {
using Quat=std::array<float,4>;   // x, y, z, w; unit
using Vec3f=std::array<float,3>;
constexpr uint64_t KeyMax=(uint64_t(1)<<52)-1;
constexpr size_t OffsetWindow=40;
// JointsMax: what a snapshot (Board, applyTo) holds; EntryJointsMax: what one wire entry and one Pose carry (u8 joints-1).
// A skeleton beyond EntryJointsMax goes as parts (partsOf): the story catcher has 342 joints (live, 2026-12-15).
constexpr size_t JointsMax=512,EntryJointsMax=256,BoardSlots=128,EntryHead=23;
constexpr float HipsMax=16;   // metres
constexpr float DeltaDeg=0.6f;
constexpr uint64_t FullMs=400;
constexpr unsigned ResendEntries=2;
constexpr int64_t DelayMs=60,DelayMinMs=50,DelayMaxMs=120,ExtrapolateMs=60,StaleMs=400,FadeOutMs=250,FadeInMs=150,
    ForgetMs=2000;
constexpr double QuatErrorDeg=0.35;   // what the quaternion codec stays within

struct Pose {
    uint64_t key=0;          // the member (bare key, 1..KeyMax)
    uint32_t layout=0;       // FNV-1a of the joint names (enemyanim::layoutHash)
    uint16_t joints=0;       // 1..EntryJointsMax
    std::vector<Quat> q;     // joints rotations (local, unit)
    Vec3f hips{};            // the local translation of joint hipsJoint, metres, |c| <= HipsMax
    uint8_t hipsJoint=0;
    uint32_t t=0;            // the authority's ms clock (wraps)
};
bool valid(const Pose&);
// One entry of the wire. q has joints elements, only those with set[j] mean anything.
struct Entry {
    uint64_t key=0;uint32_t layout=0;uint16_t joints=0;uint8_t seq=0;uint16_t tLow=0;bool full=false;
    Vec3f hips{};uint8_t hipsJoint=0;
    std::vector<bool> set;std::vector<Quat> q;
};
// The 32-bit smallest-three form of a unit quaternion, and back (the sign of the pair is free: the result has the
// largest component positive).
uint32_t pack(const Quat&);
Quat unpack(uint32_t);
// The angle between two rotations, degrees 0..180 (q and -q are the same rotation).
double angleDeg(const Quat&,const Quat&);
// The bytes of the entries; throws std::invalid_argument for an entry the wire cannot carry (key, joints, sizes, a
// non-finite or non-unit quaternion of a set joint, hips beyond HipsMax, hipsJoint not below joints).
std::vector<uint8_t> encodeEntries(const std::vector<Entry>&);
// The size one entry takes.
size_t entryBytes(unsigned joints,unsigned set);
// The entries, or nullopt for anything malformed (truncated, no entries, joints out of range, a flag other than full, bits
// past joints, hipsJoint not below joints, a key out of range).
std::optional<std::vector<Entry>> decodeEntries(const uint8_t*,size_t);

// The authority's side.
class Encoder {
public:
    // The latest pose of a member (replaces the earlier one); false for an invalid pose. now: the caller's ms.
    bool offer(const Pose&,uint64_t now);
    // A member's weight in the choice (> 0, default 1): its time since last sent counts that much more (nearer first).
    void setPriority(uint64_t key,float weight);
    // Per joint importance for a layout: 0 always, 1 only when the budget has room after every chosen member's joints of
    // level 0, 2 never (a mount point). Joints beyond the list are 0.
    void setImportance(uint32_t layout,const std::vector<uint8_t>&);
    // true: never sent (level 2), false: level 0.
    void setIgnored(uint32_t layout,const std::vector<bool>&);
    // The section's bytes (at most budget; empty when nothing is due or nothing fits) and how many entries it holds.
    std::vector<uint8_t> build(size_t budget,uint64_t now,size_t* entries=nullptr);
    void forget(uint64_t key);
    size_t keys() const {return s_.size();}
private:
    struct State {
        Pose pose;bool everSent=false;uint32_t layoutSent=0;uint16_t jointsSent=0;
        std::vector<Quat> sent;std::vector<uint8_t> resend;Vec3f sentHips{};   // resend: entries still owed to a joint, Never: not sent yet
        uint64_t lastSent=0,lastFull=0;uint8_t seq=0;
    };
    struct Plan { State* s=nullptr;bool full=false;std::vector<uint16_t> now,room;};
    uint8_t importance(uint32_t layout,unsigned j) const;
    std::map<uint64_t,State> s_;
    std::map<uint32_t,std::vector<uint8_t>> importance_;
    std::map<uint64_t,float> prio_;
};

// The puppets' side.
class Player {
public:
    // The entries of one payload from `from` (its authority). A key's first entry must be full; an entry from another
    // sender than the key's last restarts it; one whose seq or time is not newer (wrap safe) is dropped.
    void hear(uint64_t from,const std::vector<Entry>&,uint64_t now);
    // The pose of a member to show now: false before the first full entry. out: the rotations (all joints; joints never
    // received are identity, `known` says which are real), hips and weight (0..1) as above.
    bool sample(uint64_t key,uint64_t now,std::vector<Quat>& out,Vec3f& hips,float& weight,std::vector<bool>* known=nullptr,uint8_t* hipsJoint=nullptr);
    // The authority's clock time (the stream's own unwrapped ms, not the u32 of Pose::t) that sample(key,now) shows.
    std::optional<int64_t> shownAt(uint64_t key,uint64_t now) const;
    void forget(uint64_t key);
    void clear(){k_.clear();}
    bool has(uint64_t key) const;
    struct Counters { uint64_t heard=0,old=0,noFull=0,restarted=0; };
    const Counters& counters() const {return c_;}
private:
    struct Stamp { int64_t t=0;std::vector<Quat> q;Vec3f hips{};uint8_t hipsJoint=0; };
    struct Key {
        uint64_t from=0;uint32_t layout=0;uint16_t joints=0;
        uint8_t seq=0;uint16_t low=0;int64_t t=0,off=0;double spacing=50;uint64_t heardAt=0,fadeInAt=0;
        std::vector<bool> known;std::deque<Stamp> h;std::deque<int64_t> offs;   // offs: the last arrival offsets (now - t)
    };
    static int64_t shown(const Key&,uint64_t now);
    std::map<uint64_t,Key> k_;Counters c_;
};

// A skeleton of more than EntryJointsMax joints goes as parts of at most EntryJointsMax joints, each an ordinary member of
// the stream (its own entries, fulls and budget; an older build sees members it has no copy for): part 0 under the
// member's own key and layout holds joints 0.. and the hips, part i under partKey(key,i) and partLayout(layout,i) holds
// joints i*EntryJointsMax... The puppet merges each part's sample into one snapshot (mergePart).
inline unsigned partsOf(size_t joints){return unsigned((joints+EntryJointsMax-1)/EntryJointsMax);}
uint64_t partKey(uint64_t key,unsigned part);       // 1..KeyMax; part 0: the key
uint32_t partLayout(uint32_t layout,unsigned part);  // part 0: the layout
// Part `part` of a whole skeleton's rotations (`whole` joints, any count up to JointsMax): a valid Pose when the whole one is,
// under the part's key and layout; the hips are part 0's (another part carries the same, unused, with hipsJoint 0).
std::optional<Pose> partOf(uint64_t key,uint32_t layout,const std::vector<Quat>& whole,const Vec3f& hips,uint8_t hipsJoint,uint32_t t,unsigned part);

// What the animation worker threads read. One writer thread publishes (publish, clear), any thread finds.
struct Snapshot {
    uint64_t entity=0;uint16_t joints=0;uint8_t hipsJoint=0;float weight=0;Vec3f hips{};
    std::array<uint8_t,JointsMax/8> mask{};   // the joints with a real rotation
    std::array<Quat,JointsMax> q{};
    bool has(unsigned j) const {return j<joints&&(mask[j/8]>>(j%8)&1);}
    void set(unsigned j,const Quat& v){q[j]=v;mask[j/8]=uint8_t(mask[j/8]|(1u<<(j%8)));}
};
// A part's sample (its joints' rotations and which are real) written into a whole snapshot of s.joints joints at the
// part's place; the snapshot's joint 0 is never set (the receiver's root). False when the part does not fit the snapshot.
bool mergePart(Snapshot& s,unsigned part,const std::vector<Quat>& q,const std::vector<bool>& known);
class Board {
public:
    enum class Find { No, Yes, Busy };
    Board();
    // Writer only. Stores the snapshot under `entity` (nonzero; its slot, or a free one): false when all slots are taken or
    // the snapshot is not valid for the board (joints 1..JointsMax). A lookup starts at a slot of the entity's own (a hash) and
    // goes on to the next until it finds the entity or an unused slot, so a slot once used is never unused again: one whose
    // entity was cleared keeps it and holds no snapshot (0 joints) until another entity takes it over.
    bool publish(uint64_t entity,const Snapshot&);
    void clear(uint64_t entity);   // writer only
    // Any thread, wait free: Yes with the snapshot, No when the entity has none, Busy when a writer kept the slot for
    // the few retries (the caller keeps what it had).
    // have (optional): the publication `out` already holds a copy of (what an earlier lookup stored there); when the slot is
    // still at it nothing is copied. Set to the publication of the copy made. 0: none. Reset it when `out` is another entity's.
    Find lookup(uint64_t entity,Snapshot&,uint32_t* have=nullptr) const;
    bool find(uint64_t entity,Snapshot& out) const {return lookup(entity,out)==Find::Yes;}
private:
    static constexpr size_t MaskWords=JointsMax/32,Words=2+1+1+MaskWords+3+JointsMax*4;   // entity, meta, weight, mask, hips, quats
    struct Slot { std::atomic<uint32_t> seq{0};std::atomic<uint32_t> w[Words]; };
    Slot slot_[BoardSlots];
};
// Writes the snapshot onto joint records of 0x30 bytes (a quaternion xyzw, a vec4 translation, a vec4 scale) of
// `count` joints: every masked joint but joint 0 (the receiver's root) becomes nlerp(current, snapshot, weight) on the
// shortest path, and joint hipsJoint's translation (xyz) is lerped to the snapshot's hips by weight. Nothing is
// written, and false returned, when count differs from the snapshot's joints, when the snapshot has a non-finite or
// non-unit rotation, a weight outside 0..1 or hips beyond HipsMax, or a joint it would write is not finite and unit.
constexpr size_t JointRecord=0x30;
bool applyTo(uint8_t* joints,size_t count,const Snapshot&);
}
