#pragma once
// Moving a MULE from outside its AI: the actor's own teleport and the two rotation helpers the puppets of the authority
// scheme (authority.h, worldmules.h, trapsteer.h) and the lab's mulemove use. The move (game_offsets.md, "Moving a
// MULE"): the MULE game actor's own teleport, virtual +0x40 of its vtable (image+0x3db7078 -> 0x2ad20a0), the call the
// game's script function TeleportNpc makes for its actors. It stores the transform, puts the position on the navigation
// mesh, and at LOD 2 teleports the entity (0x235a010).
#include "gamelayout.h"
#include "discovery.h"
#include "enemies.h"
#include "../core/core.h"
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>
namespace mod::enemyposes {
// Heading of a rotation (rows, the game's z up) and the upright rotation of a heading.
double heading(const std::array<float,9>& rotation);
std::array<float,9> upright(double heading);
struct Place { std::array<double,3> position{}; std::array<float,9> rotation{}; };
// The MULE actor's own teleport; throws when the game's code differs from the pinned image (and off Windows). The
// returned function checks the actor (committed memory, the MULE actor vtable, its teleport slot, live byte) and
// returns false when it does not move it.
std::function<bool(uint64_t actor,const Place&)> nativeTeleport(discovery::Sampler&);
// The checks nativeTeleport makes on an actor, on any platform (the test runs them on fake memory).
bool movable(const discovery::Sampler&,mod::ImageBase base,uint64_t actor);
constexpr uint64_t TeleportSlot=0x40,TeleportFunction=0x2ad20a0,BaseTeleport=0x22f8d90,EntityTeleport=0x235a010;
constexpr uint64_t MuleTeleportCall=0x2ad216c,BaseTeleportCall=0x22f8dd5;   // the override's call, the base's call
// "" when the code nativeTeleport calls is the pinned (or this build's own) code, else why not; on any platform.
std::string checkTeleport(const discovery::Sampler&);
}
