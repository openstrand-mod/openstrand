#pragma once
// Why the game does not come out of its set-up. After a load it is in the state "Setup" until about a dozen things hold at once (step 2 of
// 0x2e1c7a0, run every frame on the game state object); when one of them never comes true the player stands in the new place and nothing answers,
// and nothing on the screen says why. This names what is still missing, for the log. Reads only, but for the actor units' own answer whether
// they are ready, which the game asks them in the same way every frame (`ready`, the caller's).
#include "discovery.h"
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
namespace mod::setupwatch {
// The game state object (gamelayout.h DSGameState): the step, what else is asked for, seconds in the step.
constexpr uint64_t Step=0x5e0,Held=0x5ec,Streaming=0x5ed,Seconds=0x608;constexpr int32_t Waiting=2;
constexpr uint64_t SetupBit=1ull<<26,LoadingBit=1ull<<22;
constexpr uint64_t PlayerMover=0x520,MoverReady=0xb7d,PlayerRide=0x54f8,RideState=0x70;     // the player's entity
constexpr uint64_t PlayerStatusSlot=0x7be79b0,PlayerStage=0x14;                             // 2 or more: he is in the world
constexpr uint64_t CargoQueues[]={0x46d1e0,0x46d1f0,0x45d370,0x45d360},CargoFlags=0x46e0d9;   // the cargo manager's lists of what is still to be done; flag 4
constexpr uint64_t BuildFlags=0x56a0c0;constexpr uint32_t BuildBusy=0x10;                    // the construction manager's
constexpr uint64_t AreaManagerSlot=0x7ae90e8,AreaAsked=0xa0;                                 // -1: no other area asked for
constexpr uint64_t SceneManagerSlot=0x7bc9218,SceneReady=0xd;
constexpr uint64_t OrderQueue=0xa8+0x78750;                                                 // the mission system's: order changes still to be worked through
// The actor manager is ready (its vtable slot 7) once every unit says so (theirs, slot 14). Its code is looked at first: only where it is this
// function are the units asked.
constexpr uint64_t ManagerReady=0x22fa730;constexpr unsigned ManagerReadySlot=7,UnitReadySlot=14,UnitsMost=4096;
struct Waits { bool known=false,setup=false;float seconds=0;std::vector<std::string> what; };   // known: the state could be read; setup: it is waiting now
// ready(unit, its answer's code): asks an actor unit; none: that part is left out. player: his entity, 0 unknown.
Waits look(const discovery::Sampler&,uint64_t player,const std::function<bool(uint64_t unit,uint64_t code)>& ready={});
}
