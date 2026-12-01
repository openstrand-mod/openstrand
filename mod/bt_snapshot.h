#pragma once
// [inf] Pure, bounded BT presentation stream; research/bt-multi-sam.md, ranked plan 3. No native layouts are claimed.
// ACT section 7 is opaque to enemyact. Bytes: u8 version=1 | u8 count (1..16), then fixed 47 byte entries:
// u56 key (epoch bits included) | u8 kind | u8 layout=1 | u16 seq | u32 authority ms | 3xi32 position cm |
// i16 heading (radians *32767/pi, not -32768) | u8 visibility | u8 alert | u8 suspicion |
// 3xf32 phases | u16 action token | u8 child flags. Little endian, no pointers or raw native blocks.
// Visibility/alert 0..3 are presentation phases, not native enums. Phases (cord, float, bob) are cycles [0,1).
// Flags: cord 1, hands 2, child attack 4. Action tokens are STATE, never replayed as gameplay events.
// Every send is full: loss heals on the next send. Encoder weights age by distance so far BTs cannot starve.
// Player checks sender AND epoch against the current claim, serial seq/time, layout and kind; holds two full states,
// interpolates 60..120 ms behind on the authority's clock, clamps at the ends, expires after 400 ms silence.
#include "authority.h"
#include "bt_identity.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <vector>
namespace mod::bt_snapshot {
constexpr uint8_t Version=1,LayoutVersion=1,ChildMask=7;
constexpr size_t EntriesMax=16,EntryBytes=7+1+1+2+4+12+2+3+12+2+1,HeaderBytes=2;   // 47 bytes per state
constexpr int32_t PositionMaxCm=10000000;
constexpr uint64_t SendMs=50,StaleMs=400;
constexpr int64_t DelayMinMs=60,DelayMaxMs=120;
struct State {
    uint64_t key=0;bt_identity::Kind kind=bt_identity::Kind::Gazer;uint8_t layout=LayoutVersion,epoch=0;
    uint16_t seq=0;uint32_t t=0;std::array<int32_t,3> cm{};float heading=0;
    uint8_t visibility=0,alert=0,suspicion=0;std::array<float,3> phase{};uint16_t action=0;uint8_t children=0;
};
bool valid(const State&);
std::vector<uint8_t> encode(const std::vector<State>&);   // invalid_argument for malformed/empty/oversized lists
std::optional<std::vector<State>> decode(const uint8_t*,size_t);
class Encoder {
public:
    bool offer(const State&,double distanceM);   // replaces this member's latest state; finite distance >= 0
    std::vector<uint8_t> build(size_t budget,uint64_t now);   // empty if nothing due/fits; seq assigned per key
    void forget(uint64_t key){states_.erase(key);}
private:
    struct Pending {State state;double distance=0;uint64_t sentAt=0;bool sent=false;uint16_t seq=0;};
    std::map<uint64_t,Pending> states_;
};
struct Frame {
    State discrete;std::array<double,3> cm{};float heading=0;std::array<float,3> phase{};
    int64_t shownAt=0;   // authority ms, unwrapped
};
class Player {
public:
    void hear(uint64_t from,const std::vector<State>&,const authority::Table&,uint64_t now);
    std::optional<Frame> sample(uint64_t key,const authority::Table&,uint64_t now) const;
    void forget(uint64_t key){states_.erase(key);}
    void clear(){states_.clear();}
    size_t rejected=0;
private:
    struct Track {
        uint64_t from=0,heardAt=0;State before,last;int64_t a=0,b=0,offset=0;bool pair=false;
    };
    std::map<uint64_t,Track> states_;
};
}
