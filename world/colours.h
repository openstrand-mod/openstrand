#pragma once
// Player colours, protocol palette 1. Append entries; saved indices must never change meaning.
#include "../common/json.h"
#include <array>
#include <cstdint>
#include <set>
#include <stdexcept>
#include <string>
namespace world::colours {
struct Colour { const char* name;uint32_t rgb; };
inline constexpr std::array<Colour,8> Palette={{{"blue",0x5a91d8},{"orange",0xc17936},{"purple",0x9a80d0},{"green",0x3e9e83},
    {"pink",0xba6f91},{"olive",0x8d9536},{"coral",0xbc735c},{"teal",0x5a9ba9}}};
inline bool valid(int64_t index){return index>=0&&uint64_t(index)<Palette.size();}
inline int preference(const std::string& name){
    if(name.empty()||name=="auto")return -1;
    for(size_t i=0;i<Palette.size();++i)if(name==Palette[i].name)return int(i);
    throw std::runtime_error("colour: choose auto or a palette name");
}
inline unsigned assigned(size_t joined){
#ifndef MUTANT_COLOURS_JOIN
    return unsigned(joined%Palette.size());
#else
    (void)joined;return 0;
#endif
}
inline unsigned selected(unsigned current,const std::string& name){
    int p=preference(name);
#ifndef MUTANT_COLOURS_CHOICE
    return p<0?current:unsigned(p);
#else
    (void)p;return current;
#endif
}

// Only players currently placed by the relay; no names/locations and no dependence on map-sharing policy.
template<class Players,class Spots> json::Value roster(const Players& players,const Spots& spots,int64_t now,int64_t fresh,int64_t waitMs=5000){
    json::Value out=json::Value::object(),list=json::Value::array();std::set<uint64_t> listed;
    for(const auto& entry:players){const auto& p=entry.second;if(!p.relayId)continue;
#ifndef MUTANT_COLOURS_UNIQUE
        if(!listed.insert(p.relayId).second)continue;   // an old world file may hold an id twice: the mod refuses a roster that repeats one
#endif
#ifndef MUTANT_COLOURS_STALE
        auto spot=spots.find(p.relayId);if(spot==spots.end()||spot->second.at+fresh<now)continue;
#else
        (void)spots;(void)now;(void)fresh;
#endif
        json::Value v=json::Value::object();v.set("id",std::to_string(p.relayId));v.set("colour",int64_t(p.colour));list.push(v);}
    out.set("format",1);out.set("palette",1);out.set("players",list);out.set("wait_ms",waitMs);return out;
}
}
