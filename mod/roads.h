#pragma once
// Shared roads (roads.cpp). An auto-paver is one of the game's constructions (type 36) that every player's game has
// under the same construction id. What a player delivers to a paver is given to the partner's paver as "delivered by
// others", with the game's own routine for online contributions, which also builds the road at once when the
// materials are complete. A road that gets built in one game is completed in the partner's the same way.
// game_offsets.md, "Roads".
#include "discovery.h"
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>
namespace mod::roads {
constexpr uint8_t WireType=14;                       // the ordered event stream's type reserved for road news
constexpr int Kinds=6;                               // the game's paver materials (crystals, resin, metal, ceramic, chemical, alloy)
constexpr int32_t Most=1000000;                      // more than this in one look is not a delivery
using Set=std::array<int32_t,Kinds>;
// Level 1 = paver without road, 2 and up = road built. own = delivered by this player, net = by others.
struct Paver { uint64_t address=0; uint32_t id=0,level=0; Set own{},net{}; };
// Every paver of the construction manager (image+0x7bf4960; list +0x56a258 / +0x56a260, type byte +0x34 == 36).
std::vector<Paver> readPavers(const discovery::Sampler&,mod::ImageBase base);
// The game's online ledger of paver materials (game_offsets.md, "Roads, signs and lost cargo through the server"):
// the highway manager H = **(image+0x7c173b0). Per paver (map H+0x300) the share of each requirement that other
// players' materials may fill and the paver that must be built first; per paver and material (map H+0x310) the last
// total the server answered, when, and what the game took of it. A paver that is not in the first map takes nothing.
struct Share { int32_t after=-1; float factor=0; };
struct Seen { int64_t time=0,taken=0,last=0; };
struct Ledger { bool read=false; std::map<uint32_t,Share> shares; std::map<std::pair<uint32_t,uint32_t>,Seen> seen; };
Ledger readLedger(const discovery::Sampler&,mod::ImageBase base);
// All a paver holds as the ledger counts it (the paver's virtual +0x120): own, the entries at +0x228, others' and the
// online materials not counted yet. False when unreadable.
bool held(const discovery::Sampler&,uint64_t paver,Set& out);
// What the game would still take from other players per material: round(need * factor) less all the paver holds
// (0 when it holds that much); Unlimited for a material the level does not need, or with the paver's "no cap" byte.
constexpr int32_t Unlimited=-1;
Set room(const Set& need,const Set& held,float factor,bool uncapped=false);
struct Api {
    std::function<void(uint64_t paver,const Set&)> give;        // materials from the partner (0x2c321a0)
    std::function<void(uint64_t paver)> complete;               // give what is still missing: the road is built
    std::function<Set(uint64_t paver)> missing;                 // what the next level needs in all (0x2c59770); empty when supplied
    std::function<void(uint64_t paver,const Set&)> deliver;     // test: a delivery by this player, as the terminal does it
    // test: queue materials for devoteHighwayResources as the terminal's delivery does (0x3473fb0 per material; the
    // game sends the queue on its next update while signed in). False when the manager is not there.
    std::function<bool(uint32_t paver,const Set&)> devote;
};
Api nativeApi(discovery::Sampler&);
// Any construction (structures.h, upgrades): the same routines. raise gives the object, as from other players, what
// it lacks for `level` (it then goes to that level at once); upgrade delivers that as this player and queues the
// level-up, as the structure's menu does (test).
struct Levels { std::function<std::string(uint64_t object,uint32_t level)> raise,upgrade;   // returns what was done, for the log
                std::function<void(uint64_t object,const Set&)> give,deliver; };            // materials from the partner; test: a delivery by this player
Levels nativeLevels(discovery::Sampler&);
// The construction manager's level-up queue, what the structure's menu calls after a delivery: the game's 0x2c69170
// (manager, object) on the pinned build. The Xbox app's build has no such function: its one caller (the terminal's
// delivery, 0x2cf98e0) has it inlined (the manager's object list, its lock +0x56a5b8, the object's id +0x30 appended
// to the array +0x56a2a8 through the array's grow 0x1941a80), so there the mod takes the same steps (docs/design/xbox.md).
constexpr uint64_t QueueFn=0x2c69170,QueueCaller=0x2cf9c52,QueueGrow=0x1941a80,QueueLock=0x56a5b8,QueueArray=0x56a2a8,PointId=0x30;
struct QueueOps {
    std::function<bool(uint64_t,void*,size_t)> read;
    std::function<bool(uint64_t,const void*,size_t)> write;
    std::function<void(uint64_t lock,bool enter)> lock;                 // the manager's critical section
    std::function<uint64_t(uint64_t array,int32_t count)> grow;         // the array's storage for `count` ids (0: none)
};
// The inlined steps on any memory: the object's id, or -1 when the object is not in the manager's list (nothing queued).
int32_t queueSteps(const QueueOps&,uint64_t manager,uint64_t object);
// The queue of this build: the game's function, or the steps where the build has it only inlined. Throws (with why)
// when neither is pinned in this build.
using Queue=std::function<void(uint64_t manager,uint64_t object)>;
Queue nativeQueue(discovery::Sampler&);
}
