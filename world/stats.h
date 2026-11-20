#pragma once
// Bounded aggregate counters for accepted reports on one server; no positions or account keys are serialized here.
#include "json.h"
#include <array>
#include <deque>
#include <map>
#include <string>
#include <vector>
namespace world::stats {
enum Stat : size_t { Orders,Deliveries,Units,Structures,Level1,Level2,Level3,LikesGiven,LikesReceived,RoadMaterials,CargoPlaced,CargoTaken,Mules,Walked,Driven,Played,Count };
inline constexpr std::array<const char*,Count> Keys{{"orders_taken","deliveries","units_delivered","structures_built","level_1","level_2","level_3","likes_given","likes_received","road_materials","cargo_set_down","cargo_taken","mules_downed","walked_cm","driven_cm","played_ms"}};
inline constexpr std::array<const char*,Count> Labels{{"Orders taken together","Deliveries together","Units handed in","Structures built","Structures raised to level 1","Structures raised to level 2","Structures raised to level 3","Likes given","Likes received","Road materials","Cargo set down","Cargo taken","MULEs downed","Distance walked (cm)","Distance driven (cm)","Time played (ms)"}};
constexpr int64_t MaxTotal=1000000000000ll;constexpr size_t RecentMax=256,Top=5;
struct Totals {
    std::array<int64_t,Count> values{};
    std::map<std::string,int64_t> recent;std::deque<std::string> recentOrder; // bounded replay window for order/unit/MULE/level reports
    bool add(Stat,int64_t amount=1);
    bool once(const std::string& key,int64_t value);
    void event(const std::string& kind,int64_t key,int64_t party,int64_t value);
    json::Value snapshot() const;
    void restore(const json::Value&); // strict; an absent field means an older world, zero counters
};
struct Place {std::array<double,3> position{};uint64_t ms=0;uint32_t area=0;uint16_t flags=0;bool read=false;};
void travel(Totals&,Place& previous,const Place& next);
struct Player {std::string id,name;std::array<int64_t,Count> values{};};
json::Value leaderboard(const std::vector<Player>&,const std::string& own,bool others);
}
