#pragma once
// The spawn registry's boss family (spawnreg.h Backend) on bossapi's Director: a registry group's trap options as the
// Director's placement (move.radius, move.route and route.mode, move.mode=follow, life, tar.encounter, move.engage,
// weather, aware=calm, kind.dive, kind.fly; docs/design/boss-trap-options.md) and the members as boss keys. One copy of
// this code serves the resident (mod.cpp spawnRegSetup) and the reloadable feature module when it holds both the
// registry and the Director (docs/design/hot-reload.md step 6): the module's registry then asks the module's Director
// directly, never through the resident. Pure: no game.
#include "bossapi.h"
#include "spawnreg.h"
#include <functional>
#include <optional>
#include <string>
#include <vector>
namespace mod::bossplace {
// The Director's placement for a group of a boss kind; nullopt (why) for a kind the Director does not place.
std::optional<bossapi::Placement> of(const spawnreg::Group&,std::string& why);
// The Director as the backend sees it (the resident's own, its front door, or the module's).
struct Director {
    std::function<std::vector<uint32_t>(const bossapi::Placement&,std::string& why)> place;
    std::function<bool(uint32_t key)> present,coming;
    std::function<bool(uint32_t key,std::string& why)> release;
    std::function<std::string(uint32_t key)> refusedWhy;
};
spawnreg::Backend backend(Director);
}
