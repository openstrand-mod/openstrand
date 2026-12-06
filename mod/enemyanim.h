#pragma once
// An enemy's animation controls in every game of a trap (docs/reference/features/jobs.md "Trap members in the same
// place"). One game owns an enemy and runs its AI; every other game shows a copy whose AI is asleep. The animation
// manager of the owner's enemy holds a few hundred records (Move, Speed, Posture_Alert, Desired_Heading,
// Attack_Target_Position, ...). A record (48 bytes) has its type at +0xd (0 bool, 1 float, 2 vec3, 3 vec4) and its value
// at +0x20 (a byte, a float, or three or four floats). A copy that is given every record of the owner's, each frame,
// through the game's own setters, has the owner's skeleton to a degree or two.
//
// This is the pure part: the owner's Gather keeps the latest frame's nonzero records (most are 0) and the bools that rose
// since the last take (some are set for one frame only), a Sample is that with the enemy's place and aim point,
// encode/decode is the compact payload (little endian, whole samples, at most PayloadMax bytes), and plan is the
// receiver's list of writes that makes its copy's records equal the sample. The record names' hash (layoutHash) tells a
// receiver whose manager has other records not to write.
//
// Wire (Version 3): [u8 Version][u8 count], then per sample: u56 key | i32 x, y, z in centimetres | i16 heading |
// u32 layout | u8 records | u8 nvalues | nvalues x (u8 index, u8 kind, value: bool u8, float 4 bytes, vec3 12, vec4 16)
// | u8 nrose | nrose x u8 index | u8 aim (0/1) | when 1: i32 x, y, z in centimetres | u8 nblocks | nblocks x (u8 id,
// u8 n, n bytes).
//
// Pure: no game, socket or clock. The mod reads and writes the records and sends the payload.
#include "discovery.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>
namespace mod::enemyanim {
// What a copy's binding keeps between ticks: the actor, its entity, the entity's animation manager, its AI's body (the
// aim block's owner, 0 for none) and the weapon component (0 for none). All of them are the game's, and the game frees
// them with the world (a load, a private room, a battlefield) or replaces them with the actor.
// aimHead: the word at the AI body's start (aimBody-0x10, its vtable) when bound, for the per-frame check.
struct Bound { uint64_t actor=0,entity=0,manager=0,aimBody=0,weapon=0,aimHead=0; };
struct Parts { uint64_t animator=0,weapon=0; };   // the vtables of the animation manager and of the weapon component
// Whether the binding still names live parts of the actor now: `entityNow` is the actor's entity read again, `aimBodyNow`
// its AI's body read again (both 0 when it has none); the manager and the weapon must still be components of that
// entity with their vtables (a manager's owner is the entity). Nothing is written through a binding that fails this.
bool stillBound(const discovery::Sampler&,const Bound& kept,uint64_t entityNow,uint64_t aimBodyNow,const Parts&);
// The per-frame check, a handful of reads: the actor's entity is still `entityNow`, the manager's vtable and owner and the
// weapon's vtable are still theirs, and the AI body still starts with `aimHead`. What it does not read (the entity's
// component list, the AI body found again through the goal table: hundreds of reads) stillBound does, at each tick's
// bind and in the frame at least every FullCheckMs (fullDue).
bool quickBound(const discovery::Sampler&,const Bound& kept,uint64_t entityNow,const Parts&);
constexpr uint64_t FullCheckMs=500;
bool fullDue(uint64_t now,uint64_t checkedAt);   // never checked, FullCheckMs past, or a clock that went back
// The bindings are made by the tick; a frame may write through them only while the tick has seen them this recently.
constexpr uint64_t BindMaxAgeMs=500;
inline bool fresh(uint64_t now,uint64_t tickedAt){
#ifndef MUTANT_ENEMYANIM_STALE_TICK
    return tickedAt&&now>=tickedAt&&now-tickedAt<=BindMaxAgeMs;
#else
    (void)now;return tickedAt!=0;
#endif
}
constexpr size_t RecordsMax=255,PayloadMax=1100;
constexpr uint8_t Version=4;   // 2: the aim point; 3: typed values (vec3, vec4); 4: state blocks
constexpr size_t BlocksMax=8,BlockBytesMax=96;
constexpr uint64_t KeyMax=(uint64_t(1)<<52)-1;
constexpr double PositionMax=100000;
using Vec3=std::array<double,3>;
enum class Kind : uint8_t { Bool=0, Float=1, Vec3=2, Vec4=3 };
constexpr uint8_t KindLast=3;
using Raw=std::array<uint32_t,4>;   // a record's value words (+0x20..+0x2f); a bool is the low byte of the first
// How many words of a value of that kind count (a bool: its low byte of word 0).
inline unsigned words(Kind k){return k==Kind::Vec4?4:k==Kind::Vec3?3:1;}
// Whether two values of that kind are equal (only the words that count; a bool by its low byte).
bool same(Kind,const Raw&,const Raw&);
// Whether a value of that kind is zero.
bool zero(Kind,const Raw&);
struct Record { Kind kind=Kind::Bool; Raw raw{}; };   // one record as read: its type byte and value words
struct Value { uint8_t index=0; Kind kind=Kind::Bool; Raw raw{}; bool operator==(const Value&) const; };
struct Sample {
    uint64_t key=0;      // 1..KeyMax (a trap member's key, opaque here)
    Vec3 at{};           // metres, game axes
    double heading=0;    // radians, |h| <= pi
    uint32_t layout=0;   // layoutHash of the sender's record names
    uint8_t records=0;   // the sender's record count
    std::vector<Value> values;   // every record whose value is not zero; indices strictly increasing, < records
    std::vector<uint8_t> rose;   // bool records (strictly increasing, < records) that went from 0 to nonzero in any frame since the last take
    bool aim=false;Vec3 aimAt{};  // where its AI has it aim (a soldier's arms and gun follow it; game axes, metres)
    // Other per-frame state the owner's copy holds outside the animation records (the mod names the ids: an AI aim block,
    // a weapon's aim target ...): raw bytes, ids strictly increasing, each 1..BlockBytesMax bytes, at most BlocksMax.
    struct Block { uint8_t id=0; std::vector<uint8_t> bytes; bool operator==(const Block& o) const {return id==o.id&&bytes==o.bytes;} };
    std::vector<Block> blocks;
    bool operator==(const Sample&) const;
};
// FNV-1a 32 over the names in order, each followed by a 0 byte.
uint32_t layoutHash(const std::vector<std::string>& names);
// The owner's side, one per enemy.
class Gather {
public:
    // One frame's records. A frame with another record count, or another kind anywhere, than the previous starts over.
    void add(const std::vector<Record>& frame);
    bool ready() const {return have_;}
    // The latest frame's nonzero values and the rises since the last take (clears the rises). records is the latest
    // size, at most RecordsMax: records beyond are ignored everywhere. A rise is a bool record 0 in one frame and nonzero
    // in the next; a rise followed by a fall before the take is still reported.
    Sample take(uint64_t key,const Vec3& at,double heading,uint32_t layout);
    void reset();
private:
    bool have_=false;
    std::vector<Record> last_;
    std::vector<bool> rose_;
};
// Whole samples in the given order while they fit in budget (at most PayloadMax); one that does not fit is skipped and the
// later ones still tried; empty when none fits. Throws std::invalid_argument for a sample the wire cannot carry (key 0 or
// above KeyMax, a coordinate or aim coordinate not finite or beyond PositionMax, a heading not finite or beyond pi, an
// index not below records, indices not strictly increasing, a kind above KindLast, a listed zero value, more than 255
// values or rises, a rise that is not a listed-or-zero bool index, blocks out of order, empty, too long or too many)
// and for two samples with one key.
std::vector<uint8_t> encode(const std::vector<Sample>&,size_t budget=PayloadMax);
// The samples, or nullopt for anything malformed (wrong version, no samples, truncated or trailing bytes, any rule encode
// enforces, a key twice, an aim byte other than 0/1).
std::optional<std::vector<Sample>> decode(const uint8_t*,size_t);
enum class OpKind : uint8_t { Set, Pulse };
// Set: write raw as the receiver's record of kind `kind` (its own type); Pulse: a bool set for one frame.
struct Op { uint8_t index=0; OpKind op=OpKind::Set; Kind kind=Kind::Bool; Raw raw{}; bool operator==(const Op&) const; };
// The receiver's writes so its copy's records (dest: their current kinds and values) equal the sample; empty when
// dest.size() is not s.records. Per index i (skipped when skip says so): the sample's value (zero when not listed) of
// the RECEIVER's kind; a listed value of another kind than the receiver's record: nothing (a layout the hash missed).
// Equal (same()): nothing; else Set. With pulses, afterwards: every rose index whose receiver record is a bool and
// whose sample value is zero (not skipped) gets a Pulse: the rise the receiver would otherwise miss.
std::vector<Op> plan(const Sample&,const std::vector<Record>& dest,bool pulses,const std::vector<bool>* skip=nullptr);
}
