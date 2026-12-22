#pragma once
// The cargo a job may place (jobs.h Object, asset NAME): the game's items by their hash (testmode.cpp has where they were
// read). It lies at its place once the run is under way and someone is near, belongs to the job, and is taken away when the
// run ends (cargoset.h). Header-only and pure.
#include <cstdint>
#include <string>
namespace mod::cargokinds {
struct Kind { const char* name;uint32_t hash;const char* title; };
inline constexpr Kind Kinds[]={{"resins_small",0x0782598d,"Small resins crate"},{"resins",0x0ae5c9ac,"Resins crate"},{"metals",0x485b9f46,"Metals crate"},{"ceramics",0x09e6bb84,"Ceramics crate"},
    {"chemicals",0x2b555a36,"Chemicals crate"},{"special_alloys",0x0f0cdc02,"Special alloys crate"},{"chiral_crystals",0x3325515b,"Chiral crystals"}};
inline const Kind* find(const std::string& n){for(auto& k:Kinds)if(n==k.name)return &k;return nullptr;}
}
