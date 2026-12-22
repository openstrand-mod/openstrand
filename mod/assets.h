#pragma once
// The assets a placement may name (docs/design/boss-trap-options.md "Future: structures and props"): a Strandbox trap or a
// job's `spawn` places one asset (its name), at a place, with options (trapopts.h) and a lifetime. Header-only and pure.
// Bosses and enemies (the spawn registry's kinds, spawnkinds.h) are one family; structures and props placed by their game
// resource will be another, added here with their own rows and their own spawner behind the registry (a new
// spawnreg::Backend), without a new placement model.
#include "spawnkinds.h"
#include <cstddef>
#include <cstdint>
#include <string>
namespace mod::assets {
enum class Family : uint8_t { Enemy };   // later: Structure, Prop
inline const char* familyName(Family f){static const char* const n[]={"enemy"};return n[size_t(f)];}
struct Asset {
    std::string name;Family family=Family::Enemy;
    const char* what="";          // one line for the editor
    uint32_t limit=1;             // at most so many alive at once (its spawner's ceiling)
    std::string refused;          // "" when it can be placed in this build, else why not
};
// Every asset, in the editor's order (the enemies in spawnkinds.h order: their index is the Strandbox `spawn` line's KIND).
inline size_t count(){return spawnkinds::count();}
inline Asset at(size_t i){
    Asset a;const auto* k=spawnkinds::at(i);if(!k)return a;
    a.name=k->name;a.family=Family::Enemy;a.what=k->what;a.limit=k->limit;a.refused=spawnkinds::refusal(*k);
    return a;
}
inline bool known(const std::string& name){return spawnkinds::find(name)!=nullptr;}
inline Family familyOf(const std::string& name){(void)name;return Family::Enemy;}   // every known asset is an enemy today
// The name a player sees and the shelf it is on in the editor; an asset with none shows its own name.
struct Shown { const char* name;const char* title;const char* shelf; };
inline Shown shown(const std::string& n){
    static constexpr Shown k[]={{"titan","Titan","Bosses"},{"whale","Whale","Bosses"},{"octopus","Octopus catcher","Bosses"},{"quad","Lion catcher","Bosses"},{"ghost","Ghost catcher","Bosses"},
        {"higgs","Higgs","Bosses"},{"cliff","Cliff, WW1","Bosses"},{"cliff_ww2","Cliff, WW2","Bosses"},{"cliff_vn","Cliff, Vietnam","Bosses"},
        {"gazer","BT","BTs"},{"jellyfish","BT jellyfish","BTs"},{"btarea","BT area with timefall","BTs"},{"hands","BT hands","BTs"},
        {"mule","MULE","Enemies"},{"demens","Homo Demens","Enemies"},{"mule_friendly","Friendly MULE","Enemies"},{"soldier","Soldier, WW1","Enemies"},{"soldier_ww2","Soldier, WW2","Enemies"},
        {"soldier_vn","Soldier, Vietnam","Enemies"},{"soldier_afg","Soldier, Afghanistan","Enemies"},
        {"gun_ww1","Fixed gun, WW1","War machines"},{"gun_demens","Fixed gun, Demens","War machines"},{"gun_rubber","Fixed gun, rubber","War machines"},{"launcher","Shell launcher, WW1","War machines"},
        {"launcher_b","Shell launcher, barrage","War machines"},{"launcher_ww2","Shell launcher, WW2","War machines"},{"launcher_vn","Mortar, Vietnam","War machines"},{"tank","Tank","War machines"},
        {"plane_ww1","Planes, WW1","War machines"},{"plane_ww2","Fighters, WW2","War machines"},{"plane_vn","Helicopters, Vietnam","War machines"}};
    for(auto& x:k)if(n==x.name)return x;
    return {nullptr,nullptr,"Enemies"};
}
}
