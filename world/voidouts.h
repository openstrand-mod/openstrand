#pragma once
// The world-event payload for a crater, shared by the server and game-free adapter.
// place: game axes; data: radius in metres, yaw in radians, area | disabled << 16.
#include <cmath>
#include <cstdint>
#include <vector>
namespace world::voidouts {
constexpr int64_t MaxKey=(int64_t(1)<<52)-1;
inline bool valid(int64_t key,int64_t value,const std::vector<double>& place,const std::vector<double>& data){
    if(key<0||key>MaxKey||value!=1||place.size()!=3||data.size()!=3)return false;
    for(double x:place)if(!std::isfinite(x)||std::fabs(x)>=100000)return false;
    return std::isfinite(data[0])&&data[0]>0&&data[0]<1000&&float(data[0])>0&&float(data[0])<1000&&std::isfinite(data[1])&&std::fabs(data[1])<=3.14159265358979323846
        &&std::isfinite(data[2])&&data[2]>=0&&data[2]<=131071&&std::floor(data[2])==data[2]&&int64_t(data[2])%65536!=65535;
}
}
