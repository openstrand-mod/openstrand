#pragma once
// Timefall wear kept in step on shared structures, in group play (opt-in `group_wear`; ../world/README.md, "Timefall wear
// kept in step"). Repairs are shared (groupsupply.h), but each game's timefall wears its own copy of a structure, so the
// copies drift apart. Here each game says the durability of the structures near its porter (world events kind `wear`,
// key: the online id's hash as for levels, data: the durability and 1 when this porter built it); the server hands
// every game only the one to follow per structure: its builder's while his game says it, else the lowest party's (the
// server's number of a player) among the games that said it in the last minute, and none to the game it came from.
// A game that hears one sets its own copy to it when they differ by more than a threshold (Share of the structure's
// most durability at its level, at least Least): one write of the durability (object +0xd8) on the game thread, the
// place the supply test wear writes. Never on the porter's own structures (he is the one followed), never below Floor
// (a structure collapses by its own game's wear), never past the most; a lower value is not followed for GraceMs after
// the durability rose here (a repair here, or the others' repair applied by groupsupply.h).
#include "discovery.h"
#include "groupevents.h"
#include "groupsupply.h"
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>
namespace mod::groupwear {
constexpr double NearMetres=300;               // structures said and followed: this near the porter
constexpr size_t SayPerLook=16;                // said at one look at most (the rest at the next)
constexpr uint64_t RefreshMs=20000;            // a structure near is said again at least this often (fresh 60 s on the server)
constexpr float Share=0.02f,Least=1.f,Floor=1.f;
constexpr uint64_t GraceMs=60000,HeardMs=45000;   // HeardMs: a heard durability not followed within this long is dropped
// The game's side: a structure's most durability at its level (none: it does not wear), and the write.
struct Api {
    std::function<std::optional<float>(uint64_t object)> most;
    std::function<bool(uint64_t object,float durability)> set;
};
// most: config (object +0x90) +0xa0 + 4 * (level - 1), at most the fifth; set: a construction object (its table's repair
// slot is the game's repair method) whose durability is finite, written with `write` (4 bytes at object +0xd8).
Api nativeApi(const discovery::Sampler&,std::function<bool(uint64_t at,const void* from,size_t n)> write);
Api sandboxApi(groupsupply::Sandbox&);   // the fake world's structures (mod_test_supply_*)
float threshold(float most);
struct Counters { uint64_t said=0,heard=0,set=0,held=0; };
struct Step { std::vector<groupevents::Event> say; std::vector<std::string> notes; };
class Wear {
public:
    explicit Wear(uint64_t refreshMs=RefreshMs):refresh_(refreshMs){}
    // The server's answers (kind wear): what to follow per structure. A full answer drops what was heard before.
    void take(const std::vector<groupevents::Answer>&,uint64_t now,Counters&);
    // One look (game thread): what to say, and the writes done with `api`. `porter`: where the porter stands (nullptr:
    // unknown, nothing is near); `ready`: the load has settled (before, the save's numbers arrive: nothing said or set).
    Step step(const std::vector<groupsupply::Structure>&,const std::array<double,3>* porter,bool ready,const Api&,uint64_t now,Counters&);
private:
    struct Said { float durability=0;uint64_t at=0; };
    struct Heard { float durability=0;uint64_t at=0;bool done=false; };
    std::map<int64_t,Said> said_;std::map<int64_t,Heard> heard_;std::map<int64_t,float> seen_;std::map<int64_t,uint64_t> grace_;
    uint64_t refresh_;
};
}
