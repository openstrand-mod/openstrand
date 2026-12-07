#pragma once
// Native hits on a MULE (research/mule-hits.md): the game's own damage record, captured on a puppet's copy and replayed on
// the authority's. Until now a hit on a puppet was found by polling its life and stamina (enemyhit.h detect) and the authority
// lowered the pools by hand. The game builds a normalized 0x90-byte record for each hit (attack id, life and conscious
// damage, joint, direction, source actor) and queues it in the DSMuleDamageComponent; this module
//   - reads and builds that record (MuleHit, pure), validates it and says which attack ids may be replayed;
//   - wraps two slots of the component's vtable: +0x158 (builds the record) and +0xa8 (rejects it). On a puppet the wrap of
//     +0xa8 answers "reject" (the puppet's own pools never change: its authority decides), after copying the record when the
//     original would have accepted it and the blow is the local porter's; on an authority's awake copy the wrap of +0x158
//     copies the record for the threat table only. The copies go through a lock-free ring (the wraps run on the game's workers);
//   - wraps the attack modes of a puppet's weapon component (close combat +0x18 and +0x38, throw +0x38) so a puppet's copied
//     animation cannot hurt the local porter;
//   - appends a record to the awake copy's queue (replay, game thread), so the game's own update does the damage, the
//     reaction and the down state.
// Everything that touches the game fails closed: the pins (bytes and slots of the pinned build) are checked first.
//
// Pure: record, validation, classes of attack, wire conversion, attribution, Watch, Allow, Ring, Gate, pins. Windows only:
// install, replay.
#include "gamelayout.h"
#include "enemyhit.h"
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>
namespace mod::mulehit {
// ---- The record (research "Normalized record") ---------------------------------------------------------------------------
constexpr size_t RecordBytes=0x90;
constexpr size_t OffLife=0,OffConscious=4,OffReaction=8,OffAttack=0x0c,OffPos=0x10,OffNormal=0x30,OffImpulse=0x40,OffEvent=0x50,OffFlag=0x58,OffJoint=0x60,
    OffSource=0x64,OffWeak=0x68,OffB80=0x80;
constexpr uint32_t NoSource=game::GameActor::NoActor;   // the default source actor id (and "no actor")
constexpr uint32_t SourceMask=game::GameActor::NoActor;
constexpr float AmountMax=enemyhit::LifeMax;
constexpr double WorldMax=1e7;          // metres
struct MuleHit {
    float life=0,conscious=0,reaction=0;uint16_t attackId=0;double pos[3]{};float normal[4]{},impulse[4]{};
    uint32_t eventId=0;uint64_t attackFlag=0;int32_t joint=-1;uint32_t source=NoSource;uint8_t b80=0;
    bool operator==(const MuleHit&) const;
};
MuleHit decode(const uint8_t* record);                  // the 0x90 bytes at record
void build(const MuleHit&,uint8_t* record);             // a fresh record: everything zero, the weak pointer too (the native part links it)
// Finite amounts in 0..AmountMax, reaction finite, position and vectors finite and bounded, joint -1 or below jointCount (0: the
// skeleton is unknown, only -1), a known attack id, a source of 21 bits.
bool valid(const MuleHit&,int jointCount);
// ---- Which attacks ---------------------------------------------------------------------------------------------------------
// Ordinary blows are replayed as records; the others are state only: the amounts and the resulting condition travel (the old
// pool path), because their effect needs the attacker's own vehicle, bola projectile or rope sequence.
enum class Class : uint8_t { Unknown, Replay, StateOnly };
Class classify(uint16_t attackId);   // Unknown: not an EDSAttackId of the pinned build
bool enumerated(uint16_t attackId);  // 0x01..0x73 and 0x101..0x194
inline bool replayable(uint16_t attackId){return classify(attackId)==Class::Replay;}
// ---- Wire (enemyhit::Native) ---------------------------------------------------------------------------------------------
enemyhit::Native toNative(const MuleHit&);       // position in cm, unit vectors x 32767 (a zero vector stays zero), the impulse's length apart
MuleHit fromNative(const enemyhit::Native&);     // source NoSource, event id 0, b80 0
// The record of a received hit: fromNative plus the life amount, which travels beside the native part (Hit::life, as toHit set it).
MuleHit fromHit(const enemyhit::Hit&);
// The hit as the Sender carries it: life and conscious amounts, flags FlagNative; the caller sets key and condition.
enemyhit::Hit toHit(const MuleHit&,uint64_t key);
int16_t directionOf(const MuleHit&);             // enemyhit's heading of the blow (radians x 32767 / pi) from the impulse; 0 when it has none
// ---- Whose blow ---------------------------------------------------------------------------------------------------------------
enum class Who : uint8_t { Local, Other, Unknown };
// source: a record's source actor id; porter: the local porter's actor id (0xffffffff: not learned). Other when the ids differ.
Who attribute(uint32_t source,uint32_t porter);
constexpr double UnknownRangeM=60;
// A local blow is the porter's; an unknown source counts as the porter's when he stands within UnknownRangeM (distance in metres,
// negative or NaN: not known, then no).
bool takes(Who,double porterDistanceM);
// ---- The watch set and the gate (shared with the game's workers; no locks, no allocation) ----------------------------------
enum class Role : uint8_t { None=0, Puppet=1, Mine=2 };
// entity -> role. One writer (the game thread), any number of readers. A slot is one word, the entity (48 bits, a user-mode
// address) and its role together, so a reader never pairs one entity with another's role. A slot is never emptied (a reader
// that holds its index stays correct); one without a role is reused for another entity.
class Watch {
public:
    static constexpr size_t Size=256;
    // Replaces the set: false when the table could not hold it (those entities are not watched).
    bool set(const std::vector<std::pair<uint64_t,Role>>&);
    Role role(uint64_t entity) const;
    size_t used() const;   // watched entities
private:
    std::array<std::atomic<uint64_t>,Size> s_{};   // entity | role << 48
};
// Entities whose own writes pass the rejection until a time (a puppet that follows its authority's defeat). A slot is a
// versioned snapshot (entity and deadline written between two counts, read until both counts agree and are even), so a
// reader never pairs one entity with another's deadline.
class Allow {
public:
    static constexpr size_t Size=8;
    void grant(uint64_t entity,uint32_t untilMs,uint32_t nowMs);   // game thread
    bool allowed(uint64_t entity,uint32_t nowMs) const;
private:
    struct Slot {std::atomic<uint32_t> version{0};std::atomic<uint64_t> entity{0};std::atomic<uint32_t> until{0};};
    std::array<Slot,Size> s_{};
};
// A record the wraps copied.
struct Captured {MuleHit hit;uint64_t entity=0;Role role=Role::None;Who who=Who::Unknown;uint32_t atMs=0;};
// A bounded multi-producer, single-consumer queue (one sequence number per slot): a producer owns a slot from the moment it
// takes it until it publishes it, so a payload is never read and written at once. A full queue drops the new copy (counted):
// the consumer is the game thread and drains every tick.
class Ring {
public:
    static constexpr size_t Size=64;
    Ring(){for(size_t i=0;i<Size;++i)s_[i].seq.store(i,std::memory_order_relaxed);}
    void push(const Captured&);                      // any thread; a full queue drops it
    size_t drain(std::vector<Captured>& out);        // the one consumer: appends what is ready, oldest first; the count
    uint64_t pushed() const {return head_.load(std::memory_order_relaxed);}   // accepted
    uint64_t dropped() const {return dropped_.load(std::memory_order_relaxed);}
private:
    struct Slot {std::atomic<uint64_t> seq{0};Captured v;};   // seq == i: free for index i; i+1: written; i+Size: free for the next lap
    std::array<Slot,Size> s_{};
    std::atomic<uint64_t> head_{0};uint64_t tail_=0;std::atomic<uint64_t> dropped_{0};
};
struct Stats {
    std::atomic<uint64_t> captured{0},rejected{0},passed{0},foreign{0},duplicates{0},mine{0},swings{0},replayed{0},replayFailed{0},builds{0};
};
// What the wraps decide; the wraps only read the game's arguments and call these.
class Gate {
public:
    Watch watch;Allow allow;Ring ring;Stats stats;
    // After +0x158 built a record on `entity`: an awake copy's blow is copied for the threat table (never rejected).
    void built(uint64_t entity,const uint8_t* record,uint32_t porter,uint32_t nowMs);
    // The answer of +0xa8 for `record` on `entity` (original: the game's answer, 1 rejects). A puppet's is 1 unless an own write
    // is allowed; the record is copied when the original would have accepted it and it is the local porter's (or has no source).
    uint8_t reject(uint64_t entity,const uint8_t* record,uint8_t original,uint32_t porter,uint32_t nowMs);
    // The entity's attack modes stay quiet (a puppet's).
    bool silence(uint64_t entity) const;
private:
    std::array<std::atomic<uint64_t>,8> recent_{};std::atomic<uint32_t> recentAt_{0};
    bool repeated(uint64_t entity,const MuleHit&);
};
// ---- Pins ------------------------------------------------------------------------------------------------------------------
// The pinned build's leading bytes and vtable slots; a mismatch fails closed.
struct Pin {uint64_t rva;uint8_t n;uint8_t bytes[16];const char* name;};
struct SlotPin {uint64_t vtable;uint32_t offset;uint64_t fn;const char* name;};
constexpr uint64_t DamageVtable=0x3db9d28,CloseVtable=0x3dba370,ThrowVtable=0x3dba310;
constexpr uint32_t SlotReject=0xa8,SlotBuild=0x158,SlotCloseUpdate=0x18,SlotCloseEvent=0x38,SlotThrowEvent=0x38;
constexpr uint64_t FnBuild=0x2af89f0,FnReject=0x2afd7a0,FnAppend=0x2af1660,FnLink=0x191c790,FnUnlink=0x191c810,FnCloseEvent=0x2b459b0,FnCloseUpdate=0x2b53c20,FnThrowEvent=0x2b45900;
constexpr uint32_t SwingEvent=0x471c03c7;   // the animation event that latches a close-combat or throw attack
constexpr uint64_t DamageEntity=0x48,ActorDamage=0xe90,DamageQueue=0x50,WeaponOwner=0x8,ModeLatch=0x18,CloseModeAt=0x430,ThrowModeAt=0x410;
extern const std::array<Pin,8> Pins;
extern const std::array<SlotPin,5> Slots;
// "" when every pin and slot reads as pinned, else what differs. read(addr,out,n) false: unreadable.
template<class Read> std::string check(uint64_t base,const Read& read){
    for(const auto& p:Pins){uint8_t got[16]{};if(!read(base+p.rva,got,p.n))return std::string(p.name)+" is unreadable";
#ifndef MUTANT_MULEHIT_PIN_BYTES
        for(size_t i=0;i<p.n;++i)if(got[i]!=p.bytes[i])return std::string(p.name)+"'s bytes differ";
#endif
    }
    for(const auto& s:Slots){uint64_t got=0;if(!read(base+s.vtable+s.offset,&got,8))return std::string(s.name)+" is unreadable";
#ifndef MUTANT_MULEHIT_PIN_SLOTS
        if(got!=base+s.fn)return std::string(s.name)+" holds another function";
#endif
    }
    return {};
}
// ---- Windows ---------------------------------------------------------------------------------------------------------------
Gate& gate();
// Checks the pins, then swaps the five slots once (false and why on a mismatch); idempotent.
bool install(uint64_t imageBase,std::string& why);
bool installed();
// Puts the five slots back to the game's functions (game thread; the caller then waits for wrapguard::drained). False and why when
// a slot holds something that is not this module's wrap (it is left as it is): the module must then stay loaded.
bool uninstall(std::string& why);
// The entities to watch (game thread, each tick).
bool watchSet(const std::vector<std::pair<uint64_t,Role>>&);
// Own writes on a puppet pass the rejection for ms from now.
void allow(uint64_t entity,uint32_t ms);
// Appends a native record to the awake copy's queue so the game's own update does the rest (game thread). actor: the copy's actor,
// entity: its entity, body: the entity of the player's body in this game (0: none, the record's weak pointer stays empty),
// jointCount: the skeleton's joints. False and why when the record or the copy does not read as expected.
bool replay(uint64_t imageBase,uint64_t actor,uint64_t entity,uint64_t body,const MuleHit&,int jointCount,std::string& why);
uint32_t porterId(uint64_t imageBase);   // the local porter's actor id, 0xffffffff when unreadable
std::string describe(const Captured&);
}
