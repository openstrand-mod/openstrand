#pragma once
// The story orders a group has handed in (docs/design/one-hand-in.md; kind `orderdone` of the world events): who handed an
// order in first and the state its facility had afterwards, kept with the world so that a friend who comes back a day later has
// it finished too. Header only, pure: no clock, no I/O.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
namespace world::orderdone {
constexpr int64_t KeepSeconds=90*24*3600,MissionMax=0xffffffffll;
constexpr size_t Most=1024;                                  // the game has some 600 orders of every kind
constexpr double UnitMax=1e6,StateMin=1,StateMax=3,LimitMax=5;   // a facility's unit id, its connection and the stars it may give (mod/facilitynet.h)
// key the mission, value 1 handed in or 0 taken back (its player has the order open again), data nothing or {facility, state,
// limit} (limit 0: not known).
inline bool valid(int64_t key,int64_t value,const std::vector<double>& data){
    if(key<1||key>MissionMax||value<0||value>1)return false;
    if(data.empty())return true;
    const auto whole=[](double x,double least,double most){return std::isfinite(x)&&x>=least&&x<=most&&std::floor(x)==x;};
    return value==1&&data.size()==3&&whole(data[0],0,UnitMax)&&whole(data[1],StateMin,StateMax)&&whole(data[2],0,LimitMax);
}
struct Held {bool have=false,own=false;std::vector<double> data;};
enum class Act {Keep,Take,Drop};
// A second hand-in only adds a facility, a further state or a higher limit (`data` is what to keep then); taking back is for the player who said it.
inline Act merge(const Held& held,int64_t value,std::vector<double>& data){
    if(!value)return held.have
#ifndef MUTANT_ORDERDONE_ANYONE_TAKES_BACK
        &&held.own
#endif
        ?Act::Drop:Act::Keep;
    if(!held.have)return Act::Take;
    if(data.empty()||data==held.data)return Act::Keep;
#ifndef MUTANT_ORDERDONE_LOWERS
    if(!held.data.empty()){
        if(data[0]!=held.data[0])return Act::Keep;
        for(size_t i=1;i<data.size();++i)data[i]=std::max(data[i],held.data[i]);
        if(data==held.data)return Act::Keep;}
#endif
    return Act::Take;
}
}
