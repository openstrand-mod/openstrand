#pragma once
// One of the game's own files, asked for by its Location and the UUID of the object that is wanted of it, and kept loaded for as long as it is held (arenaload.h's calls into the
// game's streaming). What is held is the mod's own reference: the game loads and lets go of the file as it does for itself. Windows only.
#include "arenaplan.h"
#include "discovery.h"
#include <cstdint>
#include <functional>
#include <string>
namespace mod::gamefile {
using arenaplan::Uuid;
constexpr size_t MaxLocation=200;
bool parseUuid(const std::string&,Uuid&);                       // 32 hex digits, in file order
bool goodLocation(const std::string&);                          // lower case, digits, _ / . -, with a folder
struct Files {
    std::function<uint64_t(const std::string& location,const Uuid&,std::string& why)> open;   // a number for it, 0: why not
    std::function<uint64_t(uint64_t file,std::string& why)> object;                           // the object, once it is there; 0 without a reason: on its way
    std::function<void(uint64_t file)> close;
};
Files native(const discovery::Sampler&);                        // throws with why not
}
