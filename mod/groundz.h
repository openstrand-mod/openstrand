#pragma once
// The ground under a point, from the game's own physics query (game_offsets.md "The ground under a point"). Build
// 13300582. A spawn's height is no longer guessed: the registry, the Strandbox and the jobs snap each placement's point
// to the ground under it, and the lab line `groundz` logs it.
//
// The MULE actor's ground projection (its vt[+0x128] 0x2dc75b0 -> 0x2dd5400, what its teleport 0x2ad20a0 uses) casts a
// vertical ray with the physics query 0x1c20ce0(world, const double ray[6] {from x y z, to x y z}, Hit hits[N], N,
// Filter*, bool sorted) on the game thread and takes a hit's place (+0x08, three doubles) as the ground; its Filter is a
// 0x28-byte object (vtable image+0x3ba8938; +0x08 the collision layer, 0x4f for a MULE, its vt[+0x130] 0x264ec60;
// +0x0c 0xff; +0x18 an array the query may fill, its data at +0x20 freed after with 0x19d5870, as the filter's destructor
// 0x1a47ea0 does). A hit is 0x40 bytes: +0x00 the collidable, +0x08 the place.
//
// groundAt casts from a point TopM above the hint (or SkyZ when no height is given) down to DownM below it (or FloorZ)
// and takes the highest hit at or below the ray's top: the surface a body dropped there would land on. Nothing when no
// hit (ground not streamed in, open water...): the caller keeps the given height and says so.
#include "gamelayout.h"
#include "discovery.h"
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>
namespace mod::groundz {
using Vec3=std::array<double,3>;
constexpr uint64_t QueryFn=0x1c20ce0,FilterVtable=0x3ba8938,WorldSlot=0x578c140;
constexpr uint32_t MuleLayer=0x4f,MaxHits=0x30;constexpr size_t HitSize=0x40,HitPlace=0x08,FilterSize=0x28;
constexpr double TopM=60,DownM=400,SkyZ=3000,FloorZ=-1000,Limit=200000;
// The native cast: the ray (from, to), the places of its hits (at most MaxHits); nothing when it could not run.
using Cast=std::function<std::optional<std::vector<Vec3>>(const Vec3& from,const Vec3& to)>;
struct Ground {double z=0;bool found=false;size_t hits=0;std::string source;};
// hint: the height given with the point, or nullopt.
Ground groundAt(const Cast&,double x,double y,std::optional<double> hint);
// The highest hit at or below `top` (nullopt for none); the pure part of groundAt.
std::optional<double> highest(const std::vector<Vec3>& hits,double top);
// `groundz X Y [Z]` or `groundz X1 Y1 [Z1];X2 Y2 [Z2];...` STAMP: the points (Z NaN when not given); nullopt: not this line.
std::optional<std::vector<std::array<double,3>>> parse(const std::string&,const std::string& stamp);
#ifdef _WIN32
Cast native(discovery::Sampler&);   // throws when the pinned code differs
#endif
}
