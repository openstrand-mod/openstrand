#pragma once
// Read-only boss-arena research, pinned build 13300582. No load, fact write, reference hold or unload adapter.
// puppet.cargo: arenaplan titan|whale STAMP. See game_offsets.md, "Direct arena loading inventory".
#include "codepins.h"
#include "discovery.h"
#include <array>
#include <optional>
#include <string>
namespace mod::arenaplan {
enum class Boss:uint8_t {Titan,Whale};
constexpr uint64_t Lookup=0x333b210;
const codepins::Table& pinTable();   // the mission record lookup, with the Xbox build's own bytes
constexpr uint64_t MainClass=0x3ec7ad0,SubClass=0x3ec7f28,FreeClass=0x3ebf308;
constexpr uint64_t SceneClass=0x3ebe9e8,FactClass=0x3bbaf58;
struct Gate {bool lab=false,thread=false,loaded=false;};
// Only the native read-only mission-record lookup. No mutation capability is passed to inspect().
using LookupFn=std::function<uint64_t(uint64_t records,uint64_t id,uint8_t kinds)>;
using Log=std::function<void(const std::string&)>;
std::optional<Boss> parse(const std::string&,const std::string& stamp);
// True: a consistent inventory was read, not that arena data is loaded or a load is safe.
bool inspect(const discovery::Sampler&,Boss,const Gate&,const LookupFn&,const Log&);
// The same reads as a value, for arenaload.h: every field was read twice with the roots unchanged, or `why` says
// which read or check refused. Null references are 0 (absent); `area` is the resource's u16 at +0x88 (0xffff: none).
using Uuid=std::array<uint8_t,16>;
struct Plan {uint64_t id=0,record=0,resource=0,klass=0,sceneOffset=0,scene=0,activation=0,unloading=0;uint16_t area=0xffff;
    Uuid resourceKey{},sceneKey{},activationKey{},unloadingKey{};};
std::optional<Plan> read(const discovery::Sampler&,Boss,const Gate&,const LookupFn&,std::string& why);
std::string hexUuid(const Uuid&);
LookupFn native(mod::ImageBase base); // inspect checks the prologue before invoking this callback
}
#include "gamelayout.h"
namespace mod::arenaplan {
constexpr uint64_t MissionSlot=game::DSMissionSystem::Slot,Records=game::DSMissionSystem::Records;   // public: arenaload_test
}
