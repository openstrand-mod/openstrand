#pragma once
// The vehicles a job may place (jobs.h Object, asset NAME): the game's own, to drive (parked.h Vehicle kind). One stands at its
// place once the run is under way and someone is near, and is taken away when the run ends and nobody sits in it.
// Header-only and pure.
#include <cstdint>
#include <string>
namespace mod::vehiclekinds {
struct Kind { const char* name;uint8_t kind;const char* title;float radius; };
inline constexpr Kind Kinds[]={{"trike",1,"Reverse trike",2},{"truck",2,"Truck",4}};
constexpr unsigned Most=8;   // of one job
inline const Kind* find(const std::string& n){for(auto& k:Kinds)if(n==k.name)return &k;return nullptr;}
}
