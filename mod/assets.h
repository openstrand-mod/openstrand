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
}
