#pragma once
// The lasting porter level (docs/reference/features/porter-level.md): what somebody has done on a server, for good. The server adds it up
// (world/porters.cpp) and the game shows it (mod/finder.cpp, the name tags). Pure: counts in, points, level, title and medals out. Nothing here
// ever goes down: a level is a memory, the porters of the week are the contest.
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>
namespace porterlevel {
// jobs: each once a day; made: runs of others of his jobs; built, raised: structures; walked, driven: whole km; events: world events seen through; goals: goals of the week he helped to reach (weekgoal.h).
enum Deed : size_t { Jobs,Wins,Best,Made,Deliveries,Built,Raised,Walked,Driven,Likes,Mules,Events,Goals,Count };
using Deeds=std::array<int64_t,Count>;
inline constexpr std::array<const char*,Count> Keys{{"jobs","wins","best","made","deliveries","built","raised","walked","driven","likes","mules","events","goals"}};
inline constexpr std::array<int64_t,Count> Worth{{10,15,25,2,10,2,3,2,1,1,1,40,50}};   // points each
constexpr int64_t Most=1000000000;   // of any one deed; 1e9 of all of them stays far inside 64 bits
inline int64_t points(const Deeds& d){int64_t n=0;for(size_t i=0;i<Count;++i)n+=std::clamp<int64_t>(d[i],0,Most)*Worth[i];return n;}
constexpr unsigned LevelMost=999;
// The points a level begins at: 0, 50, 150, 300, 500 ... each one asks for 50 more than the one before.
constexpr int64_t from(unsigned level){return level<2?0:25*int64_t(level-1)*int64_t(level);}
inline unsigned level(int64_t points){unsigned lo=1,hi=LevelMost;while(lo<hi){const unsigned mid=(lo+hi+1)/2;if(from(mid)<=points)lo=mid;else hi=mid-1;}return lo;}
struct Title { unsigned level;const char* name; };
inline constexpr Title Titles[]={{1,"Newcomer"},{5,"Runner"},{10,"Courier"},{15,"Porter"},{20,"Trusted porter"},{30,"Seasoned porter"},{40,"Veteran porter"},{50,"Master porter"},{75,"Great deliverer"},{100,"Legend"}};
inline const char* title(unsigned level){const char* t=Titles[0].name;for(auto& x:Titles)if(level>=x.level)t=x.name;return t;}
inline bool titleAt(unsigned level){for(auto& x:Titles)if(x.level==level)return level>1;return false;}   // a new title begins with this level
struct Medal { Deed deed;const char* name;std::array<int64_t,3> at; };   // bronze, silver, gold
inline constexpr Medal Medals[]={{Jobs,"Job runner",{10,100,500}},{Wins,"Match winner",{5,50,250}},{Deliveries,"Deliverer",{10,100,500}},{Walked,"On foot",{50,250,1000}},{Driven,"On the road",{100,500,2000}},
    {Built,"Builder",{10,100,500}},{Made,"Job maker",{5,50,250}},{Likes,"Well liked",{100,1000,10000}},{Mules,"MULE breaker",{25,250,1000}},{Events,"Event regular",{3,25,100}},{Goals,"All together",{1,5,20}}};
struct Won { const Medal* medal;unsigned grade; };   // grade: 1 bronze, 2 silver, 3 gold
inline std::vector<Won> medals(const Deeds& d){
    std::vector<Won> out;for(auto& m:Medals){unsigned g=0;while(g<3&&d[m.deed]>=m.at[g])++g;if(g)out.push_back({&m,g});}
    std::stable_sort(out.begin(),out.end(),[](auto& a,auto& b){return a.grade>b.grade;});return out;}
inline const char* gradeName(unsigned g){return g>=3?"gold":g==2?"silver":"bronze";}
}
