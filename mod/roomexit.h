#pragma once
// Pinned build 13300582, lab only. The native private-room listener schedules its own exit;
// never substitute the direct 0x3411950 transition. See game_offsets.md, "Private-room exit event".
#include "discovery.h"
#include "ui.h"
#include <functional>
#include <string>
#include <cstddef>
namespace mod::roomexit {
constexpr uint64_t FlowSlot=0x7c0d6c0, MissionSlot=0x7c0aff8, PlayerSlot=0x7be7980;
constexpr uint64_t RoomVtable=0x3ed5140, RoomHandler=0x340d6b0;
constexpr uint64_t Prepare=0x341baf0, Dispatch=0x33bac50, ClearStay=0x33bbe50;
// The native dispatcher copies 0x1c bytes, including the final reserved u16.
struct Event {
    uint32_t kind=0x52015c68, action=0x303767f9;
    uint32_t payload[4]{};
    uint8_t delivery=0, source=1;
    uint16_t reserved=0;
};
static_assert(sizeof(Event)==0x1c && offsetof(Event,delivery)==0x18 && offsetof(Event,source)==0x19);
struct Context {
    bool enabled=false, thread=false, riding=false, replayPending=false, arenaListed=false, world=false;
    int replay=-1; // fact 12: -1 unknown; 0 idle; 1 replay
    ui::State ui;
};
struct Api {
    std::function<void(uint64_t,bool)> prepare;
    std::function<void(uint64_t,const Event&,bool)> dispatch;
    std::function<void(uint64_t,bool)> clearStay;
    std::function<void(uint64_t,const void*,size_t)> poke;
    std::function<bool(uint64_t)> replayId;
};
using Log=std::function<void(const std::string&)>;
bool parse(const std::string&,const std::string& stamp); // roomexit STAMP; no force argument
// Empty when permitted. Restore is restricted to settled open-world gameplay, after the room exit.
std::string restoreGate(const Context&);
// True means the listener acknowledged the request, NOT that the world has loaded. Each invocation re-reads it.
bool request(const discovery::Sampler&,uint64_t base,const Context&,const Api&,const Log&);
Api native(uint64_t base); // callbacks only; request verifies their pinned signatures before calling any
}
