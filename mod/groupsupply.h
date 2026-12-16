#pragma once
// Materials and repairs on shared structures, in group play (opt-in `group_materials`; ../world/README.md, "Materials
// and repairs on shared structures"; game_offsets.md, "Materials and repairs of a structure"). Structure levels are
// shared already (world events kind `level`); this shares what is put into a structure short of a level, and repairs.
//
// A construction object keeps, per material (six kinds), what this porter delivered (`+0x210`), a list of contributors
// from a served object's `mt` (`+0x228`), what others delivered (`+0x248`, where the game's routine for other players'
// materials adds), and what this porter put in as repairs (`+0x260`). The game's own level needs and its "have" are
// totals over all three material sets, so the counts are cumulative over the structure's life.
//
// Each game says, per structure with an online id, the totals its porter put in (kind `supply`, key: the online id's
// hash as for levels, data: six material and six repair counts); for his own structures the contributors list is his
// too (it came with his save). The server keeps one entry per structure and player and hands each game the others'.
// Materials: what the others put in, less what this game already counts from others (net, and on another player's
// structure the list its builder's upload brought, which his totals include), is given with the
// game's own routine for other players' materials, never past the top level's need: a rule on the game's state, so it
// cannot count twice, whatever arrived first (a `level` event's raise, a reload, the same answer read again). Repairs
// are effects, not counts: the others' repair counts not applied before are turned into durability with the
// structure's own repair values and repair routine; what was applied is kept per server world (a Ledger file), so a
// restart or a reload never repairs twice. Wear itself is not shared here: each game's timefall wears its own copy, and
// groupwear.h (group_wear) keeps the copies' durability in step.
#include "discovery.h"
#include "groupevents.h"
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>
namespace mod::groupsupply {
constexpr int Kinds=6;
using Set=std::array<int32_t,Kinds>;
constexpr int32_t Most=1000000;                 // a count above this (or below 0) is not read as one
constexpr uint8_t PaverType=0x24;               // auto-pavers: roads paved together (roadshare.h), not here
constexpr size_t SayPerLook=16;                 // totals said at one look at most (the rest at the next)
constexpr size_t ListMost=64;                   // contributors read from a structure's list at most
constexpr uint64_t ObjectRead=0x200,ObjectBytes=0x80;   // one read of +0x200..+0x280 per structure
// Object fields (game_offsets.md, "Materials and repairs of a structure").
constexpr uint64_t OwnAt=0x210,ListCountAt=0x228,ListAt=0x230,ListStride=0x38,ListMats=0x10,NetAt=0x248,RepairAt=0x260;
constexpr uint64_t DurabilityAt=0xd8,LevelAt=0x84,ConfigAt=0x90,TopAt=0x98,RepairValueAt=0x210,MaxDurabilityAt=0xa0;
// One structure of this game with an online id, as read.
struct Structure {
    int64_t key=0;                                // groupevents::levelKey(online id)
    uint64_t object=0;
    uint8_t type=0,owner=0;                       // owner 1: built by this porter (object +0xb2)
    bool built=true;                              // construction state 1 or 2
    uint32_t level=0,top=0;
    Set own{},listed{},net{},repair{};
    float durability=0;
    std::array<double,3> position{};             // game axes, metres (groupwear.h: which structures are near)
};
// The totals one player put into one structure: what is said, and what is heard of the others (party: the server's
// number for that player, the same for every structure).
struct Totals { Set materials{},repairs{}; bool operator==(const Totals& o) const {return materials==o.materials&&repairs==o.repairs;} };
struct Said { int64_t key=0; Totals totals; };
struct Give { uint64_t object=0; int64_t key=0; Set set{}; uint32_t level=0,top=0; };
struct Repair { uint64_t object=0; int64_t key=0; Set counts{}; };
struct Credit { int64_t key=0; bool materials=false,repairs=false; };
struct Plan { std::vector<Give> gives; std::vector<Repair> repairs; std::vector<Credit> credits; };
bool sane(const Set&);
// What this porter says he put into a structure: his own counts; for his own structure the contributors list too.
Totals mine(const Structure&);
// The repair counts of others already turned into durability here, per structure; kept per server world as text,
// one "key m0 .. m5" a line.
class Ledger {
public:
    Set applied(int64_t key) const;
    void set(int64_t key,const Set& s){applied_[key]=s;}
    std::string dump() const;
    static Ledger load(const std::string&);
    bool empty() const {return applied_.empty();}
private:
    std::map<int64_t,Set> applied_;
};
class Supply {
public:
    // What to say now: structures whose totals differ from what was said this session (or since the server's last full
    // answer: a server that started again has lost nothing it kept, but one that did is told again) (nothing for a structure with
    // nothing put in, a paver, one not built), at most SayPerLook a look. Nothing until `ready()`: the first looks after
    // a load see the save's numbers arrive.
    std::vector<Said> say(const std::vector<Structure>&);
    void ready(bool r){ready_=r;}
    // Another player's totals for a structure, as the server lists them; `full`: this answer lists everything (what was
    // heard before is dropped first). Increases heard after the first answer are credited to the builder.
    void answer(bool full);
    void heard(int64_t key,int64_t party,const Totals&);
    // What the others put in, summed over players.
    Totals others(int64_t key) const;
    // What to give and repair here now, and the builder's credits. `room`: what a structure still takes until its top
    // level (asked only when something is due; nothing when unreadable). The ledger moves on by the repairs planned.
    Plan plan(const std::vector<Structure>&,const std::function<std::optional<Set>(uint64_t object)>& room,Ledger&);
    size_t parties() const {return heard_.size();}
    bool queueOnce(int64_t key,uint32_t level){return queued_.insert({key,level}).second;}
private:
    std::map<int64_t,Totals> said_;
    std::map<std::pair<int64_t,int64_t>,Totals> heard_;
    std::map<int64_t,Credit> fresh_;std::set<std::pair<int64_t,uint32_t>> queued_;
    bool ready_=false,primed_=false,full_=false,quiet_=false;
};
// The game's routines (game thread). give: materials of other players (0x2c321a0, adds to +0x248); room: the top
// level's need (0x2c5d9d0) less what is there; supplied: the next level is supplied (0x2c59770 == 0); levelUp: the
// manager's level-up queue (0x2c69170), what the structure's menu calls after a delivery; repair: durability for repair
// counts by the structure's repair values (config +0x210, floats), through its own repair method (vtable +0x140 =
// 0x2ca2d30), returns the amount; deliverRepair (lab): a repair as this porter (0x2c41cb0, then the same method).
struct Api {
    std::function<void(uint64_t object,const Set&)> give;
    std::function<std::optional<Set>(uint64_t object)> room;
    std::function<bool(uint64_t object)> supplied;
    std::function<void(uint64_t object)> levelUp;
    std::function<float(uint64_t object,const Set&)> repair;
    std::function<float(uint64_t object,const Set&)> deliverRepair;
};
Api nativeApi(discovery::Sampler&);
// One look of the mod (mod.cpp tickGroupMaterials). take: the server's answers (kind supply), at every look, whatever the
// game does. step: what to say, the gives and repairs done with `api`, and a level-up queued where a give supplied the
// next level (once per structure and level), as the structure's menu does after a delivery; lines for the builder.
struct Counters { uint64_t said=0,heard=0,given=0,repaired=0,levelUps=0,credits=0; };
struct Step { std::vector<groupevents::Event> say; std::vector<std::string> notes; std::vector<std::u16string> lines; bool ledgerChanged=false; };
void take(Supply&,const std::vector<groupevents::Answer>&,Counters&);
Step step(Supply&,Ledger&,const std::vector<Structure>&,const Api&,Counters&);
// Every built structure with an online id (own_strand::readStructures), with its counts and durability.
std::vector<Structure> read(const discovery::Sampler&,mod::ImageBase base,uint64_t imageSize);
// The fields of one object, from its +0x200..+0x280 bytes and its contributors list (false: unreadable or nonsense).
bool fields(const discovery::Sampler&,uint64_t object,Structure&);
// The fake world's structures (mod_test_supply_*): what read and Api do to a game, in memory.
class Sandbox {
public:
    struct Thing { Structure s; Set need{}; float maxDurability=1000; Set values{}; };   // need: the top level's need in all
    void add(int64_t key,uint8_t owner,uint32_t level,uint32_t top,const Set& need,float durability);
    std::vector<Structure> read() const;
    Api api();
    bool deliver(int64_t key,const Set& materials);   // as this porter, through the menu
    bool repairHere(int64_t key,const Set& counts);   // as this porter
    bool wear(int64_t key,float durability);
    const Thing* find(int64_t key) const;
    unsigned levelUps=0;bool slow=false;   // slow: a queued level-up has not been built yet (the game takes about 50 s)
private:
    std::map<int64_t,Thing> things_;
    Thing* at(uint64_t object);
};
}
