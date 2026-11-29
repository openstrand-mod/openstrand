#pragma once
// An enemy's animation controls in every game of a trap (docs/reference/features/jobs.md "Trap members in the same
// place"). One game owns an enemy and runs its AI; every other game shows a copy whose AI is asleep. The animation
// manager of the owner's enemy holds a few hundred records (Move, Speed, Posture_Alert, Desired_Heading, ...), each 4 raw
// bytes: a bool holds exactly raw 0 or 1, a float an IEEE float. A copy that is given every record of the owner's, each
// frame, as raw values through the game's own setters, has the owner's skeleton to a degree or two.
//
// This is the pure part: the owner's Gather keeps the latest frame's nonzero records (most are 0) and the bools that rose
// since the last take (some are set for one frame only), a Sample is that with the enemy's place, encode/decode is the
// compact payload (little endian, whole samples, at most PayloadMax bytes), and plan is the receiver's list of writes that
// makes its copy's records equal the sample. The record names' hash (layoutHash) tells a receiver whose manager has other
// records not to write.
//
// Wire: [u8 Version][u8 count], then per sample: u56 key | i32 x, y, z in centimetres | i16 heading | u32 layout |
// u8 records | u8 nvalues | nvalues x (u8 index, u32 raw) | u8 nrose | nrose x u8 index | u8 aim (0/1) | when 1: i32 x, y, z
// in centimetres.
//
// Pure: no game, socket or clock. The mod reads and writes the records and sends the payload.
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>
namespace mod::enemyanim {
constexpr size_t RecordsMax=255,PayloadMax=1100;
constexpr uint8_t Version=2;   // 2: the aim point
constexpr uint64_t KeyMax=(uint64_t(1)<<52)-1;
constexpr double PositionMax=100000;
using Vec3=std::array<double,3>;
struct Sample {
    uint64_t key=0;      // 1..KeyMax (a trap member's key, opaque here)
    Vec3 at{};           // metres, game axes
    double heading=0;    // radians, |h| <= pi
    uint32_t layout=0;   // layoutHash of the sender's record names
    uint8_t records=0;   // the sender's record count
    std::vector<std::pair<uint8_t,uint32_t>> values;  // every record whose raw value is not 0: (index, raw); indices strictly increasing, < records
    std::vector<uint8_t> rose;                        // indices (strictly increasing, < records) of records that went from raw 0 to raw 1 in any frame since the last take
    bool aim=false;Vec3 aimAt{};                     // where its AI has it aim (a soldier's arms and gun follow it; game axes, metres)
    bool operator==(const Sample&) const;
};
// FNV-1a 32 over the names in order, each followed by a 0 byte.
uint32_t layoutHash(const std::vector<std::string>& names);
// The owner's side, one per enemy.
class Gather {
public:
    // One frame's raw values. A frame with another record count than the previous starts over (no rises carried).
    void add(const std::vector<uint32_t>& raw);
    bool ready() const {return have_;}
    // The latest frame's nonzero values and the rises since the last take (clears the rises). records is the latest
    // size, at most RecordsMax: records beyond are ignored everywhere. A rise is raw 0 in one frame, exactly raw 1 in the
    // next (a float that becomes nonzero is not one); a rise followed by a fall before the take is still reported.
    Sample take(uint64_t key,const Vec3& at,double heading,uint32_t layout);
    void reset();
private:
    bool have_=false;
    std::vector<uint32_t> last_;
    std::vector<bool> rose_;
};
// Whole samples in the given order while they fit in budget (at most PayloadMax); one that does not fit is skipped and the
// later ones still tried; empty when none fits. Throws std::invalid_argument for a sample the wire cannot carry (key 0 or
// above KeyMax, a coordinate not finite or beyond PositionMax, a heading not finite or beyond pi, an index not below
// records, indices not strictly increasing, a listed value of raw 0, more than 255 values or rises) and for two samples
// with one key.
std::vector<uint8_t> encode(const std::vector<Sample>&,size_t budget=PayloadMax);
// The samples, or nullopt for anything malformed (wrong version, no samples, truncated or trailing bytes, any rule encode
// enforces, a key twice).
std::optional<std::vector<Sample>> decode(const uint8_t*,size_t);
enum class OpKind : uint8_t { Bool, Float, Pulse };
struct Op { uint8_t index=0; OpKind kind=OpKind::Bool; uint32_t raw=0; bool operator==(const Op&) const; };
// The receiver's writes so its copy's records (dest: their current raw values) equal the sample; empty when dest.size()
// is not s.records. Per index i (skipped when skip says so): sample raw v (0 when not listed), dest raw d. v==d: nothing;
// v==1: Bool 1; other v: Float v; v==0: Bool 0 when d==1, else Float 0 (a float is never cleared as a bool). With pulses,
// afterwards: every rose index with v==0 (not skipped) gets a Pulse 1, the rise the receiver would otherwise miss.
// Ops in index order, the pulses last.
std::vector<Op> plan(const Sample&,const std::vector<uint32_t>& dest,bool pulses,const std::vector<bool>* skip=nullptr);
}
