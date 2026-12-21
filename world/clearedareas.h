#pragma once
// The world-event payload for a cleared area (a catcher fight ended with its area cleared), shared by the server and the
// game-free adapter. place: [x, y, 0] in the game's axes; data: [radius in metres, seconds the sphere still has, area].
#include <cmath>
#include <cstdint>
#include <vector>
namespace world::clearedareas {
constexpr int64_t MaxKey=(int64_t(1)<<52)-1;
// A cleared sphere lasts about this long in the game (its countdown starts at 300); the server holds the event as long, so
// a player who joins or arrives later is told what is left of it.
constexpr int64_t KeepSeconds=300;
constexpr double MaxSeconds=600;
inline bool valid(int64_t key,int64_t value,const std::vector<double>& place,const std::vector<double>& data){
    if(key<0||key>MaxKey||value!=1||place.size()!=3||data.size()!=3)return false;
    for(double x:place)if(!std::isfinite(x)||std::fabs(x)>=100000)return false;
    return std::isfinite(data[0])&&data[0]>0&&data[0]<2000&&std::isfinite(data[1])&&data[1]>=0&&data[1]<=MaxSeconds
        &&std::isfinite(data[2])&&data[2]>=0&&data[2]<=65534&&std::floor(data[2])==data[2];
}
}
