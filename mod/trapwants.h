#pragma once
// The boss options' policy (trapopts.h weather, mercy, kind.reinforce; docs/design/boss-trap-options.md): which of the
// registry's groups want the placed fights' own weather off, a catch that never kills, or no quad reinforcements. The
// resident's boss option tick (mod.cpp tickPlacedSpheres) does the writes; this is what it asks for. Pure: the same code
// in the resident and in the reloadable feature module, which answers it while it holds the registry (spawnfront.h,
// docs/design/hot-reload.md step 4).
#include "spawnreg.h"
#include <cstdint>
#include <map>
#include <string>
#include <vector>
namespace mod::trapwants {
struct Wants {
    bool weatherOff=false;          // a group with weather=off not gone yet
    std::vector<uint32_t> mercy;    // alive groups with mercy=true: their fights' catches never kill
    std::vector<uint32_t> quiet;    // alive quad groups with kind.reinforce=false
    bool operator==(const Wants& o)const{return weatherOff==o.weatherOff&&mercy==o.mercy&&quiet==o.quiet;}
};
Wants of(const std::map<uint32_t,spawnreg::Group>&);
std::string encode(const Wants&);
bool decode(const std::string&,Wants&);
inline bool listed(const std::vector<uint32_t>& keys,uint32_t key){for(auto k:keys)if(k==key)return true;return false;}
}
