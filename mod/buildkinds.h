#pragma once
// The structures a job may place (jobs.h Object, asset NAME): the game's own, by their Net construction type
// (livebuild.cpp netType). They stand for as long as the job is loaded, in every member's own game, and are never saved
// (stageset.h). Left out: the safe house (the game gave no record for a requested one), the climbing anchor (its line)
// and the catapult. Header-only and pure.
#include <cstddef>
#include <cstdint>
#include <string>
namespace mod::buildkinds {
struct Kind { const char* name;uint8_t type;const char* title;float radius; };   // radius: about its size on the ground, for the editor's ring
inline constexpr Kind Kinds[]={{"shelter",19,"Timefall shelter",6},{"generator",16,"Generator",3},{"postbox",7,"Postbox",3},{"watchtower",10,"Watchtower",4},
    {"zipline",23,"Zip-line",2},{"ladder",26,"Ladder",2},{"bridge_30",32,"Bridge, 30 m",15},{"bridge_45",35,"Bridge, 45 m",22},{"chiral_bridge",42,"Chiral bridge",8},{"jump_ramp",45,"Jump ramp",5}};
inline const Kind* find(const std::string& n){for(auto& k:Kinds)if(n==k.name)return &k;return nullptr;}
}
