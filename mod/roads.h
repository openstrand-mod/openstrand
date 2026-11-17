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
constexpr uint8_t WireType=14;                       // the ordered event stream's type for road news
constexpr int Kinds=6;                               // the game's paver materials (crystals, resin, metal, ceramic, chemical, alloy)
constexpr uint32_t Built=1,Material=10,Total=20;     // the event's item: Built; Material + kind with an amount just
                                                     // delivered; Total + kind with all a paver holds of it (on joining)
constexpr int32_t Most=1000000;                      // more than this in one look is not a delivery
using Set=std::array<int32_t,Kinds>;
// Level 1 = paver without road, 2 and up = road built. own = delivered by this player, net = by others.
struct Paver { uint64_t address=0; uint32_t id=0,level=0; Set own{},net{}; };
// Every paver of the construction manager (image+0x7bf4960; list +0x56a258 / +0x56a260, type byte +0x34 == 36).
std::vector<Paver> readPavers(const discovery::Sampler&,uint64_t base);
// The game's online ledger of paver materials (game_offsets.md, "Roads, signs and lost cargo through the server"):
// the highway manager H = **(image+0x7c173b0). Per paver (map H+0x300) the share of each requirement that other
// players' materials may fill and the paver that must be built first; per paver and material (map H+0x310) the last
// total the server answered, when, and what the game took of it. A paver that is not in the first map takes nothing.
struct Share { int32_t after=-1; float factor=0; };
struct Seen { int64_t time=0,taken=0,last=0; };
struct Ledger { bool read=false; std::map<uint32_t,Share> shares; std::map<std::pair<uint32_t,uint32_t>,Seen> seen; };
Ledger readLedger(const discovery::Sampler&,uint64_t base);
// All a paver holds as the ledger counts it (the paver's virtual +0x120): own, the entries at +0x228, others' and the
// online materials not counted yet. False when unreadable.
bool held(const discovery::Sampler&,uint64_t paver,Set& out);
// What the game would still take from other players per material: round(need * factor) less all the paver holds
// (0 when it holds that much); Unlimited for a material the level does not need, or with the paver's "no cap" byte.
constexpr int32_t Unlimited=-1;
Set room(const Set& need,const Set& held,float factor,bool uncapped=false);
struct News { uint32_t id=0,item=0; int32_t amount=0; };
class Sync {
public:
    // What this player delivered to each paver since the last look, and the roads built since (the first look
    // learns; a road completed here for the partner is not news).
    std::vector<News> observe(const std::vector<Paver>&);
    // The partner's news: the local paver it applies to, or null (unknown paver, nonsense, or a road already built).
    static const Paver* wanted(const std::vector<Paver>&,const News&);
    // On joining, each player tells the other all its pavers hold and which roads are built, so both worlds end up
    // with the roads of either: the list to send.
    static std::vector<News> everything(const std::vector<Paver>&);
    // A Total from the partner: how much of that material the local paver is short of it (0 = nothing to give).
    static int32_t owed(const Paver&,const News&);
    void applied(uint32_t id){applied_.insert(id);}
    void forget(){seen_.clear();applied_.clear();primed_=false;}        // another world: learn again
private:
    std::map<uint32_t,Paver> seen_;std::set<uint32_t> applied_;bool primed_=false;
};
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
}
