#pragma once
// The land a side can hold on a server (docs/reference/features/factions.md): the country around each place of the game that takes deliveries. Work counts
// for the land its job begins in; the side whose players did most there within a week holds it. The server counts (world/jobs.cpp), the game shows it
// (mod/finder.cpp, the signs). Pure. Where the places are, metres on the map, comes from data/story/places.txt.
#include "factions.h"
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
namespace lands {
struct Land { const char* id;const char* name;unsigned region;double x,z; };
constexpr size_t Count=18;
inline constexpr std::array<Land,Count> All{{
    {"capital","Capital Knot City",100,1432,701},{"west","Incinerator West of Capital Knot City",100,526,329},{"port","Port Knot City",100,-1984,-480},
    {"lake","Lake Knot City",200,2587,2014},{"engineer","Engineer",200,2194,1190},{"craftsman","Craftsman",200,1226,1319},{"ashes","Incinerator West of Lake Knot City",200,-342,2226},
    {"north","Distribution Center North of Mountain Knot City",200,-1742,2038},{"mountain","Mountain Knot City",200,-1100,271},{"doctor","Doctor",200,-1427,57},{"heartman","Heartman's Lab",200,-1213,-221},
    {"weather","Weather Station",200,36,-74},{"junk","Junk Dealer",200,1620,-276},{"artist","Chiral Artist's Studio",200,2154,-911},{"mama","Mama's Lab",200,1025,-982},
    {"south","South Knot City",200,1379,-1285},{"farm","Timefall Farm",200,91,-1619},{"hill","Aaron Hill",200,-2631,-2039}}};
constexpr double Far=1600;                                                     // beyond it is nobody's
constexpr int64_t Days=7,Least=20;                                             // what counts, and what it takes to hold one
using Points=std::array<int64_t,factions::Count>;
inline int index(const std::string& id){for(size_t i=0;i<Count;++i)if(id==All[i].id)return int(i);return -1;}
// The land a spot belongs to: the nearest place's; -1: none, or it is not known which map it is on (region 0).
inline int at(unsigned region,double x,double z){int best=-1;double d=Far;for(size_t i=0;i<Count;++i)if(All[i].region==region){const double m=std::hypot(All[i].x-x,All[i].z-z);if(m<=d){d=m;best=int(i);}}return best;}
// Who holds it; -1: nobody, also when two did as much.
inline int holder(const Points& p){int best=-1;int64_t most=Least-1;bool alone=false;
    for(size_t i=0;i<p.size();++i)if(p[i]>most){most=p[i];best=int(i);alone=true;}else if(p[i]==most)alone=false;
#ifndef MUTANT_LAND_TIE
    return alone?best:-1;
#else
    return best;
#endif
}
}
